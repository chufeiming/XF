/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Topology/TopologyInternal.h
 *  模块:   mesh（L3 网格） / topology（层内接缝 · 派生拓扑数据库）
 *  职责:   拓扑访问族的**层内私有形态**：派生拓扑数据库（边表 / 面表 / 边邻接 CSR /
 *          域清单）+ 两个层内接缝（面模板 · 取库）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是私有头（层内接缝），刻意不进公共面**：落在 `src/Mesh/Topology/`
 *      下，不入 `include/XF/` ⇒ 不进 ABI 快照、不构成对 L4+ 的任何承诺
 *      ⇒ ⇒ **公共面零变化**（ABI 快照逐字节不变）。
 *
 *      ★ **派生表为什么不进 `XfMeshImpl`**：`XfMeshImpl` 是 **L3 网格核心
 *      （`src/Mesh/Mesh/`）的私有形态** ⇒ 本族**无权**改它（写面不重叠的纪律）
 *      ⇒ ⇒ 派生表住在**本族自己的缓存**里，而**表体**分配在**网格的 Arena** 上
 *      （`05 篇 §2.4`「网格拓扑全部数组 ⇒ 与网格句柄同寿命」⇒ ⇒ 随 Arena 整体
 *      释放 ⇒ ⇒ **不泄漏**、**不悬空**）。
 *
 *      ★ **缓存条目的身份核对**（防悬空）：条目记下（句柄世代号 · 拓扑世代号 ·
 *      Arena 指针 · 连接表指针）⇒ 只有与当前网格**逐项相同**才复用 ⇒ ⇒ 网格销毁
 *      后槽位复用（世代号 +1）⇒ **条目自动失效** ⇒ ⇒ **绝不**解引用悬空指针
 *      （条目里的表指针**只在身份匹配时**才被解引用）。
 *      ⇒ 该身份比句柄本身（8 位世代号）**更强** ⇒ **不新增** ABA 风险类别。
 *
 *      ★ **本批只交付「无向面」**：面 = **节点集合 + 循环序**；**面法向（定向）**
 *      属 `05 篇 §4.4` 的定向传播 ⇒ 属**缝合批**（`S2-MESH-SEW`）⇒ 本批**不承诺**
 *      面的朝向 ⇒ 缝合批落地时须同步扩展本族。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（公共契约）、mesh/topology、core/mem
 *  导出:   XfTopoDerived、XfTopoInt_FaceTemplate、XfTopoInt_Acquire
 *  不变量: 派生表**只读**；边邻接**对称且无重复**；每单元的边号 / 面号**升序**；
 *          域 0 的单元清单**升序**且恰为 [0, elemNums)
 *  线程:   取库走**一把族内私有锁**（互斥）⇒ 并发调用**安全**；建成的派生表
 *          **不可变** ⇒ 建表完成后可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `S2-MESH-TOPOLOGY-A`）：派生拓扑数据库的
 *                      层内形态 + 面模板接缝 + 取库接缝。
 *============================================================================*/
#ifndef XF_MESH_TOPOLOGYINTERNAL_H
#define XF_MESH_TOPOLOGYINTERNAL_H

#include "XF/Mesh/Mesh.h"    // 公共头：XfMesh / XfElemFamily / XfArena
#include "XF/Core/Mem.h"     // Arena（派生表住在网格的 Arena 上）

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

/// 网格的**派生拓扑数据库**（**只读**；表体住在网格的 Arena 上）。
///
/// ★ **变宽数组用「偏移 + 连续段」表达**（SoA · 禁对象数组）：`elemEdgeIds` 的
///   第 e 单元段 = `[elemEdgeOff[e], elemEdgeOff[e+1])` ⇒ 单元 e 的边号个数可变
///   （多族网格各块边数不同）⇒ 固定行宽的写法在多族下**必错**。
typedef struct XfTopoDerived {
    // ── 归属（缓存身份核对用）──
    uint32_t ownerSlot;      ///< 所属网格的句柄槽位号
    uint32_t ownerSlotGen;   ///< 所属网格的句柄世代号
    uint32_t ownerTopoGen;   ///< 所属网格的拓扑世代号
    XfArena*  ownerArena;    ///< 所属网格的 Arena（表体住其上）
    int64_t   elemNums;      ///< 单元数

    // ── 边 ──
    int64_t        edgeNums;      ///< 全局边数
    const int32_t* edgeNodes;     ///< 2 × edgeNums（节点号对 · 小者在前）
    const int64_t* elemEdgeOff;   ///< elemNums + 1（每单元的边号段）
    const int64_t* elemEdgeIds;   ///< 变宽（每单元的**全局边号** · 升序）
    const int64_t* edgeRowPtr;    ///< edgeNums + 1（CSR 行指针 · 首项恒 0）
    const int64_t* edgeElems;     ///< CSR 列索引（**相邻单元号** · 升序）

    // ── 面 ──
    int64_t        faceNums;      ///< 全局面数
    const int32_t* faceNodes;     ///< 变宽（每面节点 · 模板循环序 · 起点取最小节点号）
    const int32_t* faceNodeOff;   ///< faceNums + 1（每面的节点段）
    const int64_t* elemFaceOff;   ///< elemNums + 1（每单元的面号段）
    const int64_t* elemFaceIds;   ///< 变宽（每单元的**全局面号** · 升序）

    // ── 域 ──
    const int64_t* domainElems;   ///< 域 0 的单元清单（升序）
    int64_t        domainElemNums;///< 域 0 的单元数
} XfTopoDerived;

/// 层内接缝（**同族内部**）：单元族的**面模板**（面内**局部节点序**）。
///
/// ★ 口径：只给**节点集合的循环序**（族模板）⇒ **不承诺面法向**（定向属缝合批）。
/// ★ **布局**：面 f 的局部节点序写在 `out` 的第「f × 每面节点数」项起（**紧凑排布**
///   ⇒ 步长 = 每面节点数 ⇒ 读取方与写入方**必须同用**该步长）。
/// @param[in]  fam      拓扑族。
/// @param[in]  nodeNums 每单元节点数。
/// @param[out] out      出参面表（长度 ≥ 24 个 int32：4 面 × 3 节点）。
/// @param[out] faceNodeNums 出参**每面节点数**（同一族内各面同数；无面时为 0）。
/// @return 面数（≥ 0）；**-1 = 该族的面模板未冻结** ⇒ 不可判定。
int32_t XfTopoInt_FaceTemplate(XfElemFamily fam, int32_t nodeNums, int32_t* out,
                               int32_t* faceNodeNums);

/// 层内接缝（**同族内部**）：取（必要时建立）网格的派生拓扑数据库。
///
/// ⚠ **失败即「无此结果」**：失败**不写** `*out`。
/// @param[in]  mesh 网格句柄。
/// @param[out] out  出参派生库（**只读**；有效期 = 网格句柄的世代号变化前）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM；**族模板未冻结**（该网格的族不在
///         可判定集内）返回 XF_NOT_IMPLEMENTED；派生表分配失败返回 XF_OOM。
XfStatus XfTopoInt_Acquire(XfMesh mesh, const XfTopoDerived** out);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif /* XF_MESH_TOPOLOGYINTERNAL_H */
