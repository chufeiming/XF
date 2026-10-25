/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Topology/TopologyDerived.cpp
 *  模块:   mesh（L3 网格） / topology（派生拓扑数据库的**建立器**）
 *  职责:   由连接表建立**派生拓扑数据库**（边表 / 面表 / 边邻接 CSR / 域清单）
 *          + 本族面模板 + 取库接缝（`XfTopoInt_Acquire`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **算法照 `05 篇 §3.3` 的「拓扑数据库运行时形态」**（建边表 → 建面表 →
 *        校验面计数 → 建单元→面反查）⇒ ⇒ 本文件是**正本的落地**，不是自创拓扑。
 *
 *      ★ **确定性纪律**（逐条对应 `05 篇 §4.2`）：① **不用哈希表**（桶序依赖内存
 *        地址与插入历史 ⇒ 破坏确定性）⇒ 边表 / 面表一律**排序 + 去重**；② 排序
 *        **单线程**、比较器只依赖数据本身；③ **无浮点累加**（本文件不碰浮点）；
 *        ④ 归约（CSR 计数）**按单元号升序串行** ⇒ 同一网格两次建立**逐位相同**。
 *
 *      ★ **边的规范化**（`05 篇 §3.3` ①）：(节点号小者, 节点号大者) ⇒ 同一根边
 *        在相邻单元里**键相同** ⇒ 去重后**一条边**。
 *      ★ **面的规范化**（`05 篇 §4.1`）：本批取**节点集合**（升序）为分组键 ⇒
 *        共享面**归为一组**；⚠ **面法向（定向）不在本批承诺内**（`05 篇 §4.4`
 *        的定向传播属**缝合批**）⇒ ⇒ 本批交付**无向面**。
 *
 *      ★ **表体住在网格的 Arena 上**（`05 篇 §2.4`「网格拓扑全部数组 ⇒ 与网格
 *        句柄同寿命」）⇒ ⇒ 随 Arena 整体释放 ⇒ **不泄漏**；**临时**排序区走
 *        `XfMem`（用后即释放）⇒ ⇒ 网格**常驻**数据仍只在 Arena 上。
 *      ★ **分配纪律**：一律「`void*` → `static_cast<T*>`」**逐数组单独分配**
 *        ⇒ ⇒ **不出现 `char*` 中转**（`char*` 对齐要求为 1，而 `int64_t*` 为 8
 *        ⇒ 从 `char*` 直转会被 `-Wcast-align` 判红 ⇒ 逐数组分配即**天然**避开）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/topology（公共契约）、mesh/mesh（L3 层内接缝）、core/mem、core/handle
 *  导出:   XfTopoInt_FaceTemplate、XfTopoInt_Acquire
 *  不变量: 边号 / 面号**全局唯一**且按规范化键**升序**；每单元的边号 / 面号
 *          **升序**；边邻接**对称且无重复**；域 0 的清单 = [0, elemNums) 升序
 *  线程:   取库互斥（族内私有锁）；建成的表**不可变** ⇒ 之后可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `S2-MESH-TOPOLOGY-A`）：按 `05 篇 §3.3`
 *                      建立派生拓扑数据库；面模板按可判定族给出（其余族返 -1）。
 *============================================================================*/
#include "XF/Mesh/Topology.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"
// 层内接缝的唯一事实源（私有头 · 不进公共面）
#include "MeshInternal.h"
#include "TopologyInternal.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace {

/// 每面节点数上限（`05 篇 §3.1`：n_F ≤ 8）
constexpr int32_t kMaxFaceNode = 8;
/// 每单元面数上限（`05 篇 §3.1`：1–6 面）
constexpr int32_t kMaxFacePerElem = 6;
/// 每单元边数上限（L3 边模板的容量：12 个 int32 = 6 条边）
constexpr int32_t kMaxEdgePerElem = 6;

/// 边对（**规范化**：小者在前 ⇒ 同一根边键相同）
struct EdgePair {
    int32_t lo;
    int32_t hi;
};

/// 面记录（**分组键** = 升序节点号；定向不在本批承诺内）
struct FaceRec {
    int64_t elem;                 ///< 所属单元号
    int32_t local;                ///< 单元内的面局部号
    int32_t blk;                  ///< 所属块号
    int32_t n;                    ///< 面内节点数
    int64_t faceId;               ///< 全局面号（分组后回填）
    int32_t key[kMaxFaceNode];    ///< 升序的全局节点号（分组键）
};

/// 边对比较（字典序 ⇒ 排序结果与内存布局无关）
bool EdgePairLess(const EdgePair& a, const EdgePair& b)
{
    if (a.lo != b.lo) {
        return a.lo < b.lo;
    }
    return a.hi < b.hi;
}

/// 面记录比较（先键后单元号 ⇒ 同键者**按单元号升序**相邻 ⇒ 分组后组内有序）
bool FaceRecLess(const FaceRec& a, const FaceRec& b)
{
    if (a.n != b.n) {
        return a.n < b.n;
    }
    for (int32_t i = 0; i < a.n; ++i) {
        if (a.key[i] != b.key[i]) {
            return a.key[i] < b.key[i];
        }
    }
    if (a.elem != b.elem) {
        return a.elem < b.elem;
    }
    return a.local < b.local;
}

/// 两个面记录的分组键是否相同
bool SameKey(const FaceRec& a, const FaceRec& b)
{
    if (a.n != b.n) {
        return false;
    }
    for (int32_t i = 0; i < a.n; ++i) {
        if (a.key[i] != b.key[i]) {
            return false;
        }
    }
    return true;
}

/// 临时数组（**作用域内自动释放**）：错误路径多 ⇒ 手工 `XfMem_Free` 易漏 ⇒ 兜住。
///
/// ★ 逐数组**单独分配** ⇒ 指针一律来自 `void*` 的 `static_cast` ⇒ 不经 `char*`
///   中转 ⇒ 不触发 `-Wcast-align`（见文件头「分配纪律」）。
template <typename T>
class TempArray {
public:
    TempArray() = default;
    ~TempArray() { Reset(); }
    TempArray(const TempArray&) = delete;
    TempArray& operator=(const TempArray&) = delete;

    XfStatus Alloc(int64_t count)
    {
        Reset();
        if (count <= 0) {
            return XF_OK;   // 零长表 ⇒ 无需分配（指针保持 NULL ⇒ 不被解引用）
        }
        void* raw = nullptr;
        const XfStatus st = XfMem_Alloc(static_cast<size_t>(count) * sizeof(T), &raw);
        if (st != XF_OK) {
            return st;
        }
        ptr_ = static_cast<T*>(raw);
        count_ = count;
        return XF_OK;
    }
    void Reset()
    {
        if (ptr_ != nullptr) {
            XfMem_Free(ptr_);
            ptr_ = nullptr;
            count_ = 0;
        }
    }
    T* Ptr() const { return ptr_; }

private:
    T*     ptr_ = nullptr;
    int64_t count_ = 0;
};

/// Arena 数组分配（**逐数组单独分配** ⇒ 指针来自 `void*` 的 `static_cast`）。
///
/// ★ **一律零初始化**（`XfArena_Calloc`）：表体若只被**部分**写入（如中途失败），
///   残留的垃圾值会让后续按计数写入越界 ⇒ ⇒ 零初始化把该类形态**根除**。
/// @param[in]  arena Arena。
/// @param[in]  count 元素个数（≤ 0 ⇒ 空指针，不分配）。
/// @param[out] out   出参数组指针。
/// @return XF_OK；Arena 容量不足返回 XF_OOM。
template <typename T>
XfStatus AllocArena(XfArena* arena, int64_t count, T** out)
{
    *out = nullptr;
    if (count <= 0) {
        return XF_OK;
    }
    void* raw = nullptr;
    const XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(count) * sizeof(T), &raw);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<T*>(raw);
    return XF_OK;
}

/// 缓存条目（**族内私有**）：记下派生表的归属 ⇒ 网格销毁 / 槽位复用后自动失效。
///
/// ⚠ 条目里的 `derived` 指针在网格销毁后**悬空**（表体在 Arena 上）⇒ ⇒ **只在
///   身份逐项匹配时才解引用** ⇒ ⇒ 绝不读悬空内存。
struct TopoCacheEntry {
    uint32_t       slotGen;    ///< 句柄世代号
    uint32_t       topoGen;    ///< 拓扑世代号
    XfArena*       arena;      ///< 网格的 Arena
    const int32_t* elems;      ///< 连接表指针（表体的同一性凭据）
    int64_t        elemNums;   ///< 单元数
    XfTopoDerived* derived;    ///< 派生库（悬空时不解引用）
};

/// 族内缓存（**函数内 static** ⇒ 初始化线程安全，且不触发 lint L013；
/// 范式照 `src/Mesh/Mesh/MeshCore.cpp` 的网格槽位表）
struct TopoCache {
    TopoCacheEntry slot[kSlotCap];   ///< 按句柄槽位号索引（槽位 0 不存在）
    std::mutex     mtx;              ///< 取 / 建的临界区（互斥）
};

TopoCache& Cache()
{
    static TopoCache cache;
    return cache;
}

/// 单元在连接表中的**行起点**（多族 ⇒ 行宽不等 ⇒ 不可用固定行宽）
int64_t ElemRowStart(const XfMeshImpl* m, int64_t blockIdx, int64_t elemId)
{
    int64_t rows = 0;
    for (int64_t i = 0; i < blockIdx; ++i) {
        rows += m->blocks[i].elemNums * m->blocks[i].nodeNums;
    }
    const XfElemBlock& blk = m->blocks[blockIdx];
    return rows + (elemId - blk.offset) * blk.nodeNums;
}

/// 建立派生拓扑数据库（**内部实现**；表体分配在 `m->arena` 上）。
///
/// @param[in]  m    网格内部形态。
/// @param[in]  mesh 网格句柄（仅取槽位号 ⇒ 写进派生库的归属字段）。
/// @param[out] out  出参派生库。
/// @return XF_OK；族模板不可判定返回 XF_NOT_IMPLEMENTED；分配失败返回 XF_OOM。
XfStatus BuildDerived(const XfMeshImpl* m, XfMesh mesh, XfTopoDerived** out)
{
    *out = nullptr;
    const int64_t elemNums = m->elemNums;
    const int64_t blockNums = m->blockNums;
    if (elemNums < 1 || blockNums < 1 || m->elems == nullptr || m->arena == nullptr) {
        return XF_BAD_PARAM;
    }

    // ── ① 每块的模板（可判定性）──
    TempArray<int32_t> tEdgeNums;
    TempArray<int32_t> tFaceNums;
    TempArray<int32_t> tFaceNodeNums;
    TempArray<int32_t> tEdgeTpl;
    TempArray<int32_t> tFaceTpl;
    XfStatus st = tEdgeNums.Alloc(blockNums);
    if (st == XF_OK) { st = tFaceNums.Alloc(blockNums); }
    if (st == XF_OK) { st = tFaceNodeNums.Alloc(blockNums); }
    if (st == XF_OK) { st = tEdgeTpl.Alloc(blockNums * kMaxEdgePerElem * 2); }
    if (st == XF_OK) { st = tFaceTpl.Alloc(blockNums * kMaxFacePerElem * kMaxFaceNode); }
    if (st != XF_OK) {
        return st;
    }
    int32_t* const blkEdgeNums = tEdgeNums.Ptr();
    int32_t* const blkFaceNums = tFaceNums.Ptr();
    int32_t* const blkFaceNodeNums = tFaceNodeNums.Ptr();
    int32_t* const blkEdgeTpl = tEdgeTpl.Ptr();
    int32_t* const blkFaceTpl = tFaceTpl.Ptr();

    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = m->blocks[b];
        int32_t* etpl = blkEdgeTpl + b * (kMaxEdgePerElem * 2);
        int32_t* ftpl = blkFaceTpl + b * (kMaxFacePerElem * kMaxFaceNode);
        // 边模板：点族 0 条边；其余走 L3 既有接缝（**返回 0 = 未冻结** ⇒ 不可判定）
        const int32_t en = (blk.family == XF_FAMILY_POINT)
                               ? 0
                               : XfMeshInt_ElementEdges(blk.family, blk.nodeNums, etpl);
        // 面模板：本族接缝（**-1 = 未冻结** ⇒ 不可判定）
        int32_t fnn = 0;
        const int32_t fn = XfTopoInt_FaceTemplate(blk.family, blk.nodeNums, ftpl, &fnn);
        if ((en <= 0 && blk.family != XF_FAMILY_POINT) || fn < 0) {
            return XF_NOT_IMPLEMENTED;   // ★ 该网格含**模板未冻结**的族 ⇒ 无此结果
        }
        blkEdgeNums[b] = en;
        blkFaceNums[b] = fn;
        blkFaceNodeNums[b] = fnn;   // ★ **每面节点数**（≠ 每单元面数！）
    }

    // ── ② 每单元的段长（边段 / 面段）──
    int64_t totalEdges = 0;
    int64_t totalFaces = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        totalEdges += m->blocks[b].elemNums * blkEdgeNums[b];
        totalFaces += m->blocks[b].elemNums * blkFaceNums[b];
    }

    // ── ③ 收集边对（规范化）──
    TempArray<EdgePair> tPairs;
    TempArray<EdgePair> tSorted;
    st = tPairs.Alloc(totalEdges);
    if (st == XF_OK) { st = tSorted.Alloc(totalEdges); }
    if (st != XF_OK) {
        return st;
    }
    EdgePair* const pairs = tPairs.Ptr();
    EdgePair* const sorted = tSorted.Ptr();
    int64_t pi = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = m->blocks[b];
        const int32_t* etpl = blkEdgeTpl + b * (kMaxEdgePerElem * 2);
        for (int64_t k = 0; k < blk.elemNums; ++k) {
            const int64_t row = ElemRowStart(m, b, blk.offset + k);
            for (int32_t j = 0; j < blkEdgeNums[b]; ++j) {
                const int32_t na = m->elems[row + etpl[2 * j]];
                const int32_t nb = m->elems[row + etpl[2 * j + 1]];
                pairs[pi].lo = (na < nb) ? na : nb;
                pairs[pi].hi = (na < nb) ? nb : na;
                ++pi;
            }
        }
    }
    if (totalEdges > 0) {
        std::memcpy(sorted, pairs, static_cast<size_t>(totalEdges) * sizeof(EdgePair));
        std::sort(sorted, sorted + totalEdges, EdgePairLess);
    }
    int64_t edgeNums = 0;
    for (int64_t i = 0; i < totalEdges; ++i) {
        if (edgeNums == 0 || sorted[i].lo != sorted[edgeNums - 1].lo
            || sorted[i].hi != sorted[edgeNums - 1].hi) {
            sorted[edgeNums] = sorted[i];
            ++edgeNums;
        }
    }

    // ── ④ 收集面记录（分组键 = 升序节点号）──
    TempArray<FaceRec> tFaces;
    st = tFaces.Alloc(totalFaces);
    if (st != XF_OK) {
        return st;
    }
    FaceRec* const recs = tFaces.Ptr();
    int64_t ri = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = m->blocks[b];
        const int32_t* ftpl = blkFaceTpl + b * (kMaxFacePerElem * kMaxFaceNode);
        for (int64_t k = 0; k < blk.elemNums; ++k) {
            const int64_t row = ElemRowStart(m, b, blk.offset + k);
            for (int32_t f = 0; f < blkFaceNums[b]; ++f) {
                FaceRec& rec = recs[ri];
                rec.elem = blk.offset + k;
                rec.local = f;
                rec.blk = static_cast<int32_t>(b);
                rec.n = blkFaceNodeNums[b];   // ★ **每面节点数**（四面体 = 3）
                rec.faceId = -1;
                for (int32_t i = 0; i < rec.n; ++i) {
                    // ★ **步长 = 每面节点数**（紧凑排布）⇒ 与模板写入方**逐字一致**
                    rec.key[i] = m->elems[row + ftpl[f * blkFaceNodeNums[b] + i]];
                }
                std::sort(rec.key, rec.key + rec.n);
                ++ri;
            }
        }
    }
    if (totalFaces > 0) {
        std::sort(recs, recs + totalFaces, FaceRecLess);
    }

    // ── ⑤ 分组（键完全相同者为一组 ⇒ 组号 = 全局面号）──
    TempArray<int64_t> tGroups;
    st = tGroups.Alloc(totalFaces);
    if (st != XF_OK) {
        return st;
    }
    int64_t* const grpStart = tGroups.Ptr();
    int64_t faceNums = 0;
    int64_t totalFaceNodes = 0;
    for (int64_t i = 0; i < totalFaces;) {
        int64_t j = i + 1;
        while (j < totalFaces && SameKey(recs[i], recs[j])) {
            ++j;
        }
        for (int64_t t = i; t < j; ++t) {
            recs[t].faceId = faceNums;
        }
        grpStart[faceNums] = i;
        totalFaceNodes += recs[i].n;
        ++faceNums;
        i = j;
    }

    // ── ⑥ 常驻表：逐数组 Arena 分配（单一失败路径：XF_OOM ⇒ 无此结果）──
    XfTopoDerived* d = nullptr;
    int64_t* elemEdgeOff = nullptr;
    int64_t* elemEdgeIds = nullptr;
    int64_t* edgeRowPtr = nullptr;
    int64_t* edgeElems = nullptr;
    int64_t* elemFaceOff = nullptr;
    int64_t* elemFaceIds = nullptr;
    int64_t* domainElems = nullptr;
    int32_t* edgeNodes = nullptr;
    int32_t* faceNodeOff = nullptr;
    int32_t* faceNodes = nullptr;
    st = AllocArena(m->arena, 1, &d);
    if (st == XF_OK) { st = AllocArena(m->arena, elemNums + 1, &elemEdgeOff); }
    if (st == XF_OK) { st = AllocArena(m->arena, totalEdges, &elemEdgeIds); }
    if (st == XF_OK) { st = AllocArena(m->arena, edgeNums + 1, &edgeRowPtr); }
    if (st == XF_OK) { st = AllocArena(m->arena, totalEdges, &edgeElems); }
    if (st == XF_OK) { st = AllocArena(m->arena, elemNums + 1, &elemFaceOff); }
    if (st == XF_OK) { st = AllocArena(m->arena, totalFaces, &elemFaceIds); }
    if (st == XF_OK) { st = AllocArena(m->arena, elemNums, &domainElems); }
    if (st == XF_OK) { st = AllocArena(m->arena, edgeNums * 2, &edgeNodes); }
    if (st == XF_OK) { st = AllocArena(m->arena, faceNums + 1, &faceNodeOff); }
    if (st == XF_OK) { st = AllocArena(m->arena, totalFaceNodes, &faceNodes); }
    if (st != XF_OK) {
        return st;   // XF_OOM（宿主内存不足）⇒ 已分配部分随 Arena 整体释放
    }

    // ── ⑦ 填表：单元 → 边号（升序）+ 段起点 ──
    elemEdgeOff[0] = 0;
    elemFaceOff[0] = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = m->blocks[b];
        const int32_t* etpl = blkEdgeTpl + b * (kMaxEdgePerElem * 2);
        for (int64_t k = 0; k < blk.elemNums; ++k) {
            const int64_t e = blk.offset + k;
            const int64_t row = ElemRowStart(m, b, e);
            const int64_t slot = elemEdgeOff[e];
            for (int32_t j = 0; j < blkEdgeNums[b]; ++j) {
                const int32_t na = m->elems[row + etpl[2 * j]];
                const int32_t nb = m->elems[row + etpl[2 * j + 1]];
                const EdgePair key{(na < nb) ? na : nb, (na < nb) ? nb : na};
                const EdgePair* it = std::lower_bound(sorted, sorted + edgeNums, key,
                                                      EdgePairLess);
                elemEdgeIds[slot + j] = static_cast<int64_t>(it - sorted);
            }
            std::sort(elemEdgeIds + slot, elemEdgeIds + slot + blkEdgeNums[b]);
            elemEdgeOff[e + 1] = slot + blkEdgeNums[b];
            elemFaceOff[e + 1] = elemFaceOff[e] + blkFaceNums[b];
        }
    }

    // ── ⑧ 边邻接 CSR（按单元号升序填 ⇒ 每条边的相邻单元号升序）──
    TempArray<int64_t> tCounts;
    st = tCounts.Alloc(edgeNums * 2);
    if (st != XF_OK) {
        return st;
    }
    int64_t* const counts = tCounts.Ptr();
    int64_t* const cursor = counts + edgeNums;
    // ⚠ **计数数组必须先清零**：`XfMem_Alloc` **不清零** ⇒ 残留垃圾值会让
    //   「按计数写入 CSR」**越界** ⇒ ⇒ 连带踩坏相邻表（实测踩坏面表 ⇒ 面计数乱）。
    std::memset(counts, 0, static_cast<size_t>(edgeNums) * sizeof(int64_t));
    for (int64_t i = 0; i < elemNums; ++i) {
        for (int64_t j = elemEdgeOff[i]; j < elemEdgeOff[i + 1]; ++j) {
            ++counts[elemEdgeIds[j]];
        }
    }
    edgeRowPtr[0] = 0;
    for (int64_t i = 0; i < edgeNums; ++i) {
        edgeRowPtr[i + 1] = edgeRowPtr[i] + counts[i];
        cursor[i] = edgeRowPtr[i];
    }
    for (int64_t e = 0; e < elemNums; ++e) {
        for (int64_t j = elemEdgeOff[e]; j < elemEdgeOff[e + 1]; ++j) {
            const int64_t id = elemEdgeIds[j];
            edgeElems[cursor[id]] = e;
            ++cursor[id];
        }
    }

    // ── ⑨ 单元 → 面号（升序）+ 面 → 节点（模板循环序 · 起点取最小节点号）──
    for (int64_t t = 0; t < totalFaces; ++t) {
        elemFaceIds[elemFaceOff[recs[t].elem] + recs[t].local] = recs[t].faceId;
    }
    for (int64_t e = 0; e < elemNums; ++e) {
        std::sort(elemFaceIds + elemFaceOff[e], elemFaceIds + elemFaceOff[e + 1]);
    }
    int32_t faceRun = 0;
    for (int64_t g = 0; g < faceNums; ++g) {
        // 组 g 的首条记录（排序后同键相邻 ⇒ 首条 = 单元号最小者 ⇒ 定序唯一）
        const FaceRec& rec = recs[grpStart[g]];
        const int32_t* ftpl = blkFaceTpl + rec.blk * (kMaxFacePerElem * kMaxFaceNode);
        const int64_t row = ElemRowStart(m, rec.blk, rec.elem);
        const int32_t* tmpl = ftpl + rec.local * blkFaceNodeNums[rec.blk];
        int32_t minPos = 0;
        for (int32_t i = 1; i < rec.n; ++i) {
            if (m->elems[row + tmpl[i]] < m->elems[row + tmpl[minPos]]) {
                minPos = i;
            }
        }
        faceNodeOff[g] = faceRun;
        for (int32_t i = 0; i < rec.n; ++i) {
            const int32_t pos = (minPos + i) % rec.n;
            faceNodes[faceRun + i] = m->elems[row + tmpl[pos]];
        }
        faceRun += rec.n;
    }
    faceNodeOff[faceNums] = faceRun;

    // ── ⑩ 边节点表（规范化对）+ 域清单 ──
    for (int64_t i = 0; i < edgeNums; ++i) {
        edgeNodes[2 * i] = sorted[i].lo;
        edgeNodes[2 * i + 1] = sorted[i].hi;
    }
    for (int64_t e = 0; e < elemNums; ++e) {
        domainElems[e] = e;
    }

    // ── ⑪ 发布 ──
    d->ownerSlot = static_cast<uint32_t>(XF_HANDLE_SLOT(mesh));
    d->ownerSlotGen = m->slotGen;
    d->ownerTopoGen = m->topoGen;
    d->ownerArena = m->arena;
    d->elemNums = elemNums;
    d->edgeNums = edgeNums;
    d->edgeNodes = edgeNodes;
    d->elemEdgeOff = elemEdgeOff;
    d->elemEdgeIds = elemEdgeIds;
    d->edgeRowPtr = edgeRowPtr;
    d->edgeElems = edgeElems;
    d->faceNums = faceNums;
    d->faceNodes = faceNodes;
    d->faceNodeOff = faceNodeOff;
    d->elemFaceOff = elemFaceOff;
    d->elemFaceIds = elemFaceIds;
    d->domainElems = domainElems;
    d->domainElemNums = elemNums;
    *out = d;
    return XF_OK;
}

}  // namespace

extern "C" {

int32_t XfTopoInt_FaceTemplate(XfElemFamily fam, int32_t nodeNums, int32_t* out,
                               int32_t* faceNodeNums)
{
    if (out == nullptr || faceNodeNums == nullptr) {
        return -1;
    }
    *faceNodeNums = 0;
    switch (fam) {
    case XF_FAMILY_POINT:
        return 0;                                  // 点：0 面
    case XF_FAMILY_LINE:
        return 0;                                  // 线：0 面
    case XF_FAMILY_TRI:
        if (nodeNums == 2) {
            return 0;                              // 二节点三角形退化为线 ⇒ 0 面
        }
        if (nodeNums != 3) {
            return -1;
        }
        out[0] = 0; out[1] = 1; out[2] = 2;
        *faceNodeNums = 3;
        return 1;
    case XF_FAMILY_QUAD:
        if (nodeNums != 4) {
            return -1;                             // ★ QUAD8（二次）的中节点归属未冻结
        }
        out[0] = 0; out[1] = 1; out[2] = 2; out[3] = 3;
        *faceNodeNums = 4;
        return 1;
    case XF_FAMILY_SHELL:
        if (nodeNums == 3) {
            out[0] = 0; out[1] = 1; out[2] = 2;
            *faceNodeNums = 3;
            return 1;
        }
        if (nodeNums != 4) {
            return -1;                             // ★ SHELL6 / SHELL8 未冻结
        }
        out[0] = 0; out[1] = 1; out[2] = 2; out[3] = 3;
        *faceNodeNums = 4;
        return 1;
    case XF_FAMILY_TET:
        if (nodeNums != 4) {
            return -1;                             // ★ TET10（中节点归属表 XCMM 未冻结
        }
        out[0] = 0; out[1] = 1; out[2] = 2;        // 面 0：不含角点 3
        out[3] = 0; out[4] = 1; out[5] = 3;        // 面 1：不含角点 2
        out[6] = 0; out[7] = 2; out[8] = 3;        // 面 2：不含角点 1
        out[9] = 1; out[10] = 2; out[11] = 3;      // 面 3：不含角点 0
        *faceNodeNums = 3;
        return 4;
    default:
        return -1;   // ★ 其余族的面模板未冻结（`05 篇 §3.1` 的 XCMF 表尚未落地）
    }
}

XfStatus XfTopoInt_Acquire(XfMesh mesh, const XfTopoDerived** out)
{
    if (out == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    const uint64_t slot = XF_HANDLE_SLOT(mesh);
    if (slot == 0u || slot > static_cast<uint64_t>(kSlotCap)) {
        return XF_BAD_PARAM;
    }
    TopoCache& cache = Cache();
    std::lock_guard<std::mutex> lock(cache.mtx);
    TopoCacheEntry& e = cache.slot[slot - 1u];
    // 身份逐项核对 ⇒ 网格销毁 / 槽位复用后**自动失效**（不碰悬空指针）
    if (e.derived != nullptr && e.slotGen == m->slotGen && e.topoGen == m->topoGen
        && e.arena == m->arena && e.elems == m->elems && e.elemNums == m->elemNums) {
        *out = e.derived;
        return XF_OK;
    }
    XfTopoDerived* d = nullptr;
    const XfStatus st = BuildDerived(m, mesh, &d);
    if (st != XF_OK) {
        return st;   // ★ 失败**不写** *out（失败即「无此结果」）
    }
    e.slotGen = m->slotGen;
    e.topoGen = m->topoGen;
    e.arena = m->arena;
    e.elems = m->elems;
    e.elemNums = m->elemNums;
    e.derived = d;
    *out = d;
    return XF_OK;
}

}  // extern "C"
