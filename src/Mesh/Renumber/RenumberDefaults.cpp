/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Renumber/RenumberDefaults.cpp
 *  模块:   mesh（L3 网格） / renumber（编号重排选项默认值）
 *  职责:   `XfRenumber_Defaults` 的真实实现：填充 `XfRenumberOpts` 的逐项默认值
 *          （`XF_ORDER_AUTO` + 域连续化开启；`arena` **不填**）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **纯出参 · 与网格无关**：本入口只写 `opts`，不读网格、不读连接表、
 *      不按单元族分派 ⇒ 它是 Renumber 八入口里**当前公共面下唯一可实现**的
 *      入口（其余七个须读连接表 / 按族分派 —— 族参数窗口未开，见
 *      `docs/BACKLOG/queue.json` 的 `S2-MESH-RENUMBER` · 裁定 246）。
 *      **失败即「无此结果」**：`opts == nullptr` ⇒ 返回 `XF_BAD_PARAM`，
 *      **一个字节都不写**。
 *      **arena 不填**（冻结头 `Renumber.h:109-110`）：XF 无全局状态，没有
 *      「当前 Arena」⇒ 调用方必须自己填，且其寿命须长于输出网格与置换视图。
 *      ⚠ 由此产生的**调用顺序约束**：`arena` 是**出参**的一部分 ⇒ 调用方若先
 *        填了 arena 再调本函数，本函数会把它**清回 nullptr** ⇒ 调用方须在本
 *        函数**之后**填 arena（否则会拿到一个空 Arena 而非自己那个）。
 *      ⚠ **三个字段的默认值是契约缺口**（冻结头散文只钉了 `method` 与
 *        `domainContiguous`）⇒ `target` / `domainNums` / `bandLimit` 的取值
 *        与逐条依据见下方常量注释 ⇒ **不改公共头**，如实登记交负责人裁定。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/renumber（公共契约）
 *  导出:   XfRenumber_Defaults
 *  不变量: 成功时 `opts->structSize == sizeof(XfRenumberOpts)`；
 *          `opts->arena == nullptr`；其余五个选项字段恒等于下方常量；
 *          失败时出参保持原值（一个字节都不写）
 *  线程:   immutable（纯函数、零状态 ⇒ 可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（R1 批次：`XfRenumber_Defaults` 由桩转真实实现）
 *============================================================================*/
#include "XF/Mesh/Renumber.h"

#include <cstdint>

namespace {
// ── 冻结头散文**直接给出**的默认值（`Renumber.h:106`）────────────────────────
constexpr int32_t kMethodAuto = static_cast<int32_t>(XF_ORDER_AUTO);  ///< 头注：`XF_ORDER_AUTO`
constexpr int32_t kDomainContiguous = 1;   ///< 头注：域连续化开启（ADR-05-4）

// ── ★ 契约缺口三项（冻结头散文**未给**默认值 ⇒ 取最保守且自洽的取值）─────────
// ⚠ `target`：冻结头 `:118` 写「opts 为 NULL 视为 `XF_RENUM_NONE`，即只统计
//   不重排」⇒ 默认集 ≡「无选项」⇒ 不替调用方猜「重排什么」；且 `:122` 明写
//   `XF_RENUM_DOF` 在 `XfMesh_Renumber` 是 **XF_BAD_PARAM** ⇒ 默认不能取 DOF。
constexpr int32_t kTargetNone = static_cast<int32_t>(XF_RENUM_NONE);
// ⚠ `domainNums`：冻结头 `:83`「1 = 单域」；`:230-231` 的单域语义 ⇒ 取 1，
//   不臆造域划分（域数须由调用方按自己的分区给出）。
constexpr int32_t kDomainNumsSingle = 1;
// ⚠ `bandLimit`：冻结头 `:85`「0 = 不限，仅影响 RCM」⇒ 取 0（不限），
//   不臆造带宽上限（XF 亦不以带宽为目标）。
constexpr int32_t kBandLimitUnlimited = 0;
}  // namespace

extern "C" {

XfStatus XfRenumber_Defaults(XfRenumberOpts* opts)
{
    // 冻结头（`Renumber.h:108`）：opts 为 NULL ⇒ XF_BAD_PARAM 且**不写**出参。
    // ⚠ **本入口没有入参侧 structSize 门**：opts 是纯出参，调用方无需预填
    //   structSize（那属于把 opts 当入参的其余七个入口）。
    if (opts == nullptr) { return XF_BAD_PARAM; }

    // 先在局部量上填满，再整体写出 ⇒ 任何中途失败都不会留下「半写」的出参。
    XfRenumberOpts o = {};
    // ⚠ sizeof 返回 size_t ⇒ 必须显式转型，否则 -Wconversion 判红。
    o.structSize = static_cast<int32_t>(sizeof(XfRenumberOpts));
    o.arena = nullptr;                        // 头注：本函数**不填** arena（调用方自己填）
    o.method = kMethodAuto;                   // 头注：`XF_ORDER_AUTO`
    o.target = kTargetNone;                   // ★ 契约缺口（见上方常量注释）
    o.domainNums = kDomainNumsSingle;         // ★ 契约缺口（见上方常量注释）
    o.domainContiguous = kDomainContiguous;   // 头注：域连续化开启
    o.bandLimit = kBandLimitUnlimited;        // ★ 契约缺口（见上方常量注释）
    o._pad0 = 0;                              // 显式填充字段（对齐用；不承载语义）
    *opts = o;
    return XF_OK;
}

}  // extern "C"
