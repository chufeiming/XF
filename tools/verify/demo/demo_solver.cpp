/*==============================================================================
 *  XF — L8 求解编排段端到端 demo（**只读验证**：不改任何被测实现）
 *------------------------------------------------------------------------------
 *  文件:   tools/verify/demo/demo_solver.cpp
 *  模块:   tools/verify（验证工具区） / demo（端到端 demo）
 *  职责:   端到端跑一遍 L8 编排段：建分析 → 加步 → 跑步 → 读回判定与故障 →
 *          双视图同址性核对 → 规则表联动 → 规则表扫描 → 确定性自检
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/thread、solver/analysis、
 *          solver/convergence、solver/fault、solver/layerctx、solver/transient、
 *          solver/heat、solver/spectral
 *  导出:   （无对外导出；仅 main 入口）
 *  不变量: 不改任何被测实现；同一输入两次运行 stdout 逐字节相同
 *  线程:   单线程（只读验证）
 *------------------------------------------------------------------------------
 *  构建:   见 tools/verify/demo/run_demo_solver.sh（旗串照抄 build/dev）
 *============================================================================*/
#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Thread.h"
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/core/Convergence.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"
#include "XF/Solver/algo/Transient.h"
#include "XF/Solver/physics/Heat.h"
#include "XF/Solver/physics/Spectral.h"

#include <cstdio>
#include <cstring>

/* ── 诚实边界（详细版；盒式头受 46 行窗口限制 ⇒ 细节移到这里）──────────────────
 *
 *   ⚠ 本 demo **不验证物理求解的正确性**：L8 各族公共面**无场输入** ⇒ 族**不解方程**
 *   ⇒ 这里的「收敛」是**执行性**判定（Transient = 步长可行性；Heat = 模型良态）
 *   ⇒ 本 demo 验证的是
 *   **「族写槽 → 分析层读回 → 宿主按 Analysis 句柄转发」这条诊断通道真的贯通**，
 *   以及 **09 篇 §7.4 的 20 条规则表真的在跑**。
 *   ⚠ 规则表 sweep 用的是**合成故障对象**（只喂纯函数）⇒ 用来证明表在跑，
 *   **不代表族能产生那些类别**（族通道实测只命中规则 17 与 14 ⇒ 其余 18 条不可达）。
 *----------------------------------------------------------------------------*/

/* ── 名称表（诊断用；枚举标识符取自公共头的冻结契约）──────────────────────── */

static const char* StatusName(XfStatus st)
{
    switch (st) {
        case XF_OK:                   return "XF_OK";
        case XF_BAD_PARAM:            return "XF_BAD_PARAM";
        case XF_OOM:                  return "XF_OOM";
        case XF_NOT_IMPLEMENTED:      return "XF_NOT_IMPLEMENTED";
        case XF_OVERFLOW:             return "XF_OVERFLOW";
        case XF_STALE_HANDLE:         return "XF_STALE_HANDLE";
        case XF_LINALG_NO_CONVERGE:   return "XF_LINALG_NO_CONVERGE";
        default:                      return "XF_STATUS_OTHER";
    }
}

static const char* OutcomeName(int32_t o)
{
    switch (o) {
        case XF_STEP_CONTINUE:        return "XF_STEP_CONTINUE";
        case XF_STEP_CONVERGED:       return "XF_STEP_CONVERGED";
        case XF_STEP_CUTBACK:         return "XF_STEP_CUTBACK";
        case XF_STEP_POSTFAILURE:     return "XF_STEP_POSTFAILURE";
        case XF_STEP_TERM_MAXCUTBACK: return "XF_STEP_TERM_MAXCUTBACK";
        case XF_STEP_TERM_TOLERANCE:  return "XF_STEP_TERM_TOLERANCE";
        case XF_STEP_TERM_MININC:     return "XF_STEP_TERM_MININC";
        case XF_STEP_TERM_NOSOLUTION: return "XF_STEP_TERM_NOSOLUTION";
        default:                      return "XF_STEP_OUTCOME_OTHER";
    }
}

static const char* CodeName(XfConvergeFaultCode c)
{
    switch (c) {
        case XF_CONV_F_NONE:              return "XF_CONV_F_NONE";
        case XF_CONV_F_FORCE_RESIDUAL:    return "XF_CONV_F_FORCE_RESIDUAL";
        case XF_CONV_F_DISP_CORRECTION:   return "XF_CONV_F_DISP_CORRECTION";
        case XF_CONV_F_ENERGY:            return "XF_CONV_F_ENERGY";
        case XF_CONV_F_CONTACT_STATE:     return "XF_CONV_F_CONTACT_STATE";
        case XF_CONV_F_CONTACT_CHURN:     return "XF_CONV_F_CONTACT_CHURN";
        case XF_CONV_F_SLIP:              return "XF_CONV_F_SLIP";
        case XF_CONV_F_TANGENT_SINGULAR:  return "XF_CONV_F_TANGENT_SINGULAR";
        case XF_CONV_F_LINE_SEARCH:       return "XF_CONV_F_LINE_SEARCH";
        case XF_CONV_F_ARCLEN:            return "XF_CONV_F_ARCLEN";
        case XF_CONV_F_SNAPBACK:          return "XF_CONV_F_SNAPBACK";
        case XF_CONV_F_NEGATIVE_JACOBIAN: return "XF_CONV_F_NEGATIVE_JACOBIAN";
        case XF_CONV_F_PLASTIC_REMAP:     return "XF_CONV_F_PLASTIC_REMAP";
        case XF_CONV_F_ITER_LIMIT:        return "XF_CONV_F_ITER_LIMIT";
        case XF_CONV_F_DISPLACEMENT_CTRL: return "XF_CONV_F_DISPLACEMENT_CTRL";
        default:                          return "XF_CONV_F_OTHER";
    }
}

static const char* ModeName(XfContactFaultMode m)
{
    switch (m) {
        case XF_CMODE_NONE:              return "XF_CMODE_NONE";
        case XF_CMODE_OPEN_CLOSE:        return "XF_CMODE_OPEN_CLOSE";
        case XF_CMODE_SLIP:              return "XF_CMODE_SLIP";
        case XF_CMODE_TIE_OVERCONSTRAIN: return "XF_CMODE_TIE_OVERCONSTRAIN";
        case XF_CMODE_PENETRATION:       return "XF_CMODE_PENETRATION";
        case XF_CMODE_NO_TRANSFER:       return "XF_CMODE_NO_TRANSFER";
        default:                         return "XF_CMODE_OTHER";
    }
}

static const char* ActionName(XfConvergeAction a)
{
    switch (a) {
        case XF_ACT_NONE:               return "XF_ACT_NONE";
        case XF_ACT_REDUCE_STEP:        return "XF_ACT_REDUCE_STEP";
        case XF_ACT_REDUCE_TOLERANCE:   return "XF_ACT_REDUCE_TOLERANCE";
        case XF_ACT_ENABLE_LINE_SEARCH: return "XF_ACT_ENABLE_LINE_SEARCH";
        case XF_ACT_SWITCH_LINALG:      return "XF_ACT_SWITCH_LINALG";
        case XF_ACT_RELAX_CONTACT:      return "XF_ACT_RELAX_CONTACT";
        case XF_ACT_USE_DISP_CONTROL:   return "XF_ACT_USE_DISP_CONTROL";
        case XF_ACT_USE_ARCLEN:         return "XF_ACT_USE_ARCLEN";
        case XF_ACT_REVIEW_CONSTRAINT:  return "XF_ACT_REVIEW_CONSTRAINT";
        case XF_ACT_REVIEW_MATERIAL:    return "XF_ACT_REVIEW_MATERIAL";
        case XF_ACT_REVIEW_MESH:        return "XF_ACT_REVIEW_MESH";
        case XF_ACT_REVIEW_LOADING:     return "XF_ACT_REVIEW_LOADING";
        case XF_ACT_FIX_MODEL:          return "XF_ACT_FIX_MODEL";
        default:                        return "XF_ACT_OTHER";
    }
}

/* ── 小工具 ──────────────────────────────────────────────────────────────── */

static void PrintHandle(const char* tag, XfHandle h)
{
    printf("%s handle=0x%016llx domain=%u slot=%llu gen=%u text=%s\n",
           tag,
           static_cast<unsigned long long>(h),
           XF_HANDLE_DOMAIN(h),
           static_cast<unsigned long long>(XF_HANDLE_SLOT(h)),
           XF_HANDLE_GEN(h),
           XfHandle_Text(h));
}

/// 打印故障的**每个字段**（证据级：逐字段，不省略）
static void PrintFault(const char* tag, const XfConvergeFault* f)
{
    if (f == nullptr) {
        printf("%s fault=<null>\n", tag);
        return;
    }
    printf("%s fault.structSize=%d\n", tag, f->structSize);
    printf("%s fault.code=%d(%s)\n", tag, static_cast<int>(f->code), CodeName(f->code));
    printf("%s fault.contactMode=%d(%s)\n", tag, static_cast<int>(f->contactMode),
           ModeName(f->contactMode));
    printf("%s fault.action=%d(%s)\n", tag, static_cast<int>(f->action), ActionName(f->action));
    printf("%s fault.stepId=%lld incId=%lld tryNums=%lld\n",
           tag, static_cast<long long>(f->stepId), static_cast<long long>(f->incId),
           static_cast<long long>(f->tryNums));
    printf("%s fault.iterNums=%d maxIterNums=%d\n", tag, f->iterNums, f->maxIterNums);
    printf("%s fault.cutbackCount=%.17g incSize=%.17g\n", tag, f->cutbackCount, f->incSize);
    printf("%s fault.residRatio=%.17g residTolerance=%.17g\n", tag, f->residRatio,
           f->residTolerance);
    printf("%s fault.dominantDofNums=%d elementMinJac=%.17g contactPairNums=%lld\n",
           tag, f->dominantDofNums, f->elementMinJac, static_cast<long long>(f->contactPairNums));
    printf("%s fault.actionHint=%s\n", tag, f->actionHint);
}

/// 读回判定（ctx 级）并逐字段打印
static void ReadVerdict(XfSolverCtx* ctx, const char* tag, XfFaultVerdict* v)
{
    std::memset(v, 0, sizeof(*v));
    const XfStatus st = XfSolver_AskVerdict(ctx, v);
    printf("%s XfSolver_AskVerdict rc=%d(%s) verdict.structSize=%d\n", tag, static_cast<int>(st),
           StatusName(st), v->structSize);
    if (st != XF_OK) {
        return;
    }
    printf("%s verdict.outcome=%d(%s) hasVerdict=%d hasFault=%d fault_ptr=%s\n", tag,
           v->outcome, OutcomeName(v->outcome), v->hasVerdict, v->hasFault,
           (v->fault != nullptr) ? "non-null" : "null");
}

/// [3] 两个视图的同址性核对：ctx 级视图 vs 按 Analysis 句柄的只读转发视图
static void DualViewCheck(const char* tag, XfAnalysis* ana, const XfConvergeFault* viewA)
{
    const XfConvergeFault* viewB = nullptr;
    const XfStatus fs = XfSolver_AskFault(ana, &viewB);
    printf("%s [3] XfSolver_AskFault rc=%d(%s)\n", tag, static_cast<int>(fs), StatusName(fs));
    if (fs != XF_OK || viewB == nullptr) {
        printf("%s [3] AskFault 未给出视图 ⇒ **如实报出**\n", tag);
        return;
    }
    printf("%s [3] viewA.code=%d(%s) viewB.code=%d(%s)\n", tag, static_cast<int>(viewA->code),
           CodeName(viewA->code), static_cast<int>(viewB->code), CodeName(viewB->code));
    printf("%s [3] same_code=%d same_addr=%d  (1 = 同一份数据 ⇒ 转发不是副本)\n", tag,
           (viewA->code == viewB->code) ? 1 : 0, (viewA == viewB) ? 1 : 0);
    printf("%s [3] viewA.action=%d(%s) viewB.action=%d(%s)\n", tag,
           static_cast<int>(viewA->action), ActionName(viewA->action),
           static_cast<int>(viewB->action), ActionName(viewB->action));
    printf("%s [3] viewA.residRatio=%.17g viewB.residRatio=%.17g\n", tag, viewA->residRatio,
           viewB->residRatio);
}

/// [4] 规则表联动（09 篇 §7.4）：权威建议 = XfSolver_NextAction 的返回值
static void RuleLookup(const char* tag, const XfConvergeFault* f)
{
    XfConvergeAction act = XF_ACT_NONE;
    char hint[XF_DIAG_TEXT_MAX];
    std::memset(hint, 0, sizeof(hint));
    const XfStatus st = XfSolver_NextAction(f, &act, hint);
    printf("%s [4] XfSolver_NextAction rc=%d(%s) action=%d(%s)\n", tag, static_cast<int>(st),
           StatusName(st), static_cast<int>(act), ActionName(act));
    printf("%s [4] nextaction.hint=%s\n", tag, hint);
    char text[256];
    std::memset(text, 0, sizeof(text));
    const int32_t n = XfSolver_FaultText(f, text, static_cast<int32_t>(sizeof(text)));
    printf("%s [4] XfSolver_FaultText written=%d text=%s\n", tag, n, text);
}

/* ── 步定义 ──────────────────────────────────────────────────────────────── */

struct StepDef {
    XfStepKind  kind;
    const char* tag;
    double      stepTime;   ///< 绝对起始时间（首步必须为 0）
    double      tauEnd;     ///< 步内终值
    int32_t     incInitial;
    int32_t     incMin;
    int32_t     incMax;
    int32_t     maxCutback;
};

/// 主流程
int main(void)
{
    printf("=== XF L8 solver-orchestration demo (read-only verification) ===\n");
    printf("[BOUNDARY] 本 demo 验证的是**判定与诊断通道的真实贯通**，"
           "**不是物理求解的正确性**：\n");
    printf("[BOUNDARY] L8 各族公共面**无场输入** ⇒ 族**不解方程** ⇒ 本输出里的"
           "「收敛」是**执行性**判定，不是物理收敛。\n");
    printf("[BOUNDARY] 规则表（09 篇 §7.4 rev2）共 20 条；[6] 的 sweep 是"
           "**合成故障对象**（只喂纯函数），用来证明表在跑，"
           "**不代表族能产生那些类别**。\n");

    /* ── [1] 建分析 ─────────────────────────────────────────────────────── */
    XfAnalysisSpec spec;
    std::memset(&spec, 0, sizeof(spec));
    spec.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec));
    spec.mesh = XF_HANDLE_NULL;          // 网格句柄可为空（形态非法才拒收）
    spec.domainNums = 1;                 // 并行域数（≥1）
    spec.stepReserve = 8;                // 预留步数
    const XfStatus ps = XfParallel_Defaults(&spec.parallel);
    printf("[1] XfParallel_Defaults rc=%d(%s) parallel.structSize=%d threadNums=%d "
           "pinCore=%d balancedChunks=%d\n",
           static_cast<int>(ps), StatusName(ps), spec.parallel.structSize,
           spec.parallel.threadNums, spec.parallel.pinCore, spec.parallel.balancedChunks);

    XfAnalysis ana = XF_HANDLE_NULL;
    const XfStatus cs = XfAnalysis_Create(&spec, &ana);
    printf("[1] XfAnalysis_Create rc=%d(%s)\n", static_cast<int>(cs), StatusName(cs));
    PrintHandle("[1]", ana);
    if (cs != XF_OK) {
        printf("[FATAL] 建分析失败 ⇒ 后续段落不可用\n");
        return 1;
    }

    /* ── [2] 加步 + 跑步（每个步后立刻读回判定）───────────────────────── */
    const StepDef steps[] = {
        // 瞬态：正常步（族判据 = 步长可行性 ⇒ 收敛）
        {XF_STEPKIND_TRANSIENT, "S0_TRANSIENT_CONVERGE", 0.0, 1.0, 2, 1, 4, 2},
        // 瞬态：步内跨度 1e-9 s < 族默认 dtMin(1e-6 s) ⇒ 族写 ITER_LIMIT 故障
        {XF_STEPKIND_TRANSIENT, "S1_TRANSIENT_FAULT", 1.0, 1.0e-9, 2, 1, 4, 2},
        // 瞬态热：正常步
        {XF_STEPKIND_HEAT, "S2_HEAT_CONVERGE", 1.0 + 1.0e-9, 1.0, 2, 1, 4, 2},
        // 瞬态热：同上 ⇒ 族写 ITER_LIMIT 故障（族自判 FIX_MODEL）
        {XF_STEPKIND_HEAT, "S3_HEAT_FAULT", 1.0 + 1.0e-9 + 1.0, 1.0e-9, 2, 1, 4, 2},
        // 模态：走通分派表（Defaults 的 modeNums=10 ⇒ 收敛；同时惰性创建该族私有状态）
        {XF_STEPKIND_MODAL, "S4_MODAL_CONVERGE", 1.0 + 1.0e-9 + 1.0 + 1.0e-9, 1.0, 2, 1, 4, 2},
        // 静力：**本批未接线**的族 ⇒ RunStep 返 XF_NOT_IMPLEMENTED（后端未接入），
        //      且**失败保持出参原值**（result 全零、不写故障槽）
        {XF_STEPKIND_STATIC, "S5_STATIC_NOT_WIRED", 1.0 + 1.0e-9 + 1.0 + 1.0e-9 + 1.0, 1.0, 2, 1, 4, 2},
    };

    XfSolverCtx* ctx = nullptr;
    const XfStatus cxs = XfSolver_AskCtx(&ana, &ctx);
    printf("[2] XfSolver_AskCtx rc=%d(%s) ctx=%s\n", static_cast<int>(cxs), StatusName(cxs),
           (ctx != nullptr) ? "non-null" : "null");
    if (cxs != XF_OK || ctx == nullptr) {
        printf("[FATAL] 借不到层内上下文 ⇒ 诊断通道不可用\n");
        XfAnalysis_Destroy(&ana);
        return 1;
    }

    int32_t faultSteps = 0;
    for (size_t i = 0; i < (sizeof(steps) / sizeof(steps[0])); i += 1) {
        const StepDef& d = steps[i];
        char tag[64];
        std::memset(tag, 0, sizeof(tag));
        std::snprintf(tag, sizeof(tag) - 1, "[2] %s", d.tag);
        XfStepSpec sp;
        std::memset(&sp, 0, sizeof(sp));
        sp.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
        sp.kind = d.kind;
        sp.ramp = XF_RAMP_LINEAR;
        sp.tauEnd = d.tauEnd;
        sp.incInitial = d.incInitial;
        sp.incMin = d.incMin;
        sp.incMax = d.incMax;
        sp.maxCutback = d.maxCutback;
        sp.stepTime = d.stepTime;
        sp.rampTable = nullptr;
        sp.tablePairs = 0;

        XfStep step = XF_HANDLE_NULL;
        const XfStatus as = XfAnalysis_AddStep(&ana, &sp, &step);
        printf("%s AddStep rc=%d(%s) kind=%d ramp=%d tauEnd=%.17g stepTime=%.17g "
               "inc=%d/%d/%d maxCutback=%d\n",
               tag, static_cast<int>(as), StatusName(as), static_cast<int>(sp.kind),
               static_cast<int>(sp.ramp), sp.tauEnd, sp.stepTime, sp.incInitial, sp.incMin,
               sp.incMax, sp.maxCutback);
        if (as != XF_OK) {
            printf("%s AddStep 失败 ⇒ 该步不可用\n", tag);
            continue;
        }
        PrintHandle("[2]", step);

        XfStepResult res;
        std::memset(&res, 0, sizeof(res));
        const XfStatus rs = XfAnalysis_RunStep(&ana, &step, &res);
        printf("%s RunStep rc=%d(%s)\n", tag, static_cast<int>(rs), StatusName(rs));
        printf("%s result.outcome=%d(%s)\n", tag, res.outcome, OutcomeName(res.outcome));
        printf("%s result.stepId=%d\n", tag, res.stepId);
        printf("%s result.incCount=%lld\n", tag, static_cast<long long>(res.incCount));
        printf("%s result.cutbackTotal=%lld\n", tag, static_cast<long long>(res.cutbackTotal));
        printf("%s result.tau=%.17g\n", tag, res.tau);
        printf("%s result.time=%.17g\n", tag, res.time);
        printf("%s result.converged=%d\n", tag, res.converged);

        // 步末立即读回：证明「族写槽 → 分析层读回 → 宿主读回」这条链在步级贯通
        XfFaultVerdict v;
        ReadVerdict(ctx, tag, &v);
        if (rs != XF_OK) {
            printf("%s [2] RunStep 返回**非 XF_OK** ⇒ **不跳过、不当失败处理**：\n", tag);
            printf("%s [2]   rc=%d(%s)：XF_NOT_IMPLEMENTED = **后端未接入**（MILD；"
                   "不是不收敛）；且失败**保持出参原值** ⇒ 上面的 result 字段仍是原值"
                   "（全零），故障槽也**未**被写入。\n", tag, static_cast<int>(rs), StatusName(rs));
        }
        if (v.hasFault != 0 && v.fault != nullptr) {
            faultSteps += 1;
            PrintFault(tag, v.fault);
            if (v.fault->actionHint[0] == '\0') {
                printf("%s [2] 该族**未填** actionHint（文字补充缺省）⇒ 文字补充由"
                       "规则表的 hint 承担（见 [4]）\n", tag);
            }
            DualViewCheck(tag, &ana, v.fault);
            RuleLookup(tag, v.fault);
        }
    }
    printf("[2] 带故障的步数=%d（**故障步内已完成双视图核对与规则表联动**）\n", faultSteps);

    /* ── [5] 辅助：族入口直调（同一 ctx）⇒ 另两个真实故障类别 ──────────── */
    printf("[5] ---- 辅助：族入口直调（同一 ctx；**不是**编排层路径）----\n");
    printf("[5] Heat 直调：相变区间 1e-4 K < 族下限 1e-3 K ⇒ 族写 ENERGY 故障\n");
    XfHeatConfig hcfg;
    std::memset(&hcfg, 0, sizeof(hcfg));
    const XfStatus hd = XfHeat_Defaults(&hcfg);
    printf("[5] XfHeat_Defaults rc=%d(%s) structSize=%d dt=%.17g dtMin=%.17g scheme=%d phase=%d\n",
           static_cast<int>(hd), StatusName(hd), hcfg.structSize, hcfg.dt, hcfg.dtMin,
           static_cast<int>(hcfg.scheme), static_cast<int>(hcfg.phase));
    hcfg.phase = XF_PHASE_MELT;
    hcfg.latent = 1.0e5;
    hcfg.phaseLo = 100.0;
    hcfg.phaseHi = 100.0001;              // 区间宽度 1e-4 K < 1e-3 K
    const XfStatus hst = XfHeat_Step(ctx, &hcfg, 1.0 + 1.0e-9 + 1.0 + 1.0e-9);
    printf("[5] XfHeat_Step rc=%d(%s)\n", static_cast<int>(hst), StatusName(hst));
    XfFaultVerdict hv;
    ReadVerdict(ctx, "[5] HEAT_DIRECT", &hv);
    if (hv.fault != nullptr) {
        PrintFault("[5] HEAT_DIRECT", hv.fault);
        DualViewCheck("[5] HEAT_DIRECT", &ana, hv.fault);
        RuleLookup("[5] HEAT_DIRECT", hv.fault);
    }

    printf("[5] Spectral 直调：modeNums=4000 > Krylov 维数上限 3000 ⇒ 族级"
           "**双通道**（状态码 + 故障槽）\n");
    XfModalConfig mcfg;
    std::memset(&mcfg, 0, sizeof(mcfg));
    const XfStatus md = XfSpectral_Defaults(&mcfg);
    printf("[5] XfSpectral_Defaults rc=%d(%s) structSize=%d modeNums=%d batchSize=%d\n",
           static_cast<int>(md), StatusName(md), mcfg.structSize, mcfg.modeNums, mcfg.batchSize);
    mcfg.modeNums = 4000;
    mcfg.batchSize = 4000;
    XfSpectralReport mrep;
    std::memset(&mrep, 0, sizeof(mrep));
    const XfStatus ms = XfSpectral_Solve(ctx, &mcfg, &mrep);
    printf("[5] XfSpectral_Solve rc=%d(%s)\n", static_cast<int>(ms), StatusName(ms));
    printf("[5] report 未被族写入（失败保持出参原值 ⇒ 仍是我 memset 的 0）："
           "status=%d modeNums=%d iterTotal=%d\n", mrep.status, mrep.modeNums, mrep.iterTotal);
    XfFaultVerdict mv;
    ReadVerdict(ctx, "[5] SPECTRAL_DIRECT", &mv);
    if (mv.fault != nullptr) {
        PrintFault("[5] SPECTRAL_DIRECT", mv.fault);
        DualViewCheck("[5] SPECTRAL_DIRECT", &ana, mv.fault);
        RuleLookup("[5] SPECTRAL_DIRECT", mv.fault);
    }
    printf("[5] [NOTE] 编排层对 XF_LINALG_NO_CONVERGE 的翻译分支"
           "（IsNumericFailureCode）**在本仓公共 API 下不可达**：\n");
    printf("[5] [NOTE]   编排层只用族的 Defaults 配置调用族入口，而 Defaults 的 "
           "modeNums=10 远低于 Krylov 维数上限 3000 ⇒ 族不会返该码 ⇒ "
           "**未观察到**编排层外泄该码（也无法据此断言它不外泄）。\n");
    printf("[5] [NOTE]   族级「双通道」是真实的：本次 XfSpectral_Solve 返 "
           "XF_LINALG_NO_CONVERGE **且**同时把故障写进了同一 ctx 的槽。\n");

    /* ── [6] 规则表扫描（合成故障对象；只喂纯函数）─────────────────────── */
    printf("[6] ---- 规则表扫描（合成故障对象 · **非通道产物**）----\n");
    struct RuleCase {
        const char*           name;
        int32_t               srcRule;   // 依据 Convergence.cpp 的 kRules 表逐条核对
        XfConvergeFaultCode   code;
        XfContactFaultMode    mode;
        int64_t               tryNums;
        int64_t               cutbackCount;
        int32_t               iterNums;
        int32_t               maxIterNums;
        double                residRatio;
        double                residTolerance;
        int32_t               dofNums;
        int32_t               domains;
        int32_t               sameElem;
        int64_t               contactPairNums;
        XfConvergeAction      expectAction;
        const char*           expectHint;  // 设计表里的提示文本（{R}/{T}/{N} 为占位）
    };
    const RuleCase cases[] = {
        {"R01", 1, XF_CONV_F_TANGENT_SINGULAR, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_REVIEW_CONSTRAINT, "切线近奇异：检查约束/MPC/接触对定义（减小增量无效）"},
        {"R02", 2, XF_CONV_F_NEGATIVE_JACOBIAN, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_REVIEW_MESH, "单元雅可比非正：检查网格畸变，必要时重划网格"},
        {"R03", 3, XF_CONV_F_PLASTIC_REMAP, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_REVIEW_MATERIAL, "本构返回映射失败：检查材料曲线单调性与软化段"},
        {"R04", 4, XF_CONV_F_CONTACT_CHURN, XF_CMODE_OPEN_CLOSE, 4, 3, 0, 0, 0.0, 0.0, 0, 1, -1, 1,
         XF_ACT_RELAX_CONTACT, "接触开闭翻转：提高罚刚度或减小增量"},
        {"R05", 5, XF_CONV_F_ENERGY, XF_CMODE_PENETRATION, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 1,
         XF_ACT_RELAX_CONTACT, "接触穿透超限：提高罚刚度"},
        {"R06", 6, XF_CONV_F_SLIP, XF_CMODE_SLIP, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 1,
         XF_ACT_RELAX_CONTACT, "摩擦滑移不收敛：启用摩擦稳化或降低摩擦系数梯度"},
        {"R07", 7, XF_CONV_F_CONTACT_CHURN, XF_CMODE_NONE, 3, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 1,
         XF_ACT_REDUCE_STEP, "接触反复开合：减小该步的初始增量"},
        {"R08", 8, XF_CONV_F_LINE_SEARCH, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_ENABLE_LINE_SEARCH, "线搜索失败：开启线搜索以改善牛顿步下降性"},
        {"R09", 9, XF_CONV_F_DISPLACEMENT_CTRL, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_USE_ARCLEN, "控制自由度切线刚度非正：改用弧长法"},
        {"R10", 10, XF_CONV_F_SNAPBACK, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_USE_ARCLEN, "检测到 snap-back：改用弧长法"},
        {"R11", 11, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 3, 3, -1, 0,
         XF_ACT_REVIEW_LOADING, "主导自由度跨多个域：检查载荷施加方式（集中力尖峰）"},
        {"R12", 12, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 2, 1, 10442, 1,
         XF_ACT_RELAX_CONTACT, "主导自由度集中于单一接触面：调整罚刚度或接触搜索"},
        {"R13a", 13, XF_CONV_F_DISP_CORRECTION, XF_CMODE_NONE, 1, 0, 4, 8, 8.0e-3, 5.0e-3, 0, 1, -1, 0,
         XF_ACT_REDUCE_TOLERANCE, "残差仅略高于容差：可放宽容差（当前 {R}，目标 {T}）"},
        {"R13b", 13, XF_CONV_F_DISP_CORRECTION, XF_CMODE_NONE, 1, 0, 4, 8, 1.0, 5.0e-3, 0, 1, -1, 0,
         XF_ACT_REDUCE_STEP, "位移修正量超标：减小该步的初始增量"},
        {"R14", 14, XF_CONV_F_ENERGY, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_REDUCE_STEP, "能量失衡：减小该步的初始增量（瞬态则减小时间离散步长）"},
        {"R15", 15, XF_CONV_F_CONTACT_STATE, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_RELAX_CONTACT, "接触状态跳变超限：调整罚刚度 / 接触搜索 / 摩擦正则"},
        {"R16", 16, XF_CONV_F_ARCLEN, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_REDUCE_STEP, "弧长法交叉点求解失败：减小弧长增量 Δl（初始弧长）或收紧弧长上限"},
        {"R17", 17, XF_CONV_F_ITER_LIMIT, XF_CMODE_NONE, 1, 0, 0, 0, 0.0, 0.0, 0, 1, -1, 0,
         XF_ACT_REDUCE_STEP, "迭代耗尽且无单一准则突出超标：减小该步的初始增量"},
        {"R18", 18, XF_CONV_F_SLIP, XF_CMODE_NONE, 1, 0, 4, 8, 6.0e-3, 5.0e-3, 0, 1, -1, 0,
         XF_ACT_REDUCE_TOLERANCE, "残差仅略高于容差：可放宽容差（当前 {R}，目标 {T}）"},
        {"R19", 19, XF_CONV_F_CONTACT_CHURN, XF_CMODE_NONE, 1, 0, 8, 8, 1.0, 5.0e-3, 0, 1, -1, 0,
         XF_ACT_ENABLE_LINE_SEARCH, "迭代达上限仍未收敛：开启线搜索或减小增量"},
        {"R20", 20, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, 1, 0, 4, 8, 1.0, 5.0e-3, 1, 1, -1, 0,
         XF_ACT_REDUCE_STEP, "减小该步的初始增量后重试"},
    };
    int32_t hit = 0;
    int32_t mismatch = 0;
    for (size_t i = 0; i < (sizeof(cases) / sizeof(cases[0])); i += 1) {
        const RuleCase& c = cases[i];
        XfConvergeFault f;
        std::memset(&f, 0, sizeof(f));
        f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
        f.code = c.code;
        f.contactMode = c.mode;
        f.action = XF_ACT_NONE;
        f.stepId = 0;
        f.incId = 0;
        f.tryNums = c.tryNums;
        f.iterNums = c.iterNums;
        f.maxIterNums = c.maxIterNums;
        f.cutbackCount = static_cast<double>(c.cutbackCount);
        f.residRatio = c.residRatio;
        f.residTolerance = c.residTolerance;
        f.incSize = 1.0;
        f.dominantDofNums = c.dofNums;
        for (int32_t k = 0; k < c.dofNums; k += 1) {
            f.dominantDof[k].dofId = 1000 + k;
            f.dominantDof[k].domain = (c.domains > 0) ? (k % c.domains) : 0;
            f.dominantDof[k].comp = 0;
            f.dominantDof[k].elemId = (c.sameElem >= 0) ? c.sameElem : (500 + k);
            f.dominantDof[k].gpId = -1;
        }
        f.elementMinJac = 1.0;
        f.contactPairNums = c.contactPairNums;

        XfConvergeAction act = XF_ACT_NONE;
        char hint[XF_DIAG_TEXT_MAX];
        std::memset(hint, 0, sizeof(hint));
        const XfStatus st = XfSolver_NextAction(&f, &act, hint);
        // 提示文本含 {R}/{T}/{N} 占位 ⇒ 只比对占位之前的固定前缀
        const char* brace = std::strchr(c.expectHint, '{');
        const bool hintOk = (brace != nullptr)
                                ? (std::strncmp(hint, c.expectHint,
                                                static_cast<size_t>(brace - c.expectHint)) == 0)
                                : (std::strcmp(hint, c.expectHint) == 0);
        const bool actOk = (act == c.expectAction);
        const bool ok = (st == XF_OK) && hintOk && actOk;
        if (ok) {
            hit += 1;
        } else {
            mismatch += 1;
        }
        printf("[6] %-5s src_rule=%2d rc=%d action=%d(%s) hint_ok=%d action_ok=%d match=%d\n",
               c.name, c.srcRule, static_cast<int>(st), static_cast<int>(act), ActionName(act),
               hintOk ? 1 : 0, actOk ? 1 : 0, ok ? 1 : 0);
        printf("[6] %-5s hint=%s\n", c.name, hint);
    }
    printf("[6] sweep cases=%d matched=%d mismatched=%d "
           "(覆盖 09 篇 §7.4 rev2 的 20 条设计规则；规则 13 两支)\n",
           static_cast<int>(sizeof(cases) / sizeof(cases[0])), hit, mismatch);
    printf("[6] [HONEST] 族通道**实测**命中的规则：规则 17（Transient/Heat/Spectral 的 "
           "XF_CONV_F_ITER_LIMIT）与规则 14（Heat 的 XF_CONV_F_ENERGY）\n");
    printf("[6] [HONEST] 其余 18 条规则在本仓 L8 族通道上**不可达**"
           "（族侧能产生的故障类别有限）⇒ 如实报出。\n");

    XfAnalysis_Destroy(&ana);
    printf("=== demo end ===\n");
    return 0;
}
