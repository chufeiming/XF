/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Nonlinear.h
 *  模块:   solver（L8 编排） / nonlinear（非线性迭代与极限点跟踪）
 *  职责:   牛顿迭代、增量步长控制、线搜索、位移/力控制与弧长法（含 snap-back）
 *          （`txt/XF/09_非线性与线性求解设计.md §4 §6 §8 §9`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **四条轨迹不是四套代码而是同一套**：牛顿迭代 + 增量控制的骨架是固定的，
 *      差异只在"增量参数怎么定"（时间/位移/力/弧长）。把四条轨迹做成四种
 *      独立实现是工业 CAE 常见的分叉源头——修一处切线调用要改四个地方。
 *
 *      **弧长法默认是"过极限点"的唯一可靠路径**：位移控制在切线刚度转负时
 *      直接失效（控制自由度方向不再单调），力控制对多自由度体系无定义。
 *      snap-back（控制量反向）连弧长法也要靠检测 + 切步处理，silent 失败会
 *      给出"穿越"假象的载荷-位移曲线。
 *
 *      **线搜索默认关闭但软化段应开**：开线搜索能救回振荡残差，代价是每步
 *      多若干次残差求值（不是矩阵分解）。软化/接触问题恰恰是矩阵分解最贵的
 *      地方，所以这里的性价比是反向的——XF 的默认选择偏向"少分解"。
 *
 *      **收敛判据分三类而不是一个容差**：力残差、位移修正、能量。三类同时
 *      满足才收敛；只看一类会让"位移已不变但力不平衡"的假解通过。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、field/data、linalg/sparse、solver/converge
 *  导出:   XfTrajKind、XfNewtonConfig、XfIncrCtrl、XfLineSearchSpec、
 *          XfArcLenSpec、XfNewtonReport、XfNewton_Defaults、XfNewton_Solve、
 *          XfNewton_AskReport、XfNewton_DetectSnapback
 *  不变量: 残差下降沿 Armijo 方向（线搜索开启时）；切步后步长单调不增；
 *          snap-back 检测只依据控制量序列（与算法无关）
 *  线程:   求解上下文 ctx-confined；报告对象 immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：非线性契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `186–191`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_SOLVER_ALGO_NONLINEAR_H
#define XF_SOLVER_ALGO_NONLINEAR_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Solver/core/Convergence.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 平衡路径跟踪方式（**四条轨迹共用一套牛顿骨架**）
typedef enum XfTrajKind : int {
    XF_TRAJ_TIME_CONTROL      = 0,  ///< 时间控制（默认；只能过单调加载段）
    XF_TRAJ_DISP_CONTROL      = 1,  ///< 位移控制（可过极值点；控制自由度须单一）
    XF_TRAJ_FORCE_CONTROL     = 2,  ///< 力控制（单自由度体系）
    XF_TRAJ_ARCLEN            = 3   ///< 弧长法（球面/平面；唯一可靠过极限点）
} XfTrajKind;

/// 增量步长控制参数
typedef struct XfIncrCtrl {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfIncrCtrl)**
    double   dtMin;        ///< 最小增量（静力为增量大小，瞬态为秒）
    double   dtMax;        ///< 最大增量
    double   cutFactor;    ///< 切割因子（0 < f < 0.5；默认 0.25）
    double   growFactor;   ///< 增长因子（1 < f < 2；默认 1.5）
    double   growLimit;    ///< 单次增长上限倍数（防止一步跳太远）
    int32_t  targetIter;   ///< 目标迭代数（>0；达到即尝试增长）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfIncrCtrl;

/// 线搜索参数（**默认关闭；软化/接触问题应开**）
typedef struct XfLineSearchSpec {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfLineSearchSpec)**
    int32_t  enabled;      ///< 1 = 开启
    double   armijo;       ///< 充分下降系数（默认 1e-4）
    double   shrink;       ///< 步长缩减因子（默认 0.5）
    int32_t  maxTries;     ///< 最大尝试次数（默认 8）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfLineSearchSpec;

/// 弧长法参数（球面/平面见 `arcKind`）
typedef struct XfArcLenSpec {
    int32_t  structSize;    ///< **首字段，必须 == sizeof(XfArcLenSpec)**
    int32_t  sphere;        ///< 1 = 球面（各自由度等权）；0 = 平面（按刚度加权）
    double   arcLen0;       ///< 初始弧长增量
    double   arcLenMin;     ///< 最小弧长
    double   arcLenMax;     ///< 最大弧长
    int32_t  maxIterCross;  ///< 交叉点求解迭代上限（默认 16）
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
} XfArcLenSpec;

/// 非线性求解配置
typedef struct XfNewtonConfig {
    int32_t           structSize;  ///< **首字段，== sizeof(XfNewtonConfig)**
    XfTrajKind        traj;        ///< 轨迹方式
    int32_t           maxIter;     ///< 单增量迭代上限（≥1）
    double            forceTol;    ///< 力残差相对容差（无量纲）
    double            dispTol;     ///< 位移修正相对容差（无量纲）
    double            energyTol;   ///< 能量平衡相对容差（无量纲）
    int32_t           controlDof;  ///< 控制自由度号（位移/力控制必填）
    XfIncrCtrl        incr;        ///< 增量控制
    XfLineSearchSpec  lineSearch;  ///< 线搜索
    XfArcLenSpec      arcLen;      ///< 弧长法（traj = 弧长时生效）
    const XfSolverOpts* linalgOpts;///< 线性求解选项（可空 ⇒ 用内核默认）
} XfNewtonConfig;

/// 单次非线性求解报告（**面向调参诊断**）
typedef struct XfNewtonReport {
    int32_t  outcome;        ///< XfStepOutcome 取值
    int32_t  iterNums;       ///< 实际迭代数
    int32_t  lineTries;      ///< 线搜索尝试次数累计
    int32_t  lineFallback;   ///< 1 = 线搜索失败后已回退为无步长步
    int32_t  cutbackNums;    ///< 本增量切割次数
    int32_t  _pad0;          ///< 显式填充至 8 字节对齐
    double   forceRatio;     ///< 末次力残差/容差
    double   dispRatio;      ///< 末次位移修正/容差
    double   energyRatio;    ///< 末次能量残差/容差
    double   incSize;        ///< 末次增量大小
    double   arcLen;         ///< 末次弧长（弧长法）
} XfNewtonReport;

/**
 * @brief 填充非线性配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfNewtonConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取时间控制 + 无线搜索 + 目标迭代 4 次；三类判据容差取
 *       1e-3/1e-3/1e-6。目标迭代 4 是经验值：**明显高于二阶收敛所需的 2–3
 *       次**，留出接触/软化扰动的余量。
 * @see XfNewton_Solve()
 */
XfStatus XfNewton_Defaults(XfNewtonConfig* cfg);

/**
 * @brief 求解一个增量（**牛顿 + 增量控制的完整闭环**）。[STABLE]
 * @param[in]  ctx   求解上下文（网格/装配器/约束/载荷/材料，编排期装配好）。
 * @param[in]  cfg   非线性配置。
 * @param[out] x     解场（就地更新；**失败时不写出参**）。
 * @param[out] report 单次求解报告（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；模型非法返回相应状态码；
 *         **数值不收敛不产生错误码**，只体现于 `report->outcome`。
 * @note 切割与重试在本函数内部闭环完成：调用方看到的是"一个增量的最终结果"。
 * @warning `x` 在失败时保持调用方原值，这是回滚的基线——牛顿内部另有试探
 *          解，出参只在收敛后写入。
 * @see XfNewtonReport
 */
XfStatus XfNewton_Solve(void* ctx, const XfNewtonConfig* cfg, XfField x,
                        XfNewtonReport* report);

/**
 * @brief 取最近一次求解报告。**[INTERNAL]**
 * @param[in]  ctx    求解上下文。
 * @param[out] report 出参报告（值拷贝）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；尚未求解返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写 report。
 * @warning [INTERNAL]：报告只读不写：调用方改它不会影响内核状态，但会把
 *          诊断报告与真实历史脱节，故接口层不给写入入口。
 * @see XfNewton_Solve()
 */
XfStatus XfNewton_AskReport(void* ctx, XfNewtonReport* report);

/**
 * @brief snap-back 检测（**只依据控制量序列**）。[STABLE]
 * @param[in]  ctrlSeq 控制量序列（长度 `count`，按增量顺序）。
 * @param[in]  count   序列长度（≥3；不足 3 点无法判定）。
 * @param[out] snapPos 出参判定为反向的起始下标（-1 = 未检出）。
 * @param[out] reversed 出参是否已反向（1/0；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note **单调性反转即 snap-back**：控制量在连续三个增量上出现方向反转，
 *       而极值点本身是"导数为零"不是"二阶变号"，故本检测只看二阶差分。
 * @warning 检测到反向时**不应立即终止**：先按 `XF_CONV_F_SNAPBACK` 切步重试，
 *       直接终止会让本可求解的极限点问题被判为失败。
 * @see XfConvergeFaultCode
 */
XfStatus XfNewton_DetectSnapback(const double* ctrlSeq, int32_t count,
                                 int32_t* snapPos, int32_t* reversed);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                    失败状态码                                           出参
 *   --------------------- ----------------------------------------------- --------------------
   XfNewton_Defaults       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfNewton_Solve          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfNewton_AskReport      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfNewton_DetectSnapback XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
 *   --------------------- ----------------------------------------------- --------------------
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

#endif /* XF_SOLVER_ALGO_NONLINEAR_H */