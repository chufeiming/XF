/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   EigenAsym.h
 *  模块:   linalg（L2） / eigen（非对称特征求解 · 层内接缝）
 *  职责:   非对称特征路径的**层内接缝**声明：Arnoldi / Krylov–Schur / LOBPCG /
 *          移位反迭代四个 kind 的求解入口与结果回填契约
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么是层内私有头而不是公共头**：本文件只声明**一个**符号
 *      （`XfEigenAsym_Solve`），它的存在理由是「`Eigen.cpp` 的 kind 闸门要把
 *      非对称 kind 交给另一份实现」——这是**层内**的事（公共面 `Eigen.h` 的
 *      `XfEigen_*` 入口与 `XfEigenKind` 枚举一个字都不改 ⇒ **公共面零变化、
 *      ABI 快照零变化**）。
 *
 *      **为什么结果缓冲由调用方给**：本接缝**不持有**任何结果（结果缓冲随
 *      `XfArena` 释放）⇒ 调用方（`Eigen.cpp`）把它的状态里的 `modes` / `vecs` /
 *      `imag` 指针交给本接缝填 ⇒ `XfEigen_AskModes` / `AskVectors` / `AskReport`
 *      **一行都不用改**（对称侧与非对称侧共用同一组只读视图）⇒ 两族的谱语义
 *      不可能漂移。
 *
 *      **为什么不用 `EigenGeneral.h` 那种「另起一套公共面」**：非对称路径与
 *      对称路径**共用** `XfEigenOpts` / `XfEigenMode` / `XfEigenReport` 三个
 *      结构体与同一套失败语义 ⇒ 另起一套公共面会让「同一个 `XfEigenKind`
 *      枚举、两套报告格式」⇒ 调用方必须写两套读法 ⇒ 这正是 ADR-0024 说的
 *      「静默代跑比直接报错难查」的近亲。
 *
 *      **接缝的边界纪律**（与 `src/Linalg/LinalgInternal.h` 同款）：
 *      ① 符号取 C ABI 链接形式；② 本头**只声明不定义**（定义于
 *      `src/Linalg/Eigen/EigenAsym.cpp`）；③ 公共面绝不引用本头。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/eigen（XfEigenOpts / XfEigenMode / XfEigenReport）、linalg/sparse
 *          （XfMat / XfArena）、core/mem
 *  导出:   XfEigenAsym_Solve
 *  不变量: 同一 (A, opts, shifted) 的收敛特征对**逐位相同**且与线程数无关；
 *          每个返回特征对的相对残差 ≤ `opts.tol`；复共轭对只回填**一半**
 *          （`isComplex == 1` 的那一列）
 *  线程:   ctx-confined（内部持 Krylov 基与工作向量）；结果缓冲归调用方的 Arena
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（W35 批次：非对称特征求解落地 · 层内接缝）
 *============================================================================*/
#ifndef XF_LINALG_EIGENASYM_H
#define XF_LINALG_EIGENASYM_H

#include "XF/Core/Mem.h"      // XfArena
#include "XF/Linalg/Eigen.h"  // XfEigenOpts / XfEigenMode / XfEigenReport
#include "XF/Linalg/Sparse.h" // XfMat

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 非对称特征路径求解（**层内接缝**：定义于 `src/Linalg/Eigen/EigenAsym.cpp`）。
 *
 * @param[in]  arena   作用域 Arena（结果缓冲随它整体释放）。
 * @param[in]  a       问题矩阵（数值须已装配）。
 * @param[in]  opts    选项（`structSize` 须 == `sizeof(XfEigenOpts)`）。
 * @param[in]  shifted 已分解的移位矩阵（**仅 `XF_EIGEN_INVERSE_ITER` 用**；
 *                     其余 kind 传 `XF_HANDLE_NULL`）。
 * @param[out] modes   出参：特征对数组（长度 `*count`；Arena 分配）。
 * @param[out] vecs    出参：特征向量实部（`rows * count`，**列主序**，列距 = rows）。
 * @param[out] imag    出参：特征向量虚部（同布局；实特征值恒全 0）。
 * @param[out] count   出参：特征对个数。
 * @param[out] rows    出参：特征向量矩阵的行数（= 矩阵阶数）。
 * @param[out] report  出参：求解报告。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**未收敛返回
 *         `XF_LINALG_NO_CONVERGE`**（**此时已收敛的那部分特征对仍然回填**，
 *         与对称侧「不收敛也交付已算出的结果」同语义）；子空间正交化失效返回
 *         `XF_LINALG_EIGEN_BASIS`；复共轭对无法配全返回
 *         `XF_LINALG_EIGEN_REALITY`；移位矩阵奇异返回 `XF_LINALG_SINGULAR`；
 *         内存不足返回 XF_OOM；非有限值返回 XF_OVERFLOW。
 * @note **失败时除 `XF_LINALG_NO_CONVERGE` 外一律不出参**（各出参保持原值）。
 * @note **确定性**：无 RNG；所有求和按下标**升序串行**折叠；起向量由固定整数
 *       种子派生 ⇒ 同一输入两次调用**逐位相同**。
 */
XfStatus XfEigenAsym_Solve(XfArena* arena, XfMat a, const XfEigenOpts* opts, XfMat shifted,
                            XfEigenMode** modes, XfScalar** vecs, XfScalar** imag,
                            int32_t* count, int64_t* rows, XfEigenReport* report);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_EIGENASYM_H */
