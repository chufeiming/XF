/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套具
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Renumber/RenumberInternal.h
 *  模块:   mesh（L3 网格） / renumber（族私有内部形态与接缝）
 *  职责:   重排族私有声明：邻接边集、图模式、L2 排序调用
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **私有 ⇒ ABI 中性**：本头不进 `include/` ⇒ 不进 ABI 快照 ⇒ 内部符号
 *        保持内部（与 L2 `LinalgInternal.h` / L3 `MeshInternal.h` 同范式）。
 *      ★ **族内唯一事实源**：跨 TU 的接缝声明只此一处。
 *      ★ ★ **本头刻意「不包含 `XF/Mesh/Renumber.h`，也不包含
 *        `XF/Linalg/Ordering.h`」** —— 两者的**枚举成员名冲突**
 *        （`XF_ORDER_NATURAL` / `XF_ORDER_AMD` / `XF_ORDER_COLAMD` /
 *        `XF_ORDER_RCM` / `XF_ORDER_ND` 两边同名同域）⇒ **同一 TU 不可共存**
 *        ⇒ 公共面缺陷（待负责人裁定：重命名其中一侧的枚举成员 ⇒ 属公共面窗口）。
 *        ⇒ 因此本族分两个 TU —— ① 引擎 TU 包含 `Ordering.h`（不碰 L3 枚举）；
 *        ② 入口 TU 包含 `Renumber.h`（不碰 L2 枚举）；两侧只经本头的**纯
 *        整型**签名通信。
 *      ★ **排序与填充口径不另造**：本族只**造图**，排序与 nnz(L) 一律交给 L2
 *        `XfOrder_Create` / `XfOrder_AskStats` ⇒ 前后同口径、可复算。
 *      ★ **边集的规范形**：键恒为 `(u<<32)|v`（`u < v`）⇒ 天然按 `(u,v)` 升序
 *        ⇒ 去重后即规范形 ⇒ 同一输入逐位相同（无哈希序依赖）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、linalg/sparse、mesh/mesh（L3 层内私有接缝）
 *  导出:   XfRenumEdgeSet、XfRenum_AllocT、XfRenum_MakeMat、XfRenum_FreeEdges、
 *          XfRenum_BuildEdges、XfRenum_OrderAndFill（族内接缝）
 *  不变量: 边集键恒为 `(u<<32)|v`（`u < v`）⇒ 升序且无重复；`perm[permInv[k]] == k`
 *  线程:   ctx-confined（写只在重排内；置换视图读在重排后）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（R2 批次：重排族引擎落地）
 *      2026-10-25  rev2  **类型前置**：`XfRenumEdgeSet` 的定义移到 `XfRenum_MakeMat`
 *                    **之前**（原次序为「先用后声明」⇒ **该头从未被编译过** ⇒
 *                    一旦接线即编译失败）；「导出」清单按 `plancheck` P005/P006
 *                    逐条列实名（`XfRenum_*` 通配写法被判「幽灵 API」）。**私有
 *                    头 ⇒ ABI 中性**。
 *============================================================================*/
#ifndef XF_MESH_RENUMBERINTERNAL_H
#define XF_MESH_RENUMBERINTERNAL_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Linalg/Sparse.h"

#include "MeshInternal.h"   // L3 层内私有接缝（`XfMeshImpl` 等）

#include <cstdint>

/// 重排目标图种类（**三张图不可混用**：`Renumber.h` §6.1）
#define XF_RENUM_TGT_NODE 0   ///< 节点邻接（单元邻接的节点投影）
#define XF_RENUM_TGT_ELEM 1   ///< 单元邻接（共节点；**族无关** ⇒ 可作基准量）
#define XF_RENUM_TGT_DOF  2   ///< DOF 邻接（稀疏模式的对称模式）

/// 无向邻接边集（**键 = `(u<<32)|v`，`u < v`** ⇒ 升序 · 无重复）
typedef struct XfRenumEdgeSet {
    int64_t  nums;   ///< 边数
    int64_t* key;    ///< 边键数组（长度 = `nums`）
} XfRenumEdgeSet;

#ifdef __cplusplus
/// 堆分配（T 类型 · 失败即 XF_OOM · **禁裸 new/delete**）
template <typename T>
inline XfStatus XfRenum_AllocT(size_t count, T** out)
{
    void* raw = nullptr;
    const XfStatus st = XfMem_Alloc(count * sizeof(T), &raw);
    if (st != XF_OK) {
        return st;
    }
    *out = static_cast<T*>(raw);
    return XF_OK;
}

/// 边集 ⇒ 对称模式矩阵（**只存下三角 + 对角**；只建模式，不建数值）。
/// @note 放在族私有头里（`inline`）⇒ 模式构造是**唯一事实源**、无重复实现。
inline XfStatus XfRenum_MakeMat(XfArena* arena, int64_t n, const XfRenumEdgeSet* e,
                                 XfMat* mat)
{
    if (arena == nullptr || e == nullptr || mat == nullptr || n < 1 || n > INT32_MAX) {
        return XF_BAD_PARAM;
    }
    int32_t* cnt = nullptr;
    int64_t* rowPtr = nullptr;
    int32_t* col = nullptr;
    XfStatus st = XfRenum_AllocT(static_cast<size_t>(n), &cnt);
    if (st == XF_OK) {
        st = XfRenum_AllocT(static_cast<size_t>(n + 1), &rowPtr);
    }
    if (st == XF_OK) {
        for (int64_t i = 0; i < n; ++i) {
            cnt[i] = 1;   // 对角恒在
        }
        for (int64_t k = 0; k < e->nums; ++k) {
            const int64_t v = e->key[k] & static_cast<int64_t>(0xFFFFFFFFu);
            if (v < 0 || v >= n) {
                st = XF_BAD_PARAM;
                break;
            }
            ++cnt[v];
        }
    }
    if (st == XF_OK) {
        rowPtr[0] = 0;
        for (int64_t i = 0; i < n; ++i) {
            rowPtr[i + 1] = rowPtr[i] + cnt[i];
        }
        const int64_t nnz = rowPtr[n];
        if (nnz > INT32_MAX) {   // L2 模式校验上限（`Csr.cpp`）
            st = XF_OOM;
        } else {
            st = XfRenum_AllocT(static_cast<size_t>(nnz), &col);
        }
        if (st == XF_OK) {
            for (int64_t i = 0; i < n; ++i) {
                cnt[i] = static_cast<int32_t>(rowPtr[i]);
            }
            for (int64_t k = 0; k < e->nums; ++k) {
                const int64_t u = e->key[k] >> 32;
                const int64_t v = e->key[k] & static_cast<int64_t>(0xFFFFFFFFu);
                col[cnt[v]++] = static_cast<int32_t>(u);   // 下三角：行 v、列 u
            }
            for (int64_t i = 0; i < n; ++i) {
                col[rowPtr[i + 1] - 1] = static_cast<int32_t>(i);   // 对角（末列）
            }
            XfMatDesc desc = {};
            desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
            desc.symmetry = XF_MAT_SYMMETRIC;
            desc.valueKind = XF_VALUE_F64;
            desc.rowNums = n;
            desc.rowPtrNums = n + 1;
            desc.colIdxNums = nnz;
            desc.rowPtr = rowPtr;
            desc.colIdx = col;
            desc.domainNums = 1;
            desc.rowOwner = nullptr;
            st = XfMat_CreatePattern(arena, &desc, mat);
        }
    }
    if (col != nullptr) { XfMem_Free(col); }
    if (rowPtr != nullptr) { XfMem_Free(rowPtr); }
    if (cnt != nullptr) { XfMem_Free(cnt); }
    return st;
}
extern "C" {
#endif

/// 释放边集（`XfMem_Free(NULL)` 是无操作）。
void XfRenum_FreeEdges(XfRenumEdgeSet* e);

/// 目标图 ⇒ 无向边集（**组内两两连边**；组 = 单元节点表 / 单元表 / DOF 表）。
/// @param[in]  m       网格内部形态（**只读**）。
/// @param[in]  target  `XF_RENUM_TGT_*`。
/// @param[in]  perNode 每节点 DOF 数（仅 DOF 图用；其余传 0）。
/// @param[in]  relabel 自然 DOF 号 → 实际 DOF 号的重标（可空 = 恒等）。
/// @param[out] out     出参边集（**调用方须经 `XfRenum_FreeEdges` 释放**）。
/// @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
XfStatus XfRenum_BuildEdges(const XfMeshImpl* m, int32_t target, int32_t perNode,
                             const int64_t* relabel, XfRenumEdgeSet* out);

/// 边集 ⇒ 排序 + 填充（**复用 L2 `XfOrder_Create`** ⇒ 排序口径与 L2 完全一致）。
/// @param[in]  arena 作用域 Arena（排序对象与模式矩阵随之整体释放）。
/// @param[in]  n     实体数（矩阵阶数）。
/// @param[in]  e     出参边集（由 `XfRenum_BuildEdges` 给出）。
/// @param[in]  method L3 `XfOrderMethod` 的**取值**（0=NATURAL/1=AMD/2=COLAMD/
///                3=RCM/4=ND；★ 枚举名不可见 ⇒ 取值镜像，入口 TU 用
///                `static_assert` 钉死）。
/// @param[out] perm    出参旧号 → 新号（长度 = `n`；调用方分配）。
/// @param[out] permInv 出参新号 → 旧号（长度 = `n`；调用方分配）。
/// @param[out] nnzBefore 出参**重排前**（自然序）精确 nnz(L)（可空）。
/// @param[out] nnzAfter  出参**重排后**精确 nnz(L)（可空）。
/// @param[out] bwAfter   出参重排后带宽（可空）。
/// @return XF_OK；参数非法返回 XF_BAD_PARAM；L2 拒单（矩阵过小/模式退化）返回
///         `XF_LINALG_ORDER_REJECT`；内存不足返回 XF_OOM。
XfStatus XfRenum_OrderAndFill(XfArena* arena, int64_t n, const XfRenumEdgeSet* e,
                               int32_t method, int64_t* perm, int64_t* permInv,
                               int64_t* nnzBefore, int64_t* nnzAfter, int64_t* bwAfter);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* XF_MESH_RENUMBERINTERNAL_H */
