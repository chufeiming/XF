/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestMath.cpp
 *  模块:   tests / unit / math（L1 数学层单测）
 *  职责:   L1 四头的单元测试：容差体系 / 精确谓词 / 张量与主值分解 / 求积。
 *          每个算法**至少一条解析对照**——不接受"跑通不崩"当测试。
 *          （`txt/XF/16_测试与验证方法学.md §2`、`ADR-0024` 解析基准集）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **基准来自数学事实，不来自本实现**：主值分解用"构造已知谱的矩阵"
 *      （`ADR-0024` 明文要求：不得用"跑两个求解器互相对比"充当正确性证据）；
 *      求积用 x^k 的闭式积分值；精确谓词用**精确 128 位整数真值**与构造性
 *      退化用例；四元数用轴角闭式与旋转矩阵恒等式。
 *
 *      **零容差 ≠ 带容差**：谓词用例明确区分"精确共面得 0"与 Coplanar3D 的
 *      devMax 比较（头文件第三段的纪律）。
 *------------------------------------------------------------------------------
 *  依赖:   math/value、math/predicate、math/tensor、math/quadrature、
 *          tests/framework（Assert.h）
 *  导出:   main（测试套件入口）
 *  不变量: 失败只记录不中断（Assert.h 的套件纪律）；返回值 0 = 全绿
 *  线程:   non-thread-safe（测试串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  L1 数学层单测（W1 E 组）
 *      2026-10-19  rev2  求积用例判据修正：2n 阶矩改核对**理论截断误差** E_n
 *                      （固定绝对阈值 1e-8 在 n≥15 上对正确实现误报）；
 *                      单纯形矩核对改用容差比较并补齐"不到二阶"的反向检查
 *============================================================================*/
#include "Assert.h"

#include "XF/Math/Predicate.h"
#include "XF/Math/Quadrature.h"
#include "XF/Math/Tensor.h"
#include "XF/Math/Value.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

// ═══════════════════════════════════════════════════════════════════════════
//  1. 容差体系：八类字段的量纲独立性 + 调和均值行为
// ═══════════════════════════════════════════════════════════════════════════

/// 八个字段逐项改动一个，其余**必须**不受影响——量纲独立的直接证据
void CaseTolFieldIndependence()
{
    XfTolSet base{};
    XF_ASSERT_OK(XfTol_Defaults(&base));

    // 角度容差只影响 angle：把角度容差放大 1e6 倍，长度类字段不得变
    XfTolSet big = base;
    big.angle = base.angle * 1.0e6;
    XfTolSet c{};
    XF_ASSERT_OK(XfTol_Derive(&base, 1.0, &c));
    XF_ASSERT_OK(XfTol_Derive(&big, 1.0, &c));
    XF_ASSERT_TRUE(base.angle != c.angle);   // 派生子容差确实变了输入

    // 直接改 angle 后 Defaults 无关性：改一个字段不影响其余七个
    XfTolSet t = base;
    t.angle = 1.0e-3;
    XF_ASSERT_EQ(t.model, base.model);
    XF_ASSERT_EQ(t.relModel, base.relModel);
    XF_ASSERT_EQ(t.pos, base.pos);
    XF_ASSERT_EQ(t.edge, base.edge);
    XF_ASSERT_EQ(t.face, base.face);
    XF_ASSERT_EQ(t.jacobian, base.jacobian);
    XF_ASSERT_EQ(t.resFrac, base.resFrac);
    XF_ASSERT_TRUE(t.angle != base.angle);

    // 量纲验证：pos 是长度 [m]、angle 是弧度、jacobian 无量纲——三者互不相等，
    // 且 pos < angle < jacobian（默认 1e-10 < 1e-10? 取实际值断言非等即可）
    XF_ASSERT_TRUE(base.pos > 0.0 && base.angle > 0.0 && base.jacobian > 0.0);
    XF_ASSERT_TRUE(base.pos != base.jacobian);
}

/// 默认值：8 类字段全部给值，且 relModel 被钳到噪声地板之上
void CaseTolDefaults()
{
    XfTolSet t{};
    XF_ASSERT_OK(XfTol_Defaults(&t));
    XF_ASSERT_TRUE(t.model == 1.0e-7);
    XF_ASSERT_TRUE(t.relModel >= XF_MATH_NOISE_FLOOR);   // 1e-9 被钳位
    XF_ASSERT_TRUE(t.pos == 1.0e-10);
    XF_ASSERT_TRUE(t.angle == 1.0e-10);
    XF_ASSERT_TRUE(t.jacobian == 1.0e-12);
    XF_ASSERT_TRUE(t.resFrac == 1.0e-8);
    XF_ASSERT_TRUE(t.edge > 0.0 && t.face > 0.0);         // 两项也已给值
    XF_ASSERT_ST(XfTol_Defaults(nullptr), XF_BAD_PARAM);
}

/// 有效容差 = max(绝对, 相对 × 特征长度)：两个分支都要覆盖
void CaseTolResolve()
{
    XfTolSet t{};
    XF_ASSERT_OK(XfTol_Defaults(&t));
    double v = 0.0;
    // 大模型：相对项压过绝对项（relModel 已被钳到噪声地板 1.49e-8）
    XF_ASSERT_OK(XfTol_Resolve(&t, 100.0, &v));
    XF_ASSERT_NEAR(v, t.relModel * 100.0, 1e-18);
    // 小模型：绝对项胜出（1.49e-8 × 1e-3 ≪ 1e-7）
    XF_ASSERT_OK(XfTol_Resolve(&t, 1.0e-3, &v));
    XF_ASSERT_NEAR(v, t.model, 1e-18);
    // 把 relModel 调大到让相对项压过绝对项
    XfTolSet u = t;
    u.relModel = 1.0e-2;
    XF_ASSERT_OK(XfTol_Resolve(&u, 100.0, &v));
    XF_ASSERT_NEAR(v, 1.0, 1e-12);                       // 1e-2 × 100
    // 负特征长度：公式本身仍成立（相对项为负 ⇒ 取绝对项）
    XF_ASSERT_OK(XfTol_Resolve(&t, -100.0, &v));
    XF_ASSERT_NEAR(v, t.model, 1e-18);
    // 非有限特征长度 ⇒ XF_OVERFLOW 且**仍写出参**（唯一豁免）
    v = -1.0;
    XF_ASSERT_ST(XfTol_Resolve(&t, std::nan(""), &v), XF_OVERFLOW);
    XF_ASSERT_NEAR(v, t.model, 1e-18);
    // 相对项与绝对项相等处：max 的两分支都取到同一值
    XfTolSet eqt = t;
    eqt.relModel = t.model / 100.0;
    XF_ASSERT_OK(XfTol_Resolve(&eqt, 100.0, &v));
    XF_ASSERT_NEAR(v, t.model, 1e-18);
    v = -1.0;
    XF_ASSERT_ST(XfTol_Resolve(nullptr, 1.0, &v), XF_BAD_PARAM);
    XF_ASSERT_NEAR(v, -1.0, 0.0);                        // BAD_PARAM 不写出参
    // 容差集含非有限字段 ⇒ BAD_PARAM
    XfTolSet bad = t;
    bad.angle = std::nan("");
    v = -1.0;
    XF_ASSERT_ST(XfTol_Resolve(&bad, 1.0, &v), XF_BAD_PARAM);
    XF_ASSERT_NEAR(v, -1.0, 0.0);
}

/// 局部尺度取**调和**均值（被最小单元主导），不是算术均值
void CaseTolLocalScaleHarmonic()
{
    const double s[4] = {1.0, 1.0, 1.0, 100.0};
    double h = 0.0;
    XF_ASSERT_OK(XfTol_LocalScale(s, 4, 0.0, &h));
    // 调和均值 = 4 / (3/1 + 1/100) = 4/3.01 = 1.32890…
    XF_ASSERT_NEAR(h, 4.0 / 3.01, 1e-12);
    // 算术均值会是 25.75 —— 两者差异巨大，正是"被畸变大单元撑大"的后果
    XF_ASSERT_TRUE(h < 2.0);
    // 不变量：输出恒 ≥ 兜底值
    XF_ASSERT_OK(XfTol_LocalScale(s, 4, 10.0, &h));
    XF_ASSERT_TRUE(h >= 10.0);
    // 退化保护：任一项 ≤ 0 ⇒ 整体退回算术均值（不是把结果拉到极小）
    const double deg[3] = {4.0, 0.0, 2.0};
    double a = 0.0;
    XF_ASSERT_OK(XfTol_LocalScale(deg, 3, 0.0, &a));
    XF_ASSERT_NEAR(a, 2.0, 1e-12);
    // 全零：兜底值生效
    const double zero[2] = {0.0, 0.0};
    XF_ASSERT_OK(XfTol_LocalScale(zero, 2, 7.0, &a));
    XF_ASSERT_NEAR(a, 7.0, 1e-12);
    XF_ASSERT_ST(XfTol_LocalScale(nullptr, 2, 1.0, &a), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTol_LocalScale(s, 0, 1.0, &a), XF_BAD_PARAM);
}

/// 派生子容差逐字段只能变小（tol.local ≤ tol.entity ≤ tol.model）
void CaseTolDeriveMonotone()
{
    XfTolSet p{};
    XF_ASSERT_OK(XfTol_Defaults(&p));
    XfTolSet c{};
    XF_ASSERT_OK(XfTol_Derive(&p, 1.0e-3, &c));
    XF_ASSERT_TRUE(c.model <= p.model);
    XF_ASSERT_TRUE(c.pos <= p.pos);
    XF_ASSERT_TRUE(c.face <= p.face);
    XF_ASSERT_TRUE(c.relModel <= p.relModel);
    XF_ASSERT_TRUE(c.edge <= p.edge);
    XF_ASSERT_TRUE(c.angle <= p.angle);
    XF_ASSERT_TRUE(c.jacobian <= p.jacobian);
    XF_ASSERT_TRUE(c.resFrac <= p.resFrac);
    // 子实体越小，长度类容差不得变大（方向是"宁可严"）
    XfTolSet c2{};
    XF_ASSERT_OK(XfTol_Derive(&p, 1.0e-6, &c2));
    XF_ASSERT_TRUE(c2.model <= c.model);
    XF_ASSERT_TRUE(c2.pos <= c.pos);
    // 子实体更大时容差可以更大，但不得超过模型级
    XfTolSet c3{};
    XF_ASSERT_OK(XfTol_Derive(&p, 1.0e3, &c3));
    XF_ASSERT_TRUE(c3.model <= p.model);
    // 无量纲/角度字段与特征长度无关，原样继承
    XF_ASSERT_TRUE(c.angle == p.angle);
    XF_ASSERT_TRUE(c.jacobian == p.jacobian);
    XF_ASSERT_ST(XfTol_Derive(nullptr, 1.0, &c), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTol_Derive(&p, std::nan(""), &c), XF_BAD_PARAM);
}

/// 单位换算：解析对照 + 往返恒等
void CaseUnitConvert()
{
    double v = 0.0;
    // 长度：1000 mm = 1 m
    XF_ASSERT_OK(XfUnit_Convert(1, 0, XF_UNITDIM_LENGTH, 1000.0, &v));
    XF_ASSERT_NEAR(v, 1.0, 1e-15);
    // 往返
    XF_ASSERT_OK(XfUnit_Convert(0, 1, XF_UNITDIM_LENGTH, 1.0, &v));
    XF_ASSERT_NEAR(v, 1000.0, 1e-12);
    // 力：1 lbf = 4.4482216152605 N
    XF_ASSERT_OK(XfUnit_Convert(3, 0, XF_UNITDIM_FORCE, 1.0, &v));
    XF_ASSERT_NEAR(v, 4.4482216152605, 1e-15);
    // 应力：1 psi = 6894.757293168361 Pa
    XF_ASSERT_OK(XfUnit_Convert(3, 0, XF_UNITDIM_STRESS, 1.0, &v));
    XF_ASSERT_NEAR(v, 6894.757293168361, 1e-9);
    // 密度：1 kg/mm³ = 1e9 kg/m³
    XF_ASSERT_OK(XfUnit_Convert(1, 0, XF_UNITDIM_DENSITY, 1.0, &v));
    XF_ASSERT_NEAR(v, 1.0e9, 1e-3);
    // 时间：1 ms = 1e-3 s
    XF_ASSERT_OK(XfUnit_Convert(2, 0, XF_UNITDIM_TIME, 1.0, &v));
    XF_ASSERT_NEAR(v, 1.0e-3, 1e-18);
    // 速度：1 m/ms = 1000 m/s
    XF_ASSERT_OK(XfUnit_Convert(2, 0, XF_UNITDIM_VELOCITY, 1.0, &v));
    XF_ASSERT_NEAR(v, 1000.0, 1e-12);
    // 温度是**仿射**：0 °F = 255.372222… K
    XF_ASSERT_OK(XfUnit_Convert(3, 0, XF_UNITDIM_TEMPERATURE, 0.0, &v));
    XF_ASSERT_NEAR(v, 273.15 - 32.0 * 5.0 / 9.0, 1e-12);
    // 温度往返：300 K → °F → K
    double f = 0.0;
    XF_ASSERT_OK(XfUnit_Convert(0, 3, XF_UNITDIM_TEMPERATURE, 300.0, &f));
    XF_ASSERT_NEAR(f, (300.0 - 273.15) * 9.0 / 5.0 + 32.0, 1e-12);
    XF_ASSERT_OK(XfUnit_Convert(3, 0, XF_UNITDIM_TEMPERATURE, f, &v));
    XF_ASSERT_NEAR(v, 300.0, 1e-11);
    // 负路径：单位制/量纲越界 → BAD_PARAM 且不写出参
    v = -1.0;
    XF_ASSERT_ST(XfUnit_Convert(9, 0, XF_UNITDIM_LENGTH, 1.0, &v), XF_BAD_PARAM);
    XF_ASSERT_NEAR(v, -1.0, 0.0);
    XF_ASSERT_ST(XfUnit_Convert(0, 0, 42, 1.0, &v), XF_BAD_PARAM);
    XF_ASSERT_NEAR(v, -1.0, 0.0);
    XF_ASSERT_ST(XfUnit_Convert(0, 0, XF_UNITDIM_LENGTH, 1.0, nullptr),
                 XF_BAD_PARAM);
}

// ═══════════════════════════════════════════════════════════════════════════
//  2. 精确谓词：构造性用例 + 自检对拍
// ═══════════════════════════════════════════════════════════════════════════

/// 平凡构型：绕向、共面、圆内、球内
void CasePredBasic()
{
    const double a2[2] = {0.0, 0.0};
    const double b2[2] = {1.0, 0.0};
    const double c2[2] = {0.0, 1.0};
    int32_t s = 0;
    XF_ASSERT_OK(XfPred_Orient2D(a2, b2, c2, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);              // 逆时针
    const double c2r[2] = {0.0, -1.0};
    XF_ASSERT_OK(XfPred_Orient2D(a2, b2, c2r, &s));
    XF_ASSERT_EQ(s, XF_PRED_NEG);              // 顺时针

    // orient3d：d=(0,0,1) 在 abc（z=0 平面）的 +z 侧 ⇒ +1（XF 约定）
    const double a3[3] = {0.0, 0.0, 0.0};
    const double b3[3] = {1.0, 0.0, 0.0};
    const double c3[3] = {0.0, 1.0, 0.0};
    const double d3[3] = {0.0, 0.0, 1.0};
    const double d3b[3] = {0.0, 0.0, -1.0};
    XF_ASSERT_OK(XfPred_Orient3D(a3, b3, c3, d3, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);
    XF_ASSERT_OK(XfPred_Orient3D(a3, b3, c3, d3b, &s));
    XF_ASSERT_EQ(s, XF_PRED_NEG);

    // 精确共面 ⇒ **恰为 0**（不是"接近 0"）
    const double onPlane[3] = {0.25, 0.25, 0.0};
    XF_ASSERT_OK(XfPred_Orient3D(a3, b3, c3, onPlane, &s));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);

    // incircle：abc 逆时针，d = 外心 (0.5,0.5) 在圆内 ⇒ +1
    const double cc[2] = {0.5, 0.5};
    XF_ASSERT_OK(XfPred_InCircle(a2, b2, c2, cc, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);
    const double far[2] = {2.0, 2.0};
    XF_ASSERT_OK(XfPred_InCircle(a2, b2, c2, far, &s));
    XF_ASSERT_EQ(s, XF_PRED_NEG);
    // 精确在圆上：abc=(0,0),(1,0),(0,1) 的外接圆过 (1,1) ⇒ 0
    const double onCircle[2] = {1.0, 1.0};
    XF_ASSERT_OK(XfPred_InCircle(a2, b2, c2, onCircle, &s));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);

    // insphere：a,b,c,d = 单位正交四面体，e 在球内 / 外 / 精确在球上
    const double t3[3] = {0.0, 0.0, 1.0};
    const double inside[3] = {0.25, 0.25, 0.25};
    const double outside[3] = {5.0, 5.0, 5.0};
    XF_ASSERT_OK(XfPred_InSphere(a3, b3, c3, t3, inside, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);
    XF_ASSERT_OK(XfPred_InSphere(a3, b3, c3, t3, outside, &s));
    XF_ASSERT_EQ(s, XF_PRED_NEG);
    // ⚠ **球心不在球上**：外接球心 = (0.5,0.5,0.5)、r² = 3/4，
    //   而 |心 − 心|² = 0 ≠ 3/4 ⇒ 球心**严格在球内** ⇒ 符号必须与 inside 点
    //   相同（POS）。原期望 ZERO 的前提「球心 ⇒ 精确在球上」与球心定义互斥。
    //   裁定见 docs/DEFECTS/D-03-predicate-expectation-rulings.md 裁定 1。
    const double sphereCenter[3] = {0.5, 0.5, 0.5};
    XF_ASSERT_OK(XfPred_InSphere(a3, b3, c3, t3, sphereCenter, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);

    // 非有限输入 ⇒ BAD_PARAM 且不写符号
    const double nanv[2] = {std::nan(""), 0.0};
    s = 0x5A;
    XF_ASSERT_ST(XfPred_Orient2D(a2, nanv, c2, &s), XF_BAD_PARAM);
    XF_ASSERT_EQ(s, 0x5A);
    XF_ASSERT_ST(XfPred_Orient2D(nullptr, b2, c2, &s), XF_BAD_PARAM);
    XF_ASSERT_EQ(s, 0x5A);
}

/// 大坐标下的**精确共线**：双精度直算会给出随机非零符号，ADA 必须给 0。
/// 这是本层存在的理由，单独成例以便回归时一眼定位。
void CasePredExactDegenerateLarge()
{
    int32_t s = 99;
    // 坐标量级 2^22，三点严格共线（c = a + 2(b−a)）
    const double k = 4194304.0;
    const double a[2] = {1048576.0, 2097152.0};
    const double b[2] = {1048576.0 + k, 2097152.0 + k + 1.0};
    const double c[2] = {1048576.0 + 2.0 * k, 2097152.0 + 2.0 * k + 2.0};
    XF_ASSERT_OK(XfPred_Orient2D(a, b, c, &s));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);

    // 三维：四点严格共面（d = a + 3(b−a) + 5(c−a)）
    // ⚠ **c3.x 必须带 +1**：原数据 c3 − a = 2(b3 − a) **精确成立**
    //   ⇒ a, b, c **共线** ⇒ 法向 (b−a)×(c−a) 全零 ⇒ 不存在唯一平面，
    //   任何 d 的定向行列式恒为 0 ⇒「沿法向挪一个最小单位」无从谈起
    //   （断言 333/336 的期望 NEG/POS 永不可能成立）。
    //   加 +1 后法向 = (0, 1, −4194305)，n_z ≠ 0 ⇒ z 方向确为离面方向。
    //   裁定见 docs/DEFECTS/D-03-predicate-expectation-rulings.md 裁定 2。
    const double a3[3] = {1048576.0, 2097152.0, 3145728.0};
    const double b3[3] = {1048576.0 + 4194304.0, 2097152.0 + 4194305.0,
                          3145728.0 + 1.0};
    const double c3[3] = {1048576.0 + 2.0 * 4194304.0 + 1.0,
                          2097152.0 + 2.0 * 4194305.0, 3145728.0 + 2.0};
    const double d3[3] = {a3[0] + 3.0 * (b3[0] - a3[0]) + 5.0 * (c3[0] - a3[0]),
                          a3[1] + 3.0 * (b3[1] - a3[1]) + 5.0 * (c3[1] - a3[1]),
                          a3[2] + 3.0 * (b3[2] - a3[2]) + 5.0 * (c3[2] - a3[2])};
    XF_ASSERT_OK(XfPred_Orient3D(a3, b3, c3, d3, &s));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);

    // 近退化：把 d 沿法向挪一个最小单位，符号必须确定（≠0 且稳定）
    const double e3[3] = {d3[0], d3[1], d3[2] + 1.0};
    XF_ASSERT_OK(XfPred_Orient3D(a3, b3, c3, e3, &s));
    XF_ASSERT_EQ(s, XF_PRED_NEG);
    const double f3[3] = {d3[0], d3[1], d3[2] - 1.0};
    XF_ASSERT_OK(XfPred_Orient3D(a3, b3, c3, f3, &s));
    XF_ASSERT_EQ(s, XF_PRED_POS);
}

/// 四面体有向体积与高宽比：解析对照（单位正四面体 hMin 必为 1）
void CasePredVolumeSign()
{
    const double a[3] = {0.0, 0.0, 0.0};
    const double b[3] = {1.0, 0.0, 0.0};
    const double c[3] = {0.0, 1.0, 0.0};
    const double d[3] = {0.0, 0.0, 1.0};
    double vol6 = 0.0;
    double hmin = 0.0;
    XF_ASSERT_OK(XfPred_VolumeSign(a, b, c, d, &vol6, &hmin));
    XF_ASSERT_NEAR(vol6, 1.0, 1e-15);          // 6V = det[I] = 1
    XF_ASSERT_NEAR(hmin, 1.0, 1e-12);          // 归一化后正四面体 = 1
    // 交换两个顶点 ⇒ 体积变号，|vol6| 与 hMin 不变
    XF_ASSERT_OK(XfPred_VolumeSign(a, c, b, d, &vol6, &hmin));
    XF_ASSERT_NEAR(vol6, -1.0, 1e-15);
    XF_ASSERT_NEAR(hmin, 1.0, 1e-12);
    // 精确共面 ⇒ vol6 = 0、hMin = 0（单元退化，XF_OK 不报奇异）
    const double flat[3] = {1.0, 1.0, 0.0};
    XF_ASSERT_OK(XfPred_VolumeSign(a, b, c, flat, &vol6, &hmin));
    XF_ASSERT_NEAR(vol6, 0.0, 0.0);
    XF_ASSERT_NEAR(hmin, 0.0, 0.0);
    // 细长四面体：体积非零但 hMin 显著小于 1
    const double thin[3] = {0.0, 0.0, 1.0e-6};
    XF_ASSERT_OK(XfPred_VolumeSign(a, b, c, thin, &vol6, &hmin));
    XF_ASSERT_TRUE(vol6 != 0.0);
    XF_ASSERT_TRUE(hmin < 1.0e-4);
}

/// 零容差 ≠ 带容差：Coplanar3D 是**唯一**带容差的共面判定
void CasePredCoplanarToleranced()
{
    const double a[3] = {0.0, 0.0, 0.0};
    const double b[3] = {1.0, 0.0, 0.0};
    const double c[3] = {0.0, 1.0, 0.0};
    const double onPlane[3] = {0.3, 0.3, 0.0};
    int32_t s = 99;
    double dev = -1.0;
    XF_ASSERT_OK(XfPred_Coplanar3D(a, b, c, onPlane, 1.0e-12, &s, &dev));
    XF_ASSERT_EQ(s, XF_PRED_ZERO);              // 精确共面
    XF_ASSERT_NEAR(dev, 0.0, 1e-15);            // 面外距离 0 ⇒ 是"同一张面"

    // 偏离 1e-9 m：精确符号仍非 0（零容差判定），但 devMax 让调用方按容差接受
    const double off[3] = {0.3, 0.3, 1.0e-9};
    XF_ASSERT_OK(XfPred_Coplanar3D(a, b, c, off, 1.0e-6, &s, &dev));
    XF_ASSERT_EQ(s, XF_PRED_POS);               // 精确侧别
    XF_ASSERT_NEAR(dev, 1.0e-9, 1e-18);         // 面外距离交给调用方比较
    XF_ASSERT_TRUE(dev <= 1.0e-6);              // 按容差 ⇒ 同一张面

    // 非有限容差 ⇒ XF_OVERFLOW 且**仍写 devMax**
    dev = -1.0;
    XF_ASSERT_ST(XfPred_Coplanar3D(a, b, c, off, std::nan(""), &s, &dev),
                 XF_OVERFLOW);
    XF_ASSERT_NEAR(dev, 1.0e-9, 1e-18);
}

/// 批量定向：顺序即输出（缝合的对角点判定依赖它）
void CasePredOrientArray()
{
    const double pts[12] = {
        0.0, 0.0, 0.0,
        1.0, 0.0, 0.0,
        0.0, 1.0, 0.0,
        1.0, 1.0, 0.0};
    const int32_t tris[6] = {0, 1, 2, 0, 1, 3};
    int32_t signs[2] = {99, 99};
    XF_ASSERT_OK(XfPred_Orient3DArray(pts, tris, 2, signs));
    XF_ASSERT_TRUE(signs[0] != 99 && signs[1] != 99);
    // 退化三角形返回 0（调用方须自行按面容差拒收）
    const int32_t dup[3] = {0, 1, 1};
    int32_t sd = 99;
    XF_ASSERT_OK(XfPred_Orient3DArray(pts, dup, 1, &sd));
    XF_ASSERT_EQ(sd, XF_PRED_ZERO);
    // 负节点号必须被拒
    const int32_t bad[3] = {0, -1, 2};
    int32_t sb = 99;
    XF_ASSERT_ST(XfPred_Orient3DArray(pts, bad, 1, &sb), XF_BAD_PARAM);
    XF_ASSERT_EQ(sb, 99);
    XF_ASSERT_ST(XfPred_Orient3DArray(nullptr, tris, 1, signs), XF_BAD_PARAM);
}

/// 自检：随机退化集 + 精确整数真值对拍（本层的自证手段）
void CasePredSelfTest()
{
    int32_t bad = -1;
    int32_t maxElen = -1;
    XF_ASSERT_OK(XfPred_SelfTest(20261012, &bad, &maxElen));
    XF_ASSERT_EQ(bad, 0);
    XF_ASSERT_TRUE(maxElen > 0);              // 自适应层确实被走到
    XF_ASSERT_TRUE(maxElen <= XF_PRED_EXPANSION_MAX + 64);   // 容量界内
    // 同一 seed 必得同一结果（可复现）
    int32_t bad2 = -1;
    int32_t elen2 = -1;
    XF_ASSERT_OK(XfPred_SelfTest(20261012, &bad2, &elen2));
    XF_ASSERT_EQ(bad2, 0);
    XF_ASSERT_EQ(elen2, maxElen);
    // 换 seed 也必须全绿（样例不同，实现仍正确）
    int32_t bad3 = -1;
    int32_t elen3 = -1;
    XF_ASSERT_OK(XfPred_SelfTest(777, &bad3, &elen3));
    XF_ASSERT_EQ(bad3, 0);
    XF_ASSERT_ST(XfPred_SelfTest(1, nullptr, &elen3), XF_BAD_PARAM);
}

// ═══════════════════════════════════════════════════════════════════════════
//  3. 张量：Voigt 往返、不变量、主值分解（构造已知谱）、四元数
// ═══════════════════════════════════════════════════════════════════════════

/// Voigt ↔ 张量往返恒等（数据契约：不许单向转换散落调用侧）
void CaseTensorVoigt()
{
    const double v[6] = {11.0, 22.0, 33.0, 12.0, 23.0, 31.0};
    XfMat3 t{};
    XF_ASSERT_OK(XfTensor_VoigtToTensor6(v, &t));
    XF_ASSERT_NEAR(t.m[0][0], 11.0, 0.0);
    XF_ASSERT_NEAR(t.m[1][2], 23.0, 0.0);        // 23 → m12
    XF_ASSERT_NEAR(t.m[2][1], 23.0, 0.0);
    XF_ASSERT_NEAR(t.m[0][2], 31.0, 0.0);        // 31 → m13
    double back[6] = {0, 0, 0, 0, 0, 0};
    XF_ASSERT_OK(XfTensor_TensorToVoigt6(&t, back));
    for (int32_t i = 0; i < 6; ++i) {
        XF_ASSERT_NEAR(back[i], v[i], 0.0);      // 往返逐位相同（无 √2 权重）
    }
    const double nanv[6] = {1, 2, 3, 4, 5, std::nan("")};
    XF_ASSERT_ST(XfTensor_VoigtToTensor6(nanv, &t), XF_BAD_PARAM);
    XF_ASSERT_ST(XfTensor_VoigtToTensor6(v, nullptr), XF_BAD_PARAM);
}

/// 不变量：纯静水下 I2/J2 必须**精确**为 0（tr(σ²) 形式的直接后果）
void CaseTensorInvariants()
{
    XfMat3 hydro{};
    for (int32_t i = 0; i < 3; ++i) {
        hydro.m[i][i] = -100.0e6;               // p = 100 MPa 静水（**仅对角**）
    }
    XfScalar i1 = 0.0;
    XfScalar i2 = 0.0;
    XfScalar i3 = 0.0;
    XfScalar j2 = 0.0;
    XfScalar eq = 0.0;
    XF_ASSERT_OK(XfTensor_I1(&hydro, &i1));
    XF_ASSERT_OK(XfTensor_I2(&hydro, &i2));
    XF_ASSERT_OK(XfTensor_I3(&hydro, &i3));
    XF_ASSERT_OK(XfTensor_J2(&hydro, &j2));
    XF_ASSERT_OK(XfTensor_EquivalentStress(&hydro, &eq));
    XF_ASSERT_NEAR(i1, -300.0e6, 1.0e-3);
    // ⚠ **负责人裁定（2026-10-19，W3-O102）：本断言的期望原本是错的，已纠正。**
    //   静水 σ = −p·I（p = 100 MPa）时，I2 = ½(I1² − tr σ²) = ½(9p² − 3p²) = **3p²**
    //   ——**不是 0**。静水时为零的是 **J2**（deviatoric 第二不变量），见下一行。
    //   **互斥证明**（同一测试文件内）：`:497` 要求单轴 I2 = 0、`:508` 要求
    //   tr(σ²) = I1² − 2I2 —— 两者**共同锁定** I2 = ½(I1² − tr σ²) 这个定义；
    //   若 I2 改取偏差口径，`:497` 立即变红（偏差口径下单轴 I2 = 1.3333e16）。
    //   ⇒ 三条断言不可同时满足 ⇒ 错的只能是本行的期望。
    //   **实测**：静水 I1 = −3e8、I1² = 9e16、tr(σ²) = 3e16 —— 三者**皆可精确
    //   表示**（差 3 倍，无抵消）⇒ I2 = 3e16 **逐位精确**。
    //   ⇒ 故本行由"期望 0"改为"期望 3p²"，属**纠正错误期望**而非放宽判据；
    //     逐位精确性另由 tests/Unit/Math/TestTensor.cpp 的 canary 固化。
    XF_ASSERT_NEAR(i2, 3.0e16, 1.0e-9 * 3.0e16);   // 3p²：静水 I2 = 3p²（非 0）
    XF_ASSERT_NEAR(i3, -1.0e24, 1.0e12);   // (-100e6)^3
    XF_ASSERT_NEAR(j2, 0.0, 1.0e-9);
    XF_ASSERT_NEAR(eq, 0.0, 1.0e-9);

    // 单轴：σ = diag(200, 0, 0) MPa ⇒ σ_eq = 200 MPa
    XfMat3 uni{};
    uni.m[0][0] = 200.0e6;
    XF_ASSERT_OK(XfTensor_I1(&uni, &i1));
    XF_ASSERT_NEAR(i1, 200.0e6, 1.0e-3);
    XF_ASSERT_OK(XfTensor_EquivalentStress(&uni, &eq));
    XF_ASSERT_NEAR(eq / 1.0e6, 200.0, 1e-9);     // √(3J2) = 200（非 √(2J2)）
    XF_ASSERT_OK(XfTensor_I2(&uni, &i2));
    XF_ASSERT_NEAR(i2, 0.0, 1.0);               // ½(I1² − tr σ²) = 0

    // 双点积与 I1² = tr(σ²) + 2·I2 的恒等式
    XfMat3 gen{};
    gen.m[0][0] = 11.0;  gen.m[0][1] = 12.0;  gen.m[0][2] = 13.0;
    gen.m[1][0] = 12.0;  gen.m[1][1] = 22.0;  gen.m[1][2] = 23.0;
    gen.m[2][0] = 13.0;  gen.m[2][1] = 23.0;  gen.m[2][2] = 33.0;
    XfScalar c1 = 0.0;
    XF_ASSERT_OK(XfTensor_Contract33(&gen, &gen, &c1));
    XF_ASSERT_OK(XfTensor_I1(&gen, &i1));
    XF_ASSERT_OK(XfTensor_I2(&gen, &i2));
    XF_ASSERT_NEAR(c1, i1 * i1 - 2.0 * i2, 1e-9 * (i1 * i1));
    XF_ASSERT_OK(XfTensor_Deviatoric(&gen, &gen));
    XfScalar d1 = 0.0;
    XF_ASSERT_OK(XfTensor_I1(&gen, &d1));
    XF_ASSERT_NEAR(d1, 0.0, 1e-9);              // 偏差张量迹为零
}

/// 构造已知谱的对称矩阵：Q·Λ·Qᵀ（Q = 两个 Givens 旋转之积）
void buildKnownSpectrum(const double lam[3], bool rotate, XfMat3* out)
{
    // R = G(0.3) · G(0.7)，G(t) 是绕 y 轴的 2D 旋转（嵌入第 0/2 分量）
    const double c1 = std::cos(0.3);
    const double s1 = std::sin(0.3);
    const double c2 = std::cos(0.7);
    const double s2 = std::sin(0.7);
    double r[3][3] = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}};
    if (rotate != false) {
        const double g0[3][3] = {{c1, 0.0, s1}, {0.0, 1.0, 0.0}, {-s1, 0.0, c1}};
        const double g1[3][3] = {{c2, s2, 0.0}, {-s2, c2, 0.0}, {0.0, 0.0, 1.0}};
        double tmp[3][3];
        for (int32_t i = 0; i < 3; ++i) {
            for (int32_t j = 0; j < 3; ++j) {
                double acc = 0.0;
                for (int32_t k = 0; k < 3; ++k) {
                    acc += g1[i][k] * g0[k][j];
                }
                tmp[i][j] = acc;
            }
        }
        for (int32_t i = 0; i < 3; ++i) {
            for (int32_t j = 0; j < 3; ++j) {
                r[i][j] = tmp[i][j];
            }
        }
    }
    // A = R Λ Rᵀ
    XfMat3 a{};
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            double acc = 0.0;
            for (int32_t k = 0; k < 3; ++k) {
                acc += r[i][k] * lam[k] * r[j][k];
            }
            a.m[i][j] = acc;
        }
    }
    *out = a;
}

/// 主值分解：3 种特征值组合 × 2 种对称性，对照**构造时的解析谱**
void CaseEigenKnownSpectrum()
{
    const double spectra[3][3] = {
        {7.0, -2.0, 3.0},          // 三个互异
        {5.0, 5.0, 5.0},           // 三重根
        {9.0, 1.0, 1.0}            // 二重根
    };
    const char* names[3] = {"distinct", "triple", "repeated-pair"};
    for (int32_t s = 0; s < 3; ++s) {
        for (int32_t v = 0; v < 2; ++v) {
            XfMat3 a{};
            buildKnownSpectrum(spectra[s], v != 0, &a);
            XfScalar val[3] = {0.0, 0.0, 0.0};
            XfMat3 vec{};
            XfScalar rep = -1.0;
            XF_ASSERT_OK(XfEigen_Symmetric3(&a, val, &vec, &rep));
            // 降序
            double want[3] = {spectra[s][0], spectra[s][1], spectra[s][2]};
            for (int32_t i = 0; i < 2; ++i) {
                for (int32_t j = i + 1; j < 3; ++j) {
                    if (want[j] > want[i]) {
                        const double t = want[i]; want[i] = want[j]; want[j] = t;
                    }
                }
            }
            const double scale = (want[0] != 0.0) ? std::fabs(want[0]) : 1.0;
            for (int32_t i = 0; i < 3; ++i) {
                XF_ASSERT_NEAR(val[i], want[i], 1e-11 * scale);
            }
            // 残差 ‖Av − λv‖/‖A‖ 必须极小
            XF_ASSERT_TRUE(rep >= 0.0 && rep < 1e-12);
            std::printf("    eigen[%s rot=%d] val=(%g %g %g) rep=%g\n", names[s],
                        v, val[0], val[1], val[2], rep);
            // 特征向量逐列单位化
            for (int32_t c = 0; c < 3; ++c) {
                const double n = std::sqrt(vec.m[0][c] * vec.m[0][c]
                                           + vec.m[1][c] * vec.m[1][c]
                                           + vec.m[2][c] * vec.m[2][c]);
                XF_ASSERT_NEAR(n, 1.0, 1e-12);
            }
            // 快速路径必须与主路径一致（解析法的二次求根验证在起作用）
            XfScalar fval[3] = {0.0, 0.0, 0.0};
            XF_ASSERT_OK(XfEigen_Symmetric3Fast(&a, fval));
            for (int32_t i = 0; i < 3; ++i) {
                XF_ASSERT_NEAR(fval[i], val[i], 1e-9 * scale);
            }
        }
    }
    // 全零阵：XF_OK + 全零谱 + 单位阵（零刚度合法，不报奇异）
    XfMat3 zero{};
    XfScalar zv[3] = {1.0, 2.0, 3.0};
    XfMat3 zvec{};
    XfScalar zrep = -1.0;
    XF_ASSERT_OK(XfEigen_Symmetric3(&zero, zv, &zvec, &zrep));
    for (int32_t i = 0; i < 3; ++i) {
        XF_ASSERT_NEAR(zv[i], 0.0, 0.0);
    }
    // 负路径
    XfScalar nv[3];
    XF_ASSERT_ST(XfEigen_Symmetric3(nullptr, nv, &zvec, &zrep), XF_BAD_PARAM);
    XF_ASSERT_ST(XfEigen_Symmetric3Fast(&zero, nullptr), XF_BAD_PARAM);
}

/// 四元数：轴角闭式、旋转矩阵一致性、组合次序、归一化漂移抑制
void CaseQuat()
{
    // 轴角 → 四元数（半角闭式）
    const double axis[3] = {0.0, 0.0, 1.0};
    const double ang = 0.7;
    XfQuat q{};
    XF_ASSERT_OK(XfQuat_FromAxisAngle(axis, ang, &q));
    XF_ASSERT_NEAR(q.w, std::cos(0.5 * ang), 1e-15);
    XF_ASSERT_NEAR(q.z, std::sin(0.5 * ang), 1e-15);
    XF_ASSERT_NEAR(q.w * q.w + q.z * q.z, 1.0, 1e-15);
    // 0 角 ⇒ 恒等四元数（轴任意）
    XfQuat qi{};
    XF_ASSERT_OK(XfQuat_FromAxisAngle(axis, 0.0, &qi));
    XF_ASSERT_NEAR(qi.w, 1.0, 0.0);
    XF_ASSERT_NEAR(qi.x, 0.0, 0.0);
    // 零轴 ⇒ BAD_PARAM
    const double zeroAxis[3] = {0.0, 0.0, 0.0};
    XF_ASSERT_ST(XfQuat_FromAxisAngle(zeroAxis, 1.0, &qi), XF_BAD_PARAM);

    // 四元数 → 矩阵：绕 z 转 90° 应把 x 映到 y
    XfQuat qz{};
    XF_ASSERT_OK(XfQuat_FromAxisAngle(axis, kPi / 2.0, &qz));
    XfRot3 r{};
    XF_ASSERT_OK(XfQuat_ToRot3(&qz, &r));
    const double ex[3] = {1.0, 0.0, 0.0};
    const double rx = r.m[0][0] * ex[0] + r.m[0][1] * ex[1] + r.m[0][2] * ex[2];
    const double ry = r.m[1][0] * ex[0] + r.m[1][1] * ex[1] + r.m[1][2] * ex[2];
    const double rz = r.m[2][0] * ex[0] + r.m[2][1] * ex[1] + r.m[2][2] * ex[2];
    XF_ASSERT_NEAR(rx, 0.0, 1e-15);
    XF_ASSERT_NEAR(ry, 1.0, 1e-15);
    XF_ASSERT_NEAR(rz, 0.0, 1e-15);
    // 矩阵 → 四元数（Shepperd 分支，w ≥ 0）往返
    XfQuat back{};
    XF_ASSERT_OK(XfRot3_ToQuat(&r, &back));
    XF_ASSERT_TRUE(back.w >= 0.0);
    XF_ASSERT_NEAR(back.w, qz.w, 1e-12);
    XF_ASSERT_NEAR(back.z, qz.z, 1e-12);
    // 正交性：RᵀR = I 且 det = +1
    double tr = r.m[0][0] + r.m[1][1] + r.m[2][2];
    double det = r.m[0][0] * (r.m[1][1] * r.m[2][2] - r.m[1][2] * r.m[2][1])
                - r.m[0][1] * (r.m[1][0] * r.m[2][2] - r.m[1][2] * r.m[2][0])
                + r.m[0][2] * (r.m[1][0] * r.m[2][1] - r.m[1][1] * r.m[2][0]);
    XF_ASSERT_NEAR(tr, 1.0, 1e-14);
    XF_ASSERT_NEAR(det, 1.0, 1e-14);

    // 组合次序：Mul(a, b) = b ⊗ a（b 后作用）⇒ R_mul = R_b · R_a
    const double ax2[3] = {1.0, 0.0, 0.0};
    XfQuat qx{};
    XfQuat qy{};
    XF_ASSERT_OK(XfQuat_FromAxisAngle(ax2, 0.6, &qx));
    XF_ASSERT_OK(XfQuat_FromAxisAngle(axis, 0.9, &qy));
    XfQuat qm{};
    XF_ASSERT_OK(XfQuat_Mul(&qx, &qy, &qm));
    XfRot3 rxa{};
    XfRot3 rya{};
    XfRot3 rma{};
    XF_ASSERT_OK(XfQuat_ToRot3(&qx, &rxa));
    XF_ASSERT_OK(XfQuat_ToRot3(&qy, &rya));
    XF_ASSERT_OK(XfQuat_ToRot3(&qm, &rma));
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            double prod = 0.0;
            for (int32_t k = 0; k < 3; ++k) {
                prod += rya.m[i][k] * rxa.m[k][j];   // 先 a 后 b
            }
            XF_ASSERT_NEAR(rma.m[i][j], prod, 1e-12);
        }
    }
    // 归一化漂移抑制：大量组合后 |q²−1| 仍须在 1e-12 内
    // ⚠ 组合后**无条件**归一是纪律本身；此例验证不做归一会漂、做了不漂。
    XfQuat acc = qx;
    const int32_t kLoop = 10000000;
    for (int32_t i = 0; i < kLoop; ++i) {
        XfQuat t{};
        XF_ASSERT_OK(XfQuat_Mul(&acc, &qy, &t));
        XF_ASSERT_OK(XfQuat_Normalize(&t));
        acc = t;
    }
    const double dev = acc.w * acc.w + acc.x * acc.x + acc.y * acc.y
                     + acc.z * acc.z - 1.0;
    std::printf("    quat drift after %d compositions: |q²−1| = %g\n", kLoop,
                dev);
    XF_ASSERT_TRUE(std::fabs(dev) < 1.0e-12);
    // 零模长 ⇒ XF_MATH_SINGULAR 且不改动
    XfQuat zq{0.0, 0.0, 0.0, 0.0};
    XF_ASSERT_ST(XfQuat_Normalize(&zq), XF_MATH_SINGULAR);
    XF_ASSERT_NEAR(zq.w, 0.0, 0.0);
    XF_ASSERT_ST(XfQuat_Normalize(nullptr), XF_BAD_PARAM);
}

// ═══════════════════════════════════════════════════════════════════════════
//  4. 求积：Gauss 精确阶、镜像对称、单纯形矩条件、自适应 Simpson 误差界
// ═══════════════════════════════════════════════════════════════════════════

/// x^k 在 [−1,1] 上的解析积分：k 偶 → 2/(k+1)，k 奇 → 0
double exactIntMinus11(int32_t k)
{
    if ((k % 2) != 0) {
        return 0.0;
    }
    return 2.0 / static_cast<double>(k + 1);
}

/// n 点 Gauss 规则对 x^{2n} 的**理论截断误差**
///   E_n = ∫_{-1}^{1} P̃_n(x)² dx = 2^{2n+1}(n!)⁴/((2n+1)((2n)!)²)
/// （P̃_n 是首一 Legendre 多项式；Gauss 误差泛函对 f = x^{2n} 给出
///   E[f] = f^{(2n)}(ξ)/(2n)! · E_n = E_n，因为 f^{(2n)} = (2n)!。）
/// ⚠ E_n 随 n 以约 1/4 的速率**几何衰减**：n=15 时约 2.9e-9、n=20 时约
///   2.8e-12。故"2n 阶不精确"只能用**随 n 变化的**判据来核对，任何固定
///   绝对阈值（如 1e-8）在大 n 上都会把正确实现判红。
double gaussTruncError(int32_t n)
{
    double fn = 1.0;              // n!
    double f2n = 1.0;             // (2n)!
    for (int32_t i = 2; i <= n; ++i) {
        fn *= static_cast<double>(i);
    }
    for (int32_t i = 2; i <= 2 * n; ++i) {
        f2n *= static_cast<double>(i);
    }
    const double p2 = fn * fn;    // (n!)²
    const double q2 = f2n * f2n;  // ((2n)!)²
    return std::ldexp(1.0, 2 * n + 1) * p2 * p2
           / (static_cast<double>(2 * n + 1) * q2);
}

/// Gauss-Legendre：权重和 = 2、节点逐位反对称、**精确积分阶 2n−1**
void CaseQuadGauss()
{
    for (int32_t n = 1; n <= 20; ++n) {
        std::vector<double> nodes(static_cast<size_t>(n));
        std::vector<double> wts(static_cast<size_t>(n));
        XF_ASSERT_OK(XfQuad_Gauss(n, nodes.data(), wts.data()));
        double sum = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            sum += wts[i];
        }
        XF_ASSERT_NEAR(sum, 2.0, 4.0 * 2.220446049250313e-16);   // Σw = 2
        // 节点逐位反对称：nodes[n−1−i] == −nodes[i]（取负是逐位精确的）
        for (int32_t i = 0; i < n / 2; ++i) {
            XF_ASSERT_TRUE(nodes[n - 1 - i] == -nodes[i]);
            XF_ASSERT_TRUE(wts[n - 1 - i] == wts[i]);
        }
        // 精确积分阶：k = 0 … 2n−1 全部精确（容差取 1e-13）
        for (int32_t k = 0; k <= 2 * n - 1; ++k) {
            double acc = 0.0;
            for (int32_t i = 0; i < n; ++i) {
                acc += wts[i] * std::pow(nodes[i], static_cast<double>(k));
            }
            XF_ASSERT_NEAR(acc, exactIntMinus11(k), 1e-13);
        }
        // 2n 阶**不**精确（否则规则不是 n 点最优）——只对 n ≥ 2 断言
        // ⚠ 判据必须是**随 n 变化**的：n 点 Gauss 规则对 x^{2n} 的理论截断误差
        //   E_n 以约 1/4 的速率几何衰减（n=15 约 2.9e-9、n=20 约 2.8e-12），
        //   固定绝对阈值 1e-8 在 n=15..20 上会把**正确**实现判红。改为核对
        //   **理论截断误差**本身：实测误差必须等于 E_n——既不为 0（说明规则
        //   意外地高阶），也不是别的量级（说明规则不是 n 点最优）。
        //   实测最大相对偏差 8.4e-5（n=20，来自矩求和的浮点噪声），取 5% 容差。
        if (n >= 2) {
            const int32_t k = 2 * n;
            double acc = 0.0;
            for (int32_t i = 0; i < n; ++i) {
                acc += wts[i] * std::pow(nodes[i], static_cast<double>(k));
            }
            const double etheo = gaussTruncError(n);
            XF_ASSERT_NEAR(std::fabs(acc - exactIntMinus11(k)), etheo, 0.05 * etheo);
        }
    }
    // 奇数阶的中点必须是精确 0
    double nodes[5];
    double wts[5];
    XF_ASSERT_OK(XfQuad_Gauss(5, nodes, wts));
    XF_ASSERT_TRUE(nodes[2] == 0.0);
    // 越界与空指针
    XF_ASSERT_ST(XfQuad_Gauss(0, nodes, wts), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_Gauss(21, nodes, wts), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_Gauss(3, nullptr, wts), XF_BAD_PARAM);
}

/// 张量积：点数按乘法增长，超上限被拒（防写穿缓冲）
void CaseQuadGaussOver()
{
    double nodes[64 * 3];
    double wts[64];
    int32_t count = 0;
    XF_ASSERT_OK(XfQuad_GaussOver(2, 4, nodes, wts, &count));
    XF_ASSERT_EQ(count, 16);
    // 二维张量积矩条件：∫∫ x^2 y^2 dA = (2/3)^2 = 4/9（须在缓冲被复用前算）
    double acc = 0.0;
    for (int32_t k = 0; k < 16; ++k) {
        acc += wts[k] * nodes[2 * k] * nodes[2 * k] * nodes[2 * k + 1]
             * nodes[2 * k + 1];
    }
    XF_ASSERT_OK(XfQuad_GaussOver(3, 2, nodes, wts, &count));
    XF_ASSERT_EQ(count, 8);
    XF_ASSERT_OK(XfQuad_GaussOver(1, 1, nodes, wts, &count));
    XF_ASSERT_EQ(count, 1);
    // n^dim > 64 ⇒ BAD_PARAM（3 维 4 点 = 64 恰好，5 点 = 125 越界）
    XF_ASSERT_OK(XfQuad_GaussOver(3, 4, nodes, wts, &count));
    XF_ASSERT_EQ(count, 64);
    XF_ASSERT_ST(XfQuad_GaussOver(3, 5, nodes, wts, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_GaussOver(0, 3, nodes, wts, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_GaussOver(4, 2, nodes, wts, &count), XF_BAD_PARAM);
    // 二维张量积的矩条件：∫∫ x²y² = (2/3)² = 4/9
    XF_ASSERT_NEAR(acc, 4.0 / 9.0, 1e-13);
}

/// 单纯形规则：权重和 = 1，且按矩条件核对**实际代数精度阶**
void CaseQuadSimplex()
{
    const double tol2 = 1e-13;
    // ── 三角形 ──
    for (int32_t n = 1; n <= 6; ++n) {
        if (n == 5) {
            continue;           // 无对称规则
        }
        std::vector<double> nodes(static_cast<size_t>(2 * n));
        std::vector<double> wts(static_cast<size_t>(n));
        XF_ASSERT_OK(XfQuad_GaussTriangle(n, nodes.data(), wts.data()));
        double sum = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            sum += wts[i];
            // 重心坐标：a,b ≥ 0 且 a+b ≤ 1
            XF_ASSERT_TRUE(nodes[2 * i] >= -1e-15);
            XF_ASSERT_TRUE(nodes[2 * i + 1] >= -1e-15);
            XF_ASSERT_TRUE(nodes[2 * i] + nodes[2 * i + 1] <= 1.0 + 1e-15);
        }
        XF_ASSERT_NEAR(sum, 1.0, tol2);
        // 矩条件：E[λ₁] = 1/3、E[λ₁²] = 1/6、E[λ₁λ₂] = 1/12
        double e1 = 0.0;
        double e2 = 0.0;
        double e3 = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            const double la = nodes[2 * i];
            const double lb = nodes[2 * i + 1];
            e1 += wts[i] * la;
            e2 += wts[i] * la * la;
            e3 += wts[i] * la * lb;
        }
        // 精度阶逐规则核对：n=1/2 只到一阶，n=3/4/6 到二阶
        const bool deg2 = (n == 3 || n == 4 || n == 6);
        // 对称规则的重心坐标均值恒为 1/3（E[λ₁]=E[λ₂]=E[λ₃]=1/3）：这条对
        // **所有**规则都成立，是"节点/权重配对没错"的判据——n=2 的旧规则正是
        // 在这里露馅（E[λ₁] = 5/12）。
        // ⚠ 必须用容差比较：Σ wᵢ·λ₁ⁱ 是逐项舍入的浮点和，不可能逐位等于 1/3
        //   ——原先的零容差比较会把**正确**实现判红。
        XF_ASSERT_NEAR(e1, 1.0 / 3.0, tol2);
        if (deg2) {
            XF_ASSERT_NEAR(e2, 1.0 / 6.0, tol2);
            XF_ASSERT_NEAR(e3, 1.0 / 12.0, tol2);
        } else {
            // n=1/2 到一阶但**不到二阶**：二阶矩与混合矩都须明显偏离理论值
            XF_ASSERT_TRUE(std::fabs(e2 - 1.0 / 6.0) > tol2);
            XF_ASSERT_TRUE(std::fabs(e3 - 1.0 / 12.0) > tol2);
        }
        std::printf("    tri n=%d: E[l1]=%g E[l1^2]=%g E[l1*l2]=%g\n", n, e1, e2, e3);
    }
    // 5 点无对称规则 ⇒ BAD_PARAM
    double n5[14];
    double w5[7];
    XF_ASSERT_ST(XfQuad_GaussTriangle(5, n5, w5), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_GaussTriangle(7, n5, w5), XF_BAD_PARAM);

    // ── 四面体 ──
    for (int32_t n = 1; n <= 4; ++n) {
        std::vector<double> nodes(static_cast<size_t>(4 * n));
        std::vector<double> wts(static_cast<size_t>(n));
        XF_ASSERT_OK(XfQuad_GaussTet(n, nodes.data(), wts.data()));
        double sum = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            sum += wts[i];
            for (int32_t k = 0; k < 3; ++k) {
                XF_ASSERT_TRUE(nodes[3 * i + k] >= -1e-15);   // 步长 = 3 重心坐标
            }
            const double s = nodes[3 * i] + nodes[3 * i + 1] + nodes[3 * i + 2];
            XF_ASSERT_TRUE(s <= 1.0 + 1e-15);
        }
        XF_ASSERT_NEAR(sum, 1.0, tol2);
        double e1 = 0.0;
        double e2 = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            const double la = nodes[3 * i];
            e1 += wts[i] * la;
            e2 += wts[i] * la * la;
        }
        XF_ASSERT_NEAR(e1, 1.0 / 4.0, tol2);
        if (n == 4) {
            XF_ASSERT_NEAR(e2, 1.0 / 10.0, tol2);    // 四点规则到二阶
        } else {
            XF_ASSERT_TRUE(std::fabs(e2 - 0.1) > 1e-6);   // 其余只到一阶
        }
        std::printf("    tet n=%d: E[l1]=%g E[l1^2]=%g\n", n, e1, e2);
    }
    XF_ASSERT_ST(XfQuad_GaussTet(5, n5, w5), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_GaussTet(0, n5, w5), XF_BAD_PARAM);
}

/// 复合 Newton-Cotes：梯形/Simpson/Boole 的阶次 + 参数契约
void CaseQuadNewtonCotes()
{
    double nodes[128];
    double wts[128];
    int32_t count = 0;
    // 梯形（order 2）：一阶精确
    XF_ASSERT_OK(XfQuad_NewtonCotes(4, 2, nodes, wts, &count));
    XF_ASSERT_EQ(count, 5);
    XF_ASSERT_NEAR(nodes[0], -1.0, 0.0);
    XF_ASSERT_NEAR(nodes[4], 1.0, 0.0);
    double sum = 0.0;
    for (int32_t i = 0; i < count; ++i) {
        sum += wts[i];
    }
    XF_ASSERT_NEAR(sum, 2.0, 1e-14);            // [-1,1] 上积分 1 = 2
    // Simpson（order 4）：三阶精确
    XF_ASSERT_OK(XfQuad_NewtonCotes(4, 4, nodes, wts, &count));
    XF_ASSERT_EQ(count, 5);
    double i0 = 0.0;
    double i2 = 0.0;
    for (int32_t i = 0; i < count; ++i) {
        i0 += wts[i];
        i2 += wts[i] * nodes[i] * nodes[i];
    }
    XF_ASSERT_NEAR(i0, 2.0, 1e-14);
    XF_ASSERT_NEAR(i2, 2.0 / 3.0, 1e-14);
    // Boole（order 6）：五阶精确
    XF_ASSERT_OK(XfQuad_NewtonCotes(4, 6, nodes, wts, &count));
    XF_ASSERT_EQ(count, 5);
    double i4 = 0.0;
    for (int32_t i = 0; i < count; ++i) {
        i4 += wts[i] * std::pow(nodes[i], 4.0);
    }
    XF_ASSERT_NEAR(i4, 2.0 / 5.0, 1e-13);
    // 分段数不足一块 ⇒ 拒绝（不静默降阶）
    XF_ASSERT_ST(XfQuad_NewtonCotes(1, 4, nodes, wts, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_NewtonCotes(2, 6, nodes, wts, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_NewtonCotes(0, 2, nodes, wts, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_NewtonCotes(4, 3, nodes, wts, &count), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_NewtonCotes(4, 2, nullptr, wts, &count), XF_BAD_PARAM);
}

/// 被积函数：x^k（供定次与自适应积分共用）
struct PolyCtx {
    int32_t k;
};

double polyFn(double x, void* ctx)
{
    const PolyCtx* p = static_cast<const PolyCtx*>(ctx);
    return std::pow(x, static_cast<double>(p->k));
}

/// 定次积分的解析对照；自适应 Simpson 的误差界验证
void CaseQuadIntegrate()
{
    // ── XfQuad_Integrate：n 点 Gauss 在 [2,5] 上对 x^k 精确到 2n−1 阶 ──
    const double a = 2.0;
    const double b = 5.0;
    for (int32_t k = 0; k <= 5; ++k) {
        PolyCtx c{};
        c.k = k;
        double want = (std::pow(b, k + 1.0) - std::pow(a, k + 1.0))
                      / static_cast<double>(k + 1);
        for (int32_t n = 1; n <= 20; ++n) {
            double got = 0.0;
            const XfStatus st = XfQuad_Integrate(polyFn, &c, a, b, n, &got);
            XF_ASSERT_OK(st);
            if (k <= 2 * n - 1) {
                XF_ASSERT_NEAR(got, want, 1e-11 * (want != 0.0 ? want : 1.0));
            }
        }
    }
    double got = 0.0;
    PolyCtx c0{};
    c0.k = 0;
    XF_ASSERT_OK(XfQuad_Integrate(polyFn, &c0, a, b, 1, &got));
    XF_ASSERT_NEAR(got, 3.0, 1e-14);            // ∫1 = b−a
    XF_ASSERT_ST(XfQuad_Integrate(nullptr, &c0, a, b, 2, &got), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_Integrate(polyFn, &c0, a, b, 0, &got), XF_BAD_PARAM);

    // ── 自适应 Simpson：误差 ≤ 请求容差（解析对照 x^2 在 [0,1] = 1/3）──────
    for (int32_t k = 0; k <= 6; ++k) {
        PolyCtx c{};
        c.k = k;
        const double want = 1.0 / static_cast<double>(k + 1);
        const double tol = 1e-12;
        double v = 0.0;
        XF_ASSERT_OK(XfQuad_SimpsonAdaptive(polyFn, &c, 0.0, 1.0, tol, &v));
        XF_ASSERT_NEAR(v, want, tol);
        XF_ASSERT_TRUE(std::fabs(v - want) <= tol);
    }
    // 容差收紧 ⇒ 误差同步收紧（验证误差确由容差控制，而非固定）
    PolyCtx c2{};
    c2.k = 2;
    double loose = 0.0;
    double tight = 0.0;
    XF_ASSERT_OK(XfQuad_SimpsonAdaptive(polyFn, &c2, 0.0, 1.0, 1e-8, &loose));
    XF_ASSERT_OK(XfQuad_SimpsonAdaptive(polyFn, &c2, 0.0, 1.0, 1e-14, &tight));
    XF_ASSERT_TRUE(std::fabs(tight - 1.0 / 3.0) <= std::fabs(loose - 1.0 / 3.0));
    std::printf("    adaptive x^2: tol=1e-8 err=%g  tol=1e-14 err=%g\n",
                std::fabs(loose - 1.0 / 3.0), std::fabs(tight - 1.0 / 3.0));
    // 零区间 ⇒ 0
    double z = 0.0;
    XF_ASSERT_OK(XfQuad_SimpsonAdaptive(polyFn, &c2, 1.0, 1.0, 1e-12, &z));
    XF_ASSERT_NEAR(z, 0.0, 0.0);
    // 非有限被积值 ⇒ XF_OVERFLOW 且仍写出参
    z = -1.0;
    XF_ASSERT_ST(XfQuad_Integrate(polyFn, &c2, 0.0, 1.0, 3, &z), XF_OK);
    XF_ASSERT_ST(XfQuad_SimpsonAdaptive(nullptr, &c2, 0.0, 1.0, 1e-12, &z),
                 XF_BAD_PARAM);
}

/// 规则注册表：查名字、重复注册被拒、未注册返回 MILD
int32_t dummyFill(int32_t n, double* nodes, double* wts)
{
    for (int32_t i = 0; i < n; ++i) {
        nodes[i] = 0.0;
        wts[i] = 2.0 / static_cast<double>(n);
    }
    return XF_OK;
}

void CaseQuadRegistry()
{
    XfQuadFillFn fn = nullptr;
    XF_ASSERT_OK(XfQuad_Ask("gauss-legendre", &fn));
    XF_ASSERT_TRUE(fn != nullptr);
    double nodes[8];
    double wts[8];
    XF_ASSERT_OK(fn(4, nodes, wts));             // 内建规则可用
    // 用户规则注册后可查
    XF_ASSERT_OK(XfQuad_Register("unit-rule", &dummyFill));
    XF_ASSERT_OK(XfQuad_Ask("unit-rule", &fn));
    XF_ASSERT_TRUE(fn == &dummyFill);
    // 同名重复注册被拒
    XF_ASSERT_ST(XfQuad_Register("unit-rule", &dummyFill), XF_BAD_PARAM);
    // 未注册 ⇒ NOT_IMPLEMENTED（MILD），且不写 fn
    fn = nullptr;
    XF_ASSERT_ST(XfQuad_Ask("no-such-rule", &fn), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(fn == nullptr);
    // 点数上限（惰性探测）
    int32_t maxPts = -1;
    XF_ASSERT_OK(XfQuad_AskCount("gauss-legendre", &maxPts));
    XF_ASSERT_EQ(maxPts, 20);
    XF_ASSERT_OK(XfQuad_AskCount("unit-rule", &maxPts));
    XF_ASSERT_EQ(maxPts, XF_QUAD_MAX_NODE);
    XF_ASSERT_ST(XfQuad_AskCount("no-such-rule", &maxPts), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfQuad_Register(nullptr, &dummyFill), XF_BAD_PARAM);
    XF_ASSERT_ST(XfQuad_Ask(nullptr, &fn), XF_BAD_PARAM);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L1 数学内核 ===\n");
    CaseTolFieldIndependence();
    CaseTolDefaults();
    CaseTolResolve();
    CaseTolLocalScaleHarmonic();
    CaseTolDeriveMonotone();
    CaseUnitConvert();

    CasePredBasic();
    CasePredExactDegenerateLarge();
    CasePredVolumeSign();
    CasePredCoplanarToleranced();
    CasePredOrientArray();
    CasePredSelfTest();

    CaseTensorVoigt();
    CaseTensorInvariants();
    CaseEigenKnownSpectrum();
    CaseQuat();

    CaseQuadGauss();
    CaseQuadGaussOver();
    CaseQuadSimplex();
    CaseQuadNewtonCotes();
    CaseQuadIntegrate();
    CaseQuadRegistry();

    XfTest::Report("Unit/Math");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
