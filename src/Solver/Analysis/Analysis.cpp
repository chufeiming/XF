/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Analysis.cpp
 *  模块:   solver（L8 编排） / analysis（分析对象与步序列的真实实现）
 *  职责:   实现 Analysis.h 的八个入口（分析生命周期、步登记与查询、步驱动、
 *          步规格查询、步重启、ramp 求值），并实现 LayerCtx.h 的**借用入口**
 *          —— 层内上下文即**分析对象的内嵌成员**
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件把「分析」从桩变成真实对象**：分析对象持有一份**定长内嵌**的
 *      层内上下文（`XfSolverCtx`）与自己的步序列 ⇒ 层内上下文随分析存活、
 *      **随分析销毁失效** ⇒「一分析一 ctx」由**对象布局**保证（裁定 172/63）。
 *
 *      **借用的绑定形态：向分析对象索取**。`XfSolver_AskCtx`（**公共头已声明**，
 *      本项**不新增任何公共声明**）在本文件实现：句柄 → 全局分析表 → 分析对象
 *      的内嵌 `ctx` 成员 ⇒ 借出**借用视图**（不转移所有权、不可单独释放）。
 *      ⚠ 过渡绑定表形态的同名定义已随 `L8-CTX-BINDING-MIGRATE` 删除（裁定 72）
 *      ⇒ 本文件是 `XfSolver_AskCtx` 的**唯一**定义。
 *
 *      **上下文初始化一律经公共入口 `XfSolverCtx_Init`**（**单一实现**，裁定 72
 *      的 G-7）：本文件曾自带一份**逐行等价**的第二份实现 ⇒ 两处可能**静默漂移**。
 *
 *      **状态码与数值失败严格分离**：步不收敛**不走状态码**，走
 *      `XfStepResult.outcome` + 写进该分析 ctx 故障槽的结构化故障
 *      （`Solver/Fault.h`）；本文件**不**把「不收敛」降级成成功。
 *
 *      **本项不含任何求解算法**：步驱动实现的是**增量循环与切回记账**骨架，
 *      求解后端的接入点是循环内**唯一一处真实调用**（见 `RunStep`）：本分析的
 *      内嵌 ctx 交给**族入口**（族入口首参即 `void* ctx`）⇒ 族把判定写进**同一
 *      个** ctx 的故障槽（`Solver/Fault.h`），本层再**读回**判定并据此推进。
 *      ⚠ **「未接入」与「不收敛」不混同**：前者**明确失败**（不写出参、不写故障槽）。
 *
 *      **确定性**：无随机数、无哈希序遍历、无并行归约树；槽位分配是**线性扫描**、
 *      步序号连续递增、ramp 表按下标**升序**扫描 ⇒ 同一输入序列逐位可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/analysis、solver/layerctx、solver/fault、
 *          solver/{transient,heat,spectral,optimization}、core/handle、core/mem
 *  导出:   XfAnalysis_Create、XfAnalysis_AddStep、XfAnalysis_RunStep、
 *          XfAnalysis_AskStep、XfStep_AskSpec、XfStep_Restart、XfRamp_Eval、
 *          XfAnalysis_Destroy、XfSolver_AskCtx
 *  不变量: 一切失败保持出参原值；ctx 恒由 `XfSolverCtx_Init` 初始化；同一分析两次
 *          借用返回同一 ctx；步序号连续；族入口恒拿到**本分析自己的** ctx
 *  线程:   分析对象 ctx-confined；加步与销毁在**私有自旋锁**内串行化
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 175 承载实现：分析对象 + ctx 内嵌成员）
 *      2026-10-20  rev2  **技术债归一**（`L8-CTX-INIT-SINGLE` · D-10 裁定 72
 *                        登记的 G-7）：删除自带的 `InitCtxInPlace`（与公共入口
 *                        逐行等价的**第二份实现**）⇒ 改为调用公共入口
 *                        `XfSolverCtx_Init` ⇒ ctx 初始化**一次实现、一次真值**；
 *                        补编译期断言钉死「故障槽恒在偏移 0」（裁定 172 ①）
 *      2026-10-20  rev3  **求解后端接线**（`L8-CTX-WIRING` · D-10 裁定 73 子项 1）：
 *                        ① `RunStep` 的接入点由「注释标记」改为**真实调用**：按步类型
 *                           分派到族入口，**首参 = 本分析的内嵌 ctx**（族入口首参即
 *                           `void* ctx`）⇒ 族可把判定写进**同一** ctx 的故障槽；
 *                        ② 「后端未接入」（族侧返 `XF_NOT_IMPLEMENTED`）与「接入但
 *                           不收敛」**分道**：前者**明确失败**（`XF_NOT_IMPLEMENTED`、
 *                           MILD；**不写出参**、**不写故障槽**），后者 `XF_OK` +
 *                           判定（outcome ≠ CONVERGED）+ 故障 ⇒ **不混同**；
 *                        ③ 步驱动**读回**族写进 ctx 的判定并据此推进（提交 / 切回 /
 *                           合法终止），步末做**二次合并**（族给的诊断 + 步级记账）
 *                           ⇒ 故障里不再是写死的占位值；
 *                        ④ 步驱动开始时**复位本分析自己的**故障槽 ⇒ 上一步的判定
 *                           不串台（别的分析的槽不受影响）；
 *                        ⚠ **公共面零变化**（未动任何公共头 ⇒ ABI 快照零漂移）。
 *      2026-10-20  rev4  **负责人硬化订正**（裁定 77）：步末补写判定时**不再吞掉**
 *                        `XfSolver_ReportVerdict` 的返回码（原为 `(void)` 丢弃）⇒
 *                        **写不出故障/判定就绝不能报成功**（`Solver/Fault.h` 的
 *                        不变量「写不出故障的上报路径恒返 XF_BAD_PARAM（不降级
 *                        XF_OK）」，裁定 52⑤）⇒ 上报失败即返回 XF_BAD_PARAM
 *                        且**不写 result**（失败即「没有这个结果」）。
 *                        ⚠ **公共面零变化**（纯实现内）· ABI 快照零漂移。
 *      2026-10-20  rev5  **族私有状态表的惰性创建**（D-10 裁定 78 的
 *                        D1/D2/D4/D6/D7）：① 新增**内核私有头**的引用
 *                        （`SolverInternal.h` ⇒ 族私有状态表的**布局唯一事实
 *                        源**；裸文件名 include ⇒ 需 `xf_solver` 目标把
 *                        `src/Solver` 加进包含路径）；② 新增 `EnsureFamilyState`：
 *                        首次分派某族**之前**惰性创建该族的状态槽（表与族状态
 *                        块**全部**从**分析自己的 Arena** 分配 ⇒ 随分析销毁
 *                        整体释放 ⇒ **无泄漏、无跨分析串台**；**族只填自己的
 *                        槽，不分配、不释放**）；③ 挂载点 `familyState` 在
 *                        族被启用前**保持为空**（`Solver/LayerCtx.h` 的公开
 *                        承诺：「空壳上下文」）；④ 族私有状态是**分析级**的
 *                        ⇒ **跨步累积、不随步清**（故障槽仍是**步级**、每步
 *                        复位）。
 *                        ⚠ **公共面零变化**（纯实现内）· ABI 快照零漂移。
 *      2026-10-20  rev6  **谱分析族的私有状态槽惰性创建**（3′ 子项② 的**第 2
 *                        族** · `L8-FAM-SPECTRAL-VERDICT`）：`XF_STEPKIND_MODAL`
 *                        分派路径**首次分派本族之前**惰性创建 `XF_FAMILY_SPECTRAL`
 *                        的状态槽（与瞬态族同款 ⇒ 分配在**分析自己的 Arena**
 *                        ⇒ 随分析销毁整体释放；**族只填自己的槽，不分配、
 *                        不释放**）。⚠ 未启用该族时挂载点保持为空（`Solver/
 *                        LayerCtx.h` 的公开承诺）⇒ **公共面零变化**。
 *      2026-10-20  rev7  **层级口径：族级数值失败码不得从编排级外泄**（裁定 95）：
 *                        族级入口的散文**可以**承诺**段语义正确**的码（Spectral 的
 *                        `XF_LINALG_NO_CONVERGE`）⇒ 但**编排级**入口
 *                        `XfAnalysis_RunStep` 的**冻结**公共承诺是「**数值不收敛
 *                        不产生错误码**，只体现于 `result.outcome`」
 *                        （`include/XF/Solver/Analysis.h`）⇒ ⇒ 本层把族返回的
 *                        **数值失败码翻译成判定**（读回族写进同一 ctx 的成对判定
 *                        ⇒ 按判定推进 ⇒ 返 `XF_OK`）⇒ **族级码不外泄**；
 *                        ⚠ 若族返数值失败码却**没写判定** ⇒ 读回失败 ⇒
 *                        `XF_BAD_PARAM`（不伪装成功，裁定 164⑤）；
 *                        ⚠ **白名单只列段语义正确的码** ⇒ **MATH 段**的
 *                        `XF_MATH_NO_CONVERGE`（裁定 78 类甲要撤的）**不在此列**
 *                        ⇒ 仍原样外泄。
 *                        ⚠ **公共面零变化**（纯实现内）· ABI 快照零漂移。
 *      2026-10-20  rev8  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：随
 *                        公共头 `XfAnalysis_Create` / `XfAnalysis_AddStep` /
 *                        `XfAnalysis_AskStep` 的出参由 `T**` 改为 `T*` ⇒ 本文件
 *                        三处写句柄处由 `**x = ...` 改为 `*x = ...`（写**句柄值**）
 *                        ⇒ **契约缺口 G-1 关闭**（旧的双指针绕行写法废止）。
 *                        ⚠ **公共面之外零变化**（纯实现内）· ABI 由负责人重基线。
 *      2026-10-21  rev9  **新增层内核内接缝 `XfSolver_AskFamilyState`**
 *                        （D-10 裁定 115 丙-3 · `L8-FAM-FATIGUE-CURVE-IMPL`）：
 *                        ① 打开「句柄 → 分析私有数据」的**层内**通道（族私有状态块
 *                        的**分配点唯一仍在本层** ⇒ 族只填槽、不分配、不释放）；
 *                        ② **世代号判别**：本层能区分「句柄形态非法」（⇒
 *                        XF_BAD_PARAM）与「世代号不匹配 / 分析已销毁」（⇒
 *                        XF_STALE_HANDLE）——**公共入口做不到这个区分**（一律
 *                        XF_BAD_PARAM）⇒ 疲劳曲线的分析级入口据此兑现冻结头的
 *                        XF_STALE_HANDLE 承诺。
 *                        ⚠ **公共面之外零变化**（私有头 + 内部符号）⇒ ABI 零贡献。
 *============================================================================*/
#include "XF/Solver/core/Analysis.h"

#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"
#include "XF/Solver/physics/Heat.h"
#include "XF/Solver/physics/Fluid.h"
#include "XF/Solver/algo/Optimization.h"
#include "XF/Solver/physics/Spectral.h"
#include "XF/Solver/algo/Transient.h"

// 族私有状态表的**布局**（内核私有头；裸文件名 include ⇒ 由 `xf_solver` 目标
//   把 `src/Solver` 加进包含路径。先例：`xf_linalg` 的 `src/Linalg`）。
#include "SolverInternal.h"

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace {

// ── 编译期硬约定（裁定 172 ①）──────────────────────────────────────────
//   「故障槽是层内上下文的**首个数据成员**（偏移 0）」是硬约定：九族入口把
//   `void* ctx` 直接交给 `XfSolver_ReportVerdict` 时，写的正是本上下文的故
//   障槽 ⇒ 一旦布局漂移，故障会被写到别处（静默数据损坏）⇒ 编译期钉死。
//   ⚠ 置于**匿名命名空间内**（与 `Linalg/Iter/Iter.cpp`、`Solver/Convergence/
//   Convergence.cpp` 同款）：文件作用域的顶层 `static_assert` 会被 G9 门禁
//   误判成「散落接缝声明」（无头承载的顶层声明）。
static_assert(offsetof(XfSolverCtx, fault) == 0,
              "故障槽必须是层内上下文的**首个数据成员**（裁定 172 ① 的硬约定）");
static_assert(offsetof(XfSolverCtx, structSize) ==
                  offsetof(XfSolverCtx, fault) + sizeof(XfFaultCtx),
              "层内上下文的 structSize 必须紧随故障槽之后");

// ── 容量与常量（**固定上限**：耗尽即明确失败，不动态增长）────────────────

/// 分析句柄表容量（槽位 0 保留 ⇒ 实际可用 1..kAnalysisSlotCap）
constexpr uint32_t kAnalysisSlotCap = 1024u;
/// 步句柄表容量（同上）
constexpr uint32_t kStepSlotCap = 4096u;
/// 句柄的域号（分析与步都是**进程级实体**，不是分区内实体 ⇒ 统一用域 1）
constexpr uint32_t kHandleDomain = 1u;
/// 世代号掩码（句柄的世代字段只有 8 位 ⇒ 每槽复用 256 次才回卷）
constexpr uint32_t kGenMask = 0xFFu;
/// 步时间连续性判定的相对容差（浮点相加的舍入裕度；**确定性**：固定常量）
constexpr double kStepTimeTol = 1.0e-9;
/// 指数 ramp 的归一化系数（**冻结的步规格不携带 α 字段** ⇒ 取固定值；
///   契约缺口登记于证据报告）
constexpr double kExpAlpha = 1.0;
/// π（避免依赖 M_PI 的可移植性）
constexpr double kPi = 3.14159265358979323846;

// ── 内部形态（**布局私有**：只经本文件的公共入口访问）────────────────────

/// 步记录（**由所属分析的 Arena 承载** ⇒ 随分析销毁整体失效）
struct StepSlot {
    XfHandle  ownerAna;        ///< 所属分析句柄（值拷贝；用于「步是否属于该分析」判定）
    int64_t   stepId;          ///< 分析内步序号（0 起、连续）
    XfStepSpec spec;           ///< 步规格（值拷贝；rampTable 指向 Arena 内的深拷贝）
    int64_t   committedIncs;   ///< 已提交增量数（步重启的合法上界）
    int64_t   restartInc;      ///< 步重启起点（增量号）
    uint32_t  gen;             ///< 世代号（槽位复用后旧句柄可检出）
    uint8_t   live;            ///< 1 = 槽位占用
    uint8_t   pad[3];
};

/// 分析对象（**由自己的 Arena 承载** ⇒ 销毁即整体释放，无逐对象释放）
struct AnalysisImpl {
    XfSolverCtx      ctx;         ///< **层内上下文：内嵌定长成员**（首字段即故障槽）⇒ 零堆分配
    XfArena*         arena;       ///< 所属 Arena（步记录、步槽位数组、ramp 表副本在此）
    XfMesh           mesh;        ///< 关联网格（句柄值拷贝；活性判定属网格层）
    XfParallelConfig parallel;    ///< 并行配置（值拷贝）
    XfFamilyTable*   familyTable; ///< 族私有状态表（**惰性创建**；见 `EnsureFamilyState`）
    int32_t          domainNums;  ///< 并行域数（≥1）
    int32_t          stepCount;   ///< 已登记步数
    int32_t          stepCap;     ///< 步槽位数组容量
    uint32_t*        stepSlots;   ///< 步的全局槽位号数组（Arena 内）
    uint32_t         gen;         ///< 世代号
    uint8_t          live;        ///< 1 = 对象存活
    uint8_t          pad[3];
};

/// 分析句柄表（**函数内 static**：不落文件作用域；零初始化 ⇒ 全为空槽）
struct AnalysisTableT {
    AnalysisImpl* slot[kAnalysisSlotCap];
    uint32_t      gen[kAnalysisSlotCap];   ///< 每槽世代号（复用时 +1 ⇒ 旧句柄可检出）
};

/// 取分析句柄表（函数内 static ⇒ 初始化线程安全，且不触发静态可变状态规则）
AnalysisTableT& AnalysisTable()
{
    static AnalysisTableT table;
    return table;
}

/// 步句柄表（同上）
struct StepTableT {
    StepSlot* slot[kStepSlotCap];
    uint32_t  gen[kStepSlotCap];   ///< 每槽世代号
};

/// 取步句柄表（函数内 static）
StepTableT& StepTable()
{
    static StepTableT table;
    return table;
}

/// 表操作的自旋锁（**私有**：仓内无互斥原语，见 `Core/Thread.h` 的线程条）
std::atomic_flag& TableLock()
{
    static std::atomic_flag lock;   // C++20：默认构造即为**清**状态
    return lock;
}

/// 临界区守卫（无竞争时只有一次 test_and_set）
class TableGuard
{
public:
    TableGuard()
    {
        while (TableLock().test_and_set(std::memory_order_acquire)) {
            // 自旋：临界区只有「认领槽位 + 登记」几条指令
        }
    }
    ~TableGuard() { TableLock().clear(std::memory_order_release); }
    TableGuard(const TableGuard&) = delete;
    TableGuard& operator=(const TableGuard&) = delete;
};

// ── 句柄解析 ────────────────────────────────────────────────────────────

/// 句柄 → 分析对象；非法或悬空句柄返回空指针（调用方转 XF_BAD_PARAM）
AnalysisImpl* ResolveAnalysis(XfHandle h)
{
    if (XF_HANDLE_VALID(h) != XF_OK) {
        return nullptr;
    }
    const uint64_t s = XF_HANDLE_SLOT(h);
    if (s == 0u || s > static_cast<uint64_t>(kAnalysisSlotCap)) {
        return nullptr;   // ⚠ 先判越界：否则按槽位下标读会越界
    }
    AnalysisImpl* a = AnalysisTable().slot[s - 1u];
    if (a == nullptr || a->live == 0u) {
        return nullptr;
    }
    if (XF_HANDLE_GEN(h) != a->gen) {
        return nullptr;   // 世代号不符 = 悬空句柄
    }
    return a;
}

/// 句柄 → 步记录；非法或悬空句柄返回空指针
StepSlot* ResolveStep(XfHandle h)
{
    if (XF_HANDLE_VALID(h) != XF_OK) {
        return nullptr;
    }
    const uint64_t s = XF_HANDLE_SLOT(h);
    if (s == 0u || s > static_cast<uint64_t>(kStepSlotCap)) {
        return nullptr;
    }
    StepSlot* r = StepTable().slot[s - 1u];
    if (r == nullptr || r->live == 0u) {
        return nullptr;
    }
    if (XF_HANDLE_GEN(h) != r->gen) {
        return nullptr;   // 世代号不符 = 悬空句柄
    }
    return r;
}

// ── 上下文与步规格的小工具 ──────────────────────────────────────────────

/// 步规格的**结构性**校验（枚举范围、增量数、切割预算、ramp 表）
XfStatus ValidateStepSpec(const XfStepSpec* spec)
{
    if (spec->structSize != static_cast<int32_t>(sizeof(XfStepSpec))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t kind = static_cast<int32_t>(spec->kind);
    if (kind < static_cast<int32_t>(XF_STEPKIND_STATIC) ||
        kind > static_cast<int32_t>(XF_STEPKIND_FATIGUE)) {
        return XF_BAD_PARAM;      // 步类型越界
    }
    const int32_t ramp = static_cast<int32_t>(spec->ramp);
    if (ramp < static_cast<int32_t>(XF_RAMP_CONST) ||
        ramp > static_cast<int32_t>(XF_RAMP_USER)) {
        return XF_BAD_PARAM;      // ramp 越界
    }
    if (spec->incInitial <= 0) {
        return XF_BAD_PARAM;      // 初始增分数必须为正
    }
    if (spec->incMin <= 0 || spec->incMin >= spec->incInitial) {
        return XF_BAD_PARAM;      // 最小增分数须在 (0, 初始) 内
    }
    if (spec->incMax <= spec->incInitial) {
        return XF_BAD_PARAM;      // 最大增分数须大于初始增分数
    }
    if (spec->maxCutback < 0) {
        return XF_BAD_PARAM;      // 切割次数不得为负
    }
    if (!(spec->tauEnd >= 0.0)) {
        return XF_BAD_PARAM;      // 步内终值非负（NaN 亦被拒）
    }
    if (ramp == static_cast<int32_t>(XF_RAMP_TABLE)) {
        if (spec->tablePairs <= 0 || spec->rampTable == nullptr) {
            return XF_BAD_PARAM;  // 表 ramp 必须带表
        }
    } else if (spec->tablePairs != 0) {
        return XF_BAD_PARAM;      // 非表 ramp 不得携带表
    }
    return XF_OK;
}

/// 步时间连续性判定（首步为 0；后续步的起始时间 = 上一步的结束时刻）
bool StepTimeContinuous(const XfStepSpec* prev, const XfStepSpec* cur)
{
    if (prev == nullptr) {
        return (cur->stepTime == 0.0);      // 首步的绝对起始时间必须是 0
    }
    const double expect = prev->stepTime + prev->tauEnd;
    const double diff = cur->stepTime - expect;
    const double scale = (std::fabs(expect) > 1.0) ? std::fabs(expect) : 1.0;
    return std::fabs(diff) <= kStepTimeTol * scale;
}

/// ramp 求值（**闭集**；解析导数可得；失败不写出参）
XfStatus EvalRamp(const XfStepSpec* spec, double tau, double* lam, double* dlam)
{
    if (spec == nullptr || lam == nullptr) {
        return XF_BAD_PARAM;
    }
    if (spec->structSize != static_cast<int32_t>(sizeof(XfStepSpec))) {
        return XF_BAD_PARAM;
    }
    if (!(tau >= 0.0 && tau <= 1.0)) {
        return XF_BAD_PARAM;      // 归一化时间须在 [0,1]（NaN 亦被拒）
    }
    const int32_t ramp = static_cast<int32_t>(spec->ramp);
    if (ramp < static_cast<int32_t>(XF_RAMP_CONST) ||
        ramp > static_cast<int32_t>(XF_RAMP_USER)) {
        return XF_BAD_PARAM;
    }

    double l = 0.0;
    double d = 0.0;
    switch (spec->ramp) {
    case XF_RAMP_CONST:
        l = 1.0;
        d = 0.0;
        break;
    case XF_RAMP_LINEAR:
        l = tau;
        d = 1.0;
        break;
    case XF_RAMP_STEP:
        l = (tau > 0.0) ? 1.0 : 0.0;
        d = 0.0;                 // τ=0 处的跳变不是导数的一部分
        break;
    case XF_RAMP_EXP: {
        const double den = std::exp(kExpAlpha) - 1.0;
        l = (std::exp(kExpAlpha * tau) - 1.0) / den;
        d = (kExpAlpha * std::exp(kExpAlpha * tau)) / den;
        break;
    }
    case XF_RAMP_SIN:
        l = std::sin(0.5 * kPi * tau);
        d = 0.5 * kPi * std::cos(0.5 * kPi * tau);
        break;
    case XF_RAMP_SMOOTH:
        l = 3.0 * tau * tau - 2.0 * tau * tau * tau;
        d = 6.0 * tau - 6.0 * tau * tau;
        break;
    case XF_RAMP_TABLE: {
        if (spec->tablePairs <= 0 || spec->rampTable == nullptr) {
            return XF_BAD_PARAM;
        }
        const double* t = spec->rampTable;
        const int32_t n = spec->tablePairs;
        for (int32_t i = 0; i + 1 < n; ++i) {
            if (!(t[2 * i] < t[2 * (i + 1)])) {
                return XF_BAD_PARAM;  // τ 必须严格升序，否则插值无定义
            }
        }
        if (tau <= t[0]) {
            l = t[1];
            d = 0.0;
        } else if (tau >= t[2 * (n - 1)]) {
            l = t[2 * (n - 1) + 1];
            d = 0.0;
        } else {
            int32_t i = 0;         // 定位 τ_i ≤ tau < τ_{i+1}（**按下标升序**扫描）
            while ((i + 1 < n) && (tau > t[2 * (i + 1)])) {
                i += 1;
            }
            const double t0 = t[2 * i];
            const double l0 = t[2 * i + 1];
            const double t1 = t[2 * (i + 1)];
            const double l1 = t[2 * (i + 1) + 1];
            d = (l1 - l0) / (t1 - t0);
            l = l0 + (tau - t0) * d;
        }
        break;
    }
    case XF_RAMP_USER:
        // 冻结的 `XfStepSpec` **不携带回调字段** ⇒ 用户 ramp 不可求值（契约缺口）
        return XF_NOT_IMPLEMENTED;
    default:
        return XF_BAD_PARAM;      // 越界枚举
    }

    if (!std::isfinite(l) || !std::isfinite(d)) {
        return XF_OVERFLOW;       // 非有限值出现（数值溢出）
    }
    *lam = l;
    if (dlam != nullptr) {
        *dlam = d;
    }
    return XF_OK;
}

/// 把**族给出的故障**与**步级记账**合并成一步的最终故障（**二次合并**）
///
/// ⚠ 族不知道步级记账（步号 / 增量号 / 尝试次数 / 切割次数 / 增量大小）⇒
///   本层在步末把族写进 ctx 的故障读回来并覆盖步级字段 ⇒ fault 里的定位信息
///   是**真的**（不再是写死的占位值）。
/// ⚠ 族没给故障时**不编造**类别 ⇒ 调用方须先确认「有故障」再调用本函数
///   （否则 `XfSolver_ReportVerdict` 会因「故障无判别类别」而拒收）。
XfConvergeFault MergeStepFault(const XfConvergeFault& fam, int64_t stepId, int64_t incId,
                                int64_t tryNums, double cutbackCount, double incSize)
{
    XfConvergeFault f = fam;                 // 族给出的诊断（类别/接触模式/残差/自由度…）
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.stepId = stepId;
    f.incId = incId;
    f.tryNums = tryNums;
    f.cutbackCount = cutbackCount;
    f.incSize = incSize;
    return f;
}

// ── 族私有状态表（裁定 78 的 D1/D2/D4/D6）────────────────────────────────
//
//   **单表**（表内按族分槽）随**分析**存活：表与族状态块**全部**从分析自己
//   的 Arena 分配 ⇒ 随分析销毁整体释放（**无泄漏、无跨分析串台**）。
//   **族只填自己的槽，不分配、不释放**（D2）⇒ 分配的唯一入口在本文件。
//
//   ⚠ **惰性创建**（D4）：首次分派某族**之前**才创建该族的状态槽 ⇒
//     未启用任何族时挂载点保持为空（`Solver/LayerCtx.h` 的公开承诺：
//     「空壳上下文：只有故障槽是就绪的」）。
//   ⚠ 族私有状态是**分析级**的（D5②）⇒ **跨步累积、不随步清**（能量账
//     是累计量 ⇒ 随步清会把它清零 ⇒ 物理错误）。

/// 惰性创建某族的私有状态槽（**首次分派该族之前**调用）
/// @param impl 分析对象（提供 Arena 与 ctx）。
/// @param fam  族标识。
/// @return XF_OK；分配失败返回 XF_OOM（**失败即「没有这个结果」**）。
XfStatus EnsureFamilyState(AnalysisImpl* impl, XfFamilyId fam)
{
    if (impl == nullptr) {
        return XF_BAD_PARAM;
    }
    if (impl->familyTable == nullptr) {
        void* raw = nullptr;
        const XfStatus st = XfArena_Calloc(impl->arena, sizeof(XfFamilyTable), &raw);
        if (st != XF_OK) {
            return st;                 // XF_OOM（**失败不写出参**）
        }
        XfFamilyTable* table = static_cast<XfFamilyTable*>(raw);
        table->structSize = static_cast<int32_t>(sizeof(XfFamilyTable));
        table->createdMask = 0;
        impl->familyTable = table;
        impl->ctx.familyState = table; // 挂载点（**宿主不得解引用**）
    }
    XfFamilyTable* table = impl->familyTable;
    const int32_t bit = static_cast<int32_t>(1u << static_cast<uint32_t>(fam));
    if ((table->createdMask & bit) != 0) {
        return XF_OK;                  // 该族槽已创建
    }
    const size_t size = XfFamilyStateSize(fam);
    if (size == 0u) {
        return XF_OK;                  // 该族无私有状态
    }
    void* sraw = nullptr;
    const XfStatus st = XfArena_Calloc(impl->arena, size, &sraw);
    if (st != XF_OK) {
        return st;                     // XF_OOM
    }
    table->slots[static_cast<size_t>(fam)].state = sraw;
    table->slots[static_cast<size_t>(fam)].created = 1;
    table->createdMask |= bit;
    return XF_OK;
}

// ── 求解后端接入（**接线**：把本分析的内嵌 ctx 交给族入口）────────────────
//
//   九族入口的**首参一律是 `void* ctx`**（层内上下文）⇒ 族把判定写进的就是
//   **本分析自己的**故障槽（`Solver/Fault.h`：故障槽在 ctx 的偏移 0）。
//
//   ⚠ 九族入口的**其余形参各不相同**（各自要自己的配置、场、回调…）⇒ 本层
//   **按步类型分派**：每个已接线的族由一个**适配器**调用，配置由**族自身的
//   默认值入口**备好（**不编造任何参数**）；步规格里**没有诚实来源**的参数
//   （场 / 子问题回调 / 曲线名 / 外迭代步数）⇒ 该族**本批不接线**，走「后端
//   未接入」的明确失败路径（**不用假参数凑**：假参数会让族返回
//   `XF_BAD_PARAM`，把「未接入」伪装成「参数非法」）。
//
//   ⚠ **族侧尚未实现**（九族全是桩）⇒ 默认值入口与族入口都恒返
//   `XF_NOT_IMPLEMENTED` ⇒ 本批的每一次步驱动都落在**「后端未接入」**这条
//   明确失败路径上；族侧落地（3′ 子项 2）后，同一处即把 ctx 交给族入口。

/// 求解后端接入点：**把层内上下文交给族入口**（族入口的首参即 `void* ctx`）
///
/// @param impl 本分析对象（提供 ctx 与 Arena；**族私有状态由本层惰性创建**）
/// @param sp   步规格（只读）
/// @param time  本次增量尝试的绝对时间（SI s）
/// @return 族入口的状态码；`XF_NOT_IMPLEMENTED` = **后端未接入**
XfStatus CallSolveBackend(AnalysisImpl* impl, const XfStepSpec* sp, double time)
{
    void* ctx = &impl->ctx;
    switch (sp->kind) {
    case XF_STEPKIND_TRANSIENT: {
        // ★ 首次分派本族**之前**：惰性创建本族的私有状态槽（裁定 78 的 D4）
        //   ⇒ 分配失败（XF_OOM）在本层**明确失败**，不写出参。
        const XfStatus es = EnsureFamilyState(impl, XF_FAMILY_TRANSIENT);
        if (es != XF_OK) {
            return es;
        }
        XfNewmarkConfig cfg{};
        std::memset(&cfg, 0, sizeof(cfg));
        const XfStatus ds = XfTransient_Defaults(&cfg);
        if (ds != XF_OK) {
            return ds;                 // 族侧未实现 ⇒ 「后端未接入」
        }
        int32_t stepInfo = 0;
        return XfTransient_Step(ctx, &cfg, time, &stepInfo);
    }
    case XF_STEPKIND_HEAT: {
        // ★ 首次分派本族**之前**：惰性创建本族的私有状态槽（裁定 78 的 D4）
        //   ⇒ 分配失败（XF_OOM）在本层**明确失败**，不写出参。
        const XfStatus es = EnsureFamilyState(impl, XF_FAMILY_HEAT);
        if (es != XF_OK) {
            return es;
        }
        XfHeatConfig cfg{};
        std::memset(&cfg, 0, sizeof(cfg));
        const XfStatus ds = XfHeat_Defaults(&cfg);
        if (ds != XF_OK) {
            return ds;
        }
        return XfHeat_Step(ctx, &cfg, time);
    }
    case XF_STEPKIND_MODAL: {
        // ★ 首次分派本族**之前**：惰性创建本族的私有状态槽（裁定 78 的 D4）
        //   ⇒ 分配失败（XF_OOM）在本层**明确失败**，不写出参。
        const XfStatus es = EnsureFamilyState(impl, XF_FAMILY_SPECTRAL);
        if (es != XF_OK) {
            return es;
        }
        XfModalConfig cfg{};
        std::memset(&cfg, 0, sizeof(cfg));
        const XfStatus ds = XfSpectral_Defaults(&cfg);
        if (ds != XF_OK) {
            return ds;
        }
        XfSpectralReport report{};
        std::memset(&report, 0, sizeof(report));
        return XfSpectral_Solve(ctx, &cfg, &report);
    }
    case XF_STEPKIND_OPTIMIZE: {
        XfOptConfig cfg{};
        std::memset(&cfg, 0, sizeof(cfg));
        const XfStatus ds = XfOpt_Defaults(&cfg);
        if (ds != XF_OK) {
            return ds;
        }
        XfOptResult result{};
        std::memset(&result, 0, sizeof(result));
        return XfOpt_Solve(ctx, &cfg, &result);
    }
    case XF_STEPKIND_FLUID: {
        // ★ 首次分派本族**之前**：惰性创建本族的私有状态槽（裁定 78 的 D4）
        //   ⇒ 分配失败（XF_OOM）在本层**明确失败**，不写出参。
        const XfStatus es = EnsureFamilyState(impl, XF_FAMILY_FLUID);
        if (es != XF_OK) {
            return es;
        }
        XfFvConfig cfg{};
        std::memset(&cfg, 0, sizeof(cfg));
        const XfStatus ds = XfFluid_Defaults(&cfg);
        if (ds != XF_OK) {
            return ds;
        }
        // ⚠ **`steps` 在编排路径上恒取 1**（裁定 108①）：编排层每次只推进**一个增量**
        //   ⇒ 「本次推进一个增量」是 `steps` 的**唯一诚实来源**；族**内部**的外迭代 /
        //   Picard 迭代由 `cfg` 控制 ⇒ **两个「步数」是不同概念**（裁定 108 的散文要求）。
        return XfFluid_Solve(ctx, &cfg, 1);
    }
    case XF_STEPKIND_STATIC:
    case XF_STEPKIND_COUPLED:
    case XF_STEPKIND_FATIGUE:
    default:
        // ⚠ 本批**不接线**的族：其入口另需**无诚实来源**的参数
        //   · STATIC  → `XfNewton_Solve`   需**场**（分析对象不持有场）
        //   · COUPLED → `XfCoupled_Solve` 需**子问题回调**与**场**
        //   · FATIGUE → `XfFatigue_Life`   需**曲线名**
        //   ⇒ 用假参数凑 ⇒ 族会返回 `XF_BAD_PARAM`（把「未接入」伪装成
        //     「参数非法」）⇒ **不接**，走「未接入」的明确失败路径。
        return XF_NOT_IMPLEMENTED;
    }
}

/// ★ 该状态码是否表示「**数值失败**（迭代未达容差）」而非「内核没把活干完」
///
///   ⚠ **层级口径（裁定 95）**：族级入口的散文**可以**承诺**段语义正确**的码
///   （例：`XfSpectral_Solve` 承诺 `XF_LINALG_NO_CONVERGE` —— LINALG 段 =
///   「迭代未达容差」，且编排层透传该码已有 `Linalg/Sparse.h` 的先例）
///   ⇒ 该码在**族级**可保留；但**编排级**入口 `XfAnalysis_RunStep` 的**冻结**
///   公共承诺是「**数值不收敛不产生错误码**，只体现于 `result.outcome`」
///   （`include/XF/Solver/Analysis.h`）⇒ ⇒ **族级码不得从编排级外泄**
///   ⇒ 本层把它**翻译**成判定（读回族写进 ctx 的成对判定）⇒ 返 `XF_OK`。
///   ⚠ **白名单口径**：只列**段语义正确**的数值失败码 ⇒ **段语义错误**的码
///   （例 MATH 段的 `XF_MATH_NO_CONVERGE` ⇒ 裁定 78 类甲要**撤**的正是它）
///   **不在此列** ⇒ 仍按「族自身的失败」原样外泄。
bool IsNumericFailureCode(XfStatus st)
{
    return st == XF_LINALG_NO_CONVERGE;
}

}  // namespace

extern "C" {

XfStatus XfAnalysis_Create(const XfAnalysisSpec* spec, XfAnalysis* ana)
{
    if (spec == nullptr || ana == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    if (spec->structSize != static_cast<int32_t>(sizeof(XfAnalysisSpec))) {
        return XF_BAD_PARAM;               // 版本化结构体：尺寸必须逐字相符
    }
    if (spec->domainNums < 1) {
        return XF_BAD_PARAM;               // 并行域数须 ≥1
    }
    if (spec->stepReserve < 0) {
        return XF_BAD_PARAM;               // 预留步数不得为负
    }
    if (spec->parallel.structSize != static_cast<int32_t>(sizeof(XfParallelConfig))) {
        return XF_BAD_PARAM;               // 并行配置同样版本化
    }
    if (spec->mesh != XF_HANDLE_NULL && XF_HANDLE_VALID(spec->mesh) != XF_OK) {
        return XF_BAD_PARAM;               // 网格句柄形态非法（空句柄允许）
    }

    // 分配：分析对象本体、步槽位数组、ramp 表副本全部落在**分析自己的 Arena**
    //   ⇒ 销毁 = Arena 整体释放（不混用两套内存纪律）
    const size_t reserve = static_cast<size_t>(spec->stepReserve);
    const size_t hint = sizeof(AnalysisImpl) +
                        reserve * (sizeof(StepSlot) + sizeof(uint32_t)) + 256u;
    XfArena* arena = nullptr;
    XfStatus st = XfArena_Create(hint, &arena);
    if (st != XF_OK) {
        return st;                         // XF_OOM（**失败不写出参**）
    }

    void* raw = nullptr;
    st = XfArena_Calloc(arena, sizeof(AnalysisImpl), &raw);
    if (st != XF_OK) {
        XfArena_Destroy(arena);
        return st;
    }
    AnalysisImpl* impl = static_cast<AnalysisImpl*>(raw);
    impl->arena = arena;
    impl->mesh = spec->mesh;
    impl->parallel = spec->parallel;
    impl->familyTable = nullptr;        // 族私有状态表：**惰性创建**（裁定 78 的 D4）
    impl->domainNums = spec->domainNums;
    impl->stepCount = 0;
    impl->stepCap = 0;
    impl->stepSlots = nullptr;
    impl->live = 1u;
    // 层内上下文：**经公共入口初始化**（**单一实现** ⇒ 一次实现、一次真值；
    //   D-10 裁定 72 的 G-7）。⚠ 失败即**整体回滚**（Arena 释放 ⇒ 不留半个
    //   初始化好的对象外泄），且**不写出参**。
    st = XfSolverCtx_Init(&impl->ctx);
    if (st != XF_OK) {
        XfArena_Destroy(arena);
        return st;
    }

    // 步槽位数组（按预留步数一次性开好；后续按需翻倍增长）
    if (reserve > 0u) {
        void* sraw = nullptr;
        st = XfArena_Calloc(arena, reserve * sizeof(uint32_t), &sraw);
        if (st != XF_OK) {
            XfArena_Destroy(arena);
            return st;
        }
        impl->stepSlots = static_cast<uint32_t*>(sraw);
        impl->stepCap = static_cast<int32_t>(reserve);
    }

    // 认领全局槽位（**线性扫描**：不落文件作用域、零初始化 ⇒ 全为空槽）
    uint32_t slot = 0u;
    {
        TableGuard guard;
        for (uint32_t i = 0u; i < kAnalysisSlotCap; ++i) {
            if (AnalysisTable().slot[i] == nullptr) {
                slot = i + 1u;
                break;
            }
        }
        if (slot == 0u) {
            XfArena_Destroy(arena);
            return XF_OOM;                 // 槽位耗尽 ⇒ 明确失败
        }
        uint32_t& g = AnalysisTable().gen[slot - 1u];
        g = (g + 1u) & kGenMask;           // 每槽世代号 +1（回卷 ⇒ 8 位 ABA，见 Handle.h）
        impl->gen = g;
        AnalysisTable().slot[slot - 1u] = impl;
    }
    // 出参是**单指针**（整数句柄族 · 裁定 91 丙路径）：`XfAnalysis` 是
    //   `Core/Entity.h` 的 `XfHandle`（64 位无符号整数）⇒ 形参
    //   `XfAnalysis*` 是「指向整数句柄的指针」⇒ 调用方声明**句柄变量**
    //   并传其地址：`XfAnalysis ana = XF_HANDLE_NULL;`
    //   `XfAnalysis_Create(&spec, &ana);` ⇒ 此处写 `*ana = ...`（写**句柄值**）。
    //   ⚠ 旧的双指针形态（`XfAnalysis**` + 调用方的 `XfAnalysis* out = &ana;`
    //   绕行）已随公共头改单指针而**废止**（契约缺口 G-1 关闭）。
    *ana = XF_MAKE_HANDLE(kHandleDomain, static_cast<uint64_t>(slot), impl->gen);
    return XF_OK;
}

XfStatus XfAnalysis_AddStep(XfAnalysis* ana, const XfStepSpec* spec, XfStep* step)
{
    if (ana == nullptr || spec == nullptr || step == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    AnalysisImpl* impl = ResolveAnalysis(*ana);
    if (impl == nullptr) {
        return XF_BAD_PARAM;               // 句柄非法或已销毁
    }
    const XfStatus vs = ValidateStepSpec(spec);
    if (vs != XF_OK) {
        return vs;
    }

    TableGuard guard;

    // 步时间连续性（**首步为 0**；后续步接上一步的结束时刻）
    const XfStepSpec* prev = nullptr;
    if (impl->stepCount > 0) {
        const uint32_t pslot = impl->stepSlots[impl->stepCount - 1];
        if (pslot == 0u || pslot > kStepSlotCap) {
            return XF_BAD_PARAM;           // 内部登记表与步表不符（不可达）
        }
        const StepSlot* prec = StepTable().slot[pslot - 1u];
        if (prec == nullptr) {
            return XF_BAD_PARAM;           // 内部登记表与步表不符（不可达）
        }
        prev = &prec->spec;
    }
    if (!StepTimeContinuous(prev, spec)) {
        return XF_BAD_PARAM;               // 步时间不连续
    }

    // 步槽位数组按需翻倍（Arena 不缩容 ⇒ 旧块留在 Arena 内，整体释放）
    if (impl->stepCount >= impl->stepCap) {
        const int32_t newCap = (impl->stepCap == 0) ? 4 : (impl->stepCap * 2);
        void* sraw = nullptr;
        const XfStatus st = XfArena_Calloc(impl->arena,
                                           static_cast<size_t>(newCap) * sizeof(uint32_t), &sraw);
        if (st != XF_OK) {
            return st;                     // XF_OOM（矩阵未列 ⇒ 契约缺口，登记于报告）
        }
        uint32_t* dst = static_cast<uint32_t*>(sraw);
        for (int32_t i = 0; i < impl->stepCount; ++i) {
            dst[i] = impl->stepSlots[i];
        }
        impl->stepSlots = dst;
        impl->stepCap = newCap;
    }

    // 步记录（**由分析的 Arena 承载** ⇒ 随分析销毁整体失效）
    void* raw = nullptr;
    XfStatus st = XfArena_Calloc(impl->arena, sizeof(StepSlot), &raw);
    if (st != XF_OK) {
        return st;
    }
    StepSlot* rec = static_cast<StepSlot*>(raw);
    rec->ownerAna = *ana;
    rec->stepId = impl->stepCount;
    rec->spec = *spec;                    // 值拷贝
    rec->committedIncs = 0;
    rec->restartInc = 0;
    rec->live = 1u;

    // ramp 表**深拷贝**进分析的 Arena ⇒ 步视图的有效期只取决于分析的存活
    if (spec->ramp == XF_RAMP_TABLE) {
        const size_t n = static_cast<size_t>(spec->tablePairs) * 2u;
        void* traw = nullptr;
        st = XfArena_Calloc(impl->arena, n * sizeof(double), &traw);
        if (st != XF_OK) {
            return st;
        }
        double* dst = static_cast<double*>(traw);
        std::memcpy(dst, spec->rampTable, n * sizeof(double));
        rec->spec.rampTable = dst;
    }

    // 认领全局步槽位（线性扫描 ⇒ 确定性）
    uint32_t sslot = 0u;
    for (uint32_t i = 0u; i < kStepSlotCap; ++i) {
        if (StepTable().slot[i] == nullptr) {
            sslot = i + 1u;
            break;
        }
    }
    if (sslot == 0u) {
        return XF_OOM;                     // 步槽位耗尽
    }
    uint32_t& g = StepTable().gen[sslot - 1u];
    g = (g + 1u) & kGenMask;
    rec->gen = g;
    StepTable().slot[sslot - 1u] = rec;    // **发布在最后**

    impl->stepSlots[impl->stepCount] = sslot;
    impl->stepCount += 1;
    // 出参是**单指针**（整数句柄族 · 裁定 91 丙路径）：写的是**句柄值**；调用方
    //   声明句柄变量并传其地址（见 `XfAnalysis_Create` 处的说明）。
    *step = XF_MAKE_HANDLE(kHandleDomain, static_cast<uint64_t>(sslot), rec->gen);
    return XF_OK;
}

XfStatus XfAnalysis_AskStep(XfAnalysis* ana, int64_t stepId, XfStep* step)
{
    if (ana == nullptr || step == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    AnalysisImpl* impl = ResolveAnalysis(*ana);
    if (impl == nullptr) {
        return XF_BAD_PARAM;               // 句柄非法或已销毁
    }
    if (stepId < 0 || stepId >= impl->stepCount) {
        return XF_BAD_PARAM;               // 序号越界（步序号恒连续 ⇒ 不连续不可达）
    }
    TableGuard guard;
    const uint32_t sslot = impl->stepSlots[stepId];
    if (sslot == 0u || sslot > kStepSlotCap) {
        return XF_BAD_PARAM;               // 内部登记表与步表不符（不可达）
    }
    const StepSlot* rec = StepTable().slot[sslot - 1u];
    if (rec == nullptr) {
        return XF_BAD_PARAM;               // 内部登记表与步表不符（不可达）
    }
    // 出参是**单指针**（整数句柄族 · 裁定 91 丙路径）：写的是**句柄值**
    //   （**只读视图**的句柄，随分析销毁而失效）；调用方声明句柄变量并传
    //   其地址（见 `XfAnalysis_Create` 处的说明）。
    *step = XF_MAKE_HANDLE(kHandleDomain, static_cast<uint64_t>(sslot), rec->gen);
    return XF_OK;
}

XfStatus XfAnalysis_RunStep(XfAnalysis* ana, XfStep* step, XfStepResult* result)
{
    if (ana == nullptr || step == nullptr || result == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    AnalysisImpl* impl = ResolveAnalysis(*ana);
    if (impl == nullptr) {
        return XF_BAD_PARAM;               // 句柄非法或已销毁
    }
    StepSlot* rec = ResolveStep(*step);
    if (rec == nullptr) {
        return XF_BAD_PARAM;               // 步句柄非法或悬空
    }
    if (rec->ownerAna != *ana) {
        return XF_BAD_PARAM;               // 步不属于该分析
    }

    // ★ 这就是**交给族入口的那一个 ctx**：本分析的内嵌层内上下文（借用视图；
    //   不转移所有权）⇒ 族把判定写进的就是**本分析自己**的故障槽。
    XfSolverCtx* ctx = &impl->ctx;
    const XfStepSpec& sp = rec->spec;

    // ── 本步的判定归零（**不串台**）────────────────────────────────────────
    //   故障槽存的是「最近一次判定」⇒ **上一步的判定不得被当成本步的判定**
    //   ⇒ 步驱动开始时把**本分析自己的**槽复位（公共入口 `XfFaultCtx_Init`）。
    //   ⚠ 复位只碰**本分析**的 ctx ⇒ 别的分析的槽**不受影响**（一分析一 ctx）。
    XfFaultCtx_Init(&ctx->fault);

    // ── 步驱动（增量循环 + 切回记账）──────────────────────────────────────
    //   判定由**族**给出：族入口拿到上面的 ctx ⇒ 把判定写进同一 ctx 的故障槽；
    //   本层**读回**判定并据此推进（提交增量 / 切回重试 / 合法终止）。
    const int32_t maxCutback = sp.maxCutback;
    int32_t incNums = sp.incInitial;      // 当前增量数（切回 ⇒ 翻倍 ⇒ 增量更细）
    int64_t cutbackTotal = 0;
    int64_t committed = 0;
    double tau = 0.0;
    int32_t outcome = static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK);
    int64_t tryNums = 0;
    int32_t converged = 0;
    XfConvergeFault famFault{};           // 族写进槽里的故障（**值拷贝**）
    std::memset(&famFault, 0, sizeof(famFault));
    bool hasFamFault = false;

    for (;;) {
        tryNums += 1;
        const double time = sp.stepTime + (tau * sp.tauEnd);

        // ★ **求解后端接入点**：族入口的**首参 = 本分析的内嵌 ctx**
        const XfStatus bst = CallSolveBackend(impl, &sp, time);
        if (bst == XF_NOT_IMPLEMENTED) {
            // ★「后端未接入」：**明确的失败路径**（MILD；**不是**不收敛）
            //   · **不写出参**（失败即「没有这个结果」）
            //   · **不写故障槽**（没有不收敛 ⇒ 不制造占位故障）
            //   ⇒ 与「接入但不收敛」（`XF_OK` + 判定 + 故障）**不混同**。
            return XF_NOT_IMPLEMENTED;
        }
        if (bst != XF_OK) {
            // ⚠ **层级口径（裁定 95）**：族级入口的散文**可以**承诺**段语义正确**的
            //   码（例：Spectral 的 `XF_LINALG_NO_CONVERGE`）⇒ 该码在**族级**可保留；
            //   但**编排级**入口 `XfAnalysis_RunStep` 的**冻结**公共承诺是
            //   「**数值不收敛不产生错误码**，只体现于 `result.outcome`」
            //   （`include/XF/Solver/Analysis.h`）⇒ ⇒ **族级码不得外泄**
            //   ⇒ 本层把它**翻译**成判定：落到下面的判定读回（族已把成对判定写进
            //   同一 ctx）⇒ 按判定推进并返 `XF_OK`。
            //   ⚠ 若族返了数值失败码却**没写判定** ⇒ 下面的读回失败 ⇒
            //   `XF_BAD_PARAM`（不得报成功，裁定 164⑤）⇒ **不伪装**。
            if (!IsNumericFailureCode(bst)) {
                return bst;                 // 族自身的失败（内核没把活干完）
            }
        }

        // 族已接入：读回它写进**同一 ctx** 的判定（判定 + 故障**成对**解读）
        XfFaultVerdict v{};
        std::memset(&v, 0, sizeof(v));
        const XfStatus vs = XfSolver_AskVerdict(ctx, &v);
        if (vs != XF_OK) {
            return XF_BAD_PARAM;            // 族未写判定 ⇒ 不得报成功（裁定 164⑤）
        }
        if (v.outcome == static_cast<int32_t>(XF_STEP_CONVERGED)) {
            if (v.hasFault != 0) {
                return XF_BAD_PARAM;        // 「已收敛」却带故障 ⇒ 判定自相矛盾
            }
            committed += 1;
            tau = (incNums > 0) ? (static_cast<double>(committed) / static_cast<double>(incNums)) : 0.0;
            if (committed >= static_cast<int64_t>(sp.incInitial)) {
                outcome = static_cast<int32_t>(XF_STEP_CONVERGED);
                converged = 1;
                break;
            }
            continue;                        // 下一个增量
        }
        if ((v.hasFault == 0) || (v.fault == nullptr)) {
            return XF_BAD_PARAM;            // 非「已收敛」却没有故障 ⇒ 写不出故障
        }
        famFault = *v.fault;                // **值拷贝**：下一步会覆盖槽里的内容
        hasFamFault = true;
        if (v.outcome == static_cast<int32_t>(XF_STEP_CUTBACK)) {
            // 切回：增量数翻倍（增量更细）；预算用尽 ⇒ **合法终止**（不是失败）
            const int64_t doubled = static_cast<int64_t>(incNums) * 2;
            if ((cutbackTotal >= static_cast<int64_t>(maxCutback)) ||
                (doubled > static_cast<int64_t>(sp.incMax))) {
                outcome = static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK);
                break;
            }
            incNums = static_cast<int32_t>(doubled);
            cutbackTotal += 1;
            continue;
        }
        outcome = v.outcome;                 // 其余判定 = **合法终止**（不收敛不是失败）
        break;
    }

    // ── 步末：把**本步的最终判定**写进同一 ctx ───────────────────────────
    //   族写的是「末次尝试」的判定；本步的终止判定可能与之不同 ⇒ 本层补写
    //   （**二次合并**：族给的诊断 + 步级记账）⇒ 宿主读到的是**步级**判定，
    //   且故障里**不再**是写死的占位值。
    if (outcome == static_cast<int32_t>(XF_STEP_CONVERGED)) {
        if (XfSolver_ReportVerdict(ctx, outcome, nullptr) != XF_OK) {
            return XF_BAD_PARAM;        // 判定写不进 ctx ⇒ 不得报成功（裁定 164⑤）
        }
    } else if (hasFamFault) {
        const double finalIncSize =
            (incNums > 0) ? (sp.tauEnd / static_cast<double>(incNums)) : 0.0;
        const XfConvergeFault ff = MergeStepFault(famFault, rec->stepId, committed, tryNums,
                                                  static_cast<double>(cutbackTotal), finalIncSize);
        if (XfSolver_ReportVerdict(ctx, outcome, &ff) != XF_OK) {
            return XF_BAD_PARAM;        // 写不出故障就绝不能报成功（裁定 164⑤）
        }
    }

    rec->committedIncs = committed;

    // 出参（**必填**：即使步不收敛也要写）
    result->outcome = outcome;
    result->stepId = static_cast<int32_t>(rec->stepId);   // 步序号 < 槽位上限 ⇒ 不溢出
    result->incCount = committed;
    result->cutbackTotal = cutbackTotal;
    result->tau = tau;
    result->time = sp.stepTime + (tau * sp.tauEnd);
    result->converged = converged;
    return XF_OK;
}

XfStatus XfStep_AskSpec(XfStep* step, XfStepSpec* spec)
{
    if (step == nullptr || spec == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    const StepSlot* rec = ResolveStep(*step);
    if (rec == nullptr) {
        return XF_BAD_PARAM;               // 步句柄非法或悬空（分析已销毁 ⇒ 视图失效）
    }
    *spec = rec->spec;                    // 值拷贝（调用方可自由改写副本）
    return XF_OK;
}

XfStatus XfStep_Restart(XfStep* step, int64_t incId)
{
    if (step == nullptr) {
        return XF_BAD_PARAM;
    }
    StepSlot* rec = ResolveStep(*step);
    if (rec == nullptr) {
        return XF_BAD_PARAM;               // 步句柄非法或悬空
    }
    if (incId < 0 || incId > rec->committedIncs) {
        return XF_BAD_PARAM;               // 增量号超出已提交范围
    }
    rec->restartInc = incId;
    return XF_OK;
}

XfStatus XfRamp_Eval(const XfStepSpec* spec, double tau, double* lam, double* dlam)
{
    return EvalRamp(spec, tau, lam, dlam);
}

void XfAnalysis_Destroy(XfAnalysis* ana)
{
    if (ana == nullptr) {
        return;                            // 空句柄为无操作
    }
    const XfHandle h = *ana;
    AnalysisImpl* impl = ResolveAnalysis(h);
    if (impl == nullptr) {
        return;                            // 句柄非法或已销毁 ⇒ 无操作
    }
    const uint64_t slot = XF_HANDLE_SLOT(h);
    {
        TableGuard guard;
        // 清空该分析的步槽 ⇒ **步的只读视图随分析销毁失效**
        for (int32_t i = 0; i < impl->stepCount; ++i) {
            const uint32_t sslot = impl->stepSlots[i];
            if (sslot >= 1u && sslot <= kStepSlotCap) {
                StepTable().slot[sslot - 1u] = nullptr;
            }
        }
        // 分析槽位退回空槽（世代号保留 ⇒ 旧句柄仍可被检出为悬空）
        AnalysisTable().slot[slot - 1u] = nullptr;
    }
    // Arena 整体释放：分析对象本体、步记录、步槽位数组、ramp 表副本随之失效
    XfArena_Destroy(impl->arena);
}

// ── 层内上下文的借用入口（**公共头已声明**：include/XF/Solver/LayerCtx.h）──
//   绑定形态：**向分析对象索取** —— 句柄 → 全局分析表 → 分析对象的内嵌 ctx。
XfStatus XfSolver_AskCtx(XfAnalysis* ana, XfSolverCtx** ctx)
{
    if (ana == nullptr || ctx == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    AnalysisImpl* impl = ResolveAnalysis(*ana);
    if (impl == nullptr) {
        return XF_BAD_PARAM;               // 句柄非法/悬空/已销毁 ⇒ 借用不成立
    }
    *ctx = &impl->ctx;                    // 借出**借用视图**（内嵌成员 ⇒ 零堆分配）
    return XF_OK;
}

// ── 按 ctx 取族私有状态槽（**层内核内接缝**：声明在 src/Solver/SolverInternal.h）──
//
//   **为什么要有它**：族私有块的**分配点唯一**在分析层（裁定 78 的 D2/D6 ⇒ 从**分析
//   自己的 Arena** 分配 ⇒ 随分析销毁整体释放）⇒ 族侧只填槽、不分配不释放。而**族
//   入口拿到的只有 ctx**（不是分析句柄）⇒ 族侧无法自己触达分析层 ⇒ 由本层**反查
//   归属分析**（ctx 是某个存活分析的 `&impl->ctx`）⇒ 代为打开通道。
//   ⚠ **反查是受控的**：只认**分析层内嵌的 ctx** ⇒ 独立创建的 ctx 一律不认（⇒
//     `XF_BAD_PARAM`）⇒ **不会**把别处的内存当成族私有块。
//   ⚠ **不与族状态表争用**：表由本层挂在 `impl->ctx.familyState` 上 ⇒ 族**不得**自
//     行占用该挂载点（否则先到者冲掉另一方 ⇒ 整族不可用）。
XfStatus XfSolver_AskCtxFamilyState(XfSolverCtx* ctx, XfFamilyId fam, int32_t create,
                                    void** out)
{
    if (ctx == nullptr || out == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    const int32_t f = static_cast<int32_t>(fam);
    if (f < 0 || f >= static_cast<int32_t>(XF_FAMILY_COUNT)) {
        return XF_BAD_PARAM;               // 族标识越界（内部误用）
    }
    // 反查归属：ctx 必须是**某个存活分析**的内嵌 ctx
    AnalysisImpl* owner = nullptr;
    AnalysisTableT& t = AnalysisTable();
    for (uint64_t i = 0; i < static_cast<uint64_t>(kAnalysisSlotCap); ++i) {
        AnalysisImpl* a = t.slot[i];
        if (a != nullptr && a->live != 0u && &a->ctx == ctx) {
            owner = a;
            break;
        }
    }
    if (owner == nullptr) {
        return XF_BAD_PARAM;               // **不是分析层内上下文** ⇒ 通道不可用
    }
    if (create != 0) {
        const XfStatus st = EnsureFamilyState(owner, fam);   // ★ 分配点唯一在本层
        if (st != XF_OK) {
            return st;                     // XF_OOM（**失败不写出参**）
        }
    }
    XfFamilyTable* table = owner->familyTable;
    *out = (table == nullptr) ? nullptr
                               : table->slots[static_cast<size_t>(f)].state;
    return XF_OK;
}

// ── 族私有状态槽的借用入口（**层内核内接缝**：声明在 src/Solver/SolverInternal.h）──
//   **为什么在分析层**：族私有状态块的**分配点唯一**在分析层（裁定 78 的 D2/D6：
//   从**分析自己的 Arena** 分配 ⇒ 随分析销毁整体释放；**族只填槽、不分配、不
//   释放**）⇒ 族侧取不到分析对象 ⇒ 由本层代为打开「句柄 → 分析私有数据」的通道。
//   ⚠ **世代号判别在此处**：本层是唯一持有分析登记表的地方 ⇒ 能区分「句柄形态
//     非法」（参数本身非法 ⇒ XF_BAD_PARAM）与「世代号不匹配」（分析已销毁 ⇒ 句柄
//     悬空 ⇒ XF_STALE_HANDLE）——这两者在公共入口上**不可区分**（公共入口一律
//     XF_BAD_PARAM）。
XfStatus XfSolver_AskFamilyState(XfAnalysis* ana, XfFamilyId fam, int32_t create,
                                  void** out)
{
    if (ana == nullptr || out == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    const int32_t f = static_cast<int32_t>(fam);
    if (f < 0 || f >= static_cast<int32_t>(XF_FAMILY_COUNT)) {
        return XF_BAD_PARAM;               // 族标识越界（内部误用）
    }
    if (XF_HANDLE_VALID(*ana) != XF_OK) {
        return XF_BAD_PARAM;               // 句柄**形态**非法 ⇒ 参数本身非法
    }
    AnalysisImpl* impl = ResolveAnalysis(*ana);
    if (impl == nullptr) {
        return XF_STALE_HANDLE;            // 世代号不匹配 ⇒ 分析已销毁 ⇒ 句柄悬空
    }
    if (create != 0) {
        const XfStatus st = EnsureFamilyState(impl, fam);   // ★ 分配点唯一在本层
        if (st != XF_OK) {
            return st;                     // XF_OOM（**失败不写出参**）
        }
    }
    XfFamilyTable* table = impl->familyTable;
    *out = (table == nullptr) ? nullptr
                               : table->slots[static_cast<size_t>(f)].state;
    return XF_OK;
}

}  // extern "C"
