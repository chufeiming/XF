/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套具
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestRenumberL2.cpp
 *  模块:   tests / unit / mesh / renumber（重排判据的 **L2 侧独立复算**）
 *  职责:   用 **L2 排序引擎**（`XfOrder_Create` + `XfOrder_AskStats`）独立复算
 *          重排前后的精确 `nnz(L)` ⇒ 与 `src/Mesh/Renumber/Renumber.cpp` 的
 *          报告值对拍（**判据可复算** · 队列判据 ③）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **为什么必须独立成 TU**：`XF/Linalg/Ordering.h` 与 `XF/Mesh/Renumber.h`
 *        的**枚举成员名冲突**（`XF_ORDER_NATURAL` / `XF_ORDER_AMD` / … 两边同名
 *        同域）⇒ **同一 TU 不可共存** ⇒ 主测 TU（含 `Renumber.h`）与本 TU（含
 *        `Ordering.h`）必须分开 ⇒ 两侧只经**纯整型**签名通信。
 *      ★ **本 TU 是「独立复算」**：它**不调用**重排族的任何入口，而是**自己**按
 *        同一规格造网格、造节点图（组 = 单元 ⇒ 组内节点两两连边）、造对称模式
 *        矩阵（下三角 + 对角），再经 L2 取**符号分解的精确 nnz(L)** ⇒ ⇒ 与实现
 *        的报告值逐字相同即证明「实现没有另造一套口径」。
 *      ★ **网格规格必须与主测 TU 逐字一致**（`nx/ny/nz` 由主测传入；网格构造
 *        逻辑两边各写一份 ⇒ **不一致时数值对不上 ⇒ 断言当场红** ⇒ 这正是
 *        「独立复算」的牙齿所在）。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/ordering + linalg/sparse（L2 引擎 · 依赖方向向下）、core/mem
 *  导出:   XfTestL2_VerifyNodeFill
 *  不变量: 返回 0 ⇒ 两个 nnz(L) 已按给定置换算出；返回非 0 ⇒ 复算自身失败
 *  线程:   non-thread-safe（测试是串行的）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（R2 批次：重排族判据的 L2 侧独立复算）
 *============================================================================*/
#include "XF/Linalg/Ordering.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Mem.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <vector>

namespace {

/// 网格规格（节点数 = (nx+1)(ny+1)(nz+1)；单元数 = nx·ny·nz）
struct GridSpec {
    int64_t nodeNums;
    int64_t elemNums;
};

GridSpec Spec(int64_t nx, int64_t ny, int64_t nz)
{
    GridSpec s = {};
    s.nodeNums = (nx + 1) * (ny + 1) * (nz + 1);
    s.elemNums = nx * ny * nz;
    return s;
}

/// 节点号（**x 变化最快** ⇒ 自然序 = 字典序）
int64_t NodeIdOf(int64_t i, int64_t j, int64_t k, int64_t nx, int64_t ny)
{
    return (k * (ny + 1) + j) * (nx + 1) + i;
}

/// 单元的 8 个节点（**HEX8 标准序**：底面 0-3 · 顶面 4-7 对应）
void ElemNodes(int64_t e, int64_t nx, int64_t ny, int64_t nz, int64_t* out)
{
    const int64_t i = e % nx;
    const int64_t j = (e / nx) % ny;
    const int64_t k = e / (nx * ny);
    (void)nz;
    out[0] = NodeIdOf(i, j, k, nx, ny);
    out[1] = NodeIdOf(i + 1, j, k, nx, ny);
    out[2] = NodeIdOf(i + 1, j + 1, k, nx, ny);
    out[3] = NodeIdOf(i, j + 1, k, nx, ny);
    out[4] = NodeIdOf(i, j, k + 1, nx, ny);
    out[5] = NodeIdOf(i + 1, j, k + 1, nx, ny);
    out[6] = NodeIdOf(i + 1, j + 1, k + 1, nx, ny);
    out[7] = NodeIdOf(i, j + 1, k + 1, nx, ny);
}

/// 节点图边集（**组 = 单元 ⇒ 组内节点两两连边**；去重后升序）
std::vector<int64_t> NodeEdges(int64_t nx, int64_t ny, int64_t nz)
{
    const GridSpec s = Spec(nx, ny, nz);
    std::vector<int64_t> keys;
    keys.reserve(static_cast<size_t>(s.elemNums) * 28u);
    int64_t nodes[8] = {};
    for (int64_t e = 0; e < s.elemNums; ++e) {
        ElemNodes(e, nx, ny, nz, nodes);
        for (int64_t a = 0; a < 8; ++a) {
            for (int64_t b = a + 1; b < 8; ++b) {
                int64_t u = nodes[a];
                int64_t v = nodes[b];
                if (u > v) {
                    const int64_t t = u;
                    u = v;
                    v = t;
                }
                keys.push_back((u << 32) | v);
            }
        }
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    return keys;
}

/// 边集 ⇒ 对称模式矩阵（**下三角 + 对角**；列索引**行内升序**）
/// @param[in]  perm  旧号 → 新号（**nullptr ⇒ 自然序**）
XfStatus MakePattern(XfArena* arena, int64_t nodeNums, const std::vector<int64_t>& keys,
                     const int64_t* perm, XfMat* mat, int64_t* nnzOut)
{
    // 每行的列集合（新号空间）
    std::vector<std::vector<int32_t> > rows(static_cast<size_t>(nodeNums));
    for (size_t k = 0; k < keys.size(); ++k) {
        const int64_t u = keys[k] >> 32;
        const int64_t v = keys[k] & static_cast<int64_t>(0xFFFFFFFFu);
        int64_t a = u;
        int64_t b = v;
        if (perm != nullptr) {
            a = perm[u];
            b = perm[v];
        }
        if (a > b) {
            const int64_t t = a;
            a = b;
            b = t;
        }
        rows[static_cast<size_t>(b)].push_back(static_cast<int32_t>(a));
    }
    for (size_t i = 0; i < rows.size(); ++i) {
        std::sort(rows[i].begin(), rows[i].end());
        rows[i].push_back(static_cast<int32_t>(i));   // 对角（行内最大列 ⇒ 升序）
    }
    std::vector<int64_t> rowPtr(static_cast<size_t>(nodeNums) + 1u, 0);
    for (size_t i = 0; i < rows.size(); ++i) {
        rowPtr[i + 1] = rowPtr[i] + static_cast<int64_t>(rows[i].size());
    }
    const int64_t nnz = rowPtr[nodeNums];
    std::vector<int32_t> colIdx(static_cast<size_t>(nnz), 0);
    for (size_t i = 0; i < rows.size(); ++i) {
        for (size_t j = 0; j < rows[i].size(); ++j) {
            colIdx[static_cast<size_t>(rowPtr[i]) + j] = rows[i][j];
        }
    }
    XfMatDesc desc = {};
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = XF_MAT_SYMMETRIC;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = nodeNums;
    desc.rowPtrNums = nodeNums + 1;
    desc.colIdxNums = nnz;
    desc.rowPtr = rowPtr.data();
    desc.colIdx = colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    const XfStatus st = XfMat_CreatePattern(arena, &desc, mat);
    if (st == XF_OK) {
        *nnzOut = nnz;
    }
    return st;
}

/// 矩阵的**自然序精确 nnz(L)**（L2 符号分解 ⇒ 与实现同口径）
XfStatus ExactNnzL(XfArena* arena, XfMat mat, int64_t* out)
{
    // ⚠ `XfOrdering` 在公共头里是**不完整类型** ⇒ 按 L2 引擎自身的做法：
    //   用一个 `void*` 槽位承接句柄（引擎按字节写入）⇒ 不可传空指针
    //   （`XfOrder_Create` 对 `order == nullptr` 返 `XF_BAD_PARAM`）。
    void* slot = nullptr;
    XfOrdering* ord = static_cast<XfOrdering*>(static_cast<void*>(&slot));
    XfStatus st = XfOrder_Create(arena, mat, XF_ORDER_NATURAL, nullptr, ord);
    if (st != XF_OK) {
        return st;
    }
    XfOrderStats stats = {};
    stats.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
    st = XfOrder_AskStats(ord, &stats);
    if (st == XF_OK) {
        *out = stats.nnzFactorEst;
    }
    return st;
}

}  // namespace

extern "C" {

/// **独立复算**：节点图在给定置换前后的精确 `nnz(L)`
/// @param[in]  perm      旧号 → 新号（**nullptr ⇒ 只算重排前**）
/// @param[out] nnzBefore 重排前精确 nnz(L)
/// @param[out] nnzAfter  重排后精确 nnz(L)（`perm == nullptr` 时不写）
/// @return 0 = 复算完成；非 0 = 复算自身失败（状态码）
int XfTestL2_VerifyNodeFill(const int64_t* perm, int64_t nx, int64_t ny, int64_t nz,
                            int64_t* nnzBefore, int64_t* nnzAfter)
{
    if (nnzBefore == nullptr) {
        return static_cast<int>(XF_BAD_PARAM);
    }
    const GridSpec s = Spec(nx, ny, nz);
    const std::vector<int64_t> keys = NodeEdges(nx, ny, nz);
    XfArena* arena = nullptr;
    XfStatus st = XfArena_Create(1u << 20, &arena);
    if (st != XF_OK) {
        return static_cast<int>(st);
    }
    XfMat mat = XF_HANDLE_NULL;
    int64_t nnz = 0;
    st = MakePattern(arena, s.nodeNums, keys, nullptr, &mat, &nnz);
    if (st != XF_OK) {
        std::printf("  [L2 复算] 建模式失败：状态码=%d（节点数=%lld）\n",
                    static_cast<int>(st), static_cast<long long>(s.nodeNums));
        std::fflush(stdout);
    }
    if (st == XF_OK) {
        st = ExactNnzL(arena, mat, nnzBefore);
        if (st != XF_OK) {
            std::printf("  [L2 复算] 自然序 nnz(L) 失败：状态码=%d\n", static_cast<int>(st));
            std::fflush(stdout);
        }
    }
    if (st == XF_OK && perm != nullptr && nnzAfter != nullptr) {
        XfMat mat2 = XF_HANDLE_NULL;
        int64_t nnz2 = 0;
        st = MakePattern(arena, s.nodeNums, keys, perm, &mat2, &nnz2);
        if (st == XF_OK) {
            st = ExactNnzL(arena, mat2, nnzAfter);
        }
    }
    XfArena_Destroy(arena);
    if (st != XF_OK) {
        std::printf("  [L2 复算] 失败：状态码=%d\n", static_cast<int>(st));
        std::fflush(stdout);
    }
    return static_cast<int>(st);
}

}  // extern "C"
