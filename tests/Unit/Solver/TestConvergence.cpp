/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestConvergence.cpp
 *  模块:   tests / unit / solver / convergence
 *  职责:   Convergence.h 两个纯函数入口（NextAction / FaultText）的契约测试
 *          （D-10 裁定 52 判据 4：fault 通道的纯函数半边必须真实化）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「规则表可被穷举」**：09 篇 §7.4 的 15 条规则逐条落到
 *      `XF_CONV_F_*` 的全部 15 个类别上，每类至少一条断言；每条断言都对应实现里
 *      的一条分支 ⇒ 把任一分支改坏（改动作、改阈值、改判据、改顺序）本套件必须
 *      变红。一条只会绿的断言等于没有断言。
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
 *      2026-10-20  rev1  初版（D-10 裁定 52 判据 4 承载实现回归）
 *============================================================================*/
#include "XF/Solver/Convergence.h"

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
    kSlip            ///< 摩擦滑移模式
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
    }
    return f;
}

/// 取建议动作（顺带把提示文本取出来）
XfStatus AskAction(const XfConvergeFault& f, XfConvergeAction* action, char* hint)
{
    return XfSolver_NextAction(&f, action, hint);
}

// ── 用例 ────────────────────────────────────────────────────────────────────

/// ★ 判据表**逐条覆盖 15 个类别**（09 篇 §7.4 的规则表在每个类别上都有归宿）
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
        {XF_CONV_F_CONTACT_STATE,     Fix::kFallback,     XF_ACT_REDUCE_STEP},
        {XF_CONV_F_CONTACT_CHURN,     Fix::kChurn,        XF_ACT_RELAX_CONTACT},
        {XF_CONV_F_SLIP,              Fix::kSlip,         XF_ACT_RELAX_CONTACT},
        {XF_CONV_F_TANGENT_SINGULAR,  Fix::kDefault,      XF_ACT_REVIEW_CONSTRAINT},
        {XF_CONV_F_LINE_SEARCH,       Fix::kDefault,      XF_ACT_ENABLE_LINE_SEARCH},
        {XF_CONV_F_ARCLEN,            Fix::kFallback,     XF_ACT_REDUCE_STEP},
        {XF_CONV_F_SNAPBACK,          Fix::kDefault,      XF_ACT_USE_ARCLEN},
        {XF_CONV_F_NEGATIVE_JACOBIAN, Fix::kDefault,      XF_ACT_REVIEW_MESH},
        {XF_CONV_F_PLASTIC_REMAP,     Fix::kDefault,      XF_ACT_REVIEW_MATERIAL},
        {XF_CONV_F_ITER_LIMIT,        Fix::kDefault,      XF_ACT_ENABLE_LINE_SEARCH},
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

    // 规则 7 的**否定支**：尝试次数少 ⇒ 落默认规则
    XfConvergeFault few = MakeFixture(Fix::kChurn, XF_CONV_F_CONTACT_CHURN);
    few.cutbackCount = 0.0;
    few.tryNums = 2;                           // 2×2 = 4 ≤ 5 ⇒ 规则 7 不命中
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(few, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);
}

/// 规则 13（容差太严 ⇒ 可放宽）与规则 14（迭代达上限 ⇒ 开线搜索）
void CaseToleranceAndIterLimit()
{
    // 规则 13：迭代未达上限 + 残差仅略高于容差（8.31e-3 ≤ 2×5.00e-3）⇒ 放宽容差
    XfConvergeFault near = MakeFault(XF_CONV_F_ENERGY);
    near.iterNums = 3;
    near.maxIterNums = 8;
    XfConvergeAction action = XF_ACT_NONE;
    char hint[XF_DIAG_TEXT_MAX];
    std::memset(hint, 0, sizeof(hint));
    XF_ASSERT_OK(AskAction(near, &action, hint));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_TOLERANCE);
    XF_ASSERT_TRUE(std::strstr(hint, "8.31e-3") != nullptr);   // 给出当前值
    XF_ASSERT_TRUE(std::strstr(hint, "5.00e-3") != nullptr);   // 给出目标值

    // 规则 13 的**否定支**：残差远离容差 ⇒ 不给「放宽容差」
    XfConvergeFault far = MakeFault(XF_CONV_F_ENERGY);
    far.iterNums = 3;
    far.maxIterNums = 8;
    far.residRatio = 1.0;
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(far, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);

    // 规则 13 的**倍数边界**：残差为容差的 10 倍 ⇒ 不是「只差一点点」⇒ 落默认规则
    // （代理阈值是 2 倍；此处把倍数钉死：阈值一旦放宽到 10 倍以上本断言即红）
    XfConvergeFault ten = MakeFault(XF_CONV_F_ENERGY);
    ten.iterNums = 3;
    ten.maxIterNums = 8;
    ten.residRatio = 5.00e-2;
    ten.residTolerance = 5.00e-3;
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(ten, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_REDUCE_STEP);

    // 规则 14：迭代达上限 ⇒ 开线搜索
    XfConvergeFault limit = MakeFault(XF_CONV_F_ENERGY);
    action = XF_ACT_NONE;
    XF_ASSERT_OK(AskAction(limit, &action, nullptr));
    XF_ASSERT_EQ(action, XF_ACT_ENABLE_LINE_SEARCH);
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
    CaseNegativeParams();
    CaseTextNegative();
    CaseTextFormat();
    CaseTextTruncation();
    CaseFaultIsReadOnly();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Convergence");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
