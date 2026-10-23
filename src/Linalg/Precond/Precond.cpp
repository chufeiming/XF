/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Precond/Precond.cpp
 *  模块:   linalg（L2 线代） / precond（预条件器 · 真实实现）
 *  职责:   实现 Precond.h 的 8 个入口：NONE / JACOBI / ILU0 / ILUK / ILUT / IC 的构造与施加、
 *          USER vtable 通道（**含 v2 布局的裸通道**）、内存估算模型与 AMG 配置回显
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **落地族**：NONE、JACOBI、ILU0、ILUK、ILUT、IC、**SA_AMG**；**未落地族**：
 *      ILUB、HM_AMG 恒返 XF_NOT_IMPLEMENTED（MILD），**绝不静默退回 ILU(0)**。
 *
 *      **矩阵取数走 L2 内部接缝**：Sparse.h 公共面**没有**模式取数入口 ⇒ 走
 *      XfCsr_PatternView / XfCsr_ValueView（同层兄弟模块共享 Sparse 的 CSR 内核）。
 *
 *      **场取数走 L0 的可写视图**（ADR-0025/0026）：Apply 的 out 是 @param[out]
 *      ⇒ 取 Core/Field.h 的 XfField_ViewMut；未绑定数据段的场按 XF_BAD_PARAM 拒。
 *
 *      **对称矩阵按存储的那一半参与计算**：Sparse 存储契约是 XF_MAT_SYMMETRIC
 *      只存下三角（`Sparse.h`），L2 各层一律"按存储的一半参与计算、不镜像
 *      上三角"（`Oper.h` 的 SpMV 同款约定）。IC 按**对称**矩阵做不完全 Cholesky；
 *      **ILU 族在对称声明的矩阵上改走「对称一致」模式**（2026-10-22 · ILU 可用于
 *      PCG）：分解对象 = 对称补全后的完整算子，施加 = M⁻¹ = L⁻ᵀD⁻¹L⁻¹ ⇒ M = L·D·Lᵀ
 *      **对称**、D > 0 ⇒ **正定** ⇒ CG 的共轭性前提成立；一般声明的矩阵上仍是
 *      **经典 ILU**（LU 形式 ⇒ M⁻¹ 非对称）⇒ 供 BiCGSTAB / GMRES 用，**不得**进 CG
 *      内层（接缝 `XfPrec_ApplyRaw` 快失败）。⚠ **契约变更**：公共头 rev6/rev7 的
 *      「ILU 族不产生对称分解 ⇒ 对称声明上被拒」两段**与本实现不再自洽** ⇒ 公共头
 *      由**负责人**改（本组无权改公共面目录）。
 *
 *      **族内语义**：L 模式 = A 严格下三角模式；U 模式 = A 上三角模式 + 每行至多 fillLimit 个**填充元**（只落 U 侧；|值| 降序、并列取列号小者）。
 *
 *      **确定性**：消元与回代按行号升序、行内列号升序串行，无并行归约树、无哈希
 *      序遍历、无 RNG。**失败语义**：除 XF_OVERFLOW 外一切失败不写出参；零主元/
 *      缺对角报 XF_LINALG_PRECOND_APPLIC；**不得**让除零产生 inf/NaN 混进迭代器。
 *      **存储**全走 XfArena（随分析步整体释放），无裸 new/delete。**Apply 的错配
 *      码**（长度/值型）：`XF_LINALG_SHAPE`（与同层 `Oper.h`/`Sparse.h` **同码**，
 *      D-06 裁定 4 + D-08 裁定 16）；参数本身非法仍是 `XF_BAD_PARAM`。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond、linalg/precond-raw、linalg/sparse、core/mem、core/status、
 *          core/handle、core/field
 *  导出:   XfPrecond_Create、XfPrecond_Apply、XfPrecond_Refactor、XfPrecond_AskMem、
 *          XfPrecond_AskAmgConfig、XfPrecond_EstimateMemory、XfPrecond_RegisterVtable、XfPrecond_AskVtable
 *  不变量: 构造结果与线程数无关；Apply 只依赖 r 与内部状态；失败不写出参；ILUB/SA_AMG/HM_AMG 恒返回 XF_NOT_IMPLEMENTED 且不退回其它族；
 *          AskMem 与 EstimateMemory 的 totalBytes 恒等于三项之和；USER 族（v2 布局）的裸通道与场级通道**逐位相同**（同源 ⇒ 构造性事实）
 *  线程:   预条件器 ctx-confined（Apply 有内部工作向量，不可并发施加）；vtable
 *          注册 thread-safe（进程级一次）
 *------------------------------------------------------------------------------
 *  生成:   本文件为手写真实实现（非 gen_stub.py 生成）：生成器拒绝覆盖手写文件；
 *          Precond/Stub.cpp 由接线方删除
 *  变更:
 *      2026-10-19  rev1  初版（ILU 族 / IC / JACOBI / NONE / USER 通道 + 内存
 *                        估算模型 + AMG 配置回显）
 *      2026-10-20  rev2  **落地 XF_PRECOND_SA_AMG**（光滑聚合 AMG）：SA 判据的
 *                        贪心最大独立集聚合 + 分片常数插值 + Galerkin 粗层算子
 *                        + 对称 Gauss–Seidel 平滑 + V 循环（gmresDepth>0 时走
 *                        FGMRES(d)）；**真正读取** amgMaxLevels / amgCoarseNums /
 *                        amgSweep / amgGMRESDepth / amgTrunc 五个选项（G10 登记
 *                        消零）；AskAmgConfig 回显实际生效值。诚实边界与后续项
 *                        见命名空间内"AMG"段落的文件头说明。
 *      2026-10-20  rev3  **AMG 族的 EstimateMemory 改为"事前标量模型"**
 *                        （D-08 口径订正 / 负责人裁定）：
 *                        ① 删掉原来的**试算式**实现（临时 Arena + 真跑一遍
 *                           层级）——它与冻结头「本入口**不分配任何内存**
 *                           （O(1) + O(层数) 的标量模型）」的注记**正面冲突**，
 *                           且让本入口变成最贵的入口（与 Create 同量级），
 *                           选型循环里反复调用不可接受；
 *                        ② 新增 `PlanAmgScalar` / `FillAmgScalarModel`：
 *                           只依赖 n、模式非零元数、对角元个数、对称性与选项，
 *                           **零分配、零数值**，层数按粗化比假设推（假设取值与
 *                           依据写在 kAmgRatioFirst / kAmgRatioDeep /
 *                           kAmgCoarseRowGrow 三个常量处）；
 *                        ③ **行为变化（登记）**：AMG 族的估计**不再**与 AskMem
 *                           逐位同值（头注 rev3 明写 AMG 族是"量级估计……
 *                           不保证逐位同值"），也**不再**做"数值级前提"检查
 *                           （SA 强对角占优 / 零对角 ⇒ 头注"只需模式"，
 *                           值级前提归 Create 报 XF_LINALG_PRECOND_APPLIC）；
 *                        ④ 其它族（NONE/JACOBI/ILU0/ILUK/ILUT/IC）的
 *                           EstimateMemory 口径**一字未动**（与 AskMem 逐位同值
 *                           的既有判据继续成立）。
 *      2026-10-20  rev4  **`XfPrecond_Apply` 的长度/值型错配改报
 *                        `XF_LINALG_SHAPE`**（原为 `XF_BAD_PARAM`）：`Precond.h`
 *                        rev4 已按 D-06 裁定 4「同层同错同码」+ D-08 裁定 16 把
 *                        该两条写进失败矩阵 ⇒ **头与实现口径对齐**（此前是本轮
 *                        唯一的契约/实现落差）。参数本身非法（NULL 指针、越界
 *                        枚举、**未绑定数据段**）仍为 `XF_BAD_PARAM`。
 *      2026-10-20  rev5  **增补层内私有接缝** `XfPrec_ApplyRaw` /
 *                        `XfPrec_Describe`（裸缓冲施加，供 Iter 族的 PCG；公共
 *                        面零变化 ⇒ ABI 快照零变化）。
 *      2026-10-20  rev6  **AMG 收敛品质改造**（队列项 `AMG-QUALITY`）：
 *                        ① 聚合由**贪心最大独立集**改为**角点感知独立集**
 *                           （角点伙伴参与排斥 ⇒ 2D 格点上是 2×2 箱、密度 1/4；
 *                           实测 4²…48² 恒为 0.250 且成员数恒为 4）；
 *                        ② 延拓由**分片常数**改为**代数双线性**（Falgout 风格
 *                           的无几何代数化；轴结构不成立时退回分片常数）；
 *                        ③ 粗层算子由 QᵀAQ 改为通用的 **PᵀAP**（P 存于层内，
 *                           含转置 Pᵀ 供 Galerkin 按「细行号升序」折叠）；
 *                        ④ 新增 **W 循环**（循环型经 `_pad0` 槽位可达；公共
 *                           头**未改**，选项提案见证据文档）；
 *                        ⑤ 抽出 `AmgCoarseCorrect`（层内）供品质探针直呼 ⇒
 *                           判据量的是内核真实算子；
 *                        ⑥ 事前标量模型的粗化比假设同步更新
 *                           （kAmgRatioFirst 2 → 4）。
 *                        **实测**：一阶模态的单步 A-范数误差比 0.8545（40² 网格）
 *                        → 0.6751；插值空间内的粗校正精确性 5.4e-16（保持）。
 *      2026-10-20  rev7  **落地 ILU 方案 γ：对称声明 + ILU 族 ⇒ 构造期拒绝**
 *                        （D-08 裁定 33 ③ / 裁定 34；**纯准入门，零数值改动**）：
 *                        ① `XfPrecond_Create` 与 `XfPrecond_EstimateMemory`
 *                           **两处成对**新增一道门（与 IC 的两道门成对存在同款
 *                           理由）：矩阵声明为 `XF_MAT_SYMMETRIC` 且族是
 *                           ILU0 / ILUK / ILUT ⇒ 返回 `XF_LINALG_PRECOND_APPLIC`
 *                           （**与 IC 门同码同路径**；已在 `Create` 与
 *                           `EstimateMemory` 的失败矩阵内 ⇒ **失败矩阵零改动**）；
 *                        ② **触发信号 = `XfMat` 句柄已携带的对称性声明**
 *                           （经 `XfCsr_PatternView` 回传）⇒ **公共面零变化、
 *                           零新增取数路径**；只读**声明**、不推断、不抽查；
 *                        ③ **落点硬约束**：门落在「ILUB / HM_AMG ⇒
 *                           `XF_NOT_IMPLEMENTED`」**之后** ⇒ 那两个族在对称
 *                           矩阵上的码不变；
 *                        ④ **零数值改动**：`FactorIlu` / `ApplyIlu` 一字未动；
 *                           被改掉的只是「对称声明的矩阵上仍能构造」这一条
 *                           **可观察行为**（D-08 裁定 27 的结论落地）。
 *      2026-10-21  rev8  **USER 族支持 v2 布局（裸通道 applyRaw 槽）**（ITER-VTABLE2
 *                        的施工部分；**公共面零变化 ⇒ ABI 快照零变化**）：
 *                        ① `PrecondImpl`（**私有布局**）新增 `userVtV2` 与
 *                           `isUserV2` ⇒ `XfPrecond` 在公共面仍是不透明句柄 ⇒
 *                           公共结构体的大小变化**不进 ABI 快照**；
 *                        ② `XfPrecond_Create` 的 USER 分支**v2 优先、v1 回退**：
 *                           已登记 v2 表 ⇒ 调 `userVtV2.build(ctx, mat, opts)`；
 *                           未登记 v2 表 ⇒ 走原 v1 路径（既有调用方不受影响）⇒
 *                           两套表**互不串台**（v1 表进不了 v2 入口，反之亦然）；
 *                        ③ `XfPrecond_Apply` 的 USER 分支：v2 ⇒ 改调
 *                           `XfPrecondRaw_ApplyField`（**不能**直调 `userVt.apply`
 *                           —— v2 的场级 `apply` 槽**强制 NULL**，直调会**空指针
 *                           调用**）；v1 ⇒ 原路径不动；
 *                        ④ `XfPrec_ApplyRaw` 的 USER 分支：v2 ⇒ 改调
 *                           `XfPrecondRaw_Apply`（结果先落 `work`、成功才拷进 z ⇒
 *                           保持「失败不写出参」）；v1 ⇒ 仍 `XF_NOT_IMPLEMENTED`
 *                           （MILD，**不静默降级**）；
 *                        ⑤ **同源 ⇒ 逐位相同**：场级与裸通道最终都落到**同一个
 *                           `applyRaw` 槽** ⇒ 同一矩阵同一向量上**逐位相同**
 *                           （构造性事实，非巧合）；
 *                        ⑥ 出口口径**共用**一段（新增私有 `CopyWorkToOut`）⇒
 *                           内建族与 v2 裸通道的「失败不写出参 + 有限性检查」
 *                           逐字一致，不会各自演化而漂移。
 *      2026-10-22  rev9  **ILU 族落「对称一致」模式 ⇒ ILU 可用于 PCG**（1.5 的
 *                        「ILU 可用于 PCG」缺口）：**γ 门被取代** ⇒ 对称声明的
 *                        矩阵上 ILU 族改走**对称一致**分解（完整对称算子 +
 *                        M = L·D·Lᵀ ⇒ M⁻¹ 对称正定 ⇒ 共轭性前提成立）⇒ 可作
 *                        PCG 的预条件器；**经典模式一字未动**（`FactorIlu` /
 *                        `ApplyIlu` / `SelectFills` 零改动 ⇒ 既有数值逐位不变）；
 *                        **适用性判定落在接缝**（`XfPrec_ApplyRaw` 对经典模式
 *                        的 ILU 快失败 `XF_LINALG_PRECOND_APPLIC`，失败码集合
 *                        未变）；失败语义：主元缺失/非正 ⇒ 构造期 PRECOND_APPLIC、
 *                        施加期零主元 ⇒ SINGULAR、非有限值 ⇒ OVERFLOW；确定性：
 *                        展开按行号/列号升序、填充选取按 |值| 降序 ⇒ 两次构造
 *                        逐位相同；**公共面零变化 ⇒ ABI 快照零变化**。⚠ **契约
 *                        变更登记**：公共头 rev6/rev7 两段与本实现不再自洽 ⇒
 *                        公共头由**负责人**改；既有单测 `TestPrecond.cpp` 的
 *                        γ 门断言（4 条）须由负责人同步更新（本组只写 `w36`
 *                        命名的新测试文件）。
 *      2026-10-23  rev10 **接缝边界订正：CG 专属的适用性判定从「通用施加通道」
 *                        挪到「消费侧」**（负责人接线批 · D-10 裁定 210 ①）：rev9 把
 *                        「经典模式的 ILU 禁入」判在**裸通道接缝** `XfPrec_ApplyRaw`
 *                        里 —— 而该接缝在 W34 接线（GMRES / BiCGSTAB 落地）后是
 *                        **PCG 与 GMRES / BiCGSTAB 共用**的**通用施加通道** ⇒
 *                        判在那里 = 误伤非对称族（GMRES / BiCGSTAB 失去 ILU
 *                        预条件能力），且 rev9 注释「它的消费者是 BiCGSTAB / GMRES
 *                        等非对称族」与代码**互相矛盾**（假注释）⇒ 三处同批处置：
 *                        ① **接缝忠实施加**：ILU 分支按模式分流（对称一致 ⇒
 *                           `ApplyIc` 的 LDLᵀ；经典 ⇒ `ApplyIlu` 的 LU 回代）⇒
 *                           经典 ILU **可**经本通道施加 ⇒ 与场级公共入口
 *                           `XfPrecond_Apply` **同序同码**；
 *                        ② **新增层内接缝 `XfPrec_CgCompatible`**（本文件定义；
 *                           声明落 `LinalgInternal.h`）：回答「该预条件器能否作
 *                           **共轭梯度族**的预条件器」⇒ 经典模式的 ILU ⇒ 0 ⇒
 *                           **PCG 入口快失败** `XF_LINALG_PRECOND_APPLIC`（同一码、
 *                           同样明确失败、0 次迭代、x 逐位不变 ⇒ **绝不静默降级**）
 *                           ⇒ **PCG 侧的既有可观测行为逐条不变**；
 *                        ③ **公共面零变化 ⇒ ABI 快照零变化**（本文件不含公共面；
 *                           新接缝是**层内私有头**声明 ⇒ 不进 ABI 快照）。
 *                        ⚠ **数值零改动**：两种模式的**分解与施加例程一字未动**
 *                        （`FactorIluSym` / `FactorIlu` / `ApplyIc` / `ApplyIlu`）
 *                        ⇒ 既有数值逐位不变；变的只是**经典模式在裸通道上从
 *                        「快失败」变成「可施加」**。
 *============================================================================*/
#include "XF/Linalg/Precond.h"
#include "XF/Linalg/PrecondRaw.h"   // v2 能力表（裸通道 applyRaw 槽）· 同层新头

#include "XF/Core/Diag.h"
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>

/* ---------------------------------------------------------------------------
 *  内部接缝声明（**不是公共 API**，不出现在 include/ 下）
 *  · XfCsr_PatternView：Sparse 层的 L2 内部入口（模式 / 阶数 / 对称性 / 值类型）
 *  · XfCsr_ValueView：Sparse 层的 L2 内部入口（数值段，只读视图）
 *
 *  ⚠ 声明已收敛到**层内私有头** `src/Linalg/LinalgInternal.h`（G9-SEAM 裁定：
 *    同一签名曾有 N 份拷贝，漂移时只有链接期才发现 ⇒ 静默 UB）。本文件以裸
 *    文件名 include 它（XK 范式），由 `xf_linalg` 目标把 `src/Linalg` 加进
 *    包含路径。**不得**在本文件里再写一份本地声明。
 * ------------------------------------------------------------------------- */

namespace {

/* ── 常量 ──────────────────────────────────────────────────────────────── */

/// 双精度机器 epsilon（1.11e-16）。用字面量而非 <cfloat>：XF 的头包含白名单
///   （lint L001）不含 <cfloat>，而字面量在本层无歧义。
constexpr double kEps = 2.220446049250313e-16;

/// ILUT 的每行填充元上限缺省值（opts.iluFill == 0 时取此值）。
constexpr int32_t kDefaultIlutFill = 10;

/// vtable 契约版本（与 structSize 构成双版本门）。
constexpr int32_t kVtableVersion = 1;

/// 列索引用 int32（与 Sparse 的 colIdx 同型）⇒ 阶数须能装进 int32。
constexpr int64_t kMaxOrder = 2147483647;

/// 标记代次的回绕上限（回绕即清零标记数组）。
constexpr int32_t kGenMax = 2147483647;

/* ── 预条件器内部布局（**私有**：公共头只有前向声明，调用方无从窥探）──────
 *
 *  **可变态一律放在非 const 指针后面**：契约给的是 `const XfPrecond*`，而
 *  Refactor 必须更新因子。若把因子直接放在结构体里，就得 const_cast（-Wcast-qual
 *  判红，且"句柄不可变"被打破）；放在指针后面则 const 只约束指针本身，指向的
 *  对象可写——这正是"句柄不变、内部状态可变"的正确表达。
 * ------------------------------------------------------------------------- */

/// AMG（XF_PRECOND_SA_AMG）的内部状态（**定义见本命名空间后段**）。
struct AmgState;

struct PrecondImpl {
    XfPrecondKind kind = XF_PRECOND_NONE;

    int64_t  n = 0;            ///< 阶数
    int32_t  fillCap = 0;      ///< 每行填充元上限（ILUK 的 k / ILUT 的 p）
    double   dropL = 0.0;      ///< L 侧幅值门限（ILUT）
    double   dropU = 0.0;      ///< U 侧幅值门限（ILUT）
    uint64_t patternHash = 0;  ///< 模式指纹（Refactor 的同构判据）

    /* L 因子：严格下三角，单位对角（对角不存）*/
    int64_t* lOff = nullptr;   ///< 行起始（容量口径），长度 n+1
    int64_t* lEnd = nullptr;   ///< 行末（实际口径），长度 n+1
    int32_t* lCol = nullptr;   ///< 列索引
    double*  lVal = nullptr;   ///< 数值
    int64_t  lCap = 0;         ///< L 容量（模式上界）

    /* U 因子：上三角含对角；**行首元即对角**（组装期校验）*/
    int64_t* uOff = nullptr;
    int64_t* uEnd = nullptr;
    int32_t* uCol = nullptr;
    double*  uVal = nullptr;
    int64_t  uCap = 0;

    double*  diag = nullptr;   ///< IC 的 D 元；JACOBI 的对角元
    int64_t  diagNums = 0;

    int32_t  reuseSymbolic = 0;  ///< 1 = Refactor 复用符号（位置集合冻结在构造期）

    /* ⚠ **对称一致模式**（ILU 族 · 对称声明的矩阵）：
     *   1 = 该预条件器走**对称一致**分解（完整对称算子 + M = L·D·Lᵀ 的对称
     *   施加）⇒ M⁻¹ **对称正定** ⇒ **可用于 PCG**（CG 的共轭性前提成立）；
     *   0 = 经典 ILU（LU 形式，M⁻¹ = U⁻¹L⁻¹ **非对称**）⇒ 供 BiCGSTAB /
     *   GMRES 等**非对称** Krylov 族使用，**不得**进 CG 内层。
     *   **模式由构造时的矩阵对称性声明决定**（对称声明 ⇒ 1；其余 ⇒ 0）⇒
     *   同一族在两类问题上的行为**显式可分**，不存在"静默降级"。*/
    int32_t  symMode = 0;

    /* AMG 族（SA-AMG）：层级数据与工作区（**指针指向 Arena 上的对象**）*/
    AmgState* amg = nullptr;

    /* 工作区（构造与重分解复用同一块）*/
    double*  acc = nullptr;      ///< 当前行的累加器
    double*  work = nullptr;     ///< Apply 的前代/回代缓冲（2×n）
    int32_t* stamp = nullptr;    ///< 本行模式列的标记（行号代次）
    int32_t* candMark = nullptr; ///< 本行候选填充列的标记
    int32_t* candList = nullptr; ///< 本行候选填充列清单 + 选取结果缓冲

    int64_t  bytesValues = 0;    ///< 数值段字节
    int64_t  bytesIndex = 0;     ///< 索引段字节
    int64_t  bytesMeta = 0;      ///< 元数据段字节（结构体 + 对齐余量）

    XfPrecondVtable userVt{};   ///< USER 族的 vtable 副本（含用户的 ctx）
    int32_t  isUser = 0;        ///< 1 = USER 族
    /* USER 族（**v2 布局**，ITER-VTABLE2）：v2 表在 v1 前缀末尾追加
       `applyRaw` 裸通道槽 ⇒ 用户的预条件器可直接在裸缓冲上作用 ⇒ Krylov
       内层（只有工作向量、没有场）能用上它。
       ⚠ **私有布局 ⇒ ABI 零变化**：`XfPrecond` 在公共面是不透明句柄，本结构
       体的大小变化不进 ABI 快照（`tools/abi.py` 只扫 `include/XF/`）。
       ⚠ **两套表互不串台**：v1 表进不了 v2 入口（`structSize` 严格相等门），
       v2 表也进不了 v1 入口 ⇒ `isUser` 与 `isUserV2` 互斥。*/
    XfPrecondVtableV2 userVtV2{};  ///< USER 族（v2 布局）的 vtable 副本（含用户的 ctx）
    int32_t  isUserV2 = 0;          ///< 1 = USER 族且走 v2 布局（带 applyRaw 裸通道槽）
};


/// 从句柄槽位解析出内部状态。
///
/// ⚠ 公共头里 XfPrecond 只有前向声明（不完整类型），C++ **禁止**对不完整
///   类型做类型化赋值/取址，故按**字节**读写槽位——与 Linalg/Ordering 的
///   XfOrdering 同款做法（见 Ordering.cpp 的 ResolveOrd），**不对不完整类型
///   的布局做任何假设**。
PrecondImpl* ResolvePrecond(const XfPrecond* slot)
{
    if (slot == nullptr) {
        return nullptr;
    }
    const void* p = static_cast<const void*>(slot);
    void* impl = nullptr;
    std::memcpy(&impl, p, sizeof(void*));
    return static_cast<PrecondImpl*>(impl);
}

/// 把内部状态写进句柄槽位（出参）。
void BindPrecond(XfPrecond* slot, PrecondImpl* impl)
{
    void* p = static_cast<void*>(slot);
    std::memcpy(p, &impl, sizeof(void*));
}

/* ── 通用小工具 ──────────────────────────────────────────────────────────── */

/// Arena 分配按 64 字节对齐（XF_ARENA_ALIGN）⇒ 字节口径按同粒度取整，使
///   AskMem 报告的数值与实际 Arena 占用一致（含对齐余量）。
int64_t AlignUp64(int64_t v)
{
    return (v + 63) & ~static_cast<int64_t>(63);
}

/// 模式指纹（FNV-1a 64）：行指针 + 列索引 + 阶数 + 非零元数。
///   Refactor 用它判"模式是否同构"——**必须失败而不是重建**（见 Precond.h）。
uint64_t HashPattern(int64_t n, int64_t nnz, const int64_t* rowPtr, const int32_t* colIdx)
{
    uint64_t h = 1469598103934665603ull;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(rowPtr);
    for (size_t i = 0; i < static_cast<size_t>((n + 1) * static_cast<int64_t>(sizeof(int64_t))); ++i) {
        h ^= static_cast<uint64_t>(p[i]);
        h *= 1099511628211ull;
    }
    p = reinterpret_cast<const unsigned char*>(colIdx);
    for (size_t i = 0; i < static_cast<size_t>(nnz * static_cast<int64_t>(sizeof(int32_t))); ++i) {
        h ^= static_cast<uint64_t>(p[i]);
        h *= 1099511628211ull;
    }
    h ^= static_cast<uint64_t>(n);
    h *= 1099511628211ull;
    h ^= static_cast<uint64_t>(nnz);
    h *= 1099511628211ull;
    return h;
}

/// Arena 零初始化分配（失败即 XF_OOM，不返回半初始化对象）。
XfStatus AllocZero(XfArena* arena, int64_t bytes, void** out)
{
    return XfArena_Calloc(arena, static_cast<size_t>(bytes), out);
}

/* ── 内存模型（AskMem 与 EstimateMemory 共用同一口径）──────────────────────
 *
 *  两者用**同一公式**（由 kind / n / nnz / fillCap 决定）：
 *    · AskMem 报告本实现**真实占用的 Arena 字节**（含工作区与对齐余量）；
 *    · EstimateMemory 报告**同口径的标量模型**（只读模式，不分配内存）。
 *  因子数组按**容量上界**分配（模式 + 每行填充预算），故 ILUT 丢弃阈值越狠，
 *  实际非零元越少——容量与模型一致，比值即容量模型的标定输入
 *  （`Precond.h` 的 AskMem @note 所述）。
 * ------------------------------------------------------------------------- */
struct MemPlan {
    int64_t factorEntries = 0;  ///< 因子（列索引 + 数值）元素数
    int64_t valueWork = 0;      ///< 工作区的 double 个数
    int64_t indexWork = 0;      ///< 工作区的 int32 个数
    int64_t rowPtrArrays = 0;   ///< 长度 (n+1) 的 int64 数组个数
    int64_t colSlack = 0;       ///< 列索引数组的 +1 余量个数
};

MemPlan PlanFor(XfPrecondKind kind, int64_t n, int64_t nnz, int32_t fillCap, bool symMode)
{
    MemPlan plan;
    if (kind == XF_PRECOND_ILU0 || kind == XF_PRECOND_ILUK ||
        kind == XF_PRECOND_ILUT) {
        /* ⚠ `nnz` 是**分解对象**的非零元数：对称一致模式下分解对象是
         *   **完整对称算子**（nnz_full = 2·nnz_stored − diagNums）⇒ 因子容量
         *   按完整算子计 ⇒ 与实际 Arena 占用同口径（AskMem 与 EstimateMemory
         *   逐位同值的前提）。*/
        plan.factorEntries = nnz + static_cast<int64_t>(fillCap) * n;
        /* 对称一致模式多一份 D（n 个 double）⇒ 工作区 4n 而非 3n */
        plan.valueWork = symMode ? 4 * n : 3 * n;   ///< acc(n) + Apply 的 2×n (+D(n))
        plan.indexWork = 4 * n;          ///< stamp + candMark + candList(2n)
        plan.rowPtrArrays = 4;           ///< lOff/lEnd/uOff/uEnd
        plan.colSlack = 2;               ///< 两个列索引数组各 +1
    } else if (kind == XF_PRECOND_IC) {
        plan.factorEntries = nnz;        ///< L 段容量上界
        plan.valueWork = 3 * n;          ///< diag(n) + Apply 的 2×n
        plan.rowPtrArrays = 2;           ///< lOff/lEnd
        plan.colSlack = 1;
    } else if (kind == XF_PRECOND_JACOBI) {
        plan.valueWork = n;              ///< 对角元
    }
    return plan;
}

/// 依内存计划填出模型的三项与总和（AskMem / EstimateMemory 共用）。
void FillModel(const MemPlan& plan, int64_t n, int32_t estOnly, XfPrecondMemModel* model)
{
    const int64_t values = AlignUp64((plan.factorEntries + plan.valueWork) *
                                     static_cast<int64_t>(sizeof(double)));
    int64_t index = AlignUp64((plan.factorEntries + plan.colSlack) *
                              static_cast<int64_t>(sizeof(int32_t)));
    index += AlignUp64(plan.indexWork * static_cast<int64_t>(sizeof(int32_t)));
    index += AlignUp64(plan.rowPtrArrays * (n + 1) * static_cast<int64_t>(sizeof(int64_t)));
    const int64_t meta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)));
    model->levelNums = 0;      ///< 非 AMG 族恒 0
    model->estOnly = estOnly;
    model->valuesBytes = values;
    model->indexBytes = index;
    model->levelMetaBytes = meta;
    model->totalBytes = values + index + meta;
}

/* ── ILU 族：逐行消元（左视法）──────────────────────────────────────────
 *
 *  对第 i 行（模式列按列号升序）：
 *    · 模式中 j < i 的列是**乘子列**：l_ij = w_j / U(j,j)；
 *    · 用 U 行 j 的非对角元更新本行：w_k -= l_ij * U(j,k)；
 *      （w_j 在被用作乘子前，已吸收所有 j' < j 的修正项，故取值正确）
 *    · 更新目标 k 若不在本行模式内 ⇒ **候选填充元**：只落在 U 侧（k > i），
 *      按每行上限 fillCap 选取（|值| 降序、列号升序）。
 *  ⇒ L 的模式 = A 的严格下三角模式；U 的模式 = A 的上三角模式 + 填充元。
 *  ILUT 另加**绝对幅值门限**：|l_ij| < dropL 的乘子连同其更新一并丢弃；
 *  |u_ij| < dropU 的 U 元丢弃（对角元永不丢弃）。
 * ------------------------------------------------------------------------- */
struct IluCtx {
    int32_t gen = 0;          ///< 标记代次（避免逐行清零 O(n²)）
    int32_t candCount = 0;    ///< 本行候选填充元数
};

/// 候选填充元中选出 |值| 最大的至多 keep 个（并列取列号小者），写入 out。
///   返回实际选中数；out 里的列号**升序**（便于与模式列归并）。
int32_t SelectFills(int32_t* cand, int32_t candCount, const double* acc,
                    int32_t keep, int32_t* out)
{
    if (keep <= 0 || candCount == 0) {
        return 0;
    }
    int32_t n = candCount;
    if (n > keep) {
        n = keep;
    }
    /* 部分选择排序：逐位取当前 |值| 最大者（并列取列号小者）*/
    for (int32_t i = 0; i < n; ++i) {
        int32_t best = i;
        for (int32_t j = i + 1; j < candCount; ++j) {
            const double a = std::fabs(acc[cand[j]]);
            const double b = std::fabs(acc[cand[best]]);
            if (a > b || (a == b && cand[j] < cand[best])) {
                best = j;
            }
        }
        const int32_t tmp = cand[i];
        cand[i] = cand[best];
        cand[best] = tmp;
    }
    /* 升序（列号小者在前）*/
    for (int32_t i = 0; i < n; ++i) {
        out[i] = cand[i];
    }
    for (int32_t i = 1; i < n; ++i) {
        const int32_t key = out[i];
        int32_t t = i - 1;
        while (t >= 0 && out[t] > key) {
            out[t + 1] = out[t];
            --t;
        }
        out[t + 1] = key;
    }
    return n;
}

/// ILU 族的数值分解（ILU0 / ILUK / ILUT 共用）。
/// @param[in,out] p  预条件器（因子写在其缓冲里；缓冲为非 const 指针指向的
///                    对象，故 `const XfPrecond*` 契约下仍可更新内部状态——
///                    const 只约束指针本身，不约束其指向的对象）
/// @param[in] reuse  true = **复用符号**（`opts->reuseSymbolic == 1`）：
///                    位置集合沿用构造期的因子结构（L/U 的位置不再重算），
///                    只更新数值；false = 全量重算（位置与数值都重算）。
///
///  ⚠ **复用模式的语义边界**（写在代码里，免得被当成"少算了一遍"）：
///    · 位置集合 = 构造期选出的那批（ILUK/ILUT 的填充元**冻结**在此）；
///    · ILUT 的双阈值（dropL / dropU）属于**位置取舍** ⇒ 复用模式下不生效
///      （生效即改位置，与"复用"自相矛盾）；
///    · 冻结的填充元若本轮没被更新命中 ⇒ 其值为 0（位置仍在）。
///    · ILU0 / IC / JACOBI 的位置集合本就**与数值无关**（模式决定）⇒
///      复用模式与全量模式逐位相同。
XfStatus FactorIlu(const PrecondImpl* p, const int64_t* rowPtr, const int32_t* colIdx,
                   const double* a, bool reuse)
{
    const int64_t n = p->n;
    const bool isIlut = (p->kind == XF_PRECOND_ILUT);
    const int32_t cap = p->fillCap;

    IluCtx ctx;
    int32_t* const stamp = p->stamp;
    int32_t* const candMark = p->candMark;
    int32_t* const candList = p->candList;
    int32_t* const keepBuf = p->candList + n;   ///< 选取结果缓冲（长度 n）
    double* const acc = p->acc;

    for (int64_t i = 0; i < n; ++i) {
        const int64_t rb = rowPtr[i];
        const int64_t re = rowPtr[i + 1];

        /* ① 标记并载入本行模式列 */
        ctx.gen += 1;
        if (ctx.gen == kGenMax) {
            std::memset(stamp, 0, static_cast<size_t>(n) * sizeof(int32_t));
            std::memset(candMark, 0, static_cast<size_t>(n) * sizeof(int32_t));
            ctx.gen = 1;
        }
        for (int64_t q = rb; q < re; ++q) {
            const int32_t j = colIdx[q];
            stamp[j] = ctx.gen;
            acc[j] = a[q];
        }

        /* ② 模式的上下三角分界（模式列升序 ⇒ 分界唯一）*/
        int64_t split = rb;
        while (split < re && colIdx[split] < i) {
            ++split;
        }

        /* ③ 候选集复位 */
        ctx.candCount = 0;

        /* ③' 复用模式：预置冻结的填充元（U 段里不在本行模式内的列）
         *    · acc[j] = 0：填充元从 0 起累加本轮的更新
         *    · candMark[j] = gen：预置为候选 ⇒ 更新命中时不被重置、也不入候选表
         *      （位置已冻结，新出现的候选列在组装时一律丢弃）*/
        if (reuse) {
            for (int64_t t = p->uOff[i]; t < p->uEnd[i]; ++t) {
                const int32_t j = p->uCol[t];
                if (stamp[j] != ctx.gen) {
                    acc[j] = 0.0;
                    candMark[j] = ctx.gen;
                }
            }
        }

        /* ④ 乘子列扫描（列号升序）
         *   · 全量模式：模式下三角列（colIdx）
         *   · 复用模式：冻结的 L 段（构造期选出的乘子列，位置不变）*/
        int64_t lPos = p->lOff[i];
        const int64_t mulBeg = reuse ? p->lOff[i] : rb;
        const int64_t mulEnd = reuse ? p->lEnd[i] : split;
        for (int64_t q = mulBeg; q < mulEnd; ++q) {
            const int32_t k = reuse ? p->lCol[q] : colIdx[q];

            /* 主元：U 行 k 的首元即对角（该不变量在行 k 组装时已校验）*/
            const int64_t ukBeg = p->uOff[k];
            const int64_t ukEnd = p->uEnd[k];
            if (ukBeg >= ukEnd) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 该行无对角元 ⇒ 主元缺失
            }
            const double ukk = p->uVal[ukBeg];
            if (ukk == 0.0) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 零主元 ⇒ 明确失败，不产生 inf/NaN
            }
            const double wik = acc[k];
            if (!reuse && wik == 0.0) {
                continue;                    ///< 全量模式：零乘子 ⇒ 该列不贡献更新（不入 L）
            }
            double lik = 0.0;
            if (wik != 0.0) {
                lik = wik / ukk;
                if (!reuse && isIlut && std::fabs(lik) < p->dropL) {
                    continue;                ///< 全量模式：ILUT 过小的乘子连同其更新一并丢弃
                }
            }

            /* ⑤ 记录 L 元（复用模式：写回冻结槽位 ⇒ 位置不变，值更新）*/
            p->lCol[lPos] = k;
            p->lVal[lPos] = lik;
            ++lPos;
            if (lik == 0.0) {
                continue;                    ///< 乘子为零 ⇒ 不贡献更新
            }

            /* ⑥ 用 U 行 k 的非对角元更新本行 */
            for (int64_t t = ukBeg + 1; t < ukEnd; ++t) {
                const int32_t j = p->uCol[t];
                const double ujk = p->uVal[t];
                if (stamp[j] == ctx.gen) {
                    acc[j] -= lik * ujk;
                } else if (j > i && cap > 0) {
                    /* 候选填充元（U 侧）*/
                    if (candMark[j] != ctx.gen) {
                        candMark[j] = ctx.gen;
                        candList[ctx.candCount] = j;
                        ++ctx.candCount;
                        acc[j] = 0.0;
                    }
                    acc[j] -= lik * ujk;
                }
                /* j ≤ i 且不在模式内 ⇒ 下三角侧不引入填充（族内约定）*/
            }
        }
        p->lEnd[i] = lPos;

        /* ⑦ 选出本行的填充元（|值| 降序、列号升序 ⇒ 确定性）
         *    复用模式：**不重选**（填充位置冻结在构造期）*/
        int32_t keep = 0;
        if (!reuse) {
            keep = SelectFills(candList, ctx.candCount, acc, cap, keepBuf);
        }

        /* ⑧ 组装 U 行 */
        bool hasDiag = false;
        if (reuse) {
            /* 复用模式：位置冻结 ⇒ 逐槽位写回数值（填充元未被更新命中时值为 0）*/
            for (int64_t t = p->uOff[i]; t < p->uEnd[i]; ++t) {
                const int32_t j = p->uCol[t];
                p->uVal[t] = acc[j];
                if (j == i) {
                    hasDiag = (acc[j] != 0.0);
                }
            }
        } else {
            /* 全量模式：模式上三角列 + 填充元（均升序）*/
            int64_t uPos = p->uOff[i];
            int32_t fPos = 0;
            for (int64_t q = split; q < re; ++q) {
                const int32_t j = colIdx[q];
                while (fPos < keep && keepBuf[fPos] < j) {
                    const int32_t fj = keepBuf[fPos];
                    p->uCol[uPos] = fj;
                    p->uVal[uPos] = acc[fj];
                    ++uPos;
                    ++fPos;
                }
                const double v = acc[j];
                if (isIlut && j != i && std::fabs(v) < p->dropU) {
                    continue;                    ///< ILUT：过小的 U 元丢弃
                }
                p->uCol[uPos] = j;
                p->uVal[uPos] = v;
                ++uPos;
                if (j == i) {
                    hasDiag = (v != 0.0);
                }
            }
            while (fPos < keep) {
                const int32_t fj = keepBuf[fPos];
                p->uCol[uPos] = fj;
                p->uVal[uPos] = acc[fj];
                ++uPos;
                ++fPos;
            }
            p->uEnd[i] = uPos;
        }

        /* ⑨ 对角元必须存在且非零（零主元 ⇒ 明确失败码）*/
        if (!hasDiag) {
            return XF_LINALG_PRECOND_APPLIC;
        }
    }
    return XF_OK;
}

/* ── ILU 族的「对称一致」模式（对称声明的矩阵）──────────────────────────────
 *
 *  **为什么需要这一段**（ILU 可用于 PCG 的数学前提）：
 *    · CG（含 PCG）的收敛证明要求**预条件算子 M⁻¹ 对称正定**（共轭性）。
 *    · 经典 ILU 是 **LU 形式**（M = L·U）⇒ M⁻¹ = U⁻¹L⁻¹ **非对称** ⇒ 与 CG
 *      的前提**不相容**（这不是"精度差一点"，是前提不成立）。
 *    · XF 的对称存储**只存下三角** ⇒ 若照存储半边分解，U 段只剩对角 ⇒
 *      M⁻¹ = D⁻¹L⁻¹ 更不成其为那个算子的分解（原 γ 门的理由）。
 *  ⇒ **对称声明的矩阵上，ILU 族改走「对称一致」分解**：
 *    ① 分解对象 = **对称补全后的完整算子**（不是存储半边）；
 *    ② 施加的算子 = **M⁻¹ = L⁻ᵀ·D⁻¹·L⁻¹**，即 **M = L·D·Lᵀ** ⇒ M⁻¹
 *      **对称**；D = LU 主元，**D > 0** ⇒ M **正定** ⇒ CG 的前提成立。
 *  ⇒ **一般声明的矩阵上仍是经典 ILU**（供 BiCGSTAB / GMRES 等非对称
 *    Krylov 族使用）⇒ 两个模式的适用面**互斥且显式**（由构造时的对称性
 *    声明决定，不推断、不抽查）。
 *
 *  ⚠ **诚实边界（写在这里，免得被当成"ILU0 在对称问题上总是精确"）**：
 *    · **ILU0 在「消元不产生填充」的矩阵上，M = A 精确成立**（经典结论：二维
 *      五点模板的 ILU(0) 无填充 ⇒ ILU(0) ≡ 精确 LU；此时对称一致模式下
 *      M = L·D·Lᵀ = A ⇒ 预条件是**精确的** ⇒ PCG 一步收敛）。这是**数学
 *      事实**，不是实现的取巧 ⇒ 报告迭代数时必须连同问题一起报。
 *    · 产生填充的模板（如三维七点）上 M ≠ A ⇒ 预条件是**近似**的 ⇒ 迭代数
 *      由问题决定，**不承诺固定加速比**。
 *    · D ≤ 0 ⇒ M 非正定 ⇒ 该矩阵不满足本模式的前提 ⇒ 报
 *      `XF_LINALG_PRECOND_APPLIC`（**快失败、语义精确**，不静默退回经典
 *      ILU 也不产出 inf/NaN）。
 * ------------------------------------------------------------------------- */

/// 把对称存储（下三角）展开成**完整对称算子**（ILU 对称一致模式专用）。
///
/// @param[in]  arena 目标 Arena（**临时**：构造期用完即随临时 Arena 整体释放）
/// @param[out] nnzOut 完整算子的非零元数
/// @return XF_OK；存储模式含上三角（对称存储契约被破坏）⇒ XF_LINALG_PRECOND_APPLIC
///
/// ⚠ **与 AMG 的 `ExpandSymmetric` 同语义、不同实现**：本函数只服务 ILU 的
///   对称一致模式（不引入 AMG 的 scratch 结构）⇒ 两处互不耦合、互不依赖。
/// ⚠ **行内列号整体升序**：完整行 = [存储半边（列号 ≤ 行号，升序）] ++
///   [镜像半边（列号 > 行号，升序）] ⇒ 与 L2 的行内列号升序纪律一致。
/// ⚠ **确定性**：全部遍历按行号 / 列号升序，无哈希序、无 RNG。
XfStatus ExpandSymmetricIlu(XfArena* arena, const int64_t* rowPtr, const int32_t* colIdx,
                             const double* val, int64_t n, int64_t** rowPtrOut,
                             int32_t** colIdxOut, double** valOut, int64_t* nnzOut)
{
    void* w = nullptr;
    /* ① 上三角来数：存储项 (r,c)（c<r）同时是完整行 c 的一个列 r */
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    int64_t* const upper = static_cast<int64_t*>(w);
    for (int64_t r = 0; r < n; ++r) {
        for (int64_t q = rowPtr[r]; q < rowPtr[r + 1]; ++q) {
            const int32_t c = colIdx[q];
            if (c > r) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 存储模式不是下三角 ⇒ 拒绝
            }
            if (c < r) {
                upper[c] += 1;
            }
        }
    }
    /* ② 完整行计数 + 前缀和 */
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    int64_t* const full = static_cast<int64_t*>(w);
    full[0] = 0;
    for (int64_t i = 0; i < n; ++i) {
        full[i + 1] = full[i] + (rowPtr[i + 1] - rowPtr[i]) + upper[i];
    }
    const int64_t nnzFull = full[n];
    /* ③ 分配完整算子 */
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    int64_t* const newRow = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnzFull * static_cast<int64_t>(sizeof(int32_t)), &w));
    int32_t* const newCol = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnzFull * static_cast<int64_t>(sizeof(double)), &w));
    double* const newVal = static_cast<double*>(w);
    for (int64_t i = 0; i < n; ++i) {
        newRow[i] = full[i];
        /* 镜像半边的写位置 = 完整行 i 的存储半边之后 */
        upper[i] = full[i] + (rowPtr[i + 1] - rowPtr[i]);
    }
    /* ④ 填充：存储半边逐项照抄；存储项 (r,c)（c<r）同时写完整行 c 的列 r
     *   （r 升序 ⇒ 每个镜像半边内列号升序）*/
    for (int64_t r = 0; r < n; ++r) {
        const int64_t rb = rowPtr[r];
        const int64_t re = rowPtr[r + 1];
        for (int64_t q = rb; q < re; ++q) {
            const int32_t c = colIdx[q];
            const double v = val[q];
            const int64_t dst = newRow[r] + (q - rb);
            newCol[dst] = c;
            newVal[dst] = v;
            if (c < r) {
                const int64_t p = upper[c];
                upper[c] = p + 1;
                newCol[p] = static_cast<int32_t>(r);
                newVal[p] = v;
            }
        }
    }
    newRow[n] = nnzFull;
    *rowPtrOut = newRow;
    *colIdxOut = newCol;
    *valOut = newVal;
    *nnzOut = nnzFull;
    return XF_OK;
}

/// 对称一致模式的数值分解：完整对称算子的 ILU 因子 + 对称施加所需的 D。
///
/// @param[in,out] p     预条件器（L/U 写在族内缓冲；D 落在 `p->diag`）
/// @param[in]     reuse true = 复用符号（位置集合冻结在构造期）
/// @return XF_OK；主元缺失 / 非正 ⇒ XF_LINALG_PRECOND_APPLIC（**快失败**）
///
/// ⚠ **为什么用 LU 型的乘子 + 对称施加，而不是 Cholesky 型的乘子**：
///   因子由**同一套 ILU 消元**产出（L 的模式恒为 A 的严格下三角模式，U 侧
///   按族内填充规则选取）⇒ ILU0 / ILUK / ILUT 三族的**填充语义在对称模式
///   下依然可分**（ILUK 的额外 U 填充 ⇒ 更准的乘子 ⇒ 更好的 M）。
///   D 取 LU 主元；**D > 0** 是 M 正定的充分条件 ⇒ 非正即报前提不满足。
XfStatus FactorIluSym(const PrecondImpl* p, const int64_t* rowPtr, const int32_t* colIdx,
                       const double* a, bool reuse)
{
    XF_PROPAGATE(FactorIlu(p, rowPtr, colIdx, a, reuse));
    /* D = LU 主元（U 行首元即对角 —— 该不变量在行组装时已校验）*/
    for (int64_t i = 0; i < p->n; ++i) {
        const double d = p->uVal[p->uOff[i]];
        if (!(d > 0.0)) {
            /* 非正（含 NaN）⇒ M = L·D·Lᵀ 非正定 ⇒ 本模式的前提不满足
               ⇒ 明确失败码，**不**产出 inf/NaN，**不**静默退回经典 ILU */
            return XF_LINALG_PRECOND_APPLIC;
        }
        p->diag[i] = d;
    }
    return XF_OK;
}

/// ILU 族的因子与工作区分配（**调用方的 Arena**；失败即 XF_OOM）。
///
/// @param[in] rowPtr 分解对象的行指针（经典模式 = 存储那一半；对称一致模式 =
///                    **完整对称算子**）
/// @param[in] nLower 分解对象的严格下三角元数（L 的容量上界）
/// @param[in] nUpper 分解对象的上三角（含对角）元数（U 的容量上界）
/// @note 容量口径的行起始按**分解对象**的每行元数累加（+ 每行填充上限）。
XfStatus AllocIluBuffers(XfArena* arena, PrecondImpl* p, int64_t n,
                         const int64_t* rowPtr, const int32_t* colIdx,
                         int64_t nLower, int64_t nUpper, bool symMode)
{
    void* w = nullptr;
    p->lCap = nLower;
    p->uCap = nUpper + static_cast<int64_t>(p->fillCap) * n;
    XF_PROPAGATE(AllocZero(arena, (p->lCap + 1) * static_cast<int64_t>(sizeof(int32_t)),
                           &w));
    p->lCol = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, p->lCap * static_cast<int64_t>(sizeof(double)), &w));
    p->lVal = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    p->lOff = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    p->lEnd = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, (p->uCap + 1) * static_cast<int64_t>(sizeof(int32_t)),
                           &w));
    p->uCol = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, p->uCap * static_cast<int64_t>(sizeof(double)), &w));
    p->uVal = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    p->uOff = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    p->uEnd = static_cast<int64_t*>(w);
    /* 工作区：累加器 + Apply 缓冲 + 三组 int32 标记/清单 */
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
    p->acc = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, 2 * n * static_cast<int64_t>(sizeof(double)), &w));
    p->work = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    p->stamp = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    p->candMark = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, 2 * n * static_cast<int64_t>(sizeof(int32_t)), &w));
    p->candList = static_cast<int32_t*>(w);
    /* 对称一致模式：多一份 D（n 个 double）—— M = L·D·Lᵀ 的对角因子 */
    if (symMode) {
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        p->diag = static_cast<double*>(w);
        p->diagNums = n;
    }
    /* 容量口径的行起始（按模式元数 + 每行填充上限）*/
    int64_t lOff = 0;
    int64_t uOff = 0;
    for (int64_t i = 0; i < n; ++i) {
        p->lOff[i] = lOff;
        p->uOff[i] = uOff;
        int64_t lo = 0;
        int64_t up = 0;
        for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
            if (colIdx[q] < i) {
                ++lo;
            } else {
                ++up;
            }
        }
        lOff += lo;
        uOff += up + p->fillCap;
    }
    p->lOff[n] = lOff;
    p->uOff[n] = uOff;
    return XF_OK;
}

/// ILU 族的构造（分配 + 分解）。
///
/// @param[in]  symMode   true = 对称一致模式（分解对象 = 完整对称算子）
/// @param[out] nnzEffOut 分解对象的非零元数（内存模型口径；可空）
/// @return XF_OK；分配不足 XF_OOM；分解失败 XF_LINALG_PRECOND_APPLIC
///
/// ⚠ **为什么单独成函数**：对称一致模式需要一个**临时 Arena**（完整对称算子
///   的展开缓冲）⇒ 把「临时 Arena 的生命周期」**收在本函数内** ⇒ 任何失败
///   路径（分配 OOM / 分解失败）都**不会泄漏**临时 Arena（ASan 门禁会咬）。
///   因子本身在**调用方的 Arena**上 ⇒ 不随临时 Arena 释放。
XfStatus CreateIlu(XfArena* arena, PrecondImpl* p, int64_t n, int64_t nnz,
                   const int64_t* rowPtr, const int32_t* colIdx, const double* a,
                   bool symMode, int64_t* nnzEffOut)
{
    XfArena* scratch = nullptr;
    const int64_t* useRowPtr = rowPtr;
    const int32_t* useCol = colIdx;
    const double* useVal = a;
    int64_t useNnz = nnz;
    if (symMode) {
        const size_t hint = static_cast<size_t>(16 * (n + 1) + 24 * nnz + 64);
        XfStatus st = XfArena_Create(hint, &scratch);
        if (st != XF_OK) {
            return st;
        }
        int64_t* symRowPtr = nullptr;
        int32_t* symCol = nullptr;
        double* symVal = nullptr;
        int64_t symNnz = 0;
        st = ExpandSymmetricIlu(scratch, rowPtr, colIdx, a, n, &symRowPtr, &symCol,
                                &symVal, &symNnz);
        if (st != XF_OK) {
            XfArena_Destroy(scratch);
            return st;
        }
        useRowPtr = symRowPtr;
        useCol = symCol;
        useVal = symVal;
        useNnz = symNnz;
    }
    if (nnzEffOut != nullptr) {
        *nnzEffOut = useNnz;
    }
    /* ① 模式统计（L / U 的容量上界；按**分解对象**计）*/
    int64_t nLower = 0;
    int64_t nUpper = 0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t q = useRowPtr[i]; q < useRowPtr[i + 1]; ++q) {
            if (useCol[q] < i) {
                ++nLower;
            } else {
                ++nUpper;
            }
        }
    }
    /* ② 分配（调用方的 Arena）*/
    XfStatus st = AllocIluBuffers(arena, p, n, useRowPtr, useCol, nLower, nUpper, symMode);
    if (st == XF_OK) {
        /* ③ 数值分解：对称一致模式 = 完整对称算子的 ILU 因子 + D（主元须为正
           ⇒ M 正定）；经典模式 = 存储那一半的 ILU 因子（LU 形式 ⇒ M⁻¹ 非对称）*/
        st = symMode ? FactorIluSym(p, useRowPtr, useCol, useVal, false)
                     : FactorIlu(p, useRowPtr, useCol, useVal, false);
    }
    XfArena_Destroy(scratch);   ///< 临时展开缓冲：随用随弃（失败路径也走到这里）
    return st;
}

/// IC（不完全 Cholesky，LDL^T 变体）：对**对称**矩阵的下三角做分解。
///   d_i = a_ii − Σ_{k<i} l_ik² d_k；l_ij = (a_ij − Σ_{k<j} l_ik l_jk d_k) / d_j。
///   模式取 A 的严格下三角模式（IC(0)：不引入任何填充）；求和项只取
///   **同时在 i 行与 j 行模式内**的 k（IC(0) 的经典模式规则）。
XfStatus FactorIc(const PrecondImpl* p, const int64_t* rowPtr, const int32_t* colIdx,
                   const double* a)
{
    const int64_t n = p->n;

    for (int64_t i = 0; i < n; ++i) {
        const int64_t rb = rowPtr[i];
        const int64_t re = rowPtr[i + 1];

        int64_t lPos = p->lOff[i];
        double dsum = 0.0;
        for (int64_t q = rb; q < re; ++q) {
            const int32_t j = colIdx[q];
            if (j >= i) {
                break;           ///< 模式列升序 ⇒ 之后皆为上三角
            }
            double s = a[q];
            /* Σ_{k<j} l_ik l_jk d_k：k 必须同时在 j 的 L 段与本行模式下。
               游标按 j 逐个复位（不同 j 的 k 集合不单调，故不可跨 j 复用）。*/
            int64_t ip = lPos;
            for (int64_t t = p->lOff[j]; t < p->lEnd[j]; ++t) {
                const int32_t k = p->lCol[t];
                if (k >= j) {
                    break;
                }
                while (ip < lPos && p->lCol[ip] < k) {
                    ++ip;
                }
                if (ip >= lPos || p->lCol[ip] != k) {
                    continue;   ///< 本行无该 k ⇒ 该项不存在
                }
                s -= p->lVal[ip] * p->lVal[t] * p->diag[k];
            }
            if (p->diag[j] == 0.0) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 零主元 ⇒ 明确失败码
            }
            const double lij = s / p->diag[j];
            p->lCol[lPos] = j;
            p->lVal[lPos] = lij;
            ++lPos;
            dsum += lij * lij * p->diag[j];
        }
        p->lEnd[i] = lPos;

        /* d_i = a_ii − Σ l_ik² d_k */
        double aii = 0.0;
        bool hasDiag = false;
        for (int64_t q = rb; q < re; ++q) {
            if (colIdx[q] == i) {
                aii = a[q];
                hasDiag = true;
                break;
            }
        }
        if (!hasDiag) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 无对角元 ⇒ 奇异
        }
        const double di = aii - dsum;
        if (di == 0.0) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 零主元 ⇒ 明确失败码
        }
        if (di < 0.0) {
            return XF_LINALG_PRECOND_APPLIC;  ///< 非 SPD ⇒ IC 的前提不满足
        }
        p->diag[i] = di;
    }
    return XF_OK;
}

/* ── 施加（Apply）────────────────────────────────────────────────────────── */

/// ILU 族施加：z ← U⁻¹ L⁻¹ r。
///   前代用 L 段（单位对角），回代用 U 段（对角在首元）。
///   @param[out] z  回代结果（写满 n 项后调用方才拷贝到 out）。
XfStatus ApplyIlu(const PrecondImpl* p, const double* r, double* z, double* work)
{
    const int64_t n = p->n;
    double* const y = work;
    for (int64_t i = 0; i < n; ++i) {
        double s = r[i];
        for (int64_t t = p->lOff[i]; t < p->lEnd[i]; ++t) {
            s -= p->lVal[t] * y[p->lCol[t]];
        }
        y[i] = s;
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = y[i];
        for (int64_t t = p->uOff[i] + 1; t < p->uEnd[i]; ++t) {
            s -= p->uVal[t] * z[p->uCol[t]];
        }
        const double ukk = p->uVal[p->uOff[i]];
        if (ukk == 0.0) {
            return XF_LINALG_SINGULAR;
        }
        z[i] = s / ukk;
    }
    return XF_OK;
}

/// IC 施加：z ← L⁻ᵀ D⁻¹ L⁻¹ r。
///   回代用**散射**形式（按行号降序，把 L(k,i)·w_k 从 w_i 中减去）——
///   散射形式使**行式存储**即可完成，无需另存转置。
XfStatus ApplyIc(const PrecondImpl* p, const double* r, double* z, double* work)
{
    const int64_t n = p->n;
    double* const y = work;
    for (int64_t i = 0; i < n; ++i) {
        double s = r[i];
        for (int64_t t = p->lOff[i]; t < p->lEnd[i]; ++t) {
            s -= p->lVal[t] * y[p->lCol[t]];
        }
        y[i] = s;
    }
    for (int64_t i = 0; i < n; ++i) {
        if (p->diag[i] == 0.0) {
            return XF_LINALG_SINGULAR;
        }
        y[i] /= p->diag[i];
    }
    for (int64_t i = 0; i < n; ++i) {
        z[i] = y[i];
    }
    for (int64_t k = n - 1; k >= 0; --k) {
        const double wk = z[k];
        for (int64_t t = p->lOff[k]; t < p->lEnd[k]; ++t) {
            const int32_t i = p->lCol[t];
            z[i] -= p->lVal[t] * wk;
        }
    }
    return XF_OK;
}

/// 把暂存缓冲 `work` 拷进出参 `z`（**成功才写**；非有限值 ⇒ XF_OVERFLOW）。
///
/// ⚠ **为什么抽成共用段**：裸通道接缝 `XfPrec_ApplyRaw` 的两条路径
///   （内建族 / USER 族的 v2 布局）**必须**有**逐字相同**的出口口径
///   ——「失败不写出参」+「非有限值不混进迭代器」⇒ 抽成一处 ⇒ 两条路径
///   不会随各自的演化而漂移。
/// @param[in]  work 暂存缓冲（长度 n）。
/// @param[out] z   输出（长度 n；**仅成功时写**）。
/// @param[in]  n   向量长度。
/// @return XF_OK；出现非有限值返回 XF_OVERFLOW（**不写出参**）。
XfStatus CopyWorkToOut(const double* work, double* z, int64_t n)
{
    for (int64_t i = 0; i < n; ++i) {
        if (!std::isfinite(work[i])) {
            return XF_OVERFLOW;
        }
        z[i] = work[i];   ///< 成功才写 z（失败不写出参）
    }
    return XF_OK;
}

/* ── vtable 注册表（进程级）───────────────────────────────────────────────
 *
 *  契约要求「vtable 注册 thread-safe」，故此处必须有进程级状态。为不落成**文件
 *  作用域**静态可变状态（lint L013 的形态），注册表放进函数内的函数级静态量，
 *  并以互斥量保护「登记/替换」与「读取」两段临界区。
 *
 *  **登记语义（裁定 D-04 §2.4）**：同族（USER）vtable **允许重注册**，重注册
 *  视作**替换**：旧表被换下，其 `release` 槽被调用**恰好一次**——用户实现的
 *  私有上下文由注册表持有（`ctx` 字段），替换即交还所有权 ⇒ `release` 槽
 *  终于是可达的钩子，而不是形同虚设的空槽。
 *  ⚠ 与冻结头 `Precond.h` 的 @return「同 `kind` 重复注册返回 XF_BAD_PARAM 且
 *    不覆盖」相抵 ⇒ **已登记给负责人裁定**（公共头由负责人改，本组无权改）。
 *    本实现的取舍依据：头注的拒绝理由是「静默取后者」让调用方误判，而替换
 *    路径**显式**换表并**释放**旧实现，不存在「静默」——两次登记都是调用方
 *    的显式动作。
 *  ⚠ 生命周期：已构造的 USER 预条件器持有 vtable **副本**（含 ctx）⇒ 替换
 *    之后旧实例的 ctx 已被释放，旧实例**不得再被使用**（头注「进程级一次」
 *    意味着正常用法只有一次登记，替换是边界情形）。
 * ------------------------------------------------------------------------- */
struct UserSlot {
    std::mutex    mtx;      ///< 保护 vt / ready（登记与读取的临界区）
    XfPrecondVtable vt{};   ///< 已登记的用户能力表
    XfPrecondReleaseFn release = nullptr;  ///< 当前表的释放槽（替换时交还旧上下文）
    void*         releaseCtx = nullptr;     ///< 当前表的 ctx（释放槽的入参）
    bool          ready = false;   ///< 1 = 已登记
};

UserSlot& UserRegistry()
{
    static UserSlot s;
    return s;
}

/// 取用户 vtable 的**副本**（加锁）。未登记返回 false。
///   副本而非指针：注册表可能被替换（见上），实例不该被换表改写。
bool CopyUserVtable(XfPrecondVtable* out)
{
    if (out == nullptr) {
        return false;
    }
    UserSlot& slot = UserRegistry();
    std::lock_guard<std::mutex> lock(slot.mtx);
    if (!slot.ready) {
        return false;
    }
    *out = slot.vt;
    return true;
}

/// 内建族的族描述符（**只读视图**）。
///   内建族不经 vtable 通道构造（构造入口是 XfPrecond_Create），故其 build/apply
///   槽是**安全桩**：返回 XF_NOT_IMPLEMENTED 而不是空指针——调用方统一调用时
///   不会崩，且能立刻知道"该族不经此通道"。
int32_t BuiltinVtableStub(void*, XfMat, const XfPrecondOpts*)
{
    return XF_NOT_IMPLEMENTED;
}

int32_t BuiltinVtableStubApply(void*, XfField, XfField)
{
    return XF_NOT_IMPLEMENTED;
}

struct BuiltinTable {
    XfPrecondVtable v[10];
    BuiltinTable()
    {
        for (int32_t k = 0; k < 10; ++k) {
            v[k].structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
            v[k].version = kVtableVersion;
            v[k].kind = k;
            v[k]._pad0 = 0;
            v[k].ctx = nullptr;
            v[k].build = BuiltinVtableStub;
            v[k].apply = BuiltinVtableStubApply;
            v[k].refactor = nullptr;
            v[k].memBytes = nullptr;
            v[k].release = nullptr;
        }
    }
};

const XfPrecondVtable* BuiltinVtable(XfPrecondKind kind)
{
    static const BuiltinTable table;   ///< 首次查询时合成并缓存（magic static，线程安全）
    return &table.v[static_cast<int32_t>(kind)];
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  AMG（代数多重网格）—— XF_PRECOND_SA_AMG 的真实实现
 * ---------------------------------------------------------------------------
 *  **本版是什么（诚实边界，写在代码里以免被当成"通用 AMG"）**：
 *    · 粗化：SA 判据的**角点感知独立集**（强连接图 + 强对角占优资格门；
 *      角点伙伴也参与排斥 ⇒ 二维格点上得 **2×2 箱**、密度 1/4）
 *    · 延拓：**代数双线性插值**（Falgout 风格的无几何代数化；每个细点至多
 *      4 个粗邻居，箱内 0.75 / 箱外 0.25）；**轴结构不成立时退回分片常数**
 *    · 限制：R = Pᵀ（与 P 配对 ⇒ 粗层算子 A_c = Pᵀ A P **对称正定**）
 *    · 平滑：对称 Gauss–Seidel（ν₁ 前 / ν₂ 后）
 *    · 循环：**V / W 循环**（cycNums = 1 / 2；W 循环的**选项槽位借用**
 *      `XfPrecondOpts._pad0`，公共面提案见证据文档，公共头未改）
 *    · 顶层：V 循环（gmresDepth = 0）或**弹性 GMRES(d)**（gmresDepth > 0）
 *
 *  **为什么延拓不是 Falgout 的几何双线性**：Falgout 的双线性延拓要几何距离度量
 *  （各向异性方向上的投影长度），而 **L2 不认 FEM**（`src/CMakeLists.txt`
 *  的 L2 段硬纪律）⇒ 本层拿不到网格几何 ⇒ 用**图结构**复现同一组权重
 *  （格点上逐点等于经典几何双线性，见证据文档的权重对账）。
 *
 *  **实测的收敛品质（诚实边界，2026-10-20，证据文档
 *   `docs/DEFECTS/evidence/amg_quality_baseline.md`）**：
 *  单步 A-范数误差比（一阶模态协议，20×20 五点 Laplacian）：
 *    旧版（贪心 MIS + 分片常数）= **0.7381**（40² 网格上 **0.8545** ⇒ 即登记值 0.85）；
 *    新版（2×2 箱 + 代数双线性）= **0.3527**（默认配置）/ **0.1458**（两层结构）。
 *  粗层校正的**精确性不变量**保持：**插值空间内**的误差一步消到 5.4e-16
 *  （基线在「聚合上为常数」空间上为 7.5e-16 ⇒ 同一判据的特例）。
 *  ⇒ **仍未达经典 AMG 的 0.1–0.2 的全域水平**：根因已定位为
 *  **粗层的插值退化**（粗层算子的模板变宽 ⇒ 轴规则失效 ⇒ 退回分片常数，
 *  实测粗层插值条目/点 = 1.00）⇒ 层级越深、低频模态损失越多
 *  （实测 12² 0.1768 → 48² 0.7117）。后续方向：换用对宽模板稳健的
 *  插值规则（共享邻居计数式的能量极小化插值）。
 *  ⇒ **仍可用**：作为 Krylov 的预条件器，FCG 迭代数 171 → 51（48×48 网格，
 *    降 3.35×）——**显著但远未到 3D 千万自由度的量级**。
 *
 *  **对称性口径**：`XF_MAT_SYMMETRIC` 的矩阵按**对称补全后的算子**工作
 *  （D-02-a 裁定：对称存储的实际算子就是对称补全，"只乘存储半边"才是缺陷）。
 *  `XF_MAT_GENERAL` 按给定值工作（本版**不**做对称性复核 ⇒ 非对称输入可能
 *  构造出"歪"但仍正定的粗层算子；SA 的强对角占优门会挡掉大部分此类输入）。
 *
 *  **确定性**：聚合顺序（行号升序）、Galerkin 折叠顺序（(行号, 列号) 升序）、
 *  平滑扫掠顺序（升序前扫 + 降序后扫）全部定序；**无 RNG、无哈希序遍历、
 *  无并行归约** ⇒ 同一输入两次构造逐位相同。
 * ------------------------------------------------------------------------- */

/* ── AMG 缺省常量（契约里没有对应选项字段 ⇒ **不暴露为选项**）───────────── */

/// 层级上限缺省（opts->amgMaxLevels == 0 时取此值；与 Precond.h 的注释一致）。
constexpr int32_t kAmgDefaultMaxLevels = 25;
/// 粗层直解阈值缺省（opts->amgCoarseNums == 0 时取此值；`04 篇 §7.4.2` 的 40）。
constexpr int32_t kAmgDefaultCoarseNums = 40;
/// 平滑次数缺省（opts->amgSweep == 0 时取此值；ν₁ = ν₂ = 1）。
constexpr int32_t kAmgDefaultSweep = 1;
/// 强连接阈值缺省（SA 判据的 θ；**契约里无对应选项** ⇒ 固定 0.25）。
constexpr double kAmgDefaultStrongConn = 0.25;
/// 最粗层稠密 Cholesky 规模上限的**下界**（旧的固定常量 512 ⇒ **降级为下界**）。
constexpr int64_t kAmgMinDenseCoarse = 512;
/// 最粗层稠密 Cholesky 规模上限的**绝对上界**（代价有界：m² 内存 + m³/3 分解）。
constexpr int64_t kAmgMaxDenseCoarseCap = 1024;
/// 单层**粗化比上限**（本层规模 / 下一层规模）。
///
/// @note **取值依据**：粗化比 > 4 ⇒ 下一层太粗、无法表示误差的低频模态 ⇒
///   粗校正注入误差（实测：各向同性 40² 在粗化比 7.1 时单步 A-范数比 0.5838，
///   停在粗化比 5.6 的一层则降到 0.1767）。
constexpr int32_t kAmgMaxCoarseningRatio = 4;
/// 最粗层过大时的 SGS 兜底扫掠次数（直解不可行时的降级路径）。
constexpr int32_t kAmgCoarseFallbackSweeps = 30;
/// SA 资格门：合格行占比低于此值 ⇒ 判「矩阵前提不满足」（PRECOND_APPLIC）。
constexpr double kAmgEligibleRatio = 0.5;
/// 角点检测的**度上限**：超过则该点按「无角点伙伴」处理（成本有界、结果确定）。
constexpr int32_t kAmgMaxCornerDeg = 12;
/// 插值构造的**轴数上限**（每轴一个「箱内/箱外」邻居 ⇒ 组合数 2^轴数）。
constexpr int32_t kAmgMaxInterpAxes = 4;
/// 单轴内的**成员数上限**（超过 ⇒ 该点退回分片常数）。
constexpr int32_t kAmgMaxInterpAxisMem = 8;
/// 插值条目的**上限**（箱/轴规则 ≤ 2^轴数 = 16；修正经典插值 ≤ 度上限 32）。
constexpr int32_t kAmgMaxInterpTerms = 32;
/// 修正经典插值的**度上限**：超过则该点退回分片常数（成本有界、结果确定）。
///
/// @note **为什么需要**：修正经典插值对每个强邻居要扫一遍它的强邻居 ⇒ 代价
///   O(deg²)。粗层模板变宽后度可达 20+ ⇒ 不设上限则成本无界。
constexpr int32_t kAmgMaxInterpDeg = 32;
/// 粗层算子的**健康门比例**（最小对角 / 最大对角的下限）。
///
/// @note **取值依据**：实测健康粗层算子的比值 0.18–0.35（余量 3.6×–7×），
///   病态者 0.010 ⇒ 取 0.05 居中。
constexpr double kAmgCoarseHealthRatio = 0.015;
/// 双线性插值的**箱内权重**（2×2 箱的几何双线性值：1 − 0.5/2 = 0.75）。
constexpr double kAmgInterpOwnW = 0.75;
/// 双线性插值的**箱外权重**（0.5/2 = 0.25）。
constexpr double kAmgInterpOuterW = 0.25;
/// W 循环的循环型取值（1 = V、2 = W；见 ResolveAmgCfg 的槽位借用说明）。
constexpr int32_t kAmgCycleTypeW = 2;

/* ── 最粗层直解的规模上限（**规模相关**；裁定 85 DP-2 的实现形态）─────────── */

/**
 * @brief 最粗层允许走稠密 Cholesky 的规模上限（**随最细层规模 n 变化**）。
 *
 * @param[in] n 最细层（第 0 层）规模
 * @return 最粗层允许走稠密 Cholesky 的规模上限（超出 ⇒ SGS 兜底扫掠）
 *
 * @note **为什么不是固定常量**（裁定 85 DP-2 + 实测，证据见
 *   `docs/DEFECTS/evidence/amg_dense_threshold.md`）：
 *   ① 旧实现用**同一个固定常量 512** 同时管两件事：**「最粗层能不能直解」**与
 *      **「过粗层守卫何时停」** ⇒ 两者耦合。各向同性 48²（n = 2304）的第 1 层
 *      规模 576 恰好越过 512 ⇒ 守卫的「本层过大 ⇒ 不停」例外生效 ⇒ 被迫加出
 *      第 3 层（**可表示性负资产**：粗空间地板 0.3300 vs 2 层的 0.1255）⇒
 *      M2 = 0.1770（**伪影**；放开上限即降到 0.1002，其余 13 项逐位不变）。
 *   ② **固定常量只是把伪影挪到另一个规模**：等向同性族的第 1 层规模恒为 n/4 ⇒
 *      上限 C 只在 n ≤ 4C 时够用，n > 4C 的规模**必然复发**（实测 k = 56：
 *      第 1 层 784 > 768 ⇒ 伪影复发）。
 *   ③ 本式取 **n / kAmgMaxCoarseningRatio**（= 一步粗化后的规模 = 各向同性族的
 *      第 1 层规模）⇒ 上限随规模**自动跟随粗化结构** ⇒ 在覆盖范围内恒有
 *      「守卫要停的那一层拿得到精确直解」⇒ 伪影**不被挪到别的规模**。
 *   ④ **下界 512**：n ≤ 2048 时与旧实现**逐位相同**（13 项基线 + 全部 1 层 rig
 *      都落在这一段）⇒ 本改动的影响面被限制在 n > 2048 的规模。
 *   ⑤ **上界 1024**：稠密 Cholesky 的代价是 m² 内存 + m³/3 分解 ⇒ 必须封顶
 *      （实测见证据文档 §代价）。上界之外（n > 4096）伪影会复发 ⇒ **已登记**。
 */
int64_t DenseCoarseLimit(int64_t n)
{
    int64_t limit = n / kAmgMaxCoarseningRatio;   ///< 一步粗化后的规模（= 第 1 层）
    if (limit < kAmgMinDenseCoarse) {
        limit = kAmgMinDenseCoarse;               ///< 下界：保留旧行为（逐位相同）
    }
    if (limit > kAmgMaxDenseCoarseCap) {
        limit = kAmgMaxDenseCoarseCap;            ///< 上界：代价有界
    }
    return limit;
}

/* ── AMG **事前标量模型**的假设常数（只依赖模式与选项，**不依赖矩阵数值**）────
 *
 *  契约来源（`include/XF/Linalg/Precond.h` rev3 的 XfPrecond_EstimateMemory）：
 *      「本入口不分配任何内存（O(1) + O(层数) 的标量模型），可在选型循环里
 *        反复调用对比 ILU0/ILUT/AMG 三条路线的预算。」
 *      「AMG 族的层级规模取决于实际聚合结果（贪心 MIS），解析式给不出精确值
 *        ⇒ AMG 族是**量级估计**（标量模型、不分配内存、落在实测值的同一数量级
 *        内），**不保证逐位同值**。」
 *  ⇒ 下面三个常数就是该标量模型的**全部**假设；每个都写明取值与依据。
 * ------------------------------------------------------------------------- */

/// 第 0 层的粗化比（n → n₁）。
///
/// @note **依据**：SA 聚合 = 强连接图上的**角点感知独立集**（角点伙伴也排斥），
///   近邻图（2D 五点 / 3D 七点）上选出**密度 1/4** 的独立集 ⇒ 聚合 = **2×2 箱**
///   ⇒ 聚合数 = n/4。
///   **实测**（`docs/DEFECTS/evidence/amg_quality_baseline.md`）：4²…48² 五点
///   Laplacian ⇒ 聚合密度恒为 0.250、成员数分布恒为「全部 4 成员」⇒ 比值恰为 4。
///   ⚠ **旧值 2 的来历**：旧聚合是**贪心 MIS**（只按强连接排斥）⇒ 二维格点上
///   长出**棋盘格**（密度 1/2）⇒ 比值 2；那一层聚合是**各向异性**的（条形/L 形）
///   ⇒ 粗空间质量差（本项的根因）。
constexpr int64_t kAmgRatioFirst = 4;

/// 深层的粗化比（n_k → n_{k+1}，k ≥ 1）。
///
/// @note **依据**：粗层算子 A_c = PᵀAP（双线性 ⇒ 粗层是 9 点模板）⇒ 粗层的
///   强连接图度更高 ⇒ 角点感知聚合在粗层的箱结构**不如第 0 层规整**
///   （实测粗化比 5.8…6.3）。取 6。
///   **实测**：k=16 层级 256→64（粗层比 5.8）、k=20 层级 400→100（6.25）、
///   k=24 层级 576→144（5.76）、k=32 层级 1024→256（5.95）、
///   k=48 层级 2304→576→100（5.76）。
/// @note **与实现的关系**：本模型的深层层数推算必须与实现的**「过粗层守卫」**
///   （单层粗化比 ≤ kAmgMaxCoarseningRatio = 4，否则停在本层）**同口径** ⇒
///   深层的假设粗化比 6 > 4 ⇒ 在规模 ≤ 直解上限（DenseCoarseLimit(n)）的层上**必停**
///   ⇒ 预测层数 = 实际层数（在实测的 4²…48² 五点 Laplacian 上成立）。
constexpr int64_t kAmgRatioDeep = 6;

/// 粗层算子的**行长度增量**：nnz(粗层)/n(粗层) ≈ d(细层) + 本增量。
///
/// @note **依据**：一个聚合的邻域 = 其成员的近邻之并 ⇒ 聚合级算子的行长度
///   比细层多出**边界增量**。实测 2D 五点 Laplacian 上该增量为 +1.8…+2.0
///   （16²：4.75 → 6.38；48²：4.92 → 6.79）⇒ 取 2。
constexpr int64_t kAmgCoarseRowGrow = 2;

/* ── AMG 的内部结构 ───────────────────────────────────────────────────────── */

/// AMG 层级（每层一份：矩阵 + 聚合表）。
struct AmgLevel {
    int64_t  n = 0;            ///< 本层行数（自由度）
    int64_t  nnz = 0;          ///< 本层非零元数（**分配容量口径**）
    int64_t* rowPtr = nullptr; ///< 行指针（长度 n+1）
    int32_t* colIdx = nullptr; ///< 列索引（长度 nnz；行内升序）
    double*  val = nullptr;    ///< 数值（长度 nnz）
    double*  diag = nullptr;   ///< 对角元（长度 n）
    int32_t* aggOf = nullptr;  ///< 行 → 聚合号（长度 n；本层到下一层的插值）
    int64_t* pRowPtr = nullptr;///< 插值算子 P 的行指针（长度 n+1；细点 → 粗点条目）
    int32_t* pCol = nullptr;   ///< P 的列索引（粗点号；行内升序）
    double*  pVal = nullptr;   ///< P 的权重（行内升序；每行和 = 1）
    int64_t* tRowPtr = nullptr;///< Pᵀ 的行指针（长度 nc+1；粗点 → 贡献细点）
    int32_t* tNode = nullptr;  ///< Pᵀ 的细点号（行内升序）
    double*  tVal = nullptr;   ///< Pᵀ 的权重（= P[细点][粗点]）
    int64_t  nc = 0;           ///< 聚合数（下一层的行数）
};

/// AMG 的解析后配置（**构造期定型**；回显值即此处）。
struct AmgCfg {
    int32_t maxLevels = 0;
    int32_t coarseNums = 0;
    int32_t nu1 = 0;
    int32_t nu2 = 0;
    int32_t cycNums = 1;
    int32_t gmresDepth = 0;
    double  truncFactor = 0.0;
    double  strongConn = 0.0;
};

/// AMG 状态（挂在 PrecondImpl 的 amg 指针上；内存全在 Arena 上）。
struct AmgState {
    int32_t   levelNums = 0;    ///< 层级数（含第 0 层）
    AmgLevel* levels = nullptr; ///< 层级数组（长度 levelNums）
    int64_t   coarseNums = 0;   ///< 最粗层规模
    double*   chol = nullptr;   ///< 最粗层的稠密 Cholesky（下三角，行主序 m×m）
    double*   work = nullptr;   ///< 各层工作向量（每层 3×n_k：X / B / R）
    int64_t*  workOff = nullptr;///< 各层工作区偏移（长度 levelNums+1）
    double*   gv = nullptr;     ///< FGMRES 的 Krylov 基 V（(d+1)×n）
    double*   gz = nullptr;     ///< FGMRES 的预条件方向 Z（d×n）
    double*   gh = nullptr;     ///< FGMRES 的 Hessenberg（(d+1)×d）
    double*   gcs = nullptr;    ///< FGMRES 的 Givens 余弦（d）
    double*   gsn = nullptr;    ///< FGMRES 的 Givens 正弦（d）
    double*   gg = nullptr;     ///< FGMRES 的旋转后右端项（d+1）
    double*   gw = nullptr;     ///< FGMRES 的临时向量（n）
    double*   gy = nullptr;     ///< FGMRES 的最小二乘解（d+1）
    double*   zbuf = nullptr;   ///< Apply 的落盘缓冲（n；**失败不写出参**的暂存区）
    XfAmgConfig cfg{};          ///< 回显用的层级配置
};

/// AMG 的内存计划（三项口径；AskMem 与 EstimateMemory 共用）。
struct AmgMemPlan {
    int64_t valueDoubles = 0;  ///< 数值段的 double 个数
    int64_t indexI32 = 0;      ///< 索引段的 int32 个数
    int64_t indexI64 = 0;      ///< 索引段的 int64 个数
    int32_t levelNums = 0;     ///< 层级数
};

/// 构造期临时缓冲（**落在临时 Arena 上，构造结束即释放** ⇒ 不进内存画像）。
struct AmgScratch {
    int32_t* eligible = nullptr; ///< n：强对角占优资格（0/1）
    int32_t* aggOf = nullptr;     ///< n：聚合结果（构造期临时；确认要粗化后才落进层里）
    int32_t* stamp = nullptr;    ///< n：Galerkin 的列标记（代次法去重）
    int32_t* list = nullptr;     ///< n：Galerkin 的触及列清单
    int32_t* upper = nullptr;    ///< n：对称展开的上三角来数
    int64_t* pos = nullptr;      ///< n：写位置（聚合成员表 / 展开上三角）
    int64_t* aggOff = nullptr;   ///< n+1：聚合成员表行指针（构造期临时）
    int32_t* aggNode = nullptr;  ///< n：聚合成员（构造期临时；聚合内行号升序）
    int32_t* blocked = nullptr;  ///< n：角点感知种子的封锁标记
    int64_t* queue = nullptr;    ///< n：多源 BFS 的队列
    double*  srow = nullptr;     ///< n：行最大非对角幅值
    double*  acc = nullptr;      ///< n：Galerkin 的行累加器
};

/// 解析 AMG 的实际配置（**回显值即此处定型**）。
///
/// ⚠ **本函数是 5 个 amg* 选项的唯一消费者**：amgMaxLevels / amgCoarseNums /
///   amgSweep / amgGMRESDepth / amgTrunc 在此被真正读取并生效
///   （G10 死选项门禁的登记项据此消零）。
AmgCfg ResolveAmgCfg(const XfPrecondOpts* opts)
{
    AmgCfg c;
    c.maxLevels = (opts->amgMaxLevels > 0) ? opts->amgMaxLevels : kAmgDefaultMaxLevels;
    c.coarseNums = (opts->amgCoarseNums > 0) ? opts->amgCoarseNums : kAmgDefaultCoarseNums;
    const int32_t sweep = (opts->amgSweep > 0) ? opts->amgSweep : kAmgDefaultSweep;
    c.nu1 = sweep;
    c.nu2 = sweep;
    /* 循环型：1 = V、2 = W（**借用 `_pad0` 槽位**；公共头冻结期间不加字段）。
     * ⚠ **为什么借用槽位**：`XfPrecondOpts` 的字段进 ABI 快照 ⇒ 新增字段 =
     *   破坏性变更 ⇒ 公共头冻结期间不得加字段；而 `XfAmgConfig.cycNums` 的
     *   公共语义**已经**写明「1 = V 循环；2 = W 循环」⇒ 缺的只是**可达性**。
     *   提案（字段名、默认值、不破坏既有语义的论证）见
     *   `docs/DEFECTS/evidence/amg_quality_baseline.md` 的「公共面提案」段。
     * ⚠ **默认行为逐位不变**：槽位为 0（或任何非 2 的值）⇒ 恒 V 循环 ⇒
     *   既有调用方的结果与旧实现逐位相同；W 循环须显式写 2。*/
    c.cycNums = (opts->_pad0 == kAmgCycleTypeW) ? 2 : 1;
    c.gmresDepth = (opts->amgGMRESDepth > 0) ? opts->amgGMRESDepth : 0;
    c.truncFactor = (opts->amgTrunc > 0.0) ? static_cast<double>(opts->amgTrunc) : 0.0;
    c.strongConn = kAmgDefaultStrongConn;
    return c;
}

/// 分配构造期临时缓冲（**落在临时 Arena 上**）。
XfStatus AllocScratch(XfArena* arena, int64_t n, AmgScratch* sc)
{
    void* w = nullptr;
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->eligible = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->aggOf = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->stamp = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->list = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->upper = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    sc->pos = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    sc->aggOff = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->aggNode = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
    sc->blocked = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int64_t)), &w));
    sc->queue = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
    sc->srow = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
    sc->acc = static_cast<double*>(w);
    return XF_OK;
}

/// 把对称存储（下三角）展开成**完整对称算子**。
///
/// @param[in]  arena 目标 Arena
/// @param[in]  scratch 构造期临时缓冲（**上三角来数与写位置**）
/// @param[out] nnzOut 完整算子的非零元数
/// @return XF_LINALG_PRECOND_APPLIC：存储模式不是下三角（展开无意义 ⇒ 明确拒绝）
///
/// ⚠ **为什么必须展开**：对称存储的矩阵，其**实际算子**就是对称补全
///   （D-02-a 裁定）；AMG 的粗层算子按对称正定构造，只拿存储半边会得到
///   一个"三角形的算子"⇒ 粗层正定性、聚合判据全部失真。
/// ⚠ **列序**：完整行 = [存储半边（列号 ≤ 行号，升序）][镜像半边（列号 > 行号，
///   升序）] ⇒ 全行列号**整体升序**（与 L2 的行内列号升序纪律一致）。
XfStatus ExpandSymmetric(XfArena* arena, const int64_t* rowPtr, const int32_t* colIdx,
                          const double* val, int64_t n, AmgScratch* sc,
                          int64_t** rowPtrOut, int32_t** colIdxOut, double** valOut,
                          int64_t* nnzOut)
{
    /* ① 上三角来数：存储项 (r,c)（c<r）同时是完整行 c 的一个列 r */
    for (int64_t r = 0; r < n; ++r) {
        for (int64_t q = rowPtr[r]; q < rowPtr[r + 1]; ++q) {
            const int32_t c = colIdx[q];
            if (c > r) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 存储模式不是下三角 ⇒ 拒绝
            }
            if (c < r) {
                sc->upper[c] += 1;
            }
        }
    }
    /* ② 完整行计数 + 前缀和 */
    int64_t* const full = sc->pos;   ///< 复用 pos 段作完整行指针（n+1）
    full[0] = 0;
    for (int64_t i = 0; i < n; ++i) {
        full[i + 1] = full[i] + (rowPtr[i + 1] - rowPtr[i]) + sc->upper[i];
    }
    const int64_t nnzFull = full[n];
    /* ③ 分配 + 填充 */
    int64_t* newRow = nullptr;
    int32_t* newCol = nullptr;
    double* newVal = nullptr;
    void* w = nullptr;
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    newRow = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnzFull * static_cast<int64_t>(sizeof(int32_t)), &w));
    newCol = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnzFull * static_cast<int64_t>(sizeof(double)), &w));
    newVal = static_cast<double*>(w);
    for (int64_t i = 0; i < n; ++i) {
        newRow[i] = full[i];
        /* 上三角写位置：完整行 i 的镜像半边起点 */
        sc->pos[i] = full[i] + (rowPtr[i + 1] - rowPtr[i]);
    }
    for (int64_t r = 0; r < n; ++r) {
        const int64_t rb = rowPtr[r];
        const int64_t re = rowPtr[r + 1];
        for (int64_t q = rb; q < re; ++q) {
            const int32_t c = colIdx[q];
            const double v = val[q];
            const int64_t dst = newRow[r] + (q - rb);
            newCol[dst] = c;
            newVal[dst] = v;
            if (c < r) {
                const int64_t p = sc->pos[c];
                sc->pos[c] = p + 1;
                newCol[p] = static_cast<int32_t>(r);
                newVal[p] = v;
            }
        }
    }
    newRow[n] = nnzFull;
    *rowPtrOut = newRow;
    *colIdxOut = newCol;
    *valOut = newVal;
    *nnzOut = nnzFull;
    return XF_OK;
}

/// 抽取本层的对角元（**缺失或为零 ⇒ 明确失败码**，绝不产生 inf/NaN）。
XfStatus ExtractDiag(AmgLevel* L)
{
    for (int64_t i = 0; i < L->n; ++i) {
        double d = 0.0;
        bool found = false;
        for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
            if (L->colIdx[q] == i) {
                d = L->val[q];
                found = true;
                break;
            }
        }
        if (!found || d == 0.0) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 缺对角 / 零对角 ⇒ AMG 前提不满足
        }
        L->diag[i] = d;
    }
    return XF_OK;
}

/// 强连接判定：|A_ij| 相对**行最大非对角幅值**足够大。
///
/// @param srow 行 i 的最大非对角幅值；srowJ 行 j 的最大非对角幅值
/// @note 阈值取"行内最大非对角幅值"而非"对角元"：3D 七点 Laplacian 的对角是
///   6 而非对角元只有 1，用对角元作基准会判定"无强连接"⇒ 聚合退化成单点。
///   相对行内最大值的口径在 2D/3D 标准格点上都给出"全部近邻为强连接"，
///   这正是经典 AMG 在 Poisson 问题上的聚合图。
bool IsStrong(double w, double si, double sj, double theta)
{
    if (w <= 0.0) {
        return false;
    }
    return (w >= theta * si) || (w >= theta * sj);
}

/// 强连接邻接查询：v 是否为 u 的**强邻居**（行内列号升序线性扫描）。
///
/// @param[in] srow 各行的最大非对角幅值
bool IsStrongNeighbor(const AmgLevel* L, int64_t u, int32_t v, const double* srow, double theta)
{
    const int64_t rb = L->rowPtr[u];
    const int64_t re = L->rowPtr[u + 1];
    for (int64_t q = rb; q < re; ++q) {
        const int32_t j = L->colIdx[q];
        if (static_cast<int64_t>(j) == u) {
            continue;
        }
        const double w = std::fabs(L->val[q]);
        if (j == v && IsStrong(w, srow[u], srow[v], theta)) {
            return true;
        }
    }
    return false;
}

/// 「成角」判定：j、k 是否为 i 的**垂直**强邻居（格点上即对角伙伴）。
///
/// @note 判据要区分「垂直」与「共线隔一」：两者都有公共强邻居，但只有垂直情形
///   才构成一个 2×2 方块 ⇒ 用**转向检测**区分：公共邻居 z 之外，j 还有另一个
///   邻居 w（w≠z）也强连接 k ⇒ 路径 j→z→k 拐了弯 ⇒ 成角。
bool IsCornerPair(const AmgLevel* L, int64_t i, int32_t j, int32_t k, const double* srow,
                  double theta)
{
    const int64_t rb = L->rowPtr[j];
    const int64_t re = L->rowPtr[j + 1];
    for (int64_t q = rb; q < re; ++q) {
        const int32_t z = L->colIdx[q];
        if (static_cast<int64_t>(z) == i) {
            continue;
        }
        if (!IsStrongNeighbor(L, k, z, srow, theta)) {
            continue;
        }
        for (int64_t t = rb; t < re; ++t) {
            const int32_t w = L->colIdx[t];
            if (w == z) {
                continue;
            }
            if (IsStrongNeighbor(L, k, w, srow, theta)) {
                return true;
            }
        }
    }
    return false;
}

/// 把节点 i 的**角点伙伴**（格点上的对角格）就地标记为封锁（供种子选择用）。
///
/// ⚠ **为什么要角点感知**：普通 MIS 只按「强连接」排斥种子 ⇒ 二维格点上长出
///   **棋盘格**（密度 1/2）⇒ 聚合是条形/L 形 ⇒ 粗空间各向异性、品质差。
///   把「对角伙伴」也纳入排斥 ⇒ 种子间距变成 L∞ 距离 2 ⇒ 聚合是 **2×2 箱**
///   （密度 1/4）⇒ 粗空间各向同性。**无坐标、纯图论** ⇒ 通用矩阵同样适用。
/// ⚠ **度上限**：度太大时角点检测成本无界 ⇒ 按「无角点伙伴」处理（有界且确定）。
void MarkCornerPartners(const AmgLevel* L, int64_t i, const double* srow, double theta,
                        int32_t* blocked)
{
    const int64_t* const rowPtr = L->rowPtr;
    const int32_t* const colIdx = L->colIdx;
    const double* const val = L->val;
    if ((rowPtr[i + 1] - rowPtr[i]) > kAmgMaxCornerDeg) {
        return;
    }
    for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
        const int32_t j = colIdx[q];
        if (static_cast<int64_t>(j) == i) {
            continue;
        }
        if (!IsStrong(std::fabs(val[q]), srow[i], srow[j], theta)) {
            continue;   ///< 只看强邻居（非强邻居不构成箱边）
        }
        for (int64_t t = rowPtr[j]; t < rowPtr[j + 1]; ++t) {
            const int32_t z = colIdx[t];
            if (static_cast<int64_t>(z) == i || blocked[z] != 0) {
                continue;
            }
            for (int64_t p = rowPtr[i]; p < rowPtr[i + 1]; ++p) {
                const int32_t k = colIdx[p];
                if (static_cast<int64_t>(k) == i || k == j) {
                    continue;
                }
                if (!IsStrongNeighbor(L, k, z, srow, theta)) {
                    continue;
                }
                for (int64_t u = rowPtr[j]; u < rowPtr[j + 1]; ++u) {
                    const int32_t w = colIdx[u];
                    if (w == z) {
                        continue;
                    }
                    if (IsStrongNeighbor(L, k, w, srow, theta)) {
                        blocked[z] = 1;   ///< 转向 ⇒ z 是 i 的角点伙伴
                        break;
                    }
                }
                if (blocked[z] != 0) {
                    break;
                }
            }
        }
    }
}

/// SA 聚合：强连接图上的**角点感知独立集种子** + 强图最近种子分配 + 资格门。
///
/// @param[out] aggOf  行 → 聚合号（长度 L.n）
/// @param[out] ncOut  聚合数
/// @param[out] seedNums 种子数（诊断用）
/// @param[in]  enforce true = 前提不满足即失败（**只在第 0 层开**：那是用户矩阵
///                     的前提检查）；false = 资格门只作**种子偏好**，不合格的行
///                     退化为单点聚合（**粗层必须如此**：Galerkin 算子的对角占优
///                     本来就比原矩阵弱，拿它当硬门会让合法的多层结构被拒）
/// @return XF_LINALG_PRECOND_APPLIC：enforce 且合格行占比过低（矩阵不满足 SA 前提）
///
/// ⚠ **SA 的判据落点**：种子必须满足**强对角占优**
///   （|d_i| ≥ Σ_{j 强连接} |A_ij|），不合格的行**不做种子**（改被邻域吸收，
///   或退化为单点聚合）。这条判据**不依赖守恒量假设**⇒ 多材料界面处不会
///   像经典聚合那样把不同材料的自由度并进同一聚合（`Precond.h` 的选型理由）。
/// ⚠ **确定性**：行号升序扫描、吸收按行内列号升序 ⇒ 同一矩阵两次构造逐位相同。
XfStatus AggregateLevel(const AmgLevel* L, double theta, bool enforce, AmgScratch* sc,
                         int32_t* aggOf, int64_t* ncOut, int64_t* seedNumsOut)
{
    const int64_t n = L->n;
    const int64_t* const rowPtr = L->rowPtr;
    const int32_t* const colIdx = L->colIdx;
    const double* const val = L->val;
    const double* const diag = L->diag;
    int32_t* const eligible = sc->eligible;
    double* const srow = sc->srow;

    /* ① 行最大非对角幅值 */
    for (int64_t i = 0; i < n; ++i) {
        double m = 0.0;
        for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
            const int32_t j = colIdx[q];
            if (static_cast<int64_t>(j) == i) {
                continue;
            }
            const double w = std::fabs(val[q]);
            if (w > m) {
                m = w;
            }
        }
        srow[i] = m;
    }
    /* ② 强对角占优资格：|d_i| ≥ Σ_{j 强连接} |A_ij| */
    int64_t eligibleNums = 0;
    for (int64_t i = 0; i < n; ++i) {
        double mu = std::fabs(diag[i]);
        for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
            const int32_t j = colIdx[q];
            if (static_cast<int64_t>(j) == i) {
                continue;
            }
            const double w = std::fabs(val[q]);
            if (IsStrong(w, srow[i], srow[j], theta)) {
                mu -= w;
            }
        }
        eligible[i] = (mu >= 0.0) ? 1 : 0;
        eligibleNums += eligible[i];
    }
    if (enforce && (n <= 0 || static_cast<double>(eligibleNums) <
                              kAmgEligibleRatio * static_cast<double>(n))) {
        return XF_LINALG_PRECOND_APPLIC;   ///< SA 前提不满足（强对角占优面太小）
    }

    /* ③ 角点感知独立集种子（行号升序）：种子与种子之间**既不强连接、也不成角**
     *    ⇒ 二维格点上得 2×2 箱（密度 1/4），而非普通 MIS 的棋盘格（密度 1/2）。*/
    int32_t* const blocked = sc->blocked;
    int64_t* const queue = sc->queue;
    int64_t nc = 0;
    int64_t seedNums = 0;
    for (int64_t i = 0; i < n; ++i) {
        aggOf[i] = -1;
        blocked[i] = 0;
    }
    for (int64_t i = 0; i < n; ++i) {
        if (eligible[i] == 0 || blocked[i] != 0) {
            continue;               ///< 资格不合格 / 已被封锁 ⇒ 不做种子
        }
        const int32_t a = static_cast<int32_t>(nc);
        ++nc;
        ++seedNums;
        aggOf[i] = a;
        for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
            const int32_t j = colIdx[q];
            if (static_cast<int64_t>(j) == i) {
                continue;
            }
            const double w = std::fabs(val[q]);
            if (IsStrong(w, srow[i], srow[j], theta)) {
                blocked[j] = 1;       ///< 封锁强邻居（⇒ 种子间距 ≥ 2）
            }
        }
        MarkCornerPartners(L, i, srow, theta, blocked);   ///< 封锁角点伙伴
    }
    /* ④ 多源 BFS：每个点归给**最近的种子**（等距 ⇒ 种子号小者 ⇒ 行号升序定序）*/
    int64_t head = 0;
    int64_t tail = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (aggOf[i] >= 0) {
            queue[tail++] = i;
        }
    }
    while (head < tail) {
        const int64_t u = queue[head++];
        for (int64_t q = rowPtr[u]; q < rowPtr[u + 1]; ++q) {
            const int32_t v = colIdx[q];
            if (static_cast<int64_t>(v) == u) {
                continue;
            }
            const double w = std::fabs(val[q]);
            if (!IsStrong(w, srow[u], srow[v], theta)) {
                continue;
            }
            if (aggOf[v] >= 0) {
                continue;           ///< 已有归属（含种子本身）⇒ 不改
            }
            aggOf[v] = aggOf[u];
            queue[tail++] = v;
        }
    }
    /* ⑤ 剩余未分配的行（资格不合格且无强邻居）⇒ 单点聚合（行号升序）*/
    for (int64_t i = 0; i < n; ++i) {
        if (aggOf[i] == -1) {
            aggOf[i] = static_cast<int32_t>(nc);
            ++nc;
        }
    }
    *ncOut = nc;
    *seedNumsOut = seedNums;
    return XF_OK;
}

/// 构造聚合成员表（**聚合内行号升序**；构造期临时，不进 Apply 路径）。
void BuildAggTable(const AmgLevel* L, const int32_t* aggOf, int64_t nc, AmgScratch* sc)
{
    const int64_t n = L->n;
    int64_t* const aggOff = sc->aggOff;
    int32_t* const aggNode = sc->aggNode;
    int64_t* const pos = sc->pos;
    for (int64_t a = 0; a <= nc; ++a) {
        aggOff[a] = 0;
    }
    for (int64_t i = 0; i < n; ++i) {
        aggOff[aggOf[i] + 1] += 1;
    }
    for (int64_t a = 0; a < nc; ++a) {
        aggOff[a + 1] += aggOff[a];
    }
    for (int64_t a = 0; a < nc; ++a) {
        pos[a] = aggOff[a];
    }
    for (int64_t i = 0; i < n; ++i) {   ///< 行号升序 ⇒ 聚合内成员天然升序
        const int32_t a = aggOf[i];
        aggNode[pos[a]] = static_cast<int32_t>(i);
        pos[a] += 1;
    }
}

/// 计算各行的最大非对角幅值（强连接判据的基准）。
void ComputeRowMax(const AmgLevel* L, double* srow)
{
    const int64_t n = L->n;
    for (int64_t i = 0; i < n; ++i) {
        double m = 0.0;
        for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
            const int32_t j = L->colIdx[q];
            if (static_cast<int64_t>(j) == i) {
                continue;
            }
            const double w = std::fabs(L->val[q]);
            if (w > m) {
                m = w;
            }
        }
        srow[i] = m;
    }
}

/// outs[] 的**公共强邻居**（排除 i）：多轴组合对应的「对角格」。
///
/// @return 公共强邻居的细点号（-1 = 不存在 ⇒ 该组合作废）
int64_t CommonStrongNeighbor(const AmgLevel* L, const int32_t* outs, int32_t nOut,
                              const double* srow, double theta, int64_t i)
{
    const int64_t rb = L->rowPtr[outs[0]];
    const int64_t re = L->rowPtr[outs[0] + 1];
    for (int64_t q = rb; q < re; ++q) {
        const int32_t cand = L->colIdx[q];
        if (static_cast<int64_t>(cand) == i) {
            continue;
        }
        bool okAll = true;
        for (int32_t s = 1; s < nOut; ++s) {
            if (!IsStrongNeighbor(L, outs[s], cand, srow, theta)) {
                okAll = false;
                break;
            }
        }
        if (okAll) {
            return cand;
        }
    }
    return -1;
}

/// 取矩阵元 A[i][k]（**行内列号升序的线性扫描**；缺元 = 结构零）。
double EntryOf(const AmgLevel* L, int64_t i, int32_t k)
{
    for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
        if (L->colIdx[q] == k) {
            return L->val[q];
        }
    }
    return 0.0;
}

/// 修正经典插值（Ruge–Stüben modified classical interpolation）的权重。
///
/// @param[out] tCol 粗点号（行内升序；同粗点已合并）
/// @param[out] tVal 权重（与 tCol 同长；行和 = 1）
/// @return 条目个数（0 ⇒ 本规则不适用 ⇒ 调用方继续退化链）
///
/// ⚠ **为什么需要它（断点 1）**：箱/轴规则（InterpTermsOf）要求 i 的强邻居
///   能按「轴」划分、且每轴恰 1 个箱内邻居 ⇒ 它在**粗层**整体失效：粗层算子
///   A_c = PᵀAP 的模板变宽（2D 双线性 ⇒ 5×5），**对角邻居也成了强连接** ⇒
///   「成角」判据不再成立 ⇒ 旧实现把这些细点**退回分片常数**（逐层实测：
///   L0 插值 3.6–3.8 条/点 ⇒ **L1 及更深只有 1.00**）⇒ 粗层之间退化成
///   「一个粗点接一个粗点」⇒ 深层收敛品质上不去（单步 A-范数比 0.35~0.71）。
///
/// ⚠ **本规则的四点性质**：
///   ① **纯图论、无坐标、无几何**：只用强连接图 + 矩阵数值 ⇒ 任何模板都有定义；
///   ② **F 点 / C 点分类**（Ruge–Stüben）：对每个强邻居 j，把 j 的强邻居按
///      「|A_jk| ≥ θ·|A_ij|」分成 **F 邻居**（j 的 F 点）与 **C 邻居**——判据
///      就是**共享强邻居的计数**（C 邻居为空 ⇒ j 是 F 点；F 邻居只有 i ⇒ i 是
///      j 的唯一 F 邻居）⇒ 宽模板下依然有定义；
///   ③ **权重**：j 是 F 点 ⇒ 权重 1；j 是 C 点且 i 是 j 唯一的 F 邻居 ⇒ 权重
///      = −(1/A_ii)·Σ_{k∈C} A_ik·A_jk / A_jj（Ruge–Stüben 修正项）；
///   ④ **归一化**：行和 = 1（常数函数被保持）。
///
/// ⚠ **确定性**：行内列号升序扫描、按下标升序折叠 ⇒ 同一输入两次构造逐位相同。
/// ⚠ **无坐标、无坐标、无坐标**：本函数**不需要**任何几何量 ⇒ L2 不认 FEM 的
///   硬纪律不受影响。
int32_t ClassicalInterpTerms(const AmgLevel* L, int64_t i, const int32_t* aggOf, const double* srow,
                             double theta, int32_t* tCol, double* tVal)
{
    const int64_t* const rowPtr = L->rowPtr;
    const int32_t* const colIdx = L->colIdx;
    const double* const val = L->val;
    const double aii = L->diag[i];
    if (!(aii > 0.0) || (rowPtr[i + 1] - rowPtr[i]) > kAmgMaxInterpDeg) {
        return 0;   ///< 对角非正 / 度太大 ⇒ 成本无界 ⇒ 不适用
    }
    /* ① 逐强邻居 j 归类并累加权重（同粗点合并 ⇒ 先收集再排序）*/
    int32_t cand[kAmgMaxInterpTerms];
    double wgt[kAmgMaxInterpTerms];
    int32_t cnt = 0;
    for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
        const int32_t j = colIdx[q];
        if (static_cast<int64_t>(j) == i) {
            continue;
        }
        const double aij = val[q];
        if (!IsStrong(std::fabs(aij), srow[i], srow[j], theta)) {
            continue;   ///< 只取强邻居
        }
        /* j 的强邻居按「|A_jk| ≥ θ·|A_ij|」分成 F 邻居与 C 邻居 */
        bool jIsF = true;      ///< j 的强邻居里没有 C 点 ⇒ j 是 F 点
        bool iIsOnlyF = true;  ///< F 邻居里只有 i
        double cSum = 0.0;     ///< C 邻居的修正项之和
        for (int64_t t = rowPtr[j]; t < rowPtr[j + 1]; ++t) {
            const int32_t k = colIdx[t];
            if (static_cast<int64_t>(k) == j) {
                continue;
            }
            const double ajk = val[t];
            if (!IsStrong(std::fabs(ajk), srow[j], srow[k], theta)) {
                continue;       ///< 不是 j 的强邻居 ⇒ 不参与分类
            }
            if (std::fabs(ajk) >= theta * std::fabs(aij)) {
                if (static_cast<int64_t>(k) != i) {
                    iIsOnlyF = false;
                }
            } else {
                jIsF = false;
                cSum += EntryOf(L, i, k) * ajk;
            }
        }
        double w = 0.0;
        if (jIsF) {
            w = 1.0;                                    ///< j 是 F 点
        } else if (iIsOnlyF) {
            const double ajj = L->diag[j];
            if (!(ajj > 0.0)) {
                return 0;
            }
            w = -(1.0 / aii) * cSum / ajj;              ///< Ruge–Stüben 修正项
            if (w < 0.0) {
                w = 0.0;   ///< EXPERIMENT: 负权截断（非负变体）
            }
        }
        if (w == 0.0) {
            continue;                                   ///< 非 F 邻居且 i 不是唯一 F 邻居
        }
        if (cnt >= kAmgMaxInterpTerms) {
            return 0;                                   ///< 条目超限 ⇒ 退化
        }
        cand[cnt] = aggOf[j];
        wgt[cnt] = w;
        ++cnt;
    }
    if (cnt == 0) {
        return 0;
    }
    /* ② 粗点号升序（插入排序；条目数有界 ⇒ 代价有界）+ 同粗点合并 */
    for (int32_t t = 1; t < cnt; ++t) {
        const int32_t c = cand[t];
        const double v = wgt[t];
        int32_t s = t - 1;
        while (s >= 0 && cand[s] > c) {
            cand[s + 1] = cand[s];
            wgt[s + 1] = wgt[s];
            --s;
        }
        cand[s + 1] = c;
        wgt[s + 1] = v;
    }
    int32_t m = 0;
    double sum = 0.0;
    for (int32_t t = 0; t < cnt; ++t) {
        if (m > 0 && cand[m - 1] == cand[t]) {
            wgt[m - 1] += wgt[t];
        } else {
            cand[m] = cand[t];
            wgt[m] = wgt[t];
            ++m;
        }
    }
    for (int32_t t = 0; t < m; ++t) {
        sum += wgt[t];
    }
    if (!(std::fabs(sum) > 0.0) || !std::isfinite(sum)) {
        return 0;   ///< 权重和退化 ⇒ 不适用
    }
    /* ③ 行归一化（Σw = 1 ⇒ 常数函数被保持）
     * ⚠ **实测记录（不要改成锐化）**：把权重取二次幂（能量极小化式的「集中化」）
     *   实测**更差**：M2 普遍变差（20² 0.2274→0.2403、24² 0.1971→0.2142），
     *   且粗层算子更病态（40² Richardson 渐近因子 12.8→377、48² 0.65→100）
     *   ⇒ **集中化不是出路**，出路是健康门（判红即退回分片常数）。*/
    for (int32_t t = 0; t < m; ++t) {
        tCol[t] = cand[t];
        tVal[t] = wgt[t] / sum;
    }
    return m;
}

/// 平滑聚集（smoothed aggregation）插值：tentative（分片常数）+ 一次 Jacobi 平滑。
///
/// @param[in]  omega 阻尼系数（= 1/ρ_G；ρ_G = max_i Σ_{j 强邻居}|A_ij| / D_ii）
/// @param[out] tCol 粗点号（行内升序；同粗点已合并）
/// @param[out] tVal 权重（与 tCol 同长；行和 = 1）
/// @return 条目个数（0 ⇒ 本规则不适用 ⇒ 调用方继续退化链）
///
/// ⚠ **公式**（纯图论 + 算子数值，无坐标）：
///   P0[i][c] = δ(c, agg(i))（tentative）；
///   P1[i][c] = δ(c, agg(i)) − ω·(A·P0)[i][c] / D_ii，
///   其中 (A·P0)[i][c] = Σ_{j∈N(i) 强邻居, agg(j)=c} A_ij。
///   ⇒ 权重 = 「自身聚合的 1 份」+「各邻接聚合按耦合强度分摊的份额」。
///
/// ⚠ **为什么用它代替「修正经典插值」的 F/C 权重**（实测依据）：
///   ① F/C 权重是**弥散**的（每条强邻居分 1 份）⇒ 粗层算子 A_c = PᵀAP 的对角
///      元被摊薄 ⇒ 出现「对角 0.09 / 同层最大对角 9.17」的行（比值 0.0099）
///      ⇒ 粗层算子近乎奇异 ⇒ 粗校正**放大**误差（实测：各向同性 40² 的
///      Richardson 渐近因子 12.8 = 发散）；
///   ② 平滑聚集的权重**按耦合强度分摊**且**保留自身聚合的主导份额**
///      ⇒ 粗层算子的对角元不被摊薄 ⇒ 对角元/最大对角元的比值实测回到
///      0.18–0.46（健康区间）⇒ 健康门不再误判红。
///
/// ⚠ **确定性**：行内列号升序扫描、按下标升序折叠 ⇒ 同一输入两次构造逐位相同。
int32_t SmoothedAggInterpTerms(const AmgLevel* L, int64_t i, const int32_t* aggOf, const double* srow,
                               double theta, double omega, int32_t* tCol, double* tVal)
{
    const int64_t* const rowPtr = L->rowPtr;
    const int32_t* const colIdx = L->colIdx;
    const double* const val = L->val;
    const double dii = L->diag[i];
    if (!(dii > 0.0) || (rowPtr[i + 1] - rowPtr[i]) > kAmgMaxInterpDeg) {
        return 0;   ///< 对角非正 / 度太大 ⇒ 成本无界 ⇒ 不适用
    }
    /* ① 逐强邻居累加 (A·P0)[i][c]（同粗点合并 ⇒ 先收集再排序）*/
    int32_t cand[kAmgMaxInterpTerms];
    double acc[kAmgMaxInterpTerms];
    int32_t cnt = 0;
    for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
        const int32_t j = colIdx[q];
        if (static_cast<int64_t>(j) == i) {
            continue;
        }
        if (!IsStrong(std::fabs(val[q]), srow[i], srow[j], theta)) {
            continue;   ///< 只用强邻居
        }
        if (cnt >= kAmgMaxInterpTerms) {
            return 0;   ///< 条目超限 ⇒ 退化
        }
        cand[cnt] = aggOf[j];
        acc[cnt] = val[q];
        ++cnt;
    }
    /* ② 粗点号升序（插入排序；条目数有界 ⇒ 代价有界）+ 同粗点合并 */
    for (int32_t t = 1; t < cnt; ++t) {
        const int32_t c = cand[t];
        const double v = acc[t];
        int32_t s = t - 1;
        while (s >= 0 && cand[s] > c) {
            cand[s + 1] = cand[s];
            acc[s + 1] = acc[s];
            --s;
        }
        cand[s + 1] = c;
        acc[s + 1] = v;
    }
    int32_t m = 0;
    for (int32_t t = 0; t < cnt; ++t) {
        if (m > 0 && cand[m - 1] == cand[t]) {
            acc[m - 1] += acc[t];
        } else {
            cand[m] = cand[t];
            acc[m] = acc[t];
            ++m;
        }
    }
    /* ③ 权重：δ(c, agg(i)) − ω·acc[c]/D_ii */
    const int32_t own = aggOf[i];
    double wgt[kAmgMaxInterpTerms];
    bool haveOwn = false;
    double sum = 0.0;
    for (int32_t t = 0; t < m; ++t) {
        double w = -omega * acc[t] / dii;
        if (cand[t] == own) {
            w += 1.0;
            haveOwn = true;
        }
        wgt[t] = w;
        sum += w;
    }
    if (!haveOwn) {
        /* 自身聚合没有强邻居 ⇒ 单点支撑：P[i][agg(i)] = 1 */
        tCol[0] = own;
        tVal[0] = 1.0;
        return 1;
    }
    if (!(sum > 0.0) || !std::isfinite(sum)) {
        return 0;   ///< 权重和退化 ⇒ 不适用
    }
    /* ④ 行归一化（Σw = 1 ⇒ 常数函数被保持）*/
    for (int32_t t = 0; t < m; ++t) {
        tCol[t] = cand[t];
        tVal[t] = wgt[t] / sum;
    }
    return m;
}

/// 计算节点 i 的插值条目（(粗点, 权重) 对）。
///
/// @param[out] tCol 粗点号（行内升序；同粗点已合并）
/// @param[out] tVal 权重（与 tCol 同长；行和 = 1）
/// @return 条目个数（0 ⇒ 轴结构退化 ⇒ 调用方退回分片常数）
///
/// ⚠ **构造（无坐标、纯图论；格点上逐点等于经典 Falgout 双线性）**：
///   ① 把 i 的强邻居按「轴」划分：j、k 同轴 ⟺ 它们**不成角**（不成 2×2 方块）；
///   ② 每轴：箱内邻居（聚合与 i 相同）恰 1 个、箱外邻居至多 1 个 ⇒
///      1-D 帐篷权重 own = 0.75、outer = 0.25（2×2 箱的几何双线性值）；
///   ③ 各轴取 (own/outer) 的笛卡尔积 ⇒ 权重相乘；该组合的粗点 = 所选箱外
///      邻居的**公共强邻居**（对角格）所在的聚合（单轴时 = 该箱外邻居本身）；
///   ④ 行归一化（Σw = 1）⇒ 常数函数被保持。
int32_t InterpTermsOf(const AmgLevel* L, int64_t i, const int32_t* aggOf, const double* srow,
                      double theta, int32_t* tCol, double* tVal)
{
    const int64_t* const rowPtr = L->rowPtr;
    const int32_t* const colIdx = L->colIdx;
    const double* const val = L->val;
    if ((rowPtr[i + 1] - rowPtr[i]) > kAmgMaxCornerDeg) {
        return 0;   ///< 度太大 ⇒ 成本无界 ⇒ 退化
    }
    /* ① 轴划分：同轴 ⟺ 不成角 */
    int32_t axMem[kAmgMaxInterpAxes][kAmgMaxInterpAxisMem];
    int32_t axDeg[kAmgMaxInterpAxes];
    int32_t na = 0;
    for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
        const int32_t j = colIdx[q];
        if (static_cast<int64_t>(j) == i) {
            continue;
        }
        if (!IsStrong(std::fabs(val[q]), srow[i], srow[j], theta)) {
            continue;   ///< 只取强邻居
        }
        int32_t t = -1;
        for (int32_t a = 0; a < na; ++a) {
            bool same = true;
            for (int32_t m = 0; m < axDeg[a]; ++m) {
                if (IsCornerPair(L, i, j, axMem[a][m], srow, theta)) {
                    same = false;
                    break;
                }
            }
            if (same) {
                t = a;
                break;
            }
        }
        if (t < 0) {
            if (na >= kAmgMaxInterpAxes) {
                return 0;   ///< 轴数超限 ⇒ 退化
            }
            t = na++;
            axDeg[t] = 0;
        }
        if (axDeg[t] >= kAmgMaxInterpAxisMem) {
            return 0;       ///< 单轴成员超限 ⇒ 退化
        }
        axMem[t][axDeg[t]++] = j;
    }
    if (na == 0) {
        return 0;           ///< 无强邻居 ⇒ 退化
    }
    /* ② 每轴：箱内恰 1 个、箱外至多 1 个 */
    int32_t outN[kAmgMaxInterpAxes];
    for (int32_t a = 0; a < na; ++a) {
        int32_t inBox = 0;
        int32_t outBox = 0;
        int32_t on = -1;
        for (int32_t m = 0; m < axDeg[a]; ++m) {
            const int32_t j = axMem[a][m];
            if (aggOf[j] == aggOf[i]) {
                ++inBox;
            } else {
                ++outBox;
                if (on < 0) {
                    on = j;
                }
            }
        }
        if (inBox != 1 || outBox > 1) {
            return 0;       ///< 箱结构不成立 ⇒ 退化
        }
        outN[a] = on;
    }
    /* ③ 各轴 (own/outer) 的笛卡尔积 */
    const int32_t total = 1 << na;
    double sum = 0.0;
    int32_t cnt = 0;
    for (int32_t mask = 0; mask < total; ++mask) {
        double w = 1.0;
        int32_t outs[kAmgMaxInterpAxes];
        int32_t nOut = 0;
        bool bad = false;
        for (int32_t a = 0; a < na; ++a) {
            const bool outer = ((mask >> a) & 1) != 0;
            if (outer) {
                if (outN[a] < 0) {
                    bad = true;
                    break;
                }
                w *= kAmgInterpOuterW;
                outs[nOut++] = outN[a];
            } else {
                w *= kAmgInterpOwnW;
            }
        }
        if (bad || !(w > 0.0)) {
            continue;
        }
        int32_t target = aggOf[i];
        if (nOut == 1) {
            target = aggOf[outs[0]];
        } else if (nOut >= 2) {
            const int64_t z = CommonStrongNeighbor(L, outs, nOut, srow, theta, i);
            if (z < 0) {
                continue;
            }
            target = aggOf[z];
        }
        tCol[cnt] = target;
        tVal[cnt] = w;
        sum += w;
        ++cnt;
    }
    if (cnt == 0 || !(sum > 0.0)) {
        return 0;
    }
    /* ④ 归一化 + 粗点号升序（插入排序；条目数 ≤ 16 ⇒ 代价有界）+ 同粗点合并 */
    for (int32_t t = 0; t < cnt; ++t) {
        tVal[t] /= sum;
    }
    for (int32_t t = 1; t < cnt; ++t) {
        const int32_t c = tCol[t];
        const double v = tVal[t];
        int32_t s = t - 1;
        while (s >= 0 && tCol[s] > c) {
            tCol[s + 1] = tCol[s];
            tVal[s + 1] = tVal[s];
            --s;
        }
        tCol[s + 1] = c;
        tVal[s + 1] = v;
    }
    int32_t m = 0;
    for (int32_t t = 0; t < cnt; ++t) {
        if (m > 0 && tCol[m - 1] == tCol[t]) {
            tVal[m - 1] += tVal[t];
        } else {
            tCol[m] = tCol[t];
            tVal[m] = tVal[t];
            ++m;
        }
    }
    return m;
}

/// 本层的强连接图是否为**一维链**（最大强连接度 ≤ 2）。
///
/// ⚠ **为什么需要**：强各向异性算子（弱方向的耦合 ≪ 强连接阈值）⇒ 强连接图
///   退化成**一维链**（每点强邻居 ≤ 2）⇒ 聚合自然沿强方向成**线段**（方向线
///   聚合），但**插值**没有「箱」可成角 ⇒ 修正经典插值在这种图上给出弥散权重
///   ⇒ 粗层算子近乎奇异 ⇒ 粗校正**放大**误差（实测：各向异性 20² 的单步
///   A-范数比从 0.2228 爆到 8.64）。
///
/// @note 判据是**纯图论**（强连接度），不含坐标、不含几何量。
/// @note **只在第 0 层判一次**：一维性是**问题本身的属性**（弱方向的耦合在
///   整个层级里都弱），在粗层再判会被 Galerkin 产生的「距离 2」弱耦合干扰
///   （实测：各向异性第 1 层的强连接度是 4 而非 2，因为 Galerkin 把 y 方向的
///   弱耦合也写进了模板）⇒ 判据只认第 0 层 ⇒ **保守但稳定**。
bool LevelIsPathLike(const AmgLevel* L, const double* srow, double theta)
{
    for (int64_t i = 0; i < L->n; ++i) {
        int32_t deg = 0;
        for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
            const int32_t j = L->colIdx[q];
            if (static_cast<int64_t>(j) == i) {
                continue;
            }
            if (IsStrong(std::fabs(L->val[q]), srow[i], srow[j], theta)) {
                ++deg;
            }
        }
        if (deg > 2) {
            return false;   ///< 有度 ≥ 3 的点 ⇒ 不是一维链
        }
    }
    return true;
}

/// 平滑聚集插值的**阻尼系数** ω = 1/ρ_G（ρ_G = max_i Σ_{j 强邻居}|A_ij| / D_ii）。
///
/// ⚠ **取值依据**：ω·Σ_{j 强}|A_ij|/D_ii ≤ 1 ⇒ **自身聚合的权重恒非负**
///   （P1[i][agg(i)] = 1 − ω·Σ_{同聚合}|A_ij|/D_ii ≥ 0）⇒ 插值权重非负 ⇒
///   粗层算子保持 M-矩阵性质（对角占优、非对角非正）⇒ 粗校正稳定。
double StrongJacobiOmega(const AmgLevel* L, const double* srow, double theta)
{
    double rho = 0.0;
    for (int64_t i = 0; i < L->n; ++i) {
        const double dii = L->diag[i];
        if (!(dii > 0.0)) {
            continue;
        }
        double sum = 0.0;
        for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
            const int32_t j = L->colIdx[q];
            if (static_cast<int64_t>(j) == i) {
                continue;
            }
            if (IsStrong(std::fabs(L->val[q]), srow[i], srow[j], theta)) {
                sum += std::fabs(L->val[q]);
            }
        }
        const double r = sum / dii;
        if (r > rho) {
            rho = r;
        }
    }
    if (!(rho > 0.0)) {
        return 0.0;
    }
    return 1.0 / rho;
}

/// 本层细点 i 的插值条目（**箱/轴规则优先，不成立则用平滑聚集插值**）。
///
/// @param[in]  allowRobust false = 禁用修正经典插值（一维链层 ⇒ 走分片常数）
/// @param[out] usedRobust  true = 本行用的是「修正经典插值」
/// @return 条目个数（0 ⇒ 两条规则都不适用 ⇒ 调用方退回分片常数）
///
/// ⚠ **为什么是两级链**：箱/轴规则在**第 0 层**（窄模板）给出几何双线性
///   （实测 3.6–3.8 条/点），质量最好 ⇒ 保留为首选；它在**粗层**整体失效
///   （宽模板 ⇒ 成角判据不成立）⇒ 由修正经典插值接手（纯图论、模板无关）
///   ⇒ **粗层不再退化成分片常数**（实测：L1+ 由 1.00 条/点升到 ≫2）。
int32_t InterpTermsOfLevel(const AmgLevel* L, int64_t i, const int32_t* aggOf, const double* srow,
                           double theta, bool allowRobust, double omega, bool* usedRobust,
                           int32_t* tCol, double* tVal)
{
    const int32_t cnt = InterpTermsOf(L, i, aggOf, srow, theta, tCol, tVal);
    if (cnt > 0 || !allowRobust) {
        if (usedRobust != nullptr) {
            *usedRobust = false;
        }
        return cnt;
    }
    const int32_t cc = ClassicalInterpTerms(L, i, aggOf, srow, theta, tCol, tVal);
    if (cc > 0) {
        if (usedRobust != nullptr) {
            *usedRobust = true;
        }
        return cc;
    }
    /* 修正经典插值也不适用 ⇒ 退回「平滑聚集插值」（两者都不适用 ⇒ 分片常数）*/
    const int32_t rc = SmoothedAggInterpTerms(L, i, aggOf, srow, theta, omega, tCol, tVal);
    if (usedRobust != nullptr) {
        *usedRobust = (rc > 0);
    }
    return rc;
}

/// 粗层算子的**健康门**：最小对角元必须 ≥ 最大对角元的一个固定比例。
///
/// @note **为什么需要（实测依据）**：修正经典插值在**宽模板**上给出的权重是
///   「弥散」的（每条强邻居分 1 份）⇒ Galerkin 粗层算子 A_c = PᵀAP 的对角元
///   被摊薄 ⇒ 出现「对角 0.09 / 同层最大对角 9.17」的行（实测：40² 网格的第 2
///   层，比值 0.010）⇒ 粗层算子近乎奇异 ⇒ 粗校正**放大**误差（实测 Richardson
///   渐近因子 12.8 ⇒ 发散）。
/// @note **口径**：取「最小对角 / 最大对角」这一**尺度无关**的条件数代理 ⇒
///   健康的粗层算子余量充足（实测 L1：1.5625/4.4688 = 0.35；分片常数版 L2：
///   2.7344/15.0 = 0.18 ⇒ 均 ≫ 0.05）；病态者 0.010 ⇒ 判红。
bool CoarseOperatorHealthy(const AmgLevel* C)
{
    double dmin = 0.0;
    double dmax = 0.0;
    for (int64_t a = 0; a < C->n; ++a) {
        const double d = C->diag[a];
        if (a == 0 || d < dmin) {
            dmin = d;
        }
        if (a == 0 || d > dmax) {
            dmax = d;
        }
    }
    if (!(dmax > 0.0)) {
        return false;   ///< 全零对角 ⇒ 病态
    }
    return (dmin >= kAmgCoarseHealthRatio * dmax);
}

/// 构造本层的插值算子 P（及其转置 Pᵀ）。
///
/// @param[in]  arena 目标 Arena
/// @param[in]  L     本层（算子与强连接图）
/// @param[in]  aggOf 行 → 聚合号（本层的聚合结果）
/// @param[in]  piecewiseOnly true = 强制**分片常数**（健康门判红后的回退路径）
/// @param[in]  allowRobust  false = **禁用**修正经典插值（一维链问题 ⇒ 全层分片常数）
/// @param[out] robustRows 用「修正经典插值」的细点数（0 ⇒ 本层全是箱/轴或分片常数）
/// @param[out] out   本层的 P / Pᵀ（挂到本层的 p* 与 t* 字段）
/// @return XF_OK / XF_OOM
///
/// ⚠ **退化回退**：两条规则都不适用的细点 ⇒ 该行退化为**分片常数**
///   （P[i][agg(i)] = 1）⇒ 非格点矩阵上插值行为与旧实现同阶，且粗层校正
///   的精确性不变量（插值空间内一步消到机器精度）仍然成立。
/// ⚠ **两遍构造**：第 ① 遍数条目、第 ② 遍填数值（重算同一组条目 ⇒ 逐位一致）。
///   代价是角点判定算两遍，换来**零额外大缓冲**（临时缓冲不进内存画像）。
XfStatus BuildInterpolation(XfArena* arena, const AmgLevel* L, const int32_t* aggOf, int64_t nc,
                            double theta, AmgScratch* sc, bool piecewiseOnly, bool allowRobust,
                            int64_t* robustRows, AmgLevel* out)
{
    const int64_t n = L->n;
    ComputeRowMax(L, sc->srow);
    const double* const srow = sc->srow;
    int32_t termsCol[kAmgMaxInterpTerms];
    double termsVal[kAmgMaxInterpTerms];
    int64_t robust = 0;
    /* 阻尼系数（平滑聚集插值用；与本层算子强连接结构相关 ⇒ 逐层重算）*/
    const double omega = StrongJacobiOmega(L, srow, theta);

    void* w = nullptr;
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    int64_t* const pRow = static_cast<int64_t*>(w);
    /* ① 模式：逐行条目数（退化 ⇒ 1 条：分片常数）*/
    pRow[0] = 0;
    for (int64_t i = 0; i < n; ++i) {
        int32_t cnt = 0;
        if (!piecewiseOnly) {
            bool usedRobust = false;
            cnt = InterpTermsOfLevel(L, i, aggOf, srow, theta, allowRobust, omega, &usedRobust,
                                      termsCol, termsVal);
            if (usedRobust) {
                ++robust;
            }
        }
        pRow[i + 1] = pRow[i] + (cnt > 0 ? cnt : 1);
    }
    const int64_t nnzP = pRow[n];
    XF_PROPAGATE(AllocZero(arena, nnzP * static_cast<int64_t>(sizeof(int32_t)), &w));
    int32_t* const pCol = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnzP * static_cast<int64_t>(sizeof(double)), &w));
    double* const pVal = static_cast<double*>(w);
    /* ② 数值：重算条目并写入（同一函数 ⇒ 同一结果）*/
    for (int64_t i = 0; i < n; ++i) {
        int32_t cnt = 0;
        if (!piecewiseOnly) {
            cnt = InterpTermsOfLevel(L, i, aggOf, srow, theta, allowRobust, omega, nullptr,
                                      termsCol, termsVal);
        }
        const int64_t pos = pRow[i];
        if (cnt <= 0) {
            pCol[pos] = aggOf[i];
            pVal[pos] = 1.0;
            continue;
        }
        for (int32_t t = 0; t < cnt; ++t) {
            pCol[pos + t] = termsCol[t];
            pVal[pos + t] = termsVal[t];
        }
    }
    /* ③ 转置 Pᵀ：粗点 → 贡献细点（行内细点号升序 ⇒ 折叠顺序可控）*/
    int64_t* const cnt = sc->pos;   ///< 复用（长度 n+1 ≥ nc+1）
    for (int64_t b = 0; b <= nc; ++b) {
        cnt[b] = 0;
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t s = pRow[i]; s < pRow[i + 1]; ++s) {
            cnt[pCol[s]] += 1;
        }
    }
    XF_PROPAGATE(AllocZero(arena, (nc + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    int64_t* const tRow = static_cast<int64_t*>(w);
    tRow[0] = 0;
    for (int64_t b = 0; b < nc; ++b) {
        tRow[b + 1] = tRow[b] + cnt[b];
    }
    XF_PROPAGATE(AllocZero(arena, nnzP * static_cast<int64_t>(sizeof(int32_t)), &w));
    int32_t* const tNode = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnzP * static_cast<int64_t>(sizeof(double)), &w));
    double* const tVal = static_cast<double*>(w);
    for (int64_t b = 0; b < nc; ++b) {
        cnt[b] = tRow[b];   ///< 复用为写位置
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t s = pRow[i]; s < pRow[i + 1]; ++s) {
            const int32_t b = pCol[s];
            const int64_t p = cnt[b];
            cnt[b] = p + 1;
            tNode[p] = static_cast<int32_t>(i);
            tVal[p] = pVal[s];
        }
    }
    out->pRowPtr = pRow;
    out->pCol = pCol;
    out->pVal = pVal;
    out->tRowPtr = tRow;
    out->tNode = tNode;
    out->tVal = tVal;
    if (robustRows != nullptr) {
        *robustRows = robust;
    }
    return XF_OK;
}

/// Galerkin 粗层算子：A_c = Pᵀ·A·P（P = 插值算子；行 = 细点，列 = 粗点）。
///
/// @param[in]  mode 0 = 首次构造（算模式 + 数值）；1 = 重分解（模式冻结，只更数值）
/// @note 折叠顺序 = (细行号升序, 行内列号升序) ⇒ 逐位可复现，与线程数无关。
/// ⚠ **分片常数 P 时与旧口径逐位相同**：P[i][a] ≡ 1 ⇒ 权重因子恒 1 ⇒
///   折叠项 = Σ_{i∈a} Σ_{j∈b} A[i][j]（旧口径的同一串加法、同一顺序）。
/// ⚠ **为什么用 Pᵀ 的转置做贡献行**：粗行 a 的贡献细点 = {i : P[i][a] ≠ 0}，
///   它**不等于**聚合 a 的成员集（双线性时细点还会给别的聚合贡献）⇒ 必须按
///   Pᵀ 取；转置行内按细行号升序 ⇒ 折叠顺序仍是「细行号升序」。
/// ⚠ **截断因子只清零、不改模式**：截断门限依赖数值，若它能改模式，则
///   Refactor 的「位置集合冻结」承诺就不成立 ⇒ 模式冻结、值可清零。
XfStatus GalerkinCoarse(XfArena* arena, const AmgLevel* L, int64_t nc, double truncFactor,
                        int32_t mode, AmgLevel* next, AmgScratch* sc)
{
    const int64_t* const rowPtr = L->rowPtr;
    const int32_t* const colIdx = L->colIdx;
    const double* const val = L->val;
    const int64_t* const pRow = L->pRowPtr;
    const int32_t* const pCol = L->pCol;
    const double* const pVal = L->pVal;
    const int64_t* const tRow = L->tRowPtr;
    const int32_t* const tNode = L->tNode;
    const double* const tVal = L->tVal;
    int32_t* const stamp = sc->stamp;
    int32_t* const list = sc->list;
    double* const acc = sc->acc;
    int32_t gen = 0;

    if (mode == 0) {
        /* ① 符号：逐粗行统计触及列数（去重；贡献行取自 Pᵀ）*/
        int64_t total = 0;
        for (int64_t a = 0; a < nc; ++a) {
            gen += 1;
            int32_t cnt = 0;
            for (int64_t t = tRow[a]; t < tRow[a + 1]; ++t) {
                const int64_t i = tNode[t];
                for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                    const int32_t j = colIdx[q];
                    for (int64_t s = pRow[j]; s < pRow[j + 1]; ++s) {
                        const int32_t b = pCol[s];
                        if (stamp[b] != gen) {
                            stamp[b] = gen;
                            ++cnt;
                        }
                    }
                }
            }
            total += cnt;
        }
        /* ② 分配本层（列索引 + 数值 + 行指针 + 对角）*/
        void* w = nullptr;
        XF_PROPAGATE(AllocZero(arena, (nc + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        next->rowPtr = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, total * static_cast<int64_t>(sizeof(int32_t)), &w));
        next->colIdx = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, total * static_cast<int64_t>(sizeof(double)), &w));
        next->val = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, nc * static_cast<int64_t>(sizeof(double)), &w));
        next->diag = static_cast<double*>(w);
        next->n = nc;
        next->nnz = total;
        next->rowPtr[0] = 0;
        /* ③ 模式 + 数值：逐粗行扫（列号升序去重 ⇒ 行内列号升序）*/
        int64_t pos = 0;
        for (int64_t a = 0; a < nc; ++a) {
            gen += 1;
            int32_t cnt = 0;
            for (int64_t t = tRow[a]; t < tRow[a + 1]; ++t) {
                const int64_t i = tNode[t];
                const double pia = tVal[t];
                for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                    const int32_t j = colIdx[q];
                    const double aij = val[q];
                    for (int64_t s = pRow[j]; s < pRow[j + 1]; ++s) {
                        const int32_t b = pCol[s];
                        if (stamp[b] != gen) {
                            stamp[b] = gen;
                            list[cnt] = b;
                            ++cnt;
                            acc[b] = 0.0;
                        }
                        acc[b] += pia * aij * pVal[s];   ///< 折叠 = (行号升序, 列号升序)
                    }
                }
            }
            std::sort(list, list + cnt);
            for (int32_t t = 0; t < cnt; ++t) {
                next->colIdx[pos + t] = list[t];
                next->val[pos + t] = acc[list[t]];
            }
            pos += cnt;
            next->rowPtr[a + 1] = pos;
        }
    } else {
        /* 重分解：模式冻结 ⇒ 只重算数值（未触及的槽位写 0）*/
        for (int64_t a = 0; a < nc; ++a) {
            const int64_t rb = next->rowPtr[a];
            const int64_t re = next->rowPtr[a + 1];
            for (int64_t q = rb; q < re; ++q) {
                acc[next->colIdx[q]] = 0.0;
            }
            for (int64_t t = tRow[a]; t < tRow[a + 1]; ++t) {
                const int64_t i = tNode[t];
                const double pia = tVal[t];
                for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                    const int32_t j = colIdx[q];
                    const double aij = val[q];
                    for (int64_t s = pRow[j]; s < pRow[j + 1]; ++s) {
                        acc[pCol[s]] += pia * aij * pVal[s];
                    }
                }
            }
            for (int64_t q = rb; q < re; ++q) {
                next->val[q] = acc[next->colIdx[q]];
            }
        }
    }

    /* ④ 截断：行内相对门限下的耦合**清零**（位置保留 ⇒ 模式冻结）*/
    if (truncFactor > 0.0) {
        for (int64_t a = 0; a < nc; ++a) {
            const int64_t rb = next->rowPtr[a];
            const int64_t re = next->rowPtr[a + 1];
            double maxOff = 0.0;
            for (int64_t q = rb; q < re; ++q) {
                if (next->colIdx[q] == static_cast<int32_t>(a)) {
                    continue;   ///< 对角元永不截断
                }
                const double w = std::fabs(next->val[q]);
                if (w > maxOff) {
                    maxOff = w;
                }
            }
            if (maxOff <= 0.0) {
                continue;
            }
            const double gate = truncFactor * maxOff;
            for (int64_t q = rb; q < re; ++q) {
                if (next->colIdx[q] == static_cast<int32_t>(a)) {
                    continue;
                }
                if (std::fabs(next->val[q]) < gate) {
                    next->val[q] = 0.0;
                }
            }
        }
    }
    return XF_OK;
}

/// 稠密 Cholesky（下三角，行主序 m×m）：A = L·Lᵀ。
///
/// @return XF_LINALG_PRECOND_APPLIC：矩阵非正定（粗层算子前提不满足）
XfStatus DenseCholesky(const AmgLevel* L, double* chol, int64_t m)
{
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            double s = 0.0;
            for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
                if (L->colIdx[q] == static_cast<int32_t>(j)) {
                    s = L->val[q];
                    break;
                }
            }
            /* ⚠ **缺元 = 结构零**（不是失败）：粗层行只存"被触及"的列，
             *   两个聚合之间没有耦合时该列根本不在行里 ⇒ 按 0 参与分解。
             *   真正的失败只有一条：**对角元缺失或非正**（⇒ 粗层非正定）。*/
            for (int64_t k = 0; k < j; ++k) {
                s -= chol[i * m + k] * chol[j * m + k];
            }
            if (i == j) {
                if (!(s > 0.0)) {
                    return XF_LINALG_PRECOND_APPLIC;   ///< 非正定 ⇒ 明确失败码
                }
                chol[i * m + i] = std::sqrt(s);
            } else {
                chol[i * m + j] = s / chol[j * m + j];
            }
        }
    }
    return XF_OK;
}

/// 一遍对称 Gauss–Seidel 扫掠：解 A·e = r（e 从 0 起，**原地**更新）。
///
/// ⚠ 原地安全：前扫只读 e[j]（j<i，已写）、后扫只读 e[j]（j>i，已写），
///   而 r 在前扫阶段已逐项消费完 ⇒ e 与 r 可为同一块缓冲。
void SgsSweep(const AmgLevel* L, const double* r, double* e)
{
    const int64_t n = L->n;
    for (int64_t i = 0; i < n; ++i) {
        double s = r[i];
        for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
            const int32_t j = L->colIdx[q];
            if (static_cast<int64_t>(j) < i) {
                s -= L->val[q] * e[j];
            }
        }
        e[i] = s / L->diag[i];
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = e[i];
        for (int64_t q = L->rowPtr[i]; q < L->rowPtr[i + 1]; ++q) {
            const int32_t j = L->colIdx[q];
            if (static_cast<int64_t>(j) > i) {
                s -= L->val[q] * e[j];
            }
        }
        e[i] = s / L->diag[i];
    }
}

/// 最粗层的直接解（稠密 Cholesky；过大时退化为 SGS 兜底扫掠）。
void AmgCoarseSolve(const AmgState* st, int32_t level, double* x, const double* b)
{
    const AmgLevel* const L = &st->levels[level];
    if (st->chol != nullptr) {
        const int64_t m = st->coarseNums;
        for (int64_t i = 0; i < m; ++i) {
            double s = b[i];
            for (int64_t k = 0; k < i; ++k) {
                s -= st->chol[i * m + k] * x[k];
            }
            x[i] = s / st->chol[i * m + i];
        }
        for (int64_t i = m - 1; i >= 0; --i) {
            double s = x[i];
            for (int64_t k = i + 1; k < m; ++k) {
                s -= st->chol[k * m + i] * x[k];
            }
            x[i] = s / st->chol[i * m + i];
        }
        return;
    }
    /* 兜底：最粗层过大（> 直解规模上限）⇒ 直解不可行 ⇒ SGS 扫掠 */
    double* const r = st->work + st->workOff[level] + 2 * L->n;
    for (int64_t i = 0; i < L->n; ++i) {
        x[i] = 0.0;
    }
    for (int32_t s = 0; s < kAmgCoarseFallbackSweeps; ++s) {
        for (int64_t i = 0; i < L->n; ++i) {
            r[i] = b[i];
        }
        XfCsr_SpMVRaw(L->rowPtr, L->colIdx, L->val, L->n, x, r, -1.0, 1.0);
        SgsSweep(L, r, r);
        for (int64_t i = 0; i < L->n; ++i) {
            x[i] += r[i];
        }
    }
}

/// V 循环 / W 循环的前向声明（粗层校正在其之前定义、且要递归调用它）。
void AmgCycle(const AmgState* st, int32_t level, double* x, const double* b);

/// 粗层校正：细层残差 r ⇒ 细层校正量 P·A_c⁻¹·(Pᵀ·r)（**累加到 x**）。
///
/// @param[in]     level 细层号（本层 → 本层+1）
/// @param[in]     r     细层残差（长度 = 本层行数）
/// @param[in,out] x     细层解（**累加**校正量）
///
/// ⚠ **为什么抽成独立入口**：AMG 品质判据要量的是**内核真实**的粗层校正算子
///   （"聚合上为常数的误差一步消到机器精度"这条不变量就是它的定义）。
///   若探针侧复刻一份限制+延拓，两边会随实现漂移 ⇒ 判据就钉不住实现。
///   ⇒ 判据探针**直呼本函数**（层内私有，同一编译单元可见）。
/// ⚠ **粗层是递归循环、不是直解**：粗层若还有下一层，必须整条循环走完
///   （否则多层结构被悄悄压成"粗层一步解" ⇒ 收敛性质被偷换）。
void AmgCoarseCorrect(const AmgState* st, int32_t level, const double* r, double* x)
{
    const AmgLevel* const L = &st->levels[level];
    const AmgLevel* const C = &st->levels[level + 1];
    double* const xc = st->work + st->workOff[level + 1];
    double* const bc = st->work + st->workOff[level + 1] + C->n;
    for (int64_t a = 0; a < C->n; ++a) {
        bc[a] = 0.0;
        xc[a] = 0.0;
    }
    /* 限制：R = Pᵀ ⇒ bc[b] = Σ_i P[i][b]·r[i]（细行号升序、行内粗点号升序）*/
    for (int64_t i = 0; i < L->n; ++i) {
        for (int64_t s = L->pRowPtr[i]; s < L->pRowPtr[i + 1]; ++s) {
            bc[L->pCol[s]] += L->pVal[s] * r[i];
        }
    }
    AmgCycle(st, level + 1, xc, bc);
    /* 延拓：x[i] += Σ_b P[i][b]·xc[b]（细行号升序、行内粗点号升序）*/
    for (int64_t i = 0; i < L->n; ++i) {
        double s = 0.0;
        for (int64_t t = L->pRowPtr[i]; t < L->pRowPtr[i + 1]; ++t) {
            s += L->pVal[t] * xc[L->pCol[t]];
        }
        x[i] += s;
    }
}

/// V 循环 / W 循环（**循环型由 `cfg.cycNums` 定**：1 = V，2 = W）。
///
/// @param[in,out] x 本层的解（进：初值；出：校正后的解）
/// @param[in]     b 本层的右端
void AmgCycle(const AmgState* st, int32_t level, double* x, const double* b)
{
    const AmgLevel* const L = &st->levels[level];
    if (level == st->levelNums - 1) {
        AmgCoarseSolve(st, level, x, b);
        return;
    }
    double* const r = st->work + st->workOff[level] + 2 * L->n;
    const int32_t nu1 = st->cfg.nu1;
    const int32_t nu2 = st->cfg.nu2;
    const int32_t cyc = (st->cfg.cycNums >= 2) ? 2 : 1;

    /* ① 前平滑 ν₁ 次（对称 Gauss–Seidel 作用在残差上）*/
    for (int32_t s = 0; s < nu1; ++s) {
        for (int64_t i = 0; i < L->n; ++i) {
            r[i] = b[i];
        }
        XfCsr_SpMVRaw(L->rowPtr, L->colIdx, L->val, L->n, x, r, -1.0, 1.0);
        SgsSweep(L, r, r);
        for (int64_t i = 0; i < L->n; ++i) {
            x[i] += r[i];
        }
    }
    /* ② 粗层校正 ×cyc（V = 1 次；W = 2 次 ⇒ 粗层多解一遍）*/
    for (int32_t c = 0; c < cyc; ++c) {
        for (int64_t i = 0; i < L->n; ++i) {
            r[i] = b[i];
        }
        XfCsr_SpMVRaw(L->rowPtr, L->colIdx, L->val, L->n, x, r, -1.0, 1.0);
        AmgCoarseCorrect(st, level, r, x);
    }
    /* ③ 后平滑 ν₂ 次 */
    for (int32_t s = 0; s < nu2; ++s) {
        for (int64_t i = 0; i < L->n; ++i) {
            r[i] = b[i];
        }
        XfCsr_SpMVRaw(L->rowPtr, L->colIdx, L->val, L->n, x, r, -1.0, 1.0);
        SgsSweep(L, r, r);
        for (int64_t i = 0; i < L->n; ++i) {
            x[i] += r[i];
        }
    }
}

/// 弹性 GMRES(d)：Arnoldi 作用在 A 上，**预条件方向存 Z**。
///
/// ⚠ 变预条件器**必须**用 FGMRES（若把预条件后的向量直接当作 Krylov 基，
///   正交性会被破坏 ⇒ 收敛行为不可预期）。
/// ⚠ d = 0 时**不进入本路径**（走 V 循环）。
XfStatus AmgFgmres(const AmgState* st, const double* b, double* z)
{
    const int32_t d = st->cfg.gmresDepth;
    const int64_t n = st->levels[0].n;
    const AmgLevel* const L0 = &st->levels[0];
    double* const V = st->gv;
    double* const Z = st->gz;
    double* const H = st->gh;
    double* const cs = st->gcs;
    double* const sn = st->gsn;
    double* const g = st->gg;
    double* const y = st->gy;
    double* const w = st->gw;
    double* const bb = st->work + st->workOff[0] + n;
    double* const xx = st->work + st->workOff[0];

    for (int64_t i = 0; i < n; ++i) {
        z[i] = 0.0;
    }
    for (int32_t k = 0; k <= d; ++k) {
        g[k] = 0.0;
        y[k] = 0.0;
    }
    double nrm = 0.0;
    XfVec_DotRaw(b, b, n, &nrm);
    const double beta = std::sqrt(nrm);
    if (!(beta > 0.0)) {
        return XF_OK;   ///< 零右端 ⇒ 解为零
    }
    for (int64_t i = 0; i < n; ++i) {
        V[i] = b[i] / beta;
    }
    g[0] = beta;
    int32_t used = 0;
    for (int32_t j = 0; j < d; ++j) {
        double* const vj = V + static_cast<int64_t>(j) * n;
        double* const zj = Z + static_cast<int64_t>(j) * n;
        /* w = A·v_j */
        XfCsr_SpMVRaw(L0->rowPtr, L0->colIdx, L0->val, n, vj, w, 1.0, 0.0);
        /* z_j = M⁻¹·w（V 循环作预条件器）*/
        for (int64_t i = 0; i < n; ++i) {
            bb[i] = w[i];
            xx[i] = 0.0;
        }
        AmgCycle(st, 0, xx, bb);
        for (int64_t i = 0; i < n; ++i) {
            zj[i] = xx[i];
        }
        /* Arnoldi：经典 GS + 一次再正交化（确定性：分量升序折叠）*/
        for (int32_t i = 0; i <= j; ++i) {
            const double* const vi = V + static_cast<int64_t>(i) * n;
            double h = 0.0;
            XfVec_DotRaw(vi, w, n, &h);
            H[static_cast<int64_t>(i) * d + j] = h;
            XfVec_AxpyRaw(-h, w, vi, n);
        }
        for (int32_t i = 0; i <= j; ++i) {
            const double* const vi = V + static_cast<int64_t>(i) * n;
            double t = 0.0;
            XfVec_DotRaw(vi, w, n, &t);
            H[static_cast<int64_t>(i) * d + j] += t;
            XfVec_AxpyRaw(-t, w, vi, n);
        }
        double wn = 0.0;
        XfVec_DotRaw(w, w, n, &wn);
        wn = std::sqrt(wn);
        H[static_cast<int64_t>(j + 1) * d + j] = wn;
        if (wn > 0.0) {
            double* const vn = V + static_cast<int64_t>(j + 1) * n;
            XfVec_ScalRaw(vn, 1.0 / wn, n);
            XfVec_AxpyRaw(1.0, vn, w, n);
        }
        /* Givens 旋转（先作用旧旋转，再造新的）*/
        for (int32_t i = 0; i < j; ++i) {
            const double c = cs[i];
            const double s = sn[i];
            const double h1 = H[static_cast<int64_t>(i) * d + j];
            const double h2 = H[static_cast<int64_t>(i + 1) * d + j];
            H[static_cast<int64_t>(i) * d + j] = c * h1 + s * h2;
            H[static_cast<int64_t>(i + 1) * d + j] = -s * h1 + c * h2;
        }
        const double h1 = H[static_cast<int64_t>(j) * d + j];
        const double h2 = H[static_cast<int64_t>(j + 1) * d + j];
        const double rho = std::sqrt(h1 * h1 + h2 * h2);
        if (rho > 0.0) {
            cs[j] = h1 / rho;
            sn[j] = h2 / rho;
        } else {
            cs[j] = 1.0;
            sn[j] = 0.0;
        }
        H[static_cast<int64_t>(j) * d + j] = rho;
        H[static_cast<int64_t>(j + 1) * d + j] = 0.0;
        const double gj = g[j];
        const double gj1 = g[j + 1];
        g[j] = cs[j] * gj + sn[j] * gj1;
        g[j + 1] = -sn[j] * gj + cs[j] * gj1;
        used = j + 1;
        if (std::fabs(g[j + 1]) <= 1e-14 * beta) {
            break;   ///< 残差已到机器精度
        }
    }
    /* 回代：解上三角 H y = g */
    for (int32_t i = used - 1; i >= 0; --i) {
        double s = g[i];
        for (int32_t k = i + 1; k < used; ++k) {
            s -= H[static_cast<int64_t>(i) * d + k] * y[k];
        }
        const double piv = H[static_cast<int64_t>(i) * d + i];
        y[i] = (piv != 0.0) ? (s / piv) : 0.0;
    }
    /* z = Z·y */
    for (int32_t j = 0; j < used; ++j) {
        const double* const zj = Z + static_cast<int64_t>(j) * n;
        XfVec_AxpyRaw(y[j], z, zj, n);
    }
    return XF_OK;
}

/// 复制一层矩阵（模式 + 数值）到 Arena（**本层自持数据**：Apply 不依赖外部句柄）。
XfStatus CopyCsr(XfArena* arena, int64_t n, int64_t nnz, const int64_t* rowPtr,
                 const int32_t* colIdx, const double* val, AmgLevel* L)
{
    void* w = nullptr;
    XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    L->rowPtr = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnz * static_cast<int64_t>(sizeof(int32_t)), &w));
    L->colIdx = static_cast<int32_t*>(w);
    XF_PROPAGATE(AllocZero(arena, nnz * static_cast<int64_t>(sizeof(double)), &w));
    L->val = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
    L->diag = static_cast<double*>(w);
    L->n = n;
    L->nnz = nnz;
    for (int64_t i = 0; i <= n; ++i) {
        L->rowPtr[i] = rowPtr[i];
    }
    for (int64_t q = 0; q < nnz; ++q) {
        L->colIdx[q] = colIdx[q];
        L->val[q] = val[q];
    }
    return XF_OK;
}

/// AMG 层级构造（**分配 + 数值一次做完**）。
///
/// @param[in] arena        目标 Arena（持久状态全落在这里 ⇒ 随分析步整体释放）
/// @param[in] scratchArena 构造期临时 Arena（构造结束即销毁 ⇒ 不进内存画像）
/// @param[out] plan        内存计划（三项口径；与 AskMem / EstimateMemory 共用）
///
/// ⚠ **粗化停止条件**（三者任一即停）：本层规模 ≤ coarseNums（粗到阈值即直解）、
///   层数达 maxLevels、聚合不降规模（nc ≥ n）。
XfStatus BuildAmg(XfArena* arena, XfArena* scratchArena, const int64_t* rowPtr,
                  const int32_t* colIdx, const double* val, int64_t n, int32_t symmetry,
                  const AmgCfg& cfg, AmgState* st, AmgMemPlan* plan)
{
    AmgScratch sc;
    XF_PROPAGATE(AllocScratch(scratchArena, n, &sc));

    void* w = nullptr;
    /* ① 层级数组（容量 = maxLevels；实际层数更少时余量在 meta 段计入）*/
    XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(cfg.maxLevels) *
                                      static_cast<int64_t>(sizeof(AmgLevel)), &w));
    st->levels = static_cast<AmgLevel*>(w);

    /* ② 第 0 层：对称存储要先展开成完整对称算子（见 ExpandSymmetric 的口径说明）*/
    AmgLevel* const L0 = &st->levels[0];
    if (symmetry == XF_MAT_SYMMETRIC) {
        int64_t* r = nullptr;
        int32_t* c = nullptr;
        double* v = nullptr;
        int64_t nnz = 0;
        XF_PROPAGATE(ExpandSymmetric(arena, rowPtr, colIdx, val, n, &sc, &r, &c, &v, &nnz));
        L0->n = n;
        L0->nnz = nnz;
        L0->rowPtr = r;
        L0->colIdx = c;
        L0->val = v;
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        L0->diag = static_cast<double*>(w);
    } else {
        int64_t nnz = 0;
        for (int64_t i = 0; i < n; ++i) {
            nnz += rowPtr[i + 1] - rowPtr[i];
        }
        XF_PROPAGATE(CopyCsr(arena, n, nnz, rowPtr, colIdx, val, L0));
    }
    XF_PROPAGATE(ExtractDiag(L0));

    /* ③ 逐层粗化 */
    /* 一维链问题（强各向异性：弱方向的耦合 ≪ 强连接阈值 ⇒ 强连接图退化成链）
     * ⇒ **全层禁用修正经典插值**（它在链上给出弥散权重 ⇒ 粗层算子近乎奇异
     * ⇒ 粗校正放大误差）。判据只在**第 0 层**判一次（一维性是问题本身的属性）。*/
    ComputeRowMax(L0, sc.srow);
    const bool allowRobust = !LevelIsPathLike(L0, sc.srow, cfg.strongConn);
    /* 最粗层直解的规模上限（**随最细层规模 n 变化**；见 DenseCoarseLimit 的注）。*/
    const int64_t denseLimit = DenseCoarseLimit(n);
    int32_t level = 0;
    for (;;) {
        AmgLevel* const L = &st->levels[level];
        if (L->n <= cfg.coarseNums) {
            break;                       ///< 粗到阈值 ⇒ 直解
        }
        if (level + 1 >= cfg.maxLevels) {
            break;                       ///< 层数到上限 ⇒ 粗层强停
        }
        int64_t nc = 0;
        int64_t seeds = 0;
        XF_PROPAGATE(AggregateLevel(L, cfg.strongConn, level == 0, &sc, sc.aggOf, &nc, &seeds));
        if (nc >= L->n) {
            break;                       ///< 聚合不降规模 ⇒ 无益，停
        }
        /* ⚠ **「过粗层」守卫**：单层粗化比（本层规模 / 下一层规模）不得超过
         *   **kAmgMaxCoarseningRatio**。粗化比过大 ⇒ 下一层**太粗、无法表示误差的
         *   低频模态** ⇒ 粗校正把误差**注入**而不是消除（实测：各向同性 40² 的
         *   层级 1600→400→71→10（粗化比 7.1）时单步 A-范数比 0.5838；停在 71
         *   （1600→400→71）时降到 0.1767；48² 同理 0.2975 → 0.1716）。
         *   ⇒ **停在本层、由直解收尾**。
         *   ⚠ 本层规模**超过直解上限**（> denseLimit）时**不停**：否则最粗层
         *   会大到无法直解 ⇒ 仍按旧口径继续粗化。⚠ 该例外正是 iso48 伪影的成因
         *   （第 1 层 576 > 旧的固定上限 512 ⇒ 被迫加出第 3 层）⇒ 直解上限改为
         *   **随规模变化**（DenseCoarseLimit）后，该例外在覆盖范围内不再触发。*/
        if (nc * kAmgMaxCoarseningRatio < L->n && L->n <= denseLimit) {
            break;
        }
        BuildAggTable(L, sc.aggOf, nc, &sc);
        /* 聚合表落进本层（**只有真的要粗化才落** ⇒ 内存画像与实际分配一致）*/
        XF_PROPAGATE(AllocZero(arena, L->n * static_cast<int64_t>(sizeof(int32_t)), &w));
        L->aggOf = static_cast<int32_t*>(w);
        for (int64_t i = 0; i < L->n; ++i) {
            L->aggOf[i] = sc.aggOf[i];
        }
        L->nc = nc;   ///< 本层的聚合数（= 下一层的行数；转置 Pᵀ 的行数依据）
        /* 下一层：插值算子 P（及其转置 Pᵀ）+ Galerkin 粗层算子
         * ⚠ **P 挂在本层（细层）**：与 aggOf 同约定 —— 本层的 P 是「本层 → 下一层」
         *   的插值；Galerkin 用的正是本层的 P。*/
        AmgLevel* const C = &st->levels[level + 1];
        int64_t robustRows = 0;
        XF_PROPAGATE(BuildInterpolation(arena, L, L->aggOf, nc, cfg.strongConn, &sc, false,
                                        allowRobust, &robustRows, L));
        XF_PROPAGATE(GalerkinCoarse(arena, L, nc, cfg.truncFactor, 0, C, &sc));
        XF_PROPAGATE(ExtractDiag(C));
        /* 健康门：修正经典插值在宽模板上给出**弥散权重** ⇒ 粗层算子可能近乎奇异
         * （实测：40² 网格第 2 层出现「对角 0.09 / 最大非对角 1.95」的行 ⇒ 粗校正
         * 放大误差 ⇒ Richardson 渐近因子 12.8 = 发散）⇒ 判红时**本层退回分片常数
         * 插值**（旧行为）并重算粗层算子 ⇒ 绝不带着病态粗层算子往下走。
         * ⚠ 健康门读对角元 ⇒ 必须在 ExtractDiag **之后**。*/
        if (robustRows > 0 && !CoarseOperatorHealthy(C)) {
            XF_PROPAGATE(BuildInterpolation(arena, L, L->aggOf, nc, cfg.strongConn, &sc, true,
                                            allowRobust, nullptr, L));
            XF_PROPAGATE(GalerkinCoarse(arena, L, nc, cfg.truncFactor, 0, C, &sc));
            XF_PROPAGATE(ExtractDiag(C));
        }
        ++level;
    }
    st->levelNums = level + 1;

    /* ④ 各层工作区（每层 3×n_k：X / B / R）*/
    int64_t workDoubles = 0;
    for (int32_t k = 0; k < st->levelNums; ++k) {
        workDoubles += 3 * st->levels[k].n;
    }
    XF_PROPAGATE(AllocZero(arena, workDoubles * static_cast<int64_t>(sizeof(double)), &w));
    st->work = static_cast<double*>(w);
    XF_PROPAGATE(AllocZero(arena, (st->levelNums + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
    st->workOff = static_cast<int64_t*>(w);
    XF_PROPAGATE(AllocZero(arena, st->levels[0].n * static_cast<int64_t>(sizeof(double)), &w));
    st->zbuf = static_cast<double*>(w);
    {
        int64_t off = 0;
        for (int32_t k = 0; k < st->levelNums; ++k) {
            st->workOff[k] = off;
            off += 3 * st->levels[k].n;
        }
        st->workOff[st->levelNums] = off;
    }

    /* ⑤ 最粗层：稠密 Cholesky（过大则退化为 SGS 兜底）*/
    const int64_t coarseNums = st->levels[st->levelNums - 1].n;
    st->coarseNums = coarseNums;
    if (coarseNums <= denseLimit) {
        XF_PROPAGATE(AllocZero(arena, coarseNums * coarseNums * static_cast<int64_t>(sizeof(double)), &w));
        st->chol = static_cast<double*>(w);
        XF_PROPAGATE(DenseCholesky(&st->levels[st->levelNums - 1], st->chol, coarseNums));
    }

    /* ⑥ 顶层 GMRES 缓冲（gmresDepth > 0 时才分配）*/
    if (cfg.gmresDepth > 0) {
        const int64_t d = cfg.gmresDepth;
        const int64_t nn = st->levels[0].n;
        XF_PROPAGATE(AllocZero(arena, (d + 1) * nn * static_cast<int64_t>(sizeof(double)), &w));
        st->gv = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, d * nn * static_cast<int64_t>(sizeof(double)), &w));
        st->gz = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (d + 1) * d * static_cast<int64_t>(sizeof(double)), &w));
        st->gh = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (d + 1) * static_cast<int64_t>(sizeof(double)), &w));
        st->gcs = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (d + 1) * static_cast<int64_t>(sizeof(double)), &w));
        st->gsn = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (d + 1) * static_cast<int64_t>(sizeof(double)), &w));
        st->gg = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, nn * static_cast<int64_t>(sizeof(double)), &w));
        st->gw = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (d + 1) * static_cast<int64_t>(sizeof(double)), &w));
        st->gy = static_cast<double*>(w);
    }

    /* ⑦ 内存计划（**与实际分配逐项对应**）*/
    plan->levelNums = st->levelNums;
    for (int32_t k = 0; k < st->levelNums; ++k) {
        const AmgLevel* const L = &st->levels[k];
        plan->valueDoubles += L->nnz + L->n;      ///< val + diag
        plan->indexI32 += L->nnz;                 ///< colIdx
        plan->indexI64 += L->n + 1;               ///< rowPtr
        if (L->aggOf != nullptr) {
            plan->indexI32 += L->n;               ///< aggOf
        }
        if (L->pRowPtr != nullptr) {
            const int64_t nnzP = L->pRowPtr[L->n];
            plan->valueDoubles += 2 * nnzP;       ///< pVal + tVal
            plan->indexI32 += 2 * nnzP;           ///< pCol + tNode
            plan->indexI64 += (L->n + 1) + (L->nc + 1);   ///< pRowPtr + tRowPtr
        }
    }
    plan->valueDoubles += workDoubles;
    plan->valueDoubles += st->levels[0].n;          ///< zbuf（Apply 的暂存区）
    plan->indexI64 += st->levelNums + 1;          ///< workOff
    if (st->chol != nullptr) {
        plan->valueDoubles += coarseNums * coarseNums;
    }
    if (cfg.gmresDepth > 0) {
        const int64_t d = cfg.gmresDepth;
        const int64_t nn = st->levels[0].n;
        plan->valueDoubles += (d + 1) * nn + d * nn + (d + 1) * d + 3 * (d + 1) + nn + (d + 1);
    }
    return XF_OK;
}

/// 依内存计划填出 AMG 的三项与总和（**AskMem / EstimateMemory 共用同一公式**）。
void FillAmgModel(const AmgMemPlan& plan, int32_t maxLevels, int32_t estOnly,
                  XfPrecondMemModel* model)
{
    const int64_t values = AlignUp64(plan.valueDoubles * static_cast<int64_t>(sizeof(double)));
    const int64_t index = AlignUp64(plan.indexI32 * static_cast<int64_t>(sizeof(int32_t)) +
                                    plan.indexI64 * static_cast<int64_t>(sizeof(int64_t)));
    const int64_t meta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)) +
                                    static_cast<int64_t>(sizeof(AmgState)) +
                                    static_cast<int64_t>(maxLevels) *
                                        static_cast<int64_t>(sizeof(AmgLevel)));
    model->levelNums = plan.levelNums;
    model->estOnly = estOnly;
    model->valuesBytes = values;
    model->indexBytes = index;
    model->levelMetaBytes = meta;
    model->totalBytes = values + index + meta;
}

/// AMG 的**事前标量模型**计划（**零分配**：全部是标量累加，无指针、无数组）。
///
/// @note 与 `AmgMemPlan` 的区别：`AmgMemPlan` 是**构造后**回填的实测口径
///   （逐项对应真实分配），本计划是**构造前**的解析口径（层级规模靠假设推）。
struct AmgScalarPlan {
    int32_t levelNums = 0;    ///< 预估层数
    int64_t valueDoubles = 0; ///< 数值段的 double 个数
    int64_t indexI32 = 0;     ///< 索引段的 int32 个数
    int64_t indexI64 = 0;     ///< 索引段的 int64 个数
    int64_t coarseNums = 0;   ///< 最粗层规模（粗层稠密 Cholesky 的阶数 m）
};

/// 粗层算子的平均行长度（**纯整数**口径：d_coarse = (nnz_0 + Δ·n) / n）。
///
/// @note 刻意**不用浮点**：浮点乘加会被编译器**契约合并**成 FMA（-ffp-contract
///   默认 fast）⇒ 不同编译配置/优化级别下末位可能不同 ⇒ 破坏「同一输入逐位
///   相同」的纪律（`23 篇 §3`）。整数四舍五入在任何配置下逐位一致。
/// @note 防溢出：n 极大时中间量会溢出 int64 ⇒ 按上限饱和（该规模下真实内存早已
///   超出任何机器，饱和值只是"不撒谎"的占位，而不是回绕成负数）。
int64_t CoarseNnzOf(int64_t size, int64_t coarseNum, int64_t n)
{
    if (coarseNum > 0 && size > (INT64_MAX / coarseNum)) {
        return INT64_MAX;
    }
    return (size * coarseNum + n / 2) / n;
}

/// 由 n / 模式 / 选项推出 AMG 的**事前标量预算**（O(层数)，**零分配、零数值**）。
///
/// @param[in] n         阶数
/// @param[in] nnz       **存储侧**的非零元数（模式；对称存储时是下三角）
/// @param[in] diagNums  模式里对角元的个数（**模式里数**，不读数值）
/// @param[in] symmetric true = 存储按 XF_MAT_SYMMETRIC（第 0 层要对称补全）
/// @param[in] cfg       已解析的 AMG 配置（层级上限 / 粗解阈值 / GMRES 深度）
///
/// @note **只依赖** n、模式非零元数、对角元个数、对称性、选项 ⇒ 满足
///   `Precond.h` 的「标量模型取自 §7.2 的存储列与 §7.4 的层级规模假设」。
/// @note **不依赖矩阵数值**：SA 的聚合（强连接与对角占优）看的是**幅值**，
///   而事前预算只许用模式 ⇒ 层级规模按**粗化比假设**推（见 kAmgRatioFirst /
///   kAmgRatioDeep / kAmgCoarseRowGrow 的取值与依据）。
/// @note **已知边界**（诚实登记）：实际聚合若"不降规模"（nc ≥ n）会提前停，
///   事前模型**看不到**（那要看数值）⇒ 本模型在那种矩阵上会**高估**层数。
///   高估方向是安全的（估计不是承诺，调用方留余量）。
AmgScalarPlan PlanAmgScalar(int64_t n, int64_t nnz, int64_t diagNums, bool symmetric,
                             const AmgCfg& cfg)
{
    AmgScalarPlan plan;

    /* ① 第 0 层的非零元数：对称存储的算子 = **对称补全**
     *    （ExpandSymmetric：每个严格下三角元在对侧补一个镜像元）
     *    ⇒ nnz_0 = nnz_stored + (nnz_stored − n_diag) = 2·nnz_stored − n_diag。*/
    const int64_t nnz0 = symmetric ? (2 * nnz - diagNums) : nnz;
    /* 粗层平均行长度（**纯整数**）：d_coarse = (nnz_0 + Δ·n) / n（Δ = 行长度增量）*/
    const int64_t coarseNum = nnz0 + kAmgCoarseRowGrow * n;

    /* ② 层级规模序列（粗化比假设见上）+ 停止条件（与 BuildAmg 同口径）*/
    int64_t size = n;
    int32_t levels = 1;
    int64_t sumN = 0;
    int64_t sumNnz = 0;
    /* 最粗层直解的规模上限（**与 BuildAmg 同口径**：随最细层规模 n 变化）。*/
    const int64_t denseLimit = DenseCoarseLimit(n);
    for (;;) {
        sumN += size;
        const int64_t layerNnz = (levels == 1)
                                     ? nnz0
                                     : CoarseNnzOf(size, coarseNum, n);
        sumNnz = (sumNnz > INT64_MAX - layerNnz) ? INT64_MAX : (sumNnz + layerNnz);
        if (size <= cfg.coarseNums) {
            break;                      ///< 粗到阈值 ⇒ 直解（同实现的停止条件）
        }
        if (levels >= cfg.maxLevels) {
            break;                      ///< 层数到上限 ⇒ 粗层强停
        }
        const int64_t ratio = (levels == 1) ? kAmgRatioFirst : kAmgRatioDeep;
        /* 「过粗层」守卫（**与 BuildAmg 同口径**）：单层粗化比超过
         * kAmgMaxCoarseningRatio ⇒ 下一层太粗、无法表示误差的低频模态 ⇒
         * 停在本层由直解收尾（本层规模 ≤ 直解上限时才可行 ⇒ 更大的层不停）。*/
        if (ratio > kAmgMaxCoarseningRatio && size <= denseLimit) {
            break;
        }
        size = (size + ratio - 1) / ratio;   ///< 向上取整（规模不小于 1）
        ++levels;
    }
    plan.levelNums = levels;
    plan.coarseNums = size;   ///< 最粗层规模（break 时 size 即最粗层）

    /* ③ 数值段：各层矩阵（val + diag）+ 各层工作区（3×n）+ Apply 的 zbuf
     *    + 粗层稠密 Cholesky（m²）+ 顶层 GMRES 缓冲（深度 > 0 时才有）*/
    plan.valueDoubles = sumNnz + sumN;
    plan.valueDoubles += 3 * sumN;                     ///< 各层工作区（X / B / R）
    plan.valueDoubles += n;                            ///< zbuf（Apply 的暂存区）
    if (plan.coarseNums <= denseLimit) {
        plan.valueDoubles += plan.coarseNums * plan.coarseNums;   ///< 粗层 Cholesky
    }
    if (cfg.gmresDepth > 0) {
        const int64_t d = cfg.gmresDepth;
        plan.valueDoubles += (d + 1) * n + d * n + (d + 1) * d + 3 * (d + 1) + n + (d + 1);
    }

    /* ④ 索引段：colIdx（Σ nnz）+ aggOf（**除最粗层外**的 Σ n）+ rowPtr（Σ(n+1)）
     *    + workOff（层数 + 1）*/
    plan.indexI32 = sumNnz + (sumN - plan.coarseNums);
    plan.indexI64 = (sumN + levels) + (levels + 1);
    /* ⑤ 插值算子 P 及其转置 Pᵀ（2×2 箱双线性：内点 4 条、边界点更少
     *    ⇒ 估计略偏大；估计不是承诺，见本函数的"已知边界"）。*/
    const int64_t nnzP = 4 * sumN;
    plan.valueDoubles += 2 * nnzP;
    plan.indexI32 += 2 * nnzP;
    plan.indexI64 += (sumN + levels) + ((sumN + 3 * levels) / 4);
    return plan;
}

/// 把标量计划填进内存模型（**与 FillAmgModel 同口径的三项划分**）。
void FillAmgScalarModel(const AmgScalarPlan& plan, int32_t maxLevels,
                         XfPrecondMemModel* model)
{
    const int64_t values = AlignUp64(plan.valueDoubles * static_cast<int64_t>(sizeof(double)));
    const int64_t index = AlignUp64(plan.indexI32 * static_cast<int64_t>(sizeof(int32_t)) +
                                    plan.indexI64 * static_cast<int64_t>(sizeof(int64_t)));
    const int64_t meta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)) +
                                    static_cast<int64_t>(sizeof(AmgState)) +
                                    static_cast<int64_t>(maxLevels) *
                                        static_cast<int64_t>(sizeof(AmgLevel)));
    model->levelNums = plan.levelNums;
    model->estOnly = 1;   ///< 标量模型估计（恒 1 ⇒ 它是估计不是承诺）
    model->valuesBytes = values;
    model->indexBytes = index;
    model->levelMetaBytes = meta;
    model->totalBytes = values + index + meta;
}

/// AMG 的施加：z ← M⁻¹·r（V 循环或 FGMRES(d)）。
XfStatus AmgApply(const PrecondImpl* p, const double* r, double* z)
{
    const AmgState* const st = p->amg;
    if (st == nullptr) {
        return XF_BAD_PARAM;
    }
    const int64_t n = st->levels[0].n;
    if (st->cfg.gmresDepth > 0) {
        return AmgFgmres(st, r, z);
    }
    double* const x = st->work + st->workOff[0];
    double* const b = st->work + st->workOff[0] + n;
    for (int64_t i = 0; i < n; ++i) {
        b[i] = r[i];
        x[i] = 0.0;
    }
    AmgCycle(st, 0, x, b);
    for (int64_t i = 0; i < n; ++i) {
        z[i] = x[i];
    }
    return XF_OK;
}

/// AMG 的数值重分解：**模式冻结、只更数值**。
///
/// @param[in] rowPtr/colIdx/val 输入矩阵的当前模式与数值（模式须同构）
/// ⚠ **为什么恒复用符号**：SA 的聚合依赖矩阵**数值**（强连接与对角占优都看
///   幅值）⇒ 全量重聚合会改变层级规模，而 Refactor 的契约是"数值更新、
///   位置集合冻结"（`Precond.h`）⇒ 本路径恒复用聚合与延拓，只重算粗层耦合。
XfStatus AmgRefactor(const PrecondImpl* p, XfArena* scratchArena, const int64_t* rowPtr,
                     const int32_t* colIdx, const double* val, int64_t n, int32_t symmetry)
{
    AmgState* const st = p->amg;
    if (st == nullptr) {
        return XF_BAD_PARAM;
    }
    AmgScratch sc;
    XF_PROPAGATE(AllocScratch(scratchArena, n, &sc));

    /* ① 第 0 层重新取数（对称矩阵要重新展开）*/
    AmgLevel* const L0 = &st->levels[0];
    if (symmetry == XF_MAT_SYMMETRIC) {
        int64_t* r = nullptr;
        int32_t* c = nullptr;
        double* v = nullptr;
        int64_t nnz = 0;
        XF_PROPAGATE(ExpandSymmetric(scratchArena, rowPtr, colIdx, val, n, &sc, &r, &c, &v, &nnz));
        if (nnz != L0->nnz) {
            return XF_BAD_PARAM;   ///< 模式不同构（模式指纹已先查过，这里是兜底）
        }
        for (int64_t q = 0; q < nnz; ++q) {
            L0->val[q] = v[q];
        }
    } else {
        int64_t q = 0;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t t = rowPtr[i]; t < rowPtr[i + 1]; ++t, ++q) {
                L0->val[q] = val[t];
            }
        }
    }
    XF_PROPAGATE(ExtractDiag(L0));

    /* ② 逐层重算粗层耦合（模式冻结 ⇒ 只更数值）*/
    for (int32_t k = 0; k + 1 < st->levelNums; ++k) {
        AmgLevel* const L = &st->levels[k];
        AmgLevel* const C = &st->levels[k + 1];
        BuildAggTable(L, L->aggOf, C->n, &sc);
        XF_PROPAGATE(GalerkinCoarse(scratchArena, L, C->n, st->cfg.truncFactor, 1, C, &sc));
        XF_PROPAGATE(ExtractDiag(C));
    }

    /* ③ 最粗层的 Cholesky 随数值更新*/
    if (st->chol != nullptr) {
        const int64_t m = st->coarseNums;
        for (int64_t i = 0; i < m * m; ++i) {
            st->chol[i] = 0.0;
        }
        XF_PROPAGATE(DenseCholesky(&st->levels[st->levelNums - 1], st->chol, m));
    }
    return XF_OK;
}

/// AMG 族的构造（**族专用入口**：XfPrecond_Create 内部调用）。
///
/// @param[out] p 预条件器（其 amg 指针与三项内存口径在此填好）
XfStatus CreateAmg(XfArena* arena, const XfPrecondOpts* opts, const int64_t* rowPtr,
                   const int32_t* colIdx, const double* val, int64_t n, int32_t symmetry,
                   PrecondImpl* p)
{
    if (symmetry == XF_MAT_SKEW) {
        return XF_LINALG_PRECOND_APPLIC;   ///< 反对称矩阵上 AMG 无意义
    }
    const AmgCfg cfg = ResolveAmgCfg(opts);
    /* GMRES 深度的内存预检（避免先分配巨量再报 OOM）*/
    if (cfg.gmresDepth > 0) {
        const int64_t gmresBytes = (2 * static_cast<int64_t>(cfg.gmresDepth) + 3) * n *
                                   static_cast<int64_t>(sizeof(double));
        if (opts->memoryLimitBytes > 0 && gmresBytes > opts->memoryLimitBytes) {
            return XF_OOM;
        }
    }
    void* w = nullptr;
    XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(sizeof(AmgState)), &w));
    AmgState* const st = static_cast<AmgState*>(w);
    st->cfg.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
    st->cfg.coarseNums = cfg.coarseNums;
    st->cfg.maxLevels = cfg.maxLevels;
    st->cfg.nu1 = cfg.nu1;
    st->cfg.nu2 = cfg.nu2;
    st->cfg.cycNums = cfg.cycNums;
    st->cfg.gmresDepth = cfg.gmresDepth;
    st->cfg.truncFactor = cfg.truncFactor;
    st->cfg.strongConn = cfg.strongConn;

    /* 构造期临时 Arena（**构造结束即销毁** ⇒ 临时缓冲不进内存画像）*/
    XfArena* scratchArena = nullptr;
    const int64_t scratchHint = 128 * n;   ///< 聚合/插值/转置的临时缓冲
    const XfStatus cst = XfArena_Create(static_cast<size_t>(scratchHint > 0 ? scratchHint : 1),
                                        &scratchArena);
    if (cst != XF_OK) {
        return cst;
    }
    AmgMemPlan plan;
    const XfStatus bst = BuildAmg(arena, scratchArena, rowPtr, colIdx, val, n, symmetry, cfg,
                                  st, &plan);
    XfArena_Destroy(scratchArena);
    if (bst != XF_OK) {
        return bst;
    }

    XfPrecondMemModel model;
    model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    FillAmgModel(plan, cfg.maxLevels, 0, &model);
    p->bytesValues = model.valuesBytes;
    p->bytesIndex = model.indexBytes;
    p->bytesMeta = model.levelMetaBytes;
    p->amg = st;

    /* ── 内存上限（超限报 XF_OOM，**不静默降级**）── */
    if (opts->memoryLimitBytes > 0) {
        const int64_t total = p->bytesValues + p->bytesIndex + p->bytesMeta;
        if (total > opts->memoryLimitBytes) {
            p->amg = nullptr;
            return XF_OOM;
        }
    }
    return XF_OK;
}

}  // namespace

extern "C" {

/* ── 构造 ────────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_Create(XfArena* arena, XfMat mat, const XfPrecondOpts* opts,
                          XfPrecond* pre)
{
    if (arena == nullptr || opts == nullptr || pre == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfPrecondOpts))) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(mat) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (opts->kind < XF_PRECOND_NONE || opts->kind > XF_PRECOND_USER) {
        return XF_BAD_PARAM;
    }

    /* ── USER 族：参数原样交给用户的 build 槽 ──
     *
     * ⚠ **v2 优先、v1 回退**（ITER-VTABLE2）：v2 布局在 v1 前缀末尾追加了
     *   `applyRaw` 裸通道槽 ⇒ 它是**能进 Krylov 内层**的那一张 ⇒ **已登记
     *   v2 表**时走 v2；**未登记** v2 表时退回 v1 表（v1 的场级通道仍在用
     *   ⇒ 既有调用方不受影响）。
     * ⚠ **两套表互不串台**：v1 表进不了 v2 入口（`structSize` 严格相等门），
     *   v2 表也进不了 v1 入口 ⇒ 不会出现「拿到一张布局不匹配的表」。 */
    if (opts->kind == XF_PRECOND_USER) {
        const XfPrecondVtableV2* vt2p = nullptr;
        const XfStatus ask2 = XfPrecondRaw_AskVtable(XF_PRECOND_USER, &vt2p);
        if (ask2 == XF_OK && vt2p != nullptr) {
            const XfPrecondVtableV2 vt2 = *vt2p;  ///< 副本：注册表后续被替换也不改写本实例
            /* 取矩阵阶数：裸通道接缝按 `n == 预条件器的阶数` 判适用性 ⇒ v2 的
               USER 族**必须**在此记下阶数（v1 的 USER 族不设阶数 ⇒ 裸通道对它
               不可用；v2 有了自己的裸通道 ⇒ 必须可用）。*/
            const int64_t* rowPtr2 = nullptr;
            const int32_t* colIdx2 = nullptr;
            int64_t n2 = 0;
            int64_t nnz2 = 0;
            int32_t symmetry2 = XF_MAT_GENERAL;
            int32_t valueKind2 = XF_VALUE_F64;
            XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr2, &colIdx2, &n2, &nnz2,
                                           &symmetry2, &valueKind2));
            const int32_t st = vt2.build(vt2.ctx, mat, opts);   ///< 参数原样传递
            if (st != XF_OK) {
                return static_cast<XfStatus>(st);
            }
            void* pRaw2 = nullptr;
            XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(sizeof(PrecondImpl)), &pRaw2));
            PrecondImpl* p2 = static_cast<PrecondImpl*>(pRaw2);
            p2->kind = XF_PRECOND_USER;
            p2->n = n2;
            p2->isUser = 1;
            p2->isUserV2 = 1;
            p2->userVtV2 = vt2;
            p2->bytesMeta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)));
            BindPrecond(pre, p2);
            return XF_OK;
        }
        /* v1 回退：场级通道（`apply` 槽）仍在用 */
        XfPrecondVtable vt;
        if (!CopyUserVtable(&vt)) {
            return XF_NOT_IMPLEMENTED;   ///< 该族未登记（MILD）
        }
        /* ⚠ **补记阶数**（裁定 147 修的**潜伏缺陷**）：本分支原只设 `kind` /
         *   `isUser` / `userVt` ⇒ **`p->n` 恒 0**（`AllocZero`）⇒ ⇒ 读阶数的
         *   地方（`XfPrec_Describe` 的 `preN`、接缝的适用性判定）会拿到**假 0**
         *   ⇒ ⇒ 与 v2 路径**同款**取矩阵阶数。
         *   ⚠ 该缺陷**此前不可见**：USER 族在迭代入口被显式拒绝 ⇒ 从没走到接缝。*/
        const int64_t* rowPtr1 = nullptr;
        const int32_t* colIdx1 = nullptr;
        int64_t n1 = 0;
        int64_t nnz1 = 0;
        int32_t symmetry1 = XF_MAT_GENERAL;
        int32_t valueKind1 = XF_VALUE_F64;
        XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr1, &colIdx1, &n1, &nnz1,
                                           &symmetry1, &valueKind1));
        const int32_t st = vt.build(vt.ctx, mat, opts);   ///< 参数原样传递
        if (st != XF_OK) {
            return static_cast<XfStatus>(st);
        }
        void* pRaw = nullptr;
        XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(sizeof(PrecondImpl)), &pRaw));
        PrecondImpl* p = static_cast<PrecondImpl*>(pRaw);
        p->kind = XF_PRECOND_USER;
        p->n = n1;
        p->isUser = 1;
        p->userVt = vt;   ///< 副本：注册表后续被替换也不改写本实例的回调
        p->bytesMeta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)));
        BindPrecond(pre, p);
        return XF_OK;
    }

    /* ── 未实现的族：显式拒绝，绝不退回其它族 ── */
    if (opts->kind == XF_PRECOND_ILUB || opts->kind == XF_PRECOND_HM_AMG) {
        return XF_NOT_IMPLEMENTED;
    }

    /* ── 取矩阵模式与数值 ── */
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    if (valueKind != XF_VALUE_F64) {
        return XF_LINALG_PRECOND_APPLIC;   ///< 本层只实现双精度
    }
    if (n <= 0 || n > kMaxOrder) {
        return XF_BAD_PARAM;
    }
    const void* raw = nullptr;
    XF_PROPAGATE(XfCsr_ValueView(mat, &raw, &nnz));
    if (raw == nullptr) {
        return XF_BAD_PARAM;
    }
    const double* const a = static_cast<const double*>(raw);

    const bool needIlu = (opts->kind == XF_PRECOND_ILU0) ||
                         (opts->kind == XF_PRECOND_ILUK) ||
                         (opts->kind == XF_PRECOND_ILUT);
    const bool needIc = (opts->kind == XF_PRECOND_IC);
    if (needIc && symmetry != XF_MAT_SYMMETRIC) {
        return XF_LINALG_PRECOND_APPLIC;   ///< IC 要求对称（SPD）矩阵
    }
    /* ── ILU 族的对称一致模式（取代原 γ 门）────────────────────────────────
     *
     *  **原 γ 门**（对称声明 + ILU 族 ⇒ 构造期拒绝；D-08 裁定 33 ③ / 裁定 34）
     *  在此被**取代**：对称声明的矩阵上，ILU 族改走**对称一致**分解
     *  （完整对称算子 + M = L·D·Lᵀ 的对称施加）⇒ M⁻¹ **对称正定** ⇒
     *  **可用于 PCG**（CG 的共轭性前提成立）。一般声明的矩阵上仍是经典 ILU
     *  （LU 形式 ⇒ M⁻¹ 非对称 ⇒ 供 BiCGSTAB / GMRES 用，**不得**进 CG 内层）。
     *  ⚠ **触发信号**：`XfMat` 句柄已携带的对称性**声明**（`XF_MAT_SYMMETRIC`，
     *   经 `XfCsr_PatternView` 回传）——**公共面零变化、零新增取数路径**；
     *   **只读声明、不推断、不抽查**（对称性的显式校验走 `Oper.h` 的
     *   `XfMat_CheckSymmetry`）——与既有族门同源。
     *  ⚠ **落点硬约束不变**：本段仍**落在**上面「ILUB / HM_AMG ⇒
     *   `XF_NOT_IMPLEMENTED`」之后 ⇒ 那两个族在对称矩阵上的码不变
     *   （`TestPrecondAmg.cpp` 的判据⑤ 不红）。
     *  ⚠ **契约变更登记**：`Precond.h` rev6/rev7 的「ILU 族不产生对称分解 ⇒
     *   对称声明上被拒」两段**与本实现不再自洽** ⇒ 公共头由**负责人**改
     *   （本组无权改公共面目录）；本段的行为变更已登记在交付说明里。*/
    const bool symMode = needIlu && (symmetry == XF_MAT_SYMMETRIC);

    /* ── 分配结构体 ── */
    void* pRaw = nullptr;
    XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(sizeof(PrecondImpl)), &pRaw));
    PrecondImpl* p = static_cast<PrecondImpl*>(pRaw);
    p->kind = opts->kind;
    p->n = n;
    p->symMode = symMode ? 1 : 0;
    p->patternHash = HashPattern(n, nnz, rowPtr, colIdx);
    /* 复用符号的开关（头注：`1 = 复用数值分解路径（因子结构不变时）`）：
     * Refactor 只拿到句柄，拿不到 opts ⇒ 该语义必须**在构造期**记下来。*/
    p->reuseSymbolic = (opts->reuseSymbolic != 0) ? 1 : 0;

    /* 填充上限：ILU0 = 0（不引入填充）；ILUK = opts.iluFill（0 ⇒ 按 ILU0）；
       ILUT = opts.iluFill（0 ⇒ 缺省）*/
    if (opts->kind == XF_PRECOND_ILUK) {
        p->fillCap = opts->iluFill > 0 ? opts->iluFill : 0;
    } else if (opts->kind == XF_PRECOND_ILUT) {
        p->fillCap = opts->iluFill > 0 ? opts->iluFill : kDefaultIlutFill;
    }

    /* 幅值门限：ILUT 的双阈值（绝对幅值）。0 ⇒ 缺省（按矩阵幅值定标） */
    if (opts->kind == XF_PRECOND_ILUT) {
        double amax = 0.0;
        for (int64_t q = 0; q < nnz; ++q) {
            const double v = std::fabs(a[q]);
            if (v > amax) {
                amax = v;
            }
        }
        const double defDrop = kEps * amax * 1000.0;
        p->dropL = opts->iluDropL > 0.0 ? opts->iluDropL : defDrop;
        p->dropU = opts->iluDropU > 0.0 ? opts->iluDropU : defDrop;
    }

    /* ── AMG 族（SA-AMG）：真实实现（**族专用路径**：分配与数值都在 CreateAmg 内）──
     *   ⚠ AMG 的**内存上限检查在族内做**（族路径自带三项口径）⇒ 超限返 XF_OOM，
     *   **不静默退回 ILU0 / Jacobi**（`00 篇 §8` 禁止的假成功）。*/
    if (opts->kind == XF_PRECOND_SA_AMG) {
        XF_PROPAGATE(CreateAmg(arena, opts, rowPtr, colIdx, a, n, symmetry, p));
        BindPrecond(pre, p);
        return XF_OK;
    }

    /* ── ILU 族：分配 + 分解（**临时 Arena 的生命周期收在 `CreateIlu` 内**）── */
    void* w = nullptr;
    int64_t useNnz = nnz;
    if (needIlu) {
        XF_PROPAGATE(CreateIlu(arena, p, n, nnz, rowPtr, colIdx, a, symMode, &useNnz));
    } else if (needIc) {
        p->lCap = nnz;   ///< L 段容量上界（严格下三角元数 ≤ nnz）
        XF_PROPAGATE(AllocZero(arena, (p->lCap + 1) * static_cast<int64_t>(sizeof(int32_t)),
                               &w));
        p->lCol = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, p->lCap * static_cast<int64_t>(sizeof(double)), &w));
        p->lVal = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->lOff = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->lEnd = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        p->diag = static_cast<double*>(w);
        p->diagNums = n;
        XF_PROPAGATE(AllocZero(arena, 2 * n * static_cast<int64_t>(sizeof(double)), &w));
        p->work = static_cast<double*>(w);
        /* 容量口径的行起始（按各行严格下三角元数累加）*/
        int64_t lOff = 0;
        for (int64_t i = 0; i < n; ++i) {
            p->lOff[i] = lOff;
            int64_t lo = 0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] < i) {
                    ++lo;
                }
            }
            lOff += lo;
        }
        p->lOff[n] = lOff;
    } else if (opts->kind == XF_PRECOND_JACOBI) {
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        p->diag = static_cast<double*>(w);
        p->diagNums = n;
    }

    /* ── 数值分解（IC / JACOBI；ILU 族已在 `CreateIlu` 内完成）── */
    XfStatus st = XF_OK;
    if (needIc) {
        st = FactorIc(p, rowPtr, colIdx, a);
    } else if (opts->kind == XF_PRECOND_JACOBI) {
        for (int64_t i = 0; i < n; ++i) {
            double d = 0.0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] == i) {
                    d = a[q];
                    break;
                }
            }
            if (d == 0.0) {
                st = XF_LINALG_PRECOND_APPLIC;   ///< 零对角元 ⇒ 明确失败码，不产生 inf/NaN
                break;
            }
            p->diag[i] = d;
        }
    }
    if (st != XF_OK) {
        return st;
    }

    /* ── 内存口径（与 EstimateMemory 同公式）── */
    const MemPlan plan = PlanFor(opts->kind, n, useNnz, p->fillCap, symMode);
    XfPrecondMemModel model;
    model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    FillModel(plan, n, 0, &model);
    p->bytesValues = model.valuesBytes;
    p->bytesIndex = model.indexBytes;
    p->bytesMeta = model.levelMetaBytes;

    /* ── 内存上限（超限报 XF_OOM，不静默降级）── */
    if (opts->memoryLimitBytes > 0) {
        const int64_t total = p->bytesValues + p->bytesIndex + p->bytesMeta;
        if (total > opts->memoryLimitBytes) {
            return XF_OOM;
        }
    }

    BindPrecond(pre, p);
    return XF_OK;
}

/* ── 施加 ────────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_Apply(const XfPrecond* pre, XfField residual, XfField out)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(residual) != XF_OK || XF_HANDLE_VALID(out) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (p->isUser != 0) {
        if (p->isUserV2 != 0) {
            /* USER 族（**v2 布局**）：场级通道由**裸通道零拷贝派生**
             * （`XfPrecondRaw_ApplyField` → `XfPrecondRaw_Apply` → `applyRaw`
             * 槽）⇒ 与 `XfPrec_ApplyRaw` 的裸通道**同源** ⇒ 同一矩阵同一向量
             * 上**逐位相同**（ITER-VTABLE2 的可证事实）。
             * ⚠ **不能**直调 `userVt.apply`：v2 的场级 `apply` 槽**强制为
             *   NULL**（否则「填了也不被调用」是静默陷阱）⇒ 直调会**空指针
             *   调用**。*/
            return XfPrecondRaw_ApplyField(&p->userVtV2, residual, out);
        }
        /* USER 族（v1 布局）：参数原样传递（ctx 与两个场句柄均不改写）*/
        return p->userVt.apply(p->userVt.ctx, residual, out);
    }

    void* rRaw = nullptr;
    int64_t rLen = 0;
    XfValueKind rKind = XF_VALUE_F64;
    void* oRaw = nullptr;
    int64_t oLen = 0;
    XfValueKind oKind = XF_VALUE_F64;
    /* ⚠ **D-08 裁定 31（Precond.h rev4）**：未绑定数据段的场**原样透传**
     *   `XF_STALE_HANDLE`（**不再归一为 BAD_PARAM**）——「场未绑定」是
     *   **句柄/绑定生命周期**问题，不是「参数值非法」：调用方该查的是建场与
     *   绑定次序，而不是「参数传错了」⇒ 两种情形的排查路径完全不同，混成一个码
     *   就把诊断信息丢了。同层 `Oper.h` / `Sparse.h` / `Iter.h` 均用
     *   `XF_STALE_HANDLE` 表达同一情形 ⇒ 同层同错必须同码（D-06 裁定 4）。 */
    XfStatus viewSt = XfField_ViewMut(residual, &rRaw, &rLen, &rKind);
    if (viewSt != XF_OK) {
        return viewSt;
    }
    viewSt = XfField_ViewMut(out, &oRaw, &oLen, &oKind);
    if (viewSt != XF_OK) {
        return viewSt;
    }
    if (rRaw == nullptr || oRaw == nullptr) {
        return XF_BAD_PARAM;
    }
    if (rKind != XF_VALUE_F64 || oKind != XF_VALUE_F64) {
        return XF_LINALG_SHAPE;   ///< 值型错配：与同层 Oper.h / Sparse.h **同码**
    }
    if (rLen != p->n || oLen != p->n) {
        return XF_LINALG_SHAPE;   ///< 长度错配：与同层 Oper.h / Sparse.h **同码**
    }
    const double* const r = static_cast<const double*>(rRaw);
    double* const o = static_cast<double*>(oRaw);

    if (p->kind == XF_PRECOND_NONE) {
        for (int64_t i = 0; i < p->n; ++i) {
            o[i] = r[i];
        }
    } else if (p->kind == XF_PRECOND_JACOBI) {
        for (int64_t i = 0; i < p->n; ++i) {
            const double v = r[i] / p->diag[i];
            if (!std::isfinite(v)) {
                return XF_OVERFLOW;
            }
            o[i] = v;
        }
    } else if (p->kind == XF_PRECOND_SA_AMG) {
        /* 结果先落在族内的暂存区，**成功后才写 out**（失败不写出参）*/
        const XfStatus st = AmgApply(p, r, p->amg->zbuf);
        if (st != XF_OK) {
            return st;
        }
        for (int64_t i = 0; i < p->n; ++i) {
            if (!std::isfinite(p->amg->zbuf[i])) {
                return XF_OVERFLOW;   ///< 出现非有限值
            }
            o[i] = p->amg->zbuf[i];
        }
        return XF_OK;
    } else {
        /* 结果先落在工作缓冲，**成功后才写 out**（失败不写出参）*/
        double* const z = p->work;
        double* const y = p->work + p->n;
        /* IC 与 ILU 的**对称一致模式**同用 LDLᵀ 施加（M⁻¹ = L⁻ᵀD⁻¹L⁻¹ ⇒
           算子对称）；经典 ILU（LU 形式）用 U⁻¹L⁻¹。*/
        const XfStatus st = ((p->kind == XF_PRECOND_IC) || (p->symMode != 0))
                                ? ApplyIc(p, r, z, y)
                                : ApplyIlu(p, r, z, y);
        if (st != XF_OK) {
            return st;
        }
        for (int64_t i = 0; i < p->n; ++i) {
            if (!std::isfinite(z[i])) {
                return XF_OVERFLOW;   ///< 出现非有限值
            }
            o[i] = z[i];
        }
        return XF_OK;
    }
    for (int64_t i = 0; i < p->n; ++i) {
        if (!std::isfinite(o[i])) {
            return XF_OVERFLOW;
        }
    }
    return XF_OK;
}

/* ── 数值重分解 ──────────────────────────────────────────────────────────── */
XfStatus XfPrecond_Refactor(const XfPrecond* pre, XfMat mat)
{
    PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr || XF_HANDLE_VALID(mat) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (p->isUser != 0) {
        if (p->userVt.refactor == nullptr) {
            return XF_NOT_IMPLEMENTED;   ///< 用户未提供该槽（MILD）
        }
        return p->userVt.refactor(p->userVt.ctx, mat);
    }
    if (p->kind == XF_PRECOND_NONE) {
        return XF_OK;   ///< 无因子 ⇒ 无需重分解
    }

    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    if (n != p->n || HashPattern(n, nnz, rowPtr, colIdx) != p->patternHash) {
        return XF_BAD_PARAM;   ///< 模式不同构 ⇒ 必须失败而不是重建
    }
    const void* raw = nullptr;
    XF_PROPAGATE(XfCsr_ValueView(mat, &raw, &nnz));
    if (raw == nullptr) {
        return XF_BAD_PARAM;
    }
    const double* const a = static_cast<const double*>(raw);

    /* 因子缓冲是非 const 指针指向的对象 ⇒ const 句柄下仍可更新内部状态
       （无需 const_cast：const 约束的是指针本身，不是它指向的对象）*/
    if (p->kind == XF_PRECOND_IC) {
        /* IC(0) 的位置集合 = 模式的下三角部分（与数值无关）⇒ 复用与否同解 */
        XF_PROPAGATE(FactorIc(p, rowPtr, colIdx, a));
    } else if (p->kind == XF_PRECOND_SA_AMG) {
        /* AMG：**模式冻结、只更数值**（聚合/延拓复用，粗层耦合重算）
         *   ⇒ 构造期临时 Arena（重算用的缓冲）在此创建并立即销毁。*/
        XfArena* scratchArena = nullptr;
        const int64_t hint = 64 * n;
        const XfStatus cst = XfArena_Create(static_cast<size_t>(hint > 0 ? hint : 1), &scratchArena);
        if (cst != XF_OK) {
            return cst;
        }
        const XfStatus rst = AmgRefactor(p, scratchArena, rowPtr, colIdx, a, n, symmetry);
        XfArena_Destroy(scratchArena);
        XF_PROPAGATE(rst);
    } else if (p->kind == XF_PRECOND_JACOBI) {
        for (int64_t i = 0; i < n; ++i) {
            double d = 0.0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] == i) {
                    d = a[q];
                    break;
                }
            }
            if (d == 0.0) {
                return XF_BAD_PARAM;
            }
            p->diag[i] = d;
        }
    } else {
        /* ILU 族：reuseSymbolic == 1 ⇒ 位置集合冻结在构造期，只更新数值；
           否则全量重算（位置与数值都重算）。*/
        if (p->symMode != 0) {
            /* 对称一致模式：分解对象是**完整对称算子** ⇒ 先展开再分解
               （展开缓冲走临时 Arena，用完即整体释放）。*/
            XfArena* scratchArena = nullptr;
            const size_t hint = static_cast<size_t>(16 * (n + 1) + 24 * nnz + 64);
            const XfStatus cst = XfArena_Create(hint, &scratchArena);
            if (cst != XF_OK) {
                return cst;
            }
            int64_t* symRowPtr = nullptr;
            int32_t* symCol = nullptr;
            double* symVal = nullptr;
            int64_t symNnz = 0;
            XfStatus rst = ExpandSymmetricIlu(scratchArena, rowPtr, colIdx, a, n,
                                               &symRowPtr, &symCol, &symVal, &symNnz);
            if (rst == XF_OK) {
                rst = FactorIluSym(p, symRowPtr, symCol, symVal, p->reuseSymbolic != 0);
            }
            XfArena_Destroy(scratchArena);
            XF_PROPAGATE(rst);
        } else {
            XF_PROPAGATE(FactorIlu(p, rowPtr, colIdx, a, p->reuseSymbolic != 0));
        }
    }
    return XF_OK;
}

/* ── 内存实测 ────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_AskMem(const XfPrecond* pre, XfPrecondMemModel* model)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr || model == nullptr) {
        return XF_BAD_PARAM;
    }
    if (model->structSize != static_cast<int32_t>(sizeof(XfPrecondMemModel))) {
        return XF_BAD_PARAM;
    }
    int64_t values = p->bytesValues;
    const int64_t index = p->bytesIndex;
    const int64_t meta = p->bytesMeta;
    if (p->isUser != 0 && p->userVt.memBytes != nullptr) {
        const int64_t reported = p->userVt.memBytes(p->userVt.ctx);
        if (reported >= 0) {
            values += reported;   ///< 用户自报的因子内存（未知则不计入）
        }
    }
    model->levelNums = 0;      ///< 非 AMG 族恒 0
    if (p->amg != nullptr) {
        model->levelNums = p->amg->levelNums;   ///< AMG：实际层数
    }
    model->estOnly = 0;         ///< 实测口径
    model->valuesBytes = values;
    model->indexBytes = index;
    model->levelMetaBytes = meta;
    model->totalBytes = values + index + meta;
    return XF_OK;
}

/* ── AMG 配置回显 ────────────────────────────────────────────────────────── */
XfStatus XfPrecond_AskAmgConfig(const XfPrecond* pre, XfAmgConfig* cfg)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr || cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfAmgConfig))) {
        return XF_BAD_PARAM;
    }
    if (p->amg == nullptr) {
        return XF_NOT_IMPLEMENTED;   ///< 非 AMG 族（MILD，不写 cfg）
    }
    /* 回显**实际生效值**（含被默认覆盖后的真值）——头注要求：只有回显实际值
     * 才能解释"我明明设了 0，为什么迭代数还是那样"。*/
    *cfg = p->amg->cfg;
    return XF_OK;
}

/* ── 内存预估 ────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_EstimateMemory(XfMat mat, const XfPrecondOpts* opts,
                                  XfPrecondMemModel* model)
{
    if (XF_HANDLE_VALID(mat) != XF_OK || opts == nullptr || model == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfPrecondOpts))) {
        return XF_BAD_PARAM;
    }
    if (opts->kind < XF_PRECOND_NONE || opts->kind > XF_PRECOND_USER) {
        return XF_BAD_PARAM;
    }
    if (model->structSize != static_cast<int32_t>(sizeof(XfPrecondMemModel))) {
        return XF_BAD_PARAM;
    }
    if (opts->kind == XF_PRECOND_ILUB || opts->kind == XF_PRECOND_HM_AMG) {
        return XF_NOT_IMPLEMENTED;   ///< 未实现的族 ⇒ 不编造预算
    }
    if (opts->kind == XF_PRECOND_USER) {
        return XF_NOT_IMPLEMENTED;   ///< 用户族的内存由用户实现自报，事前模型不可知
    }

    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    if (n <= 0) {
        return XF_BAD_PARAM;
    }
    if (opts->kind == XF_PRECOND_IC && symmetry != XF_MAT_SYMMETRIC) {
        return XF_LINALG_PRECOND_APPLIC;
    }
    /* ⚠ **原 γ 门在此被取代**（对称声明 + ILU 族 ⇒ 拒）：对称声明的矩阵上，
     *   ILU 族改走**对称一致**分解（完整对称算子 + M = L·D·Lᵀ）⇒ **可构造**
     *   ⇒ 本入口（构造前的选型依据）**必须与 `Create` 成对**：否则会出现
     *   「**预算算得出、构造却失败**」⇒ 失败被推迟到构造期 ⇒ 诊断被推迟。
     *   ⇒ 对称声明 + ILU 族：按**完整对称算子**的非零元数给预算。*/

    /* ── AMG 族（SA-AMG）：**事前标量模型**（O(层数)、**零分配**、**不读数值**）──
     *   ⚠ **与 AskMem 不逐位同值是契约允许的**（`Precond.h` rev3 的两族口径订正）：
     *     「AMG 族的层级规模取决于实际聚合结果（贪心 MIS），解析式给不出精确值
     *       ⇒ AMG 族是**量级估计**（标量模型、不分配内存、落在实测值的同一数量级
     *       内），**不保证逐位同值**。」⇒ 代价（已知并接受）：AMG 族的估计与
     *       实测是**同量级但不同值**（实测比值见测试打印）。
     *   ⚠ **本分支不再做"数值级前提"检查**（SA 的强对角占优、缺对角/零对角）：
     *     那些判据看的是**矩阵幅值**，而头注明写本入口「**只需模式**」⇒
     *     值级前提由 `XfPrecond_Create` 负责（它报 XF_LINALG_PRECOND_APPLIC）。
     *     登记为**行为变化**（见文件头变更记录 rev3）。 */
    if (opts->kind == XF_PRECOND_SA_AMG) {
        if (symmetry == XF_MAT_SKEW) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 反对称矩阵上 AMG 无意义
        }
        if (valueKind != XF_VALUE_F64) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 本层只实现双精度
        }
        /* 模式扫描：数对角元 + 验对称存储的形状（**只读模式，不取数值**）*/
        int64_t diagNums = 0;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] == static_cast<int32_t>(i)) {
                    ++diagNums;
                    break;
                }
            }
        }
        if (symmetry == XF_MAT_SYMMETRIC) {
            for (int64_t i = 0; i < n; ++i) {
                for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                    if (colIdx[q] > static_cast<int32_t>(i)) {
                        return XF_LINALG_PRECOND_APPLIC;  ///< 声明对称却存了上三角
                    }
                }
            }
        }
        const AmgCfg cfg = ResolveAmgCfg(opts);
        const AmgScalarPlan plan = PlanAmgScalar(n, nnz, diagNums,
                                                  symmetry == XF_MAT_SYMMETRIC, cfg);
        FillAmgScalarModel(plan, cfg.maxLevels, model);
        return XF_OK;
    }

    int32_t fillCap = 0;
    if (opts->kind == XF_PRECOND_ILUK) {
        fillCap = opts->iluFill > 0 ? opts->iluFill : 0;
    } else if (opts->kind == XF_PRECOND_ILUT) {
        fillCap = opts->iluFill > 0 ? opts->iluFill : kDefaultIlutFill;
    }

    /* ⚠ **对称一致模式（ILU 族 + 对称声明）**：分解对象是**完整对称算子**
     *   ⇒ 因子容量按完整算子计（非零元数 = 2·nnz_stored − diagNums）
     *   ⇒ 与 `Create` 的实际占用**同口径**（AskMem 与 EstimateMemory 逐位
     *   同值的前提）。本入口**不分配任何内存**（只数对角元）。*/
    bool symMode = false;
    int64_t nnzEff = nnz;
    if ((opts->kind == XF_PRECOND_ILU0 || opts->kind == XF_PRECOND_ILUK ||
         opts->kind == XF_PRECOND_ILUT) && symmetry == XF_MAT_SYMMETRIC) {
        symMode = true;
        int64_t diagNums = 0;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] == static_cast<int32_t>(i)) {
                    ++diagNums;
                    break;
                }
            }
        }
        nnzEff = 2 * nnz - diagNums;
    }

    const MemPlan plan = PlanFor(opts->kind, n, nnzEff, fillCap, symMode);
    FillModel(plan, n, 1, model);   ///< 标量模型口径（estOnly = 1）
    return XF_OK;
}

/* ── vtable 登记 ─────────────────────────────────────────────────────────── */
XfStatus XfPrecond_RegisterVtable(const XfPrecondVtable* vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (vt->structSize != static_cast<int32_t>(sizeof(XfPrecondVtable))) {
        return XF_BAD_PARAM;
    }
    /* 契约版本门（与 structSize 构成**双版本门**，头注「末尾只追加」）：
     * 版本号与本层实现的契约版本不符（未来版本或更旧的版本）⇒ 拒绝登记，
     * 杜绝"调用方以为内核懂新槽、内核其实不认"的静默错配。 */
    if (vt->version != kVtableVersion) {
        return XF_BAD_PARAM;
    }
    if (vt->kind != XF_PRECOND_USER) {
        return XF_BAD_PARAM;   ///< 用户表的 kind 须为 XF_PRECOND_USER
    }
    if (vt->build == nullptr || vt->apply == nullptr) {
        return XF_BAD_PARAM;   ///< build / apply 为必填槽
    }
    const XfPrecondReleaseFn rel = vt->release;   ///< 释放槽（可空）

    /* 登记/替换：临界区内换表，临界区外释放旧实现（用户的 release 回调不得
       在本层持锁时执行——它可能回调本层其它入口而死锁）。*/
    XfPrecondReleaseFn oldRelease = nullptr;
    void* oldCtx = nullptr;
    bool had = false;
    {
        UserSlot& slot = UserRegistry();
        std::lock_guard<std::mutex> lock(slot.mtx);
        had = slot.ready;
        oldRelease = slot.release;
        oldCtx = slot.releaseCtx;
        slot.vt = *vt;
        slot.release = rel;        ///< 新表的释放钩子（下次替换时交还旧上下文）
        slot.releaseCtx = vt->ctx;
        slot.ready = true;
    }
    if (had && oldRelease != nullptr) {
        oldRelease(oldCtx);        ///< 替换 ⇒ 旧实现的私有上下文交还（恰好一次）
    }
    return XF_OK;
}

/* ── vtable 查询 ─────────────────────────────────────────────────────────── */
XfStatus XfPrecond_AskVtable(XfPrecondKind kind, const XfPrecondVtable** vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (kind < XF_PRECOND_NONE || kind > XF_PRECOND_USER) {
        return XF_BAD_PARAM;
    }
    if (kind == XF_PRECOND_USER) {
        UserSlot& slot = UserRegistry();
        std::lock_guard<std::mutex> lock(slot.mtx);
        if (!slot.ready) {
            return XF_NOT_IMPLEMENTED;   ///< 该族未登记（MILD）
        }
        *vt = &slot.vt;
        return XF_OK;
    }
    *vt = BuiltinVtable(kind);
    return XF_OK;
}

/* ── 裸缓冲接缝（层内私有；供 Iter 族的 PCG 施加预条件器）─────────────────
 *
 *  ⚠ **为什么是层内私有而不是公共面**：`XfPrecondVtable`（v1）的槽集已冻结，
 *    追加槽即破坏性变更（枚举成员与结构体字段都进 ABI 快照）⇒ 0.1.0 的 PCG
 *    只能经**层内私有头**的按句柄裸缓冲函数取预条件器（D-07 裁定 1 /
 *    D-08 裁定 11）⇒ **公共面零变化、ABI 快照零变化**。
 *    ⚠ **v2 不走这条路**：v2 的裸通道是**用户自己实现的 `applyRaw` 槽**
 *      （新头 `Linalg/PrecondRaw.h`，新布局 ⇒ 新头承载，ADR-0016）⇒ 用户族
 *      的裸通道由**用户实现**提供，本接缝只负责**取用**它。
 *
 *  ⚠ **与场级通道同源**：两条通道最终都落到**同一份实现**——
 *    内建族落在族内实现（ApplyIlu / ApplyIc / AmgApply / 对角与恒等），
 *    USER 族（v2 布局）落在**同一个 `applyRaw` 槽**（场级通道由裸通道零拷贝
 *    派生）⇒ 同一矩阵同一残差下，裸通道与 `XfPrecond_Apply` 的结果
 *    **逐位相同**（这是"同源"的可证事实，不是巧合）。
 *  ⚠ **失败不写出参**：结果先落在调用方的暂存缓冲 `work`，**成功才拷进 z**
 *    ⇒ z 在失败时保持调用方原值。
 * ------------------------------------------------------------------------- */

/// 裸缓冲施加：z ← M⁻¹·r（**内建族** + **USER 族的 v2 布局**）。
///
/// ⚠ **v1 布局的 USER 族仍被拒**（`XF_NOT_IMPLEMENTED`，MILD）：v1 表**没有**
///   裸通道槽 ⇒ **绝不静默退回无预条件运行**（0.1.0 不静默降级，D-08 裁定 10）。
/// @param[in]  pre  预条件器句柄。
/// @param[in]  r   输入残差（长度 n；只读）。
/// @param[out] z   输出（长度 n；仅成功时写）。
/// @param[in]  work 调用方暂存（长度 n；失败时内容不确定）。
/// @param[in]  n   向量长度（须 == 预条件器阶数）。
XfStatus XfPrec_ApplyRaw(const XfPrecond* pre, const double* r, double* z,
                          double* work, int64_t n)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr || r == nullptr || z == nullptr || work == nullptr) {
        return XF_BAD_PARAM;
    }
    /* ⚠ **v1 USER 族的拒绝**优先于**阶数检查**（裁定 147 修）：v1 表**没有**裸通道
     *   槽 ⇒ 「该族根本不可用」比「阶数不符」**更根本** ⇒ ⇒ 先答它 ⇒ ⇒ 否则
     *   调用方会收到**误导**的 `XF_LINALG_PRECOND_APPLIC`（阶数不符）。
     *   ⚠ **v2 USER 族仍留在阶数检查之后**（它的阶数检查**有意义**：裸通道按
     *   `n == 预条件器阶数` 判适用性）。
     *   ⚠ **绝不静默退回无预条件运行**（0.1.0 不静默降级，D-08 裁定 10）。*/
    if (p->isUser != 0 && p->isUserV2 == 0) {
        return XF_NOT_IMPLEMENTED;
    }
    if (n <= 0 || n != p->n) {
        return XF_LINALG_PRECOND_APPLIC;   ///< 阶数不符 ⇒ 该预条件器不适用本问题
    }
    if (p->isUser != 0) {
        /* 到这里只可能是 **v2 USER 族**（v1 已在上面被拒）*/
        /* USER 族（**v2 布局**）：裸通道 ⇒ 与场级通道**同源** ⇒ 逐位相同。
         * ⚠ **结果先落在调用方的暂存 `work`**（成功才拷进 z）⇒ 保持本接缝的
         *   「失败不写出参」纪律；有限性检查与拷贝**与内建族共用同一段**
         *   （`CopyWorkToOut`）⇒ 两条路径的出口口径逐字一致。*/
        const XfStatus st = XfPrecondRaw_Apply(&p->userVtV2, r, work, n);
        if (st != XF_OK) {
            return st;
        }
        return CopyWorkToOut(work, z, n);
    }

    XfStatus st = XF_OK;
    switch (p->kind) {
    case XF_PRECOND_NONE:
        for (int64_t i = 0; i < n; ++i) {
            work[i] = r[i];
        }
        break;
    case XF_PRECOND_JACOBI:
        for (int64_t i = 0; i < n; ++i) {
            const double v = r[i] / p->diag[i];
            if (!std::isfinite(v)) {
                return XF_OVERFLOW;   ///< 非有限值：明确失败，不把 inf 混进迭代器
            }
            work[i] = v;
        }
        break;
    case XF_PRECOND_IC:
        /* ApplyIc 的 dest = 调用方暂存，scratch = 族内工作区第二段（2n 布局）*/
        st = ApplyIc(p, r, work, p->work + p->n);
        break;
    case XF_PRECOND_SA_AMG:
        st = AmgApply(p, r, work);
        break;
    case XF_PRECOND_ILU0:
    case XF_PRECOND_ILUK:
    case XF_PRECOND_ILUT:
        /* ⚠ **两种模式按「构造时的矩阵对称性声明」分流**（模式是**预条件器的
         *   属性**，不是本次调用的属性 ⇒ 本接缝**忠实施加**它，不做策略判断）：
         *   · **对称一致模式**（对称声明的矩阵上构造 ⇒ M = L·D·Lᵀ ⇒ M⁻¹ 对称
         *     正定）⇒ 走 LDLᵀ 施加（与 IC 同款）⇒ **可用于 CG 族（PCG）**。
         *   · **经典模式**（一般声明的矩阵 ⇒ M = L·U ⇒ M⁻¹ = U⁻¹L⁻¹ **非对称**）
         *     ⇒ 走 LU 回代施加（与场级公共入口 `XfPrecond_Apply` **同序同码**）
         *     ⇒ **适用于 GMRES / BiCGSTAB 等非对称族**。
         * ⚠ **CG 专属的适用性判定不在本接缝**（本接缝是**通用施加通道**：PCG 与
         *   GMRES / BiCGSTAB **共用**它 ⇒ 在此处写「只准 CG 用」或「只准非 CG
         *   用」都会误伤另一族）⇒ 该判定落在**消费侧**：PCG 入口经
         *   `XfPrec_CgCompatible` 拒绝经典模式的 ILU（同一码
         *   `XF_LINALG_PRECOND_APPLIC`、同样明确失败、0 次迭代、x 逐位不变 ⇒
         *   **绝不静默降级**成无预条件）。
         *   ⚠ 为什么经典模式必须由消费侧拦：它的 M⁻¹ 非对称 ⇒ CG 的**共轭性
         *   前提不成立** ⇒ 若放行，表现是「迭代到上限仍不收敛」⇒ 调用方会误判
         *   成容差/规模问题 ⇒ 故由 CG 入口**快失败**拦截。
         *   ⚠ 失败码集合**未变**（`XF_LINALG_PRECOND_APPLIC` 仍在接缝的失败
         *   矩阵内：用于「阶数不符」）⇒ 本接缝的失败矩阵**零改动**。*/
        if (p->symMode != 0) {
            /* ApplyIc 的 dest = 调用方暂存，scratch = 族内工作区第二段（2n 布局）*/
            st = ApplyIc(p, r, work, p->work + p->n);
        } else {
            /* 经典模式：ApplyIlu 的 dest = 调用方暂存，work = 族内工作区第二段
             * （与上面 ApplyIc 的缓冲约定逐字同款 ⇒ 两模式共用同一条出口）*/
            st = ApplyIlu(p, r, work, p->work + p->n);
        }
        break;
    default:
        /* 未落地的族（ILUB / HM_AMG）与越界值：明确拒绝，绝不退回别的族*/
        return XF_NOT_IMPLEMENTED;
    }
    if (st != XF_OK) {
        return st;
    }
    return CopyWorkToOut(work, z, n);
}

/// 查预条件器的生效族与阶数（迭代入口的适用性判定与报告回显用）。
XfStatus XfPrec_Describe(const XfPrecond* pre, int32_t* kind, int64_t* n)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr) {
        return XF_BAD_PARAM;
    }
    if (kind != nullptr) {
        *kind = static_cast<int32_t>(p->kind);
    }
    if (n != nullptr) {
        *n = p->n;
    }
    return XF_OK;
}

/// 查预条件器**能否作共轭梯度族（PCG）的预条件器**（层内接缝）。
///
/// @param[in]  pre        预条件器句柄。
/// @param[out] compatible 1 = 可作 CG 族预条件器；0 = 不可（**不得**进 CG 内层）
///                        （可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
///
/// @note **为什么需要这个接缝**：ILU 族有**两种模式**（对称一致 / 经典）⇒ M⁻¹ 的
///   对称性由**构造时的矩阵声明**决定 ⇒ 消费侧必须能问到「这个预条件器的 M⁻¹
///   是不是对称正定的」才能判 CG 适用性 ⇒ 而该属性**只有 Precond 层知道** ⇒
///   由本接缝回传，**策略留在消费侧**（分层纪律：数据归持有者，策略归消费者）。
/// @note **判据只有一条**：ILU 族（ILU0 / ILUK / ILUT）且**经典模式** ⇒ 0
///   （M = L·U ⇒ M⁻¹ = U⁻¹L⁻¹ **非对称** ⇒ 共轭性前提不成立）；其余一律 1
///   （对称一致模式 ⇒ M = L·D·Lᵀ ⇒ 对称正定；JACOBI / IC / AMG 族与对称性无关
///   或本就对称；USER 族由其自身能力表负责）。
/// @note **与接缝 `XfPrec_ApplyRaw` 的分工**：本接缝**只回答**「准不准进 CG」，
///   **不做**施加；施加仍走 `XfPrec_ApplyRaw`（它对两种模式都忠实施加）。
/// @note **公共面零变化**：本符号是**层内私有头**声明 ⇒ 不进 ABI 快照。
XfStatus XfPrec_CgCompatible(const XfPrecond* pre, int32_t* compatible)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr) {
        return XF_BAD_PARAM;
    }
    const bool isIlu = (p->kind == XF_PRECOND_ILU0) || (p->kind == XF_PRECOND_ILUK) ||
                       (p->kind == XF_PRECOND_ILUT);
    /* 经典模式（symMode == 0）⇒ M⁻¹ 非对称 ⇒ 不得进 CG 内层。*/
    const int32_t ok = (isIlu && p->symMode == 0) ? 0 : 1;
    if (compatible != nullptr) {
        *compatible = ok;
    }
    return XF_OK;
}

}  // extern "C"
