/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   CoupledFault.h
 *  模块:   solver（L8 编排） / coupledfault（耦合子问题的故障带出契约）
 *  职责:   承载「耦合子问题回调的故障带出契约」：故障报告结构、故障带出的回调
 *          类型、带故障的耦合求解入口、报告只读入口
 *          （`docs/DEFECTS/D-10-dense-rulings.md` 裁定 79）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么要有本头**：旧回调返回整型 ⇒ **丢掉状态码的段信息**（状态码是
 *          「段 + 段内序号」的编码值）⇒ 父层只能靠硬编码白名单还原语义；而回
 *          调**不得自己写层内上下文的故障槽**（⚠ 裁定 129 订正：本入口**没有
 *          独立的「子问题上下文」通道**，父层把收到的 `ctx` **原样透传**给回
 *          调 ⇒ 回调**在结构上能够**写该槽 ⇒ 「不写槽」是**契约纪律**而非结构
 *          保证）⇒ 回调必须**新增失败表达位**。
 *
 *      **带出而非上报**：回调把故障**带出**（写进调用方给的报告结构），父层只
 *          **转发**（映成结构化故障写进层内上下文的故障槽）⇒ 故障类别由**生
 *          产方（子问题）**给，父层**不臆断**。
 *
 *      **数值失败不是状态码**：子问题不收敛是**合法的计算结果**
 *          （`Solver/Convergence.h`）⇒ 父层**返 XF_OK** 且写判定与故障 ⇒ 宿主
 *          用 `XfSolver_AskVerdict` 读判定与故障视图。
 *
 *      **白名单只认两个码**：数学段「算不动」与线代段「迭代未达容差」⇒ 其余
 *          任何码 ⇒ **内核失败路径**（返状态码、**不写槽**）⇒ **不猜**。
 *
 *      **失败后场不可信**：回调中途失败 ⇒ 场数组**半更新** ⇒ 整次耦合求解作
 *          废、重试时**整族重解** ⇒ **不引入半吊子回滚**。
 *
 *      **同线程**：回调在调用线程内同步完成 ⇒ 故障到达顺序确定 ⇒ 保住「同一
 *          输入逐位可复现」。
 *
 *      **旧路径非规范**：`Solver/Coupled.h` 的旧回调与旧入口**保留**（ABI 兼
 *          容）但**不再允许表达故障** ⇒ 过渡期唯一规范路径是本头。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/diag、core/entity、field/data、solver/convergence、
 *          solver/coupled、solver/fault
 *  导出:   XfCoupledFaultReport、XfCoupledBlockFn、XfCoupled_SolveFault、
 *          XfCoupled_AskFaultReport
 *  不变量: 报告结构首字段尺寸 == sizeof(报告)；报告全字段定长、零分配、无指针；
 *          回调只写报告、不写层内上下文；回调一旦被调用，失败后场数组不可信
 *  线程:   ctx-confined（层内上下文）；回调同线程同步完成
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 79 走乙：新头 + 新回调 + 新入口）
 *      2026-10-21  rev2  **冻结后缺陷订正**（D-10 裁定 129；**纯散文** ⇒ 接口/字段/枚
 *      2026-10-21  rev3  **冻结后缺陷订正**（D-10 裁定 130；**纯散文** ⇒ 接口/字段/枚
 *                        举/宏**一字未动** ⇒ ABI 条目逐字不动）：① **诚实写明本入口
 *                        「不消费」哪些 `cfg` 字段**（`subIter` / `relaxFactor` /
 *                        `convResid` / `overset` / `cosi` / `linalgOpts`）—— 门禁
 *                        `deadopts` 实测报出 **8 条 DO01**（这些字段「收了从不读」）
 *                        ⇒ ⚠ **不是豁免，是契约缺口**：旧入口 `XfCoupled_Solve` 至今
 *                        是桩 ⇒ 本入口是**唯一**耦合求解器 ⇒ 缺口已登记并派工
 *                        （队列 `COUPLED-ALGO-ITERATION`）⇒ 宿主**别设了却以为生效**
 *                        这件事必须写在契约里；② 报告的 `status` / `subProblemId`
 *                        是**给宿主读**的（经只读视图）⇒ 属**门禁覆盖盲区** ⇒ 同样
 *                        登记（非实现缺口）。
 *                        举/宏**一字未动** ⇒ ABI 条目逐字不动）：① **回调 `ctx` 的
 *                        语义订正**：原注称回调拿到的是「**子问题上下文**（**不是层内
 *                        上下文**）」⇒ 但本入口**没有独立的子问题上下文通道** ⇒
 *                        父层把收到的 `ctx` **原样透传**给回调（**与旧入口
 *                        `XfCoupled_Solve` 的旧回调同款**）⇒ 「回调**不能**写层内
 *                        上下文的故障槽」由**结构保证**降级为**契约纪律**（回调
 *                        **不得**写）⇒ **如实订正**（见文件头说明段与回调 `@note`）；
 *                        ② **`fieldNums` 的上限 64** 写入契约（父层求解路径**零
 *                        分配** ⇒ 暂存走栈上缓冲 ⇒ 超出返 `XF_BAD_PARAM`）—— 原来
 *                        只在实现里、契约里没写 ⇒ 调用方无从预知；③ **报告
 *                        「不可用」的范围写明**：`structSize` 不符 **或** 故障类别
 *                        缺失 ⇒ **一律 `XF_INVALID_DATA`**（原实现对后者返
 *                        `XF_BAD_PARAM` ⇒ 那是「**参数本身非法**」，指调用方自己
 *                        的参数 ⇒ 而这里是**回调交来的报告**无效 ⇒ 父层无过错）。
 *      2026-10-21  rev4  **冻结后缺陷订正**（D-10 裁定 131；**纯散文** ⇒ 接口/字段/枚
 *                        举/宏**一字未动** ⇒ ABI 条目逐字不动）：**写明 `ctx` 的要求**
 *                        ——本入口要求 `ctx` 是**分析层内上下文**（由公共入口
 *                        `XfSolver_AskCtx` 取得）⇒ 故障报告住在**族私有状态槽**
 *                        （`XF_FAMILY_COUPLED`）⇒ 随分析存活与释放 ⇒ 独立创建的 ctx
 *                        ⇒ 报告通道不可用 ⇒ 数值失败路径返 `XF_BAD_PARAM`
 *                        （**失败矩阵块的码集合不变**：`XF_BAD_PARAM` 已在该行里）
 *============================================================================*/
#ifndef XF_SOLVER_COUPLEDFAULT_H
#define XF_SOLVER_COUPLEDFAULT_H

#include "XF/Core/Status.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Entity.h"
#include "XF/Field/Field.h"
#include "XF/Solver/Convergence.h"
#include "XF/Solver/Coupled.h"
#include "XF/Solver/Fault.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 耦合子问题的故障报告（**回调填 · 父层转发**）。[STABLE]
 * @note **全字段定长、零分配、不含指针** ⇒ 诊断路径零分配、视图可跨线程只读。
 * @note `code` 与 `action` 是**生产方（子问题）在故障现场的自判值**：父层**只
 *       转发**、**不臆断**故障类别（与 `Solver/Convergence.h` 的 `action` 同
 *       口径 ⇒ 建议动作以 `XfSolver_NextAction` 的返回值为准）。
 * @note `status` 是**回调返回的确切码**（白名单码原样保留）⇒ 「码被翻译成故
 *       障类别」这一步**不丢信息**（冻结契约 `XfConvergeFault` 里**没有**状
 *       态码槽 ⇒ 确切码只能落在本报告里）。
 * @note `subProblemId` 是**本次报告来自哪个子问题**（D10：回调须能交出「是哪个
 *       子问题」）⇒ 故障槽（`XfConvergeFault`）里**没有**对应槽位 ⇒ 宿主只能经
 *       `XfCoupled_AskFaultReport` 读到它。
 * @see XfCoupled_SolveFault()
 */
typedef struct XfCoupledFaultReport {
    int32_t             structSize;   ///< **首字段，必须 == sizeof(XfCoupledFaultReport)**
    int32_t             subProblemId; ///< 子问题号（**本次报告来自哪个子问题**；父层告知 ⇒ 回调回填）**宿主读**（经只读视图）
    XfStatus            status;       ///< **回调返回的确切码**（白名单码原样；见文件头）**宿主读**（经只读视图）
    XfConvergeFaultCode code;         ///< 失败准则类别（**生产方给**；父层不臆断）
    XfConvergeAction    action;       ///< 建议动作（**生产方的现场自判值**）
    int32_t             iterNums;     ///< 末次尝试的迭代数
    int32_t             maxIterNums;  ///< 迭代上限（复述，便于报告自足）
    double              residRatio;   ///< 末次迭代的最大归一化残差
    double              residTolerance;///< 对应准则的容差（复述）
    char                actionHint[XF_DIAG_TEXT_MAX]; ///< 建议动作的文字补充
} XfCoupledFaultReport;

/**
 * @brief 子问题块求解回调（**带故障带出**）。[STABLE]
 * @param[in]  ctx          父层传入的上下文（回调期有效；⚠ 裁定 129 订正：本入口
 *                         **没有独立的「子问题上下文」通道** ⇒ 父层把
 *                         `XfCoupled_SolveFault` 收到的 `ctx` **原样透传**给回调
 *                         ⇒ **与旧入口 `XfCoupled_Solve` 的旧回调同款**）。
 * @param[in]  fields       输入场数组（长度 = 场数；各场为**只读**）。
 * @param[out] out          出参场（长度 = 场数；**不得**与 `fields` 指向同一数组（`fields` 是**只读**的 ⇒ 别名会让 const 承诺失效））。
 * @param[in]  subProblemId 本次是哪个子问题（父层告知；原样回填进报告）。
 * @param[out] report       故障报告出参（**回调带出故障的唯一途径**；可空）。
 * @return XF_OK（本次子问题已收敛）；数值失败返回 XF_MATH_NO_CONVERGE（数学
 *         段「算不动」）或 XF_LINALG_NO_CONVERGE（线代段「迭代未达容差」）；**白名
 *         单外的码原样带出**（父层会**原样透传**，不翻译、不改写）。
 * @note **白名单只有这两个码**：其余任何码 ⇒ 父层走**内核失败路径**（返状态
 *       码、**不写槽**）⇒ **不猜**。
 * @note 回调**同步**（在父层入口的调用栈内完成并返回）且**同线程** ⇒ 故障到
 *       达顺序确定 ⇒ 保住「同一输入逐位可复现」。
 * @note 回调**不得写层内上下文的故障槽**（⚠ 裁定 129 订正：父层**原样透传**层内
 *       上下文 ⇒ 回调**在结构上能够**写该槽 ⇒ 故这条是**契约纪律**）⇒ 故障
 *       **带出**在 `report` 里 ⇒ 父层只做转发。
 * @note **与旧入口 `XfCoupled_Solve` 的旧回调不同**（旧的 `XfBlockSolveFn` 允许出参
 *       与输入同一数组、就地更新）⇒ 新路径**不得别名** ⇒ 调用方须备两份缓冲
 *       （**迁移注意**）。
 * @note 回调**必须无分配、无异常**，且不得跨调用保存 `out` 与 `report` 的指针。
 * @warning 回调中途失败 ⇒ 场数组保持**半更新状态** ⇒ **失败后 `fields` 不可信**
 *          ⇒ 调用方须**整族重解**（**不引入半吊子回滚**）。
 * @see XfCoupled_SolveFault()
 */
typedef XfStatus (*XfCoupledBlockFn)(void* ctx, const XfField* fields,
                                      XfField* out, int32_t subProblemId,
                                      XfCoupledFaultReport* report);

/**
 * @brief 求解一个耦合增量（**带故障带出**）。**[STABLE]**
 * @param[in]     ctx   层内上下文（**首字段是 XfFaultCtx**；父层据此写故障槽）。
 *         ⚠ **裁定 131 订正**：本入口要求 `ctx` 是**分析层内上下文**（由公共入口
 *         `XfSolver_AskCtx` 取得）⇒ 故障报告存放在**族私有状态槽**
 *         （`XF_FAMILY_COUPLED`）⇒ **随分析存活与释放** ⇒ 若 `ctx` 是独立创建的
 *         （非分析层内嵌）⇒ **报告通道不可用** ⇒ 数值失败路径返回 `XF_BAD_PARAM`
 *         （**不是**覆盖任何既有状态）。
 * @param[in]     cfg   耦合配置（structSize 须等于 sizeof(XfCoupledConfig)；⚠
 *         **裁定 130 订正**：本入口**只消费** `structSize` 与 `fieldNums`；
 *         **算法参数**（`subIter` / `relaxFactor` / `convResid`）与**其它子域**
 *         （`overset` / `cosi` / `linalgOpts`）**本入口当前不消费** ⇒ ⚠ **别设了
 *         却以为生效** ⇒ 该缺口已登记（队列 `COUPLED-ALGO-ITERATION`）⇒ **消零**：
 *         该批次落地后本句改写为「本入口消费哪些字段」的准确清单）。
 * @param[in]     solve 子问题求解回调（每个子问题调用一次；**同步、同线程**）。
 * @param[in,out] fields 场数组（长度 = `cfg->fieldNums`；**上限 64** ⇒ 超出返回
 *         XF_BAD_PARAM**（父层求解路径**零分配** ⇒ 暂存走栈上缓冲）；就地更新）。
 * @return XF_OK（本次耦合求解完成；**数值失败时也是 XF_OK**：此时判定与故障
 *         已写入 `ctx`）；参数非法返回 XF_BAD_PARAM；**回调返回白名单外的码 ⇒
 *         原样透传该码**（父层不翻译、不改写、不写槽）；回调返回白名单码但**报
 *         告不可用**（`structSize` 不符等）返回 XF_INVALID_DATA。
 * @note **数值失败返 XF_OK 而不返失败码**：子问题不收敛是**合法的计算结果**
 *       （`Solver/Convergence.h`）⇒ 父层写判定与结构化故障 ⇒ 宿主**必须**读
 *       判定，**不得**只看返回码。
 * @note **白名单只认两个码**：XF_MATH_NO_CONVERGE（数学段「算不动」）与
 *       XF_LINALG_NO_CONVERGE（线代段「迭代未达容差」）⇒ 其余任何码 ⇒ **内
 *       核失败路径**（返状态码、**不写槽**）⇒ **不猜**。
 * @note **父层只转发**：故障类别与建议动作由**生产方（子问题）**给 ⇒ 父层
 *       **不臆断**；父层写入的判定值固定为 `XF_STEP_CUTBACK`（本增量作废、等
 *       待重试）⇒ 建议动作以 `XfSolver_NextAction` 的返回值为准。
 * @warning **失败后 `fields` 不可信**：回调一旦被调用且本次求解失败 ⇒ 场数组
 *          可能**半更新** ⇒ 调用方须**整族重解**（**不引入半吊子回滚**）；若
 *          本入口在调用回调**之前**失败（参数非法）⇒ 场数组未被触碰。
 * @warning 本入口与旧入口 `XfCoupled_Solve` **并列**：旧入口**保留**（ABI 兼
 *          容）但**非规范**（不再允许表达故障）。
 * @see XfCoupledBlockFn
 * @see XfCoupled_AskFaultReport()
 */
XfStatus XfCoupled_SolveFault(void* ctx, const XfCoupledConfig* cfg,
                               XfCoupledBlockFn solve, XfField* fields);

/**
 * @brief 取最近一次**数值失败**时父层转发的回调报告（**只读视图**）。[STABLE]
 * @param[in]  ctx 层内上下文（**首字段是 XfFaultCtx**）。
 * @param[out] out  出参报告（**只读视图**，零拷贝；首字段由本入口写入）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；本上下文尚无回调报告返回
 *         XF_NOT_IMPLEMENTED（MILD，**不是**失败）且不写 out。
 * @note 报告里的 `status` 是**回调返回的确切码**（白名单码原样）⇒ 「码被翻
 *       译成故障类别」这一步**不丢信息**；`subProblemId` 是**本次报告来自哪
 *       个子问题**（故障槽里没有这个槽位 ⇒ 只能从这里读）。
 * @warning 视图随上下文失效，调用方须在销毁前拷走需要长期保存的部分。
 * @see XfCoupled_SolveFault()
 */
XfStatus XfCoupled_AskFaultReport(void* ctx, XfCoupledFaultReport* out);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 79 · D8）
 *
 *   入口                       失败状态码                             出参
 *   ------------------------ --------------------------------- -------------------
   XfCoupled_SolveFault       XF_BAD_PARAM / XF_INVALID_DATA    可能半更新（不可信）
   XfCoupled_AskFaultReport   XF_BAD_PARAM / XF_NOT_IMPLEMENTED 保持原值
 *   ------------------------ --------------------------------- -------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 一切失败**保持出参原值**（`00 篇 §1.3`）：失败即「没有这个结果」，
 *     写零值与「结果为空」不可区分，调用方无从分辨；**但 `XfCoupled_SolveFault` 的
 *     `fields` 除外**：它就地更新，回调中途失败 ⇒ 可能**半更新**（不可信 ⇒ 须整族
 *     重解，见 @warning）；
 *   · 本表码列 = **父层自己产生**的码；回调返回的**白名单外码原样透传**（子问题
 *     自己的码，父层不翻译）⇒ 不逐个列举。
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上「算不出来」（不收敛）**不是状态码**：走步进判定 + 结构化故障
 *     （`Solver/Convergence.h`），本表的码一律表达「内核没把活干完」。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_COUPLEDFAULT_H */
