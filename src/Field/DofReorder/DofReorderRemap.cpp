/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Field/DofReorder/DofReorderRemap.cpp
 *  模块:   field（L4） / dofreorder（真实实现 · 批次 2/2）
 *  职责:   实现 `Field/DofReorder.h` 的**后 3 个入口**：`XfDofMap_RemapAsk`
 *          `XfDofPerm_Remap` `XfDofSubset_Remap`
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本文件只做「编号装配」，不做任何排序决策**：顺序由 L2 的 ordering 结果
 *      给出，本层只把它变成索引结构（与 `DofReorder.cpp` 头注同款纪律）。
 *
 *      **★ 为什么这两个入口必须借 L3 的层内接缝**：`XfDofMap` 是 **L3 私有**的
 *      句柄（槽位表在 `src/Mesh/Mesh/MeshDof.cpp` 的函数内静态局部量里）⇒ **L4
 *      无法自铸 `XfDofMap` 句柄** ⇒ 若不借接缝，`XfDofPerm_Remap` 与
 *      `XfDofSubset_Remap` 就**产不出「真正的 `XfDofMap`」**（裁定 3 的 B-10
 *      闭合点落空）。故本文件经 `MeshInternal.h`（L3 私有头）用两个层内接缝：
 *      `XfDofMapInt_AskLayout`（读布局）与 `XfDofMapInt_CreateDerived`（造派生
 *      映射）⇒ **公共面零变化**（ABI 快照逐字节不变）。
 *
 *      **派生映射只存「目标号 → 源号」这一个方向**：置换与子集**共用**它
 *      （置换：新号→旧号；子集：局部号→源号）⇒ 一个字段覆盖两种语义；反向
 *      由读方求逆 ⇒ L3 的 `XfDofMap_AskPermutation` 落地时不必再存一份 ⇒
 *      **不产生第二份真相**。
 *
 *      **失败即「无此结果」**：除 `XF_OVERFLOW`（本文件不涉及）外，一切失败
 *      **不写**出参 ⇒ `*out` 保持调用方原值。
 *
 *      **两遍装配**（模式与数值分离）：先**验**源映射 / 置换 / 子集，全部判过
 *      之后才**写**出参 ⇒ 不存在「写了一半才发现非法」的中间态。
 *------------------------------------------------------------------------------
 *  依赖:   field/dofreorder、core/mem、core/handle、mesh/mesh（L3 层内接缝）
 *  导出:   XfDofMap_RemapAsk、XfDofPerm_Remap、XfDofSubset_Remap
 *  不变量: 失败时出参保持原值；派生映射的节点内宽度与节点数沿用源映射
 *  线程:   句柄表 ctx-confined（写路径仅接缝）；读路径可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（`S2-FIELD-DOFREORDER-A` 批次 2/2：后 3 个入口
 *                        真实实现；经 L3 层内接缝产出真正的 `XfDofMap`）
 *============================================================================*/
#include "XF/Field/DofReorder.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
// L3 层内接缝的**唯一事实源**（L3 私有头 · 不进公共面）：
//   XfDofMapInt_AskLayout     —— 读编号布局（节点内宽度 / 节点数 / 总数）
//   XfDofMapInt_CreateDerived —— 造「派生」映射句柄（重排 / 子集后的编号）
// ⚠ 本文件**只经这两个函数**与 L3 交互 ⇒ **不触碰 `XfDofMapImpl` 的布局**
//   （L3 改内部结构时本文件不必改）。
#include "MeshInternal.h"

#include "DofReorderInternal.h"

#include <cstddef>
#include <cstdint>

namespace {

/// 子集「不在本集内」的标记（照 `XfDofSubset.forward` 的约定：−1）。
constexpr int64_t kNotInSubset = -1;

/// 子集合法性校验（契约语义：**索引越界 / 非单调 / 自指 / 重名**）。
///
/// ⚠ **只读、不写**：校验全过才让调用方写出参 ⇒ 失败时**没有任何中间态**
///   （两遍装配：模式与数值分离）。
/// ⚠ **逆表必须严格递增**：`XfDofSubset_Split` 与 `XfDofSubset_Independent` 产出的
///   `inverse` 都是「集合元素的递增枚举」⇒ 非单调者**不是**本族产出的子集 ⇒ 判
///   `XF_FIELD_SUBSET_INVALID`（契约的「非单调」语义）。
XfStatus CheckSubset(const XfDofSubset* sub)
{
    const int64_t srcNums = sub->srcNums;
    const int64_t dofNums = sub->dofNums;
    if (srcNums < 0 || dofNums < 0 || dofNums > srcNums) {
        return XF_FIELD_SUBSET_INVALID;   // 规模非法
    }
    // ① 逆表（局部号 → 源号）：索引越界 + 严格递增
    int64_t prev = -1;
    for (int64_t j = 0; j < dofNums; ++j) {
        const int64_t s = sub->inverse[static_cast<size_t>(j)];
        if (s < 0 || s >= srcNums) {
            return XF_FIELD_SUBSET_INVALID;   // 索引越界
        }
        if (j > 0 && s <= prev) {
            return XF_FIELD_SUBSET_INVALID;   // 非单调
        }
        prev = s;
    }
    // ② 正表（源号 → 局部号）：索引越界 + 与逆表**自洽**（自指 / 重名）
    int64_t inSet = 0;
    for (int64_t i = 0; i < srcNums; ++i) {
        const int64_t f = sub->forward[static_cast<size_t>(i)];
        if (f == kNotInSubset) {
            continue;                        // 不在本集内（约定标记 −1）
        }
        if (f < 0 || f >= dofNums) {
            return XF_FIELD_SUBSET_INVALID;   // 索引越界
        }
        if (sub->inverse[static_cast<size_t>(f)] != i) {
            return XF_FIELD_SUBSET_INVALID;   // 正表与逆表不自洽（自指 / 重名）
        }
        ++inSet;
    }
    // ③ 计数：正表的在集元素数必须等于子集阶数（少 ⇒ 有漏；多 ⇒ 有重）
    if (inSet != dofNums) {
        return XF_FIELD_SUBSET_INVALID;
    }
    return XF_OK;
}

/// 读源映射的编号布局（**两遍**：先判句柄，再写三个出参）。
///
/// ⚠ `dofPerNode` 必填（契约只把 `nodeNums` / `dofNums` 标为「可空」）⇒ 它为
///   NULL 即「无意义调用」⇒ `XF_BAD_PARAM`。
/// ⚠ 失败时**三个出参一个都不动**（失败即「无此结果」）。
XfStatus AskLayout(XfDofMap dofMap, int32_t* dofPerNode, int32_t* nodeNums,
                   int64_t* dofNums)
{
    if (dofPerNode == nullptr) {
        return XF_BAD_PARAM;
    }
    return XfDofMapInt_AskLayout(dofMap, dofPerNode, nodeNums, dofNums);
}

}  // namespace

extern "C" {

XfStatus XfDofMap_RemapAsk(XfDofMap dofMap, int32_t* dofPerNode, int32_t* nodeNums,
                           int64_t* dofNums)
{
    // ⚠ 本入口是**纯查询、不分配**（契约：可安全放进编排期的任何位置）。
    //   句柄非法 ⇒ 接缝返 `XF_BAD_PARAM` 且不写任何出参（失败即「无此结果」）。
    return AskLayout(dofMap, dofPerNode, nodeNums, dofNums);
}

XfStatus XfDofPerm_Remap(XfArena* arena, const XfDofPerm* perm, XfDofMap src, XfDofMap* out)
{
    if (arena == nullptr || perm == nullptr || out == nullptr) {
        return XF_BAD_PARAM;   // 参数非法：不写出参（`*out` 保持调用方原值）
    }
    if (perm->perm == nullptr || perm->permInv == nullptr) {
        return XF_BAD_PARAM;   // 表本身非法：不写出参
    }
    // ⚠ **双版本门**（照 `DofReorder.cpp` 的同款实现）：ABI 首字段 + 契约版本。
    if (perm->structSize != static_cast<int32_t>(sizeof(XfDofPerm))) {
        return XF_BAD_PARAM;   // 双版本门之一
    }
    if (perm->version != kDofPermVersion) {
        return XF_BAD_PARAM;   // 双版本门之二
    }
    // ⚠ **先查 `verified`**：未校验的表其内容整体不可信 ⇒ 给出更具体的诊断码
    //   （`XF_FIELD_PERM_VERIFY_FAILED`），而不是把「表没校验」说成「号越界」。
    if (perm->verified != 1) {
        return XF_FIELD_PERM_VERIFY_FAILED;
    }

    // ── 源映射的编号布局（句柄非法 ⇒ XF_BAD_PARAM，不写任何出参）───────────
    int32_t srcPerNode = 0;
    int32_t srcNodes = 0;
    int64_t srcDofNums = 0;
    XfStatus st = AskLayout(src, &srcPerNode, &srcNodes, &srcDofNums);
    if (st != XF_OK) {
        return st;
    }
    if (perm->dofNums != srcDofNums) {
        // ⚠ 契约明文：「`perm` 与 `src` 的自由度总数不符返回
        //   `XF_FIELD_PERM_NOT_BIJECTIVE`」—— 置换的号域大小与源不同 ⇒ 它在源号域
        //   上**不可能是双射** ⇒ 归「非双射」（裁定 C2 的边界判据同款：内容层面
        //   不可双射 ⇒ FIELD 码；**查询参数越界才是 BAD_PARAM**）。
        return XF_FIELD_PERM_NOT_BIJECTIVE;
    }

    // ── 造派生映射：**只换号、不换结构** ──────────────────────────────────
    //   目标号 → 源号 = `permInv`（新号 → 旧号）；dofNums / dofPerNode /
    //   nodeNums 全部沿用源映射 ⇒ 契约「输出的 dofNums、dofPerNode、nodeNums
    //   与 `src` 完全一致，只有『哪个节点占哪几个号』变了」。
    XfDofMap derived = XF_HANDLE_NULL;
    st = XfDofMapInt_CreateDerived(arena, src, perm->dofNums, srcPerNode,
                                    perm->permInv, &derived);
    if (st != XF_OK) {
        return st;             // XF_OOM：Arena 不足 / 槽位耗尽
    }
    *out = derived;            // 出参：仅在成功路径写（失败时保持原值）
    return XF_OK;
}

XfStatus XfDofSubset_Remap(XfArena* arena, const XfDofSubset* sub, XfDofMap src, XfDofMap* out)
{
    if (arena == nullptr || sub == nullptr || out == nullptr) {
        return XF_BAD_PARAM;   // 参数非法：不写出参
    }
    if (sub->forward == nullptr || sub->inverse == nullptr) {
        return XF_FIELD_SUBSET_INVALID;   // 子集定义非法（正 / 逆表缺失）
    }
    // ⚠ **双版本门**（照 `DofReorder.cpp` 的同款实现）。
    if (sub->structSize != static_cast<int32_t>(sizeof(XfDofSubset))) {
        return XF_BAD_PARAM;
    }
    if (sub->version != kDofSubsetVersion) {
        return XF_BAD_PARAM;
    }

    // ── 源映射的编号布局 ──────────────────────────────────────────────────
    int32_t srcPerNode = 0;
    int32_t srcNodes = 0;
    int64_t srcDofNums = 0;
    XfStatus st = AskLayout(src, &srcPerNode, &srcNodes, &srcDofNums);
    if (st != XF_OK) {
        return st;
    }
    if (sub->srcNums != srcDofNums) {
        // ⚠ 契约明文：「`sub->srcNums` 与 `src` 的总数不符返回
        //   `XF_FIELD_DOFMAP_STALE`」—— 不同源 ⇒ 场与矩阵已错位（不可继续算）。
        return XF_FIELD_DOFMAP_STALE;
    }

    // ── 子集合法性（越界 / 非单调 / 自指 / 重名）──────────────────────────
    st = CheckSubset(sub);
    if (st != XF_OK) {
        return st;
    }

    // ── 造派生映射：**减总数、连号一起重编** ──────────────────────────────
    //   目标号（局部号） → 源号 = `sub->inverse`；节点内宽度**沿用源映射**
    //   （契约：「`src` 源自由度映射（提供节点内宽度）」）。
    XfDofMap derived = XF_HANDLE_NULL;
    st = XfDofMapInt_CreateDerived(arena, src, sub->dofNums, srcPerNode,
                                    sub->inverse, &derived);
    if (st != XF_OK) {
        return st;             // XF_OOM：Arena 不足 / 槽位耗尽
    }
    *out = derived;            // 出参：仅在成功路径写（失败时保持原值）
    return XF_OK;
}

}  // extern "C"
