/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Math/TestPredicate.cpp
 *  模块:   tests / unit / math / predicate
 *  职责:   精确谓词族单元测试：自检 + 负路径 + 确定性
 *          （`txt/XF/16_测试与验证方法学.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本测试的核心不是"跑通不崩"，而是"能不能证明精确"**。因此：
 *      ① 主证据来自 `XfPred_SelfTest` 内部的 `__int128` 精确算术对拍；
 *      ② 每条负路径都必须覆盖（空指针 / 非有限值）；
 *      ③ 确定性用逐位比较，不用容差。
 *
 *      **不使用 `gen_stub.py` 生成的桩**：本文件与 `src/Math/Predicate.cpp`
 *      一一对应，桩已删除（见 `src/CMakeLists.txt`）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h、xf/math/predicate.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（W1-O800 实现批次：L1 数学落地）
 *============================================================================*/
#include "XF/Math/Predicate.h"

#include "Assert.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace {

/// 自检（精确性主证据）
void CaseSelfTest()
{
    int32_t bad = -1;
    int32_t maxElen = -1;
    XF_ASSERT_OK(XfPred_SelfTest(20261012, &bad, &maxElen));
    XF_ASSERT_EQ(bad, 0);                 // 非 0 即实现有缺陷
    XF_ASSERT_GT(maxElen, 0);
    XF_ASSERT_LE(maxElen, XF_PRED_EXPANSION_MAX);

    // 同一 seed 必须得同一结果（可复现 ⇒ 确定性）
    int32_t bad2 = -1, maxElen2 = -1;
    XF_ASSERT_OK(XfPred_SelfTest(20261012, &bad2, &maxElen2));
    XF_ASSERT_EQ(bad2, bad);
    XF_ASSERT_EQ(maxElen2, maxElen);
}

/// 已知解析例：非退化三角形的绕向
void CaseOrient2DBasic()
{
    const double a[2] = {0.0, 0.0};
    const double b[2] = {1.0, 0.0};
    const double c[2] = {0.0, 1.0};
    int32_t s = XF_PRED_ZERO;
    XF_ASSERT_OK(XfPred_Orient2D(a, b, c, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);         // 逆时针

    // ⚠ (0,0)→(1,0)→(1,1) 是**逆时针**（先右后上 = 左转），故应为 +1。
    //   初版把它当作顺时针断言 NEG，是**测试期望写错**——它比"实现算错"更危险，
    //   因为它会把一次正确修正逼成"改实现去迎合错测试"。
    const double d[2] = {1.0, 1.0};
    XF_ASSERT_OK(XfPred_Orient2D(a, b, d, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);

    // 真正的顺时针：先右后下
    const double cw[2] = {1.0, -1.0};
    XF_ASSERT_OK(XfPred_Orient2D(a, b, cw, &s));
    XF_ASSERT_EQ(s, XF_PRED_NEG);

    // 精确共线 → 0
    const double e[2] = {2.0, 0.0};
    XF_ASSERT_OK(XfPred_Orient2D(a, b, e, &s));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);
}

/// 负路径：空指针与非有限值（契约：返回 XF_BAD_PARAM 且**不写**出参）
void CaseNegative()
{
    int32_t sentinel = 0x5A5A;
    const double a[2] = {0.0, 0.0};

    XF_ASSERT_ST(XfPred_Orient2D(nullptr, a, a, &sentinel), XF_BAD_PARAM);
    XF_ASSERT_EQ(sentinel, 0x5A5A);       // 出参未被触碰

    XF_ASSERT_ST(XfPred_Orient2D(a, a, a, nullptr), XF_BAD_PARAM);

    const double nan2[2] = {std::numeric_limits<double>::quiet_NaN(), 0.0};
    XF_ASSERT_ST(XfPred_Orient2D(nan2, a, a, &sentinel), XF_BAD_PARAM);
    XF_ASSERT_EQ(sentinel, 0x5A5A);

    const double inf2[2] = {std::numeric_limits<double>::infinity(), 0.0};
    XF_ASSERT_ST(XfPred_Orient2D(a, inf2, a, &sentinel), XF_BAD_PARAM);
    XF_ASSERT_EQ(sentinel, 0x5A5A);

    const double a3[3] = {0.0, 0.0, 0.0};
    const double nan3[3] = {0.0, 0.0, std::numeric_limits<double>::quiet_NaN()};
    XF_ASSERT_ST(XfPred_Orient3D(nan3, a3, a3, a3, &sentinel), XF_BAD_PARAM);
    XF_ASSERT_EQ(sentinel, 0x5A5A);
}

/// 确定性：同一输入 200 次逐位相同
void CaseDeterminism()
{
    const double a[3] = {1.0, 2.0, 3.0};
    const double b[3] = {1.0 + 1e-13, 2.0, 3.0};
    const double c[3] = {0.0, 1.0, 0.0};
    const double d[3] = {1e-13, 1.0, 1e-13};

    int32_t ref = XF_PRED_ZERO;
    XF_ASSERT_OK(XfPred_Orient3D(a, b, c, d, &ref));
    for (int k = 0; k < 200; ++k) {
        int32_t s = XF_PRED_ZERO;
        XF_ASSERT_OK(XfPred_Orient3D(a, b, c, d, &s));
        XF_ASSERT_EQ(s, ref);
    }
}

/// 四面体体积与高宽比：正四面体应为已知值
void CaseVolumeSign()
{
    // 单位正四面体：三顶点为基，第四点在 (1,1,1)
    const double a[3] = {0.0, 0.0, 0.0};
    const double b[3] = {1.0, 0.0, 0.0};
    const double c[3] = {0.0, 1.0, 0.0};
    const double d[3] = {0.0, 0.0, 1.0};
    double vol6 = 0.0, hmin = 0.0;
    XF_ASSERT_OK(XfPred_VolumeSign(a, b, c, d, &vol6, &hmin));
    XF_ASSERT_NEAR(vol6, 1.0, 1e-14);     // |(1,0,0)·((0,1,0)×(0,0,1))| = 1
    XF_ASSERT_GT(hmin, 0.0);
    XF_ASSERT_LE(hmin, 1.0);

    // 交换两个顶点 ⇒ 符号翻转（体积绝对值不变）
    double vol6b = 0.0, hminb = 0.0;
    XF_ASSERT_OK(XfPred_VolumeSign(a, c, b, d, &vol6b, &hminb));
    XF_ASSERT_NEAR(vol6b, -1.0, 1e-14);
    XF_ASSERT_NEAR(hminb, hmin, 1e-14);

    // 退化：四点共面 ⇒ vol6 精确为 0
    const double e[3] = {1.0, 1.0, 0.0};
    double vol6c = 1.0, hminc = 1.0;
    XF_ASSERT_OK(XfPred_VolumeSign(a, b, c, e, &vol6c, &hminc));
    XF_ASSERT_NEAR(vol6c, 0.0, 1e-15);
    XF_ASSERT_NEAR(hminc, 0.0, 1e-15);
}

/// 共面判定：带容差入口
void CaseCoplanar()
{
    const double a[3] = {0.0, 0.0, 0.0};
    const double b[3] = {1.0, 0.0, 0.0};
    const double c[3] = {0.0, 1.0, 0.0};
    const double d[3] = {0.2, 0.3, 0.0};      // 精确共面
    int32_t s = XF_PRED_POS;
    double dev = -1.0;
    XF_ASSERT_OK(XfPred_Coplanar3D(a, b, c, d, 1e-9, &s, &dev));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);
    XF_ASSERT_NEAR(dev, 0.0, 1e-15);

    const double e[3] = {0.2, 0.3, 1e-6};    // 面外 1e-6，仍在 1e-5 容差内
    XF_ASSERT_OK(XfPred_Coplanar3D(a, b, c, e, 1e-5, &s, &dev));
    XF_ASSERT_EQ(s, XF_PRED_POS);
    XF_ASSERT_NEAR(dev, 1e-6, 1e-15);

    // 容差非有限 ⇒ XF_OVERFLOW，但契约要求**仍写 devMax**
    dev = -1.0;
    XF_ASSERT_ST(XfPred_Coplanar3D(a, b, c, e,
             std::numeric_limits<double>::quiet_NaN(), &s, &dev),
             XF_OVERFLOW);
    XF_ASSERT_GT(dev, 0.0);
}

/// 批量定向：输出顺序必须与输入一致
void CaseOrientArray()
{
    const double pts[9] = {
        0.0, 0.0, 0.0,
        1.0, 0.0, 0.0,
        0.0, 1.0, 0.0
    };
    const int32_t tris[3] = {0, 1, 2};
    int32_t signs[1] = {XF_PRED_ZERO};
    XF_ASSERT_OK(XfPred_Orient3DArray(pts, tris, 1, signs));
    XF_ASSERT_EQ(signs[0], XF_PRED_POS);

    XF_ASSERT_ST(XfPred_Orient3DArray(pts, tris, 0, signs), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPred_Orient3DArray(nullptr, tris, 1, signs), XF_BAD_PARAM);
    const int32_t badTris[3] = {-1, 1, 2};
    XF_ASSERT_ST(XfPred_Orient3DArray(pts, badTris, 1, signs), XF_BAD_PARAM);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L1 数学 / 精确谓词 ===\n");
    CaseSelfTest();
    CaseOrient2DBasic();
    CaseNegative();
    CaseDeterminism();
    CaseVolumeSign();
    CaseCoplanar();
    CaseOrientArray();
    XfTest::Report("Unit/Math/Predicate");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
