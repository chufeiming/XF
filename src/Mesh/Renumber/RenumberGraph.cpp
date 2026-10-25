/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套具
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Renumber/RenumberGraph.cpp
 *  模块:   mesh（L3 网格） / renumber（重排引擎：造图 · 模式矩阵 · L2 排序）
 *  职责:   重排族私有引擎：邻接边集 ⇒ 对称模式矩阵 ⇒ L2 排序 ⇒ 置换/填充
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **本族不发明排序**：只把连接表摊成**三张图**（节点/单元/DOF），排序与
 *        nnz(L) 一律交给 L2 `XfOrder_Create` / `XfOrder_AskStats` ⇒ 口径与 L2
 *        一致 ⇒ AMD/COLAMD/RCM/ND 的「同度数打破平局规则」一并继承（单线程、按
 *        自然编号打破 ⇒ 无哈希序依赖 ⇒ 逐位可复现）。★ **前/后同口径**：前 =
 *        **自然序**排序后的 `nnzFactorEst`（L2 给**精确** nnz(L)）⇒ 可直接相除。
 *      ★ **三张图不可混用**（`Renumber.h` §6.1）：节点图 = 单元邻接的节点投影；
 *        单元图 = **共节点**邻接（族无关 ⇒ 与场族无关的基准量）；DOF 图 = 稀疏
 *        模式的对称模式。⚠ 「共面邻接」需冻结的面/边模板（只对部分族可判定 ⇒ 判据
 *        随族变 ⇒ 与冻结头「族无关基准量」冲突）⇒ 本族取共节点邻接（差异已登记）。
 *      ★ ★ **本 TU 刻意不含 `XF/Mesh/Renumber.h`**：它与 `XF/Linalg/Ordering.h`
 *        的**枚举成员名冲突** ⇒ 同一 TU 不可共存 ⇒ 公共面缺陷（待裁定）⇒ L3
 *        `XfOrderMethod` 的**取值**在此以字面量镜像（入口 TU `static_assert` 钉死）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/renumber（公共契约）、mesh/mesh（L3 层内私有接缝）、
 *          linalg/ordering + linalg/sparse（L2 引擎 · 依赖方向向下）
 *  导出:   XfRenum_*（族内接缝 · 声明见 `RenumberInternal.h`）
 *  不变量: 边集键升序且无重复；`perm[permInv[k]] == k`；失败时一个出参都不写
 *  线程:   ctx-confined（重排单线程）
 *  变更:   2026-10-25  rev1  初版（R2 批次：重排族引擎落地）
 *============================================================================*/
#include "RenumberInternal.h"

#include "XF/Core/Handle.h"
#include "XF/Linalg/Ordering.h"   // ★ 与 `Mesh/Renumber.h` 枚举冲突 ⇒ 本 TU 不含后者

#include <algorithm>
#include <cstring>

namespace {
// ★ L3 `XfOrderMethod` 的**取值镜像**（`include/XF/Mesh/Renumber.h:64-71`）：
//   0=NATURAL · 1=AMD · 2=COLAMD · 3=RCM · 4=ND。⚠ 枚举**成员名**与 L2 冲突
//   ⇒ 本 TU 看不到 L3 枚举 ⇒ 取值镜像（入口 TU 静态断言钉死）。
constexpr int32_t kL3Natural = 0;
constexpr int32_t kL3Amd = 1;
constexpr int32_t kL3Colamd = 2;
constexpr int32_t kL3Rcm = 3;
constexpr int32_t kL3Nd = 4;
/// L3 方法取值 → L2 族号（★ 两套枚举的**数值不同** ⇒ 逐条映射）
int32_t MapL2Kind(int32_t method)
{
    switch (method) {
        case kL3Natural: return static_cast<int32_t>(XF_ORDER_NATURAL);
        case kL3Amd:     return static_cast<int32_t>(XF_ORDER_AMD);
        case kL3Colamd:  return static_cast<int32_t>(XF_ORDER_COLAMD);
        case kL3Rcm:     return static_cast<int32_t>(XF_ORDER_RCM);
        case kL3Nd:      return static_cast<int32_t>(XF_ORDER_ND);
        default:         return -1;   // 方法越界（AUTO 由入口 TU 展开）
    }
}
/// 边集 ⇒ 对称模式矩阵（**实现见 `RenumberInternal.h`**（`inline` · 唯一事实源））
XfStatus MakeMat(XfArena* arena, int64_t n, const XfRenumEdgeSet* e, XfMat* mat)
{
    return XfRenum_MakeMat(arena, n, e, mat);
}
}  // namespace

extern "C" {
void XfRenum_FreeEdges(XfRenumEdgeSet* e)
{
    if (e == nullptr) {
        return;
    }
    if (e->key != nullptr) {
        XfMem_Free(e->key);
    }
    e->key = nullptr;
    e->nums = 0;
}
XfStatus XfRenum_BuildEdges(const XfMeshImpl* m, int32_t target, int32_t perNode,
                             const int64_t* relabel, XfRenumEdgeSet* out)
{
    if (m == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    out->key = nullptr;
    out->nums = 0;
    const int64_t elemNums = m->elemNums;
    const int64_t nodeNums = m->nodeNums;
    if (elemNums < 1 || nodeNums < 1 || m->elemsLen < 1) {
        return XF_BAD_PARAM;
    }
    if (target != XF_RENUM_TGT_NODE && target != XF_RENUM_TGT_ELEM
        && target != XF_RENUM_TGT_DOF) {
        return XF_BAD_PARAM;
    }
    if (target == XF_RENUM_TGT_DOF && perNode < 1) {
        return XF_BAD_PARAM;
    }
    const int64_t itemNums = (target == XF_RENUM_TGT_DOF)
                                 ? (m->elemsLen * perNode) : m->elemsLen;
    if (itemNums < 1 || itemNums > INT32_MAX) {
        return XF_BAD_PARAM;
    }
    // ── 暂存两块（一块 i64：单元边界 + 节点前缀；一块 i32：组元素 + 游标）──
    int64_t* tmp64 = nullptr;
    int32_t* tmp32 = nullptr;
    XfStatus st = XfRenum_AllocT(static_cast<size_t>(elemNums + nodeNums + 2), &tmp64);
    if (st == XF_OK) {
        st = XfRenum_AllocT(static_cast<size_t>(itemNums + nodeNums), &tmp32);
    }
    if (st != XF_OK) {
        if (tmp64 != nullptr) { XfMem_Free(tmp64); }
        return st;
    }
    int64_t* bounds = tmp64;                  // 单元边界
    int64_t* ownOff = tmp64 + elemNums + 1;   // 节点前缀（单元图用）
    int32_t* item = tmp32;                    // 组元素
    int32_t* cur = tmp32 + itemNums;          // 游标
    // ── 1. 单元边界（连接表按块、块内按单元连续）──────────────────────────
    bounds[0] = 0;
    int64_t base = 0;
    for (int64_t b = 0; b < m->blockNums; ++b) {
        const XfElemBlock& blk = m->blocks[b];
        if (blk.offset < 0 || blk.elemNums < 1 || blk.nodeNums < 1
            || blk.nodeNums > XF_ELEM_MAX_NODE
            || blk.offset + blk.elemNums > m->elemNums) {
            XfMem_Free(tmp64);
            XfMem_Free(tmp32);
            return XF_BAD_PARAM;   // 块描述与网格规模不自洽
        }
        for (int64_t e = 0; e < blk.elemNums; ++e) {
            bounds[blk.offset + e + 1] = base + (e + 1) * blk.nodeNums;
        }
        base += blk.elemNums * blk.nodeNums;
    }
    // ── 2. 组列表（组内两两相邻）──────────────────────────────────────────
    int64_t groupNums = elemNums;       // 单元图：组数 = 节点数
    const int64_t* goff = bounds;        // 单元图：组边界 = 节点前缀
    if (target == XF_RENUM_TGT_NODE) {
        std::memcpy(item, m->elems, static_cast<size_t>(itemNums) * sizeof(int32_t));
    } else if (target == XF_RENUM_TGT_DOF) {
        for (int64_t k = 0; k < m->elemsLen; ++k) {
            const int64_t d = static_cast<int64_t>(m->elems[k]) * perNode;
            for (int32_t q = 0; q < perNode; ++q) {
                item[k * perNode + q] = static_cast<int32_t>(d + q);
            }
        }
    } else {
        // 单元图：节点 → 单元（**转置**；计数 → 前缀 → 填充 ⇒ 两趟）
        for (int64_t i = 0; i < nodeNums; ++i) {
            cur[i] = 0;
        }
        for (int64_t k = 0; k < m->elemsLen; ++k) {
            ++cur[m->elems[k]];
        }
        ownOff[0] = 0;
        for (int64_t i = 0; i < nodeNums; ++i) {
            ownOff[i + 1] = ownOff[i] + cur[i];
        }
        for (int64_t i = 0; i < nodeNums; ++i) {
            cur[i] = static_cast<int32_t>(ownOff[i]);
        }
        for (int64_t e = 0; e < elemNums; ++e) {
            for (int64_t k = bounds[e]; k < bounds[e + 1]; ++k) {
                item[cur[m->elems[k]]++] = static_cast<int32_t>(e);
            }
        }
        goff = ownOff;
        groupNums = nodeNums;
    }
    // ── 3. 收边（组内两两连边）⇒ 键 `(u<<32)|v`（`u<v`）──────────────────
    int64_t pairNums = 0;
    for (int64_t i = 0; i < groupNums; ++i) {
        const int64_t k = goff[i + 1] - goff[i];
        pairNums += (k * (k - 1)) / 2;
    }
    int64_t* key = nullptr;
    if (pairNums > 0) {
        if (pairNums > (INT64_MAX / static_cast<int64_t>(sizeof(int64_t)))) {
            XfMem_Free(tmp64);
            XfMem_Free(tmp32);
            return XF_OOM;
        }
        st = XfRenum_AllocT(static_cast<size_t>(pairNums), &key);
        if (st != XF_OK) {
            XfMem_Free(tmp64);
            XfMem_Free(tmp32);
            return st;
        }
    }
    int64_t cnt = 0;
    for (int64_t i = 0; i < groupNums; ++i) {
        const int32_t* ids = &item[goff[i]];
        const int32_t k = static_cast<int32_t>(goff[i + 1] - goff[i]);
        for (int32_t a = 0; a < k; ++a) {
            for (int32_t b = a + 1; b < k; ++b) {
                int64_t u = ids[a];
                int64_t v = ids[b];
                if (relabel != nullptr) {
                    u = relabel[u];
                    v = relabel[v];
                }
                if (u == v || u < 0 || v < 0) {
                    continue;   // 退化对（不应发生）
                }
                if (u > v) {
                    const int64_t t = u;
                    u = v;
                    v = t;
                }
                key[cnt++] = (u << 32) | v;
            }
        }
    }
    std::sort(key, key + cnt);
    cnt = static_cast<int64_t>(std::unique(key, key + cnt) - key);
    XfMem_Free(tmp64);
    XfMem_Free(tmp32);
    out->key = key;
    out->nums = cnt;
    return XF_OK;
}
XfStatus XfRenum_OrderAndFill(XfArena* arena, int64_t n, const XfRenumEdgeSet* e,
                               int32_t method, int64_t* perm, int64_t* permInv,
                               int64_t* nnzBefore, int64_t* nnzAfter, int64_t* bwAfter)
{
    if (arena == nullptr || e == nullptr || perm == nullptr || permInv == nullptr) {
        return XF_BAD_PARAM;
    }
    const int32_t l2 = MapL2Kind(method);
    if (l2 < 0) {
        return XF_BAD_PARAM;   // 方法越界（AUTO 由入口 TU 展开）
    }
    XfMat mat = XF_HANDLE_NULL;
    XfStatus st = MakeMat(arena, n, e, &mat);
    if (st != XF_OK) {
        return st;
    }
    // ── ① 重排前：自然序（**同一矩阵、同一函数** ⇒ 精确 nnz(L) 可比）──────
    if (nnzBefore != nullptr) {
        void* slot = nullptr;
        XfOrdering* h = static_cast<XfOrdering*>(static_cast<void*>(&slot));
        st = XfOrder_Create(arena, mat, XF_ORDER_NATURAL, nullptr, h);
        if (st == XF_OK) {
            XfOrderStats s = {};
            s.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
            st = XfOrder_AskStats(h, &s);
            if (st == XF_OK) {
                *nnzBefore = s.nnzFactorEst;
            }
        }
        if (st != XF_OK) {
            return st;
        }
    }
    // ── ② 重排后：目标族 ──────────────────────────────────────────────────
    void* slot2 = nullptr;
    XfOrdering* h2 = static_cast<XfOrdering*>(static_cast<void*>(&slot2));
    st = XfOrder_Create(arena, mat, static_cast<XfOrderingKind>(l2), nullptr, h2);
    if (st != XF_OK) {
        return st;   // XF_LINALG_ORDER_REJECT（矩阵过小 / 模式退化）等
    }
    const int32_t* p = nullptr;
    const int32_t* ip = nullptr;
    st = XfOrder_AskPerm(h2, &p, &ip);
    if (st != XF_OK) {
        return st;
    }
    for (int64_t i = 0; i < n; ++i) {
        perm[i] = ip[i];      // L2 `invPerm[old]` = 新号 ⇒ 旧号 → 新号
        permInv[i] = p[i];    // L2 `perm[new]` = 旧号 ⇒ 新号 → 旧号
    }
    if (nnzAfter != nullptr || bwAfter != nullptr) {
        XfOrderStats s = {};
        s.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
        st = XfOrder_AskStats(h2, &s);
        if (st != XF_OK) {
            return st;
        }
        if (nnzAfter != nullptr) { *nnzAfter = s.nnzFactorEst; }
        if (bwAfter != nullptr) { *bwAfter = s.bandwidth; }
    }
    return XF_OK;
}
}  // extern "C"
