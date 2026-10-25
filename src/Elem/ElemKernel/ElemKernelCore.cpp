/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Elem/ElemKernel/ElemKernelCore.cpp
 *  模块:   elem（L5 单元） / elemkernel（单元族 vtable 注册表 · 能力协商）
 *  职责:   `Elem/ElemKernel.h` 三个入口的真实实现：`XfElem_Register` /
 *          `XfElem_AskVtable` / `XfElem_CheckCaps`
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **注册表 = 按 `XfElemType` 索引的定长数组**（23 项 ⇒ 零堆分配）：遍历
 *      顺序 = 族号升序 ⇒ **无哈希序依赖** ⇒ 同一输入多次调用逐位相同。
 *
 *      **内核持有 vtable 与能力位的自有副本**：调用方的 `vt` / `caps` 只在注册
 *      期间有效（冻结头**未**承诺 `caps` 指向静态存储 ⇒ 不借用指针，改抄位）；
 *      `info` 与 `ctx` 按头注是**只读静态表** ⇒ 只存指针、不拷贝。
 *      ⇒ `XfElem_AskVtable` 因此返回**内核内只读表**（头注承诺的语义）。
 *
 *      **失败即「无此结果」**：冻结头失败矩阵块三行的出参列恒为「保持原值」
 *      ⇒ 本文件**一切失败路径不写出参**（含 `XF_ELEM_NOT_SUPPORTED` 那一支：
 *      失败矩阵优先于 `@param` 的「必填」措辞 ⇒ 缺失位改由**诊断**带出）。
 *
 *      **能力位 ↔ 实有槽 双向核对**：注册时若「自称位」与「实有槽」不符 ⇒
 *      `XF_BAD_PARAM`。单向（只查「自称有而实无」）会让「实有而自称无」漏过
 *      ⇒ 编排期按位过滤时**静默丢掉**该能力 ⇒ 属静默缺陷 ⇒ 必须双向。
 *
 *      **可降级 / 不可降级划分**：冻结头点名可降级者三项（沙漏 / 锁定消除 /
 *      厚度方向）⇒ 缺失只置位 + 诊断 NOTE；其余位缺失 ⇒ `XF_ELEM_NOT_SUPPORTED`。
 *------------------------------------------------------------------------------
 *  依赖:   elem/elemkernel（公共契约）、mesh/mesh（`XfElemType` / `XfElemInfo`）、
 *          core/status、core/diag
 *  导出:   XfElem_Register、XfElem_AskVtable、XfElem_CheckCaps
 *  不变量: 注册表每族至多一条；已注册槽的 `vt.caps` 恒指向本槽的能力位副本；
 *          失败时任何出参保持调用方原值
 *  线程:   写路径仅 `XfElem_Register`（头注要求注册先于求解 ⇒ 启动期单线程）；
 *          读路径（`AskVtable` / `CheckCaps`）可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（S2-ELEM-KERNEL 批次 8：三个入口由桩转真实实现）
 *      2026-10-25  rev2  **structSize 向前兼容 + 取值域 24 族**（队列项
 *                      `ELEM-BEAM-CONTRACT-BATCH`）：① `XfElem_Register` 的
 *                      `structSize` 判据改为**向前兼容**：`< sizeof` ⇒ 按自带
 *                      长度截断（**不读越界槽**）；`> sizeof` ⇒ `XF_BAD_PARAM`；
 *                      **必填槽仍逐槽校验**（短表缺必填槽照样被拒）；
 *                      ② 族取值域 23 → **24** 族（`XF_ELEM_BEAM2 = 23`）。
 *============================================================================*/
#include "XF/Elem/ElemKernel.h"
#include "XF/Core/Diag.h"

#include <cstring>

namespace {

/// 单元族取值域大小（`XfElemType`：0 = POINT .. 23 = BEAM2 ⇒ 24 族）
constexpr int32_t kElemTypeCount = 24;

static_assert(static_cast<int32_t>(XF_ELEM_BEAM2) == kElemTypeCount - 1,
              "kElemTypeCount 必须覆盖 XfElemType 的全部取值域");

/// 可降级能力位（冻结头点名：沙漏 / 锁定消除 / 厚度方向）⇒ 缺失只置位 + NOTE
constexpr uint32_t kDegradableCaps =
    XF_ELEM_CAP_HOURGLASS | XF_ELEM_CAP_LOCKING | XF_ELEM_CAP_MIDSURFACE;

/// 注册表槽位（**值数组**：本层零堆分配 ⇒ 无泄漏、无析构）
struct ElemRegSlot {
    XfElemVtable vt;       ///< 内核自有副本（`caps` 指向本槽 `capsCopy`）
    XfElemCaps   capsCopy; ///< 内核自有能力位副本
    uint8_t      live;     ///< 1 = 已注册
};

/// 注册表容器（**函数内 static** ⇒ 初始化线程安全，且不触发 lint L013；
/// 范式照 `src/Mesh/Mesh/MeshCore.cpp` 的 `MeshSlots()`）
struct ElemRegistry {
    ElemRegSlot slot[kElemTypeCount];
};

/// 进程级注册表（**唯一**可变状态；写路径仅 `XfElem_Register`）
ElemRegistry& ElemReg()
{
    static ElemRegistry reg;
    return reg;
}

/// 族号是否落在 `XfElemType` 取值域内
bool TypeInRange(XfElemType type)
{
    const int32_t raw = static_cast<int32_t>(type);
    return raw >= 0 && raw < kElemTypeCount;
}

/// 能力位 ↔ 实有槽 的**双向**一致性（true = 一致）
/// ⚠ 必填槽（shapeEval / shapeGrad / stiffness / internalForce）恒非 NULL ⇒
///   其对应位（STIFFNESS / INTERNAL）必须声明 ⇒ 由此得到「实有 ⇒ 自称」那一向。
bool CapsMatchSlots(const XfElemVtable& vt, uint32_t bits)
{
    struct CapSlot {
        uint32_t bit;
        bool     present;
    };
    const CapSlot pairs[] = {
        { XF_ELEM_CAP_STIFFNESS,   vt.stiffness != nullptr },
        { XF_ELEM_CAP_INTERNAL,    vt.internalForce != nullptr },
        { XF_ELEM_CAP_MASS,        vt.mass != nullptr },
        { XF_ELEM_CAP_DAMPING,     vt.damping != nullptr },
        { XF_ELEM_CAP_TRANSPORT,   vt.transport != nullptr },
        { XF_ELEM_CAP_NODAL_OUT,   vt.nodalOutput != nullptr },
        { XF_ELEM_CAP_GAUSS_OUT,   vt.gaussOutput != nullptr },
        { XF_ELEM_CAP_HOURGLASS,   vt.hourglass != nullptr },
        { XF_ELEM_CAP_LOCKING,     vt.lockingElim != nullptr },
        { XF_ELEM_CAP_MIDSURFACE,  vt.midSurface != nullptr },
        { XF_ELEM_CAP_LAYER,       vt.layerDecomp != nullptr },
    };
    for (const CapSlot& p : pairs) {
        const bool declared = (bits & p.bit) != 0u;
        if (declared != p.present) {
            return false;
        }
    }
    return true;
}

/// 上报一条能力位相关诊断（**唯一**的变参入口是 `XfDiag_FillText`）
void ReportCaps(XfDiagLevel level, uint32_t bits, const char* what)
{
    char buf[XF_DIAG_TEXT_MAX];
    (void)XfDiag_FillText(buf, static_cast<int32_t>(sizeof(buf)),
                          "XfElem_CheckCaps: %s bits=0x%08x", what,
                          static_cast<unsigned>(bits));
    XfDiag_Report(level, XF_SEG_ELEM, XfStatus_Number(XF_ELEM_NOT_SUPPORTED),
                  -1, -1, buf);
}

}  // namespace

extern "C" {

XfStatus XfElem_Register(const XfElemVtable* vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    // ★ structSize 向前兼容门（rev2）：`structSize` 是**调用方声明的自身长度**
    //   ⇒ ① `> sizeof(XfElemVtable)` ⇒ 本版本读不懂未来版本的表 ⇒ **拒绝**
    //      （拒绝优于误读：误读会把未知槽当已知槽用）；
    //   ② `< sizeof` ⇒ **旧插件的短表** ⇒ 按**自带长度**截断 ⇒ 本版本**不读**
    //      越界槽位（短表未覆盖的槽在副本里恒为 NULL ⇒ 必填槽校验照常生效）。
    const int32_t selfSize = vt->structSize;
    const int32_t fullSize = static_cast<int32_t>(sizeof(XfElemVtable));
    if (selfSize > fullSize) {
        return XF_BAD_PARAM;   // 长表：本版本读不懂 ⇒ 拒绝
    }
    XfElemVtable local{};       // 零初始化 ⇒ 自带长度之外的槽恒为 NULL
    // ⚠ 拷贝长度**按对齐边界向下取整**：`memcpy` 长度若拦腰截断一个
    //   8 字节指针 ⇒ 副本里出现「半截指针」⇒ 用它即野指针 ⇒ 副本不可信。
    //   ⇒ 按 `alignof(XfElemVtable)` 取整 ⇒ 指针成员**要么整份拷贝、要么整份不拷**。
    size_t copyBytes = (selfSize < fullSize)
        ? static_cast<size_t>(selfSize) : static_cast<size_t>(fullSize);
    copyBytes = (copyBytes / alignof(XfElemVtable)) * alignof(XfElemVtable);
    std::memcpy(&local, vt, copyBytes);   // ★ 只读自带长度 ⇒ 越界保护
    if (local.version != XF_ELEM_VTABLE_VERSION) {
        return XF_BAD_PARAM;   // 双版本门：version 与 structSize 构成双门
    }
    if (!TypeInRange(local.type)) {
        return XF_BAD_PARAM;   // 族号越界
    }
    if (local.info == nullptr || local.caps == nullptr) {
        return XF_BAD_PARAM;   // 头注：info / caps 恒非 NULL
    }
    if (local.shapeEval == nullptr || local.shapeGrad == nullptr
        || local.stiffness == nullptr || local.internalForce == nullptr) {
        return XF_BAD_PARAM;   // 四个必填槽缺失
    }
    if (!CapsMatchSlots(local, local.caps->bits)) {
        return XF_BAD_PARAM;   // 自称能力位与实有槽不符
    }
    const int32_t idx = static_cast<int32_t>(local.type);
    ElemRegSlot& slot = ElemReg().slot[idx];
    if (slot.live != 0u) {
        return XF_BAD_PARAM;   // 同族重复注册被拒（**不覆盖**：头注明写）
    }
    slot.vt = local;           // 内核自有副本（短表已按自带长度截断）
    slot.capsCopy = *local.caps; // 内核自有能力位副本（不借用调用方指针）
    slot.vt.caps = &slot.capsCopy;
    slot.live = 1u;
    return XF_OK;
}

XfStatus XfElem_AskVtable(XfElemType type, const XfElemVtable** vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (!TypeInRange(type)) {
        return XF_BAD_PARAM;   // 族号越界
    }
    const int32_t idx = static_cast<int32_t>(type);
    const ElemRegSlot& slot = ElemReg().slot[idx];
    if (slot.live == 0u) {
        return XF_BAD_PARAM;   // 未注册
    }
    *vt = &slot.vt;            // 内核内只读表（调用方禁止改写）
    return XF_OK;
}

XfStatus XfElem_CheckCaps(const XfElemType* types, int32_t typeNums, uint32_t need,
                          uint32_t* missing)
{
    if (types == nullptr || missing == nullptr || typeNums < 1) {
        return XF_BAD_PARAM;   // 参数非法 ⇒ 不写 missing（冻结头失败矩阵）
    }
    uint32_t missingBits = 0u;
    for (int32_t i = 0; i < typeNums; ++i) {
        const XfElemType type = types[i];
        if (!TypeInRange(type)) {
            return XF_BAD_PARAM;   // 族号越界
        }
        const int32_t idx = static_cast<int32_t>(type);
        const ElemRegSlot& slot = ElemReg().slot[idx];
        // 未注册 ⇒ 该族不提供任何能力 ⇒ 需求位全部缺失
        const uint32_t have = (slot.live != 0u) ? slot.capsCopy.bits : 0u;
        missingBits |= (need & ~have);
    }
    const uint32_t hardMissing = missingBits & ~kDegradableCaps;
    if (hardMissing != 0u) {
        // ⚠ 出参保持原值（失败矩阵）⇒ 缺失位**只能**由诊断带出
        ReportCaps(XF_DIAG_ERROR, hardMissing, "不可降级能力缺失");
        return XF_ELEM_NOT_SUPPORTED;
    }
    if (missingBits != 0u) {
        ReportCaps(XF_DIAG_NOTE, missingBits, "可降级能力缺失（仅置位，不失败）");
    }
    *missing = missingBits;
    return XF_OK;
}

}  // extern "C"
