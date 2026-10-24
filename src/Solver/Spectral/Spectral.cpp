/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Spectral.cpp
 *  模块:   solver（L8 求解） / spectral（模态·屈曲·频响与谱分析 · 真实实现）
 *  职责:   实现 Spectral.h 的五个入口：配置默认值、谱分析（**写 ctx 故障
 *          槽**）、报告读出、振型取出、频响求解
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **最小落地契约**（D-10 裁定 78 的 D9）：族**每次返回 `XF_OK` 都必须
 *      写一次判定** —— 收敛写 `XF_STEP_CONVERGED` + **故障为空**；不收敛写
 *      **非 CONVERGED** 判定 + `code != XF_CONV_F_NONE` 的故障（否则上报被
 *      拒收 ⇒ 写不出故障就绝不能报成功，裁定 164⑤）。
 *      **双通道（Spectral 的特别口径）**：迭代未达容差**既**返回状态码
 *      `XF_LINALG_NO_CONVERGE`（**LINALG 段** = 「Krylov/AMG 迭代未达容差」
 *      ⇒ 段语义正确 ⇒ 该码**保留**；公共头散文已承诺 ⇒ 实现必须兑现）**又**
 *      写 ctx 故障槽里的判定 + 结构化故障 ⇒ 两通道**并存、互不替代**。
 *      ⚠ 与「撤 6 处承诺」那 6 处**不同类**（那 6 处是 **MATH 段**的
 *      `XF_MATH_NO_CONVERGE` ⇒ 用错段 ⇒ 要撤）⇒ **不要**把本族的码也删掉。
 *      **诚实边界**：公共入口**无矩阵、无场**的取值通道 ⇒ 本族**无法求解
 *      广义特征值** ⇒ 只承担：① 配置校验；② 分析计划（分批阶数与批数）；
 *      ③ 收敛判据 = 批阶数可行性（见下）；④ 步级记账与报告（分析级）；
 *      ⑤ 把判定与结构化故障写进 ctx 故障槽。⇒ **不编造**：报告里
 *      `modeNums` / `iterTotal` 恒 0、`freqLoFound` / `freqHiFound` 恒 −1
 *      （未求得）⇒ 该报告是**计划报告**，**不得**当「模态已求得」的判据。
 *      **收敛判据 = 批阶数可行性（按特征层子空间口径预判）**：特征层的
 *      Krylov 子空间维数是 `m = min(n, maxIter, max(2k, k+8))` ⇒ 装下 k 个
 *      特征对必须 `m ≥ k`；本族**不知自由度数 n** ⇒ 约束落在 `maxIter ≥ k`；
 *      本族**无 eigen 选项通道** ⇒ 取特征层默认 `maxIter = 3000` ⇒ **每批
 *      阶数 k ≤ 3000** ⇒ 超出即**迭代必然在达容差前耗尽** ⇒ 判不收敛。
 *      **族私有状态**：表由**分析层**从**分析自己的 Arena** 分配 ⇒ 随分析
 *      销毁释放；**族只填自己的槽，不分配、不释放**；族私有状态是**分析
 *      级**的（裁定 78 的 D5②）⇒ **跨步累积、不随步清**；诊断一律进公共故
 *      障槽（D8）⇒ 私有状态里**没有第二份诊断事实源**。
 *      **零分配 + 确定性**：无 new/delete/malloc、无随机数、无哈希序遍历、
 *      无并行归约树 ⇒ 同一输入逐位可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/spectral、solver/fault、solver/layerctx、solver/internal（私有头）
 *  导出:   XfSpectral_Defaults、XfSpectral_Solve、XfSpectral_AskReport、
 *          XfSpectral_TakeMode、XfSpectral_FreqResponse
 *  不变量: 每次返回 XF_OK 必写一次判定；收敛 ⇒ 故障为空；不收敛 ⇒ 故障类别非
 *          「无」且状态码为 XF_LINALG_NO_CONVERGE；失败时出参保持原值
 *  线程:   ctx-confined（同一 ctx 不并发写）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 78 的 3′ 子项② **第 2 族**：Spectral
 *                        族真实化 —— 写步进判定进 ctx 故障槽 + 族私有状态走内核
 *                        私有头 + **双通道**口径（状态码 `XF_LINALG_NO_CONVERGE`
 *                        与 fault 槽并存））
 *============================================================================*/
#include "XF/Solver/physics/Spectral.h"

#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "SolverInternal.h"

#include <cmath>
#include <cstddef>
#include <cstring>

namespace {

// ── 族私有状态的取用（**内核私有**：宿主不得解引用挂载点）────────────────
//   挂载点 `void*` ⇒ 本族在此**唯一一次**做具体类型转换（裁定 78 的 D7：
//   具体类型只在内核私有头出现 ⇒ 公共面零变化）。

/// 取谱分析族的私有状态（槽未创建 ⇒ 空指针 ⇒ 本族**不分配**，只报未实现）
XfSpectralState* SpectralStateOf(void* ctx)
{
    if (ctx == nullptr) {
        return nullptr;
    }
    XfSolverCtx* c = static_cast<XfSolverCtx*>(ctx);
    if (c->fault.structSize != static_cast<int32_t>(sizeof(XfFaultCtx))) {
        return nullptr;        // 故障槽未就绪 ⇒ 不是合法的层内上下文
    }
    XfFamilyTable* table = static_cast<XfFamilyTable*>(c->familyState);
    if (table == nullptr ||
        table->structSize != static_cast<int32_t>(sizeof(XfFamilyTable))) {
        return nullptr;        // 私有表未创建（本族尚未启用）
    }
    const int32_t bit =
        static_cast<int32_t>(1u << static_cast<uint32_t>(XF_FAMILY_SPECTRAL));
    if ((table->createdMask & bit) == 0) {
        return nullptr;        // 本族的槽尚未创建
    }
    const XfFamilySlot* slot =
        &table->slots[static_cast<std::size_t>(XF_FAMILY_SPECTRAL)];
    if (slot->state == nullptr) {
        return nullptr;
    }
    return static_cast<XfSpectralState*>(slot->state);
}

// ── 固定长度的文字缓冲（**手写转换**：无 locale、无变参、无 snprintf）────
//   ⚠ `snprintf` 是 XF 明确禁入诊断路径的变参入口（`Core/Handle.h` 的先例）⇒
//   本族照该先例手写十进制转写与逐字节追加。

/// 文字缓冲（**至多 cap−1 字节 + NUL 收尾**；绝不越界写）
struct TextBuf {
    char*  buf;      ///< 目标缓冲
    int32_t cap;     ///< 容量（字节；含 NUL 位）
    int32_t len;     ///< 已写字节数（不含 NUL）

    /// 追加一个字节（**满则丢弃，不越界**）
    void PutChar(char c)
    {
        if (len < cap - 1) {
            buf[len] = c;
            len += 1;
        }
        buf[len] = '\0';
    }

    /// 追加一段文本（逐字节；**不解释转义**）
    void PutStr(const char* s)
    {
        int32_t i = 0;
        while (s[i] != '\0') {
            PutChar(s[i]);
            i += 1;
        }
    }

    /// 追加无符号十进制（**手写转换**）
    void PutU64(uint64_t v)
    {
        char tmp[24];
        int32_t n = 0;
        do {
            tmp[n] = static_cast<char>('0' + static_cast<int32_t>(v % 10u));
            n += 1;
            v /= 10u;
        } while ((v != 0u) && (n < 24));

        while (n > 0) {
            n -= 1;
            PutChar(tmp[n]);
        }
    }
};

// ── 判据常量（**唯一事实源在特征层**；此处是引用，不是另立口径）──────────
//
//   特征层的 Krylov 迭代上限默认 **3000**（`Linalg/Eigen.h` 的
//   `XfEigenOpts::maxIter`：「Krylov 最大迭代数（0 = 默认 3000）」）⇒ 本族
//   **没有 eigen 选项通道**（`XfModalConfig` 不持 `XfEigenOpts`）⇒ 特征求解
//   器按该默认值运行 ⇒ 本族的可达性判据按该上限预判。
//   ⚠ **耦合登记**：该默认值是**特征层的口径** ⇒ 若特征层改了默认值，本族判
//   须同步复核（责任项：G10-SPECTRAL-BUDGET；消零条件：公共面开放 eigen 选
//   项通道 ⇒ 本族的判据改用宿主给定的预算）。
constexpr int32_t kKrylovDimCap = 3000;

// ── 配置与参数的校验（**结构性**：版本化字段 + 枚举范围 + 数值区间）────────

/// 配置的结构性校验（版本化字段、枚举范围、数值区间、线性求解选项版本）
XfStatus ValidateConfig(const XfModalConfig* cfg)
{
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfModalConfig))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t kind = static_cast<int32_t>(cfg->kind);
    if (kind < static_cast<int32_t>(XF_SPEC_MODAL) ||
        kind > static_cast<int32_t>(XF_SPEC_RANDOM)) {
        return XF_BAD_PARAM;      // 分析类型越界
    }
    const int32_t norm = static_cast<int32_t>(cfg->norm);
    if (norm < static_cast<int32_t>(XF_MASSNORM_MASS) ||
        norm > static_cast<int32_t>(XF_MASSNORM_STIFF)) {
        return XF_BAD_PARAM;      // 质量归一化口径越界
    }
    if (cfg->modeNums < 1) {
        return XF_BAD_PARAM;      // 求解阶数必须为正
    }
    if (cfg->batchSize < 0) {
        return XF_BAD_PARAM;      // 每批阶数（0 = 全部一次性）不得为负
    }
    if (!std::isfinite(cfg->shiftFreq)) {
        return XF_BAD_PARAM;      // 移位频率必须有限（NaN 亦被拒）
    }
    if (!std::isfinite(cfg->zetaRatio) || cfg->zetaRatio < 0.0) {
        return XF_BAD_PARAM;      // 阻尼比必须有限且非负
    }
    if (!std::isfinite(cfg->loadScale) || cfg->loadScale < 0.0) {
        return XF_BAD_PARAM;      // 载荷幅值标度必须有限且非负
    }
    // 频带与采样点数（**只对频响/随机类有意义** ⇒ 其余类不校验）
    if (kind == static_cast<int32_t>(XF_SPEC_HARMONIC) ||
        kind == static_cast<int32_t>(XF_SPEC_RANDOM)) {
        if (!(cfg->freqLo >= 0.0) || !(cfg->freqHi > cfg->freqLo)) {
            return XF_BAD_PARAM;  // 扫频区间非法（下界非负、上界严格大于下界）
        }
        if (cfg->freqPts < 1) {
            return XF_BAD_PARAM;  // 采样点数必须为正
        }
    }
    // 线性求解选项（**可空 ⇒ 内核默认**）：非空时**必须**是本契约的版本化
    //   结构体 ⇒ 版本不符即**拒收**（绝不静默忽略宿主传进来的选项）。
    if (cfg->linalgOpts != nullptr &&
        cfg->linalgOpts->structSize != static_cast<int32_t>(sizeof(XfSolverOpts))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    return XF_OK;
}

// ── 分析计划（**确定性**：纯算术，无随机、无哈希序遍历）──────────────────

/// 本族的分析计划（**族内工作面**：分批阶数与批数）
struct Plan {
    int32_t batchNums;   ///< 批数（分批求解的批数）
    int32_t batchOrder;  ///< 每批阶数（**最大批**的阶数；判据用）
};

/// 制定分析计划：按 `batchSize` 分批（`batchSize == 0` ⇒ 一次全求）
void MakePlan(const XfModalConfig* cfg, Plan* plan)
{
    int32_t order = cfg->modeNums;
    if (cfg->batchSize > 0 && cfg->batchSize < order) {
        order = cfg->batchSize;      // 分批 ⇒ 每批不超过批宽
    }
    plan->batchOrder = order;
    // 批数 = 向上取整（**整型运算**：先用 int64 累加，避免 int32 溢出）
    const int64_t total = static_cast<int64_t>(cfg->modeNums);
    const int64_t n = (total + static_cast<int64_t>(order) - 1) /
                      static_cast<int64_t>(order);
    plan->batchNums = (n > 2147483647LL) ? 2147483647 : static_cast<int32_t>(n);
}

/// 填一份**诚实**的报告（**未求得的量一律 0 / −1**，不填假值）
void FillReport(XfSpectralReport* rep, const XfModalConfig* cfg, int32_t status)
{
    std::memset(rep, 0, sizeof(*rep));
    rep->status = status;
    rep->kind = static_cast<int32_t>(cfg->kind);
    rep->modeNums = 0;        // **未求得**（本族不求解特征值）
    rep->iterTotal = 0;       // 未迭代
    rep->fallback = 0;        // 无降级
    rep->factorBytes = 0;     // 无分解
    rep->freqLoFound = -1.0;  // 未求得
    rep->freqHiFound = -1.0;  // 未求得
}

}  // namespace

extern "C" {

XfStatus XfSpectral_Defaults(XfModalConfig* cfg)
{
    if (cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    // 版本化字段：0（未填）或恰好的尺寸都接受（**出参入口**填自己的尺寸）
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfModalConfig))) {
        return XF_BAD_PARAM;
    }
    std::memset(cfg, 0, sizeof(*cfg));
    cfg->structSize = static_cast<int32_t>(sizeof(XfModalConfig));
    cfg->kind = XF_SPEC_MODAL;        // 默认：模态
    cfg->norm = XF_MASSNORM_MASS;      // 默认：质量归一（参与因子有量纲意义）
    cfg->modeNums = 10;                // 默认 10 阶
    cfg->batchSize = 10;               // 默认 10 阶一批（分批 ⇒ 峰值内存可控）
    cfg->shiftFreq = 0.0;              // 移位频率（Hz；0 = 不移位）
    cfg->freqLo = 0.0;                 // 扫频下界（**频响/随机类须由宿主给**）
    cfg->freqHi = 0.0;                 // 扫频上界（同上）
    cfg->freqPts = 0;                  // 扫频点数（同上；0 = 未设）
    cfg->zetaRatio = 0.02;             // 阻尼比 2%（模态/频响用）
    cfg->loadScale = 1.0;              // 载荷幅值标度
    cfg->linalgOpts = nullptr;         // 线性求解选项（空 ⇒ 内核默认）
    return XF_OK;
}

XfStatus XfSpectral_Solve(void* ctx, const XfModalConfig* cfg,
                           XfSpectralReport* report)
{
    if (ctx == nullptr || cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfStatus vs = ValidateConfig(cfg);
    if (vs != XF_OK) {
        return vs;
    }
    // 族私有状态：**分析层**惰性创建（裁定 78 的 D2/D4）⇒ 直调（未经分析层）
    //   时本族**没有**自己的工作面 ⇒ **不分配**（族只填自己的槽）⇒ 明确未
    //   实现（MILD），绝不伪造一个「零状态」继续算。
    XfSpectralState* st = SpectralStateOf(ctx);
    if (st == nullptr) {
        return XF_NOT_IMPLEMENTED;
    }

    // ── 分析计划（**确定性**：纯整型算术）────────────────────────────────
    Plan plan{};
    MakePlan(cfg, &plan);

    // ── 收敛判据 = 批阶数可行性（按特征层子空间口径预判）────────────────
    //   每批阶数 k 必须装得进 Krylov 子空间（`m ≥ k`）⇒ 本族无 eigen 选项通
    //   道 ⇒ 上限取特征层默认 3000 ⇒ 超出即**迭代必然在达容差前耗尽**。
    if (plan.batchOrder > kKrylovDimCap) {
        XfConvergeFault fault{};
        std::memset(&fault, 0, sizeof(fault));
        fault.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
        fault.code = XF_CONV_F_ITER_LIMIT;   // 迭代耗尽（无单一准则突出超标）
        fault.contactMode = XF_CMODE_NONE;   // 与接触无关
        fault.action = XF_ACT_SWITCH_LINALG;  // 换求解器族（直解 ↔ 迭代）
        fault.stepId = -1;                    // 族不知道步级记账 ⇒ 交给分析层
        fault.incId = -1;                     //   二次合并（裁定 78 的报告口径）
        fault.tryNums = st->tryTotal + 1;
        fault.iterNums = kKrylovDimCap;      // 末次尝试的迭代数（维数上限）
        fault.maxIterNums = kKrylovDimCap;   // 复述，便于报告自足
        fault.cutbackCount = 0.0;
        fault.residRatio =                    // 相对欠量（正 = 差了多少）
            (static_cast<double>(plan.batchOrder - kKrylovDimCap)) /
            static_cast<double>(plan.batchOrder);
        fault.residTolerance = 0.0;          // 判据：批阶数 ≤ 维数上限（零容差）
        fault.incSize = static_cast<double>(plan.batchOrder);  // 该批的阶数
        fault.dominantDofNums = 0;           // 无场 ⇒ 无自由度级定位
        fault.elementMinJac = 0.0;           // 无网格 ⇒ 不可知
        fault.contactPairNums = 0;
        // 文字补充（**定长、绝不越界**）：说明差在哪、该怎么办
        {
            TextBuf tb{fault.actionHint, XF_DIAG_TEXT_MAX, 0};
            tb.PutStr("batch order ");
            tb.PutU64(static_cast<uint64_t>(plan.batchOrder));
            tb.PutStr(" exceeds Krylov dim cap ");
            tb.PutU64(static_cast<uint64_t>(kKrylovDimCap));
            tb.PutStr(": reduce batchSize or switch to a direct solver");
        }
        // ★ 写判定：**写不出故障就绝不能报成功**（裁定 164⑤）
        const XfStatus rs =
            XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION),
                                   &fault);
        if (rs != XF_OK) {
            return XF_BAD_PARAM;   // 上报被拒收 ⇒ 不得报成功
        }
        // 族私有状态（**分析级**：跨步累积，不随步清）
        st->tryTotal += 1;
        st->solveTotal += 1;
        st->lastOutcome = static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION);
        st->lastBatchOrder = plan.batchOrder;
        FillReport(&st->report, cfg, static_cast<int32_t>(XF_LINALG_NO_CONVERGE));
        // ⚠ **失败保持出参原值** ⇒ 本入口**不写** report（末次报告见 AskReport）
        // ★ **状态码通道**（双通道：与 fault 槽并存 ⇒ 互不替代）
        return XF_LINALG_NO_CONVERGE;
    }

    // ── 收敛：写判定（**故障为空**）+ 计划报告 ───────────────────────────
    const XfStatus rs =
        XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rs != XF_OK) {
        return XF_BAD_PARAM;       // 判定写不进 ctx ⇒ 不得报成功
    }
    XfSpectralReport rep{};
    FillReport(&rep, cfg, static_cast<int32_t>(XF_OK));
    st->report = rep;
    st->tryTotal += 1;
    st->solveTotal += 1;
    st->batchTotal += plan.batchNums;
    st->lastOutcome = static_cast<int32_t>(XF_STEP_CONVERGED);
    st->lastBatchOrder = plan.batchOrder;
    if (report != nullptr) {
        *report = rep;             // 值拷贝（出参可空）
    }
    return XF_OK;
}

XfStatus XfSpectral_AskReport(void* ctx, XfSpectralReport* report)
{
    if (ctx == nullptr || report == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfSpectralState* st = SpectralStateOf(ctx);
    if (st == nullptr || st->solveTotal == 0) {
        return XF_NOT_IMPLEMENTED;  // 尚未分析（MILD，**不是**失败）
    }
    *report = st->report;           // 值拷贝：报告随上下文存活
    return XF_OK;
}

XfStatus XfSpectral_TakeMode(void* ctx, int32_t modeId, XfModalMode* mode)
{
    if (ctx == nullptr || mode == nullptr) {
        return XF_BAD_PARAM;
    }
    if (modeId < 0) {
        return XF_BAD_PARAM;        // 阶号越界
    }
    // ⚠ **本族当前不求解特征值**（公共面无矩阵取值通道 ⇒ 无振型可取）⇒ 明确
    //   未实现（MILD），**不写出参**（绝不返回零值冒充振型）。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfSpectral_FreqResponse(void* ctx, const XfModalConfig* cfg,
                                  XfField loadFreq, double* respVec)
{
    (void)loadFreq;                  // 本族当前不求解 ⇒ 载荷场无处施加
    (void)respVec;                   // 同上 ⇒ 响应无处给出
    if (ctx == nullptr || cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfStatus vs = ValidateConfig(cfg);
    if (vs != XF_OK) {
        return vs;
    }
    if (cfg->kind != XF_SPEC_HARMONIC) {
        return XF_BAD_PARAM;         // 配置类型不匹配（只接受频响类）
    }
    // ⚠ **本族当前不求解** ⇒ 无频响可给 ⇒ 明确未实现（MILD），不写出参。
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
