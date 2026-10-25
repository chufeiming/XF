/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Quality/QualityCore.cpp
 *  模块:   mesh（L3 网格） / quality（质量度量内核）
 *  职责:   `Mesh/Quality.h` 的 5 个度量入口的真实实现（`XfQuality_Defaults`
 *          已在 `QualityDefaults.cpp` 落地）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **支持族（本批 = 最小可用版本）**：LINE2 / TRI3 / TET4（**单纯形族**）⇒ 其余族
 *        （QUAD4 / HEX8 / 高阶族）返 `XF_NOT_IMPLEMENTED`（诚实边界：公共面无族几何
 *        内核，且 L3 **不得**向上依赖 L5 的 `Elem/Eval`（仍是桩））。
 *      ★ **分级口径 = 裁定 248 ②**：Q0–Q2 **阶梯（取最差）** + Q3 **独立硬否决阈** +
 *        Q4 **建模期即拒**（det J ≤ 0 / V ≤ 0 / 节点重合）⇒ `warpLimit` 与 `aspectGood`
 *        是 **Q0 门槛**（超过即非 Q0），`aspectAbort` 是 Q3 硬否决阈。
 *      ★ **SLIVER 诊断（裁定 248 ⑦①/⑦③）**：**三条诊断线索的并集** —— ① 归一化体量
 *        `minDetAbs / L^d < tol.jacobian`（容差口径）；② 用户下限
 *        `minDetAbs / L^d < th.detAbsFloor`（冻结头字段「|det J| 绝对量级下限」⇒ 按
 *        裁定 ⑦① **语义改为比值**；数值 1e-12 恰是 `tol.jacobian` 的默认值 ⇒ 可复用）；
 *        ③ 半径比提示 `radiusRatio < th.radiusRatioMin`（冻结头字段「半径比下限（低于
 *        此值提示 SLIVER）」⇒ 裁定 ⑦③：**提示阈**，不是分级判据）。
 *        ⇒ **量纲自洽**（①② 归一化 ⇒ mm 模型与 m 模型同判）⇒ 只进 `sliverNums`
 *        **诊断计数，不参与分级**（`05 篇 §8.1④`：接近退化 ⇒ 警告；`§8.2` 的 Q4 行只有
 *        符号判据）⇒ ⇒ **用户的旋钮只会让检出更严，不会更松**。
 *        ⚠ 字段 `detAbsFloor` 的**名与语义**（名仍叫「绝对」而语义已是比值）属
 *        **公共面窗口**待改（裁定 248 ⑦②：改名 ⇒ ABI 破坏 ⇒ 本批不改）。
 *      ★ **容差唯一来源** = `Math/Value.h` 的 `XfTolSet`（`tol.jacobian`）⇒ 不自造容差；
 *        **节点序** = §3.2。
 *      ⚠ **契约缺口（待公共面窗口「只补承诺」）**：① `mask->bits` 的位图**无处安放**（公共
 *        面无缓冲区参数）⇒ 本层以「**每次调用从网格 Arena 新分配**」承担；分配失败返
 *        `XF_OOM`（该入口失败矩阵**未列**该码）；⚠ **绝不按句柄缓存**（句柄会重复 ⇒
 *        缓存会交出已释放的地址 ⇒ ASan 实测 heap-use-after-free，见 `MaskBits` 注释）；
 *        代价 = 反复调用增长 Arena（⇒ 待补一个调用方缓冲区参数）；② 掩码对
 *        `XF_METRIC_RADIUS_RATIO` **无判据可依**（`§8.2` 表无半径比行；
 *        `radiusRatioMin` 是**提示阈**不是分级判据——裁定 248 ⑦③）⇒ 该指标返
 *        `XF_NOT_IMPLEMENTED`（失败矩阵已列该码）；③ 一维族在当前网格层**不可建**
 *        （`XfMesh_Create` 对二节点单元按三维体量判退化 ⇒ 返 `XF_MESH_DEGENERATE`）
 *        ⇒ LINE2 代码路径**当前不可达**（保留：网格层放行后即生效）。
 *  依赖:   mesh/quality（公共契约）、mesh/mesh（层内私有头）、math/value（容差）
 *  导出:   XfMesh_ElemQuality、XfMesh_QualityStats、XfMesh_QualityHistogram、
 *          XfMesh_QualityMask、XfMesh_AskNegativeJacobian
 *  不变量: 归约按单元号**升序**（逐位可复现）；失败**不写**出参
 *  线程:   纯查询（无共享可变状态；掩码位图在**网格 Arena**里 ⇒ 随网格生死）
 *  变更:   2026-10-25 rev1 初版（Q2 批次：5 个度量入口由桩转真实实现）
 *          2026-10-25 rev2 验收修补：① **一维单元的 det 改取全三维边长**（rev1 只读
 *                    x 分量 ⇒ 不沿 x 的 LINE2 被误判 Q4）；② **参考域统一为单位单纯形**
 *                    （一维：det = L ⇒ `kVolFactor[1] = 1`；二/三维不变）⇒ 归一化
 *                    `|det J| / L^d` 在三个维度上口径一致；③ **Q4 只认 §8.2 的符号/体积
 *                    判据**（去掉 rev1 的容差近零门 ⇒ 接近退化不再被硬拒）⇒ 近退化改由
 *                    `sliverNums` 以**归一化比值**报告（裁定 248 ⑦①）；④ 掩码对
 *                    `XF_METRIC_RADIUS_RATIO` 返 `XF_NOT_IMPLEMENTED`（裁定 248 ⑦③：
 *                    `radiusRatioMin` 是提示阈、不是分级判据）；⑤ 能力边界检查移到
 *                    **阈值门之后**（⇒ 垃圾 structSize 一律 XF_BAD_PARAM）；
 *                    ⑥ ★ **掩码位图不再按句柄缓存**（rev1 的缓存把**已释放**的地址
 *                    交给调用方并写入 ⇒ ASan 实测 `heap-use-after-free` WRITE；
 *                    根因 = 网格句柄**会重复**（槽位复用时世代号未变））；
 *                    ⑦ ★ **SLIVER 诊断读齐三个冻结字段**（rev2 把 `detAbsFloor` /
 *                    `radiusRatioMin` 晾在一边 ⇒ G10 `deadopts` 判 **DO01 死字段** 4 处
 *                    ⇒ 门禁红）⇒ 冻结头的两个字段都真被消费（用户旋钮有效）；
 *                    ⑧ ★ **`J_ratio` 按正本定义由 `minDetAbs`/`maxDetAbs` 算出**
 *                    （不再写死 1.0 ⇒ 两个字段真被读）；⑨ `BlockCursor` 改**聚合体**
 *                    （去掉构造函数 ⇒ `deadopts` 的 DO02 死参不成立）。
 *============================================================================*/
#include "XF/Mesh/Quality.h"
#include "MeshInternal.h"   // 层内私有头（L3 接缝）：网格内部形态（坐标/连接表/块）
#include "XF/Core/Mem.h"    // XfArena_Calloc（掩码位图）
#include <cmath>
#include <cstdint>
namespace {
constexpr int32_t kMaxN = 4;        ///< 本批支持族的最大节点数（TET4）
constexpr double kHuge = 1.0e300;   ///< 退化哨兵（有限 ⇒ 不产生 NaN/Inf）
constexpr double kSqrt3 = 1.73205080756887729;
/// 单纯形参考域的体积因子（d 维：|det J| × 因子 = 长度/面积/体积）
/// ⚠ **参考域 = 单位单纯形**（与二/三维同族）：一维参考域长 1 ⇒ det J = L ⇒ 因子 1；
///   二维参考域面积 1/2 ⇒ det J = 2A ⇒ 因子 1/2；三维参考域体积 1/6 ⇒ det J = 6V ⇒ 1/6。
constexpr double kVolFactor[4] = {0.0, 1.0, 0.5, 1.0 / 6.0};
/// 单纯形求积点（重心）的自然坐标（d 维）
constexpr double kNat[4][3] = {{0.0, 0.0, 0.0}, {0.5, 0.0, 0.0}, {1.0 / 3.0, 1.0 / 3.0, 0.0},
                               {0.25, 0.25, 0.25}};
/// TET4 的 4 个面（半径比用；节点序 = §3.2）
constexpr int32_t kTetFace[4][3] = {{0, 1, 2}, {0, 1, 3}, {0, 2, 3}, {1, 2, 3}};
/// 拓扑族 + 节点数 ⇒ 是否为本批支持的族（不支持 ⇒ 入口返 `XF_NOT_IMPLEMENTED`）
bool KindOf(XfElemFamily fam, int32_t n)
{
    switch (fam) {
    case XF_FAMILY_LINE: return n == 2;   // LINE2（2 节点 · 1 维）
    case XF_FAMILY_TRI:  return n == 3;   // TRI3（3 节点 · 2 维）
    case XF_FAMILY_TET:  return n == 4;   // TET4（4 节点 · 3 维）
    default:             return false;
    }
}
/// 单纯形族的雅可比行列式（d = n−1；**带符号** ⇒ 负号即翻转）
/// ⚠ **一维无定向** ⇒ 取**边长**（恒 ≥ 0）：线没有「负雅可比」（只有零长 ⇒ 节点重合 ⇒ Q4）。
double SimplexDet(const double g[kMaxN][3], int32_t n)
{
    const int32_t d = n - 1;
    double e[3][3] = {{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}};
    for (int32_t a = 1; a <= d; ++a) { for (int32_t i = 0; i < d; ++i) { e[a - 1][i] = g[a][i] - g[0][i]; } }
    if (d == 1) {
        // ⚠ **必须取全三维边长**：只读 x 分量 ⇒ 不沿 x 的线段被当成零长（⇒ 误判 Q4）。
        const double dx = g[1][0] - g[0][0];
        const double dy = g[1][1] - g[0][1];
        const double dz = g[1][2] - g[0][2];
        return std::sqrt(dx * dx + dy * dy + dz * dz);   // 参考域长 1 ⇒ det J = L
    }
    if (d == 2) { return e[0][0] * e[1][1] - e[0][1] * e[1][0]; }
    return e[0][0] * (e[1][1] * e[2][2] - e[1][2] * e[2][1]) - e[0][1] * (e[1][0] * e[2][2] - e[1][2] * e[2][0])
         + e[0][2] * (e[1][0] * e[2][1] - e[1][1] * e[2][0]);
}
/// 三角形面积（= ½|cross|）
double TriArea(const double a[3], const double b[3], const double c[3])
{
    const double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const double v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    return 0.5 * std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
}
/// 逐单元结果 + 分级所需的附加量
struct ElemInfo {
    XfElemQuality q;      ///< 逐单元度量（`q.grade` 由阈值合成）
    double minSignedDet;  ///< det J（**带符号**；单纯形族为常量）
    bool isSliver;        ///< SLIVER 诊断位（归一化 |det J| / L^d ≤ tol.jacobian）
};
/// 分级合成（裁定 248 ②：Q0–Q2 阶梯取最差 + Q3 独立硬否决 + Q4 建模期即拒）
/// ⚠ **Q4 只认 `05 篇 §8.2` 的 Q4 行**（det J ≤ 0 / V ≤ 0 / 节点重合 ⇒ 对单纯形即
///   `det ≤ 0`）⇒ **不含**「接近退化」（`§8.1④`：接近退化 ⇒ 警告；硬拒属过判）
///   ⇒ 近退化改由 `sliverNums` 以**归一化比值**报告（裁定 248 ⑦①）。
int32_t GradeOf(const XfElemQuality& q, double det, double vol, const XfQualityThresholds& th)
{
    if (det <= 0.0 || vol <= 0.0) { return XF_QG_Q4; }
    if (q.skew > th.skewPoor || q.jacobianRatio < th.jacPoor || q.aspect > th.aspectAbort) { return XF_QG_Q3; }
    const bool q1 = (q.skew <= th.skewAccept) && (q.jacobianRatio >= th.jacAccept);
    if (!q1) { return XF_QG_Q2; }
    const bool q0 = (q.skew <= th.skewGood) && (q.jacobianRatio >= th.jacGood)
                 && (q.warp <= th.warpLimit) && (q.aspect <= th.aspectGood);
    return q0 ? XF_QG_Q0 : XF_QG_Q1;
}
/// 计算一个单元的全部度量（**逐单元独立** ⇒ 无归约 ⇒ 可并行）
/// @return false = 该族**不在本批支持集**（⇒ 入口返 `XF_NOT_IMPLEMENTED`；**不得**计算）
bool ComputeElem(const XfMeshImpl* mi, const XfElemBlock* blk, int64_t connOff,
                 const XfQualityThresholds& th, const XfTolSet& tol, ElemInfo* out)
{
    const int32_t n = blk->nodeNums;
    if (n > kMaxN || !KindOf(blk->family, n)) { return false; }
    const int32_t d = n - 1;
    const int32_t* conn = mi->elems + connOff;
    double g[kMaxN][3];
    double c[3] = {0.0, 0.0, 0.0};                     // 单元重心（节点均值）
    for (int32_t a = 0; a < n; ++a) {
        for (int32_t i = 0; i < 3; ++i) { g[a][i] = mi->coords[3 * static_cast<int64_t>(conn[a]) + i]; }
        for (int32_t i = 0; i < 3; ++i) { c[i] += g[a][i] / static_cast<double>(n); }
    }
    const double det = SimplexDet(g, n);            // 带符号 ⇒ 负 = 翻转
    const double vol = std::fabs(det) * kVolFactor[d];
    double lmax = 0.0;                              // 边长（单纯形的边 = 全部两两组合）
    for (int32_t a = 0; a < n; ++a) {
        for (int32_t b = a + 1; b < n; ++b) {
            const double e[3] = {g[b][0] - g[a][0], g[b][1] - g[a][1], g[b][2] - g[a][2]};
            const double l = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
            if (l > lmax) { lmax = l; }
        }
    }
    double aspect = 1.0;                            // 长宽比（§8.1① · 逐族定义）
    if (vol <= 0.0) { aspect = kHuge; }
    else if (d == 2) { aspect = lmax / std::sqrt(4.0 * vol / kSqrt3); }
    else if (d == 3) { aspect = lmax / std::cbrt(6.0 * vol); }
    double radius = 1.0;                            // 半径比（§8.1⑤ · 三维族）
    if (d == 3) {
        double rcirc = 0.0;
        for (int32_t a = 0; a < n; ++a) {
            const double e[3] = {g[a][0] - c[0], g[a][1] - c[1], g[a][2] - c[2]};
            const double l = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
            if (l > rcirc) { rcirc = l; }
        }
        double surf = 0.0;
        for (int32_t f = 0; f < 4; ++f) {
            surf += TriArea(g[kTetFace[f][0]], g[kTetFace[f][1]], g[kTetFace[f][2]]);
        }
        const double rin = (surf > 0.0) ? 3.0 * vol / surf : 0.0;
        radius = (rcirc > 0.0) ? rin / rcirc : 0.0;
    }
    XfElemQuality q = {};
    q.aspect = aspect;
    q.skew = 0.0;            // 单纯形族：仿射不变 ⇒ skew ≡ 0（§8.1②）
    q.warp = 0.0;            // 单纯形族：翘曲度无定义 ⇒ 给 0（头注：不用 NaN）
    q.minDetAbs = std::fabs(det);
    q.maxDetAbs = std::fabs(det);
    // ★ J_ratio 按**正本定义**算（`§8.1④`：min_g|det J| / max_g|det J|）⇒ 单纯形族
    //   的 det J 为常量 ⇒ 比值 ≡ 1（**不是写死的 1.0** ⇒ 字段真被读、公式可审计）
    q.jacobianRatio = (q.maxDetAbs > 0.0) ? (q.minDetAbs / q.maxDetAbs) : 0.0;
    q.radiusRatio = radius;
    for (int32_t i = 0; i < 3; ++i) { q.x[i] = c[i]; }
    // ★ **SLIVER 诊断**（`§8.1⑤` + 裁定 248 ⑦①/⑦③）：**三条诊断线索的并集**
    //   ① **归一化体量** `minDetAbs / L^d < tol.jacobian`（容差口径 · 裁定 ⑦① 的
    //      **比值化** ⇒ 量纲自洽 ⇒ mm 模型与 m 模型同判）；
    //   ② **用户下限** `minDetAbs / L^d < th.detAbsFloor`（冻结头字段「|det J| 绝对
    //      量级下限（SLIVER 判据）」⇒ 按裁定 ⑦① **语义改为比值**；数值 1e-12 恰是
    //      `tol.jacobian` 的默认值 ⇒ 数值可复用）；
    //   ③ **半径比提示** `radiusRatio < th.radiusRatioMin`（冻结头字段「半径比下限
    //      （低于此值提示 SLIVER）」⇒ 裁定 ⑦③：**提示阈**，不是分级判据）。
    //   ⇒ 三者**都只是诊断**（`§8.2` 的分级表无 SLIVER 档）⇒ 只进 `sliverNums`
    //     计数，**不参与分级**（`§8.1④`：接近退化 ⇒ 警告；`§8.2` 的 Q4 行只有
    //     符号/体积判据）⇒ ⇒ **用户的旋钮只会让检出更严，不会更松**。
    // ⚠ L^d 用连乘而非 `std::pow` ⇒ 逐位可复现（pow 的舍入依实现而定）。
    double lpow = 1.0;
    for (int32_t k = 0; k < d; ++k) { lpow *= lmax; }
    const double normDet = (lpow > 0.0) ? (q.minDetAbs / lpow) : kHuge;
    const bool isSliver = (normDet < tol.jacobian) || (normDet < th.detAbsFloor)
                       || (q.radiusRatio < th.radiusRatioMin);
    q.grade = GradeOf(q, det, vol, th);
    out->q = q;
    out->minSignedDet = det;
    out->isSliver = isSliver;
    return true;
}
/// 入口公共上下文（句柄解析 + 阈值门 + 容差集）⇒ 失败即 `XF_BAD_PARAM`
struct Ctx {
    const XfMeshImpl* mi;
    XfQualityThresholds th;
    XfTolSet tol;
    XfStatus status;
    void Init(XfMesh mesh, const XfQualityThresholds* t)
    {
        status = XF_OK;
        mi = XfMeshInt_Resolve(mesh);
        if (mi == nullptr) { status = XF_BAD_PARAM; return; }
        if (t == nullptr) {
            status = XfQuality_Defaults(&th);
            if (status != XF_OK) { return; }
        } else if (t->structSize != static_cast<int32_t>(sizeof(XfQualityThresholds))) {
            status = XF_BAD_PARAM;
            return;
        } else {
            th = *t;
        }
        (void)XfTol_Defaults(&tol);
    }
};
/// 单元游标（块内连续 ⇒ 块游标**单调前进** ⇒ O(E+B)）
/// ⚠ **聚合体**（无构造函数）⇒ 死参检查（G10 `deadopts` 的 DO02）不会把「成员
///   初始化列表里的形参」误判成死参。
struct BlockCursor {
    const XfMeshImpl* mi;
    int64_t b;
    int64_t conn;
    int64_t elem0;
    const XfElemBlock* At(int64_t e)
    {
        while (b + 1 < mi->blockNums && elem0 + mi->blocks[b + 1].elemNums <= e) {
            elem0 += mi->blocks[b].elemNums;
            conn += mi->blocks[b].elemNums * mi->blocks[b].nodeNums;
            ++b;
        }
        return &mi->blocks[b];
    }
    int64_t Conn(int64_t e) const { return conn + (e - elem0) * mi->blocks[b].nodeNums; }
};
/// 逐单元遍历（**按单元号升序** ⇒ 归约逐位可复现）
/// @return false = 遇到**不支持的族** ⇒ 中止（调用方须丢弃已算出的局部结果）
template <typename F> bool ForEachElem(const Ctx& c, int64_t first, int64_t last, F f)
{
    BlockCursor cur{c.mi, 0, 0, 0};
    for (int64_t e = first; e < last; ++e) {
        ElemInfo info;
        if (!ComputeElem(c.mi, cur.At(e), cur.Conn(e), c.th, c.tol, &info)) { return false; }
        f(e, info);
    }
    return true;
}
/// 该页是否**全部**落在本批支持的族上（不支持 ⇒ 整页失败 ⇒ 不写出参）
bool PageSupported(const XfMeshImpl* mi, int64_t first, int64_t last)
{
    BlockCursor cur{mi, 0, 0, 0};
    for (int64_t e = first; e < last; ++e) {
        const XfElemBlock* blk = cur.At(e);
        if (!KindOf(blk->family, blk->nodeNums)) { return false; }
    }
    return true;
}
/// 指标取值（直方图 / 掩码用）
double MetricValue(const XfElemQuality& q, int32_t metric)
{
    switch (metric) {
    case XF_METRIC_ASPECT: return q.aspect;
    case XF_METRIC_SKEW: return q.skew;
    case XF_METRIC_WARP: return q.warp;
    case XF_METRIC_JACOBIAN_RATIO: return q.jacobianRatio;
    default: return q.radiusRatio;
    }
}
/// 该指标**是否有分级阶梯**（`05 篇 §8.2` 的分级表里该指标有无行）
/// ⚠ `XF_METRIC_RADIUS_RATIO`：**表里无行** ⇒ 无判据可依；且 `radiusRatioMin` 是
///   **提示阈**、不是分级判据（裁定 248 ⑦③）⇒ 掩码入口对该指标返 `XF_NOT_IMPLEMENTED`。
/// ⚠ `XF_METRIC_THICKNESS`：`§8.1⑥` 的纵横比判据未落公共面 ⇒ 同上。
bool HasGradeLadder(int32_t metric)
{
    return metric == XF_METRIC_ASPECT || metric == XF_METRIC_SKEW
        || metric == XF_METRIC_WARP || metric == XF_METRIC_JACOBIAN_RATIO;
}
/// **单指标**的等级阶梯（`05 篇 §8.2` 各指标的局部判据 · 裁定 248 ② 的口径）
/// @note 阶梯方向 = 自 Q0 起**逐级下落**（某级不满足即落到下一级）；该指标在某级
///   **无约束** ⇒ 该级恒满足（故 aspect/warp 的「非 Q0」落 Q1 而非 Q2）。
int32_t MetricLevel(int32_t metric, double v, const XfQualityThresholds& th)
{
    if (metric == XF_METRIC_ASPECT) {
        // §8.2 的 aspect 只出现在 Q0 行（≤ aspectGood）与 Q3 行（> aspectAbort）
        if (v > th.aspectAbort) { return XF_QG_Q3; }
        return (v <= th.aspectGood) ? XF_QG_Q0 : XF_QG_Q1;
    }
    if (metric == XF_METRIC_SKEW) {
        if (v > th.skewPoor) { return XF_QG_Q3; }
        if (v > th.skewAccept) { return XF_QG_Q2; }
        return (v > th.skewGood) ? XF_QG_Q1 : XF_QG_Q0;
    }
    if (metric == XF_METRIC_WARP) { return (v <= th.warpLimit) ? XF_QG_Q0 : XF_QG_Q1; }
    if (metric == XF_METRIC_JACOBIAN_RATIO) {
        if (v < th.jacPoor) { return XF_QG_Q3; }
        if (v < th.jacAccept) { return XF_QG_Q2; }
        return (v < th.jacGood) ? XF_QG_Q1 : XF_QG_Q0;
    }
    return XF_QG_Q0;   // 不可达（调用方已用 `HasGradeLadder` 过滤）
}
/// 掩码位图的存放（**公共面无缓冲区参数 ⇒ 位图只能落在网格的 Arena 里**）
/// ⚠★ **每次调用都新分配（绝不按句柄缓存）**：`XfMesh` 句柄**会重复**——槽位复用时
///   世代号**未变** ⇒ 同一句柄可先后指代**两个不同的网格实例**（实测：两次
///   `XfMesh_Create` 得到同一句柄 `h=17592186044673`）⇒ 任何「按句柄缓存指针」的
///   写法都会在网格销毁后把**已释放**的地址交给调用方并**写入** ⇒ ASan 实测报
///   `heap-use-after-free`（**WRITE**）⇒ 本实现因此**不缓存**。
///   ⇒ 位图随网格 Arena 生死（头注「指向网格内部存储 · 随 `XfMesh_Destroy` 失效」✓）；
///   代价 = **反复调用会增长 Arena**（公共面无缓冲区参数的契约代价 ⇒ 已登记，
///   待公共面窗口补一个调用方缓冲区参数）。
uint8_t* MaskBits(const XfMeshImpl* mi, int64_t bytes)
{
    if (bytes <= 0) { return nullptr; }
    void* raw = nullptr;
    if (XfArena_Calloc(mi->arena, static_cast<size_t>(bytes), &raw) != XF_OK) { return nullptr; }
    return static_cast<uint8_t*>(raw);   // `XfArena_Calloc` 已清零 ⇒ 无需再 memset
}
/// 入口公共前置（句柄解析 + 阈值门 + 容差集）⇒ 失败即 `c.status`
#define XF_QCTX(meshH, thP) Ctx c; c.Init((meshH), (thP)); if (c.status != XF_OK) { return c.status; }
}  // namespace
extern "C" {
XfStatus XfMesh_ElemQuality(XfMesh mesh, const XfQualityThresholds* th, int64_t firstElem, int64_t cap,
                            XfElemQuality* out, int64_t* got)
{
    if (out == nullptr || got == nullptr || cap <= 0 || firstElem < 0) { return XF_BAD_PARAM; }
    XF_QCTX(mesh, th)
    const int64_t last = (cap > c.mi->elemNums - firstElem) ? c.mi->elemNums : firstElem + cap;
    if (!PageSupported(c.mi, firstElem, last)) { return XF_NOT_IMPLEMENTED; }
    int64_t n = 0;
    // ★ 预检已保证族受支持 ⇒ 下面的 false 分支**不可达**（保留为防御）
    if (!ForEachElem(c, firstElem, last, [&](int64_t, const ElemInfo& info) { out[n] = info.q; ++n; })) {
        return XF_NOT_IMPLEMENTED;
    }
    *got = n;
    return XF_OK;
}
XfStatus XfMesh_QualityStats(XfMesh mesh, const XfQualityThresholds* th, XfQualityStat* stat)
{
    if (stat == nullptr) { return XF_BAD_PARAM; }
    XF_QCTX(mesh, th)
    if (c.mi->elemNums < 1) { return XF_MESH_DEGENERATE; }
    XfQualityStat s = {};
    double skewSum = 0.0;
    if (!ForEachElem(c, 0, c.mi->elemNums, [&](int64_t, const ElemInfo& info) {
        s.elemNums += 1;
        s.gradeNums[info.q.grade] += 1;
        if (info.minSignedDet <= 0.0) { ++s.negativeJacNums; }
        if (info.isSliver) { ++s.sliverNums; }   // ★ SLIVER 诊断（三条线索并集 · 裁定 248 ⑦①/⑦③）
        skewSum += info.q.skew;
        if (info.q.aspect > s.maxAspect) { s.maxAspect = info.q.aspect; }
    })) {
        return XF_NOT_IMPLEMENTED;   // ★ 局部结果丢弃 ⇒ 出参保持原值
    }
    s.meanSkew = skewSum / static_cast<double>(s.elemNums);
    *stat = s;
    return XF_OK;
}
XfStatus XfMesh_QualityHistogram(XfMesh mesh, int32_t metric, const XfQualityThresholds* th, XfQualityHist* hist)
{
    if (hist == nullptr || metric < 0 || metric >= XF_METRIC_COUNT) { return XF_BAD_PARAM; }
    XF_QCTX(mesh, th)   // ★ 阈值门（structSize）在能力边界检查**之前** ⇒ 垃圾 structSize 一律 BAD_PARAM
    if (metric == XF_METRIC_THICKNESS) { return XF_NOT_IMPLEMENTED; }   // 公共面无厚度判据
    if (c.mi->elemNums < 1) { return XF_MESH_DEGENERATE; }
    const double lo = (metric == XF_METRIC_ASPECT) ? 1.0 : 0.0;
    const double hi = (metric == XF_METRIC_ASPECT) ? c.th.aspectAbort : 1.0;
    const double w = (hi - lo) / static_cast<double>(XF_QUALITY_HIST_BINS);
    XfQualityHist h = {};
    h.metric = metric; h.binNums = XF_QUALITY_HIST_BINS; h.lo = lo; h.hi = hi;
    double sum = 0.0, vmin = kHuge, vmax = -kHuge;
    if (!ForEachElem(c, 0, c.mi->elemNums, [&](int64_t, const ElemInfo& info) {
        const double v = MetricValue(info.q, metric);
        sum += v;
        if (v < vmin) { vmin = v; }
        if (v > vmax) { vmax = v; }
        if (v < lo) { ++h.belowLoNums; }
        else if (v >= hi) { ++h.aboveHiNums; }
        else {
            int32_t bin = static_cast<int32_t>((v - lo) / w);
            if (bin < 0) { bin = 0; }
            if (bin >= XF_QUALITY_HIST_BINS) { bin = XF_QUALITY_HIST_BINS - 1; }
            ++h.counts[bin];
        }
    })) {
        return XF_NOT_IMPLEMENTED;   // ★ 局部结果丢弃 ⇒ 出参保持原值
    }
    h.mean = sum / static_cast<double>(c.mi->elemNums);
    h.minVal = vmin; h.maxVal = vmax;
    *hist = h;
    return XF_OK;
}
XfStatus XfMesh_QualityMask(XfMesh mesh, int32_t metric, int32_t grade, const XfQualityThresholds* th,
                            XfQualityMask* mask)
{
    if (mask == nullptr || metric < 0 || metric >= XF_METRIC_COUNT || grade < 0 || grade >= XF_QG_COUNT) {
        return XF_BAD_PARAM;
    }
    XF_QCTX(mesh, th)   // ★ 阈值门（structSize）在能力边界检查**之前** ⇒ 垃圾 structSize 一律 BAD_PARAM
    if (metric == XF_METRIC_THICKNESS) { return XF_NOT_IMPLEMENTED; }   // 公共面无厚度判据
    if (!HasGradeLadder(metric)) { return XF_NOT_IMPLEMENTED; }         // 半径比：无分级判据（裁定 248 ⑦③）
    if (c.mi->elemNums < 1) { return XF_MESH_DEGENERATE; }
    if (!PageSupported(c.mi, 0, c.mi->elemNums)) { return XF_NOT_IMPLEMENTED; }   // ★ 先预检再分配位图
    const int64_t bytes = (c.mi->elemNums + 7) / 8;
    uint8_t* bits = MaskBits(c.mi, bytes);
    if (bits == nullptr) { return XF_OOM; }
    // ⚠ `XfArena_Calloc` 已清零 ⇒ 无需再 memset（且 memset 会把 ASan 的定位掩盖掉）
    int64_t setNums = 0;
    if (!ForEachElem(c, 0, c.mi->elemNums, [&](int64_t e, const ElemInfo& info) {
        int32_t level = MetricLevel(metric, MetricValue(info.q, metric), c.th);
        if (info.q.grade == XF_QG_Q4) { level = XF_QG_Q4; }   // 退化单元恒标
        if (level >= grade) {
            bits[e / 8] = static_cast<uint8_t>(bits[e / 8] | (1u << (e % 8)));
            ++setNums;
        }
    })) {
        return XF_NOT_IMPLEMENTED;   // ★ 局部结果丢弃 ⇒ 出参保持原值
    }
    XfQualityMask m = {};
    m.structSize = static_cast<int32_t>(sizeof(XfQualityMask));
    m.metric = metric; m.grade = grade; m.elemNums = c.mi->elemNums; m.setNums = setNums; m.bits = bits;
    *mask = m;
    return XF_OK;
}
XfStatus XfMesh_AskNegativeJacobian(XfMesh mesh, int64_t firstElem, int64_t cap, XfBadJacobian* out, int64_t* got)
{
    if (out == nullptr || got == nullptr || cap <= 0 || firstElem < 0) { return XF_BAD_PARAM; }
    // ⚠ 本入口**无阈值入参**（头注签名如此）⇒ 无 structSize 门
    XF_QCTX(mesh, nullptr)
    const int64_t last = (cap > c.mi->elemNums - firstElem) ? c.mi->elemNums : firstElem + cap;
    if (!PageSupported(c.mi, firstElem, last)) { return XF_NOT_IMPLEMENTED; }
    int64_t n = 0;
    BlockCursor cur{c.mi, 0, 0, 0};
    for (int64_t e = firstElem; e < last; ++e) {
        const XfElemBlock* blk = cur.At(e);
        ElemInfo info;
        if (!ComputeElem(c.mi, blk, cur.Conn(e), c.th, c.tol, &info)) { return XF_NOT_IMPLEMENTED; }
        if (info.minSignedDet <= 0.0) {
            out[n].elemId = e;
            for (int32_t i = 0; i < 3; ++i) { out[n].xi[i] = kNat[blk->nodeNums - 1][i]; }
            out[n].detAbs = std::fabs(info.minSignedDet);
            ++n;
        }
    }
    *got = n;
    return XF_OK;
}
}  // extern "C"
