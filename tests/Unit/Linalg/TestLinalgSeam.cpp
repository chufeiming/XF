/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestLinalgSeam.cpp
 *  模块:   tests / unit / linalg（L2 层内接缝）
 *  职责:   层内三角施加接缝（`XfCsr_LdltApplyRaw` / `XfCsr_LdltCheckPositive`）
 *          的**逐条对账**：置换透明 + 折入 `D^{1/2}` + 失败码 + 确定性
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **接缝在层内私有头**（`src/Linalg/LinalgInternal.h`）⇒ 公共面零变化
 *      ⇒ 本套件**直接声明**这两个层内符号（与 `TestSparse.cpp` /
 *      `TestSolve.cpp` 同款做法），不经公共面。⚠ 测试层**不得** include
 *      私有头（lint L001 的路径感知分支：私有头只许 `src/` 下引用）。
 *
 *      **oracle 全独立**（ADR-0024）：稠密 Cholesky、稠密三角解、稠密求逆、
 *      稠密 Jacobi 特征分解**全部在本文件内现写**；输入是**按坐标公式独立
 *      构造**的稠密矩阵 ⇒ 与被测实现不共享任何代码路径。
 *
 *      **判据不是残差抽查**（D-10 裁定 120 登记项 4①）：
 *      ① 两个算子与「稠密参考算子」**逐元素**比（不是抽查若干项）；
 *      ② `C = Op⁻¹·A·Op⁻ᵀ` 的**谱**与**独立稠密广义归约**的谱比；
 *      ③ **逐对**验 `A·x = λ·B·x`（每个特征向量都验，不是抽样）。
 *
 *      **参考算子怎么来的**（可证的关系基线，不是记下来的魔法数）：
 *      XF 的因子约定是 `P·A·Pᵀ = L·D·Lᵀ` ⇒ `Lc = L·D^{1/2}` 是 `P·A·Pᵀ` 的
 *      **Cholesky 因子**（下三角、对角正）⇒ 稠密参考算子可**独立算出来**：
 *      `M_ref = Pᵀ·chol(P·B·Pᵀ)⁻¹·P`、`N_ref = Pᵀ·chol(P·B·Pᵀ)⁻ᵀ·P`。
 *      置换 `P` 取自**公共面的排序入口**（`XfOrder_AskPerm` + `XF_ORDER_AMD`，
 *      与实现内部 `MakePermutation` 走同一条路径）⇒ 参考链**不依赖被测实现**。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/sparse、xf/linalg/ordering、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 120 采信①的接缝实现批次验收）
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Ordering.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"

#include "Assert.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── 层内接缝（定义于 src/Linalg/Solve/Solve.cpp）──────────────────────────
// ⚠ 签名须与 `src/Linalg/LinalgInternal.h` 的声明**逐字一致**（层内私有头
//   不入公共面 ⇒ 测试层**不得** include 它，见 lint L001 的路径感知分支）。
extern "C" {
XfStatus XfCsr_LdltApplyRaw(XfMat mat, int32_t op, const double* x, double* y,
                            double* work, int64_t n);
XfStatus XfCsr_LdltCheckPositive(XfMat mat, int32_t* allPositive, double* minPivot);
}

namespace {

// ══ 前置条件判码宏（与 TestSolve.cpp 同款）═══════════════════════════════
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

/// 稠密阵（行主序 n×n）
using Dense = std::vector<double>;

/// 稠密阵下标
inline size_t Ix(int64_t n, int64_t i, int64_t j)
{
    return static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j);
}

/// 取稠密阵元素（可写）
inline double& At(Dense& a, int64_t n, int64_t i, int64_t j)
{
    return a[Ix(n, i, j)];
}

/// 取稠密阵元素（只读）
inline double At(const Dense& a, int64_t n, int64_t i, int64_t j)
{
    return a[Ix(n, i, j)];
}

/// 稠密阵的 ∞ 范数（行和的最大值）
double DenseInfNorm(const Dense& a, int64_t n)
{
    double mx = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += std::fabs(At(a, n, i, j));
        }
        if (s > mx) {
            mx = s;
        }
    }
    return mx;
}

/// 两个稠密阵的最大逐元素差
double DenseMaxDiff(const Dense& a, const Dense& b, int64_t n)
{
    double mx = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(At(a, n, i, j) - At(b, n, i, j));
            if (d > mx) {
                mx = d;
            }
        }
    }
    return mx;
}

/// 稠密矩阵乘：C = A·B
Dense DenseMul(const Dense& a, const Dense& b, int64_t n)
{
    Dense c(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t k = 0; k < n; ++k) {
            const double aik = At(a, n, i, k);
            if (aik == 0.0) {
                continue;
            }
            for (int64_t j = 0; j < n; ++j) {
                At(c, n, i, j) += aik * At(b, n, k, j);
            }
        }
    }
    return c;
}

/// 稠密矩阵转置
Dense DenseTranspose(const Dense& a, int64_t n)
{
    Dense t(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            At(t, n, i, j) = At(a, n, j, i);
        }
    }
    return t;
}

/// 稠密矩阵乘向量：y = A·x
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

/// 稠密 Cholesky（a = R·Rᵀ，**就地**分解下三角）；false = 不是正定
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

/// 下三角阵的**稠密逆**（逐列前代）
Dense TriInverse(const Dense& l, int64_t n)
{
    Dense inv(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    std::vector<double> e(static_cast<size_t>(n), 0.0);
    std::vector<double> z(static_cast<size_t>(n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            e[static_cast<size_t>(i)] = (i == j) ? 1.0 : 0.0;
        }
        TriForward(l, n, e.data(), z.data());
        for (int64_t i = 0; i < n; ++i) {
            At(inv, n, i, j) = z[static_cast<size_t>(i)];
        }
    }
    return inv;
}

/// 稠密求逆（**稠密 Cholesky + 三角解**；只对正定阵有意义）
///
/// ⚠ `B = R·Rᵀ` ⇒ `B⁻¹ = R⁻ᵀ·R⁻¹` ⇒ 逐列做法是「先前代解 `R·z = e_j`、
///   再回代解 `Rᵀ·y = z`」⇒ `y = B⁻¹·e_j`。
/// ⚠ 返回的是**稠密逆**，用来当 oracle；被测实现走的是稀疏 LDLᵀ 路径。
Dense DenseInverseSpd(const Dense& a, int64_t n)
{
    Dense r = a;
    DenseCholesky(r, n);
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

/// 稠密 Jacobi 特征分解（**对称阵**；循环消去法）
///
/// @param[in,out] a    对称阵（**就地**分解；结束后对角为特征值）。
/// @param[out]    vals 特征值（**未排序**；由调用方排序）。
/// @param[out]    vecs 特征向量（**列**为特征向量：第 i 列对应 vals[i]）。
void JacobiEigen(Dense& a, int64_t n, std::vector<double>& vals, Dense& vecs)
{
    vecs.assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(vecs, n, i, i) = 1.0;
    }
    for (int32_t sweep = 0; sweep < 100; ++sweep) {
        double off = 0.0;
        for (int64_t p = 0; p < n; ++p) {
            for (int64_t q = p + 1; q < n; ++q) {
                const double v = At(a, n, p, q);
                off += v * v;
            }
        }
        if (off <= 1e-28) {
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
}

// ══ 测试基 ═════════════════════════════════════════════════════════════════

/// 对称矩阵的下三角存储（XF_MAT_SYMMETRIC 契约）
struct SymSparse {
    int64_t               n = 0;
    std::vector<int64_t>  rowPtr;
    std::vector<int32_t>  colIdx;
    std::vector<double>   val;      ///< 与 colIdx 同序（**下三角**）
};

/// k×k 网格的 5 点 Laplacian（**只存下三角**；SPD）
SymSparse MakeGrid(int32_t k)
{
    SymSparse sp;
    sp.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    sp.rowPtr.push_back(0);
    for (int32_t r = 0; r < k; ++r) {
        for (int32_t c = 0; c < k; ++c) {
            const int64_t me = static_cast<int64_t>(r) * static_cast<int64_t>(k) +
                               static_cast<int64_t>(c);
            if (r > 0) {   // 上邻居（行号更小 ⇒ 下三角里的那一半）
                sp.colIdx.push_back(static_cast<int32_t>(me - static_cast<int64_t>(k)));
                sp.val.push_back(-1.0);
            }
            if (c > 0) {   // 左邻居（同行的更小列号）
                sp.colIdx.push_back(static_cast<int32_t>(me - 1));
                sp.val.push_back(-1.0);
            }
            sp.colIdx.push_back(static_cast<int32_t>(me));
            sp.val.push_back(4.0);
            sp.rowPtr.push_back(static_cast<int64_t>(sp.colIdx.size()));
        }
    }
    return sp;
}

/// 不定对称矩阵（下三角存储）：主元里**有负的** ⇒ B 非 SPD
///
/// ⚠ 选值刻意避开近零主元：XF 的分解判零是**相对**阈值（`1e-14·maxAbs`）
///   ⇒ 负主元**不会**让分解失败（判零只看 `|piv|`）⇒ 本矩阵能**分解成功**
///   ⇒ 接缝才有「因子在、但主元非正」这一状态可测。
SymSparse MakeIndefinite()
{
    SymSparse sp;
    sp.n = 4;
    // 下三角：行 0: [0]=4 ；行 1: [0]=1,[1]=-2 ；行 2: [1]=1,[2]=3 ；行 3: [2]=1,[3]=1
    const int64_t rp[5] = {0, 1, 3, 5, 6};
    const int32_t ci[6] = {0, 0, 1, 1, 2, 2};
    const double vv[6] = {4.0, 1.0, -2.0, 1.0, 3.0, 1.0};
    sp.rowPtr.assign(rp, rp + 5);
    sp.colIdx.assign(ci, ci + 6);
    sp.val.assign(vv, vv + 6);
    return sp;
}

/// 稠密对称补全（下三角 → 完整 n×n）
Dense DenseSym(const SymSparse& sp)
{
    Dense a(static_cast<size_t>(sp.n) * static_cast<size_t>(sp.n), 0.0);
    for (int64_t i = 0; i < sp.n; ++i) {
        const int64_t b = sp.rowPtr[static_cast<size_t>(i)];
        const int64_t e = sp.rowPtr[static_cast<size_t>(i) + 1];
        for (int64_t t = b; t < e; ++t) {
            const int64_t j = sp.colIdx[static_cast<size_t>(t)];
            const double v = sp.val[static_cast<size_t>(t)];
            At(a, sp.n, i, j) = v;
            At(a, sp.n, j, i) = v;   // 对称补全
        }
    }
    return a;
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

/// 求解选项（直解、无填充满限、无内存上限）
XfSolverOpts MakeOpts(XfSolverKind kind)
{
    XfSolverOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    o.kind = kind;
    o.iterativeMax = 0;
    o.iterativeTol = 1e-8;
    o.fillLimit = 0;
    o.memoryLimitBytes = 0;
    o.reuseSymbolic = 0;
    return o;
}

/// 用接缝施加算子（`op=0` ⇒ `Lc⁻¹`；`op=1` ⇒ `Lc⁻ᵀ`），**原序**
XfStatus ApplyOp(XfMat mat, int32_t op, const std::vector<double>& x,
                 std::vector<double>& y)
{
    const int64_t n = static_cast<int64_t>(x.size());
    std::vector<double> work(static_cast<size_t>(n), 0.0);
    y.assign(static_cast<size_t>(n), 0.0);
    return XfCsr_LdltApplyRaw(mat, op, x.data(), y.data(), work.data(), n);
}

/// 把算子作用成稠密矩阵（第 j 列 = 算子作用在 e_j 上）
Dense ApplyOpDense(XfMat mat, int32_t op, int64_t n)
{
    Dense m(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    std::vector<double> e(static_cast<size_t>(n), 0.0);
    std::vector<double> r;
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            e[static_cast<size_t>(i)] = (i == j) ? 1.0 : 0.0;
        }
        ApplyOp(mat, op, e, r);
        for (int64_t i = 0; i < n; ++i) {
            At(m, n, i, j) = r[static_cast<size_t>(i)];
        }
    }
    return m;
}

/// 取矩阵的 AMD 置换（**公共面排序入口**；与实现内部同一条路径）
///
/// ⚠ 排序句柄是「存放 impl 指针的槽位」⇒ Create 与 Ask 必须传**同一个槽位
///   地址**；置换数组住在排序自己的 Arena 上 ⇒ **取出后立刻拷贝**。
bool AskAmdPerm(XfArena* arena, XfMat mat, int64_t n, std::vector<int32_t>& perm)
{
    void* slot = nullptr;
    XfOrdering* handle = static_cast<XfOrdering*>(static_cast<void*>(&slot));
    if (XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, handle) != XF_OK) {
        return false;
    }
    const int32_t* p = nullptr;
    const int32_t* ip = nullptr;
    if (XfOrder_AskPerm(handle, &p, &ip) != XF_OK || p == nullptr) {
        return false;
    }
    perm.assign(p, p + n);
    return true;
}

/// 置换作用（`perm[new] = old`）：pv = P·v
std::vector<double> Permute(const std::vector<int32_t>& perm,
                            const std::vector<double>& v)
{
    const int64_t n = static_cast<int64_t>(v.size());
    std::vector<double> pv(static_cast<size_t>(n), 0.0);
    for (int64_t k = 0; k < n; ++k) {
        pv[static_cast<size_t>(k)] =
            v[static_cast<size_t>(perm[static_cast<size_t>(k)])];
    }
    return pv;
}

/// 置换作用：pv = Pᵀ·v
std::vector<double> PermuteT(const std::vector<int32_t>& perm,
                             const std::vector<double>& v)
{
    const int64_t n = static_cast<int64_t>(v.size());
    std::vector<double> pv(static_cast<size_t>(n), 0.0);
    for (int64_t k = 0; k < n; ++k) {
        pv[static_cast<size_t>(perm[static_cast<size_t>(k)])] = v[static_cast<size_t>(k)];
    }
    return pv;
}

/// 参考算子：`M_ref = Pᵀ·chol(P·B·Pᵀ)⁻¹·P`（op=0）/ `N_ref = Pᵀ·chol(P·B·Pᵀ)⁻ᵀ·P`（op=1）
///
/// ⚠ 关系基线：XF 的因子满足 `P·B·Pᵀ = L·D·Lᵀ` ⇒ `Lc = L·D^{1/2}` 就是
///   `P·B·Pᵀ` 的 Cholesky 因子（下三角、对角正）⇒ 参考算子可独立算出。
void RefOperators(const Dense& b, const std::vector<int32_t>& perm, int64_t n,
                  Dense& mRef, Dense& nRef)
{
    // P·B·Pᵀ（置换约定 perm[new] = old ⇒ (P·B·Pᵀ)[i][j] = B[perm[i]][perm[j]]）
    Dense pbp(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            At(pbp, n, i, j) = At(b, n, perm[static_cast<size_t>(i)],
                                 perm[static_cast<size_t>(j)]);
        }
    }
    Dense lc = pbp;
    DenseCholesky(lc, n);   // lc = chol(P·B·Pᵀ)（下三角）
    mRef.assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    nRef.assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    std::vector<double> e(static_cast<size_t>(n), 0.0);
    std::vector<double> t(static_cast<size_t>(n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            e[static_cast<size_t>(i)] = (i == j) ? 1.0 : 0.0;
        }
        // op=0：P·v → 前代（chol⁻¹）→ Pᵀ
        const std::vector<double> pv0 = Permute(perm, e);
        TriForward(lc, n, pv0.data(), t.data());
        const std::vector<double> z0 = PermuteT(perm, t);
        for (int64_t i = 0; i < n; ++i) {
            At(mRef, n, i, j) = z0[static_cast<size_t>(i)];
        }
        // op=1：P·v → 回代（chol⁻ᵀ）→ Pᵀ
        const std::vector<double> pv1 = Permute(perm, e);
        TriBackwardT(lc, n, pv1.data(), t.data());
        const std::vector<double> z1 = PermuteT(perm, t);
        for (int64_t i = 0; i < n; ++i) {
            At(nRef, n, i, j) = z1[static_cast<size_t>(i)];
        }
    }
}

/// 确定性伪随机向量（与实现的任何随机源无关）
std::vector<double> FillVec(int64_t n, double seed)
{
    std::vector<double> v(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        const double t = static_cast<double>((i * 37 + 11) % 23) / 7.0 + seed;
        v[static_cast<size_t>(i)] = 1.0 + t;
    }
    return v;
}

// ══ 用例 1：算子与稠密参考**逐元素**对拍（置换透明 + 折入 D^{1/2}）══════
//
// 判据（全部独立 oracle）：
//   ① `Op⁻¹` 与 `M_ref`、`Op⁻ᵀ` 与 `N_ref` **逐元素**相等（参考算子由
//      「公共面 AMD 置换 + 本文件自写的稠密 Cholesky」独立算出）；
//   ② `Op⁻¹·B·Op⁻ᵀ = I`（**同时**证伪「漏折 D^{1/2}」与「不处理置换」两种错法）；
//   ③ `B⁻¹x` 与**稠密求逆**结果一致；
//   ④ 置换非平凡 ⇒ 算子与「不处理置换」的稠密参考**不同**（置换会改变结果）。
void CaseOperatorAgainstDenseOracle()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 22, &arena));

    const SymSparse sp = MakeGrid(5);
    const int64_t n = sp.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, &mat));

    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    XF_REQUIRE_ST("XfMat_Factorize", XfMat_Factorize(mat, &opts, nullptr));

    // ── 公共面取 AMD 置换（参考链的第一步，不依赖被测实现）──────────────
    // ⚠ 单独的小 Arena：与实现内部 `MakePermutation` 的临时 Arena 同尺寸，
    //   ⇒ 两边的排序条件一致。
    XfArena* ordArena = nullptr;
    XF_REQUIRE_ST("Arena_Create(ord)", XfArena_Create(64u * 1024u, &ordArena));
    std::vector<int32_t> perm;
    XF_REQUIRE_ST("AskAmdPerm", AskAmdPerm(ordArena, mat, n, perm) ? XF_OK : XF_BAD_PARAM);
    XfArena_Destroy(ordArena);
    bool identity = true;
    for (int64_t k = 0; k < n; ++k) {
        if (perm[static_cast<size_t>(k)] != static_cast<int32_t>(k)) {
            identity = false;
        }
    }
    std::printf("  AMD 置换非平凡（identity = %s）\n", identity ? "是" : "否");
    XF_ASSERT_FALSE(identity);   // 前置条件：因子确实被置换过

    // ── 稠密参考算子 ────────────────────────────────────────────────────
    const Dense b = DenseSym(sp);
    Dense mRef;
    Dense nRef;
    RefOperators(b, perm, n, mRef, nRef);

    // ── 被测算子（稠密化）──────────────────────────────────────────────
    const Dense mSeam = ApplyOpDense(mat, 0, n);
    const Dense nSeam = ApplyOpDense(mat, 1, n);

    const double scale = std::max(DenseInfNorm(mRef, n), DenseInfNorm(nRef, n));
    const double dm = DenseMaxDiff(mSeam, mRef, n) / scale;
    const double dn = DenseMaxDiff(nSeam, nRef, n) / scale;
    std::printf("  算子逐元素相对差：op=0 %.3e   op=1 %.3e\n", dm, dn);
    XF_ASSERT_TRUE(dm < 1e-11);
    XF_ASSERT_TRUE(dn < 1e-11);

    // ── ② `Op⁻¹·B·Op⁻ᵀ = I` ───────────────────────────────────────────
    //   ⇒ 若实现漏折 `D^{1/2}`（用了裸 `L`）或漏处理置换 `P`，此处必然不成立。
    Dense eye(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        At(eye, n, i, i) = 1.0;
    }
    Dense eOp(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    {
        std::vector<double> e(static_cast<size_t>(n), 0.0);
        std::vector<double> u;
        std::vector<double> w(static_cast<size_t>(n), 0.0);
        std::vector<double> r;
        for (int64_t j = 0; j < n; ++j) {
            for (int64_t i = 0; i < n; ++i) {
                e[static_cast<size_t>(i)] = (i == j) ? 1.0 : 0.0;
            }
            ApplyOp(mat, 1, e, u);
            DenseMatVec(b, n, u.data(), w.data());
            ApplyOp(mat, 0, w, r);
            for (int64_t i = 0; i < n; ++i) {
                At(eOp, n, i, j) = r[static_cast<size_t>(i)];
            }
        }
    }
    const double dEye = DenseMaxDiff(eOp, eye, n);
    std::printf("  Op⁻¹·B·Op⁻ᵀ 与单位阵的最大差 = %.3e\n", dEye);
    XF_ASSERT_TRUE(dEye < 1e-11);

    // ── ③ `B⁻¹x` 与稠密求逆一致（先 op=0 再 op=1）────────────────────
    const Dense bInv = DenseInverseSpd(b, n);
    const std::vector<double> x = FillVec(n, 0.25);
    std::vector<double> t;
    std::vector<double> y;
    XF_REQUIRE_ST("ApplyOp0", ApplyOp(mat, 0, x, t));
    XF_REQUIRE_ST("ApplyOp1", ApplyOp(mat, 1, t, y));
    std::vector<double> ref(static_cast<size_t>(n), 0.0);
    DenseMatVec(bInv, n, x.data(), ref.data());
    double err = 0.0;
    double refNorm = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double d = std::fabs(y[static_cast<size_t>(i)] - ref[static_cast<size_t>(i)]);
        if (d > err) {
            err = d;
        }
        refNorm += std::fabs(ref[static_cast<size_t>(i)]);
    }
    const double rel = err / refNorm;
    std::printf("  B⁻¹x 与稠密求逆的相对差 = %.3e\n", rel);
    XF_ASSERT_TRUE(rel < 1e-11);

    // ── ④ 置换会改变结果（对拍「不处理置换」的稠密参考）─────────────────
    //   自然序的稠密 Cholesky 逆（= 不处理置换时的算子）
    Dense rNat = b;
    DenseCholesky(rNat, n);
    const Dense mNat = TriInverse(rNat, n);
    const double dNat = DenseMaxDiff(mSeam, mNat, n) / scale;
    std::printf("  置换算子与「不处理置换」的参考之差 = %.3e（须显著非零）\n", dNat);
    XF_ASSERT_TRUE(dNat > 1e-6);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ══ 用例 2：同谱 + `A·x = λ·B·x`（构造性 oracle，不是残差抽查）══════════
//
// 判据：
//   ① `C = Op⁻¹·A·Op⁻ᵀ` 与**独立稠密广义归约** `R⁻¹·A·R⁻ᵀ`（`R = chol(B)`）
//      的**特征值逐个相同** ⇒ `C` 与 `Lc⁻¹·Ã·Lc⁻ᵀ` 同谱（后者是 `Pᵀ·C·P` 的
//      相似形 ⇒ 同谱）；**每个**特征向量都验 `A·x = λ·B·x`（`x = Op⁻ᵀ·z`）。
void CaseSpectrumAndGeneralizedEigen()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 22, &arena));

    const SymSparse sp = MakeGrid(4);   // n = 16
    const int64_t n = sp.n;
    XfMat matB = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, &matB));
    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    XF_REQUIRE_ST("XfMat_Factorize", XfMat_Factorize(matB, &opts, nullptr));

    // ── A：稠密对称阵（Toeplitz + 强对角）──────────────────────────────
    Dense a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = static_cast<double>(i > j ? i - j : j - i);
            At(a, n, i, j) = (i == j) ? 3.0 : 1.0 / (1.0 + d);
        }
    }

    // ── C = Op⁻¹·A·Op⁻ᵀ（经接缝逐列构造）──────────────────────────────
    Dense c(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    {
        std::vector<double> e(static_cast<size_t>(n), 0.0);
        std::vector<double> u;
        std::vector<double> w(static_cast<size_t>(n), 0.0);
        std::vector<double> r;
        for (int64_t j = 0; j < n; ++j) {
            for (int64_t i = 0; i < n; ++i) {
                e[static_cast<size_t>(i)] = (i == j) ? 1.0 : 0.0;
            }
            XF_REQUIRE_ST("ApplyOp1", ApplyOp(matB, 1, e, u));
            DenseMatVec(a, n, u.data(), w.data());
            XF_REQUIRE_ST("ApplyOp0", ApplyOp(matB, 0, w, r));
            for (int64_t i = 0; i < n; ++i) {
                At(c, n, i, j) = r[static_cast<size_t>(i)];
            }
        }
    }
    // C 必为对称（`Op⁻¹ = (Op⁻ᵀ)ᵀ` ⇒ `Cᵀ = Op⁻¹·Aᵀ·Op⁻ᵀ = C`）
    {
        double asym = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double d = std::fabs(At(c, n, i, j) - At(c, n, j, i));
                if (d > asym) {
                    asym = d;
                }
            }
        }
        std::printf("  C 的不对称度 = %.3e\n", asym);
        XF_ASSERT_TRUE(asym < 1e-12);
    }

    // ── 独立参考谱：广义归约 `R⁻¹·A·R⁻ᵀ`（`R = chol(B)`）─────────────
    const Dense b = DenseSym(sp);
    Dense r = b;
    XF_ASSERT_TRUE(DenseCholesky(r, n));
    const Dense rInv = TriInverse(r, n);
    const Dense cRef = DenseMul(DenseMul(rInv, a, n), DenseTranspose(rInv, n), n);

    std::vector<double> valsC;
    std::vector<double> valsR;
    Dense vecsC;
    Dense vecsR;
    {
        Dense cm = c;
        Dense cr = cRef;
        JacobiEigen(cm, n, valsC, vecsC);
        JacobiEigen(cr, n, valsR, vecsR);
    }
    std::sort(valsC.begin(), valsC.end());
    std::sort(valsR.begin(), valsR.end());
    double maxRel = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double d = std::fabs(valsC[static_cast<size_t>(i)] - valsR[static_cast<size_t>(i)]);
        const double s = std::fabs(valsR[static_cast<size_t>(i)]) + 1e-12;
        const double rr = d / s;
        if (rr > maxRel) {
            maxRel = rr;
        }
    }
    std::printf("  C 的谱与独立稠密广义归约的谱：最大相对差 = %.3e\n", maxRel);
    XF_ASSERT_TRUE(maxRel < 1e-9);

    // ── 逐对验 `A·x = λ·B·x`（`x = Op⁻ᵀ·z`）──────────────────────────
    {
        Dense cm = c;
        std::vector<double> vals;
        Dense vecs;
        JacobiEigen(cm, n, vals, vecs);
        double worst = 0.0;
        for (int64_t k = 0; k < n; ++k) {
            std::vector<double> z(static_cast<size_t>(n), 0.0);
            for (int64_t i = 0; i < n; ++i) {
                z[static_cast<size_t>(i)] = At(vecs, n, i, k);
            }
            std::vector<double> x;
            XF_REQUIRE_ST("ApplyOp1", ApplyOp(matB, 1, z, x));
            std::vector<double> ax(static_cast<size_t>(n), 0.0);
            std::vector<double> bx(static_cast<size_t>(n), 0.0);
            DenseMatVec(a, n, x.data(), ax.data());
            DenseMatVec(b, n, x.data(), bx.data());
            const double lam = vals[static_cast<size_t>(k)];
            double num = 0.0;
            double den = 0.0;
            for (int64_t i = 0; i < n; ++i) {
                const double res = ax[static_cast<size_t>(i)] - lam * bx[static_cast<size_t>(i)];
                num += res * res;
                den += ax[static_cast<size_t>(i)] * ax[static_cast<size_t>(i)] +
                       (lam * bx[static_cast<size_t>(i)]) * (lam * bx[static_cast<size_t>(i)]);
            }
            const double rel = std::sqrt(num) / (std::sqrt(den) + 1e-300);
            if (rel > worst) {
                worst = rel;
            }
        }
        std::printf("  逐对 `A·x = λ·B·x` 的最大相对残差 = %.3e\n", worst);
        XF_ASSERT_TRUE(worst < 1e-9);
    }

    XfMat_Destroy(matB);
    XfArena_Destroy(arena);
}

// ══ 用例 3：正主元检查（SPD ⇒ 1；不定 ⇒ 0）+ 非正主元的施加拒绝 ════════
void CasePositivePivot()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));

    // ── SPD：全部主元严格为正 ──────────────────────────────────────────
    {
        const SymSparse sp = MakeGrid(4);
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, &mat));
        XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
        XF_REQUIRE_ST("XfMat_Factorize", XfMat_Factorize(mat, &opts, nullptr));
        int32_t allPos = -1;
        double minPivot = 0.0;
        XF_REQUIRE_ST("CheckPositive", XfCsr_LdltCheckPositive(mat, &allPos, &minPivot));
        std::printf("  SPD：allPositive = %d，minPivot = %.6e\n",
                    static_cast<int>(allPos), minPivot);
        XF_ASSERT_EQ(allPos, 1);
        XF_ASSERT_TRUE(minPivot > 0.0);
        // 两个出参**都可空**
        XF_REQUIRE_ST("CheckPositive(no out)", XfCsr_LdltCheckPositive(mat, nullptr, nullptr));
        XfMat_Destroy(mat);
    }

    // ── 不定：存在非正主元 ⇒ allPositive = 0（且 minPivot 带符号）──────
    {
        const SymSparse sp = MakeIndefinite();
        const int64_t n = sp.n;
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, &mat));
        XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
        // ⚠ 分解**成功**（负主元不是近零主元 ⇒ 判零不触发）⇒ 才有「因子在、
        //   但主元非正」这一状态可测。
        XF_REQUIRE_ST("XfMat_Factorize", XfMat_Factorize(mat, &opts, nullptr));
        int32_t allPos = -1;
        double minPivot = 0.0;
        XF_REQUIRE_ST("CheckPositive", XfCsr_LdltCheckPositive(mat, &allPos, &minPivot));
        std::printf("  不定：allPositive = %d，minPivot = %.6e\n",
                    static_cast<int>(allPos), minPivot);
        XF_ASSERT_EQ(allPos, 0);
        XF_ASSERT_TRUE(minPivot < 0.0);

        // 施加必须拒绝（非正主元 ⇒ XF_LINALG_ILL_COND，**不得**用 SINGULAR）
        const std::vector<double> x = FillVec(n, 0.5);
        std::vector<double> y(static_cast<size_t>(n), -12345.0);
        std::vector<double> work(static_cast<size_t>(n), 0.0);
        const XfStatus st = XfCsr_LdltApplyRaw(mat, 0, x.data(), y.data(),
                                               work.data(), n);
        XF_ASSERT_ST(st, XF_LINALG_ILL_COND);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(y[static_cast<size_t>(i)] == -12345.0);
        }
        XfMat_Destroy(mat);
    }

    // ⚠ **必销毁**：`CasePositivePivot` 曾建了 arena 却从不销毁 ⇒ LSan 报
    //   **1 MiB 泄漏**（消毒器取证实测）⇒ ⇒ 同族用例均有配对销毁。
    XfArena_Destroy(arena);
}

// ══ 用例 4：失败码逐条 + **失败不写出参** ════════════════════════════════
void CaseFailurePaths()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));

    const SymSparse sp = MakeGrid(4);
    const int64_t n = sp.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, &mat));
    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    XF_REQUIRE_ST("XfMat_Factorize", XfMat_Factorize(mat, &opts, nullptr));

    const std::vector<double> x = FillVec(n, 0.75);
    std::vector<double> work(static_cast<size_t>(n), 0.0);

    // 哨兵：失败时 y 必须**逐位保持**调用方原值
    const double sentinel = -98765.0;
    auto fresh_y = [n, sentinel]() {
        return std::vector<double>(static_cast<size_t>(n), sentinel);
    };
    auto unchanged = [n, sentinel](const std::vector<double>& v) {
        for (int64_t i = 0; i < n; ++i) {
            if (v[static_cast<size_t>(i)] != sentinel) {
                return false;
            }
        }
        return true;
    };

    // ① NULL 指针 / 空句柄 ⇒ XF_BAD_PARAM
    {
        std::vector<double> y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 0, nullptr, y.data(), work.data(), n),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
        y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 0, x.data(), nullptr, work.data(), n),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
        y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 0, x.data(), y.data(), nullptr, n),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
        y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(XF_HANDLE_NULL, 0, x.data(), y.data(),
                                        work.data(), n),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
        XF_ASSERT_ST(XfCsr_LdltCheckPositive(XF_HANDLE_NULL, nullptr, nullptr),
                      XF_BAD_PARAM);
    }
    // ② `n < 0` ⇒ XF_BAD_PARAM
    {
        std::vector<double> y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 0, x.data(), y.data(), work.data(), -1),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
    }
    // ③ `op` 越界 ⇒ XF_BAD_PARAM
    {
        std::vector<double> y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 2, x.data(), y.data(), work.data(), n),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
        y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, -1, x.data(), y.data(), work.data(), n),
                      XF_BAD_PARAM);
        XF_ASSERT_TRUE(unchanged(y));
    }
    // ④ `n` ≠ 阶数 ⇒ XF_LINALG_SHAPE
    {
        std::vector<double> y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 0, x.data(), y.data(), work.data(), n + 1),
                      XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(unchanged(y));
    }
    // ⑤ 尚未分解 ⇒ XF_LINALG_SHAPE
    {
        const SymSparse sp2 = MakeGrid(3);
        XfMat m2 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp2, &m2));
        const int64_t n2 = sp2.n;
        std::vector<double> x2 = FillVec(n2, 0.1);
        std::vector<double> w2(static_cast<size_t>(n2), 0.0);
        std::vector<double> y2(static_cast<size_t>(n2), sentinel);
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(m2, 0, x2.data(), y2.data(), w2.data(), n2),
                      XF_LINALG_SHAPE);
        for (int64_t i = 0; i < n2; ++i) {
            XF_ASSERT_TRUE(y2[static_cast<size_t>(i)] == sentinel);
        }
        int32_t allPos = -1;
        double minPivot = 0.0;
        XF_ASSERT_ST(XfCsr_LdltCheckPositive(m2, &allPos, &minPivot), XF_LINALG_SHAPE);
        XF_ASSERT_EQ(allPos, -1);          // 失败不写出参
        XF_ASSERT_TRUE(minPivot == 0.0);   // 失败不写出参
        XfMat_Destroy(m2);
    }
    // ⑥ 因子族不是 LDLT（LU 族）⇒ XF_LINALG_SHAPE
    {
        // ⚠ 对称存储 + LU 族 ⇒ 公共面 `XfMat_Factorize` 判 **XF_LINALG_SHAPE**
        //   （族与存储**声明矛盾** ⇒ 调用方前提不满足 ⇒ 裁定 132 订正：原为
        //   `XF_LINALG_ILL_COND`）⇒ 改用**一般存储**的矩阵走 LU 族 ⇒ 因子族 = LU。
        XfMatDesc desc;
        std::memset(&desc, 0, sizeof(desc));
        desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
        desc.symmetry = XF_MAT_GENERAL;
        desc.valueKind = XF_VALUE_F64;
        desc.rowNums = 3;
        desc.rowPtrNums = 4;
        desc.colIdxNums = 5;
        const int64_t rp[4] = {0, 1, 3, 5};
        const int32_t ci[5] = {0, 0, 1, 1, 2};
        const double vv[5] = {2.0, 1.0, 2.0, 1.0, 2.0};
        desc.rowPtr = rp;
        desc.colIdx = ci;
        desc.domainNums = 1;
        desc.rowOwner = nullptr;
        XfMat m3 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("CreatePattern", XfMat_CreatePattern(arena, &desc, &m3));
        void* data = nullptr;
        XF_REQUIRE_ST("XfMat_Data", XfMat_Data(m3, &data));
        std::memcpy(data, vv, sizeof(vv));
        XF_REQUIRE_ST("XfMat_Assemble", XfMat_Assemble(m3, 0));
        XfSolverOpts lu = MakeOpts(XF_DIRECT_LU);
        XF_REQUIRE_ST("XfMat_Factorize(LU)", XfMat_Factorize(m3, &lu, nullptr));
        const std::vector<double> x3 = FillVec(3, 0.2);
        std::vector<double> w3(3, 0.0);
        std::vector<double> y3(3, sentinel);
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(m3, 0, x3.data(), y3.data(), w3.data(), 3),
                      XF_LINALG_SHAPE);
        for (int64_t i = 0; i < 3; ++i) {
            XF_ASSERT_TRUE(y3[static_cast<size_t>(i)] == sentinel);
        }
        int32_t allPos = -1;
        XF_ASSERT_ST(XfCsr_LdltCheckPositive(m3, &allPos, nullptr), XF_LINALG_SHAPE);
        XF_ASSERT_EQ(allPos, -1);
        XfMat_Destroy(m3);
    }
    // ⑦ 输入含非有限值 ⇒ XF_OVERFLOW
    {
        std::vector<double> xn = x;
        xn[0] = std::nan("");
        std::vector<double> y = fresh_y();
        XF_ASSERT_ST(XfCsr_LdltApplyRaw(mat, 0, xn.data(), y.data(), work.data(), n),
                      XF_OVERFLOW);
        XF_ASSERT_TRUE(unchanged(y));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ══ 用例 5：确定性（同一输入两次调用**逐位相同**）+ 因子是快照 ══════════
void CaseDeterminismAndSnapshot()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("Arena_Create", XfArena_Create(1u << 20, &arena));

    const SymSparse sp = MakeGrid(5);
    const int64_t n = sp.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, &mat));
    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    XF_REQUIRE_ST("XfMat_Factorize", XfMat_Factorize(mat, &opts, nullptr));

    const std::vector<double> x = FillVec(n, 0.125);
    std::vector<double> y1;
    std::vector<double> y2;
    XF_REQUIRE_ST("ApplyOp0#1", ApplyOp(mat, 0, x, y1));
    XF_REQUIRE_ST("ApplyOp0#2", ApplyOp(mat, 0, x, y2));
    XF_ASSERT_TRUE(y1.size() == y2.size());
    XF_ASSERT_EQ(std::memcmp(y1.data(), y2.data(), y1.size() * sizeof(double)), 0);
    std::vector<double> z1;
    std::vector<double> z2;
    XF_REQUIRE_ST("ApplyOp1#1", ApplyOp(mat, 1, x, z1));
    XF_REQUIRE_ST("ApplyOp1#2", ApplyOp(mat, 1, x, z2));
    XF_ASSERT_EQ(std::memcmp(z1.data(), z2.data(), z1.size() * sizeof(double)), 0);

    // ── 因子是**上次分解时**的快照：改数值而不重新分解 ⇒ 作用的是旧因子 ──
    void* data = nullptr;
    XF_REQUIRE_ST("XfMat_Data", XfMat_Data(mat, &data));
    double* dv = static_cast<double*>(data);
    for (size_t k = 0; k < sp.val.size(); ++k) {
        dv[k] *= 2.0;   // 数值改动
    }
    XF_REQUIRE_ST("XfMat_Assemble", XfMat_Assemble(mat, 0));
    std::vector<double> y3;
    XF_REQUIRE_ST("ApplyOp0#3", ApplyOp(mat, 0, x, y3));
    XF_ASSERT_EQ(std::memcmp(y1.data(), y3.data(), y1.size() * sizeof(double)), 0);
    // 重新分解后结果必须改变（证明上面那一条不是恒绿）
    XF_REQUIRE_ST("XfMat_Factorize#2", XfMat_Factorize(mat, &opts, nullptr));
    std::vector<double> y4;
    XF_REQUIRE_ST("ApplyOp0#4", ApplyOp(mat, 0, x, y4));
    XF_ASSERT_NE(std::memcmp(y1.data(), y4.data(), y1.size() * sizeof(double)), 0);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出（docs/DEFECTS/D-01 §D-01-C）
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 层内三角施加接缝对账 ==\n");
    CaseOperatorAgainstDenseOracle();
    CaseSpectrumAndGeneralizedEigen();
    CasePositivePivot();
    CaseFailurePaths();
    CaseDeterminismAndSnapshot();
    XfTest::Report("LinalgSeam");
    return XfTest::FailCount();
}
