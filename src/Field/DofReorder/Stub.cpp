/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Field/DofReorder/Stub.cpp
 *  模块:   field（L4 场） / dofreorder（桩实现）
 *  职责:   骨架期桩实现：实现  DofReorder.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 DofReorder.h 的全部 13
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
 *  依赖:   field/dofreorder、core/diag（include/XF/Field/DofReorder.h）
 *  导出:   XfDofPerm_Build、XfDofPerm_Verify、XfDofPerm_Map、XfDofPerm_RemapList、
 *          XfDofMap_RemapAsk、XfDofPerm_Remap、XfDofSubset_Remap、XfDofSubset_Split、
 *          XfDofSubset_Independent、XfDofSubset_ExtractField、XfDofSubset_MergeField、
 *          XfDofSubset_Weights、XfDofSubset_CheckSync
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 13 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Field/DofReorder.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfDofPerm_Build(XfArena* arena, const int64_t* perm, int64_t dofNums, XfDofPerm** out)
{
    (void)arena; (void)perm; (void)dofNums; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofPerm_Verify(XfDofPerm* perm)
{
    (void)perm;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofPerm_Map(const XfDofPerm* perm, int64_t oldDof, int64_t* newDof)
{
    (void)perm; (void)oldDof; (void)newDof;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofPerm_RemapList(const XfDofPerm* perm, const int64_t* idx, int64_t n, int64_t* out)
{
    (void)perm; (void)idx; (void)n; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofMap_RemapAsk(XfDofMap dofMap, int32_t* dofPerNode, int32_t* nodeNums, int64_t* dofNums)
{
    (void)dofMap; (void)dofPerNode; (void)nodeNums; (void)dofNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofPerm_Remap(XfArena* arena, const XfDofPerm* perm, XfDofMap src, XfDofMap* out)
{
    (void)arena; (void)perm; (void)src; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_Remap(XfArena* arena, const XfDofSubset* sub, XfDofMap src, XfDofMap* out)
{
    (void)arena; (void)sub; (void)src; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_Split(XfArena* arena, XfDofMap dofMap, int32_t kind, const int32_t* flags,
                           XfDofSubset* primary, XfDofSubset* secondary)
{
    (void)arena; (void)dofMap; (void)kind; (void)flags; (void)primary; (void)secondary;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_Independent(XfArena* arena, XfDofMap dofMap, const int32_t* constrained, XfDofSubset* out)
{
    (void)arena; (void)dofMap; (void)constrained; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_ExtractField(XfArena* arena, XfField src, const XfDofSubset* sub, XfField* dst)
{
    (void)arena; (void)src; (void)sub; (void)dst;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_MergeField(XfArena* arena, XfField primary, const XfDofSubset* sub, XfField secondary,
                                XfField* dst)
{
    (void)arena; (void)primary; (void)sub; (void)secondary; (void)dst;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_Weights(XfArena* arena, const XfDofSubset* target, const XfDofSubset* source,
                             int64_t nnz, const int64_t* rowPtr, const int64_t* col, const double* val,
                             XfDofWeights* out)
{
    (void)arena; (void)target; (void)source; (void)nnz; (void)rowPtr; (void)col; (void)val; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDofSubset_CheckSync(const XfFieldSpec* spec, const XfDofSubset* sub)
{
    (void)spec; (void)sub;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
