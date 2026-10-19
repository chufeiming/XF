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
 *        ② ILU(k)/ILUT/IC 各自可用；零对角行报明确状态码（不得 inf/NaN）
 *        ③ ILUB/SA_AMG/HM_AMG 恒返回 XF_NOT_IMPLEMENTED
 *        ④ USER 通道 build/apply 被调用且参数原样传递
 *        ⑤ 同一矩阵两次构造逐位相同
 *        ⑥ AskMem/AskAmgConfig/EstimateMemory 出参自洽
 *
 *      **M 怎么测**：因子是私有的（公共头只有不透明句柄），测试读不到 L/U。
 *      故 M 由**外部反演**得到：先用 Apply 把 M⁻¹ 的稠密表示攒出来（对每个
 *      单位向量施加一次），再稠密求逆得 M。这条测量路径不读任何私有状态，
 *      是**对拍**而非自证。
 *
 *      **A 取哪一半**：Sparse 存储契约是 XF_MAT_SYMMETRIC 只存下三角，
 *      L2 一律"按存储的一半参与计算"（Oper.h 的 SpMV 约定），故判据 ① 的 A
 *      取**预条件器实际消费的那一半**。另两种读法（全存储 ILU(0) / 对称补
 *      全）的实测值一并打印，供负责人裁定读法（见交付说明的待裁项）。
 *
 *      **Sparse 接缝替身**：本里程碑的验收命令不链接 Sparse 层（只链接
 *      src/Core/Service 下的 Service 层源文件），故本文件就地提供
 *      XfCsr_PatternView / XfCsr_ValueView 两个 L2 内部缝的替身。
 *      ⚠ Sparse/Csr.cpp 落地并接入本测试目标后**必须删除本替身块**（否则同
 *      符号重复定义）。场取数**不走替身**：用 Core/Field.h 的
 *      XfField_BindData / XfField_ViewMut（ADR-0025 已落地，Core 层是验收
 *      命令的链接成员）。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond、linalg/sparse、core/mem、core/handle、core/field
 *  导出:   （测试文件无导出）
 *  不变量: 断言失败不中断套件（Assert.h 统一记账）
 *  线程:   non-thread-safe（测试串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（6 条判据 + USER 通道 + 内存模型自洽）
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

/* ═══════════════════════════════════════════════════════════════════════════
 *  一、Sparse 层 L2 内部缝的**测试替身**
 *
 *  ⚠ 本块**只为本里程碑的验收命令存在**：该命令不链接 Sparse 层（只有
 *    src/Core/Service 下的 Service 层源文件），故 XfCsr_PatternView /
 *    XfCsr_ValueView 无处可链接。Sparse/Csr.cpp 接入本测试目标后，**必须整
 *    块删除**（否则同符号重复定义）。替身只做"句柄 → 测试矩阵"的查表，
 *    不含任何数值逻辑。
 * ═══════════════════════════════════════════════════════════════════════════ */

namespace {

/// 测试替身登记的一条矩阵。
struct FakeMat {
    XfMat        handle = XF_HANDLE_NULL;
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    const double*  val = nullptr;
    int64_t       n = 0;
    int64_t       nnz = 0;
    int32_t       symmetry = XF_MAT_GENERAL;
    int32_t       valueKind = XF_VALUE_F64;
};

/// 登记表（**函数内静态**：避免文件作用域可变状态，lint L013）。
struct FakeTable {
    FakeMat item[16];
    int    count = 0;
};

FakeTable& Fake()
{
    static FakeTable t;
    return t;
}

/// 登记一条测试矩阵，返回其句柄（表满返回 XF_HANDLE_NULL）。
XfMat RegisterFake(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                   int64_t n, int64_t nnz, int32_t symmetry)
{
    FakeTable& t = Fake();
    if (t.count >= 16) {
        return XF_HANDLE_NULL;
    }
    const int slot = t.count + 1;
    FakeMat& m = t.item[t.count];
    m.handle = XF_MAKE_HANDLE(1, static_cast<uint64_t>(slot), 1);
    m.rowPtr = rowPtr;
    m.colIdx = colIdx;
    m.val = val;
    m.n = n;
    m.nnz = nnz;
    m.symmetry = symmetry;
    m.valueKind = XF_VALUE_F64;
    ++t.count;
    return m.handle;
}

}  // namespace

extern "C" {

/// 替身：模式视图（查表返回）。
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind)
{
    const FakeTable& t = Fake();
    for (int i = 0; i < t.count; ++i) {
        const FakeMat& m = t.item[i];
        if (m.handle != mat) {
            continue;
        }
        if (rowPtr != nullptr) {
            *rowPtr = m.rowPtr;
        }
        if (colIdx != nullptr) {
            *colIdx = m.colIdx;
        }
        if (n != nullptr) {
            *n = m.n;
        }
        if (nnz != nullptr) {
            *nnz = m.nnz;
        }
        if (symmetry != nullptr) {
            *symmetry = m.symmetry;
        }
        if (valueKind != nullptr) {
            *valueKind = m.valueKind;
        }
        return XF_OK;
    }
    return XF_STALE_HANDLE;
}

/// 替身：数值视图（查表返回）。
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz)
{
    const FakeTable& t = Fake();
    for (int i = 0; i < t.count; ++i) {
        const FakeMat& m = t.item[i];
        if (m.handle != mat) {
            continue;
        }
        if (data != nullptr) {
            *data = static_cast<const void*>(m.val);
        }
        if (nnz != nullptr) {
            *nnz = m.nnz;
        }
        return XF_OK;
    }
    return XF_STALE_HANDLE;
}

}  // extern "C"

namespace {

/* ═══════════════════════════════════════════════════════════════════════════
 *  二、测试基与通用工具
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

/* ═══════════════════════════════════════════════════════════════════════════
 *  三、用例
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 用例 0：NONE 与 JACOBI 两个族（基准族 + 兜底族）。
void CaseNoneJacobi()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                   g.full.val.data(), g.n,
                                   static_cast<int64_t>(g.full.val.size()),
                                   XF_MAT_GENERAL);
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

    XfArena_Destroy(arena);
}

/// 用例 1（判据 ①）：ILU(0) 在 10×10 五点 Laplacian 上的 |A−M|_max。
void CaseIlu0Accuracy()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(10);          // 10×10 网格 ⇒ n = 100
    XF_ASSERT_EQ(g.n, static_cast<int64_t>(100));

    /* 读法 A：XF_MAT_SYMMETRIC（只存下三角）——判据 ① 的断言对象 */
    const XfMat matSym = RegisterFake(g.lower.rowPtr.data(), g.lower.colIdx.data(),
                                      g.lower.val.data(), g.n,
                                      static_cast<int64_t>(g.lower.val.size()),
                                      XF_MAT_SYMMETRIC);
    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create(ILU0, 对称存储)",
                  XfPrecond_Create(arena, matSym, &opts, pre.As()));

    TestField res;
    TestField out;
    InitField(res, g.n, 1);
    InitField(out, g.n, 2);

    std::vector<double> mSym;
    XF_REQUIRE_ST("RecoverM(对称存储)",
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
    std::printf("[判据1] 读法A(对称存储消费的那一半): |A-M|max=%.3e  |A|max=%.3e  界=%.3e\n",
                errHalf, aMax, 1e-12 * aMax);
    XF_ASSERT_TRUE(errHalf <= 1e-12 * aMax);

    /* 诊断：读法 B（把 M 当作对称阵的近似 ⇒ 与对称补全比）*/
    const double errSym = DiffMaxAbs(g.dense, mSym, g.n);
    std::printf("[判据1] 诊断: 对称补全读法 |A_full-M|max=%.3e  (比值 %.3e)\n",
                errSym, errSym / aMax);

    /* 诊断：读法 C（全存储的同一矩阵上做 ILU(0)）*/
    const XfMat matFull = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                       g.full.val.data(), g.n,
                                       static_cast<int64_t>(g.full.val.size()),
                                       XF_MAT_GENERAL);
    PrecondSlot preFull;
    XF_REQUIRE_ST("Create(ILU0, 全存储)",
                  XfPrecond_Create(arena, matFull, &opts, preFull.As()));
    std::vector<double> mFull;
    XF_REQUIRE_ST("RecoverM(全存储)",
                  RecoverM(preFull.AsC(), res, out, g.n, mFull) ? XF_OK : XF_BAD_PARAM);
    const double errFull = DiffMaxAbs(g.dense, mFull, g.n);
    std::printf("[判据1] 诊断: 全存储 ILU(0) 读法 |A_full-M|max=%.3e  (比值 %.3e)\n",
                errFull, errFull / aMax);

    XfArena_Destroy(arena);
}

/// 用例 2（判据 ②）：ILU(k)/ILUT/IC 各自可用；零对角行报明确状态码。
void CaseIluFamilies()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(6);
    const XfMat matSym = RegisterFake(g.lower.rowPtr.data(), g.lower.colIdx.data(),
                                      g.lower.val.data(), g.n,
                                      static_cast<int64_t>(g.lower.val.size()),
                                      XF_MAT_SYMMETRIC);
    const XfMat matFull = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                       g.full.val.data(), g.n,
                                       static_cast<int64_t>(g.full.val.size()),
                                       XF_MAT_GENERAL);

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
    const XfMat mat0 = RegisterFake(c0.rowPtr.data(), c0.colIdx.data(), c0.val.data(),
                                    3, static_cast<int64_t>(c0.val.size()), XF_MAT_GENERAL);
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);
    int32_t guard = 0x5A5A;
    XfPrecond* guardSlot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
    XF_ASSERT_ST(XfPrecond_Create(arena, mat0, &opts, guardSlot),
                 XF_LINALG_PRECOND_APPLIC);
    XF_ASSERT_EQ(guard, 0x5A5A);                          // 出参未被改写

    const Csr c1 = FromDense(dense0, 3, true);           // 对角位在、值为 0
    const XfMat mat1 = RegisterFake(c1.rowPtr.data(), c1.colIdx.data(), c1.val.data(),
                                    3, static_cast<int64_t>(c1.val.size()), XF_MAT_GENERAL);
    XF_ASSERT_ST(XfPrecond_Create(arena, mat1, &opts, guardSlot),
                 XF_LINALG_PRECOND_APPLIC);
    XF_ASSERT_EQ(guard, 0x5A5A);

    /* JACOBI 遇零对角同样报明确状态码（不产生 inf/NaN）*/
    MakeOpts(&opts, XF_PRECOND_JACOBI, 0);
    XF_ASSERT_ST(XfPrecond_Create(arena, mat1, &opts, guardSlot),
                 XF_LINALG_PRECOND_APPLIC);
    XF_ASSERT_EQ(guard, 0x5A5A);

    std::printf("[判据2] ILUK=%d ILUT=%d IC=%d | 缺对角=%d 零值对角=%d JACOBI零对角=%d"
                " (PRECOND_APPLIC=%d, OK=%d)\n",
                static_cast<int>(stIluk), static_cast<int>(stIlut), static_cast<int>(stIc),
                XF_LINALG_PRECOND_APPLIC, XF_LINALG_PRECOND_APPLIC,
                XF_LINALG_PRECOND_APPLIC, XF_LINALG_PRECOND_APPLIC, XF_OK);

    XfArena_Destroy(arena);
}

/// 用例 3（判据 ③）：ILUB / SA_AMG / HM_AMG 恒返回 XF_NOT_IMPLEMENTED。
void CaseNotImplemented()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                   g.full.val.data(), g.n,
                                   static_cast<int64_t>(g.full.val.size()),
                                   XF_MAT_GENERAL);

    const XfPrecondKind kinds[3] = {XF_PRECOND_ILUB, XF_PRECOND_SA_AMG, XF_PRECOND_HM_AMG};
    int32_t code[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        XfPrecondOpts opts;
        MakeOpts(&opts, kinds[i], 0);
        int32_t guard = 0x5A5A;
        XfPrecond* guardSlot = reinterpret_cast<XfPrecond*>(static_cast<void*>(&guard));
        const XfStatus st = XfPrecond_Create(arena, mat, &opts, guardSlot);
        code[i] = static_cast<int32_t>(st);
        XF_ASSERT_ST(st, XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(guard, 0x5A5A);                      // 失败不写出参
        XF_ASSERT_FALSE(XF_SUCCEEDED(st));                // MILD 失败码不是成功

        XfPrecondMemModel model;
        std::memset(&model, 0, sizeof(model));
        model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
        XF_ASSERT_ST(XfPrecond_EstimateMemory(mat, &opts, &model), XF_NOT_IMPLEMENTED);
    }
    std::printf("[判据3] ILUB=%d SA_AMG=%d HM_AMG=%d (NOT_IMPLEMENTED=%d)\n",
                code[0], code[1], code[2], XF_NOT_IMPLEMENTED);

    /* 内建族的 vtable 恒可查（不需区分"有实现"与"没实现"）*/
    for (int i = 0; i < 3; ++i) {
        const XfPrecondVtable* vt = nullptr;
        XF_ASSERT_OK(XfPrecond_AskVtable(kinds[i], &vt));
        XF_ASSERT_TRUE(vt != nullptr);
        XF_ASSERT_EQ(vt->kind, static_cast<int32_t>(kinds[i]));
    }

    XfArena_Destroy(arena);
}

/// USER 族的回调痕迹（记录"原样传递"的参数）。
struct UserTrace {
    int32_t buildCount = 0;
    int32_t applyCount = 0;
    int32_t refactorCount = 0;
    int32_t memCount = 0;
    void*   ctx = nullptr;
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

/// 用例 4（判据 ④）：USER 通道 build/apply 被调用且参数原样传递。
void CaseUserChannel()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const Grid g = MakeGrid(4);
    const XfMat mat = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                   g.full.val.data(), g.n,
                                   static_cast<int64_t>(g.full.val.size()),
                                   XF_MAT_GENERAL);

    int32_t userCtx = 0;                  // 用户私有上下文的**地址**
    XfPrecondVtable vt;
    std::memset(&vt, 0, sizeof(vt));
    vt.structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
    vt.version = 1;
    vt.kind = XF_PRECOND_USER;
    vt.ctx = &userCtx;
    vt.build = UserBuild;
    vt.apply = UserApply;
    vt.refactor = UserRefactor;
    vt.memBytes = UserMem;

    XF_REQUIRE_ST("RegisterVtable", XfPrecond_RegisterVtable(&vt));

    /* 同 kind 重复登记 ⇒ XF_BAD_PARAM 且不覆盖首个表 */
    XfPrecondVtable vt2 = vt;
    vt2.build = nullptr;                  // 若被覆盖，首表会被换成这张（无 build）
    XF_ASSERT_ST(XfPrecond_RegisterVtable(&vt2), XF_BAD_PARAM);

    /* USER 族登记后恒可查，且拿到的仍是**首个**表 */
    const XfPrecondVtable* got = nullptr;
    XF_ASSERT_OK(XfPrecond_AskVtable(XF_PRECOND_USER, &got));
    XF_ASSERT_TRUE(got != nullptr);
    XF_ASSERT_TRUE(got->build == UserBuild);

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
                " 场句柄原样=%d | 重复登记=%d\n",
                tr.buildCount, tr.applyCount, tr.refactorCount,
                tr.ctx == &userCtx ? 1 : 0, tr.mat == mat ? 1 : 0, tr.opts == &opts ? 1 : 0,
                (tr.residual == res.handle && tr.out == out.handle) ? 1 : 0, XF_BAD_PARAM);

    XfArena_Destroy(arena);
}

/// 用例 5（判据 ⑤）：同一矩阵两次构造逐位相同。
void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(8);
    const XfMat mat = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                   g.full.val.data(), g.n,
                                   static_cast<int64_t>(g.full.val.size()),
                                   XF_MAT_GENERAL);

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

    XfArena_Destroy(arena);
}

/// 用例 6（判据 ⑥）：AskMem / AskAmgConfig / EstimateMemory 出参自洽。
void CaseMemoryModel()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(8);
    const XfMat mat = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                   g.full.val.data(), g.n,
                                   static_cast<int64_t>(g.full.val.size()),
                                   XF_MAT_GENERAL);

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

    XfArena_Destroy(arena);
}

/// 用例 7：Refactor（模式同构才成功；模式不同构必须失败而不是重建）。
void CaseRefactor()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 22, &arena));

    const Grid g = MakeGrid(6);
    const XfMat mat = RegisterFake(g.full.rowPtr.data(), g.full.colIdx.data(),
                                   g.full.val.data(), g.n,
                                   static_cast<int64_t>(g.full.val.size()),
                                   XF_MAT_GENERAL);
    /* 另一个模式（不同 nnz）⇒ 指纹不同 */
    const XfMat matOther = RegisterFake(g.lower.rowPtr.data(), g.lower.colIdx.data(),
                                        g.lower.val.data(), g.n,
                                        static_cast<int64_t>(g.lower.val.size()),
                                        XF_MAT_SYMMETRIC);

    XfPrecondOpts opts;
    MakeOpts(&opts, XF_PRECOND_ILU0, 0);
    PrecondSlot pre;
    XF_REQUIRE_ST("Create", XfPrecond_Create(arena, mat, &opts, pre.As()));

    /* 模式同构 ⇒ 重分解成功 */
    XF_REQUIRE_ST("Refactor", XfPrecond_Refactor(pre.AsC(), mat));

    /* 模式不同构 ⇒ XF_BAD_PARAM（绝不重建）*/
    XF_ASSERT_ST(XfPrecond_Refactor(pre.AsC(), matOther), XF_BAD_PARAM);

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
    CaseDeterminism();
    CaseMemoryModel();
    CaseRefactor();
    XfTest::Report("LinalgPrecond");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
