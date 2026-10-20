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
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 44①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_SOLVER_HEAT_H
#define XF_SOLVER_HEAT_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 时间积分格式
typedef enum XfHeatScheme {
    XF_HEAT_BE = 0,  ///< 后向欧拉（一阶；**有相变时的默认**）
    XF_HEAT_CN = 1   ///< Crank-Nicolson（二阶；**无相变时默认**）
} XfHeatScheme;

/// 相变类型
typedef enum XfPhaseKind {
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
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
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
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 h；相变区间未设返回
 *         XF_BAD_PARAM。
 * @note 标 [EVOLVING]：相变焓的实现是"等效比热法"还是"焓增量法"在实测
 *       前未定稿；两者对熔化时间的差异可达数十个百分点，故必须由实测选定。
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
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；时间步降到下限仍不收敛返回
 *         XF_BAD_PARAM（**热传导通常线性，不收敛意味着约束/材料病态**）。
 * @note 辐射项使问题非线性：每步用上一迭代温度更新等效发射率即可收敛，
 *       通常 2–3 次。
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
 *         面数超限返回 XF_BAD_PARAM。
 * @note 角因子矩阵**行和恒为 1**（互易性：F_ij·A_j = F_ji·A_i）。这是可验证
 *       不变量，单测直接断言它——角因子算错在这类实现里很常见。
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
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；步号越界返回 XF_BAD_PARAM。
 * @warning [INTERNAL]：后处理取温度经 `Post/Result.h` 的派生量入口，本入口
 *          只供耦合步内部使用。
 * @see XfHeat_Step()
 */
XfStatus XfHeat_AskTemperature(void* ctx, int64_t stepId, XfField* temp);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                  失败状态码                                           出参
 *   ------------------- ----------------------------------------------- --------------------
   XfHeat_Defaults       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHeat_AskEnthalpy    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHeat_Step           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHeat_ViewFactor     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHeat_AskTemperature XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
 *   ------------------- ----------------------------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_HEAT_H */