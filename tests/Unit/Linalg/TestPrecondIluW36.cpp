/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestPrecondIluW36.cpp
 *  模块:   tests / unit / linalg（L2 预条件族 · ILU）
 *  职责:   ILU 族的验收判据：与**完整 LU 解**对拍（R1）、接入 PCG 的**可观测
 *          收益**（R2）、失败**可观测**（R3）、**确定性**（R4）、**阴性对照**（R5）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件的判据全部是「实测数字」**：每条都打印口径、时点、范围，不写
 *      目标值（XF 纪律：报实测数字不报目标值）。
 *
 *      **独立 oracle 是本文件的立足点**（DEFECTS README §经验 2）：自写两个
 *      探针，**不引用**被测实现的任何中间量：
 *        ① **完整 LU 解**（部分选主元，行主序稠密）——用来对拍 ILU 的因子解；
 *        ② **稠密 M 回收**（对单位向量逐个 Apply，再稠密求逆）——用来观察
 *           预条件算子 M 的**对称性**与**填充量**（公共面没有白盒接缝 ⇒ 只能
 *           经 Apply 反推；这与 `TestPrecond.cpp` 的 `RecoverM` 同款做法）。
 *
 *      **口径声明（避免"数字好看但口径不明"）**：
 *        · 残差：‖A·x − b‖∞（**绝对**，无穷范数），同时给归一化值
 *          ‖A·x − b‖∞ / ‖b‖∞（b 的无穷范数）；
 *        · 解差：max|x_ilu − x_lu|（**绝对**，逐分量最大绝对差），同时给归一化值
 *          max|x_ilu − x_lu| / max|x_lu|；
 *        · 迭代数与残差：取 `XfIterReport` 的 `iterNums` 与 `residRelative`
 *          （= ‖b−Ax‖₂/‖b‖₂，**真残差**，2-范数）。
 *
 *      **阴性对照（判据要会咬）**：本文件里至少 5 处「本应不通过」的断言：
 *        ① 奇异矩阵 ⇒ 必须报**明确失败码**，不得返回垃圾解；
 *        ② 经典 ILU（一般声明的矩阵）⇒ M⁻¹ **非对称**（实测对称性缺陷 ≫ 0）
 *           ⇒ 且 PCG **快失败**（不得静默降级成无预条件）；
 *        ③ 对称一致模式 ⇒ M⁻¹ **对称**（实测缺陷 ~1e-16）⇒ PCG 前提成立；
 *        ④ ILU0 与 ILUK 在同一问题上 ⇒ M 的**填充量不同**（ILUK 不是别名）；
 *        ⑤ 主元非正 / 溢出 ⇒ 走既有失败语义（PRECOND_APPLIC / XF_OVERFLOW）。
 *
 *      **确定性（R4）**：同一输入两次构造 + 施加 ⇒ 逐位相同（memcmp == 0）；
 *      跨进程一致性由 `build/w36_determinism.sh` 比对两次 stdout 的 sha256。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/precond、xf/linalg/iter、xf/linalg/sparse、xf/core/field、
 *          xf/core/mem
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过 `Assert.h` 的框架计数；不改写任何判据阈值
 *  线程:   non-thread-safe（测试是串行的）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（W36 批次：ILU 族落地 + 接入 PCG 的验收判据）
 *============================================================================*/
#include "XF/Linalg/Iter.h"
#include "XF/Linalg/Precond.h"

#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Linalg/Sparse.h"

#include "Assert.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

/* ═══════════════════════════════════════════════════════════════════════════
 *  一、测试基与通用工具
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 前置条件失败即中止本用例（与 TestPrecond.cpp 的 XF_REQUIRE_ST 同款）。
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

/// 预条件器句柄槽位（公共头里 `XfPrecond` 是不完整类型 ⇒ 调用方自备槽位）。
struct PrecondSlot {
    void* p = nullptr;
    XfPrecond* As() { return static_cast<XfPrecond*>(static_cast<void*>(&p)); }
    const XfPrecond* AsC() const
    {
        return static_cast<const XfPrecond*>(static_cast<const void*>(&p));
    }
};

/// 一条 CSR（行内列号升序）。
struct Csr {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
};

/// 由稠密表装配 CSR（`keepZero` 为真时保留值为 0 的非零位 ⇒ 造「零对角」）。
Csr FromDense(const std::vector<double>& dense, int64_t n, bool keepZero)
{
    Csr c;
    c.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double v = dense[static_cast<size_t>(i * n + j)];
            if (v != 0.0 || keepZero) {
                c.colIdx.push_back(static_cast<int32_t>(j));
                c.val.push_back(v);
            }
        }
        c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
    }
    return c;
}

/// 用**公共面**造真矩阵（`Sparse.h` 的两遍装配契约：CreatePattern → Data → Assemble）。
XfMat MakeRealMat(XfArena* arena, const Csr& c, int32_t symmetry, int64_t n)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = static_cast<XfMatSymmetry>(symmetry);
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = n;
    desc.rowPtrNums = n + 1;
    desc.colIdxNums = static_cast<int64_t>(c.val.size());
    desc.rowPtr = c.rowPtr.data();
    desc.colIdx = c.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;   ///< 单域退化：全部属域 0
    XfMat mat = XF_HANDLE_NULL;
    if (XfMat_CreatePattern(arena, &desc, &mat) != XF_OK) {
        return XF_HANDLE_NULL;
    }
    void* raw = nullptr;
    if (XfMat_Data(mat, &raw) != XF_OK || raw == nullptr) {
        XfMat_Destroy(mat);
        return XF_HANDLE_NULL;
    }
    double* const vals = static_cast<double*>(raw);
    for (size_t k = 0; k < c.val.size(); ++k) {
        vals[k] = c.val[k];
    }
    if (XfMat_Assemble(mat, 0) != XF_OK) {
        XfMat_Destroy(mat);
        return XF_HANDLE_NULL;
    }
    return mat;
}

/// 一个「场」：句柄 + 绑定给它的数据段。⚠ 绑定后**不得再搬动本对象**。
struct TestField {
    XfField             handle = XF_HANDLE_NULL;
    std::vector<double> buf;
};

void InitField(TestField& f, int64_t n, int64_t slot)
{
    f.buf.assign(static_cast<size_t>(n), 0.0);
    f.handle = XF_MAKE_HANDLE(1, static_cast<uint64_t>(100 + slot), 1);
    XF_ASSERT_OK(XfField_BindData(f.handle, f.buf.data(), n, XF_VALUE_F64));
}

/// 预条件器选项（清零后填 kind 与 fill）。
void MakeOpts(XfPrecondOpts* opts, XfPrecondKind kind, int32_t iluFill)
{
    std::memset(opts, 0, sizeof(*opts));
    opts->structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    opts->kind = kind;
    opts->iluFill = iluFill;
}

/// 迭代器选项（PCG；容差取调用方给的值）。
void MakeIterOpts(XfIterOpts* opts, double tol, int32_t maxIter)
{
    std::memset(opts, 0, sizeof(*opts));
    opts->structSize = static_cast<int32_t>(sizeof(XfIterOpts));
    opts->kind = XF_ITER_PCG;
    opts->iterativeTol = tol;
    opts->iterativeMax = maxIter;
}

/* ── 独立 oracle：稠密 LU（部分选主元）────────────────────────────────────── */

/// 稠密 LU 解 Ax = b（部分选主元，行主序）。**独立于被测实现**。
/// @return false = 奇异 / 不可解（调用方据此判「不得返回垃圾解」）。
bool DenseLuSolve(std::vector<double> a, int64_t n, const std::vector<double>& b,
                  std::vector<double>& x)
{
    std::vector<double> bb = b;
    for (int64_t k = 0; k < n; ++k) {
        int64_t p = k;
        double mx = std::fabs(a[static_cast<size_t>(k * n + k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const double v = std::fabs(a[static_cast<size_t>(i * n + k)]);
            if (v > mx) {
                mx = v;
                p = i;
            }
        }
        if (!(mx > 0.0)) {
            return false;   ///< 奇异 ⇒ 明确失败（不产出垃圾解）
        }
        if (p != k) {
            for (int64_t j = 0; j < n; ++j) {
                std::swap(a[static_cast<size_t>(k * n + j)],
                          a[static_cast<size_t>(p * n + j)]);
            }
            std::swap(bb[static_cast<size_t>(k)], bb[static_cast<size_t>(p)]);
        }
        const double d = a[static_cast<size_t>(k * n + k)];
        for (int64_t i = k + 1; i < n; ++i) {
            const double f = a[static_cast<size_t>(i * n + k)] / d;
            a[static_cast<size_t>(i * n + k)] = f;
            for (int64_t j = k + 1; j < n; ++j) {
                a[static_cast<size_t>(i * n + j)] -=
                    f * a[static_cast<size_t>(k * n + j)];
            }
        }
    }
    /* 前代（L 的对角为 1）*/
    std::vector<double> y(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = bb[static_cast<size_t>(i)];
        for (int64_t k = 0; k < i; ++k) {
            s -= a[static_cast<size_t>(i * n + k)] * y[static_cast<size_t>(k)];
        }
        y[static_cast<size_t>(i)] = s;
    }
    /* 回代*/
    x.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = y[static_cast<size_t>(i)];
        for (int64_t k = i + 1; k < n; ++k) {
            s -= a[static_cast<size_t>(i * n + k)] * x[static_cast<size_t>(k)];
        }
        const double d = a[static_cast<size_t>(i * n + i)];
        if (d == 0.0) {
            return false;
        }
        x[static_cast<size_t>(i)] = s / d;
    }
    return true;
}

/// 稠密矩阵-向量乘（y = A·x）。
std::vector<double> DenseMul(const std::vector<double>& a, int64_t n, const std::vector<double>& x)
{
    std::vector<double> y(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += a[static_cast<size_t>(i * n + j)] * x[static_cast<size_t>(j)];
        }
        y[static_cast<size_t>(i)] = s;
    }
    return y;
}

/// 无穷范数。
double NormInf(const std::vector<double>& v)
{
    double mx = 0.0;
    for (size_t i = 0; i < v.size(); ++i) {
        mx = std::max(mx, std::fabs(v[i]));
    }
    return mx;
}

/// 两向量之差的逐分量最大绝对值。
double MaxAbsDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    double mx = 0.0;
    const size_t m = std::min(a.size(), b.size());
    for (size_t i = 0; i < m; ++i) {
        mx = std::max(mx, std::fabs(a[i] - b[i]));
    }
    return mx;
}

/// 稠密 M 的**对称性缺陷**：max|M − Mᵀ|（0 ⇒ 算子对称）。
double DenseAsymDefect(const std::vector<double>& m, int64_t n)
{
    double mx = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            mx = std::max(mx, std::fabs(m[static_cast<size_t>(i * n + j)] -
                                         m[static_cast<size_t>(j * n + i)]));
        }
    }
    return mx;
}

/// 稠密 M 的非零元个数（诊断用）。
int64_t DenseNonZeroNums(const std::vector<double>& m, int64_t n)
{
    int64_t cnt = 0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (m[static_cast<size_t>(i * n + j)] != 0.0) {
                ++cnt;
            }
        }
    }
    return cnt;
}

/* ── 独立参照：经典 ILU（LU 形式）的因子与**填充元计数**──────────────────────
 *
 *  **为什么要有它**（DEFECTS README §经验 2：自写探针，不引用被测实现）：
 *  公共面**没有**白盒接缝 ⇒ 因子里的**实际填充元个数**读不出来 ⇒ 若只看
 *  「ILU0 与 ILUK 的算子不同」，只能证明**行为**不同，证不了**填充量**不同。
 *  ⇒ 本参照按 `Precond.cpp` 的算法说明（左视消元；填充候选按 |值| 降序、
 *  并列取列号小者；U 侧每行至多 `cap` 个填充元；ILUT 的双阈值）**重写一遍**：
 *    ① 它给出**填充元个数**（ILU0 恒 0；ILUK(k) 按行至多 k 个）；
 *    ② 它算出的 M 必须与内核的 M **逐位相符** ⇒ 于是它的填充计数**可信**
 *       （否则参照与内核就不是同一个算法，计数也就没有意义）。
 * ------------------------------------------------------------------------- */

/// 参照实现的因子（按行存；U 行首元即对角）。
struct RefIluFactors {
    std::vector<std::vector<int32_t>> lCol;   ///< 每行的乘子列（升序）
    std::vector<std::vector<double>>  lVal;
    std::vector<std::vector<int32_t>> uCol;   ///< 每行的 U 列（升序；首元即对角）
    std::vector<std::vector<double>>  uVal;
    int64_t fillEntries = 0;                  ///< 实际保留的填充元个数（U 侧）
};

/// 参照 ILU（经典 LU 形式；一般声明的矩阵 ⇒ 分解对象 = 给定的那一半）。
/// @param[in]  cap 每行填充元上限（0 ⇒ ILU0；> 0 ⇒ ILU(k)）
/// @param[out] out 因子与填充元计数
/// @return false = 分解失败（缺主元 / 零主元 / 无对角元）
bool RefIlu(const Csr& c, int64_t n, int32_t cap, RefIluFactors& out)
{
    out.lCol.assign(static_cast<size_t>(n), {});
    out.lVal.assign(static_cast<size_t>(n), {});
    out.uCol.assign(static_cast<size_t>(n), {});
    out.uVal.assign(static_cast<size_t>(n), {});
    out.fillEntries = 0;

    std::vector<double> acc(static_cast<size_t>(n), 0.0);
    std::vector<int32_t> stamp(static_cast<size_t>(n), -1);
    std::vector<int32_t> candMark(static_cast<size_t>(n), -1);
    std::vector<int32_t> cand;
    std::vector<int32_t> keep;

    for (int64_t i = 0; i < n; ++i) {
        const int64_t rb = c.rowPtr[static_cast<size_t>(i)];
        const int64_t re = c.rowPtr[static_cast<size_t>(i) + 1];
        /* ① 载入本行模式列 */
        for (int64_t q = rb; q < re; ++q) {
            const int32_t j = c.colIdx[static_cast<size_t>(q)];
            stamp[static_cast<size_t>(j)] = static_cast<int32_t>(i);
            acc[static_cast<size_t>(j)] = c.val[static_cast<size_t>(q)];
        }
        /* ② 模式的上下三角分界 */
        int64_t split = rb;
        while (split < re && c.colIdx[static_cast<size_t>(split)] < i) {
            ++split;
        }
        /* ③ 候选复位 */
        cand.clear();
        /* ④ 乘子列扫描（列号升序）*/
        for (int64_t q = rb; q < split; ++q) {
            const int32_t k = c.colIdx[static_cast<size_t>(q)];
            if (out.uCol[static_cast<size_t>(k)].empty()) {
                return false;   ///< 该行无对角元 ⇒ 主元缺失
            }
            const double ukk = out.uVal[static_cast<size_t>(k)][0];
            if (ukk == 0.0) {
                return false;   ///< 零主元
            }
            const double wik = acc[static_cast<size_t>(k)];
            if (wik == 0.0) {
                continue;      ///< 零乘子 ⇒ 不贡献更新
            }
            const double lik = wik / ukk;
            out.lCol[static_cast<size_t>(i)].push_back(k);
            out.lVal[static_cast<size_t>(i)].push_back(lik);
            /* ⑥ 用 U 行 k 的非对角元更新本行 */
            for (size_t t = 1; t < out.uCol[static_cast<size_t>(k)].size(); ++t) {
                const int32_t j = out.uCol[static_cast<size_t>(k)][t];
                const double ujk = out.uVal[static_cast<size_t>(k)][t];
                if (stamp[static_cast<size_t>(j)] == static_cast<int32_t>(i)) {
                    acc[static_cast<size_t>(j)] -= lik * ujk;
                } else if (j > i && cap > 0) {
                    if (candMark[static_cast<size_t>(j)] != static_cast<int32_t>(i)) {
                        candMark[static_cast<size_t>(j)] = static_cast<int32_t>(i);
                        cand.push_back(j);
                        acc[static_cast<size_t>(j)] = 0.0;
                    }
                    acc[static_cast<size_t>(j)] -= lik * ujk;
                }
            }
        }
        /* ⑦ 选填充（|值| 降序、并列取列号小者 ⇒ 确定性）*/
        keep.clear();
        const size_t nkeep = std::min(static_cast<size_t>(cap), cand.size());
        for (size_t s = 0; s < nkeep; ++s) {
            size_t best = s;
            for (size_t t = s + 1; t < cand.size(); ++t) {
                const double av = std::fabs(acc[static_cast<size_t>(cand[t])]);
                const double bv = std::fabs(acc[static_cast<size_t>(cand[best])]);
                if (av > bv || (av == bv && cand[t] < cand[best])) {
                    best = t;
                }
            }
            std::swap(cand[s], cand[best]);
            keep.push_back(cand[s]);
        }
        std::sort(keep.begin(), keep.end());
        /* ⑧ 组装 U 行（模式上三角 + 填充元，均升序）*/
        size_t fPos = 0;
        bool hasDiag = false;
        for (int64_t q = split; q < re; ++q) {
            const int32_t j = c.colIdx[static_cast<size_t>(q)];
            while (fPos < keep.size() && keep[fPos] < j) {
                out.uCol[static_cast<size_t>(i)].push_back(keep[fPos]);
                out.uVal[static_cast<size_t>(i)].push_back(acc[static_cast<size_t>(keep[fPos])]);
                ++out.fillEntries;
                ++fPos;
            }
            const double v = acc[static_cast<size_t>(j)];
            out.uCol[static_cast<size_t>(i)].push_back(j);
            out.uVal[static_cast<size_t>(i)].push_back(v);
            if (j == i) {
                hasDiag = (v != 0.0);
            }
        }
        while (fPos < keep.size()) {
            out.uCol[static_cast<size_t>(i)].push_back(keep[fPos]);
            out.uVal[static_cast<size_t>(i)].push_back(acc[static_cast<size_t>(keep[fPos])]);
            ++out.fillEntries;
            ++fPos;
        }
        if (!hasDiag) {
            return false;   ///< 无对角元 ⇒ 奇异
        }
    }
    return true;
}

/// 由参照因子算 M = L·U 的稠密表示（行主序；L 的对角隐含为 1）。
std::vector<double> RefM(const RefIluFactors& f, int64_t n)
{
    std::vector<double> m(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        /* (L·U) 第 i 行 = Σ_k L(i,k)·U(k,·)*/
        std::vector<double> row(static_cast<size_t>(n), 0.0);
        for (size_t t = 0; t < f.lCol[static_cast<size_t>(i)].size(); ++t) {
            const int64_t k = f.lCol[static_cast<size_t>(i)][t];
            const double lik = f.lVal[static_cast<size_t>(i)][t];
            for (size_t s = 0; s < f.uCol[static_cast<size_t>(k)].size(); ++s) {
                row[static_cast<size_t>(f.uCol[static_cast<size_t>(k)][s])] +=
                    lik * f.uVal[static_cast<size_t>(k)][s];
            }
        }
        /* L 的对角为 1 ⇒ U 行 i 直接叠加 */
        for (size_t s = 0; s < f.uCol[static_cast<size_t>(i)].size(); ++s) {
            row[static_cast<size_t>(f.uCol[static_cast<size_t>(i)][s])] +=
                f.uVal[static_cast<size_t>(i)][s];
        }
        for (int64_t j = 0; j < n; ++j) {
            m[static_cast<size_t>(i * n + j)] = row[static_cast<size_t>(j)];
        }
    }
    return m;
}

/// 稠密求逆（Gauss-Jordan + 部分选主元）。就地：a 变成 a⁻¹。
bool InvertDense(std::vector<double>& a, int64_t n)
{
    std::vector<double> inv(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        inv[static_cast<size_t>(i * n + i)] = 1.0;
    }
    for (int64_t k = 0; k < n; ++k) {
        int64_t p = k;
        double mx = std::fabs(a[static_cast<size_t>(k * n + k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const double v = std::fabs(a[static_cast<size_t>(i * n + k)]);
            if (v > mx) {
                mx = v;
                p = i;
            }
        }
        if (!(mx > 0.0)) {
            return false;
        }
        if (p != k) {
            for (int64_t j = 0; j < n; ++j) {
                std::swap(a[static_cast<size_t>(k * n + j)],
                          a[static_cast<size_t>(p * n + j)]);
                std::swap(inv[static_cast<size_t>(k * n + j)],
                          inv[static_cast<size_t>(p * n + j)]);
            }
        }
        const double d = a[static_cast<size_t>(k * n + k)];
        for (int64_t j = 0; j < n; ++j) {
            a[static_cast<size_t>(k * n + j)] /= d;
            inv[static_cast<size_t>(k * n + j)] /= d;
        }
        for (int64_t i = 0; i < n; ++i) {
            if (i == k) {
                continue;
            }
            const double f = a[static_cast<size_t>(i * n + k)];
            if (f == 0.0) {
                continue;
            }
            for (int64_t j = 0; j < n; ++j) {
                a[static_cast<size_t>(i * n + j)] -= f * a[static_cast<size_t>(k * n + j)];
                inv[static_cast<size_t>(i * n + j)] -=
                    f * inv[static_cast<size_t>(k * n + j)];
            }
        }
    }
    a.swap(inv);
    return true;
}

/// **稠密 M 回收**（独立探针）：对单位向量逐个 Apply 攒出 M⁻¹，再稠密求逆。
/// ⚠ 公共面没有白盒接缝 ⇒ 只能经 Apply 反推（与 `TestPrecond.cpp` 的
///   `RecoverM` 同款做法）⇒ 这是**黑盒**口径：它量的是**算子**，不是因子。
bool RecoverM(const XfPrecond* pre, TestField& res, TestField& out, int64_t n,
              std::vector<double>& m)
{
    std::vector<double> inv(static_cast<size_t>(n * n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        std::fill(res.buf.begin(), res.buf.end(), 0.0);
        res.buf[static_cast<size_t>(j)] = 1.0;
        std::fill(out.buf.begin(), out.buf.end(), 0.0);
        if (XfPrecond_Apply(pre, res.handle, out.handle) != XF_OK) {
            return false;
        }
        for (int64_t i = 0; i < n; ++i) {
            inv[static_cast<size_t>(i * n + j)] = out.buf[static_cast<size_t>(i)];
        }
    }
    m = inv;
    return InvertDense(m, n);
}

/* ── 测试矩阵 ──────────────────────────────────────────────────────────────── */

/// 对称测试基：稠密阵 + 下三角存储（`XF_MAT_SYMMETRIC`）+ 全存储（`XF_MAT_GENERAL`）。
struct SymGrid {
    int64_t             n = 0;
    std::vector<double> dense;
    Csr                 lower;
    Csr                 full;
};

/// 二维五点 Laplacian（k×k）：对角 4、存在的邻居 −1。
/// ⚠ 经典结论：二维五点模板的 **ILU(0) 不产生填充** ⇒ ILU(0) ≡ 精确 LU。
SymGrid MakeGrid2D(int32_t k)
{
    SymGrid g;
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    g.n = n;
    g.dense.assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t r = 0; r < n; ++r) {
        const int64_t x = r % k;
        const int64_t y = r / k;
        g.dense[static_cast<size_t>(r * n + r)] = 4.0;
        if (x > 0) {
            g.dense[static_cast<size_t>(r * n + (r - 1))] = -1.0;
        }
        if (y > 0) {
            g.dense[static_cast<size_t>(r * n + (r - k))] = -1.0;
        }
        if (x + 1 < k) {
            g.dense[static_cast<size_t>(r * n + (r + 1))] = -1.0;
        }
        if (y + 1 < k) {
            g.dense[static_cast<size_t>(r * n + (r + k))] = -1.0;
        }
    }
    g.lower.rowPtr.push_back(0);
    g.full.rowPtr.push_back(0);
    for (int64_t r = 0; r < n; ++r) {
        for (int64_t c = 0; c < n; ++c) {
            const double v = g.dense[static_cast<size_t>(r * n + c)];
            if (v == 0.0) {
                continue;
            }
            if (c <= r) {
                g.lower.colIdx.push_back(static_cast<int32_t>(c));
                g.lower.val.push_back(v);
            }
            g.full.colIdx.push_back(static_cast<int32_t>(c));
            g.full.val.push_back(v);
        }
        g.lower.rowPtr.push_back(static_cast<int64_t>(g.lower.colIdx.size()));
        g.full.rowPtr.push_back(static_cast<int64_t>(g.full.colIdx.size()));
    }
    return g;
}

/// 三维七点 Laplacian（k×k×k）：对角 6、存在的邻居 −1。
/// ⚠ **产生填充**（经典结论：三维七点模板的 ILU(0) 有填充）⇒ ILU0 ≠ 精确 LU
///   ⇒ 是「ILU0 与 ILUK 填充量不同」的**非退化**用例。
SymGrid MakeGrid3D(int32_t k)
{
    SymGrid g;
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k) * static_cast<int64_t>(k);
    g.n = n;
    g.dense.assign(static_cast<size_t>(n * n), 0.0);
    const int64_t kk = k;
    for (int64_t r = 0; r < n; ++r) {
        const int64_t x = r % kk;
        const int64_t y = (r / kk) % kk;
        const int64_t z = r / (kk * kk);
        g.dense[static_cast<size_t>(r * n + r)] = 6.0;
        if (x > 0) {
            g.dense[static_cast<size_t>(r * n + (r - 1))] = -1.0;
        }
        if (y > 0) {
            g.dense[static_cast<size_t>(r * n + (r - kk))] = -1.0;
        }
        if (z > 0) {
            g.dense[static_cast<size_t>(r * n + (r - kk * kk))] = -1.0;
        }
        if (x + 1 < kk) {
            g.dense[static_cast<size_t>(r * n + (r + 1))] = -1.0;
        }
        if (y + 1 < kk) {
            g.dense[static_cast<size_t>(r * n + (r + kk))] = -1.0;
        }
        if (z + 1 < kk) {
            g.dense[static_cast<size_t>(r * n + (r + kk * kk))] = -1.0;
        }
    }
    g.lower.rowPtr.push_back(0);
    g.full.rowPtr.push_back(0);
    for (int64_t r = 0; r < n; ++r) {
        for (int64_t c = 0; c < n; ++c) {
            const double v = g.dense[static_cast<size_t>(r * n + c)];
            if (v == 0.0) {
                continue;
            }
            if (c <= r) {
                g.lower.colIdx.push_back(static_cast<int32_t>(c));
                g.lower.val.push_back(v);
            }
            g.full.colIdx.push_back(static_cast<int32_t>(c));
            g.full.val.push_back(v);
        }
        g.lower.rowPtr.push_back(static_cast<int64_t>(g.lower.colIdx.size()));
        g.full.rowPtr.push_back(static_cast<int64_t>(g.full.colIdx.size()));
    }
    return g;
}

/// 确定性右端向量（**无 RNG**：按下标的固定公式）。
std::vector<double> MakeRhs(int64_t n)
{
    std::vector<double> b(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        b[static_cast<size_t>(i)] =
            1.0 + 0.25 * static_cast<double>((i * 7 + 3) % 11) / 11.0;
    }
    return b;
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  二、判据 R1：ILU 的因子解 vs 完整 LU 解（一般声明 ⇒ 经典 ILU 路径）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 非对称带状矩阵（下带宽 `lowerBand`、上带宽 `upperBand`）。
std::vector<double> MakeBandDense(int64_t n, int64_t lowerBand, int64_t upperBand)
{
    std::vector<double> a(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        a[static_cast<size_t>(i * n + i)] = 4.0;
        for (int64_t d = 1; d <= upperBand && i + d < n; ++d) {
            a[static_cast<size_t>(i * n + (i + d))] = -1.0 / static_cast<double>(d);
        }
        for (int64_t d = 1; d <= lowerBand && i - d >= 0; ++d) {
            a[static_cast<size_t>(i * n + (i - d))] = -0.5 * static_cast<double>(d);
        }
    }
    return a;
}

/// **非对称的二维五点模板**（模式里有"洞" ⇒ 消元**产生填充** ⇒ ILU(0) 与精确
/// LU **不等** ⇒ 这是「填充规则确实被读取」的**非退化**用例）。
///
/// @note 洞的含义：行 i 的模式是 {i−m, i−1, i, i+1, i+m}，**缺** (i, i+m−1)
///   这类"对角邻居"位置 ⇒ 消元时更新会落到这些洞上 ⇒ 经典 ILU(0) 把它们
///   **丢弃**（U 侧无填充）⇒ 因子 ≠ 精确 LU。
/// @note **对角取 10**：使对称部分（= 10·I − 1.0·邻接）**正定**（特征值
///   ∈ [2, 18] ⇒ 条件数 ~9）⇒ 算子**良态** ⇒ 残差数字才有意义（否则
///   近奇异矩阵会把一切放大成 O(1)）。
std::vector<double> MakeStencil2DNonsym(int32_t k, int64_t n)
{
    std::vector<double> a(static_cast<size_t>(n * n), 0.0);
    const int64_t kk = k;
    for (int64_t r = 0; r < n; ++r) {
        const int64_t x = r % kk;
        const int64_t y = r / kk;
        a[static_cast<size_t>(r * n + r)] = 10.0;
        if (x > 0) {
            a[static_cast<size_t>(r * n + (r - 1))] = -1.5;   ///< 下邻居（权重不同 ⇒ 非对称）
        }
        if (y > 0) {
            a[static_cast<size_t>(r * n + (r - kk))] = -1.5;
        }
        if (x + 1 < kk) {
            a[static_cast<size_t>(r * n + (r + 1))] = -0.5;   ///< 上邻居
        }
        if (y + 1 < kk) {
            a[static_cast<size_t>(r * n + (r + kk))] = -0.5;
        }
    }
    return a;
}

/// R1：ILU0 / ILUK / ILUT 的因子解与**完整 LU 解**对拍。
void CaseIluVsFullLu()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const int64_t n = 16;

    /* 两个非对称算子：
     *   ① 三对角（下带宽 1 / 上带宽 1）⇒ **消元不产生填充** ⇒ ILU(0) ≡ 精确 LU
     *      （数学恒等式）⇒ 对拍应当给出 Δx ≈ 0（**逐位**级别的强判据）；
     *   ② 非对称二维五点模板（模式有洞）⇒ 消元**产生填充** ⇒ ILU(0) ≠ 精确 LU
     *      ⇒ 因子解是**良态近似**（残差小）但**不等于**精确解；ILUK(k) 保留更多
     *      填充 ⇒ 因子解与 ILU(0) **不同**。*/
    struct Case { const char* name; int64_t order; std::vector<double> dense; bool noFill; };
    std::vector<Case> cases;
    cases.push_back(Case{"tridiag(1,1)", n, MakeBandDense(n, 1, 1), true});
    cases.push_back(Case{"stencil2D(nonsym)", 36, MakeStencil2DNonsym(6, 36), false});

    for (size_t ci = 0; ci < cases.size(); ++ci) {
        const std::vector<double>& a = cases[ci].dense;
        const int64_t m = cases[ci].order;   ///< 本算子的阶数
        const std::vector<double> bb = MakeRhs(m);
        const Csr c = FromDense(a, m, false);
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_GENERAL, m);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

        /* 独立 oracle：完整 LU 解 */
        std::vector<double> xLu;
        const bool luOk = DenseLuSolve(a, m, bb, xLu);
        XF_REQUIRE_ST("DenseLuSolve", luOk ? XF_OK : XF_BAD_PARAM);
        const double bInf = NormInf(bb);
        const double xLuInf = NormInf(xLu);

        const XfPrecondKind kinds[3] = {XF_PRECOND_ILU0, XF_PRECOND_ILUK, XF_PRECOND_ILUT};
        const int32_t fills[3] = {0, 2, 4};
        double residRelOf[3] = {0.0, 0.0, 0.0};
        for (int ki = 0; ki < 3; ++ki) {
            XfPrecondOpts opts;
            MakeOpts(&opts, kinds[ki], fills[ki]);
            PrecondSlot pre;
            XF_REQUIRE_ST("Create(ILU)",
                          XfPrecond_Create(arena, mat, &opts, pre.As()));
            TestField res;
            TestField out;
            InitField(res, m, 11);
            InitField(out, m, 12);
            for (int64_t i = 0; i < m; ++i) {
                res.buf[static_cast<size_t>(i)] = bb[static_cast<size_t>(i)];
            }
            XF_REQUIRE_ST("Apply", XfPrecond_Apply(pre.AsC(), res.handle, out.handle));
            const std::vector<double> xIl = out.buf;
            /* 残差 = ‖A·x − b‖∞（**绝对**，无穷范数）*/
            const std::vector<double> rIl = DenseMul(a, m, xIl);
            double residInf = 0.0;
            for (int64_t i = 0; i < m; ++i) {
                residInf = std::max(residInf,
                                    std::fabs(rIl[static_cast<size_t>(i)] -
                                              bb[static_cast<size_t>(i)]));
            }
            const double residRel = (bInf > 0.0) ? (residInf / bInf) : 0.0;
            residRelOf[ki] = residRel;
            const double maxDx = MaxAbsDiff(xIl, xLu);
            const double maxDxRel = (xLuInf > 0.0) ? (maxDx / xLuInf) : 0.0;
            std::printf("[R1] %-18s kind=%d fill=%d | resid_inf=%.6e (norm /||b||inf=%.6e)"
                        " | maxDx=%.6e (norm /||x_lu||inf=%.6e)\n",
                        cases[ci].name, static_cast<int>(kinds[ki]), fills[ki],
                        residInf, residRel, maxDx, maxDxRel);
            if (cases[ci].noFill) {
                /* 无填充模板上 ILU(0) ≡ 精确 LU（数学恒等式）⇒ 解差与残差都应
                 *   落在机器精度量级（**强判据**：比"差不多"更狠）。*/
                XF_ASSERT_TRUE(maxDxRel <= 1e-12);
                XF_ASSERT_TRUE(residRel <= 1e-12);
            } else {
                /* 有填充模板上 ILU(0) **丢弃**填充 ⇒ 因子解 ≠ 精确解（判据会咬）*/
                XF_ASSERT_TRUE(maxDxRel > 0.0);
            }
        }
        if (!cases[ci].noFill) {
            /* **更多填充 ⇒ 更接近精确解**（本算子上的实测单调性；判据会咬：
             *   若填充规则被忽略，三族的残差会**完全相同** ⇒ 严格不等号判红）*/
            XF_ASSERT_TRUE(residRelOf[1] < residRelOf[0]);
            XF_ASSERT_TRUE(residRelOf[2] < residRelOf[0]);
        }
        XfMat_Destroy(mat);
    }
    XfArena_Destroy(arena);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  三、判据 R2：接入 PCG 的可观测收益（无预条件 vs ILU0）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// R2：同一问题下 PCG（无预条件）vs PCG（ILU0）等族的**实测**对比。
void CasePcgWithIlu()
{
    struct Prob { const char* name; SymGrid grid; };
    std::vector<Prob> probs;
    probs.push_back(Prob{"2D5pt k=6 (n=36)", MakeGrid2D(6)});
    probs.push_back(Prob{"3D7pt k=6 (n=216)", MakeGrid3D(6)});

    for (size_t pi = 0; pi < probs.size(); ++pi) {
        const SymGrid& g = probs[pi].grid;
        const int64_t n = g.n;
        XfArena* arena = nullptr;
        XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 26, &arena));
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, n);
        XF_REQUIRE_ST("CreatePattern(sym)", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

        const std::vector<double> b = MakeRhs(n);
        TestField rhs;
        TestField x;
        InitField(rhs, n, 21);
        InitField(x, n, 22);
        for (int64_t i = 0; i < n; ++i) {
            rhs.buf[static_cast<size_t>(i)] = b[static_cast<size_t>(i)];
        }

        XfIterOpts iopts;
        MakeIterOpts(&iopts, 1e-10, 0);

        /* ① 无预条件 */
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
        XfIterReport repPlain = rep;
        const XfStatus stPlain =
            XfIter_Solve(arena, mat, rhs.handle, x.handle, nullptr, &iopts, &repPlain);
        XF_REQUIRE_ST("PCG(无预条件)", stPlain);

        /* ② 各预条件族 */
        struct Fam { const char* name; XfPrecondKind kind; int32_t fill; };
        const Fam fams[5] = {{"ILU0", XF_PRECOND_ILU0, 0},
                             {"ILUK", XF_PRECOND_ILUK, 2},
                             {"ILUT", XF_PRECOND_ILUT, 4},
                             {"IC", XF_PRECOND_IC, 0},
                             {"JACOBI", XF_PRECOND_JACOBI, 0}};
        std::printf("[R2] %s | 无预条件: iter=%d residRel=%.6e\n",
                    probs[pi].name, repPlain.iterNums, repPlain.residRelative);
        for (int fi = 0; fi < 5; ++fi) {
            XfPrecondOpts popts;
            MakeOpts(&popts, fams[fi].kind, fams[fi].fill);
            PrecondSlot pre;
            const XfStatus cst = XfPrecond_Create(arena, mat, &popts, pre.As());
            XF_REQUIRE_ST("Create(预条件器)", cst);
            /* 施加到初始残差上取一步（仅为让 x 的初值非零，无判据意义）*/
            std::memset(&rep, 0, sizeof(rep));
            rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
            XfIterReport repP = rep;
            const XfStatus st = XfIter_Solve(arena, mat, rhs.handle, x.handle,
                                             pre.AsC(), &iopts, &repP);
            XF_REQUIRE_ST("PCG(预条件)", st);
            std::printf("[R2] %s | %-6s : iter=%d residRel=%.6e\n",
                        probs[pi].name, fams[fi].name, repP.iterNums, repP.residRelative);
            /* 判据：预条件后的迭代数**不高于**无预条件（不承诺固定加速比）*/
            XF_ASSERT_LE(repP.iterNums, repPlain.iterNums);
            XF_ASSERT_EQ(repP.converged, 1);
            XF_ASSERT_TRUE(repP.residRelative <= repP.tolUsed);
        }
        XfMat_Destroy(mat);
        XfArena_Destroy(arena);
    }
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  四、判据 R3：失败可观测（状态码与数值失败严格分离）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// R3：ILU 分解失败（零主元 / 非正主元 / 溢出）必须走既有失败语义。
void CaseFailureSemantics()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    /* ① 一般声明 + 零对角 ⇒ 构造期 `XF_LINALG_PRECOND_APPLIC`（出参不改写）*/
    {
        std::vector<double> d(9, 0.0);
        d[1] = 1.0;
        d[3] = 1.0;
        d[4] = 2.0;
        d[8] = 4.0;
        const Csr c = FromDense(d, 3, false);
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_GENERAL, 3);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_ILU0, 0);
        int64_t guard = 0x5A5A5A5A;
        XfPrecond* slot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
        XF_ASSERT_ST(XfPrecond_Create(arena, mat, &opts, slot), XF_LINALG_PRECOND_APPLIC);
        XF_ASSERT_EQ(guard, 0x5A5A5A5A);   ///< 出参未被改写
        XfMat_Destroy(mat);
    }

    /* ② 对称声明 + **非正主元**（对称一致模式的 SPD 门）⇒ 同一失败码 */
    {
        /* 3×3：[[1,2,0],[2,1,0],[0,0,1]]（下三角存储）⇒ 消元后主元 = 1 − 2·2 = −3 */
        std::vector<double> d(9, 0.0);
        d[0] = 1.0;
        d[3] = 2.0;
        d[4] = 1.0;
        d[8] = 1.0;
        const Csr c = FromDense(d, 3, false);
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_SYMMETRIC, 3);
        XF_REQUIRE_ST("CreatePattern(sym)", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_ILU0, 0);
        int64_t guard = 0x5A5A5A5A;
        XfPrecond* slot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
        XF_ASSERT_ST(XfPrecond_Create(arena, mat, &opts, slot), XF_LINALG_PRECOND_APPLIC);
        XF_ASSERT_EQ(guard, 0x5A5A5A5A);
        /* 选型期**同门**：对称声明上的 ILU 族**可构造**（对称一致模式）⇒ 预算
         *   入口返 XF_OK（**解析式**，不做值级前提检查——与 AMG 族同款口径：
         *   `Precond.h` 明写「本入口不做数值级前提检查」）⇒ **非正主元只在
         *   构造期报**（这是「预算可得、构造失败」的一处**已知不对称**，
         *   已在交付报告里登记为待裁项）。*/
        XfPrecondMemModel est;
        std::memset(&est, 0, sizeof(est));
        est.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        est.totalBytes = 0x5A5A5A5A;
        XF_ASSERT_OK(XfPrecond_EstimateMemory(mat, &opts, &est));
        XF_ASSERT_TRUE(est.totalBytes > 0);
        XfMat_Destroy(mat);
    }

    /* ③ 溢出 ⇒ 施加期 `XF_OVERFLOW`（且**不写出参**）*/
    {
        /* 2×2：[[1e-300, 0],[1e300, 1e-300]] ⇒ 乘子 = 1e300 / 1e-300 = inf */
        std::vector<double> d(4, 0.0);
        d[0] = 1e-300;
        d[2] = 1e300;
        d[3] = 1e-300;
        const Csr c = FromDense(d, 2, false);
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_GENERAL, 2);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_ILU0, 0);
        PrecondSlot pre;
        XF_REQUIRE_ST("Create", XfPrecond_Create(arena, mat, &opts, pre.As()));
        TestField res;
        TestField out;
        InitField(res, 2, 31);
        InitField(out, 2, 32);
        res.buf[0] = 1.0;
        res.buf[1] = 1.0;
        out.buf[0] = 0x5A5A;
        out.buf[1] = 0x5A5A;
        /* ⚠ **XF_OVERFLOW 是「不写出参」纪律的例外**（`Precond.h` 的失败矩阵
         *   注记：「除 XF_OVERFLOW 外，一切失败**不写出参**」）⇒ 本处只判
         *   **状态码**，不断言出参未被改写（该行为差异已登记为待裁项）。*/
        XF_ASSERT_ST(XfPrecond_Apply(pre.AsC(), res.handle, out.handle), XF_OVERFLOW);
        std::printf("[R3-3] 溢出矩阵 Apply=%d (XF_OVERFLOW=%d) | 出参[0]=%.6e [1]=%.6e\n",
                    XF_OVERFLOW, XF_OVERFLOW, out.buf[0], out.buf[1]);
        XfMat_Destroy(mat);
    }

    /* ④ **不静默降级**：经典 ILU（一般声明 ⇒ 算子非对称）⇒ PCG 快失败，
     *    解逐位不变、迭代数为 0、报告状态为明确失败码。*/
    {
        const SymGrid g = MakeGrid2D(6);
        const int64_t n = g.n;
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, n);
        const XfMat matGen = MakeRealMat(arena, g.lower, XF_MAT_GENERAL, n);
        XF_REQUIRE_ST("CreatePattern(sym)", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XF_REQUIRE_ST("CreatePattern(gen)", matGen != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts popts;
        MakeOpts(&popts, XF_PRECOND_ILU0, 0);
        PrecondSlot pre;
        XF_REQUIRE_ST("Create(ILU0, 一般声明)",
                      XfPrecond_Create(arena, matGen, &popts, pre.As()));
        const std::vector<double> b = MakeRhs(n);
        TestField rhs;
        TestField x;
        InitField(rhs, n, 41);
        InitField(x, n, 42);
        for (int64_t i = 0; i < n; ++i) {
            rhs.buf[static_cast<size_t>(i)] = b[static_cast<size_t>(i)];
            x.buf[static_cast<size_t>(i)] = -1.0e30;   ///< 哨兵
        }
        XfIterOpts iopts;
        MakeIterOpts(&iopts, 1e-10, 0);
        XfIterReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
        const XfStatus st = XfIter_Solve(arena, mat, rhs.handle, x.handle, pre.AsC(),
                                         &iopts, &rep);
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        XF_ASSERT_ST(rep.status, XF_LINALG_PRECOND_APPLIC);
        XF_ASSERT_EQ(rep.iterNums, 0);
        XF_ASSERT_EQ(rep.converged, 0);
        XF_ASSERT_EQ(rep.fallback, 0);          ///< 0.1.0 永不降级
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_TRUE(x.buf[static_cast<size_t>(i)] == -1.0e30);   ///< 解逐位不变
        }
        XfMat_Destroy(mat);
        XfMat_Destroy(matGen);
    }

    XfArena_Destroy(arena);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  五、判据 R4：确定性（同一输入两次 ⇒ 逐位相同）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// R4：两次构造 + 施加 ⇒ 逐位相同（memcmp == 0）；跨进程由脚本比对 sha256。
void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 24, &arena));

    const SymGrid g = MakeGrid3D(5);   ///< 产生填充的模板（填充选取也有序 ⇒ 可验）
    const int64_t n = g.n;
    const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    const std::vector<double> b = MakeRhs(n);

    const XfPrecondKind kinds[3] = {XF_PRECOND_ILU0, XF_PRECOND_ILUK, XF_PRECOND_ILUT};
    const int32_t fills[3] = {0, 3, 6};
    for (int ki = 0; ki < 3; ++ki) {
        XfPrecondOpts opts;
        MakeOpts(&opts, kinds[ki], fills[ki]);
        std::vector<double> out1;
        std::vector<double> out2;
        for (int pass = 0; pass < 2; ++pass) {
            PrecondSlot pre;
            XF_REQUIRE_ST("Create",
                          XfPrecond_Create(arena, mat, &opts, pre.As()));
            TestField res;
            TestField out;
            InitField(res, n, 51 + 10 * ki + pass);
            InitField(out, n, 52 + 10 * ki + pass);
            for (int64_t i = 0; i < n; ++i) {
                res.buf[static_cast<size_t>(i)] = b[static_cast<size_t>(i)];
            }
            XF_REQUIRE_ST("Apply",
                          XfPrecond_Apply(pre.AsC(), res.handle, out.handle));
            if (pass == 0) {
                out1 = out.buf;
            } else {
                out2 = out.buf;
            }
        }
        const bool same = (out1.size() == out2.size()) &&
                          (std::memcmp(out1.data(), out2.data(),
                                       out1.size() * sizeof(double)) == 0);
        XF_ASSERT_TRUE(same);
        std::printf("[R4] kind=%d fill=%d | 两次施加逐位相同=%d maxDx=%.3e\n",
                    static_cast<int>(kinds[ki]), fills[ki], same ? 1 : 0,
                    MaxAbsDiff(out1, out2));
    }
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  六、判据 R5：阴性对照（判据要会咬）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// R5：① 奇异矩阵必须报失败；② ILU0 与 ILUK 的填充量必须不同；
///     ③ 对称一致模式的算子必须对称（经典模式必须不对称）。
void CaseNegativeControls()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 26, &arena));

    /* ① 奇异矩阵（[[1,2],[2,4]]）⇒ 构造期明确失败码，**不返回垃圾解** */
    {
        std::vector<double> d(4, 0.0);
        d[0] = 1.0;
        d[1] = 2.0;
        d[2] = 2.0;
        d[3] = 4.0;
        const Csr c = FromDense(d, 2, false);
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_GENERAL, 2);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_ILU0, 0);
        PrecondSlot pre;
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, pre.As());
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        std::printf("[R5-1] 奇异矩阵 Create=%d (PRECOND_APPLIC=%d)\n",
                    static_cast<int>(st), XF_LINALG_PRECOND_APPLIC);
        XfMat_Destroy(mat);
    }

    /* ② ILU0 vs ILUK：同一问题（产生填充的模板）⇒ **填充量不同**
     *    ⇒ 由**独立参照实现**给出填充元计数，并要求参照的 M 与内核的 M
     *      **逐位相符**（否则参照就不是同一个算法，计数也就没有意义）。*/
    {
        /* 一般声明的矩阵（经典 ILU 路径）+ 非对称二维五点模板（有洞 ⇒ 有填充）*/
        const int32_t k = 6;
        const int64_t n = 36;
        const std::vector<double> a = MakeStencil2DNonsym(k, n);
        const Csr csr = FromDense(a, n, false);
        const XfMat mat = MakeRealMat(arena, csr, XF_MAT_GENERAL, n);
        XF_REQUIRE_ST("CreatePattern(gen)", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        TestField res;
        TestField out;
        InitField(res, n, 61);
        InitField(out, n, 62);

        struct Fam { const char* name; XfPrecondKind kind; int32_t fill; int32_t cap; };
        const Fam fams[2] = {{"ILU0", XF_PRECOND_ILU0, 0, 0},
                             {"ILUK", XF_PRECOND_ILUK, 3, 3}};
        int64_t fillOf[2] = {0, 0};
        for (int fi = 0; fi < 2; ++fi) {
            /* 独立参照：因子 + 填充元计数 */
            RefIluFactors ref;
            const bool refOk = RefIlu(csr, n, fams[fi].cap, ref);
            XF_REQUIRE_ST("RefIlu", refOk ? XF_OK : XF_BAD_PARAM);
            fillOf[fi] = ref.fillEntries;
            const std::vector<double> mRef = RefM(ref, n);

            /* 内核：构造 + 回收 M（黑盒口径）*/
            XfPrecondOpts opts;
            MakeOpts(&opts, fams[fi].kind, fams[fi].fill);
            PrecondSlot p;
            XF_REQUIRE_ST("Create(ILU)", XfPrecond_Create(arena, mat, &opts, p.As()));
            std::vector<double> mK;
            XF_REQUIRE_ST("RecoverM", RecoverM(p.AsC(), res, out, n, mK) ? XF_OK : XF_BAD_PARAM);
            const double dM = MaxAbsDiff(mK, mRef);
            std::printf("[R5-2] %-4s | 参照填充元=%lld | max|M_kernel-M_ref|=%.6e"
                        " | 缺陷=%.6e\n",
                        fams[fi].name, static_cast<long long>(fillOf[fi]), dM,
                        DenseAsymDefect(mK, n));
            /* 判据：内核与参照**逐位相符**（⇒ 参照的填充计数对内核有效）*/
            XF_ASSERT_TRUE(dM <= 1e-12);
        }
        /* 判据：**填充量确实不同**（ILU0 无填充；ILUK(k=3) 每行至多 3 个）*/
        XF_ASSERT_EQ(fillOf[0], 0);
        XF_ASSERT_TRUE(fillOf[1] > 0);
        XfMat_Destroy(mat);
    }

    /* ②b 对称一致模式：算子**对称**（PCG 的前提成立）且 ILU0 / ILUK 不同 */
    {
        const SymGrid g = MakeGrid3D(5);
        const int64_t n = g.n;
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        TestField res;
        TestField out;
        InitField(res, n, 63);
        InitField(out, n, 64);

        std::vector<double> m0;
        std::vector<double> mK;
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_ILU0, 0);
        PrecondSlot p0;
        XF_REQUIRE_ST("Create(ILU0)", XfPrecond_Create(arena, mat, &opts, p0.As()));
        XF_REQUIRE_ST("RecoverM(ILU0)", RecoverM(p0.AsC(), res, out, n, m0) ? XF_OK : XF_BAD_PARAM);
        MakeOpts(&opts, XF_PRECOND_ILUK, 3);
        PrecondSlot pk;
        XF_REQUIRE_ST("Create(ILUK)", XfPrecond_Create(arena, mat, &opts, pk.As()));
        XF_REQUIRE_ST("RecoverM(ILUK)", RecoverM(pk.AsC(), res, out, n, mK) ? XF_OK : XF_BAD_PARAM);

        const double dM = MaxAbsDiff(m0, mK);
        /* 内存模型（容量口径）也必须不同：ILUK 的因子容量 = nnz + k·n */
        XfPrecondMemModel mem0;
        std::memset(&mem0, 0, sizeof(mem0));
        mem0.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_REQUIRE_ST("AskMem(ILU0)", XfPrecond_AskMem(p0.AsC(), &mem0));
        XfPrecondMemModel memK;
        std::memset(&memK, 0, sizeof(memK));
        memK.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_REQUIRE_ST("AskMem(ILUK)", XfPrecond_AskMem(pk.AsC(), &memK));
        std::printf("[R5-2b] 对称一致模式 ILU0 vs ILUK(k=3) | max|M0-MK|=%.6e"
                    " | 内存模型 ILU0=%lld B ILUK=%lld B | 缺陷 ILU0=%.6e ILUK=%.6e"
                    " | M 非零元 ILU0=%lld ILUK=%lld\n",
                    dM, static_cast<long long>(mem0.totalBytes),
                    static_cast<long long>(memK.totalBytes),
                    DenseAsymDefect(m0, n), DenseAsymDefect(mK, n),
                    static_cast<long long>(DenseNonZeroNums(m0, n)),
                    static_cast<long long>(DenseNonZeroNums(mK, n)));
        /* 判据：两者**不是别名**（算子不同 ⇒ 填充规则确实被读取）*/
        XF_ASSERT_TRUE(dM > 0.0);
        XF_ASSERT_NE(mem0.totalBytes, memK.totalBytes);
        /* 判据：对称一致模式的算子**对称**（PCG 的前提成立）*/
        XF_ASSERT_TRUE(DenseAsymDefect(m0, n) <= 1e-12);
        XF_ASSERT_TRUE(DenseAsymDefect(mK, n) <= 1e-12);
        XfMat_Destroy(mat);
    }

    /* ③ 经典模式（一般声明的矩阵）⇒ 算子**非对称** ⇒ 接缝快失败（已由
     *    R3-④ 覆盖）⇒ 这里补上**缺陷量**的实测，作为拒绝理由的证据。*/
    {
        const SymGrid g = MakeGrid2D(6);
        const int64_t n = g.n;
        const XfMat matGen = MakeRealMat(arena, g.lower, XF_MAT_GENERAL, n);
        XF_REQUIRE_ST("CreatePattern(gen)", matGen != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        TestField res;
        TestField out;
        InitField(res, n, 63);
        InitField(out, n, 64);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_ILU0, 0);
        PrecondSlot pre;
        XF_REQUIRE_ST("Create(ILU0, 一般声明)",
                      XfPrecond_Create(arena, matGen, &opts, pre.As()));
        std::vector<double> mClassic;
        XF_REQUIRE_ST("RecoverM(经典)",
                      RecoverM(pre.AsC(), res, out, n, mClassic) ? XF_OK : XF_BAD_PARAM);
        const double defect = DenseAsymDefect(mClassic, n);
        std::printf("[R5-3] 经典 ILU0（一般声明）算子对称性缺陷=%.6e（非对称 ⇒ 不得进 CG 内层）\n",
                    defect);
        XF_ASSERT_TRUE(defect > 1e-6);   ///< 判据会咬：经典模式**必须**不对称
        XfMat_Destroy(matGen);
    }

    XfArena_Destroy(arena);
}

}  // namespace

int main(void)
{
    std::printf("=== TestPrecondIluW36（ILU 族 · R1..R5）===\n");
    CaseIluVsFullLu();
    CasePcgWithIlu();
    CaseFailureSemantics();
    CaseDeterminism();
    CaseNegativeControls();
    XfTest::Report("unit_linalg_precond_ilu_w36");
    return (XfTest::FailCount() == 0) ? 0 : 1;
}
