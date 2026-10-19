/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestDenseBlas.cpp
 *  模块:   tests / unit / linalg（L2 稠密族 · 向量级与对称性诊断）
 *  职责:   `Dense.h` 的 `XfDense_Axpy` / `XfDense_Scal` / `XfDense_Dot` /
 *          `XfDense_Nrm2` / `XfDense_Symv` / `XfDense_CheckSymmetry` 的逐条对账
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **对账基准是独立写的朴素实现**（ADR-0024 同款纪律）：`Axpy` / `Scal` /
 *      `Dot` / `Nrm2` / `Symv` 各配一个自写朴素循环，**不引用被测实现的任何
 *      中间量**；另配**补偿求和**（Neumaier）给出与求和序无关的参考值。
 *      ⚠ **容差必带来源**（判据 v1 §5）：逐元素 `γ₁ = u`（1 乘 + 1 加）；
 *        `Dot` `γ_{2n−1}`（n 个乘积 + n−1 次加）；`Nrm2` `γ_{2n−1} + u/2`
 *        （平方和 + 末次 `sqrt`）；`Symv` `γ_{n+2}`（内积 `γ_{n+1}` + `α·` +
 *        `β·` 各 1 次）。`γ_k = k·u/(1−k·u) ≈ k·u`，`u = 2⁻⁵²`。
 *      ⚠ **「逐位相同」只用于实现对实现**（别名运行 vs 非别名运行、两次调用）：
 *        基准与实现分处两个编译单元，**FMA 收缩与否**会改写舍入路径 ⇒ 基准
 *        一律用**带来源的容差**比较，避免"假红"。
 *      **负路径测「不写出参」**：出参先填哨兵，失败后**逐位**复验未被改
 *      （`XF_OVERFLOW` 除外——它是唯一被豁免、可写部分结果的码）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/dense、tests/framework（Assert.h）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-BLAS 的验收测试）
 *============================================================================*/
#include "XF/Linalg/Dense.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {

// ── 常量与固定数据（**无 RNG**：全部闭式可复现）───────────────────────────

/// 单位舍入 `u = 2⁻⁵²`
constexpr double kU = 2.220446049250313e-16;

/// 噪声地板 `2⁻²⁶`（`XF_MATH_NOISE_FLOOR` 的独立复算；判据的默认容差）
constexpr double kTolDefault = 1.4901161193847656e-08;

/// 出参哨兵（失败不出参时必须**逐位**保持此值）
constexpr double kSentinel = -9.87654321e+37;

constexpr int64_t kN = 8;

/// 测试向量（固定）
const double kX[kN] = {1.0, -2.0, 0.5, 4.0, -0.25, 3.0, 2.5, -1.5};
const double kY0[kN] = {0.5, 1.0, -1.5, 2.0, 3.0, -0.5, 0.25, 1.25};

constexpr double kAlpha = 2.5;
constexpr double kBeta = -1.5;
constexpr double kScalAlpha = -3.25;

// ── 小工具 ────────────────────────────────────────────────────────────────

/// `γ_k = k·u/(1−k·u)`（标准后向误差常数；`k` 小时的相对误差界）
double Gamma(int64_t k)
{
    const double ku = static_cast<double>(k) * kU;
    return ku / (1.0 - ku);
}

/// 逐位相等（NaN 安全的位比较：用于「逐位相同」类判据）
bool BitEqual(double a, double b)
{
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

/// 出参是否**逐位**仍为哨兵（验证「失败不出参」）
bool SentinelIntact(const double* p, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (std::memcmp(&p[i], &kSentinel, sizeof(double)) != 0) {
            return false;
        }
    }
    return true;
}

// ── 独立 oracle（**朴素循环**；不引用被测实现的任何中间量）───────────────

/// 朴素 axpy：`y[i] = y0[i] + alpha·x[i]`（表达式与实现逐项一致）
void OracleAxpy(int64_t n, double alpha, const double* x, const double* y0, double* y)
{
    for (int64_t i = 0; i < n; ++i) {
        y[i] = y0[i] + alpha * x[i];
    }
}

/// 朴素 scal：`x[i] = alpha·x0[i]`
void OracleScal(int64_t n, double alpha, const double* x0, double* x)
{
    for (int64_t i = 0; i < n; ++i) {
        x[i] = alpha * x0[i];
    }
}

/// 朴素点积：**升序串行折叠**（与实现的归约序一致）
double OracleDot(int64_t n, const double* x, const double* y)
{
    double acc = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        acc += x[i] * y[i];
    }
    return acc;
}

/// 朴素 2-范数：平方和**升序串行** + `sqrt`（与判据 oracle 同口径）
double OracleNrm2(int64_t n, const double* x)
{
    double acc = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        acc += x[i] * x[i];
    }
    return std::sqrt(acc);
}

/// 朴素对称向量乘（**整填矩阵**；行内积升序折叠；表达式与实现逐项一致）
void OracleSymv(int64_t n, double alpha, const double* a, int64_t lda, const double* x,
                double beta, const double* y0, double* y)
{
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += a[i * lda + j] * x[j];
        }
        y[i] = alpha * s + beta * y0[i];
    }
}

/// Neumaier 补偿求和（**与求和序无关**的参考值；与朴素实现路径完全不同）
double NeumaierSum(int64_t n, const double* terms)
{
    double s = 0.0;
    double c = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double t = terms[i];
        const double ss = s + t;
        if (std::fabs(s) >= std::fabs(t)) {
            c += (s - ss) + t;
        } else {
            c += (t - ss) + s;
        }
        s = ss;
    }
    return s + c;
}

/// 点积的**量级和** `Σ|x_i·y_i|`（后向误差界的分母）
double AbsDotSum(int64_t n, const double* x, const double* y)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += std::fabs(x[i] * y[i]);
    }
    return s;
}

/// 构造**整填且逐元素对称**的矩阵（上三角按公式生成后镜像 ⇒ 逐位对称）
void MakeSym(int64_t n, int64_t lda, std::vector<double>& a)
{
    a.assign(static_cast<size_t>(lda) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = i; j < n; ++j) {
            const double v = 0.25 * static_cast<double>(((i + 1) * (j + 2)) % 7) +
                             (i == j ? 2.0 : 0.0);
            a[static_cast<size_t>(i * lda + j)] = v;
            a[static_cast<size_t>(j * lda + i)] = v;
        }
    }
}

// ══ 1. Axpy：逐元素对账（DC-01）══════════════════════════════════════════
void CaseAxpyBasics()
{
    double y[kN];
    for (int64_t i = 0; i < kN; ++i) {
        y[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Axpy(kN, kAlpha, kX, y));

    double yexp[kN];
    OracleAxpy(kN, kAlpha, kX, kY0, yexp);
    double worst = 0.0;
    for (int64_t i = 0; i < kN; ++i) {
        // 逐元素 1 乘 + 1 加 ⇒ 误差 ≤ γ₁·(|y0| + |α·x|)
        const double tol = Gamma(1) * (std::fabs(yexp[i]) + std::fabs(kAlpha * kX[i]));
        XF_ASSERT_NEAR(y[i], yexp[i], tol);
        const double d = std::fabs(y[i] - yexp[i]);
        if (d > worst) {
            worst = d;
        }
    }
    std::printf("  [DC-01] axpy 逐元素最大偏差 = %.3e\n", worst);
}

// ══ 2. Axpy：原地别名（DC-10）════════════════════════════════════════════
void CaseAxpyAlias()
{
    // ① 别名运行：x 与 y 是**同一块**缓冲（初值 = kY0）
    double alias[kN];
    for (int64_t i = 0; i < kN; ++i) {
        alias[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Axpy(kN, kAlpha, alias, alias));

    // ② 非别名运行：同一初值、同一 x（x 与 y 是两块缓冲）
    double xcopy[kN];
    double yref[kN];
    for (int64_t i = 0; i < kN; ++i) {
        xcopy[i] = kY0[i];
        yref[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Axpy(kN, kAlpha, xcopy, yref));

    // ③ 两次**实现**结果必须逐位相同（无浮点容差）
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(alias[i], yref[i]));
    }
    // ④ 语义自检：别名运行算的是 (1+α)·y0（防"两跑都没算错但算的不是这回事"）
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_NEAR(alias[i], (1.0 + kAlpha) * kY0[i], Gamma(1) * std::fabs(alias[i]));
    }
}

// ══ 3. Scal：逐元素对账（DC-02）══════════════════════════════════════════
void CaseScalBasics()
{
    double x[kN];
    for (int64_t i = 0; i < kN; ++i) {
        x[i] = kX[i];
    }
    XF_ASSERT_OK(XfDense_Scal(kN, kScalAlpha, x));

    double xexp[kN];
    OracleScal(kN, kScalAlpha, kX, xexp);
    double worst = 0.0;
    for (int64_t i = 0; i < kN; ++i) {
        const double tol = Gamma(1) * std::fabs(kScalAlpha * kX[i]);
        XF_ASSERT_NEAR(x[i], xexp[i], tol);
        const double d = std::fabs(x[i] - xexp[i]);
        if (d > worst) {
            worst = d;
        }
    }
    std::printf("  [DC-02] scal 逐元素最大偏差 = %.3e\n", worst);
}

// ══ 4. Dot：升序折叠对账（DC-03）═════════════════════════════════════════
void CaseDotBasic()
{
    double out = kSentinel;
    XF_ASSERT_OK(XfDense_Dot(kN, kX, kY0, &out));

    const double naive = OracleDot(kN, kX, kY0);
    double terms[kN];
    for (int64_t i = 0; i < kN; ++i) {
        terms[i] = kX[i] * kY0[i];
    }
    const double ref = NeumaierSum(kN, terms);
    const double scale = AbsDotSum(kN, kX, kY0);
    // n 个乘积 + n−1 次加 ⇒ 后向误差 ≤ γ_{2n−1}·Σ|x_i·y_i|
    const double tol = Gamma(2 * kN - 1) * scale;

    XF_ASSERT_NEAR(out, naive, tol);
    XF_ASSERT_NEAR(out, ref, tol);
    // 相对误差（判据口径：≤ γ_{2n−1}）
    const double rel = (ref != 0.0) ? std::fabs(out - ref) / std::fabs(ref) : 0.0;
    XF_ASSERT_LE(rel, Gamma(2 * kN - 1));
    std::printf("  [DC-03] dot = %.17g  参考 = %.17g  相对误差 = %.3e\n", out, ref, rel);
}

// ══ 5. Nrm2：平方和对账（DC-04）══════════════════════════════════════════
void CaseNrm2Basic()
{
    double out = kSentinel;
    XF_ASSERT_OK(XfDense_Nrm2(kN, kX, &out));

    const double naive = OracleNrm2(kN, kX);
    double sq[kN];
    for (int64_t i = 0; i < kN; ++i) {
        sq[i] = kX[i] * kX[i];
    }
    const double ref = std::sqrt(NeumaierSum(kN, sq));
    // 平方和 γ_{2n−1} + 末次 sqrt 的 u/2（相对）
    const double tolRel = Gamma(2 * kN - 1) + 0.5 * kU;

    XF_ASSERT_NEAR(out, naive, tolRel * naive);
    XF_ASSERT_NEAR(out, ref, tolRel * ref);
    std::printf("  [DC-04] nrm2 = %.17g  参考 = %.17g\n", out, ref);
}

// ══ 6. 零维语义（DC-05）══════════════════════════════════════════════════
void CaseZeroDim()
{
    // Axpy：y 逐位不变
    double y[kN];
    for (int64_t i = 0; i < kN; ++i) {
        y[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Axpy(0, kAlpha, kX, y));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(y[i], kY0[i]));
    }
    // Scal：x 逐位不变
    double x[kN];
    for (int64_t i = 0; i < kN; ++i) {
        x[i] = kX[i];
    }
    XF_ASSERT_OK(XfDense_Scal(0, kScalAlpha, x));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(x[i], kX[i]));
    }
    // Dot：出参写 0.0（空和 = 0）
    double out = kSentinel;
    XF_ASSERT_OK(XfDense_Dot(0, kX, kY0, &out));
    XF_ASSERT_TRUE(BitEqual(out, 0.0));
    // Nrm2：出参写 0.0（空向量范数 = 0）
    out = kSentinel;
    XF_ASSERT_OK(XfDense_Nrm2(0, kX, &out));
    XF_ASSERT_TRUE(BitEqual(out, 0.0));
    // Symv：n == 0 ⇒ 没有元素可写（y 长度同为 0）⇒ 逐位不变
    std::vector<double> a;
    MakeSym(3, 3, a);
    double yz[kN];
    for (int64_t i = 0; i < kN; ++i) {
        yz[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Symv(0, kAlpha, a.data(), 3, kX, kBeta, yz));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(yz[i], kY0[i]));
    }
}

// ══ 7. `alpha == 0` 是合法输入（DC-06）═══════════════════════════════════
void CaseAlphaZero()
{
    // Axpy：y 逐位不变
    double y[kN];
    for (int64_t i = 0; i < kN; ++i) {
        y[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Axpy(kN, 0.0, kX, y));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(y[i], kY0[i]));
    }
    // Scal：x 的每个元素写成 **+0.0**（含符号位；不是保持原值）
    double x[kN];
    for (int64_t i = 0; i < kN; ++i) {
        x[i] = kX[i];
    }
    XF_ASSERT_OK(XfDense_Scal(kN, 0.0, x));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(x[i] == 0.0);
        XF_ASSERT_FALSE(std::signbit(x[i]));   // 必须是 +0.0（不是 -0.0）
    }
}

// ══ 8. 负路径：负维数 / NULL（DC-07 / DC-08）+ 失败不出参 ═════════════════
void CaseNegativeParams()
{
    const int64_t tooBig = static_cast<int64_t>(INT32_MAX) + 1;

    // ── 负维数 ⇒ XF_BAD_PARAM（出参哨兵逐位不变）──
    {
        double y[kN];
        for (int64_t i = 0; i < kN; ++i) {
            y[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Axpy(-1, kAlpha, kX, y), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(y, kN));

        double x[kN];
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Scal(-1, kScalAlpha, x), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(x, kN));

        double out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(-1, kX, kY0, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));

        out = kSentinel;
        XF_ASSERT_ST(XfDense_Nrm2(-1, kX, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));

        std::vector<double> a;
        MakeSym(3, 3, a);
        double yz[kN];
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Symv(-1, kAlpha, a.data(), 3, kX, kBeta, yz), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(yz, kN));

        XF_ASSERT_ST(XfDense_CheckSymmetry(-1, a.data(), 3, 0.0), XF_BAD_PARAM);
    }

    // ── NULL 指针 ⇒ XF_BAD_PARAM（出参哨兵逐位不变）──
    {
        double y[kN];
        for (int64_t i = 0; i < kN; ++i) {
            y[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Axpy(kN, kAlpha, nullptr, y), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(y, kN));

        for (int64_t i = 0; i < kN; ++i) {
            y[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Axpy(kN, kAlpha, kX, nullptr), XF_BAD_PARAM);

        double x[kN];
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Scal(kN, kScalAlpha, nullptr), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(x, kN));

        double out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(kN, nullptr, kY0, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));
        out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(kN, kX, nullptr, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));
        out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(kN, kX, kY0, nullptr), XF_BAD_PARAM);

        out = kSentinel;
        XF_ASSERT_ST(XfDense_Nrm2(kN, nullptr, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));
        out = kSentinel;
        XF_ASSERT_ST(XfDense_Nrm2(kN, kX, nullptr), XF_BAD_PARAM);

        std::vector<double> a;
        MakeSym(3, 3, a);
        double yz[kN];
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, nullptr, 3, kX, kBeta, yz), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(yz, kN));
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, a.data(), 3, nullptr, kBeta, yz), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(yz, kN));
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, a.data(), 3, kX, kBeta, nullptr), XF_BAD_PARAM);

        XF_ASSERT_ST(XfDense_CheckSymmetry(3, nullptr, 3, 0.0), XF_BAD_PARAM);
    }

    // ── 维数上界 INT32_MAX（D-10 裁定 54）：越界 ⇒ BAD_PARAM，不静默截断 ──
    {
        double y[kN];
        for (int64_t i = 0; i < kN; ++i) {
            y[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Axpy(tooBig, kAlpha, kX, y), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(y, kN));

        double x[kN];
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Scal(tooBig, kScalAlpha, x), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(x, kN));

        double out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(tooBig, kX, kY0, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));
        out = kSentinel;
        XF_ASSERT_ST(XfDense_Nrm2(tooBig, kX, &out), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));

        std::vector<double> a;
        MakeSym(3, 3, a);
        double yz[kN];
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Symv(tooBig, kAlpha, a.data(), 3, kX, kBeta, yz), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(yz, kN));
        XF_ASSERT_ST(XfDense_CheckSymmetry(tooBig, a.data(), 3, 0.0), XF_BAD_PARAM);
    }

    // ── `lda` 不足 ⇒ XF_BAD_PARAM（rev2 头注新增的可判负路径）──
    {
        std::vector<double> a;
        MakeSym(3, 3, a);
        double yz[kN];
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kSentinel;
        }
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, a.data(), 2, kX, kBeta, yz), XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(yz, kN));
        XF_ASSERT_ST(XfDense_CheckSymmetry(3, a.data(), 2, 0.0), XF_BAD_PARAM);
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, a.data(), -1, kX, kBeta, yz), XF_BAD_PARAM);
        XF_ASSERT_ST(XfDense_CheckSymmetry(3, a.data(), -1, 0.0), XF_BAD_PARAM);
    }
}

// ══ 9. 非有限输入 ⇒ XF_OVERFLOW（DC-09）══════════════════════════════════
void CaseOverflow()
{
    const double nan_v = std::numeric_limits<double>::quiet_NaN();
    const double inf_v = std::numeric_limits<double>::infinity();

    // Axpy：x 含 NaN / Inf
    {
        double x[kN];
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kX[i];
        }
        x[3] = nan_v;
        double y[kN];
        for (int64_t i = 0; i < kN; ++i) {
            y[i] = kY0[i];
        }
        XF_ASSERT_ST(XfDense_Axpy(kN, kAlpha, x, y), XF_OVERFLOW);

        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kX[i];
        }
        x[2] = inf_v;
        XF_ASSERT_ST(XfDense_Axpy(kN, kAlpha, x, y), XF_OVERFLOW);
    }

    // Scal：x 含 Inf（0·Inf = NaN ⇒ 结果非有限）
    {
        double x[kN];
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kX[i];
        }
        x[0] = inf_v;
        XF_ASSERT_ST(XfDense_Scal(kN, kScalAlpha, x), XF_OVERFLOW);
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kX[i];
        }
        x[0] = nan_v;
        XF_ASSERT_ST(XfDense_Scal(kN, kScalAlpha, x), XF_OVERFLOW);
    }

    // Dot / Nrm2：出参**不得**被写（判有限性在写标量之前）
    {
        double x[kN];
        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kX[i];
        }
        x[1] = nan_v;
        double out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(kN, x, kY0, &out), XF_OVERFLOW);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));

        out = kSentinel;
        XF_ASSERT_ST(XfDense_Nrm2(kN, x, &out), XF_OVERFLOW);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));

        for (int64_t i = 0; i < kN; ++i) {
            x[i] = kX[i];
        }
        x[1] = inf_v;
        out = kSentinel;
        XF_ASSERT_ST(XfDense_Dot(kN, x, kY0, &out), XF_OVERFLOW);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));
        out = kSentinel;
        XF_ASSERT_ST(XfDense_Nrm2(kN, x, &out), XF_OVERFLOW);
        XF_ASSERT_TRUE(BitEqual(out, kSentinel));
    }

    // Symv：矩阵含 NaN / Inf
    {
        std::vector<double> a;
        MakeSym(3, 3, a);
        a[4] = nan_v;
        double yz[kN];
        for (int64_t i = 0; i < kN; ++i) {
            yz[i] = kY0[i];
        }
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, a.data(), 3, kX, kBeta, yz), XF_OVERFLOW);

        MakeSym(3, 3, a);
        a[1] = inf_v;
        XF_ASSERT_ST(XfDense_Symv(3, kAlpha, a.data(), 3, kX, kBeta, yz), XF_OVERFLOW);
    }

    // CheckSymmetry：矩阵含 NaN / Inf
    {
        std::vector<double> a;
        MakeSym(3, 3, a);
        a[2] = nan_v;
        XF_ASSERT_ST(XfDense_CheckSymmetry(3, a.data(), 3, 0.0), XF_OVERFLOW);
        MakeSym(3, 3, a);
        a[2] = inf_v;
        XF_ASSERT_ST(XfDense_CheckSymmetry(3, a.data(), 3, 0.0), XF_OVERFLOW);
    }
}

// ══ 10. 确定性：同输入两次调用逐位相同（DC-11）════════════════════════════
void CaseDeterminism()
{
    double a1[kN];
    double a2[kN];
    for (int64_t i = 0; i < kN; ++i) {
        a1[i] = kY0[i];
        a2[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Axpy(kN, kAlpha, kX, a1));
    XF_ASSERT_OK(XfDense_Axpy(kN, kAlpha, kX, a2));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(a1[i], a2[i]));
    }

    double s1[kN];
    double s2[kN];
    for (int64_t i = 0; i < kN; ++i) {
        s1[i] = kX[i];
        s2[i] = kX[i];
    }
    XF_ASSERT_OK(XfDense_Scal(kN, kScalAlpha, s1));
    XF_ASSERT_OK(XfDense_Scal(kN, kScalAlpha, s2));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(s1[i], s2[i]));
    }

    double d1 = 0.0;
    double d2 = 0.0;
    XF_ASSERT_OK(XfDense_Dot(kN, kX, kY0, &d1));
    XF_ASSERT_OK(XfDense_Dot(kN, kX, kY0, &d2));
    XF_ASSERT_TRUE(BitEqual(d1, d2));

    double n1 = 0.0;
    double n2 = 0.0;
    XF_ASSERT_OK(XfDense_Nrm2(kN, kX, &n1));
    XF_ASSERT_OK(XfDense_Nrm2(kN, kX, &n2));
    XF_ASSERT_TRUE(BitEqual(n1, n2));

    std::vector<double> a;
    MakeSym(4, 4, a);
    double v1[kN];
    double v2[kN];
    for (int64_t i = 0; i < kN; ++i) {
        v1[i] = kY0[i];
        v2[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Symv(4, kAlpha, a.data(), 4, kX, kBeta, v1));
    XF_ASSERT_OK(XfDense_Symv(4, kAlpha, a.data(), 4, kX, kBeta, v2));
    for (int64_t i = 0; i < kN; ++i) {
        XF_ASSERT_TRUE(BitEqual(v1[i], v2[i]));
    }
}

// ══ 11. Symv：整填对称矩阵对账（DC-15）════════════════════════════════════
void CaseSymvBasic()
{
    const int64_t n = 4;
    const int64_t lda = 6;                 // 行距 > n：验证**按 lda 取步长**
    std::vector<double> a;
    MakeSym(n, lda, a);
    // 行距填充处投毒（若实现读了行距外的元素 ⇒ 结果必错）
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = n; j < lda; ++j) {
            a[static_cast<size_t>(i * lda + j)] = 1.0e+30;
        }
    }

    double y[kN];
    for (int64_t i = 0; i < kN; ++i) {
        y[i] = kY0[i];
    }
    XF_ASSERT_OK(XfDense_Symv(n, kAlpha, a.data(), lda, kX, kBeta, y));

    double yexp[kN];
    OracleSymv(n, kAlpha, a.data(), lda, kX, kBeta, kY0, yexp);
    double worst = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        // 内积 γ_{n+1} + α· 1 次 + β· 1 次 ⇒ γ_{n+2}（作用在量级之和上）
        const double sref = 0.0;
        (void)sref;
        const double mag = std::fabs(kAlpha * yexp[i]) + std::fabs(kBeta * kY0[i]);
        const double tol = Gamma(n + 2) * mag;
        XF_ASSERT_NEAR(y[i], yexp[i], tol);
        const double d = std::fabs(y[i] - yexp[i]);
        if (d > worst) {
            worst = d;
        }
    }
    std::printf("  [DC-15] symv 逐元素最大偏差 = %.3e\n", worst);
}

// ══ 12. Symv：**不做**对称性自动检查（DC-41 / 裁定 43、46）════════════════
void CaseSymvNoAutoCheck()
{
    // 故意**非对称**的 2×2：喂进去**不得**报 XF_LINALG_SHAPE
    const double a[4] = {1.0, 2.0, 3.0, 4.0};   // [[1,2],[3,4]]：a01 != a10
    const double x[2] = {1.0, -1.0};
    double y[2] = {0.5, -0.5};
    XF_ASSERT_OK(XfDense_Symv(2, 1.0, a, 2, x, 0.0, y));
    // 结果由**全矩阵**决定：y = A·x（读全矩阵 ⇒ 上三角也进结果）
    const double yexp[2] = {1.0 * 1.0 + 2.0 * (-1.0), 3.0 * 1.0 + 4.0 * (-1.0)};
    XF_ASSERT_NEAR(y[0], yexp[0], Gamma(4) * (std::fabs(yexp[0]) + 1.0));
    XF_ASSERT_NEAR(y[1], yexp[1], Gamma(4) * (std::fabs(yexp[1]) + 1.0));
}

// ══ 13. CheckSymmetry：全局相对判据（DC-51~DC-57）════════════════════════
void CaseCheckSymmetry()
{
    // 前置：默认容差常量必须恰为 2⁻²⁶（边界用例的前提）
    XF_ASSERT_TRUE(kTolDefault == std::ldexp(1.0, -26));
    XF_ASSERT_TRUE(kTolDefault == static_cast<double>(XF_MATH_NOISE_FLOOR));

    // ── DC-51：精确对称 ⇒ XF_OK ──
    {
        std::vector<double> a;
        MakeSym(4, 4, a);
        XF_ASSERT_OK(XfDense_CheckSymmetry(4, a.data(), 4, 0.0));
        XF_ASSERT_OK(XfDense_CheckSymmetry(4, a.data(), 4, XF_MATH_NOISE_FLOOR));
    }

    // ── DC-52：非对称 ⇒ XF_LINALG_SHAPE（**不是** ILL_COND）──
    {
        const double a[4] = {1.0, 0.5, 0.0, 1.0};   // 全局相对 = 0.5 > tol
        XF_ASSERT_ST(XfDense_CheckSymmetry(2, a, 2, 0.0), XF_LINALG_SHAPE);
    }

    // ── DC-53：标度陷阱 ⇒ 必须用**全局相对**（逐元素相对会假报）──
    {
        const double tiny = std::ldexp(1.0, -60);
        const double a[4] = {1.0, tiny, 0.0, 1.0};
        // 全局相对 = 2⁻⁶⁰ ≈ 8.67e-19 ≤ 2⁻²⁶ ⇒ 判对称
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a, 2, 0.0));
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a, 2, XF_MATH_NOISE_FLOOR));
    }

    // ── DC-54：`tol > 0` 有效；`tol <= 0` 取默认（**不**报 BAD_PARAM）──
    {
        std::vector<double> a;
        MakeSym(4, 4, a);
        XF_ASSERT_OK(XfDense_CheckSymmetry(4, a.data(), 4, 0.0));
        XF_ASSERT_OK(XfDense_CheckSymmetry(4, a.data(), 4, -1.0));
        XF_ASSERT_OK(XfDense_CheckSymmetry(4, a.data(), 4, -1.0e-30));
        // tol 非有限 ⇒ 非法（tol 非法 ⇒ BAD_PARAM）
        XF_ASSERT_ST(XfDense_CheckSymmetry(4, a.data(), 4,
                                           std::numeric_limits<double>::quiet_NaN()),
                     XF_BAD_PARAM);
        XF_ASSERT_ST(XfDense_CheckSymmetry(4, a.data(), 4,
                                           std::numeric_limits<double>::infinity()),
                     XF_BAD_PARAM);
    }

    // ── DC-55：容差边界（全局相对恰等于 tol ⇒ **通过**，判据取 ≤）──
    {
        const double c26 = std::ldexp(1.0, -26);
        const double c27 = std::ldexp(1.0, -27);
        const double c25 = std::ldexp(1.0, -25);
        const double a26[4] = {1.0, c26, 0.0, 1.0};
        const double a27[4] = {1.0, c27, 0.0, 1.0};
        const double a25[4] = {1.0, c25, 0.0, 1.0};
        // 相对量 = c（‖A‖max = 1）
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a26, 2, c26));    // 恰 = tol ⇒ 过
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a26, 2, 0.0));    // 默认 = 2⁻²⁶ ⇒ 过
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a27, 2, 0.0));    // 2⁻²⁷ ≤ 2⁻²⁶ ⇒ 过
        XF_ASSERT_ST(XfDense_CheckSymmetry(2, a25, 2, 0.0), XF_LINALG_SHAPE);  // 2⁻²⁵ > 2⁻²⁶
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a25, 2, c25));    // 恰 = tol(2⁻²⁵) ⇒ 过
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a27, 2, c26 / 2.0));  // 恰 = tol(2⁻²⁷) ⇒ 过
        XF_ASSERT_ST(XfDense_CheckSymmetry(2, a27, 2, c27 / 2.0), XF_LINALG_SHAPE);  // 2⁻²⁷ > 2⁻²⁸
        XF_ASSERT_ST(XfDense_CheckSymmetry(2, a26, 2, c26 / 2.0), XF_LINALG_SHAPE);  // 2⁻²⁶ > 2⁻²⁷
    }

    // ── DC-56：只填下三角（上三角留 0）⇒ **必报** SHAPE（契约要求）──
    {
        const double a[4] = {1.0, 0.0, 2.0, 3.0};
        XF_ASSERT_ST(XfDense_CheckSymmetry(2, a, 2, 0.0), XF_LINALG_SHAPE);
    }

    // ── 裁定 52：全零矩阵（‖A‖max == 0）⇒ XF_OK（**不得**算成 0/0 = NaN）──
    {
        const double a[4] = {0.0, 0.0, 0.0, 0.0};
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a, 2, 0.0));
        XF_ASSERT_OK(XfDense_CheckSymmetry(2, a, 2, 1.0e-30));
        const double z1[1] = {0.0};
        XF_ASSERT_OK(XfDense_CheckSymmetry(1, z1, 1, 0.0));
    }

    // ── 全零矩阵 + **不对称毒值 padding**（lda = 5）⇒ 仍 XF_OK（不得读 padding）──
    {
        double a[15] = {0.0};
        for (int64_t i = 0; i < 3; ++i) {
            for (int64_t j = 3; j < 5; ++j) {
                a[static_cast<size_t>(i * 5 + j)] = 1.0e+06 + 7.0 * static_cast<double>(i) +
                                                   3.0 * static_cast<double>(j);
            }
        }
        XF_ASSERT_OK(XfDense_CheckSymmetry(3, a, 5, 0.0));
    }

    // ── 极端标度：全局相对量仍**不随元素量级漂移** ──
    {
        // diag(1e-300) ⇒ 对称 ⇒ 全局相对 = 0 ⇒ XF_OK
        const double tiny = 1.0e-300;
        const double d[9] = {tiny, 0.0, 0.0, 0.0, tiny, 0.0, 0.0, 0.0, tiny};
        XF_ASSERT_OK(XfDense_CheckSymmetry(3, d, 3, 0.0));
        // [[1e-300,0,0],[0,1e-300,1e-300],[0,0,1e-300]] ⇒ 全局相对 = 1.0 精确 ⇒ SHAPE
        const double f[9] = {tiny, 0.0, 0.0, 0.0, tiny, tiny, 0.0, 0.0, tiny};
        XF_ASSERT_ST(XfDense_CheckSymmetry(3, f, 3, 0.0), XF_LINALG_SHAPE);
    }

    // ── 行距 > n：行距外的元素**不得**被读（投毒后判定不变）──
    {
        const int64_t n = 2;
        const int64_t lda = 4;
        double a[8] = {1.0, 0.25, 0.0, 0.0, 0.25, 1.0, 0.0, 0.0};
        a[2] = 1.0e+30;        // 第 0 行的行距填充位（投毒）
        a[3] = -1.0e+30;
        a[6] = 1.0e+30;        // 第 1 行的行距填充位（投毒）
        a[7] = -1.0e+30;
        XF_ASSERT_OK(XfDense_CheckSymmetry(n, a, lda, 0.0));
    }

    // ── 零阶矩阵：平凡对称 ──
    {
        const double a[1] = {1.0};
        XF_ASSERT_OK(XfDense_CheckSymmetry(0, a, 1, 0.0));
    }
}

}  // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 稠密族（BLAS-1 / Symv / 对称性诊断）对账 ==\n");
    CaseAxpyBasics();
    CaseAxpyAlias();
    CaseScalBasics();
    CaseDotBasic();
    CaseNrm2Basic();
    CaseZeroDim();
    CaseAlphaZero();
    CaseNegativeParams();
    CaseOverflow();
    CaseDeterminism();
    CaseSymvBasic();
    CaseSymvNoAutoCheck();
    CaseCheckSymmetry();
    XfTest::Report("LinalgDenseBlas");
    return XfTest::FailCount();
}
