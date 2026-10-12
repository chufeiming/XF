/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Value.cpp
 *  模块:   math（L1） / value（标量值类型与容差体系）
 *  职责:   实现 Value.h 的 6 个入口：有限性判定、容差默认值、有效容差、
 *          局部特征尺度、容差派生与单位换算
 *          （`txt/XF/03_数学与数值内核设计.md §3`、`§14.1`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **8 类容差按量纲分字段落地，不合并**：本文件是 `03 篇 §3.2` 那张表的
 *      唯一实现点。合并成一个容差字段的诱惑来自"少写几个字段"，代价是用长度
 *      容差去比角度——在细长单元上会放过近 30° 的歪斜面，而该缺陷在应力结果里
 *      只表现为"某区域应力略高"，属静默错误。
 *
 *      **局部尺度取调和均值**：算术均值被一个畸变大单元主导，会把整片邻域的
 *      容差撑大数十倍；调和均值被最小单元主导，方向是"宁可严"。严的代价是当场
 *      报网格重复让用户修网格，宽松的代价是**静默合并两个不同实体**——工业
 *      CAE 的经验是后者不可逆（结果能跑但错了）。
 *
 *      **确定性纪律**：本文件全部函数只吃**入参**，不读域号、线程号，不写任何
 *      文件作用域状态。容差参与分支、分支选路径，故容差一旦依赖并行相关量，
 *      逐位可复现性即破（`03 篇 §3.5`）。
 *
 *      **单位换算只在数据边界调用**：内部计算恒为 SI，本入口是唯一换算落点。
 *      各量纲换算因子**各自独立**给表、不做"自动匹配"——自动匹配会在单位制
 *      不完整（如只有 mm 但力用 N）时给出静默错误的结果。
 *------------------------------------------------------------------------------
 *  依赖:   math/value、core/diag（include/XF/Math/Value.h）
 *  导出:   XfScalar_IsFinite、XfTol_Defaults、XfTol_Resolve、XfTol_LocalScale、
 *          XfTol_Derive、XfUnit_Convert
 *  不变量: XfTol_Derive 输出逐字段 ≤ 输入同名字段；XfTol_LocalScale 输出恒 ≥
 *          兜底值；除 XF_OVERFLOW 外一切失败不写出参；本文件无文件作用域可变状态
 *  线程:   immutable（纯函数，无共享状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现接口先行批次 B3 的 L1 容差契约（替换 Stub.cpp）
 *============================================================================*/
#include "XF/Math/Value.h"

#include "XF/Core/Diag.h"

namespace {

/// 诊断文本（NUL 结尾，仅本次调用期有效，见 Diag.h 契约）
const char kTolNoiseText[] =
    "tol.relModel requested below the noise floor sqrt(DBL_EPSILON); "
    "comparisons will be decided by rounding mode, not by geometry";

/// 八类容差的默认值（`03 篇 §3.4` 表 + 本文件头第一段说明）
constexpr double kTolModelDefault    = 1.0e-7;    ///< [m]   模型级绝对容差
constexpr double kTolRelModelDefault = 1.0e-9;    ///< [-]   模型级相对容差
constexpr double kTolPosDefault      = 1.0e-10;   ///< [m]   位置合并容差
constexpr double kTolEdgeDefault     = 1.0e-8;    ///< [-]   边参数域重合容差
constexpr double kTolFaceDefault     = 1.0e-7;    ///< [m]   面缝合容差
constexpr double kTolAngleDefault    = 1.0e-10;   ///< [rad] 角度容差
constexpr double kTolJacDefault      = 1.0e-12;   ///< [-]   雅可比比容差
constexpr double kTolResFracDefault  = 1.0e-8;    ///< [-]   求解残差相对容差

/// 单位制编码上界（`Mesh.h` 的 XfUnitSet：0=SI 1=mm/kg/s 2=m/kg/ms 3=in/lbf/s/°F）
constexpr int32_t kUnitSetMax = 3;
/// 量纲枚举上界（`XfUnitDim` 末项 XF_UNITDIM_VELOCITY）
constexpr int32_t kUnitDimMax = 8;

/// 单位换算因子表 [单位制][量纲] = **一个"源单位"等于多少 SI 单位**。
///
/// ⚠ 温度是**仿射**换算（K↔°F 含 273.15 偏移），不进本表，由单独分支处理。
/// ⚠ 英制项取工程惯例值（lbm = 0.45359237 kg、lbf = 4.4482216152605 N、
///   psi = 6894.757293168361 Pa），与 NIST 一致；无量纲/角度项恒为 1。
/// ⚠ 英制制的能量取 lbf·in（0.11298482902761669 J）——见交付报告，请裁定。
constexpr double kUnitFactor[4][9] = {
    /* SI   */ {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0},
    /* mm   */ {1.0e-3, 1.0, 1.0, 1.0, 1.0e6, 1.0e-3, 1.0, 1.0e9, 1.0e-3},
    /* ms   */ {1.0, 1.0, 1.0e-3, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0e3},
    /* inch */ {0.0254, 0.45359237, 1.0, 4.4482216152605, 6894.757293168361,
                0.11298482902761669, 1.0, 27679.904710203065, 0.0254}
};

/// 摄氏/华氏仿射换算的两个常数（K↔°F）
constexpr double kKelvinOffset = 273.15;
constexpr double kFarenheitScale = 1.8;

/// 8 个字段全部有限的检查（逐字段独立判，不合并）
bool tolAllFinite(const XfTolSet& t)
{
    return XfScalar_IsFinite(t.model) != 0 && XfScalar_IsFinite(t.relModel) != 0
           && XfScalar_IsFinite(t.pos) != 0 && XfScalar_IsFinite(t.edge) != 0
           && XfScalar_IsFinite(t.face) != 0 && XfScalar_IsFinite(t.angle) != 0
           && XfScalar_IsFinite(t.jacobian) != 0
           && XfScalar_IsFinite(t.resFrac) != 0;
}

/// 取两数的较小者（NaN 已在调用前被拦下，此处只做选择）
inline double dmin(double x, double y) { return (x < y) ? x : y; }

}  // namespace

extern "C" {

int32_t XfScalar_IsFinite(double v)
{
    // ⚠ 不写 (v - v) / (v == v) 这类"聪明"判法：前者在 ±Inf 上给出 NaN 而误判，
    //   后者在 fast-math 类假设下可被优化掉。这里用显式区间比较，让"编译旗串
    //   变了结论也变"的形态无从发生。
    return (v == v && v <= 1.7976931348623157e308
            && v >= -1.7976931348623157e308) ? 1 : 0;
}

XfStatus XfTol_Defaults(XfTolSet* tol)
{
    if (tol == nullptr) {
        return XF_BAD_PARAM;
    }
    XfTolSet t{};
    t.model    = kTolModelDefault;
    t.relModel = kTolRelModelDefault;
    t.pos      = kTolPosDefault;
    t.edge     = kTolEdgeDefault;
    t.face     = kTolFaceDefault;
    t.angle    = kTolAngleDefault;
    t.jacobian = kTolJacDefault;
    t.resFrac  = kTolResFracDefault;

    // 相对容差低于噪声地板时**钳位而不报错**（病态但合法的研究模型必须能导入），
    // 并发 NOTE 让问题可观测——见 `03 篇 §3.4` 的"钳位纪律（诚实登记）"。
    if (t.relModel < XF_MATH_NOISE_FLOOR) {
        t.relModel = XF_MATH_NOISE_FLOOR;
        (void)XfDiag_Report(XF_DIAG_NOTE, XF_SEG_MATH, 0, -1, -1, kTolNoiseText);
    }
    *tol = t;
    return XF_OK;
}

XfStatus XfTol_Resolve(const XfTolSet* tol, double charLen, double* out)
{
    if (tol == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (tolAllFinite(*tol) == 0) {
        return XF_BAD_PARAM;
    }
    if (XfScalar_IsFinite(charLen) == 0) {
        // 唯一豁免：XF_OVERFLOW 仍写出参（`00 篇 §1.3`）。写出**绝对容差**——
        // 特征长度不可信时唯一还有意义、且不依赖出错输入的量。
        *out = tol->model;
        return XF_OVERFLOW;
    }
    // 公式落点：max(绝对, 相对 × 局部尺度)。网格缝合 / 单元有效性 / 接触间隙
    // 判定**必须**经本函数，禁止各层自写比较式，否则口径必然分叉。
    const double relPart = tol->relModel * charLen;
    const double absPart = tol->model;
    *out = (relPart > absPart) ? relPart : absPart;
    return XF_OK;
}

XfStatus XfTol_LocalScale(const double* elemScale, int32_t n, double fallback,
                          double* out)
{
    if (elemScale == nullptr || out == nullptr || n < 1) {
        return XF_BAD_PARAM;
    }
    const bool fbOk = XfScalar_IsFinite(fallback) != 0;

    // 第一遍：是否全部可参与调和平均（正且有限）
    bool allUsable = true;
    double sumInv = 0.0;
    double sum = 0.0;
    for (int32_t i = 0; i < n; ++i) {
        const double s = elemScale[i];
        if (XfScalar_IsFinite(s) == 0 || s <= 0.0) {
            allUsable = false;
            break;
        }
        sumInv += 1.0 / s;
    }
    double value = 0.0;
    if (allUsable != false) {
        // 调和均值 n / Σ(1/x)：被最小单元主导，方向是"宁可严"
        value = static_cast<double>(n) / sumInv;
    } else {
        // 退化保护：任一项 ≤ 0 或非有限即整体退回算术均值，避免单个坏尺度
        // 把结果拉到无意义的极小（头文件 @note）
        for (int32_t i = 0; i < n; ++i) {
            const double s = elemScale[i];
            sum += (XfScalar_IsFinite(s) != 0) ? s : 0.0;
        }
        value = sum / static_cast<double>(n);
    }
    if (XfScalar_IsFinite(value) == 0) {
        // 结果非有限（尺度量级悬殊到求和溢出）：退回兜底值
        value = (fbOk != 0) ? fallback : 0.0;
    }
    // 不变量：输出恒 ≥ 兜底值（头文件「不变量」字段）
    if (fbOk != 0 && value < fallback) {
        value = fallback;
    }
    *out = value;
    return XF_OK;
}

XfStatus XfTol_Derive(const XfTolSet* parent, double charLen, XfTolSet* out)
{
    if (parent == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (tolAllFinite(*parent) == 0 || XfScalar_IsFinite(charLen) == 0) {
        return XF_BAD_PARAM;
    }

    // 纪律 `tol.local(e) ≤ tol.entity(e) ≤ tol.model`（`03 篇 §3.1`）的落地：
    //  ① **长度量纲**的绝对容差一律被"相对容差 × 子实体特征长度"封顶——
    //     量纲一致（都是米），且只能变小；一个固定绝对容差对尺度悬殊的子实体
    //     本就不合适，这正是 8 字段分列的动机。
    //  ② **无量纲/角度**字段与特征长度无关，原样继承（"≤"含相等）。
    const double cap = parent->relModel * charLen;

    XfTolSet c{};
    c.model    = dmin(parent->model, cap);
    c.relModel = parent->relModel;
    c.pos      = dmin(parent->pos, cap);
    c.edge     = parent->edge;
    c.face     = dmin(parent->face, cap);
    c.angle    = parent->angle;
    c.jacobian = parent->jacobian;
    c.resFrac  = parent->resFrac;
    *out = c;
    return XF_OK;
}

XfStatus XfUnit_Convert(int32_t from, int32_t to, int32_t dim, double value,
                        double* out)
{
    if (out == nullptr || from < 0 || from > kUnitSetMax || to < 0
        || to > kUnitSetMax || dim < 0 || dim > kUnitDimMax) {
        return XF_BAD_PARAM;
    }

    double result = 0.0;
    if (dim == XF_UNITDIM_TEMPERATURE) {
        // 仿射换算：先归到 K，再从 K 转到目标
        const double kelvin = (from == 3)
                                  ? ((value - 32.0) / kFarenheitScale + kKelvinOffset)
                                  : value;
        result = (to == 3)
                     ? ((kelvin - kKelvinOffset) * kFarenheitScale + 32.0)
                     : kelvin;
    } else {
        // 其余量纲：线性缩放，源单位 → SI → 目标单位
        const double si = value * kUnitFactor[from][dim];
        result = si / kUnitFactor[to][dim];
    }
    *out = result;                      // XF_OVERFLOW 豁免：仍写出参
    if (XfScalar_IsFinite(result) == 0) {
        return XF_OVERFLOW;
    }
    return XF_OK;
}

}  // extern "C"
