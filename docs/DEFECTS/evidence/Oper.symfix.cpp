/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   Oper.cpp
 *  模块:   linalg（L2） / oper（矩阵与向量运算 · 公共入口）
 *  职责:   对称性抽样查询/校验、行→域归属的设置与查询、
 *          **句柄级（矩阵句柄）乘法入口**（symmetry 由描述符推导后透传）
 *          （`include/XF/Linalg/Oper.h`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 *  说明:
 *      ⚠ **本文件只实现了 `Oper.h` 中不依赖 `XfField` 数据段的 5 个入口**。
 *      其余 8 个入口（`XfMat_SpMV` / `XfMat_MulVec` / `XfMat_MulVecBlock` /
 *      `XfMat_SpMVBlock` / `XfMat_SpMVTranspose` / `XfVec_Axpy` /
 *      `XfVec_Scal` / `XfVec_Dot`）**仍由生成桩承担**，原因是一条**冻结契约
 *      的硬缺口**，不是实现偷懒：
 *
 *        ① `XfField` 在 `Core/Entity.h` 里是不透明 `XfHandle`（uint64），L0
 *           **没有**通用实体注册表；而唯一能取到场数据段的入口
 *           `XfField_Data` 住在 L4（`Field/Field.h`），L2 **不得** include 它
 *           —— ADR-0014 正是为此把 `XfField` 的 类型别名 上移到 L0，
 *           `tools/depscan.py` 会把 `L2 的源文件 include `XF/Field/…` 判红
 *           （D001：L4 > L2）。
 *        ② 即便绕过 ①，`XfField_Data` 的出参是 `const void**`（**只读视图**），
 *           而 `XfMat_SpMV` 的 `y` 与 `XfMat_Solve` 的 `x` 都是 `@param[out]`。
 *           ⇒ 冻结契约里**不存在**任何通往「可写向量缓冲」的合法入口。
 *
 *      这两条都需要**公共头**层面的裁定（新增 L0 级的数据段访问器，或让 L2
 *      获得写视图），本组无权改。故此处在实现之前写明，而不是先写一个
 *      「能跑但写不进 y」的版本——后者正是 `04 篇 §1.3` 禁止的假绿。
 *
 *      **数值算术本身已经写好并可对账**：见 `Sparse/Csr.cpp` 的
 *      `XfCsr_SpMVRaw` / `XfCsr_SpMVTransposeRaw` / `XfVec_AxpyRaw` /
 *      `XfVec_ScalRaw` / `XfVec_DotRaw`。它们与句柄层、场层完全解耦，
 *      单元测试直接对拍稠密朴素实现（`tests/Unit/Linalg/TestSparse.cpp`）。
 *      一旦 ①② 被裁定，这 5 个公共入口是「补形状校验 + 转发」即可落地的薄壳。
 *
 *      **句柄级乘法入口已在本文件落地**（`XfOper_SpMV` / `XfOper_SpMVTranspose`）：
 *      形态是「**矩阵走 `XfMat` 句柄、向量走调用方裸缓冲**」——它绕开的正是
 *      上面 ① 的缺口（不需要碰 `XfField`），且**不新增**任何展开算术：
 *
 *        ① **symmetry 由矩阵描述符推导后透传**：声明 `XF_MAT_SYMMETRIC` ⇒
 *           `symMode = 1`（隐式按对称结构展开），其余声明 ⇒ `symMode = 0`
 *           （按存储值原样）。推导只认**声明**，不猜存储形状——声明是契约，
 *           形状只是实现（`Sparse.h`：「对称性只由调用方声明」）。
 *        ② **展开逻辑只有一处**：句柄级把 `symMode` 透传给 Raw 级对称感知内核
 *           （`XfCsr_SpMVRawSym` / `XfCsr_SpMVTransposeRawSym`），**不**自写
 *           镜像/补全。两套实现必然漂移，而漂移的方向恰好是「静默回到半三角
 *           乘积」——对称结构问题被当成三角形问题求解（负责人裁定 D-02-a ①）。
 *        ③ 因此：句柄级与 Raw 级**同参数调用逐位相同**（同一实现路径），
 *           探针 `build/probe_oper_sym.cpp` 对拍的就是这一条。
 *
 *      ⚠ 这两个入口**不是** `Oper.h` 里冻结的 `XfMat_SpMV` / `XfMat_SpMVTranspose`
 *        （那两个收 `XfField` 场句柄，缺口见上 ①②，**未获裁定前不落**）。
 *        本文件落地的是**同层内可实现的那一形态**：把「矩阵」从裸数组换成句柄、
 *        把「对称性」从调用方口头约定换成描述符声明。字段级入口的落地仍需
 *        公共头裁定（新增 L0 级可写数据段访问器），故不擅自改冻结头。
 *----------------------------------------------------------------------------
 *  依赖:   linalg/oper、linalg/sparse、core/status、core/diag
 *  导出:   XfMat_ProbeSymmetry、XfMat_CheckSymmetry、XfMat_SetRowOwner、
 *          XfMat_RowOwner、XfMat_AskDomainRange
 *          （内部跨 TU 符号：XfOper_SpMV、XfOper_SpMVTranspose，均不在公共头中）
 *  不变量: Probe/Check 的观测分类只由 `tol` 与抽样向量决定，抽样向量由行号
 *          固定散列生成 ⇒ 同一矩阵多次调用逐位相同；
 *          句柄级乘法与 Raw 级**同参数调用逐位相同**（同一实现路径）
 *  线程:   ctx-confined（矩阵级只读探针，可并发只读调用）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现（G 组阶段 1：行归属 + 对称性抽样）
 *      2026-10-19  rev2  **句柄级乘法入口落地（D-02-a 裁定 ① 的句柄侧）**：
 *                        新增 `XfOper_SpMV` / `XfOper_SpMVTranspose`（矩阵句柄
 *                        + 调用方裸缓冲）。二者由**矩阵描述符**推导 symmetry
 *                        并**透传**给 Raw 级对称感知内核（`XfCsr_SpMVRawSym` /
 *                        `XfCsr_SpMVTransposeRawSym`），句柄级**不持有第二份
 *                        展开逻辑**——展开只在 `Csr.cpp` 一处实现。冻结的
 *                        `XfMat_SpMV`（收 `XfField`）**未动**：其数据段缺口
 *                        需公共头裁定，不在本文件所有权内。
 *============================================================================*/
#include "XF/Linalg/Oper.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Handle.h"

#include <cstdint>

// ── 本层内部接口（定义于 Sparse/Csr.cpp；不在公共头中）────────────────────
extern "C" {
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz);
// ⚠ 对称感知内核（**展开逻辑只在 Csr.cpp 一处**）：句柄级只透传 `symMode`。
XfStatus XfCsr_SpMVRawSym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                          int64_t n, int32_t symMode, const double* x, double* y,
                          double alpha, double beta);
XfStatus XfCsr_SpMVTransposeRawSym(const int64_t* rowPtr, const int32_t* colIdx,
                                   const double* val, int64_t n, int32_t symMode,
                                   const double* x, double* y, double alpha, double beta);
XfStatus XfCsr_StoreRowOwner(XfMat mat, const int32_t* owner);
XfStatus XfCsr_DomainNums(XfMat mat, int64_t* domainNums);
XfStatus XfCsr_RowOwnerOf(XfMat mat, int64_t row, int32_t* domain);
XfStatus XfCsr_DomainRange(XfMat mat, int32_t domain, int64_t* begin, int64_t* end);
XfStatus XfCsr_ProbeSymmetry(XfMat mat, double tol, int32_t symMode,
                             int32_t* declared, int32_t* observed, int32_t* agree,
                             int32_t* sampleNums, double* asymRel, double* skewRel);
}

namespace {

/// 抽样模式：声明为对称时按**对称补全**探测，否则按存储值原样探测。
/// 理由见 `Csr.cpp` 中 `XfCsr_ProbeSymmetry` 的口径说明。
int32_t ProbeMode(int32_t declared)
{
    return (declared == XF_MAT_SYMMETRIC) ? 1 : 0;
}

/// 展开模式（Raw 级 `symMode`）：声明为对称 ⇒ **必须**隐式按对称结构展开。
///
/// ⚠ 负责人裁定（D-02-a ①）：对称存储的矩阵，所有乘法入口必须隐式按对称结构
///   展开。否则 `SpMV` 算的是「只有下三角」的乘积——一个**对称结构问题被静默
///   地当成三角形问题求解**（程序正常退出、结果看着合理、物理上完全错误）。
///   CSR **只存下三角是必须的**（存储上不补全），**计算时展开是必须的**——两者
///   不冲突。
/// ⚠ 本函数**只做「声明 → 布尔」的映射**，不含任何展开算术：对称补全只在
///   `Csr.cpp` 的 `SpMVExpanded` / `SpMVTransposeExpanded` 一处实现，句柄级
///   **透传**模式即可。句柄级若自写一套展开，两套实现必然漂移，而漂移的方向
///   恰好是「静默回到半三角乘积」。
/// ⚠ 与 `ProbeMode` 的映射**恰好相同但契约不同**：探针模式决定「按什么口径
///   抽样」，展开模式决定「乘哪个算子」；两者不可互相替代，故不合并成一个。
int32_t SymModeOf(int32_t declared)
{
    return (declared == XF_MAT_SYMMETRIC) ? 1 : 0;
}

/// 句柄级乘法的**唯一**结构来源：矩阵本体（模式 + 数值 + 声明）。
/// ⚠ 数值取的是**矩阵自己的数值段**（`XfCsr_ValueView`），不是调用方转交的一份
///   副本——否则「句柄级与 Raw 级对同一矩阵」这条判据就无从谈起。
struct MatView {
    const int64_t* rowPtr;   ///< 行指针（矩阵本体私有拷贝）
    const int32_t* colIdx;   ///< 列索引（行内严格升序）
    const double*  val;      ///< 数值段（只读视图；F64）
    int64_t        n;        ///< 阶数
    int32_t        symMode;  ///< 0 = 存储值原样；1 = 对称补全
};

/// 取矩阵的模式 + 数值 + 展开模式（句柄解析的唯一入口）。
/// @return XF_OK；句柄非法/悬空返回 `XF_STALE_HANDLE`；值类型不是 F64 返回
///         `XF_NOT_IMPLEMENTED`（本层数值内核是 `double`，把 F32 段当 `double`
///         读会得到**静默错误**的乘积——比报错糟得多）。
XfStatus AcquireMatView(XfMat mat, MatView* v)
{
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int32_t symmetry = 0;
    int32_t valueKind = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, nullptr,
                                   &symmetry, &valueKind));
    if (valueKind != static_cast<int32_t>(XF_VALUE_F64)) {
        return XF_NOT_IMPLEMENTED;
    }
    const void* data = nullptr;
    XF_PROPAGATE(XfCsr_ValueView(mat, &data, nullptr));
    if (rowPtr == nullptr || colIdx == nullptr || data == nullptr) {
        return XF_BAD_PARAM;
    }
    v->rowPtr = rowPtr;
    v->colIdx = colIdx;
    v->val = static_cast<const double*>(data);
    v->n = n;
    v->symMode = SymModeOf(symmetry);
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfMat_ProbeSymmetry(XfMat mat, XfScalar tol, XfSymmetryProbe* probe)
{
    if (probe == nullptr || tol <= 0.0) {
        return XF_BAD_PARAM;
    }
    if (probe->structSize != static_cast<int32_t>(sizeof(XfSymmetryProbe))) {
        return XF_BAD_PARAM;
    }
    int32_t declared = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, nullptr, nullptr, nullptr, nullptr,
                                   &declared, nullptr));
    int32_t observed = 0;
    int32_t agree = 0;
    int32_t samples = 0;
    double asym = 0.0;
    double skew = 0.0;
    XF_PROPAGATE(XfCsr_ProbeSymmetry(mat, static_cast<double>(tol),
                                     ProbeMode(declared), &declared, &observed,
                                     &agree, &samples, &asym, &skew));
    probe->declared = static_cast<XfMatSymmetry>(declared);
    probe->observed = static_cast<XfMatSymmetry>(observed);
    probe->agree = agree;
    probe->sampleNums = samples;
    probe->asymRel = static_cast<XfScalar>(asym);
    probe->skewRel = static_cast<XfScalar>(skew);
    return XF_OK;
}

XfStatus XfMat_CheckSymmetry(XfMat mat, XfScalar tol)
{
    if (tol <= 0.0) {
        return XF_BAD_PARAM;
    }
    int32_t declared = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, nullptr, nullptr, nullptr, nullptr,
                                   &declared, nullptr));
    int32_t observed = 0;
    XF_PROPAGATE(XfCsr_ProbeSymmetry(mat, static_cast<double>(tol),
                                     ProbeMode(declared), &declared, &observed,
                                     nullptr, nullptr, nullptr, nullptr));
    // 与声明不符即病态，**不出参**（本入口无出参）：调用方应改声明或查装配，
    // 不是调容差（`Oper.h` `@retval`）。
    return (observed == declared) ? XF_OK : XF_LINALG_ILL_COND;
}

XfStatus XfMat_SetRowOwner(XfMat mat, const int32_t* owner, int32_t domainNums)
{
    int64_t declared = 0;
    XF_PROPAGATE(XfCsr_DomainNums(mat, &declared));
    // `domainNums` 须与建模式时声明的一致：并行度是**运行期**决策，但在归属
    // 落库之前必须定下来，否则「域内私写」的纪律无从判定。
    if (static_cast<int64_t>(domainNums) != declared) {
        return XF_BAD_PARAM;
    }
    if (owner != nullptr) {
        int64_t n = 0;
        XF_PROPAGATE(XfCsr_PatternView(mat, nullptr, nullptr, &n, nullptr,
                                       nullptr, nullptr));
        // 越界域号在**写入前**逐个拦：装配到一半才发现归属非法，代价远高于
        // 入口拦住（`Oper.h` `@retval`）。
        for (int64_t i = 0; i < n; ++i) {
            const int32_t d = owner[i];
            if (d < 0 || static_cast<int64_t>(d) >= declared) {
                return XF_BAD_PARAM;
            }
        }
    }
    // 本层**拷贝**归属数组：调用方栈上的临时数组在返回后即失效
    // （`Oper.h` `@note`；与 `XfMat_CreatePattern` 拷贝 rowPtr/colIdx 同理）。
    return XfCsr_StoreRowOwner(mat, owner);
}

XfStatus XfMat_RowOwner(XfMat mat, int64_t row, int32_t* domain)
{
    if (domain == nullptr) {
        return XF_BAD_PARAM;
    }
    return XfCsr_RowOwnerOf(mat, row, domain);
}

XfStatus XfMat_AskDomainRange(XfMat mat, int32_t domain, int64_t* begin, int64_t* end)
{
    if (begin == nullptr || end == nullptr) {
        return XF_BAD_PARAM;
    }
    return XfCsr_DomainRange(mat, domain, begin, end);
}

}  // extern "C"

// =============================================================================
//  句柄级（矩阵句柄）乘法入口
//
//  ⚠ 这些符号**不在任何公共头里**：它们是本层实现细节，供本层内部调用与
//    单元测试使用。形态是「矩阵走 `XfMat` 句柄、向量走调用方裸缓冲」——
//    与 Raw 级的区别只在**矩阵那一侧**（句柄 vs 裸数组）与**对称性那一侧**
//    （描述符声明 vs 调用方口头约定）。
// =============================================================================
extern "C" {

/// 句柄级 SpMV：y ← α·A·x + β·y（`A` 为矩阵句柄）。
///
/// @param[in]  mat   矩阵句柄（数值须已装配）。
/// @param[in]  x     输入向量（长度 == 阶数）。
/// @param[out] y     输出/累加向量（长度 == 阶数）。
/// @param[in]  alpha 标量因子。
/// @param[in]  beta  标量因子（0 = 覆写，1 = 累加）。
/// @return XF_OK；x/y 为空返回 XF_BAD_PARAM；句柄非法/悬空返回
///         `XF_STALE_HANDLE`；值类型非 F64 返回 `XF_NOT_IMPLEMENTED`；
///         出现非有限值返回 XF_OVERFLOW（**唯一豁免「不写出参」的码**：
///         部分结果比原值更有诊断价值，故不回滚 y）。
///
/// @note **对称性由矩阵描述符推导后透传**（裁定 D-02-a ①）：声明
///       `XF_MAT_SYMMETRIC` ⇒ `symMode = 1`，乘法**隐式按对称结构展开**
///       （只存下三角的矩阵算的是**补全后**的算子）；其余声明 ⇒
///       `symMode = 0`，按存储值原样。
/// @note **本入口不持有第二份展开逻辑**：展开只在 `Csr.cpp` 的
///       `XfCsr_SpMVRawSym` 一处实现，本入口只做「句柄解析 + 值类型校验 +
///       透传」。故与 Raw 级**同参数调用逐位相同**（同一实现路径）。
/// @note **长度校验不在本入口**：向量是调用方裸缓冲，本层无从得知其长度，
///       故长度错配由调用方负责（字段级入口 `XfMat_SpMV` 才有
///       `XF_LINALG_SHAPE` 那一层）。
/// @note 归约次序与 Raw 级同契约（行内按 `colIdx` 升序串行，无并行归约树）
///       ⇒ 结果与线程数无关。
XfStatus XfOper_SpMV(XfMat mat, const double* x, double* y, double alpha, double beta)
{
    if (x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    MatView v;
    XF_PROPAGATE(AcquireMatView(mat, &v));
    return XfCsr_SpMVRawSym(v.rowPtr, v.colIdx, v.val, v.n, v.symMode,
                            x, y, alpha, beta);
}

/// 句柄级转置 SpMV：y ← α·Aᵀ·x + β·y（`A` 为矩阵句柄）。
///
/// @note 对称性口径与 `XfOper_SpMV` **完全相同**（同一 `SymModeOf` 推导），
///       故对称存储上 `Aᵀ ≡ A`（补全后的算子按定义对称）⇒ 两个入口**逐位
///       相同**（裁定 D-02-a 判据 T-a1）。
/// @note 一般（全存储）矩阵上 `Aᵀᵀ == A` 成立；对称存储上**不**成立——
///       那是「补全后算子」的性质，勿用本路径断言存储半边的恒等式。
/// @note 实现走**转置访问**（不显式构造 Aᵀ 的长期副本），与 Raw 级同路径。
XfStatus XfOper_SpMVTranspose(XfMat mat, const double* x, double* y,
                              double alpha, double beta)
{
    if (x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    MatView v;
    XF_PROPAGATE(AcquireMatView(mat, &v));
    return XfCsr_SpMVTransposeRawSym(v.rowPtr, v.colIdx, v.val, v.n, v.symMode,
                                     x, y, alpha, beta);
}

}  // extern "C"
