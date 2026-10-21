/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Precond/PrecondRaw.cpp
 *  模块:   linalg（L2） / precond-raw（用户预条件器能力表 v2 · 真实实现）
 *  职责:   实现 PrecondRaw.h 的 4 个入口：v2 表的登记（**大声拒绝 v1**）与
 *          查询、裸缓冲施加（**唯一解引用 `applyRaw` 槽**）、场级施加
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **v2 的核心是「同一张表、两条通道、一个原语」**：
 *        · 裸通道 `XfPrecondRaw_Apply` 是**唯一解引用 `applyRaw` 槽**的地方；
 *        · 场级通道 `XfPrecondRaw_ApplyField` 只做**零拷贝视图**后转调裸通道
 *          ⇒ 两通道**同源** ⇒ 同一矩阵同一向量上**逐位相同**（可证事实）。
 *
 *      **为什么 `applyRaw` 槽必填而不是可空**（读 v1 语义得出的依据）：
 *        ① v1 的可空槽（`refactor` / `memBytes` / `release`）**每个都有
 *           「缺席时的良定义」**（不需重分解 / 内存未知 / 无需释放）⇒ 内核有
 *           明确兜底；`applyRaw` **没有** ⇒ 唯一兜底是「不预条件」⇒ **静默
 *           降级迭代**（0.1.0 不静默降级，D-08 裁定 10）⇒ 只能**必填**。
 *        ② v1 **无对应能力**：v1 的 `apply` 走 `XfField` 句柄，而 Krylov 内层
 *           只有工作向量 ⇒ 从 v1 反推裸通道要么把裸缓冲包成场（要分配 ⇒ 违反
 *           零分配）⇒ **没有可继承的默认实现** ⇒ 只能必填。
 *        ③ v1 表在 v2 登记入口**被大声拒绝**⇒ 一张「登记成功但裸通道不可用」
 *           的 v2 表比 v1 表**更弱**⇒ 不该被接受 ⇒ 缺槽即**当场拒**。
 *
 *      **取槽点的版本防御**：`RawSlotOf` 是全仓**唯一**读 `applyRaw` 槽的
 *      地方，它**先判 `version != 2` 再取槽** ⇒ `version < 2` 的旧表**不读
 *      该槽** ⇒ 旧表不被越界读取（v1 表只有 64 字节，而 v2 的 `applyRaw`
 *      槽在偏移 64 ⇒ 读了就是越界）。⚠ 登记入口的检查**顺序**同样关键：
 *      `structSize` → `version` → `kind` → `build` → `apply` → `applyRaw`
 *      ⇒ v1 表在第 1 步就被拒，**根本走不到**读新槽的那一步。
 *
 *      **USER 族例外（与 v1 同款）**：用户实现返回的码**原样透传**，内核不
 *      归一、不代为检查结果数值 ⇒ 非有限值的拦截由调用方（迭代器）负责。
 *      **零分配**：缓冲由调用方提供（裸通道）或由场的数据段提供（场级通道
 *      零拷贝视图）⇒ 本文件**不分配任何内存**、无裸 new/delete；**无 RNG、
 *      无并行归约** ⇒ 同一输入两次施加逐位相同。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond-raw、linalg/precond、core/field、core/handle
 *  导出:   XfPrecondRaw_RegisterVtable、XfPrecondRaw_AskVtable、
 *          XfPrecondRaw_Apply、XfPrecondRaw_ApplyField
 *  不变量: 裸通道与场级通道逐位相同（同一原语）；失败不写出参；v1 表登记即被拒；
 *          `version != 2` 一律不读 `applyRaw` 槽；登记表内至多一张 v2 表
 *  线程:   登记/替换 thread-safe（互斥量保护登记表）；施加 ctx-confined
 *------------------------------------------------------------------------------
 *  生成:   本文件为手写真实实现（非 gen_stub.py 生成）：生成器拒绝覆盖手写文件
 *  变更:
 *      2026-10-21  rev1  初版（ITER-VTABLE2）：v2 表登记（v1 表大声拒绝）+
 *                        查询 + 裸通道施加（唯一取槽点，带 version 防御）+
 *                        场级施加（零拷贝派生 ⇒ 与裸通道逐位相同）
 *============================================================================*/
#include "XF/Linalg/PrecondRaw.h"

#include "XF/Core/Field.h"   // XfField_View / XfField_ViewMut（零拷贝视图）
#include "XF/Core/Handle.h"  // XF_HANDLE_VALID（句柄形态校验）

#include <cstdint>
#include <mutex>

namespace {

/// v2 布局版本（与公共头的 `XF_LINALG_PRECONDRAW_VTABLE_VERSION` 同值：
///   公共面供**用户**填 `version`，此处供**本层**判门——两侧同源，见下注）。
/// ⚠ **为什么不直接用公共头的宏**：本文件是实现侧的门，公共头的宏是给用户
///   填表用的；两者**必须同值**⇒ 下面的 `static_assert` 把它钉住（编译期
///   一致 ⇒ 不会出现「用户填 2、本层判 1」这种只在运行期暴露的错配）。
constexpr int32_t kVtableVersionV2 = XF_LINALG_PRECONDRAW_VTABLE_VERSION;

/// 编译期钉住：实现侧与公共头的版本常量同值。
static_assert(kVtableVersionV2 == 2, "v2 布局版本必须是 2（与公共头宏同值）");

/* ── v2 登记表（进程级）─────────────────────────────────────────────────────
 *
 *  契约要求「vtable 注册 thread-safe」，故此处必须有进程级状态。为不落成**文件
 *  作用域**静态可变状态（lint L013 的形态），登记表放进函数内的函数级静态量，
 *  并以互斥量保护「登记/替换」与「读取」两段临界区。
 *
 *  ⚠ **v1 与 v2 是两个独立注册表**：v1 表在 v2 登记入口被拒（`XF_BAD_PARAM`），
 *    v2 表也进不了 v1 入口（v1 的 `structSize` 门严格相等）⇒ 两套表互不串台。
 * ------------------------------------------------------------------------- */
struct RawSlot {
    std::mutex        mtx;       ///< 保护 vt / ready（登记与读取的临界区）
    XfPrecondVtableV2 vt{};      ///< 已登记的 v2 能力表（副本）
    bool              ready = false;   ///< 1 = 已登记
};

/// 取 v2 登记表（函数级静态量 + 互斥量；magic static 线程安全）。
RawSlot& RawRegistry()
{
    static RawSlot s;
    return s;
}

/// **全仓唯一解引用 `applyRaw` 槽的函数**。
///
/// @param[in] vt v2 能力表（可空）。
/// @return 槽函数指针；**版本不符时返回 nullptr 且不读该槽**。
///
/// ⚠ **版本防御在此处、且只在此处**：`version != 2` ⇒ **不读 `applyRaw`**
///   ⇒ 旧表（v1 只有 64 字节，槽在偏移 64）**不被越界读取**。
/// ⚠ `version > 2` 同样拒：未来布局的槽位可能已移位 ⇒ **不猜**（XF 的
///   「不猜」纪律：未知版本不当作已知处理）。
XfPrecondApplyRawFn RawSlotOf(const XfPrecondVtableV2* vt)
{
    if (vt == nullptr || vt->version != kVtableVersionV2) {
        return nullptr;   // ← **不读 applyRaw**（旧表 / 未知布局都安全）
    }
    return vt->applyRaw;  // ← **唯一的槽解引用点**
}

}  // namespace

extern "C" {

/* ── v2 表登记 ──────────────────────────────────────────────────────────── */
XfStatus XfPrecondRaw_RegisterVtable(const XfPrecondVtableV2* vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    /* ⚠ **检查顺序即安全边界**（不可调换！）：
     *   ① `structSize` 严格相等 ⇒ **v1 表在此被大声拒绝**（它的 structSize
     *      更小）⇒ 后面的检查**根本不会执行** ⇒ **不读 v2 专属槽** ⇒ 旧表
     *      不被越界读取。
     *   ② `version` 严格相等 ⇒ 未来布局与旧布局一并拒（不猜）。 */
    if (vt->structSize != static_cast<int32_t>(sizeof(XfPrecondVtableV2))) {
        return XF_BAD_PARAM;   ///< v1 表在此被拒（XF_BAD_PARAM：大声拒绝）
    }
    if (vt->version != kVtableVersionV2) {
        return XF_BAD_PARAM;
    }
    if (vt->kind != XF_PRECOND_USER) {
        return XF_BAD_PARAM;   ///< v2 表的 kind 须为 XF_PRECOND_USER
    }
    if (vt->build == nullptr) {
        return XF_BAD_PARAM;   ///< build 为必填槽
    }
    if (vt->apply != nullptr) {
        /* v1 的场级 `apply` 槽在 v2 中**退役**：场级通道由 `applyRaw` 派生 ⇒
         * 填了也不会被调用 ⇒ 「填了也不生效」是**静默陷阱** ⇒ 当场拒。 */
        return XF_BAD_PARAM;
    }
    if (RawSlotOf(vt) == nullptr) {
        return XF_BAD_PARAM;   ///< applyRaw 为必填槽（v1 无对应能力 ⇒ 无默认）
    }

    /* 登记/替换：临界区内换表，临界区外释放旧实现（用户的 release 回调不得
       在本层持锁时执行——它可能回调本层其它入口而死锁）。*/
    XfPrecondReleaseFn oldRelease = nullptr;
    void* oldCtx = nullptr;
    bool had = false;
    {
        RawSlot& slot = RawRegistry();
        std::lock_guard<std::mutex> lock(slot.mtx);
        had = slot.ready;
        oldRelease = slot.vt.release;
        oldCtx = slot.vt.ctx;
        slot.vt = *vt;
        slot.ready = true;
    }
    if (had && oldRelease != nullptr) {
        oldRelease(oldCtx);   ///< 替换 ⇒ 旧实现的私有上下文交还（恰好一次）
    }
    return XF_OK;
}

/* ── v2 表查询 ──────────────────────────────────────────────────────────── */
XfStatus XfPrecondRaw_AskVtable(XfPrecondKind kind, const XfPrecondVtableV2** vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (kind != XF_PRECOND_USER) {
        return XF_BAD_PARAM;   ///< v2 表只属 USER 族
    }
    RawSlot& slot = RawRegistry();
    std::lock_guard<std::mutex> lock(slot.mtx);
    if (!slot.ready) {
        return XF_NOT_IMPLEMENTED;   ///< v2 表未登记（MILD）
    }
    *vt = &slot.vt;   ///< 只读视图（零拷贝）
    return XF_OK;
}

/* ── 裸缓冲施加（唯一解引用 `applyRaw` 槽的入口）────────────────────────── */
XfStatus XfPrecondRaw_Apply(const XfPrecondVtableV2* vt, const double* r, double* z,
                            int64_t n)
{
    if (vt == nullptr || r == nullptr || z == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n <= 0) {
        return XF_BAD_PARAM;
    }
    /* 取槽（**唯一解引用点**，带版本防御）：version < 2 的旧表在此**不读槽**。*/
    const XfPrecondApplyRawFn fn = RawSlotOf(vt);
    if (fn == nullptr) {
        return XF_BAD_PARAM;   ///< 版本不符（不读槽 ⇒ 旧表不被越界读取）
    }
    /* USER 族例外：用户实现返回的码**原样透传**（内核不归一）。*/
    return fn(vt->ctx, r, z, n);
}

/* ── 场级施加（由裸通道零拷贝派生 ⇒ 与裸通道逐位相同）─────────────────── */
XfStatus XfPrecondRaw_ApplyField(const XfPrecondVtableV2* vt, XfField residual, XfField out)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(residual) != XF_OK || XF_HANDLE_VALID(out) != XF_OK) {
        return XF_BAD_PARAM;   ///< 句柄形态非法（NULL / 域 0 / 槽位 0）
    }
    const void* rData = nullptr;
    int64_t rNums = 0;
    XfValueKind rKind = XF_VALUE_F64;
    if (XfField_View(residual, &rData, &rNums, &rKind) != XF_OK) {
        return XF_STALE_HANDLE;   ///< 场未绑定数据段
    }
    void* zData = nullptr;
    int64_t zNums = 0;
    XfValueKind zKind = XF_VALUE_F64;
    if (XfField_ViewMut(out, &zData, &zNums, &zKind) != XF_OK) {
        return XF_STALE_HANDLE;   ///< 场未绑定数据段
    }
    if (rKind != XF_VALUE_F64 || zKind != XF_VALUE_F64) {
        return XF_LINALG_SHAPE;   ///< 值型错配（与同层其它入口同码）
    }
    if (rNums != zNums || rNums <= 0) {
        return XF_LINALG_SHAPE;   ///< 长度错配
    }
    /* ⚠ **同源的关键**：场级通道**只做零拷贝视图**，随后**转调裸通道**
     *   ⇒ 两通道落到同一个 `applyRaw` 槽、同一份数值、同一次运算次序
     *   ⇒ 逐位相同。*/
    return XfPrecondRaw_Apply(vt, static_cast<const double*>(rData),
                             static_cast<double*>(zData), zNums);
}

}  // extern "C"
