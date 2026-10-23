/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Iter/IterKrylov.cpp
 *  模块:   linalg（L2 线代） / iter（Krylov 族迭代器 · GMRES / BiCGSTAB）
 *  职责:   实现层内接缝 `XfIter_SolveKrylov`（声明于 `LinalgInternal.h`）：
 *          预条件 GMRES(m)（右预条件 · 重启）与预条件 BiCGSTAB 的数值内核
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是 `Iter.cpp`（PCG）的同族兄弟，不是它的替代**：PCG 仍由
 *      `Iter.cpp` 承担（该文件另有组员在飞 ⇒ 本批次**零字节改动**）。
 *      ⇒ 公共面零变化（公共头目录未动）⇒ ABI 快照零变化。
 *
 *      **接线点**（`Iter.cpp` 的 kind 分派处）：`XF_ITER_GMRES` /
 *      `XF_ITER_BICGSTAB` ⇒ 调 `XfIter_SolveKrylov`（**已接线** · 2026-10-23
 *      负责人集成批）⇒ 公共入口 `XfIter_Solve` 对这两族**已可达**（公共面零变化）。
 *
 *      **算法选择与依据**：
 *      · **GMRES：右预条件 + 重启**（restart = 30，见 `kGmresCycleMax`）。
 *        右预条件的 Krylov 空间是 span{r, A·z, A²·z, …} ⇒ 最小二乘所
 *        最小化的**就是真残差** ‖b − A·x‖₂ ⇒ 报告里的 `residNorm` 是真值，
 *        且残差在循环内**单调不增**（最小化性质）⇒ 与 `Iter.h` 的收敛判据
 *        （真残差 / ‖b‖₂）逐字对齐。
 *      · **BiCGSTAB：右预条件**。非对称耦合块（流固弱耦合）上，收敛阶
 *        优于带重启的 GMRES(m)，且工作内存只有 O(n)（无基向量堆栈）。
 *
 *      **失败语义**（与 `Iter.h` 的失败矩阵逐条对齐，**不新增码**）：
 *      · 未达容差（含达到迭代上限）⇒ `XF_LINALG_NO_CONVERGE`（SERIOUS；合法
 *        数值结果，不是内核错误）；**失败时解场 x 逐位保持调用方原值**。
 *      · breakdown（GMRES：h_{k+1,k} 落到舍入地板 ⇒ Krylov 空间闭合；
 *        BiCGSTAB：ρ = 0 或 ω = 0）⇒ 同归 `XF_LINALG_NO_CONVERGE`
 *        （**数值事件**，不是输入错误 ⇒ 不用 `XF_LINALG_SHAPE`）。
 *      · 出现非有限值 ⇒ `XF_OVERFLOW`；预条件器不可用 ⇒
 *        `XF_LINALG_PRECOND_APPLIC`；长度/值型错配 ⇒ `XF_LINALG_SHAPE`。
 *
 *      **确定性**：无 RNG、无哈希序遍历、无并行归约；点积走 `XfVec_DotRaw`
 *      （按分量升序串行折叠），SpMV 走 `XfCsr_SpMVRawSym`（行内升序串行）
 *      ⇒ 同一输入两次求解**逐位相同**。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/iter、linalg/sparse、linalg/precond、core/mem、core/status、
 *          core/handle、core/field
 *  导出:   XfIter_SolveKrylov
 *  不变量: 失败时解场 x 保持调用方原值；报告失败时只回填 status；报告的 fallback/fallbackReason 恒 0（本族不静默降级）
 *  线程:   入口不持有跨调用状态（可并发调用；同一 Arena 不可并发）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（W34 批次：GMRES(m) + BiCGSTAB 真实实现）
 *      2026-10-23  rev2  **接线批同批订正（纯注释 + 声明落位）**（负责人集成批 ·
 *                        D-10 裁定 209 ⑦ / 裁定 210 ①）：
 *                        ① 本文件 include 的 `IterKrylov.h` **删除** ⇒ 声明改由
 *                           `LinalgInternal.h`（L2 层内接缝的**唯一事实源**）承担
 *                           ⇒ 消「第二个接缝声明载体」的分叉（裁定 209 ⑨）；
 *                        ② 头注的「接线点」段由「未接线」改为**已接线**；
 *                        ③ **数值零改动**（本文件的实现一字未动）。
 *============================================================================*/
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

/* ── 常量 ──────────────────────────────────────────────────────────────── */

/// 默认相对残差容差（与 `Iter.cpp` 的 PCG **同源同值**：`Sparse.h` 的
///   `XfSolverOpts.iterativeTol` 默认 1e-8）。
constexpr double kDefaultTol = 1e-8;

/// 阶数上界（列索引是 int32 ⇒ 阶数须能装进 int32；同时是 `maxIterUsed`
///   的 int32 口径上界）。与 `Iter.cpp` 同口径。
constexpr int64_t kMaxOrder = 2147483647;

/// GMRES 的**重启循环长度上限**（cycle length，单位：步）。
///
/// ⚠ **依据（不是拍脑袋）**：PETSc 的 restarted GMRES 默认 `restart = 30`
///   （Saad《迭代法与线性算子》给出的常用区间 30–100 的下端）⇒ 内存画像
///   (2m+1)·n·8 B（Arnoldi 基 V + 预条件基 Z）+ O(m²) 的稠密段。
/// ⚠ **后果（必须写明，否则调用方会误判迭代上限）**：`Iter.h` 头注的
///   「Krylov 维数为 n ⇒ n 步内收敛」**只对不重启的 GMRES 成立** ⇒ 重启
///   GMRES(m) **不保证** n 步内收敛 ⇒ `iterativeMax` 是**总迭代预算**
///   （跨循环累计），不是单循环长度。
constexpr int32_t kGmresCycleMax = 30;

/// GMRES 分解型 breakdown 的**相对阈值**：h_{k+1,k} ≤ kGmresBreakRel·‖A·z_k‖。
///
/// ⚠ **依据**：改进 Gram–Schmidt 的正交化舍入地板 ≈ ε·‖w‖（ε = 2⁻⁵² ≈
///   2.22e-16）⇒ 1e-14 ≈ 45·ε ⇒ 低于此值时**新方向完全由舍入误差主导**
///   ⇒ Krylov 空间在数值上已闭合（"happy breakdown"）⇒ 再重启也无进展
///   ⇒ 报 `XF_LINALG_NO_CONVERGE`（**不静默返回半解**）。
constexpr double kGmresBreakRel = 1e-14;

/// BiCGSTAB 的**真残差刷新周期**（迭代数）：递推残差会随迭代漂移 ⇒ 每
///   50 步用真残差 b − A·x 替换一次，并同步刷新影子残差 r̂（维持双正交
///   前提；否则 r̂ᵀr 会漂到 0 ⇒ 误判 breakdown）。
constexpr int32_t kBicgstabRefresh = 50;

/* ── 小工具 ────────────────────────────────────────────────────────────── */

/// 2-范数（点积经 `XfVec_DotRaw`：单线程、按分量升序串行折叠 ⇒ 逐位可复现）。
///
/// @return XF_OK；点积失败时透传状态码。
XfStatus Norm2(const double* v, int64_t n, double* out)
{
    double s = 0.0;
    const XfStatus st = XfVec_DotRaw(v, v, n, &s);
    if (st != XF_OK) {
        return st;
    }
    *out = std::sqrt(s);
    return XF_OK;
}

/// 全部分量有限？（非有限值 ⇒ `XF_OVERFLOW`）
bool AllFinite(const double* v, int64_t n)
{
    for (int64_t i = 0; i < n; ++i) {
        if (!std::isfinite(v[i])) {
            return false;
        }
    }
    return true;
}

/// 收敛判据：‖r‖₂/‖b‖₂ ≤ tolUsed；‖b‖₂ = 0 时改判绝对残差 ‖r‖₂ ≤ tolUsed。
///
/// ⚠ 该绝对分支**不具尺度不变性**（`Iter.h` 头注已写明）：把问题整体缩放
///   1e-12 会改变迭代次数。
bool ResidOk(double residNorm, double bnorm, double tol)
{
    if (bnorm > 0.0) {
        const double rel = residNorm / bnorm;
        return std::isfinite(rel) && (rel <= tol);
    }
    return residNorm <= tol;
}

/// 施加预条件：z ← M⁻¹·r（无预条件器 ⇒ z = r）。
///
/// @return XF_OK；预条件器不可用时返回**本族失败矩阵内**的码（族内码在此
///         归一，见下方映射；与 `Iter.cpp` 的 PCG 侧同款口径）。
XfStatus ApplyPrec(const XfPrecond* pre, const double* r, double* z, double* work,
                    int64_t n)
{
    if (pre == nullptr) {
        std::memcpy(z, r, static_cast<size_t>(n) * sizeof(double));
        return XF_OK;
    }
    const XfStatus st = XfPrec_ApplyRaw(pre, r, z, work, n);
    if (st == XF_OK) {
        return st;
    }
    /* ⚠ **族内码归一到本族失败矩阵**：预条件层可能返回 `XF_LINALG_SINGULAR`
     *   （ILU 因子出现零主元）——该码**不在** `Iter.h` 的失败矩阵里 ⇒ 归一为
     *   `XF_LINALG_PRECOND_APPLIC`（语义等价：该预条件器不适用于本矩阵），
     *   而**不是**原样透传（透传会让调用方收到契约外的码）。 */
    if (st == XF_LINALG_SINGULAR || st == XF_LINALG_PRECOND_APPLIC) {
        return XF_LINALG_PRECOND_APPLIC;
    }
    return st;
}

/// 报告清零（入口先清；失败时只回填 status ⇒ 迭代数与残差保持清零态）。
///
/// ⚠ **只清数据字段，不清 `structSize`**：它是**调用方写的 ABI 版本门**，
///   不是本次求解的数据（与 `XfMat_Solve` / `Iter.cpp` 同款口径）。
void ClearReport(XfIterReport* report)
{
    if (report == nullptr) {
        return;
    }
    report->status = XF_OK;
    report->iterNums = 0;
    report->converged = 0;
    report->precondKind = static_cast<int32_t>(XF_PRECOND_NONE);
    report->fallback = 0;
    report->fallbackReason = static_cast<int32_t>(XF_ITER_FALLBACK_NONE);
    report->residNorm = 0.0;
    report->residRelative = 0.0;
    report->tolUsed = 0.0;
    report->maxIterUsed = 0;
    report->workspaceBytes = 0;
}

/// 失败出口：**只回填 status**，解场 x 不动。
XfStatus Fail(XfIterReport* report, XfStatus st)
{
    if (report != nullptr) {
        report->status = st;
    }
    return st;
}

/// 成功出口：写满报告（**`structSize` 不写**：它是调用方写的 ABI 版本门）。
///
/// @param[in] iterNums     实际迭代次数。
/// @param[in] precondKind  实际生效的预条件器族。
/// @param[in] residNorm    最终**真**残差的 2-范数。
/// @param[in] bnorm        右端 2-范数（相对残差的分母）。
/// @param[in] tolUsed      实际生效的容差。
/// @param[in] maxIterUsed  实际生效的迭代上限。
/// @param[in] workBytes    工作缓冲字节。
void FillReport(XfIterReport* report, int32_t iterNums, int32_t precondKind,
                double residNorm, double bnorm, double tolUsed, int32_t maxIterUsed,
                int64_t workBytes)
{
    if (report == nullptr) {
        return;
    }
    report->status = XF_OK;
    report->iterNums = iterNums;
    report->converged = 1;
    report->precondKind = precondKind;
    report->fallback = 0;   ///< 本族永不降级（D-08 裁定 10）
    report->fallbackReason = static_cast<int32_t>(XF_ITER_FALLBACK_NONE);
    report->residNorm = residNorm;
    /* ‖b‖ = 0 时相对残差**定义为 0**（不得 NaN —— `Iter.h` 头注已写明）*/
    report->residRelative = (bnorm > 0.0) ? (residNorm / bnorm) : 0.0;
    report->tolUsed = tolUsed;
    report->maxIterUsed = maxIterUsed;
    report->workspaceBytes = workBytes;
}

/* ── 求解上下文（两个算法共用）──────────────────────────────────────────── */

/// 一次求解所需的全部**只读视图**与**已解析的选项**。
struct KrylovSetup {
    const int64_t* rowPtr = nullptr;  ///< 行指针（升序，长度 n+1）
    const int32_t* colIdx = nullptr;  ///< 列索引（行内升序）
    const double*  a = nullptr;       ///< 数值段（对称声明时只含存储半边）
    int64_t n = 0;                    ///< 阶数
    int32_t  symMode = 0;             ///< 0 = 按存储原样；1 = 对称补全
    const double* b = nullptr;        ///< 右端（只读）
    double* x = nullptr;              ///< 解场（**成功才写**）
    const XfPrecond* pre = nullptr;   ///< 预条件器（NULL = 不预条件）
    int32_t  preKind = 0;             ///< 实际生效的预条件器族
    double   tol = kDefaultTol;       ///< 实际生效的容差
    int32_t  initPolicy = 0;          ///< 初值策略（`XfIterInit`）
    int32_t  maxIterUsed = 0;         ///< 实际生效的迭代上限（总预算）
};

/// 施加算子：y ← A·x（对称声明 ⇒ **对称补全**，与 PCG 侧同款）。
XfStatus ApplyOperator(const KrylovSetup& s, const double* x, double* y)
{
    return XfCsr_SpMVRawSym(s.rowPtr, s.colIdx, s.a, s.n, s.symMode, x, y, 1.0, 0.0);
}

/// 真残差：r ← b − A·x（**真残差**，不是递推残差）。
///
/// @param[out] rnorm 真残差的 2-范数。
/// @return XF_OK；算子/范数失败时透传状态码；残差非有限 ⇒ XF_OVERFLOW。
XfStatus TrueResidual(const KrylovSetup& s, const double* x, double* ax, double* r,
                       double* rnorm)
{
    XfStatus st = ApplyOperator(s, x, ax);
    if (st != XF_OK) {
        return st;
    }
    for (int64_t i = 0; i < s.n; ++i) {
        r[i] = s.b[i] - ax[i];
    }
    st = Norm2(r, s.n, rnorm);
    if (st != XF_OK) {
        return st;
    }
    if (!std::isfinite(*rnorm)) {
        return XF_OVERFLOW;
    }
    return XF_OK;
}

/* ── GMRES(m)（右预条件 · 重启）─────────────────────────────────────────── */

/**
 * @brief 预条件 GMRES(m)：解 A x = b（右预条件，重启）。
 *
 * @verbatim
 *   r = b − A·x₀ ;  β = ‖r‖₂ ;  V₀ = r/β
 *   repeat（循环长度 m，跨循环累计迭代预算）
 *       z_k = M⁻¹·V_k ;  w = A·z_k
 *       for i = 0..k:  h[i][k] = V_iᵀw ;  w −= h[i][k]·V_i     // 改进 Gram–Schmidt
 *       h[k+1][k] = ‖w‖₂ ;  V_{k+1} = w / h[k+1][k]
 *       Givens 旋转：把 H 的第 k 列化为上三角，同时旋转右端 g
 *       残差估计 = |g[k+1]|（**就是真残差**：右预条件 ⇒ 最小二乘最小化的
 *                 正是 ‖b − A·x‖₂）
 *   回代 R·y = g ;  x ← x + Σ y_i·z_i
 *   真残差复核：r ← b − A·x（**报告里的残差永远是真值**）
 * @endverbatim
 *
 * @return XF_OK（收敛）；`XF_LINALG_NO_CONVERGE`（达上限 / breakdown）；
 *         `XF_OVERFLOW`（非有限值）；预条件器/算子失败时透传状态码。
 */
XfStatus SolveGmres(const KrylovSetup& s, XfArena* arena, XfIterReport* report)
{
    const int64_t n = s.n;
    const size_t nv = static_cast<size_t>(n);
    const int32_t m = (s.maxIterUsed < kGmresCycleMax) ? s.maxIterUsed : kGmresCycleMax;

    /* ── 工作缓冲（向量段 + 稠密段）── */
    const int64_t vecNums = 4 + static_cast<int64_t>(m) + static_cast<int64_t>(m + 1);
    const int64_t vecBytes = vecNums * n * static_cast<int64_t>(sizeof(double));
    const int64_t denseNums = static_cast<int64_t>(m + 1) * static_cast<int64_t>(m) +
                              3 * static_cast<int64_t>(m) +
                              2 * static_cast<int64_t>(m + 1);
    const int64_t denseBytes = denseNums * static_cast<int64_t>(sizeof(double));
    const int64_t workBytes = vecBytes + denseBytes;

    void* rawWork = nullptr;
    XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(workBytes), &rawWork);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    double* const base = static_cast<double*>(rawWork);
    double* const xw = base;                                       ///< 解的工作副本
    double* const r = xw + nv;                                      ///< 残差
    double* const w = r + nv;                                       ///< 算子输出
    double* const pw = w + nv;                                      ///< 预条件暂存
    double* const V = pw + nv;                                      ///< Arnoldi 基 (m+1)×n
    double* const Z = V + static_cast<size_t>(m + 1) * nv;          ///< 预条件基 m×n
    double* const H = base + static_cast<size_t>(vecNums) * nv;     ///< Hessenberg (m+1)×m
    double* const cs = H + static_cast<size_t>(m + 1) * static_cast<size_t>(m);
    double* const sn = cs + static_cast<size_t>(m);
    double* const g = sn + static_cast<size_t>(m);
    double* const y = g + static_cast<size_t>(m + 1);

    /* ── 初值（零初值**不读** x 的入口内容；上一增量解读之）── */
    if (s.initPolicy == static_cast<int32_t>(XF_ITER_INIT_PREV_SOLUTION)) {
        std::memcpy(xw, s.x, nv * sizeof(double));
    } else {
        for (size_t i = 0; i < nv; ++i) {
            xw[i] = 0.0;
        }
    }

    /* ── 右端范数与初始残差 ── */
    double bnorm = 0.0;
    st = Norm2(s.b, n, &bnorm);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (!std::isfinite(bnorm)) {
        return Fail(report, XF_OVERFLOW);
    }
    double rnorm = 0.0;
    st = TrueResidual(s, xw, w, r, &rnorm);
    if (st != XF_OK) {
        return Fail(report, st);
    }

    /* ── 初始判据（初值已满足 ⇒ 0 次迭代即收敛）── */
    if (ResidOk(rnorm, bnorm, s.tol)) {
        std::memcpy(s.x, xw, nv * sizeof(double));
        FillReport(report, 0, s.preKind, rnorm, bnorm, s.tol, s.maxIterUsed, workBytes);
        return XF_OK;
    }

    int32_t iter = 0;
    while (iter < s.maxIterUsed) {
        /* 本循环的起点：V₀ = r/β */
        for (size_t i = 0; i < nv; ++i) {
            V[i] = r[i] / rnorm;
        }
        for (int64_t j = 0; j < static_cast<int64_t>(m + 1) * static_cast<int64_t>(m); ++j) {
            H[j] = 0.0;
        }
        for (int32_t j = 0; j <= m; ++j) {
            g[static_cast<size_t>(j)] = 0.0;
        }
        g[0] = rnorm;

        const int32_t cycleLen =
            (s.maxIterUsed - iter < m) ? (s.maxIterUsed - iter) : m;
        int32_t kStop = -1;      ///< 本循环实际参与的最后一列（-1 = 一列都没成）
        bool invariant = false;  ///< Krylov 空间闭合（再重启也无进展）

        for (int32_t k = 0; k < cycleLen; ++k) {
            /* z_k = M⁻¹·V_k */
            st = ApplyPrec(s.pre, V + static_cast<size_t>(k) * nv,
                           Z + static_cast<size_t>(k) * nv, pw, n);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            /* w = A·z_k */
            st = ApplyOperator(s, Z + static_cast<size_t>(k) * nv, w);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            if (!AllFinite(w, n)) {
                return Fail(report, XF_OVERFLOW);
            }
            double wnormBefore = 0.0;
            st = Norm2(w, n, &wnormBefore);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            /* 改进 Gram–Schmidt（按 i 升序串行 ⇒ 逐位可复现） */
            for (int32_t i = 0; i <= k; ++i) {
                double hik = 0.0;
                st = XfVec_DotRaw(V + static_cast<size_t>(i) * nv, w, n, &hik);
                if (st != XF_OK) {
                    return Fail(report, st);
                }
                if (!std::isfinite(hik)) {
                    return Fail(report, XF_OVERFLOW);
                }
                H[static_cast<size_t>(i) * static_cast<size_t>(m) + static_cast<size_t>(k)] = hik;
                XfVec_AxpyRaw(-hik, w, V + static_cast<size_t>(i) * nv, n);
            }
            double hnext = 0.0;
            st = Norm2(w, n, &hnext);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            if (!std::isfinite(hnext)) {
                return Fail(report, XF_OVERFLOW);
            }
            H[static_cast<size_t>(k + 1) * static_cast<size_t>(m) + static_cast<size_t>(k)] = hnext;

            /* 施加已有的 Givens 旋转（第 k 列） */
            for (int32_t i = 0; i < k; ++i) {
                const size_t c = static_cast<size_t>(k);
                const double hi = H[static_cast<size_t>(i) * static_cast<size_t>(m) + c];
                const double hip = H[static_cast<size_t>(i + 1) * static_cast<size_t>(m) + c];
                H[static_cast<size_t>(i) * static_cast<size_t>(m) + c] = cs[i] * hi + sn[i] * hip;
                H[static_cast<size_t>(i + 1) * static_cast<size_t>(m) + c] =
                    -sn[i] * hi + cs[i] * hip;
            }
            /* 新的 Givens：把 h[k+1][k] 消成 0 */
            const size_t kk = static_cast<size_t>(k) * static_cast<size_t>(m) + static_cast<size_t>(k);
            const double rho = std::hypot(H[kk], hnext);
            if (!std::isfinite(rho)) {
                return Fail(report, XF_OVERFLOW);
            }
            if (!(rho > 0.0)) {
                /* 整列为零（A·z_k = 0）⇒ 该列不可用 ⇒ Krylov 空间已闭合 */
                invariant = true;
                break;
            }
            cs[k] = H[kk] / rho;
            sn[k] = hnext / rho;
            H[kk] = rho;
            H[static_cast<size_t>(k + 1) * static_cast<size_t>(m) + static_cast<size_t>(k)] = 0.0;
            g[static_cast<size_t>(k + 1)] = -sn[k] * g[static_cast<size_t>(k)];
            g[static_cast<size_t>(k)] = cs[k] * g[static_cast<size_t>(k)];
            iter += 1;
            kStop = k;

            if (hnext <= kGmresBreakRel * wnormBefore) {
                /* 新方向落到舍入地板 ⇒ Krylov 空间数值上闭合（本列仍有效）*/
                invariant = true;
                break;
            }
            /* V_{k+1} = w / h_{k+1,k} */
            for (size_t i = 0; i < nv; ++i) {
                V[static_cast<size_t>(k + 1) * nv + i] = w[i] / hnext;
            }
            /* 残差估计达标 ⇒ 收尾（回代 + 真残差复核） */
            if (ResidOk(std::fabs(g[static_cast<size_t>(k + 1)]), bnorm, s.tol)) {
                break;
            }
        }

        if (kStop < 0) {
            /* 一列都没成 ⇒ 无任何进展可做（不是"还没收敛"，是"走不动了"）*/
            return Fail(report, XF_LINALG_NO_CONVERGE);
        }

        /* ── 回代：R·y = g（R 为 H 的上三角部分）── */
        for (int32_t i = kStop; i >= 0; --i) {
            double acc = g[static_cast<size_t>(i)];
            for (int32_t j = i + 1; j <= kStop; ++j) {
                acc -= H[static_cast<size_t>(i) * static_cast<size_t>(m) +
                         static_cast<size_t>(j)] * y[static_cast<size_t>(j)];
            }
            const double diag = H[static_cast<size_t>(i) * static_cast<size_t>(m) +
                                  static_cast<size_t>(i)];
            if (!(diag > 0.0) || !std::isfinite(diag)) {
                return Fail(report, XF_LINALG_NO_CONVERGE);
            }
            y[static_cast<size_t>(i)] = acc / diag;
        }

        /* ── x ← x + Σ y_i·z_i ── */
        for (int32_t i = 0; i <= kStop; ++i) {
            const double yi = y[static_cast<size_t>(i)];
            if (yi != 0.0) {
                XfVec_AxpyRaw(yi, xw, Z + static_cast<size_t>(i) * nv, n);
            }
        }

        /* ── 真残差复核（报告里的残差永远是真值）── */
        st = TrueResidual(s, xw, w, r, &rnorm);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (ResidOk(rnorm, bnorm, s.tol)) {
            std::memcpy(s.x, xw, nv * sizeof(double));
            FillReport(report, iter, s.preKind, rnorm, bnorm, s.tol, s.maxIterUsed,
                       workBytes);
            return XF_OK;
        }
        if (invariant) {
            /* Krylov 空间闭合 ⇒ 重启也不会有进展 ⇒ 明确失败（不返回半解）*/
            return Fail(report, XF_LINALG_NO_CONVERGE);
        }
        /* 否则：进入下一循环（重启），r 已是真残差 */
    }

    /* ── 达到迭代上限仍未收敛：合法的数值结果（不是内核错误）── */
    return Fail(report, XF_LINALG_NO_CONVERGE);
}

/* ── BiCGSTAB（右预条件）───────────────────────────────────────────────── */

/**
 * @brief 预条件 BiCGSTAB：解 A x = b（右预条件）。
 *
 * @verbatim
 *   r = b − A·x₀ ;  r̂ = r ;  ρ_prev = 1 ;  α = 1 ;  ω = 1
 *   repeat k = 1 .. maxIterUsed
 *       ρ = r̂ᵀr                                   // ρ = 0 ⇒ breakdown
 *       β = (ρ/ρ_prev)·(α/ω)
 *       p = r + β·(p − ω·v)
 *       p̂ = M⁻¹·p ;  v = A·p̂                    // ‖v‖ = 0 ⇒ breakdown
 *       α = ρ / (r̂ᵀv)
 *       s = r − α·v
 *       if ‖s‖ 达标:  x += α·p̂ ; 真残差复核 ; 达标 ⇒ 收敛
 *       ŝ = M⁻¹·s ;  t = A·ŝ
 *       ω = (tᵀs)/(tᵀt)                          // ω = 0 ⇒ breakdown
 *       x += α·p̂ + ω·ŝ ;  r = s − ω·t
 *       真残差复核（递推残差达标时）
 * @endverbatim
 *
 * @return XF_OK（收敛）；`XF_LINALG_NO_CONVERGE`（达上限 / breakdown）；
 *         `XF_OVERFLOW`（非有限值）；预条件器/算子失败时透传状态码。
 */
XfStatus SolveBicgstab(const KrylovSetup& s, XfArena* arena, XfIterReport* report)
{
    const int64_t n = s.n;
    const size_t nv = static_cast<size_t>(n);

    /* ── 工作缓冲（11 个向量；BiCGSTAB 无基向量堆栈 ⇒ O(n) 内存）── */
    const int64_t vecNums = 11;
    const int64_t workBytes = vecNums * n * static_cast<int64_t>(sizeof(double));
    void* rawWork = nullptr;
    XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(workBytes), &rawWork);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    double* const base = static_cast<double*>(rawWork);
    double* const xw = base;      ///< 解的工作副本
    double* const r = xw + nv;    ///< 残差
    double* const rh = r + nv;    ///< 影子残差 r̂
    double* const p = rh + nv;    ///< 搜索方向
    double* const v = p + nv;     ///< A·p̂
    double* const ph = v + nv;    ///< p̂ = M⁻¹p
    double* const sv = ph + nv;   ///< s = r − αv
    double* const sh = sv + nv;   ///< ŝ = M⁻¹s
    double* const t = sh + nv;    ///< t = A·ŝ
    double* const ax = t + nv;    ///< A·x（真残差复核用）
    double* const pw = ax + nv;   ///< 预条件暂存

    /* ── 初值 ── */
    if (s.initPolicy == static_cast<int32_t>(XF_ITER_INIT_PREV_SOLUTION)) {
        std::memcpy(xw, s.x, nv * sizeof(double));
    } else {
        for (size_t i = 0; i < nv; ++i) {
            xw[i] = 0.0;
        }
    }

    double bnorm = 0.0;
    st = Norm2(s.b, n, &bnorm);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (!std::isfinite(bnorm)) {
        return Fail(report, XF_OVERFLOW);
    }
    double rnorm = 0.0;
    st = TrueResidual(s, xw, ax, r, &rnorm);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (ResidOk(rnorm, bnorm, s.tol)) {
        std::memcpy(s.x, xw, nv * sizeof(double));
        FillReport(report, 0, s.preKind, rnorm, bnorm, s.tol, s.maxIterUsed, workBytes);
        return XF_OK;
    }
    std::memcpy(rh, r, nv * sizeof(double));

    double rhoPrev = 1.0;
    double alpha = 1.0;
    double omega = 1.0;

    for (int32_t iter = 1; iter <= s.maxIterUsed; ++iter) {
        /* ── ρ = r̂ᵀr ── */
        double rho = 0.0;
        st = XfVec_DotRaw(rh, r, n, &rho);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(rho)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (rho == 0.0) {
            /* 影子残差与残差正交 ⇒ breakdown（数值事件，非输入错误）*/
            return Fail(report, XF_LINALG_NO_CONVERGE);
        }
        /* ── β = (ρ/ρ_prev)·(α/ω) ── */
        double beta = 0.0;
        if (iter > 1) {
            if (omega == 0.0) {
                return Fail(report, XF_LINALG_NO_CONVERGE);   // ω = 0 ⇒ breakdown
            }
            beta = (rho / rhoPrev) * (alpha / omega);
            if (!std::isfinite(beta)) {
                return Fail(report, XF_OVERFLOW);
            }
        }
        /* ── p = r + β·(p − ω·v) ── */
        for (size_t i = 0; i < nv; ++i) {
            p[i] = r[i] + beta * (p[i] - omega * v[i]);
        }
        /* ── p̂ = M⁻¹·p ;  v = A·p̂ ── */
        st = ApplyPrec(s.pre, p, ph, pw, n);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        st = ApplyOperator(s, ph, v);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!AllFinite(v, n)) {
            return Fail(report, XF_OVERFLOW);
        }
        double vnorm = 0.0;
        st = Norm2(v, n, &vnorm);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (vnorm == 0.0) {
            return Fail(report, XF_LINALG_NO_CONVERGE);   // breakdown：A·p̂ = 0
        }
        /* ── α = ρ / (r̂ᵀv) ── */
        double rhv = 0.0;
        st = XfVec_DotRaw(rh, v, n, &rhv);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(rhv)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (rhv == 0.0) {
            return Fail(report, XF_LINALG_NO_CONVERGE);   // breakdown
        }
        alpha = rho / rhv;
        if (!std::isfinite(alpha)) {
            return Fail(report, XF_OVERFLOW);
        }
        /* ── s = r − α·v ── */
        for (size_t i = 0; i < nv; ++i) {
            sv[i] = r[i] - alpha * v[i];
        }
        double snorm = 0.0;
        st = Norm2(sv, n, &snorm);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(snorm)) {
            return Fail(report, XF_OVERFLOW);
        }

        /* ── 提前收敛分支：‖s‖ 已达标 ⇒ 只做半步更新 ── */
        if (ResidOk(snorm, bnorm, s.tol)) {
            XfVec_AxpyRaw(alpha, xw, ph, n);
            st = TrueResidual(s, xw, ax, r, &rnorm);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            if (ResidOk(rnorm, bnorm, s.tol)) {
                std::memcpy(s.x, xw, nv * sizeof(double));
                FillReport(report, iter, s.preKind, rnorm, bnorm, s.tol, s.maxIterUsed,
                           workBytes);
                return XF_OK;
            }
            /* 真残差不达标 ⇒ 残差替换（r ← 真残差）并刷新影子残差 */
            std::memcpy(rh, r, nv * sizeof(double));
            rhoPrev = rho;
            continue;
        }

        /* ── ŝ = M⁻¹·s ;  t = A·ŝ ── */
        st = ApplyPrec(s.pre, sv, sh, pw, n);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        st = ApplyOperator(s, sh, t);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!AllFinite(t, n)) {
            return Fail(report, XF_OVERFLOW);
        }
        /* ── ω = (tᵀs)/(tᵀt) ── */
        double tt = 0.0;
        st = XfVec_DotRaw(t, t, n, &tt);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(tt)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (tt == 0.0) {
            return Fail(report, XF_LINALG_NO_CONVERGE);   // breakdown：t = 0
        }
        double ts = 0.0;
        st = XfVec_DotRaw(t, sv, n, &ts);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(ts)) {
            return Fail(report, XF_OVERFLOW);
        }
        omega = ts / tt;
        if (!std::isfinite(omega)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (omega == 0.0) {
            return Fail(report, XF_LINALG_NO_CONVERGE);   // breakdown：ω = 0
        }

        /* ── x += α·p̂ + ω·ŝ ;  r = s − ω·t ── */
        for (size_t i = 0; i < nv; ++i) {
            xw[i] += alpha * ph[i] + omega * sh[i];
            r[i] = sv[i] - omega * t[i];
        }
        rhoPrev = rho;

        st = Norm2(r, n, &rnorm);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(rnorm)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (ResidOk(rnorm, bnorm, s.tol)) {
            /* 真残差复核（递推残差会漂移）*/
            st = TrueResidual(s, xw, ax, r, &rnorm);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            if (ResidOk(rnorm, bnorm, s.tol)) {
                std::memcpy(s.x, xw, nv * sizeof(double));
                FillReport(report, iter, s.preKind, rnorm, bnorm, s.tol, s.maxIterUsed,
                           workBytes);
                return XF_OK;
            }
            /* 残差替换 + 影子残差刷新 */
            std::memcpy(rh, r, nv * sizeof(double));
        }
        /* 周期性真残差刷新（防递推残差漂移导致的假停滞）*/
        if ((iter % kBicgstabRefresh) == 0) {
            st = TrueResidual(s, xw, ax, r, &rnorm);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            std::memcpy(rh, r, nv * sizeof(double));
        }
    }

    /* ── 达到迭代上限仍未收敛：合法的数值结果（不是内核错误）── */
    return Fail(report, XF_LINALG_NO_CONVERGE);
}

}  // namespace

extern "C" {

/**
 * @brief Krylov 族求解（**GMRES(m) / BiCGSTAB**；不含 PCG）。[LAYER-INTERNAL]
 *
 * **本入口的定位**：它是 `XfIter_Solve` 的**分派目标**（`opts->kind` 为
 * `XF_ITER_GMRES` / `XF_ITER_BICGSTAB`），不是并列的公共入口 ⇒ 公共面零
 * 变化、ABI 快照零变化。
 *
 * @param[in]  arena   工作缓冲作用域（配额不足返回 XF_OOM）。
 * @param[in]  mat     矩阵句柄（数值须已装配完成）。
 * @param[in]  rhs     右端场（实向量；长度须 == 矩阵阶数；**只读**）。
 * @param[out] x       解场（实向量；长度须 == 矩阵阶数；**整场写**）。
 * @param[in]  precond 预条件器（NULL = 不预条件；经层内裸通道接缝施加）。
 * @param[in]  opts    迭代选项（`structSize` 须 == `sizeof(XfIterOpts)`；
 *                     `kind` 须 == `XF_ITER_GMRES` 或 `XF_ITER_BICGSTAB`）。
 * @param[out] report  迭代报告（可空；`structSize` 是调用方写的 ABI 版本门，
 *                     本入口**只清数据字段、不改写它**）。
 * @return XF_OK（收敛）；参数非法 `XF_BAD_PARAM`；场未绑定 `XF_STALE_HANDLE`；
 *         长度/值型错配 `XF_LINALG_SHAPE`；预条件器不适用
 *         `XF_LINALG_PRECOND_APPLIC`；未达容差（含 breakdown）
 *         `XF_LINALG_NO_CONVERGE`；配额不足 `XF_OOM`；非有限值
 *         `XF_OVERFLOW`；`kind` 非本入口承载的族 `XF_BAD_PARAM`
 *         （`XF_ITER_CG_HYPER` 返 `XF_NOT_IMPLEMENTED`）。
 * @note **失败时 x 保持调用方原值**（迭代在内部副本上进行）⇒ 调用方**必须**
 *       凭返回值判定成败，不能凭 x 的内容判定。
 */
XfStatus XfIter_SolveKrylov(XfArena* arena, XfMat mat, XfField rhs, XfField x,
                            const XfPrecond* precond, const XfIterOpts* opts,
                            XfIterReport* report)
{
    /* ── ① 报告：每次调用后覆盖（不累加）；失败时只回填 status ── */
    ClearReport(report);

    /* ── ② 参数校验（顺序即优先级：参数 → 选项 → 句柄 → 形状）── */
    if (arena == nullptr) {
        return Fail(report, XF_BAD_PARAM);
    }
    if (XF_HANDLE_VALID(mat) != XF_OK) {
        return Fail(report, XF_BAD_PARAM);
    }
    if (XF_HANDLE_VALID(rhs) != XF_OK) {
        return Fail(report, XF_BAD_PARAM);
    }
    if (XF_HANDLE_VALID(x) != XF_OK) {
        return Fail(report, XF_BAD_PARAM);
    }
    if (opts == nullptr) {
        /* 无法确定算法族（本入口不承载"全默认 = PCG"的语义）*/
        return Fail(report, XF_BAD_PARAM);
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfIterOpts))) {
        return Fail(report, XF_BAD_PARAM);
    }
    /* ⚠ `kind` 按**原始字节**读：调用方可能传入枚举范围外的值（负路径要测的
     *   就是它），按枚举类型读越界值是 UB（与 `Iter.cpp` 同款做法）。 */
    int32_t kindRaw = 0;
    std::memcpy(&kindRaw, &opts->kind, sizeof(int32_t));
    const bool isGmres = (kindRaw == static_cast<int32_t>(XF_ITER_GMRES));
    const bool isBicgstab = (kindRaw == static_cast<int32_t>(XF_ITER_BICGSTAB));
    if (!isGmres && !isBicgstab) {
        if (kindRaw == static_cast<int32_t>(XF_ITER_CG_HYPER)) {
            /* 未实现的 Krylov 族：MILD，**绝不静默退回别的算法** */
            return Fail(report, XF_NOT_IMPLEMENTED);
        }
        /* PCG 归 `Iter.cpp`；直解族与越界值是参数本身非法 */
        return Fail(report, XF_BAD_PARAM);
    }
    if (!std::isfinite(opts->iterativeTol)) {
        return Fail(report, XF_BAD_PARAM);   // NaN / Inf
    }
    if (opts->initPolicy != static_cast<int32_t>(XF_ITER_INIT_ZERO) &&
        opts->initPolicy != static_cast<int32_t>(XF_ITER_INIT_PREV_SOLUTION)) {
        return Fail(report, XF_BAD_PARAM);
    }
    if (opts->iterativeMax > 0 && opts->iterativeMax > 2147483647) {
        return Fail(report, XF_BAD_PARAM);   // 溢出 int32 ⇒ 参数本身非法
    }

    /* ── ③ 矩阵视图（层内接缝；句柄失效 ⇒ XF_STALE_HANDLE）── */
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = static_cast<int32_t>(XF_MAT_GENERAL);
    int32_t matKind = static_cast<int32_t>(XF_VALUE_F64);
    XfStatus st = XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &matKind);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (n <= 0 || n > kMaxOrder) {
        return Fail(report, XF_BAD_PARAM);
    }
    if (matKind != static_cast<int32_t>(XF_VALUE_F64)) {
        return Fail(report, XF_LINALG_SHAPE);   // 值型错配：本层只解 F64
    }
    /* ⚠ **本族不设 SPD 前提**：GMRES / BiCGSTAB 面向非对称算子 ⇒ 与 PCG 的
     *   「矩阵须声明为对称」前提**不同**（那是共轭性的前提，不是本族的前提）
     *   ⇒ 对称**声明**的矩阵按**对称补全**施加（symMode = 1），其余按存储
     *   原样（symMode = 0）⇒ 与 `XfCsr_SpMVRawSym` 的口径逐字一致。 */
    const int32_t symMode =
        (symmetry == static_cast<int32_t>(XF_MAT_SYMMETRIC)) ? 1 : 0;
    const void* rawVals = nullptr;
    st = XfCsr_ValueView(mat, &rawVals, &nnz);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    const double* const a = static_cast<const double*>(rawVals);
    if (a == nullptr) {
        return Fail(report, XF_BAD_PARAM);
    }

    /* ── ④ 场视图（未绑定数据段 ⇒ XF_STALE_HANDLE）── */
    const void* bRaw = nullptr;
    int64_t bLen = 0;
    XfValueKind bKind = XF_VALUE_F64;
    st = XfField_View(rhs, &bRaw, &bLen, &bKind);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    void* xRaw = nullptr;
    int64_t xLen = 0;
    XfValueKind xKind = XF_VALUE_F64;
    st = XfField_ViewMut(x, &xRaw, &xLen, &xKind);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (bLen != n || xLen != n) {
        return Fail(report, XF_LINALG_SHAPE);   // 长度 ≠ 阶数
    }
    if (bKind != XF_VALUE_F64 || xKind != XF_VALUE_F64) {
        return Fail(report, XF_LINALG_SHAPE);   // 值型错配
    }

    /* ── ⑤ 预条件器（显式参数；**不设** ILU 族的适用性门）── */
    int32_t preKind = static_cast<int32_t>(XF_PRECOND_NONE);
    if (precond != nullptr) {
        int32_t kindOfPre = static_cast<int32_t>(XF_PRECOND_NONE);
        int64_t preN = 0;
        st = XfPrec_Describe(precond, &kindOfPre, &preN);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        /* ⚠ **本族不拒 ILU 族**（与 PCG 侧相反，且是**有理由**的相反）：
         *   PCG 拒 ILU 的理由是「M⁻¹ 非对称 ⇒ 共轭性不成立」——那是 **PCG
         *   专属**的数学前提；GMRES / BiCGSTAB **不要求共轭性** ⇒ ILU 对本族
         *   **完全适用**（`Sparse.h` 对 `XF_ITER_GMRES` 的族注也写明「预条件
         *   GMRES（非对称，ILU(k) 预条件）」）⇒ 拒它反而是**误杀**。
         *   ⚠ 对称**声明**的矩阵上 ILU 族**连构造都不成立**（γ 门，
         *   `Precond.h` rev6）⇒ 该组合在本层**不可达**，无需在此设门。 */
        if (preN != n) {
            return Fail(report, XF_LINALG_PRECOND_APPLIC);   // 形状不符
        }
        preKind = kindOfPre;
    }

    /* ── ⑥ 组装求解上下文 ── */
    KrylovSetup setup;
    setup.rowPtr = rowPtr;
    setup.colIdx = colIdx;
    setup.a = a;
    setup.n = n;
    setup.symMode = symMode;
    setup.b = static_cast<const double*>(bRaw);
    setup.x = static_cast<double*>(xRaw);
    setup.pre = precond;
    setup.preKind = preKind;
    setup.tol = (opts->iterativeTol > 0.0) ? opts->iterativeTol : kDefaultTol;
    setup.initPolicy = opts->initPolicy;
    /* 迭代上限：请求值 <= 0 ⇒ 默认 = 阶数 n（Krylov 维数为 n；头注已写明
     *   "浮点下 n 步可能仍达不到容差" ⇒ 达上限未收敛是合法数值结果）*/
    setup.maxIterUsed =
        (opts->iterativeMax > 0) ? opts->iterativeMax : static_cast<int32_t>(n);

    /* ── ⑦ 分派到具体算法 ── */
    if (isGmres) {
        return SolveGmres(setup, arena, report);
    }
    return SolveBicgstab(setup, arena, report);
}

}  // extern "C"
