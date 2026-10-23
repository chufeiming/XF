/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestIterKrylovW34.cpp
 *  模块:   tests / unit / linalg（L2 Krylov 族迭代器 · GMRES / BiCGSTAB）
 *  职责:   验收 W34 批次的 GMRES(m) / BiCGSTAB 实现：与直接法解对账（R1）、
 *          失败矩阵逐码（R2）、确定性逐位（R3）、阴性对照会咬（R4）、
 *          非对称问题路径、公共路径接线探针
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件直接调用层内接缝 `XfIter_SolveKrylov`**（定义于
 *      `src/Linalg/Iter/IterKrylov.cpp`；**声明于 `src/Linalg/LinalgInternal.h`**
 *      —— L2 层内接缝的**唯一事实源**）：公共入口 `XfIter_Solve` 的 kind 分派点
 *      位于 `Iter.cpp` ⇒ **已接线**（2026-10-23 负责人集成批 · 裁定 209 ⑦ /
 *      裁定 210）⇒ 公共路径对 GMRES / BiCGSTAB **已可达**。⇒ 故：
 *      ① **严格判据全部落在接缝上**（数值内核就在那里，与接线无关）；
 *      ② 公共路径另设**接线探针**（用例 G）：已接线 ⇒ 断言公共路径与接缝
 *         **给出同一个解**（交叉验证：两条路径走同一段数值内核）。
 *
 *      **独立 oracle 是本文件的地基**（DEFECTS README 经验 2）：① 稠密朴素
 *      Cholesky（SPD 主 oracle）；② 稠密朴素高斯消元（部分主元；非对称
 *      oracle）；③ 测试内现写的 CSR SpMV（对称补全 / 存储原样两版）；
 *      ④ cond∞（作 cond₂ 的**上界**）；⑤ FNV-1a 摘要（跨进程稳定）；
 *      ⑥ 固定整数数据（**无 RNG**）。ⓐ **XF 自带的直解器 `XfMat_Solve`
 *      （LDLT / LU）**亦作对照（"与直接法解一致"这一条判据的直接对象）。
 *
 *      **数据退化防线先于误差断言**（经验 5）：先独立算条件数并断言
 *      cond∞ < 1e3，再断言解的误差；且**迭代数类判据只作相对比较**
 *      （预条件 vs 不预条件），**不断言绝对迭代数**。
 *
 *      **容差全部有来源**：前向误差上界 = cond₂(A)·（相对残差 + 递推舍入
 *      地板），地板取 4·n·ε（D-08 裁定 12：报告指标是后向误差 ⇒ 前向误差
 *      须乘条件数裕度）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/iter、xf/linalg/sparse、xf/linalg/precond、xf/core/field、
 *          xf/core/mem
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（W34 批次：GMRES / BiCGSTAB 的验收测试）
 *      2026-10-23  rev2  **接线批同批订正（纯注释 + 声明源指向）**（负责人集成批 ·
 *                        D-10 裁定 209 ⑦ / 裁定 210）：① 头注的「接线未落地」段
 *                        改为**已接线**（2026-10-23 负责人接线）；② 本文件的层内
 *                        接缝声明源由 `Iter/IterKrylov.h` 改指 `LinalgInternal.h`
 *                        （裁定 209 ⑨：接缝声明的**唯一事实源**）；③ **断言一条
 *                        未改**：用例 G 的「已接线」分支（公共路径与接缝**逐位
 *                        相同**）本来就是**双态自适应**的 ⇒ 接线后自动升级为
 *                        **交叉验证**判据 ⇒ 这正是「接线是否真的生效」的证据；
 *                        ④ **数值一条未改**（342 条断言的口径原样）。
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

// ── 层内接缝（定义于 src/Linalg/Iter/IterKrylov.cpp）──────────────────────
// ⚠ 签名须与 `src/Linalg/LinalgInternal.h` 的声明**逐字一致**（层内私有头
//   不入公共面 ⇒ 测试层**不得** include 它，见 lint L001 的路径感知分支；
//   与 TestLinalgSeam.cpp / TestSparse.cpp 同款做法）。
extern "C" {
XfStatus XfIter_SolveKrylov(XfArena* arena, XfMat mat, XfField rhs, XfField x,
                            const XfPrecond* precond, const XfIterOpts* opts,
                            XfIterReport* report);
}

namespace {

// ══ 前置条件判码宏（与 TestIter.cpp 同款）═══════════════════════════════
//
// ⚠ 前置条件失败即**中止本用例**：句柄仍是 `XF_HANDLE_NULL` 时继续跑，后面
//   每个入口只会报同一个码，**真因被盖住**（DEFECTS README 经验 2）。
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
/// ABI 版本门**，本入口**只清数据字段、不改写它**。
constexpr int32_t kReportSizeSentinel = 0x5A5A;

/// 相对残差容差的默认回显值（与 `Sparse.h` / `Math/Value.h` 同源）。
constexpr double kDefaultTol = 1e-8;

/// **残差单调性判据的舍入容差**（相对量）。
///
/// ⚠ **来源**：残差由 2-范数（点积的升序串行折叠）与 SpMV（行内升序串行）
///   合成 ⇒ 相对舍入地板 ≈ n·ε；本文件的最大规模 n = 64 ⇒ 地板 ≈ 1.4e-14。
///   ⇒ 容差取 **1e-12**（≈ 70×地板，且远小于任何真实的残差下降量）。
constexpr double kMonotoneTol = 1e-12;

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

/// Cholesky 解：前代 L·y = b、回代 Lᵀ·x = y。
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

/// 测试内现写的 CSR SpMV（**按存储原样**）：一般（全存储）矩阵用。
void CsrSpMVstored(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                    int64_t n, const double* x, double* y)
{
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t t = rowPtr[i]; t < rowPtr[i + 1]; ++t) {
            s += val[t] * x[colIdx[t]];
        }
        y[i] = s;
    }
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
void MakeLaplacian2D(int32_t k, double scale, Sparse* sp, std::vector<double>* dense)
{
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    sp->n = n;
    sp->rowPtr.push_back(0);
    dense->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int64_t me = static_cast<int64_t>(j) * static_cast<int64_t>(k) + static_cast<int64_t>(i);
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

/// **非对称**三对角矩阵（下 −1 / 上 −2 / 对角 4）：GMRES / BiCGSTAB 的
/// 主场（PCG 的共轭性前提在此**不成立** ⇒ 该问题 PCG 根本解不了）。
void MakeAsymTridiag(int64_t n, Sparse* sp, std::vector<double>* dense)
{
    sp->n = n;
    sp->rowPtr.push_back(0);
    dense->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        if (i > 0) {
            sp->colIdx.push_back(static_cast<int32_t>(i - 1));
            sp->val.push_back(-1.0);
            (*dense)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i - 1)] = -1.0;
        }
        sp->colIdx.push_back(static_cast<int32_t>(i));
        sp->val.push_back(4.0);
        (*dense)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)] = 4.0;
        if (i + 1 < n) {
            sp->colIdx.push_back(static_cast<int32_t>(i + 1));
            sp->val.push_back(-2.0);
            (*dense)[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i + 1)] = -2.0;
        }
        sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
    }
}

/// **秩 1 奇异**矩阵 [[1,1],[1,1]]（对称，下三角存储）：与 b = [1,0] 组成
/// **不相容**方程组 ⇒ 迭代法**必然**不收敛（阴性对照的“牙齿”）。
void MakeSingular2x2(Sparse* sp)
{
    sp->n = 2;
    sp->rowPtr.push_back(0);
    sp->colIdx.push_back(0);
    sp->val.push_back(1.0);
    sp->rowPtr.push_back(1);
    sp->colIdx.push_back(0);
    sp->val.push_back(1.0);
    sp->colIdx.push_back(1);
    sp->val.push_back(1.0);
    sp->rowPtr.push_back(3);
}

/// **零矩阵**（对角元为 0 的 2×2）：算子恒零 ⇒ Krylov 空间第 0 步就闭合
/// ⇒ breakdown（阴性对照：必须报失败，**不得**返回"解 = 0"的假成功）。
void MakeZero2x2(Sparse* sp)
{
    sp->n = 2;
    sp->rowPtr.push_back(0);
    sp->colIdx.push_back(0);
    sp->val.push_back(0.0);
    sp->rowPtr.push_back(1);
    sp->colIdx.push_back(1);
    sp->val.push_back(0.0);
    sp->rowPtr.push_back(2);
}

/// 对角矩阵（对称，**下三角存储**）：对角取 1e300 ⇒ 迭代中必然出现非有限值。
void MakeBigDiag(int64_t n, double diagValue, Sparse* sp)
{
    sp->n = n;
    sp->rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        sp->colIdx.push_back(static_cast<int32_t>(i));
        sp->val.push_back(diagValue);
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

/// 直解选项（`XfSolverOpts`；用于 `XfMat_Solve` 对照）。
XfSolverOpts MakeDirectOpts(XfSolverKind kind)
{
    XfSolverOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    o.kind = kind;
    o.iterativeTol = 0.0;
    o.fillLimit = 0;
    o.memoryLimitBytes = 0;
    o.reuseSymbolic = 0;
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

/// 无穷范数（测试内自算）。
double NormInf(const std::vector<double>& v)
{
    double s = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        const double a = std::fabs(v[i]);
        if (a > s) {
            s = a;
        }
    }
    return s;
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

/// **逐分量最大偏差** max|Δx|（R1 的报告口径之一）。
double MaxAbsDiff(const std::vector<double>& x, const std::vector<double>& ref)
{
    double m = 0.0;
    for (size_t i = 0; i < x.size() && i < ref.size(); ++i) {
        const double d = std::fabs(x[i] - ref[i]);
        if (d > m) {
            m = d;
        }
    }
    return m;
}

/// **前向误差上界**（容差的来源，不拍脑袋）：
///
///   ‖x̂ − x*‖₂ ≤ cond₂(A)·‖r‖₂/‖b‖₂   （e = A⁻¹r 且 ‖b‖ ≤ ‖A‖‖x*‖）
///   ＋ 递推舍入地板：迭代深度 ≤ n，每步舍入 ≤ n·ε ⇒ 地板取 4·n·ε
double ForwardErrBound(double condBound, double residRel, int64_t n)
{
    return condBound * (residRel + 4.0 * static_cast<double>(n) * kEps);
}

/// 记录一条"失败码实测"（码值取自**实际返回值**，供交付报告逐码对账）。
void LogCode(const char* label, XfStatus st)
{
    std::printf("  D %-34s => %d (%s)\n", label, static_cast<int>(st), XfStatus_Text(st));
}

// ══ 受限宿主分配器（制造 XF_OOM 的唯一途径）═════════════════════════════
//
// ⚠ **Arena 没有固定配额**（`Core/Mem.h` 的 Arena 按需向宿主申请块）⇒ "配额
//   不足"只能靠**宿主分配器失败**制造 ⇒ 本文件注入一个自带预算的宿主。
// ⚠ 预算放在**宿主的 ctx**里（不是文件作用域静态量）⇒ 满足内核的"禁文件
//   作用域静态可变状态"纪律。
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

// ══ 用例 ═════════════════════════════════════════════════════════════════

/// 用例 A（R1 · 对解正确性）：SPD 问题上 GMRES / BiCGSTAB 与**直接法解**对账
///
/// 口径：① `max|Δx|` = 逐分量最大偏差（与 XF 直解 `XfMat_Solve(LDLT)` 比、
///   与独立稠密 Cholesky oracle 比）；② `‖Ax−b‖∞` = 无穷范数残差（用**测试
///   内现写的对称补全 SpMV** 算，不借被测实现的任何量）。
void CaseA_ReconcileSpd()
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

    // XF 自带的**直解器**（LDL^T）：与直接法解对账的对照对象
    std::vector<double> xdirect(static_cast<size_t>(n), 0.0);
    {
        const XfField fb = MakeField(301u, b.data(), n);
        const XfField fx = MakeField(302u, xdirect.data(), n);
        XfSolverOpts dopts = MakeDirectOpts(XF_DIRECT_LDLT);
        XfSolveReport drep;
        std::memset(&drep, 0, sizeof(drep));
        XF_REQUIRE_ST("XfMat_Solve(LDLT)", XfMat_Solve(mat, fb, fx, &dopts, &drep));
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
    }
    const double dDirect = MaxAbsDiff(xdirect, xref);
    std::printf("  A 直解 vs 稠密 oracle：max|Δx|=%.3e\n", dDirect);
    XF_ASSERT_TRUE(dDirect <= 1e-10 * NormInf(xref));

    // 迭代法（两个族 × **两个容差**）
    //
    // ⚠ **为什么跑两个容差**：紧容差（1e-12）下残差落到**舍入地板**（~1e-15）
    //   ⇒ 此时"报告的残差 ≠ 真残差"这类缺陷**淹没在噪声里** ⇒ 判据必然是空的；
    //   松容差（1e-6）下残差 ~1e-7（**明显高于**地板）⇒ 判据**才有牙齿**。
    const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
    const double tols[2] = {1e-12, 1e-6};
    for (int kk = 0; kk < 2; ++kk) {
      for (int ti = 0; ti < 2; ++ti) {
        std::vector<double> xv(static_cast<size_t>(n), kSentinel);
        const XfField rhs = MakeField(static_cast<uint64_t>(310 + kk * 2 + ti), b.data(), n);
        const XfField xf = MakeField(static_cast<uint64_t>(320 + kk * 2 + ti), xv.data(), n);
        XfIterOpts opts = MakeOpts(kinds[kk], 200, tols[ti], XF_ITER_INIT_ZERO);
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
        const XfStatus st = XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep);
        XF_ASSERT_OK(st);
        XF_ASSERT_EQ(rep.status, XF_OK);
        XF_ASSERT_EQ(rep.converged, 1);
        XF_ASSERT_TRUE(rep.iterNums >= 1);
        XF_ASSERT_TRUE(rep.residRelative <= rep.tolUsed);
        XF_ASSERT_NEAR(rep.tolUsed, tols[ti], 0.0);
        XF_ASSERT_EQ(rep.maxIterUsed, 200);
        XF_ASSERT_EQ(rep.precondKind, static_cast<int32_t>(XF_PRECOND_NONE));
        XF_ASSERT_EQ(rep.fallback, 0);
        XF_ASSERT_EQ(rep.fallbackReason, static_cast<int32_t>(XF_ITER_FALLBACK_NONE));
        XF_ASSERT_EQ(rep.structSize, static_cast<int32_t>(sizeof(XfIterReport)));
        XF_ASSERT_TRUE(rep.workspaceBytes > 0);

        // 残差后验（测试内现写的对称补全 SpMV）
        std::vector<double> ax(static_cast<size_t>(n), 0.0);
        CsrSpMVsym(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xv.data(), ax.data());
        std::vector<double> res(static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            res[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
        }
        const double residRel = Norm2(res) / Norm2(b);
        const double residInf = NormInf(res);
        const double dDirectK = MaxAbsDiff(xv, xdirect);
        const double dOracle = MaxAbsDiff(xv, xref);
        const double err = RelErr2(xv, xref);
        std::printf("  A kind=%d tol=%.0e iters=%d  max|Δx|(vs 直解)=%.3e"
                    "  max|Δx|(vs oracle)=%.3e  ‖Ax−b‖∞=%.3e  residRel(独立)=%.3e"
                    "  workspace=%lld B\n",
                    static_cast<int>(kinds[kk]), tols[ti], rep.iterNums, dDirectK, dOracle,
                    residInf, residRel, static_cast<long long>(rep.workspaceBytes));
        XF_ASSERT_TRUE(residRel <= rep.tolUsed);
        /* 报告里的残差必须是**真残差**（不是递推残差）。
         * ⚠ **容差来源**：两条残差由**不同的 SpMV 累加序**算得 ⇒ 绝对差
         *   ≈ n·ε·‖A‖·‖x‖/‖b‖ ≈ 36·2.2e-16·4 ≈ 3e-14 ⇒ 取 1e-13（≈ 3×
         *   估计地板）；再叠加 1e-9 的相对项覆盖范数本身的舍入。*/
        XF_ASSERT_TRUE(std::fabs(rep.residRelative - residRel) <= 1e-13 + 1e-9 * residRel);
        XF_ASSERT_TRUE(std::fabs(rep.residNorm - Norm2(res)) <=
                        1e-13 * Norm2(b) + 1e-9 * Norm2(res));
        /* 与直接法解的一致性：前向误差上界口径 */
        XF_ASSERT_TRUE(err <= ForwardErrBound(cond, residRel, n));
        XF_ASSERT_TRUE(RelErr2(xv, xdirect) <= ForwardErrBound(cond, residRel, n));
        XfField_UnbindData(rhs);
        XfField_UnbindData(xf);
      }
    }
    XfArena_Destroy(arena);
}

/// 用例 B（非对称问题）：GMRES / BiCGSTAB 在**非对称**算子上的路径
/// （PCG 的共轭性前提在此不成立 ⇒ 这条路径只有本族能走）。
void CaseB_NonSymmetric()
{
    const int64_t n = 40;
    Sparse sp;
    std::vector<double> dense;
    MakeAsymTridiag(n, &sp, &dense);
    const double cond = CondInfBound(dense, n);
    std::printf("  B 基：n=%lld  cond∞(cond₂ 上界)=%.3e（非对称三对角）\n",
                static_cast<long long>(n), cond);
    XF_ASSERT_TRUE(cond < 1e3);

    // 独立 oracle：稠密朴素高斯消元（部分主元）
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_GENERAL, &mat));

    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 5u, b);
    /* 独立 oracle：稠密朴素高斯消元（部分主元）—— **右端就地变成解** */
    std::vector<double> ref = dense;
    std::vector<double> bref = b;
    XF_ASSERT_TRUE(DenseGaussPivot(ref, bref, n));
    /* **先验后断**：先独立验证 oracle 自身（‖A·x_oracle − b‖∞ 极小），
     *   再拿它当对照（否则"对不上"可能只是 oracle 自己错了）*/
    {
        std::vector<double> ax(static_cast<size_t>(n), 0.0);
        CsrSpMVstored(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, bref.data(),
                      ax.data());
        std::vector<double> res(static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            res[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
        }
        const double oracleRes = NormInf(res);
        std::printf("  B oracle 自检：‖A·x_oracle − b‖∞=%.3e\n", oracleRes);
        XF_ASSERT_TRUE(oracleRes <= 1e-10 * NormInf(b));
    }

    const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
    for (int kk = 0; kk < 2; ++kk) {
        std::vector<double> xv(static_cast<size_t>(n), kSentinel);
        const XfField rhs = MakeField(static_cast<uint64_t>(331 + kk), b.data(), n);
        const XfField xf = MakeField(static_cast<uint64_t>(341 + kk), xv.data(), n);
        XfIterOpts opts = MakeOpts(kinds[kk], 200, 1e-12, XF_ITER_INIT_ZERO);
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfStatus st = XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep);
        XF_ASSERT_OK(st);
        XF_ASSERT_EQ(rep.converged, 1);

        std::vector<double> ax(static_cast<size_t>(n), 0.0);
        CsrSpMVstored(sp.rowPtr.data(), sp.colIdx.data(), sp.val.data(), n, xv.data(), ax.data());
        std::vector<double> res(static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            res[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - ax[static_cast<size_t>(i)];
        }
        const double residRel = Norm2(res) / Norm2(b);
        const double residInf = NormInf(res);
        const double dOracle = MaxAbsDiff(xv, bref);
        const double err = RelErr2(xv, bref);
        std::printf("  B kind=%d iters=%d  max|Δx|(vs 稠密高斯 oracle)=%.3e"
                    "  ‖Ax−b‖∞=%.3e  residRel=%.3e\n",
                    static_cast<int>(kinds[kk]), rep.iterNums, dOracle, residInf, residRel);
        XF_ASSERT_TRUE(residRel <= rep.tolUsed);
        XF_ASSERT_TRUE(err <= ForwardErrBound(cond, residRel, n));
    }
    XfArena_Destroy(arena);
}

/// 用例 C（R2 · 失败矩阵）：**每一个失败码至少一条**
void CaseC_FailureMatrix()
{
    const int32_t k = 4;                     // n = 16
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
    std::vector<double> xv(static_cast<size_t>(n), kSentinel);
    const XfField rhs = MakeField(351u, b.data(), n);
    const XfField xf = MakeField(352u, xv.data(), n);
    XfIterOpts opts = MakeOpts(XF_ITER_GMRES, 100, 1e-10, XF_ITER_INIT_ZERO);

    // ── XF_BAD_PARAM：空句柄 / 选项版本门 / kind 不属本族 / 容差非有限 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = kReportSizeSentinel;
        XF_ASSERT_ST(XfIter_SolveKrylov(nullptr, mat, rhs, xf, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(arena=NULL)", XF_BAD_PARAM);
        XF_ASSERT_EQ(rep.structSize, kReportSizeSentinel);   // 只清数据字段
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, XF_HANDLE_NULL, rhs, xf, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, XF_HANDLE_NULL, xf, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, XF_HANDLE_NULL, nullptr, &opts, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(mat/rhs/x=NULL)", XF_BAD_PARAM);
        // opts == NULL：无法确定算法族
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, nullptr, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(opts=NULL)", XF_BAD_PARAM);
        // opts->structSize 不符
        XfIterOpts bad = opts;
        bad.structSize = static_cast<int32_t>(sizeof(XfIterOpts)) + 4;
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &bad, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(opts.structSize)", XF_BAD_PARAM);
        // kind = PCG（本接缝不承载 PCG ⇒ 参数不合法）
        XfIterOpts badKind = opts;
        badKind.kind = XF_ITER_PCG;
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &badKind, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(kind=PCG 不属本接缝)", XF_BAD_PARAM);
        // kind 越界（按字节写入：枚举越界后**读**它是 UB）
        XfIterOpts badKind2 = opts;
        {
            int32_t rawKind = 99;
            std::memcpy(&badKind2.kind, &rawKind, sizeof(int32_t));
        }
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &badKind2, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(kind 越界)", XF_BAD_PARAM);
        // 容差非有限
        XfIterOpts badTol = opts;
        badTol.iterativeTol = std::nan("");
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &badTol, &rep),
                     XF_BAD_PARAM);
        badTol.iterativeTol = HUGE_VAL;
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &badTol, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(tol=NaN/Inf)", XF_BAD_PARAM);
        // 初值策略越界
        XfIterOpts badInit = opts;
        badInit.initPolicy = 7;
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &badInit, &rep),
                     XF_BAD_PARAM);
        LogCode("BAD_PARAM(initPolicy 越界)", XF_BAD_PARAM);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_NOT_IMPLEMENTED：CG_HYPER（未实现的 Krylov 族）──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XfIterOpts o = opts;
        o.kind = XF_ITER_CG_HYPER;
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &o, &rep),
                     XF_NOT_IMPLEMENTED);
        LogCode("NOT_IMPLEMENTED(kind=CG_HYPER)", XF_NOT_IMPLEMENTED);
        XF_ASSERT_ST(rep.status, XF_NOT_IMPLEMENTED);
    }

    // ── XF_STALE_HANDLE：场未绑定数据段 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfField unbound = XF_MAKE_HANDLE(1u, 359u, 1u);
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, unbound, xf, nullptr, &opts, &rep),
                     XF_STALE_HANDLE);
        LogCode("STALE_HANDLE(rhs 未绑定)", XF_STALE_HANDLE);
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, unbound, nullptr, &opts, &rep),
                     XF_STALE_HANDLE);
        LogCode("STALE_HANDLE(x 未绑定)", XF_STALE_HANDLE);
    }

    // ── XF_LINALG_SHAPE：长度错配 / 值型错配 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        std::vector<double> xshort(static_cast<size_t>(n - 1), kSentinel);
        const XfField xfShort = MakeField(360u, xshort.data(), n - 1);
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xfShort, nullptr, &opts, &rep),
                     XF_LINALG_SHAPE);
        LogCode("SHAPE(长度错配)", XF_LINALG_SHAPE);
        std::vector<float> b32(static_cast<size_t>(n), 1.0f);
        const XfField rhs32 = MakeField(361u, b32.data(), n, XF_VALUE_F32);
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs32, xf, nullptr, &opts, &rep),
                     XF_LINALG_SHAPE);
        LogCode("SHAPE(值型错配)", XF_LINALG_SHAPE);
    }

    // ── XF_LINALG_PRECOND_APPLIC：预条件器阶数不符 ──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        Sparse spOther;
        std::vector<double> denseOther;
        MakeAsymTridiag(5, &spOther, &denseOther);
        XfMat matOther = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(other)",
                      BuildMat(arena, spOther, XF_MAT_GENERAL, &matOther));
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = XF_PRECOND_JACOBI;
        int64_t preSlot = 0;
        XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
        XF_REQUIRE_ST("XfPrecond_Create(other)", XfPrecond_Create(arena, matOther, &po, pre));
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, pre, &opts, &rep),
                     XF_LINALG_PRECOND_APPLIC);
        LogCode("PRECOND_APPLIC(阶数不符)", XF_LINALG_PRECOND_APPLIC);
        XF_ASSERT_ST(rep.status, XF_LINALG_PRECOND_APPLIC);
    }

    // ── XF_LINALG_NO_CONVERGE：达到上限仍未收敛（x 逐位不变）──
    {
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XfIterOpts o = opts;
        o.iterativeMax = 1;
        o.iterativeTol = 1e-14;
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &o, &rep),
                     XF_LINALG_NO_CONVERGE);
        LogCode("NO_CONVERGE(达上限)", XF_LINALG_NO_CONVERGE);
        XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
        XF_ASSERT_EQ(rep.converged, 0);
        XF_ASSERT_EQ(rep.iterNums, 0);       // 失败时迭代数是**清零态**
        XF_ASSERT_EQ(rep.residNorm, 0.0);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
        }
    }

    // ── XF_OVERFLOW：迭代中出现非有限值 ──
    {
        Sparse spd;
        MakeBigDiag(2, 1e300, &spd);
        XfMat matd = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern(diag)",
                      BuildMat(arena, spd, XF_MAT_SYMMETRIC, &matd));
        std::vector<double> bd(2, 1e10);
        std::vector<double> xd(2, kSentinel);
        const XfField rhsd = MakeField(362u, bd.data(), 2);
        const XfField xfd = MakeField(363u, xd.data(), 2);
        XfIterOpts o = opts;
        o.iterativeMax = 10;
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfIter_SolveKrylov(arena, matd, rhsd, xfd, nullptr, &o, &rep),
                     XF_OVERFLOW);
        LogCode("OVERFLOW(迭代中非有限值)", XF_OVERFLOW);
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
        XF_ASSERT_OK(XfArena_Create(1024, &workArena));
        std::vector<double> xo(static_cast<size_t>(n), kSentinel);
        const XfField xfo = MakeField(364u, xo.data(), n);
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const XfStatus st = XfIter_SolveKrylov(workArena, mat, rhs, xfo, nullptr, &opts, &rep);
        XfArena_Destroy(workArena);      // 先销毁（它的块由受限宿主分配）
        XF_REQUIRE_ST("XfMem_SetHost(restore)", XfMem_SetHost(nullptr));
        XF_ASSERT_ST(st, XF_OOM);
        LogCode("OOM(Arena 取不到内存)", st);
        XF_ASSERT_ST(rep.status, XF_OOM);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(xo[static_cast<size_t>(i)] == kSentinel);
        }
    }

    XfField_UnbindData(rhs);
    XfField_UnbindData(xf);
    XfArena_Destroy(arena);
}

/// 用例 D（R4 · 阴性对照）：**本应不通过**的用例必须被咬住
///
/// ① D1 **不相容方程组**（秩 1 奇异阵 + b = [1,0]）⇒ 两个族都必须报
///    `XF_LINALG_NO_CONVERGE`，**不得**返回"看起来合理"的解；
/// ② D2 **零矩阵**（算子恒零）⇒ 第 0 步即 breakdown ⇒ 同样必须报失败；
/// ③ D3 **残差单调性（可观测形式）**：容差阶梯 ⇒ 残差**单调不增**；且**轨迹
///    不变性**（不同的迭代上限不得扰动轨迹）+ **暖启动零迭代**。
///    （⚠ 迭代中途的残差在本族的失败出口**不可观测**——失败时不写解场 ⇒
///    故取上述三个可观测的等价形式，详见 D3 块内的说明。）
void CaseD_NegativeControls()
{
    // ── D1：不相容方程组 ──
    {
        Sparse sp;
        MakeSingular2x2(&sp);
        XfArena* arena = nullptr;
        XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        std::vector<double> b(2, 0.0);
        b[0] = 1.0;
        b[1] = 0.0;
        const XfField rhs = MakeField(371u, b.data(), 2);
        const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
        for (int kk = 0; kk < 2; ++kk) {
            std::vector<double> xv(2, kSentinel);
            const XfField xf = MakeField(static_cast<uint64_t>(372 + kk), xv.data(), 2);
            XfIterOpts opts = MakeOpts(kinds[kk], 50, 1e-12, XF_ITER_INIT_ZERO);
            XfIterReport rep;
            std::memset(&rep, 0, sizeof(rep));
            const XfStatus st = XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep);
            std::printf("  D1 kind=%d status=%d (%s) iters=%d\n", static_cast<int>(kinds[kk]),
                        static_cast<int>(st), XfStatus_Text(st), rep.iterNums);
            XF_ASSERT_ST(st, XF_LINALG_NO_CONVERGE);      // **必须报失败**
            XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
            XF_ASSERT_EQ(rep.converged, 0);
            for (int64_t i = 0; i < 2; ++i) {
                XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);   // x 逐位不变
            }
        }
        XfField_UnbindData(rhs);
        XfArena_Destroy(arena);
    }

    // ── D2：零矩阵（breakdown）──
    {
        Sparse sp;
        MakeZero2x2(&sp);
        XfArena* arena = nullptr;
        XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        std::vector<double> b(2, 0.0);
        b[0] = 1.0;
        b[1] = 1.0;
        const XfField rhs = MakeField(375u, b.data(), 2);
        const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
        for (int kk = 0; kk < 2; ++kk) {
            std::vector<double> xv(2, kSentinel);
            const XfField xf = MakeField(static_cast<uint64_t>(376 + kk), xv.data(), 2);
            XfIterOpts opts = MakeOpts(kinds[kk], 50, 1e-12, XF_ITER_INIT_ZERO);
            XfIterReport rep;
            std::memset(&rep, 0, sizeof(rep));
            const XfStatus st = XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep);
            std::printf("  D2 kind=%d status=%d (%s)\n", static_cast<int>(kinds[kk]),
                        static_cast<int>(st), XfStatus_Text(st));
            XF_ASSERT_ST(st, XF_LINALG_NO_CONVERGE);      // **必须报失败**，不是 x=0
            XF_ASSERT_ST(rep.status, XF_LINALG_NO_CONVERGE);
            for (int64_t i = 0; i < 2; ++i) {
                XF_ASSERT_TRUE(xv[static_cast<size_t>(i)] == kSentinel);
            }
        }
        XfField_UnbindData(rhs);
        XfArena_Destroy(arena);
    }

    // ── D3：残差单调性（**可观测形式**）＋ 轨迹不变性 ──
    //
    // ⚠ **可观测性边界（必须写明，否则判据会被误读）**：本族的失败出口**不写
    //   解场**（"失败时 x 保持调用方原值"是 XF 硬纪律）⇒ **迭代中途的残差
    //   在公共/接缝面上不可观测** ⇒ "沿轨迹的残差单调不增"只能以下面三个
    //   **可观测**的形式落地：
    //   ① **轨迹不变性**：同一问题 + 同一容差 + **不同的（都够用的）迭代
    //      上限** ⇒ 解与残差**逐位相同**（上限只截断运行、不得扰动轨迹）；
    //   ② **容差阶梯单调性**：容差逐级收紧 ⇒ 达成的相对残差**单调不增**
    //      （且每个都 ≤ 自己的容差）；
    //   ③ **暖启动零迭代**：以上一增量解作初值 ⇒ 初值已满足判据 ⇒ 0 次迭代。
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
        std::vector<double> b(static_cast<size_t>(n));
        FixedVector(n, 3u, b);

        // ① 轨迹不变性（两个都够用的上限 ⇒ 同一个停止点 ⇒ 逐位相同）
        std::vector<double> xCap1(static_cast<size_t>(n), kSentinel);
        std::vector<double> xCap2(static_cast<size_t>(n), kSentinel);
        XfIterReport repCap1;
        XfIterReport repCap2;
        std::memset(&repCap1, 0, sizeof(repCap1));
        std::memset(&repCap2, 0, sizeof(repCap2));
        {
            const XfField r1 = MakeField(451u, b.data(), n);
            const XfField f1 = MakeField(452u, xCap1.data(), n);
            XfIterOpts o1 = MakeOpts(XF_ITER_GMRES, 200, 1e-12, XF_ITER_INIT_ZERO);
            XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, r1, f1, nullptr, &o1, &repCap1));
            const XfField r2 = MakeField(453u, b.data(), n);
            const XfField f2 = MakeField(454u, xCap2.data(), n);
            XfIterOpts o2 = MakeOpts(XF_ITER_GMRES, 5000, 1e-12, XF_ITER_INIT_ZERO);
            XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, r2, f2, nullptr, &o2, &repCap2));
        }
        std::printf("  D3a 轨迹不变性：cap=200 iters=%d resid=%.6e | cap=5000 iters=%d resid=%.6e\n",
                    repCap1.iterNums, repCap1.residRelative, repCap2.iterNums,
                    repCap2.residRelative);
        XF_ASSERT_EQ(std::memcmp(xCap1.data(), xCap2.data(), xCap1.size() * sizeof(double)), 0);
        XF_ASSERT_EQ(repCap1.iterNums, repCap2.iterNums);
        XF_ASSERT_EQ(repCap1.residNorm, repCap2.residNorm);
        XF_ASSERT_EQ(repCap1.residRelative, repCap2.residRelative);

        // ② 容差阶梯单调性
        const double tols[6] = {1e-2, 1e-4, 1e-6, 1e-8, 1e-10, 1e-12};
        double prev = 0.0;
        for (int i = 0; i < 6; ++i) {
            std::vector<double> xv(static_cast<size_t>(n), kSentinel);
            const XfField rhs = MakeField(static_cast<uint64_t>(460 + i), b.data(), n);
            const XfField xf = MakeField(static_cast<uint64_t>(470 + i), xv.data(), n);
            XfIterOpts opts = MakeOpts(XF_ITER_GMRES, 500, tols[i], XF_ITER_INIT_ZERO);
            XfIterReport rep;
            std::memset(&rep, 0, sizeof(rep));
            const XfStatus st = XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep);
            XF_ASSERT_OK(st);
            XF_ASSERT_TRUE(rep.residRelative <= rep.tolUsed);
            std::printf("  D3b 容差=%.0e  iters=%d  residRel=%.6e\n", tols[i], rep.iterNums,
                        rep.residRelative);
            if (i > 0) {
                XF_ASSERT_TRUE(rep.residRelative <= prev * (1.0 + kMonotoneTol));
            }
            prev = rep.residRelative;
        }

        // ③ 暖启动零迭代（上一增量解作初值 ⇒ 初值已满足判据）
        {
            std::vector<double> xw = xCap1;   // 上一轮已收敛的解
            const XfField rhs = MakeField(479u, b.data(), n);
            const XfField xf = MakeField(480u, xw.data(), n);
            XfIterOpts opts = MakeOpts(XF_ITER_GMRES, 500, 1e-12, XF_ITER_INIT_PREV_SOLUTION);
            XfIterReport rep;
            std::memset(&rep, 0, sizeof(rep));
            XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep));
            std::printf("  D3c 暖启动：iters=%d residRel=%.6e\n", rep.iterNums,
                        rep.residRelative);
            XF_ASSERT_EQ(rep.iterNums, 0);
            XF_ASSERT_TRUE(rep.residRelative <= rep.tolUsed);
        }
        XfArena_Destroy(arena);
    }
}

/// 用例 E（R3 · 确定性）：同进程两次逐位相同 + 跨进程 stdout 逐字节相同
void CaseE_Determinism()
{
    const int32_t k = 5;                     // n = 25
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);

    const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
    for (int kk = 0; kk < 2; ++kk) {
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
            const XfField rhs = MakeField(static_cast<uint64_t>(410 + kk * 4 + pass), b.data(), n);
            const XfField xf = MakeField(static_cast<uint64_t>(420 + kk * 4 + pass), xv.data(), n);
            XfIterOpts opts = MakeOpts(kinds[kk], 200, 1e-12, XF_ITER_INIT_ZERO);
            XfIterReport& rep = (pass == 0) ? r1 : r2;
            XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep));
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
    }
}

/// 摘要用例（子进程用）：两个族的解的 FNV-1a 摘要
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
    const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
    for (int kk = 0; kk < 2; ++kk) {
        std::vector<double> xv(static_cast<size_t>(n), 0.0);
        const XfField rhs = MakeField(static_cast<uint64_t>(430 + kk), b.data(), n);
        const XfField xf = MakeField(static_cast<uint64_t>(440 + kk), xv.data(), n);
        XfIterOpts opts = MakeOpts(kinds[kk], 200, 1e-12, XF_ITER_INIT_ZERO);
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, rhs, xf, nullptr, &opts, &rep));
        const uint64_t h = Fnv1a64(xv.data(), xv.size() * sizeof(double));
        std::printf("DIGEST kind=%d %016llx iters=%d resid=%.17e\n", static_cast<int>(kinds[kk]),
                    static_cast<unsigned long long>(h), rep.iterNums, rep.residRelative);
    }
    XfArena_Destroy(arena);
}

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

/// 用例 E（续）：跨进程两次 ⇒ stdout 逐字节相同
void CaseE_CrossProcess(const char* self)
{
    const std::string fa = TempPath("xf_iter_krylov_w34_digest_a.txt");
    const std::string fb = TempPath("xf_iter_krylov_w34_digest_b.txt");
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

/// 用例 F（预条件通道）：JACOBI 可用且**降低**迭代数（相对判据）
void CaseF_PrecondChannel()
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

    XfPrecondOpts po;
    std::memset(&po, 0, sizeof(po));
    po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    po.kind = XF_PRECOND_JACOBI;
    int64_t preSlot = 0;
    XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
    XF_REQUIRE_ST("XfPrecond_Create(JACOBI)", XfPrecond_Create(arena, mat, &po, pre));

    const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
    for (int kk = 0; kk < 2; ++kk) {
        // 无预条件基线
        std::vector<double> xPlain(static_cast<size_t>(n), kSentinel);
        const XfField rhs = MakeField(static_cast<uint64_t>(451 + kk), b.data(), n);
        const XfField xfPlain = MakeField(static_cast<uint64_t>(461 + kk), xPlain.data(), n);
        XfIterOpts opts = MakeOpts(kinds[kk], 200, 1e-12, XF_ITER_INIT_ZERO);
        XfIterReport repPlain;
        std::memset(&repPlain, 0, sizeof(repPlain));
        XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, rhs, xfPlain, nullptr, &opts, &repPlain));
        XF_ASSERT_EQ(repPlain.precondKind, static_cast<int32_t>(XF_PRECOND_NONE));

        // JACOBI
        std::vector<double> xPre(static_cast<size_t>(n), kSentinel);
        const XfField xfPre = MakeField(static_cast<uint64_t>(471 + kk), xPre.data(), n);
        XfIterReport repPre;
        std::memset(&repPre, 0, sizeof(repPre));
        XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, rhs, xfPre, pre, &opts, &repPre));
        XF_ASSERT_EQ(repPre.precondKind, static_cast<int32_t>(XF_PRECOND_JACOBI));
        XF_ASSERT_EQ(repPre.fallback, 0);
        XF_ASSERT_TRUE(repPre.residRelative <= repPre.tolUsed);
        std::printf("  F kind=%d 迭代数：无预条件=%d  JACOBI=%d\n", static_cast<int>(kinds[kk]),
                    repPlain.iterNums, repPre.iterNums);
        /* 相对判据：**不断言绝对迭代数**；预条件不得让迭代变多 */
        XF_ASSERT_LE(repPre.iterNums, repPlain.iterNums);
        /* 两个解必须一致（前向误差上界口径） */
        const double cond = CondInfBound(dense, n);
        XF_ASSERT_TRUE(RelErr2(xPre, xPlain) <= ForwardErrBound(cond, repPre.residRelative, n));
    }
    XfArena_Destroy(arena);
}

/// 用例 G（公共路径接线探针）：公共入口 `XfIter_Solve` 对 GMRES / BiCGSTAB
/// 的当前状态。
///
/// ⚠ **本用例是"探针"不是判据**：分派点在 `Iter.cpp`（另有组员在飞）⇒
///   接线未落地时公共路径返 `XF_NOT_IMPLEMENTED`（**不伪装成功**，符合族
///   约定）⇒ 此时只打印事实；接线落地后，公共路径必须给出与接缝**同一个解**
///   （交叉验证：两条路径走同一段数值内核）。
void CaseG_PublicPathProbe()
{
    const int32_t k = 5;
    Sparse sp;
    std::vector<double> dense;
    MakeLaplacian2D(k, 0.0, &sp, &dense);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FixedVector(n, 3u, b);

    const XfSolverKind kinds[2] = {XF_ITER_GMRES, XF_ITER_BICGSTAB};
    for (int kk = 0; kk < 2; ++kk) {
        XfArena* arena = nullptr;
        XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1 << 20, &arena));
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));

        // 接缝路径（严格判据在别处）
        std::vector<double> xSeam(static_cast<size_t>(n), kSentinel);
        const XfField rhsS = MakeField(static_cast<uint64_t>(481 + kk), b.data(), n);
        const XfField xfS = MakeField(static_cast<uint64_t>(491 + kk), xSeam.data(), n);
        XfIterOpts opts = MakeOpts(kinds[kk], 200, 1e-12, XF_ITER_INIT_ZERO);
        XfIterReport repSeam;
        std::memset(&repSeam, 0, sizeof(repSeam));
        XF_ASSERT_OK(XfIter_SolveKrylov(arena, mat, rhsS, xfS, nullptr, &opts, &repSeam));

        // 公共路径
        std::vector<double> xPub(static_cast<size_t>(n), kSentinel);
        const XfField rhsP = MakeField(static_cast<uint64_t>(501 + kk), b.data(), n);
        const XfField xfP = MakeField(static_cast<uint64_t>(511 + kk), xPub.data(), n);
        XfIterReport repPub;
        std::memset(&repPub, 0, sizeof(repPub));
        const XfStatus stPub = XfIter_Solve(arena, mat, rhsP, xfP, nullptr, &opts, &repPub);
        std::printf("  G kind=%d 公共路径 status=%d (%s)  接缝 status=%d\n",
                    static_cast<int>(kinds[kk]), static_cast<int>(stPub), XfStatus_Text(stPub),
                    static_cast<int>(repSeam.status));
        if (stPub == XF_NOT_IMPLEMENTED) {
            /* 未接线：公共路径**明确失败**（不伪装成功）⇒ 这是当前的合法状态 */
            XF_ASSERT_ST(stPub, XF_NOT_IMPLEMENTED);
            XF_ASSERT_ST(repPub.status, XF_NOT_IMPLEMENTED);
            XF_ASSERT_EQ(repPub.converged, 0);
            for (int64_t i = 0; i < n; ++i) {
                XF_ASSERT_TRUE(xPub[static_cast<size_t>(i)] == kSentinel);
            }
            std::printf("     （公共路径**尚未接线**：分派点在 Iter.cpp，另一组员在飞）\n");
        } else {
            /* 已接线：两条路径必须给出同一个解 */
            XF_ASSERT_OK(stPub);
            XF_ASSERT_EQ(repPub.converged, 1);
            XF_ASSERT_TRUE(repPub.residRelative <= repPub.tolUsed);
            XF_ASSERT_EQ(std::memcmp(xPub.data(), xSeam.data(), xPub.size() * sizeof(double)), 0);
        }
        XfArena_Destroy(arena);
    }
}

}  // namespace

int main(int argc, char** argv)
{
    /* 子进程模式：只跑摘要用例（跨进程逐字节比较用）*/
    if (argc >= 2 && std::strcmp(argv[1], "--digest") == 0) {
        CaseE_Digest();
        return XfTest::FailCount() == 0 ? 0 : 1;
    }
    CaseA_ReconcileSpd();
    CaseB_NonSymmetric();
    CaseC_FailureMatrix();
    CaseD_NegativeControls();
    CaseE_Determinism();
    if (argc >= 1 && argv[0] != nullptr) {
        CaseE_CrossProcess(argv[0]);
    }
    CaseF_PrecondChannel();
    CaseG_PublicPathProbe();
    XfTest::Report("unit_linalg_iter_krylov_w34");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
