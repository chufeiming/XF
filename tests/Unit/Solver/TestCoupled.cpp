/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestCoupled.cpp
 *  模块:   tests / unit / solver / coupled
 *  职责:   L8 耦合族**旧入口** `XfCoupled_Solve` 的契约测试（步进判定写进 ctx
 *          故障槽、数值失败的族层翻译、白名单外码原样透传、参数负路径、确定性）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件钉的是「族必须写判定」+「族层必须翻译 MATH 段码」两条契约**
 *      （D-10 裁定 78 的 D9 与裁定 106）：
 *      ① **成功路径**：回调返 `XF_OK` ⇒ 父层返 `XF_OK` + 判定 `XF_STEP_CONVERGED`
 *         + **故障为空**；
 *      ② **数值失败路径**：回调返**白名单码**（数学段「算不动」/ 线代段「迭代未达
 *         容差」）⇒ 父层**仍返 `XF_OK`**（**MATH 段码不出现在公共返回码里**）+
 *         判定为**非 CONVERGED**（`XF_STEP_CUTBACK`）+ 故障槽里有**有判别力**的
 *         结构化故障（`code != XF_CONV_F_NONE`）；**回调的确切码不丢**（落在族私
 *         有状态里，宿主经 `XfCoupled_AskFaultReport` 读回）；
 *      ③ **白名单外码原样透传**：父层返**同一个码**、**不写槽**（不翻译、不改写）；
 *      ④ **参数非法** ⇒ `XF_BAD_PARAM` + **回调从未被调用**（场数组未被触碰）+
 *         **不写判定**；
 *      ⑤ **确定性**：同一输入两次调用 ⇒ 故障对象**逐字节**相同。
 *
 *      **独立 oracle**：本套件的期望值全部**由判据推导**（码值、判定枚举、故障
 *      类别与建议动作、`subProblemId` 的约定值），**不取自被测实现** ⇒ 被测实现
 *      改坏（不写判定 / 故障类别写成「无」/ 不翻译 MATH 码 / 把白名单外码也翻译
 *      掉 / 忘记清上一份摘要）时本套件必须变红 ⇒ 变异验证见交稿摘要。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/coupled.h、xf/solver/coupledfault.h、xf/solver/analysis.h、
 *          xf/solver/layerctx.h、xf/solver/fault.h、xf/solver/convergence.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 78/96/106：耦合族旧入口真实化的契约测试）
 *============================================================================*/
#include "XF/Solver/coupled/Coupled.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/core/Convergence.h"
#include "XF/Solver/coupled/CoupledFault.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 回调行为模式（**由输入场句柄编码** ⇒ 无文件作用域可变状态）
constexpr uint64_t kModeOk      = 1;  ///< 成功
constexpr uint64_t kModeMath    = 2;  ///< 数学段「算不动」（白名单码）
constexpr uint64_t kModeLinalg  = 3;  ///< 线代段「迭代未达容差」（白名单码）
constexpr uint64_t kModeForeign = 4;  ///< 白名单外的码（内核失败路径）
constexpr uint64_t kModePartial = 5;  ///< 先写场再失败（半更新）

/// 模式槽在场数组中的下标（回调**从不写它** ⇒ 父层的回写不会冲掉它）
constexpr int32_t kModeSlot = 2;

/// 回调写进 `out[0]` 的可观测痕迹（**半更新**路径的判据）
constexpr uint64_t kOutTrace = 0xC0u;

/// 场数组的哨兵值（**未被触碰**的判据）
constexpr uint64_t kSentinel0 = 0xA1A1A1A1u;
constexpr uint64_t kSentinel1 = 0xB2B2B2B2u;

/// 造一份**合法的分析规格**（版本化字段逐项填对；网格可空 ⇒ 本项不校验网格活性）
XfAnalysisSpec MakeSpec()
{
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
    return spec;
}

/// 造一个**分析层内上下文**（⚠ 耦合族的**族私有状态槽**挂在**分析层**的 ctx 上
/// ⇒ 由公共入口 `XfSolver_AskCtx` 取得 ⇒ 独立创建的 ctx 没有族状态槽）。
struct AnalysisCtx {
    XfAnalysis   ana;     ///< 分析句柄（**整数句柄族** ⇒ 传地址）
    XfSolverCtx* ctx;
    AnalysisCtx() : ana(XF_HANDLE_NULL), ctx(nullptr)
    {
        const XfAnalysisSpec spec = MakeSpec();
        XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
        XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    }
    ~AnalysisCtx()
    {
        if (XF_HANDLE_VALID(ana) == XF_OK) {
            XfAnalysis_Destroy(&ana);
        }
    }
    AnalysisCtx(const AnalysisCtx&) = delete;
    AnalysisCtx& operator=(const AnalysisCtx&) = delete;
};

/// 造一个**独立创建**的层内上下文（**不是**分析层内嵌 ⇒ 族私有状态槽不可用）
XfSolverCtx MakeStandaloneCtx()
{
    XfSolverCtx ctx{};
    std::memset(&ctx, 0, sizeof(ctx));
    XF_ASSERT_OK(XfSolverCtx_Init(&ctx));
    return ctx;
}

/// 造一份合规的耦合配置
XfCoupledConfig MakeCfg(int32_t fieldNums)
{
    XfCoupledConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.structSize = static_cast<int32_t>(sizeof(XfCoupledConfig));
    cfg.kind = XF_CPL_SEQ_WEAK;
    cfg.fieldNums = fieldNums;
    cfg.subIter = 1;
    cfg.relaxFactor = 1.0;
    cfg.convResid = 1.0e-3;
    return cfg;
}

/// 测试用的子问题回调（**同步、同线程**：在父层入口的调用栈内完成）
///
/// ⚠ 回调返回 `int32_t`（旧回调形态）⇒ **段信息已丢** ⇒ 父层只能靠硬编码白名单
///   还原语义 ⇒ 这正是「回调必须新增失败表达位」的理由（裁定 79 的 D7）。
/// ⚠ 回调**就地更新**（`out` 与 `fields` 同数组 ⇒ 旧契约允许）⇒ 写 `out[0]` 即
///   写 `fields[0]` ⇒ 半更新路径可观测。
int32_t TestBlock(void* ctx, XfField* fields, XfField* out)
{
    if (ctx == nullptr || fields == nullptr || out == nullptr) {
        return static_cast<int32_t>(XF_BAD_PARAM);
    }
    const uint64_t mode = static_cast<uint64_t>(fields[kModeSlot]);
    out[0] = static_cast<XfField>(kOutTrace);      // 可观测痕迹（就地更新）
    if (mode == kModeMath) {
        return static_cast<int32_t>(XF_MATH_NO_CONVERGE);
    }
    if (mode == kModeLinalg) {
        return static_cast<int32_t>(XF_LINALG_NO_CONVERGE);
    }
    if (mode == kModeForeign) {
        return static_cast<int32_t>(XF_LINALG_SINGULAR);   // 白名单外 ⇒ 原样透传
    }
    if (mode == kModePartial) {
        return static_cast<int32_t>(XF_MATH_NO_CONVERGE);  // 已写 out[0] ⇒ 半更新
    }
    return static_cast<int32_t>(XF_OK);
}

/// 造一份「模式 = mode」的场数组（**模式槽在第 3 槽**）
void MakeFields(XfField* fields, uint64_t mode)
{
    fields[0] = static_cast<XfField>(kSentinel0);
    fields[1] = static_cast<XfField>(kSentinel1);
    fields[kModeSlot] = static_cast<XfField>(mode);
}

/// 读回判定视图（**成对**解读：判定 + 故障）
bool ReadVerdict(XfSolverCtx* ctx, XfFaultVerdict* v)
{
    std::memset(v, 0, sizeof(*v));
    return XfSolver_AskVerdict(ctx, v) == XF_OK;
}

/// 取故障对象的**值拷贝**（不持有视图指针 ⇒ 跨调用可安全比较）
XfConvergeFault FaultOf(const XfFaultVerdict* v)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    if (v->fault != nullptr) {
        f = *v->fault;
    }
    return f;
}

// ── 契约用例 ────────────────────────────────────────────────────────────────

/// ★ **成功路径**：回调返 `XF_OK` ⇒ 父层返 `XF_OK` + 判定「已收敛」+ **故障为空**
void CaseSuccess()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    MakeFields(fields, kModeOk);

    const XfCoupledConfig cfg = MakeCfg(3);
    XF_ASSERT_OK(XfCoupled_Solve(ctx, &cfg, TestBlock, fields));

    // 判定：已收敛 + 无故障（裁定 78 的 D9）
    XfFaultVerdict v{};
    XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    // 回调**就地更新**了场（`out` 与 `fields` 同数组）
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[0]), kOutTrace);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[1]), kSentinel1);
}

/// ★ **数值失败路径（数学段）**：回调返 `XF_MATH_NO_CONVERGE` ⇒ 父层**仍返
/// `XF_OK`** + 判定「本增量作废」+ **有判别力**的结构化故障；**MATH 段码不得
/// 出现在公共返回码里**（裁定 106 的族层翻译义务）
void CaseMathNoConvergeTranslated()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    MakeFields(fields, kModeMath);

    const XfCoupledConfig cfg = MakeCfg(3);
    const XfStatus st = XfCoupled_Solve(ctx, &cfg, TestBlock, fields);

    // ★ 父层返 `XF_OK`（数值失败不是状态码）
    XF_ASSERT_OK(st);
    XF_ASSERT_ST(st, XF_OK);
    // ★ **MATH 段码不出现在公共返回码里**
    XF_ASSERT_NE(st, XF_MATH_NO_CONVERGE);

    // 判定：非 CONVERGED + 故障存在
    XfFaultVerdict v{};
    XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);

    // 故障内容：有判别类别（非「无」⇒ 否则上报会被拒收）+ 建议动作
    const XfConvergeFault f = FaultOf(&v);
    XF_ASSERT_NE(f.code, XF_CONV_F_NONE);
    XF_ASSERT_EQ(f.code, XF_CONV_F_ITER_LIMIT);
    XF_ASSERT_EQ(f.action, XF_ACT_REDUCE_STEP);
    XF_ASSERT_EQ(f.contactMode, XF_CMODE_NONE);
    XF_ASSERT_EQ(f.stepId, static_cast<int64_t>(-1));
    XF_ASSERT_EQ(f.incId, static_cast<int64_t>(-1));
    XF_ASSERT_EQ(f.iterNums, 1);
    XF_ASSERT_EQ(f.maxIterNums, 1);
    XF_ASSERT_NEAR(f.residRatio, 0.0, 0.0);
    XF_ASSERT_NEAR(f.residTolerance, 0.0, 0.0);
    XF_ASSERT_EQ(f.dominantDofNums, 0);
    XF_ASSERT_EQ(f.contactPairNums, static_cast<int64_t>(0));

    // ★ **回调的确切码不丢**：落在族私有状态里（宿主经只读视图读回）
    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &rep));
    XF_ASSERT_ST(rep.status, XF_MATH_NO_CONVERGE);
    XF_ASSERT_EQ(rep.subProblemId, -1);        // 父层自产 ⇒ 无子问题号
    XF_ASSERT_EQ(rep.code, XF_CONV_F_ITER_LIMIT);
    XF_ASSERT_EQ(rep.action, XF_ACT_REDUCE_STEP);
}

/// ★ **数值失败路径（线代段）**：白名单的第二个码 ⇒ 同样被翻译（不外泄）
void CaseLinalgNoConvergeTranslated()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    MakeFields(fields, kModeLinalg);

    const XfCoupledConfig cfg = MakeCfg(3);
    const XfStatus st = XfCoupled_Solve(ctx, &cfg, TestBlock, fields);
    XF_ASSERT_OK(st);
    XF_ASSERT_NE(st, XF_LINALG_NO_CONVERGE);

    XfFaultVerdict v{};
    XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_NE(FaultOf(&v).code, XF_CONV_F_NONE);

    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &rep));
    XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
}

/// ★ **白名单外码原样透传**：父层返**同一个码**、**不翻译**、**不写槽**
void CaseForeignCodePassthrough()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    MakeFields(fields, kModeForeign);

    const XfCoupledConfig cfg = MakeCfg(3);
    const XfStatus st = XfCoupled_Solve(ctx, &cfg, TestBlock, fields);

    // 原样透传（父层不翻译、不改写）
    XF_ASSERT_ST(st, XF_LINALG_SINGULAR);
    XF_ASSERT_NE(st, XF_OK);

    // ★ **不写槽**：既无判定也无故障（内核失败路径 ⇒ 父层不臆断）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);
    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    XF_ASSERT_ST(XfCoupled_AskFaultReport(ctx, &rep), XF_NOT_IMPLEMENTED);
}

/// ★ **参数非法 ⇒ `XF_BAD_PARAM`**，且**回调从未被调用**（场数组未被触碰）、
/// **不写判定**
void CaseBadParams()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    MakeFields(fields, kModeOk);
    const XfCoupledConfig cfg = MakeCfg(3);

    // 空指针
    XF_ASSERT_ST(XfCoupled_Solve(nullptr, &cfg, TestBlock, fields), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_Solve(ctx, nullptr, TestBlock, fields), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &cfg, nullptr, fields), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &cfg, TestBlock, nullptr), XF_BAD_PARAM);

    // 版本化结构体：尺寸必须逐字相符
    XfCoupledConfig badSize = cfg;
    badSize.structSize = static_cast<int32_t>(sizeof(XfCoupledConfig)) + 4;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &badSize, TestBlock, fields), XF_BAD_PARAM);

    // 场数越界（下界 1 · 上界 64，与同族 `XfCoupled_SolveFault` 同口径）
    XfCoupledConfig zeroFields = cfg;
    zeroFields.fieldNums = 0;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &zeroFields, TestBlock, fields), XF_BAD_PARAM);
    XfCoupledConfig manyFields = cfg;
    manyFields.fieldNums = 65;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &manyFields, TestBlock, fields), XF_BAD_PARAM);

    // 算法参数的取值域（本入口只校验、不消费，但取值域非法仍是调用方的错）
    XfCoupledConfig zeroIter = cfg;
    zeroIter.subIter = 0;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &zeroIter, TestBlock, fields), XF_BAD_PARAM);
    XfCoupledConfig bigRelax = cfg;
    bigRelax.relaxFactor = 1.5;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &bigRelax, TestBlock, fields), XF_BAD_PARAM);
    XfCoupledConfig negRelax = cfg;
    negRelax.relaxFactor = -0.5;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &negRelax, TestBlock, fields), XF_BAD_PARAM);
    XfCoupledConfig negResid = cfg;
    negResid.convResid = -1.0e-3;
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &negResid, TestBlock, fields), XF_BAD_PARAM);
    XfCoupledConfig badKind = cfg;
    badKind.kind = XfTest::BadEnum<XfCouplingKind>(99);
    XF_ASSERT_ST(XfCoupled_Solve(ctx, &badKind, TestBlock, fields), XF_BAD_PARAM);

    // ★ **场数组未被触碰**（回调从未被调用 ⇒ 值原样）
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[0]), kSentinel0);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[1]), kSentinel1);
    // 参数非法 ⇒ 不写判定
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);
}

/// ★ **确定性**：同一输入两次调用 ⇒ 判定与故障对象**逐字节**相同
void CaseDeterminism()
{
    XfConvergeFault first{};
    XfConvergeFault second{};
    {
        AnalysisCtx _ah;
        XfSolverCtx* const ctx = _ah.ctx;
        XfField fields[3];
        MakeFields(fields, kModeMath);
        const XfCoupledConfig cfg = MakeCfg(3);
        XF_ASSERT_OK(XfCoupled_Solve(ctx, &cfg, TestBlock, fields));
        XfFaultVerdict v{};
        XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
        first = FaultOf(&v);
    }
    {
        AnalysisCtx _ah;
        XfSolverCtx* const ctx = _ah.ctx;
        XfField fields[3];
        MakeFields(fields, kModeMath);
        const XfCoupledConfig cfg = MakeCfg(3);
        XF_ASSERT_OK(XfCoupled_Solve(ctx, &cfg, TestBlock, fields));
        XfFaultVerdict v{};
        XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
        second = FaultOf(&v);
    }
    // 故障对象**逐字节**相同（含归零过的填充字节 ⇒ 无未初始化读）
    XF_ASSERT_TRUE(std::memcmp(&first, &second, sizeof(first)) == 0);
    XF_ASSERT_EQ(first.code, second.code);
    XF_ASSERT_EQ(first.action, second.action);
    XF_ASSERT_NEAR(first.residRatio, second.residRatio, 0.0);
}

/// ★ **成功 ⇒ 清掉上一份摘要**（成功与故障槽**同源同刻** ⇒ 不留过期的假摘要）
void CaseSuccessClearsSummary()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    const XfCoupledConfig cfg = MakeCfg(3);

    // ① 先失败 ⇒ 留下摘要
    MakeFields(fields, kModeMath);
    XF_ASSERT_OK(XfCoupled_Solve(ctx, &cfg, TestBlock, fields));
    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &rep));

    // ② 再成功 ⇒ 摘要被清掉（否则宿主会读到**过期的假摘要**）
    MakeFields(fields, kModeOk);
    XF_ASSERT_OK(XfCoupled_Solve(ctx, &cfg, TestBlock, fields));
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    XF_ASSERT_ST(XfCoupled_AskFaultReport(ctx, &rep), XF_NOT_IMPLEMENTED);

    // 故障槽与摘要**同源同刻** ⇒ 故障也为空
    XfFaultVerdict v{};
    XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
}

/// ★ **失败后场不可信**（裁定 79 的 D3）：回调留下的**半更新**状态原样留在场数组
/// 里（**不引入半吊子回滚**）⇒ 判定必须说「本增量作废」
void CaseHalfUpdatedField()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    XfField fields[3];
    MakeFields(fields, kModePartial);

    const XfCoupledConfig cfg = MakeCfg(3);
    XF_ASSERT_OK(XfCoupled_Solve(ctx, &cfg, TestBlock, fields));

    // 半更新：回调写了 `out[0]`（= `fields[0]`）后才失败 ⇒ 值留在场数组里
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[0]), kOutTrace);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[1]), kSentinel1);

    // 判定：非 CONVERGED（本增量作废 ⇒ 宿主须整族重解）
    XfFaultVerdict v{};
    XF_ASSERT_TRUE(ReadVerdict(ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
}

/// ★ **独立创建的 ctx**（非分析层内嵌）⇒ 族私有状态槽不可用 ⇒ 数值失败路径明确
/// 失败（`XF_BAD_PARAM`，**不是**覆盖任何既有状态）；成功路径不受影响
void CaseStandaloneCtx()
{
    XfSolverCtx ctx = MakeStandaloneCtx();
    XfField fields[3];
    const XfCoupledConfig cfg = MakeCfg(3);

    // ① 成功路径：判定通道可用（故障槽就绪）⇒ 写「已收敛」
    MakeFields(fields, kModeOk);
    XF_ASSERT_OK(XfCoupled_Solve(&ctx, &cfg, TestBlock, fields));
    XfFaultVerdict v{};
    XF_ASSERT_TRUE(ReadVerdict(&ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));

    // ② 数值失败路径：族私有状态槽无处可放 ⇒ 明确失败（不写槽、不降级 XF_OK）
    MakeFields(fields, kModeMath);
    XF_ASSERT_ST(XfCoupled_Solve(&ctx, &cfg, TestBlock, fields), XF_BAD_PARAM);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 耦合族旧入口（D-10 裁定 78/96/106）===\n");
    CaseSuccess();
    CaseMathNoConvergeTranslated();
    CaseLinalgNoConvergeTranslated();
    CaseForeignCodePassthrough();
    CaseBadParams();
    CaseDeterminism();
    CaseSuccessClearsSummary();
    CaseHalfUpdatedField();
    CaseStandaloneCtx();
    XfTest::Report("Unit/Solver/Coupled");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
