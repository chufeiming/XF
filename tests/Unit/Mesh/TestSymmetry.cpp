/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestSymmetry.cpp
 *  模块:   tests / unit / mesh / symmetry（对称性探测与校验契约测试）
 *  职责:   L3 对称性四入口对**冻结公共头** `XF/Mesh/Symmetry.h` 的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ 本文件测「契约」：对着冻结公共头逐条断言，**不依赖实现**。
 *      ★ 三处关键判据：① **失败不写出参**（哨兵值比对）；② **候选不得自造**
 *        （变换须与探测签发记录逐字段相同）；③ **未注册 ≠ 通过**（记 −1）。
 *      ★ **确定性**：同一网格两次探测 ⇒ 候选表**逐位相同**（先快照再比对）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/symmetry、mesh/mesh、core/mem、math/value、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（S2-MESH-SYMMETRY 批次 2：四入口契约测试）
 *      2026-10-24  rev2  负责人验收修补：补三组断言 —— ①「证据字段伪造被拒」
 *                    ②「vtable structSize 门」③「分箱网格**零泄漏**（堆存活字节增量 = 0）」
 *============================================================================*/
#include "XF/Mesh/Symmetry.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"
#include "XF/Math/Value.h"

#include "Assert.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

/// 假回调的行为（**类型**在文件作用域；实例在匿名命名空间内 ⇒ 无文件作用域可变状态）
struct FakeTrace {
    int32_t calls;      ///< 被调次数
    int64_t breaks;     ///< 每项要报的破坏条数
};

namespace {
constexpr int64_t kCubeNodes = 8;                  ///< 规范立方体的节点数
constexpr int64_t kCubeElems = 2;                  ///< 规范立方体的单元数
constexpr XfMesh kMeshSentinel = 0xDEADBEEFDEADBEEFull;   ///< 网格句柄出参哨兵
constexpr int64_t kCountSentinel = 0x5A5A5A5A5A5A5A5A;     ///< 计数出参哨兵
/// 规范立方体的节点坐标（单位立方体 ⇒ 关于 x/y/z = 0.5 三面镜像对称）
const double kCubeCoords[3 * 8] = {
    0.0, 0.0, 0.0,   1.0, 0.0, 0.0,
    0.0, 1.0, 0.0,   1.0, 1.0, 0.0,
    0.0, 0.0, 1.0,   1.0, 0.0, 1.0,
    0.0, 1.0, 1.0,   1.0, 1.0, 1.0};
/// 扰动网格：节点 7 挪到 (1.05, 1, 1) ⇒ 三个中心面镜像**全部**失配
const double kAsymCoords[3 * 8] = {
    0.0, 0.0, 0.0,   1.0, 0.0, 0.0,
    0.0, 1.0, 0.0,   1.0, 1.0, 0.0,
    0.0, 0.0, 1.0,   1.0, 0.0, 1.0,
    0.0, 1.0, 1.0,   1.05, 1.0, 1.0};
/// 连接表（行宽 4 · **两个几何合法的四面体**）
/// ★ **rev2**：公共面已带**族参数与显式长度** ⇒ 实现侧**真的读它**并判退化 ⇒
///   ⇒ 连接表必须是**几何合法**的（TET4：四点**不共面**）⇒ 原先的
///   `{0,1,2,3},{4,5,6,7}`（后者四点**共面** ⇒ 退化）**必须更正**。
const int32_t kElems[8] = {0, 1, 2, 4, 3, 5, 6, 7};
/// 单元块描述（TET4：每单元 4 节点 × 2 单元 ⇒ 连接表 8 项）
const XfElemBlock kCubeBlock = { XF_ELEM_TET4, XF_FAMILY_TET, 4, 2, 0 };
constexpr int64_t kCubeConnLen = 8;   ///< 2 单元 × 4 节点
/// 候选 / 破坏清单视图出参哨兵（**静态存储期** ⇒ 取临时地址非法）
const XfSymmCand kCandSentinel = {};
const XfSymmBreak kBreakSentinel = {};
/// 假回调的跟踪实例（**函数内 static** ⇒ 不触发 lint L013）
FakeTrace& Trace()
{
    static FakeTrace t = {0, 0};
    return t;
}
/// 建网格（成功 ⇒ XF_OK；失败 ⇒ 出参**未写**）
XfStatus BuildCube(XfArena* arena, const double* coords, XfMesh* mesh)
{
    return XfMesh_Create(arena, kCubeNodes, coords, 1, &kCubeBlock, kCubeConnLen,
                        kElems, mesh);
}
}  // namespace

// 槽回调（**C 语言连接** ⇒ 与冻结头 `extern "C"` 内的函数指针 typedef 同型）
extern "C" {
/// 假语义校验回调：报 `Trace().breaks` 条破坏（实体号 100+i）
void FakeCheck(void* ctx, const XfSymmTransform* xf, int32_t item, XfSymmBreak* breaks,
               int64_t cap, int64_t* got, XfStatus* status)
{
    FakeTrace& t = *static_cast<FakeTrace*>(ctx);
    (void)xf;
    t.calls += 1;
    int64_t n = 0;
    for (int64_t i = 0; i < t.breaks && n < cap; ++i) {
        breaks[n] = XfSymmBreak{100 + i, item, 0, 0, 0.01 * static_cast<double>(i)};
        ++n;
    }
    *got = t.breaks;                              // 所需条数（契约：超容量也报全量）
    *status = (t.breaks > cap) ? XF_OVERFLOW : XF_OK;
}
}  // extern "C"

/// ① 默认值：匹配率 0.98 · 偏差容差取自 tol.face · 候选数 0（内核默认 16）
void CaseDefaults()
{
    XfSymmProbeOpts opts = {};
    XF_ASSERT_OK(XfSymm_Defaults(&opts));
    XF_ASSERT_EQ(opts.structSize, static_cast<int32_t>(sizeof(XfSymmProbeOpts)));
    XF_ASSERT_NEAR(opts.matchRateMin, 0.98, 1e-15);
    XF_ASSERT_EQ(opts.maxCandidateNums, 0);
    XF_ASSERT_EQ(opts.includeRot, 0);
    XF_ASSERT_EQ(opts.includeComp, 0);
    XfTolSet tol = {};
    XF_ASSERT_OK(XfTol_Defaults(&tol));
    XF_ASSERT_TRUE(opts.maxDevTol == tol.face);      // 头注：只能取自 tol.face
    XF_ASSERT_ST(XfSymm_Defaults(nullptr), XF_BAD_PARAM);
}

/// ② 参数校验（空出参 / structSize 门 / maxCandidateNums<0 / 句柄非法）
///    ⇒ 全部 XF_BAD_PARAM 且**不写出参**
void CaseProbeRejectsInvalid()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildCube(arena, kCubeCoords, &mesh));
    const XfSymmCand* cands = &kCandSentinel;
    int64_t n = kCountSentinel;
    XF_ASSERT_ST(XfMesh_ProbeSymmetry(mesh, nullptr, nullptr, &n), XF_BAD_PARAM);
    XF_ASSERT_EQ(n, kCountSentinel);                  // ★ 失败没有写计数出参
    XfSymmProbeOpts bad = {};
    XF_ASSERT_OK(XfSymm_Defaults(&bad));
    bad.structSize = static_cast<int32_t>(sizeof(XfSymmProbeOpts)) - 1;
    XF_ASSERT_ST(XfMesh_ProbeSymmetry(mesh, &bad, &cands, &n), XF_BAD_PARAM);
    XF_ASSERT_EQ(n, kCountSentinel);
    XF_ASSERT_OK(XfSymm_Defaults(&bad));
    bad.maxCandidateNums = -1;
    XF_ASSERT_ST(XfMesh_ProbeSymmetry(mesh, &bad, &cands, &n), XF_BAD_PARAM);
    bad.matchRateMin = 1.5;
    XF_ASSERT_ST(XfMesh_ProbeSymmetry(mesh, &bad, &cands, &n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ProbeSymmetry(XF_HANDLE_NULL, nullptr, &cands, &n), XF_BAD_PARAM);
    XF_ASSERT_EQ(n, kCountSentinel);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ③ 对称网格 ⇒ 探测成功（匹配率 1.0 · 破坏节点 0 · 定序确定）；④ 不对称网格
///    ⇒ **探测不到**（0 个候选，「探测不到」不是错误）；⑤ 两次探测**逐位相同**。
void CaseProbePaths()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildCube(arena, kCubeCoords, &mesh));
    const XfSymmCand* cands = nullptr;
    int64_t n = 0;
    XF_ASSERT_OK(XfMesh_ProbeSymmetry(mesh, nullptr, &cands, &n));
    XF_ASSERT_TRUE(cands != nullptr);
    XF_ASSERT_TRUE(n >= 1);
    if (cands != nullptr && n >= 1) {
        XF_ASSERT_NEAR(cands[0].matchRate, 1.0, 1e-12);   // 完美对称
        XF_ASSERT_EQ(cands[0].brokenNodes, 0);
        XF_ASSERT_EQ(cands[0].matchedPairs, kCubeNodes);
        XF_ASSERT_EQ(cands[0].totalNodes, kCubeNodes);
        XF_ASSERT_NEAR(cands[0].maxDev, 0.0, 1e-12);
        XF_ASSERT_EQ(cands[0].xf.kind, static_cast<int32_t>(XF_SYMM_MIRROR));
        XF_ASSERT_EQ(cands[0].xf.order, 2);
        XF_ASSERT_NEAR(cands[0].xf.dir[2], 1.0, 1e-15);   // 平局打破 ⇒ 首候选 = z 面
        XF_ASSERT_NEAR(cands[0].xf.planeD, 0.5, 1e-12);
        for (int64_t i = 1; i < n; ++i) {
            XF_ASSERT_TRUE(cands[i - 1].matchRate >= cands[i].matchRate);   // 匹配率降序
        }
        XfSymmCand snap[16] = {};
        const int64_t copy = (n < 16) ? n : 16;
        std::memcpy(snap, cands, sizeof(XfSymmCand) * static_cast<size_t>(copy));
        const XfSymmCand* again = nullptr;
        int64_t n2 = 0;
        XF_ASSERT_OK(XfMesh_ProbeSymmetry(mesh, nullptr, &again, &n2));
        XF_ASSERT_EQ(n, n2);
        for (int64_t i = 0; i < copy && i < n2; ++i) {
            XF_ASSERT_EQ(snap[i].xf.kind, again[i].xf.kind);
            XF_ASSERT_EQ(snap[i].xf.order, again[i].xf.order);
            XF_ASSERT_TRUE(snap[i].matchRate == again[i].matchRate);
            XF_ASSERT_TRUE(snap[i].maxDev == again[i].maxDev);
            XF_ASSERT_EQ(snap[i].matchedPairs, again[i].matchedPairs);
            XF_ASSERT_EQ(snap[i].brokenNodes, again[i].brokenNodes);
        }
    }
    XfMesh_Destroy(mesh);
    XfMesh asym = kMeshSentinel;
    XF_ASSERT_OK(BuildCube(arena, kAsymCoords, &asym));
    const XfSymmCand* acands = nullptr;
    int64_t an = kCountSentinel;
    XF_ASSERT_OK(XfMesh_ProbeSymmetry(asym, nullptr, &acands, &an));
    XF_ASSERT_EQ(an, 0);                               // ★ 无合格候选（不是错误）
    XF_ASSERT_TRUE(acands != nullptr);                 // 视图指针仍有效
    XfMesh_Destroy(asym);
    XfArena_Destroy(arena);
}

/// ⑥ 前置闸：**自造候选被拒**（变换与签发记录不符 ⇒ XF_BAD_PARAM）
///    ⑦ 校验签发候选：几何侧通过 · 逐项结果 · keepPermille · parityState 恒未验证
///    ⑧ 容量不足 ⇒ XF_OVERFLOW 且**仍写出参**（`00 篇 §1.3` 的唯一豁免）
void CaseVerifyPaths()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildCube(arena, kCubeCoords, &mesh));
    const XfSymmCand* cands = nullptr;
    int64_t n = 0;
    XF_ASSERT_OK(XfMesh_ProbeSymmetry(mesh, nullptr, &cands, &n));
    if (cands == nullptr || n < 1) { return; }
    XfSymmVerifyReport rep = {};
    XfSymmCand fake = cands[0];
    fake.xf.planeD = 999.0;                          // 自造：改掉镜像面偏移
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &fake, nullptr, nullptr, 0, &rep), XF_BAD_PARAM);
    XF_ASSERT_EQ(rep.structSize, 0);                 // ★ 失败没有写报告出参
    XfSymmCand fakeEv = cands[0];                    // 自造：**证据字段**（变换逐字段不变）
    fakeEv.maxDev = 123.0;                           // ★ 伪造「最大偏差」
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &fakeEv, nullptr, nullptr, 0, &rep), XF_BAD_PARAM);
    XF_ASSERT_EQ(rep.structSize, 0);                 // ★ 失败没有写报告出参
    XfSymmCand fakeEv2 = cands[0];
    fakeEv2.matchedPairs = 999;                      // ★ 伪造「匹配点对数」
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &fakeEv2, nullptr, nullptr, 0, &rep), XF_BAD_PARAM);
    XF_ASSERT_EQ(rep.structSize, 0);                 // ★ 失败没有写报告出参
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, nullptr, nullptr, nullptr, 0, &rep), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &cands[0], nullptr, nullptr, 0, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &cands[0], nullptr, nullptr, -1, &rep), XF_BAD_PARAM);
    Trace().calls = 0;
    Trace().breaks = 2;
    XfSymmVtable vt = {};
    vt.structSize = static_cast<int32_t>(sizeof(XfSymmVtable));
    vt.ctx = &Trace();
    vt.checkLoad = FakeCheck;
    vt.checkMaterial = FakeCheck;
    XfSymmBreak brk[16] = {};
    rep = {};                                        // ★ 先清零（失败不写出参 ⇒ 应保持 0）
    XfSymmVtable badVt = vt;                         // ★ structSize 门：旧版 vtable 会被拒
    badVt.structSize = static_cast<int32_t>(sizeof(XfSymmVtable)) - 1;
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &cands[0], &badVt, brk, 16, &rep), XF_BAD_PARAM);
    XF_ASSERT_EQ(rep.structSize, 0);                 // ★ 失败没有写报告出参
    XF_ASSERT_OK(XfMesh_VerifySymmetry(mesh, &cands[0], &vt, brk, 16, &rep));
    XF_ASSERT_EQ(rep.structSize, static_cast<int32_t>(sizeof(XfSymmVerifyReport)));
    XF_ASSERT_EQ(rep.geometryPass, 1);                            // 节点集镜像成立
    XF_ASSERT_EQ(rep.itemPass[XF_SYMCHK_LOAD], 0);               // 已注册但有破坏 ⇒ 不过
    XF_ASSERT_EQ(rep.itemPass[XF_SYMCHK_CONSTRAINT], -1);        // 未注册 ⇒ −1（非「通过」）
    XF_ASSERT_EQ(rep.itemPass[XF_SYMCHK_MATERIAL], 0);
    XF_ASSERT_EQ(rep.itemPass[XF_SYMCHK_CONTACT], -1);
    XF_ASSERT_EQ(rep.itemPass[XF_SYMCHK_POST], -1);
    XF_ASSERT_EQ(rep.itemBreakNums[XF_SYMCHK_LOAD], 2);
    XF_ASSERT_EQ(rep.itemBreakNums[XF_SYMCHK_CONSTRAINT], 0);
    XF_ASSERT_EQ(rep.totalBreakNums, 4);
    XF_ASSERT_EQ(rep.writtenBreakNums, 4);
    XF_ASSERT_EQ(rep.keepPermille, 500);                         // 镜像 = 1/2
    XF_ASSERT_EQ(rep.parityState, static_cast<int32_t>(XF_SYMM_PARITY_UNVERIFIED));
    XF_ASSERT_EQ(Trace().calls, 2);                              // 只调已注册的两项
    XF_ASSERT_ST(XfMesh_VerifySymmetry(mesh, &cands[0], &vt, brk, 1, &rep), XF_OVERFLOW);
    XF_ASSERT_EQ(rep.totalBreakNums, 4);       // 真实总数
    XF_ASSERT_EQ(rep.writtenBreakNums, 1);     // 实际写入条数
    XF_ASSERT_OK(XfMesh_VerifySymmetry(mesh, &cands[0], &vt, brk, 16, nullptr));  // report 可空
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑨ 尚未校验 ⇒ XF_MESH_NOT_FOUND（不写出参）；item 越界 ⇒ XF_BAD_PARAM；校验后 ⇒ 正常路径返回该项清单
void CaseAskSymmetryBreaks()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildCube(arena, kCubeCoords, &mesh));
    const XfSymmCand* cands = nullptr;
    int64_t n = 0;
    XF_ASSERT_OK(XfMesh_ProbeSymmetry(mesh, nullptr, &cands, &n));
    if (cands == nullptr || n < 1) { return; }
    const XfSymmBreak* view = &kBreakSentinel;
    int64_t nums = kCountSentinel;
    XF_ASSERT_ST(XfMesh_AskSymmetryBreaks(mesh, XF_SYMCHK_LOAD, &view, &nums),
                 XF_MESH_NOT_FOUND);
    XF_ASSERT_EQ(nums, kCountSentinel);              // ★ 失败没有写计数出参
    Trace().calls = 0;
    Trace().breaks = 2;
    XfSymmVtable vt = {};
    vt.structSize = static_cast<int32_t>(sizeof(XfSymmVtable));
    vt.ctx = &Trace();
    vt.checkLoad = FakeCheck;
    XfSymmBreak brk[16] = {};
    XfSymmVerifyReport rep = {};
    XF_ASSERT_OK(XfMesh_VerifySymmetry(mesh, &cands[0], &vt, brk, 16, &rep));
    view = &kBreakSentinel;
    nums = kCountSentinel;
    XF_ASSERT_OK(XfMesh_AskSymmetryBreaks(mesh, XF_SYMCHK_LOAD, &view, &nums));
    XF_ASSERT_EQ(nums, 2);
    XF_ASSERT_TRUE(view != &kBreakSentinel);
    if (view != &kBreakSentinel) {
        XF_ASSERT_EQ(view[0].entityId, 100);          // 实体号升序
        XF_ASSERT_EQ(view[1].entityId, 101);
        XF_ASSERT_EQ(view[0].item, static_cast<int32_t>(XF_SYMCHK_LOAD));
    }
    nums = kCountSentinel;
    XF_ASSERT_OK(XfMesh_AskSymmetryBreaks(mesh, XF_SYMCHK_CONTACT, &view, &nums));
    XF_ASSERT_EQ(nums, 0);                            // 未注册项 ⇒ 空清单
    XF_ASSERT_ST(XfMesh_AskSymmetryBreaks(mesh, 99, &view, &nums), XF_BAD_PARAM);   // 越界
    XF_ASSERT_ST(XfMesh_AskSymmetryBreaks(mesh, -1, &view, &nums), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskSymmetryBreaks(mesh, XF_SYMCHK_LOAD, nullptr, &nums),
                 XF_BAD_PARAM);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑩ 分箱网格**必须已释放**：探测前后堆存活字节**增量必须恰为 0**
///    （`XfMem_Alloc`/`XfMem_Free` 对称记账 ⇒ 泄漏 ⇒ 增量 > 0 ⇒ 本断言红 ⇒ 判据有牙齿）
void CaseNoHeapLeak()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildCube(arena, kCubeCoords, &mesh));
    size_t live0 = 0;
    size_t live1 = 0;
    XF_ASSERT_OK(XfMem_Stats(&live0, nullptr, nullptr));
    const XfSymmCand* cands = nullptr;
    int64_t n = 0;
    XF_ASSERT_OK(XfMesh_ProbeSymmetry(mesh, nullptr, &cands, &n));
    XF_ASSERT_OK(XfMesh_ProbeSymmetry(mesh, nullptr, &cands, &n));
    XF_ASSERT_OK(XfMem_Stats(&live1, nullptr, nullptr));
    XF_ASSERT_TRUE(live1 == live0);        // ★ 分箱网格已释放（堆存活字节零增量）
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

int main()
{
    std::printf("=== XF Mesh Symmetry 单元测试 ===\n");
    CaseDefaults();
    CaseProbeRejectsInvalid();
    CaseProbePaths();
    CaseVerifyPaths();
    CaseAskSymmetryBreaks();
    CaseNoHeapLeak();
    XfTest::Report("MeshSymmetry");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
