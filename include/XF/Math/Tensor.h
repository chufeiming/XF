/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Tensor.h
 *  模块:   math（L1） / tensor（张量算子·主值分解·旋转）
 *  职责:   二/三阶张量算子、主不变量、Voigt 记法、对称 3×3 主值分解与四元数
 *          （`txt/XF/03_数学与数值内核设计.md §5 §6 §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Voigt 顺序不带 √2 权重**：XF 的输入数据（材料测试数据、对标结果）
 *      几乎全部是无权重工程记法，与 Abaqus `NSTRESS=6` 同序能让导入导出零转换。
 *      数学上"更正交"的 √2 权重制要求全链路转换，而漏掉一次转换的后果是
 *      剪切刚度差 2 倍——这类错误在结果里表现为"应力偏大/偏小"，极难归因。
 *
 *      **二阶不变量 I2 走 tr(σ²) 形式**：直接展开在高静水压力下会做**大数
 *      相减**（纯静水时两项各约 3e4 MPa²，差值应接近 0，绝对误差却是
 *      ε·3e4），相对误差发散。详见 `03 篇 §5.2`。
 *
 *      **对称特征值降序输出**：与材料屈服判据（最大主应力/最大剪应力）直接
 *      对齐，上层不需要重排——百万单元 × 每步全量的 O(n log n) 是可观的。
 *
 *      **旋转内部一律四元数**：乘法 16 乘 12 加、无分支无三角函数，是刚体
 *      运动增量求解热路径的关键（每步数千次）。与矩阵的互转只在边界发生。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、math/value
 *  导出:   XfTensor_Contract33、XfTensor_Product33、XfTensor_Deviatoric、
 *          XfTensor_I1、XfTensor_I2、XfTensor_I3、XfTensor_J2、
 *          XfTensor_EquivalentStress、XfTensor_VoigtToTensor6、
 *          XfTensor_TensorToVoigt6、XfEigen_Symmetric3、
 *          XfEigen_Symmetric3Fast、XfQuat_Mul、XfQuat_Normalize、XfQuat_ToRot3、
 *          XfRot3_ToQuat、XfQuat_FromAxisAngle
 *  不变量: Voigt↔张量往返恒等于原值（同坐标下）；特征值按降序且特征向量
 *          逐列单位化；四元数归一后模长偏差 ≤ 4eps
 *  线程:   immutable（纯函数，输出写调用方缓冲，无共享状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B3：L1 数值契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `254–272`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_MATH_TENSOR_H
#define XF_MATH_TENSOR_H

#include "XF/Core/Status.h"
#include "XF/Math/Value.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 双点积 `a : b`（Frobenius 内积）。[STABLE]
 * @param[in]  a   左操作数（非 NULL 且全分量有限）。
 * @param[in]  b   右操作数（非 NULL 且全分量有限）。
 * @param[out] out 出参标量（可空；为 NULL 时仅做有效性检查）。
 * @return XF_OK；入参非法返回 XF_BAD_PARAM；结果非有限返回 XF_OVERFLOW。
 * @note 9 乘 6 加；SIMD 路径按 3 次 3-宽点积组织（`03 篇 §5.3`）。
 * @see XfTensor_Product33()
 */
XfStatus XfTensor_Contract33(const XfMat3* a, const XfMat3* b, XfScalar* out);

/**
 * @brief 矩阵乘 `a · b`（二阶张量复合）。[STABLE]
 * @param[in]  a   左操作数。
 * @param[in]  b   右操作数。
 * @param[out] out 出参矩阵（行主序）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；结果非有限返回 XF_OVERFLOW。
 * @note 27 乘 18 加，可完全 SIMD 化；**不得**为省一次乘法而原地改写入参
 *       （装配热路径上 b 常是调用方共享的只读数据）。
 * @see XfTensor_Contract33()
 */
XfStatus XfTensor_Product33(const XfMat3* a, const XfMat3* b, XfMat3* out);

/**
 * @brief 偏差张量 `s = σ − (I1/3) · 1`。[STABLE]
 * @param[in]  s   输入张量。
 * @param[out] out 出参偏差张量。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；结果非有限返回 XF_OVERFLOW。
 * @note Mises/Tresca/各类屈服面都以偏差张量为核心变量，本入口是它们的公共
 *       前置步骤：单独暴露可让上层在屈服面里少写一遍（且写错）。
 * @see XfTensor_J2()
 */
XfStatus XfTensor_Deviatoric(const XfMat3* s, XfMat3* out);

/**
 * @brief 主不变量 I1 = tr(σ)。[STABLE]
 * @param[in]  s   输入张量。
 * @param[out] out 出参不变量（SI Pa 或无量纲，随输入量纲）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @see XfTensor_I2(), XfTensor_J2()
 */
XfStatus XfTensor_I1(const XfMat3* s, XfScalar* out);

/**
 * @brief 二阶主不变量 I2 = ½(I1² − tr(σ²))。[STABLE]
 * @param[in]  s   输入张量。
 * @param[out] out 出参不变量。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 采用 tr(σ²) 形式而非直接展开，理由见文件头第二段。
 * @see XfTensor_I1(), XfTensor_J2()
 */
XfStatus XfTensor_I2(const XfMat3* s, XfScalar* out);

/**
 * @brief 第三阶主不变量 I3 = det(σ)。[STABLE]
 * @param[in]  s   输入张量。
 * @param[out] out 出参不变量。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @warning 近零时相对误差主导（绝对误差仍受控）。Gurson 型孔隙率判据要用它，
 *          故调用方**必须**同时看绝对值，不可只看符号。
 * @see XfTensor_I2()
 */
XfStatus XfTensor_I3(const XfMat3* s, XfScalar* out);

/**
 * @brief 偏差应力二阶不变量 J2 = ½ s : s。[STABLE]
 * @param[in]  s   输入张量（内部自动取偏差部分）。
 * @param[out] out 出参不变量。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 等效应力 σ_eq = √(3·J2)。J2 用偏差张量的直接平方和计算，
 *       **不走 I1/I2 组合**，避免静水压力部分进入相减。
 * @see XfTensor_Deviatoric(), XfTensor_EquivalentStress()
 */
XfStatus XfTensor_J2(const XfMat3* s, XfScalar* out);

/**
 * @brief 等效应力 σ_eq = √(3·J2)（Mises）。[STABLE]
 * @param[in]  s   输入应力张量。
 * @param[out] out 出参等效应力（SI Pa；恒 ≥ 0）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 屈服判据的第一变量。实现走 √(3J2) 而非 ‖s‖——后者是 von Mises
 *       范数（= √(2J2)），差一个 √2/2 倍，是跨软件对标时最常见的误读。
 * @see XfTensor_J2()
 */
XfStatus XfTensor_EquivalentStress(const XfMat3* s, XfScalar* out);

/**
 * @brief Voigt 6 分量 → 对称 3×3 张量（**无 √2 权重**）。[STABLE]
 * @param[in]  v   Voigt 数组（6 元素：11 22 33 12 23 31）。
 * @param[out] out 出参张量。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 逆映射用 `XfTensor_TensorToVoigt6`；两个入口成对使用是**数据契约**，
 *       单向转换散落在调用侧是应力分量错 2 倍的经典来源。
 * @see XfTensor_TensorToVoigt6()
 */
XfStatus XfTensor_VoigtToTensor6(const double v[6], XfMat3* out);

/**
 * @brief 对称 3×3 张量 → Voigt 6 分量（**无 √2 权重**）。[STABLE]
 * @param[in]  s   输入张量。
 * @param[out] v   出参 Voigt 数组（6 元素）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 与 `XfTensor_VoigtToTensor6` 严格互逆（同坐标下）。
 * @see XfTensor_VoigtToTensor6()
 */
XfStatus XfTensor_TensorToVoigt6(const XfMat3* s, double v[6]);

/**
 * @brief 对称 3×3 主值分解（Householder 三对角化 + 隐式 QL）。[STABLE]
 * @param[in]  a    对称矩阵（**调用方保证对称**，本入口不做对称性检查）。
 * @param[out] val  出参特征值（3 元素，**降序**；长度须 ≥ 3×sizeof(double)）。
 * @param[out] vec  出参特征向量（3 列，每列 3 分量，行主序：`vec[v][e]`）。
 * @param[out] rep  出参残差 ‖A·v − λ·v‖/‖A‖（可空，供门禁对照）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；QL 迭代超上限返回
 *         XF_MATH_NO_CONVERGE 且不写出参。
 * @note 输入全零时返回全零特征值与单位阵（**XF_OK，不报奇异**）——全零
 *       刚度在某些退化单元上合法（零体积贡献），报奇异会让模型无法求解。
 * @warning **不检查对称性**：非对称输入得到的是其对称部分的结果，静默且错误。
 *          这是刻意的：检查本身要在热路径上多一遍 O(n²)，而调用方是内核自己。
 * @see XfEigen_Symmetric3Fast()
 */
XfStatus XfEigen_Symmetric3(const XfMat3* a, XfScalar val[3], XfMat3* vec,
                            XfScalar* rep);

/**
 * @brief 对称 3×3 主值的**解析快速路径**（只求值，不求向量）。[STABLE]
 * @param[in]  a   对称矩阵。
 * @param[out] val 出参特征值（3 元素，降序）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 三角/双曲闭式解，代价约为 QL 路径的 1/3。⚠ 分支阈值 |r| ≤ 1 处
 *       是唯一的精度风险点：实现必须做二次求根验证（把 λ 代回 det(A−λI)
 *       查相对残差），不通过则回退 `XfEigen_Symmetric3`。
 * @warning 产出**只保证值**，特征向量需另配 `XfEigen_Symmetric3`；
 *          屈服面只要主值时用本入口可省一半时间。
 * @see XfEigen_Symmetric3()
 */
XfStatus XfEigen_Symmetric3Fast(const XfMat3* a, XfScalar val[3]);

/**
 * @brief 四元数复合 `q = b ⊗ a`（**b 在左 = b 后作用**）。[STABLE]
 * @param[in]  a   左旋四元数（非 NULL）。
 * @param[in]  b   右旋四元数（非 NULL）。
 * @param[out] out 出参复合结果（**未归一化**，调用方须立即归一）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 16 乘 12 加，无分支无三角函数。归一化纪律见文件头第四段。
 * @warning **次序不可交换**：`b ⊗ a` 与 `a ⊗ b` 一般不等。把次序写反得到的是
 *          一个旋转方向相反的刚体变换，表现为"约束整体歪了"而残差仍收敛。
 * @see XfQuat_Normalize()
 */
XfStatus XfQuat_Mul(const XfQuat* a, const XfQuat* b, XfQuat* out);

/**
 * @brief 四元数归一化（**每次组合后无条件调用**）。[STABLE]
 * @param[in,out] q 待归一四元数（原地）。
 * @return XF_OK；q 为 NULL 返回 XF_BAD_PARAM；模长为零或非有限返回
 *         XF_MATH_SINGULAR 且不写出参。
 * @note 连续 N 次组合后 |q²−1| 的漂移约 N·eps，故**每次**组合后立即归一，
 *       而不是"每若干步归一一次"——后者会让角度漂移在长时间积分中不可控。
 * @see XfQuat_Mul()
 */
XfStatus XfQuat_Normalize(XfQuat* q);

/**
 * @brief 四元数 → 旋转矩阵。[STABLE]
 * @param[in]  q   单位四元数（**本入口不检查模长**，不做归一）。
 * @param[out] r  出参旋转矩阵（`det` 恒为 +1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；非有限返回 XF_OVERFLOW。
 * @note 用未归一的四元数会得到行列式不等于 +1 的"伪旋转"，静默破坏刚体不变性。
 * @see XfRot3_ToQuat()
 */
XfStatus XfQuat_ToRot3(const XfQuat* q, XfRot3* r);

/**
 * @brief 旋转矩阵 → 四元数。[STABLE]
 * @param[in]  r  旋转矩阵（`det` 应为 +1）。
 * @param[out] q 出参单位四元数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；`det` 非正或非有限返回
 *         XF_BAD_PARAM 且不写出参。
 * @note 走最大分量分支算法（数值稳定），符号约定为 `w ≥ 0`——这让同一旋转
 *       的双重覆盖 `q`/`−q` 收敛到一个表示，结果文件因此可逐位比较。
 * @see XfQuat_ToRot3()
 */
XfStatus XfRot3_ToQuat(const XfRot3* r, XfQuat* q);

/**
 * @brief 轴角 → 四元数（**半角公式，无三角函数**）。[STABLE]
 * @param[in]  axis 旋转轴（3 元素；长度 > 0）。
 * @param[in]  angle 转角（rad；轴须已归一，本入口不代为归一并按其模长归一轴）。
 * @param[out] q    出参单位四元数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；轴模长为零返回 XF_BAD_PARAM。
 * @note 0 角时轴任意，返回恒等四元数（`03 篇 §7.3`）。
 * @see XfQuat_ToRot3()
 */
XfStatus XfQuat_FromAxisAngle(const double axis[3], double angle, XfQuat* q);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                      失败状态码                                                                 出参
 *   ----------------------- --------------------------------------------------------------------- --------------------
   XfTensor_Contract33       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_Product33        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_Deviatoric       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_I1               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_I2               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_I3               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_J2               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_EquivalentStress XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_VoigtToTensor6   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfTensor_TensorToVoigt6   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfEigen_Symmetric3        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE 保持原值
   XfEigen_Symmetric3Fast    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfQuat_Mul                XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfQuat_Normalize          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_SINGULAR    保持原值
   XfQuat_ToRot3             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfRot3_ToQuat             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfQuat_FromAxisAngle      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
 *   ----------------------- --------------------------------------------------------------------- --------------------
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

#endif /* XF_MATH_TENSOR_H */