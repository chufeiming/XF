/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Iter/Iter.cpp
 *  模块:   linalg（L2 线代） / iter（Krylov 族迭代器 · 真实实现）
 *  职责:   实现 Iter.h 的唯一公共入口 `XfIter_Solve`：预条件共轭梯度（PCG）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Krylov 族的分派**：`XF_ITER_PCG` 由本文件承担；`XF_ITER_GMRES` /
 *      `XF_ITER_BICGSTAB` 由**层内接缝** `XfIter_SolveKrylov` 承担（`Iter/
 *      IterKrylov.cpp` · W34 落地 · 2026-10-23 由负责人接线）；`XF_ITER_CG_HYPER`
 *      仍**未实现** ⇒ 恒返 `XF_NOT_IMPLEMENTED`（MILD），**绝不静默退回别的算法**；
 *      非 Krylov 取值（直解族）或越界值 ⇒ `XF_BAD_PARAM`。
 *
 *      **算法前提只读调用方声明**（D-05 裁定 2 / D-08 裁定 16）：矩阵声明为
 *      `XF_MAT_SYMMETRIC` 才进入 PCG；声明为一般/反对称/指示 ⇒ `XF_LINALG_SHAPE`
 *      （"前提不满足"，**不是** `XF_LINALG_ILL_COND`——那是 FATAL，会丢弃整个
 *      Analysis）。⚠ **不做任何抽样**（抽样会破坏确定性）⇒ "矩阵是不是正定"只剩
 *      **确定性 breakdown 事件**可查：ρ ≤ 0（预条件后矩阵非正定）与 pᵀq ≤ 0（算子
 *      在当前 Krylov 空间不正定）⇒ 都归 `XF_LINALG_NO_CONVERGE`。
 *      **ILU 族可作预条件器**（对称一致模式落地）：对称声明的矩阵上，ILU 族
 *      走**对称一致**分解（完整对称算子 + M = L·D·Lᵀ ⇒ M⁻¹ 对称正定）⇒ PCG 的
 *      **共轭性前提成立** ⇒ 适用。经典 ILU（一般声明的矩阵 ⇒ M⁻¹ 非对称）由
 *      **本入口**（PCG 消费侧）快失败（`XF_LINALG_PRECOND_APPLIC`）；不拒则表现
 *      为"迭代到上限仍不收敛"⇒ 调用方会误判成容差/规模问题。
 *
 *      **出参纪律**（D-08 裁定 5，照 `XfMat_Solve` 同款）：**任何失败时解场 x
 *      保持调用方原值** ⇒ 迭代**始终在内部副本**上进行，成功才整场写回；报告
 *      **入口先清零**（只清**数据字段**，`structSize` 是调用方写的 ABI 版本门
 *      ⇒ 不动），失败时**只回填 status**（迭代数与残差在失败时是清零态）。
 *
 *      **收敛判据**：2-范数**相对**残差 ‖b−Ax‖₂/‖b‖₂ ≤ tolUsed；‖b‖₂ = 0 时
 *      改判**绝对**残差 ‖r‖₂ ≤ tolUsed（该分支不具尺度不变性，头注已写明）。
 *      ⚠ 判据用**真残差**（b − A·x）而非递推残差（后者会漂移）⇒ 每轮在递推
 *      残差达标时**复核一次真残差**；复核不通过则**残差替换**（r ← 真残差）后
 *      继续迭代 ⇒ 报告里的 residNorm/residRelative 永远是**真值**。
 *
 *      **单次调用内预条件器固定**（D-08 裁定 11）：M 在迭代中变化则共轭性不成立 ⇒ 本
 *      入口**不**重分解 M。**确定性**：无 RNG、无哈希序遍历；点积走 `XfVec_DotRaw`（单线程、升序串行折叠）⇒ 同一输入两次求解**逐位相同**。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/iter、linalg/sparse、linalg/precond、core/mem、core/status、core/handle、core/field
 *  导出:   XfIter_Solve
 *  不变量: 失败时解场 x 保持调用方原值；报告失败时只回填 status；报告的 fallback/fallbackReason 恒 0（本族不静默降级）
 *  线程:   入口不持有跨调用状态（可并发调用；同一 Arena 不可并发）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（PCG 真实实现；D-08 裁定 5~14、19）
 *      2026-10-20  rev2  **ILU 族在 PCG 路径上显式拒绝**（`XF_LINALG_PRECOND_APPLIC`，
 *                        负责人裁定：ILU 只消费存储半边 ⇒ M⁻¹ 非对称 ⇒ 共轭性不
 *                        成立）；报告清零块**不再清 `structSize`**、成功路径**不
 *                        再写 `structSize`**（它是调用方写的 ABI 版本门）
 *      2026-10-22  rev3  **ILU 族可用于 PCG**（1.5 的「ILU 可用于 PCG」缺口）：
 *                        ① **移除**本入口对 ILU0 / ILUK / ILUT 的**按族拒绝**
 *                           （该拒绝现由**层内接缝 `XfPrec_ApplyRaw`** 承担：经典
 *                           ILU 的算子非对称 ⇒ 接缝快失败 `XF_LINALG_PRECOND_APPLIC`
 *                           —— 同一码、同样明确失败 ⇒ **绝不静默降级**）；
 *                        ② ILU 族在**对称声明**的矩阵上走**对称一致**分解
 *                           （`Precond.cpp`）⇒ M⁻¹ 对称正定 ⇒ 共轭性前提成立；
 *                        ③ **数值一条未改**（无预条件路径、收敛判据、真残差
 *                           复核、breakdown 语义、报告口径原样）。
 *      2026-10-23  rev4  **Krylov 族接线 + 预条件器的 CG 适用性判定落到消费侧**
 *                        （负责人集成批 · D-10 裁定 209 ⑦ 的 G-1 / 裁定 210 ①）：
 *                        ① **kind 分派**：`XF_ITER_GMRES` / `XF_ITER_BICGSTAB`
 *                           ⇒ 转交层内接缝 `XfIter_SolveKrylov`（W34 落地）⇒
 *                           **公共面零变化**（`include/XF/` 目录一字未动 ⇒ ABI 快照
 *                           零变化）；`XF_ITER_CG_HYPER` 仍恒返
 *                           `XF_NOT_IMPLEMENTED`（**不静默退回别的算法**）；
 *                           ⚠ 分派**在对称性前提检查之前** ⇒ 非对称算子可达
 *                           （GMRES / BiCGSTAB 不要求 SPD）。
 *                        ② **经典模式 ILU 的拒绝点从「裸通道接缝」挪到本入口**
 *                           （PCG 消费侧）：接缝 `XfPrec_ApplyRaw` 是 PCG 与
 *                           GMRES / BiCGSTAB **共用**的通用通道 ⇒ 在那里拒绝
 *                           会误伤非对称族 ⇒ 改由本入口经
 *                           `XfPrec_CgCompatible` 判定（经典模式 ⇒ 0 ⇒ 快失败
 *                           `XF_LINALG_PRECOND_APPLIC`）⇒ **PCG 侧的可观测
 *                           行为逐条不变**（同一码、0 次迭代、x 逐位不变）；
 *                        ③ **数值一条未改**（PCG 的迭代内核、收敛判据、真残差
 *                           复核、breakdown 语义、报告口径原样）。
 *============================================================================*/
#include "XF/Linalg/Iter.h"

#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

/* ── 常量 ──────────────────────────────────────────────────────────────── */

/// 默认相对残差容差（与 `Sparse.h` 的 `XfSolverOpts.iterativeTol` 同源同值）。
constexpr double kDefaultTol = 1e-8;

/// 工作缓冲的向量数：解的工作副本 + 残差 + 预条件后残差 + 搜索方向 +
///   算子输出 + 暂存（预条件落盘与方向更新共用）。
constexpr int64_t kWorkVecNums = 6;

/// 阶数上界（列索引是 int32 ⇒ 阶数须能装进 int32；同时是 maxIterUsed 的
///   int32 口径上界）。
constexpr int64_t kMaxOrder = 2147483647;

/// `XfSolverKind` 的存储宽度须与 int32 一致（本文件按**原始字节**读它，
///   以免读越界枚举值触发 UB —— 与 `Solve.cpp` 同款做法）。
static_assert(sizeof(XfSolverKind) == sizeof(int32_t),
              "XfSolverKind 必须是 4 字节枚举（ABI 快照依赖该宽度）");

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
/// @param[in]  pre  预条件器句柄（NULL = 不预条件）。
/// @param[in]  r    输入残差。
/// @param[out] z    输出。
/// @param[in]  work 调用方暂存（长度 n）。
/// @param[in]  n    向量长度。
/// @return XF_OK；预条件器不可用时返回**本族失败矩阵内**的码
///         （族内码在此归一，见下方映射）。
XfStatus ApplyPrec(const XfPrecond* pre, const double* r, double* z, double* work,
                    int64_t n)
{
    if (pre == nullptr) {
        std::memcpy(z, r, static_cast<size_t>(n) * sizeof(double));
        return XF_OK;
    }
    XfStatus st = XfPrec_ApplyRaw(pre, r, z, work, n);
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
///   不是本次求解的数据（与 `XfMat_Solve` 的清零块同款口径，D-08 裁定 21）
///   ⇒ 失败后 `structSize` 仍保持调用方写入的值。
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

/// 失败出口：**只回填 status**（D-08 裁定 5），解场 x 不动。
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
    report->fallback = 0;   ///< 0.1.0 永不降级（D-08 裁定 10）
    report->fallbackReason = static_cast<int32_t>(XF_ITER_FALLBACK_NONE);
    report->residNorm = residNorm;
    /* ‖b‖ = 0 时相对残差**定义为 0**（不得 NaN —— `Iter.h` 头注已写明）*/
    report->residRelative = (bnorm > 0.0) ? (residNorm / bnorm) : 0.0;
    report->tolUsed = tolUsed;
    report->maxIterUsed = maxIterUsed;
    report->workspaceBytes = workBytes;
}

}  // namespace

extern "C" {

/**
 * @brief Krylov 族求解：解 A x = b（0.1.0：预条件共轭梯度）。[STABLE]
 *
 * **算法**（预条件共轭梯度，M 为正定预条件器）：
 * @verbatim
 *   r = b − A·x0 ;  z = M⁻¹r ;  p = z ;  ρ = rᵀz
 *   repeat k = 1 .. maxIterUsed
 *       q  = A·p
 *       α  = ρ / (pᵀq)              // pᵀq ≤ 0 ⇒ breakdown
 *       x += α·p ;  r −= α·q
 *       z  = M⁻¹r ;  ρ_new = rᵀz ;  β = ρ_new/ρ ;  p = z + β·p
 *   收敛判据：‖r‖₂/‖b‖₂ ≤ tolUsed（‖b‖₂ = 0 时改判 ‖r‖₂ ≤ tolUsed）
 * @endverbatim
 *
 * **两个 breakdown 事件**（都归 `XF_LINALG_NO_CONVERGE`，D-08 裁定 6）：
 * ① ρ ≤ 0：预条件后矩阵非正定（M 不是正定算子）；
 * ② pᵀq ≤ 0：算子在当前 Krylov 空间不正定（A 不是 SPD）。
 * 两者都是**数值事件**（不是输入错误）⇒ 不用 `XF_LINALG_SHAPE`（调用方改输入
 * 也改不了矩阵的正定性），也不用 `XF_LINALG_ILL_COND`（FATAL 会让调用方丢弃
 * 整个 Analysis）。
 *
 * **真残差复核**：递推残差 r 会随迭代漂移 ⇒ 每轮在递推残差达标时用
 * `b − A·x` 复核一次；复核不通过则**残差替换**（r ← 真残差）后继续迭代。
 * ⇒ 报告里的 `residNorm` / `residRelative` 永远是**真值**（后向误差）。
 *
 * @param[in]  arena   工作缓冲作用域（工作向量是 O(n) 级裸缓冲；配额不足 ⇒
 *                     `XF_OOM`）。
 * @param[in]  mat     矩阵句柄（**数值须已装配**；须声明为 `XF_MAT_SYMMETRIC`）。
 * @param[in]  rhs     右端场（实向量；长度须 == 阶数；**只读**）。
 * @param[out] x       解场（实向量；长度须 == 阶数；**整场写**）。
 * @param[in]  precond 预条件器（**显式参数**；NULL = 不预条件；**只接受内建
 *                     族**；USER 族 ⇒ v1 布局 `XF_NOT_IMPLEMENTED` / v2 布局
 *                     可用；**ILU 族（ILU0/ILUK/ILUT）在对称声明的矩阵上走
 *                     对称一致模式 ⇒ 可用**；在一般声明的矩阵上是经典 ILU
 *                     （算子非对称）⇒ **PCG 路径**返 `XF_LINALG_PRECOND_APPLIC`
 *                     （其 M⁻¹ 与 PCG 的共轭性前提不相容），而 **GMRES /
 *                     BiCGSTAB 路径可用**——二者不要求 M⁻¹ 对称）。
 * @param[in]  opts    迭代选项（`structSize` 须 == `sizeof(XfIterOpts)`；
 *                     **NULL = 全默认**）。
 * @param[out] report  迭代报告（**可空**；`structSize` 是**调用方写的 ABI
 *                     版本门**，本入口**只清数据字段、不改写它**）。
 * @return XF_OK（收敛）；参数非法 `XF_BAD_PARAM`；场未绑定 `XF_STALE_HANDLE`；
 *         长度/值型/非 SPD 前提 `XF_LINALG_SHAPE`；预条件器不适用
 *         `XF_LINALG_PRECOND_APPLIC`；未达容差（含 breakdown）
 *         `XF_LINALG_NO_CONVERGE`；配额不足 `XF_OOM`；出现非有限值
 *         `XF_OVERFLOW`；未实现的 Krylov 族（`XF_ITER_CG_HYPER`）与 v1 布局的
 *         USER 族预条件器 `XF_NOT_IMPLEMENTED`。
 * @note **失败时 x 保持调用方原值**（迭代在内部副本上进行）⇒ 调用方**必须**
 *       凭返回值判定成败，不能凭 x 的内容判定。
 */
XfStatus XfIter_Solve(XfArena* arena, XfMat mat, XfField rhs, XfField x,
                      const XfPrecond* precond,
                      const XfIterOpts* opts, XfIterReport* report)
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

    double tol = kDefaultTol;
    int32_t initPolicy = static_cast<int32_t>(XF_ITER_INIT_ZERO);
    int32_t maxIterReq = 0;
    if (opts != nullptr) {
        if (opts->structSize != static_cast<int32_t>(sizeof(XfIterOpts))) {
            return Fail(report, XF_BAD_PARAM);
        }
        /* ⚠ `kind` 按**原始字节**读：调用方可能传入枚举范围外的值（负路径要
         *   测的就是它），按枚举类型读越界值是 UB。 */
        int32_t kindRaw = 0;
        std::memcpy(&kindRaw, &opts->kind, sizeof(int32_t));
        if (kindRaw == static_cast<int32_t>(XF_ITER_PCG)) {
            /* 已实现：继续 */
        } else if (kindRaw == static_cast<int32_t>(XF_ITER_GMRES) ||
                   kindRaw == static_cast<int32_t>(XF_ITER_BICGSTAB)) {
            /* ✅ **已接线**（裁定 209 ⑦ 的 G-1 · W34 交付）：转交层内接缝
             *   `XfIter_SolveKrylov`（定义于 `Iter/IterKrylov.cpp` · 声明于
             *   `LinalgInternal.h`）。
             *   ⚠ **必须在此分派**（即在下面「对称性前提检查」**之前**）：
             *   GMRES / BiCGSTAB 面向**非对称**算子 ⇒ 不要求 SPD ⇒ 一般声明
             *   的矩阵**可达**（PCG 则在下面被 `XF_LINALG_SHAPE` 拒）。
             *   ⚠ 接缝**自带完整校验与报告口径**（参数 → 选项 → 句柄 → 形状；
             *   失败时只回填 status、x 逐位不变）⇒ 本入口不重复校验。*/
            return XfIter_SolveKrylov(arena, mat, rhs, x, precond, opts, report);
        } else if (kindRaw == static_cast<int32_t>(XF_ITER_CG_HYPER)) {
            /* 未实现的 Krylov 族：MILD，**绝不静默退回别的算法** */
            return Fail(report, XF_NOT_IMPLEMENTED);
        } else {
            return Fail(report, XF_BAD_PARAM);   // 直解族（非 Krylov）或越界值
        }
        if (!std::isfinite(opts->iterativeTol)) {
            return Fail(report, XF_BAD_PARAM);   // NaN / Inf
        }
        if (opts->iterativeTol > 0.0) {
            tol = opts->iterativeTol;
        }
        if (opts->initPolicy != static_cast<int32_t>(XF_ITER_INIT_ZERO) &&
            opts->initPolicy != static_cast<int32_t>(XF_ITER_INIT_PREV_SOLUTION)) {
            return Fail(report, XF_BAD_PARAM);
        }
        initPolicy = opts->initPolicy;
        maxIterReq = opts->iterativeMax;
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
    if (symmetry != static_cast<int32_t>(XF_MAT_SYMMETRIC)) {
        /* ⚠ **算法前提不满足**（PCG 要求 SPD）：对称性**只由调用方声明**，
         *   本层不推断、不抽样（抽样会让同一矩阵两次求解结论不同）⇒ 声明为
         *   一般/反对称/指示即拒绝。 */
        return Fail(report, XF_LINALG_SHAPE);
    }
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
    const double* const b = static_cast<const double*>(bRaw);
    double* const xOut = static_cast<double*>(xRaw);

    /* ── ⑤ 预条件器（显式参数；只接受内建族）── */
    int32_t preKind = static_cast<int32_t>(XF_PRECOND_NONE);
    if (precond != nullptr) {
        int32_t kindOfPre = static_cast<int32_t>(XF_PRECOND_NONE);
        int64_t preN = 0;
        st = XfPrec_Describe(precond, &kindOfPre, &preN);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        /* ⚠ **USER 族不再在此拒绝**（裁定 147 · ITER-VTABLE2 落地）：
         *   USER 族**登记了 v2 能力表**（`Linalg/PrecondRaw.h`）⇒ 裸通道接缝
         *   `XfPrec_ApplyRaw` 对它可用 ⇒ 迭代路径上 **v2 USER 族可预条件**；
         *   **v1 布局**的 USER 族由**接缝自身**返 `XF_NOT_IMPLEMENTED`（MILD）⇒
         *   **同一码、同样明确失败** ⇒ **绝不静默降级**（0.1.0 纪律不变）。
         *   ⇒ 故此处**不做**显式拒绝（否则会把 v2 也一起拒掉）。
         *
         * ⚠ **ILU 族不再在此按族拒绝**（ILU 可用于 PCG 的落地）：
         *   ILU 族在**对称声明**的矩阵上走**对称一致**分解（完整对称算子 +
         *   M = L·D·Lᵀ ⇒ M⁻¹ **对称正定**）⇒ **共轭性前提成立** ⇒ 可作 PCG
         *   的预条件器。经典 ILU（一般声明的矩阵 ⇒ M = L·U ⇒ M⁻¹ = U⁻¹L⁻¹
         *   **非对称**）由**本入口**（PCG 消费侧）判适用性并快失败
         *   （`XF_LINALG_PRECOND_APPLIC`：同一码、同样明确失败）⇒ **绝不静默
         *   降级**成无预条件（0.1.0 纪律不变）⇒ 诊断不被误导。
         *   ⚠ **为什么判在这里、而不是裸通道接缝里**（裁定 210 ①）：接缝
         *   `XfPrec_ApplyRaw` 是 **PCG 与 GMRES / BiCGSTAB 共用**的通用施加
         *   通道 ⇒ 在那里拒绝会**误伤非对称族**（它们要的正是经典 ILU）⇒
         *   **数据**（模式）在 Precond 层、**策略**（准不准进 CG 内层）在本
         *   消费侧 ⇒ 经 `XfPrec_CgCompatible` 取数据、在本处作判定。 */
        if (preN != n) {
            return Fail(report, XF_LINALG_PRECOND_APPLIC);   // 形状不符
        }
        int32_t cgCompatible = 1;
        st = XfPrec_CgCompatible(precond, &cgCompatible);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (cgCompatible == 0) {
            return Fail(report, XF_LINALG_PRECOND_APPLIC);   // 经典模式 ILU ⇒ CG 不适用
        }
        preKind = kindOfPre;
    }

    /* ── ⑥ 工作缓冲（工作向量是裸缓冲 ⇒ 必须有 arena；配额不足 ⇒ XF_OOM）── */
    const int64_t workBytes = kWorkVecNums * n * static_cast<int64_t>(sizeof(double));
    void* rawWork = nullptr;
    st = XfArena_Calloc(arena, static_cast<size_t>(workBytes), &rawWork);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    double* const w = static_cast<double*>(rawWork);
    const size_t sn = static_cast<size_t>(n);
    double* const xw = w;              // 解的工作副本（成功才写回 x）
    double* const r = w + sn;          // 残差
    double* const z = w + 2 * sn;      // 预条件后残差 M⁻¹r
    double* const p = w + 3 * sn;      // 搜索方向
    double* const q = w + 4 * sn;      // 算子输出 A·p（兼作真残差暂存）
    double* const s = w + 5 * sn;      // 暂存（预条件落盘 / 方向更新）

    /* ── ⑦ 初值（零初值**不读** x 的入口内容；上一增量解读之）── */
    if (initPolicy == static_cast<int32_t>(XF_ITER_INIT_PREV_SOLUTION)) {
        std::memcpy(xw, xOut, sn * sizeof(double));
    } else {
        for (size_t i = 0; i < sn; ++i) {
            xw[i] = 0.0;
        }
    }

    /* ── ⑧ 右端范数与初始残差 r = b − A·x0 ── */
    double bnorm = 0.0;
    st = Norm2(b, n, &bnorm);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (!std::isfinite(bnorm)) {
        return Fail(report, XF_OVERFLOW);
    }
    st = XfCsr_SpMVRawSym(rowPtr, colIdx, a, n, 1, xw, q, 1.0, 0.0);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    std::memcpy(r, b, sn * sizeof(double));
    XfVec_AxpyRaw(-1.0, r, q, n);
    double residNorm = 0.0;
    st = Norm2(r, n, &residNorm);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (!std::isfinite(residNorm)) {
        return Fail(report, XF_OVERFLOW);
    }

    /* 迭代上限：请求值 <= 0 ⇒ 默认 = 阶数 n（Krylov 维数为 n；头注已写明
     * "浮点下 n 步可能仍达不到容差" ⇒ 达上限未收敛是合法数值结果）*/
    const int32_t maxIterUsed =
        (maxIterReq > 0) ? maxIterReq : static_cast<int32_t>(n);

    /* ── ⑨ 初始判据（初值已满足 ⇒ 0 次迭代即收敛）── */
    if (ResidOk(residNorm, bnorm, tol)) {
        std::memcpy(xOut, xw, sn * sizeof(double));
        FillReport(report, 0, preKind, residNorm, bnorm, tol, maxIterUsed, workBytes);
        return XF_OK;
    }

    /* ── ⑩ z = M⁻¹r；ρ = rᵀz ── */
    st = ApplyPrec(precond, r, z, s, n);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    double rho = 0.0;
    st = XfVec_DotRaw(r, z, n, &rho);
    if (st != XF_OK) {
        return Fail(report, st);
    }
    if (!std::isfinite(rho)) {
        return Fail(report, XF_OVERFLOW);
    }
    if (rho <= 0.0) {
        return Fail(report, XF_LINALG_NO_CONVERGE);   // breakdown：预条件后矩阵非正定
    }
    std::memcpy(p, z, sn * sizeof(double));
    double rhoOld = rho;

    /* ── ⑪ 主迭代 ── */
    int32_t iter = 0;
    for (iter = 1; iter <= maxIterUsed; ++iter) {
        /* q = A·p */
        st = XfCsr_SpMVRawSym(rowPtr, colIdx, a, n, 1, p, q, 1.0, 0.0);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!AllFinite(q, n)) {
            return Fail(report, XF_OVERFLOW);
        }
        double pq = 0.0;
        st = XfVec_DotRaw(p, q, n, &pq);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(pq)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (pq <= 0.0) {
            return Fail(report, XF_LINALG_NO_CONVERGE);  // breakdown：算子不正定
        }
        const double alpha = rhoOld / pq;
        if (!std::isfinite(alpha)) {
            return Fail(report, XF_OVERFLOW);
        }
        /* x += α·p ;  r −= α·q */
        XfVec_AxpyRaw(alpha, xw, p, n);
        XfVec_AxpyRaw(-alpha, r, q, n);
        double rn = 0.0;
        st = Norm2(r, n, &rn);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(rn)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (ResidOk(rn, bnorm, tol)) {
            /* 复核**真残差** b − A·x（递推残差会漂移）*/
            st = XfCsr_SpMVRawSym(rowPtr, colIdx, a, n, 1, xw, q, 1.0, 0.0);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            std::memcpy(r, b, sn * sizeof(double));
            XfVec_AxpyRaw(-1.0, r, q, n);
            double rt = 0.0;
            st = Norm2(r, n, &rt);
            if (st != XF_OK) {
                return Fail(report, st);
            }
            if (!std::isfinite(rt)) {
                return Fail(report, XF_OVERFLOW);
            }
            if (ResidOk(rt, bnorm, tol)) {
                std::memcpy(xOut, xw, sn * sizeof(double));
                FillReport(report, iter, preKind, rt, bnorm, tol, maxIterUsed,
                           workBytes);
                return XF_OK;
            }
            /* 残差替换：r ← 真残差（继续迭代）*/
            residNorm = rt;
        }

        /* z = M⁻¹r ; ρ_new = rᵀz ; β = ρ_new/ρ ; p = z + β·p */
        st = ApplyPrec(precond, r, z, s, n);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        double rhoNew = 0.0;
        st = XfVec_DotRaw(r, z, n, &rhoNew);
        if (st != XF_OK) {
            return Fail(report, st);
        }
        if (!std::isfinite(rhoNew)) {
            return Fail(report, XF_OVERFLOW);
        }
        if (rhoNew <= 0.0) {
            return Fail(report, XF_LINALG_NO_CONVERGE);   // breakdown
        }
        const double beta = rhoNew / rhoOld;
        if (!std::isfinite(beta)) {
            return Fail(report, XF_OVERFLOW);
        }
        std::memcpy(s, p, sn * sizeof(double));   // p_old 暂存
        std::memcpy(p, z, sn * sizeof(double));
        XfVec_AxpyRaw(beta, p, s, n);
        rhoOld = rhoNew;
    }

    /* ── ⑫ 达到上限仍未收敛：合法的数值结果（不是内核错误）── */
    return Fail(report, XF_LINALG_NO_CONVERGE);
}

}  // extern "C"
