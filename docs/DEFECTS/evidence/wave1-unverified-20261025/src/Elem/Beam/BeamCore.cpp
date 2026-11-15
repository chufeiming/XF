/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Elem/Beam/BeamCore.cpp
 *  模块:   elem（L5） / beam（梁单元族 XF_ELEM_BEAM2 的数值核）
 *  职责:   二节点 3D 梁（6 DOF/节点）的几何约定 · 局部坐标系 · 刚度 / 内力 / 质量 / 形函数槽
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **几何约定（族私有）**：`XfElemGeom` 无节点坐标通道（ADR-05-2）⇒ 本族从
 *        `g->gp[0].dNdx` 复原**轴向与长度**（形函数槽给轴向线性形状函数 ⇒ ∂N₀/∂x
 *        = −t̂/L ⇒ L = 1/‖∂N₀/∂x‖）⇒ 与静态表 `gpNums = 1` **相容**、**无越界读**；
 *        公共面每节点一个 N 值 ⇒ 多自由度单元无法用单个 N 表达 ⇒ **弯曲插值（三次
 *        Hermite）是族内部实现**，不经形函数槽暴露（待裁）。
 *        ★ `XfElemPoint.dNdx` 的布局是 **`[节点][方向]`**（`Mesh.h`：「形函数梯度
 *        ∂N_a/∂x_b（**行主序**，a=节点，b=方向）」）⇒ 取**节点 0** 的梯度向量
 *        （`dNdx[0][0..2]`）才是轴向；**节点 1** 的梯度给出**反向**轴（⇒ 局部 x 轴
 *        与节点序相反 ⇒ 旋转自由度的符号映射翻转 ⇒ 全局弯曲耦合项符号错）。
 *      ★ **材料 / 截面约定（族私有）**：`matCtx` = `const double[2] = {E, G}`（SI Pa；
 *        公共头无梁材料结构 ⇒ 待裁）；`g->section` 按 `Elem/Beam.h` 解释为
 *        `const XfBeamSection*`（**逐单元** ⇒ 同族多截面共存）。
 *      ★ **局部轴的确定性规则**（提案 Q-9 的落地）：t̂（见上）；参考向量优先取
 *        `g->dir`（可空 ⇒ 全局 +X），与 t̂ 近乎平行时依次退到 +Y、+Z；y = normalize(
 *        ref − (ref·t̂)·t̂)；z = t̂ × y ⇒ 右-handed。⚠ **惯量归属随之确定**：X 向梁
 *        （无 `dir`）⇒ 局部系 = (X, Y, Z) ⇒ **全局 Y 向弯曲用 `izz`**、Z 向用 `iyy`。
 *      ★ **理论口径**：EB = Φ = 0；Timoshenko = Φ = 12EI/(G·κ·As·L²) ⇒ 同一套矩阵按
 *        Φ 退化 ⇒ 两口径同源可比（BM-3 的前提）。
 *------------------------------------------------------------------------------
 *  依赖:   elem/beam、elem/elemkernel、mesh/mesh
 *  导出:   xfBeamBuildMatrix（族内部接口：装配 12×12 刚度 / 质量阵）
 *  不变量: 刚度对称（除 J = 0 的 drilling 自由度外正定）；失败一律**不写**出参
 *  线程:   无状态（族私有 ctx 恒为 NULL ⇒ 纯函数）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `BEAM2-VTABLE-IMPL`：梁的可解面 —— 数值核）
 *============================================================================*/
#include "XF/Elem/Beam.h"
#include "XF/Elem/ElemKernel.h"
#include "XF/Mesh/Mesh.h"

#include <cmath>

namespace {

/// 族静态常量（与 `XfElemInfo` 的 BEAM2 行一致：2 节点 · 6 DOF/节点）
constexpr int32_t kNodes = 2;
constexpr int32_t kDofPerNode = 6;
constexpr int32_t kDof = kNodes * kDofPerNode;   ///< 单元自由度总数（12）

/// 截面自洽性检查（A ≤ 0 / I ≤ 0 / J < 0 / As < 0 / κ < 0 / 未知口径）
bool SectionValid(const XfBeamSection& s)
{
    if (!(s.area > 0.0) || !(s.iyy > 0.0) || !(s.izz > 0.0)) {
        return false;
    }
    if (s.j < 0.0 || s.asy < 0.0 || s.asz < 0.0 || s.kappa < 0.0) {
        return false;
    }
    return s.model == XF_BEAM_EULER_BERNOLLI || s.model == XF_BEAM_TIMOSHENKO;
}

/// 由 `gp[0].dNdx` 与参考向量确定局部坐标系（确定性；退化 ⇒ 失败）
/// @param axis 输出：axis[0] = t̂（轴向）· axis[1] = y · axis[2] = z
bool BuildFrame(const XfElemGeom* g, double axis[3][3], double* len)
{
    const XfElemPoint& p = g->gp[0];
    // ★ `dNdx` 布局 = **[节点][方向]**（`Mesh.h`：「∂N_a/∂x_b（行主序，a=节点，
    //   b=方向）」）⇒ 取**节点 0** 的梯度向量 = ∂N₀/∂x。
    const double gr[3] = {p.dNdx[0][0], p.dNdx[0][1], p.dNdx[0][2]};   // ∂N₀/∂x
    const double n = std::sqrt(gr[0] * gr[0] + gr[1] * gr[1] + gr[2] * gr[2]);
    const double l = 1.0 / n;
    if (!(n > 0.0) || !(l > 0.0) || !std::isfinite(l)) {
        return false;   // 退化轴（零长 / 非有限）
    }
    for (int32_t i = 0; i < 3; ++i) {
        axis[0][i] = -gr[i] / n;   // t̂：节点 0 → 节点 1
    }
    double cand[3][3] = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}};
    if (g->dir != nullptr) { for (int32_t i = 0; i < 3; ++i) { cand[0][i] = g->dir[i]; } }
    for (int32_t c = 0; c < 3; ++c) {
        const double dt = cand[c][0] * axis[0][0] + cand[c][1] * axis[0][1]
                        + cand[c][2] * axis[0][2];
        double v[3];
        for (int32_t i = 0; i < 3; ++i) {
            v[i] = cand[c][i] - dt * axis[0][i];
        }
        const double m = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (m > 1e-9) {
            for (int32_t i = 0; i < 3; ++i) {
                axis[1][i] = v[i] / m;   // y
            }
            axis[2][0] = axis[0][1] * axis[1][2] - axis[0][2] * axis[1][1];
            axis[2][1] = axis[0][2] * axis[1][0] - axis[0][0] * axis[1][2];
            axis[2][2] = axis[0][0] * axis[1][1] - axis[0][1] * axis[1][0];
            *len = l;
            return true;
        }
    }
    return false;   // 参考向量与轴完全共线且无备选（理论上不可达）
}

/// 二维弯曲子块（4×4，行主序）：DOF 序 (d1, r1, d2, r2)
/// @param ei E·I（弯曲刚度）  @param gas G·As（剪切刚度）
/// @param timo true ⇒ Timoshenko（Φ > 0）；false ⇒ Euler-Bernoulli（Φ = 0）
/// @param sgn +1（x-y 平面：v' = θz）/ −1（x-z 平面：w' = −θy）
void BendBlock(double ei, double gas, double len, bool timo, double sgn, double* b)
{
    const double phi = timo ? (12.0 * ei / (gas * len * len)) : 0.0;
    const double c = ei / ((1.0 + phi) * len * len * len);
    const double l = len;
    const double l2 = len * len;
    b[0]  =  c * 12.0;            b[1]  =  sgn * c * 6.0 * l;
    b[2]  = -c * 12.0;            b[3]  =  sgn * c * 6.0 * l;
    b[4]  =  sgn * c * 6.0 * l;    b[5]  =  c * (4.0 + phi) * l2;
    b[6]  = -sgn * c * 6.0 * l;    b[7]  =  c * (2.0 - phi) * l2;
    b[8]  = -c * 12.0;            b[9]  = -sgn * c * 6.0 * l;
    b[10] =  c * 12.0;            b[11] = -sgn * c * 6.0 * l;
    b[12] =  sgn * c * 6.0 * l;    b[13] =  c * (2.0 - phi) * l2;
    b[14] = -sgn * c * 6.0 * l;    b[15] =  c * (4.0 + phi) * l2;
}

/// 把 4×4 弯曲子块散点进 12×12 局部阵（DOF 序 (d1, r1, d2, r2)）
void Scatter4(double* m, const int32_t* idx, const double* b4)
{
    for (int32_t i = 0; i < 4; ++i) {
        for (int32_t j = 0; j < 4; ++j) {
            m[idx[i] * kDof + idx[j]] += b4[4 * i + j];
        }
    }
}

/// 装配 2×2 对角子块 k·[[1,−1],[−1,1]]（轴向 / 扭转）
void AddPair(double* m, int32_t i0, int32_t i1, double k)
{
    m[i0 * kDof + i0] += k;
    m[i1 * kDof + i1] += k;
    m[i0 * kDof + i1] -= k;
    m[i1 * kDof + i0] -= k;
}

/// 装配 2×2 一致质量子块 k·[[2,1],[1,2]]（轴向 / 扭转）
void AddPairMass(double* m, int32_t i0, int32_t i1, double k)
{
    m[i0 * kDof + i0] += 2.0 * k;
    m[i1 * kDof + i1] += 2.0 * k;
    m[i0 * kDof + i1] += k;
    m[i1 * kDof + i0] += k;
}

/// 局部刚度（12×12，行主序；DOF 序：每节点 u,v,w,θx,θy,θz）
void LocalStiffness(double len, const XfBeamSection& sec, double e, double gm, double* kl)
{
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        kl[i] = 0.0;
    }
    const bool timo = (sec.model == XF_BEAM_TIMOSHENKO);
    const double kappa = (sec.kappa > 0.0) ? sec.kappa : (5.0 / 6.0);   // 剪切修正系数
    const double asy = (sec.asy > 0.0) ? sec.asy : sec.area;
    const double asz = (sec.asz > 0.0) ? sec.asz : sec.area;
    AddPair(kl, 0, 6, e * sec.area / len);                 // 轴向 EA/L
    AddPair(kl, 3, 9, (sec.j > 0.0) ? (gm * sec.j / len) : 0.0);   // 扭转 GJ/L
    double bxy[16];
    double bxz[16];
    // 剪切刚度 = G·κ·As（`Beam.h`：κ = 0 ⇒ 取 5/6）
    BendBlock(e * sec.izz, gm * kappa * asy, len, timo, 1.0, bxy);   // x-y ⇒ Izz / Asy
    BendBlock(e * sec.iyy, gm * kappa * asz, len, timo, -1.0, bxz);  // x-z ⇒ Iyy / Asz
    const int32_t ixy[4] = {1, 5, 7, 11};    // (v1, θz1, v2, θz2)
    const int32_t ixz[4] = {2, 4, 8, 10};    // (w1, θy1, w2, θy2)
    Scatter4(kl, ixy, bxy);
    Scatter4(kl, ixz, bxz);
}

/// 局部一致质量（12×12，行主序；弯曲部分按 Euler-Bernoulli 一致质量阵）
void LocalMass(double len, const XfBeamSection& sec, double rho, double* ml)
{
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ml[i] = 0.0;
    }
    AddPairMass(ml, 0, 6, rho * sec.area * len / 6.0);      // 轴向
    AddPairMass(ml, 3, 9, (sec.j > 0.0) ? (rho * sec.j * len / 6.0) : 0.0);
    const double l = len;
    const double l2 = len * len;
    const double mb = rho * sec.area * len / 420.0;          // 弯曲（Hermite 一致阵）
    const double m4[16] = {156.0, 22.0 * l, 54.0, -13.0 * l,
                            22.0 * l, 4.0 * l2, 13.0 * l, -3.0 * l2,
                            54.0, 13.0 * l, 156.0, -22.0 * l,
                            -13.0 * l, -3.0 * l2, -22.0 * l, 4.0 * l2};
    // x-z 平面的旋转自由度取负号（w' = −θy）⇒ 仅「恰含一个转角下标」的项反号
    const double mask[16] = {1.0, -1.0, 1.0, -1.0,
                             -1.0, 1.0, -1.0, 1.0,
                             1.0, -1.0, 1.0, -1.0,
                             -1.0, 1.0, -1.0, 1.0};
    double bxy[16];
    double bxz[16];
    for (int32_t i = 0; i < 16; ++i) {
        bxy[i] = mb * m4[i];
        bxz[i] = mb * m4[i] * mask[i];
    }
    const int32_t ixy[4] = {1, 5, 7, 11};
    const int32_t ixz[4] = {2, 4, 8, 10};
    Scatter4(ml, ixy, bxy);
    Scatter4(ml, ixz, bxz);
}

/// 局部 → 全局：K_g = R·K_l·Rᵀ（u_g = R·u_l、f_g = R·f_l ⇒ K_g = R·K_l·Rᵀ）
/// 每个 3×3 块都是 R ⇒ 分块做 R·K·Rᵀ
void Transform(const double* kl, const double axis[3][3], double* kg)
{
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        kg[i] = 0.0;
    }
    double r[3][3];
    for (int32_t j = 0; j < 3; ++j) {
        for (int32_t i = 0; i < 3; ++i) {
            r[i][j] = axis[j][i];   // R[i][j]：局部轴 j 的全局分量 i
        }
    }
    for (int32_t a = 0; a < 4; ++a) {
        for (int32_t b = 0; b < 4; ++b) {
            const int32_t ra = 6 * (a / 2) + 3 * (a % 2);
            const int32_t cb = 6 * (b / 2) + 3 * (b % 2);
            double tmp[3][3] = {};
            for (int32_t i = 0; i < 3; ++i) {
                for (int32_t j = 0; j < 3; ++j) {
                    const double v = kl[(ra + i) * kDof + (cb + j)];
                    for (int32_t k = 0; k < 3; ++k) {
                        tmp[i][k] += v * r[j][k];
                    }
                }
            }
            for (int32_t i = 0; i < 3; ++i) {
                for (int32_t j = 0; j < 3; ++j) {
                    double s = 0.0;
                    for (int32_t k = 0; k < 3; ++k) {
                        s += r[i][k] * tmp[k][j];   // R·(K·Rᵀ)
                    }
                    kg[(ra + i) * kDof + (cb + j)] = s;
                }
            }
        }
    }
}

/// 几何上下文的公共校验（节点数 / DOF 宽度 / 层数 / 截面 / 坐标系）
int32_t CheckGeom(const XfElemGeom* g, int32_t dofNums, XfBeamSection* sec,
                  double axis[3][3], double* len)
{
    if (g == nullptr || dofNums != kDof) {
        return XF_BAD_PARAM;
    }
    if (g->nodeNums != kNodes || g->dofPerNode != kDofPerNode || g->layerNums != 1) {
        return XF_ELEM_GEOM_MISMATCH;
    }
    if (g->gp == nullptr) {
        return XF_ELEM_GEOM_MISMATCH;
    }
    if (g->section == nullptr) {
        return XF_BAD_PARAM;
    }
    *sec = *static_cast<const XfBeamSection*>(g->section);
    if (!SectionValid(*sec)) {
        return XF_INVALID_DATA;
    }
    return BuildFrame(g, axis, len) ? XF_OK : XF_ELEM_GEOM_MISMATCH;
}

}  // namespace

extern "C" {

/// 族内部接口：装配 12×12 单元矩阵（`mass` = true ⇒ 一致质量阵，忽略 `mat`）
/// @param mat  材料视图 {E, G}（SI Pa；仅刚度用）
/// @param out  出参（行主序 12×12）；失败**不写**
int32_t xfBeamBuildMatrix(const XfElemGeom* g, const double* mat, double rho,
                          bool mass, int32_t dofNums, double* out)
{
    if (out == nullptr || dofNums != kDof) {
        return XF_BAD_PARAM;
    }
    if (!mass && mat == nullptr) {
        return XF_BAD_PARAM;
    }
    XfBeamSection sec;
    double axis[3][3];
    double len = 0.0;
    const int32_t rc = CheckGeom(g, dofNums, &sec, axis, &len);
    if (rc != XF_OK) {
        return rc;
    }
    if (mass) {
        if (!(rho > 0.0)) { return XF_INVALID_DATA; }
        double ml[kDof * kDof];
        LocalMass(len, sec, rho, ml);
        Transform(ml, axis, out);
        return XF_OK;
    }
    if (!(mat[0] > 0.0) || !(mat[1] > 0.0)) { return XF_INVALID_DATA; }
    double kl[kDof * kDof];
    LocalStiffness(len, sec, mat[0], mat[1], kl);
    Transform(kl, axis, out);
    return XF_OK;
}

}  // extern "C"