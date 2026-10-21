/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestFatigue.cpp
 *  模块:   tests / unit / solver / fatigue
 *  职责:   疲劳族三个入口的**契约测试**（默认值 / Miner 累积损伤 + 寿命反解 /
 *          临界平面搜索；口径 = D-10 裁定 139）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「口径」，不是「实现」**：每个期望值都能从裁定 139 的
 *      闭式公式**独立算出**（Python 复算，见交付报告），不是把实现的输出抄回来
 *      看；**每条负路径都断言出参保持哨兵原值**；**确定性**用 `memcmp` 钉住。
 *
 *      **夹具纪律**：既有 `tests/Unit/Solver/TestFatigueCurve.cpp` 的**递增**
 *      夹具（`logN[i] = 3.0 + i`）是一张**反的曲线**（S-N 曲线必须随应力幅
 *      递增而**递减**）⇒ **不得**用作求值用例 ⇒ 本套件**自备递减夹具**
 *      （`stress={100,200,300}` / `logN={9,7,5}`）⇒ 且**未改动**那份文件。
 *
 *      **闭式 oracle 的口径冲突（重要，勿删本注释）**：裁定 139 的 §1 给出两个
 *      **互斥**的口径 ——「口径公式」是 **log10–log10 分段线性**（σ 为自变量），
 *      而同段的「验收算例」（3 点表 ⇒ `N(150)=10^8`、`N(250)=10^6`）是
 *      **半对数**（σ 线性插值 logN）的数值。本套件的期望值按**公式**取：
 *          `N(150) = 6.7619973862189840e7`、`N(250) = 7.9308652965368020e5`
 *      （半对数下分别是 `1e8` / `1e6`）⇒ 差异 20%~32% ⇒ 不是舍入级差别。
 *      ⇒ 本套件**另设一条用例**把半对数的数值独立复算出来并断言它成立
 *      （`CaseRulingOracleConflict`）⇒ 口径若被裁定改判，两条用例一起变红。
 *
 *      **失败码逐条对冻结头的失败矩阵块**（`Fatigue.h:227-256`）：
 *      空指针 / `structSize` 不符 / 点数越界 / 应力幅非升序 / 谱条数非法 ⇒
 *      `XF_BAD_PARAM`；曲线外推（含低于疲劳极限）⇒ `XF_MATH_DOMAIN`；
 *      `logN[]` 非严格递减 ⇒ `XF_INVALID_DATA`（裁定 139 的 G-13）；
 *      非 `XF_FAT_SN` 档位 / 非临界平面方法 / 要平均应力修正 ⇒
 *      `XF_NOT_IMPLEMENTED`（裁定 139 的 G-5 / G-6）。
 *
 *      **诚实边界（本套件钉不住的东西）**：① 三个入口**都没有判定通道**
 *      （`Defaults` / `Damage` 的原型没有 `ctx`；`CriticalPlane` 的 `ctx` 按
 *      裁定不消费）⇒ ⇒ **判定纪律不适用**；② 临界平面在 **σ̄ 退化**（各向同性）
 *      时**扫描族依赖任意基** ⇒ 结果**不是**旋转等变的
 *      （`CaseCriticalPlaneDegenerateBasis` 把这条盲区显式钉住）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/fatigue.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 139 · `FATIGUE-IMPL-AB`：疲劳族三个
 *                      入口的契约测试：默认值 / 累积损伤 + 寿命反解 / 临界平面）
 *============================================================================*/
#include "XF/Solver/Fatigue.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// **递减**的 S-N 夹具（3 点表：stress 升序 ⇒ logN **严格递减**）
///
/// ⚠ **不是** `TestFatigueCurve.cpp` 的递增夹具（那张是反的曲线）。
XfFatigueCurve MakeSnCurve()
{
    XfFatigueCurve c{};
    std::memset(&c, 0, sizeof(c));
    c.structSize = static_cast<int32_t>(sizeof(XfFatigueCurve));
    c.points = 3;
    c.stress[0] = 100.0;
    c.stress[1] = 200.0;
    c.stress[2] = 300.0;
    c.logN[0] = 9.0;
    c.logN[1] = 7.0;
    c.logN[2] = 5.0;
    c.fatigueLimit = 0.0;              // 0 = 无疲劳极限（阈值语义：Pa）
    c.eModulus = 2.1e11;
    c.nuRatio = 0.3;
    return c;
}

/// 相对误差（用于闭式 oracle 的容差比较）
double RelDiff(double got, double want)
{
    if (want == 0.0) {
        return std::fabs(got);
    }
    return std::fabs(got - want) / std::fabs(want);
}

/// 交错的载荷谱（`2i` = 循环数、`2i+1` = 应力幅）
struct Spectrum {
    double v[8];
};

/// ★ **默认值**：名义 S-N + 临界平面 + 不修正平均应力 + 36 个角度步
void CaseDefaults()
{
    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));
    XF_ASSERT_EQ(cfg.structSize, static_cast<int32_t>(sizeof(XfFatigueConfig)));
    XF_ASSERT_TRUE(cfg.kind == XF_FAT_SN);
    XF_ASSERT_TRUE(cfg.multiaxial == XF_MPFA_CRITICAL_PLANE);
    XF_ASSERT_TRUE(cfg.meanStress == XF_MEAN_NONE);
    XF_ASSERT_EQ(cfg.angleSteps, 36);
    XF_ASSERT_NEAR(cfg.kT, 1.0, 0.0);
    XF_ASSERT_NEAR(cfg.safetyFactor, 1.0, 0.0);
    XF_ASSERT_EQ(cfg.useFpm, 0);
    XF_ASSERT_NEAR(cfg.notchR, 0.0, 0.0);
    XF_ASSERT_NEAR(cfg.weldThroat, 0.0, 0.0);

    // 空指针 ⇒ XF_BAD_PARAM（参数本身非法）
    XF_ASSERT_ST(XfFatigue_Defaults(nullptr), XF_BAD_PARAM);

    // `structSize` 不符 ⇒ XF_BAD_PARAM（版本化结构体：尺寸必须逐字相符）
    XfFatigueConfig odd{};
    std::memset(&odd, 0, sizeof(odd));
    odd.structSize = static_cast<int32_t>(sizeof(XfFatigueConfig)) + 1;
    XF_ASSERT_ST(XfFatigue_Defaults(&odd), XF_BAD_PARAM);
}

/// ★ **G-1 插值**（log10–log10 分段线性）：`N(150)` / `N(250)` 的闭式真值
///
/// 期望值由 Python 独立复算（同一公式、同一 IEEE double）：
///   `N(150) = 10^(9 − 2·log10(1.5)/log10(2)) = 6.7619973862189840e7`
///   `N(250) = 10^(7 − 2·log10(1.25)/log10(1.5)) = 7.9308652965368020e5`
void CaseInterpolation()
{
    const XfFatigueCurve c = MakeSnCurve();
    const double want150 = 67619973.86218984;
    const double want250 = 793086.5296536802;

    double spec[2] = {1.0, 150.0};
    double damage = 0.0;
    double life = 0.0;
    XF_ASSERT_OK(XfFatigue_Damage(spec, 1, &c, 1.0e9, &damage, &life));
    // damage = n/N ⇒ N = 1/damage（n = 1）
    const double got150 = 1.0 / damage;
    XF_ASSERT_TRUE(RelDiff(got150, want150) <= 1.0e-12);

    double spec2[2] = {1.0, 250.0};
    XF_ASSERT_OK(XfFatigue_Damage(spec2, 1, &c, 1.0e9, &damage, &life));
    const double got250 = 1.0 / damage;
    XF_ASSERT_TRUE(RelDiff(got250, want250) <= 1.0e-12);

    // 表节点 ⇒ 循环数恰为 10^logN（插值公式在端点上不得引入舍入）
    double spec3[2] = {1.0, 200.0};
    XF_ASSERT_OK(XfFatigue_Damage(spec3, 1, &c, 1.0e9, &damage, &life));
    XF_ASSERT_TRUE(RelDiff(1.0 / damage, 1.0e7) <= 1.0e-12);
}

/// ★ **裁定 §1 的算例与 §1 的公式互斥**（口径冲突的显式登记）
///
/// 半对数（σ 线性插值 logN）在本夹具上给出 `N(150) = 1e8`、`N(250) = 1e6`
/// —— 正是裁定 §1 写的验收算例；而裁定 §1 的**公式**（log10–log10）给出
/// `6.7619973862189840e7` / `7.9308652965368020e5` ⇒ 两者**不是**等价写法。
/// 本用例把半对数的数值独立复算并断言它成立 ⇒ 口径若改判，本用例与
/// `CaseInterpolation` 一起变红 ⇒ 不会静默漂移。
void CaseRulingOracleConflict()
{
    const double stress[3] = {100.0, 200.0, 300.0};
    const double logN[3] = {9.0, 7.0, 5.0};

    // 半对数：logN(σ) = logN[i] + (logN[i+1] − logN[i])·(σ−stress[i])/(stress[i+1]−stress[i])
    const double semi150 = std::pow(10.0, logN[0] + (logN[1] - logN[0]) *
                                                  (150.0 - stress[0]) / (stress[1] - stress[0]));
    const double semi250 = std::pow(10.0, logN[1] + (logN[2] - logN[1]) *
                                                  (250.0 - stress[1]) / (stress[2] - stress[1]));
    XF_ASSERT_TRUE(RelDiff(semi150, 1.0e8) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(semi250, 1.0e6) <= 1.0e-12);
    // 与 log10–log10 的真值**相差 20%~32%** ⇒ 不是舍入级差别
    XF_ASSERT_TRUE(RelDiff(semi150, 67619973.86218984) > 0.3);
    XF_ASSERT_TRUE(RelDiff(semi250, 793086.5296536802) > 0.2);
}

/// ★ **Miner 累积损伤 + 总寿命反解**（闭式）
void CaseDamageAndLife()
{
    const XfFatigueCurve c = MakeSnCurve();
    double spec[2] = {1.0, 150.0};
    double damage = 0.0;
    double life = 0.0;

    // kf = 1e9 ⇒ lifeTotal = 由 D = 1 反解的循环数 = N(150)
    XF_ASSERT_OK(XfFatigue_Damage(spec, 1, &c, 1.0e9, &damage, &life));
    XF_ASSERT_TRUE(RelDiff(damage, 1.0 / 67619973.86218984) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(life, 67619973.86218984) <= 1.0e-12);

    // kf = 1e6 ⇒ lifeTotal = min(反解值, kf) = 1e6
    XF_ASSERT_OK(XfFatigue_Damage(spec, 1, &c, 1.0e6, &damage, &life));
    XF_ASSERT_TRUE(RelDiff(life, 1.0e6) <= 1.0e-12);

    // 谱条数非法（< 1）/ 空指针 ⇒ XF_BAD_PARAM（两个出参保持原值）
    damage = 123.0;
    life = 456.0;
    XF_ASSERT_ST(XfFatigue_Damage(spec, 0, &c, 1.0e9, &damage, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
    XF_ASSERT_ST(XfFatigue_Damage(nullptr, 1, &c, 1.0e9, &damage, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, nullptr, 1.0e9, &damage, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &c, 1.0e9, nullptr, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(life == 456.0);
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &c, 1.0e9, &damage, nullptr), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0);
    // kf ≤ 0 ⇒ XF_BAD_PARAM（kf = 寿命上限，> 0）
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &c, 0.0, &damage, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
    // 曲线的 structSize 不符 ⇒ XF_BAD_PARAM
    XfFatigueCurve odd = c;
    odd.structSize = static_cast<int32_t>(sizeof(XfFatigueCurve)) + 1;
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &odd, 1.0e9, &damage, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
}

/// ★ **曲线外推 ⇒ XF_MATH_DOMAIN**（不静默跳过；两个出参保持原值）
void CaseDamageDomain()
{
    const XfFatigueCurve c = MakeSnCurve();
    double damage = 123.0;
    double life = 456.0;

    // 低于表下限（50 < 100）
    double low[2] = {1.0, 50.0};
    XF_ASSERT_ST(XfFatigue_Damage(low, 1, &c, 1.0e9, &damage, &life), XF_MATH_DOMAIN);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);

    // 高于表上限（400 > 300）
    double high[2] = {1.0, 400.0};
    XF_ASSERT_ST(XfFatigue_Damage(high, 1, &c, 1.0e9, &damage, &life), XF_MATH_DOMAIN);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);

    // 低于疲劳极限（`fatigueLimit` = **应力阈值**（Pa）⇒ 120 ⇒ σ=100 在表内但在阈下）
    XfFatigueCurve lim = c;
    lim.fatigueLimit = 120.0;
    double below[2] = {1.0, 100.0};
    XF_ASSERT_ST(XfFatigue_Damage(below, 1, &lim, 1.0e9, &damage, &life), XF_MATH_DOMAIN);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
}

/// ★ **G-13：`logN[]` 非严格递减 ⇒ XF_INVALID_DATA**（两个出参保持原值）
void CaseDamageMonotonic()
{
    XfFatigueCurve c = MakeSnCurve();
    c.logN[1] = 9.0;                   // 递增 ⇒ 非严格递减 ⇒ 数据不变量被破坏
    double spec[2] = {1.0, 150.0};
    double damage = 123.0;
    double life = 456.0;
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &c, 1.0e9, &damage, &life), XF_INVALID_DATA);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);

    // 相等（logN[0] == logN[1]）同样违反「严格递减」
    XfFatigueCurve eq = MakeSnCurve();
    eq.logN[1] = 9.0;
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &eq, 1.0e9, &damage, &life), XF_INVALID_DATA);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);

    // 应力幅非升序 ⇒ XF_BAD_PARAM（**不是** XF_INVALID_DATA：那是数据不变量）
    XfFatigueCurve unsorted = MakeSnCurve();
    unsorted.stress[1] = unsorted.stress[0] - 1.0;
    XF_ASSERT_ST(XfFatigue_Damage(spec, 1, &unsorted, 1.0e9, &damage, &life), XF_BAD_PARAM);
    XF_ASSERT_TRUE(damage == 123.0 && life == 456.0);
}

/// ★ **D > 1 ⇒ lifeTotal == 0**（寿命已耗尽）
void CaseDamageOverload()
{
    const XfFatigueCurve c = MakeSnCurve();
    double spec[2] = {1.0e9, 150.0};   // 损伤 = 1e9/6.76e7 ≈ 14.8 > 1
    double damage = 0.0;
    double life = 123.0;
    XF_ASSERT_OK(XfFatigue_Damage(spec, 1, &c, 1.0e9, &damage, &life));
    XF_ASSERT_TRUE(damage > 1.0);
    XF_ASSERT_TRUE(life == 0.0);
}

/// ★ **归约次序的逐位一致性**（规范次序：幅值降序 → 循环数降序 → 原下标升序）
///
/// ⚠ **逐位回归值**：期望值由 Python 独立复算（同公式、同 IEEE double、同归约
///   次序）⇒ 得到 `2.734160115486846e-05`；按**原下标升序**归约则是
///   `2.7341601154868457e-05` ⇒ **差 1 ulp** ⇒ 本断言必须用**精确相等**
///   （相对容差 1e-12 抓不到 1 ulp 的差别）。
void CaseDamageReductionOrder()
{
    const XfFatigueCurve c = MakeSnCurve();
    const double spec[8] = {1.0, 150.0, 1.0, 250.0, 3.0, 120.0, 7.0, 275.0};
    double damage = 0.0;
    double life = 0.0;
    XF_ASSERT_OK(XfFatigue_Damage(spec, 4, &c, 1.0e9, &damage, &life));
    XF_ASSERT_TRUE(damage == 2.734160115486846e-05);
    XF_ASSERT_TRUE(damage != 2.7341601154868457e-05);   // 原下标升序 ⇒ 差 1 ulp
}

/// ★ **临界平面 · 单轴**（σxx: 100 ↔ −50）⇒ param = {75, 25}
void CaseCriticalPlaneUniaxial()
{
    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    double stress[12] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                          0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    stress[0] = 100.0;      // t0：σxx = 100
    stress[6] = -50.0;      // t1：σxx = −50

    double normal[3] = {0.0, 0.0, 0.0};
    double param[2] = {0.0, 0.0};
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 2, normal, param));
    XF_ASSERT_TRUE(RelDiff(param[0], 75.0) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(param[1], 25.0) <= 1.0e-12);
    // 法向是**单位向量**
    const double nrm = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] +
                                  normal[2] * normal[2]);
    XF_ASSERT_TRUE(RelDiff(nrm, 1.0) <= 1.0e-12);
}

/// ★ **临界平面 · 纯剪切**（σxy: +50 ↔ −50）⇒ param = {50, 0}
void CaseCriticalPlaneShear()
{
    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    double stress[12] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                          0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    stress[3] = 50.0;      // t0：σxy = +50
    stress[9] = -50.0;     // t1：σxy = −50

    double normal[3] = {0.0, 0.0, 0.0};
    double param[2] = {0.0, 0.0};
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 2, normal, param));
    XF_ASSERT_TRUE(RelDiff(param[0], 50.0) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(param[1], 0.0) <= 1.0e-12);
}

/// 把 Voigt 应力张量按**绕轴 120° 的循环置换旋转**（精确置换 ⇒ 无舍入）
///
/// R = [[0,0,1],[1,0,0],[0,1,0]]（e_x→e_y→e_z→e_x；det = +1 ⇒ 真旋转）
void RotateCyclic120(const double in[6], double out[6])
{
    // σ' = R σ Rᵀ（Voigt：11 22 33 12 23 31）
    out[0] = in[1];        // σ'11 = σ22
    out[1] = in[2];        // σ'22 = σ33
    out[2] = in[0];        // σ'33 = σ11
    out[3] = in[4];        // σ'12 = σ23
    out[4] = in[5];        // σ'23 = σ31
    out[5] = in[3];        // σ'31 = σ12
}

/// ★ **旋转不变性**：同一时程整体旋转 ⇒ `param` **逐位相同**
///
/// ⚠ **为什么用 120° 的循环置换**：它是**精确可表示**的真旋转（det = +1）⇒
///   旋转前后的数值都精确 ⇒ `param` 能**逐位**相同 ⇒ 这条判据真正钉死
///   「幅/均定义」。（任意角度（如 30°）在 IEEE double 下**不可能**逐位相同：
///   特征分解与点积的舍入次序不同 ⇒ 只能给容差比较。）
void CaseCriticalPlaneRotation()
{
    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    const double base[12] = {100.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                             -50.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    double rot[12];
    for (int32_t t = 0; t < 2; ++t) {
        RotateCyclic120(&base[6 * t], &rot[6 * t]);
    }

    double normalA[3] = {0.0, 0.0, 0.0};
    double paramA[2] = {0.0, 0.0};
    double normalB[3] = {0.0, 0.0, 0.0};
    double paramB[2] = {0.0, 0.0};
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, base, 2, normalA, paramA));
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, rot, 2, normalB, paramB));
    // **逐位相同**（memcmp）
    XF_ASSERT_TRUE(std::memcmp(paramA, paramB, sizeof(paramA)) == 0);
    XF_ASSERT_TRUE(paramA[0] == 75.0 && paramA[1] == 25.0);
}

/// ★ **临界平面 · σ̄ 退化时的盲区**（显式钉住「不是旋转等变」这件事）
///
/// ⚠ **这是盲区，不是期望性质**：σ̄ = 0（各向同性）⇒ 特征基**任意** ⇒ 扫描族
///   {cos θ·e1 + sin θ·e2} 依赖那个任意基 ⇒ 同一物理工况换个坐标系 ⇒
///   结果**不同**。裁定 139 的算法在此处无解（扫描族由 σ̄ 的特征基定义）⇒
///   本用例把现状**量化**（记录实测值）⇒ 口径若被裁定修好 ⇒ 本用例变红提醒。
void CaseCriticalPlaneDegenerateBasis()
{
    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    const double shear[12] = {0.0, 0.0, 0.0, 50.0, 0.0, 0.0,
                               0.0, 0.0, 0.0, -50.0, 0.0, 0.0};
    double rot[12];
    for (int32_t t = 0; t < 2; ++t) {
        RotateCyclic120(&shear[6 * t], &rot[6 * t]);
    }
    double normal[3] = {0.0, 0.0, 0.0};
    double param[2] = {0.0, 0.0};
    double paramRot[2] = {0.0, 0.0};
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, shear, 2, normal, param));
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, rot, 2, normal, paramRot));
    std::printf("    [盲区实测] σ̄ 退化：未旋转 param = {%.17g, %.17g}；"
                "120° 循环旋转后 param = {%.17g, %.17g}\n",
                param[0], param[1], paramRot[0], paramRot[1]);
    XF_ASSERT_TRUE(RelDiff(param[0], 50.0) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(paramRot[0], 0.0) <= 1.0e-12);   // 旋转后落在扫描面之外
}

/// ★ **临界平面 · 负路径**（参数非法 / 能力边界）
void CaseCriticalPlaneBadPaths()
{
    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    double stress[12] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                          0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    stress[0] = 100.0;
    stress[6] = -50.0;
    double normal[3] = {7.0, 8.0, 9.0};
    double param[2] = {11.0, 12.0};

    // 时程步数不足（< 2）⇒ XF_BAD_PARAM（出参保持原值）
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 1, normal, param),
                  XF_BAD_PARAM);
    XF_ASSERT_TRUE(normal[0] == 7.0 && normal[1] == 8.0 && normal[2] == 9.0);
    XF_ASSERT_TRUE(param[0] == 11.0 && param[1] == 12.0);

    // 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, nullptr, 0, stress, 2, normal, param),
                  XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &cfg, 0, nullptr, 2, normal, param),
                  XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 2, nullptr, param),
                  XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 2, normal, nullptr),
                  XF_BAD_PARAM);
    XF_ASSERT_TRUE(normal[0] == 7.0 && param[0] == 11.0);

    // 能力边界（G-6）：非 XF_FAT_SN 档位 ⇒ XF_NOT_IMPLEMENTED
    XfFatigueConfig epsn = cfg;
    epsn.kind = XF_FAT_EPSN;
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &epsn, 0, stress, 2, normal, param),
                  XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(normal[0] == 7.0 && param[0] == 11.0);

    // 能力边界（G-5）：要平均应力修正 ⇒ XF_NOT_IMPLEMENTED（不用名义应力近似）
    XfFatigueConfig goodman = cfg;
    goodman.meanStress = XF_MEAN_GOODMAN;
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &goodman, 0, stress, 2, normal, param),
                  XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(normal[0] == 7.0 && param[0] == 11.0);

    // 非临界平面方法 ⇒ XF_NOT_IMPLEMENTED（本波只落地临界平面法）
    XfFatigueConfig equiv = cfg;
    equiv.multiaxial = XF_MPFA_EQUIV_STRESS;
    XF_ASSERT_ST(XfFatigue_CriticalPlane(nullptr, &equiv, 0, stress, 2, normal, param),
                  XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(normal[0] == 7.0 && param[0] == 11.0);
}

/// ★ **确定性**：同一输入连跑两次 ⇒ 全部出参**逐位相同**
void CaseDeterminism()
{
    const XfFatigueCurve c = MakeSnCurve();
    const double spec[8] = {1.0, 150.0, 1.0, 250.0, 3.0, 120.0, 7.0, 275.0};

    double d1 = 0.0;
    double l1 = 0.0;
    double d2 = 0.0;
    double l2 = 0.0;
    XF_ASSERT_OK(XfFatigue_Damage(spec, 4, &c, 1.0e9, &d1, &l1));
    XF_ASSERT_OK(XfFatigue_Damage(spec, 4, &c, 1.0e9, &d2, &l2));
    XF_ASSERT_TRUE(std::memcmp(&d1, &d2, sizeof(d1)) == 0);
    XF_ASSERT_TRUE(std::memcmp(&l1, &l2, sizeof(l1)) == 0);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));
    const double stress[12] = {100.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                               -50.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    double n1[3] = {0.0, 0.0, 0.0};
    double p1[2] = {0.0, 0.0};
    double n2[3] = {0.0, 0.0, 0.0};
    double p2[2] = {0.0, 0.0};
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 2, n1, p1));
    XF_ASSERT_OK(XfFatigue_CriticalPlane(nullptr, &cfg, 0, stress, 2, n2, p2));
    XF_ASSERT_TRUE(std::memcmp(n1, n2, sizeof(n1)) == 0);
    XF_ASSERT_TRUE(std::memcmp(p1, p2, sizeof(p1)) == 0);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 疲劳族（裁定 139 · 名义 S-N 路径）===\n");
    CaseDefaults();
    CaseInterpolation();
    CaseRulingOracleConflict();
    CaseDamageAndLife();
    CaseDamageDomain();
    CaseDamageMonotonic();
    CaseDamageOverload();
    CaseDamageReductionOrder();
    CaseCriticalPlaneUniaxial();
    CaseCriticalPlaneShear();
    CaseCriticalPlaneRotation();
    CaseCriticalPlaneDegenerateBasis();
    CaseCriticalPlaneBadPaths();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Fatigue");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
