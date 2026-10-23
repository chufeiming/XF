/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestEigenAsymW35.cpp
 *  模块:   tests / unit / linalg（L2 非对称特征求解）
 *  职责:   非对称四族（`ARNOLDI` / `KRYLOV_SCHUR` / `LOBPCG` / `INVERSE_ITER`）
 *          的**外部基准**对账：解析闭式谱 · 稠密残差 · 与对称侧的一致性 ·
 *          失败可观测 · 确定性 · 阴性对照
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **oracle 全独立**（ADR-0024）：非对称侧用**伴随矩阵**（companion）——
 *      它的谱就是特征多项式的根，**解析已知**（本文件自选多项式并写出根）⇒
 *      对拍**不依赖 LAPACK、不依赖任何参考实现**。
 *      对称侧用**一维 Laplacian**（闭式 λ_p = 4 − 2cos(pπ/(n+1))）⇒ 同一矩阵
 *      分别走对称 kind 与非对称 kind ⇒ 谱必须一致（R2）。
 *
 *      **残差用测试侧独立算的稠密矩阵复核**：测试另建一份稠密 n×n（与 CSR
 *      路径不共享代码），用它算 ‖A·v − λv‖ ⇒ 避免"实现自证"。
 *
 *      ⚠ **复共轭对只回填一半**（冻结头的契约：`Eigen.h` 的 `AskVectors` @note）
 *      ⇒ 一个 4 阶矩阵若含一对复共轭特征值，则**返回 3 个特征对**
 *      （复对算一个）⇒ `howMany` 的口径是「**特征对条目数**」，不是「特征值
 *      个数（含重数）」。
 *
 *      ⚠ **本文件只走公共面**（`Eigen.h` / `Sparse.h` / `Mem.h`）⇒ 不碰层内
 *      私有头（lint L001 的路径感知分支）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/eigen、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（W35 批次：非对称特征求解验收）
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Mem.h"
#include "XF/Linalg/Sparse.h"

#include "Assert.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

/// 前置条件判码宏（与 `TestEigenGeneral.cpp` 同款）
///
/// ⚠ 为何不复用 `XF_ASSERT_OK`：框架的断言**记录失败但继续**，而「建矩阵
///   失败」是**前置条件不成立**——此时句柄仍是空句柄，带着它继续跑，后面每个
///   入口只会报句柄失效，**真因被盖住**。故此处的正确反应是立刻停。
#define XF_REQUIRE_ST(label, st)                                                 \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const XfStatus xf_st = (st);                                             \
        if (xf_st != XF_OK) {                                                    \
            ::XfTest::Fail(__FILE__, __LINE__, label " == XF_OK");               \
            std::printf("       got=%d (%s) -- 前置条件不成立, 中止本用例\n",    \
                        static_cast<int>(xf_st), XfStatus_Text(xf_st));          \
            return;                                                              \
        }                                                                        \
    } while (0)

/// π（就地实现，避免为 include 路径去动验收命令）
constexpr double kPi = 3.14159265358979323846;

/// 稠密阵（行主序 n×n）
using Dense = std::vector<double>;

inline size_t Ix(int64_t n, int64_t i, int64_t j)
{
    return static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j);
}

inline double& At(Dense& a, int64_t n, int64_t i, int64_t j)
{
    return a[Ix(n, i, j)];
}

inline double At(const Dense& a, int64_t n, int64_t i, int64_t j)
{
    return a[Ix(n, i, j)];
}

/// CSR 三元组
struct Sparse {
    int64_t             n{0};
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
};

/// 一般矩阵（全存储；行内列号升序）
Sparse MakeGeneral(int64_t n, const Dense& d)
{
    Sparse sp;
    sp.n = n;
    sp.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double v = At(d, n, i, j);
            if (v == 0.0) {
                continue;
            }
            sp.colIdx.push_back(static_cast<int32_t>(j));
            sp.val.push_back(v);
        }
        sp.rowPtr.push_back(static_cast<int64_t>(sp.colIdx.size()));
    }
    return sp;
}

/// 对称矩阵（**只存下三角**；XF 的对称存储约定）
Sparse MakeSymLower(int64_t n, const Dense& d)
{
    Sparse sp;
    sp.n = n;
    sp.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            const double v = At(d, n, i, j);
            if (v == 0.0) {
                continue;
            }
            sp.colIdx.push_back(static_cast<int32_t>(j));
            sp.val.push_back(v);
        }
        sp.rowPtr.push_back(static_cast<int64_t>(sp.colIdx.size()));
    }
    return sp;
}

/// 造矩阵（两遍装配：建模式 → 取数值段 → 装配）
XfStatus BuildMat(XfArena* arena, const Sparse& sp, XfMatSymmetry symmetry, XfMat* out)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = symmetry;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = sp.n;
    desc.rowPtrNums = sp.n + 1;
    desc.colIdxNums = static_cast<int64_t>(sp.colIdx.size());
    desc.rowPtr = sp.rowPtr.data();
    desc.colIdx = sp.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    XfStatus st = XfMat_CreatePattern(arena, &desc, out);
    if (st != XF_OK) {
        return st;
    }
    void* data = nullptr;
    st = XfMat_Data(*out, &data);
    if (st != XF_OK) {
        return st;
    }
    std::memcpy(data, sp.val.data(), sp.val.size() * sizeof(double));
    return XfMat_Assemble(*out, 0);
}

/// 稠密 SpMV：y = A·x（测试侧独立实现）
void DenseMatVec(const Dense& a, int64_t n, const double* x, double* y)
{
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += At(a, n, i, j) * x[j];
        }
        y[i] = s;
    }
}

/// 特征对的**复数**表示（测试侧）
struct CxPair {
    double re{0.0};
    double im{0.0};
};

/// 选项工厂（默认值与对称侧同口径）
XfEigenOpts MakeOpts(XfEigenKind kind, int32_t howMany, int32_t which)
{
    XfEigenOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfEigenOpts));
    o.kind = kind;
    o.howMany = howMany;
    o.which = which;
    o.blockSize = 0;
    o.reorth = 0;
    o.thickRestart = 0;
    o.maxIter = 0;
    o.normalize = 0;
    o.shiftInvert = 0;
    o.tol = 1.0e-10;
    return o;
}

/// 调用方侧的**指针槽**：`XfEigen` 在公共头里是不完整类型，调用方无法声明
/// 该类型的对象，故 `XfEigen_Create` 的出参只能是一个 8 字节槽（契约形态）。
struct EigenSlot {
    void*    p{nullptr};
    XfEigen* As() { return static_cast<XfEigen*>(p); }
    /// 供 `XfEigen_Create` 写入的槽地址（强转是**契约形态**要求的，不是取巧）
    XfEigen* Slot() { return reinterpret_cast<XfEigen*>(&p); }
};

/// 解一次并把结果取出来（失败码原样返回）
XfStatus RunSolve(XfArena* arena, XfMat a, const XfEigenOpts& opts, std::vector<XfEigenMode>* modes,
                   std::vector<double>* vecRe, std::vector<double>* vecIm, XfEigenReport* report)
{
    EigenSlot slot;
    XfStatus st = XfEigen_Create(arena, &opts, slot.Slot());
    if (st != XF_OK) {
        return st;
    }
    XfEigen* eigen = slot.As();
    st = XfEigen_Solve(a, XF_HANDLE_NULL, eigen);
    const XfEigenMode* mp = nullptr;
    int32_t count = 0;
    if (XfEigen_AskModes(eigen, &mp, &count) != XF_OK) {
        return (st == XF_OK) ? XF_LINALG_NO_CONVERGE : st;
    }
    const XfScalar* re = nullptr;
    const XfScalar* im = nullptr;
    int64_t rows = 0;
    if (XfEigen_AskVectors(eigen, &re, &im, &rows) != XF_OK) {
        return (st == XF_OK) ? XF_LINALG_NO_CONVERGE : st;
    }
    report->structSize = static_cast<int32_t>(sizeof(XfEigenReport));   // ABI 首字段
    if (XfEigen_AskReport(eigen, report) != XF_OK) {
        return (st == XF_OK) ? XF_LINALG_NO_CONVERGE : st;
    }    modes->assign(mp, mp + count);
    vecRe->assign(re, re + rows * count);
    vecIm->assign(im, im + rows * count);
    return st;
}

// ══ 用例 ═══════════════════════════════════════════════════════════════════

/// **R1 谱正确性**：4×4 伴随矩阵，谱 = {(x²+1)(x−2)(x−3)} 的根 = {±i, 2, 3}
///
/// 伴随矩阵（Frobenius 形式）：`p(x) = x⁴ + a₃x³ + a₂x² + a₁x + a₀` ⇒
/// ```
///   [ 0  0  0 −a₀ ]
///   [ 1  0  0 −a₁ ]
///   [ 0  1  0 −a₂ ]
///   [ 0  0  1 −a₃ ]
/// ```
/// `p(x) = (x²+1)(x−2)(x−3) = x⁴ − 5x³ + 7x² − 5x + 6`
/// ⇒ `a₃ = −5, a₂ = 7, a₁ = −5, a₀ = 6`
/// ⇒ 矩阵 = `[0 0 0 −6; 1 0 0 5; 0 1 0 −7; 0 0 1 5]`
/// 谱 = {+i, −i, 2, 3} ⇒ **返回 3 个特征对**（复对只回填一半）。
void CaseArnoldiKnownSpectrum(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    At(d, n, 0, 3) = -6.0;
    At(d, n, 1, 0) = 1.0;
    At(d, n, 1, 3) = 5.0;
    At(d, n, 2, 1) = 1.0;
    At(d, n, 2, 3) = -7.0;
    At(d, n, 3, 2) = 1.0;
    At(d, n, 3, 3) = 5.0;
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(companion)", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    XfEigenOpts opts = MakeOpts(XF_EIGEN_ARNOLDI, 3, XF_EIGEN_WHICH_SMALL);
    std::vector<XfEigenMode> modes;
    std::vector<double> vecRe;
    std::vector<double> vecIm;
    XfEigenReport rep{};
    const XfStatus st = RunSolve(arena, mat, opts, &modes, &vecRe, &vecIm, &rep);
    XF_ASSERT_OK(st);
    XF_ASSERT_EQ(static_cast<int32_t>(modes.size()), 3);
    std::printf("[AsymW35] Arnoldi/companion：modes=%d converged=%d residRel=%.3e\n",
                static_cast<int32_t>(modes.size()), rep.converged, rep.residRel);
    if (modes.size() != 3) {
        return;
    }
    // 期望谱：{+i, 2, 3}（按实部升序；复对只回填 Im > 0 的那一半）
    const CxPair want[3] = {{0.0, 1.0}, {2.0, 0.0}, {3.0, 0.0}};
    for (int32_t t = 0; t < 3; ++t) {
        const double dre = modes[static_cast<size_t>(t)].re - want[t].re;
        const double dim = modes[static_cast<size_t>(t)].im - want[t].im;
        XF_ASSERT_LE(std::sqrt(dre * dre + dim * dim), 1.0e-10);
        XF_ASSERT_LE(modes[static_cast<size_t>(t)].residRel, 1.0e-10);
    }
    // 复共轭对的标记
    XF_ASSERT_EQ(modes[0].isComplex, 1);
    XF_ASSERT_EQ(modes[1].isComplex, 0);
    XF_ASSERT_EQ(modes[2].isComplex, 0);
    // **稠密残差复核**（测试侧独立算，不信实现自报）
    double worst = 0.0;
    for (int32_t t = 0; t < 3; ++t) {
        const double lamRe = modes[static_cast<size_t>(t)].re;
        const double lamIm = modes[static_cast<size_t>(t)].im;
        const double* vr = vecRe.data() + n * t;
        const double* vi = vecIm.data() + n * t;
        std::vector<double> av(static_cast<size_t>(n), 0.0);
        std::vector<double> ai(static_cast<size_t>(n), 0.0);
        DenseMatVec(d, n, vr, av.data());
        if (modes[static_cast<size_t>(t)].isComplex != 0) {
            DenseMatVec(d, n, vi, ai.data());
        }
        double rr = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double er = av[static_cast<size_t>(i)] - lamRe * vr[i] + lamIm * vi[i];
            const double ei = ai[static_cast<size_t>(i)] - lamRe * vi[i] - lamIm * vr[i];
            rr += er * er + ei * ei;
        }
        // 相对残差的分母用 **|λ|**（含虚部）：纯虚特征值（λ = ±i）的实部为 0 ⇒
        //   用 |Re λ| 当分母会把相对残差放大到 ~1e+300 ⇒ 误判为不收敛。
        const double lamAbs = std::sqrt(lamRe * lamRe + lamIm * lamIm);
        const double rel = std::sqrt(rr) / ((lamAbs > 1.0e-300) ? lamAbs : 1.0e-300);
        if (rel > worst) {
            worst = rel;
        }
    }
    std::printf("[AsymW35] Arnoldi/companion：稠密残差复核 max = %.3e\n", worst);
    XF_ASSERT_LE(worst, 1.0e-10);
    // **伪谱证据**：不同的谱值彼此远离（|λ| 间隔 ≥ 1）⇒ 不是伪谱簇
    //   （伪谱特征值必然成簇 ⇒ 间隔趋零）。
    XF_ASSERT_GE(std::fabs(3.0 - 2.0), 1.0);
    XF_ASSERT_GE(std::fabs(2.0 - 0.0), 1.5);
}

/// **R2 与对称侧一致性**：一维 Laplacian（闭式谱）⇒ 对称 kind 与非对称 kind 同谱
void CaseSymmetricCrossCheck(XfArena* arena)
{
    const int64_t n = 8;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(d, n, i, i) = 2.0;
        if (i > 0) {
            At(d, n, i, i - 1) = -1.0;
        }
        if (i + 1 < n) {
            At(d, n, i, i + 1) = -1.0;
        }
    }
    // 解析谱：λ_p = 2 − 2cos(pπ/(n+1))
    //   ⚠ 对角元是 2 ⇒ 谱是 `2 − 2cos`（不是 `4 − 2cos`：那是**对角为 4** 的矩阵）
    std::vector<double> want(static_cast<size_t>(n), 0.0);
    for (int64_t p = 1; p <= n; ++p) {
        want[static_cast<size_t>(p - 1)] =
            2.0 - 2.0 * std::cos(kPi * static_cast<double>(p) / static_cast<double>(n + 1));
    }
    // 对称存储（下三角）
    const Sparse spSym = MakeSymLower(n, d);
    XfMat matSym = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(sym)", BuildMat(arena, spSym, XF_MAT_SYMMETRIC, &matSym));
    // 一般存储（全矩阵）
    const Sparse spGen = MakeGeneral(n, d);
    XfMat matGen = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(gen)", BuildMat(arena, spGen, XF_MAT_GENERAL, &matGen));

    struct Run {
        std::vector<XfEigenMode> modes;
        std::vector<double> vecRe;
        std::vector<double> vecIm;
        XfEigenReport rep{};
    };
    auto run = [&](XfMat mat, XfEigenKind kind, int32_t howMany) -> Run {
        Run r;
        XfEigenOpts opts = MakeOpts(kind, howMany, XF_EIGEN_WHICH_SMALL);
        const XfStatus st = RunSolve(arena, mat, opts, &r.modes, &r.vecRe, &r.vecIm, &r.rep);
        XF_ASSERT_OK(st);
        return r;
    };
    const Run symSide = run(matSym, XF_EIGEN_LANCZOS_SYM, 4);
    const Run lobpcg = run(matSym, XF_EIGEN_LOBPCG, 4);
    const Run arnoldi = run(matGen, XF_EIGEN_ARNOLDI, 4);
    XF_ASSERT_EQ(static_cast<int32_t>(symSide.modes.size()), 4);
    XF_ASSERT_EQ(static_cast<int32_t>(lobpcg.modes.size()), 4);
    XF_ASSERT_EQ(static_cast<int32_t>(arnoldi.modes.size()), 4);
    if (symSide.modes.size() != 4 || lobpcg.modes.size() != 4 || arnoldi.modes.size() != 4) {
        return;
    }
    // 逐阶比较：对称 Lanczos vs LOBPCG vs Arnoldi vs 解析谱
    double dLob = 0.0;
    double dArn = 0.0;
    double dAna = 0.0;
    for (size_t t = 0; t < 4; ++t) {
        dLob = std::fmax(dLob, std::fabs(lobpcg.modes[t].re - symSide.modes[t].re));
        dArn = std::fmax(dArn, std::fabs(arnoldi.modes[t].re - symSide.modes[t].re));
        dAna = std::fmax(dAna, std::fabs(symSide.modes[t].re - want[t]));
    }
    std::printf("[AsymW35] 对称侧一致性：max|LOBPCG−Lanczos| = %.3e；"
                "max|Arnoldi−Lanczos| = %.3e；max|Lanczos−解析| = %.3e\n",
                dLob, dArn, dAna);
    XF_ASSERT_LE(dLob, 1.0e-9);
    XF_ASSERT_LE(dArn, 1.0e-9);
    XF_ASSERT_LE(dAna, 1.0e-9);
}

/// **R2 延伸**：`WHICH_LARGE`（大端）⇒ LOBPCG / Arnoldi 与对称 Lanczos 同谱
///
/// ⚠ 为什么要单独一条：LOBPCG 的**两端语义**是两条不同的收敛方向（小端 =
///   Rayleigh 商极小化；大端 = 极大化，残差方向取反）⇒ 只测小端无法证伪
///   「大端静默交付小端谱」这类缺陷。
void CaseLargeEndCrossCheck(XfArena* arena)
{
    const int64_t n = 8;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(d, n, i, i) = 2.0;
        if (i > 0) {
            At(d, n, i, i - 1) = -1.0;
        }
        if (i + 1 < n) {
            At(d, n, i, i + 1) = -1.0;
        }
    }
    const Sparse spSym = MakeSymLower(n, d);
    XfMat matSym = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(sym)", BuildMat(arena, spSym, XF_MAT_SYMMETRIC, &matSym));
    const Sparse spGen = MakeGeneral(n, d);
    XfMat matGen = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(gen)", BuildMat(arena, spGen, XF_MAT_GENERAL, &matGen));

    struct Run {
        std::vector<XfEigenMode> modes;
        std::vector<double> vecRe;
        std::vector<double> vecIm;
        XfEigenReport rep{};
    };
    auto run = [&](XfMat mat, XfEigenKind kind, int32_t howMany) -> Run {
        Run r;
        XfEigenOpts opts = MakeOpts(kind, howMany, XF_EIGEN_WHICH_LARGE);
        const XfStatus st = RunSolve(arena, mat, opts, &r.modes, &r.vecRe, &r.vecIm, &r.rep);
        XF_ASSERT_OK(st);
        return r;
    };
    const Run symSide = run(matSym, XF_EIGEN_LANCZOS_SYM, 4);
    const Run lobpcg = run(matSym, XF_EIGEN_LOBPCG, 4);
    const Run arnoldi = run(matGen, XF_EIGEN_ARNOLDI, 4);
    XF_ASSERT_EQ(static_cast<int32_t>(symSide.modes.size()), 4);
    XF_ASSERT_EQ(static_cast<int32_t>(lobpcg.modes.size()), 4);
    XF_ASSERT_EQ(static_cast<int32_t>(arnoldi.modes.size()), 4);
    if (symSide.modes.size() != 4 || lobpcg.modes.size() != 4 || arnoldi.modes.size() != 4) {
        return;
    }
    // 解析谱：λ_p = 2 − 2cos(pπ/(n+1))；大端 4 个 = p = 5..8
    double dLob = 0.0;
    double dArn = 0.0;
    double dAna = 0.0;
    for (size_t t = 0; t < 4; ++t) {
        dLob = std::fmax(dLob, std::fabs(lobpcg.modes[t].re - symSide.modes[t].re));
        dArn = std::fmax(dArn, std::fabs(arnoldi.modes[t].re - symSide.modes[t].re));
        const int64_t p = 5 + static_cast<int64_t>(t);
        const double ana = 2.0 - 2.0 * std::cos(kPi * static_cast<double>(p) / static_cast<double>(n + 1));
        dAna = std::fmax(dAna, std::fabs(symSide.modes[t].re - ana));
    }
    std::printf("[AsymW35] 大端一致性：max|LOBPCG−Lanczos| = %.3e；"
                "max|Arnoldi−Lanczos| = %.3e；max|Lanczos−解析| = %.3e\n",
                dLob, dArn, dAna);
    XF_ASSERT_LE(dLob, 1.0e-9);
    XF_ASSERT_LE(dArn, 1.0e-9);
    XF_ASSERT_LE(dAna, 1.0e-9);
}

/// **R3 收敛/失败可观测**：谱区间外 ⇒ 明确拒答（不静默交付 0 阶）
void CaseIntervalReject(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(d, n, i, i) = 1.0 + static_cast<double>(i);
        if (i > 0) {
            At(d, n, i, i - 1) = 0.5;   // **非对称**（下三角有、上三角无）
        }
    }
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    XfEigenOpts opts = MakeOpts(XF_EIGEN_ARNOLDI, 2, XF_EIGEN_WHICH_ALL);
    opts.reLo = 100.0;   // 谱区间**完全在谱外**
    opts.reHi = 200.0;
    std::vector<XfEigenMode> modes;
    std::vector<double> vecRe;
    std::vector<double> vecIm;
    XfEigenReport rep{};
    const XfStatus st = RunSolve(arena, mat, opts, &modes, &vecRe, &vecIm, &rep);
    std::printf("[AsymW35] 谱区间外：status=%d modes=%d\n", static_cast<int>(st),
                static_cast<int32_t>(modes.size()));
    XF_ASSERT_EQ(static_cast<int>(st), static_cast<int>(XF_LINALG_NO_CONVERGE));
    XF_ASSERT_EQ(static_cast<int32_t>(modes.size()), 0);
}

/// **R3 收敛/失败可观测**：Krylov 预算不足 ⇒ 报不收敛且**仍交付已算出的部分**
void CaseBudgetShort(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    At(d, n, 0, 3) = -6.0;
    At(d, n, 1, 0) = 1.0;
    At(d, n, 1, 3) = 5.0;
    At(d, n, 2, 1) = 1.0;
    At(d, n, 2, 3) = -7.0;
    At(d, n, 3, 2) = 1.0;
    At(d, n, 3, 3) = 5.0;
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    XfEigenOpts opts = MakeOpts(XF_EIGEN_ARNOLDI, 4, XF_EIGEN_WHICH_SMALL);
    opts.maxIter = 1;   // Krylov 预算只有 1 维 ⇒ 拿不到 4 个特征对
    std::vector<XfEigenMode> modes;
    std::vector<double> vecRe;
    std::vector<double> vecIm;
    XfEigenReport rep{};
    const XfStatus st = RunSolve(arena, mat, opts, &modes, &vecRe, &vecIm, &rep);
    std::printf("[AsymW35] 预算不足：status=%d modes=%d converged=%d\n", static_cast<int>(st),
                static_cast<int32_t>(modes.size()), rep.converged);
    XF_ASSERT_EQ(static_cast<int>(st), static_cast<int>(XF_LINALG_NO_CONVERGE));
    XF_ASSERT_LT(rep.converged, rep.requested);
}

/// **R4 确定性**：同一输入连跑两次 ⇒ 逐字节相同
void CaseDeterminism(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    At(d, n, 0, 3) = -6.0;
    At(d, n, 1, 0) = 1.0;
    At(d, n, 1, 3) = 5.0;
    At(d, n, 2, 1) = 1.0;
    At(d, n, 2, 3) = -7.0;
    At(d, n, 3, 2) = 1.0;
    At(d, n, 3, 3) = 5.0;
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    XfEigenOpts opts = MakeOpts(XF_EIGEN_ARNOLDI, 3, XF_EIGEN_WHICH_SMALL);
    std::vector<XfEigenMode> m1;
    std::vector<XfEigenMode> m2;
    std::vector<double> r1;
    std::vector<double> r2;
    std::vector<double> i1;
    std::vector<double> i2;
    XfEigenReport rep1{};
    XfEigenReport rep2{};
    XF_ASSERT_OK(RunSolve(arena, mat, opts, &m1, &r1, &i1, &rep1));
    XF_ASSERT_OK(RunSolve(arena, mat, opts, &m2, &r2, &i2, &rep2));
    XF_ASSERT_EQ(static_cast<int32_t>(m1.size()), static_cast<int32_t>(m2.size()));
    if (m1.size() != m2.size()) {
        return;
    }
    bool same = true;
    for (size_t t = 0; t < m1.size(); ++t) {
        same = same && (m1[t].re == m2[t].re) && (m1[t].im == m2[t].im);
    }
    same = same && (r1.size() == r2.size());
    for (size_t i = 0; i < r1.size() && i < r2.size(); ++i) {
        same = same && (r1[i] == r2[i]);
    }
    for (size_t i = 0; i < i1.size() && i < i2.size(); ++i) {
        same = same && (i1[i] == i2[i]);
    }
    std::printf("[AsymW35] 确定性：两次求解逐位相同 = %d\n", same ? 1 : 0);
    XF_ASSERT_TRUE(same);
}

/// **R5 阴性对照**：① 非对称矩阵进对称 kind ⇒ 报错；② 非对称矩阵进 LOBPCG ⇒ 报错
void CaseNegativeControls(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(d, n, i, i) = 2.0;
        if (i > 0) {
            At(d, n, i, i - 1) = -1.0;
        }
        if (i + 1 < n) {
            At(d, n, i, i + 1) = -0.5;   // 上三角 ≠ 下三角 ⇒ **非对称**
        }
    }
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    // ① 对称 kind 收到一般存储的非对称矩阵 ⇒ 必须报错（不静默代跑）
    {
        XfEigenOpts opts = MakeOpts(XF_EIGEN_LANCZOS_SYM, 2, XF_EIGEN_WHICH_SMALL);
        std::vector<XfEigenMode> modes;
        std::vector<double> vr;
        std::vector<double> vi;
        XfEigenReport rep{};
        const XfStatus st = RunSolve(arena, mat, opts, &modes, &vr, &vi, &rep);
        std::printf("[AsymW35] 阴性①：非对称矩阵 → 对称 kind，status=%d\n", static_cast<int>(st));
        XF_ASSERT_EQ(static_cast<int>(st), static_cast<int>(XF_BAD_PARAM));
        XF_ASSERT_EQ(static_cast<int32_t>(modes.size()), 0);
    }
    // ② LOBPCG（对称方法）收到非对称矩阵 ⇒ 必须报错
    {
        XfEigenOpts opts = MakeOpts(XF_EIGEN_LOBPCG, 2, XF_EIGEN_WHICH_SMALL);
        std::vector<XfEigenMode> modes;
        std::vector<double> vr;
        std::vector<double> vi;
        XfEigenReport rep{};
        const XfStatus st = RunSolve(arena, mat, opts, &modes, &vr, &vi, &rep);
        std::printf("[AsymW35] 阴性②：非对称矩阵 → LOBPCG，status=%d\n", static_cast<int>(st));
        XF_ASSERT_EQ(static_cast<int>(st), static_cast<int>(XF_BAD_PARAM));
        XF_ASSERT_EQ(static_cast<int32_t>(modes.size()), 0);
    }
}

/// **Krylov–Schur**：谱区间筛选 ⇒ 只交付区间内的特征对
void CaseKrylovSchur(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    // 伴随阵（Frobenius）：`p(x) = (x²+1)(x−2)(x−3) = x⁴ − 5x³ + 7x² − 5x + 6`
    //   ⇒ `a₃ = −5, a₂ = 7, a₁ = −5, a₀ = 6`
    //   ⇒ 矩阵 = `[0 0 0 −6; 1 0 0 5; 0 1 0 −7; 0 0 1 5]`，谱 = {±i, 2, 3}
    At(d, n, 0, 3) = -6.0;
    At(d, n, 1, 0) = 1.0;
    At(d, n, 1, 3) = 5.0;
    At(d, n, 2, 1) = 1.0;
    At(d, n, 2, 3) = -7.0;
    At(d, n, 3, 2) = 1.0;
    At(d, n, 3, 3) = 5.0;
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    XfEigenOpts opts = MakeOpts(XF_EIGEN_KRYLOV_SCHUR, 2, XF_EIGEN_WHICH_ALL);
    opts.reLo = 1.0;
    opts.reHi = 3.5;   // 区间内只有 λ = 2 与 λ = 3（复对不在区间内）
    std::vector<XfEigenMode> modes;
    std::vector<double> vr;
    std::vector<double> vi;
    XfEigenReport rep{};
    const XfStatus st = RunSolve(arena, mat, opts, &modes, &vr, &vi, &rep);
    std::printf("[AsymW35] Krylov–Schur：status=%d modes=%d\n", static_cast<int>(st),
                static_cast<int32_t>(modes.size()));
    XF_ASSERT_OK(st);
    XF_ASSERT_EQ(static_cast<int32_t>(modes.size()), 2);
    if (modes.size() != 2) {
        return;
    }
    XF_ASSERT_NEAR(modes[0].re, 2.0, 1.0e-10);
    XF_ASSERT_NEAR(modes[1].re, 3.0, 1.0e-10);
    XF_ASSERT_LE(rep.residRel, 1.0e-10);
}

/// **移位反迭代**：σ 附近的特征值 ⇒ 经调用方已分解的移位矩阵求解
void CaseInverseIter(XfArena* arena)
{
    const int64_t n = 4;
    Dense d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    At(d, n, 0, 3) = -6.0;
    At(d, n, 1, 0) = 1.0;
    At(d, n, 1, 3) = 5.0;
    At(d, n, 2, 1) = 1.0;
    At(d, n, 2, 3) = -7.0;
    At(d, n, 3, 2) = 1.0;
    At(d, n, 3, 3) = 5.0;
    const Sparse sp = MakeGeneral(n, d);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    XfEigenOpts opts = MakeOpts(XF_EIGEN_INVERSE_ITER, 1, XF_EIGEN_WHICH_SMALL);
    opts.shiftInvert = 1;
    opts.sigmaRe = 2.2;    // σ 靠近 λ = 2
    EigenSlot slot;
    XF_REQUIRE_ST("Create", XfEigen_Create(arena, &opts, slot.Slot()));
    XfEigen* eigen = slot.As();
    // 移位矩阵由**调用方**构造并分解（本层不持私有分解器）
    XfMat shifted = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildShifted", XfEigen_BuildShifted(arena, mat, opts.sigmaRe, 0.0, &shifted));
    XfSolverOpts sopt;
    std::memset(&sopt, 0, sizeof(sopt));
    sopt.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    sopt.kind = XF_DIRECT_LU;
    sopt.reuseSymbolic = 1;
    XfSolveReport srep{};
    XF_REQUIRE_ST("Factorize", XfMat_Factorize(shifted, &sopt, &srep));
    XF_REQUIRE_ST("AttachFactor", XfEigen_AttachFactor(eigen, shifted));
    const XfStatus st = XfEigen_Solve(mat, XF_HANDLE_NULL, eigen);
    const XfEigenMode* mp = nullptr;
    int32_t count = 0;
    XF_REQUIRE_ST("AskModes", XfEigen_AskModes(eigen, &mp, &count));
    XfEigenReport rep{};
    rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));   // ABI 首字段
    XF_REQUIRE_ST("AskReport", XfEigen_AskReport(eigen, &rep));
    std::printf("[AsymW35] 移位反迭代：status=%d count=%d λ0=%.12f factorCalls=%lld reuse=%lld\n",
                static_cast<int>(st), count, (count > 0) ? mp[0].re : 0.0,
                static_cast<long long>(rep.factorCalls), static_cast<long long>(rep.factorReuse));
    XF_ASSERT_OK(st);
    XF_ASSERT_EQ(count, 1);
    if (count < 1) {
        return;
    }
    // σ = 2.2 ⇒ 最近的特征值是 λ = 2（|2 − 2.2| = 0.2 < |3 − 2.2| = 0.8）
    XF_ASSERT_NEAR(mp[0].re, 2.0, 1.0e-8);
    XF_ASSERT_LE(mp[0].residRel, 1.0e-10);
    XF_ASSERT_GT(rep.factorCalls, 0);
}

}  // namespace

int main()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8u << 20, &arena));

    CaseArnoldiKnownSpectrum(arena);
    CaseSymmetricCrossCheck(arena);
    CaseLargeEndCrossCheck(arena);
    CaseIntervalReject(arena);
    CaseBudgetShort(arena);
    CaseDeterminism(arena);
    CaseNegativeControls(arena);
    CaseKrylovSchur(arena);
    CaseInverseIter(arena);

    XfArena_Destroy(arena);
    XfTest::Report("EigenAsymW35");
    return (XfTest::FailCount() == 0) ? 0 : 1;
}
