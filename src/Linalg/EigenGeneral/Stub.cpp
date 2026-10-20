/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/EigenGeneral/Stub.cpp
 *  模块:   linalg（L2 线代） / eigengeneral（桩实现）
 *  职责:   骨架期桩实现：实现  EigenGeneral.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 EigenGeneral.h 的全部 5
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
 *  依赖:   linalg/eigengeneral、core/diag（include/XF/Linalg/EigenGeneral.h）
 *  导出:   XfEigenGeneral_Create、XfEigenGeneral_Solve、XfEigenGeneral_AskModes、
 *          XfEigenGeneral_AskVectors、XfEigenGeneral_AskReport
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 5 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Linalg/EigenGeneral.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfEigenGeneral_Create(XfArena* arena, const XfEigenGeneralOpts* opts, XfEigenGeneral** eigen)
{
    (void)arena; (void)opts; (void)eigen;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigenGeneral_Solve(XfMat a, XfMat b, const XfEigenGeneral* eigen)
{
    (void)a; (void)b; (void)eigen;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigenGeneral_AskModes(const XfEigenGeneral* eigen, const XfEigenGeneralMode** modes, int32_t* count)
{
    (void)eigen; (void)modes; (void)count;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigenGeneral_AskVectors(const XfEigenGeneral* eigen, const XfScalar** realVec, int64_t* rows)
{
    (void)eigen; (void)realVec; (void)rows;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfEigenGeneral_AskReport(const XfEigenGeneral* eigen, XfEigenGeneralReport* report)
{
    (void)eigen; (void)report;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
