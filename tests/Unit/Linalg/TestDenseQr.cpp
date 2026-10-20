/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestDenseQr.cpp
 *  模块:   tests / unit / linalg（L2 稠密 QR 族）
 *  职责:   `Dense.h` 的 4 个 QR 入口的逐条对账：白盒残差 / 正交性 / R 结构、
 *          最小二乘精度、秩亏、欠定、零维、确定性、失败矩阵逐码；
 *          零维 m×0 因子的 Arena 尾部 canary（裁定 36 的回归防线）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **基准是独立的，不是「跑两遍比一致」**（ADR-0024）：本文件自带
 *      ① 独立的**朴素 Modified Gram–Schmidt** QR（正交性/因子对拍）、
 *      ② 独立现算的 `QᵀQ` 与 `‖A − Q·R‖`（白盒判据的比较对象）、
 *      ③ 独立的**正规方程**解（DC-48 的反面实现）、④ 独立的 cond∞ 上界
 *      oracle（先算 κ 再定容差，防线 G-2）。
 *
 *      **判据口径**：`docs/DEFECTS/evidence/dense_contract_cases_v1.md` 的
 *      DC-44~DC-50（公共面）与 DCW-05~DCW-08（白盒），裁定见
 *      `docs/DEFECTS/D-10-dense-rulings.md`（44 / 50 / 53 / 54 / 55）。
 *
 *      ⚠ **白盒残差判据必须用多反射子数据集**（n ≥ 3，最好 n ≥ 4）：2×2 的
 *        退化数据会掩盖「Q 累积方向写反」这个 bug ⇒ 本文件用 8×8 / 12×12 /
 *        5×4 三套。
 *      ⚠ **容差必带来源**：每条容差都在断言处写明推导式与代入值。
 *      ⚠ **负路径测「不写出参」**：出参先填哨兵值，失败后逐位复验。
 *      ⚠ **边界取值要卡在临界点上**（裁定 36 的教训）：零维 m×0 因子的
 *        `work` 暂存若只给 1 个占位元素，`QrApply` 写 `work[0..m−1]` ⇒
 *        **m == 1 恰好占满 ⇒ 内存安全 ⇒ 掩盖越界**；只有 m ≥ 2 才越界
 *        ⇒ 判据必须同时取 m == 1（对照点）与 m ≥ 2（暴露点）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/dense、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-QR 的验收测试）
 *      2026-10-20  rev2  补零维 m×0 的 Arena 尾部 canary（裁定 36 的回归防线）
 *============================================================================*/
#include "XF/Linalg/Dense.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── L2 层内接缝（定义于 Dense/DenseQr.cpp）────────────────────────────────
// ⚠ 与 `TestOperHandle.cpp` / `TestSolve.cpp` 同款做法：测试层**不**引用层内
//   私有头（`LinalgInternal.h` 在 `src/` 下；lint L001 的「层内私有头」分支只
//   放行 `src/` 下的引用者）⇒ 此处**自备声明**，签名与实现处逐字一致，
//   不一致即链接期报错。
extern "C" {
XfStatus XfDense_QrFactors(const void* qr, int64_t* m, int64_t* n,
                            const XfScalar** q, const XfScalar** r);
}

namespace {

// ══ 常量与工具 ═══════════════════════════════════════════════════════════

/// 单位舍入 u = 2⁻⁵³（IEEE-754 双精度）
constexpr double kUnitRound = 1.1102230246251565e-16;
/// 机器精度 ε = 2⁻⁵²
constexpr double kMachineEps = 2.220446049250313e-16;
/// 失败路径的哨兵值（负的非平凡数 ⇒ 逐位复验易分辨）
constexpr double kSentinel = -1234.5678;

/// 哨兵句柄（**非 NULL** 的假指针）：失败后出参若仍是它 ⇒ 证明没被写出。
///
/// ⚠ 因子句柄是不透明类型（`XfDenseQr`），测试拿不到它的布局 ⇒ 用一个
///   **永远不会被解引用**的地址当哨兵（失败路径不碰它）。
XfDenseQr* SentinelHandle()
{
    static char dummy = 0;
    return reinterpret_cast<XfDenseQr*>(&dummy);
}

/// 行主序取值（m×n，步距 n）
inline double At(const std::vector<double>& a, int64_t n, int64_t i, int64_t j)
{
    return a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)];
}

/// 逐位相等（IEEE-754 位模式完全一致；用于「逐位为 +0.0」这类判据）
bool BitEq(double a, double b)
{
    uint64_t x = 0;
    uint64_t y = 0;
    std::memcpy(&x, &a, sizeof(x));
    std::memcpy(&y, &b, sizeof(y));
    return x == y;
}

/// ‖A‖max（逐元素最大绝对值）
double MaxAbs(const std::vector<double>& a)
{
    double w = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double t = std::fabs(a[i]);
        if (t > w) {
            w = t;
        }
    }
    return w;
}

/// 造一个测试用 Arena（hintBytes 须 > 0；见 `Mem.h`）
XfArena* MakeArena()
{
    XfArena* a = nullptr;
    if (XfArena_Create(static_cast<size_t>(1) << 20, &a) != XF_OK) {
        return nullptr;
    }
    return a;
}

// ══ 独立 oracle ══════════════════════════════════════════════════════════

/// **独立**的朴素 Modified Gram–Schmidt QR（与被测实现不同路径：正交化而非
/// Householder 反射子）。
/// @param[in]  a  m×n 行主序（步距 lda）
/// @param[out] q  m×n 瘦形 Q（行主序；步距 n）
/// @param[out] r  n×n 上三角 R（行主序；步距 n；**对角为正** ⇒ 与被测实现的
///                 R 是同一个（QR 分解在正对角口径下唯一）⇒ 可直接对拍）
/// @return false = 遇零主元（秩亏）
bool MgsQr(const std::vector<double>& a, int64_t m, int64_t n, int64_t lda,
           std::vector<double>* q, std::vector<double>* r)
{
    const size_t mn = static_cast<size_t>(m) * static_cast<size_t>(n);
    const size_t nn = static_cast<size_t>(n) * static_cast<size_t>(n);
    std::vector<double> v(mn, 0.0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            v[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] =
                a[static_cast<size_t>(i) * static_cast<size_t>(lda) + static_cast<size_t>(j)];
        }
    }
    q->assign(mn, 0.0);
    r->assign(nn, 0.0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t k = 0; k < j; ++k) {
            double s = 0.0;
            for (int64_t i = 0; i < m; ++i) {
                s += (*q)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] *
                     v[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            }
            for (int64_t i = 0; i < m; ++i) {
                v[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] -=
                    s * (*q)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)];
            }
        }
        double nrm2 = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            const double t = v[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            nrm2 += t * t;
        }
        const double nrm = std::sqrt(nrm2);
        if (!(nrm > 0.0)) {
            return false;   // 秩亏
        }
        for (int64_t i = 0; i < m; ++i) {
            (*q)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] =
                v[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] / nrm;
        }
        for (int64_t i = 0; i < j; ++i) {
            double s = 0.0;
            for (int64_t k = 0; k < m; ++k) {
                s += (*q)[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(i)] *
                     a[static_cast<size_t>(k) * static_cast<size_t>(lda) + static_cast<size_t>(j)];
            }
            (*r)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] = s;
        }
        (*r)[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(j)] = nrm;
    }
    return true;
}

/// ‖A − Q·R‖max（比较对象 = **原始输入 A**；独立现算）
double QrResidual(const std::vector<double>& a, int64_t m, int64_t n,
                  const double* q, const double* r)
{
    double worst = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                s += q[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] *
                     r[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            }
            const double d = std::fabs(At(a, n, i, j) - s);
            if (d > worst) {
                worst = d;
            }
        }
    }
    return worst;
}

/// ‖QᵀQ − I‖max（独立现算；**不**用被测实现的任何中间量）
double OrthoError(const double* q, int64_t m, int64_t n)
{
    double worst = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < m; ++k) {
                s += q[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(i)] *
                     q[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            }
            const double d = (i == j) ? std::fabs(s - 1.0) : std::fabs(s);
            if (d > worst) {
                worst = d;
            }
        }
    }
    return worst;
}

/// cond₂ 的**上界** cond∞ = ‖A‖∞·‖A⁻¹‖∞（‖·‖₂ ≤ ‖·‖∞ ⇒ cond₂ ≤ cond∞）
/// （照 `TestSolve.cpp` 的口径：列主元的稠密高斯消元求 A⁻¹ 的各列）
double CondInfBound(const std::vector<double>& a, int64_t m, int64_t n)
{
    double amax = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += std::fabs(At(a, n, i, j));
        }
        if (s > amax) {
            amax = s;
        }
    }
    double imax = 0.0;
    std::vector<double> acopy(m * n, 0.0);
    std::vector<double> e(m, 0.0);
    for (int64_t j = 0; j < n; ++j) {
        acopy = a;
        for (int64_t i = 0; i < m; ++i) {
            e[i] = 0.0;
        }
        e[j] = 1.0;
        for (int64_t k = 0; k < n; ++k) {
            int64_t piv = k;
            double best = std::fabs(acopy[static_cast<size_t>(k) * static_cast<size_t>(n) +
                                       static_cast<size_t>(k)]);
            for (int64_t i = k + 1; i < m; ++i) {
                const double t = std::fabs(acopy[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                static_cast<size_t>(k)]);
                if (t > best) {
                    best = t;
                    piv = i;
                }
            }
            if (!(best > 0.0)) {
                return 1e300;   // 奇异
            }
            if (piv != k) {
                for (int64_t c = 0; c < n; ++c) {
                    const size_t k0 = static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(c);
                    const size_t p0 = static_cast<size_t>(piv) * static_cast<size_t>(n) + static_cast<size_t>(c);
                    const double tmp = acopy[k0];
                    acopy[k0] = acopy[p0];
                    acopy[p0] = tmp;
                }
                const double tmp = e[k];
                e[k] = e[piv];
                e[piv] = tmp;
            }
            const double p = acopy[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)];
            for (int64_t i = k + 1; i < m; ++i) {
                const double f = acopy[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                      static_cast<size_t>(k)] / p;
                acopy[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] = f;
                for (int64_t c = k + 1; c < n; ++c) {
                    acopy[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(c)] -=
                        f * acopy[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(c)];
                }
                e[i] -= f * e[k];
            }
        }
        for (int64_t i = n - 1; i >= 0; --i) {
            double s = e[i];
            for (int64_t c = i + 1; c < n; ++c) {
                s -= acopy[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(c)] * e[c];
            }
            e[i] = s / acopy[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)];
        }
        double s = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            s += std::fabs(e[i]);
        }
        if (s > imax) {
            imax = s;
        }
    }
    return amax * imax;
}

/// **反面实现**：正规方程 `AᵀA x = Aᵀb` 的朴素高斯消元（部分选主元，双精度）。
///
/// ⚠ 正规方程的条件数 ≈ κ² ⇒ fp 舍入被放大 ⇒ 误差 **≫** `32·ε·κ₂`
///   （DC-48 的「牙齿」：同一容差必须挡住这个坏实现）。
/// @return false = 奇异
bool NormalEquationsSolve(const std::vector<double>& a, int64_t m, int64_t n,
                           const std::vector<double>& b, std::vector<double>* x)
{
    std::vector<double> g(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    std::vector<double> c(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < m; ++k) {
                s += At(a, n, k, i) * At(a, n, k, j);
            }
            g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] = s;
        }
        double s = 0.0;
        for (int64_t k = 0; k < m; ++k) {
            s += At(a, n, k, i) * b[static_cast<size_t>(k)];
        }
        c[static_cast<size_t>(i)] = s;
    }
    for (int64_t k = 0; k < n; ++k) {
        int64_t piv = k;
        double best = std::fabs(g[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const double t = std::fabs(g[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                            static_cast<size_t>(k)]);
            if (t > best) {
                best = t;
                piv = i;
            }
        }
        if (!(best > 0.0)) {
            return false;
        }
        if (piv != k) {
            for (int64_t j = 0; j < n; ++j) {
                const size_t k0 = static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j);
                const size_t p0 = static_cast<size_t>(piv) * static_cast<size_t>(n) + static_cast<size_t>(j);
                const double tmp = g[k0];
                g[k0] = g[p0];
                g[p0] = tmp;
            }
            const double tmp = c[static_cast<size_t>(k)];
            c[static_cast<size_t>(k)] = c[static_cast<size_t>(piv)];
            c[static_cast<size_t>(piv)] = tmp;
        }
        const double p = g[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)];
        for (int64_t i = k + 1; i < n; ++i) {
            const double f = g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] / p;
            g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] = f;
            for (int64_t j = k + 1; j < n; ++j) {
                g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] -=
                    f * g[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            }
            c[static_cast<size_t>(i)] -= f * c[static_cast<size_t>(k)];
        }
    }
    x->assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = c[static_cast<size_t>(i)];
        for (int64_t j = i + 1; j < n; ++j) {
            s -= g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] *
                 (*x)[static_cast<size_t>(j)];
        }
        (*x)[static_cast<size_t>(i)] = s / g[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                            static_cast<size_t>(i)];
    }
    return true;
}

/// **独立**的正规方程参考解（long double 精度）：`AᵀA x = Aᵀb`。
///
/// ⚠ 存在的理由：DC-44 的基准是判据文档给出的**精确有理数**参考解；本函数
///   用**另一条算法路径**（正规方程 ≠ Householder QR）+ **更高精度**（long
///   double，u_ld = 2⁻⁶⁴）独立复算一遍 ⇒ 交叉验证那个参考解。
/// ⚠ 其自身的误差界：正规方程条件数 ≈ κ₂² ⇒ 误差 ≲ κ₂²·u_ld·‖x‖
///   （DS-6：6.0e8 · 5.4e-20 ≈ 3.3e-11；双精度退化时 ≈ 2.2e-8）。
void NormalEquationsLongDouble(const std::vector<double>& a, int64_t m, int64_t n,
                                const std::vector<double>& b, std::vector<long double>* x)
{
    std::vector<long double> g(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0L);
    std::vector<long double> c(static_cast<size_t>(n), 0.0L);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            long double s = 0.0L;
            for (int64_t k = 0; k < m; ++k) {
                s += static_cast<long double>(At(a, n, k, i)) * static_cast<long double>(At(a, n, k, j));
            }
            g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] = s;
        }
        long double s = 0.0L;
        for (int64_t k = 0; k < m; ++k) {
            s += static_cast<long double>(At(a, n, k, i)) * static_cast<long double>(b[static_cast<size_t>(k)]);
        }
        c[static_cast<size_t>(i)] = s;
    }
    for (int64_t k = 0; k < n; ++k) {
        int64_t piv = k;
        long double best = std::fabs(g[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const long double t = std::fabs(g[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                static_cast<size_t>(k)]);
            if (t > best) {
                best = t;
                piv = i;
            }
        }
        if (!(best > 0.0L)) {
            return;
        }
        if (piv != k) {
            for (int64_t j = 0; j < n; ++j) {
                const size_t k0 = static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j);
                const size_t p0 = static_cast<size_t>(piv) * static_cast<size_t>(n) + static_cast<size_t>(j);
                const long double tmp = g[k0];
                g[k0] = g[p0];
                g[p0] = tmp;
            }
            const long double tmp = c[static_cast<size_t>(k)];
            c[static_cast<size_t>(k)] = c[static_cast<size_t>(piv)];
            c[static_cast<size_t>(piv)] = tmp;
        }
        const long double p = g[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)];
        for (int64_t i = k + 1; i < n; ++i) {
            const long double f = g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] / p;
            g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] = f;
            for (int64_t j = k + 1; j < n; ++j) {
                g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] -=
                    f * g[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            }
            c[static_cast<size_t>(i)] -= f * c[static_cast<size_t>(k)];
        }
    }
    x->assign(static_cast<size_t>(n), 0.0L);
    for (int64_t i = n - 1; i >= 0; --i) {
        long double s = c[static_cast<size_t>(i)];
        for (int64_t j = i + 1; j < n; ++j) {
            s -= g[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] *
                 (*x)[static_cast<size_t>(j)];
        }
        (*x)[static_cast<size_t>(i)] = s / g[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                  static_cast<size_t>(i)];
    }
}

// ══ 数据集（判据文档 §6 的闭式构造）═════════════════════════════════════

/// DS-1 一般稠密 8×8：`a[i][j] = (((7i + 13j + 20) mod 17) − 8)/4`（seed = 4）
std::vector<double> MakeDs1(int64_t n)
{
    std::vector<double> a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t r = (7 * i + 13 * j + 20) % 17;
            a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] =
                static_cast<double>(r - 8) / 4.0;
        }
    }
    return a;
}

/// DS-2 SPD 三对角 12×12：对角 4、邻接 −1、Dirichlet
std::vector<double> MakeDs2(int64_t n)
{
    std::vector<double> a(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double v = 0.0;
            if (i == j) {
                v = 4.0;
            } else if (std::fabs(i - j) == 1) {
                v = -1.0;
            }
            a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] = v;
        }
    }
    return a;
}

/// DS-3 多反射子一般矩阵 5×4：`a[i][j] = ((5i + 3j + 1) mod 7) − 3`
std::vector<double> MakeDs3(int64_t m, int64_t n)
{
    std::vector<double> a(static_cast<size_t>(m) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const int64_t r = (5 * i + 3 * j + 1) % 7;
            a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] =
                static_cast<double>(r - 3);
        }
    }
    return a;
}

/// DS-6 最小二乘（超定）3×2：`A[i][0] = 1`；`A[i][1] = 1 + (i+1)·δ`（δ = 1e-4）
/// @param[out] b 右端 = fl(A·[1,1])（**逐位**取 fl(A[i][0] + A[i][1])）
std::vector<double> MakeDs6(int64_t m, int64_t n, std::vector<double>* b)
{
    std::vector<double> a(static_cast<size_t>(m) * static_cast<size_t>(n), 0.0);
    b->assign(static_cast<size_t>(m), 0.0);
    const double delta = 1.0e-4;
    for (int64_t i = 0; i < m; ++i) {
        const double a0 = 1.0;
        const double a1 = 1.0 + static_cast<double>(i + 1) * delta;
        a[static_cast<size_t>(i) * static_cast<size_t>(n)] = a0;
        a[static_cast<size_t>(i) * static_cast<size_t>(n) + 1] = a1;
        (*b)[static_cast<size_t>(i)] = a0 + a1;   // fl(A·[1,1])
    }
    return a;
}

// ══ 用例 1：白盒判据（DCW-05 ~ DCW-08）+ 层内接缝 ════════════════════════

/// 对一套数据集跑白盒判据：残差 / 正交性 / R 结构 + 独立 MGS 对拍。
void CheckWhiteBox(const char* tag, const std::vector<double>& a, int64_t m, int64_t n)
{
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    // 输入缓冲的副本（分解前后逐位比对 ⇒「输入逐位不变」）
    std::vector<double> aBefore = a;

    XfDenseQr* f = nullptr;
    XF_ASSERT_OK(XfDense_QrFactor(arena, m, n, a.data(), n, &f));
    if (f == nullptr) {
        XfArena_Destroy(arena);
        return;
    }

    // ── 层内接缝：取瘦形 Q 与上三角 R ──
    int64_t gm = -1;
    int64_t gn = -1;
    const XfScalar* q = nullptr;
    const XfScalar* r = nullptr;
    XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
    XF_ASSERT_EQ(gm, m);
    XF_ASSERT_EQ(gn, n);
    XF_ASSERT_TRUE(q != nullptr);
    XF_ASSERT_TRUE(r != nullptr);
    if (q == nullptr || r == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    const double* qd = q;
    const double* rd = r;

    // ── 输入缓冲逐位不变 ──
    XF_ASSERT_TRUE(std::memcmp(aBefore.data(), a.data(), a.size() * sizeof(double)) == 0);

    // ── DCW-05：QR 残差 ‖A − Q·R‖max / ‖A‖max ≤ 16·n·u ──
    //   来源：Householder QR 后向稳定 ⇒ 残差 ≤ γ_m·growth；实用式 c₁₆·n·u
    //   （判据文档 §5「DCW-01/03/05」行）。
    const double resid = QrResidual(a, m, n, qd, rd);
    const double amax = MaxAbs(a);
    const double tolResid = 16.0 * static_cast<double>(n) * kUnitRound;
    const double tolResidAbs = tolResid * amax;
    std::printf("  [%s] DCW-05 残差 = %.6e（绝对容差 %.6e = 16·n·u·‖A‖max，‖A‖max = %.6e）\n",
                tag, resid, tolResidAbs, amax);
    XF_ASSERT_TRUE(resid <= tolResidAbs);

    // ── DCW-06：正交性 ‖QᵀQ − I‖max ≤ 16·n·u ──
    //   来源：Householder QR ⇒ ‖ΔQ‖ ≤ c·m·u ⇒ ‖QᵀQ − I‖ ≤ 2c·m·u + (c·m·u)²；
    //   实用式 c₁₆·n·u（判据文档 §5「DCW-06」行）。
    const double orth = OrthoError(qd, m, n);
    const double tolOrth = 16.0 * static_cast<double>(n) * kUnitRound;
    std::printf("  [%s] DCW-06 正交性 = %.6e（容差 %.6e）\n", tag, orth, tolOrth);
    XF_ASSERT_TRUE(orth <= tolOrth);

    // ── DCW-07：R 的严格下三角**逐位**为 +0.0 ──
    bool subOk = true;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < i; ++j) {
            if (!BitEq(rd[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)], 0.0)) {
                subOk = false;
            }
        }
    }
    XF_ASSERT_TRUE(subOk);

    // ── DCW-08：R 的对角线 ≥ 0.0；零则取 **+0.0** ──
    bool diagOk = true;
    bool diagZeroOk = true;
    for (int64_t i = 0; i < n; ++i) {
        const double d = rd[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)];
        if (!(d >= 0.0)) {
            diagOk = false;
        }
        if (d == 0.0 && !BitEq(d, 0.0)) {
            diagZeroOk = false;   // −0.0 不合规
        }
    }
    XF_ASSERT_TRUE(diagOk);
    XF_ASSERT_TRUE(diagZeroOk);

    // ── 独立 MGS 对拍：正对角口径下 QR 分解**唯一** ⇒ R 必相同、Q 必相同 ──
    //   容差来源：MGS 的 Q 列有 O(κ·u) 的方向误差 ⇒ R 的逐元素误差
    //   ≲ n·κ·u·‖A‖max ⇒ 实用式 16·n·κ·u·‖A‖max（κ = cond∞ 上界，oracle 独立算）。
    std::vector<double> qRef;
    std::vector<double> rRef;
    if (MgsQr(a, m, n, n, &qRef, &rRef)) {
        const double cond = CondInfBound(a, m, n);
        XF_ASSERT_TRUE(cond < 1e3);   // 病态防线 G-1（先算 κ 再定容差）
        const double tolMgs = 16.0 * static_cast<double>(n) * cond * kUnitRound * amax;
        double maxR = 0.0;
        double maxQ = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double d = std::fabs(rd[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                static_cast<size_t>(j)] -
                                           rRef[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                static_cast<size_t>(j)]);
                if (d > maxR) {
                    maxR = d;
                }
            }
        }
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double d = std::fabs(qd[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                static_cast<size_t>(j)] -
                                           qRef[static_cast<size_t>(i) * static_cast<size_t>(n) +
                                                static_cast<size_t>(j)]);
                if (d > maxQ) {
                    maxQ = d;
                }
            }
        }
        std::printf("  [%s] MGS 对拍：max|ΔR| = %.6e、max|ΔQ| = %.6e（容差 %.6e，cond∞ = %.6e）\n",
                    tag, maxR, maxQ, tolMgs, cond);
        XF_ASSERT_TRUE(maxR <= tolMgs);
        XF_ASSERT_TRUE(maxQ <= tolMgs);
    } else {
        XF_ASSERT_TRUE(false);   // oracle 说秩亏 ⇒ 数据集选错
    }

    XfArena_Destroy(arena);
}

void CaseWhiteBox()
{
    std::printf("-- 白盒判据（DCW-05~DCW-08）--\n");
    // ⚠ n ≥ 3（最好 ≥ 4）：2×2 的退化数据会掩盖「Q 累积方向写反」这个 bug
    CheckWhiteBox("DS-1 8x8", MakeDs1(8), 8, 8);
    CheckWhiteBox("DS-2 12x12", MakeDs2(12), 12, 12);
    CheckWhiteBox("DS-3 5x4", MakeDs3(5, 4), 5, 4);
}

// ══ 用例 2：最小二乘（DC-44 / DC-48）═════════════════════════════════════

void CaseLeastSquares()
{
    std::printf("-- 最小二乘（DC-44 / DC-48）--\n");
    const int64_t m = 3;
    const int64_t n = 2;
    std::vector<double> b;
    const std::vector<double> a = MakeDs6(m, n, &b);

    // 右端 = fl(A·[1,1])：与判据文档 DS-6 的 17 位有效数字写法逐位一致
    XF_ASSERT_NEAR(b[0], 2.0000999999999998, 0.0);
    XF_ASSERT_NEAR(b[1], 2.0002000000000000, 0.0);
    XF_ASSERT_NEAR(b[2], 2.0003000000000002, 0.0);

    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    XfDenseQr* f = nullptr;
    XF_ASSERT_OK(XfDense_QrFactor(arena, m, n, a.data(), n, &f));
    if (f == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    std::vector<double> x(static_cast<size_t>(n), kSentinel);
    XF_ASSERT_OK(XfDense_QrSolve(f, n, b.data(), x.data()));

    // ── DC-44：‖x̂ − x*_LS‖∞ / max(1,‖x*_LS‖∞) ≤ 32·ε·κ₂ ──
    //   基准 = 判据文档 DS-6 的**精确有理数**参考解（O-10）：`[0.99999999999777911,
    //   1.0000000000022204]`（独立于被测实现 ⇒ 不是自证）。
    //   容差来源：QR 最小二乘后向稳定 ⇒ 前向误差 ≤ κ₂·O(m·u)；`32·ε = 64·u`
    //   覆盖 m ≤ 16 的 m·u 并留 4× 裕度；κ₂ = 2.449980e4（判据文档 DS-6 的
    //   单边 Jacobi SVD 实测值）⇒ 容差 = 1.740815e-10。
    const double xRef[2] = {0.99999999999777911, 1.0000000000022204};
    const double kappa2 = 2.449980e+04;
    const double tolLs = 32.0 * kMachineEps * kappa2;
    double num = 0.0;
    double den = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double d = std::fabs(x[static_cast<size_t>(i)] - xRef[i]);
        if (d > num) {
            num = d;
        }
        if (std::fabs(xRef[i]) > den) {
            den = std::fabs(xRef[i]);
        }
    }
    if (den < 1.0) {
        den = 1.0;
    }
    const double errLs = num / den;
    std::printf("  DC-44 QR 解 = %.17g, %.17g；误差 = %.6e（容差 %.6e，余量 %.1f×）\n",
                x[0], x[1], errLs, tolLs, tolLs / errLs);
    XF_ASSERT_TRUE(errLs <= tolLs);

    // ── 残差自判（契约：是否可接受由调用方用残差自判）──
    double resid = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += At(a, n, i, j) * x[static_cast<size_t>(j)];
        }
        const double d = std::fabs(s - b[static_cast<size_t>(i)]);
        if (d > resid) {
            resid = d;
        }
    }
    std::printf("  DC-44 残差 ‖A·x̂ − b‖∞ = %.6e\n", resid);
    XF_ASSERT_TRUE(resid <= 16.0 * static_cast<double>(m) * kUnitRound * MaxAbs(b));

    // ── 独立交叉验证：long double 正规方程（另一条算法路径 + 更高精度）──
    //     其自身误差界 κ₂²·u_ld·‖x‖ ≈ 3.3e-11（双精度退化时 ≈ 2.2e-8）
    //     ⇒ 断言用 1e-7（两个退化情形都罩得住，且仍能抓住「数据集/参考解取错」）
    std::vector<long double> xLd;
    NormalEquationsLongDouble(a, m, n, b, &xLd);
    double errLd = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double d = std::fabs(static_cast<double>(xLd[static_cast<size_t>(i)]) - xRef[i]);
        if (d > errLd) {
            errLd = d;
        }
    }
    std::printf("  DC-44 独立 long-double 正规方程解误差 = %.6e（交叉验证容差 1.000000e-07）\n", errLd);
    XF_ASSERT_TRUE(errLd <= 1e-7);

    // ── DC-48：反面判据（裁定 34 的「牙齿」）——同一容差必须挡住「正规方程
    //     实现」的坏实现 ⇒ 误差 **≫** 32·ε·κ₂（**量级判据**：该量依赖消元
    //     顺序与舍入路径 ⇒ 不作逐位基线，判据文档 §DC-48）。
    //
    //     ⚠ **阈值取 10×（一个数量级），不取判据文档正文的 100×**：该量依赖
    //       舍入路径（裁定 49 的通则）——**实测同一份数据**在无 FMA 收缩时为
    //       容差的 382.8×、开 FMA 收缩（`-mfma -ffp-contract=fast`）时降到
    //       31.5× ⇒ 100× 属「实现相关的基线」，正是裁定 49 禁止的断言形态。
    //       10× 跨舍入路径稳健，且仍保住牙齿：坏实现的误差比容差高一个数量级
    //       以上 ⇒ **被同一容差挡住**；而 QR 实现比容差低 150× ⇒ 放行。
    std::vector<double> xNormal;
    if (NormalEquationsSolve(a, m, n, b, &xNormal)) {
        double numN = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double d = std::fabs(xNormal[static_cast<size_t>(i)] - xRef[i]);
            if (d > numN) {
                numN = d;
            }
        }
        const double ratio = numN / tolLs;
        std::printf("  DC-48 正规方程（双精度）误差 = %.6e = 容差的 %.1f×（须 > 10× ⇒ 被同一容差挡住）\n",
                    numN, ratio);
        XF_ASSERT_TRUE(ratio > 10.0);
    } else {
        XF_ASSERT_TRUE(false);
    }

    XfArena_Destroy(arena);
}

// ══ 用例 3：秩判据（DC-45）══════════════════════════════════════════════

void CaseRankDeficient()
{
    std::printf("-- 秩判据（DC-45）--\n");
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    // ── DS-5a `[[1,2],[2,4]]`：det ≡ 0（精确）⇒ 精确秩 1 ⇒ 秩亏 ──
    {
        const double a[4] = {1.0, 2.0, 2.0, 4.0};
        const double aBefore[4] = {1.0, 2.0, 2.0, 4.0};
        XfDenseQr* f = SentinelHandle();   // 哨兵（非 NULL）
        const XfStatus st = XfDense_QrFactor(arena, 2, 2, a, 2, &f);
        XF_ASSERT_ST(st, XF_LINALG_SINGULAR);
        // 失败不写出参：句柄仍是哨兵
        XF_ASSERT_TRUE(f == SentinelHandle());
        // 输入缓冲逐位不变
        XF_ASSERT_TRUE(std::memcmp(aBefore, a, sizeof(a)) == 0);
    }
    // ── DS-5b `[[1,2],[2,4+δ]]`（δ = 2⁻²⁰）：det = δ ≠ 0 ⇒ 精确秩 2 ──
    //     σ_min ≥ |det|/‖A‖_F = 1.907348e-07 ≫ rankTol = 1.776357e-15 ⇒ 不亏
    {
        const double delta = 9.5367431640625e-07;   // 2^-20
        const double a[4] = {1.0, 2.0, 2.0, 4.0 + delta};
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 2, 2, a, 2, &f));
        XF_ASSERT_TRUE(f != nullptr);
    }
    // ── DS-5c `[[1,2],[2+2⁻⁵⁰,4]]`：**不作断言**（判据文档 §DS-5c 明写
    //     「『精确相等』不可判定」，裁定 36）：精确秩是 2，而 σ_min = 3.97e-16
    //     < rankTol = 1.78e-15 ⇒ **阈值秩 1** ⇒ 契约给不出唯一期望码。
    //     此处只**记录实测**（阈值口径 ⇒ 报秩亏）以备复核。
    {
        const double a[4] = {1.0, 2.0, 2.0 + 8.881784197001252e-16, 4.0};
        XfDenseQr* f = SentinelHandle();
        const XfStatus st = XfDense_QrFactor(arena, 2, 2, a, 2, &f);
        std::printf("  DS-5c（边界例，不作断言）实测码 = %d（阈值口径 ⇒ 秩亏；精确秩为 2）\n",
                    static_cast<int>(st));
    }
    XfArena_Destroy(arena);
}

// ══ 用例 4：正交性代理（DC-46）══════════════════════════════════════════

void CaseOrthogonalityProxy()
{
    std::printf("-- 公共面正交性代理（DC-46）--\n");
    struct Set {
        const char* tag;
        std::vector<double> a;
        int64_t m;
        int64_t n;
    };
    std::vector<Set> sets;
    sets.push_back({"DS-1", MakeDs1(8), 8, 8});
    sets.push_back({"DS-2", MakeDs2(12), 12, 12});

    for (size_t s = 0; s < sets.size(); ++s) {
        const Set& st = sets[s];
        XfArena* arena = MakeArena();
        if (arena == nullptr) {
            XF_ASSERT_TRUE(false);
            return;
        }
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, st.m, st.n, st.a.data(), st.n, &f));
        if (f == nullptr) {
            XfArena_Destroy(arena);
            return;
        }
        // x = 判据文档的 x* 构造（确定性、无 RNG）：x*_i = (((3i+1) mod 7) − 3)/4
        std::vector<double> x(static_cast<size_t>(st.n), 0.0);
        for (int64_t i = 0; i < st.n; ++i) {
            x[static_cast<size_t>(i)] = static_cast<double>(((3 * i + 1) % 7) - 3) / 4.0;
        }
        std::vector<double> y(static_cast<size_t>(st.m), kSentinel);
        std::vector<double> z(static_cast<size_t>(st.n), kSentinel);
        XF_ASSERT_OK(XfDense_QrApply(f, st.m, st.n, x.data(), y.data()));
        XF_ASSERT_OK(XfDense_QrApplyT(f, st.m, st.n, y.data(), z.data()));
        double worst = 0.0;
        for (int64_t i = 0; i < st.n; ++i) {
            const double d = std::fabs(z[static_cast<size_t>(i)] - x[static_cast<size_t>(i)]);
            if (d > worst) {
                worst = d;
            }
        }
        // 容差：‖Qᵀ(Qx) − x‖ ≤ ‖QᵀQ − I‖·‖x‖ ⇒ 与 DCW-06 同阶 ⇒ 16·n·u
        const double tol = 16.0 * static_cast<double>(st.n) * kUnitRound;
        std::printf("  [%s] ‖Qᵀ(Qx) − x‖∞ = %.6e（容差 %.6e）\n", st.tag, worst, tol);
        XF_ASSERT_TRUE(worst <= tol);

        // **别名安全**（x 与 y 同缓冲）：先算进暂存再一次性写回 ⇒ 与分写**逐位相同**
        if (st.m == st.n) {
            std::vector<double> alias = x;
            XF_ASSERT_OK(XfDense_QrApply(f, st.m, st.n, alias.data(), alias.data()));
            bool same = true;
            for (int64_t i = 0; i < st.m; ++i) {
                if (!BitEq(alias[static_cast<size_t>(i)], y[static_cast<size_t>(i)])) {
                    same = false;
                }
            }
            XF_ASSERT_TRUE(same);
        }
        XfArena_Destroy(arena);
    }
}

// ══ 用例 5：欠定（DC-47）═════════════════════════════════════════════════

void CaseUnderdetermined()
{
    std::printf("-- 欠定（DC-47）--\n");
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    const double a[6] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    XfDenseQr* f = SentinelHandle();
    XF_ASSERT_ST(XfDense_QrFactor(arena, 2, 3, a, 3, &f), XF_LINALG_SHAPE);
    XF_ASSERT_TRUE(f == SentinelHandle());
    XfArena_Destroy(arena);
}

// ══ 用例 6：零维与 1×1（DC-49）══════════════════════════════════════════

void CaseZeroDimAndTiny()
{
    std::printf("-- 零维与 1×1（DC-49）--\n");
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    // ── 零维：空因子（不是错误）──
    {
        const double dummy = 0.0;
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 0, 0, &dummy, 0, &f));
        XF_ASSERT_TRUE(f != nullptr);
        int64_t gm = -1;
        int64_t gn = -1;
        const XfScalar* q = nullptr;
        const XfScalar* r = nullptr;
        XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
        XF_ASSERT_EQ(gm, 0);
        XF_ASSERT_EQ(gn, 0);
        // 接缝指针**恒非 NULL**（零维因子给 1 个占位元素；与 `DenseFactor.cpp` 同款）
        XF_ASSERT_TRUE(q != nullptr);
        XF_ASSERT_TRUE(r != nullptr);
        // 零阶求解：XF_OK，解向量逐位不变
        double x = kSentinel;
        XF_ASSERT_OK(XfDense_QrSolve(f, 0, &dummy, &x));
        XF_ASSERT_TRUE(BitEq(x, kSentinel));
        // 零阶施加：XF_OK，输出逐位不变
        double y = kSentinel;
        XF_ASSERT_OK(XfDense_QrApply(f, 0, 0, &dummy, &y));
        XF_ASSERT_TRUE(BitEq(y, kSentinel));
        XF_ASSERT_OK(XfDense_QrApplyT(f, 0, 0, &dummy, &y));
        XF_ASSERT_TRUE(BitEq(y, kSentinel));
    }
    // ── n == 0（m > 0）：仍是空因子 ──
    {
        const double dummy = 0.0;
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 3, 0, &dummy, 0, &f));
        XF_ASSERT_TRUE(f != nullptr);
        int64_t gm = -1;
        int64_t gn = -1;
        XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, nullptr, nullptr));
        XF_ASSERT_EQ(gm, 3);
        XF_ASSERT_EQ(gn, 0);
    }
    // ── 1×1：符号约定钉死（判据文档 DS-8）──
    //     a = −3 ⇒ R = 3、Q = −1（Q·R = −3 = a）；a = 4 ⇒ R = 4、Q = 1
    {
        const double neg[1] = {-3.0};
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 1, 1, neg, 1, &f));
        int64_t gm = -1;
        int64_t gn = -1;
        const XfScalar* q = nullptr;
        const XfScalar* r = nullptr;
        XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
        XF_ASSERT_NEAR(r[0], 3.0, 0.0);
        XF_ASSERT_NEAR(q[0], -1.0, 0.0);
        XF_ASSERT_NEAR(q[0] * r[0], -3.0, 0.0);
        // 1×1 求解：x = b / R
        const double b[1] = {-6.0};
        double x = kSentinel;
        XF_ASSERT_OK(XfDense_QrSolve(f, 1, b, &x));
        XF_ASSERT_NEAR(x, 2.0, 1e-15);
    }
    {
        const double pos[1] = {4.0};
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 1, 1, pos, 1, &f));
        int64_t gm = -1;
        int64_t gn = -1;
        const XfScalar* q = nullptr;
        const XfScalar* r = nullptr;
        XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
        XF_ASSERT_NEAR(r[0], 4.0, 0.0);
        XF_ASSERT_NEAR(q[0], 1.0, 0.0);
    }
    XfArena_Destroy(arena);
}

// ══ 用例 9：零维 m×0 因子的 Arena 尾部 canary（D-10 裁定 36）══════════════

/// canary 哨兵字节（0xA5：非 0 ⇒ 与越界写入的 0.0 必然可区分）
constexpr unsigned char kCanaryByte = 0xA5u;
/// canary 专用 Arena 的容量提示（须足够大 ⇒ 全部落在首块内 ⇒ 几何可反推）
constexpr size_t kCanaryArenaHint = 64u * 1024u;
/// canary 专用 Arena 的**探针**分配大小（用于反推块首地址）
constexpr size_t kCanaryProbeBytes = 64u;
/// canary 专用的**后续分配块**大小（越界写越过 64 字节对齐余量时会污染它）
constexpr size_t kCanaryNextBytes = 256u;

/// Arena 的**单块几何**（由一次探针分配反推；仅供 canary 判据内部使用）。
///
/// ⚠ **为什么必须反推**：Arena 的公共 API（`include/XF/Core/Mem.h`）**不暴露**
///   「剩余可用区」；块布局（块头 + 载荷）是 `src/Core/Service/Mem.cpp` 的实现
///   细节。而 `XfArena_Stat` 只给出 `used`（块内已用字节偏移）与 `capacity`
///   （块总字节）⇒ 探针分配落在块内偏移 `off` 上 ⇒ `used = off + 探针大小`
///   ⇒ `off = used − 探针大小` ⇒ **块首 = 探针地址 − off**。
///   ⚠ 前提：**只有一个块**（`blockNums == 1`）——此时 `used` / `capacity`
///   描述的就是那一个块，且 `capacity` 是该块的**总字节数**（含块头）
///   ⇒ 块首 + capacity 恰是宿主分配块的末字节（写哨兵不会越出宿主块）。
struct ArenaGeometry {
    unsigned char* base;   ///< 块首地址
    size_t capacity;       ///< 块总字节数
};

/// 造一个**单块** Arena 并反推其几何。
/// @return false = 造不出单块 Arena（几何不可反推 ⇒ 调用方不得下 canary 判据）
bool MakeArenaGeometry(XfArena** arena, ArenaGeometry* geo)
{
    *arena = nullptr;
    if (XfArena_Create(kCanaryArenaHint, arena) != XF_OK || *arena == nullptr) {
        return false;
    }
    void* probe = nullptr;
    if (XfArena_Alloc(*arena, kCanaryProbeBytes, &probe) != XF_OK || probe == nullptr) {
        XfArena_Destroy(*arena);
        *arena = nullptr;
        return false;
    }
    XfArenaStat st;
    if (XfArena_Stat(*arena, &st) != XF_OK || st.blockNums != 1) {
        XfArena_Destroy(*arena);
        *arena = nullptr;
        return false;
    }
    // 探针的块内偏移 = used − 探针大小 ⇒ 块首 = 探针地址 − 该偏移
    geo->base = static_cast<unsigned char*>(probe) - (st.used - kCanaryProbeBytes);
    geo->capacity = st.capacity;
    return true;
}

/// 零维 m×0 因子：`QrApply` ⇒ `y` 逐位 +0.0，且 **Arena 尾部未被越界写**。
///
/// ⚠ **为什么 m 必须卡在临界点上**（裁定 36 的教训）：缺陷版的 `work` 暂存
///   只给 1 个占位元素，而 `QrApply`（m > 0、n == 0）要写 `work[0..m−1]`
///   ⇒ **m == 1 恰好占满那 1 个元素 ⇒ 内存安全 ⇒ 掩盖越界**；
///   **m ≥ 2 才会越界写进 Arena 尾部** ⇒ 判据只取 m == 1 等于没钉住。
///   ⇒ 本函数对 m == 1（对照点）与 m ≥ 2（暴露点）**都**跑。
void CheckZeroDimApplyCanary(int64_t m)
{
    XfArena* arena = nullptr;
    ArenaGeometry geo;
    if (!MakeArenaGeometry(&arena, &geo)) {
        XF_ASSERT_TRUE(false);
        return;
    }
    // ── 因子：m×0 空因子（m > 0 ⇒ 瘦形 Q 有 m 行、0 列；**不是错误**）──
    const double dummy = 0.0;
    XfDenseQr* f = nullptr;
    XF_ASSERT_OK(XfDense_QrFactor(arena, m, 0, &dummy, 0, &f));
    if (f == nullptr) {
        XfArena_Destroy(arena);
        return;
    }
    int64_t gm = -1;
    int64_t gn = -1;
    XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, nullptr, nullptr));
    XF_ASSERT_EQ(gm, m);
    XF_ASSERT_EQ(gn, 0);

    // ── 因子分配完成后的 Arena 几何：尾部剩余区自 `work` 缓冲末尾起算 ──
    //    ⚠ 零维分支的分配次序是「因子头 → q 占位 → r 占位 → work 暂存」
    //      ⇒ `work` 是**最后一次**分配 ⇒ `used` 恰为 work 缓冲的末尾。
    XfArenaStat st;
    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    XF_ASSERT_EQ(static_cast<int64_t>(st.blockNums), 1);
    XF_ASSERT_EQ(static_cast<int64_t>(st.capacity), static_cast<int64_t>(geo.capacity));  // 未触发增长
    XF_ASSERT_TRUE(st.used < st.capacity);   // 尾部非空（可写哨兵）
    const size_t tailBytes = st.capacity - st.used;
    unsigned char* tail = geo.base + st.used;
    // ── 尾部填哨兵（**必须在施加之前**）：越界写会改写它 ──
    std::memset(tail, kCanaryByte, tailBytes);
    // ── 后续分配块（同一 Arena）：越界写若越过 64 字节对齐余量会污染它 ──
    void* next = nullptr;
    XF_ASSERT_OK(XfArena_Alloc(arena, kCanaryNextBytes, &next));
    XF_ASSERT_TRUE(next != nullptr);
    const bool nextInside = (next != nullptr) &&
                            (static_cast<unsigned char*>(next) >= tail) &&
                            (static_cast<unsigned char*>(next) + kCanaryNextBytes <= tail + tailBytes);
    XF_ASSERT_TRUE(nextInside);   // 后续块须落在被哨兵覆盖的区内（未触发增长）

    // ── 施加：内维 n == 0 ⇒ 契约 rev5 要求 `y ← +0.0`（写零向量）──
    std::vector<double> y(static_cast<size_t>(m), kSentinel);
    XF_ASSERT_OK(XfDense_QrApply(f, m, 0, &dummy, y.data()));
    for (int64_t i = 0; i < m; ++i) {
        XF_ASSERT_TRUE(BitEq(y[static_cast<size_t>(i)], 0.0));    // 逐位 +0.0
        XF_ASSERT_FALSE(std::signbit(y[static_cast<size_t>(i)]));  // 不是 −0.0
    }

    // ── Arena 尾部复验：逐位未被改写（越界写 ⇒ 哨兵被 0.0 覆盖）──
    size_t bad = tailBytes;
    for (size_t k = 0; k < tailBytes; ++k) {
        if (tail[k] != kCanaryByte) {
            bad = k;
            break;
        }
    }
    // ── 后续分配块复验（同一哨兵口径；越界写越过对齐余量时污染它）──
    bool nextOk = nextInside;
    if (nextOk) {
        const unsigned char* nb = static_cast<const unsigned char*>(next);
        for (size_t k = 0; k < kCanaryNextBytes; ++k) {
            if (nb[k] != kCanaryByte) {
                nextOk = false;
                break;
            }
        }
    }
    const long long nextOff = (next != nullptr)
                                  ? static_cast<long long>(static_cast<unsigned char*>(next) - geo.base)
                                  : -1LL;
    std::printf("  m=%2lld：canary 尾部 %zu 字节（work 末尾偏移 %zu，后续块偏移 %lld）⇒ %s\n",
                static_cast<long long>(m), tailBytes, st.used, nextOff,
                (bad == tailBytes) ? "未被改写" : "**被改写**");
    XF_ASSERT_TRUE(bad == tailBytes);
    XF_ASSERT_TRUE(nextOk);
    XfArena_Destroy(arena);
}

void CaseZeroDimCanary()
{
    std::printf("-- 零维 m×0 因子：y 逐位 +0.0 + Arena 尾部 canary（裁定 36）--\n");
    // m == 1 是**对照点**（「占位 1 项」的合法边界）：不越界 ⇒ canary 必绿
    // （缺陷版下它同样绿 ⇒ 正是它当初**掩盖**了越界 ⇒ 判据不能只取 m == 1）。
    CheckZeroDimApplyCanary(1);
    // m ≥ 2 才是**缺陷暴露点**（缺陷版 ⇒ 越界写进 Arena 尾部 ⇒ canary 变红）。
    CheckZeroDimApplyCanary(2);
    CheckZeroDimApplyCanary(4);
    CheckZeroDimApplyCanary(16);

    // ── `QrApplyT` 的内维 0（m == 0 && n > 0）：公共面**不可达**（欠定）──
    //   契约 rev5：`QrFactor(0, n)` 是欠定 ⇒ `XF_LINALG_SHAPE` 且因子为 `NULL`
    //   ⇒ 调用方拿不到可施加的因子 ⇒ 该分支永不可达（故无须写 canary）。
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    const double a[4] = {1.0, 2.0, 3.0, 4.0};
    XfDenseQr* f = nullptr;                 // 出参初值 = NULL
    XF_ASSERT_ST(XfDense_QrFactor(arena, 0, 4, a, 4, &f), XF_LINALG_SHAPE);
    XF_ASSERT_TRUE(f == nullptr);           // 失败不写出参 ⇒ 仍为 NULL
    XfArena_Destroy(arena);
}

// ══ 用例 7：确定性（DC-50）══════════════════════════════════════════════

void CaseDeterminism()
{
    std::printf("-- 确定性（DC-50）--\n");
    const std::vector<double> a = MakeDs1(8);
    const int64_t m = 8;
    const int64_t n = 8;
    std::vector<double> b(static_cast<size_t>(m), 0.0);
    for (int64_t i = 0; i < m; ++i) {
        b[static_cast<size_t>(i)] = static_cast<double>(((5 * i + 3) % 11) - 5);
    }
    std::vector<double> q1;
    std::vector<double> r1;
    std::vector<double> q2;
    std::vector<double> r2;
    std::vector<double> x1;
    std::vector<double> x2;
    for (int pass = 0; pass < 2; ++pass) {
        XfArena* arena = MakeArena();
        if (arena == nullptr) {
            XF_ASSERT_TRUE(false);
            return;
        }
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, m, n, a.data(), n, &f));
        if (f == nullptr) {
            XfArena_Destroy(arena);
            return;
        }
        int64_t gm = -1;
        int64_t gn = -1;
        const XfScalar* q = nullptr;
        const XfScalar* r = nullptr;
        XF_ASSERT_OK(XfDense_QrFactors(f, &gm, &gn, &q, &r));
        std::vector<double>& qq = (pass == 0) ? q1 : q2;
        std::vector<double>& rr = (pass == 0) ? r1 : r2;
        qq.assign(q, q + static_cast<size_t>(m) * static_cast<size_t>(n));
        rr.assign(r, r + static_cast<size_t>(n) * static_cast<size_t>(n));
        std::vector<double>& xx = (pass == 0) ? x1 : x2;
        xx.assign(static_cast<size_t>(n), kSentinel);
        XF_ASSERT_OK(XfDense_QrSolve(f, n, b.data(), xx.data()));
        XfArena_Destroy(arena);
    }
    XF_ASSERT_TRUE(std::memcmp(q1.data(), q2.data(), q1.size() * sizeof(double)) == 0);
    XF_ASSERT_TRUE(std::memcmp(r1.data(), r2.data(), r1.size() * sizeof(double)) == 0);
    XF_ASSERT_TRUE(std::memcmp(x1.data(), x2.data(), x1.size() * sizeof(double)) == 0);
}

// ══ 用例 8：失败矩阵逐码 ═══════════════════════════════════════════════

void CaseNegativePaths()
{
    std::printf("-- 失败矩阵逐码 --\n");
    XfArena* arena = MakeArena();
    if (arena == nullptr) {
        XF_ASSERT_TRUE(false);
        return;
    }
    const std::vector<double> a = MakeDs1(4);
    const int64_t m = 4;
    const int64_t n = 4;

    // ── XfDense_QrFactor 的负路径 ──
    {
        XfDenseQr* f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(nullptr, m, n, a.data(), n, &f), XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());

        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, m, n, a.data(), n, nullptr), XF_BAD_PARAM);

        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, -1, n, a.data(), n, &f), XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());

        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, m, -1, a.data(), n, &f), XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());

        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, m, n, nullptr, n, &f), XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());

        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, m, n, a.data(), n - 1, &f), XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());

        // 维数上界（裁定 54）：超过 INT32_MAX ⇒ BAD_PARAM，不静默截断
        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, static_cast<int64_t>(INT32_MAX) + 1, n, a.data(), n, &f),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());
        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, m, static_cast<int64_t>(INT32_MAX) + 1, a.data(), n, &f),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(f == SentinelHandle());

        // 欠定 ⇒ SHAPE
        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, 2, 3, a.data(), 3, &f), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(f == SentinelHandle());

        // 非有限输入 ⇒ OVERFLOW（且不出参）
        {
            std::vector<double> nanA = a;
            nanA[5] = std::nan("");
            f = SentinelHandle();
            XF_ASSERT_ST(XfDense_QrFactor(arena, m, n, nanA.data(), n, &f), XF_OVERFLOW);
            XF_ASSERT_TRUE(f == SentinelHandle());
            std::vector<double> infA = a;
            infA[3] = HUGE_VAL;
            f = SentinelHandle();
            XF_ASSERT_ST(XfDense_QrFactor(arena, m, n, infA.data(), n, &f), XF_OVERFLOW);
            XF_ASSERT_TRUE(f == SentinelHandle());
        }

        // 字节数溢出（维数合法但装不下）⇒ OOM（不静默截断、不越界写）
        // ⚠ lda 须 ≥ n（否则先命中「lda 不足 ⇒ BAD_PARAM」这条参数判据）——
        //   本例要测的是**尺寸合法但字节数溢出**这一条。
        f = SentinelHandle();
        XF_ASSERT_ST(XfDense_QrFactor(arena, static_cast<int64_t>(INT32_MAX),
                                       static_cast<int64_t>(INT32_MAX), a.data(),
                                       static_cast<int64_t>(INT32_MAX), &f),
                     XF_OOM);
        XF_ASSERT_TRUE(f == SentinelHandle());
    }

    // ── XfDense_QrSolve / QrApply / QrApplyT 的负路径 ──
    {
        XfDenseQr* f = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, m, n, a.data(), n, &f));
        if (f == nullptr) {
            XfArena_Destroy(arena);
            return;
        }
        std::vector<double> b(static_cast<size_t>(m), 1.0);
        std::vector<double> x(static_cast<size_t>(n), kSentinel);

        x[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrSolve(nullptr, n, b.data(), x.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(x[0], kSentinel));

        x[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrSolve(f, -1, b.data(), x.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(x[0], kSentinel));

        x[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrSolve(f, n, nullptr, x.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(x[0], kSentinel));

        x[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrSolve(f, n, b.data(), nullptr), XF_BAD_PARAM);

        x[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrSolve(f, n - 1, b.data(), x.data()), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(BitEq(x[0], kSentinel));

        // 维数上界（裁定 54）：超 INT32_MAX ⇒ BAD_PARAM（不静默截断）
        x[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrSolve(f, static_cast<int64_t>(INT32_MAX) + 1, b.data(), x.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(x[0], kSentinel));

        {
            std::vector<double> nanB = b;
            nanB[2] = std::nan("");
            x[0] = kSentinel;
            XF_ASSERT_ST(XfDense_QrSolve(f, n, nanB.data(), x.data()), XF_OVERFLOW);
            XF_ASSERT_TRUE(BitEq(x[0], kSentinel));
        }

        // 施加类：形状错配 ⇒ SHAPE，且输出保持原值
        std::vector<double> y(static_cast<size_t>(m), kSentinel);
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(f, m + 1, n, b.data(), y.data()), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(f, m, n + 1, b.data(), y.data()), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(nullptr, m, n, b.data(), y.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(f, m, n, nullptr, y.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(f, m, n, b.data(), nullptr), XF_BAD_PARAM);
        // 维数上界（裁定 54）
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(f, static_cast<int64_t>(INT32_MAX) + 1, n, b.data(), y.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        y[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApply(f, m, static_cast<int64_t>(INT32_MAX) + 1, b.data(), y.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        {
            std::vector<double> nanX = b;
            nanX[1] = std::nan("");
            y[0] = kSentinel;
            XF_ASSERT_ST(XfDense_QrApply(f, m, n, nanX.data(), y.data()), XF_OVERFLOW);
            XF_ASSERT_TRUE(BitEq(y[0], kSentinel));
        }

        std::vector<double> z(static_cast<size_t>(n), kSentinel);
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(f, m + 1, n, b.data(), z.data()), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(f, m, n + 1, b.data(), z.data()), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(nullptr, m, n, b.data(), z.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(f, m, n, nullptr, z.data()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(f, m, n, b.data(), nullptr), XF_BAD_PARAM);
        // 维数上界（裁定 54）
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(f, static_cast<int64_t>(INT32_MAX) + 1, n, b.data(), z.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        z[0] = kSentinel;
        XF_ASSERT_ST(XfDense_QrApplyT(f, m, static_cast<int64_t>(INT32_MAX) + 1, b.data(), z.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        {
            std::vector<double> nanX = b;
            nanX[0] = std::nan("");
            z[0] = kSentinel;
            XF_ASSERT_ST(XfDense_QrApplyT(f, m, n, nanX.data(), z.data()), XF_OVERFLOW);
            XF_ASSERT_TRUE(BitEq(z[0], kSentinel));
        }

        // 层内接缝的负路径
        XF_ASSERT_ST(XfDense_QrFactors(nullptr, nullptr, nullptr, nullptr, nullptr), XF_BAD_PARAM);
    }
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出（docs/DEFECTS/D-01 §D-01-C）
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 稠密 QR 族对账 ==\n");
    CaseWhiteBox();
    CaseLeastSquares();
    CaseRankDeficient();
    CaseOrthogonalityProxy();
    CaseUnderdetermined();
    CaseZeroDimAndTiny();
    CaseZeroDimCanary();
    CaseDeterminism();
    CaseNegativePaths();
    XfTest::Report("LinalgDenseQr");
    return XfTest::FailCount();
}
