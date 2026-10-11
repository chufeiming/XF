/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/Coupled/Stub.cpp
 *  模块:   solver（L8 求解） / coupled（桩实现）
 *  职责:   骨架期桩实现：实现  Coupled.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Coupled.h 的全部 10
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
 *  依赖:   solver/coupled、core/diag（include/XF/Solver/Coupled.h）
 *  导出:   XfOverset_Defaults、XfCosi_Defaults、XfCoupled_Defaults、XfOverset_Create、
 *          XfCosi_Create、XfCosi_Exchange、XfCoupled_Solve、XfCoupled_AskBlock、
 *          XfOverset_Destroy、XfCosi_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 10 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Solver/Coupled.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfOverset_Defaults(XfOversetCfg* cfg)
{
    (void)cfg;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfCosi_Defaults(XfCosiCfg* cfg)
{
    (void)cfg;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfCoupled_Defaults(XfCoupledConfig* cfg)
{
    (void)cfg;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfOverset_Create(XfArena* arena, XfMesh bgMesh, XfMesh fgMesh, const XfOversetCfg* cfg, XfOverset* ov)
{
    (void)arena; (void)bgMesh; (void)fgMesh; (void)cfg; (void)ov;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfCosi_Create(const XfCosiCfg* cfg, XfCosiLink* link)
{
    (void)cfg; (void)link;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfCosi_Exchange(XfCosiLink link, double t, const XfField xfOut, XfField xfIn)
{
    (void)link; (void)t; (void)xfOut; (void)xfIn;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfCoupled_Solve(void* ctx, const XfCoupledConfig* cfg, XfBlockSolveFn solve, XfField* fields)
{
    (void)ctx; (void)cfg; (void)solve; (void)fields;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfCoupled_AskBlock(void* ctx, int32_t row, int32_t col, XfBlockDesc* block)
{
    (void)ctx; (void)row; (void)col; (void)block;
    return XF_NOT_IMPLEMENTED;
}

void XfOverset_Destroy(XfOverset* ov)
{
    (void)ov;
    // void 入口：桩期无对象可释放，空操作
}

void XfCosi_Destroy(XfCosiLink* link)
{
    (void)link;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
