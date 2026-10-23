/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestIter.cpp
 *  模块:   tests / unit / linalg（L2 Krylov 族迭代器）
 *  职责:   验收 `Linalg/Iter.h` 冻结契约：PCG 正路径与独立 oracle 对账、
 *          失败矩阵逐码、确定性（逐位 + 跨进程）、数据退化防线
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **独立 oracle 是本文件的地基**（DEFECTS README 经验 2：自己写的探针
 *      会替自己的 bug 作证）：① 稠密朴素 Cholesky（SPD 主 oracle）；② 测试内
 *      现写的 CSR SpMV（**对称补全**——对称矩阵只存下三角，oracle 必须用
 *      完整算子）；③ 稠密朴素 CG（第二重 oracle，与被测实现不同代码路径）；
 *      ④ cond∞（作 cond₂ 的**上界**）；⑤ FNV-1a 摘要（跨进程稳定）；⑥ 固定
 *      整数数据（**无 RNG**）。
 *      **数据退化防线先于误差断言**（经验 5）：先独立算条件数并断言 cond∞ <
 *      1e3，再断言解的误差；且**迭代数类判据一律用非特征向量**（5 点
 *      Laplacian 的 sin 模态作 x* 会让 CG 一步收敛）。
 *      **容差全部有来源**：前向误差上界 = cond₂(A)·（相对残差 + 递推舍入地板）
 *      （D-08 裁定 12：报告指标是后向误差 ⇒ 前向误差须乘条件数裕度）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/iter、xf/linalg/sparse、xf/linalg/precond、xf/core/field、
 *          xf/core/mem
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（ITER-IMPL 的验收测试）
 *      2026-10-20  rev2  **ILU-SYM-GATE**（D-08 裁定 33 ③ / 裁定 34）：
 *                        用例 C 与用例 D 里「对称**声明**的矩阵上构造 ILU 族」
 *                        这条路被 γ 门拒（`Create` 返
 *                        `XF_LINALG_PRECOND_APPLIC`）⇒ 改用**同一份存储 +
 *                        一般声明**的矩阵（`matGen`）构造 ILU 预条件器。
 *                        ⚠ **判据是迁移，不是删除**：① 裁定 27 的**对称性探针**
 *                        （`M⁻¹` 不对称度）数值**逐位不变**（ILU 分解层**不读**
 *                        对称性声明 ⇒ 同一存储下 M⁻¹ 相同）；② PCG 侧的
 *                        **快失败**断言（`PRECOND_APPLIC` / 0 次迭代 / 解逐位
 *                        不变）**一条未改**；③ 其余族的构造、求解与残差对账
 *                        **一条未改**（`mat` 与求解路径均未动）。
 *============================================================================*/
#include "XF/Linalg/Iter.h"

#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Linalg/Precond.h"
#include "XF/Linalg/Sparse.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

// ══ 前置条件判码宏（与 TestSolve.cpp 同款）═══════════════════════════════
//
// ⚠ 前置条件失败即**中止本用例**：句柄仍是 `XF_HANDLE_NULL` 时继续跑，后面
//   每个入口只会报同一个码，**真因被盖住**（DEFECTS README 经验 2）。
// ⚠ 宏内含 `return`，**只能**用在返回 `void` 的用例函数体内。
#define XF_REQUIRE_ST(label, st)                                                 \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const XfStatus xf_st = (st);                                             \
        if (xf_st != XF_OK) {                                                    \
            ::XfTest::Fail(__FILE__, __LINE__, label " == XF_OK");               \
            std::printf("       got=%d (%s) -- 前置条件不成立, 中止本用例\n",    \
                        static_cast<int>(xf_st), XfStatus_Text(xf_st));          \
            return;                                                              \
        }                                                                        \
    } while (0)

/// 双精度机器 epsilon（IEEE-754 双精度：2⁻⁵²）。
constexpr double kEps = 2.220446049250313e-16;

/// 失败路径的哨兵（**不用 NaN**：NaN 让"逐位相同"的比较失去意义）。
constexpr double kSentinel = -1.0e30;

/// 报告 `structSize` 的哨兵（**刻意用非 sizeof 的值**）：它是**调用方写的
/// ABI 版本门**，本入口**只清数据字段、不改写它** ⇒ 用一个"实现不可能写出
/// 的值"才能证明"实现没碰它"（若用 sizeof，写与不写都过）。
constexpr int32_t kReportSizeSentinel = 0x5A5A;

/// 相对残差容差的默认回显值（与 `Sparse.h` / `Math/Value.h` 同源）。
constexpr double kDefaultTol = 1e-8;

// ══ 独立 oracle（**不引用被测实现的任何中间量**）═════════════════════════

/// 稠密朴素 Cholesky（就地分解下三角：A = L·Lᵀ）。
/// @return false = 不是正定（对角出现非正）
bool DenseCholesky(std::vector<double>& a, int64_t n)
{
    for (int64_t j = 0; j < n; ++j) {
        double s = a[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(j)];
        for (int64_t k = 0; k < j; ++k) {
            const double v = a[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(k)];
            s -= v * v;
        }
        if (!(s > 0.0)) {
            return false;
        }
        const double d = std::sqrt(s);
        a[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(j)] = d;
        for (int64_t i = j + 1; i < n; ++i) {
            double t = a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            for (int64_t k = 0; k < j; ++k) {
                t -= a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] *
                     a[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(k)];
            }
            a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] = t / d;
        }
    }
    return true;
}

/// 稠密 Cholesky 解：前代 L·y = b、回代 Lᵀ·x = y。
/// @param[in] chol 已就地分解的稠密矩阵（下三角为 L）
bool DenseCholeskySolve(const std::vector<double>& chol, int64_t n,
                         const std::vector<double>& b, std::vector<double>& x)
{
    std::vector<double> y(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = b[static_cast<size_t>(i)];
        for (int64_t k = 0; k < i; ++k) {
            s -= chol[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] *
                 y[static_cast<size_t>(k)];
        }
        const double d = chol[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)];
        if (!(d > 0.0)) {
            return false;
        }
        y[static_cast<size_t>(i)] = s / d;
    }
    x.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = y[static_cast<size_t>(i)];
        for (int64_t k = i + 1; k < n; ++k) {
            s -= chol[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(i)] *
                 x[static_cast<size_t>(k)];
        }
        const double d = chol[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)];
        if (!(d > 0.0)) {
            return false;
        }
        x[static_cast<size_t>(i)] = s / d;
    }
    return true;
}

/// 稠密朴素高斯消元（**部分主元**）解 A·x = b（a 就地分解，b 就地得解）。
bool DenseGaussPivot(std::vector<double>& a, std::vector<double>& b, int64_t n)
{
    for (int64_t k = 0; k < n; ++k) {
        int64_t piv = k;
        double best = std::fabs(a[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const double v = std::fabs(a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)]);
            if (v > best) {
                best = v;
                piv = i;
            }
        }
        if (!(best > 0.0)) {
            return false;
        }
        if (piv != k) {
            for (int64_t j = 0; j < n; ++j) {
                const size_t a0 = static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j);
                const size_t a1 = static_cast<size_t>(piv) * static_cast<size_t>(n) + static_cast<size_t>(j);
                const double tmp = a[a0];
                a[a0] = a[a1];
                a[a1] = tmp;
            }
            const double tb = b[static_cast<size_t>(k)];
            b[static_cast<size_t>(k)] = b[static_cast<size_t>(piv)];
            b[static_cast<size_t>(piv)] = tb;
        }
        const double pivVal = a[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(k)];
        for (int64_t i = k + 1; i < n; ++i) {
            const double f = a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] / pivVal;
            a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(k)] = f;
            for (int64_t j = k + 1; j < n; ++j) {
                a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] -=
                    f * a[static_cast<size_t>(k) * static_cast<size_t>(n) + static_cast<size_t>(j)];
            }
            b[static_cast<size_t>(i)] -= f * b[static_cast<size_t>(k)];
        }
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = b[static_cast<size_t>(i)];
        for (int64_t j = i + 1; j < n; ++j) {
            s -= a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] *
                 b[static_cast<size_t>(j)];
        }
        b[static_cast<size_t>(i)] = s / a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)];
    }
    return true;
}

/// cond₂ 的**上界** cond∞ = ‖A‖∞·‖A⁻¹‖∞（‖·‖₂ ≤ ‖·‖∞ ⇒ cond₂ ≤ cond∞）。
double CondInfBound(const std::vector<double>& a, int64_t n)
{
    double amax = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += std::fabs(a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)]);
        }
        if (s > amax) {
            amax = s;
        }
    }
    double imax = 0.0;
    for (int64_t j = 0; j < n; ++j) {
        std::vector<double> acopy = a;
        std::vector<double> e(static_cast<size_t>(n), 0.0);
        e[static_cast<size_t>(j)] = 1.0;
        if (!DenseGaussPivot(acopy, e, n)) {
            return 1e300;
        }
        double s = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            s += std::fabs(e[static_cast<size_t>(i)]);
        }
        if (s > imax) {
            imax = s;
        }
    }
    return amax * imax;
}

/// 稠密 SpMV（oracle 侧；行主序稠密阵）。
void DenseSpMV(const std::vector<double>& a, int64_t n, const std::vector<double>& x,
               std::vector<double>& y)
{
    y.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += a[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)] *
                 x[static_cast<size_t>(j)];
        }
        y[static_cast<size_t>(i)] = s;
    }
}

/// 测试内现写的 CSR SpMV（**对称补全**）：对称矩阵只存下三角 ⇒ 算子是
/// 补全后的完整对称阵（⚠ 用存储半边当 oracle 会"解错一半还看起来对"）。
void CsrSpMVsym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                int64_t n, const double* x, double* y)
{
    for (int64_t i = 0; i < n; ++i) {
        y[i] = 0.0;
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t t = rowPtr[i]; t < rowPtr[i + 1]; ++t) {
            const int64_t j = colIdx[t];
            const double v = val[t];
            y[i] += v * x[j];
            if (j != i) {
                y[j] += v * x[i];   // 对称补全：另一半由镜像贡献
            }
        }
    }
}

/// 朴素共轭梯度（**第二重 oracle**：无预条件、无缩放、纯递推残差 ⇒ 与被测
/// 实现不共源）。
/// @return 实际迭代次数
int64_t NaiveCG(const std::vector<double>& a, int64_t n, const std::vector<double>& b,
                std::vector<double>& x, int64_t maxIter, double tol)
{
    std::vector<double> r(static_cast<size_t>(n), 0.0);
    std::vector<double> p(static_cast<size_t>(n), 0.0);
    std::vector<double> q(static_cast<size_t>(n), 0.0);
    std::vector<double> ax(static_cast<size_t>(n), 0.0);
    x.assign(static_cast<size_t>(n), 0.0);
    double bnorm = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        bnorm += b[static_cast<size_t>(i)] * b[static_cast<size_t>(i)];
    }
    bnorm = std::sqrt(bnorm);
    DenseSpMV(a, n, x, ax);
    for (int64_t i = 0; i < n; ++i) {
        r[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
        p[static_cast<size_t>(i)] = r[static_cast<size_t>(i)];
    }
    double rho = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        rho += r[static_cast<size_t>(i)] * r[static_cast<size_t>(i)];
    }
    int64_t iter = 0;
    for (iter = 1; iter <= maxIter; ++iter) {
        DenseSpMV(a, n, p, q);
        double pq = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            pq += p[static_cast<size_t>(i)] * q[static_cast<size_t>(i)];
        }
        if (!(pq > 0.0)) {
            return iter - 1;
        }
        const double alpha = rho / pq;
        for (int64_t i = 0; i < n; ++i) {
            x[static_cast<size_t>(i)] += alpha * p[static_cast<size_t>(i)];
            r[static_cast<size_t>(i)] -= alpha * q[static_cast<size_t>(i)];
        }
        double rn = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            rn += r[static_cast<size_t>(i)] * r[static_cast<size_t>(i)];
        }
        rn = std::sqrt(rn);
        if (bnorm > 0.0 && (rn / bnorm) <= tol) {
            return iter;
        }
        double rhoNew = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            rhoNew += r[static_cast<size_t>(i)] * r[static_cast<size_t>(i)];
        }
        const double beta = rhoNew / rho;
        for (int64_t i = 0; i < n; ++i) {
            p[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] + beta * p[static_cast<size_t>(i)];
        }
        rho = rhoNew;
    }
    return maxIter;
}

/// FNV-1a 64 摘要（跨进程稳定；`std::hash` 不保证 ⇒ 不用）。
uint64_t Fnv1a64(const void* data, size_t len)
{
    const unsigned char* p = static_cast<const unsigned char*>(data);
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint64_t>(p[i]);
        h *= 1099511628211ull;
    }
    return h;
}

/// 固定整数数据（**不用 rand/mt19937**：实现相关 ⇒ 不可复现）。
///
/// ⚠ **刻意避开三角函数的整周期模态**：5 点 Laplacian 的 sin 模态作 x* 会让
///   CG **一步收敛** ⇒ 迭代数类判据必须用**非特征向量**（经验 5：数据退化）。
void FixedVector(int64_t n, uint64_t seed, std::vector<double>& out)
{
    out.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        const uint64_t v = (static_cast<uint64_t>(i) * 37ull + seed * 11ull + 7ull) % 23ull;
        out[static_cast<size_t>(i)] = 1.0 + static_cast<double>(v) / 7.0;
    }
}

// ══ 测试基（稀疏模式 + 独立稠密副本）════════════════════════════════════

/// 稀疏矩阵的三件套：行指针 / 列索引 / 数值（**对称族只存下三角**）。
struct Sparse {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
    int64_t n = 0;
};

/// 二维五点 Laplacian（对称，**下三角存储**）+ 独立稠密副本。
///
/// ⚠ 稠密副本由**坐标公式**独立填出（不看 colIdx）⇒ 稠密侧与稀疏侧不共享
///   任何代码路径 ⇒ 对拍是"对拍"而非"自证"。
/// @param[in] scale 对角附加量（>0 ⇒ 良态；0 ⇒ 纯 Laplacian，条件数 ~k⁴）
void MakeLaplacian2D(int32_t k, double scale, Sparse* sp, std::vector<double>* dense)
{
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    sp->n = n;
    sp->rowPtr.push_back(0);
    dense->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int64_t me = static_cast<int64_t>(j) * static_cast<int64_t>(k) + static_cast<int64_t>(i);
            // ⚠ 行内列索引必须**升序**：上 (me−k) < 左 (me−1) < 对角 (me)
            if (j > 0) {
                const int64_t c = me - static_cast<int64_t>(k);
                sp->colIdx.push_back(static_cast<int32_t>(c));
                sp->val.push_back(-1.0);
                (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(c)] = -1.0;
                (*dense)[static_cast<size_t>(c) * static_cast<size_t>(n) + static_cast<size_t>(me)] = -1.0;
            }
            if (i > 0) {
                const int64_t c = me - 1;
                sp->colIdx.push_back(static_cast<int32_t>(c));
                sp->val.push_back(-1.0);
                (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(c)] = -1.0;
                (*dense)[static_cast<size_t>(c) * static_cast<size_t>(n) + static_cast<size_t>(me)] = -1.0;
            }
            sp->colIdx.push_back(static_cast<int32_t>(me));
            sp->val.push_back(4.0 + scale);
            (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(me)] = 4.0 + scale;
            sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
        }
    }
}

/// 一维三对角 Laplacian（对称，**下三角存储**）+ 独立稠密副本。
void MakeTridiag1D(int64_t n, double scale, Sparse* sp, std::vector<double>* dense)
{
    sp->n = n;
    sp->rowPtr.push_back(0);
    dense->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        if (i > 0) {
            sp->colIdx.push_back(static_cast<int32_t>(i - 1));
            sp->val.push_back(-1.0);
            (*dense)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i - 1)] = -1.0;
            (*dense)[static_cast<size_t>(i - 1) * static_cast<size_t>(n) + static_cast<size_t>(i)] = -1.0;
        }
        sp->colIdx.push_back(static_cast<int32_t>(i));
        sp->val.push_back(2.0 + scale);
        (*dense)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)] = 2.0 + scale;
        sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
    }
}

/// 对称 2×2（**下三角存储**）+ 独立稠密副本（用于不定矩阵的 breakdown 用例）。
void MakeIndef2x2(Sparse* sp, std::vector<double>* dense)
{
    sp->n = 2;
    sp->rowPtr.push_back(0);
    dense->assign(4, 0.0);
    sp->colIdx.push_back(0);
    sp->val.push_back(1.0);
    sp->rowPtr.push_back(1);
    sp->colIdx.push_back(0);
    sp->val.push_back(2.0);
    sp->colIdx.push_back(1);
    sp->val.push_back(1.0);
    sp->rowPtr.push_back(3);
    (*dense)[0] = 1.0;
    (*dense)[1] = 2.0;
    (*dense)[2] = 2.0;
    (*dense)[3] = 1.0;
}

/// 一般（全存储）矩阵：非对称 ⇒ PCG 的算法前提不满足。
void MakeGeneral3x3(Sparse* sp, std::vector<double>* dense)
{
    sp->n = 3;
    sp->rowPtr.push_back(0);
    dense->assign(9, 0.0);
    sp->colIdx.push_back(0);
    sp->val.push_back(4.0);
    sp->rowPtr.push_back(1);
    sp->colIdx.push_back(0);
    sp->val.push_back(1.0);
    sp->colIdx.push_back(1);
    sp->val.push_back(4.0);
    sp->colIdx.push_back(2);
    sp->val.push_back(0.5);
    sp->rowPtr.push_back(4);
    sp->colIdx.push_back(1);
    sp->val.push_back(2.0);
    sp->colIdx.push_back(2);
    sp->val.push_back(4.0);
    sp->rowPtr.push_back(6);
    (*dense)[0] = 4.0;
    (*dense)[1] = 1.0;
    (*dense)[2] = 0.5;
    (*dense)[4] = 4.0;
    (*dense)[5] = 2.0;
    (*dense)[8] = 4.0;
}

/// 对角矩阵（对称，**下三角存储**）：用于制造"迭代中出现非有限值"。
void MakeDiag(int64_t n, double diagValue, Sparse* sp, std::vector<double>* dense)
{
    sp->n = n;
    sp->rowPtr.push_back(0);
    dense->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        sp->colIdx.push_back(static_cast<int32_t>(i));
        sp->val.push_back(diagValue);
        (*dense)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)] = diagValue;
        sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
    }
}

// ══ 装配辅助 ═════════════════════════════════════════════════════════════

/// 按稀疏模式建矩阵并装配数值
XfStatus BuildMat(XfArena* arena, const Sparse& sp, XfMatSymmetry sym, XfMat* out)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = sym;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = sp.n;
    desc.rowPtrNums = sp.n + 1;
    desc.colIdxNums = static_cast<int64_t>(sp.colIdx.size());
    desc.rowPtr = sp.rowPtr.data();
    desc.colIdx = sp.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    XfStatus st = XfMat_CreatePattern(arena, &desc, out);
    if (st != XF_OK) {
        return st;
    }
    void* data = nullptr;
    st = XfMat_Data(*out, &data);
    if (st != XF_OK) {
        return st;
    }
    std::memcpy(data, sp.val.data(), sp.val.size() * sizeof(double));
    return XfMat_Assemble(*out, 0);
}

/// 造一个绑定了缓冲的场句柄
XfField MakeField(uint64_t slot, void* buf, int64_t nums, XfValueKind kind = XF_VALUE_F64)
{
    const XfField h = XF_MAKE_HANDLE(1u, slot, 1u);
    XfField_BindData(h, buf, nums, kind);
    return h;
}

/// 迭代选项（`structSize` 是 ABI 版本门，必须正确填）。
XfIterOpts MakeOpts(XfSolverKind kind, int32_t iterativeMax, double iterativeTol,
                    int32_t initPolicy)
{
    XfIterOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfIterOpts));
    o.kind = kind;
    o.iterativeMax = iterativeMax;
    o.iterativeTol = iterativeTol;
    o.initPolicy = initPolicy;
    return o;
}

/// 2-范数（测试内自算，不借被测实现的任何量）。
double Norm2(const std::vector<double>& v)
{
    double s = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

/// 相对前向误差（2-范数口径）：‖x̂ − x*‖₂ / ‖x*‖₂。
double RelErr2(const std::vector<double>& x, const std::vector<double>& ref)
{
    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double d = x[i] - ref[i];
        num += d * d;
        den += ref[i] * ref[i];
    }
    if (den <= 0.0) {
        den = 1.0;
    }
    return std::sqrt(num) / std::sqrt(den);
}

/// **前向误差上界**（容差的来源，不拍脑袋）：
///
///   ‖x̂ − x*‖₂ ≤ cond₂(A)·‖r‖₂/‖b‖₂   （e = A⁻¹r 且 ‖b‖ ≤ ‖A‖‖x*‖）
///   ＋ 递推舍入地板：CG 递推深度 ≤ n，每步舍入 ≤ n·ε ⇒ 地板取 4·n·ε
///
/// @param[in] condBound cond₂ 的**上界**（本文件用 cond∞，它 ≥ cond₂）
/// @param[in] residRel  实际相对残差（后向误差）
double ForwardErrBound(double condBound, double residRel, int64_t n)
{
    return condBound * (residRel + 4.0 * static_cast<double>(n) * kEps);
}

// ══ 受限宿主分配器（制造 XF_OOM 的唯一途径）═════════════════════════════
//
// ⚠ **Arena 没有固定配额**（`Core/Mem.h` 的 Arena 按需向宿主申请块）⇒ "配额
//   不足"只能靠**宿主分配器失败**制造 ⇒ 本文件注入一个自带预算的宿主。
// ⚠ 预算放在**宿主的 ctx**里（不是文件作用域静态量）⇒ 满足内核的"禁文件
//   作用域静态可变状态"纪律。

/// 临时文件路径（优先用系统临时目录；子进程输出落在这里）。
std::string TempPath(const char* name)
{
    const char* dir = std::getenv("TMPDIR");
    if (dir == nullptr) {
        dir = std::getenv("TEMP");
    }
    if (dir == nullptr) {
        dir = ".";
    }
    return std::string(dir) + "/" + std::string(name);
}

// ⚠ 预算放在**宿主的 ctx**里（不是文件作用域静态量）⇒ 满足内核的"禁文件
//   作用域静态可变状态"纪律。

/// 宿主预算（字节）。
struct HostBudget {
    size_t limit = 0;   ///< 预算上限
    size_t used = 0;    ///< 已用
};

/// 手动对齐的堆分配（把原始指针存在对齐指针**前一个机器字**里 ⇒ 释放时取回）。
void* BudgetAlloc(void* ctx, size_t size, size_t align)
{
    HostBudget* const b = static_cast<HostBudget*>(ctx);
    if (b->used + size > b->limit) {
        return nullptr;   ///< 预算耗尽 ⇒ XF 的分配路径转成 XF_OOM
    }
    const size_t total = size + align + sizeof(void*);
    void* raw = std::malloc(total);
    if (raw == nullptr) {
        return nullptr;
    }
    b->used += total;
    char* const base = static_cast<char*>(raw);
    uintptr_t addr = reinterpret_cast<uintptr_t>(base) + sizeof(void*);
    addr += (align - (addr % align)) % align;
    char* const aligned = reinterpret_cast<char*>(addr);
    std::memcpy(aligned - sizeof(void*), &raw, sizeof(void*));
    return aligned;
}

/// 与 `BudgetAlloc` 配对的释放。
void BudgetFree(void* ctx, void* p)
{
    (void)ctx;
    if (p == nullptr) {
        return;
    }
    void* raw = nullptr;
    std::memcpy(&raw, static_cast<const char*>(p) - sizeof(void*), sizeof(void*));
    std::free(raw);
}

// ══ 用户 vtable（USER 族预条件器；本族**不支持**其裸通道）════════════════

int32_t UserBuild(void* ctx, XfMat mat, const XfPrecondOpts* opts)
{
    (void)ctx;
    (void)mat;
    (void)opts;
    return XF_OK;
}

int32_t UserApply(void* ctx, XfField residual, XfField out)
{
    (void)ctx;
    (void)residual;
    (void)out;
    return XF_OK;
}

// ══ 用例 ═════════════════════════════════════════════════════════════════

/// 用例 A（正路径与对账）：SPD 对账 + 残差后验 + 报告自洽
///
/// ⚠ **判据顺序**（DEFECTS README 经验 5）：先独立算条件数并断言 cond∞ < 1e3
///   （数据不退化），**再**断言解的误差。
void CaseA_Reconcile()
{
    const int32_t k = 6;                     // n = 36
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;

    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));

    // 病态防线（先独立算条件数再断言精度）
    const double cond = CondInfBound(dense, n);
    std::printf("  A 基：n=%lld  cond∞(cond₂ 上界)=%.3e\n",
                static_cast<long long>(n), cond);
    XF_ASSERT_TRUE(cond < 1e3);

    // 独立 oracle：稠密朴素 Cholesky
    std::vector<double> ref = dense;
    XF_ASSERT_TRUE(DenseCholesky(ref, n));
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    std::vector<double> xref;
    XF_ASSERT_TRUE(DenseCholeskySolve(ref, n, b, xref));

    // 右端场 + 解场（解场预置哨兵）
    std::vector<double> xv(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(11u, b.data(), n);
    const XfField xf = MakeField(12u, xv.data(), n);

    XfIterOpts opts = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));

    const XfStatus st = XfIter_Solve(arena, mat, rhs, xf, nullptr, &opts, &rep);
    XF_ASSERT_OK(st);

    // 报告自洽（离散判据）
    XF_ASSERT_EQ(rep.status, XF_OK);
    XF_ASSERT_EQ(rep.converged, 1);
    XF_ASSERT_TRUE(rep.iterNums >= 1);
    XF_ASSERT_TRUE(rep.residRelative <= rep.tolUsed);
    XF_ASSERT_NEAR(rep.tolUsed, 1e-12, 0.0);
    XF_ASSERT_EQ(rep.maxIterUsed, 5000);
    XF_ASSERT_EQ(rep.precondKind, static_cast<int32_t>(XF_PRECOND_NONE));
    XF_ASSERT_EQ(rep.fallback, 0);
    XF_ASSERT_EQ(rep.fallbackReason, static_cast<int32_t>(XF_ITER_FALLBACK_NONE));
    XF_ASSERT_EQ(rep.structSize, static_cast<int32_t>(sizeof(XfIterReport)));
    XF_ASSERT_EQ(rep.workspaceBytes, 6 * n * static_cast<int64_t>(sizeof(double)));

    // 残差后验：‖b − A·x‖₂/‖b‖₂ ≤ tolUsed（**A·x 用测试内现写的 SpMV**）
    std::vector<double> ax(static_cast<size_t>(n), 0.0);
    CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xv.data(), ax.data());
    std::vector<double> res(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        res[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
    }
    const double bnorm = Norm2(b);
    const double residRel = Norm2(res) / bnorm;
    std::printf("  A 对账：iters=%d  residRel(独立)=%.3e  tolUsed=%.3e\n", rep.iterNums,
                residRel, rep.tolUsed);
    XF_ASSERT_TRUE(residRel <= rep.tolUsed);
    /* 报告里的残差也必须是**真残差**（不是递推残差）*/
    XF_ASSERT_NEAR(rep.residRelative, residRel, 1e-9 + 1e-6 * residRel);
    XF_ASSERT_NEAR(rep.residNorm, Norm2(res), 1e-9 + 1e-6 * Norm2(res));

    // 与独立 oracle 的对账（前向误差上界口径）
    const double err = RelErr2(xv, xref);
    const double errBound = ForwardErrBound(cond, residRel, n);
    std::printf("  A 前向误差=%.3e  上界=%.3e\n", err, errBound);
    XF_ASSERT_TRUE(err <= errBound);

    XfArena_Destroy(arena);
}

/// 用例 A2：‖b‖ = 0 的路径（绝对残差分支；该分支不具尺度不变性）
void CaseA_ZeroRhs()
{
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(4, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));

    std::vector<double> b(static_cast<size_t>(n), 0.0);
    std::vector<double> xv(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(21u, b.data(), n);
    const XfField xf = MakeField(22u, xv.data(), n);
    XfIterOpts opts = MakeOpts(XF_ITER_PCG, 0, 1e-8, XF_ITER_INIT_ZERO);
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf, nullptr, &opts, &rep));
    XF_ASSERT_EQ(rep.converged, 1);
    XF_ASSERT_EQ(rep.iterNums, 0);          // 初值已满足判据
    XF_ASSERT_NEAR(rep.residNorm, 0.0, 0.0);
    XF_ASSERT_NEAR(rep.residRelative, 0.0, 0.0);   // ‖b‖=0 ⇒ 相对残差定义为 0（非 NaN）
    XF_ASSERT_EQ(rep.maxIterUsed, static_cast<int32_t>(n));   // 默认上限 = 阶数
    XF_ASSERT_NEAR(rep.tolUsed, kDefaultTol, 0.0);            // 默认容差回显
    // 解场被整场写成 0
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_NEAR(xv[static_cast<size_t>(i)], 0.0, 0.0);
    }
    XfArena_Destroy(arena);
}

/// 用例 A3：初值策略 PREV_SOLUTION（x 是"入 + 出"）
void CaseA_PrevSolution()
{
    const int32_t k = 6;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));

    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    std::vector<double> ref = dense;
    XF_ASSERT_TRUE(DenseCholesky(ref, n));
    std::vector<double> xref;
    XF_ASSERT_TRUE(DenseCholeskySolve(ref, n, b, xref));
    const double cond = CondInfBound(dense, n);

    // 零初值（基线）
    std::vector<double> x0(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(31u, b.data(), n);
    const XfField xf0 = MakeField(32u, x0.data(), n);
    XfIterOpts optsZero = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    XfIterReport rep0;
    std::memset(&rep0, 0, sizeof(rep0));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf0, nullptr, &optsZero, &rep0));

    // ① 上一增量解作初值 = oracle 解 ⇒ **初值已满足判据** ⇒ 0 次迭代
    //    ⚠ 前置：oracle 解自身的相对残差必须远小于 tol（否则该判据不成立）⇒
    //    **先验后断**（不许拿"实现没读初值"当解释）。
    {
        std::vector<double> ax0(static_cast<size_t>(n), 0.0);
        CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xref.data(), ax0.data());
        std::vector<double> res0(static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            res0[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax0[static_cast<size_t>(i)];
        }
        const double resFrac = Norm2(res0) / Norm2(b);
        std::printf("  A3 oracle 解的相对残差=%.3e（须 ≤ tol/100=%.1e）\n", resFrac, 1e-14);
        XF_ASSERT_TRUE(resFrac <= 1e-14);
    }
    std::vector<double> x1 = xref;
    const XfField xf1 = MakeField(33u, x1.data(), n);
    XfIterOpts optsPrev = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_PREV_SOLUTION);
    XfIterReport rep1;
    std::memset(&rep1, 0, sizeof(rep1));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf1, nullptr, &optsPrev, &rep1));
    std::printf("  A3 迭代数：ZERO=%d  PREV(初值已满足)=%d\n", rep0.iterNums, rep1.iterNums);
    /* 判据②：**初值已满足判据 ⇒ 0 次迭代**（这同时证明 PREV_SOLUTION 真的
     *   读了 x 的入口内容——否则初值是零，迭代数不可能是 0）*/
    XF_ASSERT_EQ(rep1.iterNums, 0);
    XF_ASSERT_EQ(rep1.converged, 1);
    // 相对判据：PREV 的迭代数不多于 ZERO（**不断言绝对迭代数**）
    XF_ASSERT_LE(rep1.iterNums, rep0.iterNums);

    // ② 现实暖启动（99% 的解）⇒ 迭代数不多于零初值
    std::vector<double> xwarm(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        xwarm[static_cast<size_t>(i)] = 0.99 * xref[static_cast<size_t>(i)];
    }
    const XfField xfwarm = MakeField(34u, xwarm.data(), n);
    XfIterReport rep2;
    std::memset(&rep2, 0, sizeof(rep2));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xfwarm, nullptr, &optsPrev, &rep2));
    std::printf("  A3 迭代数：ZERO=%d  PREV(99%%)=%d\n", rep0.iterNums, rep2.iterNums);
    XF_ASSERT_LE(rep2.iterNums, rep0.iterNums);

    // 解仍与 oracle 一致（前向误差上界口径）
    std::vector<double> ax(static_cast<size_t>(n), 0.0);
    CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, x1.data(), ax.data());
    std::vector<double> res(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        res[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
    }
    const double residRel = Norm2(res) / Norm2(b);
    const double err = RelErr2(x1, xref);
    XF_ASSERT_TRUE(err <= ForwardErrBound(cond, residRel, n));
    XfArena_Destroy(arena);
}

/// 用例 B（第二重 oracle）：朴素 CG 交叉验证 + 多结构复验
void CaseB_SecondOracle()
{
    const int32_t k = 6;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    const double cond = CondInfBound(dense, n);
    XF_ASSERT_TRUE(cond < 1e3);

    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    std::vector<double> xref;
    {
        std::vector<double> ref = dense;
        XF_ASSERT_TRUE(DenseCholesky(ref, n));
        XF_ASSERT_TRUE(DenseCholeskySolve(ref, n, b, xref));
    }

    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    std::vector<double> xv(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(41u, b.data(), n);
    const XfField xf = MakeField(42u, xv.data(), n);
    XfIterOpts opts = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf, nullptr, &opts, &rep));

    // 第二重 oracle：测试内朴素 CG（不同代码路径）
    std::vector<double> xcg;
    const int64_t itCg = NaiveCG(dense, n, b, xcg, 5000, 1e-12);
    std::printf("  B 朴素 CG 迭代数=%lld  PCG 迭代数=%d\n", static_cast<long long>(itCg),
                rep.iterNums);
    std::vector<double> ax(static_cast<size_t>(n), 0.0);
    CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xv.data(), ax.data());
    std::vector<double> res(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        res[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
    }
    const double residRel = Norm2(res) / Norm2(b);
    // PCG 解 vs 朴素 CG 解：同样用前向误差上界口径（两者都是同一线性系统的解）
    const double errCg = RelErr2(xv, xcg);
    XF_ASSERT_TRUE(errCg <= ForwardErrBound(cond, residRel, n));
    XfArena_Destroy(arena);

    // 多结构复验：一维三对角（不同结构 ⇒ 同一判据再来一遍）
    Sparse sp1;
    std::vector<double> dense1;
    MakeTridiag1D(40, 0.5, &sp1, &dense1);
    const int64_t n1 = sp1.n;
    const double cond1 = CondInfBound(dense1, n1);
    XF_ASSERT_TRUE(cond1 < 1e3);
    std::vector<double> b1(static_cast<size_t>(n1));
    FixedVector(n1, 9u, b1);
    std::vector<double> xref1;
    {
        std::vector<double> ref1 = dense1;
        XF_ASSERT_TRUE(DenseCholesky(ref1, n1));
        XF_ASSERT_TRUE(DenseCholeskySolve(ref1, n1, b1, xref1));
    }
    XfArena* arena1 = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena1));
    XfMat mat1 = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena1, sp1, XF_MAT_SYMMETRIC, &mat1));
    std::vector<double> xv1(static_cast<size_t>(n1), kSentinel);
    const XfField rhs1 = MakeField(43u, b1.data(), n1);
    const XfField xf1 = MakeField(44u, xv1.data(), n1);
    XfIterOpts opts1 = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    XfIterReport rep1;
    std::memset(&rep1, 0, sizeof(rep1));
    XF_ASSERT_OK(XfIter_Solve(arena1, mat1, rhs1, xf1, nullptr, &opts1, &rep1));
    std::vector<double> ax1(static_cast<size_t>(n1), 0.0);
    CsrSpMVsym(sp1.rowPtr.data(), sp1.colIdx.data(), sp1.val.data(), n1, xv1.data(),
               ax1.data());
    std::vector<double> res1(static_cast<size_t>(n1), 0.0);
    for (int64_t i = 0; i < n1; ++i) {
        res1[static_cast<size_t>(i)] = b1[static_cast<size_t>(i)] - ax1[static_cast<size_t>(i)];
    }
    const double residRel1 = Norm2(res1) / Norm2(b1);
    const double err1 = RelErr2(xv1, xref1);
    XF_ASSERT_TRUE(residRel1 <= rep1.tolUsed);
    XF_ASSERT_TRUE(err1 <= ForwardErrBound(cond1, residRel1, n1));
    XfArena_Destroy(arena1);
}

/// 记录一条"失败码实测"（码值取自**实际返回值**，供交付报告逐码对账）。
void LogCode(const char* label, XfStatus st)
{
    std::printf("  D %-26s => %d (%s)\n", label, static_cast<int>(st), XfStatus_Text(st));
}

/// 预条件器**对称性探针**（M⁻¹ 是否对称）。
///
/// PCG 要求预条件器**对称正定**（否则共轭性不成立 ⇒ 那已不是 PCG）⇒ 判据：
///   M⁻¹ 对称 ⟺ 对任意 u、v 有 uᵀ(M⁻¹v) = vᵀ(M⁻¹u)
/// ⚠ **容差来源**：对称算子的两侧在浮点下只差**舍入量级**（≈ n·eps·‖u‖‖M⁻¹v‖）
///   ⇒ 判据取相对量 1e-12；而非对称算子的偏差比它大若干个数量级 ⇒ 用 1e-6
///   作"明显不对称"的界（两者之间留着 6 个数量级的空档，不是拍脑袋的临界值）。
///
/// @param[out] relDefect |uᵀM⁻¹v − vᵀM⁻¹u| / (|uᵀM⁻¹v| + |vᵀM⁻¹u|)
double PrecondSymDefect(const XfPrecond* pre, int64_t n, std::vector<double>& u,
                        std::vector<double>& v, uint64_t slotBase)
{
    std::vector<double> w1(static_cast<size_t>(n), 0.0);
    std::vector<double> w2(static_cast<size_t>(n), 0.0);
    const XfField fu = MakeField(slotBase, u.data(), n);
    const XfField fv = MakeField(slotBase + 1u, v.data(), n);
    const XfField fw1 = MakeField(slotBase + 2u, w1.data(), n);
    const XfField fw2 = MakeField(slotBase + 3u, w2.data(), n);
    if (XfPrecond_Apply(pre, fu, fw1) != XF_OK) {
        return -1.0;   ///< 施加失败（探针不作断言，返回哨兵）
    }
    if (XfPrecond_Apply(pre, fv, fw2) != XF_OK) {
        return -1.0;
    }
    double s1 = 0.0;
    double s2 = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s1 += u[static_cast<size_t>(i)] * w2[static_cast<size_t>(i)];   // uᵀ(M⁻¹v)
        s2 += v[static_cast<size_t>(i)] * w1[static_cast<size_t>(i)];   // vᵀ(M⁻¹u)
    }
    const double den = std::fabs(s1) + std::fabs(s2);
    if (den <= 0.0) {
        return 0.0;
    }
    return std::fabs(s1 - s2) / den;
}

/// 用例 C（预条件器通道）：各内建族派发 + 对称性探针 + 开/关对照 + 顺序错配 +
///   USER 族
void CaseC_PrecondChannel()
{
    const int32_t k = 6;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    const double cond = CondInfBound(dense, n);
    XF_ASSERT_TRUE(cond < 1e3);

    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    std::vector<double> xref;
    {
        std::vector<double> ref = dense;
        XF_ASSERT_TRUE(DenseCholesky(ref, n));
        XF_ASSERT_TRUE(DenseCholeskySolve(ref, n, b, xref));
    }

    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    /* ⚠ **同一份存储 + 一般声明**（γ 门的绕行面；D-08 裁定 33 ③ / 裁定 34）：
     *   ILU 族在「**对称声明**」的矩阵上**连构造都不成立**（`Create` 返
     *   `XF_LINALG_PRECOND_APPLIC`）⇒ 下面对 ILU 三族的探针与 PCG 侧拒绝
     *   改用这个**存储逐位相同、只差声明**的矩阵。⚠ **探针的数学口径一字
     *   未改**：ILU 分解层**不读**对称性声明（只看存储的半边）⇒ M⁻¹ 逐位
     *   相同 ⇒ 对称性缺陷量不变（实测 1.467e-02，与 γ 落地前逐位相同）。*/
    XfMat matGen = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern(gen)",
                  BuildMat(arena, sp, XF_MAT_GENERAL, &matGen));

    // ① 无预条件（基线）
    std::vector<double> xPlain(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(51u, b.data(), n);
    const XfField xfPlain = MakeField(52u, xPlain.data(), n);
    XfIterOpts opts = MakeOpts(XF_ITER_PCG, 5000, 1e-10, XF_ITER_INIT_ZERO);
    XfIterReport repPlain;
    std::memset(&repPlain, 0, sizeof(repPlain));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xfPlain, nullptr, &opts, &repPlain));

    // ② 各内建族各派发一次（NONE / JACOBI / ILU0 / ILUK / ILUT / IC / SA_AMG）
    //
    // ⚠ **对称性是 PCG 的前提**：XF 的 ILU 族**只消费矩阵的存储半边**
    //   （对称矩阵只存下三角 ⇒ U 段只剩对角）⇒ M⁻¹ = D⁻¹L⁻¹ **非对称**
    //   ⇒ 该族与 PCG **数学上不兼容**（共轭性不成立）⇒ 入口**显式拒绝**为
    //   `XF_LINALG_PRECOND_APPLIC`（负责人裁定：快失败，语义精确；不拒则表现
    //   为"迭代到上限仍不收敛"⇒ 调用方会误判成容差/规模问题）。
    //   下面的**对称性探针**是该裁定的**证据**（非对称族缺陷 ~1.5e-2，
    //   对称族在机器精度量级）。
    struct FamilyCase {
        XfPrecondKind kind;
        bool symmetric;   ///< 该族的 M⁻¹ 是否对称（PCG 的前提）
        bool generalDecl; ///< 该族的预条件器建在**一般声明**的矩阵上（γ 门的绕行面）
    };
    const FamilyCase fams[7] = {{XF_PRECOND_NONE, true, false},  {XF_PRECOND_JACOBI, true, false},
                                 {XF_PRECOND_ILU0, false, true},  {XF_PRECOND_ILUK, false, true},
                                 {XF_PRECOND_ILUT, false, true},  {XF_PRECOND_IC, true, false},
                                 {XF_PRECOND_SA_AMG, true, false}};
    std::vector<double> u(static_cast<size_t>(n));
    std::vector<double> v(static_cast<size_t>(n));
    FixedVector(n, 21u, u);
    FixedVector(n, 22u, v);
    for (int kk = 0; kk < 7; ++kk) {
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = fams[kk].kind;
        po.iluFill = 2;
        int64_t preSlot = 0;
        XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
        /* ⚠ ILU 三族用 `matGen`（**存储逐位相同、只差声明**）：γ 门拒的是
        *   「对称**声明**」，而 ILU 分解**不读**声明 ⇒ 探针的数学口径不变。*/
        const XfMat* const matForPre = fams[kk].generalDecl ? &matGen : &mat;
        const XfStatus pst = XfPrecond_Create(arena, *matForPre, &po, pre);
        XF_REQUIRE_ST("XfPrecond_Create", pst);
        // 对称性探针（证据）
        const double defect =
            PrecondSymDefect(pre, n, u, v, 200u + static_cast<uint64_t>(kk) * 8u);
        std::printf("  C 族=%d  M⁻¹对称性缺陷=%.3e\n", static_cast<int>(fams[kk].kind), defect);
        if (fams[kk].symmetric) {
            XF_ASSERT_TRUE(defect >= 0.0);
            XF_ASSERT_TRUE(defect <= 1e-12);   // 对称 ⇒ 只差舍入量级
        } else {
            XF_ASSERT_TRUE(defect > 1e-6);      // 明显不对称 ⇒ 与 PCG 不兼容
        }
        // 求解
        std::vector<double> xp(static_cast<size_t>(n), kSentinel);
        const XfField xfp = MakeField(static_cast<uint64_t>(60 + kk), xp.data(), n);
        XfIterReport rp;
        std::memset(&rp, 0, sizeof(rp));
        const XfStatus st = XfIter_Solve(arena, mat, rhs, xfp, pre, &opts, &rp);
        std::printf("  C 族=%d status=%d iters=%d\n", static_cast<int>(fams[kk].kind),
                    static_cast<int>(st), rp.iterNums);
        if (fams[kk].symmetric) {
            XF_ASSERT_OK(st);
            XF_ASSERT_EQ(rp.converged, 1);
            XF_ASSERT_EQ(rp.precondKind, static_cast<int32_t>(fams[kk].kind));
            XF_ASSERT_EQ(rp.fallback, 0);   // 0.1.0 永不降级
            // 残差后验（测试内现写的 SpMV）+ 与 oracle 对账
            std::vector<double> axp(static_cast<size_t>(n), 0.0);
            CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xp.data(), axp.data());
            std::vector<double> resp(static_cast<size_t>(n), 0.0);
            for (int64_t i = 0; i < n; ++i) {
                resp[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - axp[static_cast<size_t>(i)];
            }
            const double residRelP = Norm2(resp) / Norm2(b);
            const double errP = RelErr2(xp, xref);
            XF_ASSERT_TRUE(residRelP <= rp.tolUsed);
            XF_ASSERT_TRUE(errP <= ForwardErrBound(cond, residRelP, n));
        } else {
            /* 非对称族（ILU0/ILUK/ILUT）：入口**显式拒绝** ⇒ 快失败且语义精确 */
            XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
            LogCode("PRECOND_APPLIC(ILU 族非对称)", st);
            XF_ASSERT_ST(rp.status, XF_LINALG_PRECOND_APPLIC);
            XF_ASSERT_EQ(rp.iterNums, 0);   // 失败时迭代数是清零态
            for (int64_t i = 0; i < n; ++i) {
                XF_ASSERT_TRUE(xp[static_cast<size_t>(i)] == kSentinel);   // x 逐位不变
            }
        }
    }

    // ③ 预条件**降低**迭代数（严格不等式；**不断言绝对迭代数**）
    //    ⚠ 用非特征向量作 x*（否则 CG 一步收敛 ⇒ 判据退化）
    //    ⚠ 用 **IC**（对称族）：XF 的 ILU 族在对称存储下 M⁻¹ 非对称 ⇒ 不适用
    {
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = XF_PRECOND_IC;
        int64_t preSlot = 0;
        XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
        XF_REQUIRE_ST("XfPrecond_Create(IC)", XfPrecond_Create(arena, mat, &po, pre));
        std::vector<double> xic(static_cast<size_t>(n), kSentinel);
        const XfField xfic = MakeField(70u, xic.data(), n);
        XfIterReport repIc;
        std::memset(&repIc, 0, sizeof(repIc));
        XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xfic, pre, &opts, &repIc));
        std::printf("  C 迭代数：无预条件=%d  IC=%d\n", repPlain.iterNums, repIc.iterNums);
        XF_ASSERT_LT(repIc.iterNums, repPlain.iterNums);
    }

    // ③' **已实现的 Krylov 族**（GMRES / BiCGSTAB）经**公共入口**可达
    //   （裁定 209 ⑦ 的 G-1：接线后 `opts->kind` 分派到层内接缝
    //   `XfIter_SolveKrylov`）⇒ 本块验的是**公共路径**（不是接缝本身）⇒ 它是
    //   「**接线是否真的生效**」的判据（接缝自身的 342 条断言在独立目标
    //   `TestIterKrylovW34.cpp` 里）⇒ 两层证据互不替代。
    {
        const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
        for (int kk = 0; kk < 2; ++kk) {
            XfIterOpts kopts = MakeOpts(kinds[kk], 5000, 1e-10, XF_ITER_INIT_ZERO);
            std::vector<double> xk(static_cast<size_t>(n), kSentinel);
            const XfField xfk = MakeField(static_cast<uint64_t>(120 + kk), xk.data(), n);
            XfIterReport rk;
            std::memset(&rk, 0, sizeof(rk));
            rk.structSize = static_cast<int32_t>(sizeof(XfIterReport));
            const XfStatus st = XfIter_Solve(arena, mat, rhs, xfk, nullptr, &kopts, &rk);
            XF_ASSERT_OK(st);
            XF_ASSERT_EQ(rk.converged, 1);
            XF_ASSERT_EQ(rk.fallback, 0);      // 0.1.0 永不降级
            XF_ASSERT_TRUE(rk.iterNums > 0);
            // 后验残差（测试内现写的 SpMV）+ 与直解 oracle 对账
            std::vector<double> axk(static_cast<size_t>(n), 0.0);
            CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xk.data(), axk.data());
            std::vector<double> resk(static_cast<size_t>(n), 0.0);
            for (int64_t i = 0; i < n; ++i) {
                resk[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - axk[static_cast<size_t>(i)];
            }
            const double residRelK = Norm2(resk) / Norm2(b);
            XF_ASSERT_TRUE(residRelK <= rk.tolUsed);
            const double errK = RelErr2(xk, xref);
            XF_ASSERT_TRUE(errK <= ForwardErrBound(cond, residRelK, n));
        }
    }

    // ④ 预条件器**形状不符** ⇒ XF_LINALG_PRECOND_APPLIC
    {
        // 用一个**阶数不同**（5 ≠ 36）的矩阵造预条件器 ⇒ 与本问题形状不符
        Sparse spOther;
        std::vector<double> denseOther;
        MakeTridiag1D(5, 1.0, &spOther, &denseOther);
        XfMat matOther = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(other)",
                      BuildMat(arena, spOther, XF_MAT_SYMMETRIC, &matOther));
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = XF_PRECOND_JACOBI;
        int64_t preSlot = 0;
        XfPrecond* preOther = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
        XF_REQUIRE_ST("XfPrecond_Create(other)",
                      XfPrecond_Create(arena, matOther, &po, preOther));
        std::vector<double> xbad(static_cast<size_t>(n), kSentinel);
        const XfField xfbad = MakeField(71u, xbad.data(), n);
        XfIterReport repBad;
        std::memset(&repBad, 0, sizeof(repBad));
        const XfStatus st = XfIter_Solve(arena, mat, rhs, xfbad, preOther, &opts, &repBad);
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        LogCode("PRECOND_APPLIC(阶数不符)", st);
        XF_ASSERT_ST(repBad.status, XF_LINALG_PRECOND_APPLIC);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xbad[static_cast<size_t>(i)] == kSentinel);   // x 逐位不变
        }
    }

    // ⑤ USER 族 ⇒ XF_NOT_IMPLEMENTED（**不静默退回无预条件**）
    {
        XfPrecondVtable vt;
        std::memset(&vt, 0, sizeof(vt));
        vt.structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
        vt.version = 1;
        vt.kind = static_cast<int32_t>(XF_PRECOND_USER);
        vt.build = UserBuild;
        vt.apply = UserApply;
        XF_REQUIRE_ST("XfPrecond_RegisterVtable", XfPrecond_RegisterVtable(&vt));
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = XF_PRECOND_USER;
        int64_t preUserSlot = 0;
        XfPrecond* preUser = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preUserSlot));
        XF_REQUIRE_ST("XfPrecond_Create(USER)", XfPrecond_Create(arena, mat, &po, preUser));
        std::vector<double> xu(static_cast<size_t>(n), kSentinel);
        const XfField xfu = MakeField(72u, xu.data(), n);
        XfIterReport repUser;
        std::memset(&repUser, 0, sizeof(repUser));
        const XfStatus st = XfIter_Solve(arena, mat, rhs, xfu, preUser, &opts, &repUser);
        XF_ASSERT_ST(st, XF_NOT_IMPLEMENTED);
        LogCode("NOT_IMPLEMENTED(USER 族)", st);
        XF_ASSERT_ST(repUser.status, XF_NOT_IMPLEMENTED);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xu[static_cast<size_t>(i)] == kSentinel);
        }
    }
    XfArena_Destroy(arena);
}

/// 用例 D（失败矩阵）：**每一个失败码至少一条**
void CaseD_FailureMatrix()
{
    const int32_t k = 4;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;

    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    /* ⚠ **同一份存储 + 一般声明**（γ 门的绕行面）：对称**声明**的矩阵上
     *   ILU 族**构造不出来**（`Create` 返 `XF_LINALG_PRECOND_APPLIC`）⇒
     *   下面那条「PCG 侧拒绝」用例的 ILU0 预条件器建在这个矩阵上
     *   （**存储逐位相同、只差声明** ⇒ ILU 分解逐位相同）。*/
    XfMat matGen = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern(gen)",
                  BuildMat(arena, sp, XF_MAT_GENERAL, &matGen));
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    std::vector<double> xv(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(81u, b.data(), n);
    const XfField xf = MakeField(82u, xv.data(), n);
    XfIterOpts opts = MakeOpts(XF_ITER_PCG, 100, 1e-10, XF_ITER_INIT_ZERO);

    // ── XF_BAD_PARAM：空句柄 / 选项版本门 / kind 越界 / 容差非有限 / 初值越界 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = kReportSizeSentinel;   // 调用方写的 ABI 版本门
        XF_ASSERT_ST(XfIter_Solve(nullptr, mat, rhs, xf, nullptr, &opts, &rep), XF_BAD_PARAM);
        LogCode("BAD_PARAM(arena=NULL)", XF_BAD_PARAM);
        /* 失败后 `structSize` **保持调用方写入的值**（入口只清数据字段）*/
        XF_ASSERT_EQ(rep.structSize, kReportSizeSentinel);
        XF_ASSERT_ST(XfIter_Solve(arena, XF_HANDLE_NULL, rhs, xf, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        XF_ASSERT_ST(XfIter_Solve(arena, mat, XF_HANDLE_NULL, xf, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, XF_HANDLE_NULL, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(mat/rhs/x=NULL)", XF_BAD_PARAM);
        // opts->structSize 不符
        XfIterOpts bad = opts;
        bad.structSize = static_cast<int32_t>(sizeof(XfIterOpts)) + 4;
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xf, nullptr, &bad, &rep), XF_BAD_PARAM);
        LogCode("BAD_PARAM(opts.structSize)", XF_BAD_PARAM);
        // kind 非 Krylov（直解族）
        XfIterOpts badKind = opts;
        badKind.kind = XF_DIRECT_LU;
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xf, nullptr, &badKind, &rep), XF_BAD_PARAM);
        // kind 越界（**按字节写入**：枚举值越界后**读**它是 UB ⇒ UBSan 的 enum
        // 检查会判红（`XfTest::BadEnum` 的返回值正是被读的那一次）⇒ 这里改用
        // 字节写入；实现侧读 `opts->kind` 同样按字节（见 Iter.cpp）⇒ 同一纪律）
        XfIterOpts badKind2 = opts;
        {
            int32_t rawKind = 99;
            std::memcpy(&badKind2.kind, &rawKind, sizeof(int32_t));
        }
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xf, nullptr, &badKind2, &rep), XF_BAD_PARAM);
        LogCode("BAD_PARAM(kind 非 Krylov/越界)", XF_BAD_PARAM);
        // 容差非有限
        XfIterOpts badTol = opts;
        badTol.iterativeTol = std::nan("");
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xf, nullptr, &badTol, &rep), XF_BAD_PARAM);
        badTol.iterativeTol = HUGE_VAL;
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xf, nullptr, &badTol, &rep), XF_BAD_PARAM);
        LogCode("BAD_PARAM(tol=NaN/Inf)", XF_BAD_PARAM);
        // 初值策略越界
        XfIterOpts badInit = opts;
        badInit.initPolicy = 7;
        XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xf, nullptr, &badInit, &rep), XF_BAD_PARAM);
        LogCode("BAD_PARAM(initPolicy 越界)", XF_BAD_PARAM);
        // x 逐位保持哨兵
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_NOT_IMPLEMENTED：未实现的 Krylov 族（**逐个列出**）──
    // ⚠ **判据随能力变严**（裁定 209 ⑦ 的 G-4）：`XF_ITER_GMRES` /
    //   `XF_ITER_BICGSTAB` **已实现**（W34 落地 · 2026-10-23 由负责人接线）⇒
    //   未实现列表**缩为只留 `XF_ITER_CG_HYPER`** ⇒ **判据只减不增**（不是
    //   翻断言、也不是放宽）。
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfSolverKind kinds[1] = {XF_ITER_CG_HYPER};
        for (int kk = 0; kk < 1; ++kk) {
            XfIterOpts o = opts;
            o.kind = kinds[kk];
            const XfStatus st = XfIter_Solve(arena, mat, rhs, xf, nullptr, &o, &rep);
            XF_ASSERT_ST(st, XF_NOT_IMPLEMENTED);
            char label[48];
            std::snprintf(label, sizeof(label), "NOT_IMPLEMENTED(kind=%d)", static_cast<int>(kinds[kk]));
            LogCode(label, st);
        }
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_STALE_HANDLE：场未绑定数据段 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfField unbound = XF_MAKE_HANDLE(1u, 89u, 1u);   // 从未绑定
        const XfStatus st1 = XfIter_Solve(arena, mat, unbound, xf, nullptr, &opts, &rep);
        XF_ASSERT_ST(st1, XF_STALE_HANDLE);
        LogCode("STALE_HANDLE(rhs 未绑定)", st1);
        const XfStatus st2 = XfIter_Solve(arena, mat, rhs, unbound, nullptr, &opts, &rep);
        XF_ASSERT_ST(st2, XF_STALE_HANDLE);
        LogCode("STALE_HANDLE(x 未绑定)", st2);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_LINALG_SHAPE：长度错配 / 值型错配 / 非 SPD 前提 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        // 长度错配（x 短一个）
        std::vector<double> xshort(static_cast<size_t>(n - 1), kSentinel);
        const XfField xfShort = MakeField(83u, xshort.data(), n - 1);
        const XfStatus st1 = XfIter_Solve(arena, mat, rhs, xfShort, nullptr, &opts, &rep);
        XF_ASSERT_ST(st1, XF_LINALG_SHAPE);
        LogCode("SHAPE(长度错配)", st1);
        // 值型错配（rhs 是 F32）
        std::vector<float> b32(static_cast<size_t>(n), 1.0f);
        const XfField rhs32 = MakeField(84u, b32.data(), n, XF_VALUE_F32);
        const XfStatus st2 = XfIter_Solve(arena, mat, rhs32, xf, nullptr, &opts, &rep);
        XF_ASSERT_ST(st2, XF_LINALG_SHAPE);
        LogCode("SHAPE(值型错配)", st2);
        // 矩阵非 SPD 前提（声明为一般矩阵）
        Sparse spg;
        std::vector<double> denses;
        MakeGeneral3x3(&spg, &denses);
        XfMat matg = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(general)",
                      BuildMat(arena, spg, XF_MAT_GENERAL, &matg));
        std::vector<double> bg(static_cast<size_t>(3));
        FixedVector(3, 2u, bg);
        std::vector<double> xg(static_cast<size_t>(3), kSentinel);
        const XfField rhsg = MakeField(85u, bg.data(), 3);
        const XfField xfg = MakeField(86u, xg.data(), 3);
        const XfStatus st3 = XfIter_Solve(arena, matg, rhsg, xfg, nullptr, &opts, &rep);
        XF_ASSERT_ST(st3, XF_LINALG_SHAPE);
        LogCode("SHAPE(矩阵非 SPD 前提)", st3);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_LINALG_PRECOND_APPLIC：ILU 族在 PCG 路径上被显式拒绝 ──
    //    （负责人裁定：ILU 只消费存储半边 ⇒ M⁻¹ 非对称 ⇒ 共轭性不成立 ⇒
    //      **快失败**；不拒则表现为"迭代到上限仍不收敛"⇒ 诊断被误导）
    //    ⚠ 预条件器建在 `matGen`（**一般声明**）上：对称**声明**的矩阵上
    //      ILU 族**构造不出来**（γ 门）⇒ 这条 PCG 侧拒绝**仍然可达**
    //      （覆盖"声明违约"的情形：实际对称却声明 GENERAL）。
    {
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = XF_PRECOND_ILU0;
        int64_t preSlot = 0;
        XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
        XF_REQUIRE_ST("XfPrecond_Create(ILU0)",
                      XfPrecond_Create(arena, matGen, &po, pre));
        std::vector<double> xilu(static_cast<size_t>(n), kSentinel);
        const XfField xfilu = MakeField(94u, xilu.data(), n);
        XfIterReport repIlu;
        std::memset(&repIlu, 0, sizeof(repIlu));
        const XfStatus st = XfIter_Solve(arena, mat, rhs, xfilu, pre, &opts, &repIlu);
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        LogCode("PRECOND_APPLIC(ILU0 非对称)", st);
        XF_ASSERT_ST(repIlu.status, XF_LINALG_PRECOND_APPLIC);
        XF_ASSERT_EQ(repIlu.converged, 0);
        XF_ASSERT_EQ(repIlu.iterNums, 0);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xilu[static_cast<size_t>(i)] == kSentinel);   // x 逐位不变
        }
    }

    // ── XF_LINALG_NO_CONVERGE：达到上限仍未收敛 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XfIterOpts o = opts;
        o.iterativeMax = 1;
        o.iterativeTol = 1e-14;
        const XfStatus st = XfIter_Solve(arena, mat, rhs, xf, nullptr, &o, &rep);
        XF_ASSERT_ST(st, XF_LINALG_NO_CONVERGE);
        LogCode("NO_CONVERGE(达上限)", st);
        XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
        XF_ASSERT_EQ(rep.converged, 0);      // 未收敛
        XF_ASSERT_EQ(rep.iterNums, 0);       // 失败时迭代数是**清零态**
        XF_ASSERT_EQ(rep.residNorm, 0.0);    // 失败时残差是**清零态**
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_LINALG_NO_CONVERGE：breakdown（ρ ≤ 0 ⇒ 预条件后矩阵非正定）──
    {
        Sparse spi;
        std::vector<double> densei;
        MakeIndef2x2(&spi, &densei);
        // 用一个**对角为负**的对称矩阵：Jacobi 预条件后 M⁻¹ 不是正定算子
        XfMat mati = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(indef)",
                      BuildMat(arena, spi, XF_MAT_SYMMETRIC, &mati));
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = XF_PRECOND_JACOBI;
        int64_t preSlot = 0;
        XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
        XF_REQUIRE_ST("XfPrecond_Create", XfPrecond_Create(arena, mati, &po, pre));
        std::vector<double> bi(2, 0.0);
        bi[0] = 1.0;
        bi[1] = 0.0;
        std::vector<double> xi(2, kSentinel);
        const XfField rhsi = MakeField(87u, bi.data(), 2);
        const XfField xfi = MakeField(88u, xi.data(), 2);
        XfIterOpts o = opts;
        o.iterativeMax = 10;
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfStatus st = XfIter_Solve(arena, mati, rhsi, xfi, pre, &o, &rep);
        XF_ASSERT_ST(st, XF_LINALG_NO_CONVERGE);
        LogCode("NO_CONVERGE(breakdown ρ<=0)", st);
        XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
        for (int64_t i = 0; i < 2; ++i) {
            XF_ASSERT_TRUE(xi[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_LINALG_NO_CONVERGE：breakdown（pᵀq ≤ 0 ⇒ 算子在 Krylov 空间不正定）──
    {
        Sparse spi;
        std::vector<double> densei;
        MakeIndef2x2(&spi, &densei);
        XfMat mati = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(indef2)",
                      BuildMat(arena, spi, XF_MAT_SYMMETRIC, &mati));
        std::vector<double> bi(2, 0.0);
        bi[0] = 1.0;
        bi[1] = -1.0;
        std::vector<double> xi(2, kSentinel);
        const XfField rhsi = MakeField(90u, bi.data(), 2);
        const XfField xfi = MakeField(91u, xi.data(), 2);
        XfIterOpts o = opts;
        o.iterativeMax = 10;
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfStatus st = XfIter_Solve(arena, mati, rhsi, xfi, nullptr, &o, &rep);
        XF_ASSERT_ST(st, XF_LINALG_NO_CONVERGE);
        LogCode("NO_CONVERGE(breakdown pᵀq<=0)", st);
        for (int64_t i = 0; i < 2; ++i) {
            XF_ASSERT_TRUE(xi[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_OVERFLOW：迭代中出现非有限值 ──
    {
        Sparse spd;
        std::vector<double> densed;
        MakeDiag(2, 1e300, &spd, &densed);
        XfMat matd = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(diag)",
                      BuildMat(arena, spd, XF_MAT_SYMMETRIC, &matd));
        std::vector<double> bd(2, 1e10);
        std::vector<double> xd(2, kSentinel);
        const XfField rhsd = MakeField(92u, bd.data(), 2);
        const XfField xfd = MakeField(93u, xd.data(), 2);
        XfIterOpts o = opts;
        o.iterativeMax = 10;
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfStatus st = XfIter_Solve(arena, matd, rhsd, xfd, nullptr, &o, &rep);
        XF_ASSERT_ST(st, XF_OVERFLOW);
        LogCode("OVERFLOW(迭代中非有限值)", st);
        XF_ASSERT_ST(rep.status, XF_OVERFLOW);
        for (int64_t i = 0; i < 2; ++i) {
            XF_ASSERT_TRUE(xd[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_OOM：Arena 拿不到内存（注入受限宿主制造）──
    {
        HostBudget budget;
        budget.limit = 1024;   // 只够 Arena 对象本身，不够工作缓冲
        budget.used = 0;
        XfMemHost host;
        host.alloc = BudgetAlloc;
        host.free = BudgetFree;
        host.ctx = &budget;
        XF_REQUIRE_ST("XfMem_SetHost", XfMem_SetHost(&host));
        XfArena* workArena = nullptr;
        const XfStatus ast = XfArena_Create(1024, &workArena);
        XF_ASSERT_OK(ast);
        std::vector<double> xo(static_cast<size_t>(n), kSentinel);
        const XfField xfo = MakeField(94u, xo.data(), n);
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfStatus st = XfIter_Solve(workArena, mat, rhs, xfo, nullptr, &opts, &rep);
        XfArena_Destroy(workArena);      // 先销毁（它的块由受限宿主分配）
        XF_REQUIRE_ST("XfMem_SetHost(restore)", XfMem_SetHost(nullptr));
        XF_ASSERT_ST(st, XF_OOM);
        LogCode("OOM(Arena 取不到内存)", st);
        XF_ASSERT_ST(rep.status, XF_OOM);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xo[static_cast<size_t>(i)] == kSentinel);
        }
    }

    XfArena_Destroy(arena);
}

/// 用例 E（确定性）：同进程两次逐位相同 + 跨进程 stdout 逐字节相同
void CaseE_Determinism()
{
    const int32_t k = 5;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);

    // ① 同进程两次：x 逐位相同、报告逐字段相同
    std::vector<double> x1(static_cast<size_t>(n), kSentinel);
    std::vector<double> x2(static_cast<size_t>(n), kSentinel);
    XfIterReport r1;
    XfIterReport r2;
    std::memset(&r1, 0, sizeof(r1));
    std::memset(&r2, 0, sizeof(r2));
    for (int pass = 0; pass < 2; ++pass) {
        XfArena* arena = nullptr;
        XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        std::vector<double>& xv = (pass == 0) ? x1 : x2;
        const XfField rhs = MakeField(static_cast<uint64_t>(101 + pass), b.data(), n);
        const XfField xf = MakeField(static_cast<uint64_t>(111 + pass), xv.data(), n);
        XfIterOpts opts = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
        XfIterReport& rep = (pass == 0) ? r1 : r2;
        XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf, nullptr, &opts, &rep));
        XfArena_Destroy(arena);
    }
    XF_ASSERT_EQ(std::memcmp(x1.data(), x2.data(), x1.size() * sizeof(double)), 0);
    XF_ASSERT_EQ(r1.iterNums, r2.iterNums);
    XF_ASSERT_EQ(r1.status, r2.status);
    XF_ASSERT_EQ(r1.converged, r2.converged);
    XF_ASSERT_EQ(r1.residNorm, r2.residNorm);
    XF_ASSERT_EQ(r1.residRelative, r2.residRelative);
    XF_ASSERT_EQ(r1.tolUsed, r2.tolUsed);
    XF_ASSERT_EQ(r1.maxIterUsed, r2.maxIterUsed);
    XF_ASSERT_EQ(r1.workspaceBytes, r2.workspaceBytes);

    // ② **预条件路径**的确定性：两次逐位相同，且报告的迭代数逐位相同
    {
        std::vector<double> p1(static_cast<size_t>(n), kSentinel);
        std::vector<double> p2(static_cast<size_t>(n), kSentinel);
        XfIterReport q1;
        XfIterReport q2;
        std::memset(&q1, 0, sizeof(q1));
        std::memset(&q2, 0, sizeof(q2));
        for (int pass = 0; pass < 2; ++pass) {
            XfArena* arena = nullptr;
            XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
            XfMat mat = XF_HANDLE_NULL;
            XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
            XfPrecondOpts po;
            std::memset(&po, 0, sizeof(po));
            po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
            po.kind = XF_PRECOND_IC;
            int64_t preSlot = 0;
            XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
            XF_REQUIRE_ST("XfPrecond_Create(IC)", XfPrecond_Create(arena, mat, &po, pre));
            std::vector<double>& xv = (pass == 0) ? p1 : p2;
            const XfField rhs = MakeField(static_cast<uint64_t>(141 + pass), b.data(), n);
            const XfField xf = MakeField(static_cast<uint64_t>(151 + pass), xv.data(), n);
            XfIterOpts opts = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
            XfIterReport& rep = (pass == 0) ? q1 : q2;
            XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf, pre, &opts, &rep));
            XfArena_Destroy(arena);
        }
        XF_ASSERT_EQ(std::memcmp(p1.data(), p2.data(), p1.size() * sizeof(double)), 0);
        XF_ASSERT_EQ(q1.iterNums, q2.iterNums);
        XF_ASSERT_EQ(q1.residNorm, q2.residNorm);
        XF_ASSERT_EQ(q1.residRelative, q2.residRelative);
    }
}

/// 摘要用例（子进程用）：解的 FNV-1a 摘要
void CaseE_Digest()
{
    const int32_t k = 5;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    std::vector<double> xv(static_cast<size_t>(n), 0.0);
    const XfField rhs = MakeField(121u, b.data(), n);
    const XfField xf = MakeField(122u, xv.data(), n);
    XfIterOpts opts = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf, nullptr, &opts, &rep));
    const uint64_t h = Fnv1a64(xv.data(), xv.size() * sizeof(double));
    std::printf("DIGEST %016llx iters=%d\n", static_cast<unsigned long long>(h), rep.iterNums);
    XfArena_Destroy(arena);
}

/// 用例 E（续）：跨进程两次 ⇒ stdout 逐字节相同
void CaseE_CrossProcess(const char* self)
{
    const std::string fa = TempPath("xf_iter_digest_a.txt");
    const std::string fb = TempPath("xf_iter_digest_b.txt");
    const std::string cmdA = "\"" + std::string(self) + "\" --digest > \"" + fa + "\" 2>&1";
    const std::string cmdB = "\"" + std::string(self) + "\" --digest > \"" + fb + "\" 2>&1";
    const int ra = std::system(cmdA.c_str());
    const int rb = std::system(cmdB.c_str());
    XF_ASSERT_EQ(ra, 0);
    XF_ASSERT_EQ(rb, 0);
    std::string sa;
    std::string sb;
    {
        std::FILE* fp = std::fopen(fa.c_str(), "rb");
        XF_ASSERT_TRUE(fp != nullptr);
        if (fp == nullptr) {
            return;
        }
        char buf[512];
        size_t got = 0;
        while ((got = std::fread(buf, 1, sizeof(buf), fp)) > 0) {
            sa.append(buf, got);
        }
        std::fclose(fp);
    }
    {
        std::FILE* fp = std::fopen(fb.c_str(), "rb");
        XF_ASSERT_TRUE(fp != nullptr);
        if (fp == nullptr) {
            return;
        }
        char buf[512];
        size_t got = 0;
        while ((got = std::fread(buf, 1, sizeof(buf), fp)) > 0) {
            sb.append(buf, got);
        }
        std::fclose(fp);
    }
    std::printf("  E 跨进程输出：\"%s\"\n", sa.c_str());
    XF_ASSERT_TRUE(sa == sb);          // 逐字节相同
    XF_ASSERT_TRUE(sa.find("DIGEST") != std::string::npos);
    std::remove(fa.c_str());
    std::remove(fb.c_str());
}

/// 用例 F（契约纪律）：报告覆盖而非累加 + 失败不写出参（含初值）+ rhs 只读
void CaseF_ContractDiscipline()
{
    const int32_t k = 5;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);
    const std::vector<double> bBefore = b;

    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));

    // ① 报告**覆盖**而非累加：两次调用（第二次上限更小 ⇒ 迭代数更少）
    std::vector<double> xv(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(131u, b.data(), n);
    const XfField xf = MakeField(132u, xv.data(), n);
    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XfIterOpts o1 = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xf, nullptr, &o1, &rep));
    const int32_t firstIters = rep.iterNums;
    XfIterOpts o2 = MakeOpts(XF_ITER_PCG, 1, 1e-12, XF_ITER_INIT_ZERO);
    const XfStatus st2 = XfIter_Solve(arena, mat, rhs, xf, nullptr, &o2, &rep);
    XF_ASSERT_ST(st2, XF_LINALG_NO_CONVERGE);
    // 第二次失败 ⇒ 报告被清零并只回填 status（**不是**两次的累加）
    XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
    XF_ASSERT_EQ(rep.iterNums, 0);
    XF_ASSERT_TRUE(firstIters > 0);

    // ② 失败不写出参（**含初值**）：PREV_SOLUTION 下失败 ⇒ x 回到入口内容
    std::vector<double> xprev(static_cast<size_t>(n));
    FixedVector(n, 4u, xprev);
    std::vector<double> xkeep = xprev;
    const XfField xfk = MakeField(133u, xkeep.data(), n);
    XfIterOpts o3 = MakeOpts(XF_ITER_PCG, 1, 1e-14, XF_ITER_INIT_PREV_SOLUTION);
    XfIterReport rep3;
    std::memset(&rep3, 0, sizeof(rep3));
    XF_ASSERT_ST(XfIter_Solve(arena, mat, rhs, xfk, nullptr, &o3, &rep3),
                 XF_LINALG_NO_CONVERGE);
    XF_ASSERT_EQ(std::memcmp(xkeep.data(), xprev.data(), xkeep.size() * sizeof(double)), 0);

    // ③ rhs 只读（调用前后逐位不变）
    XF_ASSERT_EQ(std::memcmp(b.data(), bBefore.data(), b.size() * sizeof(double)), 0);

    // ④ report == NULL：合法调用不崩
    XfIterOpts o4 = MakeOpts(XF_ITER_PCG, 5000, 1e-12, XF_ITER_INIT_ZERO);
    std::vector<double> xn(static_cast<size_t>(n), kSentinel);
    const XfField xfn = MakeField(134u, xn.data(), n);
    XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xfn, nullptr, &o4, nullptr));

    // ⑤ opts == NULL：全默认（PCG / 零初值 / 容差 1e-8 / 上限 = n）
    std::vector<double> xd(static_cast<size_t>(n), kSentinel);
    const XfField xfd = MakeField(135u, xd.data(), n);
    XfIterReport repd;
    std::memset(&repd, 0, sizeof(repd));
    const XfStatus std_ = XfIter_Solve(arena, mat, rhs, xfd, nullptr, nullptr, &repd);
    std::printf("  F 默认参数：status=%d iters=%d maxIterUsed=%d tolUsed=%.3e\n",
                static_cast<int>(std_), repd.iterNums, repd.maxIterUsed, repd.tolUsed);
    XF_ASSERT_OK(std_);
    XF_ASSERT_EQ(repd.tolUsed, kDefaultTol);
    XF_ASSERT_EQ(repd.maxIterUsed, static_cast<int32_t>(n));
    XF_ASSERT_EQ(repd.precondKind, static_cast<int32_t>(XF_PRECOND_NONE));

    // ⑥ 报告的 `structSize`：**成功路径也不被改写**（它是调用方写的 ABI 版本门）
    {
        XfIterReport repk;
        std::memset(&repk, 0, sizeof(repk));
        repk.structSize = kReportSizeSentinel;
        std::vector<double> xk(static_cast<size_t>(n), kSentinel);
        const XfField xfk6 = MakeField(136u, xk.data(), n);
        XF_ASSERT_OK(XfIter_Solve(arena, mat, rhs, xfk6, nullptr, &o4, &repk));
        XF_ASSERT_EQ(repk.structSize, kReportSizeSentinel);
        XF_ASSERT_EQ(repk.converged, 1);
    }

    XfArena_Destroy(arena);
}

}  // namespace

int main(int argc, char** argv)
{
    /* 子进程模式：只跑摘要用例（跨进程逐字节比较用）*/
    if (argc >= 2 && std::strcmp(argv[1], "--digest") == 0) {
        CaseE_Digest();
        return XfTest::FailCount() == 0 ? 0 : 1;
    }
    CaseA_Reconcile();
    CaseA_ZeroRhs();
    CaseA_PrevSolution();
    CaseB_SecondOracle();
    CaseC_PrecondChannel();
    CaseD_FailureMatrix();
    CaseE_Determinism();
    if (argc >= 1 && argv[0] != nullptr) {
        CaseE_CrossProcess(argv[0]);
    }
    CaseF_ContractDiscipline();
    XfTest::Report("unit_linalg_iter");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
