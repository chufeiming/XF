/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestResultModel.cpp
 *  模块:   tests / unit / post / result
 *  职责:   L9 结果模型**追加类型** `XfCycleSpectrum`（循环历程载体）的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件钉的是「类型契约」而不是「数值行为」**：`XfCycleSpectrum` 是
 *      **纯数据载体**（L9 惯例：类型不带入口 ⇒ 类型本身不返码）⇒ 被测对象是
 *      **布局、不变量与失败语义**；数值行为属后续实现批次。
 *
 *      ① **布局契约**：`structSize` 在**首字段**；8 字节对齐；**尾部无隐式填充**；
 *         既有类型一字未动（追加类型 ⇒ ABI 纯新增）。
 *      ② **容量契约**：数组长度即上限（越界 ⇒ `XF_BAD_PARAM`，**不静默截断**）；
 *         幅值 bin 容量**必须放得下** §2.2 的默认 `n_bins = 200`。
 *      ③ **枚举纪律**：两个枚举的「未声明」值恒为 **0**（0 不代表"默认"）。
 *      ④ **往返写读逐位相同** + **确定性**（两次构造逐位相同 ⇒ 可进结果库）。
 *      ⑤ **失败语义用状态码**：越界 ⇒ `XF_BAD_PARAM`；非有限值 ⇒ `XF_OVERFLOW`；
 *         1D/2D 不自洽 ⇒ `XF_INVALID_DATA`。
 *
 *      **独立 oracle**：本套件的期望值全部**由正本与散文推导**（容量下限来自
 *      `14 篇 §2.2` / `§10.3`，状态码来自 `Post/Result.h` 的生产者义务），
 *      **不取自任何实现** ⇒ 被测头被改坏（容量缩水 / 字段换位 / 语义漂移）时
 *      本套件必须变红 ⇒ 突变验证见交稿摘要。
 *------------------------------------------------------------------------------
 *  依赖:   xf/post/result.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 135 / `14 篇` G-1：L9 追加类型的契约测试）
 *============================================================================*/
#include "XF/Post/Result.h"

#include "Assert.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {

// ── 容量（**由类型自身导出** ⇒ 头改容量时本套件不必改常数；但"文档化容量"与
//    "正本下限"两条断言会变红 ⇒ 容量改动必须显式过审）────────────────────────
constexpr std::size_t kBinCap    = sizeof(XfCycleSpectrum::count) / sizeof(double);
constexpr std::size_t kTimeCap   = sizeof(XfCycleSpectrum::time) / sizeof(double);
constexpr std::size_t kPsdCap    = sizeof(XfCycleSpectrum::freq) / sizeof(double);
constexpr std::size_t kFoldCap   = sizeof(XfCycleSpectrum::foldSigmaEq) / sizeof(double);
constexpr std::size_t kHystCells = sizeof(XfCycleSpectrum::hyst) / sizeof(double);
/// 迟滞谱的**固定步距**（= 幅值 bin 容量；`Result.h` 散文同款）
constexpr std::size_t kHystStride = kBinCap;
/// 均值轴分箱数上限（= 迟滞谱格数 / 步距）
constexpr std::size_t kMeanBinCap = kHystCells / kHystStride;

// ── 正本推导的下限与口径（**判据的来源，不取自被测实现**）──────────────────
/// `14 篇 §2.2`：默认 `n_bins = 200` 对数分箱 ⇒ 幅值 bin 容量必须放得下
constexpr int32_t kSpecDefaultBins = 200;
/// `14 篇 §10.3` 裁定 2/4：Dirlik + Morrow + 第三条路径 ⇒ 折算条目至少 3 条
constexpr int32_t kSpecFoldMinimum = 3;
/// `14 篇 §10.4`：窄带判据 `f_lower / f_upper >= 0.1` 视为窄带
constexpr double kSpecNarrowBandRatio = 0.1;
/// `Result.h` 散文：1D 幅值谱与 2D 迟滞谱互检的相对容差
constexpr double kConsistencyTol = 1e-9;

/// 幅值 bin 的对数公比（测试用值；`14 篇 §2.2` 的对数分箱）
constexpr double kBinRatio = 1.2;
/// 幅值分箱下界（SI Pa）
constexpr double kBinLo = 1.0e7;
/// 残余段幅值（SI Pa；`14 篇 §2.3`）
constexpr double kResidualAmp = 1.5e7;
/// 残余段均值（SI Pa；`14 篇 §2.3`）
constexpr double kResidualMean = -2.0e7;
/// 残余段循环数（`14 篇 §2.3`：默认计入 0.5 个循环）
constexpr double kResidualCount = 0.5;

/// 全字段有限性扫描（**未用槽位也算**：生产者先清零整个对象 ⇒ 槽位恒 0 ⇒ 有限）
bool AllFinite(const XfCycleSpectrum& sp)
{
    if (!std::isfinite(sp.binLo) || !std::isfinite(sp.binRatio) ||
        !std::isfinite(sp.meanLo) || !std::isfinite(sp.meanHi) ||
        !std::isfinite(sp.residualAmp) || !std::isfinite(sp.residualMean) ||
        !std::isfinite(sp.residualCount) || !std::isfinite(sp.m0) ||
        !std::isfinite(sp.m1) || !std::isfinite(sp.freqLo) ||
        !std::isfinite(sp.freqHi)) {
        return false;
    }
    for (std::size_t i = 0; i < kTimeCap; ++i) {
        if (!std::isfinite(sp.time[i]) || !std::isfinite(sp.value[i])) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kBinCap; ++i) {
        if (!std::isfinite(sp.count[i])) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kHystCells; ++i) {
        if (!std::isfinite(sp.hyst[i])) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kPsdCap; ++i) {
        if (!std::isfinite(sp.freq[i]) || !std::isfinite(sp.psd[i])) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kFoldCap; ++i) {
        if (!std::isfinite(sp.foldSigmaEq[i]) || !std::isfinite(sp.foldNEq[i]) ||
            !std::isfinite(sp.foldDFactor[i])) {
            return false;
        }
    }
    return true;
}

/// 1D 幅值谱与 2D 迟滞谱的一致性（散文：共用同一套幅值分箱 ⇒ 列合计互检）
bool Consistent(const XfCycleSpectrum& sp)
{
    for (int32_t i = 0; i < sp.itemCount; ++i) {
        double sum = 0.0;
        for (int32_t m = 0; m < sp.meanBinCount; ++m) {
            const std::size_t k = static_cast<std::size_t>(m) * kHystStride +
                                  static_cast<std::size_t>(i);
            sum += sp.hyst[k];
        }
        const double ref = sp.count[static_cast<std::size_t>(i)];
        const double mag = (std::fabs(sum) > std::fabs(ref)) ? std::fabs(sum)
                                                               : std::fabs(ref);
        if (mag <= 0.0) {
            continue;               // 两边同为 0 ⇒ 自洽
        }
        if (std::fabs(sum - ref) / mag > kConsistencyTol) {
            return false;
        }
    }
    return true;
}

/// **参考生产者**：按 `Post/Result.h` 散文的"生产者义务"实现（不变量 → 状态码）。
/// ⚠ 它是**判据的独立编码**：期望状态码来自散文，不取自任何实现 ⇒ 被测头被改坏
///   时本套件必须变红（突变验证见交稿摘要）。
XfStatus Produce(const XfCycleSpectrum* sp)
{
    if (sp == nullptr) {
        return XF_BAD_PARAM;
    }
    if (sp->structSize != static_cast<int32_t>(sizeof(XfCycleSpectrum))) {
        return XF_BAD_PARAM;
    }
    if (sp->halfCycleCount < 0) {
        return XF_BAD_PARAM;
    }
    if (sp->foldCount < 0 || sp->foldCount > static_cast<int32_t>(kFoldCap)) {
        return XF_BAD_PARAM;
    }
    switch (sp->kind) {
    case XF_CYCLE_TIMEHIST:
        if (sp->itemCount < 0 || sp->itemCount > static_cast<int32_t>(kTimeCap)) {
            return XF_BAD_PARAM;
        }
        break;
    case XF_CYCLE_SPECTRUM:
        if (sp->itemCount < 0 || sp->itemCount > static_cast<int32_t>(kBinCap)) {
            return XF_BAD_PARAM;
        }
        if (sp->meanBinCount < 0 ||
            sp->meanBinCount > static_cast<int32_t>(kMeanBinCap)) {
            return XF_BAD_PARAM;
        }
        if (!(sp->binRatio > 1.0) || !(sp->binLo > 0.0)) {
            return XF_BAD_PARAM;       // 对数分箱要求公比 > 1、下界 > 0
        }
        if (!(sp->meanHi > sp->meanLo)) {
            return XF_BAD_PARAM;       // 均值轴区间非法
        }
        break;
    case XF_CYCLE_PSD:
        if (sp->itemCount < 0 || sp->itemCount > static_cast<int32_t>(kPsdCap)) {
            return XF_BAD_PARAM;
        }
        break;
    default:
        return XF_BAD_PARAM;           // 含「未声明」（0）与越界取值
    }
    if (!AllFinite(*sp)) {
        return XF_OVERFLOW;             // 非有限值 ⇒ XF_OVERFLOW
    }
    if (sp->kind == XF_CYCLE_SPECTRUM && !Consistent(*sp)) {
        return XF_INVALID_DATA;        // 1D 与 2D 不自洽
    }
    return XF_OK;
}

/// 窄带判据（`14 篇 §10.4`：`f_lower / f_upper >= 0.1` 视为窄带）
bool NarrowBandAdmissible(const XfCycleSpectrum& sp)
{
    if (!(sp.freqHi > 0.0)) {
        return false;
    }
    return (sp.freqLo / sp.freqHi) >= kSpecNarrowBandRatio;
}

/// 造一份**合法的计数结果**（SPECTRUM 形态；`14 篇 §2.2`：1D 与 2D 同时给出）
XfCycleSpectrum MakeSpectrum()
{
    XfCycleSpectrum sp{};
    std::memset(&sp, 0, sizeof(sp));
    sp.structSize = static_cast<int32_t>(sizeof(XfCycleSpectrum));
    sp.kind       = XF_CYCLE_SPECTRUM;
    sp.itemCount  = 8;                          // 8 个幅值 bin
    sp.meanBinCount = 4;                        // 4 个均值 bin
    sp.halfCycleCount = 2;                      // §2.2 必答①：半循环数必须标记
    sp.binLo      = kBinLo;
    sp.binRatio   = kBinRatio;
    sp.meanLo     = -5.0e7;
    sp.meanHi     = 5.0e7;
    sp.residualAmp   = kResidualAmp;            // §2.3
    sp.residualMean  = kResidualMean;           // §2.3
    sp.residualCount = kResidualCount;          // §2.3
    for (int32_t m = 0; m < sp.meanBinCount; ++m) {
        for (int32_t i = 0; i < sp.itemCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(m) * kHystStride +
                                  static_cast<std::size_t>(i);
            sp.hyst[k] = 1.0 + static_cast<double>(m) * 10.0 +
                         static_cast<double>(i);
        }
    }
    for (int32_t i = 0; i < sp.itemCount; ++i) {   // 1D = 2D 的幅值列合计
        double sum = 0.0;
        for (int32_t m = 0; m < sp.meanBinCount; ++m) {
            const std::size_t k = static_cast<std::size_t>(m) * kHystStride +
                                  static_cast<std::size_t>(i);
            sum += sp.hyst[k];
        }
        sp.count[static_cast<std::size_t>(i)] = sum;
    }
    return sp;
}

/// 造一份**合法的离散时间历程**（TIMEHIST 形态；`14 篇 §2.1`）
XfCycleSpectrum MakeTimeHistory()
{
    XfCycleSpectrum sp{};
    std::memset(&sp, 0, sizeof(sp));
    sp.structSize = static_cast<int32_t>(sizeof(XfCycleSpectrum));
    sp.kind       = XF_CYCLE_TIMEHIST;
    sp.itemCount  = 16;
    for (int32_t i = 0; i < sp.itemCount; ++i) {
        sp.time[static_cast<std::size_t>(i)] =
            static_cast<double>(i) * 1.0e-3;
        sp.value[static_cast<std::size_t>(i)] =
            1.0e7 * std::sin(static_cast<double>(i) * 0.5);
    }
    return sp;
}

/// 造一份**合法的 PSD 记录**（PSD 形态 + 三条折算；`14 篇 §10.3` 裁定 2/4）
XfCycleSpectrum MakePsd()
{
    XfCycleSpectrum sp{};
    std::memset(&sp, 0, sizeof(sp));
    sp.structSize = static_cast<int32_t>(sizeof(XfCycleSpectrum));
    sp.kind       = XF_CYCLE_PSD;
    sp.itemCount  = 32;
    for (int32_t i = 0; i < sp.itemCount; ++i) {
        sp.freq[static_cast<std::size_t>(i)] =
            static_cast<double>(i + 1) * 10.0;
        sp.psd[static_cast<std::size_t>(i)] =
            1.0e3 / (1.0 + static_cast<double>(i));
    }
    sp.m0      = 1.0e4;
    sp.m1      = 2.0e5;
    sp.freqLo  = 20.0;
    sp.freqHi  = 200.0;
    sp.foldCount = 3;
    sp.foldMethod[0] = XF_CYCLEM_DIRLIK;
    sp.foldMethod[1] = XF_CYCLEM_MORROW;
    sp.foldMethod[2] = XF_CYCLEM_NARROWBAND;
    for (int32_t i = 0; i < sp.foldCount; ++i) {
        sp.foldSigmaEq[static_cast<std::size_t>(i)] = 5.0e7 + 1.0e6 *
            static_cast<double>(i);
        sp.foldNEq[static_cast<std::size_t>(i)] = 1.0e5 + 1.0e3 *
            static_cast<double>(i);
        sp.foldDFactor[static_cast<std::size_t>(i)] = 0.9;
    }
    return sp;
}

/// ★ **布局契约**：`structSize` 首字段 · 8 字节对齐 · 尾部无隐式填充
void CaseLayout()
{
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, structSize), std::size_t(0));
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, kind), std::size_t(4));
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, binLo) % 8, std::size_t(0));
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, foldSigmaEq) % 8, std::size_t(0));
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, time) % 8, std::size_t(0));
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, hyst) % 8, std::size_t(0));
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, freq) % 8, std::size_t(0));
    XF_ASSERT_EQ(sizeof(XfCycleSpectrum) % 8, std::size_t(0));
    // 末成员恰好抵到结构体末尾 ⇒ **无尾部隐式填充**
    XF_ASSERT_EQ(offsetof(XfCycleSpectrum, psd) + sizeof(XfCycleSpectrum::psd),
                 sizeof(XfCycleSpectrum));
    // 首字段的语义：生产者写入的 `structSize` 必须等于 `sizeof`
    XfCycleSpectrum sp = MakeSpectrum();
    XF_ASSERT_EQ(sp.structSize, static_cast<int32_t>(sizeof(XfCycleSpectrum)));
    XF_ASSERT_EQ(sp.structSize, static_cast<int32_t>(sizeof(sp)));
}

/// ★ **容量契约**：文档化容量 + 正本下限（越界 ⇒ 不静默截断）
void CaseCapacity()
{
    // 文档化容量（`Result.h` 散文的"定长容量"段）
    XF_ASSERT_EQ(kTimeCap, std::size_t(256));
    XF_ASSERT_EQ(kBinCap, std::size_t(256));
    XF_ASSERT_EQ(kMeanBinCap, std::size_t(8));
    XF_ASSERT_EQ(kPsdCap, std::size_t(128));
    XF_ASSERT_EQ(kFoldCap, std::size_t(3));
    // 正本下限：§2.2 的默认 `n_bins = 200` 必须放得下
    XF_ASSERT_GE(kBinCap, static_cast<std::size_t>(kSpecDefaultBins));
    // 正本下限：§10.3 裁定 2/4 ⇒ 三条折算（Dirlik / Morrow / 第三条）
    XF_ASSERT_GE(kFoldCap, static_cast<std::size_t>(kSpecFoldMinimum));
    XF_ASSERT_GE(kMeanBinCap, std::size_t(1));
    XF_ASSERT_GE(kTimeCap, std::size_t(2));
    XF_ASSERT_GE(kPsdCap, std::size_t(2));
}

/// ★ **枚举纪律**：「未声明」恒为 0（0 不代表"默认"）
void CaseEnumDiscipline()
{
    XF_ASSERT_EQ(static_cast<int32_t>(XF_CYCLE_NONE), 0);
    XF_ASSERT_EQ(static_cast<int32_t>(XF_CYCLEM_NONE), 0);
    XF_ASSERT_NE(static_cast<int32_t>(XF_CYCLE_TIMEHIST),
                 static_cast<int32_t>(XF_CYCLE_SPECTRUM));
    XF_ASSERT_NE(static_cast<int32_t>(XF_CYCLE_SPECTRUM),
                 static_cast<int32_t>(XF_CYCLE_PSD));
    XF_ASSERT_NE(static_cast<int32_t>(XF_CYCLEM_RAINFLOW),
                 static_cast<int32_t>(XF_CYCLEM_DIRLIK));
    XF_ASSERT_NE(static_cast<int32_t>(XF_CYCLEM_DIRLIK),
                 static_cast<int32_t>(XF_CYCLEM_MORROW));
    XF_ASSERT_NE(static_cast<int32_t>(XF_CYCLEM_MORROW),
                 static_cast<int32_t>(XF_CYCLEM_NARROWBAND));
}

/// ★ **往返写读逐位相同** + **确定性**（两次构造逐位相同）
void CaseRoundTripAndDeterminism()
{
    const XfCycleSpectrum a = MakeSpectrum();
    XfCycleSpectrum b{};
    std::memset(&b, 0, sizeof(b));
    std::memcpy(&b, &a, sizeof(a));
    XF_ASSERT_EQ(std::memcmp(&a, &b, sizeof(a)), 0);
    // 语义字段逐项可读回（不是只比字节）
    XF_ASSERT_EQ(b.halfCycleCount, a.halfCycleCount);
    XF_ASSERT_EQ(b.itemCount, a.itemCount);
    XF_ASSERT_EQ(b.meanBinCount, a.meanBinCount);
    XF_ASSERT_EQ(b.residualAmp, a.residualAmp);
    XF_ASSERT_EQ(b.residualMean, a.residualMean);
    XF_ASSERT_EQ(b.residualCount, a.residualCount);
    XF_ASSERT_EQ(b.binLo, a.binLo);
    XF_ASSERT_EQ(b.binRatio, a.binRatio);
    XF_ASSERT_EQ(b.count[0], a.count[0]);
    XF_ASSERT_EQ(b.hyst[0], a.hyst[0]);
    // 确定性：两次独立构造 ⇒ 逐位相同
    const XfCycleSpectrum c = MakeSpectrum();
    XF_ASSERT_EQ(std::memcmp(&a, &c, sizeof(a)), 0);
    const XfCycleSpectrum t1 = MakeTimeHistory();
    const XfCycleSpectrum t2 = MakeTimeHistory();
    XF_ASSERT_EQ(std::memcmp(&t1, &t2, sizeof(t1)), 0);
    const XfCycleSpectrum p1 = MakePsd();
    const XfCycleSpectrum p2 = MakePsd();
    XF_ASSERT_EQ(std::memcmp(&p1, &p2, sizeof(p1)), 0);
}

/// ★ **失败语义用状态码**（越界 / 非有限 / 不自洽）
void CaseFailureCodes()
{
    XF_ASSERT_ST(Produce(nullptr), XF_BAD_PARAM);

    XfCycleSpectrum sp = MakeSpectrum();
    XF_ASSERT_ST(Produce(&sp), XF_OK);

    // `structSize` 不符 ⇒ XF_BAD_PARAM
    XfCycleSpectrum bad = sp;
    bad.structSize = static_cast<int32_t>(sizeof(XfCycleSpectrum)) + 4;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // `kind` 越界（含"未声明" 0）⇒ XF_BAD_PARAM
    bad = sp;
    bad.kind = XF_CYCLE_NONE;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);
    bad.kind = static_cast<int32_t>(99);
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // 点数 > 容量 ⇒ XF_BAD_PARAM（**不静默截断**）
    bad = sp;
    bad.itemCount = static_cast<int32_t>(kBinCap) + 1;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);
    bad = sp;
    bad.itemCount = -1;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // 均值 bin 数越界 ⇒ XF_BAD_PARAM
    bad = sp;
    bad.meanBinCount = static_cast<int32_t>(kMeanBinCap) + 1;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // 折算条目越界 ⇒ XF_BAD_PARAM
    bad = sp;
    bad.foldCount = static_cast<int32_t>(kFoldCap) + 1;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // 半循环数为负 ⇒ XF_BAD_PARAM
    bad = sp;
    bad.halfCycleCount = -1;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // 对数分箱的公比非法 ⇒ XF_BAD_PARAM
    bad = sp;
    bad.binRatio = 1.0;
    XF_ASSERT_ST(Produce(&bad), XF_BAD_PARAM);

    // 非有限值 ⇒ XF_OVERFLOW（NaN 与 ±Inf 都算）
    bad = sp;
    bad.count[0] = std::numeric_limits<double>::quiet_NaN();
    XF_ASSERT_ST(Produce(&bad), XF_OVERFLOW);
    bad = sp;
    bad.residualMean = std::numeric_limits<double>::infinity();
    XF_ASSERT_ST(Produce(&bad), XF_OVERFLOW);
    bad = MakePsd();
    bad.psd[3] = -std::numeric_limits<double>::infinity();
    XF_ASSERT_ST(Produce(&bad), XF_OVERFLOW);

    // 1D 与 2D 不自洽 ⇒ XF_INVALID_DATA
    bad = sp;
    bad.count[0] += 1.0e6;
    XF_ASSERT_ST(Produce(&bad), XF_INVALID_DATA);

    // 时程与 PSD 两条路径的容量越界同样是 XF_BAD_PARAM
    XfCycleSpectrum th = MakeTimeHistory();
    th.itemCount = static_cast<int32_t>(kTimeCap) + 1;
    XF_ASSERT_ST(Produce(&th), XF_BAD_PARAM);
    XfCycleSpectrum psd = MakePsd();
    psd.itemCount = static_cast<int32_t>(kPsdCap) + 1;
    XF_ASSERT_ST(Produce(&psd), XF_BAD_PARAM);
}

/// ★ **§10.4 窄带判据**：带宽比 < 0.1 ⇒ 不得按窄带解析出结果
void CaseNarrowBandCriterion()
{
    XfCycleSpectrum psd = MakePsd();
    XF_ASSERT_TRUE(NarrowBandAdmissible(psd));      // 20/200 = 0.1 ⇒ 窄带
    psd.freqLo = 10.0;
    XF_ASSERT_FALSE(NarrowBandAdmissible(psd));     // 10/200 = 0.05 ⇒ 超界
    psd.freqLo = 20.0;
    psd.freqHi = 0.0;
    XF_ASSERT_FALSE(NarrowBandAdmissible(psd));     // 非法带宽 ⇒ 不得判窄带
}

/// ★ **三条路径都必须是合法的生产者输出**（`14 篇 §2.1` / §10.1）
void CaseThreePaths()
{
    const XfCycleSpectrum th = MakeTimeHistory();
    const XfCycleSpectrum sp0 = MakeSpectrum();
    const XfCycleSpectrum ps0 = MakePsd();
    XF_ASSERT_ST(Produce(&th), XF_OK);
    XF_ASSERT_ST(Produce(&sp0), XF_OK);
    XF_ASSERT_ST(Produce(&ps0), XF_OK);
    // PSD 记录必须带方法标注（§10.3 裁定 1）
    const XfCycleSpectrum psd = MakePsd();
    XF_ASSERT_EQ(psd.foldCount, 3);
    XF_ASSERT_EQ(psd.foldMethod[0], static_cast<int32_t>(XF_CYCLEM_DIRLIK));
    XF_ASSERT_EQ(psd.foldMethod[1], static_cast<int32_t>(XF_CYCLEM_MORROW));
    XF_ASSERT_EQ(psd.foldMethod[2], static_cast<int32_t>(XF_CYCLEM_NARROWBAND));
    // §2.2 必答①：半循环数必须被标记
    const XfCycleSpectrum sp = MakeSpectrum();
    XF_ASSERT_EQ(sp.halfCycleCount, 2);
    // §2.3：残余段单独一行，默认计入 0.5 个循环
    XF_ASSERT_EQ(sp.residualCount, kResidualCount);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L9 结果模型追加类型 "
                "`XfCycleSpectrum`（D-10 裁定 135）===\n");
    CaseLayout();
    CaseCapacity();
    CaseEnumDiscipline();
    CaseRoundTripAndDeterminism();
    CaseFailureCodes();
    CaseNarrowBandCriterion();
    CaseThreePaths();
    XfTest::Report("Unit/Post/ResultModel");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
