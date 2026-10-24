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
 *      **本文件是「真实实现」，不是桩**：六个入口从「恒返 XF_NOT_IMPLEMENTED」
 *      变成可验证的数值实现（闭式 oracle 见 `tests/Unit/Solver/TestFatigue.cpp`）。
 *
 *      **口径逐条对应裁定 139**（`docs/DEFECTS/evidence/fatigue_family_ruling.md`），
 *      **不自选任何口径**：① G-1 插值 = **log10–log10 分段线性**（σ 为自变量）
 *      （公式与「裁定同段算例互斥」的登记见 `LifeAtStress()` 的注释）；② G-2 谱
 *      布局 = **交错单数组**（`2i` = 循环数、`2i+1` = 应力幅），`kf` = 寿命上限；
 *      ③ 归约次序**写死**（幅值降序 → 循环数降序 → 原下标升序 ⇒ 全序 ⇒ 逐位
 *      可复现；零分配、零 RNG、无文件作用域可变状态）；④ G-13 单调性 = **严格
 *      递减**（只在**求值层**校验 ⇒ 违反即 `XF_INVALID_DATA`）；⑤ G-6/G-5 能力
 *      边界 = **名义 S-N** + **临界平面** + **四种平均应力口径**（不修正 / 三种
 *      应力型修正），其余 `XF_NOT_IMPLEMENTED`（**不用名义应力近似**平均应力
 *      修正 ⇒ 绝不静默降级）。
 *
 *      **批 C-1 的平均应力修正（裁定 181）**：三种**应力型**修正落在**循环谱的
 *      2D 幅-均值直方图**上 ⇒ 每个格子给出一对 (σ_a, σ_m) ⇒ 修正后的**等效
 *      全反转幅** σ_eq 代入同一条 S-N 求值 ⇒ ⇒ 三档寿命与「不修正」档共用
 *      **同一条**求值路径 ⇒ ⇒ 差异**只**来自修正式本身（可逐条核对）。
 *
 *      **判定纪律（批 D · `L8-FAM-FATIGUE-VERDICT`）**：步入口 `XfFatigue_Life`
 *      **每次返回 `XF_OK` 都写一次成对判定** ⇒ 写在**该分析自己的层内上下文**
 *      ⇒ 族私有状态走 `XF_FAMILY_FATIGUE` 槽 ⇒ 逐条口径见 rev6 与证据文档。
 *
 *      **本文件与 `src/Solver/Fatigue/Stub.cpp` 并存**：链接期重复符号由
 *      负责人接线摘桩时解决（本波不改 `src/CMakeLists.txt`）。
 *------------------------------------------------------------------------------
 *  依赖:   solver/fatigue（include/XF/Solver/Fatigue.h）、
 *          solver/fatiguecurve（include/XF/Solver/FatigueCurve.h · 分析级曲线表）、
 *          solver/fault、solver/layerctx、solver/internal（内核私有头）
 *  导出:   XfFatigue_Defaults、XfFatigue_Damage、XfFatigue_CriticalPlane、
 *          XfFatigue_Life
 *  不变量: 同一输入 ⇒ 出参逐位可复现；失败一律**不写出参**（保持原值）；
 *          损伤 ≥ 0；寿命 ≥ 0 且 ≤ kf；临界平面法向为单位向量；
 *          **每次返回 XF_OK 必写一次判定**（收敛 ⇒ 故障为空；不收敛 ⇒ 故障类别非「无」）
 *  线程:   ctx-confined（同一 ctx 不并发写；族私有状态随分析存活）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 139 · `FATIGUE-IMPL-AB`）：三个入口的
 *                      真实实现（默认值 / Miner 累积损伤 + 寿命反解 / 临界平面）
 *      2026-10-22  rev2  **批 C-1 + 批 C-2 的实现落地**（裁定 181 · 与载体下沉
 *                      合批 ⇒ **一个 ABI 批次 = 一次重基线**）：
 *                      ① `XfFatigue_Life` 由生成桩变成**真实实现**（摘桩 ⇒ 同名
 *                      桩由 `gen_stub.py` 重生成并摘掉；其余 2 个入口的桩仍在）；
 *                      ② 三种**应力型**平均应力修正（Goodman / Gerber /
 *                      Soderberg）落在**循环谱的 2D 幅-均值直方图**上 ⇒ 三档
 *                      寿命与「不修正」档共用同一条 S-N 求值路径；
 *                      ③ 「不可算」一律用**哨兵 `−1`**（不用状态码、不用
 *                      NaN）⇒ 曲线外推 / 低于疲劳极限 / 强度数据缺失 ⇒ 该档
 *                      不可算（**部分缺失不拒绝计算** ⇒ 裁定 181 裁定⑥ ④）；
 *                      ④ 归约次序写死：**幅值 bin 降序 ⇒ 同幅值内均值 bin
 *                      升序**（= 原下标升序）⇒ 全序 ⇒ 逐位可复现。
 *      2026-10-23  rev6  **批 D · 判定通道落地**（`L8-FAM-FATIGUE-VERDICT` ·
 *                      裁定 78 的 D9/D10 + 裁定 106 的族层翻译义务）：
 *                      ① `XfFatigue_Life` **每次返回 `XF_OK` 都写一次成对判定**
 *                      （收敛 ⇒ `XF_STEP_CONVERGED` + 故障为空；「算不出寿命」⇒
 *                      `XF_STEP_TERM_NOSOLUTION` + 有类别的结构化故障）⇒ ⇒
 *                      **不收敛不是状态码** ⇒ ⇒ **族层不把 MATH 段码返给编排层**
 *                      （裁定 106：曲线外推等「算不出来」的情形走判定 + 故障通道）；
 *                      ② 判定写入**该分析自己的层内上下文**（由载荷里的
 *                      `analysis` 句柄借出 ⇒ 与分析层步驱动读回的是**同一个槽**）；
 *                      ③ 族私有状态走 `XF_FAMILY_FATIGUE` 槽（**只取不建**）⇒
 *                      族内评估计数经故障的 `tryNums` 字段对宿主可见；
 *                      ④ `LifeFromSpectrum` 增报「**算不出来的原因**」与相对欠量
 *                      （**纯增输出** ⇒ 既有数值与归约次序**逐字不动**）。
 *                      ⚠ **公共面零变化**（本波只改散文 ⇒ ABI 快照零漂移）。
 *============================================================================*/
#include "XF/Solver/fatigue/Fatigue.h"
#include "XF/Solver/fatigue/FatigueCurve.h"
#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include "SolverInternal.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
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

// ── 批 C-1：平均应力修正（**应力型三种**）──────────────────────────────────

/// 平均应力模型（**四种口径**：不修正 + 三种应力型修正）
enum class MeanModel {
    kNone      = 0,  ///< 不修正（`XF_MEAN_NONE`）
    kGoodman   = 1,  ///< Goodman（`XF_MEAN_GOODMAN`）
    kGerber    = 2,  ///< Gerber（`XF_MEAN_GERBER`）
    kSoderberg = 3   ///< Soderberg（`XF_MEAN_SODERBERG`）
};

/// 循环谱的**幅值 bin 数**上限（`XfCycleSpectrum.count[]` / `hyst[]` 的列数）
constexpr int32_t kSpecAmpBins = 256;
/// 循环谱的**均值 bin 数**上限（`XfCycleSpectrum.hyst[]` 的行数）
constexpr int32_t kSpecMeanBins = 8;
/// 保守性来源的**条目数**（`14 篇 §12.2` 的 10 行 ⇒ 掩码 10 位）
constexpr int32_t kConservItems = 10;

/// 修正后的**等效全反转幅**（σ_eq）；返回 false = 该模型在本格上**不可算**
///
/// @param[in]  model      平均应力模型。
/// @param[in]  sigmaA     应力幅（Pa）。
/// @param[in]  sigmaM     平均应力（Pa；可负 = 压缩循环）。
/// @param[in]  tensileUlt 抗拉强度（Pa；≤ 0 = 未提供）。
/// @param[in]  yieldUlt   屈服强度（Pa；≤ 0 = 未提供）。
/// @param[out] outAmp     出参等效全反转幅（Pa）。
/// @return true = 可算；false = **不可算**（强度数据缺失 / 分母 ≤ 0）。
///
/// ⚠ **公式（`14 篇 §3.2` 的三行）**：
///   · Goodman   `σ_a/σ_f + σ_m/σ_UTS = 1`   ⇒ σ_eq = σ_a/(1 − σ_m/σ_UTS)
///   · Gerber    `σ_a/σ_f + (σ_m/σ_UTS)² = 1` ⇒ σ_eq = σ_a/√(1 − (σ_m/σ_UTS)²)
///   · Soderberg `σ_a/σ_f + σ_m/σ_YS = 1`    ⇒ σ_eq = σ_a/(1 − σ_m/σ_YS)
/// ⇒ 修正式把「带平均应力的循环」折算成**等效全反转循环** ⇒ 再用**同一条** S-N
///   求值 ⇒ ⇒ 四档之间的差异**只**来自修正式本身（可逐条核对）。
/// ⚠ **两种不可算**：① 强度数据缺失（≤ 0 ⇒ 未提供）；② 分母 ≤ 0
///   （σ_m ≥ σ_UTS / σ_YS ⇒ 物理上不可能 ⇒ 折算幅发散）。
bool CorrectedAmplitude(MeanModel model, double sigmaA, double sigmaM,
                        double tensileUlt, double yieldUlt, double* outAmp)
{
    switch (model) {
    case MeanModel::kNone:
        *outAmp = sigmaA;
        return true;
    case MeanModel::kGoodman: {
        if (!(tensileUlt > 0.0)) {
            return false;            // σ_UTS 未提供 ⇒ 该档不可算
        }
        const double r = 1.0 - sigmaM / tensileUlt;
        if (!(r > 0.0)) {
            return false;            // σ_m ≥ σ_UTS ⇒ 分母 ≤ 0 ⇒ 不可算
        }
        *outAmp = sigmaA / r;
        return true;
    }
    case MeanModel::kGerber: {
        if (!(tensileUlt > 0.0)) {
            return false;            // σ_UTS 未提供 ⇒ 该档不可算
        }
        const double q = sigmaM / tensileUlt;
        const double r = 1.0 - q * q;
        if (!(r > 0.0)) {
            return false;            // |σ_m| ≥ σ_UTS ⇒ 根号内 ≤ 0 ⇒ 不可算
        }
        *outAmp = sigmaA / std::sqrt(r);
        return true;
    }
    case MeanModel::kSoderberg: {
        if (!(yieldUlt > 0.0)) {
            return false;            // σ_YS 未提供 ⇒ 该档不可算
        }
        const double r = 1.0 - sigmaM / yieldUlt;
        if (!(r > 0.0)) {
            return false;            // σ_m ≥ σ_YS ⇒ 分母 ≤ 0 ⇒ 不可算
        }
        *outAmp = sigmaA / r;
        return true;
    }
    }
    return false;                    // 理论不可达（枚举已穷举）
}

/// **循环谱的可消费子集**（`XF_CYCLE_SPECTRUM` 形态：本入口**只认这一种形态**）
///
/// ⚠ **为什么收窄成「子集」而不是收整个 `XfCycleSpectrum*`**：本入口
///   **只消费 2D 幅-均值迟滞直方图** ⇒ TIMEHIST 的 `time`/`value`、PSD 的
///   `freq`/`psd`/`m0`/`m1`、折算结果 `fold*`、残余段 `residual*`、半循环标记
///   `halfCycleCount` **一律不消费**（且 `XF_CYCLE_TIMEHIST` / `XF_CYCLE_PSD`
///   两种形态**直接被拒** ⇒ `XF_BAD_PARAM`）⇒ ⇒ 求值路径**只**接住真正被读的
///   几个字段 ⇒ **契约只写实际消费的东西**（宿主不必为不消费的字段填数据）。
struct SpectrumView {
    int32_t       itemCount;    ///< 幅值 bin 数（`14 篇 §2.2`）
    int32_t       meanBinCount; ///< 均值 bin 数（`14 篇 §2.2` 均值配对）
    double        binLo;        ///< 幅值分箱下界（Pa）
    double        binRatio;     ///< 幅值分箱公比（> 1）
    double        meanLo;       ///< 均值轴下界（Pa）
    double        meanHi;       ///< 均值轴上界（Pa）
    const double* hyst;         ///< 2D 直方图（行主序；步距 256：`hyst[m*256+i]`）
};

/// **「算不出来」的原因**（族内工作面 ⇒ 只进**判定 + 故障**，**不改出参语义**）
///
/// ⚠ **为什么要有它**：裁定 181 裁定⑥ ⑤ 规定「不可算」用**哨兵 `−1`** 表达
///   （**不是状态码**）⇒ ⇒ 但**哨兵只说「算不出来」**、不说「**为什么**」⇒ ⇒
///   宿主拿到 `−1` 无从判断该换曲线、换载荷还是换修正 ⇒ ⇒ 本枚举把**原因**带给
///   故障的**文字补充**（`actionHint`）与**相对欠量**（`residRatio`）。
enum class NotComputable {
    kNone       = 0,  ///< 可算
    kAboveCurve = 1,  ///< 等效幅值**高于** S-N 曲线上限（外推 ⇒ 需换曲线）
    kBelowCurve = 2,  ///< 等效幅值**低于** S-N 曲线下限（外推 ⇒ 需换曲线）
    kBelowLimit = 3,  ///< 等效幅值**低于疲劳极限**（应力阈值 ⇒ 无限寿命段）
    kNoCycles   = 4,  ///< 循环谱里**没有循环**（载荷侧无内容）
    kStrength   = 5,  ///< 平均应力修正**不可算**（强度数据缺失 / 修正分母 ≤ 0）
};

/// 「算不出来」原因的**文字补充**（**ASCII**：进定长 `actionHint` 缓冲 ⇒ 不涉编码）
///
/// @param[in] reason 原因分类。
/// @return 稳定的 ASCII 说明（**恒非空**；**不释放**）。
const char* NotComputableText(NotComputable reason)
{
    switch (reason) {
    case NotComputable::kAboveCurve:
        return "corrected amplitude above S-N curve";
    case NotComputable::kBelowCurve:
        return "corrected amplitude below S-N curve";
    case NotComputable::kBelowLimit:
        return "corrected amplitude below fatigue limit";
    case NotComputable::kNoCycles:
        return "spectrum contains no cycle";
    case NotComputable::kStrength:
        return "mean-stress correction not computable";
    case NotComputable::kNone:
        break;
    }
    return "unknown reason";       // 理论不可达（枚举已穷举）
}

/// **相对欠量**（相对量；**正 = 超出/低于判据的相对幅度**；无 ⇒ 0）
///
/// @param[in] value  受判的实际值。
/// @param[in] limit  判据边界（> 0）。
/// @return `|value − limit| / limit`（`limit ≤ 0` ⇒ 0）。
double RelativeShortfall(double value, double limit)
{
    if (!(limit > 0.0)) {
        return 0.0;                // 边界非正 ⇒ 无「相对」可言（不编造）
    }
    const double d = value - limit;
    return (d < 0.0) ? (-d / limit) : (d / limit);
}

/// 由**循环谱**与**模型**算出寿命（循环数）与 Miner 损伤
///
/// @param[in]  curve      材料曲线（只读；已通过结构与单调性校验）。
/// @param[in]  view       循环谱的**可消费子集**（只读；`kind` 必须是 SPECTRUM）。
/// @param[in]  model      平均应力模型。
/// @param[in]  tensileUlt 抗拉强度（Pa；≤ 0 = 未提供）。
/// @param[in]  yieldUlt   屈服强度（Pa；≤ 0 = 未提供）。
/// @param[out] life       出参寿命（循环数）。
/// @param[out] damage     出参 Miner 损伤。
/// @param[out] reason     出参「算不出来」的**原因**（`kNone` = 可算）。
/// @param[out] shortfall  出参**相对欠量**（相对量；无 ⇒ 0）。
/// @return true = 算得出（两个出参有效）；false = **不可算**（曲线外推 / 低于
///         疲劳极限 / 强度数据缺失 / 谱里没有循环）⇒ **两个出参都不写**。
///
/// ⚠ **归约次序（写死 ⇒ 逐位可复现）**：**幅值 bin 降序** ⇒ **同幅值内均值 bin
///   升序**（= 直方图的原下标升序）⇒ 全序（同一格唯一）⇒ 与裁定 139 的
///   「幅值降序 → … → 原下标升序」同族（分箱形态下没有「循环数」并列项）。
/// ⚠ **不计入残余段**（`14 篇 §2.3`：残余段单列，是否计入由用户决定 ⇒ 本层
///   **不**替用户决定）⇒ 残余段的循环**不参与**损伤与寿命。
/// ⚠ **只消费 2D 直方图**（`hyst`）⇒ `count[]`（1D 幅值谱）是同一批循环的
///   边缘分布 ⇒ 不作第二真源（1D/2D 互检是**生产者义务** ⇒ 裁定 137）。
bool LifeFromSpectrum(const XfFatigueCurve* curve, const SpectrumView& view,
                      MeanModel model, double tensileUlt, double yieldUlt,
                      double* life, double* damage,
                      NotComputable* reason, double* shortfall)
{
    const int32_t items = view.itemCount;
    const int32_t means = view.meanBinCount;
    *reason = NotComputable::kNone;      // 默认：可算（⇒ 失败路径才改写它）
    *shortfall = 0.0;

    // 幅值 bin 的**幅值**（`binLo × binRatio^i`）：**按下标升序递推**（⇒ 零
    //   libm 依赖 ⇒ 逐位可复现；⇒ 二进制公比时**逐位精确**）
    double amp[kSpecAmpBins] = {0.0};
    double a = view.binLo;
    for (int32_t i = 0; i < items; ++i) {
        amp[i] = a;
        a *= view.binRatio;
    }

    double sumDamage = 0.0;      // 累计损伤
    double sumCycles = 0.0;      // 累计循环数
    double lifeOut = 0.0;        // 反解出的寿命
    bool   lifeFixed = false;    // 是否已在谱内定位到 D = 1 的交点
    double lastLife = 0.0;       // 末条的 N（末条按比例时用）
    double lastDamageBefore = 0.0;
    double lastCyclesBefore = 0.0;
    bool   anyCell = false;      // 谱里是否至少有一个循环

    for (int32_t i = items - 1; i >= 0; --i) {              // **幅值降序**
        const double sigmaA = amp[i];
        for (int32_t m = 0; m < means; ++m) {               // **均值 bin 升序**
            const double n = view.hyst[m * kSpecAmpBins + i];
            if (!(n > 0.0)) {
                continue;
            }
            // 均值 bin 的**代表值 = 箱中心**（等宽线性分箱；裁定 137 的口径）
            const double sigmaM = view.meanLo +
                (view.meanHi - view.meanLo) *
                (static_cast<double>(m) + 0.5) / static_cast<double>(means);
            double sigmaEq = 0.0;
            if (!CorrectedAmplitude(model, sigmaA, sigmaM, tensileUlt, yieldUlt,
                                    &sigmaEq)) {
                // 不可算：强度数据缺失 / 修正分母 ≤ 0 ⇒ 无「相对欠量」可言
                *reason = NotComputable::kStrength;
                *shortfall = 0.0;
                return false;
            }
            const double lo = curve->stress[0];
            const double hi = curve->stress[curve->points - 1];
            if (sigmaEq < lo) {
                *reason = NotComputable::kBelowCurve;
                *shortfall = RelativeShortfall(sigmaEq, lo);
                return false;        // 曲线外推 ⇒ 不可算（哨兵 −1，**不**返状态码）
            }
            if (sigmaEq > hi) {
                *reason = NotComputable::kAboveCurve;
                *shortfall = RelativeShortfall(sigmaEq, hi);
                return false;        // 曲线外推 ⇒ 不可算（哨兵 −1，**不**返状态码）
            }
            if (sigmaEq < curve->fatigueLimit) {
                *reason = NotComputable::kBelowLimit;
                *shortfall = RelativeShortfall(sigmaEq, curve->fatigueLimit);
                return false;        // 低于疲劳极限（应力阈值）⇒ 不可算
            }
            const double nLife = LifeAtStress(curve, sigmaEq);
            const double d = n / nLife;               // 该条的损伤
            if (!lifeFixed && sumDamage + d >= 1.0) {
                // **逐条线性插值定位**：本条内使累计损伤到 1 所需的循环数
                lifeOut = sumCycles + nLife * (1.0 - sumDamage);
                lifeFixed = true;
            }
            lastLife = nLife;
            lastDamageBefore = sumDamage;
            lastCyclesBefore = sumCycles;
            sumDamage += d;
            sumCycles += n;
            anyCell = true;
        }
    }
    if (!anyCell) {
        *reason = NotComputable::kNoCycles;
        *shortfall = 0.0;        // 谱里没有循环 ⇒ 载荷侧无内容 ⇒ 无相对欠量
        return false;            // 谱里没有循环 ⇒ 不可算
    }
    if (!lifeFixed) {
        // **末条按比例**：整条谱的损伤不足 1 ⇒ 末条按剩余损伤比例外推
        lifeOut = lastCyclesBefore + lastLife * (1.0 - lastDamageBefore);
    }
    if (sumDamage > 1.0) {
        lifeOut = 0.0;                       // 寿命已耗尽（D > 1 ⇒ life = 0）
    }
    if (lifeOut < 0.0) {
        lifeOut = 0.0;
    }
    *life = lifeOut;
    *damage = sumDamage;
    return true;
}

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

XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg,
                        const char* curveName, XfFatigueResult* result)
{
    // ── ① 参数校验（失败 ⇒ **出参保持原值**：一个字节都不写）──────────────
    if (ctx == nullptr || cfg == nullptr || curveName == nullptr || result == nullptr) {
        return XF_BAD_PARAM;
    }
    if (result->structSize != static_cast<int32_t>(sizeof(XfFatigueResult))) {
        return XF_BAD_PARAM;      // 版本化结构体（S-2）：尺寸必须逐字相符
    }
    if (cfg->structSize != 0 &&
        cfg->structSize != static_cast<int32_t>(sizeof(XfFatigueConfig))) {
        return XF_BAD_PARAM;
    }
    const XfFatigueLoad* load = static_cast<const XfFatigueLoad*>(ctx);
    if (load->structSize != static_cast<int32_t>(sizeof(XfFatigueLoad))) {
        return XF_BAD_PARAM;      // 载荷结构体的版本必须逐字相符
    }
    if (load->spectrum == nullptr) {
        return XF_BAD_PARAM;      // 循环历程载体必填
    }
    const XfCycleSpectrum* spec = load->spectrum;

    // ── ② 能力边界（**绝不静默降级为「不修正」** ⇒ 那会让寿命**偏乐观**）──
    if (cfg->kind != XF_FAT_SN) {
        return XF_NOT_IMPLEMENTED;    // ε-N / 焊接 / 临界平面 / 裂纹 / TMF
    }
    MeanModel model = MeanModel::kNone;
    switch (cfg->meanStress) {
    case XF_MEAN_NONE:
        model = MeanModel::kNone;
        break;
    case XF_MEAN_GOODMAN:
        model = MeanModel::kGoodman;
        break;
    case XF_MEAN_GERBER:
        model = MeanModel::kGerber;
        break;
    case XF_MEAN_SODERBERG:
        model = MeanModel::kSoderberg;
        break;
    case XF_MEAN_MORROW:
    case XF_MEAN_SMITH:
    case XF_MEAN_USER:
        // 应变型（Morrow / SWT）与用户回调修正**本批未就绪**（裁定 181 ①）
        // ⇒ ⇒ 绝不降级为「不修正」⇒ ⇒ 宿主必须**显式**改选 NONE 或应力型
        return XF_NOT_IMPLEMENTED;
    default:
        return XF_BAD_PARAM;          // 越界枚举
    }

    // ── ③ 循环谱的结构合法性（**生产者义务的兜底校验**）────────────────────
    if (spec->structSize != static_cast<int32_t>(sizeof(XfCycleSpectrum))) {
        return XF_BAD_PARAM;
    }
    if (spec->kind != XF_CYCLE_SPECTRUM) {
        return XF_BAD_PARAM;      // 只有 SPECTRUM 形态带 2D 幅-均值直方图
    }
    if (spec->itemCount < 1 || spec->itemCount > kSpecAmpBins) {
        return XF_BAD_PARAM;
    }
    if (spec->meanBinCount < 1 || spec->meanBinCount > kSpecMeanBins) {
        return XF_BAD_PARAM;
    }
    if (!(spec->binRatio > 1.0) || !(spec->binLo > 0.0)) {
        return XF_BAD_PARAM;      // 对数分箱：公比 > 1、下界 > 0
    }
    if (!(spec->meanHi > spec->meanLo)) {
        return XF_BAD_PARAM;
    }
    if (!std::isfinite(spec->binLo) || !std::isfinite(spec->binRatio) ||
        !std::isfinite(spec->meanLo) || !std::isfinite(spec->meanHi)) {
        return XF_BAD_PARAM;      // 非有限值（生产者本应报 XF_OVERFLOW）
    }

    // ── ④ 取**分析级**材料曲线（按名；查不到 ⇒ XF_NOT_IMPLEMENTED）────────
    //    ⚠ 句柄是**值类型**（`XfHandle` = uint64）⇒ 取一份**本地副本**再取地址
    //    （`Ask` 的形参是 `XfAnalysis*` ⇒ 非 const；不改公共头签名）。
    XfAnalysis ana = load->analysis;
    const XfFatigueCurve* curve = nullptr;
    const XfStatus st = XfFatigueCurve_Ask(&ana, curveName, &curve);
    if (st != XF_OK) {
        return st;                // XF_NOT_IMPLEMENTED / XF_STALE_HANDLE（原样外传）
    }
    if (!CurveDataValid(curve)) {
        return XF_BAD_PARAM;      // 尺寸不符 / 点数越界 / 应力幅非升序
    }
    if (!LogNStrictlyDecreasing(curve)) {
        return XF_INVALID_DATA;   // 数据不变量被破坏（裁定 139 的 G-13）
    }

    // ── ⑤ 强度数据（**所选修正所需**缺失 ⇒ 拒绝计算；其余档 ⇒ 该档不可算）──
    const double tensileUlt = curve->tensileUlt;
    const double yieldUlt = curve->yieldUlt;
    if (tensileUlt > 0.0 && yieldUlt > 0.0 && yieldUlt > tensileUlt) {
        return XF_BAD_PARAM;      // 数据自相矛盾（屈服强度不可能大于抗拉强度）
    }
    if ((model == MeanModel::kGoodman || model == MeanModel::kGerber) &&
        !(tensileUlt > 0.0)) {
        return XF_BAD_PARAM;      // 所选修正所需的强度数据缺失（调用方前提不满足）
    }
    if (model == MeanModel::kSoderberg && !(yieldUlt > 0.0)) {
        return XF_BAD_PARAM;      // 同上
    }

    // ── ⑥ 四条口径的寿命与损伤（**同一求值路径** ⇒ 差异只来自修正式）──────
    //    ⚠ 只把**真正被消费**的字段交给求值路径（TIMEHIST / PSD / 折算 / 残余段
    //    **不消费** ⇒ 宿主不必为它们填数据）。
    const SpectrumView view{spec->itemCount, spec->meanBinCount, spec->binLo,
                            spec->binRatio, spec->meanLo, spec->meanHi,
                            spec->hyst};
    double baseLife = 0.0;
    double baseDamage = 0.0;
    NotComputable baseReason = NotComputable::kNone;
    double baseShort = 0.0;
    const bool baseOk = LifeFromSpectrum(curve, view, MeanModel::kNone,
                                         0.0, 0.0, &baseLife, &baseDamage,
                                         &baseReason, &baseShort);
    double goodmanLife = 0.0;
    double goodmanDamage = 0.0;
    NotComputable goodmanReason = NotComputable::kNone;
    double goodmanShort = 0.0;
    const bool goodmanOk = LifeFromSpectrum(curve, view, MeanModel::kGoodman,
                                            tensileUlt, yieldUlt,
                                            &goodmanLife, &goodmanDamage,
                                            &goodmanReason, &goodmanShort);
    double gerberLife = 0.0;
    double gerberDamage = 0.0;
    NotComputable gerberReason = NotComputable::kNone;
    double gerberShort = 0.0;
    const bool gerberOk = LifeFromSpectrum(curve, view, MeanModel::kGerber,
                                           tensileUlt, yieldUlt,
                                           &gerberLife, &gerberDamage,
                                           &gerberReason, &gerberShort);
    double soderbergLife = 0.0;
    double soderbergDamage = 0.0;
    NotComputable soderbergReason = NotComputable::kNone;
    double soderbergShort = 0.0;
    const bool soderbergOk = LifeFromSpectrum(curve, view, MeanModel::kSoderberg,
                                              tensileUlt, yieldUlt,
                                              &soderbergLife, &soderbergDamage,
                                              &soderbergReason, &soderbergShort);

    // 所选口径的寿命与损伤（**不可算 ⇒ 哨兵 −1**，不用状态码、不用 NaN）
    // ⚠ **连同「算不出来的原因 + 相对欠量」一起选出**（⇒ 进判定与故障 ⇒ 宿主
    //   知道**该换曲线、换载荷还是换修正** ⇒ 而不只是拿到一个 `−1`）。
    double selLife = -1.0;
    double selDamage = -1.0;
    NotComputable selReason = NotComputable::kNone;
    double selShort = 0.0;
    bool selOk = false;
    switch (model) {
    case MeanModel::kNone:
        selOk = baseOk;
        selReason = baseReason;
        selShort = baseShort;
        if (baseOk) {
            selLife = baseLife;
            selDamage = baseDamage;
        }
        break;
    case MeanModel::kGoodman:
        selOk = goodmanOk;
        selReason = goodmanReason;
        selShort = goodmanShort;
        if (goodmanOk) {
            selLife = goodmanLife;
            selDamage = goodmanDamage;
        }
        break;
    case MeanModel::kGerber:
        selOk = gerberOk;
        selReason = gerberReason;
        selShort = gerberShort;
        if (gerberOk) {
            selLife = gerberLife;
            selDamage = gerberDamage;
        }
        break;
    case MeanModel::kSoderberg:
        selOk = soderbergOk;
        selReason = soderbergReason;
        selShort = soderbergShort;
        if (soderbergOk) {
            selLife = soderbergLife;
            selDamage = soderbergDamage;
        }
        break;
    }

    // ── ⑦ 保守性标记（**只标记、不修正** ⇒ 不得用于回改寿命）──────────────
    uint32_t mask = 0u;
    if (cfg->meanStress == XF_MEAN_GOODMAN) {
        mask |= (1u << XF_CONSERV_GOODMAN);   // §12.2 第 1 行已启用
    }
    if (cfg->meanStress == XF_MEAN_SODERBERG) {
        mask |= (1u << XF_CONSERV_SODERBERG); // §12.2 第 2 行已启用
    }
    mask |= (1u << XF_CONSERV_NOMINAL);       // 本入口走名义 S-N ⇒ 不做局部修正
    mask |= (1u << XF_CONSERV_MINER);         // 损伤累积 = Miner 线性

    // 「平均应力修正的选择」的**寿命区间** = 三档的最小/最大（≥ 2 档可算时）
    double lo[kConservItems];
    double hi[kConservItems];
    for (int32_t i = 0; i < kConservItems; ++i) {
        lo[i] = -1.0;
        hi[i] = -1.0;
    }
    uint32_t rangeMask = 0u;
    double tierMin = 0.0;
    double tierMax = 0.0;
    int32_t tierNums = 0;
    if (goodmanOk) {
        tierMin = goodmanLife;
        tierMax = goodmanLife;
        tierNums = 1;
    }
    if (gerberOk) {
        if (tierNums == 0) {
            tierMin = gerberLife;
            tierMax = gerberLife;
        } else {
            if (gerberLife < tierMin) { tierMin = gerberLife; }
            if (gerberLife > tierMax) { tierMax = gerberLife; }
        }
        tierNums += 1;
    }
    if (soderbergOk) {
        if (tierNums == 0) {
            tierMin = soderbergLife;
            tierMax = soderbergLife;
        } else {
            if (soderbergLife < tierMin) { tierMin = soderbergLife; }
            if (soderbergLife > tierMax) { tierMax = soderbergLife; }
        }
        tierNums += 1;
    }
    if (tierNums >= 2) {
        lo[XF_CONSERV_GOODMAN] = tierMin;
        hi[XF_CONSERV_GOODMAN] = tierMax;
        lo[XF_CONSERV_SODERBERG] = tierMin;
        hi[XF_CONSERV_SODERBERG] = tierMax;
        rangeMask |= (1u << XF_CONSERV_GOODMAN) | (1u << XF_CONSERV_SODERBERG);
    }

    // ── ⑧ 判定通道（**每次返回 XF_OK 必写一次**；裁定 78 的 D9）────────────
    //   ⚠ **判定写在哪**：本族入口的 `ctx` 形参是**循环历程载荷** ⇒ ⇒ 载荷里的
    //   `analysis` 句柄是**唯一的诚实来源** ⇒ 由它借出**该分析自己的**层内上下文
    //   （故障槽在偏移 0）⇒ ⇒ 族写的判定落在**分析层步驱动读回的那一个槽**里
    //   （`Analysis.cpp` 的 `XfSolver_AskVerdict(ctx, &v)` ⇒ 同一个 ctx ⇒ 成对
    //   读回成立 ⇒ 宿主侧 `XfSolver_AskVerdict` 读得到「判定 + 故障」）。
    XfSolverCtx* sctx = nullptr;
    const XfStatus cs = XfSolver_AskCtx(&ana, &sctx);
    if (cs != XF_OK) {
        return cs;                       // XF_STALE_HANDLE（分析已销毁）—— 原样外传
    }
    // 族私有状态：**只取不建**（分配点唯一在分析层 ⇒ 族只填槽、不分配不释放）
    void* raw = nullptr;
    const XfStatus fs = XfSolver_AskFamilyState(&ana, XF_FAMILY_FATIGUE, 0, &raw);
    if (fs != XF_OK) {
        return fs;                       // XF_STALE_HANDLE（分析已销毁）—— 原样外传
    }
    XfFatigueState* fstate = static_cast<XfFatigueState*>(raw);
    if (fstate == nullptr) {
        // 族私有状态未就绪 ⇒ **不伪造一个「零状态」继续算**（诚实边界）
        return XF_NOT_IMPLEMENTED;       // MILD（族自身的失败，**不是**数值失败）
    }

    // ── 判定与故障（**成对**：判定说「这一步怎么了」，故障说「为什么、差在哪」）──
    //   ⚠ **不收敛不是状态码**（裁定 78 的 D9）⇒ ⇒ 本族**不把 MATH 段码返给编排层**
    //   （裁定 106 的族层翻译义务）：曲线外推等「算不出来」的情形一律走**判定 +
    //   故障**通道 ⇒ ⇒ 编排层读到的是 `XF_OK` + 判定，而不是一个外泄的段码。
    XfStatus vs = XF_OK;
    if (selOk) {
        // 收敛：写「已收敛」判定（**故障为空** ⇒ 与判定不矛盾）
        vs = XfSolver_ReportVerdict(sctx, static_cast<int32_t>(XF_STEP_CONVERGED),
                                    nullptr);
    } else {
        XfConvergeFault fault{};
        std::memset(&fault, 0, sizeof(fault));
        fault.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
        // ⚠ **类别映射（诚实登记）**：本族的失败根因是**材料层求值失败**
        //   （S-N 曲线在该等效幅值处**无定义** ⇒ 换曲线）⇒ 取本枚举里语义**最贴近**
        //   的「材料层」类别（`PLASTIC_REMAP` 的原义是「本构返回映射失败（材料层
        //   上溯）」）⇒ ⚠ **本族无塑性返回映射** ⇒ 本族只取其「**材料层求值失败**」
        //   的语义；建议动作取「**检查材料曲线**」⇒ 与根因**逐字对应**。
        fault.code = XF_CONV_F_PLASTIC_REMAP;
        fault.contactMode = XF_CMODE_NONE;     // 与接触无关
        fault.action = XF_ACT_REVIEW_MATERIAL;  // 检查材料曲线（单调性/软化段）
        fault.stepId = -1;                      // 族不知道步级记账 ⇒ 交给分析层
        fault.incId = -1;                       //   二次合并（裁定 78 的报告口径）
        fault.tryNums = fstate->lifeEvalTotal + 1;  // 族内累计评估次数（本族**无
        //   增量尝试语义** ⇒ 该字段填**族内计数**；分析层步末会二次合并覆盖它）
        fault.iterNums = 0;                     // 本族**无迭代** ⇒ 0（不编造）
        fault.maxIterNums = 0;
        fault.cutbackCount = 0.0;
        fault.residRatio = selShort;            // 相对欠量（无 ⇒ 0）
        fault.residTolerance = 0.0;             // 判据：等效幅值 ∈ 曲线定义域（零容差）
        fault.incSize = 0.0;                    // 本族**无增量**语义 ⇒ 0
        fault.dominantDofNums = 0;              // 无场 ⇒ 无自由度级定位
        fault.elementMinJac = 0.0;              // 无网格 ⇒ 不可知
        fault.contactPairNums = 0;              // 无接触
        std::snprintf(fault.actionHint, sizeof(fault.actionHint),
                      "fatigue: %s", NotComputableText(selReason));
        vs = XfSolver_ReportVerdict(sctx,
                                    static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION),
                                    &fault);
    }
    if (vs != XF_OK) {
        // 写不出判定/故障 ⇒ **绝不能报成功**（裁定 164⑤）⇒ 出参**保持原值**
        return XF_BAD_PARAM;
    }

    // ── ⑨ 族私有状态（**分析级**：跨步累积、**不随步清**）+ 写回结果 ─────────
    fstate->lifeEvalTotal += 1;
    if (!selOk) {
        fstate->notComputableTotal += 1;
    }
    fstate->lastLife = selLife;
    std::memset(result, 0, sizeof(*result));
    result->structSize = static_cast<int32_t>(sizeof(XfFatigueResult));
    result->status = static_cast<int32_t>(XF_OK);
    result->kind = static_cast<int32_t>(cfg->kind);
    result->criticalFound = 0;               // 本入口不由本层求控制平面/热点
    result->lifeMin = selLife;
    result->lifeAtMax = selLife;             // 一次只评估一个循环谱 ⇒ 只有一个位置
    result->damage = selDamage;
    result->safetyUsed = cfg->safetyFactor;
    result->planeAngle = -1.0;               // 本入口不求临界平面
    result->hotElemId = -1;                  // 本入口无单元号
    result->lifeGoodman = goodmanOk ? goodmanLife : -1.0;
    result->lifeGerber = gerberOk ? gerberLife : -1.0;
    result->lifeSoderberg = soderbergOk ? soderbergLife : -1.0;
    result->extrapolateDistance = -1.0;      // 本入口**不做外推**
    result->meanStressAvail = 0u;
    if (goodmanOk) { result->meanStressAvail |= 1u; }
    if (gerberOk) { result->meanStressAvail |= 2u; }
    if (soderbergOk) { result->meanStressAvail |= 4u; }
    result->damageRule = static_cast<uint32_t>(XF_DAMRULE_MINER);
    result->conservatismMask = mask;
    result->conservatismRangeMask = rangeMask;
    result->extrapolated = 0;                // 未外推
    result->extrapolateFitNums = 0;          // 未外推 ⇒ 无拟合点
    for (int32_t i = 0; i < kConservItems; ++i) {
        result->conservatismLifeLo[i] = lo[i];
        result->conservatismLifeHi[i] = hi[i];
    }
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
