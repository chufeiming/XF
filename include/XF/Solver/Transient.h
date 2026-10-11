/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Transient.h
 *  模块:   solver（L8 编排） / transient（隐式瞬态动力学）
 *  职责:   Newmark 隐式积分、Rayleigh/比例/模态阻尼与数值阻尼选项
 *          （`txt/XF/10_瞬态与显式动力学设计.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Newmark 平均加速度是默认**：β=1/4、γ=1/2 时**无数值阻尼**、二阶精度、
 *      且在时间步放大时**不衰减高频**（只是放大数值误差）。通用 β、γ 的代价
 *      是引入与物理无关的耗散：它能让高频噪声"看起来消失"，于是使用者误以为
 *      时间步是安全的，直到某个薄壁高频问题出现反常共振。
 *
 *      **数值阻尼是显式开关而不是默认参数**：只有两处该开——① 冲击载荷下的
 *      高频噪声污染（且**必须同时做能量核算**）；② 结构-柔性板耦合中主动
 *      过滤板的高阶模态。其它场合开数值阻尼等于往结果里掺假耗散。
 *
 *      **时间步由精度控制不由稳定性控制**：Newmark 无条件稳定，所以"减小
 *      时间步"提高的是精度而不是稳定性。把它当成稳定性问题处理会让用户在
 *      不需要的地方付出十倍代价。
 *
 *      **能量核算与阻尼选项绑定**：任何非零数值阻尼或模态阻尼都必须在结果
 *      元数据里登记阻尼功率，否则能量平衡检查会把"耗散掉的能量"当成错误。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、mesh/data、field/data、linalg/sparse、
 *          solver/converge
 *  导出:   XfNewmarkKind、XfDampingKind、XfNewmarkConfig、XfEnergyBalance、
 *          XfTransient_Defaults、XfTransient_Step、XfTransient_ApplyDamping、
 *          XfRayleigh_Fit、XfTransient_AskEnergy、XfTransient_AskResidual、
 *          XfTransient_NumericalDamping
 *  不变量: 平均加速度参数恒满足 γ ≥ β/2（否则高频发散）；每步的能量账
 *          内功 − 外功 − 应变能 − 动能 − 阻尼功 = 残差，残差相对量级可查
 *  线程:   求解上下文 ctx-confined；能量账随上下文存活
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *============================================================================*/
#ifndef XF_SOLVER_TRANSIENT_H
#define XF_SOLVER_TRANSIENT_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Solver/Convergence.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Newmark 积分格式
typedef enum XfNewmarkKind {
    XF_NEWMARK_AVERAGE_ACCEL = 0,  ///< 平均加速度（β=1/4, γ=1/2；**默认，无阻尼**）
    XF_NEWMARK_LINEAR_ACCEL = 1,  ///< 线性加速度（β=1/8, γ=1/2；条件稳定）
    XF_NEWMARK_GENERAL      = 2   ///< 通用（由 beta/gamma 给定；须 γ ≥ β/2）
} XfNewmarkKind;

/// 阻尼模型
typedef enum XfDampingKind {
    XF_DAMP_NONE     = 0,  ///< 无阻尼（模态/自由振动）
    XF_DAMP_RAYLEIGH = 1,  ///< Rayleigh（α·M + β·K；**默认**，两点标定）
    XF_DAMP_MODAL    = 2,  ///< 模态阻尼（各阶独立给 ζ；实物标定首选）
    XF_DAMP_NUMERIC  = 3   ///< 数值阻尼（**非物理**；必须登记，见文件头第四段）
} XfDampingKind;

/// 瞬态配置
typedef struct XfNewmarkConfig {
    int32_t       structSize;  ///< **首字段，必须 == sizeof(XfNewmarkConfig)**
    XfNewmarkKind newmark;    ///< 积分格式
    XfDampingKind damping;    ///< 阻尼模型
    double        dt;         ///< 初始时间步（SI s；>0）
    double        dtMin;      ///< 最小时间步（SI s）
    double        dtMax;      ///< 最大时间步（SI s）
    double        beta;       ///< Newmark β（`XF_NEWMARK_GENERAL` 时生效）
    double        gamma;      ///< Newmark γ（同上）
    double        rayleighA;  ///< Rayleigh α（1/s）
    double        rayleighB;  ///< Rayleigh β（s）
    double        modalZeta;  ///< 模态阻尼比（`XF_DAMP_MODAL` 时生效）
    double        modalZetaHi;///< 高阶模态阻尼比（可选；>0 覆盖 modalZeta）
    int32_t       useNewmarkChol; ///< 1 = 用 Cholesky 分解累积有效刚度
    int32_t       _pad0;      ///< 显式填充至 8 字节对齐
    const XfSolverOpts* linalgOpts; ///< 线性求解选项（可空 ⇒ 内核默认）
} XfNewmarkConfig;

/// 瞬态能量账（**守恒检查的唯一数据来源**）
typedef struct XfEnergyBalance {
    double workIn;    ///< 外力总功（SI J）
    double strainEn;  ///< 应变能（SI J）
    double kineticEn; ///< 动能（SI J）
    double dampWork;  ///< 阻尼耗散功（SI J；**非物理阻尼也计入此处**）
    double residual;  ///< 能量残差 = 外功 − 应变能 − 动能 − 阻尼功（SI J）
    double relResid;  ///< 相对残差（÷ 外功绝对值）
    int64_t steps;    ///< 已完成步数
    int32_t _pad0;    ///< 显式填充至 8 字节对齐
} XfEnergyBalance;

/**
 * @brief 填充瞬态配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfNewmarkConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取平均加速度（**无数值阻尼**）+ Rayleigh 阻尼 + 两点标定的缺省值。
 *       新平均加速度给出的是**最保守**的能量账：数值耗散为零，任何能量不守恒
 *       都来自建模错误而不是算法。
 * @see XfTransient_Step()
 */
XfStatus XfTransient_Defaults(XfNewmarkConfig* cfg);

/**
 * @brief 推进一步瞬态（**隐式 Newmark + 非线性可组合**）。[STABLE]
 * @param[in]  ctx      求解上下文。
 * @param[in]  cfg      瞬态配置。
 * @param[in]  time     目标绝对时间（SI s；>0；本函数推进到该时刻）。
 * @param[out] stepInfo 出参本步信息（实际步长、成功次数、失败次数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；时间步降到下限仍不收敛时返回
 *         XF_OK 并在 `stepInfo` 中给出失败计数（**数值失败不走状态码**）。
 * @note 时间步自适应在本函数内部闭环：牛顿迭代不收敛 ⇒ 切步重试。
 * @warning 若选用 `XF_DAMP_NUMERIC`，`stepInfo` 会标记非物理耗散；
 *          结果元数据必须登记，否则能量平衡检查会误报。
 * @see XfEnergyBalance
 */
XfStatus XfTransient_Step(void* ctx, const XfNewmarkConfig* cfg, double time,
                          int32_t* stepInfo);

/**
 * @brief 取瞬态能量账（**守恒检查入口**）。[STABLE]
 * @param[in]  ctx  求解上下文。
 * @param[out] eb   出参能量账。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 eb；尚未推进返回
 *         XF_NOT_IMPLEMENTED（MILD）且不写 eb。
 * @note 能量账是**累计量**：跨步累加，故需与结果步号一起记录，否则读数
 *       无法对应到某个输出时刻。
 * @see XfStepOutcome
 */
XfStatus XfTransient_AskEnergy(void* ctx, XfEnergyBalance* eb);

/**
 * @brief 装配阻尼矩阵（Rayleigh / 比例 / 模态）。**[STABLE]**
 * @param[in]  ctx      求解上下文。
 * @param[in]  cfg      瞬态配置。
 * @param[in]  stiffness 刚度矩阵（可空；`XF_DAMP_RAYLEIGH` 必填）。
 * @param[in]  mass     质量矩阵（可空；模态阻尼与 Rayleigh 必填之一）。
 * @param[out] damp     出参阻尼矩阵（行主序；长度 = 阶数平方）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 damp；所需矩阵缺失返回
 *         XF_BAD_PARAM。
 * @retval XF_DAMP_RAYLEIGH  C = α·M + β·K，**两点标定**（给定两个模态的频率与阻尼）。
 * @retval XF_DAMP_MODAL     C 按各阶 ζ 构造（实物标定首选）。
 * @retval XF_DAMP_NUMERIC   C 含非物理项，**必须在结果元数据登记**。
 * @note 阻尼矩阵**不对称耦合**问题：显式近似下 FSI 的附加质量项只在速度侧，
 *       整块按对称存储会得到"看起来收敛但耦合耗散偏大"的结果。
 * @see XfRayleigh_Fit()
 */
XfStatus XfTransient_ApplyDamping(void* ctx, const XfNewmarkConfig* cfg,
                                  XfMat stiffness, XfMat mass, XfMat* damp);

/**
 * @brief Rayleigh 两点标定（**由目标频率与阻尼反解 α、β**）。[STABLE]
 * @param[in]  freq1  标定点 1 频率（Hz；>0）。
 * @param[in]  zeta1  标定点 1 阻尼比（–；>0）。
 * @param[in]  freq2  标定点 2 频率（Hz；> freq1）。
 * @param[in]  zeta2  标定点 2 阻尼比（–；>0）。
 * @param[out] alpha  出参质量比例系数 α（1/s）。
 * @param[out] beta   出参刚度比例系数 β（s）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；两点同频返回
 *         XF_BAD_PARAM（**方程奇异**：同频无法区分两个系数）。
 * @note 两点必须**分得开**：典型取 1 阶与 10 阶，间距太近会让 α、β 的
 *       相对误差放大到几十个百分点。
 * @see XfTransient_ApplyDamping()
 */
XfStatus XfRayleigh_Fit(double freq1, double zeta1, double freq2, double zeta2,
                        double* alpha, double* beta);

/**
 * @brief 取残差与迭代统计（**调参诊断**）。**[INTERNAL]**
 * @param[in]  ctx       求解上下文。
 * @param[out] resid     出参末步残差范数（外力/内力差；SI N 或按场族）。
 * @param[out] massAddRatio 出参附加质量比（显式路径的质量缩放；隐式恒 0）。
 * @param[out] stepsUsed 出参实际步数。
 * @param[out] converged 出参末步是否收敛（1/0）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @warning [INTERNAL]：统计随上下文存活，下一步求解即被覆盖。
 * @see XfTransient_Step()
 */
XfStatus XfTransient_AskResidual(void* ctx, double* resid, double* massAddRatio,
                                 int32_t* stepsUsed, int32_t* converged);

/**
 * @brief 查询数值阻尼是否启用及其耗散量。**[INTERNAL]**
 * @param[in]  ctx    求解上下文。
 * @param[out] on     出参是否启用数值阻尼（1/0）。
 * @param[out] wNum   出参数值耗散功（SI J；启用时才有意义）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 这是"结果里有多少能量是假的"的**唯一核查入口**：启用数值阻尼时，
 *       该耗散必须能从总能量账里单独扣出来。
 * @see XfEnergyBalance
 */
XfStatus XfTransient_NumericalDamping(void* ctx, int32_t* on, double* wNum);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_TRANSIENT_H */