/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestTensor.cpp
 *  模块:   tests / unit / math（张量与主值分解子集单测）
 *  职责:   固化两条**行为契约**（对应 src/Math/Tensor/Tensor.cpp 的修复）：
 *            ① 不变量契约：I1/I2/I3/J2/σeq 的定义与相互恒等式；
 *            ② 已知谱契约：对称 3×3 的特征值/特征向量/残差自洽，快速路径与
 *               主路径一致，同一输入逐位可复现。
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **基准来自数学事实，不来自本实现**：谱用例用"构造已知谱的矩阵"
 *      （Q·Λ·Qᵀ）对照构造时的解析谱，不拿"两个求解器互相对比"当正确性证据；
 *      不变量用例对照的是代数恒等式与解析闭式值。
 *
 *      **I2 是"全量"二阶不变量，不是偏差二阶不变量**：XF 的定义是
 *          I2 = ½(I1² − tr(σ²)) = λ1λ2 + λ2λ3 + λ3λ1
 *      故**纯静水压力下 I2 = 3p²（≠ 0）**，而为 0 的是**偏差**二阶不变量
 *          J2 = ½ s : s（静水时 s ≡ 0 ⇒ J2 = 0）
 *      （I1 = tr(σ)、I3 = det(σ) 同为全量不变量，三者与特征多项式
 *        λ³ − I1λ² + I2λ − I3 自洽；把它们混成"偏差族"会让 I2 与 I1/I3
 *        的量纲/自洽性同时失守。）
 *
 *      **I2 的条件数是固有性质**：I2 ≈ 0 而应力尺度很大时，½(I1² − tr(σ²))
 *      是两个大数相减，绝对误差量级为 ε·(I1²+trσ²)；这是**不变量本身的
 *      病态**，不是实现缺陷——需要良好条件数时用 J2（偏差量的平方和）。
 *      本文件用"理论误差界"断言该量级，防止实现退化成"数量级错"。
 *
 *      **静水 I2 逐位精确；"静水 I2 ≈ 0"那条期望本身是错的**（本项实测结论）：
 *      静水 σ = diag(−p,−p,−p) ⇒ I2 = ½(9p² − 3p²) = 3p²，且 p = 100 MPa 时
 *      I1² = 9e16、trσ² = 3e16、差值 6e16 **均可精确表示** ⇒ 内核给出的
 *      I2 ≡ 3e16 是**逐位精确**的，**没有发生任何抵消**（"大数相减"只发生在
 *      I2 ≈ 0 的大尺度区间，静水不在该区间）。`TestMath.cpp:484` 断言
 *      "纯静水下 I2 ≈ 0"与冻结契约（及同文件 497/508 锁定的"全量"口径）**互斥**
 *      ——静水时为 0 的是 J2；该行属 MATH-QUAD 的**测试期望**问题。本文件用
 *      canary 断言把口径反向锁死：任何"把 I2 改成偏差口径以求该行变绿"的改动
 *      都会在本文件立刻变红，而不是悄悄改掉冻结契约。
 *------------------------------------------------------------------------------
 *  依赖:   math/tensor、tests/framework（Assert.h）
 *  导出:   main（测试套件入口）
 *  不变量: 失败只记录不中断（Assert.h 的套件纪律）；返回值 0 = 全绿
 *  线程:   non-thread-safe（测试串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  初版：张量不变量 + 已知谱主值分解的行为契约
 *      2026-10-19  rev2  增补静水 I2 的**逐位**契约与口径 canary（I2 ≡ 3p²
 *                         逐位精确；"静水 I2 ≈ 0"的期望属测试侧错误）
 *============================================================================*/
#include "Assert.h"

#include "XF/Math/Tensor.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

// ═══════════════════════════════════════════════════════════════════════════
//  1. 不变量契约：I1/I2/I3/J2/σeq 的定义与恒等式
// ═══════════════════════════════════════════════════════════════════════════

/// 不变量：全量/偏差两族各自的定义 + 相互恒等式
///
/// @note 纯静水 σ = diag(−p,−p,−p)：I1 = −3p、**I2 = 3p²**、I3 = −p³、
///       J2 = 0、σeq = 0。I2 **不是** 0——为 0 的是 J2。
void CaseInvariantContract()
{
    // ── 纯静水压力 ────────────────────────────────────────────────────────
    const double p = 100.0e6;                 // 静水压 100 MPa
    XfMat3 hydro{};
    for (int32_t i = 0; i < 3; ++i) {
        hydro.m[i][i] = -p;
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
    XF_ASSERT_NEAR(i1, -3.0 * p, 1.0e-6 * p);
    // I2 = ½(I1² − tr(σ²)) = ½(9p² − 3p²) = 3p²（**全量**二阶不变量）
    XF_ASSERT_NEAR(i2, 3.0 * p * p, 1.0e-14 * 3.0 * p * p);
    XF_ASSERT_TRUE(i2 > 0.0);                // 静水下 I2 **不为 0**（防回归）
    XF_ASSERT_NEAR(i3, -p * p * p, 1.0e-12 * p * p * p);
    XF_ASSERT_NEAR(j2, 0.0, 1.0e-9);         // 偏差族：静水下为 0
    XF_ASSERT_NEAR(eq, 0.0, 1.0e-9);
    // 恒等式：I1² = tr(σ²) + 2·I2（与 I1/I3 同属特征多项式的一组）
    XF_ASSERT_NEAR(i1 * i1, 9.0 * p * p, 1.0e-13 * 9.0 * p * p);
    XF_ASSERT_NEAR(i1 * i1 - 2.0 * i2, 3.0 * p * p, 1.0e-13 * 9.0 * p * p);
    // 恒等式：I2 = I1²/3 − J2（把全量不变量拆成静水项 + 偏差项）
    XF_ASSERT_NEAR(i2, i1 * i1 / 3.0 - j2, 1.0e-13 * i1 * i1);

    // ── 单轴拉伸 ─────────────────────────────────────────────────────────
    XfMat3 uni{};
    uni.m[0][0] = 200.0e6;
    XF_ASSERT_OK(XfTensor_I2(&uni, &i2));
    XF_ASSERT_NEAR(i2, 0.0, 1.0);             // λ = (σ,0,0) ⇒ I2 = 0
    XF_ASSERT_OK(XfTensor_EquivalentStress(&uni, &eq));
    XF_ASSERT_NEAR(eq / 1.0e6, 200.0, 1.0e-9);

    // ── 一般对称阵：代数闭式与恒等式 ─────────────────────────────────────
    XfMat3 gen{};
    gen.m[0][0] = 11.0;  gen.m[0][1] = 12.0;  gen.m[0][2] = 13.0;
    gen.m[1][0] = 12.0;  gen.m[1][1] = 22.0;  gen.m[1][2] = 23.0;
    gen.m[2][0] = 13.0;  gen.m[2][1] = 23.0;  gen.m[2][2] = 33.0;
    XfScalar c1 = 0.0;
    XF_ASSERT_OK(XfTensor_Contract33(&gen, &gen, &c1));    // σ:σ = tr(σ²)
    XF_ASSERT_OK(XfTensor_I1(&gen, &i1));
    XF_ASSERT_OK(XfTensor_I2(&gen, &i2));
    XF_ASSERT_NEAR(i2, 489.0, 1.0e-12 * 489.0);   // 主值 2×2 子式之和
    XF_ASSERT_NEAR(c1, i1 * i1 - 2.0 * i2, 1.0e-12 * i1 * i1);
    XF_ASSERT_OK(XfTensor_J2(&gen, &j2));
    XF_ASSERT_NEAR(i2, i1 * i1 / 3.0 - j2, 1.0e-12 * i1 * i1);

    // ── 近抵消区间：I2 的**条件数**是固有性质 ────────────────────────────
    // λ = (1e9, 1e9, −5e8+1) ⇒ I2 = λ1λ2+λ2λ3+λ3λ1 = 2e9（解析值）。
    // 但 I1² = 2.25e18 与 tr(σ²) = 2.25e18 几乎相等 ⇒ 大数相减，
    // 绝对误差量级 ε·(I1²+trσ²) ≈ 1e3，相对误差 ~1e-7 是**病态本身**。
    // 这里按理论误差界断言：实现不得退化成"数量级错"。
    XfMat3 near{};
    near.m[0][0] = 1.0e9;
    near.m[1][1] = 1.0e9;
    near.m[2][2] = -5.0e8 + 1.0;
    XF_ASSERT_OK(XfTensor_I2(&near, &i2));
    XF_ASSERT_NEAR(i2, 2.0e9, 1.0e-5 * 2.0e9);
    // 同一状态用 J2（偏差平方和）则**无相减**，条件数良好
    XF_ASSERT_OK(XfTensor_J2(&near, &j2));
    XF_ASSERT_TRUE(j2 > 0.0);

    // ── 负路径：非法入参必须被拒，且不写出参 ─────────────────────────────
    XfScalar out = 12345.0;
    XF_ASSERT_ST(XfTensor_I2(nullptr, &out), XF_BAD_PARAM);
    XF_ASSERT_NEAR(out, 12345.0, 0.0);        // 失败不写出参
    XfMat3 nanm = gen;
    nanm.m[0][0] = std::nan("");
    XF_ASSERT_ST(XfTensor_I2(&nanm, &out), XF_BAD_PARAM);
    XF_ASSERT_NEAR(out, 12345.0, 0.0);
}

// ═══════════════════════════════════════════════════════════════════════════
//  1b. 静水 I2 的**逐位**契约 + "哪条期望是错的"的证据
// ═══════════════════════════════════════════════════════════════════════════

/// 静水压力 I2 的逐位契约（I2 ≡ 3p²，**不是 0**）+ "全量"口径的反向锁定
///
/// @note 本组断言是本项的**核心证据**（不是"再测一遍"）：
///   · 静水 σ = diag(−p,−p,−p)：I2 = ½(I1² − tr σ²) = ½(9p² − 3p²) = 3p²。
///     p = 100 MPa 时 I1² = 9e16、tr σ² = 3e16、差值 6e16 **全部可精确表示**
///     ⇒ 内核给出 I2 ≡ 3e16 是**逐位精确**的，**没有发生任何抵消**（"大数相减"
///     只在 I2 ≈ 0 的大尺度区间成立，静水不在该区间）；
///   · `tests/Unit/Math/TestMath.cpp:484` 断言"纯静水下 I2 ≈ 0"与本契约**互斥**：
///     静水时为 0 的是 J2。同一文件的 497（单轴 I2 = 0）与 508（trσ² = I1² − 2I2）
///     把 I2 钉在"**全量**二阶不变量"口径上——508 那条恒等式**只有全量 I2 成立**
///     （偏差口径下偏差达 948，远超容差 4.36e-6）⇒ 484 是**期望写错**，属
///     MATH-QUAD 的测试问题，不是内核缺陷；
///   · 故本文件用 **canary** 把口径反向锁死：任何"把 I2 改成偏差口径以求 484
///     变绿"的改动，都会在本文件里**立刻变红**，而不是悄悄改掉冻结契约。
void CaseHydrostaticI2Exact()
{
    const double p = 100.0e6;                 // 静水压 100 MPa
    const double zero = 0.0;
    XfMat3 hydro{};
    for (int32_t i = 0; i < 3; ++i) {
        hydro.m[i][i] = -p;
    }
    XfScalar i1 = 0.0;
    XfScalar i2 = 0.0;
    XfScalar j2 = 0.0;
    XF_ASSERT_OK(XfTensor_I1(&hydro, &i1));
    XF_ASSERT_OK(XfTensor_I2(&hydro, &i2));
    XF_ASSERT_OK(XfTensor_J2(&hydro, &j2));
    // 逐位相等（不是"在容差内"）：I1 ≡ −3p、I2 ≡ 3p²、J2 ≡ 0
    const double want_i1 = -3.0 * p;
    const double want_i2 = 3.0 * p * p;
    XF_ASSERT_TRUE(std::memcmp(&i1, &want_i1, sizeof(double)) == 0);
    XF_ASSERT_TRUE(std::memcmp(&i2, &want_i2, sizeof(double)) == 0);
    XF_ASSERT_TRUE(std::memcmp(&j2, &zero, sizeof(double)) == 0);
    // **canary**：静水下 I2 **不为 0**（TestMath:484 的期望与此互斥）
    XF_ASSERT_TRUE(std::fabs(i2) > 1.0e-6);
    XF_ASSERT_TRUE(std::fabs(j2) <= 1.0e-6);
    // 确定性：同一输入 → 逐位相同的 I2
    XfScalar i2b = 0.0;
    XF_ASSERT_OK(XfTensor_I2(&hydro, &i2b));
    XF_ASSERT_TRUE(std::memcmp(&i2, &i2b, sizeof(double)) == 0);

    // ── 口径锁定：与 TestMath 的 497/508 同口径（**全量**二阶不变量）────────
    // 单轴 σ = diag(200e6,0,0) ⇒ λ = (σ,0,0) ⇒ I2 = 0（TestMath:497 同口径）
    XfMat3 uni{};
    uni.m[0][0] = 200.0e6;
    XF_ASSERT_OK(XfTensor_I2(&uni, &i2));
    XF_ASSERT_TRUE(std::memcmp(&i2, &zero, sizeof(double)) == 0);
    // 一般对称阵：I2 ≡ 489，且 tr(σ²) = I1² − 2·I2（TestMath:508 同口径）
    XfMat3 gen{};
    gen.m[0][0] = 11.0;  gen.m[0][1] = 12.0;  gen.m[0][2] = 13.0;
    gen.m[1][0] = 12.0;  gen.m[1][1] = 22.0;  gen.m[1][2] = 23.0;
    gen.m[2][0] = 13.0;  gen.m[2][1] = 23.0;  gen.m[2][2] = 33.0;
    const double want_489 = 489.0;
    XfScalar c1 = 0.0;
    XF_ASSERT_OK(XfTensor_Contract33(&gen, &gen, &c1));
    XF_ASSERT_OK(XfTensor_I1(&gen, &i1));
    XF_ASSERT_OK(XfTensor_I2(&gen, &i2));
    XF_ASSERT_TRUE(std::memcmp(&i2, &want_489, sizeof(double)) == 0);
    const double ident = i1 * i1 - 2.0 * i2;          // 4356 − 978 = 3378
    XF_ASSERT_TRUE(std::memcmp(&c1, &ident, sizeof(double)) == 0);
    // 反证：把 I2 换成偏差口径（J2）代入同一恒等式会差 948（远超容差 4.36e-6）
    XfScalar j2g = 0.0;
    XF_ASSERT_OK(XfTensor_J2(&gen, &j2g));
    XF_ASSERT_NEAR(c1 - (i1 * i1 - 2.0 * j2g), 948.0, 0.0);
}

// ═══════════════════════════════════════════════════════════════════════════
//  2. 已知谱契约：构造已知谱的对称阵，验特征值/特征向量/残差自洽
// ═══════════════════════════════════════════════════════════════════════════

/// 构造已知谱的对称矩阵 A = R·Λ·Rᵀ（R = 两个 Givens 旋转之积）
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

/// Frobenius 范数
double frob3(const XfMat3& a)
{
    double s = 0.0;
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            s += a.m[i][j] * a.m[i][j];
        }
    }
    return std::sqrt(s);
}

/// 主值分解：3 组谱 × {不旋转, 旋转}，验特征值/特征向量/残差三者自洽
///
/// @note 残差 rep = ‖A·v − λ·v‖/‖A‖ 必须 < 1e-12：这是"特征向量确实是对应
///       特征值的特征向量"的**直接**证据（值对、向量错是最典型的自洽性缺陷）。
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

            // 构造谱降序（XF 的输出约定是降序）
            double want[3] = {spectra[s][0], spectra[s][1], spectra[s][2]};
            for (int32_t i = 0; i < 2; ++i) {
                for (int32_t j = i + 1; j < 3; ++j) {
                    if (want[j] > want[i]) {
                        const double t = want[i];
                        want[i] = want[j];
                        want[j] = t;
                    }
                }
            }
            const double scale = (want[0] != 0.0) ? std::fabs(want[0]) : 1.0;
            for (int32_t i = 0; i < 3; ++i) {
                XF_ASSERT_NEAR(val[i], want[i], 1.0e-11 * scale);
            }
            // 残差：‖A·v − λ·v‖/‖A‖ 极小（值对、向量错在此暴露）
            XF_ASSERT_TRUE(rep >= 0.0 && rep < 1.0e-12);
            // 特征向量逐列单位化 + 两两正交
            for (int32_t c = 0; c < 3; ++c) {
                double n2 = 0.0;
                for (int32_t r = 0; r < 3; ++r) {
                    n2 += vec.m[r][c] * vec.m[r][c];
                }
                XF_ASSERT_NEAR(std::sqrt(n2), 1.0, 1.0e-12);
            }
            for (int32_t c = 0; c < 3; ++c) {
                for (int32_t c2 = c + 1; c2 < 3; ++c2) {
                    double dot = 0.0;
                    for (int32_t r = 0; r < 3; ++r) {
                        dot += vec.m[r][c] * vec.m[r][c2];
                    }
                    XF_ASSERT_NEAR(dot, 0.0, 1.0e-12);
                }
            }
            // 分解可重建原矩阵：A ≈ V·Λ·Vᵀ（自洽的第三条独立证据）
            XfMat3 rec{};
            for (int32_t i = 0; i < 3; ++i) {
                for (int32_t j = 0; j < 3; ++j) {
                    double acc = 0.0;
                    for (int32_t k = 0; k < 3; ++k) {
                        acc += vec.m[i][k] * val[k] * vec.m[j][k];
                    }
                    rec.m[i][j] = acc;
                }
            }
            double recerr = 0.0;
            for (int32_t i = 0; i < 3; ++i) {
                for (int32_t j = 0; j < 3; ++j) {
                    const double d = rec.m[i][j] - a.m[i][j];
                    recerr += d * d;
                }
            }
            recerr = std::sqrt(recerr);
            XF_ASSERT_TRUE(recerr <= 1.0e-12 * frob3(a));

            // 快速路径（解析法）必须与主路径（QL）一致
            XfScalar fval[3] = {0.0, 0.0, 0.0};
            XF_ASSERT_OK(XfEigen_Symmetric3Fast(&a, fval));
            for (int32_t i = 0; i < 3; ++i) {
                XF_ASSERT_NEAR(fval[i], val[i], 1.0e-9 * scale);
            }
            std::printf("    eigen[%s rot=%d] val=(%g %g %g) rep=%g rec=%g\n", names[s],
                        v, val[0], val[1], val[2], rep, recerr);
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
    XF_ASSERT_ST(XfEigen_Symmetric3(nullptr, zv, &zvec, &zrep), XF_BAD_PARAM);
    XF_ASSERT_ST(XfEigen_Symmetric3Fast(&zero, nullptr), XF_BAD_PARAM);
}

/// 确定性：同一输入必须**逐位**给出同一结果（内核可复现性的底线）
void CaseEigenDeterminism()
{
    const double lam[3] = {7.0, -2.0, 3.0};
    XfMat3 a{};
    buildKnownSpectrum(lam, true, &a);
    XfScalar val1[3] = {0.0, 0.0, 0.0};
    XfScalar val2[3] = {0.0, 0.0, 0.0};
    XfMat3 vec1{};
    XfMat3 vec2{};
    XfScalar rep1 = -1.0;
    XfScalar rep2 = -1.0;
    XF_ASSERT_OK(XfEigen_Symmetric3(&a, val1, &vec1, &rep1));
    XF_ASSERT_OK(XfEigen_Symmetric3(&a, val2, &vec2, &rep2));
    for (int32_t i = 0; i < 3; ++i) {
        XF_ASSERT_TRUE(std::memcmp(&val1[i], &val2[i], sizeof(double)) == 0);
    }
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            XF_ASSERT_TRUE(std::memcmp(&vec1.m[i][j], &vec2.m[i][j], sizeof(double))
                           == 0);
        }
    }
    XF_ASSERT_TRUE(std::memcmp(&rep1, &rep2, sizeof(double)) == 0);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L1 张量与主值分解 ===\n");
    CaseInvariantContract();
    CaseHydrostaticI2Exact();
    CaseEigenKnownSpectrum();
    CaseEigenDeterminism();
    XfTest::Report("Unit/Math-Tensor");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
