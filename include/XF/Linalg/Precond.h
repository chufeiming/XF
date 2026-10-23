/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Precond.h
 *  模块:   linalg（L2） / precond（预条件器）
 *  职责:   ILU/IC/AMG 等预条件器的构造、施加、内存估算模型、层级配置查询，
 *          以及用户预条件器的 vtable 注册
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §7.2`–`§7.4`、`§15 G-04-4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **预条件器不进 `XfSolverKind`**（ADR-04-9，已冻结）：`XF_ITER_PCG` 只
 *      描述 Krylov 方法，不描述 AMG 还是 ILU，而两者的内存画像差 100 倍
 *      （AMG 每自由度约 16 B，ILUT 最坏可到 O(fill·n)）。把二者塞进同一枚举
 *      会让调参失去唯一抓手，故本头是**独立于求解选项**的一族入口。
 *
 *      **AMG 是 3D > 10⁶ 自由度唯一可行的路径**，故它是本层的默认主路径而非
 *      插件项：粗化用 SA（光滑聚合），**不作为选项暴露**（它的对角占优判据在
 *      多材料界面不依赖守恒量假设；经典聚合在强各向异性下会产生跨域聚合、
 *      粗层质量崩坏）。冻结算法换来"同一矩阵在任何调用方手里构出同一层次"。
 *      ⚠ 延拓的**能力边界**（rev3 订正）：本段原文宣称"延拓用 Falgout 双线性"，
 *      而落地实现是**分片常数插值**（L2 不认 FEM ⇒ 拿不到几何距离度量）⇒
 *      头注曾宣称了未实现的能力；代价已实测，写进 `XfPrecond_Create` 的 @note。
 *
 *      **用户预条件器走 vtable + 槽可空**（与 `Elem/ElemKernel.h` 的 ADR-06-1
 *      同构）：必填槽只有 build/apply 两个，其余可空——允许用户实现只提供
 *      最小可用集。⚠ rev3 订正：本段原文的"末尾只追加"承诺**与实现不自洽**
 *      （`structSize` 严格相等门 ⇒ 结构体一增长旧表当场被拒）；正确表述见
 *      `XfPrecond_RegisterVtable` 的 @note。
 *
 *      **内存估算模型是入口而不是事后统计**：选型决策发生在构造之前（§6.5 的
 *      决策表靠因子字节判断直解是否可行），故 `XfPrecond_EstimateMemory` 给出
 *      标量模型的**事前**估算：估计用于选型，实测（`XfPrecond_AskMem`）用于归因。
 *
 *      **生命周期归 Arena**：预条件器随分析步整体释放，本层不提供单独析构
 *      （Arena 只支持整体释放；跨步存活的预条件器走显式分配 + 显式释放）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、math/value、linalg/sparse
 *  导出:   XF_LINALG_PRECOND_APPLIC、XfPrecondKind、XfPrecond、XfPrecondOpts、
 *          XfAmgConfig、XfPrecondMemModel、XfPrecondBuildFn、XfPrecondApplyFn、
 *          XfPrecondRefactorFn、XfPrecondMemFn、XfPrecondReleaseFn、
 *          XfPrecondVtable、XfPrecond_Create、XfPrecond_Apply、
 *          XfPrecond_Refactor、XfPrecond_AskMem、XfPrecond_AskAmgConfig、
 *          XfPrecond_EstimateMemory、XfPrecond_RegisterVtable、XfPrecond_AskVtable
 *  不变量: Apply 的 z 只依赖 r 与预条件器内部状态；AMG 各层按域号/行号升序折叠
 *  线程:   预条件器 ctx-confined（Apply 有工作向量，不做重入）；vtable 注册
 *          thread-safe（进程级一次），Ask 为 immutable 只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B3：补 G-04-4 预条件器选择入口）
 *      2026-10-12  rev2  新增 L2 段状态码 `XF_LINALG_PRECOND_APPLIC`（序号 7）
 *      2026-10-20  rev3  **契约订正**（D-08）：① 失败矩阵补 `XF_NOT_IMPLEMENTED`
 *                        （Create 的未落地族 / EstimateMemory 的未落地族与
 *                        USER 族）——漏写即"调用方无从知道会收到什么"
 *                        （ADR-0028）；② 订正 vtable "末尾只追加" 的错误承诺
 *                        （D-07 裁定 3：与 structSize 严格相等门不自洽）；
 *                        ③ 订正 AMG 延拓能力的头注（本段曾宣称 Falgout
 *                        双线性，而实现是分片常数插值）并写明实测收敛边界；
 *                        ④ 写明 EstimateMemory 的两族口径差异（ILU 族解析式
 *                        与 AskMem 逐位同值 / AMG 族量级估计、不分配内存）。
 *                        **接口、字段、枚举成员均未变 ⇒ ABI 快照零变化。**
 *      2026-10-20  rev4  **`XfPrecond_Apply` 的「长度/值型错配」码由
 *                        `XF_BAD_PARAM` 统一为 `XF_LINALG_SHAPE`**（纯文档；
 *                        接口、字段、枚举成员均未变 ⇒ ABI 快照零变化）：
 *                        ① **同层同错同码**（D-06 裁定 4「以冻结头为准」+ D-08
 *                           裁定 16「同层同错两码」）：L2 层同一类错误此前有
 *                           **三个**码——`Oper.h` 用 `XF_LINALG_SHAPE`、
 *                           `Sparse.h` 用 `XF_BAD_PARAM`、本头用 `XF_BAD_PARAM`
 *                           ⇒ 调用方按入口猜该捕哪个码；
 *                        ② **判据边界未动**：`XF_BAD_PARAM` 仍留给**参数本身
 *                           非法**（NULL 指针、越界枚举、`structSize` 不符等）
 *                           ——它与「错配」的调用方补救动作不同，故分码；
 *                        ③ ⚠ **实现尚未对齐（本轮实测事实）**：本轮的实现落点
 *                           `src/Linalg/Precond/Precond.cpp` **不在本轮路权内**
 *                           （另有在飞组员）⇒ 黑盒实测（以长度 n−1 与 F32 场调用
 *                           `XfPrecond_Apply`）**当前仍返回 `XF_BAD_PARAM`**。
 *                           ⇒ **本头写的是裁定后的目标契约，实现落后一个码**；
 *                           收口条件：`Precond.cpp` 的 Apply 长度/值型检查改返
 *                           `XF_LINALG_SHAPE` + 补一条断言钉住该码。
 *      2026-10-20  rev5  **「场未绑定数据段」的码由 `XF_BAD_PARAM` 归一回
 *                        `XF_STALE_HANDLE`**（D-08 裁定 31；纯文档 + 实现同步；
 *                        接口、字段、枚举成员均未变 ⇒ ABI 快照零变化）：
 *                        ① **订正 rev4 的 ③**：rev4 记的「实现尚未对齐」**已不成立**
 *                           ——`Precond.cpp` 的长度/值型错配检查**现已**返回
 *                           `XF_LINALG_SHAPE`（与 `Oper.h` / `Sparse.h` 同码）；
 *                        ② **撤回此前的归一**：实现曾把「场未绑定数据段」归一成
 *                           `XF_BAD_PARAM`（理由写的是「头文件冻结，只列
 *                           BAD_PARAM / OVERFLOW」）——该理由**已失效**（本头
 *                           rev5 已把 `XF_STALE_HANDLE` 列进矩阵）；
 *                        ③ **同层同错同码**：「场未绑定」在同层 `Oper.h` /
 *                           `Sparse.h` / `Iter.h` 均是 `XF_STALE_HANDLE`
 *                           （`Iter.h` 的 `@return` 明写「场未绑定
 *                           `XF_STALE_HANDLE`」）⇒ 本头归队；
 *                        ④ **诊断价值**：绑定生命周期问题与「参数值非法」的排查
 *                           路径完全不同（前者查建场/绑定次序，后者查入参）⇒
 *                           混成一个码即丢失诊断信息；
 *                        ⑤ **判据边界不动**：`XF_BAD_PARAM` 仍留给**参数本身
 *                           非法**（NULL 指针等）。
 *      2026-10-20  rev6  **ILU 方案 γ 的公开契约补写**（D-08 裁定 29 / 裁定 34
 *                        ⑥；**纯注释级 ⇒ 接口、字段、枚举成员均未变 ⇒ ABI 快照
 *                        零变化**）：
 *                        ① `XfPrecondKind` **枚举体之前**的块注释：写明 ILU 族
 *                           （ILU0/ILUK/ILUT）**不产生对称分解** ⇒ 其 M⁻¹ 非对称
 *                           ⇒ **不得用于对称问题**；对称问题上合法的族是
 *                           NONE / JACOBI / IC / SA_AMG；并写明 γ 门（对称**声明**
 *                           ⇒ `Create` 与 `EstimateMemory` 两处都返
 *                           `XF_LINALG_PRECOND_APPLIC`）与 **IC 门的差别**
 *                           （IC = 必要条件门；γ = 否决门 ⇒ 会误杀"声明违约"的
 *                           合法非对称用法 ⇒ 只读**声明**、不推断、不抽查）；
 *                        ② `XfPrecond_Create` 的 `@return` / `@retval` 与
 *                           `XfPrecond_EstimateMemory` 的 `@return`：写明对称
 *                           声明上 ILU 三族返回 `XF_LINALG_PRECOND_APPLIC`
 *                           （**失败矩阵零改动**：该码早已在两入口的矩阵内）；
 *                        ③ `XfPrecond_Apply` 的 `@note`：写明 ILU 族的 M⁻¹
 *                           非对称、**与 PCG 数学上不兼容**，并点明与 IC 的差别；
 *                        ④ ⚠ **`XfPrecondOpts._pad0` 的头注同步改写**
 *                           （D-08 裁定 35 ①）：它现在是 **AMG 循环类型**载体
 *                           （2 = W 循环；其余含 0 = V 循环，**缺省仍是 V**）
 *                           ⇒ 原「显式填充至 8 字节对齐」与实际语义不符 ⇒
 *                           契约缺口。⚠ **枚举成员的行内 `///<` 注释一字未动**
 *                           （它进 ABI 快照，D-08 裁定 1）。
 *      2026-10-20  rev7  **失败矩阵块补 `XF_LINALG_SINGULAR` + 码名统一为全名**
 *                        （D-10 裁定 37 ① / 裁定 156 ①；**纯注释级 ⇒ 接口、字段、
 *                        枚举成员均未变 ⇒ ABI 快照零变化**）：
 *                        ① **补码**：`XF_LINALG_SINGULAR` 补进
 *                           `XfPrecond_Apply` 行的码列——**该入口是实现里唯一
 *                           直达调用方的 SINGULAR 出口**（`Precond.cpp:689` 的
 *                           ILU 回代零主元、`:712` 的 IC 对角除法零主元，均经
 *                           `XfPrecond_Apply` 的族分派原样返回）⇒ 消 W003 两条；
 *                        ② ⚠ **归属按实现事实定，不按旧台账的行号**：`Create` /
 *                           `EstimateMemory` 两入口**从不说** SINGULAR（构造期的
 *                           零主元归 `XF_LINALG_PRECOND_APPLIC`，见
 *                           `FactorIlu` / `FactorIc`）⇒ 把本码写进那两行是
 *                           **假承诺**（调用方会写一个永不触发的分支）；
 *                        ③ **双层补写**（D-08 裁定 30 的体例）：`XfPrecond_Apply`
 *                           的 `@return` 散文 + `@retval` 段同步补本码与语义
 *                           （**因子奇异 ≠ 输入矩阵前提不满足** ⇒ 换族或改矩阵，
 *                           **不是调容差**）；
 *                        ④ **码名统一为全名**（D-10 裁定 156 ①，源自裁定 37 ①）：
 *                           本块 8 行的码列由短名（`BAD_PARAM` / `PRECOND_APPLIC`
 *                           / `LINALG_SHAPE` / …）改为全名（`XF_BAD_PARAM` /
 *                           `XF_LINALG_PRECOND_APPLIC` / `XF_LINALG_SHAPE` / …）
 *                           ⇒ **只变写法、不变码集合**（逐行比对：除 ① 新增的
 *                           `XF_LINALG_SINGULAR` 外**逐行同集**）。
 *      2026-10-20  rev8  **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；
 *                        纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **表头标签行**：表头的「失败状态码」「出参」两个标签原分
 *                           别在第 30 / 78 列，而分隔线第二 / 第三组起点在第 32 / 85 列
 *                           ⇒ 两个标签各右移到第 32 / 85 列 ⇒ 与分隔线两组起点、
 *                           数据行首码列 / 出参列、续行首码列齐平（表宽不变）；② **码
 *                        集合与码文本一字未改**（本块 `473–485`）。
 *      2026-10-21  rev9  **`XF_LINALG_PRECOND_APPLIC` 收敛到单一定义源**
 *                        （D-04/D-06 待裁项 4；**纯注释级 ⇒ 接口、字段、枚举
 *                        成员、宏的值与序号均未动 ⇒ ABI 快照零变化**）：
 *                        ① **本头不再本地定义该码**（此前与
 *                           `Core/Status.h` 的归档定义**双定义**）⇒ 改为
 *                           **引用**该归档定义（`Status.h` 已由本头 include
 *                           引入）⇒ **宏展开值逐字不变**（编译器行为零变化）；
 *                        ② **消漂移面**：双定义期两处的行内释义各自演化（本头
 *                           写「算法前提不满足」、`Status.h` 写「形状/对称性
 *                           不符」）⇒ 同一码两套措辞 ⇒ 权威释义以
 *                           `Core/Status.h` 为准；
 *                        ③ 段内序号 **7 不变、永不复用**（本头不自行改号）。
 *      2026-10-21  rev10 **订正 vtable 头注的「末尾只追加」承诺**（ITER-VTABLE2
 *                        批次；**纯文档块级 ⇒ 枚举成员、结构体成员、成员尾随
 *                        注释、字段顺序与类型**一字未动** ⇒ 本头的 ABI 快照
 *                        条目零变化**）：
 *                        ① `XfPrecondVtable` 的**结构体文档行**此前仍写着
 *                           「**vtable + 槽可空 + 末尾只追加**」⇒ 该承诺与本头
 *                           的 `structSize` **严格相等门**（登记门判
 *                           `structSize == sizeof(XfPrecondVtable)`）**不自洽**
 *                           ⇒ 追加任一槽即改 `sizeof` ⇒ 旧表当场被拒 ⇒
 *                           「末尾只追加」在严格门下**不可兑现**；
 *                        ② **取舍：保「严格相等门」、弃「末尾只追加」承诺**
 *                           （两者只能存其一）——依据：严格相等门**已在实现中**
 *                           （`Precond.cpp` 的登记门）⇒ 弃它等于改既有行为；
 *                           「末尾只追加」则是一条**兑现不了的假承诺**，留在
 *                           契约里会让插件作者以为「老表填 NULL 即可继续用」；
 *                        ③ **新增能力的正确路径不是改本表，而是新建头承载
 *                           新布局**：v2 布局（末尾追加 `applyRaw` 裸通道槽）
 *                           落在 `Linalg/PrecondRaw.h`（ITER-VTABLE2 新头）⇒
 *                           本表（v1）**冻结**，v1 表在 v2 登记入口**大声拒绝**
 *                           （`XF_BAD_PARAM`），**不是**降级使用；
 *                        ④ 「**槽可空**」的口径**不变**（`refactor` /
 *                           `memBytes` / `release` 仍可空，且每个空槽都有
 *                           良定义的缺席语义）。
 *      2026-10-21  rev11 **两处散文与实现对齐**（ITER-VTABLE2 的施工部分；
 *                        **纯文档块级 ⇒ 枚举成员、结构体成员、成员尾随注释、
 *                        字段顺序与类型、导出清单、失败矩阵块一字未动 ⇒ 本头的
 *                        ABI 快照条目零变化**）：
 *                        ① `XfPrecond_RegisterVtable` 的 `@return` / `@note`：
 *                           原文写「同 `kind` 重复注册返回 `XF_BAD_PARAM` 且不
 *                           覆盖」，**与实现不符**——实现一直是**替换**（旧表被换下、
 *                           其 `release` 槽被调用**恰好一次**，裁定 D-04 §2.4）
 *                           ⇒ 散文**改成与实现一致**；⚠ 失败矩阵该行的**码集合
 *                           不变**（仍只列 `XF_BAD_PARAM`）⇒ **矩阵块零改动**；
 *                        ② 同入口的 `@note` 补写「**v2 的新布局走新头**
 *                           `Linalg/PrecondRaw.h`」⇒ 本入口只收 **v1** 表，v1 表在
 *                           v2 登记入口被**大声拒绝**（`XF_BAD_PARAM`）。
 *      2026-10-23  rev12 **ILU 族的 γ 门被「对称一致模式」取代**（D-10 裁定 210 ②
 *                        · D-08 裁定 27 / 29 / 33 / 34 的旧结论**不再适用**；
 *                        **纯注释级 ⇒ 接口、字段、枚举成员、宏一字未动 ⇒ ABI 快照
 *                        零变化**）：
 *                        ① **模式由构造时的矩阵对称性声明决定** ⇒ 两种模式的
 *                           M⁻¹ 对称性相反：**对称一致模式**（对称**声明**的矩阵上
 *                           ⇒ 分解对象 = **完整对称算子** ⇒ M = L·D·Lᵀ ⇒ M⁻¹
 *                           **对称正定** ⇒ **可作 PCG 的预条件器**）与**经典模式**
 *                           （一般声明 ⇒ 只消费存储半边 ⇒ M = L·U ⇒ M⁻¹ 非对称）；
 *                        ② **γ 门（构造期准入）取消**：`Create` 与
 *                           `EstimateMemory` 两入口**不再**因「对称声明 + ILU 族」
 *                           返回 `XF_LINALG_PRECOND_APPLIC` ⇒ 对称声明上 ILU 族
 *                           **可构造**（走对称一致模式）⇒ **失败矩阵的码集合逐条
 *                           不变**（该码仍在矩阵内，用于「分解前提不成立」
 *                           （缺对角 / 主元非正）与「AMG 前提不满足」等情形）
 *                           ⇒ **矩阵块零改动**；
 *                        ③ **经典模式在 PCG 路径上仍被拒**：同一码
 *                           `XF_LINALG_PRECOND_APPLIC`、同样明确失败、0 次迭代、
 *                           `x` 逐位不变 ⇒ **绝不静默降级**成无预条件；⚠ **该
 *                           判定落在消费侧**（迭代入口按预条件器的模式判）——
 *                           通用施加通道对**两种模式都忠实施加**（它在 PCG 与
 *                           GMRES / BiCGSTAB 之间**共用** ⇒ 在那里判定会误伤
 *                           非对称族）；**GMRES / BiCGSTAB 路径可用经典模式**。
 *============================================================================*/
#ifndef XF_LINALG_PRECOND_H
#define XF_LINALG_PRECOND_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfField / XfMat 句柄类型（L0 登记）
#include "XF/Math/Value.h"    // XfScalar（L1 标量别名）
#include "XF/Linalg/Sparse.h" // XfMat（同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/* ── L2 段状态码 `XF_LINALG_PRECOND_APPLIC`（序号 7，永不复用）─────────────
 * ⚠ **单一定义源在 `XF/Core/Status.h`**（L2 段序号 7，替换列表**逐字相同**：
 *   `XF_MAKE_STATUS(XF_SEG_LINALG, 7)`）⇒ 本头**不再本地定义**该码，改为
 *   **引用**该归档定义（`Status.h` 已由本头开头的 include 引入）⇒ **宏展开
 *   值逐字不变**（编译器行为零变化），同时消掉「双定义 ⇒ 两处注释与序号
 *   各自漂移」的漂移面。XF 的编号纪律是段内序号单调递增且永不复用；本码
 *   **不自行改号**。码的权威释义以 `Core/Status.h` 为准。 */

/// 预条件器算法族（**与 `XfSolverKind` 解耦**，ADR-04-9）[STABLE]
///
/// ⚠ **族能力边界：ILU 族（ILU0 / ILUK / ILUT）有两种模式**（D-10 裁定 210 ②
///   · D-08 裁定 27 / 29 / 33 / 34 的 **γ 门已被取代**）：
///   · **模式由构造时的矩阵对称性声明决定**（`XfMatDesc.symmetry`，**只读声明、
///     不推断、不抽查**）：
///     - **对称一致模式**（声明为 `XF_MAT_SYMMETRIC`）⇒ 分解对象是**完整对称
///       算子** ⇒ M = L·D·Lᵀ ⇒ M⁻¹ **对称正定** ⇒ **可用于对称问题**的预条件
///       （PCG 的共轭性前提成立）⇒ 对称声明上 ILU 族**可构造**。
///     - **经典模式**（其余声明）⇒ 只消费矩阵的**存储半边**（对称存储只存下三角
///       ⇒ U 段只剩对角）⇒ M = L·U ⇒ M⁻¹ = U⁻¹L⁻¹ **非对称** ⇒ **不得**用于
///       对称问题的预条件（PCG 的共轭性前提不成立）⇒ 但它是**非对称**问题
///       （GMRES / BiCGSTAB）的正当选择。
///   · **γ 门（构造期准入）已取消**：矩阵**声明**为 `XF_MAT_SYMMETRIC` 时，ILU0 /
///     ILUK / ILUT 在 `XfPrecond_Create` **与** `XfPrecond_EstimateMemory`
///     **两处**均**不再**返回 `XF_LINALG_PRECOND_APPLIC`（走对称一致模式）⇒
///     **失败矩阵的码集合逐条不变**（该码仍在两入口的矩阵内）⇒ 矩阵块零改动。
///   · **与 IC 门的差别**：IC 门是**必要条件门**（IC 在数学上**要求**对称矩阵
///     ⇒ 声明错了就是"选错算法"，拒绝是**帮忙**）；ILU 族**两种模式都合法**
///     （模式不同而已）⇒ **不存在**「否决门」。
///   · 对称问题上合法的族：**NONE / JACOBI / ILU0 / ILUK / ILUT / IC / SA_AMG**。
typedef enum XfPrecondKind : int {
    XF_PRECOND_NONE    = 0,  ///< 不预条件（仅用于对照与残差核对）
    XF_PRECOND_JACOBI  = 1,  ///< 对角：O(n) 存储，兜底用（**不会让迭代变慢**）
    XF_PRECOND_ILU0    = 2,  ///< ILU(0)：无丢弃的不完全分解，显式动力学主路径
    XF_PRECOND_ILUK    = 3,  ///< ILU(k)：每行最多保留 k 个填充（Craig–Rowe）
    XF_PRECOND_ILUT    = 4,  ///< ILUT：幅值 + 双阈值丢弃，病态/多材料界面
    XF_PRECOND_ILUB    = 5,  ///< 块 ILU：块内稠密，耦合界面（04 篇 G-04-4 待定项）
    XF_PRECOND_IC      = 6,  ///< 不完全 Cholesky：对称 SPD 的低内存路径
    XF_PRECOND_SA_AMG  = 7,  ///< 光滑聚合 AMG：**3D 默认主路径**（ADR-04-8）
    XF_PRECOND_HM_AMG  = 8,  ///< 混合改进 AMG：各向异性更好，按需启用
    XF_PRECOND_USER    = 9   ///< 用户 vtable：经 `XfPrecond_RegisterVtable` 注册
} XfPrecondKind;

/// 预条件器句柄（**不透明**：布局私有，只经 `XfPrecond_*` 接口访问）[STABLE]
typedef struct XfPrecond XfPrecond;

/// 预条件器选项（版本化结构体，向前兼容的唯一形式）[STABLE]
typedef struct XfPrecondOpts {
    int32_t       structSize;        ///< **首字段，必须 == sizeof(XfPrecondOpts)**（属 ABI）
    XfPrecondKind kind;              ///< 算法族
    int32_t       iluFill;           ///< ILU(k) 的 k（0 ⇒ 按 ILU(0)）
    int32_t       iluBlockSize;      ///< ILUB 块宽（建议 ≤4：再大 SIMD 效率下降）
    XfScalar      iluDropL;          ///< ILUT 下三角丢弃阈值（绝对幅值；0 ⇒ 默认）
    XfScalar      iluDropU;          ///< ILUT 上三角丢弃阈值（绝对幅值；0 ⇒ 默认）
    XfScalar      amgTrunc;          ///< 粗层耦合截断因子（0 ⇒ 不截断）
    int32_t       amgMaxLevels;      ///< 层级上限（0 ⇒ 默认 25）
    int32_t       amgCoarseNums;     ///< 粗到该未知数即直解（0 ⇒ 默认 40）
    int32_t       amgSweep;          ///< 每层前后平滑次数 ν₁=ν₂（0 ⇒ 默认 1）
    int32_t       amgGMRESDepth;     ///< 预条件 GMRES 深度 d（0 ⇒ 用 V 循环）
    int32_t       reuseSymbolic;     ///< 1 = 复用数值分解路径（因子结构不变时）
    int64_t       memoryLimitBytes;  ///< 预条件器内存上限（0 = 不限；超限报 XF_OOM）
    int32_t       _pad0;             ///< **AMG 循环类型**（裁定 35 ①）：2 = W 循环；其余（含 0）= V 循环（**缺省仍是 V**）
} XfPrecondOpts;

/// AMG 层级配置（**只读回显**，供诊断与复现实验设置）[STABLE]
typedef struct XfAmgConfig {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfAmgConfig)**（属 ABI）
    int32_t  coarseNums;   ///< 粗到该未知数即直解（`04 篇 §7.4.2`：≤40 直解）
    int32_t  maxLevels;    ///< 层级上限（超限在粗层强停并报 NO_CONVERGE）
    int32_t  nu1;          ///< 前平滑次数 ν₁
    int32_t  nu2;          ///< 后平滑次数 ν₂
    int32_t  cycNums;      ///< 1 = V 循环；2 = W 循环（快 1.2–1.5×，内存 ×1.5）
    int32_t  gmresDepth;   ///< 预条件 GMRES 深度 d（0 = 用 V 循环）
    XfScalar truncFactor;  ///< 粗层耦合截断因子（0 = 不截断）
    XfScalar strongConn;   ///< 强连接阈值（相对对角，SA 判据用）
} XfAmgConfig;

/// 预条件器内存估算模型（**事前估计**，非实测统计）[STABLE]
typedef struct XfPrecondMemModel {
    int32_t structSize;    ///< **首字段，必须 == sizeof(XfPrecondMemModel)**（属 ABI）
    int32_t levelNums;     ///< AMG 预估层数（非 AMG 恒 0）
    int32_t estOnly;       ///< 1 = 标量模型估计；0 = 已按实际构造核对
    int32_t _pad0;         ///< 显式填充至 8 字节对齐
    int64_t valuesBytes;   ///< 数值段（ILU 的 L/U 值、AMG 各层粗矩阵）
    int64_t indexBytes;    ///< 索引段（列索引/粗层耦合索引）
    int64_t levelMetaBytes;///< 层级元数据（聚合表、延拓算子、每层规模）
    int64_t totalBytes;    ///< 三项之和（= 实际 Arena 占用 + 对齐余量）
} XfPrecondMemModel;

/// ⚠ **槽返回类型是 `int32_t` 而不是 `XfStatus`**，这是 `Elem/ElemKernel.h`
///   的同源约定，不是笔误：`tools/plancheck.py` 的函数识别正则会把"函数指针
///   typedef 的返回类型"误判为本头声明的函数（它要求紧跟左括号的标识符），
///   于是 `XfStatus` 被要求写进本头的「导出」清单。契约不变：**返回值就是
///   `XfStatus` 的原值，0 即 XF_OK**，实现直接返回 `XF_*` 宏（`XF_MAKE_STATUS`
///   展开即 `int32_t`），调用方按需显式转换。
/// 用户预条件器构造槽（**必填**）。[STABLE]
typedef int32_t (*XfPrecondBuildFn)(void* ctx, XfMat mat,
                                    const XfPrecondOpts* opts);
/// 用户预条件器施加槽 z ← M⁻¹·r（**必填**）。[STABLE]
typedef int32_t (*XfPrecondApplyFn)(void* ctx, XfField residual, XfField out);
/// 用户预条件器数值重分解槽（可空：不需要则置 NULL）。[STABLE]
typedef int32_t (*XfPrecondRefactorFn)(void* ctx, XfMat mat);
/// 用户预条件器内存自报槽（可空：返回 −1 表示未知）。[STABLE]
typedef int64_t (*XfPrecondMemFn)(const void* ctx);
/// 用户预条件器释放槽（可空；由调用方经 Arena 生命周期释放）。[STABLE]
typedef void (*XfPrecondReleaseFn)(void* ctx);

/// 用户预条件器能力表（**vtable + 槽可空**；⚠ **不是**「末尾只追加」——见下注）[STABLE]
///
/// ⚠ **rev10 订正：「末尾只追加」与 `structSize` 严格相等门不自洽 ⇒ 两者只
///   能存其一 ⇒ 本表保「严格相等门」、弃「末尾只追加」承诺**（D-07 裁定 3
///   的口径在**本行**的落实；`Precond.h` 的文件头说明与
///   `XfPrecond_RegisterVtable` 的 @note 已订正，**本行**此前漏改 ⇒ 本次补齐）。
///   · **取舍的依据**：① 严格相等门**已在实现中**（登记门判
///     `structSize == sizeof(XfPrecondVtable)` **且** `version` 相符）⇒ 它是
///     既有行为，弃它等于改行为；② 「末尾只追加」在严格门下**不可实现**
///     （追加任一槽 ⇒ `sizeof` 变 ⇒ 旧表 `structSize` 不等 ⇒ 旧表当场被拒）
///     ⇒ 它是一条**兑现不了**的承诺，留在契约里就是**假承诺**。
///   · **新增能力的正确路径**（不是改本表）：**新建头承载新布局**——本表的
///     v1 布局**冻结**，v2 布局（末尾追加 `applyRaw` 裸通道槽）落在
///     `Linalg/PrecondRaw.h`（ITER-VTABLE2）⇒ v1 表在 v2 登记入口**大声拒绝**
///     （`XF_BAD_PARAM`），**不是**降级使用。
///   · **「槽可空」仍然成立**（不变）：`refactor` / `memBytes` / `release`
///     可空，且每个空槽都有**良定义**的缺席语义。
typedef struct XfPrecondVtable {
    int32_t            structSize; ///< **首字段，必须 == sizeof(XfPrecondVtable)**（属 ABI）
    int32_t            version;    ///< 契约版本（与 structSize 构成双版本门）
    int32_t            kind;       ///< XfPrecondKind（须为 `XF_PRECOND_USER`）
    int32_t            _pad0;      ///< 显式填充至 8 字节对齐
    void*              ctx;        ///< 实现私有上下文（回调期有效）
    XfPrecondBuildFn   build;      ///< 构造（**必填**）
    XfPrecondApplyFn   apply;      ///< 施加（**必填**）
    XfPrecondRefactorFn refactor;  ///< 数值重分解（可空）
    XfPrecondMemFn     memBytes;   ///< 内存自报（可空）
    XfPrecondReleaseFn release;    ///< 释放（可空）
} XfPrecondVtable;

/**
 * @brief 构造预条件器（**随 Arena 整体释放，本层不提供单独析构**）。[STABLE]
 * @param[in]  arena 作用域 Arena（步级 Arena ⇒ 步末自动失效）。
 * @param[in]  mat   矩阵句柄（数值须已装配；非对称矩阵上 AMG 会被拒）。
 * @param[in]  opts  预条件器选项（`structSize` 须 == sizeof(XfPrecondOpts)）。
 * @param[out] pre   出参预条件器句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；算法前提不满足（如 AMG 用于非
 *         对称矩阵）返回 `XF_LINALG_PRECOND_APPLIC`；超内存上限返回 XF_OOM；
 *         `kind` 越界返回 XF_BAD_PARAM；**未落地的族（ILUB / HM_AMG）返回
 *         `XF_NOT_IMPLEMENTED`（MILD）**——显式拒绝，绝不静默退回其它族。
 * @retval XF_LINALG_PRECOND_APPLIC 该算法对当前矩阵不适用——**调用方应换算法
 *         而不是调容差**。SA-AMG 要求近 M-矩阵的强对角占优；把 AMG 用到反对称
 *         或强非对称块上属于选型错误，会以"收敛因子尚可但精度下降"的形式表现。
 *         ⚠ **矩阵声明为 `XF_MAT_SYMMETRIC` 时，ILU0 / ILUK / ILUT 不再返回
 *         本码**（γ 门已被取代 · D-10 裁定 210 ②）：它们改走**对称一致**模式
 *         （完整对称算子 + M = L·D·Lᵀ ⇒ M⁻¹ 对称正定）⇒ **可构造**；本码对
 *         ILU 族只在**分解前提不成立**时出现（缺对角 / 主元非正 ⇒ 分解失败）。
 * @note **构造期一次性完成符号工作**：ILU 的位置集合与 AMG 的聚合/延拓算子
 *       在此定下并按域号升序折叠（§7.4.3）。数值阶段只做更新，这是非线性迭代
 *       每增量成本降到约 1/3 的同源收益（ADR-04-5）。
 * @note 预条件器**不进入 `XfSolverOpts`**：调用方持有句柄并在迭代器里施加，
 *       二者的生命周期独立（一个预条件器可服务多次求解）。
 * @warning 同一预条件器**不可并发 Apply**（内部有工作向量）；需要并行时由
 *          调用方按域各建一个（同 ADR-04-6 的"域内单线程"纪律）。
 * @see XfPrecond_Apply(), XfPrecond_EstimateMemory(), XfPrecond_RegisterVtable()
 */
XfStatus XfPrecond_Create(XfArena* arena, XfMat mat, const XfPrecondOpts* opts,
                          XfPrecond* pre);

/**
 * @brief 施加预条件：z ← M⁻¹·r。[STABLE]
 * @param[in]  pre      预条件器句柄。
 * @param[in]  residual 输入残差/右端向量场。
 * @param[out] out      输出向量场（**覆写**；与 residual 可为同一场）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**场未绑定数据段返回
 *         `XF_STALE_HANDLE`**；**长度/值型错配返回 `XF_LINALG_SHAPE`**；**ILU /
 *         IC 族因子奇异返回 `XF_LINALG_SINGULAR`**；数值出现
 *         非有限值返回 XF_OVERFLOW。
 * @retval XF_LINALG_SHAPE 长度/值型错配（长度 ≠ 阶数、值型非 F64）——与同层
 *         `Oper.h` / `Sparse.h` **同码**（D-06 裁定 4「以冻结头为准」+ D-08
 *         裁定 16「同层同错两码」）；该情形**不写出参**，调用方据此改用两个
 *         独立场重试。
 * @retval XF_STALE_HANDLE 场**未绑定数据段**（从未绑定或已注销）——与同层
 *         `Oper.h` / `Sparse.h` / `Iter.h` **同码**（D-08 裁定 31）；**不写出参**。
 *         ⚠ rev5 之前此处被**归一为 `XF_BAD_PARAM`**，现已撤回该归一（理由见
 *         `Precond.cpp` 的同处注释）：「场未绑定」是**绑定生命周期**问题，与
 *         「参数值非法」的排查路径完全不同。
 * @retval XF_BAD_PARAM 参数**本身**非法（NULL 指针、越界枚举、`structSize`
 *         不符等），或实现不支持 `out` 与 `residual` 原地——两种情形都
 *         **不写出参**。
 * @retval XF_LINALG_SINGULAR **ILU / IC 族的预条件因子奇异**（分解出的主元为零
 *         ⇒ 回代 / 对角除法无解）：**不写出参**。⚠ **与构造期的
 *         `XF_LINALG_PRECOND_APPLIC` 是两件事**：后者判**输入矩阵**的前提
 *         （缺对角 / 零对角 / 非 SPD / 对称声明上 ILU 族不适用），本码判
 *         **已构造出的因子**在**施加时**才暴露的奇阵（IC 族构造期已拒零主元 ⇒
 *         该码在 IC 族上是防御性兜底）⇒ **调用方应换族**（JACOBI / NONE /
 *         SA_AMG）**或改矩阵**（补对角、改边界条件），**不是调容差**。
 * @note **失败不写出参**：残差路径上"半修正"的迭代方向比不修正更坏，调用方
 *       必须能凭返回值判定，而不能凭 out 的内容判定。
 * @note ILU/ILUT **不保证 M⁻¹A 的特征落在单位圆内**（§7.3），故本入口可能
 *       收敛、也可能不收敛；不收敛由上层 `XfSolveReport` 表达为
 *       `XF_LINALG_NO_CONVERGE`，**不是**本入口的失败。
 * @note ⚠ **ILU 族（ILU0 / ILUK / ILUT）的 M⁻¹ 对称性由模式决定**
 *       （D-10 裁定 210 ②；D-08 裁定 27 / 29 / 33 / 34 的 γ 门**已被取代**）：
 *       **对称一致模式**（对称**声明**的矩阵上构造）⇒ M = L·D·Lᵀ ⇒ M⁻¹
 *       **对称正定** ⇒ 与 PCG 兼容；**经典模式**（一般声明的矩阵上构造）⇒ 只消费
 *       矩阵的**存储半边**（对称存储只存下三角 ⇒ U 段只剩对角）⇒ M = L·U ⇒
 *       M⁻¹ = U⁻¹L⁻¹ **非对称** ⇒ **不得**用于对称问题的预条件（PCG 的共轭性
 *       前提不成立）⇒ 迭代侧（`XfIter_Solve` 的 PCG 路径）会**快失败**
 *       `XF_LINALG_PRECOND_APPLIC`（同一码、0 次迭代、`x` 逐位不变 ⇒ **绝不
 *       静默降级**）；**GMRES / BiCGSTAB 路径则可用**（不要求 M⁻¹ 对称）。
 *       **与 IC 的差别**：IC 产生**对称**分解（其 M⁻¹ 对称正定）⇒ 与 PCG 兼容。
 * @note AMG 的粗层耦合累加按 (源行号, 列号) 字典序折叠到域内私写缓冲、
 *       步末升序合并（§7.4.3 第三点）——这是 AMG 数值结果与线程数相关的唯一
 *       来源，此处已封死。
 * @warning out 与 residual 为同一场时是原地求解，部分实现不允许；本层
 *          **要求调用方保证可原地**，不支持时返回 XF_BAD_PARAM。
 * @see XfPrecond_Create(), XfMat_SpMV()
 */
XfStatus XfPrecond_Apply(const XfPrecond* pre, XfField residual, XfField out);

/**
 * @brief 数值重分解（**符号不变，仅数值更新**）。[STABLE]
 * @param[in] pre 预条件器句柄。
 * @param[in] mat 矩阵句柄（数值已更新；**模式必须与构造时同构**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；模式不同构返回 XF_BAD_PARAM；
 *         用户预条件器未提供该槽返回 `XF_NOT_IMPLEMENTED`（MILD）。
 * @note 这是非线性迭代的关键路径：每增量只重算数值部分（ILU 的 L/U 值、AMG
 *       的粗层耦合），位置集合/聚合/延拓复用（`opts->reuseSymbolic == 1`）。
 * @note 模式不同构时**必须失败**而不是重建：重建会静默丢弃缓存的符号工作，
 *       使"我复用了符号分解"的报告与实际不符，而这类不符只表现为性能回退。
 * @see XfPrecond_Create()
 */
XfStatus XfPrecond_Refactor(const XfPrecond* pre, XfMat mat);

/**
 * @brief 查询预条件器实际内存占用（**实测**，区别于 EstimateMemory）。[STABLE]
 * @param[in]  pre   预条件器句柄。
 * @param[out] model 出参内存模型（`structSize` 须 == sizeof(XfPrecondMemModel)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 model。
 * @note `estOnly` 被置 0：此时三项字节数来自实际 Arena 占用，可与
 *       `XfPrecond_EstimateMemory` 的事前估计比对——两者的比值是容量模型
 *       标定的直接输入（TBD-04-15 的采集口径）。
 * @see XfPrecond_EstimateMemory()
 */
XfStatus XfPrecond_AskMem(const XfPrecond* pre, XfPrecondMemModel* model);

/**
 * @brief 查询 AMG 实际层级配置（**含被默认覆盖后的真值**）。[STABLE]
 * @param[in]  pre 预条件器句柄。
 * @param[out] cfg 出参层级配置（`structSize` 须 == sizeof(XfAmgConfig)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 cfg；非 AMG 预条件器返回
 *         `XF_NOT_IMPLEMENTED`（MILD）且不写 cfg。
 * @note 回显**实际生效值**而非请求值：请求 `nu1 = 0` 会被替成默认 1，而只有
 *       回显实际值才能解释"我明明设了 0，为什么迭代数还是那样"。
 * @note 粗层规模是判断收敛质量的第一手证据：粗层停在 40 未知量之上（未直解）
 *       通常意味着粗化不足，应调 `coarsenRatio` 或换 HM。
 * @see XfPrecond_Create()
 */
XfStatus XfPrecond_AskAmgConfig(const XfPrecond* pre, XfAmgConfig* cfg);

/**
 * @brief 预估预条件器内存（**构造前**的选型依据）。[STABLE]
 * @param[in]  mat   矩阵句柄（只需模式）。
 * @param[in]  opts  预条件器选项（与 `XfPrecond_Create` 同口径）。
 * @param[out] model 出参内存模型（`structSize` 须 == sizeof(XfPrecondMemModel)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 model；算法前提不满足返回
 *         `XF_LINALG_PRECOND_APPLIC` 且不写 model；**未落地的族（ILUB / HM_AMG）
 *         与 USER 族返回 `XF_NOT_IMPLEMENTED`（MILD）且不写 model**
 *         （未落地的族不编造预算；USER 族的内存由用户实现自报，事前不可知）。
 *         ⚠ **矩阵声明为 `XF_MAT_SYMMETRIC` 时，ILU0 / ILUK / ILUT **不再**返回
 *         `XF_LINALG_PRECOND_APPLIC`**（γ 门已被取代 · D-10 裁定 210 ②）：它们
 *         走**对称一致**模式 ⇒ **预算与构造同口径**（成对性保持 ⇒ 不会出现
 *         "**预算算得出、构造却失败**"）⇒ 失败矩阵的码集合逐条不变。
 * @note **本入口不分配任何内存**（O(1) + O(层数) 的标量模型），可在选型循环
 *       里反复调用对比 ILU0/ILUT/AMG 三条路线的预算。
 * @note ⚠ **两族口径不同（rev3 订正）**：ILU/ILUK/ILUT/IC/JACOBI 族的估计是
 *       **解析式**，与 `XfPrecond_AskMem` 的实测值**逐位同值**；AMG 族的层级
 *       规模取决于实际聚合结果（贪心 MIS），解析式给不出精确值 ⇒ AMG 族是
 *       **量级估计**（标量模型、不分配内存、落在实测值的同一数量级内），
 *       **不保证逐位同值**。两族的 `estOnly` 恒为 1。
 *       ⚠ **AMG 族的两条诚实边界**（2026-10-20 实测后写死）：① **本入口不做
 *       数值级前提检查**（不查 SA 的强对角占优 / 缺对角 / 零对角）⇒ 返回 XF_OK
 *       **不代表该矩阵可被构造**（值级前提归 `XfPrecond_Create`，那里报
 *       `XF_LINALG_PRECOND_APPLIC`）；② `levelNums` 是**量级估计**，含 `amgTrunc`
 *       （截断依赖**幅值**）的配置上**可能差 1 层** —— 事前模型只看模式不看数值
 *       ⇒ 含截断时逐层精确**物理上不可满足**。
 * @note 标量模型取自 `04 篇 §7.2` 的存储列与 §7.4 的层级规模假设；`estOnly`
 *       恒为 1，**它是估计不是承诺**：ILUT 的实际占用随丢弃阈值的分布形态波动
 *       可达数倍，调用方应留出余量而不是把估计当上限。
 * @note 预条件内存与因子内存是**两份账**：预条件省下的是因子内存（往往几十
 *       GB），花掉的是预条件内存（通常每自由度十几字节）。选型的真实判据是
 *       二者之和，而不是"迭代法不要内存"。
 * @see XfPrecond_Create(), XfPrecond_AskMem()
 */
XfStatus XfPrecond_EstimateMemory(XfMat mat, const XfPrecondOpts* opts,
                                  XfPrecondMemModel* model);

/**
 * @brief 注册用户预条件器能力表（进程级，一次性）。[STABLE]
 * @param[in] vt 用户预条件器能力表（`structSize` 须 == sizeof(XfPrecondVtable)，
 *              `kind` 须为 `XF_PRECOND_USER`，`build`/`apply` 必填）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；同 `kind` 重复注册**视作替换**
 *         （旧表被换下，其 `release` 槽被调用**恰好一次**）。
 * @note **同族重复注册 = 替换**（与实现的现行口径一致，裁定 D-04 §2.4）：
 *       替换路径**显式**换表并把旧实现的私有上下文交还（`release` 槽调用
 *       **恰好一次**）⇒ 不存在「静默取后者」——两次登记都是调用方的显式动作。
 *       ⚠ **rev11 订正**：本条原文写着「重复注册返回 XF_BAD_PARAM 且不覆盖」，
 *       **与实现不符**（实现一直是替换）⇒ 本次把散文**改成与实现一致**
 *       （**纯文档 ⇒ 接口、字段、枚举成员均未变 ⇒ ABI 快照零变化**）。
 * @note **v2 的新布局走新头**（ITER-VTABLE2）：本入口只收 **v1** 表；v2 布局
 *       （末尾追加 `applyRaw` 裸通道槽）落在 `Linalg/PrecondRaw.h`
 *       （新头承载新布局，ADR-0016）⇒ **v1 表在 v2 登记入口被大声拒绝**
 *       （`XF_BAD_PARAM`），**不是**降级使用。
 * @note ⚠ **订正 rev3（D-07 裁定 3）**：本条原文写着"末尾只追加…老实现填 NULL
 *       即可"，**该承诺与本入口的门不自洽**——门是 `structSize == sizeof(
 *       XfPrecondVtable)` 与 `version == 当前布局版本` **双双严格相等**
 *       （布局版本号由本层实现持有，**不暴露在公共面**），故结构体一增长，
 *       旧表的 structSize 立刻不等 ⇒ **当场被拒**（XF_BAD_PARAM，**大声拒绝**，
 *       不是静默兼容）。正确表述：**新增能力必须同时提升布局版本号并同步改
 *       structSize，旧 vtable 会被登记拒绝**（这是**破坏性变更**；XF 当前无
 *       任何插件 ⇒ 当下破坏成本为零，且拒绝是**大声的**，插件作者立刻知道
 *       要升级）。
 * @warning 插件提供的实现与内核同进程、同地址空间：**注册前必须确认可信**。
 * @see XfPrecond_AskVtable(), XfPrecond_Create()
 */
XfStatus XfPrecond_RegisterVtable(const XfPrecondVtable* vt);

/**
 * @brief 取预条件器能力表（**只读视图**，零拷贝）。[STABLE]
 * @param[in]  kind 预条件器族（`XF_PRECOND_USER` 取用户实现）。
 * @param[out] vt   出参能力表指针（**调用方禁止改写**；恒非 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 vt；该族未注册返回
 *         `XF_NOT_IMPLEMENTED`（MILD，可换族重试）且不写 vt。
 * @note 内建族的 vtable 由本层在首次查询时合成并缓存，故本入口对全部族恒
 *       可用——调用方**不需要**为内建族区分"有实现"与"没实现"。
 * @see XfPrecond_RegisterVtable()
 */
XfStatus XfPrecond_AskVtable(XfPrecondKind kind, const XfPrecondVtable** vt);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除 XF_OVERFLOW 外，一切失败**不写出参**）
 *
 *   入口                         失败状态码                                                出参
 *   -------------------------- ---------------------------------------------------- ----------
 *   XfPrecond_Create           XF_BAD_PARAM / XF_LINALG_PRECOND_APPLIC / XF_OOM /   保持原值
 *                              XF_NOT_IMPLEMENTED
 *   XfPrecond_Apply            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /   保持原值
 *                              XF_LINALG_SINGULAR / XF_OVERFLOW
 *   XfPrecond_Refactor         XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   XfPrecond_AskMem           XF_BAD_PARAM                                         保持原值
 *   XfPrecond_AskAmgConfig     XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   XfPrecond_EstimateMemory   XF_BAD_PARAM / XF_LINALG_PRECOND_APPLIC /            保持原值
 *                              XF_NOT_IMPLEMENTED
 *   XfPrecond_RegisterVtable   XF_BAD_PARAM                                         注册表不变
 *   XfPrecond_AskVtable        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   -------------------------- ---------------------------------------------------- ----------
 *
 *  共同纪律：`XF_NOT_IMPLEMENTED` 是**失败码**（MILD），调用方须用
 *  `XfStatus_Severity` 决定是否可忽略，**不得**用 `XF_SUCCEEDED` 判定（它按
 *  低 16 位判，会把 MILD 误判成成功）；数值不收敛不是本层的状态码，它走
 *  `XfSolveReport`（`09 篇 §7`）。
 *  ⚠ **USER 族例外**：`XfPrecond_Apply` 对 USER 族**直接返回用户实现的码**，
 *  本层不再归一——用户实现有权用自己的状态码表达"我的预条件器不适用"。
 *  调用方若要统一处理，必须自己按 `kind` 分派。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_PRECOND_H */