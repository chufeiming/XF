/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Sparse/Stub.cpp
 *  模块:   linalg（L2） / sparse（稀疏矩阵与直解 · 桩实现）
 *  职责:   接口先行批次的桩实现；恒返回 XF_NOT_IMPLEMENTED
 *          （`txt/XF/04_线性代数与稀疏求解设计.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本层是 XF「零外部依赖」主张的最大风险点，也是最大机会点**：稠密
 *      BLAS/LAPACK 可靠地自研（MUMPS/PETSc/MKL 都在这上面跑），但稀疏直解
 *      的工程量在 Fortran/METIS 血统里，零依赖意味着要自己养排序（AMD）、
 *      填充分解、超节点管理三套算法。这是 `20 篇` 风险登记册的 R-01。
 *
 *      **本层不认 FEM 是硬纪律**：接口里没有节点/单元/自由度，只有行/列/值。
 *      守住这条，本层才能被独立基准、被 MUMPS/PaStiX 兼容后端替换，
 *      也能被外部工程（YALMIP/Modelica 类调用方）直接使用。
 *
 *      **`XfMat_Solve` 失败时绝不清零解向量**（头文件已冻结）：
 *      非线性迭代里"用半解继续算"会表现为"收敛到错误答案"，是本领域最难
 *      定位的一类缺陷。桩实现同样守这条——它连出参都不碰。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、linalg/sparse
 *  导出:   本文件实现的全部 Sparse 入口（见下方 §6）
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且不写出参
 *  线程:   ctx-confined（桩期无状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B2 对应桩实现）
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfMat_CreatePattern(XfArena* arena, const XfMatDesc* desc,
                             XfMat* mat)
{
    (void)arena; (void)desc; (void)mat;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_Data(XfMat mat, void** data)
{
    (void)mat; (void)data;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_Assemble(XfMat mat, int32_t domain)
{
    (void)mat; (void)domain;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_Zero(XfMat mat)
{
    (void)mat;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_Nnz(XfMat mat, int64_t* nnz)
{
    (void)mat; (void)nnz;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_Solve(XfMat mat, XfField rhs, XfField x,
                     const XfSolverOpts* opts, XfSolveReport* report)
{
    (void)mat; (void)rhs; (void)x; (void)opts; (void)report;
    // ⚠ 特意**不**写 report：报告是给调参用的，桩期给出一个"成功"的报告
    // 会让调用方以为求解真的发生过。
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfMat_Factorize(XfMat mat, const XfSolverOpts* opts,
                         XfSolveReport* report)
{
    (void)mat; (void)opts; (void)report;
    return XF_NOT_IMPLEMENTED;
}

void XfMat_Destroy(XfMat mat)
{
    (void)mat;   // 桩期无对象可释放
}

}  // extern "C"
