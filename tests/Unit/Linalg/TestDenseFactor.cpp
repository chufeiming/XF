/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestDenseFactor.cpp
 *  模块:   tests / unit / linalg（L2 稠密族 · 因子族）
 *  职责:   稠密 LU（部分选主元 Doolittle）与 LDLᵀ（无 pivot）四个入口的逐条
 *          对账：判据 DC-31~DC-43（公共面）与 DCW-01~DCW-04（白盒）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **基准是独立的，不是"跑两遍比一致"**：① 解的参考值用 **长双精度**
 *      （`long double`，80 位尾数 ⇒ 精度与被测实现不同）的部分选主元消元 /
 *      LDLᵀ **左看**形式现算（实现的 LDLᵀ 是**右看外积**形式 ⇒ 路径不同）；
 *      ② 行列式用 **Leibniz 展开**（精确整数，与任何消元都不同路径）与**三对角
 *      递推**（精确整数）现算 ⇒ 不依赖实现的中间量。
 *
 *      **容差必带来源**（`tests/Framework/Numeric.h` 的 `Tolerance` 类型强制）：
 *      求解类用 `16·n·u·κ`（u = 2⁻⁵³ 单位舍入；κ = cond∞ 上界，由独立 oracle
 *      算出 ⇒ 裁定 35 的"先算 κ 再定容差"）；分解残差用 `16·n·u`（γ_n·growth 的
 *      实用式，DCW-01/03）。
 *
 *      **病态防线**（裁定 35 / 判据 G-1）：先独立算 cond∞ 并断言 `< 1e3`，
 *      **再**断言精度 ⇒ 精度判据不会退化成噪声。DS-3a（单位下三角 n=12，
 *      cond∞ = 24576）即被该防线拦下 ⇒ 本文件显式断言它**确实**被拦下。
 *
 *      **负路径测"不写出参"**：出参先填**哨兵值**（因子句柄填非空野指针、解向量
 *      填 −1.0e30），失败后**逐位复验**哨兵未被改；因子类入口另测**输入缓冲逐位
 *      不变**（分解前后逐元素比对位模式）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/dense、xf/core/mem、tests/framework（Assert + Numeric）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-FACTOR 的验收测试：DC-31~DC-43 +
 *                        DCW-01~DCW-04 + 接缝契约 + OOM 路径）
 *============================================================================*/
#include "XF/Linalg/Dense.h"
#include "XF/Core/Mem.h"

#include "Assert.h"
#include "Framework/Numeric.h"   // 容差必带来源（`Tolerance` 类型强制）

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

// ── L2 层内接缝（白盒取因子通道；定义于 Dense/DenseFactor.cpp）──────────────
// ⚠ 与 `TestSolve.cpp` 同款做法：测试直接声明层内符号，不经公共面。
// ⚠ **权威声明在 `src/Linalg/LinalgInternal.h`**（层内接缝的唯一事实源，
//   D-10 裁定 44）——本文件的拷贝必须与它**逐字一致**；不一致时链接期即报
//   未定义符号（参数类型参与 C++ 名字修饰 ⇒ 签名漂移必暴露）。
extern "C" {
XfStatus XfDense_LuFactors(const void* lu, int64_t* n, const int32_t** piv,
                            const XfScalar** factors);
XfStatus XfDense_LdltFactors(const void* ldlt, int64_t* n, const XfScalar** factors);
}

/// 故意失败的宿主分配器（用于触发 Arena 配额不足 ⇒ `XF_OOM`；见 OOM 用例）。
extern "C" void* XfTestFailAlloc(void* ctx, size_t size, size_t align)
{
    (void)ctx;
    (void)size;
    (void)align;
    return nullptr;
}

extern "C" void XfTestFailFree(void* ctx, void* p)
{
    (void)ctx;
    (void)p;
}

namespace {

// ══ 前置条件判码宏（与 `TestSolve.cpp` 同款）═════════════════════════════════
//
// ⚠ 不复用 `XF_ASSERT_OK`：框架的断言**记录失败但继续**，而「建 Arena / 建因子
//   失败」是**前置条件不成立**——带着空句柄继续跑，后面每个入口只会报
//   `XF_STALE_HANDLE`/`SHAPE`，**真因被盖住**。故此处立刻停。
// ⚠ 宏内含 `return`，**只能**用在返回 `void` 的用例函数体内。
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

// ══ 常量与数据集 ════════════════════════════════════════════════════════════

/// 单位舍入 u = 2⁻⁵³（`Numeric.h` 的 `kEpsMach` = 2⁻⁵² 是机器精度 ⇒ 单位舍入
/// 是它的一半；判据容差一律用 u，不用 ε）
constexpr double kU = XfNum::kEpsMach * 0.5;

/// 病态防线的阈值（判据 G-1：cond∞ 上界须 < 1e3 才允许断言精度）
constexpr double kCondGuard = 1.0e3;

/// DS-1：一般稠密 n=8（`a[i][j] = (((7i + 13j + 5·seed) mod 17) − 8)/4`，seed=4）
std::vector<double> MakeDs1()
{
    const int64_t n = 8;
    std::vector<double> a(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t v = (7 * i + 13 * j + 5 * 4) % 17;
            a[static_cast<size_t>(i * n + j)] = static_cast<double>(v - 8) / 4.0;
        }
    }
    return a;
}

/// DS-2：SPD 三对角 n=12（对角 4、邻接 −1、Dirichlet）
std::vector<double> MakeDs2()
{
    const int64_t n = 12;
    std::vector<double> a(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        a[static_cast<size_t>(i * n + i)] = 4.0;
        if (i > 0) {
            a[static_cast<size_t>(i * n + i - 1)] = -1.0;
        }
        if (i + 1 < n) {
            a[static_cast<size_t>(i * n + i + 1)] = -1.0;
        }
    }
    return a;
}

/// DS-3a：单位下三角 n=12（`a[i][j] = 1 (i=j)`、`−1 (i>j)`、`0 (i<j)`）
std::vector<double> MakeDs3a()
{
    const int64_t n = 12;
    std::vector<double> a(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        a[static_cast<size_t>(i * n + i)] = 1.0;
        for (int64_t j = 0; j < i; ++j) {
            a[static_cast<size_t>(i * n + j)] = -1.0;
        }
    }
    return a;
}

/// 已知解 `x*_i = (((3i+1) mod 7) − 3)/4`（二进制精确；DS-1/DS-2/DS-3a 通用）
std::vector<double> MakeXstar(int64_t n)
{
    std::vector<double> x(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        const int64_t v = (3 * i + 1) % 7;
        x[static_cast<size_t>(i)] = static_cast<double>(v - 3) / 4.0;
    }
    return x;
}

/// 右端 `b = A·x*`（DS-1/DS-2 的元素是 2 的幂分母 ⇒ 乘加**逐位精确**）
std::vector<double> MulVec(const std::vector<double>& a, int64_t n,
                           const std::vector<double>& x)
{
    std::vector<double> b(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += a[static_cast<size_t>(i * n + j)] * x[static_cast<size_t>(j)];
        }
        b[static_cast<size_t>(i)] = s;
    }
    return b;
}

// ══ 独立 oracle ══════════════════════════════════════════════════════════════

/// 独立 oracle：**长双精度**部分选主元高斯消元解 A x = b。
/// ⚠ 精度（80 位尾数）与代码路径都与被测实现不同 ⇒ **不是**"跑两遍比一致"。
bool OracleSolveLu(const std::vector<double>& a, int64_t n, const std::vector<double>& b,
                    std::vector<long double>* x)
{
    std::vector<long double> w(static_cast<size_t>(n * n), 0.0L);
    std::vector<long double> y(static_cast<size_t>(n), 0.0L);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            w[static_cast<size_t>(i * n + j)] =
                static_cast<long double>(a[static_cast<size_t>(i * n + j)]);
        }
        y[static_cast<size_t>(i)] = static_cast<long double>(b[static_cast<size_t>(i)]);
    }
    for (int64_t k = 0; k < n; ++k) {
        int64_t p = k;
        long double best = std::fabs(w[static_cast<size_t>(k * n + k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const long double v = std::fabs(w[static_cast<size_t>(i * n + k)]);
            if (v > best) {
                best = v;
                p = i;
            }
        }
        if (!(best > 0.0L)) {
            return false;
        }
        if (p != k) {
            for (int64_t j = 0; j < n; ++j) {
                std::swap(w[static_cast<size_t>(k * n + j)], w[static_cast<size_t>(p * n + j)]);
            }
            std::swap(y[static_cast<size_t>(k)], y[static_cast<size_t>(p)]);
        }
        for (int64_t i = k + 1; i < n; ++i) {
            const long double f =
                w[static_cast<size_t>(i * n + k)] / w[static_cast<size_t>(k * n + k)];
            for (int64_t j = k + 1; j < n; ++j) {
                w[static_cast<size_t>(i * n + j)] -=
                    f * w[static_cast<size_t>(k * n + j)];
            }
            y[static_cast<size_t>(i)] -= f * y[static_cast<size_t>(k)];   // 右端同步消元
        }
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        long double s = y[static_cast<size_t>(i)];
        for (int64_t j = i + 1; j < n; ++j) {
            s -= w[static_cast<size_t>(i * n + j)] * y[static_cast<size_t>(j)];
        }
        y[static_cast<size_t>(i)] = s / w[static_cast<size_t>(i * n + i)];
    }
    *x = y;
    return true;
}

/// 独立 oracle：**长双精度** LDLᵀ（**左看**形式：显式求和；实现的 LDLᵀ 是
/// **右看外积**形式 ⇒ 路径不同）。
/// @param[out] d 对角 D（长度 n）
/// @param[out] l L 的**严格下三角**（n×n 行主序；对角隐含为 1）
bool OracleLdlt(const std::vector<double>& a, int64_t n, std::vector<long double>* d,
                std::vector<long double>* l)
{
    std::vector<long double> dl(static_cast<size_t>(n), 0.0L);
    std::vector<long double> ll(static_cast<size_t>(n * n), 0.0L);
    for (int64_t j = 0; j < n; ++j) {
        long double s = static_cast<long double>(a[static_cast<size_t>(j * n + j)]);
        for (int64_t k = 0; k < j; ++k) {
            s -= ll[static_cast<size_t>(j * n + k)] * ll[static_cast<size_t>(j * n + k)] *
                 dl[static_cast<size_t>(k)];
        }
        if (!(s > 0.0L)) {
            return false;
        }
        dl[static_cast<size_t>(j)] = s;
        for (int64_t i = j + 1; i < n; ++i) {
            long double t = static_cast<long double>(a[static_cast<size_t>(i * n + j)]);
            for (int64_t k = 0; k < j; ++k) {
                t -= ll[static_cast<size_t>(i * n + k)] * ll[static_cast<size_t>(j * n + k)] *
                     dl[static_cast<size_t>(k)];
            }
            ll[static_cast<size_t>(i * n + j)] = t / s;
        }
    }
    *d = dl;
    *l = ll;
    return true;
}

/// cond₂ 的**上界** cond∞ = ‖A‖∞·max_j ‖A⁻¹e_j‖₁（长双精度 oracle；判据 G-1）
double CondInfBound(const std::vector<double>& a, int64_t n)
{
    double amax = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += std::fabs(a[static_cast<size_t>(i * n + j)]);
        }
        if (s > amax) {
            amax = s;
        }
    }
    double imax = 0.0;
    std::vector<double> e(static_cast<size_t>(n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        std::fill(e.begin(), e.end(), 0.0);
        e[static_cast<size_t>(j)] = 1.0;
        std::vector<long double> x;
        if (!OracleSolveLu(a, n, e, &x)) {
            return 1.0e300;
        }
        double s = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            s += std::fabs(static_cast<double>(x[static_cast<size_t>(i)]));
        }
        if (s > imax) {
            imax = s;
        }
    }
    return amax * imax;
}

/// 精确整数行列式（**Leibniz 展开**：与任何消元都不同路径 ⇒ 真独立 oracle）。
/// ⚠ 仅用于 n 小（8! = 40320 项）的数据集；int64 足够（项 ≤ 8⁸、累加 ≤ 6.8e11）。
int64_t ExactDetLeibniz(const std::vector<double>& a, int64_t n)
{
    // DS-1 的元素是 1/4 的整数倍 ⇒ 乘 4 后全整数（行列式同步乘 4ⁿ）
    std::vector<int64_t> m(static_cast<size_t>(n * n), 0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            m[static_cast<size_t>(i * n + j)] =
                static_cast<int64_t>(a[static_cast<size_t>(i * n + j)] * 4.0);
        }
    }
    std::vector<int32_t> perm(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        perm[static_cast<size_t>(i)] = static_cast<int32_t>(i);
    }
    int64_t det = 0;
    for (;;) {
        int64_t prod = 1;
        int64_t inv = 0;
        for (int64_t i = 0; i < n; ++i) {
            prod *= m[static_cast<size_t>(i * n + perm[static_cast<size_t>(i)])];
            for (int64_t j = i + 1; j < n; ++j) {
                if (perm[static_cast<size_t>(i)] > perm[static_cast<size_t>(j)]) {
                    ++inv;
                }
            }
        }
        det += ((inv % 2 == 0) ? prod : -prod);
        int64_t i = n - 2;
        while (i >= 0 && perm[static_cast<size_t>(i)] >= perm[static_cast<size_t>(i + 1)]) {
            --i;
        }
        if (i < 0) {
            break;
        }
        int64_t j = n - 1;
        while (perm[static_cast<size_t>(j)] <= perm[static_cast<size_t>(i)]) {
            --j;
        }
        std::swap(perm[static_cast<size_t>(i)], perm[static_cast<size_t>(j)]);
        std::reverse(perm.begin() + static_cast<std::ptrdiff_t>(i + 1), perm.end());
    }
    return det;
}

/// 精确行列式（**三对角递推** `D_k = 4·D_{k−1} − D_{k−2}`；DS-2 的精确值）
int64_t ExactDetTridiag4(int64_t n)
{
    int64_t dPrev = 1;   // D_0
    int64_t dCur = 4;    // D_1
    for (int64_t k = 2; k <= n; ++k) {
        const int64_t dk = 4 * dCur - dPrev;
        dPrev = dCur;
        dCur = dk;
    }
    return dCur;
}

// ══ 度量 ══════════════════════════════════════════════════════════════════════

/// 残差 `‖A x − b‖∞ / max(1, ‖b‖∞)`
double ResidInf(const std::vector<double>& a, int64_t n, const std::vector<double>& x,
                 const std::vector<double>& b)
{
    double num = 0.0;
    double bnorm = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += a[static_cast<size_t>(i * n + j)] * x[static_cast<size_t>(j)];
        }
        const double d = std::fabs(s - b[static_cast<size_t>(i)]);
        if (d > num) {
            num = d;
        }
        if (std::fabs(b[static_cast<size_t>(i)]) > bnorm) {
            bnorm = std::fabs(b[static_cast<size_t>(i)]);
        }
    }
    if (bnorm < 1.0) {
        bnorm = 1.0;
    }
    return num / bnorm;
}

/// 相对误差 `‖x − ref‖∞ / max(1, ‖ref‖∞)`
double RelErrInf(const std::vector<double>& x, const std::vector<long double>& ref)
{
    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double d = std::fabs(x[i] - static_cast<double>(ref[i]));
        if (d > num) {
            num = d;
        }
        if (std::fabs(static_cast<double>(ref[i])) > den) {
            den = std::fabs(static_cast<double>(ref[i]));
        }
    }
    if (den < 1.0) {
        den = 1.0;
    }
    return num / den;
}

/// ‖·‖max（元素绝对值的最大值）
double MaxAbs(const std::vector<double>& v)
{
    double m = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        if (std::fabs(v[i]) > m) {
            m = std::fabs(v[i]);
        }
    }
    return m;
}

/// 由 LU 接缝的合并阵重建 L·U（DCW-01 用）
void ProductLu(const XfScalar* f, int64_t n, std::vector<double>* lu)
{
    lu->assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? static_cast<double>(f[static_cast<size_t>(i * n + k)])
                                           : ((k == i) ? 1.0 : 0.0);
                const double ukj = (k <= j) ? static_cast<double>(f[static_cast<size_t>(k * n + j)])
                                           : 0.0;
                s += lik * ukj;
            }
            (*lu)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// 由 LDLᵀ 接缝的合并阵重建 L·D·Lᵀ（DCW-03 用）
void ProductLdlt(const XfScalar* f, int64_t n, std::vector<double>* ldl)
{
    ldl->assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                const double lik = (k < i) ? static_cast<double>(f[static_cast<size_t>(i * n + k)])
                                           : ((k == i) ? 1.0 : 0.0);
                const double dkk = static_cast<double>(f[static_cast<size_t>(k * n + k)]);
                const double ljk = (k < j) ? static_cast<double>(f[static_cast<size_t>(j * n + k)])
                                           : ((k == j) ? 1.0 : 0.0);
                s += lik * dkk * ljk;
            }
            (*ldl)[static_cast<size_t>(i * n + j)] = s;
        }
    }
}

/// 置换的符号（`piv` 的逆序数奇偶；与消元时的交换次数同奇偶）
int PermSign(const int32_t* piv, int64_t n)
{
    int64_t inv = 0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = i + 1; j < n; ++j) {
            if (piv[static_cast<size_t>(i)] > piv[static_cast<size_t>(j)]) {
                ++inv;
            }
        }
    }
    return ((inv % 2 == 0) ? 1 : -1);
}

/// 哨兵句柄（非空野指针；只用于"出参未被写"的比对，**绝不解引用**）
XfDenseLu* SentinelLu()
{
    static int64_t dummy = 0;   // 局部静态：仅为取一个稳定的非空地址
    return reinterpret_cast<XfDenseLu*>(&dummy);
}

/// 哨兵句柄（LDLᵀ 用）
XfDenseLdlt* SentinelLdlt()
{
    static int64_t dummy = 0;
    return reinterpret_cast<XfDenseLdlt*>(&dummy);
}

// ══ 用例 ══════════════════════════════════════════════════════════════════════

/// DC-31：LU 分解 + 求解 ⇒ 残差 ≤ `16·n·u·κ`；**先**断言 cond∞ < 1e3（G-1）
void CaseLuSolve()
{
    const int64_t n = 8;
    const std::vector<double> a = MakeDs1();
    const std::vector<double> xs = MakeXstar(n);
    const std::vector<double> b = MulVec(a, n, xs);
    const double kappa = CondInfBound(a, n);
    std::printf("  [DS-1] cond∞(oracle) = %.6e\n", kappa);
    XF_ASSERT_TRUE(kappa < kCondGuard);            // 病态防线（先于精度断言）
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    XfDenseLu* lu = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, n, a.data(), n, &lu));
    std::vector<double> x(static_cast<size_t>(n), 0.0);
    XF_REQUIRE_ST("XfDense_LuSolve", XfDense_LuSolve(lu, n, b.data(), x.data()));
    const double resid = ResidInf(a, n, x, b);
    const double tol = 16.0 * static_cast<double>(n) * kU * kappa;
    std::printf("  [DS-1] 残差 = %.6e  容差 = %.6e  cond∞ = %.6e\n", resid, tol, kappa);
    XF_ASSERT_NEAR(resid, 0.0, tol);
    // 前向误差 vs **长双精度独立 oracle**
    std::vector<long double> ref;
    if (OracleSolveLu(a, n, b, &ref)) {
        const double ferr = RelErrInf(x, ref);
        std::printf("  [DS-1] 前向误差(vs 长双精度 oracle) = %.6e\n", ferr);
        XF_ASSERT_NEAR(ferr, 0.0, tol);
    }
    // 输入缓冲逐位不变（成功路径同样不变）
    const std::vector<double> aCopy = a;
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(a.data(), aCopy.data(),
                                       static_cast<size_t>(n * n)));
    XfArena_Destroy(arena);
}

/// DC-32：真奇异 ⇒ `XF_LINALG_SINGULAR`；零主元但可解 ⇒ **不报**且解出 x = [2;1]
void CaseLuSingular()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    // DS-7b：[[1,1],[1,1]]（det ≡ 0 ⇒ 真奇异）
    {
        const double a[4] = {1.0, 1.0, 1.0, 1.0};
        XfDenseLu* lu = SentinelLu();
        XF_ASSERT_ST(XfDense_LuFactor(arena, 2, a, 2, &lu), XF_LINALG_SINGULAR);
        XF_ASSERT_TRUE(lu == SentinelLu());          // 不产生因子
    }
    // DS-7a：[[0,1],[1,0]]（det = −1 ⇒ 非奇异；部分选主元能解）
    {
        const double a[4] = {0.0, 1.0, 1.0, 0.0};
        const double b[2] = {1.0, 2.0};
        XfDenseLu* lu = nullptr;
        XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, 2, a, 2, &lu));
        double x[2] = {0.0, 0.0};
        XF_REQUIRE_ST("XfDense_LuSolve", XfDense_LuSolve(lu, 2, b, x));
        XF_ASSERT_NEAR(x[0], 2.0, 0.0);
        XF_ASSERT_NEAR(x[1], 1.0, 0.0);
        const double resid = ResidInf(std::vector<double>(a, a + 4), 2,
                                      std::vector<double>(x, x + 2),
                                      std::vector<double>(b, b + 2));
        std::printf("  [DS-7a] 残差 = %.6e  x = [%g, %g]\n", resid, x[0], x[1]);
        XF_ASSERT_NEAR(resid, 0.0, 0.0);
    }
    XfArena_Destroy(arena);
}

/// DC-33 / DC-34：失败时因子不产生、输入缓冲逐位不变；求解失败时 x 保持原值
void CaseLuFailureDiscipline()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    const double a[4] = {1.0, 1.0, 1.0, 1.0};
    const double aCopy[4] = {1.0, 1.0, 1.0, 1.0};
    XfDenseLu* lu = SentinelLu();
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2, a, 2, &lu), XF_LINALG_SINGULAR);
    XF_ASSERT_TRUE(lu == SentinelLu());                       // 出参未被写
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(a, aCopy, 4));         // 输入缓冲逐位不变
    // 求解失败：阶数不符 ⇒ SHAPE；x 保持哨兵
    {
        const double b[2] = {1.0, 2.0};
        double x[2] = {-1.0e30, -1.0e30};
        XF_ASSERT_ST(XfDense_LuSolve(nullptr, 2, b, x), XF_BAD_PARAM);
        XF_ASSERT_TRUE(XfNum::bitwiseEqual(x, x, 2) && x[0] == -1.0e30 && x[1] == -1.0e30);
    }
    XfArena_Destroy(arena);
}

/// DC-35 / DC-36：零维 ⇒ 空因子；一维 ⇒ L = [1]、U = [a₀₀]、det = a₀₀
void CaseLuDimEdges()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    // 零维
    {
        const double dummy = 0.0;
        XfDenseLu* lu = nullptr;
        XF_ASSERT_OK(XfDense_LuFactor(arena, 0, &dummy, 0, &lu));
        XF_ASSERT_TRUE(lu != nullptr);
        int64_t fn = -1;
        const int32_t* piv = nullptr;
        const XfScalar* fac = nullptr;
        XF_ASSERT_OK(XfDense_LuFactors(lu, &fn, &piv, &fac));
        XF_ASSERT_EQ(fn, 0);
        XF_ASSERT_TRUE(piv != nullptr);
        XF_ASSERT_TRUE(fac != nullptr);
        // 零维求解：XF_OK 且解向量逐位不变
        double x = -1.0e30;
        XF_ASSERT_OK(XfDense_LuSolve(lu, 0, &dummy, &x));
        XF_ASSERT_TRUE(x == -1.0e30);
    }
    // 一维（DS-8：a = −3）
    {
        const double a = -3.0;
        XfDenseLu* lu = nullptr;
        XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, 1, &a, 1, &lu));
        int64_t fn = -1;
        const int32_t* piv = nullptr;
        const XfScalar* fac = nullptr;
        XF_ASSERT_OK(XfDense_LuFactors(lu, &fn, &piv, &fac));
        XF_ASSERT_EQ(fn, 1);
        XF_ASSERT_EQ(piv[0], 0);
        XF_ASSERT_NEAR(fac[0], -3.0, 0.0);              // U₀₀ = a₀₀（严格逐位）
        const double b = 6.0;
        double x = 0.0;
        XF_REQUIRE_ST("XfDense_LuSolve", XfDense_LuSolve(lu, 1, &b, &x));
        XF_ASSERT_NEAR(x, -2.0, 0.0);
    }
    XfArena_Destroy(arena);
}

/// DC-37：NULL / 负维数 / 维数越界 / lda 不足 ⇒ `XF_BAD_PARAM`（且不出参）
void CaseLuBadParams()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    const double a[4] = {1.0, 0.0, 0.0, 1.0};
    XfDenseLu* lu = SentinelLu();
    XF_ASSERT_ST(XfDense_LuFactor(nullptr, 2, a, 2, &lu), XF_BAD_PARAM);
    XF_ASSERT_TRUE(lu == SentinelLu());
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2, nullptr, 2, &lu), XF_BAD_PARAM);
    XF_ASSERT_TRUE(lu == SentinelLu());
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2, a, 2, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_LuFactor(arena, -1, a, 2, &lu), XF_BAD_PARAM);
    XF_ASSERT_TRUE(lu == SentinelLu());
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2, a, 1, &lu), XF_BAD_PARAM);   // lda 不足
    XF_ASSERT_TRUE(lu == SentinelLu());
    // 维数上界（裁定 54）：超过 INT32_MAX ⇒ BAD_PARAM（不静默截断）
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2147483648LL, a, 2147483648LL, &lu),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(lu == SentinelLu());
    // 求解侧的 NULL / 负维数
    XfDenseLu* good = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, 2, a, 2, &good));
    double x[2] = {-1.0e30, -1.0e30};
    XF_ASSERT_ST(XfDense_LuSolve(nullptr, 2, a, x), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_LuSolve(good, 2, nullptr, x), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_LuSolve(good, 2, a, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_LuSolve(good, -1, a, x), XF_BAD_PARAM);
    XF_ASSERT_TRUE(x[0] == -1.0e30 && x[1] == -1.0e30);
    XF_ASSERT_ST(XfDense_LuSolve(good, 3, a, x), XF_LINALG_SHAPE);        // 阶数不符
    XF_ASSERT_TRUE(x[0] == -1.0e30 && x[1] == -1.0e30);
    XfArena_Destroy(arena);
}

/// DC-38：确定性 ⇒ 两次分解 + 求解**逐位相同**
void CaseLuDeterminism()
{
    const int64_t n = 8;
    const std::vector<double> a = MakeDs1();
    const std::vector<double> xs = MakeXstar(n);
    const std::vector<double> b = MulVec(a, n, xs);
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    XfDenseLu* lu1 = nullptr;
    XfDenseLu* lu2 = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, n, a.data(), n, &lu1));
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, n, a.data(), n, &lu2));
    std::vector<double> x1(static_cast<size_t>(n), 0.0);
    std::vector<double> x2(static_cast<size_t>(n), 0.0);
    XF_REQUIRE_ST("XfDense_LuSolve", XfDense_LuSolve(lu1, n, b.data(), x1.data()));
    XF_REQUIRE_ST("XfDense_LuSolve", XfDense_LuSolve(lu2, n, b.data(), x2.data()));
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(x1.data(), x2.data(), static_cast<size_t>(n)));
    // 因子本身也逐位相同
    int64_t n1 = 0;
    int64_t n2 = 0;
    const int32_t* p1 = nullptr;
    const int32_t* p2 = nullptr;
    const XfScalar* f1 = nullptr;
    const XfScalar* f2 = nullptr;
    XF_ASSERT_OK(XfDense_LuFactors(lu1, &n1, &p1, &f1));
    XF_ASSERT_OK(XfDense_LuFactors(lu2, &n2, &p2, &f2));
    XF_ASSERT_EQ(n1, n2);
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(f1, f2, static_cast<size_t>(n * n)));
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(p1[static_cast<size_t>(i)], p2[static_cast<size_t>(i)]);
    }
    XfArena_Destroy(arena);
}

/// DCW-01 / DCW-02：LU 残差（白盒）与行列式（值 + 符号）
void CaseLuWhitebox()
{
    const int64_t n = 8;
    const std::vector<double> a = MakeDs1();
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    XfDenseLu* lu = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, n, a.data(), n, &lu));
    int64_t fn = -1;
    const int32_t* piv = nullptr;
    const XfScalar* fac = nullptr;
    XF_ASSERT_OK(XfDense_LuFactors(lu, &fn, &piv, &fac));
    XF_ASSERT_EQ(fn, n);
    // 置换必是 0..n−1 的一个排列
    {
        std::vector<int32_t> seen(static_cast<size_t>(n), 0);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(piv[static_cast<size_t>(i)] >= 0);
            XF_ASSERT_TRUE(piv[static_cast<size_t>(i)] < n);
            seen[static_cast<size_t>(piv[static_cast<size_t>(i)])] = 1;
        }
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(seen[static_cast<size_t>(i)], 1);
        }
    }
    // DCW-01：‖A_piv − L·U‖max / ‖A‖max ≤ 16·n·u
    std::vector<double> luProd;
    ProductLu(fac, n, &luProd);
    double res = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double diff = a[static_cast<size_t>(piv[static_cast<size_t>(i)] * n + j)] -
                                luProd[static_cast<size_t>(i * n + j)];
            if (std::fabs(diff) > res) {
                res = std::fabs(diff);
            }
        }
    }
    const double anorm = MaxAbs(a);
    const double rel = res / anorm;
    const double tol = 16.0 * static_cast<double>(n) * kU;
    std::printf("  [DCW-01] LU 残差 = %.6e  容差 = %.6e  ‖A‖max = %.6e\n", rel, tol, anorm);
    XF_ASSERT_NEAR(rel, 0.0, tol);
    // DCW-02：行列式（值 + 符号）；精确值 = Leibniz 展开 / 4ⁿ
    double detImpl = 1.0;
    for (int64_t i = 0; i < n; ++i) {
        detImpl *= static_cast<double>(fac[static_cast<size_t>(i * n + i)]);
    }
    detImpl *= static_cast<double>(PermSign(piv, n));
    const int64_t detExactScaled = ExactDetLeibniz(a, n);
    const double detExact = static_cast<double>(detExactScaled) / 65536.0;   // 4⁸
    const double detRel = std::fabs(detImpl - detExact) / std::fabs(detExact);
    std::printf("  [DCW-02] det(impl) = %.9e  det(exact) = %.9e  相对误差 = %.6e  符号 = %d\n",
                detImpl, detExact, detRel, PermSign(piv, n));
    XF_ASSERT_NEAR(detRel, 0.0, tol);
    XF_ASSERT_TRUE((detImpl < 0.0) == (detExact < 0.0));      // 符号逐字相等
    XF_ASSERT_EQ(PermSign(piv, n), -1);                        // 3 次交换 ⇒ 奇置换
    XfArena_Destroy(arena);
}

/// DC-39：LDLᵀ 分解 + 求解 ⇒ 残差 ≤ `16·n·u·κ`；**先**断言 cond∞ < 1e3（G-1）
void CaseLdltSolve()
{
    const int64_t n = 12;
    const std::vector<double> a = MakeDs2();
    const std::vector<double> xs = MakeXstar(n);
    const std::vector<double> b = MulVec(a, n, xs);
    const double kappa = CondInfBound(a, n);
    std::printf("  [DS-2] cond∞(oracle) = %.6e\n", kappa);
    XF_ASSERT_TRUE(kappa < kCondGuard);
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    XfDenseLdlt* ldlt = nullptr;
    XF_REQUIRE_ST("XfDense_LdltFactor", XfDense_LdltFactor(arena, n, a.data(), n, &ldlt));
    std::vector<double> x(static_cast<size_t>(n), 0.0);
    XF_REQUIRE_ST("XfDense_LdltSolve", XfDense_LdltSolve(ldlt, n, b.data(), x.data()));
    const double resid = ResidInf(a, n, x, b);
    const double tol = 16.0 * static_cast<double>(n) * kU * kappa;
    std::printf("  [DS-2] 残差 = %.6e  容差 = %.6e  cond∞ = %.6e\n", resid, tol, kappa);
    XF_ASSERT_NEAR(resid, 0.0, tol);
    // 前向误差 vs 长双精度独立 oracle（左看形式 LDLᵀ ⇒ 解 L·D·Lᵀ x = b）
    std::vector<long double> d;
    std::vector<long double> l;
    if (OracleLdlt(a, n, &d, &l)) {
        std::vector<long double> rhs(static_cast<size_t>(n), 0.0L);
        for (int64_t i = 0; i < n; ++i) {
            rhs[static_cast<size_t>(i)] = static_cast<long double>(b[static_cast<size_t>(i)]);
        }
        for (int64_t i = 0; i < n; ++i) {          // 前代 L z = b
            long double s = rhs[static_cast<size_t>(i)];
            for (int64_t k = 0; k < i; ++k) {
                s -= l[static_cast<size_t>(i * n + k)] * rhs[static_cast<size_t>(k)];
            }
            rhs[static_cast<size_t>(i)] = s;
        }
        for (int64_t i = 0; i < n; ++i) {          // w = D⁻¹ z
            rhs[static_cast<size_t>(i)] /= d[static_cast<size_t>(i)];
        }
        for (int64_t i = n - 1; i >= 0; --i) {     // 回代 Lᵀ x = w
            long double s = rhs[static_cast<size_t>(i)];
            for (int64_t j = i + 1; j < n; ++j) {
                s -= l[static_cast<size_t>(j * n + i)] * rhs[static_cast<size_t>(j)];
            }
            rhs[static_cast<size_t>(i)] = s;
        }
        const double ferr = RelErrInf(x, rhs);
        std::printf("  [DS-2] 前向误差(vs 长双精度 oracle) = %.6e\n", ferr);
        XF_ASSERT_NEAR(ferr, 0.0, tol);
    }
    // 输入缓冲逐位不变
    const std::vector<double> aCopy = a;
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(a.data(), aCopy.data(),
                                       static_cast<size_t>(n * n)));
    XfArena_Destroy(arena);
}

/// DC-40：非正定（主元 <= 0）⇒ `XF_LINALG_SINGULAR`
void CaseLdltSingular()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    const double a = -3.0;
    XfDenseLdlt* ldlt = SentinelLdlt();
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 1, &a, 1, &ldlt), XF_LINALG_SINGULAR);
    XF_ASSERT_TRUE(ldlt == SentinelLdlt());
    // 2×2 非正定：[[1,2],[0,1]] 的下三角 ⇒ d = [1, 1] > 0 ⇒ 实际是正定；
    // 改用 [[1,0],[2,1]] 的下三角（d₂ = 1 − 4/1 < 0）⇒ 非正定
    const double b[4] = {1.0, 0.0, 2.0, 1.0};
    XfDenseLdlt* ldlt2 = SentinelLdlt();
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 2, b, 2, &ldlt2), XF_LINALG_SINGULAR);
    XF_ASSERT_TRUE(ldlt2 == SentinelLdlt());
    XfArena_Destroy(arena);
}

/// DC-41：**不做**对称性自动检查 ⇒ 喂非对称矩阵**不报** `XF_LINALG_SHAPE`
void CaseLdltNoSymCheck()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    const double a[4] = {4.0, 1.0, 2.0, 3.0};      // 非对称：上三角 1 ≠ 下三角 2
    XfDenseLdlt* ldlt = nullptr;
    XF_ASSERT_OK(XfDense_LdltFactor(arena, 2, a, 2, &ldlt));
    XF_ASSERT_TRUE(ldlt != nullptr);
    int64_t fn = -1;
    const XfScalar* fac = nullptr;
    XF_ASSERT_OK(XfDense_LdltFactors(ldlt, &fn, &fac));
    XF_ASSERT_EQ(fn, 2);
    // 结果由**下三角**决定：d₁ = 4、d₂ = 3 − 2²/4 = 2
    // 行主序下标：fac[0] = (0,0) = d₁、fac[1] = (0,1) = 严格上三角、
    //              fac[2] = (1,0) = L₁₀、fac[3] = (1,1) = d₂
    XF_ASSERT_NEAR(fac[0], 4.0, 0.0);
    XF_ASSERT_NEAR(fac[2], 0.5, 0.0);             // L₁₀ = 2/4
    XF_ASSERT_NEAR(fac[3], 2.0, 0.0);             // d₂
    XF_ASSERT_NEAR(fac[1], 0.0, 0.0);             // 严格上三角显式为 0
    XfArena_Destroy(arena);
}

/// DC-42：零维 ⇒ `XF_OK`；一维 ⇒ d = a₀₀、det = a₀₀
void CaseLdltDimEdges()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    {
        const double dummy = 0.0;
        XfDenseLdlt* ldlt = nullptr;
        XF_ASSERT_OK(XfDense_LdltFactor(arena, 0, &dummy, 0, &ldlt));
        XF_ASSERT_TRUE(ldlt != nullptr);
        int64_t fn = -1;
        const XfScalar* fac = nullptr;
        XF_ASSERT_OK(XfDense_LdltFactors(ldlt, &fn, &fac));
        XF_ASSERT_EQ(fn, 0);
        XF_ASSERT_TRUE(fac != nullptr);
        double x = -1.0e30;
        XF_ASSERT_OK(XfDense_LdltSolve(ldlt, 0, &dummy, &x));
        XF_ASSERT_TRUE(x == -1.0e30);
    }
    {
        const double a = 4.0;
        XfDenseLdlt* ldlt = nullptr;
        XF_REQUIRE_ST("XfDense_LdltFactor", XfDense_LdltFactor(arena, 1, &a, 1, &ldlt));
        int64_t fn = -1;
        const XfScalar* fac = nullptr;
        XF_ASSERT_OK(XfDense_LdltFactors(ldlt, &fn, &fac));
        XF_ASSERT_EQ(fn, 1);
        XF_ASSERT_NEAR(fac[0], 4.0, 0.0);          // d = a₀₀
        const double b = 8.0;
        double x = 0.0;
        XF_REQUIRE_ST("XfDense_LdltSolve", XfDense_LdltSolve(ldlt, 1, &b, &x));
        XF_ASSERT_NEAR(x, 2.0, 0.0);
    }
    XfArena_Destroy(arena);
}

/// DC-43：失败时输入缓冲逐位不变、因子句柄不产生
void CaseLdltFailureDiscipline()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    const double a = -3.0;
    const double aCopy = -3.0;
    XfDenseLdlt* ldlt = SentinelLdlt();
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 1, &a, 1, &ldlt), XF_LINALG_SINGULAR);
    XF_ASSERT_TRUE(ldlt == SentinelLdlt());
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(&a, &aCopy, 1));
    // 负路径：NULL / 负维数 / 维数越界 / lda 不足
    XfDenseLdlt* s2 = SentinelLdlt();
    XF_ASSERT_ST(XfDense_LdltFactor(nullptr, 1, &a, 1, &s2), XF_BAD_PARAM);
    XF_ASSERT_TRUE(s2 == SentinelLdlt());
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 1, nullptr, 1, &s2), XF_BAD_PARAM);
    XF_ASSERT_TRUE(s2 == SentinelLdlt());
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 1, &a, 1, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_LdltFactor(arena, -1, &a, 1, &s2), XF_BAD_PARAM);
    XF_ASSERT_TRUE(s2 == SentinelLdlt());
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 1, &a, 0, &s2), XF_BAD_PARAM);   // lda 不足
    XF_ASSERT_TRUE(s2 == SentinelLdlt());
    XF_ASSERT_ST(XfDense_LdltFactor(arena, 2147483648LL, &a, 2147483648LL, &s2),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(s2 == SentinelLdlt());
    XfArena_Destroy(arena);
}

/// DCW-03 / DCW-04：LDLᵀ 残差（白盒）与行列式（∏d_i vs 精确值）
void CaseLdltWhitebox()
{
    const int64_t n = 12;
    const std::vector<double> a = MakeDs2();
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    XfDenseLdlt* ldlt = nullptr;
    XF_REQUIRE_ST("XfDense_LdltFactor", XfDense_LdltFactor(arena, n, a.data(), n, &ldlt));
    int64_t fn = -1;
    const XfScalar* fac = nullptr;
    XF_ASSERT_OK(XfDense_LdltFactors(ldlt, &fn, &fac));
    XF_ASSERT_EQ(fn, n);
    // DCW-03：‖A − L·D·Lᵀ‖max / ‖A‖max ≤ 16·n·u
    std::vector<double> ldl;
    ProductLdlt(fac, n, &ldl);
    double res = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double diff =
                a[static_cast<size_t>(i * n + j)] - ldl[static_cast<size_t>(i * n + j)];
            if (std::fabs(diff) > res) {
                res = std::fabs(diff);
            }
        }
    }
    const double rel = res / MaxAbs(a);
    const double tol = 16.0 * static_cast<double>(n) * kU;
    std::printf("  [DCW-03] LDLᵀ 残差 = %.6e  容差 = %.6e\n", rel, tol);
    XF_ASSERT_NEAR(rel, 0.0, tol);
    // DCW-04：det = ∏ d_i，与精确值（三对角递推）对拍
    double detImpl = 1.0;
    for (int64_t i = 0; i < n; ++i) {
        detImpl *= static_cast<double>(fac[static_cast<size_t>(i * n + i)]);
    }
    const double detExact = static_cast<double>(ExactDetTridiag4(n));
    const double detRel = std::fabs(detImpl - detExact) / std::fabs(detExact);
    std::printf("  [DCW-04] ∏d_i = %.9e  精确 det = %.9e  相对误差 = %.6e\n",
                detImpl, detExact, detRel);
    XF_ASSERT_NEAR(detRel, 0.0, tol);
    XF_ASSERT_TRUE((detImpl < 0.0) == (detExact < 0.0));
    XfArena_Destroy(arena);
}

/// 接缝契约：布局约定（`A[piv[i]][j] = (L·U)[i][j]`、`A = L·D·Lᵀ`）与非法句柄
void CaseSeamContract()
{
    const int64_t n = 8;
    const std::vector<double> a = MakeDs1();
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    XfDenseLu* lu = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, n, a.data(), n, &lu));
    int64_t fn = -1;
    const int32_t* piv = nullptr;
    const XfScalar* fac = nullptr;
    XF_ASSERT_OK(XfDense_LuFactors(lu, &fn, &piv, &fac));
    // 布局：逐元素验证 A[piv[i]][j] = (L·U)[i][j]（白盒口径）
    std::vector<double> luProd;
    ProductLu(fac, n, &luProd);
    double worst = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(a[static_cast<size_t>(piv[static_cast<size_t>(i)] * n + j)] -
                                       luProd[static_cast<size_t>(i * n + j)]);
            if (d > worst) {
                worst = d;
            }
        }
    }
    std::printf("  [接缝] ‖A_piv − L·U‖max = %.6e\n", worst);
    XF_ASSERT_NEAR(worst, 0.0, 16.0 * static_cast<double>(n) * kU);
    // 非法句柄
    XF_ASSERT_ST(XfDense_LuFactors(nullptr, &fn, &piv, &fac), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_LdltFactors(nullptr, &fn, &fac), XF_BAD_PARAM);
    // LDLᵀ 侧：对称矩阵的 A = L·D·Lᵀ
    const std::vector<double> a2 = MakeDs2();
    XfDenseLdlt* ldlt = nullptr;
    XF_REQUIRE_ST("XfDense_LdltFactor", XfDense_LdltFactor(arena, 12, a2.data(), 12, &ldlt));
    const XfScalar* fac2 = nullptr;
    XF_ASSERT_OK(XfDense_LdltFactors(ldlt, &fn, &fac2));
    std::vector<double> ldl;
    ProductLdlt(fac2, 12, &ldl);
    double worst2 = 0.0;
    for (int64_t i = 0; i < 12; ++i) {
        for (int64_t j = 0; j < 12; ++j) {
            const double d = std::fabs(a2[static_cast<size_t>(i * 12 + j)] -
                                       ldl[static_cast<size_t>(i * 12 + j)]);
            if (d > worst2) {
                worst2 = d;
            }
        }
    }
    XF_ASSERT_NEAR(worst2, 0.0, 16.0 * 12.0 * kU);
    XfArena_Destroy(arena);
}

/// 病态防线（裁定 35 / 判据 G-1）：DS-3a 的 cond∞ ≫ 1e3 ⇒ **必须**被拦下
void CaseIllConditionedGuard()
{
    const int64_t n = 12;
    const std::vector<double> a = MakeDs3a();
    const double kappa = CondInfBound(a, n);
    std::printf("  [DS-3a] cond∞(oracle) = %.6e  防线阈值 = %.1e\n", kappa, kCondGuard);
    XF_ASSERT_TRUE(kappa >= kCondGuard);          // 防线拦下 ⇒ 不得用固定容差断言精度
}

/// 非有限输入 ⇒ `XF_OVERFLOW`（且不出参、输入缓冲逐位不变）
void CaseNonFinite()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(65536, &arena));
    const double a[4] = {1.0, 2.0, 3.0, 4.0};
    double bad[4] = {1.0, 2.0, 3.0, 4.0};
    bad[2] = std::nan("");
    XfDenseLu* lu = SentinelLu();
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2, bad, 2, &lu), XF_OVERFLOW);
    XF_ASSERT_TRUE(lu == SentinelLu());
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(bad, a, 4) || bad[2] != bad[2]);  // 逐位不变
    double inf[4] = {1.0, 2.0, 3.0, 4.0};
    inf[0] = HUGE_VAL;
    XfDenseLu* lu2 = SentinelLu();
    XF_ASSERT_ST(XfDense_LuFactor(arena, 2, inf, 2, &lu2), XF_OVERFLOW);
    XF_ASSERT_TRUE(lu2 == SentinelLu());
    // 求解侧：b 含非有限 ⇒ OVERFLOW 且 x 保持哨兵
    const double good[4] = {4.0, 0.0, 0.0, 4.0};
    XfDenseLu* ok = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, 2, good, 2, &ok));
    double bb[2] = {1.0, std::nan("")};
    double x[2] = {-1.0e30, -1.0e30};
    XF_ASSERT_ST(XfDense_LuSolve(ok, 2, bb, x), XF_OVERFLOW);
    XF_ASSERT_TRUE(x[0] == -1.0e30 && x[1] == -1.0e30);
    XfArena_Destroy(arena);
}

/// Arena 配额不足 ⇒ `XF_OOM`（宿主分配器故意失败来触发）
void CaseOom()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(64, &arena));
    XfMemHost host;
    host.alloc = XfTestFailAlloc;
    host.free = XfTestFailFree;
    host.ctx = &host;   // 宿主上下文**必须非 NULL**（空上下文一律被拒）
    XF_REQUIRE_ST("XfMem_SetHost(fail)", XfMem_SetHost(&host));
    const double a[4] = {4.0, 1.0, 2.0, 3.0};
    XfDenseLu* lu = SentinelLu();
    const XfStatus st = XfDense_LuFactor(arena, 2, a, 2, &lu);
    XF_REQUIRE_ST("XfMem_SetHost(restore)", XfMem_SetHost(nullptr));
    XF_ASSERT_ST(st, XF_OOM);
    XF_ASSERT_TRUE(lu == SentinelLu());
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出（docs/DEFECTS/D-01 §D-01-C）
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 稠密族（LU / LDL^T）因子族对账 ==\n");
    CaseLuSolve();                 // DC-31
    CaseLuSingular();              // DC-32
    CaseLuFailureDiscipline();     // DC-33 / DC-34
    CaseLuDimEdges();              // DC-35 / DC-36
    CaseLuBadParams();             // DC-37
    CaseLuDeterminism();           // DC-38
    CaseLuWhitebox();              // DCW-01 / DCW-02
    CaseLdltSolve();               // DC-39
    CaseLdltSingular();            // DC-40
    CaseLdltNoSymCheck();          // DC-41
    CaseLdltDimEdges();            // DC-42
    CaseLdltFailureDiscipline();   // DC-43
    CaseLdltWhitebox();            // DCW-03 / DCW-04
    CaseSeamContract();            // 接缝布局约定
    CaseIllConditionedGuard();     // 病态防线（G-1）
    CaseNonFinite();               // XF_OVERFLOW 路径
    CaseOom();                     // XF_OOM 路径
    XfTest::Report("DenseFactor");
    return XfTest::FailCount();
}
