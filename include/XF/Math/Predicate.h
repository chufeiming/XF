/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Predicate.h
 *  模块:   math（L1） / predicate（精确几何谓词）
 *  职责:   自适应精度（ADA）精确谓词族：定向、圆内、共面判定
 *          （`txt/XF/03_数学与数值内核设计.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么不能用浮点直算**：三点定向的行列式相对误差约 `eps × cond`，当
 *      点间距相差 1e8 倍（大长宽比单元的常态）且近乎共面时，返回的是**错误的
 *      符号**而不是"接近零"。后果是退化四面体在装配阶段被随机地剔除或保留——
 *      同一模型在不同机器上自由度不同，分布式可复现性直接崩。
 *
 *      **为什么是定长 expansion 而不是可变长链式 expansion**：Shewchuk 原始的
 *      自适应实现用可变长链，缓存不友好且分配频繁。本层把栈占用固定在
 *      192 个双精度（1.5 KB），**零堆分配、无分支**（长度由谓词种类静态确定），
 *      热路径可直接栈上展开。
 *
 *      **零容差精确谓词 ≠ 带容差判定**：本头全部入口是**零容差的精确符号**，
 *      返回 0 表示"精确共线/精确共面"，**不是**"近似共面"。判"两个面是否是
 *      同一张面"必须带容差（`05 篇 §4.3`）。把两者混用是本层最易错的一处。
 *
 *      **三层降级是固定的**：静态滤波 → expansion 算术 → Arena 兜底。第三层
 *      仅在输入量级极端（如 1e300 与 1e-300 混排）时触发，属罕见路径。
 *------------------------------------------------------------------------------
 *  依赖:   core/status
 *  导出:   XfPred_Orient2D、XfPred_Orient3D、XfPred_InCircle、XfPred_InSphere、
 *          XfPred_Coplanar3D、XfPred_VolumeSign、XfPred_Orient3DArray、
 *          XfPred_SelfTest
 *  不变量: 出参符号恒为 -1/0/+1 之一；任一输入点含非有限值返回 XF_BAD_PARAM
 *          且不写符号；所有路径零堆分配（第三层除外）
 *  线程:   immutable（纯函数，仅栈上工作区；无共享状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B3：L1 数值契约）
 *      2026-10-11  rev2  补 `XfPred_VolumeSign`（四面体有向体积，契约缺口
 *                        B-07 的单元有效性判据落点）、`XfPred_Orient3DArray`
 *                        （面缝合批量定向）与 `XfPred_SelfTest`（谓词族自检，
 *                        `16 篇` 的可验证性要求）；为既有入口补 `@retval`
 *                        与 `@see`，使 Doxygen 标签顺序全族一致
 *============================================================================*/
#ifndef XF_MATH_PREDICATE_H
#define XF_MATH_PREDICATE_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// expansion 长度上限（双精度个数）：覆盖 orient/inSphere 的静态最坏情况
#define XF_PRED_EXPANSION_MAX 192

/// 谓词符号常量（**与出参取值一致**，供调用方写自解释的分支）
#define XF_PRED_NEG (-1)  ///< 负侧（顺时针 / 另一侧 / 圆外）
#define XF_PRED_ZERO (0)  ///< 精确零（**精确结论**，不是"接近零"）
#define XF_PRED_POS (1)   ///< 正侧（逆时针 / 法向侧 / 圆内）

/**
 * @brief 二维定向谓词（精确）：三点的绕向。[STABLE]
 * @param[in]  a,b,c 三个点（各 2 元素，SI 米；首点可投影掉任一坐标）。
 * @param[out] sign  出参绕向：+1 逆时针 / -1 顺时针 / 0 **精确共线**。
 * @return XF_OK；指针为 NULL 或输入含非有限值返回 XF_BAD_PARAM 且不写 sign。
 * @note 返回 0 是**精确**结论（符号经自适应精度展开后确实为 0），不是"数值
 *       接近 0"。判"两点是否重合"请改用 `XfTol_Resolve` 的长度容差。
 * @warning 本入口在每单元每步被调用（`05 篇 §9.2` 节点重复检测），
 *          故实现**禁止**在快速路径上分配内存。
 * @see XfPred_Orient3D()
 */
XfStatus XfPred_Orient2D(const double a[2], const double b[2],
                         const double c[2], int32_t* sign);

/**
 * @brief 三维定向谓词（精确）：点 d 位于平面 abc 的哪一侧。[STABLE]
 * @param[in]  a,b,c,d 四个点（各 3 元素，SI 米）。
 * @param[out] sign    出参定向：+1 法向侧 / -1 另一侧 / 0 **精确共面**。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 sign。
 * @note 这是退化四面体判定的唯一权威入口：浮点 det 在近退化时的符号是随机的，
 *       而"随机地剔除或保留单元"会让同一模型在不同节点上自由度不同。
 * @warning **不检查是否真的近共面**：0 只说明四点精确共面，尺度关系由调用方
 *          用 `XfTol_Resolve` 另行判定——两者分工见文件头第三段。
 * @see XfPred_Coplanar3D(), XfPred_InSphere()
 */
XfStatus XfPred_Orient3D(const double a[3], const double b[3],
                         const double c[3], const double d[3], int32_t* sign);

/**
 * @brief 圆内谓词（精确）：点 d 是否在三角形 abc 的外接圆内。[STABLE]
 * @param[in]  a,b,c,d 四个点（各 2 元素，SI 米）。
 * @param[out] inside   出参：+1 圆内 / -1 圆外 / 0 精确在圆上。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 inside。
 * @note 2D Delaunay 判据。⚠ **只接受逆时针**的 abc：调用方须先用
 *       `XfPred_Orient2D` 判绕向并在顺时针时交换两点，否则结果无意义。
 *       XF 不在此隐式交换——隐式交换会让调用方误以为顺序无关。
 * @see XfPred_Orient2D()
 */
XfStatus XfPred_InCircle(const double a[2], const double b[2],
                         const double c[2], const double d[2], int32_t* inside);

/**
 * @brief 球内谓词（精确）：点 e 是否在四面体 abcd 的外接球内。[STABLE]
 * @param[in]  a,b,c,d,e 五个点（各 3 元素，SI 米）。
 * @param[out] inside     出参：+1 球内 / -1 球外 / 0 精确在球上。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 inside。
 * @note 3D Delaunay 判据；同样要求 abc d 构成正定向四面体，调用方负责判向。
 * @see XfPred_Orient3D()
 */
XfStatus XfPred_InSphere(const double a[3], const double b[3],
                         const double c[3], const double d[3],
                         const double e[3], int32_t* inside);

/**
 * @brief 共面判定（**带容差**，判"是否同一张面"）。[STABLE]
 * @param[in]  a,b,c,d 四个点（各 3 元素，SI 米）。
 * @param[in]  tolDist 距离容差（SI 米；调用方经 `XfTol_Resolve` 给出）。
 * @param[out] sign    出参法向定向（+1/-1/0；d 相对 abc 平面的侧别）。
 * @param[out] devMax  出参最大面外距离（SI 米；恒 ≥ 0，可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；tolDist 非有限返回
 *         XF_OVERFLOW 且仍写 devMax。
 * @note **这是唯一带容差的共面判定**，用于面缝合的对角点判定（`05 篇 §4.3`）。
 *       返回 sign=0 只表示四点精确共面；"是否同一张面"由 `devMax` 与容差
 *       的比较决定，故本入口把距离一并交出而不让调用方自己算一遍。
 * @see XfPred_Orient3D()
 */
XfStatus XfPred_Coplanar3D(const double a[3], const double b[3],
                           const double c[3], const double d[3],
                           double tolDist, int32_t* sign, double* devMax);

/**
 * @brief 四面体有向体积（**符号即定向**）。[STABLE]
 * @param[in]  a,b,c,d 四个点（各 3 元素，SI 米）。
 * @param[out] vol6  出参**六倍有向体积**（SI m³；正 = 正定向）。
 * @param[out] hMin  出参最小高宽比（–；1 = 正四面体，0 = 退化）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @retval vol6 = 0            四点共面，单元退化（`XF_MESH_DEGENERATE`）。
 * @retval hMin < tol.jacobian 体积非零但形状退化（细长四面体），装配可用但精度差。
 * @note **判定退化必须用本入口而不是浮点 det**：细长四面体的浮点 det 在近退化
 *       时符号随机，而"随机地剔除或保留单元"会让同一模型在不同节点上自由度不同
 *       （契约缺口 B-07 的落点）。
 * @see XfPred_Orient3D()
 */
XfStatus XfPred_VolumeSign(const double a[3], const double b[3],
                           const double c[3], const double d[3], double* vol6,
                           double* hMin);

/**
 * @brief 批量定向（**面缝合用**：按三角形升序给绕向）。[STABLE]
 * @param[in]  pts   点坐标数组（`3 * pointNums`，SI 米，行主序）。
 * @param[in]  tris  三角形连接（`3 * triNums`，int32，**升序且节点号不重复**）。
 * @param[in]  triNums 三角形数（≥1）。
 * @param[out] signs 出参绕向数组（长度 ≥ triNums，元素取 XF_PRED_*）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 signs。
 * @note 输出**逐三角形按输入顺序**：缝合的对角点判定依赖这个次序，
 *       改变它会让同一网格在两次运行里缝出不同的对角线。
 * @warning 本入口**不做三角形合法性检查**：退化的三节点三角形返回 0，
 *          调用方须自行按面容差拒收。
 * @see XfPred_Orient2D()
 */
XfStatus XfPred_Orient3DArray(const double* pts, const int32_t* tris,
                              int32_t triNums, int32_t* signs);

/**
 * @brief 谓词族自检（**构造对抗样例，验证精确性**）。**[INTERNAL]**
 * @param[in]  seed 自检样例种子（同一 seed 必得同一组样例，保证可复现）。
 * @param[out] bad  出参失败用例数（恒 0；非 0 即实现有缺陷）。
 * @param[out] maxElen 出参最长 expansion 长度（观测自适应层的实际深度）。
 * @return XF_OK；bad > 0 时返回 XF_INVALID_DATA。
 * @note 样例覆盖"近退化 + 大长宽比 + 量级悬殊"三类，这是精确谓词最容易
 *       退化成浮点直算的区间（`03 篇 §4.3`）。
 * @warning [INTERNAL]：门禁与回归使用；自检失败的谓词不得进入求解路径。
 * @see XfPred_Orient3D()
 */
XfStatus XfPred_SelfTest(int64_t seed, int32_t* bad, int32_t* maxElen);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MATH_PREDICATE_H */