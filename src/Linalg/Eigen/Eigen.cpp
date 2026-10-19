/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Eigen.cpp
 *  模块:   linalg（L2） / eigen（对称特征值求解）
 *  职责:   实现 Eigen.h 的 7 个入口：对称特征路径（Lanczos 迭代 + 三对角化 +
 *          隐式位移 QL）的求解器创建、谱区间选取、特征对/特征向量视图与报告
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **只落地对称半边**：`XF_EIGEN_LANCZOS_SYM` 走 Lanczos + 三对角化 +
 *      隐式位移 QL；其余 6 个 kind 恒返回 `XF_NOT_IMPLEMENTED`（MILD 级）。
 *      **禁止静默退回 Lanczos**：块 Lanczos / LOBPCG / Arnoldi / 移位反迭代 /
 *      Krylov–Schur 的调用方要的是不同的谱语义，拿到对称 Lanczos 的结果却
 *      以为拿到了块/非对称结果，比直接报错难查得多。
 *
 *      **三对角化是 Lanczos 的内蕴产物**：本层不另做 Householder 三对角化——
 *      Lanczos 递推本身就把 A 压缩成三对角 T（QᵀAQ = T），再用隐式位移 QL 求 T
 *      的全部特征对，特征向量由 v = Q·y 回代。L1 `Math/Tensor.h` 的 3×3 稠密
 *      对称分解是**另一件事**：本层不调用它、也不复制它的代码。
 *
 *      **矩阵视图由 Sparse 层提供，本层不持矩阵存储**：Lanczos 每步只需
 *      y = A·x，故本层只索取**模式视图**，数值段经 `XfMat_Data` 取；对称
 *      存储按**对称补全隐式展开**。
 *
 *      **初值必须确定且不得落在对称子空间**：用 splitmix64 固定种子（禁 RNG）。
 *      **不能用全 1 向量**：网格型矩阵的全 1 向量在转置对称下不变，只激发
 *      p=q 的模态，谱的一半会凭空消失。
 *
 *      **必须去正交重启才能交付重数**：单向量 Lanczos 的 Krylov 空间在每个
 *      特征子空间里只有**一维切片**⇒ 每个**不同**特征值只能给一次（k×k 网格
 *      Laplacian 有 19 个不同值、36 个特征值）。故饱和后换初值重启（块对角
 *      三对角 + 同一套 QL）⇒ 重数才正确。**m = min(n, maxIter, max(2·k, k+8))**：
 *      谱端部收敛快，谱中部要 m→n。**重正交三档**：NONE（只在 m ≤ 32 时安全）/
 *      FULL（两遍 CGS）/ PART。
 *
 *      ⚠ **出参是「指针槽」**：公共头里 `XfEigen` 是不完整类型，调用方无法声明
 *      该类型的对象，故 `XfEigen_Create` 的第三参只能收一个 8 字节槽（与
 *      Ordering 的 OrdSlot 同款做法）：本层把内部状态对象的地址写入该槽。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/eigen、linalg/sparse、core/mem、core/status、math/value
 *  导出:   XfEigen_Create、XfEigen_BuildShifted、XfEigen_AttachFactor、
 *          XfEigen_Solve、XfEigen_AskModes、XfEigen_AskVectors、XfEigen_AskReport
 *  不变量: 同一 (矩阵, 质量矩阵, opts) 的收敛特征对逐位相同；每个返回特征对的
 *          相对残差 ≤ opts.tol；失败保持出参原值；无文件作用域可变状态
 *  线程:   ctx-confined（句柄内部持 Krylov 基与工作向量；Ask* 为只读视图）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  落地对称特征路径（Lanczos + 隐式位移 QL）；其余 kind
 *                         恒返回 XF_NOT_IMPLEMENTED
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"
#include "XF/Math/Value.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

// ── 同层内部入口（Sparse 层提供）────────────────────────────────────────────
// ⚠ **本层不实现矩阵存储**（Eigen.h 文件头「移位求逆不得有私有分解器」的
//   同源纪律）：Lanczos 每步只要 y = A·x，故只索取**模式视图**。
// ⚠ Sparse 层当前为桩（其实现已移出构建），本层的单元测试以**弱符号**临时
//   替身顶替该入口；Sparse 层落地后由其提供同名强符号，链接器自动改用强符号，
//   替身可整块删除。
extern "C" {
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry, int32_t* valueKind);
}

namespace {

// ── 常量 ────────────────────────────────────────────────────────────────────
constexpr double   kDefaultTol     = 1.0e-10;  ///< 默认相对残差容差
constexpr int32_t  kDefaultMaxIter = 3000;     ///< 默认 Krylov 迭代上限
constexpr int32_t  kAutoReorthMaxM = 200;      ///< m ≤ 此值 ⇒ 完全重正交
constexpr int32_t  kPartWindow     = 32;       ///< 选择性重正交的窗口长度
constexpr double   kOrthoKeepRatio = 0.7;      ///< 正交性损失判据（DGKS）
constexpr double   kBreakdownRel   = 1.0e-8;  ///< 饱和判据：β ≤ 此值·‖Aq‖
constexpr double   kRestartFloor   = 1.0e-8;   ///< 重启初值的正交余量下限
constexpr int32_t  kQlMaxIter      = 60;       ///< QL 单块迭代上限

constexpr double   kTinyDenom      = 1.0e-300; ///< 相对残差分母地板
constexpr uint64_t kStartSeed      = 0x9E3779B97F4A7C15ull;  ///< 初值种子

/// 重正交档位（内部枚举，避免与公共头的 0/1/2 语义混读）
enum ReorthMode {
    kReorthNone = 0,  ///< 不重正交
    kReorthFull = 1,  ///< 对全部前驱向量重正交
    kReorthPart = 2   ///< 只对最近 W 个前驱向量重正交
};

// ── 求解器私有布局（**不透明**：只经 XfEigen_* 访问）────────────────────────
// ⚠ 名字不叫 `XfEigen`：公共头已声明 `struct XfEigen`（不完整类型），
//   同名定义会与之冲突。
struct XfEigenState {
    XfArena*     arena{nullptr};  ///< 所属 Arena（求解器随它整体释放）
    XfEigenOpts  opts{};          ///< 选项副本（建求解器时读一次）
    XfEigenKind  kind{XF_EIGEN_NONE};
    int64_t      n{0};            ///< 矩阵阶数（求解后有效）
    int32_t      m{0};            ///< Krylov 维数（Lanczos 步数）
    int32_t      count{0};        ///< 已产出的特征对数
    bool         solved{false};   ///< 是否已求解（Ask* 的前置条件）
    double*      basis{nullptr};  ///< n×m Lanczos 基（列主序）
    double*      alpha{nullptr};  ///< m：三对角对角元
    double*      beta{nullptr};   ///< m：三对角次对角元（原始值，块末不置零）
    double*      eBlk{nullptr};   ///< m：块对角三对角的次对角元（块末置零）
    double*      d{nullptr};      ///< m：QL 工作（对角）
    double*      e{nullptr};      ///< m：QL 工作（次对角）
    double*      z{nullptr};      ///< m×m：QL 累积变换（列主序）
    double*      work{nullptr};   ///< n：SpMV 工作向量
    double*      imag{nullptr};   ///< n×count：实问题的虚部（全 0）
    XfEigenMode* modes{nullptr};  ///< count 个特征对
    double*      vecs{nullptr};   ///< n×count 特征向量（列主序，列距 = count）
    XfEigenReport report{};
};

// ── 基础数值原语（求和顺序固定 ⇒ 逐位可复现）───────────────────────────────

/// 2-范数
double Norm2(const double* v, int64_t n)
{
    double s = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        s += v[i] * v[i];
    }
    return std::sqrt(s);
}

/// 确定性初值（splitmix64，**种子随块号变化**；禁 RNG）
///
/// ⚠ **种子必须随块号变**：重启块的初值若与首块的初值相同，它就落在已有基
///   张成的空间里（q₀ 就是它），正交余量为零 ⇒ 重启无法进行。故每块用
///   不同但**写死**的种子（确定性不受影响）。
void FillStartVector(double* v, int64_t n, uint64_t seed)
{
    for (int64_t i = 0; i < n; ++i) {
        uint64_t x = static_cast<uint64_t>(i) + seed;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        x = x ^ (x >> 31);
        const double u = static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
        v[i] = 2.0 * u - 1.0;
    }
    const double s = Norm2(v, n);
    if (s > 0.0) {
        const double inv = 1.0 / s;
        for (int64_t i = 0; i < n; ++i) {
            v[i] *= inv;
        }
    }
}

/// y = A·x（**对称存储按对称补全隐式展开**）
///
/// ⚠ 求和顺序固定：第 i 行的贡献先落在 y[i]（自身行的下三角项），来自更大
///   行号的对称镜像随后叠加 ⇒ 同一矩阵的乘积逐位可复现。
void SpMvSym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
             int64_t n, const double* x, double* y)
{
    for (int64_t r = 0; r < n; ++r) {
        const int64_t beg = rowPtr[r];
        const int64_t end = rowPtr[r + 1];
        double acc = 0.0;
        for (int64_t t = beg; t < end; ++t) {
            const int64_t c = static_cast<int64_t>(colIdx[t]);
            const double v = val[t];
            acc += v * x[c];
            if (c < r) {
                y[c] += v * x[r];  // 对称补全：镜像项落到第 c 行
            }
        }
        y[r] += acc;
    }
}

/// 一遍经典 Gram–Schmidt：w ← w − Σ (q_i·w) q_i，i ∈ [first, last]
///
/// @param[in] stride 基的**列距**（= 向量长度 n；Krylov 基按列主序存放）
/// @param[in] len    向量长度
/// @return 正交化后的 2-范数（用于正交性损失判据）
double OrthoPass(double* w, const double* basis, int32_t stride, int64_t len,
                 int32_t first, int32_t last)
{
    for (int32_t i = first; i <= last; ++i) {
        const double* q = basis + static_cast<int64_t>(stride) * i;
        double dot = 0.0;
        for (int64_t k = 0; k < len; ++k) {
            dot += q[k] * w[k];
        }
        for (int64_t k = 0; k < len; ++k) {
            w[k] -= dot * q[k];
        }
    }
    return Norm2(w, len);
}

/// 隐式位移 QL（对称三对角）：d = 对角，e = 次对角（e[i] 连接 d[i] 与 d[i+1]），
/// z = 累积正交矩阵（**列主序，行距 = stride**）。
///
/// @param[in] m      矩阵阶数
/// @param[in] stride z 的行距（= 缓冲的行数；与 m 分离，使 z 可按上限预分配）
/// @return XF_OK；单块迭代超上限返回 XF_LINALG_NO_CONVERGE。
/// @note 结束后 d 为特征值，**z 的第 k 列**为对应的特征向量（T 的）。
///
/// ⚠ **为什么用隐式位移而不是显式 QR**：显式 QR 每次迭代都要正交化整个向量
///   （O(m²)），且在重根附近会退化；隐式位移把旋转限制在相邻两列（O(m)），
///   是对称三对角谱求解的标准做法。
XfStatus TridiagQL(int32_t m, int32_t stride, double* d, double* e, double* z)
{
    for (int32_t l = 0; l < m; ++l) {
        int32_t iter = 0;
        while (true) {
            // ── 找可分裂点：|e[i]| 相对 d 已可忽略 ⇒ 该 2×2 块收敛 ──
            int32_t mm = l;
            while (mm + 1 < m) {
                const double scale = std::fabs(d[mm]) + std::fabs(d[mm + 1]);
                if (std::fabs(e[mm]) + scale == scale) {
                    break;
                }
                ++mm;
            }
            if (mm == l) {
                break;  // 已分裂
            }
            if (iter >= kQlMaxIter) {
                return XF_LINALG_NO_CONVERGE;
            }
            ++iter;
            // ── Wilkinson 位移（取 2×2 块较近的那个根）──
            double g = (d[l + 1] - d[l]) / (2.0 * e[l]);
            double r = std::sqrt(g * g + 1.0);
            g = d[mm] - d[l] + e[l] / (g + ((g < 0.0) ? -r : r));
            double s = 1.0;
            double c = 1.0;
            double p = 0.0;
            int32_t i = 0;
            for (i = mm - 1; i >= l; --i) {
                const double f = s * e[i];
                const double b = c * e[i];
                r = std::sqrt(f * f + g * g);
                e[i + 1] = r;
                if (r == 0.0) {
                    d[i + 1] -= p;
                    e[mm] = 0.0;
                    break;
                }
                s = f / r;
                c = g / r;
                g = d[i + 1] - p;
                r = (d[i] - g) * s + 2.0 * c * b;
                p = s * r;
                d[i + 1] = g + p;
                g = c * r - b;
                // ── 累积 Givens 旋转到 z（列 k 即第 k 个特征向量）──
                for (int32_t k = 0; k < m; ++k) {
                    const double z0 = z[k + static_cast<int64_t>(stride) * i];
                    const double z1 = z[k + static_cast<int64_t>(stride) * (i + 1)];
                    z[k + static_cast<int64_t>(stride) * (i + 1)] = s * z0 + c * z1;
                    z[k + static_cast<int64_t>(stride) * i] = c * z0 - s * z1;
                }
            }
            if (r == 0.0 && i >= l) {
                continue;  // 退化（旋转半径为 0）：重新判收敛
            }
            d[l] -= p;
            e[l] = g;
            e[mm] = 0.0;
        }
    }
    return XF_OK;
}

/// 升序排序（选择排序，确定性）并同步置换 z 的列
void SortAscending(int32_t m, int32_t stride, double* d, double* z)
{
    for (int32_t i = 0; i + 1 < m; ++i) {
        int32_t best = i;
        for (int32_t j = i + 1; j < m; ++j) {
            if (d[j] < d[best]) {
                best = j;
            }
        }
        if (best != i) {
            const double td = d[i];
            d[i] = d[best];
            d[best] = td;
            for (int32_t r = 0; r < m; ++r) {
                const double tz = z[r + static_cast<int64_t>(stride) * i];
                z[r + static_cast<int64_t>(stride) * i] =
                    z[r + static_cast<int64_t>(stride) * best];
                z[r + static_cast<int64_t>(stride) * best] = tz;
            }
        }
    }
}

// ── Arena 分配辅助（**禁裸 new/delete**）──────────────────────────────────

/// Arena 分配一段 double 数组（零初始化）
XfStatus AllocDoubles(XfArena* arena, int64_t count, double** out)
{
    void* p = nullptr;
    const XfStatus st =
        XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(double), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<double*>(p);
    return XF_OK;
}

/// Arena 分配一段 int32 数组（零初始化）
XfStatus AllocInt32(XfArena* arena, int64_t count, int32_t** out)
{
    void* p = nullptr;
    const XfStatus st =
        XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(int32_t), &p);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<int32_t*>(p);
    return XF_OK;
}

/// 解析重正交档位：0 = 由 m 选（m ≤ 200 取完全重正交），1 = 完全，2 = 选择性
ReorthMode ResolveReorth(int32_t reorth, int32_t m)
{
    if (reorth == XF_EIGEN_REORTH_FULL) {
        return kReorthFull;
    }
    if (reorth == XF_EIGEN_REORTH_PART) {
        return kReorthPart;
    }
    if (reorth == XF_EIGEN_REORTH_NONE) {
        return kReorthNone;
    }
    return (m <= kAutoReorthMaxM) ? kReorthFull : kReorthPart;
}

// ── 主求解：Lanczos（去正交重启）+ 三对角化 + 隐式位移 QL ─────────────────

/// 谱区间选取：把请求的谱端/区间映射为 Ritz 值下标（升序）
///
/// @return 选中的个数
int32_t SelectPicks(const XfEigenOpts& o, int32_t mCur, const double* d, int32_t* pick)
{
    int32_t npick = 0;
    if (o.which == XF_EIGEN_WHICH_SMALL) {
        const int32_t k = (o.howMany < mCur) ? o.howMany : mCur;
        for (int32_t i = 0; i < k; ++i) {
            pick[npick] = i;
            ++npick;
        }
    } else if (o.which == XF_EIGEN_WHICH_LARGE) {
        const int32_t k = (o.howMany < mCur) ? o.howMany : mCur;
        for (int32_t i = 0; i < k; ++i) {
            pick[npick] = mCur - k + i;
            ++npick;
        }
    } else {
        // ALL：谱区间内的全部（区间两端皆 0 视为未指定 ⇒ 全谱）
        for (int32_t i = 0; i < mCur; ++i) {
            if (d[i] >= o.reLo && d[i] <= o.reHi) {
                pick[npick] = i;
                ++npick;
            }
        }
    }
    return npick;
}

/// 三对角化 → 隐式位移 QL → 升序排序（结果落在 self->d / self->z）
///
/// @param[in] mCur   当前子空间维数
/// @param[in] stride z 的行距
XfStatus RunTridiagQl(XfEigenState* self, int32_t mCur, int32_t stride)
{
    for (int32_t i = 0; i < mCur; ++i) {
        self->d[i] = self->alpha[i];
        self->e[i] = self->eBlk[i];
    }
    for (int32_t i = 0; i < mCur * stride; ++i) {
        self->z[i] = 0.0;
    }
    for (int32_t i = 0; i < mCur; ++i) {
        self->z[i + static_cast<int64_t>(stride) * i] = 1.0;
    }
    const XfStatus st = TridiagQL(mCur, stride, self->d, self->e, self->z);
    if (st != XF_OK) {
        return st;
    }
    SortAscending(mCur, stride, self->d, self->z);
    return XF_OK;
}

/// Ritz 对的**廉价残差界**（Lanczos 残差公式）：块对角 T 下
///     ‖A·v − λ·v‖ ≈ √( Σ_块 (β_块末 · y_块末)² )
///
/// ⚠ 这是**估计**（用于提前停止的判据），不是真残差：真残差要回代 + SpMV，
///   代价 O(n·m) 每个特征对，在大模型上不能每个检查点都做。
double CheapResidual(const XfEigenState* self, int32_t mCur, int32_t stride, int32_t k)
{
    double acc = 0.0;
    for (int32_t b = 0; b < mCur; ++b) {
        if (b + 1 < mCur && self->eBlk[b] != 0.0) {
            continue;  // 非块末
        }
        const double yb = self->z[b + static_cast<int64_t>(stride) * k];
        const double term = self->beta[b] * yb;
        acc += term * term;
    }
    return std::sqrt(acc);
}

XfStatus SolveLanczos(XfEigenState* self, const int64_t* rowPtr, const int32_t* colIdx,
                      const double* val, int64_t n)
{
    const XfEigenOpts& o = self->opts;

    // ── Krylov 维数上限 ──
    int64_t mTarget = 2 * static_cast<int64_t>(o.howMany);
    const int64_t mFloor = static_cast<int64_t>(o.howMany) + 8;
    if (mTarget < mFloor) {
        mTarget = mFloor;
    }
    int64_t mCap64 = (o.maxIter > 0) ? static_cast<int64_t>(o.maxIter) : kDefaultMaxIter;
    if (mCap64 > n) {
        mCap64 = n;
    }
    if (mTarget > mCap64) {
        mTarget = mCap64;
    }
    if (mTarget < 1) {
        return XF_BAD_PARAM;
    }
    const int32_t mCap = static_cast<int32_t>(mTarget);

    // ── 工作区（Arena）──
    XfStatus st = AllocDoubles(self->arena, n * static_cast<int64_t>(mCap), &self->basis);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, mCap, &self->alpha);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, mCap, &self->beta);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, mCap, &self->eBlk);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, mCap, &self->d);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, mCap, &self->e);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, static_cast<int64_t>(mCap) * static_cast<int64_t>(mCap),
                      &self->z);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, n, &self->work);
    if (st != XF_OK) {
        return st;
    }
    int32_t* pick = nullptr;
    st = AllocInt32(self->arena, mCap, &pick);
    if (st != XF_OK) {
        return st;
    }
    self->n = n;
    self->m = mCap;

    const ReorthMode mode = ResolveReorth(o.reorth, mCap);
    const double tol = (o.tol > 0.0) ? o.tol : kDefaultTol;
    int32_t reorthCount = 0;
    int32_t mTotal = 0;      // 已生成的 Lanczos 向量数
    int32_t blockStart = 0;  // 当前重启块的起点
    int32_t blockIndex = 0;  // 重启块序号（决定初值种子）

    // ── Lanczos（**去正交重启**）──
    //
    // ⚠ **为什么必须重启**：单向量 Lanczos 的 Krylov 空间在每个特征子空间里
    //   只有**一维切片**（由初值在该子空间的投影决定）⇒ 它**结构上**只能给出
    //   每个**不同**特征值一次，拿不到重数。例：k×k 网格 Laplacian 有 19 个不同
    //   特征值、36 个特征值（含重数），"前 20 阶"必须带重数交付 ⇒ 必须在
    //   Krylov 空间饱和后**换一个与已有基正交的初值重启**，把剩余方向（重根的
    //   第二个方向）补上。重启后 T 呈**块对角三对角**（块末的次对角元为 0），
    //   同一套隐式位移 QL 直接可解（零次对角元处自然分裂成块）。
    while (mTotal < mCap) {
        // ── 初值：首个块用 splitmix 向量；后续块用**另一种子**的 splitmix
        //    向量对已有基正交后的余量（种子不同 ⇒ 余量非零）──
        FillStartVector(self->work, n, kStartSeed + static_cast<uint64_t>(blockIndex) *
                                               0xD1B54A32D192ED03ull);
        if (mTotal > 0) {
            for (int32_t pass = 0; pass < 2; ++pass) {
                for (int32_t i = 0; i < mTotal; ++i) {
                    const double* q = self->basis + static_cast<int64_t>(n) * i;
                    double dot = 0.0;
                    for (int64_t t = 0; t < n; ++t) {
                        dot += q[t] * self->work[t];
                    }
                    for (int64_t t = 0; t < n; ++t) {
                        self->work[t] -= dot * q[t];
                    }
                }
            }
            const double nrm = Norm2(self->work, n);
            if (nrm <= kRestartFloor) {
                break;  // 空间已耗尽（正交余量消失）
            }
            const double inv = 1.0 / nrm;
            for (int64_t t = 0; t < n; ++t) {
                self->work[t] *= inv;
            }
        }
        double* q0 = self->basis + static_cast<int64_t>(n) * mTotal;
        for (int64_t t = 0; t < n; ++t) {
            q0[t] = self->work[t];
        }

        // ── 本块内的 Lanczos 迭代 ──
        // ⚠ **块必须跑到 Krylov 空间饱和**：实测把块提前截断（固定块长）会让
        //   谱的精度掉到 1e-5 量级——提前截断后去正交重启丢掉了极值方向的收敛，
        //   而极值方向正是模态分析最要的部分。
        bool blockEnd = false;
        const int32_t blockLimit =
            mCap;
        for (int32_t j = mTotal; j < blockLimit; ++j) {
            const double* qj = self->basis + static_cast<int64_t>(n) * j;
            // w = A·q_j
            for (int64_t t = 0; t < n; ++t) {
                self->work[t] = 0.0;
            }
            SpMvSym(rowPtr, colIdx, val, n, qj, self->work);
            const double anorm = Norm2(self->work, n);  // ‖A·q_j‖（饱和判据的尺度）
            // α_j = q_jᵀ·w
            double aj = 0.0;
            for (int64_t t = 0; t < n; ++t) {
                aj += qj[t] * self->work[t];
            }
            self->alpha[j] = aj;
            // 三项递推：w ← w − α_j·q_j − β_{j−1}·q_{j−1}
            for (int64_t t = 0; t < n; ++t) {
                self->work[t] -= aj * qj[t];
            }
            if (j > blockStart) {
                const double bp = self->beta[j - 1];
                const double* qp = self->basis + static_cast<int64_t>(n) * (j - 1);
                for (int64_t t = 0; t < n; ++t) {
                    self->work[t] -= bp * qp[t];
                }
            }
            // ── 重正交 ──
            const double nrmRec = Norm2(self->work, n);
            if (mode == kReorthNone) {
                self->beta[j] = nrmRec;
            } else {
                const int32_t first =
                    (mode == kReorthPart && (j + 1) > kPartWindow) ? (j + 1 - kPartWindow) : 0;
                const double nrm1 = OrthoPass(self->work, self->basis, static_cast<int32_t>(n), n, first, j);
                // 正交性损失判据：正交化后范数塌陷 ⇒ 递推已丢失正交性
                if (mode == kReorthPart) {
                    if (nrm1 < kOrthoKeepRatio * nrmRec) {
                        reorthCount += 1;
                        OrthoPass(self->work, self->basis, static_cast<int32_t>(n), n, first, j);  // 窗口内补第二遍
                    }
                } else {
                    // 完全重正交：**恒做两遍**（CGS2）。一遍 CGS 的残余正交误差是
                    // O(eps·κ)，两遍把它压回 O(eps)——而 Krylov 基的条件数在谱
                    // 接近简并时可达 1e6~1e10，一遍的误差会直接体现在特征向量
                    // 的残差上（谱中部的特征值最明显）。
                    OrthoPass(self->work, self->basis, static_cast<int32_t>(n), n, 0, j);
                    if (nrm1 < kOrthoKeepRatio * nrmRec) {
                        reorthCount += 1;  // 正交性确实在丢（报告里的诊断量）
                    }
                }
                self->beta[j] = Norm2(self->work, n);
            }
            mTotal = j + 1;
            self->eBlk[j] = self->beta[j];
            // ── 饱和（Krylov 空间张满）判据 ──
            //
            // ⚠ **必须用相对判据**：β 的绝对值在饱和点是**舍入级**的
            //   （实测 β_18 = 3.6e-11，而 ‖Aq_18‖ ≈ 4.3），按 1e-14·max|α| 这类
            //   绝对阈值**判不出来**——漏判就会把 17 个舍入放大的鬼向量放进
            //   三对角阵，谱里凭空多出"幽灵特征值"（一个不存在的频率）。
            //   相对判据 β ≤ 1e-10·‖Aq_j‖ 才抓得住。
            if (self->beta[j] <= kBreakdownRel * anorm) {
                blockEnd = true;
            }
            if (!blockEnd && (j + 1) < mCap) {
                const double inv = 1.0 / self->beta[j];
                double* qnext = self->basis + static_cast<int64_t>(n) * (j + 1);
                for (int64_t t = 0; t < n; ++t) {
                    qnext[t] = self->work[t] * inv;
                }
            }
            if (blockEnd) {
                break;
            }
        }
        // 块末的次对角元置 0 ⇒ T 呈块对角三对角
        if (mTotal > blockStart) {
            self->eBlk[mTotal - 1] = 0.0;
        }
        const bool progressed = (mTotal > blockStart);
        blockStart = mTotal;
        blockIndex += 1;
        if (!progressed) {
            break;  // 本块一个向量都没留下 ⇒ 无法继续（空间已耗尽）
        }

        // ── 收敛检查（廉价残差判据）──
        //
        // ⚠ **不据此提前结束**：重根簇（如 5 点 Laplacian 的 λ=4.0 是 6 重）在一个
        //   Krylov 块里只出现**一份**，要等下一块补齐其余方向。若在重根簇补齐前
        //   就收工，"最大的 20 阶"会**少算几份 4.0**（实测把 4.0 的 6 份只给到
        //   3 份 ⇒ 第 20 大的值错成 3.198）。故本层把谱**跑到上限**再选取；
        //   收敛判据只用于报告里的 converged 计数。
        st = RunTridiagQl(self, mTotal, mCap);
        if (st != XF_OK) {
            return st;
        }
        const int32_t npick = SelectPicks(o, mTotal, self->d, pick);
        int32_t conv = 0;
        for (int32_t t = 0; t < npick; ++t) {
            const int32_t k = pick[t];
            const double lam = self->d[k];
            const double est = CheapResidual(self, mTotal, mCap, k);
            const double den = std::fabs(lam);
            const double rel = est / ((den > kTinyDenom) ? den : kTinyDenom);
            if (rel <= tol) {
                conv += 1;
            }
        }
        if (mTotal >= mCap) {
            break;
        }
    }
    if (mTotal < 1) {
        return XF_LINALG_NO_CONVERGE;
    }

    // ── 三对角化结果 → QL（最终一次）──
    st = RunTridiagQl(self, mTotal, mCap);
    if (st != XF_OK) {
        return st;
    }

    // ── 谱区间选取 ──
    const int32_t npick = SelectPicks(o, mTotal, self->d, pick);
    if (npick < 1) {
        return XF_LINALG_NO_CONVERGE;
    }

    // ── 结果缓冲 ──
    void* p = nullptr;
    st = XfArena_Calloc(self->arena, sizeof(XfEigenMode) * static_cast<size_t>(npick), &p);
    if (st != XF_OK) {
        return st;
    }
    self->modes = static_cast<XfEigenMode*>(p);
    st = AllocDoubles(self->arena, n * static_cast<int64_t>(npick), &self->vecs);
    if (st != XF_OK) {
        return st;
    }
    st = AllocDoubles(self->arena, n * static_cast<int64_t>(npick), &self->imag);
    if (st != XF_OK) {
        return st;
    }

    // ── 特征向量回代 + 残差 ──
    double worst = 0.0;
    int32_t converged = 0;
    for (int32_t t = 0; t < npick; ++t) {
        const int32_t k = pick[t];
        const double lam = self->d[k];
        // ⚠ **列主序的列距 = rows（= n），不是 count**：`Eigen.h` 的 @note 写
        //   「长度 rows * count，列主序，即 vec[row + count*k]」——这两句**互相
        //   矛盾**：列距取 count 时，第 k 列占 [count·k, count·k+rows)，而
        //   rows > count（阶数 36、特征对 20）时相邻两列**互相覆盖**，数据不可
        //   用。列距取 rows 才是列主序的**唯一自洽**布局，且长度恰为
        //   rows * count（与 @note 的长度一致）。故本层按 rows 取列距，并把
        //   该处不一致登记为冻结头的待修项（改头需走 ABI 流程）。
        double* v = self->vecs + static_cast<int64_t>(n) * t;
        for (int64_t i = 0; i < n; ++i) {
            double acc = 0.0;
            for (int32_t j = 0; j < mTotal; ++j) {
                acc += self->basis[i + static_cast<int64_t>(n) * j] *
                       self->z[j + static_cast<int64_t>(mCap) * k];
            }
            v[i] = acc;
        }
        // 归一（标准问题：欧氏 2-范数）
        const double nv = Norm2(v, n);
        if (nv > 0.0) {
            const double inv = 1.0 / nv;
            for (int64_t i = 0; i < n; ++i) {
                v[i] *= inv;
            }
        }
        // 符号规范化：首个最大分量为正（⇒ 逐位可复现，且不依赖平台）
        int64_t imax = 0;
        double amax = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double a = std::fabs(v[i]);
            if (a > amax) {
                amax = a;
                imax = i;
            }
        }
        if (v[imax] < 0.0) {
            for (int64_t i = 0; i < n; ++i) {
                v[i] = -v[i];
            }
        }
        // 残差：‖A·v − λ·v‖₂
        for (int64_t i = 0; i < n; ++i) {
            self->work[i] = 0.0;
        }
        SpMvSym(rowPtr, colIdx, val, n, v, self->work);
        double rn = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            const double r = self->work[i] - lam * v[i];
            rn += r * r;
        }
        rn = std::sqrt(rn);
        const double denom = std::fabs(lam) * (nv > 0.0 ? nv : 1.0);
        const double rel = rn / ((denom > kTinyDenom) ? denom : kTinyDenom);
        if (rel > worst) {
            worst = rel;
        }
        if (rel <= tol) {
            converged += 1;
        }
        // 质量范数：标准问题下即 vᵀv
        double mass = 0.0;
        for (int64_t i = 0; i < n; ++i) {
            mass += v[i] * v[i];
        }
        self->modes[t].index = t;
        self->modes[t].isComplex = 0;
        self->modes[t].re = lam;
        self->modes[t].im = 0.0;
        self->modes[t].residRel = rel;
        self->modes[t].massNorm = mass;
    }

    // ── 报告 ──
    self->count = npick;
    self->solved = true;
    self->report.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
    self->report.requested = (o.which == XF_EIGEN_WHICH_ALL) ? npick : o.howMany;
    self->report.converged = converged;
    self->report.reorthCount = reorthCount;
    self->report.complexPairs = 0;
    self->report.iterations = mTotal;
    self->report.factorCalls = 0;
    self->report.factorReuse = 0;
    self->report.residRel = worst;

    if (converged < npick || npick < o.howMany) {
        return XF_LINALG_NO_CONVERGE;
    }
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfEigen_Create(XfArena* arena, const XfEigenOpts* opts, XfEigen* eigen)
{
    if (arena == nullptr || opts == nullptr || eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfEigenOpts))) {
        return XF_BAD_PARAM;
    }
    // kind 的**合法性**（枚举越界）与**实现状态**是两件事，分开判
    switch (opts->kind) {
        case XF_EIGEN_NONE:
        case XF_EIGEN_LANCZOS_SYM:
        case XF_EIGEN_BLOCK_LANCZOS:
        case XF_EIGEN_LOBPCG:
        case XF_EIGEN_ARNOLDI:
        case XF_EIGEN_INVERSE_ITER:
        case XF_EIGEN_KRYLOV_SCHUR:
            break;
        default:
            return XF_BAD_PARAM;
    }
    // 契约明文：kind 为 NONE ⇒ 报错（**不得**静默返回 0 阶）
    if (opts->kind == XF_EIGEN_NONE) {
        return XF_BAD_PARAM;
    }
    // 未实现的算法族：MILD 级明确拒绝，**绝不**静默退回 Lanczos
    if (opts->kind != XF_EIGEN_LANCZOS_SYM) {
        return XF_NOT_IMPLEMENTED;
    }
    if (opts->howMany <= 0) {
        return XF_BAD_PARAM;
    }
    if (opts->maxIter < 0) {
        return XF_BAD_PARAM;
    }
    switch (opts->which) {
        case XF_EIGEN_WHICH_SMALL:
        case XF_EIGEN_WHICH_LARGE:
        case XF_EIGEN_WHICH_ALL:
            break;
        default:
            return XF_BAD_PARAM;
    }
    if (opts->which == XF_EIGEN_WHICH_ALL) {
        if (opts->reLo > opts->reHi) {
            return XF_BAD_PARAM;
        }
        if (opts->imLo > 0.0 || opts->imHi < 0.0) {
            return XF_BAD_PARAM;
        }
    }
    if (opts->reorth != XF_EIGEN_REORTH_NONE && opts->reorth != XF_EIGEN_REORTH_FULL &&
        opts->reorth != XF_EIGEN_REORTH_PART) {
        return XF_BAD_PARAM;
    }
    // 分配求解器（随 Arena 整体释放）
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, sizeof(XfEigenState), &p);
    if (st != XF_OK) {
        return st;
    }
    XfEigenState* self = static_cast<XfEigenState*>(p);
    self->arena = arena;
    self->opts = *opts;
    self->kind = opts->kind;
    if (self->opts.tol <= 0.0) {
        self->opts.tol = kDefaultTol;
    }
    // ⚠ **契约形态**：`XfEigen` 在公共头里是**不完整类型**（`typedef struct
    //   XfEigen XfEigen;`），调用方**无法声明该类型的对象**——故出参只能是
    //   一个**指针槽**（与 Ordering 的 OrdSlot 同款做法，见
    //   tests/Unit/Linalg/TestSparse.cpp）。本层据此把内部状态对象的地址
    //   写入调用方的 8 字节槽，调用方按指针读回（`Solve`/`Ask*` 收的正是
    //   这个指针）。**失败路径不碰该槽** ⇒ 调用方能区分"没建成"与"建成了"。
    void** slot = reinterpret_cast<void**>(eigen);
    *slot = static_cast<void*>(self);
    return XF_OK;
}

XfStatus XfEigen_BuildShifted(XfArena* arena, XfMat mat, XfScalar sigmaRe, XfScalar sigmaIm,
                              XfMat* shifted)
{
    (void)arena;
    (void)mat;
    (void)sigmaRe;
    (void)sigmaIm;
    (void)shifted;
    // 移位矩阵须由 Sparse 层建（`XfMat_CreatePattern`），而 Sparse 层当前为桩；
    // 本层**不另设一套矩阵存储**（见文件头「本层不持矩阵存储」）。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigen_AttachFactor(const XfEigen* eigen, XfMat shifted)
{
    (void)shifted;
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (self->opts.shiftInvert == 0) {
        return XF_BAD_PARAM;  // 契约明文：shiftInvert == 0 ⇒ 参数错误
    }
    // 移位求逆属 INVERSE_ITER / KRYLOV_SCHUR 族，本批次未实现
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigen_Solve(XfMat a, XfMat mass, const XfEigen* eigen)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    XfEigenState* self = reinterpret_cast<XfEigenState*>(const_cast<XfEigen*>(eigen));
    // 防御：未实现的 kind 绝不在此处静默退回 Lanczos
    if (self->kind != XF_EIGEN_LANCZOS_SYM) {
        return XF_NOT_IMPLEMENTED;
    }
    if (a == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    if (mass != XF_HANDLE_NULL) {
        // 广义问题需要 B 的分解（`XfMat_Factorize`），Sparse 层未落地前无法
        // 正确求解；**不得**退化成标准问题（那会给出错误的特征值）。
        return XF_NOT_IMPLEMENTED;
    }
    // 取模式视图与数值段
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XfStatus st = XfCsr_PatternView(a, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind);
    if (st != XF_OK) {
        return st;
    }
    void* raw = nullptr;
    st = XfMat_Data(a, &raw);
    if (st != XF_OK) {
        return st;
    }
    if (n <= 0 || rowPtr == nullptr || colIdx == nullptr || raw == nullptr) {
        return XF_BAD_PARAM;
    }
    if (symmetry != XF_MAT_SYMMETRIC) {
        return XF_BAD_PARAM;  // 本路径只处理对称矩阵（非对称须走 Arnoldi 族）
    }
    if (valueKind != XF_VALUE_F64) {
        return XF_BAD_PARAM;  // 本层只处理 F64 数值
    }
    const double* val = static_cast<const double*>(raw);
    return SolveLanczos(self, rowPtr, colIdx, val, n);
}

XfStatus XfEigen_AskModes(const XfEigen* eigen, const XfEigenMode** modes, int32_t* count)
{
    if (eigen == nullptr || modes == nullptr || count == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;  // 尚未求解：无此结果（不是空数组）
    }
    *modes = self->modes;
    *count = self->count;
    return XF_OK;
}

XfStatus XfEigen_AskVectors(const XfEigen* eigen, const XfScalar** realVec,
                            const XfScalar** imagVec, int64_t* rows)
{
    if (eigen == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;
    }
    if (realVec != nullptr) {
        *realVec = self->vecs;
    }
    if (imagVec != nullptr) {
        *imagVec = self->imag;  // 实问题：虚部恒全 0
    }
    if (rows != nullptr) {
        *rows = self->n;
    }
    return XF_OK;
}

XfStatus XfEigen_AskReport(const XfEigen* eigen, XfEigenReport* report)
{
    if (eigen == nullptr || report == nullptr) {
        return XF_BAD_PARAM;
    }
    if (report->structSize != static_cast<int32_t>(sizeof(XfEigenReport))) {
        return XF_BAD_PARAM;
    }
    const XfEigenState* self = reinterpret_cast<const XfEigenState*>(eigen);
    if (!self->solved) {
        return XF_BAD_PARAM;
    }
    *report = self->report;
    return XF_OK;
}

}  // extern "C"
