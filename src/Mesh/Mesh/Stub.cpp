/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/Stub.cpp
 *  模块:   mesh（L3 网格） / mesh（桩实现）
 *  职责:   骨架期桩实现：实现  Mesh.h  的  8  个待桩入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Mesh.h 的 8 个待桩入口**（该头共 9 个入口：1 个已有真实实现、本文件覆盖 8
 *      个待桩入口）：公共头与实现是**一份**契约，桩按头聚合，可让「头删了声明」这类漂移在
 *      `--check` 里当场暴露，而不是散落在几十个手写文件里等人对账。
 *
 *      **为什么是桩而不是「暂时返回 0」**：返回 XF_OK
 *      并写出参（哪怕是全零）会让并行开发期出现「编译过、测试过、结果错」的假绿灯——而这类假绿灯往往在几十个批次之后才暴露，代价是整条时间线。故失败语义唯一：**恒返回
 *      XF_NOT_IMPLEMENTED，一个出参都不写**。
 *
 *      **不写出参的理由**（两段式查询契约）：失败即「无此结果」，写 0
 *      与「结果为空」不可区分，调用方无从分辨。
 *
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、core/diag（include/XF/Mesh/Mesh.h）
 *  导出:   XfMesh_Create、XfMesh_AskGen、XfMesh_Stats、XfMesh_Bounds、XfMesh_DofMap、
 *          XfDofMap_Count、XfMesh_Destroy、XfMesh_AskFaceAdjacency
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 8 个待桩入口 / 该头共 9 个）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfMesh_Create(XfArena* arena, int64_t nodeNums, const double* coords, int64_t elemNums,
                       const int32_t* elems, XfMesh* mesh)
{
    (void)arena; (void)nodeNums; (void)coords; (void)elemNums; (void)elems; (void)mesh;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskGen(XfMesh mesh, uint32_t* gen)
{
    (void)mesh; (void)gen;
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
    (void)mesh;
    // void 入口：桩期无对象可释放，空操作
}

XfStatus XfMesh_AskFaceAdjacency(XfMesh mesh, const int64_t** rowPtr, const int64_t** faceElem,
                                 int64_t* faceElemNums)
{
    (void)mesh; (void)rowPtr; (void)faceElem; (void)faceElemNums;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
