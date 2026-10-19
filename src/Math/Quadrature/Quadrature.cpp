/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Quadrature.cpp
 *  模块:   math（L1） / quadrature（数值积分规则）
 *  职责:   实现 Quadrature.h 的 10 个入口：Gauss-Legendre、张量积、
 *          复合 Newton-Cotes、自适应 Simpson、单纯形规则、规则注册表与
 *          一维定次积分（`txt/XF/03_数学与数值内核设计.md §9`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Gauss 点必须对称赋值**：只算左半、右半由 −z 镜像写入（浮点取负是
 *      **逐位精确**的运算，故镜像零误差），保证节点表逐位反对称。独立算两半会
 *      得到相差末位的两个节点，使求积权重不对称——刚度矩阵是对称的，这点末位差
 *      会让 K 的对称性在门禁上被判红（`03 篇 §9.2`）。
 *
 *      **单纯形规则的常数在本文件解析导出，不抄表**：三角形 3 点与 4 点规则、
 *      四面体 2 点与 3 点规则都由矩匹配**闭式解出**（推导写在各分支注释里），
 *      其余为通用表值。每个规则都标注**实际代数精度阶**，并由
 *      `tests/Unit/Math/TestMath.cpp` 按矩条件逐项核对——不接受"跑通不崩"。
 *
 *      **注册表是进程级一次性状态，这是冻结签名的必然结果**：
 *      `XfQuad_Register` / `XfQuad_Ask` 的签名里没有 context 形参，注册表只能
 *      有进程生命周期存储。头文件的「线程」字段已把它冻结为"须在求解前完成"，
 *      本实现相应做到：容量定长零分配、重复注册被拒、内建规则首次访问惰性播种、
 *      播种后表对求解期只读。这是 L1 唯一的有状态落点（见交付报告，需裁定）。
 *
 *      **Newton-Cotes 只供校验与一维路径积分**：高阶 NC 的负权重会让"加密后更准"
 *      的直觉失效，用它装配刚度会得到与网格密度无关的振荡解（`03 篇 §9.1`）。
 *------------------------------------------------------------------------------
 *  依赖:   math/quadrature、math/value（include/XF/Math/Quadrature.h）
 *  导出:   XfQuad_Gauss、XfQuad_GaussOver、XfQuad_NewtonCotes、
 *          XfQuad_SimpsonAdaptive、XfQuad_Register、XfQuad_Ask、
 *          XfQuad_GaussTriangle、XfQuad_GaussTet、XfQuad_Integrate、
 *          XfQuad_AskCount
 *  不变量: 1D Gauss 权重之和 = 2；Gauss 节点逐位反对称；单纯形权重之和 = 1；
 *          注册表同名重复注册被拒；除 XF_OVERFLOW 外一切失败不写出参；
 *          本文件唯一有状态落点是规则注册表（见文件头第三段）
 *  线程:   生成与积分入口 immutable（纯函数）；注册表在求解前一次性冻结后只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现接口先行批次 B3 的 L1 求积契约（替换 Stub.cpp）
 *      2026-10-19  rev2  修正三角形 2 点规则的对称性缺陷：改为换位对称的
 *                      一阶规则（E[λ₁]=1/3，原为 5/12）
 *============================================================================*/
#include "XF/Math/Quadrature.h"

#include <cmath>

namespace {

/// 有限性判据（与 Value.h 的公开判据同语义；内部另起名以免重复导出公开符号）
inline bool qfin(double v)
{
    return (v == v && v <= 1.7976931348623157e308 && v >= -1.7976931348623157e308);
}

/// Gauss-Legendre 点数上限：Newton 迭代在 20 点以上收益递减而节点稳定性变差，
/// 而 06 篇确认的单元最高阶次需求不超过 20。
constexpr int32_t kGaussMaxN = 20;

/// 自适应积分的递归深度上限（`03 篇 §9.4`）
constexpr int32_t kAdaptiveDepthMax = 32;

/// 单次自适应积分的最大采样点数（`03 篇 §9.4`）。触顶**不静默接受**，
/// 与深度触顶同码返回 XF_MATH_NO_CONVERGE。
constexpr int32_t kAdaptiveMaxSample = 4096;

/// 容差按子区间长度的幂律分配：`03 篇 §9.4` 默认 power = 1.5，故子区间长度
/// 减半时容差乘 2^-1.5。均分会让深处子区间被过度细分（深递归 + 无谓采样）。
constexpr double kTolHalfFactor = 0.35355339059327376220;   // 2^-1.5

/// 注册表容量（定长、零分配；超出即 XF_OOM）
constexpr int32_t kRuleMax = 32;

struct RuleEntry {
    const char* name;    ///< 规则名（调用方持有，本表不释放、不拷贝）
    XfQuadFillFn fn;     ///< 生成器
    int32_t maxPts;      ///< 点数上限；-1 = 未探测（AskCount 惰性探测一次）
};

/// 注册表存储：函数内 static，容量定长。
/// ⚠ 这是本层唯一的有状态落点，理由见文件头第三段（冻结签名无 context 形参）。
RuleEntry* ruleTable()
{
    static RuleEntry tbl[kRuleMax];
    return tbl;
}

int32_t& ruleCount()
{
    static int32_t n = 0;
    return n;
}

/// 内建生成器适配：**零分配**（它在首次装配前被逐单元调用）
int32_t gaussFillAdapter(int32_t n, double* nodes, double* wts)
{
    return XfQuad_Gauss(n, nodes, wts);
}

/// 比较两串（返回 <0/0/>0），用于按名字升序查找与插入
int32_t cmpName(const char* a, const char* b)
{
    int32_t c = 0;
    while (a[c] != '\0' && a[c] == b[c]) {
        c += 1;
    }
    return static_cast<int32_t>(static_cast<unsigned char>(a[c]))
           - static_cast<int32_t>(static_cast<unsigned char>(b[c]));
}

/// 惰性播种内建规则（幂等：重复播种会撞上"同名重复注册被拒"）
void seedRegistry()
{
    static int seeded = 0;          // 仅本函数可达，非跨模块共享状态
    if (seeded != 0) {
        return;
    }
    seeded = 1;
    ruleTable()[0].name = "gauss-legendre";
    ruleTable()[0].fn = &gaussFillAdapter;
    ruleTable()[0].maxPts = -1;
    ruleCount() = 1;
}

/// 按名升序查找（未注册返回 -1）
int32_t findRule(const char* name)
{
    seedRegistry();
    const int32_t cnt = ruleCount();
    for (int32_t i = 0; i < cnt; ++i) {
        const int32_t d = cmpName(ruleTable()[i].name, name);
        if (d == 0) {
            return i;
        }
        if (d > 0) {
            break;      // 表按升序 → 后续条目不可能匹配
        }
    }
    return -1;
}

/// 求 P_n(z) 与 P_{n−1}(z)（递推 O(n)）
void legendrePair(int32_t n, double z, double* pn, double* pnm1)
{
    double p0 = 1.0;
    double p1 = z;
    if (n == 0) {
        *pn = p0;
        *pnm1 = p0;
        return;
    }
    for (int32_t k = 2; k <= n; ++k) {
        const double dk = static_cast<double>(k);
        const double p2 = ((2.0 * dk - 1.0) * z * p1 - (dk - 1.0) * p0) / dk;
        p0 = p1;
        p1 = p2;
    }
    *pn = p1;
    *pnm1 = p0;
}

/// 求 P_n'(z) = n(z·P_n − P_{n−1}) / (z² − 1)
double legendreDeriv(int32_t n, double z, double pn, double pnm1)
{
    const double denom = z * z - 1.0;
    if (denom == 0.0) {
        return 0.0;      // z = ±1 处导数发散；初值保证不会取到
    }
    return static_cast<double>(n) * (z * pn - pnm1) / denom;
}

/// 自适应 Simpson 的工作上下文（**显式传参，不入静态状态**）
struct AdaptCtx {
    XfQuadIntegrandFn fn;    ///< 被积函数
    void* ctx;               ///< 回调上下文（回调期有效）
    int32_t samples;         ///< 已采样点数
    bool overflowed;         ///< 出现过非有限被积值
};

/// 自适应 Simpson 递归核：成功返回 true 并写出该段积分值。
/// @note 收敛判据 `|left+right−whole| ≤ 15·tol` 是 Richardson 外推：Simpson
///       单步截断误差 O(h⁵)，外推后 O(h⁶)。触顶（深度或采样数）返回 false。
bool adaptiveRecurse(AdaptCtx& ac, double a, double b, double fa, double fm,
                     double fb, double whole, double tol, int32_t depth,
                     double* val)
{
    const double m = 0.5 * (a + b);
    const double lm = 0.5 * (a + m);
    const double rm = 0.5 * (m + b);

    ac.samples += 2;
    if (ac.samples > kAdaptiveMaxSample) {
        return false;
    }
    const double flm = ac.fn(lm, ac.ctx);
    const double frm = ac.fn(rm, ac.ctx);
    if (qfin(flm) == false || qfin(frm) == false) {
        ac.overflowed = true;
    }
    const double left = (m - a) * (fa + 4.0 * flm + fm) / 6.0;
    const double right = (b - m) * (fm + 4.0 * frm + fb) / 6.0;
    const double delta = left + right - whole;

    if (qfin(delta) != false && (delta < 0.0 ? -delta : delta) <= 15.0 * tol) {
        *val = left + right + delta / 15.0;
        return true;
    }
    if (depth >= kAdaptiveDepthMax) {
        return false;               // 深度触顶：由调用方报 NO_CONVERGE
    }
    const double halfTol = tol * kTolHalfFactor;
    double lval = 0.0;
    double rval = 0.0;
    if (adaptiveRecurse(ac, a, m, fa, flm, fm, left, halfTol, depth + 1, &lval)
        == false) {
        return false;
    }
    if (adaptiveRecurse(ac, m, b, fm, frm, fb, right, halfTol, depth + 1, &rval)
        == false) {
        return false;
    }
    *val = lval + rval;
    return true;
}

}  // namespace

extern "C" {

XfStatus XfQuad_Gauss(int32_t n, double* nodes, double* wts)
{
    if (nodes == nullptr || wts == nullptr || n < 1 || n > kGaussMaxN) {
        return XF_BAD_PARAM;
    }
    // 先写局部缓冲再一次性拷出：失败路径下**一个出参都不写**（`00 篇 §1.3`）
    double gn[kGaussMaxN];
    double gw[kGaussMaxN];
    for (int32_t i = 0; i < n; ++i) {
        gn[i] = 0.0;
        gw[i] = 0.0;
    }

    // 只算左半：z_i = cos(π(i+0.75)/(n+0.5)) 作 Chebyshev–Asymptotic 初值
    const int32_t half = (n + 1) / 2;
    for (int32_t i = 0; i < half; ++i) {
        double z = 0.0;
        if ((n % 2) != 0 && i == (n / 2)) {
            z = 0.0;     // 奇数阶的中点必须取**精确** 0，否则权重不居中
        } else {
            const double dn = static_cast<double>(n);
            z = std::cos(3.14159265358979323846 * (static_cast<double>(i) + 0.75)
                         / (dn + 0.5));
            for (int32_t it = 0; it < 50; ++it) {
                double pn = 0.0;
                double pnm1 = 0.0;
                legendrePair(n, z, &pn, &pnm1);
                const double dp = legendreDeriv(n, z, pn, pnm1);
                if (dp == 0.0) {
                    break;
                }
                const double dz = pn / dp;
                z -= dz;
                const double az = (z < 0.0) ? -z : z;
                if ((dz < 0.0 ? -dz : dz) <= 1.0e-16 * (1.0 + az)) {
                    break;
                }
            }
        }
        double pn = 0.0;
        double pnm1 = 0.0;
        legendrePair(n, z, &pn, &pnm1);
        const double dp = legendreDeriv(n, z, pn, pnm1);
        if (dp == 0.0 || qfin(dp) == false) {
            return XF_OVERFLOW;
        }
        const double w = 2.0 / ((1.0 - z * z) * dp * dp);
        if (qfin(w) == false) {
            return XF_OVERFLOW;
        }
        const int32_t j = n - 1 - i;
        gn[i] = -z;      // 左半为负根
        gw[i] = w;
        if (j != i) {
            gn[j] = z;   // 右半由镜像写入：逐位反对称
            gw[j] = w;   // 权重同样对称赋值
        }
    }
    for (int32_t i = 0; i < n; ++i) {
        nodes[i] = gn[i];
        wts[i] = gw[i];
    }
    return XF_OK;
}

XfStatus XfQuad_GaussOver(int32_t dim, int32_t n, double* nodes, double* wts,
                          int32_t* count)
{
    if (dim < 1 || dim > 3 || n < 1 || n > XF_QUAD_MAX_NODE || nodes == nullptr
        || wts == nullptr) {
        return XF_BAD_PARAM;
    }
    // ⚠ 上限按**总点数**判定而非每维点数（头文件 @note）：3 维各 8 点即 512 点，
    //   判错的后果是写穿调用方缓冲——那是不可能被测试发现的崩溃。
    int32_t total = 1;
    for (int32_t d = 0; d < dim; ++d) {
        total *= n;
    }
    if (total > XF_QUAD_MAX_NODE) {
        return XF_BAD_PARAM;
    }

    double g[XF_QUAD_MAX_NODE];
    double gw[XF_QUAD_MAX_NODE];
    const XfStatus st = XfQuad_Gauss(n, g, gw);
    if (st != XF_OK) {
        return st;
    }

    double pn[XF_QUAD_MAX_NODE * 3];
    double pw[XF_QUAD_MAX_NODE];
    for (int32_t k = 0; k < total; ++k) {
        int32_t rem = k;
        double w = 1.0;
        for (int32_t d = dim - 1; d >= 0; --d) {   // 行主序，末维变化最快
            const int32_t idx = rem % n;
            rem /= n;
            pn[k * dim + d] = g[idx];
            w *= gw[idx];
        }
        pw[k] = w;
    }
    for (int32_t k = 0; k < total; ++k) {
        for (int32_t d = 0; d < dim; ++d) {
            nodes[k * dim + d] = pn[k * dim + d];
        }
        wts[k] = pw[k];
    }
    if (count != nullptr) {
        *count = total;
    }
    return XF_OK;
}

XfStatus XfQuad_NewtonCotes(int32_t nSub, int32_t order, double* nodes,
                            double* wts, int32_t* count)
{
    if (nodes == nullptr || wts == nullptr || nSub < 1
        || (order != 2 && order != 4 && order != 6)) {
        return XF_BAD_PARAM;
    }
    // 每块面板占 order/2 个子区间。分段数不足一块者**拒绝**而非静默降阶——
    // 静默把 Boole 换成 Simpson，会让调用方拿到一个它没要过的规则且无从察觉。
    // Sub-intervals per panel: trapezoid 1, Simpson 2, Boole **4** (NOT
    // order/2=3 -- that misreads "half the degree"; classical Boole spans 4).
    const int32_t panel = (order == 6) ? 4 : order / 2;
    int32_t eff = nSub;
    if (order == 4) {
        eff = nSub - (nSub % 2);            // 奇数分段向下取整（阶次不变）
        if (eff < 2) {
            return XF_BAD_PARAM;
        }
    } else if (order == 6) {
        eff = nSub - (nSub % 4);
        if (eff < 4) {
            return XF_BAD_PARAM;
        }
    }
    const int32_t nn = eff + 1;
    const double h = 2.0 / static_cast<double>(eff);    // [-1,1] 上的步长
    for (int32_t i = 0; i < nn; ++i) {
        nodes[i] = -1.0 + h * static_cast<double>(i);
        wts[i] = 0.0;
    }
    for (int32_t p = 0; p < eff / panel; ++p) {
        const int32_t b = p * panel;
        if (order == 2) {
            wts[b] += 0.5 * h;
            wts[b + 1] += 0.5 * h;
        } else if (order == 4) {
            const double c = h / 3.0;
            wts[b] += c;
            wts[b + 1] += 4.0 * c;
            wts[b + 2] += c;
        } else {
            const double c = 2.0 * h / 45.0;
            wts[b] += 7.0 * c;
            wts[b + 1] += 32.0 * c;
            wts[b + 2] += 12.0 * c;
            wts[b + 3] += 32.0 * c;
            wts[b + 4] += 7.0 * c;   // Boole: 7,32,12,32,7
        }
    }
    if (count != nullptr) {
        *count = nn;
    }
    return XF_OK;
}

XfStatus XfQuad_SimpsonAdaptive(XfQuadIntegrandFn fn, void* ctx, double a,
                                double b, double tol, double* out)
{
    if (fn == nullptr || out == nullptr || qfin(a) == false || qfin(b) == false
        || qfin(tol) == false) {
        return XF_BAD_PARAM;
    }
    if (a == b) {
        *out = 0.0;
        return XF_OK;
    }
    const double len = (b > a) ? (b - a) : (a - b);
    const double tolAbs = (tol > 0.0) ? tol : (XF_MATH_NOISE_FLOOR * len);
    if (tolAbs <= 0.0) {
        *out = 0.0;      // 区间退化到机器精度以下
        return XF_OK;
    }

    AdaptCtx ac{};
    ac.fn = fn;
    ac.ctx = ctx;
    ac.samples = 3;
    const double fa = fn(a, ctx);
    const double fm = fn(0.5 * (a + b), ctx);
    const double fb = fn(b, ctx);
    if (qfin(fa) == false || qfin(fm) == false || qfin(fb) == false) {
        ac.overflowed = true;
    }
    const double whole = (b - a) * (fa + 4.0 * fm + fb) / 6.0;
    double val = 0.0;
    if (adaptiveRecurse(ac, a, b, fa, fm, fb, whole, tolAbs, 0, &val) == false) {
        return XF_MATH_NO_CONVERGE;     // 触顶：合法数值结果，不写出参
    }
    if (ac.overflowed != false) {
        *out = 0.0;
        return XF_OVERFLOW;             // 豁免：仍写出参
    }
    *out = val;
    return XF_OK;
}

XfStatus XfQuad_GaussTriangle(int32_t n, double* nodes, double* wts)
{
    if (nodes == nullptr || wts == nullptr) {
        return XF_BAD_PARAM;
    }
    // 只接受对称规则集合 {1,2,3,4,6}；5/7 点无对称规则，头文件明文拒绝
    switch (n) {
    case 1:
        nodes[0] = 1.0 / 3.0;
        nodes[1] = 1.0 / 3.0;
        wts[0] = 1.0;
        return XF_OK;
    case 2: {
        // 两点一阶规则（**本文件解析导出**）：2 点规则不可能是 S3 全对称的
        //   （单点在 S3 下的轨道大小只有 1 或 3，凑不出 2），故取**换位对称**
        //   λ₂↔λ₃：P₁ = (1/3, 1/2, 1/6)、P₂ = (1/3, 1/6, 1/2)，权重各 1/2。
        // 矩条件：等权两点下 E[λ₂] = E[λ₃] = (1−E[λ₁])/2，令 E[λ₁] = 1/3
        //   即得 E[λ₁] = E[λ₂] = E[λ₃] = 1/3（**一阶精确**）；又 E[λ₁²] = 1/9
        //   ≠ 1/6，故精度止于一阶（二阶由 n=3 承担）。
        // ⚠ 旧规则取 (2/3,1/6,1/6) 与 (1/6,2/3,1/6)：E[λ₁] = 5/12 ≠ 1/3，
        //   连重心坐标的均值都不对——那是**对称性缺陷**，不是精度问题。
        const double a = 1.0 / 3.0;
        const double b = 1.0 / 2.0;
        const double c = 1.0 / 6.0;
        nodes[0] = a; nodes[1] = b;
        nodes[2] = a; nodes[3] = c;
        wts[0] = 0.5;
        wts[1] = 0.5;
        return XF_OK;
    }
    case 3: {
        // 三点二阶规则（**本文件解析导出**）：取循环对称（C3）的三点
        //   (a,b,c)、(b,c,a)、(c,a,b)，权重恒 1/3。
        // 矩条件：E[λ₁] = 1/3 对任意 a+b+c=1 自动成立；
        //         E[λ₁²] = 1/6 ⇒ (a²+b²+c²)/3 = 1/6；
        //         E[λ₁λ₂] = 1/12 与上式同源（非独立条件）。
        // 取 c = 1/3，则 a+b = 2/3 且 ab = 1/36 ⇒ a,b = 1/3 ± √3/6。
        const double r3 = 1.7320508075688772935;
        const double a = 1.0 / 3.0 + r3 / 6.0;
        const double b = 1.0 / 3.0 - r3 / 6.0;
        const double c = 1.0 / 3.0;
        const double w = 1.0 / 3.0;
        nodes[0] = a; nodes[1] = b;
        nodes[2] = b; nodes[3] = c;
        nodes[4] = c; nodes[5] = a;
        wts[0] = w;
        wts[1] = w;
        wts[2] = w;
        return XF_OK;
    }
    case 4: {
        // 四点二阶规则（**本文件解析导出**）：形心 + 三点循环轨道 (a,t,t)。
        // 矩条件 Σw = 1 与 E[λ₁²] = 1/6 给出 w₁ = (1/18)/(a²+2t²−1/3)；
        // 取 a = 3/4 使全部权重为正（负权重的 Runge 风险见文件头第四段）：
        //   t = 1/8，w₁ = 16/75，w₀ = 9/25。
        const double a = 3.0 / 4.0;
        const double t = 1.0 / 8.0;
        const double w0 = 9.0 / 25.0;
        const double w1 = 16.0 / 75.0;
        nodes[0] = 1.0 / 3.0; nodes[1] = 1.0 / 3.0;
        nodes[2] = a; nodes[3] = t;
        nodes[4] = t; nodes[5] = a;
        nodes[6] = t; nodes[7] = t;
        wts[0] = w0;
        wts[1] = w1;
        wts[2] = w1;
        wts[3] = w1;
        return XF_OK;
    }
    case 6: {
        // 六点四阶规则：两个三点循环轨道（表值，权重之和 = 1）
        const double a = 0.445948490915965;
        const double ca = 1.0 - 2.0 * a;
        const double b = 0.091576213509771;
        const double cb = 1.0 - 2.0 * b;
        const double w1 = 0.223381589678011;
        const double w2 = 0.109951743655322;
        nodes[0] = a;  nodes[1] = a;
        nodes[2] = a;  nodes[3] = ca;
        nodes[4] = ca; nodes[5] = a;
        nodes[6] = b;  nodes[7] = b;
        nodes[8] = b;  nodes[9] = cb;
        nodes[10] = cb; nodes[11] = b;
        wts[0] = w1;
        wts[1] = w1;
        wts[2] = w1;
        wts[3] = w2;
        wts[4] = w2;
        wts[5] = w2;
        return XF_OK;
    }
    default:
        return XF_BAD_PARAM;
    }
}

XfStatus XfQuad_GaussTet(int32_t n, double* nodes, double* wts)
{
    if (nodes == nullptr || wts == nullptr) {
        return XF_BAD_PARAM;
    }
    switch (n) {
    case 1:
        nodes[0] = 0.25;
        nodes[1] = 0.25;
        nodes[2] = 0.25;
        wts[0] = 1.0;
        return XF_OK;
    case 2: {
        // 两点一阶规则（**本文件解析导出**）：等权两点要求
        // λᵢ(P₁)+λᵢ(P₂) = 1/2 对四个重心坐标同时成立，取
        //   P₁ = (1/2, 1/6, 1/6, 1/6)，P₂ = (0, 1/3, 1/3, 1/3)，权重各 1/2。
        nodes[0] = 0.5;  nodes[1] = 1.0 / 6.0; nodes[2] = 1.0 / 6.0;
        nodes[3] = 0.0;  nodes[4] = 1.0 / 3.0; nodes[5] = 1.0 / 3.0;
        wts[0] = 0.5;
        wts[1] = 0.5;
        return XF_OK;
    }
    case 3: {
        // 三点一阶规则（**本文件解析导出**）：三点等权的对称族只能是
        // (a,a,b) 的三个置换，矩条件给出 2a + b = 3/4。取 b = 1/8 ⇒ a = 5/16
        //   （三点全在内部，避免边界点的退化雅可比）。
        const double a = 5.0 / 16.0;
        const double b = 1.0 / 8.0;
        const double w = 1.0 / 3.0;
        nodes[0] = a; nodes[1] = a; nodes[2] = b;
        nodes[3] = a; nodes[4] = b; nodes[5] = a;
        nodes[6] = b; nodes[7] = a; nodes[8] = a;
        wts[0] = w;
        wts[1] = w;
        wts[2] = w;
        return XF_OK;
    }
    case 4: {
        // 四点二阶规则（表值，权重之和 = 1）
        const double a = 0.585410196624969;
        const double b = 0.138196601125010;
        const double w = 0.25;
        nodes[0] = a;  nodes[1] = b; nodes[2] = b;
        nodes[3] = b;  nodes[4] = a; nodes[5] = b;
        nodes[6] = b;  nodes[7] = b; nodes[8] = a;
        nodes[9] = b; nodes[10] = b; nodes[11] = b;
        wts[0] = w;
        wts[1] = w;
        wts[2] = w;
        wts[3] = w;
        return XF_OK;
    }
    default:
        return XF_BAD_PARAM;
    }
}

XfStatus XfQuad_Integrate(XfQuadIntegrandFn fn, void* ctx, double a, double b,
                          int32_t n, double* out)
{
    if (fn == nullptr || out == nullptr || n < 1 || n > XF_QUAD_MAX_NODE
        || qfin(a) == false || qfin(b) == false) {
        return XF_BAD_PARAM;
    }
    double g[XF_QUAD_MAX_NODE];
    double gw[XF_QUAD_MAX_NODE];
    const XfStatus st = XfQuad_Gauss(n, g, gw);
    if (st != XF_OK) {
        return st;
    }
    const double half = 0.5 * (b - a);
    const double mid = 0.5 * (a + b);
    double sum = 0.0;
    bool bad = false;
    for (int32_t i = 0; i < n; ++i) {
        const double v = fn(mid + half * g[i], ctx);
        if (qfin(v) == false) {
            bad = true;
        }
        sum += gw[i] * v;
    }
    *out = sum * half;         // XF_OVERFLOW 豁免：仍写出参
    if (bad != false || qfin(sum) == false) {
        return XF_OVERFLOW;
    }
    return XF_OK;
}

XfStatus XfQuad_Register(const char* name, XfQuadFillFn fn)
{
    if (name == nullptr || fn == nullptr || name[0] == '\0') {
        return XF_BAD_PARAM;
    }
    seedRegistry();
    const int32_t cnt = ruleCount();
    int32_t pos = cnt;
    for (int32_t i = 0; i < cnt; ++i) {
        const int32_t d = cmpName(ruleTable()[i].name, name);
        if (d == 0) {
            return XF_BAD_PARAM;      // 同名重复注册被拒：名字即契约
        }
        if (d > 0) {
            pos = i;                  // 保持升序插入（查找按升序提前退出）
            break;
        }
    }
    if (cnt >= kRuleMax) {
        return XF_OOM;                // 容量溢出（定长表，无分配路径）
    }
    for (int32_t i = cnt; i > pos; --i) {
        ruleTable()[i] = ruleTable()[i - 1];
    }
    ruleTable()[pos].name = name;
    ruleTable()[pos].fn = fn;
    ruleTable()[pos].maxPts = -1;
    ruleCount() = cnt + 1;
    return XF_OK;
}

XfStatus XfQuad_Ask(const char* name, XfQuadFillFn* fn)
{
    if (name == nullptr || fn == nullptr || name[0] == '\0') {
        return XF_BAD_PARAM;
    }
    const int32_t idx = findRule(name);
    if (idx < 0) {
        return XF_NOT_IMPLEMENTED;     // MILD：可换规则重试（头文件明文语义）
    }
    *fn = ruleTable()[idx].fn;
    return XF_OK;
}

XfStatus XfQuad_AskCount(const char* name, int32_t* maxPts)
{
    if (name == nullptr || maxPts == nullptr || name[0] == '\0') {
        return XF_BAD_PARAM;
    }
    const int32_t idx = findRule(name);
    if (idx < 0) {
        return XF_NOT_IMPLEMENTED;
    }
    RuleEntry& e = ruleTable()[idx];
    if (e.maxPts > 0) {
        *maxPts = e.maxPts;
        return XF_OK;
    }
    // 点数上限在注册时不可得（注册只给名字与生成器），故**惰性探测**：自上限
    // 往下试，取第一个成功的点数。生成器契约保证失败不写出参，故探测对调用方
    // 缓冲区无副作用；结果缓存进条目，故只在编排期发生一次。
    double nodes[XF_QUAD_MAX_NODE];
    double wts[XF_QUAD_MAX_NODE];
    for (int32_t k = XF_QUAD_MAX_NODE; k >= 1; --k) {
        if (e.fn(k, nodes, wts) == XF_OK) {
            e.maxPts = k;
            *maxPts = k;
            return XF_OK;
        }
    }
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
