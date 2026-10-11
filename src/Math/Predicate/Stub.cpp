/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Math/Predicate/Stub.cpp
 *  模块:   math（L1 数学内核） / predicate（桩实现）
 *  职责:   骨架期桩实现：实现  Predicate.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Predicate.h 的全部 8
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
 *  依赖:   math/predicate、core/diag（include/XF/Math/Predicate.h）
 *  导出:   XfPred_Orient2D、XfPred_Orient3D、XfPred_InCircle、XfPred_InSphere、
 *          XfPred_Coplanar3D、XfPred_VolumeSign、XfPred_Orient3DArray、XfPred_SelfTest
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 8 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Math/Predicate.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfPred_Orient2D(const double a[2], const double b[2], const double c[2], int32_t* sign)
{
    (void)a; (void)b; (void)c; (void)sign;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_Orient3D(const double a[3], const double b[3], const double c[3], const double d[3],
                         int32_t* sign)
{
    (void)a; (void)b; (void)c; (void)d; (void)sign;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_InCircle(const double a[2], const double b[2], const double c[2], const double d[2],
                         int32_t* inside)
{
    (void)a; (void)b; (void)c; (void)d; (void)inside;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_InSphere(const double a[3], const double b[3], const double c[3], const double d[3],
                         const double e[3], int32_t* inside)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)inside;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_Coplanar3D(const double a[3], const double b[3], const double c[3], const double d[3],
                           double tolDist, int32_t* sign, double* devMax)
{
    (void)a; (void)b; (void)c; (void)d; (void)tolDist; (void)sign; (void)devMax;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_VolumeSign(const double a[3], const double b[3], const double c[3], const double d[3],
                           double* vol6, double* hMin)
{
    (void)a; (void)b; (void)c; (void)d; (void)vol6; (void)hMin;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_Orient3DArray(const double* pts, const int32_t* tris, int32_t triNums, int32_t* signs)
{
    (void)pts; (void)tris; (void)triNums; (void)signs;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfPred_SelfTest(int64_t seed, int32_t* bad, int32_t* maxElen)
{
    (void)seed; (void)bad; (void)maxElen;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
