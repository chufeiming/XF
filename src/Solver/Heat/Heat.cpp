/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Heat.cpp
 *  模块:   solver（L8 求解） / heat（瞬态热传导·相变·辐射 · **真实实现**）
 *  职责:   实现 Heat.h 的五个入口：配置默认值、焓查询、步进（**写 ctx 故障
 *          槽**）、角因子查询、温度场查询
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本族的最小落地契约**（D-10 裁定 78 的 D9 · 裁定 96）：族**每次返回
 *      `XF_OK` 都必须写一次判定** —— 收敛写 `XF_STEP_CONVERGED` + **故障为空**；
 *      不收敛写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE` 的结构化故障
 *      （否则 `XfSolver_ReportVerdict` 拒收 ⇒ 写不出故障就绝不能报成功，
 *      裁定 164⑤）。**Heat 的判据 = 模型病态**（**不照抄别族**）：不收敛 ⇒
 *      **返 `XF_OK` + 写判定与故障**（**单通道**）⇒ 建议动作恒为
 *      **`XF_ACT_FIX_MODEL`**；判据两类：① **相变等效比热病态**（相变区间窄于
 *      **1e-3 K** ⇒ 等效比热 `L/(T_hi−T_lo)` 爆炸 ⇒ 焓账不可信 —— `11 篇
 *      §2.5` 的陷阱 T-P1）；② **时间步降到下限仍不可解析**（子步长已低于
 *      `dtMin` ⇒ 病在**模型**（约束/材料）而非步长）。**细则见下方「族契约
 *      细则」段**（含与 Transient / Spectral 的**不照抄**对照与诚实边界）。
 *
 *      **族私有状态的归属**（裁定 78 的 D2/D4/D6）：私有状态表由**分析层**从
 *      **分析自己的 Arena** 分配 ⇒ 随分析销毁整体释放；**族只填自己的槽，不
 *      分配、不释放**；族私有状态是**分析级**的（D5②）⇒ **跨步累积、不随步
 *      清**。**零分配 + 确定性**：本文件不申请任何内存 ⇒ 工作面全是调用方给出
 *      的定长缓冲与栈上定长故障对象；无随机数、无哈希序遍历、无并行归约树 ⇒
 *      同一输入逐位可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/heat、solver/fault、solver/convergence、solver/layerctx、
 *          solver/internal（内核私有头）
 *  导出:   XfHeat_Defaults、XfHeat_AskEnthalpy、XfHeat_Step、
 *          XfHeat_ViewFactor、XfHeat_AskTemperature
 *  不变量: 每次返回 XF_OK 必写一次判定；收敛 ⇒ 故障为空；不收敛 ⇒ 故障类别
 *          非「无」且建议动作恒为 XF_ACT_FIX_MODEL；失败时出参保持原值；
 *          族私有状态跨步不清
 *  线程:   ctx-confined（同一 ctx 不并发写）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 96：Heat 族真实化 —— 写步进判定进
 *                        ctx 故障槽 + 族私有状态走内核私有头的 XF_FAMILY_HEAT 槽；
 *                        同时修「时间步降到下限仍不收敛 ⇒ XF_BAD_PARAM」的
 *                        **段语义不符**：该分支改为「返 XF_OK + 写判定与故障」）
 *============================================================================*/
#include "XF/Solver/physics/Heat.h"

#include "XF/Core/Handle.h"
#include "XF/Solver/core/Convergence.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "SolverInternal.h"

#include <cmath>
#include <cstring>

/* ---------------------------------------------------------------------------
 * 族契约细则（**判定通道 · 判据 · 诚实边界** —— 盒式头放不下，细则在此）
 *
 *   ① **不照抄 Transient 的「步长可行性」**：Transient 把「子步长 < dtMin」判
 *      为**执行性**（动作 `XF_ACT_REDUCE_STEP`：减小步长确实能推进）；本族把
 *      同一观测量判为**模型病态**（动作 `XF_ACT_FIX_MODEL`：减小步长**已经
 *      用尽** ⇒ 病在模型本身）⇒ 同一观测量、两种定性、两种动作。
 *   ② **不照抄 Spectral 的「双通道」**：Spectral 的不收敛**有**段语义正确的码
 *      （`XF_LINALG_NO_CONVERGE`，LINALG 段「迭代未达容差」）⇒ 才保留双通道；
 *      本族**没有**这样的码 ⇒ 一律「返 `XF_OK` + 写槽」⇒ **不新增段内码**、
 *      **不新增动作枚举**（`XF_ACT_FIX_MODEL` 是既有枚举）。
 *   ③ **诚实边界**：公共入口**没有网格、材料与场的取值通道**（`XfHeat_Step`
 *      的形参里没有温度场）⇒ 本族**无法求解热传导方程** ⇒ 当前承担：时间轴
 *      推进 · 模型良态性判据 · 辐射交换的**标量代理**（两灰体等效发射率的
 *      闭式：单面-环境）· 步级记账 · **把判定与故障写进 ctx 故障槽**。
 *      ⇒ 温度场**不可得** ⇒ 族内工作面只放**标量代理**，**不冒充**温度场求
 *      解结果；头注承诺的**辐射 Picard 迭代**（等效发射率随上一迭代温度更新）
 *      在本族**尚未发生**（单面-环境的等效发射率有闭式 ⇒ 迭代次数 0）⇒ 随
 *      面网络与几何通道开放而生效。
 *   ④ **「参数非法」与「模型病态」的分界**：`XF_BAD_PARAM` 只表达**参数本身
 *      非法**（版本不符 / 枚举越界 / 区间倒置 / 物理范围越界）；**参数合法但
 *      模型病态**（相变区间过窄 / 步长降到下限仍不可解析）**不是**参数非法
 *      ⇒ 一律走判定 + 故障通道 ⇒ **段语义正确**。
 * ------------------------------------------------------------------------- */

namespace {

// ── 判据常量（**唯一事实源**：11 篇 §2.5 的陷阱 T-P1）────────────────────

/// 相变区间的**最小宽度**（SI K）：窄于此值 ⇒ 等效比热 `L/(T_hi−T_lo)` 爆炸
/// （`11 篇 §2.5` 的陷阱 T-P1 的门禁值）⇒ 属**模型病态**（不是参数非法）。
constexpr double kPhaseWidthMinK = 1.0e-3;

/// 斯特藩-玻尔兹曼常数（SI W/(m²·K⁴)；CODATA 2018）
constexpr double kStefanBoltzmann = 5.670374419e-8;

// ── 族私有状态的取用（**内核私有**：宿主不得解引用挂载点）───────────────
//   挂载点 `void*` ⇒ 本族在此**唯一一次**做具体类型转换（裁定 78 的 D7：
//   具体类型只在内核私有头出现 ⇒ 公共面零变化）。

/// 取瞬态热族的私有状态（槽未创建 ⇒ 空指针 ⇒ 本族**不分配**）
XfHeatState* HeatStateOf(void* ctx)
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
        static_cast<int32_t>(1u << static_cast<uint32_t>(XF_FAMILY_HEAT));
    if ((table->createdMask & bit) == 0) {
        return nullptr;        // 本族的槽尚未创建
    }
    const XfFamilySlot* slot =
        &table->slots[static_cast<std::size_t>(XF_FAMILY_HEAT)];
    if (slot->state == nullptr) {
        return nullptr;
    }
    return static_cast<XfHeatState*>(slot->state);
}

// ── 文字缓冲（**至多 cap−1 字节 + NUL 收尾**；绝不越界写）──────────────
//   ⚠ `snprintf` 是 XF 明确禁入诊断路径的变参入口（`Core/Handle.h` 的先例）⇒
//   本族照该先例手写十进制转写与逐字节追加（**确定性**：不依赖 locale）。

/// 文字缓冲（定长；满则丢弃多余字节，不越界）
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

    /// 追加有符号十进制（**手写转换**）
    void PutI64(int64_t v)
    {
        char tmp[24];
        int32_t n = 0;
        const bool neg = (v < 0);
        uint64_t mag = neg ? (0u - static_cast<uint64_t>(v)) : static_cast<uint64_t>(v);
        do {
            tmp[n] = static_cast<char>('0' + static_cast<int32_t>(mag % 10u));
            n += 1;
            mag /= 10u;
        } while ((mag != 0u) && (n < 24));
        if (neg) {
            PutChar('-');
        }
        while (n > 0) {
            n -= 1;
            PutChar(tmp[n]);
        }
    }
};

/// 双精度 → 整数（**四舍五入**；非有限或越界 ⇒ 夹到边界）
int64_t ToI64(double v)
{
    const double kMax = 9.0e18;
    if (!(v == v)) {           // NaN
        return 0;
    }
    if (v >= kMax) {
        return 9000000000000000000LL;
    }
    if (v <= -kMax) {
        return -9000000000000000000LL;
    }
    return static_cast<int64_t>(v + ((v >= 0.0) ? 0.5 : -0.5));
}

// ── 配置与参数的校验（**结构性**：版本化字段 + 数值区间 + 物理范围）──────

/// 配置的结构性校验（版本化字段、枚举范围、数值区间、物理范围）
///
/// ⚠ **「参数非法」与「模型病态」的分界（本族的段语义纪律）**：本函数只判
///   **参数本身非法**（版本不符 / 枚举越界 / 区间倒置 / 物理范围越界）⇒ 返
///   `XF_BAD_PARAM`；**参数合法但模型病态**（相变区间过窄 / 步长降到下限仍
///   不可解析）**不在此判** ⇒ 走判定 + 故障通道（`XF_ACT_FIX_MODEL`）。
XfStatus ValidateConfig(const XfHeatConfig* cfg)
{
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfHeatConfig))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t scheme = static_cast<int32_t>(cfg->scheme);
    if (scheme != static_cast<int32_t>(XF_HEAT_BE) &&
        scheme != static_cast<int32_t>(XF_HEAT_CN)) {
        return XF_BAD_PARAM;      // 积分格式越界
    }
    const int32_t phase = static_cast<int32_t>(cfg->phase);
    if (phase < static_cast<int32_t>(XF_PHASE_NONE) ||
        phase > static_cast<int32_t>(XF_PHASE_USER)) {
        return XF_BAD_PARAM;      // 相变类型越界
    }
    if (!std::isfinite(cfg->dt) || !std::isfinite(cfg->dtMin) ||
        !(cfg->dt > 0.0) || !(cfg->dtMin > 0.0)) {
        return XF_BAD_PARAM;      // 时间步必须为正且有限（NaN 亦被拒）
    }
    if (!std::isfinite(cfg->tempInit) || !(cfg->tempInit > 0.0)) {
        return XF_BAD_PARAM;      // 绝对温度必须为正（K）
    }
    if (phase != static_cast<int32_t>(XF_PHASE_NONE)) {
        if (!std::isfinite(cfg->phaseLo) || !std::isfinite(cfg->phaseHi) ||
            !(cfg->phaseLo > 0.0) || !(cfg->phaseHi > 0.0)) {
            return XF_BAD_PARAM;  // 相变温度必须是正的绝对温度
        }
        if (!(cfg->phaseHi > cfg->phaseLo)) {
            return XF_BAD_PARAM;  // 相变区间未设 / 倒置
        }
        if (!std::isfinite(cfg->latent) || !(cfg->latent >= 0.0)) {
            return XF_BAD_PARAM;  // 潜热必须非负
        }
    }
    // 辐射配置：**值绑定一次**（只读消费 ⇒ 嵌套结构体也只被读一次）
    const XfRadiationCfg& rad = cfg->radiation;
    if (rad.on != 0) {
        if (rad.structSize != static_cast<int32_t>(sizeof(XfRadiationCfg))) {
            return XF_BAD_PARAM;  // 辐射配置同样版本化
        }
        if (!std::isfinite(rad.sigma) || !(rad.sigma > 0.0)) {
            return XF_BAD_PARAM;  // 斯特藩-玻尔兹曼常数必须为正
        }
        if (!std::isfinite(rad.emissSurf) || !(rad.emissSurf >= 0.0) ||
            !(rad.emissSurf <= 1.0)) {
            return XF_BAD_PARAM;  // 发射率越界
        }
        if (!std::isfinite(rad.emissEnv) || !(rad.emissEnv >= 0.0) ||
            !(rad.emissEnv <= 1.0)) {
            return XF_BAD_PARAM;  // 发射率越界
        }
        if (!std::isfinite(rad.tempEnv) || !(rad.tempEnv > 0.0)) {
            return XF_BAD_PARAM;  // 环境温度必须是正的绝对温度
        }
    }
    if (cfg->buoyancyOn != 0 && cfg->buoyancyOn != 1) {
        return XF_BAD_PARAM;      // 自然对流开关只接受 0 / 1
    }
    // 线性求解选项（**可空 ⇒ 内核默认**）：非空时**必须**是本契约的版本化
    //   结构体 ⇒ 版本不符即**拒收**（绝不静默忽略宿主传进来的选项）。
    if (cfg->linalgOpts != nullptr &&
        cfg->linalgOpts->structSize != static_cast<int32_t>(sizeof(XfSolverOpts))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    return XF_OK;
}

/// 两灰体（表面-环境）的**等效发射率**（闭式；`11 篇 §2.6`）
///
/// @param emissSurf 工件发射率（0..1）。
/// @param emissEnv  环境发射率（0..1）。
/// @return 等效发射率（0..1）；任一为 0 ⇒ 0（**无辐射耦合路径**）。
double EquivalentEmissivity(double emissSurf, double emissEnv)
{
    if (!(emissSurf > 0.0) || !(emissEnv > 0.0)) {
        return 0.0;               // 无辐射耦合路径（不是病态：物理上合法）
    }
    const double denom = (1.0 / emissSurf) + (1.0 / emissEnv) - 1.0;
    if (!(denom > 0.0)) {
        return 0.0;
    }
    return 1.0 / denom;
}

/// 填一份「模型病态」故障的公共字段（**定长、零分配**）
///
/// @param[out] fault       出参故障（**值拷贝**进槽）。
/// @param[in]  code        失败准则类别（**不得**为「无」）。
/// @param[in]  residRatio  相对欠量（正 = 差了多少）。
/// @param[in]  incSize     末次尝试的增量大小。
/// @param[in]  tryNums     本增量内的尝试次数（族私有状态的累计口径）。
void FillModelFault(XfConvergeFault* fault, XfConvergeFaultCode code,
                    double residRatio, double incSize, int64_t tryNums)
{
    std::memset(fault, 0, sizeof(*fault));
    fault->structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    fault->code = code;                 // 失败准则类别（**非「无」**）
    fault->contactMode = XF_CMODE_NONE; // 与接触无关
    // ★ **Heat 自有的建议动作**：模型病态 ⇒ 改模型（**不可用参数绕过**）⇒
    //   与 Transient 的「减小步长」**不同**（本族的步长已降到下限）。
    fault->action = XF_ACT_FIX_MODEL;
    fault->stepId = -1;                 // 族不知道步级记账 ⇒ 交给分析层
    fault->incId = -1;                  //   二次合并（裁定 78 的报告口径）
    fault->tryNums = tryNums;
    fault->iterNums = 0;                // 本族当前**不迭代**（诚实边界）
    fault->maxIterNums = 0;
    fault->cutbackCount = 0.0;
    fault->residRatio = residRatio;     // 相对欠量（正 = 差了多少）
    fault->residTolerance = 0.0;        // 判据是硬门限（零容差）
    fault->incSize = incSize;           // 末次尝试的增量大小
    fault->dominantDofNums = 0;         // 无场 ⇒ 无自由度级定位
    fault->elementMinJac = 0.0;         // 无网格 ⇒ 不可知
    fault->contactPairNums = 0;
}

}  // namespace

extern "C" {

XfStatus XfHeat_Defaults(XfHeatConfig* cfg)
{
    if (cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    // 版本化字段：0（未填）或恰好的尺寸都接受（**出参入口**填自己的尺寸）
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfHeatConfig))) {
        return XF_BAD_PARAM;
    }
    std::memset(cfg, 0, sizeof(*cfg));
    cfg->structSize = static_cast<int32_t>(sizeof(XfHeatConfig));
    cfg->scheme = XF_HEAT_BE;       // 默认：后向欧拉（含相变时唯一稳健的格式）
    cfg->phase = XF_PHASE_NONE;     // 默认：无相变（纯导热）
    cfg->dt = 1.0;                  // 初始时间步（SI s）
    cfg->dtMin = 1.0e-6;            // 最小时间步（SI s）
    cfg->tempInit = 293.15;         // 初始温度（SI K）
    cfg->latent = 0.0;              // 潜热（SI J/kg）
    cfg->phaseLo = 0.0;             // 相变起始温度（SI K）
    cfg->phaseHi = 0.0;             // 相变终止温度（SI K）
    cfg->radiation.structSize = static_cast<int32_t>(sizeof(XfRadiationCfg));
    cfg->radiation.sigma = kStefanBoltzmann;   // 斯特藩-玻尔兹曼常数（SI）
    cfg->radiation.emissSurf = 0.8;             // 工件发射率（0..1）
    cfg->radiation.emissEnv = 1.0;              // 环境发射率（0..1）
    cfg->radiation.tempEnv = 293.15;            // 环境温度（SI K）
    cfg->radiation.on = 0;                      // 默认：辐射关
    cfg->buoyancyOn = 0;                        // 默认：不计自然对流等效导热
    cfg->linalgOpts = nullptr;                  // 线性求解选项（空 ⇒ 内核默认）
    return XF_OK;
}

XfStatus XfHeat_Step(void* ctx, const XfHeatConfig* cfg, double time)
{
    if (ctx == nullptr || cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfStatus vs = ValidateConfig(cfg);
    if (vs != XF_OK) {
        return vs;
    }
    if (!std::isfinite(time)) {
        return XF_BAD_PARAM;
    }
    // 族私有状态：**分析层**惰性创建（裁定 78 的 D2/D4）⇒ 直调（未经分析层）
    //   时本族**没有**自己的工作面 ⇒ **不分配**（族只填自己的槽）⇒ 明确
    //   未实现（MILD），绝不伪造一个「零状态」继续算。
    XfHeatState* st = HeatStateOf(ctx);
    if (st == nullptr) {
        return XF_NOT_IMPLEMENTED;
    }

    // ── 时间轴推进（**确定性**：纯算术，无随机、无哈希序遍历）────────────
    const double rem = time - st->time;
    if (rem < 0.0) {
        return XF_BAD_PARAM;      // 目标时刻早于当前时刻 ⇒ 参数非法
    }
    // 时间步策略：步长夹在 `[dtMin, dt]`；剩余区间**均匀细分**。
    double dtEff = cfg->dt;
    if (dtEff < cfg->dtMin) {
        dtEff = cfg->dtMin;
    }
    int32_t subSteps = 1;
    if (rem > 0.0) {
        const double raw = std::ceil(rem / dtEff);
        subSteps = (raw >= 2147483647.0) ? 2147483647 : static_cast<int32_t>(raw);
        if (subSteps < 1) {
            subSteps = 1;
        }
    }
    const double dtSub = rem / static_cast<double>(subSteps);
    // 判据余量（相对量）：子步长相对下限的富余度（负 = 低于下限）。
    //   ⚠ **零长度增量**（目标时刻 == 当前时刻）⇒ 平凡满足任何判据 ⇒ 余量记 0
    //   （不记负值：负值是「低于下限」的语义，而零长度增量并不受该判据约束）。
    const double margin = (rem > 0.0 && cfg->dtMin > 0.0)
                              ? ((dtSub - cfg->dtMin) / cfg->dtMin)
                              : 0.0;

    // ── 积分格式：有相变 ⇒ **强制退回后向欧拉**（头注口径：CN 在相变的强
    //   非线性源项下不保单调 ⇒ 会振荡 ⇒ 一次振荡对工程结论的伤害远大于一阶
    //   精度损失）⇒ 用户的 `scheme = CN` 在有相变时**不生效**。
    const bool phaseActive = (cfg->phase != XF_PHASE_NONE);
    const XfHeatScheme schemeUsed = phaseActive ? XF_HEAT_BE : cfg->scheme;

    // ══ 判据 ①：**相变等效比热病态**（模型病态 ⇒ 改模型）══════════════════
    //   参数**合法**（区间已设、倒置检查已过）但**窄到让等效比热爆炸**
    //   （`11 篇 §2.5` 的陷阱 T-P1）⇒ 焓账不可信 ⇒ **不是**参数非法 ⇒
    //   走判定 + 故障通道（动作 `XF_ACT_FIX_MODEL`）。
    double phaseWidth = 0.0;
    if (phaseActive) {
        phaseWidth = cfg->phaseHi - cfg->phaseLo;
        if (phaseWidth < kPhaseWidthMinK) {
            XfConvergeFault fault{};
            FillModelFault(&fault, XF_CONV_F_ENERGY,
                           (kPhaseWidthMinK - phaseWidth) / kPhaseWidthMinK,
                           rem, st->tryTotal + 1);
            // 文字补充（**定长、绝不越界**）：差在哪、该怎么办
            {
                TextBuf tb{fault.actionHint, XF_DIAG_TEXT_MAX, 0};
                tb.PutStr("phase interval width ");
                tb.PutI64(ToI64(phaseWidth * 1.0e6));
                tb.PutStr(" uK < ");
                tb.PutI64(ToI64(kPhaseWidthMinK * 1.0e6));
                tb.PutStr(" uK: equivalent cp explodes (L/width); ");
                tb.PutStr("widen the phase interval or change the material");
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
            st->failTotal += 1;
            st->lastOutcome = static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION);
            st->lastDt = dtSub;
            st->lastMargin = margin;
            st->lastScheme = schemeUsed;
            st->lastPhase = cfg->phase;
            return XF_OK;
        }
    }

    // ══ 判据 ②：**时间步降到下限仍不可解析**（模型病态 ⇒ 改模型）══════════
    //   子步长已经低于 `dtMin` ⇒ 再怎么降步长也没用 ⇒ 病在**模型**（约束/
    //   材料）⇒ 动作 `XF_ACT_FIX_MODEL`（**不是** Transient 的「减小步长」：
    //   那边降步长确实能推进 ⇒ 执行性；这边降步长已用尽 ⇒ 模型属性）。
    if ((rem > 0.0) && (dtSub < cfg->dtMin)) {
        XfConvergeFault fault{};
        FillModelFault(&fault, XF_CONV_F_ITER_LIMIT,
                       (cfg->dtMin - dtSub) / cfg->dtMin, rem, st->tryTotal + 1);
        {
            TextBuf tb{fault.actionHint, XF_DIAG_TEXT_MAX, 0};
            tb.PutStr("sub-step ");
            tb.PutI64(ToI64(dtSub * 1.0e6));
            tb.PutStr(" us < dtMin ");
            tb.PutI64(ToI64(cfg->dtMin * 1.0e6));
            tb.PutStr(" us: the step floor is already exhausted; ");
            tb.PutStr("the model is ill-posed (check material/constraint)");
        }
        const XfStatus rs =
            XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_TERM_MININC),
                                   &fault);
        if (rs != XF_OK) {
            return XF_BAD_PARAM;   // 上报被拒收 ⇒ 不得报成功
        }
        st->tryTotal += 1;
        st->failTotal += 1;
        st->lastOutcome = static_cast<int32_t>(XF_STEP_TERM_MININC);
        st->lastDt = dtSub;
        st->lastMargin = margin;
        st->lastScheme = schemeUsed;
        st->lastPhase = cfg->phase;
        return XF_OK;
    }

    // ── 数值量（**溢出即失败**：不是不收敛 ⇒ 状态码，不是判定）──────────
    //   ① 相变等效比热（`11 篇 §2.5` 的等效比热法）
    double ceq = 0.0;
    if (phaseActive) {
        ceq = cfg->latent / phaseWidth;
        if (!std::isfinite(ceq)) {
            return XF_OVERFLOW;   // 等效比热溢出（数值溢出）
        }
    }
    //   ② 辐射交换（**标量代理**：配置初始温度下的两灰体单面-环境交换）
    double radiation = 0.0;
    if (cfg->radiation.on != 0) {
        const double epsEq = EquivalentEmissivity(cfg->radiation.emissSurf,
                                                   cfg->radiation.emissEnv);
        if (epsEq > 0.0) {
            const double ts = cfg->tempInit;          // 标量温度代理（K）
            const double te = cfg->radiation.tempEnv;  // 环境温度（K）
            const double t4 = ts * ts * ts * ts;
            const double te4 = te * te * te * te;
            radiation = epsEq * cfg->radiation.sigma * (t4 - te4);
            if (!std::isfinite(radiation)) {
                return XF_OVERFLOW;   // 辐射交换量溢出（数值溢出）
            }
        }
    }

    // ── 收敛：推进时间轴 + 记账 + 写判定（**故障为空**）─────────────────
    //   零长度增量（目标时刻 == 当前时刻）⇒ 平凡满足任何判据 ⇒ 判定为收敛。
    const XfStatus rs =
        XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rs != XF_OK) {
        return XF_BAD_PARAM;       // 判定写不进 ctx ⇒ 不得报成功
    }
    st->time = time;
    st->lastDt = dtSub;
    st->lastMargin = margin;
    st->lastCeq = ceq;
    st->lastRadiation = radiation;
    st->stepTotal += 1;
    st->tryTotal += 1;
    st->lastOutcome = static_cast<int32_t>(XF_STEP_CONVERGED);
    st->lastScheme = schemeUsed;
    st->lastPhase = cfg->phase;
    return XF_OK;
}

XfStatus XfHeat_AskEnthalpy(void* ctx, XfField x, XfField h)
{
    if (ctx == nullptr || x == XF_HANDLE_NULL || h == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    // ⚠ **本入口当前未实现，且是刻意的**（**不编造**）：
    //   ① **相变焓的实现口径本身尚未定稿**（本头标注 [EVOLVING]：「等效比热
    //      法」与「焓增量法」对熔化时间的差异可达数十个百分点 ⇒ 必须由实测
    //      选定）⇒ 本族**不预设**任一口径；
    //   ② 即便口径选定，**显热部分**需要 c_p(T) 的**材料通道**（公共面未开放）
    //      ⇒ 焓场不可算。
    // ⇒ 走**明确的未实现**路径（MILD），等口径定稿与材料通道开放后再落地。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfHeat_ViewFactor(void* ctx, const int64_t* faces, int32_t count,
                           double* view)
{
    if (ctx == nullptr || faces == nullptr || view == nullptr) {
        return XF_BAD_PARAM;
    }
    if (count < 2) {
        return XF_BAD_PARAM;      // 单面无辐射
    }
    if (count > 64) {
        return XF_BAD_PARAM;      // 面数超限
    }
    for (int32_t i = 1; i < count; ++i) {
        if (faces[i] <= faces[i - 1]) {
            return XF_BAD_PARAM;  // 面号须**升序**（含重复）
        }
    }
    // ⚠ **本入口当前未实现，且是刻意的**：视口法（区域法）需要**几何**——面
    //   的位置、面积与法向；层内上下文（`Solver/LayerCtx.h`）只有故障槽与族
    //   私有表的挂载点 ⇒ **拿不到面几何** ⇒ 角因子不可算。
    //   ⇒ 宁可明说「未实现」，也不给一个「看起来满足行和为 1」的假角因子矩阵
    //   （互易性 `F_ij·A_j = F_ji·A_i` 一旦算错，辐射网络的结果整体失真）。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfHeat_AskTemperature(void* ctx, int64_t stepId, XfField* temp)
{
    if (ctx == nullptr || temp == nullptr) {
        return XF_BAD_PARAM;
    }
    if (stepId < -1) {
        return XF_BAD_PARAM;      // 步号越界（-1 = 当前末步）
    }
    // ⚠ **本入口当前未实现，且是刻意的**：温度场**随 Arena 走**（场句柄由场层
    //   分配、由其持有者释放）⇒ 本族**没有 Arena** ⇒ 不持有温度场 ⇒ 温度场
    //   不可得 ⇒ 绝不用一个「空壳句柄」冒充温度场。
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
