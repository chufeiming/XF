/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Heat.h
 *  模块:   solver（L8 编排） / heat（瞬态热传导·相变·辐射）
 *  职责:   瞬态热时间积分、相变潜热处理、表面对表面辐射
 *          （`txt/XF/11_热传导与流体求解设计.md §1 §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Crank-Nicolson 默认只在无相变时开**：CN 二阶精度但**不保单调**，
 *      相变这类强非线性源项下会出现温度振荡（物理上不可能的过热/过冷），
 *      而且振荡会被后处理画成"锯齿"。有相变时退回后向欧拉是**有意的精度
 *      换稳健**——瞬态热的一次振荡对工程结论的影响远大于一阶精度损失。
 *
 *      **相变的等效比热法不是精确法**：它把潜热摊在一个温度区间里当热容，
 *      区间越宽越平滑也越失真。XF 要求显式给出区间宽度并在结果元数据里
 *      登记——否则"熔化时间"这个结论没有任何可复核的依据。
 *
 *      **辐射用线性化而不是每步重算角因子**：角因子依赖表面温度分布，
 *      每次迭代重算的代价高于收益；工业区的做法是按初始温度算一次角因子，
 *      后续按非线性辐射系数迭代。
 *
 *      **热-结构耦合的顺序是强制的**：先解温度场、再把热应变送进力学，
 *      不得交错——交错会得到与网格相关的耦合结果（取决于划分顺序）。
 *
 *      **本族不收敛 ⇒ 返 `XF_OK` + 写判定与故障**（D-10 裁定 96 · 3′ 子项②
 *      的**第 3 族**）：判据 = **模型病态**（相变等效比热爆炸 / 时间步降到下
 *      限仍不可解析）⇒ 建议动作恒为 **`XF_ACT_FIX_MODEL`**（**不新增**段内码、
 *      **不引入**第二通道）⇒ **不照抄** Transient（执行性步长可行性）与
 *      Spectral（双通道）⇒ 详见 `XfHeat_Step` 的 `@note` 与本头末的失败矩阵块。
 *
 *      **⚠ 前提失效的可机械检查条件（裁定 96）**：本头出现**迭代语义 /
 *      `XF_CONV_F_*` / 族级 `XfStepOutcome` 承诺**，**或** `src/Solver/Heat/`
 *      **非桩**，**或** `src/Solver/SolverInternal.h` 出现 `XF_FAMILY_HEAT`
 *      ⇒ ⇒「Heat 是线性问题 ⇒ 不纳入 3′」的**前提失效** ⇒ **结论必改**
 *      （检查方法：报告 `docs/DEFECTS/evidence/heat_noconverge_class.md`
 *      §3.3.2 的 6 条 grep；现状 **T1–T6 全部已触发** ⇒ 本族已真实化）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、mesh/data、field/data、linalg/sparse
 *  导出:   XfHeatScheme、XfPhaseKind、XfRadiationCfg、XfHeatConfig、
 *          XfHeat_Defaults、XfHeat_AskEnthalpy、XfHeat_Step、
 *          XfHeat_ViewFactor、XfHeat_AskTemperature
 *  不变量: CN 格式下矩阵保持对称；相变区间宽度 > 0；温度场单位恒为 K
 *  线程:   求解上下文 ctx-confined；辐射角因子为只读视图
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `168–174`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev3  **散文补正 + 失败矩阵块对齐 + 段语义修正**（D-10 裁定 96
 *                        · 3′ 子项② 的**第 3 族**：Heat 族真实化）：
 *                        ① **「不收敛 ⇒ `XF_BAD_PARAM`」的段语义修正**：旧散文把
 *                           「时间步降到下限仍不收敛」塞进 `XF_BAD_PARAM`（CORE 段
 *                           「参数非法」⇒ **段语义不符**）⇒ 改为「**返 `XF_OK` +
 *                           写判定与故障**」（裁定 96 的强制验收项）；
 *                        ② **判据写成 Heat 自有的「模型病态」**：不收敛 ⇒ 返
 *                           `XF_OK` + 非 CONVERGED 判定 + 故障（`code` 非「无」·
 *                           **建议动作恒为 `XF_ACT_FIX_MODEL`**）⇒ 与 Transient
 *                           （执行性步长可行性）· Spectral（双通道）**互不同类**
 *                           ⇒ 不照抄；
 *                        ③ **诚实边界入头**：公共面无网格/材料/场通道 ⇒ 本族
 *                           不求解热传导方程（辐射 Picard 迭代**尚未发生**）；
 *                        ④ **失败矩阵块逐行对齐**（5 行的码集合与各入口 `@return`
 *                           散文逐条对齐 ⇒ PM001 = 0）：`XfHeat_Defaults` 只列
 *                           `XF_BAD_PARAM`（该入口无 ctx ⇒ 不涉私有面/未实现路径），
 *                           其余四行按实现列码；**码列起点（@25）与出参单元格起点
 *                           （@73）逐行保持**（`tools/matrix_geom.py` 0 违规）。
 *                        ⚠ **纯散文 / 纯空白**：公共面既有 ABI 条目（字段 / 枚举成员
 *                        / 宏 / 签名）**一字未动** ⇒ `tools/abi.py --check` 快照零漂移。
 *============================================================================*/
#ifndef XF_SOLVER_PHYSICS_HEAT_H
#define XF_SOLVER_PHYSICS_HEAT_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 时间积分格式
typedef enum XfHeatScheme : int {
    XF_HEAT_BE = 0,  ///< 后向欧拉（一阶；**有相变时的默认**）
    XF_HEAT_CN = 1   ///< Crank-Nicolson（二阶；**无相变时默认**）
} XfHeatScheme;

/// 相变类型
typedef enum XfPhaseKind : int {
    XF_PHASE_NONE      = 0,  ///< 无相变（纯导热）
    XF_PHASE_MELT      = 1,  ///< 熔化（固→液，**吸热**）
    XF_PHASE_FREEZE    = 2,  ///< 凝固（液→固，放热）
    XF_PHASE_SUBLIM    = 3,  ///< 升华/凝华
    XF_PHASE_USER      = 4   ///< 用户相变律（回调给出等效比热曲线）
} XfPhaseKind;

/// 表面对表面辐射配置
typedef struct XfRadiationCfg {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfRadiationCfg)**
    double   sigma;        ///< 斯特藩-玻尔兹曼常数（SI W/(m²·K⁴)）
    double   emissSurf;    ///< 工件发射率（0..1）
    double   emissEnv;     ///< 环境发射率（0..1）
    double   tempEnv;      ///< 环境温度（SI K）
    int32_t  on;           ///< 1 = 启用
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfRadiationCfg;

/// 瞬态热配置
typedef struct XfHeatConfig {
    int32_t         structSize;  ///< **首字段，必须 == sizeof(XfHeatConfig)**
    XfHeatScheme    scheme;      ///< 时间积分格式
    XfPhaseKind     phase;       ///< 相变类型
    double          dt;          ///< 初始时间步（SI s）
    double          dtMin;       ///< 最小时间步（SI s）
    double          tempInit;    ///< 初始温度（SI K）
    double          latent;      ///< 潜热（SI J/kg）
    double          phaseLo;     ///< 相变起始温度（SI K）
    double          phaseHi;     ///< 相变终止温度（SI K）
    XfRadiationCfg  radiation;   ///< 辐射配置（`on`=0 时忽略）
    int32_t         buoyancyOn;  ///< 1 = 计入自然对流等效导热
    int32_t         _pad0;       ///< 显式填充至 8 字节对齐
    const XfSolverOpts* linalgOpts; ///< 线性求解选项（可空 ⇒ 内核默认）
} XfHeatConfig;

/**
 * @brief 填充瞬态热配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfHeatConfig)）。
 * @return XF_OK；cfg 为 NULL 或版本化尺寸不符返回 XF_BAD_PARAM。
 * @note 默认取**后向欧拉**（含相变时唯一稳健的格式）、无相变、无辐射、
 *       初始温度 293.15 K。
 * @see XfHeat_Step()
 */
XfStatus XfHeat_Defaults(XfHeatConfig* cfg);

/**
 * @brief 取焓（含相变潜热）。**[EVOLVING]**
 * @param[in]  ctx  求解上下文。
 * @param[in]  x    温度场（SI K）。
 * @param[out] h    出参焓场（SI J/kg；长度与温度场同）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 h；**本入口当前未实现**
 *         返回 XF_NOT_IMPLEMENTED（MILD）且不写 h。
 * @note 标 [EVOLVING]：相变焓的实现是"等效比热法"还是"焓增量法"在实测
 *       前未定稿；两者对熔化时间的差异可达数十个百分点，故必须由实测选定。
 * @warning **本入口当前未实现，且是刻意的**：① 口径本身**尚未定稿**（上面
 *          的 [EVOLVING]）⇒ 本族**不预设**任一口径；② 即便口径选定，**显热
 *          部分**需要 c_p(T) 的**材料通道**（公共面未开放）⇒ 焓场不可算。
 *          ⇒ 宁可明说「未实现」，也不给一个口径未定的焓场。
 * @warning 相变区间宽度直接决定结果可信度：**宽度与实际固液共存区不符时，
 *          熔化时间的误差没有任何事后补救手段**。
 * @see XfPhaseKind
 */
XfStatus XfHeat_AskEnthalpy(void* ctx, XfField x, XfField h);

/**
 * @brief 推进一步瞬态热。**[STABLE]**
 * @param[in]  ctx  求解上下文。
 * @param[in]  cfg  瞬态热配置。
 * @param[in]  time 目标绝对时间（SI s）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；族私有状态未就绪返回
 *         XF_NOT_IMPLEMENTED（MILD）；数值溢出返回 XF_OVERFLOW；**模型病态
 *         （不收敛）返回 XF_OK 并把非 CONVERGED 判定与结构化故障写进 ctx
 *         故障槽**（故障类别非「无」· 建议动作 `XF_ACT_FIX_MODEL`）。
 * @note **不收敛不是状态码**（`Core/Status.h` 头注 · `09 篇 §7`）：本族**没有**
 *       段语义正确的数值失败码可返 ⇒ 一律「**返 `XF_OK` + 写判定与故障**」
 *       （**单通道**）⇒ 宿主按 ctx 读回判定（`XfSolver_AskVerdict`）与故障。
 * @note **本族的收敛判据 = 模型良态**（**不照抄别族**）：① **相变等效比热
 *       病态**（相变区间窄于 1e-3 K ⇒ `L/(T_hi−T_lo)` 爆炸 ⇒ 焓账不可信；
 *       `11 篇 §2.5` 的陷阱 T-P1）⇒ 故障类别 `XF_CONV_F_ENERGY`；② **时间步降到
 *       下限仍不可解析**（子步长已低于 `dtMin` ⇒ 再降步长无效 ⇒ 病在模型而非
 *       步长）⇒ 故障类别 `XF_CONV_F_ITER_LIMIT`；两者的**建议动作恒为
 *       `XF_ACT_FIX_MODEL`**（**不可用参数绕过**）。
 * @note ⚠ **与 Transient 的同一观测量、不同定性**：Transient 把「子步长 <
 *       dtMin」判为**执行性**（动作 `XF_ACT_REDUCE_STEP`）；本族把它判为
 *       **模型病态**（动作 `XF_ACT_FIX_MODEL`：减小步长**已用尽**）⇒ 两者
 *       **不照抄**。⚠ **不照抄 Spectral 的双通道**：Spectral 有段语义正确的
 *       码（`XF_LINALG_NO_CONVERGE`）⇒ 才保留双通道；本族**没有**。
 * @note 辐射项使问题非线性：每步用上一迭代温度更新等效发射率即可收敛，
 *       通常 2–3 次。⚠ **诚实边界**：本族公共面**无网格/材料/场通道** ⇒
 *       **不求解**热传导方程 ⇒ 该 **Picard 迭代在本族尚未发生**（单面-环境的
 *       等效发射率有闭式 ⇒ 迭代次数 0）⇒ 随面网络与几何通道开放而生效。
 * @warning **有相变 ⇒ 强制退回后向欧拉**：CN 在相变的强非线性源项下不保单调
 *          ⇒ 会振荡 ⇒ 配置里的 `scheme = XF_HEAT_CN` 在有相变时**不生效**
 *          （**精度换稳健**，见文件头说明）。
 * @see XfHeatScheme
 */
XfStatus XfHeat_Step(void* ctx, const XfHeatConfig* cfg, double time);

/**
 * @brief 计算表面对表面角因子（**只读视图**）。**[STABLE]**
 * @param[in]  ctx    求解上下文。
 * @param[in]  faces  面号数组（长度 ≤ 64；**须升序**）。
 * @param[in]  count  面数（≥2；单面无辐射）。
 * @param[out] view   出参角因子矩阵（count×count，行主序；行 i 面看列 j 面）。
 * @return XF_OK；参数非法或 faces 非升序返回 XF_BAD_PARAM 且不写 view；
 *         面数超限返回 XF_BAD_PARAM；**本入口当前未实现**返回
 *         XF_NOT_IMPLEMENTED（MILD）且不写 view。
 * @note 角因子矩阵**行和恒为 1**（互易性：F_ij·A_j = F_ji·A_i）。这是可验证
 *       不变量，单测直接断言它——角因子算错在这类实现里很常见。
 * @warning **本入口当前未实现，且是刻意的**：视口法（区域法）需要**几何**——
 *          面的位置、面积与法向；层内上下文只有故障槽与族私有表的挂载点 ⇒
 *          **拿不到面几何** ⇒ 角因子不可算 ⇒ 宁可明说「未实现」，也不给一个
 *          「看起来行和为 1」的假角因子矩阵（互易性一旦算错，辐射网络整体失真）。
 * @warning 视口法计算对**退化面**（面积为零）敏感；这类面须在建模期剔除。
 * @see XfRadiationCfg
 */
XfStatus XfHeat_ViewFactor(void* ctx, const int64_t* faces, int32_t count,
                           double* view);

/**
 * @brief 取温度场（**只读视图**）。**[INTERNAL]**
 * @param[in]  ctx   求解上下文。
 * @param[in]  stepId 结果步号（−1 = 当前末步）。
 * @param[out] temp  出参温度场句柄（**只读**，随上下文销毁失效）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；步号越界返回 XF_BAD_PARAM；
 *         **本入口当前未实现**返回 XF_NOT_IMPLEMENTED（MILD）且不写出参。
 * @warning [INTERNAL]：后处理取温度经 `Post/Result.h` 的派生量入口，本入口
 *          只供耦合步内部使用。
 * @warning **本入口当前未实现，且是刻意的**：温度场**随 Arena 走**（场句柄由
 *          场层分配、由其持有者释放）⇒ 本族**没有 Arena** ⇒ 不持有温度场 ⇒
 *          绝不用一个「空壳句柄」冒充温度场。
 * @see XfHeat_Step()
 */
XfStatus XfHeat_AskTemperature(void* ctx, int64_t stepId, XfField* temp);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                  失败状态码                                           出参
 *   ------------------- ----------------------------------------------- --------------------
   XfHeat_Defaults       XF_BAD_PARAM                                    保持原值
   XfHeat_AskEnthalpy    XF_BAD_PARAM / XF_NOT_IMPLEMENTED               保持原值
   XfHeat_Step           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHeat_ViewFactor     XF_BAD_PARAM / XF_NOT_IMPLEMENTED               保持原值
   XfHeat_AskTemperature XF_BAD_PARAM / XF_NOT_IMPLEMENTED               保持原值
 *   ------------------- ----------------------------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 *   · **本族不收敛 ⇒ 返 XF_OK + 写判定与故障**（**单通道**）：本族**没有**段
 *     语义正确的数值失败码可返（`XF_LINALG_NO_CONVERGE` 那类码属 **LINALG
 *     段**「迭代未达容差」，不是本族的语义）⇒ **不引入第二通道**、**不新增
 *     段内状态码** ⇒ 「模型病态 ⇒ 改模型」由故障的**建议动作
 *     `XF_ACT_FIX_MODEL`** 承载（`Solver/Convergence.h` 已有的枚举）。
 *   · `XF_OVERFLOW` 只出现在 `XfHeat_Step` 行：**数值溢出**（等效比热或辐射
 *     交换量出现非有限值）⇒ 它是"内核没把活干完"⇒ **不是**不收敛 ⇒ 走状态码。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_PHYSICS_HEAT_H */
