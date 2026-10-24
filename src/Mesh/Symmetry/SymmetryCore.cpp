/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Symmetry/SymmetryCore.cpp
 *  模块:   mesh（L3 网格） / symmetry（层内核心 · 匹配引擎）
 *  职责:   对称性探测的内部核心：分箱匹配引擎 + 候选生成 + 两个层内接缝
 *          （`XfSymmInt_ProbeCandidates` / `XfSymmInt_GeometryCheck`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **只探测不建议（ADR-05-8）**：只给候选与破坏清单，不提供「施加对称边界」的入口。
 *      **坐标从哪来**：公共面 `Mesh.h` 无节点坐标访问入口 ⇒ 匹配统计经**层内
 *      私有接缝** `MeshInternal.h` 取坐标 ⇒ 公共面零变化；**分箱网格 = 直接
 *      寻址、零哈希序依赖** ⇒ 逐位可复现；**匹配率** = 已匹配节点数 / 总节点数。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/symmetry、mesh/mesh（层内接缝）、core/mem、core/handle
 *  导出:   XfSymmInt_ProbeCandidates、XfSymmInt_GeometryCheck（层内接缝）
 *  不变量: 候选定序含确定性平局打破；`dir` 恒为单位向量；失败时不写出参
 *  线程:   只读（拓扑 immutable）⇒ 可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（S2-MESH-SYMMETRY 批次 2：探测族由桩转真实实现）
 *      2026-10-24  rev2  负责人验收修补：破坏节点偏差改**全表精确最近点**
 *                    （旧口径在 27 邻域无命中时**报 0.0** ⇒ 与「完美对称」不可区分 ⇒ 失真）
 *============================================================================*/
#include "XF/Mesh/Symmetry.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"
#include "MeshInternal.h"   // 层内接缝的唯一事实源（私有头 · 不进公共面）
#include "SymmetryInternal.h"   // 本族接缝声明（唯一事实源 · G901/G905 要求落头）
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
constexpr double kPi = 3.14159265358979323846;       ///< π（只用于旋转角）
constexpr int64_t kMaxCands = 33;                    ///< 候选上限：镜像 9 + 旋转 12 + 旋映 12
constexpr int32_t kRotOrders[4] = {2, 3, 4, 6};      ///< 旋转阶枚举（头注：2/3/4/6 阶）
/// 分箱网格（**直接寻址**：桶号 = 线性下标 ⇒ 无哈希序依赖）
struct BinGrid {
    int64_t  n[3];    ///< 每轴格数
    int64_t  cells;   ///< 总格数
    double   cell;    ///< 格边长（≥ 2×容差 ⇒ 容差内的点必在邻格内）
    double   lo[3];   ///< 网格原点
    int64_t* head;    ///< 每桶首节点号（-1 = 空）
    int64_t* next;    ///< 每节点的桶内链
};
/// 点的桶号（线性下标；越界钳到边界格 ⇒ 远在界外的点仍落到合法桶）
int64_t CellOf(const BinGrid& g, const double* p)
{
    int64_t idx[3];
    for (int32_t k = 0; k < 3; ++k) {
        double v = (p[k] - g.lo[k]) / g.cell;
        if (!(v > 0.0)) { v = 0.0; } else if (v > 1.0e9) { v = 1.0e9; }  // 归零/钳位
        idx[k] = (static_cast<int64_t>(v) >= g.n[k]) ? (g.n[k] - 1) : static_cast<int64_t>(v);
    }
    return (idx[0] * g.n[1] + idx[1]) * g.n[2] + idx[2];
}
/// 建分箱网格（调用方须零初始化 `g`；失败 ⇒ XF_OOM，调用方不释放）
XfStatus BuildGrid(const double* coords, int64_t nodeNums, const double lo[3],
                   const double hi[3], double tol, BinGrid& g)
{
    double diag2 = 0.0;
    for (int32_t k = 0; k < 3; ++k) { const double d = hi[k] - lo[k]; diag2 += d * d; }
    if (!std::isfinite(diag2)) { return XF_MESH_DEGENERATE; }   // 坐标跨度过大 ⇒ 数值病态
    int64_t nc = 1;
    while (nc * nc * nc < nodeNums) { ++nc; }      // 每轴格数 ≈ cbrt(节点数) ⇒ 格数线性
    double cell = (diag2 > 0.0) ? (std::sqrt(diag2) / static_cast<double>(nc)) : 1.0;
    if (2.0 * tol > cell) { cell = 2.0 * tol; }   // 格边长 ≥ 2×容差 ⇒ 容差内必在邻格
    g.cell = cell;
    g.cells = 1;
    for (int32_t k = 0; k < 3; ++k) {
        g.lo[k] = lo[k];
        g.n[k] = static_cast<int64_t>((hi[k] - lo[k]) / cell) + 1;
        g.cells *= g.n[k];
    }
    void* raw = nullptr;
    const size_t bytes = static_cast<size_t>(g.cells + nodeNums) * sizeof(int64_t);
    XfStatus st = XfMem_Alloc(bytes, &raw);
    if (st != XF_OK) { return st; }               // XF_OOM：分箱索引拿不到 ⇒ 不写出参
    g.head = static_cast<int64_t*>(raw);
    g.next = g.head + g.cells;                    // 桶头与桶内链共处一块 ⇒ 一次分配
    for (int64_t c = 0; c < g.cells; ++c) { g.head[c] = -1; }
    for (int64_t i = 0; i < nodeNums; ++i) {      // 按节点号升序入桶 ⇒ 链序确定
        const int64_t c = CellOf(g, coords + kCoordPerNode * i);
        g.next[i] = g.head[c];
        g.head[c] = i;
    }
    return XF_OK;
}
/// 释放分箱网格（**只释放块首**：桶内链 `g.next` 是块内偏移指针，释放它是非法 free）
void FreeGrid(BinGrid& g)
{
    XfMem_Free(g.head);
    g = BinGrid{};
}
/// 查最近节点：偏差平方 ≤ `maxD2` 者取最小；同偏差取**节点号小者**
/// ★ `exact` ≠ 0 ⇒ 27 邻域未命中时**退到全表精确最近点**（**不受 `maxD2` 约束**）：
///   破坏节点的偏差若报 0.0 ⇒ 与「完美对称」不可区分 ⇒ **失真** ⇒ 必须给出真实值。
int64_t FindNear(const BinGrid& g, const double* coords, int64_t nodeNums, const double* p,
                  double maxD2, int32_t exact, double* dev)
{
    const int64_t id = CellOf(g, p);
    const int64_t ix = id / (g.n[1] * g.n[2]), iy = (id / g.n[2]) % g.n[1], iz = id % g.n[2];
    int64_t best = -1;
    double bestD2 = 0.0;
    for (int32_t c = 0; c < 27; ++c) {            // 3×3×3 邻域（容差 ≤ 格边长/2 ⇒ 足够）
        const int64_t i = ix + (c / 9) - 1, j = iy + ((c / 3) % 3) - 1, k = iz + (c % 3) - 1;
        if (i < 0 || i >= g.n[0] || j < 0 || j >= g.n[1] || k < 0 || k >= g.n[2]) { continue; }
        for (int64_t node = g.head[(i * g.n[1] + j) * g.n[2] + k]; node >= 0; node = g.next[node]) {
            const double* q = coords + kCoordPerNode * node;
            const double dx = q[0] - p[0], dy = q[1] - p[1], dz = q[2] - p[2];
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 <= maxD2 && (best < 0 || d2 < bestD2 || (d2 == bestD2 && node < best))) {
                best = node;
                bestD2 = d2;
            }
        }
    }
    if (best < 0 && exact != 0) {                  // ★ 全表精确最近点（**不受 `maxD2` 约束**）
        for (int64_t node = 0; node < nodeNums; ++node) {
            const double* q = coords + kCoordPerNode * node;
            const double dx = q[0] - p[0], dy = q[1] - p[1], dz = q[2] - p[2];
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (best < 0 || d2 < bestD2 || (d2 == bestD2 && node < best)) {
                best = node;
                bestD2 = d2;
            }
        }
    }
    *dev = (best < 0) ? 0.0 : std::sqrt(bestD2);
    return best;
}
/// 按候选变换映射节点坐标（镜像 / 旋转 / 旋转+镜像）
void ApplyTransform(const XfSymmTransform& xf, const double* x, double y[3])
{
    const double* u = xf.dir;
    const double* p = xf.point;
    if (xf.kind == XF_SYMM_MIRROR) {
        const double s = 2.0 * (xf.planeD - (u[0] * x[0] + u[1] * x[1] + u[2] * x[2]));
        for (int32_t k = 0; k < 3; ++k) { y[k] = x[k] + s * u[k]; }
        return;
    }
    // 旋转角：旋转 = 2π/order；旋映 = 4π/order（群阶 2·n ⇒ 转动角 2π/n）
    const double ang = (xf.kind == XF_SYMM_ROT) ? (2.0 * kPi / static_cast<double>(xf.order))
                                                 : (4.0 * kPi / static_cast<double>(xf.order));
    const double ca = std::cos(ang);
    const double sa = std::sin(ang);
    const double v[3] = {x[0] - p[0], x[1] - p[1], x[2] - p[2]};
    const double c[3] = {u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]};
    const double uv = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    double r[3];
    for (int32_t k = 0; k < 3; ++k) { r[k] = v[k] * ca + c[k] * sa + u[k] * uv * (1.0 - ca); }
    if (xf.kind == XF_SYMM_ROT_MIRROR) {   // 反射面 ⊥ 轴 ⇒ 镜像掉轴外的两个分量
        for (int32_t k = 0; k < 3; ++k) {
            if (std::fabs(u[k]) < 0.5) { r[k] = -r[k]; }
        }
    }
    for (int32_t k = 0; k < 3; ++k) { y[k] = p[k] + r[k]; }
}
/// 评估一个候选的匹配统计（**按节点号升序串行** ⇒ 确定性）；可填破坏节点清单
int64_t EvaluateCandidate(const BinGrid& g, const double* coords, int64_t nodeNums, double tol,
                          const XfSymmTransform& xf, XfSymmBreak* br, int64_t cap,
                          int64_t* written, int64_t* broken, double* maxDev)
{
    int64_t matched = 0;
    int64_t w = 0;
    *broken = 0;
    *maxDev = 0.0;
    double y[3];
    for (int64_t i = 0; i < nodeNums; ++i) {
        ApplyTransform(xf, coords + kCoordPerNode * i, y);
        double dev = 0.0;
        if (FindNear(g, coords, nodeNums, y, tol * tol, 0, &dev) >= 0) {
            matched += 1;
            if (dev > *maxDev) { *maxDev = dev; }
            continue;
        }
        *broken += 1;
        if (br != nullptr && w < cap) {
            double far = 0.0;                 // 镜像点到**全表最近节点**的偏差（精确值）
            FindNear(g, coords, nodeNums, y, g.cell * g.cell, 1, &far);
            br[w] = XfSymmBreak{i, XF_SYMCHK_NONE, 0, 0, far};
            ++w;
        }
    }
    if (written != nullptr) { *written = w; }
    return matched;
}
/// 解析网格 + 取包围盒（**节点号升序串行**归约 ⇒ 禁并行归约树）+ 建分箱网格
XfStatus Prepare(XfMesh mesh, XfMeshImpl** m, BinGrid& g, double tol, double lo[3], double hi[3])
{
    *m = XfMeshInt_Resolve(mesh);
    if (*m == nullptr) { return XF_BAD_PARAM; }            // 句柄非法
    if ((*m)->nodeNums < 1) { return XF_MESH_DEGENERATE; }  // 无节点 ⇒ 退化网格
    for (int32_t k = 0; k < 3; ++k) { lo[k] = (*m)->coords[k]; hi[k] = (*m)->coords[k]; }
    for (int64_t i = 1; i < (*m)->nodeNums; ++i) {
        const double* p = (*m)->coords + kCoordPerNode * i;
        for (int32_t k = 0; k < 3; ++k) {
            if (p[k] < lo[k]) { lo[k] = p[k]; } else if (p[k] > hi[k]) { hi[k] = p[k]; }
        }
    }
    return BuildGrid((*m)->coords, (*m)->nodeNums, lo, hi, tol, g);
}
/// 造一个候选（kind / order / 轴 / 不变点 / 平面偏移）
void MakeCand(XfSymmCand& c, int32_t kind, int32_t order, int32_t axis, const double ctr[3], double planeD)
{
    c.xf.kind = kind;
    c.xf.order = order;
    c.xf.dir[axis] = 1.0;
    c.xf.planeD = planeD;
    for (int32_t k = 0; k < 3; ++k) { c.xf.point[k] = ctr[k]; }
}
/// 生成候选变换（确定性纯函数：包围盒 + 主平面 + 坐标轴；镜像面按 (法向, 偏移) 去重）
int64_t BuildCandidates(const double lo[3], const double hi[3], bool rot, bool comp, XfSymmCand* out, int64_t cap)
{
    double ctr[3];
    for (int32_t k = 0; k < 3; ++k) { ctr[k] = 0.5 * (lo[k] + hi[k]); }
    int64_t n = 0;
    for (int32_t a = 0; a < 3; ++a) {
        for (int32_t w = 0; w < 3; ++w) {       // 包围盒 min/max 面 + 过中心主平面
            const double d = (w == 0) ? lo[a] : ((w == 1) ? hi[a] : ctr[a]);
            XfSymmCand c = {};
            MakeCand(c, XF_SYMM_MIRROR, 2, a, ctr, d);
            c.xf.point[a] = d;                 // 不变点取镜像面上一点
            bool dup = false;
            for (int64_t i = 0; i < n && !dup; ++i) {
                if (out[i].xf.kind != XF_SYMM_MIRROR || out[i].xf.planeD != c.xf.planeD) { continue; }
                dup = true;
                for (int32_t k = 0; k < 3 && dup; ++k) { dup = (out[i].xf.dir[k] == c.xf.dir[k]); }
            }
            if (!dup && n < cap) { out[n] = c; ++n; }
        }
        for (int32_t oi = 0; oi < 4; ++oi) {
            const int32_t ord = kRotOrders[oi];
            XfSymmCand c = {};
            MakeCand(c, XF_SYMM_ROT, ord, a, ctr, 0.0);
            if (rot && n < cap) { out[n++] = c; }
            MakeCand(c, XF_SYMM_ROT_MIRROR, 2 * ord, a, ctr, ctr[a]);
            if (comp && n < cap) { out[n++] = c; }
        }
    }
    return n;
}
/// 候选定序（主键 + 确定性平局打破 ⇒ 头注「无并列歧义」）
bool CandLess(const XfSymmCand& a, const XfSymmCand& b)
{
    if (a.matchRate != b.matchRate) { return a.matchRate > b.matchRate; }
    if (a.xf.kind != b.xf.kind) { return a.xf.kind < b.xf.kind; }
    if (a.xf.order != b.xf.order) { return a.xf.order < b.xf.order; }
    for (int32_t k = 0; k < 3; ++k) { if (a.xf.dir[k] != b.xf.dir[k]) { return a.xf.dir[k] < b.xf.dir[k]; } }
    if (a.xf.planeD != b.xf.planeD) { return a.xf.planeD < b.xf.planeD; }
    for (int32_t k = 0; k < 3; ++k) { if (a.xf.point[k] != b.xf.point[k]) { return a.xf.point[k] < b.xf.point[k]; } }
    return false;
}
}  // namespace

extern "C" {
/// 层内接缝：探测侧全流程（建候选 → 匹配统计 → 阈值筛选 → 定序 → 限流）
XfStatus XfSymmInt_ProbeCandidates(XfMesh mesh, bool includeRot, bool includeComp, double tol,
                                   double rateMin, int64_t limit, XfSymmCand* out, int64_t cap,
                                   int64_t* candNums)
{
    if (out == nullptr || candNums == nullptr) { return XF_BAD_PARAM; }
    XfMeshImpl* m = nullptr;
    double lo[3], hi[3];
    BinGrid g = {};
    const XfStatus st = Prepare(mesh, &m, g, tol, lo, hi);
    if (st != XF_OK) { return st; }   // BAD_PARAM / DEGENERATE / OOM ⇒ 失败不写出参
    const int64_t gen = BuildCandidates(lo, hi, includeRot, includeComp, out, cap);
    XfSymmCand good[kMaxCands] = {};
    int64_t n = 0;
    for (int64_t i = 0; i < gen; ++i) {
        int64_t broken = 0;
        double maxDev = 0.0;
        const int64_t matched = EvaluateCandidate(g, m->coords, m->nodeNums, tol, out[i].xf, nullptr,
                                                  0, nullptr, &broken, &maxDev);
        out[i].matchedPairs = matched;
        out[i].brokenNodes = broken;
        out[i].totalNodes = m->nodeNums;
        out[i].maxDev = maxDev;
        out[i].matchRate = static_cast<double>(matched) / static_cast<double>(m->nodeNums);
        if (out[i].matchRate >= rateMin && out[i].maxDev <= tol && n < kMaxCands) { good[n++] = out[i]; }
    }
    FreeGrid(g);
    std::stable_sort(good, good + n, CandLess);
    if (n > limit) { n = limit; }   // 限流保留匹配率最高者（截断的是最不像的那几个）
    for (int64_t i = 0; i < n; ++i) { out[i] = good[i]; }
    *candNums = n;
    return XF_OK;
}
/// 层内接缝：几何侧自查（节点集关于候选变换的镜像关系）+ 破坏节点清单
XfStatus XfSymmInt_GeometryCheck(XfMesh mesh, const XfSymmCand* cand, double tol, double rateMin,
                                 int32_t* geometryPass, XfSymmBreak* breaks, int64_t cap,
                                 int64_t* written, int64_t* total)
{
    if (cand == nullptr || geometryPass == nullptr || written == nullptr || total == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = nullptr;
    double lo[3], hi[3];
    BinGrid g = {};
    const XfStatus st = Prepare(mesh, &m, g, tol, lo, hi);
    if (st != XF_OK) { return st; }
    int64_t broken = 0;
    double maxDev = 0.0;
    const int64_t matched = EvaluateCandidate(g, m->coords, m->nodeNums, tol, cand->xf, breaks, cap,
                                              written, &broken, &maxDev);
    FreeGrid(g);
    *total = broken;
    const double rate = static_cast<double>(matched) / static_cast<double>(m->nodeNums);
    *geometryPass = (rate >= rateMin) ? 1 : 0;
    return XF_OK;
}
}  // extern "C"
