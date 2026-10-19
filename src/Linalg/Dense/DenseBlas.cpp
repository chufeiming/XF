/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   DenseBlas.cpp
 *  模块:   linalg（L2） / dense（稠密线代 · 向量级与对称向量乘）
 *  职责:   稠密族 BLAS-1（Axpy / Scal / Dot / Nrm2）与对称矩阵-向量乘（Symv）
 *          的**真实实现**（契约判据 DC-01~DC-11、DC-15）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件只承担 5 个入口**：`XfDense_Gemv` 含 `trans` 枚举、属另一批次
 *      （`DenseTrans.cpp`）⇒ **不在此定义**（免得重复定义与语义分叉）。
 *
 *      **算术只有一份**：`Axpy` / `Scal` / `Dot` 复用层内裸缓冲核
 *      `XfVec_AxpyRaw` / `XfVec_ScalRaw` / `XfVec_DotRaw`（定义于
 *      `Sparse/Csr.cpp`）⇒ 稠密层与稀疏层走**同一条算术路径**、不产生第二份
 *      实现（两份实现的漂移方向恰是「两边悄悄长得不一样」）。
 *      `Nrm2` 无既有核 ⇒ 在**本 TU 内**新写（朴素平方和 + `sqrt`），
 *      **不扩层内接缝面**（`LinalgInternal.h` 本批只读）。
 *
 *      **确定性**：一切归约按下标**升序串行折叠**（无并行归约树、无 RNG、
 *      无哈希序遍历）⇒ 同一输入两次调用逐位相同（G8 门禁）。
 *
 *      **失败纪律**：除 `XF_OVERFLOW` 外**不写出参**（`Dense.h` 失败矩阵）——
 *      参数非法（NULL / 负维数 / 越维数上界 / `lda` 不足）时出参保持调用方原值。
 *
 *      **`alpha == 0` 的特例（DC-06）**：契约要求 `Axpy` 的 `y` **逐位不变**、
 *      `Scal` 的 `x` 全为 **+0.0** ⇒ 这两条走「不写 / 显式 +0.0」分支，
 *      而非复用核的 `y[i] += 0·x[i]`（IEEE：`-0.0 + 0.0 = +0.0` 会改动符号位）。
 *      输入含非有限值时结果仍非有限（IEEE：`0·Inf = NaN`）⇒ 报 `XF_OVERFLOW`。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/dense（include/XF/Linalg/Dense.h）、
 *          linalg/internal（层内裸缓冲核；层内私有头，不进公共面）
 *  导出:   XfDense_Axpy、XfDense_Scal、XfDense_Dot、XfDense_Nrm2、XfDense_Symv
 *  不变量: 除 XF_OVERFLOW 外失败不写出参；归约按下标升序串行折叠；
 *          同一输入两次调用逐位相同
 *  线程:   immutable（无跨调用状态；可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-BLAS：5 个入口由桩转真实实现）
 *============================================================================*/
#include "XF/Linalg/Dense.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
// `XfVec_AxpyRaw` / `XfVec_ScalRaw` / `XfVec_DotRaw` 定义于 `Sparse/Csr.cpp`。
#include "LinalgInternal.h"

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

/// 向量自累加：`y ← y + alpha·x`（**原地别名允许**；复用层内裸缓冲核）
///
/// @note `alpha == 0` 走**不写分支**（DC-06 要求 `y` 逐位不变：复用核的
///       `y[i] += 0·x[i]` 在 `y[i] == -0.0` 时会写成 `+0.0` ⇒ 符号位被改）。
XfStatus XfDense_Axpy(int64_t n, XfScalar alpha, const XfScalar* x, XfScalar* y)
{
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n == 0) {
        return XF_OK;                      // 零维：没有元素可写 ⇒ y 逐位不变
    }
    if (alpha == 0.0) {
        for (int64_t i = 0; i < n; ++i) {
            if (!IsFinite(x[i])) {
                return XF_OVERFLOW;        // 0·Inf = NaN ⇒ 结果非有限（DC-09）
            }
        }
        return XF_OK;                      // y 一个字节都不写（DC-06）
    }
    return XfVec_AxpyRaw(alpha, y, x, n);
}

/// 向量缩放：`x ← alpha·x`（复用层内裸缓冲核）
///
/// @note `alpha == 0` 走**显式 +0.0 分支**（DC-06 要求写 `+0.0`：复用核的
///       `x[i] *= alpha` 在 `x[i] < 0` 时给出 `-0.0`）。
XfStatus XfDense_Scal(int64_t n, XfScalar alpha, XfScalar* x)
{
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (x == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n == 0) {
        return XF_OK;                      // 零维：x 逐位不变
    }
    if (alpha == 0.0) {
        for (int64_t i = 0; i < n; ++i) {
            if (!IsFinite(x[i])) {
                return XF_OVERFLOW;        // 0·Inf = NaN ⇒ 结果非有限（DC-09）
            }
        }
        for (int64_t i = 0; i < n; ++i) {
            x[i] = 0.0;                    // +0.0（IEEE 零的规范符号）
        }
        return XF_OK;
    }
    return XfVec_ScalRaw(x, alpha, n);
}

/// 向量点积：`out ← Σ x[i]·y[i]`（**按下标升序串行折叠**；复用层内裸缓冲核）
///
/// @note 归约先落在**局部变量**、**成功后才写** `*out` ⇒ 失败不写出参
///       （与 `Oper.h` 的 `XfVec_Dot` 同款纪律）。
/// @note ⚠ **层内核的有限性判据有洞**（已回报负责人）：`XfVec_DotRaw` 用
///       `acc > HUGE_VAL` 判溢出，而 glibc 的 `HUGE_VAL` **就是 `+Inf`** ⇒
///       `±Inf` 恒漏检（返回 `XF_OK` 并写出 `Inf`）。本入口在本地补一次
///       `isfinite` 判定（O(1)、不增扫描、不产生第二份算术）⇒ DC-09 成立。
XfStatus XfDense_Dot(int64_t n, const XfScalar* x, const XfScalar* y, XfScalar* out)
{
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (x == nullptr || y == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    XfScalar acc = 0.0;
    const XfStatus st = XfVec_DotRaw(x, y, n, &acc);
    if (st != XF_OK) {
        return st;                         // 不出参
    }
    if (!IsFinite(acc)) {
        return XF_OVERFLOW;                // 不出参（层内核漏检 ±Inf）
    }
    *out = acc;                            // 只在成功时写出参
    return XF_OK;
}

/// 向量 2-范数：`out ← ‖x‖₂`（**朴素平方和 + sqrt**；本 TU 内新写）
///
/// @note **不做溢出缩放**（与判据 oracle 同口径）：平方和溢出为 `Inf` ⇒ 报
///       `XF_OVERFLOW` 且**不出参**；需要抗溢出的调用方自行预缩放。
XfStatus XfDense_Nrm2(int64_t n, const XfScalar* x, XfScalar* out)
{
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (x == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    XfScalar acc = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        acc += x[i] * x[i];                // 升序串行折叠（确定性）
    }
    if (!IsFinite(acc)) {
        return XF_OVERFLOW;                // 不出参
    }
    const XfScalar r = std::sqrt(acc);
    if (!IsFinite(r)) {
        return XF_OVERFLOW;                // 不出参（acc 有限 ⇒ r 有限；防御性）
    }
    *out = r;                              // 零维时 acc == 0 ⇒ out = 0.0
    return XF_OK;
}

/// 对称矩阵-向量乘：`y ← alpha·A·x + beta·y`（A 为 n×n 行主序、**整填**）
///
/// @note **读全矩阵**（D-10 裁定 43：稠密对称矩阵是「整填且逐元素对称」的
///       唯一形态）⇒ 上三角的垃圾值**会进入结果**。
/// @note **不做对称性自动检查**（裁定 43/46）：喂非对称矩阵**不报**
///       `XF_LINALG_SHAPE`；要校验请显式调 `XfDense_CheckSymmetry`。
XfStatus XfDense_Symv(int64_t n, XfScalar alpha, const XfScalar* a, int64_t lda,
                      const XfScalar* x, XfScalar beta, XfScalar* y)
{
    if (n < 0 || n > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (lda < 0 || lda > kDimMax) {
        return XF_BAD_PARAM;
    }
    if (a == nullptr || x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n > 0 && lda < n) {
        return XF_BAD_PARAM;               // lda 不足
    }
    if (n == 0) {
        return XF_OK;                      // 零维：没有元素可写（y 长度也为 0）
    }
    for (int64_t i = 0; i < n; ++i) {
        const XfScalar* row = a + i * lda;
        XfScalar s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += row[j] * x[j];            // 行内积：升序串行折叠（确定性）
        }
        const XfScalar v = alpha * s + beta * y[i];
        if (!IsFinite(v)) {
            return XF_OVERFLOW;            // 唯一被豁免、可写部分结果的码
        }
        y[i] = v;
    }
    return XF_OK;
}

}  // extern "C"
