/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/Fatigue/Fatigue.cpp
 *  模块:   solver（L8 编排） / fatigue（疲劳评估：名义 S-N 路径）
 *  职责:   实现 `Fatigue.h` 的三个入口：配置默认值、Miner 累积损伤与总寿命
 *          反解、临界平面搜索（口径 = D-10 裁定 139）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是「真实实现」，不是桩**：三个入口从「恒返 XF_NOT_IMPLEMENTED」
 *      变成可验证的数值实现（闭式 oracle 见 `tests/Unit/Solver/TestFatigue.cpp`）。
 *
 *      **口径逐条对应裁定 139**（`docs/DEFECTS/evidence/fatigue_family_ruling.md`），
 *      **不自选任何口径**：① G-1 插值 = **log10–log10 分段线性**（σ 为自变量）
 *      （公式与「裁定同段算例互斥」的登记见 `LifeAtStress()` 的注释）；② G-2 谱
 *      布局 = **交错单数组**（`2i` = 循环数、`2i+1` = 应力幅），`kf` = 寿命上限；
 *      ③ 归约次序**写死**（幅值降序 → 循环数降序 → 原下标升序 ⇒ 全序 ⇒ 逐位
 *      可复现；零分配、零 RNG、无文件作用域可变状态）；④ G-13 单调性 = **严格
 *      递减**（只在**求值层**校验 ⇒ 违反即 `XF_INVALID_DATA`）；⑤ G-6/G-5 能力
 *      边界 = 本波**只支持 `XF_FAT_SN` + 临界平面 + 不修正平均应力**，其余
 *      `XF_NOT_IMPLEMENTED`（**不用名义应力近似**平均应力修正）。
 *
 *      **判定纪律不适用**（诚实边界）：`Defaults` / `Damage` 的原型**没有 ctx
 *      形参**；`CriticalPlane` 的 ctx 按裁定**不消费** ⇒ ⇒ 物理上无法写判定 ⇒
 *      **不伪造 ctx 通道**、不改签名（冻结头一字未动 ⇒ 零 ABI）。
 *
 *      **本文件与 `src/Solver/Fatigue/Stub.cpp` 暂时并存** ⇒ 链接期重复符号由
 *      负责人接线摘桩时解决（本波不改 `src/CMakeLists.txt`）。
 *------------------------------------------------------------------------------
 *  依赖:   solver/fatigue（include/XF/Solver/Fatigue.h）
 *  导出:   XfFatigue_Defaults、XfFatigue_Damage、XfFatigue_CriticalPlane
 *  不变量: 同一输入 ⇒ 出参逐位可复现；失败一律**不写出参**（保持原值）；
 *          损伤 ≥ 0；寿命 ≥ 0 且 ≤ kf；临界平面法向为单位向量
 *  线程:   immutable（无族私有状态 ⇒ 纯函数式计算；调用方可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 139 · `FATIGUE-IMPL-AB`）：三个入口的
 *                      真实实现（默认值 / Miner 累积损伤 + 寿命反解 / 临界平面）
 *============================================================================*/
#include "XF/Solver/Fatigue.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

// ── 实现常量（**编译期常量** ⇒ 无文件作用域可变状态）────────────────────────

/// 曲线的**最大点数**（`XfFatigueCurve` 的数组容量）
constexpr int32_t kCurveMaxPoints = 32;
/// 临界平面的**扫描步数**（裁定 139：θ_k = k·π/36，k = 0..35 ⇒ 恰好覆盖 [0,π)）
constexpr int32_t kPlaneScanSteps = 36;
/// 平面内主方向的**退化阈值**（‖e1 − (e1·n)n‖ 小于此值 ⇒ 改用 e2 同法）
constexpr double kPlaneDegenerate = 1e-12;
/// 向量**退化阈值**（范数小于此值 ⇒ 视为零向量）
constexpr double kVectorDegenerate = 1e-12;
/// Jacobi 特征分解的**最大扫描轮数**（3×3 ⇒ 数十轮内必收敛）
constexpr int32_t kJacobiMaxSweeps = 32;
/// Jacobi 特征分解的**收敛阈值**（相对 ⇒ 与矩阵尺度无关）
constexpr double kJacobiTolerance = 1e-15;
/// 特征值**并列**的判定阈值（相对 ⇒ 与量级无关）
constexpr double kEigenTieTolerance = 1e-12;
/// π（**编译期常量** ⇒ 逐位可复现；不用运行期 `acos(-1)`）
constexpr double kPi = 3.14159265358979323846;

/// 三维向量的点积
inline double Dot3(const double a[3], const double b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/// 三维向量的模长
inline double Norm3(const double a[3])
{
    return std::sqrt(Dot3(a, a));
}

/// 曲线数据的**结构性合法性**（版本化尺寸 / 点数范围 / 应力幅严格升序）
///
/// ⚠ **升序口径**：`Fatigue.h:93` 的 `stress[]` 注明「**升序**」⇒ 非升序 ⇒
///   `XF_BAD_PARAM`（失败矩阵块列举的「数据点非升序」）。
/// ⚠ **NaN 一并被拒**：`!(a < b)` 对 NaN 恒真 ⇒ 含 NaN 的序列必然判红。
bool CurveDataValid(const XfFatigueCurve* curve)
{
    if (curve->structSize != static_cast<int32_t>(sizeof(XfFatigueCurve))) {
        return false;        // 版本化结构体：尺寸必须逐字相符
    }
    if (curve->points < 3 || curve->points > kCurveMaxPoints) {
        return false;        // 数据点数须 ∈ [3, 32]（数组容量）
    }
    for (int32_t i = 1; i < curve->points; ++i) {
        if (!(curve->stress[i - 1] < curve->stress[i])) {
            return false;    // 应力幅必须**严格升序**
        }
    }
    return true;
}

/// G-13：`logN[]` 必须**严格递减**（stress[] 升序 ⇒ logN[] 必递减）
///
/// ⚠ **只在求值层校验**（登记层是通用容器，也载 ε-N 曲线 ⇒ 不强加）。
/// ⚠ **NaN 一并被拒**（`!(a < b)` 对 NaN 恒真 ⇒ 含 NaN 的序列判红）。
bool LogNStrictlyDecreasing(const XfFatigueCurve* curve)
{
    for (int32_t i = 1; i < curve->points; ++i) {
        if (!(curve->logN[i] < curve->logN[i - 1])) {
            return false;
        }
    }
    return true;
}

/// S-N 曲线求值：**log10–log10 分段线性**（σ 为自变量、logN 为因变量）
///
/// @param[in] curve 曲线（**只读**；已通过结构校验 ⇒ stress[] 升序）。
/// @param[in] sigma 应力幅（Pa；**必在表内** ⇒ 调用方先行判定域）。
/// @return 该应力幅对应的**循环数** N（无单位量纲的循环数）。
///
/// ⚠ **口径公式（裁定 139 §1）**：
///      logN(σ) = logN[i] + (logN[i+1] − logN[i])
///                 · (log10 σ − log10 stress[i])
///                 / (log10 stress[i+1] − log10 stress[i])
///   ⇒ `stress[]` 是**实数幅值**（Pa）、`logN[]` 是 base-10 对数循环数。
///
/// ⚠ **口径冲突登记（本文件采「公式」，不采裁定的示例算例）**：裁定 §1 的验收
///   算例（3 点表 `stress={100,200,300}` / `logN={9,7,5}` ⇒ `N(150)=10^8`、
///   `N(250)=10^6`）是**半对数（σ 线性插值 logN）**的数值，与裁定**自己写的**
///   上面那个 log10–log10 公式**互斥**（同表下公式给出 `N(150)=6.7619973862189840e7`、
///   `N(250)=7.9308652965368020e5` ⇒ 相对误差 32.4% / 20.7%）。
///   ⇒ 采公式的理由：① 裁定的**理由**（"与正本同族：Basquin 在 log-log 上即直线"）
///   指向 log-log；② 裁定的候选对照件证明 `甲`（log-log）与 `乙`（半对数）在
///   σ=150 处相差 1.478853 倍 ⇒ 不是等价写法。
///   ⇒ **切换成本**：若负责人裁定改用示例算例（半对数），只需把下面两行的
///   `t` 换成分母 `stress[seg+1] − stress[seg]` 的版本（**一处**），并同步
///   `tests/Unit/Solver/TestFatigue.cpp` 的期望值。
double LifeAtStress(const XfFatigueCurve* curve, double sigma)
{
    const int32_t pts = curve->points;
    // 定位段：找最大的 seg 使 stress[seg] ≤ sigma（**按下标升序串行** ⇒ 确定性）
    int32_t seg = 0;
    while (seg + 1 < pts && sigma > curve->stress[seg + 1]) {
        seg += 1;
    }
    // **节点命中** ⇒ 直接取该节点的 logN（避免插值公式在端点上的舍入）
    if (sigma == curve->stress[seg + 1]) {
        return std::pow(10.0, curve->logN[seg + 1]);
    }
    if (sigma == curve->stress[seg]) {
        return std::pow(10.0, curve->logN[seg]);
    }
    const double l0 = std::log10(curve->stress[seg]);
    const double l1 = std::log10(curve->stress[seg + 1]);
    const double t = (std::log10(sigma) - l0) / (l1 - l0);
    const double logN = curve->logN[seg] + (curve->logN[seg + 1] - curve->logN[seg]) * t;
    return std::pow(10.0, logN);
}

/// 谱条的**规范次序键**（幅值降序 → 循环数降序 → 原下标升序 ⇒ **全序**）
struct SpecKey {
    double  sigma;   ///< 应力幅（Pa）
    double  cycles;  ///< 循环数
    int32_t index;   ///< 原下标
};

/// 键 `a` 是否排在键 `b` **之前**（规范次序：幅值降序 → 循环数降序 → 下标升序）
///
/// ⚠ **并列时的次序必须写死**（否则并列条目次序不唯一 ⇒ 逐位可复现不成立）。
inline bool KeyBefore(const SpecKey& a, const SpecKey& b)
{
    if (a.sigma != b.sigma) {
        return a.sigma > b.sigma;
    }
    if (a.cycles != b.cycles) {
        return a.cycles > b.cycles;
    }
    return a.index < b.index;
}

/// 谱条的**规范次序产出器**（**零分配**：不建下标表 ⇒ 无容量上限）
///
/// ⚠ **做法**：键是**全序** ⇒ 「严格排在上一键之后的最小键」唯一 ⇒ 每步只需
///   「扫一遍取最小者」⇒ **O(n²) 时间、O(1) 辅助空间**。
/// ⚠ **代价是诚实的**：谱条数 n 的二次时间（n = 10⁴ ⇒ 约 10⁸ 次键比较）。
///   本波不做下标表（零分配 ⇒ 定长表要定容量 ⇒ 谱条数超限就得失败）；
///   批 C 若要在大谱上批量调用（`XfFatigue_Life` 逐单元），
///   应改为「一次排序 + 复用」。
class SpecOrder {
public:
    /// ⚠ **成员在函数体内赋值**（不写成员初始化列表）：同族先例
    ///   `src/Linalg/Ordering/Ordering.cpp` 的 `Heap` 构造 ⇒ 且 G10 门禁的
    ///   「函数体」抽取只看 `{...}` 块 ⇒ 初始化列表里的形参会被判成「死形参」。
    SpecOrder(const double* spec, int32_t nums)
    {
        spec_ = spec;
        nums_ = nums;
        done_ = false;
        hasLast_ = false;
        last_.sigma = 0.0;
        last_.cycles = 0.0;
        last_.index = -1;
    }

    /// 取下一个谱条的下标；取尽返回 -1
    int32_t Next()
    {
        if (done_) {
            return -1;
        }
        int32_t bestIdx = -1;
        SpecKey best = last_;
        for (int32_t i = 0; i < nums_; ++i) {
            const SpecKey k = KeyOf(i);
            if (hasLast_ && !KeyBefore(last_, k)) {
                continue;        // 只取**严格排在上一键之后**的（键全序 ⇒ 唯一）
            }
            if (bestIdx < 0 || KeyBefore(k, best)) {
                best = k;
                bestIdx = i;
            }
        }
        if (bestIdx < 0) {
            done_ = true;
            return -1;
        }
        last_ = best;
        hasLast_ = true;
        return bestIdx;
    }

private:
    /// 第 i 条谱的键（交错布局：`2i` = 循环数、`2i+1` = 应力幅）
    SpecKey KeyOf(int32_t i) const
    {
        SpecKey k;
        k.cycles = spec_[2 * i];
        k.sigma = spec_[2 * i + 1];
        k.index = i;
        return k;
    }

    const double* spec_;   ///< 交错谱（只读）
    int32_t       nums_;   ///< 谱条数
    bool          done_;   ///< 已取尽
    bool          hasLast_;///< 是否已有上一键
    SpecKey       last_;   ///< 上一键
};

/// **对称 3×3 的 Jacobi 特征分解**（循环 Jacobi；固定旋转次序 ⇒ 确定性）
///
/// @param[in]  a    对称矩阵（输入，3×3 行主序）。
/// @param[out] eval 特征值（**未排序**）。
/// @param[out] evec 特征向量（**列**存放：第 i 列对应 eval[i]）。
void SymEigen3(const double a[3][3], double eval[3], double evec[3][3])
{
    double m[3][3];
    double v[3][3] = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}};
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            m[i][j] = a[i][j];
        }
    }
    for (int32_t sweep = 0; sweep < kJacobiMaxSweeps; ++sweep) {
        double off = std::fabs(m[0][1]) + std::fabs(m[0][2]) + std::fabs(m[1][2]);
        double scale = std::fabs(m[0][0]) + std::fabs(m[1][1]) + std::fabs(m[2][2]);
        if (off <= kJacobiTolerance * ((scale > 0.0) ? scale : 1.0)) {
            break;              // 非对角元已收敛（相对判据 ⇒ 与量级无关）
        }
        for (int32_t p = 0; p < 2; ++p) {
            for (int32_t q = p + 1; q < 3; ++q) {
                const double apq = m[p][q];
                if (apq == 0.0) {
                    continue;
                }
                const double app = m[p][p];
                const double aqq = m[q][q];
                const double theta = (aqq - app) / (2.0 * apq);
                const double sgn = (theta >= 0.0) ? 1.0 : -1.0;
                const double t = sgn / (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0);
                const double s = t * c;
                m[p][p] = app - t * apq;
                m[q][q] = aqq + t * apq;
                m[p][q] = 0.0;
                m[q][p] = 0.0;
                for (int32_t k = 0; k < 3; ++k) {
                    const double vkp = v[k][p];
                    const double vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    for (int32_t i = 0; i < 3; ++i) {
        eval[i] = m[i][i];
        for (int32_t j = 0; j < 3; ++j) {
            evec[i][j] = v[i][j];
        }
    }
}

/// **特征基的规范化**：特征值降序 + 退化子空间的规范基（裁定 139 的 tie-break）
///
/// @param[in]  eval 特征值（未排序）。
/// @param[in]  evec 特征向量（列存放）。
/// @param[out] out  规范基：`out[i]` = 第 i 个基向量（**特征值降序**）。
///
/// ⚠ **tie-break（逐字口径）**：特征值相等 ⇒ 取「与全局 x 轴夹角更小」的特征
///   向量 ⇒ 在退化子空间里取「x 轴投影非零」的那一个（逐槽依次退到 y、z 轴）
///   ⇒ 并把每个向量的**首非零分量规范为正**。
/// ⚠ **为什么必须规范**：退化子空间里的基**不是唯一的**（特征分解的输出依赖
///   算法内部次序）⇒ 不规范 ⇒ 结果随实现漂移 ⇒ 破坏确定性门禁。
void CanonicalBasis(const double eval[3], const double evec[3][3], double out[3][3])
{
    // ── ① 特征值降序（3 元素插入排序 ⇒ 稳定；并列的次序由组内规范基决定）──
    int32_t idx[3] = {0, 1, 2};
    for (int32_t i = 1; i < 3; ++i) {
        int32_t j = i;
        while (j > 0 && eval[idx[j]] > eval[idx[j - 1]]) {
            const int32_t tmp = idx[j];
            idx[j] = idx[j - 1];
            idx[j - 1] = tmp;
            j -= 1;
        }
    }
    const double top = std::fabs(eval[idx[0]]);
    const double tieTol = kEigenTieTolerance * ((top > 0.0) ? top : 1.0);

    // ── ② 分组（特征值相等者为一组）并逐组规范化 ──────────────────────────
    int32_t start = 0;
    while (start < 3) {
        int32_t end = start + 1;
        while (end < 3 && std::fabs(eval[idx[end]] - eval[idx[start]]) <= tieTol) {
            end += 1;
        }
        const int32_t m = end - start;      // 组内个数
        if (m == 1) {
            for (int32_t k = 0; k < 3; ++k) {
                out[start][k] = evec[k][idx[start]];
            }
        } else {
            // 组子空间的正交基（Jacobi 的列）
            double basis[3][3];
            for (int32_t b = 0; b < m; ++b) {
                for (int32_t k = 0; k < 3; ++k) {
                    basis[b][k] = evec[k][idx[start + b]];
                }
            }
            for (int32_t j = 0; j < m; ++j) {
                bool placed = false;
                for (int32_t ax = 0; ax < 3 && !placed; ++ax) {
                    double axis[3] = {0.0, 0.0, 0.0};
                    axis[ax] = 1.0;
                    double p[3] = {axis[0], axis[1], axis[2]};
                    // 去掉已选基向量上的分量
                    for (int32_t i = 0; i < j; ++i) {
                        const double d = Dot3(p, out[start + i]);
                        for (int32_t k = 0; k < 3; ++k) {
                            p[k] -= d * out[start + i][k];
                        }
                    }
                    // 投影到组子空间
                    double q[3] = {0.0, 0.0, 0.0};
                    for (int32_t b = 0; b < m; ++b) {
                        const double d = Dot3(p, basis[b]);
                        for (int32_t k = 0; k < 3; ++k) {
                            q[k] += d * basis[b][k];
                        }
                    }
                    const double nrm = Norm3(q);
                    if (nrm > kVectorDegenerate) {
                        for (int32_t k = 0; k < 3; ++k) {
                            out[start + j][k] = q[k] / nrm;
                        }
                        placed = true;
                    }
                }
                if (!placed) {
                    // 兜底（理论不可达：三个全局轴总能张成 3 维）⇒ 用组内原向量
                    for (int32_t k = 0; k < 3; ++k) {
                        out[start + j][k] = basis[j][k];
                    }
                }
            }
        }
        start = end;
    }

    // ── ③ **首非零分量规范为正**（符号约定 ⇒ 结果与特征分解的内部符号无关）──
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t k = 0; k < 3; ++k) {
            if (std::fabs(out[i][k]) > kVectorDegenerate) {
                if (out[i][k] < 0.0) {
                    for (int32_t q = 0; q < 3; ++q) {
                        out[i][q] = -out[i][q];
                    }
                }
                break;
            }
        }
    }
}

}  // namespace

extern "C" {

XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg)
{
    if (cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    // 版本化字段：0（未填）或恰好的尺寸都接受（**出参入口**填自己的尺寸）
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfFatigueConfig))) {
        return XF_BAD_PARAM;
    }
    std::memset(cfg, 0, sizeof(*cfg));
    cfg->structSize = static_cast<int32_t>(sizeof(XfFatigueConfig));
    cfg->kind = XF_FAT_SN;                  // 默认：名义 S-N（光滑件）
    cfg->multiaxial = XF_MPFA_CRITICAL_PLANE;  // 默认：临界平面（非等效应力）
    cfg->meanStress = XF_MEAN_NONE;        // 默认：不修正平均应力
    cfg->angleSteps = kPlaneScanSteps;      // 默认：36 个角度步（= 扫描步数）
    cfg->notchR = 0.0;                     // 缺口半径（mm）：名义法不用
    cfg->weldThroat = 0.0;                 // 焊趾有效厚度（mm）：焊接法不用
    cfg->kT = 1.0;                         // 应力集中系数：默认无集中
    cfg->safetyFactor = 1.0;               // 安全系数：默认不加倍
    cfg->useFpm = 0;                       // 场投影法：默认关
    return XF_OK;
}

XfStatus XfFatigue_Damage(const double* loadSpectrum, int32_t specNums,
                          const XfFatigueCurve* curve, double kf,
                          double* damage, double* lifeTotal)
{
    // ── ① 参数校验（失败 ⇒ **两个出参都保持原值**）────────────────────────
    if (loadSpectrum == nullptr || curve == nullptr ||
        damage == nullptr || lifeTotal == nullptr) {
        return XF_BAD_PARAM;              // 空指针 ⇒ 参数本身非法
    }
    if (specNums < 1) {
        return XF_BAD_PARAM;              // 谱条数 ≥ 1
    }
    if (!std::isfinite(kf) || kf <= 0.0) {
        return XF_BAD_PARAM;              // kf = 寿命上限（循环数，>0）
    }
    if (!CurveDataValid(curve)) {
        return XF_BAD_PARAM;              // 尺寸不符 / 点数越界 / 应力幅非升序
    }
    // ── ② G-13：`logN[]` 必须**严格递减**（**求值层**校验 ⇒ 登记层不动）────
    if (!LogNStrictlyDecreasing(curve)) {
        return XF_INVALID_DATA;           // 数据不变量被破坏（两个出参保持原值）
    }

    // ── ③ 谱条校验（**按下标升序串行** ⇒ 确定性；域外 ⇒ 不静默跳过）────────
    const int32_t pts = curve->points;
    const double lo = curve->stress[0];
    const double hi = curve->stress[pts - 1];
    for (int32_t i = 0; i < specNums; ++i) {
        const double n = loadSpectrum[2 * i];
        const double sigma = loadSpectrum[2 * i + 1];
        if (!std::isfinite(n) || n < 0.0) {
            return XF_BAD_PARAM;          // 循环数须有限且 ≥ 0
        }
        if (!std::isfinite(sigma)) {
            return XF_BAD_PARAM;          // 应力幅须有限
        }
        if (sigma < lo || sigma > hi) {
            return XF_MATH_DOMAIN;        // 曲线外推 ⇒ **不静默跳过**
        }
        if (sigma < curve->fatigueLimit) {
            return XF_MATH_DOMAIN;        // 低于疲劳极限（应力阈值）⇒ 同样在表外
        }
    }

    // ── ④ 归约（**规范次序**：幅值降序 → 循环数降序 → 原下标升序）──────────
    //   damage = Σ n_i / N(σ_a_i)；lifeTotal 由 D = 1 **反解**（见下）。
    double sumDamage = 0.0;      // 累计损伤
    double sumCycles = 0.0;      // 累计循环数
    double life = 0.0;           // 反解出的寿命
    bool   lifeFixed = false;    // 是否已在谱内定位到 D = 1 的交点
    double lastLife = 0.0;       // 末条的 N（末条按比例时用）
    double lastDamageBefore = 0.0;
    double lastCyclesBefore = 0.0;
    SpecOrder order(loadSpectrum, specNums);
    for (int32_t i = order.Next(); i >= 0; i = order.Next()) {
        const double n = loadSpectrum[2 * i];
        const double sigma = loadSpectrum[2 * i + 1];
        const double nLife = LifeAtStress(curve, sigma);
        const double d = n / nLife;               // 该条的损伤
        if (!lifeFixed && n > 0.0 && sumDamage + d >= 1.0) {
            // **逐条线性插值定位**：本条内使累计损伤到 1 所需的循环数
            //   = N(σ)·(1 − D_before) ⇒ 加上已累计的循环数
            life = sumCycles + nLife * (1.0 - sumDamage);
            lifeFixed = true;
        }
        lastLife = nLife;
        lastDamageBefore = sumDamage;
        lastCyclesBefore = sumCycles;
        sumDamage += d;
        sumCycles += n;
    }
    if (!lifeFixed) {
        // **末条按比例**：整条谱的损伤不足 1 ⇒ 末条按剩余损伤比例外推
        life = lastCyclesBefore + lastLife * (1.0 - lastDamageBefore);
    }
    if (sumDamage > 1.0) {
        life = 0.0;                              // 寿命已耗尽（D > 1 ⇒ life = 0）
    }
    if (life > kf) {
        life = kf;                               // 寿命上限（kf）
    }
    if (life < 0.0) {
        life = 0.0;
    }

    *damage = sumDamage;
    *lifeTotal = life;
    return XF_OK;
}

XfStatus XfFatigue_CriticalPlane(void* ctx, const XfFatigueConfig* cfg, int64_t elemId,
                                 const double* stress, int32_t steps,
                                 double normal[3], double param[2])
{
    // ⚠ **本入口不消费 ctx**：裁定 139 的算法只用应力时程（无族私有状态）⇒
    //   **不伪造 ctx 通道**、不改签名（同族先例：`XfTransient_ApplyDamping`）。
    (void)ctx;
    // ⚠ **单元号无消费者**：本层无网格通道 ⇒ 应力时程由调用方直接给出 ⇒
    //   `elemId` 在本波**无处可消费**（登记见 `tools/deadopts.py` 与交付报告）。
    (void)elemId;

    // ── ① 参数校验（失败 ⇒ **两个出参都保持原值**）────────────────────────
    if (cfg == nullptr || stress == nullptr || normal == nullptr || param == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfFatigueConfig))) {
        return XF_BAD_PARAM;
    }
    if (steps < 2) {
        return XF_BAD_PARAM;              // 时程步数 ≥ 2
    }

    // ── ② 能力边界（G-6 / G-5）────────────────────────────────────────────
    if (cfg->kind != XF_FAT_SN) {
        return XF_NOT_IMPLEMENTED;        // ε-N / 焊接 / 临界平面裂纹 / 裂纹 / TMF
    }
    if (cfg->multiaxial != XF_MPFA_CRITICAL_PLANE) {
        return XF_NOT_IMPLEMENTED;        // 等效应力 / 张量准则 / 用户准则：本波未落地
    }
    if (cfg->meanStress != XF_MEAN_NONE) {
        return XF_NOT_IMPLEMENTED;        // Goodman / Gerber / Soderberg / SWT 不可算
    }

    // ── ③ 时间平均应力张量 σ̄ = (1/T)·Σ_t σ(t)（Voigt：11 22 33 12 23 31）──
    double sum[3][3] = {{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}};
    for (int32_t t = 0; t < steps; ++t) {
        const double* v = stress + 6 * static_cast<int64_t>(t);
        for (int32_t k = 0; k < 6; ++k) {
            if (!std::isfinite(v[k])) {
                return XF_BAD_PARAM;      // 时程须有限
            }
        }
        sum[0][0] += v[0];
        sum[1][1] += v[1];
        sum[2][2] += v[2];
        sum[0][1] += v[3];                 // σ12
        sum[1][2] += v[4];                 // σ23
        sum[2][0] += v[5];                 // σ31
    }
    const double inv = 1.0 / static_cast<double>(steps);
    double avg[3][3];
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            avg[i][j] = sum[i][j] * inv;
        }
    }
    avg[1][0] = avg[0][1];
    avg[2][1] = avg[1][2];
    avg[0][2] = avg[2][0];

    // ── ④ σ̄ 的特征分解 ⇒ 固定正交基（e1, e2, e3），**特征值降序** ─────────
    double eval[3];
    double evec[3][3];
    SymEigen3(avg, eval, evec);
    double basis[3][3];
    CanonicalBasis(eval, evec, basis);
    const double* e1 = basis[0];
    const double* e2 = basis[1];

    // ── ⑤ 扫描族：n(θ_k) = cos θ_k·e1 + sin θ_k·e2（θ_k = k·π/36, k=0..35）──
    double bestAmp = -1.0;
    double bestMean = 0.0;
    double bestNormal[3] = {0.0, 0.0, 0.0};
    for (int32_t k = 0; k < kPlaneScanSteps; ++k) {
        const double theta = static_cast<double>(k) * kPi / static_cast<double>(kPlaneScanSteps);
        const double cs = std::cos(theta);
        const double sn = std::sin(theta);
        double n[3];
        for (int32_t i = 0; i < 3; ++i) {
            n[i] = cs * e1[i] + sn * e2[i];
        }
        // 平面内主方向 d = normalize(e1 − (e1·n)n)；‖·‖ 过小 ⇒ 改用 e2 同法
        double d[3];
        double proj = Dot3(e1, n);
        double v[3];
        for (int32_t i = 0; i < 3; ++i) {
            v[i] = e1[i] - proj * n[i];
        }
        double nrm = Norm3(v);
        if (nrm < kPlaneDegenerate) {
            proj = Dot3(e2, n);
            for (int32_t i = 0; i < 3; ++i) {
                v[i] = e2[i] - proj * n[i];
            }
            nrm = Norm3(v);
            if (nrm < kPlaneDegenerate) {
                continue;                // 理论不可达（e1、e2 正交于 n）
            }
        }
        for (int32_t i = 0; i < 3; ++i) {
            d[i] = v[i] / nrm;
        }
        // 标量历程 h(t) = d·σ(t)·d
        double hMin = 0.0;
        double hMax = 0.0;
        for (int32_t t = 0; t < steps; ++t) {
            const double* v6 = stress + 6 * static_cast<int64_t>(t);
            const double h = d[0] * d[0] * v6[0] + d[1] * d[1] * v6[1] +
                             d[2] * d[2] * v6[2] +
                             2.0 * d[0] * d[1] * v6[3] + 2.0 * d[1] * d[2] * v6[4] +
                             2.0 * d[2] * d[0] * v6[5];
            if (t == 0) {
                hMin = h;
                hMax = h;
            } else {
                if (h < hMin) {
                    hMin = h;
                }
                if (h > hMax) {
                    hMax = h;
                }
            }
        }
        const double amp = (hMax - hMin) * 0.5;
        if (amp > bestAmp) {              // 并列取**先扫到**的（k 升序 ⇒ 确定性）
            bestAmp = amp;
            bestMean = (hMax + hMin) * 0.5;
            for (int32_t i = 0; i < 3; ++i) {
                bestNormal[i] = n[i];
            }
        }
    }

    // ── ⑥ 符号约定（`Fatigue.h:200-201` 的 @warning）：法向取「使**第三剪**
    //    （全局 Voigt 第 6 分量 σzx）的时间均值为正**」的方向。
    //    ⚠ **诚实边界**：该约定是**全局坐标系**下的约定 ⇒ 法向**不是**旋转等变的
    //    （`param` 是旋转等变的，见交付报告）。
    if (avg[2][0] < 0.0) {
        for (int32_t i = 0; i < 3; ++i) {
            bestNormal[i] = -bestNormal[i];
        }
    }

    for (int32_t i = 0; i < 3; ++i) {
        normal[i] = bestNormal[i];
    }
    param[0] = bestAmp;
    param[1] = bestMean;
    return XF_OK;
}

}  // extern "C"
