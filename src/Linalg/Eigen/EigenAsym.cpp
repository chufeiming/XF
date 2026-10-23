/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   EigenAsym.cpp
 *  模块:   linalg（L2） / eigen（非对称特征求解）
 *  职责:   非对称特征路径的四个 kind：Arnoldi（显式投影 + 复数 Schur）、
 *          Krylov–Schur（Schur 重排 + 截断重启）、LOBPCG（对称块子空间）、
 *          移位反迭代（shift-invert）；复共轭对实化与残差报告
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **这一份文件承担 `Eigen.h` rev13 声明的 6 个 kind 中的 4 个**
 *      （`LOBPCG` / `ARNOLDI` / `INVERSE_ITER` / `KRYLOV_SCHUR`）；对称侧
 *      （`LANCZOS_SYM` / `BLOCK_LANCZOS`）仍在 `Eigen.cpp`。
 *
 *      **与对称侧同源的六条纪律**（实现风格必须一致，否则两族的谱语义会漂移）：
 *      ① **显式投影而非递推三对角**：建好 Krylov 基后算 `H = Vᵀ·(A·V)`（一般
 *      矩阵 ⇒ H 一般）⇒ 非对称的 Ritz 值就是 H 的特征值（**为什么**：递推式
 *      只在精确算术下成立，且 Krylov 饱和处基的正交性退化 ⇒ `H` 与 `VᵀAV` 差
 *      一个缺陷 ⇒ Ritz 残差被顶高；显式投影还顺带支持重启 ⇒ 见 `ProjectH`）；
 *      ② **回代 + 归一 + 真残差**：`v = V·y`，残差用**真** `A·v − λ·v` 复算
 *      （不用 Ritz 估计）⇒ 与对称侧 `RitzModeResidual` 同一口径；
 *      ③ **停止判据两道**：① 选中的特征对**全部**达 `tol`；② 谱序**已稳定**
 *      （相邻两阶段的取值不再移动）——第二道不可省（只看残差会提前收工）；
 *      ④ **失败语义单一**：不收敛返 `XF_LINALG_NO_CONVERGE`（**仍交付已算出的
 *      那部分**）、正交性失效返 `XF_LINALG_EIGEN_BASIS`、复共轭对配不全返
 *      `XF_LINALG_EIGEN_REALITY`、移位奇异返 `XF_LINALG_SINGULAR`；
 *      ⑤ **确定性**：无 RNG；起向量由固定整数种子（splitmix64）派生；所有求和
 *      按下标**升序串行**折叠；排序用**稳定插入排序**且平局按原序；
 *      ⑥ **零裸内存**：全部缓冲走 `XfArena`。
 *
 *      **为什么走复数 Schur 而不是实 Schur**：非对称谱在实数域上是**复共轭对**
 *      ⇒ 实 Schur 的 2×2 块要多写一层「成对实化」；本层用**复数** Schur
 *      （Hessenberg 化 + 移位 QR）拿到特征值与 Schur 向量，再按公共面的契约
 *      **只回填一半**（`isComplex == 1` 的那一列）⇒ 公共面**零变化**；⚠ 但
 *      **必须**校验共轭配对（配不上 ⇒ 数值已不可信 ⇒ 返 `XF_LINALG_EIGEN_REALITY`，
 *      **不静默交付半对**）。
 *
 *      **移位求逆不得有私有分解器**（`Eigen.h` 文件头纪律）：`INVERSE_ITER` 路径
 *      **只**经 `XfMat_Solve` 在**调用方给的矩阵**上求解 ⇒ 分解复用率才有意义。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/eigen、linalg/sparse、core/mem、core/field、core/diag
 *  导出:   XfEigenAsym_Solve（层内接缝；声明于 `EigenAsym.h`）
 *  不变量: 同一 (A, opts, shifted) 的收敛特征对**逐位相同**且与线程数无关；每个
 *          返回特征对的相对残差 ≤ `opts.tol`；复共轭对只回填一半
 *  线程:   ctx-confined（内部持 Krylov 基与工作向量）；结果缓冲归调用方 Arena
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（W35 批次：非对称特征求解落地 · 四个 kind）
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Diag.h"     // XF_PROPAGATE
#include "XF/Core/Field.h"    // XfField_BindData / XfField_UnbindData
#include "XF/Core/Mem.h"      // XfArena_Calloc
#include "XF/Linalg/Sparse.h" // XfMat / XfMat_Solve / XfSolverOpts

#include "EigenAsym.h"        // 层内私有头（本 TU 的接缝声明）
#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

// ── 常量 ────────────────────────────────────────────────────────────────────
constexpr double   kDefaultTol     = 1.0e-10;  ///< 默认相对残差容差（与对称侧同口径）
constexpr int32_t  kDefaultMaxIter = 3000;     ///< 默认 Krylov 维数上限（与对称侧同）
constexpr int32_t  kInitialStage   = 64;       ///< 增长阶段的初始维数（与对称侧同）
constexpr double   kBreakdownRel   = 1.0e-12;  ///< Krylov 饱和判据（相对）
constexpr double   kOrthoKeepRatio = 0.7;      ///< 正交性损失判据（诊断量）
constexpr double   kOrthoTol       = 1.0e-10;  ///< 子空间正交性判据（→ EIGEN_BASIS）
constexpr double   kTinyDenom      = 1.0e-300; ///< 相对残差分母地板
constexpr int32_t  kQrMaxSteps     = 4000;     ///< QR 扫描的总步数上限
constexpr double   kQrDeflate      = 1.0e-14;  ///< QR 收敛（deflate）判据
constexpr double   kImagTol        = 1.0e-10;  ///< 复数判定阈值（相对谱尺度）
constexpr double   kPivotFloor     = 1.0e-14;  ///< LU 主元地板（反迭代的扰动）
constexpr double   kSymTol         = 1.0e-12;  ///< 对称性显式校验的相对容差
constexpr uint64_t kStartSeed      = 0x9E3779B97F4A7C15ull;  ///< 起向量种子
constexpr int32_t  kJacobiSweep    = 100;      ///< 稠密 Jacobi 的扫描上限
constexpr int32_t  kMaxBlock       = 64;       ///< 块路径的块宽上限（对称稠密投影规模）

// ── 复数标量（内部运算用；公共面仍是实部/虚部两段）──────────────────────────
struct Cx {
    double re;
    double im;
};

inline Cx CxMk(double re, double im)
{
    return Cx{re, im};
}

inline Cx CxAdd(Cx a, Cx b)
{
    return Cx{a.re + b.re, a.im + b.im};
}

inline Cx CxSub(Cx a, Cx b)
{
    return Cx{a.re - b.re, a.im - b.im};
}

inline Cx CxMul(Cx a, Cx b)
{
    return Cx{a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
}

inline Cx CxConj(Cx a)
{
    return Cx{a.re, -a.im};
}

inline Cx CxDiv(Cx a, Cx b)
{
    const double d = b.re * b.re + b.im * b.im;
    if (!(d > 0.0)) {
        return Cx{0.0, 0.0};
    }
    const double inv = 1.0 / d;
    return Cx{(a.re * b.re + a.im * b.im) * inv, (a.im * b.re - a.re * b.im) * inv};
}

inline double CxAbs(Cx a)
{
    return std::sqrt(a.re * a.re + a.im * a.im);
}

inline double CxAbs2(Cx a)
{
    return a.re * a.re + a.im * a.im;
}

/// 复数平方根（主支；`b == 0` 取非负实根）
Cx CxSqrt(Cx a)
{
    if (a.im == 0.0) {
        const double r = std::sqrt(std::fabs(a.re));
        return Cx{(a.re >= 0.0) ? r : 0.0, (a.re >= 0.0) ? 0.0 : r};
    }
    const double m = CxAbs(a);
    const double re = std::sqrt((m + a.re) * 0.5);
    const double im = std::sqrt((m - a.re) * 0.5) * ((a.im >= 0.0) ? 1.0 : -1.0);
    return Cx{re, im};
}

// ── Arena 分配辅助（**禁裸 new/delete**）──────────────────────────────────
XfStatus AllocDoubles(XfArena* arena, int64_t count, double** out)
{
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<double*>(p);
    return XF_OK;
}

XfStatus AllocCx(XfArena* arena, int64_t count, Cx** out)
{
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(Cx), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<Cx*>(p);
    return XF_OK;
}

XfStatus AllocInt32(XfArena* arena, int64_t count, int32_t** out)
{
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(int32_t), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<int32_t*>(p);
    return XF_OK;
}

XfStatus AllocBool(XfArena* arena, int64_t count, bool** out)
{
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(bool), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<bool*>(p);
    return XF_OK;
}

// ── 基础数值原语（求和顺序固定 ⇒ 逐位可复现）───────────────────────────────
double Norm2(const double* v, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

/// 确定性起向量（splitmix64，**固定整数种子** ⇒ 禁 RNG、两次运行逐位相同）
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
}

/// 一般矩阵的 SpMV（**按存储值原样**：不隐式展开对称结构）
void SpMvStored(const int64_t* rowPtr, const int32_t* colIdx, const double* val, int64_t n,
                const double* x, double* y)
{
    for (int64_t r = 0; r < n; ++r) {
        double acc = 0.0;
        for (int64_t t = rowPtr[r]; t < rowPtr[r + 1]; ++t) {
            acc += val[t] * x[static_cast<int64_t>(colIdx[t])];
        }
        y[r] = acc;
    }
}

/// 对称存储（只存下三角）的 SpMV：**隐式展开**为完整对称阵（`y` 须先清零）
void SpMvSymExpand(const int64_t* rowPtr, const int32_t* colIdx, const double* val, int64_t n,
                    const double* x, double* y)
{
    for (int64_t r = 0; r < n; ++r) {
        double acc = 0.0;
        for (int64_t t = rowPtr[r]; t < rowPtr[r + 1]; ++t) {
            const int64_t c = static_cast<int64_t>(colIdx[t]);
            const double v = val[t];
            acc += v * x[c];
            if (c < r) {
                y[c] += v * x[r];
            }
        }
        y[r] += acc;
    }
}

/// 一遍经典 Gram–Schmidt：w ← w − Σ (q_i·w) q_i（`i` 升序 ⇒ 逐位可复现）
void OrthoAgainstBasis(double* w, const double* basis, int64_t n, int32_t count)
{
    for (int32_t i = 0; i < count; ++i) {
        const double* q = basis + n * i;
        double dot = 0.0;
        for (int64_t k = 0; k < n; ++k) {
            dot += q[k] * w[k];
        }
        for (int64_t k = 0; k < n; ++k) {
            w[k] -= dot * q[k];
        }
    }
}

/// 子空间正交性检查（`XF_LINALG_EIGEN_BASIS` 的判据：最大非对角内积）
double BasisOrthoError(const double* basis, int64_t n, int32_t count)
{
    double worst = 0.0;
    for (int32_t i = 0; i < count; ++i) {
        const double* qi = basis + n * i;
        for (int32_t j = i + 1; j < count; ++j) {
            const double* qj = basis + n * j;
            double dot = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                dot += qi[k] * qj[k];
            }
            const double a = std::fabs(dot);
            if (a > worst) {
                worst = a;
            }
        }
    }
    return worst;
}

// ── 移位求解器（**只用调用方已分解的矩阵** ⇒ 本层不持任何私有分解器）────────
struct ShiftSolver {
    XfMat        mat{XF_HANDLE_NULL};
    XfField      fb{XF_HANDLE_NULL};
    XfField      fx{XF_HANDLE_NULL};
    XfSolverOpts opts{};
    XfSolveReport rep{};
    double*      bufB{nullptr};
    double*      bufX{nullptr};
    int64_t      calls{0};
    int64_t      reuse{0};
    bool         bound{false};

    XfStatus Init(XfMat m, XfArena* arena, int64_t n)
    {
        mat = m;
        XfStatus st = AllocDoubles(arena, n, &bufB);
        if (st != XF_OK) {
            return st;
        }
        st = AllocDoubles(arena, n, &bufX);
        if (st != XF_OK) {
            return st;
        }
        std::memset(&opts, 0, sizeof(opts));
        opts.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
        opts.kind = XF_DIRECT_LU;
        opts.iterativeMax = 0;
        opts.iterativeTol = 1.0e-8;
        opts.fillLimit = 0;
        opts.memoryLimitBytes = 0;
        opts.reuseSymbolic = 1;   // 复用调用方已建的符号分解
        // 场句柄：固定槽位（**非 0** ⇒ 合法对象句柄）
        fb = XF_MAKE_HANDLE(1u, 0x515A01u, 1u);
        fx = XF_MAKE_HANDLE(1u, 0x515A02u, 1u);
        XfField_BindData(fb, bufB, n, XF_VALUE_F64);
        XfField_BindData(fx, bufX, n, XF_VALUE_F64);
        bound = true;
        return XF_OK;
    }

    void Release()
    {
        if (bound) {
            XfField_UnbindData(fb);
            XfField_UnbindData(fx);
            bound = false;
        }
    }

    /// 解 `(A − σI)·x = b`（经 `XfMat_Solve`；失败码原样透传）
    XfStatus Apply(const double* b, double* x, int64_t n)
    {
        std::memcpy(bufB, b, static_cast<size_t>(n) * sizeof(double));
        // 复用判定：矩阵上已挂着因子 ⇒ 本次求解复用既有符号分解
        const bool hasFactor = (XfCsr_FactorBlock(mat) != nullptr);
        const XfStatus st = XfMat_Solve(mat, fb, fx, &opts, &rep);
        ++calls;
        if (st == XF_OK && hasFactor) {
            ++reuse;
        }
        if (st != XF_OK) {
            return st;
        }
        std::memcpy(x, bufX, static_cast<size_t>(n) * sizeof(double));
        return XF_OK;
    }
};

// ── 问题上下文 ──────────────────────────────────────────────────────────────
struct Ctx {
    XfArena*         arena{nullptr};
    const XfEigenOpts* opts{nullptr};
    int64_t          n{0};
    const int64_t*   rowPtr{nullptr};
    const int32_t*   colIdx{nullptr};
    const double*    val{nullptr};
    bool             symExpand{false};  ///< 存储是对称下三角 ⇒ 乘法须展开
    double           tol{1.0e-10};
    ShiftSolver*     ss{nullptr};       ///< 非空 ⇒ 算子为 (A − σI)⁻¹
};

/// 施加**真实矩阵** A（残差复算必须用真 A ⇒ 与算子分开）
void ApplyA(const Ctx& c, const double* x, double* y)
{
    if (c.symExpand) {
        for (int64_t i = 0; i < c.n; ++i) {
            y[i] = 0.0;
        }
        SpMvSymExpand(c.rowPtr, c.colIdx, c.val, c.n, x, y);
    } else {
        SpMvStored(c.rowPtr, c.colIdx, c.val, c.n, x, y);
    }
}

/// 施加**算子**（A 或 (A − σI)⁻¹）
XfStatus ApplyOperator(const Ctx& c, const double* x, double* y)
{
    if (c.ss != nullptr) {
        return c.ss->Apply(x, y, c.n);
    }
    ApplyA(c, x, y);
    return XF_OK;
}

/// 一般存储矩阵的对称性显式校验（LOBPCG 的前提闸门）
///
/// @return 相对不对称度（`max|a_ij − a_ji| / max|a_ij|`；缺镜像项时为 1）
double AsymmetryRel(const int64_t* rowPtr, const int32_t* colIdx, const double* val, int64_t n)
{
    double maxAbs = 0.0;
    for (int64_t t = 0; t < rowPtr[n]; ++t) {
        const double a = std::fabs(val[t]);
        if (a > maxAbs) {
            maxAbs = a;
        }
    }
    if (!(maxAbs > 0.0)) {
        return 0.0;
    }
    double worst = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t t = rowPtr[i]; t < rowPtr[i + 1]; ++t) {
            const int64_t j = static_cast<int64_t>(colIdx[t]);
            if (j == i) {
                continue;
            }
            // 在第 j 行里找镜像项 (j,i)（行内有序 ⇒ 线性扫描，代价 O(行长)）
            bool found = false;
            double mirror = 0.0;
            for (int64_t s = rowPtr[j]; s < rowPtr[j + 1]; ++s) {
                if (static_cast<int64_t>(colIdx[s]) == i) {
                    mirror = val[s];
                    found = true;
                    break;
                }
            }
            if (!found) {
                return 1.0;  // 结构本身不对称（缺镜像项）
            }
            const double d = std::fabs(val[t] - mirror);
            if (d > worst) {
                worst = d;
            }
        }
    }
    return worst / maxAbs;
}

// ── 复数 Schur（移位 QR 迭代）────────────────────────────────────────────────
//
//  ⚠ **存储约定（全文件统一）**：**列主序**，列距 = `ld` ⇒ 元素 `(r, c)` 在
//    `a[r + ld·c]`（`r` = 行号，`c` = 列号）。
//
//  ⚠ **两段式**（这是本文件最容易写错的一段，故写明）：
//    ① **QR 分解段**（左侧乘 `G*`）：逐 j 用 Givens 旋转把**子对角元**
//       `A(j+1, j)` 消成 0 ⇒ 得到上三角 `R = Q*·A`（`Q* = G_{m−2}*···G_k*`）；
//    ② **相似段**（右侧乘 `G`）：`A ← R·Q`（`Q = G_k···G_{m−2}`）⇒ 这一步才是
//       **相似变换** `A ← Q*·A·Q`；同一批旋转同时作用到 `Z`（`Z ← Z·Q`）⇒
//       结束时 `A = Z*·A₀·Z`（`Z` 为酉矩阵）⇒ `Z` 的列即 **Schur 向量**。
//  ⚠ **右乘的顺序是 j 升序**（`Q = G_k···G_{m−2}` 的最左因子先作用）——
//    顺序写反 ⇒ 得到的是 `R·Q*` ⇒ **不是相似变换** ⇒ Schur 分解失效。
//  ⚠ **左乘改「行」、右乘改「列」**（列主序下：`A[r + ld·c]` ⇒ 行 r 的元素在
//    `c` 变化时步长为 `ld`，列 c 的元素在 `r` 变化时步长为 1）——
//    写反 ⇒ 消不掉子对角元 ⇒ QR 不收敛（实测：`XF_LINALG_NO_CONVERGE`）。

/// Givens 旋转：把列向量 (a, b) 消成 (r, 0)（`c` 实、`s` 复；`G = [[c,s],[−conj(s),c]]`）
///
/// @param[in] a **子对角元** `A(j, j)`
/// @param[in] b **子对角元** `A(j+1, j)`（左乘 `G*` 后被消成 0 的那个）
void GivensRot(Cx a, Cx b, double* cOut, Cx* sOut)
{
    const double aa = CxAbs(a);
    const double bb = CxAbs(b);
    const double rho = std::sqrt(aa * aa + bb * bb);
    if (!(rho > 0.0) || bb == 0.0) {
        *cOut = 1.0;
        *sOut = Cx{0.0, 0.0};
        return;
    }
    if (aa == 0.0) {
        *cOut = 0.0;
        *sOut = Cx{-bb / rho, 0.0};   // s = −conj(b)/|b|
        return;
    }
    *cOut = aa / rho;
    // s = −c·conj(b)/conj(a)（⇒ conj(s)·a + c·b = 0 ⇒ 子对角元被消掉）
    *sOut = CxMul(CxMk(-*cOut, 0.0), CxDiv(CxConj(b), CxConj(a)));
}

/// 左侧乘 `G*`（**行**旋转）：行 j ← c·行j − s·行(j+1)；
/// 行 (j+1) ← conj(s)·行j + c·行(j+1)
///
/// ⚠ **左乘只影响「行」 j 与 j+1**（`G* = [[c, −s], [conj(s), c]]`，`c` 为实）
///   ⇒ 在列主序 `a[r + ld·c]` 下，行号 `r` 固定、`c` 变化 ⇒ 循环变量必须是
///   **列号 `col`**，取 `a[j + ld·col]` 与 `a[j+1 + ld·col]`。
///   ⚠ 若误写成「按列扫、按行改」（循环变量取行号）⇒ 实际改的是**列** ⇒ 变成
///   右乘 ⇒ 子对角元消不掉、相似性当场失效（实测：QR 4000 步不收敛）。
void ApplyLeftRot(Cx* a, int32_t m, int32_t ld, int32_t j, double c, Cx s)
{
    for (int32_t col = 0; col < m; ++col) {
        const Cx u = a[j + static_cast<int64_t>(ld) * col];
        const Cx w = a[j + 1 + static_cast<int64_t>(ld) * col];
        a[j + static_cast<int64_t>(ld) * col] =
            CxSub(CxMul(CxMk(c, 0.0), u), CxMul(s, w));
        a[j + 1 + static_cast<int64_t>(ld) * col] =
            CxAdd(CxMul(CxConj(s), u), CxMul(CxMk(c, 0.0), w));
    }
}

/// 右侧乘 `G`（**列**旋转）：列 j ← c·列j − conj(s)·列(j+1)；
/// 列 (j+1) ← s·列j + c·列(j+1)
///
/// ⚠ **右乘只影响「列」 j 与 j+1**（`G = [[c, s], [−conj(s), c]]`）
///   ⇒ 在列主序下，列号 `c` 固定、行号 `r` 变化 ⇒ 循环变量必须是**行号 `row`**，
///   取 `a[row + ld·j]` 与 `a[row + ld·(j+1)]`。
/// ⚠ **右乘的是 `G`（不是 `G*`）**：相似变换是 `A ← Q*·A·Q` ⇒ 左段用 `G*`
///   （`Q* = G_{m−2}*···G_k*`）而右段必须用它的**伴随** `G`。
void ApplyRightRot(Cx* a, int32_t m, int32_t ld, int32_t j, double c, Cx s)
{
    for (int32_t row = 0; row < m; ++row) {
        const Cx u = a[row + static_cast<int64_t>(ld) * j];
        const Cx w = a[row + static_cast<int64_t>(ld) * (j + 1)];
        a[row + static_cast<int64_t>(ld) * j] =
            CxSub(CxMul(CxMk(c, 0.0), u), CxMul(CxConj(s), w));
        a[row + static_cast<int64_t>(ld) * (j + 1)] =
            CxAdd(CxMul(s, u), CxMul(CxMk(c, 0.0), w));
    }
}

/// 尾部 2×2 块的 Wilkinson 移位（取靠近**右下角** `d1` 的那个特征值）
///
/// ⚠ **必须靠近 `d1`（2×2 块的右下角）**：QR 迭代的收敛顺序是「右下先」⇒
///   移位要逼近**活动块右下**的特征值 ⇒ 才能把底端子对角元逼到 0。
///   取靠近 `d0`（左上角）会选到**错误的**根 ⇒ 底端子对角元永不归零 ⇒
///   迭代在 4000 步上限处死循环（实测：谱值已对但 deflate 永不触发）。
Cx Shift2x2(const Cx* a, int32_t ld, int32_t k)
{
    const Cx d0 = a[k + static_cast<int64_t>(ld) * k];
    const Cx d1 = a[k + 1 + static_cast<int64_t>(ld) * (k + 1)];
    const Cx e = a[k + static_cast<int64_t>(ld) * (k + 1)];
    const Cx f = a[k + 1 + static_cast<int64_t>(ld) * k];
    const Cx half = CxMul(CxMk(0.5, 0.0), CxAdd(d0, d1));
    const Cx diff = CxMul(CxMk(0.5, 0.0), CxSub(d0, d1));
    const Cx disc = CxAdd(CxMul(diff, diff), CxMul(e, f));
    const Cx root = CxSqrt(disc);
    const Cx l1 = CxAdd(half, root);
    const Cx l2 = CxSub(half, root);
    return (CxAbs(CxSub(l1, d1)) <= CxAbs(CxSub(l2, d1))) ? l1 : l2;
}

/// 复数 Schur 分解（**Hessenberg 化 + 移位 QR 迭代**）
///
/// @param[in,out] a  m×m 复数阵（列主序，列距 = ld）；结束后为上三角（Schur 形）
/// @param[in,out] z  m×m 复数阵（累积变换；进入时须为单位阵；结束时 `a = z*·a₀·z`）
/// @param[in]     m  阶数
/// @param[in]     ld 列距
/// @param[out]    rotC m：QR 段记录的旋转实部（工作区）
/// @param[out]    rotS m：QR 段记录的旋转复部（工作区）
/// @return XF_OK；不收敛返回 `XF_LINALG_NO_CONVERGE`
///
/// @note **两阶段**：① **Hessenberg 化**（Givens 相似变换，O(m³) 一次）⇒
///   ② **移位 QR 迭代**（每次扫描 O(m²)）。
/// @note **为什么必须先 Hessenberg 化**：QR 段的「每列一次 Givens 旋转」只对
///   **上 Hessenberg** 矩阵成立（稠密矩阵的完整 QR 每列要多次旋转才能消掉
///   整条子对角线；「每列一次」只能消掉一条 ⇒ R 不是上三角 ⇒ 迭代发散）。
/// @note **自下而上 deflate**：QR 迭代的收敛顺序是「右下先、左上后」⇒ 活动块
///   为 `0..k`、判据取**活动块底部**子对角元 `A(k, k−1)`、移位取活动块
///   **右下角** 2×2 的 Wilkinson 特征值。
XfStatus SchurQr(Cx* a, Cx* z, int32_t m, int32_t ld, double* rotC, Cx* rotS)
{
    for (int32_t i = 0; i < m; ++i) {
        for (int32_t j = 0; j < m; ++j) {
            z[j + static_cast<int64_t>(ld) * i] = (i == j) ? Cx{1.0, 0.0} : Cx{0.0, 0.0};
        }
    }

    // ── 阶段 R：Hessenberg 化（Givens 相似变换）──
    //
    //  对第 j 列**自下而上**追泡：`r = m−2 … j+1`，每次用 (r, r+1) 旋转消掉
    //  `A(r+1, j)`（`r+1 > j+1` ⇒ 位于第一条子对角线**之下** ⇒ 该消）。
    //  ⚠ 旋转是**相似**的：左乘 `G*`（消元）+ 右乘 `G`（保持相似）+ `Z ← Z·G`。
    for (int32_t j = 0; j + 2 < m; ++j) {
        for (int32_t r = m - 2; r > j; --r) {
            const Cx bj = a[r + 1 + static_cast<int64_t>(ld) * j];
            if (!(CxAbs(bj) > 0.0)) {
                continue;
            }
            const Cx aj = a[r + static_cast<int64_t>(ld) * j];
            double c = 1.0;
            Cx s{0.0, 0.0};
            GivensRot(aj, bj, &c, &s);
            ApplyLeftRot(a, m, ld, r, c, s);   // A ← G*·A（消掉 A(r+1, j)）
            ApplyRightRot(a, m, ld, r, c, s);  // A ← A·G（保持相似）
            ApplyRightRot(z, m, ld, r, c, s);  // Z ← Z·G
        }
    }

    // ── 阶段 Q：移位 QR 迭代（活动块 0..k；自下而上 deflate）──
    int32_t steps = 0;
    for (int32_t k = m - 1; k >= 1; --k) {
        for (;;) {
            if (++steps > kQrMaxSteps) {
                return XF_LINALG_NO_CONVERGE;
            }
            const Cx d0 = a[k + static_cast<int64_t>(ld) * k];
            const Cx d1 = a[k - 1 + static_cast<int64_t>(ld) * (k - 1)];
            const double scale = CxAbs(d0) + CxAbs(d1);
            // ⚠ **判据取活动块底部的子对角元 `A(k, k−1)`**（列主序
            //   `a[r + ld·c]` ⇒ 下标 `k + ld·(k−1)`，**不是** `k−1 + ld·k`
            //   ——后者是超对角元 (k−1, k)）⇒ 写反会让 QR 第一步就误判收敛。
            const double sub = CxAbs(a[k + static_cast<int64_t>(ld) * (k - 1)]);
            if (sub <= kQrDeflate * ((scale > 0.0) ? scale : 1.0)) {
                a[k + static_cast<int64_t>(ld) * (k - 1)] = Cx{0.0, 0.0};
                break;  // 该子块已收敛（deflate）
            }
            // 移位：活动块**右下角** 2×2（k−1, k）的 Wilkinson 特征值
            const Cx mu = Shift2x2(a, ld, k - 1);
            for (int32_t i = 0; i <= k; ++i) {
                a[i + static_cast<int64_t>(ld) * i].re -= mu.re;
                a[i + static_cast<int64_t>(ld) * i].im -= mu.im;
            }
            // ① QR 分解段（左侧乘 `G*`）：记录旋转（消的是子对角元 `A(j+1, j)`）
            for (int32_t j = 0; j < k; ++j) {
                const Cx aj = a[j + static_cast<int64_t>(ld) * j];            // A(j, j)
                const Cx bj = a[j + 1 + static_cast<int64_t>(ld) * j];        // A(j+1, j)
                double c = 1.0;
                Cx s{0.0, 0.0};
                GivensRot(aj, bj, &c, &s);
                ApplyLeftRot(a, m, ld, j, c, s);
                rotC[j] = c;
                rotS[j] = s;
            }
            // ② 相似段（右侧乘 `G`，**顺序 j 升序**）：A ← R·Q，Z ← Z·Q
            //
            //  ⚠ **右乘的是 `G`（不是 `G*`）且顺序 j 升序**：`Q* = L = G_{k−1}*···G_0*`
            //    （左段，j 升序）⇒ `Q = L* = G_0···G_{k−1}` ⇒ 右乘的因子是 `G`
            //    （`G*` 的伴随）⇒ `R·Q = R·(G_0···G_{k−1})` ⇒ 逐个右乘时
            //    **j 升序**（先 G_0，最后 G_{k−1}）。
            //    ⚠ 写成 `G*` 或写成降序 ⇒ 得到 `R·Q*` ⇒ **不是相似变换**
            //    （实测：相似误差 1.2e+01，QR 迭代发散）。
            for (int32_t j = 0; j < k; ++j) {
                ApplyRightRot(a, m, ld, j, rotC[j], rotS[j]);
            }
            for (int32_t j = 0; j < k; ++j) {
                ApplyRightRot(z, m, ld, j, rotC[j], rotS[j]);
            }
            // 移位还原
            for (int32_t i = 0; i <= k; ++i) {
                a[i + static_cast<int64_t>(ld) * i].re += mu.re;
                a[i + static_cast<int64_t>(ld) * i].im += mu.im;
            }
        }
    }
    return XF_OK;
}

// ── 上三角 Schur 形的特征向量（回代法）─────────────────────────────────────
//
//  ⚠ **为什么不用「LU + 反迭代」**：(a) 反迭代要求矩阵**恰奇异**才能把解放大到
//    近零方向，而 LU 的**部分选主元**会把近零主元换到别的行 ⇒ 地板垫错位置 ⇒
//    放大方向变成噪声方向（实测：Schur 形上反迭代 ‖T·y−λy‖ = 8.8）；(b) 复
//    Schur 形已经**上三角** ⇒ 特征向量有**闭式回代解**（LAPACK `ztrevc` 的
//    backward transformation 同款）⇒ 不需要迭代，也不需要任何扰动。
//
//  ⚠ **回代方向**：`T` 上三角 ⇒ `T(i,i) ≠ μ`（`i > k`）⇒ `x[j] = 0`（`j > k`）；
//    `x[k] = 1`；再由 `i = k−1 … 0` 逐行解 `(T(i,i) − μ)·x[i] = −Σ_{j>i} T(i,j)·x[j]`。
XfStatus TriEigVec(const Cx* t, int32_t m, int32_t ld, int32_t k, Cx* x)
{
    for (int32_t j = 0; j < m; ++j) {
        x[j] = Cx{0.0, 0.0};
    }
    const Cx mu = t[k + static_cast<int64_t>(ld) * k];
    x[k] = Cx{1.0, 0.0};
    for (int32_t i = k - 1; i >= 0; --i) {
        Cx acc{0.0, 0.0};
        for (int32_t j = i + 1; j <= k; ++j) {
            acc = CxAdd(acc, CxMul(t[i + static_cast<int64_t>(ld) * j], x[j]));
        }
        Cx den = CxSub(t[i + static_cast<int64_t>(ld) * i], mu);
        if (!(CxAbs(den) > kPivotFloor)) {
            // 近重根（`T(i,i) ≈ μ`）⇒ 特征向量本身病态 ⇒ 用**确定性**的微小
            // 扰动让回代继续 ⇒ 真实残差判据会把它挡下（报不收敛）⇒ 不静默交付。
            den = CxMk(kPivotFloor, kPivotFloor);
        }
        x[i] = CxDiv(CxMul(CxMk(-1.0, 0.0), acc), den);
    }
    return XF_OK;
}

// ── 稠密对称 Jacobi（LOBPCG 的 Rayleigh–Ritz 用）─────────────────────────────
//
//  ⚠ **为什么另写一份而不复用对称侧的**：对称侧的稠密分解在
//  `src/Linalg/Eigen/Eigen.cpp` 与 `EigenGeneral.cpp` 的**匿名命名空间**里
//  ⇒ 不可跨 TU 复用；而 LOBPCG 的 Rayleigh–Ritz 需要解 **k×k / 3k×3k 的对称小
//  矩阵**（不是三对角）⇒ 循环 Jacobi 是这里的正确工具（相对精度好、实现短）。
//
//  @param[in,out] a  m×m 行主序对称阵（**就地**分解；结束后对角为特征值）
//  @param[out]    d  m：特征值
//  @param[out]    v  m×m 行主序特征向量（**列**为特征向量）
//  @param[in]     maxSweep 扫描上限
//  @return true = 在上限内收敛
bool JacobiSym(double* a, int32_t m, double* d, double* v, int32_t maxSweep)
{
    for (int32_t i = 0; i < m; ++i) {
        for (int32_t j = 0; j < m; ++j) {
            v[static_cast<size_t>(i) * m + j] = (i == j) ? 1.0 : 0.0;
        }
    }
    if (m <= 1) {
        d[0] = a[0];
        return true;
    }
    for (int32_t sweep = 1; sweep <= maxSweep; ++sweep) {
        double off = 0.0;
        for (int32_t p = 0; p < m - 1; ++p) {
            for (int32_t q = p + 1; q < m; ++q) {
                const double apq = a[static_cast<size_t>(p) * m + q];
                off += apq * apq;
            }
        }
        if (off == 0.0) {
            break;
        }
        for (int32_t p = 0; p < m - 1; ++p) {
            for (int32_t q = p + 1; q < m; ++q) {
                const double apq = a[static_cast<size_t>(p) * m + q];
                if (apq == 0.0) {
                    continue;
                }
                const double app = a[static_cast<size_t>(p) * m + p];
                const double aqq = a[static_cast<size_t>(q) * m + q];
                const double theta = 0.5 * (aqq - app) / apq;
                double t = 1.0 / (std::fabs(theta) + std::sqrt(1.0 + theta * theta));
                if (theta < 0.0) {
                    t = -t;
                }
                const double c = 1.0 / std::sqrt(1.0 + t * t);
                const double s = t * c;
                for (int32_t k = 0; k < m; ++k) {
                    if (k == p || k == q) {
                        continue;
                    }
                    const double akp = a[static_cast<size_t>(k) * m + p];
                    const double akq = a[static_cast<size_t>(k) * m + q];
                    const double nkp = c * akp - s * akq;
                    const double nkq = s * akp + c * akq;
                    a[static_cast<size_t>(k) * m + p] = nkp;
                    a[static_cast<size_t>(k) * m + q] = nkq;
                    a[static_cast<size_t>(p) * m + k] = nkp;
                    a[static_cast<size_t>(q) * m + k] = nkq;
                }
                const double cs = c * s;
                a[static_cast<size_t>(p) * m + p] = c * c * app - 2.0 * cs * apq + s * s * aqq;
                a[static_cast<size_t>(q) * m + q] = s * s * app + 2.0 * cs * apq + c * c * aqq;
                a[static_cast<size_t>(p) * m + q] = 0.0;
                a[static_cast<size_t>(q) * m + p] = 0.0;
                for (int32_t k = 0; k < m; ++k) {
                    const double vkp = v[static_cast<size_t>(k) * m + p];
                    const double vkq = v[static_cast<size_t>(k) * m + q];
                    v[static_cast<size_t>(k) * m + p] = c * vkp - s * vkq;
                    v[static_cast<size_t>(k) * m + q] = s * vkp + c * vkq;
                }
            }
        }
    }
    for (int32_t i = 0; i < m; ++i) {
        d[i] = a[static_cast<size_t>(i) * m + i];
    }
    double off = 0.0;
    double fro = 0.0;
    for (int32_t p = 0; p < m; ++p) {
        for (int32_t q = p; q < m; ++q) {
            const double av = a[static_cast<size_t>(p) * m + q];
            fro += av * av;
            if (q > p) {
                off += av * av;
            }
        }
    }
    return off <= 1.0e-24 * fro;
}

/// 稳定插入排序（**按 (实部, |λ|) 升序**；平局保持原序 ⇒ 确定性）
void SortRitzByRe(Cx* lam, int32_t* idx, int32_t count)
{
    for (int32_t i = 1; i < count; ++i) {
        const Cx key = lam[i];
        const int32_t keyIdx = idx[i];
        int32_t j = i - 1;
        while (j >= 0) {
            const Cx cur = lam[j];
            const bool less = (cur.re > key.re) || (cur.re == key.re && CxAbs(cur) > CxAbs(key));
            if (!less) {
                break;
            }
            lam[j + 1] = cur;
            idx[j + 1] = idx[j];
            --j;
        }
        lam[j + 1] = key;
        idx[j + 1] = keyIdx;
    }
}

/// 稳定插入排序（**按 |λ−σ| 升序**；平局按 |λ| 升序；平局保持原序 ⇒ 确定性）
///
/// @note **只用于移位求逆路径**：算子 `(A−σI)⁻¹` 只在 **σ 附近**分辨谱 ⇒
///   排序键取「离 σ 的距离」⇒ 「要离 σ 最近的特征值」这一诉求才能被满足
///   （按实部排会把离 σ 远的谱先选出 ⇒ 移位求逆白做）。
void SortRitzByProximity(Cx* lam, int32_t* idx, int32_t count, Cx sigma)
{
    for (int32_t i = 1; i < count; ++i) {
        const Cx key = lam[i];
        const int32_t keyIdx = idx[i];
        const double keyD = CxAbs(CxSub(key, sigma));
        int32_t j = i - 1;
        while (j >= 0) {
            const Cx cur = lam[j];
            const double curD = CxAbs(CxSub(cur, sigma));
            const bool less = (curD > keyD) || (curD == keyD && CxAbs(cur) > CxAbs(key));
            if (!less) {
                break;
            }
            lam[j + 1] = cur;
            idx[j + 1] = idx[j];
            --j;
        }
        lam[j + 1] = key;
        idx[j + 1] = keyIdx;
    }
}

// ── 结果与报告 ──────────────────────────────────────────────────────────────
struct Outcome {
    int32_t count{0};        ///< 回填的特征对数
    int32_t converged{0};    ///< 残差达标的对数
    int32_t complexPairs{0}; ///< 复共轭对数
    int32_t iterations{0};   ///< 实际使用的 Krylov 维数
    int32_t reorth{0};       ///< 触发重正交的次数
    int32_t requested{0};    ///< 请求的特征对数（与对称侧同口径）
    double  worstResid{0.0}; ///< 最差相对残差
    int64_t factorCalls{0};  ///< 移位求解次数
    int64_t factorReuse{0};  ///< 其中复用既有符号分解的次数
};

/// 谱区间判定（`XF_EIGEN_WHICH_ALL`；区间两端皆 0 视为未指定）
bool InInterval(Cx lam, const XfEigenOpts& o)
{
    const bool reUnset = (o.reLo == 0.0 && o.reHi == 0.0);
    if (!reUnset && (lam.re < o.reLo || lam.re > o.reHi)) {
        return false;
    }
    const bool imUnset = (o.imLo == 0.0 && o.imHi == 0.0);
    if (!imUnset && (lam.im < o.imLo || lam.im > o.imHi)) {
        return false;
    }
    return true;
}

/// 谱区间筛选（`XF_EIGEN_WHICH_ALL`）后的**就地压缩**
///
/// @param[in]     o        选项
/// @param[in,out] outRe    n×count：实部（列主序）
/// @param[in,out] outIm    n×count：虚部
/// @param[in,out] outResid count：残差
/// @param[in,out] outLam   count：特征值
/// @param[in,out] outCplx  count：是否复数
/// @param[in]     count    当前个数
/// @param[in]     n        阶数
/// @return 保留的个数
///
/// @note **LOBPCG 是部分谱方法**（只求 k 个端点特征值）⇒ 区间筛选只能在
///   **已收敛的那 k 个**里做（与对称侧「在 Ritz 值里筛」同口径）⇒ 区间外
///   ⇒ 交付 0 个 ⇒ 调用方收到 `XF_LINALG_NO_CONVERGE`（明确拒答）。
int32_t CompactByInterval(const XfEigenOpts& o, double* outRe, double* outIm, double* outResid, Cx* outLam,
                           bool* outCplx, int32_t count, int64_t n)
{
    if (o.which != XF_EIGEN_WHICH_ALL) {
        return count;
    }
    const bool reUnset = (o.reLo == 0.0 && o.reHi == 0.0);
    const bool imUnset = (o.imLo == 0.0 && o.imHi == 0.0);
    int32_t keep = 0;
    for (int32_t c = 0; c < count; ++c) {
        const Cx lam = outLam[c];
        if (!reUnset && (lam.re < o.reLo || lam.re > o.reHi)) {
            continue;
        }
        if (!imUnset && (lam.im < o.imLo || lam.im > o.imHi)) {
            continue;
        }
        if (keep != c) {
            for (int64_t i = 0; i < n; ++i) {
                outRe[keep * n + i] = outRe[c * n + i];
                outIm[keep * n + i] = outIm[c * n + i];
            }
            outResid[keep] = outResid[c];
            outLam[keep] = lam;
            outCplx[keep] = outCplx[c];
        }
        ++keep;
    }
    return keep;
}

/// 选中集合：复共轭对规范化 + 谱区间过滤 + 谱序排序 + 取前 `howMany` 个
///
/// @param[in]  o           选项
/// @param[in]  shiftInvert true = 移位求逆路径（算子 = `(A−σI)⁻¹`）
/// @param[in]  lam         m：Ritz 值（复数）
/// @param[out] idx         容量 ≥ m：选中的下标
/// @param[out] vals        容量 ≥ m：选中的取值（按谱序）
/// @return 选中的个数
///
/// @note **移位求逆路径的谱序不同**（见 `SortRitzByProximity`）：排序键取
///   `|λ−σ|`（离 σ 最近者先出）⇒ `which` 在此路径表示 **σ 附近谱区间的哪一端**
///   （`S` = `Re(λ) ≤ Re(σ)`、`L` = `Re(λ) ≥ Re(σ)`，与公共头「取 σ 附近谱区间的
///   小端 / L 端」一致）。
int32_t SelectRitz(const XfEigenOpts& o, bool shiftInvert, const Cx* lam, int32_t m, int32_t* idx, Cx* vals)
{
    const Cx sigma = CxMk(o.sigmaRe, o.sigmaIm);
    int32_t npick = 0;
    for (int32_t i = 0; i < m; ++i) {
        // ⚠ **只跳过「真正复数」的共轭伙伴的负虚部那一半**：
        //   真实矩阵的复共轭对必然一正一负 ⇒ 交付 `Im > 0` 的那一半 ⇒ 每个复对
        //   恰好交付一条。**判据必须带 `kImagTol`**：实特征值的虚部是**舍入级**
        //   （实测 −2.0e-18）⇒ 若按 `im < 0` 一刀切 ⇒ 实特征值会被误杀
        //   （实测：谱 {2, 3, ±i} 只剩复对入选）。
        const double scale = std::fmax(1.0, CxAbs(lam[i]));
        const bool genuinelyComplex = (std::fabs(lam[i].im) > kImagTol * scale);
        if (genuinelyComplex && lam[i].im < 0.0) {
            continue;   // 共轭伙伴的负虚部代表（跳过：只交付一半）
        }
        if (o.which == XF_EIGEN_WHICH_ALL && !InInterval(lam[i], o)) {
            continue;
        }
        if (shiftInvert && o.which != XF_EIGEN_WHICH_ALL) {
            // σ 附近谱区间的端点过滤（端点比较带谱尺度的容差）
            const double tolE = 1.0e-12 * std::fmax(1.0, CxAbs(sigma));
            if (o.which == XF_EIGEN_WHICH_SMALL && lam[i].re > sigma.re + tolE) {
                continue;   // 在 σ 之上 ⇒ 不属于「小端」
            }
            if (o.which == XF_EIGEN_WHICH_LARGE && lam[i].re < sigma.re - tolE) {
                continue;   // 在 σ 之下 ⇒ 不属于「L 端」
            }
        }
        vals[npick] = lam[i];
        idx[npick] = i;
        ++npick;
    }
    if (npick < 1) {
        return 0;
    }
    // 谱序排序（移位求逆：按 |λ−σ|；其余：按实部升序，实部相同时按 |λ| 升序）
    if (shiftInvert) {
        SortRitzByProximity(vals, idx, npick, sigma);
    } else {
        SortRitzByRe(vals, idx, npick);
    }
    if (o.which == XF_EIGEN_WHICH_ALL) {
        return npick;   // 区间内全部
    }
    int32_t keep = (o.howMany < npick) ? o.howMany : npick;
    if (!shiftInvert && o.which == XF_EIGEN_WHICH_LARGE) {
        // 大端：取谱序的**最后** `howMany` 个（升序排列 ⇒ 起点后移）
        for (int32_t i = 0; i < keep; ++i) {
            idx[i] = idx[npick - keep + i];
            vals[i] = vals[npick - keep + i];
        }
        return keep;
    }
    return keep;
}

/// 谱序稳定判据（相邻两阶段的选中取值不再移动 ⇒ 位置错位已结束）
bool PicksStable(const Cx* prev, int32_t prevCount, const Cx* cur, int32_t curCount, double tol)
{
    const int32_t cnt = (prevCount < curCount) ? prevCount : curCount;
    if (cnt < 1) {
        return false;
    }
    double scale = 0.0;
    for (int32_t i = 0; i < cnt; ++i) {
        const double a = CxAbs(prev[i]);
        const double b = CxAbs(cur[i]);
        if (a > scale) {
            scale = a;
        }
        if (b > scale) {
            scale = b;
        }
    }
    const double limit = tol * ((scale > 0.0) ? scale : 1.0);
    for (int32_t i = 0; i < cnt; ++i) {
        if (CxAbs(CxSub(cur[i], prev[i])) > limit) {
            return false;
        }
    }
    return true;
}

// ── Krylov 基与显式投影 ─────────────────────────────────────────────────────
/// 单向量 Krylov 基（Arnoldi 递推 + 完全重正交）
///
/// @param[in]  ctx    问题上下文
/// @param[out] v      n×mCap：Krylov 基（列主序，列距 = n）
/// @param[in]  mCap   基的列数上限
/// @param[in]  kInit  起始块列数（> 0 ⇒ `v[:,0..kInit)` 已就位且已正交归一）
/// @param[in]  work   n：工作向量
/// @param[out] nvec   生成的基列数
/// @param[out] reorth 触发重正交的次数（诊断量）
/// @return XF_OK
XfStatus BuildKrylovBasis(const Ctx& ctx, double* v, int32_t mCap, int32_t kInit, double* work,
                           int32_t* nvec, int32_t* reorth)
{
    const int64_t n = ctx.n;
    int32_t count = kInit;
    int32_t reorthCount = 0;
    if (count < 1) {
        FillStartVector(work, n, kStartSeed);
        const double nrm0 = Norm2(work, n);
        if (!(nrm0 > 0.0)) {
            return XF_LINALG_EIGEN_BASIS;   // 起向量退化（不应发生）
        }
        const double inv = 1.0 / nrm0;
        for (int64_t i = 0; i < n; ++i) {
            v[i] = work[i] * inv;
        }
        count = 1;
    }
    while (count < mCap) {
        XF_PROPAGATE(ApplyOperator(ctx, v + n * (count - 1), work));
        double nrmA = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            nrmA += work[i] * work[i];
        }
        nrmA = std::sqrt(nrmA);
        // 两遍正交化（CGS2）⇒ Krylov 饱和处的正交性退化被压回机器精度
        for (int32_t pass = 0; pass < 2; ++pass) {
            OrthoAgainstBasis(work, v, n, count);
        }
        const double nrm = Norm2(work, n);
        if (!(nrm > 0.0) || nrm <= kBreakdownRel * nrmA) {
            break;   // Krylov 空间饱和（不变子空间）⇒ 停止展开
        }
        if (nrm < kOrthoKeepRatio * nrmA) {
            ++reorthCount;
        }
        const double invN = 1.0 / nrm;
        double* q = v + n * count;
        for (int64_t i = 0; i < n; ++i) {
            q[i] = work[i] * invN;
        }
        ++count;
    }
    *nvec = count;
    *reorth = reorthCount;
    return XF_OK;
}

/// 显式投影：`H = Vᵀ·(A·V)`（一般矩阵；**列主序**，列距 = ld；值存为实复数）
///
/// @note **为什么用显式投影，而不是 Arnoldi 递推出的 Hessenberg**：递推式只在
///   **精确算术**下给出 `A·V = V·H + v_{m+1}·bᵀ`，而 Krylov 饱和处基的正交性
///   退化 ⇒ `H` 与 `VᵀAV` 差一个缺陷 ⇒ Ritz 残差被顶高（对称侧 rev2 实测
///   7.7e-10，超 tol=1e-10）。显式投影没有这个缺陷，且**顺带支持重启**
///   （Krylov–Schur 的截断重启会破坏递推结构 ⇒ 递推式在重启后不再成立 ⇒
///   显式投影是唯一能同时覆盖两条路径的写法）。
void ProjectH(const Ctx& ctx, const double* v, int32_t m, Cx* h, int32_t ld, double* work)
{
    const int64_t n = ctx.n;
    for (int32_t j = 0; j < m; ++j) {
        ApplyOperator(ctx, v + n * j, work);
        for (int32_t i = 0; i < m; ++i) {
            const double* vi = v + n * i;
            double acc = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                acc += vi[k] * work[k];
            }
            h[i + static_cast<int64_t>(ld) * j] = CxMk(acc, 0.0);
        }
    }
}

/// 一个 Ritz 对的特征向量（实化）+ 真残差
///
/// @param[in]  ctx    问题上下文
/// @param[in]  v      n×m：Krylov 基（列主序）
/// @param[in]  h      m×m：**Schur 形** `T = Z*·H·Z`（复数；列主序，列距 = ld）
/// @param[in]  z      m×m：Schur 变换（复数；列主序，列距 = ld；`H = Z·T·Z*`）
/// @param[in]  k      目标对角元下标（特征值 = `T(k,k)`）
/// @param[in]  lam    A 的特征值（**残差用的 λ**：移位求逆时 λ ≠ T(k,k)）
/// @param[out] vr     n：特征向量实部
/// @param[out] vi     n：特征向量虚部
/// @param[in]  work   4n：工作区（vr 计算 / vi 计算 / A·vr / A·vi）
/// @param[out] resid  相对残差
/// @param[in]  y      m：T 的特征向量（复数）
/// @param[in,out] bwork m：`Z·y` 的暂存
/// @return XF_OK
XfStatus EvalRitzPair(const Ctx& ctx, const double* v, const Cx* h, const Cx* z, int32_t m, int32_t ld,
                       int32_t k, Cx lam, double* vr, double* vi, double* work, double* resid, Cx* y,
                       Cx* bwork)
{
    const int64_t n = ctx.n;
    double* wRe = work;
    double* wIm = work + n;
    double* aRe = work + 2 * n;
    double* aIm = work + 3 * n;
    // T 的第 k 个对角元对应的特征向量（**上三角 ⇒ 回代闭式解**，无迭代）
    XF_PROPAGATE(TriEigVec(h, m, ld, k, y));
    // x = Z·y ⇒ **H 的**特征向量（`H = Z·T·Z*` ⇒ `H·(Z·y) = μ·(Z·y)`）
    //
    //  ⚠ **必须乘回 `Z`**：`SchurQr` 已把 `h` 覆写成 Schur 形 `T` ⇒ 回代得到
    //    的是 **T** 的特征向量 ⇒ 少乘这一步 ⇒ Ritz 向量不是 A 的特征向量
    //    （实测：相对残差 ~1.0，`modes` 数为 0）。
    for (int32_t j = 0; j < m; ++j) {
        Cx acc{0.0, 0.0};
        for (int32_t q = 0; q < m; ++q) {
            acc = CxAdd(acc, CxMul(z[j + static_cast<int64_t>(ld) * q], y[q]));
        }
        bwork[j] = acc;
    }
    // v = V·x（复数）
    for (int64_t i = 0; i < n; ++i) {
        Cx acc{0.0, 0.0};
        for (int32_t j = 0; j < m; ++j) {
            acc = CxAdd(acc, CxMul(CxMk(v[i + n * j], 0.0), bwork[j]));
        }
        wRe[i] = acc.re;
        wIm[i] = acc.im;
    }
    // 归一（欧氏 2-范数）
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += wRe[i] * wRe[i] + wIm[i] * wIm[i];
    }
    const double nrm = std::sqrt(s);
    if (!(nrm > 0.0) || !std::isfinite(nrm)) {
        return XF_OVERFLOW;
    }
    const double inv = 1.0 / nrm;
    for (int64_t i = 0; i < n; ++i) {
        wRe[i] *= inv;
        wIm[i] *= inv;
    }
    // 相位规范化：最大分量的相位归零 ⇒ 结果**逐位可复现**（与平台无关）
    int64_t imax = 0;
    double amax = -1.0;
    for (int64_t i = 0; i < n; ++i) {
        const double a = std::sqrt(wRe[i] * wRe[i] + wIm[i] * wIm[i]);
        if (a > amax) {
            amax = a;
            imax = i;
        }
    }
    const double theta = std::atan2(wIm[imax], wRe[imax]);
    const double ct = std::cos(theta);
    const double st = std::sin(theta);
    for (int64_t i = 0; i < n; ++i) {
        const double re = wRe[i];
        const double im = wIm[i];
        wRe[i] = re * ct + im * st;
        wIm[i] = im * ct - re * st;
    }
    // 实特征值 ⇒ 特征向量取实部（相位归一后虚部已是舍入级）
    const double lamScale = std::fmax(1.0, CxAbs(lam));
    const bool isComplex = (std::fabs(lam.im) > kImagTol * lamScale);
    if (!isComplex) {
        for (int64_t i = 0; i < n; ++i) {
            wIm[i] = 0.0;
        }
    }
    // 真残差（用真矩阵 A 复算 ⇒ 与对称侧同一口径）
    ApplyA(ctx, wRe, aRe);
    if (isComplex) {
        ApplyA(ctx, wIm, aIm);
        double r = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double rr = aRe[i] - lam.re * wRe[i] + lam.im * wIm[i];
            const double ri = aIm[i] - lam.re * wIm[i] - lam.im * wRe[i];
            r += rr * rr + ri * ri;
        }
        const double rnorm = std::sqrt(r);
        const double denom = CxAbs(lam) * nrm;
        *resid = rnorm / ((denom > kTinyDenom) ? denom : kTinyDenom);
    } else {
        double r = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double rr = aRe[i] - lam.re * wRe[i];
            r += rr * rr;
        }
        const double rnorm = std::sqrt(r);
        const double denom = CxAbs(lam) * nrm;
        *resid = rnorm / ((denom > kTinyDenom) ? denom : kTinyDenom);
    }
    for (int64_t i = 0; i < n; ++i) {
        vr[i] = wRe[i];
        vi[i] = wIm[i];
    }
    return XF_OK;
}

// ── 结果回填（公共面形态：与对称侧共用同一组只读视图）──────────────────────
/// 把逐对结果写成公共面的 `XfEigenMode` / 特征向量矩阵
///
/// @param[in]  arena     Arena
/// @param[in]  n         阶数
/// @param[in]  vr        n×count：实部（列主序，列距 = n）
/// @param[in]  vi        n×count：虚部（同布局）
/// @param[in]  resid     count：逐对相对残差
/// @param[in]  lam       count：逐对特征值（复数）
/// @param[in]  isComplex count：逐对是否复共轭对
/// @param[in]  oc        报告计数
/// @param[out] modesOut  出参：特征对数组
/// @param[out] vecsOut   出参：特征向量实部
/// @param[out] imagOut   出参：特征向量虚部
/// @param[out] countOut  出参：特征对数
/// @param[out] rowsOut   出参：行数
/// @param[out] reportOut 出参：报告
/// @return XF_OK；分配失败返回 XF_OOM
XfStatus Assemble(XfArena* arena, int64_t n, const double* vr, const double* vi, const double* resid,
                  const Cx* lam, const bool* isComplex, int32_t count, const Outcome& oc,
                  XfEigenMode** modesOut, XfScalar** vecsOut, XfScalar** imagOut, int32_t* countOut,
                  int64_t* rowsOut, XfEigenReport* reportOut)
{
    void* p = nullptr;
    XfStatus st = XfArena_Calloc(arena, sizeof(XfEigenMode) * static_cast<size_t>(count), &p);
    if (st != XF_OK) {
        return st;
    }
    XfEigenMode* modes = static_cast<XfEigenMode*>(p);
    double* vecs = nullptr;
    st = AllocDoubles(arena, n * count, &vecs);
    if (st != XF_OK) {
        return st;
    }
    double* imag = nullptr;
    st = AllocDoubles(arena, n * count, &imag);
    if (st != XF_OK) {
        return st;
    }
    for (int32_t t = 0; t < count; ++t) {
        const double* srcRe = vr + n * t;
        const double* srcIm = vi + n * t;
        double* dstRe = vecs + n * t;
        double* dstIm = imag + n * t;
        for (int64_t i = 0; i < n; ++i) {
            dstRe[i] = srcRe[i];
            dstIm[i] = srcIm[i];
        }
        modes[t].index = t;
        modes[t].isComplex = isComplex[t] ? 1 : 0;
        modes[t].re = lam[t].re;
        modes[t].im = lam[t].im;
        modes[t].residRel = resid[t];
        modes[t].massNorm = 1.0;   // 欧氏 2-范数单位化 ⇒ xᵀx = 1（与对称侧同）
    }
    *modesOut = modes;
    *vecsOut = vecs;
    *imagOut = imag;
    *countOut = count;
    *rowsOut = n;
    reportOut->structSize = static_cast<int32_t>(sizeof(XfEigenReport));
    reportOut->requested = oc.requested;
    reportOut->converged = oc.converged;
    reportOut->reorthCount = oc.reorth;
    reportOut->complexPairs = oc.complexPairs;
    reportOut->iterations = oc.iterations;
    reportOut->factorCalls = oc.factorCalls;
    reportOut->factorReuse = oc.factorReuse;
    reportOut->residRel = oc.worstResid;
    return XF_OK;
}

// ── 非对称路径的公共驱动（Arnoldi / Krylov–Schur / 移位反迭代）─────────────
//
//  ⚠ **阶段增长 + 收敛驱动停止**（与对称侧 rev13 裁定 116 同一口径）：
//    ① Krylov 维数的**预算上限**只由 `maxIter` 与 `n` 决定（`howMany` **不**
//    决定子空间维数）；② 阶段按 2 倍增长；③ 停止判据**两道**：选中的特征对
//    **全部**达 `tol` **且** 谱序**已稳定**（相邻两阶段的取值不再移动）。
//
//  ⚠ **不收敛时仍返回已收敛的那部分**（`converged < requested`）：静力屈曲与
//    共振分析里「算出 8 阶够用了」是常态 ⇒ 把已算出的结果丢掉才是浪费。

/// 阶段循环的公共驱动
///
/// @param[in]  ctx          问题上下文
/// @param[in]  schurRestart true = Krylov–Schur（按实不变子空间重启）
/// @param[out] oc           报告计数
/// @param[out] modesOut     出参：特征对数组
/// @param[out] vecsOut      出参：特征向量实部
/// @param[out] imagOut      出参：特征向量虚部
/// @param[out] countOut     出参：特征对数
/// @param[out] rowsOut      出参：行数
/// @param[out] reportOut    出参：报告
/// @return XF_OK；未达容差返回 `XF_LINALG_NO_CONVERGE`（**结果仍已回填**）
XfStatus SolveKrylovPath(const Ctx& ctx, bool schurRestart, Outcome* oc, XfEigenMode** modesOut,
                          XfScalar** vecsOut, XfScalar** imagOut, int32_t* countOut,
                          int64_t* rowsOut, XfEigenReport* reportOut)
{
    const XfEigenOpts& o = *ctx.opts;
    const int64_t n = ctx.n;
    XfArena* arena = ctx.arena;
    const double tol = ctx.tol;

    int64_t mHard = (o.maxIter > 0) ? static_cast<int64_t>(o.maxIter) : kDefaultMaxIter;
    if (mHard > n) {
        mHard = n;
    }
    if (mHard < 1) {
        return XF_BAD_PARAM;
    }
    int64_t mStage = (mHard < kInitialStage) ? mHard : kInitialStage;

    // 与阶段规模无关的缓冲
    double* work = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, 4 * n, &work));
    double* vr = nullptr;
    double* vi = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, n, &vr));
    XF_PROPAGATE(AllocDoubles(arena, n, &vi));
    // 重启块（Krylov–Schur）：n×k
    const int32_t kMax = (static_cast<int64_t>(o.howMany) < n) ? o.howMany
                                                                : static_cast<int32_t>(n);
    double* restart = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, n * static_cast<int64_t>(kMax), &restart));
    int32_t restartCols = 0;

    bool haveStage = false;
    // 最后一次成功阶段的成果（指针有效：Arena 不回收）
    double* bestV = nullptr;
    Cx* bestH = nullptr;
    Cx* bestZ = nullptr;
    int32_t bestM = 0;
    int32_t bestNvec = 0;
    int32_t bestReorth = 0;
    int32_t* bestPick = nullptr;
    Cx* bestLam = nullptr;
    int32_t bestNpick = 0;
    Cx* prevVals = nullptr;
    int32_t prevCount = 0;

    for (;;) {
        const int32_t mCap = static_cast<int32_t>(mStage);
        // ── 阶段工作区（**全部成功才使用**）──
        double* v = nullptr;
        Cx* h = nullptr;
        Cx* z = nullptr;
        double* rotC = nullptr;
        Cx* rotS = nullptr;
        int32_t* pick = nullptr;
        Cx* vals = nullptr;
        Cx* yv = nullptr;
        Cx* bw = nullptr;
        double* resid = nullptr;
        bool* cplx = nullptr;
        Cx* lamAll = nullptr;
        XF_PROPAGATE(AllocDoubles(arena, n * mCap, &v));
        XF_PROPAGATE(AllocCx(arena, static_cast<int64_t>(mCap) * mCap, &h));
        XF_PROPAGATE(AllocCx(arena, static_cast<int64_t>(mCap) * mCap, &z));
        XF_PROPAGATE(AllocDoubles(arena, mCap, &rotC));
        XF_PROPAGATE(AllocCx(arena, mCap, &rotS));
        XF_PROPAGATE(AllocInt32(arena, mCap, &pick));
        XF_PROPAGATE(AllocCx(arena, mCap, &vals));
        XF_PROPAGATE(AllocCx(arena, mCap, &yv));
        XF_PROPAGATE(AllocCx(arena, mCap, &bw));
        XF_PROPAGATE(AllocDoubles(arena, mCap, &resid));
        XF_PROPAGATE(AllocBool(arena, mCap, &cplx));
        XF_PROPAGATE(AllocCx(arena, mCap, &lamAll));

        // ── 建基 ──
        int32_t nvec = 0;
        int32_t reorth = 0;
        if (restartCols > 0) {
            for (int64_t i = 0; i < n * restartCols; ++i) {
                v[i] = restart[i];
            }
        }
        XF_PROPAGATE(BuildKrylovBasis(ctx, v, mCap, restartCols, work, &nvec, &reorth));
        // ── 正交性闸门（重正交后仍近似相关 ⇒ 子空间已退化）──
        if (BasisOrthoError(v, n, nvec) > kOrthoTol) {
            return XF_LINALG_EIGEN_BASIS;
        }
        // ── 显式投影 + 复数 Schur ──
        ProjectH(ctx, v, nvec, h, mCap, work);
        XF_PROPAGATE(SchurQr(h, z, nvec, mCap, rotC, rotS));
        // ── 特征值映射（移位求逆：μ = 1/(λ − σ) ⇒ λ = σ + 1/μ）──
        for (int32_t k = 0; k < nvec; ++k) {
            const Cx mu = h[k + static_cast<int64_t>(mCap) * k];
            if (ctx.ss != nullptr) {
                const double mm = CxAbs(mu);
                if (!(mm > kTinyDenom)) {
                    lamAll[k] = Cx{0.0, 0.0};
                    continue;
                }
                const Cx inv = CxDiv(CxMk(1.0, 0.0), mu);
                lamAll[k] = CxAdd(CxMk(o.sigmaRe, o.sigmaIm), inv);
            } else {
                lamAll[k] = mu;
            }
        }
        // ── 选谱 ──
        const int32_t npick = SelectRitz(o, ctx.ss != nullptr, lamAll, nvec, pick, vals);
        if (npick < 1) {
            if (!haveStage) {
                // 区间内一个都没有 ⇒ **明确拒答**（不静默交付 0 阶）
                return XF_LINALG_NO_CONVERGE;
            }
            break;
        }
        // ── 试算：逐对的**真残差**（与最终收尾同一份代码 ⇒ 口径逐字相同）──
        int32_t converged = 0;
        double worst = 0.0;
        int32_t cplxCount = 0;
        for (int32_t t = 0; t < npick; ++t) {
            const int32_t k = pick[t];
            const Cx lam = lamAll[k];
            double rel = 0.0;
            XF_PROPAGATE(EvalRitzPair(ctx, v, h, z, nvec, mCap, k, lam, vr, vi, work, &rel, yv, bw));
            resid[t] = rel;
            const double lamScale = std::fmax(1.0, CxAbs(lam));
            cplx[t] = (std::fabs(lam.im) > kImagTol * lamScale);
            if (cplx[t]) {
                ++cplxCount;
            }
            if (rel > worst) {
                worst = rel;
            }
            if (rel <= tol) {
                ++converged;
            }
        }
        // ── 停止判据（两道）──
        const bool allConv = (converged == npick) && (npick >= o.howMany);
        const bool stable = PicksStable(prevVals, prevCount, vals, npick, tol);
        // ── 记下本阶段（成功即保留）──
        bestV = v;
        bestH = h;
        bestZ = z;
        bestM = mCap;
        bestNvec = nvec;
        bestReorth = reorth;
        bestPick = pick;
        bestLam = lamAll;
        bestNpick = npick;
        haveStage = true;
        if (allConv && stable) {
            break;
        }
        // ── Krylov–Schur 的重启块：**实不变子空间**（复共轭对取实部/虚部两根）──
        //
        //  ⚠ **为什么不是直接用 Schur 向量**：复数 Schur 的向量是**复数**的，
        //    而 Krylov 基是**实数**的（算子是实的）⇒ 复 Schur 向量不能直接进
        //    实 Krylov 基 ⇒ 必须取「实不变子空间」：复共轭对的 `Re v` 与
        //    `Im v` 张成的二维实子空间对实算子是**不变**的（`A·Re v` 与
        //    `A·Im v` 都落在该子空间内）⇒ 这是复 Schur 与实 Krylov 基之间的
        //    正确桥梁。
        if (schurRestart) {
            int32_t cols = 0;
            for (int32_t t = 0; t < npick && cols < kMax; ++t) {
                const int32_t k = bestPick[t];
                const Cx lam = bestLam[k];
                double rel = 0.0;
                XF_PROPAGATE(EvalRitzPair(ctx, bestV, bestH, bestZ, bestNvec, bestM, k, lam, vr, vi, work,
                                          &rel, yv, bw));
                double* dst = restart + n * cols;
                for (int64_t i = 0; i < n; ++i) {
                    dst[i] = vr[i];
                }
                ++cols;
                if (cplx[t] && cols < kMax) {
                    double* dst2 = restart + n * cols;
                    for (int64_t i = 0; i < n; ++i) {
                        dst2[i] = vi[i];
                    }
                    ++cols;
                }
            }
            // 重启块正交化（去掉重复方向）
            int32_t keep = 0;
            for (int32_t j = 0; j < cols; ++j) {
                double* q = restart + n * j;
                double nrm0 = Norm2(q, n);
                if (!(nrm0 > 0.0)) {
                    continue;
                }
                for (int32_t pass = 0; pass < 2; ++pass) {
                    OrthoAgainstBasis(q, restart, n, keep);
                }
                const double nrm = Norm2(q, n);
                if (!(nrm > kBreakdownRel * nrm0)) {
                    continue;
                }
                const double inv = 1.0 / nrm;
                for (int64_t i = 0; i < n; ++i) {
                    q[i] *= inv;
                }
                ++keep;
            }
            restartCols = keep;
        }
        // ── 阶段推进 ──
        prevVals = vals;
        prevCount = npick;
        if (mStage >= mHard) {
            break;   // 已到预算上限
        }
        mStage = (mStage * 2 < mHard) ? (mStage * 2) : mHard;
    }

    if (!haveStage) {
        return XF_LINALG_NO_CONVERGE;
    }
    // ── 最终收尾：用**最后一次成功阶段**重算逐对结果（同一份代码 ⇒ 同口径）──
    double* outRe = nullptr;
    double* outIm = nullptr;
    double* outResid = nullptr;
    Cx* outLam = nullptr;
    bool* outCplx = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, n * bestNpick, &outRe));
    XF_PROPAGATE(AllocDoubles(arena, n * bestNpick, &outIm));
    XF_PROPAGATE(AllocDoubles(arena, bestNpick, &outResid));
    XF_PROPAGATE(AllocCx(arena, bestNpick, &outLam));
    XF_PROPAGATE(AllocBool(arena, bestNpick, &outCplx));
    // 复算所需的工作区（与阶段同规模）
    Cx* y2 = nullptr;
    Cx* bw2 = nullptr;
    XF_PROPAGATE(AllocCx(arena, bestM, &y2));
    XF_PROPAGATE(AllocCx(arena, bestM, &bw2));
    int32_t converged = 0;
    double worst = 0.0;
    int32_t cplxCount = 0;
    for (int32_t t = 0; t < bestNpick; ++t) {
        const int32_t k = bestPick[t];
        const Cx lam = bestLam[k];
        double rel = 0.0;
        XF_PROPAGATE(EvalRitzPair(ctx, bestV, bestH, bestZ, bestNvec, bestM, k, lam, outRe + n * t,
                                  outIm + n * t, work, &rel, y2, bw2));
        outResid[t] = rel;
        outLam[t] = lam;
        const double lamScale = std::fmax(1.0, CxAbs(lam));
        outCplx[t] = (std::fabs(lam.im) > kImagTol * lamScale);
        if (!outCplx[t]) {
            // 实特征值：虚部是**舍入级残差**（实测 −2.0e-18）⇒ 交付时归零
            // （与对称侧「实特征值即实数」的呈现一致）。
            outLam[t].im = 0.0;
        }
        if (outCplx[t]) {
            ++cplxCount;
        }
        if (rel > worst) {
            worst = rel;
        }
        if (rel <= tol) {
            ++converged;
        }
    }
    // ── 共轭配对校验（真实矩阵的谱必成共轭对；配不上 ⇒ 数值已不可信）──
    //
    //  ⚠ **配对必须在「完整谱」里找**，不能在「已交付的一半」里找：公共面的契约
    //    是**复共轭对只回填一半** ⇒ 交付集合里**必然**没有伙伴 ⇒ 在交付集合里
    //    找 ⇒ 每个复特征值都误判「配不上」⇒ 恒返 REALITY（实测：4×4 伴随阵
    //    的谱 {±i, 2, 3} 被拒 ⇒ `modes` 为 0）。
    for (int32_t t = 0; t < bestNpick; ++t) {
        if (!outCplx[t]) {
            continue;
        }
        bool paired = false;
        for (int32_t s = 0; s < bestNvec; ++s) {
            const Cx d = CxSub(bestLam[s], CxConj(outLam[t]));
            const double scale = std::fmax(1.0, CxAbs(outLam[t]));
            if (CxAbs(d) <= 1.0e-8 * scale) {
                paired = true;
                break;
            }
        }
        if (!paired) {
            return XF_LINALG_EIGEN_REALITY;
        }
    }
    oc->count = bestNpick;
    oc->requested = (o.which == XF_EIGEN_WHICH_ALL) ? bestNpick : o.howMany;
    oc->converged = converged;
    oc->complexPairs = cplxCount;
    oc->iterations = bestNvec;
    oc->reorth = bestReorth;
    oc->worstResid = worst;
    oc->factorCalls = (ctx.ss != nullptr) ? ctx.ss->calls : 0;
    oc->factorReuse = (ctx.ss != nullptr) ? ctx.ss->reuse : 0;
    XF_PROPAGATE(Assemble(arena, n, outRe, outIm, outResid, outLam, outCplx, bestNpick, *oc, modesOut,
                          vecsOut, imagOut, countOut, rowsOut, reportOut));
    if (converged < bestNpick || bestNpick < o.howMany) {
        return XF_LINALG_NO_CONVERGE;
    }
    return XF_OK;
}

// ── LOBPCG（对称块子空间 + 局部最优 Rayleigh–Ritz）─────────────────────────
//
//  ⚠ **LOBPCG 是对称方法**：算子必须对称 ⇒ 非对称矩阵进这条路 ⇒ **明确拒答**
//    （`XF_BAD_PARAM`）而不是跑出一个错的谱。
//  ⚠ **不预条件**：公共面没有可用的对称预条件器通道（`Precond` 族的 vtable 槽
//    集已冻结）⇒ 本实现是**无预条件**的 LOBPCG ⇒ 收敛是线性的（块幂迭代的
//    收敛率）⇒ 大谱隙问题上收敛慢是**预期行为**，不是缺陷。
//
//  迭代（K=块宽=howMany）：
//    ① `AX = A·X`；② `X` 上的 Rayleigh–Ritz ⇒ `Λ`；③ `W = AX − X·Λ`（残差块）；
//    ④ `W` 对 `X` 正交化；⑤ `S = orth([X, W, P])`；⑥ `S` 上的 Rayleigh–Ritz ⇒
//    取最小的 K 个 ⇒ `X ← S·Y_K`，`P ← W·Y_W + P·Y_P`。

/// LOBPCG 路径
///
/// @return XF_OK；未达容差返回 `XF_LINALG_NO_CONVERGE`（**结果仍已回填**）
XfStatus SolveLobpcgPath(const Ctx& ctx, Outcome* oc, XfEigenMode** modesOut, XfScalar** vecsOut,
                          XfScalar** imagOut, int32_t* countOut, int64_t* rowsOut,
                          XfEigenReport* reportOut)
{
    const XfEigenOpts& o = *ctx.opts;
    const int64_t n = ctx.n;
    XfArena* arena = ctx.arena;
    const double tol = ctx.tol;
    const int32_t k = (static_cast<int64_t>(o.howMany) < n) ? o.howMany
                                                            : static_cast<int32_t>(n);
    const int32_t kk = 3 * k;   // 联合子空间的维数上界
    // ⚠ **`which` 分两端**：小端 = Rayleigh 商极小化（取最小 k）；大端 = 极大化
    //   （取最大 k，残差方向取反 ⇒ 见下文 ③）。`ALL`（谱区间）按对称侧同口径：
    //   在**已收敛的那 k 个**里做区间筛选（LOBPCG 是部分谱方法 ⇒ 区间外 ⇒ 拒答）。
    const bool ascent = (o.which == XF_EIGEN_WHICH_LARGE);

    double* x = nullptr;
    double* ax = nullptr;
    double* w = nullptr;
    double* pdir = nullptr;
    double* s = nullptr;
    double* work = nullptr;
    double* proj = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, n * k, &x));
    XF_PROPAGATE(AllocDoubles(arena, n * k, &ax));
    XF_PROPAGATE(AllocDoubles(arena, n * k, &w));
    XF_PROPAGATE(AllocDoubles(arena, n * k, &pdir));
    XF_PROPAGATE(AllocDoubles(arena, n * kk, &s));
    XF_PROPAGATE(AllocDoubles(arena, n, &work));
    XF_PROPAGATE(AllocDoubles(arena, static_cast<int64_t>(kk) * kk, &proj));
    double* dvals = nullptr;
    double* evecs = nullptr;
    double* colTmp = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, kk, &dvals));
    XF_PROPAGATE(AllocDoubles(arena, static_cast<int64_t>(kk) * kk, &evecs));
    XF_PROPAGATE(AllocDoubles(arena, kk, &colTmp));   // 排序时的「待插入列」备份
    double* lam = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, k, &lam));

    // ── 起块（确定性；正交归一）──
    for (int32_t c = 0; c < k; ++c) {
        double* col = x + n * c;
        FillStartVector(col, n, kStartSeed + static_cast<uint64_t>(c) * 0xD1B54A32D192ED03ull);
        for (int32_t j = 0; j < c; ++j) {
            const double* q = x + n * j;
            double dot = 0.0;
            for (int64_t i = 0; i < n; ++i) {
                dot += q[i] * col[i];
            }
            for (int64_t i = 0; i < n; ++i) {
                col[i] -= dot * q[i];
            }
        }
        const double nrm = Norm2(col, n);
        if (!(nrm > 0.0)) {
            return XF_LINALG_EIGEN_BASIS;
        }
        const double inv = 1.0 / nrm;
        for (int64_t i = 0; i < n; ++i) {
            col[i] *= inv;
        }
    }

    const int32_t maxIter = (o.maxIter > 0) ? o.maxIter : kDefaultMaxIter;
    double worst = 0.0;
    int32_t iter = 0;
    for (iter = 1; iter <= maxIter; ++iter) {
        // ① AX = A·X
        for (int32_t c = 0; c < k; ++c) {
            ApplyA(ctx, x + n * c, ax + n * c);
        }
        // ② X 上的 Rayleigh–Ritz（T = XᵀAX；**对称** ⇒ 只算上三角）
        for (int32_t i = 0; i < k; ++i) {
            for (int32_t j = 0; j < k; ++j) {
                double acc = 0.0;
                for (int64_t t = 0; t < n; ++t) {
                    acc += x[t + n * i] * ax[t + n * j];
                }
                proj[static_cast<size_t>(i) * k + j] = acc;
            }
        }
        if (!JacobiSym(proj, k, lam, evecs, kJacobiSweep)) {
            return XF_LINALG_NO_CONVERGE;
        }
        // 升序（Jacobi 的输出顺序不保证升序 ⇒ 稳定插入排序）
        //
        //  ⚠ **排序必须把「特征向量列」与「特征值」同步搬**：只搬特征值 ⇒
        //    `X ← X·Y` 用的是错位的特征向量 ⇒ 子空间漂移 ⇒ Ritz 值全错
        //    （实测：LOBPCG 与 Lanczos 的谱差 1.0）。
        //  ⚠ **待插入的那一列必须先备份**：搬移过程会覆盖它原来的位置。
        for (int32_t i = 1; i < k; ++i) {
            const double key = lam[i];
            for (int32_t c = 0; c < k; ++c) {
                colTmp[c] = evecs[static_cast<size_t>(c) * k + i];
            }
            int32_t j = i - 1;
            while (j >= 0 && lam[j] > key) {
                lam[j + 1] = lam[j];
                for (int32_t c = 0; c < k; ++c) {
                    evecs[static_cast<size_t>(c) * k + j + 1] = evecs[static_cast<size_t>(c) * k + j];
                }
                --j;
            }
            lam[j + 1] = key;
            for (int32_t c = 0; c < k; ++c) {
                evecs[static_cast<size_t>(c) * k + j + 1] = colTmp[c];
            }
        }
        // X ← X·Y，AX ← AX·Y
        double* xn = nullptr;
        double* axn = nullptr;
        XF_PROPAGATE(AllocDoubles(arena, n * k, &xn));
        XF_PROPAGATE(AllocDoubles(arena, n * k, &axn));
        for (int32_t i = 0; i < n; ++i) {
            for (int32_t c = 0; c < k; ++c) {
                double accX = 0.0;
                double accA = 0.0;
                for (int32_t j = 0; j < k; ++j) {
                    const double yv = evecs[static_cast<size_t>(j) * k + c];
                    accX += x[i + n * j] * yv;
                    accA += ax[i + n * j] * yv;
                }
                xn[i + n * c] = accX;
                axn[i + n * c] = accA;
            }
        }
        // ③ 残差块 W = AX − X·Λ（**大端（`L`）时取反** ⇒ 变成「上山」方向）
        //
        //  ⚠ **LOBPCG 是对称方法，但 `which` 仍须分两端**：小端做**极小化**
        //    （Rayleigh 商下降 ⇒ 收敛到最小特征值），大端做**极大化**
        //    （残差取反 ⇒ 收敛到最大特征值）。若两端都取最小 ⇒ `WHICH_LARGE`
        //    会**静默交付最小谱**（与公共头的语义相反 ⇒ 静默代跑最难查）。
        const double wsign = ascent ? -1.0 : 1.0;
        worst = 0.0;
        for (int32_t c = 0; c < k; ++c) {
            double* wc = w + n * c;
            double rr = 0.0;
            for (int64_t i = 0; i < n; ++i) {
                wc[i] = wsign * (axn[i + n * c] - lam[c] * xn[i + n * c]);
                rr += wc[i] * wc[i];
            }
            const double rnorm = std::sqrt(rr);
            const double denom = std::fabs(lam[c]);
            const double rel = rnorm / ((denom > kTinyDenom) ? denom : kTinyDenom);
            if (rel > worst) {
                worst = rel;
            }
        }
        if (worst <= tol) {
            // ── 收尾：结果已就位（X = 特征向量，Λ = 特征值）──
            double* outRe = nullptr;
            double* outIm = nullptr;
            double* outResid = nullptr;
            Cx* outLam = nullptr;
            bool* outCplx = nullptr;
            XF_PROPAGATE(AllocDoubles(arena, n * k, &outRe));
            XF_PROPAGATE(AllocDoubles(arena, n * k, &outIm));
            XF_PROPAGATE(AllocDoubles(arena, k, &outResid));
            XF_PROPAGATE(AllocCx(arena, k, &outLam));
            XF_PROPAGATE(AllocBool(arena, k, &outCplx));
            for (int32_t c = 0; c < k; ++c) {
                double* dst = outRe + n * c;
                for (int64_t i = 0; i < n; ++i) {
                    dst[i] = xn[i + n * c];
                    outIm[i + n * c] = 0.0;
                }
                // 真残差复算（与 Arnoldi 路径同一口径）
                ApplyA(ctx, dst, work);
                double rr = 0.0;
                for (int64_t i = 0; i < n; ++i) {
                    const double d = work[i] - lam[c] * dst[i];
                    rr += d * d;
                }
                const double rnorm = std::sqrt(rr);
                const double denom = std::fabs(lam[c]);
                outResid[c] = rnorm / ((denom > kTinyDenom) ? denom : kTinyDenom);
                outLam[c] = CxMk(lam[c], 0.0);
                outCplx[c] = false;
            }
            const int32_t nOut = CompactByInterval(o, outRe, outIm, outResid, outLam, outCplx, k, n);
            if (nOut < 1) {
                return XF_LINALG_NO_CONVERGE;   // 谱区间内一个都没有 ⇒ 明确拒答
            }
            oc->count = nOut;
            oc->requested = (o.which == XF_EIGEN_WHICH_ALL) ? nOut : o.howMany;
            oc->converged = nOut;
            oc->complexPairs = 0;
            oc->iterations = iter;
            oc->reorth = 0;
            oc->worstResid = outResid[0];
            for (int32_t c = 1; c < nOut; ++c) {
                if (outResid[c] > oc->worstResid) {
                    oc->worstResid = outResid[c];
                }
            }
            oc->factorCalls = 0;
            oc->factorReuse = 0;
            XF_PROPAGATE(Assemble(arena, n, outRe, outIm, outResid, outLam, outCplx, nOut, *oc, modesOut,
                                  vecsOut, imagOut, countOut, rowsOut, reportOut));
            return XF_OK;
        }
        // ④ W 对 X 正交化（两遍）
        for (int32_t c = 0; c < k; ++c) {
            double* wc = w + n * c;
            for (int32_t pass = 0; pass < 2; ++pass) {
                OrthoAgainstBasis(wc, x, n, k);
            }
            const double nrm = Norm2(wc, n);
            if (nrm > 0.0) {
                const double inv = 1.0 / nrm;
                for (int64_t i = 0; i < n; ++i) {
                    wc[i] *= inv;
                }
            }
        }
        // ⑤ S = orth([X, W, P])（联合 MGS，顺序固定 ⇒ 确定性）
        int32_t sCols = 0;
        for (int32_t c = 0; c < k; ++c) {
            double* dst = s + n * sCols;
            for (int64_t i = 0; i < n; ++i) {
                dst[i] = x[i + n * c];
            }
            ++sCols;
        }
        for (int32_t c = 0; c < k; ++c) {
            double* dst = s + n * sCols;
            for (int64_t i = 0; i < n; ++i) {
                dst[i] = w[i + n * c];
            }
            ++sCols;
        }
        for (int32_t c = 0; c < k; ++c) {
            double* dst = s + n * sCols;
            for (int64_t i = 0; i < n; ++i) {
                dst[i] = pdir[i + n * c];
            }
            ++sCols;
        }
        int32_t keep = 0;
        for (int32_t j = 0; j < sCols; ++j) {
            double* q = s + n * j;
            double nrm0 = Norm2(q, n);
            if (!(nrm0 > 0.0)) {
                continue;
            }
            for (int32_t pass = 0; pass < 2; ++pass) {
                OrthoAgainstBasis(q, s, n, keep);
            }
            const double nrm = Norm2(q, n);
            if (!(nrm > kBreakdownRel * nrm0)) {
                continue;
            }
            const double inv = 1.0 / nrm;
            for (int64_t i = 0; i < n; ++i) {
                q[i] *= inv;
            }
            ++keep;
        }
        if (keep < k) {
            return XF_LINALG_EIGEN_BASIS;
        }
        // ⑥ S 上的 Rayleigh–Ritz（G = SᵀAS；对称）
        //    G = Sᵀ·(A·S)：逐列算 A·S（不存 A·S ⇒ 省一份 n×3k 缓冲）
        for (int32_t j = 0; j < keep; ++j) {
            ApplyA(ctx, s + n * j, work);
            for (int32_t i = 0; i < keep; ++i) {
                double acc = 0.0;
                for (int64_t t = 0; t < n; ++t) {
                    acc += s[t + n * i] * work[t];
                }
                proj[static_cast<size_t>(i) * keep + j] = acc;
            }
        }
        if (!JacobiSym(proj, keep, dvals, evecs, kJacobiSweep)) {
            return XF_LINALG_NO_CONVERGE;
        }
        // 选中 k 个：小端取**最小** k 个（列 0..k−1）；大端取**最大** k 个
        //（列 keep−k..keep−1；数组已升序 ⇒ 取末 k 个仍是升序 ⇒ 与对称侧
        //  `SelectPicks` 的「大端 = 升序排列的后 k 个」同口径）。
        //
        //  ⚠ 同上：特征向量列必须与特征值**同步**搬，且待插入的列先备份。
        for (int32_t i = 1; i < keep; ++i) {
            const double key = dvals[i];
            for (int32_t c = 0; c < keep; ++c) {
                colTmp[c] = evecs[static_cast<size_t>(c) * keep + i];
            }
            int32_t j = i - 1;
            while (j >= 0 && dvals[j] > key) {
                dvals[j + 1] = dvals[j];
                for (int32_t c = 0; c < keep; ++c) {
                    evecs[static_cast<size_t>(c) * keep + j + 1] =
                        evecs[static_cast<size_t>(c) * keep + j];
                }
                --j;
            }
            dvals[j + 1] = key;
            for (int32_t c = 0; c < keep; ++c) {
                evecs[static_cast<size_t>(c) * keep + j + 1] = colTmp[c];
            }
        }
        // X ← S·Y_k；P ← W·Y_W + P·Y_P
        const int32_t yoff = ascent ? (keep - k) : 0;   // 大端取末 k 列（升序不变）
        for (int32_t i = 0; i < n; ++i) {
            for (int32_t c = 0; c < k; ++c) {
                double accX = 0.0;
                double accP = 0.0;
                for (int32_t j = 0; j < keep; ++j) {
                    const double yv = evecs[static_cast<size_t>(j) * keep + (yoff + c)];
                    accX += s[i + n * j] * yv;
                    if (j >= k) {
                        // j ∈ [k, 2k) ⇒ W 块；j ∈ [2k, 3k) ⇒ P 块
                        const int32_t blk = (j < 2 * k) ? (j - k) : (j - 2 * k);
                        const double* src = (j < 2 * k) ? (w + n * blk) : (pdir + n * blk);
                        accP += src[i] * yv;
                    }
                }
                xn[i + n * c] = accX;
                pdir[i + n * c] = accP;
            }
        }
        for (int64_t i = 0; i < n * k; ++i) {
            x[i] = xn[i];
        }
    }
    // ── 未收敛：仍交付**已算出的那部分**（与对称侧同语义）──
    double* outRe = nullptr;
    double* outIm = nullptr;
    double* outResid = nullptr;
    Cx* outLam = nullptr;
    bool* outCplx = nullptr;
    XF_PROPAGATE(AllocDoubles(arena, n * k, &outRe));
    XF_PROPAGATE(AllocDoubles(arena, n * k, &outIm));
    XF_PROPAGATE(AllocDoubles(arena, k, &outResid));
    XF_PROPAGATE(AllocCx(arena, k, &outLam));
    XF_PROPAGATE(AllocBool(arena, k, &outCplx));
    int32_t converged = 0;
    double wres = 0.0;
    for (int32_t c = 0; c < k; ++c) {
        double* dst = outRe + n * c;
        for (int64_t i = 0; i < n; ++i) {
            dst[i] = x[i + n * c];
            outIm[i + n * c] = 0.0;
        }
        ApplyA(ctx, dst, work);
        double rr = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double d = work[i] - lam[c] * dst[i];
            rr += d * d;
        }
        const double rnorm = std::sqrt(rr);
        const double denom = std::fabs(lam[c]);
        outResid[c] = rnorm / ((denom > kTinyDenom) ? denom : kTinyDenom);
        outLam[c] = CxMk(lam[c], 0.0);
        outCplx[c] = false;
        if (outResid[c] <= tol) {
            ++converged;
        }
        if (outResid[c] > wres) {
            wres = outResid[c];
        }
    }
    const int32_t nOut = CompactByInterval(o, outRe, outIm, outResid, outLam, outCplx, k, n);
    if (nOut < 1) {
        return XF_LINALG_NO_CONVERGE;   // 谱区间内一个都没有 ⇒ 明确拒答
    }
    oc->count = nOut;
    oc->requested = (o.which == XF_EIGEN_WHICH_ALL) ? nOut : o.howMany;
    oc->converged = converged;
    oc->complexPairs = 0;
    oc->iterations = iter;
    oc->reorth = 0;
    oc->worstResid = wres;
    oc->factorCalls = 0;
    oc->factorReuse = 0;
    XF_PROPAGATE(Assemble(arena, n, outRe, outIm, outResid, outLam, outCplx, nOut, *oc, modesOut, vecsOut,
                          imagOut, countOut, rowsOut, reportOut));
    return XF_LINALG_NO_CONVERGE;
}

}  // namespace

extern "C" {

XfStatus XfEigenAsym_Solve(XfArena* arena, XfMat a, const XfEigenOpts* opts, XfMat shifted,
                            XfEigenMode** modes, XfScalar** vecs, XfScalar** imag, int32_t* count,
                            int64_t* rows, XfEigenReport* report)
{
    if (arena == nullptr || a == XF_HANDLE_NULL || opts == nullptr || modes == nullptr ||
        vecs == nullptr || imag == nullptr || count == nullptr || rows == nullptr ||
        report == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfEigenOpts))) {
        return XF_BAD_PARAM;
    }
    if (opts->howMany <= 0) {
        return XF_BAD_PARAM;
    }
    // ── 取模式视图与数值段 ──
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XfStatus st = XfCsr_PatternView(a, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind);
    if (st != XF_OK) {
        return st;   // 悬空句柄 ⇒ XF_STALE_HANDLE（原样透传）
    }
    void* raw = nullptr;
    st = XfMat_Data(a, &raw);
    if (st != XF_OK) {
        return st;
    }
    if (n <= 0 || rowPtr == nullptr || colIdx == nullptr || raw == nullptr) {
        return XF_BAD_PARAM;
    }
    if (valueKind != XF_VALUE_F64) {
        return XF_BAD_PARAM;   // 本层只处理 F64 数值
    }
    const bool isLobpcg = (opts->kind == XF_EIGEN_LOBPCG);
    const bool isShift = (opts->kind == XF_EIGEN_INVERSE_ITER);
    if (isLobpcg) {
        // LOBPCG 要求**对称**算子：一般存储 ⇒ 显式校验对称性
        if (symmetry != XF_MAT_SYMMETRIC) {
            const double asym = AsymmetryRel(rowPtr, colIdx, static_cast<const double*>(raw), n);
            if (asym > kSymTol) {
                return XF_BAD_PARAM;   // 非对称矩阵进 LOBPCG ⇒ 明确拒答
            }
        }
    }
    if (isShift && shifted == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;   // 移位反迭代必须挂接已分解的移位矩阵
    }
    if (isShift && opts->shiftInvert == 0) {
        return XF_BAD_PARAM;
    }

    Ctx ctx;
    ctx.arena = arena;
    ctx.opts = opts;
    ctx.n = n;
    ctx.rowPtr = rowPtr;
    ctx.colIdx = colIdx;
    ctx.val = static_cast<const double*>(raw);
    ctx.symExpand = (symmetry == XF_MAT_SYMMETRIC);
    ctx.tol = (opts->tol > 0.0) ? opts->tol : kDefaultTol;

    ShiftSolver ss;
    if (isShift) {
        st = ss.Init(shifted, arena, n);
        if (st != XF_OK) {
            return st;
        }
        ctx.ss = &ss;
    }

    Outcome oc;
    XfEigenMode* outModes = nullptr;
    XfScalar* outVecs = nullptr;
    XfScalar* outImag = nullptr;
    int32_t outCount = 0;
    int64_t outRows = 0;
    XfEigenReport outReport{};
    st = XF_OK;
    if (isLobpcg) {
        st = SolveLobpcgPath(ctx, &oc, &outModes, &outVecs, &outImag, &outCount, &outRows,
                             &outReport);
    } else {
        const bool schur = (opts->kind == XF_EIGEN_KRYLOV_SCHUR);
        st = SolveKrylovPath(ctx, schur, &oc, &outModes, &outVecs, &outImag, &outCount, &outRows,
                             &outReport);
    }
    if (isShift) {
        ss.Release();
    }
    if (st != XF_OK && st != XF_LINALG_NO_CONVERGE) {
        return st;   // **除 NO_CONVERGE 外一律不出参**
    }
    if (outCount < 1) {
        return (st == XF_OK) ? XF_LINALG_NO_CONVERGE : st;
    }
    *modes = outModes;
    *vecs = outVecs;
    *imag = outImag;
    *count = outCount;
    *rows = outRows;
    *report = outReport;
    return st;
}

}  // extern "C"
