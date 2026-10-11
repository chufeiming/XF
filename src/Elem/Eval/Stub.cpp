/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Elem/Eval/Stub.cpp
 *  模块:   elem（L5 单元） / eval（桩实现）
 *  职责:   骨架期桩实现：实现  Eval.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Eval.h 的全部 10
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
 *  依赖:   elem/eval、core/diag（include/XF/Elem/Eval.h）
 *  导出:   XfElem_Resolve、XfElem_Evaluate、XfElem_Shape、XfElem_Stiffness、
 *          XfElem_InternalForce、XfElem_Mass、XfElem_Transport、XfElem_GaussCount、
 *          XfElem_GaussOutput、XfElem_NodalOutput
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 10 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Elem/Eval.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfElem_Resolve(XfElemType type, uint32_t need, XfArena* arena, XfElemPlan** plan)
{
    (void)type; (void)need; (void)arena; (void)plan;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_Evaluate(const XfElemPlan* plan, const XfElemGeom* g, const XfElemPoint* pt, XfArena* arena,
                         XfEvalOut* out)
{
    (void)plan; (void)g; (void)pt; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_Shape(const XfElemPlan* plan, const XfElemGeom* g, const XfElemPoint* pt, XfArena* arena,
                      XfEvalOut* out)
{
    (void)plan; (void)g; (void)pt; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_Stiffness(const XfElemPlan* plan, const XfElemGeom* g, XfArena* arena, XfEvalOut* out)
{
    (void)plan; (void)g; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_InternalForce(const XfElemPlan* plan, const XfElemGeom* g, XfArena* arena, XfEvalOut* out)
{
    (void)plan; (void)g; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_Mass(const XfElemPlan* plan, const XfElemGeom* g, XfArena* arena, XfEvalOut* out)
{
    (void)plan; (void)g; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_Transport(const XfElemPlan* plan, const XfElemGeom* g, XfArena* arena, XfEvalOut* out)
{
    (void)plan; (void)g; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_GaussCount(const XfElemGeom* g, int64_t* itemNums)
{
    (void)g; (void)itemNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_GaussOutput(const XfElemPlan* plan, const XfElemGeom* g, XfArena* arena, XfEvalOut* out)
{
    (void)plan; (void)g; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfElem_NodalOutput(const XfElemPlan* plan, const XfElemGeom* g, XfArena* arena, XfEvalOut* out)
{
    (void)plan; (void)g; (void)arena; (void)out;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
