/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Numeric/Framework/Analytic.h
 *  模块:   tests / numerical / 解析基准集
 *  职责:   8 个解析基准的闭式解、守恒/平衡恒等式、归一化误差指标与容差来源
 *          （`txt/XF/16_测试与验证方法学.md §4.1`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **解析解基准不依赖任何实现**（裁定 D11）。这正是它必须先行落地的理由：
 *      E/F/G 三组实现完成后再补测试，判断"对不对"就只能靠"看起来合理"，而 CAE
 *      的结果错误恰恰以"看起来合理"的形式出现。本头只用标准库，不引用任何
 *      `src/` 符号——`16 篇 §3.6` 的"T1/T2 禁止引用内部符号"。
 *
 *      **容差必须写得出"凭什么"**（`16 篇 §3.5` 第 4 条）。本头每个基准的容差
 *      属于四类之一，且**每一类都能推出数字**：
 *        ① 恒等式在闭式上成立 ⇒ 容差 = k·ε·amp，`amp` 是条件数式放大因子，
 *           由基准自身的几何参数算出（如 Lamé 的 (b/a)²）；
 *        ② 离散算子的截断常数有闭式 ⇒ 容差直接取该闭式（如声学箱体的
 *           h²/12·Σα⁴），不是"跑出来差不多"；
 *        ③ 基准本身是**渐近关联式** ⇒ 容差 = 该关联式的适用域误差
 *           （平板层流的 2% 来自 Pr 有限性与有限 Re 的修正，见 16 篇 NV-06）；
 *        ④ 基准的**建模误差**给出容差下界 ⇒ 该量不可能被验证得更准
 *           （圆环拉伸的 ν·σ/E：二维实体解合法地比膜解多出泊松收缩）。
 *      裸 `1e-10` 一律不接受（这是 `16 篇 §3.1` 的硬要求，不是风格偏好）。
 *
 *      ⚠ **AX-03 是唯一能验"正确性"的特征值基准**：它构造**已知谱**的矩阵
 *      （Sylvester-Hadamard 正交阵 + 整数谱），元素是 1/8 的整数倍、在 F64 里
 *      **精确可表示**。拿它和"另一个特征值求解器"比只能验一致性；拿它和
 *      **构造时就知道的谱**比才是验正确性。配套 Jacobi 的误差界由 Weyl 不等式
 *      给出**可计算的对证书**，容差在运行期由残差算出而非事先拍数。
 *
 *      **AX-02 刻意不用查表得来的板弯曲解**（`16 篇 §4.1.2` 第 3 条禁转录二手
 *      数值）：改用**无手册常数的纯弯曲状态**（κ_x=1/R、κ_y=0），其弯矩-曲率
 *      关系是定义而非拟合，故可被独立复核。
 *      ⚠ **本文件为什么多一层 `Framework/`**：`lint.py` 的 L001 只放行固定前缀
 *      （`XF/`、`Framework/`、`Assert.h`、标准库头……），`Numeric/Analytic.h`
 *      不以任何放行前缀开头 ⇒ 判红。移回上一层会让 L001 变红。
 *------------------------------------------------------------------------------
 *  依赖:   tests/Framework/Numeric.h（容差类型）与标准头
 *  导出:   XfNum 命名空间的解析基准闭式解、恒等式与基准台账
 *  不变量: ①每个基准的容差都能从其参数推出，无裸字面量
 *          ②AX-03 的矩阵元素在 F64 中精确可表示且对称
 *          ③每条台账都带历史别名（旧编号留存，退役号不得删号）
 *  线程:   immutable（全部为无状态纯函数）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（裁定 D11：解析基准集先行）
 *      2026-10-25  rev2  **NV 编号唯一化（测试侧）**：台账编号与用例符号对齐
 *                   正本 `16 篇 §4.1.1`（5 条重编号 + 3 条加 `AX-` 辅助前缀）
 *                   ⇒ 旧号以**历史别名**留存（见台账前的别名登记表 +
 *                   `LedgerEntry::legacyId`），**不删号**
 *============================================================================*/
#ifndef XF_TESTS_NUMERIC_ANALYTIC_H
#define XF_TESTS_NUMERIC_ANALYTIC_H

#include "Framework/Numeric.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace XfNum {

// ═══════════════════════════════════════════════════════════════════════════
// NV-01  悬臂梁端部集中力（欧拉-伯努利 + 剪切）　（正本 NV-01：唯一同义项，编号不变）
// ═══════════════════════════════════════════════════════════════════════════
struct Cantilever {
    double L;    ///< 杆长 [m]
    double b;    ///< 截面宽 [m]
    double h;    ///< 截面高 [m]
    double P;    ///< 端部集中力 [N]
    double E;    ///< 弹性模量 [Pa]
    double nu;   ///< 泊松比 [-]
};

inline double cantSecondMoment(const Cantilever& c) { return c.b * c.h * c.h * c.h / 12.0; }
inline double cantArea(const Cantilever& c) { return c.b * c.h; }
inline double cantShearModulus(const Cantilever& c) { return c.E / (2.0 * (1.0 + c.nu)); }
/// 矩形截面的剪切因子 k = 5/6（Timoshenko）
inline constexpr double kShearFactorRect = 5.0 / 6.0;

/// 端部挠度·弯曲项 `P·L³/(3EI)`
inline double cantTipBending(const Cantilever& c)
{
    return c.P * c.L * c.L * c.L / (3.0 * c.E * cantSecondMoment(c));
}
/// 端部挠度·剪切项 `k·P·L/(G·A)`
inline double cantTipShear(const Cantilever& c)
{
    return kShearFactorRect * c.P * c.L /
           (cantShearModulus(c) * cantArea(c));
}
/// 端部挠度·Timoshenko 合项
inline double cantTipTimoshenko(const Cantilever& c)
{
    return cantTipBending(c) + cantTipShear(c);
}
/// 挠度曲线 `w(x) = P·x²·(3L − x)/(6EI)`
inline double cantDeflection(const Cantilever& c, double x)
{
    const double ei = c.E * cantSecondMoment(c);
    return c.P * x * x * (3.0 * c.L - x) / (6.0 * ei);
}
/// 弯矩 `M(x) = P·(L − x)`（x=0 固支端最大）
inline double cantMoment(const Cantilever& c, double x) { return c.P * (c.L - x); }
/// 剪力 `V(x) = −P`（常值）
inline double cantShear(const Cantilever& c) { return -c.P; }

/// 二阶导 `w''(x)·EI = P(L − x)`——由 w 闭式解析求导得到（与 `cantMoment` 独立）
inline double cantCurvatureTimesEI(const Cantilever& c, double x)
{
    return c.P * (c.L - x);
}

/// 恒等式放大因子：`w''` 的分子含 `(L−x)`，在 x→L 处相对放大 ~ L/(L−x)。
/// 容差由它算出，故在悬臂根部（x=0）处容差恰为舍入地板，不会被误放宽。
inline double cantAmplification(const Cantilever& c, double x)
{
    const double d = std::fabs(c.L - x);
    const double r = c.L / ((d > kFloorTiny) ? d : kFloorTiny);
    return (r > 1.0) ? r : 1.0;
}

// ═══════════════════════════════════════════════════════════════════════════
// AX-01  闭合圆环拉伸（膜解）
// ═══════════════════════════════════════════════════════════════════════════
struct RingStretch {
    double R;    ///< 半径 [m]
    double t;    ///< 壁厚 [m]
    double sig;  ///< 均匀环向应力 [Pa]
    double E;    ///< 弹性模量 [Pa]
    double nu;   ///< 泊松比 [-]
};

/// 环向应变（精确，无量纲）
inline double ringHoopStrain(const RingStretch& r) { return r.sig / r.E; }
/// 总伸长 `ΔL = σ·2πR/E`
inline double ringElongation(const RingStretch& r)
{
    return 2.0 * kPi * r.R * r.sig / r.E;
}
/// 圆周长 `2πR`
inline double ringCircumference(const RingStretch& r)
{
    return 2.0 * kPi * r.R;
}
/// 膜解给出的切向位移场 `u_θ(φ) = κ·R·φ`（去除刚体转动）
inline double ringTangentDisplacement(const RingStretch& r, double phi)
{
    return ringHoopStrain(r) * r.R * phi;
}

/// **建模误差下界**：膜解不含泊松径向收缩，故任何二维实体解相对本基准的
/// 合法偏差至少是 `ν·σ/E`。它给出容差**下界**——低于此值的断言是错的，
/// 因为它在要求被测方复现一个它按定义不该复现的量。
inline double ringModellingErrorFloor(const RingStretch& r)
{
    return r.nu * std::fabs(r.sig / r.E);
}

// ═══════════════════════════════════════════════════════════════════════════
// NV-04  厚壁圆筒轴对称拉伸（Lamé 解）
// ═══════════════════════════════════════════════════════════════════════════
struct LameTube {
    double a;    ///< 内半径 [m]
    double b;    ///< 外半径 [m]
    double p;    ///< 内压 [Pa]（外压取 0）
    double E;
    double nu;
};

inline double lameA(const LameTube& t) { return t.p * t.a * t.a / (t.b * t.b - t.a * t.a); }
inline double lameB(const LameTube& t)
{
    return t.p * t.a * t.a * t.b * t.b / (t.b * t.b - t.a * t.a);
}
/// 径向应力 `σ_rr = A − B/r²`
inline double lameRadialStress(const LameTube& t, double r)
{
    return lameA(t) - lameB(t) / (r * r);
}
/// 环向应力 `σ_θθ = A + B/r²`
inline double lameHoopStress(const LameTube& t, double r)
{
    return lameA(t) + lameB(t) / (r * r);
}
/// 轴向应力（平面应变，长圆筒）`σ_zz = ν(σ_rr + σ_θθ) = 2νA`
inline double lameAxialStress(const LameTube& t)
{
    return 2.0 * t.nu * lameA(t);
}
/// 径向位移 `u(r) = [(1−ν)A·r + (1+ν)B/r]/E`
inline double lameRadialDisplacement(const LameTube& t, double r)
{
    return ((1.0 - t.nu) * lameA(t) * r + (1.0 + t.nu) * lameB(t) / r) / t.E;
}
/// 平衡方程残差 `dσ_rr/dr + (σ_rr − σ_θθ)/r`（闭式解析导数，恒为 0）
inline double lameEquilibriumResidual(const LameTube& t, double r)
{
    const double dsigmaDr = 2.0 * lameB(t) / (r * r * r);
    const double diff = (lameRadialStress(t, r) - lameHoopStress(t, r)) / r;
    return dsigmaDr + diff;
}
/// 本构恒等式残差 `ε_θ − (σ_θθ − ν·σ_rr)/E`，`ε_θ = u/r`
inline double lameConstitutiveResidual(const LameTube& t, double r)
{
    const double epsTheta = lameRadialDisplacement(t, r) / r;
    const double epsFromStress = (lameHoopStress(t, r) -
                                  t.nu * lameRadialStress(t, r)) / t.E;
    return epsTheta - epsFromStress;
}
/// 放大因子：内壁处 `B/a² / A = (b/a)²`——薄壁极限下 Lamé 解条件数发散
inline double lameAmplification(const LameTube& t, double r)
{
    const double ratio = t.b / t.a;
    const double atR = (t.b * t.b) / (r * r);
    const double v = ratio * atR;
    return (v > 1.0) ? v : 1.0;
}

// ═══════════════════════════════════════════════════════════════════════════
// NV-08  线性热传导半无限体（一维瞬态）
// ═══════════════════════════════════════════════════════════════════════════
struct SemiInfinite {
    double Ti;   ///< 初温 [K]
    double Ts;   ///< 表面温度 [K]
    double lam;  ///< 导热系数 [W/(m·K)]
    double rho;  ///< 密度 [kg/m³]
    double cp;   ///< 比热 [J/(kg·K)]
};

inline double semiAlpha(const SemiInfinite& s) { return s.lam / (s.rho * s.cp); }
/// 温度场 `T = Ts − (Ts − Ti)·erf(x/(2√(αt)))`，`x` 自表面**向体内**为正。
///
/// ⚠ 写成 `Ti + (Ts−Ti)·erf(...)` 是错的——那样 x=0 处得 Ti、x→∞ 处得 Ts，
///   等于把半无限体放到了坐标的另一半去。故用 `Ts −` 形式，并显式标注坐标
///   方向：**基准的正确性必须从边界条件反查，不能凭"看着像"**。
inline double semiTemperature(const SemiInfinite& s, double x, double t)
{
    const double z = x / (2.0 * std::sqrt(semiAlpha(s) * t));
    return s.Ts - (s.Ts - s.Ti) * std::erf(z);
}
/// 热流密度 `q = −λ·dT/dx = λ(Ts−Ti)·exp(−x²/4αt)/√(παt)`
inline double semiFlux(const SemiInfinite& s, double x, double t)
{
    const double a = semiAlpha(s);
    const double z = x * x / (4.0 * a * t);
    return s.lam * (s.Ts - s.Ti) * std::exp(-z) / std::sqrt(kPi * a * t);
}
/// 表面热流 `q_s(t) = λ(Ts−Ti)/√(παt)`
inline double semiSurfaceFlux(const SemiInfinite& s, double t)
{
    return s.lam * (s.Ts - s.Ti) / std::sqrt(kPi * semiAlpha(s) * t);
}
/// 单位面积累计吸热（**时间域**积分，∫₀^t q_s dτ）`= 2λ(Ts−Ti)·√(t/(πα))`
///
/// ⚠ 此式的 α 在**分母**上：q_s ∝ τ^{-1/2}/√α，积分后仍带 1/√α。
///   写成乘 α 会与 NV-08 的存储能恒等式差一个 α 因子——那正是"解析解抄错
///   一次、后面所有用例全错"的形态，故在此显式写出分母并由测试对账。
inline double semiAbsorbedEnergy(const SemiInfinite& s, double t)
{
    return 2.0 * s.lam * (s.Ts - s.Ti) * std::sqrt(t / (kPi * semiAlpha(s)));
}

/// 单位面积**存储能**（空间域积分）`∫₀^∞ ρc(T−Ti)dx = 2ρc(Ts−Ti)·√(αt/π)`
/// （用到 `∫₀^∞ erf(x/a)dx = a/√π` 的闭式，不做数值积分。）
inline double semiStoredEnergy(const SemiInfinite& s, double t)
{
    return 2.0 * s.rho * s.cp * (s.Ts - s.Ti) * std::sqrt(semiAlpha(s) * t / kPi);
}

/// 热学守恒恒等式残差：累计吸热 == 存储能（半无限体内无内热源 ⇒ 二者必等）。
///
/// 这是 NV-08 的**独立**判据——它不依赖任何被测离散，只依赖解本身的闭式，
/// 故可在 E/F/G 接线之前就判定该基准写对了没有。
inline double semiEnergyConservationResidual(const SemiInfinite& s, double t)
{
    const double scale = (std::fabs(semiAbsorbedEnergy(s, t)) > kFloorTiny)
                             ? std::fabs(semiAbsorbedEnergy(s, t)) : kFloorTiny;
    return std::fabs(semiStoredEnergy(s, t) - semiAbsorbedEnergy(s, t)) / scale;
}

/// 表面热流的两条独立闭式之差（应力恒等式的等价物）：
/// `q_s = −λ·dT/dx|_{x=0}`。`semiSurfaceFlux` 给的是积分闭式，这里给的是
/// 求导闭式，二者在代数上相等但走的是不同路径。
inline double semiSurfaceFluxDerivative(const SemiInfinite& s, double t)
{
    // T = Ts − (Ts−Ti)erf(z) ⇒ ∂T/∂x|_{x=0} = −(Ts−Ti)/√(παt)（温度自表面
    // 向体内下降，故导数为负）；热流 q_x = −λ·∂T/∂x 为正，指向 +x（体内）。
    const double dTdx0 = -(s.Ts - s.Ti) / std::sqrt(kPi * semiAlpha(s) * t);
    return -s.lam * dTdx0;
}

// ═══════════════════════════════════════════════════════════════════════════
// NV-06  层流平板 Nusselt 关联式
// ═══════════════════════════════════════════════════════════════════════════
/// 平均 Nusselt `Nu = 0.664·√Re·Pr^(1/3)`
inline double plateAverageNu(double reL, double pr)
{
    return 0.664 * std::sqrt(reL) * std::cbrt(pr);
}
/// 局部 Nusselt `Nu_x = 0.332·√Re_x·Pr^(1/3)`
inline double plateLocalNu(double rex, double pr)
{
    return 0.332 * std::sqrt(rex) * std::cbrt(pr);
}
/// 换热系数 `h = Nu·λ/L`
inline double plateH(double nu, double lam, double len) { return nu * lam / len; }

// ═══════════════════════════════════════════════════════════════════════════
// NV-07  刚性壁矩形声腔本征频率
// ═══════════════════════════════════════════════════════════════════════════
/// 解析本征频率 `f = (c/2)·√((m/Lx)²+(n/Ly)²+(k/Lz)²)`
inline double boxEigenFrequency(double c, double lx, double ly, double lz,
                                int m, int n, int k)
{
    const double a = static_cast<double>(m) / lx;
    const double b = static_cast<double>(n) / ly;
    const double d = static_cast<double>(k) / lz;
    return 0.5 * c * std::sqrt(a * a + b * b + d * d);
}

/// 解析波数平方 `k_e² = π²·[(m/Lx)²+(n/Ly)²+(k/Lz)²]`
inline double boxAnalyticWavenumberSq(double lx, double ly, double lz,
                                      int m, int n, int k)
{
    const double a = static_cast<double>(m) / lx;
    const double b = static_cast<double>(n) / ly;
    const double d = static_cast<double>(k) / lz;
    return kPi * kPi * (a * a + b * b + d * d);
}

/// **参考中心差分离散算子**在均匀网格上作用于该模态后的**精确**特征值：
/// `λ_h = −Σ 4/h²·sin²(n_i·π·h/(2L_i))`。
///
/// ⚠ 这不是近似——对三角函数，中心差分有闭式特征值。故它把"离散算子是否
///   正确"与"离散算子的截断误差有多大"**分成两个可分别验证的命题**。
inline double boxDiscreteWavenumberSq(double h, double lx, double ly, double lz,
                                      int m, int n, int k)
{
    double sum = 0.0;
    const double nn[3] = { static_cast<double>(m) * kPi / lx,
                           static_cast<double>(n) * kPi / ly,
                           static_cast<double>(k) * kPi / lz };
    for (int i = 0; i < 3; ++i) {
        const double s = std::sin(0.5 * nn[i] * h);
        sum += 4.0 * (s * s) / (h * h);
    }
    return sum;
}

/// 中心差分离散化的 **O(h²) 截断项（闭式、带符号）**：
/// `4/h²·sin²(αh/2) = α² − α⁴h²/12 + O(h⁴)` ⇒
/// `λ_h − λ_exact = −h²/12·Σ α_i⁴ + O(h⁴)`。
///
/// ⚠ **必须带符号**：符号本身是一条可证伪的信息。若把 O(h²) 项的符号写反，
///   用"绝对值比较"是抓不到的——两条曲线只差一个号，误差量级完全一样。故本
///   函数返回**带符号**的截断项，由用例直接比对有符号残差。
///
/// 这是 NV-07 容差的**来源**：不是"实测 1e-3"，而是离散化方案本身写死的常数。
inline double boxTruncationTerm(double h, double lx, double ly, double lz,
                                int m, int n, int k)
{
    const double a[3] = { static_cast<double>(m) * kPi / lx,
                          static_cast<double>(n) * kPi / ly,
                          static_cast<double>(k) * kPi / lz };
    double s4 = 0.0;
    for (int i = 0; i < 3; ++i) {
        s4 += a[i] * a[i] * a[i] * a[i];
    }
    return -h * h * s4 / 12.0;
}

// ═══════════════════════════════════════════════════════════════════════════
// AX-02  膜/板纯弯曲（无手册常数的状态）
// ═══════════════════════════════════════════════════════════════════════════
struct PureBendPlate {
    double lx;   ///< x 向长 [m]
    double ly;   ///< y 向宽 [m]
    double t;    ///< 厚度 [m]
    double E;
    double nu;
    double R;    ///< 柱面弯曲半径 [m]（κ_x = 1/R，κ_y = 0）
};

/// 弯曲刚度 `D = E·t³/(12(1−ν²))`
inline double plateRigidity(const PureBendPlate& p)
{
    return p.E * p.t * p.t * p.t / (12.0 * (1.0 - p.nu * p.nu));
}
/// 曲率 κ_x = 1/R，κ_y = 0
inline double plateCurvatureX(const PureBendPlate& p) { return 1.0 / p.R; }
inline double plateCurvatureY(const PureBendPlate&) { return 0.0; }
/// 弯矩 `M_x = −D(κ_x + νκ_y)`、`M_y = −D(νκ_x + κ_y)`
inline double plateMomentX(const PureBendPlate& p) { return -plateRigidity(p) / p.R; }
inline double plateMomentY(const PureBendPlate& p) { return -p.nu * plateRigidity(p) / p.R; }
/// 挠度 `w(x) = −x²/(2R)`
inline double plateDeflection(const PureBendPlate& p, double x)
{
    return -x * x / (2.0 * p.R);
}
/// 应变能 `U = ½(M_xκ_x + M_yκ_y)·A`
inline double plateStrainEnergy(const PureBendPlate& p)
{
    const double mx = plateMomentX(p);
    const double my = plateMomentY(p);
    return 0.5 * (mx * plateCurvatureX(p) + my * plateCurvatureY(p)) *
           (p.lx * p.ly);
}

// ═══════════════════════════════════════════════════════════════════════════
// AX-03  构造已知谱的对称矩阵（特征值基准）
// ═══════════════════════════════════════════════════════════════════════════
constexpr int kSpectrumN = 8;                  ///< 矩阵阶（H8 满秩）
constexpr int kSpectrum[kSpectrumN] = { 1, 2, 3, 5, 7, 11, 13, 17 };

/// 二进制位计数（不用 `<bit>`：L001 白名单不含该头，且手写更可控）
inline int popCount(int v)
{
    int n = 0;
    while (v != 0) {
        n += (v & 1);
        v >>= 1;
    }
    return n;
}

/// 正交阵 Q 的元素 `(i,k) = ±1/√8`（Sylvester-Hadamard H8 的自然列序）
inline double spectrumQ(int i, int k)
{
    const double s = (popCount(i & k) % 2 == 0) ? 1.0 : -1.0;
    return s / std::sqrt(8.0);
}

/// 矩阵元素 `A_ik = (1/8)·Σ_j λ_j·(−1)^{pop(i&j)+pop(k&j)}`。
///
/// ⚠ 因谱取整数、8 是 2 的幂，该值是**精确的二进制分数**，在 F64 中无误差。
///   这让"构造是否正确"本身也可被逐位验证，而不只靠特征值反推。
inline double spectrumMatrixElement(int i, int k)
{
    int sum = 0;
    for (int j = 0; j < kSpectrumN; ++j) {
        const int sign = ((popCount(i & j) + popCount(k & j)) % 2 == 0) ? 1 : -1;
        sum += sign * kSpectrum[j];
    }
    return static_cast<double>(sum) / 8.0;
}

/// Rayleigh 商 `xᵀAx / xᵀx`（`x` 须有 `kSpectrumN` 个分量）。
/// 传入精确特征向量时应**精确**等于 λ_i。
inline double rayleighQuotient(const double* x)
{
    double num = 0.0;
    double den = 0.0;
    for (int i = 0; i < kSpectrumN; ++i) {
        double axi = 0.0;
        for (int j = 0; j < kSpectrumN; ++j) {
            axi += spectrumMatrixElement(i, j) * x[j];
        }
        num += x[i] * axi;
        den += x[i] * x[i];
    }
    return num / den;
}

/// 构造 Q 的第 k 列到 `x`（k 列即 λ_k 对应的精确特征向量）
inline void loadSpectrumEigenvector(int k, double* x)
{
    for (int i = 0; i < kSpectrumN; ++i) {
        x[i] = spectrumQ(i, k);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// 基准台账：问题 → 解析解 → 归一化误差指标 → 容差来源
// ═══════════════════════════════════════════════════════════════════════════
/// 容差来源的**分类**——台账存在的意义就是让"凭什么"可枚举、可审计。
enum class TolKind {
    IdentityRoundoff,  ///< 恒等式在闭式上成立：k·ε·amp，amp 由参数算出
    Discretization,     ///< 离散算子截断常数有闭式：直接取该闭式
    CorrelationModel,  ///< 基准本身是渐近关联式：容差 = 关联式适用域误差
    ModellingFloor,    ///< 基准的建模误差给出容差下界：不得比它更严
    CertifiedResidual   ///< 由残差算子给出的对证书（如 Weyl 界），运行期算
};

inline const char* tolKindText(TolKind k)
{
    switch (k) {
        case TolKind::IdentityRoundoff: return "T2/恒等式舍入";
        case TolKind::Discretization:  return "T3/离散截断常数(闭式)";
        case TolKind::CorrelationModel: return "T4/关联式适用域误差";
        case TolKind::ModellingFloor:  return "建模误差下界";
        case TolKind::CertifiedResidual: return "残差对证书(运行期算)";
    }
    return "未分类";
}

/// 一条基准的台账项。
struct LedgerEntry {
    const char* id;         ///< 台账编号（对齐 16 篇 §4.1.1 的 NV 编号）
    const char* problem;    ///< 问题描述
    const char* exact;      ///< 解析解
    const char* metric;     ///< 归一化误差指标
    TolKind tolKind;        ///< 容差来源分类
    const char* tolSource;  ///< 容差来源文字（为什么是这个数）
    const char* legacyId;   ///< 历史别名（旧编号）——退役号留存，不得删号
};

// ── 历史别名登记表（旧编号 → 新编号 · 旧符号 → 新符号）─────────────────────
// ⚠ **编号只追加、绝不复用**：下表左列的旧编号是**退役号**——它们的号位已被正本
//   `16 篇 §4.1.1` 的 NV 号空间占用 ⇒ 旧号只能以「历史别名」形态**并存留存**：
//   不得删号、不得被任何新基准重新使用。
// ⚠ **本表 + `LedgerEntry::legacyId` 是历史证据件的唯一解析入口**：那 4 份证据件
//   按**旧符号名**引用本套件用例 ⇒ 改名后其锚变陈旧 ⇒ 历史记录**不回改**，
//   改由本表解析（登记 ≠ 豁免：锚陈旧问题仍须另行处置）。
//   历史别名：CaseNV01Cantilever → CaseNV01Cantilever；旧编号 NV-01 → 正本 NV-01（唯一同义项 · 编号不变）
//   历史别名：CaseNV02Ring → CaseAX01Ring；旧编号 NV-02 → 辅助前缀 AX-01（正本缺项）
//   历史别名：CaseNV03Lame → CaseNV04Lame；旧编号 NV-03 → 正本 NV-04（厚壁圆筒 Lamé）
//   历史别名：CaseNV04Heat → CaseNV08Heat；旧编号 NV-04 → 正本 NV-08（一维热传导）
//   历史别名：CaseNV05FlatPlate → CaseNV06FlatPlate；旧编号 NV-05 → 正本 NV-06（层流平板）
//   历史别名：CaseNV06AcousticBox → CaseNV07AcousticBox；旧编号 NV-06 → 正本 NV-07（矩形声腔）
//   历史别名：CaseNV07PureBend → CaseAX02PureBend；旧编号 NV-07 → 辅助前缀 AX-02（正本缺项）
//   历史别名：CaseNV08KnownSpectrum → CaseAX03KnownSpectrum；旧编号 NV-08 → 辅助前缀 AX-03（正本缺项）

/// 台账本体。**顺序即优先级**：AX-03 排在最后不是因为它次要，而是因为它是
/// 唯一能独立证明"特征值求解器算对了"的基准，必须在其它基准之后作为收口。
inline const LedgerEntry kLedger[] = {
    { "NV-01", "悬臂梁端部集中力", "w=P·L³/3EI+ kPL/GA；M=P(L−x)；V=−P",
      "相对 L2（位移）+ 平衡恒等式",
      TolKind::IdentityRoundoff,
      "恒等式在闭式上成立；容差=k·ε·amp，amp=L/(L−x) 由探针点算出",
      "NV-01" },   ///< 历史别名（旧编号即现编号：正本唯一同义项）
    { "AX-01", "闭合圆环拉伸", "u=σ·2πR/E；ε_θ=σ/E",
      "总伸长相对偏差 + 位移场相对 L2",
      TolKind::ModellingFloor,
      "膜解不含泊松径向收缩 ⇒ 建模误差下界 ν·σ/E，容差不得严于此",
      "NV-02" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
    { "NV-04", "厚壁圆筒轴对称拉伸", "σ_rr=A−B/r²；σ_θθ=A+B/r²；u=[(1−ν)Ar+(1+ν)B/r]/E",
      "逐点应力相对偏差 + 平衡/本构恒等式残差",
      TolKind::IdentityRoundoff,
      "恒等式恒等成立；amp=(b/a)² 由内外半径比算出（薄壁极限条件数发散）",
      "NV-03" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
    { "NV-08", "线性热传导半无限体", "T=Ts−(Ts−Ti)·erf(x/2√(αt))（x 自表面向体内）",
      "温度场相对 L2 + 热流守恒恒等式",
      TolKind::IdentityRoundoff,
      "守恒恒等式为解析积分（时间域 ∫q_s 与空间域 ∫ρcΔT 两条路径相等）；"
      "容差=k·ε·amp，amp 由 erf 与 exp 的相消量定",
      "NV-04" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
    { "NV-06", "层流平板", "Nu=0.664·√Re·Pr^(1/3)；Nu_x=0.332·√Re_x·Pr^(1/3)",
      "Nu 相对偏差（16 篇 NV-06 判红线 2%）",
      TolKind::CorrelationModel,
      "0.332/0.664 是 Pohlhausen 渐近常数，有限 Pr 与有限 Re 存在 O(1%) 修正；"
      "16 篇明定偏差超 2% 判红",
      "NV-05" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
    { "NV-07", "刚性壁矩形声腔本征频率", "f=(c/2)·√((m/Lx)²+(n/Ly)²+(k/Lz)²)",
      "频率相对偏差 + 离散算子特征值相对偏差",
      TolKind::Discretization,
      "中心差分的 O(h²) 截断常数 h²/12·Σα⁴ 有闭式，直接取之",
      "NV-06" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
    { "AX-02", "膜/板纯弯曲（柱面弯曲）", "M_x=−D/R；M_y=−νD/R；w=−x²/2R",
      "常弯矩 patch 残差 + 应变能相对偏差",
      TolKind::IdentityRoundoff,
      "纯弯曲的一致性使常弯矩**理论上零误差** ⇒ 容差取 F64 舍入地板",
      "NV-07" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
    { "AX-03", "构造已知谱的对称矩阵", "λ={1,2,3,5,7,11,13,17}，A=QΛQᵀ",
      "特征值绝对偏差 ≤ Weyl 对证书 ‖E‖_F",
      TolKind::CertifiedResidual,
      "Jacobi 迭代后 D=A+E，Weyl 不等式给出 ‖E‖_F 的硬界，容差运行期算出",
      "NV-08" },   ///< 历史别名（旧编号留存 · 旧号不得复用；映射见上方登记表）
};

constexpr int kLedgerCount =
    static_cast<int>(sizeof(kLedger) / sizeof(kLedger[0]));

}  // namespace XfNum

#endif /* XF_TESTS_NUMERIC_ANALYTIC_H */
