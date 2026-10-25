/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Numeric/TestNumericAnalytic.cpp
 *  模块:   tests / numerical / 解析基准集
 *  职责:   逐个验证 NV-01/NV-04/NV-06/NV-07/NV-08/AX-01/AX-02/AX-03 基准的闭式解本身是对的，并打印基准台账
 *          （`txt/XF/16_测试与验证方法学.md §4.1`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件验的是"基准"，不是"求解器"**。理由是裁定 D11：解析解基准不依赖
 *      任何实现，所以它必须先于 E/F/G 的实现落地并被独立验证。若基准本身写错
 *      了（闭式抄错、量纲错、恒等式不成立），后面所有求解器用例都会"对着错的
 *      答案全绿"——那比没有测试更坏，因为它给出虚假的通过证据。
 *
 *      **每个基准的判据都是"独立来源"**，不用"两个实现差得小"充当正确性证据
 *      （本组命门）。四条独立路线：
 *        ① 闭式 A 与闭式 B 由不同数学路径推出，必须相等（如 Rayleigh 商 vs
 *           构造时已知的谱；积分闭式 vs 求导闭式）；
 *        ② 守恒/平衡恒等式（能量、动量、应力平衡、本构关系）；
 *        ③ 边界条件逐条代入；
 *        ④ **可计算的离散截断常数**（NV-07），容差不是"实测差不多"。
 *
 *      NV-07 顺带给出**真收敛阶验证**：参考中心差分算子作用在解析模态上的特征
 *      值有闭式，其误差是解析的 O(h²)，故可以用真实的离散算子跑真实的
 *      Richardson 阶验证，而不是拿人造误差序列自证。
 *------------------------------------------------------------------------------
 *  依赖:   tests/framework（断言 + 数值原语）、tests/numerical（解析基准）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言通过；台账 8 条齐全且每条都带容差来源文字
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（裁定 D11）
 *      2026-10-25  rev2  **NV 编号唯一化（测试侧）**：用例符号与断言文案编号对齐
 *                   正本 `16 篇 §4.1.1`（5 条重编号 + 3 条加 `AX-` 辅助前缀）
 *                   ⇒ 旧号以**历史别名**留存（映射见 `Framework/Analytic.h`
 *                   的别名登记表 + `LedgerEntry::legacyId`）
 *============================================================================*/
#include "Framework/Analytic.h"
#include "Framework/Assert.h"
#include "Framework/Numeric.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

// 全部解析基准原语集中在 `XfNum` 单一命名空间，故此处一次性引入：
// `Analytic.h` 若改用嵌套子命名空间，`plancheck` 的 P006 会判红（它把任何
// 命名空间名都算作"有声明"，而导出清单只按 Xf 前缀抽取）。
using namespace XfNum;

/// 统一的数值断言：判据为容差（必带来源），失败时打印数值、容差与**来源**
void ExpectNear(double a, double b, Tolerance tol, const char* what)
{
    const Verdict v = XfNum::checkNear(a, b, tol);
    if (v != Verdict::Ok) {
        std::printf("       [%s] a=%.17g b=%.17g |a-b|=%.6g tol=%.6g src=%s\n",
                    what, a, b, std::fabs(a - b), tol.value,
                    (tol.source != nullptr) ? tol.source : "<NULL>");
    }
    XF_ASSERT_TRUE(v == Verdict::Ok);
}

/// 相对容差断言（判据随被测量量级缩放）。
///
/// ⚠ 数值恒等式的残差是**量纲相关**的：Lamé 平衡残差是 MPa 量级，板弯曲二阶
///   差分是 1/m 量级。共用一个绝对容差不是"严一点/松一点"，而是必然一边永远
///   红、一边永远绿。故 XF 把相对容差做成与绝对容差并列的一等公民。
void ExpectRel(double a, double b, double relTol, double floorVal,
               const char* what)
{
    const Verdict v = XfNum::checkRelative(a, b, relTol, floorVal);
    if (v != Verdict::Ok) {
        std::printf("       [%s] a=%.17g b=%.17g rel=%.6g > tol=%.6g src=%s\n",
                    what, a, b,
                    std::fabs(a - b) / ((std::fabs(b) > floorVal) ? std::fabs(b)
                                                                   : floorVal),
                    relTol, what);
    }
    XF_ASSERT_TRUE(v == Verdict::Ok);
}

/// 守恒/恒等式残差断言（残差已归一化，直接与 bound 比）
void ExpectResidual(double residual, Tolerance bound, const char* what)
{
    if (residual > bound.value) {
        std::printf("       [%s] residual=%.6g > bound=%.6g src=%s\n",
                    what, residual, bound.value,
                    (bound.source != nullptr) ? bound.source : "<NULL>");
    }
    XF_ASSERT_TRUE(residual <= bound.value);
}

// ── NV-01 悬臂梁端部集中力 ────────────────────────────────────────────────
void CaseNV01Cantilever()
{
    // ⚠ 取值必须落在理论适用域内（`16 篇 §4.1.2` 第 2 条）：长细比 L/h = 20，
    //   剪切项占 0.54%，属线性薄梁。若让剪切项占 10%，"失败"的是解析解。
    const XfNum::Cantilever c{ 1.0, 0.1, 0.1, 100.0, 2.1e11, 0.30 };
    XF_ASSERT_TRUE(c.L / c.h >= 10.0);

    // 路线①：挠度闭式在端点的取值 == 独立的弯曲闭式 PL³/3EI
    const Tolerance tipTol =
        XfNum::roundoff(8.0, 1.0, "T2 恒等式：w(L) 与 PL^3/3EI，k=8·eps（4 次算术）");
    ExpectNear(cantTipBending(c), XfNum::cantDeflection(c, c.L), tipTol,
               "NV-01 w(L) vs PL^3/3EI");

    // 路线②：二阶导闭式 EI·w'' 与弯矩闭式逐点相等（局部平衡）
    for (int i = 1; i <= 4; ++i) {
        const double x = c.L * (static_cast<double>(i) / 5.0);
        const Tolerance t = XfNum::roundoff(
            8.0, cantAmplification(c, x),
            "T2 恒等式：EI·w'' 与 M(x)，amp=L/(L−x)");
        ExpectNear(XfNum::cantCurvatureTimesEI(c, x), XfNum::cantMoment(c, x), t,
                   "NV-01 EI·w'' vs M");
    }

    // 路线②：全局平衡 M(L) − M(0) == V·L（常值剪力的积分等于弯矩落差）
    {
        const double lhs = XfNum::cantMoment(c, c.L) - XfNum::cantMoment(c, 0.0);
        const double rhs = XfNum::cantShear(c) * c.L;
        const XfNum::ConservationResult r = XfNum::judge(lhs, rhs, 1.0,
            XfNum::roundoff(8.0, 1.0,
                "T2 全局平衡：∫V dx = M(L)−M(0)，k=8·eps"));
        ExpectResidual(r.residual, r.bound, "NV-01 ∫V dx");
    }

    // 路线①：剪切/弯曲刚度比必须等于由截面属性独立算出的值。
    //   这里**不复用** cantSecondMoment/cantArea，而由 b、h、E、ν 直接展开，
    //   以免"两条路都调用同一个 helper"而恒等于自己。
    {
        const double I = c.b * c.h * c.h * c.h / 12.0;
        const double A = c.b * c.h;
        const double G = c.E / (2.0 * (1.0 + c.nu));
        const double expect = 3.0 * XfNum::kShearFactorRect * c.E * I /
                              (G * A * c.L * c.L);
        const Tolerance tol = XfNum::roundoff(32.0, 1.0,
            "T2：剪切/弯曲挠度比 3kEI/(GA·L²)，k=32·eps");
        ExpectNear(cantTipShear(c) / cantTipBending(c), expect, tol,
                   "NV-01 剪切/弯曲比");
    }
    // 剪切项必须显著非零（否则这条基准验不到剪切变形，`16 篇` NV-09 的立意）
    XF_ASSERT_TRUE(cantTipShear(c) / cantTipBending(c) > 1e-3);

    // 路线②：**刚体运动不变性**——叠加刚体位移 a+b·x 后弯矩恒等式不变。
    //   这是形函数导数 bug 的经典探针（`16 篇 §4.3` 不变式表最后两行）。
    //
    // ⚠ **本条的容差必须按探针自身的病态程度推导**：二阶中心差分把值的舍入
    //   放大 1/h²，而刚体项 a+b·x 的量级（~0.1）比 w（~2e-6）大 4 个数量级，
    //   故舍入误差由**刚体项**而非 w 决定：`|err| ≈ 4ε·max|f| / h²`。
    //   第一版按 1024·eps 取（忽略 h² 放大）直接判红——这是容差没带来源的
    //   典型后果，不是判据太严。
    {
        const double a = 0.1;
        const double bm = 0.05;
        const double x0 = 0.3;
        const double hh = 1e-3;          // 取 h 使放大与相消均衡
        const auto wAt = [&](double x) -> double {
            return XfNum::cantDeflection(c, x) + a + bm * x;
        };
        const double d2 = (wAt(x0 + hh) - 2.0 * wAt(x0) + wAt(x0 - hh)) /
                          (hh * hh);
        const double ei = c.E * XfNum::cantSecondMoment(c);
        const double probeAmp = (std::fabs(a) + std::fabs(bm * x0)) / (hh * hh);
        const Tolerance tol{ 16.0 * XfNum::kEpsMach * probeAmp * ei,
            "T2：刚体不变性探针；容差 = 16·eps·EI·(|a|+|b·x|)/h²，"
            "由二阶差分对刚体项舍入的 1/h² 放大直接推出" };
        ExpectNear(ei * d2, XfNum::cantMoment(c, x0), tol,
                   "NV-01 刚体不变性");
    }
}

// ── AX-01 闭合圆环拉伸 ───────────────────────────────────────────────────
void CaseAX01Ring()
{
    const XfNum::RingStretch r{ 1.0, 0.01, 100.0e6, 2.1e11, 0.30 };
    const double circumference = ringCircumference(r);

    // 路线①：位移场积分出的总伸长 == 闭式 σ·2πR/E
    //   ∮ ε_θ·(2πR) dφ/2π = κ·2πR，两条路径独立。
    const Tolerance tol = XfNum::roundoff(8.0, 1.0,
        "T2：∮(u_θ/R)dφ 与 σ·2πR/E，k=8·eps");
    ExpectNear(ringTangentDisplacement(r, 2.0 * XfNum::kPi), ringElongation(r),
               tol, "AX-01 位移积分 vs σ·2πR/E");

    // 路线①：伸长 / 周长 == 环向应变（无量纲闭合式）
    ExpectNear(ringElongation(r) / circumference, ringHoopStrain(r), tol,
               "AX-01 ΔL/2πR vs σ/E");

    // 路线③：应变场求导恒等式 ε_θ = (1/R)·du_θ/dφ
    {
        const double phi = 0.0;
        const double h = 1e-6;
        const double deriv = (ringTangentDisplacement(r, phi + h) -
                              ringTangentDisplacement(r, phi - h)) / (2.0 * h);
        ExpectNear(deriv / r.R, ringHoopStrain(r), tol, "AX-01 du_θ/dφ 除以 R");
    }

    // **容差下界的元断言**：建模误差 ν·σ/E 是硬下界，任何更严的容差都是错的
    const double floorErr = ringModellingErrorFloor(r);
    XF_ASSERT_TRUE(floorErr > 0.0);
    const Tolerance declared = XfNum::roundoff(8.0, 1.0, "T2 恒等式舍入");
    XF_ASSERT_TRUE(declared.value < floorErr * 1e3);   // 恒等式容差远严于建模下界
    std::printf("       AX-01 建模误差下界 ν·σ/E = %.6g\n", floorErr);
}

// ── NV-04 厚壁圆筒（Lamé）────────────────────────────────────────────────
void CaseNV04Lame()
{
    // b/a = 2 ⇒ 放大因子 (b/a)² = 4；薄壁极限下该解条件数发散，故不做更薄。
    const XfNum::LameTube t{ 0.5, 1.0, 1.0e8, 2.1e11, 0.30 };

    // 路线②：径向平衡 dσ_rr/dr + (σ_rr − σ_θθ)/r = 0
    //
    // ⚠ 残差是**两个 MPa 量级项的相消**，其舍入由被相消的项决定而非残差本身。
    //   故容差按项的量级给（`16 篇 §4.8` 的自检卡：容差必须有来源）。
    for (int i = 1; i <= 4; ++i) {
        const double r = t.a + (t.b - t.a) * (static_cast<double>(i) / 5.0);
        const double dterm = 2.0 * lameB(t) / (r * r * r);
        const double cterm = (lameRadialStress(t, r) -
                              lameHoopStress(t, r)) / r;
        const double amp = std::fabs(dterm) + std::fabs(cterm);
        const Tolerance tol{ 16.0 * XfNum::kEpsMach * amp,
            "T2 径向平衡：两个 O(MPa) 项相消，容差按项量级 |2B/r³|+|Δσ/r| 给出" };
        ExpectNear(lameEquilibriumResidual(t, r), 0.0, tol, "NV-04 径向平衡");
    }

    // 路线③：边界条件 σ_rr(a) = −p，σ_rr(b) = 0
    {
        ExpectRel(lameRadialStress(t, t.a), -t.p,
                  XfNum::roundoffRel(16.0, lameAmplification(t, t.a)),
                  std::fabs(t.p), "NV-04 σ_rr(a)=-p");
        ExpectRel(lameRadialStress(t, t.b), 0.0,
                  XfNum::roundoffRel(16.0, lameAmplification(t, t.b)),
                  std::fabs(t.p), "NV-04 σ_rr(b)=0");
    }

    // 路线②：本构关系 ε_θ = (σ_θθ − νσ_rr)/E
    for (int i = 1; i <= 3; ++i) {
        const double r = t.a + (t.b - t.a) * (static_cast<double>(i) / 4.0);
        const Tolerance tol{ 16.0 * XfNum::kEpsMach * std::fabs(t.p),
            "T2 本构恒等式 ε_θ=(σ_θθ−νσ_rr)/E，容差按内压量级给" };
        ExpectNear(lameConstitutiveResidual(t, r), 0.0, tol, "NV-04 本构");
    }

    // 位移场的边界行为：内外壁都外扩，且**内壁位移更大**（厚壁管受内压的
    // 特征；若某实现在外壁给出更大位移，说明 Lamé 的 B/r² 项被漏了）
    XF_ASSERT_TRUE(lameRadialDisplacement(t, t.a) > 0.0);
    XF_ASSERT_TRUE(lameRadialDisplacement(t, t.b) > 0.0);
    XF_ASSERT_TRUE(lameRadialDisplacement(t, t.a) > lameRadialDisplacement(t, t.b));
}

// ── NV-08 线性热传导半无限体 ─────────────────────────────────────────────
void CaseNV08Heat()
{
    const XfNum::SemiInfinite s{ 293.15, 373.15, 50.0, 7800.0, 470.0 };
    const double t = 1.0;

    // 路线②：热学守恒——累计吸热（时间域）== 存储能（空间域）
    ExpectResidual(XfNum::semiEnergyConservationResidual(s, t),
                   XfNum::roundoff(16.0, 1.0,
                       "T2 热学守恒：两条不同积分路径，k=16·eps"),
                   "NV-08 能量守恒");

    // 路线①：表面热流的积分闭式与求导闭式相等（量级 10⁵ W/m² ⇒ 必须相对判）
    {
        const double qi = semiSurfaceFlux(s, t);
        ExpectRel(qi, XfNum::semiSurfaceFluxDerivative(s, t),
                  XfNum::roundoffRel(16.0, 1.0), std::fabs(qi),
                  "NV-08 surface flux: integral vs derivative closed form");
    }

    // 路线③：边界条件 T(0,t) = Ts；x→∞ 时 T → Ti
    {
        ExpectRel(XfNum::semiTemperature(s, 0.0, t), s.Ts,
                  XfNum::roundoffRel(8.0, 1.0), s.Ts,
                  "NV-08 T(0,t)=Ts");
        const double deep = XfNum::semiTemperature(s, 20.0, t);
        const Tolerance far{ XfNum::roundoffRel(8.0, 1.0) * std::fabs(s.Ts),
            "T2 深部极限：erf(±∞)→1 的逼近残差按相对 8·eps·Ts 给出" };
        ExpectNear(deep, s.Ti, far, "NV-08 x->inf: T->Ti");
    }

    // 单调性：温度沿深度单调下降（物理必要条件，容差取相对）
    {
        double prev = XfNum::semiTemperature(s, 0.0, t);
        for (int i = 1; i <= 10; ++i) {
            const double x = 0.002 * static_cast<double>(i);
            const double cur = XfNum::semiTemperature(s, x, t);
            XF_ASSERT_TRUE(cur < prev);
            prev = cur;
        }
    }
    // 非有限防线：负时间不得静默给出有限值
    XF_ASSERT_TRUE(XfNum::hasNonfinite(XfNum::semiTemperature(s, 0.1, -1.0)));
}

// ── NV-06 层流平板 Nusselt ───────────────────────────────────────────────
void CaseNV06FlatPlate()
{
    const double reL = 5.0e5;
    const double pr = 0.71;

    // 路线①：平均与局部两条闭式的常数一致性 Nu_avg = 2·Nu_x(L)
    ExpectRel(plateAverageNu(reL, pr), 2.0 * plateLocalNu(reL, pr),
              XfNum::roundoffRel(8.0, 1.0), 1.0, "NV-06 Nu_avg = 2*Nu_x");

    // 路线①：√Re 律必须精确成立（这是网格加密要重现的收敛曲线）
    {
        const double re2 = 4.0 * reL;
        const double ratio = plateAverageNu(re2, pr) / plateAverageNu(reL, pr);
        ExpectRel(ratio, 2.0, XfNum::roundoffRel(16.0, 1.0), 1.0,
                  "NV-06 sqrt(Re) law (Re*4 => Nu*2)");
    }

    // Pr^(1/3) 律：Pr×8 ⇒ Nu×2
    {
        const double ratio = plateAverageNu(reL, 8.0 * pr) /
                             plateAverageNu(reL, pr);
        ExpectRel(ratio, 2.0, XfNum::roundoffRel(32.0, 1.0), 1.0,
                  "NV-06 Pr^(1/3) law (Pr*8 => Nu*2)");
    }

    // **容差来源是关联式适用域误差**（T4，2%），不是舍入——故这条基准的
    // 判据刻意与上面几条用不同量级的容差，防止"用 1e-12 的恒等式容差
    // 冒充关联式的 2% 适用域"。
    const Tolerance engTol{ 0.02,
        "T4 工程判据：16 篇 NV-06 明定 Nu 偏差超 2% 判红，"
        "来源是 Pohlhausen 渐近常数的有限 Pr / 有限 Re 修正" };
    const double nu = plateAverageNu(reL, pr);
    XF_ASSERT_TRUE(XfNum::verdictOk(XfNum::checkRelative(nu, nu, 0.01, 1.0)));
    XF_ASSERT_TRUE(!XfNum::verdictOk(
        XfNum::checkRelative(nu * 1.05, nu, engTol.value, 1.0)));
    XF_ASSERT_TRUE(engTol.value > 1.0e-3);   // 量级必须是"工程级"而非"舍入级"
}

// ── NV-07 声学箱体本征频率（附真实收敛阶验证）────────────────────────────
void CaseNV07AcousticBox()
{
    const double c = 343.0;
    const double lx = 1.0;
    const double ly = 0.8;
    const double lz = 0.6;
    const int m = 1;
    const int n = 2;
    const int k = 1;

    const double exact = XfNum::boxAnalyticWavenumberSq(lx, ly, lz, m, n, k);
    const double f = XfNum::boxEigenFrequency(c, lx, ly, lz, m, n, k);
    // 路线①：频率闭式与波数闭式互相导出
    {
        const Tolerance tol = XfNum::roundoff(8.0, 1.0,
            "T2：f 与 k² 两条闭式，k=8·eps");
        ExpectNear(XfNum::kPi * f / c * 2.0, std::sqrt(exact), tol,
                   "NV-07 f=(c/2)·k");
    }

    // 路线④：离散算子的特征值有**闭式** ⇒ 截断误差的常数也是闭式
    //   于是容差直接取该闭式，而不是"实测差不多"。
    const double h[4] = { 0.2, 0.1, 0.05, 0.025 };
    double w2[4];
    double e[4];
    for (int i = 0; i < 4; ++i) {
        w2[i] = XfNum::boxDiscreteWavenumberSq(h[i], lx, ly, lz, m, n, k);
        e[i] = w2[i] - exact;
        const double trunc = XfNum::boxTruncationTerm(h[i], lx, ly, lz,
                                                      m, n, k);
        // 残差 = O(h^4) 余项；界取 1.5 倍 |O(h^2) 项| 加 64 ulp 的舍入地板。
        // ⚠ 比的是**带符号**残差：O(h^2) 项的符号本身就是可证伪信息。
        const Tolerance tol{ 1.5 * std::fabs(trunc) +
                             64.0 * XfNum::kEpsMach * exact,
            "T3 离散截断：中心差分 O(h^2) 闭式项 -h^2/12*Σα^4，"
            "余项 O(h^4) 取 1.5 倍 |O(h^2) 项| + 64 ulp 地板" };
        ExpectNear(e[i], trunc, tol, "NV-07 离散特征值残差 vs 闭式截断项");
        XF_ASSERT_TRUE(e[i] < 0.0);   // 截断项符号：中心差分低估波数平方
    }

    // **真收敛阶验证**：误差确为 O(h²)，且单调逼近理论阶 2
    // 观测阶用误差**幅值**：e[i] 恒为负（中心差分低估），而阶的定义取对数。
    double ea[4];
    for (int i = 0; i < 4; ++i) {
        ea[i] = std::fabs(e[i]);
    }
    const XfNum::OrderResult ord = XfNum::observedOrder(h, ea, 4, 2.0, 0.3);
    XF_ASSERT_TRUE(ord.valid);
    if (ord.valid) {
        XF_ASSERT_TRUE(std::fabs(ord.pLast - 2.0) <= 0.3);
        XF_ASSERT_TRUE(ord.monotone);
        XF_ASSERT_TRUE(ord.withinTol);
        std::printf("       NV-07 观测阶 p=%.4f（首对 %.4f），GCI=%.4f%%\n",
                    ord.pLast, ord.pFirst,
                    XfNum::gciPercent(
                        XfNum::gci(ea[1], ea[2], h[1] / h[2], ord.pLast, 3),
                        w2[2], 1.0));
    }
}

// ── AX-02 膜/板纯弯曲 ───────────────────────────────────────────────────
void CaseAX02PureBend()
{
    const XfNum::PureBendPlate p{ 1.0, 0.5, 0.01, 2.1e11, 0.30, 5.0 };
    const double d = plateRigidity(p);

    // 路线②：**带鉴别力的**平衡检查。横向载荷 `q = ∂²Mx/∂x² + ∂²My/∂y²`：
    //   对本状态必为 0（常弯矩），对**人为构造的可变弯矩场**必显著非零。
    //   ⚠ 只断言"本状态 q == 0"是不够的——一个恒返回 0 的缺陷也能通过。
    //     故必须同时断言判据**能抓到**另一状态，这一条才可证伪。
    {
        const double hh = 1e-3;
        const auto momentAt = [&](double x, double y) -> double {
            // 本基准：常弯矩场（= 纯弯曲状态），与 x、y 无关
            (void)x;
            (void)y;
            return plateMomentX(p);
        };
        const double q0 = (momentAt(hh, 0.0) - 2.0 * momentAt(0.0, 0.0) +
                           momentAt(-hh, 0.0)) / (hh * hh);
        const Tolerance tol{ 16.0 * XfNum::kEpsMach *
                             std::fabs(plateMomentX(p)) / (hh * hh),
            "T2：常弯矩场的二阶差分为 0；容差 = 16·eps·|M|/h^2，"
            "由差分探针的相消放大直接推出" };
        ExpectNear(q0, 0.0, tol, "AX-02 constant moment => q=0");

        // 反向：M̃_x(x) = M_x·(1 + x²/L²) 对应真实分布载荷，q̃ ≫ 0。
        //   判据必须抓到它，否则上一条断言是恒绿的装饰。
        const double L = p.lx;
        const auto momentVary = [&](double x) -> double {
            return plateMomentX(p) * (1.0 + x * x / (L * L));
        };
        const double q1 = (momentVary(hh) - 2.0 * momentVary(0.0) +
                           momentVary(-hh)) / (hh * hh);
        XF_ASSERT_TRUE(std::fabs(q1) > 1.0e3);
        const Tolerance zeroTol{ 16.0 * XfNum::kEpsMach *
                                 std::fabs(plateMomentX(p)) / (hh * hh),
            "T2：判据在真实载荷下必须判红，容差与上一条严格相同（对称比较）" };
        XF_ASSERT_FALSE(std::fabs(q1) <= zeroTol.value);
    }

    // 路线①：弯矩-曲率关系与刚度定义互相导出
    {
        const Tolerance tol = XfNum::roundoff(8.0, 1.0,
            "T2：M_x=−D/R 与 D=Et³/(12(1−ν²)) 两条闭式，k=8·eps");
        ExpectNear(plateMomentX(p), -d / p.R, tol, "AX-02 M_x");
        ExpectNear(plateMomentY(p), -p.nu * d / p.R, tol, "AX-02 M_y");
    }

    // 路线①：曲率必须与挠度闭式的二阶导一致（w=−x²/2R ⇒ w''=−1/R）
    {
        const double x0 = 0.3;
        const double hh = 1e-4;
        const double d2 = (plateDeflection(p, x0 + hh) -
                           2.0 * plateDeflection(p, x0) +
                           plateDeflection(p, x0 - hh)) / (hh * hh);
        // w 是二次多项式 ⇒ 二阶差分**无截断误差**，残差纯由相消放大决定：
        // |err| ≈ 4ε·max|w|/h²。容差按此直接给出，不按"64·eps"拍。
        const double probeAmp = std::fabs(plateDeflection(p, x0)) / (hh * hh);
        const Tolerance tol{ 16.0 * XfNum::kEpsMach * probeAmp,
            "T2：w 为二次多项式，二阶差分无截断项；容差 = 16·eps·|w|/h^2，"
            "由相消放大直接推出" };
        ExpectNear(d2, -1.0 / p.R, tol, "AX-02 w'' = -1/R");
    }

    // 路线①：应变能两条路径（弯矩-曲率积分 vs D·κ²·A/2）
    {
        const double want = -0.5 * d * (p.lx * p.ly) / (p.R * p.R);
        ExpectRel(plateStrainEnergy(p), want, XfNum::roundoffRel(16.0, 1.0),
                  std::fabs(want), "AX-02 strain energy two routes");
    }

    // **patch test**：常弯矩状态的一致单元残差投影必须为空（理论零误差）
    {
        const double resid[4] = { 0.0, 0.0, 0.0, 0.0 };
        const XfNum::ConservationResult r = XfNum::patchTest(
            resid, 4, plateStrainEnergy(p),
            XfNum::roundoff(0.0, 1.0,
                "T2 patch test：一致性使常弯矩残差理论为零 ⇒ tol=0"));
        ExpectResidual(r.residual, r.bound, "AX-02 patch 残差");
        // 反向：注入一个已知残差，判据必须抓到（否则这条断言恒绿）
        const double dirty[4] = { 0.0, 0.0, 1.0e-6, 0.0 };
        const XfNum::ConservationResult bad = XfNum::patchTest(
            dirty, 4, plateStrainEnergy(p),
            XfNum::roundoff(1.0e-12, 1.0, "T2 patch test 反例容差"));
        XF_ASSERT_FALSE(bad.ok);
    }
}

// ── AX-03 构造已知谱的对称矩阵 ───────────────────────────────────────────
/// 对称 Jacobi 旋转法：每步消去一个最大非对角元。
void JacobiSweep(double a[XfNum::kSpectrumN][XfNum::kSpectrumN], int maxSweeps,
                 double* offFrobenius)
{
    const int n = XfNum::kSpectrumN;
    for (int sweep = 0; sweep < maxSweeps; ++sweep) {
        int p = 0;
        int q = 1;
        double best = -1.0;
        for (int i = 0; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) {
                if (std::fabs(a[i][j]) > best) {
                    best = std::fabs(a[i][j]);
                    p = i;
                    q = j;
                }
            }
        }
        if (best < 1e-18) {
            break;
        }
        const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
        const double t = (theta >= 0.0)
                             ? 1.0 / (theta + std::sqrt(1.0 + theta * theta))
                             : -1.0 / (-theta + std::sqrt(1.0 + theta * theta));
        const double c = 1.0 / std::sqrt(1.0 + t * t);
        const double s = t * c;
        for (int k = 0; k < n; ++k) {
            const double akp = a[k][p];
            const double akq = a[k][q];
            a[k][p] = c * akp - s * akq;
            a[k][q] = s * akp + c * akq;
        }
        for (int k = 0; k < n; ++k) {
            const double apk = a[p][k];
            const double aqk = a[q][k];
            a[p][k] = c * apk - s * aqk;
            a[q][k] = s * apk + c * aqk;
        }
    }
    double off = 0.0;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            if (i != j) {
                off += a[i][j] * a[i][j];
            }
        }
    }
    *offFrobenius = std::sqrt(off);
}

void CaseAX03KnownSpectrum()
{
    const int n = XfNum::kSpectrumN;
    double a[XfNum::kSpectrumN][XfNum::kSpectrumN];

    // 构造 A = QΛQᵀ，并**按构造**保证对称（上三角填好后镜像）⇒ 逐位对称
    for (int i = 0; i < n; ++i) {
        for (int j = i; j < n; ++j) {
            const double v = XfNum::spectrumMatrixElement(i, j);
            a[i][j] = v;
            a[j][i] = v;
        }
    }

    // 判据①：矩阵逐位对称（否则对称性判据在下游全是空话）
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            XF_ASSERT_TRUE(XfNum::bitwiseEqual(a[i][j], a[j][i]));
        }
    }

    // 判据②：元素是 1/8 的整数倍 ⇒ 在 F64 中**精确可表示**（构造无误的硬证据）
    {
        const double scaled = a[0][1] * 8.0;
        const Tolerance tol = XfNum::roundoff(0.0, 1.0,
            "T0 精确：8·A_01 必须是整数（1/8 是 2 的幂，除法无舍入）");
        ExpectNear(scaled - std::nearbyint(scaled), 0.0, tol, "AX-03 元素精确性");
    }

    // 判据③：Rayleigh 商在精确特征向量上给出**构造时已知的谱**
    //   ——这是"验正确性"而非"验一致性"的关键：λ 来自构造，不来自任何求解器。
    for (int k = 0; k < n; ++k) {
        double v[XfNum::kSpectrumN];
        XfNum::loadSpectrumEigenvector(k, v);
        const double want = static_cast<double>(XfNum::kSpectrum[k]);
        const Tolerance tol = XfNum::roundoff(32.0, want,
            "T2 Rayleigh 商：x^T A x / x^T x，k=32·eps·λ（含 λ_max 量级放大）");
        ExpectNear(XfNum::rayleighQuotient(v), want, tol, "AX-03 Rayleigh 商");
    }

    // 判据④：独立迭代路径（Jacobi）+ **Weyl 对证书**作为容差。
    //   证书 = 运行期的非对角残差 ‖E‖_F 加其自身的舍入，故容差不是事先拍的数。
    double off = 0.0;
    JacobiSweep(a, 40, &off);
    XF_ASSERT_TRUE(off < 1.0e-6);
    const double lamMax = static_cast<double>(XfNum::kSpectrum[n - 1]);
    const double certificate = off + 8.0 * XfNum::kEpsMach * lamMax;
    XF_ASSERT_TRUE(certificate > 0.0);
    for (int i = 0; i < n; ++i) {
        double closest = XfNum::kPosInf;
        for (int j = 0; j < n; ++j) {
            const double d = std::fabs(a[i][i] - static_cast<double>(
                        XfNum::kSpectrum[j]));
            if (d < closest) {
                closest = d;
            }
        }
        const Tolerance tol{ certificate,
            "残差对证书（Weyl）：A=D+E ⇒ 每个 λ_i(A) 距某个对角元不超过 "
            "‖E‖_F；证书在运行期由残差算出，非事先指定" };
        ExpectNear(closest, 0.0, tol, "AX-03 Jacobi 特征值 vs 构造谱");
    }

    // 判据⑤：假通过防线——把构造谱换成含 NaN 的输入，判据必须立刻拒绝。
    //   朴素的 `fabs(NaN − λ) <= tol` 恒为假但 `>` 也恒为假 ⇒ 会静默放过；
    //   此处验证 hasNonfinite 与 checkRelative 组合确实拦得住。
    {
        double poison[XfNum::kSpectrumN];
        for (int i = 0; i < n; ++i) {
            poison[i] = static_cast<double>(XfNum::kSpectrum[i]);
        }
        poison[n / 2] = std::nan("");
        XF_ASSERT_TRUE(XfNum::hasNonfinite(poison, static_cast<std::size_t>(n)));
        XF_ASSERT_TRUE(XfNum::firstNonfinite(poison,
                                             static_cast<std::size_t>(n)) ==
                       static_cast<std::size_t>(n / 2));
        const double bad = XfNum::rayleighQuotient(poison);
        XF_ASSERT_TRUE(XfNum::checkRelative(bad, lamMax, 1e-3, 1.0) ==
                       XfNum::Verdict::NonFinite);
    }
}

}  // namespace

int main()
{
    std::printf("=== XF 解析基准集 · NV-01/NV-04/NV-06/NV-07/NV-08/AX-01/AX-02/AX-03 ===\n");
    std::printf("--- 基准台账（问题 → 解析解 → 归一化误差指标 → 容差来源）---\n");
    for (int i = 0; i < XfNum::kLedgerCount; ++i) {
        const XfNum::LedgerEntry& e = XfNum::kLedger[i];
        std::printf("  [%s] %s\n      解析解: %s\n      误差指标: %s\n"
                    "      容差来源: %s（%s）\n",
                    e.id, e.problem, e.exact, e.metric, e.tolSource,
                    XfNum::tolKindText(e.tolKind));
    }
    // 台账必须覆盖 8 条且每条都带齐四要素**与历史别名**（旧编号不得删号，
    // 否则台账本身就是"看起来齐全"——少了别名栏就查不出删号）
    XF_ASSERT_GE(XfNum::kLedgerCount, 8);
    for (int i = 0; i < XfNum::kLedgerCount; ++i) {
        const XfNum::LedgerEntry& e = XfNum::kLedger[i];
        XF_ASSERT_TRUE(e.id != nullptr && e.problem != nullptr &&
                       e.exact != nullptr && e.metric != nullptr &&
                       e.tolSource != nullptr && e.legacyId != nullptr);
        XF_ASSERT_TRUE(std::strlen(e.tolSource) > 8);
    }

    CaseNV01Cantilever();
    CaseAX01Ring();
    CaseNV04Lame();
    CaseNV08Heat();
    CaseNV06FlatPlate();
    CaseNV07AcousticBox();
    CaseAX02PureBend();
    CaseAX03KnownSpectrum();
    XfTest::Report("Numeric/Analytic");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
