/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Material/MaterialModel/Stub.cpp
 *  模块:   material（L6 材料） / materialmodel（桩实现）
 *  职责:   骨架期桩实现：实现  MaterialModel.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 MaterialModel.h 的全部 9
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
 *  依赖:   material/materialmodel、core/diag（include/XF/Material/MaterialModel.h）
 *  导出:   XfMatl_Register、XfMatl_AskVtable、XfMatl_Create、XfMatl_Evaluate、XfMatl_Tangent、
 *          XfMatl_InitState、XfMatl_CommitState、XfMatl_EnergyCheck、XfMatl_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 9 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Material/MaterialModel.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfMatl_Register(const XfMatlVtable* vt, const char* name)
{
    (void)vt; (void)name;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_AskVtable(const char* name, const XfMatlVtable** vt)
{
    (void)name; (void)vt;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_Create(XfArena* arena, const XfMatlCard* card, XfMatl** mat)
{
    (void)arena; (void)card; (void)mat;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_Evaluate(XfMatl mat, XfMatlCtx* ctx, const XfMatlPoint* pt, const XfMatlState* in,
                         XfMatlState* out, double sig[6])
{
    (void)mat; (void)ctx; (void)pt; (void)in; (void)out; (void)sig;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_Tangent(XfMatl mat, XfMatlCtx* ctx, const XfMatlPoint* pt, const XfMatlState* st,
                        double c[6][6])
{
    (void)mat; (void)ctx; (void)pt; (void)st; (void)c;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_InitState(XfMatl mat, XfMatlCtx* ctx, const XfMatlPoint* pt, XfMatlState* st)
{
    (void)mat; (void)ctx; (void)pt; (void)st;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_CommitState(XfMatl mat, XfMatlState* st, double dt)
{
    (void)mat; (void)st; (void)dt;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMatl_EnergyCheck(XfMatl mat, XfMatlCtx* ctx, const XfMatlState* st, double dt, double* wIn,
                            double* wOut, double* resid)
{
    (void)mat; (void)ctx; (void)st; (void)dt; (void)wIn; (void)wOut; (void)resid;
    return XF_NOT_IMPLEMENTED;
}

void XfMatl_Destroy(XfMatl* mat)
{
    (void)mat;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
