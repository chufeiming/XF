/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Math/Value/Stub.cpp
 *  模块:   math（L1 数学内核） / value（桩实现）
 *  职责:   骨架期桩实现：实现  Value.h  全部入口，恒返回  XF_NOT_IMPLEMENTED  且不写出参
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件实现 Value.h 的全部 6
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
 *  依赖:   math/value、core/diag（include/XF/Math/Value.h）
 *  导出:   XfScalar_IsFinite、XfTol_Defaults、XfTol_Resolve、XfTol_LocalScale、XfTol_Derive、
 *          XfUnit_Convert
 *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**
 *  线程:   immutable（桩期无状态）
 *------------------------------------------------------------------------------
 *  生成:   tools/gen_stub.py（自动生成，rev1；**请勿手改**）
 *          改动入口请改公共头后重跑生成器，或改生成器本身
 *  变更:
 *      2026-10-12  rev1  自动生成（覆盖 6 个入口）
 *============================================================================*/
// XF_STUB_GENERATED 1 —— 哨兵行：`gen_stub.py --check` 据本行区分「生成的桩」与「真实实现」。**勿删**。
#include "XF/Math/Value.h"
#include "XF/Core/Diag.h"

extern "C" {

int32_t XfScalar_IsFinite(double v)
{
    (void)v;
    return 0;
}

XfStatus XfTol_Defaults(XfTolSet* tol)
{
    (void)tol;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTol_Resolve(const XfTolSet* tol, double charLen, double* out)
{
    (void)tol; (void)charLen; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTol_LocalScale(const double* elemScale, int32_t n, double fallback, double* out)
{
    (void)elemScale; (void)n; (void)fallback; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfTol_Derive(const XfTolSet* parent, double charLen, XfTolSet* out)
{
    (void)parent; (void)charLen; (void)out;
    return XF_NOT_IMPLEMENTED;
}

XfStatus XfUnit_Convert(int32_t from, int32_t to, int32_t dim, double value, double* out)
{
    (void)from; (void)to; (void)dim; (void)value; (void)out;
    return XF_NOT_IMPLEMENTED;
}

}  // extern "C"
