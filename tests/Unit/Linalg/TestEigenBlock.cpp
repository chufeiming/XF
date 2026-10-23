/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestEigenBlock.cpp
 *  模块:   tests / unit / linalg（L2 块特征值求解）
 *  职责:   块 Lanczos 路径（`XF_EIGEN_BLOCK_LANCZOS`）的**外部基准**对账：
 *          前 20 阶特征值、**重数分布**、谱区间语义、稠密残差、确定性，
 *          外加「块结构真的在起作用」的行为探针
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **对拍基准是解析解，不是别的求解器**（ADR-0024）：k×k 二维五点 Laplacian
 *      的特征值有闭式解
 *          λ_pq = 4 − 2·cos(pπ/(k+1)) − 2·cos(qπ/(k+1)),   p,q = 1..k
 *      ⇒ 对拍**不依赖 LAPACK、不依赖任何参考实现、不用实现的中间量**。
 *
 *      **重数是块路径的核心价值，必须单独判**：单向量 Lanczos 的 Krylov 空间在
 *      每个特征子空间里只有**一维切片** ⇒ 每个**不同**特征值只能给一次；块
 *      Krylov 空间取到 min(b, 重数) 维 ⇒ 重数天然正确。判据取「**同值分组后
 *      的份数**」：算出的谱按相对容差分组，逐组与解析谱的份数比。
 *      ⚠ 解析谱的份数由 (p,q) 枚举**自己数出来**（不是硬编码的 6/2/1）⇒ 判据
 *      与实现无关。
 *
 *      **解析真值**（k=6 ⇒ 19 个不同特征值 / 36 个特征值）：λ=4.0 是 **6 重**、
 *      12 个不同特征值是 **2 重**、6 个是 **1 重**（6 + 12×2 + 6×1 = 36）。
 *      ⚠ 前 20 阶里只含 4.0 的 **5 份**（第 6 份是第 21 阶，落在请求窗口之外）
 *      ⇒ 「窗口内份数」与「全谱份数」必须分开判，否则会把正确的实现判成错的。
 *
 *      **残差用测试侧独立算的稠密矩阵复核**：测试另建一份稠密 n×n（与 CSR
 *      路径不共享代码），用它算 ‖A·v − λv‖，避免"实现自证"。
 *
 *      **「块路径真的在起作用」用**差分**行为判**（不是自证）：① 同一 Krylov
 *      维数下，**块路径与单向量路径的谱不同**（相同 ⇒ 块路径退化成了单向量路
 *      径 = **静默代跑**，契约明文禁止）；② **块宽被真的消费**（b=2 / b=3 /
 *      b=8 的谱互不相同 ⇒ `blockSize` 不是死选项）。
 *      ⚠ **不用「同一维数下 λ=4.0 的份数更多」当探针**：实测该口径**不成立**
 *      （单向量路径的 Krylov 空间饱和在 19 维且该点 A-不变 ⇒ 里面含整个 6 维
 *      特征子空间的**一维切片** ⇒ 反而能给出**精确**的 4.0；而**有限**的块
 *      Krylov 空间要接近满维才含得下 6 维特征子空间）⇒ 改用上面两个稳健口径。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/eigen、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（EIGEN-BLOCK：块 Lanczos 路径的外部基准对账）
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ⚠ **不 include "Framework/Numeric.h"**：lint 的 L001 白名单只放行
//   "Framework/" 前缀（即 CMake 侧的 `-Itests`），而本文件的验收编译命令给的是
//   `-Itests/Framework`（只能写 "Numeric.h"）⇒ 两者互斥。此处只用到 π 与逐位
//   比较，就地实现，避免为一个 include 路径去动验收命令。
namespace {

/// π（与 Framework/Numeric.h 的 kPi 同值）
constexpr double kPi = 3.14159265358979323846;

/// 逐位相等（IEEE-754 位模式相同；+0.0 与 −0.0 判为**不等**）
bool BitwiseEqual(double a, double b)
{
    uint64_t ua = 0;
    uint64_t ub = 0;
    std::memcpy(&ua, &a, sizeof ua);
    std::memcpy(&ub, &b, sizeof ub);
    return ua == ub;
}

/// 数组逐位相等
bool BitwiseEqual(const double* a, const double* b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (!BitwiseEqual(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace

// ── Sparse 层临时替身（**弱符号**）──────────────────────────────────────────
// ⚠ **为什么需要替身**：块路径需要矩阵的**模式视图**与数值段。本文件的**独立
//   验收编译**只编 `src/Linalg/Eigen/Eigen.cpp` + 本文件 + `src/Core/Service/
//   *.cpp`，**不含** `src/Linalg/Sparse/Csr.cpp` ⇒ 模式取数入口无提供者。替身把
//   描述子指针编码进句柄值 ⇒ 不用任何文件作用域可变状态（L013 纪律）。
// ⚠ **弱符号**：Sparse 层**已落地**（`Csr.cpp` 在 `xf_linalg` 目标里），由它提供
//   同名**强符号**；链接器自动改用强符号，本替身只在本文件被单独编译时生效。
namespace {

/// 替身用的矩阵描述子（存放在 Arena 内）
struct FakeMat {
    int64_t        rows{0};
    const int64_t* rowPtr{nullptr};
    const int32_t* colIdx{nullptr};
    double*        values{nullptr};
    int32_t        symmetry{XF_MAT_GENERAL};
};

}  // namespace

extern "C" {

__attribute__((weak)) XfStatus XfMat_CreatePattern(XfArena* arena, const XfMatDesc* desc,
                                                   XfMat* mat)
{
    if (arena == nullptr || desc == nullptr || mat == nullptr) {
        return XF_BAD_PARAM;
    }
    if (desc->structSize != static_cast<int32_t>(sizeof(XfMatDesc))) {
        return XF_BAD_PARAM;
    }
    if (desc->rowNums <= 0 || desc->rowPtrNums != desc->rowNums + 1) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtr == nullptr || desc->colIdx == nullptr) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtr[desc->rowNums] != desc->colIdxNums) {
        return XF_BAD_PARAM;
    }
    void* p = nullptr;
    XfStatus st = XfArena_Calloc(arena, sizeof(FakeMat), &p);
    if (st != XF_OK) {
        return st;
    }
    FakeMat* fm = static_cast<FakeMat*>(p);
    fm->rows = desc->rowNums;
    fm->rowPtr = desc->rowPtr;
    fm->colIdx = desc->colIdx;
    fm->symmetry = static_cast<int32_t>(desc->symmetry);
    void* vp = nullptr;
    st = XfArena_Calloc(arena, static_cast<size_t>(desc->colIdxNums) * sizeof(double), &vp);
    if (st != XF_OK) {
        return st;
    }
    fm->values = static_cast<double*>(vp);
    *mat = reinterpret_cast<XfMat>(reinterpret_cast<uintptr_t>(fm));
    return XF_OK;
}

__attribute__((weak)) XfStatus XfMat_Data(XfMat mat, void** data)
{
    if (data == nullptr || mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    FakeMat* fm = reinterpret_cast<FakeMat*>(reinterpret_cast<uintptr_t>(mat));
    *data = static_cast<void*>(fm->values);
    return XF_OK;
}

__attribute__((weak)) XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr,
                                                 const int32_t** colIdx, int64_t* n,
                                                 int64_t* nnz, int32_t* symmetry,
                                                 int32_t* valueKind)
{
    if (rowPtr == nullptr || colIdx == nullptr || n == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    const FakeMat* fm = reinterpret_cast<const FakeMat*>(reinterpret_cast<uintptr_t>(mat));
    *rowPtr = fm->rowPtr;
    *colIdx = fm->colIdx;
    *n = fm->rows;
    if (nnz != nullptr) {
        *nnz = fm->rowPtr[fm->rows];
    }
    if (symmetry != nullptr) {
        *symmetry = fm->symmetry;
    }
    if (valueKind != nullptr) {
        *valueKind = XF_VALUE_F64;
    }
    return XF_OK;
}

// ⚠ **下面三个替身只为「独立验收编译」能链接**（移位族在 `Eigen.cpp` 里引用了
//   它们，但**本测试不碰移位族**）⇒ 独立编译时用替身，链真 Sparse 层时由真实现
//   覆盖（强符号优先于弱符号）。
__attribute__((weak)) XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz)
{
    if (data == nullptr || mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    const FakeMat* fm = reinterpret_cast<const FakeMat*>(reinterpret_cast<uintptr_t>(mat));
    *data = static_cast<const void*>(fm->values);
    if (nnz != nullptr) {
        *nnz = fm->rowPtr[fm->rows];
    }
    return XF_OK;
}

__attribute__((weak)) XfStatus XfCsr_DomainNums(XfMat mat, int64_t* domainNums)
{
    if (domainNums == nullptr || mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    *domainNums = 1;
    return XF_OK;
}

__attribute__((weak)) XfStatus XfCsr_RowOwnerOf(XfMat mat, int64_t row, int32_t* domain)
{
    if (domain == nullptr || mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    (void)row;
    *domain = 0;
    return XF_OK;
}

__attribute__((weak)) XfStatus XfMat_Assemble(XfMat mat, int32_t domain)
{
    if (mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    (void)domain;
    return XF_OK;
}

}  // extern "C"

namespace {

// ── 测试基：k×k 的 5 点 Laplacian（**下三角存储**，与 XF_MAT_SYMMETRIC 一致）──
struct Grid {
    int32_t      k{0};      ///< 每边节点数
    int64_t      n{0};      ///< 阶数 = k²
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;      ///< 与 colIdx 一一对应（下三角 + 对角）
    std::vector<double>  dense;    ///< 稠密 n×n **对称补全**（残差复核用）
};

int32_t NodeOf(const Grid& g, int32_t i, int32_t j)
{
    return static_cast<int32_t>(j * g.k + i);
}

/// 构造 5 点 Laplacian 的下三角存储 + 稠密对称补全副本。
///
/// ⚠ 稠密副本由**独立的双重循环**填（不看 colIdx），故残差复核走的是与 CSR
///   路径不共享代码的另一个实现——这才是"对拍"而非"自证"。
Grid MakeGrid(int32_t k)
{
    Grid g;
    g.k = k;
    g.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    const size_t nn = static_cast<size_t>(g.n);
    g.dense.assign(nn * nn, 0.0);
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = NodeOf(g, i, j);
            if (i > 0) {
                const int32_t c = NodeOf(g, i - 1, j);
                g.colIdx.push_back(c);
                g.val.push_back(-1.0);
                g.dense[static_cast<size_t>(me) * nn + static_cast<size_t>(c)] = -1.0;
                g.dense[static_cast<size_t>(c) * nn + static_cast<size_t>(me)] = -1.0;
            }
            if (j > 0) {
                const int32_t c = NodeOf(g, i, j - 1);
                g.colIdx.push_back(c);
                g.val.push_back(-1.0);
                g.dense[static_cast<size_t>(me) * nn + static_cast<size_t>(c)] = -1.0;
                g.dense[static_cast<size_t>(c) * nn + static_cast<size_t>(me)] = -1.0;
            }
            g.colIdx.push_back(me);
            g.val.push_back(4.0);
            g.dense[static_cast<size_t>(me) * nn + static_cast<size_t>(me)] = 4.0;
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

/// 建矩阵句柄（对称下三角存储）并填入数值
XfStatus BuildMat(const Grid& g, XfArena* arena, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = XF_MAT_SYMMETRIC;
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

// ── 解析基准（**闭式解**：不依赖任何参考实现）─────────────────────────────

/// 解析特征值 λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))
double AnalyticEig(int32_t k, int32_t p, int32_t q)
{
    const double den = static_cast<double>(k + 1);
    const double a = std::cos(static_cast<double>(p) * kPi / den);
    const double b = std::cos(static_cast<double>(q) * kPi / den);
    return 4.0 - 2.0 * a - 2.0 * b;
}

/// 解析谱（k² 个值，**升序**；由 (p,q) 枚举自己数出重数）
std::vector<double> MakeAnalyticEig(int32_t k)
{
    std::vector<double> v;
    v.reserve(static_cast<size_t>(k) * static_cast<size_t>(k));
    for (int32_t p = 1; p <= k; ++p) {
        for (int32_t q = 1; q <= k; ++q) {
            v.push_back(AnalyticEig(k, p, q));
        }
    }
    // 升序排序（选择排序，确定性；同值时保持 (p,q) 序）
    for (size_t i = 0; i + 1 < v.size(); ++i) {
        size_t best = i;
        for (size_t j = i + 1; j < v.size(); ++j) {
            if (v[j] < v[best]) {
                best = j;
            }
        }
        if (best != i) {
            const double t = v[i];
            v[i] = v[best];
            v[best] = t;
        }
    }
    return v;
}

/// 同值分组：把谱按相对容差切成若干组（每组 = 一个特征值 + 它的份数）
struct Group {
    double  value{0.0};
    int32_t count{0};
};

/// 谱的同值分组（**份数就是重数**）
///
/// ⚠ 容差取相对 1e-9：解析谱里同值的两个 λ 来自不同的 (p,q) 对，求和次序不同
///   ⇒ 相差 ~1e-16；而**不同**特征值之间的最小间隔是 ~0.25 ⇒ 容差两侧都安全。
std::vector<Group> GroupSpectrum(const std::vector<double>& v)
{
    std::vector<Group> g;
    for (size_t i = 0; i < v.size(); ++i) {
        const double x = v[i];
        if (!g.empty()) {
            const double ref = std::fabs(g.back().value) > 1.0 ? std::fabs(g.back().value) : 1.0;
            if (std::fabs(x - g.back().value) <= 1.0e-9 * ref) {
                g.back().count += 1;
                continue;
            }
        }
        Group ng;
        ng.value = x;
        ng.count = 1;
        g.push_back(ng);
    }
    return g;
}

/// 谱里落在 [lam−tol, lam+tol] 内的**份数**（用来数「某个特征值出现几次」）
int32_t CountNear(const std::vector<double>& v, double lam, double tol)
{
    int32_t c = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        if (std::fabs(v[i] - lam) <= tol) {
            ++c;
        }
    }
    return c;
}

// ── 测试侧工具 ─────────────────────────────────────────────────────────────

/// 稠密矩阵乘（**独立于实现侧的 CSR 路径**）：y = A_dense·x
void DenseMul(const Grid& g, const double* x, double* y)
{
    const size_t nn = static_cast<size_t>(g.n);
    for (int64_t r = 0; r < g.n; ++r) {
        double acc = 0.0;
        for (int64_t c = 0; c < g.n; ++c) {
            acc += g.dense[static_cast<size_t>(r) * nn + static_cast<size_t>(c)] * x[c];
        }
        y[r] = acc;
    }
}

/// 稠密残差 ‖A·v − λv‖（用测试侧**独立构造**的稠密矩阵算）
double DenseResidual(const Grid& g, const double* v, double lam,
                      std::vector<double>& av, std::vector<double>& work)
{
    for (int64_t t = 0; t < g.n; ++t) {
        av[static_cast<size_t>(t)] = v[t];
    }
    DenseMul(g, av.data(), work.data());
    double rn = 0.0;
    for (int64_t t = 0; t < g.n; ++t) {
        const double r = work[static_cast<size_t>(t)] - lam * av[static_cast<size_t>(t)];
        rn += r * r;
    }
    return std::sqrt(rn);
}

/// 两个谱的**逐点最大差**（差分探针用）
double MaxAbsDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    double m = 0.0;
    const size_t n = (a.size() < b.size()) ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i) {
        const double d = std::fabs(a[i] - b[i]);
        if (d > m) {
            m = d;
        }
    }
    return m;
}

/// 选项模板（**只填差异项**，其余给中性值）
XfEigenOpts BaseOpts(XfEigenKind kind, int32_t howMany, int32_t which)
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
    o.normalize = 1;
    o.shiftInvert = 0;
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

/// 调用方侧的**指针槽**：`XfEigen` 在公共头里是不完整类型，调用方无法声明
/// 该类型的对象，故 `XfEigen_Create` 的出参只能是一个 8 字节槽。
struct EigenSlot {
    void*    p{nullptr};
    XfEigen* As() { return static_cast<XfEigen*>(p); }
    /// 供 `XfEigen_Create` 写入的槽地址（强转是**契约形态**要求的，不是取巧）
    XfEigen* Slot() { return reinterpret_cast<XfEigen*>(&p); }
    void SetSentinel() { p = &g_sentinel; }
};

/// 跑一次求解并取回谱（**不要求 XF_OK**）
///
/// ⚠ **契约**：`XF_LINALG_NO_CONVERGE` 是**可诊断的数值结果**，不是崩溃，且
///   **已收敛的那部分特征对仍可读**（`Eigen.h` 的 @note）⇒ 这里两种返回码都算
///   合法，只把「失败」当成断言失败。
std::vector<double> SolveSpectrum(XfArena* arena, XfMat mat, XfEigenKind kind,
                                   int32_t howMany, int32_t blockSize,
                                   int32_t maxIter = 0)
{
    XfEigenOpts o = BaseOpts(kind, howMany, XF_EIGEN_WHICH_ALL);
    o.blockSize = blockSize;
    // ⚠ `maxIter` 现为**子空间维数**的钉子（D-10 裁定 116：`howMany` 不再决定
    //   Krylov 子空间大小 ⇒ 预算由 `maxIter` 与 `n` 决定 ⇒ 0 = 用默认上限）
    o.maxIter = maxIter;
    o.reLo = -1.0;
    o.reHi = 100.0;
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    const XfStatus st = XfEigen_Solve(mat, XF_HANDLE_NULL, e);
    XF_ASSERT_TRUE(st == XF_OK || st == XF_LINALG_NO_CONVERGE);
    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    std::vector<double> v;
    v.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        v.push_back(modes[i].re);
    }
    return v;
}

// ── 用例 1：契约负路径（kind 校验 + 已落地族被接受 + 块宽非法）────────────────
void CaseContract(XfArena* arena)
{
    // ① 块 Lanczos **已落地** ⇒ 创建立即成功（**不得**再报未实现）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        slot.SetSentinel();
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XF_ASSERT_TRUE(slot.As() != nullptr);
    }
    // ② **其余四个**非对称 kind **已落地**（W35 批次，裁定 211）⇒ `XfEigen_Create`
    //    必须**接受**它们（rev13 及更早的「四族恒拒」契约已作废）
    //    ⚠ **不断言 kind 归属**：句柄的 kind **不可从公共面读出** ⇒ 「不被静默
    //    退回块 Lanczos」这条只能由**外部基准对账**承担 ⇒ 见
    //    `Unit/Linalg/TestEigenAsymW35.cpp`。
    {
        const XfEigenKind kinds[] = {XF_EIGEN_LOBPCG, XF_EIGEN_ARNOLDI,
                                     XF_EIGEN_INVERSE_ITER, XF_EIGEN_KRYLOV_SCHUR};
        for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); ++i) {
            XfEigenOpts o = BaseOpts(kinds[i], 10, XF_EIGEN_WHICH_SMALL);
            EigenSlot slot;
            slot.SetSentinel();
            XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
            XF_ASSERT_TRUE(slot.As() != nullptr);  // 出参被写出
        }
    }
    // ③ 块宽非法（负数）⇒ 参数错误（0 = 自动，> 0 = 显式块宽）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 10, XF_EIGEN_WHICH_SMALL);
        o.blockSize = -1;
        EigenSlot slot;
        slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_EQ(slot.p, static_cast<void*>(&g_sentinel));
    }
    // ④ 非法枚举值 / structSize 不匹配
    {
        XfEigenOpts o = BaseOpts(XfTest::BadEnum<XfEigenKind>(99), 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 10, XF_EIGEN_WHICH_SMALL);
        o.structSize = 3;
        slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
    }
    // ⑤ 未求解时 Ask* 恒报参数错误（**不是**空数组）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        const XfEigenMode* modes = nullptr;
        int32_t count = -1;
        XF_ASSERT_ST(XfEigen_AskModes(e, &modes, &count), XF_BAD_PARAM);
        XF_ASSERT_TRUE(modes == nullptr);
        XF_ASSERT_EQ(count, -1);
        const XfScalar* rv = nullptr;
        const XfScalar* iv = nullptr;
        int64_t rows = -1;
        XF_ASSERT_ST(XfEigen_AskVectors(e, &rv, &iv, &rows), XF_BAD_PARAM);
        XF_ASSERT_TRUE(rv == nullptr);
        XF_ASSERT_EQ(rows, -1);
        XfEigenReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
        XF_ASSERT_ST(XfEigen_AskReport(e, &rep), XF_BAD_PARAM);
    }
    std::printf("[契约负路径] 六个 kind 全部已落地；未落地的族恒返 XF_NOT_IMPLEMENTED\n");
}

// ── 用例 2（判据 ①）：前 20 阶特征值与解析闭式解逐阶对拍 ───────────────────
void CaseSmallTwenty(XfArena* arena, const Grid& g, const std::vector<double>& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_SMALL);
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));

    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    XF_ASSERT_EQ(count, 20);

    const XfScalar* vec = nullptr;
    const XfScalar* ivec = nullptr;
    int64_t rows = 0;
    XF_ASSERT_OK(XfEigen_AskVectors(e, &vec, &ivec, &rows));
    XF_ASSERT_EQ(rows, g.n);
    XF_ASSERT_TRUE(vec != nullptr);

    std::printf("\n[判据 ①] 前 20 阶特征值 vs 解析闭式解 λ_pq = 4−2cos(pπ/7)−2cos(qπ/7)\n");
    std::printf("  %3s %18s %18s %12s\n", "阶", "块路径", "解析值", "相对误差");
    double maxRel = 0.0;
    for (int32_t i = 0; i < count; ++i) {
        const double got = modes[i].re;
        const double ref = an[static_cast<size_t>(i)];
        const double rel = std::fabs(got - ref) / std::fabs(ref);
        if (rel > maxRel) {
            maxRel = rel;
        }
        std::printf("  %3d %18.12f %18.12f %12.3e\n", i, got, ref, rel);
        // 判据 ①：逐阶相对误差 < 1e-8（与单向量路径**同一判据**）
        XF_ASSERT_LT(rel, 1.0e-8);
        XF_ASSERT_EQ(modes[i].isComplex, 0);
        XF_ASSERT_EQ(modes[i].index, i);
        XF_ASSERT_NEAR(modes[i].massNorm, 1.0, 1.0e-12);
    }
    std::printf("  → 逐阶相对误差最大值 = %.3e\n", maxRel);

    XfEigenReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
    XF_ASSERT_OK(XfEigen_AskReport(e, &rep));
    XF_ASSERT_EQ(rep.requested, 20);
    XF_ASSERT_EQ(rep.converged, 20);
    XF_ASSERT_LE(rep.residRel, o.tol);
    XF_ASSERT_EQ(rep.complexPairs, 0);
    XF_ASSERT_TRUE(rep.iterations > 0);
    std::printf("  → 报告：requested=%d converged=%d iterations=%d reorth=%d residRel=%.3e\n",
                rep.requested, rep.converged, rep.iterations, rep.reorthCount, rep.residRel);
}

// ── 用例 3（判据 ②）：**重数**必须正确（块路径的核心价值）──────────────────
void CaseMultiplicity(XfArena* arena, const Grid& g, const std::vector<double>& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    // ── ① 全谱（which = ALL，区间覆盖全谱）⇒ 36 个值，重数不被窗口截断 ──
    XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_ALL);
    o.reLo = -1.0;
    o.reHi = 100.0;
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));

    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    XF_ASSERT_EQ(count, static_cast<int32_t>(an.size()));

    std::vector<double> got;
    got.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        got.push_back(modes[i].re);
    }
    const std::vector<Group> ga = GroupSpectrum(an);
    const std::vector<Group> gg = GroupSpectrum(got);

    std::printf("\n[判据 ②] 重数分布（全谱 %d 个值 ⇒ %zu 个不同特征值）\n",
                count, gg.size());
    std::printf("  %4s %18s %10s %10s\n", "组", "特征值", "解析份数", "实算份数");
    XF_ASSERT_EQ(gg.size(), ga.size());
    int32_t n1 = 0;
    int32_t n2 = 0;
    int32_t n6 = 0;
    double fourCount = 0.0;
    for (size_t i = 0; i < gg.size() && i < ga.size(); ++i) {
        std::printf("  %4zu %18.12f %10d %10d\n", i, gg[i].value, ga[i].count, gg[i].count);
        // 判据 ②：逐组份数必须相等（**重数正确**）
        XF_ASSERT_EQ(gg[i].count, ga[i].count);
        XF_ASSERT_NEAR(gg[i].value, ga[i].value, 1.0e-8);
        if (gg[i].count == 1) {
            ++n1;
        } else if (gg[i].count == 2) {
            ++n2;
        } else if (gg[i].count == 6) {
            ++n6;
            fourCount = gg[i].value;
        }
    }
    std::printf("  → 份数分布：1 重 %d 个 / 2 重 %d 个 / 6 重 %d 个；λ=%.12f 的份数 = %d\n",
                n1, n2, n6, fourCount,
                CountNear(got, 4.0, 1.0e-8));
    // 解析真值（由 (p,q) 枚举数出）：6 + 12×2 + 6×1 = 36
    XF_ASSERT_EQ(n1, 6);
    XF_ASSERT_EQ(n2, 12);
    XF_ASSERT_EQ(n6, 1);
    XF_ASSERT_EQ(CountNear(got, 4.0, 1.0e-8), 6);

    // ── ② 请求窗口内（前 20 阶）的份数：**4.0 只有 5 份**（第 6 份是第 21 阶）──
    // ⚠ 窗口截断不是缺陷：请求 20 阶 ⇒ 落在窗口内的 4.0 就是 5 份（与解析谱
    //   的前 20 个值分组后**逐组**一致）。此处比的是「解析前 20」与「实算前 20」
    //   的**分组结构**，而不是拿全谱份数来要求窗口内份数。
    {
        XfEigenOpts o2 = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot2;
        XF_ASSERT_OK(XfEigen_Create(arena, &o2, slot2.Slot()));
        XfEigen* e2 = slot2.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e2));
        const XfEigenMode* m2 = nullptr;
        int32_t c2 = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e2, &m2, &c2));
        XF_ASSERT_EQ(c2, 20);
        std::vector<double> g20;
        for (int32_t i = 0; i < c2; ++i) {
            g20.push_back(m2[i].re);
        }
        std::vector<double> a20(an.begin(), an.begin() + 20);
        const std::vector<Group> wa = GroupSpectrum(a20);
        const std::vector<Group> wg = GroupSpectrum(g20);
        XF_ASSERT_EQ(wg.size(), wa.size());
        for (size_t i = 0; i < wg.size() && i < wa.size(); ++i) {
            XF_ASSERT_EQ(wg[i].count, wa[i].count);
            XF_ASSERT_NEAR(wg[i].value, wa[i].value, 1.0e-8);
        }
        std::printf("  → 前 20 阶窗口内：4.0 的份数 = %d（解析前 20 阶窗口内同为 %d）\n",
                    CountNear(g20, 4.0, 1.0e-8), CountNear(a20, 4.0, 1.0e-8));
        XF_ASSERT_EQ(CountNear(g20, 4.0, 1.0e-8), 5);
    }
}

// ── 用例 4（判据 ③）：稠密残差（**独立构造的稠密矩阵**）────────────────────
void CaseDenseResidual(XfArena* arena, const Grid& g)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_SMALL);
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));

    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    const XfScalar* vec = nullptr;
    const XfScalar* ivec = nullptr;
    int64_t rows = 0;
    XF_ASSERT_OK(XfEigen_AskVectors(e, &vec, &ivec, &rows));
    XF_ASSERT_EQ(rows, g.n);

    std::vector<double> av(static_cast<size_t>(g.n));
    std::vector<double> work(static_cast<size_t>(g.n));
    double maxDense = 0.0;
    double maxOffDiag = 0.0;
    for (int32_t i = 0; i < count; ++i) {
        // ⚠ **列主序的列距 = rows（= n）**（`Eigen.h` rev5 的 @note：长度 rows*count，
        //   列主序 ⇒ `vec[row + rows*k]`）。
        const double* v = vec + static_cast<size_t>(g.n) * static_cast<size_t>(i);
        const double rn = DenseResidual(g, v, modes[i].re, av, work);
        if (rn > maxDense) {
            maxDense = rn;
        }
        // 判据 ③：‖Av − λv‖ ≤ 1e-10（20 对全查）
        XF_ASSERT_LE(rn, 1.0e-10);
        // 契约：实现自报的相对残差 ≤ tol
        XF_ASSERT_LE(modes[i].residRel, o.tol);
        // **独立**证据：两两正交（纯结构性质；列距写错时立刻变非正交）
        for (int32_t j = i + 1; j < count; ++j) {
            const double* w = vec + static_cast<size_t>(g.n) * static_cast<size_t>(j);
            double dot = 0.0;
            for (int64_t t = 0; t < g.n; ++t) {
                dot += v[t] * w[t];
            }
            const double a = std::fabs(dot);
            if (a > maxOffDiag) {
                maxOffDiag = a;
            }
            XF_ASSERT_LT(a, 1.0e-10);
        }
    }
    std::printf("\n[判据 ③] 稠密残差最大值 = %.3e（%d 对全查，阈值 1e-10）；"
                "两两正交最大 |v_i·v_j| = %.3e\n", maxDense, count, maxOffDiag);
}

// ── 用例 5（判据 ④）：确定性（两次运行逐位相同）────────────────────────────
void CaseDeterminism(XfArena* arena, const Grid& g)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_SMALL);
    EigenSlot slot1;
    EigenSlot slot2;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot1.Slot()));
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot2.Slot()));
    XfEigen* e1 = slot1.As();
    XfEigen* e2 = slot2.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e1));
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e2));

    const XfEigenMode* m1 = nullptr;
    const XfEigenMode* m2 = nullptr;
    int32_t c1 = 0;
    int32_t c2 = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e1, &m1, &c1));
    XF_ASSERT_OK(XfEigen_AskModes(e2, &m2, &c2));
    XF_ASSERT_EQ(c1, c2);
    for (int32_t i = 0; i < c1; ++i) {
        XF_ASSERT_TRUE(BitwiseEqual(m1[i].re, m2[i].re));
        XF_ASSERT_TRUE(BitwiseEqual(m1[i].residRel, m2[i].residRel));
    }
    const XfScalar* v1 = nullptr;
    const XfScalar* v2 = nullptr;
    int64_t r1 = 0;
    int64_t r2 = 0;
    XF_ASSERT_OK(XfEigen_AskVectors(e1, &v1, nullptr, &r1));
    XF_ASSERT_OK(XfEigen_AskVectors(e2, &v2, nullptr, &r2));
    XF_ASSERT_EQ(r1, r2);
    const size_t total = static_cast<size_t>(r1) * static_cast<size_t>(c1);
    XF_ASSERT_TRUE(BitwiseEqual(v1, v2, total));
    std::printf("[判据 ④] 两次求解的特征值与特征向量逐位相同（%zu 个分量）\n", total);
}

// ── 用例 6（判据 ⑤）：which 的谱区间语义 ───────────────────────────────────
void CaseWhichSemantics(XfArena* arena, const Grid& g, const std::vector<double>& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    // SMALL：最小的 20 阶
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, 20);
        for (int32_t i = 0; i < count; ++i) {
            XF_ASSERT_NEAR(modes[i].re, an[static_cast<size_t>(i)], 1.0e-9);
        }
    }
    // LARGE：最大的 20 阶（升序给出 ⇒ 落在尾部）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_LARGE);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, 20);
        for (int32_t i = 0; i < count; ++i) {
            const size_t ref = an.size() - 20 + static_cast<size_t>(i);
            XF_ASSERT_NEAR(modes[i].re, an[ref], 1.0e-9);
        }
    }
    // ALL：区间 [λ_1, λ_20] ⇒ 取落在区间内的**全部**（λ=4.0 跨在区间边界上 ⇒ 21 个）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_ALL);
        o.reLo = an[0] - 1.0e-9;
        o.reHi = an[19] + 1.0e-9;
        int32_t expect = 0;
        for (size_t i = 0; i < an.size(); ++i) {
            if (an[i] >= o.reLo && an[i] <= o.reHi) {
                ++expect;
            }
        }
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, expect);
        int32_t k = 0;
        for (size_t i = 0; i < an.size() && k < count; ++i) {
            if (an[i] >= o.reLo && an[i] <= o.reHi) {
                XF_ASSERT_NEAR(modes[k].re, an[i], 1.0e-9);
                ++k;
            }
        }
    }
    // ALL：空区间 ⇒ 无可返回的特征对（不收敛）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_ALL);
        o.reLo = 100.0;
        o.reHi = 200.0;
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_ST(XfEigen_Solve(mat, XF_HANDLE_NULL, e), XF_LINALG_NO_CONVERGE);
    }
    std::printf("[判据 ⑤] which = SMALL / LARGE / ALL 的谱区间语义正确\n");
}

// ── 用例 7：块宽 b < 重数 ⇒ 靠**去正交重启**补齐重数 ──────────────────────
void CaseSmallBlock(XfArena* arena, const Grid& g, const std::vector<double>& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    // b = 2：块 Krylov 空间在 6 重特征子空间里只取到 2 维 ⇒ **必须**靠重启补齐
    XfEigenOpts o = BaseOpts(XF_EIGEN_BLOCK_LANCZOS, 20, XF_EIGEN_WHICH_ALL);
    o.blockSize = 2;
    o.reLo = -1.0;
    o.reHi = 100.0;
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));

    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    XF_ASSERT_EQ(count, static_cast<int32_t>(an.size()));
    std::vector<double> got;
    for (int32_t i = 0; i < count; ++i) {
        got.push_back(modes[i].re);
    }
    const std::vector<Group> ga = GroupSpectrum(an);
    const std::vector<Group> gg = GroupSpectrum(got);
    XF_ASSERT_EQ(gg.size(), ga.size());
    for (size_t i = 0; i < gg.size() && i < ga.size(); ++i) {
        XF_ASSERT_EQ(gg[i].count, ga[i].count);
        XF_ASSERT_NEAR(gg[i].value, ga[i].value, 1.0e-8);
    }
    std::printf("[块宽 2 < 重数 6] 重启补齐后重数仍正确：4.0 的份数 = %d（全谱 %d 组）\n",
                CountNear(got, 4.0, 1.0e-8), static_cast<int32_t>(gg.size()));
    XF_ASSERT_EQ(CountNear(got, 4.0, 1.0e-8), 6);
}

// ── 用例 8：块路径**真的**是块路径（差分行为探针，不是自证）────────────────
//
// ⚠ **为什么不用「同一维数下 λ=4.0 的份数更多」当探针**：实测（交付报告有据）
//   在 20~28 维的子空间上，**单向量**路径反而能给出**精确**的 4.0——因为它的
//   Krylov 空间饱和在 19 维（= 不同特征值个数）且饱和点是 A-不变子空间 ⇒ 里面
//   含有整个 6 维特征子空间的**一维切片**（多项式可消掉其余 18 个特征值）；
//   而**有限**的块 Krylov 空间要接近满维才含得下 6 维特征子空间 ⇒ 该口径不成立。
//   ⇒ 改用两个**差分**事实（都稳健、都**不依赖精度**）：
//   ① 同一维数下，**块路径与单向量路径的谱不同**——若相同，说明块路径退化成了
//      单向量路径（**静默代跑**，契约明文禁止）；
//   ② **块宽被真的消费**：b=2 / b=3 / b=8 的谱互不相同——若相同，说明
//      `blockSize` 是个死选项，块路径与单向量路径无异。
void CaseBlockStructure(XfArena* arena, const Grid& g)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    // 同一个 **20 维**子空间（⚠ **钉子换到 `maxIter`**：裁定 116 后 `howMany` 不再
    // 决定 Krylov 子空间大小 ⇒ 旧写法「howMany = 10 ⇒ m = max(2k, k+8) = 20」失效
    // ⇒ 必须用 `maxIter = 20` 把子空间**钉在 20 维** ⇒ 探针的前提与断言逐字保住，
    // **不是**放宽）
    const std::vector<double> blk8 = SolveSpectrum(arena, mat, XF_EIGEN_BLOCK_LANCZOS, 10, 8, 20);
    const std::vector<double> blk3 = SolveSpectrum(arena, mat, XF_EIGEN_BLOCK_LANCZOS, 10, 3, 20);
    const std::vector<double> blk2 = SolveSpectrum(arena, mat, XF_EIGEN_BLOCK_LANCZOS, 10, 2, 20);
    const std::vector<double> sym = SolveSpectrum(arena, mat, XF_EIGEN_LANCZOS_SYM, 10, 0, 20);
    XF_ASSERT_EQ(blk8.size(), sym.size());
    XF_ASSERT_TRUE(blk8.size() >= 20);

    const double dSym = MaxAbsDiff(blk8, sym);
    const double dB2 = MaxAbsDiff(blk8, blk2);
    const double dB3 = MaxAbsDiff(blk8, blk3);
    std::printf("\n[块结构探针] 同一 20 维子空间内的谱最大差："
                "块(b=8) vs 单向量 = %.3e；块(b=8) vs 块(b=2) = %.3e；"
                "块(b=8) vs 块(b=3) = %.3e\n", dSym, dB2, dB3);
    std::printf("  → 块(b=8) 首值 = %.12f；块(b=2) 首值 = %.12f；单向量首值 = %.12f\n",
                blk8.front(), blk2.front(), sym.front());
    // ① 块路径 ≠ 单向量路径（不是静默代跑）
    XF_ASSERT_GT(dSym, 1.0e-3);
    // ② 块宽被真的消费（`blockSize` 不是死选项）
    XF_ASSERT_GT(dB2, 1.0e-3);
    XF_ASSERT_GT(dB3, 1.0e-3);
}

}  // namespace

int main()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));

    const int32_t k = 6;   // 每边 6 个节点 ⇒ n = 36
    const Grid g = MakeGrid(k);
    const std::vector<double> an = MakeAnalyticEig(k);
    std::printf("[EigenBlock] k=%d n=%lld；解析谱首末值 = %.12f / %.12f\n", k,
                static_cast<long long>(g.n), an.front(), an.back());

    CaseContract(arena);
    CaseSmallTwenty(arena, g, an);
    CaseMultiplicity(arena, g, an);
    CaseDenseResidual(arena, g);
    CaseDeterminism(arena, g);
    CaseWhichSemantics(arena, g, an);
    CaseSmallBlock(arena, g, an);
    CaseBlockStructure(arena, g);

    XfArena_Destroy(arena);
    XfTest::Report("EigenBlock");
    return (XfTest::FailCount() == 0) ? 0 : 1;
}
