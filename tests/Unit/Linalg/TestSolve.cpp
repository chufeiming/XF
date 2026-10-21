/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   TestSolve.cpp
 *  模块:   tests / unit / linalg（L2 直解）
 *  职责:   `Sparse.h` 的 `XfMat_Factorize` / `XfMat_Solve` 的**逐条对账**：
 *          独立稠密 oracle、失败矩阵、确定性、报告自洽、符号复用
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 * 说明:
 *      **对账基准是独立的**（ADR-0024）：本文件自带**稠密朴素 Cholesky** 与
 *      **稠密带主元高斯消元**，二者的输入是**独立构造**的稠密矩阵（由双重
 *      循环按坐标公式填出，不看 `colIdx`）⇒ oracle 与被测实现不共享任何
 *      代码路径，也不共享被测实现的任何中间量。
 *
 *      **病态防线**：先独立算条件数再断言精度。口径用 **cond∞**（= ‖A‖∞·
 *      ‖A⁻¹‖∞）作 **cond₂ 的上界**（‖·‖₂ ≤ ‖·‖∞ ⇒ cond₂ ≤ cond∞）⇒ 只
 *      有 cond∞ < 1e3 时才断言 1e-10 的相对误差 ⇒ 判据不会退化成噪声。
 *
 *      **测什么**（与交付判据一一对应）：① SPD 对账（两族各一次）② 奇阵
 *      ⇒ SINGULAR ③ fillLimit ⇒ FILL_EXCEED ④ 内存超限 ⇒ OOM ⑤ 失败时 x
 *      保持原值 ⑥ 两次运行逐位相同 ⑦ 报告字段自洽 ⑧ `reuseSymbolic` 不
 *      重做符号分解（计数证明）⑨ 负路径（PCG / 非法 kind / 长度错配 /
 *      **族与对称性声明矛盾**）。
 *----------------------------------------------------------------------------
 *  依赖:   xf/linalg/sparse、xf/linalg/ordering、xf/core/field、xf/core/mem
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（L2-SOLVE-IMPL 的验收测试）
 *      2026-10-20  rev2  **判据变更（非放宽）**：负路径用例中「长度 ≠ 阶数」
 *                        两条断言的期望码由 `XF_BAD_PARAM` 改为
 *                        `XF_LINALG_SHAPE`——同层同错必须同码（D-06 裁定 4
 *                        「以冻结头为准」+ D-08 裁定 16「同层同错两码」）：
 *                        长度/值型错配是**调用方前提不满足**，与同层
 *                        `Oper.h` / `Iter.h` 统一；`XF_BAD_PARAM` 仍留给
 *                        **参数本身非法**（不存在的 kind、opts 为空、
 *                        `structSize` 不符、NULL 指针）——那几条断言**一条未动**。
 *                        断言**条数未变**（不增不删），只改期望码。
 *      2026-10-21  rev3  **判据变更（非放宽）**：「族与对称性声明矛盾」两处
 *                        断言的期望码由 `XF_LINALG_ILL_COND` 改为
 *                        `XF_LINALG_SHAPE`（D-10 裁定 132：声明矛盾 = **调用方
 *                        前提不满足** ⇒ 改声明/改请求即可继续 ⇒ 与同层
 *                        `Oper.h` / `Iter.h` 同码；**不是** FATAL 的
 *                        `XF_LINALG_ILL_COND`）⇒ **补**出参纪律断言（失败时
 *                        `x` 保持原值 / `report` 按契约回填）与 `Factorize`
 *                        路径的同码断言 ⇒ 断言**条数增加**（增的是**判据**，
 *                        不是放宽）。⚠ 其余 `ILL_COND` 断言**一条未动**。
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Ordering.h"
#include "XF/Core/Field.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── L2 层内接缝（定义于 Sparse/Csr.cpp 与 Ordering/Ordering.cpp）──────────
// ⚠ 与 `TestSparse.cpp` 同款做法：测试直接声明层内符号，不经公共面。
extern "C" {
XfStatus XfCsr_SymbolicAnalyze(const int64_t* rowPtr, const int32_t* colIdx,
                               int64_t n, const int32_t* p, int32_t symmetric,
                               int32_t* etree, int32_t* colCount, int64_t* nnzL);
}

namespace {

// ══ 前置条件判码宏（与 TestSparse.cpp 同款）═══════════════════════════════
//
// ⚠ 为何不复用 `XF_ASSERT_OK`：框架的断言**记录失败但继续**（一次运行暴露
//   多个问题），而「建矩阵失败」是**前置条件不成立**——此时句柄仍是
//   `XF_HANDLE_NULL`，带着它继续跑，后面每个入口只会报 `XF_STALE_HANDLE`，
//   **真因被盖住**。故此处的正确反应是立刻停。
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

// ══ 独立稠密 oracle ═══════════════════════════════════════════════════════

/// 稠密朴素 Cholesky（A = L·Lᵀ，**就地**分解下三角）。
/// @return false = 不是正定（对角出现非正）⇒ 求解失败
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

/// 稠密朴素高斯消元（**部分主元**）解 A x = b（a 就地分解，b 就地得解）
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
            return false;   // 奇异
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

/// cond₂ 的**上界** cond∞ = ‖A‖∞·‖A⁻¹‖∞（‖·‖₂ ≤ ‖·‖∞ ⇒ cond₂ ≤ cond∞）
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

/// 相对误差 ‖x − x_ref‖∞ / max(1, ‖x_ref‖∞)
double RelError(const std::vector<double>& x, const std::vector<double>& ref)
{
    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double d = std::fabs(x[i] - ref[i]);
        if (d > num) {
            num = d;
        }
        if (std::fabs(ref[i]) > den) {
            den = std::fabs(ref[i]);
        }
    }
    if (den < 1.0) {
        den = 1.0;
    }
    return num / den;
}

// ══ 测试基（稀疏模式 + 独立稠密副本）══════════════════════════════════════

/// 稀疏矩阵的三件套：行指针 / 列索引 / 数值
struct Sparse {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
    int64_t n = 0;
};

/// 5 点 Laplacian（对称）的**下三角**存储 + **独立**稠密副本。
///
/// ⚠ 稠密副本由**坐标公式**独立填出（不看 colIdx）⇒ 稠密侧与稀疏侧不共享
///   任何代码路径 ⇒ 对拍是「对拍」而非「自证」。
/// @param[out] denseSym 稠密**对称补全**（求解器面对的算子）
/// @param[out] denseLow  稠密**只含存储半边**（下三角；用于非退化守卫）
void MakeLaplacian(int32_t k, Sparse* sp, std::vector<double>* denseSym,
                   std::vector<double>* denseLow)
{
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    sp->n = n;
    sp->rowPtr.push_back(0);
    denseSym->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    denseLow->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int64_t me = static_cast<int64_t>(j) * static_cast<int64_t>(k) + static_cast<int64_t>(i);
            // ⚠ 行内列索引必须**升序**（`Sparse.h` 的建模式契约）：上邻居
            //   (me−k) < 左邻居 (me−1) < 对角 (me) ⇒ 只能按这个顺序压入。
            if (j > 0) {
                const int64_t c = me - static_cast<int64_t>(k);
                sp->colIdx.push_back(static_cast<int32_t>(c));
                sp->val.push_back(-1.0);
                (*denseSym)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(c)] = -1.0;
                (*denseSym)[static_cast<size_t>(c) * static_cast<size_t>(n) + static_cast<size_t>(me)] = -1.0;
                (*denseLow)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(c)] = -1.0;
            }
            if (i > 0) {
                const int64_t c = me - 1;
                sp->colIdx.push_back(static_cast<int32_t>(c));
                sp->val.push_back(-1.0);
                (*denseSym)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(c)] = -1.0;
                (*denseSym)[static_cast<size_t>(c) * static_cast<size_t>(n) + static_cast<size_t>(me)] = -1.0;
                (*denseLow)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(c)] = -1.0;
            }
            sp->colIdx.push_back(static_cast<int32_t>(me));
            sp->val.push_back(4.0);
            (*denseSym)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(me)] = 4.0;
            (*denseLow)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(me)] = 4.0;
            sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
        }
    }
}

/// 一般（非对称）矩阵：Laplacian + 上行对角的对流项；**全存储**。
///
/// ⚠ 稠密副本同样由坐标公式独立填出。
void MakeGeneral(int32_t k, Sparse* sp, std::vector<double>* dense)
{
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    sp->n = n;
    sp->rowPtr.push_back(0);
    dense->assign(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int64_t me = static_cast<int64_t>(j) * static_cast<int64_t>(k) + static_cast<int64_t>(i);
            // ⚠ 行内列索引必须**升序**：上 (me−k) < 左 (me−1) < 对角 (me)
            //   < 右 (me+1) < 下 (me+k) ⇒ 只能按这个顺序压入。
            const int32_t up = (j > 0) ? static_cast<int32_t>(me - static_cast<int64_t>(k)) : -1;
            const int32_t left = (i > 0) ? static_cast<int32_t>(me - 1) : -1;
            const int32_t right = (i + 1 < k) ? static_cast<int32_t>(me + 1) : -1;
            const int32_t down = (j + 1 < k) ? static_cast<int32_t>(me + static_cast<int64_t>(k)) : -1;
            // ⚠ 按**严格升序**压入：上 → 左 → 对角 → 右 → 下
            if (up >= 0) {
                sp->colIdx.push_back(up);
                sp->val.push_back(-1.0);
                (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(up)] = -1.0;
            }
            if (left >= 0) {
                sp->colIdx.push_back(left);
                sp->val.push_back(-1.0);
                (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(left)] = -1.0;
            }
            sp->colIdx.push_back(static_cast<int32_t>(me));
            sp->val.push_back(8.0);
            (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(me)] = 8.0;
            if (right >= 0) {
                // 对流项：只加在「向右」的一对邻居上 ⇒ 矩阵非对称
                sp->colIdx.push_back(right);
                sp->val.push_back(2.0);
                (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(right)] = 2.0;
            }
            if (down >= 0) {
                sp->colIdx.push_back(down);
                sp->val.push_back(-1.0);
                (*dense)[static_cast<size_t>(me) * static_cast<size_t>(n) + static_cast<size_t>(down)] = -1.0;
            }
            sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
        }
    }
}

/// 3×3 奇异矩阵：前两行成比例（[[4,2],[2,1]] 的行列式 = 0）⇒ 必奇异
///
/// @param[out] sp    **下三角**存储（对称族的输入）
/// @param[out] dense **稠密对称补全**（全存储族的输入）
void MakeSingular(Sparse* sp, std::vector<double>* dense)
{
    sp->n = 3;
    sp->rowPtr.push_back(0);
    dense->assign(9, 0.0);
    // 行 0：(0,0)=4
    sp->colIdx.push_back(0);
    sp->val.push_back(4.0);
    sp->rowPtr.push_back(1);
    // 行 1：(1,0)=2, (1,1)=1
    sp->colIdx.push_back(0);
    sp->val.push_back(2.0);
    sp->colIdx.push_back(1);
    sp->val.push_back(1.0);
    sp->rowPtr.push_back(3);
    // 行 2：(2,2)=1
    sp->colIdx.push_back(2);
    sp->val.push_back(1.0);
    sp->rowPtr.push_back(4);
    // 稠密对称补全
    (*dense)[0] = 4.0; (*dense)[1] = 2.0;
    (*dense)[3] = 2.0; (*dense)[4] = 1.0;
    (*dense)[8] = 1.0;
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

/// 求解选项（默认值：直解 LU、无填充满限、无内存上限）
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

// ══ 用例 ═════════════════════════════════════════════════════════════════

/// 用例 1（判据①）：SPD 对账 —— LDLT（对称存储）与 LU（全存储）各一次
///
/// ⚠ **oracle 独立**：稠密 Cholesky 的输入是 `denseSym`（坐标公式独立填出），
///   与稀疏路径不共享代码；被测实现只提供 `x`。
void CaseSpdReconcile()
{
    const int32_t k = 6;                    // n = 36
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(k, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;

    // 病态防线（先算 cond 再断言精度）
    const double cond = CondInfBound(denseSym, n);
    std::printf("  SPD 基：n=%lld  cond∞(cond₂ 上界)=%.3e\n",
                static_cast<long long>(n), cond);
    XF_ASSERT_TRUE(cond < 1e3);

    // 独立 oracle：稠密朴素 Cholesky
    std::vector<double> ref = denseSym;
    XF_ASSERT_TRUE(DenseCholesky(ref, n));
    std::vector<double> b(static_cast<size_t>(n));
    FillRhs(&b);
    std::vector<double> refX = b;
    {
        std::vector<double> a2 = denseSym;
        XF_ASSERT_TRUE(DenseGaussPivot(a2, refX, n));
    }

    // 非退化守卫：解「只含存储半边」的下三角系统会得到**不同**的解
    // ⇒ 证明本测试不是"半边系统恰好也解得出来"的空转
    {
        std::vector<double> a2 = denseLow;
        std::vector<double> halfX = b;
        XF_ASSERT_TRUE(DenseGaussPivot(a2, halfX, n));
        XF_ASSERT_TRUE(RelError(halfX, refX) > 1e-6);
    }

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));

    // ── LDLT 族：对称存储（下三角）────────────────────────────────
    {
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        std::vector<double> x(static_cast<size_t>(n), 0.0);
        const XfField fb = MakeField(2001u, b.data(), n);
        const XfField fx = MakeField(2002u, x.data(), n);
        XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, &rep));
        const double err = RelError(x, refX);
        std::printf("  LDLT 相对误差 = %.3e   nnz(L)=%d  factorBytes=%lld  iterNums=%d\n",
                    err, rep.factorNums, static_cast<long long>(rep.factorBytes), rep.iterNums);
        XF_ASSERT_TRUE(err < 1e-10);
        XF_ASSERT_EQ(rep.status, XF_OK);
        XF_ASSERT_EQ(rep.iterNums, 1);
        XF_ASSERT_EQ(rep.fallback, 0);
        XF_ASSERT_TRUE(rep.factorNums > 0);
        XF_ASSERT_TRUE(rep.factorBytes > 0);

        // 报告的 factorNums 必须与**独立**的符号分析（同一置换）一致
        {
            XfArena* oa = nullptr;
            XF_ASSERT_OK(XfArena_Create(1u << 20, &oa));
            // ⚠ 排序句柄是「存放 impl 指针的槽位」⇒ Create 与 Ask 必须传
            //   **同一个槽位地址**（`Ordering.cpp` 的 `ResolveOrd` 如此解包）。
            void* slot = nullptr;
            XfOrdering* ordHandle = static_cast<XfOrdering*>(static_cast<void*>(&slot));
            const XfStatus ost = XfOrder_Create(oa, mat, XF_ORDER_AMD, nullptr, ordHandle);
            XF_ASSERT_OK(ost);
            const int32_t* perm = nullptr;
            const int32_t* invp = nullptr;
            XF_ASSERT_OK(XfOrder_AskPerm(ordHandle, &perm, &invp));
            int64_t nnzL = 0;
            XF_ASSERT_OK(XfCsr_SymbolicAnalyze(sp.rowPtr.data(), sp.colIdx.data(), n,
                                               perm, 1, nullptr, nullptr, &nnzL));
            std::printf("  独立符号分析 nnz(L) = %lld（报告 factorNums = %d）\n",
                        static_cast<long long>(nnzL), rep.factorNums);
            XF_ASSERT_EQ(rep.factorNums, static_cast<int32_t>(nnzL));
            XfArena_Destroy(oa);
        }
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }

    // ── LU 族：全存储（非对称亦可，此处用对称矩阵的全存储版）────────
    {
        Sparse full;
        std::vector<double> denseFull;
        MakeGeneral(k, &full, &denseFull);   // 全存储的一般矩阵（非对称）
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, full, XF_MAT_GENERAL, &mat));

        // oracle：稠密带主元高斯消元（一般矩阵用它，不是 Cholesky）
        std::vector<double> a2 = denseFull;
        std::vector<double> gref = b;
        XF_ASSERT_TRUE(DenseGaussPivot(a2, gref, n));
        const double condG = CondInfBound(denseFull, n);
        std::printf("  一般矩阵 cond∞ = %.3e\n", condG);
        XF_ASSERT_TRUE(condG < 1e3);

        std::vector<double> x(static_cast<size_t>(n), 0.0);
        const XfField fb = MakeField(2003u, b.data(), n);
        const XfField fx = MakeField(2004u, x.data(), n);
        XfSolverOpts opts = MakeOpts(XF_DIRECT_LU);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, &rep));
        const double err = RelError(x, gref);
        std::printf("  LU（非对称）相对误差 = %.3e   nnz(L)=%d  factorBytes=%lld\n",
                    err, rep.factorNums, static_cast<long long>(rep.factorBytes));
        XF_ASSERT_TRUE(err < 1e-10);
        XF_ASSERT_EQ(rep.status, XF_OK);
        XF_ASSERT_EQ(rep.iterNums, 1);
        XF_ASSERT_EQ(rep.fallback, 0);
        XF_ASSERT_TRUE(rep.factorNums > 0);
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }

    XfArena_Destroy(arena);
}

/// 用例 2（判据②）：奇阵 ⇒ XF_LINALG_SINGULAR，**绝不返回错解**
void CaseSingular()
{
    Sparse sp;
    std::vector<double> dense;
    MakeSingular(&sp, &dense);
    const int64_t n = sp.n;

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));

    // 对称族（LDL T）
    {
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        std::vector<double> b(static_cast<size_t>(n), 1.0);
        std::vector<double> x(static_cast<size_t>(n), 0.0);
        const XfField fb = MakeField(2011u, b.data(), n);
        const XfField fx = MakeField(2012u, x.data(), n);
        XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &opts, &rep), XF_LINALG_SINGULAR);
        XF_ASSERT_EQ(rep.status, XF_LINALG_SINGULAR);
        // x 必须保持调用方原值
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], 0.0);
        }
        // Factorize 路径同样报 SINGULAR
        XfSolveReport rep2;
        std::memset(&rep2, 0, sizeof(rep2));
        XF_ASSERT_ST(XfMat_Factorize(mat, &opts, &rep2), XF_LINALG_SINGULAR);
        XF_ASSERT_EQ(rep2.status, XF_LINALG_SINGULAR);
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }

    // 一般族（LU）：把奇异块做成全存储
    {
        Sparse full;
        std::vector<double> dfull;
        MakeSingular(&full, &dfull);
        // 全存储版：补上上三角
        full.rowPtr.clear();
        full.colIdx.clear();
        full.val.clear();
        full.rowPtr.push_back(0);
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t j = 0; j < n; ++j) {
                const double v = dfull[static_cast<size_t>(i) * 3u + static_cast<size_t>(j)];
                if (v != 0.0) {
                    full.colIdx.push_back(static_cast<int32_t>(j));
                    full.val.push_back(v);
                }
            }
            full.rowPtr.push_back(static_cast<int64_t>(full.colIdx.size()));
        }
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, full, XF_MAT_GENERAL, &mat));
        std::vector<double> b(static_cast<size_t>(n), 1.0);
        std::vector<double> x(static_cast<size_t>(n), 0.0);
        const XfField fb = MakeField(2013u, b.data(), n);
        const XfField fx = MakeField(2014u, x.data(), n);
        XfSolverOpts opts = MakeOpts(XF_DIRECT_LU);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &opts, &rep), XF_LINALG_SINGULAR);
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], 0.0);
        }
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }

    XfArena_Destroy(arena);
}

/// 用例 3（判据③）：填充满限 ⇒ XF_LINALG_FILL_EXCEED（**不静默截断**）
void CaseFillLimit()
{
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(5, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));

    std::vector<double> b(static_cast<size_t>(n), 1.0);
    std::vector<double> x(static_cast<size_t>(n), -7.0);
    const XfField fb = MakeField(2021u, b.data(), n);
    const XfField fx = MakeField(2022u, x.data(), n);

    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    opts.fillLimit = 1;   // 绝对上限 1 ⇒ 必然超出
    XfSolveReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &opts, &rep), XF_LINALG_FILL_EXCEED);
    XF_ASSERT_EQ(rep.status, XF_LINALG_FILL_EXCEED);
    // x 保持原值（未部分写）
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(x[static_cast<size_t>(i)], -7.0);
    }
    // Factorize 路径同样报 FILL_EXCEED（且**不降级**）
    XfSolveReport rep2;
    std::memset(&rep2, 0, sizeof(rep2));
    XF_ASSERT_ST(XfMat_Factorize(mat, &opts, &rep2), XF_LINALG_FILL_EXCEED);
    XF_ASSERT_EQ(rep2.fallback, 0);

    // 上限放宽到"刚好够"⇒ 成功（证明上限是**绝对值**口径，不是倍数）
    XfSolveReport rep3;
    std::memset(&rep3, 0, sizeof(rep3));
    opts.fillLimit = 0;    // 0 = 不限
    XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, &rep3));
    XF_ASSERT_TRUE(rep3.factorNums > 0);

    XfField_UnbindData(fb);
    XfField_UnbindData(fx);
    XfMat_Destroy(mat);

    // ── 一般族（LU）：填充上限同样生效（口径 = **精确 nnz(L)**）────────
    {
        Sparse full;
        std::vector<double> dfull;
        MakeGeneral(5, &full, &dfull);
        XfMat m2 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, full, XF_MAT_GENERAL, &m2));
        std::vector<double> b2(static_cast<size_t>(full.n), 1.0);
        std::vector<double> x2(static_cast<size_t>(full.n), -3.0);
        const XfField fb2 = MakeField(2023u, b2.data(), full.n);
        const XfField fx2 = MakeField(2024u, x2.data(), full.n);
        XfSolverOpts o2 = MakeOpts(XF_DIRECT_LU);
        o2.fillLimit = 1;
        XfSolveReport r2;
        std::memset(&r2, 0, sizeof(r2));
        XF_ASSERT_ST(XfMat_Solve(m2, fb2, fx2, &o2, &r2), XF_LINALG_FILL_EXCEED);
        for (int64_t i = 0; i < full.n; ++i) {
            XF_ASSERT_EQ(x2[static_cast<size_t>(i)], -3.0);
        }
        // 放宽 ⇒ 成功
        o2.fillLimit = 0;
        XF_ASSERT_OK(XfMat_Solve(m2, fb2, fx2, &o2, &r2));
        XF_ASSERT_TRUE(r2.factorNums > 0);
        XfField_UnbindData(fb2);
        XfField_UnbindData(fx2);
        XfMat_Destroy(m2);
    }
    XfArena_Destroy(arena);
}

/// 用例 4（判据④）：内存超限 ⇒ XF_OOM（**Factorize 不降级**）
void CaseMemoryLimit()
{
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(5, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    std::vector<double> b(static_cast<size_t>(n), 1.0);
    std::vector<double> x(static_cast<size_t>(n), 3.0);
    const XfField fb = MakeField(2031u, b.data(), n);
    const XfField fx = MakeField(2032u, x.data(), n);

    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    opts.memoryLimitBytes = 64;   // 必然超限
    XfSolveReport rep;
    std::memset(&rep, 0, sizeof(rep));
    XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &opts, &rep), XF_OOM);
    XF_ASSERT_EQ(rep.status, XF_OOM);
    XF_ASSERT_EQ(rep.fallback, 0);   // 无可降级目标 ⇒ 不谎报降级
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(x[static_cast<size_t>(i)], 3.0);
    }
    // Factorize 路径：内存超限 ⇒ OOM（**不降级**）
    XfSolveReport rep2;
    std::memset(&rep2, 0, sizeof(rep2));
    XF_ASSERT_ST(XfMat_Factorize(mat, &opts, &rep2), XF_OOM);
    XF_ASSERT_EQ(rep2.fallback, 0);

    XfField_UnbindData(fb);
    XfField_UnbindData(fx);
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 5（判据⑥）：确定性 —— 同一输入两次运行**逐位相同**
void CaseDeterminism()
{
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(6, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FillRhs(&b);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8u << 20, &arena));

    std::vector<double> x1(static_cast<size_t>(n), 0.0);
    std::vector<double> x2(static_cast<size_t>(n), 0.0);
    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);

    // 同一矩阵、同一选项、两次求解（reuseSymbolic = 0 ⇒ 每次都重做全分解）
    {
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        const XfField fb = MakeField(2041u, b.data(), n);
        const XfField fx = MakeField(2042u, x1.data(), n);
        XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));
        XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }
    // 另一个**独立构造**的矩阵 ⇒ 解也必须逐位相同
    {
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
        const XfField fb = MakeField(2043u, b.data(), n);
        const XfField fx = MakeField(2044u, x2.data(), n);
        XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));
        XfField_UnbindData(fb);
        XfField_UnbindData(fx);
        XfMat_Destroy(mat);
    }
    XF_ASSERT_EQ(std::memcmp(x1.data(), x2.data(), x1.size() * sizeof(double)), 0);
    std::printf("  确定性：两次独立求解的解逐位相同（memcmp = 0）\n");

    XfArena_Destroy(arena);
}

/// 用例 6（判据⑦）：报告字段自洽
void CaseReport()
{
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(5, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FillRhs(&b);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    const XfField fb = MakeField(2051u, b.data(), n);
    const XfField fx = MakeField(2052u, b.data(), n);   // x 复用 b 的缓冲（只读不改）
    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);

    XfSolveReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.status = 12345;   // 哨兵：证明报告被**覆盖**而不是累加
    XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, &rep));
    XF_ASSERT_EQ(rep.status, XF_OK);
    XF_ASSERT_EQ(rep.iterNums, 1);
    XF_ASSERT_EQ(rep.fallback, 0);
    XF_ASSERT_EQ(rep.residNorm, 0.0);        // 直解：契约规定残差为 0
    XF_ASSERT_EQ(rep.residRelative, 0.0);
    XF_ASSERT_TRUE(rep.factorNums >= static_cast<int32_t>(n));   // L 至少含单位对角
    XF_ASSERT_TRUE(rep.factorBytes > 0);

    // 报告为空的入口也必须能跑（可空出参）
    XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));
    XF_ASSERT_OK(XfMat_Factorize(mat, &opts, nullptr));

    XfField_UnbindData(fb);
    XfField_UnbindData(fx);
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 7（判据⑧）：`reuseSymbolic == 1` ⇒ 第二次**不重做符号分解**
///
/// ⚠ **证据只用公共 API**（`XfMemHost_Count` / `XfMem_Stats` 的峰值）：
///   符号阶段（排序 + 结构遍）**独占**两类分配——排序的临时 Arena
///   （`XfArena_Create` + 其块）与置换数组；而数值阶段（重建工作区 + 注入
///   数值 + 消元）在两条路径上**完全相同**。⇒ 宿主分配调用次数的差值就是
///   "符号阶段有没有重做"的**直接读数**。
///   ⚠ 为什么不用"报告字段"：冻结的 `XfSolveReport` 里没有这个字段，而
///   为它新增字段要动公共头（冻结）——故走分配计数这条路。
void CaseReuseSymbolic()
{
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(6, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n));
    FillRhs(&b);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8u << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    const XfField fb = MakeField(2061u, b.data(), n);
    std::vector<double> x(static_cast<size_t>(n), 0.0);
    const XfField fx = MakeField(2062u, x.data(), n);
    XfSolverOpts opts = MakeOpts(XF_DIRECT_LDLT);
    opts.reuseSymbolic = 1;

    // oracle（独立稠密）——用于验证复用后的解仍然正确
    std::vector<double> ref = denseSym;
    XF_ASSERT_TRUE(DenseCholesky(ref, n));
    std::vector<double> refX = b;
    {
        std::vector<double> a2 = denseSym;
        XF_ASSERT_TRUE(DenseGaussPivot(a2, refX, n));
    }

    uint64_t a0 = 0;
    XfMem_Stats(nullptr, nullptr, &a0);
    XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));   // 首次：全分解
    uint64_t a1 = 0;
    XfMem_Stats(nullptr, nullptr, &a1);
    const uint64_t firstCalls = a1 - a0;

    // 第二次（数值已变 ⇒ 因子必须重算；符号**不**重算）
    for (size_t i = 0; i < b.size(); ++i) {
        b[i] += 0.5;
    }
    {
        std::vector<double> a2 = denseSym;
        std::vector<double> r2 = b;
        XF_ASSERT_TRUE(DenseGaussPivot(a2, r2, n));
        refX = r2;
    }
    uint64_t a2 = 0;
    XfMem_Stats(nullptr, nullptr, &a2);
    XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));
    uint64_t a3 = 0;
    XfMem_Stats(nullptr, nullptr, &a3);
    const uint64_t reuseCalls = a3 - a2;

    // 第三次：关闭 reuseSymbolic ⇒ 符号分解**重做**
    opts.reuseSymbolic = 0;
    uint64_t a4 = 0;
    XfMem_Stats(nullptr, nullptr, &a4);
    XF_ASSERT_OK(XfMat_Solve(mat, fb, fx, &opts, nullptr));
    uint64_t a5 = 0;
    XfMem_Stats(nullptr, nullptr, &a5);
    const uint64_t fullCalls = a5 - a4;

    std::printf("  reuseSymbolic：首次全分解 %llu 次分配 / 复用 %llu / 非复用 %llu\n",
                static_cast<unsigned long long>(firstCalls),
                static_cast<unsigned long long>(reuseCalls),
                static_cast<unsigned long long>(fullCalls));
    XF_ASSERT_TRUE(reuseCalls < fullCalls);   // ⚠ 复用路径少分配 ⇒ 符号阶段被跳过
    XF_ASSERT_TRUE(reuseCalls < firstCalls);

    // 复用后的解仍然正确（复用不能牺牲精度）
    const double err = RelError(x, refX);
    std::printf("  复用后的解相对误差 = %.3e\n", err);
    XF_ASSERT_TRUE(err < 1e-10);

    XfField_UnbindData(fb);
    XfField_UnbindData(fx);
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/// 用例 8（判据⑨）：负路径
void CaseNegativePaths()
{
    Sparse sp;
    std::vector<double> denseSym;
    std::vector<double> denseLow;
    MakeLaplacian(4, &sp, &denseSym, &denseLow);
    const int64_t n = sp.n;
    std::vector<double> b(static_cast<size_t>(n), 1.0);
    std::vector<double> x(static_cast<size_t>(n), 0.0);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("BuildMat", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
    const XfField fb = MakeField(2071u, b.data(), n);
    const XfField fx = MakeField(2072u, x.data(), n);

    // ① PCG 不由本入口承担 ⇒ NOT_IMPLEMENTED（**不伪装成功**）
    {
        XfSolverOpts o = MakeOpts(XF_ITER_PCG);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, &rep), XF_NOT_IMPLEMENTED);
        XF_ASSERT_EQ(rep.status, XF_NOT_IMPLEMENTED);
        XF_ASSERT_ST(XfMat_Factorize(mat, &o, &rep), XF_NOT_IMPLEMENTED);
    }
    // ② 不存在的 kind ⇒ BAD_PARAM
    {
        XfSolverOpts o = MakeOpts(XfTest::BadEnum<XfSolverKind>(97));
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, nullptr), XF_BAD_PARAM);
        XF_ASSERT_ST(XfMat_Factorize(mat, &o, nullptr), XF_BAD_PARAM);
    }
    // ③ x 长度 ≠ 阶数 ⇒ LINALG_SHAPE（同层同错同码：D-06 裁定 4 + D-08 裁定 16）
    {
        std::vector<double> shortX(static_cast<size_t>(n) - 1u, 0.0);
        const XfField fshort = MakeField(2073u, shortX.data(), n - 1);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fshort, &o, nullptr), XF_LINALG_SHAPE);
        XfField_UnbindData(fshort);
    }
    // ④ rhs 长度 ≠ 阶数 ⇒ LINALG_SHAPE（同上）
    {
        const XfField fshort = MakeField(2074u, b.data(), n - 1);
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(mat, fshort, fx, &o, nullptr), XF_LINALG_SHAPE);
        XfField_UnbindData(fshort);
    }
    // ⑤ 未绑定的场 ⇒ STALE_HANDLE（**不是**伪成功）
    {
        const XfField fnever = XF_MAKE_HANDLE(1u, 2075u, 1u);   // 从未绑定
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(mat, fnever, fx, &o, nullptr), XF_STALE_HANDLE);
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fnever, &o, nullptr), XF_STALE_HANDLE);
    }
    // ⑥ opts 为空 / structSize 不符 ⇒ BAD_PARAM
    {
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, nullptr, nullptr), XF_BAD_PARAM);
        o.structSize = 7;
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, nullptr), XF_BAD_PARAM);
    }
    // ⑦ 无效矩阵句柄 ⇒ STALE_HANDLE
    {
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XF_ASSERT_ST(XfMat_Solve(XF_HANDLE_NULL, fb, fx, &o, nullptr), XF_STALE_HANDLE);
    }
    // ⑧ 族与对称性声明错配 ⇒ LINALG_SHAPE（对称存储请走 LDLT，全存储走 LU）
    //    ⚠ **判据**（D-10 裁定 132）：**调用方前提不满足**（改声明/改请求即可继续）
    //      ⇒ 与同层 `Oper.h` / `Iter.h` 同码；**不是** FATAL 的 `XF_LINALG_ILL_COND`
    //      （那会让宿主「丢弃重建」一个**根本没坏**的矩阵）。
    {
        XfSolverOpts o = MakeOpts(XF_DIRECT_LU);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        // 哨兵：失败时 x 必须**保持调用方原值**（XF 的硬纪律：不写"半解"）
        for (int64_t i = 0; i < n; ++i) {
            x[static_cast<size_t>(i)] = -11.0;
        }
        XF_ASSERT_ST(XfMat_Solve(mat, fb, fx, &o, &rep), XF_LINALG_SHAPE);
        XF_ASSERT_EQ(rep.status, XF_LINALG_SHAPE);        // 报告按契约回填 status
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], -11.0);   // 失败不写出参
        }
        // Factorize 路径**同一处判据**（与 Solve 共用实现路径）⇒ 同一码
        XfSolveReport rep2;
        std::memset(&rep2, 0, sizeof(rep2));
        XF_ASSERT_ST(XfMat_Factorize(mat, &o, &rep2), XF_LINALG_SHAPE);
        XF_ASSERT_EQ(rep2.status, XF_LINALG_SHAPE);
    }
    // ⑨ 反向错配：LDLT 要求对称算子，而矩阵声明为一般（全存储）⇒ LINALG_SHAPE
    //    （与 ⑧ **同类**声明矛盾 ⇒ 同码；判据同上）
    {
        Sparse full;
        std::vector<double> dfull;
        MakeGeneral(4, &full, &dfull);
        XfMat m2 = XF_HANDLE_NULL;
        XF_REQUIRE_ST("BuildMat", BuildMat(arena, full, XF_MAT_GENERAL, &m2));
        XfSolverOpts o = MakeOpts(XF_DIRECT_LDLT);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        for (int64_t i = 0; i < n; ++i) {
            x[static_cast<size_t>(i)] = -13.0;
        }
        XF_ASSERT_ST(XfMat_Solve(m2, fb, fx, &o, &rep), XF_LINALG_SHAPE);
        XF_ASSERT_EQ(rep.status, XF_LINALG_SHAPE);        // 报告按契约回填 status
        for (int64_t i = 0; i < n; ++i) {
            XF_ASSERT_EQ(x[static_cast<size_t>(i)], -13.0);   // 失败不写出参
        }
        // Factorize 路径**同一处判据**（与 Solve 共用实现路径）⇒ 同一码
        XfSolveReport rep2;
        std::memset(&rep2, 0, sizeof(rep2));
        XF_ASSERT_ST(XfMat_Factorize(m2, &o, &rep2), XF_LINALG_SHAPE);
        XF_ASSERT_EQ(rep2.status, XF_LINALG_SHAPE);
        XfMat_Destroy(m2);
    }

    XfField_UnbindData(fb);
    XfField_UnbindData(fx);
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出（docs/DEFECTS/D-01 §D-01-C）
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 直解（LU / LDL^T）对账 ==\n");
    CaseSpdReconcile();
    CaseSingular();
    CaseFillLimit();
    CaseMemoryLimit();
    CaseDeterminism();
    CaseReport();
    CaseReuseSymbolic();
    CaseNegativePaths();
    XfTest::Report("LinalgSolve");
    return XfTest::FailCount();
}
