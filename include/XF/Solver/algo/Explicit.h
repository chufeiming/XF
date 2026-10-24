/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Explicit.h
 *  模块:   solver（L8 编排） / explicit（显式动力学）
 *  职责:   中心差分、质量缩放、沙漏控制、显式接触与临界时间步
 *          （`txt/XF/10_瞬态与显式动力学设计.md §3 §5 §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **临界时间步是硬上限而不是建议**：中心差分对最柔自由度稳定的时间步
 *      与其最小固有频率成反比。毫秒级钢件冲击的 dt 常在 1e-8 s 量级——**不
 *      引入人工惯性（质量缩放）就根本算不动**，这也是显式法能上亿单元的唯一
 *      原因。
 *
 *      **质量缩放必须记账**：人为增加的节点质量会改变应力波的传播特性。做法
 *      不是"缩放到能算就行"，而是按**给定的质量缩放上限**（典型 5%–20%）取
 *      最小可用 dt 反推允许的附加质量，并把实际缩放比写进结果元数据。
 *
 *      **沙漏控制是选件不是补丁**：1 点积分的 8 节点六面体有 9 个零能模态。
 *      粘性稳定化便宜但耗散真实能量；B-bar/Broyden 等几何稳定化耗散小而实现
 *      复杂。默认选粘性并在能量账里单列其耗散，是**可核对的诚实**而非隐藏。
 *
 *      **显式接触必须有穿透判据**：罚刚度过大 ⇒ 显式接触需要极小 dt（刚度与
 *      质量比直接进稳定性条件）。故默认允许有限穿透并给出穿透量上限判据，
 *      而不是把罚刚度拉到不收敛。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、mesh/data、field/data、linalg/sparse,
 *          solver/converge
 *  导出:   XfHourglassKind、XfExplicitContactAlg、XfExplicitConfig、
 *          XfExplicitStat、XfExplicit_Defaults、XfExplicit_CriticalDt、
 *          XfExplicit_ApplyMassScaling、XfExplicit_Step、XfExplicit_AskStat
 *  不变量: 质量缩放比 ≤ 配置上限；实际 dt ≤ 临界 dt；沙漏能量占总内能的
 *          比例可查（超阈发诊断警告）
 *  线程:   求解上下文 ctx-confined；统计量随上下文存活
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块补列散文已承诺的码**（G15-PM001 批 1A ·
 *                        裁定 165 ①）：`XfExplicit_CriticalDt` 行补
 *                        `XF_LINALG_SINGULAR`（散文 `:116` 已承诺「质量矩阵缺秩
 *                        返回 `XF_LINALG_SINGULAR`」，矩阵漏列 ⇒ 调用方无从知道
 *                        会收到该码）⇒ 纯注释，ABI 快照不变。
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `181–187`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_SOLVER_ALGO_EXPLICIT_H
#define XF_SOLVER_ALGO_EXPLICIT_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Solver/core/Convergence.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 沙漏/零能模态控制方式
typedef enum XfHourglassKind : int {
    XF_HG_NONE_VISCOUS = 0,  ///< 无（**仅当单元族无零能模态时合法**）
    XF_HG_VISCOUS      = 1,  ///< 粘性稳定化（**默认**；便宜、耗散真实能量）
    XF_HG_BBAR         = 2,  ///< B-bar/矩阵均值（几何法；耗散小，实现复杂）
    XF_HG_BROYDEN      = 3,  ///< Broyden 法（几何法；1 点积分专用）
    XF_HG_STIFFENING   = 4   ///< 硬化法（关键字式；最鲁棒，最费内存）
} XfHourglassKind;

/// 显式接触算法
typedef enum XfExplicitContactAlg : int {
    XF_EXCONTACT_PENALTY = 0,  ///< 罚（**默认**；显式步下唯一实用选项）
    XF_EXCONTACT_TIE     = 1,  ///< 永久绑定（无状态机、无开关）
    XF_EXCONTACT_LAG      = 2   ///< 拉格朗日（时间步敏感，显式下少用）
} XfExplicitContactAlg;

/// 显式配置
typedef struct XfExplicitConfig {
    int32_t              structSize;  ///< **首字段，== sizeof(XfExplicitConfig)**
    double               dt;          ///< 初始时间步（SI s；>0）
    double               dtMin;       ///< 最小时间步（SI s）
    double               dtScale;     ///< 临界步的安全系数（默认 0.9）
    double               massScaleMax;///< 允许的最大质量缩放比（默认 0.1）
    XfHourglassKind      hourglass;   ///< 沙漏控制方式
    double               hgAlpha;     ///< 粘性稳定化系数（0 = 自动）
    XfExplicitContactAlg contactAlg;  ///< 显式接触算法
    double               penLimit;    ///< 允许穿透上限（特征长度比；默认 1e-3）
    int32_t              contactOn;   ///< 1 = 启用接触
    int32_t              _pad0;       ///< 显式填充至 8 字节对齐
    const XfSolverOpts*  linalgOpts;  ///< 线性求解选项（可空；显式路径通常直解）
} XfExplicitConfig;

/// 显式统计（**结果元数据的直接来源**）
typedef struct XfExplicitStat {
    double   dtCritical;   ///< 临界时间步（SI s）
    double   dtActual;     ///< 实际使用步长（SI s）
    double   massRatio;    ///< 实际质量缩放比（0 = 未缩放）
    double   massAdded;    ///< 附加质量总量（SI kg）
    double   hgEnergy;     ///< 沙漏耗散能（SI J）
    double   internalEn;   ///< 内能（SI J）
    double   kineticEn;    ///< 动能（SI J）
    int64_t  steps;        ///< 已完成步数
    int32_t  maxPenRatio;  ///< 最大穿透比（÷ 特征长度，×1e3 存为整）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfExplicitStat;

/**
 * @brief 填充显式配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfExplicitConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取安全系数 0.9、质量缩放上限 10%、粘性沙漏、罚接触、穿透限 1e-3。
 *       10% 是"算得动又不至于明显改变波传播"的经验上限，不是物理建议。
 * @see XfExplicit_CriticalDt()
 */
XfStatus XfExplicit_Defaults(XfExplicitConfig* cfg);

/**
 * @brief 计算临界稳定时间步（**装配前的最小特征值估计**）。[STABLE]
 * @param[in]  ctx  求解上下文（须已完成边界条件施加）。
 * @param[in]  cfg  显式配置。
 * @param[out] dtCrit 出参临界步长（SI s）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 dtCrit；质量矩阵缺秩返回
 *         `XF_LINALG_SINGULAR`。
 * @note 用 Lanczos 估计最小特征值（不是全谱），成本约为一次求解的 1/3。
 *       **不需要质量缩放时应先把本值写进报告**——它是"要不要缩放"的决策依据。
 * @see XfExplicit_ApplyMassScaling()
 */
XfStatus XfExplicit_CriticalDt(void* ctx, const XfExplicitConfig* cfg,
                               double* dtCrit);

/**
 * @brief 施加质量缩放（**按上限反推，不越界**）。[STABLE]
 * @param[in]  ctx   求解上下文。
 * @param[in]  cfg   显式配置。
 * @param[in]  dtTarget 目标步长（SI s）。
 * @param[out] ratio  出参实际质量缩放比（0 = 无需缩放）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；缩放比超上限返回
 *         XF_BAD_PARAM 且**不施加缩放**（宁可算不动也不悄悄改物理）。
 * @note 缩放按**柔度最大的自由度**分配，最小化对波传播的扰动。
 * @warning 缩放比超上限时**必须失败而不是截断**：截断等于给出一个算得动但
 *          物理失真的结果，而用户从结果文件里看不出来。
 * @see XfExplicit_CriticalDt()
 */
XfStatus XfExplicit_ApplyMassScaling(void* ctx, const XfExplicitConfig* cfg,
                                     double dtTarget, double* ratio);

/**
 * @brief 推进一步显式（**中心差分**）。[STABLE]
 * @param[in]  ctx  求解上下文。
 * @param[in]  cfg  显式配置。
 * @param[in]  time 目标绝对时间（SI s）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；实际步长降到下限返回
 *         XF_BAD_PARAM 并在诊断中给出接触穿透信息（**此时不可继续**）。
 * @note **显式没有迭代**：一步就是一步。所谓"显式不收敛"在本层不存在，
 *       不收敛问题只在接触罚与材料返回映射里，以能量异常的形式出现。
 * @warning 中心差分含恒等式项，累积舍入会缓慢增长；长时间计算须定期重启动
 *          （检查点，`Runtime/Session.h`）而不是无限跑下去。
 * @see XfExplicit_AskStat()
 */
XfStatus XfExplicit_Step(void* ctx, const XfExplicitConfig* cfg, double time);

/**
 * @brief 取显式统计（**质量缩放与沙漏耗散必须进结果元数据**）。[STABLE]
 * @param[in]  ctx  求解上下文。
 * @param[out] stat 出参统计。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 stat；尚未推进返回
 *         XF_NOT_IMPLEMENTED（MILD）且不写 stat。
 * @note 沙漏耗散占内能比例超过 5% 时本层发诊断 WARNING：此时结果的物理意义
 *       已受影响而用户从应力分布看不出来。
 * @see XfExplicitStat
 */
XfStatus XfExplicit_AskStat(void* ctx, XfExplicitStat* stat);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                             失败状态码                                                                出参
 *   ------------------------------ -------------------------------------------------------------------- --------
 *   XfExplicit_Defaults            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfExplicit_CriticalDt          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_LINALG_SINGULAR 保持原值
 *   XfExplicit_ApplyMassScaling    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfExplicit_Step                XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfExplicit_AskStat             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   ------------------------------ -------------------------------------------------------------------- --------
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

#endif /* XF_SOLVER_ALGO_EXPLICIT_H */