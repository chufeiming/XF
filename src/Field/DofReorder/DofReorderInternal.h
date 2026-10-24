/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Field/DofReorder/DofReorderInternal.h
 *  模块:   field（L4） / dofreorder（层内私有头 · 契约版本常量）
 *  职责:   承载 `DofReorder` 族的**契约版本常量**（双版本门用）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **双版本门 = `structSize`（ABI 首字段）+ `version`（契约版本）**：两个结构体
 *      各带这两个字段 ⇒ 消费它们的入口须同时查两个 ⇒ 杜绝「调用方以为内核懂新
 *      布局、内核其实不认」的错配（范式照 `Elem/ElemKernel/ElemKernelCore.cpp`）。
 *
 *      **为什么单独成头，而不是两个 .cpp 各写一份**：同族的 `DofReorder.cpp` 与
 *      `DofReorderRemap.cpp` 消费**同一个** `XfDofPerm` ⇒ 版本号必须同值 ⇒ 两份
 *      字面量就是**第二份真相**（改一处漏一处 ⇒ 族内两个入口对同一张表给出不同
 *      判定）⇒ 故集中于本头一处。
 *
 *      ⚠ **私有头**：落在 `src/Field/DofReorder/` 下，不进 `include/XF/` ⇒ 不进
 *      ABI 快照、不构成对其它层的任何承诺（范式同 `MeshInternal.h`）。
 *------------------------------------------------------------------------------
 *  依赖:   无（仅标准整型）
 *  导出:   kDofPermVersion、kDofSubsetVersion
 *  不变量: 同族所有消费入口读同一份版本号
 *  线程:   immutable（编译期常量）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（`S2-FIELD-DOFREORDER-A` 批次 2/2：抽出版本常量，
 *                        供 `DofReorder.cpp` 与 `DofReorderRemap.cpp` 共用）
 *============================================================================*/
#ifndef XF_FIELD_DOFREORDERINTERNAL_H
#define XF_FIELD_DOFREORDERINTERNAL_H

#include <cstdint>

/// `XfDofPerm` 的契约版本（与 `structSize` 构成双版本门）。
/// ⚠ 公共头未给出版本号常量 ⇒ 本层取 1（首个落地版本）；日后给该结构**加字段**
///   时必须递增此值（公共头 `version` 字段注释即此意）。
constexpr int32_t kDofPermVersion = 1;

/// `XfDofSubset` 的契约版本（与 `structSize` 构成双版本门）。
/// ⚠ 同上：公共头未给出版本号常量 ⇒ 取 1（首个落地版本）。
constexpr int32_t kDofSubsetVersion = 1;

#endif /* XF_FIELD_DOFREORDERINTERNAL_H */
