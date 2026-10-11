/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Oper/Stub.cpp
 *  模块:   linalg（L2 线代） / oper（桩实现）
 *  职责:   骨架期桩实现：实现  Oper.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Oper.h 的全部 13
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
 *  依赖:   linalg/oper、core/diag（include/XF/Linalg/Oper.h）
 *  导出:   XfMat_SpMV、XfMat_MulVec、XfMat_MulVecBlock、XfMat_SpMVBlock、XfMat_SpMVTranspose、
 *          XfMat_ProbeSymmetry、XfMat_CheckSymmetry、XfMat_SetRowOwner、XfMat_RowOwner、
 *          XfMat_AskDomainRange、XfVec_Axpy、XfVec_Scal、XfVec_Dot
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 13 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Linalg/Oper.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfMat_SpMV(XfMat mat, XfField x, XfField y, XfScalar alpha, XfScalar beta)
{
    (void)mat; (void)x; (void)y; (void)alpha; (void)beta;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_MulVec(XfMat mat, XfField x, XfField y)
{
    (void)mat; (void)x; (void)y;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_MulVecBlock(XfMat mat, const XfField* xBlock, int32_t blockNums, XfField* yBlock)
{
    (void)mat; (void)xBlock; (void)blockNums; (void)yBlock;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_SpMVBlock(XfMat mat, const XfField* xBlock, int32_t blockNums, XfField* yBlock, XfScalar alpha,
                         XfScalar beta)
{
    (void)mat; (void)xBlock; (void)blockNums; (void)yBlock; (void)alpha; (void)beta;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_SpMVTranspose(XfMat mat, XfField x, XfField y, XfScalar alpha, XfScalar beta)
{
    (void)mat; (void)x; (void)y; (void)alpha; (void)beta;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_ProbeSymmetry(XfMat mat, XfScalar tol, XfSymmetryProbe* probe)
{
    (void)mat; (void)tol; (void)probe;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_CheckSymmetry(XfMat mat, XfScalar tol)
{
    (void)mat; (void)tol;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_SetRowOwner(XfMat mat, const int32_t* owner, int32_t domainNums)
{
    (void)mat; (void)owner; (void)domainNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_RowOwner(XfMat mat, int64_t row, int32_t* domain)
{
    (void)mat; (void)row; (void)domain;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_AskDomainRange(XfMat mat, int32_t domain, int64_t* begin, int64_t* end)
{
    (void)mat; (void)domain; (void)begin; (void)end;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfVec_Axpy(XfScalar alpha, XfField y, XfField x)
{
    (void)alpha; (void)y; (void)x;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfVec_Scal(XfField x, XfScalar alpha)
{
    (void)x; (void)alpha;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfVec_Dot(XfField a, XfField b, XfScalar* value)
{
    (void)a; (void)b; (void)value;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
