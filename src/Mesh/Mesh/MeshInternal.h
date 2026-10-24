/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   MeshInternal.h
 *  模块:   mesh（L3） / mesh（层内接缝 · 网格核心实现的内部私有头）
 *  职责:   L3 网格核心（`Mesh/Mesh.h` 七个入口）的**层内接缝**：内部形态、
 *          句柄表（槽位 + 世代号）、**场族临时约定常量块**（裁定 224 ④）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是私有头（层内接缝），刻意不进公共面**：落在 `src/Mesh/Mesh/`
 *      下，不入 `include/XF/` ⇒ 不进 ABI 快照、不构成对 L4+ 的任何承诺。
 *      使用者（`MeshCore.cpp` / `MeshDof.cpp`）与本头**同目录** ⇒ 以裸文件名
 *      include 即可（引号包含先搜本目录）；该形态由 lint L001 的「层内私有头」
 *      分支放行（判据：引用者在 `src/` 下**且**该 basename 在 `src/` 下确实
 *      存在）⇒ 拼错文件名仍判红。
 *
 *      **句柄表是本层唯一的进程级可变状态**：用**函数内 static**（Meyers 单例）
 *      承载而非文件作用域 static（C++11 起其初始化线程安全；且 lint L013 只禁
 *      **文件作用域**静态可变状态 · 范式照 `src/Linalg/Sparse/Csr.cpp`）。
 *
 *      ⚠ **两个句柄空间用「域号」互斥**：`XfMesh` 走域 1、`XfDofMap` 走域 2
 *      ⇒ 二者都是 `uint64_t` 句柄 ⇒ 互为对方的非法输入时**当场被拒**。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（`XfMesh` / `XfDofMap` / `XfMeshStat` / `XfArena`）、core/handle
 *  导出:   XfMeshImpl、XfDofMapImpl、XfMeshSlotTable、XfDofSlotTable、
 *          XfMeshInt_Resolve、XfDofMapInt_Resolve、XfMeshInt_InvalidateDofMaps、
 *          XfDofMapInt_AskLayout、XfDofMapInt_CreateDerived
 *  不变量: 槽位 0 永不分配；槽位复用时世代号 +1（8 位 · 255 回绕到 0）；
 *          `fieldSet` 临时约定**全层只此一处**；表内只存内部形态；
 *          **派生映射**（`permInv != nullptr`）**不参与** `XfMesh_DofMap` 的
 *          复用扫描（否则同 (网格, 场族) 的再次请求会拿回派生映射 ⇒ 编号
 *          静默错位）
 *  线程:   句柄表**非** thread-safe（写路径仅 Create / DofMap / Destroy，
 *          与 `Sparse.h` 的 ctx-confined 纪律同款）；读路径可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（S2-MESH-CORE-IMPL 拆批 · 裁定 224：七个入口
 *                      由桩转真实实现；场族临时约定集中于本头一处）
 *      2026-10-24  rev2  **新增 L4 → L3 的两个层内接缝**（队列项
 *                      `S2-FIELD-DOFREORDER-A` 批次 2/2）：`XfDofMapInt_AskLayout`
 *                      （读编号布局：节点内宽度 / 节点数 / 总数）与
 *                      `XfDofMapInt_CreateDerived`（造**派生**映射句柄）⇒ ⇒
 *                      **L4 的 `XfDofPerm_Remap` / `XfDofSubset_Remap` 才可能
 *                      产出「真正的 `XfDofMap`」**（句柄槽位表在 L3 私有 ⇒
 *                      L4 无法自铸句柄）。**私有结构 ⇒ ABI 中性**（不进公共面）
 *============================================================================*/
#ifndef XF_MESH_MESHINTERNAL_H
#define XF_MESH_MESHINTERNAL_H

#include "XF/Mesh/Mesh.h"    // 公共头：XfMesh / XfDofMap / XfMeshStat / XfArena
#include "XF/Core/Handle.h"  // 句柄位操作（XF_HANDLE_SLOT / XF_HANDLE_GEN / XF_MAKE_HANDLE）

#include <cstdint>

/// 场族临时约定 —— **全层唯一定义处**（裁定 224 ④）
/// ⚠ `XfFieldSet` 枚举**至今未冻结**（22 篇 A-104 未闭合）⇒ 本层**不发明**
///   「冻结语义」：只用下述临时约定；`XfMesh_DofMap` 对**其它任何** fieldSet
///   一律返回 `XF_NOT_IMPLEMENTED`（MILD · 可换场族重试 —— 公共头 `@return`
///   明写该行为）。
/// ⇒ 枚举冻结后**只改这一处常量块**（队列项 `PUBLIC-FIELDSET-ENUM`）。
constexpr int32_t kFieldSetStructural = 1;  ///< 结构场：3 DOF/节点（ADR 21 篇:611）
constexpr int32_t kFieldSetThermal   = 2;  ///< 温度场：1 DOF/节点

/// 每节点自由度个数（与上表配对 ⇒ **同块**迁移，只改这一处）
constexpr int32_t kDofPerNodeStructural = 3;
constexpr int32_t kDofPerNodeThermal   = 1;

/// 句柄域号（兼作**实体类型标签**：两个句柄空间互不误解析）
constexpr uint32_t kMeshDomain   = 1u;
constexpr uint32_t kDofMapDomain = 2u;

/// 每节点的坐标分量数（行主序 x0,y0,z0,… · 布局常量 ⇒ 与结构体同源）
constexpr int64_t kCoordPerNode = 3;

/// 槽位容量上限（照 `Csr.cpp` 的 `kSlotCap`）：固定容量 ⇒「句柄耗尽」是
/// 一条明确的 `XF_OOM`，而不是运行期未定义行为。
constexpr uint32_t kSlotCap = 4096;

/// 网格内部形态（**布局私有**：只经公共入口与本层接缝访问）
typedef struct XfMeshImpl {
    XfArena*       arena;     ///< 所属 Arena（坐标数组随之整体释放）
    double*        coords;    ///< 3*nodeNums 个 double（行主序 x0,y0,z0,…）
    const int32_t* elems;     ///< **借用**的连接表指针（本批不解引用 · 见 MeshCore.cpp 头注）
    int64_t        nodeNums;  ///< 节点数
    int64_t        elemNums;  ///< 单元数
    int32_t        nodeNumsPerElem;  ///< 0 = **未知**（冻结签名未给族参数）
    uint32_t       topoGen;   ///< 拓扑世代号（`XfMesh_AskGen` 回传 · 初建 1）
    uint32_t       slotGen;   ///< 句柄 ABA 世代号（槽位复用时 +1）
    uint8_t        live;      ///< 1 = 槽位占用
} XfMeshImpl;

/// DOF 映射内部形态（**布局私有**）
typedef struct XfDofMapImpl {
    int64_t  dofNums;      ///< 自由度总数（约束前）
    int64_t  nodeNums;     ///< 所属网格的节点数
    uint32_t meshSlot;     ///< 所属网格的槽位号
    uint32_t meshSlotGen;  ///< 所属网格的句柄世代号
    int32_t  fieldSet;     ///< 场族（取自上表常量块）
    uint32_t slotGen;      ///< 句柄 ABA 世代号
    uint8_t  live;         ///< 1 = 槽位占用
    int32_t  dofPerNode;   ///< 节点内自由度宽度（**显式存**，不靠 dofNums/nodeNums
                          ///<   反推：子集映射的总数与节点数不再成整数倍）
    const int64_t* permInv;///< **目标号 → 源号**（长度 = `dofNums`；NULL = 自然序）
                          ///<   —— 重排 / 子集映射的「谁占哪个号」记在这里；
                          ///<   指向**调用方 Arena**（寿命随 Arena）
} XfDofMapImpl;

/// 网格槽位表 / DOF 映射槽位表（**值数组**：本层零堆分配 ⇒ 无泄漏、无析构）
typedef struct XfMeshSlotTable {
    XfMeshImpl slot[kSlotCap];
} XfMeshSlotTable;

typedef struct XfDofSlotTable {
    XfDofMapImpl slot[kSlotCap];
} XfDofSlotTable;

#ifdef __cplusplus
extern "C" {
#endif

/// 句柄 → 网格内部对象；非法/悬空句柄返回 NULL（**唯一**解析点 · 定义于 MeshCore.cpp）
XfMeshImpl* XfMeshInt_Resolve(XfMesh h);

/// 句柄 → DOF 映射内部对象；非法/悬空句柄返回 NULL（**唯一**解析点 · 定义于 MeshDof.cpp）
XfDofMapImpl* XfDofMapInt_Resolve(XfDofMap h);

/// 层内接缝（**L4 → L3 · 查询**）：读出映射的编号布局。
///
/// ⚠ **L4 的 `XfDofMap_RemapAsk` 需要「节点内宽度」，而公共面没有读它的入口**
///   （`XfDofMap_Count` 只给总数；`Mesh.h` 头注明写了这个缺口）⇒ 本接缝是
///   **该缺口的层内落点**：公共面**零变化**，能力在层内补齐。
/// @param[in]  dofMap    DOF 映射句柄。
/// @param[out] dofPerNode 出参节点内自由度宽度（**必填**）。
/// @param[out] nodeNums   出参节点数（可空）。
/// @param[out] dofNums    出参自由度总数（可空）。
/// @return XF_OK；句柄非法或 `dofPerNode` 为 NULL 返回 XF_BAD_PARAM。
/// @note **失败时一个出参都不写**（失败即「无此结果」）。
XfStatus XfDofMapInt_AskLayout(XfDofMap dofMap, int32_t* dofPerNode,
                                int32_t* nodeNums, int64_t* dofNums);

/// 层内接缝（**L4 → L3 · 写入 · 派生映射的唯一写入点**）：造一个**派生**
/// DOF 映射句柄（重排 / 子集后的编号）。
///
/// ⚠ **为什么需要它**：DOF 映射句柄的槽位表在 **L3 私有** ⇒ L4 **无法自铸**
///   `XfDofMap` 句柄 ⇒ L4 的 `XfDofPerm_Remap` / `XfDofSubset_Remap` 若不借本
///   接缝，就**产不出「真正的 `XfDofMap`」**（裁定 3 的 B-10 闭合点落空）。
/// ⚠ **派生映射不参与 `XfMesh_DofMap` 的复用扫描**（见 `XfDofMapImpl.permInv`）
///   ⇒ 同 (网格, 场族) 再次请求拿到的仍是**自然序**映射。
/// @param[in]  arena      Arena 作用域（`permInv` 的副本在其上分配 ⇒ Arena 须
///                       活得比派生映射久）。
/// @param[in]  src        源映射（提供节点数 / 场族 / 网格归属）。
/// @param[in]  dofNums    派生映射的自由度总数（置换：与源同；子集：子集阶数）。
/// @param[in]  dofPerNode 节点内自由度宽度（**沿用源映射的宽度**）。
/// @param[in]  permInv    目标号 → 源号（长度 = `dofNums`；NULL = 与源同序）。
/// @param[out] out        出参派生映射句柄。
/// @return XF_OK；参数非法返回 XF_BAD_PARAM；Arena 不足返回 XF_OOM；
///         槽位耗尽返回 XF_OOM。
/// @note **失败时 `*out` 不被写**（失败即「无此结果」）。
XfStatus XfDofMapInt_CreateDerived(XfArena* arena, XfDofMap src, int64_t dofNums,
                                    int32_t dofPerNode, const int64_t* permInv,
                                    XfDofMap* out);

/// 使某网格派生的全部 DOF 映射失效（网格销毁时调用 · 定义于 MeshDof.cpp）
void XfMeshInt_InvalidateDofMaps(uint32_t meshSlot, uint32_t meshSlotGen);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif /* XF_MESH_MESHINTERNAL_H */
