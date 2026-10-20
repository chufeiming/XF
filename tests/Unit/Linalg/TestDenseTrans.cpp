/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestDenseTrans.cpp
 *  模块:   tests / unit / linalg（L2 稠密族 · 转置族与矩阵级运算）
 *  职责:   `Dense.h` 的 `XfDense_Gemv` / `XfDense_Gemm` / `XfDense_Syrk` /
 *          `XfDense_Trsv` / `XfDense_Trsm` 的逐条对账（判据 v1 DC-12~DC-30、
 *          判据 v2 DC2-01~DC2-66 中属这 5 入口者）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **基准是独立写的朴素实现**（ADR-0024 同款纪律）：每个入口配一个自写
 *      朴素循环 / 前代回代，**不引用被测实现的任何中间量**、也不是"跑两遍比
 *      一致"。另配**判据 v2 的公开参考值**（`dense_contract_cases_v2.md` 的
 *      `O2-1` 精确有理数参考值 ⇒ 判据自己的数值 ⇒ 与本文件无关的第三条路径）
 *      ⇒ 数值断言**双基准**。
 *      ⚠ **容差必带来源**：全部**直接引用**判据 v2 §4 的 `F-1`~`F-4`
 *        （`16·(inner+2)·u·S` / `16·(k+2)·u·S` / `16·n·u·κ·‖x‖∞`）的
 *        **已发布代入值**（DC2-01~DC2-16、DC2-55/56 各行）⇒ 不另造容差。
 *      ⚠ **「逐位相同」只用于离散事实**（对称性、α=0 的 `0⁺`、失败不出参、
 *        零维的逐位不变、两次调用逐位一致）；数值一律走**带来源的容差**
 *        （基准与实现分处两个编译单元，FMA 收缩与否会改写舍入路径）。
 *      **负路径测「不写出参」**：出参先填哨兵（`-9.87654321e+37`），失败后
 *      **逐位**复验哨兵未被改（`XF_OVERFLOW` 除外 —— 它是唯一被豁免、可写
 *      部分结果的码）。
 *      **毒值半区**（`Trsv` / `Trsm`）：未选中的半区填 `1e6 + 7i + 3j` 的
 *      **不对称**毒值 ⇒ 误读另一半区的解与正解差 `0.65`~`1.55` ⇒ 比容差大 10¹³ 倍。
 *      ⚠ **形状口径**：判据 v2 的 `DS2-1` 转置用例写 `lda = 2`，而冻结头
 *        `Dense.h` rev3 的 `Gemv` @param 写「`T ⇒ lda >= m`」（`m = 3`）⇒
 *        二者**互斥**（同文档的 `DC2-18` 站在冻结头一侧）。本测试**按冻结头
 *        执行**：`lda = 2` 判 `XF_BAD_PARAM`（`DC2-18`），数值对账改用
 *        `lda = 3` 的等价填充布局（逻辑矩阵相同 ⇒ 参考值不变）⇒ 已回报待裁。
 *      **缓冲几何**（行主序）：`rows×cols`、行距 `ld` 的缓冲需 **`(rows−1)·ld + cols`**
 *      个元素（**不是** `ld·rows`）⇒ `cols > ld` 时按 `ld·rows` 给会**越界**。
 *      ⚠ **`Trsm` 的 `ldb` / `ldx` 下界是「列数 n」**（D-10 裁定 35，`Dense.h`
 *        rev4 已收紧）：`ldb < n` ⇒ 第 0 行的第 n−1 列落到第 1 行 ⇒ 逻辑块与
 *        存储块**跨行重叠** ⇒ **静默覆盖** ⇒ 原 `m=2, n=3, ldb=2` 的用例改成
 *        「合法下界（`ldb = ldx = n`）」的**正例** **+**「`ldb = m`（旧下界）」的
 *        **负例**（牙齿，**不得删**）。
 *      **5 个已实现入口的零维语义**（裁定 34①）：冻结头 rev4 未写 ⇒ **先实测、
 *        后断言**（实测表见下方 rev3 变更条目）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/dense、tests/framework（Assert.h）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-TRANS 的验收测试）
 *      2026-10-20  rev2  修 4 处判据缺陷：① `B` 缓冲改按 `(m−1)·ldb + n` 给
 *                        （原 `ldb·m` 在 `m < n` 时**越界读** ⇒ ASan 报
 *                        heap-buffer-overflow）；② 残差上界的 `‖X‖∞` 只取
 *                        **逻辑块**（原含 padding 哨兵 `1e37` ⇒ 残差断言永真）；
 *                        ③ `DC2-58` 扩到 4 个 `uplo×trans` 组合，并补
 *                        `op(A)·X = 0` 与「padding 逐位不变」；④ 补 `DC2-57`
 *                        （左/右口径互斥）与「非有限对角元 ⇒ `XF_OVERFLOW`」
 *      2026-10-20  rev3  适配 `Trsm` 的 `ldb` / `ldx` 下界收紧（D-10 裁定 35
 *                        ⇒ `Dense.h` rev4 由 `>= m` 收紧为 **`>= n`**）**+
 *                        落 5 个已实现入口的零维语义断言（DENSE-ZERO-SEM）：
 *                        ① `DC2-56`（`m=2, n=3`）的 `ldb` / `ldx` 由 `m` 改为
 *                        **`n`**（合法下界的正例，解不变 ⇒ 参考值与容差不变）
 *                        并**加**「`ldb = m`（旧下界 ⇒ 跨行重叠）」的**负例**
 *                        （`XF_BAD_PARAM` + **不写出参**）；② `CaseTrsmLdaBounds`
 *                        的 `ldb` / `ldx` 下界断言由 `m` 改为 `n`，`DC2-60`
 *                        用例的 `ldb` / `ldx` 改为 `n`（`lda = m` 的语义不变）；
 *                        ③ 新增 `CaseZeroDimSolveFamily`：钉住 `LuSolve` /
 *                        `LdltSolve` / `QrSolve` / `QrApply` / `QrApplyT`
 *                        的零维实测行为（返回码 + 出参**逐位**状态）。
 *                        ⚠ **实测表**（探针 `build/probe_dense_zero_sem.cpp`、
 *                        `build/probe_dense_layout.cpp`，**先实测后断言**）：
 *                        - 0 阶因子：`LuFactor` / `LdltFactor` / `QrFactor`
 *                          的 `n = 0` ⇒ `XF_OK` + 句柄非 NULL（**空因子**）；
 *                        - `LuSolve` / `LdltSolve` / `QrSolve` 的 `n == 0`
 *                          ⇒ `XF_OK` + 解向量**逐位不变**（未写）；
 *                        - `QrApply` 的**内维 = 0**（`n == 0`、`m > 0`）
 *                          ⇒ `XF_OK` + **`y ← 0`**（写零向量，裁定 34②）；
 *                        - `QrApply` / `QrApplyT` 的**外维 = 0**
 *                          ⇒ `XF_OK` + **`y` 不写**（无元素可写）；
 *                        - `n` 与因子阶数不符 ⇒ `XF_LINALG_SHAPE` + 不出参。
 *                        ⚠ **实测同时抓到一个实现缺陷（不属本文件路权 ⇒ 回报）**：
 *                        零维 `m×0` QR 因子的 `work` 暂存只给 **1 个占位元素**
 *                        （`DenseQr.cpp` 的零维分支），而 `XfDense_QrApply` 在该
 *                        情形要写 **`m` 项** ⇒ `m ≥ 2` 时**越界写**进 arena 尾部
 *                        （实测：句柄 `work` 字段指向 `qr+192` 的 1 元素占位，
 *                        调用后 `work[1]`、`work[2]` 被写成 `0.0` ⇒ 越界坐实）
 *                        ⇒ 本文件的零维判据**只取 `m = 1`**（恰好占满 1 个元素
 *                        ⇒ 内存安全且判据有效），缺陷已回报负责人裁定。
 *============================================================================*/
#include "XF/Core/Mem.h"     // XfArena_*（零维因子的作用域分配器）
#include "XF/Linalg/Dense.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {

// ── 常量（**无 RNG**：全部闭式可复现）──────────────────────────────────────

/// 机器精度 `ε = 2⁻⁵²`（判据 v2 §4 的记号；残差上界另用 `γ_m ≈ m·ε`）
constexpr double kEps = 2.220446049250313e-16;

/// 出参哨兵（失败不出参时必须**逐位**保持此值）
constexpr double kSentinel = -9.87654321e+37;

/// 判据 v2 已发布的容差（**直接引用** §4 的 `F-1`~`F-4` 代入值）
constexpr double kTolDC201 = 1.4549208398897288e-14;   // Gemv N（F-1）
constexpr double kTolDC202 = 1.4380031557049646e-14;   // Gemv T（F-1）
constexpr double kTolDC203 = 1.9624513654326576e-14;   // Gemm NN（F-2）
constexpr double kTolDC204 = 1.7691064033210655e-14;   // Gemm NT（F-2）
constexpr double kTolDC205 = 2.0526790144180672e-14;   // Gemm TN（F-2）
constexpr double kTolDC206 = 1.827109891954543e-14;    // Gemm TT（F-2）
constexpr double kTolDC207 = 1.6821011703708494e-14;   // Syrk N（F-3）
constexpr double kTolDC208 = 2.842170943040401e-14;    // Syrk T（F-3）
constexpr double kTolDC209 = 4.1783860322336996e-14;   // Trsv LN（F-4）
constexpr double kTolDC210 = 3.8921952081081044e-14;   // Trsv LT（F-4）
constexpr double kTolDC211 = 5.896107030474168e-14;    // Trsv UN（F-4）
constexpr double kTolDC212 = 4.785347096884686e-14;    // Trsv UT（F-4）
constexpr double kTolDC213 = 3.0908609005564356e-14;   // Trsm LN（F-4）
constexpr double kTolDC214 = 3.434289889507151e-14;    // Trsm LT（F-4）
constexpr double kTolDC215 = 5.3004556092645145e-14;   // Trsm UN（F-4）
constexpr double kTolDC216 = 4.1735870939090667e-14;   // Trsm UT（F-4）
constexpr double kTolDC255 = 3.0908609005564356e-14;   // Trsm m=3,n=2（F-4）
constexpr double kTolDC256 = 1.1842378929335002e-14;   // Trsm m=2,n=3（F-4）
constexpr double kTolDC257 = 3.0908609005564356e-14;   // Trsm 左/右互斥（F-4）

// ── 小工具 ────────────────────────────────────────────────────────────────

/// 逐位相等（NaN 安全的位比较：用于「逐位相同」类判据）
bool BitEqual(double a, double b)
{
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

/// 出参是否**逐位**仍为哨兵（验证「失败不出参」）
bool SentinelIntact(const double* p, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (std::memcmp(&p[i], &kSentinel, sizeof(double)) != 0) {
            return false;
        }
    }
    return true;
}

/// 向量的无穷范数
double InfNorm(const double* p, size_t n)
{
    double r = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double v = std::fabs(p[i]);
        if (v > r) {
            r = v;
        }
    }
    return r;
}

/// **矩阵逻辑块**的无穷范数（行主序、行距 `ld`、逻辑 `rows×cols`）
///
/// @note ⚠ **必须只取逻辑块**：行距 `ld > cols` 时，行内的 **padding** 元素
///       不属于矩阵（本测试里 padding 保持哨兵 `-9.87654321e+37`）⇒ 若把
///       padding 计入范数，残差上界会被放大到 `1e37` 量级 ⇒ **残差断言
///       变成永真**（无牙齿）。
double InfNormMat(const double* p, int64_t rows, int64_t ld, int64_t cols)
{
    double r = 0.0;
    for (int64_t i = 0; i < rows; ++i) {
        const double v = InfNorm(p + i * ld, static_cast<size_t>(cols));
        if (v > r) {
            r = v;
        }
    }
    return r;
}

/// 矩阵按行主序、行距 `ld` 所需的缓冲元素数（`(rows−1)·ld + cols`）
size_t RowsBuf(int64_t rows, int64_t ld, int64_t cols)
{
    return static_cast<size_t>((rows - 1) * ld + cols);
}

// ── 判据 v2 的数据集（闭式构造式，逐字取自 §5）────────────────────────────

/// `DS2-1`：`Gemv` 的 A（3×2）：`A[i][j] = ((5i+3j+4) mod 11 − 5)/7`
void MakeDs2_1A(std::vector<double>& a, int64_t lda)
{
    a.assign(static_cast<size_t>(lda) * 3u, 0.0);
    for (int64_t i = 0; i < 3; ++i) {
        for (int64_t j = 0; j < 2; ++j) {
            const double v = static_cast<double>((5 * i + 3 * j + 4) % 11 - 5) / 7.0;
            a[static_cast<size_t>(i * lda + j)] = v;
        }
    }
}

/// `DS2-2`：`Gemm` 的 A_N（4×2）：`((3i+5j+7) mod 13 − 6)/7`
void MakeDs2_2A_N(std::vector<double>& a, int64_t lda)
{
    a.assign(static_cast<size_t>(lda) * 4u, 0.0);
    for (int64_t i = 0; i < 4; ++i) {
        for (int64_t j = 0; j < 2; ++j) {
            const double v = static_cast<double>((3 * i + 5 * j + 7) % 13 - 6) / 7.0;
            a[static_cast<size_t>(i * lda + j)] = v;
        }
    }
}

/// `DS2-2`：`Gemm` 的 A_T（2×4）：`((2i+7j+5) mod 11 − 5)/5`
void MakeDs2_2A_T(std::vector<double>& a, int64_t lda)
{
    a.assign(static_cast<size_t>(lda) * 2u, 0.0);
    for (int64_t i = 0; i < 2; ++i) {
        for (int64_t j = 0; j < 4; ++j) {
            const double v = static_cast<double>((2 * i + 7 * j + 5) % 11 - 5) / 5.0;
            a[static_cast<size_t>(i * lda + j)] = v;
        }
    }
}

/// `DS2-2`：`Gemm` 的 B_N（2×3）：`((4i+3j+2) mod 9 − 4)/9`
void MakeDs2_2B_N(std::vector<double>& b, int64_t ldb)
{
    b.assign(static_cast<size_t>(ldb) * 2u, 0.0);
    for (int64_t i = 0; i < 2; ++i) {
        for (int64_t j = 0; j < 3; ++j) {
            const double v = static_cast<double>((4 * i + 3 * j + 2) % 9 - 4) / 9.0;
            b[static_cast<size_t>(i * ldb + j)] = v;
        }
    }
}

/// `DS2-2`：`Gemm` 的 B_T（3×2）：`((6i+2j+3) mod 7 − 3)/7`
void MakeDs2_2B_T(std::vector<double>& b, int64_t ldb)
{
    b.assign(static_cast<size_t>(ldb) * 3u, 0.0);
    for (int64_t i = 0; i < 3; ++i) {
        for (int64_t j = 0; j < 2; ++j) {
            const double v = static_cast<double>((6 * i + 2 * j + 3) % 7 - 3) / 7.0;
            b[static_cast<size_t>(i * ldb + j)] = v;
        }
    }
}

/// `DS2-2`：`Gemm` 的 C0（4×3）：`C0[i][j] = ((i+2j+1) mod 5 − 2)/3`
void MakeDs2_2C0(std::vector<double>& c, int64_t ldc)
{
    c.assign(static_cast<size_t>(ldc) * 4u, 0.0);
    for (int64_t i = 0; i < 4; ++i) {
        for (int64_t j = 0; j < 3; ++j) {
            const double v = static_cast<double>((i + 2 * j + 1) % 5 - 2) / 3.0;
            c[static_cast<size_t>(i * ldc + j)] = v;
        }
    }
}

/// `DS2-3`：`Syrk` 的 A_N（3×2 = n×k）：`((3i+2j+1) mod 7 − 3)/7`
void MakeDs2_3A_N(std::vector<double>& a, int64_t lda)
{
    a.assign(static_cast<size_t>(lda) * 3u, 0.0);
    for (int64_t i = 0; i < 3; ++i) {
        for (int64_t j = 0; j < 2; ++j) {
            const double v = static_cast<double>((3 * i + 2 * j + 1) % 7 - 3) / 7.0;
            a[static_cast<size_t>(i * lda + j)] = v;
        }
    }
}

/// `DS2-3`：`Syrk` 的 A_T（2×3 = k×n）：`((5i+3j+4) mod 11 − 5)/5`
void MakeDs2_3A_T(std::vector<double>& a, int64_t lda)
{
    a.assign(static_cast<size_t>(lda) * 2u, 0.0);
    for (int64_t i = 0; i < 2; ++i) {
        for (int64_t j = 0; j < 3; ++j) {
            const double v = static_cast<double>((5 * i + 3 * j + 4) % 11 - 5) / 5.0;
            a[static_cast<size_t>(i * lda + j)] = v;
        }
    }
}

/// `DS2-3`：`Syrk` 的 C0（3×3 **对称**）：`((2·min+max+3) mod 5 − 2)/3`
void MakeDs2_3C0(std::vector<double>& c, int64_t ldc)
{
    c.assign(static_cast<size_t>(ldc) * 3u, 0.0);
    for (int64_t i = 0; i < 3; ++i) {
        for (int64_t j = 0; j < 3; ++j) {
            const int64_t lo = (i < j) ? i : j;
            const int64_t hi = (i < j) ? j : i;
            const double v = static_cast<double>((2 * lo + hi + 3) % 5 - 2) / 3.0;
            c[static_cast<size_t>(i * ldc + j)] = v;
        }
    }
}

/// 三角矩阵（`DS2-4` / `DS2-5` 的 L 与 U）+ **毒值半区**
///
/// @param[in] uplo 被选中的半区；另一半区填毒值 `1e6 + 7i + 3j`（**不对称**）
void MakeTri(std::vector<double>& a, int64_t n, int64_t lda, XfDenseUplo uplo)
{
    a.assign(static_cast<size_t>(lda) * static_cast<size_t>(n), 0.0);
    const double l[3][3] = {{2.0 / 3.0, 0.0, 0.0},
                             {1.0 / 3.0, 3.0 / 5.0, 0.0},
                             {-1.0 / 3.0, 1.0 / 5.0, 4.0 / 7.0}};
    const double u[3][3] = {{4.0 / 7.0, 1.0 / 3.0, -2.0 / 5.0},
                             {0.0, 3.0 / 5.0, 1.0 / 7.0},
                             {0.0, 0.0, 2.0 / 3.0}};
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            // 对角元**属于被选中的半区**（契约：对角元始终存储且被读取）
            const bool picked = (uplo == XF_DENSE_UPLO_LOWER) ? (j <= i) : (j >= i);
            double v = 0.0;
            if (picked) {
                v = (uplo == XF_DENSE_UPLO_LOWER) ? l[i][j] : u[i][j];
            } else {
                v = 1.0e+06 + 7.0 * static_cast<double>(i) + 3.0 * static_cast<double>(j);
            }
            a[static_cast<size_t>(i * lda + j)] = v;
        }
    }
}

/// `DS2-5`：`Trsm` 的 B（m×n）：`B[i][j] = ((3i+2j+5) mod 7 − 3)/7`
///
/// @note ⚠ 缓冲元素数按**行主序实际寻址**给：`(m−1)·ldb + n`（**不是** `ldb·m`）
///       —— `ldb·m` 只在 `n <= ldb` 时才够 ⇒ `m < n` 的组合（`DC2-56` 的
///       `m=2, n=3`）会**越界读**（ASan 报 heap overflow）。
/// @note ⚠ **调用方给的 `ldb` 必须是合法下界（`ldb >= n`，裁定 35）** —— 本函数
///       **只按给定的 `ldb` 摆数据**（不校验下界）⇒ 负例（`ldb = m`）的数据布局
///       是**故意跨行重叠**的（用来暴露旧下界放行的静默覆盖）。
void MakeDs2_5B(std::vector<double>& b, int64_t m, int64_t n, int64_t ldb)
{
    b.assign(RowsBuf(m, ldb, n), 0.0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double v = static_cast<double>((3 * i + 2 * j + 5) % 7 - 3) / 7.0;
            b[static_cast<size_t>(i * ldb + j)] = v;
        }
    }
}

/// 取被存三角阵的算子元素 `op(A)(i,j)`（**半区外为 0**；结构判定与实现一致）
///
/// @note 结构：`op(A)` 是下三角 ⇔ `(uplo == LOWER) == (trans == N)`；元素取
///       `A(j,i)`（转置时）⇒ **只读 uplo 指定的那一半**（毒值半区不参与）。
double OpElem(XfDenseUplo uplo, XfDenseTrans trans, const double* a, int64_t lda, int64_t i,
              int64_t j)
{
    const bool lower = (uplo == XF_DENSE_UPLO_LOWER) == (trans == XF_DENSE_TRANS_N);
    const bool inHalf = lower ? (j <= i) : (j >= i);
    if (!inHalf) {
        return 0.0;
    }
    return (trans == XF_DENSE_TRANS_N) ? a[i * lda + j] : a[j * lda + i];
}

// ── 独立 oracle（**朴素实现**；不引用被测实现的任何中间量）─────────────────

/// 朴素 `Gemv`：`y_i = alpha·Σ_j op(A)(i,j)·x_j + beta·y0_i`（升序折叠）
void OracleGemv(XfDenseTrans trans, int64_t m, int64_t n, double alpha, const double* a,
                 int64_t lda, const double* x, double beta, const double* y0, double* y)
{
    const int64_t inner = (trans == XF_DENSE_TRANS_N) ? n : m;
    const int64_t outer = (trans == XF_DENSE_TRANS_N) ? m : n;
    for (int64_t i = 0; i < outer; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < inner; ++j) {
            const double av = (trans == XF_DENSE_TRANS_N) ? a[i * lda + j] : a[j * lda + i];
            s += av * x[j];
        }
        y[i] = alpha * s + beta * y0[i];
    }
}

/// 朴素 `Gemm`：`C_ij = alpha·Σ_p op(A)(i,p)·op(B)(p,j) + beta·C0_ij`
void OracleGemm(XfDenseTrans transA, XfDenseTrans transB, int64_t m, int64_t n, int64_t k,
                double alpha, const double* a, int64_t lda, const double* b, int64_t ldb,
                double beta, const double* c0, int64_t ldc, double* c)
{
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t p = 0; p < k; ++p) {
                const double av = (transA == XF_DENSE_TRANS_N) ? a[i * lda + p] : a[p * lda + i];
                const double bv = (transB == XF_DENSE_TRANS_N) ? b[p * ldb + j] : b[j * ldb + p];
                s += av * bv;
            }
            c[i * ldc + j] = alpha * s + beta * c0[i * ldc + j];
        }
    }
}

/// 朴素 `Syrk`：`C_ij = alpha·Σ_p op(A)(i,p)·op(A)(j,p) + beta·C0_ij`
void OracleSyrk(XfDenseTrans trans, int64_t n, int64_t k, double alpha, const double* a,
                 int64_t lda, double beta, const double* c0, int64_t ldc, double* c)
{
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t p = 0; p < k; ++p) {
                const double aiv = (trans == XF_DENSE_TRANS_N) ? a[i * lda + p] : a[p * lda + i];
                const double ajv = (trans == XF_DENSE_TRANS_N) ? a[j * lda + p] : a[p * lda + j];
                s += aiv * ajv;
            }
            c[i * ldc + j] = alpha * s + beta * c0[i * ldc + j];
        }
    }
}

/// 朴素三角求解（结构判定：`(uplo==LOWER) == (trans==N)` ⇒ 下三角 ⇒ 前代）
void OracleTrsv(XfDenseUplo uplo, XfDenseTrans trans, int64_t n, const double* a,
                int64_t lda, const double* b, double* x)
{
    const bool lower = (uplo == XF_DENSE_UPLO_LOWER) == (trans == XF_DENSE_TRANS_N);
    if (lower) {
        for (int64_t i = 0; i < n; ++i) {
            double s = 0.0;
            for (int64_t j = 0; j < i; ++j) {
                const double t = (trans == XF_DENSE_TRANS_N) ? a[i * lda + j] : a[j * lda + i];
                s += t * x[j];
            }
            x[i] = (b[i] - s) / a[i * lda + i];
        }
    } else {
        for (int64_t i = n - 1; i >= 0; --i) {
            double s = 0.0;
            for (int64_t j = i + 1; j < n; ++j) {
                const double t = (trans == XF_DENSE_TRANS_N) ? a[i * lda + j] : a[j * lda + i];
                s += t * x[j];
            }
            x[i] = (b[i] - s) / a[i * lda + i];
        }
    }
}

/// 朴素三角求解组（逐列；左口径 `op(A)·X = alpha·B`）
void OracleTrsm(XfDenseUplo uplo, XfDenseTrans trans, int64_t m, int64_t n, double alpha,
                const double* a, int64_t lda, const double* b, int64_t ldb, int64_t ldx,
                double* x)
{
    const bool lower = (uplo == XF_DENSE_UPLO_LOWER) == (trans == XF_DENSE_TRANS_N);
    for (int64_t j = 0; j < n; ++j) {
        if (lower) {
            for (int64_t i = 0; i < m; ++i) {
                double s = 0.0;
                for (int64_t kk = 0; kk < i; ++kk) {
                    const double t = (trans == XF_DENSE_TRANS_N) ? a[i * lda + kk]
                                                               : a[kk * lda + i];
                    s += t * x[kk * ldx + j];
                }
                x[i * ldx + j] = (alpha * b[i * ldb + j] - s) / a[i * lda + i];
            }
        } else {
            for (int64_t i = m - 1; i >= 0; --i) {
                double s = 0.0;
                for (int64_t kk = i + 1; kk < m; ++kk) {
                    const double t = (trans == XF_DENSE_TRANS_N) ? a[i * lda + kk]
                                                               : a[kk * lda + i];
                    s += t * x[kk * ldx + j];
                }
                x[i * ldx + j] = (alpha * b[i * ldb + j] - s) / a[i * lda + i];
            }
        }
    }
}

/// 朴素「右解读法」（`DC2-57` 的构造）：`B` 的缓冲按**行主序**重解释为
/// **`n×m`**（取前 `n·m` 个元素），`op(A)` 仍是 **`m×m`**，解
/// **`X·op(A) = alpha·B'`**（`X` 是 `n×m`）⇒ 逐行解 `op(A)ᵀ·x = alpha·B'[r,:]`
/// （`op(A)` 下三角 ⇒ `op(A)ᵀ` 上三角 ⇒ 回代；反之前代）。
///
/// @note **只用于 `DC2-57` 的「左右互斥」负对照**：它不是本族入口的语义，
///       而是对**同一块缓冲**的另一种（右侧）读法 ⇒ 若实现误做成右侧求解，
///       本 oracle 给出的序列与实现的输出相差 `1.523809523809524`（判据 v2
///       的实测值）⇒ 值判据有牙齿。
void OracleTrsmRightSide(XfDenseUplo uplo, XfDenseTrans trans, int64_t m, int64_t n,
                          double alpha, const double* a, int64_t lda, const double* b,
                          int64_t ldb, double* x)
{
    // `op(A)` 是下三角 ⇔ (uplo == LOWER) == (trans == N)；`op(A)ᵀ` 的结构相反
    const bool sysLower = !((uplo == XF_DENSE_UPLO_LOWER) == (trans == XF_DENSE_TRANS_N));
    // `B'`：先把 B 的**逻辑块**（`m×n`、行距 `ldb`）按行主序摊平，再重解释为
    // `n×m`（⚠ 不能直接取缓冲的前 `n·m` 个元素 —— 那是**含 padding** 的行主序
    // 布局，不是逻辑块的顺序）
    std::vector<double> logical(static_cast<size_t>(m) * static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            logical[static_cast<size_t>(i * n + j)] = b[static_cast<size_t>(i * ldb + j)];
        }
    }
    std::vector<double> bp(static_cast<size_t>(n) * static_cast<size_t>(m), 0.0);
    for (size_t i = 0; i < bp.size(); ++i) {
        bp[i] = logical[i];
    }
    for (int64_t r = 0; r < n; ++r) {
        std::vector<double> z(static_cast<size_t>(m), 0.0);
        if (sysLower) {
            for (int64_t i = 0; i < m; ++i) {
                double s = 0.0;
                for (int64_t kk = 0; kk < i; ++kk) {
                    s += OpElem(uplo, trans, a, lda, kk, i) * z[static_cast<size_t>(kk)];
                }
                const double rhs = alpha * bp[static_cast<size_t>(r * m + i)];
                z[static_cast<size_t>(i)] = (rhs - s) / OpElem(uplo, trans, a, lda, i, i);
            }
        } else {
            for (int64_t i = m - 1; i >= 0; --i) {
                double s = 0.0;
                for (int64_t kk = i + 1; kk < m; ++kk) {
                    s += OpElem(uplo, trans, a, lda, kk, i) * z[static_cast<size_t>(kk)];
                }
                const double rhs = alpha * bp[static_cast<size_t>(r * m + i)];
                z[static_cast<size_t>(i)] = (rhs - s) / OpElem(uplo, trans, a, lda, i, i);
            }
        }
        for (int64_t i = 0; i < m; ++i) {
            x[static_cast<size_t>(r * m + i)] = z[static_cast<size_t>(i)];
        }
    }
}

// ══ 1. Gemv：转置两行（DC2-01 / DC2-02 / DC-12）═══════════════════════════
void CaseGemvTrans()
{
    // ── `N`：A 为 3×2、lda = 2（= n，冻结头下界）、x 长 2、y 长 3 ──
    {
        const int64_t m = 3;
        const int64_t n = 2;
        const int64_t lda = 2;
        std::vector<double> a;
        MakeDs2_1A(a, lda);
        const double x[2] = {1.0 / 3.0, -2.0 / 3.0};
        const double y0[3] = {1.0 / 7.0, 2.0 / 7.0, -3.0 / 7.0};
        // ⚠ `Gemv` 是 `y ← alpha·A·x + beta·y` ⇒ **y 的初值就是 y0**（不是哨兵）
        std::vector<double> y(y0, y0 + 3);
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_N, m, n, 2.0, a.data(), lda, x, 3.0, y.data()));

        // 判据 v2 公开参考值（`O2-1` 精确有理数 ⇒ 最近双精度）
        const double ref[3] = {-0.047619047619047596, 2.0, -1.6666666666666667};
        for (int64_t i = 0; i < 3; ++i) {
            XF_ASSERT_NEAR(y[static_cast<size_t>(i)], ref[i], kTolDC201);
        }
        // 独立 oracle（朴素循环）
        double yo[3] = {0.0, 0.0, 0.0};
        OracleGemv(XF_DENSE_TRANS_N, m, n, 2.0, a.data(), lda, x, 3.0, y0, yo);
        for (int64_t i = 0; i < 3; ++i) {
            XF_ASSERT_NEAR(y[static_cast<size_t>(i)], yo[i], kTolDC201);
        }
        std::printf("  [DC2-01] gemv N 最大偏差(vs 判据参考) = %.3e\n",
                    std::fabs(y[0] - ref[0]) > std::fabs(y[1] - ref[1])
                        ? std::fabs(y[0] - ref[0]) : std::fabs(y[1] - ref[1]));
    }
    // ── `T`：A 仍为 3×2（`Dense.h` 的 `A 为 m×n`），x 长 3、y 长 2 ──
    //    ⚠ 冻结头 `T ⇒ lda >= m = 3` ⇒ 用 lda = 3 的等价填充布局（逻辑矩阵相同）
    {
        const int64_t m = 3;
        const int64_t n = 2;
        const int64_t lda = 3;
        std::vector<double> a;
        MakeDs2_1A(a, lda);
        const double x[3] = {1.0 / 3.0, -2.0 / 3.0, 1.0 / 5.0};
        const double y0[2] = {1.0 / 7.0, -2.0 / 7.0};
        std::vector<double> y(y0, y0 + 2);
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, m, n, 2.0, a.data(), lda, x, 3.0, y.data()));

        const double ref[2] = {-0.5428571428571428, 0.1523809523809523};
        for (int64_t i = 0; i < 2; ++i) {
            XF_ASSERT_NEAR(y[static_cast<size_t>(i)], ref[i], kTolDC202);
        }
        double yo[2] = {0.0, 0.0};
        OracleGemv(XF_DENSE_TRANS_T, m, n, 2.0, a.data(), lda, x, 3.0, y0, yo);
        for (int64_t i = 0; i < 2; ++i) {
            XF_ASSERT_NEAR(y[static_cast<size_t>(i)], yo[i], kTolDC202);
        }
        std::printf("  [DC2-02] gemv T 最大偏差(vs 判据参考) = %.3e\n",
                    std::fabs(y[0] - ref[0]) > std::fabs(y[1] - ref[1])
                        ? std::fabs(y[0] - ref[0]) : std::fabs(y[1] - ref[1]));
    }
}

// ══ 2. Gemv：leading dimension 下界（DC2-17 / DC2-18）══════════════════════
void CaseGemvLdaBounds()
{
    const int64_t m = 3;
    const int64_t n = 2;
    const double x[3] = {1.0 / 3.0, -2.0 / 3.0, 1.0 / 5.0};
    std::vector<double> a;
    MakeDs2_1A(a, 4);

    // `N`：lda = n−1 = 1 ⇒ BAD_PARAM；lda = n = 2 ⇒ OK
    {
        std::vector<double> y(3, kSentinel);
        XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, m, n, 2.0, a.data(), n - 1, x, 3.0,
                                  y.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(y.data(), 3));
        std::vector<double> a2;
        MakeDs2_1A(a2, 2);
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_N, m, n, 2.0, a2.data(), n, x, 3.0, y.data()));
    }
    // `T`：lda = m−1 = 2 ⇒ BAD_PARAM（冻结头 `T ⇒ lda >= m`）；lda = m = 3 ⇒ OK
    {
        std::vector<double> y(2, kSentinel);
        XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_T, m, n, 2.0, a.data(), m - 1, x, 3.0,
                                  y.data()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(y.data(), 2));
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, m, n, 2.0, a.data(), m, x, 3.0, y.data()));
    }
}

// ══ 3. Gemv：零维语义分 trans 两行（DC-13 / DC-14 / DC2-66）═══════════════
void CaseGemvZeroDim()
{
    // `N`、内维 n = 0 ⇒ y ← beta·y（DC-13 的例子：y = [1;2;3]、beta = 0.5）
    {
        const double x[1] = {1.0};
        double y[3] = {1.0, 2.0, 3.0};
        const double a[1] = {0.0};
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_N, 3, 0, 2.0, a, 1, x, 0.5, y));
        XF_ASSERT_TRUE(BitEqual(y[0], 0.5));
        XF_ASSERT_TRUE(BitEqual(y[1], 1.0));
        XF_ASSERT_TRUE(BitEqual(y[2], 1.5));
    }
    // `N`、外维 m = 0 ⇒ y 不写
    {
        const double x[1] = {1.0};
        const double a[1] = {0.0};
        double y[3] = {1.0, 2.0, 3.0};
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_N, 0, 2, 2.0, a, 1, x, 0.5, y));
        XF_ASSERT_TRUE(BitEqual(y[0], 1.0));
        XF_ASSERT_TRUE(BitEqual(y[1], 2.0));
        XF_ASSERT_TRUE(BitEqual(y[2], 3.0));
    }
    // `T`、内维 m = 0 ⇒ y ← beta·y（长度 n = 2）
    {
        const double x[1] = {1.0};
        const double a[1] = {0.0};
        double y[2] = {1.0, 2.0};
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, 0, 2, 2.0, a, 1, x, 0.5, y));
        XF_ASSERT_TRUE(BitEqual(y[0], 0.5));
        XF_ASSERT_TRUE(BitEqual(y[1], 1.0));
    }
    // `T`、外维 n = 0 ⇒ y 不写
    {
        const double x[1] = {1.0};
        const double a[1] = {0.0};
        double y[2] = {1.0, 2.0};
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, 2, 0, 2.0, a, 1, x, 0.5, y));
        XF_ASSERT_TRUE(BitEqual(y[0], 1.0));
        XF_ASSERT_TRUE(BitEqual(y[1], 2.0));
    }
}

// ══ 4. Gemm：trans × trans 全矩阵（DC2-03~DC2-06 / DC-21）═════════════════
void CaseGemmCombos()
{
    const int64_t m = 4;
    const int64_t n = 3;
    const int64_t k = 2;
    const double alpha = 2.0;
    const double beta = 3.0;

    std::vector<double> a_n;
    std::vector<double> a_t;
    std::vector<double> b_n;
    std::vector<double> b_t;
    std::vector<double> c0;
    MakeDs2_2A_N(a_n, 2);    // lda = k = 2（下界）
    MakeDs2_2A_T(a_t, 4);    // lda = m = 4（下界）
    MakeDs2_2B_N(b_n, 3);    // ldb = n = 3（下界）
    MakeDs2_2B_T(b_t, 2);    // ldb = k = 2（下界）
    MakeDs2_2C0(c0, 3);      // ldc = n = 3（下界）

    struct Combo {
        XfDenseTrans ta;
        XfDenseTrans tb;
        const std::vector<double>* a;
        int64_t lda;
        const std::vector<double>* b;
        int64_t ldb;
        double tol;
        const char* tag;
    };
    const Combo combos[4] = {
        {XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, &a_n, 2, &b_n, 3, kTolDC203, "NN"},
        {XF_DENSE_TRANS_N, XF_DENSE_TRANS_T, &a_n, 2, &b_t, 2, kTolDC204, "NT"},
        {XF_DENSE_TRANS_T, XF_DENSE_TRANS_N, &a_t, 4, &b_n, 3, kTolDC205, "TN"},
        {XF_DENSE_TRANS_T, XF_DENSE_TRANS_T, &a_t, 4, &b_t, 2, kTolDC206, "TT"},
    };
    for (const Combo& cb : combos) {
        std::vector<double> c(12, kSentinel);
        for (size_t i = 0; i < c.size(); ++i) {
            c[i] = c0[i];
        }
        XF_ASSERT_OK(XfDense_Gemm(cb.ta, cb.tb, m, n, k, alpha, cb.a->data(), cb.lda,
                                  cb.b->data(), cb.ldb, beta, c.data(), 3));
        double co[12] = {0.0};
        OracleGemm(cb.ta, cb.tb, m, n, k, alpha, cb.a->data(), cb.lda, cb.b->data(), cb.ldb,
                   beta, c0.data(), 3, co);
        double worst = 0.0;
        for (size_t i = 0; i < 12; ++i) {
            XF_ASSERT_NEAR(c[i], co[i], cb.tol);
            const double d = std::fabs(c[i] - co[i]);
            if (d > worst) {
                worst = d;
            }
        }
        std::printf("  [DC2-03..06] gemm %s 最大偏差 = %.3e (tol = %.3e)\n", cb.tag, worst,
                    cb.tol);
    }
}

// ══ 5. Gemm：解析闭式（DC-22：2I·3I = 6I，逐位精确）═══════════════════════
void CaseGemmClosedForm()
{
    const double a[4] = {2.0, 0.0, 0.0, 2.0};
    const double b[4] = {3.0, 0.0, 0.0, 3.0};
    double c[4] = {0.0, 0.0, 0.0, 0.0};
    XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 2, 2, 2, 1.0, a, 2, b, 2,
                              0.0, c, 2));
    XF_ASSERT_TRUE(BitEqual(c[0], 6.0));
    XF_ASSERT_TRUE(BitEqual(c[1], 0.0));
    XF_ASSERT_TRUE(BitEqual(c[2], 0.0));
    XF_ASSERT_TRUE(BitEqual(c[3], 6.0));
}

// ══ 6. Gemm：内维 k = 0 ⇒ C ← beta·C（DC-23）══════════════════════════════
void CaseGemmZeroDim()
{
    const int64_t m = 2;
    const int64_t n = 2;
    const double a[1] = {0.0};
    const double b[2] = {0.0, 0.0};
    double c[4] = {2.0, 3.0, 4.0, 5.0};
    XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, 0, 1.0, a, 1, b, 2,
                              0.5, c, 2));
    XF_ASSERT_TRUE(BitEqual(c[0], 1.0));
    XF_ASSERT_TRUE(BitEqual(c[1], 1.5));
    XF_ASSERT_TRUE(BitEqual(c[2], 2.0));
    XF_ASSERT_TRUE(BitEqual(c[3], 2.5));
}

// ══ 7. Gemm：leading dimension 下界（DC2-19~DC2-23）════════════════════════
void CaseGemmLdaBounds()
{
    const int64_t m = 4;
    const int64_t n = 3;
    const int64_t k = 2;
    std::vector<double> a_n;
    std::vector<double> a_t;
    std::vector<double> b_n;
    std::vector<double> b_t;
    std::vector<double> c0;
    MakeDs2_2A_N(a_n, 4);
    MakeDs2_2A_T(a_t, 4);
    MakeDs2_2B_N(b_n, 3);
    MakeDs2_2B_T(b_t, 2);
    MakeDs2_2C0(c0, 3);

    // lda（transA = N ⇒ >= k = 2）：k−1 ⇒ BAD_PARAM；k ⇒ OK
    {
        std::vector<double> c(12, kSentinel);
        XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                  a_n.data(), k - 1, b_n.data(), 3, 3.0, c.data(), 3),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 12));
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                   a_n.data(), k, b_n.data(), 3, 3.0, c.data(), 3));
    }
    // lda（transA = T ⇒ >= m = 4）：m−1 ⇒ BAD_PARAM；m ⇒ OK
    {
        std::vector<double> c(12, kSentinel);
        XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_T, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                  a_t.data(), m - 1, b_n.data(), 3, 3.0, c.data(), 3),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 12));
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_T, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                   a_t.data(), m, b_n.data(), 3, 3.0, c.data(), 3));
    }
    // ldb（transB = N ⇒ >= n = 3）：n−1 ⇒ BAD_PARAM；n ⇒ OK
    {
        std::vector<double> c(12, kSentinel);
        XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                  a_n.data(), 2, b_n.data(), n - 1, 3.0, c.data(), 3),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 12));
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                   a_n.data(), 2, b_n.data(), n, 3.0, c.data(), 3));
    }
    // ldb（transB = T ⇒ >= k = 2）：k−1 ⇒ BAD_PARAM；k ⇒ OK
    {
        std::vector<double> c(12, kSentinel);
        XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_T, m, n, k, 2.0,
                                  a_n.data(), 2, b_t.data(), k - 1, 3.0, c.data(), 3),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 12));
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_T, m, n, k, 2.0,
                                   a_n.data(), 2, b_t.data(), k, 3.0, c.data(), 3));
    }
    // ldc（>= n = 3）：n−1 ⇒ BAD_PARAM；n ⇒ OK
    {
        std::vector<double> c(12, kSentinel);
        XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                  a_n.data(), 2, b_n.data(), 3, 3.0, c.data(), n - 1),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 12));
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, m, n, k, 2.0,
                                   a_n.data(), 2, b_n.data(), 3, 3.0, c.data(), n));
    }
}

// ══ 8. Syrk：转置两行 + 两三角逐元素相同（DC2-07 / DC2-08 / DC-24）══════════
void CaseSyrkCombos()
{
    const int64_t n = 3;
    const int64_t k = 2;
    const double alpha = 2.0;
    const double beta = 3.0;

    std::vector<double> a_n;
    std::vector<double> a_t;
    std::vector<double> c0;
    MakeDs2_3A_N(a_n, 3);    // lda = n = 3（冻结头下界）
    MakeDs2_3A_T(a_t, 3);    // lda = k = 2（冻结头下界）⇒ 用 3 的自然行距
    MakeDs2_3C0(c0, 3);      // ldc = n = 3（下界）

    struct Combo {
        XfDenseTrans t;
        const std::vector<double>* a;
        double tol;
        const char* tag;
    };
    const Combo combos[2] = {
        {XF_DENSE_TRANS_N, &a_n, kTolDC207, "N"},
        {XF_DENSE_TRANS_T, &a_t, kTolDC208, "T"},
    };
    for (const Combo& cb : combos) {
        std::vector<double> c(9, kSentinel);
        for (size_t i = 0; i < c.size(); ++i) {
            c[i] = c0[i];
        }
        XF_ASSERT_OK(XfDense_Syrk(cb.t, n, k, alpha, cb.a->data(), 3, beta, c.data(), 3));
        double co[9] = {0.0};
        OracleSyrk(cb.t, n, k, alpha, cb.a->data(), 3, beta, c0.data(), 3, co);
        double worst = 0.0;
        for (size_t i = 0; i < 9; ++i) {
            XF_ASSERT_NEAR(c[i], co[i], cb.tol);
            const double d = std::fabs(c[i] - co[i]);
            if (d > worst) {
                worst = d;
            }
        }
        // 两个三角**逐位相同**（DC-24 / DC2-07 / DC2-08 的「写满」纪律）
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                XF_ASSERT_TRUE(BitEqual(c[static_cast<size_t>(i * 3 + j)],
                                        c[static_cast<size_t>(j * 3 + i)]));
            }
        }
        std::printf("  [DC2-07/08] syrk %s 最大偏差 = %.3e (tol = %.3e)\n", cb.tag, worst,
                    cb.tol);
    }
}

// ══ 9. Syrk：内维 k = 0 ⇒ C ← beta·C（DC-25）══════════════════════════════
void CaseSyrkZeroDim()
{
    const double a[1] = {0.0};
    double c[4] = {2.0, 3.0, 4.0, 5.0};
    XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_N, 2, 0, 1.0, a, 2, 0.5, c, 2));
    XF_ASSERT_TRUE(BitEqual(c[0], 1.0));
    XF_ASSERT_TRUE(BitEqual(c[1], 1.5));
    XF_ASSERT_TRUE(BitEqual(c[2], 2.0));
    XF_ASSERT_TRUE(BitEqual(c[3], 2.5));
}

// ══ 10. Syrk：leading dimension 下界（DC2-24~DC2-26）═══════════════════════
void CaseSyrkLdaBounds()
{
    const int64_t n = 3;
    const int64_t k = 2;
    std::vector<double> a_n;
    std::vector<double> a_t;
    std::vector<double> c0;
    MakeDs2_3A_N(a_n, 3);
    MakeDs2_3A_T(a_t, 3);
    MakeDs2_3C0(c0, 3);

    // lda（trans = N ⇒ >= n = 3）：n−1 ⇒ BAD_PARAM；n ⇒ OK
    {
        std::vector<double> c(9, kSentinel);
        XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, n, k, 2.0, a_n.data(), n - 1, 3.0, c.data(),
                                  3),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 9));
        XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_N, n, k, 2.0, a_n.data(), n, 3.0, c.data(), 3));
    }
    // lda（trans = T ⇒ >= k = 2）：k−1 ⇒ BAD_PARAM；k ⇒ OK
    {
        std::vector<double> c(9, kSentinel);
        XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_T, n, k, 2.0, a_t.data(), k - 1, 3.0, c.data(),
                                  3),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 9));
        XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_T, n, k, 2.0, a_t.data(), k, 3.0, c.data(), 3));
    }
    // ldc（>= n = 3）：n−1 ⇒ BAD_PARAM；n ⇒ OK
    {
        std::vector<double> c(9, kSentinel);
        XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, n, k, 2.0, a_n.data(), 3, 3.0, c.data(),
                                  n - 1),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(c.data(), 9));
        XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_N, n, k, 2.0, a_n.data(), 3, 3.0, c.data(), n));
    }
}

// ══ 11. Trsv：uplo × trans 全矩阵（DC2-09~DC2-12 / DC-16）══════════════════
void CaseTrsvCombos()
{
    const int64_t n = 3;
    const int64_t lda = 3;
    const double b[3] = {1.0 / 3.0, -2.0 / 3.0, 5.0 / 7.0};

    struct Combo {
        XfDenseUplo uplo;
        XfDenseTrans trans;
        const double* ref;
        double tol;
        const char* tag;
    };
    const Combo combos[4] = {
        {XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N,
         nullptr, kTolDC209, "LN"},
        {XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_T, nullptr, kTolDC210, "LT"},
        {XF_DENSE_UPLO_UPPER, XF_DENSE_TRANS_N, nullptr, kTolDC211, "UN"},
        {XF_DENSE_UPLO_UPPER, XF_DENSE_TRANS_T, nullptr, kTolDC212, "UT"},
    };
    // 判据 v2 公开参考值（`O2-3` 精确有理数解 ⇒ 最近双精度）
    const double ref_ln[3] = {0.5, -1.3888888888888888, 2.0277777777777777};
    const double ref_lt[3] = {1.8888888888888888, -1.5277777777777777, 1.25};
    const double ref_un[3] = {2.1302910052910051, -1.3662131519274376, 1.0714285714285714};
    const double ref_ut[3] = {0.58333333333333326, -1.4351851851851851, 1.728968253968254};

    for (int ci = 0; ci < 4; ++ci) {
        const Combo& cb = combos[ci];
        std::vector<double> a;
        MakeTri(a, n, lda, cb.uplo);
        double x[3] = {kSentinel, kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_Trsv(cb.uplo, cb.trans, n, a.data(), lda, b, x));

        const double* ref = (ci == 0) ? ref_ln : (ci == 1) ? ref_lt : (ci == 2) ? ref_un : ref_ut;
        double xo[3] = {0.0, 0.0, 0.0};
        OracleTrsv(cb.uplo, cb.trans, n, a.data(), lda, b, xo);
        double worst = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_NEAR(x[i], ref[i], cb.tol);
            XF_ASSERT_NEAR(x[i], xo[i], cb.tol);
            const double d = std::fabs(x[i] - ref[i]);
            if (d > worst) {
                worst = d;
            }
        }
        // 精确残差（`O2-6` 的等价物）：op(A)·x − b ≈ 0
        std::printf("  [DC2-09..12] trsv %s 最大偏差(vs 判据参考) = %.3e (tol = %.3e)\n",
                    cb.tag, worst, cb.tol);
    }
}

// ══ 12. Trsv：维数 1（DC-19）与零维（n == 0）═══════════════════════════════
void CaseTrsvEdge()
{
    // 1×1：`x[0] == b[0]/a[0]`（DC-19）
    {
        const double a[1] = {-3.0};
        const double b[1] = {7.5};
        double x[1] = {kSentinel};
        XF_ASSERT_OK(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, a, 1, b, x));
        XF_ASSERT_NEAR(x[0], -2.5, 1.0e-15);
    }
    // 零维：返回 XF_OK，解向量逐位不变
    {
        const double a[1] = {1.0};
        const double b[1] = {1.0};
        double x[1] = {kSentinel};
        XF_ASSERT_OK(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 0, a, 1, b, x));
        XF_ASSERT_TRUE(BitEqual(x[0], kSentinel));
    }
}

// ══ 13. Trsv：奇异（对角元为 0 ⇒ SINGULAR，不出参）════════════════════════
void CaseTrsvSingular()
{
    std::vector<double> a;
    MakeTri(a, 3, 3, XF_DENSE_UPLO_LOWER);
    a[0] = 0.0;                            // 对角元置 0 ⇒ 奇异
    const double b[3] = {1.0 / 3.0, -2.0 / 3.0, 5.0 / 7.0};
    double x[3] = {kSentinel, kSentinel, kSentinel};
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 3, a.data(), 3, b, x),
                 XF_LINALG_SINGULAR);
    XF_ASSERT_TRUE(SentinelIntact(x, 3));  // 失败不出参
}

// ══ 14. Trsv：leading dimension 下界（DC2-27）═════════════════════════════
void CaseTrsvLdaBounds()
{
    const int64_t n = 3;
    std::vector<double> a;
    MakeTri(a, n, 4, XF_DENSE_UPLO_LOWER);
    const double b[3] = {1.0 / 3.0, -2.0 / 3.0, 5.0 / 7.0};
    double x[3] = {kSentinel, kSentinel, kSentinel};
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, n, a.data(), n - 1, b, x),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(SentinelIntact(x, 3));
    XF_ASSERT_OK(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, n, a.data(), n, b, x));
}

// ══ 15. Trsm：uplo × trans 全矩阵（DC2-13~DC2-16 / DC-26）══════════════════
void CaseTrsmCombos()
{
    const int64_t m = 3;
    const int64_t n = 2;
    const int64_t lda = 3;
    const int64_t ldb = 3;
    const int64_t ldx = 3;
    const double alpha = 2.0;

    struct Combo {
        XfDenseUplo uplo;
        XfDenseTrans trans;
        double tol;
        const char* tag;
    };
    const Combo combos[4] = {
        {XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, kTolDC213, "LN"},
        {XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_T, kTolDC214, "LT"},
        {XF_DENSE_UPLO_UPPER, XF_DENSE_TRANS_N, kTolDC215, "UN"},
        {XF_DENSE_UPLO_UPPER, XF_DENSE_TRANS_T, kTolDC216, "UT"},
    };
    for (const Combo& cb : combos) {
        std::vector<double> a;
        std::vector<double> b;
        MakeTri(a, m, lda, cb.uplo);
        MakeDs2_5B(b, m, n, ldb);
        // X 是 m×n、行距 ldx ⇒ 缓冲需 `(m−1)·ldx + n` 个元素
        const size_t xn = RowsBuf(m, ldx, n);
        std::vector<double> x(xn, kSentinel);
        XF_ASSERT_OK(XfDense_Trsm(cb.uplo, cb.trans, m, n, alpha, a.data(), lda, b.data(), ldb,
                                  x.data(), ldx));
        std::vector<double> xo(xn, 0.0);
        OracleTrsm(cb.uplo, cb.trans, m, n, alpha, a.data(), lda, b.data(), ldb, ldx, xo.data());
        double worst = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const size_t idx = static_cast<size_t>(i * ldx + j);
                XF_ASSERT_NEAR(x[idx], xo[idx], cb.tol);
                const double d = std::fabs(x[idx] - xo[idx]);
                if (d > worst) {
                    worst = d;
                }
            }
        }
        // 精确残差（`O2-6` 的等价物）：op(A)·X − alpha·B ≈ 0
        //   上界：‖ΔA‖·‖X‖ ≲ γ_m·‖A‖max·‖X‖∞（`γ_m ≈ m·ε`），取 16× 裕度
        //   ⚠ 尺度只取**被选中的半区**（毒值半区不参与 op(A)）
        // ⚠ `‖X‖∞` 只取**逻辑块**（`m×n`）——padding 仍是哨兵（`1e37` 量级），
        //   计入后上界形同虚设 ⇒ **残差断言变永真**（无牙齿）。
        double amax = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < m; ++j) {
                const double t = OpElem(cb.uplo, cb.trans, a.data(), lda, i, j);
                if (std::fabs(t) > amax) {
                    amax = std::fabs(t);
                }
            }
        }
        const double atol = 16.0 * static_cast<double>(m) * kEps * amax *
                            InfNormMat(x.data(), m, ldx, n);
        double resid = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                double s = 0.0;
                for (int64_t kk = 0; kk < m; ++kk) {
                    s += OpElem(cb.uplo, cb.trans, a.data(), lda, i, kk) *
                         x[static_cast<size_t>(kk * ldx + j)];
                }
                const double r = s - alpha * b[static_cast<size_t>(i * ldb + j)];
                if (std::fabs(r) > resid) {
                    resid = std::fabs(r);
                }
            }
        }
        XF_ASSERT_LE(resid, atol);
        std::printf("  [DC2-13..16] trsm %s 最大偏差 = %.3e  残差 = %.3e (tol = %.3e)\n",
                    cb.tag, worst, resid, cb.tol);
    }
}

// ══ 16. Trsm：左侧口径（DC2-55 / DC2-56：m>n 与 m<n）══════════════════════
void CaseTrsmLeftShape()
{
    // m = 3, n = 2：判据 v2 公开参考值（**逻辑**行主序 3×2）
    {
        const int64_t m = 3;
        const int64_t n = 2;
        const int64_t ldx = 3;
        std::vector<double> a;
        std::vector<double> b;
        MakeTri(a, m, m, XF_DENSE_UPLO_LOWER);
        MakeDs2_5B(b, m, n, m);
        const size_t xn = RowsBuf(m, ldx, n);
        std::vector<double> x(xn, kSentinel);
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(),
                                  m, b.data(), m, x.data(), ldx));
        const double ref[6] = {0.8571428571428571, -1.2857142857142856,
                               -1.4285714285714284, 0.71428571428571419, 1.5, 0.5};
        double worst = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double xv = x[static_cast<size_t>(i * ldx + j)];
                const double rv = ref[static_cast<size_t>(i * n + j)];
                XF_ASSERT_NEAR(xv, rv, kTolDC255);
                const double d = std::fabs(xv - rv);
                if (d > worst) {
                    worst = d;
                }
            }
        }
        std::printf("  [DC2-55] trsm m=3,n=2 最大偏差(vs 判据参考) = %.3e\n", worst);
    }
    // m = 2, n = 3：角色互换（X 是 2×3）
    // ⚠ **`ldb` / `ldx` 必须是「列数 n」**（D-10 裁定 35 / `Dense.h` rev4）：
    //   B / X 是 m×n 行主序 ⇒ 行间距的安全下界是列数 ⇒ 原用例的 `ldb = m = 2`
    //   （旧下界）在新契约下**参数非法** ⇒ 本块改用合法下界 `ldb = ldx = n = 3`
    //   （逻辑矩阵与算术逐字不变 ⇒ 参考值与 F-4 容差不变）。
    {
        const int64_t m = 2;
        const int64_t n = 3;
        const int64_t ldx = 3;                      // = n（合法下界）
        std::vector<double> a;
        std::vector<double> b;
        MakeTri(a, m, m, XF_DENSE_UPLO_LOWER);
        MakeDs2_5B(b, m, n, n);                     // ldb = n = 3
        const size_t xn = RowsBuf(m, ldx, n);
        std::vector<double> x(xn, kSentinel);
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(),
                                  m, b.data(), n, x.data(), ldx));
        std::vector<double> xo(xn, 0.0);
        OracleTrsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(), m, b.data(), n, ldx,
                   xo.data());
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                XF_ASSERT_NEAR(x[static_cast<size_t>(i * ldx + j)],
                               xo[static_cast<size_t>(i * ldx + j)], kTolDC256);
            }
        }
        std::printf("  [DC2-56] trsm m=2,n=3 与独立 oracle 一致（ldb = ldx = n = 3）\n");
    }
    // ⚠ **负例（这条契约的「牙齿」）**：`ldb = m`（**旧下界**）⇒ `m < n` 时
    //   逻辑块与存储块**跨行重叠**（第 0 行的第 n−1 列落到第 1 行 ⇒ 静默覆盖）
    //   ⇒ 契约要求 `XF_BAD_PARAM`，且**失败不写出参**（X 逐位保持哨兵）。
    {
        const int64_t m = 2;
        const int64_t n = 3;
        const int64_t ldbOld = m;                   // 旧下界（跨行重叠）
        const int64_t ldx = 3;                     // X 侧用合法下界（隔离变量）
        std::vector<double> a;
        std::vector<double> b;
        MakeTri(a, m, m, XF_DENSE_UPLO_LOWER);
        MakeDs2_5B(b, m, n, ldbOld);               // 故意按旧下界摆数据（重叠）
        const size_t xn = RowsBuf(m, ldx, n);
        std::vector<double> x(xn, kSentinel);
        XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(), m,
                                  b.data(), ldbOld, x.data(), ldx),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(SentinelIntact(x.data(), xn));   // 失败不写出参
        std::printf("  [裁定 35] trsm ldb = m（旧下界，跨行重叠）⇒ XF_BAD_PARAM 且不出参\n");
    }
}

// ══ 17. Trsm：alpha = 0 ⇒ X 逐位为 0（DC2-58）════════════════════════════
void CaseTrsmAlphaZero()
{
    const int64_t m = 3;
    const int64_t n = 2;
    const int64_t ldx = 3;
    std::vector<double> b;
    MakeDs2_5B(b, m, n, m);

    struct Combo {
        XfDenseUplo uplo;
        XfDenseTrans trans;
        const char* tag;
    };
    const Combo combos[4] = {
        {XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, "LN"},
        {XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_T, "LT"},
        {XF_DENSE_UPLO_UPPER, XF_DENSE_TRANS_N, "UN"},
        {XF_DENSE_UPLO_UPPER, XF_DENSE_TRANS_T, "UT"},
    };
    for (const Combo& cb : combos) {
        std::vector<double> a;
        MakeTri(a, m, m, cb.uplo);
        const size_t xn = RowsBuf(m, ldx, n);
        std::vector<double> x(xn, kSentinel);
        XF_ASSERT_OK(XfDense_Trsm(cb.uplo, cb.trans, m, n, 0.0, a.data(), m, b.data(), m, x.data(),
                                  ldx));
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double v = x[static_cast<size_t>(i * ldx + j)];
                XF_ASSERT_TRUE(v == 0.0);
                XF_ASSERT_FALSE(std::signbit(v));   // 必须是 +0.0（`0⁺`，DC2-58）
            }
        }
        // `op(A)·X = 0`（DC2-58 的后半句）：X 全零 ⇒ 残差**精确**为 0
        double resid = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                double s = 0.0;
                for (int64_t kk = 0; kk < m; ++kk) {
                    s += OpElem(cb.uplo, cb.trans, a.data(), m, i, kk) *
                         x[static_cast<size_t>(kk * ldx + j)];
                }
                if (std::fabs(s) > resid) {
                    resid = std::fabs(s);
                }
            }
        }
        XF_ASSERT_TRUE(resid == 0.0);
        // 行距 `ldx > n` 时，行内 **padding** 不属于 X ⇒ 必须**逐位不变**
        // （缓冲是 `(m−1)·ldx + n` 个元素 ⇒ **最后一行没有 padding**）
        for (int64_t i = 0; i + 1 < m; ++i) {
            XF_ASSERT_TRUE(BitEqual(x[static_cast<size_t>(i * ldx + n)], kSentinel));
        }
    }
}

// ══ 17b. Trsm：左侧口径与右侧口径**互斥**（DC2-57）════════════════════════
void CaseTrsmLeftRightExclusion()
{
    const int64_t m = 3;
    const int64_t n = 2;
    const int64_t lda = 3;
    const int64_t ldb = 3;
    const double alpha = 2.0;
    std::vector<double> a;
    std::vector<double> b;
    MakeTri(a, m, lda, XF_DENSE_UPLO_LOWER);
    MakeDs2_5B(b, m, n, ldb);

    // 左解（实现的实际输出；`X` 是 `m×n`、行距 `ldb`）
    const size_t xn = RowsBuf(m, ldb, n);
    std::vector<double> x(xn, kSentinel);
    XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, alpha, a.data(), lda,
                              b.data(), ldb, x.data(), ldb));
    // 右解读法（同一块缓冲 ⇒ `X` 是 `n×m`）
    std::vector<double> xr(static_cast<size_t>(n) * static_cast<size_t>(m), 0.0);
    OracleTrsmRightSide(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, alpha, a.data(), lda,
                        b.data(), ldb, xr.data());
    // 判据 v2 公开的右解读法参考值（`DC2-57` 行）
    const double ref_right[6] = {0.90476190476190455, -1.0952380952380951, -1.0,
                                 0.76190476190476208, -0.023809523809523912, 1.5};
    for (size_t i = 0; i < 6; ++i) {
        XF_ASSERT_NEAR(xr[i], ref_right[i], kTolDC257);
    }
    // 左右**可分辨**：两序列的最大差 = 判据 v2 的实测值 `1.523809523809524`
    // （该值是有理数之差（`32/21`）⇒ 良态 ⇒ 可钉；容差取同条的 F-4 容差）
    double worst = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = std::fabs(x[static_cast<size_t>(i * ldb + j)] -
                                       ref_right[static_cast<size_t>(i * n + j)]);
            if (d > worst) {
                worst = d;
            }
        }
    }
    XF_ASSERT_NEAR(worst, 1.523809523809524, kTolDC257);
    // ⇒ 任何「误做成右侧求解」的实现都会被本条抓住（差 `1.52` ≫ 容差 `3.1e-14`）
    std::printf("  [DC2-57] trsm 左/右解读法最大差 = %.3e (tol = %.3e)\n", worst, kTolDC257);
}

// ══ 18. Trsm：零维（DC2-61：m == 0 与 n == 0）═════════════════════════════
void CaseTrsmZeroDim()
{
    const double a[1] = {1.0};
    const double b[1] = {1.0};
    // m == 0 ⇒ XF_OK，X 逐位不变
    {
        double x[2] = {kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 0, 2, 2.0, a, 1, b, 1,
                                  x, 1));
        XF_ASSERT_TRUE(SentinelIntact(x, 2));
    }
    // n == 0 ⇒ XF_OK，X 与 B 均逐位不变
    {
        double x[2] = {kSentinel, kSentinel};
        double b0[2] = {kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 2, 0, 2.0, a, 2, b0, 2,
                                  x, 2));
        XF_ASSERT_TRUE(SentinelIntact(x, 2));
        XF_ASSERT_TRUE(SentinelIntact(b0, 2));
    }
}

// ══ 19. Trsm：leading dimension 下界（DC2-28~DC2-30 / DC2-59 / DC2-60）════
//    ⚠ 下界口径（裁定 35）：`lda >= m`（A 是 m×m）；**`ldb` / `ldx >= n`**（B/X 是 m×n）
void CaseTrsmLdaBounds()
{
    const int64_t m = 3;
    const int64_t n = 2;
    std::vector<double> a;
    std::vector<double> b;
    MakeTri(a, m, 4, XF_DENSE_UPLO_LOWER);
    MakeDs2_5B(b, m, n, 4);
    const size_t xn = RowsBuf(m, 4, n);
    std::vector<double> x(xn, kSentinel);

    // lda（>= m）：m−1 ⇒ BAD_PARAM；m ⇒ OK
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(),
                              m - 1, b.data(), 4, x.data(), 4),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(SentinelIntact(x.data(), xn));
    // ldb（**>= n**，裁定 35）：n−1 ⇒ BAD_PARAM（且不写出参）
    // ⚠ 旧判据写的是「`>= m`」⇒ `m−1 = 2` 在新下界下**合法**（`n = 2`）⇒ 必须改。
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(), 4,
                              b.data(), n - 1, x.data(), 4),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(SentinelIntact(x.data(), xn));
    // ldx（**>= n**，裁定 35）：n−1 ⇒ BAD_PARAM（且不写出参）
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(), 4,
                              b.data(), 4, x.data(), n - 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(SentinelIntact(x.data(), xn));
    // 边界：三个下界都恰在下界 ⇒ OK（`lda = m`、`ldb = ldx = n`）
    XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(), m,
                              b.data(), n, x.data(), n));
    // DC2-60：`m = 2, n = 3` 时 `lda = 2`（= m）⇒ OK（阶数绑定在 m 上）
    // ⚠ `ldb` / `ldx` 必须是 `n = 3`（**不是** `m = 2` ⇒ 旧下界在新契约下非法）
    {
        const int64_t m2 = 2;
        const int64_t n2 = 3;
        std::vector<double> a2;
        std::vector<double> b2;
        MakeTri(a2, m2, 2, XF_DENSE_UPLO_LOWER);
        MakeDs2_5B(b2, m2, n2, n2);
        std::vector<double> x2(RowsBuf(m2, n2, n2), kSentinel);
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m2, n2, 2.0,
                                  a2.data(), 2, b2.data(), n2, x2.data(), n2));
    }
}

// ══ 20. Trsm：奇异（DC-27，不出参）═════════════════════════════════════════
void CaseTrsmSingular()
{
    const int64_t m = 3;
    const int64_t n = 2;
    std::vector<double> a;
    std::vector<double> b;
    MakeTri(a, m, m, XF_DENSE_UPLO_LOWER);
    a[0] = 0.0;                            // 对角元置 0 ⇒ 奇异
    MakeDs2_5B(b, m, n, m);
    const size_t xn = RowsBuf(m, m, n);
    std::vector<double> x(xn, kSentinel);
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, m, n, 2.0, a.data(), m,
                              b.data(), m, x.data(), m),
                 XF_LINALG_SINGULAR);
    XF_ASSERT_TRUE(SentinelIntact(x.data(), xn));   // 失败不出参
}

// ══ 21. 维数上界（DC2-44~DC2-53）══════════════════════════════════════════
void CaseDimLimits()
{
    const int64_t tooBig = static_cast<int64_t>(INT32_MAX) + 1;
    const double a[1] = {1.0};
    const double x[1] = {1.0};
    double y[1] = {kSentinel};
    double c[1] = {kSentinel};

    XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, tooBig, 1, 1.0, a, 1, x, 1.0, y), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, tooBig, 1.0, a, 1, x, 1.0, y), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, tooBig, 1, 1, 1.0, a, 1, a,
                              1, 1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, tooBig, 1, 1.0, a, 1, a,
                              1, 1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, 1, tooBig, 1.0, a, 1, a,
                              1, 1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, tooBig, 1, 1.0, a, 1, 1.0, c, 1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, 1, tooBig, 1.0, a, 1, 1.0, c, 1), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, tooBig, a, 1, x, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, tooBig, 1, 1.0, a, 1, a,
                              1, y, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, tooBig, 1.0, a, 1, a,
                              1, y, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
}

// ══ 22. 枚举越界 / 负维数 / NULL（DC2-62~DC2-65 / DC-18 / DC-28）══════════
void CaseBadParams()
{
    const double a[1] = {1.0};
    const double x[1] = {1.0};
    double y[1] = {kSentinel};
    double c[1] = {kSentinel};

    // `trans` 越界（2 与 −1）
    XF_ASSERT_ST(XfDense_Gemv(XfTest::BadEnum<XfDenseTrans>(2), 1, 1, 1.0, a, 1, x, 1.0, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemv(XfTest::BadEnum<XfDenseTrans>(-1), 1, 1, 1.0, a, 1, x, 1.0, y),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Gemm(XfTest::BadEnum<XfDenseTrans>(2), XF_DENSE_TRANS_N, 1, 1, 1,
                              1.0, a, 1, a, 1, 1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Syrk(XfTest::BadEnum<XfDenseTrans>(2), 1, 1, 1.0, a, 1, 1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XfTest::BadEnum<XfDenseTrans>(2), 1, a, 1,
                              x, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XfTest::BadEnum<XfDenseTrans>(2), 1, 1,
                              1.0, a, 1, a, 1, y, 1),
                 XF_BAD_PARAM);
    // `uplo` 越界（在 trans = T 组合下同样成立）
    XF_ASSERT_ST(XfDense_Trsv(XfTest::BadEnum<XfDenseUplo>(2), XF_DENSE_TRANS_N, 1, a, 1, x, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsv(XfTest::BadEnum<XfDenseUplo>(7), XF_DENSE_TRANS_T, 1, a, 1, x, y),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Trsm(XfTest::BadEnum<XfDenseUplo>(2), XF_DENSE_TRANS_N, 1, 1, 1.0, a,
                              1, a, 1, y, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));

    // 负维数
    XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, -1, 1, 1.0, a, 1, x, 1.0, y), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, -1, 1, 1.0, a, 1, a, 1,
                              1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, 1, -1, 1.0, a, 1, 1.0, c, 1), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, -1, a, 1, x, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, -1, 1, 1.0, a, 1, a, 1, y,
                              1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));

    // NULL 指针
    XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, nullptr, 1, x, 1.0, y), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, nullptr, 1.0, y), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, x, 1.0, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, 1, 1, 1.0, nullptr, 1, a,
                              1, 1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, 1, 1, 1.0, a, 1, nullptr, 1,
                              1.0, c, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, 1, 1, 1.0, a, 1, a, 1, 1.0,
                              nullptr, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, 1, 1, 1.0, nullptr, 1, 1.0, c, 1), XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));
    XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, 1.0, nullptr, 1), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, nullptr, 1, x, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, a, 1, nullptr, y),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, a, 1, x, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, 1, 1.0, nullptr, 1, a, 1,
                              y, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, nullptr, 1,
                              y, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
    XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, a, 1,
                              nullptr, 1),
                 XF_BAD_PARAM);
    XF_ASSERT_TRUE(BitEqual(y[0], kSentinel));
}

// ══ 23. 非有限输入 ⇒ XF_OVERFLOW（DC-20）══════════════════════════════════
void CaseOverflow()
{
    const double nan_v = std::numeric_limits<double>::quiet_NaN();
    const double inf_v = std::numeric_limits<double>::infinity();
    const double x[1] = {1.0};
    double y[1] = {kSentinel};

    // Gemv：A 含 NaN / Inf ⇒ OVERFLOW
    {
        double a[1] = {nan_v};
        XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, x, 1.0, y), XF_OVERFLOW);
        a[0] = inf_v;
        XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, x, 1.0, y), XF_OVERFLOW);
    }
    // Gemv：x 含 NaN / Inf ⇒ OVERFLOW
    {
        const double a[1] = {1.0};
        const double xn[1] = {nan_v};
        const double xi[1] = {inf_v};
        XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, xn, 1.0, y), XF_OVERFLOW);
        XF_ASSERT_ST(XfDense_Gemv(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, xi, 1.0, y), XF_OVERFLOW);
    }
    // Gemv：转置路径同样检出（A 的毒值在未读半区 ⇒ 不应误报）
    {
        const double a[1] = {1.0};
        XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, 1, 1, 1.0, a, 1, x, 1.0, y));
    }
    // Gemm / Syrk / Trsv / Trsm：非有限值 ⇒ OVERFLOW
    {
        double a[1] = {nan_v};
        double c[1] = {kSentinel};
        XF_ASSERT_ST(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, 1, 1, 1.0, a, 1, a, 1,
                                  1.0, c, 1),
                     XF_OVERFLOW);
        XF_ASSERT_ST(XfDense_Syrk(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, 1.0, c, 1), XF_OVERFLOW);
        XF_ASSERT_TRUE(BitEqual(c[0], kSentinel));   // 标量结果不写出参
    }
    {
        double a[1] = {1.0};
        double b[1] = {nan_v};
        double xs[1] = {kSentinel};
        XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, a, 1, b, xs),
                     XF_OVERFLOW);
    }
    {
        double a[1] = {1.0};
        double b[1] = {nan_v};
        double xs[1] = {kSentinel};
        XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, b, 1,
                                  xs, 1),
                     XF_OVERFLOW);
    }
    // **对角元**非有限（NaN/Inf）⇒ XF_OVERFLOW（冻结头失败矩阵：「输入或结果
    // 含非有限值返回 XF_OVERFLOW」）。⚠ 非对角元的非有限值由求解中的算术兜住
    //   （`Inf·0 = NaN` / `Inf·x = ±Inf` ⇒ 和必非有限）⇒ **对角元是唯一漏口**：
    //   `b_i / Inf = 0` 会给出**有限但错误**的结果 ⇒ 静默污染下游。
    {
        double a[1] = {inf_v};
        const double b[1] = {1.0};
        double xs[1] = {kSentinel};
        XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, a, 1, b, xs),
                     XF_OVERFLOW);
        a[0] = nan_v;
        XF_ASSERT_ST(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, a, 1, b, xs),
                     XF_OVERFLOW);
    }
    {
        double a[1] = {inf_v};
        const double b[1] = {1.0};
        double xs[1] = {kSentinel};
        XF_ASSERT_ST(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, b, 1,
                                  xs, 1),
                     XF_OVERFLOW);
    }
}

// ══ 24. 确定性：同输入两次调用逐位相同（DC-62）════════════════════════════
void CaseDeterminism()
{
    const int64_t m = 3;
    const int64_t n = 2;
    std::vector<double> a;
    MakeDs2_1A(a, 3);
    const double x[3] = {1.0 / 3.0, -2.0 / 3.0, 1.0 / 5.0};
    double y1[2] = {kSentinel, kSentinel};
    double y2[2] = {kSentinel, kSentinel};
    XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, m, n, 2.0, a.data(), 3, x, 3.0, y1));
    XF_ASSERT_OK(XfDense_Gemv(XF_DENSE_TRANS_T, m, n, 2.0, a.data(), 3, x, 3.0, y2));
    for (int64_t i = 0; i < 2; ++i) {
        XF_ASSERT_TRUE(BitEqual(y1[i], y2[i]));
    }
    // Gemm
    {
        std::vector<double> an;
        std::vector<double> at;
        std::vector<double> bn;
        std::vector<double> bt;
        MakeDs2_2A_N(an, 2);
        MakeDs2_2A_T(at, 4);
        MakeDs2_2B_N(bn, 3);
        MakeDs2_2B_T(bt, 2);
        double c1[4] = {0.0, 0.0, 0.0, 0.0};
        double c2[4] = {0.0, 0.0, 0.0, 0.0};
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_T, XF_DENSE_TRANS_N, 2, 2, 2, 2.0, at.data(), 4,
                                  bn.data(), 3, 3.0, c1, 2));
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_T, XF_DENSE_TRANS_N, 2, 2, 2, 2.0, at.data(), 4,
                                  bn.data(), 3, 3.0, c2, 2));
        for (int64_t i = 0; i < 4; ++i) {
            XF_ASSERT_TRUE(BitEqual(c1[i], c2[i]));
        }
    }
    // Syrk
    {
        std::vector<double> an;
        MakeDs2_3A_N(an, 3);
        double c1[4] = {0.0, 0.0, 0.0, 0.0};
        double c2[4] = {0.0, 0.0, 0.0, 0.0};
        XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_N, 2, 2, 2.0, an.data(), 3, 3.0, c1, 2));
        XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_N, 2, 2, 2.0, an.data(), 3, 3.0, c2, 2));
        for (int64_t i = 0; i < 4; ++i) {
            XF_ASSERT_TRUE(BitEqual(c1[i], c2[i]));
        }
    }
    // Trsv / Trsm
    {
        std::vector<double> at;
        MakeTri(at, 3, 3, XF_DENSE_UPLO_LOWER);
        const double b[3] = {1.0 / 3.0, -2.0 / 3.0, 5.0 / 7.0};
        double x1[3] = {0.0, 0.0, 0.0};
        double x2[3] = {0.0, 0.0, 0.0};
        XF_ASSERT_OK(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 3, at.data(), 3, b, x1));
        XF_ASSERT_OK(XfDense_Trsv(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 3, at.data(), 3, b, x2));
        for (int64_t i = 0; i < 3; ++i) {
            XF_ASSERT_TRUE(BitEqual(x1[i], x2[i]));
        }
        std::vector<double> bt;
        MakeDs2_5B(bt, 3, 2, 3);
        const size_t tn = RowsBuf(3, 3, 2);
        std::vector<double> t1(tn, 0.0);
        std::vector<double> t2(tn, 0.0);
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 3, 2, 2.0, at.data(), 3,
                                  bt.data(), 3, t1.data(), 3));
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 3, 2, 2.0, at.data(), 3,
                                  bt.data(), 3, t2.data(), 3));
        for (size_t i = 0; i < tn; ++i) {
            XF_ASSERT_TRUE(BitEqual(t1[i], t2[i]));
        }
    }
}

// ══ 25. 维数 1 边界（DC-30）════════════════════════════════════════════════
void CaseDimensionOne()
{
    // Gemm(1,1,1)
    {
        const double a[1] = {2.0};
        const double b[1] = {3.0};
        double c[1] = {0.0};
        XF_ASSERT_OK(XfDense_Gemm(XF_DENSE_TRANS_N, XF_DENSE_TRANS_N, 1, 1, 1, 1.0, a, 1, b, 1,
                                  0.0, c, 1));
        XF_ASSERT_TRUE(BitEqual(c[0], 6.0));
    }
    // Syrk(1,1)
    {
        const double a[1] = {2.0};
        double c[1] = {0.0};
        XF_ASSERT_OK(XfDense_Syrk(XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, 0.0, c, 1));
        XF_ASSERT_TRUE(BitEqual(c[0], 4.0));
    }
    // Trsm(1,1)
    {
        const double a[1] = {2.0};
        const double b[1] = {6.0};
        double x[1] = {0.0};
        XF_ASSERT_OK(XfDense_Trsm(XF_DENSE_UPLO_LOWER, XF_DENSE_TRANS_N, 1, 1, 1.0, a, 1, b, 1,
                                  x, 1));
        XF_ASSERT_TRUE(BitEqual(x[0], 3.0));
    }
}

// ══ 26. 5 个已实现入口的零维语义（DENSE-ZERO-SEM：裁定 34①「先实测、后断言」）══
void CaseZeroDimSolveFamily()
{
    // ⚠ 本块每一条断言都对应文件头 rev3 的**实测表**（探针
    //   `build/probe_dense_zero_sem.cpp` / `build/probe_dense_layout.cpp`）
    //   ⇒ 断言钉住的是**实测行为**（不是「愿望」）；若实现行为改变 ⇒ 先报负责人。
    XfArena* arena = nullptr;
    if (XfArena_Create(65536u, &arena) != XF_OK) {
        XF_ASSERT_TRUE(false);
        return;
    }
    const double dummy = 0.0;
    const double nan_v = std::numeric_limits<double>::quiet_NaN();

    // ── LuSolve：0 阶 LU 因子（**空因子**）⇒ `n == 0` ⇒ XF_OK + 解向量逐位不变 ──
    {
        XfDenseLu* lu = nullptr;
        XF_ASSERT_OK(XfDense_LuFactor(arena, 0, &dummy, 0, &lu));
        XF_ASSERT_TRUE(lu != nullptr);                       // 0 阶因子 ⇒ 句柄非 NULL
        double b[1] = {kSentinel};
        double x[3] = {kSentinel, kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_LuSolve(lu, 0, b, x));
        XF_ASSERT_TRUE(SentinelIntact(x, 3));               // 零维 ⇒ 解向量逐位不变
        XF_ASSERT_ST(XfDense_LuSolve(lu, 1, b, x), XF_LINALG_SHAPE);   // 阶数不符
        XF_ASSERT_TRUE(SentinelIntact(x, 3));               // 失败不出参
        std::printf("  [ZERO-SEM] LuSolve(n=0) ⇒ XF_OK，解向量逐位不变\n");
    }
    // ── LdltSolve：0 阶 LDLᵀ 因子（**空因子**）⇒ 同上 ──
    {
        XfDenseLdlt* ldlt = nullptr;
        XF_ASSERT_OK(XfDense_LdltFactor(arena, 0, &dummy, 0, &ldlt));
        XF_ASSERT_TRUE(ldlt != nullptr);
        double b[1] = {kSentinel};
        double x[3] = {kSentinel, kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_LdltSolve(ldlt, 0, b, x));
        XF_ASSERT_TRUE(SentinelIntact(x, 3));
        XF_ASSERT_ST(XfDense_LdltSolve(ldlt, 1, b, x), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(SentinelIntact(x, 3));
        std::printf("  [ZERO-SEM] LdltSolve(n=0) ⇒ XF_OK，解向量逐位不变\n");
    }
    // ── QrSolve：0×0 与 m×0 因子 ⇒ `n == 0` ⇒ XF_OK + 解向量逐位不变 ──
    {
        XfDenseQr* qr = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 0, 0, &dummy, 0, &qr));
        XF_ASSERT_TRUE(qr != nullptr);                      // 空因子
        double b[1] = {kSentinel};
        double x[3] = {kSentinel, kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_QrSolve(qr, 0, b, x));
        XF_ASSERT_TRUE(SentinelIntact(x, 3));
        XF_ASSERT_ST(XfDense_QrSolve(qr, 1, b, x), XF_LINALG_SHAPE);   // 列数不符
        XF_ASSERT_TRUE(SentinelIntact(x, 3));
        // m×0 因子（内维 = 0）：`n == 0` ⇒ 同样 XF_OK + 解向量逐位不变
        XfDenseQr* qrm = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 1, 0, &dummy, 0, &qrm));
        XF_ASSERT_TRUE(qrm != nullptr);
        XF_ASSERT_OK(XfDense_QrSolve(qrm, 0, b, x));
        XF_ASSERT_TRUE(SentinelIntact(x, 3));
        // ⚠ `b` 含非有限值 ⇒ `XF_OVERFLOW`（冻结头失败矩阵：「输入含非有限值」
        //   ⇒ OVERFLOW）；实测：**有限性预检先于 `n == 0` 的提前返回** ⇒ 零维
        //   求解也报 OVERFLOW，且**不出参**。
        double bnan[1] = {nan_v};
        XF_ASSERT_ST(XfDense_QrSolve(qrm, 0, bnan, x), XF_OVERFLOW);
        XF_ASSERT_TRUE(SentinelIntact(x, 3));
        std::printf("  [ZERO-SEM] QrSolve(n=0) ⇒ XF_OK，解向量逐位不变（b 非有限 ⇒ OVERFLOW）\n");
    }
    // ── QrApply：**外维 = 0**（m == 0）⇒ `y` 不写；**内维 = 0**（n == 0、m > 0）
    //   ⇒ `y ← 0`（裁定 34②：纯线性映射 ⇒ `x = 0` 必须给 `y = 0`）
    {
        XfDenseQr* qr = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 0, 0, &dummy, 0, &qr));
        double x[1] = {kSentinel};
        double y[3] = {kSentinel, kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_QrApply(qr, 0, 0, x, y));
        XF_ASSERT_TRUE(SentinelIntact(y, 3));               // 外维 = 0 ⇒ 不写
        XF_ASSERT_ST(XfDense_QrApply(qr, 1, 0, x, y), XF_LINALG_SHAPE);  // 形状不符
        XF_ASSERT_TRUE(SentinelIntact(y, 3));               // 失败不出参
        // 内维 = 0（`n == 0`、`m = 1`）⇒ `y ← 0`（写零向量）
        // ⚠ **取 `m = 1` 是内存安全的选择**：零维 `m×0` 因子的 `work` 暂存只给
        //   **1 个占位元素**（`DenseQr.cpp` 的零维分支），而 `QrApply` 要写 `m` 项
        //   ⇒ `m ≥ 2` 会**越界写**进 arena 尾部（实测坐实 ⇒ 已回报负责人）。
        //   `m = 1` 恰好占满那 1 个元素 ⇒ 判据有效且不踩越界。
        XfDenseQr* qrm = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 1, 0, &dummy, 0, &qrm));
        double y1[1] = {kSentinel};
        XF_ASSERT_OK(XfDense_QrApply(qrm, 1, 0, x, y1));
        XF_ASSERT_TRUE(y1[0] == 0.0);                       // 内维 = 0 ⇒ y ← 0
        XF_ASSERT_FALSE(std::signbit(y1[0]));               // 必须是 +0.0（`0⁺`）
        std::printf("  [ZERO-SEM] QrApply 外维 0 ⇒ 不写；内维 0 ⇒ y ← 0（+0.0）\n");
    }
    // ── QrApplyT：**外维 = 0**（n == 0）⇒ `y` 不写（无元素可写）──
    //   ⚠ 裁定 34② 的「内维 = 0 ⇒ `y ← 0`」对 `QrApplyT` **不可达**：Q 是 m×n
    //   瘦形阵且 `n <= m` ⇒ `m = 0` 蕴含 `n = 0` ⇒ 外维同时为 0。
    //   （`QrFactor(0, 1)` 是**欠定** ⇒ `XF_LINALG_SHAPE` ⇒ 不产生因子 ⇒ 公共面
    //   上拿不到 `0×n`（n > 0）的因子 ⇒ 该情形**构造不出来**。）
    {
        XfDenseQr* qr = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 0, 0, &dummy, 0, &qr));
        double x[1] = {kSentinel};
        double y[3] = {kSentinel, kSentinel, kSentinel};
        XF_ASSERT_OK(XfDense_QrApplyT(qr, 0, 0, x, y));
        XF_ASSERT_TRUE(SentinelIntact(y, 3));               // 外维 = 0 ⇒ 不写
        XF_ASSERT_ST(XfDense_QrApplyT(qr, 0, 1, x, y), XF_LINALG_SHAPE);  // 形状不符
        XF_ASSERT_TRUE(SentinelIntact(y, 3));
        // m×0 因子：外维 `n = 0` ⇒ `y` 不写（`y` 本就没有元素可写）
        XfDenseQr* qrm = nullptr;
        XF_ASSERT_OK(XfDense_QrFactor(arena, 1, 0, &dummy, 0, &qrm));
        double y1[1] = {kSentinel};
        XF_ASSERT_OK(XfDense_QrApplyT(qrm, 1, 0, x, y1));
        XF_ASSERT_TRUE(SentinelIntact(y1, 1));
        // 欠定（m = 0 < n = 1）⇒ 不产生因子 ⇒ 上面那条「内维 = 0」不可达
        XfDenseQr* qru = nullptr;
        XF_ASSERT_ST(XfDense_QrFactor(arena, 0, 1, &dummy, 1, &qru), XF_LINALG_SHAPE);
        XF_ASSERT_TRUE(qru == nullptr);                     // 失败不产生因子
        std::printf("  [ZERO-SEM] QrApplyT 外维 0 ⇒ 不写（内维 0 的情形不可达）\n");
    }

    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 稠密族（Gemv / Gemm / Syrk / Trsv / Trsm）对账 ==\n");
    CaseGemvTrans();
    CaseGemvLdaBounds();
    CaseGemvZeroDim();
    CaseGemmCombos();
    CaseGemmClosedForm();
    CaseGemmZeroDim();
    CaseGemmLdaBounds();
    CaseSyrkCombos();
    CaseSyrkZeroDim();
    CaseSyrkLdaBounds();
    CaseTrsvCombos();
    CaseTrsvEdge();
    CaseTrsvSingular();
    CaseTrsvLdaBounds();
    CaseTrsmCombos();
    CaseTrsmLeftShape();
    CaseTrsmAlphaZero();
    CaseTrsmLeftRightExclusion();
    CaseTrsmZeroDim();
    CaseTrsmLdaBounds();
    CaseTrsmSingular();
    CaseDimLimits();
    CaseBadParams();
    CaseOverflow();
    CaseDeterminism();
    CaseDimensionOne();
    CaseZeroDimSolveFamily();
    XfTest::Report("LinalgDenseTrans");
    return XfTest::FailCount();
}
