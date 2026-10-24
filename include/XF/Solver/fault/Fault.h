/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Fault.h
 *  模块:   solver（L8 编排） / fault（ctx 级收敛故障通道与判定约定）
 *  职责:   承载「ctx 级 fault 通道 + 强制 verdict 出参」的公共契约：
 *          层内上下文的故障槽、步进判定上报、按 ctx 的故障与判定查询
 *          （`docs/DEFECTS/D-10-dense-rulings.md` 裁定 164）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **数值失败与状态码严格分离**（`Core/Status.h` 头注）：迭代不收敛是
 *      **合法的计算结果**，不是内核失败 ⇒ 它不进状态码，而走「步进判定
 *      （verdict）+ 结构化故障（fault）」这一对出参。
 *
 *      **为什么要有本头（裁定 164 的落点）**：`Solver/Convergence.h` 的唯一
 *      故障出口按 Analysis 句柄取，而 L8 三层（Fatigue / Fluid / Coupled）
 *      的入口形态是「层内上下文 + 配置」⇒ 宿主直接调层入口时**拿不到
 *      Analysis 句柄** ⇒ 故障无处可写（出口级缺陷）。本头把通道下沉到
 *      **ctx**：层内上下文的**首字段**是故障槽，不收敛时把结构化故障写
 *      进去，调用方按同一个 ctx 读回。
 *
 *      **冻结结构体一律不改**（裁定 164④）：`XfConvergeFault` 与
 *      `XfSolverOpts` 都不动；本头**引用**前者（不复制其定义），公共面的
 *      新增一律落在这一个新头上（ADR-0016 的成例：`Linalg/Dense.h`）。
 *
 *      **禁伪成功是硬约束**（裁定 164⑤）：不收敛 ⇒ 上报入口返回 XF_OK
 *      **且**判定非空（判定值不等于「已收敛」**或**故障类别不等于「无」）；
 *      **写不出故障的路径必须返回 XF_BAD_PARAM，绝不降级成 XF_OK**。
 *      没有故障可写却报成功，就是把「没算完」伪装成「算完了」。
 *
 *      **判定与故障缺一不可**：判定说「这一步怎么了」，故障说「为什么、
 *      差在哪、该怎么办」。两者都缺 ⇒ 调用方无从区分「没算完」与「算完
 *      了」⇒ 通道即失效 ⇒ 这是本头存在的全部理由。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、solver/convergence（冻结契约，只引用不改）
 *  导出:   XfFaultCtx、XfFaultVerdict、XfFaultCtx_Init、XfSolver_ReportVerdict、
 *          XfSolver_AskFaultCtx、XfSolver_AskVerdict
 *  不变量: 故障槽全字段定长、零分配；判定与故障同源同刻写入；
 *          写不出故障的上报路径恒返 XF_BAD_PARAM（不降级 XF_OK）
 *  线程:   ctx-confined（故障槽随层内上下文存活，全程只读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 164：ctx 级 fault 通道 + 强制 verdict）
 *      2026-10-20  rev2  **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；
 *                        纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **表头标签行**：表头的「失败状态码」「出参」两个标签原分
 *                           别在第 28 / 57 列，而分隔线第二 / 第三组起点在第 29 / 63 列、
 *                           数据行首码列 / 出参列在第 30 / 64 列 ⇒ 两个标签各右移到第
 *                           30 / 64 列、分隔线两组起点各右移 1 列 ⇒ 四者齐平（表宽不变）；
 *                        ② **码集合与码文本一字未改**（本块 `133–138`）。
 *============================================================================*/
#ifndef XF_SOLVER_FAULT_FAULT_H
#define XF_SOLVER_FAULT_FAULT_H

#include "XF/Core/Status.h"
#include "XF/Solver/core/Convergence.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 故障槽（**层内上下文的首字段**：硬约定，不是巧合）
typedef struct XfFaultCtx {
    int32_t       structSize;  ///< **首字段，必须 == sizeof(XfFaultCtx)**
    int32_t       hasVerdict;  ///< 1 = 已给出一次步进判定
    int32_t       outcome;     ///< XfStepOutcome 取值（最近一次判定）
    int32_t       hasFault;    ///< 1 = 故障槽有效
    XfConvergeFault fault;     ///< 故障槽（定长内嵌；引用冻结契约，不改其定义）
} XfFaultCtx;

/// 步进判定快照（**判定 + 故障视图**成对解读）
typedef struct XfFaultVerdict {
    int32_t  structSize;         ///< **首字段，由本入口写入（== sizeof(XfFaultVerdict)）**
    int32_t  outcome;            ///< XfStepOutcome 取值
    int32_t  hasVerdict;         ///< 1 = 本判定有效（已检查）
    int32_t  hasFault;           ///< 1 = 故障有效（等价于 fault 非空）
    const XfConvergeFault* fault;///< 只读故障视图（可空：已检查且无故障）
} XfFaultVerdict;

/**
 * @brief 初始化故障槽（层内上下文的**首字段**）。[STABLE]
 * @param[out] ctx 故障槽（写入槽尺寸，其余字段清零）。
 * @return XF_OK；ctx 为 NULL 返回 XF_BAD_PARAM。
 * @note 本入口**不分配内存**：故障槽是定长内嵌的 ⇒ 诊断路径零分配。
 * @see XfSolver_ReportVerdict()
 */
XfStatus XfFaultCtx_Init(XfFaultCtx* ctx);

/**
 * @brief 上报一次步进判定（不收敛时连同结构化故障一并写入）。**[INTERNAL]**
 * @param[in] ctx     层内上下文（**首字段必须是 XfFaultCtx**）。
 * @param[in] outcome 步进判定（`XfStepOutcome` 取值）。
 * @param[in] fault   结构化故障（判定非「已收敛」时**必填**；判定为「已收敛」时必须为空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 判定非「已收敛」而故障缺失、故障无判别类别（类别为「无」）或故障
 *       尺寸不符时，**一律返回 XF_BAD_PARAM**：写不出故障就绝不能报成功
 *       （裁定 164⑤）。判定为「已收敛」时故障必须为空（两者并存自相矛盾）。
 * @warning 本入口是**层内**专用（[INTERNAL]）：调用方是求解层，不是宿主。
 * @see XfSolver_AskVerdict()
 */
XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault);

/**
 * @brief 取最近一次结构化故障（**按 ctx**，只读视图）。[STABLE]
 * @param[in]  ctx   层内上下文（**首字段必须是 XfFaultCtx**）。
 * @param[out] fault 出参故障视图（只读、零拷贝；恒非空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；本上下文尚无故障返回
 *         XF_NOT_IMPLEMENTED（MILD，**不是**失败）且不写 fault。
 * @note 与按 Analysis 句柄取的那一个入口是同一契约的两种取法：本入口是
 *       ctx 级的那一半，供 Analysis 侧转发与层内直调共用。
 * @warning 视图随上下文失效，调用方须在销毁前拷走需要长期保存的部分。
 * @see XfSolver_AskVerdict()
 */
XfStatus XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault);

/**
 * @brief 取最近一次步进判定（**强制 verdict 出参**）。[STABLE]
 * @param[in]  ctx     层内上下文（**首字段必须是 XfFaultCtx**）。
 * @param[out] verdict 出参判定（判定值 + 故障视图）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；本上下文尚无判定返回
 *         XF_NOT_IMPLEMENTED（MILD）且不写 verdict。
 * @note **判定与故障必须成对解读**：判定非「已收敛」时故障视图必非空，
 *       且故障类别必不等于「无」⇒ 这就是「不收敛 ⇒ XF_OK 且判定非空」
 *       在公共面上的落地形态。
 * @see XfSolver_ReportVerdict()
 */
XfStatus XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 164）
 *
 *   入口                       失败状态码                             出参
 *   ------------------------ --------------------------------- -------------------
 *   XfFaultCtx_Init          XF_BAD_PARAM                      保持原值
 *   XfSolver_ReportVerdict   XF_BAD_PARAM                      保持原值
 *   XfSolver_AskFaultCtx     XF_BAD_PARAM / XF_NOT_IMPLEMENTED 保持原值
 *   XfSolver_AskVerdict      XF_BAD_PARAM / XF_NOT_IMPLEMENTED 保持原值
 *   ------------------------ --------------------------------- -------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 一切失败**保持出参原值**（`00 篇 §1.3`）：失败即「没有这个结果」，
 *     写零值与「结果为空」不可区分，调用方无从分辨；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上「算不出来」（不收敛）**不是状态码**：走步进判定 + 结构化故障
 *     （`Solver/Convergence.h`），本表的码一律表达「内核没把活干完」。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_FAULT_FAULT_H */
