/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Predicate.cpp
 *  模块:   math（L1） / predicate（精确几何谓词）
 *  职责:   实现 Predicate.h 的 8 个入口：自适应精度（ADA）精确谓词族、带容差
 *          共面判定、四面体有向体积、批量定向与谓词族自检
 *          （`txt/XF/03_数学与数值内核设计.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么不能用浮点直算**：三点定向的行列式相对误差约 ε·cond，当点间距
 *      相差 1e8 倍（大长宽比单元的常态）且近乎共面时，返回的是**错误的符号**
 *      而不是"接近零"。后果是退化四面体在装配阶段被随机地剔除或保留——同一
 *      模型在不同节点上自由度不同，分布式可复现性直接崩。
 *
 *      **差分必须先做误差自由变换**：自适应路径的入口是 `twoDiff` 而非
 *      `adx = ax - dx`——后者是舍入过的双精度数，当成精确值送进 expansion 算术，
 *      "精确性"就只剩输入的舍入位。这是与"看起来很像的实现"的分水岭。
 *
 *      **三层降级**：① 静态滤波（double 直算 + 保守误差界 = 64~262144 倍 ε ×
 *      Σ|单项|，只有 |值| 明确大于界才采信）② 定长 expansion 算术（零堆分配，
 *      工作区全在栈上）③ 容量兜底。⚠ ③ **不向 Arena 申请**：冻结签名没有 arena
 *      形参而内核禁全局可变状态与裸分配，故只能早退 XF_OOM（按非重叠长度界该
 *      路径不可达）。⚠ ① **不用绝对 epsilon**（如 `|det| > 1e-10`）：它与模型
 *      单位绑定，且对大坐标下的合法小行列式毫无意义。
 *
 *      **零容差 ≠ 带容差**：除 `XfPred_Coplanar3D` 外全部返回**零容差的精确符
 *      号**，返回 0 是"精确共面"的结论而非"近似共面"。
 *
 *      **自检是自证手段**：真值由**精确 128 位整数算术**给出（纯整数、与浮点
 *      路径无关），样例覆盖随机 / 精确共面 / 近退化 / 量级悬殊 / 精确在球面。
 *      ⚠ **真值越界即无效，不是"近似"**：越界的真值符号是垃圾，拿它对拍会把
 *      **正确**的实现判成缺陷（族 5 曾栽在这里）。故每个真值量都自带"有效
 *      性"标记，自检见到无效真值一律记失败，**绝不静默截断**——这正是族 5
 *      缩放指数限在 [0,28] 的意义所在。
 *------------------------------------------------------------------------------
 *  依赖:   math/predicate、core/diag（include/XF/Math/Predicate.h）
 *  导出:   XfPred_Orient2D、XfPred_Orient3D、XfPred_InCircle、XfPred_InSphere、
 *          XfPred_Coplanar3D、XfPred_VolumeSign、XfPred_Orient3DArray、
 *          XfPred_SelfTest
 *  不变量: 出参符号恒为 -1/0/+1；任一输入含非有限值返回 XF_BAD_PARAM 且不写
 *          符号；除容量兜底（XF_OOM）外零堆分配；无文件作用域可变状态
 *  线程:   immutable（纯函数，仅栈上工作区；无共享状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现接口先行批次 B3 的 L1 精确谓词契约（替换 Stub.cpp）
 *      2026-10-19  rev2  修三处真实缺陷：insphere 自适应核的 4×4 余子式符号
 *                        （前两项反号，精确在球面上的点得 ±1 而非 0）；
 *                        VolumeSign 的 vol6 符号（被抹成恒非负，交换顶点不变号）；
 *                        VolumeSign 的 hMin 归一化常数（√(3/2) → √6，使契约参照系
 *                        "1 = 正四面体"与规范单元 = 1 同时成立）；并把自检族 5 的
 *                        缩放指数限在 [0,28]，此前越界导致样例真值被截断（假阳性）
 *      2026-10-19  rev3  修自检**真值算术**的静默截断：`mul3s` 只把中间积 b·c
 *                        的低 64 位乘上 |a|，|b·c| ≥ 2^64 时（族 5 的量级悬殊
 *                        有 87/400 与 103/400 个样本）高位被丢弃 ⇒ 真值符号与
 *                        真实值相反 ⇒ 自检拿**无效真值**对拍，把**正确**的
 *                        实现判成缺陷（bad = 17/28）。改用完整的 192 位中间积
 *                        （`mul128by64`），并给 128 位量加**有效性**标记：真值
 *                        越界即判无效、由自检记失败，绝不静默截断。同时修
 *                        `mulI128`（漏 ahi·blo 一项、把 alo·bhi 的高字当成进位），
 *                        并更正 `cross2` 的注释（语义是 p·s − q·r，不是 p·q − r·s）
 *============================================================================*/
#include "XF/Math/Predicate.h"

#include "XF/Core/Diag.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {

// ═══════════════════════════════════════════════════════════════════════════
//  第一部分：误差自由变换与 expansion 算术（ADA 的全部地基）
// ═══════════════════════════════════════════════════════════════════════════

/// 单位舍入误差 u = DBL_EPSILON / 2（正确舍入下逐次舍入 ≤ u）
constexpr double kU = 1.1102230246251565e-16;

/// 内层缓冲容量（**定长、栈上**）。
/// ⚠ 头文件的 XF_PRED_EXPANSION_MAX = 192 是 insphere **结果**的最坏长度
///   （Shewchuk 的论证与实测）；通用算子的中间量界更松，故内层缓冲取 256。
///   该值只决定"容量兜底"何时触发，不影响正确性。
constexpr int32_t kCapMinor = 32;      ///< 2×2 子式（界 ≤ 6）
constexpr int32_t kCapDet3 = 48;       ///< 3×3 行列式（界 ≤ 21）
constexpr int32_t kCapQuad = 64;       ///< 四次量（界 ≤ 29）
constexpr int32_t kCapAcc = 256;       ///< 累加器（insphere 终项和，界 ≤ 116）

/// 有限性判据（内部名，避免重复导出 Value.h 的公开符号）
inline bool pfin(double v)
{
    return (v == v && v <= 1.7976931348623157e308 && v >= -1.7976931348623157e308);
}

/// 观测自适应层的实际 expansion 深度（自检用；可空）
void noteLen(int32_t* maxElen, int32_t len)
{
    if (maxElen != nullptr && len > *maxElen) {
        *maxElen = len;
    }
}

/// 无误差和：a+b = x+y 精确成立
void twoSum(double a, double b, double* x, double* y)
{
    const double s = a + b;
    const double bb = s - a;
    *x = s;
    *y = (a - (s - bb)) + (b - bb);
}

/// 无误差差：a−b = x+y 精确成立
void twoDiff(double a, double b, double* x, double* y)
{
    const double s = a - b;
    const double bb = s - a;
    *x = s;
    *y = (a - (s - bb)) + (-b - bb);
}

/// Dekker 拆分：a = hi+lo，|hi| 与 |lo| 量级相差约 2^27
void splitDekker(double a, double* hi, double* lo)
{
    const double c = 134217729.0 * a;       // 2^27 + 1
    const double ah = c - (c - a);
    *hi = ah;
    *lo = a - ah;
}

/// 无误差积：a·b = x+y 精确成立（要求乘积不溢出、不因下溢丢位）
void twoProduct(double a, double b, double* x, double* y)
{
    const double p = a * b;
    double ah = 0.0;
    double al = 0.0;
    double bh = 0.0;
    double bl = 0.0;
    splitDekker(a, &ah, &al);
    splitDekker(b, &bh, &bl);
    *x = p;
    *y = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
}

/// expansion 求和（零消除）：h = e + sign·f。
///
/// @note **必须按幅值从小到大归约**：直接把两个 expansion 拼接得到的数组不是
///       合法 expansion（指数不再递增、可能重叠），此时"取最粗非零项定号"会给
///       出**错误符号**——这是本层最隐蔽的一类错，故归约写在这里而不是内联。
/// @return 输出长度；**-1 表示超出容量**（容量兜底）。
int32_t expSumSign(const double* e, int32_t elen, const double* f, int32_t flen,
                   int32_t sign, double* h, int32_t hcap)
{
    int32_t ei = 0;
    int32_t fi = 0;
    int32_t hi = 0;
    while (ei < elen && e[ei] == 0.0) {
        ei += 1;
    }
    while (fi < flen && f[fi] == 0.0) {
        fi += 1;
    }
    if (ei >= elen && fi >= flen) {
        return 0;
    }
    double Q = 0.0;
    if (ei < elen) {
        Q = e[ei];
        ei += 1;
    } else {
        Q = static_cast<double>(sign) * f[fi];
        fi += 1;
    }
    while (ei < elen && fi < flen) {
        double q = 0.0;
        double next = 0.0;
        if (std::fabs(static_cast<double>(sign) * f[fi]) > std::fabs(e[ei])) {
            twoSum(Q, e[ei], &q, &next);
            ei += 1;
        } else {
            twoSum(Q, static_cast<double>(sign) * f[fi], &q, &next);
            fi += 1;
        }
        if (q != 0.0) {
            if (hi >= hcap) {
                return -1;
            }
            h[hi] = q;
            hi += 1;
        }
        Q = next;
    }
    while (ei < elen) {
        double q = 0.0;
        double next = 0.0;
        twoSum(Q, e[ei], &q, &next);
        ei += 1;
        if (q != 0.0) {
            if (hi >= hcap) {
                return -1;
            }
            h[hi] = q;
            hi += 1;
        }
        Q = next;
    }
    while (fi < flen) {
        double q = 0.0;
        double next = 0.0;
        twoSum(Q, static_cast<double>(sign) * f[fi], &q, &next);
        fi += 1;
        if (q != 0.0) {
            if (hi >= hcap) {
                return -1;
            }
            h[hi] = q;
            hi += 1;
        }
        Q = next;
    }
    if (Q != 0.0 || hi == 0) {
        if (hi >= hcap) {
            return -1;
        }
        h[hi] = Q;
        hi += 1;
    }
    return hi;
}

/// expansion 逐项乘法：h = e ⊗ f。
///
/// @note 把乘积展开为 Σᵢⱼ twoProduct(eᵢ,fⱼ) 后逐项并入累加器。代价高于
///       Shewchuk 的手工调度版本（他按特殊结构排 flops），但**正确性一眼可审**；
///       而自适应路径是罕见路径，热路径由第一层静态滤波承担。
/// @note 零消除的求和会合并同量级分量，故结果满足非重叠长度界 elen+flen−1。
/// @note 栈开销：两个 kCapAcc 缓冲（约 4 KB），函数返回即释放。
int32_t expMul(const double* e, int32_t elen, const double* f, int32_t flen,
               double* h, int32_t hcap)
{
    if (elen == 0 || flen == 0) {
        return 0;
    }
    double buf0[kCapAcc];
    double buf1[kCapAcc];
    double* accA = buf0;
    double* accB = buf1;
    int32_t alen = 0;
    for (int32_t i = 0; i < elen; ++i) {
        if (e[i] == 0.0) {
            continue;
        }
        for (int32_t j = 0; j < flen; ++j) {
            if (f[j] == 0.0) {
                continue;
            }
            double p1 = 0.0;
            double p0 = 0.0;
            twoProduct(e[i], f[j], &p1, &p0);
            // NOTE both components must be accumulated: p0 is the rounding
            // residual, i.e. the LOW-order bits. Summing p1 alone discards the
            // error and the "exact" path degenerates to plain float arithmetic.
            const double pe[2] = {p0, p1};      // ascending magnitude
            const int32_t n = expSumSign(accA, alen, pe, 2, 1, accB, kCapAcc);
            if (n < 0) {
                return -1;
            }
            alen = n;
            double* tmp = accA;
            accA = accB;
            accB = tmp;
        }
    }
    if (alen > hcap) {
        return -1;
    }
    for (int32_t i = 0; i < alen; ++i) {
        h[i] = accA[i];
    }
    return alen;
}

/// expansion 的符号：末位非零分量定号；全零 → 0。
///
/// @note 依据：expansion 非重叠 ⇒ 任一分量量级严格大于其后全部分量之和，
///       故整个和的符号等于末位分量的符号。
int32_t expSign(const double* e, int32_t elen)
{
    for (int32_t i = elen - 1; i >= 0; --i) {
        if (e[i] > 0.0) {
            return 1;
        }
        if (e[i] < 0.0) {
            return -1;
        }
    }
    return 0;
}

// ═══════════════════════════════════════════════════════════════════════════
//  第二部分：各谓词的自适应核
// ═══════════════════════════════════════════════════════════════════════════

/// orient2d 自适应核：sign((a−c) × (b−c))
/// @return 符号（-1/0/+1）或负的状态码。
int32_t orient2dAdaptive(const double a[2], const double b[2], const double c[2],
                         int32_t* maxElen)
{
    double adx[2];
    double ady[2];
    double bdx[2];
    double bdy[2];
    twoDiff(a[0], c[0], &adx[1], &adx[0]);
    twoDiff(a[1], c[1], &ady[1], &ady[0]);
    twoDiff(b[0], c[0], &bdx[1], &bdx[0]);
    twoDiff(b[1], c[1], &bdy[1], &bdy[0]);

    double dl[kCapMinor];
    double dr[kCapMinor];
    const int32_t lnl = expMul(adx, 2, bdy, 2, dl, kCapMinor);
    const int32_t lnr = expMul(ady, 2, bdx, 2, dr, kCapMinor);
    if (lnl < 0 || lnr < 0) {
        return XF_OOM;
    }
    double det[kCapMinor];
    const int32_t lend = expSumSign(dl, lnl, dr, lnr, -1, det, kCapMinor);
    if (lend < 0) {
        return XF_OOM;
    }
    noteLen(maxElen, lend);
    return expSign(det, lend);
}

/// 2×2 子式：out = p·s − q·r（各分量为 2 元素差分 expansion）
/// @note ⚠ **实参配对是 (p, q, r, s) ⇒ p·s − q·r**，不是 "p·q − r·s"（2026-10-19
///       更正：此前本注释写的是 p·q − r·s，与实现不符，误导了后续维护者）。
/// @return 长度或 -1（超容量）
int32_t cross2(const double* p, const double* q, const double* r,
               const double* s, double* out, int32_t cap)
{
    double t1[kCapMinor];
    double t2[kCapMinor];
    const int32_t n1 = expMul(p, 2, s, 2, t1, cap);
    const int32_t n2 = expMul(q, 2, r, 2, t2, cap);
    if (n1 < 0 || n2 < 0) {
        return -1;
    }
    return expSumSign(t1, n1, t2, n2, -1, out, cap);
}

/// 3×3 行列式（行向量 u,v,w 的各分量都是 2 元素差分 expansion）：
/// out = u₀·(v₁w₂−v₂w₁) + u₁·(v₂w₀−v₀w₂) + u₂·(v₀w₁−v₁w₀) = u·(v×w)
/// @note 形状约定：**[分量][{低,高}]**，即 u[0] 是 x 分量的 2 元素 expansion。
/// @return 长度或 -1（超容量）
int32_t det3Exp(const double u[3][2], const double v[3][2], const double w[3][2],
                double* out, int32_t cap)
{
    // NOTE the three minors are the components of v x w:
    //   A = v1*w2 - v2*w1, B = v2*w0 - v0*w2, C = v0*w1 - v1*w0.
    // Getting these indices wrong yields a PERMUTED determinant -- still
    // antisymmetric and plausible-looking, but wrong, and it disagrees with
    // the fast path exactly on the coplanar/degenerate inputs.
    //
    // ⚠ **本处的 cofactor 配对与上方公式是一致的，勿改**（2026-10-19 核验记录）：
    //   `cross2(p, q, r, s)` 的语义是 **p·s − q·r**（不是 p·q − r·s），故
    //     cross2(v[1], v[2], w[1], w[2]) = v1·w2 − v2·w1 = A ✓
    //     cross2(v[2], v[0], w[2], w[0]) = v2·w0 − v0·w2 = B ✓
    //     cross2(v[0], v[1], w[0], w[1]) = v0·w1 − v1·w0 = C ✓
    //   代数自验：单位基 u=(1,0,0), v=(0,1,0), w=(0,0,1) ⇒ det = 1（现调用即得 1）。
    //   ⚠ 此前按"p·q − r·s"改写（cross2(x[i], w[j], x[j], w[i])）会得到**错**的
    //   行列式，实测坏数 17 → 80：那是把 cross2 的**注释**误当成了语义。
    //   ⇒ expansion 内核的形状语义也已核验：`expMul(p, 2, q, 2, …)` 的两个 `2`
    //     是**expansion 长度**（差分 expansion = {低, 高} 两个分量），不是分量数；
    //     形状为 [分量][{低,高}]（见 `diffExp3`）。族 5 走自适应核的样本
    //     （|det| ≤ 界，静态滤波不放行）实测与精确真值 400/400 一致。
    //   ⇒ 真正的根因在**真值算术**（`mul3s` 丢弃中间积高位），不在本处。
    double mA[kCapMinor];
    double mB[kCapMinor];
    double mC[kCapMinor];
    const int32_t l01 = cross2(v[1], v[2], w[1], w[2], mA, cap);   // A
    const int32_t l02 = cross2(v[2], v[0], w[2], w[0], mB, cap);   // B
    const int32_t l12 = cross2(v[0], v[1], w[0], w[1], mC, cap);   // C
    if (l01 < 0 || l02 < 0 || l12 < 0) {
        return -1;
    }
    double t0[kCapDet3];
    double t1[kCapDet3];
    double t2[kCapDet3];
    const int32_t a0 = expMul(u[0], 2, mA, l01, t0, cap);
    const int32_t a1 = expMul(u[1], 2, mB, l02, t1, cap);
    const int32_t a2 = expMul(u[2], 2, mC, l12, t2, cap);
    if (a0 < 0 || a1 < 0 || a2 < 0) {
        return -1;
    }
    double s01[kCapDet3];
    const int32_t b01 = expSumSign(t0, a0, t1, a1, 1, s01, cap);
    if (b01 < 0) {
        return -1;
    }
    const int32_t b2 = expSumSign(s01, b01, t2, a2, 1, out, cap);
    if (b2 < 0) {
        return -1;
    }
    return b2;
}

/// 组装"点相对基点"的 2 元素差分 expansion：out[i] = {低, 高}
///
/// @note 形状约定：**[分量][{低,高}]**——out[0]/out[1]/out[2] 分别是 x/y/z 分量，
///       每个分量的两个槽是 {低, 高}。
/// @warning ⚠ **形状必须写成 [3][2] 而不是 [2][3]**：写成 [2][3] 时
///       `out[2][*]` 越界写（把 z 分量写到了相邻栈内存），而 `out[0]`/`out[1]`
///       实际装的是 {x低,y低,z低}/{x高,y高,z高}——自适应路径拿到的
///       "expansion" 完全是别的变量的残片，共面/退化样例的符号随之随机。
///       这类"形状错位"编译器不会报（参数退化为指针），只能靠形状约定自审。
void diffExp3(const double p[3], const double base[3], double out[3][2])
{
    twoDiff(p[0], base[0], &out[0][1], &out[0][0]);
    twoDiff(p[1], base[1], &out[1][1], &out[1][0]);
    twoDiff(p[2], base[2], &out[2][1], &out[2][0]);
}

/// 3 分量平方和 expansion：out = |p|²
/// @note 形状约定：**[分量][{低,高}]**（与 `diffExp3` 一致）
/// @return 长度或 -1
int32_t normSqExp3(const double p[3][2], double* out, int32_t cap)
{
    double x2[kCapQuad];
    double y2[kCapQuad];
    double z2[kCapQuad];
    const int32_t lx = expMul(p[0], 2, p[0], 2, x2, cap);
    const int32_t ly = expMul(p[1], 2, p[1], 2, y2, cap);
    const int32_t lz = expMul(p[2], 2, p[2], 2, z2, cap);
    if (lx < 0 || ly < 0 || lz < 0) {
        return -1;
    }
    double sxy[kCapQuad];
    const int32_t lxy = expSumSign(x2, lx, y2, ly, 1, sxy, cap);
    if (lxy < 0) {
        return -1;
    }
    const int32_t lz2 = expSumSign(sxy, lxy, z2, lz, 1, out, cap);
    if (lz2 < 0) {
        return -1;
    }
    return lz2;
}

/// 2 分量平方和 expansion：out = |p|²（incircle 用）
/// @return 长度或 -1
int32_t normSqExp2(const double p[2][2], double* out, int32_t cap)
{
    double x2[kCapQuad];
    double y2[kCapQuad];
    const int32_t lx = expMul(p[0], 2, p[0], 2, x2, cap);
    const int32_t ly = expMul(p[1], 2, p[1], 2, y2, cap);
    if (lx < 0 || ly < 0) {
        return -1;
    }
    const int32_t lr = expSumSign(x2, lx, y2, ly, 1, out, cap);
    if (lr < 0) {
        return -1;
    }
    return lr;
}

/// orient3d 自适应核。
///
/// @note 符号约定（XF 契约）：**+1 = d 在平面 abc 的法向侧**。经核验
///       det3×3[a−d; b−d; c−d] 与该约定差一个负号，故此处取负。
/// @return 符号（-1/0/+1）或负的状态码。
int32_t orient3dAdaptive(const double a[3], const double b[3], const double c[3],
                         const double d[3], int32_t* maxElen)
{
    double u[3][2];
    double v[3][2];
    double w[3][2];
    diffExp3(a, d, u);
    diffExp3(b, d, v);
    diffExp3(c, d, w);
    double det[kCapDet3];
    const int32_t len = det3Exp(u, v, w, det, kCapDet3);
    if (len < 0) {
        return XF_OOM;
    }
    noteLen(maxElen, len);
    return -expSign(det, len);
}

/// incircle 自适应核：sign(a2·bc + b2·ca + c2·ab)，各量相对 d。
///
/// @note 恒等式（4×4 行列式按最后一列展开）：
///       D = a2·(bdx·cdy − cdx·bdy) + b2·(cdx·ady − adx·cdy)
///         + c2·(adx·bdy − bdx·ady)，其中 a2 = |a−d|² 等。
///       +1 表示 d 在 abc 外接圆内（**要求 abc 逆时针**，调用方负责，XF 不隐式交换）。
int32_t inCircleAdaptive(const double a[2], const double b[2], const double c[2],
                         const double d[2], int32_t* maxElen)
{
    double u[2][2];
    double v[2][2];
    double w[2][2];
    twoDiff(a[0], d[0], &u[0][1], &u[0][0]);
    twoDiff(a[1], d[1], &u[1][1], &u[1][0]);
    twoDiff(b[0], d[0], &v[0][1], &v[0][0]);
    twoDiff(b[1], d[1], &v[1][1], &v[1][0]);
    twoDiff(c[0], d[0], &w[0][1], &w[0][0]);
    twoDiff(c[1], d[1], &w[1][1], &w[1][0]);

    double a2[kCapQuad];
    double b2[kCapQuad];
    double c2[kCapQuad];
    const int32_t la2 = normSqExp2(u, a2, kCapQuad);
    const int32_t lb2 = normSqExp2(v, b2, kCapQuad);
    const int32_t lc2 = normSqExp2(w, c2, kCapQuad);
    if (la2 < 0 || lb2 < 0 || lc2 < 0) {
        return XF_OOM;
    }
    double bc[kCapMinor];
    double ca[kCapMinor];
    double ab[kCapMinor];
    const int32_t lbc = cross2(v[0], v[1], w[0], w[1], bc, kCapMinor);
    const int32_t lca = cross2(w[0], w[1], u[0], u[1], ca, kCapMinor);
    const int32_t lab = cross2(u[0], u[1], v[0], v[1], ab, kCapMinor);
    if (lbc < 0 || lca < 0 || lab < 0) {
        return XF_OOM;
    }
    double t0[kCapQuad];
    double t1[kCapQuad];
    double t2[kCapQuad];
    const int32_t g0 = expMul(a2, la2, bc, lbc, t0, kCapQuad);
    const int32_t g1 = expMul(b2, lb2, ca, lca, t1, kCapQuad);
    const int32_t g2 = expMul(c2, lc2, ab, lab, t2, kCapQuad);
    if (g0 < 0 || g1 < 0 || g2 < 0) {
        return XF_OOM;
    }
    double s01[kCapQuad];
    const int32_t h01 = expSumSign(t0, g0, t1, g1, 1, s01, kCapQuad);
    if (h01 < 0) {
        return XF_OOM;
    }
    double det[kCapAcc];
    const int32_t len = expSumSign(s01, h01, t2, g2, 1, det, kCapAcc);
    if (len < 0) {
        return XF_OOM;
    }
    noteLen(maxElen, len);
    return expSign(det, len);
}

/// insphere 自适应核。
///
/// @note D = det4×4[[a−e][|a−e|²];[b−e][…];[c−e][…];[d−e][…]]（按最后一列
///       展开：−q_a·M_a + q_b·M_b − q_c·M_c + q_d·M_d，M_i 为其余三向量行列式）。
///       经核验：e 在外接球**内** ⇔ D < 0，故返回 **−sign(D)**。
/// @note 栈开销约 12 KB（8 个 kCapQuad + 3 个 kCapAcc），仅罕见路径到达。
int32_t inSphereAdaptive(const double a[3], const double b[3], const double c[3],
                         const double d[3], const double e[3],
                         int32_t* maxElen)
{
    double pa[3][2];
    double pb[3][2];
    double pc[3][2];
    double pd[3][2];
    diffExp3(a, e, pa);
    diffExp3(b, e, pb);
    diffExp3(c, e, pc);
    diffExp3(d, e, pd);

    double qa[kCapQuad];
    double qb[kCapQuad];
    double qc[kCapQuad];
    double qd[kCapQuad];
    const int32_t lqa = normSqExp3(pa, qa, kCapQuad);
    const int32_t lqb = normSqExp3(pb, qb, kCapQuad);
    const int32_t lqc = normSqExp3(pc, qc, kCapQuad);
    const int32_t lqd = normSqExp3(pd, qd, kCapQuad);
    if (lqa < 0 || lqb < 0 || lqc < 0 || lqd < 0) {
        return XF_OOM;
    }
    double ma[kCapDet3];
    double mb[kCapDet3];
    double mc[kCapDet3];
    double md[kCapDet3];
    const int32_t lma = det3Exp(pb, pc, pd, ma, kCapDet3);
    const int32_t lmb = det3Exp(pa, pc, pd, mb, kCapDet3);
    const int32_t lmc = det3Exp(pa, pb, pd, mc, kCapDet3);
    const int32_t lmd = det3Exp(pa, pb, pc, md, kCapDet3);
    if (lma < 0 || lmb < 0 || lmc < 0 || lmd < 0) {
        return XF_OOM;
    }
    double ta[kCapQuad];
    double tb[kCapQuad];
    double tc[kCapQuad];
    double td[kCapQuad];
    const int32_t ga = expMul(qa, lqa, ma, lma, ta, kCapQuad);
    const int32_t gb = expMul(qb, lqb, mb, lmb, tb, kCapQuad);
    const int32_t gc = expMul(qc, lqc, mc, lmc, tc, kCapQuad);
    const int32_t gd = expMul(qd, lqd, md, lmd, td, kCapQuad);
    if (ga < 0 || gb < 0 || gc < 0 || gd < 0) {
        return XF_OOM;
    }
    // NOTE 按最后一列展开的余子式符号是 (−1)^(i+4)，i = 1..4 ⇒ **−, +, −, +**：
    //   D = −q_a·M_a + q_b·M_b − q_c·M_c + q_d·M_d。
    //   此前写成 ta−tb−tc+td（即 +q_a·M_a−q_b·M_b−q_c·M_c+q_d·M_d），
    //   **前两项的符号反了** ⇒ 首两项不抵消、整体量级错位，
    //   精确落在外接球面上的点会得到 ±1 而不是 0。
    double s0[kCapAcc];
    const int32_t r0 = expSumSign(tb, gb, ta, ga, -1, s0, kCapAcc);
    if (r0 < 0) {
        return XF_OOM;
    }
    double s1[kCapAcc];
    const int32_t r1 = expSumSign(s0, r0, tc, gc, -1, s1, kCapAcc);
    if (r1 < 0) {
        return XF_OOM;
    }
    double det[kCapAcc];
    const int32_t len = expSumSign(s1, r1, td, gd, 1, det, kCapAcc);
    if (len < 0) {
        return XF_OOM;
    }
    noteLen(maxElen, len);
    return -expSign(det, len);
}

// ═══════════════════════════════════════════════════════════════════════════
//  第三部分：自检用的精确整数算术（**与浮点路径完全独立**）
// ═══════════════════════════════════════════════════════════════════════════

/// 带符号 128 位（幅值 + 符号 + 有效性）。
/// ⚠ **不使用 __int128**：它是 GNU 扩展，`-Wpedantic` 下会判红，而 XF 的
///   -Werror 覆盖全部目标；且显式实现让"真值算术"的每一步都可审。
///
/// @note **有效性是自检的一等公民**：真值算术一旦越过 128 位，得到的符号就是
///       **垃圾**（不是"近似"）——拿垃圾真值对拍会把**正确**的实现判成缺陷
///       （族 5 曾栽在这里，见 `mul3s` 的实测记录）。故每个真值量都自带
///       "算得准不准"的标记，由自检据此判失败，**绝不静默截断**。
struct Int128 {
    uint64_t hi;
    uint64_t lo;
    bool neg;
    bool valid;    ///< false = 本量已越过 128 位（真值无效）
};

/// portable 64×64 → 128
void mul64to128(uint64_t a, uint64_t b, uint64_t* hi, uint64_t* lo)
{
    const uint64_t a0 = a & 0xFFFFFFFFu;
    const uint64_t a1 = a >> 32;
    const uint64_t b0 = b & 0xFFFFFFFFu;
    const uint64_t b1 = b >> 32;
    const uint64_t p00 = a0 * b0;
    const uint64_t p01 = a0 * b1;
    const uint64_t p10 = a1 * b0;
    const uint64_t p11 = a1 * b1;
    const uint64_t mid = p10 + (p00 >> 32) + (p01 & 0xFFFFFFFFu);
    *lo = (p00 & 0xFFFFFFFFu) | (mid << 32);
    *hi = p11 + (mid >> 32) + (p01 >> 32);
}

/// 64 位加法（带回传进位）
/// @return true = 溢出（真值越过 2^64）
bool add64(uint64_t a, uint64_t b, uint64_t* r)
{
    const uint64_t s = a + b;
    *r = s;
    return (s < a);
}

/// 幅值加法
/// @return true = 越过 128 位（溢出，真值无效）
bool magAdd(uint64_t ahi, uint64_t alo, uint64_t bhi, uint64_t blo, uint64_t* hi,
            uint64_t* lo)
{
    const uint64_t l = alo + blo;
    const uint64_t carry = (l < alo) ? 1u : 0u;
    *lo = l;
    const uint64_t h = ahi + bhi;
    const uint64_t hc = h + carry;
    *hi = hc;
    return (h < ahi) || (hc < h);
}

/// 幅值减法（要求 |a| ≥ |b|）
void magSub(uint64_t ahi, uint64_t alo, uint64_t bhi, uint64_t blo, uint64_t* hi,
            uint64_t* lo)
{
    const uint64_t l = alo - blo;
    const uint64_t borrow = (alo < blo) ? 1u : 0u;
    *lo = l;
    *hi = ahi - bhi - borrow;
}

/// 两个 int64 相乘
/// @note **恒精确**：|a·b| < 2^128 ⇒ 不存在溢出。
Int128 mulI64(int64_t a, int64_t b)
{
    const uint64_t ua = (a < 0) ? (~static_cast<uint64_t>(a) + 1u)
                                : static_cast<uint64_t>(a);
    const uint64_t ub = (b < 0) ? (~static_cast<uint64_t>(b) + 1u)
                                : static_cast<uint64_t>(b);
    Int128 r{};
    mul64to128(ua, ub, &r.hi, &r.lo);
    r.neg = ((a < 0) != (b < 0));
    r.valid = true;
    return r;
}

/// 128 位无符号幅值 × 64 位乘数 → 192 位（取低 128 位）
///
/// @note x = xhi·2^64 + xlo ⇒ x·m = q1·2^128 + (q0 + p1)·2^64 + p0，其中
///       xlo·m = p1·2^64 + p0、xhi·m = q1·2^64 + q0。
///       **高 64 位是 q0 + p1**（q0 来自 xhi·m 的低字，p1 来自 xlo·m 的高字），
///       两者都要并入；q1 与 (q0+p1) 的进位落在 ≥2^128 ⇒ 真值越界。
/// @return false = 真值越过 128 位
bool mul128by64(uint64_t xhi, uint64_t xlo, uint64_t m, uint64_t* hi, uint64_t* lo)
{
    uint64_t p1 = 0u;
    uint64_t p0 = 0u;
    uint64_t q1 = 0u;
    uint64_t q0 = 0u;
    mul64to128(xlo, m, &p1, &p0);
    mul64to128(xhi, m, &q1, &q0);
    uint64_t h = 0u;
    const bool carry = add64(q0, p1, &h);
    *hi = h;
    *lo = p0;
    return (q1 == 0u) && !carry;
}

/// 128 位 × 128 位（取低 128 位）
///
/// @note 低 128 位 = alo·blo + ((ahi·blo + alo·bhi) mod 2^64)·2^64。
/// @note ⚠ **ahi·blo 一项不可省，且 alo·bhi 的低字才是进位**：此前只算
///       alo·blo + alo·bhi·2^64（还把 alo·bhi 的**高**字当成了进位、低字丢弃）
///       ⇒ 两个操作数的高字非零时结果完全错误。当前自检的两个调用方
///       （incircle / insphere）恰好高字皆为 0，故此前未暴露。
/// @note 超出低 128 位的部分（ahi·bhi、S 的高位、低字相加的进位）一律标记为
///       **无效**，由调用方判失败——静默截断出来的符号是垃圾。
Int128 mulI128(const Int128& a, const Int128& b)
{
    uint64_t h1 = 0u;
    uint64_t l1 = 0u;
    uint64_t h2 = 0u;
    uint64_t l2 = 0u;
    uint64_t h3 = 0u;
    uint64_t l3 = 0u;
    mul64to128(a.lo, b.lo, &h1, &l1);
    mul64to128(a.lo, b.hi, &h2, &l2);
    mul64to128(a.hi, b.lo, &h3, &l3);
    // S = ahi·blo + alo·bhi：低 64 位并入结果的高字，高位溢出
    uint64_t sLow = 0u;
    uint64_t sMid = 0u;
    uint64_t sHigh = 0u;
    const bool c1 = add64(l3, l2, &sLow);
    const bool c2 = add64(h3, h2, &sMid);
    const bool c3 = add64(sMid, (c1 ? 1u : 0u), &sHigh);
    // 结果低 128 位 = (h1, l1) + sLow·2^64
    uint64_t rHi = 0u;
    const bool c4 = add64(h1, sLow, &rHi);
    Int128 r{};
    r.lo = l1;
    r.hi = rHi;
    r.neg = (a.neg != b.neg);
    r.valid = !((a.hi != 0u) && (b.hi != 0u)) && !c2 && !c3 && (sHigh == 0u) && !c4;
    return r;
}

/// 带符号 128 位累加（acc += sign·term）
///
/// @note 有效性**向下传递**：term 无效或本次加法越过 128 位 ⇒ acc 标记为无效。
///       符号在 acc 无效时是垃圾，调用方必须先看 valid。
void accAdd(Int128* acc, const Int128& term, int32_t sign)
{
    Int128 t = term;
    if (sign < 0) {
        t.neg = !t.neg;
    }
    if (t.hi == 0u && t.lo == 0u) {
        acc->valid = acc->valid && t.valid;
        return;
    }
    if (acc->hi == 0u && acc->lo == 0u && acc->neg == false) {
        const bool av = acc->valid;
        *acc = t;
        acc->valid = av && t.valid;
        return;
    }
    if (acc->neg == t.neg) {
        const bool ovf = magAdd(acc->hi, acc->lo, t.hi, t.lo, &acc->hi, &acc->lo);
        acc->valid = acc->valid && t.valid && !ovf;
        return;
    }
    if (acc->hi > t.hi || (acc->hi == t.hi && acc->lo >= t.lo)) {
        magSub(acc->hi, acc->lo, t.hi, t.lo, &acc->hi, &acc->lo);
        acc->valid = acc->valid && t.valid;
        return;
    }
    magSub(t.hi, t.lo, acc->hi, acc->lo, &acc->hi, &acc->lo);
    acc->neg = t.neg;
    acc->valid = acc->valid && t.valid;
}

/// 置零
void zero128(Int128* v)
{
    v->hi = 0u;
    v->lo = 0u;
    v->neg = false;
    v->valid = true;
}

int32_t signOf128(const Int128& v)
{
    if (v.hi == 0u && v.lo == 0u) {
        return 0;
    }
    return v.neg ? -1 : 1;
}

/// 带符号三元乘积 a·b·c 的精确 128 位值
///
/// @note ⚠ **必须用完整的 192 位中间积**（2026-10-19 实测记录，**勿退回旧写法**）：
///       |b·c| 可达 2^80（族 5 的量级悬殊），若只把中间积的**低 64 位**乘上 |a|
///       （旧写法 `mul64to128(bc.lo, ua, …)`），高位被**静默丢弃** ⇒ 该项真值
///       变成垃圾。实测：族 5 中 87/400（seed 20261012）、103/400（seed 777）
///       个样本的 |b·c| ≥ 2^64，其中 17/28 个样本的**真值符号与真实值相反**
///       ⇒ 自检拿无效真值对拍，把**正确**的实现判成缺陷（自检 bad = 17/28）。
/// @note 真值越过 128 位时标记 valid = false（样本无效），**不静默截断**。
Int128 mul3s(int64_t a, int64_t b, int64_t c)
{
    const uint64_t ua = (a < 0) ? (~static_cast<uint64_t>(a) + 1u)
                                : static_cast<uint64_t>(a);
    const Int128 bc = mulI64(b, c);
    uint64_t hi = 0u;
    uint64_t lo = 0u;
    const bool ok = mul128by64(bc.hi, bc.lo, ua, &hi, &lo);
    Int128 r{};
    r.lo = lo;
    r.hi = hi;
    r.neg = bc.neg != (a < 0);
    r.valid = ok;
    return r;
}

/// 真值结果：精确符号 + 可用性。
///
/// @note **符号只在 valid == true 时有意义**：无效 ⇒ 真值算术越界，符号是垃圾。
///       自检必须把"算不出真值"与"实现算错"分开看：前者是**样本构造**失效，
///       后者是实现缺陷——但两者**都要**记进 bad（自检不许放过任何一种）。
struct Truth {
    int32_t sign;    ///< -1/0/+1（valid == false 时无意义）
    bool valid;      ///< false = 真值越过 128 位 ⇒ 该样本无效
};

/// orient2d 真值（精确）：sign((a−c)×(b−c))
Truth exactOrient2D(const int64_t a[2], const int64_t b[2], const int64_t c[2])
{
    Int128 acc{};
    zero128(&acc);
    accAdd(&acc, mulI64(a[0] - c[0], b[1] - c[1]), 1);
    accAdd(&acc, mulI64(a[1] - c[1], b[0] - c[0]), -1);
    Truth r{};
    r.sign = signOf128(acc);
    r.valid = acc.valid;
    return r;
}

/// orient3d 真值（精确）：XF 约定 = −det3×3[a−d; b−d; c−d]
Truth exactOrient3D(const int64_t a[3], const int64_t b[3], const int64_t c[3],
                    const int64_t d[3])
{
    const int64_t u0 = a[0] - d[0];
    const int64_t u1 = a[1] - d[1];
    const int64_t u2 = a[2] - d[2];
    const int64_t v0 = b[0] - d[0];
    const int64_t v1 = b[1] - d[1];
    const int64_t v2 = b[2] - d[2];
    const int64_t w0 = c[0] - d[0];
    const int64_t w1 = c[1] - d[1];
    const int64_t w2 = c[2] - d[2];
    Int128 acc{};
    zero128(&acc);
    accAdd(&acc, mul3s(u0, v1, w2), 1);
    accAdd(&acc, mul3s(u0, v2, w1), -1);
    accAdd(&acc, mul3s(u1, v0, w2), -1);
    accAdd(&acc, mul3s(u1, v2, w0), 1);
    accAdd(&acc, mul3s(u2, v0, w1), 1);
    accAdd(&acc, mul3s(u2, v1, w0), -1);
    Truth r{};
    r.sign = -signOf128(acc);
    r.valid = acc.valid;
    return r;
}

/// incircle 真值（精确）：sign(a2·bc + b2·ca + c2·ab)
Truth exactInCircle(const int64_t a[2], const int64_t b[2], const int64_t c[2],
                    const int64_t d[2])
{
    const int64_t ux = a[0] - d[0];
    const int64_t uy = a[1] - d[1];
    const int64_t vx = b[0] - d[0];
    const int64_t vy = b[1] - d[1];
    const int64_t wx = c[0] - d[0];
    const int64_t wy = c[1] - d[1];
    Int128 qa{};
    Int128 qb{};
    Int128 qc{};
    Int128 bc{};
    Int128 ca{};
    Int128 ab{};
    Int128 det{};
    zero128(&qa);
    zero128(&qb);
    zero128(&qc);
    zero128(&bc);
    zero128(&ca);
    zero128(&ab);
    zero128(&det);
    accAdd(&qa, mulI64(ux, ux), 1);
    accAdd(&qa, mulI64(uy, uy), 1);
    accAdd(&qb, mulI64(vx, vx), 1);
    accAdd(&qb, mulI64(vy, vy), 1);
    accAdd(&qc, mulI64(wx, wx), 1);
    accAdd(&qc, mulI64(wy, wy), 1);
    accAdd(&bc, mulI64(vx, wy), 1);
    accAdd(&bc, mulI64(wx, vy), -1);
    accAdd(&ca, mulI64(wx, uy), 1);
    accAdd(&ca, mulI64(ux, wy), -1);
    accAdd(&ab, mulI64(ux, vy), 1);
    accAdd(&ab, mulI64(vx, uy), -1);
    accAdd(&det, mulI128(qa, bc), 1);
    accAdd(&det, mulI128(qb, ca), 1);
    accAdd(&det, mulI128(qc, ab), 1);
    Truth r{};
    r.sign = signOf128(det);
    r.valid = det.valid;
    return r;
}

/// insphere 真值（精确）：−sign(−q_a·M_a + q_b·M_b − q_c·M_c + q_d·M_d)
Truth exactInSphere(const int64_t a[3], const int64_t b[3], const int64_t c[3],
                    const int64_t d[3], const int64_t e[3])
{
    int64_t p[4][3];
    for (int32_t i = 0; i < 3; ++i) {
        p[0][i] = a[i] - e[i];
        p[1][i] = b[i] - e[i];
        p[2][i] = c[i] - e[i];
        p[3][i] = d[i] - e[i];
    }
    Int128 q[4];
    Int128 mm[4];
    for (int32_t i = 0; i < 4; ++i) {
        zero128(&q[i]);
        accAdd(&q[i], mulI64(p[i][0], p[i][0]), 1);
        accAdd(&q[i], mulI64(p[i][1], p[i][1]), 1);
        accAdd(&q[i], mulI64(p[i][2], p[i][2]), 1);
    }
    for (int32_t skip = 0; skip < 4; ++skip) {
        int64_t r[3][3];
        int32_t k = 0;
        for (int32_t i = 0; i < 4; ++i) {
            if (i == skip) {
                continue;
            }
            for (int32_t j = 0; j < 3; ++j) {
                r[k][j] = p[i][j];
            }
            k += 1;
        }
        Int128 m{};
        zero128(&m);
        accAdd(&m, mul3s(r[0][0], r[1][1], r[2][2]), 1);
        accAdd(&m, mul3s(r[0][0], r[1][2], r[2][1]), -1);
        accAdd(&m, mul3s(r[0][1], r[1][0], r[2][2]), -1);
        accAdd(&m, mul3s(r[0][1], r[1][2], r[2][0]), 1);
        accAdd(&m, mul3s(r[0][2], r[1][0], r[2][1]), 1);
        accAdd(&m, mul3s(r[0][2], r[1][1], r[2][0]), -1);
        mm[skip] = m;
    }
    Int128 det{};
    zero128(&det);
    const int32_t sgn[4] = {-1, 1, -1, 1};
    for (int32_t i = 0; i < 4; ++i) {
        accAdd(&det, mulI128(q[i], mm[i]), sgn[i]);
    }
    Truth r{};
    r.sign = -signOf128(det);
    r.valid = det.valid;
    return r;
}

/// 确定性 RNG（splitmix64）：同一 seed 必得同一组样例，自检可复现。
struct Rng {
    uint64_t s;
};

uint64_t nextU64(Rng* r)
{
    uint64_t z = (r->s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

/// 取 [0, 2^bits) 的整数（bits ≤ 31）
int64_t randInt(Rng* r, int32_t bits)
{
    const uint64_t mask = (static_cast<uint64_t>(1) << static_cast<uint64_t>(bits))
                          - 1u;
    return static_cast<int64_t>(nextU64(r) & mask);
}

/// 取对称整数 [−2^(bits−1), 2^(bits−1))
int64_t randSym(Rng* r, int32_t bits)
{
    return randInt(r, bits) - (static_cast<int64_t>(1) << (bits - 1));
}

/// int64 → double（|v| < 2^53 时**精确**，自检的输入转换必须精确）
double toD(int64_t v)
{
    return static_cast<double>(v);
}

/// int64[3] → double[3]
void toD3(const int64_t s[3], double d[3])
{
    for (int32_t i = 0; i < 3; ++i) {
        d[i] = toD(s[i]);
    }
}

/// int64[2] → double[2]
void toD2(const int64_t s[2], double d[2])
{
    for (int32_t i = 0; i < 2; ++i) {
        d[i] = toD(s[i]);
    }
}

}  // namespace

extern "C" {

XfStatus XfPred_Orient2D(const double a[2], const double b[2], const double c[2],
                         int32_t* sign)
{
    if (a == nullptr || b == nullptr || c == nullptr || sign == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 2; ++i) {
        if (pfin(a[i]) == false || pfin(b[i]) == false || pfin(c[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    // ── 第一层：静态滤波。误差界取 64u·M²（M = 四个差分的最大幅值），远宽于
    //    真实界；**不用绝对 epsilon**——那会让行为随模型单位而变。
    const double adx = a[0] - c[0];
    const double ady = a[1] - c[1];
    const double bdx = b[0] - c[0];
    const double bdy = b[1] - c[1];
    const double det = adx * bdy - ady * bdx;
    double m = std::fabs(adx);
    if (std::fabs(ady) > m) {
        m = std::fabs(ady);
    }
    if (std::fabs(bdx) > m) {
        m = std::fabs(bdx);
    }
    if (std::fabs(bdy) > m) {
        m = std::fabs(bdy);
    }
    const double bound = 64.0 * kU * m * m;
    if (pfin(det) != false && (det > bound || det < -bound)) {
        *sign = (det > 0.0) ? XF_PRED_POS : XF_PRED_NEG;
        return XF_OK;
    }
    // ── 第二层：expansion 算术（差分走 twoDiff，见文件头第二段）
    const int32_t r = orient2dAdaptive(a, b, c, nullptr);
    // NOTE the adaptive kernels return the SIGN (-1/0/+1) on success and
    // XF_OOM on capacity exhaustion. Testing `r < 0` would misread the
    // perfectly valid sign -1 as an error code.
    if (r == XF_OOM) {
        return XF_OOM;
    }
    *sign = r;
    return XF_OK;
}

XfStatus XfPred_Orient3D(const double a[3], const double b[3], const double c[3],
                         const double d[3], int32_t* sign)
{
    if (a == nullptr || b == nullptr || c == nullptr || d == nullptr
        || sign == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (pfin(a[i]) == false || pfin(b[i]) == false || pfin(c[i]) == false
            || pfin(d[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    // ── 第一层：静态滤波。界 = 2048u·max(Σ|单项|, M³)；Σ|单项| 是 18 个三次
    //    单项的绝对值之和（按余子式分组）。
    const double u0 = a[0] - d[0];
    const double u1 = a[1] - d[1];
    const double u2 = a[2] - d[2];
    const double v0 = b[0] - d[0];
    const double v1 = b[1] - d[1];
    const double v2 = b[2] - d[2];
    const double w0 = c[0] - d[0];
    const double w1 = c[1] - d[1];
    const double w2 = c[2] - d[2];
    const double det = u0 * (v1 * w2 - v2 * w1) - u1 * (v0 * w2 - v2 * w0)
                     + u2 * (v0 * w1 - v1 * w0);
    double sabs = std::fabs(u0) * (std::fabs(v1 * w2) + std::fabs(v2 * w1))
                + std::fabs(u1) * (std::fabs(v0 * w2) + std::fabs(v2 * w0))
                + std::fabs(u2) * (std::fabs(v0 * w1) + std::fabs(v1 * w0));
    double diffs[9] = {u0, u1, u2, v0, v1, v2, w0, w1, w2};
    double mm = 0.0;
    for (int32_t i = 0; i < 9; ++i) {
        const double av = std::fabs(diffs[i]);
        if (av > mm) {
            mm = av;
        }
    }
    const double cube = mm * mm * mm;
    const double scale = (sabs > cube) ? sabs : cube;
    const double bound = 2048.0 * kU * scale;
    if (pfin(det) != false && (det > bound || det < -bound)) {
        // XF 约定：+1 = d 在法向侧 ⇒ 取 −det 的符号
        *sign = (det > 0.0) ? XF_PRED_NEG : XF_PRED_POS;
        return XF_OK;
    }
    // ── 第二层：expansion 算术
    const int32_t r = orient3dAdaptive(a, b, c, d, nullptr);
    // NOTE the adaptive kernels return the SIGN (-1/0/+1) on success and
    // XF_OOM on capacity exhaustion. Testing `r < 0` would misread the
    // perfectly valid sign -1 as an error code.
    if (r == XF_OOM) {
        return XF_OOM;
    }
    *sign = r;
    return XF_OK;
}

XfStatus XfPred_InCircle(const double a[2], const double b[2], const double c[2],
                         const double d[2], int32_t* inside)
{
    if (a == nullptr || b == nullptr || c == nullptr || d == nullptr
        || inside == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 2; ++i) {
        if (pfin(a[i]) == false || pfin(b[i]) == false || pfin(c[i]) == false
            || pfin(d[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    const double ux = a[0] - d[0];
    const double uy = a[1] - d[1];
    const double vx = b[0] - d[0];
    const double vy = b[1] - d[1];
    const double wx = c[0] - d[0];
    const double wy = c[1] - d[1];
    const double qa = ux * ux + uy * uy;
    const double qb = vx * vx + vy * vy;
    const double qc = wx * wx + wy * wy;
    const double det = qa * (vx * wy - wx * vy) + qb * (wx * uy - ux * wy)
                     + qc * (ux * vy - vx * uy);
    double sabs = std::fabs(qa) * (std::fabs(vx * wy) + std::fabs(wx * vy))
                + std::fabs(qb) * (std::fabs(wx * uy) + std::fabs(ux * wy))
                + std::fabs(qc) * (std::fabs(ux * vy) + std::fabs(vx * uy));
    double diffs[6] = {ux, uy, vx, vy, wx, wy};
    double mm = 1.0;
    for (int32_t i = 0; i < 6; ++i) {
        const double av = std::fabs(diffs[i]);
        if (av > mm) {
            mm = av;
        }
    }
    const double quad = mm * mm * mm * mm;
    const double scale = (sabs > quad) ? sabs : quad;
    const double bound = 16384.0 * kU * scale;
    if (pfin(det) != false && (det > bound || det < -bound)) {
        *inside = (det > 0.0) ? XF_PRED_POS : XF_PRED_NEG;
        return XF_OK;
    }
    const int32_t r = inCircleAdaptive(a, b, c, d, nullptr);
    // NOTE the adaptive kernels return the SIGN (-1/0/+1) on success and
    // XF_OOM on capacity exhaustion. Testing `r < 0` would misread the
    // perfectly valid sign -1 as an error code.
    if (r == XF_OOM) {
        return XF_OOM;
    }
    *inside = r;
    return XF_OK;
}

XfStatus XfPred_InSphere(const double a[3], const double b[3], const double c[3],
                         const double d[3], const double e[3], int32_t* inside)
{
    if (a == nullptr || b == nullptr || c == nullptr || d == nullptr
        || e == nullptr || inside == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (pfin(a[i]) == false || pfin(b[i]) == false || pfin(c[i]) == false
            || pfin(d[i]) == false || pfin(e[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    double p[4][3];
    const double* src[4] = {a, b, c, d};
    for (int32_t i = 0; i < 4; ++i) {
        for (int32_t k = 0; k < 3; ++k) {
            p[i][k] = src[i][k] - e[k];
        }
    }
    double q[4];
    for (int32_t i = 0; i < 4; ++i) {
        q[i] = p[i][0] * p[i][0] + p[i][1] * p[i][1] + p[i][2] * p[i][2];
    }
    double det = 0.0;
    double sabs = 0.0;
    for (int32_t skip = 0; skip < 4; ++skip) {
        double r[3][3];
        int32_t k = 0;
        for (int32_t i = 0; i < 4; ++i) {
            if (i == skip) {
                continue;
            }
            for (int32_t j = 0; j < 3; ++j) {
                r[k][j] = p[i][j];
            }
            k += 1;
        }
        const double mm3 = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1])
                         - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0])
                         + r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
        const int32_t sgn = ((skip % 2) == 0) ? -1 : 1;
        det += sgn * q[skip] * mm3;
        sabs += std::fabs(q[skip])
              * (std::fabs(r[0][0])
                 * (std::fabs(r[1][1] * r[2][2]) + std::fabs(r[1][2] * r[2][1]))
                 + std::fabs(r[0][1])
                 * (std::fabs(r[1][0] * r[2][2]) + std::fabs(r[1][2] * r[2][0]))
                 + std::fabs(r[0][2])
                 * (std::fabs(r[1][0] * r[2][1]) + std::fabs(r[1][1] * r[2][0])));
    }
    double mm = 0.0;
    for (int32_t i = 0; i < 4; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            const double av = std::fabs(p[i][j]);
            if (av > mm) {
                mm = av;
            }
        }
    }
    const double fifth = mm * mm * mm * mm * mm;
    const double scale = (sabs > fifth) ? sabs : fifth;
    const double bound = 262144.0 * kU * scale;
    // +1 = e 在外接球内 ⇔ det < 0
    if (pfin(det) != false && (det > bound || det < -bound)) {
        *inside = (det < 0.0) ? XF_PRED_POS : XF_PRED_NEG;
        return XF_OK;
    }
    const int32_t r = inSphereAdaptive(a, b, c, d, e, nullptr);
    // NOTE the adaptive kernels return the SIGN (-1/0/+1) on success and
    // XF_OOM on capacity exhaustion. Testing `r < 0` would misread the
    // perfectly valid sign -1 as an error code.
    if (r == XF_OOM) {
        return XF_OOM;
    }
    *inside = r;
    return XF_OK;
}

XfStatus XfPred_Coplanar3D(const double a[3], const double b[3],
                           const double c[3], const double d[3], double tolDist,
                           int32_t* sign, double* devMax)
{
    if (a == nullptr || b == nullptr || c == nullptr || d == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (pfin(a[i]) == false || pfin(b[i]) == false || pfin(c[i]) == false
            || pfin(d[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    // 定向走零容差的精确谓词——与"是否同一张面"的判定严格分离（头文件 @note）
    int32_t s = XF_PRED_ZERO;
    XF_PROPAGATE(XfPred_Orient3D(a, b, c, d, &s));

    // 面外距离：abc 非退化时取 d 到平面 abc 的距离（a,b,c 在平面内，故它即
    // 最大者）；abc 退化（三点共线）时退回"d 到 a/b/c 的最大距离"——此时平面
    // 无定义，返回 0 会让调用方把非共面误判为共面。
    const double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const double e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const double nx = e1[1] * e2[2] - e1[2] * e2[1];
    const double ny = e1[2] * e2[0] - e1[0] * e2[2];
    const double nz = e1[0] * e2[1] - e1[1] * e2[0];
    const double nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
    double dev = 0.0;
    if (nlen > 0.0) {
        const double e3[3] = {d[0] - a[0], d[1] - a[1], d[2] - a[2]};
        dev = std::fabs((nx * e3[0] + ny * e3[1] + nz * e3[2]) / nlen);
    } else {
        const double d3[3][3] = {
            {d[0] - a[0], d[1] - a[1], d[2] - a[2]},
            {d[0] - b[0], d[1] - b[1], d[2] - b[2]},
            {d[0] - c[0], d[1] - c[1], d[2] - c[2]}};
        for (int32_t i = 0; i < 3; ++i) {
            const double rr = std::sqrt(d3[i][0] * d3[i][0]
                                        + d3[i][1] * d3[i][1]
                                        + d3[i][2] * d3[i][2]);
            if (rr > dev) {
                dev = rr;
            }
        }
    }
    if (devMax != nullptr) {
        *devMax = dev;              // XF_OVERFLOW 豁免：仍写出参
    }
    if (pfin(tolDist) == false || pfin(dev) == false) {
        return XF_OVERFLOW;
    }
    if (sign != nullptr) {
        *sign = s;
    }
    return XF_OK;
}

XfStatus XfPred_VolumeSign(const double a[3], const double b[3],
                           const double c[3], const double d[3], double* vol6,
                           double* hMin)
{
    if (a == nullptr || b == nullptr || c == nullptr || d == nullptr
        || vol6 == nullptr || hMin == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (pfin(a[i]) == false || pfin(b[i]) == false || pfin(c[i]) == false
            || pfin(d[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    // 符号**必须**来自精确谓词：细长四面体的浮点 det 在近退化时符号随机，而
    // "随机地剔除或保留单元"会让同一模型在不同节点上自由度不同。
    // NOTE s = sign(D)，D = det[b−a; c−a; d−a]（与 Orient3D 的 det[a−d;b−d;c−d]
    //   差一个负号，故 s 与 D 同号）。**幅度**取浮点 det 的绝对值、**符号**取 s：
    //   此前写成 sign(s)·det，等于把浮点 det 的符号又乘一次 ⇒ 结果恒为 |det| ≥ 0，
    //   **有向体积的符号被抹掉**（交换两个顶点后 vol6 不变，与契约相悖）。
    int32_t s = XF_PRED_ZERO;
    XF_PROPAGATE(XfPred_Orient3D(a, b, c, d, &s));
    if (s == XF_PRED_ZERO) {
        *vol6 = 0.0;
        *hMin = 0.0;
        return XF_OK;
    }

    const double u[3][3] = {
        {b[0] - a[0], b[1] - a[1], b[2] - a[2]},
        {c[0] - a[0], c[1] - a[1], c[2] - a[2]},
        {d[0] - a[0], d[1] - a[1], d[2] - a[2]}};
    const double det = u[0][0] * (u[1][1] * u[2][2] - u[1][2] * u[2][1])
                     - u[0][1] * (u[1][0] * u[2][2] - u[1][2] * u[2][0])
                     + u[0][2] * (u[1][0] * u[2][1] - u[1][1] * u[2][0]);
    if (pfin(det) == false) {
        return XF_OVERFLOW;
    }

    // 最小高宽比：min(各面高) / (最大棱长 × √(2/3))，再乘 √(3/2) 归一，
    // 使**正四面体恰为 1**（直接用"高/棱长"只得 √(2/3)=0.8165，与契约写的
    // "1 = 正四面体"不符）。退化四面体得 0。
    // NOTE 归一化常数取 **√6**：单位直角四面体 (0,0,0),(1,0,0),(0,1,0),(0,0,1)
    //   —— 线性单元的规范形，也是契约里 "1 = 正四面体" 的参照系 —— 的
    //   minH/maxE = (1/√3)/√2 = 1/√6，乘 √6 恰为 1；正四面体（minH/maxE = √(2/3)）
    //   得 2.0，按契约截到 1 ⇒ "1 = 正四面体" 与"规范单元 = 1"同时成立。
    //   此前用 √(3/2)：正四面体得 1，但规范单元只有 0.5，与冻结头的参照系不符。
    const double p[4][3] = {
        {a[0], a[1], a[2]}, {b[0], b[1], b[2]},
        {c[0], c[1], c[2]}, {d[0], d[1], d[2]}};
    double minH = 0.0;
    for (int32_t f = 0; f < 4; ++f) {
        const double t0[3] = {p[(f + 1) % 4][0], p[(f + 1) % 4][1],
                              p[(f + 1) % 4][2]};
        const double t1[3] = {p[(f + 2) % 4][0], p[(f + 2) % 4][1],
                              p[(f + 2) % 4][2]};
        const double t2[3] = {p[(f + 3) % 4][0], p[(f + 3) % 4][1],
                              p[(f + 3) % 4][2]};
        const double f1[3] = {t1[0] - t0[0], t1[1] - t0[1], t1[2] - t0[2]};
        const double f2[3] = {t2[0] - t0[0], t2[1] - t0[1], t2[2] - t0[2]};
        const double cr[3] = {f1[1] * f2[2] - f1[2] * f2[1],
                              f1[2] * f2[0] - f1[0] * f2[2],
                              f1[0] * f2[1] - f1[1] * f2[0]};
        const double area = 0.5 * std::sqrt(cr[0] * cr[0] + cr[1] * cr[1]
                                            + cr[2] * cr[2]);
        const double h = (area > 0.0) ? (std::fabs(det) / (2.0 * area)) : 0.0;
        if (f == 0 || h < minH) {
            minH = h;
        }
    }
    double maxE = 0.0;
    for (int32_t i = 0; i < 4; ++i) {
        for (int32_t j = i + 1; j < 4; ++j) {
            const double dx = p[i][0] - p[j][0];
            const double dy = p[i][1] - p[j][1];
            const double dz = p[i][2] - p[j][2];
            const double l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l > maxE) {
                maxE = l;
            }
        }
    }
    double ratio = 0.0;
    if (maxE > 0.0) {
        ratio = (minH / maxE) * 2.4494897427831781;   // √6
    }
    if (ratio > 1.0) {
        ratio = 1.0;
    }
    if (pfin(ratio) == false) {
        return XF_OVERFLOW;
    }
    *vol6 = (s == XF_PRED_POS) ? std::fabs(det) : -std::fabs(det);
    *hMin = ratio;
    return XF_OK;
}

XfStatus XfPred_Orient3DArray(const double* pts, const int32_t* tris,
                              int32_t triNums, int32_t* signs)
{
    if (pts == nullptr || tris == nullptr || signs == nullptr || triNums < 1) {
        return XF_BAD_PARAM;
    }
    // ⚠ 先全量校验再写结果：契约要求"参数非法不写 signs"，而逐个写会在中途
    //   失败时留下半截结果。本入口**没有 pointNums 形参**，节点号上界无法
    //   校验——该限制在此写明并交由调用方保证。
    for (int32_t t = 0; t < triNums; ++t) {
        for (int32_t k = 0; k < 3; ++k) {
            const int32_t idx = tris[3 * t + k];
            if (idx < 0) {
                return XF_BAD_PARAM;
            }
            for (int32_t i = 0; i < 3; ++i) {
                if (pfin(pts[3 * static_cast<size_t>(idx) + i]) == false) {
                    return XF_BAD_PARAM;
                }
            }
        }
    }
    // 输出**逐三角形按输入顺序**：缝合的对角点判定依赖这个次序。
    for (int32_t t = 0; t < triNums; ++t) {
        const int32_t i0 = tris[3 * t];
        const int32_t i1 = tris[3 * t + 1];
        const int32_t i2 = tris[3 * t + 2];
        const double* a = pts + 3 * static_cast<size_t>(i0);
        const double* b = pts + 3 * static_cast<size_t>(i1);
        const double* c = pts + 3 * static_cast<size_t>(i2);
        // 三角形在三维空间没有固有的"绕向"，须相对一个参考方向：投影到法向
        // 最大的轴上（丢弃该分量）后判二维绕向——这正是 @see 的 Orient2D 落点。
        const double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const double e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const double nx = e1[1] * e2[2] - e1[2] * e2[1];
        const double ny = e1[2] * e2[0] - e1[0] * e2[2];
        const double nz = e1[0] * e2[1] - e1[1] * e2[0];
        const double an[3] = {std::fabs(nx), std::fabs(ny), std::fabs(nz)};
        int32_t drop = 0;
        if (an[1] > an[drop]) {
            drop = 1;
        }
        if (an[2] > an[drop]) {
            drop = 2;
        }
        const int32_t ka = (drop == 0) ? 1 : 0;
        const int32_t kb = (drop == 2) ? 1 : 2;
        const double pa[2] = {a[ka], a[kb]};
        const double pb[2] = {b[ka], b[kb]};
        const double pc[2] = {c[ka], c[kb]};
        const XfStatus st = XfPred_Orient2D(pa, pb, pc, &signs[t]);
        if (st != XF_OK) {
            return st;
        }
    }
    return XF_OK;
}

XfStatus XfPred_SelfTest(int64_t seed, int32_t* bad, int32_t* maxElen)
{
    if (bad == nullptr || maxElen == nullptr) {
        return XF_BAD_PARAM;
    }
    int32_t nbad = 0;
    int32_t elen = 0;
    Rng rng{};
    rng.s = static_cast<uint64_t>(seed);
    double da[3];
    double db[3];
    double dc[3];
    double dd[3];
    double de[3];

    // ── 族 1：随机整数坐标（条件数良好的常见形态）──────────────────────────
    for (int32_t k = 0; k < 400; ++k) {
        int64_t a[3];
        int64_t b[3];
        int64_t c[3];
        int64_t d[3];
        for (int32_t i = 0; i < 3; ++i) {
            a[i] = randSym(&rng, 20);
            b[i] = randSym(&rng, 20);
            c[i] = randSym(&rng, 20);
            d[i] = randSym(&rng, 20);
        }
        const Truth tr = exactOrient3D(a, b, c, d);
        const int32_t want = tr.sign;
        int32_t got = 99;
        toD3(a, da);
        toD3(b, db);
        toD3(c, dc);
        toD3(d, dd);
        const XfStatus st = XfPred_Orient3D(da, db, dc, dd, &got);
        if (st != XF_OK || !tr.valid || got != want) {
            nbad += 1;
        }
    }

    // ── 族 2：精确共面（坐标大到让双精度直算丢符号，真值必须恰为 0）────────
    //  构造：d = a + t(b−a) + s(c−a)（整数组合）⇒ **精确共面**。
    for (int32_t k = 0; k < 200; ++k) {
        const int64_t ox = randSym(&rng, 23);
        const int64_t oy = randSym(&rng, 23);
        const int64_t oz = randSym(&rng, 23);
        const int64_t p = (static_cast<int64_t>(1) << 22);
        const int64_t a[3] = {ox, oy, oz};
        const int64_t b[3] = {ox + p, oy + (p + 1), oz + 1};
        const int64_t c[3] = {ox + 2 * p, oy + 2 * (p + 1), oz + 2};
        const int64_t t = 3 + static_cast<int64_t>(k % 7);
        const int64_t s = 5;
        const int64_t d[3] = {a[0] + t * (b[0] - a[0]) + s * (c[0] - a[0]),
                              a[1] + t * (b[1] - a[1]) + s * (c[1] - a[1]),
                              a[2] + t * (b[2] - a[2]) + s * (c[2] - a[2])};
        const Truth tr = exactOrient3D(a, b, c, d);
        const int32_t want = tr.sign;
        int32_t got = 99;
        toD3(a, da);
        toD3(b, db);
        toD3(c, dc);
        toD3(d, dd);
        const XfStatus st = XfPred_Orient3D(da, db, dc, dd, &got);
        if (st != XF_OK || !tr.valid || got != want || got != XF_PRED_ZERO) {
            nbad += 1;
        }
    }

    // ── 族 3：二维精确共线（同一构造的二维版本）────────────────────────────
    for (int32_t k = 0; k < 200; ++k) {
        const int64_t ox = randSym(&rng, 23);
        const int64_t oy = randSym(&rng, 23);
        const int64_t p = (static_cast<int64_t>(1) << 22);
        const int64_t a[2] = {ox, oy};
        const int64_t b[2] = {ox + p, oy + (p + 1)};
        const int64_t c[2] = {ox + 2 * p, oy + 2 * (p + 1)};
        const Truth tr = exactOrient2D(a, b, c);
        const int32_t want = tr.sign;
        int32_t got = 99;
        double fa[2];
        double fb[2];
        double fc[2];
        toD2(a, fa);
        toD2(b, fb);
        toD2(c, fc);
        const XfStatus st = XfPred_Orient2D(fa, fb, fc, &got);
        if (st != XF_OK || !tr.valid || got != want || got != XF_PRED_ZERO) {
            nbad += 1;
        }
    }

    // ── 族 4：近退化（大坐标 + 最小单位扰动，真值由整数算术给出）────────────
    for (int32_t k = 0; k < 400; ++k) {
        const int64_t ox = randSym(&rng, 21);
        const int64_t oy = randSym(&rng, 21);
        const int64_t oz = randSym(&rng, 21);
        const int64_t p = (static_cast<int64_t>(1) << 21);
        const int64_t dx = randSym(&rng, 2);
        const int64_t dy = randSym(&rng, 2);
        const int64_t a[3] = {ox, oy, oz};
        const int64_t b[3] = {ox + p, oy, oz};
        const int64_t c[3] = {ox, oy + p, oz};
        const int64_t d[3] = {ox + dx, oy + dy, oz + 1};
        const Truth tr = exactOrient3D(a, b, c, d);
        const int32_t want = tr.sign;
        int32_t got = 99;
        toD3(a, da);
        toD3(b, db);
        toD3(c, dc);
        toD3(d, dd);
        const XfStatus st = XfPred_Orient3D(da, db, dc, dd, &got);
        if (st != XF_OK || !tr.valid || got != want) {
            nbad += 1;
        }
    }

    // ── 族 5：量级悬殊（逐坐标 2 的幂缩放，检验极端长宽比）──────────────────
    for (int32_t k = 0; k < 400; ++k) {
        int64_t a[3];
        int64_t b[3];
        int64_t c[3];
        int64_t d[3];
        for (int32_t i = 0; i < 3; ++i) {
            // ⚠ 缩放指数**必须**限在 [0, 28]：族 5 的样例有三条硬有效性约束——
            //   ① 坐标要能被双精度**精确表示**：|v| = |randSym(12)|·2^sh ≤ 2^11·2^sh，
            //      超过 2^53 则 toD 取整 ⇒ 谓词输入 ≠ 整数真值，对拍无意义 ⇒ sh ≤ 41；
            //   ② 自检的 128 位真值不得**截断**：6·D³ ≤ 2^127 ⇒ D ≤ 2^41 ⇒ sh ≤ 29；
            //   ③ `randSym(12) << sh` 不得越过 int64：sh ≥ 52 即溢出（有符号移位溢出
            //      是 UB），越界样本的真值本身就是垃圾。
            //   取 sh ≤ 28：坐标 ≤ 2^39、差分 ≤ 2^40，轴间长宽比仍达 2^28（≈2.7e8 倍，
            //   正是文件头说的"点间距相差 1e8 倍"），三条约束同时满足。
            //   此前用 randInt(&rng, 6) ⇒ sh ∈ [0, 63]，①②③ 全部越界：族 5 的
            //   "失配"是**假阳性**（拿被截断的真值对拍），不是实现缺陷。
            const int32_t sh = static_cast<int32_t>(randInt(&rng, 6) % 29u);
            a[i] = randSym(&rng, 12) << sh;
            b[i] = randSym(&rng, 12) << sh;
            c[i] = randSym(&rng, 12) << sh;
            d[i] = randSym(&rng, 12) << sh;
        }
        const Truth tr = exactOrient3D(a, b, c, d);
        const int32_t want = tr.sign;
        int32_t got = 99;
        toD3(a, da);
        toD3(b, db);
        toD3(c, dc);
        toD3(d, dd);
        const XfStatus st = XfPred_Orient3D(da, db, dc, dd, &got);
        if (st != XF_OK || !tr.valid || got != want) {
            nbad += 1;
        }
    }

    // ── 族 6：incircle 对拍（|坐标| ≤ 2^23 ⇒ 四次项 < 2^96，128 位内精确）────
    for (int32_t k = 0; k < 300; ++k) {
        int64_t a[2];
        int64_t b[2];
        int64_t c[2];
        int64_t d[2];
        for (int32_t i = 0; i < 2; ++i) {
            a[i] = randSym(&rng, 23);
            b[i] = randSym(&rng, 23);
            c[i] = randSym(&rng, 23);
            d[i] = randSym(&rng, 23);
        }
        const Truth tr = exactInCircle(a, b, c, d);
        const int32_t want = tr.sign;
        int32_t got = 99;
        double fa[2];
        double fb[2];
        double fc[2];
        double fd[2];
        toD2(a, fa);
        toD2(b, fb);
        toD2(c, fc);
        toD2(d, fd);
        const XfStatus st = XfPred_InCircle(fa, fb, fc, fd, &got);
        if (st != XF_OK || !tr.valid || got != want) {
            nbad += 1;
        }
    }

    // ── 族 7：insphere 对拍（|坐标| ≤ 2^19 ⇒ 五次项 < 2^105，128 位内精确）───
    for (int32_t k = 0; k < 300; ++k) {
        int64_t a[3];
        int64_t b[3];
        int64_t c[3];
        int64_t d[3];
        int64_t e[3];
        for (int32_t i = 0; i < 3; ++i) {
            a[i] = randSym(&rng, 19);
            b[i] = randSym(&rng, 19);
            c[i] = randSym(&rng, 19);
            d[i] = randSym(&rng, 19);
            e[i] = randSym(&rng, 19);
        }
        const Truth tr = exactInSphere(a, b, c, d, e);
        const int32_t want = tr.sign;
        int32_t got = 99;
        toD3(a, da);
        toD3(b, db);
        toD3(c, dc);
        toD3(d, dd);
        toD3(e, de);
        const XfStatus st = XfPred_InSphere(da, db, dc, dd, de, &got);
        if (st != XF_OK || !tr.valid || got != want) {
            nbad += 1;
        }
    }

    // ── 族 8：构造性精确零（e 精确落在四面体外接球上 ⇒ 必须返回 0）─────────
    //  a,b,c,d = (0,0,0),(2,0,0),(0,2,0),(0,0,2) 的球心 (1,1,1)、r² = 3；
    //  e = (2,2,2) 满足 |e−c|² = 3，**精确在球上**。
    {
        const int64_t a[3] = {0, 0, 0};
        const int64_t b[3] = {2, 0, 0};
        const int64_t c[3] = {0, 2, 0};
        const int64_t d[3] = {0, 0, 2};
        const int64_t e[3] = {2, 2, 2};
        int32_t got = 99;
        toD3(a, da);
        toD3(b, db);
        toD3(c, dc);
        toD3(d, dd);
        toD3(e, de);
        const XfStatus st = XfPred_InSphere(da, db, dc, dd, de, &got);
        if (st != XF_OK || got != XF_PRED_ZERO) {
            nbad += 1;
        }
        const Truth tr8 = exactInSphere(a, b, c, d, e);
        if (!tr8.valid || tr8.sign != XF_PRED_ZERO) {
            nbad += 1;      // 真值算术自身出错（说明构造有误）或真值越界（样本无效）
        }
    }

    // ── 族 9：自适应层深度观测（证明 expansion 路径确实在出答案）────────────
    //  直接调用内部核观测 elen；公开入口不透出该量。
    // NOTE 自适应核的返回值是**符号**（−1/0/+1），容量兜底才返回 XF_OOM（= 2）。
    //   判 `< 0` 会把**合法的符号 −1** 误判成错误码（XF_OOM 是正数 2）——
    //   例如 insphere 样例里 e 在外接球外 ⇒ 符号 −1 ⇒ 每次自检都凭空记一笔失败。
    //   故必须与 XF_OOM **逐值比较**（与公开入口同一约定）。
    {
        const double pa[3] = {0.0, 0.0, 0.0};
        const double pb[3] = {1.0, 0.0, 0.0};
        const double pc[3] = {0.0, 1.0, 0.0};
        const double pd[3] = {1.0, 1.0, 1.0};
        if (orient3dAdaptive(pa, pb, pc, pd, &elen) == XF_OOM) {
            nbad += 1;      // 容量兜底被触发 ⇒ 容量常量被改小
        }
        const double qa[2] = {0.0, 0.0};
        const double qb[2] = {1.0, 0.0};
        const double qc[2] = {0.0, 1.0};
        const double qd[2] = {1.0, 1.0};
        if (inCircleAdaptive(qa, qb, qc, qd, &elen) == XF_OOM) {
            nbad += 1;
        }
        const double sa[3] = {0.0, 0.0, 0.0};
        const double sb[3] = {1.0, 0.0, 0.0};
        const double sc[3] = {0.0, 1.0, 0.0};
        const double sd[3] = {0.0, 0.0, 1.0};
        const double se[3] = {1.0, 1.0, 1.0};
        if (inSphereAdaptive(sa, sb, sc, sd, se, &elen) == XF_OOM) {
            nbad += 1;
        }
    }

    *maxElen = elen;
    *bad = nbad;
    if (nbad > 0) {
        return XF_INVALID_DATA;
    }
    return XF_OK;
}

}  // extern "C"
