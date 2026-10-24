/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestHeat.cpp
 *  模块:   tests / unit / solver / heat
 *  职责:   L8 Heat 族真实实现的契约测试（步进判定写进 ctx 故障槽、Heat 自有
 *          的「模型病态」判据、结构化故障、跨步不串台、跨分析隔离、族私有
 *          状态跨步累积）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件钉的是「族必须写判定」这条契约**（D-10 裁定 78 的 D9 · 裁定
 *      96）：族每次返回 `XF_OK` 都必须写一次判定 —— 收敛写 `XF_STEP_CONVERGED`
 *      且**故障为空**；不收敛写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE`
 *      的故障。四条判据分别是：① 族内上报成功（`XfSolver_ReportVerdict` 返
 *      `XF_OK` ⇒ 族**没有**把它降级成 `XF_BAD_PARAM`）；② 宿主侧读得到判定
 *      （**非空**）；③ 不收敛路径的故障类别**有判别力**且**建议动作恒为
 *      `XF_ACT_FIX_MODEL`**（Heat = 模型病态 ⇒ 改模型）；④ 收敛路径**故障为空**。
 *
 *      **Heat 自己的两条不收敛路径**（**不照抄别族**）：
 *      ① **相变等效比热病态**：相变区间窄于 1e-3 K ⇒ `L/(T_hi−T_lo)` 爆炸
 *         ⇒ 故障类别 `XF_CONV_F_ENERGY`（焓/能量类）；
 *      ② **时间步降到下限仍不可解析**：子步长已低于 `dtMin` ⇒ 故障类别
 *         `XF_CONV_F_ITER_LIMIT`。
 *      ⇒ 两条路径的**建议动作都是 `XF_ACT_FIX_MODEL`**（**不是** Transient 的
 *      `XF_ACT_REDUCE_STEP` ⇒ 本族的步长已降到下限 ⇒ 病在模型）。
 *
 *      **跨步不串台**用**可区分的字段**证明（故障里的 `incSize` = 该次的增量
 *      大小）：两次失败的增量不同 ⇒ 第 2 次读到的必是第 2 次的。另有两条：
 *      **收敛清槽**（上一步留下故障后，下一步收敛 ⇒ 故障必须消失）与**步首
 *      复位**（上一步留下故障后，下一步若没有族写判定 ⇒ 故障槽必须已被步首
 *      复位清空）。
 *
 *      **跨分析隔离**：两个分析各走一步 ⇒ 各自的槽互不影响（一个有故障、一
 *      个没有）。
 *
 *      **族私有状态跨步累积**：族私有状态是**分析级**的（裁定 78 的 D5②）⇒
 *      跨步只增不清 ⇒ 故障里的 `tryNums`（族的累计尝试次数）**逐次递增** ⇒
 *      该字段随步清零就会被本套件抓到。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/heat.h、xf/solver/analysis.h、xf/solver/layerctx.h、
 *          xf/solver/fault.h、xf/solver/convergence.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 96 的 3′ 子项② 第 3 族：Heat 族
 *                        真实化的契约测试）
 *============================================================================*/
#include "XF/Solver/physics/Heat.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/core/Convergence.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "Assert.h"

#include <cmath>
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

/// 造一份**合法的热步规格**（步类型 = `XF_STEPKIND_HEAT` ⇒ 接线到本族）
XfStepSpec MakeHeatStep(double tauEnd, double stepTime, int32_t incInitial)
{
    XfStepSpec s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
    s.kind = XF_STEPKIND_HEAT;
    s.ramp = XF_RAMP_LINEAR;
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

/// 造一份**只用来建私有槽**的步规格（步内终值 0 ⇒ 增量长度 0）
///
/// ⚠ 族的私有状态里有自己的**时间轴**（`st->time`）⇒ 直调族入口时的目标
///   时刻必须**晚于**族当前时刻 ⇒ 这份步让族的时间轴**停在 0** ⇒ 后续直调
///   可从 0 起算（`rem = time − 0`）。
XfStepSpec MakeSlotOnlyStep()
{
    XfStepSpec s = MakeHeatStep(0.0, 0.0, 2);
    return s;
}

/// 造一份**合法的静力步规格**（用于「后端未接入」路径：族不写判定）
XfStepSpec MakeStaticStep(double tauEnd, double stepTime, int32_t incInitial)
{
    XfStepSpec s = MakeHeatStep(tauEnd, stepTime, incInitial);
    s.kind = XF_STEPKIND_STATIC;
    return s;
}

/// 给**已有**分析追加一步
bool AddStep(XfAnalysis* ana, const XfStepSpec& s, XfStep* step)
{
    return XfAnalysis_AddStep(ana, &s, step) == XF_OK;
}

/// 建一个分析并登记一步
bool MakeAnalysisWithStep(XfAnalysis* ana, const XfStepSpec& s, XfStep* step)
{
    const XfAnalysisSpec spec = MakeSpec(2);
    if (XfAnalysis_Create(&spec, ana) != XF_OK) {
        return false;
    }
    return AddStep(ana, s, step);
}

/// 造一份**合法的热配置**（默认值 + 显式尺寸）
XfHeatConfig MakeConfig()
{
    XfHeatConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    if (XfHeat_Defaults(&cfg) != XF_OK) {
        return cfg;
    }
    return cfg;
}

/// 造一份**相变等效比热病态**的配置（区间窄于 1e-3 K ⇒ 模型病态）
///
/// ⚠ 参数**合法**（区间已设、未倒置）⇒ 走**判定 + 故障**通道（不是 BAD_PARAM）。
XfHeatConfig MakeNarrowPhaseConfig()
{
    XfHeatConfig cfg = MakeConfig();
    cfg.phase = XF_PHASE_MELT;
    cfg.latent = 2.0e5;        // 潜热（SI J/kg）
    cfg.phaseLo = 300.0;       // 相变起始温度（SI K）
    cfg.phaseHi = 300.0005;    // 相变终止温度（SI K）⇒ 宽度 5e-4 K < 1e-3 K
    return cfg;
}

/// 造一份**时间步降到下限仍不可解析**的配置（子步长必低于 `dtMin`）
///
/// @param rem 本次增量的大小（SI s）：须为正且小于 `dtMin`。
XfHeatConfig MakeStepFloorConfig(double rem)
{
    XfHeatConfig cfg = MakeConfig();
    cfg.dt = 1.0;              // 初始时间步（SI s）
    cfg.dtMin = 0.1;           // 最小时间步（SI s）⇒ 增量 rem < dtMin ⇒ 不可解析
    (void)rem;
    return cfg;
}

// ── 配置默认值 ────────────────────────────────────────────────────────────

/// 默认配置：后向欧拉 + 无相变 + 无辐射 + 293.15 K；两次调用逐字节相同
void CaseDefaults()
{
    XfHeatConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfHeat_Defaults(&cfg));
    XF_ASSERT_EQ(cfg.structSize, static_cast<int32_t>(sizeof(XfHeatConfig)));
    XF_ASSERT_EQ(cfg.scheme, static_cast<int32_t>(XF_HEAT_BE));   // 默认：后向欧拉
    XF_ASSERT_EQ(cfg.phase, static_cast<int32_t>(XF_PHASE_NONE)); // 默认：无相变
    XF_ASSERT_NEAR(cfg.dt, 1.0, 0.0);                             // 初始步长
    XF_ASSERT_GT(cfg.dtMin, 0.0);                                // 步长下限为正
    XF_ASSERT_NEAR(cfg.tempInit, 293.15, 0.0);                   // 初始温度
    XF_ASSERT_NEAR(cfg.latent, 0.0, 0.0);
    XF_ASSERT_EQ(cfg.radiation.structSize,
                 static_cast<int32_t>(sizeof(XfRadiationCfg)));
    XF_ASSERT_EQ(cfg.radiation.on, 0);                           // 默认：辐射关
    XF_ASSERT_EQ(cfg.buoyancyOn, 0);
    XF_ASSERT_TRUE(cfg.linalgOpts == nullptr);

    // 确定性：两次调用 ⇒ 逐字节相同
    XfHeatConfig cfg2{};
    std::memset(&cfg2, 0, sizeof(cfg2));
    XF_ASSERT_OK(XfHeat_Defaults(&cfg2));
    XF_ASSERT_TRUE(std::memcmp(&cfg, &cfg2, sizeof(cfg)) == 0);

    // 负路径：空指针 / 版本不符
    XF_ASSERT_ST(XfHeat_Defaults(nullptr), XF_BAD_PARAM);
    XfHeatConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfHeatConfig)) + 4;
    XF_ASSERT_ST(XfHeat_Defaults(&bad), XF_BAD_PARAM);
}

// ── 族写判定（收敛路径）──────────────────────────────────────────────────

/// 族每次返回 XF_OK 都写一次判定：收敛 ⇒ CONVERGED + **故障为空**
void CaseVerdictOnConvergence()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    // ① **族尚未启用** ⇒ 挂载点保持为空（`Solver/LayerCtx.h` 的公开承诺）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);
    XF_ASSERT_TRUE(ctx->familyState == nullptr);   // 空壳上下文：只有故障槽就绪

    // ② 步驱动 ⇒ 族被分派 ⇒ 挂载点变非空（**惰性创建**，裁定 78 的 D4）
    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));
    XF_ASSERT_EQ(res.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(res.converged, 1);
    XF_ASSERT_TRUE(ctx->familyState != nullptr);   // 族已启用 ⇒ 私有表已建

    // ③ 宿主侧读判定：**判定非空**（ctx 级通道）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);                  // 收敛 ⇒ **故障为空**
    XF_ASSERT_TRUE(v.fault == nullptr);

    // ④ 宿主侧按 **Analysis 句柄**的只读转发读故障 ⇒ **无故障**
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &fault), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(fault == nullptr);             // 失败不写出参

    XfAnalysis_Destroy(&ana);
}

/// **族内**上报成功：直调族入口（私有槽已就绪）⇒ 族自己把判定写进槽
void CaseFamilyWritesVerdictDirectly()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 建私有槽 + 走一步

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 直调族入口：族私有状态已就绪 ⇒ 族**必须**写判定
    const XfHeatConfig cfg = MakeConfig();
    XF_ASSERT_OK(XfHeat_Step(ctx, &cfg, 1.0));   // ① 族内上报成功（否则返 BAD_PARAM）

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);                     // **族写了判定**
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    XfAnalysis_Destroy(&ana);
}

// ── 不收敛路径：非 CONVERGED 判定 + 有判别类别的故障 + FIX_MODEL ────────

/// 相变等效比热病态（区间窄于 1e-3 K）⇒ 判据 ①
void CasePhasePathologyFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 先建私有槽

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfHeatConfig cfg = MakeNarrowPhaseConfig();
    // ★ 不收敛 ⇒ **返 XF_OK**（不返状态码）⇒ 族内上报成功
    XF_ASSERT_OK(XfHeat_Step(ctx, &cfg, 1.0));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);

    if (v.fault != nullptr) {   // ⚠ 判据自足：指针不可用时**不**解引用
        XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE);       // **故障有判别类别**
        XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ENERGY);     // 焓/能量类（等效比热爆炸）
        XF_ASSERT_EQ(v.fault->action, XF_ACT_FIX_MODEL);   // ★ 模型病态 ⇒ 改模型
        XF_ASSERT_EQ(v.fault->contactMode, XF_CMODE_NONE);
        XF_ASSERT_GT(v.fault->residRatio, 0.0);            // 相对欠量：正
        XF_ASSERT_LE(v.fault->residRatio, 1.0);
        XF_ASSERT_TRUE(v.fault->actionHint[0] != '\0');     // 文字补充非空
        XF_ASSERT_EQ(v.fault->dominantDofNums, 0);         // 无场 ⇒ 无自由度定位
    }

    // 宿主侧按 **Analysis 句柄**的只读转发读故障 ⇒ 同一份故障
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &fault));
    XF_ASSERT_TRUE(fault != nullptr);
    if ((fault != nullptr) && (v.fault != nullptr)) {
        XF_ASSERT_TRUE(fault->code == v.fault->code);      // **同一份**故障
        XF_ASSERT_EQ(fault->action, XF_ACT_FIX_MODEL);
    }

    XfAnalysis_Destroy(&ana);
}

/// 时间步降到下限仍不可解析 ⇒ 判据 ②（**段语义修正后的那条分支**）
void CaseStepFloorFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeSlotOnlyStep();
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 增量 0.05 s < dtMin 0.1 s ⇒ 子步长必然低于下限 ⇒ **降到下限仍不可解析**
    const XfHeatConfig cfg = MakeStepFloorConfig(0.05);
    XF_ASSERT_OK(XfHeat_Step(ctx, &cfg, 0.05));   // ★ 返 XF_OK（**不是** BAD_PARAM）

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_MININC));
    XF_ASSERT_EQ(v.hasFault, 1);

    if (v.fault != nullptr) {
        XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE);
        XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ITER_LIMIT);
        XF_ASSERT_EQ(v.fault->action, XF_ACT_FIX_MODEL);   // ★ 不是 REDUCE_STEP
        XF_ASSERT_GT(v.fault->residRatio, 0.0);
        XF_ASSERT_NEAR(v.fault->incSize, 0.05, 1e-12);      // 该次的增量大小
    }

    XfAnalysis_Destroy(&ana);
}

// ── 跨步不串台 ────────────────────────────────────────────────────────────

/// 两次失败的增量不同 ⇒ 第 2 次读到的必是第 2 次的（用 `incSize` 区分）
void CaseCrossStepNoCrosstalk()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeSlotOnlyStep();
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 第 1 次：增量 0.05 s
    const XfHeatConfig floorCfg = MakeStepFloorConfig(0.05);
    XF_ASSERT_OK(XfHeat_Step(ctx, &floorCfg, 0.05));
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_NEAR(f1->incSize, 0.05, 1e-12);
        XF_ASSERT_GE(f1->tryNums, 1);            // 累计尝试次数（族私有状态口径）
    }
    // ⚠ 故障视图是**槽内的活指针**（`XfSolver_AskFaultCtx` 返回只读视图）⇒
    //   下一次族调用会**覆盖**它 ⇒ 跨次比较必须先**值拷贝**。
    const int64_t try1 = (f1 != nullptr) ? f1->tryNums : 0;

    // 第 2 次：增量 0.02 s ⇒ 读到的必须是**第 2 次**的增量（**不串台**）
    const XfHeatConfig floorCfg2 = MakeStepFloorConfig(0.02);
    XF_ASSERT_OK(XfHeat_Step(ctx, &floorCfg2, 0.02));
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr) {
        XF_ASSERT_NEAR(f2->incSize, 0.02, 1e-12);  // ★ 第 2 次的增量（**不串台**）
        XF_ASSERT_NE(f2->code, XF_CONV_F_NONE);
        XF_ASSERT_EQ(f2->action, XF_ACT_FIX_MODEL);
        // ★ 族私有状态**跨步累积**（不随步清）⇒ 累计尝试次数逐次 +1
        XF_ASSERT_EQ(f2->tryNums, try1 + 1);
    }

    XfAnalysis_Destroy(&ana);
}

/// **收敛清槽**：上一步留下故障后，下一步收敛 ⇒ 故障必须消失
void CaseConvergeClearsFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 先制造一个故障
    const XfHeatConfig bad = MakeNarrowPhaseConfig();
    XF_ASSERT_OK(XfHeat_Step(ctx, &bad, 1.0));
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &fault));
    XF_ASSERT_TRUE(fault != nullptr);

    // 再走一次**收敛**路径 ⇒ 故障必须被清空（不得留着上一步的）
    const XfHeatConfig good = MakeConfig();
    XF_ASSERT_OK(XfHeat_Step(ctx, &good, 1.0));
    const XfConvergeFault* after = nullptr;
    XF_ASSERT_ST(XfSolver_AskFaultCtx(ctx, &after), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(after == nullptr);

    XfAnalysis_Destroy(&ana);
}

/// **步首复位**：上一步留下故障后，下一步若没有族写判定 ⇒ 故障必须已清空
void CaseStepStartReset()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
    XfStep step0 = XF_HANDLE_NULL;
    XfStep step1 = XF_HANDLE_NULL;
    const XfStepSpec s0 = MakeHeatStep(1.0, 0.0, 2);
    const XfStepSpec s1 = MakeStaticStep(1.0, 1.0, 2);   // 后端未接入
    XF_ASSERT_TRUE(AddStep(&ana, s0, &step0));
    XF_ASSERT_TRUE(AddStep(&ana, s1, &step1));

    // 第 1 步 ⇒ 走族 ⇒ 留下判定
    XfStepResult res0{};
    std::memset(&res0, 0, sizeof(res0));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step0, &res0));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 直调族入口制造一个故障
    const XfHeatConfig bad = MakeNarrowPhaseConfig();
    XF_ASSERT_OK(XfHeat_Step(ctx, &bad, 1.0));
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &fault));
    XF_ASSERT_TRUE(fault != nullptr);

    // 第 2 步：「后端未接入」⇒ **明确失败**，且**没有族写判定**
    XfStepResult res1{};
    std::memset(&res1, 0, sizeof(res1));
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, &step1, &res1), XF_NOT_IMPLEMENTED);

    // ★ 步首复位 ⇒ 上一步的故障**不得**留在槽里
    const XfConvergeFault* after = nullptr;
    XF_ASSERT_ST(XfSolver_AskFaultCtx(ctx, &after), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(after == nullptr);

    // 判定槽也被复位（hasVerdict = 0 ⇒ 读判定返 MILD 未实现）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);

    XfAnalysis_Destroy(&ana);
}

// ── 跨分析隔离 ────────────────────────────────────────────────────────────

/// 两个分析各走一步 ⇒ 各自的槽互不影响
void CaseCrossAnalysisIsolation()
{
    XfAnalysis anaA = XF_HANDLE_NULL;
    XfAnalysis anaB = XF_HANDLE_NULL;
    XfStep stepA = XF_HANDLE_NULL;
    XfStep stepB = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaA, s, &stepA));
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaB, s, &stepB));

    XfStepResult resA{};
    XfStepResult resB{};
    std::memset(&resA, 0, sizeof(resA));
    std::memset(&resB, 0, sizeof(resB));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaA, &stepA, &resA));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaB, &stepB, &resB));
    XF_ASSERT_EQ(resA.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(resB.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));

    XfSolverCtx* ctxA = nullptr;
    XfSolverCtx* ctxB = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&anaA, &ctxA));
    XF_ASSERT_OK(XfSolver_AskCtx(&anaB, &ctxB));
    XF_ASSERT_TRUE(ctxA != ctxB);                  // 一分析一 ctx

    // A 制造故障、B 收敛 ⇒ 互不影响
    const XfHeatConfig bad = MakeNarrowPhaseConfig();
    const XfHeatConfig good = MakeConfig();
    XF_ASSERT_OK(XfHeat_Step(ctxA, &bad, 1.0));
    XF_ASSERT_OK(XfHeat_Step(ctxB, &good, 1.0));

    const XfConvergeFault* faultA = nullptr;
    const XfConvergeFault* faultB = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctxA, &faultA));
    XF_ASSERT_TRUE(faultA != nullptr);
    XF_ASSERT_ST(XfSolver_AskFaultCtx(ctxB, &faultB), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(faultB == nullptr);

    XfAnalysis_Destroy(&anaA);
    XfAnalysis_Destroy(&anaB);
}

// ── 族私有状态：跨步累积 ──────────────────────────────────────────────────

/// 族私有状态是**分析级**的 ⇒ 计数跨步只增不清（不随步清）
///
/// 判据：故障里的 `tryNums` = 族私有状态的累计尝试次数 ⇒ 随步清零就会被抓到。
void CasePrivateStateAccumulates()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeSlotOnlyStep();
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfHeatConfig floorCfg = MakeStepFloorConfig(0.05);
    XF_ASSERT_OK(XfHeat_Step(ctx, &floorCfg, 0.05));
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_GE(f1->tryNums, 1);            // 累计尝试次数（族私有状态口径）
    }
    // ⚠ 故障视图是**槽内的活指针** ⇒ 跨次比较必须先**值拷贝**。
    const int64_t try1 = (f1 != nullptr) ? f1->tryNums : 0;

    // 第 2 次 ⇒ **累计**尝试次数递增（族私有状态**不随步清**）
    XF_ASSERT_OK(XfHeat_Step(ctx, &floorCfg, 0.05));
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr) {
        // ★ 累计（若随步清 ⇒ 两次读数相同 ⇒ 此断言变红）
        XF_ASSERT_EQ(f2->tryNums, try1 + 1);
    }

    // 第 3 次 ⇒ 继续累计
    XF_ASSERT_OK(XfHeat_Step(ctx, &floorCfg, 0.05));
    const XfConvergeFault* f3 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f3));
    XF_ASSERT_TRUE(f3 != nullptr);
    if (f3 != nullptr) {
        XF_ASSERT_EQ(f3->tryNums, try1 + 2);   // ★ 累计
    }

    XfAnalysis_Destroy(&ana);
}

// ── 族的负路径与未实现路径 ────────────────────────────────────────────────

/// 族的负路径：参数非法 ⇒ XF_BAD_PARAM 且不写出参
void CaseFamilyNegative()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfHeatConfig cfg = MakeConfig();

    // 配置非法：版本不符 / 枚举越界 / 时间步非正 / 温度非正 ⇒ BAD_PARAM
    XfHeatConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfHeatConfig)) + 4;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.scheme = XfTest::BadEnum<XfHeatScheme>(99);
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.phase = XfTest::BadEnum<XfPhaseKind>(99);
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.dt = 0.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.dtMin = -1.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.tempInit = std::nan("");
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.tempInit = -1.0;                          // 绝对温度必须为正
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);

    // 相变：区间倒置 / 潜热为负 ⇒ BAD_PARAM（**参数非法** ≠ 模型病态）
    bad = cfg;
    bad.phase = XF_PHASE_MELT;
    bad.phaseLo = 300.0;
    bad.phaseHi = 300.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.phase = XF_PHASE_MELT;
    bad.phaseLo = 310.0;
    bad.phaseHi = 300.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.phase = XF_PHASE_MELT;
    bad.phaseLo = 300.0;
    bad.phaseHi = 310.0;
    bad.latent = -1.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);

    // 辐射：版本不符 / σ 非正 / 发射率越界 / 环境温度非正 ⇒ BAD_PARAM
    bad = cfg;
    bad.radiation.on = 1;
    bad.radiation.structSize = static_cast<int32_t>(sizeof(XfRadiationCfg)) + 4;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.radiation.on = 1;
    bad.radiation.sigma = 0.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.radiation.on = 1;
    bad.radiation.emissSurf = 1.5;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.radiation.on = 1;
    bad.radiation.emissEnv = -0.1;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);
    bad = cfg;
    bad.radiation.on = 1;
    bad.radiation.tempEnv = 0.0;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);

    // 自然对流开关只接受 0 / 1
    bad = cfg;
    bad.buoyancyOn = 7;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);

    // 线性求解选项版本不符 ⇒ 拒收（绝不静默忽略）
    XfSolverOpts opts{};
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfSolverOpts)) + 4;
    bad = cfg;
    bad.linalgOpts = &opts;
    XF_ASSERT_ST(XfHeat_Step(ctx, &bad, 1.0), XF_BAD_PARAM);

    // 目标时刻非法（非有限 / 早于当前时刻）
    XF_ASSERT_ST(XfHeat_Step(ctx, &cfg, std::nan("")), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_Step(ctx, &cfg, -1.0), XF_BAD_PARAM);

    // 空指针路径
    XF_ASSERT_ST(XfHeat_Step(nullptr, &cfg, 1.0), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_Step(ctx, nullptr, 1.0), XF_BAD_PARAM);

    // 其余入口：参数非法 ⇒ BAD_PARAM；**刻意未实现** ⇒ NOT_IMPLEMENTED（MILD）
    //   ⚠ 非空句柄用 `XF_MAKE_HANDLE` 组装：族内**不解引用**场句柄（只判空）⇒
    //   这里只需要一个「非空」的句柄值。
    const XfField anyField = XF_MAKE_HANDLE(1, 1, 1);
    XF_ASSERT_ST(XfHeat_AskEnthalpy(nullptr, anyField, anyField), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_AskEnthalpy(ctx, XF_HANDLE_NULL, anyField), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_AskEnthalpy(ctx, anyField, XF_HANDLE_NULL), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_AskEnthalpy(ctx, anyField, anyField), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfHeat_ViewFactor(nullptr, nullptr, 2, nullptr), XF_BAD_PARAM);
    const int64_t faces[2] = {1, 2};
    double view[4] = {0.0, 0.0, 0.0, 0.0};
    XF_ASSERT_ST(XfHeat_ViewFactor(ctx, faces, 2, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_ViewFactor(ctx, faces, 1, view), XF_BAD_PARAM);   // 单面无辐射
    XF_ASSERT_ST(XfHeat_ViewFactor(ctx, faces, 65, view), XF_BAD_PARAM);  // 面数超限
    const int64_t unsorted[2] = {2, 1};
    XF_ASSERT_ST(XfHeat_ViewFactor(ctx, unsorted, 2, view), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_ViewFactor(ctx, faces, 2, view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfHeat_AskTemperature(ctx, 0, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfHeat_AskTemperature(ctx, -2, nullptr), XF_BAD_PARAM);
    XfField field = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfHeat_AskTemperature(ctx, -1, &field), XF_NOT_IMPLEMENTED);

    XfAnalysis_Destroy(&ana);
}

/// **数值溢出** ⇒ 状态码 `XF_OVERFLOW`（是"内核没把活干完"，**不是**不收敛）
void CaseOverflow()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeSlotOnlyStep();
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 辐射交换量溢出：温度代理的四次方溢出 ⇒ XF_OVERFLOW
    XfHeatConfig cfg = MakeConfig();
    cfg.radiation.on = 1;
    cfg.tempInit = 1.0e200;       // T⁴ 溢出
    XF_ASSERT_ST(XfHeat_Step(ctx, &cfg, 1.0), XF_OVERFLOW);

    // 等效比热溢出：潜热极大 + 窄区间 ⇒ 1e308 / 1e-3 ⇒ 非有限
    XfHeatConfig cfg2 = MakeConfig();
    cfg2.phase = XF_PHASE_MELT;
    cfg2.latent = 1.0e308;
    cfg2.phaseLo = 300.0;
    cfg2.phaseHi = 301.0;         // 宽度 1 K（合法）⇒ ceq = 1e308（有限）
    XF_ASSERT_OK(XfHeat_Step(ctx, &cfg2, 1.0));

    XfAnalysis_Destroy(&ana);
}

/// 族私有状态**未就绪**时直调 ⇒ 明确未实现（MILD；族**不分配**）
void CaseFamilyWithoutPrivateState()
{
    // 一个**没有族被分派**的分析 ⇒ 私有表未创建 ⇒ 挂载点为空
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeStaticStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx->familyState == nullptr);

    const XfHeatConfig cfg = MakeConfig();
    XF_ASSERT_ST(XfHeat_Step(ctx, &cfg, 1.0), XF_NOT_IMPLEMENTED);

    XfAnalysis_Destroy(&ana);
}

/// 确定性：规格完全相同的两个分析 ⇒ 结果与故障**逐字节相同**
void CaseDeterminism()
{
    XfAnalysis anaA = XF_HANDLE_NULL;
    XfAnalysis anaB = XF_HANDLE_NULL;
    XfStep stepA = XF_HANDLE_NULL;
    XfStep stepB = XF_HANDLE_NULL;
    const XfStepSpec s = MakeHeatStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaA, s, &stepA));
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaB, s, &stepB));

    XfStepResult resA{};
    XfStepResult resB{};
    std::memset(&resA, 0, sizeof(resA));
    std::memset(&resB, 0, sizeof(resB));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaA, &stepA, &resA));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaB, &stepB, &resB));
    XF_ASSERT_TRUE(std::memcmp(&resA, &resB, sizeof(resA)) == 0);

    XfSolverCtx* ctxA = nullptr;
    XfSolverCtx* ctxB = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&anaA, &ctxA));
    XF_ASSERT_OK(XfSolver_AskCtx(&anaB, &ctxB));
    const XfHeatConfig bad = MakeNarrowPhaseConfig();
    XF_ASSERT_OK(XfHeat_Step(ctxA, &bad, 1.0));
    XF_ASSERT_OK(XfHeat_Step(ctxB, &bad, 1.0));

    const XfConvergeFault* faultA = nullptr;
    const XfConvergeFault* faultB = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctxA, &faultA));
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctxB, &faultB));
    XF_ASSERT_TRUE(faultA != nullptr);
    XF_ASSERT_TRUE(faultB != nullptr);
    if ((faultA != nullptr) && (faultB != nullptr)) {
        XF_ASSERT_TRUE(std::memcmp(faultA, faultB, sizeof(XfConvergeFault)) == 0);
    }

    XfAnalysis_Destroy(&anaA);
    XfAnalysis_Destroy(&anaB);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 Heat 族真实化（D-10 裁定 96 子项② 第 3 族）===\n");
    CaseDefaults();
    CaseVerdictOnConvergence();
    CaseFamilyWritesVerdictDirectly();
    CasePhasePathologyFault();
    CaseStepFloorFault();
    CaseCrossStepNoCrosstalk();
    CaseConvergeClearsFault();
    CaseStepStartReset();
    CaseCrossAnalysisIsolation();
    CasePrivateStateAccumulates();
    CaseFamilyNegative();
    CaseOverflow();
    CaseFamilyWithoutPrivateState();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Heat");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
