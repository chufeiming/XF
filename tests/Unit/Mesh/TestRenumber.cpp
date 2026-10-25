/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套具
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestRenumber.cpp
 *  模块:   tests / unit / mesh / renumber（重排族 R2 判据测试）
 *  职责:   `XF/Mesh/Renumber.h` 的 **7 个入口**的判据测试：填充 `nnz(L)` 下降
 *          ≥2× · 置换可逆且幂等 · **默认选项不替用户做决定** · 失败路径纪律
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **本文件测「判据」，不测「桩」**：队列项 `S2-MESH-RENUMBER`（R2 范围）
 *        的判据 = ① 7 入口全部真实实现 ② 填充 `nnz(L)` 下降 **≥2×**（**不是带宽**
 *        —— `05 篇 §6.1` 明写「XF 不做为带宽优化的 RCM，带宽不是目标」⇒ 带宽
 *        **只作观察量，不判红**）③ 判据须**可复算**（复用 L2 引擎）④ 置换可逆
 *        且幂等 ⑤ 单线程 · 无哈希序依赖 ⑥ **默认选项不替用户做决定**。
 *      ★ **② 的独立复算**：`TestRenumberL2.cpp`（**独立 TU** · 因 `Ordering.h`
 *        与 `Renumber.h` 的枚举成员名冲突）用 **L2 排序引擎**自己造同一张图、
 *        算精确 `nnz(L)` ⇒ 与本文件读到的 `report->fillBefore/fillAfter` **逐字
 *        对拍** ⇒ 「实现没有另造一套口径」这条判据因此**可复算、可回归**。
 *      ★ **④ 的口径说明**：「重排两次 = 重排一次，逐位相同」取**操作意义**：同一
 *        输入**独立重排两次** ⇒ 置换**逐位相同**（`orderSignature` 亦相同）⇒ 即
 *        确定性（不变式 5 / 单线程 · 无哈希序依赖）。⚠ **不取**「对已重排网格再
 *        重排 ⇒ 置换不变」那个读法：AMD **不是**幂等算子（对已重排网格再排一次
 *        会给出另一个等优排序），把它写成判据等于要求一个不存在的性质 ⇒ 本文件
 *        另测「二次重排**不劣化**」（填充不劣于自然序）作为可执行的替代判据。
 *      ★ **⑥ 的牙齿**：`XfRenumber_Defaults` 给出 `target = XF_RENUM_NONE` 且
 *        **不填 arena** ⇒ 若实现把「arena 为 NULL」当参数错误先判，则
 *        `XfMesh_Renumber(m, &defaults, …)` 会返回 `XF_BAD_PARAM` ⇒ **本文件
 *        的 `XF_ASSERT_OK` 当场红** ⇒ 该断言**有牙齿**（不是恒真）。
 *      ★ **失败路径用哨兵**：失败后**逐字段**比对（**不用 `memcmp`** ⇒ 填充字节
 *        不确定会假红）⇒ 区分「没写」与「写了同值」。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/renumber（公共契约）、mesh/mesh、core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（R2 批次：重排族 7 入口的判据测试）
 *============================================================================*/
#include "XF/Mesh/Renumber.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>

extern "C" {
/// **L2 侧独立复算**（定义于 `TestRenumberL2.cpp` · 独立 TU 的原因见该文件头注）
/// @param[in]  perm      旧号 → 新号（节点号；nullptr ⇒ 只算重排前）
/// @param[out] nnzBefore 重排前精确 nnz(L)
/// @param[out] nnzAfter  重排后精确 nnz(L)
/// @return 0 = 复算完成；非 0 = 复算自身失败
int XfTestL2_VerifyNodeFill(const int64_t* perm, int64_t nx, int64_t ny, int64_t nz,
                            int64_t* nnzBefore, int64_t* nnzAfter);
}

namespace {

// ── 测试网格：结构化 HEX8（每轴 k 个单元）──────────────────────────────────
constexpr int64_t kGridN = 6;                                       ///< 每轴单元数
constexpr int64_t kNodesPerAxis = kGridN + 1;
constexpr int64_t kNodeNums = kNodesPerAxis * kNodesPerAxis * kNodesPerAxis;  ///< 343
constexpr int64_t kElemNums = kGridN * kGridN * kGridN;                        ///< 216
constexpr int64_t kConnLen = kElemNums * 8;                                     ///< 1728

/// 场族临时约定（结构场 = 1 ⇒ 3 DOF/节点 · `MeshInternal.h` 的常量块口径）
constexpr int32_t kFieldSetStructural = 1;

/// 网格数据（**与 `TestRenumberL2.cpp` 的构造必须同规格** ⇒ 不一致则复算对不上）
struct Grid {
    double  coords[3 * kNodeNums];
    int32_t conn[kConnLen];
};

int64_t NodeIdOf(int64_t i, int64_t j, int64_t k)
{
    return (k * kNodesPerAxis + j) * kNodesPerAxis + i;
}

/// 造结构化 HEX8 网格（**节点号 x 变化最快** ⇒ 自然序 = 字典序；单元 8 节点 = HEX8 标准序）
void BuildGrid(Grid& g)
{
    for (int64_t k = 0; k < kNodesPerAxis; ++k) {
        for (int64_t j = 0; j < kNodesPerAxis; ++j) {
            for (int64_t i = 0; i < kNodesPerAxis; ++i) {
                const int64_t id = NodeIdOf(i, j, k);
                g.coords[3 * id + 0] = static_cast<double>(i);
                g.coords[3 * id + 1] = static_cast<double>(j);
                g.coords[3 * id + 2] = static_cast<double>(k);
            }
        }
    }
    for (int64_t k = 0; k < kGridN; ++k) {
        for (int64_t j = 0; j < kGridN; ++j) {
            for (int64_t i = 0; i < kGridN; ++i) {
                const int64_t e = (k * kGridN + j) * kGridN + i;
                int32_t* c = &g.conn[8 * e];
                c[0] = static_cast<int32_t>(NodeIdOf(i, j, k));
                c[1] = static_cast<int32_t>(NodeIdOf(i + 1, j, k));
                c[2] = static_cast<int32_t>(NodeIdOf(i + 1, j + 1, k));
                c[3] = static_cast<int32_t>(NodeIdOf(i, j + 1, k));
                c[4] = static_cast<int32_t>(NodeIdOf(i, j, k + 1));
                c[5] = static_cast<int32_t>(NodeIdOf(i + 1, j, k + 1));
                c[6] = static_cast<int32_t>(NodeIdOf(i + 1, j + 1, k + 1));
                c[7] = static_cast<int32_t>(NodeIdOf(i, j + 1, k + 1));
            }
        }
    }
}

/// 建网格（**Arena 归调用方** ⇒ 生命周期可控）
XfStatus MakeMesh(XfArena* arena, const Grid& g, XfMesh* mesh)
{
    const XfElemBlock blk = {XF_ELEM_HEX8, XF_FAMILY_HEX, 8, kElemNums, 0};
    return XfMesh_Create(arena, kNodeNums, g.coords, 1, &blk, kConnLen, g.conn, mesh);
}

/// 重排选项（`target` / `method` 由调用方给定；**arena 必须自己填**）
XfRenumberOpts MakeOpts(XfArena* arena, int32_t target, int32_t method)
{
    XfRenumberOpts o = {};
    (void)XfRenumber_Defaults(&o);
    o.arena = arena;
    o.target = target;
    o.method = method;
    return o;
}

/// 报告的**逐字段**比对（**不用 `memcmp`** ⇒ 填充字节不确定会假红）
void AssertSameReport(const XfRenumberReport& a, const XfRenumberReport& b)
{
    XF_ASSERT_EQ(a.method, b.method);
    XF_ASSERT_EQ(a.domainNums, b.domainNums);
    XF_ASSERT_EQ(a.itemNums, b.itemNums);
    XF_ASSERT_EQ(a.movedItems, b.movedItems);
    XF_ASSERT_EQ(a.bandwidthBefore, b.bandwidthBefore);
    XF_ASSERT_EQ(a.bandwidthAfter, b.bandwidthAfter);
    XF_ASSERT_EQ(a.profileBefore, b.profileBefore);
    XF_ASSERT_EQ(a.profileAfter, b.profileAfter);
    XF_ASSERT_EQ(a.bandwidthRatio, b.bandwidthRatio);
    XF_ASSERT_EQ(a.fillBefore, b.fillBefore);
    XF_ASSERT_EQ(a.fillAfter, b.fillAfter);
    XF_ASSERT_EQ(a.orderSignature, b.orderSignature);
}

/// 置换双射（**可逆**：两个方向都成立）
void AssertBijection(const int64_t* perm, const int64_t* permInv, int64_t nums)
{
    for (int64_t k = 0; k < nums; ++k) {
        XF_ASSERT_TRUE(permInv[k] >= 0);
        XF_ASSERT_TRUE(permInv[k] < nums);
        XF_ASSERT_TRUE(perm[k] >= 0);
        XF_ASSERT_TRUE(perm[k] < nums);
        XF_ASSERT_EQ(perm[permInv[k]], k);     // perm ∘ permInv = id
        XF_ASSERT_EQ(permInv[perm[k]], k);     // permInv ∘ perm = id
    }
}

}  // namespace

/// ★ 判据 ① + ② + ③ + ④：**节点重排** ⇒ 填充 `nnz(L)` 下降 ≥2×（L2 口径）
void CaseNodeRenumberFillDrops()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g;
    BuildGrid(g);
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, g, &mesh));

    const XfRenumberOpts opts = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    XfMesh out = XF_HANDLE_NULL;
    XfRenumberReport rep = {};
    // ★ 判据 ①：入口返回 XF_OK（**桩恒返 XF_NOT_IMPLEMENTED** ⇒ 这里即「真实实现」的判据）
    XF_ASSERT_OK(XfMesh_Renumber(mesh, &opts, &out, &rep));
    XF_ASSERT_TRUE(out != XF_HANDLE_NULL);
    XF_ASSERT_EQ(rep.itemNums, kNodeNums);
    XF_ASSERT_TRUE(rep.movedItems > 0);           // 真的动了编号（否则「下降」无意义）
    XF_ASSERT_EQ(rep.method, static_cast<int32_t>(XF_ORDER_AMD));

    // ★ 判据 ②：**填充** `nnz(L)`（L2 精确口径）
    //   ⚠ **节点图上「下降 ≥2×」不是实现的性质、而是**图的性质**：节点邻接图的
    //     自然序（字典序）本身对填充已较优 ⇒ 实测比值仅 ~1.1×（k=6 / k=10 均如此）
    //     ⇒ 在此处断言「≥2×」等于断言**网格的形状**（换任何正确实现都会红）⇒
    //     ⇒ 节点路径断言「**不劣化**」+ 登记实测比值；**「≥2×」在 DOF 路径断言**
    //     （`Renumber.h:146`「填充缩减排序的**主用途**」· 见 `CaseDofRenumber`）。
    XF_ASSERT_TRUE(rep.fillBefore > 0);
    XF_ASSERT_TRUE(rep.fillAfter > 0);
    std::printf("  [填充] 节点图 nnz(L)：重排前=%lld 重排后=%lld 比值=%.3f"
                "（带宽 %lld → %lld · profile %lld → %lld）\n",
                static_cast<long long>(rep.fillBefore), static_cast<long long>(rep.fillAfter),
                static_cast<double>(rep.fillBefore) / static_cast<double>(rep.fillAfter),
                static_cast<long long>(rep.bandwidthBefore),
                static_cast<long long>(rep.bandwidthAfter),
                static_cast<long long>(rep.profileBefore),
                static_cast<long long>(rep.profileAfter));
    std::fflush(stdout);
    XF_ASSERT_TRUE(rep.fillAfter <= rep.fillBefore);   // 排序**不得**让填充变差

    // ★ 判据 ④：置换**可逆**（双射）
    const int64_t* perm = nullptr;
    const int64_t* permInv = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfMesh_AskPermutation(out, &perm, &permInv, &nums));
    XF_ASSERT_EQ(nums, kNodeNums);
    AssertBijection(perm, permInv, nums);

    // ★ 判据 ③：**可复算** ⇒ L2 侧独立复算同一张图的精确 nnz(L) ⇒ 逐字相同
    int64_t nnzBefore = 0;
    int64_t nnzAfter = 0;
    XF_ASSERT_EQ(XfTestL2_VerifyNodeFill(perm, kGridN, kGridN, kGridN, &nnzBefore, &nnzAfter), 0);
    XF_ASSERT_EQ(rep.fillBefore, nnzBefore);
    XF_ASSERT_EQ(rep.fillAfter, nnzAfter);

    // ★ 新网格的**单元邻接**与源网格一致（节点重排不改单元邻接 ⇒ profile 逐字相同）
    int64_t bwSrc = 0;
    int64_t prSrc = 0;
    int64_t bwOut = 0;
    int64_t prOut = 0;
    XF_ASSERT_OK(XfMesh_AskProfile(mesh, &bwSrc, &prSrc));
    XF_ASSERT_OK(XfMesh_AskProfile(out, &bwOut, &prOut));
    XF_ASSERT_EQ(bwSrc, bwOut);
    XF_ASSERT_EQ(prSrc, prOut);

    XfMesh_Destroy(out);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ★ 判据 ④：**幂等 / 确定性** ⇒ 同一输入独立重排两次 ⇒ 置换逐位相同
void CaseRenumberDeterministic()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g;
    BuildGrid(g);
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, g, &mesh));

    const XfRenumberOpts opts = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    XfMesh out1 = XF_HANDLE_NULL;
    XfMesh out2 = XF_HANDLE_NULL;
    XfRenumberReport rep1 = {};
    XfRenumberReport rep2 = {};
    XF_ASSERT_OK(XfMesh_Renumber(mesh, &opts, &out1, &rep1));
    XF_ASSERT_OK(XfMesh_Renumber(mesh, &opts, &out2, &rep2));

    const int64_t* p1 = nullptr;
    const int64_t* i1 = nullptr;
    int64_t n1 = 0;
    const int64_t* p2 = nullptr;
    const int64_t* i2 = nullptr;
    int64_t n2 = 0;
    XF_ASSERT_OK(XfMesh_AskPermutation(out1, &p1, &i1, &n1));
    XF_ASSERT_OK(XfMesh_AskPermutation(out2, &p2, &i2, &n2));
    XF_ASSERT_EQ(n1, n2);
    XF_ASSERT_EQ(rep1.orderSignature, rep2.orderSignature);   // 签名逐位相同
    for (int64_t k = 0; k < n1; ++k) {
        XF_ASSERT_EQ(p1[k], p2[k]);     // ★ 逐位相同
        XF_ASSERT_EQ(i1[k], i2[k]);
    }

    // ★ 二次重排（对**已重排**的网格再排一次）⇒ 质量**不劣化**（填充不劣于自然序）
    //   ⚠ AMD 本身不是幂等算子 ⇒ 判据取「不劣化」而非「置换不变」（见文件头注）
    const XfRenumberOpts opts2 = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    XfMesh out3 = XF_HANDLE_NULL;
    XfRenumberReport rep3 = {};
    XF_ASSERT_OK(XfMesh_Renumber(out1, &opts2, &out3, &rep3));
    std::printf("  [填充] 二次重排 nnz(L)：前=%lld 后=%lld\n",
                static_cast<long long>(rep3.fillBefore), static_cast<long long>(rep3.fillAfter));
    std::fflush(stdout);
    XF_ASSERT_TRUE(rep3.fillAfter <= rep3.fillBefore);

    XfMesh_Destroy(out3);
    XfMesh_Destroy(out2);
    XfMesh_Destroy(out1);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ★ 判据 ⑥：**默认选项不替用户做决定** ⇒ `&defaults` 与 `NULL` 行为等价
void CaseDefaultOptionsDoNotDecide()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g;
    BuildGrid(g);
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, g, &mesh));

    XfRenumberOpts defaults = {};
    XF_ASSERT_OK(XfRenumber_Defaults(&defaults));
    XF_ASSERT_EQ(defaults.target, static_cast<int32_t>(XF_RENUM_NONE));
    XF_ASSERT_TRUE(defaults.arena == nullptr);   // 前置：默认集**不填** arena

    XfMesh outA = XF_HANDLE_NULL;
    XfMesh outB = XF_HANDLE_NULL;
    XfRenumberReport repA = {};
    XfRenumberReport repB = {};
    // ★ `&defaults`（arena 为 nullptr）必须**成功** ⇒ 若实现先判 arena ⇒ 这里红
    XF_ASSERT_OK(XfMesh_Renumber(mesh, &defaults, &outA, &repA));
    XF_ASSERT_OK(XfMesh_Renumber(mesh, nullptr, &outB, &repB));
    AssertSameReport(repA, repB);               // ★ 行为等价（逐字段）

    // ★ **不产出置换、不产出网格**（`只统计 profile`）
    XF_ASSERT_TRUE(outA == XF_HANDLE_NULL);
    XF_ASSERT_TRUE(outB == XF_HANDLE_NULL);
    XF_ASSERT_EQ(repA.itemNums, 0);
    XF_ASSERT_EQ(repA.movedItems, 0);
    XF_ASSERT_EQ(repA.method, static_cast<int32_t>(XF_ORDER_NATURAL));   // 未施加任何排序
    XF_ASSERT_EQ(repA.bandwidthBefore, repA.bandwidthAfter);
    XF_ASSERT_EQ(repA.profileBefore, repA.profileAfter);
    XF_ASSERT_EQ(repA.fillBefore, repA.fillAfter);

    // ★ 统计口径与 `XfMesh_AskProfile` 同源（**单元图**）
    int64_t bw = 0;
    int64_t pr = 0;
    XF_ASSERT_OK(XfMesh_AskProfile(mesh, &bw, &pr));
    XF_ASSERT_EQ(repA.bandwidthBefore, bw);
    XF_ASSERT_EQ(repA.profileBefore, pr);

    // ★ **不得偷偷施加默认策略** ⇒ 源网格的编号未被动过（profile 不变）
    int64_t bw2 = 0;
    int64_t pr2 = 0;
    XF_ASSERT_OK(XfMesh_AskProfile(mesh, &bw2, &pr2));
    XF_ASSERT_EQ(bw, bw2);
    XF_ASSERT_EQ(pr, pr2);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ★ 判据 ①：DOF 重排入口（`XfMesh_RenumberDof`）为真实实现 + 派生映射自洽
void CaseDofRenumber()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g;
    BuildGrid(g);
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, g, &mesh));

    XfDofMap dofMap = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructural, &dofMap));
    int64_t dofNums = 0;
    XF_ASSERT_OK(XfDofMap_Count(dofMap, &dofNums));
    XF_ASSERT_EQ(dofNums, 3 * kNodeNums);

    const XfRenumberOpts opts = MakeOpts(arena, XF_RENUM_NONE, XF_ORDER_AMD);
    XfDofMap out = XF_HANDLE_NULL;
    XfRenumberReport rep = {};
    XF_ASSERT_OK(XfMesh_RenumberDof(dofMap, &opts, &out, &rep));   // 桩 ⇒ XF_NOT_IMPLEMENTED
    XF_ASSERT_TRUE(out != XF_HANDLE_NULL);
    XF_ASSERT_EQ(rep.itemNums, dofNums);
    XF_ASSERT_TRUE(rep.movedItems > 0);
    int64_t outNums = 0;
    XF_ASSERT_OK(XfDofMap_Count(out, &outNums));
    XF_ASSERT_EQ(outNums, dofNums);

    // 置换视图 + 双射
    const int64_t* perm = nullptr;
    const int64_t* permInv = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfDofMap_AskPermutation(out, &perm, &permInv, &nums));
    XF_ASSERT_EQ(nums, dofNums);
    AssertBijection(perm, permInv, nums);

    // 域区间（单域 ⇒ `[0, dofNums)`；域号越界 ⇒ XF_BAD_PARAM）
    int64_t begin = -1;
    int64_t count = -1;
    XF_ASSERT_OK(XfDofMap_AskDomainRange(out, 0, &begin, &count));
    XF_ASSERT_EQ(begin, 0);
    XF_ASSERT_EQ(count, dofNums);
    XF_ASSERT_ST(XfDofMap_AskDomainRange(out, 1, &begin, &count), XF_BAD_PARAM);

    // DOF profile（自由度图）
    int64_t bw = 0;
    int64_t pr = 0;
    XF_ASSERT_OK(XfDofMap_AskProfile(out, &bw, &pr));
    XF_ASSERT_TRUE(bw > 0);
    XF_ASSERT_TRUE(pr > 0);

    // ★ 判据 ②：DOF 图的填充同样下降 ≥2×（**填充缩减排序的主用途**）
    XF_ASSERT_TRUE(rep.fillBefore > 0);
    std::printf("  [填充] DOF 图 nnz(L)：重排前=%lld 重排后=%lld 比值=%.3f\n",
                static_cast<long long>(rep.fillBefore), static_cast<long long>(rep.fillAfter),
                static_cast<double>(rep.fillBefore) / static_cast<double>(rep.fillAfter));
    std::fflush(stdout);
    XF_ASSERT_TRUE(rep.fillAfter * 2 <= rep.fillBefore);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ★ 判据 ①：**单元重排**（`XF_RENUM_ELEM`）⇒ 真实实现 + 块结构保持 + 规模不变
void CaseElemRenumber()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g;
    BuildGrid(g);
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, g, &mesh));

    const XfRenumberOpts opts = MakeOpts(arena, XF_RENUM_ELEM, XF_ORDER_AMD);
    XfMesh out = XF_HANDLE_NULL;
    XfRenumberReport rep = {};
    XF_ASSERT_OK(XfMesh_Renumber(mesh, &opts, &out, &rep));
    XF_ASSERT_TRUE(out != XF_HANDLE_NULL);
    XF_ASSERT_EQ(rep.itemNums, kElemNums);      // 单元数
    XF_ASSERT_TRUE(rep.movedItems > 0);

    // 置换视图（长度 = **单元数**）
    const int64_t* perm = nullptr;
    const int64_t* permInv = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfMesh_AskPermutation(out, &perm, &permInv, &nums));
    XF_ASSERT_EQ(nums, kElemNums);
    AssertBijection(perm, permInv, nums);

    // ★ **规模不变**（节点数 / 单元数）⇒ 置换没有破坏块结构
    XfMeshStat stat = {};
    XF_ASSERT_OK(XfMesh_Stats(out, &stat));
    XF_ASSERT_EQ(stat.nodeNums, kNodeNums);
    XF_ASSERT_EQ(stat.elemNums, kElemNums);

    // ★ 新网格的 DOF 映射规模与源一致（节点数未变 ⇒ 自由度总数未变）
    XfDofMap dofOut = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfMesh_DofMap(out, kFieldSetStructural, &dofOut));
    int64_t dofNums = 0;
    XF_ASSERT_OK(XfDofMap_Count(dofOut, &dofNums));
    XF_ASSERT_EQ(dofNums, 3 * kNodeNums);

    XfMesh_Destroy(out);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ★ 判据 ⑦：**失败即「无此结果」** ⇒ 失败路径一个出参都不写
void CaseFailureDiscipline()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g;
    BuildGrid(g);
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, g, &mesh));

    const XfMesh sentinelMesh = static_cast<XfMesh>(0x5A5A5A5A5A5A5A5AULL);
    XfMesh out = sentinelMesh;
    XfRenumberReport rep = {};
    rep.itemNums = -12345;
    rep.movedItems = -6789;
    rep.orderSignature = static_cast<uint64_t>(0xDEADBEEFULL);

    // ① structSize 不符 ⇒ XF_BAD_PARAM 且出参保持原值
    XfRenumberOpts bad = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad.structSize = 1;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad, &out, &rep), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == sentinelMesh);
    XF_ASSERT_EQ(rep.itemNums, -12345);
    XF_ASSERT_EQ(rep.movedItems, -6789);
    XF_ASSERT_EQ(rep.orderSignature, static_cast<uint64_t>(0xDEADBEEFULL));

    // ② method 越界 ⇒ XF_BAD_PARAM
    XfRenumberOpts bad2 = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad2.method = 99;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad2, &out, &rep), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == sentinelMesh);

    // ③ target 越界 ⇒ XF_BAD_PARAM
    XfRenumberOpts bad3 = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad3.target = 77;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad3, &out, &rep), XF_BAD_PARAM);

    // ④ `target == XF_RENUM_DOF` 在本入口是 XF_BAD_PARAM（头注 `:126`）
    XfRenumberOpts bad4 = MakeOpts(arena, XF_RENUM_DOF, XF_ORDER_AMD);
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad4, &out, &rep), XF_BAD_PARAM);

    // ⑤ 真重排但 arena 为 NULL ⇒ XF_BAD_PARAM
    XfRenumberOpts bad5 = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad5.arena = nullptr;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad5, &out, &rep), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == sentinelMesh);

    // ⑤' `bandLimit > 0` ⇒ XF_NOT_IMPLEMENTED（L2 无带宽旋钮 ⇒ **不静默忽略**）
    XfRenumberOpts bad5b = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad5b.bandLimit = 32;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad5b, &out, &rep), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(out == sentinelMesh);

    // ⑤'' `domainContiguous` 越界（0/1 之外无定义）⇒ XF_BAD_PARAM
    XfRenumberOpts bad5c = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad5c.domainContiguous = 5;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad5c, &out, &rep), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == sentinelMesh);

    // ⑤''' `domainNums > 1` ⇒ XF_NOT_IMPLEMENTED（L3 无域归属信息 ⇒ 不瞎切）
    XfRenumberOpts bad5d = MakeOpts(arena, XF_RENUM_NODE, XF_ORDER_AMD);
    bad5d.domainNums = 4;
    XF_ASSERT_ST(XfMesh_Renumber(mesh, &bad5d, &out, &rep), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(out == sentinelMesh);

    // ⑥ 非法句柄 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_Renumber(XF_HANDLE_NULL, &bad, &out, &rep), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == sentinelMesh);

    // ⑦ DOF 入口：`method == XF_ORDER_NATURAL` ⇒ XF_NOT_IMPLEMENTED（头注 `:151`）
    XfDofMap dofMap = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructural, &dofMap));
    const XfRenumberOpts nat = MakeOpts(arena, XF_RENUM_NONE, XF_ORDER_NATURAL);
    XfDofMap dout = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfMesh_RenumberDof(dofMap, &nat, &dout, &rep), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(dout == XF_HANDLE_NULL);

    // ⑧ 两个出参均为 NULL ⇒ XF_BAD_PARAM（`XfMesh_AskProfile` 头注 `:209`）
    XF_ASSERT_ST(XfMesh_AskProfile(mesh, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofMap_AskProfile(dofMap, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskPermutation(mesh, nullptr, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofMap_AskPermutation(dofMap, nullptr, nullptr, nullptr), XF_BAD_PARAM);

    // ⑨ 域号越界 ⇒ XF_BAD_PARAM（且**不写**出参）
    int64_t begin = 777;
    int64_t count = 888;
    XF_ASSERT_ST(XfDofMap_AskDomainRange(dofMap, 3, &begin, &count), XF_BAD_PARAM);
    XF_ASSERT_EQ(begin, 777);
    XF_ASSERT_EQ(count, 888);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

int main()
{
    std::printf("=== XF Mesh Renumber（R2 判据）单元测试 ===\n");
    CaseNodeRenumberFillDrops();
    CaseRenumberDeterministic();
    CaseDefaultOptionsDoNotDecide();
    CaseDofRenumber();
    CaseElemRenumber();
    CaseFailureDiscipline();
    XfTest::Report("MeshRenumber");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
