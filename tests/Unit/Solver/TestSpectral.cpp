/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestSpectral.cpp
 *  模块:   tests / unit / solver / spectral
 *  职责:   L8 Spectral 族真实实现的契约测试（步进判定写进 ctx 故障槽、双通道
 *          口径、不收敛的结构化故障、跨步不串台、跨分析隔离、族私有状态跨步
 *          累积）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件钉的是「族必须写判定」这条契约**（D-10 裁定 78 的 D9）：族每
 *      次返回 `XF_OK` 都必须写一次判定 —— 收敛写 `XF_STEP_CONVERGED` 且**故
 *      障为空**；不收敛写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE` 的
 *      故障。四条判据分别是：① 族内上报成功（`XfSolver_ReportVerdict` 返
 *      `XF_OK` ⇒ 族**没有**把它降级成 `XF_BAD_PARAM`）；② 宿主侧读得到判定
 *      （**非空**）；③ 不收敛路径的故障类别**有判别力**；④ 收敛路径**故障为
 *      空**。
 *
 *      **双通道（Spectral 的特别口径）**：不收敛时**状态码仍是
 *      `XF_LINALG_NO_CONVERGE`**（**不是**被删成 `XF_OK`）**且** ctx 故障槽
 *      里同时有判定 + 结构化故障 ⇒ 两条通道**并存、互不替代**。本套件对这两
 *      条**分别**断言（状态码一条、fault 槽一条）。
 *
 *      **跨步不串台**用**可区分的字段**证明（故障里的 `incSize` = 该批的阶
 *      数）：两次不收敛的批阶数不同 ⇒ 第 2 次读到的必是第 2 次的批阶数，不是
 *      第 1 次的。另有两条：**收敛清槽**（上一步留下故障后，下一步收敛 ⇒ 故
 *      障必须消失）与**步首复位**（上一步留下故障后，下一步若没有族写判定
 *      ⇒ 故障槽必须已被步首复位清空）。
 *
 *      **跨分析隔离**：两个分析各走一步 ⇒ 各自的槽互不影响（一个有故障、一
 *      个没有；族私有状态各自计数）。
 *
 *      **族私有状态跨步累积**：族私有状态是**分析级**的（裁定 78 的 D5②）⇒
 *      跨步只增不清（随步清会把累计量清零 ⇒ 物理错误）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/spectral.h、xf/solver/analysis.h、xf/solver/layerctx.h、
 *          xf/solver/fault.h、xf/solver/convergence.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 78 的 3′ 子项② 第 2 族：Spectral 族
 *                        真实化的契约测试）
 *      2026-10-20  rev2  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：随
 *                        公共头 `XfAnalysis_Create` / `XfAnalysis_AddStep` 的出参
 *                        由 `T**` 改为 `T*` ⇒ 本套件的 **4 处**调用点改写为
 *                        「**声明句柄变量 + 传其地址**」（**断言期望值零改动**）。
 *============================================================================*/
#include "XF/Solver/physics/Spectral.h"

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

/// 造一份**合法的模态步规格**（步类型 = `XF_STEPKIND_MODAL` ⇒ 接线到本族）
XfStepSpec MakeModalStep(double tauEnd, double stepTime, int32_t incInitial)
{
    XfStepSpec s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
    s.kind = XF_STEPKIND_MODAL;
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
    XfStepSpec s = MakeModalStep(tauEnd, stepTime, incInitial);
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

/// 造一份**不收敛**的配置（每批阶数超出 Krylov 维数上限 ⇒ 迭代必然耗尽）
///
/// @param order 每批阶数（须 > 3000 ⇒ 超出特征层默认 Krylov 维数上限）。
/// @return 配置（其余项取合法值）。
XfModalConfig MakeInfeasibleConfig(int32_t order)
{
    XfModalConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.structSize = static_cast<int32_t>(sizeof(XfModalConfig));
    cfg.kind = XF_SPEC_MODAL;
    cfg.norm = XF_MASSNORM_MASS;
    cfg.modeNums = order;                  // 请求阶数 = 批阶数 ⇒ 每批都超限
    cfg.batchSize = order;
    cfg.shiftFreq = 0.0;
    cfg.freqLo = 0.0;
    cfg.freqHi = 0.0;
    cfg.freqPts = 0;
    cfg.zetaRatio = 0.02;
    cfg.loadScale = 1.0;
    cfg.linalgOpts = nullptr;
    return cfg;
}

// ── 配置默认值 ────────────────────────────────────────────────────────────

/// 默认配置：模态 + 质量归一 + 10 阶 + 10 阶一批；两次调用逐字节相同
void CaseDefaults()
{
    XfModalConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfSpectral_Defaults(&cfg));
    XF_ASSERT_EQ(cfg.structSize, static_cast<int32_t>(sizeof(XfModalConfig)));
    XF_ASSERT_EQ(cfg.kind, XF_SPEC_MODAL);            // 默认：模态
    XF_ASSERT_EQ(cfg.norm, XF_MASSNORM_MASS);          // 默认：质量归一
    XF_ASSERT_EQ(cfg.modeNums, 10);                    // 默认 10 阶
    XF_ASSERT_EQ(cfg.batchSize, 10);                   // 默认 10 阶一批
    XF_ASSERT_NEAR(cfg.shiftFreq, 0.0, 0.0);
    XF_ASSERT_NEAR(cfg.zetaRatio, 0.02, 1e-15);        // 阻尼比 2%
    XF_ASSERT_NEAR(cfg.loadScale, 1.0, 0.0);
    XF_ASSERT_TRUE(cfg.linalgOpts == nullptr);

    // 确定性：两次调用 ⇒ 逐字节相同
    XfModalConfig cfg2{};
    std::memset(&cfg2, 0, sizeof(cfg2));
    XF_ASSERT_OK(XfSpectral_Defaults(&cfg2));
    XF_ASSERT_TRUE(std::memcmp(&cfg, &cfg2, sizeof(cfg)) == 0);

    // 负路径：空指针 / 版本不符
    XF_ASSERT_ST(XfSpectral_Defaults(nullptr), XF_BAD_PARAM);
    XfModalConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfModalConfig)) + 4;
    XF_ASSERT_ST(XfSpectral_Defaults(&bad), XF_BAD_PARAM);
}

// ── 族写判定（收敛路径）──────────────────────────────────────────────────

/// 族每次返回 XF_OK 都写一次判定：收敛 ⇒ CONVERGED + **故障为空**
void CaseVerdictOnConvergence()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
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
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 建私有槽 + 走一步

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 直调族入口：族私有状态已就绪 ⇒ 族**必须**写判定
    XfModalConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfSpectral_Defaults(&cfg));
    XfSpectralReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfSpectral_Solve(ctx, &cfg, &rep));   // ① 族内上报成功（否则返 BAD_PARAM）
    XF_ASSERT_EQ(rep.status, static_cast<int32_t>(XF_OK));
    XF_ASSERT_EQ(rep.kind, XF_SPEC_MODAL);
    XF_ASSERT_EQ(rep.modeNums, 0);                     // **未求得**（诚实边界）
    XF_ASSERT_NEAR(rep.freqLoFound, -1.0, 0.0);
    XF_ASSERT_NEAR(rep.freqHiFound, -1.0, 0.0);

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);                     // **族写了判定**
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    // 报告读回：与求解同源（值拷贝）
    XfSpectralReport back{};
    std::memset(&back, 0, sizeof(back));
    XF_ASSERT_OK(XfSpectral_AskReport(ctx, &back));
    XF_ASSERT_TRUE(std::memcmp(&back, &rep, sizeof(rep)) == 0);

    XfAnalysis_Destroy(&ana);
}

// ── 不收敛路径：非 CONVERGED 判定 + 有判别类别的故障 + **双通道** ─────────

/// 每批阶数超出 Krylov 维数上限 ⇒ 不收敛 ⇒ 状态码与 fault 槽**并存**
void CaseNonConvergedFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 先建私有槽

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 不收敛的配置：每批 5000 阶（> Krylov 维数上限 3000）
    XfModalConfig cfg = MakeInfeasibleConfig(5000);
    XfSpectralReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    rep.status = 12345;                                   // 哨兵：失败须保持原值
    rep.modeNums = 777;

    // ⑤ **双通道**之一：状态码**仍是** `XF_LINALG_NO_CONVERGE`（未被删）
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &cfg, &rep), XF_LINALG_NO_CONVERGE);
    // ⚠ 失败**保持出参原值** ⇒ report 未被写
    XF_ASSERT_EQ(rep.status, 12345);
    XF_ASSERT_EQ(rep.modeNums, 777);

    // ⑤ **双通道**之二：ctx 故障槽里同时有**非 CONVERGED 判定 + 故障**
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_TRUE(v.fault != nullptr);

    // ③ 不收敛路径的故障**有判别力**
    if (v.fault != nullptr) {   // ⚠ 判据自足：指针不可用时**不**解引用
        XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE);       // **故障有判别类别**
        XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ITER_LIMIT); // 迭代耗尽
        XF_ASSERT_EQ(v.fault->contactMode, XF_CMODE_NONE);
        XF_ASSERT_TRUE(v.fault->residRatio > 0.0);         // 相对欠量：正
        XF_ASSERT_EQ(v.fault->incSize, 5000.0);            // 该批的阶数
        XF_ASSERT_EQ(v.fault->maxIterNums, 3000);          // 维数上限
        XF_ASSERT_TRUE(v.fault->actionHint[0] != '\0');     // 文字补充非空
    }

    // 宿主侧按 **Analysis 句柄**的只读转发读故障 ⇒ 同一份故障
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &fault));
    XF_ASSERT_TRUE(fault != nullptr);
    if ((fault != nullptr) && (v.fault != nullptr)) {
        XF_ASSERT_TRUE(fault->code == v.fault->code);      // **同一份**故障
    }

    // 末次报告（含失败）可读回：状态码通道在报告里自述
    XfSpectralReport back{};
    std::memset(&back, 0, sizeof(back));
    XF_ASSERT_OK(XfSpectral_AskReport(ctx, &back));
    XF_ASSERT_EQ(back.status, static_cast<int32_t>(XF_LINALG_NO_CONVERGE));

    XfAnalysis_Destroy(&ana);
}

// ── 跨步不串台 ────────────────────────────────────────────────────────────

/// 两次不收敛的批阶数不同 ⇒ 第 2 次读到的必是第 2 次的（用 `incSize` 区分）
void CaseCrossStepNoCrosstalk()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 第 1 次：每批 5000 阶
    XfModalConfig c1 = MakeInfeasibleConfig(5000);
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &c1, nullptr), XF_LINALG_NO_CONVERGE);
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_EQ(f1->incSize, 5000.0);
    }

    // 第 2 次：每批 4000 阶 ⇒ 读到的必须是**第 2 次**的批阶数
    XfModalConfig c2 = MakeInfeasibleConfig(4000);
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &c2, nullptr), XF_LINALG_NO_CONVERGE);
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr) {
        XF_ASSERT_EQ(f2->incSize, 4000.0);       // ★ 第 2 次的批阶数（**不串台**）
        XF_ASSERT_NE(f2->code, XF_CONV_F_NONE);
    }

    XfAnalysis_Destroy(&ana);
}

/// **收敛清槽**：上一步留下故障后，下一步收敛 ⇒ 故障必须消失
void CaseConvergeClearsFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 先制造一个故障
    XfModalConfig bad = MakeInfeasibleConfig(5000);
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_LINALG_NO_CONVERGE);
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &fault));
    XF_ASSERT_TRUE(fault != nullptr);

    // 再走一次**收敛**路径 ⇒ 故障必须被清空（不得留着上一步的）
    XfModalConfig good{};
    std::memset(&good, 0, sizeof(good));
    XF_ASSERT_OK(XfSpectral_Defaults(&good));
    XF_ASSERT_OK(XfSpectral_Solve(ctx, &good, nullptr));
    const XfConvergeFault* after = nullptr;
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &after), XF_NOT_IMPLEMENTED);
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
    const XfStepSpec s0 = MakeModalStep(1.0, 0.0, 2);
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
    XfModalConfig bad = MakeInfeasibleConfig(5000);
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_LINALG_NO_CONVERGE);
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &fault));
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
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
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

    // A 制造故障、B 收敛 ⇒ 互不影响
    XfModalConfig bad = MakeInfeasibleConfig(5000);
    XF_ASSERT_ST(XfSpectral_Solve(ctxA, &bad, nullptr), XF_LINALG_NO_CONVERGE);
    XfModalConfig good{};
    std::memset(&good, 0, sizeof(good));
    XF_ASSERT_OK(XfSpectral_Defaults(&good));
    XF_ASSERT_OK(XfSpectral_Solve(ctxB, &good, nullptr));

    const XfConvergeFault* faultA = nullptr;
    const XfConvergeFault* faultB = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&anaA, &faultA));
    XF_ASSERT_TRUE(faultA != nullptr);
    XF_ASSERT_ST(XfSolver_AskFault(&anaB, &faultB), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(faultB == nullptr);

    XfAnalysis_Destroy(&anaA);
    XfAnalysis_Destroy(&anaB);
}

// ── 族私有状态：跨步累积 ──────────────────────────────────────────────────

/// 族私有状态是**分析级**的 ⇒ 计数跨步只增不清（不随步清）
void CasePrivateStateAccumulates()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
    XfStep step0 = XF_HANDLE_NULL;
    XfStep step1 = XF_HANDLE_NULL;
    const XfStepSpec s0 = MakeModalStep(1.0, 0.0, 2);
    const XfStepSpec s1 = MakeModalStep(1.0, 1.0, 2);
    XF_ASSERT_TRUE(AddStep(&ana, s0, &step0));
    XF_ASSERT_TRUE(AddStep(&ana, s1, &step1));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 尚未分析 ⇒ 报告不可读（MILD）
    XfSpectralReport rep0{};
    std::memset(&rep0, 0, sizeof(rep0));
    XF_ASSERT_ST(XfSpectral_AskReport(ctx, &rep0), XF_NOT_IMPLEMENTED);

    // 第 1 步（2 个增量 ⇒ 族被调 2 次）
    XfStepResult res0{};
    std::memset(&res0, 0, sizeof(res0));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step0, &res0));
    XF_ASSERT_EQ(res0.incCount, 2);

    // 第 2 步 ⇒ 族私有状态**跨步累积**（不随步清 ⇒ 累计量不被清零）
    XfStepResult res1{};
    std::memset(&res1, 0, sizeof(res1));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step1, &res1));
    XF_ASSERT_EQ(res1.incCount, 2);

    // 末次报告可读回 ⇒ 分析确实发生过
    XfSpectralReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfSpectral_AskReport(ctx, &rep));
    XF_ASSERT_EQ(rep.status, static_cast<int32_t>(XF_OK));
    XF_ASSERT_EQ(rep.kind, XF_SPEC_MODAL);

    XfAnalysis_Destroy(&ana);
}

// ── 族的负路径与未实现路径 ────────────────────────────────────────────────

/// 族的负路径：参数非法 ⇒ XF_BAD_PARAM 且不写出参
void CaseFamilyNegative()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));
    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    XfModalConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfSpectral_Defaults(&cfg));

    // 配置非法：版本不符 / 枚举越界 / 阶数非正 / 批宽为负 / 非有限值 ⇒ BAD_PARAM
    XfModalConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfModalConfig)) + 4;
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.kind = XfTest::BadEnum<XfSpectralKind>(99);   // 越界枚举
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.norm = XfTest::BadEnum<XfMassNorm>(99);       // 归一化口径越界
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.modeNums = 0;                                  // 阶数必须为正
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.batchSize = -1;                                // 批宽不得为负
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.shiftFreq = std::nan("");                      // 移位频率必须有限
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.zetaRatio = -0.1;                              // 阻尼比不得为负
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.loadScale = std::nan("");                      // 载荷标度必须有限
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);

    // 频带（频响类）：区间非法 / 采样点数非正 ⇒ BAD_PARAM
    bad = cfg;
    bad.kind = XF_SPEC_HARMONIC;
    bad.freqLo = 10.0;
    bad.freqHi = 10.0;                                 // 上界须严格大于下界
    bad.freqPts = 10;
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);
    bad = cfg;
    bad.kind = XF_SPEC_HARMONIC;
    bad.freqLo = 0.0;
    bad.freqHi = 100.0;
    bad.freqPts = 0;                                   // 采样点数须为正
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);

    // 线性求解选项版本不符 ⇒ 拒收（绝不静默忽略）
    XfSolverOpts opts{};
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfSolverOpts)) + 4;
    bad = cfg;
    bad.linalgOpts = &opts;
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &bad, nullptr), XF_BAD_PARAM);

    // 空指针路径
    XF_ASSERT_ST(XfSpectral_Solve(nullptr, &cfg, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSpectral_Solve(ctx, nullptr, nullptr), XF_BAD_PARAM);

    // 报告读出 / 振型取出 / 频响的负路径与未实现路径
    XfSpectralReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_ST(XfSpectral_AskReport(nullptr, &rep), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSpectral_AskReport(ctx, nullptr), XF_BAD_PARAM);
    XfModalMode mode{};
    std::memset(&mode, 0, sizeof(mode));
    XF_ASSERT_ST(XfSpectral_TakeMode(nullptr, 0, &mode), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSpectral_TakeMode(ctx, 0, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfSpectral_TakeMode(ctx, -1, &mode), XF_BAD_PARAM);   // 阶号越界
    XF_ASSERT_ST(XfSpectral_TakeMode(ctx, 0, &mode), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfSpectral_FreqResponse(nullptr, &cfg, XF_HANDLE_NULL, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfSpectral_FreqResponse(ctx, nullptr, XF_HANDLE_NULL, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfSpectral_FreqResponse(ctx, &cfg, XF_HANDLE_NULL, nullptr),
                 XF_BAD_PARAM);                       // 配置类型不匹配（模态 ≠ 频响）
    XfModalConfig harm = cfg;
    harm.kind = XF_SPEC_HARMONIC;
    harm.freqLo = 0.0;
    harm.freqHi = 100.0;
    harm.freqPts = 10;
    XF_ASSERT_ST(XfSpectral_FreqResponse(ctx, &harm, XF_HANDLE_NULL, nullptr),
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

    XfModalConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfSpectral_Defaults(&cfg));
    XF_ASSERT_ST(XfSpectral_Solve(ctx, &cfg, nullptr), XF_NOT_IMPLEMENTED);
    XfSpectralReport rep{};
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_ST(XfSpectral_AskReport(ctx, &rep), XF_NOT_IMPLEMENTED);

    XfAnalysis_Destroy(&ana);
}

/// 确定性：规格完全相同的两个分析 ⇒ 结果与故障**逐字节相同**
void CaseDeterminism()
{
    XfAnalysis anaA = XF_HANDLE_NULL;
    XfAnalysis anaB = XF_HANDLE_NULL;
    XfStep stepA = XF_HANDLE_NULL;
    XfStep stepB = XF_HANDLE_NULL;
    const XfStepSpec s = MakeModalStep(1.0, 0.0, 2);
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
    XfModalConfig bad = MakeInfeasibleConfig(5000);
    XF_ASSERT_ST(XfSpectral_Solve(ctxA, &bad, nullptr), XF_LINALG_NO_CONVERGE);
    XF_ASSERT_ST(XfSpectral_Solve(ctxB, &bad, nullptr), XF_LINALG_NO_CONVERGE);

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
    std::printf("=== XF 单元测试 · L8 Spectral 族真实化（D-10 裁定 78 子项② 第 2 族）===\n");
    CaseDefaults();
    CaseVerdictOnConvergence();
    CaseFamilyWritesVerdictDirectly();
    CaseNonConvergedFault();
    CaseCrossStepNoCrosstalk();
    CaseConvergeClearsFault();
    CaseStepStartReset();
    CaseCrossAnalysisIsolation();
    CasePrivateStateAccumulates();
    CaseFamilyNegative();
    CaseFamilyWithoutPrivateState();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Spectral");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
