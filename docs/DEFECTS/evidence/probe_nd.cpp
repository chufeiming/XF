/*==============================================================================
 *  probe_nd.cpp — ND（嵌套剖分）编号策略的**决定性探针**（临时文件，build/ 已 gitignore）
 *----------------------------------------------------------------------------
 *  目的（对标 D-02-f 疑点：「ND 是否*顺序编号*导致带宽退化到 ≈n」）：
 *    ① 矩阵**与测试完全同款**：直接 `#include "wip-linalg/TestSparse.cpp"`
 *       （把它的 main 改名）⇒ 探针**不可能**避开测试的触发条件；
 *    ② 取**真实实现**的 ND 消元序（XfOrder_Create(XF_ORDER_ND)）；
 *    ③ **独立复刻** ND 的层级结构（参考实现，与实现不共享代码路径）并**对拍**
 *       （参考序 vs 实现序必须逐位相同 ⇒ 结构模型可信）；
 *    ④ 输出：前 40 个消元节点（标注类别）、各分隔层的**编号区间**、分隔后剩余
 *       集合的**连通分量**（即「左/右子域」到底存不存在）、**带宽最大贡献边**；
 *    ⑤ 反事实对照：同一矩阵上「教科书式二分剖分」的
 *       **顺序编号** vs **按层并行编号** 的带宽差 —— 回答「96 是理论属性还是缺陷」。
 *============================================================================*/
#define main XfTestSparseMain
#include "wip-linalg/TestSparse.cpp"
#undef main

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

extern "C" {
XfStatus XfCsr_SymbolicAnalyze(const int64_t* rowPtr, const int32_t* colIdx,
                               int64_t n, const int32_t* p, int32_t symmetric,
                               int32_t* etree, int32_t* colCount, int64_t* nnzL);
}

/// 精确 nnz(L)：走 `XfCsr_SymbolicAnalyze`（与实现同口径）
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

// ── 参考图：与实现内部 SymGraph 同形（**含对角自环**）────────────────────
struct SepTrace {
    int32_t cnt = 0;
    int32_t start = -1;
    int32_t bestLayer = -1;
    int32_t bestSize = -1;
    int32_t sepLen = 0;
    std::vector<int32_t> sep;
};

struct RefGraph {
    int32_t n = 0;
    std::vector<std::vector<int32_t> > adj;    // 含自环，升序去重
    std::vector<int8_t>  isSep;
    std::vector<int32_t> perm;                 // perm[k] = 第 k 个被消元节点
    std::vector<int32_t> levelOf;              // 分隔层号（0 = 根层）；叶子 = -1
    std::vector<std::vector<int32_t> > sepOfLevel;
    std::vector<std::vector<int32_t> > restOfLevel;
    std::vector<int32_t> leafVerts;
    std::vector<SepTrace> trace;
};

RefGraph BuildRefGraph(const Grid& g)
{
    RefGraph rg;
    rg.n = static_cast<int32_t>(g.n);
    rg.adj.assign(static_cast<size_t>(rg.n), std::vector<int32_t>());
    for (int64_t r = 0; r < g.n; ++r) {
        for (int64_t k = g.rowPtr[static_cast<size_t>(r)];
             k < g.rowPtr[static_cast<size_t>(r) + 1]; ++k) {
            const int32_t c = g.colIdx[static_cast<size_t>(k)];
            rg.adj[static_cast<size_t>(r)].push_back(c);
            if (c != static_cast<int32_t>(r)) {
                rg.adj[static_cast<size_t>(c)].push_back(static_cast<int32_t>(r));
            }
        }
    }
    for (int32_t i = 0; i < rg.n; ++i) {
        std::vector<int32_t>& a = rg.adj[static_cast<size_t>(i)];
        std::sort(a.begin(), a.end());
        a.erase(std::unique(a.begin(), a.end()), a.end());
    }
    rg.isSep.assign(static_cast<size_t>(rg.n), 0);
    rg.levelOf.assign(static_cast<size_t>(rg.n), -1);
    return rg;
}

/// BFS 访问序（邻居按节点号升序 ⇒ 访问序唯一），与实现 `BfsOrder` 同口径
int32_t RefBfs(const RefGraph& g, int32_t start, std::vector<int8_t>& seen,
               std::vector<int32_t>& order, int32_t* lastVisited)
{
    std::vector<int32_t> queue;
    queue.reserve(static_cast<size_t>(g.n));
    order.clear();
    queue.push_back(start);
    seen[static_cast<size_t>(start)] = 1;
    size_t head = 0;
    while (head < queue.size()) {
        const int32_t v = queue[static_cast<size_t>(head++)];
        order.push_back(v);
        const std::vector<int32_t>& row = g.adj[static_cast<size_t>(v)];
        for (size_t t = 0; t < row.size(); ++t) {
            const int32_t w = row[t];
            if (seen[static_cast<size_t>(w)] == 0) {
                seen[static_cast<size_t>(w)] = 1;
                queue.push_back(w);
            }
        }
    }
    *lastVisited = order[order.size() - 1];
    return static_cast<int32_t>(order.size());
}

/// 分隔集：BFS 层结构中顶点边界最小的一层（平手取层号小者）
void RefFindSep(RefGraph& g, const std::vector<int32_t>& verts, std::vector<int32_t>& sepOut,
                int32_t level)
{
    (void)level;
    SepTrace tr;
    tr.cnt = static_cast<int32_t>(verts.size());
    int32_t start = verts[0];
    int32_t bestDeg = static_cast<int32_t>(g.adj[static_cast<size_t>(verts[0])].size());
    for (size_t i = 1; i < verts.size(); ++i) {
        const int32_t d = static_cast<int32_t>(g.adj[static_cast<size_t>(verts[i])].size());
        if (d < bestDeg) { bestDeg = d; start = verts[i]; }
    }
    std::vector<int32_t> lv(static_cast<size_t>(g.n), 0);
    std::vector<int32_t> queue;
    queue.reserve(static_cast<size_t>(g.n));
    queue.push_back(start);
    lv[static_cast<size_t>(start)] = 1;
    int32_t maxLv = 1;
    size_t head = 0;
    while (head < queue.size()) {
        const int32_t v = queue[static_cast<size_t>(head++)];
        const std::vector<int32_t>& row = g.adj[static_cast<size_t>(v)];
        for (size_t t = 0; t < row.size(); ++t) {
            const int32_t w = row[t];
            if (lv[static_cast<size_t>(w)] == 0) {
                lv[static_cast<size_t>(w)] = lv[static_cast<size_t>(v)] + 1;
                if (lv[static_cast<size_t>(w)] > maxLv) { maxLv = lv[static_cast<size_t>(w)]; }
                queue.push_back(w);
            }
        }
    }
    int32_t bestLayer = 1;
    int32_t bestSize = g.n + 1;
    std::vector<int8_t> touched(static_cast<size_t>(g.n), 0);
    for (int32_t L = 1; L <= maxLv; ++L) {
        std::fill(touched.begin(), touched.end(), 0);
        int32_t size = 0;
        for (size_t i = 0; i < queue.size(); ++i) {
            const int32_t v = queue[i];
            if (lv[static_cast<size_t>(v)] != L) { continue; }
            const std::vector<int32_t>& row = g.adj[static_cast<size_t>(v)];
            for (size_t t = 0; t < row.size(); ++t) {
                const int32_t w = row[t];
                if (touched[static_cast<size_t>(w)] == 0) {
                    touched[static_cast<size_t>(w)] = 1;
                    ++size;
                }
            }
        }
        if (size < bestSize) { bestSize = size; bestLayer = L; }
    }
    sepOut.clear();
    for (size_t i = 0; i < queue.size(); ++i) {
        const int32_t v = queue[i];
        if (lv[static_cast<size_t>(v)] != bestLayer) { continue; }
        if (g.isSep[static_cast<size_t>(v)] != 0) { continue; }
        if (!std::binary_search(verts.begin(), verts.end(), v)) { continue; }
        g.isSep[static_cast<size_t>(v)] = 1;
        sepOut.push_back(v);
    }
    std::sort(sepOut.begin(), sepOut.end());
    tr.start = start;
    tr.bestLayer = bestLayer;
    tr.bestSize = bestSize;
    tr.sepLen = static_cast<int32_t>(sepOut.size());
    tr.sep = sepOut;
    g.trace.push_back(tr);
}

/// 叶子：子图 RCM（与实现 `LeafRcm` 同口径：BFS 走整张图，输出时过滤到本子图）
void RefLeafRcm(const RefGraph& g, const std::vector<int32_t>& verts, std::vector<int32_t>& p)
{
    const int32_t cnt = static_cast<int32_t>(verts.size());
    std::vector<int8_t> seen(static_cast<size_t>(g.n), 0);
    std::vector<int8_t> tmp(static_cast<size_t>(g.n), 0);
    std::vector<int32_t> order;
    for (int32_t s = 0; s < cnt; ++s) {
        if (seen[static_cast<size_t>(s)] != 0) { continue; }
        int32_t t = s;
        for (int32_t rep = 0; rep < 2; ++rep) {
            std::fill(tmp.begin(), tmp.end(), 0);
            int32_t last = s;
            (void)RefBfs(g, t, tmp, order, &last);
            t = last;
        }
        int32_t c = 0;
        (void)RefBfs(g, t, seen, order, &c);
        for (int32_t r = c - 1; r >= 0; --r) {
            const int32_t v = order[static_cast<size_t>(r)];
            if (std::binary_search(verts.begin(), verts.end(), v)) { p.push_back(v); }
        }
    }
}

/// ND 递归体（与实现 `NdRec` 同口径：先递归剩余集，**分隔集最后**消元）
void RefNdRec(RefGraph& g, const std::vector<int32_t>& verts, int32_t leaf, int32_t level)
{
    const int32_t cnt = static_cast<int32_t>(verts.size());
    if (cnt <= 0) { return; }
    if (cnt <= leaf) {
        const size_t before = g.perm.size();
        RefLeafRcm(g, verts, g.perm);
        for (size_t i = before; i < g.perm.size(); ++i) { g.leafVerts.push_back(g.perm[i]); }
        return;
    }
    std::vector<int32_t> sep;
    RefFindSep(g, verts, sep, level);
    if (sep.empty() || static_cast<int32_t>(sep.size()) >= cnt) {
        const size_t before = g.perm.size();
        RefLeafRcm(g, verts, g.perm);
        for (size_t i = before; i < g.perm.size(); ++i) { g.leafVerts.push_back(g.perm[i]); }
        return;
    }
    std::vector<int32_t> rest;
    for (size_t i = 0; i < verts.size(); ++i) {
        if (g.isSep[static_cast<size_t>(verts[i])] == 0) { rest.push_back(verts[i]); }
    }
    g.sepOfLevel[static_cast<size_t>(level)] = sep;
    g.restOfLevel[static_cast<size_t>(level)] = rest;
    RefNdRec(g, rest, leaf, level + 1);
    for (size_t i = 0; i < sep.size(); ++i) {
        g.perm.push_back(sep[i]);
        g.levelOf[static_cast<size_t>(sep[i])] = level;
    }
}

/// 剩余集的连通分量（**子域**判定；自环不影响连通性）
std::vector<std::vector<int32_t> > Components(const RefGraph& g,
                                              const std::vector<int32_t>& verts)
{
    std::vector<int8_t> inSet(static_cast<size_t>(g.n), 0);
    for (size_t i = 0; i < verts.size(); ++i) { inSet[static_cast<size_t>(verts[i])] = 1; }
    std::vector<int8_t> seen(static_cast<size_t>(g.n), 0);
    std::vector<std::vector<int32_t> > comps;
    for (size_t i = 0; i < verts.size(); ++i) {
        const int32_t s = verts[i];
        if (seen[static_cast<size_t>(s)] != 0) { continue; }
        std::vector<int32_t> comp;
        std::vector<int32_t> stack;
        stack.push_back(s);
        seen[static_cast<size_t>(s)] = 1;
        while (!stack.empty()) {
            const int32_t v = stack.back();
            stack.pop_back();
            comp.push_back(v);
            const std::vector<int32_t>& row = g.adj[static_cast<size_t>(v)];
            for (size_t t = 0; t < row.size(); ++t) {
                const int32_t w = row[t];
                if (w == v) { continue; }
                if (inSet[static_cast<size_t>(w)] == 0) { continue; }
                if (seen[static_cast<size_t>(w)] != 0) { continue; }
                seen[static_cast<size_t>(w)] = 1;
                stack.push_back(w);
            }
        }
        std::sort(comp.begin(), comp.end());
        comps.push_back(comp);
    }
    return comps;
}

/// 带宽：max |new(i) − new(j)|（与 `XfCsr_BandwidthOf` 同口径），并返回最大贡献边
int64_t BandwidthOf(const RefGraph& g, const std::vector<int32_t>& order,
                    int32_t* argA, int32_t* argB)
{
    std::vector<int32_t> inv(static_cast<size_t>(g.n), 0);
    for (int32_t k = 0; k < g.n; ++k) {
        inv[static_cast<size_t>(order[static_cast<size_t>(k)])] = k;
    }
    int64_t bw = 0;
    for (int32_t i = 0; i < g.n; ++i) {
        const std::vector<int32_t>& row = g.adj[static_cast<size_t>(i)];
        for (size_t t = 0; t < row.size(); ++t) {
            const int32_t j = row[t];
            if (j <= i) { continue; }
            const int64_t d = std::abs(static_cast<int64_t>(inv[static_cast<size_t>(i)]) -
                                       static_cast<int64_t>(inv[static_cast<size_t>(j)]));
            if (d > bw) { bw = d; *argA = i; *argB = j; }
        }
    }
    return bw;
}

// ── 反事实对照：教科书式**二分剖分**（几何切分）+ 两种编号策略 ───────────
struct BisTree {
    std::vector<std::vector<int32_t> > verts;
    std::vector<std::vector<int32_t> > sep;
    std::vector<int32_t> left;
    std::vector<int32_t> right;
    std::vector<int32_t> depth;
    int32_t maxDepth = 0;
};

int32_t BisBuild(int32_t k, int32_t i0, int32_t i1, int32_t j0, int32_t j1,
                 int32_t depth, BisTree& t)
{
    const int32_t id = static_cast<int32_t>(t.verts.size());
    std::vector<int32_t> vs;
    for (int32_t j = j0; j <= j1; ++j) {
        for (int32_t i = i0; i <= i1; ++i) { vs.push_back(j * k + i); }
    }
    t.verts.push_back(vs);
    t.sep.push_back(std::vector<int32_t>());
    t.left.push_back(-1);
    t.right.push_back(-1);
    t.depth.push_back(depth);
    if (depth > t.maxDepth) { t.maxDepth = depth; }
    const int32_t ni = i1 - i0 + 1;
    const int32_t nj = j1 - j0 + 1;
    if (ni * nj <= 8) { return id; }
    std::vector<int32_t> L, R, S;
    int32_t li0 = i0, li1 = i1, lj0 = j0, lj1 = j1;
    int32_t ri0 = i0, ri1 = i1, rj0 = j0, rj1 = j1;
    if (ni >= nj) {
        const int32_t mid = i0 + ni / 2;
        for (int32_t j = j0; j <= j1; ++j) {
            for (int32_t i = i0; i <= i1; ++i) {
                if (i < mid) { L.push_back(j * k + i); }
                else if (i == mid) { S.push_back(j * k + i); }
                else { R.push_back(j * k + i); }
            }
        }
        li1 = mid - 1;
        ri0 = mid + 1;
    } else {
        const int32_t mid = j0 + nj / 2;
        for (int32_t j = j0; j <= j1; ++j) {
            for (int32_t i = i0; i <= i1; ++i) {
                if (j < mid) { L.push_back(j * k + i); }
                else if (j == mid) { S.push_back(j * k + i); }
                else { R.push_back(j * k + i); }
            }
        }
        lj1 = mid - 1;
        rj0 = mid + 1;
    }
    t.sep[static_cast<size_t>(id)] = S;
    const int32_t l = BisBuild(k, li0, li1, lj0, lj1, depth + 1, t);
    const int32_t r = BisBuild(k, ri0, ri1, rj0, rj1, depth + 1, t);
    t.left[static_cast<size_t>(id)] = l;
    t.right[static_cast<size_t>(id)] = r;
    return id;
}

/// 顺序编号（经典 ND：左子树 ++ 右子树 ++ 分隔集，分隔集最后消元）
void BisEmitSeq(const BisTree& t, int32_t node, std::vector<int32_t>& out)
{
    if (t.left[static_cast<size_t>(node)] < 0) {
        const std::vector<int32_t>& vs = t.verts[static_cast<size_t>(node)];
        for (size_t i = 0; i < vs.size(); ++i) { out.push_back(vs[i]); }
        return;
    }
    BisEmitSeq(t, t.left[static_cast<size_t>(node)], out);
    BisEmitSeq(t, t.right[static_cast<size_t>(node)], out);
    const std::vector<int32_t>& s = t.sep[static_cast<size_t>(node)];
    for (size_t i = 0; i < s.size(); ++i) { out.push_back(s[i]); }
}

/// 按层并行编号：两侧子域**同层交错**（层深者先消元；根分隔集最后）
/// 层号定义：depth(v) = 消元它的分隔集所在子树节点的深度；叶子节点 depth = maxDepth+1
void BisEmitParallel(const BisTree& t, std::vector<int32_t>& out)
{
    int32_t n = 0;
    for (size_t i = 0; i < t.verts.size(); ++i) {
        const std::vector<int32_t>& vs = t.verts[i];
        for (size_t j = 0; j < vs.size(); ++j) {
            if (vs[j] + 1 > n) { n = vs[j] + 1; }
        }
    }
    std::vector<int32_t> depthOf(static_cast<size_t>(n), -1);
    std::vector<int32_t> sideOf(static_cast<size_t>(n), 0);
    struct Frame { int32_t node; int32_t side; int32_t depth; };
    std::vector<Frame> st;
    st.push_back(Frame{0, 0, 0});
    while (!st.empty()) {
        const Frame f = st.back();
        st.pop_back();
        if (f.node == 0) {                       // 根：分隔集最后消元，两侧 side = 0/1
            const std::vector<int32_t>& s = t.sep[0];
            for (size_t i = 0; i < s.size(); ++i) {
                depthOf[static_cast<size_t>(s[i])] = 0;
                sideOf[static_cast<size_t>(s[i])] = 0;
            }
            st.push_back(Frame{t.left[0], 0, 1});
            st.push_back(Frame{t.right[0], 1, 1});
            continue;
        }
        if (t.left[static_cast<size_t>(f.node)] < 0) {   // 叶子：最先消元
            const std::vector<int32_t>& vs = t.verts[static_cast<size_t>(f.node)];
            for (size_t i = 0; i < vs.size(); ++i) {
                depthOf[static_cast<size_t>(vs[i])] = t.maxDepth + 1;
                sideOf[static_cast<size_t>(vs[i])] = f.side;
            }
            continue;
        }
        const std::vector<int32_t>& s = t.sep[static_cast<size_t>(f.node)];
        for (size_t i = 0; i < s.size(); ++i) {
            depthOf[static_cast<size_t>(s[i])] = f.depth;
            sideOf[static_cast<size_t>(s[i])] = f.side;
        }
        st.push_back(Frame{t.left[static_cast<size_t>(f.node)], f.side, f.depth + 1});
        st.push_back(Frame{t.right[static_cast<size_t>(f.node)], f.side, f.depth + 1});
    }
    // 逐层输出：同层左右两侧交错
    const int32_t maxL = t.maxDepth + 1;
    for (int32_t d = maxL; d >= 0; --d) {
        std::vector<int32_t> a;
        std::vector<int32_t> b;
        for (int32_t v = 0; v < n; ++v) {
            if (depthOf[static_cast<size_t>(v)] != d) { continue; }
            if (sideOf[static_cast<size_t>(v)] == 0) { a.push_back(v); }
            else { b.push_back(v); }
        }
        const size_t m = std::max(a.size(), b.size());
        for (size_t i = 0; i < m; ++i) {
            if (i < a.size()) { out.push_back(a[i]); }
            if (i < b.size()) { out.push_back(b[i]); }
        }
    }
}

}  // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);

    // ── ① 与测试完全同款的矩阵（10×10 五点 Laplacian，n=100）───────────────
    XfArena* arena = nullptr;
    if (XfArena_Create(16u << 20, &arena) != XF_OK) {
        std::printf("Arena 创建失败\n");
        return 1;
    }
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    if (BuildMat(g, arena, &mat) != XF_OK) {
        std::printf("矩阵创建失败\n");
        return 1;
    }
    const int32_t n = static_cast<int32_t>(g.n);

    // ── ② 真实实现的 ND 消元序 ────────────────────────────────────────────
    void* slot = nullptr;
    XfOrdering* ord = static_cast<XfOrdering*>(static_cast<void*>(&slot));
    if (XfOrder_Create(arena, mat, XF_ORDER_ND, nullptr, ord) != XF_OK) {
        std::printf("ND 创建失败\n");
        return 1;
    }
    const int32_t* perm = nullptr;
    const int32_t* invPerm = nullptr;
    XfOrder_AskPerm(ord, &perm, &invPerm);
    std::vector<int32_t> implOrder(perm, perm + n);
    XfOrderStats st0;
    std::memset(&st0, 0, sizeof(st0));
    st0.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
    XfOrder_AskStats(ord, &st0);
    uint64_t fp = 0;
    XfOrder_AskFingerprint(ord, &fp);
    std::printf("=== 真实实现 ND 的统计（n=%d）===\n", n);
    std::printf("  带宽 = %lld   nnz(L) = %lld   自然序带宽 = %lld   指纹 = 0x%016llx\n",
                static_cast<long long>(st0.bandwidth),
                static_cast<long long>(st0.nnzFactorEst),
                static_cast<long long>(st0.bandwidthNat),
                static_cast<unsigned long long>(fp));

    // ── ③ 参考实现：独立复刻 ND 的层级结构并对拍 ────────────────────────
    RefGraph rg = BuildRefGraph(g);
    rg.sepOfLevel.assign(static_cast<size_t>(n), std::vector<int32_t>());
    rg.restOfLevel.assign(static_cast<size_t>(n), std::vector<int32_t>());
    std::vector<int32_t> allVerts;
    for (int32_t i = 0; i < n; ++i) { allVerts.push_back(i); }
    const int32_t rootSize = static_cast<int32_t>(std::sqrt(static_cast<double>(n)) * 1.5);
    const int32_t leaf = (rootSize > 24) ? rootSize : 24;
    RefNdRec(rg, allVerts, leaf, 0);

    int32_t firstDiff = -1;
    for (int32_t k = 0; k < n; ++k) {
        if (rg.perm[static_cast<size_t>(k)] != implOrder[static_cast<size_t>(k)]) {
            firstDiff = k;
            break;
        }
    }
    std::printf("\n=== 对拍：参考实现（独立复刻 ND 层级）vs 真实实现 ===\n");
    std::printf("  逐位相同 = %s", (firstDiff < 0) ? "是" : "否");
    if (firstDiff >= 0) {
        std::printf("（首个分歧步 = %d：参考 = %d，实现 = %d）", firstDiff,
                    rg.perm[static_cast<size_t>(firstDiff)],
                    implOrder[static_cast<size_t>(firstDiff)]);
    }
    std::printf("\n");

    int32_t levels = 0;
    int32_t maxSep = 0;
    int32_t sumSep = 0;
    int32_t maxComp = 0;
    for (int32_t L = 0; L < n; ++L) {
        if (rg.sepOfLevel[static_cast<size_t>(L)].empty()) { continue; }
        ++levels;
        maxSep = std::max(maxSep, static_cast<int32_t>(rg.sepOfLevel[static_cast<size_t>(L)].size()));
        sumSep += static_cast<int32_t>(rg.sepOfLevel[static_cast<size_t>(L)].size());
        const std::vector<std::vector<int32_t> > comps =
            Components(rg, rg.restOfLevel[static_cast<size_t>(L)]);
        maxComp = std::max(maxComp, static_cast<int32_t>(comps.size()));
    }
    std::printf("  递归层数 = %d   叶子节点数 = %d\n", levels,
                static_cast<int32_t>(rg.leafVerts.size()));
    std::printf("  每层分隔集大小：最大 %d、平均 %.2f   每层剩余集的连通分量数：最大 %d\n",
                maxSep, static_cast<double>(sumSep) / static_cast<double>(levels), maxComp);

    // 编号映射：newIdx[old] = 新编号
    std::vector<int32_t> newIdx(static_cast<size_t>(n), -1);
    for (int32_t k = 0; k < n; ++k) {
        newIdx[static_cast<size_t>(implOrder[static_cast<size_t>(k)])] = k;
    }

    // ── ④ 前 40 个消元节点（标注类别）────────────────────────────────────
    std::printf("\n=== ND 消元序的前 40 个节点（列 = 新编号）===\n");
    std::printf("  新编号  节点  (i,j)  类别\n");
    for (int32_t k = 0; k < 40; ++k) {
        const int32_t id = implOrder[static_cast<size_t>(k)];
        const int32_t i = id % g.k;
        const int32_t j = id / g.k;
        const int32_t lv = rg.levelOf[static_cast<size_t>(id)];
        char label[48];
        if (lv < 0) {
            std::snprintf(label, sizeof(label), "叶子(子图RCM)");
        } else {
            std::snprintf(label, sizeof(label), "分隔层 L=%d", lv);
        }
        std::printf("  %5d  %4d  (%2d,%2d)  %s\n", k, id, i, j, label);
    }

    // ── ④b 各分隔层的编号区间 + 剩余集的连通分量（=「左/右子域」）────────
    std::printf("\n=== FindSeparator 逐次调用轨迹（参考实现，复刻实现逻辑）===\n");
    std::printf("  子图规模  起点  最佳层  该层边界大小  分隔集(节点)  分隔集大小\n");
    for (size_t i = 0; i < rg.trace.size(); ++i) {
        const SepTrace& t = rg.trace[i];
        std::printf("  %6d  %5d  %6d  %12d  ", t.cnt, t.start, t.bestLayer, t.bestSize);
        for (size_t j = 0; j < t.sep.size() && j < 12; ++j) {
            std::printf("%d ", t.sep[j]);
        }
        std::printf(" %d\n", t.sepLen);
    }
    std::printf("\n=== 各分隔层的编号区间与剩余集连通分量 ===\n");
    std::printf("  层   分隔集(节点/编号区间)          剩余集连通分量（子域）\n");
    for (int32_t L = 0; L < levels && L < 4; ++L) {
        const std::vector<int32_t>& sep = rg.sepOfLevel[static_cast<size_t>(L)];
        int32_t smin = 1 << 30;
        int32_t smax = -1;
        for (size_t i = 0; i < sep.size(); ++i) {
            const int32_t x = newIdx[static_cast<size_t>(sep[i])];
            smin = std::min(smin, x);
            smax = std::max(smax, x);
        }
        const std::vector<std::vector<int32_t> > comps =
            Components(rg, rg.restOfLevel[static_cast<size_t>(L)]);
        std::printf("  L=%d  %zu 个节点(%d)  编号 [%d..%d]   分量数 = %d", L, sep.size(),
                    sep.empty() ? -1 : sep[0], smin, smax, static_cast<int32_t>(comps.size()));
        for (size_t c = 0; c < comps.size() && c < 4; ++c) {
            int32_t cmin = 1 << 30;
            int32_t cmax = -1;
            for (size_t i = 0; i < comps[c].size(); ++i) {
                const int32_t x = newIdx[static_cast<size_t>(comps[c][i])];
                cmin = std::min(cmin, x);
                cmax = std::max(cmax, x);
            }
            std::printf("  [子域%zu: %zu 点, 编号 %d..%d]", c, comps[c].size(), cmin, cmax);
        }
        std::printf("\n");
    }
    // 叶子块的编号区间
    {
        int32_t lmin = 1 << 30;
        int32_t lmax = -1;
        for (size_t i = 0; i < rg.leafVerts.size(); ++i) {
            const int32_t x = newIdx[static_cast<size_t>(rg.leafVerts[i])];
            lmin = std::min(lmin, x);
            lmax = std::max(lmax, x);
        }
        std::printf("  叶子块：%zu 点，编号 [%d..%d]\n", rg.leafVerts.size(), lmin, lmax);
    }
    // 最深一层（最后一个分隔层）
    {
        const int32_t L = levels - 1;
        const std::vector<int32_t>& sep = rg.sepOfLevel[static_cast<size_t>(L)];
        int32_t smin = 1 << 30;
        int32_t smax = -1;
        for (size_t i = 0; i < sep.size(); ++i) {
            const int32_t x = newIdx[static_cast<size_t>(sep[i])];
            smin = std::min(smin, x);
            smax = std::max(smax, x);
        }
        std::printf("  最深层 L=%d：%zu 个节点，编号 [%d..%d]\n", L, sep.size(), smin, smax);
    }

    // ── ④c 带宽的最大贡献边 ─────────────────────────────────────────────
    {
        int32_t a = -1;
        int32_t b = -1;
        const int64_t bw = BandwidthOf(rg, implOrder, &a, &b);
        std::printf("\n=== 带宽最大贡献边 ===\n");
        std::printf("  探针算得带宽 = %lld（实现自报 %lld）\n",
                    static_cast<long long>(bw), static_cast<long long>(st0.bandwidth));
        std::printf("  贡献边：节点 %d (i=%d,j=%d) — 节点 %d (i=%d,j=%d)：新编号 %d ↔ %d（差 %lld）\n",
                    a, a % g.k, a / g.k, b, b % g.k, b / g.k,
                    newIdx[static_cast<size_t>(a)], newIdx[static_cast<size_t>(b)],
                    static_cast<long long>(std::abs(newIdx[static_cast<size_t>(a)] -
                                                  newIdx[static_cast<size_t>(b)])));
        std::printf("  端点类别：%d = %s ; %d = %s\n", a,
                    (rg.levelOf[static_cast<size_t>(a)] < 0) ? "叶子" : "分隔层",
                    b, (rg.levelOf[static_cast<size_t>(b)] < 0) ? "叶子" : "分隔层");
    }

    // ── ⑤ 反事实对照 ─────────────────────────────────────────────────────
    std::printf("\n=== 反事实对照（同一矩阵）===\n");
    {
        // (a) 洋葱层编号：按「到边界的 BFS 层」编号（层间连续）
        std::vector<int32_t> onion(static_cast<size_t>(n), 0);
        std::vector<int32_t> queue;
        std::vector<int8_t> seen(static_cast<size_t>(n), 0);
        for (int32_t v = 0; v < n; ++v) {
            const int32_t i = v % g.k;
            const int32_t j = v / g.k;
            const bool border = (i == 0 || j == 0 || i == g.k - 1 || j == g.k - 1);
            if (border) { seen[static_cast<size_t>(v)] = 1; onion[static_cast<size_t>(v)] = 0; queue.push_back(v); }
        }
        int32_t maxOnion = 0;
        for (size_t head = 0; head < queue.size(); ++head) {
            const int32_t v = queue[head];
            const std::vector<int32_t>& row = rg.adj[static_cast<size_t>(v)];
            for (size_t t = 0; t < row.size(); ++t) {
                const int32_t w = row[t];
                if (w == v) { continue; }
                if (seen[static_cast<size_t>(w)] != 0) { continue; }
                seen[static_cast<size_t>(w)] = 1;
                onion[static_cast<size_t>(w)] = onion[static_cast<size_t>(v)] + 1;
                if (onion[static_cast<size_t>(w)] > maxOnion) { maxOnion = onion[static_cast<size_t>(w)]; }
                queue.push_back(w);
            }
        }
        std::vector<int32_t> ordOnion(static_cast<size_t>(n));
        for (int32_t v = 0; v < n; ++v) { ordOnion[static_cast<size_t>(v)] = v; }
        std::sort(ordOnion.begin(), ordOnion.end(), [&onion](int32_t a, int32_t b) {
            if (onion[static_cast<size_t>(a)] != onion[static_cast<size_t>(b)]) {
                return onion[static_cast<size_t>(a)] < onion[static_cast<size_t>(b)];
            }
            return a < b;
        });
        int32_t a = -1;
        int32_t b = -1;
        const int64_t bw = BandwidthOf(rg, ordOnion, &a, &b);
        std::printf("  (a) 洋葱层编号（%d 层，层间连续）      带宽 = %lld\n", maxOnion + 1,
                    static_cast<long long>(bw));
    }
    {
        // (b) 教科书式二分剖分：顺序编号 vs 按层并行编号
        BisTree t;
        (void)BisBuild(g.k, 0, g.k - 1, 0, g.k - 1, 0, t);
        std::vector<int32_t> seq;
        BisEmitSeq(t, 0, seq);
        std::vector<int32_t> par;
        BisEmitParallel(t, par);
        int32_t a1 = -1, b1 = -1, a2 = -1, b2 = -1;
        const int64_t bwSeq = BandwidthOf(rg, seq, &a1, &b1);
        const int64_t bwPar = BandwidthOf(rg, par, &a2, &b2);
        std::printf("  (b) 教科书式二分剖分（几何切分，共 %d 层；各层分隔集大小：", t.maxDepth + 1);
        for (int32_t d = 0; d <= t.maxDepth; ++d) {
            std::printf("%zu ", t.sep[static_cast<size_t>(d)].size());
        }
        std::printf("）：\n");
        std::printf("      **顺序编号**（左块 ++ 右块 ++ 分隔集）  带宽 = %lld  最大边 %d↔%d\n",
                    static_cast<long long>(bwSeq), a1, b1);
        std::printf("      **按层并行编号**（两侧同层交错）        带宽 = %lld  最大边 %d↔%d\n",
                    static_cast<long long>(bwPar), a2, b2);
        std::vector<int32_t> nat(static_cast<size_t>(n));
        for (int32_t i = 0; i < n; ++i) { nat[static_cast<size_t>(i)] = i; }
        std::printf("      两者 nnz(L) 分别为 %lld / %lld（当前实现 ND 的 nnz(L) = %lld，自然序 = %lld）\n",
                    static_cast<long long>(FillOf(g, seq)), static_cast<long long>(FillOf(g, par)),
                    static_cast<long long>(st0.nnzFactorEst),
                    static_cast<long long>(FillOf(g, nat)));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
    return 0;
}
