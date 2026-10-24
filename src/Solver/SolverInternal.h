/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   SolverInternal.h
 *  模块:   solver（L8 编排） / internal（L8 层内核内接缝的唯一事实源）
 *  职责:   族私有状态表（`XfFamilyTable`）的**布局唯一事实源**：表结构、
 *          族槽、瞬态/谱族私有状态；**内核私有**，不进公共面
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是私有头（层内核内接缝），刻意不进公共面**：头落在 `src/Solver/`
 *      下，不入 `include/XF/`，故不参与 ABI 快照（`tools/abi.py` 只扫
 *      `include/XF/`），也不构成对 L3+ 的任何承诺（形态先例：
 *      `src/Linalg/LinalgInternal.h`）。
 *
 *      **它承载的是「族私有状态表」的布局**（D-10 裁定 78 的 D1/D3）：
 *      `XfSolverCtx::familyState` 是**内核私有族状态表的挂载点**（类型恒为
 *      `void*` ⇒ D7 公共面零变化），表的**具体类型只在本头出现**。
 *
 *      **表的归属（单表 · 表内按族分槽）**：一张表随**分析**存活（D2/D6：
 *      每分析一份 ⇒ 跨分析天然隔离）；表与族状态块都由**分析层**从**分析
 *      自己的 Arena** 分配 ⇒ 随分析销毁整体释放（**无泄漏、无跨分析
 *      串台**）；**族只填自己的槽，不分配、不释放**。
 *
 *      **槽是惰性创建的**（D4）：首次分派某族**之前**才创建该族的状态槽 ⇒
 *      未启用任何族时挂载点保持为空（`Solver/LayerCtx.h` 的公开承诺：
 *      「空壳上下文：只有故障槽是就绪的」）。
 * *      **复位口径（D5：两件事，别混）**：① **故障槽 = 步级** ⇒ 每步开始前
 *      由分析层复位；② **族私有状态 = 分析级** ⇒ **跨步累积、不随步清**
 *      （`XfEnergyBalance` 是**累计量** ⇒ 随步清会把能量账清零 ⇒ 物理错误）。
 *
 *      **诊断不进私有表**（D8）：`XfFaultCtx` 是**唯一的诊断事实源**；本表只放族内部工作面 ⇒ **不出现第二份诊断事实源**。
 *
 *      **写法**：使用者与本头**同层放置**（`src/Solver/`），以**裸文件名**
 *      include ⇒ 由 `xf_solver` 目标把 `src/Solver` 加进包含路径（先例：
 *      `xf_linalg` 的 `src/Linalg`）；lint L001 的「层内私有头」分支放行该
 *      形态（判据：引用者在 `src/` 下，且该 basename 在 `src/` 下确实存在）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status（XfStatus）、solver/layerctx（XfSolverCtx · 挂载点）、
 *          solver/{transient,spectral,heat,fatigue,coupledfault}（各族公共类型）
 *  导出:   XfFamilyId、XfFamilySlot、XfFamilyTable、XfTransientState、XfSpectralState、
 *          XfHeatState、XfFluidState、XfFatigueCurveEntry、XfFatigueState、XfCoupledFaultState、
 *          XfFamilyStateSize、XfSolver_AskFamilyState、XfSolver_AskCtxFamilyState
 *  不变量: 表的 structSize == sizeof(XfFamilyTable)；未创建的族槽 state 为空；
 *          族只写自己的槽；诊断不入本表；表随分析存活
 *  线程:   ctx-confined（表随分析存活；同一分析内不并发写）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 78：族私有状态表的内核私有头机制；
 *                        D1 单表 / D2 分析层分配 / D3 私有头 / D4 惰性创建 /
 *                        D5 复位口径 / D6 随分析 / D7 void* 挂载 / D8 诊断入
 *                        公共槽）
 *      2026-10-20  rev2  **追加谱分析族的槽**（3′ 子项② 的**第 2 族**：
 *                        `L8-FAM-SPECTRAL-VERDICT`）：① `XfFamilyId` 追加
 *                        `XF_FAMILY_SPECTRAL`（**追加，不改既有成员的值与
 *                        顺序** ⇒ 瞬态族的槽号不变 ⇒ 表布局只**增长**）；② 新增
 *                        `XfSpectralState`（**分析级**：跨步累积、不随步清 ——
 *                        裁定 78 的 D5②）；③ `XfFamilyStateSize` 增一条 case。
 *                        ⚠ **本头是内核私有头**（不进 `include/` ⇒ 不参与 ABI
 *                        快照）⇒ 公共面零变化。
 *      2026-10-20  rev3  **追加瞬态热族的槽**（3′ 子项② 的**第 3 族**：
 *                        `L8-FAM-HEAT-VERDICT` · D-10 裁定 96）：① `XfFamilyId`
 *                        追加 `XF_FAMILY_HEAT`（**追加，不改既有成员的值与
 *                        顺序** ⇒ 瞬态/谱族的槽号不变 ⇒ 表布局只**增长**；
 *                        `XF_FAMILY_COUNT` 随之 +1 ⇒ 表内槽数增长）；② 新增
 *                        `XfHeatState`（**分析级**：跨步累积、不随步清 ——
 *                        裁定 78 的 D5②）；③ `XfFamilyStateSize` 增一条 case。
 *                        ⚠ **本头是内核私有头** ⇒ 公共面零变化。
 *      2026-10-20  rev4  **追加流体族的槽**（3′ 子项② 的**第 4 族**：
 *                        `L8-FAM-FLUID-VERDICT` · D-10 裁定 108）：① `XfFamilyId`
 *                        追加 `XF_FAMILY_FLUID`（**追加，不改既有成员的值与
 *                        顺序** ⇒ 瞬态/谱/热三族的槽号不变 ⇒ 表布局只**增长**；
 *                        `XF_FAMILY_COUNT` 随之 +1 ⇒ 表内槽数增长）；② 新增
 *                        `XfFluidState`（**分析级**：跨步累积、不随步清 ——
 *                        裁定 78 的 D5②）；③ `XfFamilyStateSize` 增一条 case。
 *                        ⚠ **控制体的归属**（裁定 108 ②）已按「族私有工作面」
 *                        口径预留：控制体**归本族的槽**（**宿主不持有**；宿主
 *                        读统计走 `Fluid.h` 已有的 `XfFluid_AskResidual`）⇒
 *                        **不新增公共面**；⚠ **网格取值通道未开放** ⇒ 本批
 *                        **尚不**含控制体缓冲（诚实边界，见族头散文）。
 *                        ⚠ **本头是内核私有头** ⇒ 公共面零变化。
 *      2026-10-21  rev5  **追加疲劳族的槽与「族私有状态槽」接缝**
 *                        （D-10 裁定 115 丙-3 · `L8-FAM-FATIGUE-CURVE-IMPL`）：
 *                        ① `XfFamilyId` 追加 `XF_FAMILY_FATIGUE`（**追加，不改既有
 *                        成员的值与顺序** ⇒ 瞬态/谱/热/流四族的槽号不变 ⇒ 表布局
 *                        只**增长**）；`XF_FAMILY_COUNT` 随之 +1；② 新增
 *                        `XfFatigueState`（**分析级**：疲劳曲线的**分析级表**——
 *                        曲线随分析存活、随分析销毁释放；**定容**：条数与名字长度
 *                        有上限，超限明确失败）；③ 新增**层内核内接缝**
 *                        `XfSolver_AskFamilyState`（取本分析某族的私有状态槽；**分
 *                        配点唯一仍在分析层** ⇒ 族只填槽、不分配、不释放）——它同
 *                        时提供**世代号不匹配 ⇒ `XF_STALE_HANDLE`** 的判别。
 *                        ⚠ **本头是内核私有头** ⇒ 公共面零变化 ⇒ **ABI 快照零漂移**。
 *      2026-10-23  rev6  **追加疲劳族的「族内工作面」计数**（`L8-FAM-FATIGUE-VERDICT`
 *                        · D-10 裁定 78 的 D9/D10）：① `XfFatigueState` **末尾追加**
 *                        `lifeEvalTotal` / `notComputableTotal` / `lastLife`
 *                        （**追加在 `entries[]` 之后** ⇒ 既有字段偏移**逐字不动** ⇒
 *                        表布局只**增长**）；② ⚠ **只放族内工作面**（裁定 78 的 D8）：
 *                        **判定与故障仍只住在 ctx 的公共故障槽** ⇒ 本块**不出现第二份
 *                        诊断事实源**；③ 计数经**故障的 `tryNums` 字段**对宿主可见
 *                        （族内无增量尝试语义 ⇒ 该字段填**族内累计评估次数**）。
 *                        ⚠ **本头是内核私有头** ⇒ 公共面零变化 ⇒ **ABI 快照零漂移**。
 *============================================================================*/
#ifndef XF_SOLVER_SOLVERINTERNAL_H
#define XF_SOLVER_SOLVERINTERNAL_H

#include "XF/Core/Status.h"
#include "XF/Solver/fatigue/Fatigue.h"
#include "XF/Solver/physics/Heat.h"
#include "XF/Solver/coupled/CoupledFault.h"
#include "XF/Solver/core/LayerCtx.h"
#include "XF/Solver/physics/Spectral.h"
#include "XF/Solver/algo/Transient.h"

#include <cstdint>

/// 族标识（**表内按族分槽**；新增族在此追加 ⇒ 槽数随之增长）
typedef enum XfFamilyId {
    XF_FAMILY_TRANSIENT = 0,  ///< 瞬态族（`Solver/Transient.h`）
    XF_FAMILY_SPECTRAL  = 1,  ///< 谱分析族（`Solver/Spectral.h`）
    XF_FAMILY_HEAT      = 2,  ///< 瞬态热族（`Solver/Heat.h`）
    XF_FAMILY_FLUID     = 3,  ///< 流体族（`Solver/Fluid.h`）
    XF_FAMILY_FATIGUE   = 4,  ///< 疲劳族（`Solver/Fatigue.h` · **分析级曲线表的宿主**）
    XF_FAMILY_COUPLED   = 5,  ///< 耦合族（`Solver/CoupledFault.h` · **故障带出报告的宿主**）
    XF_FAMILY_COUNT      = 6  ///< 族总数（= 表内槽数）
} XfFamilyId;

/// 族私有状态槽（**未创建的族：`state` 为空** ⇒ 未启用）
typedef struct XfFamilySlot {
    void*   state;    ///< 该族的私有状态块（内核私有；**宿主不得解引用**）
    int32_t created;  ///< 1 = 该槽已创建
    int32_t _pad0;    ///< 显式填充至 8 字节对齐
} XfFamilySlot;

/// 瞬态族的私有状态（**分析级**：跨步累积，**不随步清** —— 裁定 78 的 D5②）
///
/// ⚠ **能量项的诚实边界**：本族当前**无场输入** ⇒ 外功 / 应变能 / 动能 /
///   阻尼功**没有诚实来源** ⇒ 恒 0（**不编造能量**）；账的**累计性**落在
///   `steps`（已完成增量数）与本结构的计数上 ⇒ 「累计量」这一性质可查。
typedef struct XfTransientState {
    double   time;        ///< 当前绝对时间（SI s）
    double   lastDt;      ///< 末次增量的子步长（SI s）
    double   lastMargin;  ///< 末次判据余量（相对量；无量纲；**负 = 低于步长下限**）
    int64_t  incTotal;    ///< 已完成增量数（累计）
    int64_t  subTotal;    ///< 累计子步数（时间轴细分后的子步总数）
    int64_t  tryTotal;    ///< 累计尝试次数（含失败）
    int64_t  failTotal;   ///< 累计失败次数
    int32_t  lastOutcome; ///< 末次判定（`XfStepOutcome` 取值）
    int32_t  _pad0;       ///< 显式填充至 8 字节对齐
    XfEnergyBalance energy; ///< 能量账（**累计量**：跨步累加）
} XfTransientState;

/// 谱分析族的私有状态（**分析级**：跨步累积，**不随步清** —— 裁定 78 的 D5②）
///
/// ⚠ **诚实边界**：本族当前**无矩阵取值通道** ⇒ 不求解特征值 ⇒ 本结构只放
///   **族内工作面**（末次报告、计划批数、累计计数），**不放诊断**（诊断在
///   ctx 的公共故障槽 —— 裁定 78 的 D8 ⇒ 不出现第二份诊断事实源）。
typedef struct XfSpectralState {
    XfSpectralReport report; ///< 末次报告（值拷贝；供 `XfSpectral_AskReport` 读回）
    int64_t  solveTotal;     ///< 累计求解次数（含失败）
    int64_t  batchTotal;     ///< 累计计划批数
    int64_t  tryTotal;       ///< 累计尝试次数（含失败）
    int32_t  lastOutcome;    ///< 末次判定（`XfStepOutcome` 取值）
    int32_t  lastBatchOrder; ///< 末次计划的批阶数
    int32_t  _pad0;          ///< 显式填充至 8 字节对齐
} XfSpectralState;

/// 瞬态热族的私有状态（**分析级**：跨步累积，**不随步清** —— 裁定 78 的 D5②）
///
/// ⚠ **诚实边界**：本族公共面**无网格/材料/场取值通道** ⇒ 不组装、不求解热传导
///   方程 ⇒ 本结构只放**族内工作面**（时间轴、末次步长与判据余量、辐射交换的
///   **标量代理**、累计计数），**不放诊断**（诊断在 ctx 的公共故障槽 —— 裁定 78
///   的 D8 ⇒ 不出现第二份诊断事实源）。
typedef struct XfHeatState {
    double   time;           ///< 当前绝对时间（SI s）
    double   lastDt;         ///< 末次步长（SI s）
    double   lastMargin;     ///< 末次判据余量（相对量；**负 = 低于步长下限**）
    double   lastCeq;        ///< 末次相变等效比热（J/(kg·K)；无相变 = 0）
    double   lastRadiation;  ///< 末次辐射交换量（W/m²；**标量代理**，非场结果）
    int64_t  stepTotal;      ///< 已完成步数（累计）
    int64_t  tryTotal;       ///< 累计尝试次数（含失败）
    int64_t  failTotal;      ///< 累计失败（模型病态）次数
    int32_t  lastOutcome;    ///< 末次判定（`XfStepOutcome` 取值）
    XfHeatScheme lastScheme; ///< 末次**实际使用**的积分格式（有相变 ⇒ 强制 BE）
    XfPhaseKind  lastPhase;  ///< 末次相变类型
    int32_t  _pad0;          ///< 显式填充至 8 字节对齐
} XfHeatState;

/// 流体族的私有状态（**分析级**：跨步累积，**不随步清** —— 裁定 78 的 D5②）
///
/// ⚠ **诚实边界**：本族公共面**无场/网格/矩阵取值通道** ⇒ 流体方程**不被
///   求解** ⇒ 本结构只放**族内工作面**（增量与迭代的记账、末次判定、末次
///   修正级数），**不放诊断**（诊断在 ctx 的公共故障槽 —— 裁定 78 的 D8 ⇒
///   不出现第二份诊断事实源）。
/// ⚠ **控制体的归属**（D-10 裁定 108 ②）：控制体是**族的内部工作面** ⇒ 归
///   **族私有状态**（**宿主不持有**；宿主读统计走 `Fluid.h` 已有的
///   `XfFluid_AskResidual` 读出口）⇒ **不新增公共面**；⚠ **网格取值通道未
///   开放** ⇒ 控制体几何**不可算** ⇒ 本批**尚不**含控制体缓冲（待网格通道
///   开放后按该归属追加 ⇒ 表布局仍只**增长**）。
typedef struct XfFluidState {
    int64_t  incTotal;        ///< 已完成增量数（累计）
    int64_t  iterTotal;       ///< 累计外迭代轮数
    int64_t  corrTotal;       ///< 累计源项修正级数
    int64_t  tryTotal;        ///< 累计尝试次数（含失败）
    int64_t  failTotal;       ///< 累计失败次数
    int32_t  lastOutcome;     ///< 末次判定（`XfStepOutcome` 取值）
    int32_t  lastOuterUsed;   ///< 末次外迭代轮数
    int32_t  _pad0;           ///< 显式填充至 8 字节对齐
} XfFluidState;

/// **疲劳曲线名**的容量（含 NUL；**定容**：族私有状态块是**一次分配**的定长块）
#define XF_FATIGUE_CURVE_NAME_CAP 64
/// **每分析可登记的曲线条数**上限（**定容**：同上 ⇒ 超限明确失败，不静默截断）
#define XF_FATIGUE_CURVE_CAP 32

/// 疲劳族私有状态里的一条曲线（**分析级**：随分析存活、随分析销毁释放 —— 裁定 115 丙-3）
///
/// ⚠ **深拷贝**：曲线名与曲线数据都由**内核**拷贝进本块 ⇒ 宿主可在登记返回后
///   释放自己的副本（沿用 `Fatigue.h` 的既有承诺）。
typedef struct XfFatigueCurveEntry {
    char           name[XF_FATIGUE_CURVE_NAME_CAP]; ///< 曲线名（深拷贝；NUL 结尾）
    XfFatigueCurve curve;                          ///< 曲线数据（深拷贝；不持宿主指针）
} XfFatigueCurveEntry;

/// 疲劳族的私有状态（**分析级**：跨步累积、**不随步清** —— 裁定 78 的 D5②）
///
/// ⚠ **诚实边界（定容）**：族私有状态块由**分析层**从**分析自己的 Arena** 一次
///   分配（裁定 78 的 D2/D6：分配点唯一、族只填槽不分配不释放）⇒ 块的大小是
///   **编译期常量** ⇒ 曲线**条数**与**名字长度**都有上限（超限 ⇒ 明确失败：
///   条数满 ⇒ `XF_OOM`；名字超长 ⇒ `XF_BAD_PARAM`）。
/// ⚠ 本块只放**族内工作面**（曲线表 + 评估记账），**不放诊断**（诊断在 ctx 的
///   公共故障槽 —— 裁定 78 的 D8 ⇒ 不出现第二份诊断事实源）。
typedef struct XfFatigueState {
    int32_t              count;                          ///< 已登记曲线数
    int32_t              _pad0;                          ///< 显式填充至 8 字节对齐
    XfFatigueCurveEntry  entries[XF_FATIGUE_CURVE_CAP];   ///< 曲线表（按下标升序扫描）
    // ↓ 追加（rev6 · `L8-FAM-FATIGUE-VERDICT`）：**族内工作面**（裁定 78 的 D8 ⇒
    //   **判定与故障不在这里**：它们只住在 ctx 的公共故障槽里 ⇒ 本块**不出现
    //   第二份诊断事实源**；下列字段是**族内统计/工作面**，不是诊断）。
    int64_t              lifeEvalTotal;      ///< 累计寿命评估次数（族内工作面：统计）
    int64_t              notComputableTotal; ///< 累计「算不出寿命」次数（族内工作面：统计）
    double               lastLife;            ///< 末次评估的寿命（循环数；不可算 = −1）
    int32_t              _pad1;               ///< 显式填充至 8 字节对齐
    int32_t              _pad2;               ///< 显式填充至 8 字节对齐（结构尾部）
} XfFatigueState;

/// 耦合族的私有状态（**分析级**：随分析存活、随分析销毁释放 —— 裁定 129 裁定②）
///
/// ⚠ **为什么必须住在族私有状态表里**（裁定 129 裁定② 的两条真缺陷）：
///   ① **不与族状态表争用挂载点**：`XfSolverCtx::familyState` 是**族状态表的挂载点**
///      （分析层挂表，四个族都从它读表）⇒ 本族**不得**自行占用 ⇒ 否则先到者把另
///      一方的槽冲掉（**整族不可用**）；
///   ② **不泄漏**：本块由**分析层从分析自己的 Arena 分配** ⇒ 随分析销毁整体释放
///      （自挂 `XfMem_Alloc` 块则永不释放 ⇒ 泄漏）。
typedef struct XfCoupledFaultState {
    int32_t             hasReport;   ///< 1 = 有最近一次回调报告（数值失败时带出）
    int32_t             _pad0;       ///< 显式填充至 8 字节对齐
    XfCoupledFaultReport report;     ///< 最近一次**数值失败**时转发的回调报告
} XfCoupledFaultState;

/// 族私有状态表（**单表**；表内按族分槽 —— 裁定 78 的 D1）
///
/// ⚠ **挂载点是 `void*`**（裁定 78 的 D7：改成具体类型 = 改已冻结头 ⇒
///   ADR-0016 + ABI 批次 ⇒ 不做）⇒ 宿主只承诺「为空或非空」，**不得解引用**。
typedef struct XfFamilyTable {
    int32_t      structSize;             ///< == sizeof(XfFamilyTable)
    int32_t      createdMask;            ///< bit i = 1 ⇒ 第 i 族已创建
    int32_t      _pad0;                  ///< 显式填充至 8 字节对齐
    XfFamilySlot slots[XF_FAMILY_COUNT]; ///< 族槽（未启用者为空）
} XfFamilyTable;

/// 某族私有状态块的字节数（**表布局的一部分** ⇒ 与本头同源）
/// @param fam 族标识。
/// @return 该族状态块的字节数；0 = 该族**无私有状态**（不需要槽）。
inline size_t XfFamilyStateSize(XfFamilyId fam)
{
    switch (fam) {
    case XF_FAMILY_TRANSIENT:
        return sizeof(XfTransientState);
    case XF_FAMILY_SPECTRAL:
        return sizeof(XfSpectralState);
    case XF_FAMILY_HEAT:
        return sizeof(XfHeatState);
    case XF_FAMILY_FLUID:
        return sizeof(XfFluidState);
    case XF_FAMILY_FATIGUE:
        return sizeof(XfFatigueState);
    case XF_FAMILY_COUPLED:
        return sizeof(XfCoupledFaultState);
    default:
        return 0u;
    }
}

#ifdef __cplusplus
extern "C" {
#endif

/// 取本分析某族的**私有状态槽**（**层内核内接缝**；内核私有，不进公共面）
///
/// ⚠ **为什么需要这条接缝**：族私有状态块的**分配点唯一**在**分析层**（裁定 78
///   的 D2/D6：分析层从**分析自己的 Arena** 分配 ⇒ 随分析销毁整体释放；**族只
///   填自己的槽，不分配、不释放**）⇒ 族侧**取不到**分析对象 ⇒ 需要这条**层内**
///   接缝把「句柄 → 分析私有数据」的通道打开（先例：`XfSolver_AskCtx` 声明在
///   `LayerCtx.h`、实现于 `src/Solver/Analysis/Analysis.cpp`）。
/// @param[in]  ana   分析句柄。
/// @param[in]  fam   族标识。
/// @param[in]  create 0 = **只查不建**（槽未创建 ⇒ 出参为空）；非 0 = **惰性创建**
///                     （分配点仍在分析层）。
/// @param[out] out   出参：该族私有状态块指针（该族**无私有状态**或未创建 ⇒ 空）。
/// @return XF_OK；参数非法（句柄形态非法 / 族标识越界）返回 XF_BAD_PARAM；
///         **句柄世代号不匹配（分析已销毁）返回 XF_STALE_HANDLE**；分配失败返回
///         XF_OOM。
/// @note **失败不写出参**（`00 篇 §1.3`）。
/// @see XfSolver_AskCtx()
/// **按 ctx 取族私有状态槽**（层内核内接缝）：`ctx` 必须是**某个存活分析**的内嵌
/// ctx（`&impl->ctx`）⇒ 由本层反查归属分析 ⇒ **分配点唯一仍在分析层**（族只填槽、
/// 不分配不释放）⇒ 族私有块随分析 Arena 释放（**无泄漏**）⇒ 且**不与族状态表争用**
/// 挂载点（表由本层挂在 `impl->ctx.familyState` 上 ⇒ 族不得自行占用该槽）。
/// @param[in]  ctx    层内上下文（必须是分析层内嵌 ctx）。
/// @param[in]  fam    族标识。
/// @param[in]  create 1 = 槽不存在则**创建**（分配点在本层）；0 = 只取不建。
/// @param[out] out    该族的私有状态块（未创建时为空）；**失败不写出参**。
/// @return XF_OK；参数非法 / 族标识越界 / **ctx 不是分析层内上下文**返回
///         XF_BAD_PARAM（**不是**覆盖别人的槽）；分配失败返回 XF_OOM。
XfStatus XfSolver_AskCtxFamilyState(XfSolverCtx* ctx, XfFamilyId fam, int32_t create,
                                    void** out);
XfStatus XfSolver_AskFamilyState(XfAnalysis* ana, XfFamilyId fam, int32_t create,
                                  void** out);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif  // XF_SOLVER_SOLVERINTERNAL_H
