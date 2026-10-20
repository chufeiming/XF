/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestEigenGeneral.cpp
 *  模块:   tests / unit / linalg（L2 对称广义特征对求解）
 *  职责:   冻结头 `include/XF/Linalg/EigenGeneral.h` 的**逐条对账**：构造性已知
 *          广义特征对 · 同谱（独立稠密广义归约）· SPD 闸门 · 病态闸门 ·
 *          失败不出参 · 确定性 · 边界与失败码
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **oracle 全独立**（ADR-0024）：构造性已知谱（DCT-II 正交基 ⇒ 广义特征值
 *      与特征向量**解析已知**）、测试侧自写的**稠密 Cholesky + 稠密 Jacobi**、
 *      测试侧自写的稠密矩阵乘，全部在本文件内现写 ⇒ 与被测实现**不共享任何
 *      代码路径**（被测实现的稠密特征分解是另一套写法）。
 *
 *      **判据不是残差抽查**（D-10 裁定 120 登记项 4①）：
 *      ① **每个**特征向量都验 `A·x = λ·B·x`（用测试侧独立算的稠密 A/B 复算）；
 *      ② `xᵀBx = 1`（`normalize == 1`）逐个验；
 *      ③ 广义相对残差逐对 ≤ `opts.tol`；
 *      ④ 同谱：被测谱 = 独立稠密广义归约（`Lc⁻¹·A·Lc⁻ᵀ`）的谱。
 *
 *      **本文件只走公共面**（`EigenGeneral.h` / `Sparse.h` / `Mem.h`）⇒ 不碰
 *      层内私有头（lint L001 的路径感知分支）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/eigengeneral、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（EIGEN-GENERAL-IMPL 批次验收）
 *============================================================================*/
#include "XF/Linalg/EigenGeneral.h"

#include "XF/Core/Mem.h"
#include "XF/Linalg/Sparse.h"

#include "Assert.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── 层内接缝（定义于 src/Linalg/Solve/Solve.cpp）──────────────────────────
//
// ⚠ 测试层**不得** include 层内私有头（lint L001 的路径感知分支）⇒ 直接声明
//   （与 `tests/Unit/Linalg/TestLinalgSeam.cpp` 同款做法）。
// ⚠ **为什么需要它**：本套件要**归因**「被拒的 B 是被 SPD 检查拒的，还是被
//   病态闸门拒的」——两者的公共面返回码**都是** `XF_LINALG_ILL_COND`（失败
//   不出参 ⇒ 报告不可观测）⇒ 只能经层内的正主元检查通道区分。
extern "C" {
XfStatus XfCsr_LdltCheckPositive(XfMat mat, int32_t* allPositive, double* minPivot);
}

namespace {

// ══ 前置条件判码宏（与 TestLinalgSeam.cpp 同款）═══════════════════════════
//
// ⚠ 为何不复用 `XF_ASSERT_OK`：框架的断言**记录失败但继续**，而「建矩阵
//   失败」是**前置条件不成立**——此时句柄仍是空句柄，带着它继续跑，后面每个
//   入口只会报句柄失效，**真因被盖住**。故此处的正确反应是立刻停。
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

// ── 稠密阵（行主序 n×n）─────────────────────────────────────────────────────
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

/// 稠密阵-向量乘：y = A·x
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

/// 点积（升序累加）
double DenseDot(const double* a, const double* b, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += a[i] * b[i];
    }
    return s;
}

/// 2-范数
double DenseNorm2(const double* v, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

/// 稠密 Cholesky（`a = R·Rᵀ`，**就地**分解下三角）；false = 不是正定
///
/// ⚠ 只写下三角 ⇒ 调用方若要当完整矩阵用，须自行清零上三角。
bool DenseCholesky(Dense& a, int64_t n)
{
    for (int64_t j = 0; j < n; ++j) {
        double s = At(a, n, j, j);
        for (int64_t k = 0; k < j; ++k) {
            const double v = At(a, n, j, k);
            s -= v * v;
        }
        if (!(s > 0.0)) {
            return false;
        }
        const double d = std::sqrt(s);
        At(a, n, j, j) = d;
        for (int64_t i = j + 1; i < n; ++i) {
            double t = At(a, n, i, j);
            for (int64_t k = 0; k < j; ++k) {
                t -= At(a, n, i, k) * At(a, n, j, k);
            }
            At(a, n, i, j) = t / d;
        }
    }
    return true;
}

/// 前代：解 L·z = b（L 下三角，对角取 `l[i][i]`）
void TriForward(const Dense& l, int64_t n, const double* b, double* z)
{
    for (int64_t i = 0; i < n; ++i) {
        double s = b[i];
        for (int64_t k = 0; k < i; ++k) {
            s -= At(l, n, i, k) * z[k];
        }
        z[i] = s / At(l, n, i, i);
    }
}

/// 回代：解 Lᵀ·z = b（L 下三角 ⇒ Lᵀ 上三角）
void TriBackwardT(const Dense& l, int64_t n, const double* b, double* z)
{
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = b[i];
        for (int64_t k = i + 1; k < n; ++k) {
            s -= At(l, n, k, i) * z[k];
        }
        z[i] = s / At(l, n, i, i);
    }
}

/// 稠密对称特征分解（**循环 Jacobi · 消去法**；测试侧 oracle）
///
/// ⚠ **与被测实现是不同写法**：本实现用「教科书形式」（两个三角形同步写），
///   本 oracle 用「列旋转 + 行旋转」形式 ⇒ 两者互为独立实现。
/// @param[in,out] a   对称阵（**就地**分解；结束后对角为特征值）。
/// @param[out]    vals 特征值（**未排序**；由调用方排序）。
/// @param[out]    vecs 特征向量（**列**为特征向量：第 i 列对应 vals[i]）。
void JacobiEigen(Dense& a, int64_t n, std::vector<double>& vals, Dense& vecs)
{
    vecs.assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(vecs, n, i, i) = 1.0;
    }
    for (int32_t sweep = 0; sweep < 200; ++sweep) {
        double off = 0.0;
        for (int64_t p = 0; p < n; ++p) {
            for (int64_t q = p + 1; q < n; ++q) {
                const double v = At(a, n, p, q);
                off += v * v;
            }
        }
        if (off <= 1e-30) {
            break;
        }
        for (int64_t p = 0; p + 1 < n; ++p) {
            for (int64_t q = p + 1; q < n; ++q) {
                const double apq = At(a, n, p, q);
                if (std::fabs(apq) < 1e-300) {
                    continue;
                }
                const double theta = (At(a, n, q, q) - At(a, n, p, p)) / (2.0 * apq);
                const double t = ((theta >= 0.0) ? 1.0 : -1.0) /
                                 (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0);
                const double s = t * c;
                for (int64_t k = 0; k < n; ++k) {           // 列旋转：A ← A·J
                    const double akp = At(a, n, k, p);
                    const double akq = At(a, n, k, q);
                    At(a, n, k, p) = c * akp - s * akq;
                    At(a, n, k, q) = s * akp + c * akq;
                }
                for (int64_t k = 0; k < n; ++k) {           // 行旋转：A ← Jᵀ·A
                    const double apk = At(a, n, p, k);
                    const double aqk = At(a, n, q, k);
                    At(a, n, p, k) = c * apk - s * aqk;
                    At(a, n, q, k) = s * apk + c * aqk;
                }
                for (int64_t k = 0; k < n; ++k) {           // V ← V·J
                    const double vkp = At(vecs, n, k, p);
                    const double vkq = At(vecs, n, k, q);
                    At(vecs, n, k, p) = c * vkp - s * vkq;
                    At(vecs, n, k, q) = s * vkp + c * vkq;
                }
            }
        }
    }
    vals.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        vals[static_cast<size_t>(i)] = At(a, n, i, i);
    }
    std::vector<size_t> order(static_cast<size_t>(n));
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(),
                     [&vals](size_t lhs, size_t rhs) {
                         return vals[lhs] < vals[rhs];
                     });
    std::vector<double> sorted(vals.size());
    Dense sortedVecs(vecs.size(), 0.0);
    for (size_t k = 0; k < order.size(); ++k) {
        sorted[k] = vals[order[k]];
        for (int64_t i = 0; i < n; ++i) {
            At(sortedVecs, n, i, static_cast<int64_t>(k)) =
                At(vecs, n, i, static_cast<int64_t>(order[k]));
        }
    }
    vals = sorted;
    vecs = sortedVecs;
}

/// 独立稠密广义归约：`C_ref = Lc⁻¹·A·Lc⁻ᵀ`（测试侧自写稠密 Cholesky）
///
/// ⚠ 这是**与被测实现完全不同的归约链**：被测实现走稀疏 LDLᵀ + 层内接缝
///   （置换透明 + 折入 `D^{1/2}`），本 oracle 走稠密 Cholesky（无置换、无 `D`）。
///   两者**必须同谱** ⇒ 这就是「同谱」判据的独立依据。
bool DenseGeneralizedReduce(const Dense& a, const Dense& b, int64_t n, Dense& cRef)
{
    Dense lc = b;
    if (!DenseCholesky(lc, n)) {
        return false;
    }
    // Y = Lc⁻¹·A（逐列前代）
    Dense y(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    std::vector<double> col(static_cast<size_t>(n), 0.0);
    std::vector<double> sol(static_cast<size_t>(n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            col[static_cast<size_t>(i)] = At(a, n, i, j);
        }
        TriForward(lc, n, col.data(), sol.data());
        for (int64_t i = 0; i < n; ++i) {
            At(y, n, i, j) = sol[static_cast<size_t>(i)];
        }
    }
    // C_ref = Y·Lc⁻ᵀ（逐列回代解 Lcᵀ·z = y_j）
    cRef.assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            col[static_cast<size_t>(i)] = At(y, n, i, j);
        }
        TriBackwardT(lc, n, col.data(), sol.data());
        for (int64_t i = 0; i < n; ++i) {
            At(cRef, n, i, j) = sol[static_cast<size_t>(i)];
        }
    }
    return true;
}

/// 稠密逆（对称正定）：稠密 Cholesky + 三角解（逐列）
Dense DenseInverseSpd(const Dense& a, int64_t n)
{
    Dense r = a;
    if (!DenseCholesky(r, n)) {
        return Dense();
    }
    Dense inv(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    std::vector<double> e(static_cast<size_t>(n), 0.0);
    std::vector<double> t(static_cast<size_t>(n), 0.0);
    std::vector<double> y(static_cast<size_t>(n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            e[static_cast<size_t>(i)] = (i == j) ? 1.0 : 0.0;
        }
        TriForward(r, n, e.data(), t.data());
        TriBackwardT(r, n, t.data(), y.data());
        for (int64_t i = 0; i < n; ++i) {
            At(inv, n, i, j) = y[static_cast<size_t>(i)];
        }
    }
    return inv;
}

/// 绝对值和（升序累加）
double SumAbs(const std::vector<double>& v)
{
    double s = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        s += std::fabs(v[i]);
    }
    return s;
}

/// `cond₁(B)` 的**下界估计**（测试侧独立复刻裁定 120 裁定③的口径）
///
/// ⚠ 这条 oracle 逐项复刻判据（`B⁻¹x` = 稠密逆、试验向量集 = e₁ / 全 1 /
///   ±1 交替 + 1~2 轮幂迭代精修、`‖B‖₁` = **对称补全**后的最大列和）⇒ 被测
///   实现报告的 `condB` 必须与它**逐位级**吻合 ⇒ 这条断言同时钉住
///   **「‖B‖₁ 必须对称补全」**（不补全 ⇒ 值偏小 ⇒ 断言变红）与试验向量集。
double RefCond1(const Dense& b, int64_t n)
{
    const Dense inv = DenseInverseSpd(b, n);
    if (inv.empty()) {
        return 0.0;
    }
    double bnorm = 0.0;
    for (int64_t j = 0; j < n; ++j) {
        double s = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            s += std::fabs(At(b, n, i, j));
        }
        bnorm = std::max(bnorm, s);
    }
    double best = 0.0;
    std::vector<double> seed(static_cast<size_t>(n), 0.0);
    std::vector<double> prod(static_cast<size_t>(n), 0.0);
    for (int32_t kind = 0; kind < 3; ++kind) {
        for (int64_t i = 0; i < n; ++i) {
            if (kind == 0) {
                seed[static_cast<size_t>(i)] = (i == 0) ? 1.0 : 0.0;
            } else if (kind == 1) {
                seed[static_cast<size_t>(i)] = 1.0;
            } else {
                seed[static_cast<size_t>(i)] = ((i % 2) == 0) ? 1.0 : -1.0;
            }
        }
        const double nx = SumAbs(seed);
        if (!(nx > 0.0)) {
            continue;
        }
        DenseMatVec(inv, n, seed.data(), prod.data());
        best = std::max(best, SumAbs(prod) / nx);
        for (int32_t it = 0; it < 2; ++it) {
            const double ninv = SumAbs(prod);
            if (!(ninv > 0.0) || !std::isfinite(ninv)) {
                break;
            }
            for (int64_t i = 0; i < n; ++i) {
                seed[static_cast<size_t>(i)] = prod[static_cast<size_t>(i)] / ninv;
            }
            DenseMatVec(inv, n, seed.data(), prod.data());
            const double nseed = SumAbs(seed);
            if (!(nseed > 0.0)) {
                break;
            }
            best = std::max(best, SumAbs(prod) / nseed);
        }
    }
    return bnorm * best;
}

// ── 测试基：对称矩阵的下三角存储（XF_MAT_SYMMETRIC 契约）──────────────────
struct SymSparse {
    int64_t               n = 0;
    std::vector<int64_t>  rowPtr;
    std::vector<int32_t>  colIdx;
    std::vector<double>   val;      ///< 与 colIdx 同序（**下三角**）
};

/// 由稠密阵转下三角存储（跳过精确 0 ⇒ 模式尽量稀）
SymSparse FromDense(const Dense& m, int64_t n)
{
    SymSparse sp;
    sp.n = n;
    sp.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            const double v = At(m, n, i, j);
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
XfStatus BuildMat(XfArena* arena, const SymSparse& sp, XfMat* out)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = XF_MAT_SYMMETRIC;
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

/// **正交**基：标准正交 DCT-II —— `U[i][j] = α_i·cos(π(j+1/2)·i/n)`
///
/// ⚠ **为什么是 DCT-II 而不是「两个下标都带 +1/2」的写法**：后者**不正交**
///   （实测 n=6 的正交偏差 1.6e-1）⇒ 它的列**不是** `(A,B)` 的广义特征向量
///   （只有特征**值**仍对：det(A−λB) = det(U)²·det(diag(a−λb))）⇒ 用它判
///   「特征向量方向」会假红。DCT-II 的正交偏差 ≤ 2e-15（实测）⇒ 可作方向 oracle。
Dense MakeDct(int64_t n)
{
    Dense u(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    const double pi = 3.14159265358979323846;
    for (int64_t i = 0; i < n; ++i) {
        const double ai = (i == 0) ? std::sqrt(1.0 / static_cast<double>(n))
                                   : std::sqrt(2.0 / static_cast<double>(n));
        for (int64_t j = 0; j < n; ++j) {
            const double ang = pi * (static_cast<double>(j) + 0.5) *
                               static_cast<double>(i) / static_cast<double>(n);
            At(u, n, i, j) = ai * std::cos(ang);
        }
    }
    return u;
}

/// `M = U·diag(d)·Uᵀ`（对称；**两个三角形都写** ⇒ 测试侧复算可直接用）
Dense MakeSpectral(const Dense& u, const std::vector<double>& d, int64_t n)
{
    Dense m(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                s += At(u, n, i, k) * d[static_cast<size_t>(k)] * At(u, n, j, k);
            }
            At(m, n, i, j) = s;
            At(m, n, j, i) = s;
        }
    }
    return m;
}

/// 求解选项
XfEigenGeneralOpts MakeOpts(int32_t howMany, int32_t normalize, double tol)
{
    XfEigenGeneralOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralOpts));
    o.howMany = howMany;
    o.normalize = normalize;
    o.tol = tol;
    return o;
}

/// 广义相对残差：`‖A x − λ B x‖₂ / (|λ|·‖B x‖₂)`（测试侧独立复算）
double GeneralizedResidual(const Dense& a, const Dense& b, int64_t n, const double* x,
                            double lam)
{
    std::vector<double> ax(static_cast<size_t>(n), 0.0);
    std::vector<double> bx(static_cast<size_t>(n), 0.0);
    DenseMatVec(a, n, x, ax.data());
    DenseMatVec(b, n, x, bx.data());
    double r2 = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double r = ax[static_cast<size_t>(i)] - lam * bx[static_cast<size_t>(i)];
        r2 += r * r;
    }
    const double den = std::fabs(lam) * DenseNorm2(bx.data(), n);
    if (!(den > 0.0)) {
        return std::sqrt(r2);
    }
    return std::sqrt(r2) / den;
}

// ══ 用例 1：构造性已知广义特征对（**逐对**验）+ 同谱 ═════════════════════
//
// 判据（全部独立 oracle）：
//   ① 广义特征值 = `a_i/b_i`（**解析已知**，构造即知）；
//   ② **每个**特征向量都验 `A·x = λ·B·x`（测试侧稠密 A/B 复算的残差 ≤ tol）；
//   ③ **每个**特征向量都验 `xᵀBx = 1`（`normalize == 1`）；
//   ④ 广义相对残差逐对 ≤ `opts.tol`（被测实现自报 + 测试侧独立复算）；
//   ⑤ 同谱：被测谱 = **独立稠密广义归约**（`Lc⁻¹·A·Lc⁻ᵀ` + 测试侧 Jacobi）的谱；
//   ⑥ 特征向量方向 = 构造基 `U` 的列（符号无关）。
void CaseConstructiveOracle()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));

    const int64_t n = 6;
    const Dense u = MakeDct(n);
    // 前置自检：U 必须正交（否则「特征向量方向」这条 oracle 本身无效）
    {
        double worst = 0.0;
        for (int64_t p = 0; p < n; ++p) {
            for (int64_t q = 0; q < n; ++q) {
                double s = 0.0;
                for (int64_t k = 0; k < n; ++k) {
                    s += At(u, n, k, p) * At(u, n, k, q);
                }
                const double expect = (p == q) ? 1.0 : 0.0;
                worst = std::max(worst, std::fabs(s - expect));
            }
        }
        std::printf("  构造基（正交 DCT-II）正交偏差 %.3e\n", worst);
        XF_ASSERT_TRUE(worst <= 1.0e-13);
    }
    std::vector<double> da(static_cast<size_t>(n), 0.0);
    std::vector<double> db(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        da[static_cast<size_t>(i)] = 1.0 + 0.1 * static_cast<double>(i);
        db[static_cast<size_t>(i)] = 2.0 + 0.3 * static_cast<double>(i);
    }
    const Dense a = MakeSpectral(u, da, n);
    const Dense b = MakeSpectral(u, db, n);

    XfMat ma = XF_HANDLE_NULL;
    XfMat mb = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
    XF_REQUIRE_ST("BuildMat(B)", BuildMat(arena, FromDense(b, n), &mb));

    const double tol = 1.0e-10;
    XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, tol);
    XfEigenGeneral* eigen = nullptr;
    XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
    XF_REQUIRE_ST("Solve", XfEigenGeneral_Solve(ma, mb, eigen));

    const XfEigenGeneralMode* modes = nullptr;
    int32_t count = 0;
    XF_REQUIRE_ST("AskModes", XfEigenGeneral_AskModes(eigen, &modes, &count));
    XF_ASSERT_EQ(count, static_cast<int32_t>(n));

    const XfScalar* vecs = nullptr;
    int64_t rows = 0;
    XF_REQUIRE_ST("AskVectors", XfEigenGeneral_AskVectors(eigen, &vecs, &rows));
    XF_ASSERT_EQ(rows, n);

    XfEigenGeneralReport report;
    std::memset(&report, 0, sizeof(report));
    report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
    XF_REQUIRE_ST("AskReport", XfEigenGeneral_AskReport(eigen, &report));
    XF_ASSERT_EQ(report.requested, static_cast<int32_t>(n));
    XF_ASSERT_EQ(report.converged, static_cast<int32_t>(n));
    XF_ASSERT_TRUE(report.condB > 0.0);
    XF_ASSERT_TRUE(report.condB < 1.0e6);

    // 逐对判据
    // ⚠ **谱序对齐**：被测实现按**谱序升序**返回 ⇒ 期望值也要按升序排
    //   （本例的 `a_i/b_i` 随 i **递减** ⇒ 期望顺序与构造顺序相反）。
    std::vector<size_t> order(static_cast<size_t>(n));
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::vector<double> lamExp(static_cast<size_t>(n), 0.0);
    for (size_t i = 0; i < order.size(); ++i) {
        lamExp[i] = da[i] / db[i];
    }
    std::stable_sort(order.begin(), order.end(),
                     [&lamExp](size_t lhs, size_t rhs) { return lamExp[lhs] < lamExp[rhs]; });
    std::vector<double> lamSorted(static_cast<size_t>(n), 0.0);
    for (size_t k = 0; k < order.size(); ++k) {
        lamSorted[k] = lamExp[order[k]];
    }

    double worstResid = 0.0;
    double worstEig = 0.0;
    for (int32_t k = 0; k < count; ++k) {
        const size_t src = order[static_cast<size_t>(k)];
        const double expect = lamSorted[static_cast<size_t>(k)];
        const double lam = modes[static_cast<size_t>(k)].re;
        worstEig = std::max(worstEig, std::fabs(lam - expect) / std::fabs(expect));
        XF_ASSERT_NEAR(lam, expect, 1.0e-9 * std::fabs(expect));
        XF_ASSERT_EQ(modes[static_cast<size_t>(k)].index, k);
        // ② 逐对验 A·x = λ·B·x（测试侧稠密复算）
        const double* x = vecs + static_cast<size_t>(k) * static_cast<size_t>(n);
        const double res = GeneralizedResidual(a, b, n, x, lam);
        worstResid = std::max(worstResid, res);
        XF_ASSERT_TRUE(res <= tol);
        // ③ xᵀBx = 1
        std::vector<double> bx(static_cast<size_t>(n), 0.0);
        DenseMatVec(b, n, x, bx.data());
        XF_ASSERT_NEAR(DenseDot(x, bx.data(), n), 1.0, 1.0e-12);
        XF_ASSERT_NEAR(modes[static_cast<size_t>(k)].massNorm, 1.0, 1.0e-12);
        // ④ 被测实现自报的残差
        XF_ASSERT_TRUE(modes[static_cast<size_t>(k)].residRel <= tol);
        // ⑥ 方向 = U 的第 src 列（符号无关）：投影 + 正交分量
        double proj = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            proj += x[i] * At(u, n, i, static_cast<int64_t>(src));
        }
        double orth = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double r = x[i] - proj * At(u, n, i, static_cast<int64_t>(src));
            orth += r * r;
        }
        XF_ASSERT_TRUE(std::fabs(std::fabs(proj) - 1.0 / std::sqrt(db[src])) <= 1.0e-9);
        XF_ASSERT_TRUE(std::sqrt(orth) <= 1.0e-9);
    }
    std::printf("  构造性 oracle：最大特征值相对误差 %.3e   最大广义残差 %.3e\n",
                worstEig, worstResid);
    XF_ASSERT_TRUE(worstEig <= 1.0e-9);
    XF_ASSERT_TRUE(worstResid <= tol);

    // ⑤ 同谱：独立稠密广义归约（测试侧 Cholesky + 测试侧 Jacobi）
    Dense cRef;
    XF_REQUIRE_ST("DenseGeneralizedReduce", DenseGeneralizedReduce(a, b, n, cRef)
                                                 ? XF_OK : XF_BAD_PARAM);
    std::vector<double> refVals;
    Dense refVecs;
    JacobiEigen(cRef, n, refVals, refVecs);
    for (int32_t k = 0; k < count; ++k) {
        const double lam = modes[static_cast<size_t>(k)].re;
        const double ref = refVals[static_cast<size_t>(k)];
        XF_ASSERT_NEAR(lam, ref, 1.0e-8 * std::max(1.0, std::fabs(ref)));
    }
    // 同谱的第二个独立口径：**幂和**相等 ⇒ 特征值的多重集相同
    // （Σλ 与 Σλ² 是谱的**不变式** ⇒ 不依赖逐阶配对 ⇒ 比逐阶比更严）。
    double p1Impl = 0.0;
    double p2Impl = 0.0;
    for (int32_t k = 0; k < count; ++k) {
        const double lam = modes[static_cast<size_t>(k)].re;
        p1Impl += lam;
        p2Impl += lam * lam;
    }
    double p1Ref = 0.0;
    double p2Ref = 0.0;
    for (int64_t k = 0; k < n; ++k) {
        const double lam = refVals[static_cast<size_t>(k)];
        p1Ref += lam;
        p2Ref += lam * lam;
    }
    XF_ASSERT_NEAR(p1Impl, p1Ref, 1.0e-10 * std::max(1.0, std::fabs(p1Ref)));
    XF_ASSERT_NEAR(p2Impl, p2Ref, 1.0e-10 * std::max(1.0, std::fabs(p2Ref)));

    XfMat_Destroy(ma);
    XfMat_Destroy(mb);
    XfArena_Destroy(arena);
}

// ══ 用例 2：非构造性问题的同谱 + 逐对残差 ══════════════════════════════════
//
// A = 5 点 Laplacian（对称正定），B = 对角质量阵（逐节点不同）⇒ 广义谱**无
// 解析闭式** ⇒ 必须走「独立稠密广义归约 + 测试侧 Jacobi」这条 oracle。
void CaseDenseIndependentSpectrum()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));

    const int32_t k = 4;
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    // A：5 点 Laplacian（稠密）
    Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t r = 0; r < k; ++r) {
        for (int32_t c = 0; c < k; ++c) {
            const int64_t me = static_cast<int64_t>(r) * k + c;
            At(a, n, me, me) = 4.0;
            if (r > 0) {
                At(a, n, me, me - k) = -1.0;
                At(a, n, me - k, me) = -1.0;
            }
            if (c > 0) {
                At(a, n, me, me - 1) = -1.0;
                At(a, n, me - 1, me) = -1.0;
            }
        }
    }
    // B：逐节点不同的对角质量阵
    Dense b(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(b, n, i, i) = 1.0 + 0.25 * static_cast<double>(i % 5);
    }

    XfMat ma = XF_HANDLE_NULL;
    XfMat mb = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
    XF_REQUIRE_ST("BuildMat(B)", BuildMat(arena, FromDense(b, n), &mb));

    const double tol = 1.0e-10;
    XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, tol);
    XfEigenGeneral* eigen = nullptr;
    XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
    XF_REQUIRE_ST("Solve", XfEigenGeneral_Solve(ma, mb, eigen));

    const XfEigenGeneralMode* modes = nullptr;
    int32_t count = 0;
    XF_REQUIRE_ST("AskModes", XfEigenGeneral_AskModes(eigen, &modes, &count));
    XF_ASSERT_EQ(count, static_cast<int32_t>(n));

    const XfScalar* vecs = nullptr;
    int64_t rows = 0;
    XF_REQUIRE_ST("AskVectors", XfEigenGeneral_AskVectors(eigen, &vecs, &rows));
    XF_ASSERT_EQ(rows, n);

    // 独立稠密广义归约 + 测试侧 Jacobi
    Dense cRef;
    XF_REQUIRE_ST("DenseGeneralizedReduce", DenseGeneralizedReduce(a, b, n, cRef)
                                                 ? XF_OK : XF_BAD_PARAM);
    std::vector<double> refVals;
    Dense refVecs;
    JacobiEigen(cRef, n, refVals, refVecs);

    double worstResid = 0.0;
    for (int32_t kk = 0; kk < count; ++kk) {
        const double lam = modes[static_cast<size_t>(kk)].re;
        const double ref = refVals[static_cast<size_t>(kk)];
        XF_ASSERT_NEAR(lam, ref, 1.0e-7 * std::max(1.0, std::fabs(ref)));
        const double* x = vecs + static_cast<size_t>(kk) * static_cast<size_t>(n);
        const double res = GeneralizedResidual(a, b, n, x, lam);
        worstResid = std::max(worstResid, res);
        XF_ASSERT_TRUE(res <= tol);
    }
    std::printf("  非构造性问题：最大广义残差 %.3e\n", worstResid);
    XF_ASSERT_TRUE(worstResid <= tol);

    XfMat_Destroy(ma);
    XfMat_Destroy(mb);
    XfArena_Destroy(arena);
}

// ══ 用例 3：SPD 闸门（**不定** 与 **半正定** 都必须拒）════════════════════
//
// ⚠ 实测：LDLT 对**不定**矩阵静默通过（返 XF_OK）⇒ 失败语义不能由它承担
//   ⇒ 本用例是「正主元检查」这道闸门的**唯一**防线（不依赖 LDLT 的失败行为）。
void CasePositiveDefiniteGate()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 22, &arena));

    const int64_t n = 4;
    XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, 1.0e-10);
    XfEigenGeneral* eigen = nullptr;
    XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));

    // ① **不定** B（负主元；刻意避开近零主元 ⇒ LDLT 会**静默通过**）
    {
        Dense b(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        At(b, n, 0, 0) = 4.0;
        At(b, n, 1, 0) = 1.0;  At(b, n, 1, 1) = -2.0;
        At(b, n, 2, 1) = 1.0;  At(b, n, 2, 2) = 3.0;
        At(b, n, 3, 2) = 1.0;  At(b, n, 3, 3) = 1.0;
        XfMat mb = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B-indef)", BuildMat(arena, FromDense(b, n), &mb));
        // A 取单位阵（SPD）
        Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(a, n, i, i) = 1.0;
        }
        XfMat ma = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));

        const XfStatus st = XfEigenGeneral_Solve(ma, mb, eigen);
        std::printf("  不定 B 的返回码：%d（期望 %d = XF_LINALG_ILL_COND）\n",
                    static_cast<int>(st), static_cast<int>(XF_LINALG_ILL_COND));
        XF_ASSERT_ST(st, XF_LINALG_ILL_COND);
        // ⚠ **不得**退化成标准问题（实测退化代价 = 100.0% 误差）⇒ 不出参。
        const XfEigenGeneralMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_ST(XfEigenGeneral_AskModes(eigen, &modes, &count), XF_BAD_PARAM);
        XfMat_Destroy(ma);
        XfMat_Destroy(mb);
    }
    // ② **半正定** B（奇异；零主元 ⇒ 分解报 SINGULAR ⇒ 必须翻译成 ILL_COND）
    {
        Dense b(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        At(b, n, 0, 0) = 2.0;
        At(b, n, 1, 1) = 1.0;
        At(b, n, 2, 2) = 0.0;     // 零主元 ⇒ 半正定
        At(b, n, 3, 3) = 1.0;
        At(b, n, 2, 1) = 0.5;
        XfMat mb = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B-psd)", BuildMat(arena, FromDense(b, n), &mb));
        Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(a, n, i, i) = 1.0;
        }
        XfMat ma = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
        const XfStatus st = XfEigenGeneral_Solve(ma, mb, eigen);
        std::printf("  半正定 B 的返回码：%d（期望 %d = XF_LINALG_ILL_COND）\n",
                    static_cast<int>(st), static_cast<int>(XF_LINALG_ILL_COND));
        XF_ASSERT_ST(st, XF_LINALG_ILL_COND);
        XfMat_Destroy(ma);
        XfMat_Destroy(mb);
    }
    // ③ B 声明为**一般矩阵**（不是对称存储）⇒ ILL_COND（冻结头明写）
    {
        Dense b(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(b, n, i, i) = 2.0;
        }
        XfMatDesc desc;
        std::memset(&desc, 0, sizeof(desc));
        desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
        desc.symmetry = XF_MAT_GENERAL;
        desc.valueKind = XF_VALUE_F64;
        desc.rowNums = n;
        desc.rowPtrNums = n + 1;
        desc.colIdxNums = n;
        std::vector<int64_t> rp(static_cast<size_t>(n) + 1, 0);
        std::vector<int32_t> ci(static_cast<size_t>(n), 0);
        for (int64_t i = 0; i < n; ++i) {
            rp[static_cast<size_t>(i) + 1] = i + 1;
            ci[static_cast<size_t>(i)] = static_cast<int32_t>(i);
        }
        desc.rowPtr = rp.data();
        desc.colIdx = ci.data();
        desc.domainNums = 1;
        desc.rowOwner = nullptr;
        XfMat mb = XF_HANDLE_NULL;
        XF_REQUIRE_ST("CreatePattern(B-general)", XfMat_CreatePattern(arena, &desc, &mb));
        void* data = nullptr;
        XF_REQUIRE_ST("XfMat_Data", XfMat_Data(mb, &data));
        const double two = 2.0;
        std::memcpy(data, &two, sizeof(double));
        XF_REQUIRE_ST("XfMat_Assemble", XfMat_Assemble(mb, 0));
        Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(a, n, i, i) = 1.0;
        }
        XfMat ma = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
        const XfStatus st = XfEigenGeneral_Solve(ma, mb, eigen);
        XF_ASSERT_ST(st, XF_LINALG_ILL_COND);
        XfMat_Destroy(ma);
        XfMat_Destroy(mb);
    }
    // ④ **A** 声明为**一般矩阵**（不是对称存储）⇒ `XF_LINALG_SHAPE`
    //    （裁定 128：**调用方前提不满足** ⇒ 把 A 改成对称声明即可继续 ⇒
    //      **不是** FATAL 的 `XF_LINALG_ILL_COND`（那会让宿主「丢弃重建」
    //      一个根本没坏的矩阵）⇒ 与「**B** 未按对称声明」**不同** ⇒ 那是 ILL_COND）
    {
        XfMatDesc desc;
        std::memset(&desc, 0, sizeof(desc));
        desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
        desc.symmetry = XF_MAT_GENERAL;
        desc.valueKind = XF_VALUE_F64;
        desc.rowNums = n;
        desc.rowPtrNums = n + 1;
        desc.colIdxNums = n;
        std::vector<int64_t> rp(static_cast<size_t>(n) + 1, 0);
        std::vector<int32_t> ci(static_cast<size_t>(n), 0);
        for (int64_t i = 0; i < n; ++i) {
            rp[static_cast<size_t>(i) + 1] = i + 1;
            ci[static_cast<size_t>(i)] = static_cast<int32_t>(i);
        }
        desc.rowPtr = rp.data();
        desc.colIdx = ci.data();
        desc.domainNums = 1;
        desc.rowOwner = nullptr;
        XfMat maGen = XF_HANDLE_NULL;
        XF_REQUIRE_ST("CreatePattern(A-general)", XfMat_CreatePattern(arena, &desc, &maGen));
        void* data = nullptr;
        XF_REQUIRE_ST("XfMat_Data(A-general)", XfMat_Data(maGen, &data));
        const double one = 1.0;
        std::memcpy(data, &one, sizeof(double));
        XF_REQUIRE_ST("XfMat_Assemble(A-general)", XfMat_Assemble(maGen, 0));
        Dense bspd(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(bspd, n, i, i) = 2.0;
        }
        XfMat mbSpd = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B-spd)", BuildMat(arena, FromDense(bspd, n), &mbSpd));
        XF_ASSERT_ST(XfEigenGeneral_Solve(maGen, mbSpd, eigen), XF_LINALG_SHAPE);
        XfMat_Destroy(maGen);
        XfMat_Destroy(mbSpd);
    }
    XfArena_Destroy(arena);
}

// ══ 用例 4：病态闸门（**已知 cond₁** 的 B ⇒ 实测 ĉ/真值比值）══════════════
//
// ⚠ `cond₁(B)` 的**精确值**（对角 B 可解析）：`cond₁ = max(d)/min(d)`。
//   `ĉ` 是**下界** ⇒ 可能漏拒 ⇒ 本用例把 `ĉ/真值` 的比值**实测出来**。
void CaseIllConditionedGate()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 22, &arena));

    struct Case {
        const char* name;
        int64_t     n;
        double      dmin;      ///< B 的最小对角元
        double      dmax;      ///< B 的最大对角元
        bool        reject;    ///< 真值 cond₁ > 1e6 ⇒ 必须拒
    };
    const Case cases[] = {
        {"对角 B（n=2）：cond₁=1e7，试验向量命中最小特征方向", 2, 1.0e-7, 1.0, true},
        {"对角 B（n=2）：cond₁=1e4，良态 ⇒ 必须放行", 2, 1.0e-4, 1.0, false},
        {"对角 B（n=4）：cond₁=1e7，±1 交替向量仍命中末分量", 4, 1.0e-7, 1.0, true},
    };
    for (const Case& c : cases) {
        const int64_t n = c.n;
        Dense b(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(b, n, i, i) = c.dmax;
        }
        At(b, n, n - 1, n - 1) = c.dmin;
        const double condTrue = c.dmax / c.dmin;

        XfMat mb = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B)", BuildMat(arena, FromDense(b, n), &mb));
        Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(a, n, i, i) = 1.0;
        }
        XfMat ma = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));

        XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, 1.0e-10);
        XfEigenGeneral* eigen = nullptr;
        XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
        const XfStatus st = XfEigenGeneral_Solve(ma, mb, eigen);
        if (c.reject) {
            XF_ASSERT_ST(st, XF_LINALG_ILL_COND);
        } else {
            XF_ASSERT_ST(st, XF_OK);
        }
        // 被测实现的估计值（`condB`）与真值的比值（漏拒幅度）
        XfEigenGeneralReport report;
        std::memset(&report, 0, sizeof(report));
        report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
        if (XfEigenGeneral_AskReport(eigen, &report) == XF_OK) {
            const double ratio = report.condB / condTrue;
            std::printf("  %-50s 真值 cond₁=%.3e  ĉ=%.3e  比值=%.3e\n",
                        c.name, condTrue, report.condB, ratio);
        } else {
            // ⚠ **失败路径不出参** ⇒ 被拒的 B 其 `ĉ` **不可观测**（只能由
            //   「被拒」这一行为反推 `ĉ > 1e6`）⇒ 这也是契约的一部分。
            std::printf("  %-50s 真值 cond₁=%.3e  ĉ 不可观测（失败路径不出参 ⇒ ĉ > 1e6）\n",
                        c.name, condTrue);
        }
        XfMat_Destroy(ma);
        XfMat_Destroy(mb);
    }
    XfArena_Destroy(arena);

    // ── **漏拒**的量化：真值 cond₁ ≫ 1e6，但 ĉ ≪ 1e6 ⇒ 闸门**放行** ──────
    //
    // 构造：B = Q·diag(1,1,1,1e-9)·Qᵀ，其中 Q 把最小特征方向转到**全部试验
    // 向量都正交**的方向 ⇒ e₁ / 全 1 / ±1 交替在最小特征方向上的分量 ≈ 0 ⇒
    // ĉ ≈ 1 ⇒ 真值 cond₁ = 1e9 却**越过闸门** ⇒ 这就是「下界闸门可能漏拒」的
    // 实测证据（精度保证因此归「逐对广义残差」）。
    {
        XfArena* arena2 = nullptr;
        XF_REQUIRE_ST("Arena_Create(2)", XfArena_Create(1u << 22, &arena2));
        const int64_t n = 4;
        // 构造正交 Q：把 e₃ 转到 w = (0, 1, 0, −1)/√2。
        // ⚠ **w 必须同时正交于三个试验向量**：`e₁ = (1,0,0,0)`（⇒ w₀=0）、
        //   全 1 向量（⇒ w₀+w₁+w₂+w₃=0）、±1 交替向量 `(1,−1,1,−1)`
        //   （⇒ w₀−w₁+w₂−w₃=0）⇒ 解出 `w = (0, 1, 0, −1)/√2`（三式同时成立）。
        const double inv = 1.0 / std::sqrt(2.0);
        const double w[4] = {0.0, inv, 0.0, -inv};
        const double x[4] = {0.0, 0.0, 0.0, 1.0};   // e₃
        Dense q(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            q[static_cast<size_t>(i * n + i)] = 1.0;
        }
        // Householder：`H = I − 2vvᵀ/(vᵀv)`，`v = x − y` ⇒ `H·x = y`（Q = H 对称正交）
        double v[4] = {0.0, 0.0, 0.0, 0.0};
        double vv = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            v[i] = x[i] - w[i];
            vv += v[i] * v[i];
        }
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                q[static_cast<size_t>(i * n + j)] -= (2.0 / vv) * v[i] * v[j];
            }
        }
        std::vector<double> db(static_cast<size_t>(n), 1.0);
        db[static_cast<size_t>(n - 1)] = 1.0e-7;
        const Dense b = MakeSpectral(q, db, n);
        XfMat mb = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B-rot)", BuildMat(arena2, FromDense(b, n), &mb));
        Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(a, n, i, i) = 1.0;
        }
        XfMat ma = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena2, FromDense(a, n), &ma));
        // 归因：若 LDLT 的主元**全正**（SPD 检查会放行）⇒ 本次的判别只可能
        // 来自**病态闸门**（否则就是 SPD 检查的数值假阴性）。
        {
            XfSolverOpts sopt;
            std::memset(&sopt, 0, sizeof(sopt));
            sopt.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
            sopt.kind = XF_DIRECT_LDLT;
            XF_REQUIRE_ST("Factorize(B-rot)", XfMat_Factorize(mb, &sopt, nullptr));
            int32_t allPos = -1;
            double minPivot = 0.0;
            XF_REQUIRE_ST("LdltCheckPositive",
                          XfCsr_LdltCheckPositive(mb, &allPos, &minPivot));
            std::printf("  漏拒量化：真值 cond₁=1.000e+07（最小特征方向与全部试验向量正交）\n");
            std::printf("            LDLT 主元全正=%d（最小主元 %.3e）⇒ SPD 检查会放行\n",
                        allPos, minPivot);
        }
        XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, 1.0e-10);
        XfEigenGeneral* eigen = nullptr;
        XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena2, &opts, &eigen));
        const XfStatus st = XfEigenGeneral_Solve(ma, mb, eigen);
        std::printf("            被测返回码=%d（0 = XF_OK ⇒ **闸门漏拒**；%d = NO_CONVERGE）\n",
                    static_cast<int>(st), static_cast<int>(XF_LINALG_NO_CONVERGE));
        // ⚠ 判据是「**闸门没有拒绝**」⇒ 判真病态的 B **必须**不是 ILL_COND
        //   （下界闸门的诚实边界：可能漏拒 ⇒ 精度保证归逐对广义残差）。
        XF_ASSERT_NE(static_cast<int32_t>(st), static_cast<int32_t>(XF_LINALG_ILL_COND));
        XfEigenGeneralReport report;
        std::memset(&report, 0, sizeof(report));
        report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
        if (XfEigenGeneral_AskReport(eigen, &report) == XF_OK) {
            std::printf("            ĉ=%.3e   ĉ/真值=%.3e  ⇒ **漏拒幅度**\n",
                        report.condB, report.condB / 1.0e7);
        }
        XfMat_Destroy(ma);
        XfMat_Destroy(mb);
        XfArena_Destroy(arena2);
    }

    // ── ④ `ĉ` 与**独立复刻**的估计器对拍（钉住「‖B‖₁ 必须对称补全」）────
    //
    // B = [[2,1,0],[1,3,0],[0,0,1]]（SPD）：它的**非对角**质量落在**行的左半**
    // ⇒ 「按存储求列和」与「对称补全后求列和」给出**不同**的 `‖B‖₁`
    // （3 vs 4）⇒ 这条对拍能抓住「不补全 ⇒ 闸门被放宽」的实现错误。
    {
        XfArena* arena3 = nullptr;
        XF_REQUIRE_ST("Arena_Create(3)", XfArena_Create(1u << 22, &arena3));
        const int64_t n3 = 3;
        Dense b3(static_cast<size_t>(n3) * static_cast<size_t>(n3), 0.0);
        At(b3, n3, 0, 0) = 2.0;
        At(b3, n3, 0, 1) = 1.0;  At(b3, n3, 1, 0) = 1.0;
        At(b3, n3, 1, 1) = 3.0;
        At(b3, n3, 2, 2) = 1.0;
        XfMat mb3 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B3)", BuildMat(arena3, FromDense(b3, n3), &mb3));
        Dense a3(static_cast<size_t>(n3) * static_cast<size_t>(n3), 0.0);
        for (int64_t i = 0; i < n3; ++i) {
            At(a3, n3, i, i) = 1.0;
        }
        XfMat ma3 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A3)", BuildMat(arena3, FromDense(a3, n3), &ma3));
        XfEigenGeneralOpts o3 = MakeOpts(static_cast<int32_t>(n3), 1, 1.0e-10);
        XfEigenGeneral* e3 = nullptr;
        XF_REQUIRE_ST("Create(3)", XfEigenGeneral_Create(arena3, &o3, &e3));
        XF_REQUIRE_ST("Solve(3)", XfEigenGeneral_Solve(ma3, mb3, e3));
        XfEigenGeneralReport r3;
        std::memset(&r3, 0, sizeof(r3));
        r3.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
        XF_REQUIRE_ST("AskReport(3)", XfEigenGeneral_AskReport(e3, &r3));
        const double ref = RefCond1(b3, n3);
        std::printf("  ĉ 对拍：被测 ĉ=%.12e   独立复刻 ĉ=%.12e   比值=%.6f\n",
                    r3.condB, ref, r3.condB / ref);
        XF_ASSERT_NEAR(r3.condB, ref, 1.0e-9 * std::max(1.0, std::fabs(ref)));
        XfMat_Destroy(ma3);
        XfMat_Destroy(mb3);
        XfArena_Destroy(arena3);
    }
}

// ══ 用例 5：失败不出参 + 确定性 ═══════════════════════════════════════════
void CaseFailureNoOutputAndDeterminism()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 22, &arena));

    const int64_t n = 4;
    const Dense u = MakeDct(n);
    std::vector<double> da(static_cast<size_t>(n), 0.0);
    std::vector<double> db(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        da[static_cast<size_t>(i)] = 1.0 + 0.1 * static_cast<double>(i);
        db[static_cast<size_t>(i)] = 1.5 + 0.2 * static_cast<double>(i);
    }
    const Dense a = MakeSpectral(u, da, n);
    const Dense b = MakeSpectral(u, db, n);
    XfMat ma = XF_HANDLE_NULL;
    XfMat mb = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
    XF_REQUIRE_ST("BuildMat(B)", BuildMat(arena, FromDense(b, n), &mb));

    XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, 1.0e-10);
    XfEigenGeneral* eigen = nullptr;
    XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
    XF_REQUIRE_ST("Solve", XfEigenGeneral_Solve(ma, mb, eigen));

    const XfEigenGeneralMode* modes = nullptr;
    int32_t count = 0;
    XF_REQUIRE_ST("AskModes", XfEigenGeneral_AskModes(eigen, &modes, &count));
    const XfScalar* vecs = nullptr;
    int64_t rows = 0;
    XF_REQUIRE_ST("AskVectors", XfEigenGeneral_AskVectors(eigen, &vecs, &rows));

    // 快照（第一次求解的结果）
    std::vector<XfEigenGeneralMode> snapModes(modes, modes + count);
    std::vector<double> snapVecs(vecs, vecs + static_cast<size_t>(n) *
                                                static_cast<size_t>(count));
    XfEigenGeneralReport snapReport;
    std::memset(&snapReport, 0, sizeof(snapReport));
    snapReport.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
    XF_REQUIRE_ST("AskReport", XfEigenGeneral_AskReport(eigen, &snapReport));

    // ── 失败不出参：换成**不定**的 B ⇒ 失败 ⇒ 状态保持原值 ──────────────
    {
        Dense bad(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        At(bad, n, 0, 0) = 4.0;
        At(bad, n, 1, 0) = 1.0;  At(bad, n, 1, 1) = -2.0;
        At(bad, n, 2, 1) = 1.0;  At(bad, n, 2, 2) = 3.0;
        At(bad, n, 3, 2) = 1.0;  At(bad, n, 3, 3) = 1.0;
        XfMat mbad = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B-bad)", BuildMat(arena, FromDense(bad, n), &mbad));
        XF_ASSERT_ST(XfEigenGeneral_Solve(ma, mbad, eigen), XF_LINALG_ILL_COND);
        // 失败 ⇒ 报告保持原值（逐字节）
        XfEigenGeneralReport after;
        std::memset(&after, 0, sizeof(after));
        after.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
        XF_REQUIRE_ST("AskReport(after fail)", XfEigenGeneral_AskReport(eigen, &after));
        XF_ASSERT_EQ(std::memcmp(&after, &snapReport, sizeof(after)), 0);
        // 失败 ⇒ 特征对保持原值
        const XfEigenGeneralMode* modes2 = nullptr;
        int32_t count2 = 0;
        XF_REQUIRE_ST("AskModes(after fail)", XfEigenGeneral_AskModes(eigen, &modes2, &count2));
        XF_ASSERT_EQ(count2, count);
        XF_ASSERT_EQ(std::memcmp(modes2, snapModes.data(),
                                 sizeof(XfEigenGeneralMode) * static_cast<size_t>(count)),
                     0);
        XfMat_Destroy(mbad);
    }

    // ── 确定性：同一输入再解一次 ⇒ **逐位**相同 ────────────────────────
    XF_REQUIRE_ST("Solve#2", XfEigenGeneral_Solve(ma, mb, eigen));
    const XfEigenGeneralMode* modes3 = nullptr;
    int32_t count3 = 0;
    XF_REQUIRE_ST("AskModes#2", XfEigenGeneral_AskModes(eigen, &modes3, &count3));
    XF_ASSERT_EQ(count3, count);
    XF_ASSERT_EQ(std::memcmp(modes3, snapModes.data(),
                             sizeof(XfEigenGeneralMode) * static_cast<size_t>(count)),
                 0);
    const XfScalar* vecs3 = nullptr;
    int64_t rows3 = 0;
    XF_REQUIRE_ST("AskVectors#2", XfEigenGeneral_AskVectors(eigen, &vecs3, &rows3));
    XF_ASSERT_EQ(rows3, rows);
    XF_ASSERT_EQ(std::memcmp(vecs3, snapVecs.data(),
                             snapVecs.size() * sizeof(double)),
                 0);
    // 独立对象 + 独立 Arena ⇒ 同样逐位相同（工作区复用不得影响结果）
    {
        XfArena* arena2 = nullptr;
        XF_REQUIRE_ST("Arena_Create(2)", XfArena_Create(1u << 22, &arena2));
        XfMat ma2 = XF_HANDLE_NULL;
        XfMat mb2 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A2)", BuildMat(arena2, FromDense(a, n), &ma2));
        XF_REQUIRE_ST("BuildMat(B2)", BuildMat(arena2, FromDense(b, n), &mb2));
        XfEigenGeneral* eigen2 = nullptr;
        XF_REQUIRE_ST("Create(2)", XfEigenGeneral_Create(arena2, &opts, &eigen2));
        XF_REQUIRE_ST("Solve(2)", XfEigenGeneral_Solve(ma2, mb2, eigen2));
        const XfEigenGeneralMode* modes4 = nullptr;
        int32_t count4 = 0;
        XF_REQUIRE_ST("AskModes(2)", XfEigenGeneral_AskModes(eigen2, &modes4, &count4));
        XF_ASSERT_EQ(count4, count);
        XF_ASSERT_EQ(std::memcmp(modes4, snapModes.data(),
                                 sizeof(XfEigenGeneralMode) * static_cast<size_t>(count)),
                     0);
        const XfScalar* vecs4 = nullptr;
        int64_t rows4 = 0;
        XF_REQUIRE_ST("AskVectors(2)", XfEigenGeneral_AskVectors(eigen2, &vecs4, &rows4));
        XF_ASSERT_EQ(std::memcmp(vecs4, snapVecs.data(), snapVecs.size() * sizeof(double)),
                     0);
        XfMat_Destroy(ma2);
        XfMat_Destroy(mb2);
        XfArena_Destroy(arena2);
    }

    XfMat_Destroy(ma);
    XfMat_Destroy(mb);
    XfArena_Destroy(arena);
}

// ══ 用例 6：边界与失败码（逐条对冻结头的失败矩阵块）══════════════════════
void CaseBoundaryAndFailureCodes()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 22, &arena));

    // ── Create 的非法参数 ───────────────────────────────────────────────
    {
        XfEigenGeneralOpts opts = MakeOpts(3, 1, 1.0e-10);
        XfEigenGeneral* eigen = nullptr;
        XF_ASSERT_ST(XfEigenGeneral_Create(nullptr, &opts, &eigen), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, nullptr, &eigen), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, &opts, nullptr), XF_BAD_PARAM);
        // structSize 不符
        XfEigenGeneralOpts bad = opts;
        bad.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralOpts)) - 1;
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, &bad, &eigen), XF_BAD_PARAM);
        // howMany ≤ 0
        XfEigenGeneralOpts h0 = opts;
        h0.howMany = 0;
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, &h0, &eigen), XF_BAD_PARAM);
        XfEigenGeneralOpts hneg = opts;
        hneg.howMany = -1;
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, &hneg, &eigen), XF_BAD_PARAM);
        // normalize 越界（枚举式字段）
        XfEigenGeneralOpts nb = opts;
        nb.normalize = 2;
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, &nb, &eigen), XF_BAD_PARAM);
        // 失败 ⇒ 出参槽保持原值（哨兵）
        void* sentinel = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234u));
        XfEigenGeneral* slot = reinterpret_cast<XfEigenGeneral*>(sentinel);
        XF_ASSERT_ST(XfEigenGeneral_Create(arena, &h0, &slot), XF_BAD_PARAM);
        XF_ASSERT_TRUE(reinterpret_cast<void*>(slot) == sentinel);
    }

    XfEigenGeneralOpts opts = MakeOpts(3, 1, 1.0e-10);
    XfEigenGeneral* eigen = nullptr;
    XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));

    // ── 尚未求解 ⇒ Ask* 一律 BAD_PARAM 且不出参 ───────────────────────
    {
        const XfEigenGeneralMode* modes = nullptr;
        int32_t count = -12345;
        XF_ASSERT_ST(XfEigenGeneral_AskModes(eigen, &modes, &count), XF_BAD_PARAM);
        XF_ASSERT_TRUE(modes == nullptr);
        XF_ASSERT_EQ(count, -12345);
        const XfScalar* vecs = nullptr;
        int64_t rows = -12345;
        XF_ASSERT_ST(XfEigenGeneral_AskVectors(eigen, &vecs, &rows), XF_BAD_PARAM);
        XF_ASSERT_TRUE(vecs == nullptr);
        XF_ASSERT_EQ(rows, -12345);
        XfEigenGeneralReport report;
        std::memset(&report, 0x5A, sizeof(report));
        report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
        XF_ASSERT_ST(XfEigenGeneral_AskReport(eigen, &report), XF_BAD_PARAM);
        // 报告保持原值（哨兵）
        XF_ASSERT_EQ(static_cast<int>(report.converged), 0x5A5A5A5A);
    }
    // ── Ask* 的 NULL 入参 ────────────────────────────────────────────────
    {
        const XfEigenGeneralMode* modes = nullptr;
        XF_ASSERT_ST(XfEigenGeneral_AskModes(nullptr, &modes, nullptr), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigenGeneral_AskModes(eigen, nullptr, nullptr), XF_BAD_PARAM);
        const XfScalar* vecs = nullptr;
        XF_ASSERT_ST(XfEigenGeneral_AskVectors(nullptr, &vecs, nullptr), XF_BAD_PARAM);
        XfEigenGeneralReport report;
        std::memset(&report, 0, sizeof(report));
        XF_ASSERT_ST(XfEigenGeneral_AskReport(nullptr, &report), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigenGeneral_AskReport(eigen, nullptr), XF_BAD_PARAM);
        // report 的 structSize 不符 ⇒ BAD_PARAM 且**不写** report
        std::memset(&report, 0x5A, sizeof(report));
        report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport)) + 4;
        XF_ASSERT_ST(XfEigenGeneral_AskReport(eigen, &report), XF_BAD_PARAM);
        XF_ASSERT_EQ(static_cast<int>(report.converged), 0x5A5A5A5A);
    }
    // ── Solve 的 NULL 入参 ───────────────────────────────────────────────
    {
        const int64_t n = 3;
        Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            At(a, n, i, i) = 2.0;
        }
        XfMat ma = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
        XF_ASSERT_ST(XfEigenGeneral_Solve(XF_HANDLE_NULL, ma, eigen), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigenGeneral_Solve(ma, XF_HANDLE_NULL, eigen), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigenGeneral_Solve(ma, ma, nullptr), XF_BAD_PARAM);
        // 阶数不匹配 ⇒ XF_LINALG_SHAPE
        Dense b2(static_cast<size_t>(n + 1) * static_cast<size_t>(n + 1), 0.0);
        for (int64_t i = 0; i <= n; ++i) {
            At(b2, n + 1, i, i) = 2.0;
        }
        XfMat mb2 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(B2)", BuildMat(arena, FromDense(b2, n + 1), &mb2));
        XF_ASSERT_ST(XfEigenGeneral_Solve(ma, mb2, eigen), XF_LINALG_SHAPE);
        // n == 0（0 阶矩阵）：若稀疏层允许建出 ⇒ Solve 必须判「维数非法」
        {
            XfMatDesc d0;
            std::memset(&d0, 0, sizeof(d0));
            d0.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
            d0.symmetry = XF_MAT_SYMMETRIC;
            d0.valueKind = XF_VALUE_F64;
            d0.rowNums = 0;
            d0.rowPtrNums = 1;
            d0.colIdxNums = 0;
            const int64_t rp0[1] = {0};
            const int32_t ci0[1] = {0};
            d0.rowPtr = rp0;
            d0.colIdx = ci0;
            d0.domainNums = 1;
            d0.rowOwner = nullptr;
            XfMat m0 = XF_HANDLE_NULL;
            const XfStatus cst = XfMat_CreatePattern(arena, &d0, &m0);
            if (cst == XF_OK) {
                XF_ASSERT_ST(XfEigenGeneral_Solve(m0, m0, eigen), XF_BAD_PARAM);
                XfMat_Destroy(m0);
            } else {
                std::printf("  n==0：稀疏层拒绝建 0 阶矩阵（码 %d）⇒ 该边界在本层不可达\n",
                            static_cast<int>(cst));
            }
        }
        XfMat_Destroy(ma);
        XfMat_Destroy(mb2);
    }
    XfArena_Destroy(arena);
}

// ══ 用例 7：`normalize` 的**真切换**与 `howMany < n` 的子集语义 ══════════════
//
// 冻结头承诺：`normalize == 1` ⇒ B-内积归一（xᵀBx = 1）；`normalize == 0` ⇒
// **欧氏 2-范数**归一（‖x‖₂ = 1）⇒ `massNorm` 回显实测的 xᵀBx（一般 ≠ 1）。
// ⚠ `Eigen.h` 的 `normalize` 是**死选项**（实现一律按欧氏归一）⇒ 本头必须
//   **真的**切换 ⇒ 这里两条口径都要验。
void CaseNormalizeSwitchAndHowMany()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));

    const int64_t n = 6;
    const Dense u = MakeDct(n);
    std::vector<double> da(static_cast<size_t>(n), 0.0);
    std::vector<double> db(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        da[static_cast<size_t>(i)] = 1.0 + 0.1 * static_cast<double>(i);
        db[static_cast<size_t>(i)] = 2.0 + 0.3 * static_cast<double>(i);
    }
    const Dense a = MakeSpectral(u, da, n);
    const Dense b = MakeSpectral(u, db, n);
    XfMat ma = XF_HANDLE_NULL;
    XfMat mb = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
    XF_REQUIRE_ST("BuildMat(B)", BuildMat(arena, FromDense(b, n), &mb));

    // 期望谱（升序）
    std::vector<double> lamAll(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        lamAll[static_cast<size_t>(i)] = da[static_cast<size_t>(i)] / db[static_cast<size_t>(i)];
    }
    std::sort(lamAll.begin(), lamAll.end());

    // ── ① `normalize == 0`（欧氏 2-范数）+ `howMany = 3 < n` ─────────────
    {
        XfEigenGeneralOpts opts = MakeOpts(3, 0, 1.0e-10);
        XfEigenGeneral* eigen = nullptr;
        XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
        XF_REQUIRE_ST("Solve", XfEigenGeneral_Solve(ma, mb, eigen));
        const XfEigenGeneralMode* modes = nullptr;
        int32_t count = 0;
        XF_REQUIRE_ST("AskModes", XfEigenGeneral_AskModes(eigen, &modes, &count));
        XF_ASSERT_EQ(count, 3);   // 子集语义：只交付请求的 3 对
        const XfScalar* vecs = nullptr;
        int64_t rows = 0;
        XF_REQUIRE_ST("AskVectors", XfEigenGeneral_AskVectors(eigen, &vecs, &rows));
        XF_ASSERT_EQ(rows, n);
        XfEigenGeneralReport report;
        std::memset(&report, 0, sizeof(report));
        report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
        XF_REQUIRE_ST("AskReport", XfEigenGeneral_AskReport(eigen, &report));
        XF_ASSERT_EQ(report.requested, 3);
        XF_ASSERT_EQ(report.converged, 3);
        for (int32_t k = 0; k < count; ++k) {
            const double lam = modes[static_cast<size_t>(k)].re;
            // 前 3 小的期望谱
            XF_ASSERT_NEAR(lam, lamAll[static_cast<size_t>(k)],
                           1.0e-9 * std::fabs(lamAll[static_cast<size_t>(k)]));
            const double* x = vecs + static_cast<size_t>(k) * static_cast<size_t>(n);
            // ② 欧氏 2-范数归一（**不是** B-内积）
            XF_ASSERT_NEAR(DenseNorm2(x, n), 1.0, 1.0e-12);
            // ③ `massNorm` 回显**实测**的 xᵀBx（一般 ≠ 1）
            std::vector<double> bx(static_cast<size_t>(n), 0.0);
            DenseMatVec(b, n, x, bx.data());
            const double mn = DenseDot(x, bx.data(), n);
            XF_ASSERT_NEAR(modes[static_cast<size_t>(k)].massNorm, mn, 1.0e-12);
            // ④ 残差仍 ≤ tol（归一口径不改变「是特征向量」这件事）
            XF_ASSERT_TRUE(GeneralizedResidual(a, b, n, x, lam) <= 1.0e-10);
        }
        // ⑤ 报告的最差残差与自报一致
        XF_ASSERT_TRUE(report.residRel <= 1.0e-10);
    }
    // ── ② `normalize == 1`（B-内积）：xᵀBx = 1（与 ① 形成对照）────────────
    {
        XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, 1.0e-10);
        XfEigenGeneral* eigen = nullptr;
        XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
        XF_REQUIRE_ST("Solve", XfEigenGeneral_Solve(ma, mb, eigen));
        const XfEigenGeneralMode* modes = nullptr;
        int32_t count = 0;
        XF_REQUIRE_ST("AskModes", XfEigenGeneral_AskModes(eigen, &modes, &count));
        const XfScalar* vecs = nullptr;
        int64_t rows = 0;
        XF_REQUIRE_ST("AskVectors", XfEigenGeneral_AskVectors(eigen, &vecs, &rows));
        for (int32_t k = 0; k < count; ++k) {
            const double* x = vecs + static_cast<size_t>(k) * static_cast<size_t>(n);
            std::vector<double> bx(static_cast<size_t>(n), 0.0);
            DenseMatVec(b, n, x, bx.data());
            XF_ASSERT_NEAR(DenseDot(x, bx.data(), n), 1.0, 1.0e-12);
            // 欧氏范数**不**为 1（否则两条口径就没分开）
            XF_ASSERT_TRUE(std::fabs(DenseNorm2(x, n) - 1.0) > 1.0e-6);
        }
    }
    XfMat_Destroy(ma);
    XfMat_Destroy(mb);
    XfArena_Destroy(arena);
}

// ══ 用例 8：容差收紧 ⇒ 标准问题段「未达容差」的码语义 ═════════════════════
//
// 冻结头：「归约后的标准问题未达容差返回 `XF_LINALG_NO_CONVERGE`」⇒ 容差收到
// 1e-18（实测逐对残差 ~1e-15）⇒ **每一对都超差** ⇒ 必须报 NO_CONVERGE 且
// 收敛数 = 0 ⇒ 这条判据同时钉住「残差判据真的在用」（去掉它 ⇒ 会恒报 OK）。
void CaseTightTolerance()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));
    const int64_t n = 6;
    const Dense u = MakeDct(n);
    std::vector<double> da(static_cast<size_t>(n), 0.0);
    std::vector<double> db(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        da[static_cast<size_t>(i)] = 1.0 + 0.1 * static_cast<double>(i);
        db[static_cast<size_t>(i)] = 2.0 + 0.3 * static_cast<double>(i);
    }
    const Dense a = MakeSpectral(u, da, n);
    const Dense b = MakeSpectral(u, db, n);
    XfMat ma = XF_HANDLE_NULL;
    XfMat mb = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(A)", BuildMat(arena, FromDense(a, n), &ma));
    XF_REQUIRE_ST("BuildMat(B)", BuildMat(arena, FromDense(b, n), &mb));

    XfEigenGeneralOpts opts = MakeOpts(static_cast<int32_t>(n), 1, 1.0e-18);
    XfEigenGeneral* eigen = nullptr;
    XF_REQUIRE_ST("Create", XfEigenGeneral_Create(arena, &opts, &eigen));
    const XfStatus st = XfEigenGeneral_Solve(ma, mb, eigen);
    std::printf("  容差 1e-18 的返回码：%d（期望 %d = XF_LINALG_NO_CONVERGE）\n",
                static_cast<int>(st), static_cast<int>(XF_LINALG_NO_CONVERGE));
    XF_ASSERT_ST(st, XF_LINALG_NO_CONVERGE);
    XfEigenGeneralReport report;
    std::memset(&report, 0, sizeof(report));
    report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
    XF_REQUIRE_ST("AskReport", XfEigenGeneral_AskReport(eigen, &report));
    XF_ASSERT_EQ(report.requested, static_cast<int32_t>(n));
    XF_ASSERT_EQ(report.converged, 0);
    // ⚠ 报告的 `residRel` 仍如实回显**最差**残差（未达容差的事实可见）
    XF_ASSERT_TRUE(report.residRel > 1.0e-18);
    const XfEigenGeneralMode* modes = nullptr;
    int32_t count = -1;
    XF_REQUIRE_ST("AskModes", XfEigenGeneral_AskModes(eigen, &modes, &count));
    XF_ASSERT_EQ(count, 0);   // 未达容差的特征对**不交付**
    XfMat_Destroy(ma);
    XfMat_Destroy(mb);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出（docs/DEFECTS/D-01 §D-01-C）
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 对称广义特征对求解对账 ==\n");
    CaseConstructiveOracle();
    CaseDenseIndependentSpectrum();
    CasePositiveDefiniteGate();
    CaseIllConditionedGate();
    CaseFailureNoOutputAndDeterminism();
    CaseBoundaryAndFailureCodes();
    CaseNormalizeSwitchAndHowMany();
    CaseTightTolerance();
    XfTest::Report("LinalgEigenGeneral");
    return XfTest::FailCount();
}
