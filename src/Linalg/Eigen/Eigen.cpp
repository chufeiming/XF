/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Eigen.cpp
 *  模块:   linalg（L2） / eigen（对称 / 块特征值求解）
 *  职责:   实现 Eigen.h 的 7 个入口：对称特征路径（Lanczos + 三对角化 + 隐式位移 QL）
 *          与**块**特征路径（块 Krylov + 同一套 Rayleigh–Ritz）、**非对称四族分派**的
 *          求解器创建、谱区间选取、特征对/向量视图与报告，移位族的 A−σI 构造与挂接
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **落地范围**：`XF_EIGEN_LANCZOS_SYM`（对称）/ `XF_EIGEN_BLOCK_LANCZOS`（块，
 *      rev7）/ 移位求逆族两入口（rev6）/ **非对称四族**（`LOBPCG` / `ARNOLDI` /
 *      `KRYLOV_SCHUR` / `INVERSE_ITER`，W35 ⇒ 经层内接缝 `EigenAsym.cpp` 求解，本文件只做
 *      **分派**）。**禁止静默退回 Lanczos**：各族谱语义不同，拿到对称结果却以为拿到块/
 *      非对称结果，比直接报错难查。⇒ 非对称四族与对称两族共用同一套公共面（`Eigen.h`）
 *      与同一组只读视图（`Ask*`）⇒ 谱语义不可能漂移。
 *
 *      **块路径复用单向量路径的机制，不另写一份**（rev7）：① 正交化用同一套
 *      `OrthoPass`（MGS）与 `OrthonormalizeBasis`；② Rayleigh–Ritz 用同一个
 *      `RayleighRitz`（显式投影 → Householder 三对角化 → 隐式位移 QL）；③ 选谱/回代/
 *      残差/报告用同一个 `FinalizeRitz`。**块情形的差别只在「多列基」**：块 Krylov
 *      空间按块宽 b 同时推进 b 列；投影 H 在精确算术下是**块三对角**（块 Lanczos 递推
 *      的 T）⇒ 显式投影把它抹平成三对角 ⇒ **同一套 QL 即可解**（另写块 QL 即「第二份
 *      谱求解器」，两者的谱语义会各自漂移）。
 *
 *      **块路径的核心价值是「重数」**：块 Krylov 空间在每个特征子空间里取到
 *      min(b, 重数) 维 ⇒ b ≥ 重数时重数**一次取全**（单向量路径**结构上**做不到：
 *      它的 Krylov 空间只有一维切片）；b < 重数时靠**去正交重启**补齐。
 *
 *      **三对角化改走「显式投影」**（rev2，沿用）：Lanczos 递推在精确算术下把 A 压成
 *      三对角 T，但 Krylov 空间饱和处基的正交性会退化 ⇒ Q(QᵀAQ) 不是 A 在 span(Q)
 *      上的**正交投影** ⇒ Ritz 残差被顶住（实测 7.7e-10）⇒ 改走显式投影。
 *
 *      **矩阵视图由 Sparse 层提供，本层不持矩阵存储**：每步只需 y = A·x ⇒ 只索取 **模式视图**
 *      （`XfCsr_PatternView`，层内私有头）与数值段（`XfMat_Data`）；**初值必须确定**：splitmix64 固定种子（禁 RNG）。
 *
 *      **出参是「指针槽」**（`XfEigen` 是不完整类型 ⇒ 第三参收 8 字节槽）。
 *      **Krylov 维数与 `howMany` 解耦**（裁定 116）：`m ≤ min(n, maxIter)`，按需增长。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/eigen、linalg/sparse、core/mem、core/status、math/value
 *  导出:   XfEigen_Create、XfEigen_BuildShifted、XfEigen_AttachFactor、
 *          XfEigen_Solve、XfEigen_AskModes、XfEigen_AskVectors、XfEigen_AskReport
 *  不变量: 同一 (矩阵, 质量矩阵, opts) 的收敛特征对逐位相同；每个返回特征对的
 *          相对残差 ≤ opts.tol；失败保持出参原值；无文件作用域可变状态
 *  线程:   ctx-confined（句柄内部持 Krylov 基与工作向量；Ask* 为只读视图）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  落地对称特征路径（Lanczos + 隐式位移 QL）；其余 kind
 *                         恒返回 XF_NOT_IMPLEMENTED
 *      2026-10-20  rev2  修「Krylov 饱和 ⇒ 基失正交 ⇒ Ritz 残差顶到 7.7e-10」：
 *                         改为「基正交化 + 显式投影 H=Q̃ᵀAQ̃ + Householder 三对角化
 *                         + 隐式位移 QL」；实测残差 7.7e-10 → 2.5e-14
 *      2026-10-20  rev3  收尾：① 层内接缝声明改走私有头 `LinalgInternal.h`（删本地
 *                         拷贝，与 D-04 裁定 3 的唯一事实源一致）；② 把 rev2 的
 *                         Rayleigh–Ritz 真正接进主流程——rev2 遗留了未定义的旧三对角
 *                         入口（`RunTridiagQl`/`CheapResidual`）与未声明的 `eBlk`
 *                         成员，**该状态编译不通过**；③ 补齐 `proj`/`tau` 缓冲分配。
 *      2026-10-20  rev6  **落地移位求逆族的两个入口**（`XfEigen_BuildShifted` /
 *                        `XfEigen_AttachFactor`；此前恒返 `XF_NOT_IMPLEMENTED`）：
 *                        ① **只构造、不分解**——产出**普通** `XfMat`（随调用方 Arena
 *                        释放），分解由调用方经 `XfMat_Factorize` 做 ⇒ 共用 `Sparse.h`
 *                        的符号/数值分离缓存与降级路径（ADR-04-5）⇒ 本层不持任何
 *                        私有分解器（`Eigen.h` 文件头纪律）；
 *                        ② **对称性继承**：实移位（σ 虚部为 0）且源声明为对称 ⇒ 输出
 *                        **继承对称声明**（仍存下三角，LDLᵀ 路径可用）；**复移位 ⇒
 *                        强制按一般矩阵建** ⇒ 对称源转一般时**必须把下三角展开成全
 *                        存储**（一般矩阵不做对称补全，沿用下三角存储会让算子退化成
 *                        三角阵——结果看着合理、物理上全错）；
 *                        ③ **奇异是合法结果**：σ 落在谱附近时本入口**不提前判奇异**
 *                        （越权），由下游 `XfMat_Factorize` 报 `XF_LINALG_SINGULAR`；
 *                        ④ **复移位交出的是实矩阵** A − σRe·I（`XfMat` 存不了复数，
 *                        虚部是纯对角虚项 ⇒ 由调用方的 2×2 块方程承担）；
 *                        ⑤ **挂接是引用**（分解有效期由调用方保证）；阶数不匹配 ⇒
 *                        `XF_BAD_PARAM`（先挂接后求解的顺序由 `Solve` 入口补检查）。
 *                        ⚠ 确定性：遍历按下标升序、无 RNG、无哈希序 ⇒ 两次构造逐位相同。
 *      2026-10-20  rev7  **落地块特征路径**（`XF_EIGEN_BLOCK_LANCZOS`；此前恒返
 *                        `XF_NOT_IMPLEMENTED`）：
 *                        ① **复用而非另写**：正交化用 `OrthoPass` / `OrthonormalizeBasis`、
 *                        Rayleigh–Ritz 用 `RayleighRitz`、选谱/回代/残差/报告用新抽出的
 *                        `FinalizeRitz`（**单向量路径改为调用它** ⇒ 两条路径的谱语义
 *                        不可能漂移）；**块三对角不需要另写 QL**——块 Lanczos 递推的
 *                        块三对角 T 与显式投影 H 同谱，而显式投影经 Householder 抹平成
 *                        三对角 ⇒ 同一套隐式位移 QL 直接可解；
 *                        ② **块 Krylov 基**（`BuildBlockBasis`）：按块宽 b 同时推进 b 列，
 *                        块宽 = `opts.blockSize`（0 ⇒ 自动 b = max(8, ceil(k/8))）；
 *                        ③ **重数**：块 Krylov 空间在每个特征子空间里取到 min(b, 重数)
 *                        维 ⇒ b ≥ 重数时重数一次取全；b < 重数时靠**去正交重启**（换种子
 *                        起块）补齐 ⇒ 与单向量路径同一套重启语义；
 *                        ④ **确定性**：起向量由 splitmix64 的固定整数种子按 (起块号,
 *                        列号) 展开派生 ⇒ **禁 RNG**、两次运行逐位相同；
 *                        ⑤ **契约同步**：`blockSize < 0` ⇒ `XF_BAD_PARAM`（仅块 kind；
 *                        单向量路径的行为**逐位不变**）；其余 3 个 kind 仍恒返
 *                        `XF_NOT_IMPLEMENTED`。
 *                        ⚠ **冻结头 `Eigen.h` rev5 的失败矩阵仍列着本 kind** ⇒ 契约
 *                        侧待负责人改 rev7（**不在本项的改动范围**）。
 *      2026-10-20  rev8  **`howMany` 与 Krylov 维数解耦 + 收敛驱动停止**（D-10 裁定 116；
 *                        **行为变更，非 ABI 变更**：公共头零改动 ⇒ `abi.py` 快照零漂移）：
 *                        ① **预算与请求解耦**：Krylov 子空间的**预算上限**只由 `maxIter`
 *                           与 `n` 决定（`maxIter > 0` ⇒ `min(maxIter, n)`；`maxIter == 0`
 *                           ⇒ `min(3000, n)`），**不再**由 `howMany` 的 `2·howMany` /
 *                           `howMany+8` 决定 ⇒ `howMany` **只决定何时可以停**；
 *                        ② **按需增长 + 收敛驱动停止**：子空间**按需增长**（阶段规模 2 倍
 *                           递增，上限 = 预算上限），**凑够 `howMany` 个已收敛特征对**即停
 *                           ⇒ 宿主要 6 阶就填 6（旧口径下必须填 300：实测 k=24、
 *                           howMany=6 ⇒ m=14 ⇒ 前 6 阶相对误差 **1.707000e+01** 且返
 *                           `XF_LINALG_NO_CONVERGE`；新口径 ⇒ **5.830848e-14** / `XF_OK`）；
 *                        ③ **停止判据是两道**（`TrialSatisfied` + `PicksStable`）：① 选中的
 *                           特征对**全部**达 `tol`；② 谱序**已稳定**（子空间变大时前几阶
 *                           取值不再移动）——⚠ **第二道不可省**：重数副本缺失 ⇒ 位置错位，
 *                           而错位时**逐对残差仍可全绿**（实测 k=24：m=128 时前 6 阶相对
 *                           误差 6.845554e-01 而 6 个残差**全部** ≤ tol）⇒ 只看残差会
 *                           交付错 17 倍的特征值；
 *                        ④ **工作区逐阶段分配**（`AllocStageWorkspace`）：预算上限可能
 *                           = n ⇒ 按上限一次性分配 `n×mHard` 在大问题上直接 `XF_OOM`
 *                           ⇒ 增长阶段装不下时**退回上一次成功阶段**（工作区**全部**
 *                           分配成功才挂到 state ⇒ 不会把半成品当结果交出去）；
 *                        ⑤ **块路径同批改**（`SolveBlockLanczos` 逐条同口径）⇒ 同一族
 *                           不会出现两套语义；⑥ `report.converged` 的**字段语义不变**。
 *                        ⚠ **Ritz 值逐位会变**（提前停 ⇒ 子空间更小）⇒ 依赖旧口径的
 *                        调用点须复核（见冻结头 `Eigen.h` rev13 的登记）。
 *      2026-10-23  rev9  **非对称四族接进公共入口**（W35 批次；此前恒返
 *                        `XF_NOT_IMPLEMENTED`）：
 *                        ① **只做分派、不写实现**：四个 kind（`XF_EIGEN_LOBPCG` /
 *                           `XF_EIGEN_ARNOLDI` / `XF_EIGEN_KRYLOV_SCHUR` /
 *                           `XF_EIGEN_INVERSE_ITER`）的求解交给层内接缝
 *                           `EigenAsym.cpp` 的 `XfEigenAsym_Solve` ⇒ **公共面
 *                           （`Eigen.h`）零改动 ⇒ ABI 零漂移**；
 *                        ② **闸门放行**：`XfEigen_Create` 的实现状态门从「只许
 *                           对称两族」改为「许已落地的六族」（未落地的族仍
 *                           `XF_NOT_IMPLEMENTED` ⇒ **不**静默代跑）；
 *                        ③ **结果缓冲零新增**：接缝的契约是「结果缓冲由调用方给」
 *                           ⇒ 本层把 `XfEigenState` 里**本来就有的** `modes` /
 *                           `vecs` / `imag` / `count` / `n` / `report` 交出去即可
 *                           ⇒ **内部结构无需扩字段**、`Ask*` 一行未改 ⇒ 两族共用
 *                           同一组只读视图 ⇒ 谱语义不可能漂移；
 *                        ④ **移位矩阵可取到**：`XfEigen_AttachFactor` 挂接的矩阵
 *                           存在 `self->shiftedMat` ⇒ 移位反迭代直接转交
 *                           （**只有**该 kind 传它，其余 kind 传 `XF_HANDLE_NULL`）；
 *                        ⑤ **失败语义与对称侧同口径**：一个都没收敛时**不置**
 *                           `solved` ⇒ `Ask*` 返 `XF_BAD_PARAM`；不收敛但已算出
 *                           一部分时**置** `solved` ⇒ 已算出的那部分可读；
 *                        ⑥ **广义问题（B 非空）仍拒答**（`XF_NOT_IMPLEMENTED`）——
 *                           与对称侧同一口径，**不**退化成标准问题。
 *                        ⚠ **对称侧零回归**：`XfEigen_Solve` 的非对称分流在对称两族
 *                        **之前**返回 ⇒ 对称两族的代码路径与数值**逐位不变**。
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"
#include "XF/Math/Value.h"

#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）
#include "EigenAsym.h"        // W35：非对称四族的层内接缝声明（私有头，不进公共面）

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

// ⚠ **本层不实现矩阵存储**（Eigen.h 文件头「移位求逆不得有私有分解器」的同源
//   纪律）：Lanczos 每步只要 y = A·x，故只索取**模式视图**——`XfCsr_PatternView`
//   与 `XfVec_*`/`XfOper_*` 等 23 个层内接缝的声明**全部**来自私有头
//   `src/Linalg/LinalgInternal.h`（D-04 裁定 3：唯一事实源）。本文件**不再**保留
//   任何本地拷贝——同一签名 N 份拷贝时，返回类型/参数类型漂移不会报错（ODR 违规
//   通常静默 UB），只有收敛到一处才会变成**编译期**错误。

namespace {

// ── 常量 ────────────────────────────────────────────────────────────────────
constexpr double   kDefaultTol     = 1.0e-10;  ///< 默认相对残差容差
constexpr int32_t  kDefaultMaxIter = 3000;     ///< 默认 Krylov 迭代上限
constexpr int32_t  kAutoReorthMaxM = 200;      ///< m ≤ 此值 ⇒ 完全重正交
constexpr int32_t  kPartWindow     = 32;       ///< 选择性重正交的窗口长度
constexpr double   kOrthoKeepRatio = 0.7;      ///< 正交性损失判据（DGKS）
constexpr double   kBreakdownRel   = 1.0e-8;  ///< 饱和判据：β ≤ 此值·‖Aq‖
constexpr double   kRestartFloor   = 1.0e-8;   ///< 重启初值的正交余量下限
constexpr int32_t  kQlMaxIter      = 60;       ///< QL 单块迭代上限

constexpr double   kTinyDenom      = 1.0e-300; ///< 相对残差分母地板
constexpr uint64_t kStartSeed      = 0x9E3779B97F4A7C15ull;  ///< 初值种子

// ── 按需增长的常量（裁定 116）───────────────────────────────────────────────
/// 增长的**初始** Krylov 维数（**与 `howMany` 无关** ⇒ 预算不随请求数变）
///
/// ⚠ **为什么是常数而不是 `howMany` 的函数**：旧口径 `max(2·k, k+8)` 让「要几
///   阶」直接决定「子空间多大」⇒ 宿主要 6 阶被迫请求 300 阶（实测 k=24：
///   howMany=6 ⇒ m=14 ⇒ 前 6 阶相对误差 1.707000e+01）。新口径的预算只由
///   `maxIter` 与 `n` 定，`howMany` 只决定何时可以停 ⇒ 初始维数取**与请求无关**
///   的绝对值（阶段按 2 倍增长 ⇒ 总代价约为末段的 2 倍）。
constexpr int32_t  kInitialStage   = 64;      ///< 按需增长的初始 Krylov 维数

// ── 块路径常量（rev7）────────────────────────────────────────────────────────
constexpr int32_t  kAutoBlockMin   = 8;       ///< 自动块宽下限：b = max(8, ceil(k/8))
constexpr int32_t  kAutoBlockDiv   = 8;       ///< 自动块宽的除数（ceil(howMany / 8)）
constexpr uint64_t kBlockSeedStep  = 0xD1B54A32D192ED03ull;  ///< 起块序号的种子步进
constexpr uint64_t kBlockColStep   = 0xA24BAED4963EE407ull;  ///< 起块列号的种子步进

/// 重正交档位（内部枚举，避免与公共头的 0/1/2 语义混读）
enum ReorthMode {
    kReorthNone = 0,  ///< 不重正交
    kReorthFull = 1,  ///< 对全部前驱向量重正交
    kReorthPart = 2   ///< 只对最近 W 个前驱向量重正交
};

// ── 求解器私有布局（**不透明**：只经 XfEigen_* 访问）────────────────────────
// ⚠ 名字不叫 `XfEigen`：公共头已声明 `struct XfEigen`（不完整类型），
//   同名定义会与之冲突。
struct XfEigenState {
    XfArena*     arena{nullptr};  ///< 所属 Arena（求解器随它整体释放）
    XfEigenOpts  opts{};          ///< 选项副本（建求解器时读一次）
    XfEigenKind  kind{XF_EIGEN_NONE};
    int64_t      n{0};            ///< 矩阵阶数（求解后有效）
    int32_t      m{0};            ///< Krylov 维数（Lanczos 步数）
    int32_t      count{0};        ///< 已产出的特征对数
    bool         solved{false};   ///< 是否已求解（Ask* 的前置条件）
    double*      basis{nullptr};  ///< n×m Krylov 基（列主序，列距 = n）
    double*      alpha{nullptr};  ///< m：Lanczos 递推的对角元
    double*      beta{nullptr};   ///< m：Lanczos 递推的次对角元
    double*      proj{nullptr};   ///< m×m：稠密投影 H = Q̃ᵀAQ̃（列主序）+ 反射向量
    double*      tau{nullptr};    ///< m：Householder 反射系数
    double*      d{nullptr};      ///< m：QL 工作（对角）
    double*      e{nullptr};      ///< m：QL 工作（次对角）
    double*      z{nullptr};      ///< m×m：QL 累积变换（列主序）
    double*      work{nullptr};   ///< n：SpMV 工作向量
    double*      blk{nullptr};    ///< n×b：块 Krylov 的候选列缓冲（b = 块宽）
    int32_t*     pick{nullptr};   ///< m：选谱下标（**逐阶段重新分配** ⇒ 随阶段变）
    double*      imag{nullptr};   ///< n×count：实问题的虚部（全 0）
    XfEigenMode* modes{nullptr};  ///< count 个特征对
    double*      vecs{nullptr};   ///< n×count 特征向量（列主序，**列距 = n = rows**）
    XfMat        shiftedMat{XF_HANDLE_NULL};  ///< 挂接的移位矩阵（**引用**：不复制、不持有）
    int64_t      shiftedOrder{0};             ///< 挂接矩阵的阶数（0 = 未挂接）
    XfEigenReport report{};
};

// ── 基础数值原语（求和顺序固定 ⇒ 逐位可复现）───────────────────────────────

/// 2-范数
double Norm2(const double* v, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

/// 确定性初值（splitmix64，**种子随块号变化**；禁 RNG）
///
/// ⚠ **种子必须随块号变**：重启块的初值若与首块的初值相同，它就落在已有基
///   张成的空间里（q₀ 就是它），正交余量为零 ⇒ 重启无法进行。故每块用
///   不同但**写死**的种子（确定性不受影响）。
void FillStartVector(double* v, int64_t n, uint64_t seed)
{
    for (int64_t i = 0; i < n; ++i) {
        uint64_t x = static_cast<uint64_t>(i) + seed;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        x = x ^ (x >> 31);
        const double u = static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
        v[i] = 2.0 * u - 1.0;
    }
    const double s = Norm2(v, n);
    if (s > 0.0) {
        const double inv = 1.0 / s;
        for (int64_t i = 0; i < n; ++i) {
            v[i] *= inv;
        }
    }
}

/// y = A·x（**对称存储按对称补全隐式展开**）
///
/// ⚠ 求和顺序固定：第 i 行的贡献先落在 y[i]（自身行的下三角项），来自更大
///   行号的对称镜像随后叠加 ⇒ 同一矩阵的乘积逐位可复现。
void SpMvSym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
             int64_t n, const double* x, double* y)
{
    for (int64_t r = 0; r < n; ++r) {
        const int64_t beg = rowPtr[r];
        const int64_t end = rowPtr[r + 1];
        double acc = 0.0;
        for (int64_t t = beg; t < end; ++t) {
            const int64_t c = static_cast<int64_t>(colIdx[t]);
            const double v = val[t];
            acc += v * x[c];
            if (c < r) {
                y[c] += v * x[r];  // 对称补全：镜像项落到第 c 行
            }
        }
        y[r] += acc;
    }
}

/// 一遍经典 Gram–Schmidt：w ← w − Σ (q_i·w) q_i，i ∈ [first, last]
///
/// @param[in] stride 基的**列距**（= 向量长度 n；Krylov 基按列主序存放）
/// @param[in] len    向量长度
/// @return 正交化后的 2-范数（用于正交性损失判据）
double OrthoPass(double* w, const double* basis, int32_t stride, int64_t len,
                 int32_t first, int32_t last)
{
    for (int32_t i = first; i <= last; ++i) {
        const double* q = basis + static_cast<int64_t>(stride) * i;
        double dot = 0.0;
        for (int64_t k = 0; k < len; ++k) {
            dot += q[k] * w[k];
        }
        for (int64_t k = 0; k < len; ++k) {
            w[k] -= dot * q[k];
        }
    }
    return Norm2(w, len);
}

/// 隐式位移 QL（对称三对角）：d = 对角，e = 次对角（e[i] 连接 d[i] 与 d[i+1]），
/// z = 累积正交矩阵（**列主序，行距 = stride**）。
///
/// @param[in] m      矩阵阶数
/// @param[in] stride z 的行距（= 缓冲的行数；与 m 分离，使 z 可按上限预分配）
/// @return XF_OK；单块迭代超上限返回 XF_LINALG_NO_CONVERGE。
/// @note 结束后 d 为特征值，**z 的第 k 列**为对应的特征向量（T 的）。
///
/// ⚠ **为什么用隐式位移而不是显式 QR**：显式 QR 每次迭代都要正交化整个向量
///   （O(m²)），且在重根附近会退化；隐式位移把旋转限制在相邻两列（O(m)），
///   是对称三对角谱求解的标准做法。
XfStatus TridiagQL(int32_t m, int32_t stride, double* d, double* e, double* z)
{
    for (int32_t l = 0; l < m; ++l) {
        int32_t iter = 0;
        while (true) {
            // ── 找可分裂点：|e[i]| 相对 d 已可忽略 ⇒ 该 2×2 块收敛 ──
            int32_t mm = l;
            while (mm + 1 < m) {
                const double scale = std::fabs(d[mm]) + std::fabs(d[mm + 1]);
                if (std::fabs(e[mm]) + scale == scale) {
                    break;
                }
                ++mm;
            }
            if (mm == l) {
                break;  // 已分裂
            }
            if (iter >= kQlMaxIter) {
                return XF_LINALG_NO_CONVERGE;
            }
            ++iter;
            // ── Wilkinson 位移（取 2×2 块较近的那个根）──
            double g = (d[l + 1] - d[l]) / (2.0 * e[l]);
            double r = std::sqrt(g * g + 1.0);
            g = d[mm] - d[l] + e[l] / (g + ((g < 0.0) ? -r : r));
            double s = 1.0;
            double c = 1.0;
            double p = 0.0;
            int32_t i = 0;
            for (i = mm - 1; i >= l; --i) {
                const double f = s * e[i];
                const double b = c * e[i];
                r = std::sqrt(f * f + g * g);
                e[i + 1] = r;
                if (r == 0.0) {
                    d[i + 1] -= p;
                    e[mm] = 0.0;
                    break;
                }
                s = f / r;
                c = g / r;
                g = d[i + 1] - p;
                r = (d[i] - g) * s + 2.0 * c * b;
                p = s * r;
                d[i + 1] = g + p;
                g = c * r - b;
                // ── 累积 Givens 旋转到 z（列 k 即第 k 个特征向量）──
                for (int32_t k = 0; k < m; ++k) {
                    const double z0 = z[k + static_cast<int64_t>(stride) * i];
                    const double z1 = z[k + static_cast<int64_t>(stride) * (i + 1)];
                    z[k + static_cast<int64_t>(stride) * (i + 1)] = s * z0 + c * z1;
                    z[k + static_cast<int64_t>(stride) * i] = c * z0 - s * z1;
                }
            }
            if (r == 0.0 && i >= l) {
                continue;  // 退化（旋转半径为 0）：重新判收敛
            }
            d[l] -= p;
            e[l] = g;
            e[mm] = 0.0;
        }
    }
    return XF_OK;
}

/// 升序排序（选择排序，确定性）并同步置换 z 的列
void SortAscending(int32_t m, int32_t stride, double* d, double* z)
{
    for (int32_t i = 0; i + 1 < m; ++i) {
        int32_t best = i;
        for (int32_t j = i + 1; j < m; ++j) {
            if (d[j] < d[best]) {
                best = j;
            }
        }
        if (best != i) {
            const double td = d[i];
            d[i] = d[best];
            d[best] = td;
            for (int32_t r = 0; r < m; ++r) {
                const double tz = z[r + static_cast<int64_t>(stride) * i];
                z[r + static_cast<int64_t>(stride) * i] =
                    z[r + static_cast<int64_t>(stride) * best];
                z[r + static_cast<int64_t>(stride) * best] = tz;
            }
        }
    }
}

// ── Krylov 基正交化 + 稠密 Rayleigh–Ritz 的支撑例程 ─────────────────────────
//
// ⚠ **为什么基必须再正交化一遍**：Lanczos 递推在 Krylov 空间**饱和处**（块末）
//   基的正交性退化——实测 ‖QᵀQ−I‖ = 4.2e-10，且集中在每块的**末向量**
//   （q₁₈ 与 q₁..q₉ 的内积达 1.5e-10）。基不正交 ⇒ Q(QᵀAQ) 不是 A 在 span(Q)
//   上的**正交投影**，于是 Ritz 残差
//       ‖Av−λv‖ = ‖(I−QQᵀ)·A·Q·y‖
//   被这个缺陷（×‖A‖）直接顶住：实测 7.7e-10 > tol = 1e-10。
//   MGS 两遍把正交性压回机器精度（实测 1.7e-15）⇒ 残差落到 2.5e-14。

/// Krylov 基正交化（**MGS 两遍 + 归一**，就地）
///
/// @param[in]     n     向量长度
/// @param[in]     m     基的列数
/// @param[inout] basis 基（列主序，列距 stride）
/// @param[in]     stride 列距
///
/// @note 两次 Gram–Schmidt 是必要的：单遍 MGS 的正交性误差是 O(eps·κ)，而本层
///   的基接近正交（κ ≈ 1），单遍已足够；两遍是为了把饱和处的残余再压一次。
void OrthonormalizeBasis(int64_t n, int32_t m, double* basis, int64_t stride)
{
    for (int32_t j = 0; j < m; ++j) {
        double* qj = basis + stride * j;
        for (int32_t pass = 0; pass < 2; ++pass) {
            for (int32_t i = 0; i < j; ++i) {
                const double* qi = basis + stride * i;
                double dot = 0.0;
                for (int64_t t = 0; t < n; ++t) {
                    dot += qi[t] * qj[t];
                }
                for (int64_t t = 0; t < n; ++t) {
                    qj[t] -= dot * qi[t];
                }
            }
        }
        const double nv = Norm2(qj, n);
        if (nv > 0.0) {
            const double inv = 1.0 / nv;
            for (int64_t t = 0; t < n; ++t) {
                qj[t] *= inv;
            }
        }
    }
}

/// 对称稠密阵 → 三对角形（**Householder 反射**，就地）
///
/// @param[in]     m   阶数
/// @param[in]     ld  行距（列主序）
/// @param[inout] a   m×m 对称阵（列主序，**上下三角都填**）；结束后**严格下三角**
///                    存放各步的反射向量
/// @param[out]   d   对角元
/// @param[out]   e   次对角元（e[i] 连接 d[i] 与 d[i+1]；e[m-1] = 0）
/// @param[out]   tau m：第 k 步反射的系数（0 = 该步无需反射）
///
/// @note 反射的约定：H_k = I − tau_k·v_k·v_kᵀ，v_k = [0…0,1,v₂…]ᵀ 作用在
///   下标 k+1..m-1；A = Qᵀ·T·Q，Q = H_0·H_1·…·H_{m-3}。
void HouseholderTridiag(int32_t m, int32_t ld, double* a, double* d, double* e, double* tau)
{
    for (int32_t k = 0; k + 2 < m; ++k) {
        const double alpha = a[(k + 1) + static_cast<int64_t>(ld) * k];
        double xnorm2 = 0.0;
        for (int32_t i = k + 2; i < m; ++i) {
            const double t = a[i + static_cast<int64_t>(ld) * k];
            xnorm2 += t * t;
        }
        if (xnorm2 == 0.0) {
            tau[k] = 0.0;
            continue;  // 该列已是三对角形 ⇒ 无需反射
        }
        const double xnorm = std::sqrt(alpha * alpha + xnorm2);
        const double beta = (alpha >= 0.0) ? -xnorm : xnorm;
        tau[k] = (beta - alpha) / beta;
        // v = [1, A(k+2:m-1,k)/(alpha−beta)]，就地存回第 k 列
        const double denom = alpha - beta;
        for (int32_t i = k + 2; i < m; ++i) {
            a[i + static_cast<int64_t>(ld) * k] /= denom;
        }
        // 左乘：A_tail ← A_tail·(I − tau·v·vᵀ)
        for (int32_t i = k + 1; i < m; ++i) {
            double c = 0.0;
            for (int32_t j = k + 1; j < m; ++j) {
                const double vj = (j == k + 1) ? 1.0 : a[j + static_cast<int64_t>(ld) * k];
                c += a[i + static_cast<int64_t>(ld) * j] * vj;
            }
            c *= tau[k];
            for (int32_t j = k + 1; j < m; ++j) {
                const double vj = (j == k + 1) ? 1.0 : a[j + static_cast<int64_t>(ld) * k];
                a[i + static_cast<int64_t>(ld) * j] -= c * vj;
            }
        }
        // 右乘：A_tail ← (I − tau·v·vᵀ)·A_tail
        for (int32_t j = k + 1; j < m; ++j) {
            double c = 0.0;
            for (int32_t i = k + 1; i < m; ++i) {
                const double vi = (i == k + 1) ? 1.0 : a[i + static_cast<int64_t>(ld) * k];
                c += vi * a[i + static_cast<int64_t>(ld) * j];
            }
            c *= tau[k];
            for (int32_t i = k + 1; i < m; ++i) {
                const double vi = (i == k + 1) ? 1.0 : a[i + static_cast<int64_t>(ld) * k];
                a[i + static_cast<int64_t>(ld) * j] -= c * vi;
            }
        }
        // 三对角元落位（beta 是第 k 个反射作用后的次对角元）
        a[(k + 1) + static_cast<int64_t>(ld) * k] = beta;
        a[k + static_cast<int64_t>(ld) * (k + 1)] = beta;
    }
    for (int32_t i = 0; i < m; ++i) {
        d[i] = a[i + static_cast<int64_t>(ld) * i];
    }
    for (int32_t i = 0; i + 1 < m; ++i) {
        e[i] = a[(i + 1) + static_cast<int64_t>(ld) * i];
    }
    if (m >= 1) {
        e[m - 1] = 0.0;  // 与 TridiagQL 的约定一致：e[m-1] 不参与运算
    }
}

/// 把 Householder 反射回代到特征向量矩阵：y ← Q·y
///
/// @param[in]  m   阶数
/// @param[in]  ld  a 的行距（反射向量所在处）
/// @param[in]  a   三对角化后的矩阵（**严格下三角**存反射向量）
/// @param[in]  tau 各步反射系数
/// @param[in]  ldy y 的行距
/// @param[inout] y  m×m 特征向量矩阵（列主序）
///
/// @note Q = H_0·H_1·…·H_{m-3} ⇒ 作用到 y 上须**逆序**（先 H_{m-3}）。
void ApplyReflectors(int32_t m, int32_t ld, const double* a, const double* tau,
                     int32_t ldy, double* y)
{
    for (int32_t k = m - 3; k >= 0; --k) {
        if (tau[k] == 0.0) {
            continue;
        }
        for (int32_t col = 0; col < m; ++col) {
            double dot = 0.0;
            for (int32_t i = k + 1; i < m; ++i) {
                const double vi = (i == k + 1) ? 1.0 : a[i + static_cast<int64_t>(ld) * k];
                dot += vi * y[i + static_cast<int64_t>(ldy) * col];
            }
            const double f = tau[k] * dot;
            for (int32_t i = k + 1; i < m; ++i) {
                const double vi = (i == k + 1) ? 1.0 : a[i + static_cast<int64_t>(ld) * k];
                y[i + static_cast<int64_t>(ldy) * col] -= f * vi;
            }
        }
    }
}

// ── Arena 分配辅助（**禁裸 new/delete**）──────────────────────────────────

/// Arena 分配一段 double 数组（零初始化）
XfStatus AllocDoubles(XfArena* arena, int64_t count, double** out)
{
    void* p = nullptr;
    const XfStatus st =
        XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<double*>(p);
    return XF_OK;
}

/// Arena 分配一段 int32 数组（零初始化）
XfStatus AllocInt32(XfArena* arena, int64_t count, int32_t** out)
{
    void* p = nullptr;
    const XfStatus st =
        XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(int32_t), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<int32_t*>(p);
    return XF_OK;
}

/// Arena 分配一段 int64 数组（零初始化）
XfStatus AllocInt64(XfArena* arena, int64_t count, int64_t** out)
{
    void* p = nullptr;
    const XfStatus st =
        XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(int64_t), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<int64_t*>(p);
    return XF_OK;
}

/// 解析重正交档位：0 = 由 m 选（m ≤ 200 取完全重正交），1 = 完全，2 = 选择性
ReorthMode ResolveReorth(int32_t reorth, int32_t m)
{
    if (reorth == XF_EIGEN_REORTH_FULL) {
        return kReorthFull;
    }
    if (reorth == XF_EIGEN_REORTH_PART) {
        return kReorthPart;
    }
    if (reorth == XF_EIGEN_REORTH_NONE) {
        return kReorthNone;
    }
    return (m <= kAutoReorthMaxM) ? kReorthFull : kReorthPart;
}

// ── 块路径：块宽解析与块 Krylov 基生成（rev7）────────────────────────────────

/// 解析块宽 b：`opts.blockSize` 显式值优先，否则自动 b = max(8, ceil(howMany/8))
///
/// @param[in] o    选项（`blockSize == 0` ⇒ 自动）
/// @param[in] n    矩阵阶数
/// @param[in] mCap 基的列数上限
/// @return 块宽（已夹到 [1, min(n, mCap)]）
///
/// @note **契约**（`Eigen.h` 的 `blockSize` 字段注）：「块宽（0 = 自动
///   b = max(8, ceil(k/8))）」——k = `howMany`。自动下限取 8 的理由：块宽太小
///   时**重数**取不全（块 Krylov 空间在每个特征子空间里只有 min(b, 重数) 维），
///   而重数正是块路径存在的理由。
/// @note **夹到 mCap**：基的列数上限比块宽还小 ⇒ 块宽必须跟着降，否则第一块
///   就装不下（`mCap` 是 Krylov 维数上限，不是块数上限）。
int32_t ResolveBlockSize(const XfEigenOpts& o, int64_t n, int32_t mCap)
{
    int64_t b = static_cast<int64_t>(o.blockSize);
    if (b <= 0) {
        const int64_t k = static_cast<int64_t>(o.howMany);
        const int64_t autoB = (k + kAutoBlockDiv - 1) / kAutoBlockDiv;  // ceil(k/8)
        b = (autoB > kAutoBlockMin) ? autoB : kAutoBlockMin;
    }
    if (b > n) {
        b = n;
    }
    if (b > mCap) {
        b = mCap;
    }
    if (b < 1) {
        b = 1;
    }
    return static_cast<int32_t>(b);
}

// ── 主求解：Lanczos（去正交重启）+ 三对角化 + 隐式位移 QL ─────────────────

/// 谱区间选取：把请求的谱端/区间映射为 Ritz 值下标（升序）
///
/// @return 选中的个数
int32_t SelectPicks(const XfEigenOpts& o, int32_t mCur, const double* d, int32_t* pick)
{
    int32_t npick = 0;
    if (o.which == XF_EIGEN_WHICH_SMALL) {
        const int32_t k = (o.howMany < mCur) ? o.howMany : mCur;
        for (int32_t i = 0; i < k; ++i) {
            pick[npick] = i;
            ++npick;
        }
    } else if (o.which == XF_EIGEN_WHICH_LARGE) {
        const int32_t k = (o.howMany < mCur) ? o.howMany : mCur;
        for (int32_t i = 0; i < k; ++i) {
            pick[npick] = mCur - k + i;
            ++npick;
        }
    } else {
        // ALL：谱区间内的全部（区间两端皆 0 视为未指定 ⇒ 全谱）
        for (int32_t i = 0; i < mCur; ++i) {
            if (d[i] >= o.reLo && d[i] <= o.reHi) {
                pick[npick] = i;
                ++npick;
            }
        }
    }
    return npick;
}

// ── 收敛驱动的停止判据（裁定 116）──────────────────────────────────────────
//
// ⚠ **为什么「残差达标」不能单独当停止判据**（证据见 `docs/DEFECTS/evidence/
//   eigen_howmany.md` §1.5）：**重数副本缺失 ⇒ 位置错位**，而错位时**逐对残差仍
//   可全绿**（实测 5 点 Laplacian，k=24、m=128：前 6 阶相对误差 6.845554e-01，
//   而 6 个 mode 的残差**全部** ≤ tol=1e-10）⇒ 只看残差会在「位置错位」的状态上
//   提前收工，交付错 17 倍的特征值。
// ⇒ 故停止判据是**两道**：① 选中的特征对**全部**达 tol（「凑够 `howMany` 个已收敛
//   特征对」）**且** ② 谱序**已稳定**（子空间变大时前几阶的取值不再移动 ⇒ 位移
//   过程已结束）。② 由 `PicksStable` 判（比较相邻两个阶段的取值）。

/// 单个 Ritz 对的**特征向量回代 + 归一 + 符号规范化 + 真残差**
///
/// @param[in]  self   求解器状态（`basis` 已正交化 · `z` 已回代）
/// @param[in]  k      Ritz 值下标
/// @param[in]  lam    Ritz 值（= `self->d[k]`）
/// @param[in]  mTotal 基的列数
/// @param[in]  mCap   `z` 的列距
/// @param[in]  n      阶数
/// @param[out] v      特征向量（n，调用方提供；**就地**写）
/// @param[out] work   SpMV 工作向量（n，调用方提供）
/// @param[out] outMass vᵀv（可为 nullptr）
/// @return 相对残差 ‖Av − λv‖₂ / (|λ|·‖v‖₂)
///
/// @note **试算与最终收尾共用这一份** ⇒ 两处的残差口径逐字相同（否则会出现
///   「试算说已收敛、最终收尾说不收敛」的自相矛盾）。
double RitzModeResidual(const XfEigenState* self, int32_t k, double lam, int32_t mTotal,
                        int32_t mCap, int64_t n, const int64_t* rowPtr, const int32_t* colIdx,
                        const double* val, double* v, double* work, double* outMass)
{
    // 特征向量回代：v = Q·z_k（`basis` 列主序列距 = n · `z` 列主序列距 = mCap）
    for (int64_t i = 0; i < n; ++i) {
        double acc = 0.0;
        for (int32_t j = 0; j < mTotal; ++j) {
            acc += self->basis[i + static_cast<int64_t>(n) * j] *
                   self->z[j + static_cast<int64_t>(mCap) * k];
        }
        v[i] = acc;
    }
    // 归一（标准问题：欧氏 2-范数）
    const double nv = Norm2(v, n);
    if (nv > 0.0) {
        const double inv = 1.0 / nv;
        for (int64_t i = 0; i < n; ++i) {
            v[i] *= inv;
        }
    }
    // 符号规范化：首个最大分量为正（⇒ 逐位可复现，且不依赖平台）
    int64_t imax = 0;
    double amax = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double a = std::fabs(v[i]);
        if (a > amax) {
            amax = a;
            imax = i;
        }
    }
    if (v[imax] < 0.0) {
        for (int64_t i = 0; i < n; ++i) {
            v[i] = -v[i];
        }
    }
    // 残差：‖A·v − λ·v‖₂
    for (int64_t i = 0; i < n; ++i) {
        work[i] = 0.0;
    }
    SpMvSym(rowPtr, colIdx, val, n, v, work);
    double rn = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double r = work[i] - lam * v[i];
        rn += r * r;
    }
    rn = std::sqrt(rn);
    const double denom = std::fabs(lam) * (nv > 0.0 ? nv : 1.0);
    const double rel = rn / ((denom > kTinyDenom) ? denom : kTinyDenom);
    if (outMass != nullptr) {
        double mass = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            mass += v[i] * v[i];
        }
        *outMass = mass;
    }
    return rel;
}

/// 收敛驱动的**停止判据**（试算：只判「够不够」，不写结果缓冲）
///
/// @param[in]  pick   选谱缓冲（长度 ≥ mCap；调用方提供）
/// @param[out] vals   选中的 Ritz 值（**前 `min(howMany, npick)` 个**；调用方提供，
///                     容量须 ≥ `min(howMany, 预算上限)`）
/// @param[out] nVals  写入 `vals` 的个数（= `min(howMany, npick)`）
/// @return true = 「凑够 `howMany` 个已收敛特征对」
///
/// @note 判据与 `FinalizeRitz` 的 `XF_OK` 判据**同口径**（`converged == npick`
///   且 `npick >= howMany`）⇒ 试算说「够了」⇒ 最终收尾必返 `XF_OK`。
bool TrialSatisfied(const XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                    const double* val, int64_t n, int32_t mTotal, int32_t mCap, double tol,
                    int32_t* pick, double* v, double* work, double* vals, int32_t* nVals)
{
    const XfEigenOpts& o = self->opts;
    const int32_t npick = SelectPicks(o, mTotal, self->d, pick);
    if (npick < 1) {
        *nVals = 0;
        return false;
    }
    int32_t converged = 0;
    // ⚠ **只回写前 `min(howMany, npick)` 个取值**（调用方的缓冲容量按此定）⇒
    //   稳定判据比较的也只是这一段（`which == ALL` 时区间内的个数会变 ⇒ 比较
    //   共同前缀才有一致含义）。
    const int32_t keep = (o.howMany < npick) ? o.howMany : npick;
    for (int32_t t = 0; t < npick; ++t) {
        const int32_t k = pick[t];
        const double rel = RitzModeResidual(self, k, self->d[k], mTotal, mCap, n, rowPtr, colIdx,
                                            val, v, work, nullptr);
        if (t < keep) {
            vals[t] = self->d[k];
        }
        if (rel <= tol) {
            ++converged;
        }
    }
    *nVals = keep;
    return (converged == npick) && (npick >= o.howMany);
}

/// 相邻两个阶段的**谱序是否稳定**（取值不再移动）
///
/// @param[in] prev      上一阶段的取值
/// @param[in] prevCount 上一阶段取值的个数
/// @param[in] cur       本阶段的取值
/// @param[in] curCount  本阶段取值的个数
/// @param[in] tol       稳定判据的容差（相对谱的尺度）
/// @return true = 共同前缀的取值逐个一致
///
/// @note **比较的是「共同前缀」**：`which == ALL` 时区间内的个数会随子空间变大
///   而变 ⇒ 只比较两阶段都有的那一段。
/// @note **尺度相对**：判据用「谱的尺度」归一（`tol · max|取值|`）⇒ 谱里含零
///   特征值时也不会退化成「要求逐位相等」。
bool PicksStable(const double* prev, int32_t prevCount, const double* cur, int32_t curCount,
                 double tol)
{
    const int32_t n = (prevCount < curCount) ? prevCount : curCount;
    if (n < 1) {
        return false;
    }
    double scale = 0.0;
    for (int32_t i = 0; i < n; ++i) {
        const double a = std::fabs(prev[i]);
        const double b = std::fabs(cur[i]);
        if (a > scale) {
            scale = a;
        }
        if (b > scale) {
            scale = b;
        }
    }
    const double limit = tol * scale;
    for (int32_t i = 0; i < n; ++i) {
        if (std::fabs(prev[i] - cur[i]) > limit) {
            return false;
        }
    }
    return true;
}

/// 一个**增长阶段**的 Krylov 工作区（**规模随阶段变** ⇒ 逐阶段重新分配）
///
/// ⚠ **分配全部成功才挂到 `state`**：增长阶段中途失败时 `state` 仍指着**上一次
///   成功阶段**的缓冲 ⇒ 可退回交付上一次的结果（而不是把半成品当结果交出去）。
struct StageWorkspace {
    double* basis{nullptr};   ///< n×m：Krylov 基（列主序，列距 = n）
    double* alpha{nullptr};   ///< m：Lanczos 递推的对角元
    double* beta{nullptr};    ///< m：Lanczos 递推的次对角元
    double* d{nullptr};       ///< m：QL 工作（对角）+ Ritz 值
    double* e{nullptr};       ///< m：QL 工作（次对角）
    double* z{nullptr};       ///< m×m：QL 累积变换（列主序，列距 = m）
    double* proj{nullptr};    ///< m×m：稠密投影 H = Q̃ᵀAQ̃（列主序，列距 = m）
    double* tau{nullptr};     ///< m：Householder 反射系数
    double* blk{nullptr};     ///< n×b：块 Krylov 的候选列缓冲（仅块路径）
    int32_t* pick{nullptr};   ///< m：选谱下标
};

/// 分配一个增长阶段的工作区（**失败时不写 `out` 的任何字段** ⇒ 调用方可整体退回）
///
/// @param[in]  arena     作用域 Arena
/// @param[in]  n         矩阵阶数
/// @param[in]  m         阶段维数
/// @param[in]  b         块宽（> 0 ⇒ 额外分配块候选列缓冲；单向量路径传 0）
/// @param[out] out       工作区
/// @return XF_OK；Arena 不足返回 XF_OOM
XfStatus AllocStageWorkspace(XfArena* arena, int64_t n, int32_t m, int32_t b, StageWorkspace* out)
{
    StageWorkspace ws;
    XfStatus st = AllocDoubles(arena, n * static_cast<int64_t>(m), &ws.basis);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, m, &ws.alpha);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, m, &ws.beta);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, m, &ws.d);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, m, &ws.e);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, static_cast<int64_t>(m) * static_cast<int64_t>(m), &ws.z);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, static_cast<int64_t>(m) * static_cast<int64_t>(m), &ws.proj);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(arena, m, &ws.tau);
    if (st != XF_OK) {
        return st;
    }
    if (b > 0) {
        st = AllocDoubles(arena, n * static_cast<int64_t>(b), &ws.blk);
        if (st != XF_OK) {
            return st;
        }
    }
    st = AllocInt32(arena, m, &ws.pick);
    if (st != XF_OK) {
        return st;
    }
    *out = ws;
    return XF_OK;
}

/// 把工作区挂到求解器状态（**唯一写 `state` 工作区字段的地方** ⇒ 可整体退回）
void CommitStageWorkspace(XfEigenState* self, const StageWorkspace& ws, int64_t n, int32_t m)
{
    self->basis = ws.basis;
    self->alpha = ws.alpha;
    self->beta = ws.beta;
    self->d = ws.d;
    self->e = ws.e;
    self->z = ws.z;
    self->proj = ws.proj;
    self->tau = ws.tau;
    self->blk = ws.blk;
    self->pick = ws.pick;
    self->n = n;
    self->m = m;
}

/// 稠密 Rayleigh–Ritz：基正交化 → 显式投影 → Householder 三对角化 → 隐式位移 QL
///
/// @param[in] mCur   当前子空间维数（= Krylov 基的列数）
/// @param[in] stride 缓冲行距（m×m 缓冲的列距）
/// @return XF_OK；QL 不收敛返回 XF_LINALG_NO_CONVERGE
///
/// @note 结果落在 self->d（特征值，升序）与 self->z（H 的特征向量，列主序）。
/// @note **为什么不用 Lanczos 递推出来的三对角 T**：T 只在精确算术下等于
///   QᵀAQ；Krylov 饱和处基的正交性退化 ⇒ T 与 QᵀAQ 差一个 O(1e-9) 的缺陷 ⇒
///   Ritz 残差被顶到 7.7e-10（超 tol=1e-10）。显式投影没有这个缺陷：H 的
///   特征向量在 span(Q) 内使残差最小，m = n 时残差只剩舍入（实测 2.5e-14）。
/// @note **L1 `Math/Tensor.h` 的 3×3 稠密对称分解是另一件事**：本层不调用它、
///   也不复制其代码（L1 的稠密、L2 的稀疏，两者的函数名不重叠，链接期无歧义）。
XfStatus RayleighRitz(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                      const double* val, int64_t n, int32_t mCur, int32_t stride)
{
    // ── 1. 基正交化（把饱和处的正交性缺陷压回机器精度）──
    OrthonormalizeBasis(n, mCur, self->basis, n);

    // ── 2. 显式投影 H = QᵀAQ（下三角算 + 镜像 ⇒ **精确对称**）──
    for (int32_t j = 0; j < mCur; ++j) {
        const double* qj = self->basis + static_cast<int64_t>(n) * j;
        for (int64_t t = 0; t < n; ++t) {
            self->work[t] = 0.0;
        }
        SpMvSym(rowPtr, colIdx, val, n, qj, self->work);
        for (int32_t i = j; i < mCur; ++i) {
            const double* qi = self->basis + static_cast<int64_t>(n) * i;
            double dot = 0.0;
            for (int64_t t = 0; t < n; ++t) {
                dot += qi[t] * self->work[t];
            }
            self->proj[i + static_cast<int64_t>(stride) * j] = dot;
            self->proj[j + static_cast<int64_t>(stride) * i] = dot;
        }
    }

    // ── 3. Householder 三对角化（H ⇒ T）──
    HouseholderTridiag(mCur, stride, self->proj, self->d, self->e, self->tau);

    // ── 4. 隐式位移 QL（T 的特征对；z 初始为单位阵）──
    // ⚠ 计数用 int64：mCur·stride 在大模型（n ~ 1e5、m ~ 200）下会越过 int32
    //   上限，int32 计数会**回绕成负数** ⇒ 清零只做了一半 ⇒ z 里留脏值。
    for (int64_t i = 0; i < static_cast<int64_t>(mCur) * static_cast<int64_t>(stride); ++i) {
        self->z[i] = 0.0;
    }
    for (int32_t i = 0; i < mCur; ++i) {
        self->z[i + static_cast<int64_t>(stride) * i] = 1.0;
    }
    const XfStatus st = TridiagQL(mCur, stride, self->d, self->e, self->z);
    if (st != XF_OK) {
        return st;
    }

    // ── 5. 反射回代 ⇒ H 的特征向量（z ← Q·z）──
    ApplyReflectors(mCur, stride, self->proj, self->tau, stride, self->z);

    // ── 6. 升序排序（特征值与特征向量同步置换）──
    SortAscending(mCur, stride, self->d, self->z);
    return XF_OK;
}

/// 收尾（**两条特征路径共用**）：见定义处的完整注释
XfStatus FinalizeRitz(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                       const double* val, int64_t n, int32_t mTotal, int32_t mCap,
                       int32_t* pick, int32_t reorthCount);

/// 单向量 Lanczos 的**去正交重启**基生成（**每一块都跑到 Krylov 空间饱和**）
///
/// @param[in]  self   求解器状态（`basis` 已按阶段规模分配 · `work` 为 SpMV 工作区）
/// @param[in]  mCap   本阶段的子空间上限
/// @param[in]  mode   重正交档位
/// @param[out] mTotalOut      生成的基列数
/// @param[out] reorthCountOut 触发重正交的次数
/// @return XF_OK
///
/// @note **去正交重启**是**取到重数**的唯一机制：单向量 Lanczos 的 Krylov 空间在
///   每个特征子空间里只有**一维切片**（由初值在该子空间的投影决定）⇒ 它**结构
///   上**只能给出每个**不同**特征值一次，拿不到重数。例：k×k 网格 Laplacian 有
///   19 个不同特征值、36 个特征值（含重数），"前 20 阶"必须带重数交付 ⇒ 必须在
///   Krylov 空间饱和后**换一个与已有基正交的初值重启**，把剩余方向（重根的第二
///   个方向）补上。重启后 T 呈**块对角三对角**（块末的次对角元为 0），同一套隐式
///   位移 QL 直接可解（零次对角元处自然分裂成块）。
XfStatus BuildLanczosBasis(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                           const double* val, int64_t n, int32_t mCap, ReorthMode mode,
                           int32_t* mTotalOut, int32_t* reorthCountOut)
{
    int32_t reorthCount = 0;
    int32_t mTotal = 0;      // 已生成的 Lanczos 向量数
    int32_t blockStart = 0;  // 当前重启块的起点
    int32_t blockIndex = 0;  // 重启块序号（决定初值种子）

    // ── Lanczos（**去正交重启**）──
    //
    // ⚠ **为什么必须重启**：单向量 Lanczos 的 Krylov 空间在每个特征子空间里
    //   只有**一维切片**（由初值在该子空间的投影决定）⇒ 它**结构上**只能给出
    //   每个**不同**特征值一次，拿不到重数。例：k×k 网格 Laplacian 有 19 个不同
    //   特征值、36 个特征值（含重数），"前 20 阶"必须带重数交付 ⇒ 必须在
    //   Krylov 空间饱和后**换一个与已有基正交的初值重启**，把剩余方向（重根的
    //   第二个方向）补上。重启后 T 呈**块对角三对角**（块末的次对角元为 0），
    //   同一套隐式位移 QL 直接可解（零次对角元处自然分裂成块）。
    while (mTotal < mCap) {
        // ── 初值：首个块用 splitmix 向量；后续块用**另一种子**的 splitmix
        //    向量对已有基正交后的余量（种子不同 ⇒ 余量非零）──
        FillStartVector(self->work, n, kStartSeed + static_cast<uint64_t>(blockIndex) *
                                               0xD1B54A32D192ED03ull);
        if (mTotal > 0) {
            for (int32_t pass = 0; pass < 2; ++pass) {
                for (int32_t i = 0; i < mTotal; ++i) {
                    const double* q = self->basis + static_cast<int64_t>(n) * i;
                    double dot = 0.0;
                    for (int64_t t = 0; t < n; ++t) {
                        dot += q[t] * self->work[t];
                    }
                    for (int64_t t = 0; t < n; ++t) {
                        self->work[t] -= dot * q[t];
                    }
                }
            }
            const double nrm = Norm2(self->work, n);
            if (nrm <= kRestartFloor) {
                break;  // 空间已耗尽（正交余量消失）
            }
            const double inv = 1.0 / nrm;
            for (int64_t t = 0; t < n; ++t) {
                self->work[t] *= inv;
            }
        }
        double* q0 = self->basis + static_cast<int64_t>(n) * mTotal;
        for (int64_t t = 0; t < n; ++t) {
            q0[t] = self->work[t];
        }

        // ── 本块内的 Lanczos 迭代 ──
        // ⚠ **块必须跑到 Krylov 空间饱和**：实测把块提前截断（固定块长）会让
        //   谱的精度掉到 1e-5 量级——提前截断后去正交重启丢掉了极值方向的收敛，
        //   而极值方向正是模态分析最要的部分。
        bool blockEnd = false;
        const int32_t blockLimit =
            mCap;
        for (int32_t j = mTotal; j < blockLimit; ++j) {
            const double* qj = self->basis + static_cast<int64_t>(n) * j;
            // w = A·q_j
            for (int64_t t = 0; t < n; ++t) {
                self->work[t] = 0.0;
            }
            SpMvSym(rowPtr, colIdx, val, n, qj, self->work);
            const double anorm = Norm2(self->work, n);  // ‖A·q_j‖（饱和判据的尺度）
            // α_j = q_jᵀ·w
            double aj = 0.0;
            for (int64_t t = 0; t < n; ++t) {
                aj += qj[t] * self->work[t];
            }
            self->alpha[j] = aj;
            // 三项递推：w ← w − α_j·q_j − β_{j−1}·q_{j−1}
            for (int64_t t = 0; t < n; ++t) {
                self->work[t] -= aj * qj[t];
            }
            if (j > blockStart) {
                const double bp = self->beta[j - 1];
                const double* qp = self->basis + static_cast<int64_t>(n) * (j - 1);
                for (int64_t t = 0; t < n; ++t) {
                    self->work[t] -= bp * qp[t];
                }
            }
            // ── 重正交 ──
            const double nrmRec = Norm2(self->work, n);
            if (mode == kReorthNone) {
                self->beta[j] = nrmRec;
            } else {
                const int32_t first =
                    (mode == kReorthPart && (j + 1) > kPartWindow) ? (j + 1 - kPartWindow) : 0;
                const double nrm1 = OrthoPass(self->work, self->basis, static_cast<int32_t>(n), n, first, j);
                // 正交性损失判据：正交化后范数塌陷 ⇒ 递推已丢失正交性
                if (mode == kReorthPart) {
                    if (nrm1 < kOrthoKeepRatio * nrmRec) {
                        reorthCount += 1;
                        OrthoPass(self->work, self->basis, static_cast<int32_t>(n), n, first, j);  // 窗口内补第二遍
                    }
                } else {
                    // 完全重正交：**恒做两遍**（CGS2）。一遍 CGS 的残余正交误差是
                    // O(eps·κ)，两遍把它压回 O(eps)——而 Krylov 基的条件数在谱
                    // 接近简并时可达 1e6~1e10，一遍的误差会直接体现在特征向量
                    // 的残差上（谱中部的特征值最明显）。
                    OrthoPass(self->work, self->basis, static_cast<int32_t>(n), n, 0, j);
                    if (nrm1 < kOrthoKeepRatio * nrmRec) {
                        reorthCount += 1;  // 正交性确实在丢（报告里的诊断量）
                    }
                }
                self->beta[j] = Norm2(self->work, n);
            }
            mTotal = j + 1;
            // ── 饱和（Krylov 空间张满）判据 ──
            //
            // ⚠ **必须用相对判据**：β 的绝对值在饱和点是**舍入级**的
            //   （实测 β_18 = 3.6e-11，而 ‖Aq_18‖ ≈ 4.3），按 1e-14·max|α| 这类
            //   绝对阈值**判不出来**——漏判就会把 17 个舍入放大的鬼向量放进
            //   三对角阵，谱里凭空多出"幽灵特征值"（一个不存在的频率）。
            //   相对判据 β ≤ 1e-8·‖Aq_j‖（`kBreakdownRel`）才抓得住。
            if (self->beta[j] <= kBreakdownRel * anorm) {
                blockEnd = true;
            }
            if (!blockEnd && (j + 1) < mCap) {
                const double inv = 1.0 / self->beta[j];
                double* qnext = self->basis + static_cast<int64_t>(n) * (j + 1);
                for (int64_t t = 0; t < n; ++t) {
                    qnext[t] = self->work[t] * inv;
                }
            }
            if (blockEnd) {
                break;
            }
        }
        // 块末即**重启点**：本块的 Krylov 空间已饱和（下一个初值与已有基正交）
        const bool progressed = (mTotal > blockStart);
        blockStart = mTotal;
        blockIndex += 1;
        if (!progressed) {
            break;  // 本块一个向量都没留下 ⇒ 无法继续（空间已耗尽）
        }

        // ── 不在此处做收敛判定 ──
        //
        // ⚠ **谱必须跑到上限再选取**：重根簇（如 5 点 Laplacian 的 λ=4.0 是 6 重）在
        //   一个 Krylov 块里只出现**一份**，要等下一块补齐其余方向。若在重根簇补齐
        //   前就收工，"最大的 20 阶"会**少算几份 4.0**（实测把 4.0 的 6 份只给到 3 份
        //   ⇒ 第 20 大的值错成 3.198）。⇒ **阶段内**只生成基，**不**用 Ritz 值
        //   决定是否收工；收敛判定统一放在阶段之间的试算里，用**真残差**
        //   ‖Av−λv‖ 逐对计算（比中途的廉价判据更可信，且不多花代价：基已生成）。
        if (mTotal >= mCap) {
            break;
        }
    }
    *mTotalOut = mTotal;
    *reorthCountOut = reorthCount;
    return XF_OK;
}

XfStatus SolveLanczos(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                      const double* val, int64_t n)
{
    const XfEigenOpts& o = self->opts;
    const double tol = (o.tol > 0.0) ? o.tol : kDefaultTol;

    // ── Krylov 维数**预算上限**（裁定 116：与 `howMany` 解耦）──
    //
    // ⚠ **旧口径**（本段被替换掉的写法）：`mCap = min(max(2·howMany, howMany+8),
    //   maxIter, n)` ⇒ `howMany` 同时扮演「要几阶」与「子空间多大」两个角色 ⇒
    //   宿主要 6 阶被迫请求 300 阶（实测 k=24：howMany=6 ⇒ mCap=14 ⇒ 前 6 阶
    //   相对误差 1.707000e+01 且 `XF_LINALG_NO_CONVERGE`）。
    // **新口径**：预算上限**只**由 `maxIter` 与 `n` 定（二者仍是**硬上限**，不变），
    //   `howMany` **只决定何时可以停**（收敛驱动停止 ⇒ 见下面的阶段循环）。
    int64_t mHard = (o.maxIter > 0) ? static_cast<int64_t>(o.maxIter) : kDefaultMaxIter;
    if (mHard > n) {
        mHard = n;
    }
    if (mHard < 1) {
        return XF_BAD_PARAM;
    }

    // ── 与阶段规模**无关**的缓冲（只分配一次）──
    //
    // ⚠ **为什么工作区要逐阶段分配**：预算上限 `mHard` 可能很大（= n）⇒ 按上限
    //   一次性分配 `n×mHard` 的基在大问题上直接 `XF_OOM`（实测 k=48、mHard=2304
    //   ⇒ 名义 127.5 MB ⇒ 默认 Arena hint 下失败）⇒ **按需增长**必须连**分配**
    //   也按阶段走（阶段规模只到「够用为止」）。
    double* work = nullptr;
    double* scratch = nullptr;
    double* trialPrev = nullptr;
    double* trialCur = nullptr;
    // 试算取值的容量：至多 `howMany` 个，且不超过预算上限（≤ n）
    const int64_t trialCap = (static_cast<int64_t>(o.howMany) < mHard)
                                 ? static_cast<int64_t>(o.howMany) : mHard;
    XfStatus st = AllocDoubles(self->arena, n, &work);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, n, &scratch);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, trialCap, &trialPrev);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, trialCap, &trialCur);
    if (st != XF_OK) {
        return st;
    }
    self->work = work;


    // ── 按需增长 + 收敛驱动停止（**阶段循环**）──
    //
    // ⚠ **每一阶段都是一次「干净」的完整求解**（基生成 → Rayleigh–Ritz → 试算）：
    //   `RayleighRitz` 会**就地**正交化 `basis`，而基是 Lanczos 递推的输入 ⇒ 中途
    //   在已生成的基上就地做 Ritz 会污染递推 ⇒ 阶段之间用「**重新生成**」而不是
    //   「接着长」。
    // ⚠ **阶段失败可退回**：工作区**全部**分配成功才挂到 `state` ⇒ 某阶段装不下
    //   （Arena 不足）时 `state` 仍指着上一次成功阶段 ⇒ 交付上一次的结果（**不是**
    //   半成品）；连第一阶段都装不下才如实报 `XF_OOM`。
    int64_t mStage = (mHard < kInitialStage) ? mHard : kInitialStage;
    bool haveStage = false;    // 是否已有一次成功的阶段
    int32_t prevCount = 0;     // 上一阶段选中的个数（稳定判据用）
    StageWorkspace committed;  // 最后一次成功阶段的工作区
    int32_t okTotal = 0;       // 最后一次成功阶段的基列数
    int32_t okCap = 0;         // 最后一次成功阶段的子空间上限
    int32_t okReorth = 0;      // 最后一次成功阶段的重正交次数
    int32_t mTotal = 0;        // 本阶段生成的 Lanczos 向量数
    int32_t reorthCount = 0;   // 本阶段的重正交次数

    for (;;) {
        const int32_t mCap = static_cast<int32_t>(mStage);
        // ── 阶段工作区（**全部成功才挂到 state**）──
        StageWorkspace ws;
        st = AllocStageWorkspace(self->arena, n, mCap, 0, &ws);
        if (st != XF_OK) {
            if (!haveStage) {
                return st;  // 连第一阶段都装不下 ⇒ 如实报（XF_OOM）
            }
            break;          // 增长阶段装不下 ⇒ 交付上一次成功阶段的结果
        }
        CommitStageWorkspace(self, ws, n, mCap);

        // ── 本阶段的 Krylov 基（**去正交重启**）──
        const ReorthMode mode = ResolveReorth(o.reorth, mCap);
        st = BuildLanczosBasis(self, rowPtr, colIdx, val, n, mCap, mode, &mTotal, &reorthCount);
        if (st != XF_OK) {
            if (!haveStage) {
                return st;
            }
            CommitStageWorkspace(self, committed, n, okCap);
            break;
        }
        if (mTotal < 1) {
            if (!haveStage) {
                return XF_LINALG_NO_CONVERGE;
            }
            CommitStageWorkspace(self, committed, n, okCap);
            break;  // 本阶段没生成出基 ⇒ 交付上一次成功阶段的结果
        }

        // ── Rayleigh–Ritz（本阶段的唯一一次）──
        //
        // ⚠ **为什么放在基生成之后**：`RayleighRitz` 会**就地**正交化 `self->basis`，
        //   而基在生成过程中是 Lanczos 递推的输入（递推假设 q_j 互不相关且是原始
        //   Krylov 向量）⇒ 中途正交化会污染后续递推。故基生成与 Ritz 投影**必须
        //   分两段**。
        st = RayleighRitz(self, rowPtr, colIdx, val, n, mTotal, mCap);
        if (st != XF_OK) {
            if (!haveStage) {
                return st;
            }
            CommitStageWorkspace(self, committed, n, okCap);
            break;
        }

        // ── 试算：停止判据（**只判「够不够」，不写结果缓冲**）──
        int32_t nVals = 0;
        const bool satisfied = TrialSatisfied(self, rowPtr, colIdx, val, n, mTotal, mCap, tol,
                                              self->pick, scratch, work, trialCur, &nVals);
        // ⚠ **谱序稳定**是停止判据的**第二道**（缺了它就会在「重数副本缺失 ⇒
        //   位置错位」的状态上收工：实测 k=24、m=128 时前 6 阶相对误差 6.845554e-01，
        //   而 6 个残差**全部** ≤ tol ⇒ 只看残差会交付错 17 倍的特征值）。
        const bool stable = haveStage && PicksStable(trialPrev, prevCount, trialCur, nVals, tol);

        // ── 判停 ──
        if (mStage >= mHard) {
            // 预算用尽 ⇒ 交付本阶段（够不够由最终收尾判）
            committed = ws;
            okTotal = mTotal;
            okCap = mCap;
            okReorth = reorthCount;
            break;
        }
        if (satisfied && stable) {
            // 收敛驱动停止：**凑够 `howMany` 个已收敛特征对**且谱序已稳定
            committed = ws;
            okTotal = mTotal;
            okCap = mCap;
            okReorth = reorthCount;
            break;
        }

        // ── 增长：把本阶段的取值留作下一阶段的「稳定判据」基线 ──
        for (int32_t i2 = 0; i2 < nVals; ++i2) {
            trialPrev[i2] = trialCur[i2];
        }
        prevCount = nVals;
        committed = ws;
        okTotal = mTotal;
        okCap = mCap;
        okReorth = reorthCount;
        haveStage = true;
        mStage = (2 * mStage < mHard) ? (2 * mStage) : mHard;
    }

    // ── 收尾（**两条特征路径共用**：选谱 + 回代 + 残差 + 报告）──
    return FinalizeRitz(self, rowPtr, colIdx, val, n, okTotal, okCap, self->pick, okReorth);
}

/// 收尾（**两条特征路径共用**）：选谱 → 特征向量回代 → 归一 → 残差 → 报告
///
/// @param[in] pick        选谱结果缓冲（长度 ≥ mCur；由 `SelectPicks` 填）
/// @param[in] reorthCount 重正交次数（进报告）
/// @return XF_OK；未达容差返回 `XF_LINALG_NO_CONVERGE`（**已收敛的那部分仍可读**）
///
/// @note **为什么不各自写一份**：选谱、回代、残差、报告这四件事在单向量路径与
///   块路径上**逐字相同**（差别只在「基怎么生成」）⇒ 抽成一份 ⇒ 两条路径的谱
///   语义**不可能**漂移（漂移了就等于有两套谱语义，契约上不可接受）。
/// @note **失败不写出参**（`Eigen.h` 的入口失败矩阵）：本函数在**全部**缓冲分配
///   成功之后才写 `self->modes` / `self->vecs` / `self->imag` ⇒ 中途失败时它们
///   保持调用方原值。
XfStatus FinalizeRitz(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                       const double* val, int64_t n, int32_t mTotal, int32_t mCap,
                       int32_t* pick, int32_t reorthCount)
{
    const XfEigenOpts& o = self->opts;
    const double tol = (o.tol > 0.0) ? o.tol : kDefaultTol;

    // ── 谱区间选取 ──
    const int32_t npick = SelectPicks(o, mTotal, self->d, pick);
    if (npick < 1) {
        return XF_LINALG_NO_CONVERGE;
    }

    // ── 结果缓冲 ──
    void* p = nullptr;
    XfStatus st = XfArena_Calloc(self->arena, sizeof(XfEigenMode) * static_cast<size_t>(npick), &p);
    if (st != XF_OK) {
        return st;
    }
    self->modes = static_cast<XfEigenMode*>(p);
    st = AllocDoubles(self->arena, n * static_cast<int64_t>(npick), &self->vecs);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, n * static_cast<int64_t>(npick), &self->imag);
    if (st != XF_OK) {
        return st;
    }

    // ── 特征向量回代 + 残差 ──
    //
    // ⚠ **回代 / 归一 / 残差走 `RitzModeResidual`（与阶段之间的试算**同一份**）**
    //   ⇒ 试算与收尾的残差口径逐字相同（否则会出现「试算说已收敛、收尾说不收敛」）。
    double worst = 0.0;
    int32_t converged = 0;
    for (int32_t t = 0; t < npick; ++t) {
        const int32_t k = pick[t];
        const double lam = self->d[k];
        // ⚠ **列主序的列距 = rows（= n），不是 count**：`Eigen.h` 的 @note 写
        //   「长度 rows * count，列主序，即 vec[row + count*k]」——这两句**互相
        //   矛盾**：列距取 count 时，第 k 列占 [count·k, count·k+rows)，而
        //   rows > count（阶数 36、特征对 20）时相邻两列**互相覆盖**，数据不可
        //   用。列距取 rows 才是列主序的**唯一自洽**布局，且长度恰为
        //   rows * count（与 @note 的长度一致）。故本层按 rows 取列距，并把
        //   该处不一致登记为冻结头的待修项（改头需走 ABI 流程）。
        double* v = self->vecs + static_cast<int64_t>(n) * t;
        double mass = 0.0;
        const double rel = RitzModeResidual(self, k, lam, mTotal, mCap, n, rowPtr, colIdx, val,
                                            v, self->work, &mass);
        if (rel > worst) {
            worst = rel;
        }
        if (rel <= tol) {
            converged += 1;
        }
        self->modes[t].index = t;
        self->modes[t].isComplex = 0;
        self->modes[t].re = lam;
        self->modes[t].im = 0.0;
        self->modes[t].residRel = rel;
        self->modes[t].massNorm = mass;
    }

    // ── 报告 ──
    self->count = npick;
    self->solved = true;
    self->report.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
    self->report.requested = (o.which == XF_EIGEN_WHICH_ALL) ? npick : o.howMany;
    self->report.converged = converged;
    self->report.reorthCount = reorthCount;
    self->report.complexPairs = 0;
    self->report.iterations = mTotal;
    self->report.factorCalls = 0;
    self->report.factorReuse = 0;
    self->report.residRel = worst;

    if (converged < npick || npick < o.howMany) {
        return XF_LINALG_NO_CONVERGE;
    }
    return XF_OK;
}

/// 块 Krylov 基生成（**块宽 b 的多向量同时推进**）
///
/// @param[in]     self    求解器状态（`basis` / `blk` 就地使用）
/// @param[in]     rowPtr  行指针
/// @param[in]     colIdx  列索引
/// @param[in]     val     数值
/// @param[in]     n       阶数
/// @param[in]     b       块宽
/// @param[in]     mCap    基的列数上限
/// @param[in]     passes  正交化遍数（1 = NONE 档；2 = FULL/PART 档 = CGS2）
/// @param[out]    mTotal  生成的基列数
/// @param[out]    reorth  触发重正交的次数
/// @return XF_OK
///
/// @note **这就是块 Lanczos 与单向量 Lanczos 的全部差别**：块的展开是
///   V_{j+1} = orth(A·V_j)（b 列同时推进），单向量是 q_{j+1} = orth(A·q_j)。
///   正交化用**同一套** `OrthoPass`（MGS），归一用**同一套** `Norm2` ⇒ **不另写
///   一份正交化**。
/// @note **块 Krylov 空间在每个特征子空间里取到 min(b, 重数) 维** ⇒ b ≥ 重数时
///   **重数一次取全**（单向量路径**结构上**做不到：它的 Krylov 空间在每个特征
///   子空间里只有一维切片 ⇒ 每个**不同**特征值只能给一次）。b < 重数时靠
///   **去正交重启**（换种子起块）逐次补齐 ⇒ 与单向量路径同一套重启语义。
/// @note **确定性**：起向量由 splitmix64 的**固定整数种子**派生（种子按
///   (起块号, 列号) 展开 ⇒ 每个起向量互不相同、且与起块号绑定）⇒ **禁 RNG**、
///   两次运行逐位相同。
/// @note **正交化是块 Krylov 递推的组成部分，不是附加的重正交**：块递推要求
///   新块与**全部**已有块正交（否则投影矩阵不再是块三对角）⇒ 「选择性重正交」
///   （PART 档）在块路径上**不适用**，按 FULL 档处理（见 `ResolveReorth` 的调用点）。
/// @note **饱和判据用相对量**：β ≤ 1e-8·‖Aq‖（`kBreakdownRel`）——绝对阈值在
///   饱和点是**判不出来**的（那里的 β 是舍入级），漏判就会把鬼向量放进基里。
XfStatus BuildBlockBasis(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                          const double* val, int64_t n, int32_t b, int32_t mCap, int32_t passes,
                          int32_t* mTotal, int32_t* reorth)
{
    int32_t m = 0;            // 已生成的基列数
    int32_t reorthCount = 0;  // 重正交计数
    int32_t blockIndex = 0;   // 起块序号（决定起向量种子）
    int32_t curStart = 0;     // 当前块（下一轮展开的源列）起始下标
    int32_t curCount = 0;     // 当前块列数

    while (m < mCap) {
        // ── 1. 起块：b 个确定性起向量（取与已有基正交后的余量）──
        int32_t accepted = 0;
        for (int32_t c = 0; c < b && (m + accepted) < mCap; ++c) {
            double* q = self->basis + static_cast<int64_t>(n) * (m + accepted);
            FillStartVector(q, n, kStartSeed + static_cast<uint64_t>(blockIndex) * kBlockSeedStep +
                                  static_cast<uint64_t>(c) * kBlockColStep);
            const double nrm0 = Norm2(q, n);
            // 与已有基正交（**含本块已接受的列** ⇒ 块内也正交）⇒ 残余即正交余量
            const int32_t last = m + accepted - 1;
            if (last >= 0) {
                for (int32_t p = 0; p < passes; ++p) {
                    OrthoPass(q, self->basis, static_cast<int32_t>(n), n, 0, last);
                }
            }
            const double nrm = Norm2(q, n);
            if (nrm <= kRestartFloor * nrm0) {
                continue;  // 正交余量消失 ⇒ 该方向已被已有基张满（空间接近耗尽）
            }
            if (nrm < kOrthoKeepRatio * nrm0) {
                ++reorthCount;  // 正交性确实在丢（报告里的诊断量）
            }
            const double inv = 1.0 / nrm;
            for (int64_t t = 0; t < n; ++t) {
                q[t] *= inv;
            }
            ++accepted;
        }
        if (accepted == 0) {
            break;  // 起不出新块 ⇒ 空间已耗尽 ⇒ 收工
        }
        m += accepted;
        curStart = m - accepted;
        curCount = accepted;

        // ── 2. 块 Krylov 展开：V_{j+1} = orth(A·V_j) ──
        while (m < mCap) {
            // 候选列：A·（当前块）
            for (int32_t c = 0; c < curCount; ++c) {
                const double* v = self->basis + static_cast<int64_t>(n) * (curStart + c);
                double* w = self->blk + static_cast<int64_t>(n) * c;
                for (int64_t t = 0; t < n; ++t) {
                    w[t] = 0.0;
                }
                SpMvSym(rowPtr, colIdx, val, n, v, w);
            }
            int32_t newCols = 0;
            for (int32_t c = 0; c < curCount && m < mCap; ++c) {
                double* w = self->blk + static_cast<int64_t>(n) * c;
                const double nrm0 = Norm2(w, n);
                const int32_t last = m - 1;
                if (last >= 0) {
                    for (int32_t p = 0; p < passes; ++p) {
                        OrthoPass(w, self->basis, static_cast<int32_t>(n), n, 0, last);
                    }
                }
                const double nrm = Norm2(w, n);
                if (nrm <= kBreakdownRel * nrm0) {
                    continue;  // 该列落在已有基张成的空间里 ⇒ 块 Krylov 空间饱和
                }
                if (nrm < kOrthoKeepRatio * nrm0) {
                    ++reorthCount;
                }
                const double inv = 1.0 / nrm;
                double* q = self->basis + static_cast<int64_t>(n) * m;
                for (int64_t t = 0; t < n; ++t) {
                    q[t] = w[t] * inv;
                }
                ++m;
                ++newCols;
            }
            if (newCols == 0) {
                break;  // 饱和 ⇒ 退出展开，准备重启（换种子起块）
            }
            curStart = m - newCols;
            curCount = newCols;
        }
        ++blockIndex;
    }
    *mTotal = m;
    *reorth = reorthCount;
    return XF_OK;
}

/// 块 Lanczos 求解路径：块 Krylov 基 → **同一套** Rayleigh–Ritz → 同一套收尾
///
/// @return XF_OK；未达容差返回 `XF_LINALG_NO_CONVERGE`
///
/// @note **与单向量路径共用三套机制**（本项的硬约束）：
///   ① 正交化：`OrthoPass`（MGS）+ `RayleighRitz` 里的 `OrthonormalizeBasis`；
///   ② Rayleigh–Ritz：`RayleighRitz`（显式投影 → Householder 三对角化 → 隐式
///      位移 QL）——**块三对角不需要另写一份 QL**：块 Lanczos 递推的块三对角 T
///      与显式投影 H 在精确算术下**同谱**，而本层走显式投影 ⇒ H 经 Householder
///      抹平成三对角 ⇒ **同一套隐式位移 QL 直接可解**（另写块 QL 等于本层出现
///      「第二份谱求解器」，两者的谱语义会各自漂移）；
///   ③ 选谱/回代/残差/报告：`FinalizeRitz`（与单向量路径逐字相同）。
/// @note **块路径不需要 Lanczos 递推系数**（α、β、块三对角元的 T）：显式投影把
///   它们全部替代掉了 ⇒ 本路径**不分配** `alpha` / `beta` 缓冲。
XfStatus SolveBlockLanczos(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                           const double* val, int64_t n)
{
    const XfEigenOpts& o = self->opts;

    const double tol = (o.tol > 0.0) ? o.tol : kDefaultTol;

    // ── Krylov 维数**预算上限**（裁定 116：与单向量路径**同一口径**）──
    //
    // ⚠ **旧口径**（本段被替换掉的写法）：`mCap = min(max(2·howMany, howMany+8),
    //   maxIter, n)` ⇒ `howMany` 同时扮演「要几阶」与「子空间多大」两个角色 ⇒
    //   块路径与向量路径**各自**把宿主的真实需要放大 50 倍（实测 k=24、howMany=6
    //   ⇒ mCap=14 ⇒ 前 6 阶相对误差 5.322535e+01）。
    // **新口径**：预算上限**只**由 `maxIter` 与 `n` 定（二者仍是**硬上限**，不变），
    //   `howMany` **只决定何时可以停**（收敛驱动停止 ⇒ 见下面的阶段循环）。
    int64_t mHard = (o.maxIter > 0) ? static_cast<int64_t>(o.maxIter) : kDefaultMaxIter;
    if (mHard > n) {
        mHard = n;
    }
    if (mHard < 1) {
        return XF_BAD_PARAM;
    }

    // ── 与阶段规模**无关**的缓冲（只分配一次）──
    double* work = nullptr;
    double* scratch = nullptr;
    double* trialPrev = nullptr;
    double* trialCur = nullptr;
    const int64_t trialCap = (static_cast<int64_t>(o.howMany) < mHard)
                                 ? static_cast<int64_t>(o.howMany) : mHard;
    XfStatus st = AllocDoubles(self->arena, n, &work);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, n, &scratch);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, trialCap, &trialPrev);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, trialCap, &trialCur);
    if (st != XF_OK) {
        return st;
    }
    self->work = work;

    // ── 按需增长 + 收敛驱动停止（**与单向量路径同一口径**）──
    //
    // ⚠ **两条路径必须同批改**（裁定 116）：否则同一族出现两套语义（最坏的公共面
    //   形态）⇒ 预算口径、增长方式、停止判据、试算口径**逐条相同**。
    int64_t mStage = (mHard < kInitialStage) ? mHard : kInitialStage;
    bool haveStage = false;    // 是否已有一次成功的阶段
    int32_t prevCount = 0;     // 上一阶段选中的个数（稳定判据用）
    StageWorkspace committed;  // 最后一次成功阶段的工作区
    int32_t okTotal = 0;       // 最后一次成功阶段的基列数
    int32_t okCap = 0;         // 最后一次成功阶段的子空间上限
    int32_t okReorth = 0;      // 最后一次成功阶段的重正交次数
    int32_t mTotal = 0;        // 本阶段生成的块 Krylov 基列数
    int32_t reorthCount = 0;   // 本阶段的重正交次数

    for (;;) {
        const int32_t mCap = static_cast<int32_t>(mStage);
        // ── 块宽（显式值优先，否则自动 b = max(8, ceil(howMany/8))）──
        // ⚠ **块宽随阶段变**：`ResolveBlockSize` 会把块宽夹到 `mCap` ⇒ 每阶段重算。
        const int32_t b = ResolveBlockSize(o, n, mCap);

        // ── 阶段工作区（**全部成功才挂到 state**）──
        StageWorkspace ws;
        st = AllocStageWorkspace(self->arena, n, mCap, b, &ws);
        if (st != XF_OK) {
            if (!haveStage) {
                return st;  // 连第一阶段都装不下 ⇒ 如实报（XF_OOM）
            }
            break;          // 增长阶段装不下 ⇒ 交付上一次成功阶段的结果
        }
        CommitStageWorkspace(self, ws, n, mCap);

        // ── 正交化遍数：NONE 档 1 遍；FULL/PART 档 2 遍（CGS2）──
        //
        // ⚠ **PART（选择性重正交）在块路径上不适用**：块 Krylov 递推要求新块与
        //   **全部**已有块正交（否则投影矩阵不再是块三对角）⇒ PART 按 FULL 处理。
        const ReorthMode mode = ResolveReorth(o.reorth, mCap);
        const int32_t passes = (mode == kReorthNone) ? 1 : 2;

        // ── 本阶段的块 Krylov 基 ──
        st = BuildBlockBasis(self, rowPtr, colIdx, val, n, b, mCap, passes, &mTotal,
                              &reorthCount);
        if (st != XF_OK) {
            if (!haveStage) {
                return st;
            }
            CommitStageWorkspace(self, committed, n, okCap);
            break;
        }
        if (mTotal < 1) {
            if (!haveStage) {
                return XF_LINALG_NO_CONVERGE;
            }
            CommitStageWorkspace(self, committed, n, okCap);
            break;  // 本阶段没生成出基 ⇒ 交付上一次成功阶段的结果
        }

        // ── Rayleigh–Ritz（**与单向量路径同一套**）──
        st = RayleighRitz(self, rowPtr, colIdx, val, n, mTotal, mCap);
        if (st != XF_OK) {
            if (!haveStage) {
                return st;
            }
            CommitStageWorkspace(self, committed, n, okCap);
            break;
        }

        // ── 试算：停止判据（**只判「够不够」，不写结果缓冲**）──
        int32_t nVals = 0;
        const bool satisfied = TrialSatisfied(self, rowPtr, colIdx, val, n, mTotal, mCap, tol,
                                              self->pick, scratch, work, trialCur, &nVals);
        const bool stable = haveStage && PicksStable(trialPrev, prevCount, trialCur, nVals, tol);

        // ── 判停 ──
        if (mStage >= mHard) {
            committed = ws;
            okTotal = mTotal;
            okCap = mCap;
            okReorth = reorthCount;
            break;
        }
        if (satisfied && stable) {
            committed = ws;
            okTotal = mTotal;
            okCap = mCap;
            okReorth = reorthCount;
            break;
        }

        // ── 增长：把本阶段的取值留作下一阶段的「稳定判据」基线 ──
        for (int32_t i2 = 0; i2 < nVals; ++i2) {
            trialPrev[i2] = trialCur[i2];
        }
        prevCount = nVals;
        committed = ws;
        okTotal = mTotal;
        okCap = mCap;
        okReorth = reorthCount;
        haveStage = true;
        mStage = (2 * mStage < mHard) ? (2 * mStage) : mHard;
    }

    // ── 收尾（**与单向量路径同一套**）──
    return FinalizeRitz(self, rowPtr, colIdx, val, n, okTotal, okCap, self->pick, okReorth);
}

// ── 移位矩阵构造（A − σI）─────────────────────────────────────────────────
//
// ⚠ **为什么本层不持分解器**（`Eigen.h` 文件头 + `Sparse.h` 的 ADR-04-5）：移位求逆
//   必须与直解路径**共用同一套符号分解缓存与降级策略** ⇒ 本层只**构造**矩阵
//   （`XfEigen_BuildShifted`），分解由调用方经 `XfMat_Factorize` 做；挂接走
//   `XfEigen_AttachFactor`（**引用**，生命周期由调用方保证）。
//
// ⚠ **对称存储的算子口径**（`Csr.cpp` 的 `SpMVExpanded`）：声明为对称的矩阵**只存
//   下三角**，计算时按 `L = S_lower + S_lowerᵀ − diag(S_lower)` 展开；**存储的上三角
//   被静默忽略**（`Oper.h` 的 @warning）⇒ 构造移位矩阵时，对称源的**有效模式**只取
//   下三角（含对角），被忽略的上三角项**不继承**（继承它只会把垃圾带进新矩阵）。
//
// ⚠ **复移位为什么必须展开成全存储**：复移位时输出强制按**一般矩阵**建，而一般
//   矩阵**不做对称补全**（`symMode = 0`）⇒ 若沿用下三角存储，算子会退化成**三角阵**
//   （结果看着合理、物理上全错）⇒ 必须把下三角**镜像补全**成全存储。
//
// ⚠ **确定性**：全部遍历按下标升序、无哈希序、无 RNG；数值逐位拷贝 ⇒ 同一
//   (矩阵, σ) 两次构造**逐位相同**。

/// 目标行 r 的**自身项**写入（下三角项 + 对角 + [一般源的上三角项]）
///
/// @param[in]  srcRowPtr 源行指针
/// @param[in]  srcColIdx 源列索引（行内严格升序）
/// @param[in]  srcVal    源数值
/// @param[in]  r         目标行号
/// @param[in]  sigmaRe   移位实部（对角减去它）
/// @param[in]  keepAbove true = 保留源的上三角项（一般源）；false = 丢弃（对称源）
/// @param[in]  base      目标行 r 的起始下标
/// @param[out] dstCol    目标列索引（可为 nullptr ⇒ 只填数值）
/// @param[out] dstVal    目标数值（可为 nullptr ⇒ 只填列索引）
/// @return 写入的项数
///
/// @note **对角必有**：源里没有对角项时（该元素结构性为 0）补一个 −σ。
/// @note 行内列号升序由「下三角（< r）→ 对角（= r）→ 上三角（> r）」的写入序保证。
int64_t WriteShiftSelfRow(const int64_t* srcRowPtr, const int32_t* srcColIdx, const double* srcVal,
                          int64_t r, double sigmaRe, bool keepAbove, int64_t base,
                          int32_t* dstCol, double* dstVal)
{
    int64_t w = 0;
    double diag = 0.0;
    bool hasDiag = false;
    const int64_t beg = srcRowPtr[r];
    const int64_t end = srcRowPtr[r + 1];
    for (int64_t k = beg; k < end; ++k) {
        const int64_t c = srcColIdx[k];
        if (c < r) {
            if (dstCol != nullptr) {
                dstCol[base + w] = srcColIdx[k];
            }
            if (dstVal != nullptr) {
                dstVal[base + w] = srcVal[k];
            }
            ++w;
        } else if (c == r) {
            diag = srcVal[k];
            hasDiag = true;
        }
    }
    if (dstCol != nullptr) {
        dstCol[base + w] = static_cast<int32_t>(r);
    }
    if (dstVal != nullptr) {
        dstVal[base + w] = hasDiag ? (diag - sigmaRe) : (-sigmaRe);
    }
    ++w;
    if (keepAbove) {
        for (int64_t k = beg; k < end; ++k) {
            const int64_t c = srcColIdx[k];
            if (c > r) {
                if (dstCol != nullptr) {
                    dstCol[base + w] = srcColIdx[k];
                }
                if (dstVal != nullptr) {
                    dstVal[base + w] = srcVal[k];
                }
                ++w;
            }
        }
    }
    return w;
}

/// 镜像项写入（仅「对称源 → 全存储目标」时需要）
///
/// 源的下三角项 (s,c)（c<s）在目标里补出镜像项 (c,s) ⇒ 全存储目标才与源算子等价。
/// 按 s 升序遍历 ⇒ 每行收到的镜像列号天然升序（行内升序不变量成立）。
///
/// @param[in]  cursor 每行的写入游标（调用方初始化为该行镜像区的起点）
void WriteShiftMirrors(const int64_t* srcRowPtr, const int32_t* srcColIdx, const double* srcVal,
                       int64_t n, int64_t* cursor, int32_t* dstCol, double* dstVal)
{
    for (int64_t s = 0; s < n; ++s) {
        const int64_t beg = srcRowPtr[s];
        const int64_t end = srcRowPtr[s + 1];
        for (int64_t k = beg; k < end; ++k) {
            const int64_t c = srcColIdx[k];
            if (c < s) {
                const int64_t pos = cursor[c];
                if (dstCol != nullptr) {
                    dstCol[pos] = static_cast<int32_t>(s);
                }
                if (dstVal != nullptr) {
                    dstVal[pos] = srcVal[k];
                }
                cursor[c] = pos + 1;
            }
        }
    }
}

/// 填充移位目标矩阵的**列索引**或**数值**（二者顺序一一对应 ⇒ 同一套遍历）
///
/// @param[in]  dstCol 目标列索引（nullptr ⇒ 只填数值）
/// @param[in]  dstVal 目标数值（nullptr ⇒ 只填列索引）
///
/// @note 镜像游标**每次填充前复位** ⇒ 列索引与数值两次填充落在同一批位置。
void FillShiftEntries(const int64_t* srcRowPtr, const int32_t* srcColIdx, const double* srcVal,
                      int64_t n, double sigmaRe, bool keepAbove, bool expand,
                      const int64_t* tgtRowPtr, const int64_t* selfCnt, int64_t* cursor,
                      int32_t* dstCol, double* dstVal)
{
    for (int64_t r = 0; r < n; ++r) {
        WriteShiftSelfRow(srcRowPtr, srcColIdx, srcVal, r, sigmaRe, keepAbove, tgtRowPtr[r],
                          dstCol, dstVal);
    }
    if (!expand) {
        return;
    }
    for (int64_t r = 0; r < n; ++r) {
        cursor[r] = tgtRowPtr[r] + selfCnt[r];
    }
    WriteShiftMirrors(srcRowPtr, srcColIdx, srcVal, n, cursor, dstCol, dstVal);
}

/// 构造 A − σI（**只构造、不分解**）：产出普通 `XfMat`，随 `arena` 释放
///
/// @param[in]  arena        作用域 Arena（矩阵随它整体释放 ⇒ 步级 Arena）
/// @param[in]  mat          源矩阵句柄（模式与数值须已就绪）
/// @param[in]  sigmaRe      移位实部
/// @param[in]  complexShift true = 复移位（σ 虚部非 0）⇒ 输出强制按一般矩阵建
/// @param[out] out          出参移位矩阵（**失败不写出参**）
/// @return XF_OK；参数非法返回 XF_BAD_PARAM；分配失败返回 XF_OOM
///
/// @note **复移位的实算子语义**：`XfMat` 只能存**实**数值（`valueKind` ∈
///   {F64,F32,I32}），而复数移位的虚部是「σ 虚部 × 单位阵」——一个**纯对角**的虚项。
///   实算术下的复移位反迭代正是靠「分解 A − σRe·I，虚部由 2×2 块方程显式承担」
///   实现 ⇒ **本入口交出的就是那个实矩阵**（虚部不入矩阵），调用方据此组 2×2 块。
///   头注「复数的 (A−σI) 仍是实矩阵」即指此：矩阵仍是实阵，只是对称性假设失效。
///
/// @note **奇异不在本入口判定**：σ 落在谱附近时 A − σI 病态甚至奇异，**奇异是合法
///   结果**，由下游 `XfMat_Factorize` 报 `XF_LINALG_SINGULAR`（头注明文）⇒ 本入口
///   提前判奇异属越权（把「合法的坏 σ」变成「入口的错」）。
XfStatus BuildShiftedMatrix(XfArena* arena, XfMat mat, double sigmaRe, bool complexShift,
                             XfMat* out)
{
    // ── 1. 源矩阵的模式与数值（层内接缝；声明来自私有头，不本地重复）──
    const int64_t* srcRowPtr = nullptr;
    const int32_t* srcColIdx = nullptr;
    int64_t n = 0;
    int64_t srcNnz = 0;
    int32_t srcSym = XF_MAT_GENERAL;
    int32_t srcValueKind = XF_VALUE_F64;
    XfStatus st = XfCsr_PatternView(mat, &srcRowPtr, &srcColIdx, &n, &srcNnz, &srcSym,
                                     &srcValueKind);
    if (st != XF_OK) {
        return st;   // 悬空句柄 ⇒ XF_STALE_HANDLE（原样透传，不改写成 BAD_PARAM）
    }
    if (n <= 0 || srcRowPtr == nullptr || srcColIdx == nullptr) {
        return XF_BAD_PARAM;
    }
    if (srcValueKind != XF_VALUE_F64) {
        return XF_BAD_PARAM;   // 本层只处理 F64 数值
    }
    if (srcSym != XF_MAT_SYMMETRIC && srcSym != XF_MAT_GENERAL) {
        // SKEW / INDICATED 的存储约定（反对称补全 / 值恒 1）与本入口的两种布局都
        // 不同构 ⇒ 拒绝（不猜约定：猜错会得到「看起来合理但完全错误」的算子）。
        return XF_BAD_PARAM;
    }
    const void* rawVal = nullptr;
    st = XfCsr_ValueView(mat, &rawVal, nullptr);
    if (st != XF_OK) {
        return st;
    }
    const double* srcVal = static_cast<const double*>(rawVal);
    if (srcVal == nullptr) {
        return XF_BAD_PARAM;
    }

    const bool srcSymmetric = (srcSym == XF_MAT_SYMMETRIC);
    // ⚠ **对称性继承规则**（头注明文）：实移位且源声明为对称 ⇒ 继承对称声明；
    //   复移位 ⇒ 强制一般矩阵（LDLᵀ 会给出错误的对称假设）。
    const bool outSymmetric = (!complexShift && srcSymmetric);
    // 一般矩阵不做对称补全 ⇒ 对称源转一般时必须**展开成全存储**（见文件头注释）。
    const bool keepAbove = !srcSymmetric;                // 一般源保留上三角；对称源的上三角被忽略
    const bool expand = (!outSymmetric && srcSymmetric);  // 对称源 → 全存储（补镜像项）

    // ── 2. 计数：目标行 r = 下三角项 + 对角（必有）+ [一般源的上三角项] + 镜像项 ──
    int64_t* tgtRowPtr = nullptr;
    st = AllocInt64(arena, n + 1, &tgtRowPtr);
    if (st != XF_OK) {
        return st;
    }
    int64_t* selfCnt = nullptr;
    st = AllocInt64(arena, n, &selfCnt);
    if (st != XF_OK) {
        return st;
    }
    int64_t* mirrorCnt = nullptr;
    if (expand) {
        st = AllocInt64(arena, n, &mirrorCnt);
        if (st != XF_OK) {
            return st;
        }
    }
    int64_t* cursor = nullptr;
    if (expand) {
        st = AllocInt64(arena, n, &cursor);
        if (st != XF_OK) {
            return st;
        }
    }

    tgtRowPtr[0] = 0;
    for (int64_t r = 0; r < n; ++r) {
        const int64_t beg = srcRowPtr[r];
        const int64_t end = srcRowPtr[r + 1];
        int64_t below = 0;
        int64_t above = 0;
        for (int64_t k = beg; k < end; ++k) {
            const int64_t c = srcColIdx[k];
            if (k > beg && c <= srcColIdx[k - 1]) {
                return XF_BAD_PARAM;   // 行内列号非严格升序 ⇒ 模式不合法
            }
            if (c < r) {
                ++below;
                if (expand) {
                    ++mirrorCnt[c];   // 源的下三角项 (r,c) ⇒ 目标补镜像项 (c,r)
                }
            } else if (c > r) {
                ++above;
            }
        }
        selfCnt[r] = below + 1 + (keepAbove ? above : 0);
    }
    for (int64_t r = 0; r < n; ++r) {
        tgtRowPtr[r + 1] = tgtRowPtr[r] + selfCnt[r] + (expand ? mirrorCnt[r] : 0);
    }
    const int64_t tgtNnz = tgtRowPtr[n];

    int32_t* tgtColIdx = nullptr;
    st = AllocInt32(arena, tgtNnz, &tgtColIdx);
    if (st != XF_OK) {
        return st;
    }

    // ── 3. 目标列索引（数值随后按同一顺序填 ⇒ 二者逐项对应）──
    FillShiftEntries(srcRowPtr, srcColIdx, srcVal, n, sigmaRe, keepAbove, expand, tgtRowPtr,
                     selfCnt, cursor, tgtColIdx, nullptr);

    // ── 4. 建模式（行→域归属沿用源矩阵：调用方的域分解对移位矩阵同样有效）──
    int64_t srcDomains = 1;
    st = XfCsr_DomainNums(mat, &srcDomains);
    if (st != XF_OK) {
        return st;
    }
    if (srcDomains < 1) {
        srcDomains = 1;
    }
    int32_t* rowOwner = nullptr;
    if (srcDomains > 1) {
        st = AllocInt32(arena, n, &rowOwner);
        if (st != XF_OK) {
            return st;
        }
        for (int64_t r = 0; r < n; ++r) {
            int32_t dom = 0;
            st = XfCsr_RowOwnerOf(mat, r, &dom);
            if (st != XF_OK) {
                return st;
            }
            rowOwner[r] = dom;
        }
    }
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = outSymmetric ? XF_MAT_SYMMETRIC : XF_MAT_GENERAL;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = n;
    desc.rowPtrNums = n + 1;
    desc.colIdxNums = tgtNnz;
    desc.rowPtr = tgtRowPtr;
    desc.colIdx = tgtColIdx;
    desc.domainNums = srcDomains;
    desc.rowOwner = rowOwner;
    XfMat built = XF_HANDLE_NULL;
    st = XfMat_CreatePattern(arena, &desc, &built);
    if (st != XF_OK) {
        return st;   // ⚠ 除 XF_OVERFLOW 外不出参：*out 保持调用方原值
    }

    // ── 5. 数值（与列索引同序 ⇒ 逐项对应；−σ 只落对角）──
    void* rawOut = nullptr;
    st = XfMat_Data(built, &rawOut);
    if (st != XF_OK) {
        return st;
    }
    double* tgtVal = static_cast<double*>(rawOut);
    if (tgtVal == nullptr) {
        return XF_BAD_PARAM;
    }
    FillShiftEntries(srcRowPtr, srcColIdx, srcVal, n, sigmaRe, keepAbove, expand, tgtRowPtr,
                     selfCnt, cursor, nullptr, tgtVal);

    // ── 6. 装配（两遍装配契约的第二遍：模式已定，只提交数值）──
    st = XfMat_Assemble(built, 0);
    if (st != XF_OK) {
        return st;
    }
    *out = built;
    return XF_OK;
}

// ── 非对称四族（W35 批次）⇒ 层内接缝 `EigenAsym.cpp` ─────────────────────────

/// 已落地的**非对称**族？（W35 批次：LOBPCG / Arnoldi / Krylov–Schur / 移位反迭代）
///
/// @note 这四族的**谱语义各不相同**（LOBPCG 只吃对称算子、Arnoldi 与 Krylov–Schur
///   吃一般矩阵、移位反迭代吃**调用方已分解**的移位矩阵）⇒ **不合并、不互相
///   代跑**（拿到对称 Lanczos 的结果却以为拿到了非对称结果，比直接报错难查）。
bool IsAsymKind(XfEigenKind kind)
{
    return (kind == XF_EIGEN_LOBPCG) || (kind == XF_EIGEN_ARNOLDI) ||
           (kind == XF_EIGEN_INVERSE_ITER) || (kind == XF_EIGEN_KRYLOV_SCHUR);
}

/// 非对称四族的求解 ⇒ 转交层内接缝 `XfEigenAsym_Solve`（定义于 `EigenAsym.cpp`）
///
/// @param[in,out] self  求解器状态（结果写回 `modes` / `vecs` / `imag` / `count`
///                      / `n` / `report`）
/// @param[in]     a     问题矩阵
/// @param[in]     mass  质量/内积矩阵（**可空** = 标准特征问题）
/// @return XF_OK；参数非法 XF_BAD_PARAM；未收敛 XF_LINALG_NO_CONVERGE
///         （**已收敛的那部分仍交付**）；其余码见 `EigenAsym.h` 的接缝契约。
///
/// @note **为什么结果缓冲能直接交出去**：接缝的契约是「**结果缓冲由调用方给**」
///   （`EigenAsym.h`）⇒ 本层把状态对象里**本来就有的** `modes` / `vecs` /
///   `imag` 指针槽与 `count` / `n` / `report` 交出去即可 ⇒ **`XfEigenState`
///   无需扩任何字段**（内部结构与公共面都零变化 ⇒ ABI 零漂移）。
/// @note **失败不出参**：接缝在失败时**不写**这些出参（除 `XF_LINALG_NO_CONVERGE`
///   外一律不出参）⇒ 本层**只在接缝真的交付了结果**（`count >= 1`）时才置
///   `solved = true` ⇒ 与对称侧「一个都没收敛 ⇒ `Ask*` 返 `XF_BAD_PARAM`」的
///   语义**一致**（`FinalizeRitz` 的 `npick < 1` 早退同款）。
/// @note **对称侧逐位不变**：本函数只在 `kind` 属非对称四族时被调用 ⇒ 对称两族
///   的代码路径与数值**一行未动**。
XfStatus SolveAsymPath(XfEigenState* self, XfMat a, XfMat mass)
{
    if (a == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    if (mass != XF_HANDLE_NULL) {
        // 广义问题需要 B 的分解，本层当前没有这条路径 ⇒ 明确拒答（**不**退化成
        // 标准问题：那会给出错误的特征值）。与对称侧同一口径。
        return XF_NOT_IMPLEMENTED;
    }
    // 移位矩阵**只有**移位反迭代用得到 ⇒ 其余 kind 传 `XF_HANDLE_NULL`
    // （接缝按 kind 自己判是否需要它 ⇒ 传错不会被消费）。
    const XfMat shifted =
        (self->kind == XF_EIGEN_INVERSE_ITER) ? self->shiftedMat : XF_HANDLE_NULL;
    const XfStatus st = XfEigenAsym_Solve(self->arena, a, &self->opts, shifted, &self->modes,
                                          &self->vecs, &self->imag, &self->count, &self->n,
                                          &self->report);
    if (st != XF_OK && st != XF_LINALG_NO_CONVERGE) {
        return st;   // 失败不出参（接缝已保证不写）
    }
    if (self->count >= 1) {
        self->solved = true;   // 「已算出的那部分」可读（与对称侧同语义）
    }
    return st;
}

}  // namespace

extern "C" {

XfStatus XfEigen_Create(XfArena* arena, const XfEigenOpts* opts, XfEigen* eigen)
{
    if (arena == nullptr || opts == nullptr || eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfEigenOpts))) {
        return XF_BAD_PARAM;
    }
    // kind 的**合法性**（枚举越界）与**实现状态**是两件事，分开判
    switch (opts->kind) {
        case XF_EIGEN_NONE:
        case XF_EIGEN_LANCZOS_SYM:
        case XF_EIGEN_BLOCK_LANCZOS:
        case XF_EIGEN_LOBPCG:
        case XF_EIGEN_ARNOLDI:
        case XF_EIGEN_INVERSE_ITER:
        case XF_EIGEN_KRYLOV_SCHUR:
            break;
        default:
            return XF_BAD_PARAM;
    }
    // 契约明文：kind 为 NONE ⇒ 报错（**不得**静默返回 0 阶）
    if (opts->kind == XF_EIGEN_NONE) {
        return XF_BAD_PARAM;
    }
    // 已落地的算法族：**绝不**静默退回 Lanczos（各族要的谱语义不同，拿到对称
    // Lanczos 的结果却以为拿到了块/非对称结果，比直接报错难查）
    //
    // ⚠ **对称两族**（rev7）：对称 Lanczos（`XF_EIGEN_LANCZOS_SYM`）与**块**
    //   Lanczos（`XF_EIGEN_BLOCK_LANCZOS`）⇒ 两条路径都在**本文件**内求解。
    // ⚠ **非对称四族**（W35 批次）：`XF_EIGEN_LOBPCG` / `XF_EIGEN_ARNOLDI` /
    //   `XF_EIGEN_KRYLOV_SCHUR` / `XF_EIGEN_INVERSE_ITER` ⇒ 交给**层内接缝**
    //   `EigenAsym.cpp` 的 `XfEigenAsym_Solve`（**公共面零变化** ⇒ ABI 零漂移）。
    //   四族仍然**各自一个 kind**：LOBPCG 只吃对称算子、Arnoldi 与 Krylov–Schur
    //   吃一般矩阵、移位反迭代吃**调用方已分解**的移位矩阵 ⇒ 不合并、不代跑。
    switch (opts->kind) {
        case XF_EIGEN_LANCZOS_SYM:
        case XF_EIGEN_BLOCK_LANCZOS:
        case XF_EIGEN_LOBPCG:
        case XF_EIGEN_ARNOLDI:
        case XF_EIGEN_INVERSE_ITER:
        case XF_EIGEN_KRYLOV_SCHUR:
            break;
        default:
            return XF_NOT_IMPLEMENTED;   // 未落地的族：明确拒绝（**不**静默代跑）
    }
    if (opts->kind == XF_EIGEN_BLOCK_LANCZOS && opts->blockSize < 0) {
        return XF_BAD_PARAM;  // 块宽非法（负数）；0 = 自动，> 0 = 显式块宽
    }
    if (opts->howMany <= 0) {
        return XF_BAD_PARAM;
    }
    if (opts->maxIter < 0) {
        return XF_BAD_PARAM;
    }
    switch (opts->which) {
        case XF_EIGEN_WHICH_SMALL:
        case XF_EIGEN_WHICH_LARGE:
        case XF_EIGEN_WHICH_ALL:
            break;
        default:
            return XF_BAD_PARAM;
    }
    if (opts->which == XF_EIGEN_WHICH_ALL) {
        if (opts->reLo > opts->reHi) {
            return XF_BAD_PARAM;
        }
        if (opts->imLo > 0.0 || opts->imHi < 0.0) {
            return XF_BAD_PARAM;
        }
    }
    if (opts->reorth != XF_EIGEN_REORTH_NONE && opts->reorth != XF_EIGEN_REORTH_FULL &&
        opts->reorth != XF_EIGEN_REORTH_PART) {
        return XF_BAD_PARAM;
    }
    // 分配求解器（随 Arena 整体释放）
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, sizeof(XfEigenState), &p);
    if (st != XF_OK) {
        return st;
    }
    XfEigenState* self = static_cast<XfEigenState*>(p);
    self->arena = arena;
    self->opts = *opts;
    self->kind = opts->kind;
    if (self->opts.tol <= 0.0) {
        self->opts.tol = kDefaultTol;
    }
    // ⚠ **契约形态**：`XfEigen` 在公共头里是**不完整类型**（`typedef struct
    //   XfEigen XfEigen;`），调用方**无法声明该类型的对象**——故出参只能是
    //   一个**指针槽**（与 Ordering 的 OrdSlot 同款做法，见
    //   tests/Unit/Linalg/TestSparse.cpp）。本层据此把内部状态对象的地址
    //   写入调用方的 8 字节槽，调用方按指针读回（`Solve`/`Ask*` 收的正是
    //   这个指针）。**失败路径不碰该槽** ⇒ 调用方能区分"没建成"与"建成了"。
    void** slot = reinterpret_cast<void**>(eigen);
    *slot = static_cast<void*>(self);
    return XF_OK;
}

XfStatus XfEigen_BuildShifted(XfArena* arena, XfMat mat, XfScalar sigmaRe, XfScalar sigmaIm,
                              XfMat* shifted)
{
    if (arena == nullptr || mat == XF_HANDLE_NULL || shifted == nullptr) {
        return XF_BAD_PARAM;
    }
    const double sr = static_cast<double>(sigmaRe);
    const double si = static_cast<double>(sigmaIm);
    if (!std::isfinite(sr) || !std::isfinite(si)) {
        return XF_BAD_PARAM;   // σ 非法（非有限）：调用方的错，不是数值结果
    }
    // ⚠ **不提前判奇异**：σ 落在谱附近时 A − σI 奇异是**合法结果**（头注明文），
    //   由下游 `XfMat_Factorize` 报 `XF_LINALG_SINGULAR` ⇒ 本入口提前判奇异属越权。
    return BuildShiftedMatrix(arena, mat, sr, (si != 0.0), shifted);
}

XfStatus XfEigen_AttachFactor(const XfEigen* eigen, XfMat shifted)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    XfEigenState* self = reinterpret_cast<XfEigenState*>(const_cast<XfEigen*>(eigen));
    if (self->opts.shiftInvert == 0) {
        return XF_BAD_PARAM;  // 契约明文：shiftInvert == 0 ⇒ 参数错误
    }
    if (shifted == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    int64_t order = 0;
    const XfStatus st =
        XfCsr_PatternView(shifted, nullptr, nullptr, &order, nullptr, nullptr, nullptr);
    if (st != XF_OK) {
        return st;   // 悬空句柄 ⇒ XF_STALE_HANDLE
    }
    if (order <= 0) {
        return XF_BAD_PARAM;
    }
    // ⚠ **阶数须匹配**：与已知的问题阶数（解过一次 ⇒ `self->n`）或已挂接的阶数
    //   比对。**尚未求解时**（`self->n == 0`）问题阶数尚不可知 ⇒ 挂接放行，阶数
    //   不符改由 `XfEigen_Solve` 入口拦（那里才知道问题矩阵的阶数）——两处合起来
    //   才覆盖「先挂接后求解」与「先求解后挂接」两种调用顺序。
    const int64_t ref = (self->n > 0) ? self->n : self->shiftedOrder;
    if (ref > 0 && order != ref) {
        return XF_BAD_PARAM;
    }
    // 挂接（**引用**：不复制、不持有；矩阵的分解有效期由调用方保证）
    self->shiftedMat = shifted;
    self->shiftedOrder = order;
    return XF_OK;
}

XfStatus XfEigen_Solve(XfMat a, XfMat mass, const XfEigen* eigen)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    XfEigenState* self = reinterpret_cast<XfEigenState*>(const_cast<XfEigen*>(eigen));
    // 防御：未实现的 kind 绝不在此处静默退回 Lanczos
    //
    // ⚠ **W35**：四个非对称 kind 已落地 ⇒ 转交**层内接缝** `EigenAsym.cpp`
    //   （`XfEigenAsym_Solve`）⇒ **不**进入对称侧的求解路径 ⇒ 对称侧的代码
    //   路径与数值**逐位不变**（对称侧的两族在本分支之后原样流动）。
    if (self->kind != XF_EIGEN_LANCZOS_SYM && self->kind != XF_EIGEN_BLOCK_LANCZOS) {
        if (!IsAsymKind(self->kind)) {
            return XF_NOT_IMPLEMENTED;   // 未落地的族（`Create` 已拒，此处是第二道闸）
        }
        return SolveAsymPath(self, a, mass);
    }
    if (a == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    if (mass != XF_HANDLE_NULL) {
        // 广义问题需要 B 的分解（`XfMat_Factorize`），Sparse 层未落地前无法
        // 正确求解；**不得**退化成标准问题（那会给出错误的特征值）。
        return XF_NOT_IMPLEMENTED;
    }
    // 取模式视图与数值段
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XfStatus st = XfCsr_PatternView(a, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind);
    if (st != XF_OK) {
        return st;
    }
    void* raw = nullptr;
    st = XfMat_Data(a, &raw);
    if (st != XF_OK) {
        return st;
    }
    if (n <= 0 || rowPtr == nullptr || colIdx == nullptr || raw == nullptr) {
        return XF_BAD_PARAM;
    }
    // ⚠ **移位矩阵的阶数须与问题矩阵一致**（`XfEigen_AttachFactor` 的契约）：
    //   「先挂接后求解」的调用顺序下，挂接时问题阶数尚不可知 ⇒ 这里补上那道检查
    //   （两处合起来才覆盖两种调用顺序）。
    if (self->shiftedOrder > 0 && self->shiftedOrder != n) {
        return XF_BAD_PARAM;
    }
    if (symmetry != XF_MAT_SYMMETRIC) {
        return XF_BAD_PARAM;  // 本路径只处理对称矩阵（非对称须走 Arnoldi 族）
    }
    if (valueKind != XF_VALUE_F64) {
        return XF_BAD_PARAM;  // 本层只处理 F64 数值
    }
    const double* val = static_cast<const double*>(raw);
    // 两条特征路径的**分派点**（其余环节共用同一套机制，见 `SolveBlockLanczos`）
    if (self->kind == XF_EIGEN_BLOCK_LANCZOS) {
        return SolveBlockLanczos(self, rowPtr, colIdx, val, n);
    }
    return SolveLanczos(self, rowPtr, colIdx, val, n);
}

XfStatus XfEigen_AskModes(const XfEigen* eigen, const XfEigenMode** modes, int32_t* count)
{
    if (eigen == nullptr || modes == nullptr || count == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;  // 尚未求解：无此结果（不是空数组）
    }
    *modes = self->modes;
    *count = self->count;
    return XF_OK;
}

XfStatus XfEigen_AskVectors(const XfEigen* eigen, const XfScalar** realVec,
                            const XfScalar** imagVec, int64_t* rows)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;
    }
    if (realVec != nullptr) {
        *realVec = self->vecs;
    }
    if (imagVec != nullptr) {
        *imagVec = self->imag;  // 实问题：虚部恒全 0
    }
    if (rows != nullptr) {
        *rows = self->n;
    }
    return XF_OK;
}

XfStatus XfEigen_AskReport(const XfEigen* eigen, XfEigenReport* report)
{
    if (eigen == nullptr || report == nullptr) {
        return XF_BAD_PARAM;
    }
    if (report->structSize != static_cast<int32_t>(sizeof(XfEigenReport))) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;
    }
    *report = self->report;
    return XF_OK;
}

}  // extern "C"
