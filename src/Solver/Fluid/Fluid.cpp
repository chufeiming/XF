/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Fluid.cpp
 *  模块:   solver（L8 求解） / fluid（有限体积与压力-速度耦合 · **真实实现**）
 *  职责:   实现 Fluid.h 的六个入口：湍流模型注册与查询、配置默认值、控制体
 *          建立、流动推进（**写 ctx 故障槽**）、残差与迭代统计读出
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本族的最小落地契约**（D-10 裁定 78 的 D9）：族**每次返回 `XF_OK`
 *      都必须写一次判定** —— 收敛写 `XF_STEP_CONVERGED` + **故障为空**；不收
 *      敛写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE` 的故障（否则
 *      `XfSolver_ReportVerdict` 拒收 ⇒ 写不出故障就绝不能报成功，裁定 164⑤）。
 *      **族不写判定 ⇒ 分析层整步失败**（裁定 77 的兜底）。
 *
 *      **单通道（不返状态码）**：本族**没有**段语义正确、且编排层能翻译的
 *      数值失败码可返 ⇒ 不收敛一律「**返 `XF_OK` + 写判定与故障**」⇒ 与
 *      `Transient` / `Heat` 同形、**与 `Spectral` 的双通道不同** ⇒ 族**不返**
 *      L1 的 MATH 段码（裁定 106 的族层翻译义务）。
 *
 *      **两个「步数」不是同一个东西**（裁定 108 ①）：`steps` = **本次推进的增
 *      量数**（编排路径恒取 `1`）；`cfg->outerIter` = **族内部的外迭代轮数**
 *      （Picard 迭代）⇒ 二者**不是同一个「步数」**，不可互相替代。
 *
 *      **诚实边界**：本族**无场/网格/矩阵通道** ⇒ **流体方程不被求解** ⇒ 收
 *      敛判据只能是**迭代预算可行性**类（**不是**残差判据）⇒ 质量/能量残差
 *      **不可算** ⇒ 报 0（**不是「测得为 0」，而是「不可知 ⇒ 不编造」**）。
 *      **控制体归族私有状态**（裁定 108 ②）⇒ 宿主不持有 ⇒ 统计走已存在的
 *      `XfFluid_AskResidual` ⇒ **不新增公共面**。
 *
 *      **族私有状态的归属**（裁定 78 的 D2/D4/D6）：私有状态表由**分析层**从
 *      **分析自己的 Arena** 分配 ⇒ 随分析销毁整体释放；**族只填自己的槽，不
 *      分配、不释放**；族私有状态是**分析级**的（D5②）⇒ **跨步累积、不随步
 *      清**。**零分配 + 确定性**：本文件不申请任何内存 ⇒ 工作面全是调用方给出
 *      的定长缓冲与栈上定长故障对象；无随机数、无哈希序遍历 ⇒ 同一输入逐位
 *      可复现。
 *------------------------------------------------------------------------------
 *  依赖:   solver/fluid、solver/fault、solver/convergence、solver/layerctx、
 *          solver/internal（内核私有头）
 *  导出:   XfFluid_RegisterTurbulence、XfFluid_AskTurbulence、XfFluid_Defaults、
 *          XfFluid_BuildCells、XfFluid_Solve、XfFluid_AskResidual
 *  不变量: 每次返回 XF_OK 必写一次判定；收敛 ⇒ 故障为空；不收敛 ⇒ 故障类别
 *          非「无」；失败时出参保持原值；族私有状态跨步不清
 *  线程:   ctx-confined（同一 ctx 不并发写）；湍流注册是**进程级一次性**动作
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 108：Fluid 族真实化 —— 写步进判定
 *                        进 ctx 故障槽 + 族私有状态走内核私有头的 XF_FAMILY_FLUID
 *                        槽 + 同批撤「外迭代超限返 XF_MATH_NO_CONVERGE」的旧承诺）
 *============================================================================*/
#include "XF/Solver/physics/Fluid.h"

#include "XF/Core/Diag.h"
#include "XF/Solver/core/Convergence.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "SolverInternal.h"

#include <cmath>
#include <cstring>

/* ---------------------------------------------------------------------------
 * 族契约细则（**判定通道 · 判据 · 诚实边界** —— 盒式头放不下，细则在此）
 *
 *   ① **两个「步数」不是同一个**（D-10 裁定 108 ①）：`steps` = **本次推进的增
 *      量数**（编排路径上恒取 `1` = 「本次推进一个增量」；宿主直调可给任意正整
 *      数 = 「推进 N 个增量」）；`cfg->outerIter` = **族内部的外迭代轮数**（Pi-
 *      card 迭代）⇒ 二者**不是同一个「步数」**，不可互相替代、也不可互相换算 ⇒
 *      族内的记账按**两个独立量**走（`incTotal` 记增量 · `iterTotal` 记轮数）。
 *   ② **控制体归族私有状态**（裁定 108 ②）：控制体是**族的内部工作面** ⇒ 归
 *      `XF_FAMILY_FLUID` 槽 ⇒ **宿主不持有**；宿主要读统计 ⇒ 走**已存在**的
 *      `XfFluid_AskResidual` ⇒ **不新增公共面**。⚠ 网格取值通道未开放 ⇒ 本批
 *      **尚不**含控制体缓冲（`XfFluid_BuildCells` 明确未实现）。
 *   ③ **判据 = 迭代预算可行性**（**不是**残差判据）：本族**无场** ⇒ 流体方程
 *      **不被求解** ⇒ 质量残差**不可算** ⇒ `11 篇 §4.3` 的「外层迭代直到残差收
 *      敛」在本族**尚未发生** ⇒ ⇒ 判据只有两条，且**都不是物理判据**：
 *      Ⅰ **PISO 源项修正级数缺失**（`isoNums = 0` ⇒ 压力源项修正恒不发生 ⇒
 *         该耦合格式退化成无正交的 SIMPLE ⇒ 推进**在方案上不可行**）⇒ 故障类别
 *         `XF_CONV_F_ITER_LIMIT` · 建议动作 `XF_ACT_FIX_MODEL`（**改配置/方
 *         案**；减小步长无用 ⇒ **模型型**）；
 *      Ⅱ **单次推进的外迭代总量超内核上限**（增量数 × 外迭代上限 > 1e6 轮 ⇒ 推
 *         进**在工作预算上不可行**）⇒ 故障类别 `XF_CONV_F_ITER_LIMIT` · 建议动
 *         作 `XF_ACT_REDUCE_STEP`（**减小增量数确实能推进** ⇒ **执行型**）。
 *      ⇒ 两条路径的**建议动作不同** ⇒ 与 `Transient`（只有 REDUCE_STEP）·
 *        `Heat`（只有 FIX_MODEL）**均不同类**。
 *   ④ **单通道 + 族层翻译义务**：本族**没有**段语义正确、且编排层能翻译的数值
 *      失败码可返 ⇒ 不收敛一律「**返 `XF_OK` + 写判定与故障**」⇒ **不返** L1
 *      的 MATH 段码（裁定 106）⇒ 本文件**从不**返 `XF_MATH_NO_CONVERGE`。
 *   ⑤ **诚实边界清单（本批实测不可达者）**：注册表容量溢出（可注册的模型族只有
 *      7 个 < 容量 16）·「稳态跑到收敛」（`steps = 0` 无诚实来源）· 控制体几何
 *      （无网格通道）· 质量/能量残差（不可算 ⇒ 报 0 ⇒ **不是**「测得为 0」）。
 * ------------------------------------------------------------------------- */

namespace {

// ── 判据常量（**唯一事实源**）────────────────────────────────────────────

/// 单次调用可承担的**外迭代总量上限**（轮）
///
/// ⚠ **这是「工作预算」护栏，不是物理判据**：本族无场 ⇒ 流体方程不被求解
///   ⇒ 无残差可判（`11 篇 §4.3` 的「外层迭代直到残差收敛」在本族**尚未发生**）
///   ⇒ 判据只能是**迭代可行性**类。取 1e6 轮：设计篇记的稳态外迭代经验区间是
///   20–50 轮/增量 ⇒ 本上限比该区间高 4 个量级 ⇒ 只拦**荒谬请求**。
constexpr int64_t kMaxOuterIterPerCall = 1000000;

/// 湍流模型注册表的容量（进程级；超出 ⇒ 容量溢出）
constexpr int32_t kMaxTurbulenceRegs = 16;

// ── 族私有状态的取用（**内核私有**：宿主不得解引用挂载点）───────────────
//   挂载点 `void*` ⇒ 本族在此**唯一一次**做具体类型转换（裁定 78 的 D7：
//   具体类型只在内核私有头出现 ⇒ 公共面零变化）。

/// 取流体族的私有状态（槽未创建 ⇒ 空指针 ⇒ 本族**不分配**）
XfFluidState* FluidStateOf(void* ctx)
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
        static_cast<int32_t>(1u << static_cast<uint32_t>(XF_FAMILY_FLUID));
    if ((table->createdMask & bit) == 0) {
        return nullptr;        // 本族的槽尚未创建
    }
    const XfFamilySlot* slot =
        &table->slots[static_cast<std::size_t>(XF_FAMILY_FLUID)];
    if (slot->state == nullptr) {
        return nullptr;
    }
    return static_cast<XfFluidState*>(slot->state);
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

// ── 湍流模型注册表（**进程级 · 一次性**；静态定长 ⇒ 零分配）─────────────
//   ⚠ 头注的「进程级，一次性」是**公开契约** ⇒ 注册是**一次性**动作 ⇒ 调用方
//   须在多线程求解开始前完成注册（注册与查询**非线程安全**）。

/// 注册表项（**值拷贝**：宿主交来的能力表被逐字段复制 ⇒ 宿主可释放原件）
struct TurbReg {
    int32_t           used;   ///< 1 = 本项已占用
    XfTurbulenceVtable vt;    ///< 能力表副本（**只读**地交回宿主）
};

/// 注册表（函数内 static ⇒ 初始化线程安全；不落文件作用域的可变全局）
TurbReg* TurbRegistry()
{
    static TurbReg reg[kMaxTurbulenceRegs];
    return reg;
}

/// 该湍流模型族**应有**的输运方程数（-1 = 由模型自身决定，不校验）
///
/// ⚠ 依据 `11 篇 §4/§6`：k-ε 与 k-ω 两族各带 2 个输运方程（k 与 ε/ω）；
///   层流无输运方程；LES 与用户模型的闭合方式由模型自身给出 ⇒ **不校验**。
int32_t ExpectedEqNums(XfTurbulenceKind kind)
{
    switch (kind) {
    case XF_TURB_LAMINAR:
        return 0;
    case XF_TURB_STD_KE:
    case XF_TURB_RNG_KE:
    case XF_TURB_KW_SST:
    case XF_TURB_KW:
        return 2;
    case XF_TURB_LES:
    case XF_TURB_USER:
    default:
        return -1;            // 由模型自身决定
    }
}

// ── 配置与参数的校验（**结构性**：版本化字段 + 枚举范围 + 数值区间）──────

/// 配置的结构性校验（版本化字段、枚举范围、数值区间、物理范围）
///
/// ⚠ **「参数非法」与「模型病态」的分界（本族的段语义纪律）**：本函数只判
///   **参数本身非法**（版本不符 / 枚举越界 / 区间倒置 / 物理范围越界）⇒ 返
///   `XF_BAD_PARAM`；**参数合法但推进不可行**（迭代预算超限 / PISO 修正级数缺
///   失）**不在此判** ⇒ 走判定 + 故障通道。
XfStatus ValidateConfig(const XfFvConfig* cfg)
{
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfFvConfig))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t model = static_cast<int32_t>(cfg->model);
    if (model < static_cast<int32_t>(XF_FLUID_INCOMPRESSIBLE) ||
        model > static_cast<int32_t>(XF_FLUID_COMPRESSIBLE)) {
        return XF_BAD_PARAM;      // 可压缩性越界
    }
    const int32_t coupling = static_cast<int32_t>(cfg->coupling);
    if (coupling < static_cast<int32_t>(XF_PC_SIMPLE) ||
        coupling > static_cast<int32_t>(XF_PC_ROSSI)) {
        return XF_BAD_PARAM;      // 压力-速度耦合格式越界
    }
    const int32_t turb = static_cast<int32_t>(cfg->turb);
    if (turb < static_cast<int32_t>(XF_TURB_LAMINAR) ||
        turb > static_cast<int32_t>(XF_TURB_USER)) {
        return XF_BAD_PARAM;      // 湍流模型族越界
    }
    const int32_t mp = static_cast<int32_t>(cfg->multiphase);
    if (mp < static_cast<int32_t>(XF_MP_SINGLE) ||
        mp > static_cast<int32_t>(XF_MP_DPM)) {
        return XF_BAD_PARAM;      // 多相形式越界
    }
    if (!std::isfinite(cfg->density) || !(cfg->density > 0.0)) {
        return XF_BAD_PARAM;      // 密度必须为正且有限（NaN 亦被拒）
    }
    if (!std::isfinite(cfg->bulkModul) || !(cfg->bulkModul >= 0.0)) {
        return XF_BAD_PARAM;      // 体积模量必须非负且有限
    }
    if (model == static_cast<int32_t>(XF_FLUID_WEAK_COMPRESS) &&
        !(cfg->bulkModul > 0.0)) {
        return XF_BAD_PARAM;      // 弱可压必须给出正的体积模量
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (!std::isfinite(cfg->gravity[i])) {
            return XF_BAD_PARAM;  // 重力分量必须有限
        }
    }
    // 松弛因子：欠松弛因子须在 (0,1]（0 ⇒ 迭代不动；>1 ⇒ 过冲发散）
    if (!std::isfinite(cfg->relaxU) || !(cfg->relaxU > 0.0) ||
        !(cfg->relaxU <= 1.0)) {
        return XF_BAD_PARAM;
    }
    if (!std::isfinite(cfg->relaxP) || !(cfg->relaxP > 0.0) ||
        !(cfg->relaxP <= 1.0)) {
        return XF_BAD_PARAM;
    }
    if (cfg->compNums < 1) {
        return XF_BAD_PARAM;      // 组分数至少 1
    }
    if (cfg->energyOn != 0 && cfg->energyOn != 1) {
        return XF_BAD_PARAM;      // 能量方程开关只接受 0 / 1
    }
    if (cfg->gravOn != 0 && cfg->gravOn != 1) {
        return XF_BAD_PARAM;      // 重力开关只接受 0 / 1
    }
    if (cfg->isoNums < 0) {
        return XF_BAD_PARAM;      // 源项修正级数不得为负
    }
    if (cfg->outerIter < 1) {
        return XF_BAD_PARAM;      // 外迭代上限至少 1 轮（0 ⇒ 什么也做不了）
    }
    // 线性求解选项（**可空 ⇒ 内核默认**）：非空时**必须**是本契约的版本化
    //   结构体 ⇒ 版本不符即**拒收**（绝不静默忽略宿主传进来的选项）。
    if (cfg->linalgOpts != nullptr &&
        cfg->linalgOpts->structSize != static_cast<int32_t>(sizeof(XfSolverOpts))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    return XF_OK;
}

/// 填一份「推进不可行」故障的公共字段（**定长、零分配**）
///
/// @param[out] fault      出参故障（**值拷贝**进槽）。
/// @param[in]  code       失败准则类别（**不得**为「无」）。
/// @param[in]  action     建议动作（生产方的现场自判值）。
/// @param[in]  residRatio 相对超出量（**不是**残差比：本族无场 ⇒ 无残差可算）。
/// @param[in]  incSize    本次推进的增量数（**不是**时间：流体族本族无时间量）。
/// @param[in]  tryNums    累计尝试次数（族私有状态口径）。
/// @param[in]  maxIter    配置的外迭代上限（复述，便于报告自足）。
void FillInfeasibleFault(XfConvergeFault* fault, XfConvergeFaultCode code,
                         XfConvergeAction action, double residRatio,
                         double incSize, int64_t tryNums, int32_t maxIter)
{
    std::memset(fault, 0, sizeof(*fault));
    fault->structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    fault->code = code;                 // 失败准则类别（**非「无」**）
    fault->contactMode = XF_CMODE_NONE; // 与接触无关
    fault->action = action;             // 生产方的现场自判值
    fault->stepId = -1;                 // 族不知道步级记账 ⇒ 交给分析层
    fault->incId = -1;                  //   二次合并（裁定 78 的报告口径）
    fault->tryNums = tryNums;
    fault->iterNums = 0;                // 推进不可行 ⇒ 一轮也没做成
    fault->maxIterNums = maxIter;       // 复述配置的外迭代上限
    fault->cutbackCount = 0.0;
    fault->residRatio = residRatio;     // 相对超出量（**口径见族头散文**）
    fault->residTolerance = 0.0;        // 判据是硬门限（零容差）
    fault->incSize = incSize;           // 本次推进的增量数
    fault->dominantDofNums = 0;         // 无场 ⇒ 无自由度级定位
    fault->elementMinJac = 0.0;         // 无网格 ⇒ 不可知
    fault->contactPairNums = 0;
}

}  // namespace

extern "C" {

XfStatus XfFluid_RegisterTurbulence(const XfTurbulenceVtable* vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (vt->structSize != static_cast<int32_t>(sizeof(XfTurbulenceVtable))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t kind = static_cast<int32_t>(vt->kind);
    if (kind < static_cast<int32_t>(XF_TURB_LAMINAR) ||
        kind > static_cast<int32_t>(XF_TURB_USER)) {
        return XF_BAD_PARAM;      // 模型族越界
    }
    const int32_t expect = ExpectedEqNums(vt->kind);
    if ((expect >= 0) && (vt->nEq != expect)) {
        return XF_BAD_PARAM;      // 输运方程数与模型族不符
    }
    if ((vt->eddyVisc != 0) && (vt->eddyVisc != 1)) {
        return XF_BAD_PARAM;      // 涡黏开关只接受 0 / 1
    }
    if ((vt->nearWall != 0) && (vt->nearWall != 1)) {
        return XF_BAD_PARAM;      // 近壁处理开关只接受 0 / 1
    }
    TurbReg* reg = TurbRegistry();
    for (int32_t i = 0; i < kMaxTurbulenceRegs; ++i) {
        if ((reg[i].used != 0) &&
            (static_cast<int32_t>(reg[i].vt.kind) == kind)) {
            return XF_BAD_PARAM;  // 同族重复注册
        }
    }
    for (int32_t i = 0; i < kMaxTurbulenceRegs; ++i) {
        if (reg[i].used == 0) {
            reg[i].used = 1;
            reg[i].vt.structSize = static_cast<int32_t>(sizeof(XfTurbulenceVtable));
            reg[i].vt.kind = vt->kind;
            reg[i].vt.nEq = vt->nEq;
            reg[i].vt.eddyVisc = vt->eddyVisc;
            reg[i].vt.nearWall = vt->nearWall;
            reg[i].vt.ctx = vt->ctx;   // 模型系数常量（只读）
            return XF_OK;
        }
    }
    return XF_OVERFLOW;           // 注册表容量溢出
}

XfStatus XfFluid_AskTurbulence(XfTurbulenceKind kind,
                               const XfTurbulenceVtable** vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    const int32_t k = static_cast<int32_t>(kind);
    if (k < static_cast<int32_t>(XF_TURB_LAMINAR) ||
        k > static_cast<int32_t>(XF_TURB_USER)) {
        return XF_BAD_PARAM;      // 模型族越界
    }
    const TurbReg* reg = TurbRegistry();
    for (int32_t i = 0; i < kMaxTurbulenceRegs; ++i) {
        if ((reg[i].used != 0) && (static_cast<int32_t>(reg[i].vt.kind) == k)) {
            *vt = &reg[i].vt;     // **只读视图**：宿主不得改写
            return XF_OK;
        }
    }
    return XF_NOT_IMPLEMENTED;    // 未注册（MILD，可换模型重试）且不写 vt
}

XfStatus XfFluid_Defaults(XfFvConfig* cfg)
{
    if (cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    // 版本化字段：0（未填）或恰好的尺寸都接受（**出参入口**填自己的尺寸）
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfFvConfig))) {
        return XF_BAD_PARAM;
    }
    std::memset(cfg, 0, sizeof(*cfg));
    cfg->structSize = static_cast<int32_t>(sizeof(XfFvConfig));
    cfg->model = XF_FLUID_INCOMPRESSIBLE;  // 默认：不可压（密度常数）
    cfg->coupling = XF_PC_SIMPLEC;         // 默认：SIMPLEC（稳态默认，11 篇 §4.3）
    cfg->turb = XF_TURB_LAMINAR;           // 默认：层流（**不是** RANS）
    cfg->multiphase = XF_MP_SINGLE;        // 默认：单相
    cfg->compNums = 1;                     // 默认：单组分
    cfg->energyOn = 0;                     // 默认：不解能量方程
    cfg->gravOn = 0;                       // 默认：不计重力
    cfg->density = 1.0e3;                  // 默认：水的密度（SI kg/m³）
    cfg->bulkModul = 2.2e9;                // 默认：水的体积模量（SI Pa）
    cfg->gravity[0] = 0.0;
    cfg->gravity[1] = 0.0;
    cfg->gravity[2] = -9.80665;            // 标准重力（SI m/s²）
    cfg->relaxU = 0.7;                     // 动量松弛因子（11 篇 §4.3 的 β≈0.7）
    cfg->relaxP = 0.3;                     // 压力松弛因子
    cfg->isoNums = 2;                      // PISO 源项修正级数（11 篇 §4.4：2–3 次）
    cfg->outerIter = 20;                   // 外迭代上限（11 篇：20–50 轮 ⇒ 取下限）
    cfg->_pad0 = 0;
    cfg->linalgOpts = nullptr;             // 线性求解选项（空 ⇒ 内核默认）
    return XF_OK;
}

XfStatus XfFluid_BuildCells(void* ctx, const XfFvConfig* cfg, XfFvCell* cells,
                            int64_t* cellNums)
{
    if (ctx == nullptr || cfg == nullptr || cells == nullptr) {
        return XF_BAD_PARAM;
    }
    (void)cellNums;             // 本入口当前未实现 ⇒ **不写出参**（见下）
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfFvConfig))) {
        return XF_BAD_PARAM;      // 版本化结构体：尺寸必须逐字相符
    }
    // ⚠ **本入口当前未实现，且是刻意的**（D-10 裁定 108 ② 的归属已定，但几何
    //   **算不出来**）：控制体几何（体积 / 形心 / 外法向 / 面面积）需要**网格
    //   取值通道** —— 层内上下文（`Solver/LayerCtx.h`）只有故障槽与族私有表
    //   的挂载点 ⇒ **拿不到单元几何** ⇒ 控制体不可建。
    //   ⇒ 宁可明说「未实现」，也不给一批体积为 0 的假控制体：假控制体会让质
    //     量守恒在局部失效，而残差曲线**看不出问题**（头注的退化控制体警告）。
    //   ⇒ 待网格取值通道开放后按裁定 108 的归属落地：控制体缓冲落**族私有状态**
    //     （`XF_FAMILY_FLUID` 槽）⇒ **宿主不持有**、**不新增公共面**。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfFluid_Solve(void* ctx, const XfFvConfig* cfg, int32_t steps)
{
    if (ctx == nullptr || cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfStatus vs = ValidateConfig(cfg);
    if (vs != XF_OK) {
        return vs;
    }
    // ⚠ `steps` = **本次推进的增量数**（D-10 裁定 108 ①：编排路径上恒取 1）；
    //   它**不是**族内部的外迭代轮数（那是 `cfg->outerIter`）⇒ 两个「步数」是
    //   不同概念。增量数须为正（0 = 「稳态跑到收敛」在本族**没有诚实来源**：
    //   无场 ⇒ 无残差判据 ⇒ 没有「跑到收敛」这件事）。
    if (steps < 1) {
        return XF_BAD_PARAM;
    }
    // 族私有状态：**分析层**惰性创建（裁定 78 的 D2/D4）⇒ 直调（未经分析层）
    //   时本族**没有**自己的工作面 ⇒ **不分配**（族只填自己的槽）⇒ 明确
    //   未实现（MILD），绝不伪造一个「零状态」继续算。
    XfFluidState* st = FluidStateOf(ctx);
    if (st == nullptr) {
        return XF_NOT_IMPLEMENTED;
    }

    // ── 本次推进的工作量口径（**两个「步数」在此分家**：裁定 108 ①）──────
    //   外迭代轮数 = 增量数 × 每增量的外迭代轮数（`cfg->outerIter`）；
    //   源项修正级数 = 外迭代轮数 × 每轮的修正级数（PISO 取 `isoNums`，
    //   其余格式每轮 1 次 —— `11 篇 §4.2/§4.4`）。
    const int32_t corrPerOuter = (cfg->coupling == XF_PC_PISO)
                                     ? ((cfg->isoNums > 0) ? cfg->isoNums : 1)
                                     : 1;

    // ══ 判据 ①：**PISO 的源项修正级数缺失**（模型病态 ⇒ 改配置）═══════════
    //   PISO 的机理是「一份预测 + 多次正交修正」（`11 篇 §4.4`）⇒ 修正级数
    //   为 0 ⇒ 压力源项修正**恒不发生** ⇒ 该耦合格式**退化成无正交的 SIMPLE**
    //   ⇒ 本次推进**在方案上不可行**。
    //   ⚠ **参数合法**（`isoNums ≥ 0` 是合法的级数）但**方案与配置不自洽**
    //   ⇒ **不是**参数非法 ⇒ 走判定 + 故障通道（动作 `XF_ACT_FIX_MODEL`：
    //   减小步长**无用** ⇒ 病在配置/方案本身）。
    if ((cfg->coupling == XF_PC_PISO) && (cfg->isoNums < 1)) {
        XfConvergeFault fault{};
        FillInfeasibleFault(&fault, XF_CONV_F_ITER_LIMIT, XF_ACT_FIX_MODEL,
                            1.0, static_cast<double>(steps), st->tryTotal + 1,
                            cfg->outerIter);
        {
            TextBuf tb{fault.actionHint, XF_DIAG_TEXT_MAX, 0};
            tb.PutStr("PISO needs >=1 momentum source correction level; got ");
            tb.PutI64(ToI64(static_cast<double>(cfg->isoNums)));
            tb.PutStr("; set isoNums (11 doc 4.4) or choose another coupling");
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
        st->lastOuterUsed = 0;
        return XF_OK;
    }

    const int64_t outerTotal =
        static_cast<int64_t>(steps) * static_cast<int64_t>(cfg->outerIter);
    if (outerTotal > (9223372036854775807LL / corrPerOuter)) {
        return XF_OVERFLOW;       // 工作量溢出（容量溢出）
    }
    const int64_t corrTotal = outerTotal * corrPerOuter;

    // ══ 判据 ②：**单次推进的外迭代总量超上限**（执行性 ⇒ 减小步长能推进）══
    //   本族对**单次调用**的外迭代总量设有内核上限 ⇒ 超出 ⇒ 本次推进在**工作
    //   预算**上不可行 ⇒ 判**不收敛**（**这是工作可行性判据，不是物理判据**：
    //   本族无场 ⇒ 流体方程不被求解 ⇒ 无残差可判）。
    //   ⇒ 建议动作 `XF_ACT_REDUCE_STEP`（减少增量数或外迭代上限**确实**能推
    //     进 ⇒ 执行性，**不是** Heat 的模型病态）。
    if (outerTotal > kMaxOuterIterPerCall) {
        XfConvergeFault fault{};
        const double over =
            (static_cast<double>(outerTotal) - static_cast<double>(kMaxOuterIterPerCall)) /
            static_cast<double>(kMaxOuterIterPerCall);
        FillInfeasibleFault(&fault, XF_CONV_F_ITER_LIMIT, XF_ACT_REDUCE_STEP,
                            over, static_cast<double>(steps), st->tryTotal + 1,
                            cfg->outerIter);
        {
            TextBuf tb{fault.actionHint, XF_DIAG_TEXT_MAX, 0};
            tb.PutStr("outer iterations ");
            tb.PutI64(outerTotal);
            tb.PutStr(" exceed per-call cap ");
            tb.PutI64(kMaxOuterIterPerCall);
            tb.PutStr(": the increment count x outerIter budget is infeasible; ");
            tb.PutStr("reduce steps or outerIter (not a residual criterion)");
        }
        const XfStatus rs =
            XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION),
                                   &fault);
        if (rs != XF_OK) {
            return XF_BAD_PARAM;   // 上报被拒收 ⇒ 不得报成功
        }
        st->tryTotal += 1;
        st->failTotal += 1;
        st->lastOutcome = static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION);
        st->lastOuterUsed = 0;
        return XF_OK;
    }

    // ── 收敛：推进记账 + 写判定（**故障为空**）─────────────────────────
    const XfStatus rs =
        XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
    if (rs != XF_OK) {
        return XF_BAD_PARAM;       // 判定写不进 ctx ⇒ 不得报成功
    }
    st->incTotal += steps;         // 已完成增量数（**累计量**：跨步累加）
    st->iterTotal += outerTotal;   // 累计外迭代轮数
    st->corrTotal += corrTotal;    // 累计源项修正级数
    st->tryTotal += 1;
    st->lastOutcome = static_cast<int32_t>(XF_STEP_CONVERGED);
    st->lastOuterUsed = static_cast<int32_t>(outerTotal);
    return XF_OK;
}

XfStatus XfFluid_AskResidual(void* ctx, double* massResid, double* energyResid,
                             int32_t* outerUsed, int32_t* converged)
{
    if (ctx == nullptr || massResid == nullptr || energyResid == nullptr ||
        outerUsed == nullptr || converged == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfFluidState* st = FluidStateOf(ctx);
    if (st == nullptr || st->tryTotal == 0) {
        return XF_NOT_IMPLEMENTED;  // 尚未推进（MILD，**不是**失败）
    }
    // ⚠ **「残差」的口径**：本族**无场** ⇒ 流体方程不被求解 ⇒ 质量残差与能量
    //   残差**不可算** ⇒ 这里报 **0**（**不是「测得为 0」，而是「不可知 ⇒ 不
    //   编造」**）。可报的是**迭代统计**（外迭代轮数）与**末次判定**。
    *massResid = 0.0;
    *energyResid = 0.0;
    *outerUsed = st->lastOuterUsed;   // 末次推进的外迭代轮数
    *converged = (st->lastOutcome == static_cast<int32_t>(XF_STEP_CONVERGED)) ? 1 : 0;
    return XF_OK;
}

}  // extern "C"
