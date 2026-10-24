/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Symmetry/SymmetryApi.cpp
 *  模块:   mesh（L3 网格） / symmetry（公共面 · 四入口与每网格状态表）
 *  职责:   `Mesh/Symmetry.h` 全部四个入口的真实实现：`XfSymm_Defaults` /
 *          `XfMesh_ProbeSymmetry` / `XfMesh_VerifySymmetry` /
 *          `XfMesh_AskSymmetryBreaks`；并持有**每网格的定长状态表**
 *          （候选视图 + 已签发候选集 + 最近一次校验结果）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **只探测不建议（ADR-05-8）**：只给候选与破坏清单，不提供任何「施加
 *      对称边界」的入口 ⇒ 决定权在使用者。
 *      **状态表是定长数组、零堆分配** ⇒ 候选视图随网格销毁而失效，但**永不
 *      悬空**（失效语义由 `XfMesh_AskGen` 判定，与头注一致）。
 *      **前置闸（候选不得自造）**：校验入口只接受**本网格最近一次探测签发过**
 *      的候选 ⇒ 以「变换逐字段相同」为凭（自造候选的变换无签发记录 ⇒ 被拒）。
 *      **五项链路的归属切开**：本层只判**几何/拓扑侧**（节点集镜像）；载荷/
 *      约束/材料/接触/后验由各拥有层经 `XfSymmVtable` 回调给出 ⇒ 本层**不
 *      向上依赖**（depscan D001 不判红）。
 *      **失败出参通则**：除 `XF_OVERFLOW`（唯一豁免）外，一切失败**不写**出参。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/symmetry（公共契约）、mesh/mesh（包围盒查询）、core/handle
 *  导出:   XfSymm_Defaults、XfMesh_ProbeSymmetry、XfMesh_VerifySymmetry、
 *          XfMesh_AskSymmetryBreaks
 *  不变量: 候选按 (matchRate 降, kind 升, order 升) 定序；`parityState` 由本层
 *          产出时恒为 `XF_SYMM_PARITY_UNVERIFIED`；失败时任何出参保持原值
 *  线程:   状态表 ctx-confined（写路径仅 Probe / Verify）；读路径可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（S2-MESH-SYMMETRY 批次 2：四入口由桩转真实实现）
 *      2026-10-24  rev2  负责人验收修补：补 `XfSymmVtable.structSize` 门
 *                    （冻结头明写「必须 ==」⇒ 不校验 ⇒ 旧版 vtable ⇒ 越界读 + 垃圾函数指针）
 *============================================================================*/
#include "XF/Mesh/Symmetry.h"
#include "XF/Core/Handle.h"
#include "XF/Math/Value.h"

#include "SymmetryInternal.h"   // 本族接缝声明（唯一事实源 · 定义在 SymmetryCore.cpp）

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
constexpr int64_t kStateCandCap = 33;             ///< 每状态留存候选数上限（与核心层一致）
constexpr int32_t kStateCap = 32;                 ///< 状态槽数（固定容量 ⇒ 耗尽报 XF_OOM）
constexpr int64_t kStoreCap = 128;                ///< 每状态留存破坏清单条数上限
constexpr int64_t kDefaultCandLimit = 16;         ///< `maxCandidateNums == 0` ⇒ 内核默认 16
constexpr double kDefaultMatchRate = 0.98;        ///< 默认匹配率下限（头注）
/// 每网格的对称性状态（**定长表**：本族零堆分配 ⇒ 视图不会悬空）
struct SymmState {
    uint32_t slot;                               ///< 网格槽号
    uint32_t slotGen;                            ///< 句柄世代号（槽复用时 +1）
    double   tol;                                ///< 最近一次探测的偏差容差 [m]
    double   rateMin;                            ///< 最近一次探测的匹配率下限
    int64_t  candNums;                           ///< 已签发候选数
    XfSymmCand cands[kStateCandCap];             ///< 候选视图（探测入口返回的指针指向此处）
    uint8_t  used;                               ///< 1 = 槽已占用
    uint8_t  hasVerify;                          ///< 1 = 已校验过（`Ask` 的前置）
    XfSymmVerifyReport report;                   ///< 最近一次校验报告
    int64_t  storeNums;                          ///< 留存清单条数
    XfSymmBreak breaks[kStoreCap];               ///< 留存清单（按 (item, entityId) 升序）
};
/// 状态表（**函数内 static** ⇒ 初始化线程安全，且不触发 lint L013）
SymmState* StateTable()
{
    static SymmState table[kStateCap];
    return table;
}
/// 取（必要时新建）该网格的状态槽（**按槽号**索引：槽号在存活网格间唯一 ⇒
/// 槽被复用即说明旧网格已死 ⇒ 覆写是安全的；固定容量耗尽 ⇒ 明确的 `XF_OOM`）
XfStatus AcquireState(uint32_t slot, uint32_t slotGen, SymmState** out)
{
    SymmState* t = StateTable();
    SymmState* pick = nullptr;
    for (int32_t i = 0; i < kStateCap; ++i) {
        if (t[i].used != 0u && t[i].slot == slot) { pick = &t[i]; break; }   // 同槽 ⇒ 复用
        if (pick == nullptr && t[i].used == 0u) { pick = &t[i]; }            // 空闲槽
    }
    if (pick == nullptr) { return XF_OOM; }   // 固定容量耗尽（不静默复用别人的槽）
    pick->used = 1u;
    pick->slot = slot;
    pick->slotGen = slotGen;
    pick->candNums = 0;
    pick->hasVerify = 0u;
    pick->storeNums = 0;
    pick->tol = 0.0;
    pick->rateMin = 0.0;
    *out = pick;
    return XF_OK;
}
/// 查该网格的状态（未探测过 ⇒ NULL）
SymmState* FindState(uint32_t slot, uint32_t slotGen)
{
    SymmState* t = StateTable();
    for (int32_t i = 0; i < kStateCap; ++i) {
        if (t[i].used != 0u && t[i].slot == slot && t[i].slotGen == slotGen) { return &t[i]; }
    }
    return nullptr;
}
/// 候选是否来自本网格的签发记录（**变换与证据逐字段相同** ⇒ 自造候选被拒）
bool Issued(const SymmState* s, const XfSymmCand& c)
{
    for (int64_t i = 0; i < s->candNums; ++i) {
        const XfSymmCand& k = s->cands[i];
        if (k.xf.kind != c.xf.kind || k.xf.order != c.xf.order) { continue; }
        if (k.xf.planeD != c.xf.planeD) { continue; }
        bool same = true;
        for (int32_t j = 0; j < 3; ++j) {
            if (k.xf.dir[j] != c.xf.dir[j] || k.xf.point[j] != c.xf.point[j]) { same = false; break; }
        }
        if (!same) { continue; }
        // 证据字段（匹配率 / 最大偏差 / 点对数 / 总节点 / 破坏节点）同样须逐字段相同：
        // 「候选不得自造」覆盖**整个候选**，不只变换 ⇒ 调用方无法自造一份好看的证据。
        return k.matchRate == c.matchRate && k.maxDev == c.maxDev
            && k.matchedPairs == c.matchedPairs && k.totalNodes == c.totalNodes
            && k.brokenNodes == c.brokenNodes;
    }
    return false;
}
/// 留存清单定序（按 (item, entityId, kind, deviation) 升序 ⇒ `Ask` 视图有序且**无并列**；
/// 后两键只是并列时的确定性平局打破，头注要求的「按 entityId 升序」仍是主序）
bool BreakLess(const XfSymmBreak& a, const XfSymmBreak& b)
{
    if (a.item != b.item) { return a.item < b.item; }
    if (a.entityId != b.entityId) { return a.entityId < b.entityId; }
    if (a.kind != b.kind) { return a.kind < b.kind; }
    return a.deviation < b.deviation;
}
/// 取第 `item` 项的语义校验回调（未注册 ⇒ NULL ⇒ 记 −1「未注册」）
XfSymmCheckFn PickFn(const XfSymmVtable* vt, int32_t item)
{
    if (vt == nullptr) { return nullptr; }
    switch (item) {
    case XF_SYMCHK_LOAD:       return vt->checkLoad;
    case XF_SYMCHK_CONSTRAINT: return vt->checkConstraint;
    case XF_SYMCHK_MATERIAL:   return vt->checkMaterial;
    case XF_SYMCHK_CONTACT:    return vt->checkContact;
    case XF_SYMCHK_POST:       return vt->checkPost;
    default:                   return nullptr;
    }
}
/// 保留比例（千分数）= 1000 / 群阶（四舍五入；头注：500=1/2、250=1/4、125=1/8）
int32_t KeepPermille(int32_t order)
{
    return (order < 1) ? 0 : static_cast<int32_t>((1000 + order / 2) / order);
}
}  // namespace

extern "C" {
XfStatus XfSymm_Defaults(XfSymmProbeOpts* opts)
{
    if (opts == nullptr) { return XF_BAD_PARAM; }   // 冻结头：opts 为 NULL ⇒ 不写出参
    XfTolSet tol = {};
    const XfStatus st = XfTol_Defaults(&tol);
    if (st != XF_OK) { return st; }
    XfSymmProbeOpts o = {};
    o.structSize = static_cast<int32_t>(sizeof(XfSymmProbeOpts));
    o.matchRateMin = kDefaultMatchRate;   // 头注：默认 0.98
    o.maxDevTol = tol.face;               // 头注：偏差容差**只能取自 tol.face**
    o.maxCandidateNums = 0;               // 0 = 内核默认 16
    o.includeRot = 0;                     // 0 = 只探测镜像（头注的默认档）
    o.includeComp = 0;
    *opts = o;
    return XF_OK;
}

XfStatus XfMesh_ProbeSymmetry(XfMesh mesh, const XfSymmProbeOpts* opts, const XfSymmCand** cands,
                               int64_t* candNums)
{
    if (cands == nullptr) { return XF_BAD_PARAM; }
    XfSymmProbeOpts o = {};
    XfStatus st = XfSymm_Defaults(&o);
    if (st != XF_OK) { return st; }
    if (opts != nullptr) {
        if (opts->structSize != static_cast<int32_t>(sizeof(XfSymmProbeOpts))) {
            return XF_BAD_PARAM;                           // structSize 门
        }
        if (opts->maxCandidateNums < 0) { return XF_BAD_PARAM; }   // 头注：<0 非法
        if (!std::isfinite(opts->matchRateMin) || opts->matchRateMin < 0.0
            || opts->matchRateMin > 1.0) { return XF_BAD_PARAM; }
        if (!std::isfinite(opts->maxDevTol) || opts->maxDevTol < 0.0) { return XF_BAD_PARAM; }
        o = *opts;
    }
    double lo[3], hi[3];
    st = XfMesh_Bounds(mesh, lo, hi);            // 句柄非法 ⇒ BAD_PARAM；退化 ⇒ DEGENERATE
    if (st != XF_OK) { return st; }
    const int64_t limit = (o.maxCandidateNums > 0) ? o.maxCandidateNums : kDefaultCandLimit;
    XfSymmCand found[kStateCandCap] = {};
    int64_t n = 0;
    st = XfSymmInt_ProbeCandidates(mesh, o.includeRot != 0, o.includeComp != 0, o.maxDevTol,
                                   o.matchRateMin, limit, found, kStateCandCap, &n);
    if (st != XF_OK) { return st; }              // 失败 ⇒ 不写出参
    SymmState* s = nullptr;
    st = AcquireState(static_cast<uint32_t>(XF_HANDLE_SLOT(mesh)),
                      static_cast<uint32_t>(XF_HANDLE_GEN(mesh)), &s);
    if (st != XF_OK) { return st; }              // XF_OOM（状态表耗尽）⇒ 不写出参
    for (int64_t i = 0; i < n; ++i) { s->cands[i] = found[i]; }
    s->candNums = n;
    s->tol = o.maxDevTol;
    s->rateMin = o.matchRateMin;
    *cands = s->cands;                           // 视图指向内核自有副本 ⇒ 不悬空
    if (candNums != nullptr) { *candNums = n; }
    return XF_OK;
}

XfStatus XfMesh_VerifySymmetry(XfMesh mesh, const XfSymmCand* cand, const XfSymmVtable* vt,
                               XfSymmBreak* breaks, int64_t cap, XfSymmVerifyReport* report)
{
    if (cand == nullptr) { return XF_BAD_PARAM; }
    if (cap < 0 || (breaks == nullptr && cap > 0)) { return XF_BAD_PARAM; }
    if (report == nullptr && breaks == nullptr) { return XF_BAD_PARAM; }  // 无任何结论通道
    // ★ structSize 门（冻结头 `XfSymmVtable.structSize` 明写「**首字段，必须 == sizeof(XfSymmVtable)**」）
    //   ⇒ 不校验会读到**旧版 vtable 的越界指针字段**并调用其中的垃圾函数指针 ⇒ 故先于一切校验拒之
    //   （失败即「无此结果」⇒ **不写出参**，符合 `00 篇 §1.3`）。
    if (vt != nullptr && vt->structSize != static_cast<int32_t>(sizeof(XfSymmVtable))) {
        return XF_BAD_PARAM;
    }
    SymmState* s = FindState(static_cast<uint32_t>(XF_HANDLE_SLOT(mesh)),
                              static_cast<uint32_t>(XF_HANDLE_GEN(mesh)));
    if (s == nullptr || !Issued(s, *cand)) {
        return XF_BAD_PARAM;   // ★ 前置闸：候选须来自本网格的探测签发记录
    }
    int32_t itemPass[XF_SYMCHK_COUNT];
    int64_t itemNums[XF_SYMCHK_COUNT];
    for (int32_t i = 0; i < XF_SYMCHK_COUNT; ++i) { itemPass[i] = -1; itemNums[i] = 0; }
    int32_t pass = 0;
    int64_t geoWritten = 0;
    int64_t geoTotal = 0;
    XfStatus st = XfSymmInt_GeometryCheck(mesh, cand, s->tol, s->rateMin, &pass, s->breaks,
                                           kStoreCap, &geoWritten, &geoTotal);
    if (st != XF_OK) { return st; }
    int64_t keep = geoWritten;      // 内核留存清单条数
    int64_t out = 0;                // 已写入调用方缓冲的条数
    for (int64_t i = 0; i < geoWritten && out < cap; ++i) {
        if (breaks != nullptr) { breaks[out] = s->breaks[i]; }
        ++out;
    }
    XfSymmBreak stage[kStoreCap];   // 单项回调的暂存区
    for (int32_t item = 1; item < XF_SYMCHK_COUNT; ++item) {
        const XfSymmCheckFn fn = PickFn(vt, item);
        if (fn == nullptr) { continue; }          // 未注册 ⇒ −1「未注册」而非「通过」
        int64_t got = 0;
        XfStatus cst = XF_OK;
        fn((vt != nullptr) ? vt->ctx : nullptr, &cand->xf, item, stage, kStoreCap, &got, &cst);
        if (cst != XF_OK && cst != XF_OVERFLOW) {
            itemPass[item] = 0;                   // 回调报错 ⇒ 该项判「不过」
            itemNums[item] = 0;
            continue;
        }
        itemPass[item] = (got == 0) ? 1 : 0;
        itemNums[item] = got;                    // XF_OVERFLOW 时 `got` = 所需条数（精确）
        const int64_t staged = (got < kStoreCap) ? got : kStoreCap;
        for (int64_t i = 0; i < staged; ++i) {
            XfSymmBreak br = stage[i];
            br.item = item;                       // 以本层的项号为准
            if (keep < kStoreCap) { s->breaks[keep] = br; ++keep; }
            if (out < cap && breaks != nullptr) { breaks[out] = br; ++out; }
        }
    }
    int64_t total = geoTotal;
    for (int32_t item = 1; item < XF_SYMCHK_COUNT; ++item) { total += itemNums[item]; }
    XfSymmVerifyReport rep = {};
    rep.structSize = static_cast<int32_t>(sizeof(XfSymmVerifyReport));
    rep.geometryPass = pass;
    for (int32_t i = 0; i < XF_SYMCHK_COUNT; ++i) {
        rep.itemPass[i] = itemPass[i];
        rep.itemBreakNums[i] = itemNums[i];
    }
    rep.itemBreakNums[0] = geoTotal;                       // 几何侧断点归 NONE 项
    rep.keepPermille = KeepPermille(cand->xf.order);
    rep.parityState = XF_SYMM_PARITY_UNVERIFIED;           // L3 唯一可给出的值
    rep.totalBreakNums = total;
    rep.writtenBreakNums = out;
    if (report != nullptr) { *report = rep; }   // 冻结头：report 可空
    std::sort(s->breaks, s->breaks + keep, BreakLess);
    s->storeNums = keep;
    s->report = rep;
    s->hasVerify = 1u;
    if (total > cap) { return XF_OVERFLOW; }   // 唯一豁免：失败仍写出参
    return XF_OK;
}

XfStatus XfMesh_AskSymmetryBreaks(XfMesh mesh, int32_t item, const XfSymmBreak** breaks,
                                   int64_t* nums)
{
    if (breaks == nullptr) { return XF_BAD_PARAM; }
    if (item < 0 || item >= XF_SYMCHK_COUNT) { return XF_BAD_PARAM; }   // item 越界
    SymmState* s = FindState(static_cast<uint32_t>(XF_HANDLE_SLOT(mesh)),
                              static_cast<uint32_t>(XF_HANDLE_GEN(mesh)));
    if (s == nullptr || s->hasVerify == 0u) {
        return XF_MESH_NOT_FOUND;   // 尚未校验 ⇒ **不写出参**
    }
    int64_t beg = -1;
    int64_t end = 0;
    for (int64_t i = 0; i < s->storeNums; ++i) {
        if (s->breaks[i].item == item) {
            if (beg < 0) { beg = i; }
            end = i + 1;
        }
    }
    *breaks = (beg >= 0) ? &s->breaks[beg] : &s->breaks[0];
    if (nums != nullptr) { *nums = (beg >= 0) ? (end - beg) : 0; }
    return XF_OK;
}
}  // extern "C"
