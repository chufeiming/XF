/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   PrecondRaw.h
 *  模块:   linalg（L2） / precond-raw（用户预条件器能力表 v2 · 裸通道）
 *  职责:   用户自定义预条件器能力表的 **v2 布局**（v1 末尾追加 `applyRaw` 槽）、
 *          v2 表的登记与查询、裸缓冲施加与场级施加（两通道同源 ⇒ 逐位相同）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是 v2 的承载处，v1 一字未动**（ADR-0016：新增入口一律新建头）：
 *      `Linalg/Precond.h` 的 `XfPrecondVtable`（v1）**逐字保持** ⇒ v1 的 ABI
 *      条目不动；本头是**新头、新类型、新入口** ⇒ 公共面**只增不改**。
 *
 *      **v2 = v1 末尾追加一个槽**：v2 的前 10 个字段与 v1 **逐字同构**（同名、
 *      同序、同类型）⇒ 已发布的槽序与布局契约不被破坏；末尾追加 `applyRaw`
 *      （裸缓冲施加）⇒ 用户的预条件器可直接在**矩阵与裸缓冲**上作用 ⇒
 *      Krylov 迭代器（内层只有工作向量、没有场）能用上它。
 *
 *      **v1 表在 v2 登记入口被大声拒绝**（`XF_BAD_PARAM`）：v2 的登记门是
 *      `structSize == sizeof(XfPrecondVtableV2)` **严格相等** ⇒ v1 表
 *      （`structSize` 更小）当场被拒；且**拒绝发生在读新槽之前** ⇒ 旧表
 *      **不被越界读取**。
 *
 *      **解引用新槽的地方只有一处**：全仓唯一的取槽函数先判
 *      `version != 2` 再取槽 ⇒ `version < 2` 的旧表**不读该槽** ⇒ 旧表
 *      不被越界读取（防线集中在**一处**，不散落在每个调用点）。
 *
 *      **两通道同源 ⇒ 逐位相同**：裸通道（`XfPrecondRaw_Apply`）与场级通道
 *      （`XfPrecondRaw_ApplyField`）**最终都落到同一个 `applyRaw` 槽**；
 *      场级通道只做**零拷贝视图**（`Core/Field.h` 的 `XfField_View` 与
 *      `XfField_ViewMut`）后转调裸通道 ⇒ 同一矩阵同一向量上**逐位相同**
 *      （**同源的可证事实**，不是巧合）。
 *
 *      **v1 的场级 `apply` 槽在 v2 中被退役**（必须置 NULL）：场级通道已由
 *      `applyRaw` 派生 ⇒ 保留一个「填了也不被调用」的槽是**静默陷阱** ⇒
 *      v2 登记时**强制** `apply == NULL`（否则 `XF_BAD_PARAM`，当场大声拒绝）。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond、core/status、core/entity、core/field、math/value
 *  导出:   XF_LINALG_PRECONDRAW_VTABLE_VERSION、XfPrecondApplyRawFn、
 *          XfPrecondVtableV2、XfPrecondRaw_RegisterVtable、
 *          XfPrecondRaw_AskVtable、XfPrecondRaw_Apply、XfPrecondRaw_ApplyField
 *  不变量: 裸通道与场级通道在同一输入上逐位相同；失败不写出参；登记门严格
 *          相等 ⇒ v1 表当场被拒；`version != 2` 一律不读 `applyRaw` 槽
 *  线程:   登记/替换 thread-safe（进程级一次，互斥量保护）；施加 ctx-confined
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（ITER-VTABLE2）：v2 能力表 = v1 末尾追加
 *                        `applyRaw`；v1 表在登记期**大声拒绝**；取槽点加
 *                        `version` 防御（旧表不被越界读取）；场级通道由裸
 *                        通道零拷贝派生 ⇒ 两通道逐位相同）
 *      2026-10-21  rev2  **公共面冻结**（D-10 裁定 147）—— 头名 / 类型名 / 4 个入口名 /
 *                        版本常量名 / 失败矩阵码集合**全部按组员方案采纳、一字不改**；
 *                        冻结时**公共面只增不改**（新头 ⇒ ABI **+6** 条 / `abi_ptr` **+7** 条
 *                        ⇒ **同批**重基线）；**失败矩阵块**在本头内闭合（`Precond.h` 的
 *                        v1 码集合与语义**一字未变** ⇒ 其 ABI 条目**零变化**）。
 *                        ⚠ 两条裁定随本次冻结生效：① `applyRaw` ＝ **必填**（v1 的可空槽
 *                        每个都有「缺席时的良定义」，`applyRaw` 没有 ⇒ 唯一兜底是
 *                        「不预条件」⇒ **静默降级迭代** ⇒ 不可接受）；② v1 的场级
 *                        `apply` 槽在 v2 中**强制 NULL** ⇒ 取「**保证**」而非「**兼容**」
 *                        （保留它就是「填了也不被调用」的静默陷阱；且只有强制 NULL，
 *                        「裸通道与场级通道**逐位相同**」才是**内核可保证**的事实）
 *                        ⇒ ⚠ **反向风险**：v1→v2 的用户须把场级实现**改写**为裸通道实现。
 *============================================================================*/
#ifndef XF_LINALG_PRECONDRAW_H
#define XF_LINALG_PRECONDRAW_H

#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"     // XfField 句柄类型（L0 登记）
#include "XF/Math/Value.h"      // XfValueKind / XF_VALUE_F64（L1 值型）
#include "XF/Linalg/Precond.h"  // XfPrecondVtable（v1）/ 槽 typedef（同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/// v2 布局版本号（登记门的版本侧；与 `structSize` 构成**双版本门**）。
/// ⚠ **v1 的布局版本号不暴露在公共面**（`Precond.h` 的实现侧私有持有），
///   故本宏是 **v2 专属**的公开常量：用户据此填 `version`，填错即被拒。
#define XF_LINALG_PRECONDRAW_VTABLE_VERSION 2

/// 用户预条件器**裸缓冲**施加槽（v2 新增；**必填**）：z ← M⁻¹·r。
///
/// ⚠ **槽返回类型是 `int32_t` 而不是 `XfStatus`**：与 `Precond.h` 的 v1 槽
///   （`XfPrecondBuildFn` / `XfPrecondApplyFn`）**同款约定**，不是笔误——
///   契约不变：**返回值就是 `XfStatus` 的原值，0 即 XF_OK**。
/// @param[in]  ctx 实现私有上下文（与 `XfPrecondVtableV2.ctx` 同一个）。
/// @param[in]  r   输入残差（长度 n；只读；可与 z 同一缓冲）。
/// @param[out] z   输出（长度 n；就地写；可与 r 同一缓冲）。
/// @param[in]  n   向量长度（须 == 预条件器的阶数；**由用户实现核对**——
///                 本入口不持有矩阵，无从代为校验）。
/// @note 失败时**不写出参**由用户实现保证（内核原样透传用户返回的码）。
/// @see XfPrecondRaw_Apply()
typedef int32_t (*XfPrecondApplyRawFn)(void* ctx, const double* r, double* z, int64_t n);

/// 用户预条件器能力表 **v2**（v1 末尾追加 `applyRaw`）[STABLE]
///
/// ⚠ **前 10 个字段与 v1（`XfPrecondVtable`）逐字同构**（同名、同序、同型）
///   ⇒ 已发布的槽序与布局契约不被破坏；**末尾追加**一个槽 ⇒ **只增不改**。
/// ⚠ **本结构体是 v2 的独立类型**：v1 表**不被本头接受**（登记时大声拒绝），
///   两者的 `structSize` 严格区分 ⇒ 绝不会被误当成同一张表。
typedef struct XfPrecondVtableV2 {
    int32_t             structSize;  ///< **首字段，必须 == sizeof(XfPrecondVtableV2)**（属 ABI）
    int32_t             version;     ///< 契约版本（须 == `XF_LINALG_PRECONDRAW_VTABLE_VERSION`）
    int32_t             kind;        ///< XfPrecondKind（须为 `XF_PRECOND_USER`）
    int32_t             _pad0;       ///< 显式填充至 8 字节对齐
    void*               ctx;         ///< 实现私有上下文（回调期有效）
    XfPrecondBuildFn    build;       ///< 构造（**必填**；拿到矩阵句柄）
    XfPrecondApplyFn    apply;       ///< **v1 遗留槽：v2 中必须为 NULL**（场级通道由 `applyRaw` 派生）
    XfPrecondRefactorFn refactor;    ///< 数值重分解（可空）
    XfPrecondMemFn      memBytes;    ///< 内存自报（可空：返回 −1 表示未知）
    XfPrecondReleaseFn  release;     ///< 释放（可空；登记替换时调用恰好一次）
    XfPrecondApplyRawFn applyRaw;    ///< **v2 新增：裸缓冲施加（必填）**
} XfPrecondVtableV2;

/**
 * @brief 登记用户预条件器能力表 **v2**（进程级；v1 表被大声拒绝）。[STABLE]
 * @param[in] vt v2 能力表（`structSize` 须 == sizeof(XfPrecondVtableV2)，
 *            `version` 须 == `XF_LINALG_PRECONDRAW_VTABLE_VERSION`，
 *            `kind` 须为 `XF_PRECOND_USER`，`build` 与 `applyRaw` 必填，
 *            `apply` 须为 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM（含 **v1 表**与版本不符）。
 * @retval XF_BAD_PARAM **v1 表在此被大声拒绝**（`structSize` 严格不等 ⇒
 *         当场被拒，**不是**降级使用）：`structSize` 门是**严格相等**门，
 *         故结构体一增长，旧表的 `structSize` 立刻不等 ⇒ 当场被拒 ⇒ 插件
 *         作者立刻知道要升级。**拒绝发生在读新槽之前** ⇒ 旧表不被越界读取。
 * @note **重登记 = 替换**（与 v1 实现的现行口径同款，裁定 D-04 §2.4）：旧表
 *       被换下，其 `release` 槽被调用**恰好一次**（用户私有上下文交还）。
 * @note **同族重复登记不是静默取后者**：替换路径**显式**换表并释放旧实现，
 *       不存在「静默」——两次登记都是调用方的显式动作。
 * @warning 插件提供的实现与内核同进程、同地址空间：**注册前必须确认可信**。
 * @see XfPrecondRaw_AskVtable(), XfPrecondRaw_Apply()
 */
XfStatus XfPrecondRaw_RegisterVtable(const XfPrecondVtableV2* vt);

/**
 * @brief 取已登记的 v2 能力表（**只读视图**，零拷贝）。[STABLE]
 * @param[in]  kind 预条件器族（**仅** `XF_PRECOND_USER` 有效）。
 * @param[out] vt   出参能力表指针（**调用方禁止改写**；恒非 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 vt；v2 表未登记返回
 *         `XF_NOT_IMPLEMENTED`（MILD，可重试）且不写 vt。
 * @note v1 表与 v2 表是**两个独立注册表** ⇒ 本入口**只**返回 v2 表。
 * @see XfPrecondRaw_RegisterVtable()
 */
XfStatus XfPrecondRaw_AskVtable(XfPrecondKind kind, const XfPrecondVtableV2** vt);

/**
 * @brief 裸缓冲施加：z ← M⁻¹·r（**v2 的唯一解引用点**）。[STABLE]
 * @param[in]  vt v2 能力表（`version` 须 == `XF_LINALG_PRECONDRAW_VTABLE_VERSION`）。
 * @param[in]  r  输入残差（长度 n；只读；可与 z 同一缓冲）。
 * @param[out] z  输出（长度 n；就地写；可与 r 同一缓冲）。
 * @param[in]  n  向量长度（须 > 0；**阶数核对由用户实现负责**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；`version` 不符返回 XF_BAD_PARAM；
 *         用户实现返回的码**原样透传**（内核不归一）。
 * @retval XF_BAD_PARAM `version` 与本布局不符（`version < 2` 的**旧表**即
 *         属此列）：本入口**先判版本、再取槽** ⇒ `version < 2` 时**不读
 *         `applyRaw` 槽** ⇒ **旧表不被越界读取**（防线在唯一取槽点）。
 * @note **零分配、零内部分配**：全部缓冲由调用方提供 ⇒ 适合 Krylov 内层。
 * @note **用户码原样透传**（与 v1 的 USER 族例外同款）：内核**不**改写用户
 *       返回的码，也**不**代为检查结果数值 ⇒ 非有限值的拦截由调用方负责。
 * @see XfPrecondRaw_ApplyField(), XfPrecondRaw_RegisterVtable()
 */
XfStatus XfPrecondRaw_Apply(const XfPrecondVtableV2* vt, const double* r, double* z,
                            int64_t n);

/**
 * @brief 场级施加：out 场 ← M⁻¹·res 场（**由裸通道零拷贝派生**）。[STABLE]
 * @param[in]  vt       v2 能力表（`version` 须 == `XF_LINALG_PRECONDRAW_VTABLE_VERSION`）。
 * @param[in]  residual 输入残差场（实向量；长度须 == out 场长度）。
 * @param[out] out      输出向量场（**覆写**；可与 residual 为同一场）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；场未绑定数据段返回
 *         `XF_STALE_HANDLE`；长度/值型错配返回 `XF_LINALG_SHAPE`；`version`
 *         不符返回 XF_BAD_PARAM；用户实现返回的码**原样透传**。
 * @retval XF_STALE_HANDLE 场**未绑定数据段**（从未绑定或已注销）——与同层
 *         `Precond.h` / `Sparse.h` / `Iter.h` **同码**；**不写出参**。
 * @retval XF_LINALG_SHAPE 长度/值型错配（两场长度不等、值型非 F64）——与同层
 *         `Oper.h` / `Sparse.h` / `Precond.h` **同码**；**不写出参**。
 * @retval XF_BAD_PARAM **参数本身非法**（空表、句柄形态非法）或 `version`
 *         不符；**不写出参**。
 * @note **与裸通道逐位相同（本入口的存在理由）**：本入口只做**零拷贝视图**
 *       （`XfField_View` / `XfField_ViewMut`）后**转调** `XfPrecondRaw_Apply`
 *       ⇒ 两通道**同源**（同一个 `applyRaw` 槽、同一份数值、同一次运算）
 *       ⇒ 同一矩阵同一向量上**逐位相同**。
 * @see XfPrecondRaw_Apply()
 */
XfStatus XfPrecondRaw_ApplyField(const XfPrecondVtableV2* vt, XfField residual, XfField out);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除用户实现自身返回的码外，一切失败**不写出参**）
 *
 *   入口                            失败状态码                                                出参
 *   ----------------------------- ---------------------------------------------------- ----------
 *   XfPrecondRaw_RegisterVtable   XF_BAD_PARAM                                         注册表不变
 *   XfPrecondRaw_AskVtable        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   XfPrecondRaw_Apply            XF_BAD_PARAM                                         保持原值
 *   XfPrecondRaw_ApplyField       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE     保持原值
 *   ----------------------------- ---------------------------------------------------- ----------
 *
 *  共同纪律：`XF_NOT_IMPLEMENTED` 是**失败码**（MILD），调用方须用
 *  `XfStatus_Severity` 决定是否可忽略，**不得**用 `XF_SUCCEEDED` 判定。
 *  ⚠ **USER 族例外**：`XfPrecondRaw_Apply` 与 `XfPrecondRaw_ApplyField` 对
 *  用户实现**直接返回用户实现的码**，本层不再归一——用户实现有权用自己的
 *  状态码表达「我的预条件器不适用」。调用方若要统一处理，必须自己分派。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_PRECONDRAW_H */
