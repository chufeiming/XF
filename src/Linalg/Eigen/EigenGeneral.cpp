/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   EigenGeneral.cpp
 *  模块:   linalg（L2） / eigen（对称广义特征对求解）
 *  职责:   对称广义特征对求解（A x = λ B x；B **只支持 SPD**）：B 的正定闸门、
 *          置换透明的 Cholesky 归约、稠密对称特征分解、广义残差与条件数下界报告
 *          （`docs/DEFECTS/D-10-dense-rulings.md` 裁定 82 / 117 / 120 / 126）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本 TU 承担冻结头 `include/XF/Linalg/EigenGeneral.h` 的全部 5 个入口**
 *      ⇒ 公共面零变化 ⇒ ABI 快照零变化（层内依赖走私有头 `LinalgInternal.h`）。
 *
 *      **归约必须用「置换透明」的层内接缝**（裁定 120 采信①）：`XfCsr_LdltApplyRaw`
 *      在**原序**上施加 `Op⁻¹`（op=0）/ `Op⁻ᵀ`（op=1），且**折入 `D^{1/2}`**
 *      ⇒ 调用方拿不到裸 `L` ⇒「LDLᵀ 的 `L` 直接当 Cholesky 用 ⇒ 对应束
 *      (A, B²) ⇒ **谱错**」这个陷阱**在结构上写不出来**。
 *      归约按 `docs/DEFECTS/evidence/eigen_general_seam.md` §1.7 的落地序列
 *      **逐字**执行：`u_j ← Op⁻ᵀ·e_j`；`D₁[:,j] ← A·u_j`；`Cᵀ[:,j] ← D₁ᵀ·u_j`
 *      ⇒ `C = Op⁻¹·A·Op⁻ᵀ`（对称）⇒ 与束 `(A,B)` **同谱**；回代 `x ← Op⁻ᵀ·z`。
 *
 *      **失败语义单一**：B 非 SPD（主元非全正）或病态（`cond₁(B)` 的**估计值**
 *      > 1e6）⇒ 一律 `XF_LINALG_ILL_COND`（FATAL）⇒ **不得**用
 *      `XF_LINALG_SINGULAR`（那是线性求解的主元语义，用在此处会误导处置）
 *      ⇒ B 分解途中的零/近零主元**一律翻译**为 `XF_LINALG_ILL_COND`。
 *
 *      ⚠ **病态闸门是下界闸门**：`ĉ = ‖B‖₁·max_{x∈T}‖B⁻¹x‖₁/‖x‖₁` 是
 *      `cond₁(B)` 的**下界** ⇒ **可能漏拒**真正病态的 B ⇒ **精度保证归
 *      「逐对广义相对残差 ≤ `opts.tol`」**（闸门只是廉价的前置拒绝）⇒ 本文件
 *      **不**承诺「`cond₁(B)` 已验证 ≤ 1e6」，只承诺「**估计值** > 1e6 ⇒ 拒绝」。
 *
 *      **确定性**：无 RNG；所有求和按下标**升序串行**折叠；稠密 Jacobi 的扫描序
 *      与谱序排序的平局规则固定 ⇒ 同一输入两次调用**逐位相同**。
 *
 *      ⚠ **本头不依赖 `Eigen.h`**（冻结头明写「两头承诺各自独立」）⇒ 标准问题
 *      段由本文件自带的**稠密对称特征分解**（循环 Jacobi）承担，不调用
 *      `XfEigen_*`。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/sparse、linalg/oper、core/mem、core/diag、math/value
 *  导出:   XfEigenGeneral_Create、XfEigenGeneral_Solve、XfEigenGeneral_AskModes、
 *          XfEigenGeneral_AskVectors、XfEigenGeneral_AskReport
 *  不变量: 同一 (A, B, opts) 的广义特征对**逐位相同**且与线程数无关；每个返回
 *          特征对的广义相对残差 ≤ `opts.tol`；`normalize == 1` 时 xᵀBx = 1
 *  线程:   XfEigenGeneral 句柄 ctx-confined（内部持归约矩阵与特征向量）；
 *          Ask* 为只读视图，可在求解完成后并发读取
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（EIGEN-GENERAL-IMPL 批次；依据 D-10 裁定 117 /
 *                       120 / 126 与冻结头 `include/XF/Linalg/EigenGeneral.h` rev1）
 *============================================================================*/
#include "XF/Linalg/EigenGeneral.h"

#include "XF/Core/Diag.h"     // XF_PROPAGATE
#include "XF/Core/Mem.h"      // XfArena_Calloc / XfArena_Alloc
#include "XF/Linalg/Oper.h"   // XfMat_CheckSymmetry

#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {

// ── 常量 ────────────────────────────────────────────────────────────────────
constexpr double  kDefaultTol    = 1.0e-10;  ///< 默认广义相对残差容差（冻结头口径）
constexpr double  kCond1Gate     = 1.0e6;    ///< 病态闸门（裁定 117 定案；来源 = 理论界）
constexpr double  kSymTol        = 1.0e-12;  ///< 对称性显式校验的相对容差
constexpr int32_t kJacobiSweep   = 100;      ///< 稠密 Jacobi 的扫描上限
constexpr double  kJacobiEps     = 1.0e-14;  ///< Jacobi 收敛判据（相对）
constexpr double  kOrthoTol      = 1.0e-8;   ///< 特征基正交性判据（→ XF_LINALG_EIGEN_BASIS）
constexpr double  kTiny          = 1.0e-300; ///< 分母地板

// ── 求解器私有布局（**不透明**：只经 XfEigenGeneral_* 访问）──────────────────
// ⚠ 名字不叫 `XfEigenGeneral`：公共头已声明 `struct XfEigenGeneral`（不完整类型），
//   同名定义会与之冲突（与 `Eigen.cpp` 的 `XfEigenState` 同款做法）。
struct XfEigenGeneralState {
    XfArena*            arena{nullptr};  ///< 所属 Arena（求解器随它整体释放）
    XfEigenGeneralOpts  opts{};          ///< 选项副本（建求解器时读一次）
    int64_t             n{0};            ///< 矩阵阶数（求解后有效）
    int32_t             count{0};        ///< 已产出的（**已收敛**）特征对数
    bool                solved{false};   ///< 是否已求解（Ask* 的前置条件）
    XfEigenGeneralMode* modes{nullptr};  ///< count 个广义特征对
    double*             vecs{nullptr};   ///< n×count 特征向量（列主序，列距 = n = rows）
    int64_t             rows{0};         ///< 特征向量矩阵的行数（= n）
    XfEigenGeneralReport report{};       ///< 求解报告（每次 Solve 后覆盖）

    // ── 稠密工作区（按阶数缓存 ⇒ 同一问题重复求解不重复分配）──────────────
    int64_t wsN{0};       ///< 工作区的阶数（0 = 未分配）
    double*  wsU{nullptr};   ///< n×n：U（列 j = `Op⁻ᵀ·e_j`）
    double*  wsD1{nullptr};  ///< n×n：D₁（列 j = `A·u_j`）
    double*  wsC{nullptr};   ///< n×n：归约矩阵 C（**Jacobi 就地分解**）
    double*  wsV{nullptr};   ///< n×n：Jacobi 特征向量（**列**为特征向量）
    double*  wsD{nullptr};   ///< n：Jacobi 特征值
    double*  wsZ{nullptr};   ///< n：通用暂存（Jacobi 累加器 / 排序临时列）
    double*  wsBuf{nullptr}; ///< 8n：向量缓冲（e / u / work / ax / bx / zvec / colSum）
    int32_t  modeCap{0};     ///< modes 的容量（特征对数）
    int64_t  vecCap{0};      ///< vecs 的容量（**double 个数** = 容量对数 × 阶数）
};

/// 把**子步骤**的状态码翻译成本头失败矩阵里的码（冻结头的码集合是**封闭**的）
///
/// ⚠ **为什么要有这一层**：冻结头的失败矩阵块**不列** `XF_LINALG_SINGULAR`、
/// `XF_OVERFLOW`、`XF_INVALID_DATA`、`XF_LINALG_FILL_EXCEED` ⇒ 这些码由层内
/// 子步骤产生，**不得**原样泄到公共面 ⇒ 一律在此翻译。
static XfStatus MapToContract(XfStatus st)
{
    switch (st) {
        case XF_OK:
            return XF_OK;
        case XF_BAD_PARAM:
            return XF_BAD_PARAM;
        case XF_STALE_HANDLE:
            return XF_STALE_HANDLE;
        case XF_OOM:
            return XF_OOM;
        case XF_LINALG_SHAPE:
            return XF_LINALG_SHAPE;
        case XF_LINALG_ILL_COND:
            return XF_LINALG_ILL_COND;
        case XF_LINALG_SINGULAR:
            // 零/近零主元 ⇒ B 的正定前提不成立 ⇒ 裁定 117：翻译为 ILL_COND
            //（**不得**用 SINGULAR：那是线性求解的主元语义，会误导处置）。
            return XF_LINALG_ILL_COND;
        case XF_OVERFLOW:
            // 非有限值 ⇒ B 的数值不可信 ⇒ 解已不可信 ⇒ 与 ILL_COND 同处置。
            return XF_LINALG_ILL_COND;
        case XF_INVALID_DATA:
            // 结构与模式不符（内部一致性失败）⇒ 矩阵不可信。
            return XF_LINALG_ILL_COND;
        case XF_LINALG_FILL_EXCEED:
            // 填充预算耗尽 ⇒ 资源耗尽 ⇒ 公共面矩阵块里只有 XF_OOM 表达这一类。
            return XF_OOM;
        default:
            // 兜底：陌生码**不得**泄到公共面（公共面的码集合是冻结的）。
            return XF_LINALG_ILL_COND;
    }
}

// ── 基础数值原语（求和顺序固定 ⇒ 逐位可复现）───────────────────────────────

/// 2-范数（升序累加）
double Norm2(const double* v, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

/// 1-范数（升序累加）
double Norm1(const double* v, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += std::fabs(v[i]);
    }
    return s;
}

/// 点积（升序累加）
double DotUp(const double* a, const double* b, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += a[i] * b[i];
    }
    return s;
}

/// 稠密对称特征分解（**循环 Jacobi · 消去法**）
///
/// @param[in,out] a   n×n 行主序对称阵（**就地**分解；结束后对角为特征值）。
/// @param[out]    d   特征值（长度 n；升序与否由调用方决定）。
/// @param[out]    v   n×n 行主序特征向量（**列**为特征向量：第 i 列对应 `d[i]`）。
/// @param[in]     z   长度 n 的暂存（调用方提供）。
/// @param[in]     maxSweep 扫描上限。
/// @return true = 在上限内收敛。
///
/// ⚠ **为什么是 Jacobi 而不是 Householder+QL**：对称矩阵上循环 Jacobi 的**相对
///   精度**最好（小特征值不被大特征值淹没），且实现短、可逐条核对；代价是常数
///   因子更大（O(n³)·扫描数）——本路径的稠密归约本身已是 O(n³) ⇒ 同量级。
/// ⚠ **旋转的写法**（教科书形式，两个三角形同步写 ⇒ 阵**恒严格对称**）：
///   `θ = (a_qq − a_pp)/(2·a_pq)`；`t = sign(θ)/(|θ|+√(θ²+1))`；`c = 1/√(1+t²)`；
///   `s = t·c`；`A ← Jᵀ·A·J`（`J` 的 (p,q) 块 = `[[c, s], [−s, c]]`）；`V ← V·J`。
/// ⚠ **确定性**：扫描序固定为 `p` 升序、`q` 升序；无 RNG；无并行归约。
bool JacobiEigen(double* a, int64_t n, double* d, double* v, double* z, int32_t maxSweep)
{
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            v[static_cast<size_t>(i * n + j)] = (i == j) ? 1.0 : 0.0;
        }
    }
    if (n <= 1) {
        d[0] = a[0];
        return true;
    }
    const double nn = static_cast<double>(n);
    for (int32_t sweep = 1; sweep <= maxSweep; ++sweep) {
        // 非对角元的绝对值和（升序累加）
        double sm = 0.0;
        for (int64_t p = 0; p < n - 1; ++p) {
            for (int64_t q = p + 1; q < n; ++q) {
                sm += std::fabs(a[static_cast<size_t>(p * n + q)]);
            }
        }
        if (sm == 0.0) {
            break;
        }
        // 前 3 轮用阈值跳过可忽略的小元素（加速）；之后逐个消。
        const double tresh = (sweep < 4) ? (0.2 * sm / (nn * nn)) : 0.0;
        for (int64_t p = 0; p < n - 1; ++p) {
            for (int64_t q = p + 1; q < n; ++q) {
                const double apq = a[static_cast<size_t>(p * n + q)];
                if (!(std::fabs(apq) > tresh)) {
                    continue;
                }
                const double app = a[static_cast<size_t>(p * n + p)];
                const double aqq = a[static_cast<size_t>(q * n + q)];
                const double theta = 0.5 * (aqq - app) / apq;
                double t = 1.0 / (std::fabs(theta) + std::sqrt(1.0 + theta * theta));
                if (theta < 0.0) {
                    t = -t;
                }
                const double c = 1.0 / std::sqrt(1.0 + t * t);
                const double s = t * c;
                // A ← Jᵀ·A·J（两个三角形同步写 ⇒ 恒严格对称）
                for (int64_t k = 0; k < n; ++k) {
                    if (k == p || k == q) {
                        continue;
                    }
                    const double akp = a[static_cast<size_t>(k * n + p)];
                    const double akq = a[static_cast<size_t>(k * n + q)];
                    const double nkp = c * akp - s * akq;
                    const double nkq = s * akp + c * akq;
                    a[static_cast<size_t>(k * n + p)] = nkp;
                    a[static_cast<size_t>(k * n + q)] = nkq;
                    a[static_cast<size_t>(p * n + k)] = nkp;
                    a[static_cast<size_t>(q * n + k)] = nkq;
                }
                const double cs = c * s;
                a[static_cast<size_t>(p * n + p)] = c * c * app - 2.0 * cs * apq + s * s * aqq;
                a[static_cast<size_t>(q * n + q)] = s * s * app + 2.0 * cs * apq + c * c * aqq;
                a[static_cast<size_t>(p * n + q)] = 0.0;
                a[static_cast<size_t>(q * n + p)] = 0.0;
                // V ← V·J
                for (int64_t k = 0; k < n; ++k) {
                    const double vkp = v[static_cast<size_t>(k * n + p)];
                    const double vkq = v[static_cast<size_t>(k * n + q)];
                    v[static_cast<size_t>(k * n + p)] = c * vkp - s * vkq;
                    v[static_cast<size_t>(k * n + q)] = s * vkp + c * vkq;
                }
            }
        }
        // 相对收敛判据：非对角 Frobenius 范数 ≤ kJacobiEps · 全阵 Frobenius 范数
        double off = 0.0;
        double fro = 0.0;
        for (int64_t p = 0; p < n; ++p) {
            for (int64_t q = p; q < n; ++q) {
                const double av = a[static_cast<size_t>(p * n + q)];
                const double vv = av * av;
                fro += vv;
                if (q > p) {
                    off += vv;
                }
            }
        }
        if (off <= kJacobiEps * kJacobiEps * fro) {
            break;
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        d[i] = a[static_cast<size_t>(i * n + i)];
        z[i] = 0.0;
    }
    // 终判：非对角部分必须已降到相对精度内（否则报「标准问题段未达容差」）。
    double off = 0.0;
    double fro = 0.0;
    for (int64_t p = 0; p < n; ++p) {
        for (int64_t q = p; q < n; ++q) {
            const double av = a[static_cast<size_t>(p * n + q)];
            const double vv = av * av;
            fro += vv;
            if (q > p) {
                off += vv;
            }
        }
    }
    return off <= kJacobiEps * kJacobiEps * fro;
}

/// 特征基的正交性检查（`XF_LINALG_EIGEN_BASIS` 的判据）
bool OrthonormalBasis(const double* v, int64_t n)
{
    for (int64_t p = 0; p < n; ++p) {
        for (int64_t q = p; q < n; ++q) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                s += v[static_cast<size_t>(k * n + p)] * v[static_cast<size_t>(k * n + q)];
            }
            const double expect = (p == q) ? 1.0 : 0.0;
            if (std::fabs(s - expect) > kOrthoTol) {
                return false;
            }
        }
    }
    return true;
}

/// 谱序升序排序（**确定性**：按值升序；**稳定**插入排序 ⇒ 值相等时保持原序）
void SortSpectrum(double* d, double* v, int64_t n, double* colTmp)
{
    for (int64_t i = 1; i < n; ++i) {
        const double key = d[i];
        for (int64_t k = 0; k < n; ++k) {
            colTmp[k] = v[static_cast<size_t>(k * n + i)];
        }
        int64_t j = i - 1;
        while (j >= 0 && d[j] > key) {
            d[j + 1] = d[j];
            for (int64_t k = 0; k < n; ++k) {
                v[static_cast<size_t>(k * n + j + 1)] = v[static_cast<size_t>(k * n + j)];
            }
            --j;
        }
        d[j + 1] = key;
        for (int64_t k = 0; k < n; ++k) {
            v[static_cast<size_t>(k * n + j + 1)] = colTmp[k];
        }
    }
}

/// 施加算子（`op=0` ⇒ `Op⁻¹`；`op=1` ⇒ `Op⁻ᵀ`），**原序**
///
/// ⚠ **唯一合法通道**：层内接缝 `XfCsr_LdltApplyRaw`（置换透明 + 折入 `D^{1/2}`）
///   ⇒ 公共面不暴露因子 ⇒ 本文件**绝不**自己取裸 `L`。
/// ⚠ **别名约束**：接缝要求 `work` 不得与 `x` / `y` 别名 ⇒ 调用方必须给三个
///   互不重叠的缓冲。
XfStatus ApplyOperator(XfMat b, int32_t op, const double* x, double* y, double* work,
                        int64_t n)
{
    return XfCsr_LdltApplyRaw(b, op, x, y, work, n);
}

/// 对称补全的 SpMV（`y ← A·x`；A 声明为对称 ⇒ 展开存储的那一半）
XfStatus SpMV(const int64_t* rowPtr, const int32_t* colIdx, const double* val, int64_t n,
              const double* x, double* y)
{
    return XfCsr_SpMVRawSym(rowPtr, colIdx, val, n, 1, x, y, 1.0, 0.0);
}

/// `B⁻¹·x`（**先 op=0 再 op=1** ⇒ `Op⁻ᵀ·Op⁻¹` ⇒ `B⁻¹`；裁定 120 裁定③）
///
/// ⚠ 四个缓冲（`x` / `mid` / `work` / `out`）**必须互不重叠**（接缝的别名约束）。
XfStatus ApplyInverse(XfMat b, const double* x, double* mid, double* work, double* out,
                      int64_t n)
{
    XF_PROPAGATE(ApplyOperator(b, 0, x, mid, work, n));   // mid = Op⁻¹·x
    XF_PROPAGATE(ApplyOperator(b, 1, mid, out, work, n));  // out = Op⁻ᵀ·mid
    return XF_OK;
}

/// `cond₁(B)` 的**下界估计**（裁定 120 裁定③的口径）
///
/// `ĉ = ‖B‖₁ · max_{x∈T} ‖B⁻¹x‖₁ / ‖x‖₁`
/// · `B⁻¹x` = **先 op=0 再 op=1**（两步三角解）。
/// · `T` = 固定试验向量集：`e₁` · **全 1 向量** · **±1 交替向量** · 以及
///   **1~2 轮幂迭代精修**后的向量（`x ← B⁻¹x` 后按 `‖·‖₁` 归一化再评一次）。
/// · `‖B‖₁` **必须对称补全**（XF 的对称存储只存下三角 ⇒ 不补全则闸门被放宽）。
///
/// ⚠ **诚实边界**：该估计是 `cond₁(B)` 的**下界** ⇒ **可能漏拒**真正病态的 B
///   ⇒ 精度保证归「逐对广义相对残差 ≤ `opts.tol`」⇒ **不得**写成「cond₁ 已验证」。
XfStatus EstimateCond1(XfMat b, int64_t n, const int64_t* rowPtr, const int32_t* colIdx,
                        const double* val, double* colSum, double* seed, double* mid,
                        double* work, double* inv, double* condOut)
{
    // ── ‖B‖₁（对称补全的最大列和）──────────────────────────────────────
    for (int64_t c = 0; c < n; ++c) {
        colSum[c] = 0.0;
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b0 = rowPtr[i];
        const int64_t b1 = rowPtr[i + 1];
        for (int64_t t = b0; t < b1; ++t) {
            const int64_t j = colIdx[t];
            const double av = std::fabs(val[t]);
            // 存储项 (i,j)：对称补全后同时出现在列 j 与行 i（对角只算一次）。
            colSum[j] += av;
            if (i != j) {
                colSum[i] += av;
            }
        }
    }
    double bnorm = 0.0;
    for (int64_t c = 0; c < n; ++c) {
        if (colSum[c] > bnorm) {
            bnorm = colSum[c];
        }
    }
    if (!(bnorm > 0.0) || !std::isfinite(bnorm)) {
        return XF_LINALG_ILL_COND;   // B 的数值不可信（零矩阵 / 非有限）
    }

    // ── 试验向量集 T ────────────────────────────────────────────────────
    double best = 0.0;
    for (int32_t kind = 0; kind < 3; ++kind) {
        for (int64_t i = 0; i < n; ++i) {
            if (kind == 0) {
                seed[i] = (i == 0) ? 1.0 : 0.0;              // e₁
            } else if (kind == 1) {
                seed[i] = 1.0;                              // 全 1 向量
            } else {
                seed[i] = ((i % 2) == 0) ? 1.0 : -1.0;      // ±1 交替向量
            }
        }
        const double nx = Norm1(seed, n);
        if (!(nx > 0.0)) {
            continue;
        }
        // 首评：‖B⁻¹x‖₁/‖x‖₁
        XF_PROPAGATE(ApplyInverse(b, seed, mid, work, inv, n));
        const double ratio = Norm1(inv, n) / nx;
        if (ratio > best) {
            best = ratio;
        }
        // 幂迭代精修：1~2 轮（`x ← B⁻¹x` 后按 ‖·‖₁ 归一化再评一次）
        for (int32_t it = 0; it < 2; ++it) {
            const double ninv = Norm1(inv, n);
            if (!(ninv > 0.0) || !std::isfinite(ninv)) {
                break;
            }
            for (int64_t i = 0; i < n; ++i) {
                seed[i] = inv[i] / ninv;      // 按 ‖·‖₁ 归一化
            }
            XF_PROPAGATE(ApplyInverse(b, seed, mid, work, inv, n));
            const double nseed = Norm1(seed, n);
            if (!(nseed > 0.0)) {
                break;
            }
            const double r2 = Norm1(inv, n) / nseed;
            if (r2 > best) {
                best = r2;
            }
        }
    }
    if (!(best > 0.0) || !std::isfinite(best)) {
        return XF_LINALG_ILL_COND;
    }
    *condOut = bnorm * best;
    return XF_OK;
}

/// 稠密工作区（按阶数缓存 ⇒ 同一问题重复求解不重复分配）
XfStatus EnsureWorkspace(XfEigenGeneralState* self, int64_t n)
{
    if (self->wsN == n && self->wsU != nullptr) {
        return XF_OK;
    }
    const size_t nn = static_cast<size_t>(n);
    const size_t n2 = nn * nn;
    void* p = nullptr;
    XfStatus st = XfArena_Alloc(self->arena, n2 * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsU = static_cast<double*>(p);
    st = XfArena_Alloc(self->arena, n2 * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsD1 = static_cast<double*>(p);
    st = XfArena_Alloc(self->arena, n2 * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsC = static_cast<double*>(p);
    st = XfArena_Alloc(self->arena, n2 * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsV = static_cast<double*>(p);
    st = XfArena_Alloc(self->arena, nn * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsD = static_cast<double*>(p);
    st = XfArena_Alloc(self->arena, nn * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsZ = static_cast<double*>(p);
    st = XfArena_Alloc(self->arena, 8u * nn * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    self->wsBuf = static_cast<double*>(p);
    self->wsN = n;
    return XF_OK;
}

/// 归约：`C = Op⁻¹·A·Op⁻ᵀ`（§1.7 的落地序列**逐字**执行）
///
/// ① `u_j ← Op⁻ᵀ·e_j`（n 次 op=1）⇒ U 的第 j 列；
/// ② `D₁[:,j] ← A·u_j`（n 次对称补全 SpMV）⇒ D₁ 的第 j 列；
/// ③ `Cᵀ[:,j] ← D₁ᵀ·u_j` ⇒ `C = Uᵀ·D₁ = Op⁻¹·A·Op⁻ᵀ`（对称）。
///
/// ⚠ **对称化**：③ 的两个三角形由不同的求和次序得到 ⇒ 逐元素相差 ~1 ulp ⇒
///   显式取均值（`C ← (C + Cᵀ)/2`）⇒ 后续的 Jacobi 拿到**严格对称**的阵。
XfStatus BuildReduction(XfEigenGeneralState* self, XfMat b, int64_t n,
                        const int64_t* aRowPtr, const int32_t* aCol, const double* aVal)
{
    double* const u = self->wsBuf + n;        // n：u_j
    double* const e = self->wsBuf;            // n：单位向量
    double* const work = self->wsBuf + 2 * n; // n：接缝暂存
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            e[i] = 0.0;
        }
        e[j] = 1.0;
        XF_PROPAGATE(ApplyOperator(b, 1, e, u, work, n));    // u = Op⁻ᵀ·e_j
        for (int64_t i = 0; i < n; ++i) {
            self->wsU[static_cast<size_t>(i * n + j)] = u[i];
        }
    }
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            u[i] = self->wsU[static_cast<size_t>(i * n + j)];
        }
        XF_PROPAGATE(SpMV(aRowPtr, aCol, aVal, n, u, work));  // work = A·u_j
        for (int64_t i = 0; i < n; ++i) {
            self->wsD1[static_cast<size_t>(i * n + j)] = work[i];
        }
    }
    // C = Uᵀ·D₁（升序累加 ⇒ 逐位可复现）
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t k = 0; k < n; ++k) {
                s += self->wsU[static_cast<size_t>(k * n + i)] *
                     self->wsD1[static_cast<size_t>(k * n + j)];
            }
            self->wsC[static_cast<size_t>(i * n + j)] = s;
        }
    }
    // 对称化（两个三角形逐元素取均值）
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = i + 1; j < n; ++j) {
            const double m = 0.5 * (self->wsC[static_cast<size_t>(i * n + j)] +
                                    self->wsC[static_cast<size_t>(j * n + i)]);
            self->wsC[static_cast<size_t>(i * n + j)] = m;
            self->wsC[static_cast<size_t>(j * n + i)] = m;
        }
    }
    return XF_OK;
}

}  // namespace

extern "C" {

/// 创建广义特征求解器（**随 Arena 整体释放**）
XfStatus XfEigenGeneral_Create(XfArena* arena, const XfEigenGeneralOpts* opts,
                                XfEigenGeneral** eigen)
{
    if (arena == nullptr || opts == nullptr || eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfEigenGeneralOpts))) {
        return XF_BAD_PARAM;
    }
    if (opts->howMany <= 0) {
        return XF_BAD_PARAM;
    }
    // `normalize` 是 0/1 的枚举式字段 ⇒ 越界即**参数本身非法**
    // （`Core/Status.h` 的 XF_BAD_PARAM 登记语义明确含「非法枚举」）。
    if (opts->normalize != 0 && opts->normalize != 1) {
        return XF_BAD_PARAM;
    }
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, sizeof(XfEigenGeneralState), &p);
    if (st != XF_OK) {
        return st;   // XF_OOM
    }
    XfEigenGeneralState* self = static_cast<XfEigenGeneralState*>(p);
    self->arena = arena;
    self->opts = *opts;
    // 容差：非正或非有限 ⇒ 取默认值（与 `Eigen.cpp` 的 `tol` 口径同款）。
    if (!(self->opts.tol > 0.0) || !std::isfinite(self->opts.tol)) {
        self->opts.tol = kDefaultTol;
    }
    // ⚠ **契约形态**：公共头里 `XfEigenGeneral` 是**不完整类型** ⇒ 调用方无法
    //   声明该类型的对象 ⇒ 出参只能是**指针槽**（与 `Eigen.cpp` 同款做法）。
    //   **失败路径不碰该槽** ⇒ 调用方能区分「没建成」与「建成了」。
    void** slot = reinterpret_cast<void**>(eigen);
    *slot = static_cast<void*>(self);
    return XF_OK;
}

/// 求解广义特征对 A x = λ B x
XfStatus XfEigenGeneral_Solve(XfMat a, XfMat b, const XfEigenGeneral* eigen)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    if (a == XF_HANDLE_NULL || b == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    XfEigenGeneralState* self =
        reinterpret_cast<XfEigenGeneralState*>(const_cast<XfEigenGeneral*>(eigen));

    // ── 1. 取模式视图与数值段 ───────────────────────────────────────────
    const int64_t* aRowPtr = nullptr;
    const int32_t* aCol = nullptr;
    int64_t aN = 0;
    int64_t aNnz = 0;
    int32_t aSym = 0;
    int32_t aKind = 0;
    XfStatus st = XfCsr_PatternView(a, &aRowPtr, &aCol, &aN, &aNnz, &aSym, &aKind);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    const void* aRaw = nullptr;
    st = XfCsr_ValueView(a, &aRaw, &aNnz);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    const double* aVal = static_cast<const double*>(aRaw);

    const int64_t* bRowPtr = nullptr;
    const int32_t* bCol = nullptr;
    int64_t bN = 0;
    int64_t bNnz = 0;
    int32_t bSym = 0;
    int32_t bKind = 0;
    st = XfCsr_PatternView(b, &bRowPtr, &bCol, &bN, &bNnz, &bSym, &bKind);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    const void* bRaw = nullptr;
    st = XfCsr_ValueView(b, &bRaw, &bNnz);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    const double* bVal = static_cast<const double*>(bRaw);

    // ── 2. 形状 / 维数 / 值型 / 对称性声明 ──────────────────────────────
    if (aN != bN) {
        return XF_LINALG_SHAPE;   // A 与 B 的阶数不匹配
    }
    if (aN <= 0) {
        return XF_BAD_PARAM;      // 维数非法（0 阶矩阵没有特征问题）
    }
    if (aKind != XF_VALUE_F64 || bKind != XF_VALUE_F64) {
        return XF_LINALG_SHAPE;   // 值型错配 = 调用方前提不满足（同层同错同码）
    }
    if (bSym != XF_MAT_SYMMETRIC) {
        // 冻结头明写：「B 未按对称存储声明」是 XF_LINALG_ILL_COND 的成因之一。
        return XF_LINALG_ILL_COND;
    }
    if (aSym != XF_MAT_SYMMETRIC) {
        // ⚠ **本头只做对称广义**（冻结头：「非对称广义不纳入本轮」）⇒ A 必须按
        //   对称存储声明，否则归约 `C = Op⁻¹·A·Op⁻ᵀ` 不再对称 ⇒ 解不可信。
        // ⚠ **裁定 128 的码义订正**：这是**调用方前提不满足**（把 A 改成对称声明
        //   就能继续）⇒ 按本层判据边界（「长度/值型错配 = 前提不满足 ⇒
        //   `XF_LINALG_SHAPE`」；`XF_BAD_PARAM` 只留给**参数本身非法**）⇒ 判
        //   **`XF_LINALG_SHAPE`**，**不是** `XF_LINALG_ILL_COND`（后者是 FATAL 的
        //   **数值**判词 ⇒ 会让宿主「丢弃重建」一个根本没坏的矩阵）。
        //   ⚠ 与「**B** 未按对称声明」**不同**：那是冻结头**明写**的
        //   `XF_LINALG_ILL_COND` 成因之一（B 的正定前提无从确立）⇒ **不动**。
        return XF_LINALG_SHAPE;
    }

    // ── 3. 对称性的**显式**校验（SPD 前提的一半）────────────────────────
    // ⚠ 本层**不推断**对称性，但「B 的正定前提」必须**显式判定**（裁定 117）⇒
    //   这里走公共面的 `XfMat_CheckSymmetry`（确定性抽样，非 RNG）。
    st = XfMat_CheckSymmetry(b, kSymTol);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    st = XfMat_CheckSymmetry(a, kSymTol);
    if (st != XF_OK) {
        return MapToContract(st);
    }

    // ── 4. 分解 B（LDLᵀ；无填充满限、无内存上限）──────────────────────
    XfSolverOpts sopt;
    std::memset(&sopt, 0, sizeof(sopt));
    sopt.structSize = static_cast<int32_t>(sizeof(XfSolverOpts));
    sopt.kind = XF_DIRECT_LDLT;
    sopt.iterativeMax = 0;
    sopt.iterativeTol = 1.0e-8;
    sopt.fillLimit = 0;
    sopt.memoryLimitBytes = 0;
    sopt.reuseSymbolic = 0;
    st = XfMat_Factorize(b, &sopt, nullptr);
    if (st != XF_OK) {
        // ⚠ 含「零/近零主元 ⇒ XF_LINALG_SINGULAR」⇒ 翻译为 ILL_COND（裁定 117）。
        return MapToContract(st);
    }

    // ── 5. SPD 判定（**正主元检查**）：不依赖 LDLT 的失败行为 ────────────
    // ⚠ 实测：LDLT 对**不定**矩阵静默通过（返 XF_OK）⇒ 失败语义不能由它承担。
    int32_t allPositive = 0;
    double minPivot = 0.0;
    st = XfCsr_LdltCheckPositive(b, &allPositive, &minPivot);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    if (allPositive == 0) {
        // 半正定与不定**同样拒**（本头只支持 SPD；冻结头：半正定需伪逆/正则化
        // ⇒ 引入不可判定的正则化强度 ⇒ 明确不支持）。
        return XF_LINALG_ILL_COND;
    }

    // ── 6. 工作区 ───────────────────────────────────────────────────────
    st = EnsureWorkspace(self, aN);
    if (st != XF_OK) {
        return st;   // XF_OOM
    }
    const int64_t n = aN;
    double* const e = self->wsBuf;
    double* const u = self->wsBuf + n;
    double* const work = self->wsBuf + 2 * n;
    double* const ax = self->wsBuf + 3 * n;
    double* const bx = self->wsBuf + 4 * n;
    double* const zvec = self->wsBuf + 5 * n;
    double* const colSum = self->wsBuf + 6 * n;

    // ── 7. 病态闸门（`cond₁(B)` 的**估计值** > 1e6 ⇒ 拒）────────────────
    double condB = 0.0;
    st = EstimateCond1(b, n, bRowPtr, bCol, bVal, colSum, e, ax, work, bx, &condB);
    if (st != XF_OK) {
        return MapToContract(st);
    }
    if (condB > kCond1Gate) {
        return XF_LINALG_ILL_COND;
    }

    // ── 8. 归约：C = Op⁻¹·A·Op⁻ᵀ（§1.7 逐字）──────────────────────────
    st = BuildReduction(self, b, n, aRowPtr, aCol, aVal);
    if (st != XF_OK) {
        return MapToContract(st);
    }

    // ── 9. 标准问题：稠密对称特征分解（Jacobi）─────────────────────────
    if (!JacobiEigen(self->wsC, n, self->wsD, self->wsV, self->wsZ, kJacobiSweep)) {
        return XF_LINALG_NO_CONVERGE;   // 标准问题段未达容差
    }
    if (!OrthonormalBasis(self->wsV, n)) {
        return XF_LINALG_EIGEN_BASIS;   // 模态基不正交 ⇒ 不可交付
    }
    SortSpectrum(self->wsD, self->wsV, n, self->wsZ);

    // ── 10. 回代 + 归一 + 逐对广义残差 ──────────────────────────────────
    const int32_t want = self->opts.howMany;
    const int32_t npairs = (want < n) ? want : static_cast<int32_t>(n);
    // 出参容量（特征对数）：不足则重新分配（随 Arena 释放）。
    // ⚠ **两个容量都要查**：特征向量矩阵的大小 = 对数 × **阶数** ⇒ 同一求解器
    //   先后解**不同阶数**的问题时，对数够但元素数不够 ⇒ 会越界写。
    const int64_t vecNeed = static_cast<int64_t>(npairs) * n;
    if (self->modeCap < npairs || self->vecCap < vecNeed) {
        void* p = nullptr;
        st = XfArena_Alloc(self->arena,
                           static_cast<size_t>(npairs) * sizeof(XfEigenGeneralMode), &p);
        if (st != XF_OK) {
            return st;
        }
        self->modes = static_cast<XfEigenGeneralMode*>(p);
        st = XfArena_Alloc(self->arena,
                           static_cast<size_t>(vecNeed) * sizeof(double),
                           &p);
        if (st != XF_OK) {
            return st;
        }
        self->vecs = static_cast<double*>(p);
        self->modeCap = npairs;
        self->vecCap = vecNeed;
    }

    int32_t converged = 0;
    double worstResid = 0.0;
    for (int32_t k = 0; k < npairs; ++k) {
        // z = C 的第 k 个特征向量（**列**）
        for (int64_t i = 0; i < n; ++i) {
            zvec[i] = self->wsV[static_cast<size_t>(i * n + k)];
        }
        // x ← Op⁻ᵀ·z（回代；一次 op=1）
        XF_PROPAGATE(ApplyOperator(b, 1, zvec, u, work, n));
        // 归一（口径由 `normalize` 真的切换；`massNorm` 的口径 = xᵀBx）
        double massNorm = 0.0;
        if (self->opts.normalize == 1) {
            XF_PROPAGATE(SpMV(bRowPtr, bCol, bVal, n, u, bx));
            massNorm = DotUp(u, bx, n);
            if (!(massNorm > 0.0) || !std::isfinite(massNorm)) {
                return XF_LINALG_ILL_COND;   // B-范数不可用 ⇒ 解不可信
            }
            const double sc = 1.0 / std::sqrt(massNorm);
            for (int64_t i = 0; i < n; ++i) {
                u[i] *= sc;
            }
        } else {
            const double nx = Norm2(u, n);
            if (!(nx > 0.0) || !std::isfinite(nx)) {
                return XF_LINALG_ILL_COND;
            }
            const double sc = 1.0 / nx;
            for (int64_t i = 0; i < n; ++i) {
                u[i] *= sc;
            }
        }
        // 复算 xᵀBx（归一后的**实测**值）
        XF_PROPAGATE(SpMV(bRowPtr, bCol, bVal, n, u, bx));
        massNorm = DotUp(u, bx, n);
        // 广义相对残差：‖A x − λ B x‖₂ / (|λ|·‖B x‖₂)
        XF_PROPAGATE(SpMV(aRowPtr, aCol, aVal, n, u, ax));
        const double lam = self->wsD[k];
        const double den = std::fabs(lam) * Norm2(bx, n);
        double r2 = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double r = ax[i] - lam * bx[i];
            r2 += r * r;
        }
        const double rnorm = std::sqrt(r2);
        double rel = 0.0;
        if (den > kTiny) {
            rel = rnorm / den;
        } else {
            // 分母退化（λ == 0 或 Bx == 0）⇒ 残差不可定义：残差也为 0 才算通过。
            rel = (rnorm <= kTiny) ? 0.0 : std::numeric_limits<double>::infinity();
        }
        if (!std::isfinite(rel)) {
            rel = std::numeric_limits<double>::infinity();
        }
        if (rel > worstResid) {
            worstResid = rel;
        }
        if (rel > self->opts.tol) {
            continue;   // 未达容差 ⇒ 该对不计入收敛数（不进 modes）
        }
        XfEigenGeneralMode* mode = &self->modes[converged];
        mode->index = k;
        mode->_pad0 = 0;
        mode->re = lam;
        mode->residRel = rel;
        mode->massNorm = massNorm;
        for (int64_t i = 0; i < n; ++i) {
            self->vecs[static_cast<size_t>(i + n * converged)] = u[i];
        }
        ++converged;
    }

    // ── 11. 落状态（**失败路径不写状态** ⇒ 失败保持出参原值）───────────
    self->n = n;
    self->rows = n;
    self->count = converged;
    self->solved = true;
    self->report.structSize = static_cast<int32_t>(sizeof(XfEigenGeneralReport));
    self->report.requested = want;
    self->report.converged = converged;
    self->report._pad0 = 0;
    self->report.condB = condB;
    self->report.residRel = worstResid;

    if (converged < want) {
        // 未达请求数（求解器未收敛或请求数超过阶数）⇒ 标准问题段未达容差。
        return XF_LINALG_NO_CONVERGE;
    }
    return XF_OK;
}

/// 取广义特征值列表（零拷贝只读视图，按谱序升序）
XfStatus XfEigenGeneral_AskModes(const XfEigenGeneral* eigen,
                                 const XfEigenGeneralMode** modes, int32_t* count)
{
    if (eigen == nullptr || modes == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenGeneralState* self =
        reinterpret_cast<const XfEigenGeneralState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;   // 尚未求解：无此结果（**不是**空数组）
    }
    *modes = self->modes;
    if (count != nullptr) {
        *count = self->count;
    }
    return XF_OK;
}

/// 取广义特征向量矩阵（零拷贝只读视图，列主序）
XfStatus XfEigenGeneral_AskVectors(const XfEigenGeneral* eigen, const XfScalar** realVec,
                                    int64_t* rows)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenGeneralState* self =
        reinterpret_cast<const XfEigenGeneralState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;
    }
    if (realVec != nullptr) {
        *realVec = self->vecs;
    }
    if (rows != nullptr) {
        *rows = self->rows;
    }
    return XF_OK;
}

/// 取求解报告（收敛数、广义残差、B 的条件数**下界估计**）
XfStatus XfEigenGeneral_AskReport(const XfEigenGeneral* eigen,
                                   XfEigenGeneralReport* report)
{
    if (eigen == nullptr || report == nullptr) {
        return XF_BAD_PARAM;
    }
    if (report->structSize != static_cast<int32_t>(sizeof(XfEigenGeneralReport))) {
        return XF_BAD_PARAM;
    }
    const XfEigenGeneralState* self =
        reinterpret_cast<const XfEigenGeneralState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;
    }
    *report = self->report;
    return XF_OK;
}

}  // extern "C"
