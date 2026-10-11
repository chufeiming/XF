/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Quadrature.h
 *  模块:   math（L1） / quadrature（数值积分规则）
 *  职责:   Gauss-Legendre、复合 Newton-Cotes、自适应 Simpson 与规则注册表
 *          （`txt/XF/03_数学与数值内核设计.md §9`、`txt/XF/06_有限元离散与装配设计.md §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Gauss 点必须对称赋值**：只算左半、右半由镜像写入，保证节点表逐位
 *      对称（`03 篇 §9.2`）。独立计算两半会得到相差末位的两半，而求积和
 *      刚度矩阵是**对称**的——这点末位差会让 K 的对称性在门禁上被判红。
 *
 *      **规则注册表而不是硬编码 switch**：单元族、用户单元与耦合项各自需要
 *      不同阶次与不同区域分割，若在单元层写死分支，新增族就必须改上层代码，
 *      直接违反"组件化即架构"（ADR-06-1）。注册表把"用哪套点"变成数据。
 *
 *      **求积表是不可变数据**：一旦建立即被全内核共享，故本层的生成入口
 *      **不做缓存写入**（无锁即可并发调用），缓存由调用方持有。
 *
 *      **Newton-Cotes 仅用于结果校验与一维路径积分**，不进刚度矩阵：
 *      高阶 NC 的 Runge 现象与负权重会在静力步里放大成"网格加密后结果更差"。
 *
 *      **生成器返回 int32_t 而非 XfStatus**：二者是同一类型（`Status.h` 声明
 *      `XfStatus` 即 int32），生成器是跨插件 ABI 面上的函数指针，用基础整型
 *      可让非 C++ 绑定层不必了解 XF 类型体系即可实现；返回值的语义不变。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、math/value
 *  导出:   XfQuadFillFn、XfQuadIntegrandFn、XfQuad_Gauss、
 *          XfQuad_GaussOver、XfQuad_NewtonCotes、XfQuad_SimpsonAdaptive、
 *          XfQuad_GaussTriangle、XfQuad_GaussTet、XfQuad_Integrate、
 *          XfQuad_Register、XfQuad_Ask、XfQuad_AskCount
 *  不变量: 1D Gauss 权重之和恒为 2（误差 ≤ 4eps）；张量积节点逐位对称；
 *          注册表按名字升序查找，**同名重复注册被拒**
 *  线程:   immutable（生成入口纯函数；注册为进程级一次性行为，须在求解前完成）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B3：L1 数值契约）
 *============================================================================*/
#ifndef XF_MATH_QUADRATURE_H
#define XF_MATH_QUADRATURE_H

#include "XF/Core/Status.h"
#include "XF/Math/Value.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 1D 求积点数上限（超过即需走张量积降维，理由见 `03 篇 §9` 复杂度表）
#define XF_QUAD_MAX_NODE 64

/**
 * @brief 求积规则生成器（供注册表与用户规则使用）。[STABLE]
 * @param[in]  n     求积点数（1..XF_QUAD_MAX_NODE）。
 * @param[out] nodes 出参节点（自然坐标；长度须 ≥ n）。
 * @param[out] wts   出参权重（长度须 ≥ n；1D 规则权重之和恒为 2）。
 * @return XF_OK；指针为 NULL 或 n 越界返回 XF_BAD_PARAM 且不写出参。
 * @note 生成器**不得分配内存**（可写调用方缓冲），因为它在首次装配前被
 *       逐单元调用；需要分配的规则应在注册时预先物化。
 * @see XfQuad_Register()
 */
typedef int32_t (*XfQuadFillFn)(int32_t n, double* nodes, double* wts);

/**
 * @brief 被积函数（供自适应积分与一维提取使用）。[STABLE]
 * @param[in] x   自变量（由积分器给定）。
 * @param[in] ctx 回调上下文，回调期有效。
 * @return 被积值；**必须返回有限值**，非有限值使积分返回 XF_OVERFLOW。
 */
typedef double (*XfQuadIntegrandFn)(double x, void* ctx);

/**
 * @brief 生成 n 点 Gauss-Legendre 规则（区间 [-1,1]，权重升幂求积）。[STABLE]
 * @param[in]  n     求积点数（1..20；超出返回 XF_BAD_PARAM）。
 * @param[out] nodes 出参节点（长度 ≥ n；**对称赋值**，见文件头第一段）。
 * @param[out] wts   出参权重（长度 ≥ n）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note n > 20 不支持的理由：Newton 迭代在 20 点以上收益递减而节点稳定性变差，
 *       而实际单元最高阶次需求已由 06 篇确认不超过 20。
 * @warning 节点与权重是**精确到浮点极限**的通用数学量，不是 XF 的自由度数据；
 *          调用方**禁止**在生成后原地修改（会破坏跨单元的一致性）。
 * @see XfQuad_GaussOver()
 */
XfStatus XfQuad_Gauss(int32_t n, double* nodes, double* wts);

/**
 * @brief 生成张量积规则（n 维各 n 点）。[STABLE]
 * @param[in]  dim   维数（1..3）。
 * @param[in]  n     每维点数（1..XF_QUAD_MAX_NODE）。
 * @param[out] nodes 出参节点（长度 ≥ n^dim；行主序，末维变化最快）。
 * @param[out] wts   出参权重（长度 ≥ n^dim）。
 * @param[out] count 出参实际点数（可空）。
 * @return XF_OK；n^dim > XF_QUAD_MAX_NODE 返回 XF_BAD_PARAM（防栈溢出）。
 * @note 点数按乘法增长：3 维各 8 点即 512 点，故上限按**总点数**而非每维点数
 *       判定——上限判错的后果是写穿调用方缓冲，那是不可能被测试发现的崩溃。
 * @see XfQuad_Gauss()
 */
XfStatus XfQuad_GaussOver(
    int32_t dim, int32_t n, double* nodes, double* wts, int32_t* count);

/**
 * @brief 生成复合 Newton-Cotes 规则（闭式梯形/Simpson/Boole 的复合形式）。[STABLE]
 * @param[in]  nSub   复合分段数（≥1；偶数分段给出更高阶精度）。
 * @param[in]  order  基阶（2 = 梯形；4 = Simpson；6 = Boole）。
 * @param[out] nodes  出参节点（长度 ≥ nSub*order/2 + 1）。
 * @param[out] wts    出参权重（长度同上）。
 * @param[out] count  出参点数（可空）。
 * @return XF_OK；order 不属 {2,4,6} 或 nSub 越界返回 XF_BAD_PARAM。
 * @note **只供结果校验与一维路径积分**：高阶 NC 的负权重会让"加密后更准"的
 *       直觉失效，用它装配刚度会得到与网格密度无关的振荡解。
 * @see XfQuad_SimpsonAdaptive()
 */
XfStatus XfQuad_NewtonCotes(int32_t nSub, int32_t order, double* nodes,
                            double* wts, int32_t* count);

/**
 * @brief 自适应 Simpson 积分（**栈上工作区，深度上限 32**）。[STABLE]
 * @param[in]  fn   被积函数（实现须无分配、无副作用）。
 * @param[in]  ctx  回调上下文，回调期有效。
 * @param[in]  a    区间下界。
 * @param[in]  b    区间上界。
 * @param[in]  tol  绝对容差（可空；为 0 时取 `XF_MATH_NOISE_FLOOR × |b−a|`）。
 * @param[out] out  出参积分值。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；达到深度上限仍不满足容差返回
 *         XF_MATH_NO_CONVERGE 且**不写出参**。
 * @note 触顶不收敛是**合法数值结果**而非崩溃：上层据此决定放宽还是放弃。
 *       递归深度上限 32 对应最多 2^32 段的细分能力，远超任何实际需求。
 * @see XfQuad_NewtonCotes()
 */
XfStatus XfQuad_SimpsonAdaptive(XfQuadIntegrandFn fn, void* ctx, double a,
                                double b, double tol, double* out);

/**
 * @brief 注册一条自定义积分规则。[STABLE]
 * @param[in]  name 规则名（稳定 ASCII 串，恒非 NULL，不释放）。
 * @param[in]  fn   规则生成器。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；同名重复注册返回 XF_BAD_PARAM。
 * @note 进程级一次性注册，**必须在求解开始前完成**（求解期注册与多线程注册
 *       都不保证有序）。名字即契约：用户规则名会进结果元数据（`15 篇 §2.2`）。
 * @see XfQuad_Ask()
 */
XfStatus XfQuad_Register(const char* name, XfQuadFillFn fn);

/**
 * @brief 按名取积分规则。[STABLE]
 * @param[in]  name 规则名。
 * @param[out] fn   出参生成器。
 * @return XF_OK；name 为 NULL 或未注册返回 XF_BAD_PARAM 且不写 fn；
 *         未注册返回 `XF_NOT_IMPLEMENTED`（MILD，可换规则重试）。
 * @note 查找结果随注册表增长失效（视图语义），故调用方须在注册表冻结后使用。
 * @see XfQuad_Register()
 */
XfStatus XfQuad_Ask(const char* name, XfQuadFillFn* fn);

/**
 * @brief 三角形求积规则（**对称规则的坐标表**）。[STABLE]
 * @param[in]  n     规则点数（1..7；2/3/4/6 为对称规则）。
 * @param[out] nodes 出参节点（长度 ≥ 2n；**重心坐标** a,b，c = 1−a−b）。
 * @param[out] wts   出参权重（长度 ≥ n；和恒为 1）。
 * @return XF_OK；n 不属对称规则集合返回 XF_BAD_PARAM 且不写出参。
 * @note 重心坐标是三角单元求积的**唯一标准表示**；用直角坐标存会引入
 *       额外舍入，在细长三角形上放大。
 * @see XfQuad_GaussOver()
 */
XfStatus XfQuad_GaussTriangle(int32_t n, double* nodes, double* wts);

/**
 * @brief 四面体求积规则（**对称规则的坐标表**）。[STABLE]
 * @param[in]  n     规则点数（1..4）。
 * @param[out] nodes 出参节点（长度 ≥ 4n；**重心坐标** a,b,c，d = 1−a−b−c）。
 * @param[out] wts   出参权重（长度 ≥ n；和恒为 1）。
 * @return XF_OK；n 不属 {1,2,3,4} 返回 XF_BAD_PARAM 且不写出参。
 * @note 4 点规则是**一阶精度**而 8 点高阶规则代价大：四面体的雅可比比
 *       三角形更敏感，实践中 4 点常已足够，但**精度随网格畸变急剧下降**，
 *       故本入口把选择权交给单元族而不是替它决定。
 * @see XfQuad_GaussTriangle()
 */
XfStatus XfQuad_GaussTet(int32_t n, double* nodes, double* wts);

/**
 * @brief 一维定次积分（**不做自适应**）。[STABLE]
 * @param[in]  fn   被积函数（实现须无分配、无副作用）。
 * @param[in]  ctx  回调上下文，回调期有效。
 * @param[in]  a    区间下界。
 * @param[in]  b    区间上界。
 * @param[in]  n    求积点数（1..XF_QUAD_MAX_NODE）。
 * @param[out] out  出参积分值。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 out；被积函数返回非有限值
 *         返回 XF_OVERFLOW 且仍写 out。
 * @note 与自适应 Simpson 的选择判据：**已知光滑度用定次**（省掉每次调用的
 *       函数调用计数与递归），**未知用自适应**（省掉阶数选择）。
 * @see XfQuad_SimpsonAdaptive()
 */
XfStatus XfQuad_Integrate(XfQuadIntegrandFn fn, void* ctx, double a, double b,
                          int32_t n, double* out);

/**
 * @brief 取注册规则的点数上限（**编排期查表**）。[STABLE]
 * @param[in]  name 规则名。
 * @param[out] maxPts 出参该规则的点数上限。
 * @return XF_OK；name 为 NULL 返回 XF_BAD_PARAM；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD）且不写 maxPts。
 * @note 单元族需要它来预分配求积缓冲；把上限写死在单元族里会让换规则
 *       变成改单元代码。
 * @see XfQuad_Ask()
 */
XfStatus XfQuad_AskCount(const char* name, int32_t* maxPts);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MATH_QUADRATURE_H */