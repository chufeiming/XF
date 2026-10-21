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
 *      **本文件承担 `Oper.h` 的全部 13 个公共入口**（原 5 + 句柄级 8）。
 *      句柄级 8 个此前由生成桩承担（恒返 XF_NOT_IMPLEMENTED），缺口是
 *      「L2 拿不到 `XfField` 的裸缓冲」——已由 **ADR-0025** 闭合（L0 的
 *      `XfField_View` / `XfField_ViewMut` / `XfField_BindData`），本文件
 *      据此**补形状校验 + 转发**。
 *      ⚠ **通道纪律（ADR-0026）**：输入向量走**只读**通道 `XfField_View`，
 *        输出/就地向量走**可写**通道 `XfField_ViewMut`；只读通道出参是
 *        `const` ⇒ **不**用 `const_cast` 绕过（`-Wcast-qual` 是硬告警）。
 *      ⚠ **对称性只由声明驱动**：`XF_MAT_SYMMETRIC` ⇒ 展开（描述符推导后
 *        透传给 `Csr.cpp` 的对称感知内核），其余按存储原样；**不猜存储形状**。
 *      ⚠ **句柄未绑定 ⇒ `XF_STALE_HANDLE`**（不伪成功、不清零输出）。
 *      ⚠ **长度错配 / 值型错配 ⇒ `XF_LINALG_SHAPE`**（该码已归档进
 *        `Status.h`；冻结头 `Oper.h` 的 `@retval` 与失败矩阵都这么写）。
 *      ⚠ **展开逻辑只有一处**：`Csr.cpp` 的 `SpMVExpanded`；句柄级只**透传**
 *        `symMode`，不自写镜像补全（两套实现必然漂移，漂移方向恰是
 *        「静默回到半三角乘积」）⇒ 句柄级与 Raw 级**同参数逐位相同**。
 *      **句柄级裸缓冲入口已在本文件落地**（`XfOper_SpMV` / `XfOper_SpMVTranspose`，
 *      **内部符号**，不在公共头）：「矩阵走 `XfMat` 句柄、向量走调用方裸缓冲」，
 *      绕开的正是数据段缺口，且**不新增**任何展开算术。symmetry 由描述符推导后透传
 *      （`XF_MAT_SYMMETRIC` ⇒ 隐式按对称结构展开，其余按存储原样），只认**声明**
 *      不猜形状——声明是契约，形状只是实现；展开逻辑**只有一处**——句柄级把
 *      `symMode` 透传给 Raw 级对称感知内核，不自写镜像补全（两套实现必然漂移，
 *      漂移方向恰是「静默回到半三角乘积」）；故句柄级与 Raw 级**同参数逐位
 *      相同**（对拍探针见 `docs/DEFECTS/evidence/probe_oper_sym.cpp`）。
 *----------------------------------------------------------------------------
 *  依赖:   linalg/oper、linalg/sparse、core/field、core/status、core/diag
 *  导出:   XfMat_ProbeSymmetry、XfMat_CheckSymmetry、XfMat_SetRowOwner、
 *          XfMat_RowOwner、XfMat_AskDomainRange、XfMat_SpMV、XfMat_MulVec、
 *          XfMat_MulVecBlock、XfMat_SpMVBlock、XfMat_SpMVTranspose、
 *          XfVec_Axpy、XfVec_Scal、XfVec_Dot
 *          （内部跨 TU 符号：XfOper_SpMV、XfOper_SpMVTranspose，均不在公共头中）
 *  不变量: Probe/Check 的观测分类只由 `tol` 与抽样向量决定，抽样向量由行号
 *          固定散列生成 ⇒ 同一矩阵多次调用逐位相同；
 *          句柄级乘法与 Raw 级**同参数调用逐位相同**（同一实现路径）
 *  线程:   ctx-confined（矩阵级只读探针，可并发只读调用）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现（G 组阶段 1：行归属 + 对称性抽样）
 *      2026-10-19  rev2  **句柄级裸缓冲乘法入口落地（D-02-a 裁定 ① 的句柄侧）**：
 *                        新增 `XfOper_SpMV` / `XfOper_SpMVTranspose`（矩阵句柄
 *                        + 调用方裸缓冲）。二者由**矩阵描述符**推导 symmetry
 *                        并**透传**给 Raw 级对称感知内核（`XfCsr_SpMVRawSym` /
 *                        `XfCsr_SpMVTransposeRawSym`），句柄级**不持有第二份
 *                        展开逻辑**——展开只在 `Csr.cpp` 一处实现。
 *      2026-10-20  rev3  **OPER-HANDLE-IMPL：8 个冻结的句柄级入口落地**
 *                        （`XfMat_SpMV` / `XfMat_MulVec` / `XfMat_MulVecBlock` /
 *                        `XfMat_SpMVBlock` / `XfMat_SpMVTranspose` / `XfVec_Axpy` /
 *                        `XfVec_Scal` / `XfVec_Dot`）：数据段改走 L0 的 ADR-0025
 *                        通道（`XfField_View` 只读 / `XfField_ViewMut` 可写），
 *                        补长度校验（错配 ⇒ `XF_LINALG_SHAPE`）后**转发**到
 *                        同一批 Raw 级内核 ⇒ 句柄级与 Raw 级同参数逐位相同。
 *                        ⚠ 冻结头 `Oper.h` **未改**（签名与状态码一字未动）。
 *      2026-10-21  rev4  **值型错配三处改判 `XF_LINALG_SHAPE`**（`OPER-VALUETYPE`）：
 *                        `AcquireMatView` / `AcquireVecView` / `AcquireVecViewMut`
 *                        的「值型不是 F64」分支由 `XF_NOT_IMPLEMENTED` 改为
 *                        `XF_LINALG_SHAPE` ⇒ **值型错配与长度错配同码**。
 *                        依据：① 值型错配同属「**调用方前提不满足**」（改声明/
 *                        改请求即可继续）⇒ 与长度错配同处置路径；② 同层 `Solve`
 *                        侧对同类错误已返 `XF_LINALG_SHAPE` ⇒ **同类错误两码**
 *                        是本项的缺陷本身；③ `XF_NOT_IMPLEMENTED` 是 **MILD**
 *                        （「可忽略的降级」），用它表达「传错了值型」是**误用**
 *                        ⇒ 换码**变严**（MILD → **SERIOUS**，调用方须更重视）。
 *                        ⚠ **ABI 零变化**（只改返回码与注释，不动任何签名/结构/
 *                        枚举成员）⇒ `abi.py --check` 快照一致。
 *                        ⚠ **本文件不含公共面**（公共头 `Oper.h` 的入口散文由
 *                        负责人同批落地；失败矩阵块的码集合**不在**本批）。
 *============================================================================*/
#include "XF/Linalg/Oper.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Handle.h"
// L0 场数据段通道（ADR-0025）：`XfField_View`（只读）/ `XfField_ViewMut`（可写）/
// `XfField_BindData`（句柄→数据段映射）。**不** include L4 的 `Field/Field.h`
// ——那会构成依赖向上（depscan D001 判红）。
#include "XF/Core/Field.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
// 定义分布在 Sparse/Csr.cpp 与本文件两处，声明只此一份 ⇒ 签名漂移即编译期错误。
#include "LinalgInternal.h"

#include <cstdint>

// ── 本层内部接口（定义于 Sparse/Csr.cpp；不在公共头中）────────────────────
// ⚠ **本文件不再复制接缝声明**：同一签名曾在此与 `Ordering.cpp` 各存一份 ⇒
//   返回类型/参数类型漂移时 C++ 的 ODR 违规通常不报错，只在链接期偶发暴露。
//   现统一取自上方 include 的私有头。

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
///         `XF_LINALG_SHAPE`（本层数值内核是 `double`，把 F32 段当 `double`
///         读会得到**静默错误**的乘积——比报错糟得多）。
/// @note **值型错配与长度错配同码**（`XF_LINALG_SHAPE`）：二者同属「**调用方
///       前提不满足**」⇒ 处置路径相同（改声明/改请求即可继续）⇒ 调用方不必
///       区分两条失败路径。
///       ⚠ rev4 前此处返 `XF_NOT_IMPLEMENTED`（**MILD** = 「可忽略的降级」）
///       ⇒ 语义与实情不符（能力**并非未实现**，是调用方传错了值型；且同层
///       `Solve` 侧对同类错误已返 `XF_LINALG_SHAPE` ⇒ 同类错误两码）⇒ 换码
///       属**变严**（`XF_LINALG_SHAPE` = **SERIOUS** ⇒ 调用方须更重视）。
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
        return XF_LINALG_SHAPE;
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

/// 向量数据段的**只读**视图（ADR-0026 的**检查通道**：`XfField_View`）。
///
/// @param[in]  field 场句柄。
/// @param[out] data  出参数据段首地址（**只读**；调用方不得改写）。
/// @param[out] nums  出参元素个数（= 自由度总数 × 每自由度分量数）。
/// @return XF_OK；句柄形态非法（NULL / 域 0 / 槽位 0）返回 XF_BAD_PARAM；
///         句柄**未绑定**数据段（从未绑定或已注销）返回 `XF_STALE_HANDLE`；
///         值类型不是 F64 返回 `XF_LINALG_SHAPE`（口径与 `AcquireMatView`
///         一致：把 F32 段当 `double` 读会得到**静默错误**的乘积——比报错
///         糟得多；且与长度错配同码 ⇒ 属「调用方前提不满足」）。
/// @note **只读通道的出参是 `const void**`**：本层**不**用 `const_cast` 把它
///       变成可写（`-Wcast-qual` 是硬告警，且那等于把「只读」变成谎言）。
///       需要写权限的场一律走 `AcquireVecViewMut`。
XfStatus AcquireVecView(XfField field, const double** data, int64_t* nums)
{
    const void* raw = nullptr;
    int64_t cnt = 0;
    XfValueKind kind = XF_VALUE_F64;
    XF_PROPAGATE(XfField_View(field, &raw, &cnt, &kind));
    if (kind != XF_VALUE_F64) {
        return XF_LINALG_SHAPE;
    }
    *data = static_cast<const double*>(raw);
    *nums = cnt;
    return XF_OK;
}

/// 向量数据段的**可写**视图（ADR-0026 的**计算通道**：`XfField_ViewMut`）。
///
/// @param[in]  field 场句柄。
/// @param[out] data  出参数据段首地址（**可写**）。
/// @param[out] nums  出参元素个数。
/// @return XF_OK；句柄形态非法返回 XF_BAD_PARAM；句柄**未绑定**数据段返回
///         `XF_STALE_HANDLE`；值类型不是 F64 返回 `XF_LINALG_SHAPE`（口径与
///         `AcquireMatView` 一致：与长度错配同码 ⇒ 属「调用方前提不满足」）。
/// @note **写权限是合同授予的**：调用方只写自己负责的行区间（halo 区由 L4 的
///       `XfField_HaloExchange` 统一更新）——L0 不做区域判定。
XfStatus AcquireVecViewMut(XfField field, double** data, int64_t* nums)
{
    void* raw = nullptr;
    int64_t cnt = 0;
    XfValueKind kind = XF_VALUE_F64;
    XF_PROPAGATE(XfField_ViewMut(field, &raw, &cnt, &kind));
    if (kind != XF_VALUE_F64) {
        return XF_LINALG_SHAPE;
    }
    *data = static_cast<double*>(raw);
    *nums = cnt;
    return XF_OK;
}

/// 块入口的**第一遍：逐列校验**（**不写出参**）。
///
/// @param[in] mat       矩阵句柄。
/// @param[in] xBlock    输入向量场数组（长度 ≥ `blockNums`）。
/// @param[in] blockNums 右端个数（须 ≥ 1）。
/// @param[in] yBlock    输出向量场数组（长度 ≥ `blockNums`）。
/// @return XF_OK；数组为空或 `blockNums <= 0` 返回 XF_BAD_PARAM；某列句柄
///         形态非法返回 XF_BAD_PARAM；某列句柄**未绑定**返回
///         `XF_STALE_HANDLE`；某列值类型非 F64 返回 `XF_LINALG_SHAPE`；
///         某列长度 ≠ 阶数返回 `XF_LINALG_SHAPE`（**值型与长度错配同码**）；
///         `xBlock[k]` 与 `yBlock[k]`
///         **别名**（同一数据段）返回 XF_BAD_PARAM。
///
/// @note **为什么要单独一遍**：块乘是「多出参」入口，若边校验边写，第 k 列
///       校验失败时第 0..k−1 列**已被写坏** ⇒ 违反「失败不写出参」。故第一遍
///       只校验（不写），第二遍才逐列执行。
/// @note **别名为什么拦**：`Oper.h` 的 `@warning` 明令 `xBlock` 与 `yBlock`
///       的元素**不得**是同一个场——第 k 列会覆盖第 k+1 列的输入。那是
///       **静默的错误结果**（程序正常退出、数值看着合理），故在入口拦下并
///       报 XF_BAD_PARAM（该码在本入口的失败矩阵内）。
/// @note **残余风险**：两遍之间若另一线程注销了某个场，第二遍会报
///       `XF_STALE_HANDLE`——那已违反 ctx-confined 纪律（调用方责任）。
XfStatus CheckBlock(XfMat mat, const XfField* xBlock, int32_t blockNums,
                    XfField* yBlock)
{
    if (xBlock == nullptr || yBlock == nullptr || blockNums <= 0) {
        return XF_BAD_PARAM;
    }
    MatView v;
    XF_PROPAGATE(AcquireMatView(mat, &v));
    for (int32_t k = 0; k < blockNums; ++k) {
        const double* xv = nullptr;
        int64_t xn = 0;
        XF_PROPAGATE(AcquireVecView(xBlock[k], &xv, &xn));
        double* yv = nullptr;
        int64_t yn = 0;
        XF_PROPAGATE(AcquireVecViewMut(yBlock[k], &yv, &yn));
        if (xn != v.n || yn != v.n) {
            return XF_LINALG_SHAPE;
        }
        if (xv == yv) {
            return XF_BAD_PARAM;    // 别名：第 k 列会覆盖自己的输入
        }
    }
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
///         `XF_STALE_HANDLE`；值类型非 F64 返回 `XF_LINALG_SHAPE`；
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

// =============================================================================
//  句柄级（场句柄）乘法与向量运算入口 —— `Oper.h` 的 8 个冻结入口
//
//  ⚠ 这 8 个入口此前由 `Oper/Stub.cpp` 承担（恒返 XF_NOT_IMPLEMENTED）。缺口是
//    「L2 拿不到 `XfField` 的裸缓冲」——已由 **ADR-0025** 闭合（L0 的
//    `XfField_View` / `XfField_ViewMut` / `XfField_BindData`）。
//    ⇒ 本组入口 = **补形状校验 + 转发**。
//
//  **三条纪律（本组全部入口共用）**：
//    ① **通道纪律**（ADR-0026）：输入向量一律经**只读**通道取；输出/就地
//       向量一律经**可写**通道取。只读通道的出参是 `const` ⇒ **不**用
//       `const_cast` 绕过（`-Wcast-qual` 是硬告警，且那等于把「只读」变成
//       谎言）。需要写权限的场一律走可写通道。
//    ② **不写第二份数值内核**：本组只做「句柄解析 + 形状校验 + 转发」，数值
//       计算一律落到 `Csr.cpp` 的 `XfCsr_*` / `XfVec_*` ⇒ **句柄级与 Raw 级
//       同参数调用逐位相同**（同一实现路径，本组最核心的判据）。
//    ③ **对称性只由声明驱动**：`XF_MAT_SYMMETRIC` ⇒ 展开，其余 ⇒ 按存储原样。
//       **不猜存储形状**——声明是契约，形状只是实现。
//
//  **块入口的块布局**（`XfMat_MulVecBlock` / `XfMat_SpMVBlock`）：
//    块 = **句柄数组**：第 k 列 = `xBlock[k]` / `yBlock[k]` 这一**对独立场**
//    （**不是**一个大场里的步长视图——那是 L4 的数据段布局，本层不认识）。
//    列序 = 数组下标序；每列**独立** SpMV，**列间不共享累加器** ⇒ 块乘结果
//    与「逐个调用 `XfMat_MulVec`」**逐位相同**（`Oper.h` 的不变量）。
//    实现按列**逐个转发**到单列入口，**不**做跨列融合：融合要在本文件重写
//    一份行循环，那是**第二份实现**——与判据「同一实现路径」相悖，且对称
//    展开的算术在 `Csr.cpp` 私有、在本文件无法复现。
// =============================================================================
extern "C" {

/// 句柄级 SpMV：y ← α·A·x + β·y（`x` / `y` 为**场句柄**）。
///
/// @param[in]  mat   矩阵句柄。
/// @param[in]  x     输入向量场（长度须 == 阶数；**只读**通道取数）。
/// @param[out] y     输出/累加向量场（长度须 == 阶数；**可写**通道取数）。
/// @param[in]  alpha 标量因子（`beta == 0` 时忽略）。
/// @param[in]  beta  标量因子（0 = 覆写，1 = 累加）。
/// @return XF_OK；句柄形态非法返回 XF_BAD_PARAM；句柄**未绑定**数据段返回
///         `XF_STALE_HANDLE`；值类型非 F64 返回 `XF_LINALG_SHAPE`；
///         x/y 长度 ≠ 阶数返回 `XF_LINALG_SHAPE`；出现非有限值返回
///         XF_OVERFLOW（**唯一豁免「不写出参」的码**：部分结果比原值更有
///         诊断价值，故不回滚 y）。
///
/// @note **逐位相同性**：本入口只做「句柄解析 + 长度校验 + 转发」，数值计算
///       落在 `XfOper_SpMV` → `XfCsr_SpMVRawSym` ⇒ 与 Raw 级**同参数逐位
///       相同**（`symMode = 0` 时 `XfCsr_SpMVRawSym` 即转调 `XfCsr_SpMVRaw`
///       ——**同一个函数**，不是「两套实现碰巧一致」）。
/// @note **失败不写出参**（`XF_OVERFLOW` 除外）：长度校验在**任何写入之前**
///       完成 ⇒ 长度错配时 `y` 保持原值。
/// @note **句柄未绑定 ⇒ `XF_STALE_HANDLE`**：不伪成功、**不清零** `y`。
XfStatus XfMat_SpMV(XfMat mat, XfField x, XfField y, XfScalar alpha, XfScalar beta)
{
    MatView v;
    XF_PROPAGATE(AcquireMatView(mat, &v));
    const double* xv = nullptr;
    int64_t xn = 0;
    XF_PROPAGATE(AcquireVecView(x, &xv, &xn));
    double* yv = nullptr;
    int64_t yn = 0;
    XF_PROPAGATE(AcquireVecViewMut(y, &yv, &yn));
    if (xn != v.n || yn != v.n) {
        return XF_LINALG_SHAPE;      // 冻结头 `Oper.h` 的 `@retval`
    }
    return XfOper_SpMV(mat, xv, yv, static_cast<double>(alpha),
                       static_cast<double>(beta));
}

/// 句柄级单右端乘：y = A·x（`XfMat_SpMV` 的 β=0、α=1 快路径）。
///
/// @note **走同一条路径**（转发 `XfMat_SpMV`，α=1 / β=0）⇒ 与
///       `XfMat_SpMV(mat, x, y, 1, 0)` **逐位相同**。
/// @warning 本入口**覆写** `y`；需要累加时用 `XfMat_SpMV` 并传 `beta = 1`。
XfStatus XfMat_MulVec(XfMat mat, XfField x, XfField y)
{
    return XfMat_SpMV(mat, x, y, 1.0, 0.0);
}

/// 句柄级转置 SpMV：y ← α·Aᵀ·x + β·y（`x` / `y` 为**场句柄**）。
///
/// @note 对称性口径与 `XfMat_SpMV` **完全相同**（同一 `SymModeOf` 推导）⇒
///       对称存储上两者**逐位相同**（补全后算子按定义对称）；一般（全存储）
///       矩阵上 `Aᵀᵀ == A` 成立。
/// @note 实现走**转置访问**（不显式构造 Aᵀ 的长期副本），与 Raw 级同路径。
XfStatus XfMat_SpMVTranspose(XfMat mat, XfField x, XfField y,
                             XfScalar alpha, XfScalar beta)
{
    MatView v;
    XF_PROPAGATE(AcquireMatView(mat, &v));
    const double* xv = nullptr;
    int64_t xn = 0;
    XF_PROPAGATE(AcquireVecView(x, &xv, &xn));
    double* yv = nullptr;
    int64_t yn = 0;
    XF_PROPAGATE(AcquireVecViewMut(y, &yv, &yn));
    if (xn != v.n || yn != v.n) {
        return XF_LINALG_SHAPE;
    }
    return XfOper_SpMVTranspose(mat, xv, yv, static_cast<double>(alpha),
                                static_cast<double>(beta));
}

/// 句柄级分块 SpMV：Y ← α·A·X + β·Y（块 = **句柄数组**，逐列独立）。
///
/// @param[in]  mat       矩阵句柄。
/// @param[in]  xBlock    输入向量场数组（长度 ≥ `blockNums`）。
/// @param[in]  blockNums 右端个数（须 ≥ 1）。
/// @param[out] yBlock    输出向量场数组（长度 ≥ `blockNums`）。
/// @param[in]  alpha     标量因子（`beta == 0` 时忽略）。
/// @param[in]  beta      标量因子（0 = 覆写，1 = 累加）。
/// @return XF_OK；数组为空或 `blockNums <= 0` 返回 XF_BAD_PARAM；句柄未绑定
///         返回 `XF_STALE_HANDLE`；任一列长度 ≠ 阶数返回 `XF_LINALG_SHAPE`；
///         出现非有限值返回 XF_OVERFLOW。
///
/// @note **两遍式**：第一遍**只校验**（不写），第二遍才逐列执行 ⇒ 任一列
///       校验失败时，**先前列的输出保持原值**（失败不写出参）。
/// @note **逐列独立** ⇒ 结果与「逐个调用 `XfMat_SpMV`」**逐位相同**。
XfStatus XfMat_SpMVBlock(XfMat mat, const XfField* xBlock, int32_t blockNums,
                         XfField* yBlock, XfScalar alpha, XfScalar beta)
{
    XF_PROPAGATE(CheckBlock(mat, xBlock, blockNums, yBlock));
    for (int32_t k = 0; k < blockNums; ++k) {
        XF_PROPAGATE(XfMat_SpMV(mat, xBlock[k], yBlock[k], alpha, beta));
    }
    return XF_OK;
}

/// 句柄级多右端块乘：Y ← A·X（`XfMat_SpMVBlock` 的 α=1、β=0 快路径）。
///
/// @note **走同一条路径**（转发 `XfMat_SpMVBlock`，α=1 / β=0）⇒ 与
///       「逐个调用 `XfMat_MulVec`」**逐位相同**（`Oper.h` 的不变量）。
XfStatus XfMat_MulVecBlock(XfMat mat, const XfField* xBlock, int32_t blockNums,
                            XfField* yBlock)
{
    return XfMat_SpMVBlock(mat, xBlock, blockNums, yBlock, 1.0, 0.0);
}

/// 句柄级向量 axpy：y ← y + α·x。
///
/// @param[in]     alpha 标量因子。
/// @param[in,out] y     累加向量场（**可写**通道取数）。
/// @param[in]     x     输入向量场（**只读**通道取数；长度须与 `y` 一致）。
/// @return XF_OK；句柄形态非法返回 XF_BAD_PARAM；句柄未绑定返回
///         `XF_STALE_HANDLE`；长度不等返回 `XF_LINALG_SHAPE`；出现非有限值
///         返回 XF_OVERFLOW。
/// @note **允许 `x` 与 `y` 是同一场**（自累加）：Raw 级逐元素处理
///       （`y[i] += alpha * x[i]`），故与「先复制再累加」逐位相同。
XfStatus XfVec_Axpy(XfScalar alpha, XfField y, XfField x)
{
    double* yv = nullptr;
    int64_t yn = 0;
    XF_PROPAGATE(AcquireVecViewMut(y, &yv, &yn));
    const double* xv = nullptr;
    int64_t xn = 0;
    XF_PROPAGATE(AcquireVecView(x, &xv, &xn));
    if (yn != xn) {
        return XF_LINALG_SHAPE;
    }
    return XfVec_AxpyRaw(static_cast<double>(alpha), yv, xv, yn);
}

/// 句柄级向量缩放：x ← α·x（原地；**可写**通道取数）。
///
/// @param[in,out] x     向量场。
/// @param[in]     alpha 标量因子（`alpha == 0` 是**合法输入**，必须成功）。
/// @return XF_OK；句柄形态非法返回 XF_BAD_PARAM；句柄未绑定返回
///         `XF_STALE_HANDLE`；出现非有限值返回 XF_OVERFLOW。
XfStatus XfVec_Scal(XfField x, XfScalar alpha)
{
    double* xv = nullptr;
    int64_t xn = 0;
    XF_PROPAGATE(AcquireVecViewMut(x, &xv, &xn));
    return XfVec_ScalRaw(xv, static_cast<double>(alpha), xn);
}

/// 句柄级向量点积：**单线程、按分量升序串行折叠**（确定性是本入口的理由）。
///
/// @param[in]  a     左向量场（**只读**通道取数）。
/// @param[in]  b     右向量场（**只读**通道取数；长度须与 `a` 一致）。
/// @param[out] value 出参点积（标量）。
/// @return XF_OK；出参为空或句柄形态非法返回 XF_BAD_PARAM；句柄未绑定返回
///         `XF_STALE_HANDLE`；长度不等返回 `XF_LINALG_SHAPE`；出现非有限值
///         返回 XF_OVERFLOW。
/// @note **失败不写出参**：点积先落在局部变量，**成功后才**写 `*value`。
XfStatus XfVec_Dot(XfField a, XfField b, XfScalar* value)
{
    if (value == nullptr) {
        return XF_BAD_PARAM;
    }
    const double* av = nullptr;
    int64_t an = 0;
    XF_PROPAGATE(AcquireVecView(a, &av, &an));
    const double* bv = nullptr;
    int64_t bn = 0;
    XF_PROPAGATE(AcquireVecView(b, &bv, &bn));
    if (an != bn) {
        return XF_LINALG_SHAPE;
    }
    double acc = 0.0;
    XF_PROPAGATE(XfVec_DotRaw(av, bv, an, &acc));
    *value = acc;                   // 只在成功时写出参
    return XF_OK;
}

}  // extern "C"
