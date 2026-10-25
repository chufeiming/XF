/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   XF.h
 *  模块:   xf（伞头） / version
 *  职责:   版本标识与基础契约聚合（`txt/XF/00_总纲与架构设计.md §5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **伞头只聚合，不引入实现**：包含本头即可拿到 L0 Core 契约，其余模块头
 *      由调用方按需包含（避免全量包含拖慢编译，也避免模块间隐式耦合）。
 *
 *      **版本三元组 + ABI 标签分开**：ABI 冻结粒度是 minor（`01 篇 §2 G5`），
 *      故 ABI 版本单独常量化，便于门禁与快照文件对账。
 *
 *      **骨架期约定**：尚未实现的 API 一律返回 XF_NOT_IMPLEMENTED（XF_SEV_MILD），
 *      绝不返回伪成功——否则并行开发期会出现"编译过、行为错"的假绿灯。
 *      （此纪律继承自 XK，并在 `24 篇 §4` 展开为"绝不返回部分正确结果"。）
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/diag、core/thread
 *  导出:   XF_VERSION_*、XF_ABI_VERSION、XfVersion_Ask、XfAbi_Version、XfBuild_Ask
 *  不变量: ABI 版本随 minor 递增；骨架期所有未实现 API 返回 XF_NOT_IMPLEMENTED
 *  线程:   immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1：Core 契约层冻结）
 *============================================================================*/
#ifndef XF_XF_H
#define XF_XF_H

/* ── 基础契约聚合（伞头只聚合公共头，不含实现） ── */
#include "XF/Core/Diag.h"    ///< 断言与诊断（XF_CHECK / XF_PROPAGATE）
#include "XF/Core/Handle.h"  ///< 实体句柄与位布局
#include "XF/Core/Mem.h"     ///< 分配器注入与 Arena
#include "XF/Core/Status.h"  ///< 状态码与严重级
#include "XF/Core/Thread.h"  ///< 平台抽象与确定性并行

/// 主版本号：允许不兼容变更（ABI 可破）
#define XF_VERSION_MAJOR 0
/// 次版本号：ABI 冻结粒度（`01 篇 §2 G5`：随 minor tag 入库快照）
/// **接口先行批次 B1 冻结**：本 minor 内**只增不改**公共头签名——任何需要改
///   签名的发现都记入 `txt/XF/22_接口先行与头文件冻结计划.md` 的批次台账，
///   不得就地改签名（改了就等于让并行开发中的调用方全体编译失败）。
/// ⚠ **0.2.0 是本仓第一个「有记录的破坏性变更」批次**（D-10 裁定 91 的「丙」
///   路径）：**整数句柄族**的创建型出参由 `T**` 归一为 `T*`（8 处 / 6 头）
///   ⇒ **旧调用方（`T* out = &ana; Create(&spec, &out);`）必须改**为
///   **声明句柄变量 + 传其地址**（`XfAnalysis ana; Create(&spec, &ana);`）
///   ⇒ 契约缺口 **G-1 关闭**。
///   ⚠ **本 minor 起恢复「只增不改」**：0.2.0 之后的签名变更仍须走
///   「提升 minor + 接口评审」；**不得**就地改签名。
/// ⚠ **0.3.0 是梁单元公共面批次**（队列项 `ELEM-BEAM-CONTRACT-BATCH`）：
///   ① `XfElemGeom` **末尾追加** `section`（**结构体变大** ⇒ 旧调用方须重编）；
///   ② `XfMesh_Create` **签名 6 参 → 8 参**（**新增形参 3**：块数 `blockNums` /
///      块数组 `blocks` / 显式连接表长度 `elemsLen`；**移除**原 `elemNums`
///      ⇒ 单元数改由 `blocks[i].elemNums` 给出 ⇒ **净增 2 参**）；
///   ③ 新增公共头 `XF/Elem/Beam.h`；④ `XF_ELEM_BEAM2 = 23`（只追加）。
///   ⇒ 「只增不改」的纪律在**结构体末尾追加**与**枚举末尾追加**两条上成立，
///   但**旧二进制 + 新库混用会静默越界** ⇒ 故**必须**提 minor + 公告 +
///   **全仓单次重编**（`docs/BREAKING-CHANGES.md`）。
#define XF_VERSION_MINOR 3
/// 修订号：仅缺陷修复与内部实现调整
#define XF_VERSION_PATCH 0

/// ABI 版本常量（高 16 位主版本 + 低 16 位次版本）
/// 用途：插件/归档在加载时与运行时库对账，避免版本错配静默出错
#define XF_ABI_VERSION ((XF_VERSION_MAJOR << 16) | XF_VERSION_MINOR)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 版本查询（三者均可空，忽略不关心的分量） [STABLE]
 * @param[out] major 主版本号（可空）。
 * @param[out] minor 次版本号（可空）。
 * @param[out] patch 修订号（可空）。
 */
void XfVersion_Ask(int* major, int* minor, int* patch);

/**
 * @brief 取 ABI 版本（高 16 位主 + 低 16 位次）。[STABLE]
 * @return ABI 版本常量（等于 `XF_ABI_VERSION`）。
 * @note 插件与归档在**加载时**用它与自身记录的对账，错配立即拒绝而非带病运行。
 */
int32_t XfAbi_Version(void);

/**
 * @brief 取构建标识文本（版本 + 构型 + 编译器）。[STABLE]
 * @return 静态字符串，恒非 NULL，调用方禁止释放。
 * @note 形如 `XF 0.1.0 [Dev GNU 13.2.0]`。构建可复现要求默认**不嵌入时间戳**，
 *       故本串不含构建时刻——需要时刻的宿主可另取自己的构建日志。
 *       同一源码在不同机器上构型不同会产生不同的串，这是刻意的：
 *       它让"结果文件属于哪次构建"可追溯。
 */
const char* XfBuild_Ask(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_XF_H */
