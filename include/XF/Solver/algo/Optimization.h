/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Optimization.h
 *  模块:   solver（L8 编排） / optimization（结构优化与参数辨识）
 *  职责:   拓扑/尺寸/形状优化、灵敏度三法、约束处理与代理模型
 *          （`txt/XF/13_优化与参数辨识设计.md §2 §3 §5 §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **默认灵敏度法是伴随（AD）而不是差分**：前向差分的误差 O(ε) 与梯度
 *      幅度无关，在目标函数值本身很小时会得到"梯度几乎是噪声"；伴随法则由
 *      同一套伴随方程一次求解得到**全部**设计变量的梯度。差分只在伴随实现
 *      不可用时作为**校核手段**，不是主路径。
 *
 *      **拓扑优化的过滤半径必须是显式参数且进元数据**：滤波半径直接决定最优
 *      结构的最小特征尺寸，而"最小特征尺寸"通常是工程验收的第一指标。
 *      默认值 0.02×平均边长是个**占位**，拿到结果的人必须知道它。
 *
 *      **约束处理用软化乘子而不是惩罚项硬切**：惩罚项过大时优化器会在不可行
 *      区域里反复试探而永不收敛；过小时又给出不可行解。XF 的做法是外层
 *      递增乘子 + 内层不动点，并把**不可行度**作为优化收敛的必要条件。
 *
 *      **代理模型必须给出可信区间而不只是预测值**：优化器会专门去"钻"
 *      代理模型的误差峰，拿到一个代理误差极大但预测极好的设计。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data,
 *          linalg/sparse
 *  导出:   XfOptKind、XfSensMethod、XfOptFilter、XfOptConfig、XfOptConstraint、
 *          XfOptResult、XfSurrogateKind、XfOpt_Defaults、XfOpt_Solve、
 *          XfOpt_AskResult、XfOpt_AskSens、XfSurrogate_Build、XfSurrogate_Predict
 *  不变量: 伴随灵敏度与差分校核的相对偏差 ≤ 1e-6（单测断言）；拓扑优化的
 *          体积分数偏差 ≤ 1e-4；代理模型的训练集与测试集互斥
 *  线程:   优化上下文 ctx-confined；代理模型只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `223–230`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_SOLVER_ALGO_OPTIMIZATION_H
#define XF_SOLVER_ALGO_OPTIMIZATION_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 优化类型
typedef enum XfOptKind : int {
    XF_OPT_TOPOLOGY = 0,  ///< 拓扑优化（SIMP；密度场为设计变量）
    XF_OPT_SIZE     = 1,  ///< 尺寸优化（杆件截面/板厚为设计变量）
    XF_OPT_SHAPE    = 2,  ///< 形状优化（节点坐标为设计变量）
    XF_OPT_THICK    = 3,  ///< 加筋/壁厚优化（成形类问题）
    XF_OPT_PARAM    = 4   ///< 参数辨识（材料/边界参数反演）
} XfOptKind;

/// 灵敏度算法
typedef enum XfSensMethod : int {
    XF_SENS_ADJOINT   = 0,  ///< 伴随法（**默认**；一次求解得全部梯度）
    XF_SENS_FD        = 1,  ///< 前向差分（校核用）
    XF_SENS_COMPLEX   = 2,  ///< 复步法（复数变量、无需伴随实现）
    XF_SENS_ENHANCED  = 3   ///< 增强伴随法（矩阵不变时复用分解）
} XfSensMethod;

/// 拓扑滤波/投影参数
typedef struct XfOptFilter {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfOptFilter)**
    double   radius;       ///< 密度滤波半径（× 平均边长；**必须显式给值**）
    double   beta;         ///< Heaviside 投影斜率（0 = 不投影）
    double   eta;          ///< Heaviside 中点（0.4..0.6）
    int32_t  useMidplane;  ///< 1 = 启用中面等值线提取（避免棋盘）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfOptFilter;

/// 代理模型种类
typedef enum XfSurrogateKind : int {
    XF_SURRO_NONE   = 0,  ///< 无（直接用真实模型）
    XF_SURRO_RBF    = 1,  ///< 径向基函数（少样本光滑插值）
    XF_SURRO_POD    = 2,  ///< 本征正交分解（降阶；需要快照集）
    XF_SURRO_GPR    = 3,  ///< 高斯过程（给不确定区间；样本要多）
    XF_SURRO_NN     = 4   ///< 神经网络（表达力强，外推不可靠）
} XfSurrogateKind;

/// 优化约束
typedef struct XfOptConstraint {
    int32_t  structSize;  ///< **首字段，必须 == sizeof(XfOptConstraint)**
    int32_t  kind;        ///< 0 = 上限；1 = 下限；2 = 等式
    double   value;       ///< 目标值（按 `name` 的物理量纲）
    double   weight;      ///< 乘子初值（外层递增）
    int32_t  active;      ///< 1 = 生效；0 = 暂不计入
    int32_t  _pad0;       ///< 显式填充至 8 字节对齐
    const char* name;     ///< 约束名（进元数据，恒非 NULL）
} XfOptConstraint;

/// 优化配置
typedef struct XfOptConfig {
    int32_t          structSize;  ///< **首字段，必须 == sizeof(XfOptConfig)**
    XfOptKind        kind;        ///< 优化类型
    XfSensMethod     sens;        ///< 灵敏度算法
    int32_t          designNums;  ///< 设计变量个数
    int32_t          constrNums;  ///< 约束个数
    int32_t          maxIter;     ///< 优化迭代上限
    double           moveLimit;   ///< 单次迭代设计变量变化上限（0.2 = 20%）
    double           convTol;     ///< 优化收敛判据（目标相对变化）
    XfOptFilter      filter;      ///< 拓扑滤波（仅拓扑优化）
    XfSurrogateKind  surrogate;   ///< 代理模型
    int32_t          sampleNums;  ///< 代理模型样本数
    int32_t          _pad0;       ///< 显式填充至 8 字节对齐
    const XfSolverOpts* linalgOpts; ///< 线性求解选项（可空 ⇒ 内核默认）
} XfOptConfig;

/// 优化结果
typedef struct XfOptResult {
    int32_t  status;        ///< XfStatus 值
    int32_t  iters;         ///< 实际迭代数
    int32_t  evals;         ///< 真实模型求值次数
    int32_t  feasible;      ///< 1 = 最终解可行
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
    double   objective;     ///< 目标函数值
    double   objHist;       ///< 末次迭代的目标改善量
    double   violMax;       ///< 最大约束违反量
    double   volFrac;       ///< 体积分数（拓扑优化）
    double   costFinal;     ///< 最终目标（**归一化后**，用于跨次比较）
} XfOptResult;

/**
 * @brief 填充优化配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfOptConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取拓扑优化 + 伴随灵敏度 + 滤波半径 0.02（×平均边长）。
 *       ⚠ **滤波半径没有工程默认值**：它直接等于结构的最小特征尺寸，
 *       必须由设计者按制造能力给定。首版给占位值并在结果元数据中登记。
 * @see XfOpt_Solve()
 */
XfStatus XfOpt_Defaults(XfOptConfig* cfg);

/**
 * @brief 执行优化迭代。**[STABLE]**
 * @param[in]  ctx    优化上下文（模型、材料、约束、载荷的引用）。
 * @param[in]  cfg    优化配置。
 * @param[out] result 出参优化结果（**必填**，即使未收敛也写）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；无可行解返回 `XF_MATH_NO_CONVERGE`
 *         且在 `result` 中给出违反量（**数值失败：可诊断**）。
 * @note 设计变量的更新由上层提供映射（元素 → 密度/截面）；本函数只做
 *       "求值 → 灵敏度 → 约束处理 → 给建议步"，不擅自改网格。
 * @warning 优化**不得**在一次运行里悄悄改网格拓扑：拓扑优化改变的是密度场，
 *          重新网格化是另一个显式步骤。
 * @see XfOptResult
 */
XfStatus XfOpt_Solve(void* ctx, const XfOptConfig* cfg, XfOptResult* result);

/**
 * @brief 取优化结果。**[INTERNAL]**
 * @param[in]  ctx    优化上下文。
 * @param[out] result 出参结果（值拷贝）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；尚未优化返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写 result。
 * @see XfOpt_Solve()
 */
XfStatus XfOpt_AskResult(void* ctx, XfOptResult* result);

/**
 * @brief 取灵敏度（**已按设计变量归一化**）。**[STABLE]**
 * @param[in]  ctx      优化上下文。
 * @param[in]  constrId 约束/目标索引（−1 = 目标函数；≥0 = 约束）。
 * @param[out] grad     出参灵敏度（长度 = `cfg.designNums`）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 grad；灵敏度不可用返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @note 归一化基准是**设计变量的当前值**（相对灵敏度），故尺度不同的设计
 *       变量（厚度 mm 与材料模量 GPa）可以在同一个梯度方向上比较。
 * @warning 代理模型给出的梯度**必须带不确定度**：优化器会专门去钻误差峰。
 * @see XfSensMethod
 */
XfStatus XfOpt_AskSens(void* ctx, int32_t constrId, double* grad);

/**
 * @brief 训练代理模型（**样本必须由真实模型生成**）。**[STABLE]**
 * @param[in] ctx       优化上下文。
 * @param[in] kind      代理模型种类。
 * @param[in] sampleX   样本设计变量矩阵（行 = 样本，列 = 设计变量）。
 * @param[in] sampleY   样本响应（长度 = 样本数 × 响应数）。
 * @param[in] nums      样本数。
 * @param[in] respNums  响应数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；样本数不足返回 XF_BAD_PARAM；
 *         插值失败返回 XF_MATH_SINGULAR。
 * @note 样本**必须覆盖设计空间**：只在最优解附近采样得到的代理模型会让
 *       优化器在它没见过的区域拿到乱数——这是代理模型最常见的失效方式。
 * @see XfSurrogateKind
 */
XfStatus XfSurrogate_Build(void* ctx, XfSurrogateKind kind, const double* sampleX,
                           const double* sampleY, int32_t nums,
                           int32_t respNums);

/**
 * @brief 代理模型预测（**带不确定度**）。**[STABLE]**
 * @param[in]  ctx       优化上下文。
 * @param[in]  x         设计变量（长度 = designNums）。
 * @param[out] pred      出参预测响应（长度 = respNums）。
 * @param[out] unc       出参不确定度（长度 = respNums；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；代理未训练返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @note **不确定度是必须项**：没有它，优化器无法知道什么时候该回真实模型。
 * @warning 代理模型的**外推区不可信**：不确定度超阈时应自动回真实模型求值。
 * @see XfSurrogate_Build()
 */
XfStatus XfSurrogate_Predict(void* ctx, const double* x, double* pred,
                             double* unc);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                 出参
 *   ------------------ --------------------------------------------------------------------- --------------------
   XfOpt_Defaults       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfOpt_Solve          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE 保持原值
   XfOpt_AskResult      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfOpt_AskSens        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfSurrogate_Build    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_SINGULAR    保持原值
   XfSurrogate_Predict  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
 *   ------------------ --------------------------------------------------------------------- --------------------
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

#endif /* XF_SOLVER_ALGO_OPTIMIZATION_H */