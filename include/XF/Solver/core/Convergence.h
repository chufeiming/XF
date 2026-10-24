/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Convergence.h
 *  模块:   solver（L8 编排） / converge（不收敛的结构化诊断）
 *  职责:   步进结果枚举、失败准则类别、主导自由度、接触失败模式、建议动作
 *          （`txt/XF/09_非线性与线性求解设计.md §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **不收敛是合法的计算结果，不是内核失败**。本头存在的全部理由是把
 *      这句话变成可编码的契约：`XfStepOutcome`（步进结果）+ `XfConvergeFault`
 *      （结构化诊断）承载"没算完"，`XfStatus` 只承载"内核没把活干完"。
 *      两者正交：用户改参数即可解决的失败若塞进状态码，调用方就只能一律当
 *      致命错误处理。
 *
 *      **为什么必须结构化到自由度级**：不收敛的绝大多数案例其残差超标是
 *      **局部**的——一个漏约束的节点、一对摩擦接触的边缘、一个畸变壳单元。
 *      只报"第 7 增量 12 次迭代力残差 8.3e-3 未达 5e-3"，用户仍要自己在几十
 *      万自由度里找。XF 直接交出按归一化残差排序的前 N 个。
 *
 *      **主导自由度上限取 8 不是随便定的**：超过 8 个几乎必然是"全局模型问题"
 *      而不是"局部建模错误"——这个判断本身就有信息量，写进契约里才能让调用方
 *      对"9 个"与"3 个"作出不同反应。
 *
 *      **建议动作必须枚举化**：批处理、优化内层、交互宿主都要能对建议动作做
 *      分支。自由文本只能给人看，枚举能给程序用；文字补充放在定长缓冲里。
 *
 *      **规则表是表驱动而非 if-else 链**：规则表可被测试穷举，if-else 链不能。
 *      规则表见 `09 篇 §7.4`（rev2 · 共 20 条 · 规则 1–20 · 按序求值命中即
 *      返回）；本头**只引用不复制**表内容（复制即两份事实源，必然漂移）。
 *
 *      **建议动作的权威来源只有一个**：规则表的权威建议是 `XfSolver_NextAction`
 *      的**返回值**（`XfSolver_FaultText` 打印的建议亦为规则表结果）；
 *      `XfConvergeFault::action` 是**生产方（层/求解器）在故障现场的自判值**，
 *      **不承诺**等于规则表结果 ⇒ **调用方以 `XfSolver_NextAction` 为准**。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/diag、field/data
 *  导出:   XfStepOutcome、XfConvergeFaultCode、XfContactFaultMode、
 *          XfConvergeAction、XfDominantDof、XfConvergeFault、XfSolver_AskFault、
 *          XfSolver_NextAction、XfSolver_FaultText
 *  不变量: dominantDofNums ≤ XF_CONV_MAX_DOF 且按 residRatio 降序；
 *          故障对象全字段定长、**不含指针所有权**（诊断零分配）
 *  线程:   immutable（故障对象随分析存活，全程只读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排与故障契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `203–207`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev3  **当前契约散文的码名全名化**（D-10 裁定 173 边界制度 ③；
 *                        纯注释 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① `XfSolver_AskFault` 的 `@warning`（本头 `166–167` 行）里
 *                           「本入口返回 `NOT_IMPLEMENTED` 是正常的」一句用的是**裸短码**
 *                           ⇒ 改为登记表全名 `XF_NOT_IMPLEMENTED`（逐字查
 *                           `Core/Status.h` 登记表取唯一全名，**未机械加前缀**）；
 *                        ② 本块**表内几何本就齐平**（码列第 24 列 / 出参列第 72 列）⇒ 未动。
 *      2026-10-20  rev4  **契约补正（`CONVERGENCE-HDR-CONTRACT` 批次）：G9 口径 α · G11 · G12 ·
 *                        规则表条数同步到 rev2**（纯注释 ⇒ 接口/字段/枚举成员/宏**一字未动** ⇒
 *                        ABI 快照零漂移）：
 *                        ① **G9（口径 α · 裁定 176 已定案）**：`XfConvergeFault::action` 由**生产方
 *                           （层/求解器）写**，是生产方在故障发生现场的**自判值**，**不承诺**等于规则表
 *                           结果 ⇒ **规则表的权威建议是 `XfSolver_NextAction` 的返回值**（`XfSolver_FaultText`
 *                           打印的建议亦为规则表结果）⇒ **调用方以 `XfSolver_NextAction` 为准**；口径落在
 *                           文件头说明段、`XfConvergeFault` 结构体说明、字段尾注与 `XfSolver_NextAction`
 *                           的 `@note` 四处。
 *                        ② **G11（NONE 的出参语义）**：`XfSolver_NextAction` 在 `code == XF_CONV_F_NONE`
 *                           时返回 `XF_OK` 且**不写** `*action`（出参保持原值 ⇒ 可与「建议 `XF_ACT_NONE`」
 *                           分辨），只把 `hint` 写成「无故障：本次步进无不收敛诊断」；`XfSolver_FaultText`
 *                           在同一情形返回**非空**说明文本。
 *                        ③ **G12（`hint` 的容量口径）**：`hint` 出参**签名不带容量** ⇒ 调用方须自备
 *                           **≥ `XF_DIAG_TEXT_MAX`（96）字节**的缓冲；实现按 `XF_DIAG_TEXT_MAX` 封顶
 *                           （至多 95 字符 + NUL 收尾）⇒ **绝不越界写**；`hint` 传 NULL 则不写。
 *                        ④ **规则表条数同步**：文件头说明段与 `XfSolver_NextAction` 的 `@note` 改为
 *                           **rev2 · 共 20 条 · 规则 1–20 · 按序求值命中即返回**（措辞与 `09 篇 §7.4`
 *                           一致 ⇒ 设计事实源唯一，公共头只引用不复制表内容）。
 *                        ⚠ **G8 已由负责人裁定并落地（D-10 裁定 69 · 路线甲）**：失败矩阵块中
 *                           `XfSolver_FaultText` 那一行的**码列已清空**（该入口返回 `int32_t`
 *                           字符数，**表达不了状态码** ⇒ 该行无可达状态码）⇒ 配套在
 *                           `@return` 与共同纪律段写明「**返回 0 = 未写入**」的唯一失败信号
 *                           （正常路径恒 ≥1）⇒ 「0 误读成功」的观感风险**已消除**。
 *                           ⚠ **仍登记未完项**：需真状态码通道的调用方仍无入口 ⇒ 立
 *                           `GATE-FAULT-TEXT-STATUS`（新增并列入口 `XfSolver_FaultTextStatus`，
 *                           **纯新增**，走独立批次）。
 *============================================================================*/
#ifndef XF_SOLVER_CORE_CONVERGENCE_H
#define XF_SOLVER_CORE_CONVERGENCE_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Diag.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 主导自由度的最大报告条数（>8 即"全局问题"，见文件头第三段）
#define XF_CONV_MAX_DOF 8

/// 步进结果（**这是步的合法结局，不是错误码**）
typedef enum XfStepOutcome : int {
    XF_STEP_CONTINUE        = 0,  ///< 继续下一增量（正常路径）
    XF_STEP_CONVERGED       = 1,  ///< 本增量已收敛并提交
    XF_STEP_CUTBACK         = 2,  ///< 本增量被切割等待重试（**不是失败**）
    XF_STEP_POSTFAILURE     = 3,  ///< 进入失效后弧长段
    XF_STEP_TERM_MAXCUTBACK = 4,  ///< 切割次数耗尽 → 步**合法终止**
    XF_STEP_TERM_TOLERANCE  = 5,  ///< 达工程终止判据（力位移曲线平台）
    XF_STEP_TERM_MININC     = 6,  ///< 增量已降到下限 → 合法终止
    XF_STEP_TERM_NOSOLUTION = 7   ///< 未达目标（宿主中断）→ 合法终止
} XfStepOutcome;

/// 不收敛的失败准则类别（**枚举只追加，不改值**）
typedef enum XfConvergeFaultCode : int {
    XF_CONV_F_NONE              = 0,  ///< 无（调用方不填）
    XF_CONV_F_FORCE_RESIDUAL    = 1,  ///< 力残差类未达标
    XF_CONV_F_DISP_CORRECTION   = 2,  ///< 位移修正类未达标
    XF_CONV_F_ENERGY            = 3,  ///< 能量类未达标
    XF_CONV_F_CONTACT_STATE     = 4,  ///< 接触状态变化超限
    XF_CONV_F_CONTACT_CHURN     = 5,  ///< 接触面反复开合（**专用类别**）
    XF_CONV_F_SLIP              = 6,  ///< 摩擦滑移不收敛（切向残差主导）
    XF_CONV_F_TANGENT_SINGULAR  = 7,  ///< 切线近奇异（漏约束/薄壁/软化）
    XF_CONV_F_LINE_SEARCH       = 8,  ///< 线搜索失败（所有步长均不满足 Armijo）
    XF_CONV_F_ARCLEN            = 9,  ///< 弧长法约束交叉点求解失败
    XF_CONV_F_SNAPBACK          = 10, ///< 检测到 snap-back（控制量反向）
    XF_CONV_F_NEGATIVE_JACOBIAN = 11, ///< 单元雅可比非正（畸变/翻折）
    XF_CONV_F_PLASTIC_REMAP     = 12, ///< 本构返回映射失败（材料层上溯）
    XF_CONV_F_ITER_LIMIT        = 13, ///< 迭代耗尽（无单一准则突出超标）
    XF_CONV_F_DISPLACEMENT_CTRL = 14  ///< 位移控制自由度切线刚度非正
} XfConvergeFaultCode;

/// 接触失败模式（**处置方式与准则类别正交**：同一准则可由不同模式引起）
typedef enum XfContactFaultMode : int {
    XF_CMODE_NONE              = 0,  ///< 与接触无关
    XF_CMODE_OPEN_CLOSE        = 1,  ///< 开闭反复切换（churn）
    XF_CMODE_SLIP              = 2,  ///< 滑移方向反复（摩擦锥边缘）
    XF_CMODE_TIE_OVERCONSTRAIN = 3,  ///< 绑定过约束（面-面 tie 面积归零/穿透）
    XF_CMODE_PENETRATION       = 4,  ///< 穿透超限（罚刚度不足）
    XF_CMODE_NO_TRANSFER       = 5   ///< 无接触力传递（刚体分离，罚过软）
} XfContactFaultMode;

/// 建议动作（**枚举而非自由文本**：调用方可据此自动化）
typedef enum XfConvergeAction : int {
    XF_ACT_NONE               = 0,  ///< 无建议
    XF_ACT_REDUCE_STEP        = 1,  ///< 减小该步的初始增量
    XF_ACT_REDUCE_TOLERANCE   = 2,  ///< 放宽某类容差（建议值见文字补充）
    XF_ACT_ENABLE_LINE_SEARCH = 3,  ///< 开启线搜索
    XF_ACT_SWITCH_LINALG      = 4,  ///< 换线性求解器族（直解↔迭代）
    XF_ACT_RELAX_CONTACT      = 5,  ///< 调整罚刚度/接触搜索/摩擦正则
    XF_ACT_USE_DISP_CONTROL   = 6,  ///< 改用位移控制
    XF_ACT_USE_ARCLEN         = 7,  ///< 改用弧长法
    XF_ACT_REVIEW_CONSTRAINT  = 8,  ///< 检查约束/MPC/接触对定义
    XF_ACT_REVIEW_MATERIAL    = 9,  ///< 检查材料曲线（单调性/软化段）
    XF_ACT_REVIEW_MESH        = 10, ///< 检查网格（畸变/加密热点）
    XF_ACT_REVIEW_LOADING     = 11, ///< 检查载荷施加方式（集中力尖峰）
    XF_ACT_FIX_MODEL          = 12  ///< 模型非法必须改（不可用参数绕过）
} XfConvergeAction;

/// 主导自由度（**定位而非统计**：告诉用户"改哪里"）
typedef struct XfDominantDof {
    int64_t dofId;     ///< 自由度号
    int32_t domain;    ///< 所属域号（**跨域分布是判据，见 `XfSolver_NextAction`）
    int32_t comp;      ///< 分量号（0..components−1）
    int32_t elemId;    ///< 关联单元号（-1 = 纯节点自由度）
    int32_t gpId;      ///< 关联积分点号（-1 = 非积分点）
} XfDominantDof;

/// 结构化不收敛故障（**全字段定长，零分配**）
///
/// ③ `action` 的口径（**生产方写 · 非规则表结果**）：该字段**由生产方（层/求解器）
///    写**，是生产方在故障发生现场的**自判值**，**不承诺**等于规则表
///    （`09 篇 §7.4`）的结果；**规则表的权威建议是 `XfSolver_NextAction` 的
///    返回值**（`XfSolver_FaultText` 打印的建议亦为规则表结果）⇒ **调用方应以
///    `XfSolver_NextAction` 为准**。
typedef struct XfConvergeFault {
    int32_t             structSize;   ///< **首字段，必须 == sizeof(XfConvergeFault)**
    XfConvergeFaultCode code;         ///< ① 失败准则类别
    XfContactFaultMode  contactMode;  ///< ② 接触失败模式
    XfConvergeAction    action;       ///< ③ 建议动作（枚举；**生产方写 · 不承诺等于规则表结果**）
    int64_t             stepId;       ///< 分析步序号（-1 = 与步无关）
    int64_t             incId;        ///< 增量序号（含被切割尝试的累计计数）
    int64_t             tryNums;      ///< 本增量内的尝试次数
    int32_t             iterNums;     ///< 末次尝试的迭代数
    int32_t             maxIterNums;  ///< 迭代上限（复述，便于报告自足）
    double              cutbackCount; ///< 连续切割次数
    double              residRatio;   ///< 末次迭代的最大归一化残差
    double              residTolerance;///< 对应准则的容差（复述）
    double              incSize;      ///< 末次尝试的增量大小
    XfDominantDof       dominantDof[XF_CONV_MAX_DOF]; ///< ④ 主导自由度（降序）
    int32_t             dominantDofNums;  ///< 实际条数（≤ XF_CONV_MAX_DOF）
    double              elementMinJac;    ///< 全模型最小雅可比比（>0）
    int64_t             contactPairNums;  ///< 活动接触对数（0 = 无接触）
    char                actionHint[XF_DIAG_TEXT_MAX]; ///< 建议动作的文字补充
} XfConvergeFault;

/**
 * @brief 取最近一次不收敛的结构化故障。**[STABLE]**
 * @param[in]  analysis 分析句柄。
 * @param[out] fault    出参故障（**只读视图**，零拷贝；恒非 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 fault；本分析尚未发生
 *         不收敛返回 `XF_NOT_IMPLEMENTED`（MILD，**不是**失败）。
 * @note 视图随分析销毁而失效，调用方须在销毁前拷走需要长期保存的部分。
 * @warning **先判步进结果再取故障**：`XF_STEP_CONVERGED` 时本入口返回
 *          `XF_NOT_IMPLEMENTED` 是正常的，不代表出错。
 * @see XfSolver_NextAction()
 */
XfStatus XfSolver_AskFault(void* analysis, const XfConvergeFault** fault);

/**
 * @brief 由故障推出建议动作（**确定性规则表**）。[STABLE]
 * @param[in]  fault  故障对象。
 * @param[out] action 出参建议动作。
 * @param[out] hint   出参文字补充（定长缓冲，**容量须 ≥ XF_DIAG_TEXT_MAX**；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 规则表见 `09 篇 §7.4`（rev2 · 共 20 条 · 规则 1–20 · 按序求值命中即返回）。
 *       其中规则 11/12 用**主导自由度的空间分布**区分"载荷问题"与"接触问题"
 *       ——这是商业软件基本不给的诊断维度，也是本头存在的理由。
 * @note **本入口的返回值是规则表的权威建议**：`XfConvergeFault::action` 字段是
 *       **生产方（层/求解器）写**的现场自判值，**不承诺**等于本表结果 ⇒ 调用方
 *       应以本入口为准（`XfSolver_FaultText` 打印的建议亦为规则表结果）。
 * @note `fault->code == XF_CONV_F_NONE`（本次步进无不收敛诊断）时：返回 `XF_OK`
 *       且**不写** `*action`（出参保持原值）⇒ 可与「建议 `XF_ACT_NONE`」分辨；
 *       此时只把 `hint` 写成「无故障：本次步进无不收敛诊断」。
 * @note `hint` 的**容量口径**：本出参**签名不带容量参数** ⇒ 调用方须自备**至少
 *       `XF_DIAG_TEXT_MAX`（96）字节**的缓冲；实现按 `XF_DIAG_TEXT_MAX` 封顶
 *       （至多 95 字符 + NUL 收尾）⇒ **绝不越界写**；`hint` 传 NULL 则不写。
 * @warning 动作是**建议不是保证**：`XF_ACT_FIX_MODEL` 意味着调参数无效。
 * @see XfConvergeFault
 */
XfStatus XfSolver_NextAction(const XfConvergeFault* fault,
                             XfConvergeAction* action, char* hint);

/**
 * @brief 故障的稳定文本（**人类可读报告行**，供日志与前端）。[STABLE]
 * @param[in]  fault 故障对象。
 * @param[out] buf   目标缓冲。
 * @param[in]  cap   缓冲容量（字节）。
 * @return 写入字符数（不含 NUL）；截断时返回 cap−1。
 *        ⚠ **本入口不返回状态码**：返回 **0** 表示**未写入**（`fault` / `buf` 为
 *        NULL、`cap < 1`、或故障结构不符契约）⇒ **正常路径恒返回 ≥1**（无故障
 *        时也返回非空说明文本）⇒ 调用方以「0 = 未写入」判别，**不得**把 0 当成
 *        成功；失败矩阵块中本行的**码列为空**（无可达状态码）。
 * @note 输出形如"第 3 步第 17 增量第 4 次尝试第 8/8 次迭代：力残差
 *       8.31e-3/5.00e-3 超标，主导自由度 8 个集中于单元 10442"。
 * @note `fault->code == XF_CONV_F_NONE`（本次步进无不收敛诊断）时，返回的是
 *       **非空**说明文本「无故障：本次步进无不收敛诊断」。
 * @warning buf 为 NULL 或 cap < 1 时静默返回 0，不崩溃（诊断路径纪律）。
 * @see XfSolver_NextAction()
 */
int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                           出参
 *   ------------------ ----------------------------------------------- --------------------
   XfSolver_AskFault    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfSolver_NextAction  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfSolver_FaultText                                                   保持原值
 *   ------------------ ----------------------------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 *   · `XfSolver_FaultText` 行的**码列为空**：本入口**不返回状态码**（返回的是
 *     写入字符数）⇒ 该行**无可达状态码**；失败时返回 **0** 且 `buf` **保持原值**
 *     ⇒ 「0 = 未写入」是**唯一**的失败信号（正常路径恒 ≥1）⇒ 调用方须据此判别，
 *     **不得**把 0 读成"成功"（本行的出参契约仍为「保持原值」）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_CORE_CONVERGENCE_H */