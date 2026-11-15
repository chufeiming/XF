/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Sew.cpp
 *  模块:   mesh（L3） / sew（面缝合与定向传播）
 *  职责:   面表/边表派生、边界·内部·非流形判定、定向传播、破面清单
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *  依赖:   mesh/sew、mesh/mesh、core/mem、core/handle
 *  导出:   XfSew_Defaults、XfMesh_Sew、XfMesh_AskSewReport、XfMesh_AskBoundaryFaces、
 *          XfMesh_AskFreeEdges、XfMesh_AskFaceOrientation、XfMesh_AskBrokenFaces
 *  不变量: 面计数只可能 1/2/>2；破面清单按 faceId 升序；失败一律不出参
 *  线程:   首次缝合 ctx-confined；缝合后全部查询 immutable（可并发只读）
 *  变更:   2026-10-25 rev1 初版（队列项 `S2-MESH-SEW`：7 入口由桩转真实实现）
 *============================================================================*/
#include "XF/Mesh/Sew.h"
#include "MeshInternal.h"   // 层内接缝（私有头 · 网格内部形态）
#include "XF/Core/Mem.h"    // XfMem_Alloc / XfArena_Calloc
#include "XF/Core/Handle.h" // XF_HANDLE_SLOT
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

constexpr int32_t kMaxFaceNode = 4;    // 面内节点数上限
constexpr int32_t kMaxFacePerElem = 4; // 每单元面数上限
constexpr int32_t kDefaultBreakNums = 1024;

/// 面模板（本族自有 ⇒ 与 `Mesh/Topology` 族零依赖 · 同层互不依赖）
struct FaceTpl {
    int32_t faceNums;     // 每单元面数
    int32_t faceNodeNums; // 每面节点数
    int32_t node[4][4];   // 面内局部节点序（右手法向 · 一致朝外）
};

/// 取得族的面模板（**未冻结的族 ⇒ false** ⇒ `XF_NOT_IMPLEMENTED`）
bool FaceTemplate(XfElemFamily fam, int32_t nodeNums, FaceTpl* out)
{
    out->faceNums = 0;
    out->faceNodeNums = 0;
    switch (fam) {
    case XF_FAMILY_TRI:
        if (nodeNums != 3) { return false; }
        out->faceNums = 1; out->faceNodeNums = 3;
        out->node[0][0] = 0; out->node[0][1] = 1; out->node[0][2] = 2;
        return true;
    case XF_FAMILY_QUAD:
    case XF_FAMILY_SHELL:
        if (nodeNums != 4) { return false; }
        out->faceNums = 1; out->faceNodeNums = 4;
        for (int32_t i = 0; i < 4; ++i) { out->node[0][i] = i; }
        return true;
    case XF_FAMILY_TET:
        if (nodeNums != 4) { return false; }
        out->faceNums = 4; out->faceNodeNums = 3;
        out->node[0][0] = 0; out->node[0][1] = 2; out->node[0][2] = 1; // 对 node3
        out->node[1][0] = 0; out->node[1][1] = 1; out->node[1][2] = 3; // 对 node2
        out->node[2][0] = 0; out->node[2][1] = 3; out->node[2][2] = 2; // 对 node1
        out->node[3][0] = 1; out->node[3][1] = 2; out->node[3][2] = 3; // 对 node0
        return true;
    case XF_FAMILY_POINT:
    case XF_FAMILY_LINE:
        return true;  // 无面 ⇒ 无可缝合对象（面表为空）
    default:
        return false; // HEX / PENTA / WEDGE / PYRAMID / VOICE / LAYER 未冻结
    }
}

/// 面记录（生成序 = 单元号升序 × 单元内面模板序 ⇒ 定向视图下标 = 记录下标）
struct FaceRec {
    int64_t elem;     // 单元号
    int64_t faceId;   // 全局面号
    int32_t local;    // 单元内面局部号
    int32_t n;        // 面内节点数
    int32_t key[4];   // 分组键（升序节点号）
    int32_t nodes[4]; // 面内全局节点号（模板序）
};

/// 边记录（**边 = 面模板的相邻节点对** ⇒ 无需另立边模板）
struct EdgeRec {
    int32_t lo;   // 小节点号
    int32_t hi;   // 大节点号
    int64_t elem; // 使用该边的单元号
};

/// 每网格槽位的缝合派生状态（**值数组** ⇒ 无堆分配 ⇒ 无析构）
struct SewSlot {
    uint32_t slotGen;         // 句柄 ABA 世代号
    uint32_t topoGen;         // 拓扑世代号
    XfArena* arena;           // 所属 Arena
    const int32_t* elems;     // 连接表（身份核对）
    int64_t elemNums;         // 单元数（身份核对）
    XfSewReport report;       // 缝合报告
    const int64_t* boundary;  // 边界面号（升序）
    const int64_t* freeEdges; // 自由边节点对（小者在前）
    const int32_t* flags;     // 定向位（单元升序 × 面模板序）
    const XfFaceBreak* breaks;// 破面清单（faceId 升序）
    int64_t boundaryNums;     // 边界面数
    int64_t freeEdgeNums;     // 自由边数
    int64_t flagNums;         // 定向位个数
    int64_t breakNums;        // 已记录条数
    int32_t propagated;       // 1 = 已执行定向传播
    uint8_t live;             // 1 = 槽位占用
};

/// 句柄槽位表（**函数内 static** ⇒ 非文件作用域可变状态 · lint L013）
struct SewCache { SewSlot slot[kSlotCap]; };

SewCache& Cache()
{
    static SewCache c;
    return c;
}

/// 句柄 → 缝合派生状态（**身份逐项核对** ⇒ 销毁 / 槽位复用后自动失效）
SewSlot* FindSlot(XfMesh mesh)
{
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) { return nullptr; }
    const uint64_t slot = XF_HANDLE_SLOT(mesh);
    if (slot == 0u || slot > static_cast<uint64_t>(kSlotCap)) { return nullptr; }
    SewSlot& s = Cache().slot[slot - 1u];
    if (s.live == 0u || s.slotGen != m->slotGen || s.topoGen != m->topoGen
        || s.arena != m->arena || s.elems != m->elems || s.elemNums != m->elemNums) {
        return nullptr;
    }
    return &s;
}

/// 取缝合派生状态（**句柄非法 ⇒ XF_BAD_PARAM；未缝合 ⇒ XF_MESH_NOT_SEWN**）
XfStatus Lookup(XfMesh mesh, const SewSlot** out)
{
    if (XfMeshInt_Resolve(mesh) == nullptr) { return XF_BAD_PARAM; }
    const SewSlot* s = FindSlot(mesh);
    if (s == nullptr) { return XF_MESH_NOT_SEWN; }
    *out = s;
    return XF_OK;
}

/// 三角形最小高 [m]（= 2×面积 ÷ 最长边 ⇒ 退化 ⇒ 0）
double TriMinHeight(const double* coords, int32_t a, int32_t b, int32_t c)
{
    const double* pa = coords + static_cast<size_t>(a) * kCoordPerNode;
    const double* pb = coords + static_cast<size_t>(b) * kCoordPerNode;
    const double* pc = coords + static_cast<size_t>(c) * kCoordPerNode;
    const double u[3] = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
    const double v[3] = {pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]};
    const double w[3] = {pc[0] - pb[0], pc[1] - pb[1], pc[2] - pb[2]};
    const double cr[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                          u[0] * v[1] - u[1] * v[0]};
    const double area2 = std::sqrt(cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2]);
    const double e0 = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    const double e1 = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    const double e2 = (e0 > e1) ? e0 : e1;
    return (e2 <= 0.0) ? 0.0 : area2 / e2;
}

/// 面的最小高 [m]（四边形按 0-1-2 / 0-2-3 剖分 ⇒ 取二者最小）
double FaceMinHeight(const double* coords, const int32_t* nodes, int32_t n)
{
    double h = TriMinHeight(coords, nodes[0], nodes[1], nodes[2]);
    if (n == 4) {
        const double h2 = TriMinHeight(coords, nodes[0], nodes[2], nodes[3]);
        if (h2 < h) { h = h2; }
    }
    return h;
}

/// 两面法向的余弦（**无量纲**：+1 同向 ⇒ 需翻转；-1 反向 ⇒ 一致）
double FaceDot(const double* coords, const int32_t* a, const int32_t* b)
{
    const double* p0 = coords + static_cast<size_t>(a[0]) * kCoordPerNode;
    const double* p1 = coords + static_cast<size_t>(a[1]) * kCoordPerNode;
    const double* p2 = coords + static_cast<size_t>(a[2]) * kCoordPerNode;
    const double* q0 = coords + static_cast<size_t>(b[0]) * kCoordPerNode;
    const double* q1 = coords + static_cast<size_t>(b[1]) * kCoordPerNode;
    const double* q2 = coords + static_cast<size_t>(b[2]) * kCoordPerNode;
    const double u[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    const double v[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
    const double s[3] = {q1[0] - q0[0], q1[1] - q0[1], q1[2] - q0[2]};
    const double t[3] = {q2[0] - q0[0], q2[1] - q0[1], q2[2] - q0[2]};
    const double na[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                          u[0] * v[1] - u[1] * v[0]};
    const double nb[3] = {s[1] * t[2] - s[2] * t[1], s[2] * t[0] - s[0] * t[2],
                          s[0] * t[1] - s[1] * t[0]};
    const double la = std::sqrt(na[0] * na[0] + na[1] * na[1] + na[2] * na[2]);
    const double lb = std::sqrt(nb[0] * nb[0] + nb[1] * nb[1] + nb[2] * nb[2]);
    if (la <= 0.0 || lb <= 0.0) { return 0.0; }
    return (na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2]) / (la * lb);
}

/// 追加一条破面记录（**面号升序**由调用方保证）
void AddBreak(XfFaceBreak* buf, int64_t* num, int64_t faceId, int64_t elemA, int64_t elemB,
              int32_t reason, int32_t faceA, int32_t faceB, double dev)
{
    XfFaceBreak& b = buf[*num];
    b.faceId = faceId; b.elemA = elemA; b.elemB = elemB;
    b.reason = reason; b.elemFaceA = faceA; b.elemFaceB = faceB;
    b._pad0 = 0; b.deviation = dev;
    ++(*num);
}

/// 缝合主流程（**内部**：只写派生索引 ⇒ 失败不写任何出参）
XfStatus BuildSew(XfMesh mesh, const XfSewOpts& opts)
{
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) { return XF_BAD_PARAM; }
    const int64_t blockNums = m->blockNums;
    const int64_t elemNums = m->elemNums;

    // ① 面模板（未冻结的族 ⇒ XF_NOT_IMPLEMENTED）
    void* rawTpl = nullptr;
    XfStatus st = XfMem_Alloc(sizeof(FaceTpl) * static_cast<size_t>(blockNums), &rawTpl);
    if (st != XF_OK) { return st; }
    FaceTpl* tpl = static_cast<FaceTpl*>(rawTpl);
    int64_t totalFaces = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        if (!FaceTemplate(m->blocks[b].family, m->blocks[b].nodeNums, &tpl[b])) {
            XfMem_Free(rawTpl);
            return XF_NOT_IMPLEMENTED;
        }
        totalFaces += m->blocks[b].elemNums * tpl[b].faceNums;
    }

    // ② 临时区（堆 · 一次性；常驻表另在 Arena 上）
    const int64_t maxEdges = totalFaces * kMaxFaceNode;
    const size_t tempBytes =
        static_cast<size_t>(totalFaces) * (sizeof(FaceRec) + 2 * sizeof(int64_t)
                                           + sizeof(int32_t) + sizeof(XfFaceBreak))
        + static_cast<size_t>(maxEdges) * sizeof(EdgeRec)
        + static_cast<size_t>(elemNums + 1) * (2 * sizeof(int64_t))
        + static_cast<size_t>(elemNums) * 3;
    void* raw = nullptr;
    st = XfMem_Alloc(tempBytes, &raw);
    if (st != XF_OK) { XfMem_Free(rawTpl); return st; }
    char* mem = static_cast<char*>(raw);
    auto take = [&mem](size_t bytes) { void* p = mem; mem += bytes; return p; };
    FaceRec* recs = static_cast<FaceRec*>(take(static_cast<size_t>(totalFaces) * sizeof(FaceRec)));
    int64_t* order = static_cast<int64_t*>(take(static_cast<size_t>(totalFaces) * sizeof(int64_t)));
    int64_t* faceStart = static_cast<int64_t*>(take(static_cast<size_t>(totalFaces) * sizeof(int64_t)));
    XfFaceBreak* breaks = static_cast<XfFaceBreak*>(
        take(static_cast<size_t>(totalFaces) * sizeof(XfFaceBreak)));
    EdgeRec* edges = static_cast<EdgeRec*>(take(static_cast<size_t>(maxEdges) * sizeof(EdgeRec)));
    int64_t* elemRecOff = static_cast<int64_t*>(take(static_cast<size_t>(elemNums + 1) * sizeof(int64_t)));
    int64_t* queue = static_cast<int64_t*>(take(static_cast<size_t>(elemNums) * sizeof(int64_t)));
    int32_t* faceCnt = static_cast<int32_t*>(take(static_cast<size_t>(totalFaces) * sizeof(int32_t)));
    uint8_t* flip = static_cast<uint8_t*>(take(static_cast<size_t>(elemNums)));
    uint8_t* seen = static_cast<uint8_t*>(take(static_cast<size_t>(elemNums)));
    uint8_t* inner = static_cast<uint8_t*>(take(static_cast<size_t>(elemNums)));

    // ③ 生成面记录（单元升序 × 面模板序）+ 边实例
    int64_t recIdx = 0;
    int64_t edgeCount = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        const XfElemBlock& blk = m->blocks[b];
        int64_t rowBase = 0;
        for (int64_t j = 0; j < b; ++j) {
            rowBase += m->blocks[j].elemNums * m->blocks[j].nodeNums;
        }
        for (int64_t k = 0; k < blk.elemNums; ++k) {
            const int64_t g = blk.offset + k;
            const int64_t row = rowBase + k * blk.nodeNums;
            elemRecOff[g] = recIdx;
            for (int32_t f = 0; f < tpl[b].faceNums; ++f) {
                FaceRec& r = recs[recIdx];
                r.elem = g; r.local = f; r.n = tpl[b].faceNodeNums; r.faceId = -1;
                for (int32_t i = 0; i < r.n; ++i) {
                    r.nodes[i] = m->elems[row + tpl[b].node[f][i]];
                    r.key[i] = r.nodes[i];
                }
                std::sort(r.key, r.key + r.n);
                for (int32_t i = r.n; i < kMaxFaceNode; ++i) { r.key[i] = -1; }
                for (int32_t i = 0; i < r.n; ++i) {
                    const int32_t na = r.nodes[i];
                    const int32_t nb = r.nodes[(i + 1) % r.n];
                    edges[edgeCount].lo = (na < nb) ? na : nb;
                    edges[edgeCount].hi = (na < nb) ? nb : na;
                    edges[edgeCount].elem = g;
                    ++edgeCount;
                }
                ++recIdx;
            }
        }
    }
    elemRecOff[elemNums] = recIdx;

    // ④ 分组（键相同者为一组 ⇒ 组号 = 全局面号；定序 = 面节点数升序 + 节点号字典序）
    for (int64_t i = 0; i < totalFaces; ++i) { order[i] = i; }
    std::sort(order, order + totalFaces, [&recs](int64_t x, int64_t y) {
        const FaceRec& a = recs[x];
        const FaceRec& b = recs[y];
        if (a.n != b.n) { return a.n < b.n; }
        for (int32_t i = 0; i < a.n; ++i) {
            if (a.key[i] != b.key[i]) { return a.key[i] < b.key[i]; }
        }
        if (a.elem != b.elem) { return a.elem < b.elem; }
        return a.local < b.local;
    });
    int64_t faceNums = 0;
    int64_t interiorNums = 0;
    int64_t boundaryNums = 0;
    int64_t nonManifoldNums = 0;
    int64_t orientedNums = 0;
    int64_t breakTotal = 0;
    int64_t crackNums = 0;
    for (int64_t i = 0; i < totalFaces;) {
        int64_t j = i + 1;
        while (j < totalFaces) {
            const FaceRec& a = recs[order[i]];
            const FaceRec& b = recs[order[j]];
            bool same = (a.n == b.n);
            for (int32_t k = 0; same && k < a.n; ++k) { same = (a.key[k] == b.key[k]); }
            if (!same) { break; }
            ++j;
        }
        faceStart[faceNums] = i;
        faceCnt[faceNums] = static_cast<int32_t>(j - i);
        for (int64_t t = i; t < j; ++t) { recs[order[t]].faceId = faceNums; }
        const FaceRec& r0 = recs[order[i]];
        if (j - i == 1) {
            ++boundaryNums;
        } else if (j - i == 2) {
            ++interiorNums;
            if (inner[r0.elem] == 0u) { inner[r0.elem] = 1u; ++orientedNums; }
            const int64_t e1 = recs[order[i + 1]].elem;
            if (inner[e1] == 0u) { inner[e1] = 1u; ++orientedNums; }
        } else {
            ++nonManifoldNums;
        }
        if (opts.geometryCheck != 0) {
            const double h = FaceMinHeight(m->coords, r0.nodes, r0.n);
            if (h <= opts.faceTol) {
                AddBreak(breaks, &breakTotal, faceNums, r0.elem, -1, XF_SEW_BREAK_CRACK,
                         r0.local, -1, h);
                ++crackNums;
            }
        }
        if (j - i > 2) {
            const FaceRec& r1 = recs[order[i + 1]];
            AddBreak(breaks, &breakTotal, faceNums, r0.elem, r1.elem,
                     XF_SEW_BREAK_NON_MANIFOLD, r0.local, r1.local, 0.0);
        }
        ++faceNums;
        i = j;
    }

    // ⑤ 定向传播（异或约束 BFS · 种子 = 最小 elemId 单元）
    int64_t flippedNums = 0;
    int64_t conflictNums = 0;
    std::memset(seen, 0, static_cast<size_t>(elemNums));
    std::memset(flip, 0, static_cast<size_t>(elemNums));
    if (opts.propagateOrientation != 0) {
        int64_t qh = 0;
        int64_t qt = 0;
        for (int64_t e0 = 0; e0 < elemNums; ++e0) {
            if (seen[e0] != 0u) { continue; }
            seen[e0] = 1u;
            flip[e0] = 0u;
            queue[qt++] = e0;
            while (qh < qt) {
                const int64_t e = queue[qh++];
                for (int64_t r = elemRecOff[e]; r < elemRecOff[e + 1]; ++r) {
                    const FaceRec& rec = recs[r];
                    const int64_t f = rec.faceId;
                    if (faceCnt[f] != 2) { continue; }
                    const int64_t r0 = order[faceStart[f]];
                    const int64_t other = (r == r0) ? order[faceStart[f] + 1] : r0;
                    const int64_t e2 = recs[other].elem;
                    const int32_t need = static_cast<int32_t>(flip[e])
                                      ^ ((FaceDot(m->coords, rec.nodes, recs[other].nodes) > 0.0) ? 1 : 0);
                    if (seen[e2] == 0u) {
                        seen[e2] = 1u;
                        flip[e2] = static_cast<uint8_t>(need);
                        queue[qt++] = e2;
                    } else if (static_cast<int32_t>(flip[e2]) != need && e < e2) {
                        AddBreak(breaks, &breakTotal, f, e, e2, XF_SEW_BREAK_ORIENTATION,
                                 rec.local, recs[other].local,
                                 1.0 + FaceDot(m->coords, rec.nodes, recs[other].nodes));
                        ++conflictNums;
                    }
                }
            }
        }
        for (int64_t e = 0; e < elemNums; ++e) {
            if (flip[e] != 0u) { ++flippedNums; }
        }
    }
    std::stable_sort(breaks, breaks + breakTotal,
                     [](const XfFaceBreak& a, const XfFaceBreak& b) {
                         return a.faceId < b.faceId;
                     });

    // ⑥ 自由边（**按单元计**：该边只被 1 个单元使用）
    std::sort(edges, edges + edgeCount, [](const EdgeRec& a, const EdgeRec& b) {
        if (a.lo != b.lo) { return a.lo < b.lo; }
        if (a.hi != b.hi) { return a.hi < b.hi; }
        return a.elem < b.elem;
    });
    int64_t freeEdgeNums = 0;
    int64_t w = 0;
    for (int64_t i = 0; i < edgeCount;) {
        int64_t j = i + 1;
        while (j < edgeCount && edges[j].lo == edges[i].lo && edges[j].hi == edges[i].hi) {
            ++j;
        }
        int64_t elems = 0;
        for (int64_t t = i; t < j; ++t) {
            if (t == i || edges[t].elem != edges[t - 1].elem) { ++elems; }
        }
        if (elems == 1) {
            edges[w] = edges[i];
            ++w;
            ++freeEdgeNums;
        }
        i = j;
    }

    // ⑦ 常驻表（Arena · 随网格寿命）
    const int64_t breakNums = (breakTotal < opts.maxBreakNums) ? breakTotal : opts.maxBreakNums;
    size_t bytes = static_cast<size_t>(freeEdgeNums) * 2 * sizeof(int64_t)
                 + static_cast<size_t>(boundaryNums) * sizeof(int64_t)
                 + static_cast<size_t>(breakNums) * sizeof(XfFaceBreak)
                 + static_cast<size_t>(totalFaces) * sizeof(int32_t);
    if (bytes == 0) { bytes = 1; }
    void* raw2 = nullptr;
    st = XfArena_Calloc(m->arena, bytes, &raw2);
    if (st != XF_OK) { XfMem_Free(raw); XfMem_Free(rawTpl); return st; }
    char* p = static_cast<char*>(raw2);
    int64_t* freeEdges = reinterpret_cast<int64_t*>(p);
    p += static_cast<size_t>(freeEdgeNums) * 2 * sizeof(int64_t);
    int64_t* boundary = reinterpret_cast<int64_t*>(p);
    p += static_cast<size_t>(boundaryNums) * sizeof(int64_t);
    XfFaceBreak* kept = reinterpret_cast<XfFaceBreak*>(p);
    p += static_cast<size_t>(breakNums) * sizeof(XfFaceBreak);
    int32_t* flags = reinterpret_cast<int32_t*>(p);
    for (int64_t i = 0; i < freeEdgeNums; ++i) {
        freeEdges[2 * i] = edges[i].lo;
        freeEdges[2 * i + 1] = edges[i].hi;
    }
    int64_t bi = 0;
    for (int64_t f = 0; f < faceNums; ++f) {
        if (faceCnt[f] == 1) { boundary[bi++] = f; }
    }
    for (int64_t i = 0; i < breakNums; ++i) { kept[i] = breaks[i]; }
    for (int64_t r = 0; r < totalFaces; ++r) {
        const FaceRec& rec = recs[r];
        const bool oriented = (opts.propagateOrientation != 0) && (faceCnt[rec.faceId] == 2)
                           && (inner[rec.elem] != 0u) && (flip[rec.elem] == 0u);
        flags[r] = oriented ? 1 : 0;
    }

    // ⑧ 报告 + 槽位（**失败也留痕** ⇒ 破面清单可事后查询）
    XfSewReport rep;
    rep.sewn = (breakTotal == 0) ? 1 : 0;
    rep.orientationComplete = (conflictNums == 0 && orientedNums == elemNums) ? 1 : 0;
    rep.breakTruncated = (breakTotal > breakNums) ? 1 : 0;
    rep.faceNums = faceNums;
    rep.interiorFaceNums = interiorNums;
    rep.boundaryFaceNums = boundaryNums;
    rep.freeEdgeNums = freeEdgeNums;
    rep.breakNums = breakNums;
    rep.breakTotalNums = breakTotal;
    rep.flippedElemNums = flippedNums;
    rep.unorientedElemNums = elemNums - orientedNums;
    SewSlot& s = Cache().slot[XF_HANDLE_SLOT(mesh) - 1u];
    s.slotGen = m->slotGen; s.topoGen = m->topoGen; s.arena = m->arena;
    s.elems = m->elems; s.elemNums = m->elemNums; s.report = rep;
    s.boundary = boundary; s.boundaryNums = boundaryNums;
    s.freeEdges = freeEdges; s.freeEdgeNums = freeEdgeNums;
    s.flags = flags; s.flagNums = totalFaces;
    s.breaks = kept; s.breakNums = breakNums;
    s.propagated = (opts.propagateOrientation != 0) ? 1 : 0;
    s.live = 1u;
    XfMem_Free(raw);
    XfMem_Free(rawTpl);
    if (nonManifoldNums > 0) { return XF_MESH_NON_MANIFOLD; }
    if (conflictNums > 0) { return XF_MESH_BAD_ORIENTATION; }
    if (crackNums > 0) { return XF_MESH_DEGENERATE; }
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfSew_Defaults(XfSewOpts* opts)
{
    if (opts == nullptr) { return XF_BAD_PARAM; }
    XfTolSet tol;
    const XfStatus st = XfTol_Defaults(&tol);
    if (st != XF_OK) { return st; }
    opts->structSize = static_cast<int32_t>(sizeof(XfSewOpts));
    opts->geometryCheck = 1;
    opts->propagateOrientation = 1;
    opts->faceTol = tol.face;
    opts->angleTol = tol.angle;
    opts->maxBreakNums = kDefaultBreakNums;
    return XF_OK;
}

XfStatus XfMesh_Sew(XfMesh mesh, const XfSewOpts* opts, XfSewReport* report)
{
    XfSewOpts opt;
    if (opts == nullptr) {
        const XfStatus st = XfSew_Defaults(&opt);
        if (st != XF_OK) { return st; }
    } else {
        if (opts->structSize != static_cast<int32_t>(sizeof(XfSewOpts))) {
            return XF_BAD_PARAM;
        }
        opt = *opts;
    }
    if (opt.maxBreakNums < 0) { return XF_BAD_PARAM; }
    if (opt.maxBreakNums == 0) { opt.maxBreakNums = kDefaultBreakNums; }
    const XfStatus st = BuildSew(mesh, opt);
    if (st != XF_OK) { return st; }   // ★ 失败不写 report（破面清单改事后查询）
    const SewSlot* s = FindSlot(mesh);
    if (s == nullptr) { return XF_BAD_PARAM; }
    if (report != nullptr) { *report = s->report; }
    return XF_OK;
}

XfStatus XfMesh_AskSewReport(XfMesh mesh, XfSewReport* report)
{
    if (report == nullptr) { return XF_BAD_PARAM; }
    const SewSlot* s = nullptr;
    const XfStatus st = Lookup(mesh, &s);
    if (st != XF_OK) { return st; }
    *report = s->report;
    return XF_OK;
}

XfStatus XfMesh_AskBoundaryFaces(XfMesh mesh, const int64_t** faces, int64_t* faceNums)
{
    if (faces == nullptr) { return XF_BAD_PARAM; }
    const SewSlot* s = nullptr;
    const XfStatus st = Lookup(mesh, &s);
    if (st != XF_OK) { return st; }
    *faces = s->boundary;
    if (faceNums != nullptr) { *faceNums = s->boundaryNums; }
    return XF_OK;
}

XfStatus XfMesh_AskFreeEdges(XfMesh mesh, const int64_t** edges, int64_t* edgeNums)
{
    if (edges == nullptr) { return XF_BAD_PARAM; }
    const SewSlot* s = nullptr;
    const XfStatus st = Lookup(mesh, &s);
    if (st != XF_OK) { return st; }
    *edges = s->freeEdges;
    if (edgeNums != nullptr) { *edgeNums = s->freeEdgeNums; }
    return XF_OK;
}

XfStatus XfMesh_AskFaceOrientation(XfMesh mesh, const int32_t** flags, int64_t* flagNums)
{
    if (flags == nullptr) { return XF_BAD_PARAM; }
    const SewSlot* s = nullptr;
    const XfStatus st = Lookup(mesh, &s);
    if (st != XF_OK) { return st; }
    if (s->propagated == 0) { return XF_MESH_NOT_SEWN; }
    *flags = s->flags;
    if (flagNums != nullptr) { *flagNums = s->flagNums; }
    return XF_OK;
}

XfStatus XfMesh_AskBrokenFaces(XfMesh mesh, const XfFaceBreak** breaks, int64_t* breakNums)
{
    if (breaks == nullptr) { return XF_BAD_PARAM; }
    const SewSlot* s = nullptr;
    const XfStatus st = Lookup(mesh, &s);
    if (st != XF_OK) { return st; }
    *breaks = s->breaks;
    if (breakNums != nullptr) { *breakNums = s->breakNums; }
    return XF_OK;
}

}  // extern "C"
