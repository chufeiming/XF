/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Backend/Stub.cpp
 *  模块:   linalg（L2 线代） / backend（桩实现）
 *  职责:   骨架期桩实现：实现  Backend.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Backend.h 的全部 9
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
 *  依赖:   linalg/backend、core/diag（include/XF/Linalg/Backend.h）
 *  导出:   XfBackend_Register、XfBackend_Ask、XfBackend_Catalog、XfBackend_LoadPlugin、
 *          XfBackend_Select、XfBackend_NoteFallback、XfBackend_AskFallback、
 *          XfBackend_SetFallbackPolicy、XfBackend_AskFallbackPolicy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 9 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Linalg/Backend.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfBackend_Register(const XfBackendDesc* desc)
{
    (void)desc;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_Ask(const char* name, const XfBackendDesc** desc)
{
    (void)name; (void)desc;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_Catalog(XfBackendKind kind, const XfBackendDesc** entries, int32_t cap, int32_t* count)
{
    (void)kind; (void)entries; (void)cap; (void)count;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_LoadPlugin(const XfBackendPlugin* plugin, int32_t* acceptedNums)
{
    (void)plugin; (void)acceptedNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_Select(const XfBackendQuery* query, XfBackendDecision* decision)
{
    (void)query; (void)decision;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_NoteFallback(XfMat mat, const XfFallbackInfo* info)
{
    (void)mat; (void)info;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_AskFallback(XfMat mat, XfFallbackInfo* info)
{
    (void)mat; (void)info;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_SetFallbackPolicy(const XfFallbackPolicy* policy)
{
    (void)policy;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfBackend_AskFallbackPolicy(XfFallbackPolicy* policy)
{
    (void)policy;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
