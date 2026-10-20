/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestDenseWhitebox.cpp
 *  模块:   tests / unit / linalg（L2 稠密族 · 白盒判据）
 *  职责:   把 DCW-01~DCW-08 八条**白盒**判据落成可执行断言：经层内接缝
 *          直取 LU / LDLᵀ / QR 的因子内部布局，独立复核残差、行列式、
 *          R 的三角性与对角符号
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/dense、xf/core/mem、tests/framework（Assert）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *  说明:
 *      **为什么必须有本文件**：判据的 DCW-01~08 钉的是**因子布局**
 *      （合并阵哪块是 L、哪块是 U、置换数组怎么定义），而公共面只给
 *      不透明句柄 ⇒ 只能经层内接缝取数。层内接缝声明在
 *      `src/Linalg/LinalgInternal.h`（私有头，不进公共面）⇒ 测试**不**
 *      引用它，而**自备 C 链接形式的外部声明**（与 `TestSolve.cpp` /
 *      `TestDenseFactor.cpp` 同款）：签名漂移在链接期即暴露。
 *
 *      **布局口径（D-10 裁定 44 / 63）**：① LU：`factors` = n×n 行主序
 *      合并阵 ⇒ 严格下三角 = L（单位对角**隐含**为 1）、上三角（含对角）
 *      = U；`piv[i]` = 置换后第 i 行对应的**原行号** ⇒
 *      `A[piv[i]][j] == (L·U)[i][j]`。② LDLᵀ：合并阵 ⇒ 严格下三角 = L、
 *      对角 = D ⇒ `A == L·D·Lᵀ`。③ QR：`q` = m×n **瘦形** Q；`r` = n×n
 *      上三角 R，**对角非负**、**严格下三角显式为 +0.0**。
 *
 *      **只钉判定与量级，不钉实现相关中间量**（裁定 61 / 64）：秩判据的
 *      中间量 `R_ii` 逐位值随清零/翻符号次序与 Householder 写法变化 ⇒
 *      本文件只断言**判定**（秩亏 ⇒ SINGULAR）与**量级**（残差、正交性、
 *      行列式相对误差），不写死任何逐位基线。DCW-07 / DCW-08 的"逐位"是
 *      **契约本身**（结构零与符号规范化），不是实现相关量。
 *
 *      **独立 oracle**（不是"跑两遍比一致"）：矩阵乘法 = 朴素三重循环；
 *      行列式 = **Leibniz 精确整数展开**（与任何消元都不同路径，并与
 *      三对角递推互相对拍）；置换奇偶 = **循环分解**（与实现的交换计数
 *      不同路径）；QR 另用 **Modified Gram–Schmidt**（正交化路径而非
 *      反射子）对拍 Q / R 本身。
 *
 *      **数据集必含非方阵**（裁定 64 ⑤ 的方法论）：方阵是 QR 缺陷的天然
 *      盲区（反射子缓冲的行步距错误只在 m > n 时暴露）⇒ QR 取 7×4 / 9×2 /
 *      4×3 / 6×6 / 5×5 / 1×1。
 *
 *      **容差必带来源**：残差 = Wilkinson 严格式 `γ_n·growth` 与实用式
 *      `16·n·u` 的**较大者**（两者皆出自判据文档 §5 的 DCW-01/03/05 行）；
 *      正交性 = 严格式 `2c·m·u + (c·m·u)²` 与实用式 `16·n·u` 的较大者
 *      （高矩阵时严格式主导；只取实用式会**比理论界更严** ⇒ 假红）。
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-CASES-WB：DCW-01~DCW-08 的可执行化）
 *============================================================================*/
#include "XF/Linalg/Dense.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── L2 层内接缝（白盒取因子通道）────────────────────────────────────────────
// ⚠ 私有头 `src/Linalg/LinalgInternal.h` **不进公共面**；lint L001 的
//   「层内私有头」分支只放行 `src/` 下的引用者 ⇒ 测试层**不得**引用它
//   ⇒ 本文件**自备 extern "C" 声明**（与 `TestSolve.cpp` /
//   `TestDenseFactor.cpp` 同款做法）。**签名须与 `LinalgInternal.h`
//   逐字一致**：参数类型参与 C++ 名字修饰 ⇒ 漂移在链接期即暴露。
extern "C" {
XfStatus XfDense_LuFactors (const void* lu,   int64_t* n,
                            const int32_t** piv, const XfScalar** factors);
XfStatus XfDense_LdltFactors(const void* ldlt, int64_t* n,
                            const XfScalar** factors);
XfStatus XfDense_QrFactors (const void* qr,   int64_t* m, int64_t* n,
                            const XfScalar** q, const XfScalar** r);
}

namespace {

// ══ 常量与工具 ═══════════════════════════════════════════════════════════════

/// 单位舍入 u = 2⁻⁵³（机器精度 ε = 2⁻⁵² 的一半；判据容差一律用 u）
constexpr double kUnitRound = 1.1102230246251565e-16;

/// 判据文档 §5 的实用放大系数 c₁₆
constexpr double kC16 = 16.0;

/// 病态防线的阈值（判据 G-1：cond∞ 上界须 < 1e3 才允许断言精度）
constexpr double kCondGuard = 1.0e3;

/// 累加误差函数 `γ_k = k·u / (1 − k·u)`（判据文档 §5 的记号）
double Gamma(size_t k)
{
    const double ku = static_cast<double>(k) * kUnitRound;
    return ku / (1.0 - ku);
}

/// 前置条件检查（建 Arena / 建因子失败 ⇒ **立即中止本用例**：带着空句柄
/// 继续跑，真因会被后续的 SHAPE 盖住）
bool RequireOk(const char* what, XfStatus st)
{
    XfTest::Count() += 1;
    if (st == XF_OK) {
        return true;
    }
    XfTest::Fail(__FILE__, __LINE__, what);
    std::printf("       got=%d (%s) -- 前置条件不成立, 中止本用例\n",
                static_cast<int>(st), XfStatus_Text(st));
    return false;
}

/// 造一个测试用 Arena（hintBytes 须 > 0；见 `Mem.h`）
XfArena* MakeArena()
{
    XfArena* a = nullptr;
    if (XfArena_Create(static_cast<size_t>(1) << 20, &a) != XF_OK) {
        return nullptr;
    }
    return a;
}

/// ‖·‖max（元素绝对值的最大值）
double MaxAbs(const std::vector<double>& v)
{
    double m = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        const double t = std::fabs(v[i]);
        if (t > m) {
            m = t;
        }
    }
    return m;
}

/// ‖·‖∞（最大行和）
double MaxRowSum(const std::vector<double>& a, int64_t m, int64_t n)
{
    double worst = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += std::fabs(a[static_cast<size_t>(i * n + j)]);
        }
        if (s > worst) {
            worst = s;
        }
    }
    return worst;
}

/// 逐位判等（**含符号位**）：`a` 与 `b` 的位模式完全相同 ⇒ `−0.0 ≠ +0.0`
bool BitEq(double a, double b)
{
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

/// **朴素三重循环**的矩阵乘：C = A·B（A 为 m×k、B 为 k×n；行主序）
void NaiveMatMul(const std::vector<double>& a, int64_t m, int64_t k,
                 const std::vector<double>& b, int64_t n, std::vector<double>* c)
{
    c->assign(static_cast<size_t>(m * n), 0.0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t p = 0; p < k; ++p) {
                s += a[static_cast<size_t>(i * k + p)] * b[static_cast<size_t>(p * n + j)];
            }
            (*c)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// **朴素三重循环**的矩阵转置乘：C = Aᵀ·B（A 为 m×k、B 为 m×n ⇒ C 为 k×n）
void NaiveMatMulTransposed(const std::vector<double>& a, int64_t m, int64_t k,
                           const std::vector<double>& b, int64_t n, std::vector<double>* c)
{
    c->assign(static_cast<size_t>(k * n), 0.0);
    for (int64_t i = 0; i < k; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t p = 0; p < m; ++p) {
                s += a[static_cast<size_t>(p * k + i)] * b[static_cast<size_t>(p * n + j)];
            }
            (*c)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

// ══ 独立 oracle：精确行列式与置换奇偶 ═════════════════════════════════════

/// **Leibniz 精确整数展开**的行列式（n! 项；与任何消元都不同路径）。
/// ⚠ 适用前提：矩阵元素是**整数**（调用方把 A 放大为 B/2^k ⇒ det(A) =
///   det(B)/2^(k·n)）⇒ 结果**零舍入**。
int64_t ExactDetLeibniz(const std::vector<int64_t>& b, int64_t n)
{
    std::vector<int32_t> perm(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        perm[static_cast<size_t>(i)] = static_cast<int32_t>(i);
    }
    int64_t det = 0;
    do {
        int64_t inv = 0;                      // 逆序数（奇偶 = 置换符号）
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = i + 1; j < n; ++j) {
                if (perm[static_cast<size_t>(i)] > perm[static_cast<size_t>(j)]) {
                    ++inv;
                }
            }
        }
        int64_t prod = 1;
        for (int64_t i = 0; i < n; ++i) {
            prod *= b[static_cast<size_t>(i * n + perm[static_cast<size_t>(i)])];
        }
        det += ((inv % 2 == 0) ? prod : -prod);
    } while (std::next_permutation(perm.begin(), perm.end()));
    return det;
}

/// 三对角矩阵的**精确**行列式（递推 `D_k = a_k·D_{k−1} − b_{k−1}²·D_{k−2}`；
/// 与 Leibniz 展开**不同路径** ⇒ 互为对拍）
int64_t ExactDetTridiag(const std::vector<int64_t>& b, int64_t n)
{
    int64_t dPrev = 1;                       // D_0
    int64_t dCur = b[0];                     // D_1（第 0 个对角元）
    for (int64_t k = 2; k <= n; ++k) {
        // ⚠ D_k = 前 k×k 块 ⇒ 第 k 个对角元是 **b[(k−1)·n + (k−1)]**（不是 b[k·n+k]，
        //   那会越界 ⇒ 读到的���垃圾值）
        const int64_t diag = b[static_cast<size_t>((k - 1) * n + (k - 1))];
        const int64_t off = b[static_cast<size_t>((k - 1) * n + (k - 2))];
        const int64_t dk = diag * dCur - off * off * dPrev;
        dPrev = dCur;
        dCur = dk;
    }
    return dCur;
}

/// 置换的符号（**循环分解**：sign = (−1)^(n − 循环数)；与实现的"交换
/// 计数"是不同路径 ⇒ 能抓"置换奇偶用错"）
int PermSign(const int32_t* piv, int64_t n)
{
    std::vector<char> seen(static_cast<size_t>(n), 0);
    int64_t cycles = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (seen[static_cast<size_t>(i)] != 0) {
            continue;
        }
        ++cycles;
        int64_t j = i;
        while (seen[static_cast<size_t>(j)] == 0) {
            seen[static_cast<size_t>(j)] = 1;
            j = piv[static_cast<size_t>(j)];
        }
    }
    return (((n - cycles) % 2 == 0) ? 1 : -1);
}

/// `piv` 是否是 0..n−1 的一个**双射**（DCW-01 / DCW-02 的前提）
bool IsPermutation(const int32_t* piv, int64_t n)
{
    std::vector<char> seen(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        const int64_t v = piv[static_cast<size_t>(i)];
        if (v < 0 || v >= n || seen[static_cast<size_t>(v)] != 0) {
            return false;
        }
        seen[static_cast<size_t>(v)] = 1;
    }
    return true;
}

/// 契约冻结的选主元规则（`Dense.h`：「最大绝对值优先，并列取**行号最小**」）
/// 下的参考置换序列与**主元裕度** —— **只用于判定数据集属性**（置换是奇是偶、
/// 主元有无并列），**不作为判据的期望值**（判据的期望值一律来自独立 oracle）。
/// @param[out] piv       参考置换（空向量 = 奇异，本 oracle 不适用）
/// @param[out] minMargin 主元裕度的最小值（最优 |值| / 次优 |值|；= 1 ⇒ 有并列）
void GeppReferencePiv(const std::vector<double>& a, int64_t n, std::vector<int32_t>* piv,
                      double* minMargin)
{
    std::vector<double> w = a;
    piv->assign(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        (*piv)[static_cast<size_t>(i)] = static_cast<int32_t>(i);
    }
    double margin = 0.0;
    bool first = true;
    for (int64_t k = 0; k < n; ++k) {
        int64_t p = k;
        double best = std::fabs(w[static_cast<size_t>(k * n + k)]);
        double second = 0.0;
        for (int64_t i = k + 1; i < n; ++i) {
            const double v = std::fabs(w[static_cast<size_t>(i * n + k)]);
            if (v > best) {
                second = best;
                best = v;
                p = i;
            } else if (v > second) {
                second = v;
            }
        }
        if (second > 0.0) {
            const double mg = best / second;
            if (first || mg < margin) {
                margin = mg;
                first = false;
            }
        }
        if (!(best > 0.0)) {
            piv->clear();
            if (minMargin != nullptr) {
                *minMargin = margin;
            }
            return;
        }
        if (p != k) {
            for (int64_t j = 0; j < n; ++j) {
                std::swap(w[static_cast<size_t>(k * n + j)], w[static_cast<size_t>(p * n + j)]);
            }
            std::swap((*piv)[static_cast<size_t>(k)], (*piv)[static_cast<size_t>(p)]);
        }
        const double pivot = w[static_cast<size_t>(k * n + k)];
        for (int64_t i = k + 1; i < n; ++i) {
            const double f = w[static_cast<size_t>(i * n + k)] / pivot;
            w[static_cast<size_t>(i * n + k)] = f;
            for (int64_t j = k + 1; j < n; ++j) {
                w[static_cast<size_t>(i * n + j)] -= f * w[static_cast<size_t>(k * n + j)];
            }
        }
    }
    if (minMargin != nullptr) {
        *minMargin = margin;
    }
}

/// `cond∞` 上界（**方形**矩阵）：`‖A‖∞·‖A⁻¹‖∞`（朴素 Gauss-Jordan 部分选主元求逆）
double CondInfSquare(const std::vector<double>& a, int64_t n)
{
    // 增广 [A | I]（n×2n）
    const int64_t w = 2 * n;
    std::vector<double> aug(static_cast<size_t>(n * w), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            aug[static_cast<size_t>(i * w + j)] = a[static_cast<size_t>(i * n + j)];
        }
        aug[static_cast<size_t>(i * w + n + i)] = 1.0;
    }
    for (int64_t col = 0; col < n; ++col) {
        int64_t p = col;
        double best = std::fabs(aug[static_cast<size_t>(col * w + col)]);
        for (int64_t r = col + 1; r < n; ++r) {
            const double v = std::fabs(aug[static_cast<size_t>(r * w + col)]);
            if (v > best) {
                best = v;
                p = r;
            }
        }
        if (!(best > 0.0)) {
            return 1.0e300;                  // 奇异：视作无穷大条件数
        }
        if (p != col) {
            for (int64_t j = 0; j < w; ++j) {
                std::swap(aug[static_cast<size_t>(col * w + j)],
                          aug[static_cast<size_t>(p * w + j)]);
            }
        }
        const double d = aug[static_cast<size_t>(col * w + col)];
        for (int64_t j = 0; j < w; ++j) {
            aug[static_cast<size_t>(col * w + j)] /= d;
        }
        for (int64_t r = 0; r < n; ++r) {
            if (r == col) {
                continue;
            }
            const double f = aug[static_cast<size_t>(r * w + col)];
            if (f == 0.0) {
                continue;
            }
            for (int64_t j = 0; j < w; ++j) {
                aug[static_cast<size_t>(r * w + j)] -= f * aug[static_cast<size_t>(col * w + j)];
            }
        }
    }
    // A⁻¹ = aug 的右半块（n×n）
    std::vector<double> inv(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            inv[static_cast<size_t>(i * n + j)] = aug[static_cast<size_t>(i * w + n + j)];
        }
    }
    return MaxRowSum(a, n, n) * MaxRowSum(inv, n, n);
}

/// 条件数的**上界**（`κ₂(A)` 的上界，用于给 MGS 对拍定容差）：
/// ① 方形（m == n）⇒ `‖A‖∞·‖A⁻¹‖∞`；
/// ② 高矩阵（m > n）⇒ `√(‖AᵀA‖∞·‖(AᵀA)⁻¹‖∞)`——因 `κ₂(A)² = κ₂(AᵀA)
///    ≤ κ∞(AᵀA)` ⇒ 该量 ≥ κ₂(A)（**上界**，方向正确）。
double CondInfBound(const std::vector<double>& a, int64_t m, int64_t n)
{
    if (m == n) {
        return CondInfSquare(a, n);
    }
    std::vector<double> g(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t p = 0; p < m; ++p) {
                s += a[static_cast<size_t>(p * n + i)] * a[static_cast<size_t>(p * n + j)];
            }
            g[static_cast<size_t>(i * n + j)] = s;
        }
    }
    return std::sqrt(CondInfSquare(g, n));
}

/// **独立的 Modified Gram–Schmidt QR**（正交化路径；与被测的 Householder
/// 反射子路径**完全不同**）。R 的对角取正 ⇒ 分解**唯一** ⇒ 可与实现的
/// Q / R 逐元素对拍。
/// @return false = 秩亏（数据集选错）
bool MgsQr(const std::vector<double>& a, int64_t m, int64_t n, std::vector<double>* q,
           std::vector<double>* r)
{
    q->assign(static_cast<size_t>(m * n), 0.0);
    r->assign(static_cast<size_t>(n * n), 0.0);
    std::vector<double> v(static_cast<size_t>(m), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < m; ++i) {
            v[static_cast<size_t>(i)] = a[static_cast<size_t>(i * n + j)];
        }
        for (int64_t i = 0; i < j; ++i) {
            double dot = 0.0;
            for (int64_t t = 0; t < m; ++t) {
                dot += (*q)[static_cast<size_t>(t * n + i)] * v[static_cast<size_t>(t)];
            }
            (*r)[static_cast<size_t>(i * n + j)] = dot;
            for (int64_t t = 0; t < m; ++t) {
                v[static_cast<size_t>(t)] -= dot * (*q)[static_cast<size_t>(t * n + i)];
            }
        }
        double nv = 0.0;
        for (int64_t t = 0; t < m; ++t) {
            nv += v[static_cast<size_t>(t)] * v[static_cast<size_t>(t)];
        }
        nv = std::sqrt(nv);
        if (!(nv > 0.0)) {
            return false;
        }
        (*r)[static_cast<size_t>(j * n + j)] = nv;
        for (int64_t t = 0; t < m; ++t) {
            (*q)[static_cast<size_t>(t * n + j)] = v[static_cast<size_t>(t)] / nv;
        }
    }
    return true;
}

// ══ 数据集（闭式整数构造；无 RNG）═══════════════════════════════════════════

/// 整数矩阵 → 行主序 double（÷ `scale`；scale 取 2 的幂 ⇒ **二进制精确**）
/// @param[in] b  整数元素（行主序；`rows`×`cols`）
std::vector<double> ToDouble(const std::vector<int64_t>& b, int64_t rows, int64_t cols,
                             int64_t scale)
{
    std::vector<double> a(static_cast<size_t>(rows * cols), 0.0);
    const double s = static_cast<double>(scale);
    for (size_t i = 0; i < a.size(); ++i) {
        a[i] = static_cast<double>(b[i]) / s;
    }
    return a;
}

/// WD-1：一般稠密 6×6（分子 = `((2i+3j+4) mod 11) − 5`）。
/// ⚠ **数据集属性（已用精确有理数独立核算）**：满秩（精确 det = −14641）；
/// 契约选主元规则下**恰好 3 次交换 ⇒ 奇置换** ⇒ DCW-02 的符号判据**非平凡**
/// （"忽略置换符号"的错误实现必被抓住）；主元**无并列**（最小裕度 1.25）
/// ⇒ 置换序列跨舍入路径稳定 ⇒ 奇偶性可作硬断言。
std::vector<int64_t> MakeWd1Int()
{
    const int64_t n = 6;
    std::vector<int64_t> b(static_cast<size_t>(n * n), 0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (2 * i + 3 * j + 4) % 11;
            b[static_cast<size_t>(i * n + j)] = v - 5;
        }
    }
    return b;
}

/// WD-2：4×4 对称三对角（对角 4、邻接 +1）⇒ SPD、无行交换（置换为恒等）
std::vector<int64_t> MakeWd2Int()
{
    const int64_t n = 4;
    std::vector<int64_t> b(static_cast<size_t>(n * n), 0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (i == j) {
                b[static_cast<size_t>(i * n + j)] = 4;
            } else if (std::fabs(i - j) == 1) {
                b[static_cast<size_t>(i * n + j)] = 1;
            }
        }
    }
    return b;
}

/// WD-3：8×8 对称三对角（对角 4、邻接 −1、Dirichlet）⇒ SPD、精确行列式
/// 可由三对角递推闭式给出（40545），与 Leibniz 展开互为对拍
std::vector<int64_t> MakeWd3Int()
{
    const int64_t n = 8;
    std::vector<int64_t> b(static_cast<size_t>(n * n), 0);
    for (int64_t i = 0; i < n; ++i) {
        b[static_cast<size_t>(i * n + i)] = 4;
        if (i > 0) {
            b[static_cast<size_t>(i * n + i - 1)] = -1;
        }
        if (i + 1 < n) {
            b[static_cast<size_t>(i * n + i + 1)] = -1;
        }
    }
    return b;
}

/// WD-4：一般稠密 7×4（**高矩阵** m > n；分子 = `((5i+3j+1) mod 7) − 3`）
std::vector<int64_t> MakeWd4Int()
{
    const int64_t m = 7;
    const int64_t n = 4;
    std::vector<int64_t> b(static_cast<size_t>(m * n), 0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (5 * i + 3 * j + 1) % 7;
            b[static_cast<size_t>(i * n + j)] = v - 3;
        }
    }
    return b;
}

/// WD-5：一般稠密 4×3（**高矩阵**；首元素为**正** ⇒ Householder 的原始
/// R₀₀ 为负 ⇒ 必须由 DCW-08 的符号规范化翻正 ⇒ 该判据非平凡）
std::vector<int64_t> MakeWd5Int()
{
    const int64_t m = 4;
    const int64_t n = 3;
    std::vector<int64_t> b(static_cast<size_t>(m * n), 0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (5 * i + 3 * j + 4) % 7;
            b[static_cast<size_t>(i * n + j)] = v - 1;
        }
    }
    return b;
}

/// WD-6：一般稠密 9×2（**高矩阵**、极端瘦）
std::vector<int64_t> MakeWd6Int()
{
    const int64_t m = 9;
    const int64_t n = 2;
    std::vector<int64_t> b(static_cast<size_t>(m * n), 0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (3 * i + 5 * j + 2) % 11;
            b[static_cast<size_t>(i * n + j)] = v - 5;
        }
    }
    return b;
}

/// WD-7：一般稠密 6×6（分子 = `((7i+13j+5) mod 17) − 8`）
std::vector<int64_t> MakeWd7Int()
{
    const int64_t m = 6;
    const int64_t n = 6;
    std::vector<int64_t> b(static_cast<size_t>(m * n), 0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (7 * i + 13 * j + 5) % 17;
            b[static_cast<size_t>(i * n + j)] = v - 8;
        }
    }
    return b;
}

/// WD-8：一般稠密 5×5（分子 = `((2i+3j+1) mod 7) − 3`；多反射子）
std::vector<int64_t> MakeWd8Int()
{
    const int64_t m = 5;
    const int64_t n = 5;
    std::vector<int64_t> b(static_cast<size_t>(m * n), 0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (2 * i + 3 * j + 1) % 7;
            b[static_cast<size_t>(i * n + j)] = v - 3;
        }
    }
    return b;
}

// ══ LU 白盒（DCW-01 / DCW-02）══════════════════════════════════════════════

/// 由合并阵按**契约读法**重建 L·U：严格下三角 = L（单位对角隐含）、
/// 上三角（含对角）= U
void ReconstructLuProduct(const double* f, int64_t n, std::vector<double>* lu)
{
    lu->assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? f[static_cast<size_t>(i * n + k)]
                                           : ((k == i) ? 1.0 : 0.0);
                const double ukj = (k <= j) ? f[static_cast<size_t>(k * n + j)] : 0.0;
                s += lik * ukj;
            }
            (*lu)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// **错误读法**（"有牙齿"对照）：把严格下三角当成 **Lᵀ** 读 ⇒ 残差必大
void ReconstructLuTransposedLower(const double* f, int64_t n, std::vector<double>* lu)
{
    lu->assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? f[static_cast<size_t>(k * n + i)]
                                           : ((k == i) ? 1.0 : 0.0);
                const double ukj = (k <= j) ? f[static_cast<size_t>(k * n + j)] : 0.0;
                s += lik * ukj;
            }
            (*lu)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// 增长因子 `growth = ‖|L||U|‖max / ‖A‖max`（Wilkinson 严格界用）
double LuGrowthFactor(const double* f, int64_t n, double amax)
{
    double worst = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? std::fabs(f[static_cast<size_t>(i * n + k)])
                                           : ((k == i) ? 1.0 : 0.0);
                const double ukj = (k <= j) ? std::fabs(f[static_cast<size_t>(k * n + j)])
                                           : 0.0;
                s += lik * ukj;
            }
            if (s > worst) {
                worst = s;
            }
        }
    }
    if (!(amax > 0.0)) {
        return 1.0;
    }
    return worst / amax;
}

/// 对一套数据集跑 LU 的白盒判据（DCW-01 / DCW-02）
/// @param[in] expectPermSign 期望的置换符号（0 = **不断言**：主元有并列时
///            奇偶性随舍入路径翻转 ⇒ 属实现相关量，只报告）
void CheckLuWhitebox(const char* tag, const std::vector<int64_t>& b, int64_t n, int64_t scale,
                     int expectPermSign)
{
    const std::vector<double> a = ToDouble(b, n, n, scale);
    const double amax = MaxAbs(a);

    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    XfDenseLu* f = nullptr;
    if (!RequireOk("XfDense_LuFactor == XF_OK",
                   XfDense_LuFactor(arena, n, a.data(), n, &f))) {
        XfArena_Destroy(arena);
        return;
    }
    if (f == nullptr) {
        XF_ASSERT_TRUE(false);
        XfArena_Destroy(arena);
        return;
    }

    // ── 层内接缝：取置换与合并阵 ──
    int64_t fn = -1;
    const int32_t* piv = nullptr;
    const XfScalar* fac = nullptr;
    XF_ASSERT_OK(XfDense_LuFactors(f, &fn, &piv, &fac));
    XF_ASSERT_EQ(fn, n);
    XF_ASSERT_TRUE(piv != nullptr);
    XF_ASSERT_TRUE(fac != nullptr);
    if (piv == nullptr || fac == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    const double* fd = fac;

    // ── 前提：`piv` 必须是 0..n−1 的双射（否则下面的恒等式无意义）──
    XF_ASSERT_TRUE(IsPermutation(piv, n));

    // ── DCW-01：‖A_piv − L·U‖max / ‖A‖max ≤ tol ──
    //   来源：Wilkinson 严格界 `γ_n·growth`（判据文档 §5「DCW-01/03/05」行）
    //   ⇒ 实用式 `16·n·u`；本文件取**两者较大者**（两个都已发布的界）。
    std::vector<double> lu;
    ReconstructLuProduct(fd, n, &lu);
    double resid = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(lu[static_cast<size_t>(i * n + j)] -
                                       a[static_cast<size_t>(piv[static_cast<size_t>(i)] * n + j)]);
            if (d > resid) {
                resid = d;
            }
        }
    }
    const double growth = LuGrowthFactor(fd, n, amax);
    const double tolResid = std::max(Gamma(static_cast<size_t>(n)) * growth,
                                     kC16 * static_cast<double>(n) * kUnitRound);
    const double relResid = (amax > 0.0) ? (resid / amax) : resid;
    std::printf("  [%s] DCW-01 残差 = %.6e（相对 %.6e，容差 %.6e = max(γ_n·growth, 16·n·u)；"
                "growth = %.6e）\n", tag, resid, relResid, tolResid, growth);
    XF_ASSERT_TRUE(relResid <= tolResid);

    // ── DCW-01 的"有牙齿"对照：把严格下三角误读成 Lᵀ ⇒ 残差必大 ──
    std::vector<double> luBad;
    ReconstructLuTransposedLower(fd, n, &luBad);
    double residBad = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(luBad[static_cast<size_t>(i * n + j)] -
                                       a[static_cast<size_t>(piv[static_cast<size_t>(i)] * n + j)]);
            if (d > residBad) {
                residBad = d;
            }
        }
    }
    std::printf("  [%s] DCW-01 对照（误读成 Lᵀ）残差 = %.6e（正确读法 %.6e）\n",
                tag, residBad, resid);
    XF_ASSERT_TRUE(residBad > std::max(100.0 * resid, 1.0e-3 * amax));

    // ── DCW-02：行列式（值 + 符号）──
    //   契约：`det(A) = sign(piv) · ∏ u_ii`（L 的对角为 1 ⇒ det(L) = 1）。
    //   期望值 = Leibniz **精确整数**展开（独立于实现的消元路径）。
    const int64_t detB = ExactDetLeibniz(b, n);
    const double detExact = static_cast<double>(detB) /
                            std::pow(static_cast<double>(scale), static_cast<double>(n));
    double prodU = 1.0;
    for (int64_t i = 0; i < n; ++i) {
        prodU *= fd[static_cast<size_t>(i * n + i)];
    }
    const int permSign = PermSign(piv, n);
    const double detImpl = static_cast<double>(permSign) * prodU;
    const double detRel = (std::fabs(detExact) > 0.0)
                              ? (std::fabs(detImpl - detExact) / std::fabs(detExact))
                              : std::fabs(detImpl - detExact);
    //   容差来源：n 个主元各带 γ_n 相对误差 ⇒ 乘积相对误差 ≤ n·γ_n ≤ n²u
    //   ⇒ 实用式 `16·n·u`（判据文档 §5「DCW-02/04」行）。
    const double tolDet = kC16 * static_cast<double>(n) * kUnitRound;
    std::printf("  [%s] DCW-02 det(实现) = %.9e  det(精确) = %.9e  相对误差 = %.6e"
                "（容差 %.6e）置换符号 = %+d\n",
                tag, detImpl, detExact, detRel, tolDet, permSign);
    XF_ASSERT_TRUE(detRel <= tolDet);
    //   符号**逐字相等**（抓"置换奇偶用错"）
    XF_ASSERT_TRUE((detImpl < 0.0) == (detExact < 0.0));

    // ── DCW-02 的"有牙齿"对照 ──
    //   若实现**忽略置换符号**（恒取 +1），其 det 符号 = sign(∏u)；而奇置换
    //   数据集上 sign(∏u) 与 sign(det_exact) **相反** ⇒ 该错误必被符号判据抓住。
    if (permSign < 0) {
        XF_ASSERT_TRUE((prodU < 0.0) != (detExact < 0.0));
    }

    // ── 数据集属性核对：契约选主元规则下的参考置换（**不是**判据的期望值）──
    //   ⚠ 只在主元**无并列**（裕度 > 1.02 ⇒ 置换序列跨舍入路径稳定）时，
    //     奇偶性才是可硬断言的**数据集属性**；有并列时（例如 WD-7）奇偶性
    //     随舍入路径翻转 ⇒ **只报告，不断言**（裁定 61 / 64 的纪律）。
    std::vector<int32_t> refPiv;
    double minMargin = 0.0;
    GeppReferencePiv(a, n, &refPiv, &minMargin);
    if (!refPiv.empty()) {
        const int refSign = PermSign(refPiv.data(), n);
        std::printf("  [%s] DCW-02 参考置换（契约选主元规则）符号 = %+d（实现的 = %+d）；"
                    "主元最小裕度 = %.4f\n", tag, refSign, permSign, minMargin);
        if (expectPermSign != 0) {
            XF_ASSERT_TRUE(minMargin > 1.02);   // 无并列 ⇒ 奇偶性稳定
            XF_ASSERT_EQ(refSign, expectPermSign);
            XF_ASSERT_EQ(permSign, expectPermSign);
        }
    }

    XfArena_Destroy(arena);
}

// ══ LDLᵀ 白盒（DCW-03 / DCW-04）════════════════════════════════════════════

/// 由合并阵按**契约读法**重建 L·D·Lᵀ：严格下三角 = L（单位对角隐含）、
/// 对角 = D
void ReconstructLdltProduct(const double* f, int64_t n, std::vector<double>* ldl)
{
    ldl->assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? f[static_cast<size_t>(i * n + k)]
                                           : ((k == i) ? 1.0 : 0.0);
                const double dkk = f[static_cast<size_t>(k * n + k)];
                const double ljk = (k < j) ? f[static_cast<size_t>(j * n + k)]
                                           : ((k == j) ? 1.0 : 0.0);
                s += lik * dkk * ljk;
            }
            (*ldl)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// **错误读法**（"有牙齿"对照）：把严格下三角当成 **Lᵀ** 读 ⇒ 残差必大
void ReconstructLdltTransposedLower(const double* f, int64_t n, std::vector<double>* ldl)
{
    ldl->assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? f[static_cast<size_t>(k * n + i)]
                                           : ((k == i) ? 1.0 : 0.0);
                const double dkk = f[static_cast<size_t>(k * n + k)];
                const double ljk = (k < j) ? f[static_cast<size_t>(j * n + k)]
                                           : ((k == j) ? 1.0 : 0.0);
                s += lik * dkk * ljk;
            }
            (*ldl)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// 对一套数据集跑 LDLᵀ 的白盒判据（DCW-03 / DCW-04）
void CheckLdltWhitebox(const char* tag, const std::vector<int64_t>& b, int64_t n, int64_t scale)
{
    const std::vector<double> a = ToDouble(b, n, n, scale);
    const double amax = MaxAbs(a);

    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    XfDenseLdlt* f = nullptr;
    if (!RequireOk("XfDense_LdltFactor == XF_OK",
                   XfDense_LdltFactor(arena, n, a.data(), n, &f))) {
        XfArena_Destroy(arena);
        return;
    }
    if (f == nullptr) {
        XF_ASSERT_TRUE(false);
        XfArena_Destroy(arena);
        return;
    }

    // ── 层内接缝：取合并阵 ──
    int64_t fn = -1;
    const XfScalar* fac = nullptr;
    XF_ASSERT_OK(XfDense_LdltFactors(f, &fn, &fac));
    XF_ASSERT_EQ(fn, n);
    XF_ASSERT_TRUE(fac != nullptr);
    if (fac == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    const double* fd = fac;

    // ── DCW-03：‖A − L·D·Lᵀ‖max / ‖A‖max ≤ tol ──
    //   来源：LDLᵀ 无 pivot ⇒ 增长因子 = 1 ⇒ 严格界 `γ_n`；实用式 `16·n·u`
    //   （判据文档 §5「DCW-01/03/05」行）⇒ 取两者较大者。
    std::vector<double> ldl;
    ReconstructLdltProduct(fd, n, &ldl);
    double resid = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(ldl[static_cast<size_t>(i * n + j)] -
                                       a[static_cast<size_t>(i * n + j)]);
            if (d > resid) {
                resid = d;
            }
        }
    }
    const double tolResid = std::max(Gamma(static_cast<size_t>(n)),
                                     kC16 * static_cast<double>(n) * kUnitRound);
    const double relResid = (amax > 0.0) ? (resid / amax) : resid;
    std::printf("  [%s] DCW-03 残差 = %.6e（相对 %.6e，容差 %.6e = max(γ_n, 16·n·u)）\n",
                tag, resid, relResid, tolResid);
    XF_ASSERT_TRUE(relResid <= tolResid);

    // ── DCW-03 的"有牙齿"对照：误读成 Lᵀ ⇒ 残差必大 ──
    std::vector<double> ldlBad;
    ReconstructLdltTransposedLower(fd, n, &ldlBad);
    double residBad = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(ldlBad[static_cast<size_t>(i * n + j)] -
                                       a[static_cast<size_t>(i * n + j)]);
            if (d > residBad) {
                residBad = d;
            }
        }
    }
    std::printf("  [%s] DCW-03 对照（误读成 Lᵀ）残差 = %.6e（正确读法 %.6e）\n",
                tag, residBad, resid);
    XF_ASSERT_TRUE(residBad > std::max(100.0 * resid, 1.0e-3 * amax));

    // ── DCW-04：det(A) == ∏ d_i（det(L) = 1 ⇒ det(A) = ∏d_i）──
    //   期望值 = Leibniz 精确整数展开；并与三对角递推（另一条路径）对拍。
    const int64_t detB = ExactDetLeibniz(b, n);
    const double detExact = static_cast<double>(detB) /
                            std::pow(static_cast<double>(scale), static_cast<double>(n));
    double prodD = 1.0;
    for (int64_t i = 0; i < n; ++i) {
        prodD *= fd[static_cast<size_t>(i * n + i)];
    }
    const double detRel = (std::fabs(detExact) > 0.0)
                              ? (std::fabs(prodD - detExact) / std::fabs(detExact))
                              : std::fabs(prodD - detExact);
    const double tolDet = kC16 * static_cast<double>(n) * kUnitRound;
    std::printf("  [%s] DCW-04 ∏d_i = %.9e  det(精确) = %.9e  相对误差 = %.6e（容差 %.6e）\n",
                tag, prodD, detExact, detRel, tolDet);
    XF_ASSERT_TRUE(detRel <= tolDet);
    XF_ASSERT_TRUE((prodD < 0.0) == (detExact < 0.0));   // 符号逐字相等

    // ── oracle 自对拍：Leibniz 展开 vs 三对角递推（两条独立的精确路径）──
    const int64_t detTri = ExactDetTridiag(b, n);
    std::printf("  [%s] oracle 自对拍：Leibniz = %lld，三对角递推 = %lld\n",
                tag, static_cast<long long>(detB), static_cast<long long>(detTri));
    XF_ASSERT_EQ(detTri, detB);

    XfArena_Destroy(arena);
}

// ══ QR 白盒（DCW-05 ~ DCW-08）═══════════════════════════════════════════════

/// 对一套数据集跑 QR 的白盒判据（DCW-05 ~ DCW-08）
void CheckQrWhitebox(const char* tag, const std::vector<double>& a, int64_t m, int64_t n)
{
    const double amax = MaxAbs(a);

    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    XfDenseQr* f = nullptr;
    if (!RequireOk("XfDense_QrFactor == XF_OK",
                   XfDense_QrFactor(arena, m, n, a.data(), n, &f))) {
        XfArena_Destroy(arena);
        return;
    }
    if (f == nullptr) {
        XF_ASSERT_TRUE(false);
        XfArena_Destroy(arena);
        return;
    }

    // ── 层内接缝：取瘦形 Q 与上三角 R ──
    int64_t gm = -1;
    int64_t gn = -1;
    const XfScalar* q = nullptr;
    const XfScalar* r = nullptr;
    XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
    XF_ASSERT_EQ(gm, m);
    XF_ASSERT_EQ(gn, n);
    XF_ASSERT_TRUE(q != nullptr);
    XF_ASSERT_TRUE(r != nullptr);
    if (q == nullptr || r == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    const double* qd = q;
    const double* rd = r;

    // ── DCW-05：‖A − Q·R‖max / ‖A‖max ≤ tol ──
    //   来源：Householder QR 后向稳定 ⇒ 残差 ≤ γ_m；实用式 `16·n·u`
    //   （判据文档 §5「DCW-01/03/05」行）⇒ 取两者较大者（高矩阵时 γ_m 主导）。
    std::vector<double> qr;
    NaiveMatMul(std::vector<double>(qd, qd + static_cast<size_t>(m * n)), m, n,
                std::vector<double>(rd, rd + static_cast<size_t>(n * n)), n, &qr);
    double resid = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(a[static_cast<size_t>(i * n + j)] -
                                       qr[static_cast<size_t>(i * n + j)]);
            if (d > resid) {
                resid = d;
            }
        }
    }
    const double tolResid = std::max(Gamma(static_cast<size_t>(m)),
                                     kC16 * static_cast<double>(n) * kUnitRound);
    const double relResid = (amax > 0.0) ? (resid / amax) : resid;
    std::printf("  [%s] DCW-05 残差 = %.6e（相对 %.6e，容差 %.6e = max(γ_m, 16·n·u)）\n",
                tag, resid, relResid, tolResid);
    XF_ASSERT_TRUE(relResid <= tolResid);

    // ── DCW-06：‖QᵀQ − I‖max ≤ tol ──
    //   来源：Householder ⇒ ‖ΔQ‖ ≤ c·m·u ⇒ ‖QᵀQ − I‖ ≤ 2c·m·u + (c·m·u)²
    //   （c = 1）；实用式 `16·n·u`（判据文档 §5「DCW-06」行）⇒ 取较大者。
    std::vector<double> qtq;
    const std::vector<double> qVec(qd, qd + static_cast<size_t>(m * n));
    NaiveMatMulTransposed(qVec, m, n, qVec, n, &qtq);
    double orth = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double want = (i == j) ? 1.0 : 0.0;
            const double d = std::fabs(qtq[static_cast<size_t>(i * n + j)] - want);
            if (d > orth) {
                orth = d;
            }
        }
    }
    const double cm = static_cast<double>(m) * kUnitRound;
    const double tolOrth = std::max(2.0 * cm + cm * cm, kC16 * static_cast<double>(n) * kUnitRound);
    std::printf("  [%s] DCW-06 正交性 = %.6e（容差 %.6e = max(2·m·u+(m·u)², 16·n·u)）\n",
                tag, orth, tolOrth);
    XF_ASSERT_TRUE(orth <= tolOrth);

    // ── DCW-07：R 的严格下三角**逐位**为 +0.0（**不是**"很小"）──
    //   契约：实现须**显式写零**（Householder 的清零前残差可达 4.44e-16）
    //   ⇒ 判据无容差。
    bool subZero = true;       // 值为 0
    bool subPosZero = true;    // 且**位模式**是 +0.0（`−0.0 == 0.0` 为真 ⇒
                               //   单靠 `== 0.0` **抓不到** `−0.0` ⇒ 须逐位）
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < i; ++j) {
            const double v = rd[static_cast<size_t>(i * n + j)];
            if (v != 0.0) {
                subZero = false;
            }
            if (!BitEq(v, 0.0)) {
                subPosZero = false;
            }
        }
    }
    XF_ASSERT_TRUE(subZero);
    XF_ASSERT_TRUE(subPosZero);

    // ── DCW-08：R 的对角**非负**；零则取 **+0.0** ──
    bool diagNonNeg = true;
    bool diagZeroPos = true;
    for (int64_t i = 0; i < n; ++i) {
        const double d = rd[static_cast<size_t>(i * n + i)];
        if (!(d >= 0.0)) {
            diagNonNeg = false;
        }
        if (d == 0.0 && !BitEq(d, 0.0)) {
            diagZeroPos = false;
        }
    }
    XF_ASSERT_TRUE(diagNonNeg);
    XF_ASSERT_TRUE(diagZeroPos);

    // ── DCW-05 / DCW-06 的独立对拍：MGS（正交化路径）vs Householder ──
    //   正对角口径下 QR 分解**唯一** ⇒ Q 与 R 必相同（逐元素，容差内）。
    //   容差来源：MGS 的 Q 列有 O(κ·u) 的方向误差 ⇒ 实用式
    //   `16·n·κ·u·‖A‖max`（κ = cond∞ 上界，由本文件独立算出 ⇒ 裁定 35）。
    std::vector<double> qRef;
    std::vector<double> rRef;
    if (MgsQr(a, m, n, &qRef, &rRef)) {
        const double cond = CondInfBound(a, m, n);
        XF_ASSERT_TRUE(cond < kCondGuard);     // 病态防线 G-1（先算 κ 再定容差）
        const double tolMgs = kC16 * static_cast<double>(n) * cond * kUnitRound * amax;
        double maxR = 0.0;
        double maxQ = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double d = std::fabs(rd[static_cast<size_t>(i * n + j)] -
                                           rRef[static_cast<size_t>(i * n + j)]);
                if (d > maxR) {
                    maxR = d;
                }
            }
        }
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double d = std::fabs(qd[static_cast<size_t>(i * n + j)] -
                                           qRef[static_cast<size_t>(i * n + j)]);
                if (d > maxQ) {
                    maxQ = d;
                }
            }
        }
        std::printf("  [%s] MGS 对拍：max|ΔR| = %.6e、max|ΔQ| = %.6e（容差 %.6e，cond∞ = %.6e）\n",
                    tag, maxR, maxQ, tolMgs, cond);
        XF_ASSERT_TRUE(maxR <= tolMgs);
        XF_ASSERT_TRUE(maxQ <= tolMgs);
    } else {
        XF_ASSERT_TRUE(false);   // oracle 说秩亏 ⇒ 数据集选错
    }

    XfArena_Destroy(arena);
}

/// DCW-08 的符号规范化对照：1×1 矩阵 `a = −3` ⇒ 契约要求 `R₀₀ = +3`、
/// `Q₀₀ = −1`（翻符号落在 R 上 ⇒ `Q·R = a` 仍成立）。
/// ⚠ 只钉**量级与符号**（`|R₀₀| = |a|`、`sign(Q₀₀) = sign(a)`），不钉逐位值。
void CheckQrScalarSign()
{
    const double a[1] = {-3.0};
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    XfDenseQr* f = nullptr;
    if (!RequireOk("XfDense_QrFactor(1x1) == XF_OK",
                   XfDense_QrFactor(arena, 1, 1, a, 1, &f))) {
        XfArena_Destroy(arena);
        return;
    }
    if (f == nullptr) {
        XF_ASSERT_TRUE(false);
        XfArena_Destroy(arena);
        return;
    }
    int64_t gm = -1;
    int64_t gn = -1;
    const XfScalar* q = nullptr;
    const XfScalar* r = nullptr;
    XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
    XF_ASSERT_TRUE(q != nullptr);
    XF_ASSERT_TRUE(r != nullptr);
    if (q == nullptr || r == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    const double q00 = q[0];
    const double r00 = r[0];
    const double tolScalar = kC16 * kUnitRound * 3.0;   // 16·n·u·|a|（n = 1）
    std::printf("  [1x1 a=-3] Q₀₀ = %.9e  R₀₀ = %.9e（容差 %.6e）\n", q00, r00, tolScalar);
    XF_ASSERT_TRUE(r00 >= 0.0);                          // DCW-08
    XF_ASSERT_NEAR(r00, 3.0, tolScalar);                  // |R₀₀| = |a|（量级）
    XF_ASSERT_NEAR(q00, -1.0, tolScalar);                 // sign(Q₀₀) = sign(a)（量级）
    XF_ASSERT_NEAR(q00 * r00, -3.0, tolScalar);           // Q·R = a（残差）
    XfArena_Destroy(arena);
}

// ══ 用例 ══════════════════════════════════════════════════════════════════════

/// 用例 1：DCW-01 / DCW-02（LU 白盒）
void CaseLuWhitebox()
{
    std::printf("-- DCW-01 / DCW-02（LU 白盒：残差 + 行列式）--\n");
    // WD-1：奇置换（3 次交换）且主元无并列 ⇒ 符号判据非平凡且可硬断言。
    CheckLuWhitebox("WD-1 6x6（奇置换）", MakeWd1Int(), 6, 1, -1);
    // WD-2：对角占优 ⇒ 零次交换（置换为恒等）⇒ 偶置换一支。
    CheckLuWhitebox("WD-2 4x4（三对角 SPD）", MakeWd2Int(), 4, 1, +1);
    // WD-7：主元**有并列** ⇒ 置换奇偶随舍入路径翻转 ⇒ 只断言判据本身。
    CheckLuWhitebox("WD-7 6x6", MakeWd7Int(), 6, 1, 0);
}

/// 用例 2：DCW-03 / DCW-04（LDLᵀ 白盒）
void CaseLdltWhitebox()
{
    std::printf("-- DCW-03 / DCW-04（LDLᵀ 白盒：残差 + 行列式）--\n");
    CheckLdltWhitebox("WD-2 4x4（三对角 SPD）", MakeWd2Int(), 4, 1);
    CheckLdltWhitebox("WD-3 8x8（三对角 SPD）", MakeWd3Int(), 8, 1);
}

/// 用例 3：DCW-05 ~ DCW-08（QR 白盒）
void CaseQrWhitebox()
{
    std::printf("-- DCW-05 ~ DCW-08（QR 白盒：残差 / 正交性 / R 结构）--\n");
    // ⚠ 高矩阵（m > n）必测（裁定 64 ⑤）：方阵是 QR 缺陷的天然盲区。
    CheckQrWhitebox("WD-4 7x4（高）", ToDouble(MakeWd4Int(), 7, 4, 1), 7, 4);
    CheckQrWhitebox("WD-5 4x3（高，首元为正 ⇒ 须翻符号）", ToDouble(MakeWd5Int(), 4, 3, 1), 4, 3);
    CheckQrWhitebox("WD-6 9x2（高，瘦）", ToDouble(MakeWd6Int(), 9, 2, 1), 9, 2);
    CheckQrWhitebox("WD-7 6x6（方）", ToDouble(MakeWd7Int(), 6, 6, 1), 6, 6);
    CheckQrWhitebox("WD-8 5x5（方，多反射子）", ToDouble(MakeWd8Int(), 5, 5, 1), 5, 5);
    CheckQrScalarSign();
}

}  // namespace

int main()
{
    std::printf("== 稠密族白盒判据（DCW-01 ~ DCW-08）==\n");
    CaseLuWhitebox();
    CaseLdltWhitebox();
    CaseQrWhitebox();
    XfTest::Report("unit_linalg_dense_whitebox");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
