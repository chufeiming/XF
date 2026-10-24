/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   CycleSpectrum.h
 *  模块:   solver（L8 编排） / cyclespectrum（循环历程载体）
 *  职责:   承载**循环历程**（时程 / 计数谱 / 迟滞直方图 / 频域 PSD）的**纯数据
 *          载体**：两种承载形态枚举 + 一个定长载体结构体
 *          （`txt/XF/14_疲劳与寿命设计.md §2 §10`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么从 L9 下沉到 L8**（D-10 裁定 138 · 方案 (a) 采纳）：该载体原在
 *      L9 `Post/Result.h`（结果模型层）⇒ ⇒ **L8 求解层看不见它** ⇒ ⇒ 疲劳族的
 *      寿命评估拿不到循环历程 ⇒ ⇒ 载体与消费方**必须同层可及** ⇒ ⇒ 下沉到
 *      L8 公共头 `XF/Solver/CycleSpectrum.h`。
 *      ⇒ **依赖方向**：L9 `Post/Result.h` 改为 include 本头 ⇒ 仍是 **L9→L8 的
 *      向下依赖**（允许）⇒ ⇒ `depscan` 的 D001 保持 **0**。
 *      ⇒ **不产生链接依赖**：本头**只有类型、没有入口** ⇒ ⇒ L9 目标**不需要**
 *      链接 L8 求解库 ⇒ ⇒ 下沉**不引入**新的链接边。
 *
 *      **本头是纯数据类型**：无入口、无状态、**不返码** ⇒ ⇒ 失败语义只写成
 *      **生产者义务**（见下方 `XfCycleSpectrum` 的失败语义段）。
 *
 *      **零分配、不持宿主指针**：全部数据装在本结构体的**定长数组**里，配计数
 *      字段 ⇒ 可整体 memcpy 进结果库（XCR）⇒ 无生命周期、无悬空指针。
 *
 *      **口径（裁定 137 已定案；正本未写处取「不追加字段即可自描述」者）**：
 *      ① 迟滞谱的**均值轴分箱口径** = **等宽线性**（`meanBinCount` 个等宽区间，
 *      边界 `meanLo` / `meanHi` ⇒ 三字段即完整描述 ⇒ 往返写读逐位可复现）；
 *      ② 1D 谱的**幅值轴即该对数分箱**（正本 §2.2 明文）⇒ bin i 的幅值 =
 *      `binLo × binRatio^i` ⇒ 不另存幅值数组（另存 = 第二真源）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status（int32_t / double 的整型与浮点宽度）
 *  导出:   XfCycleSpectrumKind、XfCycleCountMethod、XfCycleSpectrum
 *  不变量: `structSize` 首字段 == sizeof(XfCycleSpectrum)；分箱轴只由
 *          `binLo`/`binRatio`/`meanLo`/`meanHi` 描述（无第二真源）；未用槽位恒为 0
 *  线程:   immutable（纯数据载体；生产者在交付前写满，写后只读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  **自 L9 `Post/Result.h` 下沉到 L8**（D-10 裁定 138 ·
 *                      方案 (a) 采纳；与疲劳族**批 C**合批 ⇒ 一次 ABI 重基线）：
 *                      ① 承载 `XfCycleSpectrumKind` / `XfCycleCountMethod` /
 *                      `XfCycleSpectrum` 三型（**逐字搬移** ⇒ 字段、顺序、维数、
 *                      注释一字未改）；② **谱形因子 `D` 的语义订正**（裁定 141 ⑧）：
 *                      `foldDFactor[3]` 改为**已废止**（XF 不使用单一谱形因子
 *                      `D` ⇒ 生产者**必须填 0**）⇒ **只改尾随注释** ⇒ 字段名 /
 *                      类型 / 顺序 / 数量**一字未动** ⇒ 非破坏性。
 *============================================================================*/
#ifndef XF_SOLVER_FATIGUE_CYCLESPECTRUM_H
#define XF_SOLVER_FATIGUE_CYCLESPECTRUM_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 循环历程的承载形态（**0 = 未声明**，不是"默认"）。[STABLE]
 * @note 本枚举的 3 个形态覆盖 `14 篇` 的**三条结果路径**（§2.1 离散时间历程 ·
 *       §2.2 计数结果 · §10.1 频域 PSD）；**不是** §2.1 全部输入形式的逐项
 *       枚举 ——§2.1 的其它输入形式（**飞行剖面**等）其输入**仍是时程** ⇒ 走
 *       `XF_CYCLE_TIMEHIST` ⇒ 不另设形态（裁定 137 定案）。
 *       `XF_CYCLE_SPECTRUM` 一项同时承载
 *       §2.2 规定的 **1D 幅值谱与 2D 幅-均值迟滞直方图**——§2.2 明写二者
 *       **必须同时输出**（只给 1D 谱 ⇒ SWT/Morrow 一类需均值信息的模型无法使用）。
 * @see XfCycleSpectrum
 */
typedef enum XfCycleSpectrumKind : int {
    XF_CYCLE_NONE     = 0,  ///< **未声明**（0 不代表"默认"；同 `Post/Derived.h` 纪律）
    XF_CYCLE_TIMEHIST = 1,  ///< 离散时间历程（`14 篇 §2.1`：rainflow 的输入）
    XF_CYCLE_SPECTRUM = 2,  ///< 计数结果：1D 幅值谱 + 2D 幅-均值迟滞直方图（`14 篇 §2.2`）
    XF_CYCLE_PSD      = 3   ///< 频域 PSD（`14 篇 §10.1`：频域修正路径的输入）
} XfCycleSpectrumKind;

/**
 * @brief 循环计数 / 频域折算方法（**0 = 未声明**，不是"默认"）。[STABLE]
 * @note `14 篇 §10.3` 裁定 1：频域结果**必须**标注所用方法与谱形因子 D ⇒ 方法是
 *       结果的一部分，不是日志。裁定 2/4 要求 Dirlik、Morrow 与第三条路径**同时**
 *       给出并报告差异 ⇒ 本类型按 `foldCount` 承载多条折算结果（不是单值）。
 * @see XfCycleSpectrum
 */
typedef enum XfCycleCountMethod : int {
    XF_CYCLEM_NONE       = 0,  ///< **未声明**
    XF_CYCLEM_RAINFLOW   = 1,  ///< 时域 rainflow 计数（ASTM E1049；`14 篇 §2.1`）
    XF_CYCLEM_DIRLIK     = 2,  ///< Dirlik 频域修正（`14 篇 §10.3`；默认路径）
    XF_CYCLEM_MORROW     = 3,  ///< Morrow 频域修正（`14 篇 §10.3` 裁定 2：对照输出）
    XF_CYCLEM_NARROWBAND = 4   ///< 窄带解析（Rice；`14 篇 §10.4`：窄带输入的默认路径）
} XfCycleCountMethod;

/**
 * @brief 循环历程（**L8 循环历程载体**；`14 篇` G-1 缺口表 · §2 · §10）。[STABLE]
 * @note **为什么有这个类型**：`14 篇` G-1 缺口表逐字写明「无『循环历程』的数据类型
 *       （时程/PSD/hysterogram）⇒ §2 的 rainflow、PSD 路径无处安放」⇒ 本类型是
 *       该缺口的载体（D-10 裁定 135；**追加类型** ⇒ 既有类型一字未动）。
 *       裁定 138 把本类型从 L9 `Post/Result.h` **下沉到 L8** ⇒ **L8 求解层可见**
 *       ⇒ 疲劳族的寿命评估（`XF/Solver/Fatigue.h` 的 `XfFatigue_Life`）得以消费
 *       循环历程 ⇒ ⇒ 载体与消费方**同层可及**。
 *
 *       **零分配、不持宿主指针**：全部数据装在本结构体的**定长数组**里，配计数
 *       字段 ⇒ 可整体 memcpy 进结果库（XCR）⇒ 无生命周期、无悬空指针。
 *
 *       **三条路径的承载口径**（字段逐字对齐 `14 篇`）：
 *       · `XF_CYCLE_TIMEHIST` = §2.1 的**离散时间历程**（rainflow 的输入）；
 *       · `XF_CYCLE_SPECTRUM` = §2.2 的**计数结果**：**1D 幅值谱 + 2D 幅-均值
 *         迟滞直方图**（二者必须同时给出）与 §2.3 的**残余段**；
 *       · `XF_CYCLE_PSD` = §10.1 的**频域 PSD** 与 §10.3 的**折算结果**。
 *
 *       **定长容量**（数组长度即上限；越界 ⇒ `XF_BAD_PARAM`，**不静默截断**）：
 *       时程采样点 256 · 幅值 bin 256（§2.2 默认 `n_bins = 200` ⇒ 必须放得下）·
 *       均值 bin 8 · PSD 频率点 128 · 折算条目 3（§10.3 裁定 2/4：三者对照）。
 *
 *       **失败语义用状态码、不用异常**（XF 内核纪律）：本类型是**纯数据载体**
 *       （L8 惯例：类型不带入口 ⇒ 类型本身不返码）⇒ 下列码是**生产者义务**——
 *       任何写入本类型的入口在数据违反不变量时**必须**返回对应状态码，且**不得**
 *       写出半成品对象：
 *       · `XF_BAD_PARAM`：`structSize` 不符；`kind` 越界；`itemCount` /
 *         `meanBinCount` / `foldCount` 越界；`binRatio <= 1`（对数分箱要求）；
 *         `halfCycleCount < 0`；
 *       · `XF_OVERFLOW`：任一数值非有限（NaN / ±Inf）；
 *       · `XF_INVALID_DATA`：1D 幅值谱与 2D 迟滞谱不自洽（见下"一致性不变量"）。
 *
 *       **一致性不变量（正本只要求"同时输出"；此处为**收紧**，裁定 137 定案）**：
 *       1D 与 2D **共用同一套幅值分箱**（`binLo` / `binRatio` / `itemCount`）⇒
 *       1D 第 i 个 bin 的循环数 **恒等于** 2D 第 i 个幅值列的合计 ⇒ 二者可互检
 *       （相对差 ≤ 1e-9；浮点求和序不同 ⇒ 用相对容差而非逐位相等）。
 *       ⚠ **互检总体必须写死，否则合法谱会被误判 `XF_INVALID_DATA`**（裁定 137
 *       指出此缺口）：互检**只覆盖计入 1D/2D 的同一批循环** ⇒ `Σ count[i]` 恒
 *       等于 `Σ hyst[m*256+i]`；**残余段不计入任一侧**（§2.3 单列 ⇒ 循环数由
 *       `residualCount` 单独承载）；**半循环计入对应幅值 bin**（§2.2 答问①要求
 *       标记 ⇒ 它是 `count[]` 内循环的**子集标记**而非独立总体 ⇒
 *       `halfCycleCount` 本身**不参与**互检）。
 *
 *       **未用槽位恒为 0**（生产者先清零整个对象）⇒ 整个对象逐位可复现 ⇒ 往返
 *       写读逐位相同。
 *
 *       **口径（裁定 137 已定案；正本未写处取「不追加字段即可自描述」者）**：
 *       ① 迟滞谱的**均值轴分箱口径** = **等宽线性**（`meanBinCount` 个等宽区间，
 *       边界 `meanLo` / `meanHi` ⇒ 三字段即完整描述 ⇒ 往返写读逐位可复现）；
 *       ② 1D 谱的**幅值轴即该对数分箱**（正本 §2.2 明文）⇒ bin i 的幅值 =
 *       `binLo × binRatio^i` ⇒ 不另存幅值数组（另存 = 第二真源）。
 * @see XfCycleSpectrumKind、XfCycleCountMethod
 */
typedef struct XfCycleSpectrum {
    int32_t  structSize;     ///< **首字段，必须 == sizeof(XfCycleSpectrum)**（属 ABI）
    int32_t  kind;           ///< 承载形态（XfCycleSpectrumKind 取值；**0 = 未声明**）
    int32_t  itemCount;      ///< 本型条目数（TIMEHIST=采样点数；SPECTRUM=幅值 bin 数；PSD=频率点数）
    int32_t  meanBinCount;   ///< 迟滞谱均值轴分箱数（`14 篇 §2.2` 均值配对；仅 SPECTRUM 有意义）
    int32_t  halfCycleCount; ///< 半循环数（`14 篇 §2.2` 必答①：**输出时必须标记**）
    int32_t  foldCount;      ///< PSD 折算条目数（≤ 3；`14 篇 §10.3` 裁定 2/4：三者对照）
    int32_t  foldMethod[3];  ///< 每条折算的方法（XfCycleCountMethod；`14 篇 §10.3` 裁定 1）
    int32_t  _pad0;          ///< 显式填充至 8 字节对齐
    double   binLo;          ///< 幅值分箱下界（对数分箱起点，SI Pa；`14 篇 §2.2`）
    double   binRatio;       ///< 相邻幅值 bin 的公比（对数分箱，>1；`14 篇 §2.2`）
    double   meanLo;         ///< 迟滞谱均值轴下界（SI Pa）
    double   meanHi;         ///< 迟滞谱均值轴上界（SI Pa）
    double   residualAmp;    ///< 残余段幅值（`14 篇 §2.3` residualHalfCycle）
    double   residualMean;   ///< 残余段均值（`14 篇 §2.3`）
    double   residualCount;  ///< 残余段循环数（`14 篇 §2.3`：默认 0.5；是否计入由用户决定）
    double   m0;             ///< PSD 零频矩（= RMS²；`14 篇 §10.3`）
    double   m1;             ///< PSD 一阶矩（`14 篇 §10.3`）
    double   freqLo;         ///< 窄带判据下界频率（Hz；`14 篇 §10.4`）
    double   freqHi;         ///< 窄带判据上界频率（Hz；`14 篇 §10.4`）
    double   foldSigmaEq[3]; ///< 每条折算的等效应力幅（SI Pa；`14 篇 §10.3`）
    double   foldNEq[3];     ///< 每条折算的等效循环数（`14 篇 §10.3`）
    double   foldDFactor[3]; ///< **已废止**（`14 篇 §10.5` / 裁定 141 ⑧：XF **不使用单一谱形因子 D** ⇒ 生产者**必须填 0**）
    double   time[256];      ///< 时程采样时刻（SI s；`14 篇 §2.1`）
    double   value[256];     ///< 时程采样值（SI Pa；`14 篇 §2.1`）
    double   count[256];     ///< 1D 幅值谱第 i 个 bin 的循环数（幅值 = binLo×binRatio^i；`14 篇 §2.2`）
    double   hyst[256 * 8];  ///< 2D 幅-均值迟滞直方图计数（行主序 · 步距 256：`hyst[m*256+i]`）
    double   freq[128];      ///< PSD 频率（Hz；`14 篇 §10.1`）
    double   psd[128];       ///< PSD 值（(SI)²/Hz；`14 篇 §10.1`）
} XfCycleSpectrum;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_FATIGUE_CYCLESPECTRUM_H */
