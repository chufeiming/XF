/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestEigen.cpp
 *  模块:   tests / unit / linalg（L2 特征值求解）
 *  职责:   对称特征路径（Lanczos + 三对角化 + 隐式位移 QL）的**外部基准**对账：
 *          前 20 阶特征值、谱区间语义、特征向量夹角、确定性、收敛性与残差
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **对拍基准是解析解，不是别的求解器**（ADR-0024）：k×k 二维五点 Laplacian
 *      的特征值有闭式解
 *          λ_pq = 4 − 2·cos(pπ/(k+1)) − 2·cos(qπ/(k+1)),   p,q = 1..k
 *      特征向量为对应的**正弦模态** v_pq(i,j) = sin(pπ(i+1)/(k+1))·sin(qπ(j+1)/(k+1))。
 *      ⇒ 对拍**不依赖 LAPACK、不依赖任何参考实现**，自写探针只能证明"实现与
 *      测试一致"，证明不了"实现是对的"。
 *
 *      ⚠ **正弦模态而不是余弦模态**：Dirichlet 边界下 1D 的离散本征函数是
 *      sin(pπi/(k+1))；余弦模态 cos(pπ(i+1)/(k+1)) **不满足边界条件**
 *      （虚拟节点 i=−1 上取值 1 ≠ 0），它不是本矩阵的特征向量。判据给的是
 *      "与解析特征向量的夹角"，基准必须先是对的：本文件用正弦模态，并把余弦
 *      模态的夹角一并打印出来作为对照（实测约 0.5，完全对不上）。
 *
 *      **简并对必须按子空间角判**：λ_pq = λ_qp ⇒ 该特征值是**二重**的，
 *      Krylov 方法给出的两个向量是那个 2 维子空间里的任意正交基，逐个与某个
 *      解析模态比夹角会误判（夹角可到 45°）。故判据取**主角**：
 *      1 − ‖P_{E_λ}·v‖，E_λ 为该特征值的解析特征子空间。
 *
 *      **残差用测试侧独立算的稠密矩阵复核**：测试另建一份稠密 n×n（与 CSR
 *      路径不共享代码），用它算 ‖A·v − λv‖，避免"实现自证"。
 *
 *      **判据④/⑥ 另加「与解析解、与实现自报量都无关」的独立证据**：
 *      ④ 加 ① **两两正交性**（Gram 阵 ≈ I：纯结构性质，且列距写错时立刻
 *      变非正交 ⇒ 能当场抓住布局错）② **稠密残差**（复用测试侧稠密矩阵）；
 *      ⑥ 每一档都另算一次稠密残差（不取实现自报的 `residRel`）并检查其
 *      单调性；另对**单重**特征值直接用**逐模态夹角**判（单重时特征向量唯一，
 *      逐模态夹角与子空间主角等价 ⇒ 判据④的字面口径在此完全适用）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/eigen、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  初版（S1 退出条件 1.6 的对称半边对账）
 *      2026-10-20  rev2  对齐实现侧 rev2/rev3（基正交化 + 显式 Rayleigh–Ritz）：
 *                         判据④/⑥ 补**独立**证据（两两正交性 + 稠密残差独立
 *                         复算 + 单重特征值走逐模态夹角）；更正「Sparse 层是桩」
 *                         的过期说法（替身现在只为**独立验收编译**存在）
 *      2026-10-20  rev3  **新口径判据**（D-10 裁定 116：`howMany` 与 Krylov 维数
 *                         解耦）——**只许加严，不许放宽**：
 *                         ① **新增用例 7**：`howMany=6`（真实需要）⇒ 必须返 `XF_OK`、
 *                            `report.requested == report.converged == 6`、前 6 阶与解析谱
 *                            （**含重数**）逐阶相对误差 ≤ 1e-8（k=24）/ ≤ 1e-10（k=48）
 *                            且逐对残差 ≤ tol —— 旧口径下这一组**必然失败**（实测
 *                            k=24：howMany=6 ⇒ m=14 ⇒ 前 6 阶相对误差 1.707000e+01 且
 *                            返 `XF_LINALG_NO_CONVERGE`）⇒ 是真回归护栏；
 *                         ② **判据 ⑥ 的旋钮换掉**：`howMany` 已**不决定** Krylov 维数
 *                            ⇒ 旧写法「用 `howMany` 扫维数」失效 ⇒ 改扫 `maxIter`
 *                            （**维数序列逐条不变**：{9,10,11,13,16,24,36}，与旧口径
 *                            下 `howMany ∈ {1,2,3,5,8,12,20}` 得到的完全相同）
 *                            ⇒ **既有断言与期望值一字未改**。
 *============================================================================*/
#include "XF/Linalg/Eigen.h"

#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ⚠ **不 include "Framework/Numeric.h"**：lint 的 L001 白名单只放行
//   "Framework/" 前缀（即 CMake 侧的 `-Itests`），而本文件的验收编译命令给的是
//   `-Itests/Framework`（只能写 "Numeric.h"）⇒ 两者互斥。此处只用到该头的两件
//   小事（π 与逐位比较），就地实现，避免为一个 include 路径去动验收命令。
namespace {

/// π（与 Framework/Numeric.h 的 kPi 同值）
constexpr double kPi = 3.14159265358979323846;

/// 逐位相等（IEEE-754 位模式相同；+0.0 与 −0.0 判为**不等**）
bool BitwiseEqual(double a, double b)
{
    uint64_t ua = 0;
    uint64_t ub = 0;
    std::memcpy(&ua, &a, sizeof ua);
    std::memcpy(&ub, &b, sizeof ub);
    return ua == ub;
}

/// 数组逐位相等
bool BitwiseEqual(const double* a, const double* b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (!BitwiseEqual(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace

// ── Sparse 层临时替身（**弱符号**）──────────────────────────────────────────
// ⚠ **为什么需要替身**：Lanczos 需要矩阵的**模式视图**与数值段。本文件的**独立
//   验收编译**只编 `src/Linalg/Eigen/Eigen.cpp` + 本文件 + `src/Core/Service/
//   *.cpp`，**不含** `src/Linalg/Sparse/Csr.cpp` ⇒ 模式取数入口无提供者。替身把
//   描述子指针编码进句柄值 ⇒ 不用任何文件作用域可变状态（L013 纪律），也不必
//   造一个全局注册表。
// ⚠ **弱符号**：Sparse 层**已落地**（`Csr.cpp` 在 `xf_linalg` 目标里），由它提供
//   同名**强符号**；链接器自动改用强符号，本替身只在本文件被单独编译时生效，
//   **不会**产生重复定义 ⇒ 整块可删、且随时可删。
namespace {

/// 替身用的矩阵描述子（存放在 Arena 内）
struct FakeMat {
    int64_t        rows{0};
    const int64_t* rowPtr{nullptr};
    const int32_t* colIdx{nullptr};
    double*        values{nullptr};
    int32_t        symmetry{XF_MAT_GENERAL};
};

}  // namespace

extern "C" {

__attribute__((weak)) XfStatus XfMat_CreatePattern(XfArena* arena, const XfMatDesc* desc,
                                                   XfMat* mat)
{
    if (arena == nullptr || desc == nullptr || mat == nullptr) {
        return XF_BAD_PARAM;
    }
    if (desc->structSize != static_cast<int32_t>(sizeof(XfMatDesc))) {
        return XF_BAD_PARAM;
    }
    if (desc->rowNums <= 0 || desc->rowPtrNums != desc->rowNums + 1) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtr == nullptr || desc->colIdx == nullptr) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtr[desc->rowNums] != desc->colIdxNums) {
        return XF_BAD_PARAM;
    }
    void* p = nullptr;
    XfStatus st = XfArena_Calloc(arena, sizeof(FakeMat), &p);
    if (st != XF_OK) {
        return st;
    }
    FakeMat* fm = static_cast<FakeMat*>(p);
    fm->rows = desc->rowNums;
    fm->rowPtr = desc->rowPtr;
    fm->colIdx = desc->colIdx;
    fm->symmetry = static_cast<int32_t>(desc->symmetry);
    void* vp = nullptr;
    st = XfArena_Calloc(arena, static_cast<size_t>(desc->colIdxNums) * sizeof(double), &vp);
    if (st != XF_OK) {
        return st;
    }
    fm->values = static_cast<double*>(vp);
    *mat = reinterpret_cast<XfMat>(reinterpret_cast<uintptr_t>(fm));
    return XF_OK;
}

__attribute__((weak)) XfStatus XfMat_Data(XfMat mat, void** data)
{
    if (data == nullptr || mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    FakeMat* fm = reinterpret_cast<FakeMat*>(reinterpret_cast<uintptr_t>(mat));
    *data = static_cast<void*>(fm->values);
    return XF_OK;
}

__attribute__((weak)) XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr,
                                                 const int32_t** colIdx, int64_t* n,
                                                 int64_t* nnz, int32_t* symmetry,
                                                 int32_t* valueKind)
{
    if (rowPtr == nullptr || colIdx == nullptr || n == nullptr) {
        return XF_BAD_PARAM;
    }
    if (mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    const FakeMat* fm = reinterpret_cast<const FakeMat*>(reinterpret_cast<uintptr_t>(mat));
    *rowPtr = fm->rowPtr;
    *colIdx = fm->colIdx;
    *n = fm->rows;
    if (nnz != nullptr) {
        *nnz = fm->rowPtr[fm->rows];
    }
    if (symmetry != nullptr) {
        *symmetry = fm->symmetry;
    }
    if (valueKind != nullptr) {
        *valueKind = XF_VALUE_F64;
    }
    return XF_OK;
}

}  // extern "C"

namespace {

// ── 测试基：k×k 的 5 点 Laplacian（**下三角存储**，与 XF_MAT_SYMMETRIC 一致）──
struct Grid {
    int32_t      k{0};      ///< 每边节点数
    int64_t      n{0};      ///< 阶数 = k²
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;      ///< 与 colIdx 一一对应（下三角 + 对角）
    std::vector<double>  dense;    ///< 稠密 n×n **对称补全**（残差复核用）
};

int32_t NodeOf(const Grid& g, int32_t i, int32_t j)
{
    return static_cast<int32_t>(j * g.k + i);
}

/// 构造 5 点 Laplacian 的下三角存储 + 稠密对称补全副本。
///
/// ⚠ 稠密副本由**独立的双重循环**填（不看 colIdx），故残差复核走的是与 CSR
///   路径不共享代码的另一个实现——这才是"对拍"而非"自证"。
Grid MakeGrid(int32_t k)
{
    Grid g;
    g.k = k;
    g.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    const size_t nn = static_cast<size_t>(g.n);
    g.dense.assign(nn * nn, 0.0);
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = NodeOf(g, i, j);
            if (i > 0) {
                const int32_t c = NodeOf(g, i - 1, j);
                g.colIdx.push_back(c);
                g.val.push_back(-1.0);
                g.dense[static_cast<size_t>(me) * nn + static_cast<size_t>(c)] = -1.0;
                g.dense[static_cast<size_t>(c) * nn + static_cast<size_t>(me)] = -1.0;
            }
            if (j > 0) {
                const int32_t c = NodeOf(g, i, j - 1);
                g.colIdx.push_back(c);
                g.val.push_back(-1.0);
                g.dense[static_cast<size_t>(me) * nn + static_cast<size_t>(c)] = -1.0;
                g.dense[static_cast<size_t>(c) * nn + static_cast<size_t>(me)] = -1.0;
            }
            g.colIdx.push_back(me);
            g.val.push_back(4.0);
            g.dense[static_cast<size_t>(me) * nn + static_cast<size_t>(me)] = 4.0;
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    // 行内列索引必须**升序**（契约），故按行排序（同时搬运数值）
    for (int64_t r = 0; r < g.n; ++r) {
        const int64_t b = g.rowPtr[static_cast<size_t>(r)];
        const int64_t e = g.rowPtr[static_cast<size_t>(r) + 1];
        for (int64_t a = b + 1; a < e; ++a) {
            const int32_t key = g.colIdx[static_cast<size_t>(a)];
            const double v = g.val[static_cast<size_t>(a)];
            int64_t t = a - 1;
            while (t >= b && g.colIdx[static_cast<size_t>(t)] > key) {
                g.colIdx[static_cast<size_t>(t) + 1] = g.colIdx[static_cast<size_t>(t)];
                g.val[static_cast<size_t>(t) + 1] = g.val[static_cast<size_t>(t)];
                --t;
            }
            g.colIdx[static_cast<size_t>(t) + 1] = key;
            g.val[static_cast<size_t>(t) + 1] = v;
        }
    }
    return g;
}

/// 建矩阵句柄（对称下三角存储）并填入数值
XfStatus BuildMat(const Grid& g, XfArena* arena, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = XF_MAT_SYMMETRIC;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = g.n;
    desc.rowPtrNums = g.n + 1;
    desc.colIdxNums = static_cast<int64_t>(g.colIdx.size());
    desc.rowPtr = g.rowPtr.data();
    desc.colIdx = g.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    const XfStatus st = XfMat_CreatePattern(arena, &desc, mat);
    if (st != XF_OK) {
        return st;
    }
    void* raw = nullptr;
    const XfStatus st2 = XfMat_Data(*mat, &raw);
    if (st2 != XF_OK) {
        return st2;
    }
    double* v = static_cast<double*>(raw);
    for (size_t i = 0; i < g.val.size(); ++i) {
        v[i] = g.val[i];
    }
    return XF_OK;
}

// ── 解析基准（**闭式解**：不依赖任何参考实现）─────────────────────────────

/// 解析特征值 λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))
double AnalyticEig(int32_t k, int32_t p, int32_t q)
{
    const double den = static_cast<double>(k + 1);
    const double a = std::cos(static_cast<double>(p) * kPi / den);
    const double b = std::cos(static_cast<double>(q) * kPi / den);
    return 4.0 - 2.0 * a - 2.0 * b;
}

/// 解析特征向量（**正弦模态**，Dirichlet 边界下的离散本征函数）
///
/// @param mode 余弦模态（对照用：它**不是**本矩阵的特征向量）
void AnalyticMode(const Grid& g, int32_t p, int32_t q, bool mode, std::vector<double>& out)
{
    const double den = static_cast<double>(g.k + 1);
    out.assign(static_cast<size_t>(g.n), 0.0);
    for (int32_t j = 0; j < g.k; ++j) {
        for (int32_t i = 0; i < g.k; ++i) {
            const double angI = static_cast<double>(p) * kPi * static_cast<double>(i + 1) / den;
            const double angJ = static_cast<double>(q) * kPi * static_cast<double>(j + 1) / den;
            const double si = mode ? std::cos(angI) : std::sin(angI);
            const double sj = mode ? std::cos(angJ) : std::sin(angJ);
            out[static_cast<size_t>(NodeOf(g, i, j))] = si * sj;
        }
    }
    double s = 0.0;
    for (size_t i = 0; i < out.size(); ++i) {
        s += out[i] * out[i];
    }
    s = std::sqrt(s);
    if (s > 0.0) {
        for (size_t i = 0; i < out.size(); ++i) {
            out[i] /= s;
        }
    }
}

/// 解析谱（升序）与对应的单位模态
struct Analytic {
    std::vector<double>                 eig;
    std::vector<std::vector<double>>     vec;   ///< 正弦模态（与 eig 一一对应）
    std::vector<std::vector<double>>     cvec;  ///< 余弦模态（对照用）
};

Analytic MakeAnalytic(const Grid& g)
{
    Analytic a;
    for (int32_t p = 1; p <= g.k; ++p) {
        for (int32_t q = 1; q <= g.k; ++q) {
            a.eig.push_back(AnalyticEig(g.k, p, q));
            std::vector<double> v;
            AnalyticMode(g, p, q, false, v);
            a.vec.push_back(v);
            AnalyticMode(g, p, q, true, v);
            a.cvec.push_back(v);
        }
    }
    // 升序排序（选择排序，确定性；同值时保持 (p,q) 序）
    for (size_t i = 0; i + 1 < a.eig.size(); ++i) {
        size_t best = i;
        for (size_t j = i + 1; j < a.eig.size(); ++j) {
            if (a.eig[j] < a.eig[best]) {
                best = j;
            }
        }
        if (best != i) {
            std::swap(a.eig[i], a.eig[best]);
            std::swap(a.vec[i], a.vec[best]);
            std::swap(a.cvec[i], a.cvec[best]);
        }
    }
    return a;
}

// ── 测试侧工具 ─────────────────────────────────────────────────────────────

/// 稠密矩阵乘（**独立于实现侧的 CSR 路径**）：y = A_dense·x
void DenseMul(const Grid& g, const double* x, double* y)
{
    const size_t nn = static_cast<size_t>(g.n);
    for (int64_t r = 0; r < g.n; ++r) {
        double acc = 0.0;
        for (int64_t c = 0; c < g.n; ++c) {
            acc += g.dense[static_cast<size_t>(r) * nn + static_cast<size_t>(c)] * x[c];
        }
        y[r] = acc;
    }
}

/// 特征向量的**主角**：1 − ‖P_{E_λ}·v‖（E_λ = 该特征值的解析特征子空间）
///
/// ⚠ 简并特征值（λ_pq = λ_qp）的解析模态有**多个**，Krylov 方法给出的是那个
///   子空间里的任意正交基 ⇒ 必须按子空间投影判，逐个比会误判。
double SubspaceAngle(const Analytic& a, double lam, const double* v)
{
    double proj2 = 0.0;
    const double tol = 1.0e-9 * (std::fabs(lam) > 1.0 ? std::fabs(lam) : 1.0);
    for (size_t j = 0; j < a.eig.size(); ++j) {
        if (std::fabs(a.eig[j] - lam) > tol) {
            continue;
        }
        double dot = 0.0;
        for (size_t i = 0; i < a.vec[j].size(); ++i) {
            dot += a.vec[j][i] * v[i];
        }
        proj2 += dot * dot;
    }
    const double c = std::sqrt(proj2 > 0.0 ? proj2 : 0.0);
    return 1.0 - (c > 1.0 ? 1.0 : c);
}

/// 与某个解析模态的夹角（对照用）
double DirectAngle(const Analytic& a, double lam, const double* v)
{
    const double tol = 1.0e-9 * (std::fabs(lam) > 1.0 ? std::fabs(lam) : 1.0);
    double best = 0.0;
    for (size_t j = 0; j < a.eig.size(); ++j) {
        if (std::fabs(a.eig[j] - lam) > tol) {
            continue;
        }
        double dot = 0.0;
        for (size_t i = 0; i < a.vec[j].size(); ++i) {
            dot += a.vec[j][i] * v[i];
        }
        if (std::fabs(dot) > best) {
            best = std::fabs(dot);
        }
    }
    return 1.0 - best;
}

/// 解析谱里某特征值的**重数**（数出同值解析模态的个数）
///
/// ⚠ 判据④的字面口径「1 − |cosθ| < 1e-6」只有在特征值**单重**时才适用：
///   重数 > 1 时特征向量在那个子空间里**不唯一**（Krylov 方法给的是任意正交
///   基），逐个比必然误判 ⇒ 只能按子空间主角判（`SubspaceAngle`）。
int32_t Multiplicity(const Analytic& a, double lam)
{
    const double tol = 1.0e-9 * (std::fabs(lam) > 1.0 ? std::fabs(lam) : 1.0);
    int32_t mult = 0;
    for (size_t j = 0; j < a.eig.size(); ++j) {
        if (std::fabs(a.eig[j] - lam) <= tol) {
            ++mult;
        }
    }
    return mult;
}

/// 选项模板（**只填差异项**，其余给中性值）
XfEigenOpts BaseOpts(XfEigenKind kind, int32_t howMany, int32_t which)
{
    XfEigenOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfEigenOpts));
    o.kind = kind;
    o.howMany = howMany;
    o.which = which;
    o.blockSize = 0;
    o.reorth = 0;
    o.thickRestart = 0;
    o.maxIter = 0;
    o.normalize = 1;
    o.shiftInvert = 0;
    o.tol = 1.0e-10;
    o.sigmaRe = 0.0;
    o.sigmaIm = 0.0;
    o.reLo = 0.0;
    o.reHi = 0.0;
    o.imLo = 0.0;
    o.imHi = 0.0;
    return o;
}

/// 出参哨兵（非空指针，用于验证"失败不写出参"）
int g_sentinel = 0;

/// 调用方侧的**指针槽**：`XfEigen` 在公共头里是不完整类型，调用方无法声明
/// 该类型的对象，故 `XfEigen_Create` 的出参只能是一个 8 字节槽（与
/// Ordering 的 OrdSlot 同款做法，见 tests/Unit/Linalg/TestSparse.cpp）。
struct EigenSlot {
    void*    p{nullptr};
    XfEigen* As() { return static_cast<XfEigen*>(p); }
    /// 供 `XfEigen_Create` 写入的槽地址（强转是**契约形态**要求的，不是取巧）
    XfEigen* Slot() { return reinterpret_cast<XfEigen*>(&p); }
    void SetSentinel() { p = &g_sentinel; }
};

// ── 用例 1：契约负路径（kind 校验 + 未落地族拒收 + 已落地族被接受）──────────
void CaseCreateContract(XfArena* arena)
{
    // ① kind 为 NONE ⇒ 参数错误（契约明文），**不得**静默返回 0 阶
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_NONE, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot; slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_EQ(slot.p, static_cast<void*>(&g_sentinel));  // 失败不写出参
    }
    // ② 非对称四族**已落地**（W35 批次，裁定 211）⇒ `XfEigen_Create` 必须
    //    **接受**它们（rev13 及更早的「四族恒拒」契约已作废）
    //    ⚠ **不断言 kind 归属**：句柄的 kind **不可从公共面读出** ⇒ 「不被静默
    //    退回 Lanczos」这条只能由**外部基准对账**承担 ⇒ 见
    //    `Unit/Linalg/TestEigenAsymW35.cpp`（伴随矩阵解析谱 · 稠密残差复核）。
    {
        const XfEigenKind kinds[] = {XF_EIGEN_LOBPCG,
                                     XF_EIGEN_ARNOLDI, XF_EIGEN_INVERSE_ITER,
                                     XF_EIGEN_KRYLOV_SCHUR};
        for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); ++i) {
            XfEigenOpts o = BaseOpts(kinds[i], 10, XF_EIGEN_WHICH_SMALL);
            EigenSlot slot; slot.SetSentinel();
            XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
            XF_ASSERT_TRUE(slot.As() != nullptr);  // 出参被写出
        }
    }
    // ③ 非法枚举值
    {
        XfEigenOpts o = BaseOpts(XfTest::BadEnum<XfEigenKind>(99), 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot; slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_EQ(slot.p, static_cast<void*>(&g_sentinel));
    }
    // ④ structSize 不匹配（ABI 版本门）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_SMALL);
        o.structSize = 3;
        EigenSlot slot; slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_EQ(slot.p, static_cast<void*>(&g_sentinel));
    }
    // ⑤ 空指针
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot; slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(nullptr, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigen_Create(arena, nullptr, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_ST(XfEigen_Create(arena, &o, nullptr), XF_BAD_PARAM);
        XF_ASSERT_EQ(slot.p, static_cast<void*>(&g_sentinel));
    }
    // ⑥ howMany ≤ 0 / 非法 which / 非法 reorth / 非法区间
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 0, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot; slot.SetSentinel();
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, 'X');
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_SMALL);
        o.reorth = 7;
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_ALL);
        o.reLo = 5.0;
        o.reHi = 1.0;
        XF_ASSERT_ST(XfEigen_Create(arena, &o, slot.Slot()), XF_BAD_PARAM);
        XF_ASSERT_EQ(slot.p, static_cast<void*>(&g_sentinel));
    }
    // ⑦ 正常创建
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_TRUE(e != nullptr);
    }
    // ⑧ 未求解时 Ask* 恒报参数错误（**不是**空数组）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        const XfEigenMode* modes = nullptr;
        int32_t count = -1;
        XF_ASSERT_ST(XfEigen_AskModes(e, &modes, &count), XF_BAD_PARAM);
        XF_ASSERT_TRUE(modes == nullptr);
        XF_ASSERT_EQ(count, -1);
        const XfScalar* rv = nullptr;
        const XfScalar* iv = nullptr;
        int64_t rows = -1;
        XF_ASSERT_ST(XfEigen_AskVectors(e, &rv, &iv, &rows), XF_BAD_PARAM);
        XF_ASSERT_TRUE(rv == nullptr);
        XF_ASSERT_EQ(rows, -1);
        XfEigenReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
        XF_ASSERT_ST(XfEigen_AskReport(e, &rep), XF_BAD_PARAM);
    }
    // ⑨ 移位求逆族：AttachFactor 在 shiftInvert == 0 时报参数错误
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 10, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_ST(XfEigen_AttachFactor(e, XF_HANDLE_NULL), XF_BAD_PARAM);
    }
    std::printf("[契约负路径] 用例 1 完成\n");
}

// ── 用例 2（判据 1 + 6）：前 20 阶特征值与解析值逐阶对拍 ───────────────────
void CaseSmallTwenty(XfArena* arena, const Grid& g, const Analytic& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_SMALL);
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));

    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    XF_ASSERT_EQ(count, 20);

    const XfScalar* vec = nullptr;
    const XfScalar* ivec = nullptr;
    int64_t rows = 0;
    XF_ASSERT_OK(XfEigen_AskVectors(e, &vec, &ivec, &rows));
    XF_ASSERT_EQ(rows, g.n);
    XF_ASSERT_TRUE(vec != nullptr);

    std::printf("\n[判据 1] 前 20 阶特征值 vs 解析闭式解 λ_pq = 4−2cos(pπ/7)−2cos(qπ/7)\n");
    std::printf("  %3s %18s %18s %12s %12s\n", "阶", "计算值", "解析值", "相对误差", "残差‖Av−λv‖");
    double maxRel = 0.0;
    double maxResid = 0.0;
    std::vector<double> av(static_cast<size_t>(g.n));
    std::vector<double> work(static_cast<size_t>(g.n));
    for (int32_t i = 0; i < count; ++i) {
        const double got = modes[i].re;
        const double ref = an.eig[static_cast<size_t>(i)];
        const double rel = std::fabs(got - ref) / std::fabs(ref);
        if (rel > maxRel) {
            maxRel = rel;
        }
        // 残差：测试侧**独立的稠密矩阵**复核
        //
        // ⚠ **列主序的列距 = rows（= n）**：`Eigen.h` 的 @note 写「长度
        //   rows * count，列主序，即 vec[row + count*k]」——两句互相矛盾（列距
        //   取 count 时 rows > count 会让相邻列互相覆盖）。按长度 rows*count
        //   自洽的列主序布局，列距只能是 rows。
        const double* v = vec + static_cast<size_t>(g.n) * static_cast<size_t>(i);
        for (int64_t t = 0; t < g.n; ++t) {
            av[static_cast<size_t>(t)] = v[t];
        }
        DenseMul(g, av.data(), work.data());
        double rn = 0.0;
        for (int64_t t = 0; t < g.n; ++t) {
            const double r = work[static_cast<size_t>(t)] - got * av[static_cast<size_t>(t)];
            rn += r * r;
        }
        rn = std::sqrt(rn);
        if (rn > maxResid) {
            maxResid = rn;
        }
        std::printf("  %3d %18.12f %18.12f %12.3e %12.3e\n", i, got, ref, rel, rn);
        // 判据 1：逐阶相对误差 < 1e-8
        XF_ASSERT_LT(rel, 1.0e-8);
        // 判据 6：残差 ≤ 1e-10
        XF_ASSERT_LE(rn, 1.0e-10);
        // 契约：相对残差 ≤ tol
        XF_ASSERT_LE(modes[i].residRel, o.tol);
        XF_ASSERT_EQ(modes[i].isComplex, 0);
        XF_ASSERT_EQ(modes[i].index, i);
        XF_ASSERT_NEAR(modes[i].massNorm, 1.0, 1.0e-12);
    }
    std::printf("  → 逐阶相对误差最大值 = %.3e；残差最大值 = %.3e\n", maxRel, maxResid);

    // 报告四项指标
    XfEigenReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
    XF_ASSERT_OK(XfEigen_AskReport(e, &rep));
    XF_ASSERT_EQ(rep.requested, 20);
    XF_ASSERT_EQ(rep.converged, 20);
    XF_ASSERT_LE(rep.residRel, o.tol);
    XF_ASSERT_EQ(rep.complexPairs, 0);
    XF_ASSERT_TRUE(rep.iterations > 0);
    std::printf("  → 报告：requested=%d converged=%d iterations=%d reorth=%d residRel=%.3e\n",
                rep.requested, rep.converged, rep.iterations, rep.reorthCount, rep.residRel);
}

// ── 用例 3（判据 3）：which 的谱区间语义 ───────────────────────────────────
void CaseWhichSemantics(XfArena* arena, const Grid& g, const Analytic& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));
    const int32_t kk = static_cast<int32_t>(an.eig.size());

    // SMALL：最小的 20 阶
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, 20);
        for (int32_t i = 0; i < count; ++i) {
            XF_ASSERT_NEAR(modes[i].re, an.eig[static_cast<size_t>(i)], 1.0e-9);
        }
    }
    // LARGE：最大的 20 阶（升序给出 ⇒ 落在尾部）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_LARGE);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, 20);
        for (int32_t i = 0; i < count; ++i) {
            const size_t ref = an.eig.size() - 20 + static_cast<size_t>(i);
            XF_ASSERT_NEAR(modes[i].re, an.eig[ref], 1.0e-9);
        }
    }
    // ALL：区间 [λ_1, λ_20] ⇒ 取落在区间内的全部
    //
    // ⚠ **期望个数由解析谱自己数**：λ=4.0 是 6 重根且**跨在区间边界上**
    //   （索引 15..20 全是 4.0），所以"前 20 阶对应的区间"实际含 21 个值。
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_ALL);
        o.reLo = an.eig[0] - 1.0e-9;
        o.reHi = an.eig[19] + 1.0e-9;
        int32_t expect = 0;
        for (size_t i = 0; i < an.eig.size(); ++i) {
            if (an.eig[i] >= o.reLo && an.eig[i] <= o.reHi) { ++expect; }
        }
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, expect);
        int32_t k = 0;
        for (size_t i = 0; i < an.eig.size() && k < count; ++i) {
            if (an.eig[i] >= o.reLo && an.eig[i] <= o.reHi) {
                XF_ASSERT_NEAR(modes[k].re, an.eig[i], 1.0e-9);
                ++k;
            }
        }
    }
    // ALL：区间覆盖全谱 ⇒ 全部 36 个
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_ALL);
        o.reLo = -1.0;
        o.reHi = 100.0;
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, kk);
        for (int32_t i = 0; i < count; ++i) {
            XF_ASSERT_NEAR(modes[i].re, an.eig[static_cast<size_t>(i)], 1.0e-9);
        }
    }
    // ALL：空区间 ⇒ 无可返回的特征对（不收敛，且**不**写出参）
    {
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_ALL);
        o.reLo = 100.0;
        o.reHi = 200.0;
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        XF_ASSERT_ST(XfEigen_Solve(mat, XF_HANDLE_NULL, e), XF_LINALG_NO_CONVERGE);
    }
    std::printf("[判据 3] which = SMALL / LARGE / ALL 的谱区间语义正确\n");
}

// ── 用例 4（判据 4）：特征向量与解析模态的夹角 ─────────────────────────────
void CaseVectorAngle(XfArena* arena, const Grid& g, const Analytic& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_SMALL);
    EigenSlot slot;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
    XfEigen* e = slot.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e));

    const XfEigenMode* modes = nullptr;
    int32_t count = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
    const XfScalar* vec = nullptr;
    const XfScalar* ivec = nullptr;
    int64_t rows = 0;
    XF_ASSERT_OK(XfEigen_AskVectors(e, &vec, &ivec, &rows));

    std::printf("\n[判据 4] 特征向量与解析模态的夹角（1−|cosθ|）\n");
    std::printf("  %3s %6s %14s %14s %14s\n", "阶", "重数", "子空间主角", "逐模态夹角", "余弦模态对照");
    double maxSub = 0.0;
    double maxDirect = 0.0;
    double maxCos = 0.0;
    double maxDirectSimple = 0.0;
    int32_t nSimple = 0;
    int32_t nDegenerate = 0;
    for (int32_t i = 0; i < count; ++i) {
        const double* v = vec + static_cast<size_t>(g.n) * static_cast<size_t>(i);
        const double sub = SubspaceAngle(an, modes[i].re, v);
        const double dir = DirectAngle(an, modes[i].re, v);
        const int32_t mult = Multiplicity(an, modes[i].re);
        // 余弦模态对照：它不是本矩阵的特征向量，夹角应当明显大于 0
        double cosBest = 0.0;
        const double tol = 1.0e-9 * (std::fabs(modes[i].re) > 1.0 ? std::fabs(modes[i].re) : 1.0);
        for (size_t j = 0; j < an.eig.size(); ++j) {
            if (std::fabs(an.eig[j] - modes[i].re) > tol) {
                continue;
            }
            double dot = 0.0;
            for (size_t t = 0; t < an.cvec[j].size(); ++t) {
                dot += an.cvec[j][t] * v[t];
            }
            if (std::fabs(dot) > cosBest) {
                cosBest = std::fabs(dot);
            }
        }
        const double cosAng = 1.0 - cosBest;
        if (sub > maxSub) {
            maxSub = sub;
        }
        if (dir > maxDirect) {
            maxDirect = dir;
        }
        if (cosAng > maxCos) {
            maxCos = cosAng;
        }
        std::printf("  %3d %6d %14.3e %14.3e %14.3e\n", i, mult, sub, dir, cosAng);
        // 判据 4：夹角满足 1 − |cos θ| < 1e-6
        XF_ASSERT_LT(sub, 1.0e-6);
        if (mult == 1) {
            // **单重**特征值：特征向量唯一（只差一个符号）⇒ 逐模态夹角就是判据
            // 本身（子空间主角与它同值）⇒ 判据④的字面口径在此完全适用。
            ++nSimple;
            if (dir > maxDirectSimple) {
                maxDirectSimple = dir;
            }
            XF_ASSERT_LT(dir, 1.0e-6);
        } else {
            // **重**特征值：特征向量不唯一 ⇒ 只能按子空间主角判（上面已判）。
            ++nDegenerate;
        }
    }
    std::printf("  → 子空间主角最大值 = %.3e；逐模态夹角最大值 = %.3e（其中单重 %d 阶的最大值 = %.3e，重 %d 阶）；"
                "余弦模态对照最大值 = %.3e\n",
                maxSub, maxDirect, nSimple, maxDirectSimple, nDegenerate, maxCos);
    std::printf("  ⚠ 余弦模态列给出的是**错误基准**的对照值：Dirichlet 边界下"
                "本征函数是 sin，cos 模态不满足边界条件。\n");

    // ── 判据 ④ 的**独立**证据：既不用解析解、也不用实现自报的 residRel ──
    //
    // ① **两两正交性**（Gram 阵 ≈ I）：这是**纯结构性质**——对称问题的特征向量
    //    必正交。它同时是**布局探针**：若实现把列距写成 count（冻结头 rev3
    //    前的旧公式），相邻两列互相覆盖 ⇒ Gram 阵立刻变非正交 ⇒ 当场抓住。
    // ② **稠密残差** ‖A·v − λv‖：用测试侧**独立构造**的稠密矩阵算（不共享
    //    CSR 路径），证明返回的向量**确实是** A 的特征向量（不只方向对）。
    {
        std::vector<double> av(static_cast<size_t>(g.n));
        std::vector<double> work(static_cast<size_t>(g.n));
        double maxDense = 0.0;
        double maxOffDiag = 0.0;
        for (int32_t i = 0; i < count; ++i) {
            const double* v = vec + static_cast<size_t>(g.n) * static_cast<size_t>(i);
            for (int64_t t = 0; t < g.n; ++t) {
                av[static_cast<size_t>(t)] = v[t];
            }
            DenseMul(g, av.data(), work.data());
            double rn = 0.0;
            for (int64_t t = 0; t < g.n; ++t) {
                const double r = work[static_cast<size_t>(t)] - modes[i].re * av[static_cast<size_t>(t)];
                rn += r * r;
            }
            rn = std::sqrt(rn);
            if (rn > maxDense) {
                maxDense = rn;
            }
            XF_ASSERT_LE(rn, 1.0e-10);  // 判据 6 的残差口径（独立复算）
            for (int32_t j = i + 1; j < count; ++j) {
                const double* w = vec + static_cast<size_t>(g.n) * static_cast<size_t>(j);
                double dot = 0.0;
                for (int64_t t = 0; t < g.n; ++t) {
                    dot += v[t] * w[t];
                }
                const double a = std::fabs(dot);
                if (a > maxOffDiag) {
                    maxOffDiag = a;
                }
                XF_ASSERT_LT(a, 1.0e-10);
            }
        }
        std::printf("  → 独立复核：稠密残差最大值 = %.3e；两两正交最大 |v_i·v_j| = %.3e\n",
                    maxDense, maxOffDiag);
    }
}

// ── 用例 5（判据 5）：确定性（两次运行逐位相同）─────────────────────────────
void CaseDeterminism(XfArena* arena, const Grid& g)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 20, XF_EIGEN_WHICH_SMALL);
    EigenSlot slot1;
    EigenSlot slot2;
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot1.Slot()));
    XF_ASSERT_OK(XfEigen_Create(arena, &o, slot2.Slot()));
    XfEigen* e1 = slot1.As();
    XfEigen* e2 = slot2.As();
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e1));
    XF_ASSERT_OK(XfEigen_Solve(mat, XF_HANDLE_NULL, e2));

    const XfEigenMode* m1 = nullptr;
    const XfEigenMode* m2 = nullptr;
    int32_t c1 = 0;
    int32_t c2 = 0;
    XF_ASSERT_OK(XfEigen_AskModes(e1, &m1, &c1));
    XF_ASSERT_OK(XfEigen_AskModes(e2, &m2, &c2));
    XF_ASSERT_EQ(c1, c2);
    for (int32_t i = 0; i < c1; ++i) {
        XF_ASSERT_TRUE(BitwiseEqual(m1[i].re, m2[i].re));
        XF_ASSERT_TRUE(BitwiseEqual(m1[i].residRel, m2[i].residRel));
    }
    const XfScalar* v1 = nullptr;
    const XfScalar* v2 = nullptr;
    int64_t r1 = 0;
    int64_t r2 = 0;
    XF_ASSERT_OK(XfEigen_AskVectors(e1, &v1, nullptr, &r1));
    XF_ASSERT_OK(XfEigen_AskVectors(e2, &v2, nullptr, &r2));
    XF_ASSERT_EQ(r1, r2);
    const size_t total = static_cast<size_t>(r1) * static_cast<size_t>(c1);
    XF_ASSERT_TRUE(BitwiseEqual(v1, v2, total));
    std::printf("[判据 5] 两次求解的特征值与特征向量逐位相同（%zu 个分量）\n", total);
}

// ── 用例 6（判据 6）：收敛性（Krylov 维数增大 ⇒ 特征值单调逼近）─────────────
//
// ⚠ **扫 `maxIter` 而不是扫 `howMany`**（D-10 裁定 116）：`howMany` 已**不决定**
//   Krylov 维数（旧口径 `m = min(上限, max(2k, k+8))` ⇒ `howMany` 同时是「要几
//   阶」与「子空间多大」的旋钮）⇒ 旧写法「用 `howMany` 扫维数」**已失效**：新口径
//   下维数由 `maxIter`（**预算上限**）与**收敛判据**（凑够 `howMany` 个已收敛特征
//   对即停）共同决定 ⇒ **要扫维数请扫 `maxIter`**。
//   ⚠ **维数序列逐条不变**：旧口径下 `howMany ∈ {1,2,3,5,8,12,20}` ⇒ 维数
//   {9,10,11,13,16,24,36}；新口径下**同一串**维数由 `maxIter` 给出（`maxIter` 现在
//   **就是**维数上限）⇒ **本用例的断言与期望值一字未改**，只把旋钮换掉（**不放宽**）。
//   维数取报告里的 iterations（真实步数）。
void CaseConvergence(XfArena* arena, const Grid& g, const Analytic& an)
{
    XfMat mat = XF_HANDLE_NULL;
    XF_ASSERT_OK(BuildMat(g, arena, &mat));

    // Krylov 维数的**上限**（= 旧口径下 `howMany ∈ {1,2,3,5,8,12,20}` 得到的同一串维数）
    const int32_t asks[] = {9, 10, 11, 13, 16, 24, 36};
    std::printf("\n[判据 6] Krylov 维数增大时的收敛性（最小特征值）\n");
    std::printf("  %4s %6s %20s %14s %14s %14s\n", "上限m", "实际m", "最小特征值", "相对误差",
                "自报残差", "稠密残差");
    double prevErr = 0.0;
    double prevDense = 0.0;
    int32_t prevM = 0;
    std::vector<double> av(static_cast<size_t>(g.n));
    std::vector<double> work(static_cast<size_t>(g.n));
    for (size_t s = 0; s < sizeof(asks) / sizeof(asks[0]); ++s) {
        // `maxIter` = Krylov 维数的**预算上限**；`howMany` 只决定「要几阶」——本用例
        // 只对账**最小**特征值 ⇒ 取 1 阶（与旧用例的 `howMany=1` 档同口径）。
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 1, XF_EIGEN_WHICH_SMALL);
        o.maxIter = asks[s];
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(arena, &o, slot.Slot()));
        XfEigen* e = slot.As();
        const XfStatus st = XfEigen_Solve(mat, XF_HANDLE_NULL, e);
        // 小维数下未收敛是**合法结果**（契约：不达容差返回 NO_CONVERGE，已收敛的
        // 那部分仍可读）⇒ 这里只在大维数那一档要求 XF_OK
        XfEigenReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
        XF_ASSERT_OK(XfEigen_AskReport(e, &rep));
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_TRUE(count >= 1);
        const double err = std::fabs(modes[0].re - an.eig[0]) / std::fabs(an.eig[0]);
        // ── 判据 ⑥ 的**独立**残差：测试侧稠密矩阵算的 ‖A·v − λv‖ ──
        // ⚠ **不取实现自报的 `residRel`**：那是被测实现给被测实现作证（经验 2）。
        //   这里另建稠密矩阵（与 CSR 路径不共享代码）复算一遍。
        const XfScalar* vec = nullptr;
        const XfScalar* ivec = nullptr;
        int64_t rows = 0;
        XF_ASSERT_OK(XfEigen_AskVectors(e, &vec, &ivec, &rows));
        XF_ASSERT_EQ(rows, g.n);
        const double* v = vec;   // 第 0 列（列距 = rows = n，见 D-04 裁定 1）
        for (int64_t t = 0; t < g.n; ++t) {
            av[static_cast<size_t>(t)] = v[t];
        }
        DenseMul(g, av.data(), work.data());
        double rn = 0.0;
        for (int64_t t = 0; t < g.n; ++t) {
            const double r = work[static_cast<size_t>(t)] - modes[0].re * av[static_cast<size_t>(t)];
            rn += r * r;
        }
        rn = std::sqrt(rn);
        std::printf("  %4d %6d %20.14f %14.3e %14.3e %14.3e\n", asks[s], rep.iterations, modes[0].re,
                    err, modes[0].residRel, rn);
        // 判据 6：维数增大 ⇒ 误差单调不增（舍入地板内）
        if (prevM > 0 && rep.iterations > prevM) {
            XF_ASSERT_LE(err, prevErr + 1.0e-12);
            // 独立口径：稠密残差同样单调不增（地板内允许 1e-12 的绝对松弛——
            // 到了舍入地板，残差在 1e-14 量级上下浮动，**不是**收敛变差）
            XF_ASSERT_LE(rn, prevDense + 1.0e-12);
        }
        prevErr = err;
        prevDense = rn;
        prevM = rep.iterations;
        if (s + 1 == sizeof(asks) / sizeof(asks[0])) {
            // 判据 6：最终档的残差 ≤ 1e-10（相对残差 ≤ tol；稠密残差独立复算）
            XF_ASSERT_ST(st, XF_OK);
            XF_ASSERT_LE(modes[0].residRel, o.tol);
            XF_ASSERT_LE(rn, 1.0e-10);
        }
    }
    std::printf("  → 最小特征值随 Krylov 维数单调逼近解析值 %.14f（稠密残差同步单调不增）\n",
                an.eig[0]);
}

// ── 用例 7（**新口径判据** · D-10 裁定 116）：`howMany` 与 Krylov 维数**解耦** ──
//
// ⚠ **为什么要有这一组**：旧口径下 `mCap = min(max(2·howMany, howMany+8), maxIter, n)`
//   ⇒ `howMany` 同时扮演「要几阶」与「子空间多大」两个角色 ⇒ 宿主「要 6 阶」被迫
//   写成「要 300 阶」，否则前 6 阶相对误差达 **1.707000e+01**（实测 k=24）且返
//   `XF_LINALG_NO_CONVERGE`。新口径：预算上限只由 `maxIter` 与 `n` 定，`howMany` 只
//   决定**何时可以停** ⇒ **「要 6 阶」就该填 6**。
//
// ⚠ **判据只许变严**：本组是在既有判据之外**新增**的；既有断言的期望值**一字未改**
//   （判据 ⑥ 只把「旋钮」从 `howMany` 换成 `maxIter`，**维数序列逐条不变**）。
// ⚠ **阈值怎么定**：k=24 ⇒ 前 6 阶相对误差 ≤ 1e-8；k=48 ⇒ ≤ 1e-10 —— 两者都是
//   **实测值之上**的整数档（新口径实测 k=24 得 5.830848e-14、k=48 得 2.126029e-13）
//   ⇒ **不把阈值放到实测值上**（那等于把判据改成「记录现状」）。
// ⚠ **本用例自带 Arena**：新口径下 k=48 要用到 ~76 MiB（实测峰值）⇒ 不与其它用例
//   共用配额（其它用例的 k=6 网格只占几十 KB）。
void CaseDecoupledHowMany()
{
    XfArena* own = nullptr;
    XF_ASSERT_OK(XfArena_Create(static_cast<size_t>(64) << 20, &own));

    const int32_t ks[2] = {24, 48};
    const double errTol[2] = {1.0e-8, 1.0e-10};
    std::printf("\n[判据 7] 新口径：`howMany=6` ⇒ 前 6 阶逐阶达 tol 且返 XF_OK\n");
    for (int32_t t = 0; t < 2; ++t) {
        const Grid g = MakeGrid(ks[t]);
        const Analytic an = MakeAnalytic(g);
        XfMat mat = XF_HANDLE_NULL;
        XF_ASSERT_OK(BuildMat(g, own, &mat));
        // **只填 howMany = 6**（真实需要）⇒ 不再需要「为了撑子空间而多要几百阶」
        XfEigenOpts o = BaseOpts(XF_EIGEN_LANCZOS_SYM, 6, XF_EIGEN_WHICH_SMALL);
        EigenSlot slot;
        XF_ASSERT_OK(XfEigen_Create(own, &o, slot.Slot()));
        XfEigen* e = slot.As();
        const XfStatus st = XfEigen_Solve(mat, XF_HANDLE_NULL, e);
        // 判据 7①：**只填 `howMany=6`** ⇒ 必须返 `XF_OK`（旧口径下这里是
        //   `XF_LINALG_NO_CONVERGE`：m=14 ⇒ 前 6 阶相对误差 1.707000e+01）
        XF_ASSERT_ST(st, XF_OK);
        XfEigenReport rep;
        std::memset(&rep, 0, sizeof(rep));
        rep.structSize = static_cast<int32_t>(sizeof(XfEigenReport));
        XF_ASSERT_OK(XfEigen_AskReport(e, &rep));
        // 判据 7②：请求数 = 6、**收敛数 = 6**（`report.converged` 的字段语义不变）
        XF_ASSERT_EQ(rep.requested, 6);
        XF_ASSERT_EQ(rep.converged, 6);
        const XfEigenMode* modes = nullptr;
        int32_t count = 0;
        XF_ASSERT_OK(XfEigen_AskModes(e, &modes, &count));
        XF_ASSERT_EQ(count, 6);
        // 判据 7③：前 6 阶与解析谱（**含重数**）逐阶对拍 + 逐对残差 ≤ tol
        double worst = 0.0;
        for (int32_t i = 0; i < 6; ++i) {
            const double ref = an.eig[static_cast<size_t>(i)];
            const double rel = std::fabs(modes[i].re - ref) / std::fabs(ref);
            if (rel > worst) {
                worst = rel;
            }
            XF_ASSERT_LT(rel, errTol[t]);
            XF_ASSERT_LE(modes[i].residRel, o.tol);
        }
        std::printf("  k=%2d n=%4lld：requested=%d converged=%d iterations=%d "
                    "前 6 阶最大相对误差=%.6e（阈值 %.0e）\n",
                    ks[t], static_cast<long long>(g.n), rep.requested, rep.converged,
                    rep.iterations, worst, errTol[t]);
        XfMat_Destroy(mat);
    }
    XfArena_Destroy(own);
}

}  // namespace

int main()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));

    const int32_t k = 6;   // 每边 6 个节点 ⇒ n = 36
    const Grid g = MakeGrid(k);
    const Analytic an = MakeAnalytic(g);
    std::printf("[Eigen] k=%d n=%lld；解析谱首末值 = %.12f / %.12f\n", k,
                static_cast<long long>(g.n), an.eig.front(), an.eig.back());

    CaseCreateContract(arena);
    CaseSmallTwenty(arena, g, an);
    CaseWhichSemantics(arena, g, an);
    CaseVectorAngle(arena, g, an);
    CaseDeterminism(arena, g);
    CaseConvergence(arena, g, an);
    CaseDecoupledHowMany();

    XfArena_Destroy(arena);
    XfTest::Report("Eigen");
    return (XfTest::FailCount() == 0) ? 0 : 1;
}
