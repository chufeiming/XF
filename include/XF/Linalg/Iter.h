/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Iter.h
 *  模块:   linalg（L2） / iter（Krylov 迭代法）
 *  职责:   Krylov 迭代法的求解入口、迭代选项与求解报告（PCG / GMRES / BiCGSTAB）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是 Krylov 族的独立入口面**（D-07 裁定 0~8、D-08 裁定 8-4~8-14）：
 *      `Sparse.h` 的 `XfMat_Solve` 的**冻结签名里没有预条件器通道**，而预条件
 *      共轭梯度必须拿到一个预条件器 ⇒ PCG 不能挂在 `XfMat_Solve` 上。
 *      公共结构的字段与枚举成员都进 ABI 快照 ⇒ 给既有公共结构追加字段或枚举
 *      成员即为破坏性变更 ⇒ 本族的一切都放在**新头**里，**既有公共面零变化**。
 *
 *      **能力边界**：`XF_ITER_PCG`（预条件共轭梯度）、`XF_ITER_GMRES` /
 *      `XF_ITER_BICGSTAB`（右预条件 · GMRES(m) 重启 / BiCGSTAB）**已实现**；
 *      `XF_ITER_CG_HYPER` 是合法的 Krylov 取值但**未实现** ⇒ 恒返
 *      `XF_NOT_IMPLEMENTED`（MILD），**绝不静默退回别的算法**（会误判算法族）。
 *
 *      **预条件器通道**：**内建预条件器族**（NONE / JACOBI / ILU0 / ILUK / ILUT /
 *      IC / SA_AMG）经**层内私有头**的裸缓冲施加函数调用 ⇒ 公共面零变化。
 *      **用户 vtable 通道（v2 布局）**：**登记了 v2 能力表**（`Linalg/PrecondRaw.h`
 *      的 `XfPrecondVtableV2`，末尾追加 `applyRaw` 裸通道槽）的 USER 族，**裸通道
 *      接缝可用**（`XfPrec_ApplyRaw` 对它施加 ⇒ 与场级通道**同源** ⇒ 逐位相同）；
 *      **v1 布局**的 USER 族在裸通道接缝上仍返 `XF_NOT_IMPLEMENTED`（MILD）。
 *      ✅ **迭代入口 `XfIter_Solve` 现接受 v2 USER 族**（裁定 147 · ITER-VTABLE2 落地）
 *      ⇒ 迭代路径上 v2 USER 族**可预条件**；**v1 布局**的 USER 族由裸通道接缝
 *      返 `XF_NOT_IMPLEMENTED`（MILD）——**绝不静默降级**（0.1.0 不静默降级）。
 *      ⚠ **单次调用内预条件器必须固定**：M 在迭代中变化则共轭性不成立，那已
 *      不是 PCG（须用变预条件的 FGMRES 变体）⇒ 本入口**不**在迭代中重分解 M。
 *
 *      **失败与数值的分界**：迭代未达容差是**可诊断的数值结果**
 *      （`XF_LINALG_NO_CONVERGE`，SERIOUS），不是崩溃；前提不满足（长度错配、
 *      值型错配、矩阵非 SPD）用 `XF_LINALG_SHAPE`（SERIOUS）——**不用**
 *      `XF_LINALG_ILL_COND`（FATAL："矩阵不是 SPD"不该让调用方丢弃整个
 *      Analysis）。⚠ 与 `Sparse.h` 的口径**分叉已登记**（Sparse 的对称性矛盾
 *      用 ILL_COND），本族以本头为准。
 *
 *      **确定性**：本族**不做任何随机抽样**（前提只读调用方的声明与确定性的
 *      breakdown 事件），同一输入两次求解结果**逐位相同**。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、linalg/sparse、linalg/precond
 *  导出:   XfIterInit、XfIterFallbackReason、XfIterOpts、XfIterReport、XfIter_Solve
 *  不变量: 失败时解场 x 保持调用方原值；报告 report 回填 status；收敛判据是 2-范数
 *  线程:   入口不持有跨调用状态（可并发调用，但同一 Arena 不可并发）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-07 裁定 0~8 + D-08 裁定 8-4~8-14；0.1.0 只实现 PCG）
 *      2026-10-20  rev2  **注释级补写**（D-08 裁定 20~26，**字段与枚举成员零变化**
 *                        ⇒ ABI 快照 2495 条不变）：① 补写**失败检查的顺序**
 *                        （SHAPE → PRECOND_APPLIC → NOT_IMPLEMENTED ⇒ 多个前提同时
 *                        不成立时先报"离输入最近"的那个）；② 补写**报告的清零范围**
 *                        （清数据字段、**不清 `structSize`**）。
 *      2026-10-20  rev3  **注释级补写**（D-08 裁定 29 第②处 / 裁定 34 ⑥；
 *                        **字段与枚举成员零变化 ⇒ ABI 快照零变化**）：在
 *                        `XfIter_Solve` 的 `@note` 写明 **ILU 族（ILU0/ILUK/ILUT）
 *                        不适用于本族（PCG）**——它们只消费矩阵的**存储半边**
 *                        ⇒ M⁻¹ 非对称 ⇒ **共轭性前提不成立** ⇒ 恒返
 *                        `XF_LINALG_PRECOND_APPLIC`；并写明 **与 IC 的差别**
 *                        （IC 产生**对称**分解 ⇒ 与 PCG 兼容；ILU 族产生**非对称**
 *                        分解 ⇒ 与 PCG **数学上不兼容**），以及与构造期 **γ 门**
 *                        （对称**声明** ⇒ ILU 三族连构造都不成立）**并存**的关系
 *                        ——本条是**第二道防线**，覆盖"声明违约"的情形。
 *      2026-10-20  rev4  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `189–193`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `BAD_PARAM` / `NOT_IMPLEMENTED` /
 *                        `NO_CONVERGE` …）⇒ 读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_NO_CONVERGE` …
 *                        …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-21  rev5  **迭代侧接受 v2 USER 族**（D-10 裁定 147 · ITER-VTABLE2 落地）——
 *                        **纯注释级 ⇒ 接口、字段、枚举成员、宏一字未动 ⇒ ABI 快照零变化**：
 *                        ① 实现侧**移除**了对 USER 族的显式拒绝（否则会把 v2 一并拒掉）
 *                           ⇒ **v2 USER 族**在迭代路径上**可预条件**（裸通道接缝
 *                           `XfPrec_ApplyRaw` 对它可用）⇒ **v1 布局**的 USER 族由**接缝
 *                           自身**返 `XF_NOT_IMPLEMENTED`（MILD）⇒ 同一码、同样明确
 *                           失败 ⇒ **绝不静默降级**（0.1.0 纪律不变）；
 *                        ② 三处散文改为**按事实**（原写「迭代入口仍拒 USER 族」已不成立）。
 *      2026-10-23  rev6  **Krylov 族接线 + γ 门契约变更**（负责人集成批 · D-10
 *                        裁定 209 ⑦ / 裁定 210 ①②③；**纯注释级 ⇒ 接口、字段、
 *                        枚举成员、宏一字未动 ⇒ ABI 快照零变化**）：
 *                        ① **能力边界订正**（说明段 + 本条）：`XF_ITER_GMRES` /
 *                           `XF_ITER_BICGSTAB` **已实现**（层内接缝
 *                           `XfIter_SolveKrylov` · W34 落地 · 2026-10-23 由负责人
 *                           接线）⇒ 公共入口 `XfIter_Solve` 按 `opts->kind` 分派
 *                           ⇒ **公共面零变化**（不另立公共入口 ⇒ 冻结契约不破）；
 *                           `XF_ITER_CG_HYPER` 仍**未实现**（恒返
 *                           `XF_NOT_IMPLEMENTED` ⇒ **绝不静默退回别的算法**）。
 *                        ② **ILU 族的 γ 门被取代**（D-08 裁定 27 / 29 / 33 / 34
 *                           的旧结论**不再适用**）：对称**声明**的矩阵上 ILU 族走
 *                           **对称一致**分解（完整对称算子 + M = L·D·Lᵀ ⇒ M⁻¹
 *                           对称正定）⇒ 可作 PCG 的预条件器（`Create` /
 *                           `EstimateMemory` 两处**不再拒**这三族）；一般声明的
 *                           矩阵上是**经典** ILU（M = L·U ⇒ M⁻¹ 非对称）⇒ **PCG
 *                           路径**快失败 `XF_LINALG_PRECOND_APPLIC`（0 次迭代、
 *                           `x` 逐位不变），而 **GMRES / BiCGSTAB 路径可用**
 *                           （二者不要求 M⁻¹ 对称）⇒ ⚠ **该判定落在消费侧**
 *                           （层内接缝 `XfPrec_CgCompatible`），**不在**通用施加
 *                           通道里（那条通道 PCG 与非对称族共用 ⇒ 在那里判定会
 *                           误伤非对称族）。
 *                        ③ **GMRES 重启语义的澄清**（裁定 209 ⑧ ①）：`XfIterOpts`
 *                           已冻结、**无重启长度槽** ⇒ 重启长度 m = 30 是**层内
 *                           常量** ⇒ **重启 GMRES 不保证 n 步内收敛**（那条只对
 *                           **不重启**的 GMRES 成立）⇒ 将来若要开放 ⇒ 须走公共
 *                           头评审 + ABI 重基线。
 *                        ④ **失败矩阵块零改动**（码集合逐条不变）⇒ 本头的 ABI
 *                           快照条目零变化。
 *============================================================================*/
#ifndef XF_LINALG_ITER_H
#define XF_LINALG_ITER_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"    // XfField / XfMat 句柄类型（L0 登记）
#include "XF/Linalg/Sparse.h"  // XfMat / XfSolverKind（同层上游）
#include "XF/Linalg/Precond.h" // XfPrecond（预条件器句柄，同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/// 迭代初值策略 [STABLE]
typedef enum XfIterInit : int {
    XF_ITER_INIT_ZERO          = 0,  ///< 零初值（**默认**；**不读** x 的入口内容）
    XF_ITER_INIT_PREV_SOLUTION = 1   ///< 上一增量解（读 x 的入口内容作初值）
} XfIterInit;

/// 迭代路径的降级原因（**本头自有词汇**；与 `Backend.h` 的降级原因枚举**并存**）[STABLE]
typedef enum XfIterFallbackReason : int {
    XF_ITER_FALLBACK_NONE    = 0,  ///< 未发生降级（**0.1.0 的唯一取值**：本族不静默降级）
    XF_ITER_FALLBACK_PRECOND = 1   ///< 预条件器在迭代路径上失效 ⇒ 退回无预条件运行
} XfIterFallbackReason;

/// 迭代选项（版本化结构体，向前兼容的唯一形式）[STABLE]
typedef struct XfIterOpts {
    int32_t       structSize;   ///< **首字段，必须 == sizeof(XfIterOpts)**（属 ABI）
    XfSolverKind  kind;         ///< 算法族：**仅 Krylov 子集**（XF_ITER_PCG 等）
    int32_t       iterativeMax; ///< 迭代上限（<= 0 ⇒ 默认 = 矩阵阶数 n）
    int32_t       initPolicy;   ///< 初值策略（`XfIterInit`：决定是否读 x 的入口内容）
    int32_t       _pad0;        ///< 显式填充至 8 字节对齐
    int32_t       _pad1;        ///< 显式填充至 8 字节对齐
    double        iterativeTol; ///< **相对**残差容差 ‖b−Ax‖₂/‖b‖₂（<= 0 ⇒ 默认 1e-8）
} XfIterOpts;

/// 单次迭代求解报告（**面向调参诊断**；同名字段与 `XfSolveReport` 口径逐字对齐）[STABLE]
typedef struct XfIterReport {
    int32_t  structSize;       ///< **首字段，必须 == sizeof(XfIterReport)**（属 ABI）
    int32_t  status;           ///< 本次求解的 XfStatus 值（**恒等于函数返回值**）
    int32_t  iterNums;         ///< 实际迭代次数（0 合法：初值已满足判据）
    int32_t  converged;        ///< 1 = 满足收敛判据；0 = 未收敛
    int32_t  precondKind;      ///< 实际生效的预条件器族（`XfPrecondKind`；无预条件 = 0）
    int32_t  fallback;         ///< 1 = 曾降级运行（**0.1.0 恒 0**：本族不静默降级）
    int32_t  fallbackReason;   ///< 降级原因（`XfIterFallbackReason`；**0.1.0 恒 0**）
    int32_t  _pad0;            ///< 显式填充至 8 字节对齐
    double   residNorm;        ///< 最终残差 **2-范数**（绝对，有 b 的量纲）
    double   residRelative;    ///< 最终相对残差 ‖b−Ax‖₂/‖b‖₂（无量纲；‖b‖=0 时为 0）
    double   tolUsed;          ///< 实际使用的容差（**回显**：请求值 <= 0 时回显默认值）
    int32_t  maxIterUsed;      ///< 实际使用的迭代上限（**回显**：请求值 <= 0 时回显 n）
    int32_t  _pad1;            ///< 显式填充至 8 字节对齐
    int64_t  workspaceBytes;   ///< 本次工作缓冲占用字节（**不含**矩阵与场的数据段）
} XfIterReport;

/**
 * @brief Krylov 族求解：解 A x = b（0.1.0：预条件共轭梯度）。[STABLE]
 * @param[in]  arena   工作缓冲作用域（Krylov 的工作向量是 O(n) 级裸缓冲，**无 arena
 *                     则无处安放**；配额不足返回 XF_OOM）
 * @param[in]  mat     矩阵句柄（数值须已装配完成）
 * @param[in]  rhs     右端场（实向量；长度须 == 矩阵阶数；**只读**）
 * @param[out] x       解场（实向量；长度须 == 矩阵阶数；**整场写**，不做部分写）
 * @param[in]  precond 预条件器（**显式参数**；NULL = 不预条件；**接受内置族**与
 *                     **登记了 v2 能力表**的 USER 族；**v1 布局**的 USER 族返回
 *                     XF_NOT_IMPLEMENTED）
 * @param[in]  opts    迭代选项（`structSize` 须 == sizeof(XfIterOpts)；**NULL = 全默认**）
 * @param[out] report  迭代报告（**可空**）
 * @return XF_OK（收敛）；参数非法返回 XF_BAD_PARAM；场未绑定数据段或句柄失效返回
 *         XF_STALE_HANDLE；长度/值型错配与算法前提不满足（矩阵非 SPD）返回
 *         `XF_LINALG_SHAPE`；预条件器与矩阵形状/对称性不符返回
 *         `XF_LINALG_PRECOND_APPLIC`；迭代未达容差（含 PCG breakdown）返回
 *         `XF_LINALG_NO_CONVERGE`；Arena 配额不足返回 XF_OOM；迭代中出现非有限值
 *         返回 XF_OVERFLOW；未实现的 Krylov 族与 **v1 布局**的 USER 族预条件器返回
 *         `XF_NOT_IMPLEMENTED`（MILD）。
 * @note **出参纪律（与 `XfMat_Solve` 同款，D-08 裁定 8-4）**：**任何失败时 `x`
 *       保持调用方原值**（"求解失败绝不清零解向量"是 XF 硬纪律——半解比不解更坏）；
 *       而 `report` **回填 `status`**（入口先清零报告，失败时把状态码写进去）⇒
 *       调用方**必须**凭返回值判定成败，不能凭 `x` 的内容判定。
 *       ⚠ **报告的清零范围**：入口清零的是**数据字段**（`status` / `iterNums` /
 *       `converged` / `precondKind` / `fallback` / `fallbackReason` / `residNorm` /
 *       `residRelative` / `tolUsed` / `maxIterUsed` / `workspaceBytes`），
 *       **不含 `structSize`**（它是 ABI 版本门，不是数据）⇒ 失败后 `structSize`
 *       仍是调用方写的值（与 `XfMat_Solve` 同款）。
 * @note **失败检查的顺序（rev2 补写，裁定明确，不靠实现自选）**：**先**长度/值型/
 *       算法前提（`XF_LINALG_SHAPE`）→ **再**预条件器与矩阵的不匹配
 *       （`XF_LINALG_PRECOND_APPLIC`）→ **再**算法族与预条件器族的可用性
 *       （`XF_NOT_IMPLEMENTED`）。⇒ 多个前提同时不成立时，调用方拿到的**第一个码**
 *       是**离输入最近**的那一个（改输入即可解决的那个）。
 * @note **ILU 族（ILU0 / ILUK / ILUT）与 PCG 的相容性**（D-08 裁定 27 / 裁定 29 /
 *       裁定 33 / 裁定 34 的 γ 门**已被取代** · D-10 裁定 210 ②）：ILU 族的分解
 *       **模式**由**构造时**的矩阵对称性声明决定 ⇒ 两种模式的 M⁻¹ 对称性相反：
 *       · **对称一致模式**（矩阵**声明**为 `XF_MAT_SYMMETRIC` 时）⇒ 分解对象是
 *         **完整对称算子** ⇒ M = L·D·Lᵀ ⇒ **M⁻¹ 对称正定** ⇒ **共轭性前提
 *         成立** ⇒ **可用于本入口（PCG）**（`XfPrecond_Create` /
 *         `XfPrecond_EstimateMemory` 两处**不再拒**这三族）；实测的算子对称性
 *         缺陷 ~1e-16（机器精度量级）。
 *       · **经典模式**（矩阵声明为一般 / 反对称 / 指示时）⇒ 只消费矩阵的**存储
 *         半边** ⇒ M = L·U ⇒ M⁻¹ = U⁻¹L⁻¹ **非对称** ⇒ **共轭性前提不成立**
 *         ⇒ 本入口对这三族**返 `XF_LINALG_PRECOND_APPLIC`**（快失败、0 次迭代、
 *         `x` 逐位不变）⇒ ⚠ 但 **GMRES / BiCGSTAB 路径可用**（二者不要求 M⁻¹
 *         对称 ⇒ 那才是经典 ILU 的用武之地）。
 *       ⚠ **与 IC 的差别**：IC 产生**对称**分解（其 M⁻¹ 对称正定）⇒ 与 PCG
 *       兼容；经典模式的 ILU 产生**非对称**分解 ⇒ 与 PCG **数学上不兼容**
 *       （不是"精度差一点"，是前提不成立）。
 *       ⚠ **判定落在消费侧**：通用施加通道（层内接缝 `XfPrec_ApplyRaw`）对 ILU
 *       的**两种模式都忠实施加**；「能不能进 CG 内层」是**消费侧**的策略 ⇒ 由
 *       本入口按预条件器的模式判定 ⇒ 同一码、同样明确失败 ⇒ **绝不静默降级**
 *       成无预条件（0.1.0 纪律不变）⇒ 诊断不被误导。
 * @note **收敛判据**：范数是 **2-范数**；判据用**最终**残差而非"相对初值残差的
 *       下降量"，分母是 **‖b‖₂**（右端范数）——`‖b‖₂ > 0` 时判 `‖r‖₂/‖b‖₂ ≤
 *       tolUsed`；`‖b‖₂ = 0` 时改判**绝对**残差 `‖r‖₂ ≤ tolUsed`。
 *       ⚠ **该绝对分支不具尺度不变性**（把整个问题缩放 1e-12 会改变迭代次数）⇒
 *       跨问题比较迭代数时必须同时看 `tolUsed` 与问题尺度。
 * @note **报告指标是后向误差**：`residRelative` 度量的是 ‖b−Ax‖₂/‖b‖₂，**不等于**
 *       "解已准"；**前向**误差上界 ≈ cond₂(A) × 本值 ⇒ 病态问题上"看着收敛"的解
 *       可能仍有可观偏差。调用方据此判"结果可用"时须自行乘上条件数裕度。
 * @note **迭代上限默认 = n 的依据与后果**：Krylov 维数为 n ⇒ 精确算术下 n 步内
 *       收敛，故默认取 n；**浮点下 n 步可能仍达不到容差** ⇒ 达到上限未收敛是
 *       **合法的数值结果**（`XF_LINALG_NO_CONVERGE`），不是内核错误。
 * @note ⚠ **重启 GMRES 不保证 n 步内收敛**（裁定 209 ⑧ ① · 裁定 210 ③）：本入口
 *       的 GMRES 是**右预条件 + 重启**（restart = 30，属**层内常量**——
 *       `XfIterOpts` 已冻结、**无重启长度槽** ⇒ 新增即破坏性变更 ⇒ 将来若要
 *       开放须走公共头评审 + ABI 重基线）⇒ 上条那条「Krylov 维数为 n ⇒ n 步内
 *       收敛」**只对不重启的 GMRES 成立** ⇒ 重启 GMRES 达到上限仍未收敛是
 *       **合法的数值结果**（`XF_LINALG_NO_CONVERGE`），不是内核错误。
 * @note **不做域校验**：本入口**不**校验 mat / rhs / x 是否属于同一 Analysis ⇒
 *       跨域句柄组合的后果由调用方负责。
 * @see XfMat_Solve(), XfPrecond_Create()
 */
XfStatus XfIter_Solve(XfArena* arena, XfMat mat, XfField rhs, XfField x,
                      const XfPrecond* precond,
                      const XfIterOpts* opts, XfIterReport* report);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`，D-08 裁定 8-4 订正）
 *
 *   入口              失败状态码                                                       出参
 *   --------------- ----------------------------------------------------------- --------
 *   XfIter_Solve    XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /          x 保持原值
 *                   XF_LINALG_PRECOND_APPLIC / XF_LINALG_NO_CONVERGE / XF_OOM /
 *                   XF_OVERFLOW / XF_NOT_IMPLEMENTED
 *
 *  共同纪律：除 `XF_OVERFLOW` 外，**一切失败不写出解场**（`x` 保持调用方原值）；
 *  **但诊断报告照 `XfMat_Solve` 同款回填 `status`**（入口先清零报告，失败时
 *  写入状态码）——这是"失败不写出参"通则的**唯一例外**，且只回填状态码、
 *  **不写"成功值"**（迭代数/残差等在失败时是清零态，不是本次的部分结果）。
 *
 *  状态码严重级（`Core/Status.h` + `src/Core/Service/Status.cpp` 逐码登记）：
 *  · `XF_NOT_IMPLEMENTED` = **MILD**（可忽略，忽略后结果仍可用）
 *  · `XF_LINALG_SHAPE` / `XF_LINALG_PRECOND_APPLIC` / `XF_LINALG_NO_CONVERGE`
 *    = **SERIOUS**（操作失败、内核状态完好、可重试）
 *  · `XF_OOM` / `XF_LINALG_ILL_COND` = **FATAL**（内核状态不可信）
 *  ⇒ **本族不使用 `XF_LINALG_ILL_COND`**：矩阵非 SPD 用 `XF_LINALG_SHAPE`，
 *    否则调用方会丢弃整个 Analysis，而那不是本族错误该有的代价。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_ITER_H */
