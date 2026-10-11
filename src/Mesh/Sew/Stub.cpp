/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Sew/Stub.cpp
 *  模块:   mesh（L3 网格） / sew（桩实现）
 *  职责:   骨架期桩实现：实现  Sew.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Sew.h 的全部 7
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
 *  依赖:   mesh/sew、core/diag（include/XF/Mesh/Sew.h）
 *  导出:   XfSew_Defaults、XfMesh_Sew、XfMesh_AskSewReport、XfMesh_AskBoundaryFaces、
 *          XfMesh_AskFreeEdges、XfMesh_AskFaceOrientation、XfMesh_AskBrokenFaces
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 7 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Mesh/Sew.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfSew_Defaults(XfSewOpts* opts)
{
    (void)opts;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_Sew(XfMesh mesh, const XfSewOpts* opts, XfSewReport* report)
{
    (void)mesh; (void)opts; (void)report;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskSewReport(XfMesh mesh, XfSewReport* report)
{
    (void)mesh; (void)report;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskBoundaryFaces(XfMesh mesh, const int64_t** faces, int64_t* faceNums)
{
    (void)mesh; (void)faces; (void)faceNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskFreeEdges(XfMesh mesh, const int64_t** edges, int64_t* edgeNums)
{
    (void)mesh; (void)edges; (void)edgeNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskFaceOrientation(XfMesh mesh, const int32_t** flags, int64_t* flagNums)
{
    (void)mesh; (void)flags; (void)flagNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMesh_AskBrokenFaces(XfMesh mesh, const XfFaceBreak** breaks, int64_t* breakNums)
{
    (void)mesh; (void)breaks; (void)breakNums;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
