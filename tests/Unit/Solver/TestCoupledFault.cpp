/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestCoupledFault.cpp
 *  模块:   tests / unit / solver / coupledfault
 *  职责:   耦合子问题故障带出契约的契约测试（D-10 裁定 79）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「数值失败不许变成状态码」**：子问题不收敛 ⇒ 父层返
 *      `XF_OK` + 判定为 `XF_STEP_CUTBACK` + 故障槽里是回调报告 ⇒ 宿主经
 *      `XfSolver_AskVerdict` 与 `XfCoupled_AskFaultReport` 读得到。
 *
 *      **白名单只认两个码**：其余任何码 ⇒ **原样透传**、**不写槽** ⇒ 父层
 *      **不猜**（不翻译、不改写）。
 *
 *      **报告不可用 ⇒ 不转发**：回调返白名单码但报告尺寸不符 ⇒
 *      `XF_INVALID_DATA`；报告没有判别类别 ⇒ 写不出故障 ⇒ `XF_BAD_PARAM`
 *      （**绝不降级 XF_OK**，裁定 52⑤）。
 *
 *      **失败后场半更新 ⇒ 不回滚**：回调留下的半更新状态原样留在场数组里 ⇒
 *      调用方须**整族重解**（不引入半吊子回滚）。
 *
 *      **别名禁令**：`out` 与 `fields` **不得**是同一数组 ⇒ 回调在运行期自检
 *      并把结果写进出参场 ⇒ 测试可观测。
 *
 *      **为什么不用文件作用域可变状态**：内核纪律禁之（`lint` L013）⇒ 本套件
 *      的回调行为改由**输入场句柄编码**（模式槽 = 场数组的第 3 槽，回调从不
 *      写它 ⇒ 父层的回写不会冲掉它）⇒ 无需任何全局状态。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/coupledfault.h、xf/solver/fault.h、xf/solver/layerctx.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 79 承载实现的契约测试）
 *============================================================================*/
#include "XF/Core/Handle.h"
#include "XF/Solver/Analysis.h"
#include "XF/Solver/CoupledFault.h"

#include "XF/Solver/Fault.h"
#include "XF/Solver/LayerCtx.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 回调行为模式（**由输入场句柄编码** ⇒ 无文件作用域可变状态）
constexpr uint64_t kModeOk         = 1;  ///< 成功
constexpr uint64_t kModeMath       = 2;  ///< 数学段「算不动」+ 完整报告
constexpr uint64_t kModeLinalg     = 3;  ///< 线代段「迭代未达容差」+ 完整报告
constexpr uint64_t kModeForeign    = 4;  ///< 白名单外的码（内核失败路径）
constexpr uint64_t kModeBadSize    = 5;  ///< 白名单码但报告尺寸不符
constexpr uint64_t kModeNoCategory = 6;  ///< 白名单码但报告无判别类别
constexpr uint64_t kModePartial    = 7;  ///< 只写了部分出参场就失败（半更新）

/// 模式槽在场数组中的下标（回调**从不写它** ⇒ 父层的回写不会冲掉它）
constexpr int32_t kModeSlot = 2;

/// 出参场里的可观测痕迹
constexpr uint64_t kOutTraceBase = 0x100;  ///< out[0] = 基址 + 子问题号
constexpr uint64_t kOutAliasFlag = 0x200;  ///< out[1] = 该值 ⇒ 回调看到 out 与 fields 别名

/// 场数组的哨兵值（**未被触碰**的判据）
constexpr uint64_t kSentinel0 = 0xA1A1A1A1u;
constexpr uint64_t kSentinel1 = 0xB2B2B2B2u;

/// 造一个可用的层内上下文（**首字段是故障槽**；族状态挂载点为空）
XfSolverCtx MakeCtx()
{
    XfSolverCtx ctx{};
    std::memset(&ctx, 0, sizeof(ctx));
    XF_ASSERT_OK(XfSolverCtx_Init(&ctx));
    return ctx;
}

/// 造一份**合法的分析规格**（版本化字段逐项填对；网格可空 ⇒ 本项不校验网格活性）
XfAnalysisSpec MakeSpec()
{
    XfAnalysisSpec spec{};
    std::memset(&spec, 0, sizeof(spec));
    spec.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec));
    spec.mesh = XF_HANDLE_NULL;
    spec.domainNums = 1;
    spec.stepReserve = 0;
    spec.parallel.structSize = static_cast<int32_t>(sizeof(XfParallelConfig));
    spec.parallel.threadNums = 1;
    spec.parallel.pinCore = 1;
    spec.parallel.balancedChunks = 1;
    spec.parallel.numaAware = 0;
    return spec;
}

/// 造一个**分析层内上下文**（⚠ 耦合族的报告通道要求这种 ctx：族私有状态槽挂在
/// **分析层**的 ctx 上 ⇒ 由公共入口 `XfSolver_AskCtx` 取得 ⇒ 独立创建的 ctx 没有
/// 族状态槽 ⇒ 报告无处可放 ⇒ 见冻结头 rev4 的说明）。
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

/// 填一份**合规**的回调报告（**生产方自填**：父层只转发，不臆断）
void FillReport(XfCoupledFaultReport* report, int32_t subProblemId,
                XfConvergeFaultCode code)
{
    report->structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    report->subProblemId = subProblemId;   // 原样回填父层告知的子问题号
    report->status = XF_OK;                // 父层会改写成回调返回的**确切码**
    report->code = code;
    report->action = XF_ACT_REDUCE_STEP;
    report->iterNums = 8;
    report->maxIterNums = 10;
    report->residRatio = 8.31e-3;
    report->residTolerance = 5.0e-3;
    std::snprintf(report->actionHint, sizeof(report->actionHint), "sub %d: force residual",
                  static_cast<int>(subProblemId));
}

/// 测试用的子问题回调（**同步、同线程**：在父层入口的调用栈内完成）
XfStatus TestBlock(void* ctx, const XfField* fields, XfField* out, int32_t subProblemId,
                   XfCoupledFaultReport* report)
{
    if (ctx == nullptr || fields == nullptr || out == nullptr || report == nullptr) {
        return XF_BAD_PARAM;
    }
    const uint64_t mode = static_cast<uint64_t>(fields[kModeSlot]);
    out[0] = static_cast<XfField>(kOutTraceBase + static_cast<uint64_t>(subProblemId));
    if (mode != kModePartial) {
        // 别名自检：`out` 与 `fields` 同数组 ⇒ 写进标志位（测试可观测）
        out[1] = (out == fields) ? static_cast<XfField>(kOutAliasFlag)
                                 : static_cast<XfField>(0);
    }

    if (mode == kModeMath) {
        FillReport(report, subProblemId, XF_CONV_F_FORCE_RESIDUAL);
        return XF_MATH_NO_CONVERGE;
    }
    if (mode == kModeLinalg) {
        FillReport(report, subProblemId, XF_CONV_F_ITER_LIMIT);
        return XF_LINALG_NO_CONVERGE;
    }
    if (mode == kModeForeign) {
        return XF_LINALG_SINGULAR;          // 白名单外 ⇒ 父层原样透传
    }
    if (mode == kModeBadSize) {
        FillReport(report, subProblemId, XF_CONV_F_FORCE_RESIDUAL);
        report->structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport)) + 1;
        return XF_MATH_NO_CONVERGE;         // 白名单码但报告不可用
    }
    if (mode == kModeNoCategory) {
        FillReport(report, subProblemId, XF_CONV_F_NONE);   // 无判别类别
        return XF_MATH_NO_CONVERGE;
    }
    if (mode == kModePartial) {
        FillReport(report, subProblemId, XF_CONV_F_FORCE_RESIDUAL);
        return XF_MATH_NO_CONVERGE;         // 只写了 out[0] ⇒ 半更新
    }
    return XF_OK;
}

/// 造一份「模式 = mode」的场数组（**模式槽在第 3 槽**）
void MakeFields(XfField* fields, uint64_t mode)
{
    fields[0] = static_cast<XfField>(kSentinel0);
    fields[1] = static_cast<XfField>(kSentinel1);
    fields[kModeSlot] = static_cast<XfField>(mode);
}

/// 断言「槽里还没有任何判定与故障」
void AssertNoVerdict(XfSolverCtx* ctx)
{
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(v.structSize, 0);
    XF_ASSERT_EQ(v.hasVerdict, 0);
    XF_ASSERT_EQ(v.hasFault, 0);
}

/// 断言「报告通道里还没有报告」
void AssertNoReport(XfSolverCtx* ctx)
{
    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_ST(XfCoupled_AskFaultReport(ctx, &rep), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(rep.structSize, 0);
}

/// ★ 回调返 `XF_OK` ⇒ 父层 `XF_OK` + 场被更新 + 判定为「成功」
void CaseSolveSuccess()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeOk);

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields));

    // 场被更新：out[0] = 基址 + **最后一次**子问题号 ⇒ 每个子问题调用一次
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[0]), kOutTraceBase + 2u);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[1]), 0u);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[kModeSlot]), kModeOk);   // 模式槽未被冲掉

    // 别名禁令：`out` 与 `fields` **不是**同一数组（回调自检写进 out[1]）
    XF_ASSERT_NE(static_cast<uint64_t>(fields[1]), kOutAliasFlag);

    // 判定为「成功」：已收敛、无故障
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.structSize, static_cast<int32_t>(sizeof(XfFaultVerdict)));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    // 成功 ⇒ 报告通道里没有报告
    AssertNoReport(ctx);
}

/// ★ 数学段「算不动」⇒ 父层**仍返 XF_OK** + 判定 CUTBACK + 故障槽 = 回调报告
void CaseMathNoConverge()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeMath);

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields));

    // 判定：固定 `XF_STEP_CUTBACK`（本增量作废、等待重试）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);

    // 故障槽内容 = 回调报告（类别/动作/迭代数/残差…）
    XF_ASSERT_EQ(v.fault->code, XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_EQ(v.fault->action, XF_ACT_REDUCE_STEP);
    XF_ASSERT_EQ(v.fault->iterNums, 8);
    XF_ASSERT_EQ(v.fault->maxIterNums, 10);
    XF_ASSERT_NEAR(v.fault->residRatio, 8.31e-3, 1e-15);
    XF_ASSERT_NEAR(v.fault->residTolerance, 5.0e-3, 1e-15);
    XF_ASSERT_TRUE(std::strcmp(v.fault->actionHint, "sub 0: force residual") == 0);

    // 报告：码**原样保留**在 status 里（不翻译）+ subProblemId = 本次子问题号
    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &rep));
    XF_ASSERT_EQ(rep.structSize, static_cast<int32_t>(sizeof(XfCoupledFaultReport)));
    XF_ASSERT_ST(rep.status, XF_MATH_NO_CONVERGE);
    XF_ASSERT_EQ(rep.subProblemId, 0);
    XF_ASSERT_EQ(rep.code, XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_EQ(rep.action, XF_ACT_REDUCE_STEP);
    XF_ASSERT_EQ(rep.iterNums, 8);
    XF_ASSERT_EQ(rep.maxIterNums, 10);
    XF_ASSERT_NEAR(rep.residRatio, 8.31e-3, 1e-15);
    XF_ASSERT_NEAR(rep.residTolerance, 5.0e-3, 1e-15);
    XF_ASSERT_TRUE(std::strcmp(rep.actionHint, "sub 0: force residual") == 0);
}

/// ★ 线代段「迭代未达容差」⇒ 同上，且**码原样保留**
void CaseLinalgNoConverge()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeLinalg);

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ITER_LIMIT);

    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &rep));
    XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
    XF_ASSERT_EQ(rep.code, XF_CONV_F_ITER_LIMIT);
}

/// ★ 白名单外的码 ⇒ 父层**原样返回该码**（**不是** XF_INVALID_DATA）+ **不写槽**
void CaseForeignCodePassthrough()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeForeign);

    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields), XF_LINALG_SINGULAR);

    // 不写槽：判定与故障都还是「尚无」
    AssertNoVerdict(ctx);
    AssertNoReport(ctx);
}

/// ★ 回调返白名单码但**报告不可用**（structSize 不符）⇒ XF_INVALID_DATA + 不写槽
void CaseInvalidReport()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeBadSize);

    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields), XF_INVALID_DATA);
    AssertNoVerdict(ctx);
    AssertNoReport(ctx);
}

/// ★ 报告无判别类别 ⇒ 写不出故障 ⇒ XF_BAD_PARAM（**绝不降级 XF_OK**）
void CaseNoCategory()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeNoCategory);

    // ⚠ 裁定 130 裁定④：**类别缺失**与「尺寸不符」**同码** ⇒ `XF_INVALID_DATA`
    //   （那是**回调交来的报告**无效 ⇒ 父层无过错 ⇒ 不是「参数本身非法」）。
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields), XF_INVALID_DATA);
    AssertNoVerdict(ctx);
    AssertNoReport(ctx);
}

/// ★ 父层参数非法 ⇒ XF_BAD_PARAM + **场数组未被触碰**
void CaseBadParams()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeOk);

    XF_ASSERT_ST(XfCoupled_SolveFault(nullptr, &cfg, TestBlock, fields), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, nullptr, TestBlock, fields), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &cfg, nullptr, fields), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &cfg, TestBlock, nullptr), XF_BAD_PARAM);

    XfCoupledConfig badSize = cfg;
    badSize.structSize = static_cast<int32_t>(sizeof(XfCoupledConfig)) + 1;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &badSize, TestBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig zeroFields = cfg;
    zeroFields.fieldNums = 0;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &zeroFields, TestBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig tooManyFields = cfg;
    tooManyFields.fieldNums = 100000;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &tooManyFields, TestBlock, fields), XF_BAD_PARAM);

    // ctx 形状不符（不是层内上下文）⇒ 通道不可用 ⇒ XF_BAD_PARAM
    XfFaultCtx raw{};
    std::memset(&raw, 0, sizeof(raw));
    XF_ASSERT_ST(XfCoupled_SolveFault(&raw, &cfg, TestBlock, fields), XF_BAD_PARAM);

    // ★ 场数组**未被触碰**（回调没被调用 ⇒ 哨兵原样）
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[0]), kSentinel0);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[1]), kSentinel1);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[kModeSlot]), kModeOk);
}

/// ★ 报告查询入口：尚无报告 ⇒ NOT_IMPLEMENTED（MILD）+ 不写 out；有报告 ⇒ 只读视图
void CaseAskFaultReport()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;

    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = 12345;                       // 哨兵：失败时出参保持原值
    XF_ASSERT_ST(XfCoupled_AskFaultReport(ctx, &rep), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(rep.structSize, 12345);

    XF_ASSERT_ST(XfCoupled_AskFaultReport(nullptr, &rep), XF_BAD_PARAM);
    XF_ASSERT_ST(XfCoupled_AskFaultReport(ctx, nullptr), XF_BAD_PARAM);
    XF_ASSERT_EQ(rep.structSize, 12345);

    // 有报告 ⇒ 只读视图（内容与回调写的一致）
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeMath);
    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields));

    XfCoupledFaultReport got{};
    std::memset(&got, 0, sizeof(got));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &got));
    XF_ASSERT_EQ(got.structSize, static_cast<int32_t>(sizeof(XfCoupledFaultReport)));
    XF_ASSERT_ST(got.status, XF_MATH_NO_CONVERGE);
    XF_ASSERT_EQ(got.subProblemId, 0);
    XF_ASSERT_EQ(got.code, XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_EQ(got.iterNums, 8);
    XF_ASSERT_TRUE(std::strcmp(got.actionHint, "sub 0: force residual") == 0);

    // 再取一次 ⇒ 逐位相同（视图稳定 ⇒ 无隐藏时间戳/指针抖动）
    XfCoupledFaultReport again{};
    std::memset(&again, 0, sizeof(again));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(ctx, &again));
    XF_ASSERT_TRUE(std::memcmp(&got, &again, sizeof(got)) == 0);
}

/// ★ 确定性：同一输入两次调用 ⇒ 逐位相同（报告与故障槽）
void CaseDeterminism()
{
    const XfCoupledConfig cfg = MakeCfg(3);

    AnalysisCtx _aha;
    XfSolverCtx* const a = _aha.ctx;
    XfField fa[3];
    MakeFields(fa, kModeMath);
    XF_ASSERT_OK(XfCoupled_SolveFault(a, &cfg, TestBlock, fa));

    AnalysisCtx _ahb;
    XfSolverCtx* const b = _ahb.ctx;
    XfField fb[3];
    MakeFields(fb, kModeMath);
    XF_ASSERT_OK(XfCoupled_SolveFault(b, &cfg, TestBlock, fb));

    XfCoupledFaultReport ra{};
    XfCoupledFaultReport rb{};
    std::memset(&ra, 0, sizeof(ra));
    std::memset(&rb, 0, sizeof(rb));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(a, &ra));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(b, &rb));
    XF_ASSERT_TRUE(std::memcmp(&ra, &rb, sizeof(ra)) == 0);
    XF_ASSERT_TRUE(std::memcmp(&a->fault, &b->fault, sizeof(a->fault)) == 0);

    // 同一上下文上再跑一次同样输入 ⇒ 报告与故障槽仍逐位相同
    XfCoupledFaultReport ra2{};
    std::memset(&ra2, 0, sizeof(ra2));
    XF_ASSERT_OK(XfCoupled_SolveFault(a, &cfg, TestBlock, fa));
    XF_ASSERT_OK(XfCoupled_AskFaultReport(a, &ra2));
    XF_ASSERT_TRUE(std::memcmp(&ra, &ra2, sizeof(ra)) == 0);
}

/// ★ 失败后场半更新 ⇒ 父层**不尝试回滚**（场内容 = 回调留下的半更新状态）
void CaseHalfUpdatedField()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    const XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModePartial);

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, TestBlock, fields));

    // 回调只写了 out[0] ⇒ 场数组里：槽 0 是新值、槽 1 保持旧值（**半更新**）
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[0]), kOutTraceBase);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[1]), kSentinel1);
    XF_ASSERT_EQ(static_cast<uint64_t>(fields[kModeSlot]), kModePartial);

    // 父层**不回滚** ⇒ 判定仍是 CUTBACK（本次增量作废、须整族重解）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
}

}  // namespace

/// 契约用例（裁定 131）：**独立创建的 ctx**（非分析层内嵌）⇒ 族私有状态槽无处可取
/// ⇒ **报告通道不可用** ⇒ 数值失败路径返 `XF_BAD_PARAM`（**不是**覆盖任何既有状态）。
void CaseStandaloneCtx()
{
    XfSolverCtx ctx = MakeCtx();
    XfCoupledConfig cfg = MakeCfg(3);
    XfField fields[3];
    MakeFields(fields, kModeMath);   // 回调返**白名单码**（数值失败）⇒ 父层要写报告
    // 父层**本应**写报告 ⇒ 但通道不可用 ⇒ 明确失败
    const XfStatus st = XfCoupled_SolveFault(&ctx, &cfg, TestBlock, fields);
    XF_ASSERT_ST(st, XF_BAD_PARAM);
    // 独立 ctx ⇒ 报告通道不可用 ⇒ 问报告返「尚无报告」而非崩
    XfCoupledFaultReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    XF_ASSERT_ST(XfCoupled_AskFaultReport(&ctx, &rep), XF_NOT_IMPLEMENTED);
}

int main()
{
    CaseStandaloneCtx();
    std::printf("=== XF 单元测试 · L8 耦合子问题故障带出（D-10 裁定 79）===\n");
    CaseSolveSuccess();
    CaseMathNoConverge();
    CaseLinalgNoConverge();
    CaseForeignCodePassthrough();
    CaseInvalidReport();
    CaseNoCategory();
    CaseBadParams();
    CaseAskFaultReport();
    CaseDeterminism();
    CaseHalfUpdatedField();
    XfTest::Report("Unit/Solver/CoupledFault");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
