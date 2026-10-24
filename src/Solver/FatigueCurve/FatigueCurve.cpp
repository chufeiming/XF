/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/FatigueCurve/FatigueCurve.cpp
 *  模块:   solver（L8 编排） / fatiguecurve（分析级曲线登记与回读）
 *  职责:   实现 FatigueCurve.h 的两个入口：疲劳材料曲线的**分析级登记**与
 *          **回读**（曲线随分析存活、随分析销毁释放；裁定 115 丙-3）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **归属写在代码里，不只在散文里**：曲线表住在**分析自己的 Arena**（经族
 *      私有状态槽，由**分析层**分配 ⇒ 随分析销毁整体释放）⇒ 本文件**不持有
 *      任何进程级注册表** ⇒ 旧入口 `XfFatigue_RegisterCurve` 的进程级表与本表
 *      **互不串台**（族只查分析级表 ⇒ 旧入口登记的曲线对族侧不可见）。
 *
 *      **族只填槽、不分配、不释放**（裁定 78 的 D2/D6）：本文件**不分配任何内存**
 *      ——曲线数据深拷贝进**分析层**分配的族私有状态块 ⇒ 分配点唯一。
 *
 *      **三条不可让步的语义**：① **同名即失败，绝不静默覆盖**（同一分析内重名
 *      ⇒ XF_BAD_PARAM）；② **深拷贝**（宿主可在登记返回后释放自己的副本）；③ 回读
 *      是**借用只读视图**（与旧入口 `XfFatigue_AskCurve` 同型 ⇒ 不拷贝曲线数据
 *      ⇒ 视图随分析销毁失效 ⇒ 调用方改写视图即破坏内核数据）。
 *
 *      **定容的诚实边界**：族私有状态块是**一次分配**的定长块 ⇒ 曲线**条数**与
 *      **名字长度**有上限（条数满 ⇒ XF_OOM；名字超长 ⇒ XF_BAD_PARAM）⇒ 明确失败，
 *      不静默截断、不越界写。
 *
 *      **确定性**：同名查找**按下标升序串行**扫描 ⇒ 同一 (分析, 名字) 两次回读
 *      命中同一条目 ⇒ 视图指向同一地址、内容逐位相同。
 *------------------------------------------------------------------------------
 *  依赖:   solver/fatiguecurve（include/XF/Solver/FatigueCurve.h）、
 *          solver/internal（src/Solver/SolverInternal.h · 族私有状态表的布局与
 *          「族私有状态槽」层内接缝）
 *  导出:   XfFatigueCurve_Register、XfFatigueCurve_Ask
 *  不变量: 同一分析内曲线名唯一（同名重复登记即失败，绝不静默覆盖）；不同分析的
 *          同名曲线互不影响；曲线数据由内核深拷贝；回读是借用只读视图
 *  线程:   ctx-confined（曲线表随分析句柄存活，随它销毁而释放）；内核不代为串行化
 *          ⇒ 同一分析句柄的并发使用由调用方负责
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 115 丙-3 · `L8-FAM-FATIGUE-CURVE-IMPL`）：
 *                      分析级登记 + 回读两个入口的真实实现（摘生成桩）
 *      2026-10-22  rev2  **深拷贝补上强度数据**（批 C-1 · 裁定 181）：曲线的
 *                      `tensileUlt` / `yieldUlt`（σ_UTS / σ_YS）随曲线一起
 *                      拷贝进内核 ⇒ 否则族侧拿到的曲线**静默**缺强度数据 ⇒
 *                      平均应力修正「不可算」而宿主查不出原因（**零 ABI**：
 *                      字段是既有字段，登记层只多拷两个 double）
 *============================================================================*/
#include "XF/Solver/fatigue/FatigueCurve.h"

#include "XF/Core/Handle.h"

// 族私有状态表的**布局唯一事实源**（内核私有头；裸文件名 include ⇒ 由 `xf_solver`
//   目标把 `src/Solver` 加进包含路径。先例：`src/Solver/Analysis/Analysis.cpp`）。
#include "SolverInternal.h"

#include <cstddef>
#include <cstring>

namespace {

/// 疲劳曲线数据的**合法性**校验（版本化尺寸 + 点数范围 + 应力幅升序）
///
/// ⚠ **升序口径**：`Fatigue.h` 的 `stress[]` 字段注明「与 logN 同索引，**升序**」
///   ⇒ 本实现按 **`stress[]` 严格升序**校验；`logN[]` **不校验**（头未要求它有序
///   ⇒ 不自造判据）。
/// ⚠ **NaN 一并被拒**：`!(a < b)` 对 NaN 恒真 ⇒ 含 NaN 的序列必然判红（不静默
///   放行非有限数据）。
bool CurveDataValid(const XfFatigueCurve* curve)
{
    if (curve->structSize != static_cast<int32_t>(sizeof(XfFatigueCurve))) {
        return false;        // 版本化结构体：尺寸必须逐字相符
    }
    const int32_t maxPoints =
        static_cast<int32_t>(sizeof(curve->logN) / sizeof(curve->logN[0]));
    if (curve->points < 3 || curve->points > maxPoints) {
        return false;        // 数据点数须 ∈ [3, 32]（数组容量）
    }
    for (int32_t i = 1; i < curve->points; ++i) {
        if (!(curve->stress[i - 1] < curve->stress[i])) {
            return false;    // 应力幅必须**严格升序**
        }
    }
    return true;
}

/// 在分析级曲线表里**按名查找**（**按下标升序串行** ⇒ 确定性）
/// @param state 分析级曲线表（族私有状态块；非空）。
/// @param name  曲线名。
/// @return 命中的条目下标；未命中返回 -1。
int32_t FindEntry(const XfFatigueState* state, const char* name)
{
    for (int32_t i = 0; i < state->count; ++i) {
        if (std::strcmp(state->entries[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

}  // namespace

extern "C" {

XfStatus XfFatigueCurve_Register(XfAnalysis* ana, const char* name,
                                  const XfFatigueCurve* curve)
{
    // ── ① 参数校验（**本入口无出参** ⇒ 失败不写任何出参）────────────────
    if (ana == nullptr || name == nullptr || curve == nullptr) {
        return XF_BAD_PARAM;              // 空指针 ⇒ 参数本身非法
    }
    if (!CurveDataValid(curve)) {
        return XF_BAD_PARAM;              // 尺寸不符 / 点数越界 / 应力幅非升序
    }
    const size_t nameLen = std::strlen(name);
    if (nameLen >= XF_FATIGUE_CURVE_NAME_CAP) {
        return XF_BAD_PARAM;              // 名字超长（定容表 ⇒ 不静默截断）
    }

    // ── ② 取本分析的族私有状态槽（**分配点唯一在分析层** ⇒ 随分析销毁释放）──
    //   XF_BAD_PARAM（句柄形态非法）/ XF_STALE_HANDLE（世代号不匹配 ⇒ 分析已
    //   销毁）/ XF_OOM（分析自己的 Arena 分配失败）——**原样外传**。
    void* state = nullptr;
    const XfStatus st = XfSolver_AskFamilyState(ana, XF_FAMILY_FATIGUE, 1, &state);
    if (st != XF_OK) {
        return st;
    }
    XfFatigueState* table = static_cast<XfFatigueState*>(state);
    if (table == nullptr) {
        return XF_NOT_IMPLEMENTED;        // 槽未建（该能力尚未落地）
    }

    // ── ③ 同名即失败，**绝不静默覆盖**（同一分析内重名 ⇒ XF_BAD_PARAM）────
    if (FindEntry(table, name) >= 0) {
        return XF_BAD_PARAM;
    }
    if (table->count >= XF_FATIGUE_CURVE_CAP) {
        return XF_OOM;                     // 曲线表容量耗尽（分析自己的曲线内存不足）
    }

    // ── ④ 深拷贝：内核不持宿主指针 ⇒ 宿主可在返回后释放自己的副本 ─────────
    //   **逐字段拷贝**（不是整结构体赋值）：只拷**有意义的**部分（前 `points`
    //   个点 + 三个标量）⇒ 宿主缓冲里的未初始化填充字节**不带进内核**（内核
    //   侧该部分恒为 0）。
    XfFatigueCurveEntry& entry = table->entries[table->count];
    std::memset(&entry, 0, sizeof(entry));
    std::memcpy(entry.name, name, nameLen + 1u);
    entry.curve.structSize = curve->structSize;
    entry.curve.points = curve->points;
    for (int32_t i = 0; i < curve->points; ++i) {
        entry.curve.logN[i] = curve->logN[i];
        entry.curve.stress[i] = curve->stress[i];
    }
    entry.curve.fatigueLimit = curve->fatigueLimit;
    entry.curve.eModulus = curve->eModulus;
    entry.curve.nuRatio = curve->nuRatio;
    // ⚠ **强度数据必须一起拷贝**（批 C-1）：`tensileUlt` / `yieldUlt` 是曲线的
    //   **一部分**（Goodman/Gerber 需要 σ_UTS · Soderberg 需要 σ_YS）⇒ 漏拷
    //   ⇒ 族侧拿到的曲线**静默**没有强度数据 ⇒ 平均应力修正会「不可算」而
    //   宿主**查不出原因**（登记层与求值层的口径必须一致）。
    entry.curve.tensileUlt = curve->tensileUlt;
    entry.curve.yieldUlt = curve->yieldUlt;
    table->count += 1;
    return XF_OK;
}

XfStatus XfFatigueCurve_Ask(XfAnalysis* ana, const char* name,
                             const XfFatigueCurve** curve)
{
    // ── ① 参数校验（失败**不写** curve ⇒ 出参保持原值）────────────────────
    if (ana == nullptr || name == nullptr || curve == nullptr) {
        return XF_BAD_PARAM;              // 空指针 ⇒ 参数本身非法
    }

    // ── ② 取本分析的族私有状态槽（**只查不建** ⇒ 回读不产生副作用）──────
    //   XF_BAD_PARAM（句柄形态非法）/ XF_STALE_HANDLE（世代号不匹配 ⇒ 分析已
    //   销毁 ⇒ 曲线随它释放 ⇒ 视图必然失效）。
    void* state = nullptr;
    const XfStatus st = XfSolver_AskFamilyState(ana, XF_FAMILY_FATIGUE, 0, &state);
    if (st != XF_OK) {
        return st;
    }
    const XfFatigueState* table = static_cast<const XfFatigueState*>(state);
    if (table == nullptr) {
        return XF_NOT_IMPLEMENTED;        // 本分析内没有登记过曲线 ⇒ 查不到该名字
    }

    // ── ③ 按名查找（**按下标升序串行** ⇒ 确定性）──────────────────────────
    const int32_t idx = FindEntry(table, name);
    if (idx < 0) {
        return XF_NOT_IMPLEMENTED;        // 查不到 ⇒ **不写** curve
    }

    // ── ④ 借出**只读视图**（不是值拷贝）：指向分析自己的 Arena ⇒ 随分析
    //    销毁失效；调用方改写视图即破坏内核数据（与旧入口同型）。
    *curve = &table->entries[idx].curve;
    return XF_OK;
}

}  // extern "C"
