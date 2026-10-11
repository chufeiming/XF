/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Math/Tensor/Stub.cpp
 *  模块:   math（L1 数学内核） / tensor（桩实现）
 *  职责:   骨架期桩实现：实现  Tensor.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Tensor.h 的全部 17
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
 *  依赖:   math/tensor、core/diag（include/XF/Math/Tensor.h）
 *  导出:   XfTensor_Contract33、XfTensor_Product33、XfTensor_Deviatoric、XfTensor_I1、
 *          XfTensor_I2、XfTensor_I3、XfTensor_J2、XfTensor_EquivalentStress、
 *          XfTensor_VoigtToTensor6、XfTensor_TensorToVoigt6、XfEigen_Symmetric3、
 *          XfEigen_Symmetric3Fast、XfQuat_Mul、XfQuat_Normalize、XfQuat_ToRot3、XfRot3_ToQuat、
 *          XfQuat_FromAxisAngle
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 17 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Math/Tensor.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfTensor_Contract33(const XfMat3* a, const XfMat3* b, XfScalar* out)
{
    (void)a; (void)b; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_Product33(const XfMat3* a, const XfMat3* b, XfMat3* out)
{
    (void)a; (void)b; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_Deviatoric(const XfMat3* s, XfMat3* out)
{
    (void)s; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_I1(const XfMat3* s, XfScalar* out)
{
    (void)s; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_I2(const XfMat3* s, XfScalar* out)
{
    (void)s; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_I3(const XfMat3* s, XfScalar* out)
{
    (void)s; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_J2(const XfMat3* s, XfScalar* out)
{
    (void)s; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_EquivalentStress(const XfMat3* s, XfScalar* out)
{
    (void)s; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_VoigtToTensor6(const double v[6], XfMat3* out)
{
    (void)v; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTensor_TensorToVoigt6(const XfMat3* s, double v[6])
{
    (void)s; (void)v;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigen_Symmetric3(const XfMat3* a, XfScalar val[3], XfMat3* vec, XfScalar* rep)
{
    (void)a; (void)val; (void)vec; (void)rep;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigen_Symmetric3Fast(const XfMat3* a, XfScalar val[3])
{
    (void)a; (void)val;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfQuat_Mul(const XfQuat* a, const XfQuat* b, XfQuat* out)
{
    (void)a; (void)b; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfQuat_Normalize(XfQuat* q)
{
    (void)q;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfQuat_ToRot3(const XfQuat* q, XfRot3* r)
{
    (void)q; (void)r;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfRot3_ToQuat(const XfRot3* r, XfQuat* q)
{
    (void)r; (void)q;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfQuat_FromAxisAngle(const double axis[3], double angle, XfQuat* q)
{
    (void)axis; (void)angle; (void)q;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
