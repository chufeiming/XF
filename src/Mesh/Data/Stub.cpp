/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Data/Stub.cpp
 *  模块:   mesh（L3） / data（网格数据模型 · 桩实现）
 *  职责:   接口先行批次的桩实现；恒返回 XF_NOT_IMPLEMENTED
 *          （`txt/XF/05_网格与离散化设计.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **骨架期纪律：绝不返回伪成功**。若未实现的入口返回 XF_OK 并写出参
#      （哪怕是全零），并行开发期就会出现"编译过、测试过、结果错"的假绿灯——
#      而这类假绿灯往往在几十个批次之后才暴露，代价是整条时间线。
 *      故本文件所有入口**只返回 XF_NOT_IMPLEMENTED 且不写出参**。
 *
 *      **单元族静态描述表是例外，它现在就是真的**：`XfElem_AskInfo` 查询的是
 *      编译期常量表，不依赖任何运行时设施，实现它零风险且立刻产生价值
 *      （单元库、IO、后处理都要读这张表）。这也是"接口先行"能安全冻结
 *      `Mesh.h` 的前提之一——表一旦被下游依赖，就成了 ABI 的一部分。
 *
 *      **不写出参的理由**（继承 XK 的两段式查询失败契约）：失败即"无此结果"，
 *      写 0 与"结果为空"不可区分，调用方无从分辨。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、mesh/data
 *  导出:   本文件实现的全部 Mesh 入口（见下方 §6）
 *  不变量: 除 XfElem_AskInfo 外，本文件所有入口恒返回 XF_NOT_IMPLEMENTED
 *          且**不写任何出参**
 *  线程:   immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B2 对应桩实现）
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Diag.h"

namespace {

/// 单元族静态表。索引与 XfElemType 一一对应，**发布后即 ABI**
const XfElemInfo kElemInfo[] = {
    /* XF_ELEM_POINT    */ {XF_ELEM_POINT, 1, 0, 0, 0, 0, 1, 1, "POINT"},
    /* XF_ELEM_LINE     */ {XF_ELEM_LINE, 2, 1, 0, 0, 0, 1, 2, "LINE"},
    /* XF_ELEM_TRI2     */ {XF_ELEM_TRI2, 3, 2, 0, 0, 0, 1, 1, "TRI2"},
    /* XF_ELEM_TRI3     */ {XF_ELEM_TRI3, 3, 2, 0, 0, 0, 1, 1, "TRI3"},
    /* XF_ELEM_QUAD4    */ {XF_ELEM_QUAD4, 4, 2, 0, 0, 0, 1, 4, "QUAD4"},
    /* XF_ELEM_QUAD8    */ {XF_ELEM_QUAD8, 8, 2, 0, 0, 0, 2, 4, "QUAD8"},
    /* XF_ELEM_TET4     */ {XF_ELEM_TET4, 4, 3, 1, 0, 0, 1, 1, "TET4"},
    /* XF_ELEM_TET10    */ {XF_ELEM_TET10, 10, 3, 1, 0, 0, 2, 4, "TET10"},
    /* XF_ELEM_HEX8     */ {XF_ELEM_HEX8, 8, 3, 1, 0, 0, 1, 8, "HEX8"},
    /* XF_ELEM_HEX20    */ {XF_ELEM_HEX20, 20, 3, 1, 0, 0, 2, 8, "HEX20"},
    /* XF_ELEM_PENTA6   */ {XF_ELEM_PENTA6, 6, 3, 1, 0, 0, 1, 5, "PENTA6"},
    /* XF_ELEM_PENTA15  */ {XF_ELEM_PENTA15, 15, 3, 1, 0, 0, 2, 5, "PENTA15"},
    /* XF_ELEM_PYRAM5   */ {XF_ELEM_PYRAM5, 5, 3, 1, 0, 0, 1, 5, "PYRAM5"},
    /* XF_ELEM_WEDGE6   */ {XF_ELEM_WEDGE6, 6, 3, 1, 0, 0, 1, 6, "WEDGE6"},
    /* XF_ELEM_WEDGE15  */ {XF_ELEM_WEDGE15, 15, 3, 1, 0, 0, 2, 6, "WEDGE15"},
    /* XF_ELEM_SHELL3   */ {XF_ELEM_SHELL3, 3, 2, 0, 0, 1, 1, 1, "SHELL3"},
    /* XF_ELEM_SHELL4   */ {XF_ELEM_SHELL4, 4, 2, 0, 0, 1, 1, 4, "SHELL4"},
    /* XF_ELEM_SHELL6   */ {XF_ELEM_SHELL6, 6, 2, 0, 0, 1, 2, 4, "SHELL6"},
    /* XF_ELEM_SHELL8   */ {XF_ELEM_SHELL8, 8, 2, 0, 0, 1, 2, 4, "SHELL8"},
    /* XF_ELEM_VOICE8   */ {XF_ELEM_VOICE8, 8, 3, 1, 0, 0, 1, 8, "VOICE8"},
    /* XF_ELEM_LAYER4   */ {XF_ELEM_LAYER4, 4, 2, 0, 1, 1, 1, 4, "LAYER4"},
    /* XF_ELEM_PENTA6L  */ {XF_ELEM_PENTA6L, 6, 3, 1, 1, 0, 1, 6, "PENTA6L"},
    /* XF_ELEM_HEX8L    */ {XF_ELEM_HEX8L, 8, 3, 1, 1, 0, 1, 8, "HEX8L"}
};

constexpr int32_t kElemInfoCount =
    static_cast<int32_t>(sizeof(kElemInfo) / sizeof(kElemInfo[0]));

}  // namespace

extern "C" {

XfStatus XfElem_AskInfo(XfElemType type, XfElemInfo* info)
{
    if (info == nullptr) {
        return XF_BAD_PARAM;
    }
    const int32_t idx = static_cast<int32_t>(type);
    if (idx < 0 || idx >= kElemInfoCount) {
        return XF_BAD_PARAM;
    }
    *info = kElemInfo[idx];
    return XF_OK;
}

// ── 以下为接口先行批次的桩实现（`txt/XF/22 篇` B2 批次台账）─────────────

XfStatus XfMesh_Create(XfArena* arena, int64_t nodeNums, const double* coords,
                       int64_t elemNums, const int32_t* elems, XfMesh* mesh)
{
    (void)arena; (void)nodeNums; (void)coords;
    (void)elemNums; (void)elems; (void)mesh;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_Stats(XfMesh mesh, XfMeshStat* stat)
{
    (void)mesh; (void)stat;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_Bounds(XfMesh mesh, double min[3], double max[3])
{
    (void)mesh; (void)min; (void)max;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_DofMap(XfMesh mesh, int32_t fieldSet, XfDofMap* dofMap)
{
    (void)mesh; (void)fieldSet; (void)dofMap;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofMap_Count(XfDofMap dofMap, int64_t* n)
{
    (void)dofMap; (void)n;
    return XF_NOT_IMPLEMENTED;
}

void XfMesh_Destroy(XfMesh mesh)
{
    (void)mesh;   // 桩期无对象可释放，空操作是安全的
}

XfStatus XfMesh_AskFaceAdjacency(XfMesh mesh, const int64_t** rowPtr,
                                 const int64_t** faceElem, int64_t* faceElemNums)
{
    (void)mesh; (void)rowPtr; (void)faceElem; (void)faceElemNums;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
