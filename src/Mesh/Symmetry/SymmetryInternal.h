/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   SymmetryInternal.h
 *  模块:   mesh（L3） / symmetry（层内接缝 · 探测核心的内部私有头）
 *  职责:   L3 对称性（`Mesh/Symmetry.h` 四入口）的**层内接缝**：两个跨编译单元
 *          的内部函数声明（候选生成 / 几何自查）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是私有头（层内接缝），刻意不进公共面**：落在 `src/Mesh/Symmetry/`
 *      下，不入 `include/XF/` ⇒ 不进 ABI 快照、不构成对 L4+ 的任何承诺。
 *      **为什么接缝声明必须落头**：G9（`tools/ghostapi.py`）的 G901 / G905 判红
 *      「公共头之外的符号必须能在某个私有头里找到声明」⇒ 声明散落在实现文件里
 *      会被判成「反向幽灵 · 实现外泄」⇒ 本头即该签名的**唯一事实源**
 *      （范式同 `src/Mesh/Mesh/MeshInternal.h` 与 `src/Linalg/LinalgInternal.h`）。
 *      使用者（`SymmetryCore.cpp` / `SymmetryApi.cpp`）与本头**同目录** ⇒ 以裸
 *      文件名 include 即可（引号包含先搜本目录）；该形态由 lint L001 的「层内
 *      私有头」分支放行（判据：引用者在 `src/` 下**且**该 basename 在 `src/`
 *      下确实存在）⇒ 拼错文件名仍判红。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/symmetry（公共契约：类型与状态码）
 *  导出:   XfSymmInt_ProbeCandidates、XfSymmInt_GeometryCheck
 *  不变量: 两个接缝皆**不写公共出参**、失败即返回状态码；纯只读（拓扑 immutable）
 *  线程:   只读 ⇒ 可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（S2-MESH-SYMMETRY 批次 2：接缝声明单一事实源）
 *============================================================================*/
#ifndef XF_MESH_SYMMETRYINTERNAL_H
#define XF_MESH_SYMMETRYINTERNAL_H

#include "XF/Mesh/Symmetry.h"   // 公共契约：XfMesh / XfSymmCand / XfSymmBreak / XfStatus

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

/// 层内接缝：探测侧全流程（建候选 → 匹配统计 → 阈值筛选 → 定序 → 限流）
/// @param[in]  mesh     网格句柄
/// @param[in]  includeRot  1 = 枚举旋转候选；0 = 只枚举镜像
/// @param[in]  includeComp 1 = 枚举旋映候选；0 = 不枚举
/// @param[in]  tol      匹配点对的最大容许偏差 [m]
/// @param[in]  rateMin  匹配率下限
/// @param[in]  limit    最多返回的候选数
/// @param[out] out      候选缓冲（**调用方持有**；本函数不分配）
/// @param[in]  cap      `out` 的容量（元素个数）
/// @param[out] candNums 已选出的候选数
/// @return XF_OK；句柄非法 / 网格退化 / 内存不足时返回相应状态码且**不写出参**
XfStatus XfSymmInt_ProbeCandidates(XfMesh mesh, bool includeRot, bool includeComp, double tol,
                                   double rateMin, int64_t limit, XfSymmCand* out, int64_t cap,
                                   int64_t* candNums);

/// 层内接缝：几何侧自查（节点集关于候选变换的镜像关系）+ 破坏节点清单
/// @param[in]  mesh    网格句柄
/// @param[in]  cand    待自查的候选变换（来自探测签发记录）
/// @param[in]  tol     匹配容差 [m]
/// @param[in]  rateMin 匹配率下限（判定 `geometryPass` 的阈值）
/// @param[out] geometryPass 1 = 节点集镜像成立；0 = 不成立
/// @param[out] breaks  破坏节点清单缓冲（**调用方持有**；本函数不分配）
/// @param[in]  cap     `breaks` 的容量（元素个数）
/// @param[out] written 实际写入 `breaks` 的条数
/// @param[out] total   破坏节点总数（可能大于 `written`）
/// @return XF_OK；参数非法 / 网格退化 / 内存不足时返回相应状态码且**不写出参**
XfStatus XfSymmInt_GeometryCheck(XfMesh mesh, const XfSymmCand* cand, double tol, double rateMin,
                                 int32_t* geometryPass, XfSymmBreak* breaks, int64_t cap,
                                 int64_t* written, int64_t* total);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif /* XF_MESH_SYMMETRYINTERNAL_H */
