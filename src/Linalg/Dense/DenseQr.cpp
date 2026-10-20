/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Dense/DenseQr.cpp
 *  模块:   linalg（L2 线代） / dense（稠密线代）
 *  职责:   稠密族 QR 族的真实实现：Householder 分解（瘦形 Q + 上三角 R）、
 *          最小二乘求解、正交施加上行 / 下行
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **QR 是稀疏族没有的能力**（最小二乘 / 正交化 / QR 迭代三条算法链都靠它）
 *      ⇒ 本文件把 `Dense.h` rev2 的 4 个 QR 入口从桩变成真实现。
 *
 *      **因子存瘦形 Q（m×n）+ 上三角 R（n×n）**（D-10 裁定 55）：不存 Householder
 *      反射子 ⇒ 层内接缝是**纯指针取值**（无所有权歧义、无临时缓冲）。
 *
 *      **秩判据 = `min_i |R_ii| ≤ rankTol`**（D-10 裁定 53）：**不做 SVD、不用
 *      Gram**（`AᵀA` 的条件数是 κ² ⇒ 灾难性抵消 ⇒ `σ_min` 不可由 Gram 可靠
 *      求得）。`rankTol = min(m,n)·ε·‖A‖max`（ε = 2⁻⁵²）。
 *
 *      **清零与翻符号的次序**（本文件最易错的一处）：
 *      ① 严格下三角的清零范围**只能是 `i > j`**（写成 `i >= j` 会连对角线一起
 *         清掉 ⇒ 任何输入都判成秩亏 ⇒ 判定全变）；
 *      ② 翻符号**只翻上三角（j >= k）**（连严格下三角一起翻会把已清零的
 *         `+0.0` 变成 `−0.0` ⇒「逐位为 0.0」的白盒判据就红）；
 *      ③ 秩判据读的是**规范化之后、即将暴露给调用方的那份 R** ⇒ 判的与
 *         看到的同源。
 *
 *      **Q 的累积方向**：R = H_{n−1}⋯H_0·A ⇒ A = (H_0⋯H_{n−1})·R ⇒
 *      `Q = H_0⋯H_{n−1}`。实现用 m×n 工作阵 `B = [I_n; 0]`，**自 k = n−1 递减
 *      到 0** 依次左乘 `H_k` ⇒ `B = H_0⋯H_{n−1}·[I_n;0]` = Q 的前 n 列。
 *      ⚠ 若误按 k 递增左乘 ⇒ 得到 Qᵀ 的前 n 行 ⇒ Q 反序 ⇒ 残差判据炸
 *      （2×2 退化数据会掩盖它 ⇒ 白盒残差判据必须用 n ≥ 3 的数据集）。
 *
 *      **求解暂存在因子里**（长度 max(m,n)；与 `DenseFactor.cpp` 同款）：求解 /
 *      施加类入口**不再分配** ⇒ 失败码集合与冻结头的入口失败矩阵逐条对齐（无
 *      XF_OOM）；「先算完再一次性写回」⇒ 失败时解向量保持调用方原值。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/dense、core/status、core/mem、math/value
 *  导出:   XfDense_QrFactor、XfDense_QrSolve、XfDense_QrApply、XfDense_QrApplyT、
 *          XfDense_QrFactors（层内接缝，不进公共面）
 *  不变量: 失败时除 XF_OVERFLOW 外不出参；因子类入口的输入缓冲逐位不变；
 *          求解类入口的解向量保持调用方原值；R 对角非负、严格下三角逐位 +0.0
 *  线程:   入口不持有跨调用状态（可并发调用；同一 Arena 不可并发）——因子自带
 *          求解暂存 ⇒ 同一因子不可并发使用（契约的「同一 Arena 不可并发」覆盖）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（DENSE-IMPL-QR：4 个 QR 入口的真实实现）
 *============================================================================*/
#include "XF/Linalg/Dense.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"
#include "XF/Math/Value.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

/// QR 因子的**布局定义**（不透明类型 `XfDenseQr` 的唯一定义处）。
///
/// ⚠ 必须在**全局作用域**（不能藏进匿名命名空间）：公共头 `Dense.h` 以
///   `typedef struct XfDenseQr XfDenseQr;` 前向声明 ⇒ 本定义必须是**同一个**
///   类型，否则 `XfDenseQr**` 出参与本定义不兼容（静默的 ABI 灾难）。
struct XfDenseQr {
    uint32_t magic;   ///< kQrMagic（层内自检：防��把别的对象当因子用）
    int64_t  m;       ///< 行数（Q 的行数；R 的行数上限）
    int64_t  n;       ///< 列数（Q 的列数 = R 的阶数）
    XfScalar* q;      ///< m×n 瘦形 Q（行主序；步距 n；对角非负口径的 Q）
    XfScalar* r;      ///< n×n 上三角 R（行主序；步距 n；对角非负；严格下三角 +0.0）
    XfScalar* work;   ///< 求解/施加暂存（长度 max(m,n)；**不改变因子的数值内容**）
};

namespace {

// ── 常量 ──────────────────────────────────────────────────────────────────

/// QR 因子魔数（"QRFX"）：层内自检用。
constexpr uint32_t kQrMagic = 0x51524658u;

/// 机器精度 ε = 2⁻⁵²（秩判据常数；D-10 裁定 53）。
constexpr double kQrEps = 2.220446049250313e-16;

// ── 数值内核 ──────────────────────────────────────────────────────────────

/// 字节数计算（带溢出保护）：count 项 × sizeof(XfScalar)。
/// @return false = 字节数溢出 size_t（调用方报 XF_OOM：**不静默截断**）。
bool ByteCount(size_t count, size_t* bytes)
{
    if (count > SIZE_MAX / sizeof(XfScalar)) {
        return false;
    }
    *bytes = count * sizeof(XfScalar);
    return true;
}

/// 反射子存储的**紧凑偏移**：第 k 个反射子（长度 m−k）紧接第 k−1 个之后。
///
/// ⚠ **不能按「行步距 n」排布**：反射子 k 的长度是 `m−k`，当 `m > n` 时
///   `m−k > n` ⇒ 相邻两行**重叠** ⇒ 反射子被踩坏（表现为「瘦形 Q 不正交」，
///   而 R 仍然正确——**方阵数据会掩盖这个 bug**，非方阵才暴露）。
///   ⇒ 紧凑排布的总量 = `n·m − n(n−1)/2`（≤ n·m ✓）。
inline int64_t ReflectorOffset(int64_t k, int64_t m)
{
    return k * m - (k * (k - 1)) / 2;
}

/// Householder 消元（就地）：`w` 由 A 的副本变成**上三角部分**。
///
/// @param[in,out] w    m×n 工作阵（行主序，步距 n）：入 = A 的副本，出 = 上三角部分
/// @param[out]    vbuf 反射子存储（**紧凑排布**，见 `ReflectorOffset`）
/// @note **反射子的符号取同规则**：`alpha = −‖x‖`（x[0] ≥ 0）否则 `+‖x‖`
///   ⇒ v = x − alpha·e0 **无抵消**（首个非零分量为正），且同一输入两次分解
///   **逐位相同**（DC-50）。
/// @note **对角线保留计算值**（不覆写成 alpha）：与 LAPACK `dgeqrf` 同款，也与
///   判据 oracle 的算术路径一致；秩判据读的就是这批值。
void HouseholderReduce(XfScalar* w, int64_t m, int64_t n, XfScalar* vbuf)
{
    for (int64_t k = 0; k < n; ++k) {
        const int64_t off = ReflectorOffset(k, m);
        // ‖x‖（x = w[k..m−1][k]）：朴素平方和（与 `XfDense_Nrm2` 同口径）
        double nx2 = 0.0;
        for (int64_t i = k; i < m; ++i) {
            const double t = w[i * n + k];
            nx2 += t * t;
        }
        const double nx = std::sqrt(nx2);
        if (!(nx > 0.0)) {
            // 该列已为零 ⇒ 无需反射（H_k = I）；vbuf 该段留 0 供上层识别
            for (int64_t t = 0; t < m - k; ++t) {
                vbuf[off + t] = 0.0;
            }
            for (int64_t i = k + 1; i < m; ++i) {
                w[i * n + k] = 0.0;   // 显式 +0.0（输入可能是 −0.0）
            }
            continue;
        }
        // alpha 与 x[0] 反号 ⇒ v = x − alpha·e0 无抵消
        const double alpha = (w[k * n + k] >= 0.0) ? -nx : nx;
        vbuf[off] = w[k * n + k] - alpha;
        for (int64_t t = 1; t < m - k; ++t) {
            vbuf[off + t] = w[(k + t) * n + k];
        }
        double vn2 = 0.0;
        for (int64_t t = 0; t < m - k; ++t) {
            const double s = vbuf[off + t];
            vn2 += s * s;
        }
        const double vn = std::sqrt(vn2);
        for (int64_t t = 0; t < m - k; ++t) {
            vbuf[off + t] /= vn;
        }
        // 施加 H = I − 2vvᵀ 到列 k..n−1
        for (int64_t j = k; j < n; ++j) {
            double s = 0.0;
            for (int64_t i = k; i < m; ++i) {
                s += vbuf[off + (i - k)] * w[i * n + j];
            }
            for (int64_t i = k; i < m; ++i) {
                w[i * n + j] -= 2.0 * s * vbuf[off + (i - k)];
            }
        }
        // **显式清零严格下三角**（逐位 +0.0，不是"很小"）
        for (int64_t i = k + 1; i < m; ++i) {
            w[i * n + k] = 0.0;
        }
    }
}

/// 从上三角工作阵提取 R（n×n），并**显式**把严格下三角写成 `+0.0`。
///
/// ⚠ 清零范围**只能是 `i > j`**：写成 `i >= j` 会把对角线也清掉 ⇒ 秩判据读到
///   的是一排 0 ⇒ **任何**输入都被判成秩亏 ⇒ 判定全变。
void ExtractR(const XfScalar* w, int64_t n, XfScalar* r)
{
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            r[i * n + j] = (i <= j) ? w[i * n + j] : 0.0;
        }
    }
}

/// 形成瘦形 Q（m×n）：`B = [I_n; 0]`，**自 k = n−1 递减到 0** 依次左乘 H_k。
///
/// @param[in]  vbuf 反射子存储（**紧凑排布**，见 `ReflectorOffset`）
/// @param[out] q    瘦形 Q（m×n；行主序；步距 n）
///
/// ⚠ **方向**：R = H_{n−1}⋯H_0·A ⇒ A = (H_0⋯H_{n−1})·R ⇒ `Q = H_0⋯H_{n−1}`。
///   左乘的**最右**因子最先作用 ⇒ 必须**递减**施加（k = n−1 → 0）。
///   ⚠ 若递增施加 ⇒ 得到 `Qᵀ` 的前 n 行 ⇒ Q 反序 ⇒ `A ≠ Q·R`（残差判据炸）。
///   2×2 退化数据会掩盖这个 bug ⇒ 判据必须用 n ≥ 3 的数据集。
void FormThinQ(const XfScalar* vbuf, int64_t m, int64_t n, XfScalar* q)
{
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            q[i * n + j] = (i == j) ? 1.0 : 0.0;
        }
    }
    for (int64_t k = n - 1; k >= 0; --k) {
        const int64_t off = ReflectorOffset(k, m);
        if (vbuf[off] == 0.0) {
            continue;   // 该列无反射（H_k = I）
        }
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t i = k; i < m; ++i) {
                s += vbuf[off + (i - k)] * q[i * n + j];
            }
            for (int64_t i = k; i < m; ++i) {
                q[i * n + j] -= 2.0 * s * vbuf[off + (i - k)];
            }
        }
    }
}

/// R 对角非负化：`R[k][k] < 0` ⇒ 翻 R 的第 k 行与 Q 的第 k 列。
///
/// ⚠ **只翻上三角（j >= k）**：① 保持 `A = Q·R`（行与列同号翻转 ⇒ 乘积不变）；
///   ② 严格下三角已显式清零为 `+0.0`，整行取反会把它变成 `−0.0` ⇒
///   「严格下三角**逐位**为 0.0」这条白盒判据就红了。
/// ⚠ **零对角取 `+0.0`**：`-0.0 < 0.0` 为假 ⇒ 不触发翻转 ⇒ 须显式规范化
///   （DCW-08：「零则取 +0.0」）。
void NormalizeSigns(XfScalar* q, int64_t m, int64_t n, XfScalar* r)
{
    for (int64_t k = 0; k < n; ++k) {
        if (r[k * n + k] < 0.0) {
            for (int64_t j = k; j < n; ++j) {
                r[k * n + j] = -r[k * n + j];
            }
            for (int64_t i = 0; i < m; ++i) {
                q[i * n + k] = -q[i * n + k];
            }
        }
        if (r[k * n + k] == 0.0) {
            r[k * n + k] = 0.0;   // 零对角规范成 **+0.0**（不是 −0.0）
        }
    }
}

}  // namespace

extern "C" {

/// @brief 稠密 QR 分解（Householder；因子不透明；R 对角非负）。
/// @param[in]  arena 工作缓冲作用域（**不可为 NULL**；配额不足返回 XF_OOM）。
/// @param[in]  m     矩阵行数（>= 0）。
/// @param[in]  n     矩阵列数（>= 0；须 <= m，否则欠定 ⇒ `XF_LINALG_SHAPE`）。
/// @param[in]  a     矩阵元素（行主序；m×n；lda >= n；**只读**）。
/// @param[in]  lda   行间距（元素数；>= n）。
/// @param[out] out   因子句柄（**不透明**；成功时非 NULL；失败时不写出参）。
/// @return XF_OK；参数非法（NULL / 负维数 / 维数越界 / lda 不足）返回
///         XF_BAD_PARAM；**欠定**（m < n）返回 `XF_LINALG_SHAPE`；**秩亏**返回
///         `XF_LINALG_SINGULAR`；Arena 配额不足返回 XF_OOM；输入含非有限值返回
///         XF_OVERFLOW。
/// @note **输入缓冲 `a` 逐位不变**：本入口**不**就地分解（因子是 Arena 里的
///       副本）⇒ 失败时 `a` 逐位不变。
/// @note **秩判据**：`min_i |R_ii| ≤ rankTol`，`rankTol = min(m,n)·ε·‖A‖max`
///       （ε = 2⁻⁵²）——**不做 SVD、不用 Gram**（D-10 裁定 53）。
/// @note **零维（m == 0 或 n == 0）**：返回 XF_OK，因子句柄表示**空因子**。
/// @note **确定性**：反射子符号取同规则 ⇒ 同一输入两次分解**逐位相同**。
XfStatus XfDense_QrFactor(XfArena* arena, int64_t m, int64_t n, const XfScalar* a,
                          int64_t lda, XfDenseQr** out)
{
    // ── 参数校验（次序即契约：先「参数本身非法」，再「形状」）────────────
    if (arena == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (m < 0 || n < 0) {
        return XF_BAD_PARAM;
    }
    if (m > INT32_MAX || n > INT32_MAX) {
        return XF_BAD_PARAM;   // 维数上界（D-10 裁定 54）：不静默截断
    }
    if (a == nullptr) {
        return XF_BAD_PARAM;
    }
    if (lda < n) {
        return XF_BAD_PARAM;
    }
    if (m < n) {
        return XF_LINALG_SHAPE;   // 欠定：最小二乘解不唯一（形状问题）
    }

    // ── 零维：空因子（不是错误）─────────────────────────────────────────
    //    ⚠ q/r/work 各给 **1 个占位元素** ⇒ 层内接缝取到的指针**恒非 NULL**
    //      （与 `DenseFactor.cpp` 同款：接缝返回空指针是经典的崩溃源）。
    if (m == 0 || n == 0) {
        void* raw = nullptr;
        XfStatus st = XfArena_Calloc(arena, sizeof(XfDenseQr), &raw);
        if (st != XF_OK) {
            return st;   // XF_OOM
        }
        XfDenseQr* f = static_cast<XfDenseQr*>(raw);
        f->magic = kQrMagic;
        f->m = m;
        f->n = n;
        f->q = nullptr;
        f->r = nullptr;
        f->work = nullptr;
        void* ph = nullptr;
        st = XfArena_Calloc(arena, sizeof(XfScalar), &ph);
        if (st != XF_OK) {
            return st;
        }
        f->q = static_cast<XfScalar*>(ph);
        st = XfArena_Calloc(arena, sizeof(XfScalar), &ph);
        if (st != XF_OK) {
            return st;
        }
        f->r = static_cast<XfScalar*>(ph);
        // ⚠ **work 必须给 `max(m,n)` 项**（D-10 裁定 36）：`XfDense_QrApply` 在
        //   **m>0、n==0**（m×0 瘦形 Q）时会写 `work[0..m-1]`（每项恒为 0.0），
        //   `XfDense_QrApplyT` 在 **m==0、n>0** 时会写 `work[0..n-1]` ⇒ 若只给
        //   1 个占位元素，**m≥2 / n≥2 时越界写进 Arena 尾部**（静默数据破坏）。
        //   ⚠ 这是**真实缺陷**（由 DENSE-TRANS-REV4 批次实测报出，负责人复核确认）。
        const int64_t workCount = (m > n) ? m : n;
        const size_t workBytes = sizeof(XfScalar) * static_cast<size_t>(workCount > 0 ? workCount : 1);
        st = XfArena_Calloc(arena, workBytes, &ph);
        if (st != XF_OK) {
            return st;
        }
        f->work = static_cast<XfScalar*>(ph);
        *out = f;
        return XF_OK;
    }

    // ── 尺寸与字节数（**溢出保护先于任何内存访问**）──────────────────────
    const size_t qCount = static_cast<size_t>(m) * static_cast<size_t>(n);
    const size_t rCount = static_cast<size_t>(n) * static_cast<size_t>(n);
    // 反射子暂存（紧凑排布）：n·m − n(n−1)/2 项
    const size_t vCount = static_cast<size_t>(ReflectorOffset(n, m));
    // 求解/施加暂存：max(m,n) 项（因子自带 ⇒ 求解/施加入口**不再分配**）
    const size_t wCount = static_cast<size_t>(m > n ? m : n);
    size_t qBytes = 0;
    size_t rBytes = 0;
    size_t vBytes = 0;
    size_t wBytes = 0;
    if (!ByteCount(qCount, &qBytes) || !ByteCount(rCount, &rBytes) ||
        !ByteCount(vCount, &vBytes) || !ByteCount(wCount, &wBytes)) {
        return XF_OOM;   // 维数合法但字节数溢出：装不下 ⇒ 配额不足（不截断）
    }

    // ── 输入的有限性与 ‖A‖max（秩判据的阈值要用）──────────────────────
    double amax = 0.0;
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            const double t = static_cast<double>(a[i * lda + j]);
            if (!std::isfinite(t)) {
                return XF_OVERFLOW;   // 出参不写
            }
            const double at = std::fabs(t);
            if (at > amax) {
                amax = at;
            }
        }
    }

    // ── Arena 分配（因子住在调用方的 Arena 里；本族**无 Destroy 入口**）──
    void* raw = nullptr;
    XfStatus st = XfArena_Calloc(arena, sizeof(XfDenseQr), &raw);
    if (st != XF_OK) {
        return st;
    }
    XfDenseQr* f = static_cast<XfDenseQr*>(raw);
    f->magic = kQrMagic;
    f->m = m;
    f->n = n;
    f->q = nullptr;
    f->r = nullptr;
    f->work = nullptr;

    void* qRaw = nullptr;
    st = XfArena_Alloc(arena, qBytes, &qRaw);
    if (st != XF_OK) {
        return st;   // 失败不回收（Arena 只支持整体释放）
    }
    f->q = static_cast<XfScalar*>(qRaw);

    void* rRaw = nullptr;
    st = XfArena_Alloc(arena, rBytes, &rRaw);
    if (st != XF_OK) {
        return st;
    }
    f->r = static_cast<XfScalar*>(rRaw);

    void* wRaw = nullptr;
    st = XfArena_Alloc(arena, wBytes, &wRaw);   // 求解/施加暂存（因子自带）
    if (st != XF_OK) {
        return st;
    }
    f->work = static_cast<XfScalar*>(wRaw);

    void* vRaw = nullptr;
    st = XfArena_Alloc(arena, vBytes, &vRaw);   // 反射子暂存（紧凑排布）
    if (st != XF_OK) {
        return st;
    }
    XfScalar* vbuf = static_cast<XfScalar*>(vRaw);

    // ── 分解：工作阵 = Q 的存储（先当上三角工作阵用，再改写成 Q）────────
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            f->q[i * n + j] = a[i * lda + j];   // 拷贝（输入缓冲逐位不变）
        }
    }
    HouseholderReduce(f->q, m, n, vbuf);
    ExtractR(f->q, n, f->r);      // R 先取出来（严格下三角显式 +0.0）
    FormThinQ(vbuf, m, n, f->q);  // 再用同一块缓冲改写成瘦形 Q
    NormalizeSigns(f->q, m, n, f->r);

    // ── 结果的有限性（消元过程可能溢出 ⇒ XF_OVERFLOW）──────────────────
    for (int64_t i = 0; i < m; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (!std::isfinite(static_cast<double>(f->q[i * n + j]))) {
                return XF_OVERFLOW;
            }
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (!std::isfinite(static_cast<double>(f->r[i * n + j]))) {
                return XF_OVERFLOW;
            }
        }
    }

    // ── 秩判据（读**规范化后**的 R 对角线：判的与暴露给调用方的是同一份）──
    //    `min_i |R_ii| ≤ rankTol` ⇒ 秩亏 ⇒ XF_LINALG_SINGULAR（不用出参表达秩）
    const double rankTol = static_cast<double>(n) * kQrEps * amax;   // min(m,n) = n
    double minDiag = 0.0;
    bool first = true;
    for (int64_t i = 0; i < n; ++i) {
        const double d = std::fabs(static_cast<double>(f->r[i * n + i]));
        if (first || d < minDiag) {
            minDiag = d;
            first = false;
        }
    }
    if (minDiag <= rankTol) {
        return XF_LINALG_SINGULAR;   // 秩亏：不产生因子（**不出参**）
    }

    *out = f;
    return XF_OK;
}

/// @brief 用 QR 因子求**最小二乘**解：解 `R x = Qᵀ b`。
/// @param[in]  qr QR 因子句柄（**只读**；由 `XfDense_QrFactor` 产出）。
/// @param[in]  n  未知数个数（须与因子列数一致，否则 `XF_LINALG_SHAPE`）。
/// @param[in]  b  右端向量（长度须 >= m；**只读**）。
/// @param[out] x  解向量（长度须 >= n；**就地写**；失败时保持调用方原值）。
/// @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`n` 与因子列数
///         不符返回 `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
/// @note **超定（m > n）**：返回最小二乘解（**不**检查残差是否够小——由调用方
///       用残差自判）。
/// @note **失败时 `x` 保持调用方原值**（不清零）：先算完再一次性写回。
XfStatus XfDense_QrSolve(const XfDenseQr* qr, int64_t n, const XfScalar* b, XfScalar* x)
{
    if (qr == nullptr || b == nullptr || x == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n < 0 || n > INT32_MAX) {
        return XF_BAD_PARAM;   // 维数上界（裁定 54）：不静默截断
    }
    if (qr->magic != kQrMagic) {
        return XF_BAD_PARAM;
    }
    if (n != qr->n) {
        return XF_LINALG_SHAPE;
    }
    const int64_t m = qr->m;
    for (int64_t i = 0; i < m; ++i) {
        if (!std::isfinite(static_cast<double>(b[i]))) {
            return XF_OVERFLOW;   // x 不写
        }
    }
    if (n == 0) {
        return XF_OK;   // 零维：x 无元素可写（逐位不变）
    }

    // 暂存在因子里（长度 max(m,n) ≥ n）⇒ **本入口不再分配** ⇒ 失败码集合
    // 与冻结头的入口失败矩阵逐条对齐（无 XF_OOM）。
    XfScalar* work = qr->work;
    // y = Qᵀ b（按下标升序串行折叠 ⇒ 逐位可复现）
    for (int64_t j = 0; j < n; ++j) {
        double s = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            s += static_cast<double>(qr->q[i * n + j]) * static_cast<double>(b[i]);
        }
        work[j] = s;
    }
    // 回代：R x = y（R 对角非零——因子已过秩判据）
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = work[i];
        for (int64_t k = i + 1; k < n; ++k) {
            s -= static_cast<double>(qr->r[i * n + k]) * work[k];
        }
        const double d = static_cast<double>(qr->r[i * n + i]);
        if (d == 0.0) {
            return XF_LINALG_SINGULAR;   // 不可达（秩亏的因子不会产出）
        }
        const double xi = s / d;
        if (!std::isfinite(xi)) {
            return XF_OVERFLOW;   // x 不写
        }
        work[i] = xi;
    }
    for (int64_t i = 0; i < n; ++i) {
        x[i] = work[i];
    }
    return XF_OK;
}

/// @brief 正交施加上行：y ← Q·x（Q 为 m×n 瘦形正交阵）。
/// @param[in]  qr QR 因子句柄（**只读**）。
/// @param[in]  m  行数（须与因子一致，否则 `XF_LINALG_SHAPE`）。
/// @param[in]  n  列数（须与因子一致，否则 `XF_LINALG_SHAPE`）。
/// @param[in]  x  输入向量（长度须 >= n；**只读**）。
/// @param[out] y  输出向量（长度须 >= m；**就地写**；失败时保持调用方原值）。
/// @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`m`/`n` 与因子不符
///         返回 `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
/// @note **公共面能观测到的最强正交性检查**是代理量 `‖Qᵀ(Q·x) − x‖∞`
///       （Q 不可见 ⇒ 公共面拿不到 Q）——可用本入口 + `XfDense_QrApplyT` 构造。
/// @note **别名安全**：`x` 与 `y` 可以是同一块缓冲（先算进暂存再一次性写回）。
XfStatus XfDense_QrApply(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x,
                         XfScalar* y)
{
    if (qr == nullptr || x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    if (m < 0 || n < 0 || m > INT32_MAX || n > INT32_MAX) {
        return XF_BAD_PARAM;   // 维数上界（裁定 54）：不静默截断
    }
    if (qr->magic != kQrMagic) {
        return XF_BAD_PARAM;
    }
    if (m != qr->m || n != qr->n) {
        return XF_LINALG_SHAPE;
    }
    for (int64_t j = 0; j < n; ++j) {
        if (!std::isfinite(static_cast<double>(x[j]))) {
            return XF_OVERFLOW;   // y 不写
        }
    }
    if (m == 0) {
        return XF_OK;   // 零维：y 无元素可写（逐位不变）
    }

    // 暂存在因子里（长度 max(m,n) ≥ m）⇒ 本入口不再分配
    XfScalar* work = qr->work;
    for (int64_t i = 0; i < m; ++i) {
        double s = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            s += static_cast<double>(qr->q[i * n + j]) * static_cast<double>(x[j]);
        }
        if (!std::isfinite(s)) {
            return XF_OVERFLOW;   // y 不写
        }
        work[i] = s;
    }
    for (int64_t i = 0; i < m; ++i) {
        y[i] = work[i];
    }
    return XF_OK;
}

/// @brief 正交施加下行：y ← Qᵀ·x（Q 为 m×n 瘦形正交阵）。
/// @param[in]  qr QR 因子句柄（**只读**）。
/// @param[in]  m  行数（须与因子一致，否则 `XF_LINALG_SHAPE`）。
/// @param[in]  n  列数（须与因子一致，否则 `XF_LINALG_SHAPE`）。
/// @param[in]  x  输入向量（长度须 >= m；**只读**）。
/// @param[out] y  输出向量（长度须 >= n；**就地写**；失败时保持调用方原值）。
/// @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`m`/`n` 与因子不符
///         返回 `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
/// @note **别名安全**：`x` 与 `y` 可以是同一块缓冲（先算进暂存再一次性写回）。
XfStatus XfDense_QrApplyT(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x,
                          XfScalar* y)
{
    if (qr == nullptr || x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    if (m < 0 || n < 0 || m > INT32_MAX || n > INT32_MAX) {
        return XF_BAD_PARAM;   // 维数上界（裁定 54）：不静默截断
    }
    if (qr->magic != kQrMagic) {
        return XF_BAD_PARAM;
    }
    if (m != qr->m || n != qr->n) {
        return XF_LINALG_SHAPE;
    }
    for (int64_t i = 0; i < m; ++i) {
        if (!std::isfinite(static_cast<double>(x[i]))) {
            return XF_OVERFLOW;   // y 不写
        }
    }
    if (n == 0) {
        return XF_OK;   // 零维：y 无元素可写（逐位不变）
    }

    // 暂存在因子里（长度 max(m,n) ≥ n）⇒ 本入口不再分配
    XfScalar* work = qr->work;
    for (int64_t j = 0; j < n; ++j) {
        double s = 0.0;
        for (int64_t i = 0; i < m; ++i) {
            s += static_cast<double>(qr->q[i * n + j]) * static_cast<double>(x[i]);
        }
        if (!std::isfinite(s)) {
            return XF_OVERFLOW;   // y 不写
        }
        work[j] = s;
    }
    for (int64_t j = 0; j < n; ++j) {
        y[j] = work[j];
    }
    return XF_OK;
}

/// @brief 层内接缝：取 QR 因子的瘦形 Q 与上三角 R（**纯指针取值**，无所有权）。
/// @param[in]  qr 因子句柄（`void*` 形态的层内句柄；NULL 非法）。
/// @param[out] m  因子行数（可空）。
/// @param[out] n  因子列数（可空）。
/// @param[out] q  瘦形 Q（m×n，行主序；步距 n；可空）。
/// @param[out] r  上三角 R（n×n，行主序；步距 n；对角非负；严格下三角 +0.0；可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
/// @note **符号与 D-10 裁定 44/55 逐字一致**（层内私有头 `LinalgInternal.h`
///       声明，本文件定义）：`q` 是 m×n 瘦形 Q，`r` 是 n×n 上三角 R。
/// @note 出参可空（各取各的）；**不**写任何调用方缓冲的内容。
XfStatus XfDense_QrFactors(const void* qr, int64_t* m, int64_t* n,
                            const XfScalar** q, const XfScalar** r)
{
    if (qr == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfDenseQr* f = static_cast<const XfDenseQr*>(qr);
    if (f->magic != kQrMagic) {
        return XF_BAD_PARAM;
    }
    if (m != nullptr) {
        *m = f->m;
    }
    if (n != nullptr) {
        *n = f->n;
    }
    if (q != nullptr) {
        *q = f->q;
    }
    if (r != nullptr) {
        *r = f->r;
    }
    return XF_OK;
}

}  // extern "C"
