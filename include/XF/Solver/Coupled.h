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
 *============================================================================*/
#ifndef XF_SOLVER_COUPLED_H
#define XF_SOLVER_COUPLED_H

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
typedef enum XfCouplingKind {
    XF_CPL_SEQ_WEAK   = 0,  ///< 弱耦合（步序内顺序解、各自内收敛；**默认**）
    XF_CPL_STRONG     = 1,  ///< 强耦合（牛顿步内同时解全部子方程）
    XF_CPL_EXPLICIT   = 2,  ///< 显式耦合（上一步值代入；只用于弱刚性耦合）
    XF_CPL_SEMI_IMPLICIT = 3 ///< 半隐式（刚性项隐式、非刚性项显式）
} XfCouplingKind;

/// 共仿真中的主从方向
typedef enum XfCosiMasterKind {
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
 * @return XF_OK；子问题不收敛返回 `XF_MATH_NO_CONVERGE`（**原样透传**）。
 * @note 回调**必须无分配、无异常**，且不得跨调用保存 `out` 的指针。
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
 * @brief 求解一个耦合增量。**[STABLE]**
 * @param[in]  ctx   耦合求解上下文。
 * @param[in]  cfg   耦合配置。
 * @param[in]  solve 子问题求解回调（每个子问题调用一次）。
 * @param[in]  fields 场数组（长度 = `cfg->fieldNums`；就地更新）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；场间耦合不收敛返回
 *         XF_MATH_NO_CONVERGE；块矩阵非奇异失败返回 `XF_LINALG_SINGULAR`。
 * @note 块 Jacobian 的**对角块恒等于各子问题的系统矩阵**，非对角块是耦合项。
 *       本函数负责装配与求解，调用方提供子问题语义。
 * @warning 耦合残差不收敛时返回的是可诊断状态而非伪成功；调用方必须检查。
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

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_COUPLED_H */