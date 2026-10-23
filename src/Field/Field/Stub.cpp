/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Field/Field/Stub.cpp
 *  模块:   field（L4 场） / field（桩实现）
 *  职责:   骨架期桩实现：实现  Field.h  的  7  个待桩入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Field.h 的 7 个待桩入口**（该头共 8 个入口：1 个已有真实实现、本文件覆盖 7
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
 *  依赖:   field/field、core/diag（include/XF/Field/Field.h）
 *  导出:   XfField_Create、XfField_AskSpec、XfField_DomainRange、XfField_HaloExchange、
 *          XfField_Clone、XfField_Norm、XfField_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 7 个待桩入口 / 该头共 8 个）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Field/Field.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfField_Create(XfArena* arena, const XfFieldSpec* spec, XfField* field)
{
    (void)arena; (void)spec; (void)field;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_AskSpec(XfField field, XfFieldSpec* spec)
{
    (void)field; (void)spec;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_DomainRange(XfField field, int32_t domainId, int64_t* begin, int64_t* count)
{
    (void)field; (void)domainId; (void)begin; (void)count;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_HaloExchange(XfField field, void* comm, void* execFn)
{
    (void)field; (void)comm; (void)execFn;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_Clone(XfArena* arena, XfField src, XfField* dst)
{
    (void)arena; (void)src; (void)dst;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_Norm(XfField field, int32_t order, double* value)
{
    (void)field; (void)order; (void)value;
    return XF_NOT_IMPLEMENTED;
}

void XfField_Destroy(XfField field)
{
    (void)field;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
