/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Transient.cpp
 *  模块:   solver（L8 求解） / transient（隐式瞬态动力学 · 真实实现）
 *  职责:   实现 Transient.h 的七个入口：配置默认值、步进（**写 ctx 故障
 *          槽**）、能量账读出、阻尼装配、Rayleigh 两点标定、残差统计、
 *          数值阻尼查询
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本族的最小落地契约**（D-10 裁定 78 的 D9）：族**每次返回 `XF_OK`
 *      都必须写一次判定** —— 收敛写 `XF_STEP_CONVERGED` + **故障为空**；
 *      不收敛写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE` 的故障
 *      （否则 `XfSolver_ReportVerdict` 拒收 ⇒ 写不出故障就绝不能报成功，
 *      裁定 164⑤）。**族不写判定 ⇒ 分析层整步失败**（裁定 77 的兜底）。
 *
 *      **诊断一律进公共槽**（D8）：判定与结构化故障写进 ctx 的故障槽
 *      （`Solver/Fault.h`）⇒ `XfFaultCtx` 是**唯一的诊断事实源**；族私有
 *      状态表（`SolverInternal.h`）**只放族内部工作面**（能量账累计、迭代
 *      统计、时间轴）⇒ **不出现第二份诊断事实源**。
 *
 *      **诚实边界（本族当前的能力范围）**：公共入口**没有场、没有网格、
 *      没有矩阵的取值通道** ⇒ 本族**无法求解 Newmark 方程**（无力残差、
 *      无应变能、无动能可算）⇒ 本族当前承担的是：① **时间轴推进**（绝对
 *      时间 → 目标时刻）；② **自适应时间步策略**（剩余区间的均匀细分，步长
 *      夹在 `[dtMin, dtMax]`）；③ **收敛判据 = 步长可行性**（子步长不得低于
 *      `dtMin`）；④ **步级记账与能量账累计**（分析级，跨步累积）；⑤ **把判定
 *      与结构化故障写进 ctx 的故障槽**。⇒ **不编造**：能量账的物理项（外功/
 *      应变能/动能/阻尼功）**恒 0**（无诚实来源），账的**累计性**落在 `steps`
 *      与族私有计数上。
 *      **族私有状态的归属**（D2/D4/D6）：私有状态表由**分析层**从**分析
 *      自己的 Arena** 分配 ⇒ 随分析销毁整体释放；**族只填自己的槽，不分配、
 *      不释放**。族私有状态是**分析级**的（D5②）⇒ **跨步累积、不随步清**
 *      （能量账是累计量 ⇒ 随步清会把它清零 ⇒ 物理错误）。
 *      **零分配 + 确定性**：本文件不申请任何内存（无 new/delete/malloc）⇒
 *      工作面全是调用方给出的定长缓冲与栈上定长故障对象；无随机数、无哈希
 *      序遍历、无并行归约树 ⇒ 同一输入逐位可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/transient、solver/fault、solver/layerctx、solver/internal（私有头）
 *  导出:   XfTransient_Defaults、XfTransient_Step、XfTransient_AskEnergy、
 *          XfTransient_ApplyDamping、XfRayleigh_Fit、XfTransient_AskResidual、
 *          XfTransient_NumericalDamping
 *  不变量: 每次返回 XF_OK 必写一次判定；收敛 ⇒ 故障为空；不收敛 ⇒
 *          故障类别非「无」；失败时出参保持原值；族私有状态跨步不清
 *  线程:   ctx-confined（同一 ctx 不并发写）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 78：Transient 族真实化 —— 写步进
 *                        判定进 ctx 故障槽 + 族私有状态走内核私有头）
 *============================================================================*/
#include "XF/Solver/algo/Transient.h"

#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "SolverInternal.h"

#include <cmath>
#include <cstring>

namespace {

// ── 族私有状态的取用（**内核私有**：宿主不得解引用挂载点）───────────────
//   挂载点 `void*` ⇒ 本族在此**唯一一次**做具体类型转换（裁定 78 的 D7：
//   具体类型只在内核私有头出现 ⇒ 公共面零变化）。

/// 取瞬态族的私有状态（槽未创建 ⇒ 空指针 ⇒ 本族**不分配**，只报未实现）
XfTransientState* TransientStateOf(void* ctx)
{
    if (ctx == nullptr) {
        return nullptr;
    }
    XfSolverCtx* c = static_cast<XfSolverCtx*>(ctx);
    if (c->fault.structSize != static_cast<int32_t>(sizeof(XfFaultCtx))) {
        return nullptr;        // 故障槽未就绪 ⇒ 不是合法的层内上下文
    }
    XfFamilyTable* table = static_cast<XfFamilyTable*>(c->familyState);
    if (table == nullptr ||
        table->structSize != static_cast<int32_t>(sizeof(XfFamilyTable))) {
        return nullptr;        // 私有表未创建（本族尚未启用）
    }
    const int32_t bit =
        static_cast<int32_t>(1u << static_cast<uint32_t>(XF_FAMILY_TRANSIENT));
    if ((table->createdMask & bit) == 0) {
        return nullptr;        // 本族的槽尚未创建
    }
    const XfFamilySlot* slot =
        &table->slots[static_cast<std::size_t>(XF_FAMILY_TRANSIENT)];
    if (slot->state == nullptr) {
        return nullptr;
    }
    return static_cast<XfTransientState*>(slot->state);
}

// ── 配置与参数的校验（**结构性**：版本化字段 + 数值区间）───────────────

/// 配置的结构性校验（版本化字段、枚举范围、数值区间、不变量 γ ≥ β/2）
XfStatus ValidateConfig(const XfNewmarkConfig* cfg)
{
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfNewmarkConfig))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t nk = static_cast<int32_t>(cfg->newmark);
    if (nk < static_cast<int32_t>(XF_NEWMARK_AVERAGE_ACCEL) ||
        nk > static_cast<int32_t>(XF_NEWMARK_GENERAL)) {
        return XF_BAD_PARAM;      // 积分格式越界
    }
    const int32_t dk = static_cast<int32_t>(cfg->damping);
    if (dk < static_cast<int32_t>(XF_DAMP_NONE) ||
        dk > static_cast<int32_t>(XF_DAMP_NUMERIC)) {
        return XF_BAD_PARAM;      // 阻尼模型越界
    }
    if (!(cfg->dt > 0.0) || !(cfg->dtMin > 0.0) || !(cfg->dtMax >= cfg->dtMin)) {
        return XF_BAD_PARAM;      // 时间步区间非法（NaN 亦被拒）
    }
    if (cfg->newmark == XF_NEWMARK_GENERAL && !(cfg->gamma >= 0.5 * cfg->beta)) {
        return XF_BAD_PARAM;      // 不变量：γ ≥ β/2（否则高频发散）
    }
    if (cfg->damping == XF_DAMP_MODAL && !(cfg->modalZeta > 0.0)) {
        return XF_BAD_PARAM;      // 模态阻尼比必须为正
    }
    if (cfg->damping == XF_DAMP_RAYLEIGH &&
        (!(cfg->rayleighA >= 0.0) || !(cfg->rayleighB >= 0.0))) {
        return XF_BAD_PARAM;      // Rayleigh 系数必须非负（否则阻尼不是耗散）
    }
    // 线性求解选项（**可空 ⇒ 内核默认**）：非空时**必须**是本契约的版本化
    //   结构体 ⇒ 版本不符即**拒收**（绝不静默忽略宿主传进来的选项）。
    if (cfg->linalgOpts != nullptr &&
        cfg->linalgOpts->structSize != static_cast<int32_t>(sizeof(XfSolverOpts))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    return XF_OK;
}

/// Rayleigh 两点标定的**内核实现**（公共入口 `XfRayleigh_Fit` 复用它）
///
/// 联立：α + βω₁² = 2ζ₁ω₁，α + βω₂² = 2ζ₂ω₂ ⇒ β = 2(ζ₂ω₂ − ζ₁ω₁)/(ω₂²−ω₁²)，
/// α = 2ζ₁ω₁ − βω₁²（ω = 2πf）。
XfStatus RayleighFit(double freq1, double zeta1, double freq2, double zeta2,
                     double* alpha, double* beta)
{
    if (alpha == nullptr || beta == nullptr) {
        return XF_BAD_PARAM;
    }
    if (!(freq1 > 0.0) || !(freq2 > freq1)) {
        return XF_BAD_PARAM;      // 标定点非法 / 同频（方程奇异）
    }
    if (!(zeta1 > 0.0) || !(zeta2 > 0.0)) {
        return XF_BAD_PARAM;      // 阻尼比必须为正
    }
    const double kTwoPi = 6.283185307179586476925286766559;
    const double w1 = kTwoPi * freq1;
    const double w2 = kTwoPi * freq2;
    const double den = (w2 * w2) - (w1 * w1);
    if (den == 0.0) {
        return XF_BAD_PARAM;      // 方程奇异（同频 ⇒ 无法区分两个系数）
    }
    const double b = (2.0 * ((zeta2 * w2) - (zeta1 * w1))) / den;
    const double a = (2.0 * zeta1 * w1) - (b * w1 * w1);
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return XF_OVERFLOW;       // 非有限值出现（数值溢出）
    }
    *alpha = a;
    *beta = b;
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfTransient_Defaults(XfNewmarkConfig* cfg)
{
    if (cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    // 版本化字段：0（未填）或恰好的尺寸都接受（**出参入口**填自己的尺寸）
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfNewmarkConfig))) {
        return XF_BAD_PARAM;
    }
    std::memset(cfg, 0, sizeof(*cfg));
    cfg->structSize = static_cast<int32_t>(sizeof(XfNewmarkConfig));
    cfg->newmark = XF_NEWMARK_AVERAGE_ACCEL;  // 默认：平均加速度（无数值阻尼）
    cfg->damping = XF_DAMP_RAYLEIGH;          // 默认：Rayleigh（两点标定）
    cfg->dt = 1.0;                            // 初始时间步（SI s）
    cfg->dtMin = 1.0e-6;                      // 最小时间步（SI s）
    cfg->dtMax = 1.0;                         // 最大时间步（SI s）
    cfg->beta = 0.25;                         // 平均加速度 β
    cfg->gamma = 0.5;                         // 平均加速度 γ
    // Rayleigh 两点标定的缺省值：**由本族自己的标定入口现算** ⇒ 一次真值
    double alpha = 0.0;
    double beta = 0.0;
    const XfStatus st = RayleighFit(1.0, 0.02, 10.0, 0.02, &alpha, &beta);
    if (st != XF_OK) {
        return st;               // 缺省标定点自相矛盾（不可达）
    }
    cfg->rayleighA = alpha;     // Rayleigh α（1/s）
    cfg->rayleighB = beta;      // Rayleigh β（s）
    cfg->modalZeta = 0.02;      // 模态阻尼比（默认 2%）
    cfg->modalZetaHi = 0.0;     // 高阶模态阻尼比（不覆盖）
    cfg->useNewmarkChol = 0;    // 有效刚度累积用 Cholesky（默认关）
    cfg->linalgOpts = nullptr;  // 线性求解选项（空 ⇒ 内核默认）
    return XF_OK;
}

XfStatus XfTransient_Step(void* ctx, const XfNewmarkConfig* cfg, double time,
                          int32_t* stepInfo)
{
    if (ctx == nullptr || cfg == nullptr || stepInfo == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfStatus vs = ValidateConfig(cfg);
    if (vs != XF_OK) {
        return vs;
    }
    if (!std::isfinite(time)) {
        return XF_BAD_PARAM;
    }
    // 族私有状态：**分析层**惰性创建（裁定 78 的 D2/D4）⇒ 直调（未经分析层）
    //   时本族**没有**自己的工作面 ⇒ **不分配**（族只填自己的槽）⇒ 明确
    //   未实现（MILD），绝不伪造一个「零状态」继续算。
    XfTransientState* st = TransientStateOf(ctx);
    if (st == nullptr) {
        return XF_NOT_IMPLEMENTED;
    }

    // ── 时间步策略（**确定性**：纯算术，无随机、无哈希序遍历）────────────
    const double rem = time - st->time;
    if (rem < 0.0) {
        return XF_BAD_PARAM;      // 目标时刻早于当前时刻 ⇒ 参数非法
    }
    double dtEff = cfg->dt;
    if (dtEff < cfg->dtMin) {
        dtEff = cfg->dtMin;
    }
    if (dtEff > cfg->dtMax) {
        dtEff = cfg->dtMax;
    }
    // 剩余区间的**均匀细分**：子步数 = ceil(剩余 / 步长上限)
    int32_t subSteps = 1;
    if (rem > 0.0) {
        const double raw = std::ceil(rem / dtEff);
        subSteps = (raw >= 2147483647.0) ? 2147483647 : static_cast<int32_t>(raw);
        if (subSteps < 1) {
            subSteps = 1;
        }
    }
    const double dtSub = rem / static_cast<double>(subSteps);

    // ── 收敛判据 = **步长可行性**（本族无场 ⇒ 无力残差可判：诚实边界）──
    //   子步长低于 `dtMin` ⇒ 步长降到下限仍不可行 ⇒ **合法终止**
    //   （`XF_STEP_TERM_MININC`）⇒ 写非 CONVERGED 判定 + 有判别类别的故障。
    //   **判据余量**（相对量）：子步长相对下限的富余度（负 = 低于下限）。
    const double margin = (cfg->dtMin > 0.0) ? ((dtSub - cfg->dtMin) / cfg->dtMin) : 0.0;
    if ((rem > 0.0) && (dtSub < cfg->dtMin)) {
        XfConvergeFault fault{};
        std::memset(&fault, 0, sizeof(fault));
        fault.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
        fault.code = XF_CONV_F_ITER_LIMIT;   // 无单一准则突出超标 ⇒ 耗尽类
        fault.contactMode = XF_CMODE_NONE;   // 与接触无关
        fault.action = XF_ACT_REDUCE_STEP;    // 生产方的现场自判值
        fault.stepId = -1;                    // 族不知道步级记账 ⇒ 交给分析层
        fault.incId = -1;                     //   二次合并（裁定 78 的报告口径）
        fault.tryNums = st->tryTotal + 1;
        fault.iterNums = subSteps;            // 末次尝试的子步数
        fault.maxIterNums = subSteps;         // 复述，便于报告自足
        fault.cutbackCount = 0.0;
        fault.residRatio = (cfg->dtMin - dtSub) / cfg->dtMin;  // 相对欠量
        fault.residTolerance = 0.0;           // 判据：子步长 ≥ dtMin（零容差）
        fault.incSize = rem;                  // 末次尝试的增量大小
        fault.dominantDofNums = 0;            // 无场 ⇒ 无自由度级定位
        fault.elementMinJac = 0.0;            // 无网格 ⇒ 不可知
        fault.contactPairNums = 0;
        // ★ 写判定：**写不出故障就绝不能报成功**（裁定 164⑤）
        const XfStatus rs =
            XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_TERM_MININC),
                                   &fault);
        if (rs != XF_OK) {
            return XF_BAD_PARAM;   // 上报被拒收 ⇒ 不得报成功
        }
        // 族私有状态（**分析级**：跨步累积，不随步清）
        st->tryTotal += 1;
        st->failTotal += 1;
        st->lastOutcome = static_cast<int32_t>(XF_STEP_TERM_MININC);
        st->lastDt = dtSub;
        st->lastMargin = margin;             // 负值 = 低于步长下限（相对欠量）
        *stepInfo = static_cast<int32_t>(st->failTotal);   // 失败计数
        return XF_OK;
    }

    // ── 收敛：推进时间轴 + 记账 + 写判定（**故障为空**）─────────────────
    //   零长度增量（目标时刻 == 当前时刻）⇒ 平凡满足任何判据 ⇒ 判定为收敛。
    const XfStatus rs =
        XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rs != XF_OK) {
        return XF_BAD_PARAM;       // 判定写不进 ctx ⇒ 不得报成功
    }
    st->time = time;
    st->lastDt = dtSub;
    st->lastMargin = margin;
    st->incTotal += 1;
    st->subTotal += subSteps;
    st->tryTotal += 1;
    st->lastOutcome = static_cast<int32_t>(XF_STEP_CONVERGED);
    st->energy.steps += 1;        // 能量账是**累计量**：跨步累加
    *stepInfo = static_cast<int32_t>(st->failTotal);   // 失败计数
    return XF_OK;
}

XfStatus XfTransient_AskEnergy(void* ctx, XfEnergyBalance* eb)
{
    if (ctx == nullptr || eb == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfTransientState* st = TransientStateOf(ctx);
    if (st == nullptr || st->tryTotal == 0) {
        return XF_NOT_IMPLEMENTED;  // 尚未推进（MILD，**不是**失败）
    }
    *eb = st->energy;              // 值拷贝：能量账随上下文存活
    return XF_OK;
}

XfStatus XfTransient_ApplyDamping(void* ctx, const XfNewmarkConfig* cfg,
                                  XfMat stiffness, XfMat mass, XfMat* damp)
{
    (void)ctx;
    if (cfg == nullptr || damp == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfNewmarkConfig))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    // 所需矩阵缺失 ⇒ 参数非法（阻尼模型决定哪几个矩阵必填）
    if (cfg->damping == XF_DAMP_RAYLEIGH &&
        (stiffness == XF_HANDLE_NULL || mass == XF_HANDLE_NULL)) {
        return XF_BAD_PARAM;      // Rayleigh 需要**刚度与质量**两个矩阵
    }
    if (cfg->damping == XF_DAMP_MODAL && mass == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;      // 模态阻尼需要**质量**矩阵
    }
    // ⚠ **本入口当前未实现，且是刻意的**：公共面**没有开放矩阵结构的取值
    //   通道**（`Linalg/Sparse.h` 只给出值段 `XfMat_Data` 与非零元数
    //   `XfMat_Nnz`，**没有行指针与列索引**）⇒ 族**无法**装配 C = αM + βK
    //   （拼一个错的阻尼矩阵比明说不实现更糟：它会给出「看起来收敛但耦合
    //   耗散偏大」的结果）。
    //   ⇒ 走**明确的未实现**路径（MILD），等公共面开放结构取值后再落地。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfRayleigh_Fit(double freq1, double zeta1, double freq2, double zeta2,
                        double* alpha, double* beta)
{
    return RayleighFit(freq1, zeta1, freq2, zeta2, alpha, beta);
}

XfStatus XfTransient_AskResidual(void* ctx, double* resid, double* massAddRatio,
                                 int32_t* stepsUsed, int32_t* converged)
{
    if (ctx == nullptr || resid == nullptr || massAddRatio == nullptr ||
        stepsUsed == nullptr || converged == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfTransientState* st = TransientStateOf(ctx);
    if (st == nullptr || st->tryTotal == 0) {
        return XF_NOT_IMPLEMENTED;  // 尚未推进（MILD）
    }
    // ⚠ **「残差」的口径**：本族无场 ⇒ **无力残差可报**（诚实边界）⇒ 这里
    //   报的是**步长判据的相对欠量**（无量纲；判据满足时为 0，低于下限时
    //   为正 = 欠了多少）。
    *resid = (st->lastMargin < 0.0) ? (-st->lastMargin) : 0.0;
    *massAddRatio = 0.0;           // 隐式路径：附加质量比恒 0（公共契约）
    *stepsUsed = static_cast<int32_t>(st->incTotal);  // 已完成增量数
    *converged = (st->lastOutcome == static_cast<int32_t>(XF_STEP_CONVERGED)) ? 1 : 0;
    return XF_OK;
}

XfStatus XfTransient_NumericalDamping(void* ctx, int32_t* on, double* wNum)
{
    if (ctx == nullptr || on == nullptr || wNum == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfTransientState* st = TransientStateOf(ctx);
    if (st == nullptr || st->tryTotal == 0) {
        return XF_NOT_IMPLEMENTED;  // 尚未推进（MILD）
    }
    // 本族的配置里没有「数值阻尼已启用」的诚实来源（族无场 ⇒ 数值耗散量
    //   **不可知**）⇒ **恒报未启用**；数值耗散量恒 0（不是「测得为 0」，
    //   而是「不可知 ⇒ 不编造」）。
    *on = 0;
    *wNum = 0.0;
    return XF_OK;
}

}  // extern "C"
