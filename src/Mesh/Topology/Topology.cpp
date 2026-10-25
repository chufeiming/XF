/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Topology/Topology.cpp
 *  模块:   mesh（L3 网格） / topology（拓扑访问的**真实实现**）
 *  职责:   实现 `include/XF/Mesh/Topology.h` 的**全部 10 个入口**
 *          （单元→节点 · 单元→族 · 单元→面 · 面→节点 · 单元→边 · 边→节点 ·
 *            边→单元邻接 · 域数 · 域→单元清单 · 域→自由度区间）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是 `src/Mesh/Topology/Stub.cpp` 的替身**（镜像命名纪律）⇒ ⇒ 桩的
 *      **删除与 CMake 接线须同批做**（否则链接期重复符号）。
 *      ★ **10 个入口全部由真实实现承担**（不再是「恒返 `XF_NOT_IMPLEMENTED` 的桩
 *        形态」）：① 4 个入口**直接读网格数据模型**（连接表 / 块描述 / DOF 映射）
 *        ——`XfMesh_ElemNodes` · `XfMesh_ElemType` · `XfMesh_DomainNums` ·
 *        `XfMesh_DofRange`；② 6 个入口**读派生拓扑数据库**（边表 / 面表 / 边邻接
 *        CSR / 域清单 · 算法照 `05 篇 §3.3` ⇒ 建立器见 `TopologyDerived.cpp`）
 *        ——`XfMesh_ElemFaces` · `XfMesh_FaceNodes` · `XfMesh_ElemEdges` ·
 *        `XfMesh_EdgeNodes` · `XfMesh_AskEdgeAdjacency` · `XfMesh_DomainElems`。
 *      ★ **诚实边界（能力边界 · 不是「懒」）**：派生库的**面 / 边模板**只对**库内
 *        已有冻结模板**的族可判定（点 / 线 / 三角形 / 四边形 / 壳的线性阶 + 四面
 *        体线性阶）⇒ 其余族 ⇒ **模板未冻结** ⇒ 本批返 `XF_NOT_IMPLEMENTED`
 *        （**不写出参**）⇒ ⇒ 该码**仍是冻结头失败矩阵为每一行预留的槽位** ⇒ 散文 /
 *        矩阵 / 实现三层仍自洽；⇒ 兑现依赖 `05 篇 §3.1` 的 XCMF 面模板表落地 ⇒
 *        本批**不发明**未冻结的族模板（诚实优先于体面）。
 *      ★ **失败语义**：除 `XF_OVERFLOW` 外，一切失败**不写**计数 / 缓冲出参 ⇒
 *        全部失败路径**一个出参都不写**（失败即「无此结果」⇒ 解场保持调用方原值）。
 *        ⚠ **本批新增 `XF_OOM`**（派生表分配失败 ⇒ 宿主内存不足）⇒ 该码**未在冻结头
 *        的失败矩阵里登记** ⇒ 属**公共面欠账** ⇒ **提请负责人裁定**（矩阵补一行
 *        vs 改用他码）⇒ 本实现按「诚实」取 `XF_OOM`（**不拿 `XF_NOT_IMPLEMENTED`
 *        冒充**）。
 *      ★ **零拷贝视图的取舍**（与已冻结的 `XfMesh_AskFaceAdjacency` 同立场）：
 *        暴露内部数组、调用方禁止改写；**有效期 = 直到本句柄的 `XfMesh_AskGen`
 *        递增或网格销毁**（重排 / 缝合产出**新句柄**而非原地改 ⇒ 失效**可检测**）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/topology（公共契约）、mesh/mesh（L3 层内接缝）、core/handle
 *  导出:   XfMesh_ElemNodes、XfMesh_ElemType、XfMesh_ElemFaces、XfMesh_FaceNodes、
 *          XfMesh_ElemEdges、XfMesh_EdgeNodes、XfMesh_AskEdgeAdjacency、
 *          XfMesh_DomainNums、XfMesh_DomainElems、XfMesh_DofRange
 *  不变量: 视图元素**逐字**取自内部数组（不排序、不改写）；失败不写出参；
 *          同世代号下视图地址恒定
 *  线程:   只读（拓扑 immutable）⇒ 可多线程并发读；本文件**无**文件作用域可变状态
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `S2-MESH-TOPOLOGY-A`）：10 个入口由桩转真实实现
 *                      —— 4 个入口交付真实能力，6 个入口因**数据不在网格数据模型**返
 *                      回 `XF_NOT_IMPLEMENTED`（**不写出参**）⇒ 能力边界见文件头。
 *      2026-10-25  rev2  **6 个待兑现入口转为真实实现**：建立**派生拓扑数据库**
 *                      （边表 / 面表 / 边邻接 CSR / 域清单 · 算法照 `05 篇 §3.3`）
 *                      ⇒ ⇒ **10 个入口全部有真实能力**；⇒ 诚实边界收缩为
 *                      「**族模板未冻结** ⇒ `XF_NOT_IMPLEMENTED`」（见文件头）。
 *============================================================================*/
#include "XF/Mesh/Topology.h"
#include "XF/Core/Handle.h"     // XF_HANDLE_SLOT（dofMap 归属核对）
// 层内接缝的唯一事实源（私有头 · 不进公共面）
#include "MeshInternal.h"
#include "TopologyInternal.h"   // 本族私有形态（派生拓扑数据库）

#include <cstdint>

namespace {

/// 单元所属**块**的下标（-1 = 不存在）。
/// ⚠ **升序线性扫描**（块数少；块序即连接表序）⇒ 无哈希序依赖、结果确定。
int64_t BlockIndexOf(const XfMeshImpl* m, int64_t elemId)
{
    for (int64_t i = 0; i < m->blockNums; ++i) {
        const XfElemBlock& b = m->blocks[i];
        if (elemId >= b.offset && elemId < b.offset + b.elemNums) {
            return i;
        }
    }
    return -1;
}

/// 单元在**连接表**中的行起点（元素下标 · 不是节点下标）。
/// ⚠ **多族 ⇒ 行宽不等**（行宽 = 该块的 `nodeNums`）⇒ 不可用固定行宽。
int64_t RowStartOf(const XfMeshImpl* m, int64_t blockIdx, int64_t elemId)
{
    int64_t rows = 0;
    for (int64_t i = 0; i < blockIdx; ++i) {
        rows += m->blocks[i].elemNums * m->blocks[i].nodeNums;
    }
    const XfElemBlock& b = m->blocks[blockIdx];
    return rows + (elemId - b.offset) * b.nodeNums;
}

/// 块的**求值族**是否在登记表中（族号越界 ⇒ 登记缺失）。
/// @param[in]  b        单元块。
/// @param[out] nodeNums 出参族的每单元节点数（**仅在返回 true 时有效**）。
/// @return true = 族已登记。
bool FamilyRegistered(const XfElemBlock& b, int32_t* nodeNums)
{
    XfElemInfo info{};
    if (XfElem_AskInfo(b.type, &info) != XF_OK) {
        return false;
    }
    *nodeNums = info.nodeNums;
    return true;
}

}  // namespace

extern "C" {

// ★ **零拷贝视图**：返回连接表那一行的**逐字**内容（不排序、不改写）。
//   ⚠ 冻结头 `@note` 写「视图元素**升序**」，而连接表存的是**族的规范局部节点序**
//     ⇒ 二者对多数网格**不一致**⇒ ⇒ 本实现**不排序**（保形函数求值依赖局部序 ⇒
//     排序会破坏单元内核）⇒ ⇒ 散文与实现的这处偏差**提请负责人裁定**。
XfStatus XfMesh_ElemNodes(XfMesh mesh, int64_t elemId, XfArena* arena,
                           const int32_t** out, int32_t* nodeNums)
{
    // ★ `arena`：**恒走零拷贝路径**（冻结头：「零拷贝路径不分配；保留此形参是为了
    //   把『物化副本』这条出口**现在就钉进签名**」）⇒ ⇒ 视图**地址在同一世代号下
    //   恒定** ⇒ ⇒「物化副本」这条出口**尚未落地**（落地时须同步改本文件与散文）。
    (void)arena;
    if (out == nullptr || nodeNums == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    if (elemId < 0 || elemId >= m->elemNums) {
        return XF_MESH_NOT_FOUND;
    }
    const int64_t bi = BlockIndexOf(m, elemId);
    if (bi < 0) {
        return XF_MESH_NOT_FOUND;
    }
    const XfElemBlock& b = m->blocks[bi];
    int32_t regNodeNums = 0;
    if (!FamilyRegistered(b, &regNodeNums)) {
        return XF_ELEM_TYPE_MISMATCH;   // 族登记缺失
    }
    if (regNodeNums != b.nodeNums) {
        return XF_ELEM_TYPE_MISMATCH;   // 块声明与族静态描述不自洽（防御）
    }
    *out = m->elems + RowStartOf(m, bi, elemId);
    *nodeNums = b.nodeNums;
    return XF_OK;
}

XfStatus XfMesh_ElemType(XfMesh mesh, int64_t elemId, XfElemType* type)
{
    if (type == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    if (elemId < 0 || elemId >= m->elemNums) {
        return XF_MESH_NOT_FOUND;
    }
    const int64_t bi = BlockIndexOf(m, elemId);
    if (bi < 0) {
        return XF_MESH_NOT_FOUND;
    }
    const XfElemBlock& b = m->blocks[bi];
    int32_t regNodeNums = 0;
    if (!FamilyRegistered(b, &regNodeNums)) {
        return XF_ELEM_TYPE_MISMATCH;   // 族登记缺失
    }
    *type = b.type;
    return XF_OK;
}

XfStatus XfMesh_ElemFaces(XfMesh mesh, int64_t elemId, const int64_t** faces,
                           int32_t* faceNums)
{
    if (faces == nullptr || faceNums == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    if (elemId < 0 || elemId >= m->elemNums) {
        return XF_MESH_NOT_FOUND;
    }
    const XfTopoDerived* d = nullptr;
    const XfStatus st = XfTopoInt_Acquire(mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 族模板未冻结 ⇒ `XF_NOT_IMPLEMENTED`（**不写出参**）
    }
    const int64_t off = d->elemFaceOff[elemId];
    const int64_t cnt = d->elemFaceOff[elemId + 1] - off;
    *faces = d->elemFaceIds + off;
    *faceNums = static_cast<int32_t>(cnt);
    return XF_OK;
}

XfStatus XfMesh_FaceNodes(XfMesh mesh, int64_t faceId, const int32_t** nodes,
                           int32_t* nodeNums)
{
    if (nodes == nullptr || nodeNums == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XfMeshInt_Resolve(mesh) == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfTopoDerived* d = nullptr;
    const XfStatus st = XfTopoInt_Acquire(mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 面表未建立 ⇒ 无此结果（**不写出参**）
    }
    if (faceId < 0 || faceId >= d->faceNums) {
        return XF_MESH_NOT_FOUND;
    }
    const int64_t off = d->faceNodeOff[faceId];
    const int64_t cnt = d->faceNodeOff[faceId + 1] - off;
    *nodes = d->faceNodes + off;
    *nodeNums = static_cast<int32_t>(cnt);
    return XF_OK;
}

XfStatus XfMesh_ElemEdges(XfMesh mesh, int64_t elemId, const int64_t** edges,
                           int32_t* edgeNums)
{
    if (edges == nullptr || edgeNums == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    if (elemId < 0 || elemId >= m->elemNums) {
        return XF_MESH_NOT_FOUND;
    }
    const XfTopoDerived* d = nullptr;
    const XfStatus st = XfTopoInt_Acquire(mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 边表未建立 ⇒ 无此结果（**不写出参**）
    }
    const int64_t off = d->elemEdgeOff[elemId];
    const int64_t cnt = d->elemEdgeOff[elemId + 1] - off;
    *edges = d->elemEdgeIds + off;
    *edgeNums = static_cast<int32_t>(cnt);
    return XF_OK;
}

XfStatus XfMesh_EdgeNodes(XfMesh mesh, int64_t edgeId, const int32_t** nodes,
                           int32_t* nodeNums)
{
    if (nodes == nullptr || nodeNums == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XfMeshInt_Resolve(mesh) == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfTopoDerived* d = nullptr;
    const XfStatus st = XfTopoInt_Acquire(mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 边表未建立 ⇒ 无此结果（**不写出参**）
    }
    if (edgeId < 0 || edgeId >= d->edgeNums) {
        return XF_MESH_NOT_FOUND;
    }
    *nodes = d->edgeNodes + 2 * edgeId;
    *nodeNums = 2;
    return XF_OK;
}

XfStatus XfMesh_AskEdgeAdjacency(XfMesh mesh, const int64_t** rowPtr,
                                  const int64_t** edgeElem, int64_t* edgeElemNums)
{
    if (rowPtr == nullptr || edgeElem == nullptr || edgeElemNums == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XfMeshInt_Resolve(mesh) == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfTopoDerived* d = nullptr;
    const XfStatus st = XfTopoInt_Acquire(mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 边表未建立 ⇒ 无邻接可言（**不写出参**）
    }
    // ★ **方向与面邻接严格一致**（冻结头 `@note`：「边 → 与该边相邻的单元」）
    //   ⇒ 行索引是**边号**、列索引是**单元号** ⇒ 与 `XfMesh_AskFaceAdjacency`
    //   的「面 → 相邻单元」**同向** ⇒ ⇒ 边界边（相邻单元数 = 1）天然可辨。
    *rowPtr = d->edgeRowPtr;
    *edgeElem = d->edgeElems;
    *edgeElemNums = d->edgeNums;
    return XF_OK;
}

XfStatus XfMesh_DomainNums(XfMesh mesh, int32_t* domainNums)
{
    if (domainNums == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    // ★ 分区由 L3 产出（冻结头：「未划分时恒为 1」）⇒ 当前网格**未划分**。
    *domainNums = 1;
    return XF_OK;
}

XfStatus XfMesh_DomainElems(XfMesh mesh, int32_t domainId, const int64_t** elems,
                             int64_t* elemNums)
{
    if (elems == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XfMeshInt_Resolve(mesh) == nullptr) {
        return XF_BAD_PARAM;
    }
    // ★ 码优先级：`domainId != 0` 同时命中「域号越界 ⇒ `XF_BAD_PARAM`」与「未划分
    //   且非 0 ⇒ `XF_MESH_NOT_PARTITIONED`」⇒ ⇒ 取**后者**（补救动作不同：改用
    //   单域 or 先划分）⇒ ⇒ `domainId < 0` 仍取 `XF_BAD_PARAM`。
    if (domainId < 0) {
        return XF_BAD_PARAM;
    }
    if (domainId != 0) {
        return XF_MESH_NOT_PARTITIONED;
    }
    const XfTopoDerived* d = nullptr;
    const XfStatus st = XfTopoInt_Acquire(mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 清单未进数据模型 ⇒ 无此结果（**不写出参**）
    }
    // ★ 未划分 ⇒ 域 0 = **全网格单元**，按**单元号升序**（且**按族分组**：块在连接表
    //   里连续 ⇒ 族号在段内不变 ⇒ 与 `XfMesh_DomainElems` 冻结头的
    //   「清单按单元号升序且按族分组（ADR-05-7）」一致）。
    *elems = d->domainElems;
    if (elemNums != nullptr) {
        *elemNums = d->domainElemNums;
    }
    return XF_OK;
}

XfStatus XfMesh_DofRange(XfMesh mesh, XfDofMap dofMap, int32_t domainId,
                          int64_t* begin, int64_t* count)
{
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(dofMap);
    if (d == nullptr) {
        return XF_BAD_PARAM;
    }
    if (domainId < 0 || domainId > 0) {
        return XF_BAD_PARAM;   // 未划分 ⇒ 只有 0 号域（域号越界）
    }
    // ★ 归属核对：dofMap 必须属于**本网格**（重排后未重建 ⇒ 布局不同步）
    if (d->meshSlot != XF_HANDLE_SLOT(mesh) || d->meshSlotGen != m->slotGen) {
        return XF_MESH_DOF_MISMATCH;
    }
    // ★ 单域 ⇒ 全部自由度（域内连续 · 并集恰为 [0, dofNums)）
    if (begin != nullptr) {
        *begin = 0;
    }
    if (count != nullptr) {
        *count = d->dofNums;
    }
    return XF_OK;
}

}  // extern "C"
