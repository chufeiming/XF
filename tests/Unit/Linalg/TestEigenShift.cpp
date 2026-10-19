/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestEigenShift.cpp
 *  模块:   tests / unit / linalg（L2 移位求逆族）
 *  职责:   `XfEigen_BuildShifted` / `XfEigen_AttachFactor` 的**独立 oracle** 对账：
 *          移位矩阵的元素级一致性、对称性声明、奇异 σ 的合法性、挂接契约、确定性
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **oracle 必须独立**：判据①（‖(A−σI) − M‖_max）的基准由**测试侧自写**——
 *      从**原矩阵的 CSR 数组**（`XfCsr_PatternView` + `XfMat_Data`）现算一份稠密的
 *      (A−σI)，再与 M 的 CSR 数组逐元素比。⚠ **不许用实现内部的中间量**：拿「实现
 *      自己算的 (A−σI)」比「实现自己产出的 M」是同源自证，证明不了任何事。
 *
 *      **对称存储的算子口径必须与 Sparse 层一致**：声明为对称的矩阵只存下三角，
 *      计算时按 `L = S_lower + S_lowerᵀ − diag(S_lower)` 展开（`Csr.cpp` 的
 *      `SpMVExpanded`）⇒ 测试侧的稠密展开**照此口径自写**，否则会把「上三角被
 *      静默忽略」误判成实现缺陷（或反之）。
 *
 *      **复移位的实算子语义**：`XfMat` 存不了复数，而复数移位的虚部是「σ 虚部 ×
 *      单位阵」（纯对角虚项）⇒ 本入口交出的是实矩阵 A − σRe·I，调用方的 2×2 块
 *      方程承担虚部（见 `Eigen.cpp` 的 rev6）⇒ 复移位的 oracle 是 **A − σRe·I**。
 *
 *      **接缝声明在本地**：本文件**不 include 层内私有头**（lint L001：测试层不得
 *      引用私有头）⇒ `XfCsr_PatternView` / `XfCsr_ValueView` 在此**本地声明**
 *      （与 `TestSparse.cpp` / `TestOperHandle.cpp` 同款），实现由链接期的
 *      `xf_linalg`（`Sparse/Csr.cpp`）提供。
 *
 *      **判据③的后半段当前不可验**：`XfMat_Factorize` 在 `xf_linalg` 里仍是桩
 *      （`Sparse/Stub.cpp` 恒返 `XF_NOT_IMPLEMENTED`，该入口有组员在飞）⇒ 本文件
 *      只验「奇异 σ ⇒ BuildShifted **不报错**」这前半段，并**打印**下游入口的当前
 *      状态码（不据此断言：把「桩未落地」固化成判据是另一种假绿）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/eigen、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（EIGEN-SHIFT：移位求逆族两个入口的独立 oracle 对账）
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

// ⚠ **层内接缝的本地声明**（与 `TestSparse.cpp` / `TestOperHandle.cpp` 同款做法）：
//   测试层**不得** include 层内私有头（lint L001）⇒ 声明在此就地给出；真实实现由
//   链接期的 `xf_linalg`（`Sparse/Csr.cpp`）提供。签名与
//   `src/Linalg/LinalgInternal.h` **逐字一致**（该头是层内接缝的唯一事实源）。
extern "C" {

/// 取矩阵的只读模式视图（阶数 / 非零元数 / 对称性 / 值类型一并回传）
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);

/// 取矩阵的只读数值段
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz);

}  // extern "C"

namespace {

// ── 测试基：k×k 的 5 点 Laplacian（**下三角存储**，与 XF_MAT_SYMMETRIC 一致）──
struct Grid {
    int32_t      k{0};      ///< 每边节点数
    int64_t      n{0};      ///< 阶数 = k²
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;      ///< 与 colIdx 一一对应（下三角 + 对角）
};

int32_t NodeOf(const Grid& g, int32_t i, int32_t j)
{
    return static_cast<int32_t>(j * g.k + i);
}

/// 构造 5 点 Laplacian 的下三角存储（行内列号升序）
Grid MakeGrid(int32_t k)
{
    Grid g;
    g.k = k;
    g.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = NodeOf(g, i, j);
            if (i > 0) {
                g.colIdx.push_back(NodeOf(g, i - 1, j));
                g.val.push_back(-1.0);
            }
            if (j > 0) {
                g.colIdx.push_back(NodeOf(g, i, j - 1));
                g.val.push_back(-1.0);
            }
            g.colIdx.push_back(me);
            g.val.push_back(4.0);
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    // 行内列索引必须**升序**（契约），故按行排序（同时搬运数值）
    for (int64_t r = 0; r < g.n; ++r) {
        const int64_t b = g.rowPtr[static_cast<size_t>(r)];
        const int64_t e = g.rowPtr[static_cast<size_t>(r) + 1];
        for (int64_t a = b + 1; a < e; ++a) {
            const int32_t key = g.colIdx[static_cast<size_t>(a)];
            const double v = g.val[static_cast<size_t>(a)];
            int64_t t = a - 1;
            while (t >= b && g.colIdx[static_cast<size_t>(t)] > key) {
                g.colIdx[static_cast<size_t>(t) + 1] = g.colIdx[static_cast<size_t>(t)];
                g.val[static_cast<size_t>(t) + 1] = g.val[static_cast<size_t>(t)];
                --t;
            }
            g.colIdx[static_cast<size_t>(t) + 1] = key;
            g.val[static_cast<size_t>(t) + 1] = v;
        }
    }
    return g;
}

/// 4×4 的**一般**（刻意非对称）矩阵：上下三角不同 ⇒ 任何「按对称处理」的错误都会
/// 在 oracle 对账里立刻暴露（对称化会把它改错）。
struct GenMat {
    int64_t              n{0};
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
};

GenMat MakeGeneral()
{
    const double m[4][4] = {
        { 2.0,  1.0,  0.0,  0.5 },
        { -1.0, 3.0,  0.25, 0.0 },
        { 0.0, -2.0,  1.5,  0.75 },
        { 0.3,  0.0, -1.0,  2.5 }
    };
    GenMat g;
    g.n = 4;
    g.rowPtr.push_back(0);
    for (int32_t r = 0; r < 4; ++r) {
        for (int32_t c = 0; c < 4; ++c) {
            if (m[r][c] != 0.0) {
                g.colIdx.push_back(c);
                g.val.push_back(m[r][c]);
            }
        }
        g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
    }
    return g;
}

/// 去掉对角项的对称矩阵（**对角结构性为 0**）：移位后对角必须被**补上** −σ
/// ⇒ 覆盖「源里没有对角项」这条分支（否则 σ 会被无声丢掉）。
Grid WithoutDiagonal(const Grid& g)
{
    Grid o;
    o.k = g.k;
    o.n = g.n;
    o.rowPtr.push_back(0);
    for (int64_t r = 0; r < g.n; ++r) {
        for (int64_t k = g.rowPtr[static_cast<size_t>(r)]; k < g.rowPtr[static_cast<size_t>(r) + 1];
             ++k) {
            if (g.colIdx[static_cast<size_t>(k)] == static_cast<int32_t>(r)) {
                continue;   // 去掉对角项
            }
            o.colIdx.push_back(g.colIdx[static_cast<size_t>(k)]);
            o.val.push_back(g.val[static_cast<size_t>(k)]);
        }
        o.rowPtr.push_back(static_cast<int64_t>(o.colIdx.size()));
    }
    return o;
}

/// 建矩阵句柄（按给定对称性声明装配数值）
XfStatus BuildMat(const Grid& g, XfMatSymmetry sym, XfArena* arena, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = sym;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = g.n;
    desc.rowPtrNums = g.n + 1;
    desc.colIdxNums = static_cast<int64_t>(g.colIdx.size());
    desc.rowPtr = g.rowPtr.data();
    desc.colIdx = g.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    const XfStatus st = XfMat_CreatePattern(arena, &desc, mat);
    if (st != XF_OK) {
        return st;
    }
    void* raw = nullptr;
    const XfStatus st2 = XfMat_Data(*mat, &raw);
    if (st2 != XF_OK) {
        return st2;
    }
    double* v = static_cast<double*>(raw);
    for (size_t i = 0; i < g.val.size(); ++i) {
        v[i] = g.val[i];
    }
    return XF_OK;
}

/// 建矩阵句柄（一般矩阵：满存储）
XfStatus BuildGenMat(const GenMat& g, XfArena* arena, XfMat* mat)
{
    Grid tmp;
    tmp.n = g.n;
    tmp.rowPtr = g.rowPtr;
    tmp.colIdx = g.colIdx;
    tmp.val = g.val;
    return BuildMat(tmp, XF_MAT_GENERAL, arena, mat);
}

// ── 测试侧的稠密展开与 oracle（**自写**：不碰实现内部的任何中间量）─────────

/// 把矩阵句柄展开成稠密 n×n（**测试侧自写**）
///
/// ⚠ 口径与 Sparse 层一致（`Csr.cpp` 的 `SpMVExpanded`）：声明为对称的矩阵**只存
///   下三角**，算子按 `L = S_lower + S_lowerᵀ − diag(S_lower)` 展开；**存储的上
///   三角被静默忽略**。一般矩阵按存储值原样展开。
std::vector<double> DenseOf(XfMat mat, int64_t* order)
{
    const int64_t* rp = nullptr;
    const int32_t* ci = nullptr;
    int64_t n = 0;
    int32_t sym = XF_MAT_GENERAL;
    XF_ASSERT_OK(XfCsr_PatternView(mat, &rp, &ci, &n, nullptr, &sym, nullptr));
    const void* raw = nullptr;
    XF_ASSERT_OK(XfCsr_ValueView(mat, &raw, nullptr));
    const double* val = static_cast<const double*>(raw);
    std::vector<double> d(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int64_t r = 0; r < n; ++r) {
        for (int64_t k = rp[r]; k < rp[r + 1]; ++k) {
            const int64_t c = ci[k];
            if (sym == XF_MAT_SYMMETRIC) {
                if (c > r) {
                    continue;   // 上三角被静默忽略
                }
                d[static_cast<size_t>(r) * static_cast<size_t>(n) + static_cast<size_t>(c)] = val[k];
                if (c < r) {
                    d[static_cast<size_t>(c) * static_cast<size_t>(n) + static_cast<size_t>(r)] = val[k];
                }
            } else {
                d[static_cast<size_t>(r) * static_cast<size_t>(n) + static_cast<size_t>(c)] = val[k];
            }
        }
    }
    if (order != nullptr) {
        *order = n;
    }
    return d;
}

/// 独立 oracle：稠密的 (A − σI)（**从 A 的 CSR 数组现算**）
///
/// ⚠ σ 的虚部**不入实矩阵**（`XfMat` 存不了复数；虚部是纯对角虚项，由调用方的
///   2×2 块方程承担）⇒ oracle 恒按 **实部** 平移。
std::vector<double> OracleShifted(XfMat a, double sigmaRe)
{
    int64_t n = 0;
    std::vector<double> d = DenseOf(a, &n);
    for (int64_t i = 0; i < n; ++i) {
        d[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(i)] -= sigmaRe;
    }
    return d;
}

/// 两个稠密矩阵的最大逐元素差
double MaxAbsDiff(const std::vector<double>& x, const std::vector<double>& y)
{
    if (x.size() != y.size() || x.empty()) {
        return 1.0e300;
    }
    double m = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double d = std::fabs(x[i] - y[i]);
        if (d > m) {
            m = d;
        }
    }
    return m;
}

/// 稠密矩阵的最大绝对元
double MaxAbs(const std::vector<double>& x)
{
    double m = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double a = std::fabs(x[i]);
        if (a > m) {
            m = a;
        }
    }
    return m;
}

/// 两个矩阵句柄的 **CSR 逐项相同**（模式全同 + 数值逐位相同）
///
/// ⚗ 逐位比较用 IEEE-754 位模式（`+0.0` 与 `−0.0` 判为不等）——数值上相等但位
///   模式不同的两个值在「确定性」判据下是不同的结果。
bool SameCsrBitwise(XfMat x, XfMat y)
{
    const int64_t* rpx = nullptr;
    const int32_t* cix = nullptr;
    int64_t nx = 0;
    int64_t nnzx = 0;
    int32_t symx = 0;
    XF_ASSERT_OK(XfCsr_PatternView(x, &rpx, &cix, &nx, &nnzx, &symx, nullptr));
    const int64_t* rpy = nullptr;
    const int32_t* ciy = nullptr;
    int64_t ny = 0;
    int64_t nnzy = 0;
    int32_t symy = 0;
    XF_ASSERT_OK(XfCsr_PatternView(y, &rpy, &ciy, &ny, &nnzy, &symy, nullptr));
    if (nx != ny || nnzx != nnzy || symx != symy) {
        return false;
    }
    for (int64_t i = 0; i <= nx; ++i) {
        if (rpx[i] != rpy[i]) {
            return false;
        }
    }
    for (int64_t i = 0; i < nnzx; ++i) {
        if (cix[i] != ciy[i]) {
            return false;
        }
    }
    const void* rx = nullptr;
    const void* ry = nullptr;
    XF_ASSERT_OK(XfCsr_ValueView(x, &rx, nullptr));
    XF_ASSERT_OK(XfCsr_ValueView(y, &ry, nullptr));
    const uint64_t* vx = static_cast<const uint64_t*>(rx);
    const uint64_t* vy = static_cast<const uint64_t*>(ry);
    for (int64_t i = 0; i < nnzx; ++i) {
        if (vx[i] != vy[i]) {
            return false;
        }
    }
    return true;
}

/// 矩阵的对称性声明（读接缝）
int32_t SymmetryOf(XfMat mat)
{
    int32_t sym = -1;
    XF_ASSERT_OK(XfCsr_PatternView(mat, nullptr, nullptr, nullptr, nullptr, &sym, nullptr));
    return sym;
}

/// 求解器选项模板（**只填差异项**，其余给中性值）
XfEigenOpts BaseOpts(XfEigenKind kind, int32_t howMany, int32_t which, int32_t shiftInvert)
{
    XfEigenOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfEigenOpts));
    o.kind = kind;
    o.howMany = howMany;
    o.which = which;
    o.blockSize = 0;
    o.reorth = 0;
    o.thickRestart = 0;
    o.maxIter = 0;
    o.normalize = 0;
    o.shiftInvert = shiftInvert;
    o.tol = 1.0e-10;
    o.sigmaRe = 0.0;
    o.sigmaIm = 0.0;
    o.reLo = 0.0;
    o.reHi = 0.0;
    o.imLo = 0.0;
    o.imHi = 0.0;
    return o;
}

/// 出参哨兵（非空指针，用于验证"失败不写出参"）
int g_sentinel = 0;

/// 调用方侧的**指针槽**：`XfEigen` 在公共头里是不完整类型（与
/// `TestEigen.cpp` / `TestSparse.cpp` 同款做法）
struct EigenSlot {
    void*    p{nullptr};
    XfEigen* As() { return static_cast<XfEigen*>(p); }
    XfEigen* Slot() { return reinterpret_cast<XfEigen*>(&p); }
    void SetSentinel() { p = reinterpret_cast<void*>(&g_sentinel); }
};

// ── 用例 1：契约负路径（参数非法 + 出参保持原值）──────────────────────────
void CaseNegative(XfArena* arena, const Grid& g)
{
    XfMat a = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &a));

    const XfMat sentinel = static_cast<XfMat>(0xABCDEF01ull);
    XfMat out = sentinel;

    // ① arena 为空
    XF_ASSERT_ST(XfEigen_BuildShifted(nullptr, a, 0.5, 0.0, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);   // 失败不写出参
    // ② 矩阵句柄为空
    out = sentinel;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, XF_HANDLE_NULL, 0.5, 0.0, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);
    // ③ 出参指针为空
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, a, 0.5, 0.0, nullptr), XF_BAD_PARAM);
    // ④ σ 非法（非有限）
    out = sentinel;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, a, std::numeric_limits<double>::quiet_NaN(), 0.0, &out),
                 XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);
    out = sentinel;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, a, std::numeric_limits<double>::infinity(), 0.0, &out),
                 XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);
    out = sentinel;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, a, 0.5, std::numeric_limits<double>::quiet_NaN(), &out),
                 XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);
    out = sentinel;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, a, 0.5, std::numeric_limits<double>::infinity(), &out),
                 XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);

    // ⑤ 对称性声明不被支持（SKEW：存储约定与本入口的两种布局不同构 ⇒ 拒绝）
    XfMat skew = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, XF_MAT_SKEW, arena, &skew));
    out = sentinel;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, skew, 0.5, 0.0, &out), XF_BAD_PARAM);
    XF_ASSERT_EQ(out, sentinel);

    // ⑥ `XF_EIGEN_NONE` 的求解器**建不出来** ⇒ 挂接路径根本不可达（契约链自洽）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_NONE, 4, XF_EIGEN_WHICH_SMALL, 1);
        EigenSlot slot;
        slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_TRUE(slot.p == reinterpret_cast<void*>(&g_sentinel));   // 失败不写槽
    }
    std::printf("  [负路径] 参数非法 6 类 + SKEW 声明 + NONE 求解器 ⇒ 全部 XF_BAD_PARAM\n");
}

// ── 用例 2：判据①（独立 oracle 的元素级一致性）+ 判据⑤（确定性）──────────
void CaseShiftValues(XfArena* arena, const Grid& g)
{
    XfMat a = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &a));

    const double sigma = 0.375;
    XfMat m1 = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfEigen_BuildShifted(arena, a, sigma, 0.0, &m1));

    int64_t order = 0;
    const std::vector<double> want = OracleShifted(a, sigma);
    const std::vector<double> got = DenseOf(m1, &order);
    XF_ASSERT_EQ(order, g.n);                       // 阶数与原矩阵同构
    const std::vector<double> adense = DenseOf(a, nullptr);
    const double amax = MaxAbs(adense);
    const double tol = 1.0e-12 * (amax + std::fabs(sigma) * static_cast<double>(g.n));
    const double err = MaxAbsDiff(want, got);
    XF_ASSERT_LE(err, tol);
    std::printf("  [判据①] 实移位 σ=%.6f：‖(A−σI) − M‖_max = %.3e（容差 %.3e）\n",
                sigma, err, tol);

    // ⚠ **反向对照**（防「oracle 平凡等于 M」的假绿）：移位**只**落对角 ⇒
    //   ① M 的对角元必须**恰好**是 A 的对角元 − σ（逐位相等）；② M 的非对角元
    //   必须与 A **逐位相同**（移位没漏到非对角上）。若实现把 σ 减错了地方或
    //   减了两遍，这两条立刻变红。
    for (int64_t i = 0; i < g.n; ++i) {
        for (int64_t j = 0; j < g.n; ++j) {
            const size_t idx = static_cast<size_t>(i) * static_cast<size_t>(g.n) +
                               static_cast<size_t>(j);
            if (i == j) {
                XF_ASSERT_NEAR(got[idx], adense[idx] - sigma, 0.0);
            } else {
                XF_ASSERT_NEAR(got[idx], adense[idx], 0.0);
            }
        }
    }
    // 存储布局：实移位 + 对称源 ⇒ 仍存下三角（非零元数与源矩阵相同）
    {
        int64_t nnz = 0;
        XF_ASSERT_OK(XfMat_Nnz(m1, &nnz));
        XF_ASSERT_EQ(nnz, static_cast<int64_t>(g.colIdx.size()));
    }

    // 判据⑤：同一 (矩阵, σ) 两次构造 ⇒ 模式全同 + 数值逐位相同
    XfMat m2 = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfEigen_BuildShifted(arena, a, sigma, 0.0, &m2));
    XF_ASSERT_TRUE(SameCsrBitwise(m1, m2));
    std::printf("  [判据⑤] 两次构造逐位相同（模式全同 + 数值位模式全同）\n");
}

// ── 用例 3：判据②（对称性继承 / 复移位强制一般）──────────────────────────
void CaseSymmetryRules(XfArena* arena, const Grid& g)
{
    XfMat a = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &a));

    // ① 实移位 + 对称源 ⇒ **继承对称声明**
    {
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(XfEigen_BuildShifted(arena, a, 0.25, 0.0, &m));
        XF_ASSERT_EQ(SymmetryOf(m), static_cast<int32_t>(XF_MAT_SYMMETRIC));
        const double sigma = 0.25;
        const double err = MaxAbsDiff(OracleShifted(a, sigma), DenseOf(m, nullptr));
        const double tol = 1.0e-12 * (MaxAbs(DenseOf(a, nullptr)) +
                                      std::fabs(sigma) * static_cast<double>(g.n));
        XF_ASSERT_LE(err, tol);
        std::printf("  [判据②] 实移位 + 对称源 ⇒ 声明继承 SYMMETRIC（算子误差 %.3e）\n", err);
    }
    // ② 复移位 + 对称源 ⇒ **强制一般矩阵**（且算子仍是 A − σRe·I：下三角已展开）
    {
        const double sigmaRe = 0.25;
        const double sigmaIm = 0.5;
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(XfEigen_BuildShifted(arena, a, sigmaRe, sigmaIm, &m));
        XF_ASSERT_EQ(SymmetryOf(m), static_cast<int32_t>(XF_MAT_GENERAL));
        const double err = MaxAbsDiff(OracleShifted(a, sigmaRe), DenseOf(m, nullptr));
        const double tol = 1.0e-12 * (MaxAbs(DenseOf(a, nullptr)) +
                                      std::fabs(sigmaRe) * static_cast<double>(g.n));
        XF_ASSERT_LE(err, tol);
        // 存储布局：对称源转一般 ⇒ **下三角已展开成全存储**（非零元数 = 2·非对角 + 对角）
        {
            int64_t nnz = 0;
            XF_ASSERT_OK(XfMat_Nnz(m, &nnz));
            const int64_t offDiag = static_cast<int64_t>(g.colIdx.size()) - g.n;
            XF_ASSERT_EQ(nnz, 2 * offDiag + g.n);
        }
        std::printf("  [判据②] 复移位 + 对称源 ⇒ 强制 GENERAL（算子误差 %.3e，展开后全存储）\n",
                    err);
    }
    // ③ 实移位 + 一般源 ⇒ 一般矩阵（声明继承），算子 = A − σI
    {
        const GenMat gm = MakeGeneral();
        XfMat ga = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildGenMat(gm, arena, &ga));
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(XfEigen_BuildShifted(arena, ga, 0.75, 0.0, &m));
        XF_ASSERT_EQ(SymmetryOf(m), static_cast<int32_t>(XF_MAT_GENERAL));
        const double sigma = 0.75;
        const double err = MaxAbsDiff(OracleShifted(ga, sigma), DenseOf(m, nullptr));
        const double tol = 1.0e-12 * (MaxAbs(DenseOf(ga, nullptr)) +
                                      std::fabs(sigma) * static_cast<double>(gm.n));
        XF_ASSERT_LE(err, tol);
        std::printf("  [判据②] 实移位 + 一般源 ⇒ 声明 GENERAL（算子误差 %.3e）\n", err);
    }
    // ④ 复移位 + 一般源 ⇒ 仍是一般矩阵
    {
        const GenMat gm = MakeGeneral();
        XfMat ga = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildGenMat(gm, arena, &ga));
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(XfEigen_BuildShifted(arena, ga, 0.75, 0.125, &m));
        XF_ASSERT_EQ(SymmetryOf(m), static_cast<int32_t>(XF_MAT_GENERAL));
    }
    // ⑤ 源里**没有对角项**（对角结构性为 0）⇒ 目标必须**补出对角** −σ，
    //    否则 σ 会被无声丢掉（移位矩阵与 A 等价 ⇒ 移位求逆得到的是错的谱）
    {
        const Grid nd = WithoutDiagonal(g);
        XfMat na = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildMat(nd, XF_MAT_SYMMETRIC, arena, &na));
        const double sigma = 0.5;
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(XfEigen_BuildShifted(arena, na, sigma, 0.0, &m));
        XF_ASSERT_EQ(SymmetryOf(m), static_cast<int32_t>(XF_MAT_SYMMETRIC));
        const double err = MaxAbsDiff(OracleShifted(na, sigma), DenseOf(m, nullptr));
        const double tol = 1.0e-12 * (MaxAbs(DenseOf(na, nullptr)) +
                                      std::fabs(sigma) * static_cast<double>(nd.n));
        XF_ASSERT_LE(err, tol);
        // 对角被补出 ⇒ 目标的对角元恰为 −σ
        const std::vector<double> md = DenseOf(m, nullptr);
        for (int64_t i = 0; i < nd.n; ++i) {
            XF_ASSERT_NEAR(md[static_cast<size_t>(i) * static_cast<size_t>(nd.n) +
                             static_cast<size_t>(i)],
                           -sigma, 0.0);
        }
        // 非零元数 = 源的非零元数 + 补出的对角项数
        int64_t nnz = 0;
        XF_ASSERT_OK(XfMat_Nnz(m, &nnz));
        XF_ASSERT_EQ(nnz, static_cast<int64_t>(nd.colIdx.size()) + nd.n);
        std::printf("  [判据②] 源缺对角项 ⇒ 目标补出对角 −σ（算子误差 %.3e，nnz %lld→%lld）\n",
                    err, static_cast<long long>(nd.colIdx.size()),
                    static_cast<long long>(nnz));
    }
}

// ── 用例 4：判据③（奇异 σ 是合法结果 ⇒ 本入口不报错）────────────────────
void CaseSingularSigma(XfArena* arena, const Grid& g)
{
    XfMat a = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &a));

    // 5 点 Laplacian 的**精确**最小特征值（闭式解）⇒ A − σI 精确奇异
    const double kPi = 3.14159265358979323846;
    const double den = static_cast<double>(g.k + 1);
    const double sigma = 4.0 - 2.0 * std::cos(kPi / den) - 2.0 * std::cos(kPi / den);

    XfMat m = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfEigen_BuildShifted(arena, a, sigma, 0.0, &m), XF_OK);   // 奇异不报错
    const double err = MaxAbsDiff(OracleShifted(a, sigma), DenseOf(m, nullptr));
    const double tol = 1.0e-12 * (MaxAbs(DenseOf(a, nullptr)) +
                                  std::fabs(sigma) * static_cast<double>(g.n));
    XF_ASSERT_LE(err, tol);
    std::printf("  [判据③] 奇异 σ=%.15f ⇒ BuildShifted 返回 XF_OK（算子误差 %.3e）\n",
                sigma, err);

    // ⚠ **后半段当前不可验**：`XfMat_Factorize` 在 `xf_linalg` 里仍是桩
    //   （`Sparse/Stub.cpp` 恒返 XF_NOT_IMPLEMENTED，该入口有组员在飞）⇒ 只打印
    //   当前状态码，**不据此断言**（把「桩未落地」固化成判据是另一种假绿）。
    XfSolverOpts sopt;
    std::memset(&sopt, 0, sizeof(sopt));
    sopt.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    sopt.kind = XF_DIRECT_LDLT;
    sopt.iterativeMax = 0;
    sopt.iterativeTol = 0.0;
    sopt.fillLimit = 0;
    sopt.memoryLimitBytes = 0;
    sopt.reuseSymbolic = 0;
    const XfStatus fst = XfMat_Factorize(m, &sopt, nullptr);
    std::printf("  [判据③] 下游 XfMat_Factorize 当前状态码 = %d（该入口在飞 ⇒ 奇异报告待其落地）\n",
                static_cast<int32_t>(fst));
}

// ── 用例 5：判据④（挂接契约：阶数不匹配 / shiftInvert == 0 / 失败不写出参）──
void CaseAttachContract(XfArena* arena, const Grid& g, const GenMat& gm)
{
    // ① shiftInvert == 0 ⇒ XF_BAD_PARAM
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 4, XF_EIGEN_WHICH_SMALL, 0);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &m));
        XF_ASSERT_ST(XfEigen_AttachFactor(slot.As(), m), XF_BAD_PARAM);
    }
    // ② 求解器句柄为空 / 移位矩阵句柄为空 ⇒ XF_BAD_PARAM
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 4, XF_EIGEN_WHICH_SMALL, 1);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfMat m = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &m));
        XF_ASSERT_ST(XfEigen_AttachFactor(nullptr, m), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigen_AttachFactor(slot.As(), XF_HANDLE_NULL), XF_BAD_PARAM);
    }
    // ③ 阶数不匹配 ⇒ XF_BAD_PARAM（**先求解**的调用顺序：此时问题阶数已知）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 8, XF_EIGEN_WHICH_SMALL, 1);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfMat a = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &a));
        // 求解的**目的**是让求解器知道问题阶数（挂接契约要拿它比对）⇒ 收敛与否
        // 与本用例无关（`XF_LINALG_NO_CONVERGE` 是可诊断的数值结果，不是崩溃）。
        const XfStatus sst = XfEigen_Solve(a, XF_HANDLE_NULL, slot.As());
        XF_ASSERT_TRUE(sst == XF_OK || sst == XF_LINALG_NO_CONVERGE);
        XfMat other = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildGenMat(gm, arena, &other));                // 4 阶 ≠ n 阶
        XF_ASSERT_ST(XfEigen_AttachFactor(slot.As(), other), XF_BAD_PARAM);
        // 失败不写出参的**可观测证据**：求解器状态未被破坏（报告仍可读、内容不变）
        XfEigenReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
        XF_ASSERT_OK(XfEigen_AskReport(slot.As(), &rep));
        XF_ASSERT_EQ(rep.requested, 8);
        // 阶数匹配 ⇒ 挂接成功
        XfMat good = XF_HANDLE_NULL;
        XF_ASSERT_OK(XfEigen_BuildShifted(arena, a, 0.5, 0.0, &good));
        XF_ASSERT_OK(XfEigen_AttachFactor(slot.As(), good));
        std::printf("  [判据④] 阶数不匹配 ⇒ XF_BAD_PARAM；shiftInvert==0 ⇒ XF_BAD_PARAM；\n"
                    "          挂接成功后句柄保持原值（失败不写出参；Solve 状态 %d）\n",
                    static_cast<int32_t>(sst));
    }
    // ④ **先挂接后求解**的调用顺序：挂接时问题阶数尚不可知 ⇒ 阶数不符由
    //    `XfEigen_Solve` 入口拦（两处合起来才覆盖两种顺序）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 4, XF_EIGEN_WHICH_SMALL, 1);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfMat other = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildGenMat(gm, arena, &other));   // 4 阶
        XF_ASSERT_OK(XfEigen_AttachFactor(slot.As(), other));
        XfMat a = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildMat(g, XF_MAT_SYMMETRIC, arena, &a));   // n 阶 ≠ 4
        XF_ASSERT_ST(XfEigen_Solve(a, XF_HANDLE_NULL, slot.As()), XF_BAD_PARAM);
        std::printf("  [判据④] 先挂接后求解：阶数不符由 Solve 入口拦 ⇒ XF_BAD_PARAM\n");
    }
}

}  // namespace

int main()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));

    const int32_t k = 4;   // 每边 4 个节点 ⇒ n = 16
    const Grid g = MakeGrid(k);
    const GenMat gm = MakeGeneral();
    std::printf("[EigenShift] k=%d n=%lld；一般矩阵 n=%lld\n", k,
                static_cast<long long>(g.n), static_cast<long long>(gm.n));

    CaseNegative(arena, g);
    CaseShiftValues(arena, g);
    CaseSymmetryRules(arena, g);
    CaseSingularSigma(arena, g);
    CaseAttachContract(arena, g, gm);

    XfArena_Destroy(arena);
    XfTest::Report("EigenShift");
    return (XfTest::FailCount() == 0) ? 0 : 1;
}
