/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Form/Assembly/Stub.cpp
 *  模块:   form（L7 弱形式） / assembly（桩实现）
 *  职责:   骨架期桩实现：实现  Assembly.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Assembly.h 的全部 9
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
 *  依赖:   form/assembly、core/diag（include/XF/Form/Assembly.h）
 *  导出:   XfAssembly_Create、XfAssembly_Attach、XfAssembly_RowOwner、XfAssembly_ElemNodes、
 *          XfAssembly_DomainElems、XfAssembly_BeginDomain、XfAssembly_Apply、
 *          XfAssembly_EndDomain、XfAssembly_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 9 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Form/Assembly.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfAssembly_Create(XfArena* arena, const XfAssemblyDesc* desc, XfAssembly** asmb)
{
    (void)arena; (void)desc; (void)asmb;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_Attach(XfAssembly* asmb, XfMat mat)
{
    (void)asmb; (void)mat;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_RowOwner(XfAssembly* asmb, int64_t* rowBegin, int64_t* rowCount, int32_t domain)
{
    (void)asmb; (void)rowBegin; (void)rowCount; (void)domain;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_ElemNodes(XfAssembly* asmb, int64_t elemId, const int32_t** nodes, int32_t* nodeNums)
{
    (void)asmb; (void)elemId; (void)nodes; (void)nodeNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_DomainElems(XfAssembly* asmb, int32_t domain, const int64_t** elems, int64_t* elemNums)
{
    (void)asmb; (void)domain; (void)elems; (void)elemNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_BeginDomain(XfAssembly* asmb, int32_t domain)
{
    (void)asmb; (void)domain;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_Apply(XfAssembly* asmb, int32_t domain)
{
    (void)asmb; (void)domain;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfAssembly_EndDomain(XfAssembly* asmb, int32_t domain)
{
    (void)asmb; (void)domain;
    return XF_NOT_IMPLEMENTED;
}

void XfAssembly_Destroy(XfAssembly* asmb)
{
    (void)asmb;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
