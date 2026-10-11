/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Topology/Stub.cpp
 *  模块:   mesh（L3 网格） / topology（桩实现）
 *  职责:   骨架期桩实现：实现  Topology.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Topology.h 的全部 10
 *      个入口**：公共头与实现是**一份**契约，桩按头聚合，可让「头删了声明」这类漂移在 `--check`
 *      里当场暴露，而不是散落在几十个手写文件里等人对账。
 *
 *      **为什么是桩而不是「暂时返回 0」**：返回 XF_OK
 *      并写出参（哪怕是全零）会让并行开发期出现「编译过、测试过、结果错」的假绿灯——而这类假绿灯往往在几十个批次之后才暴露，代价是整条时间线。故失败语义唯一：**恒返回
 *      XF_NOT_IMPLEMENTED，一个出参都不写**。
 *
 *      **不写出参的理由**（两段式查询契约）：失败即「无此结果」，写 0
 *      与「结果为空」不可区分，调用方无从分辨。
 *
 *------------------------------------------------------------------------------
 *  依赖:   mesh/topology、core/diag（include/XF/Mesh/Topology.h）
 *  导出:   XfMesh_ElemNodes、XfMesh_ElemType、XfMesh_ElemFaces、XfMesh_FaceNodes、
 *          XfMesh_ElemEdges、XfMesh_EdgeNodes、XfMesh_AskEdgeAdjacency、XfMesh_DomainNums、
 *          XfMesh_DomainElems、XfMesh_DofRange
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 10 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Mesh/Topology.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfMesh_ElemNodes(XfMesh mesh, int64_t elemId, XfArena* arena, const int32_t** out, int32_t* nodeNums)
{
    (void)mesh; (void)elemId; (void)arena; (void)out; (void)nodeNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_ElemType(XfMesh mesh, int64_t elemId, XfElemType* type)
{
    (void)mesh; (void)elemId; (void)type;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_ElemFaces(XfMesh mesh, int64_t elemId, const int64_t** faces, int32_t* faceNums)
{
    (void)mesh; (void)elemId; (void)faces; (void)faceNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_FaceNodes(XfMesh mesh, int64_t faceId, const int32_t** nodes, int32_t* nodeNums)
{
    (void)mesh; (void)faceId; (void)nodes; (void)nodeNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_ElemEdges(XfMesh mesh, int64_t elemId, const int64_t** edges, int32_t* edgeNums)
{
    (void)mesh; (void)elemId; (void)edges; (void)edgeNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_EdgeNodes(XfMesh mesh, int64_t edgeId, const int32_t** nodes, int32_t* nodeNums)
{
    (void)mesh; (void)edgeId; (void)nodes; (void)nodeNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskEdgeAdjacency(XfMesh mesh, const int64_t** rowPtr, const int64_t** edgeElem,
                                 int64_t* edgeElemNums)
{
    (void)mesh; (void)rowPtr; (void)edgeElem; (void)edgeElemNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_DomainNums(XfMesh mesh, int32_t* domainNums)
{
    (void)mesh; (void)domainNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_DomainElems(XfMesh mesh, int32_t domainId, const int64_t** elems, int64_t* elemNums)
{
    (void)mesh; (void)domainId; (void)elems; (void)elemNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_DofRange(XfMesh mesh, XfDofMap dofMap, int32_t domainId, int64_t* begin, int64_t* count)
{
    (void)mesh; (void)dofMap; (void)domainId; (void)begin; (void)count;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
