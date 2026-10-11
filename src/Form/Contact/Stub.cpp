/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Form/Contact/Stub.cpp
 *  模块:   form（L7 弱形式） / contact（桩实现）
 *  职责:   骨架期桩实现：实现  Contact.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Contact.h 的全部 8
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
 *  依赖:   form/contact、core/diag（include/XF/Form/Contact.h）
 *  导出:   XfContact_AddPair、XfContact_DeriveStiffness、XfContact_Prepare、XfContact_Assemble、
 *          XfContact_StateScan、XfContact_AskStats、XfContact_Create、XfContact_Destroy
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 8 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Form/Contact.h"
#include "XF/Core/Diag.h"

extern "C" {

XfStatus XfContact_AddPair(XfContact* con, const int64_t* masterFace, int32_t masterNums,
                           const int64_t* slaveFace, int32_t slaveNums)
{
    (void)con; (void)masterFace; (void)masterNums; (void)slaveFace; (void)slaveNums;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfContact_DeriveStiffness(const XfContactStiffnessHint* hint, double* kn, double* kt)
{
    (void)hint; (void)kn; (void)kt;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfContact_Prepare(XfContact* con, const XfContactOpts* opts, int64_t* cand, int64_t* pairs)
{
    (void)con; (void)opts; (void)cand; (void)pairs;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfContact_Assemble(XfContact* con, const XfContactOpts* opts, int32_t dom)
{
    (void)con; (void)opts; (void)dom;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfContact_StateScan(XfContact* con, double* flipRate, int32_t* illegal)
{
    (void)con; (void)flipRate; (void)illegal;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfContact_AskStats(XfContact* con, int64_t* pairNums, int64_t* candNums, double* meanPres,
                            double* areaAct)
{
    (void)con; (void)pairNums; (void)candNums; (void)meanPres; (void)areaAct;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfContact_Create(XfArena* arena, const XfContactOpts* opts, XfContact** con)
{
    (void)arena; (void)opts; (void)con;
    return XF_NOT_IMPLEMENTED;
}

void XfContact_Destroy(XfContact* con)
{
    (void)con;
    // void 入口：桩期无对象可释放，空操作
}

}  // extern "C"
