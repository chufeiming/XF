/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   DenseCheck.cpp
 *  模块:   linalg（L2） / dense（稠密线代 · 对称性诊断）
 *  职责:   稠密族**显式**对称性校验入口 `XfDense_CheckSymmetry` 的真实实现
 *          （契约判据 DC-51~DC-57）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件只承担 1 个入口**：对称性校验是**显式**入口（裁定 28①）——
 *      稠密族的其它入口**不**做对称性自动检查（对称性由入口选择承担：
 *      `LdltFactor` 假定对称、`LuFactor` / `QrFactor` 不假定）⇒ 喂非对称矩阵
 *      给 `Symv` / `LdltFactor` **不报** `XF_LINALG_SHAPE`。
 *
 *      **判据是全局相对量**：`‖A − Aᵀ‖max / ‖A‖max <= tol`。
 *      ⚠ **不得用逐元素相对判据**：那会在标度差异大的矩阵上**假报不对称**
 *      （`A = [[1, 2⁻⁶⁰],[0, 1]]`：全局相对 = 8.67e-19 ⇒ 判对称；逐元素相对
 *      = 1.0 ⇒ 假报）。全局相对量不随元素量级漂移。
 *      ⚠ **边界取 `<=`**：全局相对恰等于 `tol` ⇒ **判对称**（通过）。
 *      ⚠ **计算口径须与判据 oracle 同款**（朴素、不预缩放）：预缩放会引入
 *      舍入 ⇒ 边界用例（相对量恰等于 `tol`）会被判错。
 *
 *      **全零矩阵特判**（D-10 裁定 52）：`‖A‖max == 0` ⇒ 平凡对称 ⇒ 返回
 *      `XF_OK`；**不得**让除法产出 `0/0 = NaN` 而误判为不对称。
 *
 *      **码义分叉（已登记）**：稀疏 `XfMat_CheckSymmetry` 不符返回
 *      `XF_LINALG_ILL_COND`（FATAL），本入口返回 `XF_LINALG_SHAPE`（SERIOUS）
 *      ——「矩阵不对称」是**调用方输入错**（改输入即可）⇒ 惩罚不该是 FATAL。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/dense（include/XF/Linalg/Dense.h）、math/value（噪声地板）
 *  导出:   XfDense_CheckSymmetry
 *  不变量: 本入口**不出参**（对称与否由返回码表达）；失败时输入缓冲逐位不变；
 *          全零矩阵恒返回 XF_OK
 *  线程:   immutable（无跨调用状态；可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-BLAS：1 个入口由桩转真实实现）
 *============================================================================*/
#include "XF/Linalg/Dense.h"

#include <cmath>
#include <cstdint>

namespace {

/// **维数上界**（D-10 裁定 54）：维数不得超过 `INT32_MAX`（因子里的置换数组用
/// `int32_t`）⇒ 越界返回 `XF_BAD_PARAM`，**不静默截断**。
constexpr int64_t kDimMax = static_cast<int64_t>(INT32_MAX);

/// 标量有限性判定（内核禁异常 ⇒ NaN/Inf 只能这样查；`std::isfinite` 不抛异常）
inline bool IsFinite(XfScalar v)
{
    return std::isfinite(v);
}

}  // namespace

extern "C" {

/// 稠密矩阵对称性校验（**显式入口**；全局相对判据；**不出参**）
///
/// @return XF_OK（对称）；非对称返回 `XF_LINALG_SHAPE`；参数非法（NULL /
///         负维数 / 越维数上界 / `lda` 不足 / `tol` 非有限）返回
///         `XF_BAD_PARAM`；输入含非有限值返回 `XF_OVERFLOW`。
XfStatus XfDense_CheckSymmetry(int64_t n, const XfScalar* a, int64_t lda, XfScalar tol)
{
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n > 0 && lda < n) {
        return XF_BAD_PARAM;               // lda 不足
    }
    if (!IsFinite(tol)) {
        return XF_BAD_PARAM;               // tol 非法（同族先例：XfTol_Resolve）
    }
    // `tol > 0` 有效；`tol <= 0` 取默认噪声地板（**不**报 BAD_PARAM，DC-54）
    const XfScalar t = (tol > 0.0) ? tol : static_cast<XfScalar>(XF_MATH_NOISE_FLOOR);
    if (n == 0) {
        return XF_OK;                      // 0 阶矩阵平凡对称
    }

    // ① ‖A‖max（顺带拦下非有限输入：DC-57）
    XfScalar amax = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const XfScalar* row = a + i * lda;
        for (int64_t j = 0; j < n; ++j) {
            const XfScalar v = row[j];
            if (!IsFinite(v)) {
                return XF_OVERFLOW;
            }
            const XfScalar av = std::fabs(v);
            if (av > amax) {
                amax = av;
            }
        }
    }
    if (amax == 0.0) {
        return XF_OK;                      // 裁定 52：全零矩阵平凡对称（不得 0/0）
    }

    // ② ‖A − Aᵀ‖max：只遍历上三角（|a_ij − a_ji| 与 |a_ji − a_ij| 逐位相等
    //    ——差恰为相反数 ⇒ 上三角遍历与全遍历结果一致）
    XfScalar asym = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const XfScalar* row = a + i * lda;
        for (int64_t j = i + 1; j < n; ++j) {
            const XfScalar d = std::fabs(row[j] - a[j * lda + i]);
            if (d > asym) {
                asym = d;
            }
        }
    }

    // ③ 全局相对量（**不预缩放**：与判据 oracle 同口径 ⇒ 边界可判）
    const XfScalar rel = asym / amax;
    // ⚠ `rel` 为 `Inf`（差值溢出或相对量溢出）⇒ 相对不对称度远超任何容差
    //   ⇒ 判**不对称**（`Inf <= t` 恒假）；输入本身有限 ⇒ 不报 OVERFLOW。
    return (rel <= t) ? XF_OK : XF_LINALG_SHAPE;
}

}  // extern "C"
