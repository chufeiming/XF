/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Repair/RepairDefaults.cpp
 *  模块:   mesh（L3 网格） / repair（默认值入口）
 *  职责:   `XfRepair_Defaults` 的真实实现：按冻结契约填充修复选项默认值
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **合并容差的唯一来源是 `Math/Value.h` 的 `XfTolSet`**：本入口调
 *      `XfTol_Defaults` 取 `pos` 档写入 `weldTol`，**不写死任何数值**——
 *      写死即口径分叉（同一个容差在两处定义 ⇒ 改一处必漏另一处）。
 *
 *      **arena 不由本函数供给**：XF 不持有全局状态 ⇒ 没有「当前 Arena」可言
 *      ⇒ `opts->arena` 取默认值「无」（nullptr），调用方必须自己填，且该
 *      Arena 的寿命须长于输出网格（冻结头 @warning）。默认档的语义是
 *      「填满所有字段」，故此处写 nullptr 而非保留调用方的原值。
 *
 *      **失败即「无此结果」**：`opts == NULL` ⇒ `XF_BAD_PARAM` 且**不写**出参；
 *      容差集取不到 ⇒ 原样返回该状态码，出参保持调用方原值。
 *
 *      ⚠ **契约缺口（六步 vs 四个开关）**：冻结头 @note 说「六步流水线全部
 *      开启」，但 `XfRepairOpts` 只有 **4 个** run 开关（runWeld / runSew /
 *      runDegenerate / runRegions）⇒ 步骤④（ORIENT 面定向）与⑥（QUALITY
 *      质量重算）**没有开关**。
 *      ⇒ 本实现的解读：「全部开启」= **结构体里存在的 4 个开关全置 1**；
 *        ④⑥ 属「无开关步骤」，由 `XfMesh_Repair` 的实现阶段**无条件执行**。
 *      ⇒ 该缺口**已登记交负责人裁定**（**公共头未改**）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/repair（冻结公共契约）、math/value（容差唯一来源）
 *  导出:   XfRepair_Defaults
 *  不变量: 成功时 `structSize == sizeof(XfRepairOpts)`、`arena == nullptr`、
 *          `weldTol == XfTol_Defaults().pos`、四个 run 开关与 autoLowRisk
 *          均为 1、`maxLogNums == 0`；失败时出参一个字节都不写
 *  线程:   pure（无状态、无分配 ⇒ 可并发调用）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（R1 批次：`XfRepair_Defaults` 由桩转真实实现）
 *============================================================================*/
#include "XF/Mesh/Repair.h"
#include "XF/Math/Value.h"

#include <cstdint>

extern "C" {

/// 填充修复选项默认值（冻结头 `XF/Mesh/Repair.h` 的契约条目）
XfStatus XfRepair_Defaults(XfRepairOpts* opts)
{
    if (opts == nullptr) {
        return XF_BAD_PARAM;            // 冻结头：opts 为 NULL ⇒ 不写出参
    }
    XfTolSet tol = {};
    const XfStatus st = XfTol_Defaults(&tol);
    if (st != XF_OK) {
        return st;                      // 失败 ⇒ 不写出参（出参保持调用方原值）
    }
    XfRepairOpts o = {};
    o.structSize = static_cast<int32_t>(sizeof(XfRepairOpts));
    o.arena = nullptr;                 // 冻结头 @warning：本函数**不填** arena
    o.weldTol = tol.pos;               // 合并容差**唯一来源** = XfTolSet.pos
    o.runWeld = 1;                     // 步骤①重复节点合并
    o.runSew = 1;                      // 步骤②缝合
    o.runDegenerate = 1;               // 步骤③退化单元处置
    o.runRegions = 1;                  // 步骤⑤连通域标记
    o.autoLowRisk = 1;                 // 低风险动作自动执行
    o.maxLogNums = 0;                  // 0 = 内核默认 256
    *opts = o;                         // 整体写出 ⇒ arena 必为 nullptr
    return XF_OK;
}

}  // extern "C"
