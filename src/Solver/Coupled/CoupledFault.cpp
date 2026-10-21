/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   CoupledFault.cpp
 *  模块:   solver（L8 求解） / coupledfault（耦合子问题的故障带出实现）
 *  职责:   实现 CoupledFault.h 的两个入口：带故障带出的耦合求解、回调报告的只读查询
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **数值失败不是状态码**：子问题不收敛是**合法的计算结果**
 *      （`Solver/Convergence.h`）⇒ 父层返 `XF_OK`，把判定（固定
 *      `XF_STEP_CUTBACK`）与结构化故障写进层内上下文的故障槽 ⇒ 宿主用
 *      `XfSolver_AskVerdict` 读判定与故障视图（`Solver/Fault.h`）。
 *
 *      **白名单只认两个码**：`XF_MATH_NO_CONVERGE`（数学段「算不动」）与
 *      `XF_LINALG_NO_CONVERGE`（线代段「迭代未达容差」）⇒ 其余任何码 ⇒
 *      **内核失败路径**：**原样透传**该码、不翻译、不改写、**不写槽** ⇒ 不猜。
 *
 *      **父层只转发**：故障类别与建议动作由**生产方（子问题）**给 ⇒ 父层
 *      **不臆断**（报告里没有的量一律取「未知」的约定值，不编造）。
 *
 *      **失败后场不可信**：回调中途失败 ⇒ 场数组**半更新** ⇒ 整族重解 ⇒ 本
 *      实现**不回滚**：回调留下的半更新状态原样留在调用方的场数组里。
 *
 *      **别名禁令结构上成立**：父层传给回调的 `out` 是父层**在栈上另备**的
 *      缓冲 ⇒ 与 `fields` **不可能是同一数组** ⇒ 回调拿到的 `fields` 的
 *      `const` 承诺不会被自己的出参破坏（旧入口允许就地更新，新路径不允许）。
 *
 *      **同线程同步**：回调在父层入口的调用栈内完成 ⇒ 故障到达顺序确定 ⇒
 *      保住「同一输入逐位可复现」（本文件无文件作用域可变状态、无 RNG、无
 *      时间戳、无指针入报告）。
 *------------------------------------------------------------------------------
 *  依赖:   solver/coupledfault、solver/fault、solver/layerctx、core/mem
 *  导出:   XfCoupled_SolveFault、XfCoupled_AskFaultReport
 *  不变量: 失败保持出参原值（`fields` 除外：可能半更新）；白名单外码原样透传；
 *          数值失败返 XF_OK 且判定为 XF_STEP_CUTBACK；报告槽内容与回调报告一致
 *  线程:   ctx-confined（回调同线程同步完成；无文件作用域可变状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 79 承载实现：耦合子问题的故障带出契约）
 *============================================================================*/
#include "XF/Solver/CoupledFault.h"

#include "SolverInternal.h"     // 层内私有头：族私有状态表（XF_FAMILY_COUPLED 槽）
#include "XF/Solver/Fault.h"   // XfSolver_ReportVerdict（写层内上下文的故障槽）
#include "XF/Solver/LayerCtx.h"// XfSolverCtx（层内上下文：首字段是故障槽）

#include <cstdint>
#include <cstring>

namespace {

/// 父层另备的出参场缓冲的容量上限（**定长 ⇒ 求解路径零分配、零分配失败模式**）
constexpr int32_t kCoupledMaxFields = 64;

/// 取层内上下文（**首字段约定**：故障槽在偏移 0；形状不符即空）
///
/// ⚠ `ctx` 必须是 `XfSolverCtx`（`Solver/LayerCtx.h` 的层内上下文唯一公共
///   类型）：本族私有状态挂在它的**族状态挂载点**上 ⇒ 只认这一种形状。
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
/// ⚠ **为什么不再自挂块**（裁定 129 裁定② 的两条真缺陷）：自挂 `XfMem_Alloc` 块到
///   `ctx->familyState` ⇒ ① **与族状态表争用挂载点**（表由分析层挂 ⇒ 先到者冲掉
///   另一方 ⇒ **整族不可用**）② 块**永不释放**（**泄漏**）⇒ ⇒ 改走族槽：分配点
///   唯一在分析层（从**分析自己的 Arena** 分配 ⇒ 随分析销毁释放）⇒ **两条同时消除**。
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

/// 取（或新建）本族私有状态（**族私有状态表的 `XF_FAMILY_COUPLED` 槽**）
///
/// ⚠ **分配点唯一在分析层**（裁定 78 的 D2/D6）⇒ 本族**不分配、不释放** ⇒ 块随
///   分析 Arena 释放 ⇒ **无泄漏**；且**不占用** `ctx->familyState`（那是族状态表的
///   挂载点）⇒ **无争用**。
/// ⚠ **ctx 不是分析层内上下文** ⇒ 通道不可用 ⇒ `XF_BAD_PARAM`（**不**覆盖任何槽）。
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

/// 把回调报告**映**成结构化故障（**父层只转发：不臆断**）
///
/// ⚠ 报告里没有的量一律取「未知」的约定值（`stepId`/`incId` = −1、
///   `cutbackCount`/`incSize` = 0、`dominantDofNums` = 0、`contactPairNums` = 0）
///   ⇒ **不编造**父层无从得知的量。
XfConvergeFault MapToFault(const XfCoupledFaultReport& report)
{
    XfConvergeFault fault{};
    std::memset(&fault, 0, sizeof(fault));   // 归零 ⇒ 填充字节可比（逐位可复现）
    fault.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    fault.code = report.code;                // ① 类别：生产方给
    fault.contactMode = XF_CMODE_NONE;       // ② 报告不含接触模式 ⇒ 与接触无关
    fault.action = report.action;            // ③ 建议动作：生产方的现场自判值
    fault.stepId = -1;                       // 父层不知步序号 ⇒ 与步无关
    fault.incId = -1;                        // 父层不知增量号
    fault.tryNums = 0;                       // 父层不知本增量内的尝试次数
    fault.iterNums = report.iterNums;
    fault.maxIterNums = report.maxIterNums;
    fault.cutbackCount = 0.0;                // 连续切割次数由宿主掌握
    fault.residRatio = report.residRatio;
    fault.residTolerance = report.residTolerance;
    fault.incSize = 0.0;                     // 父层不知增量大小
    fault.dominantDofNums = 0;               // 报告不含主导自由度
    fault.elementMinJac = 0.0;               // 父层无全模型信息
    fault.contactPairNums = 0;               // 报告不含活动接触对数
    std::memcpy(fault.actionHint, report.actionHint, sizeof(fault.actionHint));
    return fault;
}

}  // namespace

extern "C" {

XfStatus XfCoupled_SolveFault(void* ctx, const XfCoupledConfig* cfg,
                               XfCoupledBlockFn solve, XfField* fields)
{
    // ── 参数校验（**先于任何回调调用与任何场写入**）─────────────────────
    if (ctx == nullptr || cfg == nullptr || solve == nullptr || fields == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfCoupledConfig))) {
        return XF_BAD_PARAM;
    }
    const int32_t fieldNums = cfg->fieldNums;
    if (fieldNums < 1 || fieldNums > kCoupledMaxFields) {
        return XF_BAD_PARAM;     // 场数与父层能承载的场数组长度不符
    }
    XfSolverCtx* c = LayerCtxOf(ctx);
    if (c == nullptr) {
        return XF_BAD_PARAM;     // 层内上下文形状不符 ⇒ 通道不可用
    }

    // ── 逐子问题求解（**同步、同线程**：回调在本栈内完成并返回）────────
    XfField scratch[kCoupledMaxFields];
    XfCoupledFaultReport report;

    for (int32_t id = 0; id < fieldNums; ++id) {
        // 出参缓冲**预置为当前场值** ⇒ 回调没写的槽保持原值（半更新也安全）
        std::memcpy(scratch, fields, sizeof(XfField) * static_cast<size_t>(fieldNums));
        // 报告每次调用前清零（回调不填的字段恒为 0 ⇒ 逐位可复现）
        std::memset(&report, 0, sizeof(report));

        const XfStatus st = solve(ctx, fields, scratch, id, &report);

        // ⚠ **不回滚**：回调留下的结果（含半更新）原样写回调用方的场数组
        std::memcpy(fields, scratch, sizeof(XfField) * static_cast<size_t>(fieldNums));

        if (st == XF_OK) {
            continue;
        }
        // 白名单外 ⇒ **原样透传**（不翻译、不改写、**不写槽**）
        if (st != XF_MATH_NO_CONVERGE && st != XF_LINALG_NO_CONVERGE) {
            return st;
        }
        // 白名单码 ⇒ **数值失败**（合法的计算结果，不是内核失败）
        // 报告不可用（尺寸不符 / 未填）⇒ 父层**不转发** ⇒ XF_INVALID_DATA
        if (report.structSize != static_cast<int32_t>(sizeof(XfCoupledFaultReport))) {
            return XF_INVALID_DATA;
        }
        // 类别缺失 ⇒ 写不出有判别力的故障 ⇒ **绝不降级 XF_OK**（裁定 52⑤）
        // ⚠ **裁定 129 的码义订正**：冻结头承诺「回调返回白名单码但**报告不可用**
        //   ⇒ `XF_INVALID_DATA`」⇒ **类别缺失**也是「报告不可用」的一种 ⇒ 与
        //   「尺寸不符」**同码**（`XF_INVALID_DATA` = 提供的数据无效）⇒ **不是**
        //   `XF_BAD_PARAM`（那是**参数本身非法**，指调用方自己的参数 ⇒ 而这里
        //   是**回调交来的报告**无效，父层没有过错）。
        if (report.code == XF_CONV_F_NONE) {
            return XF_INVALID_DATA;
        }
        // 存报告（**故障带出的唯一读出口**：`XfCoupled_AskFaultReport`）
        XfCoupledFaultState* state = nullptr;
        const XfStatus es = EnsureState(c, &state);
        if (es != XF_OK) {
            return es;          // 存不下 ⇒ 不转发（不写槽）
        }
        state->report = report;                  // 其余字段**原样转发**
        state->report.status = st;               // 回调返回的**确切码**（不翻译）
        state->report.subProblemId = id;         // 本次报告来自哪个子问题
        state->hasReport = 1;

        // 写判定与结构化故障（父层只转发；判定值固定为 CUTBACK）
        const XfConvergeFault fault = MapToFault(state->report);
        const XfStatus rv = XfSolver_ReportVerdict(
            c, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);
        if (rv != XF_OK) {
            return rv;         // 写不出故障 ⇒ **绝不降级 XF_OK**
        }
        return XF_OK;          // 数值失败也是 XF_OK（判定与故障已写入 ctx）
    }

    // ── 全部子问题收敛 ⇒ 写「已收敛」判定（**并清掉上一份报告**）───────
    const XfStatus rv = XfSolver_ReportVerdict(
        c, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rv != XF_OK) {
        return rv;
    }
    XfCoupledFaultState* state = StateOf(c);
    if (state != nullptr) {
        // 成功 ⇒ 报告与故障槽**同源同刻** ⇒ 一并清掉（不出现第二份诊断事实源）
        state->hasReport = 0;
        std::memset(&state->report, 0, sizeof(state->report));
    }
    return XF_OK;
}

XfStatus XfCoupled_AskFaultReport(void* ctx, XfCoupledFaultReport* out)
{
    if (ctx == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    XfSolverCtx* c = LayerCtxOf(ctx);
    if (c == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfCoupledFaultState* state = StateOf(c);
    if (state == nullptr || state->hasReport == 0) {
        return XF_NOT_IMPLEMENTED;   // MILD（**不是**失败）；**不写 out**
    }
    *out = state->report;            // 定长拷贝（零分配）
    out->structSize = static_cast<int32_t>(sizeof(XfCoupledFaultReport));
    return XF_OK;
}

}  // extern "C"
