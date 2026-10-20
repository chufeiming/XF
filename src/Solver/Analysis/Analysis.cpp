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
 *      **随分析销毁失效** ⇒「一分析一 ctx」由**对象布局**保证，而不是由一张
 *      外部绑定表保证（`D-10` 裁定 60 / 63 的迁移义务）。
 *
 *      **借用的绑定形态：向分析对象索取**。`XfSolver_AskCtx`（**公共头已声明**，
 *      本项**不新增任何公共声明**）在本文件实现：句柄 → 全局分析表 → 分析对象
 *      的内嵌 `ctx` 成员 ⇒ 借出**借用视图**（不转移所有权、不可单独释放）。
 *      ⚠ `src/Solver/LayerCtx/LayerCtx.cpp` 里那份**过渡绑定表**形态的同名
 *      定义是**另一项**（`L8-CTX-BINDING-MIGRATE`）的删除对象 ⇒ 两份定义并存
 *      期间会**链接期重复符号**，接线须知见 `docs/DEFECTS/evidence/l8_analysis_impl.md`。
 *
 *      **上下文就地初始化而不调用 `XfSolverCtx_Init`**：那个入口在 LayerCtx.cpp
 *      里，调用它会把 LayerCtx.o 拉进链接 ⇒ 迁移前的重复符号会**扩散到全部
 *      目标**。此处三行初始化与 `XfSolverCtx_Init` 逐行等价（故障槽仍由
 *      `XfFaultCtx_Init` 初始化 ⇒ 故障通道的语义只有一处实现）。
 *
 *      **状态码与数值失败严格分离**：步不收敛**不走状态码**，走
 *      `XfStepResult.outcome` + 写进该分析 ctx 故障槽的结构化故障
 *      （`Solver/Fault.h`）；本文件**不**把「不收敛」降级成成功。
 *
 *      **本项不含任何求解算法**：步驱动实现的是**增量循环与切回记账**骨架，
 *      求解后端的接入点是循环内唯一一处标记调用（见 `RunStep`）；后端未接入
 *      时增量**不获求解** ⇒ 步**合法终止**，不伪造「已收敛」（禁伪成功）。
 *
 *      **确定性**：无随机数、无哈希序遍历、无并行归约树；槽位分配是**线性扫描**、
 *      步序号连续递增、ramp 表按下标**升序**扫描 ⇒ 同一输入序列逐位可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/analysis、solver/layerctx、solver/fault、core/handle、core/mem
 *  导出:   XfAnalysis_Create、XfAnalysis_AddStep、XfAnalysis_RunStep、
 *          XfAnalysis_AskStep、XfStep_AskSpec、XfStep_Restart、XfRamp_Eval、
 *          XfAnalysis_Destroy、XfSolver_AskCtx
 *  不变量: 同一分析两次借用返回同一 ctx；借用视图随分析销毁失效；步序号连续；
 *          步的只读视图随分析销毁失效；一切失败保持出参原值
 *  线程:   分析对象 ctx-confined；加步与销毁在**私有自旋锁**内串行化
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 63 承载实现：分析对象 + ctx 内嵌成员）
 *============================================================================*/
#include "XF/Solver/Analysis.h"

#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Solver/Fault.h"
#include "XF/Solver/LayerCtx.h"

#include <atomic>
#include <cmath>
#include <cstring>

namespace {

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

/// 就地初始化层内上下文（**与 `XfSolverCtx_Init` 逐行等价**；见文件头说明：
///   不调用那个入口是为了不把 LayerCtx.o 拉进链接）
void InitCtxInPlace(XfSolverCtx* ctx)
{
    ctx->structSize = static_cast<int32_t>(sizeof(XfSolverCtx));
    ctx->familyState = nullptr;              // 尚未启用任何族 ⇒ 族状态表未建
    (void)XfFaultCtx_Init(&ctx->fault);      // **首字段**：故障槽（唯一实现处）
}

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

/// 造一条**有判别力**的故障（类别非「无」、尺寸合规、填充归零）
XfConvergeFault MakeFault(XfConvergeFaultCode code, int64_t stepId, int64_t incId,
                           int64_t tryNums, double cutbackCount, double incSize)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.code = code;
    f.contactMode = XF_CMODE_NONE;
    f.action = XF_ACT_NONE;      // 规则表的建议才是权威（`D-10` 裁定 64）
    f.stepId = stepId;
    f.incId = incId;
    f.tryNums = tryNums;
    f.iterNums = 0;
    f.maxIterNums = 0;
    f.cutbackCount = cutbackCount;
    f.residRatio = 0.0;
    f.residTolerance = 0.0;
    f.incSize = incSize;
    f.dominantDofNums = 0;
    f.elementMinJac = 0.0;
    f.contactPairNums = 0;
    std::memcpy(f.actionHint, "求解后端未接入：增量未获求解",
                sizeof("求解后端未接入：增量未获求解") - 1u);
    return f;
}

}  // namespace

extern "C" {

XfStatus XfAnalysis_Create(const XfAnalysisSpec* spec, XfAnalysis** ana)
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
    impl->domainNums = spec->domainNums;
    impl->stepCount = 0;
    impl->stepCap = 0;
    impl->stepSlots = nullptr;
    impl->live = 1u;
    InitCtxInPlace(&impl->ctx);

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
    // ⚠ **出参是双指针**：冻结头把出参声明为 `XfAnalysis**`，而
    //   `Core/Entity.h` 的 `typedef XfHandle XfAnalysis` 令 `XfAnalysis` 即
    //   `uint64_t` ⇒ 惯用写法 `XfAnalysis ana; XfAnalysis_Create(&spec, &ana);`
    //   **编译不过**（`&ana` 是 `uint64_t*`，形参要 `uint64_t**`）。
    //   ⇒ 此处只能写 `**ana`（唯一类型正确的形态）；调用方需
    //   `XfAnalysis* out = &ana; XfAnalysis_Create(&spec, &out);`。
    //   **契约缺口 G-1**（登记于证据报告）：建议把头改成 `XfAnalysis*`；
    //   若如此，**本行改成 `*ana = ...` 即可**（全文件唯一需要改的一行）。
    **ana = XF_MAKE_HANDLE(kHandleDomain, static_cast<uint64_t>(slot), impl->gen);
    return XF_OK;
}

XfStatus XfAnalysis_AddStep(XfAnalysis* ana, const XfStepSpec* spec, XfStep** step)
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
    // ⚠ 出参是双指针（见 `XfAnalysis_Create` 处的说明与契约缺口 G-1）
    **step = XF_MAKE_HANDLE(kHandleDomain, static_cast<uint64_t>(sslot), rec->gen);
    return XF_OK;
}

XfStatus XfAnalysis_AskStep(XfAnalysis* ana, int64_t stepId, XfStep** step)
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
    // ⚠ 出参是双指针（见 `XfAnalysis_Create` 处的说明与契约缺口 G-1）
    **step = XF_MAKE_HANDLE(kHandleDomain, static_cast<uint64_t>(sslot), rec->gen);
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

    // 取该分析的层内上下文（**内嵌成员** ⇒ 借用视图；不转移所有权）
    XfSolverCtx* ctx = &impl->ctx;

    // ── 步驱动（**最小可跑**）───────────────────────────────────────────
    // 增量循环与切回记账是真实的；**求解后端尚未接入** ⇒ 每次增量尝试都不获
    // 求解 ⇒ 步**合法终止**（而不是伪造「已收敛」）。
    // ★ 求解后端接入点：本循环内唯一一处「尝试求解」——九族落地时在此调用族入口，
    //   族入口把判定写进同一 ctx 的故障槽（`Solver/Fault.h`）。
    const XfStepSpec& sp = rec->spec;
    const int32_t maxCutback = sp.maxCutback;
    int32_t incNums = sp.incInitial;      // 当前增量数（切回 ⇒ 翻倍 ⇒ 增量更细）
    int64_t cutbackTotal = 0;
    int64_t committed = 0;
    double tau = 0.0;
    int32_t outcome = static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK);
    int64_t tryNums = 0;

    for (;;) {
        tryNums += 1;
        // 一次增量尝试：无求解后端 ⇒ 不收敛 ⇒ 记录切回判定（**不伪成功**）
        const double incSize = (incNums > 0) ? (sp.tauEnd / static_cast<double>(incNums)) : 0.0;
        const XfConvergeFault fault =
            MakeFault(XF_CONV_F_ITER_LIMIT, rec->stepId, committed, tryNums,
                      static_cast<double>(cutbackTotal), incSize);
        (void)XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);

        // 切回预算用尽、或再切回会使增量数超过 incMax ⇒ 合法终止
        if (cutbackTotal >= static_cast<int64_t>(maxCutback) ||
            (incNums * 2) > sp.incMax) {
            outcome = static_cast<int32_t>(XF_STEP_TERM_MAXCUTBACK);
            break;
        }
        incNums *= 2;
        cutbackTotal += 1;
    }

    // 终止判定写入该分析的 ctx（**不收敛不走状态码**）
    const double finalIncSize =
        (incNums > 0) ? (sp.tauEnd / static_cast<double>(incNums)) : 0.0;
    const XfConvergeFault finalFault =
        MakeFault(XF_CONV_F_ITER_LIMIT, rec->stepId, committed, tryNums,
                  static_cast<double>(cutbackTotal), finalIncSize);
    (void)XfSolver_ReportVerdict(ctx, outcome, &finalFault);

    rec->committedIncs = committed;

    // 出参（**必填**：即使步不收敛也要写）
    result->outcome = outcome;
    result->stepId = static_cast<int32_t>(rec->stepId);   // 步序号 < 槽位上限 ⇒ 不溢出
    result->incCount = committed;
    result->cutbackTotal = cutbackTotal;
    result->tau = tau;
    result->time = sp.stepTime + (tau * sp.tauEnd);
    result->converged = 0;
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

}  // extern "C"
