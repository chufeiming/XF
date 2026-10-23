/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   LinalgInternal.h
 *  模块:   linalg（L2） / internal（L2 层内接缝的唯一事实源）
 *  职责:   L2 **层内接缝**（`XfCsr_*` / `XfVec_*` / `XfOper_*` / `XfPrec_*` /
 *          `XfDense_*` / `XfIter_*` 共 **32** 个符号）的声明**唯一事实源**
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
 *      不定义**（定义位置逐节标注：见各节「定义于」注）；③ 公共面
 *      （`include/XF/`）绝不引用本头——公共面依赖私有头会把层内细节泄漏成
 *      冻结契约。**使用者与写法**：本头与使用者**同层放置**（`src/Linalg/`），
 *      各使用者以**裸文件名** include（`LinalgInternal.h`），由 `xf_linalg`
 *      目标把 `src/Linalg` 加进包含路径。该 include 形态由 lint L001 的
 *      「层内私有头」分支专门放行（判据：引用者在 `src/` 下，且该 basename
 *      在 `src/` 下**确实存在**）——故拼错文件名仍会判红。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/sparse（XfMat / XfArena / XfStatus 的类型与句柄语义）、
 *          linalg/precond（XfPrecond 句柄类型）、math/value（XfScalar）
 *  导出:   XfCsr_PatternView、XfCsr_PatternWrite、XfCsr_ValueView、XfCsr_ValueWrite、
 *          XfCsr_Arena、XfCsr_AttachFactor、XfCsr_FactorBlock、XfCsr_StoreRowOwner、
 *          XfCsr_DomainNums、XfCsr_RowOwnerOf、XfCsr_DomainRange、XfCsr_ProbeSymmetry、
 *          XfCsr_SpMVRaw、XfCsr_SpMVTransposeRaw、XfCsr_SpMVRawSym、XfCsr_SpMVTransposeRawSym、
 *          XfCsr_SymbolicAnalyze、XfCsr_BandwidthOf、XfCsr_LdltApplyRaw、XfCsr_LdltCheckPositive、
 *          XfVec_AxpyRaw、XfVec_ScalRaw、XfVec_DotRaw、XfOper_SpMV、
 *          XfOper_SpMVTranspose、XfPrec_ApplyRaw、XfPrec_Describe、XfPrec_CgCompatible、
 *          XfIter_SolveKrylov、XfDense_LuFactors、XfDense_LdltFactors、XfDense_QrFactors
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
 *      2026-10-21  rev4  增补**稀疏 LDLᵀ 因子的三角施加接缝**（`XfCsr_LdltApplyRaw` /
 *                        `XfCsr_LdltCheckPositive`，定义于 Solve/Solve.cpp）：
 *                        置换透明 + 折入 `D^{1/2}` 的两个三角算子 + 正主元检查
 *                        ⇒ **公共面零变化、ABI 快照零变化**（D-10 裁定 120 采信①）。
 *                        **同批订正（纯注释）**：职责行的符号计数 23 → **30**、
 *                        「导出」清单补本节 2 个符号、②「只声明不定义」的
 *                        「定义于」说明订正为**实际定义位置**（rev2/rev3 已加入
 *                        `Precond.cpp` / `DenseFactor.cpp` / `DenseQr.cpp`，
 *                        rev4 再加入 `Solve.cpp`）——实际位置逐节标注在各节的
 *                        「定义于」注里：`Sparse/Csr.cpp`、`Oper/Oper.cpp`、
 *                        `Precond/Precond.cpp`、`Dense/DenseFactor.cpp`、
 *                        `Dense/DenseQr.cpp`、`Solve/Solve.cpp`。
 *      2026-10-23  rev5  **Krylov 族接缝并入 + 预条件器的 CG 适用性接缝**
 *                        （负责人接线批 · D-10 裁定 210 ① / 裁定 209 ⑨）：
 *                        ① **`XfIter_SolveKrylov` 并入本头**（定义于
 *                           `Iter/IterKrylov.cpp`）—— W34 原先把声明放在同目录
 *                           局部私有头 `Iter/IterKrylov.h`（该头不在其路权内）
 *                           ⇒ 留下「L2 出现第二个接缝声明载体」的分叉 ⇒ **裁：
 *                           并入本头**（唯一事实源纪律优先）⇒ 同目录私有头
 *                           **删除** ⇒ **公共面零变化、ABI 快照零变化**（层内私有
 *                           头不进 ABI 快照）；
 *                        ② **新增 `XfPrec_CgCompatible`**（定义于
 *                           `Precond/Precond.cpp`）：回答「该预条件器能否作**共轭
 *                           梯度族**的预条件器」⇒ **数据在 Precond 层、策略在消费
 *                           侧**（经典模式的 ILU ⇒ 0 ⇒ PCG 入口快失败
 *                           `XF_LINALG_PRECOND_APPLIC`）⇒ 公共面零变化、ABI 快照
 *                           零变化；
 *                        ③ **同批订正（纯注释）**：职责行的符号计数 30 → **32**、
 *                           「导出」清单补本节 2 个符号。
 *============================================================================*/
#ifndef XF_LINALG_LINALGINTERNAL_H
#define XF_LINALG_LINALGINTERNAL_H

#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Precond.h"
// `XfScalar`（稠密族取因子接缝的因子元素类型；`Sparse.h` 不提供）。
#include "XF/Math/Value.h"
// `XfIterOpts` / `XfIterReport`（Krylov 族接缝的选项与报告；`Iter.h` 不回引本头 ⇒ 无环）。
#include "XF/Linalg/Iter.h"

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
///         `XF_LINALG_PRECOND_APPLIC`；USER 族（v1 布局）返回
///         `XF_NOT_IMPLEMENTED`；**因子奇异**（ILU / IC 族的主元为零）返回
///         `XF_LINALG_SINGULAR`；出现非有限值返回 XF_OVERFLOW。
/// @note ⚠ **本接缝对 ILU 的两种模式都忠实施加**（对称一致 ⇒ LDLᵀ；经典 ⇒ LU
///       回代）⇒ **不判**「能不能进 CG 内层」——那是**消费侧**的策略（经
///       `XfPrec_CgCompatible` 判）。⚠ 本接缝是 **PCG 与 GMRES / BiCGSTAB 共用**
///       的**通用通道** ⇒ 在此处写族专属的准入规则会误伤另一族。
XfStatus XfPrec_ApplyRaw(const XfPrecond* pre, const double* r, double* z,
                          double* work, int64_t n);

/// 查预条件器的生效族与阶数（供迭代入口做适用性判定与报告回显）。
/// @param[in]  pre  预条件器句柄。
/// @param[out] kind 生效族（`XfPrecondKind` 的原值；可空）。
/// @param[out] n    阶数（可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
XfStatus XfPrec_Describe(const XfPrecond* pre, int32_t* kind, int64_t* n);

/// 查预条件器**能否作共轭梯度族（PCG）的预条件器**（**策略在消费侧**）。
/// @param[in]  pre        预条件器句柄。
/// @param[out] compatible 1 = 可作 CG 族预条件器；0 = 不可（**不得**进 CG 内层）
///                        （可空）。
/// @return XF_OK；句柄非法返回 XF_BAD_PARAM。
/// @note 判据只有一条：**ILU 族（ILU0 / ILUK / ILUT）且经典模式** ⇒ 0
///       （M = L·U ⇒ M⁻¹ 非对称 ⇒ 共轭性前提不成立）；其余一律 1。
/// @note **为什么数据归 Precond 层、策略归消费侧**：M⁻¹ 的对称性由**构造时的
///       矩阵对称性声明**决定 ⇒ 只有 Precond 层知道 ⇒ 由本接缝回传；「哪个族
///       需要对称正定」是**消费侧**的数学前提 ⇒ 不该写进施加通道。
XfStatus XfPrec_CgCompatible(const XfPrecond* pre, int32_t* compatible);

// ── Krylov 族迭代器的层内接缝（定义于 Iter/IterKrylov.cpp）────────────────────
//
//  ⚠ **为什么是层内私有头（公共面零变化）**：GMRES / BiCGSTAB **不是并列的公共
//    入口** —— 公共面 `include/XF/Linalg/Iter.h` 的**唯一**求解入口
//    `XfIter_Solve` 按 `opts->kind` 分派算法族 ⇒ 新族**必须经同一个入口**可达
//    （另立公共入口即破坏性变更）⇒ 而分派点位于 `src/Linalg/Iter/Iter.cpp`（与
//    其实现分属两个 TU）⇒ 故取**层内接缝**形态：定义在 `IterKrylov.cpp`、声明
//    在本头（**唯一事实源**）⇒ 公共面零变化、ABI 快照零变化。
/// Krylov 族求解（**GMRES(m) / BiCGSTAB**；不含 PCG —— PCG 由 `Iter.cpp` 承担）。
/// @param[in]  arena   工作缓冲作用域（Krylov 的工作向量是 O(n) 级裸缓冲；
///                     配额不足返回 XF_OOM）。
/// @param[in]  mat     矩阵句柄（数值须已装配完成）。
/// @param[in]  rhs     右端场（实向量；长度须 == 矩阵阶数；**只读**）。
/// @param[out] x       解场（实向量；长度须 == 矩阵阶数；**整场写**）。
/// @param[in]  precond 预条件器（**显式参数**；NULL = 不预条件；经层内裸通道接缝
///                     `XfPrec_ApplyRaw` 施加 ⇒ 内建族与 v2 布局的 USER 族可用，
///                     v1 布局的 USER 族返 XF_NOT_IMPLEMENTED）。
/// @param[in]  opts    迭代选项（`structSize` 须 == `sizeof(XfIterOpts)`；`kind`
///                     须 == `XF_ITER_GMRES` 或 `XF_ITER_BICGSTAB`）。
/// @param[out] report  迭代报告（**可空**；`structSize` 是**调用方写的 ABI
///                     版本门**，本入口**只清数据字段、不改写它**）。
/// @return XF_OK（收敛）；参数非法 `XF_BAD_PARAM`；场未绑定 `XF_STALE_HANDLE`；
///         长度/值型错配 `XF_LINALG_SHAPE`；预条件器不适用
///         `XF_LINALG_PRECOND_APPLIC`；未达容差（含 breakdown）
///         `XF_LINALG_NO_CONVERGE`；配额不足 `XF_OOM`；出现非有限值
///         `XF_OVERFLOW`；`kind` 不是本入口承载的族 `XF_BAD_PARAM`
///         （`XF_ITER_CG_HYPER` 返 `XF_NOT_IMPLEMENTED`，与族约定一致）。
/// @note **失败时 x 保持调用方原值**（迭代在内部副本上进行）⇒ 调用方**必须**
///       凭返回值判定成败，不能凭 x 的内容判定。
/// @note **不要求 SPD**：GMRES / BiCGSTAB 面向**非对称**算子 ⇒ 本入口**不设**
///       「矩阵须声明为对称」的前提（那是 PCG 的前提）；对称声明的矩阵按**对称
///       补全**施加（与 `XfCsr_SpMVRawSym(symMode=1)` 同款）。
/// @note ⚠ **GMRES 的重启长度 m = 30 是层内常量**（`XfIterOpts` 已冻结、无重启
///       长度槽 ⇒ 新增即破坏性变更）⇒ **重启 GMRES 不保证 n 步内收敛**（那条
///       只对**不重启**的 GMRES 成立）⇒ 若将来要开放 ⇒ 须走公共头评审 + ABI
///       重基线。
XfStatus XfIter_SolveKrylov(XfArena* arena, XfMat mat, XfField rhs, XfField x,
                            const XfPrecond* precond, const XfIterOpts* opts,
                            XfIterReport* report);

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

// ── 稀疏 LDLᵀ 因子的三角施加接缝（定义于 Solve/Solve.cpp）────────────────────
//
//  ⚠ **为什么走层内私有头（公共面零变化）**：广义特征值走 **R1 归约**（分解 B 后
//    化为标准问题）⇒ 必须能**对已分解的 B 施加三角算子**；而公共面的因子句柄是
//    **不透明**的（`Sparse.h` 的导出清单无因子访问器），`XfMat_Solve` 做的是
//    **完整解** ⇒ 公共面给不了三角解 ⇒ 接缝落**层内私有头** ⇒ 不进
//    `include/XF/` ⇒ **公共面零变化、ABI 快照零变化**。
//
//  ⚠ **两个设计决定（决定这条接缝为什么长这样；D-10 裁定 120 采信①）**：
//    ① **置换透明**：算子在**原序**上作用（内部完成 `P` / `Pᵀ` 置换）⇒ 调用方
//       **不需要知道因子里的置换**（置换是因子的私有状态：「`perm[new] = old`」）
//       ⇒ 调用方不必重建 `Ã = P·A·Pᵀ` ⇒ 少一处可写错的地方。
//    ② **折入 `D^{1/2}`**：算子是 `Lc⁻¹` / `Lc⁻ᵀ`（`Lc = L·D^{1/2}`）⇒ **调用方
//       拿不到裸 `L`** ⇒ **「LDLᵀ 的 `L` 直接当 Cholesky 用」这个陷阱**（裁定 117：
//       漏 `D` ⇒ 对应对束 (A,B²) ⇒ 谱错）在结构上无法发生**。
//
//  ⚠ **约定（契约的一部分）**：对称族的因子满足 **`P·A·Pᵀ = L·D·Lᵀ`**（`L` 单位
//    下三角、按列存；`D` 为对角、置换序）⇒ `B = Pᵀ·Lc·Lcᵀ·P`。
/// 三角施加：对**已分解**的 `XfMat` 施加缓存的 LDLᵀ 因子（**已折入 `D^{1/2}`**）。
///
/// @param[in]  mat  矩阵句柄（**已用 `XF_DIRECT_LDLT` 分解**；因子挂在矩阵上，
///                  经 `XfMat_Factorize` 产出）。因子是**上次分解时**的快照 ⇒
///                  数值改动后须**重新分解**，否则本入口作用的是**旧因子**。
/// @param[in]  op   运算对象（**原序**）：
///                  - `0` = `Lc⁻¹`（`Lc = L·D^{1/2}`，`B = Lc·Lcᵀ`）；
///                  - `1` = `Lc⁻ᵀ`。
/// @param[in]  x    输入向量（长度 `n`；只读；**原序**）。
/// @param[out] y    输出向量（长度 `n`；就地写；**原序**）。
/// @param[out] work 调用方提供的暂存缓冲（长度 `n`；失败时其内容不确定）。
///                  **不得**与 `x` / `y` 别名。
/// @param[in]  n    向量长度（须 == 矩阵阶数）。
/// @return XF_OK；**参数本身非法**（`mat` 为空句柄 / `x` / `y` / `work` 为 NULL /
///         `n < 0` / `op` 不是 0 或 1）返回 XF_BAD_PARAM；**调用方前提不满足**
///         （`n` ≠ 矩阵阶数 / 矩阵尚未分解 / 因子族不是 LDLᵀ）返回
///         XF_LINALG_SHAPE；**存在非正主元**（⇒ B 非 SPD）返回
///         `XF_LINALG_ILL_COND`；输入或结果含非有限值返回 XF_OVERFLOW。
/// @note **失败时 `y` 保持调用方原值**（不清零；与 `Dense.h` 的失败纪律同款）。
/// @note **确定性**：前代按 `k` 升序、回代按 `k` 降序**串行**（与 `Solve.cpp` 的
///       `TriSolve` 逐位同序）⇒ 同一输入两次调用**逐位相同**；无 RNG、无并行归约。
/// @note **零内部分配**：全部暂存走调用方提供的 `work` ⇒ 本入口不分配任何内存。
/// @see XfCsr_LdltCheckPositive()
XfStatus XfCsr_LdltApplyRaw(XfMat mat, int32_t op, const double* x, double* y,
                            double* work, int64_t n);

/// 正主元检查（**SPD 判定**）：已分解的 LDLᵀ 因子的全部主元是否**严格为正**。
///
/// @param[in]  mat         矩阵句柄（已用 `XF_DIRECT_LDLT` 分解）。
/// @param[out] allPositive 1 = 全部主元 > 0（⇒ 被分解的**存储下半部**是 SPD）；
///                         0 = 存在非正主元（⇒ B 非 SPD）（**可空**）。
/// @param[out] minPivot    最小主元（**带符号**）（**可空**）。
/// @return XF_OK；**参数本身非法**（`mat` 为空句柄）返回 XF_BAD_PARAM；**调用方
///         前提不满足**（尚未分解 / 族不是 LDLᵀ）返回 XF_LINALG_SHAPE；主元含
///         非有限值返回 XF_OVERFLOW。
/// @note **与 `XfCsr_LdltApplyRaw` 的关系**：`ApplyRaw` **本身也会拒绝非正主元**
///       （要取 `D^{1/2}` 就必须 `d > 0`）⇒ 本入口是**快速失败 + 诊断**通道，
///       **不是**安全网的唯一来源（不能只查不设防）。
/// @note ⚠ **「主元全正」只判**被分解的那一半**：XF 的对称存储只存**下三角**
///       ⇒ 本入口判的是**下三角所定义的对称矩阵**是否 SPD；**矩阵本身是否真
///       对称**由调用方另行校验（公共面 `XfMat_CheckSymmetry`）⇒ **不需要新接缝**。
/// @note **失败时不写出参**（`allPositive` / `minPivot` 保持调用方原值）。
/// @see XfCsr_LdltApplyRaw()
XfStatus XfCsr_LdltCheckPositive(XfMat mat, int32_t* allPositive, double* minPivot);

}  // extern "C"

#endif  // XF_LINALG_LINALGINTERNAL_H
