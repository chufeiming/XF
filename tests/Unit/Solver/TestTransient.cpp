/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestTransient.cpp
 *  模块:   tests / unit / solver / transient
 *  职责:   L8 Transient 族真实实现的契约测试（步进判定写进 ctx 故障槽、
 *          不收敛的结构化故障、跨步不串台、跨分析隔离、族私有状态跨步累积）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件钉的是「族必须写判定」这条契约**（D-10 裁定 78 的 D9）：
 *      族每次返回 `XF_OK` 都必须写一次判定 —— 收敛写 `XF_STEP_CONVERGED`
 *      且**故障为空**；不收敛写**非 CONVERGED** 判定 + `code !=
 *      XF_CONV_F_NONE` 的故障。四条判据分别是：① 族内上报成功；② 宿主侧
 *      按 Analysis 句柄的**只读转发**（`XfSolver_AskFault`）读得到；
 *      ③ 不收敛路径的故障类别**有判别力**；④ 收敛路径**故障为空**。
 *
 *      **跨步不串台**用**可区分的步级字段**证明（故障里的 `stepId`）：连跑
 *      两步 ⇒ 第 2 步读到的 `stepId` 必是第 2 步的号，不是第 1 步的。
 *      另有一条**步首复位**的判据：上一步留下故障后，下一步若**没有族写
 *      判定**（「后端未接入」路径）⇒ 故障槽必须已被步首复位清空 ⇒ 宿主读
 *      不到上一步的故障。
 *
 *      **跨分析隔离**：两个分析各跑一步 ⇒ 各自的槽互不影响（一个有故障、
 *      一个没有；能量账各自计数）。
 *
 *      **族私有状态跨步累积**：能量账的 `steps` 随步**只增不清**（族私有
 *      状态是**分析级**的，裁定 78 的 D5② ⇒ 随步清会把累计量清零 ⇒ 物理
 *      错误）；私有状态**随分析存活**（分析销毁即整体释放 ⇒ 不泄漏）。
 *
 *      **「变红」的能力才算判据**：本套件的每条负路径断言都对应实现里的
 *      一个分支；把实现改坏（族不写判定 / 故障类别写成「无」 / 去掉步首
 *      复位）时本套件必须变红 ⇒ 变异验证见交稿摘要。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/transient.h、xf/solver/analysis.h、xf/solver/layerctx.h、
 *          xf/solver/fault.h、xf/solver/convergence.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 78：Transient 族真实化的契约测试）
 *      2026-10-20  rev2  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：随
 *                        公共头 `XfAnalysis_Create` / `XfAnalysis_AddStep` 的出参
 *                        由 `T**` 改为 `T*` ⇒ 本套件的 **5 处**调用点改写为
 *                        「**声明句柄变量 + 传其地址**」（**断言期望值零改动**）。
 *============================================================================*/
#include "XF/Solver/algo/Transient.h"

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

/// 造一份**合法的步规格**（瞬态步：`tauEnd` 是步内时间跨度）
XfStepSpec MakeTransientStep(double tauEnd, double stepTime, int32_t incInitial)
{
    XfStepSpec s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
    s.kind = XF_STEPKIND_TRANSIENT;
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

/// 造一份**合法的静力步规格**（用于「后端未接入」路径：族不写判定）
XfStepSpec MakeStaticStep(double tauEnd, double stepTime, int32_t incInitial)
{
    XfStepSpec s = MakeTransientStep(tauEnd, stepTime, incInitial);
    s.kind = XF_STEPKIND_STATIC;
    return s;
}

/// 给**已有**分析追加一步（**出参是单指针**：整数句柄族 · 裁定 91 丙路径）
bool AddStep(XfAnalysis* ana, const XfStepSpec& s, XfStep* step)
{
    return XfAnalysis_AddStep(ana, &s, step) == XF_OK;
}

/// 建一个分析并登记一步（**出参是单指针**：整数句柄族 · 裁定 91 丙路径）
bool MakeAnalysisWithStep(XfAnalysis* ana, const XfStepSpec& s, XfStep* step)
{
    const XfAnalysisSpec spec = MakeSpec(2);
    if (XfAnalysis_Create(&spec, ana) != XF_OK) {
        return false;
    }
    return AddStep(ana, s, step);
}

// ── 配置默认值与 Rayleigh 两点标定 ──────────────────────────────────────

/// 默认配置：平均加速度 + Rayleigh + 两点标定缺省值；两次调用逐字节相同
void CaseDefaults()
{
    XfNewmarkConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfTransient_Defaults(&cfg));
    XF_ASSERT_EQ(cfg.structSize, static_cast<int32_t>(sizeof(XfNewmarkConfig)));
    XF_ASSERT_EQ(cfg.newmark, XF_NEWMARK_AVERAGE_ACCEL);   // 默认：无数值阻尼
    XF_ASSERT_EQ(cfg.damping, XF_DAMP_RAYLEIGH);           // 默认：Rayleigh
    XF_ASSERT_TRUE(cfg.dt > 0.0);
    XF_ASSERT_TRUE(cfg.dtMin > 0.0);
    XF_ASSERT_TRUE(cfg.dtMax >= cfg.dtMin);
    XF_ASSERT_NEAR(cfg.beta, 0.25, 0.0);                   // 平均加速度 β
    XF_ASSERT_NEAR(cfg.gamma, 0.5, 0.0);                   // 平均加速度 γ
    XF_ASSERT_TRUE(cfg.rayleighA > 0.0);                   // 两点标定 ⇒ α > 0
    XF_ASSERT_TRUE(cfg.rayleighB > 0.0);                   // 两点标定 ⇒ β > 0
    XF_ASSERT_TRUE(cfg.modalZeta > 0.0);
    XF_ASSERT_TRUE(cfg.linalgOpts == nullptr);

    // 确定性：两次调用 ⇒ 逐字节相同
    XfNewmarkConfig cfg2{};
    std::memset(&cfg2, 0, sizeof(cfg2));
    XF_ASSERT_OK(XfTransient_Defaults(&cfg2));
    XF_ASSERT_TRUE(std::memcmp(&cfg, &cfg2, sizeof(cfg)) == 0);

    // 负路径：空指针
    XF_ASSERT_ST(XfTransient_Defaults(nullptr), XF_BAD_PARAM);
}

/// Rayleigh 两点标定：**回代验证**（标出来的 α、β 必须复现给定的两个 ζ）
void CaseRayleighFit()
{
    double alpha = -1.0;
    double beta = -1.0;
    const double f1 = 1.0;
    const double z1 = 0.02;
    const double f2 = 10.0;
    const double z2 = 0.03;
    XF_ASSERT_OK(XfRayleigh_Fit(f1, z1, f2, z2, &alpha, &beta));
    XF_ASSERT_TRUE(alpha > 0.0);
    XF_ASSERT_TRUE(beta > 0.0);

    // 回代：ζ(ω) = α/(2ω) + βω/2 ⇒ 两个标定点都必须复现
    const double kTwoPi = 6.283185307179586476925286766559;
    const double w1 = kTwoPi * f1;
    const double w2 = kTwoPi * f2;
    XF_ASSERT_NEAR((alpha / (2.0 * w1)) + (beta * w1 / 2.0), z1, 1e-12);
    XF_ASSERT_NEAR((alpha / (2.0 * w2)) + (beta * w2 / 2.0), z2, 1e-12);

    // 负路径：同频（方程奇异）/ 非法阻尼比 / 空出参 ⇒ XF_BAD_PARAM 且不写出参
    double a = 111.0;
    double b = 222.0;
    XF_ASSERT_ST(XfRayleigh_Fit(5.0, 0.02, 5.0, 0.02, &a, &b), XF_BAD_PARAM);
    XF_ASSERT_NEAR(a, 111.0, 0.0);
    XF_ASSERT_NEAR(b, 222.0, 0.0);
    XF_ASSERT_ST(XfRayleigh_Fit(-1.0, 0.02, 10.0, 0.02, &a, &b), XF_BAD_PARAM);
    XF_ASSERT_ST(XfRayleigh_Fit(1.0, 0.0, 10.0, 0.02, &a, &b), XF_BAD_PARAM);
    XF_ASSERT_ST(XfRayleigh_Fit(1.0, 0.02, 10.0, 0.02, nullptr, &b), XF_BAD_PARAM);
    XF_ASSERT_ST(XfRayleigh_Fit(1.0, 0.02, 10.0, 0.02, &a, nullptr), XF_BAD_PARAM);
    XF_ASSERT_NEAR(a, 111.0, 0.0);
    XF_ASSERT_NEAR(b, 222.0, 0.0);
}

// ── 族写判定（收敛路径）─────────────────────────────────────────────────

/// 族每次返回 XF_OK 都写一次判定：收敛 ⇒ CONVERGED + **故障为空**
void CaseVerdictOnConvergence()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeTransientStep(1.0, 0.0, 2);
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
    const XfStepSpec s = MakeTransientStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 建私有槽 + 走一步

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 直调族入口：族私有状态已就绪 ⇒ 族**必须**写判定
    XfNewmarkConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfTransient_Defaults(&cfg));
    int32_t stepInfo = -12345;
    XF_ASSERT_OK(XfTransient_Step(ctx, &cfg, 2.0, &stepInfo));
    XF_ASSERT_EQ(stepInfo, 0);                    // 失败计数：从未失败

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);                // **族写了判定**
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    // 负路径：参数非法 ⇒ XF_BAD_PARAM 且不写出参
    XF_ASSERT_ST(XfTransient_Step(nullptr, &cfg, 3.0, &stepInfo), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_Step(ctx, nullptr, 3.0, &stepInfo), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_Step(ctx, &cfg, 3.0, nullptr), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
}

// ── 不收敛路径：非 CONVERGED 判定 + 有判别类别的故障 ────────────────────

/// 步长降到下限仍不可行 ⇒ 合法终止（MININC）+ **故障类别非「无」**
void CaseNonConvergedFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    // tauEnd 远小于默认的 dtMin（1e-6）⇒ 子步长必然低于下限 ⇒ MININC
    const XfStepSpec s = MakeTransientStep(1.0e-9, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // **不收敛不是失败**
    XF_ASSERT_EQ(res.outcome, static_cast<int32_t>(XF_STEP_TERM_MININC));
    XF_ASSERT_EQ(res.converged, 0);

    // 宿主侧按 **Analysis 句柄**读故障 ⇒ **判定非空**且类别有判别力
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &fault));
    XF_ASSERT_TRUE(fault != nullptr);
    if (fault != nullptr) {   // ⚠ 判据自足：指针不可用时**不**解引用（免得段错误）
        XF_ASSERT_NE(fault->code, XF_CONV_F_NONE);         // **故障有判别类别**
        XF_ASSERT_EQ(fault->code, XF_CONV_F_ITER_LIMIT);
        XF_ASSERT_EQ(fault->contactMode, XF_CMODE_NONE);
        XF_ASSERT_TRUE(fault->residRatio > 0.0);           // 相对欠量：正
        XF_ASSERT_EQ(fault->stepId, 0);                    // 步级字段被二次合并
    }

    // ctx 级通道：判定**非 CONVERGED** + 故障非空（成对解读）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);
    if (v.fault != nullptr) {
        XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE);
    }

    // 残差统计：判据**未满足** ⇒ 报出正的相对欠量（不是 0）
    double resid = -1.0;
    double massAdd = -1.0;
    int32_t stepsUsed = -1;
    int32_t converged = -1;
    XF_ASSERT_OK(XfTransient_AskResidual(ctx, &resid, &massAdd, &stepsUsed, &converged));
    XF_ASSERT_TRUE(resid > 0.0);              // 相对欠量：正
    XF_ASSERT_EQ(converged, 0);
    XF_ASSERT_NEAR(massAdd, 0.0, 0.0);        // 隐式路径：附加质量比恒 0

    XfAnalysis_Destroy(&ana);
}

// ── 跨步不串台 ──────────────────────────────────────────────────────────

/// 连跑两步 ⇒ 第 2 步读到的判定是第 2 步的（用故障里的 `stepId` 区分）
void CaseCrossStepNoCrosstalk()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
    XfStep step0 = XF_HANDLE_NULL;
    XfStep step1 = XF_HANDLE_NULL;
    const XfStepSpec s0 = MakeTransientStep(1.0, 0.0, 2);
    const XfStepSpec s1 = MakeTransientStep(1.0e-9, 1.0, 2);   // 必然 MININC
    XF_ASSERT_TRUE(AddStep(&ana, s0, &step0));
    XF_ASSERT_TRUE(AddStep(&ana, s1, &step1));

    // 第 1 步：收敛 ⇒ 故障槽**空**
    XfStepResult res0{};
    std::memset(&res0, 0, sizeof(res0));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step0, &res0));
    XF_ASSERT_EQ(res0.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    const XfConvergeFault* f0 = nullptr;
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &f0), XF_NOT_IMPLEMENTED);   // 无故障

    // 第 2 步：不收敛 ⇒ 故障里的步号必是**第 2 步**的（不是第 1 步的）
    XfStepResult res1{};
    std::memset(&res1, 0, sizeof(res1));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step1, &res1));
    XF_ASSERT_EQ(res1.outcome, static_cast<int32_t>(XF_STEP_TERM_MININC));
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_EQ(f1->stepId, 1);      // ★ 第 2 步的步号（**不串台**）
        XF_ASSERT_NE(f1->code, XF_CONV_F_NONE);
    }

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
    XfStep step2 = XF_HANDLE_NULL;
    const XfStepSpec s0 = MakeTransientStep(1.0e-9, 0.0, 2);   // MININC
    const XfStepSpec s1 = MakeStaticStep(1.0e-9, 1.0e-9, 2);  // 后端未接入
    XF_ASSERT_TRUE(AddStep(&ana, s0, &step0));
    XF_ASSERT_TRUE(AddStep(&ana, s1, &step1));

    // 第 1 步 ⇒ 留下一个故障
    XfStepResult res0{};
    std::memset(&res0, 0, sizeof(res0));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step0, &res0));
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &fault));      // 故障在
    XF_ASSERT_TRUE(fault != nullptr);

    // 第 2 步：「后端未接入」⇒ **明确失败**，且**没有族写判定**
    XfStepResult res1{};
    std::memset(&res1, 0, sizeof(res1));
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, &step1, &res1), XF_NOT_IMPLEMENTED);

    // ★ 步首复位 ⇒ 上一步的故障**不得**留在槽里
    const XfConvergeFault* after = nullptr;
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &after), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(after == nullptr);

    // 判定槽也被复位（hasVerdict = 0 ⇒ 读判定返 MILD 未实现）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);

    (void)step2;
    XfAnalysis_Destroy(&ana);
}

// ── 跨分析隔离 ──────────────────────────────────────────────────────────

/// 两个分析各跑一步 ⇒ 各自的槽互不影响
void CaseCrossAnalysisIsolation()
{
    XfAnalysis anaA = XF_HANDLE_NULL;
    XfAnalysis anaB = XF_HANDLE_NULL;
    XfStep stepA = XF_HANDLE_NULL;
    XfStep stepB = XF_HANDLE_NULL;
    const XfStepSpec bad = MakeTransientStep(1.0e-9, 0.0, 2);   // MININC
    const XfStepSpec good = MakeTransientStep(1.0, 0.0, 2);     // 收敛
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaA, bad, &stepA));
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaB, good, &stepB));

    XfStepResult resA{};
    XfStepResult resB{};
    std::memset(&resA, 0, sizeof(resA));
    std::memset(&resB, 0, sizeof(resB));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaA, &stepA, &resA));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaB, &stepB, &resB));
    XF_ASSERT_EQ(resA.outcome, static_cast<int32_t>(XF_STEP_TERM_MININC));
    XF_ASSERT_EQ(resB.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));

    // A 有故障、B 没有 ⇒ 互不影响
    const XfConvergeFault* faultA = nullptr;
    const XfConvergeFault* faultB = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&anaA, &faultA));
    XF_ASSERT_TRUE(faultA != nullptr);
    XF_ASSERT_ST(XfSolver_AskFault(&anaB, &faultB), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(faultB == nullptr);

    // 能量账各自计数（互不串台）
    XfSolverCtx* ctxA = nullptr;
    XfSolverCtx* ctxB = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&anaA, &ctxA));
    XF_ASSERT_OK(XfSolver_AskCtx(&anaB, &ctxB));
    XfEnergyBalance ebA{};
    XfEnergyBalance ebB{};
    std::memset(&ebA, 0, sizeof(ebA));
    std::memset(&ebB, 0, sizeof(ebB));
    XF_ASSERT_OK(XfTransient_AskEnergy(ctxA, &ebA));
    XF_ASSERT_OK(XfTransient_AskEnergy(ctxB, &ebB));
    XF_ASSERT_TRUE(ebA.steps != ebB.steps);        // A 的首步失败 ⇒ 成功数更少

    XfAnalysis_Destroy(&anaA);
    XfAnalysis_Destroy(&anaB);
}

// ── 族私有状态：跨步累积 ────────────────────────────────────────────────

/// 族私有状态是**分析级**的 ⇒ 能量账跨步累积，**不随步清**
void CasePrivateStateAccumulates()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
    XfStep step0 = XF_HANDLE_NULL;
    XfStep step1 = XF_HANDLE_NULL;
    const XfStepSpec s0 = MakeTransientStep(1.0, 0.0, 2);
    const XfStepSpec s1 = MakeTransientStep(1.0, 1.0, 2);
    XF_ASSERT_TRUE(AddStep(&ana, s0, &step0));
    XF_ASSERT_TRUE(AddStep(&ana, s1, &step1));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 尚未推进 ⇒ 能量账不可读（MILD）
    XfEnergyBalance eb0{};
    std::memset(&eb0, 0, sizeof(eb0));
    XF_ASSERT_ST(XfTransient_AskEnergy(ctx, &eb0), XF_NOT_IMPLEMENTED);

    // 第 1 步
    XfStepResult res0{};
    std::memset(&res0, 0, sizeof(res0));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step0, &res0));
    XfEnergyBalance eb1{};
    std::memset(&eb1, 0, sizeof(eb1));
    XF_ASSERT_OK(XfTransient_AskEnergy(ctx, &eb1));
    XF_ASSERT_TRUE(eb1.steps > 0);                // 累计已完成的增量数

    // 第 2 步 ⇒ 累计**只增不清**（不随步清 ⇒ 累计量不被清零）
    XfStepResult res1{};
    std::memset(&res1, 0, sizeof(res1));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step1, &res1));
    XfEnergyBalance eb2{};
    std::memset(&eb2, 0, sizeof(eb2));
    XF_ASSERT_OK(XfTransient_AskEnergy(ctx, &eb2));
    XF_ASSERT_TRUE(eb2.steps > eb1.steps);         // ★ 跨步累积
    XF_ASSERT_EQ(eb2.steps, eb1.steps + res1.incCount);

    // 残差统计：隐式路径 ⇒ 附加质量比恒 0；末步判定与槽内一致
    double resid = -1.0;
    double massAdd = -1.0;
    int32_t stepsUsed = -1;
    int32_t converged = -1;
    XF_ASSERT_OK(XfTransient_AskResidual(ctx, &resid, &massAdd, &stepsUsed, &converged));
    XF_ASSERT_NEAR(massAdd, 0.0, 0.0);
    XF_ASSERT_EQ(converged, 1);
    XF_ASSERT_TRUE(stepsUsed > 0);
    XF_ASSERT_NEAR(resid, 0.0, 0.0);               // 判据满足 ⇒ 欠量为 0

    XfAnalysis_Destroy(&ana);
}

// ── 族的负路径与未实现路径 ──────────────────────────────────────────────

/// 族的负路径：参数非法 ⇒ XF_BAD_PARAM 且不写出参
void CaseFamilyNegative()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeTransientStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));
    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    XfNewmarkConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfTransient_Defaults(&cfg));
    int32_t stepInfo = -1;

    // 配置非法：版本不符 / 步长非法 / 枚举越界 / γ < β/2 ⇒ XF_BAD_PARAM
    XfNewmarkConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfNewmarkConfig)) + 4;
    XF_ASSERT_ST(XfTransient_Step(ctx, &bad, 3.0, &stepInfo), XF_BAD_PARAM);
    bad = cfg;
    bad.dt = 0.0;
    XF_ASSERT_ST(XfTransient_Step(ctx, &bad, 3.0, &stepInfo), XF_BAD_PARAM);
    bad = cfg;
    bad.dtMin = 0.0;
    XF_ASSERT_ST(XfTransient_Step(ctx, &bad, 3.0, &stepInfo), XF_BAD_PARAM);
    bad = cfg;
    bad.newmark = XF_NEWMARK_GENERAL;
    bad.beta = 0.4;
    bad.gamma = 0.1;                     // γ < β/2 ⇒ 高频发散 ⇒ 拒绝
    XF_ASSERT_ST(XfTransient_Step(ctx, &bad, 3.0, &stepInfo), XF_BAD_PARAM);
    bad = cfg;
    bad.damping = XF_DAMP_MODAL;
    bad.modalZeta = 0.0;
    XF_ASSERT_ST(XfTransient_Step(ctx, &bad, 3.0, &stepInfo), XF_BAD_PARAM);

    // 目标时刻早于当前时刻 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfTransient_Step(ctx, &cfg, -1.0, &stepInfo), XF_BAD_PARAM);

    // 能量账 / 残差统计 / 数值阻尼的负路径
    XfEnergyBalance eb{};
    std::memset(&eb, 0, sizeof(eb));
    XF_ASSERT_ST(XfTransient_AskEnergy(nullptr, &eb), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_AskEnergy(ctx, nullptr), XF_BAD_PARAM);
    double resid = -1.0;
    double massAdd = -1.0;
    int32_t stepsUsed = -1;
    int32_t converged = -1;
    XF_ASSERT_ST(XfTransient_AskResidual(ctx, nullptr, &massAdd, &stepsUsed, &converged),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_AskResidual(ctx, &resid, &massAdd, &stepsUsed, nullptr),
                 XF_BAD_PARAM);
    int32_t on = -1;
    double wNum = -1.0;
    XF_ASSERT_ST(XfTransient_NumericalDamping(ctx, nullptr, &wNum), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_NumericalDamping(ctx, &on, nullptr), XF_BAD_PARAM);
    XF_ASSERT_OK(XfTransient_NumericalDamping(ctx, &on, &wNum));
    XF_ASSERT_EQ(on, 0);

    // 阻尼装配：参数非法 ⇒ XF_BAD_PARAM；矩阵缺失 ⇒ XF_BAD_PARAM；
    //   参数齐备但**本入口当前未实现** ⇒ XF_NOT_IMPLEMENTED（MILD）
    XfMat damp = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfTransient_ApplyDamping(ctx, nullptr, XF_HANDLE_NULL, XF_HANDLE_NULL,
                                          &damp), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_ApplyDamping(ctx, &cfg, XF_HANDLE_NULL, XF_HANDLE_NULL, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfTransient_ApplyDamping(ctx, &cfg, XF_HANDLE_NULL, XF_HANDLE_NULL, &damp),
                 XF_BAD_PARAM);      // Rayleigh 需要刚度与质量两个矩阵
    XfNewmarkConfig none = cfg;
    none.damping = XF_DAMP_NONE;
    XF_ASSERT_ST(XfTransient_ApplyDamping(ctx, &none, XF_HANDLE_NULL, XF_HANDLE_NULL, &damp),
                 XF_NOT_IMPLEMENTED);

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

    XfNewmarkConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfTransient_Defaults(&cfg));
    int32_t stepInfo = -1;
    XF_ASSERT_ST(XfTransient_Step(ctx, &cfg, 1.0, &stepInfo), XF_NOT_IMPLEMENTED);
    XfEnergyBalance eb{};
    std::memset(&eb, 0, sizeof(eb));
    XF_ASSERT_ST(XfTransient_AskEnergy(ctx, &eb), XF_NOT_IMPLEMENTED);

    XfAnalysis_Destroy(&ana);
}

/// 确定性：规格完全相同的两个分析 ⇒ 结果与故障**逐字节相同**
void CaseDeterminism()
{
    XfAnalysis anaA = XF_HANDLE_NULL;
    XfAnalysis anaB = XF_HANDLE_NULL;
    XfStep stepA = XF_HANDLE_NULL;
    XfStep stepB = XF_HANDLE_NULL;
    const XfStepSpec s = MakeTransientStep(1.0e-9, 0.0, 2);      // MININC
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaA, s, &stepA));
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&anaB, s, &stepB));

    XfStepResult resA{};
    XfStepResult resB{};
    std::memset(&resA, 0, sizeof(resA));
    std::memset(&resB, 0, sizeof(resB));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaA, &stepA, &resA));
    XF_ASSERT_OK(XfAnalysis_RunStep(&anaB, &stepB, &resB));
    XF_ASSERT_TRUE(std::memcmp(&resA, &resB, sizeof(resA)) == 0);

    const XfConvergeFault* faultA = nullptr;
    const XfConvergeFault* faultB = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&anaA, &faultA));
    XF_ASSERT_OK(XfSolver_AskFault(&anaB, &faultB));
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
    std::printf("=== XF 单元测试 · L8 Transient 族真实化（D-10 裁定 78）===\n");
    CaseDefaults();
    CaseRayleighFit();
    CaseVerdictOnConvergence();
    CaseFamilyWritesVerdictDirectly();
    CaseNonConvergedFault();
    CaseCrossStepNoCrosstalk();
    CaseStepStartReset();
    CaseCrossAnalysisIsolation();
    CasePrivateStateAccumulates();
    CaseFamilyNegative();
    CaseFamilyWithoutPrivateState();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Transient");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
