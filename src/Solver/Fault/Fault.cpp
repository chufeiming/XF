/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/Fault/Fault.cpp
 *  模块:   solver（L8 求解） / fault（ctx 级故障通道实现）
 *  职责:   实现 Fault.h 的四个入口：故障槽初始化、判定上报、故障查询、判定查询
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件不做任何分配**：故障槽是定长内嵌的（`XfFaultCtx`），通道
 *      只在既有内存上做定长拷贝 ⇒ 诊断路径零分配、零失败模式。
 *
 *      **判定与故障必须同刻写入**：分开写会出现「判定说不收敛、故障还是
 *      上一次」的窗口，调用方读到的是**互不匹配**的一对 ⇒ 白读。故上报
 *      入口要么两者一起落，要么整条拒绝（XF_BAD_PARAM），没有半落地态。
 *
 *      **非「已收敛」的判定必须带一条有判别力的故障**：故障类别为「无」时
 *      故障不携带任何定位信息，写进去等于没写 ⇒ 视同「写不出故障」⇒ 拒绝。
 *
 *      **首字段约定是硬约定**：层内上下文的第一个成员必须是 `XfFaultCtx`，
 *      本文件据此取槽；槽未初始化（尺寸不符）时一切入口都返回
 *      XF_BAD_PARAM，而不是把不匹配的内存当成故障读出去。
 *------------------------------------------------------------------------------
 *  依赖:   solver/fault（include/XF/Solver/Fault.h）
 *  导出:   XfFaultCtx_Init、XfSolver_ReportVerdict、XfSolver_AskFaultCtx、
 *          XfSolver_AskVerdict
 *  不变量: 故障槽全字段定长、零分配；判定与故障同源同刻写入；
 *          写不出故障的上报路径恒返 XF_BAD_PARAM（不降级 XF_OK）
 *  线程:   ctx-confined（同一 ctx 不并发写；读端可在步末并发取快照）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 164 承载实现）
 *============================================================================*/
#include "XF/Solver/fault/Fault.h"

#include <cstring>

namespace {

/// 取层内上下文里的故障槽（**首字段约定**）；槽未初始化时返回空
XfFaultCtx* SlotOf(void* ctx)
{
    if (ctx == nullptr) {
        return nullptr;
    }
    XfFaultCtx* slot = static_cast<XfFaultCtx*>(ctx);
    if (slot->structSize != static_cast<int32_t>(sizeof(XfFaultCtx))) {
        return nullptr;
    }
    return slot;
}

/// 清零槽内的故障内容（**定长清零，不分配**）
void ClearFault(XfFaultCtx* slot)
{
    std::memset(&slot->fault, 0, sizeof(slot->fault));
}

}  // namespace

extern "C" {

XfStatus XfFaultCtx_Init(XfFaultCtx* ctx)
{
    if (ctx == nullptr) {
        return XF_BAD_PARAM;
    }
    ctx->structSize = static_cast<int32_t>(sizeof(XfFaultCtx));
    ctx->hasVerdict = 0;
    ctx->outcome = static_cast<int32_t>(XF_STEP_CONTINUE);
    ctx->hasFault = 0;
    ClearFault(ctx);
    return XF_OK;
}

XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault)
{
    XfFaultCtx* slot = SlotOf(ctx);
    if (slot == nullptr) {
        return XF_BAD_PARAM;      // ctx 为空或槽未初始化 ⇒ 通道不可用
    }

    const int32_t lo = static_cast<int32_t>(XF_STEP_CONTINUE);
    const int32_t hi = static_cast<int32_t>(XF_STEP_TERM_NOSOLUTION);
    if (outcome < lo || outcome > hi) {
        return XF_BAD_PARAM;      // 判定值越界
    }

    if (outcome == static_cast<int32_t>(XF_STEP_CONVERGED)) {
        if (fault != nullptr) {
            return XF_BAD_PARAM;  // 「已收敛」却带故障 ⇒ 判定自相矛盾
        }
        ClearFault(slot);
        slot->hasFault = 0;
        slot->outcome = outcome;
        slot->hasVerdict = 1;    // 已检查且无故障
        return XF_OK;
    }

    // ⚠ 写不出故障 ⇒ 绝不降级成 XF_OK（裁定 52⑤）
    if (fault == nullptr) {
        return XF_BAD_PARAM;
    }
    if (fault->structSize != static_cast<int32_t>(sizeof(XfConvergeFault))) {
        return XF_BAD_PARAM;      // 故障尺寸不符 ⇒ 不是本契约的故障
    }
    if (fault->code == XF_CONV_F_NONE) {
        return XF_BAD_PARAM;      // 故障无判别类别 ⇒ 视同写不出
    }

    slot->fault = *fault;
    slot->hasFault = 1;
    slot->outcome = outcome;
    slot->hasVerdict = 1;
    return XF_OK;
}

XfStatus XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault)
{
    if (fault == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfFaultCtx* slot = SlotOf(ctx);
    if (slot == nullptr) {
        return XF_BAD_PARAM;
    }
    if (slot->hasFault == 0) {
        return XF_NOT_IMPLEMENTED;   // 尚无故障（MILD，不是失败）
    }
    *fault = &slot->fault;
    return XF_OK;
}

XfStatus XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict)
{
    if (verdict == nullptr) {
        return XF_BAD_PARAM;
    }
    const XfFaultCtx* slot = SlotOf(ctx);
    if (slot == nullptr) {
        return XF_BAD_PARAM;
    }
    if (slot->hasVerdict == 0) {
        return XF_NOT_IMPLEMENTED;   // 尚未给出判定（MILD）
    }
    verdict->structSize = static_cast<int32_t>(sizeof(XfFaultVerdict));
    verdict->outcome = slot->outcome;
    verdict->hasVerdict = 1;
    verdict->hasFault = slot->hasFault;
    verdict->fault = (slot->hasFault != 0) ? &slot->fault : nullptr;
    return XF_OK;
}

}  // extern "C"
