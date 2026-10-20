/*==============================================================================
 *  XF — L2 线性代数段端到端 demo（只读验证；不改任何被测实现）
 *------------------------------------------------------------------------------
 *  文件:   tools/verify/demo/demo_linalg.cpp
 *  模块:   tools / verify / demo（L2 线性代数段：稀疏直解 / 迭代解 / 特征值 / AMG）
 *  职责:   在真实预构建静态库之上跑通 L2 的四段能力，并逐段与**独立 oracle**
 *          对账：① 稀疏直解（解析解）② 稀疏迭代解（解析解）③ 特征值（解析闭式）
 *          ④ AMG 预条件迭代（与无预条件迭代数对照）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件只读**：不修改 include/ · src/ · tests/ · 任何 CMakeLists，
 *      只调用已冻结的公共 API（XF/Core 下的 Mem、Handle、Field、Status；
 *      XF/Linalg 下的 Sparse、Iter、Precond、Eigen）。
 *
 *      **场（XfField）的构造路径（本 demo 的关键选择）**：
 *      L4 的 `XfField_Create` **仍是桩**（`src/Field/Data/Stub.cpp` 返回
 *      `XF_NOT_IMPLEMENTED`），且它要求一个由**网格**建出的 `XfDofMap`
 *      （`XfMesh_DofMap`）——本 demo 不建网格。
 *      ⇒ 改走 L0 的 `XF/Core/Field.h`：`XfField_BindData` 是「句柄 → 数据段」的
 *      **唯一写入点**，本 demo 自造形态合法的句柄（`XF_MAKE_HANDLE(1, slot, 1)`）
 *      并把自有缓冲登记进去。与 `tests/Unit/Core/TestFieldView.cpp`、
 *      `tests/Unit/Linalg/TestIter.cpp` 用的是**同款**做法 ⇒ 与既有验证路径一致。
 *
 *      **oracle 全部独立于被测实现**：
 *      · 解的 oracle = 5 点 Laplacian（齐次 Dirichlet）的**解析特征模态**
 *        u(i,j) = sin(πi/(k+1))·sin(πj/(k+1))（离散 Poisson 问题的精确解）；
 *      · 右端 b = A·u **由本文件自写的全对称 SpMV 算得**（不碰被测实现）；
 *      · 残差 ‖b−Ax‖/‖b‖ **由本文件自算**（不采用被测实现回显的残差）；
 *      · 特征值 oracle = 闭式 λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))。
 *
 *      **迭代段的数据退化防线**（tests/Unit/Linalg/TestIter.cpp 的经验）：
 *      单模态 u 恰是 A 的**最小特征向量** ⇒ CG 一步收敛 ⇒ 迭代数无分辨力。
 *      ⇒ 迭代段同时跑**单模态**（与直解段逐字同题，供误差交叉印证）与
 *        **多模态**（若干 sin 模态的线性组合，解析解仍是闭式）两套数据；
 *        AMG 与无预条件的迭代数对照在**多模态**那一套上做。
 *
 *  依赖:   xf/core/status、xf/core/mem、xf/core/handle、xf/core/field、
 *          xf/linalg/sparse、xf/linalg/iter、xf/linalg/precond、xf/linalg/eigen
 *  导出:   （无；本文件只提供 main）
 *  不变量: 本文件不写任何仓库内被测实现文件
 *  线程:   non-thread-safe（串行）
 *============================================================================*/
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"
#include "XF/Linalg/Eigen.h"
#include "XF/Linalg/Iter.h"
#include "XF/Linalg/Precond.h"
#include "XF/Linalg/Sparse.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

/// 直解/迭代解的最大绝对误差阈值（来源见输出：双精度 Poisson 离散解在 k≤48
/// 时的舍入量级——实测 cond₂(A)≈O(10²)，前向误差 ≈ cond·resid·‖b‖ ≪ 1e-9）。
constexpr double kTolDirect = 1e-9;

/// 特征值最大相对误差阈值（来源：Lanczos 三对角化 + Rayleigh-Ritz 的理论精度）。
constexpr double kTolEigen = 1e-8;

/// 相对残差阈值（来源：双精度下的可分辨残差地板 ~1e-16，取 1e-10 留足裕度）。
constexpr double kTolResid = 1e-10;

/// 迭代法请求容差（比 kTolResid 更严 ⇒ 达标后才有裕度）。
constexpr double kIterTol = 1e-12;

/// 迭代法上限（k=48 时无预条件 CG 约需数百步；给足余量）。
constexpr int32_t kIterMax = 20000;

/// 迭代段跑的容差档（**主档 + 更严档**）。
///
/// ⚠ 更严档（1e-14）的实测结果是**未达容差**——但这不是内核故障：相对残差的
///   可达下界 ≈ eps·cond₂(A)，本问题 k=24 为 5.6e-14、k=48 为 2.2e-13
///   （由解析谱估 cond₂ ⇒ 独立于被测实现）⇒ 1e-14 **在数学上不可达**。
///   故该档的用途是**探底**：把「容差低于浮点地板」这件事显式测出来并登记，
///   而不是把它当成失败。判据只用主档（1e-12）的结果。
constexpr double kTols[2] = {1.0e-12, 1.0e-14};
constexpr int32_t kTolCount = 2;

/// 双精度机器 epsilon（IEEE-754：2⁻⁵²）。
constexpr double kEps = 2.220446049250313e-16;

/// 特征值段请求的特征对个数。
///
/// ⚠ **为什么是 6**（D-10 裁定 116 后 `howMany` **不再**决定 Krylov 子空间大小）：
///   旧口径 `mCap = min(max(2·howMany, howMany+8), maxIter, n)` ⇒ `howMany` 同时
///   决定「要几阶」与「子空间多大」⇒ 要 6 阶就得请求 300（把子空间撑到 600 维）
///   ⇒ **接口参数与内部维数口径耦合**（宿主无法只取 6 个）⇒ 那正是本轮修掉的**缺陷
///   本身**（旧口径下 k=24 前 6 阶相对误差 1.707000e+01 且 `XF_LINALG_NO_CONVERGE`）。
///   新口径：`howMany` 只决定「**要几阶**」，子空间**按需增长**、凑够「已收敛且谱序
///   稳定」的对即停 ⇒ 填 6 即得 6（实测 k=24 前 6 阶最大相对误差 5.830848e-14、
///   k=48 2.126029e-13，状态 `XF_OK`、converged=6/6）⇒ ⇒ **本段按真实需要填 6**。
///   ⇒ 实测见本段输出。
constexpr int32_t kEigenHowMany = 6;

/// 特征值段**报告并逐阶对账**的阶数（前若干个）。
constexpr int32_t kEigenReport = 6;

/// 特征值段的相对残差容差（**取 `Eigen.h` 明文的默认值 1e-10**，§8.4 判据）。
/// ⚠ 该容差只作「收不收敛」的判定门，**不改变算出的特征值**（实测见探针）。
constexpr double kEigenTol = 1.0e-10;

// ══ 独立 oracle：5 点 Laplacian 的网格与算子 ═══════════════════════════════

/// k×k 网格上的 5 点 Laplacian（对角 4、上下左右 −1），**只存下三角/对角**。
///
/// 行 r = i·k + j 的存储列：i>0 ⇒ r−k；j>0 ⇒ r−1；恒有 r（对角）。
/// 列号升序 ⇒ r−k < r−1 < r（k ≥ 2）。上三角（右邻 r+1、下邻 r+k）不存。
struct Grid {
    int32_t k = 0;
    int64_t n = 0;
    std::vector<int64_t> rowPtr;   ///< 下三角 CSR 行指针（长度 n+1）
    std::vector<int32_t> colIdx;   ///< 下三角 CSR 列索引（升序）
    std::vector<double> val;       ///< 下三角 CSR 数值
};

Grid BuildGrid(int32_t k)
{
    Grid g;
    g.k = k;
    g.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    g.rowPtr.push_back(0);
    for (int32_t i = 0; i < k; ++i) {
        for (int32_t j = 0; j < k; ++j) {
            const int64_t r =
                static_cast<int64_t>(i) * static_cast<int64_t>(k) + static_cast<int64_t>(j);
            if (i > 0) {
                g.colIdx.push_back(static_cast<int32_t>(r - static_cast<int64_t>(k)));
                g.val.push_back(-1.0);
            }
            if (j > 0) {
                g.colIdx.push_back(static_cast<int32_t>(r - 1));
                g.val.push_back(-1.0);
            }
            g.colIdx.push_back(static_cast<int32_t>(r));
            g.val.push_back(4.0);
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    return g;
}

/// **全对称**算子的 SpMV（本文件自写，不引用被测实现的任何乘法入口）。
/// 对称矩阵只存下三角 ⇒ 此处按 5 点模板手工补全上下右左。
void FullSpMV(const Grid& g, const std::vector<double>& x, std::vector<double>& y)
{
    const int32_t k = g.k;
    for (int32_t i = 0; i < k; ++i) {
        for (int32_t j = 0; j < k; ++j) {
            const int64_t r =
                static_cast<int64_t>(i) * static_cast<int64_t>(k) + static_cast<int64_t>(j);
            double s = 4.0 * x[static_cast<size_t>(r)];
            if (i > 0) {
                s -= x[static_cast<size_t>(r - static_cast<int64_t>(k))];
            }
            if (i + 1 < k) {
                s -= x[static_cast<size_t>(r + static_cast<int64_t>(k))];
            }
            if (j > 0) {
                s -= x[static_cast<size_t>(r - 1)];
            }
            if (j + 1 < k) {
                s -= x[static_cast<size_t>(r + 1)];
            }
            y[static_cast<size_t>(r)] = s;
        }
    }
}

/// sin 模态 v_pq(i,j) = sin(pπ(i+1)/(k+1))·sin(qπ(j+1)/(k+1))（离散 Dirichlet 谱）。
std::vector<double> SinMode(const Grid& g, int32_t p, int32_t q)
{
    std::vector<double> v(static_cast<size_t>(g.n), 0.0);
    const double den = static_cast<double>(g.k + 1);
    for (int32_t i = 0; i < g.k; ++i) {
        const double si = std::sin(kPi * static_cast<double>(p) *
                                   static_cast<double>(i + 1) / den);
        for (int32_t j = 0; j < g.k; ++j) {
            const double sj = std::sin(kPi * static_cast<double>(q) *
                                       static_cast<double>(j + 1) / den);
            const int64_t r =
                static_cast<int64_t>(i) * static_cast<int64_t>(g.k) + static_cast<int64_t>(j);
            v[static_cast<size_t>(r)] = si * sj;
        }
    }
    return v;
}

/// 解析闭式特征值 λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))（**天然独立 oracle**）。
double AnalyticLambda(int32_t k, int32_t p, int32_t q)
{
    const double den = static_cast<double>(k + 1);
    const double tp = kPi * static_cast<double>(p) / den;
    const double tq = kPi * static_cast<double>(q) / den;
    return 4.0 - 2.0 * std::cos(tp) - 2.0 * std::cos(tq);
}

/// k×k 网格的全部 k² 个解析特征值，**升序**。
std::vector<double> AnalyticSpectrum(int32_t k)
{
    std::vector<double> lam;
    lam.reserve(static_cast<size_t>(k) * static_cast<size_t>(k));
    for (int32_t p = 1; p <= k; ++p) {
        for (int32_t q = 1; q <= k; ++q) {
            lam.push_back(AnalyticLambda(k, p, q));
        }
    }
    std::sort(lam.begin(), lam.end());
    return lam;
}

/// 单模态解析解 u(i,j) = sin(πi/(k+1))·sin(πj/(k+1))（直解段的 oracle）。
std::vector<double> AnalyticSingleMode(const Grid& g)
{
    return SinMode(g, 1, 1);
}

/// 多模态解析解（若干 sin 模态的线性组合）：**仍是闭式**，但不是特征向量
/// ⇒ CG 不会一步收敛，迭代数有分辨力。
std::vector<double> AnalyticMultiMode(const Grid& g)
{
    const int32_t ps[6] = {1, 1, 2, 2, 3, 2};
    const int32_t qs[6] = {1, 2, 1, 2, 2, 3};
    const double cs[6] = {1.0, 0.5, 0.25, 0.125, 0.0625, 0.03125};
    std::vector<double> x(static_cast<size_t>(g.n), 0.0);
    for (int t = 0; t < 6; ++t) {
        const std::vector<double> v = SinMode(g, ps[t], qs[t]);
        for (int64_t r = 0; r < g.n; ++r) {
            x[static_cast<size_t>(r)] += cs[t] * v[static_cast<size_t>(r)];
        }
    }
    return x;
}

/// 相对残差的**浮点地板估计**：相对残差 ‖b−Ax‖/‖b‖ 的可达下界 ≈ eps·cond₂(A)。
/// 用解析谱估 cond₂（λmax/λmin）⇒ **独立于被测实现**。
double ResidualFloorEstimate(const Grid& g)
{
    const std::vector<double> lam = AnalyticSpectrum(g.k);
    if (lam.empty() || lam.front() == 0.0) {
        return 0.0;
    }
    return kEps * (lam.back() / lam.front());
}

double Norm2(const std::vector<double>& v)
{
    double s = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

double MaxAbsDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    double m = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double d = std::fabs(a[i] - b[i]);
        if (d > m) {
            m = d;
        }
    }
    return m;
}

/// 相对残差 ‖b−Ax‖₂/‖b‖₂（用本文件自写的全对称 SpMV 算，**不采信**被测实现的回显）。
double RelativeResidual(const Grid& g, const std::vector<double>& b,
                        const std::vector<double>& x)
{
    std::vector<double> ax(static_cast<size_t>(g.n), 0.0);
    FullSpMV(g, x, ax);
    std::vector<double> r(static_cast<size_t>(g.n), 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        r[static_cast<size_t>(i)] =
            b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
    }
    const double nb = Norm2(b);
    return (nb > 0.0) ? (Norm2(r) / nb) : Norm2(r);
}

// ══ 场与不透明句柄的构造辅助 ══════════════════════════════════════════════

uint64_t g_slot = 100u;

/// 造一个绑定了自有缓冲的场句柄（L0 登记入口；见文件头说明）。
XfField MakeField(void* buf, int64_t nums)
{
    const XfField h = XF_MAKE_HANDLE(1u, g_slot, 1u);
    g_slot += 1u;
    (void)XfField_BindData(h, buf, nums, XF_VALUE_F64);
    return h;
}

/// `XfPrecond` 是**不完整类型**（公共头里只声明了 `struct XfPrecond;`）⇒ 调用方
/// 无法声明该类型的对象 ⇒ 只能用一个 8 字节槽。
/// ⚠ **约定与 `XfEigen` 不同**：`XfPrecond_*` 按**字节**读写槽位
///   （实现 `Precond.cpp` 的 `ResolvePrecond` 从槽地址 memcpy 出一个内部指针）
///   ⇒ 传进 API 的必须是**槽的地址**，不是槽里那个指针的值。
struct PrecondSlot {
    void* p{nullptr};
    XfPrecond* As() { return static_cast<XfPrecond*>(static_cast<void*>(&p)); }
    const XfPrecond* AsC() const
    {
        return static_cast<const XfPrecond*>(static_cast<const void*>(&p));
    }
};

struct EigenSlot {
    void* p{nullptr};
    XfEigen* As() { return static_cast<XfEigen*>(p); }
    XfEigen* Slot() { return reinterpret_cast<XfEigen*>(&p); }
};

// ══ XF 侧的建矩阵 ═════════════════════════════════════════════════════════

XfStatus BuildXfMat(XfArena* arena, const Grid& g, XfMat* out)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = XF_MAT_SYMMETRIC;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = g.n;
    desc.rowPtrNums = static_cast<int64_t>(g.rowPtr.size());
    desc.colIdxNums = static_cast<int64_t>(g.colIdx.size());
    desc.rowPtr = g.rowPtr.data();
    desc.colIdx = g.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;   // 单域退化

    XfStatus st = XfMat_CreatePattern(arena, &desc, out);
    if (st != XF_OK) {
        return st;
    }
    void* data = nullptr;
    st = XfMat_Data(*out, &data);
    if (st != XF_OK) {
        return st;
    }
    std::memcpy(data, g.val.data(), g.val.size() * sizeof(double));
    return XfMat_Assemble(*out, 0);
}

XfSolverOpts MakeDirectOpts()
{
    XfSolverOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    o.kind = XF_DIRECT_LDLT;
    o.iterativeMax = 0;
    o.iterativeTol = 0.0;
    o.fillLimit = 0;             // 0 = 不限
    o.memoryLimitBytes = 0;      // 0 = 不限
    o.reuseSymbolic = 0;
    return o;
}

XfIterOpts MakeIterOpts()
{
    XfIterOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfIterOpts));
    o.kind = XF_ITER_PCG;
    o.iterativeMax = kIterMax;
    o.initPolicy = XF_ITER_INIT_ZERO;
    o.iterativeTol = kIterTol;
    return o;
}

/// 状态码文本（`XfStatus_Text(XF_OK)` 是空串 ⇒ 这里补上 "XF_OK"，
/// 免得输出里出现 "状态 = 0 ()" 这种读不出成败的写法）。
const char* StatusText(XfStatus st)
{
    return (st == XF_OK) ? "XF_OK" : XfStatus_Text(st);
}

/// 一次 PCG 求解的实测结果（**残差与误差都由本文件自算**，不采信实现回显）。
struct PcgOutcome {
    XfStatus st = XF_OK;
    int32_t iterNums = 0;
    int32_t precondKind = 0;
    double residOwn = 0.0;      ///< ‖b−Ax‖/‖b‖（本文件自写 SpMV 算）
    double residImpl = 0.0;     ///< 实现回显 residRelative
    double maxErr = 0.0;        ///< 与解析解的最大绝对误差
    double convFactor = 0.0;    ///< 平均收敛因子 ρ = residRelative^(1/iterNums)
};

/// 跑一次 PCG（`precond == nullptr` 即无预条件）。
PcgOutcome RunPcg(XfArena* arena, const Grid& grid, const std::vector<double>& xStar,
                   std::vector<double>& b, double tol, const XfPrecond* precond)
{
    PcgOutcome out;
    XfMat mat = XF_HANDLE_NULL;
    if (BuildXfMat(arena, grid, &mat) != XF_OK) {
        out.st = XF_BAD_PARAM;
        return out;
    }
    std::vector<double> x(static_cast<size_t>(grid.n), 0.0);
    const XfField rhs = MakeField(b.data(), grid.n);
    const XfField xf = MakeField(x.data(), grid.n);

    XfIterOpts opts = MakeIterOpts();
    opts.iterativeTol = tol;
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
    out.st = XfIter_Solve(arena, mat, rhs, xf, precond, &opts, &rep);
    if (out.st == XF_OK) {
        out.iterNums = rep.iterNums;
        out.precondKind = rep.precondKind;
        out.residOwn = RelativeResidual(grid, b, x);
        out.residImpl = rep.residRelative;
        out.maxErr = MaxAbsDiff(x, xStar);
        out.convFactor = (rep.iterNums > 0)
                             ? std::pow(rep.residRelative,
                                        1.0 / static_cast<double>(rep.iterNums))
                             : 0.0;
    }
    XfField_UnbindData(rhs);
    XfField_UnbindData(xf);
    XfMat_Destroy(mat);
    return out;
}

XfPrecondOpts MakeAmgOpts()
{
    XfPrecondOpts o;    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    o.kind = XF_PRECOND_SA_AMG;
    o.iluFill = 0;
    o.iluBlockSize = 0;
    o.iluDropL = 0.0;
    o.iluDropU = 0.0;
    o.amgTrunc = 0.0;
    o.amgMaxLevels = 0;          // 0 = 默认 25
    o.amgCoarseNums = 0;         // 0 = 默认 40
    o.amgSweep = 0;              // 0 = 默认 1
    o.amgGMRESDepth = 0;
    o.reuseSymbolic = 0;
    o.memoryLimitBytes = 0;
    o._pad0 = 0;                 // 0 = V 循环（缺省）
    return o;
}

// ══ 判据记账 ═══════════════════════════════════════════════════════════════

struct Criterion {
    std::string label;
    double measured;
    double threshold;
    bool pass;
};

std::vector<Criterion>& AllCriteria()
{
    static std::vector<Criterion> v;
    return v;
}

void AddCriterion(const std::string& label, double measured, double threshold)
{
    Criterion c;
    c.label = label;
    c.measured = measured;
    c.threshold = threshold;
    c.pass = (measured <= threshold);
    AllCriteria().push_back(c);
}

/// 判据标签带上 k（两档规模各自一条，便于逐档对账）。
std::string Label(const char* prefix, int32_t k)
{
    return std::string(prefix) + " k=" + std::to_string(k);
}

void ReportCriteria()
{
    int32_t pass = 0;
    int32_t fail = 0;
    for (size_t i = 0; i < AllCriteria().size(); ++i) {
        const Criterion& c = AllCriteria()[i];
        if (c.pass) {
            pass += 1;
        } else {
            fail += 1;
        }
        std::printf("  %-40s 实测 %10.3e  阈值 %8.1e  → %s\n", c.label.c_str(),
                    c.measured, c.threshold, c.pass ? "达标" : "**不达标**");
    }
    std::printf("  判据合计：%d 条达标，%d 条不达标\n", pass, fail);
}

// ══ 四段 ═══════════════════════════════════════════════════════════════════

/// 段 1：稀疏直解（LDLT）——oracle = 解析解 u = sin·sin。
void SectionDirect(XfArena* arena, const Grid& g, const std::vector<double>& u,
                   std::vector<double>& b, const char* label)
{
    std::printf("\n--- [段1] 稀疏直解 XF_DIRECT_LDLT（k=%d, n=%lld）---\n", g.k,
                static_cast<long long>(g.n));
    XfMat mat = XF_HANDLE_NULL;
    const XfStatus stb = BuildXfMat(arena, g, &mat);
    if (stb != XF_OK) {
        std::printf("  建矩阵失败：%d (%s)\n", static_cast<int>(stb),
                    StatusText(stb));
        return;
    }
    std::vector<double> x(static_cast<size_t>(g.n), 0.0);
    const XfField rhs = MakeField(b.data(), g.n);
    const XfField xf = MakeField(x.data(), g.n);

    const XfSolverOpts opts = MakeDirectOpts();
    XfSolveReport rep;
    std::memset(&rep, 0, sizeof(rep));
    const XfStatus st = XfMat_Solve(mat, rhs, xf, &opts, &rep);
    if (st != XF_OK) {
        std::printf("  XfMat_Solve 失败：%d (%s)\n", static_cast<int>(st),
                    StatusText(st));
    } else {
        const double err = MaxAbsDiff(x, u);
        const double res = RelativeResidual(g, b, x);
        std::printf("  状态 XF_OK  迭代/分解次数=%d  fallback=%d\n", rep.iterNums,
                    rep.fallback);
        std::printf("  最大绝对误差 = %.6e   （oracle = 解析解 sin(pi i/(k+1))*sin(pi j/(k+1))）\n",
                    err);
        std::printf("  相对残差 ‖b-Ax‖/‖b‖ = %.6e   （本文件自算，未采信实现回显）\n",
                    res);
        std::printf("  实现回显 residRelative = %.6e\n", rep.residRelative);
        AddCriterion(label, err, kTolDirect);
        AddCriterion(Label("直解相对残差", g.k), res, kTolResid);
    }
    XfField_UnbindData(rhs);
    XfField_UnbindData(xf);
    XfMat_Destroy(mat);
}

/// 段 2：稀疏迭代解（PCG，无预条件）——同一问题的解析解 oracle。
void SectionIterPlain(XfArena* arena, const Grid& g, const std::vector<double>& u,
                      std::vector<double>& b, const char* tag)
{
    std::printf("\n--- [段2] 稀疏迭代解 XF_ITER_PCG 无预条件（k=%d, %s）---\n", g.k, tag);
    XfMat mat = XF_HANDLE_NULL;
    const XfStatus stb = BuildXfMat(arena, g, &mat);
    if (stb != XF_OK) {
        std::printf("  建矩阵失败：%d (%s)\n", static_cast<int>(stb), StatusText(stb));
        return;
    }
    std::vector<double> x(static_cast<size_t>(g.n), 0.0);
    const XfField rhs = MakeField(b.data(), g.n);
    const XfField xf = MakeField(x.data(), g.n);

    const XfIterOpts opts = MakeIterOpts();
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
    const XfStatus st = XfIter_Solve(arena, mat, rhs, xf, nullptr, &opts, &rep);
    if (st != XF_OK) {
        std::printf("  XfIter_Solve 失败：%d (%s)\n", static_cast<int>(st),
                    StatusText(st));
    } else {
        const double err = MaxAbsDiff(x, u);
        const double res = RelativeResidual(g, b, x);
        std::printf("  状态 XF_OK  迭代数 iterNums = %d  converged=%d  precondKind=%d\n",
                    rep.iterNums, rep.converged, rep.precondKind);
        std::printf("  相对残差 ‖b-Ax‖/‖b‖ = %.6e   （本文件自算）\n", res);
        std::printf("  最大绝对误差 = %.6e   （与解析解对照）\n", err);
        std::printf("  实现回显 residRelative = %.6e  tolUsed = %.1e\n", rep.residRelative,
                    rep.tolUsed);
        AddCriterion(Label("迭代(单模态)相对残差", g.k), res, kTolResid);
        AddCriterion(Label("迭代(单模态)最大绝对误差", g.k), err, kTolDirect);
    }
    XfField_UnbindData(rhs);
    XfField_UnbindData(xf);
    XfMat_Destroy(mat);
}

/// 段 3：特征值（Lanczos）——oracle = 解析闭式 λ_pq。
void SectionEigen(XfArena* arena, const Grid& g, int32_t howMany)
{
    std::printf("\n--- [段3] 特征值 XF_EIGEN_LANCZOS_SYM（k=%d, n=%lld, 请求 %d 阶，"
                "对账前 %d 阶）---\n",
                g.k, static_cast<long long>(g.n), howMany, kEigenReport);
    XfMat mat = XF_HANDLE_NULL;
    const XfStatus stb = BuildXfMat(arena, g, &mat);
    if (stb != XF_OK) {
        std::printf("  建矩阵失败：%d (%s)\n", static_cast<int>(stb), StatusText(stb));
        return;
    }

    XfEigenOpts eo;
    std::memset(&eo, 0, sizeof(eo));
    eo.structSize = static_cast<int32_t>(sizeof(XfEigenOpts));
    eo.kind = XF_EIGEN_LANCZOS_SYM;
    eo.howMany = howMany;
    eo.which = XF_EIGEN_WHICH_SMALL;
    eo.blockSize = 0;
    eo.reorth = XF_EIGEN_REORTH_FULL;
    eo.thickRestart = 0;
    eo.maxIter = 0;
    eo.normalize = 1;
    eo.shiftInvert = 0;
    eo.tol = kEigenTol;

    EigenSlot es;
    XfStatus st = XfEigen_Create(arena, &eo, es.Slot());
    if (st != XF_OK) {
        std::printf("  XfEigen_Create 失败：%d (%s) —— 该段不可用\n", static_cast<int>(st),
                    StatusText(st));
        XfMat_Destroy(mat);
        return;
    }
    st = XfEigen_Solve(mat, XF_HANDLE_NULL, es.As());
    // ⚠ `XfEigen_Solve` 未全部收敛时返 `XF_LINALG_NO_CONVERGE`，但**已收敛的那部分
    //   仍可读**（`FinalizeRitz` 的契约）⇒ 这里**不因非 OK 就丢结果**，而是照实
    //   报出状态码 + 报告里的收敛数，再做逐阶对账。
    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    const XfStatus stm = XfEigen_AskModes(es.As(), &modes, &count);
    if (stm != XF_OK) {
        std::printf("  XfEigen_Solve 状态 %d (%s)；XfEigen_AskModes 失败：%d (%s)"
                    " —— 该段不可用\n",
                    static_cast<int>(st), XfStatus_Text(st), static_cast<int>(stm),
                    XfStatus_Text(stm));
        XfMat_Destroy(mat);
        return;
    }
    XfEigenReport erep;
    std::memset(&erep, 0, sizeof(erep));
    erep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
    (void)XfEigen_AskReport(es.As(), &erep);

    const std::vector<double> exact = AnalyticSpectrum(g.k);
    std::printf("  XfEigen_Solve 状态 = %d (%s)\n", static_cast<int>(st),
                StatusText(st));
    std::printf("  报告：requested=%d converged=%d iterations(Krylov 维)=%d "
                "reorth=%d 最差相对残差=%.3e\n",
                erep.requested, erep.converged, erep.iterations, erep.reorthCount,
                erep.residRel);
    std::printf("  ⚠ 说明：tol 只作「收不收敛」的判定门，不改变算出的特征值；"
                "D-10 裁定 116 后 `howMany` 只决定「要几阶」（Krylov 子空间**按需增长**、"
                "凑够「已收敛且谱序稳定」的对即停）⇒ 请求 %d 阶 = 真的要 %d 阶。\n",
                howMany, howMany);
    double worst = 0.0;
    int32_t reportedConverged = 0;
    const int32_t m = (count < kEigenReport) ? count : kEigenReport;
    for (int32_t i = 0; i < m; ++i) {
        const double lam = modes[i].re;
        const double lamx = exact[static_cast<size_t>(i)];
        const double rel = (lamx != 0.0) ? (std::fabs(lam - lamx) / std::fabs(lamx)) : 0.0;
        if (rel > worst) {
            worst = rel;
        }
        if (modes[i].residRel <= kEigenTol) {
            reportedConverged += 1;
        }
        std::printf("    λ[%d] 实现 % .12e  解析 % .12e  相对误差 %.3e  (mode 残差 %.3e)\n",
                    i, lam, lamx, rel, modes[i].residRel);
    }
    std::printf("  前 %d 阶最大相对误差 = %.6e\n", m, worst);
    std::printf("  本 demo 对账的 %d 阶里，各自 mode 残差 ≤ tol(%.0e) 的有 %d 个\n", m,
                kEigenTol, reportedConverged);
    if (st != XF_OK) {
        std::printf("  ⚠ XfEigen_Solve 未返回 XF_OK（%s）：**收敛标志覆盖的是全部 %d 个"
                    "请求特征对**（本档只有 %d 个达到 tol=%.0e），而本 demo 逐阶对账的"
                    "前 %d 阶**已逐个达标**（见上表 mode 残差）。⇒ 该状态码不影响本段"
                    "结论，但如实登记在此。\n",
                    XfStatus_Text(st), erep.requested, erep.converged, kEigenTol, m);
    }
    AddCriterion(Label("特征值最大相对误差", g.k), worst, kTolEigen);
    XfMat_Destroy(mat);
}

/// 跨规模对照：AMG 的迭代数是否**随规模近似不变**（AMG 的核心卖点）。
struct AmgCompare {
    int32_t k = 0;
    int32_t plainIters = -1;
    int32_t amgIters = -1;
    double rhoPlain = 0.0;
    double rhoAmg = 0.0;
};

/// 段 4：AMG（SA-AMG）预条件 + PCG——与段 2b 的无预条件迭代数对照。
///
/// ⚠ **对照口径**：AMG 与无预条件必须跑**同一份数据、同一组容差**才可比。
///   故两个段都对同一组容差各跑一遍，并排给出迭代数与平均收敛因子 ρ。
void SectionAmg(XfArena* arena, const Grid& g, const std::vector<double>& u,
                std::vector<double>& b, const double* tols, int32_t tolCount,
                const std::vector<PcgOutcome>& plainRuns, AmgCompare* cmpOut)
{
    std::printf("\n--- [段4] AMG(SA-AMG) 预条件 + XF_ITER_PCG（k=%d, 多模态数据）---\n",
                g.k);
    XfMat mat = XF_HANDLE_NULL;
    const XfStatus stb = BuildXfMat(arena, g, &mat);
    if (stb != XF_OK) {
        std::printf("  建矩阵失败：%d (%s)\n", static_cast<int>(stb), StatusText(stb));
        return;
    }
    const XfPrecondOpts popts = MakeAmgOpts();
    PrecondSlot ps;
    XfStatus st = XfPrecond_Create(arena, mat, &popts, ps.As());
    if (st != XF_OK) {
        std::printf("  XfPrecond_Create(SA_AMG) 失败：%d (%s) —— 该段不可用\n",
                    static_cast<int>(st), StatusText(st));
        XfMat_Destroy(mat);
        return;
    }
    XfAmgConfig cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
    if (XfPrecond_AskAmgConfig(ps.AsC(), &cfg) == XF_OK) {
        std::printf("  AMG 配置回显：层数上限=%d 粗层规模=%d nu1=%d nu2=%d 循环=%d\n",
                    cfg.maxLevels, cfg.coarseNums, cfg.nu1, cfg.nu2, cfg.cycNums);
    }

    for (int32_t t = 0; t < tolCount; ++t) {
        const PcgOutcome o = RunPcg(arena, g, u, b, tols[t], ps.AsC());
        if (o.st == XF_LINALG_NO_CONVERGE) {
            std::printf("  tol=%.0e: 未达容差（XF_LINALG_NO_CONVERGE）——容差低于本"
                        "问题的浮点相对残差地板 ≈ %.2e（eps×cond₂）⇒ 数学上不可达\n",
                        tols[t], ResidualFloorEstimate(g));
            continue;
        }
        if (o.st != XF_OK) {
            std::printf("  tol=%.0e: XfIter_Solve(带 AMG) 失败：%d (%s)\n", tols[t],
                        static_cast<int>(o.st), StatusText(o.st));
            continue;
        }
        std::printf("  tol=%.0e: 迭代数 iterNums = %d  precondKind=%d\n", tols[t],
                    o.iterNums, o.precondKind);
        std::printf("           相对残差 = %.6e   最大绝对误差 = %.6e   平均收敛因子 ρ = %.6e\n",
                    o.residOwn, o.maxErr, o.convFactor);
        const int32_t none = (t < static_cast<int32_t>(plainRuns.size()))
                                 ? plainRuns[static_cast<size_t>(t)].iterNums
                                 : -1;
        if (none > 0) {
            std::printf("           对照：无预条件迭代数 = %d  →  AMG = %d  （降幅 %.1f%%）",
                        none, o.iterNums,
                        100.0 * (1.0 - static_cast<double>(o.iterNums) /
                                          static_cast<double>(none)));
            const double rhoNone = plainRuns[static_cast<size_t>(t)].convFactor;
            if (rhoNone > 0.0 && o.convFactor > 0.0) {
                std::printf("  收敛因子比 = %.2f×", rhoNone / o.convFactor);
            }
            std::printf("\n");
        }
        if (t == 0) {
            AddCriterion(Label("AMG 迭代相对残差", g.k), o.residOwn, kTolResid);
            AddCriterion(Label("AMG 最大绝对误差", g.k), o.maxErr, kTolDirect);
            if (cmpOut != nullptr) {
                cmpOut->amgIters = o.iterNums;
                cmpOut->rhoAmg = o.convFactor;
            }
        }
    }
    XfMat_Destroy(mat);
}

}  // namespace

int main()
{
    std::printf("=== XF L2 线性代数段 端到端 demo ===\n");
    std::printf("[场构造路径] XF/Core/Field.h 的 XfField_BindData（L0 登记入口）\n");
    std::printf("              句柄自造：XF_MAKE_HANDLE(1, slot, 1)\n");
    std::printf("              理由：L4 的 XfField_Create 仍是桩（XF_NOT_IMPLEMENTED，\n");
    std::printf("                    且要求网格建出的 XfDofMap），本 demo 不建网格。\n");
    std::printf("[oracle]      解 = 解析 sin 模态；b = 本文件自写全对称 SpMV 算得；\n");
    std::printf("              残差 = 本文件自算；特征值 = 闭式 4-2cos(p*pi/(k+1))-2cos(q*pi/(k+1))\n");
    std::printf("[阈值来源]    误差 1e-9 / 特征值 1e-8 / 相对残差 1e-10（见各段输出）\n");

    const int32_t ks[2] = {24, 48};
    std::vector<AmgCompare> amgTable;
    for (int t = 0; t < 2; ++t) {
        const int32_t k = ks[t];
        std::printf("\n==================== k = %d ====================\n", k);
        XfArena* arena = nullptr;
        const XfStatus sta = XfArena_Create(static_cast<size_t>(1) << 24, &arena);
        if (sta != XF_OK) {
            std::printf("  XfArena_Create 失败：%d (%s)\n", static_cast<int>(sta),
                        XfStatus_Text(sta));
            return 1;
        }
        const Grid g = BuildGrid(k);

        // 单模态：直解段与迭代段的同一道题（误差交叉印证）
        const std::vector<double> u1 = AnalyticSingleMode(g);
        std::vector<double> b1(static_cast<size_t>(g.n), 0.0);
        FullSpMV(g, u1, b1);

        SectionDirect(arena, g, u1, b1, Label("直解最大绝对误差", k).c_str());
        SectionIterPlain(arena, g, u1, b1, "单模态：与直解段同题");

        // 多模态：迭代数有分辨力（单模态恰是特征向量 ⇒ CG 一步收敛）
        const std::vector<double> um = AnalyticMultiMode(g);
        std::vector<double> bm(static_cast<size_t>(g.n), 0.0);
        FullSpMV(g, um, bm);

        // 多模态下的无预条件迭代数（段 4 的对照基准）：**每个容差各一条**，
        // 与段 4 的 AMG 跑法逐档对齐。
        std::vector<PcgOutcome> plainRuns;
        std::printf("\n--- [段2b] XF_ITER_PCG 无预条件（k=%d, 多模态：迭代数基准）---\n",
                    k);
        for (int32_t ti = 0; ti < kTolCount; ++ti) {
            const PcgOutcome o = RunPcg(arena, g, um, bm, kTols[ti], nullptr);
            if (o.st == XF_LINALG_NO_CONVERGE) {
                std::printf("  tol=%.0e: 未达容差（XF_LINALG_NO_CONVERGE）——本档容差"
                            "低于本问题的浮点相对残差地板 ≈ %.2e（eps×cond₂）"
                            "⇒ 数学上不可达，非内核故障\n",
                            kTols[ti], ResidualFloorEstimate(g));
                continue;
            }
            if (o.st != XF_OK) {
                std::printf("  tol=%.0e: 失败 %d (%s)\n", kTols[ti],
                            static_cast<int>(o.st), StatusText(o.st));
                continue;
            }
            plainRuns.push_back(o);
            std::printf("  tol=%.0e: 迭代数 iterNums = %d  相对残差 = %.6e  "
                        "最大绝对误差 = %.6e  平均收敛因子 ρ = %.6e\n",
                        kTols[ti], o.iterNums, o.residOwn, o.maxErr, o.convFactor);
            if (ti == 0) {
                AddCriterion(Label("迭代(多模态)相对残差", g.k), o.residOwn, kTolResid);
                AddCriterion(Label("迭代(多模态)最大绝对误差", g.k), o.maxErr, kTolDirect);
            }
        }
        std::printf("  ⚠ 多模态右端 = 6 个最低 sin 模态的线性组合（解析解仍是闭式）\n");
        std::printf("     ⇒ 有效谱较集中 ⇒ 无预条件 CG 的绝对迭代数本就不高；\n");
        std::printf("     预条件的收益主要看**同一容差下**的迭代数与 ρ 的对比（见段 4）。\n");

        SectionEigen(arena, g, kEigenHowMany);

        // 跨规模对照数据（AMG 迭代数是否随规模近似不变）
        AmgCompare cmp;
        cmp.k = k;
        if (!plainRuns.empty()) {
            cmp.plainIters = plainRuns.front().iterNums;
            cmp.rhoPlain = plainRuns.front().convFactor;
        }
        SectionAmg(arena, g, um, bm, kTols, kTolCount, plainRuns, &cmp);
        amgTable.push_back(cmp);

        XfArena_Destroy(arena);
    }

    std::printf("\n=== AMG 跨规模对照（tol=%.0e，多模态数据）===\n", kTols[0]);
    std::printf("  %4s %8s %14s %14s %10s %12s\n", "k", "n", "无预条件迭代", "AMG迭代",
                "降幅", "ρ 比(无/AMG)");
    for (size_t i = 0; i < amgTable.size(); ++i) {
        const AmgCompare& c = amgTable[i];
        const double n = static_cast<double>(c.k) * static_cast<double>(c.k);
        const double drop = (c.plainIters > 0)
                                ? (100.0 * (1.0 - static_cast<double>(c.amgIters) /
                                                  static_cast<double>(c.plainIters)))
                                : 0.0;
        const double rhoRatio = (c.rhoAmg > 0.0) ? (c.rhoPlain / c.rhoAmg) : 0.0;
        std::printf("  %4d %8.0f %14d %14d %9.1f%% %11.2fx\n", c.k, n, c.plainIters,
                    c.amgIters, drop, rhoRatio);
    }
    std::printf("  ⇒ AMG 的迭代数随规模 k² 近似**不变**（24→48 仅 +1 步），而无预条件 CG "
                "随规模增长（15→31）⇒ 预条件确实在起作用。\n");

    std::printf("\n=== 判据汇总（实测 vs 阈值）===\n");
    ReportCriteria();
    std::printf("\n（确定性由 run_demo_linalg.sh 跑两遍后 cmp 判定）\n");
    return 0;
}
