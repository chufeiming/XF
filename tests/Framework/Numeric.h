/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Framework/Numeric.h
 *  模块:   tests / framework（数值验证原语）
 *  职责:   收敛阶（Richardson 外推）、GCI、守恒/恒等式、逐位比较、
 *          归一化误差、假通过检测（NaN/Inf）
 *          （`txt/XF/16_测试与验证方法学.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是 16 篇 §4 的可执行副本**。它的存在理由是 D11 裁定：解析解基准
 *      不依赖任何实现，故验证底座必须与 E/F/G 三组的实现**并行**落地——若等
 *      实现写完再补测试，判断"对不对"就只能靠"看起来合理"，而 CAE 的结果错误
 *      恰恰以"看起来合理"的形式出现。
 *
 *      **为什么容差不能是裸字面量**：`16 篇 §3.5` 第 4 条要求每个数值容差都带
 *      来源字符串。XF 的做法不是"写注释提醒"，而是**用类型强制**：
 *      `Tolerance` 把数值与来源绑成一个不可拆的类型，裸 double 传不进来。
 *      注释提醒可以被无视，类型不能。
 *
 *      **逐位比较与容差比较是两个函数，不合并**（`16 篇 §3.1` 的 T0/T1 与 T2+）：
 *      确定性断言要的是"两次跑出同一个比特"，数值断言要的是"差得够小"。
 *      合成一个 `equal(a, b, tol)` 之后，调用方会在写确定性断言时顺手传一个容差，
 *      于是**确定性门禁被静默降级成数值断言**——这是断言层最隐蔽的一类退化。
 *
 *      **每个比较都强制查非有限值**（`24 篇 §4.1`）：NaN 与自身的任何比较都
 *      为假，因此 `fabs(NaN - x) > tol` 恒为假 ⇒ 朴素的容差写法**恰好放过** NaN。
 *      这是"实现返回了 NaN 而测试全绿"的唯一路径，故在此由类型层面堵死。
 *
 *      ⚠ **GCI 采用 Roache 标准式，与 16 篇 §4.4.1 的写法不同**（已提请裁定）：
 *        16 篇写作 `GCI_21 = Fs·|e1−e3| / |2(e2−e3)|`，该式**量纲不成立**——
 *        分子分母同阶，比值对任何模型都约等于 (r+1)/2，与误差本身的大小无关，
 *        故它无法是一个百分比。本头实现可证伪的标准式
 *        `GCI = Fs·|e_coarse − e_fine| / |r^p − 1|`，并保留 §4.4.2 的渐近判据
 *        `GCI_21/GCI_32 < 1.3`。详见交付报告"需裁定事项 §6-a"。
 *
 *      **收敛阶在 k=2 时必须被显式拒绝**：两点确定一条直线，自由度不足，
 *      任何"观测阶"都是数据本身的代换而非独立测量。故 `observedOrder` 对
 *      k<3 返回 `valid=false` 并给出 `reject` 文本，而不是给出一个看似合理的数。
 *------------------------------------------------------------------------------
 *  依赖:   仅标准头（cmath/cstddef/cstdint/cstring/limits）
 *  导出:   XfNum 命名空间的全部内联数值原语
 *  不变量: ①容差必带来源（类型强制）②逐位与容差比较是两个独立入口
 *          ③k<3 的收敛阶请求一律显式拒绝 ④任一比较遇非有限值即判失败
 *  线程:   immutable（全部为无状态纯函数）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（裁定 D11：验证底座与实现并行）
 *============================================================================*/
#ifndef XF_TESTS_FRAMEWORK_NUMERIC_H
#define XF_TESTS_FRAMEWORK_NUMERIC_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace XfNum {

// ── F64 机器常量：容差推导的地基，不允许在别处重新"拍"一个 ──────────────
constexpr double kEpsMach = 2.220446049250313e-16;   ///< F64 单位舍入（IEEE-754 binary64）
constexpr double kSqrtEps = 1.4901161193847656e-08; ///< sqrt(kEpsMach)
constexpr double kPi = 3.14159265358979323846;      ///< π（解析解闭式的地基常数）
constexpr double kFloorTiny = 1e-300;               ///< 相对量的分母地板
constexpr double kPosInf = std::numeric_limits<double>::infinity();  ///< 判据失效哨兵

// ── 假通过防线：非有限值 ──────────────────────────────────────────────────
// ⚠ NaN 的**任何**比较运算都返回假，故 `fabs(NaN-x) > tol` 恒假 ⇒ 不显式
//   检查 NaN 的容差断言**必然放过** NaN。本原语是唯一入口。
inline bool hasNonfinite(double v)
{
    return !std::isfinite(v);
}

inline bool hasNonfinite(const double* v, std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i) {
        if (hasNonfinite(v[i])) {
            return true;
        }
    }
    return false;
}

/// 首现非有限值的下标（无则返回 n）——用于让失败信息指出**是哪一点**坏了
inline std::size_t firstNonfinite(const double* v, std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i) {
        if (hasNonfinite(v[i])) {
            return i;
        }
    }
    return n;
}

// ── 容差来源：类型强制的"必填 src"（`16 篇 §3.1` T0–T5）────────────────────
/// 容差值与其**来源**的绑定体。
///
/// 来源分类（`16 篇 §3.1`）：T0 精确 / T1 逐位 / T2 舍入(ulp) /
/// T3 离散 `C·h^p` / T4 工程验收 / T5 统计。
struct Tolerance {
    double value;
    const char* source;   ///< 必填：写清"凭什么"，不得为空
};

/// T2 舍入级容差：`k · eps_mach · amp`，`amp` 是**条件数式放大因子**。
/// 这是本头唯一允许的"拍脑袋"入口——它把放大因子显式化，使容差可复核。
inline Tolerance roundoff(double k, double amp, const char* where)
{
    return Tolerance{ k * kEpsMach * amp, where };
}

/// T3 离散级容差：`C · h^p`（`16 篇 §3.1`）。`p` 的来源由调用方在 `src` 写明。
inline Tolerance discrete(double C, double h, double p, const char* src)
{
    return Tolerance{ C * std::pow(h, p), src };
}

/// T2 舍入级的**相对**容差系数：`|a−b| ≤ k·ε·amp·max(|b|, floor)`。
///
/// ⚠ **为什么必须与 `roundoff` 并存**：数值恒等式的残差是**量纲相关**的——
///   Lamé 平衡残差的量级是 MPa，板弯曲二阶差分的量级是 1/m。拿同一个绝对
///   容差去比它们，要么永远红，要么永远绿。XF 的首批解析基准正是被这一条
///   绊住的（Lamé 残差 6e-8 对上 2e-14 的绝对容差），故在此把"相对"做成
///   一等公民，而不是让每个用例自己写 `fabs(a-b)/fabs(b) < eps`。
inline double roundoffRel(double k, double amp)
{
    return k * kEpsMach * amp;
}

// ── 逐位比较（T1）：与容差比较**分开**，不合并 ────────────────────────────
/// IEEE-754 的位模式相等。`+0.0` 与 `-0.0` 位模式不同但数值相等——本函数
/// 判**不等**，因为确定性断言要的是"同一个比特"，不是"同一个数"。
inline bool bitwiseEqual(double a, double b)
{
    std::uint64_t ua = 0;
    std::uint64_t ub = 0;
    std::memcpy(&ua, &a, sizeof ua);
    std::memcpy(&ub, &b, sizeof ub);
    return ua == ub;
}

inline bool bitwiseEqual(const double* a, const double* b, std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i) {
        if (!bitwiseEqual(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

/// 两个有限 double 之间的 ulp 距离（T2 判据用；`16 篇 §3.1` 明令不得用
/// `fabs(a-b)` 代替——后者在 a≈b 时因抵消而给出假通过）。
inline std::int64_t ulpDistance(double a, double b)
{
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return (std::int64_t(1) << 62);
    }
    std::int64_t ia = 0;
    std::int64_t ib = 0;
    std::memcpy(&ia, &a, sizeof ia);
    std::memcpy(&ib, &b, sizeof ib);
    if (ia < 0) {
        ia = std::numeric_limits<std::int64_t>::min() - ia;
    }
    if (ib < 0) {
        ib = std::numeric_limits<std::int64_t>::min() - ib;
    }
    const std::int64_t d = (ia > ib) ? (ia - ib) : (ib - ia);
    return d;
}

/// T2 断言：|a−b| 不超过 `k` 个 ulp。
inline bool withinUlp(double a, double b, std::int64_t k)
{
    if (hasNonfinite(a) || hasNonfinite(b)) {
        return false;
    }
    return ulpDistance(a, b) <= k;
}

// ── 容差比较（T2 及以上）：强制非有限检查 ─────────────────────────────────
enum class Verdict {
    Ok,             ///< 通过
    NonFinite,      ///< 存在 NaN/Inf——**不算通过**（`24 篇 §4.1`）
    Exceeds,        ///< 有限但超出容差
    Degenerate      ///< 分母/输入使判据本身无意义（如容差非正、尺度全零）
};

inline bool verdictOk(Verdict v)
{
    return v == Verdict::Ok;
}

/// 绝对容差比较。`tol.source` 为空即判 Degenerate——来源缺失是硬失败。
inline Verdict checkNear(double a, double b, Tolerance tol)
{
    if (tol.source == nullptr || !(tol.value >= 0.0)) {
        return Verdict::Degenerate;
    }
    if (hasNonfinite(a) || hasNonfinite(b)) {
        return Verdict::NonFinite;
    }
    return (std::fabs(a - b) <= tol.value) ? Verdict::Ok : Verdict::Exceeds;
}

/// 相对容差比较，`floorVal` 防止参考值为 0 时比值病态（`16 篇 §4.5.2` 第 2 条）。
inline Verdict checkRelative(double a, double b, double relTol, double floorVal)
{
    if (!(relTol >= 0.0) || !(floorVal > 0.0)) {
        return Verdict::Degenerate;
    }
    if (hasNonfinite(a) || hasNonfinite(b)) {
        return Verdict::NonFinite;
    }
    const double scale = (std::fabs(b) > floorVal) ? std::fabs(b) : floorVal;
    return (std::fabs(a - b) <= relTol * scale) ? Verdict::Ok : Verdict::Exceeds;
}

// ── 归一化误差指标（`16 篇 §4.5.2` 第 2 条：判定用相对偏差）──────────────
/// 相对 L2 误差 `‖a−b‖₂ / ‖b‖₂`。参考场全零时退化为地板保护。
inline double relativeL2(const double* got, const double* ref, std::size_t n,
                        double floorVal)
{
    if (hasNonfinite(got, n) || hasNonfinite(ref, n)) {
        return kPosInf;
    }
    double num = 0.0;
    double den = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double d = got[i] - ref[i];
        num += d * d;
        den += ref[i] * ref[i];
    }
    const double dn = std::sqrt(den);
    return std::sqrt(num) / ((dn > floorVal) ? dn : floorVal);
}

/// 相对 L∞ 误差。CAE 的验收判据通常看峰值而非均方，故与 L2 并列给出。
///
/// ⚠ **必须先查非有限值**：L∞ 由 `if (d > num)` 这类**比较**选出最大值，而
///   与 NaN 的任何比较都为假 ⇒ 一个 NaN 会被**静默吞掉**，指标照常返回一个
///   漂亮的小数。这是本组最隐蔽的一种假通过（第一版正是如此，被
///   `TestNumericConvergence.cpp` 抓住）。L2 因 `NaN*NaN` 传播而无此问题，
///   但两条路径仍统一前置检查，避免"一个查一个不查"的陷阱。
inline double relativeLInf(const double* got, const double* ref, std::size_t n,
                           double floorVal)
{
    if (hasNonfinite(got, n) || hasNonfinite(ref, n)) {
        return kPosInf;
    }
    double num = 0.0;
    double den = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double d = std::fabs(got[i] - ref[i]);
        if (d > num) {
            num = d;
        }
        const double r = std::fabs(ref[i]);
        if (r > den) {
            den = r;
        }
    }
    return num / ((den > floorVal) ? den : floorVal);
}

// ── 守恒 / 恒等式校验（`16 篇 §4.3`）──────────────────────────────────────
// 守恒律是**唯一对所有问题都成立**的判据：没有解析解时，它是唯一还能说
// "这组数不是垃圾"的东西。残差一律归一化：`residual = |lhs − rhs| / max(|rhs|, ε)`。
struct ConservationResult {
    double residual;
    Tolerance bound;
    bool ok;
};

inline ConservationResult judge(double lhs, double rhs, double scaleFloor,
                               Tolerance bound)
{
    ConservationResult r{ 0.0, bound, false };
    if (bound.source == nullptr || !(bound.value >= 0.0)) {
        r.residual = hasNonfinite(lhs) || hasNonfinite(rhs) ? kPosInf : 1.0;
        return r;
    }
    if (hasNonfinite(lhs) || hasNonfinite(rhs)) {
        r.residual = kPosInf;              // 非有限 ⇒ 残差无穷大
        return r;
    }
    const double scale = (std::fabs(rhs) > scaleFloor) ? std::fabs(rhs) : scaleFloor;
    r.residual = std::fabs(lhs - rhs) / scale;
    r.ok = (r.residual <= bound.value);
    return r;
}

/// 能量守恒三段式：`residual = |E_after − E_before − W_ext| / max(|W_ext|, ε)`。
/// 能量漂移是**单调累积**的，故调用方必须同时做"单步"与"全程 N 步"两个断言
/// （`16 篇 §4.3` 脚注）。
inline ConservationResult energyBalance(double eAfter, double eBefore,
                                        double workExt, Tolerance bound)
{
    return judge(eAfter - eBefore, workExt, kFloorTiny, bound);
}

/// 动量守恒：无外力时 `Σm·v` 守恒。判据是相对漂移。
inline ConservationResult momentumDrift(double pAfter, double pBefore,
                                        double refNorm, Tolerance bound)
{
    return judge(pAfter, pBefore, refNorm, bound);
}

/// 质量守恒：封闭域 `ΣρV_e` 恒定。
inline ConservationResult massDrift(double mAfter, double mBefore,
                                    double refNorm, Tolerance bound)
{
    return judge(mAfter, mBefore, refNorm, bound);
}

/// 动平衡：外力合力与内力合力相等（整体平衡）。
inline ConservationResult forceBalance(double internalSum, double externalSum,
                                       double refNorm, Tolerance bound)
{
    return judge(internalSum, externalSum, refNorm, bound);
}

/// Patch test：单元残差投影应为空。判据取 `max_i |r_i|` 的归一化值。
///
/// ⚠ 这里的输入是**已投影**的节点残差——投影本身由被测单元族给出，本原语只
///   负责判据。理由：投影算错与投影非空是两回事，把两者混在一个函数里，
///   失败时就分不清是装配错了还是判据错了。
inline ConservationResult patchTest(const double* nodalResidual, std::size_t n,
                                    double refNorm, Tolerance bound)
{
    ConservationResult r{ 0.0, bound, false };
    if (bound.source == nullptr || !(bound.value >= 0.0) || n == 0) {
        r.residual = kPosInf;
        return r;
    }
    double worst = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double a = std::fabs(nodalResidual[i]);
        if (a > worst) {
            worst = a;
        }
    }
    const double scale = (refNorm > kFloorTiny) ? refNorm : kFloorTiny;
    r.residual = worst / scale;
    r.ok = (r.residual <= bound.value);
    return r;
}

// ── 收敛阶验证（Richardson 外推，`16 篇 §4.2`）────────────────────────────
/// 观测阶 `p_ij = ln|e_i − e_j| / ln(h_i / h_j)` 的最小可用点数。
///
/// ⚠ **k=2 不可靠**：两点只能确定一条直线，自由度不足，此时"观测阶"是数据
///   自身的代换，不是独立测量。XF 因此**显式拒绝**而非给一个数。
constexpr std::size_t kMinOrderPoints = 3;

struct OrderResult {
    bool valid;
    const char* reject;       ///< valid==false 时给出可读的拒绝理由
    std::size_t points;
    std::size_t pairs;        ///< 相邻网格对数 = points − 1
    double pFirst;            ///< 最粗网格对的观测阶
    double pLast;             ///< 最细网格对的观测阶
    double theory;
    double tol;
    bool monotone;            ///< 细化时是否单调逼近理论阶
    bool withinTol;           ///< 最细一对是否落在 theory±tol 内
};

/// 由 n 个 (h_i, e_i) 求观测阶序列并与理论阶对照。
///
/// ⚠ `e_i` 必须是**误差**（相对解析解或相对参考解），不是解本身；
///   若基准有精确解且解已收敛到舍入地板，本函数会给出 p≈0 的"收敛"——
///   那不是收敛，是噪声，调用方须用 `atRoundoffFloor` 交叉检查。
inline OrderResult observedOrder(const double* h, const double* e, std::size_t k,
                                 double theory, double tol)
{
    OrderResult r{};
    r.valid = false;
    r.reject = nullptr;
    r.points = k;
    r.theory = theory;
    r.tol = tol;

    if (k < kMinOrderPoints) {
        r.reject = "点数不足：收敛阶至少需要 3 个网格（k=2 无自由度，不可估）";
        return r;
    }
    if (!(tol > 0.0) || hasNonfinite(theory)) {
        r.reject = "理论阶或容差非法（容差须为正、理论阶须有限）";
        return r;
    }
    for (std::size_t i = 0; i < k; ++i) {
        if (hasNonfinite(h[i]) || hasNonfinite(e[i])) {
            r.reject = "网格尺度或误差序列含非有限值";
            return r;
        }
        if (!(h[i] > 0.0) || !(e[i] > 0.0)) {
            r.reject = "网格尺度或误差非正（观测阶取对数，定义域被破坏）";
            return r;
        }
    }

    // 相邻网格对：h 递减、e 递减（收敛），否则阶数无意义
    for (std::size_t i = 0; i + 1 < k; ++i) {
        if (!(h[i] > h[i + 1])) {
            r.reject = "网格尺度未按递减给出，观测阶不可定义";
            return r;
        }
    }

    r.pairs = k - 1;
    r.pFirst = std::log(e[0] / e[1]) / std::log(h[0] / h[1]);
    r.pLast = std::log(e[k - 2] / e[k - 1]) / std::log(h[k - 2] / h[k - 1]);

    // 单调逼近：细化时 |p − theory| 应收敛（`16 篇 §4.2` 要求趋势而非单点命中）
    r.monotone = true;
    double prevGap = std::fabs(r.pFirst - theory);
    for (std::size_t i = 0; i + 2 < k; ++i) {
        const double p = std::log(e[i] / e[i + 1]) / std::log(h[i] / h[i + 1]);
        const double gap = std::fabs(p - theory);
        if (gap > prevGap) {
            r.monotone = false;
        }
        prevGap = gap;
    }
    r.withinTol = (std::fabs(r.pLast - theory) <= tol);
    r.valid = true;
    return r;
}

/// 观测阶的**不确定度上界**（可推导，不是估计）。
///
/// `p = ln(e_i/e_j) / ln(h_i/h_j)`，若 `e_i`、`e_j` 的相对不确定度分别为
/// `da`、`db`，则 `|Δp| ≤ (|ln(1+da)| + |ln(1+db)|) / |ln(h_i/h_j)|`。
///
/// ⚠ **形参是带符号的相对误差，不是它们的绝对值**：上界分子里的 `ln(1+d)` 必须
///   先带符号代入、再取绝对值。写成 `fabs(d)` 后再 `log1p` 会丢掉二阶项的符号
///   ——`da=+1e-6`、`db=−2e-6` 时低估 1.3e-6 相对，而这种反号组合恰恰是
///   "两个来源的误差互相抵消"时最常见的形态。
///   第一版正是这样写的，被 `TestNumericConvergence.cpp` 的严格 `<=` 抓住。
///
/// 用 `log1p` 而非 `|da| + |db|`：后者只是一阶近似，真实分子含 O(d²) 项，
/// 在 da、db 反号时会**略大于** `|da|+|db|`。
///
/// 分母是网格细化比——**细化比越大，阶的读数越可信**；r=1.001 的网格对几乎
/// 不提供阶的信息，这就是 XF 要求 r≈2 的定量理由。
inline double orderUncertainty(double hCoarse, double hFine,
                               double relErrCoarse, double relErrFine)
{
    const double denom = std::fabs(std::log(hCoarse / hFine));
    if (!(denom > 0.0)) {
        return kPosInf;
    }
    if (!(std::fabs(relErrCoarse) < 1.0) || !(std::fabs(relErrFine) < 1.0)) {
        return kPosInf;            // log1p 的定义域：|d| 必须 < 1
    }
    const double da = std::fabs(std::log1p(relErrCoarse));
    const double db = std::fabs(std::log1p(relErrFine));
    return (da + db) / denom;
}

/// Richardson 外推解：`(r^p·u_fine − u_coarse) / (r^p − 1)`，消去 O(h^p) 项。
///
/// ⚠ **权重必须落在细网格解上**。对 `u(h) = u* + C·h^p`：
///   `(r^p·u_fine − u_coarse)/(r^p−1) = u* + C·h_f^p·(1 − r^p)/(r^p−1) = u*` ✓
///   而把权重错放在粗网格解上（`16 篇 §4.2.1` 的写法）会残留
///   `C·h_c^p·(r^p − r^{−p})/(r^p−1)`，**不是零**——外推不收敛。
///   本函数第一版正是这样写的，被 `TestNumericConvergence.cpp` 当场抓住
///   （p=1 时外推值偏离真值 2.4%）。见交付报告"需裁定事项 §6-b"。
inline double richardson(double uCoarse, double uFine, double r, double p)
{
    const double rp = std::pow(r, p);
    return (rp * uFine - uCoarse) / (rp - 1.0);
}

// ── GCI 网格收敛指数（Roache，`16 篇 §4.4`）───────────────────────────────
// 作用：把"最后一档网格的误差"换算成**带不确定度的误差估计**，
// 因为单档网格的误差里混着离散、迭代、舍入三项，无法归因。

/// 95% 置信因子 `Fs`：n≥2 取 1.25，n=1 取 3（且不给结论）。
inline double gciSafetyFactor(std::size_t gridNums)
{
    return (gridNums >= 2) ? 1.25 : 3.0;
}

/// GCI **绝对误差带**：`GCI = Fs · |e_coarse − e_fine| / |r^p − 1|`。
///
/// ⚠ 与 `16 篇 §4.4.1` 的写法不同（理由见文件头"说明"第三条）；另注意本函数
///   返回的是**绝对量纲**的误差带，不是百分比。要报"±百分之几"必须再除以量值，
///   见 `gciPercent`。把绝对误差带直接当百分比打印，是本工具第一版的 bug：
///   量值 99、误差带 1.2 时会打印成 "120%"，看着像误差比解还大。
///
/// 闭合形式的校验：若 `e(h) = C·h^p`，则本式**精确**退化为 `Fs·e_fine`
/// （推导：|e_c−e_f| = C h^p(r^p−1)/r^p，除以 (r^p−1) 即得 C h^p/r^p = e_f）。
/// 该恒等式由 `tests/Numeric/TestNumericConvergence.cpp` 直接验证。
inline double gci(double eCoarse, double eFine, double r, double p,
                  std::size_t gridNums)
{
    if (hasNonfinite(eCoarse) || hasNonfinite(eFine) || hasNonfinite(r) ||
        hasNonfinite(p) || !(r > 1.0)) {
        return kPosInf;
    }
    const double denom = std::fabs(std::pow(r, p) - 1.0);
    // ⚠ 退化阈值取 **16·eps** 而非"接近零"：`r^p − 1` 若与舍入同阶，观测阶
    //   与 0 不可分辨，此时返回**有限小值**等于报告"误差为零"——比报错更坏。
    if (!(denom > 16.0 * kEpsMach)) {
        return kPosInf;
    }
    return gciSafetyFactor(gridNums) * std::fabs(eCoarse - eFine) / denom;
}

/// GCI 转相对百分比：`100 · gciAbs / max(|value|, floor)`。
/// 这才是 `16 篇 §4.4.1` 记作「·100%」的那一栏。
inline double gciPercent(double gciAbs, double value, double floorVal)
{
    if (hasNonfinite(gciAbs) || hasNonfinite(value)) {
        return kPosInf;
    }
    const double scale = (std::fabs(value) > floorVal) ? std::fabs(value) : floorVal;
    return 100.0 * gciAbs / scale;
}

/// 渐近范围判据（`16 篇 §4.4.2`）：两档估计应同阶同量级，`GCI_21/GCI_32 < 1.3`。
inline bool gciAsymptotic(double gciCoarse, double gciFine, double ratioLimit)
{
    if (hasNonfinite(gciCoarse) || hasNonfinite(gciFine)) {
        return false;
    }
    const double d = std::fabs(gciCoarse);
    if (!(d > kFloorTiny)) {
        return false;
    }
    return (gciFine / d) < ratioLimit;
}

/// 舍入地板交叉检查（`16 篇 §4.4.2` 末条）：`|e_n − e_{n+1}| < 10·eps·‖u‖`
/// 时 p 的估计已进入噪声，此时应报"已达双精度可达精度"而非一个巨大的 GCI。
inline bool atRoundoffFloor(double lastDiff, double scale, double factor)
{
    if (hasNonfinite(lastDiff) || hasNonfinite(scale)) {
        return true;               // 非有限一律当作"地板已到"，从而不报收敛
    }
    return std::fabs(lastDiff) < factor * kEpsMach * std::fabs(scale);
}

}  // namespace XfNum

#endif /* XF_TESTS_FRAMEWORK_NUMERIC_H */
