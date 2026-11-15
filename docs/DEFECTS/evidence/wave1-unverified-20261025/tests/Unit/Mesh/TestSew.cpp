/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestSew.cpp
 *  模块:   tests / unit / mesh / sew（缝合族契约测试）
 *  职责:   L3 缝合族 7 入口对**冻结公共头** `include/XF/Mesh/Sew.h` 的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *  依赖:   mesh/sew、mesh/mesh、core/mem、core/handle、math/value、tests/framework
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过；缝合失败时出参保持原值
 *  线程:   non-thread-safe
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `S2-MESH-SEW`）
 *============================================================================*/
#include "XF/Mesh/Sew.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"
#include "XF/Math/Value.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// ── 夹具（**各只在一处定义**）──────────────────────────────────────────

/// 正常四边形（单位正方形 · 面非退化）
const double kQuadCoords[12] = {0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 1.0, 0.0};
const int32_t kQuadElems[4] = {0, 1, 2, 3};
const XfElemBlock kQuadBlock = {XF_ELEM_QUAD4, XF_FAMILY_QUAD, 4, 1, 0};

/// 退化四边形（0-1-2 **三点共线** ⇒ 面的最小高 = 0 ⇒ 破面 CRACK）
const double kDegQuadCoords[12] = {0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 2.0, 0.0, 0.0, 0.0, 1.0, 0.0};
/// 两个退化四边形（**节点互不重合** ⇒ 建网期校验可通过 ⇒ 两个独立破面）
const double kDegQuad2Coords[24] = {0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 2.0, 0.0, 0.0, 0.0, 1.0, 0.0,
                                    10.0, 0.0, 0.0, 11.0, 0.0, 0.0, 12.0, 0.0, 0.0, 10.0, 1.0, 0.0};
const int32_t kDegQuadElems[8] = {0, 1, 2, 3, 4, 5, 6, 7};
const int32_t kDegQuadElems2[4] = {0, 1, 2, 3};
const XfElemBlock kDegQuadBlock = {XF_ELEM_QUAD4, XF_FAMILY_QUAD, 4, 1, 0};
const XfElemBlock kDegQuad2Block = {XF_ELEM_QUAD4, XF_FAMILY_QUAD, 4, 2, 0};

/// 两个四面体共享一个面（**各自正定向** ⇒ 公共面法向相反 ⇒ 不应触发翻转）
const double kTetCoords[15] = {0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0,
                               0.0, 0.0, 1.0, 0.0, 0.0, -1.0};
const int32_t kTetElems[8] = {0, 1, 2, 3, 0, 2, 1, 4};
const XfElemBlock kTetBlock = {XF_ELEM_TET4, XF_FAMILY_TET, 4, 2, 0};

/// 未冻结面模板的族（HEX8 ⇒ 缝合批返 `XF_NOT_IMPLEMENTED`）
const double kHexCoords[24] = {0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 1.0, 0.0,
                               0.0, 0.0, 1.0, 1.0, 0.0, 1.0, 1.0, 1.0, 1.0, 0.0, 1.0, 1.0};
const int32_t kHexElems[8] = {0, 1, 2, 3, 4, 5, 6, 7};
const XfElemBlock kHexBlock = {XF_ELEM_HEX8, XF_FAMILY_HEX, 8, 1, 0};

/// 建网（**arena 由调用方持有** ⇒ 网格与缝合派生索引同寿命）
XfStatus MakeMesh(XfArena* arena, int64_t nodeNums, const double* coords,
                   const XfElemBlock* blk, int64_t elemNums, const int32_t* elems, XfMesh* mesh)
{
    return XfMesh_Create(arena, nodeNums, coords, 1, blk, elemNums * blk->nodeNums, elems, mesh);
}

// ── ① 默认值 ───────────────────────────────────────────────────────────

void CaseDefaults()
{
    XfSewOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    XF_ASSERT_OK(XfSew_Defaults(&opts));
    XF_ASSERT_EQ(opts.structSize, static_cast<int32_t>(sizeof(XfSewOpts)));
    XF_ASSERT_EQ(opts.geometryCheck, 1);
    XF_ASSERT_EQ(opts.propagateOrientation, 1);
    XF_ASSERT_TRUE(opts.maxBreakNums > 0);
    XfTolSet tol;
    XF_ASSERT_OK(XfTol_Defaults(&tol));
    XF_ASSERT_TRUE(opts.faceTol == tol.face);    // 容差唯一来源 = `Math/Value.h`
    XF_ASSERT_TRUE(opts.angleTol == tol.angle);
    XF_ASSERT_TRUE(opts.faceTol != opts.angleTol); // 量纲分层：面[m] 与角[rad] 不得混用
    XF_ASSERT_ST(XfSew_Defaults(nullptr), XF_BAD_PARAM);
}

// ── ② 未缝合阴性用例（**从未缝合 ⇒ XF_MESH_NOT_SEWN 且出参不动**）──────

void CaseNotSewnNegative()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 4, kQuadCoords, &kQuadBlock, 1, kQuadElems, &mesh));

    XfSewReport rep;
    std::memset(&rep, 0x5A, sizeof(rep));
    const XfSewReport before = rep;
    XF_ASSERT_ST(XfMesh_AskSewReport(mesh, &rep), XF_MESH_NOT_SEWN);
    XF_ASSERT_TRUE(std::memcmp(&rep, &before, sizeof(rep)) == 0);

    const int64_t dummy = 0;
    const int64_t* view = &dummy;
    int64_t nums = 0;
    XF_ASSERT_ST(XfMesh_AskBoundaryFaces(mesh, &view, &nums), XF_MESH_NOT_SEWN);
    XF_ASSERT_TRUE(view == &dummy);
    XF_ASSERT_EQ(nums, 0);
    view = &dummy;
    XF_ASSERT_ST(XfMesh_AskFreeEdges(mesh, &view, &nums), XF_MESH_NOT_SEWN);
    XF_ASSERT_TRUE(view == &dummy);
    XF_ASSERT_EQ(nums, 0);
    const int32_t* iflags = nullptr;
    XF_ASSERT_ST(XfMesh_AskFaceOrientation(mesh, &iflags, &nums), XF_MESH_NOT_SEWN);
    XF_ASSERT_TRUE(iflags == nullptr);
    XF_ASSERT_EQ(nums, 0);
    const XfFaceBreak* brk = nullptr;
    XF_ASSERT_ST(XfMesh_AskBrokenFaces(mesh, &brk, &nums), XF_MESH_NOT_SEWN);
    XF_ASSERT_TRUE(brk == nullptr);
    XF_ASSERT_EQ(nums, 0);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ③ 单四边形（面表 / 边界面 / 自由边 / 定向位 / 空破面清单）──────────

void CaseSingleQuad()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 4, kQuadCoords, &kQuadBlock, 1, kQuadElems, &mesh));
    XfSewReport rep;
    XF_ASSERT_OK(XfMesh_Sew(mesh, nullptr, &rep));
    XF_ASSERT_EQ(rep.sewn, 1);
    XF_ASSERT_EQ(rep.faceNums, 1);
    XF_ASSERT_EQ(rep.interiorFaceNums, 0);
    XF_ASSERT_EQ(rep.boundaryFaceNums, 1);
    XF_ASSERT_EQ(rep.freeEdgeNums, 4);
    XF_ASSERT_EQ(rep.breakNums, 0);
    XF_ASSERT_EQ(rep.breakTotalNums, 0);
    XF_ASSERT_EQ(rep.breakTruncated, 0);
    XF_ASSERT_EQ(rep.flippedElemNums, 0);
    XF_ASSERT_EQ(rep.unorientedElemNums, 1);   // 单元无内部面 ⇒ 传播未覆盖
    XF_ASSERT_EQ(rep.orientationComplete, 0);

    const int64_t* faces = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfMesh_AskBoundaryFaces(mesh, &faces, &nums));
    XF_ASSERT_EQ(nums, 1);
    XF_ASSERT_EQ(faces[0], 0);
    const int64_t* edges = nullptr;
    XF_ASSERT_OK(XfMesh_AskFreeEdges(mesh, &edges, &nums));
    XF_ASSERT_EQ(nums, 4);
    for (int64_t i = 0; i < nums; ++i) {
        XF_ASSERT_TRUE(edges[2 * i] < edges[2 * i + 1]);   // 小者在前
    }
    const int32_t* flags = nullptr;
    XF_ASSERT_OK(XfMesh_AskFaceOrientation(mesh, &flags, &nums));
    XF_ASSERT_EQ(nums, 1);
    XF_ASSERT_EQ(flags[0], 0);                            // 自由面 ⇒ 未定向
    const XfFaceBreak* brk = nullptr;
    XF_ASSERT_OK(XfMesh_AskBrokenFaces(mesh, &brk, &nums));
    XF_ASSERT_EQ(nums, 0);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ④ 两四面体共享一面（**内部面 + 定向传播闭合 + 零翻转**）──────────

void CaseTwoTets()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 5, kTetCoords, &kTetBlock, 2, kTetElems, &mesh));
    XfSewReport rep;
    XF_ASSERT_OK(XfMesh_Sew(mesh, nullptr, &rep));
    XF_ASSERT_EQ(rep.sewn, 1);
    XF_ASSERT_EQ(rep.faceNums, 7);            // 1 内部 + 6 边界
    XF_ASSERT_EQ(rep.interiorFaceNums, 1);
    XF_ASSERT_EQ(rep.boundaryFaceNums, 6);
    XF_ASSERT_EQ(rep.freeEdgeNums, 6);        // 公共面的 3 条边被 2 单元共用 ⇒ 非自由边
    XF_ASSERT_EQ(rep.breakTotalNums, 0);
    XF_ASSERT_EQ(rep.flippedElemNums, 0);     // ★ 模板一致朝外 ⇒ 正确定向的网格零翻转
    XF_ASSERT_EQ(rep.unorientedElemNums, 0);
    XF_ASSERT_EQ(rep.orientationComplete, 1);

    const int64_t* faces = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfMesh_AskBoundaryFaces(mesh, &faces, &nums));
    XF_ASSERT_EQ(nums, 6);
    for (int64_t i = 1; i < nums; ++i) {
        XF_ASSERT_TRUE(faces[i - 1] < faces[i]);   // 边界面号升序
    }
    const int32_t* flags = nullptr;
    XF_ASSERT_OK(XfMesh_AskFaceOrientation(mesh, &flags, &nums));
    XF_ASSERT_EQ(nums, 8);                       // Σ 各单元局部面数 = 2 × 4
    int32_t ones = 0;
    for (int64_t i = 0; i < nums; ++i) {
        if (flags[i] == 1) { ++ones; }
    }
    XF_ASSERT_EQ(ones, 2);                      // 内部面的两条记录（每单元一条）

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ⑤ 退化面（**破面 CRACK + 失败不出参 + 破面清单可事后查询**）───────

void CaseDegenerateQuad()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 4, kDegQuadCoords, &kDegQuadBlock, 1, kDegQuadElems2, &mesh));
    XfSewReport rep;
    std::memset(&rep, 0x5A, sizeof(rep));
    const XfSewReport before = rep;
    XF_ASSERT_ST(XfMesh_Sew(mesh, nullptr, &rep), XF_MESH_DEGENERATE);
    XF_ASSERT_TRUE(std::memcmp(&rep, &before, sizeof(rep)) == 0);   // ★ 失败不出参

    XF_ASSERT_OK(XfMesh_AskSewReport(mesh, &rep));
    XF_ASSERT_EQ(rep.sewn, 0);
    XF_ASSERT_EQ(rep.breakNums, 1);
    XF_ASSERT_EQ(rep.breakTotalNums, 1);
    XF_ASSERT_EQ(rep.breakTruncated, 0);
    const XfFaceBreak* brk = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfMesh_AskBrokenFaces(mesh, &brk, &nums));
    XF_ASSERT_EQ(nums, 1);
    XF_ASSERT_EQ(brk[0].faceId, 0);
    XF_ASSERT_EQ(brk[0].reason, XF_SEW_BREAK_CRACK);
    XF_ASSERT_EQ(brk[0].elemA, 0);
    XF_ASSERT_EQ(brk[0].elemB, -1);
    XF_ASSERT_EQ(brk[0].elemFaceA, 0);
    XF_ASSERT_EQ(brk[0].elemFaceB, -1);
    XfTolSet tol;
    XF_ASSERT_OK(XfTol_Defaults(&tol));
    XF_ASSERT_TRUE(brk[0].deviation <= tol.face);   // 退化偏差 [m] ≤ 面容差

    // ★ 破面/自由边自洽：本夹具**只有一个面且它就是破面** ⇒ 其 4 条边全是自由边
    const int64_t* edges = nullptr;
    XF_ASSERT_OK(XfMesh_AskFreeEdges(mesh, &edges, &nums));
    XF_ASSERT_EQ(nums, 4);
    XF_ASSERT_EQ(rep.freeEdgeNums, 4);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ⑥ 破面清单截断（**截断必须可见**）─────────────────────────────────

void CaseBreakTruncation()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 8, kDegQuad2Coords, &kDegQuad2Block, 2, kDegQuadElems, &mesh));
    XfSewOpts opts;
    XF_ASSERT_OK(XfSew_Defaults(&opts));
    opts.maxBreakNums = 1;
    XfSewReport rep;
    XF_ASSERT_ST(XfMesh_Sew(mesh, &opts, &rep), XF_MESH_DEGENERATE);
    XF_ASSERT_OK(XfMesh_AskSewReport(mesh, &rep));
    XF_ASSERT_EQ(rep.breakNums, 1);
    XF_ASSERT_EQ(rep.breakTotalNums, 2);
    XF_ASSERT_EQ(rep.breakTruncated, 1);
    const XfFaceBreak* brk = nullptr;
    int64_t nums = 0;
    XF_ASSERT_OK(XfMesh_AskBrokenFaces(mesh, &brk, &nums));
    XF_ASSERT_EQ(nums, 1);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ⑦ 未冻结族（**`XF_NOT_IMPLEMENTED` · 不是失败后的部分结果**）─────

void CaseUnsupportedFamily()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 8, kHexCoords, &kHexBlock, 1, kHexElems, &mesh));
    XfSewReport rep;
    std::memset(&rep, 0x5A, sizeof(rep));
    const XfSewReport before = rep;
    XF_ASSERT_ST(XfMesh_Sew(mesh, nullptr, &rep), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(std::memcmp(&rep, &before, sizeof(rep)) == 0);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ⑧ 非法入参（**structSize 门 / maxBreakNums 门 / 空出参**）────────

void CaseBadParams()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 4, kQuadCoords, &kQuadBlock, 1, kQuadElems, &mesh));
    XfSewOpts opts;
    XF_ASSERT_OK(XfSew_Defaults(&opts));
    opts.structSize = 0;
    XF_ASSERT_ST(XfMesh_Sew(mesh, &opts, nullptr), XF_BAD_PARAM);
    XF_ASSERT_OK(XfSew_Defaults(&opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfSewOpts)) - 1;
    XF_ASSERT_ST(XfMesh_Sew(mesh, &opts, nullptr), XF_BAD_PARAM);
    XF_ASSERT_OK(XfSew_Defaults(&opts));
    opts.maxBreakNums = -1;
    XF_ASSERT_ST(XfMesh_Sew(mesh, &opts, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskSewReport(mesh, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskBoundaryFaces(mesh, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskFreeEdges(mesh, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskFaceOrientation(mesh, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskBrokenFaces(mesh, nullptr, nullptr), XF_BAD_PARAM);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ── ⑨ 确定性（**同一网格 + 同一 opts ⇒ 逐位相同**）────────────────────

void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(65536, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(MakeMesh(arena, 5, kTetCoords, &kTetBlock, 2, kTetElems, &mesh));
    XfSewReport r1;
    XF_ASSERT_OK(XfMesh_Sew(mesh, nullptr, &r1));
    const int64_t* f1 = nullptr;
    int64_t n1 = 0;
    XF_ASSERT_OK(XfMesh_AskBoundaryFaces(mesh, &f1, &n1));
    XfSewReport r2;
    XF_ASSERT_OK(XfMesh_Sew(mesh, nullptr, &r2));
    const int64_t* f2 = nullptr;
    int64_t n2 = 0;
    XF_ASSERT_OK(XfMesh_AskBoundaryFaces(mesh, &f2, &n2));
    XF_ASSERT_EQ(n1, n2);
    XF_ASSERT_TRUE(std::memcmp(f1, f2, static_cast<size_t>(n1) * sizeof(int64_t)) == 0);
    XF_ASSERT_TRUE(std::memcmp(&r1, &r2, sizeof(r1)) == 0);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    CaseDefaults();
    CaseNotSewnNegative();
    CaseSingleQuad();
    CaseTwoTets();
    CaseDegenerateQuad();
    CaseBreakTruncation();
    CaseUnsupportedFamily();
    CaseBadParams();
    CaseDeterminism();
    XfTest::Report("Unit/Mesh/Sew");
    std::fflush(stdout);
    return XfTest::FailCount() == 0 ? 0 : 1;
}
