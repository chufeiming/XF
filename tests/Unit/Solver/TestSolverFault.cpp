/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestSolverFault.cpp
 *  模块:   tests / unit / solver / fault
 *  职责:   ctx 级 fault 通道与强制 verdict 出参的契约测试
 *          （D-10 裁定 164⑤ 的「禁伪成功」判据）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「不收敛不许伪成功」**：不收敛 ⇒ 判定非空（判定值
 *      非「已收敛」**且**故障有判别类别）；写不出故障 ⇒ XF_BAD_PARAM，
 *      **不是** XF_OK。
 *
 *      **为什么要有「变红」的能力才算判据**：一条只会绿的断言等于没有断言。
 *      故本套件的每条负路径断言都对应实现里的一个分支；把实现的分支改坏
 *      （伪造成「已收敛」、或把写不出故障降级成成功）时本套件必须变红。
 *
 *      **确定性也要钉**：同一 ctx 连读两次判定必须逐位相同 ⇒ 通道里没有
 *      隐藏的时间戳、指针抖动或未初始化填充。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/fault.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 164 承载实现回归）
 *============================================================================*/
#include "XF/Solver/fault/Fault.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 造一条**有判别力**的故障（类别非「无」、尺寸合规、填充归零）
XfConvergeFault MakeFault(XfConvergeFaultCode code)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));     // 归零 ⇒ 逐位比较可复现
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.code = code;
    f.contactMode = XF_CMODE_NONE;
    f.action = XF_ACT_REDUCE_STEP;
    f.stepId = 3;
    f.incId = 17;
    f.tryNums = 4;
    f.iterNums = 8;
    f.maxIterNums = 8;
    f.cutbackCount = 2.0;
    f.residRatio = 8.31e-3;
    f.residTolerance = 5.0e-3;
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

/// 初始化一个可用的故障槽
XfFaultCtx MakeCtx()
{
    XfFaultCtx ctx{};
    std::memset(&ctx, 0, sizeof(ctx));
    XF_ASSERT_OK(XfFaultCtx_Init(&ctx));
    return ctx;
}

/// 故障槽初始化：尺寸写对、内容清零
void CaseInit()
{
    XF_ASSERT_ST(XfFaultCtx_Init(nullptr), XF_BAD_PARAM);

    XfFaultCtx ctx{};
    std::memset(&ctx, 0, sizeof(ctx));
    XF_ASSERT_OK(XfFaultCtx_Init(&ctx));
    XF_ASSERT_EQ(ctx.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    XF_ASSERT_EQ(ctx.hasVerdict, 0);
    XF_ASSERT_EQ(ctx.hasFault, 0);
    XF_ASSERT_EQ(ctx.fault.structSize, 0);
    XF_ASSERT_EQ(ctx.fault.code, XF_CONV_F_NONE);
}

/// ★ 写不出故障 ⇒ XF_BAD_PARAM，**绝不降级 XF_OK**（裁定 52⑤）
void CaseNoFakeSuccess()
{
    XfFaultCtx ctx = MakeCtx();
    const int32_t term = static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK);

    // 判定非「已收敛」却没有故障 ⇒ 写不出 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, term, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_CUTBACK), nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION),
                                        nullptr), XF_BAD_PARAM);

    // 故障在，但无判别类别（类别为「无」）⇒ 同样写不出 ⇒ XF_BAD_PARAM
    XfConvergeFault blind = MakeFault(XF_CONV_F_NONE);
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, term, &blind), XF_BAD_PARAM);

    // 故障尺寸不符 ⇒ 不是本契约的故障 ⇒ XF_BAD_PARAM
    XfConvergeFault odd = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    odd.structSize = static_cast<int32_t>(sizeof(XfConvergeFault)) + 1;
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, term, &odd), XF_BAD_PARAM);

    // ctx 为空 / 槽未初始化 ⇒ 通道不可用 ⇒ XF_BAD_PARAM
    XfConvergeFault good = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_ST(XfSolver_ReportVerdict(nullptr, term, &good), XF_BAD_PARAM);
    XfFaultCtx raw{};
    std::memset(&raw, 0, sizeof(raw));
    XF_ASSERT_ST(XfSolver_ReportVerdict(&raw, term, &good), XF_BAD_PARAM);

    // 判定值越界 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, 99, &good), XF_BAD_PARAM);

    // ⚠ 关键：以上路径**一个判定都不许留下** ⇒ 不得留下「成功 + 空判定」
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(&ctx, &v), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(v.structSize, 0);
    XF_ASSERT_EQ(v.hasVerdict, 0);
}

/// 不收敛 ⇒ XF_OK **且**判定非空（判定值非「已收敛」+ 故障有判别类别）
void CaseVerdictNotEmpty()
{
    XfFaultCtx ctx = MakeCtx();
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_OK(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK),
                                        &f));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(&ctx, &v));
    XF_ASSERT_EQ(v.structSize, static_cast<int32_t>(sizeof(XfFaultVerdict)));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);
    XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE);
    XF_ASSERT_EQ(v.fault->code, XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_EQ(v.fault->iterNums, 8);
    XF_ASSERT_EQ(v.fault->dominantDofNums, 1);
    XF_ASSERT_EQ(v.fault->dominantDof[0].elemId, 10442);
    XF_ASSERT_NEAR(v.fault->residRatio, 8.31e-3, 1e-15);

    // 故障视图入口：同一份内容、同一处地址
    const XfConvergeFault* view = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(&ctx, &view));
    XF_ASSERT_TRUE(view != nullptr);
    XF_ASSERT_EQ(view->code, XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_TRUE(view == &ctx.fault);
    XF_ASSERT_TRUE(view == v.fault);
}

/// 「已检查且无故障」：判定有效、故障为空
void CaseConvergedVerdict()
{
    XfFaultCtx ctx = MakeCtx();
    XF_ASSERT_OK(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_CONVERGED),
                                        nullptr));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(&ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);        // 已检查
    XF_ASSERT_EQ(v.hasFault, 0);          // 已检查且无故障
    XF_ASSERT_TRUE(v.fault == nullptr);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));

    // 「已收敛」却带故障 ⇒ 自相矛盾 ⇒ XF_BAD_PARAM
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_ST(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_CONVERGED), &f),
                 XF_BAD_PARAM);

    // 尚无故障时按 ctx 取故障 ⇒ MILD 的「尚无」
    const XfConvergeFault* view = nullptr;
    XF_ASSERT_ST(XfSolver_AskFaultCtx(&ctx, &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == nullptr);
}

/// 尚无判定 ⇒ MILD；参数非法 / 通道不可用 ⇒ XF_BAD_PARAM
void CaseAskNegative()
{
    XfFaultCtx ctx = MakeCtx();

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    v.structSize = 12345;                 // 哨兵：失败时出参必须保持原值
    XF_ASSERT_ST(XfSolver_AskVerdict(&ctx, &v), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(v.structSize, 12345);

    XfConvergeFault marker = MakeFault(XF_CONV_F_ITER_LIMIT);
    const XfConvergeFault* view = &marker;
    XF_ASSERT_ST(XfSolver_AskFaultCtx(&ctx, &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == &marker);      // 出参保持原值

    XF_ASSERT_ST(XfSolver_AskVerdict(nullptr, &v), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSolver_AskVerdict(&ctx, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSolver_AskFaultCtx(nullptr, &view), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSolver_AskFaultCtx(&ctx, nullptr), XF_BAD_PARAM);

    // 槽未初始化 ⇒ 通道不可用 ⇒ XF_BAD_PARAM（不是「尚无」）
    XfFaultCtx raw{};
    std::memset(&raw, 0, sizeof(raw));
    XF_ASSERT_ST(XfSolver_AskVerdict(&raw, &v), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSolver_AskFaultCtx(&raw, &view), XF_BAD_PARAM);
}

/// 确定性：同一 ctx 连读两次，逐位相同
void CaseDeterminism()
{
    XfFaultCtx ctx = MakeCtx();
    const XfConvergeFault f = MakeFault(XF_CONV_F_SLIP);
    XF_ASSERT_OK(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK),
                                        &f));

    XfFaultVerdict a{};
    XfFaultVerdict b{};
    std::memset(&a, 0, sizeof(a));       // 两个出参都先归零 ⇒ 填充字节可比
    std::memset(&b, 0, sizeof(b));
    XF_ASSERT_OK(XfSolver_AskVerdict(&ctx, &a));
    XF_ASSERT_OK(XfSolver_AskVerdict(&ctx, &b));
    XF_ASSERT_TRUE(std::memcmp(&a, &b, sizeof(a)) == 0);
    XF_ASSERT_EQ(a.outcome, b.outcome);
    XF_ASSERT_EQ(a.hasFault, b.hasFault);
    XF_ASSERT_TRUE(a.fault == b.fault);

    // 故障视图：两次取到同一处地址、内容逐位相同
    const XfConvergeFault* v1 = nullptr;
    const XfConvergeFault* v2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(&ctx, &v1));
    XF_ASSERT_OK(XfSolver_AskFaultCtx(&ctx, &v2));
    XF_ASSERT_TRUE(v1 == v2);
    XF_ASSERT_TRUE(std::memcmp(v1, v2, sizeof(*v1)) == 0);

    // 两条独立通道写入同一份故障 ⇒ 槽内容逐位相同（可复现）
    XfFaultCtx ctx2 = MakeCtx();
    XF_ASSERT_OK(XfSolver_ReportVerdict(&ctx2, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK),
                                        &f));
    XF_ASSERT_TRUE(std::memcmp(&ctx.fault, &ctx2.fault, sizeof(ctx.fault)) == 0);
}

/// 「最近一次」语义：后一次上报覆盖前一次
void CaseOverwrite()
{
    XfFaultCtx ctx = MakeCtx();
    const XfConvergeFault first = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    const XfConvergeFault second = MakeFault(XF_CONV_F_LINE_SEARCH);
    XF_ASSERT_OK(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_CUTBACK), &first));
    XF_ASSERT_OK(XfSolver_ReportVerdict(&ctx, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK),
                                        &second));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(&ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK));
    XF_ASSERT_EQ(v.fault->code, XF_CONV_F_LINE_SEARCH);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 ctx 级 fault 通道（D-10 裁定 164）===\n");
    CaseInit();
    CaseNoFakeSuccess();
    CaseVerdictNotEmpty();
    CaseConvergedVerdict();
    CaseAskNegative();
    CaseDeterminism();
    CaseOverwrite();
    XfTest::Report("Unit/Solver/Fault");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
