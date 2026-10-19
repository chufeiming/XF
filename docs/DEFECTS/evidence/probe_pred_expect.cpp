/*==============================================================================
 *  XF — 负责人独立探针（不采信组员自述，只用实现 + 独立 oracle 对拍）
 *------------------------------------------------------------------------------
 *  文件:   build/probe_pred_expect.cpp
 *  职责:   打印 TestMath.cpp:294/333/336 三处**实现实际返回的符号**，
 *          供与 build/oracle_pred_fix.py（精确有理数）逐项对拍
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **只打印、不判定**：判定由 oracle 做出，本探针只提供"实现实际做了什么"
 *      这一列证据。两者不一致 = 实现缺陷；一致 = 断言的期望需要裁定。
 *============================================================================*/
#include "XF/Math/Predicate.h"

#include <cstdio>

namespace {

int32_t Sign(XfStatus st, int32_t s)
{
    if (st != XF_OK) {
        return 99;   // 状态码异常，单独标出
    }
    return s;
}

const char* SignText(int32_t s)
{
    switch (s) {
        case XF_PRED_POS:  return "POS(+1)";
        case XF_PRED_NEG:  return "NEG(-1)";
        case XF_PRED_ZERO: return "ZERO(0)";
        default:           return "ERR";
    }
}

void ProbeInSphere()
{
    const double a3[3] = {0.0, 0.0, 0.0};
    const double b3[3] = {1.0, 0.0, 0.0};
    const double c3[3] = {0.0, 1.0, 0.0};
    const double t3[3] = {0.0, 0.0, 1.0};
    const double inside[3] = {0.25, 0.25, 0.25};
    const double center[3] = {0.5, 0.5, 0.5};
    const double outside[3] = {5.0, 5.0, 5.0};
    int32_t s = 0;

    std::printf("== A) insphere：球心 (0.5,0.5,0.5) 严格在球内（|e-心|^2=0 < r^2=0.75）==\n");
    XfStatus st = XfPred_InSphere(a3, b3, c3, t3, inside, &s);
    std::printf("  inside (0.25^3)      ⇒ %s  (st=%d)\n", SignText(Sign(st, s)), (int)st);
    st = XfPred_InSphere(a3, b3, c3, t3, center, &s);
    std::printf("  center (0.5^3)       ⇒ %s  (st=%d)   ← TestMath.cpp:294 期望 ZERO\n",
                SignText(Sign(st, s)), (int)st);
    st = XfPred_InSphere(a3, b3, c3, t3, outside, &s);
    std::printf("  outside (5^3)        ⇒ %s  (st=%d)\n", SignText(Sign(st, s)), (int)st);
}

void ProbeOrient3D(bool repaired)
{
    const double a3[3] = {1048576.0, 2097152.0, 3145728.0};
    const double b3[3] = {1048576.0 + 4194304.0, 2097152.0 + 4194305.0, 3145728.0 + 1.0};
    const double cx = repaired ? (1048576.0 + 2.0 * 4194304.0 + 1.0)
                               : (1048576.0 + 2.0 * 4194304.0);
    const double c3[3] = {cx, 2097152.0 + 2.0 * 4194305.0, 3145728.0 + 2.0};
    const double d3[3] = {a3[0] + 3.0 * (b3[0] - a3[0]) + 5.0 * (c3[0] - a3[0]),
                          a3[1] + 3.0 * (b3[1] - a3[1]) + 5.0 * (c3[1] - a3[1]),
                          a3[2] + 3.0 * (b3[2] - a3[2]) + 5.0 * (c3[2] - a3[2])};
    const double e3[3] = {d3[0], d3[1], d3[2] + 1.0};
    const double f3[3] = {d3[0], d3[1], d3[2] - 1.0};
    int32_t s = 0;

    std::printf("== B) orient3D 大坐标四面体（%s）==\n",
                repaired ? "修复数据 c3.x+1" : "现数据 c3.x 原样");
    XfStatus st = XfPred_Orient3D(a3, b3, c3, d3, &s);
    std::printf("  d (精确共面)         ⇒ %s  (st=%d)   ← TestMath.cpp:328 期望 ZERO\n",
                SignText(Sign(st, s)), (int)st);
    st = XfPred_Orient3D(a3, b3, c3, e3, &s);
    std::printf("  e = d+(0,0,1)        ⇒ %s  (st=%d)   ← TestMath.cpp:333 期望 NEG\n",
                SignText(Sign(st, s)), (int)st);
    st = XfPred_Orient3D(a3, b3, c3, f3, &s);
    std::printf("  f = d-(0,0,1)        ⇒ %s  (st=%d)   ← TestMath.cpp:336 期望 POS\n",
                SignText(Sign(st, s)), (int)st);
}

}  // namespace

int main()
{
    ProbeInSphere();
    std::printf("\n");
    ProbeOrient3D(false);
    std::printf("\n");
    ProbeOrient3D(true);
    return 0;
}
