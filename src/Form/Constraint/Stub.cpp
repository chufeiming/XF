/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Form/Constraint/Stub.cpp
 *  模块:   form（L7 弱形式） / constraint（桩实现）
 *  职责:   骨架期桩实现：实现  Constraint.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Constraint.h 的全部 9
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
 *  依赖:   form/constraint、core/diag（include/XF/Form/Constraint.h）
 *  导出:   XfConstraint_Create、XfConstraint_AddSpc、XfConstraint_AddLinearMpc、
 *          XfConstraint_AddRigidRegion、XfConstraint_AddConnector、XfConstraint_ChooseMethod、
 *          XfConstraint_Apply、XfConstraint_AskReaction、XfConstraint_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 9 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Form/Constraint.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfConstraint_Create(XfArena* arena, const XfConstraintDesc* desc, XfConstraint** con)
{
    (void)arena; (void)desc; (void)con;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_AddSpc(XfConstraint* con, int64_t dofId, double value)
{
    (void)con; (void)dofId; (void)value;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_AddLinearMpc(XfConstraint* con, const int64_t* dofs, const double* coef, double rhs,
                                   int32_t count)
{
    (void)con; (void)dofs; (void)coef; (void)rhs; (void)count;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_AddRigidRegion(XfConstraint* con, const int64_t* nodes, int32_t count, XfRbeType type)
{
    (void)con; (void)nodes; (void)count; (void)type;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_AddConnector(XfConstraint* con, int64_t nodeA, int64_t nodeB, const double axis[3],
                                   int32_t dofMask, double stiff)
{
    (void)con; (void)nodeA; (void)nodeB; (void)axis; (void)dofMask; (void)stiff;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_ChooseMethod(XfConstraint* con, int64_t slaveCount, double condPivotMax,
                                   XfConstraintMethod* method, double* rebuildRate)
{
    (void)con; (void)slaveCount; (void)condPivotMax; (void)method; (void)rebuildRate;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_Apply(XfConstraint* con, void* asmb, XfConstraintMethod method)
{
    (void)con; (void)asmb; (void)method;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfConstraint_AskReaction(XfConstraint* con, int64_t dofId, double* r)
{
    (void)con; (void)dofId; (void)r;
    return XF_NOT_IMPLEMENTED;
}

void XfConstraint_Destroy(XfConstraint* con)
{
    (void)con;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
