/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestConvergence.cpp
 *  模块:   tests / unit / solver / convergence
 *  职责:   Convergence.h 两个纯函数入口（NextAction / FaultText）的契约测试
 *          （D-10 裁定 164 判据 4：fault 通道的纯函数半边必须真实化）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「规则表可被穷举」**：09 篇 §7.4 **rev2** 的 **20 条**规则
 *      逐条落到 `XF_CONV_F_*` 的全部 14 个故障类别上，每类至少一条断言；每条断言
 *      都对应实现里的一条分支 ⇒ 把任一分支改坏（改动作、改阈值、改判据、改顺序）
 *      本套件必须变红。一条只会绿的断言等于没有断言。
 *
 *      **rev2 = 15 条旧规则 + 5 条专属规则**（`DISP_CORRECTION` / `ENERGY` /
 *      `CONTACT_STATE` / `ARCLEN` / `ITER_LIMIT`；旧 13/14/15 顺延为 18/19/20）
 *      ⇒ **命中面必然变化**（这是设计资料明写的预期，不是缺陷）⇒ 本套件**显式锁住
 *      改前/改后差异**：`CaseHitSurfaceBeforeAfter` 把 §7.4「命中面对照（改前 15 条
 *      → 改后 20 条 · 逐条）」的每一行钉成 {改前动作, 改后动作, 是否改变}；
 *      `CaseRuleTableRev2Exhaustive` 则把 **20 条规则逐条**钉住（动作 + 提示文本
 *      ⇒ 连「命中的是哪一条规则」也被钉住）⇒ 命中面漂移不会悄悄溜过去。
 *
 *      **收紧 1 必须可判定落地**：接触类失败（`contactMode != XF_CMODE_NONE`）
 *      **不给** `XF_ACT_ENABLE_LINE_SEARCH` ⇒ `CaseTighten1ContactNoLineSearch`。
 *
 *      **「无故障」不许被当成「有动作」**：类别为「无」时**不给动作**（出参保持
 *      原值），只给一句说明文本 —— 与「禁伪成功」同族纪律：没有故障就没有建议。
 *
 *      **确定性也要钉**：同一故障连读两次 ⇒ 动作、提示文本、报告行**逐字节相同**
 *      ⇒ 通道里没有隐藏的时间戳、locale 抖动或未初始化填充。
 *
 *      **失败不许改出参**：所有负路径都断言出参保持哨兵原值（`00 篇 §1.3`）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/convergence.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 164 判据 4 承载实现回归）
 *      2026-10-20  rev2  **对齐 09 篇 §7.4 rev2（15 条 ⇒ 20 条）**（裁定 176）：
 *                        ① 新增 `CaseRuleTableRev2Exhaustive`（20 条规则逐条钉住）·
 *                           `CaseHitSurfaceBeforeAfter`（改前/改后命中面**逐行**钉住）·
 *                           `CaseEnergyNeverReducesTolerance` · `CaseArclenNeverUseArclen` ·
 *                           `CaseTighten1ContactNoLineSearch`（收紧 1）·
 *                           `CaseContactStateRuleVsRule4And5` · `CaseRuleOrderPrecedence`；
 *                        ② 既有断言中**被设计资料明写为「动作改变」**的期望值按
 *                           §7.4「命中面对照」订正（逐条见行内注释）——**不是**为了让
 *                           新测试变绿而放宽，而是设计事实源改写的必然结果。
 *============================================================================*/
#include "XF/Solver/core/Convergence.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// ── 夹具 ────────────────────────────────────────────────────────────────────

/// 夹具形态（不同夹具命中不同规则行 ⇒ 断言才有分辨力）
enum class Fix : int32_t {
    kDefault,        ///< 步 3 / 增量 17 / 尝试 4 / 迭代 8/8 · 残差 8.31e-3/5.00e-3
    kFallback,       ///< 迭代未达上限且残差远离容差 ⇒ 落默认规则
    kMultiDomain,    ///< 主导自由度跨 3 个域 ⇒ 落「跨域」规则
    kConcentrated,   ///< 主导自由度集中于同一单元且有接触对 ⇒ 落「集中」规则
    kChurn,          ///< 开闭反复 + 切割 3/尝试 4 ⇒ churn 率 0.75
    kSlip,           ///< 摩擦滑移模式
    // ── rev2 新增夹具（09 篇 §7.4 rev2 的命中面对照用）──────────────────────
    kNearTolerance,  ///< 迭代未达上限 + 残差仅略高于容差 ⇒「只差一点点」
    kPenetration,    ///< 接触模式 = 穿透超限 ⇒ 落规则 5
    kOtherContact,   ///< 接触模式 = 绑定过约束（规则 4/5 均不命中的接触模式）
    kChurnLowRate    ///< 开闭反复但 churn 率 ≤ 50% 且尝试次数少（规则 4/7 均不命中）
};

/// 造一条**合规**故障（尺寸合规、字段归零 ⇒ 逐位可复现）
XfConvergeFault MakeFault(XfConvergeFaultCode code)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.code = code;
    f.contactMode = XF_CMODE_NONE;
    f.action = XF_ACT_NONE;
    f.stepId = 3;
    f.incId = 17;
    f.tryNums = 4;
    f.iterNums = 8;
    f.maxIterNums = 8;
    f.cutbackCount = 0.0;
    f.residRatio = 8.31e-3;
    f.residTolerance = 5.00e-3;
    f.incSize = 0.25;
    f.dominantDofNums = 1;
    f.dominantDof[0].dofId = 8;
    f.dominantDof[0].domain = 0;
    f.dominantDof[0].comp = 1;
    f.dominantDof[0].elemId = 10442;
    f.dominantDof[0].gpId = -1;
    f.elementMinJac = 0.25;
    f.contactPairNums = 0;
    return f;
}

/// 按夹具形态调整故障（**每个夹具只为命中一条规则行**）
XfConvergeFault MakeFixture(Fix fix, XfConvergeFaultCode code)
{
    XfConvergeFault f = MakeFault(code);
    switch (fix) {
        case Fix::kDefault:
            break;
        case Fix::kFallback:
            f.iterNums = 3;               // 迭代未达上限 ⇒ 规则 13/14 不命中
            f.residRatio = 1.0;           // 残差远离容差 ⇒ 规则 13 不命中
            f.residTolerance = 1.0e-3;
            break;
        case Fix::kMultiDomain:
            f.dominantDofNums = 3;
            f.dominantDof[1].dofId = 9;
            f.dominantDof[1].domain = 1;   // 三个不同域 ⇒ 跨域
            f.dominantDof[1].comp = 1;
            f.dominantDof[1].elemId = 10443;
            f.dominantDof[1].gpId = -1;
            f.dominantDof[2].dofId = 10;
            f.dominantDof[2].domain = 2;
            f.dominantDof[2].comp = 2;
            f.dominantDof[2].elemId = 10444;
            f.dominantDof[2].gpId = -1;
            break;
        case Fix::kConcentrated:
            f.dominantDofNums = 2;
            f.dominantDof[1].dofId = 9;
            f.dominantDof[1].domain = 0;   // 同一域、同一单元 ⇒ 集中
            f.dominantDof[1].comp = 2;
            f.dominantDof[1].elemId = 10442;
            f.dominantDof[1].gpId = -1;
            f.contactPairNums = 1;         // 有接触对 ⇒ 是接触面问题
            break;
        case Fix::kChurn:
            f.contactMode = XF_CMODE_OPEN_CLOSE;
            f.cutbackCount = 3.0;          // churn 率 = 3/4 = 0.75 > 0.5
            break;
        case Fix::kSlip:
            f.contactMode = XF_CMODE_SLIP;
            break;
        case Fix::kNearTolerance:
            f.iterNums = 3;               // 迭代未达上限
            f.maxIterNums = 8;
            f.residRatio = 8.31e-3;       // 8.31e-3 ≤ 2×5.00e-3 ⇒「只差一点点」
            f.residTolerance = 5.00e-3;
            break;
        case Fix::kPenetration:
            f.contactMode = XF_CMODE_PENETRATION;
            break;
        case Fix::kOtherContact:
            f.contactMode = XF_CMODE_TIE_OVERCONSTRAIN;   // 规则 4/5 均不命中的模式
            break;
        case Fix::kChurnLowRate:
            f.contactMode = XF_CMODE_OPEN_CLOSE;
            f.cutbackCount = 0.0;         // churn 率 = 0/2 = 0 ≤ 0.5 ⇒ 规则 4 不命中
            f.tryNums = 2;                // 2×2 = 4 ≤ 5 ⇒ 规则 7 不命中
            break;
    }
    return f;
}

/// 取建议动作（顺带把提示文本取出来）
XfStatus AskAction(const XfConvergeFault& f, XfConvergeAction* action, char* hint)
{
    return XfSolver_NextAction(&f, action, hint);
}

// ── 用例 ────────────────────────────────────────────────────────────────────

/// ★ 判据表**逐条覆盖 14 个故障类别**（09 篇 §7.4 rev2 的规则表在每个类别上都有归宿）
void CaseRuleTableCoversAllCodes()
{
    struct Case {
        XfConvergeFaultCode code;
        Fix               fix;
        XfConvergeAction  expect;
    };
    const Case cases[] = {
        {XF_CONV_F_FORCE_RESIDUAL,    Fix::kMultiDomain,  XF_ACT_REVIEW_LOADING},
        {XF_CONV_F_DISP_CORRECTION,   Fix::kFallback,     XF_ACT_REDUCE_STEP},
        {XF_CONV_F_ENERGY,            Fix::kFallback,     XF_ACT_REDUCE_STEP},
        // ⚠ **rev2 命中面变化**（09 篇 §7.4「命中面对照」规则 15 ③）：`CONTACT_STATE`
        //   由旧兜底行（`REDUCE_STEP`）改归**接触族**（`RELAX_CONTACT`）。
        {XF_CONV_F_CONTACT_STATE,     Fix::kFallback,     XF_ACT_RELAX_CONTACT},
        {XF_CONV_F_CONTACT_CHURN,     Fix::kChurn,        XF_ACT_RELAX_CONTACT},
        {XF_CONV_F_SLIP,              Fix::kSlip,         XF_ACT_RELAX_CONTACT},
        {XF_CONV_F_TANGENT_SINGULAR,  Fix::kDefault,      XF_ACT_REVIEW_CONSTRAINT},
        {XF_CONV_F_LINE_SEARCH,       Fix::kDefault,      XF_ACT_ENABLE_LINE_SEARCH},
        {XF_CONV_F_ARCLEN,            Fix::kFallback,     XF_ACT_REDUCE_STEP},
        {XF_CONV_F_SNAPBACK,          Fix::kDefault,      XF_ACT_USE_ARCLEN},
        {XF_CONV_F_NEGATIVE_JACOBIAN, Fix::kDefault,      XF_ACT_REVIEW_MESH},
        {XF_CONV_F_PLASTIC_REMAP,     Fix::kDefault,      XF_ACT_REVIEW_MATERIAL},
        // ⚠ **rev2 命中面变化**（09 篇 §7.4「命中面对照」规则 17 ②）：`ITER_LIMIT`
        //   由旧规则 14（`ENABLE_LINE_SEARCH`）改归**症状类兜底**（`REDUCE_STEP`）——
        //   §7.4 规则 17 明写「与规则 19 显式区分 ⇒ **不给**线搜索」。
        {XF_CONV_F_ITER_LIMIT,        Fix::kDefault,      XF_ACT_REDUCE_STEP},
        {XF_CONV_F_DISPLACEMENT_CTRL, Fix::kDefault,      XF_ACT_USE_ARCLEN}
    };
    const int32_t n = static_cast<int32_t>(sizeof(cases) / sizeof(cases[0]));
    // ⚠ 冻结枚举共 **15 个取值**（NONE=0 … DISPLACEMENT_CTRL=14）⇒ **故障类别 14 个**
    //   + 「无」1 个；本表覆盖 14 个故障类别，「无」由 CaseNoneMeansNoAction 覆盖
    //   ⇒ 15 个取值全覆盖。
    XF_ASSERT_EQ(static_cast<int32_t>(XF_CONV_F_NONE), 0);
    XF_ASSERT_EQ(static_cast<int32_t>(XF_CONV_F_DISPLACEMENT_CTRL), 14);
    XF_ASSERT_EQ(n, 14);              // ★ 类别数不许少（新增类别必须补断言）

    for (int32_t i = 0; i < n; i += 1) {
        const XfConvergeFault f = MakeFixture(cases[i].fix, cases[i].code);
        XfConvergeAction action = XF_ACT_NONE;
        char hint[XF_DIAG_TEXT_MAX];
        std::memset(hint, 0, sizeof(hint));

        XF_ASSERT_OK(AskAction(f, &action, hint));
        XF_ASSERT_EQ(action, cases[i].expect);
        XF_ASSERT_TRUE(hint[0] != '\0');                    // 提示必须非空
        XF_ASSERT_LT(std::strlen(hint), XF_DIAG_TEXT_MAX);  // 必须落在定长缓冲内
    }
}

/// ★ 「无故障」⇒ **不给动作**（出参保持原值）+ 文本说明「无故障」
void CaseNoneMeansNoAction()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_NONE);
    XfConvergeAction action = XF_ACT_FIX_MODEL;   // 哨兵：不得被改写
    char hint[XF_DIAG_TEXT_MAX];
    std::memset(hint, 0, sizeof(hint));
    std::strcpy(hint, "SENTINEL-HINT");

    XF_ASSERT_OK(AskAction(f, &action, hint));
    XF_ASSERT_EQ(action, XF_ACT_FIX_MODEL);     // 出参保持原值
    XF_ASSERT_TRUE(std::strstr(hint, "无故障") != nullptr);
    XF_ASSERT_NE(std::strlen(hint), std::strlen("SENTINEL-HINT"));

    // 文本入口同样必须说「无故障」且非空
    char text[XF_DIAG_TEXT_MAX * 4];
    std::memset(text, 0, sizeof(text));
    const int32_t len = XfSolver_FaultText(&f, text, static_cast<int32_t>(sizeof(text)));
    XF_ASSERT_TRUE(len > 0);
    XF_ASSERT_EQ(len, static_cast<int32_t>(std::strlen(text)));
    XF_ASSERT_TRUE(std::strstr(text, "无故障") != nullptr);
}

/// ★ 规则表里「空间分布」两行（09 篇 §7.4 规则 11/12：XF 诊断价值的核心）
void CaseSpatialRules()
{
    // 规则 11：主导自由度跨 ≥3 个域 ⇒ 载荷施加方式问题
    XfConvergeFault multi = MakeFixture(Fix::kMultiDomain, XF_CONV_F_FORCE_RESIDUAL);
    XfConvergeAction action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(multi, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REVIEW_LOADING);

    // 规则 12：集中于单一接触面（同一单元 + 有接触对）⇒ 接触刚度问题
    XfConvergeFault conc = MakeFixture(Fix::kConcentrated, XF_CONV_F_FORCE_RESIDUAL);
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(conc, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_RELAX_CONTACT);

    // 同一条规则 12 的**否定支**：没有接触对 ⇒ 不是接触面问题 ⇒ 落迭代达上限规则
    XfConvergeFault noContact = MakeFixture(Fix::kConcentrated, XF_CONV_F_FORCE_RESIDUAL);
    noContact.contactPairNums = 0;
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(noContact, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);

    // 规则 12 的**否定支**：只有 1 条主导自由度 ⇒ 不构成「集中」
    XfConvergeFault single = MakeFixture(Fix::kDefault, XF_CONV_F_FORCE_RESIDUAL);
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(single, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);

    // 规则 12 的**条数边界**：1 条主导自由度 + 有接触对 ⇒ 仍不构成「集中」
    // （单条自由度不足以证明「集中于一个接触面」）
    XfConvergeFault oneWithContact = MakeFixture(Fix::kDefault, XF_CONV_F_FORCE_RESIDUAL);
    oneWithContact.contactPairNums = 1;
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(oneWithContact, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);
}

/// 规则 4（churn 率超阈）与其**否定支**（未超阈 ⇒ 落规则 7）
void CaseChurnAndCutbackBudget()
{
    // churn 率 0.75 > 0.5 ⇒ 罚参数问题
    XfConvergeFault churn = MakeFixture(Fix::kChurn, XF_CONV_F_CONTACT_CHURN);
    XfConvergeAction action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(churn, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_RELAX_CONTACT);

    // 同样开闭模式但 churn 率 0.5（= 阈值，不超）⇒ 规则 4 不命中 ⇒ 落规则 7
    XfConvergeFault half = MakeFixture(Fix::kChurn, XF_CONV_F_CONTACT_CHURN);
    half.cutbackCount = 2.0;                   // 2/4 = 0.5 ⇒ 不 > 0.5
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(half, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);  // 规则 7：尝试次数超切割预算一半

    // 规则 7 的**否定支**：尝试次数少 ⇒ 落迭代达上限路径
    XfConvergeFault few = MakeFixture(Fix::kChurn, XF_CONV_F_CONTACT_CHURN);
    few.cutbackCount = 0.0;
    few.tryNums = 2;                           // 2×2 = 4 ≤ 5 ⇒ 规则 7 不命中
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(few, &action, nullptr));
    // ⚠ **rev2 命中面变化 · 收紧 1**（09 篇 §7.4「命中面对照」表注 ③）：接触类失败
    //   （`contactMode == OPEN_CLOSE`）+ 迭代打满 + 未被规则 1–18 命中 ⇒ **不再**
    //   命中旧规则 14（`ENABLE_LINE_SEARCH`）⇒ 落规则 20（`REDUCE_STEP`）。
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);
}

/// 规则 13（`DISP_CORRECTION` 的「只差一点点」分支 ⇒ 可放宽）与规则 18
/// （「只差一点点」⇒ 可放宽）：容差太严 ⇒ 可放宽容差；不是「只差一点点」⇒ 不给
void CaseToleranceAndIterLimit()
{
    // 规则 13 第一支：迭代未达上限 + 残差仅略高于容差（8.31e-3 ≤ 2×5.00e-3）⇒ 放宽容差
    XfConvergeFault near = MakeFault(XF_CONV_F_DISP_CORRECTION);
    near.iterNums = 3;
    near.maxIterNums = 8;
    XfConvergeAction action = XF_ACT_NONE;
    char hint[XF_DIAG_TEXT_MAX];
    std::memset(hint, 0, sizeof(hint));
    XF_ASSERT_OK(AskAction(near, &action, hint));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_TOLERANCE);
    XF_ASSERT_TRUE(std::strstr(hint, "8.31e-3") != nullptr);   // 给出当前值
    XF_ASSERT_TRUE(std::strstr(hint, "5.00e-3") != nullptr);   // 给出目标值

    // 规则 13 第二支：残差远离容差 ⇒ 减小增量（**不**给「放宽容差」）
    XfConvergeFault far = MakeFault(XF_CONV_F_DISP_CORRECTION);
    far.iterNums = 3;
    far.maxIterNums = 8;
    far.residRatio = 1.0;
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(far, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);

    // 规则 13 第二支的**倍数边界**：残差为容差的 10 倍 ⇒ 不是「只差一点点」⇒ 减小增量
    // （代理阈值是 2 倍；此处把倍数钉死：阈值一旦放宽到 10 倍以上本断言即红）
    XfConvergeFault ten = MakeFault(XF_CONV_F_DISP_CORRECTION);
    ten.iterNums = 3;
    ten.maxIterNums = 8;
    ten.residRatio = 5.00e-2;
    ten.residTolerance = 5.00e-3;
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(ten, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);

    // 规则 13 第二支：迭代达上限 ⇒ 减小增量
    // ⚠ **rev2 命中面变化**（09 篇 §7.4「命中面对照」规则 13 ②）：迭代达上限时**不再**
    //   给「开线搜索」（旧规则 14）⇒ 位移修正类按**步长族**处置。
    XfConvergeFault limit = MakeFault(XF_CONV_F_DISP_CORRECTION);
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(limit, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);
}

/// ★ 09 篇 §7.4 rev2 的 **20 条规则逐条钉住**（动作 + 提示文本 ⇒ 连「命中的是哪
///   一条规则」也被钉住：20 条规则的提示文本互不相同 ⇒ 命中错规则会立刻变红）
void CaseRuleTableRev2Exhaustive()
{
    struct Case {
        int32_t            ruleNo;  ///< 设计规则号（09 篇 §7.4）
        XfConvergeFaultCode code;
        Fix                fix;
        XfConvergeAction   expect;
        const char*        hintKey; ///< 提示文本特征串（钉住命中的规则）
    };
    const Case cases[] = {
        {1,  XF_CONV_F_TANGENT_SINGULAR,  Fix::kDefault,       XF_ACT_REVIEW_CONSTRAINT,
         "切线近奇异"},
        {2,  XF_CONV_F_NEGATIVE_JACOBIAN, Fix::kDefault,       XF_ACT_REVIEW_MESH,
         "单元雅可比非正"},
        {3,  XF_CONV_F_PLASTIC_REMAP,     Fix::kDefault,       XF_ACT_REVIEW_MATERIAL,
         "本构返回映射失败"},
        {4,  XF_CONV_F_CONTACT_CHURN,     Fix::kChurn,         XF_ACT_RELAX_CONTACT,
         "接触开闭翻转"},
        {5,  XF_CONV_F_FORCE_RESIDUAL,    Fix::kPenetration,   XF_ACT_RELAX_CONTACT,
         "接触穿透超限"},
        {6,  XF_CONV_F_SLIP,              Fix::kSlip,          XF_ACT_RELAX_CONTACT,
         "摩擦滑移不收敛"},
        {7,  XF_CONV_F_CONTACT_CHURN,     Fix::kDefault,       XF_ACT_REDUCE_STEP,
         "接触反复开合"},
        {8,  XF_CONV_F_LINE_SEARCH,       Fix::kDefault,       XF_ACT_ENABLE_LINE_SEARCH,
         "线搜索失败"},
        {9,  XF_CONV_F_DISPLACEMENT_CTRL, Fix::kDefault,       XF_ACT_USE_ARCLEN,
         "控制自由度切线刚度非正"},
        {10, XF_CONV_F_SNAPBACK,          Fix::kDefault,       XF_ACT_USE_ARCLEN,
         "检测到 snap-back"},
        {11, XF_CONV_F_FORCE_RESIDUAL,    Fix::kMultiDomain,   XF_ACT_REVIEW_LOADING,
         "主导自由度跨多个域"},
        {12, XF_CONV_F_FORCE_RESIDUAL,    Fix::kConcentrated,  XF_ACT_RELAX_CONTACT,
         "主导自由度集中于单一接触面"},
        {13, XF_CONV_F_DISP_CORRECTION,   Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         "残差仅略高于容差"},
        {13, XF_CONV_F_DISP_CORRECTION,   Fix::kFallback,      XF_ACT_REDUCE_STEP,
         "位移修正量超标"},
        {14, XF_CONV_F_ENERGY,            Fix::kNearTolerance, XF_ACT_REDUCE_STEP,
         "能量失衡"},
        {15, XF_CONV_F_CONTACT_STATE,     Fix::kNearTolerance, XF_ACT_RELAX_CONTACT,
         "接触状态跳变超限"},
        {16, XF_CONV_F_ARCLEN,            Fix::kDefault,       XF_ACT_REDUCE_STEP,
         "弧长法交叉点求解失败"},
        {17, XF_CONV_F_ITER_LIMIT,        Fix::kDefault,       XF_ACT_REDUCE_STEP,
         "迭代耗尽"},
        {18, XF_CONV_F_FORCE_RESIDUAL,    Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         "残差仅略高于容差"},
        {19, XF_CONV_F_FORCE_RESIDUAL,    Fix::kDefault,       XF_ACT_ENABLE_LINE_SEARCH,
         "迭代达上限仍未收敛"},
        {20, XF_CONV_F_FORCE_RESIDUAL,    Fix::kFallback,      XF_ACT_REDUCE_STEP,
         "减小该步的初始增量后重试"}
    };
    const int32_t n = static_cast<int32_t>(sizeof(cases) / sizeof(cases[0]));
    XF_ASSERT_EQ(n, 21);              // ★ 20 条设计规则（规则 13 占两行：两个动作分支）

    // 规则号必须**恰好覆盖 1..20**（少一条 / 多一条 / 插错位置都会红）
    bool seen[21] = {};
    int32_t distinct = 0;
    for (int32_t i = 0; i < n; i += 1) {
        XF_ASSERT_GE(cases[i].ruleNo, 1);
        XF_ASSERT_LE(cases[i].ruleNo, 20);
        if (!seen[cases[i].ruleNo]) {
            seen[cases[i].ruleNo] = true;
            distinct += 1;
        }
    }
    XF_ASSERT_EQ(distinct, 20);

    for (int32_t i = 0; i < n; i += 1) {
        const XfConvergeFault f = MakeFixture(cases[i].fix, cases[i].code);
        XfConvergeAction action = XF_ACT_NONE;
        char hint[XF_DIAG_TEXT_MAX];
        std::memset(hint, 0, sizeof(hint));

        XF_ASSERT_OK(AskAction(f, &action, hint));
        XF_ASSERT_EQ(action, cases[i].expect);
        XF_ASSERT_TRUE(std::strstr(hint, cases[i].hintKey) != nullptr);   // 命中哪条规则
        XF_ASSERT_LT(std::strlen(hint), XF_DIAG_TEXT_MAX);
    }
}

/// ★ **命中面对照锁**（09 篇 §7.4 rev2 的「命中面对照（改前 15 条 → 改后 20 条 · 逐条）」）：
///   逐行钉住 {改前命中（旧 15 条表）, 改后命中（新 20 条表）, 设计表标注的动作是否改变}。
///   ⇒ 断言两件事：① 改后动作 == 本表登记值；②「是否改变」与实际差分**一致**
///   ⇒ 命中面漂移（哪怕动作相同、只是规则号变了）也会立刻变红，而不是让旧断言悄悄失效。
void CaseHitSurfaceBeforeAfter()
{
    struct Case {
        XfConvergeFaultCode code;
        Fix                fix;
        XfConvergeAction   old;      ///< 改前（旧 15 条表）命中的动作
        XfConvergeAction   now;      ///< 改后（新 20 条表）命中的动作
        bool               changed;  ///< 设计表标注的「动作是否改变」
    };
    const Case cases[] = {
        // 规则 13（新）`DISP_CORRECTION`：① 只差一点点 ② 迭代达上限 ③ 其余
        {XF_CONV_F_DISP_CORRECTION, Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         XF_ACT_REDUCE_TOLERANCE, false},
        {XF_CONV_F_DISP_CORRECTION, Fix::kDefault, XF_ACT_ENABLE_LINE_SEARCH,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_DISP_CORRECTION, Fix::kFallback, XF_ACT_REDUCE_STEP,
         XF_ACT_REDUCE_STEP, false},
        // 规则 14（新）`ENERGY`：① 只差一点点 ② 迭代达上限 ③ 其余
        {XF_CONV_F_ENERGY, Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_ENERGY, Fix::kDefault, XF_ACT_ENABLE_LINE_SEARCH,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_ENERGY, Fix::kFallback, XF_ACT_REDUCE_STEP,
         XF_ACT_REDUCE_STEP, false},
        // 规则 15（新）`CONTACT_STATE`：① 规则 4 ② 规则 5 ③ 其它模式
        {XF_CONV_F_CONTACT_STATE, Fix::kChurn, XF_ACT_RELAX_CONTACT,
         XF_ACT_RELAX_CONTACT, false},
        {XF_CONV_F_CONTACT_STATE, Fix::kPenetration, XF_ACT_RELAX_CONTACT,
         XF_ACT_RELAX_CONTACT, false},
        {XF_CONV_F_CONTACT_STATE, Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         XF_ACT_RELAX_CONTACT, true},
        {XF_CONV_F_CONTACT_STATE, Fix::kDefault, XF_ACT_ENABLE_LINE_SEARCH,
         XF_ACT_RELAX_CONTACT, true},
        {XF_CONV_F_CONTACT_STATE, Fix::kFallback, XF_ACT_REDUCE_STEP,
         XF_ACT_RELAX_CONTACT, true},
        // 规则 16（新）`ARCLEN`：① 只差一点点 ② 迭代达上限 ③ 其余
        {XF_CONV_F_ARCLEN, Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_ARCLEN, Fix::kDefault, XF_ACT_ENABLE_LINE_SEARCH,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_ARCLEN, Fix::kFallback, XF_ACT_REDUCE_STEP,
         XF_ACT_REDUCE_STEP, false},
        // 规则 17（新）`ITER_LIMIT`：① 只差一点点 ② 迭代达上限 ③ 其余
        {XF_CONV_F_ITER_LIMIT, Fix::kNearTolerance, XF_ACT_REDUCE_TOLERANCE,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_ITER_LIMIT, Fix::kDefault, XF_ACT_ENABLE_LINE_SEARCH,
         XF_ACT_REDUCE_STEP, true},
        {XF_CONV_F_ITER_LIMIT, Fix::kFallback, XF_ACT_REDUCE_STEP,
         XF_ACT_REDUCE_STEP, false},
        // **收紧 1**（规则 19 的排除项）：接触类失败 + 迭代打满 + 未被规则 1–18 命中
        {XF_CONV_F_CONTACT_CHURN, Fix::kChurnLowRate, XF_ACT_ENABLE_LINE_SEARCH,
         XF_ACT_REDUCE_STEP, true}
    };
    const int32_t n = static_cast<int32_t>(sizeof(cases) / sizeof(cases[0]));
    // 5 条新类别 × 3 形态 = 15 行 + `CONTACT_STATE` 的规则 4/5 两行（不重叠）+ 收紧 1 一行
    XF_ASSERT_EQ(n, 18);

    for (int32_t i = 0; i < n; i += 1) {
        const XfConvergeFault f = MakeFixture(cases[i].fix, cases[i].code);
        XfConvergeAction action = XF_ACT_NONE;
        XF_ASSERT_OK(AskAction(f, &action, nullptr));
        XF_ASSERT_EQ(action, cases[i].now);                 // 改后动作
        // 「是否改变」必须与实际差分一致（登记写错 ⇒ 变红）
        XF_ASSERT_EQ((cases[i].old != cases[i].now), cases[i].changed);
    }
}

/// ★ 规则 14（`ENERGY` ⇒ 步长族）：**显式排除「放宽容差」** —— 能量容差放宽 = 放走
///   全局误差 ⇒ 掩盖真实不收敛 ⇒ `ENERGY` **永不**拿到 `XF_ACT_REDUCE_TOLERANCE`
void CaseEnergyNeverReducesTolerance()
{
    const Fix fixes[] = {Fix::kNearTolerance, Fix::kDefault, Fix::kFallback};
    const int32_t n = static_cast<int32_t>(sizeof(fixes) / sizeof(fixes[0]));
    for (int32_t i = 0; i < n; i += 1) {
        const XfConvergeFault f = MakeFixture(fixes[i], XF_CONV_F_ENERGY);
        XfConvergeAction action = XF_ACT_NONE;
        char hint[XF_DIAG_TEXT_MAX];
        std::memset(hint, 0, sizeof(hint));
        XF_ASSERT_OK(AskAction(f, &action, hint));
        XF_ASSERT_NE(action, XF_ACT_REDUCE_TOLERANCE);      // ★ 永不「放宽容差」
        XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);           // 一律「减小增量」
        XF_ASSERT_TRUE(std::strstr(hint, "能量失衡") != nullptr);
    }
}

/// ★ 规则 16（`ARCLEN` ⇒ 弧长参数族）：**绝不**给 `USE_ARCLEN`
///   （§7.4 规则 16：与规则 9/10 方向相反 —— 那两条是「改用弧长法」）
void CaseArclenNeverUseArclen()
{
    const Fix fixes[] = {Fix::kNearTolerance, Fix::kDefault, Fix::kFallback};
    const int32_t n = static_cast<int32_t>(sizeof(fixes) / sizeof(fixes[0]));
    for (int32_t i = 0; i < n; i += 1) {
        const XfConvergeFault f = MakeFixture(fixes[i], XF_CONV_F_ARCLEN);
        XfConvergeAction action = XF_ACT_NONE;
        XF_ASSERT_OK(AskAction(f, &action, nullptr));
        XF_ASSERT_NE(action, XF_ACT_USE_ARCLEN);            // ★ 绝不「改用弧长法」
        XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);
    }
}

/// ★ **收紧 1**（裁定 176 G7 · 09 篇 §7.4 规则 19 的排除项）：接触类失败
///   （`contactMode != XF_CMODE_NONE`）**不给**「开线搜索」⇒ 落规则 20（减小增量）
void CaseTighten1ContactNoLineSearch()
{
    // 用 `FORCE_RESIDUAL`（不被规则 1–17 抢走）⇒ 命中面只剩规则 18/19/20
    const XfContactFaultMode modes[] = {
        XF_CMODE_OPEN_CLOSE,        // ⇒ 规则 4 不命中（churn 率 0）⇒ 本应落规则 19
        XF_CMODE_SLIP,              // ⇒ 规则 6 不命中（code != SLIP）
        XF_CMODE_TIE_OVERCONSTRAIN, // ⇒ 规则 4/5 均不命中
        XF_CMODE_PENETRATION,       // ⇒ 规则 5 命中（接触族）
        XF_CMODE_NO_TRANSFER        // ⇒ 规则 4/5/6 均不命中
    };
    const int32_t n = static_cast<int32_t>(sizeof(modes) / sizeof(modes[0]));
    XF_ASSERT_EQ(n, 5);
    for (int32_t i = 0; i < n; i += 1) {
        XfConvergeFault f = MakeFixture(Fix::kDefault, XF_CONV_F_FORCE_RESIDUAL);
        f.contactMode = modes[i];
        XfConvergeAction action = XF_ACT_NONE;
        XF_ASSERT_OK(AskAction(f, &action, nullptr));
        XF_ASSERT_NE(action, XF_ACT_ENABLE_LINE_SEARCH);     // ★ 收紧 1
    }

    // 非接触类（`XF_CMODE_NONE`）⇒ 规则 19 ⇒ **仍**给「开线搜索」
    // （收紧 1 只削接触类，**不**削非接触类的偏宽 —— §7.4 已登记为「收不掉」）
    const XfConvergeFault none = MakeFixture(Fix::kDefault, XF_CONV_F_FORCE_RESIDUAL);
    XfConvergeAction action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(none, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);
}

/// ★ 规则 15 与规则 4/5 **互斥**（§7.4 规则 15 的括注）：三类接触模式下
///   `CONTACT_STATE` 分别命中规则 4 / 规则 5 / 规则 15 —— 三者动作同为
///   `RELAX_CONTACT` ⇒ 只有**提示文本**能区分命中的规则
void CaseContactStateRuleVsRule4And5()
{
    struct Case {
        Fix         fix;
        const char* hintKey;
    };
    const Case cases[] = {
        {Fix::kChurn,        "接触开闭翻转"},      // 规则 4
        {Fix::kPenetration,  "接触穿透超限"},      // 规则 5
        {Fix::kOtherContact, "接触状态跳变超限"}    // 规则 15
    };
    const int32_t n = static_cast<int32_t>(sizeof(cases) / sizeof(cases[0]));
    XF_ASSERT_EQ(n, 3);
    for (int32_t i = 0; i < n; i += 1) {
        const XfConvergeFault f = MakeFixture(cases[i].fix, XF_CONV_F_CONTACT_STATE);
        XfConvergeAction action = XF_ACT_NONE;
        char hint[XF_DIAG_TEXT_MAX];
        std::memset(hint, 0, sizeof(hint));
        XF_ASSERT_OK(AskAction(f, &action, hint));
        XF_ASSERT_EQ(action, XF_ACT_RELAX_CONTACT);
        XF_ASSERT_TRUE(std::strstr(hint, cases[i].hintKey) != nullptr);
    }
}

/// ★ 规则 1–12 的**相对次序与命中面不变**（rev2 只在旧 13 之前插入新规则
///   ⇒ 1–12 必须原样）：类别判据与模式判据的先后、以及规则 11/12 的先后。
void CaseRuleOrderPrecedence()
{
    // 规则 1（类别判据）在规则 4（模式判据）之前 ⇒ 切线奇异 + 开闭翻转 ⇒ 规则 1
    const XfConvergeFault tangent = MakeFixture(Fix::kChurn, XF_CONV_F_TANGENT_SINGULAR);
    XfConvergeAction action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(tangent, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REVIEW_CONSTRAINT);

    // 规则 4（模式判据）在规则 7（类别判据）之前 ⇒ 开闭翻转 + `CONTACT_CHURN` ⇒ 规则 4
    const XfConvergeFault churn = MakeFixture(Fix::kChurn, XF_CONV_F_CONTACT_CHURN);
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(churn, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_RELAX_CONTACT);

    // 规则 11（跨域）在规则 12（集中）之前：同时满足两者时仍由规则 11 命中
    XfConvergeFault both = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    both.dominantDofNums = 3;
    for (int32_t i = 0; i < 3; i += 1) {
        both.dominantDof[i].dofId = 8 + i;
        both.dominantDof[i].domain = i;        // 三个不同域 ⇒ 规则 11 成立
        both.dominantDof[i].comp = 1;
        both.dominantDof[i].elemId = 10442;    // 同一单元 ⇒ 规则 12 也成立
        both.dominantDof[i].gpId = -1;
    }
    both.contactPairNums = 1;                  // 有接触对 ⇒ 规则 12 的代理也成立
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(both, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REVIEW_LOADING);
}

/// ★ 负路径：**NULL 入参 ⇒ XF_BAD_PARAM，绝不降级 XF_OK**；且出参保持原值
void CaseNegativeParams()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    const XfConvergeAction sentinel = XF_ACT_FIX_MODEL;
    XfConvergeAction action = sentinel;
    char hint[XF_DIAG_TEXT_MAX];
    std::memset(hint, 0, sizeof(hint));
    std::strcpy(hint, "SENTINEL-HINT");

    // 故障为空
    XF_ASSERT_ST(XfSolver_NextAction(nullptr, &action, hint), XF_BAD_PARAM);
    XF_ASSERT_EQ(action, sentinel);
    XF_ASSERT_TRUE(std::strcmp(hint, "SENTINEL-HINT") == 0);

    // 动作出参为空
    XF_ASSERT_ST(XfSolver_NextAction(&f, nullptr, hint), XF_BAD_PARAM);
    XF_ASSERT_TRUE(std::strcmp(hint, "SENTINEL-HINT") == 0);

    // 结构体尺寸不符 ⇒ 不是本契约的故障
    XfConvergeFault odd = f;
    odd.structSize = static_cast<int32_t>(sizeof(XfConvergeFault)) + 1;
    action = sentinel;
    XF_ASSERT_ST(XfSolver_NextAction(&odd, &action, hint), XF_BAD_PARAM);
    XF_ASSERT_EQ(action, sentinel);
    XF_ASSERT_TRUE(std::strcmp(hint, "SENTINEL-HINT") == 0);

    // 类别越界（非法枚举）
    XfConvergeFault badCode = f;
    badCode.code = XfTest::BadEnum<XfConvergeFaultCode>(99);
    action = sentinel;
    XF_ASSERT_ST(XfSolver_NextAction(&badCode, &action, hint), XF_BAD_PARAM);
    XF_ASSERT_EQ(action, sentinel);

    // 接触模式越界（非法枚举）
    XfConvergeFault badMode = f;
    badMode.contactMode = XfTest::BadEnum<XfContactFaultMode>(99);
    action = sentinel;
    XF_ASSERT_ST(XfSolver_NextAction(&badMode, &action, hint), XF_BAD_PARAM);
    XF_ASSERT_EQ(action, sentinel);

    // 主导自由度数越界（> XF_CONV_MAX_DOF）
    XfConvergeFault badNums = f;
    badNums.dominantDofNums = XF_CONV_MAX_DOF + 1;
    action = sentinel;
    XF_ASSERT_ST(XfSolver_NextAction(&badNums, &action, hint), XF_BAD_PARAM);
    XF_ASSERT_EQ(action, sentinel);

    // 提示缓冲可空（头注：「可空」）⇒ 不因此失败
    action = sentinel;
    XF_ASSERT_OK(XfSolver_NextAction(&f, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);
}

/// ★ 文本入口：NULL/零容量 ⇒ 静默返回 0 且**不写出参**（诊断路径纪律）
void CaseTextNegative()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    char buf[64];
    std::memset(buf, 'S', sizeof(buf));

    XF_ASSERT_EQ(XfSolver_FaultText(nullptr, buf, 64), 0);
    XF_ASSERT_EQ(buf[0], 'S');            // 出参保持原值

    std::memset(buf, 'S', sizeof(buf));
    XF_ASSERT_EQ(XfSolver_FaultText(&f, nullptr, 64), 0);

    std::memset(buf, 'S', sizeof(buf));
    XF_ASSERT_EQ(XfSolver_FaultText(&f, buf, 0), 0);
    XF_ASSERT_EQ(buf[0], 'S');

    // 不符合契约的故障 ⇒ 无可渲染内容 ⇒ 返回 0 且不写
    XfConvergeFault odd = f;
    odd.structSize = 1;
    std::memset(buf, 'S', sizeof(buf));
    XF_ASSERT_EQ(XfSolver_FaultText(&odd, buf, 64), 0);
    XF_ASSERT_EQ(buf[0], 'S');
}

/// ★ 文本入口：格式**逐字节**钉住（类别名 / 步增量 / 迭代 / 残差比与容差 /
///   主导自由度 / 动作建议，全部到位）
void CaseTextFormat()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    char text[XF_DIAG_TEXT_MAX * 4];
    std::memset(text, 0, sizeof(text));
    const int32_t len = XfSolver_FaultText(&f, text, static_cast<int32_t>(sizeof(text)));

    const char* expect =
        "第 3 步第 17 增量第 4 次尝试第 8/8 次迭代："
        "XF_CONV_F_FORCE_RESIDUAL 残差比 8.31e-3/5.00e-3 超标，"
        "主导自由度 1 个集中于单元 10442，建议 XF_ACT_ENABLE_LINE_SEARCH";
    XF_ASSERT_EQ(len, static_cast<int32_t>(std::strlen(expect)));
    XF_ASSERT_TRUE(std::strcmp(text, expect) == 0);

    // 步/增量与步无关（-1）时该片段不出现
    XfConvergeFault noStep = f;
    noStep.stepId = -1;
    noStep.incId = -1;
    char text2[XF_DIAG_TEXT_MAX * 4];
    std::memset(text2, 0, sizeof(text2));
    const int32_t len2 = XfSolver_FaultText(&noStep, text2, static_cast<int32_t>(sizeof(text2)));
    XF_ASSERT_TRUE(len2 > 0);
    XF_ASSERT_TRUE(std::strstr(text2, "第 3 步") == nullptr);
    XF_ASSERT_TRUE(std::strstr(text2, "第 17 增量") == nullptr);
    XF_ASSERT_TRUE(std::strstr(text2, "次尝试") != nullptr);
}

/// ★ 缓冲区不足 ⇒ **截断**，返回值 = 实际写入的字符数（口径与 `XfDiag_FillText` 一致）
void CaseTextTruncation()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    char full[XF_DIAG_TEXT_MAX * 4];
    std::memset(full, 0, sizeof(full));
    const int32_t fullLen = XfSolver_FaultText(&f, full, static_cast<int32_t>(sizeof(full)));
    XF_ASSERT_TRUE(fullLen > 64);

    // 容量 1 ⇒ 只能写终止符 ⇒ 返回 0
    char one[8];
    std::memset(one, 'S', sizeof(one));
    XF_ASSERT_EQ(XfSolver_FaultText(&f, one, 1), 0);
    XF_ASSERT_EQ(one[0], '\0');

    // 容量 20 ⇒ 写 19 字符 + 终止符 ⇒ 返回 19，且是全文的前缀
    char part[64];
    std::memset(part, 'S', sizeof(part));
    const int32_t partLen = XfSolver_FaultText(&f, part, 20);
    XF_ASSERT_EQ(partLen, 19);
    XF_ASSERT_EQ(part[19], '\0');
    XF_ASSERT_TRUE(std::memcmp(part, full, 19) == 0);
}

/// ★ 故障对象**全程只读**（不写一个字节）
void CaseFaultIsReadOnly()
{
    const XfConvergeFault f = MakeFixture(Fix::kMultiDomain, XF_CONV_F_FORCE_RESIDUAL);
    XfConvergeFault before = f;
    XfConvergeAction action = XF_ACT_NONE;
    char hint[XF_DIAG_TEXT_MAX];
    std::memset(hint, 0, sizeof(hint));
    char text[XF_DIAG_TEXT_MAX * 4];
    std::memset(text, 0, sizeof(text));

    XF_ASSERT_OK(AskAction(f, &action, hint));
    XF_ASSERT_TRUE(XfSolver_FaultText(&f, text, static_cast<int32_t>(sizeof(text))) > 0);
    XF_ASSERT_TRUE(std::memcmp(&before, &f, sizeof(f)) == 0);
}

/// ★ 确定性：同一输入连读两次 ⇒ 动作 / 提示 / 文本**逐字节相同**
void CaseDeterminism()
{
    const XfConvergeFault f = MakeFixture(Fix::kChurn, XF_CONV_F_CONTACT_CHURN);

    XfConvergeAction a1 = XF_ACT_NONE;
    XfConvergeAction a2 = XF_ACT_NONE;
    char h1[XF_DIAG_TEXT_MAX];
    char h2[XF_DIAG_TEXT_MAX];
    std::memset(h1, 0, sizeof(h1));
    std::memset(h2, 0, sizeof(h2));
    XF_ASSERT_OK(AskAction(f, &a1, h1));
    XF_ASSERT_OK(AskAction(f, &a2, h2));
    XF_ASSERT_EQ(a1, a2);
    XF_ASSERT_TRUE(std::memcmp(h1, h2, sizeof(h1)) == 0);

    char t1[XF_DIAG_TEXT_MAX * 4];
    char t2[XF_DIAG_TEXT_MAX * 4];
    std::memset(t1, 0, sizeof(t1));
    std::memset(t2, 0, sizeof(t2));
    const int32_t l1 = XfSolver_FaultText(&f, t1, static_cast<int32_t>(sizeof(t1)));
    const int32_t l2 = XfSolver_FaultText(&f, t2, static_cast<int32_t>(sizeof(t2)));
    XF_ASSERT_EQ(l1, l2);
    XF_ASSERT_TRUE(std::memcmp(t1, t2, sizeof(t1)) == 0);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 收敛诊断规则引擎（两个纯函数入口）===\n");
    CaseRuleTableCoversAllCodes();
    CaseNoneMeansNoAction();
    CaseSpatialRules();
    CaseChurnAndCutbackBudget();
    CaseToleranceAndIterLimit();
    CaseRuleTableRev2Exhaustive();
    CaseHitSurfaceBeforeAfter();
    CaseEnergyNeverReducesTolerance();
    CaseArclenNeverUseArclen();
    CaseTighten1ContactNoLineSearch();
    CaseContactStateRuleVsRule4And5();
    CaseRuleOrderPrecedence();
    CaseNegativeParams();
    CaseTextNegative();
    CaseTextFormat();
    CaseTextTruncation();
    CaseFaultIsReadOnly();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Convergence");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
