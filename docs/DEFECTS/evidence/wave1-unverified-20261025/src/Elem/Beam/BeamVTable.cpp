/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Elem/Beam/BeamVTable.cpp
 *  模块:   elem（L5） / beam（梁单元族 XF_ELEM_BEAM2 的族能力表与注册）
 *  职责:   梁族的 vtable 槽实现（形函数 / 刚度 / 内力 / 质量）+ 能力位 +
 *          静态描述接线 + 族注册入口
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **本文件是「梁可解」的落点**：契约面（`include/XF/Elem/Beam.h` 的
 *        `XfBeamSection` / `XfBeamModel`）已随 0.3.0 冻结 ⇒ 本文件把它接到
 *        `XfElemVtable` 上 ⇒ `XF_ELEM_BEAM2` **可枚举、可查静态描述、可求解**
 *        （落地裁定 265 ⑤⑥ 说的「可解面未闭合」由此闭合 ⇒ **仍不得**被当作
 *        「梁已实现」：DOF 场族（D-1）与网格单族（D-2）两个依赖缺口未闭合）。
 *      ★ **数值核在 `BeamCore.cpp`**（几何约定 · 局部坐标系 · 刚度 / 质量阵）；
 *        本文件只做**族对外接口**（槽 → 能力表 → 注册）。
 *      ★ **槽的失败语义**（`ElemKernel.h` 的失败矩阵块）：参数非法 ⇒
 *        `XF_BAD_PARAM`；几何上下文与族静态契约不符 ⇒ `XF_ELEM_GEOM_MISMATCH`；
 *        截面 / 材料自相矛盾 ⇒ `XF_INVALID_DATA`；**除 `XF_OVERFLOW` 外一切失败
 *        不写出参**（出参保持调用方原值）。
 *      ★ **族私有上下文 `ctx` 恒为 NULL**：本族**无状态**（截面逐单元给出 ⇒ 同族
 *        多截面共存；材料逐单元经 `matCtx` 给出）⇒ 注册后只读、线程安全。
 *      ★ **能力位**：刚度 / 质量 / 内力三项**不可降级**能力 ⇒ 声明为
 *        `XF_ELEM_CAP_STIFFNESS | XF_ELEM_CAP_MASS | XF_ELEM_CAP_INTERNAL`；
 *        输运 / 输出 / 沙漏 / 锁定 / 厚壳 / 分层等**可降级**能力**不声明**
 *        （缺失是正常的，不是错误）。
 *      ★ **缺口 C（混合族网格）不承诺**：XF 的 DOF 宽度是**每模型单一值** ⇒ 6 DOF/
 *        节点的梁族与 3 DOF/节点的实体族**不可同模**（公共头无场族常量、无多族网格
 *        模型 ⇒ 提案 §9.2 D-1 / D-2 未闭合）⇒ 本族**不**承诺混合族网格的可解性。
 *------------------------------------------------------------------------------
 *  依赖:   elem/beam、elem/elemkernel、mesh/mesh
 *  导出:   XfBeam_Register（族注册入口）、XfBeam_ShapeEval、XfBeam_ShapeGrad、
 *          XfBeam_Stiffness、XfBeam_InternalForce、XfBeam_Mass（族槽实现）
 *  不变量: 注册后 vtable 只读；同一族**只允许注册一次**（重复注册被拒 ⇒ 不覆盖）
 *  线程:   注册期单线程（宿主启动期调用）；求值期无状态、可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `BEAM2-VTABLE-IMPL`：梁的可解面 —— vtable
 *                        注册）
 *============================================================================*/
#include "XF/Elem/Beam.h"
#include "XF/Elem/ElemKernel.h"
#include "XF/Mesh/Mesh.h"

extern "C" {

/// 族内部接口（数值核在 `BeamCore.cpp`）⇒ **应**由层内私有头承载 ⇒ 已登记待裁
int32_t xfBeamBuildMatrix(const XfElemGeom* g, const double* mat, double rho,
                          bool mass, int32_t dofNums, double* out);

/// 形函数槽（轴向线性形状函数；ξ ∈ [−1,1]；分片和恒为 1）
int32_t XfBeam_ShapeEval(void* ctx, const double xi[3], double* n)
{
    (void)ctx;
    if (xi == nullptr || n == nullptr) {
        return XF_BAD_PARAM;
    }
    const double x = xi[0];
    if (!(x >= -1.0) || !(x <= 1.0)) {
        return XF_BAD_PARAM;
    }
    n[0] = 0.5 * (1.0 - x);
    n[1] = 0.5 * (1.0 + x);
    return XF_OK;
}

/// 形函数梯度槽（∂N_a/∂ξ_b，行主序 a 节点 × b 方向；梁只有 ξ 方向）
int32_t XfBeam_ShapeGrad(void* ctx, const double xi[3], double* dn)
{
    (void)ctx;
    if (xi == nullptr || dn == nullptr) {
        return XF_BAD_PARAM;
    }
    const double x = xi[0];
    if (!(x >= -1.0) || !(x <= 1.0)) {
        return XF_BAD_PARAM;
    }
    for (int32_t a = 0; a < 2; ++a) {
        for (int32_t b = 0; b < 3; ++b) {
            dn[a * 3 + b] = 0.0;
        }
    }
    dn[0] = -0.5;
    dn[3] = 0.5;
    return XF_OK;
}

/// 刚度槽（EB / Timoshenko 由截面 `model` 选择；失败**不写** ke）
int32_t XfBeam_Stiffness(void* ctx, const XfElemGeom* g, const void* matCtx,
                          const void* state, double* ke, int32_t dofNums)
{
    (void)ctx;
    (void)state;
    if (matCtx == nullptr || ke == nullptr) {
        return XF_BAD_PARAM;
    }
    const double* mat = static_cast<const double*>(matCtx);   // {E, G}（SI Pa）
    return xfBeamBuildMatrix(g, mat, 0.0, false, dofNums, ke);
}

/// 内力槽（**常量**贡献：冻结契约无位移入参 ⇒ 本族给零向量）
int32_t XfBeam_InternalForce(void* ctx, const XfElemGeom* g, const void* matCtx,
                             const void* state, double* fe, int32_t dofNums)
{
    (void)ctx;
    (void)matCtx;
    (void)state;
    if (g == nullptr || fe == nullptr || dofNums != 12) {
        return XF_BAD_PARAM;
    }
    if (g->nodeNums != 2 || g->dofPerNode != 6) {
        return XF_ELEM_GEOM_MISMATCH;
    }
    for (int32_t i = 0; i < dofNums; ++i) {
        fe[i] = 0.0;
    }
    return XF_OK;
}

/// 质量槽（一致质量阵；旋转自由度**必须**有惯性项 ⇒ θx 项用 J）
int32_t XfBeam_Mass(void* ctx, const XfElemGeom* g, double rho, double* me,
                     int32_t dofNums)
{
    (void)ctx;
    if (me == nullptr) {
        return XF_BAD_PARAM;
    }
    return xfBeamBuildMatrix(g, nullptr, rho, true, dofNums, me);
}

/// 族静态描述（取自 L3 权威静态表 ⇒ 不复制 ⇒ 不漂移）
const XfElemInfo& XfBeam_Info()
{
    static const XfElemInfo s_info = []() {
        XfElemInfo tmp{};
        (void)XfElem_AskInfo(XF_ELEM_BEAM2, &tmp);
        return tmp;
    }();
    return s_info;
}

/// 族注册入口（**公共头无此声明** ⇒ 已登记待裁；宿主须自行调用一次）
XfStatus XfBeam_Register(void)
{
    const XfElemInfo& info = XfBeam_Info();
    if (info.elemType != XF_ELEM_BEAM2 || info.nodeNums != 2) {
        return XF_BAD_PARAM;   // L3 静态表缺 BEAM2 行 ⇒ 不可注册（诚实失败）
    }
    static const XfElemCaps s_caps = {
        XF_ELEM_CAP_STIFFNESS | XF_ELEM_CAP_MASS | XF_ELEM_CAP_INTERNAL};
    XfElemVtable vt{};
    vt.structSize = static_cast<int32_t>(sizeof(XfElemVtable));
    vt.type = XF_ELEM_BEAM2;
    vt.version = XF_ELEM_VTABLE_VERSION;
    vt.info = &info;
    vt.caps = &s_caps;
    vt.ctx = nullptr;
    vt.shapeEval = XfBeam_ShapeEval;
    vt.shapeGrad = XfBeam_ShapeGrad;
    vt.stiffness = XfBeam_Stiffness;
    vt.internalForce = XfBeam_InternalForce;
    vt.mass = XfBeam_Mass;
    return XfElem_Register(&vt);
}

}  // extern "C"
