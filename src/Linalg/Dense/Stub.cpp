/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Dense/Stub.cpp
 *  模块:   linalg（L2 线代） / dense（桩实现）
 *  职责:   骨架期桩实现：实现  Dense.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Dense.h 的全部 19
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
 *  依赖:   linalg/dense、core/diag（include/XF/Linalg/Dense.h）
 *  导出:   XfDense_Axpy、XfDense_Scal、XfDense_Dot、XfDense_Nrm2、XfDense_Gemv、XfDense_Symv、
 *          XfDense_Trsv、XfDense_Gemm、XfDense_Syrk、XfDense_Trsm、XfDense_LuFactor、
 *          XfDense_LuSolve、XfDense_LdltFactor、XfDense_LdltSolve、XfDense_QrFactor、
 *          XfDense_QrSolve、XfDense_QrApply、XfDense_QrApplyT、XfDense_CheckSymmetry
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 19 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Linalg/Dense.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfDense_Axpy(int64_t n, XfScalar alpha, const XfScalar* x, XfScalar* y)
{
    (void)n; (void)alpha; (void)x; (void)y;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Scal(int64_t n, XfScalar alpha, XfScalar* x)
{
    (void)n; (void)alpha; (void)x;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Dot(int64_t n, const XfScalar* x, const XfScalar* y, XfScalar* out)
{
    (void)n; (void)x; (void)y; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Nrm2(int64_t n, const XfScalar* x, XfScalar* out)
{
    (void)n; (void)x; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Gemv(XfDenseTrans trans, int64_t m, int64_t n, XfScalar alpha, const XfScalar* a,
                      int64_t lda, const XfScalar* x, XfScalar beta, XfScalar* y)
{
    (void)trans; (void)m; (void)n; (void)alpha; (void)a; (void)lda; (void)x; (void)beta; (void)y;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Symv(int64_t n, XfScalar alpha, const XfScalar* a, int64_t lda, const XfScalar* x,
                      XfScalar beta, XfScalar* y)
{
    (void)n; (void)alpha; (void)a; (void)lda; (void)x; (void)beta; (void)y;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Trsv(XfDenseUplo uplo, XfDenseTrans trans, int64_t n, const XfScalar* a, int64_t lda,
                      const XfScalar* b, XfScalar* x)
{
    (void)uplo; (void)trans; (void)n; (void)a; (void)lda; (void)b; (void)x;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Gemm(XfDenseTrans transA, XfDenseTrans transB, int64_t m, int64_t n, int64_t k,
                      XfScalar alpha, const XfScalar* a, int64_t lda, const XfScalar* b, int64_t ldb,
                      XfScalar beta, XfScalar* c, int64_t ldc)
{
    (void)transA; (void)transB; (void)m; (void)n; (void)k; (void)alpha; (void)a; (void)lda; (void)b; (void)ldb;
    (void)beta; (void)c; (void)ldc;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Syrk(XfDenseTrans trans, int64_t n, int64_t k, XfScalar alpha, const XfScalar* a,
                      int64_t lda, XfScalar beta, XfScalar* c, int64_t ldc)
{
    (void)trans; (void)n; (void)k; (void)alpha; (void)a; (void)lda; (void)beta; (void)c; (void)ldc;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_Trsm(XfDenseUplo uplo, XfDenseTrans trans, int64_t m, int64_t n, XfScalar alpha,
                      const XfScalar* a, int64_t lda, const XfScalar* b, int64_t ldb, XfScalar* x, int64_t ldx)
{
    (void)uplo; (void)trans; (void)m; (void)n; (void)alpha; (void)a; (void)lda; (void)b; (void)ldb; (void)x;
    (void)ldx;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_LuFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda, XfDenseLu** out)
{
    (void)arena; (void)n; (void)a; (void)lda; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_LuSolve(const XfDenseLu* lu, int64_t n, const XfScalar* b, XfScalar* x)
{
    (void)lu; (void)n; (void)b; (void)x;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_LdltFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda, XfDenseLdlt** out)
{
    (void)arena; (void)n; (void)a; (void)lda; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_LdltSolve(const XfDenseLdlt* ldlt, int64_t n, const XfScalar* b, XfScalar* x)
{
    (void)ldlt; (void)n; (void)b; (void)x;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_QrFactor(XfArena* arena, int64_t m, int64_t n, const XfScalar* a, int64_t lda,
                          XfDenseQr** out)
{
    (void)arena; (void)m; (void)n; (void)a; (void)lda; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_QrSolve(const XfDenseQr* qr, int64_t n, const XfScalar* b, XfScalar* x)
{
    (void)qr; (void)n; (void)b; (void)x;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_QrApply(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x, XfScalar* y)
{
    (void)qr; (void)m; (void)n; (void)x; (void)y;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_QrApplyT(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x, XfScalar* y)
{
    (void)qr; (void)m; (void)n; (void)x; (void)y;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfDense_CheckSymmetry(int64_t n, const XfScalar* a, int64_t lda, XfScalar tol)
{
    (void)n; (void)a; (void)lda; (void)tol;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
