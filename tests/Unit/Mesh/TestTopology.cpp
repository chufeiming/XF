/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestTopology.cpp
 *  模块:   tests / unit / mesh / topology（L3 拓扑访问契约测试）
 *  职责:   `Mesh/Topology.h` 10 个入口的契约测试（队列项 `S2-MESH-TOPOLOGY-A`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件测「契约」**：对着**冻结的公共头** `include/XF/Mesh/Topology.h`
 *      逐入口断言（空指针 / 越界 / 出参哨兵不变 / 视图内容 / 视图地址恒定 /
 *      归属核对 / 确定性）⇒ 与实现**同批**落地 ⇒ ⇒ 跑起来必须**全绿**。
 *
 *      ★ **断言锚（`18 篇` 的相关行 · 逐条对应）**：
 *        · **F1-10**「`XfMesh` SoA 拓扑契约已冻结；达成需：`XfMesh_Stats` 计数与
 *          手工建模一致，`XfMesh_AskFaceAdjacency` 邻接对称且无重复」⇒ ★ **面邻接
 *          仍是生成桩**（面拓扑属缝合批 `S2-MESH-SEW`）⇒ 本批以**边邻接**（与面邻接
 *          **同向同构**：行索引 = 边号、列索引 = 单元号）作**等价判据** ⇒
 *          `CaseEdgeAdjacency_SymmetricNoDuplicate`（对称 + 无重复 + 边界边 = 1）；
 *          「计数与手工建模一致」⇒ `CaseCounts_MatchHandModel`（9 边 / 7 面）。
 *        · **F0-08**「达成需：统计计数与实际数组长度一致」⇒
 *          `CaseCounts_MatchArrayLengths`（边号 / 面号集合**无洞** + CSR 行指针
 *          末项 = 总关联数 ⇒ 计数与数组长度**逐项对账**）。
 *        · ⚠ **`18 篇` 表 B-3.1（F3-01..F3-14）无一行属本族**（全是 L7 载荷 /
 *          L8 物理）⇒ ⇒ 本族与 F3 的映射**为空**，不牵强附会。
 *
 *      ★ **规范网格**：**A** = 两个四面体**共享一个面**（面去重 + 边邻接对称的
 *        判据）；**B** = **两块 · 行宽不等**（TET4 行宽 4 · TRI3 行宽 3 ⇒ 固定
 *        行宽的写法在多族下**必错** ⇒ 该网格专治此错）；**C** = TET10（**面 /
 *        边模板未冻结**的族 ⇒ 当前边界 = `XF_NOT_IMPLEMENTED`）。
 *
 *      ★ **哨兵**：失败路径用**唯一且与任何真实读数不重样**的哨兵（句柄
 *        `0xDEADBEEFDEADBEEF` · 计数 `0x5A5A…` · 指针哨兵指向**只读哨兵数组** ⇒
 *        绝不构造野指针）⇒ ⇒ 区分「没写」与「写了同值」。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/topology、mesh/mesh、core/mem、core/diag、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过；XF 诊断计数**零 fatal**
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `S2-MESH-TOPOLOGY-A` 的测试写面）：10 个
 *                      入口逐条断言；6 个「⏳ 待后续批」入口双轨断言。
 *      2026-10-25  rev2  ★ **派生拓扑落地后的重写**：6 个待兑现入口改为**真实
 *                      能力断言**（面 / 边 / 邻接 / 域清单）⇒ 「⏳ 待兑现」仅保留
 *                      **族模板未冻结**这一条边界（`XF_NOT_IMPLEMENTED`）⇒ 且该
 *                      边界**被断言**（不是跳过）⇒ 缺口可见、不被「全绿」掩盖。
 *============================================================================*/
#include "XF/Mesh/Topology.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>

namespace {

// ── 规范网格 A：两个四面体**共享一个面** ───────────────────────────────────
constexpr int64_t kNodeNumsA = 5;
constexpr int64_t kElemNumsA = 2;
constexpr int64_t kEdgeNumsA = 9;      ///< 手工建模：6 + 6 − 3（共享 3 条边）
constexpr int64_t kFaceNumsA = 7;      ///< 手工建模：4 + 4 − 1（共享 1 个面）
constexpr int32_t kFieldSetStructural = 1;

const XfElemBlock kBlocksA[1] = {
    { XF_ELEM_TET4, XF_FAMILY_TET, 4, 2, 0 }
};

const double kCoordsA[3 * 5] = {
    0.0, 0.0, 0.0,   1.0, 0.0, 0.0,   0.0, 1.0, 0.0,
    0.0, 0.0, 1.0,   0.0, 0.0, -1.0
};

/// 单元 0 = 四面体 (0,1,2,3) · 单元 1 = 四面体 (1,2,3,4) ⇒ **共享面 (1,2,3)**
const int32_t kElemsA[8] = { 0, 1, 2, 3,  1, 2, 3, 4 };

// ── 规范网格 B：**两块 · 行宽不等**（TET4 行宽 4 · TRI3 行宽 3）──────────────
// ★ 块 0 有 **2 个**四面体 ⇒ 三角形的行起点 = 2 × 4 = **8** ⇒ 固定行宽（4）的
//   写法会把它算成 4 ⇒ ⇒ 该网格**专治**「固定行宽」这一类错（行宽不等 × 块偏移）。
constexpr int64_t kNodeNumsB = 11;
constexpr int64_t kElemNumsB = 3;

const XfElemBlock kBlocksB[2] = {
    { XF_ELEM_TET4, XF_FAMILY_TET, 4, 2, 0 },
    { XF_ELEM_TRI3, XF_FAMILY_TRI, 3, 1, 2 }
};

const double kCoordsB[3 * 11] = {
    0.0, 0.0, 0.0,   1.0, 0.0, 0.0,   0.0, 1.0, 0.0,   // 节点 0-2
    0.0, 0.0, 1.0,   2.0, 0.0, 0.0,   3.0, 0.0, 0.0,   // 节点 3-5
    2.0, 1.0, 0.0,   2.0, 0.0, 1.0,   4.0, 0.0, 0.0,   // 节点 6-8
    5.0, 0.0, 0.0,   4.0, 1.0, 0.0                    // 节点 9-10
};

const int32_t kElemsB[11] = { 0, 1, 2, 3,  4, 5, 6, 7,  8, 9, 10 };

// ── 规范网格 C：TET10（**面 / 边模板未冻结**的族）────────────────────────────
const XfElemBlock kBlocksC[1] = {
    { XF_ELEM_TET10, XF_FAMILY_TET, 10, 1, 0 }
};

const double kCoordsC[3 * 10] = {
    0.0, 0.0, 0.0,   1.0, 0.0, 0.0,   0.0, 1.0, 0.0,   0.0, 0.0, 1.0,
    0.5, 0.0, 0.0,   0.5, 0.5, 0.0,   0.0, 0.5, 0.0,   0.0, 0.0, 0.5,
    0.5, 0.0, 0.5,   0.0, 0.5, 0.5
};

const int32_t kElemsC[10] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };

// ── 哨兵（**唯一且与任何真实读数不重样**）──────────────────────────────────
constexpr XfMesh   kMeshSentinel   = 0xDEADBEEFDEADBEEFull;
constexpr XfDofMap kDofMapSentinel = 0xDEADBEEFDEADBEEFull;
constexpr int32_t  kNodeNumsSent   = 0x5A5A5A5A;
constexpr int64_t  kCountSent      = 0x5A5A5A5A5A5A5A5A;
const int32_t kViewSentArray[4] = { -7, -7, -7, -7 };   ///< 指针哨兵的目标
const int64_t kIdSentArray[2]   = { -7, -7 };

// ── ⏳ 待后续批的开关（**判据只许变严**）──────────────────────────────────
constexpr bool kFaceEdgeTemplatesPending = true;  ///< 未冻结族的面 / 边模板

int& PendingItems()
{
    static int n = 0;
    return n;
}

/// ⏳ 待兑现清单（**先打印** ⇒ 缺口可见，不被「全绿」掩盖）
void ReportPendingItems()
{
    if (!kFaceEdgeTemplatesPending) {
        return;
    }
    std::printf("  PENDING [ElemFaces/FaceNodes/ElemEdges/EdgeNodes/AskEdgeAdjacency]"
                " 对 TET10 / HEX / PENTA / WEDGE / PYRAMID / 高阶壳 等**模板未冻结**族"
                " ⇒ 本批不可判定（`05 篇 §3.1` 的 XCMF 表未落地）\n");
    PendingItems() += 6;
}

/// 建网格（成功 ⇒ 句柄；失败 ⇒ 断言红并返回哨兵）
XfMesh BuildMesh(XfArena* arena, int64_t nodeNums, const double* coords,
                 int64_t blockNums, const XfElemBlock* blocks, int64_t elemsLen,
                 const int32_t* elems)
{
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(XfMesh_Create(arena, nodeNums, coords, blockNums, blocks, elemsLen,
                                elems, &mesh));
    return mesh;
}

// ══ XfMesh_ElemNodes ═══════════════════════════════════════════════════════
void CaseElemNodes_Contract()
{
    const int32_t* view = kViewSentArray;
    int32_t nn = kNodeNumsSent;
    // ① 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_ElemNodes(XF_HANDLE_NULL, 0, nullptr, &view, &nn), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemNodes(XF_HANDLE_NULL, 0, nullptr, nullptr, &nn), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemNodes(XF_HANDLE_NULL, 0, nullptr, &view, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsB, kCoordsB, 2, kBlocksB, 11, kElemsB);

    // ② 单元号越界 ⇒ XF_MESH_NOT_FOUND，且**出参逐字节保持哨兵**
    XF_ASSERT_ST(XfMesh_ElemNodes(mesh, -1, nullptr, &view, &nn), XF_MESH_NOT_FOUND);
    XF_ASSERT_ST(XfMesh_ElemNodes(mesh, kElemNumsB, nullptr, &view, &nn), XF_MESH_NOT_FOUND);
    XF_ASSERT_TRUE(view == kViewSentArray);
    XF_ASSERT_EQ(nn, kNodeNumsSent);

    // ③ 成功路径：块 0 的第 1 个四面体（TET4 · 行宽 4）⇒ 连接表那一行（**逐字**）
    const int32_t* v0 = nullptr;
    int32_t n0 = 0;
    XF_ASSERT_OK(XfMesh_ElemNodes(mesh, 0, nullptr, &v0, &n0));
    XF_ASSERT_EQ(n0, 4);
    XF_ASSERT_TRUE(v0 != nullptr);
    if (v0 != nullptr) {
        XF_ASSERT_EQ(v0[0], 0);
        XF_ASSERT_EQ(v0[1], 1);
        XF_ASSERT_EQ(v0[2], 2);
        XF_ASSERT_EQ(v0[3], 3);
    }

    // ③ 成功路径：块 0 的第 2 个四面体 ⇒ 行起点 = 4
    const int32_t* v1 = nullptr;
    int32_t n1 = 0;
    XF_ASSERT_OK(XfMesh_ElemNodes(mesh, 1, nullptr, &v1, &n1));
    XF_ASSERT_EQ(n1, 4);
    XF_ASSERT_TRUE(v1 != nullptr);
    if (v1 != nullptr) {
        XF_ASSERT_EQ(v1[0], 4);
        XF_ASSERT_EQ(v1[3], 7);
    }

    // ③ 成功路径：块 1（TRI3 · **行宽不等**）⇒ 行起点 = 2 × 4 = **8**（不是 4！）
    const int32_t* v2 = nullptr;
    int32_t n2 = 0;
    XF_ASSERT_OK(XfMesh_ElemNodes(mesh, 2, nullptr, &v2, &n2));
    XF_ASSERT_EQ(n2, 3);                 // ★ 不是块 0 的 4
    XF_ASSERT_TRUE(v2 != nullptr);
    if (v2 != nullptr) {
        XF_ASSERT_EQ(v2[0], 8);
        XF_ASSERT_EQ(v2[1], 9);
        XF_ASSERT_EQ(v2[2], 10);
    }

    // ⑦ 同一世代号下**视图地址恒定**（零拷贝 ⇒ 两次取同一地址）
    const int32_t* v3 = nullptr;
    int32_t n3 = 0;
    XF_ASSERT_OK(XfMesh_ElemNodes(mesh, 0, nullptr, &v3, &n3));
    XF_ASSERT_TRUE(v0 == v3);
    XF_ASSERT_EQ(n0, n3);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_ElemType ════════════════════════════════════════════════════════
void CaseElemType_Contract()
{
    XfElemType type = XF_ELEM_POINT;
    // ① 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_ElemType(XF_HANDLE_NULL, 0, &type), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemType(XF_HANDLE_NULL, 0, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsB, kCoordsB, 2, kBlocksB, 11, kElemsB);

    // ② 单元号越界 ⇒ XF_MESH_NOT_FOUND（出参不变）
    XF_ASSERT_ST(XfMesh_ElemType(mesh, -1, &type), XF_MESH_NOT_FOUND);
    XF_ASSERT_ST(XfMesh_ElemType(mesh, kElemNumsB, &type), XF_MESH_NOT_FOUND);
    XF_ASSERT_TRUE(type == XF_ELEM_POINT);

    // ③ 成功路径：**按块**给出求值族（多族 ⇒ 族号随单元变）
    XfElemType t0 = XF_ELEM_POINT;
    XfElemType t1 = XF_ELEM_POINT;
    XfElemType t2 = XF_ELEM_POINT;
    XF_ASSERT_OK(XfMesh_ElemType(mesh, 0, &t0));
    XF_ASSERT_OK(XfMesh_ElemType(mesh, 1, &t1));
    XF_ASSERT_OK(XfMesh_ElemType(mesh, 2, &t2));
    XF_ASSERT_TRUE(t0 == XF_ELEM_TET4);
    XF_ASSERT_TRUE(t1 == XF_ELEM_TET4);
    XF_ASSERT_TRUE(t2 == XF_ELEM_TRI3);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ 边族入口（单元→边 · 边→节点 · 边→单元邻接）═══════════════════════════
void CaseElemEdges_Contract()
{
    const int64_t* ids = kIdSentArray;
    const int32_t* nodes = kViewSentArray;
    int32_t n = kNodeNumsSent;

    // ① 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_ElemEdges(XF_HANDLE_NULL, 0, nullptr, &n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemEdges(XF_HANDLE_NULL, 0, &ids, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_EdgeNodes(XF_HANDLE_NULL, 0, nullptr, &n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_EdgeNodes(XF_HANDLE_NULL, 0, &nodes, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskEdgeAdjacency(XF_HANDLE_NULL, nullptr, &ids, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskEdgeAdjacency(XF_HANDLE_NULL, &ids, nullptr, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskEdgeAdjacency(XF_HANDLE_NULL, &ids, &ids, nullptr),
                 XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);

    // ② 单元号越界 ⇒ XF_MESH_NOT_FOUND 且出参不变
    XF_ASSERT_ST(XfMesh_ElemEdges(mesh, -1, &ids, &n), XF_MESH_NOT_FOUND);
    XF_ASSERT_ST(XfMesh_ElemEdges(mesh, 2, &ids, &n), XF_MESH_NOT_FOUND);
    XF_ASSERT_TRUE(ids == kIdSentArray);
    XF_ASSERT_EQ(n, kNodeNumsSent);

    // ③ 成功路径：四面体 = 6 条边；两个单元的边号**升序**
    const int64_t* e0 = nullptr;
    const int64_t* e1 = nullptr;
    int32_t n0 = 0;
    int32_t n1 = 0;
    XF_ASSERT_OK(XfMesh_ElemEdges(mesh, 0, &e0, &n0));
    XF_ASSERT_OK(XfMesh_ElemEdges(mesh, 1, &e1, &n1));
    XF_ASSERT_EQ(n0, 6);
    XF_ASSERT_EQ(n1, 6);
    if (e0 != nullptr && e1 != nullptr) {
        XF_ASSERT_TRUE(e0[0] < e0[1] && e0[1] < e0[2] && e0[2] < e0[3]
                       && e0[3] < e0[4] && e0[4] < e0[5]);
        XF_ASSERT_TRUE(e1[0] < e1[1] && e1[1] < e1[2] && e1[2] < e1[3]
                       && e1[3] < e1[4] && e1[4] < e1[5]);
    }

    // ③ 成功路径：边 → 节点（**规范化对**：小者在前）
    const int32_t* en = nullptr;
    int32_t enn = 0;
    XF_ASSERT_OK(XfMesh_EdgeNodes(mesh, 0, &en, &enn));
    XF_ASSERT_EQ(enn, 2);
    if (en != nullptr) {
        XF_ASSERT_EQ(en[0], 0);
        XF_ASSERT_EQ(en[1], 1);
    }
    // ② 边号越界 ⇒ XF_MESH_NOT_FOUND 且**出参保持调用方原值**（哨兵不被改写）
    en = kViewSentArray;
    enn = kNodeNumsSent;
    XF_ASSERT_ST(XfMesh_EdgeNodes(mesh, -1, &en, &enn), XF_MESH_NOT_FOUND);
    XF_ASSERT_ST(XfMesh_EdgeNodes(mesh, kEdgeNumsA, &en, &enn), XF_MESH_NOT_FOUND);
    XF_ASSERT_TRUE(en == kViewSentArray);
    XF_ASSERT_EQ(enn, kNodeNumsSent);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ ★ F1-10 等价判据：边邻接**对称且无重复** ════════════════════════════════
void CaseEdgeAdjacency_SymmetricNoDuplicate()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);

    const int64_t* rowPtr = nullptr;
    const int64_t* edgeElem = nullptr;
    int64_t edgeNums = 0;
    XF_ASSERT_OK(XfMesh_AskEdgeAdjacency(mesh, &rowPtr, &edgeElem, &edgeNums));
    XF_ASSERT_EQ(edgeNums, kEdgeNumsA);
    XF_ASSERT_TRUE(rowPtr != nullptr);
    XF_ASSERT_TRUE(edgeElem != nullptr);
    if (rowPtr == nullptr || edgeElem == nullptr) {
        XfMesh_Destroy(mesh);
        XfArena_Destroy(arena);
        return;
    }
    // ① CSR 行指针：首项恒 0 · 升序 · 末项 = 总关联数（6 + 6）
    XF_ASSERT_EQ(rowPtr[0], 0);
    XF_ASSERT_EQ(rowPtr[edgeNums], 12);
    for (int64_t i = 0; i < edgeNums; ++i) {
        XF_ASSERT_TRUE(rowPtr[i] <= rowPtr[i + 1]);
    }
    // ② **对称**：边 e 邻接单元 a ⇒ 边 e 也在单元 a 的边表里
    for (int64_t e = 0; e < edgeNums; ++e) {
        for (int64_t k = rowPtr[e]; k < rowPtr[e + 1]; ++k) {
            const int64_t elem = edgeElem[k];
            XF_ASSERT_TRUE(elem >= 0 && elem < kElemNumsA);
            const int64_t* ids = nullptr;
            int32_t cnt = 0;
            XF_ASSERT_OK(XfMesh_ElemEdges(mesh, elem, &ids, &cnt));
            bool found = false;
            if (ids != nullptr) {
                for (int32_t j = 0; j < cnt; ++j) {
                    if (ids[j] == e) { found = true; }
                }
            }
            XF_ASSERT_TRUE(found);   // ★ 对称性（缺此 ⇒ 邻接表与单元表脱节）
        }
    }
    // ③ **无重复**：同一条边的相邻单元号互不相同
    for (int64_t e = 0; e < edgeNums; ++e) {
        for (int64_t k = rowPtr[e]; k < rowPtr[e + 1]; ++k) {
            for (int64_t j = k + 1; j < rowPtr[e + 1]; ++j) {
                XF_ASSERT_NE(edgeElem[k], edgeElem[j]);
            }
        }
    }
    // ④ **边界边可辨**：共享面 (1,2,3) 的 3 条边各有 2 个相邻单元，其余 6 条各 1 个
    int64_t shared = 0;
    int64_t boundary = 0;
    for (int64_t e = 0; e < edgeNums; ++e) {
        const int64_t cnt = rowPtr[e + 1] - rowPtr[e];
        if (cnt == 2) { ++shared; } else if (cnt == 1) { ++boundary; }
    }
    XF_ASSERT_EQ(shared, 3);
    XF_ASSERT_EQ(boundary, 6);

    // ⑦ 确定性：连续两次取邻接 ⇒ 地址与内容**逐位相同**
    const int64_t* row2 = nullptr;
    const int64_t* elem2 = nullptr;
    int64_t nums2 = 0;
    XF_ASSERT_OK(XfMesh_AskEdgeAdjacency(mesh, &row2, &elem2, &nums2));
    XF_ASSERT_TRUE(rowPtr == row2);
    XF_ASSERT_TRUE(edgeElem == elem2);
    XF_ASSERT_EQ(edgeNums, nums2);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ 面族入口（单元→面 · 面→节点）══════════════════════════════════════════
void CaseElemFaces_Contract()
{
    const int64_t* ids = kIdSentArray;
    const int32_t* nodes = kViewSentArray;
    int32_t n = kNodeNumsSent;

    // ① 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_ElemFaces(XF_HANDLE_NULL, 0, nullptr, &n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemFaces(XF_HANDLE_NULL, 0, &ids, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_FaceNodes(XF_HANDLE_NULL, 0, nullptr, &n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_FaceNodes(XF_HANDLE_NULL, 0, &nodes, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);

    // ② 单元号越界 ⇒ XF_MESH_NOT_FOUND 且出参不变
    XF_ASSERT_ST(XfMesh_ElemFaces(mesh, -1, &ids, &n), XF_MESH_NOT_FOUND);
    XF_ASSERT_ST(XfMesh_ElemFaces(mesh, 2, &ids, &n), XF_MESH_NOT_FOUND);
    XF_ASSERT_TRUE(ids == kIdSentArray);
    XF_ASSERT_EQ(n, kNodeNumsSent);

    // ③ 成功路径：四面体 = 4 个面；两单元的共享面**必须是同一个全局面号**
    const int64_t* f0 = nullptr;
    const int64_t* f1 = nullptr;
    int32_t fn0 = 0;
    int32_t fn1 = 0;
    XF_ASSERT_OK(XfMesh_ElemFaces(mesh, 0, &f0, &fn0));
    XF_ASSERT_OK(XfMesh_ElemFaces(mesh, 1, &f1, &fn1));
    XF_ASSERT_EQ(fn0, 4);
    XF_ASSERT_EQ(fn1, 4);
    int64_t sharedFace = -1;
    if (f0 != nullptr && f1 != nullptr) {
        XF_ASSERT_TRUE(f0[0] < f0[1] && f0[1] < f0[2] && f0[2] < f0[3]);
        XF_ASSERT_TRUE(f1[0] < f1[1] && f1[1] < f1[2] && f1[2] < f1[3]);
        for (int32_t i = 0; i < fn0; ++i) {
            for (int32_t j = 0; j < fn1; ++j) {
                if (f0[i] == f1[j]) { sharedFace = f0[i]; }
            }
        }
    }
    XF_ASSERT_TRUE(sharedFace >= 0);   // ★ 共享面**必须**归一（去重生效）

    // ③ 成功路径：面 → 节点（共享面 = 节点集 {1,2,3}）
    const int32_t* fn = nullptr;
    int32_t fnn = 0;
    XF_ASSERT_OK(XfMesh_FaceNodes(mesh, sharedFace, &fn, &fnn));
    XF_ASSERT_EQ(fnn, 3);
    if (fn != nullptr) {
        XF_ASSERT_EQ(fn[0], 1);
        XF_ASSERT_EQ(fn[1], 2);
        XF_ASSERT_EQ(fn[2], 3);
    }
    // ② 面号越界 ⇒ XF_MESH_NOT_FOUND 且**出参保持调用方原值**（哨兵不被改写）
    fn = kViewSentArray;
    fnn = kNodeNumsSent;
    XF_ASSERT_ST(XfMesh_FaceNodes(mesh, -1, &fn, &fnn), XF_MESH_NOT_FOUND);
    XF_ASSERT_ST(XfMesh_FaceNodes(mesh, kFaceNumsA, &fn, &fnn), XF_MESH_NOT_FOUND);
    XF_ASSERT_TRUE(fn == kViewSentArray);
    XF_ASSERT_EQ(fnn, kNodeNumsSent);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ ★ F1-10「计数与手工建模一致」+ F0-08「计数与数组长度一致」═══════════════
void CaseCounts_MatchHandModel()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);

    // ① 边数 = 手工建模（9）
    const int64_t* rowPtr = nullptr;
    const int64_t* edgeElem = nullptr;
    int64_t edgeNums = 0;
    XF_ASSERT_OK(XfMesh_AskEdgeAdjacency(mesh, &rowPtr, &edgeElem, &edgeNums));
    XF_ASSERT_EQ(edgeNums, kEdgeNumsA);

    // ② 面数 = 手工建模（7）：全局面号的最大值 + 1
    const int64_t* f0 = nullptr;
    int32_t fn0 = 0;
    XF_ASSERT_OK(XfMesh_ElemFaces(mesh, 0, &f0, &fn0));
    const int64_t* f1 = nullptr;
    int32_t fn1 = 0;
    XF_ASSERT_OK(XfMesh_ElemFaces(mesh, 1, &f1, &fn1));
    int64_t faceMax = -1;
    if (f0 != nullptr) {
        for (int32_t i = 0; i < fn0; ++i) { if (f0[i] > faceMax) { faceMax = f0[i]; } }
    }
    if (f1 != nullptr) {
        for (int32_t i = 0; i < fn1; ++i) { if (f1[i] > faceMax) { faceMax = f1[i]; } }
    }
    XF_ASSERT_EQ(faceMax + 1, kFaceNumsA);

    // ③ ★ F0-08：边号 / 面号集合**无洞** ⇒ 计数与数组长度一致
    bool edgeSeen[16] = { false };
    int64_t edgeUsed = 0;
    for (int64_t e = 0; e < kElemNumsA; ++e) {
        const int64_t* ids = nullptr;
        int32_t cnt = 0;
        XF_ASSERT_OK(XfMesh_ElemEdges(mesh, e, &ids, &cnt));
        if (ids == nullptr) { continue; }
        for (int32_t i = 0; i < cnt; ++i) {
            XF_ASSERT_TRUE(ids[i] >= 0 && ids[i] < edgeNums);
            if (!edgeSeen[ids[i]]) { edgeSeen[ids[i]] = true; ++edgeUsed; }
        }
    }
    XF_ASSERT_EQ(edgeUsed, edgeNums);   // ★ 无洞：边号集合恰为 [0, edgeNums)
    bool faceSeen[16] = { false };
    int64_t faceUsed = 0;
    for (int64_t e = 0; e < kElemNumsA; ++e) {
        const int64_t* ids = nullptr;
        int32_t cnt = 0;
        XF_ASSERT_OK(XfMesh_ElemFaces(mesh, e, &ids, &cnt));
        if (ids == nullptr) { continue; }
        for (int32_t i = 0; i < cnt; ++i) {
            XF_ASSERT_TRUE(ids[i] >= 0 && ids[i] <= faceMax);
            if (!faceSeen[ids[i]]) { faceSeen[ids[i]] = true; ++faceUsed; }
        }
    }
    XF_ASSERT_EQ(faceUsed, faceMax + 1);   // ★ 无洞：面号集合恰为 [0, faceNums)

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_DomainNums / XfMesh_DomainElems ═════════════════════════════════
void CaseDomainEntries_Contract()
{
    int32_t dn = kNodeNumsSent;
    // ① 空指针 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_DomainNums(XF_HANDLE_NULL, &dn), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_DomainNums(XF_HANDLE_NULL, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);

    // ③ 未划分 ⇒ 域数恒 1
    dn = kNodeNumsSent;
    XF_ASSERT_OK(XfMesh_DomainNums(mesh, &dn));
    XF_ASSERT_EQ(dn, 1);

    // ① 空指针 / ② 域号非法 ⇒ XF_BAD_PARAM；未划分且非 0 ⇒ XF_MESH_NOT_PARTITIONED
    const int64_t* ids = kIdSentArray;
    int64_t cnt = kCountSent;
    XF_ASSERT_ST(XfMesh_DomainElems(mesh, 0, nullptr, &cnt), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_DomainElems(mesh, -1, &ids, &cnt), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_DomainElems(mesh, 1, &ids, &cnt), XF_MESH_NOT_PARTITIONED);
    XF_ASSERT_TRUE(ids == kIdSentArray);
    XF_ASSERT_EQ(cnt, kCountSent);

    // ③ 成功路径：域 0 = 全网格单元，**升序**；`elemNums` 出参**可空**
    XF_ASSERT_OK(XfMesh_DomainElems(mesh, 0, &ids, &cnt));
    XF_ASSERT_EQ(cnt, kElemNumsA);
    XF_ASSERT_TRUE(ids != nullptr);
    if (ids != nullptr) {
        for (int64_t i = 0; i < cnt; ++i) {
            XF_ASSERT_EQ(ids[i], i);   // ★ 升序且恰为 [0, elemNums)
        }
    }
    const int64_t* ids2 = nullptr;
    XF_ASSERT_OK(XfMesh_DomainElems(mesh, 0, &ids2, nullptr));
    XF_ASSERT_TRUE(ids2 == ids);   // ★ 同一世代号下**地址恒定**

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_DofRange ═══════════════════════════════════════════════════════
void CaseDofRange_Contract()
{
    int64_t begin = kCountSent;
    int64_t count = kCountSent;
    // ① 空指针 / 非法句柄 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_DofRange(XF_HANDLE_NULL, XF_HANDLE_NULL, 0, &begin, &count),
                 XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh meshA = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);
    XfMesh meshB = BuildMesh(arena, kNodeNumsA, kCoordsA, 1, kBlocksA, 8, kElemsA);
    XfDofMap mapA = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(meshA, kFieldSetStructural, &mapA));
    XfDofMap mapB = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(meshB, kFieldSetStructural, &mapB));

    // ① 空 dofMap / ② 非法域号 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfMesh_DofRange(meshA, XF_HANDLE_NULL, 0, &begin, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_DofRange(meshA, mapA, 1, &begin, &count), XF_BAD_PARAM);
    XF_ASSERT_EQ(begin, kCountSent);
    XF_ASSERT_EQ(count, kCountSent);

    // ★ **归属核对**：dofMap 属于**别的网格** ⇒ XF_MESH_DOF_MISMATCH
    XF_ASSERT_ST(XfMesh_DofRange(meshA, mapB, 0, &begin, &count), XF_MESH_DOF_MISMATCH);
    XF_ASSERT_EQ(begin, kCountSent);
    XF_ASSERT_EQ(count, kCountSent);

    // ③ 成功路径：单域 ⇒ [0, dofNums)（`begin` / `count` **可空**）
    XF_ASSERT_OK(XfMesh_DofRange(meshA, mapA, 0, &begin, &count));
    XF_ASSERT_EQ(begin, 0);
    XF_ASSERT_EQ(count, 3 * kNodeNumsA);
    XF_ASSERT_OK(XfMesh_DofRange(meshA, mapA, 0, nullptr, nullptr));

    // ⑦ 确定性：连续两次取区间 ⇒ 逐位相同
    int64_t b2 = 0;
    int64_t c2 = 0;
    XF_ASSERT_OK(XfMesh_DofRange(meshA, mapA, 0, &b2, &c2));
    XF_ASSERT_EQ(begin, b2);
    XF_ASSERT_EQ(count, c2);

    XfMesh_Destroy(meshA);
    XfMesh_Destroy(meshB);
    XfArena_Destroy(arena);
}

// ══ 诚实边界：**族模板未冻结** ⇒ XF_NOT_IMPLEMENTED（出参不变）══════════════
void CaseUnsupportedFamily_Boundary()
{
    const int64_t* ids = kIdSentArray;
    const int32_t* nodes = kViewSentArray;
    int32_t n = kNodeNumsSent;
    int64_t cnt = kCountSent;

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, 10, kCoordsC, 1, kBlocksC, 10, kElemsC);

    // ★ 当前边界（**计入**断言）：TET10 的面 / 边模板未冻结 ⇒ XF_NOT_IMPLEMENTED
    XF_ASSERT_ST(XfMesh_ElemFaces(mesh, 0, &ids, &n), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfMesh_ElemEdges(mesh, 0, &ids, &n), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfMesh_AskEdgeAdjacency(mesh, &ids, &ids, &cnt), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfMesh_FaceNodes(mesh, 0, &nodes, &n), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfMesh_EdgeNodes(mesh, 0, &nodes, &n), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(ids == kIdSentArray);
    XF_ASSERT_TRUE(nodes == kViewSentArray);
    XF_ASSERT_EQ(n, kNodeNumsSent);
    XF_ASSERT_EQ(cnt, kCountSent);

    // ★ 边界**不牵连**其它入口：单元→节点 仍然可用（能力是**按族**判定的）
    const int32_t* v = nullptr;
    int32_t vn = 0;
    XF_ASSERT_OK(XfMesh_ElemNodes(mesh, 0, nullptr, &v, &vn));
    XF_ASSERT_EQ(vn, 10);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⏳ **待兑现**（**最终判据** · 原文保留 · 开关关闭后**立即生效**且必须转绿）
void CaseFaceEdgeTemplates_FinalCriterion()
{
    if (kFaceEdgeTemplatesPending) {
        return;   // ⏳ 待拓扑库批（面 / 边模板落地）
    }
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = BuildMesh(arena, 10, kCoordsC, 1, kBlocksC, 10, kElemsC);
    const int64_t* ids = nullptr;
    const int32_t* nodes = nullptr;
    int32_t n = 0;
    int64_t cnt = 0;
    XF_ASSERT_OK(XfMesh_ElemFaces(mesh, 0, &ids, &n));
    XF_ASSERT_OK(XfMesh_FaceNodes(mesh, 0, &nodes, &n));
    XF_ASSERT_OK(XfMesh_ElemEdges(mesh, 0, &ids, &n));
    XF_ASSERT_OK(XfMesh_EdgeNodes(mesh, 0, &nodes, &n));
    XF_ASSERT_OK(XfMesh_AskEdgeAdjacency(mesh, &ids, &ids, &cnt));
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L3 网格拓扑访问契约（S2-MESH-TOPOLOGY-A）===\n");

    // ⏳ **待后续批**的契约缺口清单（**先打印** ⇒ 缺口可见，不被「全绿」掩盖）
    ReportPendingItems();

    CaseElemNodes_Contract();
    CaseElemType_Contract();
    CaseElemEdges_Contract();
    CaseEdgeAdjacency_SymmetricNoDuplicate();
    CaseElemFaces_Contract();
    CaseCounts_MatchHandModel();
    CaseDomainEntries_Contract();
    CaseDofRange_Contract();
    CaseUnsupportedFamily_Boundary();
    CaseFaceEdgeTemplates_FinalCriterion();

    // · **零 fatal 诊断**：内核自洽守卫一旦触发必在这里显形
    int32_t fatal = 0;
    int32_t serious = 0;
    int32_t warning = 0;
    (void)XfDiag_Count(&fatal, &serious, &warning);
    XF_ASSERT_EQ(fatal, 0);

    XfTest::Report("Unit/Mesh/Topology");
    std::printf("[Unit/Mesh/Topology] pending-items=%d（未冻结族的面 / 边模板**不可判定**）\n",
                PendingItems());
    std::fflush(stdout);
    return XfTest::FailCount() == 0 ? 0 : 1;
}
