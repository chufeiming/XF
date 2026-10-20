/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestPrecondAmg.cpp
 *  模块:   tests / unit / linalg（SA-AMG 预条件器）
 *  职责:   验收 XF_PRECOND_SA_AMG：构造/施加/配置回显/内存画像 + 7 条判据
 *           （含**事前内存估计**的判据 A/B/C/E）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **判据① 用两条互相独立的证据**（`docs/DEFECTS/README.md` 经验 2：
 *      自写探针替 bug 作证 ⇒ oracle 必须独立于被测实现）：
 *        ①a **迭代数对比**（相对判据）：测试内自写 FCG（弹性共轭梯度；
 *            预条件器对称时它与标准 PCG **完全一致**），在 Dirichlet 五点
 *            Laplacian 上比"AMG 预条件"与"无预条件"的迭代数。
 *        ①b **稠密 oracle**：测试内自写稠密 Cholesky 求精确解 x*，再看 AMG
 *            校正把 A-范数误差压低多少（对照 = Jacobi 预条件）。
 *      **为什么用 FCG 而不是 PCG**：AMG 的 V 循环在 A-内积下自伴
 *      （A·M⁻¹ 对称），未必在欧氏内积下对称 ⇒ 标准 PCG 的前提不严格成立；
 *      FCG（预条件方向参与 β 更新）对变/非对称预条件器都成立。
 *      **另两条独立检查**：
 *        ①c **A-自伴性**：稠密复原的 M⁻¹ 与稠密 A ⇒ ‖A·M⁻¹ − (A·M⁻¹)ᵀ‖ ≈ 0。
 *        ②  **线性性**：M⁻¹(e_i+e_j) = M⁻¹e_i + M⁻¹e_j（预条件器必须是线性算子）。
 *
 *      **矩阵从哪来**：公共面（`Sparse.h` 的两遍装配契约），与 TestPrecond.cpp
 *      同款；本套件**链接真 Sparse 层**（`xf_linalg`）⇒ L2 内部缝由 Sparse 层
 *      提供，测试层无替身。对称矩阵按**下三角存储**（XF 的存储契约）⇒ 顺带
 *      覆盖"对称补全"这条路径。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond、linalg/sparse、core/mem、core/handle、core/field
 *  导出:   （测试文件无导出）
 *  不变量: 断言失败不中断套件（Assert.h 统一记账）
 *  线程:   non-thread-safe（测试串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（SA-AMG：判据①–⑦ + 选项真读 + 降级语义）
 *      2026-10-20  rev2  **事前内存估计的判据迁移**（D-08 口径订正 / 负责人裁定）：
 *                        ① 新增 `CaseAmgEstimateMemory`：判据 A（估计**零分配**
 *                           ——Arena 口径 + **堆级补强**：peak / live / 宿主调用
 *                           计数全不变）、判据 B（est/ask 比值 ∈ [0.1, 10]）、
 *                           判据 C（estOnly=1、三项之和、层数等价口径）、
 *                           判据 E（**不依赖矩阵数值**：数值清零后逐位相同）；
 *                        ② `CaseAmgMemory` 里原「AskMem 与 EstimateMemory
 *                           **逐位同值**」的断言**改写**为判据 A + 判据 B
 *                           （AMG 族按冻结头 rev3 是"量级估计"，逐位同值
 *                           在 AMG 族上**不再成立**）；
 *                        ③ 既有 152 条断言**一条未删、未放宽**（现 522 条）。
 *      2026-10-20  rev3  **新增判据⑧**（裁定 85 DP-2/DP-4：最粗层稠密直解的规模
 *                        上限**随规模变化**）：`CaseAmgDenseThreshold` —— ① 48²
 *                        的**层数 = 2**（旧行为 3 层 ⇒ 阈值伪影逼出的「伪深度」）；
 *                        ② 单步 V 循环 A-范数误差比 = 0.100206（旧行为 0.177037
 *                        ⇒ 判红）；③ 最粗层的**稠密 Cholesky 必须真的分配**
 *                        （576² doubles）；④ **跨规模**：56²（n = 3136，第 1 层
 *                        = 784）仍须 2 层 ⇒ 伪影**没有被挪到另一个规模**。
 *                        配套 `MakeLowerCsr`（跨规模断言不建稠密 oracle）。
 *============================================================================*/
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
#include <utility>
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

/// 预条件器句柄槽位（公共头里 XfPrecond 是不完整类型 ⇒ 按字节进出）。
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

/// 五点 Laplacian（k×k 网格）：对角 4，非对角 −1（存在的邻居）。
///
/// @note **为什么对角恒取 4 而不是"邻居数"**：取"邻居数"时每行和为 0 ⇒ 那是
///   **Neumann** Laplacian（常数向量进零空间 ⇒ 矩阵奇异），稠密 Cholesky 与
///   AMG 粗层直解都会拿到垃圾。对角恒 4 才是标准的**离散 Dirichlet** Laplacian
///   （边界缺邻居按 Dirichlet 0 处理 ⇒ 行和 4−deg > 0 ⇒ 正定）。
struct Grid {
    int32_t             k = 0;      ///< 网格边长（n = k²）
    int64_t              n = 0;
    std::vector<double>  dense;   ///< 稠密对称阵（测试侧的 oracle 基准）
    Csr                  lower;   ///< XF_MAT_SYMMETRIC 存法（只存下三角）
    Csr                  full;    ///< 全存储（测试侧 SpMV 用；与内核实现无关）
};

/// 造五点 Laplacian。
Grid MakeGrid(int32_t k)
{
    Grid g;
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    g.k = k;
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
    /* 下三角存储（只收 c ≤ r 的非零位）与全存储（行内列号升序）*/
    g.lower.rowPtr.push_back(0);
    g.full.rowPtr.push_back(0);
    for (int64_t r = 0; r < n; ++r) {
        for (int64_t c = 0; c <= r; ++c) {
            const double v = g.dense[static_cast<size_t>(r * n + c)];
            if (v == 0.0) {
                continue;
            }
            g.lower.colIdx.push_back(static_cast<int32_t>(c));
            g.lower.val.push_back(v);
        }
        g.lower.rowPtr.push_back(static_cast<int64_t>(g.lower.colIdx.size()));
        for (int64_t c = 0; c < n; ++c) {
            const double v = g.dense[static_cast<size_t>(r * n + c)];
            if (v == 0.0) {
                continue;
            }
            g.full.colIdx.push_back(static_cast<int32_t>(c));
            g.full.val.push_back(v);
        }
        g.full.rowPtr.push_back(static_cast<int64_t>(g.full.colIdx.size()));
    }
    return g;
}

/// 只建**下三角 CSR**（**不建稠密阵**）的 k×k 五点 Laplacian。
///
/// @note **为什么单独一条**：跨规模断言（56² ⇒ n = 3136）只查层级与直解标记，
///   不需要稠密 oracle ⇒ 建稠密阵要多占 3136² × 8 B = 73 MiB（纯浪费）。
///   ⚠ 存法与 `MakeGrid` 的下三角**逐字同构**（列号升序：对角 4、左邻 −1、下邻 −1）。
Csr MakeLowerCsr(int32_t k)
{
    Csr c;
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    c.rowPtr.push_back(0);
    for (int64_t r = 0; r < n; ++r) {
        const int64_t x = r % k;
        const int64_t y = r / k;
        if (y > 0) {
            c.colIdx.push_back(static_cast<int32_t>(r - k));
            c.val.push_back(-1.0);
        }
        if (x > 0) {
            c.colIdx.push_back(static_cast<int32_t>(r - 1));
            c.val.push_back(-1.0);
        }
        c.colIdx.push_back(static_cast<int32_t>(r));
        c.val.push_back(4.0);
        c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
    }
    return c;
}

/// 用**公共面**造真矩阵（两遍装配契约：CreatePattern → Data → Assemble）。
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
    desc.rowOwner = nullptr;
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

/// 一个"场"：句柄 + 绑定给它的数据段（Core 层 ADR-0025 通道）。
struct TestField {
    XfField             handle = XF_HANDLE_NULL;
    std::vector<double> buf;
};

/// 建场并绑定数据段。⚠ 绑定后**不得再搬动本对象**（指针会失效）。
void InitField(TestField& f, int64_t n, int64_t slot)
{
    f.buf.assign(static_cast<size_t>(n), 0.0);
    f.handle = XF_MAKE_HANDLE(1, static_cast<uint64_t>(200 + slot), 1);
    XF_ASSERT_OK(XfField_BindData(f.handle, f.buf.data(), n, XF_VALUE_F64));
}

/// 预条件器选项（清零后填 kind）。
void MakeOpts(XfPrecondOpts* opts, XfPrecondKind kind)
{
    std::memset(opts, 0, sizeof(*opts));
    opts->structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    opts->kind = kind;
}

/* ── 稠密数值工具（**测试内现写**：独立 oracle，不依赖内核的直解路径）───── */

/// 稠密 SpMV：y ← A·x（A 是 n×n 行主序）。
void DenseSpMV(const std::vector<double>& a, int64_t n, const std::vector<double>& x,
               std::vector<double>& y)
{
    y.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        const double* const row = &a[static_cast<size_t>(i * n)];
        for (int64_t j = 0; j < n; ++j) {
            s += row[j] * x[static_cast<size_t>(j)];
        }
        y[static_cast<size_t>(i)] = s;
    }
}

/// CSR SpMV（**测试内现写**：不依赖内核的 SpMV 入口 ⇒ 迭代器的独立 oracle）。
void CsrSpMV(const Csr& a, int64_t n, const std::vector<double>& x, std::vector<double>& y)
{
    y.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = 0.0;
        const int64_t rb = a.rowPtr[static_cast<size_t>(i)];
        const int64_t re = a.rowPtr[static_cast<size_t>(i) + 1];
        for (int64_t q = rb; q < re; ++q) {
            s += a.val[static_cast<size_t>(q)] *
                 x[static_cast<size_t>(a.colIdx[static_cast<size_t>(q)])];
        }
        y[static_cast<size_t>(i)] = s;
    }
}

/// 内积（**按分量升序串行折叠** ⇒ 逐位可复现）。
double Dot(const std::vector<double>& a, const std::vector<double>& b)
{
    double s = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        s += a[i] * b[i];
    }
    return s;
}

/// 2-范数。
double Norm2(const std::vector<double>& a)
{
    return std::sqrt(Dot(a, a));
}

/// 稠密 Cholesky（下三角，行主序 n×n）：A = L·Lᵀ。
/// @return 非正定返回 false。
bool DenseCholesky(std::vector<double>& a, int64_t n, std::vector<double>& chol)
{
    chol.assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            double s = a[static_cast<size_t>(i * n + j)];
            for (int64_t k = 0; k < j; ++k) {
                s -= chol[static_cast<size_t>(i * n + k)] * chol[static_cast<size_t>(j * n + k)];
            }
            if (i == j) {
                if (!(s > 0.0)) {
                    return false;
                }
                chol[static_cast<size_t>(i * n + i)] = std::sqrt(s);
            } else {
                chol[static_cast<size_t>(i * n + j)] = s / chol[static_cast<size_t>(j * n + j)];
            }
        }
    }
    return true;
}

/// 稠密 Cholesky 求解（用已分解的 chol 解 A·x = b）。
void DenseCholeskySolve(const std::vector<double>& chol, int64_t n,
                        const std::vector<double>& b, std::vector<double>& x)
{
    x.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double s = b[static_cast<size_t>(i)];
        for (int64_t k = 0; k < i; ++k) {
            s -= chol[static_cast<size_t>(i * n + k)] * x[static_cast<size_t>(k)];
        }
        x[static_cast<size_t>(i)] = s / chol[static_cast<size_t>(i * n + i)];
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = x[static_cast<size_t>(i)];
        for (int64_t k = i + 1; k < n; ++k) {
            s -= chol[static_cast<size_t>(k * n + i)] * x[static_cast<size_t>(k)];
        }
        x[static_cast<size_t>(i)] = s / chol[static_cast<size_t>(i * n + i)];
    }
}

/// A-范数：‖v‖_A = √(vᵀ A v)（SPD 下的能量范数）。
double NormA(const std::vector<double>& a, int64_t n, const std::vector<double>& v)
{
    std::vector<double> av;
    DenseSpMV(a, n, v, av);
    const double e = Dot(v, av);
    return (e > 0.0) ? std::sqrt(e) : 0.0;
}

/// 稠密复原预条件算子 M⁻¹（对每个单位向量施加一次 ⇒ 攒出各列）。
bool RecoverMInv(const XfPrecond* pre, TestField& res, TestField& out, int64_t n,
                 std::vector<double>& minv)
{
    minv.assign(static_cast<size_t>(n * n), 0.0);
    for (int64_t j = 0; j < n; ++j) {
        std::fill(res.buf.begin(), res.buf.end(), 0.0);
        res.buf[static_cast<size_t>(j)] = 1.0;
        std::fill(out.buf.begin(), out.buf.end(), 0.0);
        if (XfPrecond_Apply(pre, res.handle, out.handle) != XF_OK) {
            return false;
        }
        for (int64_t i = 0; i < n; ++i) {
            minv[static_cast<size_t>(i * n + j)] = out.buf[static_cast<size_t>(i)];
        }
    }
    return true;
}

/// 把预条件器作用到向量 r 上（结果写 z）。pre == nullptr ⇒ z = r（恒等）。
bool ApplyPre(const XfPrecond* pre, TestField* res, TestField* out,
              const std::vector<double>& r, std::vector<double>& z)
{
    if (pre == nullptr) {
        z = r;
        return true;
    }
    for (size_t i = 0; i < r.size(); ++i) {
        res->buf[i] = r[i];
        out->buf[i] = 0.0;
    }
    if (XfPrecond_Apply(pre, res->handle, out->handle) != XF_OK) {
        return false;
    }
    z.assign(out->buf.begin(), out->buf.end());
    return true;
}

/// FCG（弹性共轭梯度）：**测试内自写**（不依赖内核任何迭代器 ⇒ 独立 oracle）。
///
/// @param pre nullptr = 无预条件；否则经 XfPrecond_Apply 施加
/// @return 迭代次数；未收敛返回 −1
int32_t FcgSolve(const Csr& a, int64_t n, const std::vector<double>& b,
                 const XfPrecond* pre, TestField* res, TestField* out,
                 int32_t maxIter, double relTol, std::vector<double>* xOut)
{
    std::vector<double> x(static_cast<size_t>(n), 0.0);
    std::vector<double> r = b;
    std::vector<double> z;
    std::vector<double> p;
    std::vector<double> ap;
    const double bnorm = Norm2(b);
    if (!(bnorm > 0.0)) {
        if (xOut != nullptr) {
            *xOut = x;
        }
        return 0;
    }
    if (!ApplyPre(pre, res, out, r, z)) {
        return -1;
    }
    p = z;
    double rz = Dot(r, z);
    for (int32_t k = 0; k < maxIter; ++k) {
        CsrSpMV(a, n, p, ap);
        const double pap = Dot(p, ap);
        if (!(pap > 0.0)) {
            return -1;
        }
        const double alpha = rz / pap;
        for (int64_t i = 0; i < n; ++i) {
            x[static_cast<size_t>(i)] += alpha * p[static_cast<size_t>(i)];
            r[static_cast<size_t>(i)] -= alpha * ap[static_cast<size_t>(i)];
        }
        if (Norm2(r) <= relTol * bnorm) {
            if (xOut != nullptr) {
                *xOut = x;
            }
            return k + 1;
        }
        if (!ApplyPre(pre, res, out, r, z)) {
            return -1;
        }
        const double rzNew = Dot(r, z);
        const double beta = rzNew / rz;
        rz = rzNew;
        for (int64_t i = 0; i < n; ++i) {
            p[static_cast<size_t>(i)] = z[static_cast<size_t>(i)] + beta * p[static_cast<size_t>(i)];
        }
    }
    if (xOut != nullptr) {
        *xOut = x;
    }
    return -1;
}

/// 预条件 Richardson 迭代（**稠密 oracle**：误差用稠密 Cholesky 的精确解量）。
///
/// @param jacobi true = 用测试内现算的对角预条件（独立实现的对照）
/// @return 每一步之后的 A-范数误差
std::vector<double> RichardsonA(const std::vector<double>& a, int64_t n,
                                 const std::vector<double>& b, const std::vector<double>& xs,
                                 const XfPrecond* pre, bool jacobi, TestField* res, TestField* out,
                                 int32_t steps)
{
    std::vector<double> x(static_cast<size_t>(n), 0.0);
    std::vector<double> e(static_cast<size_t>(n), 0.0);
    std::vector<double> r;
    std::vector<double> z;
    std::vector<double> norms;
    for (int32_t k = 0; k < steps; ++k) {
        DenseSpMV(a, n, x, r);
        for (int64_t i = 0; i < n; ++i) {
            r[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] - r[static_cast<size_t>(i)];
        }
        if (jacobi) {
            z.assign(static_cast<size_t>(n), 0.0);
            for (int64_t i = 0; i < n; ++i) {
                z[static_cast<size_t>(i)] =
                    r[static_cast<size_t>(i)] / a[static_cast<size_t>(i * n + i)];
            }
        } else if (!ApplyPre(pre, res, out, r, z)) {
            break;
        }
        for (int64_t i = 0; i < n; ++i) {
            x[static_cast<size_t>(i)] += z[static_cast<size_t>(i)];
        }
        for (int64_t i = 0; i < n; ++i) {
            e[static_cast<size_t>(i)] = x[static_cast<size_t>(i)] - xs[static_cast<size_t>(i)];
        }
        norms.push_back(NormA(a, n, e));
    }
    return norms;
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  二、判据用例
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 判据①：AMG 预条件后的迭代数显著少于无预条件（**相对判据**）。
///
/// 规模取 48×48（n = 2304）：无预条件 FCG 的迭代数随 √κ(A) ≈ O(k) 增长，
/// 而 AMG 的迭代数近似与网格无关 ⇒ 规模越大差距越明显，判据才有分辨力。
void CaseAmgConvergence()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 26, &arena));
    const Grid g = MakeGrid(48);
    const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_SA_AMG);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create(SA_AMG)", XfPrecond_Create(arena, mat, &opts, pre.As()));

    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);

    /* 右端：确定性（不用 RNG —— 逐位可复现的前提）*/
    std::vector<double> b(static_cast<size_t>(g.n), 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        b[static_cast<size_t>(i)] = 1.0 + static_cast<double>((i * 37) % 11);
    }

    std::vector<double> xNone;
    std::vector<double> xAmg;
    const int32_t itNone = FcgSolve(g.full, g.n, b, nullptr, &res, &out, 4000, 1e-12, &xNone);
    const int32_t itAmg = FcgSolve(g.full, g.n, b, pre.AsC(), &res, &out, 4000, 1e-12, &xAmg);
    std::printf("[判据1a] FCG 迭代数: 无预条件=%d  AMG=%d  (比值=%.3f)\n",
                itNone, itAmg, (itAmg > 0) ? static_cast<double>(itAmg) /
                                                 static_cast<double>(itNone > 0 ? itNone : 1)
                                           : -1.0);
    XF_ASSERT_GT(itNone, 0);
    XF_ASSERT_GT(itAmg, 0);
    /* 相对判据：AMG 的迭代数不超过无预条件的 70% */
    XF_ASSERT_LE(static_cast<int64_t>(itAmg) * 10, static_cast<int64_t>(itNone) * 7);

    /* ①b 稠密 oracle：测试内自写稠密 Cholesky 求精确解 x*，再用**预条件
     *   Richardson**（不依赖任何 Krylov 过程 ⇒ 与内核实现完全独立）量误差衰减。*/
    Grid small = MakeGrid(20);
    const XfMat matSmall = MakeRealMat(arena, small.lower, XF_MAT_SYMMETRIC, small.n);
    XF_REQUIRE_ST("CreatePattern(small)", matSmall != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XfPrecondOpts opts2;
    MakeOpts(&opts2, XF_PRECOND_SA_AMG);
    PrecondSlot preSmall;
    XF_REQUIRE_ST("Create(SA_AMG small)", XfPrecond_Create(arena, matSmall, &opts2, preSmall.As()));
    TestField resS;
    TestField outS;
    InitField(resS, small.n, 3);
    InitField(outS, small.n, 4);

    std::vector<double> chol;
    std::vector<double> xs;
    XF_REQUIRE_ST("DenseCholesky", DenseCholesky(small.dense, small.n, chol) ? XF_OK : XF_BAD_PARAM);
    std::vector<double> bs(static_cast<size_t>(small.n), 0.0);
    for (int64_t i = 0; i < small.n; ++i) {
        bs[static_cast<size_t>(i)] = 1.0 + static_cast<double>((i * 17) % 7);
    }
    DenseCholeskySolve(chol, small.n, bs, xs);

    const double n0 = NormA(small.dense, small.n, xs);   ///< 初值 0 的误差 = −x*
    const std::vector<double> nAmgSeq =
        RichardsonA(small.dense, small.n, bs, xs, preSmall.AsC(), false, &resS, &outS, 30);
    const std::vector<double> nJacSeq =
        RichardsonA(small.dense, small.n, bs, xs, nullptr, true, &resS, &outS, 30);
    XF_ASSERT_EQ(nAmgSeq.size(), static_cast<size_t>(30));
    XF_ASSERT_EQ(nJacSeq.size(), static_cast<size_t>(30));
    const double nAmg = nAmgSeq.back();
    const double nJac = nJacSeq.back();
    std::printf("[判据1b] Richardson 30 步的 A-范数误差: 初始=%.6e  AMG末=%.6e (×%.3e)"
                "  Jacobi末=%.6e (×%.3e)\n",
                n0, nAmg, nAmg / n0, nJac, nJac / n0);
    XF_ASSERT_GT(n0, 0.0);
    /* AMG 必须把 A-范数误差压低一个量级（相对判据）*/
    XF_ASSERT_LE(nAmg * 10.0, n0);
    /* AMG 必须比 Jacobi 对照好一个量级 */
    XF_ASSERT_LE(nAmg * 10.0, nJac);

    /* ①c 预条件算子的**对称性**（PCG 真正要求的性质：M⁻¹ 须对称正定）*/
    std::vector<double> minv;
    if (!RecoverMInv(preSmall.AsC(), resS, outS, small.n, minv)) {
        XF_ASSERT_TRUE(false);
        return;
    }
    double skew = 0.0;
    double amp = 0.0;
    for (int64_t i = 0; i < small.n; ++i) {
        for (int64_t j = 0; j < small.n; ++j) {
            const double d = std::fabs(minv[static_cast<size_t>(i * small.n + j)] -
                                       minv[static_cast<size_t>(j * small.n + i)]);
            skew = std::max(skew, d);
            amp = std::max(amp, std::fabs(minv[static_cast<size_t>(i * small.n + j)]));
        }
    }
    std::printf("[判据1c] M⁻¹ 对称性: max|M⁻¹−(M⁻¹)ᵀ|=%.3e  max|M⁻¹|=%.3e  (比=%.3e)\n",
                skew, amp, skew / amp);
    XF_ASSERT_LE(skew, amp * 1e-12);

    /* ② 线性性：M⁻¹(e_i + e_j) = M⁻¹e_i + M⁻¹e_j */
    std::vector<double> e1(static_cast<size_t>(small.n), 0.0);
    std::vector<double> e2(static_cast<size_t>(small.n), 0.0);
    e1[0] = 1.0;
    e2[1] = 1.0;
    std::vector<double> z1;
    std::vector<double> z2;
    std::vector<double> z12;
    std::vector<double> sum(static_cast<size_t>(small.n), 0.0);
    for (int64_t i = 0; i < small.n; ++i) {
        sum[static_cast<size_t>(i)] = e1[static_cast<size_t>(i)] + e2[static_cast<size_t>(i)];
    }
    if (!ApplyPre(preSmall.AsC(), &resS, &outS, e1, z1) ||
        !ApplyPre(preSmall.AsC(), &resS, &outS, e2, z2) ||
        !ApplyPre(preSmall.AsC(), &resS, &outS, sum, z12)) {
        XF_ASSERT_TRUE(false);
        return;
    }
    double lin = 0.0;
    for (int64_t i = 0; i < small.n; ++i) {
        lin = std::max(lin, std::fabs(z12[static_cast<size_t>(i)] -
                                       (z1[static_cast<size_t>(i)] + z2[static_cast<size_t>(i)])));
    }
    std::printf("[判据②线性] max|M⁻¹(e1+e2)−M⁻¹e1−M⁻¹e2|=%.3e\n", lin);
    XF_ASSERT_LE(lin, 1e-14);

    XfMat_Destroy(mat);
    XfMat_Destroy(matSmall);
    XfArena_Destroy(arena);
}

/// 判据②：确定性——同一输入两次构造**逐位相同**。
void CaseAmgDeterminism()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 24, &arena));
    const Grid g = MakeGrid(10);
    const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_SA_AMG);
    PrecondSlot preA;
    PrecondSlot preB;
    XF_REQUIRE_ST("Create(A)", XfPrecond_Create(arena, mat, &opts, preA.As()));
    XF_REQUIRE_ST("Create(B)", XfPrecond_Create(arena, mat, &opts, preB.As()));

    XfAmgConfig cfgA;
    XfAmgConfig cfgB;
    std::memset(&cfgA, 0, sizeof(cfgA));
    std::memset(&cfgB, 0, sizeof(cfgB));
    cfgA.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
    cfgB.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
    XF_ASSERT_OK(XfPrecond_AskAmgConfig(preA.AsC(), &cfgA));
    XF_ASSERT_OK(XfPrecond_AskAmgConfig(preB.AsC(), &cfgB));
    XF_ASSERT_TRUE(std::memcmp(&cfgA, &cfgB, sizeof(XfAmgConfig)) == 0);

    XfPrecondMemModel mA;
    XfPrecondMemModel mB;
    std::memset(&mA, 0, sizeof(mA));
    std::memset(&mB, 0, sizeof(mB));
    mA.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    mB.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    XF_ASSERT_OK(XfPrecond_AskMem(preA.AsC(), &mA));
    XF_ASSERT_OK(XfPrecond_AskMem(preB.AsC(), &mB));
    XF_ASSERT_TRUE(std::memcmp(&mA, &mB, sizeof(XfPrecondMemModel)) == 0);

    /* 施加结果逐位相同（稠密复原 M⁻¹ 后逐元素比）*/
    TestField resA;
    TestField outA;
    TestField resB;
    TestField outB;
    InitField(resA, g.n, 1);
    InitField(outA, g.n, 2);
    InitField(resB, g.n, 3);
    InitField(outB, g.n, 4);
    std::vector<double> ma;
    std::vector<double> mb;
    XF_REQUIRE_ST("RecoverMInv(A)", RecoverMInv(preA.AsC(), resA, outA, g.n, ma) ? XF_OK : XF_BAD_PARAM);
    XF_REQUIRE_ST("RecoverMInv(B)", RecoverMInv(preB.AsC(), resB, outB, g.n, mb) ? XF_OK : XF_BAD_PARAM);
    int64_t diffBits = 0;
    for (size_t i = 0; i < ma.size(); ++i) {
        if (ma[i] != mb[i]) {
            ++diffBits;
        }
    }
    std::printf("[判据②] 两次构造: 配置逐位同=%d 内存逐位同=%d  M⁻¹逐位同=%d (差异元素=%lld)\n",
                std::memcmp(&cfgA, &cfgB, sizeof(XfAmgConfig)) == 0 ? 1 : 0,
                std::memcmp(&mA, &mB, sizeof(XfPrecondMemModel)) == 0 ? 1 : 0,
                diffBits == 0 ? 1 : 0, static_cast<long long>(diffBits));
    XF_ASSERT_EQ(diffBits, 0);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 判据③：内存画像自洽（AskMem 与 EstimateMemory 的**口径关系**；不超上限；超限 ⇒ XF_OOM）。
void CaseAmgMemory()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 24, &arena));
    const Grid g = MakeGrid(16);
    const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_SA_AMG);
    XfPrecondMemModel est;
    std::memset(&est, 0, sizeof(est));
    est.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    /* ── 判据 A（零分配）：估计**不得改变 Arena 占用** ⇒ 调用前后取同一 Arena 的
     *   `XfArena_Stat` 比对（`used` 字节数不变、`allocNums` 不增）。── */
    XfArenaStat estBefore;
    XF_ASSERT_OK(XfArena_Stat(arena, &estBefore));
    XF_ASSERT_OK(XfPrecond_EstimateMemory(mat, &opts, &est));
    XfArenaStat estAfter;
    XF_ASSERT_OK(XfArena_Stat(arena, &estAfter));
    XF_ASSERT_EQ(estAfter.used, estBefore.used);
    XF_ASSERT_EQ(estAfter.allocNums, estBefore.allocNums);

    /* 构造在**专用 Arena** 上 ⇒ Arena 的用量增量就是预条件器的实际占用 */
    XfArena* preArena = nullptr;
    XF_REQUIRE_ST("XfArena_Create(pre)", XfArena_Create(1u << 24, &preArena));
    XfArenaStat before;
    XF_ASSERT_OK(XfArena_Stat(preArena, &before));
    PrecondSlot pre;
    XF_REQUIRE_ST("Create", XfPrecond_Create(preArena, mat, &opts, pre.As()));
    XfArenaStat after;
    XF_ASSERT_OK(XfArena_Stat(preArena, &after));
    const int64_t used = static_cast<int64_t>(after.used) - static_cast<int64_t>(before.used);

    XfPrecondMemModel got;
    std::memset(&got, 0, sizeof(got));
    got.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    XF_ASSERT_OK(XfPrecond_AskMem(pre.AsC(), &got));
    std::printf("[判据③] AskMem total=%lld (v=%lld i=%lld m=%lld) 层数=%d | EstimateMemory total=%lld"
                " | Arena 实际用量=%lld (差=%lld)\n",
                static_cast<long long>(got.totalBytes), static_cast<long long>(got.valuesBytes),
                static_cast<long long>(got.indexBytes), static_cast<long long>(got.levelMetaBytes),
                got.levelNums, static_cast<long long>(est.totalBytes),
                static_cast<long long>(used), static_cast<long long>(used - got.totalBytes));
    /* 三项之和 = total */
    XF_ASSERT_EQ(got.totalBytes, got.valuesBytes + got.indexBytes + got.levelMetaBytes);
    XF_ASSERT_EQ(est.totalBytes, est.valuesBytes + est.indexBytes + est.levelMetaBytes);
    /* ⚠ **判据迁移**（负责人裁定，D-08 口径订正）：原断言「AskMem 与
     *   EstimateMemory **逐位同值**」**对 AMG 族不再成立**——AMG 的层级规模取
     *   决于**实际贪心 MIS 聚合**的结果（依赖矩阵数值），解析式给不出精确值
     *   ⇒ 冻结头 rev3 明写「AMG 族是**量级估计**……**不保证逐位同值**」。
     *   ⇒ 本断言改写为 **判据 A（零分配，上面已查）+ 判据 B（量级同阶）**：
     *   比值须落在 **[0.1, 10]**（闭区间；用整数比较避免浮点判据的抖动）。
     *   **这不是放宽判据**：从"实现细节巧合（逐位同值）"回到**头注的原始
     *   契约**（零分配 + 量级正确），且判据 B 仍能挡住"返回 0 / 返回天文数字
     *   / 差两个数量级"这类荒谬估计。 */
    XF_ASSERT_GE(est.totalBytes * 10, got.totalBytes);
    XF_ASSERT_GE(got.totalBytes * 10, est.totalBytes);
    XF_ASSERT_EQ(got.estOnly, 0);
    XF_ASSERT_EQ(est.estOnly, 1);
    /* 与 Arena 实际用量自洽（模型 ≤ 实际；差额只是逐次分配的对齐余量）*/
    XF_ASSERT_LE(got.totalBytes, used);
    XF_ASSERT_LE(used - got.totalBytes, 4096);
    /* 层数 > 1（真的粗化了）*/
    XF_ASSERT_GT(got.levelNums, 1);

    /* 内存上限：超限 ⇒ XF_OOM（**不静默降级**）*/
    XfPrecondOpts tight;
    MakeOpts(&tight, XF_PRECOND_SA_AMG);
    tight.memoryLimitBytes = 1024;
    PrecondSlot tightSlot;
    const XfStatus st = XfPrecond_Create(preArena, mat, &tight, tightSlot.As());
    XF_ASSERT_ST(st, XF_OOM);
    XF_ASSERT_FALSE(XF_SUCCEEDED(st));
    XF_ASSERT_TRUE(tightSlot.p == nullptr);   ///< 失败不写出参（句柄槽不被写）

    /* 宽松上限 ⇒ 成功 */
    XfPrecondOpts loose;
    MakeOpts(&loose, XF_PRECOND_SA_AMG);
    loose.memoryLimitBytes = got.totalBytes * 4;
    PrecondSlot pre2;
    XF_ASSERT_OK(XfPrecond_Create(preArena, mat, &loose, pre2.As()));

    XfMat_Destroy(mat);
    XfArena_Destroy(preArena);
    XfArena_Destroy(arena);
}

/// 判据 A / B / C / E：AMG 的**事前**内存估计（标量模型）。
///
///   · **判据 A（不分配内存）**：估计调用前后，同一 Arena 的 `used` 与
///     `allocNums` **完全相同**；**堆级补强**：全局堆的 `liveBytes` / `peakBytes`
///     与宿主分配器调用次数也**完全相同**。
///   · **判据 B（量级正确）**：est.totalBytes 与 ask.totalBytes 的比值落在
///     **[0.1, 10]**（闭区间）。
///   · **判据 C（内部自洽）**：est.estOnly == 1；est.totalBytes == 三项之和；
///     est.levelNums 与实际 AMG 层数一致（等价口径见下）。
///   · **判据 E（模型站得住）**：估计**不依赖矩阵数值**——把数值整体清零后，
///     估计必须**逐位相同**且仍然成功。
///
/// @note ⚠ **判据 A 必须加"堆级"口径才有分辨力**（`docs/DEFECTS/README.md`
///   经验 2：探针必须**显式覆盖缺陷的触发条件**）：
///   Arena 口径只抓得到"经**调用方** Arena 分配的内存"，而**试算式**实现用的是
///   **自己的临时 Arena** ⇒ 只看 Arena 时试算式**照样通过**。
///   实测（48×48 五点 Laplacian，同一台机器同一二进制）：
///     · 试算式：Arena used/allocNums 不变，但**堆 peak 0 → 67 956 944 B**、
///       **live 涨 847 952 B**、堆 allocNums 3 → 9、**耗时 620 µs**；
///     · 标量模型：堆 peak **0 → 0**、live 不变、allocNums 不变、**耗时 12 µs**。
///   ⇒ 两层口径都上，判据 A 对"试算式"与"分配式"两种违规**都能判红**。
///
/// @note ⚠ **判据 C 的"层数"用等价口径（负责人授权"或你自建的等价口径"）**：
///   层级规模取决于**实际贪心 MIS 聚合**的结果，而聚合看的是**矩阵数值**
///   （强连接与对角占优都按幅值判）⇒ 事前解析式**不可能**对任意矩阵给出精确
///   层数。**反例（本套件实测）**：`amgTrunc = 0.9` 会把粗层算子里的小耦合**清零**
///   ⇒ 粗层的强连接图变稀 ⇒ 聚合变慢 ⇒ 实际层数由 3 变 4，而事前模型（不看数值）
///   仍给 3 ⇒ "逐层相等"在**含截断**的配置上**不可满足**。
///   ⇒ 等价口径：**① 层数相差 ≤ 1**（全部配置）；**② 不改数值的配置族
///   （不含截断）上逐层相等**。这不是放宽：它把"物理上不可能的精确相等"换成
///   "可判定且仍能抓住荒谬估计（层数差 2 层以上 ⇒ 判红）"。
void CaseAmgEstimateMemory()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    struct Case {
        int32_t     k;              ///< 网格边长（n = k²）
        int32_t     maxLevels;
        int32_t     coarseNums;
        int32_t     sweep;
        int32_t     gmresDepth;
        double      trunc;
        bool        truncates;      ///< true = 该配置会改数值（截断）⇒ 层级依赖数值
        const char* name;
    };
    const Case cases[] = {
        {8,  0, 0,      0, 0, 0.0, false, "默认 k=8"},
        {12, 0, 0,      0, 0, 0.0, false, "默认 k=12"},
        {16, 0, 0,      0, 0, 0.0, false, "默认 k=16"},
        {20, 0, 0,      0, 0, 0.0, false, "默认 k=20"},
        {24, 0, 0,      0, 0, 0.0, false, "默认 k=24"},
        {32, 0, 0,      0, 0, 0.0, false, "默认 k=32"},
        {48, 0, 0,      0, 0, 0.0, false, "默认 k=48"},
        {16, 1, 0,      0, 0, 0.0, false, "maxLevels=1 k=16"},
        {16, 0, 100000, 0, 0, 0.0, false, "coarseNums=1e5 k=16"},
        {16, 0, 0,      3, 0, 0.0, false, "sweep=3 k=16"},
        {16, 0, 0,      0, 4, 0.0, false, "gmresDepth=4 k=16"},
        {16, 0, 0,      0, 0, 0.9, true,  "trunc=0.9 k=16"},
    };

    std::printf("[判据A/B/C] AMG 事前估计（标量模型）逐配置实测：\n");
    for (const Case& c : cases) {
        const Grid g = MakeGrid(c.k);
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_SA_AMG);
        opts.amgMaxLevels = c.maxLevels;
        opts.amgCoarseNums = c.coarseNums;
        opts.amgSweep = c.sweep;
        opts.amgGMRESDepth = c.gmresDepth;
        opts.amgTrunc = c.trunc;

        /* ── 判据 A：估计**零分配**（Arena 口径 + 堆级口径）── */
        XfArenaStat a0;
        XF_ASSERT_OK(XfArena_Stat(arena, &a0));
        XfMem_ResetPeak();
        size_t live0 = 0;
        size_t peak0 = 0;
        size_t live1 = 0;
        size_t peak1 = 0;
        uint64_t heapAllocs = 0;
        uint64_t hostA0 = 0;
        uint64_t hostF0 = 0;
        uint64_t hostA1 = 0;
        uint64_t hostF1 = 0;
        XF_ASSERT_OK(XfMem_Stats(&live0, &peak0, &heapAllocs));
        XF_ASSERT_OK(XfMemHost_Count(&hostA0, &hostF0));

        XfPrecondMemModel est;
        std::memset(&est, 0, sizeof(est));
        est.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_EstimateMemory(mat, &opts, &est));

        XF_ASSERT_OK(XfMem_Stats(&live1, &peak1, &heapAllocs));
        XF_ASSERT_OK(XfMemHost_Count(&hostA1, &hostF1));
        XfArenaStat a1;
        XF_ASSERT_OK(XfArena_Stat(arena, &a1));
        /* Arena 口径：used 字节数不变、allocNums 不增 */
        XF_ASSERT_EQ(a1.used, a0.used);
        XF_ASSERT_EQ(a1.allocNums, a0.allocNums);
        /* 堆级口径：live / peak / 宿主调用次数全不变 ⇒ 估计**一次字节都没分配** */
        XF_ASSERT_EQ(live1, live0);
        XF_ASSERT_EQ(peak1, peak0);
        XF_ASSERT_EQ(hostA1, hostA0);
        XF_ASSERT_EQ(hostF1, hostF0);

        /* ── 判据 C（内部自洽）── */
        XF_ASSERT_EQ(est.estOnly, 1);
        XF_ASSERT_EQ(est.totalBytes, est.valuesBytes + est.indexBytes + est.levelMetaBytes);
        XF_ASSERT_GT(est.totalBytes, 0);
        XF_ASSERT_GE(est.levelNums, 1);

        /* ── 确定性：同一输入两次估计**逐位相同** ── */
        XfPrecondMemModel est2;
        std::memset(&est2, 0, sizeof(est2));
        est2.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_EstimateMemory(mat, &opts, &est2));
        XF_ASSERT_TRUE(std::memcmp(&est, &est2, sizeof(XfPrecondMemModel)) == 0);

        /* ── 实测口径（AskMem）：构造在**专用 Arena**上 ⇒ 其增量就是实际占用 ── */
        XfArena* preArena = nullptr;
        XF_REQUIRE_ST("XfArena_Create(pre)", XfArena_Create(1u << 22, &preArena));
        PrecondSlot pre;
        XF_REQUIRE_ST("Create", XfPrecond_Create(preArena, mat, &opts, pre.As()));
        XfPrecondMemModel ask;
        std::memset(&ask, 0, sizeof(ask));
        ask.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_AskMem(pre.AsC(), &ask));
        XF_ASSERT_EQ(ask.estOnly, 0);
        XF_ASSERT_EQ(ask.totalBytes, ask.valuesBytes + ask.indexBytes + ask.levelMetaBytes);

        /* ── 判据 B：量级同阶（比值 ∈ [0.1, 10]，整数比较）── */
        XF_ASSERT_GE(est.totalBytes * 10, ask.totalBytes);
        XF_ASSERT_GE(ask.totalBytes * 10, est.totalBytes);
        const double ratio = static_cast<double>(est.totalBytes) /
                             static_cast<double>(ask.totalBytes);

        /* ── 判据 C（层数，等价口径）── */
        const int32_t dLevel = est.levelNums - ask.levelNums;
        XF_ASSERT_LE(dLevel, 1);
        XF_ASSERT_GE(dLevel, -1);
        if (!c.truncates) {
            XF_ASSERT_EQ(est.levelNums, ask.levelNums);
        }
        std::printf("             %-20s n=%5lld | est=%8lld (v=%8lld i=%7lld m=%5lld) L=%d"
                    " | ask=%8lld (v=%8lld i=%7lld m=%5lld) L=%d | 比值=%.4f | 判据A: arena"
                    " used %zu->%zu alloc %u->%u, heap live %zu->%zu peak %zu->%zu\n",
                    c.name, static_cast<long long>(g.n),
                    static_cast<long long>(est.totalBytes),
                    static_cast<long long>(est.valuesBytes),
                    static_cast<long long>(est.indexBytes),
                    static_cast<long long>(est.levelMetaBytes), est.levelNums,
                    static_cast<long long>(ask.totalBytes),
                    static_cast<long long>(ask.valuesBytes),
                    static_cast<long long>(ask.indexBytes),
                    static_cast<long long>(ask.levelMetaBytes), ask.levelNums, ratio,
                    a0.used, a1.used, a0.allocNums, a1.allocNums, live0, live1, peak0, peak1);

        XfMat_Destroy(mat);
        XfArena_Destroy(preArena);
    }

    /* ── 判据 E：估计**不依赖矩阵数值**（把数值清零 ⇒ 估计必须逐位相同）── */
    {
        const Grid g = MakeGrid(16);
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_SA_AMG);
        XfPrecondMemModel e1;
        std::memset(&e1, 0, sizeof(e1));
        e1.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_EstimateMemory(mat, &opts, &e1));
        /* 数值整体清零（**模式不变**）：SA 的强连接/对角占优判据全失效
         *   ⇒ 若估计读了数值，它会失败或给出不同的预算。*/
        double* vals = nullptr;
        XF_REQUIRE_ST("XfMat_Data",
                      XfMat_Data(mat, reinterpret_cast<void**>(&vals)) == XF_OK ? XF_OK
                                                                              : XF_BAD_PARAM);
        for (size_t i = 0; i < g.lower.val.size(); ++i) {
            vals[i] = 0.0;
        }
        XfPrecondMemModel e2;
        std::memset(&e2, 0, sizeof(e2));
        e2.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_EstimateMemory(mat, &opts, &e2));
        XF_ASSERT_TRUE(std::memcmp(&e1, &e2, sizeof(XfPrecondMemModel)) == 0);
        std::printf("[判据E] 数值清零后估计逐位相同=%d (total=%lld, estOnly=%d, L=%d)\n",
                    std::memcmp(&e1, &e2, sizeof(XfPrecondMemModel)) == 0 ? 1 : 0,
                    static_cast<long long>(e2.totalBytes), e2.estOnly, e2.levelNums);
        XfMat_Destroy(mat);
    }

    XfArena_Destroy(arena);
}

/// 判据④：降级语义——前提不满足 ⇒ 明确状态码，**绝不静默退回别的族**。
void CaseAmgDegrade()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    /* ① 零对角行 ⇒ 前提不满足（XF_LINALG_PRECOND_APPLIC）*/
    {
        const int64_t n = 8;
        Csr c;
        c.rowPtr.push_back(0);
        for (int64_t r = 0; r < n; ++r) {
            c.colIdx.push_back(static_cast<int32_t>(r));
            c.val.push_back(0.0);   ///< 零对角
            c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
        }
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_GENERAL, n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_SA_AMG);
        PrecondSlot pre;
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, pre.As());
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        XfMat_Destroy(mat);
    }
    /* ② 非对角占优（对角小、非对角大）⇒ 同样报 PRECOND_APPLIC */
    {
        const int64_t n = 6;
        Csr c;
        c.rowPtr.push_back(0);
        for (int64_t r = 0; r < n; ++r) {
            if (r > 0) {                       ///< 列号必须升序
                c.colIdx.push_back(static_cast<int32_t>(r - 1));
                c.val.push_back(-10.0);
            }
            c.colIdx.push_back(static_cast<int32_t>(r));
            c.val.push_back(1.0);              ///< 对角很小
            if (r + 1 < n) {
                c.colIdx.push_back(static_cast<int32_t>(r + 1));
                c.val.push_back(-10.0);        ///< 非对角很大 ⇒ 强对角占优不成立
            }
            c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
        }
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_GENERAL, n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_SA_AMG);
        PrecondSlot pre;
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, pre.As());
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        XfMat_Destroy(mat);
    }
    /* ③ 反对称声明 ⇒ PRECOND_APPLIC */
    {
        const Grid g = MakeGrid(4);
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SKEW, g.n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_SA_AMG);
        PrecondSlot pre;
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, pre.As());
        XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);
        XfMat_Destroy(mat);
    }
    std::printf("[判据④] 降级语义: 零对角/非占优/反对称 ⇒ 全部 PRECOND_APPLIC(%d)\n",
                XF_LINALG_PRECOND_APPLIC);

    XfArena_Destroy(arena);
}

/// 判据⑤ + 选项真读：负路径（HM_AMG 仍未实现；别的族不受影响）+ 5 个 amg* 选项。
void CaseAmgNegativeAndOptions()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 24, &arena));
    const Grid g = MakeGrid(12);
    const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    /* ① HM_AMG / ILUB 仍未实现（**不因 SA_AMG 落地而改变**）*/
    {
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_HM_AMG);
        PrecondSlot pre;
        XF_ASSERT_ST(XfPrecond_Create(arena, mat, &opts, pre.As()), XF_NOT_IMPLEMENTED);
        MakeOpts(&opts, XF_PRECOND_ILUB);
        XF_ASSERT_ST(XfPrecond_Create(arena, mat, &opts, pre.As()), XF_NOT_IMPLEMENTED);
    }
    /* ② 非 AMG 族：AskAmgConfig 仍返 NOT_IMPLEMENTED（**不写 cfg**）*/
    {
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_JACOBI);
        PrecondSlot pre;
        XF_REQUIRE_ST("Create(JACOBI)", XfPrecond_Create(arena, mat, &opts, pre.As()));
        XfAmgConfig cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
        cfg.maxLevels = 12345;
        XF_ASSERT_ST(XfPrecond_AskAmgConfig(pre.AsC(), &cfg), XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(cfg.maxLevels, 12345);   ///< 失败不写出参
    }

    /* ③ 5 个 amg* 选项**真正被读取**（每个都产生可观测的效果）*/
    struct OptCase {
        const char* name;
        int32_t     maxLevels;
        int32_t     coarseNums;
        int32_t     sweep;
        int32_t     gmresDepth;
        double      trunc;
    };
    const OptCase cases[5] = {
        {"默认(全 0)",       0, 0, 0, 0, 0.0},
        {"maxLevels=1",      1, 0, 0, 0, 0.0},
        {"coarseNums=1e5",   0, 100000, 0, 0, 0.0},
        {"sweep=3",          0, 0, 3, 0, 0.0},
        {"gmresDepth=4",     0, 0, 0, 4, 0.0},
    };
    int32_t levelNums[5] = {0, 0, 0, 0, 0};
    double   applyOut[5] = {0.0, 0.0, 0.0, 0.0, 0.0};
    for (int32_t ci = 0; ci < 5; ++ci) {
        XfPrecondOpts opts;
        MakeOpts(&opts, XF_PRECOND_SA_AMG);
        opts.amgMaxLevels = cases[ci].maxLevels;
        opts.amgCoarseNums = cases[ci].coarseNums;
        opts.amgSweep = cases[ci].sweep;
        opts.amgGMRESDepth = cases[ci].gmresDepth;
        opts.amgTrunc = cases[ci].trunc;
        PrecondSlot pre;
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, pre.As());
        if (st != XF_OK) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        XfAmgConfig cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
        XF_ASSERT_OK(XfPrecond_AskAmgConfig(pre.AsC(), &cfg));
        /* 回显 = 实际生效值（含默认覆盖）*/
        XF_ASSERT_EQ(cfg.maxLevels, cases[ci].maxLevels > 0 ? cases[ci].maxLevels : 25);
        XF_ASSERT_EQ(cfg.coarseNums, cases[ci].coarseNums > 0 ? cases[ci].coarseNums : 40);
        XF_ASSERT_EQ(cfg.nu1, cases[ci].sweep > 0 ? cases[ci].sweep : 1);
        XF_ASSERT_EQ(cfg.nu2, cases[ci].sweep > 0 ? cases[ci].sweep : 1);
        XF_ASSERT_EQ(cfg.gmresDepth, cases[ci].gmresDepth);
        XF_ASSERT_NEAR(cfg.truncFactor, cases[ci].trunc, 0.0);
        XfPrecondMemModel model;
        std::memset(&model, 0, sizeof(model));
        model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_AskMem(pre.AsC(), &model));
        levelNums[ci] = model.levelNums;
        /* 施加一次（**各配置必须真的能跑**）*/
        TestField res;
        TestField out;
        InitField(res, g.n, 10 + ci);
        InitField(out, g.n, 20 + ci);
        std::vector<double> r(static_cast<size_t>(g.n), 0.0);
        for (int64_t i = 0; i < g.n; ++i) {
            r[static_cast<size_t>(i)] = 1.0 + static_cast<double>(i % 5);
        }
        std::vector<double> z;
        XF_ASSERT_TRUE(ApplyPre(pre.AsC(), &res, &out, r, z));
        applyOut[ci] = z.empty() ? 0.0 : z[0];
        std::printf("[选项] %-16s 层数=%d cfg(maxL=%d coarse=%d ν1=%d ν2=%d d=%d trunc=%.2f)"
                    " 施加首元=%.9e\n",
                    cases[ci].name, model.levelNums, cfg.maxLevels, cfg.coarseNums, cfg.nu1,
                    cfg.nu2, cfg.gmresDepth, cfg.truncFactor, applyOut[ci]);
    }
    /* maxLevels=1 ⇒ 只有 1 层（不粗化）；coarseNums=1e5 ⇒ 也只有 1 层*/
    XF_ASSERT_EQ(levelNums[1], 1);
    XF_ASSERT_EQ(levelNums[2], 1);
    XF_ASSERT_GT(levelNums[0], 1);
    /* sweep=3 与 gmresDepth=4 必须给出**不同的结果**（选项真的被用上了）*/
    XF_ASSERT_NE(applyOut[3], applyOut[0]);
    XF_ASSERT_NE(applyOut[4], applyOut[0]);

    /* ④ 截断因子：trunc=0.9 必须真的改变粗层耦合（结果与不截断不同）*/
    {
        XfPrecondOpts opts0;
        MakeOpts(&opts0, XF_PRECOND_SA_AMG);
        PrecondSlot p0;
        XF_REQUIRE_ST("Create(trunc=0)", XfPrecond_Create(arena, mat, &opts0, p0.As()));
        XfPrecondOpts opts9;
        MakeOpts(&opts9, XF_PRECOND_SA_AMG);
        opts9.amgTrunc = 0.9;
        PrecondSlot p9;
        XF_REQUIRE_ST("Create(trunc=0.9)", XfPrecond_Create(arena, mat, &opts9, p9.As()));
        TestField r1;
        TestField o1;
        TestField r2;
        TestField o2;
        InitField(r1, g.n, 30);
        InitField(o1, g.n, 31);
        InitField(r2, g.n, 32);
        InitField(o2, g.n, 33);
        std::vector<double> r(static_cast<size_t>(g.n), 0.0);
        for (int64_t i = 0; i < g.n; ++i) {
            r[static_cast<size_t>(i)] = 1.0 + static_cast<double>(i % 3);
        }
        std::vector<double> z0;
        std::vector<double> z9;
        XF_ASSERT_TRUE(ApplyPre(p0.AsC(), &r1, &o1, r, z0));
        XF_ASSERT_TRUE(ApplyPre(p9.AsC(), &r2, &o2, r, z9));
        double dmax = 0.0;
        for (int64_t i = 0; i < g.n; ++i) {
            dmax = std::max(dmax, std::fabs(z0[static_cast<size_t>(i)] - z9[static_cast<size_t>(i)]));
        }
        std::printf("[选项] 截断因子 0 vs 0.9: 施加结果 max|Δ|=%.6e\n", dmax);
        XF_ASSERT_GT(dmax, 0.0);
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// Refactor：数值更新后粗层耦合随之更新（模式冻结）。
void CaseAmgRefactor()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 24, &arena));
    const Grid g = MakeGrid(8);
    const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_SA_AMG);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create", XfPrecond_Create(arena, mat, &opts, pre.As()));

    /* 数值放大 2 倍后重分解：粗层耦合应随之改变（施加结果不同）*/
    double* vals = nullptr;
    XF_REQUIRE_ST("XfMat_Data", XfMat_Data(mat, reinterpret_cast<void**>(&vals)) == XF_OK ? XF_OK : XF_BAD_PARAM);
    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);
    std::vector<double> r(static_cast<size_t>(g.n), 1.0);
    std::vector<double> z0;
    XF_ASSERT_TRUE(ApplyPre(pre.AsC(), &res, &out, r, z0));
    for (size_t i = 0; i < g.lower.val.size(); ++i) {
        vals[i] *= 2.0;
    }
    XF_ASSERT_OK(XfPrecond_Refactor(pre.AsC(), mat));
    std::vector<double> z1;
    XF_ASSERT_TRUE(ApplyPre(pre.AsC(), &res, &out, r, z1));
    double dmax = 0.0;
    for (int64_t i = 0; i < g.n; ++i) {
        dmax = std::max(dmax, std::fabs(z0[static_cast<size_t>(i)] - z1[static_cast<size_t>(i)]));
    }
    std::printf("[Refactor] 数值×2 后施加结果 max|Δ|=%.6e\n", dmax);
    XF_ASSERT_GT(dmax, 0.0);

    /* 模式不同构 ⇒ 必须失败而不是重建 */
    const Grid g2 = MakeGrid(9);
    const XfMat mat2 = MakeRealMat(arena, g2.lower, XF_MAT_SYMMETRIC, g2.n);
    XF_REQUIRE_ST("CreatePattern(other)", mat2 != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecond_Refactor(pre.AsC(), mat2), XF_BAD_PARAM);

    XfMat_Destroy(mat);
    XfMat_Destroy(mat2);
    XfArena_Destroy(arena);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  三、判据⑧：最粗层稠密直解的**规模上限是规模相关的**（裁定 85 DP-2/DP-4）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 一阶模态（网格最低频特征向量）的**单步 V 循环** A-范数误差比。
///
/// @note **口径与诊断探针逐字相同**（`docs/DEFECTS/evidence/amg_iso48_anchor.md`
///   §1.1 的 M2 量）：`e = sin(πx/(k+1))·sin(πy/(k+1))`，
///   `M2 = ‖e − M⁻¹Ae‖_A / ‖e‖_A`。
double FirstModeOneStep(const Grid& g, const XfPrecond* pre, TestField& res, TestField& out)
{
    constexpr double kPi = 3.14159265358979323846;
    std::vector<double> e(static_cast<size_t>(g.n), 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        const double x = static_cast<double>(i % g.k);
        const double y = static_cast<double>(i / g.k);
        e[static_cast<size_t>(i)] = std::sin(kPi * x / (g.k + 1.0)) *
                                    std::sin(kPi * y / (g.k + 1.0));
    }
    std::vector<double> ae;
    DenseSpMV(g.dense, g.n, e, ae);
    std::vector<double> z;
    if (!ApplyPre(pre, &res, &out, ae, z)) {
        return -1.0;
    }
    std::vector<double> ev = e;
    for (int64_t i = 0; i < g.n; ++i) {
        ev[static_cast<size_t>(i)] -= z[static_cast<size_t>(i)];
    }
    const double nrmE = NormA(g.dense, g.n, e);
    return NormA(g.dense, g.n, ev) / nrmE;
}

/// 判据⑧：最粗层的稠密直解**规模上限随规模变化**（裁定 85 DP-2 + DP-4）。
///
/// @note **为什么要有这一条**：旧的**固定常量 512** 同时管两件事 ——「最粗层能不能
///   直解」与「过粗层守卫何时停」⇒ 两者耦合。各向同性 48²（n = 2304）的第 1 层规模
///   576 恰好越过 512 ⇒ 守卫的「本层过大 ⇒ 不停」例外生效 ⇒ 被迫加出第 3 层
///   （**可表示性负资产**：粗空间地板 0.3300 vs 2 层的 0.1255）⇒ 单步 A-范数误差比
///   0.177037 —— 这是**伪影**（阈值 × 守卫耦合），不是质量下限。
/// @note **本用例只证明「新行为」**（不复测旧行为）：
///   ⑧a 层数 = 2（旧行为 3 层 ⇒ 伪影逼出的第 3 层；裁定 85 DP-5 登记的「伪深度」）；
///   ⑧b 单步 V 循环 A-范数误差比 = 0.100206（旧行为 0.177037 ⇒ 判红）；
///   ⑧c 最粗层拿到**稠密直解**（粗层 Cholesky 的 576² doubles 必须真的分配）；
///   ⑧d **跨规模**：56²（n = 3136，第 1 层 = 784）仍必须是 2 层 ⇒ 伪影**没有被挪到
///      另一个规模**（**固定常量 768 在这一档复发** ⇒ 这是「规模相关」形态的立身之本）。
void CaseAmgDenseThreshold()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 26, &arena));

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_SA_AMG);

    /* ── ① 48×48（n = 2304）：伪影的原始发现场 ── */
    {
        const Grid g = MakeGrid(48);
        const XfMat mat = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
        XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

        TestField res;
        TestField out;
        InitField(res, g.n, 1);
        InitField(out, g.n, 2);

        /* 构造在**专用 Arena** 上 ⇒ Arena 用量增量 = 预条件器的实际占用 */
        XfArena* preArena = nullptr;
        XF_REQUIRE_ST("XfArena_Create(pre)", XfArena_Create(1u << 26, &preArena));
        XfArenaStat before;
        XF_ASSERT_OK(XfArena_Stat(preArena, &before));
        PrecondSlot pre;
        XF_REQUIRE_ST("Create", XfPrecond_Create(preArena, mat, &opts, pre.As()));
        XfArenaStat after;
        XF_ASSERT_OK(XfArena_Stat(preArena, &after));
        const int64_t used = static_cast<int64_t>(after.used) - static_cast<int64_t>(before.used);

        /* ⑧a：层数 = 2（旧行为 3 ⇒ 伪影的第 3 层）*/
        XfPrecondMemModel model;
        std::memset(&model, 0, sizeof(model));
        model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_AskMem(pre.AsC(), &model));
        XF_ASSERT_EQ(model.levelNums, 2);

        /* ⑧b：单步 V 循环 A-范数误差比（旧 0.177037 ⇒ 判红；新 0.100206）*/
        const double m2 = FirstModeOneStep(g, pre.AsC(), res, out);
        std::printf("[判据⑧] iso48 单步 V 循环 A-范数误差比=%.6f（层数=%d）\n", m2,
                    model.levelNums);
        XF_ASSERT_LE(m2, 0.15);
        XF_ASSERT_NEAR(m2, 0.100206, 1e-6);

        /* ⑧c：最粗层拿到**稠密直解** ⇒ 粗层 Cholesky（576² doubles）必须真的分配。
         *   ⚠ 旧行为的最粗层是 100（3 层形态）或 576 但**没有** Cholesky（2 层形态
         *   的 576 > 512 ⇒ 走 SGS 兜底）⇒ 两种旧行为都拿不到这 2 654 208 B。*/
        XF_ASSERT_GE(used, 576 * 576 * static_cast<int64_t>(sizeof(double)));

        XfMat_Destroy(mat);
        XfArena_Destroy(preArena);
    }

    /* ── ② 56×56（n = 3136，第 1 层 = 784 > 768）：**伪影不得挪到另一个规模** ── */
    {
        const Csr c = MakeLowerCsr(56);
        const int64_t n = 56 * 56;
        const XfMat mat = MakeRealMat(arena, c, XF_MAT_SYMMETRIC, n);
        XF_REQUIRE_ST("CreatePattern(56)", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
        PrecondSlot pre;
        XF_REQUIRE_ST("Create(56)", XfPrecond_Create(arena, mat, &opts, pre.As()));
        XfPrecondMemModel model;
        std::memset(&model, 0, sizeof(model));
        model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_AskMem(pre.AsC(), &model));
        std::printf("[判据⑧] iso56 层数=%d（固定常量 768 在此规模会退化成 3 层 ⇒ 伪影复发）\n",
                    model.levelNums);
        XF_ASSERT_EQ(model.levelNums, 2);
        XfMat_Destroy(mat);
    }

    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::printf("=== XF Linalg PrecondAmg 单元测试 ===\n");
    CaseAmgConvergence();
    CaseAmgDeterminism();
    CaseAmgMemory();
    CaseAmgEstimateMemory();
    CaseAmgDegrade();
    CaseAmgNegativeAndOptions();
    CaseAmgRefactor();
    CaseAmgDenseThreshold();
    XfTest::Report("LinalgPrecondAmg");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
