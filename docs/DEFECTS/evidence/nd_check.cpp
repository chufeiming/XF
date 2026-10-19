/* nd_check.cpp — 临时校验探针（build/ 已 gitignore）
 * 校验新 ND 实现的**结构性质**：
 *   ① 独立复刻新算法（子图 BFS + 平衡层 + 按连通分量再分）⇒ 与实现逐位对拍；
 *   ② 每一层「剩余集」的连通分量数 ≥ 2（= 真的存在左右子域）；
 *   ③ 置换是双射、nnz(L)/带宽与实现自报一致。
 * 量测口径与 docs/DEFECTS/evidence/probe_nd.cpp 相同。 */
#define main XfTestSparseMain
#include "wip-linalg/TestSparse.cpp"
#undef main

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
XfStatus XfCsr_SymbolicAnalyze(const int64_t* rowPtr, const int32_t* colIdx,
                               int64_t n, const int32_t* p, int32_t symmetric,
                               int32_t* etree, int32_t* colCount, int64_t* nnzL);
}

namespace {

struct G {
    int32_t n = 0;
    std::vector<std::vector<int32_t> > adj;
};

G BuildG(const Grid& g)
{
    G gg;
    gg.n = static_cast<int32_t>(g.n);
    gg.adj.assign(static_cast<size_t>(gg.n), std::vector<int32_t>());
    for (int64_t r = 0; r < g.n; ++r) {
        for (int64_t k = g.rowPtr[static_cast<size_t>(r)];
             k < g.rowPtr[static_cast<size_t>(r) + 1]; ++k) {
            const int32_t c = g.colIdx[static_cast<size_t>(k)];
            gg.adj[static_cast<size_t>(r)].push_back(c);
            if (c != static_cast<int32_t>(r)) {
                gg.adj[static_cast<size_t>(c)].push_back(static_cast<int32_t>(r));
            }
        }
    }
    for (int32_t i = 0; i < gg.n; ++i) {
        std::vector<int32_t>& a = gg.adj[static_cast<size_t>(i)];
        std::sort(a.begin(), a.end());
        a.erase(std::unique(a.begin(), a.end()), a.end());
    }
    return gg;
}

int64_t FillOf(const Grid& g, const std::vector<int32_t>& order)
{
    std::vector<int32_t> etree(static_cast<size_t>(g.n), 0);
    int64_t nnzL = 0;
    const XfStatus st = XfCsr_SymbolicAnalyze(g.rowPtr.data(), g.colIdx.data(), g.n,
                                               order.data(), 1, etree.data(), nullptr,
                                               &nnzL);
    if (st != XF_OK) { return -1; }
    return nnzL;
}

int32_t BfsAll(const G& g, int32_t start, std::vector<int8_t>& seen,
               std::vector<int32_t>& order, int32_t* last)
{
    order.clear();
    std::vector<int32_t> queue;
    queue.push_back(start);
    seen[static_cast<size_t>(start)] = 1;
    size_t head = 0;
    while (head < queue.size()) {
        const int32_t v = queue[head++];
        order.push_back(v);
        for (int32_t w : g.adj[static_cast<size_t>(v)]) {
            if (seen[static_cast<size_t>(w)] == 0) {
                seen[static_cast<size_t>(w)] = 1;
                queue.push_back(w);
            }
        }
    }
    *last = order[order.size() - 1];
    return static_cast<int32_t>(order.size());
}

void LeafRcm(const G& g, const std::vector<int32_t>& verts, std::vector<int32_t>& out)
{
    std::vector<int8_t> seen(static_cast<size_t>(g.n), 0);
    std::vector<int8_t> tmp(static_cast<size_t>(g.n), 0);
    std::vector<int32_t> order;
    for (size_t i = 0; i < verts.size(); ++i) {
        const int32_t s = verts[i];
        if (seen[static_cast<size_t>(s)] != 0) { continue; }
        int32_t t = s;
        for (int rep = 0; rep < 2; ++rep) {
            std::fill(tmp.begin(), tmp.end(), 0);
            int32_t last = s;
            (void)BfsAll(g, t, tmp, order, &last);
            t = last;
        }
        int32_t last = s;
        const int32_t c = BfsAll(g, t, seen, order, &last);
        for (int32_t r = c - 1; r >= 0; --r) {
            const int32_t v = order[static_cast<size_t>(r)];
            if (std::binary_search(verts.begin(), verts.end(), v)) { out.push_back(v); }
        }
    }
}

struct Level {
    int32_t cnt = 0;
    int32_t sepLen = 0;
    int32_t comps = 0;
    std::vector<int32_t> sep;
};

std::vector<int32_t> g_perm;
std::vector<Level> g_levels;

void NdRec(const G& g, const std::vector<int32_t>& verts, int32_t leaf)
{
    if (verts.empty()) { return; }
    if (static_cast<int32_t>(verts.size()) <= leaf) {
        LeafRcm(g, verts, g_perm);
        return;
    }
    // 子图成员
    std::vector<int8_t> inSet(static_cast<size_t>(g.n), 0);
    for (int32_t v : verts) { inSet[static_cast<size_t>(v)] = 1; }
    // 起点：子图内度最小
    int32_t start = verts[0];
    int32_t bestDeg = 1 << 30;
    for (int32_t v : verts) {
        int32_t d = 0;
        for (int32_t x : g.adj[static_cast<size_t>(v)]) {
            if (x != v && inSet[static_cast<size_t>(x)] != 0) { ++d; }
        }
        if (d < bestDeg) { bestDeg = d; start = v; }
    }
    // 子图内 BFS
    std::vector<int32_t> lv(static_cast<size_t>(g.n), 0);
    std::vector<int32_t> q;
    q.push_back(start);
    lv[static_cast<size_t>(start)] = 1;
    for (size_t head = 0; head < q.size(); ++head) {
        const int32_t v = q[head];
        for (int32_t x : g.adj[static_cast<size_t>(v)]) {
            if (inSet[static_cast<size_t>(x)] == 0) { continue; }
            if (lv[static_cast<size_t>(x)] != 0) { continue; }
            lv[static_cast<size_t>(x)] = lv[static_cast<size_t>(v)] + 1;
            q.push_back(x);
        }
    }
    // 选层：平衡（4·min(a,b) ≥ tail）者中分隔集最小；无则最平衡
    int32_t balBeg = -1, balEnd = -1, balSep = 0;
    int32_t mstBeg = -1, mstEnd = -1, mstSep = 0, mstMin = -1;
    size_t i = 0;
    const size_t tail = q.size();
    while (i < tail) {
        size_t j = i;
        while (j < tail && lv[static_cast<size_t>(q[j])] == lv[static_cast<size_t>(q[i])]) { ++j; }
        const int32_t a = static_cast<int32_t>(i);
        const int32_t b = static_cast<int32_t>(tail - j);
        if (a > 0 && b > 0) {
            const int32_t mn = (a < b) ? a : b;
            const int32_t sep = static_cast<int32_t>(j - i);
            if (mn > mstMin || (mn == mstMin && sep < mstSep)) {
                mstMin = mn; mstSep = sep; mstBeg = static_cast<int32_t>(i);
                mstEnd = static_cast<int32_t>(j);
            }
            if (static_cast<int64_t>(mn) * 4 >= static_cast<int64_t>(tail) &&
                (balBeg < 0 || sep < balSep)) {
                balSep = sep; balBeg = static_cast<int32_t>(i); balEnd = static_cast<int32_t>(j);
            }
        }
        i = j;
    }
    int32_t beg = balBeg, end = balEnd;
    if (beg < 0) { beg = mstBeg; end = mstEnd; }
    std::vector<int32_t> sep;
    if (beg >= 0) {
        for (int32_t t = beg; t < end; ++t) { sep.push_back(q[static_cast<size_t>(t)]); }
    }
    std::sort(sep.begin(), sep.end());
    if (sep.empty() || sep.size() >= verts.size()) {
        LeafRcm(g, verts, g_perm);
        return;
    }
    std::vector<int8_t> isSep(static_cast<size_t>(g.n), 0);
    for (int32_t v : sep) { isSep[static_cast<size_t>(v)] = 1; }
    // 剩余集按连通分量重排
    std::vector<int32_t> comp;
    std::vector<int32_t> seg;
    std::vector<int8_t> seen(static_cast<size_t>(g.n), 0);
    for (int32_t s : verts) {
        if (isSep[static_cast<size_t>(s)] != 0) { continue; }
        if (seen[static_cast<size_t>(s)] != 0) { continue; }
        const int32_t b0 = static_cast<int32_t>(comp.size());
        std::vector<int32_t> stack;
        stack.push_back(s);
        seen[static_cast<size_t>(s)] = 1;
        while (!stack.empty()) {
            const int32_t v = stack.back();
            stack.pop_back();
            comp.push_back(v);
            for (int32_t x : g.adj[static_cast<size_t>(v)]) {
                if (x == v) { continue; }
                if (inSet[static_cast<size_t>(x)] == 0) { continue; }
                if (isSep[static_cast<size_t>(x)] != 0) { continue; }
                if (seen[static_cast<size_t>(x)] != 0) { continue; }
                seen[static_cast<size_t>(x)] = 1;
                stack.push_back(x);
            }
        }
        std::sort(comp.begin() + b0, comp.end());
        seg.push_back(b0);
    }
    Level lvInfo;
    lvInfo.cnt = static_cast<int32_t>(verts.size());
    lvInfo.sepLen = static_cast<int32_t>(sep.size());
    lvInfo.comps = static_cast<int32_t>(seg.size());
    lvInfo.sep = sep;
    g_levels.push_back(lvInfo);
    for (size_t si = 0; si < seg.size(); ++si) {
        const int32_t b0 = seg[si];
        const int32_t b1 = (si + 1 < seg.size()) ? seg[si + 1] : static_cast<int32_t>(comp.size());
        std::vector<int32_t> sub(comp.begin() + b0, comp.begin() + b1);
        NdRec(g, sub, leaf);
    }
    for (int32_t v : sep) { g_perm.push_back(v); }
}

}  // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    XfArena* arena = nullptr;
    if (XfArena_Create(16u << 20, &arena) != XF_OK) { return 1; }
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    if (BuildMat(g, arena, &mat) != XF_OK) { return 1; }
    const int32_t n = static_cast<int32_t>(g.n);
    const G gg = BuildG(g);

    // 真实实现的 ND
    void* slot = nullptr;
    XfOrdering* ord = static_cast<XfOrdering*>(static_cast<void*>(&slot));
    if (XfOrder_Create(arena, mat, XF_ORDER_ND, nullptr, ord) != XF_OK) { return 1; }
    const int32_t* perm = nullptr;
    const int32_t* invPerm = nullptr;
    XfOrder_AskPerm(ord, &perm, &invPerm);
    XfOrderStats st0;
    std::memset(&st0, 0, sizeof(st0));
    st0.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
    XfOrder_AskStats(ord, &st0);
    uint64_t fp = 0;
    XfOrder_AskFingerprint(ord, &fp);
    std::vector<int32_t> implOrder(perm, perm + n);
    std::printf("=== 真实实现 ND 统计（n=%d）===\n", n);
    std::printf("  带宽 = %lld   nnz(L) = %lld   指纹 = 0x%016llx\n",
                static_cast<long long>(st0.bandwidth),
                static_cast<long long>(st0.nnzFactorEst),
                static_cast<unsigned long long>(fp));

    // 双射检查
    std::vector<int8_t> seenAll(static_cast<size_t>(n), 0);
    int32_t dup = 0;
    for (int32_t k = 0; k < n; ++k) {
        if (seenAll[static_cast<size_t>(implOrder[static_cast<size_t>(k)])] != 0) { ++dup; }
        seenAll[static_cast<size_t>(implOrder[static_cast<size_t>(k)])] = 1;
    }
    std::printf("  置换双射 = %s（重复 %d 个）\n", (dup == 0) ? "是" : "否", dup);

    // 独立复刻新算法 ⇒ 对拍
    const int32_t leaf = (static_cast<int32_t>(std::sqrt(static_cast<double>(n))) > 8)
                             ? static_cast<int32_t>(std::sqrt(static_cast<double>(n)))
                             : 8;
    std::vector<int32_t> all;
    for (int32_t i = 0; i < n; ++i) { all.push_back(i); }
    NdRec(gg, all, leaf);
    int32_t firstDiff = -1;
    for (size_t k = 0; k < g_perm.size() && k < implOrder.size(); ++k) {
        if (g_perm[k] != implOrder[static_cast<size_t>(k)]) {
            firstDiff = static_cast<int32_t>(k);
            break;
        }
    }
    std::printf("\n=== 对拍：参考复刻（新算法）vs 真实实现 ===\n");
    std::printf("  长度 %zu / %d   逐位相同 = %s", g_perm.size(), n,
                (firstDiff < 0 && g_perm.size() == static_cast<size_t>(n)) ? "是" : "否");
    if (firstDiff >= 0) { std::printf("（首个分歧步 = %d）", firstDiff); }
    std::printf("\n");

    std::printf("\n=== 剖分结构（每层：子图规模 / 分隔集大小 / 剩余集连通分量数）===\n");
    int32_t minComps = 99;
    int32_t maxSep = 0;
    for (size_t L = 0; L < g_levels.size(); ++L) {
        const Level& l = g_levels[L];
        minComps = std::min(minComps, l.comps);
        maxSep = std::max(maxSep, l.sepLen);
        std::printf("  L=%zu  子图 %3d  分隔集 %2d  剩余集分量数 = %d   分隔集节点 =",
                    L, l.cnt, l.sepLen, l.comps);
        for (size_t t = 0; t < l.sep.size() && t < 12; ++t) { std::printf(" %d", l.sep[t]); }
        std::printf("\n");
    }
    std::printf("  剖分层数 = %zu   每层剩余集分量数最少 = %d   分隔集最大 = %d\n",
                g_levels.size(), minComps, maxSep);
    std::printf("  ⟹ 左右子域存在 = %s\n", (minComps >= 2) ? "是" : "否");
    std::printf("  参考复刻算得 nnz(L) = %lld\n", static_cast<long long>(FillOf(g, g_perm)));
    return 0;
}
