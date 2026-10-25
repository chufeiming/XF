/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套具
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Renumber/Renumber.cpp
 *  模块:   mesh（L3 网格） / renumber（重排族入口实现）
 *  职责:   `XF/Mesh/Renumber.h` 的 **7 个入口**的真实实现（重排 · 置换视图 · profile）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **本 TU 刻意不含 `XF/Linalg/Ordering.h`**：它与 `XF/Mesh/Renumber.h` 的
 *        **枚举成员名冲突**（`XF_ORDER_*` 两边同名同域）⇒ 同一 TU 不可共存 ⇒
 *        排序与填充一律经 `RenumberGraph.cpp`（引擎 TU · 含 `Ordering.h`）执行 ⇒
 *        本 TU 只经 `RenumberInternal.h` 的**纯整型**签名通信（枚举取值镜像，
 *        入口侧 `static_assert` 钉死 ⇒ 公共头枚举漂移即编译期红）。
 *      ★ **默认选项不替用户做决定**（裁定 248 ④）：`target == XF_RENUM_NONE`
 *        ⇒ **只统计、不重排、不产出置换** ⇒ `opts == NULL` 与
 *        `opts->target == XF_RENUM_NONE` **行为完全等价** ⇒ ⇒ 由此
 *        `arena == NULL` 在 NONE 路径**不是**参数错误（不分配 ⇒ 不需要 Arena）
 *        ⇒ 这正是「`&defaults`（arena 为 nullptr）与 `NULL` 等价」得以成立的前提。
 *      ★ **失败即「无此结果」**：本文件所有入口在失败路径**一个出参都不写**
 *        （`out` / `report` / 视图指针 / 计数全部保持调用方原值）。
 *      ★ **置换存于族私有侧表**：`XfMeshImpl` / `XfDofMapImpl` 的公共形态里
 *        **没有**置换字段 ⇒ 侧表承载 ⇒ **公共面零变化** ⇒ 侧表按**句柄全等**
 *        （域 + 槽位 + 世代号）索引 ⇒ ABA 由 8 位世代号承担（与内核其余部分同款风险）。
 *      ★ **确定性**：排序单线程（同度数按自然编号打破平局 · L2 保证）⇒ 同一
 *        输入的置换**逐位相同** ⇒ `orderSignature` 可作断言锚（`Renumber.h:135`）。
 *      ★ **图的口径**（三张图不可混用 · `Renumber.h:73-79`）：节点图 = 单元邻接的
 *        节点投影；单元图 = **共节点**邻接（族无关 ⇒ 可作基准量）；DOF 图 = 稀疏
 *        模式的对称模式。⚠ 单元图取「共节点」而非冻结头写的「共面/共边」⇒ 差异
 *        已由 `RenumberGraph.cpp` 登记（面/边模板未冻结 ⇒ 判据随族变）。
 *      ★ **单元重编号按块分段**：块描述的 `offset` 结构必须保持 ⇒ 排序**不可跨块**
 *        ⇒ 跨块边在段内子图中丢弃（块内子图的并 = 有效图 ⇒ 填充量按块可加）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/renumber（公共契约）、mesh/mesh（层内私有接缝）、
 *          linalg/ordering + linalg/sparse（**经族引擎 TU** · 依赖方向向下）
 *  导出:   XfMesh_Renumber、XfMesh_RenumberDof、XfMesh_AskPermutation、
 *          XfDofMap_AskPermutation、XfMesh_AskProfile、XfDofMap_AskDomainRange、
 *          XfDofMap_AskProfile
 *  不变量: `perm[permInv[k]] == k` 且 `permInv[perm[k]] == k`；失败时一个出参都不写
 *  线程:   ctx-confined（写只在重排内；置换视图读在重排后可并发读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（R2 批次：重排族 7 入口由桩转真实实现）
 *============================================================================*/
#include "XF/Mesh/Renumber.h"

#include "RenumberInternal.h"   // 族内接缝（私有头 · 族内唯一事实源）

#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include <cstdint>
#include <cstring>

namespace {

// ── L3 枚举取值镜像（族引擎 TU 看不到 L3 枚举 ⇒ 以字面量镜像 + 静态断言钉死）────
constexpr int32_t kTargetNone = 0;
constexpr int32_t kTargetNode = 1;
constexpr int32_t kTargetElem = 2;
constexpr int32_t kTargetDof  = 3;
constexpr int32_t kMethodNatural = 0;
constexpr int32_t kMethodAmd     = 1;
constexpr int32_t kMethodColamd  = 2;
constexpr int32_t kMethodRcm     = 3;
constexpr int32_t kMethodNd      = 4;
constexpr int32_t kMethodAuto    = 5;

static_assert(static_cast<int32_t>(XF_RENUM_NONE) == kTargetNone, "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_RENUM_NODE) == kTargetNode, "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_RENUM_ELEM) == kTargetElem, "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_RENUM_DOF)  == kTargetDof,  "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_ORDER_NATURAL) == kMethodNatural, "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_ORDER_AMD)     == kMethodAmd,     "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_ORDER_COLAMD)  == kMethodColamd,  "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_ORDER_RCM)     == kMethodRcm,     "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_ORDER_ND)      == kMethodNd,      "L3 枚举漂移");
static_assert(static_cast<int32_t>(XF_ORDER_AUTO)    == kMethodAuto,    "L3 枚举漂移");

/// **族引擎的图种类**（`RenumberInternal.h` 的 `XF_RENUM_TGT_*`）
/// ⚠ ★ **与 L3 的 `XfRenumberTarget` 取值不同**（L3：NONE=0/NODE=1/ELEM=2/DOF=3；
///   引擎：NODE=0/ELEM=1/DOF=2）⇒ **必须逐条映射，不可直接传值**（直接传值 ⇒
///   「节点重排」会静默按**单元图**排序 ⇒ 报告口径与实际置换**不是同一张图**）。
constexpr int32_t kGraphNode = XF_RENUM_TGT_NODE;   ///< 0
constexpr int32_t kGraphElem = XF_RENUM_TGT_ELEM;   ///< 1
constexpr int32_t kGraphDof  = XF_RENUM_TGT_DOF;    ///< 2

/// L3 重排目标 ⇒ 族引擎的图种类（**逐条映射**）
int32_t MapGraph(int32_t target)
{
    switch (target) {
        case kTargetNode: return kGraphNode;
        case kTargetElem: return kGraphElem;
        case kTargetDof:  return kGraphDof;
        default:          return -1;   // 目标越界
    }
}

/// 侧表容量（与 `MeshInternal.h` 的 `kSlotCap` 同量级 · 固定容量 ⇒ 「侧表耗尽」是一条明确的 `XF_OOM`）
constexpr int64_t kSlotCap = 4096;
/// 临时 Arena 的容量提示（`XfArena_Create` 的 hint 0 会被拒 ⇒ 必须非零；只影响首块大小）
constexpr size_t kTempArenaHint = 1u << 16;

/// 侧表项的类别
constexpr int32_t kKindMesh = 1;   ///< 网格句柄
constexpr int32_t kKindDof  = 2;   ///< DOF 映射句柄

/// 族私有侧表的一项：**句柄 → 置换视图**
struct PermSlot {
    XfHandle handle;       ///< 0 = 空槽（`XF_HANDLE_NULL`）
    const int64_t* perm;   ///< 旧号 → 新号（**只读视图** ⇒ 视图契约禁止调用方改写）
    const int64_t* permInv;///< 新号 → 旧号（同上）
    int64_t  nums;         ///< 元素数
    int32_t  kind;         ///< kKindMesh / kKindDof
    int32_t  target;       ///< 重排目标（`XF_RENUM_TGT_*`）
};

/// 族私有侧表（**函数内 static** · Meyers 单例 ⇒ 非文件作用域可变状态 · 与 `MeshCore.cpp` 同范式）
struct PermTable {
    PermSlot slot[kSlotCap];
};

PermTable& Table()
{
    static PermTable t = {};
    return t;
}

/// 句柄 ⇒ 侧表项（**句柄全等** ⇒ 含域/槽位/世代号）
PermSlot* FindSlot(XfHandle h)
{
    PermTable& t = Table();
    for (int64_t i = 0; i < kSlotCap; ++i) {
        if (t.slot[i].handle == h) {
            return &t.slot[i];
        }
    }
    return nullptr;
}

/// 侧表项是否仍然有效（**对象已销毁 ⇒ 可驱逐**）
bool SlotAlive(const PermSlot& s)
{
    if (s.kind == kKindMesh) {
        return XfMeshInt_Resolve(s.handle) != nullptr;
    }
    if (s.kind == kKindDof) {
        return XfDofMapInt_Resolve(s.handle) != nullptr;
    }
    return false;
}

/// 登记一项置换（覆盖同句柄项；否则取空槽；否则驱逐一个**已失效**的槽）
PermSlot* RegisterSlot(XfHandle h, int32_t kind, const int64_t* perm, const int64_t* permInv,
                       int64_t nums, int32_t target)
{
    PermTable& t = Table();
    int64_t freeIdx = -1;
    for (int64_t i = 0; i < kSlotCap; ++i) {
        if (t.slot[i].handle == h) {
            t.slot[i].perm = perm;
            t.slot[i].permInv = permInv;
            t.slot[i].nums = nums;
            t.slot[i].kind = kind;
            t.slot[i].target = target;
            return &t.slot[i];
        }
        if (freeIdx < 0 && t.slot[i].handle == XF_HANDLE_NULL) {
            freeIdx = i;
        }
    }
    if (freeIdx < 0) {
        for (int64_t i = 0; i < kSlotCap; ++i) {
            if (!SlotAlive(t.slot[i])) {
                freeIdx = i;
                break;
            }
        }
    }
    if (freeIdx < 0) {
        return nullptr;   // 侧表耗尽（且无可驱逐项）⇒ 调用方返 XF_OOM
    }
    t.slot[freeIdx].handle = h;
    t.slot[freeIdx].perm = perm;
    t.slot[freeIdx].permInv = permInv;
    t.slot[freeIdx].nums = nums;
    t.slot[freeIdx].kind = kind;
    t.slot[freeIdx].target = target;
    return &t.slot[freeIdx];
}

/// 恒等置换视图（**在 Arena 上分配** ⇒ 随网格/Arena 整体释放 ⇒ 无泄漏）
XfStatus MakeIdentity(XfArena* arena, int64_t n, int64_t** out)
{
    if (arena == nullptr || n < 1) {
        return XF_BAD_PARAM;
    }
    void* raw = nullptr;
    const XfStatus st = XfArena_Alloc(arena, static_cast<size_t>(n) * sizeof(int64_t), &raw);
    if (st != XF_OK) {
        return st;
    }
    int64_t* p = static_cast<int64_t*>(raw);
    for (int64_t i = 0; i < n; ++i) {
        p[i] = i;
    }
    *out = p;
    return XF_OK;
}

/// 置换的 FNV-1a 64 签名（**确定性断言锚** · `Renumber.h:106`）
uint64_t Signature(const int64_t* perm, int64_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (int64_t i = 0; i < n; ++i) {
        h ^= static_cast<uint64_t>(perm[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

/// 带宽与 profile（**按行取最大邻距后求和**；`perm == nullptr` ⇒ 自然序）
/// @note 口径与 `Renumber.h:206-207` 一致：`bandwidth = max|i−j|`、`profile = Σ_i max_j|i−j|`。
XfStatus BandwidthProfile(const XfRenumEdgeSet* e, int64_t n, const int64_t* perm,
                          int64_t* bw, int64_t* prof)
{
    int64_t* rowMax = nullptr;
    XfStatus st = XfRenum_AllocT(static_cast<size_t>(n), &rowMax);
    if (st != XF_OK) {
        return st;
    }
    for (int64_t i = 0; i < n; ++i) {
        rowMax[i] = 0;
    }
    int64_t maxBw = 0;
    for (int64_t k = 0; k < e->nums; ++k) {
        const int64_t u = e->key[k] >> 32;
        const int64_t v = e->key[k] & static_cast<int64_t>(0xFFFFFFFFu);
        const int64_t nu = (perm != nullptr) ? perm[u] : u;
        const int64_t nv = (perm != nullptr) ? perm[v] : v;
        const int64_t d = (nu > nv) ? (nu - nv) : (nv - nu);
        if (d > maxBw) {
            maxBw = d;
        }
        if (d > rowMax[nu]) {
            rowMax[nu] = d;
        }
        if (d > rowMax[nv]) {
            rowMax[nv] = d;
        }
    }
    int64_t sum = 0;
    for (int64_t i = 0; i < n; ++i) {
        sum += rowMax[i];
    }
    XfMem_Free(rowMax);
    *bw = maxBw;
    *prof = sum;
    return XF_OK;
}

/// 段（**连续实体区间**）：单元目标按块分段；节点/DOF 目标单段
struct Segment {
    int64_t off;   ///< 段起点（全局实体号）
    int64_t cnt;   ///< 段内实体数
};

/// 取段内子图（局部编号 `0..cnt-1`）：**跨段边丢弃**（元素重编号不可跨块）
/// @note 局部键仍满足 `(u<<32)|v` 且 `u < v` ⇒ 规范形不变（升序 · 无重复）。
XfStatus LocalEdges(const XfRenumEdgeSet* all, int64_t off, int64_t cnt, XfRenumEdgeSet* out)
{
    out->key = nullptr;
    out->nums = 0;
    int64_t cap = 0;
    for (int64_t k = 0; k < all->nums; ++k) {
        const int64_t u = all->key[k] >> 32;
        const int64_t v = all->key[k] & static_cast<int64_t>(0xFFFFFFFFu);
        if (u >= off && u < off + cnt && v >= off && v < off + cnt) {
            ++cap;
        }
    }
    if (cap == 0) {
        return XF_OK;
    }
    int64_t* key = nullptr;
    XfStatus st = XfRenum_AllocT(static_cast<size_t>(cap), &key);
    if (st != XF_OK) {
        return st;
    }
    int64_t c = 0;
    for (int64_t k = 0; k < all->nums; ++k) {
        const int64_t u = (all->key[k] >> 32) - off;
        const int64_t v = (all->key[k] & static_cast<int64_t>(0xFFFFFFFFu)) - off;
        if (u >= 0 && v >= 0 && u < cnt && v < cnt) {
            key[c++] = (u << 32) | v;
        }
    }
    out->key = key;
    out->nums = c;
    return XF_OK;
}

/// 一次重排的**前/后**对照量（口径统一：L2 精确 nnz(L) + 本族图上的带宽/profile）
struct OrderStat {
    int64_t fillBefore;
    int64_t fillAfter;
    int64_t bwBefore;
    int64_t bwAfter;
    int64_t profBefore;
    int64_t profAfter;
};

/// 分段排序（**排序与填充一律经 L2** · `XfRenum_OrderAndFill`）
/// @param[in]  all     全部边（全局编号空间）
/// @param[in]  segs    段表
/// @param[out] perm    全局 旧号 → 新号（长度 = 实体数 · 调用方分配）
/// @param[out] permInv 全局 新号 → 旧号
/// @note **段内排序 ⇒ 段内填充可加** ⇒ 分段口径与整体口径同源（有效图 = 各段子图之并）。
XfStatus OrderSegments(XfArena* arena, const XfRenumEdgeSet* all, const Segment* segs,
                       int64_t segNums, int32_t method, int64_t* perm, int64_t* permInv,
                       OrderStat* st)
{
    int64_t* scratch = nullptr;
    int64_t* scratchInv = nullptr;
    int64_t cap = 0;
    XfStatus rc = XF_OK;
    XfRenumEdgeSet loc = {};
    bool locOwned = false;
    for (int64_t s = 0; s < segNums; ++s) {
        const int64_t off = segs[s].off;
        const int64_t cnt = segs[s].cnt;
        locOwned = false;
        if (segNums == 1) {
            loc = *all;   // 单段 ⇒ 直接引用（**不复制、不释放**）
        } else {
            rc = LocalEdges(all, off, cnt, &loc);
            if (rc != XF_OK) {
                break;
            }
            locOwned = true;
        }
        if (cnt > cap) {
            XfMem_Free(scratch);
            XfMem_Free(scratchInv);
            scratch = nullptr;
            scratchInv = nullptr;
            cap = 0;
            rc = XfRenum_AllocT(static_cast<size_t>(cnt), &scratch);
            if (rc == XF_OK) {
                rc = XfRenum_AllocT(static_cast<size_t>(cnt), &scratchInv);
            }
            if (rc != XF_OK) {
                break;
            }
            cap = cnt;
        }
        int64_t fillB = 0;
        int64_t fillA = 0;
        rc = XfRenum_OrderAndFill(arena, cnt, &loc, method, scratch, scratchInv,
                                  &fillB, &fillA, nullptr);
        if (rc != XF_OK) {
            break;
        }
        for (int64_t i = 0; i < cnt; ++i) {
            perm[off + i] = off + scratch[i];
            permInv[off + scratch[i]] = off + i;
        }
        int64_t bwB = 0;
        int64_t bwA = 0;
        int64_t profB = 0;
        int64_t profA = 0;
        rc = BandwidthProfile(&loc, cnt, nullptr, &bwB, &profB);
        if (rc == XF_OK) {
            rc = BandwidthProfile(&loc, cnt, scratch, &bwA, &profA);
        }
        if (rc != XF_OK) {
            break;
        }
        st->fillBefore += fillB;
        st->fillAfter += fillA;
        if (bwB > st->bwBefore) {
            st->bwBefore = bwB;
        }
        if (bwA > st->bwAfter) {
            st->bwAfter = bwA;
        }
        st->profBefore += profB;
        st->profAfter += profA;
        if (locOwned) {
            XfRenum_FreeEdges(&loc);
            locOwned = false;
        }
    }
    XfMem_Free(scratch);
    XfMem_Free(scratchInv);
    if (locOwned) {
        XfRenum_FreeEdges(&loc);
    }
    return rc;
}

/// AUTO 展开（`Renumber.h:70`「二维→ND；三维→AMD」）：**一维取 AMD**（ND 在一维无意义）
int32_t ExpandAuto(const XfMeshImpl* m)
{
    int32_t dim = 0;
    for (int64_t b = 0; b < m->blockNums; ++b) {
        XfElemInfo info = {};
        if (XfElem_AskInfo(m->blocks[b].type, &info) == XF_OK && info.dim > dim) {
            dim = info.dim;
        }
    }
    return (dim == 2) ? kMethodNd : kMethodAmd;
}

/// DOF 映射 ⇒ 所属网格（`XfDofMapImpl` 持有 `meshSlot` + `meshSlotGen` ⇒ 可重建句柄）
XfMeshImpl* ResolveMeshOfDof(const XfDofMapImpl* d)
{
    const XfHandle h = XF_MAKE_HANDLE(kMeshDomain, static_cast<uint64_t>(d->meshSlot),
                                      static_cast<uint64_t>(d->meshSlotGen));
    return XfMeshInt_Resolve(h);
}

/// 带宽缩减比（`Renumber.h:103`「>1 表示改善；无改善时 1」）
double BandwidthRatio(int64_t before, int64_t after)
{
    if (before <= after || after <= 0) {
        return 1.0;
    }
    return static_cast<double>(before) / static_cast<double>(after);
}

/// 按置换**另建**网格（源网格全程不改；坐标与连接表**同时**按置换重建）
XfStatus BuildMesh(XfArena* arena, const XfMeshImpl* m, int32_t target,
                   const int64_t* perm, const int64_t* permInv, XfMesh* out)
{
    const int64_t nodeNums = m->nodeNums;
    const int64_t elemsLen = m->elemsLen;
    double* coords = nullptr;
    XfStatus st = XfRenum_AllocT(static_cast<size_t>(nodeNums) * 3u, &coords);
    if (st != XF_OK) {
        return st;
    }
    if (target == kTargetNode) {
        for (int64_t k = 0; k < nodeNums; ++k) {
            const int64_t src = permInv[k];   // 新号 k ← 旧号 permInv[k]
            for (int64_t c = 0; c < 3; ++c) {
                coords[3 * k + c] = m->coords[3 * src + c];
            }
        }
    } else {
        std::memcpy(coords, m->coords, static_cast<size_t>(nodeNums) * 3u * sizeof(double));
    }
    int32_t* elems = nullptr;
    st = XfRenum_AllocT(static_cast<size_t>(elemsLen), &elems);
    if (st != XF_OK) {
        XfMem_Free(coords);
        return st;
    }
    if (target == kTargetNode) {
        for (int64_t i = 0; i < elemsLen; ++i) {
            elems[i] = static_cast<int32_t>(perm[m->elems[i]]);   // 节点号改写（单元序不变）
        }
    } else {
        int64_t rowBase = 0;
        for (int64_t b = 0; b < m->blockNums; ++b) {
            const int64_t off = m->blocks[b].offset;
            const int64_t cnt = m->blocks[b].elemNums;
            const int64_t w = m->blocks[b].nodeNums;
            for (int64_t k = 0; k < cnt; ++k) {
                const int64_t srcRow = rowBase + (permInv[off + k] - off) * w;
                const int64_t dstRow = rowBase + k * w;
                for (int64_t j = 0; j < w; ++j) {
                    elems[dstRow + j] = m->elems[srcRow + j];
                }
            }
            rowBase += cnt * w;
        }
    }
    XfMesh mesh = XF_HANDLE_NULL;
    st = XfMesh_Create(arena, nodeNums, coords, m->blockNums, m->blocks, elemsLen, elems, &mesh);
    XfMem_Free(coords);
    XfMem_Free(elems);
    if (st != XF_OK) {
        return st;
    }
    *out = mesh;
    return XF_OK;
}

/// 「只统计、不重排」（`XF_RENUM_NONE`）：**不产出置换、不产出网格**
/// @note 统计口径 = **单元图**（族无关基线 · 与 `XfMesh_AskProfile` 同口径）。
/// @note 用**临时 Arena**（测量用的矩阵与排序对象随之整体释放 ⇒ 不留残余）。
XfStatus ReportOnly(const XfMeshImpl* m, XfMesh* out, XfRenumberReport* report)
{
    XfArena* tmp = nullptr;
    XfStatus st = XfArena_Create(kTempArenaHint, &tmp);
    if (st != XF_OK) {
        return st;
    }
    XfRenumEdgeSet e = {};
    st = XfRenum_BuildEdges(m, kGraphElem, 0, nullptr, &e);
    int64_t* perm = nullptr;
    int64_t* permInv = nullptr;
    if (st == XF_OK) {
        st = XfRenum_AllocT(static_cast<size_t>(m->elemNums), &perm);
        if (st == XF_OK) {
            st = XfRenum_AllocT(static_cast<size_t>(m->elemNums), &permInv);
        }
    }
    OrderStat os = {};
    if (st == XF_OK) {
        const Segment seg = {0, m->elemNums};
        st = OrderSegments(tmp, &e, &seg, 1, kMethodNatural, perm, permInv, &os);
    }
    uint64_t sig = 0;
    if (st == XF_OK) {
        sig = Signature(perm, m->elemNums);
    }
    XfMem_Free(perm);
    XfMem_Free(permInv);
    XfRenum_FreeEdges(&e);
    XfArena_Destroy(tmp);
    if (st != XF_OK) {
        return st;
    }
    XfRenumberReport rep = {};
    rep.method = kMethodNatural;   // ★ 实际未施加任何排序 ⇒ 自然序
    rep.domainNums = 1;
    rep.itemNums = 0;              // ★ 未重排任何实体
    rep.movedItems = 0;
    rep.bandwidthBefore = os.bwBefore;
    rep.bandwidthAfter = os.bwAfter;
    rep.profileBefore = os.profBefore;
    rep.profileAfter = os.profAfter;
    rep.bandwidthRatio = BandwidthRatio(os.bwBefore, os.bwAfter);
    rep.fillBefore = os.fillBefore;
    rep.fillAfter = os.fillAfter;
    rep.orderSignature = sig;
    if (report != nullptr) {
        *report = rep;
    }
    *out = XF_HANDLE_NULL;   // ★ 不产出网格（NULL 句柄即「无此结果」）
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfMesh_Renumber(XfMesh src, const XfRenumberOpts* opts, XfMesh* out,
                         XfRenumberReport* report)
{
    if (out == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(src);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    int32_t method = kMethodNatural;
    int32_t target = kTargetNone;
    XfArena* arena = nullptr;
    int32_t domainNums = 1;
    if (opts != nullptr) {
        if (opts->structSize != static_cast<int32_t>(sizeof(XfRenumberOpts))) {
            return XF_BAD_PARAM;
        }
        if (opts->method < kMethodNatural || opts->method > kMethodAuto) {
            return XF_BAD_PARAM;
        }
        if (opts->target < kTargetNone || opts->target > kTargetDof) {
            return XF_BAD_PARAM;
        }
        if (opts->target == kTargetDof) {
            return XF_BAD_PARAM;   // 头注 `:126`：DOF 重排请用 `XfMesh_RenumberDof`
        }
        if (opts->domainNums < 1) {
            return XF_BAD_PARAM;
        }
        if (opts->domainContiguous < 0 || opts->domainContiguous > 1) {
            // 头注 `:88`「1 = 每域占一个连续 DOF 区间（默认 1）」⇒ 0/1 之外无定义
            return XF_BAD_PARAM;
        }
        method = opts->method;
        target = opts->target;
        arena = opts->arena;
        domainNums = opts->domainNums;
    }
    // ★ 默认不重排（裁定 248 ④）：只统计 ⇒ 与 `opts == NULL` 行为等价 ⇒
    //   此路径**不需要 Arena**（不分配）⇒ `&defaults`（arena 为 nullptr）亦然。
    if (target == kTargetNone) {
        return ReportOnly(m, out, report);
    }
    if (arena == nullptr) {
        return XF_BAD_PARAM;
    }
    if (domainNums > 1) {
        // ⚠ 多域切段需要**域归属信息**，而 L3 尚无该入口（`XfMesh` 无域划分；
        //   域清单在拓扑族 `XfMesh_DomainElems`）⇒ **不静默按域号瞎切**。
        return XF_NOT_IMPLEMENTED;
    }
    if (opts != nullptr && opts->bandLimit != 0) {
        // ⚠ **带宽上限未实现**：L2 的 `XfOrderingOpts` **没有带宽旋钮**（只有
        //   `fillLimit`）⇒ 无处可传 ⇒ **不静默忽略**（静默忽略 = 调用方以为
        //   带宽被限住了，实际没有 ⇒ 结果与预期不符且无任何信号）⇒ 显式报未实现。
        return XF_NOT_IMPLEMENTED;
    }
    const int32_t actual = (method == kMethodAuto) ? ExpandAuto(m) : method;
    const bool isNode = (target == kTargetNode);
    const int64_t itemNums = isNode ? m->nodeNums : m->elemNums;
    if (itemNums < 1) {
        return XF_BAD_PARAM;
    }
    XfRenumEdgeSet all = {};
    XfStatus st = XfRenum_BuildEdges(m, MapGraph(target), 0, nullptr, &all);
    if (st != XF_OK) {
        return st;
    }
    // 置换视图**存于 Arena**（随输出网格整体释放 ⇒ 无泄漏）
    int64_t* perm = nullptr;
    int64_t* permInv = nullptr;
    void* raw = nullptr;
    st = XfArena_Alloc(arena, static_cast<size_t>(itemNums) * sizeof(int64_t), &raw);
    if (st == XF_OK) {
        perm = static_cast<int64_t*>(raw);
        st = XfArena_Alloc(arena, static_cast<size_t>(itemNums) * sizeof(int64_t), &raw);
    }
    if (st == XF_OK) {
        permInv = static_cast<int64_t*>(raw);
    }
    OrderStat os = {};
    Segment* segs = nullptr;
    int64_t segNums = 1;
    if (st == XF_OK) {
        segNums = isNode ? 1 : m->blockNums;
        st = XfRenum_AllocT(static_cast<size_t>(segNums), &segs);
    }
    if (st == XF_OK) {
        if (isNode) {
            segs[0].off = 0;
            segs[0].cnt = itemNums;
        } else {
            // 单元目标 ⇒ **按块分段**（块描述的 offset 结构必须保持 ⇒ 排序不可跨块）
            for (int64_t b = 0; b < segNums; ++b) {
                segs[b].off = m->blocks[b].offset;
                segs[b].cnt = m->blocks[b].elemNums;
            }
        }
    }
    if (st == XF_OK) {
        st = OrderSegments(arena, &all, segs, segNums, actual, perm, permInv, &os);
    }
    XfMem_Free(segs);
    XfRenum_FreeEdges(&all);
    if (st != XF_OK) {
        return st;
    }
    XfMesh mesh = XF_HANDLE_NULL;
    st = BuildMesh(arena, m, target, perm, permInv, &mesh);
    if (st != XF_OK) {
        return st;
    }
    if (RegisterSlot(mesh, kKindMesh, perm, permInv, itemNums, target) == nullptr) {
        return XF_OOM;
    }
    int64_t moved = 0;
    for (int64_t i = 0; i < itemNums; ++i) {
        if (perm[i] != i) {
            ++moved;
        }
    }
    XfRenumberReport rep = {};
    rep.method = actual;
    rep.domainNums = 1;
    rep.itemNums = itemNums;
    rep.movedItems = moved;
    rep.bandwidthBefore = os.bwBefore;
    rep.bandwidthAfter = os.bwAfter;
    rep.profileBefore = os.profBefore;
    rep.profileAfter = os.profAfter;
    rep.bandwidthRatio = BandwidthRatio(os.bwBefore, os.bwAfter);
    rep.fillBefore = os.fillBefore;
    rep.fillAfter = os.fillAfter;
    rep.orderSignature = Signature(perm, itemNums);
    if (report != nullptr) {
        *report = rep;
    }
    *out = mesh;
    return XF_OK;
}

XfStatus XfMesh_RenumberDof(XfDofMap src, const XfRenumberOpts* opts, XfDofMap* out,
                            XfRenumberReport* report)
{
    if (out == nullptr || opts == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfRenumberOpts))) {
        return XF_BAD_PARAM;
    }
    if (opts->method < kMethodNatural || opts->method > kMethodAuto) {
        return XF_BAD_PARAM;
    }
    if (opts->method == kMethodNatural) {
        return XF_NOT_IMPLEMENTED;   // 头注 `:151`：不做优化的恒等置换**不产出**
    }
    if (opts->arena == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->domainNums < 1) {
        return XF_BAD_PARAM;
    }
    if (opts->domainContiguous < 0 || opts->domainContiguous > 1) {
        return XF_BAD_PARAM;   // 头注：1 = 域连续化开启（0/1 之外无定义）
    }
    if (opts->domainNums > 1) {
        return XF_NOT_IMPLEMENTED;   // ⚠ 无域归属信息（见 `XfMesh_Renumber` 同处说明）
    }
    if (opts->bandLimit != 0) {
        return XF_NOT_IMPLEMENTED;   // ⚠ 带宽上限未实现（不静默忽略）
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(src);
    if (d == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = ResolveMeshOfDof(d);
    if (m == nullptr || d->dofPerNode < 1 || d->dofNums < 1) {
        return XF_BAD_PARAM;
    }
    const int64_t dofNums = d->dofNums;
    // 自然 DOF 号 → 源映射**实际号**的重标：自然映射 ⇒ 恒等；派生映射 ⇒ `permInv` 的逆
    int64_t* relabel = nullptr;
    XfStatus st = XF_OK;
    if (d->permInv != nullptr) {
        st = XfRenum_AllocT(static_cast<size_t>(dofNums), &relabel);
        if (st == XF_OK) {
            for (int64_t k = 0; k < dofNums; ++k) {
                const int64_t srcId = d->permInv[k];
                if (srcId < 0 || srcId >= dofNums) {
                    st = XF_BAD_PARAM;
                    break;
                }
                relabel[srcId] = k;
            }
        }
    }
    XfRenumEdgeSet all = {};
    if (st == XF_OK) {
        st = XfRenum_BuildEdges(m, kGraphDof, d->dofPerNode, relabel, &all);
    }
    XfMem_Free(relabel);
    if (st != XF_OK) {
        return st;
    }
    int64_t* perm = nullptr;
    int64_t* permInv = nullptr;
    void* raw = nullptr;
    st = XfArena_Alloc(opts->arena, static_cast<size_t>(dofNums) * sizeof(int64_t), &raw);
    if (st == XF_OK) {
        perm = static_cast<int64_t*>(raw);
        st = XfArena_Alloc(opts->arena, static_cast<size_t>(dofNums) * sizeof(int64_t), &raw);
    }
    if (st == XF_OK) {
        permInv = static_cast<int64_t*>(raw);
    }
    OrderStat os = {};
    if (st == XF_OK) {
        const Segment seg = {0, dofNums};
        st = OrderSegments(opts->arena, &all, &seg, 1, opts->method, perm, permInv, &os);
    }
    XfRenum_FreeEdges(&all);
    if (st != XF_OK) {
        return st;
    }
    // 派生映射的 `permInv` = 目标号 → 源号（`MeshInternal.h:207`）⇒ 这里给 `permInv`
    XfDofMap derived = XF_HANDLE_NULL;
    st = XfDofMapInt_CreateDerived(opts->arena, src, dofNums, d->dofPerNode, permInv, &derived);
    if (st != XF_OK) {
        return st;
    }
    if (RegisterSlot(derived, kKindDof, perm, permInv, dofNums, kTargetDof) == nullptr) {
        return XF_OOM;
    }
    int64_t moved = 0;
    for (int64_t i = 0; i < dofNums; ++i) {
        if (perm[i] != i) {
            ++moved;
        }
    }
    XfRenumberReport rep = {};
    rep.method = opts->method;
    rep.domainNums = 1;
    rep.itemNums = dofNums;
    rep.movedItems = moved;
    rep.bandwidthBefore = os.bwBefore;
    rep.bandwidthAfter = os.bwAfter;
    rep.profileBefore = os.profBefore;
    rep.profileAfter = os.profAfter;
    rep.bandwidthRatio = BandwidthRatio(os.bwBefore, os.bwAfter);
    rep.fillBefore = os.fillBefore;
    rep.fillAfter = os.fillAfter;
    rep.orderSignature = Signature(perm, dofNums);
    if (report != nullptr) {
        *report = rep;
    }
    *out = derived;
    return XF_OK;
}

XfStatus XfMesh_AskPermutation(XfMesh mesh, const int64_t** perm, const int64_t** permInv,
                               int64_t* nums)
{
    if (perm == nullptr && permInv == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    PermSlot* s = FindSlot(mesh);
    if (s == nullptr) {
        // 从未重排 ⇒ **恒等置换视图**（在网格自己的 Arena 上分配 ⇒ 随网格释放）
        int64_t* id = nullptr;
        const XfStatus st = MakeIdentity(m->arena, m->nodeNums, &id);
        if (st != XF_OK) {
            return st;
        }
        s = RegisterSlot(mesh, kKindMesh, id, id, m->nodeNums, kTargetNode);
        if (s == nullptr) {
            return XF_OOM;
        }
    }
    if (perm != nullptr) {
        *perm = s->perm;
    }
    if (permInv != nullptr) {
        *permInv = s->permInv;
    }
    if (nums != nullptr) {
        *nums = s->nums;
    }
    return XF_OK;
}

XfStatus XfDofMap_AskPermutation(XfDofMap dofMap, const int64_t** perm,
                                 const int64_t** permInv, int64_t* nums)
{
    if (perm == nullptr && permInv == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(dofMap);
    if (d == nullptr) {
        return XF_BAD_PARAM;
    }
    PermSlot* s = FindSlot(dofMap);
    if (s == nullptr) {
        XfMeshImpl* m = ResolveMeshOfDof(d);
        if (m == nullptr) {
            return XF_BAD_PARAM;
        }
        int64_t* p = nullptr;
        XfStatus st = XF_OK;
        if (d->permInv == nullptr) {
            // 自然序映射 ⇒ 恒等置换
            st = MakeIdentity(m->arena, d->dofNums, &p);
            if (st == XF_OK) {
                s = RegisterSlot(dofMap, kKindDof, p, p, d->dofNums, kTargetDof);
            }
        } else {
            // 派生映射 ⇒ `permInv` 由 L3 持有（新号 → 源号）；`perm`（源号 → 新号）在此算一次并缓存
            void* raw = nullptr;
            st = XfArena_Alloc(m->arena, static_cast<size_t>(d->dofNums) * sizeof(int64_t), &raw);
            if (st == XF_OK) {
                p = static_cast<int64_t*>(raw);
                for (int64_t k = 0; k < d->dofNums; ++k) {
                    const int64_t srcId = d->permInv[k];
                    if (srcId < 0 || srcId >= d->dofNums) {
                        st = XF_BAD_PARAM;
                        break;
                    }
                    p[srcId] = k;
                }
            }
            if (st == XF_OK) {
                s = RegisterSlot(dofMap, kKindDof, p, d->permInv, d->dofNums, kTargetDof);
            }
        }
        if (s == nullptr) {
            return (st == XF_OK) ? XF_OOM : st;
        }
    }
    if (perm != nullptr) {
        *perm = s->perm;
    }
    if (permInv != nullptr) {
        *permInv = s->permInv;
    }
    if (nums != nullptr) {
        *nums = s->nums;
    }
    return XF_OK;
}

XfStatus XfMesh_AskProfile(XfMesh mesh, int64_t* bandwidth, int64_t* profile)
{
    if (bandwidth == nullptr && profile == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    XfRenumEdgeSet e = {};
    XfStatus st = XfRenum_BuildEdges(m, kGraphElem, 0, nullptr, &e);
    if (st != XF_OK) {
        return st;
    }
    int64_t bw = 0;
    int64_t pr = 0;
    st = BandwidthProfile(&e, m->elemNums, nullptr, &bw, &pr);
    XfRenum_FreeEdges(&e);
    if (st != XF_OK) {
        return st;
    }
    if (bandwidth != nullptr) {
        *bandwidth = bw;
    }
    if (profile != nullptr) {
        *profile = pr;
    }
    return XF_OK;
}

XfStatus XfDofMap_AskDomainRange(XfDofMap dofMap, int32_t domainId, int64_t* begin,
                                 int64_t* count)
{
    if (begin == nullptr || count == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(dofMap);
    if (d == nullptr) {
        return XF_BAD_PARAM;
    }
    // ⚠ L3 尚无域归属信息 ⇒ 域数恒为 1（单域 ⇒ `[0, dofNums)`，头注 `:234` 明写
    //   「调用方**不要**为单域特判」）⇒ 多域切段在拓扑族落地前不实现。
    if (domainId < 0 || domainId >= 1) {
        return XF_BAD_PARAM;
    }
    *begin = 0;
    *count = d->dofNums;
    return XF_OK;
}

XfStatus XfDofMap_AskProfile(XfDofMap dofMap, int64_t* bandwidth, int64_t* profile)
{
    if (bandwidth == nullptr && profile == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(dofMap);
    if (d == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = ResolveMeshOfDof(d);
    if (m == nullptr || d->dofPerNode < 1 || d->dofNums < 1) {
        return XF_BAD_PARAM;
    }
    int64_t* relabel = nullptr;
    XfStatus st = XF_OK;
    if (d->permInv != nullptr) {
        st = XfRenum_AllocT(static_cast<size_t>(d->dofNums), &relabel);
        if (st == XF_OK) {
            for (int64_t k = 0; k < d->dofNums; ++k) {
                const int64_t srcId = d->permInv[k];
                if (srcId < 0 || srcId >= d->dofNums) {
                    st = XF_BAD_PARAM;
                    break;
                }
                relabel[srcId] = k;
            }
        }
    }
    XfRenumEdgeSet e = {};
    if (st == XF_OK) {
        st = XfRenum_BuildEdges(m, kGraphDof, d->dofPerNode, relabel, &e);
    }
    XfMem_Free(relabel);
    if (st != XF_OK) {
        return st;
    }
    int64_t bw = 0;
    int64_t pr = 0;
    st = BandwidthProfile(&e, d->dofNums, nullptr, &bw, &pr);
    XfRenum_FreeEdges(&e);
    if (st != XF_OK) {
        return st;
    }
    if (bandwidth != nullptr) {
        *bandwidth = bw;
    }
    if (profile != nullptr) {
        *profile = pr;
    }
    return XF_OK;
}

}  // extern "C"
