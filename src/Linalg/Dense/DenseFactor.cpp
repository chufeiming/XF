/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   DenseFactor.cpp
 *  模块:   linalg（L2） / dense（稠密线代 · 因子族）
 *  职责:   稠密 LU（部分选主元 Doolittle）与 LDLᵀ（无 pivot）分解及其求解入口，
 *          兼白盒取因子接缝（`XfDense_LuFactors` / `XfDense_LdltFactors`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件承担 `Dense.h` 的四个因子族入口**（LU 分解/求解、LDLᵀ 分解/求解），
 *      外加两条**层内取因子接缝**（白盒判据 DCW-01~DCW-04 的取数通道）。
 *
 *      **LU 口径**：Doolittle + **部分选主元**（每列取绝对值最大元；**并列时取行号
 *      最小** ⇒ 确定性）。稠密侧 `XF_LINALG_SINGULAR` 意味**真奇异**（部分选主元后
 *      仍遇零主元 ⇒ 行列式真为 0）——**不**继承稀疏侧"遇零主元"的宽松含义（码义
 *      分叉已在 `Dense.h` 头注登记）。
 *
 *      **LDLᵀ 口径**：**无 pivot**、**只读下三角（含对角）**、**上三角不读** ⇒ 喂
 *      非对称矩阵时结果由下三角决定；**不做对称性自动检查**（对称性由
 *      `XfDense_CheckSymmetry` 显式承担）。非正定（主元 <= 0）⇒ `SINGULAR`。
 *      ⇒ 上三角既不参与分解、也不参与有限性检查（"不读"是契约，不是实现细节）。
 *
 *      **不就地分解**：两个分解入口都**先拷进 Arena 再分解** ⇒ 调用方的输入缓冲
 *      **逐位不变**（失败时同样不变，DC-33/DC-43）。因子住在调用方给的 Arena 里
 *      ⇒ **本族无 Destroy 入口**（随 Arena 整体释放）。
 *
 *      **失败纪律**：除 `XF_OVERFLOW` 外**一切失败不写出参**——分解入口不产生因子
 *      句柄，求解入口的**解向量保持调用方原值**（"求解失败绝不清零解向量"）。
 *      求解的中间量走**因子自带的暂存向量**（住在同一 Arena）⇒ 求解过程**不写
 *      调用方的 x**，只在全部数值有限时一次性写出。
 *
 *      **确定性**：无 RNG、无哈希序遍历、无并行归约；选主元并列取行号最小 ⇒ 同一
 *      输入两次调用**逐位相同**（DC-38）。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/dense、core/mem、core/diag、linalg/internal（层内接缝声明）
 *  导出:   XfDense_LuFactor、XfDense_LuSolve、XfDense_LdltFactor、
 *          XfDense_LdltSolve、XfDense_LuFactors、XfDense_LdltFactors
 *  不变量: 失败时除 XF_OVERFLOW 外不出参；因子类入口的输入缓冲逐位不变；
 *          求解类入口的解向量保持调用方原值
 *  线程:   入口不持有跨调用状态（可并发调用；同一 Arena 不可并发）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-FACTOR：LU + LDLᵀ 真实现 + 取因子接缝）
 *============================================================================*/
#include "XF/Linalg/Dense.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Mem.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
#include "LinalgInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

/// LU 因子本体（**不透明**：公共面只见 `XfDenseLu*` 句柄；布局私有）
struct XfDenseLu {
    int64_t   n;        ///< 阶数
    int32_t*  piv;      ///< 置换：`piv[i]` = 置换后第 i 行对应的**原行号**
    XfScalar* factors;  ///< n×n 行主序合并阵（下严格三角 = L，上三角含对角 = U）
    XfScalar* work;     ///< 求解暂存（长度 n；**不改变因子的数值内容**）
};

/// LDLᵀ 因子本体（**不透明**：公共面只见 `XfDenseLdlt*` 句柄；布局私有）
struct XfDenseLdlt {
    int64_t   n;        ///< 阶数
    XfScalar* factors;  ///< n×n 行主序合并阵（下三角 = L，对角 = D，严格上三角 = 0）
    XfScalar* work;     ///< 求解暂存（长度 n；**不改变因子的数值内容**）
};

namespace {

/// 维数上界（裁定 54：置换数组用 `int32_t` ⇒ 维数不得超 `INT32_MAX`）
constexpr int64_t kMaxOrder = 2147483647LL;

/// 向量元素个数（`n == 0` 时给 1 个占位 ⇒ 接缝指针恒非 NULL）
inline size_t VecCount(int64_t n)
{
    return (n > 0) ? static_cast<size_t>(n) : 1u;
}

/// 矩阵元素个数（n×n；零阶给 1 个占位）
inline size_t MatCount(int64_t n)
{
    return (n > 0) ? static_cast<size_t>(n) * static_cast<size_t>(n) : 1u;
}

/// 部分选主元 Doolittle（**就地**分解 `w`；n×n 行主序）
///
/// @param[in,out] w   矩阵副本（出参：下严格三角 = L，上三角含对角 = U）
/// @param[in,out] piv 置换数组（入参须已填原行号；出参：置换后的行号表）
/// @param[in]     n   阶数
/// @return XF_OK；**真奇异**（选主元后仍遇零主元）返回 `XF_LINALG_SINGULAR`
///
/// @note **并列取行号最小**：比较用严格大于 ⇒ 首个（行号最小）并列者胜出 ⇒ 同一
///       输入两次分解**逐位相同**（DC-38）。
XfStatus LuFactorize(XfScalar* w, int32_t* piv, int64_t n)
{
    for (int64_t k = 0; k < n; ++k) {
        int64_t p = k;
        XfScalar best = std::fabs(w[k * n + k]);
        for (int64_t i = k + 1; i < n; ++i) {
            const XfScalar v = std::fabs(w[i * n + k]);
            if (v > best) {
                best = v;
                p = i;
            }
        }
        if (!(best > 0.0)) {
            return XF_LINALG_SINGULAR;   // 真奇异：行列式真为 0
        }
        if (p != k) {
            for (int64_t j = 0; j < n; ++j) {
                std::swap(w[k * n + j], w[p * n + j]);
            }
            std::swap(piv[k], piv[p]);
        }
        const XfScalar pivot = w[k * n + k];
        for (int64_t i = k + 1; i < n; ++i) {
            const XfScalar f = w[i * n + k] / pivot;
            w[i * n + k] = f;                       // L 的第 i 列第 k 行
            for (int64_t j = k + 1; j < n; ++j) {
                w[i * n + j] -= f * w[k * n + j];
            }
        }
    }
    return XF_OK;
}

/// LDLᵀ 分解（**无 pivot**；**右看外积**形式；就地分解 `w`；n×n 行主序）
///
/// @param[in,out] w 入参：A 的**下三角**（含对角，严格上三角取 0）；
///                     出参：下三角 = L（对角隐含为 1）、对角 = D
/// @param[in]     n 阶数
/// @return XF_OK；**非正定**（主元 <= 0）返回 `XF_LINALG_SINGULAR`；
///         主元非有限返回 `XF_OVERFLOW`
///
/// @note **右看外积**：`A(i,k) ← A(i,k) − L(i,j)·L(k,j)·d_j` 逐列更新尾块 ⇒ 不必
///       另存 A 的副本（分解就地完成，输入缓冲早已拷入 Arena）。
XfStatus LdltFactorize(XfScalar* w, int64_t n)
{
    for (int64_t j = 0; j < n; ++j) {
        const XfScalar d = w[j * n + j];
        if (!std::isfinite(d)) {
            return XF_OVERFLOW;
        }
        if (!(d > 0.0)) {
            return XF_LINALG_SINGULAR;   // 非正定
        }
        for (int64_t i = j + 1; i < n; ++i) {
            w[i * n + j] /= d;                     // L 的第 j 列（对角隐含为 1）
        }
        for (int64_t k = j + 1; k < n; ++k) {
            const XfScalar lk = w[k * n + j];
            for (int64_t i = k; i < n; ++i) {
                w[i * n + k] -= w[i * n + j] * lk * d;
            }
        }
    }
    return XF_OK;
}

}  // namespace

extern "C" {

/**
 * @brief 稠密 LU 分解（**部分选主元 Doolittle**；因子不透明）。[STABLE]
 * @param[in]  arena 工作缓冲作用域（**不可为 NULL**；因子住在 arena 里；配额不足
 *                    返回 XF_OOM）。
 * @param[in]  n     矩阵阶数（>= 0；不得超过 `INT32_MAX`）。
 * @param[in]  a     矩阵元素（行主序；n×n；lda >= n；**只读**）。
 * @param[in]  lda   行间距（元素数；>= n）。
 * @param[out] out   因子句柄（**不透明**；成功时非 NULL）。
 * @return XF_OK；参数非法（NULL / 负维数 / 维数越界 / lda 不足）返回 XF_BAD_PARAM；
 *         矩阵**真奇异**返回 `XF_LINALG_SINGULAR`；Arena 配额不足返回 XF_OOM；
 *         输入含非有限值（或分解结果非有限）返回 XF_OVERFLOW。
 * @note **输入缓冲 `a` 逐位不变**：本入口**不就地分解**（因子是 arena 里的副本）。
 * @note **零维（n == 0）**：返回 XF_OK，因子句柄表示**空因子**（阶数 0）。
 * @note **确定性**：选主元并列取**行号最小** ⇒ 同一输入两次分解**逐位相同**。
 * @see XfDense_LuSolve()
 */
XfStatus XfDense_LuFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda,
                          XfDenseLu** out)
{
    if (arena == nullptr || a == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > kMaxOrder) {
        return XF_BAD_PARAM;
    }
    if (lda < n) {
        return XF_BAD_PARAM;
    }
    // 因子住在调用方的 Arena 里（本族无 Destroy 入口 ⇒ 随 Arena 整体释放）
    void* rawFac = nullptr;
    void* rawPiv = nullptr;
    void* rawWork = nullptr;
    XF_PROPAGATE(XfArena_Calloc(arena, MatCount(n) * sizeof(XfScalar), &rawFac));
    XF_PROPAGATE(XfArena_Calloc(arena, VecCount(n) * sizeof(int32_t), &rawPiv));
    XF_PROPAGATE(XfArena_Calloc(arena, VecCount(n) * sizeof(XfScalar), &rawWork));
    XfScalar* fac = static_cast<XfScalar*>(rawFac);
    int32_t* piv = static_cast<int32_t*>(rawPiv);
    XfScalar* work = static_cast<XfScalar*>(rawWork);
    // 拷贝（不就地分解 ⇒ 调用方的输入缓冲逐位不变）
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const XfScalar v = a[i * lda + j];
            if (!std::isfinite(v)) {
                return XF_OVERFLOW;
            }
            fac[i * n + j] = v;
        }
        piv[i] = static_cast<int32_t>(i);
    }
    XF_PROPAGATE(LuFactorize(fac, piv, n));
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (!std::isfinite(fac[i * n + j])) {
                return XF_OVERFLOW;
            }
        }
    }
    // 因子本体最后落地（此前任何失败 ⇒ 调用方拿不到任何句柄）
    void* rawHandle = nullptr;
    XF_PROPAGATE(XfArena_Calloc(arena, sizeof(XfDenseLu), &rawHandle));
    XfDenseLu* f = static_cast<XfDenseLu*>(rawHandle);
    f->n = n;
    f->piv = piv;
    f->factors = fac;
    f->work = work;
    *out = f;
    return XF_OK;
}

/**
 * @brief 用 LU 因子求解：解 A x = b。[STABLE]
 * @param[in]  lu  LU 因子句柄（**只读**；由 `XfDense_LuFactor` 产出）。
 * @param[in]  n   阶数（须与因子阶数一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  b   右端向量（长度须 >= n；**只读**）。
 * @param[out] x   解向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / 维数越界）返回 XF_BAD_PARAM；`n` 与因子
 *         阶数不符返回 `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **失败时 `x` 保持调用方原值**（不清零）——求解全程在因子自带的暂存向量里
 *       进行，只在结果全部有限时一次性写出。
 * @see XfDense_LuFactor()
 */
XfStatus XfDense_LuSolve(const XfDenseLu* lu, int64_t n, const XfScalar* b, XfScalar* x)
{
    if (lu == nullptr || b == nullptr || x == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > kMaxOrder) {
        return XF_BAD_PARAM;
    }
    if (n != lu->n) {
        return XF_LINALG_SHAPE;
    }
    if (n == 0) {
        return XF_OK;   // 零阶系统无解也无约束 ⇒ 解向量逐位不变
    }
    const XfScalar* fac = lu->factors;
    const int32_t* piv = lu->piv;
    XfScalar* work = lu->work;
    for (int64_t i = 0; i < n; ++i) {
        if (!std::isfinite(b[i])) {
            return XF_OVERFLOW;
        }
        work[i] = b[piv[i]];                        // 前置换：P·b
    }
    for (int64_t i = 0; i < n; ++i) {               // 前代：L·y = P·b（L 对角为 1）
        XfScalar s = work[i];
        for (int64_t k = 0; k < i; ++k) {
            s -= fac[i * n + k] * work[k];
        }
        work[i] = s;
    }
    for (int64_t i = n - 1; i >= 0; --i) {          // 回代：U·x = y（work[i] 覆写为 x[i]）
        XfScalar s = work[i];
        for (int64_t j = i + 1; j < n; ++j) {
            s -= fac[i * n + j] * work[j];
        }
        work[i] = s / fac[i * n + i];
    }
    for (int64_t i = 0; i < n; ++i) {
        if (!std::isfinite(work[i])) {
            return XF_OVERFLOW;
        }
    }
    for (int64_t i = 0; i < n; ++i) {               // 成功 ⇒ 一次性写出
        x[i] = work[i];
    }
    return XF_OK;
}

/**
 * @brief 稠密 LDLᵀ 分解（**无 pivot**；因子不透明；**只读下三角**）。[STABLE]
 * @param[in]  arena 工作缓冲作用域（**不可为 NULL**；配额不足返回 XF_OOM）。
 * @param[in]  n     矩阵阶数（>= 0；不得超过 `INT32_MAX`）。
 * @param[in]  a     矩阵元素（行主序；n×n；lda >= n；**只读下三角**（含对角），
 *                    **上三角不读**）。
 * @param[in]  lda   行间距（元素数；>= n）。
 * @param[out] out   因子句柄（**不透明**；成功时非 NULL）。
 * @return XF_OK；参数非法（NULL / 负维数 / 维数越界 / lda 不足）返回 XF_BAD_PARAM；
 *         矩阵**非正定**（某个主元 <= 0）返回 `XF_LINALG_SINGULAR`；Arena 配额不足
 *         返回 XF_OOM；输入含非有限值（或分解结果非有限）返回 XF_OVERFLOW。
 * @note **只读下三角**：喂非对称矩阵时结果由下三角决定；**不做对称性自动检查**
 *       （对称性由 `XfDense_CheckSymmetry` 显式承担）。
 * @note **输入缓冲 `a` 逐位不变**（失败时同样不变）。
 * @note **零维（n == 0）**：返回 XF_OK，因子句柄表示空因子。
 * @see XfDense_LdltSolve()
 */
XfStatus XfDense_LdltFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda,
                            XfDenseLdlt** out)
{
    if (arena == nullptr || a == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > kMaxOrder) {
        return XF_BAD_PARAM;
    }
    if (lda < n) {
        return XF_BAD_PARAM;
    }
    void* rawFac = nullptr;
    void* rawWork = nullptr;
    XF_PROPAGATE(XfArena_Calloc(arena, MatCount(n) * sizeof(XfScalar), &rawFac));
    XF_PROPAGATE(XfArena_Calloc(arena, VecCount(n) * sizeof(XfScalar), &rawWork));
    XfScalar* fac = static_cast<XfScalar*>(rawFac);
    XfScalar* work = static_cast<XfScalar*>(rawWork);
    // 拷贝（不就地分解 ⇒ 调用方的输入缓冲逐位不变；**只取下三角** ⇒ 上三角不读）
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            const XfScalar v = a[i * lda + j];
            if (!std::isfinite(v)) {
                return XF_OVERFLOW;
            }
            fac[i * n + j] = v;
        }
        for (int64_t j = i + 1; j < n; ++j) {
            fac[i * n + j] = 0.0;                   // 严格上三角显式清零（确定性）
        }
    }
    XF_PROPAGATE(LdltFactorize(fac, n));
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (!std::isfinite(fac[i * n + j])) {
                return XF_OVERFLOW;
            }
        }
    }
    void* rawHandle = nullptr;
    XF_PROPAGATE(XfArena_Calloc(arena, sizeof(XfDenseLdlt), &rawHandle));
    XfDenseLdlt* f = static_cast<XfDenseLdlt*>(rawHandle);
    f->n = n;
    f->factors = fac;
    f->work = work;
    *out = f;
    return XF_OK;
}

/**
 * @brief 用 LDLᵀ 因子求解：解 A x = b。[STABLE]
 * @param[in]  ldlt LDLᵀ 因子句柄（**只读**）。
 * @param[in]  n    阶数（须与因子阶数一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  b    右端向量（长度须 >= n；**只读**）。
 * @param[out] x    解向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / 维数越界）返回 XF_BAD_PARAM；`n` 与因子
 *         阶数不符返回 `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **失败时 `x` 保持调用方原值**（不清零）。
 * @see XfDense_LdltFactor()
 */
XfStatus XfDense_LdltSolve(const XfDenseLdlt* ldlt, int64_t n, const XfScalar* b,
                           XfScalar* x)
{
    if (ldlt == nullptr || b == nullptr || x == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > kMaxOrder) {
        return XF_BAD_PARAM;
    }
    if (n != ldlt->n) {
        return XF_LINALG_SHAPE;
    }
    if (n == 0) {
        return XF_OK;
    }
    const XfScalar* fac = ldlt->factors;
    XfScalar* work = ldlt->work;
    for (int64_t i = 0; i < n; ++i) {
        if (!std::isfinite(b[i])) {
            return XF_OVERFLOW;
        }
    }
    for (int64_t i = 0; i < n; ++i) {               // 前代：L·z = b（L 对角为 1）
        XfScalar s = b[i];
        for (int64_t k = 0; k < i; ++k) {
            s -= fac[i * n + k] * work[k];
        }
        work[i] = s;
    }
    for (int64_t i = 0; i < n; ++i) {               // 对角缩放：w = D⁻¹·z
        work[i] /= fac[i * n + i];
    }
    for (int64_t i = n - 1; i >= 0; --i) {          // 回代：Lᵀ·x = w
        XfScalar s = work[i];
        for (int64_t j = i + 1; j < n; ++j) {
            s -= fac[j * n + i] * work[j];
        }
        work[i] = s;
    }
    for (int64_t i = 0; i < n; ++i) {
        if (!std::isfinite(work[i])) {
            return XF_OVERFLOW;
        }
    }
    for (int64_t i = 0; i < n; ++i) {               // 成功 ⇒ 一次性写出
        x[i] = work[i];
    }
    return XF_OK;
}

/**
 * @brief 白盒接缝：取 LU 因子的置换与合并阵（**层内私有**；不进公共面）。
 * @param[in]  lu      LU 因子句柄（由 `XfDense_LuFactor` 产出）。
 * @param[out] n       因子阶数（可空）。
 * @param[out] piv     置换数组（`piv[i]` = 置换后第 i 行对应的**原行号**；可空）。
 * @param[out] factors n×n 行主序合并阵（**下严格三角 = L 的列**（对角隐含为 1）、
 *                      **上三角（含对角）= U**；可空）。
 * @return XF_OK；句柄非法返回 XF_BAD_PARAM。
 * @note **布局约定（契约的一部分）**：`A[piv[i]][j] = (L·U)[i][j]`。
 * @see XfDense_LdltFactors()
 */
XfStatus XfDense_LuFactors(const void* lu, int64_t* n, const int32_t** piv,
                            const XfScalar** factors)
{
    if (lu == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfDenseLu* f = static_cast<const XfDenseLu*>(lu);
    if (n != nullptr) {
        *n = f->n;
    }
    if (piv != nullptr) {
        *piv = f->piv;
    }
    if (factors != nullptr) {
        *factors = f->factors;
    }
    return XF_OK;
}

/**
 * @brief 白盒接缝：取 LDLᵀ 因子的合并阵（**层内私有**；不进公共面）。
 * @param[in]  ldlt    LDLᵀ 因子句柄（由 `XfDense_LdltFactor` 产出）。
 * @param[out] n       因子阶数（可空）。
 * @param[out] factors n×n 行主序合并阵（**下三角 = L**（对角隐含为 1）、
 *                      **对角 = D**、严格上三角 = 0；可空）。
 * @return XF_OK；句柄非法返回 XF_BAD_PARAM。
 * @note **布局约定（契约的一部分）**：`A = L·D·Lᵀ`。
 * @see XfDense_LuFactors()
 */
XfStatus XfDense_LdltFactors(const void* ldlt, int64_t* n, const XfScalar** factors)
{
    if (ldlt == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfDenseLdlt* f = static_cast<const XfDenseLdlt*>(ldlt);
    if (n != nullptr) {
        *n = f->n;
    }
    if (factors != nullptr) {
        *factors = f->factors;
    }
    return XF_OK;
}

}  // extern "C"
