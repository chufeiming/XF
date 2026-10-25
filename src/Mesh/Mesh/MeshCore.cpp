/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/MeshCore.cpp
 *  模块:   mesh（L3） / mesh（网格核心 · 句柄表与网格本体）
 *  职责:   `Mesh/Mesh.h` 三个入口的真实实现：`XfMesh_Create` /
 *          `XfMesh_AskGen` / `XfMesh_Destroy`（查询族在 `MeshQuery.cpp`，
 *          自由度映射族在 `MeshDof.cpp`，拓扑校验族在 `MeshValidate.cpp`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **★ `XfMesh_Stats` 六项口径（裁定 224 ③）落在 `MeshQuery.cpp`** —— 即
 *      实现该入口的文件；本文件只承担创建 / 世代号 / 销毁三个入口。
 *
 *      **★ 连接表的处理（rev2 · 族参数与显式长度入签名后）**：rev1 的冻结签名
 *      **既无单元族参数、也无数组长度参数** ⇒ 族不可推断 ⇒ **连接表长度不可知**
 *      ⇒ 本批**既不读也不拷**它（读它 = 越界读 = UB）⇒ 索引越界 / 长度不符 /
 *      退化单元 / 非流形四项**不可判定**（那四条**契约缺口**已登记）。
 *      ⇒ rev2 起签名携带**单元块数组**（族 + 拓扑族 + 每单元节点数 + 块内单元数）
 *      与**显式连接表长度** ⇒ ⇒ 四项**可判定**（判据与实现见 `MeshValidate.cpp`）
 *      ⇒ ⇒ 连接表**长度已知** ⇒ 本批**私拷贝**它（与坐标同款纪律：调用方的数组
 *      可能在返回后即失效 ⇒ **借用 = 悬空指针**）。
 *
 *      **校验清单**：① 空指针（arena/coords/blocks/elems/mesh）→ `XF_BAD_PARAM`；
 *      ② `nodeNums < 1` / `blockNums < 1` / `elemsLen < 1` → `XF_BAD_PARAM`；
 *      ③ 坐标非有限（NaN/Inf）→ `XF_OVERFLOW`；④ **重合节点**（两节点坐标逐位
 *      相同）→ `XF_BAD_PARAM`（冻结头明写）；⑤ 节点数超索引上限 → `XF_OVERFLOW`；
 *      ⑥ **四项拓扑校验**（长度不符 / 索引越界 / 退化 / 非流形）→ 见
 *      `MeshValidate.cpp`。
 *
 *      **失败即「无此结果」**：除 `XF_OVERFLOW` 外一切失败**不写**出参；
 *      `XfMesh_Create` 失败时 **`*mesh` 保持调用方原值**（不置空）。
 *
 *      **确定性**：包围盒是**归约** ⇒ 按**节点号升序串行**扫描（禁并行归约
 *      树、禁哈希序）⇒ 同一输入多次调用**逐位相同**；重合节点检测用**字典
 *      序排序 + 相邻比较**（无哈希）⇒ 判定结果稳定。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（公共契约）、core/handle（句柄位操作）、core/mem（Arena 分配）
 *  导出:   XfMesh_Create、XfMesh_AskGen、XfMesh_Destroy
 *  不变量: 拓扑 immutable（坐标与计数创建后只读）；失败时**不写出参**；
 *          坐标 / 连接表 / 单元块描述**均为调用方 Arena 上的私拷贝**
 *  线程:   句柄表 ctx-confined（写路径仅 Create / Destroy）；读路径可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（S2-MESH-CORE-IMPL 拆批 · 裁定 224：网格核心五
 *                      个入口由桩转真实实现；`Stats` 六项口径按裁定 ③ 实现）
 *      2026-10-25  rev2  **族参数 + 显式连接表长度入签名**（队列项
 *                      `ELEM-BEAM-CONTRACT-BATCH` · 裁定 254 ③④⑤）：签名
 *                      **6 参 → 8 参**（**新增形参 3**：块数 / 块数组 / 显式连接表
 *                      长度；**移除**原 `elemNums`）⇒ 网格**不再是单族模型**；
 *                      四项拓扑校验**兑现**（`MeshValidate.cpp`）；连接表与单元块
 *                      描述改为 **Arena 私拷贝**（长度已知 ⇒ 不再借用）。
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Handle.h"
// 层内接缝的唯一事实源（私有头 · 不进公共面）
#include "MeshInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

/// 网格槽位表（**函数内 static** ⇒ 初始化线程安全，且不触发 lint L013；
/// 范式照 `src/Linalg/Sparse/Csr.cpp` 的 `XfMat` 句柄表）
XfMeshSlotTable& MeshSlots()
{
    static XfMeshSlotTable table;
    return table;
}

/// 坐标是否全部有限（NaN / Inf ⇒ 数值溢出）
bool AllFinite(const double* coords, int64_t count)
{
    for (int64_t i = 0; i < count; ++i) {
        if (!std::isfinite(coords[i])) {
            return false;
        }
    }
    return true;
}

/// 坐标字典序比较器（x → y → z）：**无哈希** ⇒ 比较结果只取决于坐标本身
struct CoordLess {
    const double* coords;
    bool operator()(uint32_t a, uint32_t b) const
    {
        const int64_t ia = kCoordPerNode * static_cast<int64_t>(a);
        const int64_t ib = kCoordPerNode * static_cast<int64_t>(b);
        if (coords[ia] != coords[ib]) {
            return coords[ia] < coords[ib];
        }
        if (coords[ia + 1] != coords[ib + 1]) {
            return coords[ia + 1] < coords[ib + 1];
        }
        return coords[ia + 2] < coords[ib + 2];
    }
};

/// 重合节点检测：两节点坐标**逐位相同** ⇒ 判为重合 ⇒ `XF_BAD_PARAM`
/// ⚠ 临时索引走 `XfMem`（用后即释放）⇒ 网格**常驻**数据仍只在 Arena 上。
XfStatus CheckCoincidentNodes(const double* coords, int64_t nodeNums)
{
    void* raw = nullptr;
    XfStatus st = XfMem_Alloc(static_cast<size_t>(nodeNums) * sizeof(uint32_t), &raw);
    if (st != XF_OK) {
        return st;   // XF_OOM：临时索引都拿不到 ⇒ 直接失败，不写出参
    }
    uint32_t* idx = static_cast<uint32_t*>(raw);
    for (int64_t i = 0; i < nodeNums; ++i) {
        idx[i] = static_cast<uint32_t>(i);
    }
    std::sort(idx, idx + nodeNums, CoordLess{coords});
    st = XF_OK;
    for (int64_t i = 1; i < nodeNums; ++i) {
        const int64_t ia = kCoordPerNode * static_cast<int64_t>(idx[i - 1]);
        const int64_t ib = kCoordPerNode * static_cast<int64_t>(idx[i]);
        if (coords[ia] == coords[ib] && coords[ia + 1] == coords[ib + 1]
            && coords[ia + 2] == coords[ib + 2]) {
            st = XF_BAD_PARAM;   // 重合节点：冻结头明写该形态属参数非法
            break;
        }
    }
    XfMem_Free(raw);
    return st;
}

/// 分配一个空闲网格槽位；槽位耗尽返回 0（调用方转 `XF_OOM`）
uint32_t AcquireMeshSlot()
{
    for (uint32_t i = 0u; i < kSlotCap; ++i) {
        if (MeshSlots().slot[i].live == 0u) {
            return i + 1u;   // 槽位 0 是保留槽 ⇒ 真实槽位从 1 起
        }
    }
    return 0u;
}

}  // namespace

extern "C" {

// ── 层内接缝（唯一解析点 · 定义与声明同源于 MeshInternal.h）─────────────────
XfMeshImpl* XfMeshInt_Resolve(XfMesh h)
{
    if (XF_HANDLE_VALID(h) != XF_OK || XF_HANDLE_DOMAIN(h) != kMeshDomain) {
        return nullptr;   // 域号不符 ⇒ 不是网格句柄（DOF 映射句柄误入）
    }
    const uint64_t slot = XF_HANDLE_SLOT(h);
    if (slot == 0u || slot > static_cast<uint64_t>(kSlotCap)) {
        return nullptr;   // ⚠ 先判越界：否则下面按槽位下标读会越界
    }
    XfMeshImpl* m = &MeshSlots().slot[slot - 1u];
    if (m->live == 0u || XF_HANDLE_GEN(h) != m->slotGen) {
        return nullptr;   // 世代号不符 = 悬空句柄
    }
    return m;
}

// ── 公共入口（Mesh.h）───────────────────────────────────────────────────────

XfStatus XfMesh_Create(XfArena* arena, int64_t nodeNums, const double* coords,
                       int64_t blockNums, const XfElemBlock* blocks,
                       int64_t elemsLen, const int32_t* elems, XfMesh* mesh)
{
    if (arena == nullptr || coords == nullptr || blocks == nullptr
        || elems == nullptr || mesh == nullptr) {
        return XF_BAD_PARAM;
    }
    if (nodeNums < 1 || blockNums < 1 || elemsLen < 1) {
        return XF_BAD_PARAM;   // 冻结头：nodeNums ≥ 1 / blockNums ≥ 1 / elemsLen ≥ 1
    }
    if (nodeNums > static_cast<int64_t>(UINT32_MAX)) {
        return XF_OVERFLOW;   // 临时索引用 uint32 ⇒ 节点数上限
    }
    const int64_t coordNums = nodeNums * kCoordPerNode;
    if (!AllFinite(coords, coordNums)) {
        return XF_OVERFLOW;   // 非有限坐标：数值溢出（唯一的可写出参码，但本入口仍不出参）
    }
    const XfStatus dup = CheckCoincidentNodes(coords, nodeNums);
    if (dup != XF_OK) {
        return dup;           // XF_BAD_PARAM（重合节点）/ XF_OOM
    }
    // ★ 四项拓扑校验（长度不符 / 索引越界 / 退化 / 非流形）——判据见 MeshValidate.cpp
    const XfStatus valid = XfMeshInt_ValidateBlocks(nodeNums, coords, blockNums,
                                                     blocks, elemsLen, elems);
    if (valid != XF_OK) {
        return valid;   // 失败即「无此结果」：*mesh 保持调用方原值
    }
    int64_t totalElems = 0;
    for (int64_t b = 0; b < blockNums; ++b) {
        totalElems += blocks[b].elemNums;
    }
    // 坐标私拷贝到调用方 Arena（SoA 连续 · 行主序 x0,y0,z0,…）
    // ⚠ 私拷贝而非借用：调用方的数组可能在返回后即失效（照 `Csr.cpp` 的纪律）。
    void* raw = nullptr;
    XfStatus st = XfArena_Calloc(arena,
                                  static_cast<size_t>(coordNums) * sizeof(double), &raw);
    if (st != XF_OK) {
        return st;            // XF_OOM 等；*mesh 保持调用方原值
    }
    double* dst = static_cast<double*>(raw);
    std::memcpy(dst, coords, static_cast<size_t>(coordNums) * sizeof(double));
    // 连接表私拷贝（长度已知 ⇒ 不再借用 ⇒ 不留悬空指针）
    void* rawElems = nullptr;
    st = XfArena_Calloc(arena, static_cast<size_t>(elemsLen) * sizeof(int32_t), &rawElems);
    if (st != XF_OK) {
        return st;            // XF_OOM 等；*mesh 保持调用方原值
    }
    int32_t* dstElems = static_cast<int32_t*>(rawElems);
    std::memcpy(dstElems, elems, static_cast<size_t>(elemsLen) * sizeof(int32_t));
    // 单元块描述私拷贝（网格的多族拓扑事实）
    void* rawBlocks = nullptr;
    st = XfArena_Calloc(arena, static_cast<size_t>(blockNums) * sizeof(XfElemBlock),
                        &rawBlocks);
    if (st != XF_OK) {
        return st;            // XF_OOM 等；*mesh 保持调用方原值
    }
    XfElemBlock* dstBlocks = static_cast<XfElemBlock*>(rawBlocks);
    std::memcpy(dstBlocks, blocks, static_cast<size_t>(blockNums) * sizeof(XfElemBlock));
    const uint32_t slot = AcquireMeshSlot();
    if (slot == 0u) {
        return XF_OOM;        // 槽位耗尽（已分配项随 Arena 整体释放）
    }
    XfMeshImpl& mi = MeshSlots().slot[slot - 1u];
    const uint32_t gen = (mi.live == 0u) ? 1u : ((mi.slotGen + 1u) & 0xFFu);
    mi.arena = arena;
    mi.coords = dst;
    mi.elems = dstElems;      // **私拷贝**（长度已知 ⇒ 可拷 ⇒ 不悬空）
    mi.nodeNums = nodeNums;
    mi.elemNums = totalElems;
    mi.nodeNumsPerElem = (blockNums == 1) ? blocks[0].nodeNums : 0;
    mi.blocks = dstBlocks;    // **私拷贝**（多族拓扑事实）
    mi.blockNums = blockNums;
    mi.elemsLen = elemsLen;
    mi.topoGen = 1u;          // 拓扑世代号：初建为 1（冻结头 `@param[out] gen`）
    mi.slotGen = gen;
    mi.live = 1u;
    *mesh = XF_MAKE_HANDLE(kMeshDomain, static_cast<uint64_t>(slot), gen);
    return XF_OK;
}

XfStatus XfMesh_AskGen(XfMesh mesh, uint32_t* gen)
{
    if (gen == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;   // 句柄非法（冻结头：句柄非法 ⇒ XF_BAD_PARAM）
    }
    *gen = m->topoGen;
    return XF_OK;
}

void XfMesh_Destroy(XfMesh mesh)
{
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return;   // 空句柄 / 重复销毁 ⇒ 无操作（`void` 入口无失败码）
    }
    // 使本网格派生的 DOF 映射失效（它们是本网格节点数的派生视图）
    XfMeshInt_InvalidateDofMaps(static_cast<uint32_t>(XF_HANDLE_SLOT(mesh)), m->slotGen);
    m->live = 0u;
    m->coords = nullptr;
    m->elems = nullptr;
    m->blocks = nullptr;
    m->arena = nullptr;
    // 坐标 / 连接表 / 单元块描述都在调用方 Arena 上 ⇒ 随 Arena 整体释放，
    // 本层不逐块释放（Arena 只支持整体释放，见 `Core/Mem.h` 文件头）。
}

}  // extern "C"
