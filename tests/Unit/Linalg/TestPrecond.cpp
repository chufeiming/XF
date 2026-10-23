/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestPrecond.cpp
 *  模块:   tests / unit / linalg（预条件器）
 *  职责:   验收 Precond.h 冻结契约：7 个族入口 + USER vtable 通道 + 6 条判据
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **6 条判据逐条落到断言**：
 *        ① ILU(0) 在 10×10 五点 Laplacian 上 |A−M|_max ≤ 1e-12·|A|_max
 *           （A 取**预条件器实际消费的那一半**）+ **全存储读法的非退化判据**
 *        ② ILU(k)/ILUT/IC 各自可用；零对角行报明确状态码（不得 inf/NaN）
 *        ③ ILUB/HM_AMG 恒返回 XF_NOT_IMPLEMENTED（SA_AMG 已落地并另有更强判据）
 *        ④ USER 通道 build/apply 被调用且参数原样传递
 *        ⑤ 同一矩阵两次构造逐位相同
 *        ⑥ AskMem/AskAmgConfig/EstimateMemory 出参自洽
 *
 *      **M 怎么测**：因子是私有的（公共头只有不透明句柄），测试读不到 L/U。
 *      故 M 由**外部反演**得到：先用 Apply 把 M⁻¹ 的稠密表示攒出来（对每个单位
 *      向量施加一次），再稠密求逆得 M。这条路径不读私有状态，是**对拍**而非自证。
 *
 *      **A 取哪一半（裁定 D-04 §裁定 2）**：Sparse 存储契约是 XF_MAT_SYMMETRIC
 *      只存下三角，L2 一律"按存储的一半参与计算"（Oper.h 的 SpMV 约定），故
 *      判据 ① 的 A 取**预条件器实际消费的那一半**。该读法下 |A−M| = 0 是
 *      **数学恒等式**（下三角阵上 ILU(0) 的 U 只有对角 ⇒ M = L·U = A）⇒ 它
 *      检验的是分解过程本身，不是恒真式。⚠ 另立**非退化判据**排除"直接复制
 *      A"：同一矩阵的**全存储**（XF_MAT_GENERAL）读法上做 ILU(0)，要求
 *      `1e-6·|A_full| < |A_full − M_full| < 0.5·|A_full|`（上界排除"直接复制
 *      A"，下界排除"完全没做消元"）；对称补全读法**只作诊断打印**（不可满足，裁定 2.2-3）。
 *
 *      **对称声明 + ILU 族 ⇒ 构造期被拒**（D-08 裁定 33 ③ / 裁定 34 的 γ 门）：ILU 族
 *      **不读**对称性声明 ⇒ 判据 ① 的**数值口径一字未改**（同一份下三角存储 + 一般声明 ⇒ 分解逐位相同）⇒ 判据 ① 迁移。
 *
 *      **真矩阵从哪来**：**公共面**（Sparse.h 的两遍装配契约）：
 *      `XfMat_CreatePattern` → `XfMat_Data`（填数值）→ `XfMat_Assemble`。
 *      ⚠ 本套件**链接真 Sparse 层**（`xf_linalg`，其内含 `Linalg/Sparse/Csr.cpp`）
 *        ⇒ L2 内部缝 `XfCsr_PatternView` / `XfCsr_ValueView` 由 Sparse 层提供，
 *        本文件**不再有替身**（旧的替身块已整块删除，见 PRECOND-INT）。
 *        场取数走 Core/Field.h 的 XfField_BindData / XfField_ViewMut
 *        （ADR-0025 已落地，Core 层是验收命令的链接成员）。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond、linalg/sparse、core/mem、core/handle、core/field
 *  导出:   （测试文件无导出）
 *  不变量: 断言失败不中断套件（Assert.h 统一记账）
 *  线程:   non-thread-safe（测试串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（6 条判据 + USER 通道 + 内存模型自洽）
 *      2026-10-20  rev2  PRECOND-INT：删 Sparse 接缝替身块，改链接真 Sparse 层
 *                        并用公共面装配真矩阵；判据 ① 落地裁定 2（消费的那一半
 *                        + 全存储非退化判据）；补版本门 / 替换释放 / 复用符号
 *                        三个用例
 *      2026-10-20  rev3  PRECOND-APPLY-SHAPE：**新增**用例 8，钉住
 *                        `XfPrecond_Apply` 的长度/值型错配 ⇒ `XF_LINALG_SHAPE`
 *                        （`Precond.h` rev4 的失败矩阵；D-06 裁定 4 + D-08 裁定 16）。
 *                        ⚠ 本文件原先**没有任何**覆盖 Apply 错配码的断言 ⇒
 *                        这两条是**新增**；**其余既有断言一条未改**。
 *      2026-10-20  rev4  **ILU-SYM-GATE**（D-08 裁定 33 ③ / 裁定 34）：
 *                        用例 1 的「对称存储 + ILU0 ⇒ 构造成功」改成
 *                        **γ 门判据**（`Create` / `EstimateMemory` 两处都返
 *                        `XF_LINALG_PRECOND_APPLIC`，且**出参不改写**）；
 *                        判据 ①（|A−M| ≤ 1e-12·|A|）与**非退化判据**
 *                        （1e-6·|A| < |A−M| < 0.5·|A|）**一条未改**——前者
 *                        迁到「同一份下三角存储 + 一般声明」那条路（ILU 不读
 *                        声明 ⇒ 分解逐位相同），后者本就落在全存储读法上。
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

/// 前置条件失败即中止本用例（与 TestSparse.cpp 的 XF_REQUIRE_ST 同款）。
/// ⚠ 宏内含 `return`，只能用在返回 void 的用例函数体内。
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

/// 预条件器句柄槽位。
///
/// ⚠ 公共头里 `XfPrecond` 只有前向声明（不完整类型），调用方无法声明该类型
///   的对象；契约的形态是「调用方自备槽位 + 指针进出」，实现按字节写入槽位
///   （与 Linalg/Ordering 的 `OrdSlot` 同款做法，见 TestSparse.cpp）。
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

/// 由稠密表装配 CSR。`keepZero` = 真时保留值为 0 的非零位（用于造"零对角"）。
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

/// 5 点 Laplacian（k×k 网格）测试基：稠密对称阵 + 下三角存储 + 全存储。
struct Grid {
    int64_t              n = 0;
    std::vector<double>  dense;    ///< 稠密对称阵（诊断与对照用）
    Csr                  lower;    ///< XF_MAT_SYMMETRIC 存法（只存下三角）
    Csr                  full;     ///< XF_MAT_GENERAL 存法（全存储）
};

/// 造 5 点 Laplacian：对角 4、存在的邻居 −1（与 TestSparse.cpp 的基同款）。
Grid MakeGrid(int32_t k)
{
    Grid g;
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
    /* 下三角存储：只收 (r, c) 中 c ≤ r 的非零位；全存储：全部非零位*/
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

/// 用**公共面**造真矩阵（Sparse.h 的两遍装配契约）。
///   ① `XfMat_CreatePattern`：只建模式（行指针 + 列索引 + 对称性声明）；
///   ② `XfMat_Data`：取可写数值段，填数值；
///   ③ `XfMat_Assemble`：提交本域装配（domainNums = 1 ⇒ 域号只能是 0）。
/// @return 矩阵句柄；失败返回 XF_HANDLE_NULL。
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

/// 一个"场"：句柄 + 绑定给它的数据段（Core 层的 ADR-0025 通道）。
struct TestField {
    XfField             handle = XF_HANDLE_NULL;
    std::vector<double> buf;
};

/// 建场并绑定数据段。⚠ 绑定后**不得再搬动本对象**（指针会失效）。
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

/// 稠密求逆（Gauss-Jordan + 部分选主元）。就地：a 变成 a⁻¹。
bool InvertDense(std::vector<double>& a, int64_t n)
{
    std::vector<double> inv(static_cast<size_t>(n * n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        inv[static_cast<size_t>(i * n + i)] = 1.0;
    }
    for (int64_t k = 0; k < n; ++k) {
        int64_t piv = k;
        double best = std::fabs(a[static_cast<size_t>(k * n + k)]);
        for (int64_t i = k + 1; i < n; ++i) {
            const double v = std::fabs(a[static_cast<size_t>(i * n + k)]);
            if (v > best) {
                best = v;
                piv = i;
            }
        }
        if (best == 0.0) {
            return false;
        }
        if (piv != k) {
            for (int64_t j = 0; j < n; ++j) {
                std::swap(a[static_cast<size_t>(k * n + j)],
                          a[static_cast<size_t>(piv * n + j)]);
                std::swap(inv[static_cast<size_t>(k * n + j)],
                          inv[static_cast<size_t>(piv * n + j)]);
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
                inv[static_cast<size_t>(i * n + j)] -= f * inv[static_cast<size_t>(k * n + j)];
            }
        }
    }
    a.swap(inv);
    return true;
}

/// 反演 M 的稠密表示：先用 Apply 攒出 M⁻¹ 的各列，再稠密求逆。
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

/// 稠密矩阵的最大绝对值。
double DenseMaxAbs(const std::vector<double>& a)
{
    double mx = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        mx = std::max(mx, std::fabs(a[i]));
    }
    return mx;
}

/// |A − M|_max（两者的稠密表示之差的最大绝对值）。
double DiffMaxAbs(const std::vector<double>& a, const std::vector<double>& m, int64_t n)
{
    double mx = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double d = a[static_cast<size_t>(i * n + j)] - m[static_cast<size_t>(i * n + j)];
            mx = std::max(mx, std::fabs(d));
        }
    }
    return mx;
}

/// 稠密表示中"结构性非零元"的个数（|v| > eps）。
///
/// ⚠ **为什么要带阈值**：稠密 M 的零/非零**不是**因子结构的直接观测——消元的
///   舍入可能让一个本应抵消为 0 的项留下 1e-18 级残渣（结构未变，零/非零却
///   翻转）。判"位置集合是否被冻结"必须按**量级**计数，不能按严格零。
int64_t CountNonZero(const std::vector<double>& a, double eps)
{
    int64_t c = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::fabs(a[i]) > eps) {
            ++c;
        }
    }
    return c;
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  二、用例
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 用例 0：NONE 与 JACOBI 两个族（基准族 + 兜底族）。
void CaseNoneJacobi()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_ASSERT_TRUE(mat != XF_HANDLE_NULL);

    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);
    for (int64_t i = 0; i < g.n; ++i) {
        res.buf[static_cast<size_t>(i)] = 1.0 + static_cast<double>(i);
    }

    /* NONE：z ← r（恒等）*/
    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_NONE, 0);
    PrecondSlot none;
    XF_REQUIRE_ST("Create(NONE)", XfPrecond_Create(arena, mat, &opts, none.As()));
    XF_ASSERT_OK(XfPrecond_Apply(none.AsC(), res.handle, out.handle));
    for (int64_t i = 0; i < g.n; ++i) {
        XF_ASSERT_NEAR(out.buf[static_cast<size_t>(i)], res.buf[static_cast<size_t>(i)], 0.0);
    }

    /* JACOBI：z ← D⁻¹ r*/
    MakeOpts(&opts, XF_PRECOND_JACOBI, 0);
    PrecondSlot jac;
    XF_REQUIRE_ST("Create(JACOBI)", XfPrecond_Create(arena, mat, &opts, jac.As()));
    XF_ASSERT_OK(XfPrecond_Apply(jac.AsC(), res.handle, out.handle));
    for (int64_t i = 0; i < g.n; ++i) {
        const double d = g.dense[static_cast<size_t>(i * g.n + i)];
        XF_ASSERT_NEAR(out.buf[static_cast<size_t>(i)],
                       res.buf[static_cast<size_t>(i)] / d, 1e-14);
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 1（判据 ①）：ILU(0) 在 10×10 五点 Laplacian 上的 |A−M|_max。
///   A = **消费的那一半**（下三角存储）+ **全存储非退化判据**。
///
/// ⚠ **对称声明 + ILU 族 ⇒ 走「对称一致模式」**（D-10 裁定 210 ② · D-08 裁定
///   33 ③ / 34 的 **γ 门已被取代**）：对称**声明**的矩阵上，ILU 族改分解**完整
///   对称算子**（不是存储半边）⇒ M = L·D·Lᵀ ⇒ M⁻¹ **对称正定** ⇒ **可构造**
///   （`Create` / `EstimateMemory` 两处均返 `XF_OK`）。⇒ 判据 ①（|A−M|max 的
///   数值口径）**仍然只钉在一般声明**的 `matHalf` 上（那里是**经典模式** ⇒ 消费
///   的仍是存储半边 ⇒ 口径一字未改，实测 |A−M|max 仍为 0.000e+00）——**判据是
///   迁移，不是删除，也不是翻断言**。
void CaseIlu0Accuracy()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(10);          // 10×10 网格 ⇒ n = 100
    XF_ASSERT_EQ(g.n, static_cast<int64_t>(100));

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);

    /* ── 对称声明 + ILU0 ⇒ **可构造**（对称一致模式 · γ 门已被取代 · 裁定 210 ②）── */
    const XfMat matSym = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern(对称存储)", matSym != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    {
        /* ⚠ **判据随能力变严**：旧 γ 门断言「对称声明 ⇒ `Create` 与
         *   `EstimateMemory` 均返 `XF_LINALG_PRECOND_APPLIC`」**已作废**（D-08
         *   裁定 33 ③ / 34 的旧结论被 D-10 裁定 210 ② 取代）⇒ 新契约：**对称
         *   声明上的 ILU 族走对称一致模式**（完整对称算子 + M = L·D·Lᵀ ⇒ M⁻¹
         *   对称正定）⇒ **可构造**；且**选型期与构造期同口径**（成对性：预算算
         *   得出 ⇒ 构造也成立）⇒ "预算算得出、构造却失败"的诊断推迟**不再发生**。*/
        int64_t guard = 0x5A5A5A5A;
        XfPrecond* guardSlot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
        XF_ASSERT_OK(XfPrecond_Create(arena, matSym, &opts, guardSlot));
        XF_ASSERT_TRUE(guard != 0x5A5A5A5A);                // 出参**已被改写**（构造成功）
        /* 选型期**同口径**（与 Create 成对；否则"预算算得出、构造却失败"）*/
        XfPrecondMemModel est;
        std::memset(&est, 0, sizeof(est));
        est.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        est.totalBytes = 0x5A5A5A5A;                        // 哨兵：成功后必被改写
        XF_ASSERT_OK(XfPrecond_EstimateMemory(matSym, &opts, &est));
        XF_ASSERT_TRUE(est.totalBytes != 0x5A5A5A5A);       // 出参已被改写（估算成功）
        /* ⚠ **预算与实测逐位同值**（ILU 族的估算是**解析式** ⇒ 与 `AskMem`
         *   逐位同值；对称一致模式的容量按**完整对称算子**计 ⇒ 两侧同口径）*/
        XfPrecondMemModel actual;
        std::memset(&actual, 0, sizeof(actual));
        actual.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_OK(XfPrecond_AskMem(guardSlot, &actual));
        XF_ASSERT_EQ(actual.totalBytes, est.totalBytes);
    }

    /* 读法 A：下三角存储（**一般声明**）——判据 ① 的断言对象
     *   ⚠ 存储与上面「对称声明」那条**逐位相同**（同一份 `g.lower`）⇒
     *     ILU 分解逐位相同 ⇒ |A−M| 的判据上限与实测值**一字未改**。*/
    const XfMat matHalf = MakeRealMat(arena, g.lower, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern(下三角存储)", matHalf != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create(ILU0, 下三角存储)",
                  XfPrecond_Create(arena, matHalf, &opts, pre.As()));

    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);

    std::vector<double> mSym;
    XF_REQUIRE_ST("RecoverM(下三角存储)",
                  RecoverM(pre.AsC(), res, out, g.n, mSym) ? XF_OK : XF_BAD_PARAM);

    /* A = 消费的那一半（下三角；上三角按 0）*/
    std::vector<double> aHalf(static_cast<size_t>(g.n * g.n), 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            aHalf[static_cast<size_t>(i * g.n + j)] = g.dense[static_cast<size_t>(i * g.n + j)];
        }
    }
    const double aMax = DenseMaxAbs(aHalf);
    const double errHalf = DiffMaxAbs(aHalf, mSym, g.n);
    std::printf("[判据1] 读法A(下三角存储消费的那一半): |A-M|max=%.3e  |A|max=%.3e  界=%.3e\n",
                errHalf, aMax, 1e-12 * aMax);
    XF_ASSERT_TRUE(errHalf <= 1e-12 * aMax);

    /* 诊断：读法 B（把 M 当作对称阵的近似 ⇒ 与对称补全比）——**只打印，不作判据**
       （裁定 2.2 第 3 条：该读法在 1e-12 界下数学上不可满足）*/
    const double errSym = DiffMaxAbs(g.dense, mSym, g.n);
    std::printf("[判据1] 诊断: 对称补全读法 |A_full-M|max=%.3e  (比值 %.3e)\n",
                errSym, errSym / aMax);

    /* 读法 C（全存储的同一矩阵上做 ILU(0)）——**正式非退化判据**（裁定 2.3）*/
    const XfMat matFull = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern(全存储)", matFull != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    PrecondSlot preFull;
    XF_REQUIRE_ST("Create(ILU0, 全存储)",
                  XfPrecond_Create(arena, matFull, &opts, preFull.As()));
    std::vector<double> mFull;
    XF_REQUIRE_ST("RecoverM(全存储)",
                  RecoverM(preFull.AsC(), res, out, g.n, mFull) ? XF_OK : XF_BAD_PARAM);
    const double errFull = DiffMaxAbs(g.dense, mFull, g.n);
    const double fullMax = DenseMaxAbs(g.dense);
    std::printf("[判据1] 非退化判据(全存储 ILU(0)): |A_full-M|max=%.3e  "
                "下界=%.3e  上界=%.3e  (比值 %.3e)\n",
                errFull, 1e-6 * fullMax, 0.5 * fullMax, errFull / fullMax);
    /* 上界排除"直接复制 A"（|A−M| 恒 0）；下界排除"完全没做消元"*/
    XF_ASSERT_TRUE(errFull > 1e-6 * fullMax);
    XF_ASSERT_TRUE(errFull < 0.5 * fullMax);

    XfMat_Destroy(matSym);
    XfMat_Destroy(matHalf);
    XfMat_Destroy(matFull);
    XfArena_Destroy(arena);
}

/// 用例 2（判据 ②）：ILU(k)/ILUT/IC 各自可用；零对角行报明确状态码。
void CaseIluFamilies()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(6);
    const XfMat matSym = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    const XfMat matFull = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern(对称存储)", matSym != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XF_REQUIRE_ST("CreatePattern(全存储)", matFull != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);
    for (int64_t i = 0; i < g.n; ++i) {
        res.buf[static_cast<size_t>(i)] = 1.0 + 0.5 * static_cast<double>(i);
    }

    /* ILU(k)：k = 2 */
    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILUK, 2);
    PrecondSlot iluk;
    const XfStatus stIluk = XfPrecond_Create(arena, matFull, &opts, iluk.As());
    XF_REQUIRE_ST("Create(ILUK)", stIluk);
    XF_ASSERT_OK(XfPrecond_Apply(iluk.AsC(), res.handle, out.handle));
    for (int64_t i = 0; i < g.n; ++i) {
        XF_ASSERT_TRUE(std::isfinite(out.buf[static_cast<size_t>(i)]));
    }

    /* ILUT：填充上限 5 + 显式幅值门限 */
    MakeOpts(&opts, XF_PRECOND_ILUT, 5);
    opts.iluDropL = 1e-12;
    opts.iluDropU = 1e-12;
    PrecondSlot ilut;
    const XfStatus stIlut = XfPrecond_Create(arena, matFull, &opts, ilut.As());
    XF_REQUIRE_ST("Create(ILUT)", stIlut);
    XF_ASSERT_OK(XfPrecond_Apply(ilut.AsC(), res.handle, out.handle));
    for (int64_t i = 0; i < g.n; ++i) {
        XF_ASSERT_TRUE(std::isfinite(out.buf[static_cast<size_t>(i)]));
    }

    /* IC（对称存储：只存下三角即其下半部）*/
    MakeOpts(&opts, XF_PRECOND_IC, 0);
    PrecondSlot ic;
    const XfStatus stIc = XfPrecond_Create(arena, matSym, &opts, ic.As());
    XF_REQUIRE_ST("Create(IC)", stIc);
    XF_ASSERT_OK(XfPrecond_Apply(ic.AsC(), res.handle, out.handle));
    for (int64_t i = 0; i < g.n; ++i) {
        XF_ASSERT_TRUE(std::isfinite(out.buf[static_cast<size_t>(i)]));
    }

    /* IC 用在非对称矩阵上 ⇒ 前提不满足（PRECOND_APPLIC）*/
    PrecondSlot icBad;
    XF_ASSERT_ST(XfPrecond_Create(arena, matFull, &opts, icBad.As()),
                 XF_LINALG_PRECOND_APPLIC);

    /* 零对角：① 结构性缺对角 ② 对角位在但值为 0 —— 都报明确状态码，
       且**失败不写出参**（出参槽位保持原值）*/
    std::vector<double> dense0(9, 0.0);
    dense0[1] = 1.0;
    dense0[3] = 1.0;
    dense0[4] = 2.0;
    dense0[8] = 4.0;
    const Csr c0 = FromDense(dense0, 3, false);          // 缺对角
    const XfMat mat0 = MakeRealMat(arena, c0, XF_MAT_GENERAL, 3);
    XF_REQUIRE_ST("CreatePattern(缺对角)", mat0 != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);
    int64_t guard = 0x5A5A5A5A;
    XfPrecond* guardSlot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
    XF_ASSERT_ST(XfPrecond_Create(arena, mat0, &opts, guardSlot),
                 XF_LINALG_PRECOND_APPLIC);
    XF_ASSERT_EQ(guard, 0x5A5A5A5A);                          // 出参未被改写

    const Csr c1 = FromDense(dense0, 3, true);           // 对角位在、值为 0
    const XfMat mat1 = MakeRealMat(arena, c1, XF_MAT_GENERAL, 3);
    XF_REQUIRE_ST("CreatePattern(零值对角)", mat1 != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecond_Create(arena, mat1, &opts, guardSlot),
                 XF_LINALG_PRECOND_APPLIC);
    XF_ASSERT_EQ(guard, 0x5A5A5A5A);

    /* JACOBI 遇零对角同样报明确状态码（不产生 inf/NaN）*/
    MakeOpts(&opts, XF_PRECOND_JACOBI, 0);
    XF_ASSERT_ST(XfPrecond_Create(arena, mat1, &opts, guardSlot),
                 XF_LINALG_PRECOND_APPLIC);
    XF_ASSERT_EQ(guard, 0x5A5A5A5A);

    std::printf("[判据2] ILUK=%d ILUT=%d IC=%d | 缺对角=%d 零值对角=%d JACOBI零对角=%d"
                " (PRECOND_APPLIC=%d, OK=%d)\n",
                static_cast<int>(stIluk), static_cast<int>(stIlut), static_cast<int>(stIc),
                XF_LINALG_PRECOND_APPLIC, XF_LINALG_PRECOND_APPLIC,
                XF_LINALG_PRECOND_APPLIC, XF_LINALG_PRECOND_APPLIC, XF_OK);

    XfMat_Destroy(mat0);
    XfMat_Destroy(mat1);
    XfMat_Destroy(matSym);
    XfMat_Destroy(matFull);
    XfArena_Destroy(arena);
}

/// 用例 3（判据 ③）：ILUB / SA_AMG / HM_AMG 恒返回 XF_NOT_IMPLEMENTED。
void CaseNotImplemented()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    /* ⚠ **SA_AMG 已于 2026-10-20 落地**（真实现，见 src/Linalg/Precond/Precond.cpp
     *   的 AMG 段与 tests/Unit/Linalg/TestPrecondAmg.cpp）⇒ 它不再是"未实现族"，
     *   本判据不再覆盖它。**这不是放宽判据**：SA_AMG 的行为由**更强**的判据覆盖
     *   ——构造必须成功、5 个 amg* 选项必须真被读取（G10 登记 15→10）、
     *   Apply 必须真实生效（迭代数下降 + M⁻¹ 对称性 + 稠密 oracle 独立复现）。
     *   本判据继续覆盖 ILUB / HM_AMG 两个仍未落地的族：
     *   "未实现族必须**大声**报 NOT_IMPLEMENTED，绝不静默退回其它族"。*/
    const XfPrecondKind kinds[2] = {XF_PRECOND_ILUB, XF_PRECOND_HM_AMG};
    int32_t code[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        XfPrecondOpts opts;
        MakeOpts(&opts, kinds[i], 0);
        int64_t guard = 0x5A5A5A5A;
        XfPrecond* guardSlot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, guardSlot);
        code[i] = static_cast<int32_t>(st);
        XF_ASSERT_ST(st, XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(guard, 0x5A5A5A5A);                      // 失败不写出参
        XF_ASSERT_FALSE(XF_SUCCEEDED(st));                // MILD 失败码不是成功

        XfPrecondMemModel model;
        std::memset(&model, 0, sizeof(model));
        model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_ST(XfPrecond_EstimateMemory(mat, &opts, &model), XF_NOT_IMPLEMENTED);
    }
    std::printf("[判据3] ILUB=%d HM_AMG=%d (NOT_IMPLEMENTED=%d)\n",
                code[0], code[1], XF_NOT_IMPLEMENTED);

    /* 内建族的 vtable 恒可查（不需区分"有实现"与"没实现"）*/
    for (int i = 0; i < 2; ++i) {
        const XfPrecondVtable* vt = nullptr;
        XF_ASSERT_OK(XfPrecond_AskVtable(kinds[i], &vt));
        XF_ASSERT_TRUE(vt != nullptr);
        XF_ASSERT_EQ(vt->kind, static_cast<int32_t>(kinds[i]));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// USER 族的回调痕迹（记录"原样传递"的参数）。
struct UserTrace {
    int32_t buildCount = 0;
    int32_t applyCount = 0;
    int32_t refactorCount = 0;
    int32_t memCount = 0;
    int32_t releaseCount = 0;    ///< release 槽被调用的次数
    void*   ctx = nullptr;
    void*   releasedCtx = nullptr;   ///< release 被调用时传入的 ctx
    XfMat   mat = XF_HANDLE_NULL;
    const XfPrecondOpts* opts = nullptr;
    XfField residual = XF_HANDLE_NULL;
    XfField out = XF_HANDLE_NULL;
    int64_t memBytes = 0;
};

UserTrace& Trace()
{
    static UserTrace t;
    return t;
}

int32_t UserBuild(void* ctx, XfMat mat, const XfPrecondOpts* opts)
{
    UserTrace& t = Trace();
    t.buildCount += 1;
    t.ctx = ctx;
    t.mat = mat;
    t.opts = opts;
    return XF_OK;
}

int32_t UserApply(void* ctx, XfField residual, XfField out)
{
    UserTrace& t = Trace();
    t.applyCount += 1;
    t.ctx = ctx;
    t.residual = residual;
    t.out = out;
    return XF_OK;
}

int32_t UserRefactor(void* ctx, XfMat mat)
{
    UserTrace& t = Trace();
    t.refactorCount += 1;
    t.ctx = ctx;
    t.mat = mat;
    return XF_OK;
}

int64_t UserMem(const void* ctx)
{
    UserTrace& t = Trace();
    t.memCount += 1;
    t.ctx = const_cast<void*>(ctx);       // ⚠ ctx 是 const void*；仅记录，不改写
    return 4096;
}

/// 释放槽：替换 vtable 时被调用一次（用户实现的私有上下文交还）。
void UserRelease(void* ctx)
{
    UserTrace& t = Trace();
    t.releaseCount += 1;
    t.releasedCtx = ctx;
}

/// 本层实现的 vtable 契约版本（与 structSize 构成双版本门）。
constexpr int32_t kVtableVersion = 1;

/// 用例 4（判据 ④）：USER 通道 build/apply 被调用且参数原样传递。
///   兼验**版本门**：版本号不符 ⇒ XF_BAD_PARAM 且注册表不变。
void CaseUserChannel()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    int32_t userCtx = 0;                  // 用户私有上下文的**地址**
    XfPrecondVtable vt;
    std::memset(&vt, 0, sizeof(vt));
    vt.structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
    vt.version = kVtableVersion;
    vt.kind = XF_PRECOND_USER;
    vt.ctx = &userCtx;
    vt.build = UserBuild;
    vt.apply = UserApply;
    vt.refactor = UserRefactor;
    vt.memBytes = UserMem;
    vt.release = UserRelease;

    XF_REQUIRE_ST("RegisterVtable", XfPrecond_RegisterVtable(&vt));
    XF_ASSERT_EQ(Trace().releaseCount, 0);      // 首次登记不释放（无旧表）

    /* 版本门：未来版本 / 更旧的版本 ⇒ XF_BAD_PARAM，且**注册表不变** */
    XfPrecondVtable vtBad = vt;
    vtBad.version = kVtableVersion + 1;
    XF_ASSERT_ST(XfPrecond_RegisterVtable(&vtBad), XF_BAD_PARAM);
    vtBad.version = kVtableVersion - 1;
    XF_ASSERT_ST(XfPrecond_RegisterVtable(&vtBad), XF_BAD_PARAM);
    XF_ASSERT_EQ(Trace().releaseCount, 0);      // 被拒的登记不触发放放

    /* USER 族登记后恒可查，且拿到的是登记的那张表 */
    const XfPrecondVtable* got = nullptr;
    XF_ASSERT_OK(XfPrecond_AskVtable(XF_PRECOND_USER, &got));
    XF_ASSERT_TRUE(got != nullptr);
    XF_ASSERT_TRUE(got->build == UserBuild);
    XF_ASSERT_EQ(got->version, kVtableVersion);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_USER, 0);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create(USER)", XfPrecond_Create(arena, mat, &opts, pre.As()));

    /* build 被调用，且参数原样传递 */
    const UserTrace& tr = Trace();
    XF_ASSERT_EQ(tr.buildCount, 1);
    XF_ASSERT_TRUE(tr.ctx == &userCtx);
    XF_ASSERT_TRUE(tr.mat == mat);
    XF_ASSERT_TRUE(tr.opts == &opts);

    /* apply 被调用，且两个场句柄原样传递 */
    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);
    XF_REQUIRE_ST("Apply(USER)", XfPrecond_Apply(pre.AsC(), res.handle, out.handle));
    XF_ASSERT_EQ(tr.applyCount, 1);
    XF_ASSERT_TRUE(tr.ctx == &userCtx);
    XF_ASSERT_TRUE(tr.residual == res.handle);
    XF_ASSERT_TRUE(tr.out == out.handle);

    /* refactor 槽（可选）也被调用，矩阵句柄原样传递 */
    XF_REQUIRE_ST("Refactor(USER)", XfPrecond_Refactor(pre.AsC(), mat));
    XF_ASSERT_EQ(tr.refactorCount, 1);
    XF_ASSERT_TRUE(tr.mat == mat);

    /* 内存自报槽被叠加进 AskMem */
    XfPrecondMemModel model;
    std::memset(&model, 0, sizeof(model));
    model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    XF_REQUIRE_ST("AskMem(USER)", XfPrecond_AskMem(pre.AsC(), &model));
    XF_ASSERT_EQ(tr.memCount, 1);
    XF_ASSERT_EQ(model.valuesBytes, static_cast<int64_t>(4096));
    XF_ASSERT_EQ(model.totalBytes,
                 model.valuesBytes + model.indexBytes + model.levelMetaBytes);

    std::printf("[判据4] build=%d apply=%d refactor=%d | ctx原样=%d mat原样=%d opts原样=%d"
                " 场句柄原样=%d | 版本门(未来/更旧)=%d/%d\n",
                tr.buildCount, tr.applyCount, tr.refactorCount,
                tr.ctx == &userCtx ? 1 : 0, tr.mat == mat ? 1 : 0, tr.opts == &opts ? 1 : 0,
                (tr.residual == res.handle && tr.out == out.handle) ? 1 : 0,
                XF_BAD_PARAM, XF_BAD_PARAM);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 4b：**替换路径的释放**（同族重注册 ⇒ 旧 vtable 的 release 被调一次）。
void CaseUserVtableReplace()
{
    int32_t ctxNew = 0;
    XfPrecondVtable vt2;
    std::memset(&vt2, 0, sizeof(vt2));
    vt2.structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
    vt2.version = kVtableVersion;
    vt2.kind = XF_PRECOND_USER;
    vt2.ctx = &ctxNew;
    vt2.build = UserBuild;
    vt2.apply = UserApply;
    vt2.release = UserRelease;

    const int32_t before = Trace().releaseCount;
    XF_REQUIRE_ST("RegisterVtable(替换)", XfPrecond_RegisterVtable(&vt2));
    XF_ASSERT_EQ(Trace().releaseCount, before + 1);   // 旧表的 release 恰好一次
    XF_ASSERT_TRUE(Trace().releasedCtx != &ctxNew);   // 释放的是**旧** ctx

    /* 替换后查到的是新表 */
    const XfPrecondVtable* got = nullptr;
    XF_ASSERT_OK(XfPrecond_AskVtable(XF_PRECOND_USER, &got));
    XF_ASSERT_TRUE(got != nullptr);
    XF_ASSERT_TRUE(got->ctx == &ctxNew);

    std::printf("[判据4b] 替换释放: release 调用次数 %d→%d（释放的是旧 ctx=%d）\n",
                before, Trace().releaseCount, Trace().releasedCtx != nullptr ? 1 : 0);
}

/// 用例 4c：**复用符号**（`opts->reuseSymbolic == 1`）：Refactor 复用位置集合、
///   只更新数值；位置冻结 ⇒ 数值整体缩放时结果随之缩放且结构不变。
void CaseReuseSymbolic()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(6);
    /* A'：同一模式，数值整体缩小 1e-3 ⇒ 全量重算路径下 ILUT 的幅值门限会
       **丢掉** U 的非对角元（|u| ~ 1e-3 < 门限 1e-2）⇒ 与"位置冻结"的复用
       路径产生**可观测**的差别（这正是该选项被真正读取的证据）。*/
    Csr scaled = g.full;
    for (size_t k = 0; k < scaled.val.size(); ++k) {
        scaled.val[k] *= 1e-3;
    }

    const XfMat matA = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    const XfMat matS = MakeRealMat(arena, scaled, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern(A)", matA != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XF_REQUIRE_ST("CreatePattern(A')", matS != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILUT, 5);
    opts.iluDropL = 1e-2;
    opts.iluDropU = 1e-2;
    opts.reuseSymbolic = 1;

    PrecondSlot pre;
    XF_REQUIRE_ST("Create(ILUT, reuseSymbolic=1)",
                  XfPrecond_Create(arena, matA, &opts, pre.As()));
    std::vector<double> m1;
    XF_REQUIRE_ST("RecoverM(构造后)",
                  RecoverM(pre.AsC(), res, out, g.n, m1) ? XF_OK : XF_BAD_PARAM);

    /* 数值更新（模式不变 ⇒ 允许 Refactor）*/
    XF_REQUIRE_ST("Refactor(reuseSymbolic=1)", XfPrecond_Refactor(pre.AsC(), matS));
    std::vector<double> m2;
    XF_REQUIRE_ST("RecoverM(重分解后)",
                  RecoverM(pre.AsC(), res, out, g.n, m2) ? XF_OK : XF_BAD_PARAM);

    /* 对照组：同一矩阵上的**全量重算**路径（reuseSymbolic = 0）*/
    opts.reuseSymbolic = 0;
    PrecondSlot preFresh;
    XF_REQUIRE_ST("Create(ILUT, reuseSymbolic=0)",
                  XfPrecond_Create(arena, matS, &opts, preFresh.As()));
    std::vector<double> m3;
    XF_REQUIRE_ST("RecoverM(全量重算)",
                  RecoverM(preFresh.AsC(), res, out, g.n, m3) ? XF_OK : XF_BAD_PARAM);

    /* 复用路径：位置冻结 ⇒ 数值线性缩放、结构不变 */
    const double m1Max = DenseMaxAbs(m1);
    double scaleErr = 0.0;
    for (int64_t i = 0; i < g.n * g.n; ++i) {
        scaleErr = std::max(scaleErr, std::fabs(m2[static_cast<size_t>(i)] -
                                                1e-3 * m1[static_cast<size_t>(i)]));
    }
    XF_ASSERT_TRUE(scaleErr <= 1e-12 * m1Max);
    /* 位置集合未变（按量级计数：消元舍入的 1e-18 级残渣不算结构变化）*/
    XF_ASSERT_EQ(CountNonZero(m2, 1e-9), CountNonZero(m1, 1e-9));

    /* 全量路径：幅值门限生效 ⇒ 与"缩放后的复用结果"显著不同 ⇒ 选项确实被读 */
    std::vector<double> scaledM1 = m1;
    for (size_t i = 0; i < scaledM1.size(); ++i) {
        scaledM1[i] *= 1e-3;
    }
    const double freshDiff = DiffMaxAbs(scaledM1, m3, g.n);
    XF_ASSERT_TRUE(freshDiff > 1e-6 * m1Max);

    std::printf("[判据7] reuseSymbolic: 复用路径 |M'-1e-3·M|max=%.3e（界 %.3e）| "
                "结构性非零元 %lld→%lld | 全量路径与缩放结果之差=%.3e（>%.3e）\n",
                scaleErr, 1e-12 * m1Max,
                static_cast<long long>(CountNonZero(m1, 1e-9)),
                static_cast<long long>(CountNonZero(m2, 1e-9)),
                freshDiff, 1e-6 * m1Max);

    XfMat_Destroy(matA);
    XfMat_Destroy(matS);
    XfArena_Destroy(arena);
}

/// 用例 5（判据 ⑤）：同一矩阵两次构造逐位相同。
void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(8);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILUT, 4);
    PrecondSlot p1;
    PrecondSlot p2;
    XF_REQUIRE_ST("Create#1", XfPrecond_Create(arena, mat, &opts, p1.As()));
    XF_REQUIRE_ST("Create#2", XfPrecond_Create(arena, mat, &opts, p2.As()));

    TestField res;
    TestField o1;
    TestField o2;
    InitField(res, g.n, 1);
    InitField(o1, g.n, 2);
    InitField(o2, g.n, 3);
    for (int64_t i = 0; i < g.n; ++i) {
        res.buf[static_cast<size_t>(i)] = 0.25 * static_cast<double>(i) - 3.0;
    }
    XF_REQUIRE_ST("Apply#1", XfPrecond_Apply(p1.AsC(), res.handle, o1.handle));
    XF_REQUIRE_ST("Apply#2", XfPrecond_Apply(p2.AsC(), res.handle, o2.handle));

    /* 逐位相同（不是"近似相同"）*/
    bool bitSame = true;
    for (int64_t i = 0; i < g.n; ++i) {
        const double a = o1.buf[static_cast<size_t>(i)];
        const double b = o2.buf[static_cast<size_t>(i)];
        if (std::memcmp(&a, &b, sizeof(double)) != 0) {
            bitSame = false;
        }
        XF_ASSERT_TRUE(std::memcmp(&a, &b, sizeof(double)) == 0);
    }

    /* 内存模型亦逐位相同 */
    XfPrecondMemModel m1;
    XfPrecondMemModel m2;
    std::memset(&m1, 0, sizeof(m1));
    std::memset(&m2, 0, sizeof(m2));
    m1.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    m2.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    XF_REQUIRE_ST("AskMem#1", XfPrecond_AskMem(p1.AsC(), &m1));
    XF_REQUIRE_ST("AskMem#2", XfPrecond_AskMem(p2.AsC(), &m2));
    const bool memSame = (std::memcmp(&m1, &m2, sizeof(m1)) == 0);
    XF_ASSERT_TRUE(memSame);
    std::printf("[判据5] 两次构造的施加结果逐位相同=%d 内存模型逐位相同=%d\n",
                bitSame ? 1 : 0, memSame ? 1 : 0);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 6（判据 ⑥）：AskMem / AskAmgConfig / EstimateMemory 出参自洽。
void CaseMemoryModel()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(8);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_REQUIRE_ST("CreatePattern", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    const XfPrecondKind kinds[4] = {XF_PRECOND_NONE, XF_PRECOND_JACOBI,
                                     XF_PRECOND_ILU0, XF_PRECOND_ILUT};
    for (int i = 0; i < 4; ++i) {
        XfPrecondOpts opts;
        MakeOpts(&opts, kinds[i], 3);
        PrecondSlot pre;
        XF_REQUIRE_ST("Create", XfPrecond_Create(arena, mat, &opts, pre.As()));
        /* AskMem：实测口径（estOnly = 0），三项之和等于总和 */
        XfPrecondMemModel ask;
        std::memset(&ask, 0, sizeof(ask));
        ask.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_REQUIRE_ST("AskMem", XfPrecond_AskMem(pre.AsC(), &ask));
        XF_ASSERT_EQ(ask.estOnly, 0);
        XF_ASSERT_EQ(ask.levelNums, 0);
        XF_ASSERT_EQ(ask.totalBytes,
                     ask.valuesBytes + ask.indexBytes + ask.levelMetaBytes);
        XF_ASSERT_TRUE(ask.totalBytes > 0);

        /* EstimateMemory：事前估计口径（estOnly = 1），与 AskMem 同口径同值 */
        XfPrecondMemModel est;
        std::memset(&est, 0, sizeof(est));
        est.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_REQUIRE_ST("EstimateMemory", XfPrecond_EstimateMemory(mat, &opts, &est));
        XF_ASSERT_EQ(est.estOnly, 1);
        XF_ASSERT_EQ(est.levelNums, 0);
        XF_ASSERT_EQ(est.totalBytes, est.valuesBytes + est.indexBytes + est.levelMetaBytes);
        XF_ASSERT_EQ(est.valuesBytes, ask.valuesBytes);
        XF_ASSERT_EQ(est.indexBytes, ask.indexBytes);
        XF_ASSERT_EQ(est.levelMetaBytes, ask.levelMetaBytes);
        XF_ASSERT_EQ(est.totalBytes, ask.totalBytes);

        /* AskAmgConfig：非 AMG 族 ⇒ NOT_IMPLEMENTED（MILD）且不写 cfg */
        XfAmgConfig cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.structSize = static_cast<int32_t>(sizeof(XfAmgConfig));
        cfg.coarseNums = 12345;            // 哨兵：失败后必须原样
        XF_ASSERT_ST(XfPrecond_AskAmgConfig(pre.AsC(), &cfg), XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(cfg.coarseNums, 12345);
        if (i == 3) {
            std::printf("[判据6] ILUT: AskMem total=%lld (v=%lld i=%lld m=%lld) estOnly=%d |"
                        " EstimateMemory total=%lld estOnly=%d | 两者一致=%d |"
                        " AskAmgConfig=%d (NOT_IMPLEMENTED=%d)\n",
                        static_cast<long long>(ask.totalBytes),
                        static_cast<long long>(ask.valuesBytes),
                        static_cast<long long>(ask.indexBytes),
                        static_cast<long long>(ask.levelMetaBytes), ask.estOnly,
                        static_cast<long long>(est.totalBytes), est.estOnly,
                        (est.totalBytes == ask.totalBytes) ? 1 : 0,
                        XF_NOT_IMPLEMENTED, XF_NOT_IMPLEMENTED);
        }
    }

    /* 结构版本门：structSize 不对 ⇒ BAD_PARAM 且不写出参 */
    XfPrecondMemModel bad;
    std::memset(&bad, 0, sizeof(bad));
    bad.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel)) + 1;
    bad.totalBytes = 777;
    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);
    XF_ASSERT_ST(XfPrecond_EstimateMemory(mat, &opts, &bad), XF_BAD_PARAM);
    XF_ASSERT_EQ(bad.totalBytes, 777);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 7：Refactor（模式同构才成功；模式不同构必须失败而不是重建）。
void CaseRefactor()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(6);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    const XfMat matOther = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
    XF_REQUIRE_ST("CreatePattern(全存储)", mat != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);
    XF_REQUIRE_ST("CreatePattern(下三角)", matOther != XF_HANDLE_NULL ? XF_OK : XF_BAD_PARAM);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create", XfPrecond_Create(arena, mat, &opts, pre.As()));

    /* 模式同构 ⇒ 重分解成功 */
    XF_REQUIRE_ST("Refactor", XfPrecond_Refactor(pre.AsC(), mat));

    /* 模式不同构 ⇒ XF_BAD_PARAM（绝不重建）*/
    XF_ASSERT_ST(XfPrecond_Refactor(pre.AsC(), matOther), XF_BAD_PARAM);

    XfMat_Destroy(mat);
    XfMat_Destroy(matOther);
    XfArena_Destroy(arena);
}

/// 用例 8（`PRECOND-APPLY-SHAPE`）：`XfPrecond_Apply` 的**长度/值型错配**
///   ⇒ `XF_LINALG_SHAPE`。
///
/// ⚠ **这条断言是新增的**（本文件原先**没有任何**覆盖 Apply 错配码的断言），
///   其余既有断言**一条未改**。
/// ⚠ **码的来源**：`Precond.h` rev4 已按 D-06 裁定 4「以冻结头为准（同层同错
///   同码）」+ D-08 裁定 16「同层同错两码」把 `XfPrecond_Apply` 的长度/值型
///   错配写进失败矩阵 ⇒ 实现此前仍返 `XF_BAD_PARAM`（头与实现口径不一致）。
///   ⚠ **该口径已于 rev5 收口**：`Precond.cpp` 的长度/值型检查**现已**返回
///   `XF_LINALG_SHAPE`（本用例即钉住它）。
/// ⚠ **「场未绑定数据段」已由 `XF_BAD_PARAM` 改为 `XF_STALE_HANDLE`**
///   （D-08 裁定 31，见 `CaseApplyStaleHandle`）——本用例**不再**把它归入
///   `XF_BAD_PARAM`；本用例只钉**错配**这两条。
void CaseApplyShapeMismatch()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_ASSERT_TRUE(mat != XF_HANDLE_NULL);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_JACOBI, 0);
    PrecondSlot jac;
    XF_REQUIRE_ST("Create(JACOBI)", XfPrecond_Create(arena, mat, &opts, jac.As()));

    /* ① 长度错配：残差场比阶数短一个 ⇒ XF_LINALG_SHAPE */
    TestField res;
    TestField out;
    InitField(res, g.n - 1, 11);
    InitField(out, g.n, 12);
    XF_ASSERT_ST(XfPrecond_Apply(jac.AsC(), res.handle, out.handle), XF_LINALG_SHAPE);

    /* ② 值型错配：残差场是 F32（矩阵是 F64）⇒ XF_LINALG_SHAPE */
    std::vector<float> f32(static_cast<size_t>(g.n), 1.0f);
    const XfField field32 = XF_MAKE_HANDLE(1, 113, 1);
    XF_ASSERT_OK(XfField_BindData(field32, f32.data(), g.n, XF_VALUE_F32));
    XF_ASSERT_ST(XfPrecond_Apply(jac.AsC(), field32, out.handle), XF_LINALG_SHAPE);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 6（判据 ⑥ · D-08 裁定 31）：「场未绑定数据段」⇒ `XF_STALE_HANDLE`，
/// 且**失败时 out 逐位保持原值**。
/// ⚠ **码的来源**：`Precond.h` rev5 撤回了此前的归一（实现曾把「场未绑定」
///   归一成 `XF_BAD_PARAM`，理由写的是「头文件冻结，只列 BAD_PARAM /
///   OVERFLOW」——该理由已随 rev5 失效）。同层 `Oper.h` / `Sparse.h` /
///   `Iter.h` 均用 `XF_STALE_HANDLE` 表达同一情形 ⇒ 同层同错必须同码
///   （D-06 裁定 4 + D-08 裁定 31）。
/// ⚠ **独立 oracle**：期望码不取自被测实现自己的分支——底层
///   `XfField_ViewMut` 对「登记表中找不到」的场**直接**返 `XF_STALE_HANDLE`
///   （`Core/Service/Field.cpp` 的 `FindLocked` 未命中分支）⇒ 期望码由该处的
///   既定契约给出。
void CaseApplyStaleHandle()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = MakeRealMat(arena, g.full, XF_MAT_GENERAL, g.n);
    XF_ASSERT_TRUE(mat != XF_HANDLE_NULL);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_JACOBI, 0);
    PrecondSlot jac;
    XF_REQUIRE_ST("Create(JACOBI)", XfPrecond_Create(arena, mat, &opts, jac.As()));

    /* ① 残差场**从未绑定**数据段 ⇒ XF_STALE_HANDLE，且 out 逐位保持哨兵 */
    const XfField unbound = XF_MAKE_HANDLE(1, 199, 1);
    TestField out;
    InitField(out, g.n, 12);
    for (int64_t i = 0; i < g.n; ++i) {
        out.buf[static_cast<size_t>(i)] = -12345.0;
    }
    XF_ASSERT_ST(XfPrecond_Apply(jac.AsC(), unbound, out.handle), XF_STALE_HANDLE);
    for (int64_t i = 0; i < g.n; ++i) {
        XF_ASSERT_EQ(out.buf[static_cast<size_t>(i)], -12345.0);
    }

    /* ② 输出场**从未绑定**数据段 ⇒ XF_STALE_HANDLE（残差侧合法） */
    const XfField unboundOut = XF_MAKE_HANDLE(1, 200, 1);
    TestField res;
    InitField(res, g.n, 11);
    XF_ASSERT_ST(XfPrecond_Apply(jac.AsC(), res.handle, unboundOut), XF_STALE_HANDLE);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::printf("=== XF Linalg Precond 单元测试 ===\n");
    CaseNoneJacobi();
    CaseIlu0Accuracy();
    CaseIluFamilies();
    CaseNotImplemented();
    CaseUserChannel();
    CaseUserVtableReplace();
    CaseReuseSymbolic();
    CaseDeterminism();
    CaseMemoryModel();
    CaseRefactor();
    CaseApplyShapeMismatch();
    CaseApplyStaleHandle();
    XfTest::Report("LinalgPrecond");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
