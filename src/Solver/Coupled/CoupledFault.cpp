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
 *
 *      ★★ **本入口真消费 `cfg` 的算法参数**（D-10 裁定 130 的
 *      `COUPLED-ALGO-ITERATION` 批次）：`subIter` = **弱耦合的内迭代上限**
 *      ⇒ 父层按「**子问题迭代求解**」跑耦合增量（**每轮每子问题各一次**）；
 *      `relaxFactor` = **场间松弛因子** ⇒ 每次场更新后就地欠松弛；
 *      `convResid` = **场间耦合收敛判据（归一化残差）** ⇒ 父层测**场的相对
 *      变化**并与判据比较 ⇒ **算法口径、公式与边界见下方 rev2**。
 *------------------------------------------------------------------------------
 *  依赖:   solver/coupledfault、solver/fault、solver/layerctx、core/field
 *  导出:   XfCoupled_SolveFault、XfCoupled_AskFaultReport
 *  不变量: 失败保持出参原值（`fields` 除外：可能半更新）；白名单外码原样透传；
 *          数值失败返 XF_OK 且判定为 XF_STEP_CUTBACK；报告槽内容与回调报告一致
 *  线程:   ctx-confined（回调同线程同步完成；无文件作用域可变状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 79 承载实现：耦合子问题的故障带出契约）
 *      2026-10-21  rev2  **算法参数落地**（D-10 裁定 130 的 `COUPLED-ALGO-ITERATION`
 *                        批次）：本入口**真消费** `XfCoupledConfig` 的三个算法参数 ⇒
 *                        兑现冻结头「求解一个耦合增量」的承诺 ⇒ `deadopts` 的三条
 *                        `XfCoupledConfig` 登记（契约缺口）随之**消零**。口径与公式：
 *                        ① **`subIter`**（`Solver/Coupled.h` 的字段承诺：「弱耦合的
 *                        内迭代上限（强耦合时忽略）」）⇒ 父层跑**最多 `subIter` 轮**，
 *                        **每轮把每个子问题按升序各调用一次回调**（⇒ 每轮每子问题
 *                        一次；强耦合 `XF_CPL_STRONG` 与显式耦合 `XF_CPL_EXPLICIT`
 *                        **只跑一轮**，即 `subIter` 被忽略）；② **`relaxFactor`**
 *                        （「场间松弛因子（0..1；1 = 不松弛）」）⇒ 每次场更新后
 *                        **就地欠松弛** `x ← (1−ω)·x_old + ω·x_new`（`ω` =
 *                        `relaxFactor`；公式同设计篇 `12_耦合与多物理场设计.md §9.1`
 *                        的 `x_{k+1} = (1−β)·x_k + β·x_corrected`）；③
 *                        **`convResid`**（「场间耦合收敛判据（归一化残差）」）⇒ 父层
 *                        测**场的相对变化** `‖x_new − x_old‖₂ / max(‖x_new‖₂,
 *                        ‖x_old‖₂, ε)`（设计篇 §9.3 的「位移相对变化 ‖δu‖/‖u‖」）
 *                        ⇒ **逐场取最大**（归约按下标升序串行 ⇒ 逐位可复现）⇒
 *                        `≤ convResid` ⇒ **场间耦合收敛** ⇒ 写「已收敛」判定；
 *                        **内迭代用尽仍未达判据** ⇒ **数值失败**（**不是状态码**）：
 *                        父层仍返 `XF_OK` + 写「本增量作废」判定 + 结构化故障
 *                        （类别 `XF_CONV_F_ITER_LIMIT` · 动作 `XF_ACT_REDUCE_STEP`
 *                        ⇒ 同规则表规则 17 的口径）⇒ **不收敛不许变成状态码**。
 *                        ⚠ **诚实边界（本入口的测量通道）**：残差与松弛作用在**场的
 *                        数据段**上（L0 通道 `XF/Core/Field.h`）⇒ ① 场**没有可读的
 *                        F64 数据段**（不透明句柄）⇒ 该场**不可测** ⇒ 父层**不编造**
 *                        残差、**不据此判不收敛**（判定由「各子问题自身已收敛」背书）；
 *                        ② 场的元素数**超过父层栈上快照容量** ⇒ 同样**不可测**
 *                        （父层求解路径零分配 ⇒ 暂存走栈上定长块 ⇒ **不静默截断**）。
 *                        ⚠ **本入口不消费的 `cfg` 字段（属其它子域 · 门禁只扫
 *                        `src/` ⇒ 本注即依据）**：`overset` / `oversetOn`（超叠
 *                        插值）、`cosiOn` / `cosi`（共仿真交换）、`linalgOpts`
 *                        （线代求解选项）—— 本入口**不做插值、不做共仿真交换、
 *                        不自选线代求解器** ⇒ 这五个字段在本入口**恒不消费**
 *                        （**不是契约缺口**：与 `deadopts` 的「门禁覆盖盲区」登记
 *                        同款 —— 门禁看不到散文）。
 *============================================================================*/
#include "XF/Solver/CoupledFault.h"

#include "SolverInternal.h"      // 层内私有头：族私有状态表（XF_FAMILY_COUPLED 槽）
#include "XF/Core/Field.h"       // L0 场数据段通道（ADR-0025）：只读视图 / 可写视图
#include "XF/Solver/Fault.h"     // XfSolver_ReportVerdict（写层内上下文的故障槽）
#include "XF/Solver/LayerCtx.h"  // XfSolverCtx（层内上下文：首字段是故障槽）

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 父层另备的出参场缓冲的容量上限（**定长 ⇒ 求解路径零分配、零分配失败模式**）
constexpr int32_t kCoupledMaxFields = 64;

/// 父层**栈上快照**的容量（double 个数）
///
/// ⚠ **为什么需要快照**：场间残差与欠松弛都要「旧迭代的值」，而回调**就地覆盖**
///   同一个场（`out` 与 `fields` 指向同一批场句柄）⇒ 旧值只能由父层暂存 ⇒
///   **定长 ⇒ 求解路径零分配**（与「场数上限 64」同款：父层栈上缓冲 ⇒ 超出
///   明确降级为「不可测」，**不静默截断**）。
constexpr int32_t kCoupledSnapMax = 4096;

/// 归一化残差的**分母地板**（避免 0/0；**不是**收敛容差）
constexpr double kCoupledResidFloor = 1e-300;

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

/// 清掉族私有状态槽里的**上一份回调报告**
///
/// ⚠ 何时清：**成功路径**（裁定 129 裁定⑤：成功 ⇒ 报告与故障槽同源同刻）与
///   **场间耦合未达判据**（本次**没有**回调报告 ⇒ 留着上一份会变成**过期的假
///   报告**）⇒ 两条路径共用。
void ClearReport(XfSolverCtx* c)
{
    XfCoupledFaultState* state = StateOf(c);
    if (state != nullptr) {
        state->hasReport = 0;
        std::memset(&state->report, 0, sizeof(state->report));
    }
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

/// 造「**场间耦合未达判据**」的结构化故障（**父层自产**：没有子问题报告可转发）
///
/// ⚠ **不臆断**：类别取 `XF_CONV_F_ITER_LIMIT`（内迭代用尽 · 无单一准则突出超标
///   ⇒ 规则表规则 17 的口径），动作取 `XF_ACT_REDUCE_STEP`（同规则 17 ⇒ 与
///   `XfSolver_NextAction` 的权威建议一致），残差与容差**如实复述**父层测到的量；
///   父层无知的量一律取「未知」的约定值。
XfConvergeFault MakeCouplingFault(double residRatio, double residTolerance,
                                   int32_t usedRounds, int32_t maxRounds)
{
    XfConvergeFault fault{};
    std::memset(&fault, 0, sizeof(fault));
    fault.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    fault.code = XF_CONV_F_ITER_LIMIT;
    fault.contactMode = XF_CMODE_NONE;       // 场间耦合与接触无关
    fault.action = XF_ACT_REDUCE_STEP;       // 规则 17：迭代耗尽 ⇒ 减小该步的初始增量
    fault.stepId = -1;
    fault.incId = -1;
    fault.tryNums = 0;
    fault.iterNums = usedRounds;             // 实跑轮数
    fault.maxIterNums = maxRounds;           // 轮数上限
    fault.cutbackCount = 0.0;
    fault.residRatio = residRatio;           // 末次轮测到的场间残差
    fault.residTolerance = residTolerance;   // 对应准则的容差（`convResid`）
    fault.incSize = 0.0;
    fault.dominantDofNums = 0;
    fault.elementMinJac = 0.0;
    fault.contactPairNums = 0;
    std::snprintf(fault.actionHint, sizeof(fault.actionHint),
                  "coupling residual %.3e > tol %.3e (%d/%d coupling rounds)",
                  residRatio, residTolerance, static_cast<int>(usedRounds),
                  static_cast<int>(maxRounds));
    return fault;
}

/// 取场的**只读数据视图**（L0 通道 · ADR-0025）；不可测 ⇒ false
///
/// ⚠ **不可测的三种情形**：句柄形态非法（NULL / 域 0 / 槽位 0）· 未绑定数据段
///   （`XF_STALE_HANDLE`）· 值类型不是 F64 ⇒ 三者都**不编造**数值 ⇒ 父层把该
///   场当作**不可测**（不参与残差测量、不做欠松弛）。
bool FieldView(XfField field, const double** data, int64_t* nums)
{
    const void* raw = nullptr;
    int64_t cnt = 0;
    XfValueKind kind = XF_VALUE_F64;
    if (XfField_View(field, &raw, &cnt, &kind) != XF_OK) {
        return false;
    }
    if (raw == nullptr || cnt <= 0 || kind != XF_VALUE_F64) {
        return false;
    }
    *data = static_cast<const double*>(raw);
    *nums = cnt;
    return true;
}

/// 取场的**可写数据视图**（L0 计算通道 · ADR-0026）；不可写 ⇒ false
bool FieldViewMut(XfField field, double** data, int64_t* nums)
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

/// 场间耦合残差（**归一化的场相对变化**）
///
/// @param[in] oldData 旧迭代的数据段（**父层栈上快照**）。
/// @param[in] newData 新迭代的数据段（回调就地写出的值）。
/// @param[in] nums    元素个数（两段等长）。
/// @return 归一化残差（非负、有限）。
///
/// ⚠ **公式**：`‖x_new − x_old‖₂ / max(‖x_new‖₂, ‖x_old‖₂, ε)` —— 设计篇
///   `12_耦合与多物理场设计.md §9.3` 的「位移相对变化 `‖δu‖/‖u‖`」。
/// ⚠ **分母取两者范数的较大者**：设计篇的分母是旧迭代的范数 ⇒ 首次迭代（从零场
///   起步）会撞上 0/0 ⇒ 此处取 `max` 稳健化（量纲与不变性不变，仍是相对量）。
/// ⚠ **归约顺序固定**：元素按下标升序串行累加 ⇒ 同一输入逐位相同。
double CouplingResidual(const double* oldData, const double* newData, int64_t nums)
{
    double diff2 = 0.0;
    double old2 = 0.0;
    double new2 = 0.0;
    for (int64_t k = 0; k < nums; ++k) {
        const double d = newData[k] - oldData[k];
        diff2 += d * d;
        old2 += oldData[k] * oldData[k];
        new2 += newData[k] * newData[k];
    }
    const double diff = std::sqrt(diff2);
    const double scale = std::sqrt(old2 > new2 ? old2 : new2);
    return diff / (scale > kCoupledResidFloor ? scale : kCoupledResidFloor);
}

/// 场间欠松弛（**就地**）：`x ← (1−ω)·x_old + ω·x_new`
///
/// ⚠ **公式与设计篇 §9.1 一致**（`β` 即 `ω` = `relaxFactor`：
///   `x_{k+1} = (1−β)·x_k + β·x_corrected`；`ω = 1` ⇒ 不松弛 ⇒ 本函数不调用）。
void ApplyRelaxation(double* data, const double* oldData, int64_t nums, double omega)
{
    for (int64_t k = 0; k < nums; ++k) {
        data[k] = (1.0 - omega) * oldData[k] + omega * data[k];
    }
}

}  // namespace

extern "C" {

XfStatus XfCoupled_SolveFault(void* ctx, const XfCoupledConfig* cfg,
                               XfCoupledBlockFn solve, XfField* fields)
{
    // ── 参数校验（**先于任何回调调用与任何场写入**）─────────────────────────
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

    // ★ **算法参数的真消费**（本批落地）：三个字段的取值域即契约（`Solver/Coupled.h`
    //   的字段承诺）⇒ 非法一律**在回调调用之前**拒绝（场数组未被触碰）。
    const int32_t subIter = cfg->subIter;
    if (subIter < 1) {
        return XF_BAD_PARAM;     // 内迭代上限必须 ≥ 1（0 = 一次都不跑 ⇒ 非法）
    }
    const double relaxFactor = cfg->relaxFactor;
    if (!(relaxFactor >= 0.0 && relaxFactor <= 1.0)) {
        return XF_BAD_PARAM;     // 松弛因子取值域 0..1（NaN 亦被拒：比较恒假）
    }
    const double convResid = cfg->convResid;
    if (!(convResid >= 0.0)) {
        return XF_BAD_PARAM;     // 归一化残差判据必须 ≥ 0（NaN 亦被拒）
    }
    // 耦合方式：`Coupled.h` 的承诺——`subIter` 是「**弱耦合**的内迭代上限
    // （**强耦合时忽略**）」⇒ 强耦合与显式耦合都**只跑一轮**；未登记的取值
    // ⇒ 明确拒绝（不猜 ⇒ 否则会静默按弱耦合跑）。
    int32_t maxRounds = subIter;
    if (cfg->kind == XF_CPL_STRONG || cfg->kind == XF_CPL_EXPLICIT) {
        maxRounds = 1;
    } else if (cfg->kind != XF_CPL_SEQ_WEAK && cfg->kind != XF_CPL_SEMI_IMPLICIT) {
        return XF_BAD_PARAM;
    }

    XfSolverCtx* c = LayerCtxOf(ctx);
    if (c == nullptr) {
        return XF_BAD_PARAM;     // 层内上下文形状不符 ⇒ 通道不可用
    }

    // ── 场间耦合求解（**子问题迭代求解**：最多 `maxRounds` 轮）──────────────
    XfField scratch[kCoupledMaxFields];    // 父层另备的出参场缓冲（**栈上定长**）
    XfCoupledFaultReport report;
    double snap[kCoupledSnapMax];          // 旧迭代快照（**栈上定长** ⇒ 零分配）

    int32_t usedRounds = 0;                // 实跑轮数
    double  lastResid = 0.0;               // 末次**测到**的场间残差
    bool    measured = false;               // 本次求解是否测到过场间残差
    bool    converged = false;              // 场间耦合是否达成判据

    for (int32_t round = 1; round <= maxRounds; ++round) {
        usedRounds = round;
        double roundResid = 0.0;
        bool   roundMeasured = false;

        for (int32_t id = 0; id < fieldNums; ++id) {
            // ① 旧迭代快照（**可测且放得下**时；否则该场本轮不可测）
            const double* oldData = nullptr;
            int64_t oldNums = 0;
            const bool trackable = FieldView(fields[id], &oldData, &oldNums) &&
                                   oldNums <= static_cast<int64_t>(kCoupledSnapMax);
            if (trackable) {
                std::memcpy(snap, oldData, sizeof(double) * static_cast<size_t>(oldNums));
            }

            // ② 出参缓冲**预置为当前场值** ⇒ 回调没写的槽保持原值（半更新也安全）
            std::memcpy(scratch, fields, sizeof(XfField) * static_cast<size_t>(fieldNums));
            // 报告每次调用前清零（回调不填的字段恒为 0 ⇒ 逐位可复现）
            std::memset(&report, 0, sizeof(report));

            const XfStatus st = solve(ctx, fields, scratch, id, &report);

            // ⚠ **不回滚**：回调留下的结果（含半更新）原样写回调用方的场数组
            std::memcpy(fields, scratch, sizeof(XfField) * static_cast<size_t>(fieldNums));

            if (st != XF_OK) {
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

            // ③ 场间残差与欠松弛（**只对可测的场**）
            if (!trackable) {
                continue;
            }
            const double* newData = nullptr;
            int64_t newNums = 0;
            if (!FieldView(fields[id], &newData, &newNums) || newNums != oldNums) {
                continue;       // 数据段形状在回调期间变了 ⇒ 本场不可测（不编造）
            }
            const double r = CouplingResidual(snap, newData, oldNums);
            if (!roundMeasured || r > roundResid) {
                roundResid = r;        // 逐场取最大（按下标升序 ⇒ 逐位可复现）
                roundMeasured = true;
            }
            if (relaxFactor < 1.0) {
                double* mut = nullptr;
                int64_t mutNums = 0;
                if (FieldViewMut(fields[id], &mut, &mutNums) && mutNums == oldNums) {
                    ApplyRelaxation(mut, snap, oldNums, relaxFactor);
                }
            }
        }

        if (roundMeasured) {
            measured = true;
            lastResid = roundResid;
        }
        // 场间耦合判据达成 ⇒ 本增量收敛（**提前退出**：不再跑剩余轮次）
        if (roundMeasured && roundResid <= convResid) {
            converged = true;
            break;
        }
    }

    // ── 场间耦合未达判据 ⇒ **数值失败**（**不是状态码**）────────────────────
    // ⚠ 只有**测到过**残差才敢判不收敛：测不到（场没有数据段）时父层**不编造**
    //   残差 ⇒ 判定由「各子问题自身已收敛」背书（**诚实边界**，见文件头 rev2）。
    if (!converged && measured) {
        const XfConvergeFault fault =
            MakeCouplingFault(lastResid, convResid, usedRounds, maxRounds);
        const XfStatus rv = XfSolver_ReportVerdict(
            c, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);
        if (rv != XF_OK) {
            return rv;         // 写不出故障 ⇒ **绝不降级 XF_OK**
        }
        // 本次**没有回调报告** ⇒ 清掉上一份（不留下过期的假报告）
        ClearReport(c);
        return XF_OK;          // 数值失败也是 XF_OK（判定与故障已写入 ctx）
    }

    // ── 全部子问题收敛 ⇒ 写「已收敛」判定（**并清掉上一份报告**）──────────
    const XfStatus rv = XfSolver_ReportVerdict(
        c, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rv != XF_OK) {
        return rv;
    }
    // 成功 ⇒ 报告与故障槽**同源同刻** ⇒ 一并清掉（不出现第二份诊断事实源）
    ClearReport(c);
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
