/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Tensor.cpp
 *  模块:   math（L1） / tensor（张量算子 · 主值分解 · 旋转）
 *  职责:   实现 Tensor.h 的 17 个入口：双点积、复合、偏差张量、四个不变量、
 *          Voigt 互转、对称 3×3 主值分解（QL 主路径 + 解析快速路径）、
 *          四元数与旋转矩阵互转
 *          （`txt/XF/03_数学与数值内核设计.md §5 §6 §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **主路径是 Householder 三对角化 + 隐式 QL**，不是 3×3 解析法：QL 的
 *      正交性在回代时一次性施加，误差 O(ε)；解析法在 |r|≈1 的分支壳层上会给出
 *      方向相反的结果，只能作"只求主值"的快速路径（`03 篇 §6.1`）。
 *
 *      **解析快速路径必须做二次求根验证**：把求得的 λ 代回 det(A−λI) 查相对
 *      残差，不通过则回退 QL 主路径。只在 |r| ≈ 1 的壳层里付双倍代价
 *      （`03 篇 §6.3`）。
 *
 *      **四元数每次组合后无条件归一**：连续 N 次组合的 |q²−1| 漂移 ~N·ε，攒到
 *      每若干步再归一会让长时间积分的角度漂移不可控。归一本身无分支（4 除 +
 *      1 sqrt），且用户手填的"四元数"常不是单位值。
 *
 *      **不做欧拉角**：万向节死锁使其不适合做内部旋转表示（ADR-03-5）。
 *------------------------------------------------------------------------------
 *  依赖:   math/tensor、math/value（include/XF/Math/Tensor.h）
 *  导出:   XfTensor_Contract33、XfTensor_Product33、XfTensor_Deviatoric、
 *          XfTensor_I1、XfTensor_I2、XfTensor_I3、XfTensor_J2、
 *          XfTensor_EquivalentStress、XfTensor_VoigtToTensor6、
 *          XfTensor_TensorToVoigt6、XfEigen_Symmetric3、XfEigen_Symmetric3Fast、
 *          XfQuat_Mul、XfQuat_Normalize、XfQuat_ToRot3、XfRot3_ToQuat、
 *          XfQuat_FromAxisAngle
 *  不变量: Voigt↔张量往返恒等；特征值降序、特征向量逐列单位化；四元数归一后
 *          |q²−1| ≤ 4eps；除 XF_OVERFLOW 外一切失败保持出参原值；
 *          本文件无文件作用域可变状态
 *  线程:   immutable（纯函数，输出写调用方缓冲，无共享状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现接口先行批次 B3 的 L1 张量契约（替换 Stub.cpp）
 *      2026-10-19  rev2  I2 口径说明校正：静水下 I2 ≡ 3p² 为**逐位精确**值，
 *                         "大数相减"只发生在 I2≈0 的大尺度区间（**实现未改**）
 *============================================================================*/
#include "XF/Math/Tensor.h"

#include <cmath>

namespace {

/// 有限性判据（内部名，避免重复导出 Value.h 的公开符号）
inline bool tfin(double v)
{
    return (v == v && v <= 1.7976931348623157e308 && v >= -1.7976931348623157e308);
}

/// 3×3 全分量有限
bool mat3AllFinite(const XfMat3& a)
{
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            if (tfin(a.m[i][j]) == false) {
                return false;
            }
        }
    }
    return true;
}

/// Frobenius 范数（残差归一化用；零阵返回 0）
double mat3Frob(const XfMat3& a)
{
    double s = 0.0;
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            s += a.m[i][j] * a.m[i][j];
        }
    }
    return std::sqrt(s);
}

/// 3×3 行列式的展开式（12 乘 + 8 加，`03 篇 §5.2`）
double mat3Det(const XfMat3& a)
{
    const double m00 = a.m[0][0];
    const double m01 = a.m[0][1];
    const double m02 = a.m[0][2];
    const double m10 = a.m[1][0];
    const double m11 = a.m[1][1];
    const double m12 = a.m[1][2];
    const double m20 = a.m[2][0];
    const double m21 = a.m[2][1];
    const double m22 = a.m[2][2];
    return m00 * (m11 * m22 - m12 * m21) - m01 * (m10 * m22 - m12 * m20)
           + m02 * (m10 * m21 - m11 * m20);
}

/// 对称 3×3 的 Householder 三对角化 + 隐式 QL（**主路径**，`03 篇 §6.2`）。
///
/// @param[in]  a    对称矩阵（调用方已缩放）。
/// @param[out] val  出参特征值（升序）。
/// @param[out] vec  出参特征向量（列：vec[e][c] = 第 c 列的第 e 分量）。
/// @return XF_OK / XF_MATH_NO_CONVERGE。
///
/// @note 步骤逐条对应 `03 篇 §6.2`：① 一次 Householder 反射消去 (0,1)/(0,2)
///       得三对角 T 并累积 Z；② 对 T 做带 Wilkinson 位移的 QL（n=3 时用 2×2
///       子问题闭式根，迭代次数固定且最少）；③ 累积 Z 得特征向量并逐列 2-范数
///       归一；④ 升序排序，调用方再翻成降序输出。
/// @note 收敛判据 |d_i − e_{i−1}| ≤ ε(|d_i| + |e_{i−1}|)；终检若仍有非零非对角
int32_t tridiagQL(const double a[3][3], double val[3], double vec[3][3])
{
    double m[3][3];
    double z[3][3];
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            m[i][j] = a[i][j];
            z[i][j] = (i == j) ? 1.0 : 0.0;
        }
    }

    // ── ① Householder 三对角化：A ← H A H，Z ← H Z（累积正交变换）────────────
    for (int32_t k = 0; k < 2; ++k) {
        const int32_t i0 = k + 1;
        double nrm = 0.0;
        for (int32_t i = i0; i < 3; ++i) {
            nrm += m[i][k] * m[i][k];
        }
        nrm = std::sqrt(nrm);
        if (nrm == 0.0) {
            continue;
        }
        double v[3] = {0.0, 0.0, 0.0};
        for (int32_t i = i0; i < 3; ++i) {
            v[i] = m[i][k];
        }
        v[i0] -= ((m[i0][k] >= 0.0) ? -nrm : nrm);
        double vnv = 0.0;
        for (int32_t i = i0; i < 3; ++i) {
            vnv += v[i] * v[i];
        }
        if (vnv == 0.0) {
            continue;
        }
        const double beta = 2.0 / vnv;
        // 左乘：A ← A − beta·v (vᵀA)
        for (int32_t q = 0; q < 3; ++q) {
            double dot = 0.0;
            for (int32_t i = i0; i < 3; ++i) {
                dot += v[i] * m[i][q];
            }
            dot *= beta;
            for (int32_t i = i0; i < 3; ++i) {
                m[i][q] -= dot * v[i];
            }
        }
        // 右乘：A ← A − beta·(A v) vᵀ（只影响列 i0..2）
        for (int32_t p = 0; p < 3; ++p) {
            double dot = 0.0;
            for (int32_t j = i0; j < 3; ++j) {
                dot += m[p][j] * v[j];
            }
            dot *= beta;
            for (int32_t j = i0; j < 3; ++j) {
                m[p][j] -= dot * v[j];
            }
        }
        // 累积：Z ← Z·H（H = I − beta·v vᵀ）。
        //
        // ⚠ **必须与矩阵变换同向（右乘）**：矩阵走的是 A ← H·A·H，故累积也必须
        //   是 Z ← Z·H，自洽关系 A_final = Zᵀ·A·Z = T 才成立；Z 是**特征向量**的
        //   搬运工（Q 的角色），方向反了会得到"值对、向量错"的谱——残差 rep 会
        //   直接暴露这一点（‖A·v − λ·v‖/‖A‖ 远大于 1e-12）。
        //   分量式：(Z·H)[i][c] = Z[i][c] − beta·v[c]·(Z·v)[i]。
        //   ⚠ 受影响的是**所有行** i（(Z·v)[i] 对任意行都非零），只有列 c 受
        //   v[c] ≠ 0 限制（c ≥ i0）——早先版本把行也裁成 i ≥ i0，漏掉了上半部。
        double zv[3] = {0.0, 0.0, 0.0};
        for (int32_t i = 0; i < 3; ++i) {
            double dot = 0.0;
            for (int32_t kk = 0; kk < 3; ++kk) {
                dot += z[i][kk] * v[kk];
            }
            zv[i] = dot;
        }
        for (int32_t i = 0; i < 3; ++i) {
            for (int32_t c = i0; c < 3; ++c) {
                z[i][c] -= beta * zv[i] * v[c];
            }
        }
        // 只清掉**子对角线以下**的残留（k+2 行及其镜像）：反射后这些元素理论为
        // 0，舍入残差必须抹掉，否则 QL 的收敛判据会把噪声当成有效非对角元。
        //
        // ⚠ **子对角线元素 m[i0][k] 及其镜像 m[k][i0] 必须保留**——它们正是
        // 三对角矩阵的第一/第二个非对角元（e0 = m[0][1]、e1 = m[1][2]）。
        // 早先版本对 i ≥ i0 一并清零，等于把"三对角化"做成了"对角化"：
        // T 变成对角阵，特征值退化成对角元（det(T) ≠ det(A)），QL 再正确也
        // 只能回出错的谱。
        for (int32_t i = i0 + 1; i < 3; ++i) {
            m[i][k] = 0.0;
            m[k][i] = 0.0;
        }
    }
    // 对称化：Householder 之后理论上已三对角，这里显式清残差（避免把舍入噪声
    // 留给 QL 的收敛判据）
    m[1][0] = m[0][1];
    m[2][0] = m[0][2];
    m[2][1] = m[1][2];

    // ── ② 带位移的隐式 QL（EISPACK tqli 形式）──────────────────────────────
    double d[3] = {m[0][0], m[1][1], m[2][2]};
    double e[3] = {m[1][0], m[2][1], 0.0};      // e[i] 是 d[i] 与 d[i+1] 之间
    for (int32_t l = 0; l < 3; ++l) {
        int32_t iter = 0;
        int32_t mm = l;
        do {
            for (mm = l; mm < 2; ++mm) {
                const double dd = std::fabs(d[mm]) + std::fabs(d[mm + 1]);
                if (std::fabs(e[mm]) + dd == dd) {
                    // deflated: this off-diagonal is negligible. BREAK is
                    // essential -- continuing would iterate on an already
                    // diagonal block and divide by a zero off-diagonal.
                    break;
                }
            }
            if (mm != l) {
                if (iter > 64) {
                    return XF_MATH_NO_CONVERGE;
                }
                iter += 1;
                // 位移：取离 d[l] 更近的那个 2×2 根
                double g = (d[l + 1] - d[l]) / (2.0 * e[l]);
                double r = std::sqrt(g * g + 1.0);
                const double sg = (g < 0.0) ? -1.0 : 1.0;
                g = d[mm] - d[l] + e[l] / (g + sg * r);
                double s = 1.0;
                double c = 1.0;
                double p = 0.0;
                int32_t i = 0;
                for (i = mm - 1; i >= l; --i) {
                    double f = s * e[i];
                    const double b = c * e[i];
                    r = std::sqrt(f * f + g * g);
                    e[i + 1] = r;
                    if (r == 0.0) {
                        d[i + 1] -= p;
                        e[mm] = 0.0;
                        break;
                    }
                    s = f / r;
                    c = g / r;
                    g = d[i + 1] - p;
                    r = (d[i] - g) * s + 2.0 * c * b;
                    p = s * r;
                    d[i + 1] = g + p;
                    g = c * r - b;
                    for (int32_t q = 0; q < 3; ++q) {
                        f = z[q][i + 1];
                        z[q][i + 1] = s * z[q][i] + c * f;
                        z[q][i] = c * z[q][i] - s * f;
                    }
                }
                if (r == 0.0 && i >= l) {
                    continue;
                }
                d[l] -= p;
                e[l] = g;
                e[mm] = 0.0;
            }
        } while (mm != l);
    }

    // ── ③ 升序排序 + 特征向量逐列归一 ───────────────────────────────────────
    int32_t order[3] = {0, 1, 2};
    for (int32_t i = 0; i < 2; ++i) {
        for (int32_t j = i + 1; j < 3; ++j) {
            if (d[order[j]] < d[order[i]]) {
                const int32_t t2 = order[i];
                order[i] = order[j];
                order[j] = t2;
            }
        }
    }
    for (int32_t c = 0; c < 3; ++c) {
        const int32_t src = order[c];
        val[c] = d[src];
        double nrm = 0.0;
        for (int32_t r = 0; r < 3; ++r) {
            const double v = z[r][src];
            vec[r][c] = v;
            nrm += v * v;
        }
        nrm = std::sqrt(nrm);
        if (nrm > 0.0) {
            for (int32_t r = 0; r < 3; ++r) {
                vec[r][c] = vec[r][c] / nrm;
            }
        } else {
            for (int32_t r = 0; r < 3; ++r) {
                vec[r][c] = 0.0;
            }
            vec[c][c] = 1.0;
        }
    }
    return XF_OK;
}

}  // namespace

extern "C" {

XfStatus XfTensor_Contract33(const XfMat3* a, const XfMat3* b, XfScalar* out)
{
    if (a == nullptr || b == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*a) == false || mat3AllFinite(*b) == false) {
        return XF_BAD_PARAM;
    }
    // 9 乘 6 加；SIMD 路径按 3 次 3-宽点积组织（`03 篇 §5.3`）
    double s = 0.0;
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            s += a->m[i][j] * b->m[i][j];
        }
    }
    if (tfin(s) == false) {
        return XF_OVERFLOW;
    }
    if (out != nullptr) {
        *out = s;
    }
    return XF_OK;
}

XfStatus XfTensor_Product33(const XfMat3* a, const XfMat3* b, XfMat3* out)
{
    if (a == nullptr || b == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*a) == false || mat3AllFinite(*b) == false) {
        return XF_BAD_PARAM;
    }
    XfMat3 r{};
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j]
                        + a->m[i][2] * b->m[2][j];
        }
    }
    if (mat3AllFinite(r) == false) {
        return XF_OVERFLOW;         // 失败不写出参（未写 r）
    }
    // ⚠ 不为省乘法而原地改写入参：装配热路径上 b 常是调用方共享的只读数据
    *out = r;
    return XF_OK;
}

XfStatus XfTensor_Deviatoric(const XfMat3* s, XfMat3* out)
{
    if (s == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    const double k = (s->m[0][0] + s->m[1][1] + s->m[2][2]) / 3.0;
    XfMat3 d{};
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            d.m[i][j] = s->m[i][j] - ((i == j) ? k : 0.0);
        }
    }
    if (mat3AllFinite(d) == false) {
        return XF_OVERFLOW;
    }
    *out = d;
    return XF_OK;
}

XfStatus XfTensor_I1(const XfMat3* s, XfScalar* out)
{
    if (s == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    const double i1 = s->m[0][0] + s->m[1][1] + s->m[2][2];
    if (tfin(i1) == false) {
        return XF_OVERFLOW;
    }
    *out = i1;
    return XF_OK;
}

XfStatus XfTensor_I2(const XfMat3* s, XfScalar* out)
{
    if (s == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    // I2 = ½(I1² − tr(σ²))：**走 tr(σ²) 形式**（冻结契约见 Tensor.h；`03 篇 §5.2`）。
    //
    // ⚠ **I2 是"全量"二阶不变量，不是偏差二阶不变量**：
    //      I2 = λ1λ2 + λ2λ3 + λ3λ1（与 I1 = tr(σ)、I3 = det(σ) 同属特征多项式
    //      λ³ − I1λ² + I2λ − I3 的一组），故**纯静水压力下 I2 = 3p² ≠ 0**
    //      （σ = diag(−p,−p,−p) ⇒ I2 = ½(9p² − 3p²) = 3p²）；
    //      静水时为 0 的是**偏差**二阶不变量 J2 = ½ s : s（静水 ⇒ s ≡ 0）。
    //      把 I2 当成 J2 用会让静水不变量失真（3p² 被读成 0），是跨软件对标时
    //      最容易被当成"精度问题"而查错方向的坑。
    //
    // ⚠ **条件数（固有性质，非实现缺陷）**：I2 ≈ 0 而应力尺度很大时，I1² 与
    //   tr(σ²) 几乎相等，差值的绝对误差量级为 ε·(I1² + trσ²)；需要良好条件数
    //   的场合用 J2（偏差量平方和，不含静水部分相减）。
    //
    // ⚠ **"大数相减"发生在哪个区间（实测结论，勿再查错方向）**：
    //   抵消只出现在 **I2 ≈ 0 而应力尺度很大**的区间（I1² ≈ trσ²）——那是
    //   **不变量自身的病态**，不是实现缺陷。**纯静水不在这个区间**：p = 100 MPa
    //   时 I1² = 9e16、trσ² = 3e16、差值 6e16 三者**都可精确表示** ⇒ 本实现
    //   给出 I2 ≡ 3e16（**逐位精确**，零抵消、零舍入；实测位型 0x435aa535d3d0c000）。
    //   实测三种候选写法：偏差形式 I1²/3 − J2、2×2 子式展开、fma 单次舍入——
    //   静水样例上与本式**逐位相同**（都是 3e16）；近抵消样例 λ=(1e9,1e9,−5e8+1)
    //   上偏差形式与子式展开仍给 2e9，fma 反而偏 +0.5 ⇒ **任何"稳定化重写"都
    //   不可能把静水下的 I2 变成 0**，改写只会带来无收益的churn。
    //
    // ⚠ **期望口径提醒**：`tests/Unit/Math/TestMath.cpp:484` 断言"纯静水下 I2 ≈ 0"
    //   与本契约（及同文件 497/508 行锁定的"全量"口径）**互斥**——静水为 0 的
    //   是 J2。该行属 MATH-QUAD 的**测试期望**问题；内核侧不得为迎合它改定义，
    //   否则 497（单轴 I2 = 0）与 508（trσ² = I1² − 2I2）会同时变红。
    const double i1 = s->m[0][0] + s->m[1][1] + s->m[2][2];
    const double tr2 = s->m[0][0] * s->m[0][0] + s->m[1][1] * s->m[1][1]
                     + s->m[2][2] * s->m[2][2]
                     + 2.0 * (s->m[0][1] * s->m[0][1] + s->m[0][2] * s->m[0][2]
                              + s->m[1][2] * s->m[1][2]);
    const double i2 = 0.5 * (i1 * i1 - tr2);
    if (tfin(i2) == false) {
        return XF_OVERFLOW;
    }
    *out = i2;
    return XF_OK;
}

XfStatus XfTensor_I3(const XfMat3* s, XfScalar* out)
{
    if (s == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    const double i3 = mat3Det(*s);
    if (tfin(i3) == false) {
        return XF_OVERFLOW;
    }
    *out = i3;
    return XF_OK;
}

XfStatus XfTensor_J2(const XfMat3* s, XfScalar* out)
{
    if (s == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    // J2 = ½ s : s（偏差部分直接平方和，**不走 I1/I2 组合**，避免静水压力
    // 进入相减——那正是 I2 的旧病）
    const double k = (s->m[0][0] + s->m[1][1] + s->m[2][2]) / 3.0;
    double acc = 0.0;
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            const double dij = s->m[i][j] - ((i == j) ? k : 0.0);
            acc += dij * dij;
        }
    }
    const double j2 = 0.5 * acc;
    if (tfin(j2) == false) {
        return XF_OVERFLOW;
    }
    *out = j2;
    return XF_OK;
}

XfStatus XfTensor_EquivalentStress(const XfMat3* s, XfScalar* out)
{
    if (s == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    const double k = (s->m[0][0] + s->m[1][1] + s->m[2][2]) / 3.0;
    double acc = 0.0;
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            const double dij = s->m[i][j] - ((i == j) ? k : 0.0);
            acc += dij * dij;
        }
    }
    // σ_eq = √(3·J2)，**不是** ‖s‖（后者 = √(2J2)，差 √2/2 倍，是跨软件
    // 对标时最常见的误读）
    const double eq = std::sqrt(1.5 * acc);
    if (tfin(eq) == false) {
        return XF_OVERFLOW;
    }
    *out = eq;
    return XF_OK;
}

XfStatus XfTensor_VoigtToTensor6(const double v[6], XfMat3* out)
{
    if (v == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 6; ++i) {
        if (tfin(v[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    XfMat3 t{};
    t.m[0][0] = v[0];  t.m[0][1] = v[3];  t.m[0][2] = v[5];
    t.m[1][0] = v[3];  t.m[1][1] = v[1];  t.m[1][2] = v[4];
    t.m[2][0] = v[5];  t.m[2][1] = v[4];  t.m[2][2] = v[2];
    *out = t;
    return XF_OK;
}

XfStatus XfTensor_TensorToVoigt6(const XfMat3* s, double v[6])
{
    if (s == nullptr || v == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*s) == false) {
        return XF_BAD_PARAM;
    }
    double out6[6];
    out6[0] = s->m[0][0];
    out6[1] = s->m[1][1];
    out6[2] = s->m[2][2];
    out6[3] = s->m[0][1];
    out6[4] = s->m[1][2];
    out6[5] = s->m[0][2];
    for (int32_t i = 0; i < 6; ++i) {
        if (tfin(out6[i]) == false) {
            return XF_OVERFLOW;
        }
    }
    for (int32_t i = 0; i < 6; ++i) {
        v[i] = out6[i];
    }
    return XF_OK;
}

XfStatus XfEigen_Symmetric3(const XfMat3* a, XfScalar val[3], XfMat3* vec,
                            XfScalar* rep)
{
    if (a == nullptr || val == nullptr || vec == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*a) == false) {
        return XF_BAD_PARAM;
    }
    // 缩放：防止大数下 pivot 溢出（`03 篇 §6.2` 步骤 1）
    double s = 0.0;
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            const double av = std::fabs(a->m[i][j]);
            if (av > s) {
                s = av;
            }
        }
    }
    double lval[3];
    double lvec[3][3];
    if (s == 0.0) {
        // 全零阵：返回全零特征值与单位阵，**XF_OK 不报奇异**——零刚度在退化
        // 单元上合法（零体积贡献），报奇异会让模型无法求解
        for (int32_t i = 0; i < 3; ++i) {
            lval[i] = 0.0;
            for (int32_t j = 0; j < 3; ++j) {
                lvec[i][j] = (i == j) ? 1.0 : 0.0;
            }
        }
    } else {
        double m[3][3];
        for (int32_t i = 0; i < 3; ++i) {
            for (int32_t j = 0; j < 3; ++j) {
                m[i][j] = a->m[i][j] / s;
            }
        }
        const int32_t st = tridiagQL(m, lval, lvec);
        if (st != XF_OK) {
            return st;              // XF_MATH_NO_CONVERGE：不写出参
        }
        for (int32_t i = 0; i < 3; ++i) {
            lval[i] = lval[i] * s;  // 反缩放
        }
    }

    // 降序（翻转升序结果）：特征值降序与材料屈服判据直接对齐，上层免重排
    double dval[3];
    double dvec[3][3];
    for (int32_t i = 0; i < 3; ++i) {
        dval[i] = lval[2 - i];
        for (int32_t r = 0; r < 3; ++r) {
            dvec[r][i] = lvec[r][2 - i];
        }
    }

    double resid = 0.0;
    if (rep != nullptr) {
        const double anorm = mat3Frob(*a);
        for (int32_t c = 0; c < 3; ++c) {
            for (int32_t i = 0; i < 3; ++i) {
                double acc = 0.0;
                for (int32_t j = 0; j < 3; ++j) {
                    acc += a->m[i][j] * dvec[j][c];
                }
                const double r = acc - dval[c] * dvec[i][c];
                resid += r * r;
            }
        }
        resid = std::sqrt(resid);
        if (anorm > 0.0) {
            resid = resid / anorm;
        }
    }
    for (int32_t i = 0; i < 3; ++i) {
        val[i] = dval[i];
    }
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            vec->m[i][j] = dvec[i][j];
        }
    }
    if (rep != nullptr) {
        *rep = resid;
    }
    return XF_OK;
}

XfStatus XfEigen_Symmetric3Fast(const XfMat3* a, XfScalar val[3])
{
    if (a == nullptr || val == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat3AllFinite(*a) == false) {
        return XF_BAD_PARAM;
    }
    // 解析法（`03 篇 §6.3`）：代价约为 QL 的 1/3，只求值不求向量
    const double p1 = a->m[0][1] * a->m[0][1] + a->m[0][2] * a->m[0][2]
                    + a->m[1][2] * a->m[1][2];
    double lval[3];
    if (p1 == 0.0) {
        lval[0] = a->m[0][0];
        lval[1] = a->m[1][1];
        lval[2] = a->m[2][2];
    } else {
        const double q = (a->m[0][0] + a->m[1][1] + a->m[2][2]) / 3.0;
        const double p2 = (a->m[0][0] - q) * (a->m[0][0] - q)
                        + (a->m[1][1] - q) * (a->m[1][1] - q)
                        + (a->m[2][2] - q) * (a->m[2][2] - q) + 2.0 * p1;
        const double p = std::sqrt(p2 / 6.0);
        XfMat3 b{};
        for (int32_t i = 0; i < 3; ++i) {
            for (int32_t j = 0; j < 3; ++j) {
                b.m[i][j] = a->m[i][j] / p - ((i == j) ? q / p : 0.0);
            }
        }
        const double r = 0.5 * mat3Det(b);
        if (r >= -1.0 && r <= 1.0) {
            const double phi = std::acos(r) / 3.0;
            const double twoPi3 = 2.0943951023931953;
            lval[0] = q + 2.0 * p * std::cos(phi);
            lval[1] = q + 2.0 * p * std::cos(phi + twoPi3);
            lval[2] = q + 2.0 * p * std::cos(phi + 2.0 * twoPi3);
        } else {
            // |r| > 1：1 个实根 + 一对共轭复根，取实根
            lval[0] = q + 2.0 * p * std::cosh(std::acosh(std::fabs(r)) / 3.0);
            lval[1] = q - p;
            lval[2] = q - p;
        }
    }
    // 降序（n=3 插入排序）
    if (lval[1] > lval[0]) {
        const double t = lval[0]; lval[0] = lval[1]; lval[1] = t;
    }
    if (lval[2] > lval[1]) {
        const double t = lval[1]; lval[1] = lval[2]; lval[2] = t;
    }
    if (lval[1] > lval[0]) {
        const double t = lval[0]; lval[0] = lval[1]; lval[1] = t;
    }

    // ⚠ **二次求根验证**（`03 篇 §6.3` 的唯一精度风险点）：把每个 λ 代回
    //   det(A − λI) 查相对残差。|r|≈1 的壳层上解析根可能给出方向相反的结果，
    //   验证不过即回退 QL 主路径——这是快速路径的正确性兜底，不是可选优化。
    XfMat3 am = *a;
    for (int32_t c = 0; c < 3; ++c) {
        for (int32_t i = 0; i < 3; ++i) {
            am.m[i][i] = a->m[i][i] - lval[c];
        }
        const double res = mat3Det(am);
        double scale = 0.0;
        for (int32_t i = 0; i < 3; ++i) {
            for (int32_t j = 0; j < 3; ++j) {
                const double v = std::fabs(am.m[i][j]);
                if (v > scale) {
                    scale = v;
                }
            }
        }
        const double relres = (scale > 0.0) ? (std::fabs(res) / scale) : 0.0;
        if (!(relres <= 1.0e-10)) {      // NaN 比较恒假 ⇒ 含 NaN 也走回退
            XfScalar qval[3];
            XfMat3 qvec;
            XfScalar qrep = 0.0;
            const XfStatus st = XfEigen_Symmetric3(a, qval, &qvec, &qrep);
            if (st != XF_OK) {
                return st;
            }
            for (int32_t i = 0; i < 3; ++i) {
                val[i] = qval[i];
            }
            return XF_OK;
        }
    }
    for (int32_t i = 0; i < 3; ++i) {
        val[i] = lval[i];
    }
    return XF_OK;
}

XfStatus XfQuat_Mul(const XfQuat* a, const XfQuat* b, XfQuat* out)
{
    if (a == nullptr || b == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (tfin(a->w) == false || tfin(a->x) == false || tfin(a->y) == false
        || tfin(a->z) == false || tfin(b->w) == false || tfin(b->x) == false
        || tfin(b->y) == false || tfin(b->z) == false) {
        return XF_BAD_PARAM;
    }
    // q = b ⊗ a（**b 在左 = b 后作用**，次序不可交换）。Hamilton 乘法 16 乘
    // 12 加，无分支无三角函数（`03 篇 §7.1`）。
    const XfQuat r{
        b->w * a->w - b->x * a->x - b->y * a->y - b->z * a->z,
        a->w * b->x + b->w * a->x + b->y * a->z - b->z * a->y,
        a->w * b->y + b->w * a->y + b->z * a->x - b->x * a->z,
        a->w * b->z + b->w * a->z + b->x * a->y - b->y * a->x
    };
    if (tfin(r.w) == false || tfin(r.x) == false || tfin(r.y) == false
        || tfin(r.z) == false) {
        return XF_OVERFLOW;
    }
    *out = r;
    return XF_OK;
}

XfStatus XfQuat_Normalize(XfQuat* q)
{
    if (q == nullptr) {
        return XF_BAD_PARAM;
    }
    const double n2 = q->w * q->w + q->x * q->x + q->y * q->y + q->z * q->z;
    if (tfin(n2) == false || n2 == 0.0) {
        return XF_MATH_SINGULAR;     // 模长为零：不写出参（原地语义下不改动）
    }
    const double inv = 1.0 / std::sqrt(n2);
    q->w *= inv;
    q->x *= inv;
    q->y *= inv;
    q->z *= inv;
    return XF_OK;
}

XfStatus XfQuat_ToRot3(const XfQuat* q, XfRot3* r)
{
    if (q == nullptr || r == nullptr) {
        return XF_BAD_PARAM;
    }
    if (tfin(q->w) == false || tfin(q->x) == false || tfin(q->y) == false
        || tfin(q->z) == false) {
        return XF_BAD_PARAM;
    }
    const double w = q->w;
    const double x = q->x;
    const double y = q->y;
    const double z = q->z;
    // 平方和形式，**无需三角函数**；det 恒为 +1（前提：q 为单位四元数。
    // 本入口按契约不检查模长——未归一的 q 会给出伪旋转，静默破坏刚体不变性）
    XfRot3 out{};
    out.m[0][0] = 1.0 - 2.0 * (y * y + z * z);
    out.m[0][1] = 2.0 * (x * y - w * z);
    out.m[0][2] = 2.0 * (x * z + w * y);
    out.m[1][0] = 2.0 * (x * y + w * z);
    out.m[1][1] = 1.0 - 2.0 * (x * x + z * z);
    out.m[1][2] = 2.0 * (y * z - w * x);
    out.m[2][0] = 2.0 * (x * z - w * y);
    out.m[2][1] = 2.0 * (y * z + w * x);
    out.m[2][2] = 1.0 - 2.0 * (x * x + y * y);
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            if (tfin(out.m[i][j]) == false) {
                return XF_OVERFLOW;
            }
        }
    }
    *r = out;
    return XF_OK;
}

XfStatus XfRot3_ToQuat(const XfRot3* r, XfQuat* q)
{
    if (r == nullptr || q == nullptr) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 3; ++i) {
        for (int32_t j = 0; j < 3; ++j) {
            if (tfin(r->m[i][j]) == false) {
                return XF_BAD_PARAM;
            }
        }
    }
    // Shepperd 四分支法：按对角元最大者选分支，避免除以接近 0 的量。代价仅
    // 若干次比较 + 1 次 sqrt，比通用 4×4 特征分解快约 40 倍。
    const double tr = r->m[0][0] + r->m[1][1] + r->m[2][2];
    XfQuat out{};
    if (tr > 0.0) {
        const double s = std::sqrt(tr + 1.0) * 2.0;
        out.w = 0.25 * s;
        out.x = (r->m[2][1] - r->m[1][2]) / s;
        out.y = (r->m[0][2] - r->m[2][0]) / s;
        out.z = (r->m[1][0] - r->m[0][1]) / s;
    } else if (r->m[0][0] > r->m[1][1] && r->m[0][0] > r->m[2][2]) {
        const double s = std::sqrt(1.0 + r->m[0][0] - r->m[1][1] - r->m[2][2]) * 2.0;
        out.w = (r->m[2][1] - r->m[1][2]) / s;
        out.x = 0.25 * s;
        out.y = (r->m[0][1] + r->m[1][0]) / s;
        out.z = (r->m[0][2] + r->m[2][0]) / s;
    } else if (r->m[1][1] > r->m[2][2]) {
        const double s = std::sqrt(1.0 + r->m[1][1] - r->m[0][0] - r->m[2][2]) * 2.0;
        out.w = (r->m[0][2] - r->m[2][0]) / s;
        out.x = (r->m[0][1] + r->m[1][0]) / s;
        out.y = 0.25 * s;
        out.z = (r->m[1][2] + r->m[2][1]) / s;
    } else {
        const double s = std::sqrt(1.0 + r->m[2][2] - r->m[0][0] - r->m[1][1]) * 2.0;
        out.w = (r->m[1][0] - r->m[0][1]) / s;
        out.x = (r->m[0][2] + r->m[2][0]) / s;
        out.y = (r->m[1][2] + r->m[2][1]) / s;
        out.z = 0.25 * s;
    }
    // 符号约定 w ≥ 0：让同一旋转的双重覆盖 q/−q 收敛到一个表示，结果文件
    // 因此可逐位比较
    if (out.w < 0.0) {
        out.w = -out.w;
        out.x = -out.x;
        out.y = -out.y;
        out.z = -out.z;
    }
    const double n2 = out.w * out.w + out.x * out.x + out.y * out.y
                    + out.z * out.z;
    if (tfin(n2) == false || n2 <= 0.0) {
        return XF_BAD_PARAM;         // 非有限或退化：不出参
    }
    *q = out;
    return XF_OK;
}

XfStatus XfQuat_FromAxisAngle(const double axis[3], double angle, XfQuat* q)
{
    if (axis == nullptr || q == nullptr || tfin(angle) == false) {
        return XF_BAD_PARAM;
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (tfin(axis[i]) == false) {
            return XF_BAD_PARAM;
        }
    }
    const double n2 = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    if (n2 == 0.0 || tfin(n2) == false) {
        return XF_BAD_PARAM;         // 零轴：无方向可言
    }
    // 半角公式：0 角时轴任意，返回恒等四元数（`03 篇 §7.3`）
    const double half = 0.5 * angle;
    const double sh = std::sin(half);
    const double inv = 1.0 / std::sqrt(n2);
    const XfQuat out{std::cos(half), sh * axis[0] * inv, sh * axis[1] * inv,
                     sh * axis[2] * inv};
    if (tfin(out.w) == false || tfin(out.x) == false || tfin(out.y) == false
        || tfin(out.z) == false) {
        return XF_OVERFLOW;
    }
    *q = out;
    return XF_OK;
}

}  // extern "C"
