/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   Solve.cpp
 *  模块:   linalg（L2） / solve（稀疏直解：列式 LU 与对称 LDL^T）
 *  职责:   `Sparse.h` 的 `XfMat_Factorize` / `XfMat_Solve` 的**真实实现**：
 *          符号排序 → 符号分解（精确 nnz(L)）→ 数值分解 → 因子缓存 →
 *          三角求解 → 报告填充
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 * 说明:
 *      **本文件是 XF 第一个"能解出方程组"的实现**：`Sparse/Stub.cpp` 此前恒返
 *      `XF_NOT_IMPLEMENTED` ⇒ 内核解不了任何线性方程组。
 *
 *      **两族、两种算子、绝不混用**：
 *        · `XF_DIRECT_LDLT`：**对称算子**（`XF_MAT_SYMMETRIC` ⇒ 只存下三角）
 *          上的 A = L·D·Lᵀ，**无 pivot**，SPD 专用。算法**只读存储的那一半**
 *          （下三角），**不自行补全上三角**——补全逻辑的唯一事实源是
 *          `Sparse/Csr.cpp` 的 `XfCsr_SpMVRawSym`，本文件**不写第二份**。
 *        · `XF_DIRECT_LU`：**一般算子**（`XF_MAT_GENERAL` ⇒ 存全矩阵）上的
 *          A = L·U，**无 pivot**。
 *      ⇒ 两族对对称性声明的要求**互斥**：对称存储走 LDLT，全存储走 LU；
 *        错配返回 `XF_LINALG_SHAPE`（**大声拒绝**，绝不拿错算子解出"看起来合理
 *        但错误"的解）——⚠ **判据**（D-10 裁定 132）：错配 = **前提不满足**。
 *
 *      **为什么不换主元**（本实现最重要的取舍）：① `fillLimit` 的口径是
 *        **nnz(L) 的绝对上限** ⇒ 填充模式必须在符号阶段定死；换主元会让
 *        模式随数值漂移，符号分析的 nnz(L) 立刻失去意义。② `reuseSymbolic`
 *        复用的是**符号分解产物**（置换 + 结构），换主元会让前提失效。
 *        ③ 代价：零/近零主元 ⇒ `XF_LINALG_SINGULAR`（契约明文）——这比
 *        返回错解好。⚠ 已知边界：无 pivot 的 LU 对**主元为零但矩阵非奇异**
 *        的情形（如 [[0,1],[1,0]]）会报 SINGULAR。
 *
 *      **确定性**：遍历次序全由「列号升序」定死；无并行归约、无哈希序参与、
 *      无 RNG ⇒ 同一输入两次运行**逐位相同**。
 *
 *      **降级**：本层**无后端注册表**（`Backend/Stub.cpp` 仍是桩）⇒ 无可降级
 *        目标 ⇒ `Solve` 遇内存超限**报 `XF_OOM`**（不静默降级、不伪装成功），
 *        `report->fallback` 恒为 0（后端接入后该位才有 1 的来源）。
 *----------------------------------------------------------------------------
 *  依赖:   linalg/sparse、linalg/ordering、core/field、core/mem
 *  导出:   XfMat_Factorize、XfMat_Solve、XfCsr_LdltApplyRaw、
 *          XfCsr_LdltCheckPositive
 *  不变量: 失败时 x 保持调用方原值；报告每次调用后覆盖（不累加）；因子逐位可复现
 *  线程:   矩阵 ctx-confined（与 `Sparse.h` 的线程条一致）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（L2-SOLVE-IMPL：直解族落地，替换 Stub 桩）
 *      2026-10-21  rev2  增补**层内三角施加接缝**（`XfCsr_LdltApplyRaw` /
 *                        `XfCsr_LdltCheckPositive`，定义在本 TU）：置换透明 +
 *                        折入 `D^{1/2}` 的两个三角算子 + 正主元检查 ⇒
 *                        **公共面零变化、ABI 快照零变化**（D-10 裁定 120 采信①）。
 *                        ⚠ **必须与因子结构体同 TU**：因子是该 TU 的
 *                        私有类型 ⇒ 换 TU 物理上拿不到因子。
 *      2026-10-21  rev3  **「算法族 × 存储对称性」声明矛盾改判
 *                        `XF_LINALG_SHAPE`**（D-10 裁定 132；纯注释 + 返回码，
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        `SolveImpl` 的两处分支（LDLT × 矩阵声明为一般/全存储、
 *                        LU × 矩阵声明为对称存储）由 `XF_LINALG_ILL_COND` 改为
 *                        `XF_LINALG_SHAPE`——**调用方前提不满足**（改声明/改请求
 *                        即可继续）⇒ 与同层 `Oper.h` / `Iter.h` 同码；**不是**
 *                        FATAL 的 `XF_LINALG_ILL_COND`（那会让宿主「丢弃重建」一个
 *                        **根本没坏**的矩阵）。
 *                        ⚠ **本文件其余 `XF_LINALG_ILL_COND` 一字未动**
 *                        （`XfCsr_LdltApplyRaw` 的「分解期数值病态」仍判
 *                        `XF_LINALG_ILL_COND`——层内接缝、非公共面入口）。
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Ordering.h"
#include "XF/Core/Field.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
// 本文件既**消费** `XfCsr_*` 接缝，也**定义**两个公共入口。
#include "LinalgInternal.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

// ══ 基础工具 ═════════════════════════════════════════════════════════════

/// 类型化分配薄壳：`XfMem_Alloc(size, void**)` 在 C++ 下不接受 `int32_t**`
/// 的隐式转换（`void**` 是 C 习惯、C++ 明确拒绝的那一处类型擦除）。
/// 本薄壳是**唯一**做该转换的地方（与 `Sparse/Csr.cpp` 同构）。
template <typename T>
XfStatus AllocT(size_t count, T** out)
{
    void* p = nullptr;
    const XfStatus st = XfMem_Alloc(count * sizeof(T), &p);
    if (st == XF_OK) {
        *out = static_cast<T*>(p);
    }
    return st;
}

/// 模式指纹（FNV-1a 64）。
///
/// ⚠ **只用于「模式是否变了」的判定，绝不参与排序键**：哈希序依赖是确定性
///   的头号杀手（`04 篇 §5.4`）。同一模式的指纹逐位相同 ⇒ 可作
///   `reuseSymbolic` 的「模式未变」凭据。
uint64_t PatternFingerprint(const int64_t* rowPtr, const int32_t* colIdx, int64_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (int64_t i = 0; i <= n; ++i) {
        h ^= static_cast<uint64_t>(rowPtr[i]);
        h *= 1099511628211ull;
    }
    const int64_t nnz = rowPtr[n];
    for (int64_t k = 0; k < nnz; ++k) {
        h ^= static_cast<uint64_t>(static_cast<int32_t>(colIdx[k]));
        h *= 1099511628211ull;
    }
    return h;
}

// ══ 行槽位（动态升序数组）═════════════════════════════════════════════════

/// 单行的动态槽位数组（列索引**升序**；数值与列同序）。
///
/// ⚠ 升序是**确定性**的根据：遍历次序完全由列号决定 ⇒ 与插入历史无关
///   ⇒ 同一输入两次运行逐位相同。
struct RowBuf {
    int32_t* cols;   ///< 列索引（升序）
    double*  vals;   ///< 数值（与 cols 同序）
    int32_t  len;    ///< 有效长度
    int32_t  cap;    ///< 容量
};

void RowInit(RowBuf* r)
{
    r->cols = nullptr;
    r->vals = nullptr;
    r->len = 0;
    r->cap = 0;
}

void RowRelease(RowBuf* r)
{
    if (r->cols != nullptr) {
        XfMem_Free(r->cols);
        XfMem_Free(r->vals);
    }
    RowInit(r);
}

/// 扩容（容量翻倍；失败返回 XF_OOM 且**不**改动原缓冲）
XfStatus RowReserve(RowBuf* r, int32_t need)
{
    if (need <= r->cap) {
        return XF_OK;
    }
    int32_t cap = (r->cap > 0) ? r->cap : 8;
    while (cap < need) {
        if (cap > (INT32_MAX / 2)) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    int32_t* nc = nullptr;
    double* nv = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(cap), &nc);
    if (st != XF_OK) {
        return st;
    }
    st = AllocT(static_cast<size_t>(cap), &nv);
    if (st != XF_OK) {
        XfMem_Free(nc);
        return st;
    }
    if (r->len > 0) {
        std::memcpy(nc, r->cols, static_cast<size_t>(r->len) * sizeof(int32_t));
        std::memcpy(nv, r->vals, static_cast<size_t>(r->len) * sizeof(double));
    }
    if (r->cols != nullptr) {
        XfMem_Free(r->cols);
        XfMem_Free(r->vals);
    }
    r->cols = nc;
    r->vals = nv;
    r->cap = cap;
    return XF_OK;
}

/// 二分查找：命中返回槽位下标，未命中返回 -1
int32_t RowFind(const RowBuf* r, int32_t col)
{
    int32_t lo = 0;
    int32_t hi = r->len - 1;
    while (lo <= hi) {
        const int32_t mid = lo + (hi - lo) / 2;
        if (r->cols[mid] == col) {
            return mid;
        }
        if (r->cols[mid] < col) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return -1;
}

/// 有序插入（**已存在则原样保留数值**，只回传其槽位下标）。
///
/// ⚠ 保留数值是承重的：消元过程中同一槽位会被反复访问，若每次访问都把
///   数值清零，分解结果会变成"每步重新开始"，填充与数值都不对。
XfStatus RowEnsure(RowBuf* r, int32_t col, int32_t* pos)
{
    int32_t lo = 0;
    int32_t hi = r->len - 1;
    while (lo <= hi) {
        const int32_t mid = lo + (hi - lo) / 2;
        if (r->cols[mid] == col) {
            *pos = mid;
            return XF_OK;
        }
        if (r->cols[mid] < col) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    const XfStatus st = RowReserve(r, r->len + 1);
    if (st != XF_OK) {
        return st;
    }
    for (int32_t i = r->len; i > lo; --i) {
        r->cols[i] = r->cols[i - 1];
        r->vals[i] = r->vals[i - 1];
    }
    r->cols[lo] = col;
    r->vals[lo] = 0.0;
    ++r->len;
    *pos = lo;
    return XF_OK;
}

/// 有序插入（已存在则**覆写**数值）——用于装配初值
XfStatus RowPlace(RowBuf* r, int32_t col, double val, int32_t* pos)
{
    int32_t lo = 0;
    int32_t hi = r->len - 1;
    while (lo <= hi) {
        const int32_t mid = lo + (hi - lo) / 2;
        if (r->cols[mid] == col) {
            r->vals[mid] = val;
            *pos = mid;
            return XF_OK;
        }
        if (r->cols[mid] < col) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    const XfStatus st = RowReserve(r, r->len + 1);
    if (st != XF_OK) {
        return st;
    }
    for (int32_t i = r->len; i > lo; --i) {
        r->cols[i] = r->cols[i - 1];
        r->vals[i] = r->vals[i - 1];
    }
    r->cols[lo] = col;
    r->vals[lo] = val;
    ++r->len;
    *pos = lo;
    return XF_OK;
}

// ══ 消元工作区 ═══════════════════════════════════════════════════════════

/// 消元工作区：**置换后**算子的行槽位 + 列的下三角结构。
///
/// ⚠ **两种算子共用同一套结构**（这是本实现能把两族合一的根据）：
///   · 一般算子（LU）：行槽位存**全行**（上下三角都有），列下三角结构
///     `cols[k]` = { i > k : (i,k) 在结构中 }。
///   · 对称算子（LDLT）：行槽位**只存下三角**（列号 ≤ 行号），列下三角
///     结构 `cols[k]` = { i > k : (i,k) 在结构中 }（= L 的第 k 列）。
///   ⇒ 两族的 `cols[k]` **都是 L 的第 k 列**，三角求解共用同一套索引。
struct Work {
    int64_t  n;
    RowBuf*  rows;   ///< 长度 n：行 r 的非零元（列号升序）
    RowBuf*  cols;   ///< 长度 n：列 k 的**严格下方**行号（升序）＝ L 的列结构
    double*  mult;   ///< 长度 n：当前步的乘子（工作缓冲）
    int64_t  bytes;  ///< 已分配字节（内存归因）
};

XfStatus WorkCreate(int64_t n, Work* w)
{
    w->n = n;
    w->rows = nullptr;
    w->cols = nullptr;
    w->mult = nullptr;
    w->bytes = 0;
    XfStatus st = AllocT(static_cast<size_t>(n), &w->rows);
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(n), &w->cols);
    }
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(n), &w->mult);
    }
    if (st != XF_OK) {
        if (w->mult != nullptr) { XfMem_Free(w->mult); }
        if (w->cols != nullptr) { XfMem_Free(w->cols); }
        if (w->rows != nullptr) { XfMem_Free(w->rows); }
        w->rows = nullptr;
        w->cols = nullptr;
        w->mult = nullptr;
        return st;
    }
    for (int64_t i = 0; i < n; ++i) {
        RowInit(&w->rows[i]);
        RowInit(&w->cols[i]);
    }
    w->bytes = static_cast<int64_t>(n) * (static_cast<int64_t>(sizeof(RowBuf)) * 2 +
                                          static_cast<int64_t>(sizeof(double)));
    return XF_OK;
}

void WorkRelease(Work* w)
{
    if (w->rows != nullptr) {
        for (int64_t i = 0; i < w->n; ++i) {
            RowRelease(&w->rows[i]);
            RowRelease(&w->cols[i]);
        }
        XfMem_Free(w->rows);
        XfMem_Free(w->cols);
    }
    if (w->mult != nullptr) {
        XfMem_Free(w->mult);
    }
    w->rows = nullptr;
    w->cols = nullptr;
    w->mult = nullptr;
}

/// 工作区当前占用字节（含槽位缓冲的容量 ⇒ 上界口径，用于内存归因）
int64_t WorkBytes(const Work* w)
{
    int64_t total = w->bytes;
    for (int64_t i = 0; i < w->n; ++i) {
        total += static_cast<int64_t>(w->rows[i].cap) * 12;   // int32 + double
        total += static_cast<int64_t>(w->cols[i].cap) * 4;    // int32
    }
    return total;
}

// ══ 消元内核 ═════════════════════════════════════════════════════════════

/// 一趟消元。`numeric` 为真时做算术，否则只长结构（**符号阶段**）。
///
/// @param[in,out] w       工作区
/// @param[in]     numeric true = 数值阶段；false = 纯结构阶段
/// @param[in]     symOp   true = 对称算子（LDLT）；false = 一般算子（LU）
/// @param[in]     pivotTol 主元判零阈值（相对矩阵幅值）
/// @param[in]     lColPtr L 的列偏移（数值阶段写 L 的值；可为 NULL）
/// @param[out]    lVal    L 的数值（数值阶段写；可为 NULL）
/// @param[out]    dVal    对角（D 或 U 的对角；数值阶段写；可为 NULL）
///
/// ⚠ **两族的差别只有两处**：① 活动列的取法（对称：列 k 的下半；一般：
///   维护的 `cols[k]`）；② 更新的形状（对称：nbrs 内的**成对**更新，
///   `M[i,j] -= L[i,k]·D·L[j,k]`，i > j；一般：`M[i,j] -= L[i,k]·U[k,j]`，
///   i 取活动列、j 取 U 行）。其余（主元、乘子、L 的列结构）完全相同。
///
/// ⚠ **无 pivot**：主元为零/近零 ⇒ `XF_LINALG_SINGULAR`（契约明文），
///   **绝不**返回错解。理由见文件头「为什么不换主元」。
///
/// ⚠ **确定性**：全部遍历按列号升序串行，无并行归约、无哈希序。
XfStatus Eliminate(Work* w, bool numeric, bool symOp, double pivotTol,
                   const int64_t* lColPtr, double* lVal, double* dVal)
{
    const int64_t n = w->n;
    for (int64_t k = 0; k < n; ++k) {
        RowBuf& rk = w->rows[k];
        const int32_t pivPos = RowFind(&rk, static_cast<int32_t>(k));
        if (pivPos < 0) {
            // 结构里没有对角元 ⇒ 该行无主元 ⇒ 奇异
            return XF_LINALG_SINGULAR;
        }
        const double piv = rk.vals[pivPos];
        if (numeric && !(std::fabs(piv) > pivotTol)) {
            return XF_LINALG_SINGULAR;   // 零/近零主元
        }
        const RowBuf& ck = w->cols[k];
        const int32_t m = ck.len;
        if (m == 0) {
            if (numeric && dVal != nullptr) {
                dVal[k] = piv;
            }
            continue;
        }
        // ── 乘子：L[i,k] = M[i,k] / piv（M[i,k] 在行 i 的列 k 处）──────
        if (numeric) {
            for (int32_t t = 0; t < m; ++t) {
                const int32_t i = ck.cols[t];
                const int32_t pos = RowFind(&w->rows[i], static_cast<int32_t>(k));
                w->mult[i] = (pos >= 0) ? (w->rows[i].vals[pos] / piv) : 0.0;
            }
            if (dVal != nullptr) {
                dVal[k] = piv;
            }
            if (lVal != nullptr && lColPtr != nullptr) {
                int64_t base = lColPtr[k];
                for (int32_t t = 0; t < m; ++t) {
                    lVal[base + t] = w->mult[ck.cols[t]];
                }
            }
        }
        // ── 更新（两种形状）────────────────────────────────────────────
        if (symOp) {
            // 对称算子：Schur 补更新 S ← S − L[:,k]·D·L[:,k]ᵀ 作用在 nbrs 的
            // **全部**组合上 ⇒ 对角项也要更新（漏掉对角 ⇒ D 偏大 ⇒ 解偏）。
            // 只存下三角 ⇒ 非对角只更新 (i,j) 且 i > j 的那一份；上三角由
            // 对称性隐含，**不另存一份**（避免第二份补全逻辑）。
            for (int32_t a = 0; a < m; ++a) {
                const int32_t i = ck.cols[a];
                int32_t dpos = 0;
                XfStatus st = RowEnsure(&w->rows[i], i, &dpos);
                if (st != XF_OK) {
                    return st;
                }
                if (numeric) {
                    w->rows[i].vals[dpos] -= w->mult[i] * piv * w->mult[i];
                }
            }
            for (int32_t a = 0; a < m; ++a) {
                const int32_t ja = ck.cols[a];
                for (int32_t b = a + 1; b < m; ++b) {
                    const int32_t jb = ck.cols[b];   // jb > ja
                    int32_t pos = 0;
                    XfStatus st = RowEnsure(&w->rows[jb], ja, &pos);
                    if (st != XF_OK) {
                        return st;
                    }
                    int32_t cpos = 0;
                    st = RowEnsure(&w->cols[ja], jb, &cpos);
                    if (st != XF_OK) {
                        return st;
                    }
                    if (numeric) {
                        w->rows[jb].vals[pos] -= w->mult[jb] * piv * w->mult[ja];
                    }
                }
            }
        } else {
            // 一般算子：M[i,j] -= L[i,k]·U[k,j]（i 取活动列、j 取 U 行）
            for (int32_t a = 0; a < m; ++a) {
                const int32_t i = ck.cols[a];
                for (int32_t t = 0; t < rk.len; ++t) {
                    const int32_t j = rk.cols[t];
                    if (j <= static_cast<int32_t>(k)) {
                        continue;   // U 行只取列号 > k 的部分
                    }
                    int32_t pos = 0;
                    XfStatus st = RowEnsure(&w->rows[i], j, &pos);
                    if (st != XF_OK) {
                        return st;
                    }
                    if (j < i) {
                        // 条目 (i,j) 且 j < i ⇒ 列 j 的下半结构增 i
                        int32_t cpos = 0;
                        st = RowEnsure(&w->cols[j], i, &cpos);
                        if (st != XF_OK) {
                            return st;
                        }
                    }
                    if (numeric) {
                        w->rows[i].vals[pos] -= w->mult[i] * rk.vals[t];
                    }
                }
            }
        }
    }
    return XF_OK;
}

// ══ 因子块 ═══════════════════════════════════════════════════════════════

/// 因子魔数（`'X' | 'F' << 8 | 'S' << 16 | 'F' << 24`）：用来识别"这是本
/// 实现挂上去的因子块"，避免把野指针当因子用。
constexpr uint32_t kFactorMagic = 0x46535846u;

/// 已缓存的因子（挂在矩阵上，随矩阵所属 Arena 整体释放）。
///
/// ⚠ 内存归属：全部数组在**矩阵所属 Arena** 上分配（`Csr.cpp` 的
///   `XfCsr_AttachFactor` 约定：因子是 POD，内存归 Arena）。
struct Factor {
    uint32_t magic;         ///< kFactorMagic
    int32_t  kind;          ///< XfSolverKind（LU / LDLT）
    int32_t  symOp;         ///< 1 = 对称算子（LDLT）
    int32_t  pad0;
    int64_t  n;             ///< 阶数
    int64_t  nnzA;          ///< 矩阵存储的非零元数
    uint64_t patPrint;      ///< 模式指纹（模式变了 ⇒ 符号不可复用）
    uint64_t symPrint;      ///< 符号指纹（置换 + 结构）
    int64_t  symbolicRuns;  ///< 符号分解次数（诊断：证明 reuseSymbolic 生效）
    int64_t  nnzL;          ///< L 的非零元数（含单位对角）
    int64_t  nnzU;          ///< U 严格上三角的非零元数（LU 族）
    int64_t  nnzW;          ///< 工作结构的槽位总数（行结构规模）
    int64_t  factorBytes;   ///< 因子（数值部分）占用字节
    int32_t* perm;          ///< perm[new] = old
    int32_t* invPerm;       ///< invPerm[old] = new
    int64_t* lColPtr;       ///< L 的列偏移（长度 n+1）
    int32_t* lRowIdx;       ///< L 的行下标（长度 nnzL）
    double*  lVal;          ///< L 的数值（长度 nnzL）
    double*  dVal;          ///< D（LDLT）或 U 的对角（LU）（长度 n）
    int64_t* uRowPtr;       ///< U 的行偏移（长度 n+1；LU 族）
    int32_t* uColIdx;       ///< U 的列下标（长度 nnzU；LU 族）
    double*  uVal;          ///< U 的数值（长度 nnzU；LU 族）
    int64_t* wRowPtr;       ///< 工作结构的行偏移（长度 n+1；复用符号用）
    int32_t* wCol;          ///< 工作结构的列（长度 = 工作结构槽位总数）
    int32_t* slotA;         ///< 原矩阵第 k 项 → 工作结构中的槽位下标
};

/// 因子块的**数值部分**字节数（报告里的 `factorBytes` 口径）
int64_t FactorBytesOf(const Factor* f)
{
    int64_t total = 0;
    total += static_cast<int64_t>(f->n + 1) * static_cast<int64_t>(sizeof(int64_t));
    total += static_cast<int64_t>(f->nnzL) * static_cast<int64_t>(sizeof(int32_t) + sizeof(double));
    total += static_cast<int64_t>(f->n) * static_cast<int64_t>(sizeof(double));
    if (f->kind == XF_DIRECT_LU) {
        total += static_cast<int64_t>(f->n + 1) * static_cast<int64_t>(sizeof(int64_t));
        total += static_cast<int64_t>(f->nnzU) * static_cast<int64_t>(sizeof(int32_t) + sizeof(double));
    }
    return total;
}

/// 因子块的**总**字节数（含符号阶段的置换 / 工作结构 / 注入映射）。
///
/// ⚠ 与 `FactorBytesOf`（报告口径 = 数值因子）不同：本口径用于**内存上限
///   判定**——上限管的是"这次求解占了多少内存"，符号阶段的产物同样占内存，
///   不计入 ⇒ 上限就成了假账。
int64_t FactorBytesTotal(const Factor* f)
{
    const int64_t n = f->n;
    int64_t total = static_cast<int64_t>(sizeof(Factor));
    total += 2 * n * static_cast<int64_t>(sizeof(int32_t));            // perm + invPerm
    total += (n + 1) * static_cast<int64_t>(sizeof(int64_t));          // lColPtr
    total += f->nnzL * static_cast<int64_t>(sizeof(int32_t) + sizeof(double));
    total += n * static_cast<int64_t>(sizeof(double));                  // dVal
    if (f->kind == XF_DIRECT_LU) {
        total += (n + 1) * static_cast<int64_t>(sizeof(int64_t));      // uRowPtr
        total += f->nnzU * static_cast<int64_t>(sizeof(int32_t) + sizeof(double));
    }
    total += (n + 1) * static_cast<int64_t>(sizeof(int64_t));          // wRowPtr
    total += f->nnzW * static_cast<int64_t>(sizeof(int32_t));          // wCol
    total += f->nnzA * static_cast<int64_t>(sizeof(int32_t));          // slotA
    return total;
}

/// 在 Arena 上分配一块因子（含全部数组）。
///
/// ⚠ **Arenas 只支持整体释放** ⇒ 重新分解时若尺寸变了，旧块只能留在
///   Arena 里（等步末 `XfArena_Reset` 回收）。因此实现上**优先原地复用**
///   尺寸相同的既有因子（见 `PrepareFactor`），把"每增量一次分解 ⇒ Arena
///   增长一份因子"这条增长路径消掉。
XfStatus AllocFactor(XfArena* arena, int64_t n, int32_t kind, int64_t nnzL, int64_t nnzU,
                      int64_t nnzW, int64_t nnzA, Factor** out)
{
    void* raw = nullptr;
    XfStatus st = XfArena_Calloc(arena, sizeof(Factor), &raw);
    if (st != XF_OK) {
        return st;
    }
    Factor* f = static_cast<Factor*>(raw);
    f->magic = kFactorMagic;
    f->kind = kind;
    f->n = n;
    f->nnzL = nnzL;
    f->nnzU = nnzU;
    f->nnzW = nnzW;
    f->nnzA = nnzA;
    f->symPrint = 0;
    f->patPrint = 0;
    f->symbolicRuns = 0;
    f->factorBytes = 0;
    f->perm = nullptr;
    f->invPerm = nullptr;
    f->lColPtr = nullptr;
    f->lRowIdx = nullptr;
    f->lVal = nullptr;
    f->dVal = nullptr;
    f->uRowPtr = nullptr;
    f->uColIdx = nullptr;
    f->uVal = nullptr;
    f->wRowPtr = nullptr;
    f->wCol = nullptr;
    f->slotA = nullptr;

    const size_t nn = static_cast<size_t>(n);
    st = XfArena_Alloc(arena, nn * sizeof(int32_t), &raw);
    if (st == XF_OK) { f->perm = static_cast<int32_t*>(raw); }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, nn * sizeof(int32_t), &raw);
        if (st == XF_OK) { f->invPerm = static_cast<int32_t*>(raw); }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, (nn + 1u) * sizeof(int64_t), &raw);
        if (st == XF_OK) { f->lColPtr = static_cast<int64_t*>(raw); }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, static_cast<size_t>(nnzL) * sizeof(int32_t), &raw);
        if (st == XF_OK) { f->lRowIdx = static_cast<int32_t*>(raw); }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, static_cast<size_t>(nnzL) * sizeof(double), &raw);
        if (st == XF_OK) { f->lVal = static_cast<double*>(raw); }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, nn * sizeof(double), &raw);
        if (st == XF_OK) { f->dVal = static_cast<double*>(raw); }
    }
    if (st == XF_OK && kind == XF_DIRECT_LU) {
        st = XfArena_Alloc(arena, (nn + 1u) * sizeof(int64_t), &raw);
        if (st == XF_OK) { f->uRowPtr = static_cast<int64_t*>(raw); }
        if (st == XF_OK) {
            st = XfArena_Alloc(arena, static_cast<size_t>(nnzU) * sizeof(int32_t), &raw);
            if (st == XF_OK) { f->uColIdx = static_cast<int32_t*>(raw); }
        }
        if (st == XF_OK) {
            st = XfArena_Alloc(arena, static_cast<size_t>(nnzU) * sizeof(double), &raw);
            if (st == XF_OK) { f->uVal = static_cast<double*>(raw); }
        }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, (nn + 1u) * sizeof(int64_t), &raw);
        if (st == XF_OK) { f->wRowPtr = static_cast<int64_t*>(raw); }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, static_cast<size_t>(nnzW) * sizeof(int32_t), &raw);
        if (st == XF_OK) { f->wCol = static_cast<int32_t*>(raw); }
    }
    if (st == XF_OK) {
        st = XfArena_Alloc(arena, static_cast<size_t>(nnzA) * sizeof(int32_t), &raw);
        if (st == XF_OK) { f->slotA = static_cast<int32_t*>(raw); }
    }
    if (st != XF_OK) {
        // 失败不回收（Arena 只支持整体释放）——返回 OOM，由调用方处置
        return st;
    }
    *out = f;
    return XF_OK;
}

// ══ 排序 ═════════════════════════════════════════════════════════════════

/// 取符号排序的置换：`perm[new] = old`。
///
/// ⚠ **排序失败退回自然序**：排序只是**填充优化**，自然序永远给出正确的
///   （只是填充更多的）因子；而"静默退回"被诟病的是 METIS 那类**用户
///   点名要求**的排序——那种情形本层报 `XF_NOT_IMPLEMENTED`（见
///   `Ordering.h`）。此处用户并未指定排序族 ⇒ 退回自然序是合法路径。
///
/// ⚠ 排序对象分配在**临时 Arena** 上，取出置换后立即释放 ⇒ 矩阵的 Arena
///   不因排序而增长。
XfStatus MakePermutation(XfMat mat, int32_t kind, int64_t n, int32_t* perm, int32_t* invPerm)
{
    for (int64_t k = 0; k < n; ++k) {
        perm[k] = static_cast<int32_t>(k);
        invPerm[k] = static_cast<int32_t>(k);
    }
    XfArena* tmp = nullptr;
    if (XfArena_Create(64u * 1024u, &tmp) != XF_OK || tmp == nullptr) {
        return XF_OK;   // 排序不可得 ⇒ 自然序（不算失败）
    }
    const XfOrderingKind ok = (kind == XF_DIRECT_LDLT) ? XF_ORDER_AMD : XF_ORDER_COLAMD;
    // ⚠ 排序句柄是**不完整类型**（公共头只有前向声明）⇒ 调用方能提供的只有
    //   「一个存放句柄的槽位」。`Ordering.cpp` 的 `ResolveOrd` 把**槽位地址**
    //   当作句柄解包（从槽位里读出 impl 指针）⇒ **Create 与 Ask 必须传同一
    //   个槽位地址**。传"槽位里装的内容"会被二次解包 ⇒ 野指针（实测崩）。
    void* ordSlot = nullptr;
    XfOrdering* ordHandle = static_cast<XfOrdering*>(static_cast<void*>(&ordSlot));
    const XfStatus st = XfOrder_Create(tmp, mat, ok, nullptr, ordHandle);
    if (st == XF_OK && ordSlot != nullptr) {
        const int32_t* p = nullptr;
        const int32_t* ip = nullptr;
        if (XfOrder_AskPerm(ordHandle, &p, &ip) == XF_OK && p != nullptr && ip != nullptr) {
            for (int64_t k = 0; k < n; ++k) {
                perm[k] = p[k];
                invPerm[k] = ip[k];
            }
        }
    }
    XfArena_Destroy(tmp);
    return XF_OK;
}

// ══ 分解主流程 ═══════════════════════════════════════════════════════════

/// 分解的输入快照（句柄解析后的只读视图）
struct MatView {
    const int64_t* rowPtr;
    const int32_t* colIdx;
    const void*     values;   ///< 原始数值段（按 valueKind 解释）
    int64_t  n;
    int64_t  nnz;
    int32_t  symmetry;
    int32_t  valueKind;
};

/// 取矩阵的只读视图（句柄失效 ⇒ XF_STALE_HANDLE）
XfStatus MatViewOf(XfMat mat, MatView* v)
{
    v->rowPtr = nullptr;
    v->colIdx = nullptr;
    v->values = nullptr;
    v->n = 0;
    v->nnz = 0;
    v->symmetry = 0;
    v->valueKind = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, &v->rowPtr, &v->colIdx, &v->n, &v->nnz,
                                   &v->symmetry, &v->valueKind));
    XF_PROPAGATE(XfCsr_ValueView(mat, &v->values, &v->nnz));
    return XF_OK;
}

/// 矩阵数值 → double（`INDICATED` 恒 1；F32/I32 逐项转换）
///
/// @param[out] out   已分配缓冲（长度 ≥ nnz）
/// @param[out] maxAbs 矩阵幅值（用于主元判零的相对阈值）
void ValuesToDouble(const MatView& v, double* out, double* maxAbs)
{
    double mx = 0.0;
    const char* base = static_cast<const char*>(v.values);
    for (int64_t k = 0; k < v.nnz; ++k) {
        double d = 0.0;
        if (v.symmetry == XF_MAT_INDICATED) {
            d = 1.0;
        } else if (v.valueKind == XF_VALUE_I32) {
            int32_t iv = 0;
            std::memcpy(&iv, base + static_cast<size_t>(k) * 4u, 4u);
            d = static_cast<double>(iv);
        } else if (v.valueKind == XF_VALUE_F32) {
            float fv = 0.0f;
            std::memcpy(&fv, base + static_cast<size_t>(k) * 4u, 4u);
            d = static_cast<double>(fv);
        } else {
            std::memcpy(&d, base + static_cast<size_t>(k) * 8u, 8u);
        }
        out[k] = d;
        const double a = std::fabs(d);
        if (a > mx) {
            mx = a;
        }
    }
    *maxAbs = mx;
}

/// 构造置换后的初值结构（**结构阶段**的输入）。
///
/// ⚠ 对称算子只取**存储的下三角**（XF 的存储契约）并映射到置换后的
///   下三角位置；一般算子取**全存储**原样映射。
XfStatus BuildInitial(Work* w, const MatView& v, const double* vals,
                       const int32_t* invPerm, bool symOp)
{
    for (int64_t i = 0; i < v.n; ++i) {
        const int32_t r = invPerm[i];
        for (int64_t t = v.rowPtr[i]; t < v.rowPtr[i + 1]; ++t) {
            const int32_t j = v.colIdx[t];
            const double d = vals[t];
            if (symOp) {
                if (j > i) {
                    continue;   // ⚠ 只取下三角（存储的那一半）
                }
                const int32_t ri = invPerm[i];
                const int32_t rj = invPerm[j];
                const int32_t hi = (ri > rj) ? ri : rj;
                const int32_t lo = (ri > rj) ? rj : ri;
                int32_t pos = 0;
                XF_PROPAGATE(RowPlace(&w->rows[hi], lo, d, &pos));
                if (lo < hi) {
                    int32_t cpos = 0;
                    XF_PROPAGATE(RowEnsure(&w->cols[lo], hi, &cpos));
                }
            } else {
                const int32_t c = invPerm[j];
                int32_t pos = 0;
                XF_PROPAGATE(RowPlace(&w->rows[r], c, d, &pos));
                if (c < r) {
                    int32_t cpos = 0;
                    XF_PROPAGATE(RowEnsure(&w->cols[c], r, &cpos));
                }
            }
        }
    }
    return XF_OK;
}

/// 把工作区的最终结构**扁平化**进因子块：行结构 + L 的列结构。
///
/// @param[out] nnzL    L 的非零元数（含单位对角）
/// @param[out] nnzW    工作结构的槽位总数
/// @param[out] nnzU    U 严格上三角的非零元数（一般算子；对称算子为 0）
XfStatus FlattenStructure(Work* w, Factor* f, bool symOp,
                           int64_t* nnzL, int64_t* nnzW, int64_t* nnzU)
{
    const int64_t n = w->n;
    int64_t total = 0;
    for (int64_t r = 0; r < n; ++r) {
        total += w->rows[r].len;
    }
    int64_t lcount = 0;
    for (int64_t k = 0; k < n; ++k) {
        lcount += w->cols[k].len;
    }
    int64_t ucount = 0;
    if (!symOp) {
        for (int64_t k = 0; k < n; ++k) {
            for (int32_t t = 0; t < w->rows[k].len; ++t) {
                if (w->rows[k].cols[t] > static_cast<int32_t>(k)) {
                    ++ucount;
                }
            }
        }
    }
    // 行结构
    int64_t acc = 0;
    for (int64_t r = 0; r < n; ++r) {
        f->wRowPtr[r] = acc;
        for (int32_t t = 0; t < w->rows[r].len; ++t) {
            f->wCol[acc + t] = w->rows[r].cols[t];
        }
        acc += w->rows[r].len;
    }
    f->wRowPtr[n] = acc;
    // L 的列结构（＝列的下三角结构，两族同义）
    acc = 0;
    for (int64_t k = 0; k < n; ++k) {
        f->lColPtr[k] = acc;
        for (int32_t t = 0; t < w->cols[k].len; ++t) {
            f->lRowIdx[acc + t] = w->cols[k].cols[t];
        }
        acc += w->cols[k].len;
    }
    f->lColPtr[n] = acc;
    // U 的行结构（一般算子）
    if (!symOp) {
        acc = 0;
        for (int64_t k = 0; k < n; ++k) {
            f->uRowPtr[k] = acc;
            for (int32_t t = 0; t < w->rows[k].len; ++t) {
                if (w->rows[k].cols[t] > static_cast<int32_t>(k)) {
                    f->uColIdx[acc] = w->rows[k].cols[t];
                    ++acc;
                }
            }
        }
        f->uRowPtr[n] = acc;
    }
    *nnzL = lcount + n;      // 含单位对角
    *nnzW = total;
    *nnzU = ucount;
    return XF_OK;
}

/// 由扁平化后的结构**重建**工作区（数值阶段用）：结构就位、数值清零。
XfStatus RebuildWork(Work* w, const Factor* f)
{
    const int64_t n = f->n;
    for (int64_t r = 0; r < n; ++r) {
        const int64_t b = f->wRowPtr[r];
        const int64_t e = f->wRowPtr[r + 1];
        XF_PROPAGATE(RowReserve(&w->rows[r], static_cast<int32_t>(e - b)));
        w->rows[r].len = 0;
        for (int64_t t = b; t < e; ++t) {
            int32_t pos = 0;
            XF_PROPAGATE(RowEnsure(&w->rows[r], f->wCol[t], &pos));
            w->rows[r].vals[pos] = 0.0;
        }
    }
    for (int64_t k = 0; k < n; ++k) {
        const int64_t b = f->lColPtr[k];
        const int64_t e = f->lColPtr[k + 1];
        XF_PROPAGATE(RowReserve(&w->cols[k], static_cast<int32_t>(e - b)));
        w->cols[k].len = 0;
        for (int64_t t = b; t < e; ++t) {
            int32_t pos = 0;
            XF_PROPAGATE(RowEnsure(&w->cols[k], f->lRowIdx[t], &pos));
        }
    }
    return XF_OK;
}

/// 把矩阵的数值**注入**重建后的工作区（按注入映射定位槽位）。
///
/// ⚠ 注入映射 `slotA[k]` 是「原矩阵第 k 个存储项在置换后行内的槽位下标」
///   ⇒ 数值阶段不必再搜索结构 ⇒ 复用路径的注入是 O(nnz) 的。
XfStatus InjectValues(Work* w, const MatView& v, const double* vals,
                       const int32_t* invPerm, const int32_t* slotA, bool symOp)
{
    int64_t k = 0;
    for (int64_t i = 0; i < v.n; ++i) {
        for (int64_t t = v.rowPtr[i]; t < v.rowPtr[i + 1]; ++t, ++k) {
            const int32_t j = v.colIdx[t];
            const double d = vals[t];
            if (symOp) {
                if (j > i) {
                    continue;   // 只取下三角
                }
                const int32_t ri = invPerm[i];
                const int32_t rj = invPerm[j];
                const int32_t hi = (ri > rj) ? ri : rj;
                w->rows[hi].vals[slotA[k]] = d;
            } else {
                const int32_t r = invPerm[i];
                w->rows[r].vals[slotA[k]] = d;
            }
        }
    }
    return XF_OK;
}

/// 计算注入映射（原矩阵存储项 → 置换后行内的槽位下标）。
XfStatus BuildSlotMap(Work* w, const MatView& v, const int32_t* invPerm,
                       int32_t* slotA, bool symOp)
{
    int64_t k = 0;
    for (int64_t i = 0; i < v.n; ++i) {
        for (int64_t t = v.rowPtr[i]; t < v.rowPtr[i + 1]; ++t, ++k) {
            const int32_t j = v.colIdx[t];
            if (symOp) {
                if (j > i) {
                    continue;
                }
                const int32_t ri = invPerm[i];
                const int32_t rj = invPerm[j];
                const int32_t hi = (ri > rj) ? ri : rj;
                const int32_t lo = (ri > rj) ? rj : ri;
                const int32_t pos = RowFind(&w->rows[hi], lo);
                if (pos < 0) {
                    return XF_INVALID_DATA;   // 结构与模式不符（内部一致性）
                }
                slotA[k] = pos;
            } else {
                const int32_t r = invPerm[i];
                const int32_t c = invPerm[j];
                const int32_t pos = RowFind(&w->rows[r], c);
                if (pos < 0) {
                    return XF_INVALID_DATA;
                }
                slotA[k] = pos;
            }
        }
    }
    return XF_OK;
}

/// 分解一次：符号（可复用）→ 数值 → 因子就绪。
///
/// @param[in]  mat       矩阵句柄
/// @param[in]  opts      求解选项
/// @param[in]  doNumeric 是否做数值分解（false = 只做符号，供 Factorize 预热）
/// @param[out] outFactor 分解好的因子（挂在矩阵上）
XfStatus Decompose(XfMat mat, const XfSolverOpts* opts, const MatView& v,
                   int32_t kind, bool symOp, Factor** outFactor)
{
    const int64_t n = v.n;
    const int64_t nnz = v.nnz;
    XfArena* arena = XfCsr_Arena(mat);
    if (arena == nullptr) {
        return XF_STALE_HANDLE;
    }
    const uint64_t patPrint = PatternFingerprint(v.rowPtr, v.colIdx, n);
    const int64_t memLimit = opts->memoryLimitBytes;

    // ── 取矩阵数值（double 副本）────────────────────────────────────
    double* vals = nullptr;
    XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));
    double maxAbs = 0.0;
    ValuesToDouble(v, vals, &maxAbs);
    const double tol = 1e-14 * maxAbs;

    // ── 既有因子：能否复用符号？──────────────────────────────────────
    Factor* cached = static_cast<Factor*>(XfCsr_FactorBlock(mat));
    const bool haveCached = (cached != nullptr) && (cached->magic == kFactorMagic);
    const bool reuse = haveCached && (cached->kind == kind) &&
                       (cached->symOp == (symOp ? 1 : 0)) && (cached->n == n) &&
                       (cached->nnzA == nnz) && (cached->patPrint == patPrint) &&
                       (opts->reuseSymbolic != 0);

    Work w;
    XfStatus st = WorkCreate(n, &w);
    if (st != XF_OK) {
        XfMem_Free(vals);
        return st;
    }
    Factor* f = nullptr;

    if (reuse) {
        // ── 复用路径：只重算数值因子（符号产物全部复用）──────────────
        f = cached;
        XF_PROPAGATE(RebuildWork(&w, f));
        st = InjectValues(&w, v, vals, f->invPerm, f->slotA, symOp);
        if (st == XF_OK) {
            st = Eliminate(&w, true, symOp, tol, f->lColPtr, f->lVal, f->dVal);
        }
        if (st == XF_OK && !symOp) {
            // U 的数值：行 k 的上半（此时行 k 已定型 ⇒ 取到的即最终值）
            int64_t acc = 0;
            for (int64_t k = 0; k < n; ++k) {
                f->uRowPtr[k] = acc;
                for (int32_t t = 0; t < w.rows[k].len; ++t) {
                    if (w.rows[k].cols[t] > static_cast<int32_t>(k)) {
                        f->uColIdx[acc] = w.rows[k].cols[t];
                        f->uVal[acc] = w.rows[k].vals[t];
                        ++acc;
                    }
                }
            }
            f->uRowPtr[n] = acc;
        }
    } else {
        // ── 全分解路径：符号（排序 + 结构消元）→ 数值 ────────────────
        int32_t* perm = nullptr;
        int32_t* invPerm = nullptr;
        XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));
        st = AllocT(static_cast<size_t>(n), &invPerm);
        if (st != XF_OK) {
            XfMem_Free(perm);
            XfMem_Free(vals);
            WorkRelease(&w);
            return st;
        }
        st = MakePermutation(mat, kind, n, perm, invPerm);
        if (st != XF_OK) {
            XfMem_Free(perm);
            XfMem_Free(invPerm);
            XfMem_Free(vals);
            WorkRelease(&w);
            return st;
        }

        // 填充满限的**预检**（对称族：`XfCsr_SymbolicAnalyze` 给的是
        // 精确 nnz(L)——它与本文件的下三角结构消元同构，故口径逐位可比；
        // 一般族的 `SymbolicAnalyze` 口径是**对称展开下的 Cholesky 模式**，
        // 与 LU 的列模式不同构 ⇒ 一般族改用结构遍结束后的精确值判定）。
        if (symOp && opts->fillLimit > 0) {
            int64_t nnzLs = 0;
            st = XfCsr_SymbolicAnalyze(v.rowPtr, v.colIdx, n, perm, 1, nullptr, nullptr, &nnzLs);
            if (st == XF_OK && nnzLs > static_cast<int64_t>(opts->fillLimit)) {
                XfMem_Free(perm);
                XfMem_Free(invPerm);
                XfMem_Free(vals);
                WorkRelease(&w);
                return XF_LINALG_FILL_EXCEED;   // 不静默截断
            }
        }

        st = BuildInitial(&w, v, vals, invPerm, symOp);
        if (st == XF_OK) {
            st = Eliminate(&w, false, symOp, tol, nullptr, nullptr, nullptr);
        }
        if (st == XF_OK && memLimit > 0 && WorkBytes(&w) > memLimit) {
            st = XF_OOM;
        }
        if (st != XF_OK) {
            XfMem_Free(perm);
            XfMem_Free(invPerm);
            XfMem_Free(vals);
            WorkRelease(&w);
            return st;
        }

        // 结构规模已定 ⇒ 准备因子块
        int64_t nnzL = 0;
        int64_t nnzW = 0;
        int64_t nnzU = 0;
        // 扁平化需要因子块的空间 ⇒ 先算规模（此处用工作区直接统计）
        {
            int64_t lcount = 0;
            int64_t total = 0;
            int64_t ucount = 0;
            for (int64_t k = 0; k < n; ++k) {
                lcount += w.cols[k].len;
                total += w.rows[k].len;
                if (!symOp) {
                    for (int32_t t = 0; t < w.rows[k].len; ++t) {
                        if (w.rows[k].cols[t] > static_cast<int32_t>(k)) {
                            ++ucount;
                        }
                    }
                }
            }
            nnzL = lcount + n;
            nnzW = total;
            nnzU = ucount;
        }
        if (opts->fillLimit > 0 && nnzL > static_cast<int64_t>(opts->fillLimit)) {
            XfMem_Free(perm);
            XfMem_Free(invPerm);
            XfMem_Free(vals);
            WorkRelease(&w);
            return XF_LINALG_FILL_EXCEED;   // 不静默截断
        }

        // 因子块：尺寸相同则**原地复用**既有块（避免 Arena 逐次增长）
        bool reuseBlock = haveCached && (cached->kind == kind) &&
                          (cached->symOp == (symOp ? 1 : 0)) && (cached->n == n) &&
                          (cached->nnzL == nnzL) && (cached->nnzU == nnzU) &&
                          (cached->nnzW == nnzW) && (cached->nnzA == nnz) &&
                          (cached->wRowPtr != nullptr);
        if (reuseBlock) {
            f = cached;
        } else {
            st = AllocFactor(arena, n, kind, nnzL, nnzU, nnzW, nnz, &f);
            if (st != XF_OK) {
                XfMem_Free(perm);
                XfMem_Free(invPerm);
                XfMem_Free(vals);
                WorkRelease(&w);
                return st;   // XF_OOM（不静默降级）
            }
            XfCsr_AttachFactor(mat, f);
        }
        f->symOp = symOp ? 1 : 0;
        f->nnzA = nnz;
        f->patPrint = patPrint;
        f->symbolicRuns = (haveCached ? cached->symbolicRuns : 0) + 1;
        for (int64_t k = 0; k < n; ++k) {
            f->perm[k] = perm[k];
            f->invPerm[k] = invPerm[k];
        }
        st = FlattenStructure(&w, f, symOp, &nnzL, &nnzW, &nnzU);
        if (st == XF_OK) {
            st = BuildSlotMap(&w, v, invPerm, f->slotA, symOp);
        }
        if (st != XF_OK) {
            XfMem_Free(perm);
            XfMem_Free(invPerm);
            XfMem_Free(vals);
            WorkRelease(&w);
            return st;
        }
        // 符号指纹：置换 + L 的列结构（可与报告/诊断对照）
        {
            uint64_t h = 1469598103934665603ull;
            for (int64_t k = 0; k < n; ++k) {
                h ^= static_cast<uint64_t>(f->perm[k]);
                h *= 1099511628211ull;
                for (int64_t t = f->lColPtr[k]; t < f->lColPtr[k + 1]; ++t) {
                    h ^= static_cast<uint64_t>(f->lRowIdx[t]);
                    h *= 1099511628211ull;
                }
            }
            f->symPrint = h;
        }

        // ── 数值阶段（在**最终**结构上做，遍历序与结构遍一致）────────
        XF_PROPAGATE(RebuildWork(&w, f));
        st = InjectValues(&w, v, vals, f->invPerm, f->slotA, symOp);
        if (st == XF_OK) {
            st = Eliminate(&w, true, symOp, tol, f->lColPtr, f->lVal, f->dVal);
        }
        if (st == XF_OK && !symOp) {
            int64_t acc = 0;
            for (int64_t k = 0; k < n; ++k) {
                f->uRowPtr[k] = acc;
                for (int32_t t = 0; t < w.rows[k].len; ++t) {
                    if (w.rows[k].cols[t] > static_cast<int32_t>(k)) {
                        f->uColIdx[acc] = w.rows[k].cols[t];
                        f->uVal[acc] = w.rows[k].vals[t];
                        ++acc;
                    }
                }
            }
            f->uRowPtr[n] = acc;
        }
        f->factorBytes = FactorBytesOf(f);
        if (st == XF_OK && memLimit > 0 && FactorBytesTotal(f) > memLimit) {
            st = XF_OOM;
        }
        XfMem_Free(perm);
        XfMem_Free(invPerm);
    }

    XfMem_Free(vals);
    WorkRelease(&w);
    if (st != XF_OK) {
        return st;
    }
    *outFactor = f;
    return XF_OK;
}

/// 三角求解：A x = b（因子在置换序上；解映射回原序）
///
/// @param[in]  f     因子
/// @param[in]  b     右端（原序）
/// @param[out] x     解（原序；**只在成功时写**）
XfStatus TriSolve(const Factor* f, const double* b, double* x)
{
    const int64_t n = f->n;
    double* y = nullptr;
    XF_PROPAGATE(AllocT(static_cast<size_t>(n), &y));
    // 右端按置换重排：ỹ[k] = b[perm[k]]
    for (int64_t k = 0; k < n; ++k) {
        y[k] = b[f->perm[k]];
    }
    // 前代：L y = ỹ（L 单位下三角，按列存）
    for (int64_t k = 0; k < n; ++k) {
        const double yk = y[k];
        for (int64_t t = f->lColPtr[k]; t < f->lColPtr[k + 1]; ++t) {
            y[f->lRowIdx[t]] -= f->lVal[t] * yk;
        }
    }
    if (f->kind == XF_DIRECT_LDLT) {
        // 对角：D z = y
        for (int64_t k = 0; k < n; ++k) {
            y[k] /= f->dVal[k];
        }
        // 回代：Lᵀ x = z（(Lᵀ)[k][i] = L[i][k]，i > k）
        for (int64_t k = n - 1; k >= 0; --k) {
            double s = y[k];
            for (int64_t t = f->lColPtr[k]; t < f->lColPtr[k + 1]; ++t) {
                s -= f->lVal[t] * y[f->lRowIdx[t]];
            }
            y[k] = s;
        }
    } else {
        // 回代：U x = y（U 按行存）
        for (int64_t k = n - 1; k >= 0; --k) {
            double s = y[k];
            for (int64_t t = f->uRowPtr[k]; t < f->uRowPtr[k + 1]; ++t) {
                s -= f->uVal[t] * y[f->uColIdx[t]];
            }
            y[k] = s / f->dVal[k];
        }
    }
    // 映射回原序：x[perm[k]] = ỹ[k]
    for (int64_t k = 0; k < n; ++k) {
        x[f->perm[k]] = y[k];
    }
    XfMem_Free(y);
    return XF_OK;
}

/// 取已挂接的 LDLᵀ 因子（层内私有；本 TU 的两个三角接缝共用）。
///
/// ⚠ **因子识别用魔数、禁 RTTI**（与 `Decompose` 的既有消费路径同款：
///   `cached->magic == kFactorMagic`）⇒ 不引入 `typeid` / `dynamic_cast`。
/// ⚠ **只读因子**：本函数与它的调用者**不写因子任何字段** ⇒ 同一矩阵的因子
///   可被并发施加（与 `XfDense_LdltSolve` 把暂存挂在因子上的做法相反）。
/// @param[in]  mat   矩阵句柄。
/// @param[out] f     因子（只读）。
/// @param[out] order 矩阵阶数。
/// @return XF_OK；矩阵句柄失效返回 XF_STALE_HANDLE；尚未分解（无因子块）或
///         因子块不是本实现挂的（魔数不符）返回 XF_LINALG_SHAPE；因子族不是
///         LDLᵀ 返回 XF_LINALG_SHAPE。
XfStatus ResolveLdltFactor(XfMat mat, const Factor** f, int64_t* order)
{
    *f = nullptr;
    *order = 0;
    MatView v;
    XF_PROPAGATE(MatViewOf(mat, &v));   // 句柄失效 ⇒ XF_STALE_HANDLE
    *order = v.n;
    Factor* block = static_cast<Factor*>(XfCsr_FactorBlock(mat));
    if (block == nullptr || block->magic != kFactorMagic) {
        return XF_LINALG_SHAPE;   // 尚未分解（或挂的不是本实现的因子块）
    }
    if (block->kind != XF_DIRECT_LDLT || block->symOp == 0) {
        return XF_LINALG_SHAPE;   // 因子族不是 LDLᵀ
    }
    *f = block;
    return XF_OK;
}

/// 分解 + 求解的公共实现。
///
/// @param[in]  mat   矩阵句柄
/// @param[in]  rhs   右端场（Factorize 路径传 XF_HANDLE_NULL）
/// @param[out] x     解场（Factorize 路径传 XF_HANDLE_NULL）
/// @param[in]  opts  求解选项
/// @param[out] report 报告（可空）
/// @param[in]  doSolve true = 求解；false = 只分解
XfStatus SolveImpl(XfMat mat, XfField rhs, XfField x, const XfSolverOpts* opts,
                   XfSolveReport* report, bool doSolve)
{
    // ── 报告：每次调用后覆盖（不累加）；失败时 status 仍须回填 ──
    if (report != nullptr) {
        report->status = XF_OK;
        report->iterNums = 0;
        report->fallback = 0;
        report->residNorm = 0.0;
        report->residRelative = 0.0;
        report->factorBytes = 0;
        report->factorNums = 0;
    }
    XfStatus st = XF_OK;

    if (opts == nullptr) {
        st = XF_BAD_PARAM;
    } else if (opts->structSize != static_cast<int32_t>(sizeof(XfSolverOpts))) {
        st = XF_BAD_PARAM;
    } else {
        // ⚠ `kind` 按**原始字节**读（不经枚举类型的读）：调用方可能传入
        //   枚举范围外的值（"不存在的 kind" 正是负路径要测的），而按枚举
        //   类型读越界值是 UB（UBSan 会报 "not a valid value for type"）。
        int32_t kindRaw = 0;
        std::memcpy(&kindRaw, &opts->kind, sizeof(int32_t));
        if (kindRaw == static_cast<int32_t>(XF_DIRECT_LU) ||
            kindRaw == static_cast<int32_t>(XF_DIRECT_LDLT)) {
            // 直解族：继续
        } else if (kindRaw >= static_cast<int32_t>(XF_ITER_PCG) &&
                   kindRaw <= static_cast<int32_t>(XF_ITER_CG_HYPER)) {
            // 迭代族不由本入口承担（PCG 的执行入口另立 `Linalg/Iter.h`）
            st = XF_NOT_IMPLEMENTED;
        } else {
            st = XF_BAD_PARAM;   // 不存在的 kind
        }
    }
    if (st != XF_OK) {
        if (report != nullptr) {
            report->status = st;
        }
        return st;
    }
    int32_t kindRaw = 0;
    std::memcpy(&kindRaw, &opts->kind, sizeof(int32_t));
    const int32_t kind = kindRaw;

    // ── 矩阵视图 ──
    MatView v;
    st = MatViewOf(mat, &v);
    if (st != XF_OK) {
        if (report != nullptr) {
            report->status = st;
        }
        return st;
    }
    if (v.n <= 0) {
        st = XF_BAD_PARAM;
        if (report != nullptr) {
            report->status = st;
        }
        return st;
    }

    // ── 算子与族的匹配：对称存储走 LDLT，全存储走 LU ──
    const bool symOp = (v.symmetry == XF_MAT_SYMMETRIC);
    if (kind == XF_DIRECT_LDLT && !symOp) {
        // LDLT 需要对称算子；矩阵声明为一般（全存储）⇒ **声明与请求矛盾**
        // ⚠ **判据**（D-10 裁定 132）：这是**调用方前提不满足**（把矩阵按对称
        //   存储声明即可继续）⇒ 判 `XF_LINALG_SHAPE`（SERIOUS），**不是** FATAL
        //   的 `XF_LINALG_ILL_COND`（那会让宿主「丢弃重建」一个**根本没坏**的
        //   矩阵）；与同层 `Oper.h` / `Iter.h` 的「前提不满足 ⇒ SHAPE」同码。
        st = XF_LINALG_SHAPE;
        if (report != nullptr) {
            report->status = st;
        }
        return st;
    }
    if (kind == XF_DIRECT_LU && symOp) {
        // 对称存储的矩阵：LU 路径需要补全后的算子，而本层**不写第二份
        // 补全逻辑**（唯一事实源是 Csr.cpp 的 XfCsr_SpMVRawSym）⇒ 拒绝，
        // 请改用 XF_DIRECT_LDLT。
        // ⚠ **判据**（D-10 裁定 132）：与上一分支**同类**（调用方声明矛盾）⇒
        //   **同判** `XF_LINALG_SHAPE`（前提不满足 ⇒ 改声明/改请求即可继续）。
        st = XF_LINALG_SHAPE;
        if (report != nullptr) {
            report->status = st;
        }
        return st;
    }

    // ── 场数据（求解路径）────────────────────────────────────────────
    const double* bptr = nullptr;
    double* xptr = nullptr;
    if (doSolve) {
        const void* bd = nullptr;
        int64_t bn = 0;
        XfValueKind bk = XF_VALUE_F64;
        st = XfField_View(rhs, &bd, &bn, &bk);
        if (st != XF_OK) {
            if (report != nullptr) {
                report->status = st;
            }
            return st;   // 未绑定 ⇒ XF_STALE_HANDLE
        }
        void* xd = nullptr;
        int64_t xn = 0;
        XfValueKind xk = XF_VALUE_F64;
        st = XfField_ViewMut(x, &xd, &xn, &xk);
        if (st != XF_OK) {
            if (report != nullptr) {
                report->status = st;
            }
            return st;
        }
        if (bn != v.n || xn != v.n) {
            // ⚠ **同层同错同码**（D-06 裁定 4「以冻结头为准」+ D-08 裁定 16）：
            //   长度/值型错配是**调用方前提不满足**，不是「参数本身非法」⇒ 与同层
            //   `Oper.h`（`Oper.cpp:237`/`:468`/`:502`/`:562`/`:602`）与
            //   `Iter.h` 统一走 `XF_LINALG_SHAPE`。
            //   ⚠ **第三类「前提不满足」**（D-10 裁定 132）：**声明矛盾**
            //   （要 LDLT 但矩阵声明为全存储 / 对称存储却请求 LU 路径）⇒
            //   **同走** `XF_LINALG_SHAPE`（见上两分支）⇒ 本层「前提不满足 ⇒
            //   SHAPE」**三类**（长度错配 / 值型错配 / 声明矛盾）口径一致。
            //   ⚠ **判据边界**：`XF_BAD_PARAM` 仍留给**参数本身非法**（NULL 指针、
            //   越界枚举、`structSize` 不符、维数为负）——那不是错配，调用方
            //   改了参数本身就能继续。
            st = XF_LINALG_SHAPE;   // 长度 ≠ 阶数
        } else if (bk != XF_VALUE_F64 || xk != XF_VALUE_F64) {
            st = XF_LINALG_SHAPE;   // 本层只解 F64 场
        } else {
            bptr = static_cast<const double*>(bd);
            xptr = static_cast<double*>(xd);
        }
        if (st != XF_OK) {
            if (report != nullptr) {
                report->status = st;
            }
            return st;
        }
    }

    // ── 分解（主元判零阈值在内部按矩阵幅值定：相对判零）────────────────
    Factor* f = nullptr;
    st = Decompose(mat, opts, v, kind, symOp, &f);
    if (st != XF_OK) {
        // ⚠ **求解失败绝不清零 x**：x 保持调用方原值（XF 的硬纪律）
        if (report != nullptr) {
            report->status = st;
        }
        return st;
    }

    if (doSolve) {
        st = TriSolve(f, bptr, xptr);
        if (st != XF_OK) {
            if (report != nullptr) {
                report->status = st;
            }
            return st;
        }
    }

    if (report != nullptr) {
        report->status = XF_OK;
        report->iterNums = 1;            // 直解：一次分解
        report->fallback = 0;            // 本层无后端可降级 ⇒ 恒 0
        report->residNorm = 0.0;         // 直解：契约规定残差为 0
        report->residRelative = 0.0;     // 同上
        report->factorBytes = f->factorBytes;
        const int64_t nums = f->nnzL;
        report->factorNums = (nums > static_cast<int64_t>(INT32_MAX))
                                 ? INT32_MAX
                                 : static_cast<int32_t>(nums);
    }
    return XF_OK;
}

}  // namespace

extern "C" {

/// 预分解并缓存因子（供 `reuseSymbolic` 路径多次求解）
XfStatus XfMat_Factorize(XfMat mat, const XfSolverOpts* opts, XfSolveReport* report)
{
    return SolveImpl(mat, XF_HANDLE_NULL, XF_HANDLE_NULL, opts, report, false);
}

/// 求解线性方程组 A x = b
XfStatus XfMat_Solve(XfMat mat, XfField rhs, XfField x, const XfSolverOpts* opts,
                     XfSolveReport* report)
{
    return SolveImpl(mat, rhs, x, opts, report, true);
}

/// 三角施加（层内接缝）：对已分解的 LDLᵀ 因子施加 `Lc⁻¹` / `Lc⁻ᵀ`（`Lc = L·D^{1/2}`）。
///
/// ⚠ **置换透明**：算子作用在**原序**上（内部完成 `P` / `Pᵀ` 置换）⇒ 调用方
///   **不需要重建 `Ã = P·A·Pᵀ`**（置换是因子的私有状态：「`perm[new] = old`」）。
/// ⚠ **折入 `D^{1/2}`**：`op=0` 走 `Lc⁻¹ = D^{-1/2}·L⁻¹`（**先前代、再除 `√d`**），
///   `op=1` 走 `Lc⁻ᵀ = L⁻ᵀ·D^{-1/2}`（**先除 `√d`、再回代**）⇒ 调用方拿不到
///   裸 `L` ⇒「LDLᵀ 的 `L` 直接当 Cholesky 用」的陷阱在结构上写不出来。
/// ⚠ **零内部分配**：全部暂存走调用方提供的 `work` ⇒ 本入口**不分配任何内存**。
/// ⚠ **确定性**：前代按 `k` 升序、回代按 `k` 降序**串行** ⇒ 与 `TriSolve`
///   的遍历序**逐位同序** ⇒ 同一输入两次调用逐位相同。
XfStatus XfCsr_LdltApplyRaw(XfMat mat, int32_t op, const double* x, double* y,
                            double* work, int64_t n)
{
    // ── 参数本身非法 ⇒ XF_BAD_PARAM（判据边界见 `SolveImpl` 的明文判据：
    //    「NULL 指针、越界枚举、维数为负」留在 XF_BAD_PARAM）──────────────
    if (mat == XF_HANDLE_NULL || x == nullptr || y == nullptr || work == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n < 0) {
        return XF_BAD_PARAM;
    }
    if (op != 0 && op != 1) {
        return XF_BAD_PARAM;   // 越界枚举
    }
    // ── 调用方前提不满足 ⇒ XF_LINALG_SHAPE ──────────────────────────────
    const Factor* f = nullptr;
    int64_t order = 0;
    XF_PROPAGATE(ResolveLdltFactor(mat, &f, &order));
    if (n != order || f->n != order) {
        return XF_LINALG_SHAPE;   // 长度 ≠ 阶数
    }
    // ── 主元：非有限 ⇒ XF_OVERFLOW；非正 ⇒ XF_LINALG_ILL_COND ────────────
    //    ⚠ 裁定 117：此处**不得**用 XF_LINALG_SINGULAR（那是线性求解的主元语义，
    //    用在此处会误导处置）。
    for (int64_t k = 0; k < n; ++k) {
        if (!std::isfinite(f->dVal[k])) {
            return XF_OVERFLOW;
        }
        if (!(f->dVal[k] > 0.0)) {
            return XF_LINALG_ILL_COND;
        }
    }
    // ── 输入非有限 ⇒ XF_OVERFLOW ───────────────────────────────────────
    for (int64_t k = 0; k < n; ++k) {
        if (!std::isfinite(x[k])) {
            return XF_OVERFLOW;
        }
    }
    // ── 置换入：ỹ[k] = x[perm[k]] ──────────────────────────────────────
    for (int64_t k = 0; k < n; ++k) {
        work[k] = x[f->perm[k]];
    }
    if (op == 0) {
        // op=0：Lc⁻¹ = D^{-1/2}·L⁻¹ ⇒ 前代解 L z = ỹ（L 单位下三角，按列存）
        for (int64_t k = 0; k < n; ++k) {
            const double zk = work[k];
            for (int64_t t = f->lColPtr[k]; t < f->lColPtr[k + 1]; ++t) {
                work[f->lRowIdx[t]] -= f->lVal[t] * zk;
            }
        }
        // 折入 D^{1/2}：z[k] ← z[k] / √d[k]
        for (int64_t k = 0; k < n; ++k) {
            work[k] /= std::sqrt(f->dVal[k]);
        }
    } else {
        // op=1：Lc⁻ᵀ = L⁻ᵀ·D^{-1/2} ⇒ 先折入 D^{1/2}
        for (int64_t k = 0; k < n; ++k) {
            work[k] /= std::sqrt(f->dVal[k]);
        }
        // 回代：Lᵀ ỹ = z（(Lᵀ)[k][i] = L[i][k]，i > k；k 降序）
        for (int64_t k = n - 1; k >= 0; --k) {
            double s = work[k];
            for (int64_t t = f->lColPtr[k]; t < f->lColPtr[k + 1]; ++t) {
                s -= f->lVal[t] * work[f->lRowIdx[t]];
            }
            work[k] = s;
        }
    }
    // ── 结果非有限 ⇒ XF_OVERFLOW（此时**仍不写出参**）──────────────────
    for (int64_t k = 0; k < n; ++k) {
        if (!std::isfinite(work[k])) {
            return XF_OVERFLOW;
        }
    }
    // ── 置换出：y[perm[k]] = z[k]（回到原序）────────────────────────────
    for (int64_t k = 0; k < n; ++k) {
        y[f->perm[k]] = work[k];
    }
    return XF_OK;
}

/// 正主元检查（层内接缝）：已分解的 LDLᵀ 因子的全部主元是否**严格为正**。
///
/// ⚠ **只判被分解的那一半**：XF 的对称存储只存**下三角** ⇒ 本入口判的是
///   **下三角所定义的对称矩阵**是否 SPD；矩阵本身是否真对称由调用方另行校验
///   （公共面 `XfMat_CheckSymmetry`）⇒ **不需要新接缝**。
/// ⚠ **失败时不写出参**（`allPositive` / `minPivot` 保持调用方原值）。
XfStatus XfCsr_LdltCheckPositive(XfMat mat, int32_t* allPositive, double* minPivot)
{
    if (mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    const Factor* f = nullptr;
    int64_t order = 0;
    XF_PROPAGATE(ResolveLdltFactor(mat, &f, &order));
    if (f->n != order) {
        return XF_LINALG_SHAPE;
    }
    double mn = 0.0;
    bool first = true;
    for (int64_t k = 0; k < f->n; ++k) {
        if (!std::isfinite(f->dVal[k])) {
            return XF_OVERFLOW;
        }
        if (first || f->dVal[k] < mn) {
            mn = f->dVal[k];
            first = false;
        }
    }
    if (allPositive != nullptr) {
        *allPositive = (first || mn > 0.0) ? 1 : 0;
    }
    if (minPivot != nullptr) {
        *minPivot = mn;
    }
    return XF_OK;
}

}  // extern "C"
