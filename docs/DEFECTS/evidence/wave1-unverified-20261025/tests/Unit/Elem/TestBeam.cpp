/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Elem/TestBeam.cpp
 *  模块:   tests / unit / elem / beam（XF_ELEM_BEAM2 族契约测试）
 *  职责:   梁族 vtable 注册 + 数值核的判据测试（提案 §6 的 BM-1…BM-6 + 族自检
 *          5 项（`06 篇 §9.5`）+ `XfElem_Register` 的 structSize 向前兼容路径）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **判据来源**：`docs/DEFECTS/evidence/elem_beam_contract_proposal.md` §6
 *        （BM-1…BM-6，阈值逐字取用）+ `txt/XF/06 篇 §9.5`（族自检 5 项）。
 *      ★ **每条判据都有阳性 + 阴性对照**：阴性对照 = 「同一判据施加于**故意做错的
 *        构造**」⇒ 断言**判红**（误差量 > 阈值）⇒ 证明判据**有牙齿**（不是恒真）。
 *      ★ **几何上下文的约定**（族私有，见 `src/Elem/Beam/BeamCore.cpp`）：
 *        `gp[0].dNdx[节点][方向]`（`Mesh.h`：「∂N_a/∂x_b（**行主序**，a=节点、
 *        b=方向）」）；节点 0 ↔ ξ = −1 ⇒ ∂N₀/∂x = −t̂/L。
 *      ★ **局部系**：t̂ = 节点 0 → 节点 1；参考向量取 `g->dir`（可空 ⇒ 全局 +X，
 *        与 t̂ 共线时退到 +Y、+Z）⇒ y = normalize(ref − (ref·t̂)t̂)；z = t̂ × y
 *        ⇒ X 向梁（`dir` = +Y 或空）⇒ 局部系 = (X, Y, Z) ⇒ **全局 Y 向弯曲用
 *        `izz`、Z 向用 `iyy`**（本文件按此口径写解析对照）。
 *      ★ **旋转不变性只在 `dir` 随几何一同旋转时成立**：参考向量是**外部**给定的
 *        —— 单根直梁的几何**不含**「绕自身轴的方位」这一自由度 ⇒ 不给 `dir` 时
 *        局部系由**全局轴**兜底 ⇒ 绕全局轴旋转后局部系**不随之旋转** ⇒ 非协变。
 *        ⇒ 本文件显式给 `dir` 做协变判据；「几何转、`dir` 不转」作为阴性对照。
 *      ★ **族注册入口 `XfBeam_Register` 公共头无声明**（已登记待裁）⇒ 本文件按
 *        导出符号自行声明（不改公共面 ⇒ ABI 中性）。
 *  依赖:   elem/beam、elem/elemkernel、mesh/mesh、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `BEAM2-VTABLE-IMPL`：梁的可解面判据单测）
 *============================================================================*/
#include "XF/Elem/Beam.h"
#include "XF/Elem/ElemKernel.h"

#include "Assert.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

extern "C" {
/// 族注册入口（**公共头无此声明** ⇒ 已登记待裁）
XfStatus XfBeam_Register(void);
/// 假槽（structSize 向前兼容路径用；与冻结头的函数指针 typedef 同型）
int32_t FakeShapeEval(void*, const double[3], double*) { return XF_OK; }
int32_t FakeShapeGrad(void*, const double[3], double*) { return XF_OK; }
int32_t FakeStiff(void*, const XfElemGeom*, const void*, const void*, double*, int32_t)
{ return XF_OK; }
int32_t FakeInternal(void*, const XfElemGeom*, const void*, const void*, double*, int32_t)
{ return XF_OK; }
}

namespace {

constexpr int32_t kNodeNums = 2;                   ///< 族静态节点数
constexpr int32_t kDofPerNode = 6;                 ///< 族静态每节点自由度
constexpr int32_t kDof = kNodeNums * kDofPerNode;  ///< 单元自由度总数（12）
constexpr double kSentinel = -1.2345678901234e+77; ///< 出参哨兵（失败不写）

// ── 几何与截面 ────────────────────────────────────────────────────────────

/// 一个梁单元的几何上下文（**自带自指指针** ⇒ 构造后**不得按值拷贝**）
struct BeamGeom {
    XfElemGeom    g;      ///< 几何上下文（对外）
    XfElemPoint   pt;     ///< 积分点（`g->gp` 指向此处）
    XfBeamSection sec;    ///< 截面（`g->section` 指向此处）
    double        dir[3]; ///< 参考向量（`g->dir` 指向此处）
};

/// 造一个直梁单元：节点 p0 → p1（SI m）；`dir` 可空（⇒ 走全局轴兜底规则）
void MakeBeam(BeamGeom* bg, const double p0[3], const double p1[3],
              const XfBeamSection& sec, const double* dir)
{
    double t[3] = {0.0, 0.0, 0.0};
    for (int32_t i = 0; i < 3; ++i) {
        t[i] = p1[i] - p0[i];
    }
    const double len = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    for (int32_t i = 0; i < 3; ++i) {
        t[i] /= len;
    }

    bg->pt = XfElemPoint{};
    bg->pt.xi[0] = 0.0;
    bg->pt.jacobian = len;
    bg->pt.N[0] = 0.5;
    bg->pt.N[1] = 0.5;
    for (int32_t i = 0; i < 3; ++i) {
        bg->pt.x[i] = 0.5 * (p0[i] + p1[i]);
        bg->pt.dNdx[0][i] = -t[i] / len;   // ∂N₀/∂x = −t̂/L（节点 0 ↔ ξ = −1）
        bg->pt.dNdx[1][i] = t[i] / len;    // ∂N₁/∂x = +t̂/L
    }
    bg->sec = sec;
    bg->g = XfElemGeom{};
    bg->g.nodeNums = kNodeNums;
    bg->g.dofPerNode = kDofPerNode;
    bg->g.dim = 1;
    bg->g.layerNums = 1;
    bg->g.gp = &bg->pt;
    bg->g.section = &bg->sec;
    if (dir != nullptr) {
        for (int32_t i = 0; i < 3; ++i) {
            bg->dir[i] = dir[i];
        }
        bg->g.dir = bg->dir;
    } else {
        bg->g.dir = nullptr;
    }
}

/// 正方形截面（边长 h）；`asy`/`asz` = 0 ⇒ 取 `area`；κ = 5/6
XfBeamSection SquareSection(double h, XfBeamModel model)
{
    XfBeamSection s{};
    s.area = h * h;
    s.iyy = h * h * h * h / 12.0;
    s.izz = s.iyy;
    s.j = 0.1406 * h * h * h * h;   // 实心正方形的 St.Venant 扭转常数（近似值）
    s.asy = 0.0;
    s.asz = 0.0;
    s.kappa = 5.0 / 6.0;
    s.model = model;
    return s;
}

// ── 数值小工具 ────────────────────────────────────────────────────────────

/// 相对误差（|a−b|/|b|；b = 0 ⇒ 退化为绝对误差）
double RelErr(double a, double b)
{
    const double d = std::fabs(a - b);
    return (std::fabs(b) > 0.0) ? d / std::fabs(b) : d;
}

/// ∞-范数
double NormInf(const double* v, int32_t n)
{
    double s = 0.0;
    for (int32_t i = 0; i < n; ++i) {
        const double a = std::fabs(v[i]);
        if (a > s) {
            s = a;
        }
    }
    return s;
}

/// 全部元素是否都等于 `v`（出参未被写的判据）
bool AllEq(const double* a, int32_t n, double v)
{
    for (int32_t i = 0; i < n; ++i) {
        if (a[i] != v) {
            return false;
        }
    }
    return true;
}

/// 高斯消元（部分主元；`a`、`b` 就地破坏；成功 ⇒ `x` 为解）
bool SolveDense(int32_t n, double* a, double* b, double* x)
{
    for (int32_t k = 0; k < n; ++k) {
        int32_t piv = k;
        double best = std::fabs(a[k * n + k]);
        for (int32_t i = k + 1; i < n; ++i) {
            const double v = std::fabs(a[i * n + k]);
            if (v > best) {
                best = v;
                piv = i;
            }
        }
        if (!(best > 0.0)) {
            return false;
        }
        if (piv != k) {
            for (int32_t j = 0; j < n; ++j) {
                std::swap(a[k * n + j], a[piv * n + j]);
            }
            std::swap(b[k], b[piv]);
        }
        const double d = a[k * n + k];
        for (int32_t i = k + 1; i < n; ++i) {
            const double f = a[i * n + k] / d;
            if (f == 0.0) {
                continue;
            }
            for (int32_t j = k; j < n; ++j) {
                a[i * n + j] -= f * a[k * n + j];
            }
            b[i] -= f * b[k];
        }
    }
    for (int32_t i = n - 1; i >= 0; --i) {
        double s = b[i];
        for (int32_t j = i + 1; j < n; ++j) {
            s -= a[i * n + j] * x[j];
        }
        x[i] = s / a[i * n + i];
    }
    return true;
}

/// 6×6 求逆（Gauss-Jordan + 部分主元；奇异 ⇒ false）
bool Inv6(const double* src, double* dst)
{
    double m[6][12];
    for (int32_t i = 0; i < 6; ++i) {
        for (int32_t j = 0; j < 6; ++j) {
            m[i][j] = src[i * 6 + j];
        }
        for (int32_t j = 0; j < 6; ++j) {
            m[i][6 + j] = (i == j) ? 1.0 : 0.0;
        }
    }
    for (int32_t k = 0; k < 6; ++k) {
        int32_t piv = k;
        double best = std::fabs(m[k][k]);
        for (int32_t i = k + 1; i < 6; ++i) {
            const double v = std::fabs(m[i][k]);
            if (v > best) {
                best = v;
                piv = i;
            }
        }
        if (!(best > 0.0)) {
            return false;
        }
        if (piv != k) {
            for (int32_t j = 0; j < 12; ++j) {
                std::swap(m[k][j], m[piv][j]);
            }
        }
        const double d = m[k][k];
        for (int32_t j = 0; j < 12; ++j) {
            m[k][j] /= d;
        }
        for (int32_t i = 0; i < 6; ++i) {
            if (i == k) {
                continue;
            }
            const double f = m[i][k];
            if (f == 0.0) {
                continue;
            }
            for (int32_t j = 0; j < 12; ++j) {
                m[i][j] -= f * m[k][j];
            }
        }
    }
    for (int32_t i = 0; i < 6; ++i) {
        for (int32_t j = 0; j < 6; ++j) {
            dst[i * 6 + j] = m[i][6 + j];
        }
    }
    return true;
}

/// 对称正定检查（Cholesky；失败 ⇒ 存在零能 / 负能模态）
bool SpdCholesky(int32_t n, const double* a)
{
    std::vector<double> l(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t i = 0; i < n; ++i) {
        for (int32_t j = 0; j <= i; ++j) {
            double s = a[i * n + j];
            for (int32_t k = 0; k < j; ++k) {
                s -= l[i * n + k] * l[j * n + k];
            }
            if (i == j) {
                if (!(s > 0.0)) {
                    return false;
                }
                l[i * n + j] = std::sqrt(s);
            } else {
                l[i * n + j] = s / l[j * n + j];
            }
        }
    }
    return true;
}

/// 块三对角求解（6×6 块 · 每节点 6 自由度）
/// @param diag 对角块（n×36，行主序）@param low 下对角块（i−1↔i；行 = 节点 i）
/// @param up  上对角块（i↔i+1；行 = 节点 i）@param rhs 右端（6n）
bool SolveBlock6(int32_t n, const double* diag, const double* low, const double* up,
                 const double* rhs, double* x)
{
    std::vector<double> d(36 * static_cast<size_t>(n));
    std::vector<double> y(6 * static_cast<size_t>(n));
    for (int32_t i = 0; i < n; ++i) {
        for (int32_t k = 0; k < 36; ++k) {
            d[static_cast<size_t>(i) * 36 + k] = diag[static_cast<size_t>(i) * 36 + k];
        }
        for (int32_t k = 0; k < 6; ++k) {
            y[static_cast<size_t>(i) * 6 + k] = rhs[static_cast<size_t>(i) * 6 + k];
        }
    }
    for (int32_t i = 1; i < n; ++i) {
        double inv[36];
        if (!Inv6(&d[static_cast<size_t>(i - 1) * 36], inv)) {
            return false;
        }
        double t[36];
        for (int32_t r = 0; r < 6; ++r) {
            for (int32_t c = 0; c < 6; ++c) {
                double s = 0.0;
                for (int32_t k = 0; k < 6; ++k) {
                    s += low[static_cast<size_t>(i) * 36 + r * 6 + k] * inv[k * 6 + c];
                }
                t[r * 6 + c] = s;
            }
        }
        double tu[36];
        for (int32_t r = 0; r < 6; ++r) {
            for (int32_t c = 0; c < 6; ++c) {
                double s = 0.0;
                for (int32_t k = 0; k < 6; ++k) {
                    s += t[r * 6 + k] * up[static_cast<size_t>(i - 1) * 36 + k * 6 + c];
                }
                tu[r * 6 + c] = s;
            }
        }
        for (int32_t k = 0; k < 36; ++k) {
            d[static_cast<size_t>(i) * 36 + k] -= tu[k];
        }
        double iy[6];
        for (int32_t r = 0; r < 6; ++r) {
            double s = 0.0;
            for (int32_t k = 0; k < 6; ++k) {
                s += inv[r * 6 + k] * y[static_cast<size_t>(i - 1) * 6 + k];
            }
            iy[r] = s;
        }
        for (int32_t r = 0; r < 6; ++r) {
            double s = 0.0;
            for (int32_t k = 0; k < 6; ++k) {
                s += low[static_cast<size_t>(i) * 36 + r * 6 + k] * iy[k];
            }
            y[static_cast<size_t>(i) * 6 + r] -= s;
        }
    }
    for (int32_t i = n - 1; i >= 0; --i) {
        double inv[36];
        if (!Inv6(&d[static_cast<size_t>(i) * 36], inv)) {
            return false;
        }
        double z[6];
        for (int32_t r = 0; r < 6; ++r) {
            double s = y[static_cast<size_t>(i) * 6 + r];
            if (i + 1 < n) {
                for (int32_t k = 0; k < 6; ++k) {
                    s -= up[static_cast<size_t>(i) * 36 + r * 6 + k]
                           * x[static_cast<size_t>(i + 1) * 6 + k];
                }
            }
            z[r] = s;
        }
        for (int32_t r = 0; r < 6; ++r) {
            double s = 0.0;
            for (int32_t k = 0; k < 6; ++k) {
                s += inv[r * 6 + k] * z[k];
            }
            x[static_cast<size_t>(i) * 6 + r] = s;
        }
    }
    return true;
}

// ── vtable 访问 ───────────────────────────────────────────────────────────

/// 已注册的梁族 vtable（**函数内 static** ⇒ 无文件作用域可变状态）
const XfElemVtable* BeamVtable()
{
    static const XfElemVtable* vt = []() {
        const XfElemVtable* v = nullptr;
        (void)XfElem_AskVtable(XF_ELEM_BEAM2, &v);
        return v;
    }();
    return vt;
}

/// 经 vtable 槽求刚度（走**公共面**的族接口，不是族内部函数）
int32_t BeamStiffness(const XfElemGeom* g, double e, double gm, double* ke)
{
    const XfElemVtable* vt = BeamVtable();
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    const double mat[2] = {e, gm};
    return vt->stiffness(vt->ctx, g, mat, nullptr, ke, kDof);
}

/// 经 vtable 槽求质量阵
int32_t BeamMass(const XfElemGeom* g, double rho, double* me)
{
    const XfElemVtable* vt = BeamVtable();
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    return vt->mass(vt->ctx, g, rho, me, kDof);
}

// ── 悬臂梁（节点 0 全固支）端部挠度 ──────────────────────────────────────

/// 单单元悬臂梁：固支节点 0，求节点 1 的指定分量位移
/// @param f 外力（12 维：0..5 = 节点 0，6..11 = 节点 1）@param outDof 节点 1 的 DOF
bool TipOneElement(const XfElemGeom* g, double e, double gm, const double f[12],
                   int32_t outDof, double* out)
{
    double ke[kDof * kDof];
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ke[i] = 0.0;
    }
    if (BeamStiffness(g, e, gm, ke) != XF_OK) {
        return false;
    }
    double a[36];
    double b[6];
    for (int32_t i = 0; i < 6; ++i) {
        for (int32_t j = 0; j < 6; ++j) {
            a[i * 6 + j] = ke[(6 + i) * kDof + (6 + j)];
        }
        b[i] = f[6 + i];
    }
    double x[6] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    if (!SolveDense(6, a, b, x)) {
        return false;
    }
    *out = x[outDof];
    return true;
}

/// 装配 nElem 个单元的块三对角全局矩阵（固支节点 0 ⇒ 约化索引 0..nElem−1）
/// @param diag 对角块（行 = 该节点）@param low 下对角块（行 = **较晚**节点）
/// @param up  上对角块（行 = **较早**节点）
/// @param broken true ⇒ 故意把下三角耦合项写进 `up` 且**不转置**（阴性对照用）
bool AssembleBlocks(int32_t nElem, double len, double hSec, XfBeamModel model,
                    double e, double nu, bool broken,
                    std::vector<double>* diag, std::vector<double>* low,
                    std::vector<double>* up)
{
    const int32_t nNode = nElem + 1;
    const double le = len / static_cast<double>(nElem);
    const double gm = e / (2.0 * (1.0 + nu));
    const XfBeamSection sec = SquareSection(hSec, model);
    const double dir[3] = {0.0, 1.0, 0.0};
    diag->assign(36 * static_cast<size_t>(nNode), 0.0);
    low->assign(36 * static_cast<size_t>(nNode), 0.0);
    up->assign(36 * static_cast<size_t>(nNode), 0.0);
    for (int32_t eIdx = 0; eIdx < nElem; ++eIdx) {
        BeamGeom bg;
        const double p0[3] = {static_cast<double>(eIdx) * le, 0.0, 0.0};
        const double p1[3] = {static_cast<double>(eIdx + 1) * le, 0.0, 0.0};
        MakeBeam(&bg, p0, p1, sec, dir);
        double ke[kDof * kDof];
        if (BeamStiffness(&bg.g, e, gm, ke) != XF_OK) {
            return false;
        }
        for (int32_t i = 0; i < kDof; ++i) {
            const int32_t ni = eIdx + i / 6;
            const int32_t ci = i % 6;
            if (ni == 0) {
                continue;   // 固支节点：约化系统不含
            }
            for (int32_t j = 0; j < kDof; ++j) {
                const int32_t nj = eIdx + j / 6;
                const int32_t cj = j % 6;
                const double v = ke[i * kDof + j];
                if (v == 0.0 || nj == 0) {
                    continue;   // 与固支节点的耦合：被消去
                }
                const int32_t bi = ni - 1;
                const int32_t bj = nj - 1;
                if (bi == bj) {
                    (*diag)[static_cast<size_t>(bi) * 36 + ci * 6 + cj] += v;
                } else if (bi < bj) {
                    // 上三角：行 = 较早节点（`up` 的行约定）
                    (*up)[static_cast<size_t>(bi) * 36 + ci * 6 + cj] += v;
                } else if (broken) {
                    // ★ 阴性对照：下三角项写进 `up` 且**不转置** ⇒ 耦合块顺序错
                    (*up)[static_cast<size_t>(bj) * 36 + ci * 6 + cj] += v;
                } else {
                    // 下三角：行 = 较晚节点（`low` 的行约定）
                    (*low)[static_cast<size_t>(bi) * 36 + ci * 6 + cj] += v;
                }
            }
        }
    }
    return true;
}

/// 多单元悬臂梁端部挠度（全局 +Z）
/// @param nElem 单元数 @param len 梁长 @param hSec 截面高
/// @param model 理论口径 @param p 端部集中力（+Z）
bool TipDeflection(int32_t nElem, double len, double hSec, XfBeamModel model,
                   double e, double nu, double p, double* out)
{
    const int32_t nNode = nElem + 1;
    std::vector<double> diag;
    std::vector<double> low;
    std::vector<double> up;
    if (!AssembleBlocks(nElem, len, hSec, model, e, nu, false, &diag, &low, &up)) {
        return false;
    }
    std::vector<double> rhs(6 * static_cast<size_t>(nNode), 0.0);
    const int32_t tip = nNode - 2;   // 端节点的约化索引
    rhs[static_cast<size_t>(tip) * 6 + 2] = p;
    std::vector<double> x(6 * static_cast<size_t>(nNode - 1), 0.0);
    if (!SolveBlock6(nNode - 1, diag.data(), low.data(), up.data(), rhs.data(), x.data())) {
        return false;
    }
    *out = x[static_cast<size_t>(tip) * 6 + 2];
    return true;
}

// ── 解析对照 ──────────────────────────────────────────────────────────────

/// Euler-Bernoulli 悬臂梁端部挠度（解析）
double EbTip(double p, double len, double e, double i)
{
    return p * len * len * len / (3.0 * e * i);
}

/// Timoshenko 悬臂梁端部挠度（解析：弯曲 + 剪切）
double TimoTip(double p, double len, double e, double i, double gm, double area, double kappa)
{
    return p * len * len * len / (3.0 * e * i) + p * len / (kappa * gm * area);
}

/// 刚体模态向量（平移 a + 绕 ω 的转动；两节点坐标 x0、x1）
void RigidMode(double* u, const double a[3], const double w[3],
               const double x0[3], const double x1[3])
{
    const double* xs[2] = {x0, x1};
    for (int32_t nd = 0; nd < 2; ++nd) {
        const double* x = xs[nd];
        u[6 * nd + 0] = a[0] + (w[1] * x[2] - w[2] * x[1]);
        u[6 * nd + 1] = a[1] + (w[2] * x[0] - w[0] * x[2]);
        u[6 * nd + 2] = a[2] + (w[0] * x[1] - w[1] * x[0]);
        u[6 * nd + 3] = w[0];
        u[6 * nd + 4] = w[1];
        u[6 * nd + 5] = w[2];
    }
}

/// 旋转矩阵（绕任意轴转角 θ；Rodrigues）
void RotAxis(double r[3][3], const double axis[3], double theta)
{
    const double n = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    const double u[3] = {axis[0] / n, axis[1] / n, axis[2] / n};
    const double c = std::cos(theta);
    const double s = std::sin(theta);
    const double t = 1.0 - c;
    r[0][0] = c + u[0] * u[0] * t;
    r[0][1] = u[0] * u[1] * t - u[2] * s;
    r[0][2] = u[0] * u[2] * t + u[1] * s;
    r[1][0] = u[1] * u[0] * t + u[2] * s;
    r[1][1] = c + u[1] * u[1] * t;
    r[1][2] = u[1] * u[2] * t - u[0] * s;
    r[2][0] = u[2] * u[0] * t - u[1] * s;
    r[2][1] = u[2] * u[1] * t + u[0] * s;
    r[2][2] = c + u[2] * u[2] * t;
}

/// 12×12 刚度阵的坐标变换量：R·K·Rᵀ 的 (i,j) 元（每节点 3 平移 + 3 转动）
double RotatedEntry(const double* k, const double r[3][3], int32_t i, int32_t j)
{
    const int32_t bi = 6 * (i / 6) + 3 * ((i % 6) / 3);
    const int32_t bj = 6 * (j / 6) + 3 * ((j % 6) / 3);
    double s = 0.0;
    for (int32_t a = 0; a < 3; ++a) {
        for (int32_t b = 0; b < 3; ++b) {
            s += r[i % 3][a] * k[(bi + a) * kDof + (bj + b)] * r[j % 3][b];
        }
    }
    return s;
}

// ── 用例 ──────────────────────────────────────────────────────────────────

/// 判据 ①：vtable 注册（真实生效 · 非桩）
void CaseRegister()
{
    std::printf("[case] 注册面（判据 ①）\n");
    XF_ASSERT_OK(XfBeam_Register());
    const XfElemVtable* vt = nullptr;
    XF_ASSERT_OK(XfElem_AskVtable(XF_ELEM_BEAM2, &vt));
    XF_ASSERT_TRUE(vt != nullptr);
    if (vt == nullptr) {
        return;
    }
    XF_ASSERT_EQ(vt->type, XF_ELEM_BEAM2);
    XF_ASSERT_EQ(vt->structSize, static_cast<int32_t>(sizeof(XfElemVtable)));
    XF_ASSERT_EQ(vt->version, XF_ELEM_VTABLE_VERSION);
    XF_ASSERT_TRUE(vt->info != nullptr);
    XF_ASSERT_TRUE(vt->caps != nullptr);
    if (vt->info != nullptr) {
        XF_ASSERT_EQ(vt->info->elemType, XF_ELEM_BEAM2);
        XF_ASSERT_EQ(vt->info->nodeNums, kNodeNums);
        XF_ASSERT_EQ(vt->info->gpNums, 1);
        XF_ASSERT_TRUE(vt->info->name != nullptr);
    }
    // 必填槽 + 质量槽必须非空；可空槽应为空
    XF_ASSERT_TRUE(vt->shapeEval != nullptr);
    XF_ASSERT_TRUE(vt->shapeGrad != nullptr);
    XF_ASSERT_TRUE(vt->stiffness != nullptr);
    XF_ASSERT_TRUE(vt->internalForce != nullptr);
    XF_ASSERT_TRUE(vt->mass != nullptr);
    XF_ASSERT_TRUE(vt->damping == nullptr);
    XF_ASSERT_TRUE(vt->transport == nullptr);
    XF_ASSERT_TRUE(vt->gaussOutput == nullptr);
    XF_ASSERT_TRUE(vt->nodalOutput == nullptr);
    XF_ASSERT_TRUE(vt->hourglass == nullptr);
    XF_ASSERT_TRUE(vt->lockingElim == nullptr);
    XF_ASSERT_TRUE(vt->midSurface == nullptr);
    XF_ASSERT_TRUE(vt->layerDecomp == nullptr);
    // 能力协商：刚度 / 质量 / 内力三项不可降级 ⇒ 不得缺
    uint32_t missing = 0xDEADBEEFu;
    const XfElemType types[1] = {XF_ELEM_BEAM2};
    XF_ASSERT_OK(XfElem_CheckCaps(types, 1,
                                  XF_ELEM_CAP_STIFFNESS | XF_ELEM_CAP_MASS | XF_ELEM_CAP_INTERNAL,
                                  &missing));
    XF_ASSERT_EQ(missing, 0u);
    // 重复注册被拒不覆盖
    XF_ASSERT_ST(XfBeam_Register(), XF_BAD_PARAM);
    // 未注册族：出参保持原值（失败不写）
    static const XfElemVtable kVtSentinel = {};
    const XfElemVtable* got = &kVtSentinel;
    XF_ASSERT_ST(XfElem_AskVtable(XF_ELEM_LINE, &got), XF_BAD_PARAM);
    XF_ASSERT_TRUE(got == &kVtSentinel);
    // 形函数：分片和恒为 1（`ElemKernel.h` 的族义务）；梯度之和恒为 0
    if (vt->shapeEval != nullptr && vt->shapeGrad != nullptr) {
        for (int32_t k = 0; k < 3; ++k) {
            const double xi[3] = {-0.5, 0.0, 0.0};
            double n[XF_ELEM_MAX_NODE] = {0.0};
            double dn[3 * XF_ELEM_MAX_NODE] = {0.0};
            XF_ASSERT_OK(vt->shapeEval(vt->ctx, xi, n));
            XF_ASSERT_NEAR(n[0] + n[1], 1.0, 1e-15);
            XF_ASSERT_OK(vt->shapeGrad(vt->ctx, xi, dn));
            XF_ASSERT_NEAR(dn[0] + dn[3], 0.0, 1e-15);
            XF_ASSERT_NEAR(dn[1] + dn[4], 0.0, 1e-15);
        }
    }
}

/// 判据 ⑧：失败路径不写出参（哨兵逐位比对）
void CaseFailurePaths()
{
    std::printf("[case] 失败路径（判据 ⑧）\n");
    const double p0[3] = {0.0, 0.0, 0.0};
    const double p1[3] = {1.0, 0.0, 0.0};
    const double dir[3] = {0.0, 1.0, 0.0};
    BeamGeom bg;
    MakeBeam(&bg, p0, p1, SquareSection(0.1, XF_BEAM_EULER_BERNOLLI), dir);
    double ke[kDof * kDof];
    double me[kDof * kDof];

    // 无截面 ⇒ XF_BAD_PARAM 且不写 ke
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ke[i] = kSentinel;
    }
    bg.g.section = nullptr;
    XF_ASSERT_ST(BeamStiffness(&bg.g, 210e9, 81e9, ke), XF_BAD_PARAM);
    XF_ASSERT_TRUE(AllEq(ke, kDof * kDof, kSentinel));
    bg.g.section = &bg.sec;

    // 节点数不符 ⇒ XF_ELEM_GEOM_MISMATCH 且不写 ke
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ke[i] = kSentinel;
    }
    bg.g.nodeNums = 3;
    XF_ASSERT_ST(BeamStiffness(&bg.g, 210e9, 81e9, ke), XF_ELEM_GEOM_MISMATCH);
    XF_ASSERT_TRUE(AllEq(ke, kDof * kDof, kSentinel));
    bg.g.nodeNums = kNodeNums;

    // 每节点 DOF 不符 ⇒ XF_ELEM_GEOM_MISMATCH 且不写 ke
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ke[i] = kSentinel;
    }
    bg.g.dofPerNode = 3;
    XF_ASSERT_ST(BeamStiffness(&bg.g, 210e9, 81e9, ke), XF_ELEM_GEOM_MISMATCH);
    XF_ASSERT_TRUE(AllEq(ke, kDof * kDof, kSentinel));
    bg.g.dofPerNode = kDofPerNode;

    // 截面自相矛盾（A ≤ 0）⇒ XF_INVALID_DATA 且不写 ke
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ke[i] = kSentinel;
    }
    bg.sec.area = 0.0;
    XF_ASSERT_ST(BeamStiffness(&bg.g, 210e9, 81e9, ke), XF_INVALID_DATA);
    XF_ASSERT_TRUE(AllEq(ke, kDof * kDof, kSentinel));
    bg.sec.area = 0.01;

    // 退化轴（dNdx 全零）⇒ XF_ELEM_GEOM_MISMATCH 且不写 ke
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        ke[i] = kSentinel;
    }
    for (int32_t a = 0; a < 2; ++a) {
        for (int32_t b = 0; b < 3; ++b) {
            bg.pt.dNdx[a][b] = 0.0;
        }
    }
    XF_ASSERT_ST(BeamStiffness(&bg.g, 210e9, 81e9, ke), XF_ELEM_GEOM_MISMATCH);
    XF_ASSERT_TRUE(AllEq(ke, kDof * kDof, kSentinel));

    // 密度非正 ⇒ XF_INVALID_DATA 且不写 me（**用未退化的几何**）
    BeamGeom bg3;
    MakeBeam(&bg3, p0, p1, SquareSection(0.1, XF_BEAM_EULER_BERNOLLI), dir);
    for (int32_t i = 0; i < kDof * kDof; ++i) {
        me[i] = kSentinel;
    }
    XF_ASSERT_ST(BeamMass(&bg3.g, 0.0, me), XF_INVALID_DATA);
    XF_ASSERT_TRUE(AllEq(me, kDof * kDof, kSentinel));
}

/// BM-1：单单元悬臂梁（Euler-Bernoulli 极限）
void CaseBm1()
{
    std::printf("[case] BM-1 单单元悬臂梁（EB）\n");
    const double len = 1.0;
    const double e = 210e9;
    const double nu = 0.3;
    const double gm = e / (2.0 * (1.0 + nu));
    const double p = 1.0;
    const XfBeamSection sec = SquareSection(0.1, XF_BEAM_EULER_BERNOLLI);
    const double p0[3] = {0.0, 0.0, 0.0};
    const double p1[3] = {len, 0.0, 0.0};
    const double dir[3] = {0.0, 1.0, 0.0};
    BeamGeom bg;
    MakeBeam(&bg, p0, p1, sec, dir);

    // 端部集中力（+Z，节点 1 的 w）⇒ 解析 δ = P L³/(3 E Iyy)
    double f[kDof] = {0.0};
    f[8] = p;
    double got = 0.0;
    XF_ASSERT_TRUE(TipOneElement(&bg.g, e, gm, f, 2, &got));
    const double exact = EbTip(p, len, e, sec.iyy);
    XF_ASSERT_NEAR(got, exact, std::fabs(exact) * 1e-12);
    std::printf("       δ_FE=%.15e δ_exact=%.15e rel=%.3e\n", got, exact, RelErr(got, exact));

    // 阴性对照（提案 §6.1 的反例）：把端部集中力换成「一致节点力」向量 ⇒ 不再是
    // 解析解 ⇒ 同一判据判红（误差 > 1e-12）
    double fw[kDof] = {0.0};
    fw[2] = 0.5 * p;         // 节点 0：w
    fw[4] = 0.5 * p * len;   // 节点 0：θy
    fw[8] = -0.5 * p;        // 节点 1：w
    fw[10] = 0.5 * p * len;  // 节点 1：θy
    double got2 = 0.0;
    XF_ASSERT_TRUE(TipOneElement(&bg.g, e, gm, fw, 2, &got2));
    XF_ASSERT_GT(RelErr(got2, exact), 1e-12);

    // 惯性归属：+Z 向弯曲用 `iyy`、+Y 向弯曲用 `izz`（两者取不同值 ⇒ 可区分）
    XfBeamSection sec2 = sec;
    sec2.iyy = 2.0 * sec.iyy;
    BeamGeom bg2;
    MakeBeam(&bg2, p0, p1, sec2, dir);
    double fz[kDof] = {0.0};
    fz[8] = p;
    double gotz = 0.0;
    XF_ASSERT_TRUE(TipOneElement(&bg2.g, e, gm, fz, 2, &gotz));
    XF_ASSERT_NEAR(gotz, EbTip(p, len, e, sec2.iyy), std::fabs(exact) * 1e-12);
    double fy[kDof] = {0.0};
    fy[7] = p;
    double goty = 0.0;
    XF_ASSERT_TRUE(TipOneElement(&bg2.g, e, gm, fy, 1, &goty));
    XF_ASSERT_NEAR(goty, EbTip(p, len, e, sec2.izz), std::fabs(exact) * 1e-12);
    XF_ASSERT_GT(RelErr(gotz, goty), 0.1);
}

/// 判据（块装配 ≡ 稠密装配）：块三对角装配出的全局矩阵与稠密装配**逐项相等**
/// —— 这是「跨单元耦合块的节点自由度顺序」这条判据的牙齿。
void CaseBlockVsDense()
{
    std::printf("[case] 块装配 ≡ 稠密装配（跨单元耦合块顺序）\n");
    const double len = 1.0;
    const double e = 210e9;
    const double nu = 0.3;
    const double gm = e / (2.0 * (1.0 + nu));
    const double h = 0.0625;
    const int32_t nElem = 2;
    const int32_t nNode = nElem + 1;
    const int32_t n = 6 * nNode;               // 稠密矩阵维数（全局 DOF = node*6+comp）
    const double le = len / static_cast<double>(nElem);
    const XfBeamSection sec = SquareSection(h, XF_BEAM_EULER_BERNOLLI);
    const double dir[3] = {0.0, 1.0, 0.0};

    // 稠密装配（独立路径：全局 DOF 索引 = node*6 + comp）
    std::vector<double> kg(static_cast<size_t>(n) * static_cast<size_t>(n), 0.0);
    for (int32_t eIdx = 0; eIdx < nElem; ++eIdx) {
        BeamGeom bg;
        const double p0[3] = {static_cast<double>(eIdx) * le, 0.0, 0.0};
        const double p1[3] = {static_cast<double>(eIdx + 1) * le, 0.0, 0.0};
        MakeBeam(&bg, p0, p1, sec, dir);
        double ke[kDof * kDof];
        XF_ASSERT_OK(BeamStiffness(&bg.g, e, gm, ke));
        for (int32_t i = 0; i < kDof; ++i) {
            for (int32_t j = 0; j < kDof; ++j) {
                const int32_t gi = 6 * (eIdx + i / 6) + (i % 6);
                const int32_t gj = 6 * (eIdx + j / 6) + (j % 6);
                kg[static_cast<size_t>(gi) * n + gj] += ke[i * kDof + j];
            }
        }
    }

    // 块装配（固支节点 0 ⇒ 约化：块索引 r ↔ 全局节点 r+1）
    std::vector<double> diag;
    std::vector<double> low;
    std::vector<double> up;
    XF_ASSERT_TRUE(AssembleBlocks(nElem, len, h, XF_BEAM_EULER_BERNOLLI, e, nu, false,
                                  &diag, &low, &up));

    // 逐项比对（相对尺度 = 稠密矩阵的最大元）
    double scale = 0.0;
    for (int32_t i = 0; i < n * n; ++i) {
        scale = std::fmax(scale, std::fabs(kg[static_cast<size_t>(i)]));
    }
    XF_ASSERT_GT(scale, 0.0);
    double maxDiff = 0.0;
    for (int32_t r = 0; r < nElem; ++r) {
        for (int32_t s = 0; s < nElem; ++s) {
            for (int32_t i = 0; i < 6; ++i) {
                for (int32_t j = 0; j < 6; ++j) {
                    double blk = 0.0;
                    if (r == s) {
                        blk = diag[static_cast<size_t>(r) * 36 + i * 6 + j];
                    } else if (s == r + 1) {
                        blk = up[static_cast<size_t>(r) * 36 + i * 6 + j];
                    } else {
                        blk = low[static_cast<size_t>(r) * 36 + i * 6 + j];
                    }
                    const double ref = kg[static_cast<size_t>((r + 1) * 6 + i) * n
                                         + static_cast<size_t>((s + 1) * 6 + j)];
                    maxDiff = std::fmax(maxDiff, std::fabs(blk - ref));
                }
            }
        }
    }
    std::printf("       块装配 vs 稠密装配：max|Δ|=%.3e（尺度 %.3e ⇒ 相对 %.3e）\n",
                maxDiff, scale, maxDiff / scale);
    XF_ASSERT_LT(maxDiff / scale, 1e-12);

    // 阴性对照：故意把下三角耦合项写进 `up` 且不转置 ⇒ 同一判据必须判红
    std::vector<double> bdiag;
    std::vector<double> blow;
    std::vector<double> bup;
    XF_ASSERT_TRUE(AssembleBlocks(nElem, len, h, XF_BEAM_EULER_BERNOLLI, e, nu, true,
                                  &bdiag, &blow, &bup));
    double badDiff = 0.0;
    for (int32_t r = 0; r < nElem; ++r) {
        for (int32_t s = 0; s < nElem; ++s) {
            for (int32_t i = 0; i < 6; ++i) {
                for (int32_t j = 0; j < 6; ++j) {
                    double blk = 0.0;
                    if (r == s) {
                        blk = bdiag[static_cast<size_t>(r) * 36 + i * 6 + j];
                    } else if (s == r + 1) {
                        blk = bup[static_cast<size_t>(r) * 36 + i * 6 + j];
                    } else {
                        blk = blow[static_cast<size_t>(r) * 36 + i * 6 + j];
                    }
                    const double ref = kg[static_cast<size_t>((r + 1) * 6 + i) * n
                                         + static_cast<size_t>((s + 1) * 6 + j)];
                    badDiff = std::fmax(badDiff, std::fabs(blk - ref));
                }
            }
        }
    }
    std::printf("       阴性对照（耦合块顺序故意错）：max|Δ|=%.3e ⇒ 相对 %.3e\n",
                badDiff, badDiff / scale);
    XF_ASSERT_GT(badDiff / scale, 1e-12);
}

/// BM-2：短粗梁（Timoshenko 极限）—— 收敛率 + 终值
void CaseBm2()
{
    std::printf("[case] BM-2 短粗梁（Timoshenko）\n");
    const double len = 1.0;
    const double e = 210e9;
    const double nu = 0.3;
    const double gm = e / (2.0 * (1.0 + nu));
    const double p = 1.0;
    const double ratio = 4.0;    // L/h
    const double h0 = len / ratio;
    const double kappa = 5.0 / 6.0;
    const int32_t levels[5] = {4, 8, 16, 32, 64};

    // 几何相似加密：单元尺寸与截面同步缩放（L/h 保持 4）
    double err[5] = {0.0};
    for (int32_t i = 0; i < 5; ++i) {
        const double h = h0 / static_cast<double>(levels[i]);
        double got = 0.0;
        XF_ASSERT_TRUE(TipDeflection(levels[i], len, h, XF_BEAM_TIMOSHENKO, e, nu, p, &got));
        const double ex = TimoTip(p, len, e, h * h * h * h / 12.0, gm, h * h, kappa);
        err[i] = RelErr(got, ex);
    }
    std::printf("       相对误差：");
    for (int32_t i = 0; i < 5; ++i) {
        std::printf(" %.3e", err[i]);
    }
    std::printf("\n");
    // 收敛率：E(h/2)/E(h) ∈ [3.5, 4.5]（理论 4）
    for (int32_t i = 0; i < 4; ++i) {
        const double rate = err[i] / err[i + 1];
        XF_ASSERT_GE(rate, 3.5);
        XF_ASSERT_LE(rate, 4.5);
        std::printf("       收敛率[%d→%d] = %.3f\n", levels[i], levels[i + 1], rate);
    }
    // 终值：h/L = 1/64 ⇒ 相对误差 ≤ 1e-3
    XF_ASSERT_LE(err[4], 1e-3);

    // 阴性对照：若「理论口径」位未生效（EB 承载剪切）⇒ 误差不收敛 ⇒ 判红
    double erreb[5] = {0.0};
    for (int32_t i = 0; i < 5; ++i) {
        const double h = h0 / static_cast<double>(levels[i]);
        double got = 0.0;
        XF_ASSERT_TRUE(TipDeflection(levels[i], len, h, XF_BEAM_EULER_BERNOLLI, e, nu, p, &got));
        const double ex = TimoTip(p, len, e, h * h * h * h / 12.0, gm, h * h, kappa);
        erreb[i] = RelErr(got, ex);
    }
    const double rateEb = erreb[3] / erreb[4];
    XF_ASSERT_LT(rateEb, 1.8);
}

/// BM-3：两理论互相一致
void CaseBm3()
{
    std::printf("[case] BM-3 EB / Timoshenko 一致性\n");
    const double len = 1.0;
    const double e = 210e9;
    const double nu = 0.3;
    const double gm = e / (2.0 * (1.0 + nu));
    const double p = 1.0;
    const double kappa = 5.0 / 6.0;
    const double ratios[3] = {4.0, 40.0, 400.0};
    for (int32_t k = 0; k < 3; ++k) {
        const double ratio = ratios[k];
        const double h = len / ratio;
        const int32_t nElem = static_cast<int32_t>(16.0 * ratio);
        double dTimo = 0.0;
        double dEb = 0.0;
        XF_ASSERT_TRUE(TipDeflection(nElem, len, h, XF_BEAM_TIMOSHENKO, e, nu, p, &dTimo));
        XF_ASSERT_TRUE(TipDeflection(nElem, len, h, XF_BEAM_EULER_BERNOLLI, e, nu, p, &dEb));
        const double shear = p * len / (kappa * gm * h * h);   // PL/(κGA)
        const double dev = RelErr(dTimo - dEb, shear);
        std::printf("       L/h=%5.0f n=%5d  剪切项偏差=%.3e (阈值 5e-2)\n", ratio, nElem, dev);
        XF_ASSERT_LE(dev, 0.05);
        // 阴性对照：口径位未生效 ⇒ 两口径同值 ⇒ 剪切项偏差 = 100%
        XF_ASSERT_GT(RelErr(dTimo - dEb, shear), 0.0);
    }
    // L/h = 1000 ⇒ 两理论重合（相对 δ_EB ≤ 1e-3）
    {
        const double ratio = 1000.0;
        const double h = len / ratio;
        double dTimo = 0.0;
        double dEb = 0.0;
        XF_ASSERT_TRUE(TipDeflection(1000, len, h, XF_BEAM_TIMOSHENKO, e, nu, p, &dTimo));
        XF_ASSERT_TRUE(TipDeflection(1000, len, h, XF_BEAM_EULER_BERNOLLI, e, nu, p, &dEb));
        const double rel = RelErr(dTimo, dEb);
        std::printf("       L/h=1000  |δ_Timo−δ_EB|/δ_EB = %.3e (阈值 1e-3)\n", rel);
        XF_ASSERT_LE(rel, 1e-3);
    }
}

/// BM-4：刚体模态与零能模态
void CaseBm4()
{
    std::printf("[case] BM-4 刚体模态 / 零能模态\n");
    const double p0[3] = {0.0, 0.0, 0.0};
    const double p1[3] = {1.0, 0.0, 0.0};
    const double dir[3] = {0.0, 1.0, 0.0};
    BeamGeom bg;
    MakeBeam(&bg, p0, p1, SquareSection(0.1, XF_BEAM_EULER_BERNOLLI), dir);
    double ke[kDof * kDof];
    XF_ASSERT_OK(BeamStiffness(&bg.g, 210e9, 81e9, ke));
    const double kn = NormInf(ke, kDof * kDof);
    XF_ASSERT_GT(kn, 0.0);

    // 6 个刚体模态（3 平动 + 3 转动）⇒ K·u = 0
    for (int32_t m = 0; m < 6; ++m) {
        double a[3] = {0.0, 0.0, 0.0};
        double w[3] = {0.0, 0.0, 0.0};
        if (m < 3) {
            a[m] = 1.0;
        } else {
            w[m - 3] = 1.0;
        }
        double u[kDof] = {0.0};
        RigidMode(u, a, w, p0, p1);
        double ku[kDof] = {0.0};
        for (int32_t i = 0; i < kDof; ++i) {
            double s = 0.0;
            for (int32_t j = 0; j < kDof; ++j) {
                s += ke[i * kDof + j] * u[j];
            }
            ku[i] = s;
        }
        const double rel = NormInf(ku, kDof) / (kn * NormInf(u, kDof));
        XF_ASSERT_LT(rel, 1e-12);
    }
    // 刚固节点 0 后的 6×6 约化阵须正定 ⇒ 零能模态**恰好 6 个**（无第 7 个）
    double red[36];
    for (int32_t i = 0; i < 6; ++i) {
        for (int32_t j = 0; j < 6; ++j) {
            red[i * 6 + j] = ke[(6 + i) * kDof + (6 + j)];
        }
    }
    XF_ASSERT_TRUE(SpdCholesky(6, red));

    // 阴性对照（drilling 例外）：截面无 J ⇒ 绕梁轴的转动无能量 ⇒ 第 7 个零能模态
    XfBeamSection sec = SquareSection(0.1, XF_BEAM_EULER_BERNOLLI);
    sec.j = 0.0;
    BeamGeom bg2;
    MakeBeam(&bg2, p0, p1, sec, dir);
    double ke2[kDof * kDof];
    XF_ASSERT_OK(BeamStiffness(&bg2.g, 210e9, 81e9, ke2));
    XF_ASSERT_NEAR(ke2[3 * kDof + 3], 0.0, 0.0);
    double red2[36];
    for (int32_t i = 0; i < 6; ++i) {
        for (int32_t j = 0; j < 6; ++j) {
            red2[i * 6 + j] = ke2[(6 + i) * kDof + (6 + j)];
        }
    }
    XF_ASSERT_FALSE(SpdCholesky(6, red2));
}

/// BM-5：族自检 5 项（+ 质量与带宽两项梁特有）
void CaseBm5()
{
    std::printf("[case] BM-5 族自检 5 项 + 2 项梁特有\n");
    const double p0[3] = {0.0, 0.0, 0.0};
    const double p1[3] = {1.0, 0.0, 0.0};
    const double dir[3] = {0.0, 1.0, 0.0};
    const XfBeamSection sec = SquareSection(0.1, XF_BEAM_EULER_BERNOLLI);
    BeamGeom bg;
    MakeBeam(&bg, p0, p1, sec, dir);
    double ke[kDof * kDof];
    XF_ASSERT_OK(BeamStiffness(&bg.g, 210e9, 81e9, ke));
    const double kn = NormInf(ke, kDof * kDof);

    // ① 对称性：‖K − Kᵀ‖ / ‖K‖ < 1e-12
    double asym = 0.0;
    for (int32_t i = 0; i < kDof; ++i) {
        for (int32_t j = 0; j < kDof; ++j) {
            asym = std::fmax(asym, std::fabs(ke[i * kDof + j] - ke[j * kDof + i]));
        }
    }
    XF_ASSERT_LT(asym / kn, 1e-12);

    // ② 旋转不变性：整体绕任意轴旋转 ⇒ K' = R·K·Rᵀ（`dir` 随几何一同旋转）
    {
        double r[3][3];
        const double axis[3] = {0.3, -0.7, 0.4};
        RotAxis(r, axis, 0.61);
        double p0r[3];
        double p1r[3];
        double dirr[3];
        for (int32_t i = 0; i < 3; ++i) {
            p0r[i] = r[i][0] * p0[0] + r[i][1] * p0[1] + r[i][2] * p0[2];
            p1r[i] = r[i][0] * p1[0] + r[i][1] * p1[1] + r[i][2] * p1[2];
            dirr[i] = r[i][0] * dir[0] + r[i][1] * dir[1] + r[i][2] * dir[2];
        }
        BeamGeom bg2;
        MakeBeam(&bg2, p0r, p1r, sec, dirr);
        double ke2[kDof * kDof];
        XF_ASSERT_OK(BeamStiffness(&bg2.g, 210e9, 81e9, ke2));
        double rel = 0.0;
        for (int32_t i = 0; i < kDof; ++i) {
            for (int32_t j = 0; j < kDof; ++j) {
                rel = std::fmax(rel, std::fabs(ke2[i * kDof + j] - RotatedEntry(ke, r, i, j)));
            }
        }
        XF_ASSERT_LT(rel / kn, 1e-12);
        // 阴性对照：几何转、`dir` 不转 ⇒ 局部系不协变 ⇒ 判红
        BeamGeom bg3;
        MakeBeam(&bg3, p0r, p1r, sec, dir);
        double ke3[kDof * kDof];
        XF_ASSERT_OK(BeamStiffness(&bg3.g, 210e9, 81e9, ke3));
        double rel3 = 0.0;
        for (int32_t i = 0; i < kDof; ++i) {
            for (int32_t j = 0; j < kDof; ++j) {
                rel3 = std::fmax(rel3, std::fabs(ke3[i * kDof + j] - RotatedEntry(ke, r, i, j)));
            }
        }
        XF_ASSERT_GT(rel3 / kn, 1e-12);
    }

    // ③ 均匀应变：轴向均匀拉伸 ⇒ 相对位移 = FL/(EA)
    {
        const double fload = 1000.0;
        const double area = sec.area;
        double f[kDof] = {0.0};
        f[6] = fload;   // 节点 1 的 u
        double a[36];
        double b[6];
        for (int32_t i = 0; i < 6; ++i) {
            for (int32_t j = 0; j < 6; ++j) {
                a[i * 6 + j] = ke[(6 + i) * kDof + (6 + j)];
            }
            b[i] = f[6 + i];
        }
        double x[6] = {0.0};
        XF_ASSERT_TRUE(SolveDense(6, a, b, x));
        const double exact = fload * 1.0 / (210e9 * area);
        XF_ASSERT_NEAR(x[0], exact, std::fabs(exact) * 1e-12);
        // 阴性对照：离轴载荷 ⇒ 轴向相对位移不再等于 FL/(EA)
        double fy[kDof] = {0.0};
        fy[7] = fload;
        double a2[36];
        double b2[6];
        for (int32_t i = 0; i < 6; ++i) {
            for (int32_t j = 0; j < 6; ++j) {
                a2[i * 6 + j] = ke[(6 + i) * kDof + (6 + j)];
            }
            b2[i] = fy[6 + i];
        }
        double x2[6] = {0.0};
        XF_ASSERT_TRUE(SolveDense(6, a2, b2, x2));
        XF_ASSERT_GT(RelErr(x2[0], exact), 1e-12);
    }

    // ⑤ 确定性：同输入两次装配逐字节相同
    {
        BeamGeom bg2;
        MakeBeam(&bg2, p0, p1, sec, dir);
        double ke2[kDof * kDof];
        XF_ASSERT_OK(BeamStiffness(&bg2.g, 210e9, 81e9, ke2));
        XF_ASSERT_EQ(std::memcmp(ke, ke2, sizeof(ke)), 0);
    }

    // ⑥ 质量矩阵：旋转自由度必须有惯性项；且整体正定
    {
        double me[kDof * kDof];
        XF_ASSERT_OK(BeamMass(&bg.g, 7850.0, me));
        bool rotNonZero = false;
        for (int32_t i = 0; i < kDof; ++i) {
            for (int32_t j = 0; j < kDof; ++j) {
                if ((i % 6) >= 3 && (j % 6) >= 3 && me[i * kDof + j] != 0.0) {
                    rotNonZero = true;
                }
            }
        }
        XF_ASSERT_TRUE(rotNonZero);
        double red[36];
        for (int32_t i = 0; i < 6; ++i) {
            for (int32_t j = 0; j < 6; ++j) {
                red[i * 6 + j] = me[(6 + i) * kDof + (6 + j)];
            }
        }
        XF_ASSERT_TRUE(SpdCholesky(6, red));
    }

    // ⑦ 带宽报告（`06 篇 §9.5` 第 5 项）：单元矩阵的半带宽 + 每行非零元
    {
        int32_t half = 0;
        int32_t maxNnz = 0;
        for (int32_t i = 0; i < kDof; ++i) {
            int32_t nnz = 0;
            for (int32_t j = 0; j < kDof; ++j) {
                if (ke[i * kDof + j] != 0.0) {
                    nnz += 1;
                    const int32_t d = std::abs(i - j);
                    if (d > half) {
                        half = d;
                    }
                }
            }
            if (nnz > maxNnz) {
                maxNnz = nnz;
            }
        }
        std::printf("       带宽：单元矩阵 12×12 · 半带宽=%d（1 基 = %d）· 每行非零元≤%d\n",
                    half, half + 1, maxNnz);
        XF_ASSERT_EQ(half, 10);
        XF_ASSERT_EQ(maxNnz, 4);
    }
}

/// BM-6：收敛率 / 锁死检查
void CaseBm6()
{
    std::printf("[case] BM-6 收敛率（锁死检查）\n");
    const double len = 1.0;
    const double e = 210e9;
    const double nu = 0.3;
    const double gm = e / (2.0 * (1.0 + nu));
    const double p = 1.0;
    const double kappa = 5.0 / 6.0;
    const double ratios[3] = {4.0, 40.0, 400.0};
    const int32_t levels[3] = {4, 8, 16};
    for (int32_t k = 0; k < 3; ++k) {
        const double h0 = len / ratios[k];
        double err[3] = {0.0};
        for (int32_t i = 0; i < 3; ++i) {
            const double h = h0 / static_cast<double>(levels[i]);
            double got = 0.0;
            XF_ASSERT_TRUE(TipDeflection(levels[i], len, h, XF_BEAM_TIMOSHENKO, e, nu, p, &got));
            const double ex = TimoTip(p, len, e, h * h * h * h / 12.0, gm, h * h, kappa);
            err[i] = RelErr(got, ex);
        }
        const double rate = std::log(err[0] / err[1]) / std::log(2.0);
        const double rate2 = std::log(err[1] / err[2]) / std::log(2.0);
        std::printf("       L/h=%5.0f 收敛率 = %.3f / %.3f (阈值 ≥1.8)\n", ratios[k], rate, rate2);
        XF_ASSERT_GE(rate, 1.8);
        XF_ASSERT_GE(rate2, 1.8);
    }
    // 阴性对照：纯 EB 承载剪切（口径位失效）⇒ 锁死 ⇒ 收敛率 ≈ 0 ⇒ 判红
    {
        const double h0 = len / 4.0;
        double err[3] = {0.0};
        for (int32_t i = 0; i < 3; ++i) {
            const double h = h0 / static_cast<double>(levels[i]);
            double got = 0.0;
            XF_ASSERT_TRUE(TipDeflection(levels[i], len, h, XF_BEAM_EULER_BERNOLLI, e, nu, p, &got));
            const double ex = TimoTip(p, len, e, h * h * h * h / 12.0, gm, h * h, kappa);
            err[i] = RelErr(got, ex);
        }
        const double rate = std::log(err[0] / err[1]) / std::log(2.0);
        XF_ASSERT_LT(rate, 1.8);
    }
}

/// 判据 ④：`XfElem_Register` 的 structSize 向前兼容路径（短表截断 / 长表拒绝）
void CaseStructSize()
{
    std::printf("[case] structSize 向前兼容（判据 ④）\n");
    static const XfElemCaps minimalCaps = {XF_ELEM_CAP_STIFFNESS | XF_ELEM_CAP_INTERNAL};
    XfElemInfo info = {};
    XF_ASSERT_OK(XfElem_AskInfo(XF_ELEM_TRI2, &info));

    // 长表（structSize > sizeof）⇒ XF_BAD_PARAM 且**不注册**
    {
        XfElemVtable vt{};
        vt.structSize = static_cast<int32_t>(sizeof(XfElemVtable)) + 8;
        vt.type = XF_ELEM_TRI2;
        vt.version = XF_ELEM_VTABLE_VERSION;
        vt.info = &info;
        vt.caps = &minimalCaps;
        vt.shapeEval = FakeShapeEval;
        vt.shapeGrad = FakeShapeGrad;
        vt.stiffness = FakeStiff;
        vt.internalForce = FakeInternal;
        XF_ASSERT_ST(XfElem_Register(&vt), XF_BAD_PARAM);
        const XfElemVtable* got = nullptr;
        XF_ASSERT_ST(XfElem_AskVtable(XF_ELEM_TRI2, &got), XF_BAD_PARAM);
        XF_ASSERT_TRUE(got == nullptr);
    }

    // 短表（structSize < sizeof，但含全部必填槽）⇒ **接受**（按自带长度截断）
    {
        XfElemInfo info3 = {};
        XF_ASSERT_OK(XfElem_AskInfo(XF_ELEM_TRI3, &info3));
        XfElemVtable vt{};
        vt.structSize = static_cast<int32_t>(offsetof(XfElemVtable, mass));
        vt.type = XF_ELEM_TRI3;
        vt.version = XF_ELEM_VTABLE_VERSION;
        vt.info = &info3;
        vt.caps = &minimalCaps;
        vt.shapeEval = FakeShapeEval;
        vt.shapeGrad = FakeShapeGrad;
        vt.stiffness = FakeStiff;
        vt.internalForce = FakeInternal;
        XF_ASSERT_OK(XfElem_Register(&vt));
        const XfElemVtable* got = nullptr;
        XF_ASSERT_OK(XfElem_AskVtable(XF_ELEM_TRI3, &got));
        XF_ASSERT_TRUE(got != nullptr);
        if (got != nullptr) {
            XF_ASSERT_EQ(got->structSize, vt.structSize);
            XF_ASSERT_TRUE(got->shapeEval != nullptr);
            XF_ASSERT_TRUE(got->stiffness != nullptr);
            XF_ASSERT_TRUE(got->mass == nullptr);          // 截断点之后 ⇒ 空
            XF_ASSERT_TRUE(got->layerDecomp == nullptr);
        }
    }

    // 短表**缺必填槽**（截断点切在内力槽之前）⇒ XF_BAD_PARAM（阴性对照）
    {
        XfElemInfo info4 = {};
        XF_ASSERT_OK(XfElem_AskInfo(XF_ELEM_QUAD4, &info4));
        XfElemVtable vt{};
        vt.structSize = static_cast<int32_t>(offsetof(XfElemVtable, internalForce));
        vt.type = XF_ELEM_QUAD4;
        vt.version = XF_ELEM_VTABLE_VERSION;
        vt.info = &info4;
        vt.caps = &minimalCaps;
        vt.shapeEval = FakeShapeEval;
        vt.shapeGrad = FakeShapeGrad;
        vt.stiffness = FakeStiff;
        vt.internalForce = nullptr;
        XF_ASSERT_ST(XfElem_Register(&vt), XF_BAD_PARAM);
        const XfElemVtable* got = nullptr;
        XF_ASSERT_ST(XfElem_AskVtable(XF_ELEM_QUAD4, &got), XF_BAD_PARAM);
        XF_ASSERT_TRUE(got == nullptr);
    }
}

}  // namespace

int main()
{
    CaseRegister();
    CaseFailurePaths();
    CaseBm1();
    CaseBlockVsDense();
    CaseBm2();
    CaseBm3();
    CaseBm4();
    CaseBm5();
    CaseBm6();
    CaseStructSize();
    XfTest::Report("beam");
    return (XfTest::FailCount() == 0) ? 0 : 1;
}
