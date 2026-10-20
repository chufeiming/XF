/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestAnalysis.cpp
 *  模块:   tests / unit / solver / analysis
 *  职责:   L8 Analysis 族真实实现的契约测试（分析生命周期、步登记与查询、
 *          步驱动、层内上下文的一分析一 ctx 绑定、借用视图随分析销毁失效）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「一分析一 ctx」**：同一分析两次借用返回**同一** ctx；
 *      不同分析返回**不同** ctx；分析销毁后借用**失败且不写出参**。
 *      这三条正是「过渡绑定表 ⇒ 分析对象成员」迁移的**可观测判据**。
 *
 *      **为什么要有「变红」的能力才算判据**：一条只会绿的断言等于没有断言。
 *      故本套件的每条负路径断言都对应实现里的一个分支；把实现改坏（两次借用
 *      返回不同 ctx、销毁后借用仍成功、失败时写出参）时本套件必须变红。
 *
 *      **出参是双指针**（冻结头的 `XfAnalysis**` / `XfStep**` 与
 *      `Core/Entity.h` 里 `XfAnalysis` 的别名（= `XfHandle`）冲突 ⇒ 契约缺口
 *      G-1）：调用方须写成
 *      `XfAnalysis* out = &ana; XfAnalysis_Create(&spec, &out);`
 *      （形参是 `XfAnalysis**` ⇒ 传 `&out`；`out` 本身指向句柄值）。
 *
 *      **确定性也要钉**：两个规格完全相同的分析 ⇒ 步驱动结果逐字节相同。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/analysis.h、xf/solver/layerctx.h、xf/solver/fault.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 63 承载实现回归）
 *============================================================================*/
#include "XF/Solver/Analysis.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/Fault.h"
#include "XF/Solver/LayerCtx.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 造一份**合法的分析规格**（版本化字段逐项填对）
XfAnalysisSpec MakeSpec(int32_t stepReserve)
{
    XfAnalysisSpec spec{};
    std::memset(&spec, 0, sizeof(spec));
    spec.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec));
    spec.mesh = XF_HANDLE_NULL;            // 网格可空（本项不校验网格活性）
    spec.domainNums = 1;
    spec.stepReserve = stepReserve;
    spec.parallel.structSize = static_cast<int32_t>(sizeof(XfParallelConfig));
    spec.parallel.threadNums = 1;
    spec.parallel.pinCore = 1;
    spec.parallel.balancedChunks = 1;
    spec.parallel.numaAware = 0;
    return spec;
}

/// 造一份**合法的步规格**
XfStepSpec MakeStepSpec(XfStepKind kind, XfRampKind ramp, double tauEnd,
                         double stepTime, int32_t incInitial)
{
    XfStepSpec s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
    s.kind = kind;
    s.ramp = ramp;
    s.tauEnd = tauEnd;
    s.incInitial = incInitial;
    s.incMin = 1;                          // 须 < incInitial
    s.incMax = incInitial * 8;             // 须 > incInitial
    s.maxCutback = 3;
    s.stepTime = stepTime;
    s.rampTable = nullptr;
    s.tablePairs = 0;
    return s;
}

/// 造一个**指针哨兵**（用于验证「失败不写出参」）
XfSolverCtx* SentinelCtx()
{
    return reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x1234));
}

/// 创建分析并取回句柄（**出参是双指针**：见文件头说明）
bool CreateAnalysis(const XfAnalysisSpec& spec, XfAnalysis* ana)
{
    XfAnalysis* out = ana;
    return XfAnalysis_Create(&spec, &out) == XF_OK;
}

// ── 生命周期 ────────────────────────────────────────────────────────────

/// Create/Destroy 生命周期：句柄形态合法、销毁幂等、空句柄为无操作
void CaseCreateDestroy()
{
    const XfAnalysisSpec spec = MakeSpec(4);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XF_ASSERT_NE(ana, XF_HANDLE_NULL);
    XF_ASSERT_OK(XF_HANDLE_VALID(ana));
    XF_ASSERT_EQ(XF_HANDLE_DOMAIN(ana), 1u);
    XF_ASSERT_TRUE(XF_HANDLE_SLOT(ana) >= 1u);
    XF_ASSERT_TRUE(XF_HANDLE_GEN(ana) >= 1u);

    XfAnalysis_Destroy(nullptr);           // 空句柄为无操作
    XfAnalysis_Destroy(&ana);              // 正常销毁
    XfAnalysis_Destroy(&ana);              // 重复销毁：幂等、不崩、不重复释放
}

/// 负路径：参数非法 ⇒ XF_BAD_PARAM 且**不写出参**
void CaseCreateNegative()
{
    XfAnalysis ana = XF_MAKE_HANDLE(1u, 7u, 1u);      // 哨兵
    XfAnalysis* out = &ana;

    XF_ASSERT_ST(XfAnalysis_Create(nullptr, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(ana, XF_MAKE_HANDLE(1u, 7u, 1u));     // 出参保持原值

    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_ST(XfAnalysis_Create(&spec, nullptr), XF_BAD_PARAM);

    XfAnalysisSpec bad = MakeSpec(1);
    bad.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec)) + 1;
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(ana, XF_MAKE_HANDLE(1u, 7u, 1u));     // 出参保持原值

    bad = MakeSpec(1);
    bad.domainNums = 0;                                // 并行域数须 ≥1
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);

    bad = MakeSpec(1);
    bad.stepReserve = -1;                              // 预留步数不得为负
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);

    bad = MakeSpec(1);
    bad.parallel.structSize = 0;                      // 并行配置同样版本化
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(ana, XF_MAKE_HANDLE(1u, 7u, 1u));
}

// ── 层内上下文（**一分析一 ctx**）────────────────────────────────────────

/// ★ 同一分析两次借用 ⇒ 同一 ctx；不同分析 ⇒ 不同 ctx
void CaseCtxUnique()
{
    const XfAnalysisSpec spec = MakeSpec(2);
    XfAnalysis a1 = XF_HANDLE_NULL;
    XfAnalysis a2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a1));
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a2));
    XF_ASSERT_NE(a1, a2);

    XfSolverCtx* c1 = nullptr;
    XfSolverCtx* c2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &c1));
    XF_ASSERT_TRUE(c1 != nullptr);
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &c2));
    XF_ASSERT_TRUE(c1 == c2);                         // ★ 同一分析 ⇒ 同一 ctx

    XfSolverCtx* c3 = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a2, &c3));
    XF_ASSERT_TRUE(c3 != nullptr);
    XF_ASSERT_TRUE(c3 != c1);                         // ★ 不同分析 ⇒ 不同 ctx

    // 借到的上下文已就绪（尺寸合规、故障槽空、族状态未挂载）
    XF_ASSERT_EQ(c1->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_EQ(c1->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    XF_ASSERT_EQ(c1->fault.hasVerdict, 0);
    XF_ASSERT_EQ(c1->fault.hasFault, 0);
    XF_ASSERT_TRUE(c1->familyState == nullptr);

    XfAnalysis_Destroy(&a1);
    XfAnalysis_Destroy(&a2);
}

/// 负路径：借用入口参数非法 ⇒ XF_BAD_PARAM 且**不写出参**
void CaseCtxNegative()
{
    XfSolverCtx* ctx = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(nullptr, &ctx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx == SentinelCtx());             // 出参保持原值

    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XF_ASSERT_ST(XfSolver_AskCtx(&ana, nullptr), XF_BAD_PARAM);

    XfAnalysis nullAna = XF_HANDLE_NULL;
    ctx = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(&nullAna, &ctx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx == SentinelCtx());

    XfAnalysis_Destroy(&ana);
}

/// ★ 销毁后借用 ⇒ 失败且**不写出参**（借用视图随分析销毁失效）
void CaseCtxAfterDestroy()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);

    XfAnalysis_Destroy(&ana);

    XfSolverCtx* after = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(&ana, &after), XF_BAD_PARAM);
    XF_ASSERT_TRUE(after == SentinelCtx());           // 出参保持原值
}

// ── 步的登记与查询 ──────────────────────────────────────────────────────

/// AddStep / AskStep 往返 + 步规格往返
void CaseAddAskStep()
{
    const XfAnalysisSpec spec = MakeSpec(2);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s1 = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st1 = XF_HANDLE_NULL;
    XfStep* st1Out = &st1;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s1, &st1Out));
    XF_ASSERT_NE(st1, XF_HANDLE_NULL);
    XF_ASSERT_OK(XF_HANDLE_VALID(st1));

    // AskStep(0) ⇒ 与加步时给出的句柄一致
    XfStep got = XF_HANDLE_NULL;
    XfStep* gotOut = &got;
    XF_ASSERT_OK(XfAnalysis_AskStep(&ana, 0, &gotOut));
    XF_ASSERT_EQ(got, st1);

    // 步规格往返（值拷贝）
    XfStepSpec back{};
    std::memset(&back, 0, sizeof(back));
    XF_ASSERT_OK(XfStep_AskSpec(&st1, &back));
    XF_ASSERT_EQ(back.structSize, static_cast<int32_t>(sizeof(XfStepSpec)));
    XF_ASSERT_EQ(back.kind, XF_STEPKIND_STATIC);
    XF_ASSERT_EQ(back.ramp, XF_RAMP_LINEAR);
    XF_ASSERT_NEAR(back.tauEnd, 1.0, 0.0);
    XF_ASSERT_EQ(back.incInitial, 4);
    XF_ASSERT_EQ(back.incMin, 1);
    XF_ASSERT_EQ(back.incMax, 32);
    XF_ASSERT_EQ(back.maxCutback, 3);
    XF_ASSERT_NEAR(back.stepTime, 0.0, 0.0);
    XF_ASSERT_EQ(back.tablePairs, 0);
    XF_ASSERT_TRUE(back.rampTable == nullptr);

    // 第二步：步时间连续（0 + 1.0 = 1.0）
    const XfStepSpec s2 = MakeStepSpec(XF_STEPKIND_TRANSIENT, XF_RAMP_SMOOTH, 2.0, 1.0, 8);
    XfStep st2 = XF_HANDLE_NULL;
    XfStep* st2Out = &st2;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s2, &st2Out));
    XfStep got2 = XF_HANDLE_NULL;
    XfStep* got2Out = &got2;
    XF_ASSERT_OK(XfAnalysis_AskStep(&ana, 1, &got2Out));
    XF_ASSERT_EQ(got2, st2);
    XF_ASSERT_NE(st1, st2);

    // 序号越界 ⇒ XF_BAD_PARAM 且不写出参
    XfStep bad = XF_MAKE_HANDLE(1u, 3u, 1u);
    XfStep* badOut = &bad;
    XF_ASSERT_ST(XfAnalysis_AskStep(&ana, 2, &badOut), XF_BAD_PARAM);
    XF_ASSERT_EQ(bad, XF_MAKE_HANDLE(1u, 3u, 1u));
    badOut = &bad;
    XF_ASSERT_ST(XfAnalysis_AskStep(&ana, -1, &badOut), XF_BAD_PARAM);
    XF_ASSERT_EQ(bad, XF_MAKE_HANDLE(1u, 3u, 1u));

    // 销毁后：步的只读视图失效
    XfAnalysis_Destroy(&ana);
    XfStepSpec after{};
    std::memset(&after, 0, sizeof(after));
    XF_ASSERT_ST(XfStep_AskSpec(&st1, &after), XF_BAD_PARAM);
    XF_ASSERT_EQ(after.structSize, 0);                // 出参保持原值
    badOut = &bad;
    XF_ASSERT_ST(XfAnalysis_AskStep(&ana, 0, &badOut), XF_BAD_PARAM);
}

/// 负路径：加步的入参与规格校验
void CaseStepNegative()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    XfStep st = XF_MAKE_HANDLE(1u, 5u, 1u);
    XfStep* stOut = &st;
    const XfStepSpec good = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);

    XF_ASSERT_ST(XfAnalysis_AddStep(nullptr, &good, &stOut), XF_BAD_PARAM);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, nullptr, &stOut), XF_BAD_PARAM);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &good, nullptr), XF_BAD_PARAM);
    XF_ASSERT_EQ(st, XF_MAKE_HANDLE(1u, 5u, 1u));    // 出参保持原值

    XfAnalysis nullAna = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfAnalysis_AddStep(&nullAna, &good, &stOut), XF_BAD_PARAM);

    // 规格违规
    XfStepSpec bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.structSize = static_cast<int32_t>(sizeof(XfStepSpec)) + 1;
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.incInitial = 0;                               // 初始增分数须为正
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.incMin = bad.incInitial;                     // 最小增分数须 < 初始
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.incMax = bad.incInitial;                     // 最大增分数须 > 初始
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.maxCutback = -1;                             // 切割次数不得为负
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_TABLE, 1.0, 0.0, 4);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);   // 表 ramp 缺表

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.tablePairs = 2;                              // 非表 ramp 不得携带表
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 3.0, 4);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);   // 首步时间须为 0

    // 合法的一步仍可加（前面的失败**没有**留下半个步）
    const XfStepSpec ok = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &ok, &stOut));
    XfStep got = XF_HANDLE_NULL;
    XfStep* gotOut = &got;
    XF_ASSERT_OK(XfAnalysis_AskStep(&ana, 0, &gotOut));
    XF_ASSERT_EQ(got, st);

    // 步时间不连续 ⇒ XF_BAD_PARAM
    const XfStepSpec jump = MakeStepSpec(XF_STEPKIND_TRANSIENT, XF_RAMP_LINEAR, 2.0, 5.0, 8);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &jump, &stOut), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
}

// ── 步驱动 ──────────────────────────────────────────────────────────────

/// ★ 步驱动：**不收敛走判定不走状态码**，且判定落在**该分析的 ctx** 里
void CaseRunStep()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st = XF_HANDLE_NULL;
    XfStep* stOut = &st;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &st, &res));
    XF_ASSERT_EQ(res.outcome, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK));
    XF_ASSERT_EQ(res.stepId, 0);
    XF_ASSERT_EQ(res.incCount, 0);
    XF_ASSERT_EQ(res.cutbackTotal, 3);
    XF_ASSERT_NEAR(res.tau, 0.0, 0.0);
    XF_ASSERT_NEAR(res.time, 0.0, 0.0);
    XF_ASSERT_EQ(res.converged, 0);                  // 绝不含糊地宣称「已收敛」

    // ★ 判定写进了**该分析自己的 ctx**（借用视图取回后读得到同一份）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.structSize, static_cast<int32_t>(sizeof(XfFaultVerdict)));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK));
    XF_ASSERT_TRUE(v.fault != nullptr);
    XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ITER_LIMIT);
    XF_ASSERT_EQ(v.fault->stepId, 0);
    XF_ASSERT_EQ(v.fault->structSize, static_cast<int32_t>(sizeof(XfConvergeFault)));
    XF_ASSERT_EQ(ctx->fault.hasFault, 1);

    // 另一个分析的 ctx **看不到**这份判定（不串台）
    XfAnalysis other = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &other));
    XfSolverCtx* otherCtx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&other, &otherCtx));
    XfFaultVerdict ov{};
    std::memset(&ov, 0, sizeof(ov));
    XF_ASSERT_ST(XfSolver_AskVerdict(otherCtx, &ov), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(ov.hasVerdict, 0);
    XF_ASSERT_EQ(otherCtx->fault.hasVerdict, 0);

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&other);
}

/// 负路径：步驱动的入参
void CaseRunStepNegative()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st = XF_HANDLE_NULL;
    XfStep* stOut = &st;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    res.outcome = 12345;                             // 哨兵
    XF_ASSERT_ST(XfAnalysis_RunStep(nullptr, &st, &res), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);                // 出参保持原值
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, nullptr, &res), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, &st, nullptr), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);

    // 步不属于该分析 ⇒ 拒绝
    XfAnalysis other = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &other));
    XF_ASSERT_ST(XfAnalysis_RunStep(&other, &st, &res), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&other);
}

// ── ramp 求值 ───────────────────────────────────────────────────────────

/// ramp 闭集：λ(τ) 与解析导数；失败不写出参
void CaseRamp()
{
    double lam = -1.0;
    double dlam = -1.0;

    // 恒定
    XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_CONST, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 1.0, 0.0);
    XF_ASSERT_NEAR(dlam, 0.0, 0.0);

    // 线性
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.5, 0.0);
    XF_ASSERT_NEAR(dlam, 1.0, 0.0);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.0, 0.0);

    // 阶跃：τ=0 为 0，τ>0 为 1
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_STEP, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.0, 0.0);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 1.0, 0.0);

    // 指数（按固定 α 归一 ⇒ λ(1)=1）
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_EXP, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.0, 1e-15);
    XF_ASSERT_OK(XfRamp_Eval(&s, 1.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 1.0, 1e-12);

    // 正弦
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_SIN, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.7071067811865476, 1e-12);
    XF_ASSERT_NEAR(dlam, 1.1107207345395915, 1e-12);

    // 平滑（二阶连续）
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_SMOOTH, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.5, 0.0);
    XF_ASSERT_NEAR(dlam, 1.5, 0.0);

    // 表插值
    double table[4] = {0.0, 0.0, 1.0, 1.0};
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_TABLE, 1.0, 0.0, 4);
    s.rampTable = table;
    s.tablePairs = 2;
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.5, 1e-15);
    XF_ASSERT_NEAR(dlam, 1.0, 1e-15);

    // 用户 ramp：冻结的步规格不携带回调字段 ⇒ 不可求值（MILD）
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_USER, 1.0, 0.0, 4);
    lam = -1.0;
    XF_ASSERT_ST(XfRamp_Eval(&s, 0.5, &lam, &dlam), XF_NOT_IMPLEMENTED);
    XF_ASSERT_NEAR(lam, -1.0, 0.0);                   // 出参保持原值

    // τ 越界 ⇒ XF_BAD_PARAM 且不写出参
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    lam = -1.0;
    dlam = -1.0;
    XF_ASSERT_ST(XfRamp_Eval(&s, 1.5, &lam, &dlam), XF_BAD_PARAM);
    XF_ASSERT_NEAR(lam, -1.0, 0.0);
    XF_ASSERT_NEAR(dlam, -1.0, 0.0);
    XF_ASSERT_ST(XfRamp_Eval(&s, -0.1, &lam, &dlam), XF_BAD_PARAM);
    XF_ASSERT_NEAR(lam, -1.0, 0.0);

    // 空指针
    XF_ASSERT_ST(XfRamp_Eval(nullptr, 0.5, &lam, &dlam), XF_BAD_PARAM);
    XF_ASSERT_ST(XfRamp_Eval(&s, 0.5, nullptr, &dlam), XF_BAD_PARAM);
}

/// 步重启：增量号须落在已提交范围内
void CaseRestart()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st = XF_HANDLE_NULL;
    XfStep* stOut = &st;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

    XF_ASSERT_OK(XfStep_Restart(&st, 0));            // 尚未提交任何增量 ⇒ 只有 0 合法
    XF_ASSERT_ST(XfStep_Restart(&st, 1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfStep_Restart(&st, -1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfStep_Restart(nullptr, 0), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
    XF_ASSERT_ST(XfStep_Restart(&st, 0), XF_BAD_PARAM);   // 销毁后步视图失效
}

/// 确定性：规格完全相同的两个分析 ⇒ 步驱动结果逐字节相同
void CaseDeterminism()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis a1 = XF_HANDLE_NULL;
    XfAnalysis a2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a1));
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a2));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st1 = XF_HANDLE_NULL;
    XfStep st2 = XF_HANDLE_NULL;
    XfStep* st1Out = &st1;
    XfStep* st2Out = &st2;
    XF_ASSERT_OK(XfAnalysis_AddStep(&a1, &s, &st1Out));
    XF_ASSERT_OK(XfAnalysis_AddStep(&a2, &s, &st2Out));

    XfStepResult r1{};
    XfStepResult r2{};
    std::memset(&r1, 0, sizeof(r1));
    std::memset(&r2, 0, sizeof(r2));
    XF_ASSERT_OK(XfAnalysis_RunStep(&a1, &st1, &r1));
    XF_ASSERT_OK(XfAnalysis_RunStep(&a2, &st2, &r2));
    XF_ASSERT_TRUE(std::memcmp(&r1, &r2, sizeof(r1)) == 0);

    // 同一 ctx 连读两次判定 ⇒ 逐位相同（通道里没有隐藏状态）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &ctx));
    XfFaultVerdict v1{};
    XfFaultVerdict v2{};
    std::memset(&v1, 0, sizeof(v1));
    std::memset(&v2, 0, sizeof(v2));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v1));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v2));
    XF_ASSERT_TRUE(std::memcmp(&v1, &v2, sizeof(v1)) == 0);

    XfAnalysis_Destroy(&a1);
    XfAnalysis_Destroy(&a2);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 Analysis 族真实化（D-10 裁定 63）===\n");
    CaseCreateDestroy();
    CaseCreateNegative();
    CaseCtxUnique();
    CaseCtxNegative();
    CaseCtxAfterDestroy();
    CaseAddAskStep();
    CaseStepNegative();
    CaseRunStep();
    CaseRunStepNegative();
    CaseRamp();
    CaseRestart();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Analysis");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
