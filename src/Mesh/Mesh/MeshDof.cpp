/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/MeshDof.cpp
 *  模块:   mesh（L3） / mesh（自由度映射 · 场族编号规则）
 *  职责:   `Mesh/Mesh.h` 两个入口的真实实现：`XfMesh_DofMap` /
 *          `XfDofMap_Count`（网格本体在 `MeshCore.cpp`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **★ `fieldSet` 的临时约定（裁定 224 ④ · 集中在一处）**：常量块在
 *      `MeshInternal.h`（`kFieldSetStructural` = 1 · 结构 3/节点 /
kFieldSetThermal` = 2 · 温度 1/节点 · `kFieldSetStructuralRotation` = 3 ·
 *        结构位移+转角 6/节点）⇒ **全层只此一处**
 *      （`XfFieldSet`，22 篇 A-104 未闭合）冻结后**只改那一处**。
 *      ⇒ **其它任何 fieldSet 一律 `XF_NOT_IMPLEMENTED`**（MILD · 可换场族
 *      重试 —— 公共头 `@return` 明写该行为）⇒ **不静默退回**结构场。
 *
 *      **自由度总数** = 每节点分量数 × 节点数：结构 3×nodeNums（与
 *      `XfMesh_Stats.dofNums` 同口径 · 结构场）、温度 1×nodeNums。
 *      ⇒ 与 `05 篇 §5.3` 的「`XfDofMap_Count` 应 == Σ 各场分量之和」一致。
 *
 *      **一个网格可建多个映射**（结构 3/节点 + 温度 1/节点 两条独立映射，
 *      耦合在 L7 用 block Jacobian 连接）⇒ 映射**按 (网格, 场族)** 分槽。
 *      ⚠ 冻结头**无 `XfDofMap_Destroy`** ⇒ 本层**不提供**销毁入口 ⇒ 槽位
 *      只在「网格被销毁」时释放（`XfMeshInt_InvalidateDofMaps`）⇒ 同一
 *      (网格, 场族) 重复调用**复用**同一映射（映射不可变 ⇒ 等价）。
 *
 *      **失败即「无此结果」**：失败**不写**出参（`*dofMap` 保持调用方原值）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（公共契约）、core/handle（句柄位操作）
 *  导出:   XfMesh_DofMap、XfDofMap_Count
 *          （层内接缝：`XfDofMapInt_Resolve`、`XfDofMapInt_AskLayout`、
 *          `XfDofMapInt_CreateDerived`、`XfMeshInt_InvalidateDofMaps`）
 *  不变量: `fieldSet` 常量**只在** `MeshInternal.h` 定义一次；映射不可变；
 *          失败时**不写出参**
 *  线程:   句柄表 ctx-confined（写路径仅 DofMap）；读路径可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（S2-MESH-CORE-IMPL 拆批 · 裁定 224：自由度映射
 *                      两个入口由桩转真实实现；场族临时约定取自 MeshInternal.h）
 *      2026-10-24  rev2  **新增两个层内接缝**（队列项 `S2-FIELD-DOFREORDER-A`
 *                      批次 2/2）：`XfDofMapInt_AskLayout`（读编号布局）与
 *                      `XfDofMapInt_CreateDerived`（造派生映射）⇒ 供 L4 的
 *                      `XfDofMap_RemapAsk` / `XfDofPerm_Remap` /
 *                      `XfDofSubset_Remap` 使用（**公共面零变化** ⇒ ABI 中性）
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Handle.h"
// 层内接缝的唯一事实源（私有头 · 不进公共面）
#include "MeshInternal.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

/// DOF 映射槽位表（**函数内 static** ⇒ 初始化线程安全，且不触发 lint L013）
XfDofSlotTable& DofSlots()
{
    static XfDofSlotTable table;
    return table;
}

/// 场族 → 每节点自由度个数；**不支持的场族返回 0**（调用方转 `XF_NOT_IMPLEMENTED`）
/// ⚠ 判据只认 `MeshInternal.h` 的常量块 ⇒ 枚举冻结后只改那一处。
int32_t DofPerNode(int32_t fieldSet)
{
    if (fieldSet == kFieldSetStructural) {
        return kDofPerNodeStructural;
    }
    if (fieldSet == kFieldSetStructuralRotation) {
        return kDofPerNodeStructuralRotation;   // 结构位移+转角：6 DOF/节点
    }
    if (fieldSet == kFieldSetThermal) {
        return kDofPerNodeThermal;
    }
    return 0;
}

}  // namespace

extern "C" {

// ── 层内接缝（唯一解析点 · 定义与声明同源于 MeshInternal.h）─────────────────
XfDofMapImpl* XfDofMapInt_Resolve(XfDofMap h)
{
    if (XF_HANDLE_VALID(h) != XF_OK || XF_HANDLE_DOMAIN(h) != kDofMapDomain) {
        return nullptr;   // 域号不符 ⇒ 不是 DOF 映射句柄（网格句柄误入）
    }
    const uint64_t slot = XF_HANDLE_SLOT(h);
    if (slot == 0u || slot > static_cast<uint64_t>(kSlotCap)) {
        return nullptr;   // ⚠ 先判越界：否则下面按槽位下标读会越界
    }
    XfDofMapImpl* d = &DofSlots().slot[slot - 1u];
    if (d->live == 0u || XF_HANDLE_GEN(h) != d->slotGen) {
        return nullptr;   // 世代号不符 = 悬空句柄
    }
    return d;
}

void XfMeshInt_InvalidateDofMaps(uint32_t meshSlot, uint32_t meshSlotGen)
{
    for (uint32_t i = 0u; i < kSlotCap; ++i) {
        XfDofMapImpl& d = DofSlots().slot[i];
        if (d.live != 0u && d.meshSlot == meshSlot && d.meshSlotGen == meshSlotGen) {
            d.live = 0u;   // 网格已销毁 ⇒ 其派生映射随之失效
        }
    }
}

// ── 公共入口（Mesh.h）───────────────────────────────────────────────────────

XfStatus XfMesh_DofMap(XfMesh mesh, int32_t fieldSet, XfDofMap* dofMap)
{
    if (dofMap == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;   // 句柄非法（冻结头：mesh/dofMap 为 NULL ⇒ XF_BAD_PARAM）
    }
    const int32_t perNode = DofPerNode(fieldSet);
    if (perNode == 0) {
        return XF_NOT_IMPLEMENTED;   // 场族未支持（MILD · 可换场族重试）
    }
    const uint32_t meshSlot = static_cast<uint32_t>(XF_HANDLE_SLOT(mesh));
    const int64_t dofNums = m->nodeNums * perNode;
    // 复用：同一 (网格, 场族) ⇒ 同一映射（映射不可变 ⇒ 等价）
    // ⚠ **派生映射（`permInv != nullptr`）必须被排除**：它的编号已被重排 /
    //   取子集 ⇒ 拿它当「自然序映射」交给调用方 ⇒ 场与矩阵**静默错位**
    //   （无任何运行期信号）。
    for (uint32_t i = 0u; i < kSlotCap; ++i) {
        XfDofMapImpl& d = DofSlots().slot[i];
        if (d.live != 0u && d.meshSlot == meshSlot && d.meshSlotGen == m->slotGen
            && d.fieldSet == fieldSet && d.permInv == nullptr) {
            *dofMap = XF_MAKE_HANDLE(kDofMapDomain, static_cast<uint64_t>(i + 1u),
                                     d.slotGen);
            return XF_OK;
        }
    }
    // 新槽：线性扫描第一个空位（**不用哈希** —— 哈希序会进入句柄取值）
    uint32_t slot = 0u;
    for (uint32_t i = 0u; i < kSlotCap; ++i) {
        if (DofSlots().slot[i].live == 0u) {
            slot = i + 1u;
            break;
        }
    }
    if (slot == 0u) {
        return XF_OOM;   // 槽位耗尽（明确的失败码，不是未定义行为）
    }
    XfDofMapImpl& d = DofSlots().slot[slot - 1u];
    const uint32_t gen = (d.live == 0u) ? 1u : ((d.slotGen + 1u) & 0xFFu);
    d.dofNums = dofNums;
    d.nodeNums = m->nodeNums;
    d.meshSlot = meshSlot;
    d.meshSlotGen = m->slotGen;
    d.fieldSet = fieldSet;
    d.dofPerNode = perNode;          // 节点内宽度（**显式存**，不反推）
    d.permInv = nullptr;            // 自然序映射：无重排
    d.slotGen = gen;
    d.live = 1u;
    *dofMap = XF_MAKE_HANDLE(kDofMapDomain, static_cast<uint64_t>(slot), gen);
    return XF_OK;
}

// ── 层内接缝（L4 → L3）──────────────────────────────────────────────────

XfStatus XfDofMapInt_AskLayout(XfDofMap dofMap, int32_t* dofPerNode,
                                int32_t* nodeNums, int64_t* dofNums)
{
    if (dofPerNode == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(dofMap);
    if (d == nullptr) {
        return XF_BAD_PARAM;   // 句柄非法（域号不符 / 槽位越界 / 世代号不符）
    }
    // ⚠ **两趟**：先全部判完，再写 ⇒ 失败时一个出参都不动（失败即「无此结果」）
    const int32_t per = d->dofPerNode;
    const int32_t nodes = static_cast<int32_t>(d->nodeNums);
    const int64_t total = d->dofNums;
    *dofPerNode = per;
    if (nodeNums != nullptr) {
        *nodeNums = nodes;
    }
    if (dofNums != nullptr) {
        *dofNums = total;
    }
    return XF_OK;
}

XfStatus XfDofMapInt_CreateDerived(XfArena* arena, XfDofMap src, int64_t dofNums,
                                    int32_t dofPerNode, const int64_t* permInv,
                                    XfDofMap* out)
{
    if (arena == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* s = XfDofMapInt_Resolve(src);
    if (s == nullptr) {
        return XF_BAD_PARAM;   // 源句柄非法
    }
    if (dofNums < 0) {
        return XF_BAD_PARAM;   // 自由度总数非法
    }
    // ⚠ 规模溢出防护：`dofNums * 8` 若回绕 ⇒ 分配出小缓冲 ⇒ 后面越界写。
    if (static_cast<uint64_t>(dofNums) > (SIZE_MAX / sizeof(int64_t))) {
        return XF_OOM;
    }
    const size_t cnt = static_cast<size_t>(dofNums);

    // ── 1. `permInv` 的副本落在**调用方的 Arena** 上（源表不归本层所有）──
    int64_t* copy = nullptr;
    if (permInv != nullptr) {
        void* p = nullptr;
        const XfStatus st = XfArena_Alloc(arena, cnt * sizeof(int64_t), &p);
        if (st != XF_OK) {
            return st;         // XF_OOM：Arena 容量不足
        }
        copy = static_cast<int64_t*>(p);
        std::memcpy(copy, permInv, cnt * sizeof(int64_t));
    }

    // ── 2. 新槽（**线性扫描第一个空位** ⇒ 无哈希序依赖）─────────────────
    uint32_t slot = 0u;
    for (uint32_t i = 0u; i < kSlotCap; ++i) {
        if (DofSlots().slot[i].live == 0u) {
            slot = i + 1u;
            break;
        }
    }
    if (slot == 0u) {
        return XF_OOM;   // 槽位耗尽（明确的失败码，不是未定义行为）
    }

    // ── 3. 落表（网格归属沿用源映射 ⇒ 网格销毁时随之失效）──────────────
    XfDofMapImpl& d = DofSlots().slot[slot - 1u];
    const uint32_t gen = (d.live == 0u) ? 1u : ((d.slotGen + 1u) & 0xFFu);
    d.dofNums = dofNums;
    d.nodeNums = s->nodeNums;
    d.meshSlot = s->meshSlot;
    d.meshSlotGen = s->meshSlotGen;
    d.fieldSet = s->fieldSet;
    d.dofPerNode = dofPerNode;
    d.permInv = copy;
    d.slotGen = gen;
    d.live = 1u;
    *out = XF_MAKE_HANDLE(kDofMapDomain, static_cast<uint64_t>(slot), gen);
    return XF_OK;
}

XfStatus XfDofMap_Count(XfDofMap dofMap, int64_t* n)
{
    if (n == nullptr) {
        return XF_BAD_PARAM;
    }
    XfDofMapImpl* d = XfDofMapInt_Resolve(dofMap);
    if (d == nullptr) {
        return XF_BAD_PARAM;   // 句柄非法（冻结头：dofMap 为 NULL 句柄 ⇒ XF_BAD_PARAM）
    }
    *n = d->dofNums;
    return XF_OK;
}

}  // extern "C"
