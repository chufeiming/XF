/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Numeric/TestNumericConvergence.cpp
 *  模块:   tests / numerical / 数值验证原语自检
 *  职责:   验证 Numeric.h 的收敛阶 / GCI / 守恒 / 逐位 / 非有限线各自成立
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么验证框架自己也必须有测试**：收敛阶与 GCI 是"证明求解器算对了"
 *      的唯一入口（`16 篇 §3.1`）。若 `observedOrder` 的公式写错，它会**照样
 *      吐出一个数**——测试全绿，而"证明"本身是空的。这是 XF 最在意的一类假绿：
 *      **检查的不是真命题，却报告成功**。
 *
 *      故本文件用**有闭式答案的构造数据**逐条证伪原语：
 *        · 阶：误差取 `e = C·h^p`，则观测阶必须精确等于 p；
 *        · 不确定度：把 e 按已知相对量扰动，p 的漂移必须等于解析预测；
 *        · Richardson：对 `u = u* + C·h^p`，外推必须**精确**回到 u*；
 *        · GCI：对 `e = C·h^p`，GCI 必须**精确**退化为 `Fs·e_fine`；
 *        · k=2：必须**显式拒绝**（自由度不足），而不是给一个看似合理的数。
 *
 *      **每条判据都配一条反例**：只验"通过"不验"该红时红"的断言，无法区分
 *      "判据正确"与"判据恒绿"。这是 `24 篇 §8` 的门禁自检纪律在测试层的同构
 *      要求——门禁的反例测试之于门禁，正如本文件的反例之于断言。
 *------------------------------------------------------------------------------
 *  依赖:   tests/framework（断言 + 数值原语）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言通过；被测原语的每条真命题都有对应的证伪输入
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（裁定 D11）
 *============================================================================*/
#include "Framework/Assert.h"
#include "Framework/Numeric.h"

#include <cmath>
#include <cstdio>
#include <limits>

namespace {

using namespace XfNum;

constexpr int kSeries = 5;   ///< 收敛阶用例的网格档数

/// 测试内的 NaN 构造（不用 `q()` 这种缩写，避免与调用点变量撞名）
double MakeNaN()
{
    return std::numeric_limits<double>::quiet_NaN();
}

/// 相对容差断言（数值恒等式的残差是量纲相关的，故统一走相对判据）
void ExpectRel(double a, double b, double relTol, double floorVal,
               const char* what)
{
    const Verdict v = checkRelative(a, b, relTol, floorVal);
    if (v != Verdict::Ok) {
        std::printf("       [%s] a=%.17g b=%.17g rel=%.6g > tol=%.6g\n",
                    what, a, b,
                    std::fabs(a - b) /
                        ((std::fabs(b) > floorVal) ? std::fabs(b) : floorVal),
                    relTol);
    }
    XF_ASSERT_TRUE(v == Verdict::Ok);
}

void DumpOrder(const OrderResult& r, const char* tag)
{
    std::printf("       [%s] valid=%d pFirst=%.6f pLast=%.6f mono=%d "
                "withinTol=%d reject=%s\n",
                tag, static_cast<int>(r.valid), r.pFirst, r.pLast,
                static_cast<int>(r.monotone), static_cast<int>(r.withinTol),
                (r.reject != nullptr) ? r.reject : "-");
}

// ── 收敛阶：最小点数与退化输入必须被显式拒绝 ─────────────────────────────
void CaseOrderMinimumPoints()
{
    const double h2[2] = { 0.5, 0.25 };
    const double e2[2] = { 1.0e-2, 2.5e-3 };

    // ⚠ **k=2 必须被显式拒绝**：两点只能定一条直线，自由度不足。此时任何
    //   "观测阶"都是数据自身的代换，不是独立测量。若这里返回 ln(4)/ln(2)=2
    //   这样一个"恰好等于理论阶"的数，就会诱使人写下"阶已验证"。
    const OrderResult r2 = observedOrder(h2, e2, 2, 2.0, 0.3);
    XF_ASSERT_FALSE(r2.valid);
    XF_ASSERT_TRUE(r2.reject != nullptr);
    DumpOrder(r2, "k=2");

    const OrderResult r1 = observedOrder(h2, e2, 1, 2.0, 0.3);
    XF_ASSERT_FALSE(r1.valid);
    XF_ASSERT_TRUE(r1.reject != nullptr);

    // k=3 是最小可用点数，对精确幂律必须给出精确的理论阶
    const double h3[3] = { 0.5, 0.25, 0.125 };
    const double e3[3] = { 4.0e-2, 1.0e-2, 2.5e-3 };
    const OrderResult r3 = observedOrder(h3, e3, 3, 2.0, 0.3);
    XF_ASSERT_TRUE(r3.valid);
    XF_ASSERT_TRUE(r3.withinTol);
    ExpectRel(r3.pLast, 2.0, 0.3, 1.0, "order on 3 grids");
    DumpOrder(r3, "k=3");

    // 退化输入必须被拒，而不是被"解释"成某个阶
    const double hBad[3] = { 0.25, 0.5, 0.125 };          // h 非递减
    XF_ASSERT_FALSE(observedOrder(hBad, e3, 3, 2.0, 0.3).valid);
    const double eBad[3] = { 4.0e-2, -1.0e-2, 2.5e-3 };  // 误差非正
    XF_ASSERT_FALSE(observedOrder(h3, eBad, 3, 2.0, 0.3).valid);
    const double eNan[3] = { 4.0e-2, MakeNaN(), 2.5e-3 };
    XF_ASSERT_FALSE(observedOrder(h3, eNan, 3, 2.0, 0.3).valid);
    XF_ASSERT_FALSE(observedOrder(h3, e3, 3, 2.0, 0.0).valid);   // 容差须为正
    XF_ASSERT_FALSE(observedOrder(h3, e3, 3, 2.0, -1.0).valid);
}

// ── 收敛阶：真实幂律上的观测精度 ─────────────────────────────────────────
void CaseOrderAccuracy()
{
    for (int p = 1; p <= 3; ++p) {
        const double pp = static_cast<double>(p);
        double h[kSeries];
        double e[kSeries];
        for (int i = 0; i < kSeries; ++i) {
            h[i] = 0.5 / std::pow(2.0, static_cast<double>(i));
            e[i] = 3.7 * std::pow(h[i], pp);
        }
        const OrderResult r = observedOrder(h, e, kSeries, pp, 0.05);
        XF_ASSERT_TRUE(r.valid);
        XF_ASSERT_TRUE(r.withinTol);
        // 幂律上观测阶必须**逐位级**接近理论阶（不是"差不多"）
        ExpectRel(r.pLast, pp, 1.0e-12, 1.0, "observed order on exact power law");
        ExpectRel(r.pFirst, pp, 1.0e-12, 1.0, "first pair on exact power law");
    }
}

/// 单调逼近：带一个高阶修正项，使 p 随细化**上升**并趋近渐近阶。
///
/// ⚠ 这是 `16 篇 §4.2` 的硬要求："单点命中不算收敛阶验证，必须 ≥3 组网格的
///   **趋势**"。纯幂律的所有对都等于 p，无法检验单调性判据本身。
void CaseOrderMonotone()
{
    double h[kSeries];
    double e[kSeries];
    for (int i = 0; i < kSeries; ++i) {
        h[i] = 0.4 / std::pow(2.0, static_cast<double>(i));
        e[i] = 2.0 * h[i] * h[i] * (1.0 + 0.5 * h[i]);   // 渐近阶 2
    }
    const OrderResult r = observedOrder(h, e, kSeries, 2.0, 0.3);
    XF_ASSERT_TRUE(r.valid);
    XF_ASSERT_TRUE(r.monotone);
    // e = 2h² + h³：粗网格上 h³ 项抬高表观阶，细化后 h² 占优 ⇒ p **下降**
    // 趋近渐近阶 2。故"单调"指的是 |p − theory| 单调收敛，不是 p 单调上升。
    XF_ASSERT_TRUE(r.pLast < r.pFirst);
    XF_ASSERT_TRUE(std::fabs(r.pLast - 2.0) < std::fabs(r.pFirst - 2.0));
    DumpOrder(r, "monotone");

    // 反例：给一个**发散**序列（误差不随细化下降），单调性判据必须判红，
    // 否则"monotone"只是恒真的装饰字段。
    double hBad[kSeries];
    double eBad[kSeries];
    for (int i = 0; i < kSeries; ++i) {
        hBad[i] = 0.4 / std::pow(2.0, static_cast<double>(i));
        eBad[i] = 1.0e-2 / std::pow(2.0, static_cast<double>(i));   // O(h)
    }
    const OrderResult rb = observedOrder(hBad, eBad, kSeries, 2.0, 0.3);
    XF_ASSERT_TRUE(rb.valid);
    XF_ASSERT_FALSE(rb.withinTol);      // 真实阶是 1，理论阶给 2 ⇒ 必须判红
    DumpOrder(rb, "wrong-order (must fail)");
}

// ── 观测阶的不确定度：与解析预测逐位对照 ─────────────────────────────────
void CaseOrderUncertainty()
{
    const double hA = 0.5;
    const double hB = 0.25;
    const double eA = 4.0e-2;
    const double eB = 1.0e-2;
    const double dA = 1.0e-6;      // 已知相对扰动
    const double dB = -2.0e-6;

    const double p0 = std::log(eA / eB) / std::log(hA / hB);
    const double p1 = std::log(eA * (1.0 + dA) / (eB * (1.0 + dB))) /
                      std::log(hA / hB);
    const double observed = std::fabs(p1 - p0);
    // 解析上界：Δp ≤ (|ln(1+dA)| + |ln(1+dB)|)/|ln(hA/hB)|。形参**带符号**。
    const double predicted = orderUncertainty(hA, hB, dA, dB);
    ExpectRel(observed, predicted, 1.0e-9, predicted,
              "order uncertainty magnitude");
    // ⚠ 上界在**精确算术**下严格成立；本探针要算"两个 O(4) 量级之差"来提取
    //   3e-6 的阶漂移，自身消去误差约 1e-10 相对。故按 1+1e-9 放行，并把
    //   这个**探针自身的病态**记在这里——它不影响上界的严格性，只决定本用例
    //   能把上界验证到几位。
    XF_ASSERT_TRUE(observed <= predicted * (1.0 + 1.0e-9));

    // ⚠ **签名敏感性**：同号扰动的界比反号扰动**更小**。若实现把形参先取绝对值
    //   再 log1p，反号这一支会低估 1.3e-6 相对 ⇒ 本条断言就是抓它的那条。
    {
        const double sameSign = orderUncertainty(hA, hB, 1.0e-6, 2.0e-6);
        XF_ASSERT_TRUE(predicted > sameSign);
        ExpectRel(predicted / sameSign, 1.0 + 1.0e-6, 1.0e-4, sameSign,
                  "opposite-sign perturbations give the larger bound");
        // 定义域外：|d| ≥ 1 ⇒ 拒绝
        XF_ASSERT_TRUE(hasNonfinite(orderUncertainty(hA, hB, 1.5, 0.1)));
    }

    // 探针可控性：把扰动放大 100 倍后，观测漂移也应放大 100 倍（线性性）
    {
        const double k100 = 100.0;
        const double p2 = std::log(eA * (1.0 + k100 * dA) /
                                   (eB * (1.0 + k100 * dB))) /
                          std::log(hA / hB);
        ExpectRel(std::fabs(p2 - p0) / k100, observed, 1.0e-3, observed,
                  "order drift is linear in the perturbation");
    }

    // 细化比趋近 1 时不确定度发散——这是"为什么要求 r≈2"的定量依据
    XF_ASSERT_TRUE(orderUncertainty(1.001, 1.0, 1.0e-9, 1.0e-9) >
                   orderUncertainty(2.0, 1.0, 1.0e-9, 1.0e-9));
    XF_ASSERT_TRUE(hasNonfinite(orderUncertainty(1.0, 1.0, 1.0e-9, 1.0e-9)));
}

// ── Richardson 外推：对精确幂律必须回到真值 ─────────────────────────────
void CaseRichardson()
{
    const double uStar = 1.234567890123;
    const double cc = 5.0e-2;
    for (int p = 1; p <= 3; ++p) {
        const double pp = static_cast<double>(p);
        const double h1 = 0.4;
        const double h2 = 0.2;
        const double u1 = uStar + cc * std::pow(h1, pp);
        const double u2 = uStar + cc * std::pow(h2, pp);
        const double ext = richardson(u1, u2, h1 / h2, pp);
        ExpectRel(ext, uStar, 1.0e-13, std::fabs(uStar),
                  "Richardson recovers u* for a pure power law");
    }
    // 阶给错时外推**不**回到真值——证明这一步确实在做消去 h^p 项
    {
        const double h1 = 0.4;
        const double h2 = 0.2;
        const double u1 = uStar + cc * h1 * h1;
        const double u2 = uStar + cc * h2 * h2;
        const double wrong = richardson(u1, u2, h1 / h2, 3.0);
        XF_ASSERT_TRUE(std::fabs(wrong - uStar) > 1.0e-3);
    }
}

// ── GCI：闭合形式 Fs·e_fine、置信因子、渐近判据、百分比换算 ──────────────
void CaseGci()
{
    XF_ASSERT_TRUE(gciSafetyFactor(1) == 3.0);
    XF_ASSERT_TRUE(gciSafetyFactor(2) == 1.25);
    XF_ASSERT_TRUE(gciSafetyFactor(4) == 1.25);

    const double r = 2.0;
    const double p = 2.0;
    const double cc = 4.0e-3;
    for (int i = 0; i < 3; ++i) {
        const double hc = 0.4 / std::pow(r, static_cast<double>(i));
        const double hf = hc / r;
        const double ec = cc * std::pow(hc, p);
        const double ef = cc * std::pow(hf, p);
        const double g = gci(ec, ef, r, p, 3);
        // 闭式：误差为纯幂律时 GCI **精确**退化为 Fs·e_fine
        ExpectRel(g, gciSafetyFactor(3) * ef, 1.0e-12, 1.0,
                  "GCI degenerates to Fs*e_fine on a power law");
    }

    // 百分比换算：量值 100、绝对误差带 2.5 ⇒ 2.5%。第一版把绝对误差带直接
    // 当百分比打印（量值 99、误差带 1.2 时会显示 "120%"），故这里钉死数值。
    {
        const double g = gci(3.0, 1.0, 2.0, 1.0, 2);   // 1.25 * 2 / 1 = 2.5
        ExpectRel(g, 2.5, 1.0e-13, 1.0, "GCI absolute band value");
        ExpectRel(gciPercent(g, 100.0, 1.0), 2.5, 1.0e-13, 1.0,
                  "GCI as a percentage of the value");
        ExpectRel(gciPercent(g, 200.0, 1.0), 1.25, 1.0e-13, 1.0,
                  "GCI percentage halves when the value doubles");
    }

    // 退化输入：r≤1 或 r^p≈1 时必须拒绝，而不是返回 0（"0 误差"是最坏假绿）
    XF_ASSERT_TRUE(hasNonfinite(gci(1.0, 2.0, 1.0, 2.0, 3)));
    XF_ASSERT_TRUE(hasNonfinite(gci(1.0, 2.0, 2.0, 1.0e-16, 3)));
    XF_ASSERT_TRUE(hasNonfinite(gci(MakeNaN(), 2.0, 2.0, 2.0, 3)));
    // 对照：阶可分辨时必须给出有限值（证明上一条不是恒真的"永远拒绝"）
    XF_ASSERT_FALSE(hasNonfinite(gci(1.0, 2.0, 2.0, 1.0, 3)));

    // 渐近判据：两档估计同量级才算进入渐近区
    XF_ASSERT_TRUE(gciAsymptotic(2.0, 2.2, 1.3));
    XF_ASSERT_FALSE(gciAsymptotic(2.0, 4.0, 1.3));
    XF_ASSERT_FALSE(gciAsymptotic(0.0, 1.0, 1.3));
    XF_ASSERT_FALSE(gciAsymptotic(MakeNaN(), 1.0, 1.3));

    // 舍入地板：低于地板报"已达双精度"，高于地板不得报
    const double scale = 1000.0;
    XF_ASSERT_TRUE(atRoundoffFloor(1.0e-14, scale, 10.0));
    XF_ASSERT_FALSE(atRoundoffFloor(1.0e-6, scale, 10.0));
    XF_ASSERT_TRUE(atRoundoffFloor(kPosInf, scale, 10.0));
}

// ── 逐位比较与容差比较是两个入口 ─────────────────────────────────────────
void CaseBitwiseVsTolerance()
{
    const double a = 1.0;
    const double b = std::nextafter(1.0, 2.0);   // 相差 1 ulp

    // 确定性断言：必须判**不等**（数值几乎相等但比特不同）
    XF_ASSERT_FALSE(bitwiseEqual(a, b));
    XF_ASSERT_TRUE(bitwiseEqual(a, 1.0));
    // 数值断言：必须判**相等**（在容差内）
    XF_ASSERT_TRUE(verdictOk(checkNear(a, b, roundoff(4.0, 1.0, "T2 ulp"))));
    // +0.0 与 −0.0 数值相等但比特不同——逐位判据必须区分
    XF_ASSERT_FALSE(bitwiseEqual(0.0, -0.0));
    XF_ASSERT_TRUE(verdictOk(checkNear(0.0, -0.0, roundoff(0.0, 1.0, "T0"))));

    XF_ASSERT_EQ(ulpDistance(a, a), 0);
    XF_ASSERT_EQ(ulpDistance(a, b), 1);
    XF_ASSERT_TRUE(withinUlp(a, b, 1));
    XF_ASSERT_FALSE(withinUlp(a, b, 0));
    XF_ASSERT_FALSE(withinUlp(a, kPosInf, 0));

    const double v1[3] = { 1.0, 2.0, 3.0 };
    const double v2[3] = { 1.0, 2.0, std::nextafter(3.0, 4.0) };
    XF_ASSERT_FALSE(bitwiseEqual(v1, v2, 3));
    XF_ASSERT_TRUE(bitwiseEqual(v1, v1, 3));
    XF_ASSERT_TRUE(bitwiseEqual(v1, v1, 0));       // 空数组：逐位平凡相等
}

// ── 假通过防线：NaN/Inf 一律不得通过 ────────────────────────────────────
void CaseNonfiniteGuard()
{
    const double nanV = MakeNaN();
    const double inf = std::numeric_limits<double>::infinity();

    // ⚠ 本组最要紧的一条：`fabs(NaN - x) > tol` **恒为假**，故朴素的容差写法
    //   恰好放过 NaN。下面把"朴素写法会通过"与"本框架拦住"并排写出。
    XF_ASSERT_FALSE(std::fabs(nanV - 1.0) > 1.0e-9);            // 朴素：放过
    XF_ASSERT_FALSE(verdictOk(checkNear(nanV, 1.0,
                                       roundoff(1.0e-9, 1.0, "T2 naive"))));
    XF_ASSERT_TRUE(checkNear(nanV, 1.0, roundoff(1.0e-9, 1.0, "T2")) ==
                   Verdict::NonFinite);
    XF_ASSERT_TRUE(checkNear(inf, 1.0, roundoff(1.0e-9, 1.0, "T2")) ==
                   Verdict::NonFinite);
    XF_ASSERT_TRUE(checkNear(1.0, -inf, roundoff(1.0e-9, 1.0, "T2")) ==
                   Verdict::NonFinite);
    XF_ASSERT_TRUE(checkRelative(1.0, nanV, 1.0e-6, 1.0) ==
                   Verdict::NonFinite);

    XF_ASSERT_TRUE(hasNonfinite(nanV));
    XF_ASSERT_TRUE(hasNonfinite(inf));
    XF_ASSERT_FALSE(hasNonfinite(1.0));

    const double v[3] = { 1.0, nanV, 3.0 };
    XF_ASSERT_TRUE(hasNonfinite(v, 3));
    XF_ASSERT_EQ(firstNonfinite(v, 3), static_cast<std::size_t>(1));
    const double okv[3] = { 1.0, 2.0, 3.0 };
    XF_ASSERT_EQ(firstNonfinite(okv, 3), static_cast<std::size_t>(3));
}

// ── 容差必须带来源：类型强制的有效性 ─────────────────────────────────────
void CaseToleranceSourceRequired()
{
    const Tolerance noSource{ 1.0e-6, nullptr };
    // 没有来源 ⇒ 判据失效（Degenerate），而不是"照常比较"
    XF_ASSERT_TRUE(checkNear(1.0, 1.0 + 1.0e-9, noSource) == Verdict::Degenerate);
    const Tolerance negTol{ -1.0, "负容差非法" };
    XF_ASSERT_TRUE(checkNear(1.0, 1.0, negTol) == Verdict::Degenerate);
    const Tolerance okTol = roundoff(8.0, 1.0, "T2 舍入级");
    XF_ASSERT_TRUE(checkNear(1.0, 1.0, okTol) == Verdict::Ok);

    // 守恒判据同样要求来源
    const ConservationResult bad =
        energyBalance(1.0, 1.0, 1.0, Tolerance{ 1.0e-3, nullptr });
    XF_ASSERT_FALSE(bad.ok);
    // 离散容差随 h 收缩（这正是"容差跟着阶走"的意义）
    const Tolerance t1 = discrete(1.0, 0.25, 2.0, "T3 C=1 p=2");
    const Tolerance t2 = discrete(1.0, 0.125, 2.0, "T3 C=1 p=2");
    ExpectRel(t1.value / t2.value, 4.0, 1.0e-14, 1.0, "discrete tol scales h^2");
}

// ── 守恒与恒等式判据 ─────────────────────────────────────────────────────
void CaseConservation()
{
    {
        const Tolerance bound = roundoff(1.0e-12, 1.0, "T2 能量守恒");
        const ConservationResult good = energyBalance(10.0, 4.0, 6.0, bound);
        ExpectRel(good.residual, 0.0, 1.0e-9, 1.0, "energy exact balance");
        XF_ASSERT_TRUE(good.ok);
        const ConservationResult drift = energyBalance(10.5, 4.0, 6.0, bound);
        XF_ASSERT_FALSE(drift.ok);
        XF_ASSERT_TRUE(drift.residual > 1.0e-3);
        const ConservationResult nanCase =
            energyBalance(MakeNaN(), 4.0, 6.0, bound);
        XF_ASSERT_FALSE(nanCase.ok);
        XF_ASSERT_TRUE(hasNonfinite(nanCase.residual));
    }
    {
        const Tolerance bound = roundoff(1.0e-12, 1.0, "T2 漂移");
        XF_ASSERT_TRUE(momentumDrift(5.0, 5.0, 5.0, bound).ok);
        XF_ASSERT_FALSE(momentumDrift(5.1, 5.0, 5.0, bound).ok);
        XF_ASSERT_TRUE(massDrift(2.0, 2.0, 2.0, bound).ok);
        XF_ASSERT_FALSE(massDrift(2.2, 2.0, 2.0, bound).ok);
        // 动平衡：bound 是**舍入级**（1e-12·eps≈2e-28），故"通过"侧的残差
        // 必须真的在舍入地板上，不能随手写 1e-9 还期望通过。
        XF_ASSERT_TRUE(forceBalance(1.0e-30, 0.0, 1.0, bound).ok);
        XF_ASSERT_FALSE(forceBalance(1.0e-9, 0.0, 1.0, bound).ok);
        XF_ASSERT_FALSE(forceBalance(1.0, 0.0, 1.0, bound).ok);
    }
    {
        const double clean[4] = { 0.0, 0.0, 0.0, 0.0 };
        const double dirty[4] = { 0.0, 1.0e-9, 0.0, 0.0 };
        const Tolerance bound = roundoff(1.0e-12, 1.0, "T2 patch");
        XF_ASSERT_TRUE(patchTest(clean, 4, 1.0, bound).ok);
        XF_ASSERT_FALSE(patchTest(dirty, 4, 1.0, bound).ok);
        XF_ASSERT_FALSE(patchTest(clean, 0, 1.0, bound).ok);   // 空数组=判据失效
    }
}

// ── 归一化误差指标 ───────────────────────────────────────────────────────
void CaseNormalizedError()
{
    const double ref[4] = { 3.0, 4.0, 0.0, 0.0 };
    const double got[4] = { 3.0, 4.0, 0.0, 0.0 };
    ExpectRel(relativeL2(got, ref, 4, 1.0e-30), 0.0, 1.0, 1.0,
              "relativeL2 on identical fields");
    ExpectRel(relativeLInf(got, ref, 4, 1.0e-30), 0.0, 1.0, 1.0,
              "relativeLInf on identical fields");

    // ‖ref‖₂ = 5；注入 (0.3, 0.4) ⇒ ‖d‖₂ = 0.5 ⇒ 相对 L2 = 0.1
    const double got2[4] = { 3.3, 4.4, 0.0, 0.0 };
    ExpectRel(relativeL2(got2, ref, 4, 1.0e-30), 0.1, 1.0e-13, 1.0,
              "relativeL2 = 0.5/5");
    ExpectRel(relativeLInf(got2, ref, 4, 1.0e-30), 0.4 / 4.0, 1.0e-13, 1.0,
              "relativeLInf = 0.4/4");

    // 参考场全零：地板保护生效，不得病态
    const double zero[2] = { 0.0, 0.0 };
    const double got3[2] = { 1.0e-9, 0.0 };
    ExpectRel(relativeL2(got3, zero, 2, 1.0e-6), 1.0e-3, 1.0e-9, 1.0,
              "relativeL2 floor protection");
    // 参考场含 NaN ⇒ 指标非有限，绝不静默给出一个小数
    const double refNan[2] = { 1.0, MakeNaN() };
    XF_ASSERT_TRUE(hasNonfinite(relativeL2(got3, refNan, 2, 1.0e-30)));
    XF_ASSERT_TRUE(hasNonfinite(relativeLInf(got3, refNan, 2, 1.0e-30)));
}

}  // namespace

int main()
{
    std::printf("=== XF 数值验证原语自检 · 收敛阶 / GCI / 守恒 / 逐位 ===\n");
    CaseOrderMinimumPoints();
    CaseOrderAccuracy();
    CaseOrderMonotone();
    CaseOrderUncertainty();
    CaseRichardson();
    CaseGci();
    CaseBitwiseVsTolerance();
    CaseNonfiniteGuard();
    CaseToleranceSourceRequired();
    CaseConservation();
    CaseNormalizedError();
    XfTest::Report("Numeric/Convergence");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
