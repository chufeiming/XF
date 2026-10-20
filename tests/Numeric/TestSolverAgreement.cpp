/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestSolverAgreement.cpp
 *  模块:   tests / numeric（数值门禁）
 *  职责:   GATE-UNI 跨族直解对账：稀疏族（XfMat_*）与稠密族（XfDense_*）在
 *          同一 SPD 问题上的解一致性、奇阵码、以及两族的码义分叉
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本门禁验的是"两个族是否给出同一个解"**，不是"谁对谁错"。理由：稀疏族
 *      与稠密族是**两套独立实现**（消元顺序、存储布局、选主元策略全不同）⇒
 *      解**不会逐位相同** ⇒ 判据只能是**容差内一致**，而容差必须带来源。
 *
 *      **条件数先独立验**：病态问题上"一致"没有意义（两个族可以一致地算错）。
 *      本文件的 cond₂ 由**谱闭式**给出，并经两条**与 XF 实现无关**的路线交叉
 *      验证：① 解析特征向量的残差（证明闭式确实是我造的那个矩阵的谱）
 *      ② 幂迭代（自己写的迭代器，不借用任何被测分解）。
 *
 *      **两侧独立构造同一矩阵**：稀疏侧走 `Sparse.h` 的公共面（对称族**只存
 *      下三角**），稠密侧走 `Dense.h` 的裸 `XfScalar*` 通道（**整填且逐元素
 *      对称**）⇒ 二者存储形态**相反**（本项最容易踩的坑）。构造完再把稀疏侧
 *      **展开**成满阵与稠密侧**逐位比对** ⇒ 证明对账的确实是同一个算子。
 *
 *      **码义分叉显式处理**（D-10 裁定 42 与 `Dense.h` 头注）：
 *      · 稀疏 `XfMat_Solve` 的**无 pivot** LDLᵀ 与稠密 `XfDense_LdltFactor`
 *        的**无 pivot** LDLᵀ：奇阵都报 `XF_LINALG_SINGULAR`；
 *      · 稀疏侧 `kind == XF_ITER_PCG` 返 `XF_NOT_IMPLEMENTED`（该族归
 *        `Linalg/Iter.h`）⇒ **不是**奇阵路径；
 *      · 稀疏侧的长度/值型错配是 `XF_LINALG_SHAPE`（`Sparse.h` rev6）⇒ **不**
 *        拿 `XF_BAD_PARAM` 去断言。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/sparse、xf/linalg/dense、xf/core/mem、xf/core/field、
 *          tests/framework（Assert + Numeric）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（GATE-UNI 跨族直解对账门禁）
 *      2026-10-20  rev2  **自验中抓出并修掉一个真缺陷**（不是放宽判据）：
 *                        逐位比对的辅助函数原按 **n×n 矩阵**索引，却被我拿来
 *                        比**解向量**（长度 n）⇒ **越界读**（DS-A 读越 1296 个
 *                        double）。表现为"两次求解不逐位相同"的假红。
 *                        ⇒ 处置：拆成**矩阵版**与**向量版**两个入口（各有各的
 *                        索引口径），越界随之消失。⚠ 教训：辅助函数的**索引
 *                        口径**必须与被比较对象的形态绑定，否则"判定函数"本身
 *                        会成为缺陷源（`docs/DEFECTS/README.md` 经验 2/3）。
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Dense.h"
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include "Framework/Assert.h"
#include "Framework/Numeric.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

// ══ 前置条件判码宏（与 `TestSolve.cpp` 同款）═════════════════════════════════
//
// ⚠ 不复用 `XF_ASSERT_OK`：框架的断言**记录失败但继续**，而「建 Arena / 建矩阵
//   失败」是**前置条件不成立** —— 带着空句柄继续跑，后面每个入口只会报
//   `XF_STALE_HANDLE`/`SHAPE`，**真因被盖住**。故此处立刻停。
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

// ══ 常量 ════════════════════════════════════════════════════════════════════

/// 单位舍入 u = 2⁻⁵³（`Numeric.h` 的 `kEpsMach` = 2⁻⁵² 是机器精度 ⇒ 单位舍入
/// 是它的一半；容差一律用 u，不用 ε）
constexpr double kU = XfNum::kEpsMach * 0.5;

/// 病态防线（判据 G-1）：cond₂ 上界须 < 1e3 才允许断言精度
constexpr double kCondGuard = 1.0e3;

/// 门禁判据（跨族相对解差上限）
constexpr double kGateRel = 1.0e-10;

// ══ 数据集 ══════════════════════════════════════════════════════════════════

/// 数据集种类
enum class DsKind {
    Laplacian2D,   ///< 5 点 Laplacian（k×k 网格、Dirichlet）
    Block2x2       ///< 2×2 块对角弹簧链
};

/// 数据集描述：矩阵闭式 + 谱闭式（**与任何 XF 实现无关**）
struct Dataset {
    DsKind kind;
    const char* name;
    int64_t n;        ///< 阶数
    int64_t k;        ///< Laplacian 的网格边长
    int64_t blocks;   ///< Block2x2 的块数
    double lamMax;    ///< 谱闭式：最大特征值
    double lamMin;    ///< 谱闭式：最小特征值
};

/// DS-A：5 点 Laplacian（k×k 网格、Dirichlet 边界）。
///
/// 谱闭式：λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))，p,q = 1..k
///   ⇒ λ_max = 4 + 4·cos(π/(k+1))、λ_min = 4 − 4·cos(π/(k+1))
Dataset MakeLaplacian()
{
    const int64_t k = 6;
    const double c = std::cos(XfNum::kPi / static_cast<double>(k + 1));
    Dataset ds;
    ds.kind = DsKind::Laplacian2D;
    ds.name = "DS-A Laplacian2D 6x6";
    ds.n = k * k;
    ds.k = k;
    ds.blocks = 0;
    ds.lamMax = 4.0 + 4.0 * c;
    ds.lamMin = 4.0 - 4.0 * c;
    return ds;
}

/// DS-B：2×2 块对角弹簧链（块 t：[[2, b_t],[b_t, 2]]，b_t = 0.25·(1+t)）。
///
/// 谱闭式：每块特征值 μ± = 2 ± b_t ⇒ 全局谱 = 各块谱之并。
Dataset MakeBlock()
{
    const int64_t m = 7;
    Dataset ds;
    ds.kind = DsKind::Block2x2;
    ds.name = "DS-B Block2x2 x7";
    ds.n = 2 * m;
    ds.k = 0;
    ds.blocks = m;
    ds.lamMax = 2.0 + 0.25 * static_cast<double>(m);
    ds.lamMin = 2.0 - 0.25;
    return ds;
}

/// 矩阵元素的**坐标闭式**（对称：A(i,j) == A(j,i)）。
///
/// ⚠ 这是两侧**共有**的唯一事实源（谱闭式与它同源）⇒ 两侧的**装配**各走各的
///   代码路径（CSR 压缩 / 满阵填充），装配差异由「展开后逐位比对」抓住。
double DsValue(const Dataset& ds, int64_t i, int64_t j)
{
    if (ds.kind == DsKind::Laplacian2D) {
        const int64_t k = ds.k;
        const int64_t xi = i % k;   // 列
        const int64_t yi = i / k;   // 行
        const int64_t xj = j % k;
        const int64_t yj = j / k;
        if (i == j) {
            return 4.0;
        }
        if (yi == yj && (xi + 1 == xj || xj + 1 == xi)) {
            return -1.0;
        }
        if (xi == xj && (yi + 1 == yj || yj + 1 == yi)) {
            return -1.0;
        }
        return 0.0;
    }
    // Block2x2：块号 = 下标 / 2
    const int64_t ti = i / 2;
    const int64_t tj = j / 2;
    if (ti != tj) {
        return 0.0;
    }
    if (i == j) {
        return 2.0;
    }
    return 0.25 * static_cast<double>(ti + 1);
}

// ══ 两侧的独立构造 ══════════════════════════════════════════════════════════

/// 稀疏矩阵的三件套：行指针 / 列索引 / 数值
struct Csr {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double> val;
    int64_t n = 0;
};

/// 稀疏侧（对称族）：**只存下三角**（`XF_MAT_SYMMETRIC` 的存储约定）。
///
/// ⚠ 行内列索引必须**升序**（`Sparse.h` 的建模式契约）。
void BuildSparseLower(const Dataset& ds, Csr* sp)
{
    sp->rowPtr.clear();
    sp->colIdx.clear();
    sp->val.clear();
    sp->n = ds.n;
    sp->rowPtr.push_back(0);
    for (int64_t i = 0; i < ds.n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            const double v = DsValue(ds, i, j);
            if (v != 0.0) {
                sp->colIdx.push_back(static_cast<int32_t>(j));
                sp->val.push_back(v);
            }
        }
        sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
    }
}

/// 稀疏侧（一般族）：**全存储**（`XF_MAT_GENERAL` 的存储约定）。
void BuildSparseFull(const Dataset& ds, Csr* sp)
{
    sp->rowPtr.clear();
    sp->colIdx.clear();
    sp->val.clear();
    sp->n = ds.n;
    sp->rowPtr.push_back(0);
    for (int64_t i = 0; i < ds.n; ++i) {
        for (int64_t j = 0; j < ds.n; ++j) {
            const double v = DsValue(ds, i, j);
            if (v != 0.0) {
                sp->colIdx.push_back(static_cast<int32_t>(j));
                sp->val.push_back(v);
            }
        }
        sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
    }
}

/// 稠密侧：**整填且逐元素对称**（`Dense.h` 的对称矩阵纪律，与稀疏的"只存下
/// 三角"**相反** —— 本项最容易踩的坑）。
void BuildDenseFull(const Dataset& ds, std::vector<double>* a)
{
    a->assign(static_cast<size_t>(ds.n * ds.n), 0.0);
    for (int64_t i = 0; i < ds.n; ++i) {
        for (int64_t j = 0; j < ds.n; ++j) {
            (*a)[static_cast<size_t>(i * ds.n + j)] = DsValue(ds, i, j);
        }
    }
}

/// 把稀疏侧（CSR）**展开**成满阵 —— 与两侧装配都独立的第三条路径。
void ExpandSparseFull(const Csr& sp, std::vector<double>* full)
{
    full->assign(static_cast<size_t>(sp.n * sp.n), 0.0);
    for (int64_t i = 0; i < sp.n; ++i) {
        const int64_t p0 = sp.rowPtr[static_cast<size_t>(i)];
        const int64_t p1 = sp.rowPtr[static_cast<size_t>(i) + 1];
        for (int64_t p = p0; p < p1; ++p) {
            const int64_t j = sp.colIdx[static_cast<size_t>(p)];
            (*full)[static_cast<size_t>(i * sp.n + j)] = sp.val[static_cast<size_t>(p)];
        }
    }
}

/// 首个**位模式**不同的下标（-1 = 全同）。
///
/// @param[in] lowerOnly 只比下三角（含对角）—— 对称族的稀疏侧只存下半边。
int64_t FirstBitMismatch(const std::vector<double>& a, const std::vector<double>& b,
                          int64_t n, bool lowerOnly)
{
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (lowerOnly && j > i) {
                continue;
            }
            const double x = a[static_cast<size_t>(i * n + j)];
            const double y = b[static_cast<size_t>(i * n + j)];
            if (std::memcmp(&x, &y, sizeof(double)) != 0) {
                return i * n + j;
            }
        }
    }
    return -1;
}

/// 首个**位模式**不同的下标（-1 = 全同；**向量**版）
///
/// ⚠ 与上面的**矩阵**版分开：解向量长度是 n，而矩阵版按 n×n 索引 ⇒ 拿矩阵版
///   比解向量会**越界读**（本文件 rev1 实测踩到 ⇒ 已拆成两个入口）。
int64_t FirstBitMismatchVec(const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size()) {
        return -2;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::memcmp(&a[i], &b[i], sizeof(double)) != 0) {
            return static_cast<int64_t>(i);
        }
    }
    return -1;
}

// ══ 独立验条件数 ══════════════════════════════════════════════════════════

/// 稠密矩阵-向量乘（长双精度累加；**不借用任何被测实现**）
///
/// @tparam T 向量元素型（double 与 long double 皆可 ⇒ 幂迭代全程长双精度）
template <typename T>
void DenseMul(const std::vector<double>& a, int64_t n, const std::vector<T>& x,
              std::vector<long double>* y)
{
    y->assign(static_cast<size_t>(n), 0.0L);
    for (int64_t i = 0; i < n; ++i) {
        long double s = 0.0L;
        for (int64_t j = 0; j < n; ++j) {
            s += static_cast<long double>(a[static_cast<size_t>(i * n + j)]) *
                 static_cast<long double>(x[static_cast<size_t>(j)]);
        }
        (*y)[static_cast<size_t>(i)] = s;
    }
}

/// 特征向量残差 ‖A v − λ v‖∞ / ‖v‖∞
double EigenResidual(const std::vector<double>& a, int64_t n, const std::vector<double>& v,
                     double lambda)
{
    std::vector<long double> av;
    DenseMul(a, n, v, &av);
    double num = 0.0;
    double den = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const long double r = av[static_cast<size_t>(i)] -
                              static_cast<long double>(lambda) * static_cast<long double>(v[static_cast<size_t>(i)]);
        const double d = std::fabs(static_cast<double>(r));
        if (d > num) {
            num = d;
        }
        const double t = std::fabs(v[static_cast<size_t>(i)]);
        if (t > den) {
            den = t;
        }
    }
    if (!(den > 0.0)) {
        return 1.0e300;
    }
    return num / den;
}

/// 独立验谱 · 路线①：**解析特征向量**残差。
///
/// 证明"谱闭式确实是我造出来的那个矩阵的谱"（不是理论搬砖）：对 DS-A 用
/// 离散正弦特征向量，对 DS-B 用每个 2×2 块的闭式特征向量（并落到**满阵**上
/// 验残差 ⇒ 同时验了块结构）。
void VerifySpectrumEigenvector(const Dataset& ds, const std::vector<double>& a)
{
    if (ds.kind == DsKind::Laplacian2D) {
        const int64_t k = ds.k;
        for (int mode = 0; mode < 2; ++mode) {
            const int64_t p = (mode == 0) ? 1 : k;   // (1,1) ⇒ λ_min；(k,k) ⇒ λ_max
            const int64_t q = (mode == 0) ? 1 : k;
            std::vector<double> v(static_cast<size_t>(ds.n), 0.0);
            for (int64_t y = 0; y < k; ++y) {
                for (int64_t x = 0; x < k; ++x) {
                    const double sx = std::sin(static_cast<double>(p) * XfNum::kPi *
                                               static_cast<double>(x + 1) /
                                               static_cast<double>(k + 1));
                    const double sy = std::sin(static_cast<double>(q) * XfNum::kPi *
                                               static_cast<double>(y + 1) /
                                               static_cast<double>(k + 1));
                    v[static_cast<size_t>(y * k + x)] = sx * sy;
                }
            }
            const double lam = (mode == 0) ? ds.lamMin : ds.lamMax;
            const double res = EigenResidual(a, ds.n, v, lam);
            std::printf("  解析特征向量 (p,q)=(%lld,%lld)：λ=%.15g 残差=%.3e\n",
                        static_cast<long long>(p), static_cast<long long>(q), lam, res);
            XF_ASSERT_TRUE(res <= 1.0e-12);
        }
        return;
    }
    // DS-B：每块的 2×2 闭式特征向量（落到满阵上验 ⇒ 块结构一并被验）
    for (int64_t t = 0; t < ds.blocks; ++t) {
        const double a11 = 2.0;
        const double a22 = 2.0;
        const double a12 = 0.25 * static_cast<double>(t + 1);
        for (int s = 0; s < 2; ++s) {
            const double mu = (s == 0) ? (a11 - a12) : (a11 + a12);
            // 特征多项式：μ² − (a11+a22)·μ + (a11·a22 − a12²) = 0
            const double poly = mu * mu - (a11 + a22) * mu + (a11 * a22 - a12 * a12);
            XF_ASSERT_TRUE(std::fabs(poly) <= 1.0e-13);
            // 2×2 特征向量：(a12, μ−a11) ⇒ A v = μ v
            std::vector<double> v(static_cast<size_t>(ds.n), 0.0);
            v[static_cast<size_t>(2 * t)] = a12;
            v[static_cast<size_t>(2 * t + 1)] = mu - a11;
            const double res = EigenResidual(a, ds.n, v, mu);
            XF_ASSERT_TRUE(res <= 1.0e-13);
        }
    }
}

/// 独立验谱 · 路线②：**幂迭代**估 λ_max（自己写的迭代器，不借用任何被测分解）。
///
/// ⚠ 迭代次数须够：收敛比 r = λ₂/λ_max ⇒ Rayleigh 商误差 ~ r^(2m)。
///   DS-A 的 r ≈ 0.927 ⇒ m = 1000 时 r^(2m) ≈ 1e-67 ⇒ 已到机器精度。
double PowerIterLambdaMax(const std::vector<double>& a, int64_t n, int64_t iters)
{
    std::vector<long double> v(static_cast<size_t>(n), 0.0L);
    for (int64_t i = 0; i < n; ++i) {
        v[static_cast<size_t>(i)] =
            1.0L + static_cast<long double>((i * 37 + 11) % 23) / 7.0L;
    }
    for (int64_t it = 0; it < iters; ++it) {
        std::vector<long double> w;
        DenseMul(a, n, v, &w);
        long double amax = 0.0L;
        for (int64_t i = 0; i < n; ++i) {
            const long double t = std::fabs(w[static_cast<size_t>(i)]);
            if (t > amax) {
                amax = t;
            }
        }
        if (!(amax > 0.0L)) {
            return 0.0;
        }
        for (int64_t i = 0; i < n; ++i) {
            v[static_cast<size_t>(i)] = w[static_cast<size_t>(i)] / amax;
        }
    }
    // Rayleigh 商
    std::vector<long double> av;
    DenseMul(a, n, v, &av);
    long double num = 0.0L;
    long double den = 0.0L;
    for (int64_t i = 0; i < n; ++i) {
        num += v[static_cast<size_t>(i)] * av[static_cast<size_t>(i)];
        den += v[static_cast<size_t>(i)] * v[static_cast<size_t>(i)];
    }
    if (!(den > 0.0L)) {
        return 0.0;
    }
    return static_cast<double>(num / den);
}

// ══ 独立 oracle（长双精度 Cholesky）═════════════════════════════════════════

/// 独立 oracle：**长双精度** Cholesky 解 A x = b。
///
/// ⚠ 精度（80 位尾数）与路径都和两个被测族不同（稠密朴素、就地分解下三角）
///   ⇒ 是**第三方意见**，不是"跑两遍比一致"。
/// @return false = 不是正定（求解失败）
bool OracleCholeskySolve(const std::vector<double>& a, int64_t n,
                          const std::vector<double>& b, std::vector<long double>* x)
{
    std::vector<long double> w(static_cast<size_t>(n * n), 0.0L);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            w[static_cast<size_t>(i * n + j)] =
                static_cast<long double>(a[static_cast<size_t>(i * n + j)]);
        }
    }
    for (int64_t j = 0; j < n; ++j) {
        long double s = w[static_cast<size_t>(j * n + j)];
        for (int64_t k = 0; k < j; ++k) {
            const long double v = w[static_cast<size_t>(j * n + k)];
            s -= v * v;
        }
        if (!(s > 0.0L)) {
            return false;
        }
        const long double d = std::sqrt(s);
        w[static_cast<size_t>(j * n + j)] = d;
        for (int64_t i = j + 1; i < n; ++i) {
            long double t = w[static_cast<size_t>(i * n + j)];
            for (int64_t k = 0; k < j; ++k) {
                t -= w[static_cast<size_t>(i * n + k)] * w[static_cast<size_t>(j * n + k)];
            }
            w[static_cast<size_t>(i * n + j)] = t / d;
        }
    }
    std::vector<long double> y(static_cast<size_t>(n), 0.0L);
    for (int64_t i = 0; i < n; ++i) {
        long double s = static_cast<long double>(b[static_cast<size_t>(i)]);
        for (int64_t k = 0; k < i; ++k) {
            s -= w[static_cast<size_t>(i * n + k)] * y[static_cast<size_t>(k)];
        }
        y[static_cast<size_t>(i)] = s / w[static_cast<size_t>(i * n + i)];
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        long double s = y[static_cast<size_t>(i)];
        for (int64_t k = i + 1; k < n; ++k) {
            s -= w[static_cast<size_t>(k * n + i)] * y[static_cast<size_t>(k)];
        }
        y[static_cast<size_t>(i)] = s / w[static_cast<size_t>(i * n + i)];
    }
    *x = y;
    return true;
}

// ══ 度量与容差 ══════════════════════════════════════════════════════════════

/// 相对误差 ‖x − ref‖∞ / max(1, ‖ref‖∞)（ref 是**长双精度 oracle**）
double RelErrInf(const std::vector<double>& x, const std::vector<long double>& ref)
{
    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double d = std::fabs(x[i] - static_cast<double>(ref[i]));
        if (d > num) {
            num = d;
        }
        const double t = std::fabs(static_cast<double>(ref[i]));
        if (t > den) {
            den = t;
        }
    }
    if (den < 1.0) {
        den = 1.0;
    }
    return num / den;
}

/// 跨族相对解差 ‖x₁ − x₂‖∞ / max(1, ‖x_ref‖∞)
///
/// ⚠ 分母用**独立 oracle** 的解范数 ⇒ 指标不偏向任何一族（若用 x₂ 归一，
///   "哪一族是 x₂"就会悄悄改变判据的严格程度）。
double CrossRelErr(const std::vector<double>& x1, const std::vector<double>& x2,
                    const std::vector<long double>& xref)
{
    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < x1.size(); ++i) {
        const double d = std::fabs(x1[i] - x2[i]);
        if (d > num) {
            num = d;
        }
        const double t = std::fabs(static_cast<double>(xref[i]));
        if (t > den) {
            den = t;
        }
    }
    if (den < 1.0) {
        den = 1.0;
    }
    return num / den;
}

/// 跨族解差的容差（**必带来源**）。
///
/// 推导（两个族的**差**是两个族各自的误差之和）：
///   · 高斯消元后向稳定 ⇒ 每个族的解满足 (A+E)x̂ = b，‖E‖ ≤ γ_n·ρ·‖A‖；
///   · 前向误差 ≤ κ₂·γ_n·ρ（标准后向稳定误差界）；
///   · 两个族的差 ≤ 两者误差之和 ⇒ 跨族容差 = 2·κ₂·γ_n·ρ；
///   · γ_n = n·u/(1−n·u)，u = 2⁻⁵³（单位舍入）；
///   · ρ = n（Trefethen–Bau §9.3：增长率的**实用**上界是 O(n)，实测亦然）。
/// ⇒ 容差 = 2·κ₂·n²·u/(1−n·u)。
XfNum::Tolerance CrossFamilyTol(int64_t n, double cond2)
{
    const double nu = static_cast<double>(n) * kU;
    const double gamma = nu / (1.0 - nu);
    const double value = 2.0 * cond2 * gamma * static_cast<double>(n);
    return XfNum::Tolerance{ value,
                              "T2 跨族解差 = 2·κ₂·γ_n·ρ（γ_n = n·u/(1−n·u)，u = 2⁻⁵³，"
                              "ρ = n，Trefethen–Bau §9.3 实用增长率上界）" };
}

// ══ 装配辅助 ════════════════════════════════════════════════════════════════

/// 按稀疏模式建矩阵并装配数值（`Sparse.h` 的公共面）
XfStatus BuildMat(XfArena* arena, const Csr& sp, XfMatSymmetry sym, XfMat* out)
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

/// 求解选项（直解族、无填充满限、无内存上限）
XfSolverOpts MakeOpts(XfSolverKind kind)
{
    XfSolverOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    o.kind = kind;
    o.iterativeMax = 0;
    o.iterativeTol = 1e-8;
    o.fillLimit = 0;
    o.memoryLimitBytes = 0;
    o.reuseSymbolic = 0;
    return o;
}

/// 造一个绑定了缓冲的场句柄
XfField MakeField(uint64_t slot, void* buf, int64_t nums)
{
    const XfField h = XF_MAKE_HANDLE(1u, slot, 1u);
    XfField_BindData(h, buf, nums, XF_VALUE_F64);
    return h;
}

/// 右端向量（**确定性**的伪随机：与实现的任何随机源无关）
void FillRhs(std::vector<double>* b)
{
    for (size_t i = 0; i < b->size(); ++i) {
        const double t = static_cast<double>((i * 37u + 11u) % 23u) / 7.0;
        (*b)[i] = 1.0 + t;
    }
}

// ══ 用例①：跨族解一致 ══════════════════════════════════════════════════════

/// 用例①（判据①）：稀疏直解 vs 稠密直解在同一 SPD 问题上解一致。
///
/// 对账两条路径：**LDLᵀ 对 LDLᵀ**（对称族：稀疏只存下三角 / 稠密只读下三角）
/// 与 **LU 对 LU**（一般族：稀疏全存储 / 稠密读满阵）。
void CaseCrossFamily(const Dataset& ds)
{
    const int64_t n = ds.n;

    // ── 两侧独立构造同一矩阵 ────────────────────────────────────────
    Csr low;
    Csr full;
    std::vector<double> dense;
    BuildSparseLower(ds, &low);
    BuildSparseFull(ds, &full);
    BuildDenseFull(ds, &dense);

    // 展开稀疏侧 → 与稠密侧**逐位**比对 ⇒ 证明对账的是同一个算子
    {
        std::vector<double> expLow;
        std::vector<double> expFull;
        ExpandSparseFull(low, &expLow);
        ExpandSparseFull(full, &expFull);
        const int64_t m1 = FirstBitMismatch(dense, expLow, n, true);
        const int64_t m2 = FirstBitMismatch(dense, expFull, n, false);
        XF_ASSERT_EQ(m1, -1);
        XF_ASSERT_EQ(m2, -1);
    }

    // ── 病态防线：**先**独立验 cond₂，再断言精度 ───────────────────
    const double cond2 = ds.lamMax / ds.lamMin;
    VerifySpectrumEigenvector(ds, dense);
    const double lamMaxPow = PowerIterLambdaMax(dense, n, 1000);
    std::printf("  %s: n=%lld  cond₂(谱闭式)=%.9f  λ_max(幂迭代)=%.15g（闭式 %.15g）\n",
                ds.name, static_cast<long long>(n), cond2, lamMaxPow, ds.lamMax);
    XF_ASSERT_TRUE(std::fabs(lamMaxPow / ds.lamMax - 1.0) <= 1.0e-12);
    XF_ASSERT_TRUE(cond2 < kCondGuard);

    const XfNum::Tolerance tol = CrossFamilyTol(n, cond2);
    XF_ASSERT_TRUE(tol.source != nullptr);

    // ── 右端与独立 oracle ──────────────────────────────────────────
    std::vector<double> b(static_cast<size_t>(n));
    FillRhs(&b);
    std::vector<long double> xRef;
    XF_ASSERT_TRUE(OracleCholeskySolve(dense, n, b, &xRef));

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8u << 20, &arena));

    XfMat matSym = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(sym)", BuildMat(arena, low, XF_MAT_SYMMETRIC, &matSym));
    XfMat matGen = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(gen)", BuildMat(arena, full, XF_MAT_GENERAL, &matGen));

    std::vector<double> xSpLdlt(static_cast<size_t>(n), 0.0);
    std::vector<double> xSpLu(static_cast<size_t>(n), 0.0);
    std::vector<double> xDnLdlt(static_cast<size_t>(n), 0.0);
    std::vector<double> xDnLu(static_cast<size_t>(n), 0.0);

    const XfField fb = MakeField(3101u, b.data(), n);
    const XfField fLdlt = MakeField(3102u, xSpLdlt.data(), n);
    const XfField fLu = MakeField(3103u, xSpLu.data(), n);

    // ── 稀疏侧：LDLᵀ（对称存储）与 LU（全存储）─────────────────────
    XfSolveReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XfSolverOpts oLdlt = MakeOpts(XF_DIRECT_LDLT);
    XF_REQUIRE_ST("XfMat_Solve(LDLT)", XfMat_Solve(matSym, fb, fLdlt, &oLdlt, &rep));
    XF_ASSERT_EQ(rep.status, XF_OK);
    XF_ASSERT_EQ(rep.iterNums, 1);
    XF_ASSERT_EQ(rep.fallback, 0);
    XF_ASSERT_TRUE(rep.factorNums > 0);

    std::memset(&rep, 0, sizeof(rep));
    XfSolverOpts oLu = MakeOpts(XF_DIRECT_LU);
    XF_REQUIRE_ST("XfMat_Solve(LU)", XfMat_Solve(matGen, fb, fLu, &oLu, &rep));
    XF_ASSERT_EQ(rep.status, XF_OK);
    XF_ASSERT_EQ(rep.iterNums, 1);
    XF_ASSERT_EQ(rep.fallback, 0);
    XF_ASSERT_TRUE(rep.factorNums > 0);

    // ── 稠密侧：LDLᵀ（只读下三角）与 LU（部分选主元，读满阵）────────
    XfDenseLdlt* ldlt = nullptr;
    XF_REQUIRE_ST("XfDense_LdltFactor", XfDense_LdltFactor(arena, n, dense.data(), n, &ldlt));
    XF_REQUIRE_ST("XfDense_LdltSolve", XfDense_LdltSolve(ldlt, n, b.data(), xDnLdlt.data()));
    XfDenseLu* lu = nullptr;
    XF_REQUIRE_ST("XfDense_LuFactor", XfDense_LuFactor(arena, n, dense.data(), n, &lu));
    XF_REQUIRE_ST("XfDense_LuSolve", XfDense_LuSolve(lu, n, b.data(), xDnLu.data()));

    // ── 判据①：跨族解一致（容差内，不是逐位）─────────────────────
    const double errLdlt = CrossRelErr(xSpLdlt, xDnLdlt, xRef);
    const double errLu = CrossRelErr(xSpLu, xDnLu, xRef);
    std::printf("      稀疏 LDLT vs 稠密 LDLT：相对解差 = %.6e（容差 %.6e，门禁 %.1e）\n",
                errLdlt, tol.value, kGateRel);
    std::printf("      稀疏 LU   vs 稠密 LU  ：相对解差 = %.6e（容差 %.6e，门禁 %.1e）\n",
                errLu, tol.value, kGateRel);
    XF_ASSERT_TRUE(errLdlt <= tol.value);
    XF_ASSERT_TRUE(errLu <= tol.value);
    XF_ASSERT_TRUE(errLdlt < kGateRel);
    XF_ASSERT_TRUE(errLu < kGateRel);

    // 第三方意见：每族各自对**独立 oracle** 的误差（防"两个族一致地算错"）
    const double eSpLdlt = RelErrInf(xSpLdlt, xRef);
    const double eDnLdlt = RelErrInf(xDnLdlt, xRef);
    const double eSpLu = RelErrInf(xSpLu, xRef);
    const double eDnLu = RelErrInf(xDnLu, xRef);
    std::printf("      对 oracle：稀疏 LDLT %.3e / 稠密 LDLT %.3e / 稀疏 LU %.3e / 稠密 LU %.3e\n",
                eSpLdlt, eDnLdlt, eSpLu, eDnLu);
    XF_ASSERT_TRUE(eSpLdlt <= tol.value);
    XF_ASSERT_TRUE(eDnLdlt <= tol.value);
    XF_ASSERT_TRUE(eSpLu <= tol.value);
    XF_ASSERT_TRUE(eDnLu <= tol.value);

    // ── 反误读对照（防"判据恒真"的假绿）──────────────────────────
    //   若稠密侧照搬稀疏的存储习惯、**只填下三角** ⇒ 稠密 LU 读满阵 ⇒ 解错
    //   ⇒ 与稀疏 LU 的差**远离**容差 ⇒ 证明"整填且逐元素对称"这条纪律是
    //   **承重**的（不是"填不填都一样"），也证明本判据不是恒真的空转。
    {
        std::vector<double> lowOnly = dense;
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = i + 1; j < n; ++j) {
                lowOnly[static_cast<size_t>(i * n + j)] = 0.0;
            }
        }
        XfDenseLu* badLu = nullptr;
        const XfStatus stBad = XfDense_LuFactor(arena, n, lowOnly.data(), n, &badLu);
        XF_ASSERT_OK(stBad);
        if (stBad == XF_OK) {
            std::vector<double> xBad(static_cast<size_t>(n), 0.0);
            XF_ASSERT_OK(XfDense_LuSolve(badLu, n, b.data(), xBad.data()));
            const double errBad = CrossRelErr(xSpLu, xBad, xRef);
            std::printf("      反误读对照（稠密只填下三角）：与稀疏 LU 的差 = %.6e\n", errBad);
            XF_ASSERT_TRUE(errBad > 1.0e-6);
        }
    }

    // ── 确定性：同一输入两次求解逐位相同（两族各自）────────────────
    {
        std::vector<double> x2(static_cast<size_t>(n), 0.0);
        const XfField f2 = MakeField(3104u, x2.data(), n);
        XfSolveReport r2;
        std::memset(&r2, 0, sizeof(r2));
        XF_REQUIRE_ST("XfMat_Solve(LDLT) 复算", XfMat_Solve(matSym, fb, f2, &oLdlt, &r2));
        XF_ASSERT_EQ(FirstBitMismatchVec(xSpLdlt, x2), -1);
        XfField_UnbindData(f2);

        XfDenseLdlt* ldlt2 = nullptr;
        XF_REQUIRE_ST("XfDense_LdltFactor 复算",
                      XfDense_LdltFactor(arena, n, dense.data(), n, &ldlt2));
        std::vector<double> y2(static_cast<size_t>(n), 0.0);
        XF_REQUIRE_ST("XfDense_LdltSolve 复算", XfDense_LdltSolve(ldlt2, n, b.data(), y2.data()));
        XF_ASSERT_EQ(FirstBitMismatchVec(xDnLdlt, y2), -1);
    }

    XfField_UnbindData(fb);
    XfField_UnbindData(fLdlt);
    XfField_UnbindData(fLu);
    XfMat_Destroy(matSym);
    XfMat_Destroy(matGen);
    XfArena_Destroy(arena);
}

// ══ 用例②：奇阵跨族码 ══════════════════════════════════════════════════════

/// 用例②（判据②）：奇阵 ⇒ 两个族都报 `XF_LINALG_SINGULAR`，**绝不返回错解**。
///
/// 真奇异矩阵（4×4）：
///   [[4,2,0,0],[2,1,0,0],[0,0,3,1],[0,0,1,1]]
///   · 第 1 块 [[4,2],[2,1]]：det = 0 ⇒ **真奇异**；且 LDLᵀ / 无 pivot LU 的
///     第 2 个主元**精确为 0**（4、2、1 皆二进制精确 ⇒ 消元无舍入）⇒ 两侧
///     必然在**同一处**报奇异（不依赖"近零"阈值的取法）。
///   · 第 2 块 [[3,1],[1,1]]：det = 2 ⇒ 正定块 ⇒ 奇异**只**来自第 1 块。
void CaseSingularCrossFamily()
{
    const int64_t n = 4;
    const double a[4][4] = { { 4.0, 2.0, 0.0, 0.0 },
                             { 2.0, 1.0, 0.0, 0.0 },
                             { 0.0, 0.0, 3.0, 1.0 },
                             { 0.0, 0.0, 1.0, 1.0 } };
    std::vector<double> dense(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            dense[static_cast<size_t>(i * n + j)] = a[i][j];
        }
    }
    // 稀疏侧：下三角（对称族）与全存储（一般族）—— 手工装配，元素全是精确值
    Csr low;
    low.n = n;
    low.rowPtr.push_back(0);
    low.colIdx.push_back(0); low.val.push_back(4.0);
    low.rowPtr.push_back(1);
    low.colIdx.push_back(0); low.val.push_back(2.0);
    low.colIdx.push_back(1); low.val.push_back(1.0);
    low.rowPtr.push_back(3);
    low.colIdx.push_back(2); low.val.push_back(3.0);
    low.rowPtr.push_back(4);
    low.colIdx.push_back(2); low.val.push_back(1.0);
    low.colIdx.push_back(3); low.val.push_back(1.0);
    low.rowPtr.push_back(6);
    Csr full;
    full.n = n;
    full.rowPtr.push_back(0);
    full.colIdx.push_back(0); full.val.push_back(4.0);
    full.colIdx.push_back(1); full.val.push_back(2.0);
    full.rowPtr.push_back(2);
    full.colIdx.push_back(0); full.val.push_back(2.0);
    full.colIdx.push_back(1); full.val.push_back(1.0);
    full.rowPtr.push_back(4);
    full.colIdx.push_back(2); full.val.push_back(3.0);
    full.colIdx.push_back(3); full.val.push_back(1.0);
    full.rowPtr.push_back(6);
    full.colIdx.push_back(2); full.val.push_back(1.0);
    full.colIdx.push_back(3); full.val.push_back(1.0);
    full.rowPtr.push_back(8);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));

    const double kSentinel = -1.0e30;   // 出参哨兵（失败时必须逐位不变）

    // ── 稀疏侧：LDLᵀ（对称）──────────────────────────────────────
    {
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(sym)", BuildMat(arena, low, XF_MAT_SYMMETRIC, &mat));
        std::vector<double> b(static_cast<size_t>(n), 1.0);
        std::vector<double> x(static_cast<size_t>(n), kSentinel);
        const XfField fb = MakeField(3201u, b.data(), n);
        const XfField fx = MakeField(3202u, x.data(), n);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, &rep), XF_LINALG_SINGULAR);
        XF_ASSERT_EQ(rep.status, XF_LINALG_SINGULAR);
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Factorize(mat, &o, &rep), XF_LINALG_SINGULAR);
        XF_ASSERT_EQ(rep.status, XF_LINALG_SINGULAR);
        // 绝不返回错解：x 保持哨兵
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], kSentinel);
        }
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }

    // ── 稀疏侧：LU（一般族）──────────────────────────────────────
    {
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(gen)", BuildMat(arena, full, XF_MAT_GENERAL, &mat));
        std::vector<double> b(static_cast<size_t>(n), 1.0);
        std::vector<double> x(static_cast<size_t>(n), kSentinel);
        const XfField fb = MakeField(3203u, b.data(), n);
        const XfField fx = MakeField(3204u, x.data(), n);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LU);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, &rep), XF_LINALG_SINGULAR);
        XF_ASSERT_EQ(rep.status, XF_LINALG_SINGULAR);
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Factorize(mat, &o, &rep), XF_LINALG_SINGULAR);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], kSentinel);
        }
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }

    // ── 稠密侧：LDLᵀ（无 pivot）与 LU（部分选主元）────────────────
    {
        XfDenseLdlt* ldlt = nullptr;
        const XfStatus stL = XfDense_LdltFactor(arena, n, dense.data(), n, &ldlt);
        std::printf("  奇阵：稠密 LDLT ⇒ %d (%s)；稠密 LU ⇒ ", static_cast<int>(stL),
                    XfStatus_Text(stL));
        XF_ASSERT_ST(stL, XF_LINALG_SINGULAR);
        XF_ASSERT_TRUE(ldlt == nullptr);   // 失败时不产生因子
        XfDenseLu* lu = nullptr;
        const XfStatus stU = XfDense_LuFactor(arena, n, dense.data(), n, &lu);
        std::printf("%d (%s)\n", static_cast<int>(stU), XfStatus_Text(stU));
        XF_ASSERT_ST(stU, XF_LINALG_SINGULAR);
        XF_ASSERT_TRUE(lu == nullptr);
    }

    XfArena_Destroy(arena);
}

// ══ 用例③：跨族码义分叉 ══════════════════════════════════════════════════════

/// 用例③（判据③）：跨族码义分叉 —— 显式记录"同一个矩阵在两族上的不同码"。
///
/// 三条分叉：
///  ① 稀疏侧 `kind == XF_ITER_PCG` ⇒ `XF_NOT_IMPLEMENTED`（该族归
///     `Linalg/Iter.h`）⇒ **不是**奇阵路径（不能拿 SINGULAR 去断言）。
///  ② 稀疏侧的长度/值型错配 ⇒ `XF_LINALG_SHAPE`（`Sparse.h` rev6）⇒ **不是**
///     `XF_BAD_PARAM`。
///  ③ 零首主元但**可逆**的矩阵 [[0,1],[1,0]]：稀疏侧**无 pivot** ⇒ 报
///     `XF_LINALG_SINGULAR`；稠密 LU **部分选主元** ⇒ `XF_OK` 且解正确。
///     ⇒ 这就是两族"同名不同义"的**实证**：稀疏的 SINGULAR 意味"遇零主元"，
///     稠密 LU 的 SINGULAR 意味"真奇异"（`Dense.h` 头注已登记的码义分叉）。
void CaseCodeSemanticsFork()
{
    const Dataset ds = MakeLaplacian();
    const int64_t n = ds.n;
    Csr low;
    std::vector<double> dense;
    BuildSparseLower(ds, &low);
    BuildDenseFull(ds, &dense);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat(sym)", BuildMat(arena, low, XF_MAT_SYMMETRIC, &mat));

    std::vector<double> b(static_cast<size_t>(n), 1.0);
    std::vector<double> x(static_cast<size_t>(n), -1.0e30);
    const XfField fb = MakeField(3301u, b.data(), n);
    const XfField fx = MakeField(3302u, x.data(), n);

    // ① 迭代族（PCG）⇒ NOT_IMPLEMENTED（**不是**奇阵路径）
    {
        XfSolverOpts o = MakeOpts(XF_ITER_PCG);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, &rep), XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(rep.status, XF_NOT_IMPLEMENTED);
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Factorize(mat, &o, &rep), XF_NOT_IMPLEMENTED);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], -1.0e30);
        }
    }

    // ② 长度错配 ⇒ LINALG_SHAPE（**不是** BAD_PARAM）
    {
        std::vector<double> shortX(static_cast<size_t>(n) - 1u, 0.0);
        const XfField fshort = MakeField(3303u, shortX.data(), n - 1);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fshort, &o, nullptr), XF_LINALG_SHAPE);
        XfField_UnbindData(fshort);
    }
    // ② 值型错配（F32 场）⇒ LINALG_SHAPE（**不是** BAD_PARAM）
    {
        std::vector<float> bf(static_cast<size_t>(n), 1.0f);
        const XfField ff32 = XF_MAKE_HANDLE(1u, 3304u, 1u);
        XfField_BindData(ff32, bf.data(), n, XF_VALUE_F32);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(mat, ff32, fx, &o, nullptr), XF_LINALG_SHAPE);
        XfField_UnbindData(ff32);
    }

    XfField_UnbindData(fb);
    XfField_UnbindData(fx);
    XfMat_Destroy(mat);

    // ③ 零首主元但可逆：[[0,1],[1,0]]
    {
        const int64_t m = 2;
        const double z[2][2] = { { 0.0, 1.0 }, { 1.0, 0.0 } };
        std::vector<double> zd(static_cast<size_t>(m * m), 0.0);
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < m; ++j) {
                zd[static_cast<size_t>(i * m + j)] = z[i][j];
            }
        }
        // 稀疏侧（全存储，**显式保留零对角元** ⇒ 走"遇零主元"而非"结构缺对角"）
        Csr zf;
        zf.n = m;
        zf.rowPtr.push_back(0);
        zf.colIdx.push_back(0); zf.val.push_back(0.0);
        zf.colIdx.push_back(1); zf.val.push_back(1.0);
        zf.rowPtr.push_back(2);
        zf.colIdx.push_back(0); zf.val.push_back(1.0);
        zf.colIdx.push_back(1); zf.val.push_back(0.0);
        zf.rowPtr.push_back(4);

        std::vector<double> zb(static_cast<size_t>(m), 1.0);
        zb[1] = 2.0;   // b = [1, 2] ⇒ 解为 [b₁, b₀] = [2, 1]
        std::vector<double> zx(static_cast<size_t>(m), -1.0e30);
        XfMat zmat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat(zero-pivot)", BuildMat(arena, zf, XF_MAT_GENERAL, &zmat));
        const XfField zfb = MakeField(3305u, zb.data(), m);
        const XfField zfx = MakeField(3306u, zx.data(), m);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LU);
        const XfStatus stSp = XfMat_Solve(zmat, zfb, zfx, &o, nullptr);
        XfField_UnbindData(zfb);
        XfField_UnbindData(zfx);
        XfMat_Destroy(zmat);

        // 稠密侧：部分选主元 ⇒ 该矩阵**可解**（换行即可），解为 [b₁, b₀]
        XfDenseLu* zlu = nullptr;
        const XfStatus stDn = XfDense_LuFactor(arena, m, zd.data(), m, &zlu);
        std::vector<double> zy(static_cast<size_t>(m), -1.0e30);
        XfStatus stDnSolve = XF_NOT_IMPLEMENTED;
        if (stDn == XF_OK) {
            stDnSolve = XfDense_LuSolve(zlu, m, zb.data(), zy.data());
        }
        std::printf("  零首主元可逆阵 [[0,1],[1,0]]：稀疏 LU ⇒ %d (%s)；稠密 LU ⇒ %d (%s)\n",
                    static_cast<int>(stSp), XfStatus_Text(stSp), static_cast<int>(stDn),
                    XfStatus_Text(stDn));
        XF_ASSERT_ST(stSp, XF_LINALG_SINGULAR);   // 稀疏：无 pivot ⇒ 遇零主元
        XF_ASSERT_ST(stDn, XF_OK);                // 稠密：部分选主元 ⇒ 真奇异才报
        XF_ASSERT_ST(stDnSolve, XF_OK);
        XF_ASSERT_EQ(zy[0], zb[1]);
        XF_ASSERT_EQ(zy[1], zb[0]);
        // 稀疏侧失败时 x 保持哨兵（绝不返回错解）
        for (int64_t i = 0; i < m; ++i) {
            XF_ASSERT_EQ(zx[static_cast<size_t>(i)], -1.0e30);
        }
    }

    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出（docs/DEFECTS/D-01 §D-01-C）
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== GATE-UNI 跨族直解对账（稀疏族 vs 稠密族）==\n");
    CaseCrossFamily(MakeLaplacian());
    CaseCrossFamily(MakeBlock());
    CaseSingularCrossFamily();
    CaseCodeSemanticsFork();
    XfTest::Report("Numeric/SolverAgreement");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
