/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Field/Data/Stub.cpp
 *  模块:   field（L4） / data（场与自由度映射 · 桩实现）
 *  职责:   接口先行批次的桩实现；恒返回 XF_NOT_IMPLEMENTED
 *          （`txt/XF/05_网格与离散化设计.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **桩实现不是"暂时返回 0"的同义词**：本文件所有入口返回
 *      XF_NOT_IMPLEMENTED（严重级 MILD，语义是"能力缺失、可降级"）且
 *      **不写出参**。理由见 `00 篇 §8`：状态码必须能区分能力缺失与操作
 *      失败，前者调用方应跳过、后者应重试；混用后调用方只能一律当致命错误。
 *
 *      **`XfField_Norm` 的归约顺序在头文件里已经定死**（域号升序 + 分片内
 *      自由度升序，禁并行归约树）。这不是实现细节而是**契约**：收敛判据要
 *      拿它做"步间是否真的变化了"的判断，若归约顺序随线程数变化，同一个
 *      物理状态在不同并行度下会给出不同的残差，用户的复现性问题将无法排查。
 *      头文件先行冻结这条，是为了让 L8 的收敛判据实现不必再回来改它。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、field/data
 *  导出:   本文件实现的全部 Field 入口（见下方 §6）
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且不写出参
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B2 对应桩实现）
 *      2026-10-19  rev2  **移出 `XfField_Data`**：取数能力随 ADR-0025 下移
 *                        L0（`XF/Core/Field.h`），本入口改为转发，真实实现
 *                        落在 `src/Field/Data/Field.cpp`。其余 7 个入口仍为桩。
 *============================================================================*/
#include "XF/Field/Field.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfField_Create(XfArena* arena, const XfFieldSpec* spec,
                        XfField* field)
{
    (void)arena; (void)spec; (void)field;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_AskSpec(XfField field, XfFieldSpec* spec)
{
    (void)field; (void)spec;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_DomainRange(XfField field, int32_t domainId, int64_t* begin,
                             int64_t* count)
{
    (void)field; (void)domainId; (void)begin; (void)count;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_HaloExchange(XfField field, void* comm, void* execFn)
{
    (void)field; (void)comm; (void)execFn;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_Clone(XfArena* arena, XfField src, XfField* dst)
{
    (void)arena; (void)src; (void)dst;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfField_Norm(XfField field, int32_t order, double* value)
{
    (void)field; (void)order; (void)value;
    return XF_NOT_IMPLEMENTED;
}

void XfField_Destroy(XfField field)
{
    (void)field;   // 桩期无对象可释放
}

}  // extern "C"
