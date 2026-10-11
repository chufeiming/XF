/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Form/Load/Stub.cpp
 *  模块:   form（L7 弱形式） / load（桩实现）
 *  职责:   骨架期桩实现：实现  Load.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Load.h 的全部 11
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
 *  依赖:   form/load、core/diag（include/XF/Form/Load.h）
 *  导出:   XfLoad_Create、XfLoad_AddConcentrated、XfLoad_AddDistributed、XfLoad_AddPressure、
 *          XfLoad_AddThermal、XfLoad_AddGravity、XfLoad_AddInertia、XfLoad_AddCentrifugal、
 *          XfLoad_AddPrestress、XfLoad_Resultant、XfLoad_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 11 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Form/Load.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfLoad_Create(XfArena* arena, int32_t cap, XfLoad** load)
{
    (void)arena; (void)cap; (void)load;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddConcentrated(XfLoad* load, int64_t node, const double force[3], const double moment[3],
                                double spreadRadius)
{
    (void)load; (void)node; (void)force; (void)moment; (void)spreadRadius;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddDistributed(XfLoad* load, const int64_t* ref, int32_t count, const double body[3])
{
    (void)load; (void)ref; (void)count; (void)body;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddPressure(XfLoad* load, const int64_t* faces, int32_t count, double press,
                            const double offset[3])
{
    (void)load; (void)faces; (void)count; (void)press; (void)offset;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddThermal(XfLoad* load, const int64_t* ids, int32_t count, double value, int32_t isFlux)
{
    (void)load; (void)ids; (void)count; (void)value; (void)isFlux;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddGravity(XfLoad* load, const int64_t* bodies, int32_t count, const double dir[3], double mag)
{
    (void)load; (void)bodies; (void)count; (void)dir; (void)mag;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddInertia(XfLoad* load, const int64_t* bodies, int32_t count, const double accel[3],
                           int32_t gravity)
{
    (void)load; (void)bodies; (void)count; (void)accel; (void)gravity;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddCentrifugal(XfLoad* load, const int64_t* bodies, int32_t count, const double axis[3],
                               double omega, const double origin[3])
{
    (void)load; (void)bodies; (void)count; (void)axis; (void)omega; (void)origin;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_AddPrestress(XfLoad* load, int32_t kind, const double value[6], int64_t from)
{
    (void)load; (void)kind; (void)value; (void)from;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfLoad_Resultant(XfLoad* load, double factor, XfLoadResultant* res)
{
    (void)load; (void)factor; (void)res;
    return XF_NOT_IMPLEMENTED;
}

void XfLoad_Destroy(XfLoad* load)
{
    (void)load;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
