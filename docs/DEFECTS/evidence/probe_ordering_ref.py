#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""XF L2 排序缺陷 D-02-d 的**独立参考实现**（证据脚本，非交付物）。

用途：回答两个问题，二者都**不依赖 XF 的实现**（纯 Python，独立写一遍）：

  Q1 「四种排序的带宽都 ≤ 10」这条判据**可达吗**？
     → 在 10x10 五点 Laplacian 网格上算：精确最小度（AMD 的理想上界）、
       教科书式嵌套剖分、反向柯西曼三条路线的真实带宽。

  Q2 XF 的填充估计（nnz(L)）算对了吗？
     → 用**稠密 Cholesky 数值分解**独立算出 L 的真实非零结构与逐列计数，
       与 XF 报的 nnz(L) 对账（自然序 / RCM 两条必须逐位吻合）。

跑法（WSL）：
    cd /mnt/e/MiniMax/XF && python3 build/probe_ordering_ref.py
"""

K = 10          # 网格边长（XF 测试用 10x10 ⇒ n=100，自然序带宽 = 10）
K2 = 12         # XF 的 EstimateFill 用例用 12x12 ⇒ n=144


def grid_adj(k):
    """k x k 五点 Laplacian 的邻接（不含对角自环）。"""
    n = k * k
    adj = [set() for _ in range(n)]
    for j in range(k):
        for i in range(k):
            u = j * k + i
            for di, dj in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                a, b = i + di, j + dj
                if 0 <= a < k and 0 <= b < k:
                    adj[u].add(b * k + a)
    return adj


def bandwidth(adj, order, n):
    """置换后的带宽 max|p(u) - p(v)|（与 XF 的 XfCsr_BandwidthOf 同口径）。"""
    pos = [0] * n
    for idx, v in enumerate(order):
        pos[v] = idx
    bw = 0
    for u in range(n):
        for v in adj[u]:
            d = abs(pos[u] - pos[v])
            if d > bw:
                bw = d
    return bw


def order_natural(adj, n):
    return list(range(n))


def order_rcm(adj, n):
    """反向柯西曼：伪周界两轮 + 逆 BFS 序（邻居按节点号升序）。"""
    nb = [sorted(s) for s in adj]
    seen = [False] * n
    out = []
    for s in range(n):
        if seen[s]:
            continue
        t = s
        for _ in range(2):
            tmp = [False] * n
            q = [t]
            tmp[t] = True
            last = t
            h = 0
            while h < len(q):
                v = q[h]
                h += 1
                last = v
                for w in nb[v]:
                    if not tmp[w]:
                        tmp[w] = True
                        q.append(w)
            t = last
        q = [t]
        seen[t] = True
        comp = []
        h = 0
        while h < len(q):
            v = q[h]
            h += 1
            comp.append(v)
            for w in nb[v]:
                if not seen[w]:
                    seen[w] = True
                    q.append(w)
        out.extend(reversed(comp))
    return out


def order_min_degree(adj, n):
    """精确最小度（MD）：AMD 的理想上界（显式商图，无近似）。"""
    a = [set(s) for s in adj]
    alive = [True] * n
    out = []
    while len(out) < n:
        best, bestd = -1, 1 << 30
        for u in range(n):
            if alive[u]:
                d = len(a[u])
                if d < bestd:
                    bestd, best = d, u
        u = best
        nbrs = sorted(a[u])
        for v in nbrs:
            if v == u:
                continue
            a[v].discard(u)
            for w in nbrs:
                if w != v and w != u:
                    a[v].add(w)
        alive[u] = False
        out.append(u)
    return out


def order_nd(adj, n):
    """教科书式嵌套剖分：BFS 层结构的最小顶点边界作分隔集。"""
    verts = list(range(n))
    out = []

    def rec(sub):
        if len(sub) <= 1:
            out.extend(sub)
            return
        sub_set = set(sub)
        start = min(sub, key=lambda v: (len(adj[v] & sub_set), v))
        lv = {start: 0}
        q = [start]
        h = 0
        while h < len(q):
            v = q[h]
            h += 1
            for w in sorted(adj[v]):
                if w in sub_set and w not in lv:
                    lv[w] = lv[v] + 1
                    q.append(w)
        best_l, best_sz = None, None
        for L in range(max(lv.values()) + 1):
            layer = [v for v in q if lv[v] == L]
            frontier = set()
            for v in layer:
                for w in adj[v]:
                    if w in sub_set and lv.get(w, -1) > L:
                        frontier.add(w)
            sz = len(frontier) if frontier else len(layer)
            if best_sz is None or sz < best_sz:
                best_sz, best_l = sz, L
        sep = set(v for v in q if lv[v] == best_l)
        if not sep or len(sep) >= len(sub):
            out.extend(sub)
            return
        rest = [v for v in sub if v not in sep]
        rec(rest)
        out.extend(sorted(sep))

    rec(verts)
    return out


def nnzL_of_order(adj, n, order):
    """按给定消元序做结构消元，求 L 的真实 nnz(L)。
    ⚠ 必须先按消元序**重编号**（新下标 = 在 order 中的位置），
      否则 'j > k' 用的是原编号而非消元位置，算的不是同一个量。"""
    pos = [0] * n
    for idx, v in enumerate(order):
        pos[v] = idx
    rp = [set() for _ in range(n)]
    for u in range(n):
        for w in adj[u]:
            rp[pos[u]].add(pos[w])
    total = n
    for k in range(n):
        nb = [j for j in rp[k] if j > k]
        total += len(nb)
        for a in nb:
            for b in nb:
                if a != b:
                    rp[a].add(b)
    return total


def dense_chol_counts(k):
    """稠密 Cholesky（数值）独立求 L 的真实非零结构与逐列计数。"""
    n = k * k
    a = [[0.0] * n for _ in range(n)]
    for j in range(k):
        for i in range(k):
            u = j * k + i
            a[u][u] = 4.0
            for di, dj in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                x, y = i + di, j + dj
                if 0 <= x < k and 0 <= y < k:
                    a[u][y * k + x] = -1.0
    low = [[0.0] * n for _ in range(n)]
    d = [0.0] * n
    for j in range(n):
        s = a[j][j]
        for p in range(j):
            s -= low[j][p] * low[j][p] * d[p]
        d[j] = s
        low[j][j] = 1.0
        for i in range(j + 1, n):
            t = a[i][j]
            for p in range(j):
                t -= low[i][p] * low[j][p] * d[p]
            low[i][j] = t / d[j]
    counts = [0] * n
    for i in range(n):
        for j in range(i):
            if abs(low[i][j]) > 1e-12:
                counts[j] += 1
    return counts, n + sum(counts)


print("=== Q1：10x10 网格上各路线的真实带宽（判据：四种排序都 <= 10）===")
adj = grid_adj(K)
n = K * K
for name, order in (("自然序", order_natural(adj, n)),
                     ("RCM    ", order_rcm(adj, n)),
                     ("ND(教科书)", order_nd(adj, n)),
                     ("MD(精确, AMD 的理想上界)", order_min_degree(adj, n))):
    print("  %-24s 带宽 = %d" % (name, bandwidth(adj, order, n)))

print()
print("=== Q2：填充估计对账（XF 报的 nnz(L)：自然序 1009 / RCM 805 / 12x12 1739 / 1354）===")
counts, total = dense_chol_counts(3)
print("  3x3  稠密 Cholesky: nnz(L) = %d  逐列计数 = %s" % (total, counts))
counts, total = dense_chol_counts(4)
print("  4x4  稠密 Cholesky: nnz(L) = %d" % total)
for k, expect in ((10, (1009, 805)), (12, (1739, 1354))):
    adj_k = grid_adj(k)
    nk = k * k
    nat = nnzL_of_order(adj_k, nk, order_natural(adj_k, nk))
    rcm = nnzL_of_order(adj_k, nk, order_rcm(adj_k, nk))
    md = nnzL_of_order(adj_k, nk, order_min_degree(adj_k, nk))
    print("  %2dx%2d 结构消元: 自然序 = %d (XF %d)  RCM = %d (XF %d)  精确MD = %d"
          % (k, k, nat, expect[0], rcm, expect[1], md))
