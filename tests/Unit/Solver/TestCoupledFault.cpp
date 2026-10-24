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
 *
 *      ★ **迭代语义（本批新增）**：父层的场间耦合残差与欠松弛作用在**场的
 *      数据段**上（L0 通道 `XF/Core/Field.h`）⇒ 迭代语义**必须用带数据段的场**
 *      才测得出来 ⇒ 本文件用 `BoundField`（伪造句柄 + 绑定本地数据段；L4 的
 *      `XfField_Create` 至今是桩 ⇒ 测试只能代拥有层登记一次）⇒ 回调的行为
 *      写在**数据段**里（计数 / 固定点迭代 / 常数场）⇒ 轮次、松弛与判据
 *      **全部可观测**（读回数据段的值即可）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/coupledfault.h、xf/solver/fault.h、xf/solver/layerctx.h、
 *          xf/core/field.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 79 承载实现的契约测试）
 *      2026-10-21  rev2  **迭代语义用例**（D-10 裁定 130 的 `COUPLED-ALGO-ITERATION`
 *                        批次）：新增 5 个用例钉住「`subIter` 生效（轮次可观测）」
 *                        ·「`relaxFactor` 生效（ω = 0.5 与 ω = 1 的结果不同）」
 *                        ·「`convResid` 达成 ⇒ 成功 / 未达成 ⇒ 返 `XF_OK` + 判定
 *                        「本增量作废」+ 故障带出」·「算法参数非法 ⇒
 *                        `XF_BAD_PARAM` 且场未被触碰」·「强耦合忽略 `subIter`」。
 *============================================================================*/
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/coupled/CoupledFault.h"

#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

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

/// 一个**带数据段的场**（测试用）：伪造句柄 + 绑定本地缓冲
///
/// ⚠ **为什么必须带数据段**：父层的场间耦合残差与欠松弛作用在**场的数据段**上
///   （L0 通道 `XF/Core/Field.h`）⇒ 只给不透明句柄时父层**测不到**残差（诚实
///   边界：不可测 ⇒ 不据此判不收敛）⇒ **迭代语义测不出来**。
/// ⚠ **为什么能伪造句柄**：`XF_MAKE_HANDLE` 是公开的位运算宏，而 L4 的
///   `XfField_Create` 至今是桩 ⇒ 测试没有别的办法拿到带数据的场 ⇒ 测试**代
///   拥有层**登记一次数据段（L0 的唯一写入点 `XfField_BindData`）。
/// ⚠ **槽位号必须互不相同**（同一用例内）⇒ 登记互不覆盖；析构时注销 ⇒ 不留
///   悬挂登记（否则后续用例的同槽位场会读到上一场的缓冲）。
class BoundField {
public:
    /// @param[in] slot  槽位号（**同一用例内互不相同**）。
    /// @param[in] nums  元素个数（≤ `kBoundMax`）。
    /// @param[in] init  初始值（整个数据段填同一值 ⇒ 便于算期望）。
    BoundField(uint64_t slot, int64_t nums, double init)
        : handle_(XF_MAKE_HANDLE(1, slot, 1)), nums_(nums)
    {
        for (int64_t k = 0; k < kBoundMax; ++k) {
            data_[k] = init;
        }
        XF_ASSERT_OK(XfField_BindData(handle_, data_, nums_, XF_VALUE_F64));
    }
    ~BoundField()
    {
        XfField_UnbindData(handle_);
    }
    BoundField(const BoundField&) = delete;
    BoundField& operator=(const BoundField&) = delete;

    XfField handle() const { return handle_; }
    int64_t nums() const { return nums_; }
    double value(int64_t k) const { return data_[k]; }

private:
    static constexpr int64_t kBoundMax = 8;   ///< 数据段的定长（**零分配**：栈上数组）

    XfField handle_;
    double  data_[kBoundMax];
    int64_t nums_;
};

/// 取场的**可写数据视图**（测试侧 · L0 计算通道 ADR-0026）
bool ViewMut(XfField field, double** data, int64_t* nums)
{
    void* raw = nullptr;
    int64_t cnt = 0;
    XfValueKind kind = XF_VALUE_F64;
    if (XfField_ViewMut(field, &raw, &cnt, &kind) != XF_OK) {
        return false;
    }
    if (raw == nullptr || cnt <= 0 || kind != XF_VALUE_F64) {
        return false;
    }
    *data = static_cast<double*>(raw);
    *nums = cnt;
    return true;
}

/// 子问题回调：**计数**（每次调用把本场 +1 ⇒ 场值即「本场被解了几次」）
///
/// ⚠ 值一直变 ⇒ 场间相对变化**永不**降到判据以下 ⇒ 正好用来钉「内迭代用尽
///   ⇒ 判定不收敛」这条路径。
XfStatus CountBlock(void* ctx, const XfField* fields, XfField* out, int32_t subProblemId,
                    XfCoupledFaultReport* report)
{
    (void)ctx; (void)fields; (void)report;
    double* data = nullptr;
    int64_t nums = 0;
    if (!ViewMut(out[subProblemId], &data, &nums)) {
        return XF_BAD_PARAM;
    }
    for (int64_t k = 0; k < nums; ++k) {
        data[k] += 1.0;
    }
    return XF_OK;
}

/// 子问题回调：**固定点迭代** `x ← (x + 1)/2`（收敛到 1 ⇒ 相对变化逐轮下降）
XfStatus FixedPointBlock(void* ctx, const XfField* fields, XfField* out,
                          int32_t subProblemId, XfCoupledFaultReport* report)
{
    (void)ctx; (void)fields; (void)report;
    double* data = nullptr;
    int64_t nums = 0;
    if (!ViewMut(out[subProblemId], &data, &nums)) {
        return XF_BAD_PARAM;
    }
    for (int64_t k = 0; k < nums; ++k) {
        data[k] = (data[k] + 1.0) * 0.5;
    }
    return XF_OK;
}

/// 子问题回调：**常数场**（每次把本场写成 1.0 ⇒ 场的变化只来自父层的欠松弛）
XfStatus ConstantBlock(void* ctx, const XfField* fields, XfField* out,
                       int32_t subProblemId, XfCoupledFaultReport* report)
{
    (void)ctx; (void)fields; (void)report;
    double* data = nullptr;
    int64_t nums = 0;
    if (!ViewMut(out[subProblemId], &data, &nums)) {
        return XF_BAD_PARAM;
    }
    for (int64_t k = 0; k < nums; ++k) {
        data[k] = 1.0;
    }
    return XF_OK;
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

/// 取故障的**值拷贝**（**故障视图可能为空** ⇒ 归零 ⇒ 不解引用空指针）
///
/// ⚠ **为什么不用 `v.fault->code` 直接解引用**：断言框架**失败不中断**（单条断言
///   失败后仍会走到下一行）⇒ 若实现回退到「判定非收敛但没带故障」，直接解引用
///   会**段错误** ⇒ 把「一条断言失败」放大成「整个套件崩掉」（且崩掉就看不到
///   其余断言的结果）⇒ 本批新增的迭代用例一律走本助手（空 ⇒ 归零的故障 ⇒
///   断言照样**报红**而不是崩）。
XfConvergeFault FaultOf(const XfFaultVerdict* v)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    if (v != nullptr && v->fault != nullptr) {
        f = *v->fault;
    }
    return f;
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

/// ★ **内迭代生效**：`subIter` = 5 ⇒ 父层跑 5 轮 ⇒ 每个场被解 5 次（**轮次可观测**）
///
/// ⚠ 判据取 1e-12（**永不达成**）⇒ 必然跑满内迭代上限 ⇒ 场值即轮数。
void CaseSubIterRounds()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    BoundField f0(101, 1, 0.0);
    BoundField f1(102, 1, 0.0);
    XfField fields[2];
    fields[0] = f0.handle();
    fields[1] = f1.handle();

    XfCoupledConfig cfg = MakeCfg(2);
    cfg.subIter = 5;
    cfg.relaxFactor = 1.0;
    cfg.convResid = 1.0e-12;

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, CountBlock, fields));

    // 每轮每个场各解一次 ⇒ 5 轮后每个场的值 = 5
    XF_ASSERT_NEAR(f0.value(0), 5.0, 1e-15);
    XF_ASSERT_NEAR(f1.value(0), 5.0, 1e-15);

    // 判据未达成 ⇒ **数值失败**：仍返 XF_OK + 判定「本增量作废」+ 结构化故障
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);
    const XfConvergeFault f = FaultOf(&v);
    XF_ASSERT_EQ(f.code, XF_CONV_F_ITER_LIMIT);
    XF_ASSERT_EQ(f.action, XF_ACT_REDUCE_STEP);
    XF_ASSERT_EQ(f.iterNums, 5);        // 实跑轮数
    XF_ASSERT_EQ(f.maxIterNums, 5);      // 轮数上限（= subIter）
    XF_ASSERT_NEAR(f.residRatio, 1.0 / 5.0, 1e-15);   // 末轮：|5−4| / max(5,4)
    XF_ASSERT_NEAR(f.residTolerance, 1.0e-12, 1e-15);  // 容差 = convResid

    // 本次**没有回调报告** ⇒ 报告通道里没有报告（父层不编造报告）
    AssertNoReport(ctx);
}

/// ★ **收敛判据达成 ⇒ 成功**：固定点迭代第 4 轮的相对变化 ≤ 判据 ⇒ **提前收敛**
///
/// ⚠ 固定点迭代 `x ← (x+1)/2` ⇒ `x_k = 1 − 2^{−k}`（二进制可精确表示 ⇒ 期望值
///   逐位可核对）；相对变化 `|x_{k+1} − x_k| / max(x_{k+1}, x_k)` = 1 / 0.333 / 0.143 /
///   0.067 ⇒ 第 4 轮首次 ≤ 0.1 ⇒ 判定「已收敛」。
void CaseConvResidMet()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    BoundField f0(103, 1, 0.0);
    BoundField f1(104, 1, 0.0);
    XfField fields[2];
    fields[0] = f0.handle();
    fields[1] = f1.handle();

    XfCoupledConfig cfg = MakeCfg(2);
    cfg.subIter = 10;               // 上限 10 轮（实际第 4 轮就收敛 ⇒ 提前退出）
    cfg.relaxFactor = 1.0;
    cfg.convResid = 0.1;

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, FixedPointBlock, fields));

    // 恰好跑了 4 轮（0.5 → 0.75 → 0.875 → 0.9375）
    XF_ASSERT_NEAR(f0.value(0), 0.9375, 1e-15);
    XF_ASSERT_NEAR(f1.value(0), 0.9375, 1e-15);

    // 判定为「已收敛」+ 无故障
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    // 成功 ⇒ 报告通道里没有报告
    AssertNoReport(ctx);
}

/// ★ **松弛因子生效**：ω = 0.5 ⇒ 三轮后 0.875；ω = 1 ⇒ 三轮后 1.0（**差异可观测**）
///
/// ⚠ 回调把场写成常数 1.0 ⇒ 场的值只由**父层的欠松弛**决定 ⇒ `x ← (1−ω)·x_old
///   + ω·1.0` ⇒ 0.5 → 0.75 → 0.875。
void CaseRelaxFactorEffective()
{
    // ① ω = 0.5（欠松弛）
    {
        AnalysisCtx _ah;
        XfSolverCtx* const ctx = _ah.ctx;
        BoundField f0(105, 1, 0.0);
        BoundField f1(106, 1, 0.0);
        XfField fields[2];
        fields[0] = f0.handle();
        fields[1] = f1.handle();

        XfCoupledConfig cfg = MakeCfg(2);
        cfg.subIter = 3;
        cfg.relaxFactor = 0.5;
        cfg.convResid = 1.0e-12;        // 判据永不达成 ⇒ 跑满 3 轮

        XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, ConstantBlock, fields));

        XF_ASSERT_NEAR(f0.value(0), 0.875, 1e-15);
        XF_ASSERT_NEAR(f1.value(0), 0.875, 1e-15);

        // 判据未达成 ⇒ 判定「本增量作废」+ 故障带出（不收敛不是状态码）
        XfFaultVerdict v{};
        std::memset(&v, 0, sizeof(v));
        XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
        XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CUTBACK));
        XF_ASSERT_EQ(v.hasFault, 1);
        XF_ASSERT_EQ(FaultOf(&v).code, XF_CONV_F_ITER_LIMIT);
    }

    // ② ω = 1.0（不松弛）⇒ 同样的三轮 ⇒ 1.0 ⇒ **与 ① 的差异证明 ω 真被消费**
    {
        AnalysisCtx _ah;
        XfSolverCtx* const ctx = _ah.ctx;
        BoundField f0(107, 1, 0.0);
        BoundField f1(108, 1, 0.0);
        XfField fields[2];
        fields[0] = f0.handle();
        fields[1] = f1.handle();

        XfCoupledConfig cfg = MakeCfg(2);
        cfg.subIter = 3;
        cfg.relaxFactor = 1.0;
        cfg.convResid = 1.0e-12;

        XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, ConstantBlock, fields));

        XF_ASSERT_NEAR(f0.value(0), 1.0, 1e-15);
        XF_ASSERT_NEAR(f1.value(0), 1.0, 1e-15);
    }
}

/// ★ **算法参数非法 ⇒ `XF_BAD_PARAM`**（**先于任何回调调用** ⇒ 场数组未被触碰）
void CaseBadAlgoParams()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    BoundField f0(109, 1, 0.0);
    XfField fields[1];
    fields[0] = f0.handle();

    const XfCoupledConfig cfg = MakeCfg(1);

    XfCoupledConfig zeroIter = cfg;
    zeroIter.subIter = 0;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &zeroIter, CountBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig negIter = cfg;
    negIter.subIter = -3;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &negIter, CountBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig bigRelax = cfg;
    bigRelax.relaxFactor = 1.5;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &bigRelax, CountBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig negRelax = cfg;
    negRelax.relaxFactor = -0.5;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &negRelax, CountBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig negResid = cfg;
    negResid.convResid = -1.0e-3;
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &negResid, CountBlock, fields), XF_BAD_PARAM);

    XfCoupledConfig badKind = cfg;
    badKind.kind = XfTest::BadEnum<XfCouplingKind>(99);
    XF_ASSERT_ST(XfCoupled_SolveFault(ctx, &badKind, CountBlock, fields), XF_BAD_PARAM);

    // ★ 场数组**未被触碰**（回调从未被调用 ⇒ 值原样）
    XF_ASSERT_NEAR(f0.value(0), 0.0, 1e-15);
    // 参数非法 ⇒ 不写判定、不写报告
    AssertNoVerdict(ctx);
    AssertNoReport(ctx);
}

/// ★ **强耦合忽略 `subIter`**（`Solver/Coupled.h` 的字段承诺）⇒ 只跑一轮
void CaseKindIgnoresSubIter()
{
    AnalysisCtx _ah;
    XfSolverCtx* const ctx = _ah.ctx;
    BoundField f0(110, 1, 0.0);
    BoundField f1(111, 1, 0.0);
    XfField fields[2];
    fields[0] = f0.handle();
    fields[1] = f1.handle();

    XfCoupledConfig cfg = MakeCfg(2);
    cfg.subIter = 5;
    cfg.relaxFactor = 1.0;
    cfg.convResid = 1.0e-12;
    cfg.kind = XF_CPL_STRONG;          // 强耦合 ⇒ `subIter` 被忽略

    XF_ASSERT_OK(XfCoupled_SolveFault(ctx, &cfg, CountBlock, fields));

    // 只跑一轮 ⇒ 每个场只被解一次（弱耦合同样配置会跑 5 轮 ⇒ 值 = 5）
    XF_ASSERT_NEAR(f0.value(0), 1.0, 1e-15);
    XF_ASSERT_NEAR(f1.value(0), 1.0, 1e-15);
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
    CaseSubIterRounds();
    CaseConvResidMet();
    CaseRelaxFactorEffective();
    CaseBadAlgoParams();
    CaseKindIgnoresSubIter();
    XfTest::Report("Unit/Solver/CoupledFault");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
