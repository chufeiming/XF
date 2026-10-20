/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   DenseTrans.cpp
 *  模块:   linalg（L2） / dense（稠密线代 · 转置族与矩阵级运算）
 *  职责:   稠密族 5 个带转置/半区的入口（`XfDense_Gemv` / `XfDense_Gemm` /
 *          `XfDense_Syrk` / `XfDense_Trsv` / `XfDense_Trsm`）的**真实实现**
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件只承担 5 个入口**（稠密族另 14 个入口由 `DenseBlas.cpp` /
 *      `DenseCheck.cpp` / `DenseFactor.cpp` / `DenseQr.cpp` 承担）⇒ 符号不重叠。
 *
 *      **形状口径（逐字取自 `Dense.h` rev3 的 @param 与 @note）**：
 *        ① `Gemv`：`A` **恒为 m×n**，元素在 `a[i*lda + j]`；`N` ⇒ `x` 长 n、
 *           `y` 长 m；`T` ⇒ `op(A) = Aᵀ` 是 n×m ⇒ `x` 长 m、`y` 长 n。
 *        ② `Gemm`：**存储形状随 `trans` 变**（BLAS 口径）：`transA == N` ⇒
 *           `A` 是 m×k；`transA == T` ⇒ `A` 是 k×m（`transB` 同款）。
 *        ③ `Syrk`：`N` ⇒ `A` 是 n×k；`T` ⇒ `A` 是 k×n；两情形 `op(A)` 都
 *           是 n×k ⇒ `C` 是 n×n。
 *        ④ `Trsv` / `Trsm`：**只读 `uplo` 指定的那一半**；`T` 解的是**被存
 *           三角阵的转置** ⇒ 元素取 `a[j*lda + i]`（`j` 跨步）。
 *
 *      **leading dimension 下界逐字取自冻结头** ⇒ 不足即 `XF_BAD_PARAM`。
 *      ⚠ 该组下界在冻结头内部**不自洽**（`Gemv` 的 `T` 分支与 `Syrk`/`Trsm`
 *        的下界按「行数」给，而行主序寻址的安全下界是「列数」）：已**回报
 *        负责人待裁**，本实现**逐字照冻结头执行**（不自行改口径）。
 *
 *      **索引一律用 `int64_t`**（D-10 裁定 60：`i` 与 `lda` 各 ≤ 2³¹ ⇒ 乘积可
 *      超 `int32_t` ⇒ 越界写）⇒ 全程 `int64_t` 下标，**不用 `int32_t` 中间量**。
 *
 *      **算术只有一份**：点积走 `XfVec_DotRaw`、axpy 走 `XfVec_AxpyRaw`、缩放
 *      走 `XfVec_ScalRaw`（定义于 `Sparse/Csr.cpp`）⇒ 稠密层与稀疏层同一条
 *      算术路径；层内核要求两个操作数都连续 ⇒ 跨步路径（转置的列、三角求解
 *      的列向量）用**显式升序折叠**（同一求和序）⇒ **不复制任何已有的核**。
 *
 *      **确定性**：归约按下标**升序串行折叠**（无并行归约树、无 RNG、无哈希
 *      序遍历）⇒ 同一输入两次调用逐位相同（G8 门禁 / DC-62）。
 *
 *      **失败纪律**：除 `XF_OVERFLOW` 外**不写出参**；奇异（对角元为 0）与
 *      非有限对角元**先预检再写**⇒ 解向量不被写；`XF_OVERFLOW` 是唯一豁免码。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/dense（include/XF/Linalg/Dense.h）、linalg/internal（层内核）
 *  导出:   XfDense_Gemv、XfDense_Gemm、XfDense_Syrk、XfDense_Trsv、XfDense_Trsm
 *  不变量: 除 XF_OVERFLOW 外失败不写出参；归约按下标升序串行折叠；两次调用逐位相同
 *  线程:   immutable（无跨调用状态；可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-TRANS：5 个入口由桩转真实实现）
 *      2026-10-20  rev2  修 `DC2-58`（`Trsm` 的 `α = 0` ⇒ `X` 逐位 `0⁺`）与
 *                        三角求解的**非有限对角元**漏检（冻结头失败矩阵）
 *============================================================================*/
#include "XF/Linalg/Dense.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
// `XfVec_AxpyRaw` / `XfVec_ScalRaw` / `XfVec_DotRaw` 定义于 `Sparse/Csr.cpp`。
#include "LinalgInternal.h"

#include <cmath>
#include <cstdint>

namespace {

/// **维数上界**（D-10 裁定 54）：维数不得超过 `INT32_MAX` ⇒ 越界返回
/// `XF_BAD_PARAM`，**不静默截断**。leading dimension 同受此约束（裁定 60）。
constexpr int64_t kDimMax = static_cast<int64_t>(INT32_MAX);

/// 标量有限性判定（内核禁异常 ⇒ NaN/Inf 只能这样查；`std::isfinite` 不抛异常）
inline bool IsFinite(XfScalar v)
{
    return std::isfinite(v);
}

/// `trans` 枚举合法性（不留空洞：`N == 0`、`T == 1`；越界 ⇒ `XF_BAD_PARAM`）
inline bool IsValidTrans(XfDenseTrans t)
{
    return t == XF_DENSE_TRANS_N || t == XF_DENSE_TRANS_T;
}

/// `uplo` 枚举合法性（不留空洞：`LOWER == 0`、`UPPER == 1`）
inline bool IsValidUplo(XfDenseUplo u)
{
    return u == XF_DENSE_UPLO_LOWER || u == XF_DENSE_UPLO_UPPER;
}

/// **零商的符号约定（族级「`0⁺`」纪律）**：分子**恰为 0** 时，商取 **`+0.0`**
/// （IEEE 的「首选零」）—— 不能直接做除法：`(+0.0) / (负对角元) = -0.0` ⇒ 零解
/// 会带**负号位**。判据 `DC2-58`（`Trsm` 的 `α = 0` ⇒ `X` **逐位**为 `0⁺`）与
/// 族内 `XfDense_Scal` 的 `DC-06`（`α = 0` ⇒ 写 `+0.0`）同款纪律。
/// @note 只在分子**精确为 0** 时生效；非零分子走原除法（舍入路径不变）。
inline XfScalar DivPreferredZero(XfScalar num, XfScalar den)
{
    return (num == 0.0) ? 0.0 : (num / den);
}

}  // namespace

extern "C" {

/// 矩阵-向量乘：`y ← alpha·op(A)·x + beta·y`（A 为 m×n 行主序）
///
/// @note **零维语义分 `trans` 两行**（D-10 裁定 62 / `Dense.h` rev3）：
///       内维（`N` ⇒ `n`；`T` ⇒ `m`）为 0 ⇒ `y ← beta·y`（**按 beta 缩放**，
///       不是"不写"）；外维（`N` ⇒ `m`；`T` ⇒ `n`）为 0 ⇒ `y` **不写**。
/// @note `trans == T` 走**跨步累加**（`A` 的列是跨步的，`DotRaw` 不适用）：
///       `y ← beta·y` 后逐行 `axpy` ⇒ 内积的求和序仍是**升序串行**。
XfStatus XfDense_Gemv(XfDenseTrans trans, int64_t m, int64_t n, XfScalar alpha,
                      const XfScalar* a, int64_t lda, const XfScalar* x, XfScalar beta,
                      XfScalar* y)
{
    if (!IsValidTrans(trans)) {
        return XF_BAD_PARAM;
    }
    if (m < 0 || m > kDimMax || n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr || x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    // 内维 / 外维随 `trans` 换角色（rev3 零维两行）
    const int64_t inner = (trans == XF_DENSE_TRANS_N) ? n : m;
    const int64_t outer = (trans == XF_DENSE_TRANS_N) ? m : n;
    // leading dimension 下界（逐字取自冻结头 @param）
    const int64_t ldaNeed = (trans == XF_DENSE_TRANS_N) ? n : m;
    if (m > 0 && n > 0 && lda < ldaNeed) {
        return XF_BAD_PARAM;               // lda 不足（空矩阵无元素可读 ⇒ 不查）
    }
    if (outer == 0) {
        return XF_OK;                      // 外维为 0 ⇒ 没有元素可写 ⇒ y 不写
    }
    if (inner == 0) {
        // 内维为 0 ⇒ y ← beta·y（按 beta 缩放；复用层内核的缩放路径）
        return XfVec_ScalRaw(y, beta, outer);
    }
    if (trans == XF_DENSE_TRANS_N) {
        // op(A) = A：第 i 行**连续**（`a + i*lda`，长度 n）⇒ 点积走层内核
        for (int64_t i = 0; i < outer; ++i) {
            XfScalar s = 0.0;
            const XfStatus st = XfVec_DotRaw(a + i * lda, x, inner, &s);
            if (st != XF_OK) {
                return st;                 // 不写出参（层内核对非有限值报 OVERFLOW）
            }
            const XfScalar v = alpha * s + beta * y[i];
            if (!IsFinite(v)) {
                return XF_OVERFLOW;        // 唯一被豁免、可写部分结果的码
            }
            y[i] = v;
        }
        return XF_OK;
    }
    // op(A) = Aᵀ：第 i 个结果是 A 的**第 i 列**（跨步）⇒ 层内核的 axpy 不可直接
    // 用在列上；改用「先按 beta 缩放 y，再按行 axpy」的等价式：
    //   y_i = beta·y0_i + Σ_j (alpha·x_j)·A(j,i)
    // ⇒ 内积的求和序仍是**下标升序串行**（与 `N` 路径同序）。
    {
        const XfStatus st0 = XfVec_ScalRaw(y, beta, outer);
        if (st0 != XF_OK) {
            return st0;
        }
        for (int64_t j = 0; j < inner; ++j) {
            const XfScalar coef = alpha * x[j];
            const XfStatus st = XfVec_AxpyRaw(coef, y, a + j * lda, outer);
            if (st != XF_OK) {
                return st;                 // 不写出参（OVERFLOW 除外）
            }
        }
        return XF_OK;
    }
}

/// 矩阵-矩阵乘：`C ← alpha·op(A)·op(B) + beta·C`
///
/// @note **零维语义**：`k == 0`（内维为 0）⇒ `C ← beta·C`（**按 beta 缩放**）；
///       `m == 0` 或 `n == 0` ⇒ `C` 没有元素可写（不写）。
/// @note 内积的**两个操作数必有一个跨步**（`op(A)` 的行 / `op(B)` 的列）⇒
///       层内核 `XfVec_DotRaw`（要求两操作数都连续）不适用 ⇒ 本 TU 内**显式
///       升序折叠**（同一求和序；不复制任何已有的核）。
XfStatus XfDense_Gemm(XfDenseTrans transA, XfDenseTrans transB, int64_t m, int64_t n,
                      int64_t k, XfScalar alpha, const XfScalar* a, int64_t lda,
                      const XfScalar* b, int64_t ldb, XfScalar beta, XfScalar* c,
                      int64_t ldc)
{
    if (!IsValidTrans(transA) || !IsValidTrans(transB)) {
        return XF_BAD_PARAM;
    }
    if (m < 0 || m > kDimMax || n < 0 || n > kDimMax || k < 0 || k > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax || ldb < 0 || ldb > kDimMax || ldc < 0 || ldc > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr || b == nullptr || c == nullptr) {
        return XF_BAD_PARAM;
    }
    // leading dimension 下界（逐字取自冻结头 @param）
    const int64_t ldaNeed = (transA == XF_DENSE_TRANS_N) ? k : m;
    const int64_t ldbNeed = (transB == XF_DENSE_TRANS_N) ? n : k;
    if (m > 0 && n > 0) {
        if (lda < ldaNeed || ldb < ldbNeed || ldc < n) {
            return XF_BAD_PARAM;           // lda / ldb / ldc 不足
        }
    }
    if (m == 0 || n == 0) {
        return XF_OK;                      // C 没有元素可写
    }
    if (k == 0) {
        // 内维为 0 ⇒ C ← beta·C（逐行缩放；行是连续的 ⇒ 复用层内核）
        for (int64_t i = 0; i < m; ++i) {
            const XfStatus st = XfVec_ScalRaw(c + i * ldc, beta, n);
            if (st != XF_OK) {
                return st;
            }
        }
        return XF_OK;
    }
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            XfScalar s = 0.0;
            for (int64_t p = 0; p < k; ++p) {
                // op(A)(i,p) / op(B)(p,j)：存储形状随 trans 变（BLAS 口径）
                const XfScalar av = (transA == XF_DENSE_TRANS_N) ? a[i * lda + p]
                                                                 : a[p * lda + i];
                const XfScalar bv = (transB == XF_DENSE_TRANS_N) ? b[p * ldb + j]
                                                                 : b[j * ldb + p];
                s += av * bv;              // 升序串行折叠（确定性）
            }
            const XfScalar v = alpha * s + beta * c[i * ldc + j];
            if (!IsFinite(v)) {
                return XF_OVERFLOW;
            }
            c[i * ldc + j] = v;
        }
    }
    return XF_OK;
}

/// 对称秩-k 更新：`C ← alpha·op(A)·op(A)ᵀ + beta·C`（C 为 n×n、**写满**）
///
/// @note **C 读全、写满两个三角**（D-10 裁定 58③）：`beta·C0` 读**整个** C0
///       （不是 BLAS `uplo='U'` 的"只读上三角"）⇒ 稠密对称矩阵的「整填」纪律。
/// @note **两个三角逐元素相同**：乘积部分 `op(A)·op(A)ᵀ` 按同一求和序算出的
///       `C(i,j)` 与 `C(j,i)` **逐位相同** ⇒ 当 C0 对称时结果**逐位对称**
///       （DC-24 / DC2-07 / DC2-08 的"两三角逐元素相同"由此成立）。
///       ⚠ C0 非对称时结果随之非对称（与"两三角相同"互斥）⇒ C0 必须对称，
///       这是调用方的责任（稠密对称矩阵的唯一形态是"整填且逐元素对称"）。
/// @note **零维语义**：`k == 0` ⇒ `C ← beta·C`（按 beta 缩放）；`n == 0` ⇒ 无元素。
XfStatus XfDense_Syrk(XfDenseTrans trans, int64_t n, int64_t k, XfScalar alpha,
                      const XfScalar* a, int64_t lda, XfScalar beta, XfScalar* c,
                      int64_t ldc)
{
    if (!IsValidTrans(trans)) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > kDimMax || k < 0 || k > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax || ldc < 0 || ldc > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr || c == nullptr) {
        return XF_BAD_PARAM;
    }
    // leading dimension 下界（逐字取自冻结头 @param）
    const int64_t ldaNeed = (trans == XF_DENSE_TRANS_N) ? n : k;
    if (n > 0) {
        if (lda < ldaNeed || ldc < n) {
            return XF_BAD_PARAM;           // lda / ldc 不足
        }
    }
    if (n == 0) {
        return XF_OK;                      // C 没有元素可写
    }
    if (k == 0) {
        // 内维为 0 ⇒ C ← beta·C（逐行缩放；行是连续的 ⇒ 复用层内核）
        for (int64_t i = 0; i < n; ++i) {
            const XfStatus st = XfVec_ScalRaw(c + i * ldc, beta, n);
            if (st != XF_OK) {
                return st;
            }
        }
        return XF_OK;
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            XfScalar s = 0.0;
            for (int64_t p = 0; p < k; ++p) {
                // op(A)(i,p)：`N` ⇒ A 是 n×k（行连续）；`T` ⇒ A 是 k×n（列跨步）
                const XfScalar aiv = (trans == XF_DENSE_TRANS_N) ? a[i * lda + p]
                                                                 : a[p * lda + i];
                const XfScalar ajv = (trans == XF_DENSE_TRANS_N) ? a[j * lda + p]
                                                                 : a[p * lda + j];
                s += aiv * ajv;             // 升序串行折叠（确定性）
            }
            const XfScalar v = alpha * s + beta * c[i * ldc + j];
            if (!IsFinite(v)) {
                return XF_OVERFLOW;
            }
            c[i * ldc + j] = v;
        }
    }
    return XF_OK;
}

/// 三角求解：解 `op(A)·x = b`（A 为 n×n 行主序、**只读 uplo 指定的那一半**）
///
/// @note **`trans == T` 解的是"被存三角阵的转置"**：`op(A)(i,j) = A(j,i)` ⇒
///       元素取 `a[j*lda + i]`（`j` 跨步）⇒ 跨步路径用**显式升序折叠**
///       （层内核 `DotRaw` 要求两操作数都连续，只适用 `trans == N`）。
/// @note **奇异预检**：对角元为 0 ⇒ `XF_LINALG_SINGULAR`；因"失败不出参"，
///       必须在写 `x` **之前**扫一遍对角元。
/// @note **零维（n == 0）**：返回 `XF_OK`，解向量**逐位不变**。
XfStatus XfDense_Trsv(XfDenseUplo uplo, XfDenseTrans trans, int64_t n,
                      const XfScalar* a, int64_t lda, const XfScalar* b, XfScalar* x)
{
    if (!IsValidUplo(uplo) || !IsValidTrans(trans)) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr || b == nullptr || x == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n > 0 && lda < n) {
        return XF_BAD_PARAM;               // lda 不足
    }
    if (n == 0) {
        return XF_OK;                      // 零维：解向量逐位不变
    }
    // 奇异预检（对角元为 0 ⇒ 失败不出参 ⇒ 必须先于写 x）
    // ⚠ **对角元非有限（NaN/Inf）也在同一遍里拦下**：非有限的对角元会让
    //   `b_i / Inf = 0` 变成**有限但错误**的结果 ⇒ 静默污染下游。冻结头失败
    //   矩阵明写「输入或结果含非有限值返回 XF_OVERFLOW」⇒ 必须拦。
    //   非对角元的非有限值由求解中的 `IsFinite(v)` 兜住（`Inf·0 = NaN`、
    //   `Inf·x = ±Inf` ⇒ 和必非有限）⇒ **对角元是唯一漏口** ⇒ 此处一次拦净。
    for (int64_t i = 0; i < n; ++i) {
        const XfScalar d = a[i * lda + i];
        if (d == 0.0) {
            return XF_LINALG_SINGULAR;
        }
        if (!IsFinite(d)) {
            return XF_OVERFLOW;
        }
    }
    // 结构判定：`op(A)` 是下三角 ⇔ (uplo == LOWER) == (trans == N)
    const bool lower = (uplo == XF_DENSE_UPLO_LOWER) == (trans == XF_DENSE_TRANS_N);
    if (lower) {
        // 前代：x_i = (b_i − Σ_{j<i} op(A)(i,j)·x_j) / op(A)(i,i)
        for (int64_t i = 0; i < n; ++i) {
            XfScalar s = 0.0;
            if (trans == XF_DENSE_TRANS_N) {
                // op(A)(i,j) = a[i*lda + j]（j < i ⇒ 行内连续段）⇒ 层内核
                const XfStatus st = XfVec_DotRaw(a + i * lda, x, i, &s);
                if (st != XF_OK) {
                    return st;
                }
            } else {
                // op(A)(i,j) = a[j*lda + i]（跨步）⇒ 显式升序折叠
                for (int64_t j = 0; j < i; ++j) {
                    s += a[j * lda + i] * x[j];
                }
            }
            const XfScalar v = DivPreferredZero(b[i] - s, a[i * lda + i]);
            if (!IsFinite(v)) {
                return XF_OVERFLOW;
            }
            x[i] = v;
        }
        return XF_OK;
    }
    // 回代：x_i = (b_i − Σ_{j>i} op(A)(i,j)·x_j) / op(A)(i,i)
    for (int64_t i = n - 1; i >= 0; --i) {
        XfScalar s = 0.0;
        if (trans == XF_DENSE_TRANS_N) {
            // op(A)(i,j) = a[i*lda + j]（j > i ⇒ 行内连续段）⇒ 层内核
            const XfStatus st = XfVec_DotRaw(a + i * lda + i + 1, x + i + 1, n - i - 1, &s);
            if (st != XF_OK) {
                return st;
            }
        } else {
            // op(A)(i,j) = a[j*lda + i]（跨步）⇒ 显式升序折叠
            for (int64_t j = i + 1; j < n; ++j) {
                s += a[j * lda + i] * x[j];
            }
        }
        const XfScalar v = DivPreferredZero(b[i] - s, a[i * lda + i]);
        if (!IsFinite(v)) {
            return XF_OVERFLOW;
        }
        x[i] = v;
    }
    return XF_OK;
}

/// 三角矩阵求解组：`X ← alpha·op(A)⁻¹·B`（**左侧求解**；A 为 m×m、B/X 为 m×n）
///
/// @note **只做左侧求解**（D-10 裁定 56）：`op(A)·X = alpha·B`；**不引入 `side`**
///       ⇒ A 是 m×m、B/X 是 m×n。右侧求解由调用方自行转置后逐列用 `Trsv`。
/// @note **求值顺序**：先算 `alpha·B`，再解 `op(A)·X = alpha·B`（BLAS 同款）。
/// @note **零维**：`m == 0` ⇒ 返回 `XF_OK`、X 逐位不变；`n == 0` ⇒ 返回 `XF_OK`、
///       X 与 B **均逐位不变**（D-10 裁定 59 / `Dense.h` rev3 补写）。
/// @note B/X 的**列是跨步的**（行距 `ldb` / `ldx`）⇒ 层内核（要求连续）不适用
///       ⇒ 列内求解用**显式升序折叠**（同一求和序）。
XfStatus XfDense_Trsm(XfDenseUplo uplo, XfDenseTrans trans, int64_t m, int64_t n,
                      XfScalar alpha, const XfScalar* a, int64_t lda, const XfScalar* b,
                      int64_t ldb, XfScalar* x, int64_t ldx)
{
    if (!IsValidUplo(uplo) || !IsValidTrans(trans)) {
        return XF_BAD_PARAM;
    }
    if (m < 0 || m > kDimMax || n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax || ldb < 0 || ldb > kDimMax || ldx < 0 || ldx > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr || b == nullptr || x == nullptr) {
        return XF_BAD_PARAM;
    }
    if (m > 0 && n > 0) {
        // ⚠ **B / X 是 m×n 行主序 ⇒ 行间距下界是「列数 n」，不是行数 m**
        //   （D-10 裁定 35）：元素 (i,j) 在 `b[i*ldb + j]`，i<m、j<n ⇒
        //   `ldb < n` 时第 0 行的第 n−1 列会**落到第 1 行**⇒ 逻辑块与存储块
        //   **跨行重叠** ⇒ 数据被静默覆盖（不是越界，是**静默错误**）。
        //   ⇒ 原冻结头写的 `ldb >= m` **下界过松**（m=2,n=3,ldb=2 合法却重叠）。
        if (lda < m || ldb < n || ldx < n) {
            return XF_BAD_PARAM;           // lda / ldb / ldx 不足
        }
    }
    if (m == 0 || n == 0) {
        return XF_OK;                      // 没有行/列可写 ⇒ X 逐位不变
    }
    // 奇异预检（对角元为 0 ⇒ 失败不出参 ⇒ 必须先于写 X）
    // ⚠ **对角元非有限（NaN/Inf）也在同一遍里拦下**（与 `Trsv` 同款理由）：
    //   非有限对角元会让 `rhs / Inf` 变成**有限但错误**的结果 ⇒ 静默污染。
    //   冻结头失败矩阵：「输入或结果含非有限值返回 XF_OVERFLOW」。
    for (int64_t i = 0; i < m; ++i) {
        const XfScalar d = a[i * lda + i];
        if (d == 0.0) {
            return XF_LINALG_SINGULAR;
        }
        if (!IsFinite(d)) {
            return XF_OVERFLOW;
        }
    }
    // 结构判定：`op(A)` 是下三角 ⇔ (uplo == LOWER) == (trans == N)
    const bool lower = (uplo == XF_DENSE_UPLO_LOWER) == (trans == XF_DENSE_TRANS_N);
    for (int64_t j = 0; j < n; ++j) {
        // 逐列解 `op(A)·x_j = alpha·B(:,j)`（先算 alpha·B，再解）
        if (lower) {
            for (int64_t i = 0; i < m; ++i) {
                XfScalar s = 0.0;
                for (int64_t kk = 0; kk < i; ++kk) {
                    const XfScalar t = (trans == XF_DENSE_TRANS_N) ? a[i * lda + kk]
                                                                   : a[kk * lda + i];
                    s += t * x[kk * ldx + j];
                }
                const XfScalar rhs = alpha * b[i * ldb + j];
                const XfScalar v = DivPreferredZero(rhs - s, a[i * lda + i]);
                if (!IsFinite(v)) {
                    return XF_OVERFLOW;
                }
                x[i * ldx + j] = v;
            }
        } else {
            for (int64_t i = m - 1; i >= 0; --i) {
                XfScalar s = 0.0;
                for (int64_t kk = i + 1; kk < m; ++kk) {
                    const XfScalar t = (trans == XF_DENSE_TRANS_N) ? a[i * lda + kk]
                                                                   : a[kk * lda + i];
                    s += t * x[kk * ldx + j];
                }
                const XfScalar rhs = alpha * b[i * ldb + j];
                const XfScalar v = DivPreferredZero(rhs - s, a[i * lda + i]);
                if (!IsFinite(v)) {
                    return XF_OVERFLOW;
                }
                x[i * ldx + j] = v;
            }
        }
    }
    return XF_OK;
}

}  // extern "C"
