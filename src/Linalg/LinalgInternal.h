/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   LinalgInternal.h
 *  模块:   linalg（L2） / internal（L2 层内接缝的唯一事实源）
 *  职责:   L2 **层内接缝**（`XfCsr_*` / `XfVec_*` / `XfOper_*` 共 23 个符号）的
 *          声明**唯一事实源**：本层各 .cpp 之间的跨 TU 接口只在此声明一次
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是私有头（层内接缝），刻意不进公共面**：头落在 `src/Linalg/`
 *      下，不入 `include/XF/`，故不参与 ABI 快照（`tools/abi.py` 只扫
 *      `include/XF/`），也不构成对 L3+ 的任何承诺。
 *
 *      **为什么必须有它（此前没有 ⇒ G9 判红 34 处）**：这些符号带**外部链接**
 *      （C ABI 形式，跨 TU 唯一可靠），却**任何头里都没有声明**——`Csr.cpp`
 *      定义了 21 个、`Oper.cpp` 定义了 2 个；而 `Oper.cpp` / `Ordering.cpp` /
 *      `Eigen.cpp` / `Precond.cpp` 各自**复制**了一份本地声明（同一签名最多
 *      4 份拷贝）。后果有两条：① G9 判「反向幽灵 · 实现外泄」——全仓无人
 *      可调、无人知其存在；② 同一签名 N 份拷贝 ⇒ **返回类型/参数类型漂移时**
 *      C++ 的 ODR 违规通常不报错（多在链接期偶发暴露，或干脆静默 UB）。
 *      本头把签名收敛到一处 ⇒ 漂移即刻变成**编译期**错误。
 *
 *      **接缝的边界纪律**：本头只收「跨 TU 的层内接口」。① 符号一律取 C ABI
 *      链接形式（否则同名重载在 C++ 侧无法跨 TU 稳定解析）；② 本头**只声明
 *      不定义**（定义在 `Sparse/Csr.cpp` 与 `Oper/Oper.cpp`）；③ 公共面
 *      （`include/XF/`）绝不引用本头——公共面依赖私有头会把层内细节泄漏成
 *      冻结契约。**使用者与写法**：本头与使用者**同层放置**（`src/Linalg/`），
 *      各使用者以**裸文件名** include（`LinalgInternal.h`），由 `xf_linalg`
 *      目标把 `src/Linalg` 加进包含路径。该 include 形态由 lint L001 的
 *      「层内私有头」分支专门放行（判据：引用者在 `src/` 下，且该 basename
 *      在 `src/` 下**确实存在**）——故拼错文件名仍会判红。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/sparse（XfMat / XfArena / XfStatus 的类型与句柄语义）、
 *          linalg/precond（XfPrecond 句柄类型）、math/value（XfScalar）
 *  导出:   XfCsr_PatternView、XfCsr_PatternWrite、XfCsr_ValueView、
 *          XfCsr_ValueWrite、XfCsr_Arena、XfCsr_AttachFactor、
 *          XfCsr_FactorBlock、XfCsr_StoreRowOwner、XfCsr_DomainNums、
 *          XfCsr_RowOwnerOf、XfCsr_DomainRange、XfCsr_ProbeSymmetry、
 *          XfCsr_SpMVRaw、XfCsr_SpMVTransposeRaw、XfCsr_SpMVRawSym、
 *          XfCsr_SpMVTransposeRawSym、XfCsr_SymbolicAnalyze、XfCsr_BandwidthOf、
 *          XfVec_AxpyRaw、XfVec_ScalRaw、XfVec_DotRaw、XfOper_SpMV、
 *          XfOper_SpMVTranspose、XfPrec_ApplyRaw、XfPrec_Describe、
 *          XfDense_LuFactors、XfDense_LdltFactors、XfDense_QrFactors
 *  不变量: 本头**只声明不定义**；每条声明与定义处签名**逐字一致**
 *  线程:   immutable（纯声明，无共享可变状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（G9-SEAM：把 L2 的内部接缝声明收敛到唯一事实源，
 *                        消除 G901 21 处 + G905 13 处判红；数值行为逐位不变）
 *      2026-10-20  rev2  增补**预条件器裸缓冲接缝**（`XfPrec_ApplyRaw` /
 *                        `XfPrec_Describe`，定义于 Precond/Precond.cpp）：
 *                        供 Iter 族的 PCG 施加内建预条件器 ⇒ **公共面零变化**
 *                        （D-07 裁定 1 / D-08 裁定 11：vtable 槽集已冻结，
 *                        追加槽即破坏性变更 ⇒ 裸通道只能走层内私有头）
 *      2026-10-20  rev3  增补**稠密族取因子接缝**（`XfDense_LuFactors` /
 *                        `XfDense_LdltFactors` / `XfDense_QrFactors`）：白盒判据
 *                        DCW-01~DCW-08 要**直接检查因子内部布局**（残差、行列式、
 *                        R 的三角性与对角符号），而公共面的因子句柄是不透明的 ⇒
 *                        只能经层内私有头取数（D-10 裁定 44 / 55 的定名与布局
 *                        约定）。⇒ **公共面零变化、ABI 快照零变化**；符号定义在
 *                        `Dense/DenseFactor.cpp` 与 `Dense/DenseQr.cpp`。
 *============================================================================*/
#ifndef XF_LINALG_LINALGINTERNAL_H
#define XF_LINALG_LINALGINTERNAL_H

#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Precond.h"
// `XfScalar`（稠密族取因子接缝的因子元素类型；`Sparse.h` 不提供）。
#include "XF/Math/Value.h"

#include <cstdint>

extern "C" {

// ── 稀疏矩阵本体（定义于 Sparse/Csr.cpp）──────────────────────────────────

/// 取矩阵的只读模式视图（阶数 / 非零元数 / 对称性 / 值类型一并回传）
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);

/// 取矩阵的**可写**模式视图（仅排序重排用；数值须尚未装配）
XfStatus XfCsr_PatternWrite(XfMat mat, int64_t** rowPtr, int32_t** colIdx);

/// 取矩阵的只读数值段
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz);

/// 取矩阵的**可写**数值段（装配与排序重排用）
XfStatus XfCsr_ValueWrite(XfMat mat, void** data);

/// 取矩阵所属 Arena（直解因子在其上分配，随其整体释放）
XfArena* XfCsr_Arena(XfMat mat);

/// 挂接直解因子块（本层不做逐元素析构：因子是 POD，内存归 Arena）
XfStatus XfCsr_AttachFactor(XfMat mat, void* block);

/// 取已挂接的因子块（未分解时返回 NULL）
void* XfCsr_FactorBlock(XfMat mat);

/// 拷贝行→域归属（越界校验在调用方做；空指针按全部属域 0 处理）
XfStatus XfCsr_StoreRowOwner(XfMat mat, const int32_t* owner);

/// 查建模式时声明的域数（行归属写入前比对用）
XfStatus XfCsr_DomainNums(XfMat mat, int64_t* domainNums);

/// 查单行归属
XfStatus XfCsr_RowOwnerOf(XfMat mat, int64_t row, int32_t* domain);

/// 查某域的**连续**行区间；非连续归属返回形状错且不出参
XfStatus XfCsr_DomainRange(XfMat mat, int32_t domain, int64_t* begin, int64_t* end);

/// 对称性抽样探针（口径见定义处；`symMode` 0 = 存储值原样，1 = 对称补全）
XfStatus XfCsr_ProbeSymmetry(XfMat mat, double tol, int32_t symMode,
                             int32_t* declared, int32_t* observed, int32_t* agree,
                             int32_t* sampleNums, double* asymRel, double* skewRel);

// ── 稀疏数值内核（定义于 Sparse/Csr.cpp）──────────────────────────────────

/// SpMV 内核：y ← α·A·x + β·y（**按存储值原样**，不隐式展开对称结构）
XfStatus XfCsr_SpMVRaw(const int64_t* rowPtr, const int32_t* colIdx,
                       const double* val, int64_t n, const double* x, double* y,
                       double alpha, double beta);

/// 转置 SpMV 内核：y ← α·Aᵀ·x + β·y（**按存储模式转置**）
XfStatus XfCsr_SpMVTransposeRaw(const int64_t* rowPtr, const int32_t* colIdx,
                                const double* val, int64_t n, const double* x,
                                double* y, double alpha, double beta);

/// 对称感知 SpMV 内核（**展开逻辑只在 Csr.cpp 一处**；`symMode` 透传）
XfStatus XfCsr_SpMVRawSym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                          int64_t n, int32_t symMode, const double* x, double* y,
                          double alpha, double beta);

/// 对称感知转置 SpMV 内核（**展开逻辑只在 Csr.cpp 一处**；`symMode` 透传）
XfStatus XfCsr_SpMVTransposeRawSym(const int64_t* rowPtr, const int32_t* colIdx,
                                   const double* val, int64_t n, int32_t symMode,
                                   const double* x, double* y, double alpha, double beta);

/// 符号分析：消元树 + 精确 nnz(L)（全程整数、无哈希、无浮点）
XfStatus XfCsr_SymbolicAnalyze(const int64_t* rowPtr, const int32_t* colIdx,
                               int64_t n, const int32_t* p, int32_t symmetric,
                               int32_t* etree, int32_t* colCount, int64_t* nnzL);

/// 带宽：max |invp(i) − invp(j)|（对称矩阵按对称补全遍历）
int64_t XfCsr_BandwidthOf(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                          const int32_t* invp, int32_t symmetric);

// ── 向量级裸缓冲内核（定义于 Sparse/Csr.cpp）──────────────────────────────

/// 向量 axpy：y ← y + α·x（逐元素串行，允许 x 与 y 别名）
XfStatus XfVec_AxpyRaw(double alpha, double* y, const double* x, int64_t n);

/// 向量缩放：x ← α·x（α 为 0 是合法输入，必须成功）
XfStatus XfVec_ScalRaw(double* x, double alpha, int64_t n);

/// 向量点积：**单线程、按分量升序串行折叠**（保证逐位可复现）
XfStatus XfVec_DotRaw(const double* a, const double* b, int64_t n, double* value);

// ── 句柄级乘法入口（定义于 Oper/Oper.cpp）─────────────────────────────────

/// 句柄级 SpMV：y ← α·A·x + β·y（矩阵走句柄，向量走调用方裸缓冲）
XfStatus XfOper_SpMV(XfMat mat, const double* x, double* y, double alpha, double beta);

/// 句柄级转置 SpMV：y ← α·Aᵀ·x + β·y（矩阵走句柄，向量走调用方裸缓冲）
XfStatus XfOper_SpMVTranspose(XfMat mat, const double* x, double* y,
                              double alpha, double beta);

// ── 预条件器的裸缓冲接缝（定义于 Precond/Precond.cpp）──────────────────────
//
//  ⚠ **为什么必须走层内私有头（公共面零变化）**：`XfPrecondVtable` 的槽集已
//    冻结，**追加槽即破坏性变更**（枚举成员与结构体字段都进 ABI 快照，
//    D-07 裁定 0/1）⇒ 0.1.0 的 PCG 不能经 vtable 取裸缓冲通道 ⇒ 改由**层内**
//    的按句柄裸缓冲函数施加内建族 ⇒ 公共面零变化、ABI 快照零变化。
//    ⚠ **USER 族不在本通道内**（用户 vtable 的裸槽属后续项 ITER-VTABLE2）
//    ⇒ 传 USER 族返回 `XF_NOT_IMPLEMENTED`（MILD），**绝不静默退回无预条件**。
/// 裸缓冲施加：z ← M⁻¹·r（**仅内建族**）。
/// @param[in]  pre  预条件器句柄（NULL 非法：本接缝不承担"无预条件"语义）。
/// @param[in]  r   输入残差（长度 n；只读）。
/// @param[out] z   输出（长度 n；**仅成功时写**；允许与 r 原地）。
/// @param[in]  work 调用方提供的暂存缓冲（长度 n；失败时其内容不确定）。
/// @param[in]  n   向量长度（须 == 预条件器的阶数）。
/// @return XF_OK；参数非法返回 XF_BAD_PARAM；阶数不符返回
///         `XF_LINALG_PRECOND_APPLIC`；USER 族返回 `XF_NOT_IMPLEMENTED`；
///         出现非有限值返回 XF_OVERFLOW。
XfStatus XfPrec_ApplyRaw(const XfPrecond* pre, const double* r, double* z,
                          double* work, int64_t n);

/// 查预条件器的生效族与阶数（供迭代入口做适用性判定与报告回显）。
/// @param[in]  pre  预条件器句柄。
/// @param[out] kind 生效族（`XfPrecondKind` 的原值；可空）。
/// @param[out] n    阶数（可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
XfStatus XfPrec_Describe(const XfPrecond* pre, int32_t* kind, int64_t* n);

// ── 稠密族的取因子接缝（定义于 Dense/DenseFactor.cpp 与 Dense/DenseQr.cpp）────
//
//  ⚠ **为什么走层内私有头（公共面零变化）**：稠密族的白盒判据（DCW-01~DCW-08）
//    要**直接检查因子内部布局**（残差、行列式、R 的三角性与对角符号），而公共面
//    的因子句柄是**不透明**的 ⇒ 只能经层内接缝取数。公共面**不暴露**这些符号
//    ⇒ 不进 ABI 快照、不构成对 L3+ 的承诺。
//  ⚠ **布局约定是契约的一部分**（D-10 裁定 44 / 55）：
//    ① **LU**：`factors` = `n×n` 行主序**合并阵** ⇒ 下严格三角 = L 的列（对角
//       隐含为 1）、上三角（含对角）= U；`piv[i]` = 置换后第 i 行对应的**原行号**
//       ⇒ `A[piv[i]][j] = (L·U)[i][j]`。
//    ② **LDLᵀ**：`factors` = `n×n` 行主序**合并阵** ⇒ 下三角 = L（对角隐含为 1）、
//       对角 = D ⇒ `A = L·D·Lᵀ`。
//    ③ **QR**：`q` = `m×n` **瘦形 Q**；`r` = `n×n` 上三角 R，**对角非负**、
//       **严格下三角必须显式写 `0.0`**（不是"很小"）。
/// 白盒接缝：取 LU 因子的置换与合并阵（LU 为部分选主元 Doolittle）。
/// @param[in]  lu      LU 因子句柄（由 `XfDense_LuFactor` 产出）。
/// @param[out] n       因子阶数（可空）。
/// @param[out] piv     置换数组（`piv[i]` = 置换后第 i 行对应的原行号；可空）。
/// @param[out] factors n×n 行主序合并阵（下严格三角 = L、上三角含对角 = U；可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
XfStatus XfDense_LuFactors (const void* lu,   int64_t* n,
                            const int32_t** piv, const XfScalar** factors);

/// 白盒接缝：取 LDLᵀ 因子的合并阵（LDLᵀ 为无 pivot 分解）。
/// @param[in]  ldlt    LDLᵀ 因子句柄（由 `XfDense_LdltFactor` 产出）。
/// @param[out] n       因子阶数（可空）。
/// @param[out] factors n×n 行主序合并阵（下三角 = L、对角 = D；可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
XfStatus XfDense_LdltFactors(const void* ldlt, int64_t* n,
                            const XfScalar** factors);

/// 白盒接缝：取 QR 因子的瘦形 Q 与上三角 R（QR 为 Householder 分解）。
/// @param[in]  qr      QR 因子句柄（由 `XfDense_QrFactor` 产出）。
/// @param[out] m       因子行数（可空）。
/// @param[out] n       因子列数（可空）。
/// @param[out] q       m×n 瘦形 Q（行主序；可空）。
/// @param[out] r       n×n 上三角 R（行主序；对角非负、严格下三角显式为 0；可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
XfStatus XfDense_QrFactors (const void* qr,   int64_t* m, int64_t* n,
                            const XfScalar** q, const XfScalar** r);

}  // extern "C"

#endif  // XF_LINALG_LINALGINTERNAL_H
