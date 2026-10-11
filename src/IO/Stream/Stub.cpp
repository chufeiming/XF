/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/IO/Stream/Stub.cpp
 *  模块:   io（L12 数据交换） / stream（桩实现）
 *  职责:   骨架期桩实现：实现  Stream.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Stream.h 的全部 9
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
 *  依赖:   io/stream、core/diag（include/XF/IO/Stream.h）
 *  导出:   XfStream_Register、XfStream_Open、XfStream_Read、XfStream_Write、XfStream_Seek、
 *          XfStream_Tell、XfStream_Close、XfStream_AskLimits、XfStream_SetLimits
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 9 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/IO/Stream.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfStream_Register(const XfStreamVtable* vt)
{
    (void)vt;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_Open(const char* path, XfStreamOp op, XfStreamHandle* stream)
{
    (void)path; (void)op; (void)stream;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_Read(XfStreamHandle stream, void* buf, int64_t size, int64_t* got)
{
    (void)stream; (void)buf; (void)size; (void)got;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_Write(XfStreamHandle stream, const void* buf, int64_t size, int64_t* put)
{
    (void)stream; (void)buf; (void)size; (void)put;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_Seek(XfStreamHandle stream, int64_t off, int32_t whence, int64_t* pos)
{
    (void)stream; (void)off; (void)whence; (void)pos;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_Tell(XfStreamHandle stream, int64_t* pos)
{
    (void)stream; (void)pos;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_Close(XfStreamHandle stream)
{
    (void)stream;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_AskLimits(XfStreamLimits* limits)
{
    (void)limits;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfStream_SetLimits(const XfStreamLimits* limits)
{
    (void)limits;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
