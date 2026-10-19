/* nd_exp3.cpp — 临时试验（build/ 已 gitignore）
 * 最终候选算法（含优雅兜底 + 分量分裂）在多种网格规模上的表现，
 * 用于确定「分隔集选择准则 + 叶子阈值」两个参数。量测口径同 probe_nd.cpp。 */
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

// ── 候选算法（与将写入 Ordering.cpp 的实现同构）────────────────────────
struct Cfg {
    int32_t leaf = 8;
    int mode = 1;        // 0 = 最平衡层；1 = 平衡≥thr 的层里取最小分隔集
    double thr = 0.25;
};

struct Stat {
    int32_t levels = 0;
    int32_t minComps = 99;
    int32_t maxSep = 0;
    int32_t fallbacks = 0;
};

std::vector<int32_t> FindSepFinal(const G& g, const std::vector<int32_t>& verts,
                                  const Cfg& cfg, Stat* st)
{
    const int32_t cnt = static_cast<int32_t>(verts.size());
    std::vector<int8_t> inSet(static_cast<size_t>(g.n), 0);
    for (int32_t v : verts) { inSet[static_cast<size_t>(v)] = 1; }
    // 起点：子图内度最小者（平手取节点号小者）
    int32_t start = verts[0];
    int32_t bestDeg = 1 << 30;
    for (size_t i = 0; i < verts.size(); ++i) {
        const int32_t v = verts[i];
        int32_t d = 0;
        for (int32_t w : g.adj[static_cast<size_t>(v)]) {
            if (inSet[static_cast<size_t>(w)] != 0) { ++d; }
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
        for (int32_t w : g.adj[static_cast<size_t>(v)]) {
            if (inSet[static_cast<size_t>(w)] == 0) { continue; }
            if (lv[static_cast<size_t>(w)] != 0) { continue; }
            lv[static_cast<size_t>(w)] = lv[static_cast<size_t>(v)] + 1;
            q.push_back(w);
        }
    }
    int32_t bestI = -1, bestJ = -1;
    int64_t bestScore = 0;
    int32_t bestSep = 0;
    bool anyBalanced = false;
    size_t i = 0;
    while (i < q.size()) {
        size_t j = i;
        while (j < q.size() && lv[static_cast<size_t>(q[j])] == lv[static_cast<size_t>(q[i])]) { ++j; }
        const int64_t a = static_cast<int64_t>(i);
        const int64_t b = static_cast<int64_t>(q.size() - j);
        const int64_t sep = static_cast<int64_t>(j - i);
        if (a > 0 && b > 0) {
            const double bal = static_cast<double>(std::min(a, b)) / static_cast<double>(cnt);
            int64_t score = 0;
            bool take = false;
            if (cfg.mode == 0) {
                score = std::min(a, b);
                take = true;
            } else if (bal >= cfg.thr) {
                score = -sep;
                take = true;
                anyBalanced = true;
            }
            if (take && (bestI < 0 || score > bestScore ||
                         (score == bestScore && sep < bestSep))) {
                bestScore = score;
                bestSep = static_cast<int32_t>(sep);
                bestI = static_cast<int32_t>(i);
                bestJ = static_cast<int32_t>(j);
            }
        }
        i = j;
    }
    // 优雅兜底：无一层满足平衡约束 ⇒ 取「最平衡」层（min(a,b) 最大者）
    if (bestI < 0 || (cfg.mode == 1 && !anyBalanced)) {
        int64_t bestBal = -1;
        i = 0;
        while (i < q.size()) {
            size_t j = i;
            while (j < q.size() && lv[static_cast<size_t>(q[j])] == lv[static_cast<size_t>(q[i])]) { ++j; }
            const int64_t a = static_cast<int64_t>(i);
            const int64_t b = static_cast<int64_t>(q.size() - j);
            const int64_t sep = static_cast<int64_t>(j - i);
            if (a > 0 && b > 0) {
                const int64_t bal = std::min(a, b);
                if (bal > bestBal || (bal == bestBal && sep < bestSep)) {
                    bestBal = bal;
                    bestSep = static_cast<int32_t>(sep);
                    bestI = static_cast<int32_t>(i);
                    bestJ = static_cast<int32_t>(j);
                }
            }
            i = j;
        }
        if (st != nullptr) { st->fallbacks += 1; }
    }
    std::vector<int32_t> sep;
    if (bestI >= 0) {
        for (int32_t t = bestI; t < bestJ; ++t) { sep.push_back(q[static_cast<size_t>(t)]); }
    }
    return sep;
}

void NdRec(const G& g, const std::vector<int32_t>& verts, std::vector<int32_t>& out,
           const Cfg& cfg, Stat* st)
{
    if (verts.empty()) { return; }
    if (static_cast<int32_t>(verts.size()) <= cfg.leaf) {
        LeafRcm(g, verts, out);
        return;
    }
    const std::vector<int32_t> sep = FindSepFinal(g, verts, cfg, st);
    if (sep.empty() || sep.size() >= verts.size()) {
        LeafRcm(g, verts, out);
        return;
    }
    std::vector<int8_t> isSep(static_cast<size_t>(g.n), 0);
    for (int32_t v : sep) { isSep[static_cast<size_t>(v)] = 1; }
    std::vector<int32_t> rest;
    for (int32_t v : verts) {
        if (isSep[static_cast<size_t>(v)] == 0) { rest.push_back(v); }
    }
    // 剩余集按连通分量切成连续段
    std::vector<int8_t> inRest(static_cast<size_t>(g.n), 0);
    for (int32_t v : rest) { inRest[static_cast<size_t>(v)] = 1; }
    std::vector<int8_t> seen(static_cast<size_t>(g.n), 0);
    std::vector<int32_t> comp;
    std::vector<std::pair<int32_t, int32_t> > ranges;
    for (size_t i = 0; i < rest.size(); ++i) {
        const int32_t s = rest[i];
        if (seen[static_cast<size_t>(s)] != 0) { continue; }
        const int32_t begin = static_cast<int32_t>(comp.size());
        std::vector<int32_t> stack;
        stack.push_back(s);
        seen[static_cast<size_t>(s)] = 1;
        while (!stack.empty()) {
            const int32_t v = stack.back();
            stack.pop_back();
            comp.push_back(v);
            for (int32_t w : g.adj[static_cast<size_t>(v)]) {
                if (w == v) { continue; }
                if (inRest[static_cast<size_t>(w)] == 0) { continue; }
                if (seen[static_cast<size_t>(w)] != 0) { continue; }
                seen[static_cast<size_t>(w)] = 1;
                stack.push_back(w);
            }
        }
        std::sort(comp.begin() + begin, comp.end());
        ranges.push_back(std::pair<int32_t, int32_t>(begin, static_cast<int32_t>(comp.size())));
    }
    st->levels += 1;
    st->minComps = std::min(st->minComps, static_cast<int32_t>(ranges.size()));
    st->maxSep = std::max(st->maxSep, static_cast<int32_t>(sep.size()));
    for (const std::pair<int32_t, int32_t>& r : ranges) {
        std::vector<int32_t> sub(comp.begin() + r.first, comp.begin() + r.second);
        NdRec(g, sub, out, cfg, st);
    }
    for (int32_t v : sep) { out.push_back(v); }
}

}  // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    XfArena* arena = nullptr;
    if (XfArena_Create(256u << 20, &arena) != XF_OK) { return 1; }
    const int32_t sizes[] = {8, 10, 12, 16, 20};
    for (int32_t k : sizes) {
        const Grid g = MakeGrid(k);
        XfMat mat = XF_HANDLE_NULL;
        if (BuildMat(g, arena, &mat) != XF_OK) { return 1; }
        const int32_t n = static_cast<int32_t>(g.n);
        const G gg = BuildG(g);
        std::vector<int32_t> nat(static_cast<size_t>(n));
        for (int32_t i = 0; i < n; ++i) { nat[static_cast<size_t>(i)] = i; }
        std::vector<int32_t> rcm;
        LeafRcm(gg, nat, rcm);
        std::printf("=== 网格 %dx%d (n=%d)：自然序 nnz(L)=%lld  RCM nnz(L)=%lld ===\n",
                    k, k, n, static_cast<long long>(FillOf(g, nat)),
                    static_cast<long long>(FillOf(g, rcm)));
        const int32_t leaves[] = {8, 10, 12, 15, 16, 24};
        const double thrs[] = {0.20, 0.25, 0.30, 0.35};
        for (int32_t md = 0; md <= 1; ++md) {
            for (int32_t lm : leaves) {
                std::printf("  模式%d 叶子%2d :", md, lm);
                for (double thr : thrs) {
                    Cfg cfg;
                    cfg.leaf = lm; cfg.mode = md; cfg.thr = thr;
                    std::vector<int32_t> all;
                    for (int32_t i = 0; i < n; ++i) { all.push_back(i); }
                    std::vector<int32_t> out;
                    Stat st;
                    NdRec(gg, all, out, cfg, &st);
                    std::printf(" thr%.2f=%5lld(lv%d)", thr,
                                static_cast<long long>(FillOf(g, out)), st.levels);
                }
                std::printf("\n");
            }
        }
        XfMat_Destroy(mat);
    }
    return 0;
}
