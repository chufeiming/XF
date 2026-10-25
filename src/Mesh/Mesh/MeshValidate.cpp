/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/MeshValidate.cpp
 *  模块:   mesh（L3） / mesh（网格创建的拓扑校验）
 *  职责:   `XfMesh_Create` 的**四项校验**：连接表长度不符 / 节点索引越界 /
 *          退化单元 / 非流形（队列项 `ELEM-BEAM-CONTRACT-BATCH` · 裁定 254 ③）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是「族参数 + 显式连接表长度」入签名后的兑现面**：此前冻结签名既无
 *      单元族参数、也无数组长度参数 ⇒ 族不可推断 ⇒ 连接表长度不可知 ⇒ 实现侧
 *      **既不读也不拷**它 ⇒ 四项校验**本批不可判定** ⇒ 公共头 `Mesh.h` 的
 *      `@return` 却**承诺**了它们 ⇒ 那是**契约缺口**（不是实现偷懒）。
 *      ⇒ 本文件把四项**逐条实现**，且**逐条有断言**（`tests/Unit/Mesh/TestMesh.cpp`）。
 *
 *      ★ **判据（逐条写明，可复核）**：
 *      ① **长度不符** ⇒ 各块声明的连接表长度之和 ≠ 调用方声明的 `elemsLen`
 *         ⇒ `XF_BAD_PARAM`；
 *      ② **索引越界** ⇒ 任一单元的任一节点索引 ∉ [0, nodeNums)
 *         ⇒ `XF_BAD_PARAM`；
 *      ③ **退化单元** ⇒ 单元节点集的**仿射维数** < 该族要求的最小仿射维数
 *         ⇒ `XF_MESH_DEGENERATE`；
 *      ④ **非流形** ⇒ 同族同组的**一条拓扑边被多于两个单元共享**
 *         ⇒ `XF_MESH_NON_MANIFOLD`（**仅对边模板可判定的族**成立；见
 *         `MeshFamily.cpp` 的「诚实边界」与公共头 `Mesh.h` 的同名 `@note`）。
 *
 *      ★ **确定性**：边计数用**排序 + 相邻比较**（无哈希序、无并行归约树）⇒
 *        同一输入多次调用**逐位相同**。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（公共契约）、core/mem（临时索引数组）
 *  导出:   XfMeshInt_ValidateBlocks
 *  不变量: 本文件**只读**调用方的坐标与连接表（不写、不改）；本入口**无出参**；
 *          临时数组用后即释放（无泄漏）
 *  线程:   reentrant（无可变全局状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `ELEM-BEAM-CONTRACT-BATCH` 准备批：
 *                        族参数与显式连接表长度入签名 ⇒ 四项校验兑现）
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"

// 层内接缝（内部形态 · 不进公共面）
#include "MeshInternal.h"

#include <algorithm>
#include <cstdint>

namespace {

/// 边键（**排序键 = 族 + 两端节点号** ⇒ 无哈希序依赖）
struct EdgeKey {
    int32_t fam;
    int32_t a;
    int32_t b;
};

/// 边键的字典序比较（族升序 → 节点号升序 ⇒ 归约按域号升序串行）
bool EdgeLess(const EdgeKey& x, const EdgeKey& y)
{
    if (x.fam != y.fam) {
        return x.fam < y.fam;
    }
    if (x.a != y.a) {
        return x.a < y.a;
    }
    return x.b < y.b;
}

/// 单块校验（族值 / 节点数 / 偏移 / 长度）⇒ 首个失败码
XfStatus CheckBlock(const XfElemBlock& blk, int64_t runningElems)
{
    XfElemFamily canonical = XF_FAMILY_POINT;
    if (!XfMeshInt_CanonicalFamily(blk.type, &canonical)) {
        return XF_BAD_PARAM;   // 族号越界
    }
    if (blk.elemNums < 1) {
        return XF_BAD_PARAM;   // 块内单元数必须 ≥ 1
    }
    if (blk.offset != runningElems) {
        return XF_BAD_PARAM;   // 块偏移必须等于前面各块单元数之和
    }
    if (blk.family != canonical) {
        return XF_BAD_PARAM;   // 声明的拓扑族与该族的规范拓扑族不符
    }
    if (XfMeshInt_FamilyAffineDim(blk.family) < 0) {
        return XF_BAD_PARAM;   // 族值越界
    }
    XfElemInfo info{};
    if (XfElem_AskInfo(blk.type, &info) != XF_OK) {
        return XF_BAD_PARAM;   // 族号越界（`XfElem_AskInfo` 的契约）
    }
    if (blk.nodeNums != info.nodeNums || blk.nodeNums < 1) {
        return XF_BAD_PARAM;   // 每单元节点数与该族的静态描述不符
    }
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfMeshInt_ValidateBlocks(int64_t nodeNums, const double* coords,
                                  int64_t blockNums, const XfElemBlock* blocks,
                                  int64_t elemsLen, const int32_t* elems)
{
    if (coords == nullptr || blocks == nullptr || elems == nullptr) {
        return XF_BAD_PARAM;
    }
    if (nodeNums < 1 || blockNums < 1 || elemsLen < 1) {
        return XF_BAD_PARAM;
    }

    // ── ① 逐块校验 + 连接表长度核对 ───────────────────────────────────────
    int64_t totalElems = 0;
    int64_t totalConn = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfStatus st = CheckBlock(blocks[b], totalElems);
        if (st != XF_OK) {
            return st;
        }
        totalElems += blocks[b].elemNums;
        totalConn += blocks[b].elemNums * static_cast<int64_t>(blocks[b].nodeNums);
    }
    if (totalConn != elemsLen) {
        return XF_BAD_PARAM;   // ★ ① 长度不符：各块声明之和 ≠ 调用方声明长度
    }

    // ── ② 索引越界 + ③ 退化（逐单元）─────────────────────────────────────
    int64_t connOffset = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = blocks[b];
        const int32_t nn = blk.nodeNums;
        const int32_t need = XfMeshInt_FamilyAffineDim(blk.family);
        for (int64_t e = 0; e < blk.elemNums; ++e) {
            const int32_t* conn = elems + connOffset;
            for (int32_t i = 0; i < nn; ++i) {
                const int32_t n = conn[i];
                if (n < 0 || static_cast<int64_t>(n) >= nodeNums) {
                    return XF_BAD_PARAM;   // ★ ② 索引越界
                }
            }
            const int32_t want = std::min(need, nn - 1);
            if (XfMeshInt_AffineDim(coords, conn, nn) < want) {
                return XF_MESH_DEGENERATE;   // ★ ③ 退化单元
            }
            connOffset += nn;
        }
    }

    // ── ④ 非流形（同族同组：一条拓扑边被多于两个单元共享）─────────────────
    const int64_t maxEdges = totalElems * 6;
    void* raw = nullptr;
    const XfStatus st = XfMem_Alloc(static_cast<size_t>(maxEdges) * sizeof(EdgeKey), &raw);
    if (st != XF_OK) {
        return st;   // XF_OOM：连临时索引都拿不到 ⇒ 直接失败
    }
    EdgeKey* edges = static_cast<EdgeKey*>(raw);
    int64_t edgeNums = 0;
    connOffset = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = blocks[b];
        int32_t templ[12] = { 0 };
        const int32_t edgeCnt = XfMeshInt_ElementEdges(blk.family, blk.nodeNums, templ);
        for (int64_t e = 0; e < blk.elemNums; ++e) {
            const int32_t* conn = elems + connOffset;
            for (int32_t k = 0; k < edgeCnt; ++k) {
                int32_t na = conn[templ[2 * k]];
                int32_t nb = conn[templ[2 * k + 1]];
                if (na > nb) {
                    const int32_t t = na;
                    na = nb;
                    nb = t;
                }
                edges[edgeNums].fam = static_cast<int32_t>(blk.family);
                edges[edgeNums].a = na;
                edges[edgeNums].b = nb;
                ++edgeNums;
            }
            connOffset += blk.nodeNums;
        }
    }
    std::sort(edges, edges + edgeNums, EdgeLess);
    int64_t i = 0;
    while (i < edgeNums) {
        int64_t j = i + 1;
        while (j < edgeNums && edges[j].fam == edges[i].fam
               && edges[j].a == edges[i].a && edges[j].b == edges[i].b) {
            ++j;
        }
        if (j - i > 2) {
            XfMem_Free(raw);
            return XF_MESH_NON_MANIFOLD;   // ★ ④ 非流形
        }
        i = j;
    }
    XfMem_Free(raw);
    return XF_OK;
}

}  // extern "C"
