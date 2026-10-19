/*==============================================================================
 *  probe_amd.cpp — AMD 消元序的**决定性探针**（临时文件，build/ 已 gitignore）
 *----------------------------------------------------------------------------
 *  目的（对标"经验 2：探针替 bug 作证"）：
 *    ① 构造与 `TestSparse.cpp` **完全相同**的矩阵（10×10 五点 Laplacian、
 *       只存下三角、对称存储、行内列索引升序）——不另编矩阵；
 *    ② 打印**真实实现**（`XfOrder_Create(XF_ORDER_AMD)` ⇒ perm[k] = 第 k 个
 *       被消元节点）的前 12 个消元节点及其**真实最小度**（商图活邻居数，
 *       不含对角自环）；
 *    ③ 断言「首元素必为角点（度 2）」；
 *    ④ 用**独立参考实现**（精确商图 / 并集模型）在同一矩阵上对拍：
 *       给出「任何正确最小度实现」能达到的带宽与填充，并定位首个分歧步。
 *
 *  参考实现与被测实现**不共享代码路径**（对拍而非自证）。
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Ordering.h"
#include "XF/Core/Mem.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);
XfStatus XfCsr_SymbolicAnalyze(const int64_t* rowPtr, const int32_t* colIdx,
                               int64_t n, const int32_t* p, int32_t symmetric,
                               int32_t* etree, int32_t* colCount, int64_t* nnzL);
}

namespace {

// ── 测试基：与 TestSparse.cpp 的 MakeGrid 同款（只存下三角，行内升序）──────
struct Grid {
    int32_t      k;
    int64_t      n;
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
};

int32_t Node(const Grid& g, int32_t i, int32_t j)
{
    return static_cast<int32_t>(j * g.k + i);
}

Grid MakeGrid(int32_t k, bool withDiag)
{
    Grid g;
    g.k = k;
    g.n = static_cast<int64_t>(k) * k;
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = Node(g, i, j);
            if (i > 0) { g.colIdx.push_back(Node(g, i - 1, j)); }
            if (j > 0) { g.colIdx.push_back(Node(g, i, j - 1)); }
            if (withDiag) { g.colIdx.push_back(me); }
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    // 行内列索引升序（与 TestSparse.cpp MakeGrid 同款插入排序）
    for (int64_t r = 0; r < g.n; ++r) {
        const int64_t b = g.rowPtr[static_cast<size_t>(r)];
        const int64_t e = g.rowPtr[static_cast<size_t>(r) + 1];
        for (int64_t a = b + 1; a < e; ++a) {
            const int32_t key = g.colIdx[static_cast<size_t>(a)];
            int64_t t = a - 1;
            while (t >= b && g.colIdx[static_cast<size_t>(t)] > key) {
                g.colIdx[static_cast<size_t>(t) + 1] = g.colIdx[static_cast<size_t>(t)];
                --t;
            }
            g.colIdx[static_cast<size_t>(t) + 1] = key;
        }
    }
    return g;
}

/// 由下三角模式展开成**对称全邻接**（行内升序去重）
/// @param dropDiag true ⇒ 剔除对角自环（经典最小度的图：**不含自环**）
std::vector<std::vector<int32_t> > BuildSymAdj(const Grid& g, bool dropDiag)
{
    std::vector<std::vector<int32_t> > adj(static_cast<size_t>(g.n));
    for (int64_t i = 0; i < g.n; ++i) {
        for (int64_t t = g.rowPtr[static_cast<size_t>(i)];
             t < g.rowPtr[static_cast<size_t>(i) + 1]; ++t) {
            const int32_t c = g.colIdx[static_cast<size_t>(t)];
            if (dropDiag && c == i) { continue; }
            adj[static_cast<size_t>(i)].push_back(c);
            if (c != i) { adj[static_cast<size_t>(c)].push_back(static_cast<int32_t>(i)); }
        }
    }
    for (size_t i = 0; i < adj.size(); ++i) {
        std::sort(adj[i].begin(), adj[i].end());
        adj[i].erase(std::unique(adj[i].begin(), adj[i].end()), adj[i].end());
    }
    return adj;
}

size_t CountAlive(const std::vector<int32_t>& row, const std::vector<int8_t>& alive)
{
    size_t c = 0;
    for (size_t i = 0; i < row.size(); ++i) {
        if (alive[static_cast<size_t>(row[i])] != 0) { ++c; }
    }
    return c;
}

/// 商图模拟器（参考实现，与被测实现不共享代码）
/// model: 0 = 精确商图（消元 p ⇒ N(p) 成团；经典最小度，无吸收）
///        1 = 并集/元素模型（团 = N(p) ∪ E(p)，受影响集 = N(p) ∪ E(p)）
///        2 = 并集/元素模型（团 = E(p)，受影响集 = N(p) ∪ E(p)）
/// forced != null ⇒ 按给定消元序消元（否则自选最小度）
std::vector<int32_t> Simulate(const std::vector<std::vector<int32_t> >& adj0,
                              const std::vector<int32_t>* forced, int model,
                              std::vector<int32_t>* degsOut)
{
    const int32_t n = static_cast<int32_t>(adj0.size());
    std::vector<std::vector<int32_t> > row = adj0;
    std::vector<int8_t> alive(static_cast<size_t>(n), 1);
    std::vector<int32_t> order;
    std::vector<int32_t> degs;
    order.reserve(static_cast<size_t>(n));
    for (int32_t step = 0; step < n; ++step) {
        int32_t p = -1;
        if (forced != nullptr) {
            p = (*forced)[static_cast<size_t>(step)];
        } else {
            size_t best = 0;
            for (int32_t i = 0; i < n; ++i) {
                if (alive[static_cast<size_t>(i)] == 0) { continue; }
                const size_t d = CountAlive(row[static_cast<size_t>(i)], alive);
                if (p < 0 || d < best) { p = i; best = d; }
            }
        }
        degs.push_back(static_cast<int32_t>(CountAlive(row[static_cast<size_t>(p)], alive)));
        order.push_back(p);
        alive[static_cast<size_t>(p)] = 0;

        std::vector<int32_t> np;
        for (size_t t = 0; t < row[static_cast<size_t>(p)].size(); ++t) {
            const int32_t w = row[static_cast<size_t>(p)][t];
            if (w != p && alive[static_cast<size_t>(w)] != 0) { np.push_back(w); }
        }
        std::vector<int8_t> inE(static_cast<size_t>(n), 0);
        for (size_t t = 0; t < np.size(); ++t) {
            const std::vector<int32_t>& ri = row[static_cast<size_t>(np[t])];
            for (size_t u = 0; u < ri.size(); ++u) {
                const int32_t w = ri[u];
                if (w != p && alive[static_cast<size_t>(w)] != 0) {
                    inE[static_cast<size_t>(w)] = 1;
                }
            }
        }
        std::vector<int32_t> clique;
        std::vector<int32_t> affected;
        std::vector<int8_t> inAff(static_cast<size_t>(n), 0);
        for (size_t t = 0; t < np.size(); ++t) {
            const int32_t v = np[t];
            if (inAff[static_cast<size_t>(v)] == 0) {
                inAff[static_cast<size_t>(v)] = 1;
                affected.push_back(v);
            }
        }
        if (model == 0) {
            clique = np;
        } else {
            for (int32_t v = 0; v < n; ++v) {
                if (inE[static_cast<size_t>(v)] != 0 && inAff[static_cast<size_t>(v)] == 0) {
                    inAff[static_cast<size_t>(v)] = 1;
                    affected.push_back(v);
                }
            }
            if (model == 1) {
                clique = affected;               // 团 = N(p) ∪ E(p)
            } else {
                for (int32_t v = 0; v < n; ++v) {
                    if (inE[static_cast<size_t>(v)] != 0) { clique.push_back(v); }
                }
            }
        }
        for (size_t t = 0; t < affected.size(); ++t) {
            const int32_t q = affected[t];
            std::vector<int32_t> nr;
            const std::vector<int32_t>& rq = row[static_cast<size_t>(q)];
            for (size_t u = 0; u < rq.size(); ++u) {
                const int32_t w = rq[u];
                if (w != p && alive[static_cast<size_t>(w)] != 0) { nr.push_back(w); }
            }
            for (size_t u = 0; u < clique.size(); ++u) {
                const int32_t w = clique[u];
                if (w != q) { nr.push_back(w); }
            }
            std::sort(nr.begin(), nr.end());
            nr.erase(std::unique(nr.begin(), nr.end()), nr.end());
            row[static_cast<size_t>(q)] = nr;
        }
    }
    if (degsOut != nullptr) { *degsOut = degs; }
    return order;
}

/// 带宽：max |inv(i) − inv(j)|（与 `XfCsr_BandwidthOf` 同口径：inv = old→new）
int64_t BandwidthOf(const std::vector<std::vector<int32_t> >& adj,
                    const std::vector<int32_t>& order)
{
    const int32_t n = static_cast<int32_t>(adj.size());
    std::vector<int32_t> inv(static_cast<size_t>(n), 0);
    for (int32_t k = 0; k < n; ++k) { inv[static_cast<size_t>(order[static_cast<size_t>(k)])] = k; }
    int64_t bw = 0;
    for (int32_t i = 0; i < n; ++i) {
        for (size_t t = 0; t < adj[static_cast<size_t>(i)].size(); ++t) {
            const int32_t j = adj[static_cast<size_t>(i)][t];
            if (j <= i) { continue; }
            const int64_t d = std::abs(static_cast<int64_t>(inv[static_cast<size_t>(i)]) -
                                       static_cast<int64_t>(inv[static_cast<size_t>(j)]));
            if (d > bw) { bw = d; }
        }
    }
    return bw;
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

const char* KindName(const Grid& g, int32_t id)
{
    const int32_t i = id % g.k;
    const int32_t j = id / g.k;
    const bool bi = (i == 0 || i == g.k - 1);
    const bool bj = (j == 0 || j == g.k - 1);
    if (bi && bj) { return "角点"; }
    if (bi || bj) { return "边点"; }
    return "内部点";
}

}  // namespace

int RunCase(const Grid& g, const char* title)
{
    std::printf("\n########## %s ##########\n", title);
    // 参考图：**剔除对角自环**（经典最小度的图不含自环）
    const std::vector<std::vector<int32_t> > adj = BuildSymAdj(g, true);
    // 含自环的图（实现内部的对称图形态），用于报告「实现认为的度」
    const std::vector<std::vector<int32_t> > adjSelf = BuildSymAdj(g, false);

    XfArena* arena = nullptr;
    if (XfArena_Create(16u << 20, &arena) != XF_OK) {
        std::printf("Arena 创建失败\n");
        return 1;
    }
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = XF_MAT_SYMMETRIC;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = g.n;
    desc.rowPtrNums = g.n + 1;
    desc.colIdxNums = static_cast<int64_t>(g.colIdx.size());
    desc.rowPtr = g.rowPtr.data();
    desc.colIdx = g.colIdx.data();
    desc.domainNums = 4;
    desc.rowOwner = nullptr;
    XfMat mat = XF_HANDLE_NULL;
    if (XfMat_CreatePattern(arena, &desc, &mat) != XF_OK) {
        std::printf("矩阵创建失败\n");
        return 1;
    }

    // ── 真实实现的 AMD 消元序（perm[k] = 第 k 个被消元节点）────────────────
    void* slot = nullptr;
    XfOrdering* ord = static_cast<XfOrdering*>(static_cast<void*>(&slot));
    if (XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, ord) != XF_OK) {
        std::printf("AMD 创建失败\n");
        return 1;
    }
    const int32_t* perm = nullptr;
    const int32_t* invPerm = nullptr;
    XfOrder_AskPerm(ord, &perm, &invPerm);
    std::vector<int32_t> amdOrder(perm, perm + g.n);

    // 沿 AMD 自己的消元序，用**精确商图**算出每个节点被消元时的真实最小度
    std::vector<int32_t> trueDegs;
    Simulate(adj, &amdOrder, 0, &trueDegs);

    std::printf("=== 真实实现 AMD 的前 12 个消元节点（10×10 网格，只存下三角）===\n");
    std::printf("  步  节点  (i,j)   原图度(不含自环)  含自环  消元时真实商图度  类别\n");
    for (int32_t k = 0; k < 12 && k < static_cast<int32_t>(g.n); ++k) {
        const int32_t id = amdOrder[static_cast<size_t>(k)];
        const int32_t i = id % g.k;
        const int32_t j = id / g.k;
        const int32_t deg0 = static_cast<int32_t>(adj[static_cast<size_t>(id)].size());
        const int32_t degS = static_cast<int32_t>(adjSelf[static_cast<size_t>(id)].size());
        std::printf("  %2d  %4d  (%2d,%2d)        %d            %d        %3d        %s\n",
                    k, id, i, j, deg0, degS, trueDegs[static_cast<size_t>(k)],
                    KindName(g, id));
    }

    // 首元素断言：必须是角点（最小度 2）
    const int32_t first = amdOrder[0];
    const int32_t firstDeg = static_cast<int32_t>(adj[static_cast<size_t>(first)].size());
    std::printf("\n[断言] 首元素 = %d (%s, 原图度 %d) ⇒ %s\n", first,
                KindName(g, first), firstDeg,
                (firstDeg == 2) ? "PASS：是角点" : "FAIL：不是角点 ⇒ 度数计算已坏");

    // ── 实现自身的统计（带宽/填充）────────────────────────────────────────
    XfOrderStats st0;
    std::memset(&st0, 0, sizeof(st0));
    st0.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
    XfOrder_AskStats(ord, &st0);
    std::printf("\n[实现统计] AMD 带宽 = %lld  nnz(L) = %lld\n",
                static_cast<long long>(st0.bandwidth),
                static_cast<long long>(st0.nnzFactorEst));

    // ── 参考实现对拍：三种商图模型下「正确最小度」能达到什么 ─────────────
    const char* names[3] = { "精确商图(团=N(p))", "并集模型(团=N(p)∪E)", "并集模型(团=E)" };
    std::printf("\n=== 参考实现对拍（独立代码路径，同一矩阵）===\n");
    for (int model = 0; model < 3; ++model) {
        std::vector<int32_t> ref = Simulate(adj, nullptr, model, nullptr);
        int32_t firstDiff = -1;
        for (int32_t k = 0; k < static_cast<int32_t>(g.n); ++k) {
            if (amdOrder[static_cast<size_t>(k)] != ref[static_cast<size_t>(k)]) {
                firstDiff = k;
                break;
            }
        }
        std::printf("  %-20s 带宽 = %3lld  nnz(L) = %4lld  与实现首次分歧步 = %3d",
                    names[model], static_cast<long long>(BandwidthOf(adj, ref)),
                    static_cast<long long>(FillOf(g, ref)), firstDiff);
        if (firstDiff >= 0) {
            std::printf(" (实现=%d, 参考=%d)", amdOrder[static_cast<size_t>(firstDiff)],
                        ref[static_cast<size_t>(firstDiff)]);
        }
        std::printf("  前 10 个消元节点:");
        for (int32_t k = 0; k < 10; ++k) {
            std::printf(" %d", ref[static_cast<size_t>(k)]);
        }
        std::printf("\n");
    }

    // 实现的完整消元序（10 个一行），便于与参考序逐阶对拍
    std::printf("\n=== 真实实现 AMD 的完整消元序 ===\n");
    for (int32_t k = 0; k < static_cast<int32_t>(g.n); ++k) {
        std::printf("%3d ", amdOrder[static_cast<size_t>(k)]);
        if ((k + 1) % 10 == 0) { std::printf("\n"); }
    }
    std::printf("\n");

    // 自然序基线
    std::vector<int32_t> nat(static_cast<size_t>(g.n));
    for (int32_t i = 0; i < static_cast<int32_t>(g.n); ++i) { nat[static_cast<size_t>(i)] = i; }
    std::printf("  %-20s 带宽 = %3lld  nnz(L) = %4lld\n", "自然序",
                static_cast<long long>(BandwidthOf(adj, nat)),
                static_cast<long long>(FillOf(g, nat)));
    return 0;
}

int main()
{
    RunCase(MakeGrid(10, true), "变体 A：10×10 五点 Laplacian（含对角，与 TestSparse.cpp 同款）");
    RunCase(MakeGrid(10, false), "变体 B：同一张 10×10 网格，**去掉对角元**（无自环图）");
    return 0;
}
