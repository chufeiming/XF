/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Quality/QualityDefaults.cpp
 *  模块:   mesh（L3 网格） / quality（质量阈值默认值）
 *  职责:   `XfQuality_Defaults` 的真实实现：填充 `XfQualityThresholds` 的
 *          逐项默认值（对应 `txt/XF/05_网格与离散化设计.md §8.2` 的 Q0–Q3 表）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **纯出参**：本入口只写 `th`，**不做任何入参侧门**（无 structSize 门、
 *      无族参数前置）⇒ 它是 Quality 六入口里唯一**与网格、与单元族无关**的
 *      入口（其余五入口都缺族前置，见 `Quality.h` 的其余声明）。
 *      **失败即「无此结果」**：`th == nullptr` ⇒ 返回 `XF_BAD_PARAM`，
 *      **一个字节都不写**。
 *      **默认值取自 §8.2 的分级表**（逐项对应，见下方常量注释）：
 *      Q0 `skew ≤ 0.5 / J_ratio ≥ 0.5 / warp ≤ 0.1 / aspect ≤ 3`；
 *      Q1 `skew ≤ 0.85 / J_ratio ≥ 0.2`；Q2 `skew ≤ 0.95 / J_ratio ≥ 0.02`；
 *      Q3 `skew > 0.95 或 J_ratio < 0.02 或 aspect > 100`。
 *      ⚠ **`detAbsFloor` / `radiusRatioMin` 在 §8.2 表里没有对应行**
 *      （§8.1⑤ 给了 SLIVER 判据与半径比定义，却未给这两档的数值阈值）
 *      ⇒ 此处取 `Quality.h` 头注默认值（1e-12 / 0.05）
 *      ⇒ **契约缺口已如实登记，待负责人裁定**（本文件不改公共头）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/quality（公共契约）
 *  导出:   XfQuality_Defaults
 *  不变量: 成功时 `th->structSize == sizeof(XfQualityThresholds)`；
 *          11 个阈值字段恒等于头注默认值；失败时出参保持原值
 *  线程:   immutable（纯函数、零状态 ⇒ 可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（Q1 批次：`XfQuality_Defaults` 由桩转真实实现）
 *============================================================================*/
#include "XF/Mesh/Quality.h"

#include <cstdint>

namespace {
// ── §8.2 分级表的逐项默认值（与 `Quality.h` 头注一一对应）──────────────────
constexpr double kSkewGood = 0.5;         ///< Q0 上限（§8.2 Q0 行：skew ≤ 0.5）
constexpr double kSkewAccept = 0.85;      ///< Q1 上限（§8.2 Q1 行：skew ≤ 0.85）
constexpr double kSkewPoor = 0.95;        ///< Q2 上限（§8.2 Q2 行：skew ≤ 0.95；Q3：skew > 0.95）
constexpr double kJacGood = 0.5;          ///< Q0 下限（§8.2 Q0 行：J_ratio ≥ 0.5）
constexpr double kJacAccept = 0.2;        ///< Q1 下限（§8.2 Q1 行：J_ratio ≥ 0.2）
constexpr double kJacPoor = 0.02;         ///< Q2 下限（§8.2 Q2 行：J_ratio ≥ 0.02；Q3：J_ratio < 0.02）
constexpr double kWarpLimit = 0.1;        ///< Q0 上限（§8.2 Q0 行：warp ≤ 0.1）
constexpr double kAspectGood = 3.0;       ///< Q0 上限（§8.2 Q0 行：aspect ≤ 3）
constexpr double kAspectAbort = 100.0;    ///< Q3 拒绝阈（§8.2 Q3 行：aspect > 100）
// ⚠ 以下两项在 §8.2 分级表里**没有对应行**（§8.1⑤ 有定义与 SLIVER 判据，
//   但未给数值阈值）⇒ 取头注默认值；契约缺口已登记待负责人裁定。
constexpr double kDetAbsFloor = 1e-12;    ///< |det J| 绝对量级下限（§8.1⑤ 的 SLIVER 判据）
constexpr double kRadiusRatioMin = 0.05;  ///< 半径比下限（§8.1⑤ 的半径比定义）
}  // namespace

extern "C" {

XfStatus XfQuality_Defaults(XfQualityThresholds* th)
{
    // 冻结头（`Quality.h:158-167`）：th 为 NULL ⇒ XF_BAD_PARAM 且**不写**出参。
    // ⚠ **本入口没有入参侧 structSize 门**：th 是纯出参，调用方无需预填
    //   structSize（那 5 个把 th 当入参的入口才需要门，见负责人裁定 246①）。
    if (th == nullptr) { return XF_BAD_PARAM; }

    // 先在局部量上填满，再整体写出 ⇒ 任何中途失败都不会留下「半写」的出参。
    XfQualityThresholds t = {};
    // ⚠ sizeof 返回 size_t ⇒ 必须显式转型，否则 -Wconversion 判红。
    t.structSize = static_cast<int32_t>(sizeof(XfQualityThresholds));
    t.skewGood = kSkewGood;
    t.skewAccept = kSkewAccept;
    t.skewPoor = kSkewPoor;
    t.jacGood = kJacGood;
    t.jacAccept = kJacAccept;
    t.jacPoor = kJacPoor;
    t.warpLimit = kWarpLimit;
    t.aspectGood = kAspectGood;
    t.aspectAbort = kAspectAbort;
    t.detAbsFloor = kDetAbsFloor;
    t.radiusRatioMin = kRadiusRatioMin;
    *th = t;
    return XF_OK;
}

}  // extern "C"
