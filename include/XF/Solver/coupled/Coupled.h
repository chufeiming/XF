/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Coupled.h
 *  模块:   solver（L8 编排） / coupled（多物理场耦合与共仿真）
 *  职责:   弱/强耦合、块 Jacobian、重叠网格（overset）、FSI 与 FMI 2.0 共仿真
 *          （`txt/XF/12_耦合与多物理场设计.md §2 §4 §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **弱耦合与强耦合是"同一块 Jacobian 的两种用法的退化"**，不是两套求解器：
 *      强耦合 = 每个牛顿步同时解全部子方程；弱耦合 = 每个步序里顺序解、各自
 *      迭代到内收敛。分写成两套代码会让"块 Jacobian 的装配"必须实现两遍。
 *
 *      **耦合项的对称性由物理决定，不由工程量决定**： FSI 的对称阻尼块在
 *      显式近似下**不对称**（附加质量项只在速度方程侧）。把整块当对称矩阵
 *      存储会得到"看起来收敛但流固耦合耗散偏大"的结果——这类缺陷从应力图上
 *      完全看不出来。
 *
 *      **重叠网格的插值权重必须可负**：overset 的非匹配插值天然产生负权重，
 *      这不是缺陷而是重叠区插值的固有性质。强制非负会让冲击区的结果完全错误。
 *
 *      **共仿真是单向数据交换**：XF 只做"读别人的变量、写自己的变量"，不
 *      反向控制别人的求解器（那是 co-sim 主控的职责）。FMI 2.0 的主从方向
 *      与步长协调由此固定。
 *
 *      **不收敛不是状态码**（D-10 裁定 78 的 D9 · 裁定 106）：耦合族把「子问题
 *      没算完」表达成**步进判定 + 结构化故障**（写进层内上下文的故障槽）⇒ 父层
 *      返 `XF_OK` ⇒ 宿主用 `XfSolver_AskVerdict` **成对**读回判定与故障。⇒
 *      **MATH 段码**（L1 的「算不动」类）在**族层**必须先被翻译掉 ⇒ 不得从编排
 *      层原样外泄。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data、
 *          linalg/sparse
 *  导出:   XfCouplingKind、XfCosiMasterKind、XfBlockDesc、XfOversetCfg、
 *          XfCosiCfg、XfCoupledConfig、XfBlockSolveFn、XfOverset_Defaults、
 *          XfCosi_Defaults、
 *          XfCoupled_Defaults、XfOverset_Create、XfCosi_Create、
 *          XfCosi_Exchange、XfCoupled_Solve、XfCoupled_AskBlock、
 *          XfOverset_Destroy、XfCosi_Destroy
 *  不变量: 块 Jacobian 的对角块恒等于各子问题的系统矩阵；重叠区插值权重和
 *          恒为 1；共仿真交换的数据长度恒等于外部模型声明的变量数
 *  线程:   耦合上下文 ctx-confined；块矩阵只读；共仿真链路每链路独占
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-21  rev2  **旧入口 `XfCoupled_Solve` 真实化**（D-10 裁定 78 的
 *                        类甲 + 裁定 79 + 裁定 106；**纯散文** ⇒ 接口/字段/枚
 *                        举/宏**一字未动** ⇒ ABI 条目逐字不动）：
 *                        ① **新建失败矩阵块**（8 行 + 3 续行；码集合与各入口
 *                           `@return` 逐条对齐 ⇒ PM001 0；列位对齐 ⇒ matrix_geom
 *                           零违规）；② `XfCoupled_Solve` 的 `@return` **撤掉
 *                           `XF_MATH_NO_CONVERGE` 与 `XF_LINALG_SINGULAR`**（数值
 *                           失败改走判定 + 故障；块矩阵失败由回调的码**原样透传**
 *                           ⇒ 不逐个列举）⇒ 改为「**数值失败也是 XF_OK**」+「族私
 *                           有状态不可用返回 `XF_OOM`」；③ 回调类型
 *                           `XfBlockSolveFn` 的 `@return`
 *                           改写「**原样透传**」⇒「**父层翻译成判定 + 故障**」，
 *                           **承诺码集合不变**（仍只列 `XF_MATH_NO_CONVERGE`）⇒
 *                           `docs/ABI/` 下回调散文基线的冻结行**逐字不动**；
 *                           ④ 新增「失败后 `fields` 不可信 ⇒ 须整族重解」的
 *                           `@warning`（裁定 79 的 D3）与「旧入口**不消费**耦合迭代
 *                           参数」的诚实边界 `@note`。
 *============================================================================*/
#ifndef XF_SOLVER_COUPLED_COUPLED_H
#define XF_SOLVER_COUPLED_COUPLED_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 耦合方式
typedef enum XfCouplingKind : int {
    XF_CPL_SEQ_WEAK   = 0,  ///< 弱耦合（步序内顺序解、各自内收敛；**默认**）
    XF_CPL_STRONG     = 1,  ///< 强耦合（牛顿步内同时解全部子方程）
    XF_CPL_EXPLICIT   = 2,  ///< 显式耦合（上一步值代入；只用于弱刚性耦合）
    XF_CPL_SEMI_IMPLICIT = 3 ///< 半隐式（刚性项隐式、非刚性项显式）
} XfCouplingKind;

/// 共仿真中的主从方向
typedef enum XfCosiMasterKind : int {
    XF_COSI_XF_MASTER = 0,  ///< XF 为主（XF 决定推进与步长）
    XF_COSI_XF_SLAVE  = 1   ///< XF 为从（外部主控决定步长）
} XfCosiMasterKind;

/// 耦合块描述（**块 Jacobian 的一行/列的来源**）
typedef struct XfBlockDesc {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfBlockDesc)**
    int32_t  blockRow;     ///< 本块在块 Jacobian 中的行号
    int32_t  blockCol;     ///< 本块在块 Jacobian 中的列号
    int32_t  symmetry;     ///< 1 = 本块对称；0 = 一般（**不得推断**）
    int64_t  dofNums;      ///< 本块行/列自由度总数
    const XfMat* mat;      ///< 本块数值（可空；由求解上下文组装时填充）
} XfBlockDesc;

/// 重叠网格配置
typedef struct XfOversetCfg {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfOversetCfg)**
    int32_t  bgMeshDofs;   ///< 背景网格自由度基址
    int32_t  fgMeshDofs;   ///< 前景网格自由度基址
    int32_t  holeCut;      ///< 1 = 先挖洞再插值（比直接插值省一次寻优）
    int32_t  orthoCorrect; ///< 1 = 正交性修正（消除插值引入的寄生质量）
    double   rBlendRatio;  ///< 过渡层半径比（孔边界到前景网格边界）
    double   maxSearchDist;///< 插值搜索最大距离（× 特征尺寸）
} XfOversetCfg;

/// 共仿真配置（**FMI 2.0 的 XF 侧映射**）
typedef struct XfCosiCfg {
    int32_t          structSize;   ///< **首字段，必须 == sizeof(XfCosiCfg)**
    XfCosiMasterKind master;       ///< 主从方向
    const char*      fmuPath;      ///< FMU 文件路径（恒非 NULL，不释放）
    const char*      instanceName; ///< 外部模型实例名（可空 ⇒ 用默认值）
    const char*      guid;         ///< 外部模型 GUID（可空 ⇒ 不校验）
    int32_t          exchangeIn;   ///< 输入变量数
    int32_t          exchangeOut;  ///< 输出变量数
    double           rtFactor;     ///< 实时因子（<1 = 慢于实时）
} XfCosiCfg;

/// 耦合配置
typedef struct XfCoupledConfig {
    int32_t      structSize;  ///< **首字段，必须 == sizeof(XfCoupledConfig)**
    XfCouplingKind kind;      ///< 耦合方式
    int32_t      fieldNums;   ///< 参与的物理场数（≥2）
    int32_t      subIter;     ///< 弱耦合的内迭代上限（强耦合时忽略）
    double       relaxFactor; ///< 场间松弛因子（0..1；1 = 不松弛）
    double       convResid;   ///< 场间耦合收敛判据（归一化残差）
    XfOversetCfg overset;     ///< 重叠网格（`kind` 不涉及重叠时忽略）
    int32_t      oversetOn;   ///< 1 = 启用重叠网格
    int32_t      cosiOn;      ///< 1 = 启用外部共仿真
    XfCosiCfg    cosi;        ///< 共仿真配置
    int32_t      _pad0;       ///< 显式填充至 8 字节对齐
    const XfSolverOpts* linalgOpts; ///< 线性求解选项（可空 ⇒ 内核默认）
} XfCoupledConfig;

/**
 * @brief 子问题块求解回调（**弱耦合的顺序求解单元**）。[STABLE]
 * @param[in] ctx    子问题上下文（由 `XfCoupled_Solve` 传入，回调期有效）。
 * @param[in] fields 输入场数组（长度 = 场数；各场为**只读**）。
 * @param[out] out   出参场（长度 = 场数；可与输入同一数组，就地更新）。
 * @return XF_OK；子问题不收敛返回 `XF_MATH_NO_CONVERGE`（**数值失败码**：父层
 *         **翻译**成步进判定 + 结构化故障 ⇒ **不原样透传**；**非数值失败码原样
 *         透传** ⇒ 父层不翻译、不改写、不写槽）。
 * @note 回调**必须无分配、无异常**，且不得跨调用保存 `out` 的指针。
 * @note **本回调是「非规范路径」**（D-10 裁定 79 的 D5）：它返回 `int32_t` ⇒
 *       **段信息已丢**（状态码是「段 + 段内序号」的编码值）⇒ 父层只能靠**硬编码
 *       白名单**还原语义 ⇒ 故障类别只能由**父层自产**（拿不到子问题自判的类别）
 *       ⇒ **规范路径**是 `Solver/CoupledFault.h` 的 `XfCoupledBlockFn`（回调带
 *       **子问题标识**与**故障报告** ⇒ 父层只转发，不臆断）。
 * @see XfCoupled_Solve()
 */
typedef int32_t (*XfBlockSolveFn)(void* ctx, XfField* fields, XfField* out);

/**
 * @brief 填充重叠网格默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfOversetCfg)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认挖洞 + 正交性修正开：正交性修正是**必须**的——不做时插值会在
 *       重叠区引入非物理的寄生质量，流固耦合的总质量与预期不符。
 * @see XfOverset_Create()
 */
XfStatus XfOverset_Defaults(XfOversetCfg* cfg);

/**
 * @brief 填充共仿真默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfCosiCfg)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认 XF 为**从**（外部主控决定步长）：这是共仿真的常见拓扑，因为
 *       外部求解器（AMESim/Python/FMU 宿）通常更擅长做主控。
 * @see XfCosi_Create()
 */
XfStatus XfCosi_Defaults(XfCosiCfg* cfg);

/**
 * @brief 填充耦合配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfCoupledConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认弱耦合 + 不松弛 + 无重叠网格。**强耦合不是默认**：它的 Newton
 *       块在弱刚性问题上会严重病态，而多数工程耦合问题并不需要强耦合精度。
 * @see XfCoupled_Solve()
 */
XfStatus XfCoupled_Defaults(XfCoupledConfig* cfg);

/**
 * @brief 建立重叠网格插值场。[STABLE]
 * @param[in]  arena 作用域（插值权重与搜索结构在此）。
 * @param[in]  bgMesh 背景网格。
 * @param[in]  fgMesh 前景网格。
 * @param[in]  cfg    重叠网格配置（structSize 须等于 sizeof(XfOversetCfg)）。
 * @param[out] ov     出参重叠域句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；网格不重叠返回 XF_BAD_PARAM；
 *         插值搜索失败返回 XF_MATH_NO_CONVERGE。
 * @note 权重**允许为负**（非匹配插值的固有性质），见文件头第三段。
 * @warning 搜索距离超限说明前景网格已脱离背景域，此时**必须报错而不是放宽**：
 *          放错了会得到"有插值但位置错误"的结果。
 * @see XfOverset_Defaults()
 */
XfStatus XfOverset_Create(XfArena* arena, XfMesh bgMesh, XfMesh fgMesh,
                          const XfOversetCfg* cfg, XfOverset* ov);

/**
 * @brief 建立共仿真链路。[STABLE]
 * @param[in]  cfg  共仿真配置（structSize 须等于 sizeof(XfCosiCfg)）。
 * @param[out] link 出参链路句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；FMU 加载失败返回
 *         XF_NOT_IMPLEMENTED（MILD，可换路径重试）；ABI 版本不符返回
 *         XF_INVALID_DATA。
 * @note **加载期即对账**：FMU 记录的 XF ABI 与运行时不一致时立即拒绝，
 *         而不是带病运行到某个函数崩。
 * @warning 链路持有外部模型句柄，**销毁顺序必须先于外部模型卸载**。
 * @see XfCosi_Defaults()
 */
XfStatus XfCosi_Create(const XfCosiCfg* cfg, XfCosiLink* link);

/**
 * @brief 共仿真数据交换（**单步**）。[STABLE]
 * @param[in]  link  链路句柄。
 * @param[in]  t     当前时间（SI s；外部主控时必须与之对齐）。
 * @param[in]  xfOut XF 的输出变量（长度 = exchangeOut；可空）。
 * @param[out] xfIn  XF 的输入变量（长度 = exchangeIn；由外部模型填写）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；外部模型不收敛返回
 *         XF_MATH_NO_CONVERGE（**原样透传，让上层决定是否切步**）；外部模型本次交换
 *         失败返回 XF_SOLVER_COSI_MODEL_FAIL（第三方 FMU 失败，XF 只转述）。
 * @note **XF 不反向控制外部模型**：外部模型的步进策略由其自身或外部主控决定。
 * @warning 时间不单调时返回 XF_BAD_PARAM：FMI 2.0 的事件迭代要求时间单调。
 * @see XfCosi_Create()
 */
XfStatus XfCosi_Exchange(XfCosiLink link, double t, const XfField xfOut,
                         XfField xfIn);

/**
 * @brief 求解一个耦合增量（**旧入口 · 非规范路径**）。**[STABLE]**
 * @param[in]  ctx   耦合求解上下文（**层内上下文**；首字段是故障槽）。
 * @param[in]  cfg   耦合配置（structSize 须等于 sizeof(XfCoupledConfig)）。
 * @param[in]  solve 子问题求解回调（**本入口一次调用**；旧回调**无子问题标识**
 *         ⇒ 父层**无从按子问题分派** ⇒ 子问题序列由回调内部承担）。
 * @param[in]  fields 场数组（长度 = `cfg->fieldNums`；**就地更新**；上限 64 ⇒
 *         超出返回 XF_BAD_PARAM）。
 * @return XF_OK（本次耦合求解完成；**数值失败时也是 XF_OK**：此时判定与故障
 *         已写入 `ctx`）；参数非法返回 XF_BAD_PARAM；**族私有状态不可用**返回
 *         XF_OOM；**子问题回调返回的白名单外**的码**原样透传**（父层不翻译、
 *         不改写、不写槽 ⇒ 块矩阵非奇异等子问题自身的失败也走这条路径）。
 * @note **数值失败不是状态码**（D-10 裁定 78 的 D9 · 裁定 106）：子问题不收敛
 *       ⇒ 父层**返 XF_OK** + 写**步进判定**（`XfStepOutcome`）+ 写**结构化故障**
 *       （`XfConvergeFault`）进 ctx 的故障槽 ⇒ 宿主用 `XfSolver_AskVerdict`
 *       **成对**读回判定与故障。**MATH 段码不在本入口外泄**：子问题回调返回的
 *       数值失败码（白名单 = 数学段「算不动」`XF_MATH_NO_CONVERGE` 与线代段
 *       「迭代未达容差」`XF_LINALG_NO_CONVERGE`）由**族层翻译**成判定与故障；
 *       **白名单外**的码**原样透传**（内核失败路径 ⇒ 不翻译、不改写、不写槽）。
 * @note **诚实边界**：旧回调返回 `int32_t` ⇒ **段信息已丢** ⇒ 父层拿不到子问题
 *       自判的故障类别 ⇒ 本入口的故障**由父层自产**（不臆断子问题的物理原因）
 *       ⇒ **规范路径**是 `Solver/CoupledFault.h` 的 `XfCoupled_SolveFault`（回调
 *       带**子问题标识**与**故障报告** ⇒ 父层只转发）。同理，**耦合迭代参数**
 *       （`subIter` / `relaxFactor` / `convResid`）本入口**只做取值域校验、不
 *       消费**（**别设了却以为生效**）⇒ 场间收敛判据与场间欠松弛由规范路径承担。
 * @note 块 Jacobian 的**对角块恒等于各子问题的系统矩阵**，非对角块是耦合项。
 *       本函数负责装配与求解，调用方提供子问题语义。
 * @warning **失败后 `fields` 不可信**：回调一旦被调用且本次求解失败 ⇒ 场数组可能
 *          **半更新** ⇒ 调用方须**整族重解**（**不引入半吊子回滚**）；若本入口
 *          在调用回调**之前**失败（参数非法）⇒ 场数组未被触碰。
 * @warning 耦合残差不收敛时**本入口返的是 XF_OK 而非失败码** ⇒ 调用方**必须**
 *          读判定（`XfSolver_AskVerdict`）⇒ 只看返回码会把「没算完」读成「算完了」。
 * @see XfBlockDesc
 */
XfStatus XfCoupled_Solve(void* ctx, const XfCoupledConfig* cfg,
                         XfBlockSolveFn solve, XfField* fields);

/**
 * @brief 取耦合块描述（**只读视图**）。**[INTERNAL]**
 * @param[in]  ctx   耦合求解上下文。
 * @param[in]  row   块行号。
 * @param[in]  col   块列号。
 * @param[out] block 出参块描述。
 * @return XF_OK；参数非法或块号越界返回 XF_BAD_PARAM 且不写 block。
 * @warning [INTERNAL]：块矩阵随耦合上下文存活，换增量即重建。
 * @see XfCoupled_Solve()
 */
XfStatus XfCoupled_AskBlock(void* ctx, int32_t row, int32_t col,
                            XfBlockDesc* block);

/**
 * @brief 销毁重叠域。**[INTERNAL]**
 * @param[in] ov 重叠域句柄；NULL 为无操作。
 * @see XfOverset_Create()
 */
void XfOverset_Destroy(XfOverset* ov);

/**
 * @brief 销毁共仿真链路。**[INTERNAL]**
 * @param[in] link 链路句柄；NULL 为无操作。
 * @see XfCosi_Create()
 */
void XfCosi_Destroy(XfCosiLink* link);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 78 · 79 · 106）
 *
 *   入口                      失败状态码                                                出参
 *   ---------------------- ---------------------------------------------------- --------
 *   XfOverset_Defaults     XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   XfCosi_Defaults        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   XfCoupled_Defaults     XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   XfOverset_Create       XF_BAD_PARAM / XF_MATH_NO_CONVERGE /                 保持原值
 *                          XF_NOT_IMPLEMENTED                                   保持原值
 *   XfCosi_Create          XF_BAD_PARAM / XF_INVALID_DATA /                     保持原值
 *                          XF_NOT_IMPLEMENTED                                   保持原值
 *   XfCosi_Exchange        XF_BAD_PARAM / XF_MATH_NO_CONVERGE /                 保持原值
 *                          XF_SOLVER_COSI_MODEL_FAIL / XF_NOT_IMPLEMENTED       保持原值
 *   XfCoupled_Solve        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OOM           保持原值（`fields` 除外：可能半更新）
 *   XfCoupled_AskBlock     XF_BAD_PARAM / XF_NOT_IMPLEMENTED                    保持原值
 *   ---------------------- ---------------------------------------------------- --------
 *
 *  共同纪律（对全表成立，不再逐行重复）：
 *   · 一切失败**保持出参原值**（`00 篇 §1.3`）：失败即「没有这个结果」，
 *     写零值与「结果为空」不可区分，调用方无从分辨；**但 `XfCoupled_Solve` 的
 *     `fields` 除外**：它就地更新，回调中途失败 ⇒ 可能**半更新**（不可信 ⇒ 须
 *     整族重解，见该入口的 `@warning`）；
 *   · 本表码列 = **本族自己产生**的码；**子问题回调返回的白名单外码原样透传**
 *     （子问题自己的码，父层不翻译、不改写）⇒ 不逐个列举；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上「算不出来」（不收敛）**不是状态码**：走步进判定 + 结构化故障
 *     （`Solver/Convergence.h`、`Solver/Fault.h`），本表的码一律表达「内核没把
 *     活干完」；**MATH 段码不入本表**（裁定 106：族层先把它翻译掉 ⇒ 不外泄）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_COUPLED_COUPLED_H */