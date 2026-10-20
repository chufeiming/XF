/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   LayerCtx.h
 *  模块:   solver（L8 编排） / layerctx（层内上下文公共类型与借用入口）
 *  职责:   承载「层内上下文（layer-internal context）」的公共契约：唯一的层内
 *          上下文类型 XfSolverCtx、层内上下文的初始化、按分析的借用入口
 *          （`docs/DEFECTS/D-10-dense-rulings.md` 裁定 60）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头存在的理由**：L8 九个求解族（Fatigue / Fluid / Coupled / Explicit /
 *      Heat / Transient / Spectral / Nonlinear / Optimization）的公共入口第一参
 *      数都是 `void* ctx`（族头注写「层内上下文 ctx-confined」），但全仓 21 个
 *      Create/Init 入口**无一**产出层内上下文 ⇒ 宿主拿不到合法 ctx ⇒ 九族在
 *      **接口层面即不可用**。裁定 60 采纳「乙的契约底座 + 丙的归属模型」：本头给出
 *      **唯一**的层内上下文类型与**借用**入口，九族入口签名**一字不改**。
 *
 *      **「层内上下文（layer-internal context）」的定义**：L8 族入口首参数所指
 *      的那个对象 —— 承载**该次求解的驱动状态**（故障槽 + 族私有状态的挂载点），
 *      由**分析持有**、随分析存活、**只经借用**取用。它**不是**句柄、**不是**
 *      求解后端、**不是**求值上下文。
 *
 *      **三个「Solver/Ctx」互不相干**（防混用）：`XfSolverCtx`（本头，层内上下文）
 *      **≠** `Core/Entity.h` 的 `XfSolver`（**求解后端句柄**）**≠**
 *      `Material/MaterialModel.h` 的 `XfMatlCtx`（**求值上下文**：每次求值传一份）。
 *
 *      **术语歧义的处置**：`ctx-confined` 在仓内**双义** —— 语义 A =「句柄的使用受限于某上下文/线程」
 *      （`Solver/Analysis.h` 的线程字段），语义 B =「层内上下文这个对象」（九族头注）。**本头取义 B**。
 *      **点名排除**另外两种同名不同物的 ctx：`Solver/Coupled.h` 的 `XfBlockSolveFn` **回调期** ctx、
 *      `Core/Mem.h` 的宿主分配器 ctx（分配期有效）—— 二者**都不是**层内上下文。
 *
 *      **实体句柄纪律的唯一例外**：`Core/Entity.h` 规定「实体句柄一律不透明」，本结构体是**唯一**
 *      **公开布局者** —— 理由：「首字段 = `XfFaultCtx`」必须**公共面可验证**（`Solver/Fault.h` 的
 *      首字段约定此前悬空）⇒ 公开布局是「可验证」的必要代价 ⇒ **显式登记例外**，不默默破例。
 *
 *      **「structSize 首字段」惯例的显式例外**：本结构体把首字段让给 `XfFaultCtx`
 *      （「首字段必须是故障槽」是硬约定）⇒ 本结构体自己的 `structSize` 字段紧随
 *      故障槽之后，值为 `sizeof(XfSolverCtx)`。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/entity、solver/fault（冻结契约，只引用不改）
 *  导出:   XfSolverCtx、XfSolverCtx_Init、XfSolver_AskCtx
 *  不变量: fault 为首个数据成员（偏移 0）；structSize == sizeof(XfSolverCtx)；
 *          同一分析两次借用返回同一 ctx；借用视图随分析销毁失效
 *  线程:   ctx-confined（**取义 B**：层内上下文这个对象；一分析一 ctx）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 60：层内上下文的公共来源）
 *============================================================================*/
#ifndef XF_SOLVER_LAYERCTX_H
#define XF_SOLVER_LAYERCTX_H

#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"
#include "XF/Solver/Fault.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 层内上下文（**layer-internal context**：L8 族入口首参数所指的对象）
/// ⚠ **首个数据成员是 `XfFaultCtx`**（硬约定，不是巧合）：`Solver/Fault.h` 的取槽
///   方式把入参**直接当作故障槽**读 ⇒ 故障槽必须位于偏移 0 ⇒ 九族入口把
///   `void* ctx` 交给 `XfSolver_ReportVerdict` 时，写的正是本上下文的故障槽。
/// ⚠ **本结构体是「实体句柄一律不透明」纪律的唯一例外**（见文件头说明）。
/// ⚠ **宿主不得解引用 `familyState`**：它是内核私有族状态表的挂载点，布局由
///   `src/Solver/` 下的层内私有头定义（尚未落地）⇒ 公共面只承诺「为空或非空」。
typedef struct XfSolverCtx {
    XfFaultCtx fault;        ///< **首个数据成员（偏移 0）**：故障槽（定长内嵌）
    int32_t     structSize;  ///< 本上下文的尺寸（== sizeof(XfSolverCtx)；**不占首字段**）
    void*       familyState; ///< 内核私有族状态表的挂载点（**宿主不得解引用**）
} XfSolverCtx;

/**
 * @brief 初始化层内上下文（**零分配**）。[STABLE]
 * @param[out] ctx 层内上下文（写入本上下文的尺寸、清空族状态挂载点、初始化故障槽）。
 * @return XF_OK；ctx 为 NULL 返回 XF_BAD_PARAM。
 * @note 本入口**不分配内存**：层内上下文是定长内嵌的 ⇒ 借用与诊断路径零分配。
 * @see XfSolver_AskCtx()
 */
XfStatus XfSolverCtx_Init(XfSolverCtx* ctx);

/**
 * @brief 借用本分析的层内上下文（**借用视图**，随分析销毁失效）。[STABLE]
 * @param[in]  ana 分析句柄。
 * @param[out] ctx  出参层内上下文（**借用视图**：不转移所有权、不可单独释放）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；惰性创建失败返回 XF_OOM。
 * @note **生命周期**：视图随 `XfAnalysis_Destroy` 失效 ⇒ 调用方须在销毁前把
 *       需要长期保存的内容**拷走**（视图本身不拥有内存）。
 * @note **惰性创建**：首次借用时创建本分析的层内上下文 ⇒ 该路径可能返回
 *       `XF_OOM`（**FATAL** 级，`Core/Status.h` 登记）⇒ 调用方须**丢弃该分析
 *       重建**，不得对同一分析重试。
 * @note **尚未启用族**：本入口**不**要求宿主先声明要用哪个族 ⇒ 未启用任何族时
 *       同样返回 XF_OK，族私有状态表的挂载点保持为空（**空壳上下文**：只有故障槽
 *       是就绪的）。
 * @warning 借用视图**不得跨分析使用**：一分析一 ctx（`XfSolver_AskFault` 的只读
 *          转发以「每分析唯一 ctx」为前提）。
 * @see XfSolverCtx_Init()
 */
XfStatus XfSolver_AskCtx(XfAnalysis* ana, XfSolverCtx** ctx);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                  失败状态码                  出参
 *   -------------------- --------------------------- --------------------
 *   XfSolverCtx_Init      XF_BAD_PARAM                 保持原值
 *   XfSolver_AskCtx       XF_BAD_PARAM / XF_OOM        保持原值
 *   -------------------- --------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 一切失败**保持出参原值**（`00 篇 §1.3`）：失败即「没有这个结果」，
 *     写零值与「结果为空」不可区分，调用方无从分辨；
 *   · `XF_OOM` 是**失败码**（**FATAL** 级，`Core/Status.h` 登记）：惰性创建失败
 *     ⇒ 该分析的层内上下文不可用 ⇒ 调用方须**丢弃该分析重建**，不得重试；
 *   · 数值上「算不出来」（不收敛）**不是状态码**：走步进判定 + 结构化故障
 *     （`Solver/Fault.h`、`Solver/Convergence.h`），本表的码一律表达
 *     「内核没把活干完」。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_LAYERCTX_H */
