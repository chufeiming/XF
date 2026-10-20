/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestLayerCtx.cpp
 *  模块:   tests / unit / solver / layerctx
 *  职责:   层内上下文公共面（`Solver/LayerCtx.h`）的契约测试
 *          （D-10 裁定 60：首字段约定 + 借用入口 + 与 `Solver/Fault.h` 的接缝）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住三件事**：①「首字段 = `XfFaultCtx`」是**可验证**的（静态断言
 *      钉死偏移，运行时再钉一次「故障槽与上下文同址」）；② 借用入口的**失败即
 *      不写出参**与**唯一实例**语义；③ 上下文与姊妹头 `Solver/Fault.h` 的**接缝**
 *      —— 族入口把 `void* ctx` 直接交给 `XfSolver_ReportVerdict` 时，写的正是本
 *      上下文的故障槽，且**别的分析看不到**它（故障槽不串台）。
 *
 *      **为什么要有「变红」的能力才算判据**：一条只会绿的断言等于没有断言。
 *      故本套件的每条负路径断言都对应实现里的一个分支；把实现改坏（把故障槽挪
 *      离首字段、失败时写零值、两个分析共用一个 ctx）时本套件必须变红。
 *
 *      **用例顺序有讲究**：`CaseOomWhenTableFull` 会把借用表**填满**（表只增不
 *      回收）⇒ 它**必须最后跑**，否则后续用例全部拿到 XF_OOM。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/layerctx.h、xf/solver/fault.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 60 承载实现回归）
 *============================================================================*/
#include "XF/Solver/LayerCtx.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/Fault.h"

#include "Assert.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// ── 布局的**静态**断言：编译期即钉死「故障槽是首个数据成员」（裁定 60 ①）──
static_assert(offsetof(XfSolverCtx, fault) == 0,
              "故障槽必须是层内上下文的**首个数据成员**（裁定 60 ① 的硬约定）");
static_assert(offsetof(XfSolverCtx, structSize) == offsetof(XfSolverCtx, fault) + sizeof(XfFaultCtx),
              "本上下文的 structSize 必须紧随故障槽之后");
static_assert(offsetof(XfSolverCtx, familyState) >= offsetof(XfSolverCtx, structSize) + sizeof(int32_t),
              "族状态挂载点必须在 structSize 之后");
static_assert(sizeof(XfSolverCtx) >= sizeof(XfFaultCtx),
              "层内上下文不得小于它内嵌的故障槽");
static_assert(alignof(XfSolverCtx) == alignof(XfFaultCtx),
              "层内上下文的对齐必须与故障槽一致（首字段可寻址）");

namespace {

/// 造一个**形态合法**的分析句柄（域 1 / 槽 slot / 世代 1）
/// ⚠ 分析层当前是桩 ⇒ 宿主拿不到真句柄；本套件用**形态合法**的假句柄驱动
///   借用入口（借用入口只认句柄形态，不认分析对象的存在——后者是 Analysis
///   层落地后的事）。
XfAnalysis MakeAnalysis(uint64_t slot)
{
    return XF_MAKE_HANDLE(1, slot, 1);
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
    XfSolverCtx* ctx = reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x1234));
    XF_ASSERT_ST(XfSolver_AskCtx(nullptr, &ctx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx == reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x1234)));

    XfAnalysis ana = MakeAnalysis(11);
    XF_ASSERT_ST(XfSolver_AskCtx(&ana, nullptr), XF_BAD_PARAM);

    // 句柄形态非法（空句柄：域 0 / 槽 0）⇒ 拒绝，且不写出参
    XfAnalysis nullAna = XF_HANDLE_NULL;
    XfSolverCtx* ctx2 = reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x5678));
    XF_ASSERT_ST(XfSolver_AskCtx(&nullAna, &ctx2), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx2 == reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x5678)));
}

/// 唯一实例：同一分析两次借用 ⇒ **同一** ctx；不同分析 ⇒ 不同 ctx
void CaseAskUnique()
{
    XfAnalysis ana = MakeAnalysis(21);
    XfSolverCtx* first = nullptr;
    XfSolverCtx* second = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &first));
    XF_ASSERT_TRUE(first != nullptr);
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &second));
    XF_ASSERT_TRUE(first == second);

    XfAnalysis other = MakeAnalysis(22);
    XfSolverCtx* third = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&other, &third));
    XF_ASSERT_TRUE(third != nullptr);
    XF_ASSERT_TRUE(third != first);

    // 借来的上下文已就绪（尺寸与故障槽都合规）
    XF_ASSERT_EQ(first->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_EQ(first->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
}

/// ★ 与姊妹头 `Solver/Fault.h` 的**接缝**：族入口把 `void* ctx` 直接交给
///   `XfSolver_ReportVerdict` ⇒ 写的正是本上下文的故障槽 ⇒ 读回得到同一份判定
void CaseFaultInterop()
{
    XfAnalysis ana = MakeAnalysis(31);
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
    XF_ASSERT_EQ(v.fault->code, XF_CONV_F_FORCE_RESIDUAL);
    XF_ASSERT_EQ(v.fault->iterNums, 8);
    XF_ASSERT_EQ(v.fault->dominantDof[0].elemId, 10442);

    // 写进去的位置就是故障槽**内的那份故障对象**（不是副本）
    XF_ASSERT_TRUE(static_cast<const void*>(v.fault) == static_cast<const void*>(&ctx->fault.fault));
    XF_ASSERT_EQ(ctx->fault.hasFault, 1);
    XF_ASSERT_EQ(ctx->fault.fault.code, XF_CONV_F_FORCE_RESIDUAL);

    // **不串台**：另一个分析的上下文看不到这份判定
    XfAnalysis other = MakeAnalysis(32);
    XfSolverCtx* otherCtx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&other, &otherCtx));
    XF_ASSERT_TRUE(otherCtx != nullptr);
    XfFaultVerdict ov{};
    std::memset(&ov, 0, sizeof(ov));
    XF_ASSERT_ST(XfSolver_AskVerdict(otherCtx, &ov), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(ov.hasVerdict, 0);
    XF_ASSERT_EQ(otherCtx->fault.hasVerdict, 0);
    XF_ASSERT_EQ(otherCtx->fault.hasFault, 0);
}

/// 「尚未启用族」：借到的是**空壳上下文**（只有故障槽就绪），族状态挂载点为空
void CaseFamilyNotEnabled()
{
    XfAnalysis ana = MakeAnalysis(41);
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);
    XF_ASSERT_TRUE(ctx->familyState == nullptr);        // 尚未启用任何族
    XF_ASSERT_EQ(ctx->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_EQ(ctx->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));

    // 未启用族时，判定通道仍可用（故障槽就绪）
    XfFaultVerdict v{};
    std::memset(&v, 0, sizeof(v));
    XF_ASSERT_ST(XfSolver_AskVerdict(ctx, &v), XF_NOT_IMPLEMENTED);
}

/// ★ XF_OOM 契约**有牙齿**：借用表填满 ⇒ 明确失败（**不静默复用**既有槽位）
///   ⚠ 本用例**必须最后跑**（表只增不回收 ⇒ 跑完表即满）。
void CaseOomWhenTableFull()
{
    int32_t oomSeen = 0;
    for (uint64_t slot = 100; slot < 100 + 4096; ++slot) {
        XfAnalysis ana = MakeAnalysis(slot);
        XfSolverCtx* ctx = nullptr;
        const XfStatus st = XfSolver_AskCtx(&ana, &ctx);
        if (st == XF_OOM) {
            oomSeen = 1;
            XF_ASSERT_TRUE(ctx == nullptr);   // 失败 ⇒ **不写出参**
            XF_ASSERT_TRUE(XfStatus_Severity(XF_OOM) == XF_SEV_FATAL);
            break;
        }
        XF_ASSERT_OK(st);
        XF_ASSERT_TRUE(ctx != nullptr);
    }
    XF_ASSERT_EQ(oomSeen, 1);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 层内上下文公共面（D-10 裁定 60）===\n");
    CaseLayout();
    CaseInit();
    CaseAskNegative();
    CaseAskUnique();
    CaseFaultInterop();
    CaseFamilyNotEnabled();
    CaseOomWhenTableFull();
    XfTest::Report("Unit/Solver/LayerCtx");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
