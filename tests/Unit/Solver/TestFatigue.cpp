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
 *      **诚实边界（本套件钉不住的东西）**：① 判定通道**只适用于**
 *      `XfFatigue_Life`（`Defaults` / `Damage` 无 `ctx`；`CriticalPlane` 的 ctx
 *      按裁定不消费）⇒ ⇒ 其余入口**判定纪律不适用**；② 临界平面在 **σ̄ 退化**时
 *      **扫描族依赖任意基** ⇒ 结果**不是**旋转等变的；③ **编排路径未接线**（归
 *      负责人）⇒ 本套件**直调族入口**验判定通道。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/analysis.h、xf/solver/fatigue.h、xf/solver/fatiguecurve.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 139 · `FATIGUE-IMPL-AB`：疲劳族三个
 *                      入口的契约测试：默认值 / 累积损伤 + 寿命反解 / 临界平面）
 *      2026-10-22  rev2  **批 C-1 / 批 C-2 的契约测试**（裁定 181）：`XfFatigue_Life`
 *                      落地 ⇒ 新增 9 个用例：① **三档应力型修正的闭式 oracle**
 *                      （Goodman / Gerber / Soderberg，期望值由 Python 独立复算）
 *                      ② **所选修正生效**（正控 · 突变注入的靶心）③ **部分缺失
 *                      不拒绝计算**（裁定 181 裁定⑥ ④）④ 错误口径逐条（空指针 /
 *                      `structSize` / 越界枚举 / 曲线未注册 / 应变型未就绪）
 *                      ⑤ **强度数据缺失与自相矛盾** ⑥ **「不可算」哨兵 `−1`**
 *                      ⑦ 循环谱结构非法 ⑧ **确定性**（整个结果结构逐位相同）
 *                      ⑨ **矩阵块另两条码**（`XF_STALE_HANDLE` 分析已销毁 ·
 *                      `XF_INVALID_DATA` `logN[]` 非严格递减）—— **出参保持原值**。
 *      2026-10-23  rev3  **批 D：判定通道的契约测试**（`L8-FAM-FATIGUE-VERDICT` ·
 *                      裁定 78 的 D9/D10 + 裁定 106 的族层翻译义务）：新增 3 个用例
 *                      —— ① **收敛路径**：族**每次返回 `XF_OK` 都写一次判定**
 *                      （`XF_STEP_CONVERGED` + **故障为空**；族没跑过时读回是
 *                      MILD 未实现）② **不收敛路径**：「算不出寿命」⇒ **返
 *                      `XF_OK`**（**不是** MATH 段码 ⇒ 裁定 106）+ 判定「合法
 *                      终止（无解）」+ **有判别类别**的故障（建议动作 = 检查材料
 *                      曲线 · 相对欠量 > 0 · 无迭代/无增量/无场字段恒 0 · 步级
 *                      记账 −1）+ 出参**哨兵 `−1`** ③ **族私有状态走
 *                      `XF_FAMILY_FATIGUE` 槽**：用故障的 `tryNums`（族内累计
 *                      评估次数）从**公共读出口**看计数（两次评估 ⇒ 1、2）⇒ 并
 *                      钉住**跨分析隔离**（另一分析从 1 起）。
 *                      ⚠ **读回的槽与分析层读回的是同一个**（族经载荷里的分析
 *                      句柄借出该分析自己的 ctx ⇒ 与 `RunStep` 的
 *                      `XfSolver_AskVerdict(ctx, &v)` 同一对象）⇒ ⇒ 本套件**直调
 *                      族入口**即可验判定通道（编排接线归负责人）。
 *                      ⚠ **逐条口径与取舍**（含 5 组隔离变异的咬红点）见
 *                      `docs/DEFECTS/evidence/l8_fatigue_verdict.md`。
 *============================================================================*/
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/fatigue/Fatigue.h"
#include "XF/Solver/fatigue/FatigueCurve.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "XF/Core/Handle.h"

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

/// 构造**越界枚举值**（`99`）：枚举已**固定底层类型（int）**（裁定 198）⇒
/// `static_cast` 到该枚举**良定义**（值落在底层类型范围内）⇒ 不再触发
/// `-Wconversion`，也不再触发 UBSan 的 `enum` 检查 ⇒ ⇒ **无需字节写入**。
/// ⚠ 该枚举的合法成员最大值实测为 22 ⇒ 99 必越界（负路径的前提）。
XfMeanStressKind InvalidMeanKind()
{
    // ⚠ 刻意造一个越界值：值 99 超出该枚举的**合法成员集合**，
    //   但仍在其底层类型（int）的范围内 ⇒ 转换良定义、读亦良定义。
    // ⚠ 负路径用例必须造**真越界**值（不是合法成员的别名）。
    return static_cast<XfMeanStressKind>(99);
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

// ─────────────────────────────────────────────────────────────────────────────
//  批 C-1 / 批 C-2：`XfFatigue_Life` 的**应力型平均应力修正**（裁定 181）
// ─────────────────────────────────────────────────────────────────────────────

/// 造一份**带强度数据**的 S-N 曲线（批 C-1 夹具：σ_UTS = 400 Pa · σ_YS = 250 Pa）
///
/// ⚠ `MakeSnCurve()` 的曲线是 `stress={100,200,300}` / `logN={9,7,5}` ⇒ 与本套件
///   既有的插值夹具**同一张表** ⇒ 期望值可直接与 `CaseInterpolation` 对照。
XfFatigueCurve MakeSnCurveWithStrength(double tensileUlt, double yieldUlt)
{
    XfFatigueCurve c = MakeSnCurve();
    c.tensileUlt = tensileUlt;
    c.yieldUlt = yieldUlt;
    return c;
}

/// 造一份**合法的循环谱**（1 个幅值 bin · 1 个均值 bin · 1 个循环）
///
/// ⚠ **均值 bin 的代表值 = 箱中心**（等宽线性分箱 · 裁定 137）⇒ `meanLo=0`、
///   `meanHi=200` ⇒ 中心 = **100 Pa**（= 本套件要的 σ_m）。
/// ⚠ `count[]`（1D 边缘分布）与 `hyst[]`（2D 直方图）**保持一致**（裁定 137 的
///   互检不变量）⇒ 但本层**只消费 2D**（不设第二真源）。
XfCycleSpectrum MakeSpectrum()
{
    XfCycleSpectrum s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfCycleSpectrum));
    s.kind = XF_CYCLE_SPECTRUM;
    s.itemCount = 1;
    s.meanBinCount = 1;
    s.binLo = 100.0;          // 幅值 bin0 的幅值 = 100 Pa
    s.binRatio = 2.0;         // 对数分箱公比（> 1）
    s.meanLo = 0.0;           // 均值轴下界
    s.meanHi = 200.0;         // 均值轴上界 ⇒ bin0 中心 = 100 Pa
    s.hyst[0] = 1.0;          // 2D 直方图：1 个循环（均值 bin0 × 幅值 bin0）
    s.count[0] = 1.0;         // 1D 边缘分布（与 2D 一致；本层不消费）
    return s;
}

/// 造一个分析并登记一条曲线（**分析级表** ⇒ 族侧按名可查）
///
/// ⚠ **同一个分析可挂多条曲线**（`XfFatigueCurve_Register` 只禁**同名**）⇒
///   分析句柄**只在首次调用时创建** ⇒ 后续调用**只登记曲线**。
///   ⚠ 若每次都新建分析 ⇒ 后一条曲线把前一条**顶掉**（旧句柄被覆盖）⇒ 前面的
///   名字**查不到** ⇒ 族侧误报 `XF_NOT_IMPLEMENTED`（而**不是**本该报的
///   `XF_BAD_PARAM`）⇒ 夹具自身制造假阴性。
bool MakeAnalysisWithCurve(XfAnalysis* ana, const char* name, const XfFatigueCurve& curve)
{
    if (*ana == XF_HANDLE_NULL) {
        XfAnalysisSpec spec{};
        std::memset(&spec, 0, sizeof(spec));
        spec.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec));
        spec.mesh = XF_HANDLE_NULL;            // 网格可空（本项不校验网格活性）
        spec.domainNums = 1;
        spec.stepReserve = 0;
        spec.parallel.structSize = static_cast<int32_t>(sizeof(XfParallelConfig));
        spec.parallel.threadNums = 1;
        spec.parallel.pinCore = 1;
        spec.parallel.balancedChunks = 1;
        spec.parallel.numaAware = 0;
        if (XfAnalysis_Create(&spec, ana) != XF_OK) {
            return false;
        }
    }
    return XfFatigueCurve_Register(ana, name, &curve) == XF_OK;
}

/// 造一份**循环历程载荷**（`XfFatigue_Life` 的 ctx）
XfFatigueLoad MakeLoad(XfAnalysis ana, const XfCycleSpectrum* spectrum)
{
    XfFatigueLoad load{};
    std::memset(&load, 0, sizeof(load));
    load.structSize = static_cast<int32_t>(sizeof(XfFatigueLoad));
    load.analysis = ana;
    load.spectrum = spectrum;
    return load;
}

/// 造一份**合法的结果结构**（`structSize` 必须逐字相符 ⇒ S-2 的拒收口径）
XfFatigueResult MakeResult()
{
    XfFatigueResult r{};
    std::memset(&r, 0, sizeof(r));
    r.structSize = static_cast<int32_t>(sizeof(XfFatigueResult));
    return r;
}

/// ★ **三档应力型修正的闭式 oracle**（批 C-1 · 裁定 181）
///
/// 期望值由 Python 独立复算（`build/_batchc_expected.py` · 同一公式 · 同一
/// IEEE double）：σ_eq(Goodman) = 133.333… · σ_eq(Gerber) = 103.2795…
/// · σ_eq(Soderberg) = 166.666… ⇒ 再用**同一条** log10–log10 插值求 N。
void CaseLifeThreeTiers()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res));
    XF_ASSERT_EQ(res.status, static_cast<int32_t>(XF_OK));
    XF_ASSERT_EQ(res.structSize, static_cast<int32_t>(sizeof(XfFatigueResult)));
    XF_ASSERT_EQ(res.kind, static_cast<int32_t>(XF_FAT_SN));
    XF_ASSERT_EQ(res.criticalFound, 0);

    // 「不修正」档 = N(100) = 1e9（**闭式**：表节点 ⇒ 插值不引入舍入）
    XF_ASSERT_TRUE(RelDiff(res.lifeMin, 1.0e9) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.lifeAtMax, 1.0e9) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.damage, 1.0e-9) <= 1.0e-12);

    // 三档（**闭式**）：默认 NONE 时三档**仍有值**（裁定 181 裁定⑥ ③）
    XF_ASSERT_TRUE(RelDiff(res.lifeGoodman, 147885298.21647188) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.lifeGerber, 807031702.9259523) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.lifeSoderberg, 33579081.43097637) <= 1.0e-12);
    XF_ASSERT_EQ(res.meanStressAvail, 7u);

    // 保守性：**未选** Goodman/Soderberg ⇒ 它们的位**不清**；名义应力 + Miner ⇒ 置位
    XF_ASSERT_EQ(res.conservatismMask, (1u << 2) | (1u << 4));
    // 保守性区间 = 三档的最小/最大（Soderberg 最短 · Gerber 最长）
    XF_ASSERT_EQ(res.conservatismRangeMask, 3u);
    XF_ASSERT_TRUE(RelDiff(res.conservatismLifeLo[0], 33579081.43097637) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.conservatismLifeHi[0], 807031702.9259523) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.conservatismLifeLo[1], 33579081.43097637) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.conservatismLifeHi[1], 807031702.9259523) <= 1.0e-12);
    // 其余保守性来源**没有区间**（本层算不出 ⇒ 哨兵 −1）
    XF_ASSERT_TRUE(res.conservatismLifeLo[4] == -1.0);
    XF_ASSERT_TRUE(res.conservatismLifeHi[4] == -1.0);

    // 损伤规则（§12.1）+ 外推标记（§14.2：本入口**不外推**）
    XF_ASSERT_EQ(res.damageRule, static_cast<uint32_t>(XF_DAMRULE_MINER));
    XF_ASSERT_EQ(res.extrapolated, 0);
    XF_ASSERT_EQ(res.extrapolateFitNums, 0);
    XF_ASSERT_TRUE(res.extrapolateDistance == -1.0);
    // 本入口**不求**控制平面/热点 ⇒ 三个字段是「本层没做」
    XF_ASSERT_TRUE(res.planeAngle == -1.0);
    XF_ASSERT_TRUE(res.hotElemId == -1);

    XfAnalysis_Destroy(&ana);
}

/// ★ **所选修正生效**（正控）：选 Goodman ⇒ 报出的寿命**就是** Goodman 档
///
/// ⚠ 这条是「突变注入」的靶心：把修正**去掉**（⇒ 报出不修正的寿命）⇒ 本用例
///   **必须变红** ⇒ ⇒ 它证明修正**真的**进了报出的值。
void CaseLifeSelectedCorrection()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));
    cfg.meanStress = XF_MEAN_GOODMAN;

    XfFatigueResult res = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res));
    // 报出的寿命 = Goodman 档（**不是**不修正档）
    XF_ASSERT_TRUE(RelDiff(res.lifeMin, 147885298.21647188) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.damage, 6.7619973862189985e-09) <= 1.0e-12);
    // **物理方向**：平均应力为拉 ⇒ 修正后寿命**必须更短**
    XF_ASSERT_TRUE(res.lifeMin < 1.0e9);
    // 保守性标记：Goodman 那一行**已启用**
    XF_ASSERT_EQ(res.conservatismMask, (1u << 0) | (1u << 2) | (1u << 4));

    // 换 Soderberg ⇒ 报出的寿命换成 Soderberg 档（**最保守** ⇒ 最短）
    XfFatigueConfig sod = cfg;
    sod.meanStress = XF_MEAN_SODERBERG;
    XfFatigueResult res2 = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &sod, "sn", &res2));
    XF_ASSERT_TRUE(RelDiff(res2.lifeMin, 33579081.43097637) <= 1.0e-12);
    XF_ASSERT_TRUE(res2.lifeMin < res.lifeMin);
    XF_ASSERT_EQ(res2.conservatismMask, (1u << 1) | (1u << 2) | (1u << 4));

    XfAnalysis_Destroy(&ana);
}

/// ★ **部分缺失不拒绝计算**（裁定 181 裁定⑥ ④）+ **所选修正缺数据 ⇒ 拒绝**
void CaseLifePartialStrength()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    // 有 σ_UTS（400）· **无** σ_YS（0 = 未提供）
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 0.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    // **不拒绝计算**：Goodman / Gerber 可算 · Soderberg 不可算（哨兵 −1）
    XfFatigueResult res = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res));
    XF_ASSERT_TRUE(RelDiff(res.lifeGoodman, 147885298.21647188) <= 1.0e-12);
    XF_ASSERT_TRUE(RelDiff(res.lifeGerber, 807031702.9259523) <= 1.0e-12);
    XF_ASSERT_TRUE(res.lifeSoderberg == -1.0);
    XF_ASSERT_EQ(res.meanStressAvail, 3u);          // bit0 | bit1（**无** bit2）
    // 「不修正」档**照算**（部分缺失与默认档无关）
    XF_ASSERT_TRUE(RelDiff(res.lifeMin, 1.0e9) <= 1.0e-12);

    // **所选**修正缺数据 ⇒ XF_BAD_PARAM（**出参保持原值**）
    XfFatigueConfig sod = cfg;
    sod.meanStress = XF_MEAN_SODERBERG;
    XfFatigueResult bad = MakeResult();
    bad.lifeMin = 12345.0;
    XF_ASSERT_ST(XfFatigue_Life(&load, &sod, "sn", &bad), XF_BAD_PARAM);
    XF_ASSERT_TRUE(bad.lifeMin == 12345.0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **错误口径逐条对冻结头的失败矩阵块**（批 C-1 裁定③）
void CaseLifeBadPaths()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    res.lifeMin = 999.0;                       // 哨兵：失败时必须**保持原值**

    // 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfFatigue_Life(nullptr, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 999.0);
    XF_ASSERT_ST(XfFatigue_Life(&load, nullptr, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, nullptr, &res), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", nullptr), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 999.0);

    // `structSize` 不符（S-2 的拒收口径）⇒ XF_BAD_PARAM
    XfFatigueResult odd = MakeResult();
    odd.structSize = static_cast<int32_t>(sizeof(XfFatigueResult)) + 1;
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &odd), XF_BAD_PARAM);
    XfFatigueLoad oddLoad = load;
    oddLoad.structSize = static_cast<int32_t>(sizeof(XfFatigueLoad)) + 1;
    XF_ASSERT_ST(XfFatigue_Life(&oddLoad, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 999.0);

    // 曲线未注册 ⇒ XF_NOT_IMPLEMENTED（MILD）
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "nope", &res), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(res.lifeMin == 999.0);

    // 应变型 / 用户回调修正**本批未就绪** ⇒ XF_NOT_IMPLEMENTED
    //   ⚠ **绝不静默降级为「不修正」**（那会让寿命**偏乐观** ⇒ 安全风险）
    const XfMeanStressKind kinds[3] = {XF_MEAN_MORROW, XF_MEAN_SMITH, XF_MEAN_USER};
    for (int32_t k = 0; k < 3; ++k) {
        XfFatigueConfig c2 = cfg;
        c2.meanStress = kinds[k];
        XF_ASSERT_ST(XfFatigue_Life(&load, &c2, "sn", &res), XF_NOT_IMPLEMENTED);
        XF_ASSERT_TRUE(res.lifeMin == 999.0);
    }

    // 越界枚举 ⇒ XF_BAD_PARAM
    XfFatigueConfig bad = cfg;
    bad.meanStress = InvalidMeanKind();
    XF_ASSERT_ST(XfFatigue_Life(&load, &bad, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 999.0);

    // 非 `XF_FAT_SN` 档位 ⇒ XF_NOT_IMPLEMENTED（能力边界）
    XfFatigueConfig epsn = cfg;
    epsn.kind = XF_FAT_EPSN;
    XF_ASSERT_ST(XfFatigue_Life(&load, &epsn, "sn", &res), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(res.lifeMin == 999.0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **所选修正缺强度数据** ⇒ XF_BAD_PARAM；**数据自相矛盾** ⇒ XF_BAD_PARAM
void CaseLifeStrengthErrors()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    // σ_UTS 缺失（0 = 未提供）
    const XfFatigueCurve noTensile = MakeSnCurveWithStrength(0.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "notensile", noTensile));
    // σ_YS 缺失
    const XfFatigueCurve noYield = MakeSnCurveWithStrength(400.0, 0.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "noyield", noYield));
    // 自相矛盾：σ_YS > σ_UTS
    const XfFatigueCurve bad = MakeSnCurveWithStrength(400.0, 500.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "bad", bad));

    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    res.lifeMin = 777.0;

    // Goodman / Gerber 需要 σ_UTS ⇒ 缺失 ⇒ XF_BAD_PARAM（**出参保持原值**）
    XfFatigueConfig goodman = cfg;
    goodman.meanStress = XF_MEAN_GOODMAN;
    XF_ASSERT_ST(XfFatigue_Life(&load, &goodman, "notensile", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 777.0);
    XfFatigueConfig gerber = cfg;
    gerber.meanStress = XF_MEAN_GERBER;
    XF_ASSERT_ST(XfFatigue_Life(&load, &gerber, "notensile", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 777.0);
    // Soderberg 需要 σ_YS
    XfFatigueConfig soderberg = cfg;
    soderberg.meanStress = XF_MEAN_SODERBERG;
    XF_ASSERT_ST(XfFatigue_Life(&load, &soderberg, "noyield", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 777.0);
    // σ_YS > σ_UTS ⇒ **数据自相矛盾** ⇒ XF_BAD_PARAM（与所选修正无关）
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "bad", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 777.0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **「不可算」用哨兵 `−1`**（裁定 181 裁定⑥ ⑤）：曲线外推 ⇒ 该档不可算
///
/// ⚠ 数值上"算不出来"**不是状态码**（XF 纪律）⇒ 调用成功、寿命 = `−1`。
void CaseLifeNotComputable()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));

    // 幅值 400 Pa（**超出**曲线表上限 300 Pa）⇒ 修正档与不修正档**都**不可算
    XfCycleSpectrum out = MakeSpectrum();
    out.binLo = 400.0;
    XfFatigueLoad load = MakeLoad(ana, &out);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res));
    XF_ASSERT_TRUE(res.lifeMin == -1.0);
    XF_ASSERT_TRUE(res.lifeAtMax == -1.0);
    XF_ASSERT_TRUE(res.damage == -1.0);           // 同样用哨兵（**不是** 0）
    XF_ASSERT_TRUE(res.lifeGoodman == -1.0);
    XF_ASSERT_EQ(res.meanStressAvail, 0u);
    // 保守性区间：不足两档 ⇒ **没有区间**（哨兵 −1）
    XF_ASSERT_EQ(res.conservatismRangeMask, 0u);
    XF_ASSERT_TRUE(res.conservatismLifeLo[0] == -1.0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **循环谱的结构非法** ⇒ XF_BAD_PARAM（生产者义务的兜底校验）
void CaseLifeSpectrumInvalid()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    res.lifeMin = 555.0;

    // `structSize` 不符
    XfCycleSpectrum s = MakeSpectrum();
    s.structSize = static_cast<int32_t>(sizeof(XfCycleSpectrum)) + 1;
    XfFatigueLoad load = MakeLoad(ana, &s);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 555.0);

    // 形态不是 SPECTRUM
    s = MakeSpectrum();
    s.kind = XF_CYCLE_TIMEHIST;
    load = MakeLoad(ana, &s);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 555.0);

    // bin 数越界
    s = MakeSpectrum();
    s.itemCount = 0;
    load = MakeLoad(ana, &s);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_BAD_PARAM);
    s = MakeSpectrum();
    s.meanBinCount = 0;
    load = MakeLoad(ana, &s);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 555.0);

    // 分箱公比 ≤ 1（非对数分箱）
    s = MakeSpectrum();
    s.binRatio = 1.0;
    load = MakeLoad(ana, &s);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 555.0);

    // 非有限值
    s = MakeSpectrum();
    s.meanHi = std::nan("");
    load = MakeLoad(ana, &s);
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_BAD_PARAM);
    XF_ASSERT_TRUE(res.lifeMin == 555.0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **确定性**：同一输入两次调用 ⇒ 整个结果结构**逐位相同**
void CaseLifeDeterminism()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));
    cfg.meanStress = XF_MEAN_GOODMAN;

    XfFatigueResult r1 = MakeResult();
    XfFatigueResult r2 = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &r1));
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &r2));
    XF_ASSERT_TRUE(std::memcmp(&r1, &r2, sizeof(r1)) == 0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **矩阵块里另两条码**：`XF_STALE_HANDLE`（分析已销毁）与 `XF_INVALID_DATA`
///   （`logN[]` 非严格递减）—— `XfFatigue_Life` 的正控（**出参保持原值**）
///
/// ⚠ 这两条码**只在真走通那条分支**时才有意义 ⇒ 必须**实测**（不许照抄实现）。
void CaseLifeStaleAndInvalidData()
{
    // ── ① 分析销毁 ⇒ XF_STALE_HANDLE（曲线随分析释放 ⇒ 查表必然失败）──────
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    res.lifeMin = 555.0;                       // 哨兵：失败时必须**保持原值**

    XfAnalysis_Destroy(&ana);                 // 分析销毁 ⇒ 句柄悬空（世代号不匹配）
    XF_ASSERT_ST(XfFatigue_Life(&load, &cfg, "sn", &res), XF_STALE_HANDLE);
    XF_ASSERT_TRUE(res.lifeMin == 555.0);

    // ── ② `logN[]` 非严格递减 ⇒ XF_INVALID_DATA（数据不变量被破坏）───────
    //    ⚠ 登记层**只**校验结构与应力幅升序 ⇒ 这张**反的**曲线能登记进去
    //    ⇒ 校验**必须**发生在求值层（裁定 139 的 G-13）。
    XfAnalysis ana2 = XF_HANDLE_NULL;
    XfFatigueCurve bad = MakeSnCurveWithStrength(400.0, 250.0);
    bad.logN[1] = 9.0;                         // 与 logN[0] 相等 ⇒ 非严格递减
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana2, "bad", bad));
    XfFatigueLoad load2 = MakeLoad(ana2, &spectrum);
    XfFatigueResult res2 = MakeResult();
    res2.lifeMin = 666.0;
    XF_ASSERT_ST(XfFatigue_Life(&load2, &cfg, "bad", &res2), XF_INVALID_DATA);
    XF_ASSERT_TRUE(res2.lifeMin == 666.0);

    XfAnalysis_Destroy(&ana2);
}

// ─────────────────────────────────────────────────────────────────────────────
//  批 D：判定通道（`L8-FAM-FATIGUE-VERDICT` · 裁定 78 的 D9/D10 + 裁定 106）
// ─────────────────────────────────────────────────────────────────────────────

/// ★ **收敛路径**：族**每次返回 `XF_OK` 都写一次判定**（**故障为空**）
///
/// ⚠ **读回路径**：族把判定写进**该分析自己的层内上下文**（由载荷里的**分析句柄**
///   借出）⇒ ⇒ 宿主用 `XfSolver_AskVerdict` 读回 ⇒ ⇒ 与分析层步驱动读回的是
///   **同一个槽**（一分析一 ctx ⇒ 不跨分析串台）。
void CaseLifeVerdictConverged()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    const XfCycleSpectrum spectrum = MakeSpectrum();
    XfFatigueLoad load = MakeLoad(ana, &spectrum);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    // 借出**本分析自己的**层内上下文（判定与故障的公共槽在**偏移 0**）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);

    // 族**还没跑过** ⇒ 本上下文**尚无判定** ⇒ 读回是 MILD 未实现（**不是**失败）
    {
        XfFaultVerdict v{};
        std::memset(&v, 0, sizeof(v));
        XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);
    }

    XfFatigueResult res = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res));
    XF_ASSERT_TRUE(RelDiff(res.lifeMin, 1.0e9) <= 1.0e-12);

    // 族写了判定：收敛 ⇒ 「已收敛」+ **故障为空**（判定与故障**成对**解读）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    // ctx 级故障槽：收敛 ⇒ **没有故障**（MILD 未实现，**不是**失败）
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_ST(XfSolver_AskFaultCtx(ctx, &fault), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(fault == nullptr);

    XfAnalysis_Destroy(&ana);
}

/// ★ **不收敛路径**：「算不出寿命」⇒ **返 `XF_OK`** + 判定「合法终止（无解）」
///   + **有判别类别**的结构化故障 ⇒ ⇒ **族不把 MATH 段码返给编排层**
///   （裁定 106 的族层翻译义务）
///
/// ⚠ **出参仍是哨兵 `−1`**（裁定 181 裁定⑥ ⑤）⇒ 判定与故障说的是「**为什么**」
///   ⇒ ⇒ **两处都要读**（本用例两处都读）。
void CaseLifeVerdictNotComputable()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));

    // 幅值 400 Pa（**超出**曲线表上限 300 Pa）⇒ 修正档与不修正档**都**不可算
    XfCycleSpectrum out = MakeSpectrum();
    out.binLo = 400.0;
    XfFatigueLoad load = MakeLoad(ana, &out);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfFatigueResult res = MakeResult();
    const XfStatus st = XfFatigue_Life(&load, &cfg, "sn", &res);
    // ★ **裁定 106**：族层**不把 MATH 段码直接返给编排层** ⇒ 「算不出来」
    //   **不是**状态码 ⇒ ⇒ 编排层拿到的是 `XF_OK` + 判定。
    XF_ASSERT_OK(st);
    XF_ASSERT_NE(static_cast<int32_t>(st), static_cast<int32_t>(XF_MATH_DOMAIN));
    // 出参：**哨兵 `−1`**（不是 0、不是 NaN）
    XF_ASSERT_TRUE(res.lifeMin == -1.0);
    XF_ASSERT_TRUE(res.damage == -1.0);

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);
    // ⚠ **探针纪律**：断言失败后**不得**再解引用可能为空的指针（否则进程崩溃 ⇒
    //   失败报告被截断 ⇒ 读不到失败数）⇒ ⇒ 全部字段断言都在**非空**分支里。
    if (v.fault != nullptr) {
        const XfConvergeFault* fault = v.fault;
        // 故障**有判别类别**（否则 `XfSolver_ReportVerdict` 拒收 ⇒ 写不出故障）
        XF_ASSERT_NE(static_cast<int32_t>(fault->code),
                     static_cast<int32_t>(XF_CONV_F_NONE));
        // 建议动作 = **检查材料曲线**（根因 = S-N 曲线不覆盖该等效幅值）
        XF_ASSERT_EQ(static_cast<int32_t>(fault->action),
                     static_cast<int32_t>(XF_ACT_REVIEW_MATERIAL));
        XF_ASSERT_EQ(static_cast<int32_t>(fault->contactMode),
                     static_cast<int32_t>(XF_CMODE_NONE));
        // 相对欠量：正（超出曲线定义域的相对幅度）· 判据容差 = 0（零容差判据）
        XF_ASSERT_GT(fault->residRatio, 0.0);
        XF_ASSERT_EQ(fault->residTolerance, 0.0);
        // 本族**无迭代 / 无增量 / 无场 / 无网格 / 无接触** ⇒ 恒 0（**不编造**）
        XF_ASSERT_EQ(fault->iterNums, 0);
        XF_ASSERT_EQ(fault->maxIterNums, 0);
        XF_ASSERT_EQ(fault->incSize, 0.0);
        XF_ASSERT_EQ(fault->dominantDofNums, 0);
        XF_ASSERT_EQ(fault->elementMinJac, 0.0);
        XF_ASSERT_EQ(fault->contactPairNums, 0);
        // 步级记账：族不知道 ⇒ −1（交给分析层二次合并）
        XF_ASSERT_EQ(fault->stepId, -1);
        XF_ASSERT_EQ(fault->incId, -1);
        // 文字补充非空（说明**为什么**算不出来）
        XF_ASSERT_TRUE(fault->actionHint[0] != '\0');
    }

    // ctx 级故障槽与判定**成对**：按 ctx 读故障 ⇒ 与判定里的是**同一份**
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr && v.fault != nullptr) {
        XF_ASSERT_EQ(static_cast<int32_t>(f2->code), static_cast<int32_t>(v.fault->code));
    }

    XfAnalysis_Destroy(&ana);
}

/// ★ **族私有状态走 `XF_FAMILY_FATIGUE` 槽**（可观察口径：故障的 `tryNums` 填
///   **族内累计评估次数** ⇒ 宿主从**公共读出口**看到族私有计数）
///
/// ⚠ **为什么这能咬住判据**：族私有状态块是**内核私有**（宿主不得解引用）⇒ ⇒
///   唯一的公共可见口径 = 族把它写进**公共故障**的字段 ⇒ ⇒ 若族不取自己的槽
///   （或取错族槽），计数就不对 ⇒ ⇒ 本用例**咬**得住「私有状态走 `XF_FAMILY_FATIGUE`
///   槽」这条判据。
/// ⚠ **跨分析隔离**（裁定 78 的 D6）：另一个分析的计数**从 1 起** ⇒ 不串台。
void CaseLifeVerdictPrivateState()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfFatigueCurve curve = MakeSnCurveWithStrength(400.0, 250.0);
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana, "sn", curve));
    XfCycleSpectrum out = MakeSpectrum();
    out.binLo = 400.0;                      // ⇒ 不可算 ⇒ 才有故障可读计数
    XfFatigueLoad load = MakeLoad(ana, &out);

    XfFatigueConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFatigue_Defaults(&cfg));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 第 1 次评估 ⇒ 族内计数 1
    XfFatigueResult res = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res));
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_EQ(f1->tryNums, 1);
    }

    // 第 2 次评估 ⇒ 族内计数 2（**分析级、跨步累积、不随步清**）
    XfFatigueResult res2 = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load, &cfg, "sn", &res2));
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr) {
        XF_ASSERT_EQ(f2->tryNums, 2);
    }

    // 跨分析隔离：另一个分析 ⇒ 计数**从 1 起**（**不串台**）
    XfAnalysis ana2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(MakeAnalysisWithCurve(&ana2, "sn", curve));
    XfFatigueLoad load2 = MakeLoad(ana2, &out);
    XfSolverCtx* ctx2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana2, &ctx2));
    XfFatigueResult res3 = MakeResult();
    XF_ASSERT_OK(XfFatigue_Life(&load2, &cfg, "sn", &res3));
    const XfConvergeFault* f3 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx2, &f3));
    XF_ASSERT_TRUE(f3 != nullptr);
    if (f3 != nullptr) {
        XF_ASSERT_EQ(f3->tryNums, 1);
    }

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&ana2);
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
    CaseLifeThreeTiers();
    CaseLifeSelectedCorrection();
    CaseLifePartialStrength();
    CaseLifeBadPaths();
    CaseLifeStrengthErrors();
    CaseLifeNotComputable();
    CaseLifeSpectrumInvalid();
    CaseLifeDeterminism();
    CaseLifeStaleAndInvalidData();
    CaseLifeVerdictConverged();
    CaseLifeVerdictNotComputable();
    CaseLifeVerdictPrivateState();
    XfTest::Report("Unit/Solver/Fatigue");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
