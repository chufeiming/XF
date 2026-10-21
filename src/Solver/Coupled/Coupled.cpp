/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Coupled.cpp
 *  模块:   solver（L8 求解） / coupled（耦合族 · **旧入口**的真实实现）
 *  职责:   实现 Coupled.h 的旧入口 `XfCoupled_Solve`：调用子问题回调一次 +
 *          把**步进判定**与**结构化故障**写进 ctx 的故障槽（不收敛不是状态码）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **数值失败不是状态码**（裁定 78 的 D9）：族每次返回 `XF_OK` 都必须写一次判定
 *      —— 收敛写 `XF_STEP_CONVERGED` + **故障为空**；不收敛写**非 CONVERGED** 判定
 *      + `code != XF_CONV_F_NONE` 的结构化故障（写不出故障就绝不能报成功，裁定
 *      52⑤）⇒ 宿主用 `XfSolver_AskVerdict` 读回**成对**的判定与故障。
 *
 *      **裁定 106 的族层翻译义务（本入口的核心）**：子问题回调返回的**数值失败码**
 *      （数学段「算不动」`XF_MATH_NO_CONVERGE` 与线代段「迭代未达容差」
 *      `XF_LINALG_NO_CONVERGE`）**不得**原样返给编排层（L1 的 MATH 段码在 L8 属
 *      **段语义错误**）⇒ **族层先把它翻译掉**：翻译成「步进判定 + 结构化故障」⇒
 *      父层返 `XF_OK`。**回调的确切码不丢**（落在族私有状态里 ⇒ 宿主经
 *      `XfCoupled_AskFaultReport` 读回）⇒ 翻译不丢信息；**白名单外的码原样透传**
 *      （内核失败路径）⇒ 父层**不翻译、不改写、不写槽**⇒ 不猜。
 *
 *      **本入口是「非规范路径」**（裁定 79 的 D5）：规范路径是
 *      `Solver/CoupledFault.h` 的 `XfCoupled_SolveFault`（回调带**子问题标识**与
 *      **故障报告**）⇒ 故障类别由**生产方（子问题）**给 ⇒ 父层只转发。旧回调返回
 *      `int32_t` ⇒ **没有报告通道** ⇒ 本入口的故障**由父层自产**
 *      （`XF_CONV_F_ITER_LIMIT` + 规则 17 的 `XF_ACT_REDUCE_STEP`）⇒ **不臆断**。
 *
 *      **诚实边界**：旧回调**无子问题标识** ⇒ 父层**无从按子问题分派** ⇒ 本入口
 *      **一次调用**回调（子问题序列由回调内部承担）⇒ 父层**不测**场间残差（**不编造
 *      残差**）⇒ 判定由「各子问题自身已收敛」背书；耦合迭代参数（`subIter` /
 *      `relaxFactor` / `convResid`）本入口**只做取值域校验、不消费** ⇒ 场间收敛判
 *      据与欠松弛由**规范路径**承担。
 *
 *      **私有状态走族槽**（裁定 78 的 D1/D2/D4/D6/D8）：诊断**一律进公共槽**
 *      （`XfFaultCtx` 是唯一的诊断事实源）⇒ 族私有状态表只放**族内工作面**（最近
 *      一次数值失败的**尝试摘要**）⇒ **分配点唯一在分析层**（层内核内接缝）⇒
 *      **族只填槽、不分配、不释放**。**失败后场不可信**（裁定 79 的 D3）：回调中途
 *      失败 ⇒ 场数组**半更新** ⇒ 本入口**不回滚**⇒ 调用方须**整族重解**；**零分
 *      配 + 确定性**：本文件不申请任何内存 ⇒ 同一输入逐位可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/coupled、solver/fault、solver/layerctx、solver/internal（私有头）
 *  导出:   XfCoupled_Solve
 *  不变量: 每次返回 XF_OK 写一次判定；收敛 ⇒ 故障为空；不收敛 ⇒ 故障类别非「无」；白名单外的码原样透传且不写槽
 *  线程:   ctx-confined（回调同线程同步完成；无文件作用域可变状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 78/96/106：耦合族旧入口真实化 ——
 *                        写步进判定进 ctx 故障槽 + 族私有状态走 XF_FAMILY_COUPLED
 *                        槽 + 族层翻译 L1 的 MATH 段码）
 *============================================================================*/
#include "XF/Solver/Coupled.h"

#include "SolverInternal.h"      // 层内私有头：族私有状态表（XF_FAMILY_COUPLED 槽）
#include "XF/Solver/Fault.h"     // XfSolver_ReportVerdict（写层内上下文的故障槽）
#include "XF/Solver/LayerCtx.h"  // XfSolverCtx（层内上下文：首字段是故障槽）

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 子问题回调的**成功码**（回调返回 `int32_t` ⇒ 段信息已丢 ⇒ 成功即 0）
constexpr int32_t kBlockOk = 0;

/// 父层能承载的**场数上限**（与同族 `XfCoupled_SolveFault` 同口径 ⇒ 两入口对
/// 同一份配置的接受范围一致；`Solver/Coupled.h` 的场数上限 64）
constexpr int32_t kCoupledMaxFields = 64;

/// 取层内上下文（**首字段约定**：故障槽在偏移 0；形状不符即空）
///
/// ⚠ `ctx` 必须是 `XfSolverCtx`（`Solver/LayerCtx.h` 的层内上下文唯一公共类型）：
/// 本族的私有状态挂在它的**族状态挂载点**上 ⇒ 只认这一种形状。
XfSolverCtx* LayerCtxOf(void* ctx)
{
    if (ctx == nullptr) {
        return nullptr;
    }
    XfSolverCtx* c = static_cast<XfSolverCtx*>(ctx);
    if (c->fault.structSize != static_cast<int32_t>(sizeof(XfFaultCtx))) {
        return nullptr;      // 故障槽未就绪 ⇒ 不是合法的层内上下文
    }
    if (c->structSize != static_cast<int32_t>(sizeof(XfSolverCtx))) {
        return nullptr;      // 形状不是层内上下文 ⇒ 本族无处挂载私有状态
    }
    return c;
}

/// 取本族私有状态（**族私有状态表的 `XF_FAMILY_COUPLED` 槽**；未建 ⇒ 空）
///
/// ⚠ **只查不建**（`create = 0`）：读路径不触发分配 ⇒ 成功路径**不要求**族槽
///   存在（与同族 `CoupledFault.cpp` 的 `StateOf` 同款）。
XfCoupledFaultState* StateOf(XfSolverCtx* c)
{
    if (c == nullptr) {
        return nullptr;
    }
    void* raw = nullptr;
    const XfStatus st = XfSolver_AskCtxFamilyState(c, XF_FAMILY_COUPLED, 0, &raw);
    if (st != XF_OK || raw == nullptr) {
        return nullptr;      // 槽未建 / ctx 不是分析层内上下文
    }
    return static_cast<XfCoupledFaultState*>(raw);
}

/// 取（或新建）本族私有状态（**分配点唯一在分析层** ⇒ 族不分配、不释放）
///
/// ⚠ **失败不写出参**（`00 篇 §1.3`）：分配失败（`XF_OOM`）或 ctx 不是分析层
///   内上下文（`XF_BAD_PARAM`）⇒ 调用方**明确失败** ⇒ 不得降级成 `XF_OK`。
XfStatus EnsureState(XfSolverCtx* c, XfCoupledFaultState** out)
{
    if (c == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    void* raw = nullptr;
    const XfStatus st = XfSolver_AskCtxFamilyState(c, XF_FAMILY_COUPLED, 1, &raw);
    if (st != XF_OK) {
        return st;          // XF_BAD_PARAM（ctx 形状不对）或 XF_OOM（分配失败）
    }
    *out = static_cast<XfCoupledFaultState*>(raw);
    return XF_OK;
}

/// 造「**子问题数值失败**」的结构化故障（**父层自产**：旧回调没有报告通道）
///
/// ⚠ **不臆断故障类别**：旧回调返回 `int32_t` ⇒ 没有报告通道 ⇒ 父层拿不到子
///   问题自判的类别 ⇒ 按同族父层自产故障的口径取「无单一准则突出超标」的桶
///   （`XF_CONV_F_ITER_LIMIT`）+ 规则 17 的建议（`XF_ACT_REDUCE_STEP`）⇒ 回调的
///   **确切码另存族私有状态**（宿主经 `XfCoupled_AskFaultReport` 读回）⇒
///   「翻译成故障类别」这一步**不丢信息**。
/// ⚠ 父层**无从得知**的量一律取「未知」的约定值（`stepId`/`incId` = −1、
///   `tryNums` = 0、`residRatio`/`residTolerance` = 0、`dominantDofNums` = 0、
///   `contactPairNums` = 0）⇒ **不编造**父层无从得知的量。
XfConvergeFault MakeBlockFault(int32_t cbCode)
{
    XfConvergeFault fault{};
    std::memset(&fault, 0, sizeof(fault));   // 归零 ⇒ 填充字节可比（逐位可复现）
    fault.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    fault.code = XF_CONV_F_ITER_LIMIT;   // 无单一准则突出超标 ⇒ 耗尽类
    fault.contactMode = XF_CMODE_NONE;   // 与接触无关
    fault.action = XF_ACT_REDUCE_STEP;    // 规则 17：迭代耗尽 ⇒ 减小该步的初始增量
    fault.stepId = -1;                    // 族不知道步级记账 ⇒ 交给分析层
    fault.incId = -1;                     //   二次合并（裁定 78 的报告口径）
    fault.tryNums = 0;                    // 父层不知本增量内的尝试次数
    fault.iterNums = 1;                   // 父层只调用回调一次
    fault.maxIterNums = 1;                //   （子问题内部迭代数不可知 ⇒ 不编造）
    fault.cutbackCount = 0.0;
    fault.residRatio = 0.0;               // 父层不测场间残差 ⇒ 不可知
    fault.residTolerance = 0.0;           //   同上（不编造）
    fault.incSize = 0.0;
    fault.dominantDofNums = 0;            // 无场 ⇒ 无自由度级定位
    fault.elementMinJac = 0.0;            // 无网格 ⇒ 不可知
    fault.contactPairNums = 0;
    std::snprintf(fault.actionHint, sizeof(fault.actionHint),
                  "sub-problem returned %d (translated to verdict+fault; "
                  "code not leaked)", static_cast<int>(cbCode));
    return fault;
}

/// 把「本次尝试摘要」写进族私有状态（**父层自产**）
///
/// ⚠ `subProblemId = −1` 是**父层自产**的约定值（旧回调无子问题标识 ⇒ 父层
///   无从得知）⇒ 宿主据此可区分「父层自产的摘要」（本入口）与「回调带出的报告」
///   （同族 `XfCoupled_SolveFault` 的路径，其 `subProblemId ≥ 0`）。
/// ⚠ `status` 记**回调返回的确切码**（原样）⇒ 「码被翻译成故障类别」不丢信息。
void StoreSummary(XfCoupledFaultState* state, int32_t cbCode)
{
    if (state == nullptr) {
        return;
    }
    XfCoupledFaultReport report{};
    std::memset(&report, 0, sizeof(report));
    report.structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    report.subProblemId = -1;                      // 父层自产 ⇒ 无子问题号
    report.status = static_cast<XfStatus>(cbCode); // 回调返回的**确切码**（不翻译）
    report.code = XF_CONV_F_ITER_LIMIT;            // 父层自判的类别（同族口径）
    report.action = XF_ACT_REDUCE_STEP;             // 父层自判的建议动作
    report.iterNums = 1;                           // 父层只调用回调一次
    report.maxIterNums = 1;
    report.residRatio = 0.0;                       // 父层不测 ⇒ 不可知
    report.residTolerance = 0.0;                   //   同上
    std::snprintf(report.actionHint, sizeof(report.actionHint),
                  "coupling sub-problem failed with %d", static_cast<int>(cbCode));
    state->report = report;
    state->hasReport = 1;
}

/// 清掉族私有状态槽里的**上一份尝试摘要**
///
/// ⚠ 何时清：**成功路径**（成功 ⇒ 摘要与故障槽**同源同刻**）⇒ 本次没有失败
///   ⇒ 留着上一份会变成**过期的假摘要**。
void ClearSummary(XfSolverCtx* c)
{
    XfCoupledFaultState* state = StateOf(c);
    if (state != nullptr) {
        state->hasReport = 0;
        std::memset(&state->report, 0, sizeof(state->report));
    }
}

/// 回调返回的码是否属于**数值失败白名单**（白名单只认两个码 ⇒ 其余不猜）
///
/// ⚠ `XfBlockSolveFn` 返回 `int32_t` ⇒ **段信息已丢**（状态码是「段 + 段内
///   序号」的编码值）⇒ 父层只能靠**硬编码白名单**还原语义 ⇒ 这是「回调必须
///   新增失败表达位」的第二个独立理由（裁定 79 的 D7）。
bool IsNumericFailure(int32_t rc)
{
    return rc == static_cast<int32_t>(XF_MATH_NO_CONVERGE) ||
           rc == static_cast<int32_t>(XF_LINALG_NO_CONVERGE);
}

}  // namespace

extern "C" {

XfStatus XfCoupled_Solve(void* ctx, const XfCoupledConfig* cfg,
                         XfBlockSolveFn solve, XfField* fields)
{
    // ── 0. 参数校验（**先于任何回调调用与任何场写入**）────────────────────────
    if (ctx == nullptr || cfg == nullptr || solve == nullptr || fields == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfCoupledConfig))) {
        return XF_BAD_PARAM;
    }
    const int32_t fieldNums = cfg->fieldNums;
    if (fieldNums < 1 || fieldNums > kCoupledMaxFields) {
        return XF_BAD_PARAM;     // 场数越界（与同族 `XfCoupled_SolveFault` 同口径）
    }
    // 耦合迭代参数的**取值域**（本入口只校验、不消费 ⇒ 但取值域非法仍是调用方
    //   的错 ⇒ 明确拒绝；口径与同族 `XfCoupled_SolveFault` 一致）。
    if (cfg->subIter < 1) {
        return XF_BAD_PARAM;     // 内迭代上限必须 ≥ 1（0 = 一次都不跑 ⇒ 非法）
    }
    if (!(cfg->relaxFactor >= 0.0 && cfg->relaxFactor <= 1.0)) {
        return XF_BAD_PARAM;     // 松弛因子取值域 0..1（NaN 亦被拒：比较恒假）
    }
    if (!(cfg->convResid >= 0.0)) {
        return XF_BAD_PARAM;     // 归一化残差判据必须 ≥ 0（NaN 亦被拒）
    }
    // 耦合方式：未登记的取值 ⇒ 明确拒绝（不猜 ⇒ 否则会静默按弱耦合跑）。
    if (cfg->kind != XF_CPL_SEQ_WEAK && cfg->kind != XF_CPL_STRONG &&
        cfg->kind != XF_CPL_EXPLICIT && cfg->kind != XF_CPL_SEMI_IMPLICIT) {
        return XF_BAD_PARAM;
    }
    XfSolverCtx* c = LayerCtxOf(ctx);
    if (c == nullptr) {
        return XF_BAD_PARAM;     // 层内上下文形状不符 ⇒ 判定/故障通道不可用
    }

    // ── 1. 调用子问题回调（**一次**；旧回调无子问题标识 ⇒ 子问题序列由回调承担）
    //   `out` 与 `fields` **同数组** ⇒ 就地更新（`Solver/Coupled.h` 的旧契约：
    //   出参场可与输入同一数组、就地更新）。
    const int32_t rc = solve(ctx, fields, fields);

    // ── 2. 白名单外的码 ⇒ **原样透传**（内核失败路径：不翻译、不改写、不写槽）
    if (rc != kBlockOk && !IsNumericFailure(rc)) {
        return static_cast<XfStatus>(rc);
    }

    // ── 3. 子问题数值失败 ⇒ **族层翻译**（裁定 106）⇒ 判定 + 故障 + 返 `XF_OK`
    //   ⚠ **MATH 段码在此被翻译掉** ⇒ 不从本入口外泄（编排层的白名单只认线代段
    //   码 ⇒ 原样外泄会与白名单口径不一致）。
    if (rc != kBlockOk) {
        // 族私有状态：**分析层**惰性创建（裁定 78 的 D2/D4）⇒ 块随分析 Arena
        //   释放 ⇒ **族只填槽、不分配、不释放**。
        XfCoupledFaultState* state = nullptr;
        const XfStatus es = EnsureState(c, &state);
        if (es != XF_OK) {
            return es;          // 存不下 ⇒ 不转发（不写槽、不降级 XF_OK）
        }
        StoreSummary(state, rc);
        // 写判定与结构化故障（父层自产；判定值固定为 CUTBACK ⇒ 本增量作废）
        const XfConvergeFault fault = MakeBlockFault(rc);
        const XfStatus rv = XfSolver_ReportVerdict(
            c, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);
        if (rv != XF_OK) {
            return rv;         // 写不出故障 ⇒ **绝不降级 XF_OK**（裁定 52⑤）
        }
        return XF_OK;          // 数值失败也是 XF_OK（判定与故障已写入 ctx）
    }

    // ── 4. 成功：写「已收敛」判定（**故障为空**）──────────────────────────────
    const XfStatus rv = XfSolver_ReportVerdict(
        c, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rv != XF_OK) {
        return rv;             // 判定写不进 ctx ⇒ 不得报成功
    }
    // 成功 ⇒ 摘要与故障槽**同源同刻** ⇒ 一并清掉（不出现第二份诊断事实源）
    ClearSummary(c);
    return XF_OK;
}

}  // extern "C"
