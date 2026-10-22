/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Value.h
 *  模块:   math（L1） / value（标量值类型与容差体系）
 *  职责:   POD 值类型、容差体系（全局 + 实体局部）与单位换算边界
 *          （`txt/XF/03_数学与数值内核设计.md §2 §3`、`§14.1`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **8 类容差按量纲分字段，不合并成一个容差字段**：角度与长度量纲不同，
 *      用长度容差去比角度会在细长单元上放过近 30° 的歪斜面，而该缺陷在应力
 *      结果里只表现为"某区域应力略高"——属静默错误（`03 篇 §3.2`）。
 *
 *      **局部尺度取调和均值而非算术均值**：算术均值被一个畸变大单元主导，
 *      会把整片邻域的容差撑大数十倍；调和均值被最小单元主导，方向是"宁可严"。
 *      严的代价是当场报网格重复让用户修，宽松的代价是**静默合并两个不同实体**
 *      ——工业 CAE 的经验是后者不可逆（结果能跑但错了）。
 *
 *      **容差是确定性的隐性破坏源**：容差参与分支，分支选择路径，若容差依赖
 *      任何并行相关量（当前域的局部尺度、当前线程），则逐位可复现性破。
 *      故本层的尺度函数只吃**几何数据**，签名里没有任何域号或线程号。
 *
 *      **本头不 include 网格头**：L1 只能向下依赖 L0。单位枚举在 L3，但换算
 *      只用其**数值编码**，形参取整型，调用方传枚举可隐式转换（C 与 C++ 均成立）。
 *      这是"层次纪律"与"可用性"冲突时的标准取舍：宁可签名朴素，不可层次倒置。
 *------------------------------------------------------------------------------
 *  依赖:   core/status
 *  导出:   XfScalar、XfVec2、XfVec3、XfMat2、XfMat3、XfMat6、XfQuat、XfRot3、
 *          XfBox3、XfTolSet、XfUnitDim、XfScalar_IsFinite、XfTol_Defaults、
 *          XfTol_Resolve、XfTol_LocalScale、XfTol_Derive、XfUnit_Convert
 *  不变量: XfTol_Derive 的输出逐字段 ≤ 输入的同名字段；XfTol_LocalScale 的输出
 *          恒 ≥ 传入的兜底值；XfUnit_Convert 失败时不出参（XF_OVERFLOW 除外）
 *  线程:   immutable（纯值类型与纯函数，无内部状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B3：L1 数值契约）
 *============================================================================*/
#ifndef XF_MATH_VALUE_H
#define XF_MATH_VALUE_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 标量类型（全内核内部恒为双精度；单精度只出现在场数据段，见 `Field.h`）
typedef double XfScalar;

/// 数值噪声地板 = sqrt(DBL_EPSILON)：两次运算相减后的相对舍入量级
/// ⚠ 低于此的相对容差毫无意义——比较结果将由舍入模式而非几何决定。XF 的
///   处置是**不报错**（用户有权要更严的病态模型）但发 `XF_DIAG_NOTE` 告知。
#define XF_MATH_NOISE_FLOOR 1.4901161193847656e-8

/**
 * @brief 二维向量/点（**POD**：可复制、可 memcpy、无构造语义）。[STABLE]
 * @note 结构体成员用 `///<` 尾随注释（`01 篇 §3.2`），故不逐字段写 `@param`。
 */
typedef struct XfVec2 {
    double v[2];   ///< 分量（x, y）；SI 米
} XfVec2;

/// 三维向量/点（**不补齐到 32 字节**：补齐会让访存多取一条缓存行）
typedef struct XfVec3 {
    double v[3];   ///< 分量（x, y, z）；SI 米
} XfVec3;

/// 二阶张量（2×2，行主序；`m[i][j]` = i 行 j 列，作用于列向量）
typedef struct XfMat2 {
    double m[2][2];   ///< 行主序元素
} XfMat2;

/// 对称 3×3 张量/矩阵（行主序；材料刚度、变形梯度 F、应力 σ 均用它）
typedef struct XfMat3 {
    double m[3][3];   ///< 行主序元素
} XfMat3;

/// 对称 6×6（**Voigt 顺序 11 22 33 12 23 31，无 √2 权重**，见 `03 篇 §5.1`）
typedef struct XfMat6 {
    double m[6][6];   ///< 行主序元素；与 Abaqus `NSTRESS=6` 同序，导入导出零转换
} XfMat6;

/// 单位四元数（内部一律用它存旋转：乘法 16 乘 12 加、无分支、无三角函数）
typedef struct XfQuat {
    double w;   ///< 标量部（恒为 cos(θ/2)）
    double x;   ///< 向量部 i
    double y;   ///< 向量部 j
    double z;   ///< 向量部 k
} XfQuat;

/// 旋转矩阵（行主序，作用于列向量 `v' = R · v`；恒有 `det R = +1`）
typedef struct XfRot3 {
    double m[3][3];   ///< 行主序元素；与 XfMat3 位兼容，语义只差"正交且 det=+1"
} XfRot3;

/// 轴对齐包围盒（**只存角点**，不存中心与半长：角点形式对边界判定最省事）
typedef struct XfBox3 {
    double lo[3];   ///< 最小角（SI 米）
    double hi[3];   ///< 最大角（SI 米）
} XfBox3;

/**
 * @brief 容差集合（**8 类字段各自独立，量纲互不相同**）。[STABLE]
 * @note 这是 `03 篇 §3.2` 的逐字契约：合并成单一容差字段是被明确否决的方案，
 *       理由见文件头第一段。
 */
typedef struct XfTolSet {
    XfScalar model;     ///< 模型级绝对容差 [m]（默认 1e-7，机械模型常用区间 1e-7..1e-5）
    XfScalar relModel;  ///< 模型级相对容差 [–]（× 包围盒对角线；低于噪声地板自动钳位）
    XfScalar pos;       ///< 点/节点位置合并容差 [m]（默认 1e-10，约 0.1 nm）
    XfScalar edge;      ///< 边参数域重合容差 [–]（无量纲；**不参与长度比较**）
    XfScalar face;      ///< 面重合/缝合容差 [m]（对角点判定用）
    XfScalar angle;     ///< 角度容差 [rad]（默认 1e-10）
    XfScalar jacobian;  ///< 雅可比比容差 [–]（无量纲，默认 1e-12）
    XfScalar resFrac;   ///< 求解残差相对容差 [–]（默认 1e-8，与 `Sparse.h` 一致）
} XfTolSet;

/// 可换算的物理量纲（本层只做**同一量纲内**的线性/仿射换算）
typedef enum XfUnitDim : int {
    XF_UNITDIM_LENGTH     = 0,  ///< 长度（SI m）
    XF_UNITDIM_MASS       = 1,  ///< 质量（SI kg）
    XF_UNITDIM_TIME       = 2,  ///< 时间（SI s）
    XF_UNITDIM_FORCE      = 3,  ///< 力（SI N）
    XF_UNITDIM_STRESS     = 4,  ///< 应力/压力（SI Pa）
    XF_UNITDIM_ENERGY     = 5,  ///< 能量（SI J）
    XF_UNITDIM_TEMPERATURE = 6, ///< 温度（SI K；**仿射换算**，含 273.15 偏移）
    XF_UNITDIM_DENSITY    = 7,  ///< 密度（SI kg/m³）
    XF_UNITDIM_VELOCITY   = 8   ///< 速度（SI m/s）
} XfUnitDim;

/**
 * @brief 判定标量是否为有限值（内核禁异常，NaN/Inf 只能这样查）。[STABLE]
 * @param[in] v 待判标量。
 * @return 1 = 有限；0 = NaN 或 ±Inf。
 * @note 热路径内联使用（每次装配都要过一遍），故实现不得做任何分配。
 * @warning 任何产生 NaN/Inf 的运算路径都必须在此类判定处拦下并报
 *          `XF_OVERFLOW`——让非有限值流进求解器会得到"能跑但错"的结果。
 * @see XfTol_Resolve()
 */
int32_t XfScalar_IsFinite(double v);

/**
 * @brief 填充容差默认值（8 类字段全部给值 + 按噪声地板钳位）。[STABLE]
 * @param[out] tol 出参容差集。
 * @return XF_OK；tol 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认值表见 `03 篇 §3.4`。`relModel` 低于 `XF_MATH_NOISE_FLOOR` 时
 *       **钳到噪声地板并由诊断发 NOTE**，不报错——病态但合法的研究模型必须能导入。
 * @see XfTol_Derive()
 */
XfStatus XfTol_Defaults(XfTolSet* tol);

/**
 * @brief 有效绝对容差 = max(绝对容差, 相对容差 × 特征长度)。[STABLE]
 * @param[in]  tol     容差集。
 * @param[in]  charLen 局部特征长度（SI 米；边长/面积^0.5/体积^(1/3) 之一）。
 * @param[out] out     出参有效容差（SI 米）。
 * @return XF_OK；参数为 NULL 或 tol 字段非有限返回 XF_BAD_PARAM；
 *         charLen 非有限返回 XF_OVERFLOW 且**仍写出参**（唯一豁免，见 `00 篇 §1.3`）。
 * @note 这是 XF 容差公式的统一落点：网格缝合、单元有效性、接触间隙判定
 *       **都必须经本函数**，不允许各层自写 `a < tol` 公式——否则口径必然分叉。
 * @see XfTol_Derive()
 */
XfStatus XfTol_Resolve(const XfTolSet* tol, double charLen, double* out);

/**
 * @brief 局部特征尺度（**调和均值**，带兜底）。[STABLE]
 * @param[in]  elemScale 邻接实体尺度数组（SI 米，长度 `n`）。
 * @param[in]  n         数组长度（≥1）。
 * @param[in]  fallback  兜底值（输入全零/非有限时采用；SI 米）。
 * @param[out] out       出参局部尺度（SI 米）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note **调和均值而非算术**：见文件头第二段。退化保护：任一项 ≤ 0 即整体退回
 *       算术均值，避免单个坏尺度把结果拉到无意义的极小。
 * @warning 结果只由输入几何决定，**与域划分、线程数无关**——这是确定性的前提
 *          （`03 篇 §3.5`），改动本函数的输入集合即破坏 G8 门禁。
 * @see XfTol_Resolve()
 */
XfStatus XfTol_LocalScale(const double* elemScale, int32_t n, double fallback,
                          double* out);

/**
 * @brief 由父容差派生子容差（**逐字段只能变小**）。[STABLE]
 * @param[in]  parent 父容差（模型级或实体级）。
 * @param[in]  charLen 子实体的特征长度（SI 米）。
 * @param[out] out    出参子容差（各字段 ≤ parent 的同名字段）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 纪律 `tol.local(e) ≤ tol.entity(e) ≤ tol.model`（`03 篇 §3.1`）。违反者
 *       由调用侧的 `XF_CHECK` 在 release 下拦下并报 `XF_INVALID_DATA`——
 *       容差表被外部模型文件写坏是**数据问题**不是编程错误。
 * @see XfTol_Defaults()
 */
XfStatus XfTol_Derive(const XfTolSet* parent, double charLen, XfTolSet* out);

/**
 * @brief 单位换算（**只在数据边界调用，内部计算恒为 SI**）。[STABLE]
 * @param[in]  from  源单位制编码（与 `Mesh.h` 的 `XfUnitSet` 枚举值同码）。
 * @param[in]  to    目标单位制编码。
 * @param[in]  dim   物理量纲（`XfUnitDim` 之一）。
 * @param[in]  value 源数值（单位由 from 决定）。
 * @param[out] out   出参目标数值。
 * @return XF_OK；from/to/dim 越界返回 XF_BAD_PARAM 且不写出参；
 *         溢出返回 XF_OVERFLOW 且仍写出参。
 * @note **长度/质量/时间/力各自独立换算**，不做"自动匹配"——自动匹配会在
 *       单位制不完整（如只有 mm 但力用 N）时给出静默错误的结果。温度是仿射
 *       换算（K↔°F 含 273.15 偏移），其余为线性缩放。
 * @warning 本入口**不校验量纲是否真的与数据相符**。把应力当长度传进来会得到
 *          一个数而不是错误——责任在调用方，故本函数的契约要求调用方显式给量纲。
 * @see XfUnitDim
 */
XfStatus XfUnit_Convert(int32_t from, int32_t to, int32_t dim, double value,
                        double* out);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MATH_VALUE_H */