/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestFluid.cpp
 *  模块:   tests / unit / solver / fluid
 *  职责:   L8 Fluid 族真实实现的契约测试（步进判定写进 ctx 故障槽、Fluid 自有
 *          的「迭代预算可行性」判据、结构化故障、跨步不串台、跨分析隔离、族私
 *          有状态跨步累积）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件钉的是「族必须写判定」这条契约**（D-10 裁定 78 的 D9 · 裁定
 *      108）：族每次返回 `XF_OK` 都必须写一次判定 —— 收敛写 `XF_STEP_CONVERGED`
 *      且**故障为空**；不收敛写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE`
 *      的故障。四条判据：① 族内上报成功（`XfSolver_ReportVerdict` 返 `XF_OK`
 *      ⇒ 族**没有**把它降级成 `XF_BAD_PARAM`）；② 宿主侧读得到判定（**非空**）；
 *      ③ 不收敛路径的故障类别**有判别力**；④ 收敛路径**故障为空**。
 *
 *      **Fluid 自有的两条不收敛路径**（**不照抄别族**）：① **PISO 源项修正级数缺
 *      失**（`isoNums = 0` ⇒ 压力源项修正恒不发生 ⇒ 推进**在方案上不可行**）⇒
 *      类别 `XF_CONV_F_ITER_LIMIT` · 动作 `XF_ACT_FIX_MODEL`（**改配置**；减小
 *      步长无用 ⇒ **不是** Transient 的 `REDUCE_STEP`）；② **单次推进的外迭代总
 *      量超内核上限** ⇒ 推进**在工作预算上不可行** ⇒ 类别 `XF_CONV_F_ITER_LIMIT`
 *      · 动作 `XF_ACT_REDUCE_STEP`（**减小增量数确实能推进** ⇒ 执行性）⇒ 两条
 *      路径的**动作不同** ⇒ 与 `Transient` · `Heat` **均不同类**。⚠ **判据性质**：
 *      本族**无场** ⇒ 流体方程**不被求解** ⇒ 无残差可判 ⇒ 两条判据都是**迭代/
 *      工作可行性**类，**不是**物理残差判据。
 *
 *      **跨步不串台**用**可区分字段**证明（故障里的 `incSize` = 该次推进的增量
 *      数）：两次失败的增量数不同 ⇒ 第 2 次读到的必是第 2 次的；另有**收敛清槽**
 *      与**步首复位**两条。**跨分析隔离**：两个分析各走一步 ⇒ 各自的槽互不影响。
 *      **族私有状态跨步累积**：族私有状态是**分析级**的（裁定 78 的 D5②）⇒ 跨步
 *      只增不清 ⇒ 故障里的 `tryNums` 逐次递增 ⇒ 随步清零就会被本套件抓到。
 *
 *      **⚠ 接线依赖（负责人同批做）**：本套件用**编排路径**建族私有槽 ⇒ 需要
 *      `Analysis.cpp` 的 `XF_STEPKIND_FLUID` 分派已接线；且 `Fluid/Stub.cpp` 须在
 *      **同批删除**（否则链接期重复定义）—— 与另三族**同款**。
 *  依赖:   xf/solver/fluid.h、xf/solver/analysis.h、xf/solver/layerctx.h、
 *          xf/solver/fault.h、xf/solver/convergence.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过

 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 108 的 3′ 子项② 第 4 族：Fluid 族
 *                        真实化的契约测试）
 *============================================================================*/
#include "XF/Solver/physics/Fluid.h"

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

/// 造一份**合法的流体步规格**（步类型 = `XF_STEPKIND_FLUID` ⇒ 接线到本族）
XfStepSpec MakeFluidStep(double tauEnd, double stepTime, int32_t incInitial)
{
    XfStepSpec s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
    s.kind = XF_STEPKIND_FLUID;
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
    XfStepSpec s = MakeFluidStep(tauEnd, stepTime, incInitial);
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

/// 造一份**合法的流体配置**（默认值 + 显式尺寸）
XfFvConfig MakeConfig()
{
    XfFvConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    if (XfFluid_Defaults(&cfg) != XF_OK) {
        return cfg;
    }
    return cfg;
}

/// 造一份**PISO 源项修正级数缺失**的配置（判据 ①：推进在方案上不可行）
///
/// ⚠ 参数**合法**（`isoNums = 0` 是合法的级数）⇒ 走**判定 + 故障**通道。
XfFvConfig MakePisoNoLevelConfig()
{
    XfFvConfig cfg = MakeConfig();
    cfg.coupling = XF_PC_PISO;
    cfg.isoNums = 0;
    return cfg;
}

/// 造一份**外迭代上限极大**的配置（配合超大的 `steps` ⇒ 判据 ② 的工作量溢出）
///
/// ⚠ `steps` × `outerIter` 的乘积必须能装进 `int64`（否则先撞上**容量溢出**
///   路径 ⇒ 返 `XF_OVERFLOW`）⇒ 这里只把 `outerIter` 顶到 `int32` 上限。
XfFvConfig MakeHugeOuterIterConfig()
{
    XfFvConfig cfg = MakeConfig();
    cfg.coupling = XF_PC_PISO;
    cfg.isoNums = 2147483647;              // int32 上限
    cfg.outerIter = 2147483647;            // int32 上限
    return cfg;
}

// ── 配置默认值 ────────────────────────────────────────────────────────────

/// 默认配置：不可压 + SIMPLEC + 层流 + 单相；两次调用逐字节相同
void CaseDefaults()
{
    XfFvConfig cfg{};
    std::memset(&cfg, 0, sizeof(cfg));
    XF_ASSERT_OK(XfFluid_Defaults(&cfg));
    XF_ASSERT_EQ(cfg.structSize, static_cast<int32_t>(sizeof(XfFvConfig)));
    XF_ASSERT_EQ(cfg.model, static_cast<int32_t>(XF_FLUID_INCOMPRESSIBLE));
    XF_ASSERT_EQ(cfg.coupling, static_cast<int32_t>(XF_PC_SIMPLEC));
    XF_ASSERT_EQ(cfg.turb, static_cast<int32_t>(XF_TURB_LAMINAR));
    XF_ASSERT_EQ(cfg.multiphase, static_cast<int32_t>(XF_MP_SINGLE));
    XF_ASSERT_EQ(cfg.compNums, 1);
    XF_ASSERT_EQ(cfg.energyOn, 0);
    XF_ASSERT_EQ(cfg.gravOn, 0);
    XF_ASSERT_NEAR(cfg.density, 1.0e3, 0.0);
    XF_ASSERT_NEAR(cfg.bulkModul, 2.2e9, 0.0);
    XF_ASSERT_NEAR(cfg.gravity[2], -9.80665, 1e-12);
    XF_ASSERT_NEAR(cfg.relaxU, 0.7, 0.0);
    XF_ASSERT_NEAR(cfg.relaxP, 0.3, 0.0);
    XF_ASSERT_EQ(cfg.isoNums, 2);
    XF_ASSERT_EQ(cfg.outerIter, 20);
    XF_ASSERT_TRUE(cfg.linalgOpts == nullptr);

    // 确定性：两次调用 ⇒ 逐字节相同
    XfFvConfig cfg2{};
    std::memset(&cfg2, 0, sizeof(cfg2));
    XF_ASSERT_OK(XfFluid_Defaults(&cfg2));
    XF_ASSERT_TRUE(std::memcmp(&cfg, &cfg2, sizeof(cfg)) == 0);

    // 负路径：空指针 / 版本不符
    XF_ASSERT_ST(XfFluid_Defaults(nullptr), XF_BAD_PARAM);
    XfFvConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfFvConfig)) + 4;
    XF_ASSERT_ST(XfFluid_Defaults(&bad), XF_BAD_PARAM);

    // ⚠ **版本字段填 0 也接受**（出参入口填自己的尺寸）：族内其它入口对
    //   「未填尺寸」的容忍度须一致 ⇒ 这里钉住「0 被接受」。
    XfFvConfig zero{};
    std::memset(&zero, 0, sizeof(zero));
    XF_ASSERT_OK(XfFluid_Defaults(&zero));
    XF_ASSERT_EQ(zero.structSize, static_cast<int32_t>(sizeof(XfFvConfig)));
}

// ── 湍流模型注册表 ────────────────────────────────────────────────────────

/// 注册 / 查询 / 负路径；⚠ 本套件中**没有**任何其它用例注册 `XF_TURB_KW_SST`
///   ⇒ 它保持未注册 ⇒ 「未注册 ⇒ NOT_IMPLEMENTED」这条判据可查。
void CaseTurbulenceRegistry()
{
    // 层流：nEq 必为 0
    XfTurbulenceVtable lam{};
    std::memset(&lam, 0, sizeof(lam));
    lam.structSize = static_cast<int32_t>(sizeof(XfTurbulenceVtable));
    lam.kind = XF_TURB_LAMINAR;
    lam.nEq = 0;
    lam.eddyVisc = 0;
    lam.nearWall = 0;
    lam.ctx = nullptr;
    XF_ASSERT_OK(XfFluid_RegisterTurbulence(&lam));

    // 查询 ⇒ 拿到**同一份**能力表（只读视图）
    const XfTurbulenceVtable* got = nullptr;
    XF_ASSERT_OK(XfFluid_AskTurbulence(XF_TURB_LAMINAR, &got));
    XF_ASSERT_TRUE(got != nullptr);
    if (got != nullptr) {
        XF_ASSERT_EQ(got->kind, static_cast<int32_t>(XF_TURB_LAMINAR));
        XF_ASSERT_EQ(got->nEq, 0);
    }

    // 同族重复注册 ⇒ BAD_PARAM（头注的契约）
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(&lam), XF_BAD_PARAM);

    // k-ε：nEq 必为 2
    XfTurbulenceVtable ke{};
    std::memset(&ke, 0, sizeof(ke));
    ke.structSize = static_cast<int32_t>(sizeof(XfTurbulenceVtable));
    ke.kind = XF_TURB_STD_KE;
    ke.nEq = 2;
    ke.eddyVisc = 1;
    ke.nearWall = 0;
    XF_ASSERT_OK(XfFluid_RegisterTurbulence(&ke));
    // nEq 与模型族不符 ⇒ BAD_PARAM
    XfTurbulenceVtable badKe = ke;
    badKe.nEq = 3;
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(&badKe), XF_BAD_PARAM);

    // 用户模型：nEq 由模型自身决定 ⇒ **不校验**
    XfTurbulenceVtable usr{};
    std::memset(&usr, 0, sizeof(usr));
    usr.structSize = static_cast<int32_t>(sizeof(XfTurbulenceVtable));
    usr.kind = XF_TURB_USER;
    usr.nEq = 7;                            // 任意值都接受
    XF_ASSERT_OK(XfFluid_RegisterTurbulence(&usr));

    // 负路径：空指针 / 版本不符 / 模型族越界 / 开关值非 0-1
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(nullptr), XF_BAD_PARAM);
    XfTurbulenceVtable bad = lam;
    bad.structSize = static_cast<int32_t>(sizeof(XfTurbulenceVtable)) + 4;
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(&bad), XF_BAD_PARAM);
    bad = lam;
    bad.kind = XfTest::BadEnum<XfTurbulenceKind>(99);
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(&bad), XF_BAD_PARAM);
    bad = lam;
    bad.eddyVisc = 7;
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(&bad), XF_BAD_PARAM);
    bad = lam;
    bad.nearWall = 7;
    XF_ASSERT_ST(XfFluid_RegisterTurbulence(&bad), XF_BAD_PARAM);

    // 查询的负路径：空指针 / 越界 / 未注册
    XF_ASSERT_ST(XfFluid_AskTurbulence(XF_TURB_LAMINAR, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_AskTurbulence(XfTest::BadEnum<XfTurbulenceKind>(99), &got),
                 XF_BAD_PARAM);
    const XfTurbulenceVtable* none = nullptr;
    XF_ASSERT_ST(XfFluid_AskTurbulence(XF_TURB_KW_SST, &none), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(none == nullptr);        // 失败不写出参
}

// ── 族写判定（收敛路径）──────────────────────────────────────────────────

/// 族每次返回 XF_OK 都写一次判定：收敛 ⇒ CONVERGED + **故障为空**
void CaseVerdictOnConvergence()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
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
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 建私有槽 + 走一步

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 直调族入口：族私有状态已就绪 ⇒ 族**必须**写判定
    const XfFvConfig cfg = MakeConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 1));   // ① 族内上报成功（否则返 BAD_PARAM）

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);                     // **族写了判定**
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.hasFault, 0);
    XF_ASSERT_TRUE(v.fault == nullptr);

    XfAnalysis_Destroy(&ana);
}

// ── 不收敛路径 ①：PISO 源项修正级数缺失（模型病态 ⇒ 改配置）──────────────

/// 判据 ①：PISO + `isoNums = 0` ⇒ 压力源项修正恒不发生 ⇒ 推进在方案上不可行
void CasePisoLevelFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));   // 先建私有槽

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakePisoNoLevelConfig();
    // ★ 不收敛 ⇒ **返 XF_OK**（不返状态码）⇒ 族内上报成功
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 1));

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
        XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ITER_LIMIT);
        XF_ASSERT_EQ(v.fault->action, XF_ACT_FIX_MODEL);   // ★ 模型病态 ⇒ 改配置
        XF_ASSERT_NE(v.fault->action, XF_ACT_REDUCE_STEP); // ★ 不是执行性
        XF_ASSERT_EQ(v.fault->contactMode, XF_CMODE_NONE);
        XF_ASSERT_GT(v.fault->residRatio, 0.0);            // 相对欠量：正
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

// ── 不收敛路径 ②：单次推进的外迭代总量超上限（执行性 ⇒ 减小步长能推进）──

/// 判据 ②：`steps` × `outerIter` 超出内核单次上限 ⇒ 推进在工作预算上不可行
void CaseWorkBudgetFault()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakeConfig();   // outerIter = 20 ⇒ 100000 增量 ⇒ 2e6 轮
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 100000));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_NE(v.outcome, static_cast<int32_t>(XF_STEP_CONVERGED));
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION));
    XF_ASSERT_EQ(v.hasFault, 1);

    if (v.fault != nullptr) {
        XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE);
        XF_ASSERT_EQ(v.fault->code, XF_CONV_F_ITER_LIMIT);
        XF_ASSERT_EQ(v.fault->action, XF_ACT_REDUCE_STEP);   // ★ 执行性
        XF_ASSERT_NE(v.fault->action, XF_ACT_FIX_MODEL);      // ★ 不是模型病态
        XF_ASSERT_GT(v.fault->residRatio, 0.0);               // 相对超出量：正
        XF_ASSERT_NEAR(v.fault->incSize, 100000.0, 1e-9);      // 本次的增量数
        XF_ASSERT_TRUE(v.fault->actionHint[0] != '\0');
    }

    XfAnalysis_Destroy(&ana);
}

/// **工作量溢出**（乘积装不进 `int64`）⇒ 状态码 `XF_OVERFLOW`（**不是**不收敛）
void CaseWorkOverflow()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakeHugeOuterIterConfig();
    XF_ASSERT_ST(XfFluid_Solve(ctx, &cfg, 2147483647), XF_OVERFLOW);

    XfAnalysis_Destroy(&ana);
}

// ── 跨步不串台 ────────────────────────────────────────────────────────────

/// 两次失败的增量数不同 ⇒ 第 2 次读到的必是第 2 次的（用 `incSize` 区分）
void CaseCrossStepNoCrosstalk()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakeConfig();

    // 第 1 次：100000 增量 ⇒ 超工作预算 ⇒ 故障
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 100000));
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_NEAR(f1->incSize, 100000.0, 1e-9);
        XF_ASSERT_GE(f1->tryNums, 1);            // 累计尝试次数（族私有状态口径）
    }
    // ⚠ 故障视图是**槽内的活指针**（`XfSolver_AskFaultCtx` 返回只读视图）⇒
    //   下一次族调用会**覆盖**它 ⇒ 跨次比较必须先**值拷贝**。
    const int64_t try1 = (f1 != nullptr) ? f1->tryNums : 0;

    // 第 2 次：60000 增量（= 1.2e6 轮 > 上限）⇒ 读到的必须是**第 2 次**的
    // （**不串台**）
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 60000));
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr) {
        XF_ASSERT_NEAR(f2->incSize, 60000.0, 1e-9);  // ★ 第 2 次的增量数
        XF_ASSERT_NE(f2->code, XF_CONV_F_NONE);
        XF_ASSERT_EQ(f2->action, XF_ACT_REDUCE_STEP);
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
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 先制造一个故障
    const XfFvConfig bad = MakePisoNoLevelConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctx, &bad, 1));
    const XfConvergeFault* fault = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &fault));
    XF_ASSERT_TRUE(fault != nullptr);

    // 再走一次**收敛**路径 ⇒ 故障必须被清空（不得留着上一步的）
    const XfFvConfig good = MakeConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctx, &good, 1));
    const XfConvergeFault* after = nullptr;
    XF_ASSERT_ST(XfSolver_AskFaultCtx(ctx, &after), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(after == nullptr);

    XfAnalysis_Destroy(&ana);
}

/// **步首复位**：上一步留下故障后，下一步若没有族写判定 ⇒ 故障槽必须已清空
void CaseStepStartReset()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
    XfStep step0 = XF_HANDLE_NULL;
    XfStep step1 = XF_HANDLE_NULL;
    const XfStepSpec s0 = MakeFluidStep(1.0, 0.0, 2);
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
    const XfFvConfig bad = MakePisoNoLevelConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctx, &bad, 1));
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
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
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
    const XfFvConfig bad = MakePisoNoLevelConfig();
    const XfFvConfig good = MakeConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctxA, &bad, 1));
    XF_ASSERT_OK(XfFluid_Solve(ctxB, &good, 1));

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
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakeConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 100000));
    const XfConvergeFault* f1 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f1));
    XF_ASSERT_TRUE(f1 != nullptr);
    if (f1 != nullptr) {
        XF_ASSERT_GE(f1->tryNums, 1);            // 累计尝试次数（族私有状态口径）
    }
    // ⚠ 故障视图是**槽内的活指针** ⇒ 跨次比较必须先**值拷贝**。
    const int64_t try1 = (f1 != nullptr) ? f1->tryNums : 0;

    // 第 2 次 ⇒ **累计**尝试次数递增（族私有状态**不随步清**）
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 100000));
    const XfConvergeFault* f2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f2));
    XF_ASSERT_TRUE(f2 != nullptr);
    if (f2 != nullptr) {
        // ★ 累计（若随步清 ⇒ 两次读数相同 ⇒ 此断言变红）
        XF_ASSERT_EQ(f2->tryNums, try1 + 1);
    }

    // 第 3 次 ⇒ 继续累计
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 100000));
    const XfConvergeFault* f3 = nullptr;
    XF_ASSERT_OK(XfSolver_AskFaultCtx(ctx, &f3));
    XF_ASSERT_TRUE(f3 != nullptr);
    if (f3 != nullptr) {
        XF_ASSERT_EQ(f3->tryNums, try1 + 2);   // ★ 累计
    }

    XfAnalysis_Destroy(&ana);
}

// ── 读出口：迭代统计（残差**不可知 ⇒ 报 0**）────────────────────────────

/// `XfFluid_AskResidual`：残差**不可算** ⇒ 报 0（**不是「测得为 0」**）；
///   可读的是**外迭代轮数**与**末次判定**。
void CaseAskResidual()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    // 直调：3 增量 × 5 轮外迭代 = 15 轮 ⇒ 迭代统计可查
    XfFvConfig cfg = MakeConfig();
    cfg.outerIter = 5;
    XF_ASSERT_OK(XfFluid_Solve(ctx, &cfg, 3));

    double mass = -1.0;
    double energy = -1.0;
    int32_t outerUsed = -1;
    int32_t converged = -1;
    XF_ASSERT_OK(XfFluid_AskResidual(ctx, &mass, &energy, &outerUsed, &converged));
    XF_ASSERT_NEAR(mass, 0.0, 0.0);              // 不可知 ⇒ 报 0（不编造）
    XF_ASSERT_NEAR(energy, 0.0, 0.0);
    XF_ASSERT_EQ(outerUsed, 15);                 // 3 增量 × 5 轮
    XF_ASSERT_EQ(converged, 1);

    // 负路径：空指针
    XF_ASSERT_ST(XfFluid_AskResidual(nullptr, &mass, &energy, &outerUsed, &converged),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_AskResidual(ctx, nullptr, &energy, &outerUsed, &converged),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_AskResidual(ctx, &mass, nullptr, &outerUsed, &converged),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_AskResidual(ctx, &mass, &energy, nullptr, &converged),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_AskResidual(ctx, &mass, &energy, &outerUsed, nullptr),
                 XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
}

/// 「尚未推进」⇒ MILD 未实现（**不是**失败）且不写出参
void CaseAskResidualBeforeSolve()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_OK(XfAnalysis_Create(&spec, &ana));
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    double mass = -1.0;
    double energy = -1.0;
    int32_t outerUsed = -1;
    int32_t converged = -1;
    XF_ASSERT_ST(XfFluid_AskResidual(ctx, &mass, &energy, &outerUsed, &converged),
                 XF_NOT_IMPLEMENTED);
    XF_ASSERT_NEAR(mass, -1.0, 0.0);              // 失败不写出参
    XF_ASSERT_NEAR(energy, -1.0, 0.0);
    XF_ASSERT_EQ(outerUsed, -1);
    XF_ASSERT_EQ(converged, -1);

    XfAnalysis_Destroy(&ana);
}

// ── 控制体：本入口当前**未实现**（无网格通道）────────────────────────────

/// `XfFluid_BuildCells` ⇒ 明确未实现（MILD）且**不写出参**
/// ⚠ 诚实边界：控制体几何需要网格取值通道 ⇒ 公共面没有 ⇒ 不可算。
void CaseBuildCellsNotImplemented()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakeConfig();
    XfFvCell cells[2];
    std::memset(cells, 0, sizeof(cells));
    int64_t cellNums = 12345;
    XF_ASSERT_ST(XfFluid_BuildCells(ctx, &cfg, cells, &cellNums), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(cellNums, 12345);               // 失败不写出参
    XF_ASSERT_NEAR(cells[0].vol, 0.0, 0.0);      // 失败不写出参（**不造假控制体**）

    // 负路径：空指针 / 版本不符
    XF_ASSERT_ST(XfFluid_BuildCells(nullptr, &cfg, cells, &cellNums), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_BuildCells(ctx, nullptr, cells, &cellNums), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_BuildCells(ctx, &cfg, nullptr, &cellNums), XF_BAD_PARAM);
    XfFvConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfFvConfig)) + 4;
    XF_ASSERT_ST(XfFluid_BuildCells(ctx, &bad, cells, &cellNums), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
}

// ── 族的负路径 ────────────────────────────────────────────────────────────

/// 族的负路径：参数非法 ⇒ XF_BAD_PARAM 且不写出参
void CaseFamilyNegative()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XfStep step = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
    XF_ASSERT_TRUE(MakeAnalysisWithStep(&ana, s, &step));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &step, &res));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));

    const XfFvConfig cfg = MakeConfig();

    // 空指针路径
    XF_ASSERT_ST(XfFluid_Solve(nullptr, &cfg, 1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_Solve(ctx, nullptr, 1), XF_BAD_PARAM);

    // 版本化尺寸不符 ⇒ 拒收（绝不静默忽略）
    XfFvConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfFvConfig)) + 4;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);

    // 枚举越界
    bad = cfg;
    bad.model = XfTest::BadEnum<XfFluidModel>(99);
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.coupling = XfTest::BadEnum<XfPressureCoupling>(99);
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.turb = XfTest::BadEnum<XfTurbulenceKind>(99);
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.multiphase = XfTest::BadEnum<XfMultiphaseKind>(99);
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);

    // 物理量越界：密度非正 / 非有限；体积模量非负；弱可压必须给正体积模量
    bad = cfg;
    bad.density = 0.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.density = -1.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.density = std::nan("");
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.bulkModul = -1.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.model = XF_FLUID_WEAK_COMPRESS;
    bad.bulkModul = 0.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.gravity[1] = std::nan("");
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);

    // 松弛因子必须在 (0,1]
    bad = cfg;
    bad.relaxU = 0.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.relaxU = 1.5;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.relaxP = 0.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.relaxP = 2.0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);

    // 组分数 ≥1；开关只接受 0/1；修正级数不得为负；外迭代上限 ≥1
    bad = cfg;
    bad.compNums = 0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.energyOn = 7;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.gravOn = 7;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.isoNums = -1;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);
    bad = cfg;
    bad.outerIter = 0;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);

    // 线性求解选项版本不符 ⇒ 拒收
    XfSolverOpts opts{};
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfSolverOpts)) + 4;
    bad = cfg;
    bad.linalgOpts = &opts;
    XF_ASSERT_ST(XfFluid_Solve(ctx, &bad, 1), XF_BAD_PARAM);

    // ⚠ **增量数必须为正**（裁定 108 ①：`steps` = 推进的增量数；0 = 「稳态跑到
    //   收敛」在本族**没有诚实来源** ⇒ 无场 ⇒ 无残差判据）
    XF_ASSERT_ST(XfFluid_Solve(ctx, &cfg, 0), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFluid_Solve(ctx, &cfg, -1), XF_BAD_PARAM);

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

    const XfFvConfig cfg = MakeConfig();
    XF_ASSERT_ST(XfFluid_Solve(ctx, &cfg, 1), XF_NOT_IMPLEMENTED);

    XfAnalysis_Destroy(&ana);
}

/// 确定性：规格完全相同的两个分析 ⇒ 结果与故障**逐字节相同**
void CaseDeterminism()
{
    XfAnalysis anaA = XF_HANDLE_NULL;
    XfAnalysis anaB = XF_HANDLE_NULL;
    XfStep stepA = XF_HANDLE_NULL;
    XfStep stepB = XF_HANDLE_NULL;
    const XfStepSpec s = MakeFluidStep(1.0, 0.0, 2);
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
    const XfFvConfig bad = MakePisoNoLevelConfig();
    XF_ASSERT_OK(XfFluid_Solve(ctxA, &bad, 1));
    XF_ASSERT_OK(XfFluid_Solve(ctxB, &bad, 1));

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
    std::printf("=== XF 单元测试 · L8 Fluid 族真实化（D-10 裁定 108 子项② 第 4 族）===\n");
    CaseDefaults();
    CaseTurbulenceRegistry();
    CaseVerdictOnConvergence();
    CaseFamilyWritesVerdictDirectly();
    CasePisoLevelFault();
    CaseWorkBudgetFault();
    CaseWorkOverflow();
    CaseCrossStepNoCrosstalk();
    CaseConvergeClearsFault();
    CaseStepStartReset();
    CaseCrossAnalysisIsolation();
    CasePrivateStateAccumulates();
    CaseAskResidual();
    CaseAskResidualBeforeSolve();
    CaseBuildCellsNotImplemented();
    CaseFamilyNegative();
    CaseFamilyWithoutPrivateState();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Fluid");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
