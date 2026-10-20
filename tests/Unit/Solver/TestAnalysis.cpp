/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestAnalysis.cpp
 *  模块:   tests / unit / solver / analysis
 *  职责:   L8 Analysis 族真实实现的契约测试（分析生命周期、步登记与查询、
 *          步驱动、层内上下文的一分析一 ctx 绑定、借用视图随分析销毁失效）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住的是「一分析一 ctx」**：同一分析两次借用返回**同一** ctx；
 *      不同分析返回**不同** ctx；分析销毁后借用**失败且不写出参**。
 *      这三条正是「过渡绑定表 ⇒ 分析对象成员」迁移的**可观测判据**。
 *
 *      **为什么要有「变红」的能力才算判据**：一条只会绿的断言等于没有断言。
 *      故本套件的每条负路径断言都对应实现里的一个分支；把实现改坏（两次借用
 *      返回不同 ctx、销毁后借用仍成功、失败时写出参）时本套件必须变红。
 *
 *      **出参是双指针**（冻结头的 `XfAnalysis**` / `XfStep**` 与
 *      `Core/Entity.h` 里 `XfAnalysis` 的别名（= `XfHandle`）冲突 ⇒ 契约缺口
 *      G-1）：调用方须写成
 *      `XfAnalysis* out = &ana; XfAnalysis_Create(&spec, &out);`
 *      （形参是 `XfAnalysis**` ⇒ 传 `&out`；`out` 本身指向句柄值）。
 *
 *      **确定性也要钉**：两个规格完全相同的分析 ⇒ 步驱动的返回码与 **ctx 槽状态**
 *      逐字节相同。
 *
 *      **「后端未接入」与「不收敛」不混同**（裁定 73 子项 1）：未接入 ⇒ **明确失
 *      败**（`XF_NOT_IMPLEMENTED`；不写出参、不写故障槽）；接入但不收敛 ⇒ `XF_OK`
 *      + 判定 + 故障。
 *
 *      **故障读端也要钉**：`XfSolver_AskFault` 此前是**生成桩** ⇒ 现为**只读转发**
 *      （分析句柄 → 该分析的内嵌 ctx → ctx 故障槽）。
 *
 *      **ctx 初始化的「单一实现」也要钉**（D-10 裁定 72 登记的 G-7）：实现侧
 *      曾自带一份与公共入口 `XfSolverCtx_Init` **逐行等价**的第二份初始化 ⇒
 *      两处将来可能**静默漂移** ⇒ 归一为「一次实现、一次真值」⇒ 本套件用
 *      `CaseCtxInitSingleSource` 把「分析对象的 ctx」与「公共入口的产物」
 *      **逐字段**钉成等价（字段名 + 期望值），并同时钉死「故障槽在偏移 0」。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/analysis.h、xf/solver/layerctx.h、xf/solver/fault.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 63 承载实现回归）
 *      2026-10-20  rev2  **技术债归一**（`L8-CTX-INIT-SINGLE` · D-10 裁定 72
 *                        登记的 G-7）：新增 `CaseCtxInitSingleSource` —— 把
 *                        「分析对象的 ctx」与「公共入口 `XfSolverCtx_Init` 的
 *                        产物」**逐字段**钉成等价（期望值 + 等价 + 毒值 +
 *                        确定性四组判据）；补 `static_assert` 钉死「故障槽
 *                        恒在偏移 0」（裁定 60 ①）。
 *      2026-10-20  rev3  **接线与故障读端**（`L8-CTX-WIRING` · D-10 裁定 73 子项 1）：
 *                        ① `CaseRunStep` 改写为 `CaseRunStepBackendNotWired`：断言
 *                           「后端未接入」是**明确失败**（`XF_NOT_IMPLEMENTED`）、
 *                           **不写出参**、**不写故障槽**（不再与「不收敛」混同）；
 *                        ② 新增 `CaseRunStepAllKinds`：**全部 8 种步类型**都落在
 *                           同一条明确失败路径上（分派不得崩、不得静默）；
 *                        ③ 新增 `CaseAskFaultForward`：`XfSolver_AskFault` 的**只读
 *                           转发**（零拷贝同址 / 失败不写出参 / 无故障 ⇒ MILD）；
 *                        ④ `CaseDeterminism` 改钉「返回码 + ctx 槽状态」逐字节相同。
 *============================================================================*/
#include "XF/Solver/Analysis.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/Convergence.h"
#include "XF/Solver/Fault.h"
#include "XF/Solver/LayerCtx.h"

#include "Assert.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// ── 布局的**静态**断言（裁定 60 ① 的硬约定：故障槽恒在**偏移 0**）────────
//   九族入口把 `void* ctx` 直接交给 `XfSolver_ReportVerdict` ⇒ 写的正是本
//   上下文的故障槽 ⇒ 布局一旦漂移，故障会被写到别处（静默数据损坏）。
static_assert(offsetof(XfSolverCtx, fault) == 0,
              "故障槽必须是层内上下文的**首个数据成员**（裁定 60 ① 的硬约定）");
static_assert(offsetof(XfSolverCtx, structSize) ==
                  offsetof(XfSolverCtx, fault) + sizeof(XfFaultCtx),
              "层内上下文的 structSize 必须紧随故障槽之后");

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

/// 造一份**合法的步规格**
XfStepSpec MakeStepSpec(XfStepKind kind, XfRampKind ramp, double tauEnd,
                         double stepTime, int32_t incInitial)
{
    XfStepSpec s{};
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfStepSpec));
    s.kind = kind;
    s.ramp = ramp;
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

/// 造一个**指针哨兵**（用于验证「失败不写出参」）
XfSolverCtx* SentinelCtx()
{
    return reinterpret_cast<XfSolverCtx*>(static_cast<std::uintptr_t>(0x1234));
}

/// 造一个**故障指针哨兵**（用于验证「失败不写出参」）
const XfConvergeFault* SentinelFault()
{
    return reinterpret_cast<const XfConvergeFault*>(static_cast<std::uintptr_t>(0x1234));
}

/// 造一条**合法的**故障（尺寸合规、类别非「无」、其余字段归零）
///
/// ⚠ 这正是**族侧写故障槽**的等价动作（`XfSolver_ReportVerdict` 的入参形态）
///   ⇒ 宿主侧的读端（`XfSolver_AskFault`）据此取回同一条故障。
XfConvergeFault MakeFault(XfConvergeFaultCode code, int64_t stepId, int64_t incId,
                          int64_t tryNums, double cutbackCount, double incSize)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.code = code;
    f.contactMode = XF_CMODE_NONE;
    f.action = XF_ACT_NONE;
    f.stepId = stepId;
    f.incId = incId;
    f.tryNums = tryNums;
    f.cutbackCount = cutbackCount;
    f.incSize = incSize;
    return f;
}

/// 创建分析并取回句柄（**出参是双指针**：见文件头说明）
bool CreateAnalysis(const XfAnalysisSpec& spec, XfAnalysis* ana)
{
    XfAnalysis* out = ana;
    return XfAnalysis_Create(&spec, &out) == XF_OK;
}

// ── 生命周期 ────────────────────────────────────────────────────────────

/// Create/Destroy 生命周期：句柄形态合法、销毁幂等、空句柄为无操作
void CaseCreateDestroy()
{
    const XfAnalysisSpec spec = MakeSpec(4);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XF_ASSERT_NE(ana, XF_HANDLE_NULL);
    XF_ASSERT_OK(XF_HANDLE_VALID(ana));
    XF_ASSERT_EQ(XF_HANDLE_DOMAIN(ana), 1u);
    XF_ASSERT_TRUE(XF_HANDLE_SLOT(ana) >= 1u);
    XF_ASSERT_TRUE(XF_HANDLE_GEN(ana) >= 1u);

    XfAnalysis_Destroy(nullptr);           // 空句柄为无操作
    XfAnalysis_Destroy(&ana);              // 正常销毁
    XfAnalysis_Destroy(&ana);              // 重复销毁：幂等、不崩、不重复释放
}

/// 负路径：参数非法 ⇒ XF_BAD_PARAM 且**不写出参**
void CaseCreateNegative()
{
    XfAnalysis ana = XF_MAKE_HANDLE(1u, 7u, 1u);      // 哨兵
    XfAnalysis* out = &ana;

    XF_ASSERT_ST(XfAnalysis_Create(nullptr, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(ana, XF_MAKE_HANDLE(1u, 7u, 1u));     // 出参保持原值

    const XfAnalysisSpec spec = MakeSpec(2);
    XF_ASSERT_ST(XfAnalysis_Create(&spec, nullptr), XF_BAD_PARAM);

    XfAnalysisSpec bad = MakeSpec(1);
    bad.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec)) + 1;
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(ana, XF_MAKE_HANDLE(1u, 7u, 1u));     // 出参保持原值

    bad = MakeSpec(1);
    bad.domainNums = 0;                                // 并行域数须 ≥1
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);

    bad = MakeSpec(1);
    bad.stepReserve = -1;                              // 预留步数不得为负
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);

    bad = MakeSpec(1);
    bad.parallel.structSize = 0;                      // 并行配置同样版本化
    XF_ASSERT_ST(XfAnalysis_Create(&bad, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(ana, XF_MAKE_HANDLE(1u, 7u, 1u));
}

// ── 层内上下文（**一分析一 ctx**）────────────────────────────────────────

/// ★ 同一分析两次借用 ⇒ 同一 ctx；不同分析 ⇒ 不同 ctx
void CaseCtxUnique()
{
    const XfAnalysisSpec spec = MakeSpec(2);
    XfAnalysis a1 = XF_HANDLE_NULL;
    XfAnalysis a2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a1));
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a2));
    XF_ASSERT_NE(a1, a2);

    XfSolverCtx* c1 = nullptr;
    XfSolverCtx* c2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &c1));
    XF_ASSERT_TRUE(c1 != nullptr);
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &c2));
    XF_ASSERT_TRUE(c1 == c2);                         // ★ 同一分析 ⇒ 同一 ctx

    XfSolverCtx* c3 = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a2, &c3));
    XF_ASSERT_TRUE(c3 != nullptr);
    XF_ASSERT_TRUE(c3 != c1);                         // ★ 不同分析 ⇒ 不同 ctx

    // 借到的上下文已就绪（尺寸合规、故障槽空、族状态未挂载）
    XF_ASSERT_EQ(c1->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_EQ(c1->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    XF_ASSERT_EQ(c1->fault.hasVerdict, 0);
    XF_ASSERT_EQ(c1->fault.hasFault, 0);
    XF_ASSERT_TRUE(c1->familyState == nullptr);

    XfAnalysis_Destroy(&a1);
    XfAnalysis_Destroy(&a2);
}

/// 负路径：借用入口参数非法 ⇒ XF_BAD_PARAM 且**不写出参**
void CaseCtxNegative()
{
    XfSolverCtx* ctx = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(nullptr, &ctx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx == SentinelCtx());             // 出参保持原值

    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XF_ASSERT_ST(XfSolver_AskCtx(&ana, nullptr), XF_BAD_PARAM);

    XfAnalysis nullAna = XF_HANDLE_NULL;
    ctx = SentinelCtx();
    XF_ASSERT_ST(XfSolver_AskCtx(&nullAna, &ctx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(ctx == SentinelCtx());

    XfAnalysis_Destroy(&ana);
}

/// ★ 销毁后借用 ⇒ 失败且**不写出参**（借用视图随分析销毁失效）
void CaseCtxAfterDestroy()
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

/// ★★ **ctx 初始化的「单一实现」**（D-10 裁定 72 登记的 G-7）：分析对象的 ctx
///   与公共入口 `XfSolverCtx_Init` 的产物**逐字段等价**。
///
///   **为什么要钉**：本文件（实现侧）曾自带一份与公共入口**逐行等价**的第二份
///   初始化 ⇒ 两处将来可能**静默漂移**（字段默认值不一致 ⇒ 故障槽偏移 /
///   `structSize` 语义出错）⇒ 归一为「一次实现、一次真值」（实现侧只调用公共
///   入口）。本用例是那次归一的**回归护栏**。
///
///   **四条判据同时成立才有意义**（缺一条就只剩「一起错」）：
///   ① **期望值判据**：把每个字段的**期望值写死**（字段名 + 值）⇒ 公共入口的
///      默认值被改掉时本用例**必红**（而不是「两边一起错 ⇒ 仍然相等」）。
///   ② **等价判据**：分析对象的 ctx 与公共入口的产物**逐字段相同** ⇒ 将来有人
///      在分析层**重新**塞一份实现（或漏初始化某个字段）时本用例**必红**。
///   ③ **毒值判据**：参考副本**先用毒值填满**再交给公共入口 ⇒ 公共入口**漏写**
///      某字段时毒值会留在那里 ⇒ 被①抓住（否则「未初始化」与「初始化为 0」
///      不可分辨）。
///
///   ⚠ **不整体 memcmp 整个 `XfSolverCtx`**：`structSize` 与 `familyState` 之间
///   有 4 字节**对齐填充**，初始化**不写**它 ⇒ 两边填充值不同（分析侧在 Arena
///   的清零内存里 = 0；栈上参考副本 = 毒值）⇒ 整体 memcmp 会**假红**。
///   ⇒ 逐字段比较 + 只对**完全已定义**的子区域（`fault.fault`，两边的
///   `XfFaultCtx_Init` 都把它 memset 过）做 memcmp。
void CaseCtxInitSingleSource()
{
    // ── 判据③的毒值：参考副本先被填满 ⇒ 公共入口漏写的字段会留在这里 ──
    XfSolverCtx ref{};
    std::memset(&ref, 0xA5, sizeof(ref));
    XF_ASSERT_OK(XfSolverCtx_Init(&ref));

    // ── 被测对象：分析对象内嵌的 ctx（实现侧经公共入口初始化）──────────
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);
    if (ctx == nullptr) {
        // ⚠ 空指针守卫：避免「实现改坏 ⇒ 段错误」让判据**失声**
        XfAnalysis_Destroy(&ana);
        return;
    }

    // ★ 故障槽与上下文**同址**（偏移 0 的运行时可观测形式；裁定 60 ①）
    XF_ASSERT_TRUE(static_cast<const void*>(&ctx->fault) == static_cast<const void*>(ctx));

    // ── 判据①：逐字段的**期望值**（`XfSolverCtx` 的三个成员）────────────
    XF_ASSERT_EQ(ctx->structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_TRUE(ctx->familyState == nullptr);          // 尚未启用任何族

    // 故障槽（**首字段**）的四个标量
    XF_ASSERT_EQ(ctx->fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    XF_ASSERT_EQ(ctx->fault.hasVerdict, 0);
    XF_ASSERT_EQ(ctx->fault.outcome, static_cast<int32_t>(XF_STEP_CONTINUE));
    XF_ASSERT_EQ(ctx->fault.hasFault, 0);

    // 故障槽内的故障对象：**逐字段**钉住（尚未有故障 ⇒ 全体归零）
    XF_ASSERT_EQ(ctx->fault.fault.structSize, 0);
    XF_ASSERT_EQ(ctx->fault.fault.code, XF_CONV_F_NONE);
    XF_ASSERT_EQ(ctx->fault.fault.contactMode, XF_CMODE_NONE);
    XF_ASSERT_EQ(ctx->fault.fault.action, XF_ACT_NONE);
    XF_ASSERT_EQ(ctx->fault.fault.stepId, 0);
    XF_ASSERT_EQ(ctx->fault.fault.incId, 0);
    XF_ASSERT_EQ(ctx->fault.fault.tryNums, 0);
    XF_ASSERT_EQ(ctx->fault.fault.iterNums, 0);
    XF_ASSERT_EQ(ctx->fault.fault.maxIterNums, 0);
    XF_ASSERT_NEAR(ctx->fault.fault.cutbackCount, 0.0, 0.0);
    XF_ASSERT_NEAR(ctx->fault.fault.residRatio, 0.0, 0.0);
    XF_ASSERT_NEAR(ctx->fault.fault.residTolerance, 0.0, 0.0);
    XF_ASSERT_NEAR(ctx->fault.fault.incSize, 0.0, 0.0);
    XF_ASSERT_EQ(ctx->fault.fault.dominantDofNums, 0);
    XF_ASSERT_NEAR(ctx->fault.fault.elementMinJac, 0.0, 0.0);
    XF_ASSERT_EQ(ctx->fault.fault.contactPairNums, 0);
    XF_ASSERT_EQ(ctx->fault.fault.actionHint[0], '\0');

    // ── 判据②：与公共入口的产物**逐字段**相同（**单一真值**）────────────
    XF_ASSERT_EQ(ctx->structSize, ref.structSize);
    XF_ASSERT_TRUE(ctx->familyState == ref.familyState);
    XF_ASSERT_EQ(ctx->fault.structSize, ref.fault.structSize);
    XF_ASSERT_EQ(ctx->fault.hasVerdict, ref.fault.hasVerdict);
    XF_ASSERT_EQ(ctx->fault.outcome, ref.fault.outcome);
    XF_ASSERT_EQ(ctx->fault.hasFault, ref.fault.hasFault);
    // 故障对象整体**逐字节**相同（含 `actionHint` 与 `dominantDof[]` 这两处
    //   「非标量尾巴」；两边的 `XfFaultCtx_Init` 都 memset 过 ⇒ 全字段已定义）
    XF_ASSERT_TRUE(std::memcmp(&ctx->fault.fault, &ref.fault.fault,
                                sizeof(XfConvergeFault)) == 0);

    // ── 参考副本自身的**期望值**（公共入口这一侧的默认值也被钉死）────────
    XF_ASSERT_EQ(ref.structSize, static_cast<int32_t>(sizeof(XfSolverCtx)));
    XF_ASSERT_TRUE(ref.familyState == nullptr);
    XF_ASSERT_EQ(ref.fault.structSize, static_cast<int32_t>(sizeof(XfFaultCtx)));
    XF_ASSERT_EQ(ref.fault.hasVerdict, 0);
    XF_ASSERT_EQ(ref.fault.outcome, static_cast<int32_t>(XF_STEP_CONTINUE));
    XF_ASSERT_EQ(ref.fault.hasFault, 0);

    // ── 判据④：初始化是**确定**的（两个分析的 ctx 逐字段相同）──────────
    XfAnalysis other = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &other));
    XfSolverCtx* otherCtx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&other, &otherCtx));
    XF_ASSERT_TRUE(otherCtx != nullptr);
    if (otherCtx != nullptr) {
        XF_ASSERT_TRUE(otherCtx != ctx);                     // 一分析一 ctx
        XF_ASSERT_EQ(otherCtx->structSize, ctx->structSize);
        XF_ASSERT_TRUE(otherCtx->familyState == ctx->familyState);
        XF_ASSERT_EQ(otherCtx->fault.structSize, ctx->fault.structSize);
        XF_ASSERT_EQ(otherCtx->fault.hasVerdict, ctx->fault.hasVerdict);
        XF_ASSERT_EQ(otherCtx->fault.outcome, ctx->fault.outcome);
        XF_ASSERT_EQ(otherCtx->fault.hasFault, ctx->fault.hasFault);
        XF_ASSERT_TRUE(std::memcmp(&otherCtx->fault.fault, &ctx->fault.fault,
                                    sizeof(XfConvergeFault)) == 0);
    }

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&other);
}

// ── 步的登记与查询 ──────────────────────────────────────────────────────

/// AddStep / AskStep 往返 + 步规格往返
void CaseAddAskStep()
{
    const XfAnalysisSpec spec = MakeSpec(2);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s1 = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st1 = XF_HANDLE_NULL;
    XfStep* st1Out = &st1;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s1, &st1Out));
    XF_ASSERT_NE(st1, XF_HANDLE_NULL);
    XF_ASSERT_OK(XF_HANDLE_VALID(st1));

    // AskStep(0) ⇒ 与加步时给出的句柄一致
    XfStep got = XF_HANDLE_NULL;
    XfStep* gotOut = &got;
    XF_ASSERT_OK(XfAnalysis_AskStep(&ana, 0, &gotOut));
    XF_ASSERT_EQ(got, st1);

    // 步规格往返（值拷贝）
    XfStepSpec back{};
    std::memset(&back, 0, sizeof(back));
    XF_ASSERT_OK(XfStep_AskSpec(&st1, &back));
    XF_ASSERT_EQ(back.structSize, static_cast<int32_t>(sizeof(XfStepSpec)));
    XF_ASSERT_EQ(back.kind, XF_STEPKIND_STATIC);
    XF_ASSERT_EQ(back.ramp, XF_RAMP_LINEAR);
    XF_ASSERT_NEAR(back.tauEnd, 1.0, 0.0);
    XF_ASSERT_EQ(back.incInitial, 4);
    XF_ASSERT_EQ(back.incMin, 1);
    XF_ASSERT_EQ(back.incMax, 32);
    XF_ASSERT_EQ(back.maxCutback, 3);
    XF_ASSERT_NEAR(back.stepTime, 0.0, 0.0);
    XF_ASSERT_EQ(back.tablePairs, 0);
    XF_ASSERT_TRUE(back.rampTable == nullptr);

    // 第二步：步时间连续（0 + 1.0 = 1.0）
    const XfStepSpec s2 = MakeStepSpec(XF_STEPKIND_TRANSIENT, XF_RAMP_SMOOTH, 2.0, 1.0, 8);
    XfStep st2 = XF_HANDLE_NULL;
    XfStep* st2Out = &st2;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s2, &st2Out));
    XfStep got2 = XF_HANDLE_NULL;
    XfStep* got2Out = &got2;
    XF_ASSERT_OK(XfAnalysis_AskStep(&ana, 1, &got2Out));
    XF_ASSERT_EQ(got2, st2);
    XF_ASSERT_NE(st1, st2);

    // 序号越界 ⇒ XF_BAD_PARAM 且不写出参
    XfStep bad = XF_MAKE_HANDLE(1u, 3u, 1u);
    XfStep* badOut = &bad;
    XF_ASSERT_ST(XfAnalysis_AskStep(&ana, 2, &badOut), XF_BAD_PARAM);
    XF_ASSERT_EQ(bad, XF_MAKE_HANDLE(1u, 3u, 1u));
    badOut = &bad;
    XF_ASSERT_ST(XfAnalysis_AskStep(&ana, -1, &badOut), XF_BAD_PARAM);
    XF_ASSERT_EQ(bad, XF_MAKE_HANDLE(1u, 3u, 1u));

    // 销毁后：步的只读视图失效
    XfAnalysis_Destroy(&ana);
    XfStepSpec after{};
    std::memset(&after, 0, sizeof(after));
    XF_ASSERT_ST(XfStep_AskSpec(&st1, &after), XF_BAD_PARAM);
    XF_ASSERT_EQ(after.structSize, 0);                // 出参保持原值
    badOut = &bad;
    XF_ASSERT_ST(XfAnalysis_AskStep(&ana, 0, &badOut), XF_BAD_PARAM);
}

/// 负路径：加步的入参与规格校验
void CaseStepNegative()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    XfStep st = XF_MAKE_HANDLE(1u, 5u, 1u);
    XfStep* stOut = &st;
    const XfStepSpec good = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);

    XF_ASSERT_ST(XfAnalysis_AddStep(nullptr, &good, &stOut), XF_BAD_PARAM);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, nullptr, &stOut), XF_BAD_PARAM);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &good, nullptr), XF_BAD_PARAM);
    XF_ASSERT_EQ(st, XF_MAKE_HANDLE(1u, 5u, 1u));    // 出参保持原值

    XfAnalysis nullAna = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfAnalysis_AddStep(&nullAna, &good, &stOut), XF_BAD_PARAM);

    // 规格违规
    XfStepSpec bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.structSize = static_cast<int32_t>(sizeof(XfStepSpec)) + 1;
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.incInitial = 0;                               // 初始增分数须为正
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.incMin = bad.incInitial;                     // 最小增分数须 < 初始
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.incMax = bad.incInitial;                     // 最大增分数须 > 初始
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.maxCutback = -1;                             // 切割次数不得为负
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_TABLE, 1.0, 0.0, 4);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);   // 表 ramp 缺表

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    bad.tablePairs = 2;                              // 非表 ramp 不得携带表
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);

    bad = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 3.0, 4);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &bad, &stOut), XF_BAD_PARAM);   // 首步时间须为 0

    // 合法的一步仍可加（前面的失败**没有**留下半个步）
    const XfStepSpec ok = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &ok, &stOut));
    XfStep got = XF_HANDLE_NULL;
    XfStep* gotOut = &got;
    XF_ASSERT_OK(XfAnalysis_AskStep(&ana, 0, &gotOut));
    XF_ASSERT_EQ(got, st);

    // 步时间不连续 ⇒ XF_BAD_PARAM
    const XfStepSpec jump = MakeStepSpec(XF_STEPKIND_TRANSIENT, XF_RAMP_LINEAR, 2.0, 5.0, 8);
    XF_ASSERT_ST(XfAnalysis_AddStep(&ana, &jump, &stOut), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
}

// ── 步驱动 ──────────────────────────────────────────────────────────────

/// ★ 步驱动：**「后端未接入」是明确的失败**，与「不收敛」**不混同**
///
/// ⚠ **为什么基线变了**：旧实现把「后端未接入」表现为「每次增量尝试都不收敛 ⇒
///   切回 ⇒ 合法终止」（`XF_OK` + `XF_STEP_TERM_MAXCUTBACK` + 一条**占位**故障）
///   ⇒ **「未接入」看起来就是「不收敛」**（裁定 73 子项 1 要消除的正是这一点）；
///   且那条占位故障**恒为** `XF_CONV_F_ITER_LIMIT` ⇒ 宿主永远拿不到真诊断。
///   ⇒ 现口径：**未接入 ⇒ 明确失败**（`XF_NOT_IMPLEMENTED`，MILD；**不写出参**、
///     **不写故障槽**）；「接入但不收敛」才是 `XF_OK` + 判定 + 故障。
///
/// ★ **顺带钉住「接线」的可观测形态**：步驱动开始时**复位本分析自己的**故障槽 ⇒
///   ① 复位**只**发生在这个分析的 ctx 上（别的分析的槽不受影响 ⇒ 变异可检出）；
///   ② 「未接入」之后槽是**空的** ⇒ 读端拿到的是「无故障」而不是「不收敛」。
void CaseRunStepBackendNotWired()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st = XF_HANDLE_NULL;
    XfStep* stOut = &st;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

    // 取本分析的 ctx，并**预置**一条判定（模拟「上一步留下的判定」）
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    XF_ASSERT_TRUE(ctx != nullptr);
    const XfConvergeFault seeded = MakeFault(XF_CONV_F_ITER_LIMIT, 99, 3, 2, 1.0, 0.25);
    XF_ASSERT_OK(XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CUTBACK), &seeded));
    XF_ASSERT_EQ(ctx->fault.hasVerdict, 1);
    XF_ASSERT_EQ(ctx->fault.hasFault, 1);

    // 另一个分析（**先于**步驱动存在 ⇒ 接线若把 ctx 交接错对象，槽会被动到）
    XfAnalysis other = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &other));
    XfSolverCtx* otherCtx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&other, &otherCtx));
    XF_ASSERT_OK(XfSolver_ReportVerdict(otherCtx, static_cast<int32_t>(XF_STEP_CUTBACK), &seeded));

    // ★ 步驱动：**明确失败**（不是 `XF_OK`，也不是 `XF_BAD_PARAM`）
    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    res.outcome = 12345;                     // 哨兵
    res.stepId = 777;
    res.incCount = 42;
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, &st, &res), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(res.outcome, 12345);        // 出参保持原值（失败即「没有这个结果」）
    XF_ASSERT_EQ(res.stepId, 777);
    XF_ASSERT_EQ(res.incCount, 42);

    // ★ **故障槽被复位** ⇒「未接入」**不写**故障 ⇒ 不会看起来像「不收敛」
    XF_ASSERT_EQ(ctx->fault.hasVerdict, 0);
    XF_ASSERT_EQ(ctx->fault.hasFault, 0);
    XF_ASSERT_EQ(ctx->fault.fault.code, XF_CONV_F_NONE);
    XF_ASSERT_EQ(ctx->fault.fault.stepId, 0);
    XF_ASSERT_EQ(ctx->fault.fault.tryNums, 0);

    // 读端：没有故障 ⇒ `XF_NOT_IMPLEMENTED`（MILD，**不是** `XF_OK`）
    const XfConvergeFault* view = nullptr;
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == nullptr);

    // 另一个分析的槽**不受影响**（一分析一 ctx ⇒ 不串台）
    XF_ASSERT_EQ(otherCtx->fault.hasVerdict, 1);   // ★ 别的分析的槽没被动过
    XF_ASSERT_EQ(otherCtx->fault.hasFault, 1);
    XF_ASSERT_EQ(otherCtx->fault.fault.stepId, 99);

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&other);
}

/// ★ 步类型分派：**已接入的族走真实路径**，**未接入的族走「后端未接入」的明确失败路径**
///
///   判据：分派**不得**崩、**不得**静默、**不得**把「未接入」伪装成别的码。
///   ⚠ **本用例随族落地而分化**（D-10 裁定 88：`XF_STEPKIND_TRANSIENT` 的族已真实
///   落地 ⇒ 它**不再**走「未接入」路径）。⇒ 故拆成两段断言：
///   ① **已接入**（TRANSIENT）：`RunStep` 返 `XF_OK`、**出参必写**、ctx 故障槽里
///      **有判定**（`hasVerdict == 1`）且**判定与故障成对**（非 CONVERGED ⇒ 故障
///      非空且 `code != XF_CONV_F_NONE`；CONVERGED ⇒ 故障为空）。
///   ② **未接入**（其余 7 类）：仍走「后端未接入」路径 ⇒ `XF_NOT_IMPLEMENTED` ·
///      **不写出参**（出参保持原值）· **不写故障槽**（不与「不收敛」混同）。
void CaseRunStepAllKinds()
{
    const XfAnalysisSpec spec = MakeSpec(1);

    // ── ① 已接入的族：TRANSIENT（D-10 裁定 88：族已真实落地）与
    //      MODAL（裁定 94：Spectral 族已真实落地）──────────────────────────
    const XfStepKind wiredKinds[] = {XF_STEPKIND_TRANSIENT, XF_STEPKIND_MODAL};
    const size_t wiredNums = sizeof(wiredKinds) / sizeof(wiredKinds[0]);
    for (size_t w = 0; w < wiredNums; w += 1) {
        XfAnalysis ana = XF_HANDLE_NULL;
        XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
        const XfStepSpec s = MakeStepSpec(wiredKinds[w], XF_RAMP_LINEAR, 1.0, 0.0, 4);
        XfStep st = XF_HANDLE_NULL;
        XfStep* stOut = &st;
        XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

        XfStepResult res{};
        std::memset(&res, 0, sizeof(res));
        res.outcome = 12345;
        XF_ASSERT_OK(XfAnalysis_RunStep(&ana, &st, &res));
        // 出参**必填**（即使不收敛也要写）⇒ 原值 12345 必须被覆盖
        XF_ASSERT_NE(res.outcome, 12345);

        // 该分析的槽**有判定**（族每次返 XF_OK 都写一次判定）
        XfSolverCtx* ctx = nullptr;
        XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
        XF_ASSERT_EQ(ctx->fault.hasVerdict, 1);

        // **判定与故障成对解读**（裁定 52⑤）：读回的判定必须自带一致的故障视图
        XfFaultVerdict v{};
        std::memset(&v, 0, sizeof(v));
        XF_ASSERT_OK(XfSolver_AskVerdict(ctx, &v));
        XF_ASSERT_EQ(v.hasVerdict, 1);
        if (v.outcome == static_cast<int32_t>(XF_STEP_CONVERGED)) {
            XF_ASSERT_EQ(v.hasFault, 0);
            XF_ASSERT_TRUE(v.fault == nullptr);
        } else {
            XF_ASSERT_NE(v.hasFault, 0);
            XF_ASSERT_TRUE(v.fault != nullptr);
            XF_ASSERT_NE(static_cast<int32_t>(v.fault->code),
                         static_cast<int32_t>(XF_CONV_F_NONE));
        }

        XfAnalysis_Destroy(&ana);
    }

    // ── ② 未接入的族：其余 6 类仍走「后端未接入」的明确失败路径 ──────────────
    const XfStepKind kinds[] = {
        XF_STEPKIND_STATIC, XF_STEPKIND_HEAT,
        XF_STEPKIND_FLUID, XF_STEPKIND_COUPLED, XF_STEPKIND_OPTIMIZE, XF_STEPKIND_FATIGUE};
    const size_t kindNums = sizeof(kinds) / sizeof(kinds[0]);
    for (size_t i = 0; i < kindNums; i += 1) {
        XfAnalysis ana = XF_HANDLE_NULL;
        XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));
        const XfStepSpec s = MakeStepSpec(kinds[i], XF_RAMP_LINEAR, 1.0, 0.0, 4);
        XfStep st = XF_HANDLE_NULL;
        XfStep* stOut = &st;
        XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

        XfStepResult res{};
        std::memset(&res, 0, sizeof(res));
        res.outcome = 12345;
        XF_ASSERT_ST(XfAnalysis_RunStep(&ana, &st, &res), XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(res.outcome, 12345);

        // 该分析的槽**空**（未接入 ⇒ 不写故障 ⇒ 不与「不收敛」混同）
        XfSolverCtx* ctx = nullptr;
        XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
        XF_ASSERT_EQ(ctx->fault.hasVerdict, 0);
        XF_ASSERT_EQ(ctx->fault.hasFault, 0);

        XfAnalysis_Destroy(&ana);
    }
}

/// ★ `XfSolver_AskFault`：按分析取该分析 ctx 故障槽的**只读转发**
///
///   判据：① 转发的就是**该分析自己的**槽（零拷贝只读视图 ⇒ 与 ctx 内的故障槽
///     **同址**）；② 分析不存在 / 已销毁 / 参数非法 ⇒ **失败且不写出参**；
///     ③ 槽内无故障 ⇒ `XF_NOT_IMPLEMENTED`（MILD，**不是**失败）且不写出参。
void CaseAskFaultForward()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    // 槽内无故障 ⇒ `XF_NOT_IMPLEMENTED`（出参保持原值）
    const XfConvergeFault* view = nullptr;
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == nullptr);

    // 写入一条故障（**族侧写槽的等价动作**）⇒ 转发取回的是**同一个槽**的视图
    XfSolverCtx* ctx = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx));
    const XfConvergeFault seeded = MakeFault(XF_CONV_F_FORCE_RESIDUAL, 7, 3, 2, 1.0, 0.5);
    XF_ASSERT_OK(XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CUTBACK), &seeded));

    const XfConvergeFault* got = nullptr;
    XF_ASSERT_OK(XfSolver_AskFault(&ana, &got));
    XF_ASSERT_TRUE(got != nullptr);
    if (got != nullptr) {
        // ★ 零拷贝只读视图 ⇒ 与 ctx 内的故障槽**同址**
        XF_ASSERT_TRUE(static_cast<const void*>(got) ==
                       static_cast<const void*>(&ctx->fault.fault));
        XF_ASSERT_EQ(got->code, XF_CONV_F_FORCE_RESIDUAL);
        XF_ASSERT_EQ(got->stepId, 7);
        XF_ASSERT_EQ(got->incId, 3);
    }

    // 负路径：空分析 / 空出参 / 不存在的句柄 ⇒ `XF_BAD_PARAM` 且**不写出参**
    const XfConvergeFault* keep = SentinelFault();
    XF_ASSERT_ST(XfSolver_AskFault(nullptr, &keep), XF_BAD_PARAM);
    XF_ASSERT_TRUE(keep == SentinelFault());
    XF_ASSERT_ST(XfSolver_AskFault(&ana, nullptr), XF_BAD_PARAM);

    XfAnalysis bogus = XF_MAKE_HANDLE(1u, 9u, 1u);      // 不存在的槽
    const XfConvergeFault* keep2 = SentinelFault();
    XF_ASSERT_ST(XfSolver_AskFault(&bogus, &keep2), XF_BAD_PARAM);
    XF_ASSERT_TRUE(keep2 == SentinelFault());

    // 销毁后 ⇒ 借用失效 ⇒ `XF_BAD_PARAM` 且不写出参
    XfAnalysis_Destroy(&ana);
    const XfConvergeFault* keep3 = SentinelFault();
    XF_ASSERT_ST(XfSolver_AskFault(&ana, &keep3), XF_BAD_PARAM);
    XF_ASSERT_TRUE(keep3 == SentinelFault());
}

/// 负路径：步驱动的入参
void CaseRunStepNegative()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st = XF_HANDLE_NULL;
    XfStep* stOut = &st;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

    XfStepResult res{};
    std::memset(&res, 0, sizeof(res));
    res.outcome = 12345;                             // 哨兵
    XF_ASSERT_ST(XfAnalysis_RunStep(nullptr, &st, &res), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);                // 出参保持原值
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, nullptr, &res), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);
    XF_ASSERT_ST(XfAnalysis_RunStep(&ana, &st, nullptr), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);

    // 步不属于该分析 ⇒ 拒绝
    XfAnalysis other = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &other));
    XF_ASSERT_ST(XfAnalysis_RunStep(&other, &st, &res), XF_BAD_PARAM);
    XF_ASSERT_EQ(res.outcome, 12345);

    XfAnalysis_Destroy(&ana);
    XfAnalysis_Destroy(&other);
}

// ── ramp 求值 ───────────────────────────────────────────────────────────

/// ramp 闭集：λ(τ) 与解析导数；失败不写出参
void CaseRamp()
{
    double lam = -1.0;
    double dlam = -1.0;

    // 恒定
    XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_CONST, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 1.0, 0.0);
    XF_ASSERT_NEAR(dlam, 0.0, 0.0);

    // 线性
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.5, 0.0);
    XF_ASSERT_NEAR(dlam, 1.0, 0.0);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.0, 0.0);

    // 阶跃：τ=0 为 0，τ>0 为 1
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_STEP, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.0, 0.0);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 1.0, 0.0);

    // 指数（按固定 α 归一 ⇒ λ(1)=1）
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_EXP, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.0, 1e-15);
    XF_ASSERT_OK(XfRamp_Eval(&s, 1.0, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 1.0, 1e-12);

    // 正弦
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_SIN, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.7071067811865476, 1e-12);
    XF_ASSERT_NEAR(dlam, 1.1107207345395915, 1e-12);

    // 平滑（二阶连续）
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_SMOOTH, 1.0, 0.0, 4);
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.5, 0.0);
    XF_ASSERT_NEAR(dlam, 1.5, 0.0);

    // 表插值
    double table[4] = {0.0, 0.0, 1.0, 1.0};
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_TABLE, 1.0, 0.0, 4);
    s.rampTable = table;
    s.tablePairs = 2;
    XF_ASSERT_OK(XfRamp_Eval(&s, 0.5, &lam, &dlam));
    XF_ASSERT_NEAR(lam, 0.5, 1e-15);
    XF_ASSERT_NEAR(dlam, 1.0, 1e-15);

    // 用户 ramp：冻结的步规格不携带回调字段 ⇒ 不可求值（MILD）
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_USER, 1.0, 0.0, 4);
    lam = -1.0;
    XF_ASSERT_ST(XfRamp_Eval(&s, 0.5, &lam, &dlam), XF_NOT_IMPLEMENTED);
    XF_ASSERT_NEAR(lam, -1.0, 0.0);                   // 出参保持原值

    // τ 越界 ⇒ XF_BAD_PARAM 且不写出参
    s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    lam = -1.0;
    dlam = -1.0;
    XF_ASSERT_ST(XfRamp_Eval(&s, 1.5, &lam, &dlam), XF_BAD_PARAM);
    XF_ASSERT_NEAR(lam, -1.0, 0.0);
    XF_ASSERT_NEAR(dlam, -1.0, 0.0);
    XF_ASSERT_ST(XfRamp_Eval(&s, -0.1, &lam, &dlam), XF_BAD_PARAM);
    XF_ASSERT_NEAR(lam, -1.0, 0.0);

    // 空指针
    XF_ASSERT_ST(XfRamp_Eval(nullptr, 0.5, &lam, &dlam), XF_BAD_PARAM);
    XF_ASSERT_ST(XfRamp_Eval(&s, 0.5, nullptr, &dlam), XF_BAD_PARAM);
}

/// 步重启：增量号须落在已提交范围内
void CaseRestart()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &ana));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st = XF_HANDLE_NULL;
    XfStep* stOut = &st;
    XF_ASSERT_OK(XfAnalysis_AddStep(&ana, &s, &stOut));

    XF_ASSERT_OK(XfStep_Restart(&st, 0));            // 尚未提交任何增量 ⇒ 只有 0 合法
    XF_ASSERT_ST(XfStep_Restart(&st, 1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfStep_Restart(&st, -1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfStep_Restart(nullptr, 0), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
    XF_ASSERT_ST(XfStep_Restart(&st, 0), XF_BAD_PARAM);   // 销毁后步视图失效
}

/// 确定性：规格完全相同的两个分析 ⇒ 步驱动的**返回码**与 **ctx 槽状态**逐字节相同
void CaseDeterminism()
{
    const XfAnalysisSpec spec = MakeSpec(1);
    XfAnalysis a1 = XF_HANDLE_NULL;
    XfAnalysis a2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a1));
    XF_ASSERT_TRUE(CreateAnalysis(spec, &a2));

    const XfStepSpec s = MakeStepSpec(XF_STEPKIND_STATIC, XF_RAMP_LINEAR, 1.0, 0.0, 4);
    XfStep st1 = XF_HANDLE_NULL;
    XfStep st2 = XF_HANDLE_NULL;
    XfStep* st1Out = &st1;
    XfStep* st2Out = &st2;
    XF_ASSERT_OK(XfAnalysis_AddStep(&a1, &s, &st1Out));
    XF_ASSERT_OK(XfAnalysis_AddStep(&a2, &s, &st2Out));

    XfStepResult r1{};
    XfStepResult r2{};
    std::memset(&r1, 0, sizeof(r1));
    std::memset(&r2, 0, sizeof(r2));
    r1.outcome = 12345;
    r2.outcome = 12345;
    XF_ASSERT_ST(XfAnalysis_RunStep(&a1, &st1, &r1), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfAnalysis_RunStep(&a2, &st2, &r2), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(std::memcmp(&r1, &r2, sizeof(r1)) == 0);

    // ★ 两个分析的**故障槽状态**逐字节相同（步驱动只碰自己的槽）
    XfSolverCtx* c1 = nullptr;
    XfSolverCtx* c2 = nullptr;
    XF_ASSERT_OK(XfSolver_AskCtx(&a1, &c1));
    XF_ASSERT_OK(XfSolver_AskCtx(&a2, &c2));
    XF_ASSERT_TRUE(std::memcmp(&c1->fault, &c2->fault, sizeof(XfFaultCtx)) == 0);

    // 同一 ctx 连读两次判定 ⇒ 逐位相同（通道里没有隐藏状态）
    XfFaultVerdict v1{};
    XfFaultVerdict v2{};
    std::memset(&v1, 0, sizeof(v1));
    std::memset(&v2, 0, sizeof(v2));
    XF_ASSERT_ST(XfSolver_AskVerdict(c1, &v1), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfSolver_AskVerdict(c1, &v2), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(std::memcmp(&v1, &v2, sizeof(v1)) == 0);

    XfAnalysis_Destroy(&a1);
    XfAnalysis_Destroy(&a2);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 Analysis 族真实化（D-10 裁定 63）===\n");
    CaseCreateDestroy();
    CaseCreateNegative();
    CaseCtxUnique();
    CaseCtxNegative();
    CaseCtxAfterDestroy();
    CaseCtxInitSingleSource();
    CaseAddAskStep();
    CaseStepNegative();
    CaseRunStepBackendNotWired();
    CaseRunStepAllKinds();
    CaseRunStepNegative();
    CaseAskFaultForward();
    CaseRamp();
    CaseRestart();
    CaseDeterminism();
    XfTest::Report("Unit/Solver/Analysis");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
