/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   FatigueCurve.h
 *  模块:   solver（L8 编排） / fatigue（疲劳材料曲线的归属）
 *  职责:   疲劳材料曲线（S-N 曲线）的**分析级登记与回读**：曲线数据随分析存
 *          活、随分析销毁释放；同名曲线在不同分析之间互不影响
 *          （`docs/DEFECTS/D-10-dense-rulings.md` 裁定 115 · 丙-3）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **曲线必须归分析所有，而不是归进程所有**：材料曲线是宿主的资产，但
 *      「归谁」必须在内核里有确定答案——否则同一进程里的两个分析会共用同名
 *      曲线，且曲线数据在进程结束前永不释放（无注销入口）。本头提供的分析
 *      级入口把这条归属写死：**曲线随分析存活、随分析销毁释放**。
 *
 *      **规范路径只有一条**：登记曲线走本头的分析级入口。`Fatigue.h` 的
 *      `XfFatigue_RegisterCurve` 登记的是**进程级**曲线——**无注销入口**、
 *      **不随分析释放**、**同名跨分析共用** ⇒ 它**不是规范路径**，仅保留符
 *      号以维持 ABI 兼容；**新代码不得**用它登记将要参与分析的曲线。
 *      ⚠ **后果（宿主必须看见）**：用旧入口登记的曲线**对族侧不可见**——
 *      族只查**分析级表**（本头登记的那份）⇒ 宿主若「登记成功却在族里查不
 *      到曲线」，原因是**登记错了入口**，这不是缺陷。
 *
 *      **装配顺序只有一种（分析级登记要先有分析）**：`XfAnalysis_Create` →
 *      曲线登记 → `XfAnalysis_AddStep` → `XfAnalysis_RunStep`。「在
 *      `XfAnalysis_Create` 之前登记」**不成立**——分析级登记必须先有分析
 *      句柄才能表达归属 ⇒ 裁定 113 的该句作废，以裁定 115 为准。
 *
 *      **本入口不持有任何进程级状态**：曲线表随分析分配、随分析释放（落
 *      **族私有状态槽**，裁定 78 的 D2/D6：分配点唯一，族只填槽、不分配不
 *      释放）⇒ 进程级注册表（旧入口）不参与本入口的读路径，两者互不串台。
 *
 *      **与族侧的边界**：`Fatigue.h` 的 `XfFatigue_Life` 与
 *      `XfFatigue_CriticalPlane` 的 `curveName` 形参指向**本分析内**登记的
 *      曲线 ⇒ 本头**不新增族入口、不改 `Fatigue.h`**。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/entity、core/mem、solver/analysis、solver/fatigue
 *  导出:   XfFatigueCurve_Register、XfFatigueCurve_Ask
 *  不变量: 同一分析内曲线名唯一（同名重复登记即失败，**绝不静默覆盖**）；
 *          不同分析的同名曲线互不影响；曲线数据由内核深拷贝（宿主可释放自
 *          己的副本）；回读是**借用只读视图**，随分析销毁失效
 *  线程:   曲线表 ctx-confined（随分析句柄存活，随它销毁而释放）；**内核不代为
 *          串行化** ⇒ 同一分析句柄的并发使用由调用方负责；不同分析之间可并行
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 115 · 丙-3）：新增携带归属的分析级
 *                      曲线**登记与回读**两个入口；旧 `XfFatigue_RegisterCurve`
 *                      保留但**冻结为非规范**（保留 ABI 兼容，不再表达规范语义）
 *                      ⇒ 新建**失败矩阵块**（`00 篇 §1.3`）
 *============================================================================*/
#ifndef XF_SOLVER_FATIGUECURVE_H
#define XF_SOLVER_FATIGUECURVE_H

#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"
#include "XF/Core/Mem.h"
#include "XF/Solver/Analysis.h"
#include "XF/Solver/Fatigue.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 登记材料疲劳曲线到**分析**（分析级登记 · 规范路径）。[STABLE]
 * @param[in] ana   分析句柄（曲线归它所有；随它销毁而释放）。
 * @param[in] name  曲线名（稳定 ASCII 串，恒非 NULL，不释放；进结果元数据）。
 * @param[in] curve 曲线数据（structSize 须等于 sizeof(XfFatigueCurve)；
 *                  **内核深拷贝**，不持有宿主指针）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；分析句柄已失效返回
 *         XF_STALE_HANDLE；曲线数据深拷贝时的内存不足返回 XF_OOM。
 * @note **同名即失败，不静默覆盖**：同一分析内重名返回 XF_BAD_PARAM；
 *       不同分析的同名曲线**互不影响**（各归各的表）。
 * @note **宿主可在返回后释放自己的副本**：曲线数据已被内核深拷贝（沿用
 *       `Fatigue.h` 的既有承诺），宿主缓冲不必活到分析结束。
 * @note **本入口无出参** ⇒ 失败时「保持出参原值」（`00 篇 §1.3`）在此为
 *       空真：失败不写任何出参。
 * @see XfFatigueCurve_Ask()
 * @see XfAnalysis_Create()
 * @see XfFatigue_Life()
 */
XfStatus XfFatigueCurve_Register(XfAnalysis* ana, const char* name,
                                  const XfFatigueCurve* curve);

/**
 * @brief 取本分析内登记的疲劳曲线（**借用只读视图**）。[STABLE]
 * @param[in]  ana   分析句柄（曲线归它所有；随它销毁而失效）。
 * @param[in]  name  曲线名（稳定 ASCII 串，恒非 NULL，不释放；进结果元数据）。
 * @param[out] curve 出参曲线（**借用只读视图**，调用方禁止改写）。
 * @return XF_OK；参数非法（分析句柄 / 名字 / 出参为空）返回 XF_BAD_PARAM；
 *         分析句柄已失效返回 XF_STALE_HANDLE；**本分析内没有该名字**返回
 *         XF_NOT_IMPLEMENTED（MILD，可换名字重试）且不写 curve。
 * @note **与 `Fatigue.h` 的 `XfFatigue_AskCurve` 同型**：那边是**借用只读视
 *       图**（不拷贝曲线数据），本入口同型 ⇒ 视图**不是值拷贝**，调用方改写
 *       视图即破坏内核数据。
 * @note **视图有效期 = 分析的生命周期**：曲线数据在分析自己的 Arena 里 ⇒ 分
 *       析销毁后视图立即失效；同名曲线**各分析各的**，视图不可跨分析使用。
 * @see XfFatigueCurve_Register()
 */
XfStatus XfFatigueCurve_Ask(XfAnalysis* ana, const char* name,
                            const XfFatigueCurve** curve);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 115 · 丙-3 · 新建块）
 *
 *   入口                  失败状态码                                              出参
 *   ----------------------- ------------------------------------------------------------ ------------
 *   XfFatigueCurve_Register XF_BAD_PARAM / XF_STALE_HANDLE / XF_OOM / XF_NOT_IMPLEMENTED 无出参
 *   XfFatigueCurve_Ask      XF_BAD_PARAM / XF_STALE_HANDLE / XF_NOT_IMPLEMENTED          保持原值
 *   ----------------------- ------------------------------------------------------------ ------------
 *
 *  共同纪律（对全表成立）：
 *   · **码列口径** = 本头各入口 `@return` 散文**明文承诺**的失败码，**并**补
 *     `XF_NOT_IMPLEMENTED` —— 两入口当前**尚未实现**（公共面先行批次）⇒ 桩换
 *     真实实现后若不列该码，头与实现就会失同步 ⇒ 每行**一律**列它
 *     （裁定 44 ⑥）。
 *   · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）；
 *     `XfFatigueCurve_Register` 行**无出参** ⇒ 该条在此为空真（失败不写任
 *     何出参）；`XfFatigueCurve_Ask` 行失败**不写** `curve` ⇒ 出参保持原值。
 *   · `XF_BAD_PARAM` = **参数本身非法**（空指针、`structSize` 不符、数据点数
 *     < 3、数据非升序、**同一分析内同名重复登记**）。
 *   · `XF_STALE_HANDLE` = 分析句柄**世代号不匹配**（分析已销毁 ⇒ 曲线随它
 *     释放 ⇒ 登记与回读必然失败）。
 *   · `XF_OOM` = 曲线数据深拷贝进分析 Arena 时的内存不足（**仅登记行**）。
 *   · `XF_NOT_IMPLEMENTED` = **两义共用一码**：① **本分析内查不到该名字**
 *     （`XfFatigueCurve_Ask` 行；语义与旧入口 `XfFatigue_AskCurve` 的「查不
 *     到」对齐，MILD 级，可换名字重试）；② **该能力尚未落地**（骨架期由生成
 *     桩承接，恒返该码）⇒ 调用方须用 `XfStatus_Severity` 决定是否可忽略。
 *   · 本表**不列 `XF_OK`**（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_FATIGUECURVE_H */
