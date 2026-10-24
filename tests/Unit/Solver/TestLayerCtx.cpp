/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestLayerCtx.cpp
 *  模块:   tests / unit / solver / layerctx
 *  职责:   层内上下文公共面（`Solver/LayerCtx.h`）的契约测试
 *          （D-10 裁定 172：首字段约定 + 借用入口 + 与 `Solver/Fault.h` 的接缝）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住四件事**：①「首字段 = `XfFaultCtx`」是**可验证**的（静态断
 *      言钉死偏移，运行时再钉一次「故障槽与上下文同址」）；② 初始化入口的契
 *      约（尺寸写对、故障槽就绪、族状态挂载点为空）；③ 借用入口的**借用语义**
 *      —— 同一分析恒返回**同一** ctx、不同分析返回**不同** ctx、**失败即不写
 *      出参**、**借用视图随分析销毁失效**；④ 上下文与姊妹头 `Solver/Fault.h`
 *      的**接缝** —— 族入口把 `void* ctx` 直接交给 `XfSolver_ReportVerdict` 时，
 *      写的正是本上下文的故障槽，且**别的分析看不到**它（故障槽不串台）。
 *
 *      **迁移后为什么必须造真分析**：借用入口的入参是**分析句柄**，而层内上
 *      下文由**分析对象自己持有**（内嵌定长成员）⇒「形态合法但不存在」的假
 *      句柄**借不到** ctx（被拒 ⇒ `XF_BAD_PARAM`）⇒ 本套件一律经
 *      `XfAnalysis_Create` 造**真**分析对象来驱动借用入口。
 *
 *      **为什么要有「变红」的能力才算判据**：一条只会绿的断言等于没有断言。
 *      故本套件的每条负路径断言都对应实现里的一个分支；把实现改坏（把故障
 *      槽挪离首字段、失败时写零值、两次借用返回不同 ctx、销毁后借用仍成功）
 *      时本套件必须变红。
 *
 *      **无固定容量上限**：过渡绑定表（容量 32）已随迁移删除 ⇒ 借用入口不再
 *      因「宿主借用了多少个分析」而失败 ⇒ `CaseBorrowManyAnalyses` 用**超
 *      过过渡容量**的分析数把这一点钉死。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/layerctx.h、xf/solver/analysis.h、xf/solver/fault.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 172 承载实现回归）
 *      2026-10-20  rev2  **迁移**（`L8-CTX-BINDING-MIGRATE`）：借用入口改由
 *                        **分析对象**持有 ctx ⇒「假句柄也能借到」的旧模型必
 *                        然失效 ⇒ 改用真分析对象驱动；「绑定表填满 ⇒ XF_OOM」
 *                        用例改为「无固定容量上限」用例；补「借用视图随分析销
 *                        毁失效」用例；故障槽接缝用例补「借的是借用视图而非
 *                        副本」（判定留在分析自持的 ctx 里）。
 *      2026-10-20  rev3  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：随
 *                        公共头 `XfAnalysis_Create` 的出参由 `T**` 改为 `T*` ⇒
 *                        本套件的 **1 处**调用点改写为「**声明句柄变量 + 传其
 *                        地址**」（**断言期望值零改动**）。
 *============================================================================*/
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/core/LayerCtx.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/fault/Fault.h"

#include "Assert.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// ── 布局的**静态**断言：编译期即钉死「故障槽是首个数据成员」（裁定 172 ①）──
static_assert(offsetof(XfSolverCtx, fault) == 0,
              "故障槽必须是层内上下文的**首个数据成员**（裁定 172 ① 的硬约定）");
static_assert(offsetof(XfSolverCtx, structSize) == offsetof(XfSolverCtx, fault) + sizeof(XfFaultCtx),
              "本上下文的 structSize 必须紧随故障槽之后");
static_assert(offsetof(XfSolverCtx, familyState) >= offsetof(XfSolverCtx, structSize) + sizeof(int32_t),
              "族状态挂载点必须在 structSize 之后");
static_assert(sizeof(XfSolverCtx) >= sizeof(XfFaultCtx),
              "层内上下文不得小于它内嵌的故障槽");
static_assert(alignof(XfSolverCtx) == alignof(XfFaultCtx),
              "层内上下文的对齐必须与故障槽一致（首字段可寻址）");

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

/// 创建分析并取回句柄（**出参是单指针**：整数句柄族 · 裁定 91 丙路径；形参
///   `XfAnalysis*` 是「指向整数句柄的指针」⇒ 传**句柄变量的地址**）
bool CreateAnalysis(const XfAnalysisSpec& spec, XfAnalysis* ana)
{
    return XfAnalysis_Create(&spec, ana) == XF_OK;
}

/// 造一个**指针哨兵**（用于验证「失败不写出参」）
XfSolverCtx* SentinelCtx()
{
    return reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x1234));
}

/// 造一条**有判别力**的故障（类别非「无」、尺寸合规、填充归零）
XfConvergeFault MakeFault(XfConvergeFaultCode code)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.code = code;
    f.contactMode = XF_CMODE_NONE;
    f.action = XF_ACT_REDUCE_STEP;
    f.stepId = 3;
    f.incId = 17;
    f.iterNums = 8;
    f.maxIterNums = 8;
    f.residRatio = 8.31e-3;
    f.residTolerance = 5.0e-3;
    f.incSize = 0.25;
    f.dominantDofNums = 1;
    f.dominantDof[0].dofId = 8;
    f.dominantDof[0].domain = 0;
    f.dominantDof[0].comp = 1;
    f.dominantDof[0].elemId = 10442;
    f.dominantDof[0].gpId = -1;
    f.elementMinJac = 0.25;
    f.contactPairNums = 0;
    return f;
}

/// 布局：静态断言之外，再钉一次「故障槽与上下文同址」（运行时可观测）
void CaseLayout()
{
    XF_ASSERT_EQ(offsetof(XfSolverCtx, fault), 0);
    XF_ASSERT_EQ(offsetof(XfSolverCtx, structSize),
                 static_cast<std::size_t>(offsetof(XfSolverCtx, fault) + sizeof(XfFaultCtx)));
    XF_ASSERT_GE(sizeof(XfSolverCtx), sizeof(XfFaultCtx));

    XfSolverCtx ctx{};
    std::memset(&ctx, 0, sizeof(ctx));
    XF_ASSERT_TRUE(static_cast<void*>(&ctx.fault) == static_cast<void*>(&ctx));
    XF_ASSERT_EQ(reinterpret_cast<std::uintptr_t>(&ctx.fault),
                 reinterpret_cast<std::uintptr_t>(&ctx));
}

/// 初始化：尺寸写对、故障槽就绪、族状态挂载点为空
void CaseInit()
{
    XF_ASSERT_ST(XfSolverCtx_Init(nullptr), XF_BAD_PARAM);

    XfSolverCtx ctx{};
    std::memset(&ctx, 0, sizeof(ctx));
    XF_ASSERT_OK(XfSolverCtx_Init(&ctx));
    XF_ASSERT_EQ(ctx.structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_EQ(ctx.fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    XF_ASSERT_EQ(ctx.fault.hasVerdict, 0);
    XF_ASSERT_EQ(ctx.fault.hasFault, 0);
    XF_ASSERT_EQ(ctx.fault.outcome, static_cast<int32_t>(XF_STEP_CONTINUE));
    XF_ASSERT_TRUE(ctx.familyState == nullptr);
}

/// 负路径：参数非法 ⇒ XF_BAD_PARAM 且**不写出参**（哨兵必须保持原值）
void CaseAskNegative()
{
    XfSolverCtx* ctx = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(nullptr, &ctx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx == SentinelCtx());

    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XF_ASSERT_ST(XfSolver_AskCtx(&ana, nullptr), XF_BAD_PARAM);

    // 句柄形态非法（空句柄：域 0 / 槽 0）⇒ 拒绝，且不写出参
    XfAnalysis nullAna = XF_HANDLE_NULL;
    XfSolverCtx* ctx2 = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(&nullAna, &ctx2), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx2 == SentinelCtx());

    XfAnalysis_Destroy(&ana);
}

/// 唯一实例：同一分析两次借用 ⇒ **同一** ctx；不同分析 ⇒ 不同 ctx
void CaseAskUnique()
{
    const XfAnalysisSpec spec = MakeSpec(2);
    XfAnalysis a1 = XF_HANDLE_NULL;
    XfAnalysis a2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a1));
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a2));
    XF_ASSERT_NE(a1, a2);

    XfSolverCtx* first = nullptr;
    XfSolverCtx* second = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &first));
    XF_ASSERT_TRUE(first != nullptr);
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &second));
    XF_ASSERT_TRUE(first == second);

    XfSolverCtx* third = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a2, &third));
    XF_ASSERT_TRUE(third != nullptr);
    XF_ASSERT_TRUE(third != first);

    // 借来的上下文已就绪（尺寸与故障槽都合规）
    // ⚠ **空指针守卫**：借用失败时**不写出参** ⇒ 上面几条失败后 `first` 可能为空
    //   ⇒ 这里必须挡住解引用，否则「实现改坏」的表现是**段错误**而不是一条断言
    //   失败（判据失声 ⇒ 变异对照看不到红）。
    if (first != nullptr) {
        XF_ASSERT_EQ(first->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
        XF_ASSERT_EQ(first->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    }

    XfAnalysis_Destroy(&a1);
    XfAnalysis_Destroy(&a2);
}

/// ★ 与姊妹头 `Solver/Fault.h` 的**接缝**：族入口把 `void* ctx` 直接交给
///   `XfSolver_ReportVerdict` ⇒ 写的正是本上下文的故障槽 ⇒ 读回得到同一份判定
void CaseFaultInterop()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);

    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_OK(XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK), &f));

    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
    XF_ASSERT_EQ(v.hasVerdict, 1);
    XF_ASSERT_EQ(v.hasFault, 1);
    XF_ASSERT_EQ(v.outcome, static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK));
    XF_ASSERT_TRUE(v.fault != nullptr);
    if (v.fault != nullptr) {
        XF_ASSERT_EQ(v.fault->code, XF_CONV_F_FORCE_RESIDUAL);
        XF_ASSERT_EQ(v.fault->iterNums, 8);
        XF_ASSERT_EQ(v.fault->dominantDof[0].elemId, 10442);
    }

    // 写进去的位置就是故障槽**内的那份故障对象**（不是副本）
    // ⚠ 空指针守卫（同 `CaseAskUnique`）：守卫住「实现改坏 ⇒ 段错误」的失声路径。
    if (ctx != nullptr) {
        XF_ASSERT_TRUE(static_cast<const void*>(v.fault) == static_cast<const void*>(&ctx->fault.fault));
        XF_ASSERT_EQ(ctx->fault.hasFault, 1);
        XF_ASSERT_EQ(ctx->fault.fault.code, XF_CONV_F_FORCE_RESIDUAL);
    }

    // ★ 借出的是**借用视图**而不是副本：判定留在**分析自持的** ctx 里 ⇒
    //   再次借用拿到的仍是同一份（判定还在）
    XfSolverCtx* again = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &again));
    XF_ASSERT_TRUE(again == ctx);
    if (again != nullptr) {
        XF_ASSERT_EQ(again->fault.hasFault, 1);
        XF_ASSERT_EQ(again->fault.fault.code, XF_CONV_F_FORCE_RESIDUAL);
    }

    // **不串台**：另一个分析的上下文看不到这份判定
    XfAnalysis other = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &other));
    XfSolverCtx* otherCtx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&other, &otherCtx));
    XF_ASSERT_TRUE(otherCtx != nullptr);
    XF_ASSERT_TRUE(otherCtx != ctx);
    XfFaultVerdict ov{};
    std::memset(&ov, 0, sizeof(ov));
    XF_ASSERT_ST(XfSolver_AskVerdict(otherCtx, &ov), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(ov.hasVerdict, 0);
    if (otherCtx != nullptr) {
        XF_ASSERT_EQ(otherCtx->fault.hasVerdict, 0);
        XF_ASSERT_EQ(otherCtx->fault.hasFault, 0);
    }

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&other);
}

/// 「尚未启用族」：借到的是**空壳上下文**（只有故障槽就绪），族状态挂载点为空
void CaseFamilyNotEnabled()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);
    if (ctx != nullptr) {
        XF_ASSERT_TRUE(ctx->familyState == nullptr);    // 尚未启用任何族
        XF_ASSERT_EQ(ctx->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
        XF_ASSERT_EQ(ctx->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
        XF_ASSERT_EQ(ctx->fault.hasVerdict, 0);
        XF_ASSERT_EQ(ctx->fault.hasFault, 0);
    }

    // 未启用族时，判定通道仍可用（故障槽就绪）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(v.hasVerdict, 0);

    XfAnalysis_Destroy(&ana);
}

/// ★ 借用视图**随分析销毁失效**（头注不变量）：销毁后再借 ⇒ 失败且**不写出参**
void CaseBorrowAfterDestroy()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);

    XfAnalysis_Destroy(&ana);

    XfSolverCtx* after = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(&ana, &after), XF_BAD_PARAM);
    XF_ASSERT_TRUE(after == SentinelCtx());           // 出参保持原值
}

/// ★ 无固定容量上限（迁移的**可观测**后果）：ctx 由分析对象内嵌 ⇒ 借用入口
///   **零分配** ⇒ 借多少个分析都不该失败（过渡绑定表的固定容量 32 已随迁移删
///   除）⇒ 一律 XF_OK、ctx 两两不同。
///   ⚠ 分析数**必须超过过渡容量 32**，否则本用例没有牙齿。
void CaseBorrowManyAnalyses()
{
    constexpr int32_t kCount = 40;        // > 过渡绑定表的固定容量 32
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis handles[kCount];
    XfSolverCtx* ctxs[kCount];
    for (int32_t i = 0; i < kCount; ++i) {
        handles[i] = XF_HANDLE_NULL;
        ctxs[i] = nullptr;
        XF_ASSERT_TRUE(CreateAnalysis(spec, &handles[i]));
        const XfStatus st = XfSolver_AskCtx(&handles[i], &ctxs[i]);
        XF_ASSERT_OK(st);                  // 零分配 ⇒ 不会 XF_OOM
        XF_ASSERT_TRUE(ctxs[i] != nullptr);
    }
    // 一分析一 ctx：两两不同
    for (int32_t i = 0; i < kCount; ++i) {
        for (int32_t j = i + 1; j < kCount; ++j) {
            XF_ASSERT_TRUE(ctxs[i] != ctxs[j]);
        }
    }
    for (int32_t i = 0; i < kCount; ++i) {
        XfAnalysis_Destroy(&handles[i]);
    }
    // XF_OOM 的严重级承诺（头注：一旦出现即 FATAL ⇒ 须丢弃该分析重建，不得重试）
    XF_ASSERT_TRUE(XfStatus_Severity(XF_OOM) == XF_SEV_FATAL);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 层内上下文公共面（D-10 裁定 172）===\n");
    CaseLayout();
    CaseInit();
    CaseAskNegative();
    CaseAskUnique();
    CaseFaultInterop();
    CaseFamilyNotEnabled();
    CaseBorrowAfterDestroy();
    CaseBorrowManyAnalyses();
    XfTest::Report("Unit/Solver/LayerCtx");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
