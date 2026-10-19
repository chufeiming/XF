/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   probe_oper_sym.cpp
 *  模块:   build / probe（linalg L2 · 句柄级乘法入口的对称透传对拍）
 *  职责:   对拍**句柄级**乘法入口（`XfOper_SpMV` / `XfOper_SpMVTranspose`，
 *          定义于 `build/wip-linalg/Oper.cpp`）与**Raw 级**对称感知内核
 *          （`XfCsr_SpMVRawSym` / `XfCsr_SpMVTransposeRawSym`）：同一矩阵上
 *          两者必须**逐位相同**
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 *  说明:
 *      **判据的来源**：负责人裁定 D-02-a ①「对称存储的矩阵，所有乘法入口必须
 *      隐式按对称结构展开」——若不展开，`SpMV` 算的是「只有下三角」的乘积，
 *      一个**对称结构问题被静默地当成三角形问题求解**。Raw 级已按该裁定实现
 *      （`Csr.cpp`），本探针验的是**句柄级没有另起一套**：句柄级把描述符里
 *      声明的对称性**透传**给 Raw 级，故两者必须逐位相同。
 *
 *      **矩阵构造照搬 `build/wip-linalg/TestSparse.cpp` 的两个基**（5 点
 *      Laplacian 下三角存储 / 独立装配的非对称全存储基），并沿用其
 *      `Sample()` 散列：这样本探针打印的 ‖Ax‖₂ 可与测试套件的同一数字
 *      （k=9 时 20.392379）直接对照——**矩阵确实同一个**，不是各造各的。
 *
 *      **"同一矩阵" 的落实方式**：Raw 级调用用的 `rowPtr` / `colIdx` / `val`
 *      **从矩阵句柄里取**（`XfCsr_PatternView` / `XfCsr_ValueView`），而不是
 *      另抄一份——否则两边可能根本不是同一个矩阵，对拍就成了自证。
 *----------------------------------------------------------------------------
 *  依赖:   xf/linalg/sparse、xf/linalg/oper（内部符号）、xf/core/mem
 *  导出:   （无；探针只提供 main）
 *  不变量: 本探针内全部判据通过（fail == 0）
 *  线程:   non-thread-safe（串行）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  初版（D-02-a 裁定 ① 的句柄侧对拍）
 *============================================================================*/
#include "XF/Linalg/Oper.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Mem.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── 本层内部符号（不在公共头中；定义于 build/wip-linalg/*.cpp）───────────
extern "C" {
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz);
XfStatus XfCsr_SpMVRawSym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                          int64_t n, int32_t symMode, const double* x, double* y,
                          double alpha, double beta);
XfStatus XfCsr_SpMVTransposeRawSym(const int64_t* rowPtr, const int32_t* colIdx,
                                   const double* val, int64_t n, int32_t symMode,
                                   const double* x, double* y, double alpha, double beta);
XfStatus XfOper_SpMV(XfMat mat, const double* x, double* y, double alpha, double beta);
XfStatus XfOper_SpMVTranspose(XfMat mat, const double* x, double* y,
                              double alpha, double beta);
}

namespace {

int g_fail = 0;

/// 逐位相同的判据（max|Δ| == 0）。
void ExpectZero(const char* label, double d)
{
    if (d == 0.0) {
        std::printf("  [ OK ] %-56s max|D| = %.3e\n", label, d);
    } else {
        ++g_fail;
        std::printf("  [FAIL] %-56s max|D| = %.3e\n", label, d);
    }
}

/// 容差判据。
void ExpectLe(const char* label, double d, double tol)
{
    if (d <= tol) {
        std::printf("  [ OK ] %-56s %.3e <= %.1e\n", label, d, tol);
    } else {
        ++g_fail;
        std::printf("  [FAIL] %-56s %.3e >  %.1e\n", label, d, tol);
    }
}

/// 非退化守卫：结果必须**不同于**某个"错误语义"的乘积（防"判据自洽地变绿"）。
void ExpectNonZero(const char* label, double d)
{
    if (d > 0.0) {
        std::printf("  [ OK ] %-56s max|D| = %.3e (> 0)\n", label, d);
    } else {
        ++g_fail;
        std::printf("  [FAIL] %-56s max|D| = %.3e (须 > 0)\n", label, d);
    }
}

/// 确定性向量（splitmix 固定序列，与 `TestSparse.cpp` 的 `Sample` 同款）
double Sample(int64_t i)
{
    uint64_t x = static_cast<uint64_t>(i) + 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x = x ^ (x >> 31);
    const double u = static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
    return 2.0 * u - 1.0;
}

double MaxAbsDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    double m = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double d = std::fabs(a[i] - b[i]);
        if (d > m) {
            m = d;
        }
    }
    return m;
}

double Norm2(const std::vector<double>& a)
{
    double s = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        s += a[i] * a[i];
    }
    return std::sqrt(s);
}

// ── 基 1：5 点 Laplacian 的**下三角**存储（对称存储；`TestSparse.cpp` 同款）──
struct Grid {
    int32_t             k;       ///< 每边节点数
    int64_t             n;
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;      ///< 与 colIdx 一一对应（下三角）
    std::vector<double>  dense;    ///< 稠密 n×n **对称补全**（独立路径）
    std::vector<double>  stored;   ///< 稠密 n×n **只含存储半边**
};

int32_t Node(const Grid& g, int32_t i, int32_t j)
{
    return static_cast<int32_t>(j * g.k + i);
}

Grid MakeGrid(int32_t k)
{
    Grid g;
    g.k = k;
    g.n = static_cast<int64_t>(k) * k;
    g.dense.assign(static_cast<size_t>(g.n) * static_cast<size_t>(g.n), 0.0);
    g.stored.assign(static_cast<size_t>(g.n) * static_cast<size_t>(g.n), 0.0);
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = Node(g, i, j);
            if (i > 0) {
                const int32_t c = Node(g, i - 1, j);
                g.colIdx.push_back(c);
                g.val.push_back(-1.0);
                g.dense[static_cast<size_t>(me) * g.n + c] = -1.0;
                g.dense[static_cast<size_t>(c) * g.n + me] = -1.0;
                g.stored[static_cast<size_t>(me) * g.n + c] = -1.0;
            }
            if (j > 0) {
                const int32_t c = Node(g, i, j - 1);
                g.colIdx.push_back(c);
                g.val.push_back(-1.0);
                g.dense[static_cast<size_t>(me) * g.n + c] = -1.0;
                g.dense[static_cast<size_t>(c) * g.n + me] = -1.0;
                g.stored[static_cast<size_t>(me) * g.n + c] = -1.0;
            }
            g.colIdx.push_back(me);
            g.val.push_back(4.0);
            g.dense[static_cast<size_t>(me) * g.n + me] = 4.0;
            g.stored[static_cast<size_t>(me) * g.n + me] = 4.0;
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    // 行内列索引必须升序（`(左, 上, 对角)` 在 i>0 且 j>0 时不是升序）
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

// ── 基 2：**一般（全存储）非对称**矩阵（`TestSparse.cpp` 同款）──────────────
struct General {
    int64_t             n;
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
    std::vector<int64_t> tRowPtr;   ///< Aᵀ（全存储）
    std::vector<int32_t> tColIdx;
    std::vector<double>  tVal;
};

General MakeGeneral(int32_t k)
{
    General g;
    g.n = static_cast<int64_t>(k) * k;
    const int64_t n = g.n;
    const size_t nn = static_cast<size_t>(n);
    std::vector<double> dense(nn * nn, 0.0);
    std::vector<char>   keep(nn * nn, 0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (j >= i || ((i + j) % 3 == 0)) {
                keep[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] = 1;
                dense[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] =
                    1.0 + 0.5 * static_cast<double>(i) - 0.25 * static_cast<double>(j);
            }
        }
    }
    g.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j < n; ++j) {
            if (keep[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] != 0) {
                g.colIdx.push_back(static_cast<int32_t>(j));
                g.val.push_back(dense[static_cast<size_t>(i) * nn + static_cast<size_t>(j)]);
            }
        }
        g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
    }
    g.tRowPtr.push_back(0);
    for (int64_t j = 0; j < n; ++j) {
        for (int64_t i = 0; i < n; ++i) {
            if (keep[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] != 0) {
                g.tColIdx.push_back(static_cast<int32_t>(i));
                g.tVal.push_back(dense[static_cast<size_t>(i) * nn + static_cast<size_t>(j)]);
            }
        }
        g.tRowPtr.push_back(static_cast<int64_t>(g.tColIdx.size()));
    }
    return g;
}

/// 建矩阵句柄（模式 + 数值），`symmetry` 为**建模式时声明的对称性**。
XfStatus BuildMat(XfArena* arena, XfMatSymmetry symmetry,
                  const std::vector<int64_t>& rowPtr,
                  const std::vector<int32_t>& colIdx,
                  const std::vector<double>& val, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = symmetry;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = static_cast<int64_t>(rowPtr.size()) - 1;
    desc.rowPtrNums = static_cast<int64_t>(rowPtr.size());
    desc.colIdxNums = static_cast<int64_t>(colIdx.size());
    desc.rowPtr = rowPtr.data();
    desc.colIdx = colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    const XfStatus st = XfMat_CreatePattern(arena, &desc, mat);
    if (st != XF_OK) {
        return st;
    }
    void* data = nullptr;
    const XfStatus st2 = XfMat_Data(*mat, &data);
    if (st2 != XF_OK) {
        return st2;
    }
    std::memcpy(data, val.data(), val.size() * sizeof(double));
    return XfMat_Assemble(*mat, 0);
}

/// 从矩阵句柄取「Raw 级调用所需」的三件套（**同一矩阵**的保证）。
struct RawTriplet {
    const int64_t* rowPtr;
    const int32_t* colIdx;
    const double*  val;
    int64_t        n;
    int32_t        symmetry;
};

bool FetchRaw(XfMat mat, RawTriplet* t)
{
    const void* data = nullptr;
    if (XfCsr_PatternView(mat, &t->rowPtr, &t->colIdx, &t->n, nullptr,
                          &t->symmetry, nullptr) != XF_OK) {
        return false;
    }
    if (XfCsr_ValueView(mat, &data, nullptr) != XF_OK) {
        return false;
    }
    t->val = static_cast<const double*>(data);
    return true;
}

}  // namespace

int main()
{
    std::printf("== 句柄级乘法入口 vs Raw 级 · 对称透传对拍 ==\n");
    XfArena* arena = nullptr;
    if (XfArena_Create(4u << 20, &arena) != XF_OK) {
        std::printf("arena 创建失败\n");
        return 1;
    }

    // ══ 判据 1..4：对称存储矩阵（声明 XF_MAT_SYMMETRIC，只存下三角）══════
    const Grid g = MakeGrid(9);            // n = 81（与 TestSparse.cpp 同款）
    XfMat sym = XF_HANDLE_NULL;
    if (BuildMat(arena, XF_MAT_SYMMETRIC, g.rowPtr, g.colIdx, g.val, &sym) != XF_OK) {
        std::printf("对称矩阵建模式失败\n");
        return 1;
    }
    RawTriplet rt;
    if (!FetchRaw(sym, &rt)) {
        std::printf("取 Raw 三件套失败\n");
        return 1;
    }
    std::printf("-- 对称存储矩阵 (n=%lld, 声明 XF_MAT_SYMMETRIC, 只存下三角) --\n",
                static_cast<long long>(g.n));

    std::vector<double> x(static_cast<size_t>(g.n));
    for (int64_t i = 0; i < g.n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i);
    }
    std::vector<double> yHandle(static_cast<size_t>(g.n), 0.0);
    std::vector<double> yRaw(static_cast<size_t>(g.n), 0.0);
    std::vector<double> yTransHandle(static_cast<size_t>(g.n), 0.0);
    std::vector<double> yTransRaw(static_cast<size_t>(g.n), 0.0);

    // 句柄级（symmetry 由描述符推导 ⇒ 隐式展开）
    if (XfOper_SpMV(sym, x.data(), yHandle.data(), 1.0, 0.0) != XF_OK) {
        std::printf("句柄级 SpMV 失败\n");
        return 1;
    }
    // Raw 级（同一矩阵的三件套取自句柄 ⇒ 同一个矩阵）
    if (XfCsr_SpMVRawSym(rt.rowPtr, rt.colIdx, rt.val, rt.n, 1,
                          x.data(), yRaw.data(), 1.0, 0.0) != XF_OK) {
        std::printf("Raw 级 SpMV 失败\n");
        return 1;
    }
    ExpectZero("1 SpMV 句柄级 vs Raw 级(symMode=1)",
               MaxAbsDiff(yHandle, yRaw));

    // 转置：句柄级 vs Raw 级
    if (XfOper_SpMVTranspose(sym, x.data(), yTransHandle.data(), 1.0, 0.0) != XF_OK) {
        std::printf("句柄级 SpMVTranspose 失败\n");
        return 1;
    }
    if (XfCsr_SpMVTransposeRawSym(rt.rowPtr, rt.colIdx, rt.val, rt.n, 1,
                                   x.data(), yTransRaw.data(), 1.0, 0.0) != XF_OK) {
        std::printf("Raw 级 SpMVTranspose 失败\n");
        return 1;
    }
    ExpectZero("2 SpMVTranspose 句柄级 vs Raw 级(symMode=1)",
               MaxAbsDiff(yTransHandle, yTransRaw));
    // T-a1：对称存储 ⇒ 补全后算子 Lᵀ ≡ L ⇒ 正向与转置**逐位相同**
    ExpectZero("3 T-a1 对称存储 句柄级 SpMV vs SpMVTranspose",
               MaxAbsDiff(yHandle, yTransHandle));

    // T-a3 语义：句柄级结果必须等于**稠密对称补全**的乘积（独立三重循环）
    std::vector<double> ref(static_cast<size_t>(g.n), 0.0);
    for (int64_t r = 0; r < g.n; ++r) {
        double acc = 0.0;
        for (int64_t c = 0; c < g.n; ++c) {
            acc += g.dense[static_cast<size_t>(r) * g.n + c] *
                   x[static_cast<size_t>(c)];
        }
        ref[static_cast<size_t>(r)] = acc;
    }
    ExpectLe("4 T-a3 句柄级 SpMV vs 稠密对称补全", MaxAbsDiff(yHandle, ref), 1e-13);
    std::printf("       (‖Ax‖₂ = %.6f，与测试套件 k=9 的 20.392379 对照)\n",
                Norm2(ref));
    // 非退化守卫：必须**不同于**「只乘存储半边」的乘积（否则展开没发生）
    std::vector<double> half(static_cast<size_t>(g.n), 0.0);
    for (int64_t r = 0; r < g.n; ++r) {
        double acc = 0.0;
        for (int64_t c = 0; c < g.n; ++c) {
            acc += g.stored[static_cast<size_t>(r) * g.n + c] *
                   x[static_cast<size_t>(c)];
        }
        half[static_cast<size_t>(r)] = acc;
    }
    ExpectNonZero("5 非退化：句柄级结果 vs 仅存储半边乘积",
                  MaxAbsDiff(yHandle, half));

    // ══ 判据 6：同一矩阵但声明为 GENERAL ⇒ **不展开**（标志由描述符驱动）══
    // ⚠ 这一条证明「展开是由**描述符声明**驱动的」，而不是句柄级在猜存储形状。
    XfMat sameShapeGeneral = XF_HANDLE_NULL;
    if (BuildMat(arena, XF_MAT_GENERAL, g.rowPtr, g.colIdx, g.val,
                 &sameShapeGeneral) != XF_OK) {
        std::printf("（声明 GENERAL 的同形矩阵建模式失败）\n");
        return 1;
    }
    std::vector<double> yGeneral(static_cast<size_t>(g.n), 0.0);
    if (XfOper_SpMV(sameShapeGeneral, x.data(), yGeneral.data(), 1.0, 0.0) != XF_OK) {
        std::printf("句柄级 SpMV(GENERAL) 失败\n");
        return 1;
    }
    ExpectZero("6 同形但声明 GENERAL：句柄级 vs 半边乘积（symMode=0）",
               MaxAbsDiff(yGeneral, half));
    ExpectNonZero("7 非退化：声明 GENERAL 与声明 SYMMETRIC 的结果不同",
                  MaxAbsDiff(yGeneral, yHandle));

    // ══ 判据 8..10：一般（全存储）非对称矩阵 ═════════════════════════════
    const General gen = MakeGeneral(6);     // n = 36
    XfMat aMat = XF_HANDLE_NULL;
    XfMat atMat = XF_HANDLE_NULL;
    if (BuildMat(arena, XF_MAT_GENERAL, gen.rowPtr, gen.colIdx, gen.val, &aMat) != XF_OK ||
        BuildMat(arena, XF_MAT_GENERAL, gen.tRowPtr, gen.tColIdx, gen.tVal,
                 &atMat) != XF_OK) {
        std::printf("一般矩阵建模式失败\n");
        return 1;
    }
    RawTriplet ra;
    RawTriplet rat;
    if (!FetchRaw(aMat, &ra) || !FetchRaw(atMat, &rat)) {
        std::printf("取一般矩阵的 Raw 三件套失败\n");
        return 1;
    }
    std::printf("-- 一般（全存储）非对称矩阵 (n=%lld, 声明 XF_MAT_GENERAL) --\n",
                static_cast<long long>(gen.n));

    std::vector<double> xg(static_cast<size_t>(gen.n));
    for (int64_t i = 0; i < gen.n; ++i) {
        xg[static_cast<size_t>(i)] = Sample(i + 11);
    }
    std::vector<double> yAHandle(static_cast<size_t>(gen.n), 0.0);
    std::vector<double> yARaw(static_cast<size_t>(gen.n), 0.0);
    std::vector<double> yTHandle(static_cast<size_t>(gen.n), 0.0);
    std::vector<double> yTRaw(static_cast<size_t>(gen.n), 0.0);

    if (XfOper_SpMV(aMat, xg.data(), yAHandle.data(), 1.0, 0.0) != XF_OK ||
        XfCsr_SpMVRawSym(ra.rowPtr, ra.colIdx, ra.val, ra.n, 0,
                         xg.data(), yARaw.data(), 1.0, 0.0) != XF_OK) {
        std::printf("一般矩阵正向乘法失败\n");
        return 1;
    }
    ExpectZero("8 一般矩阵 SpMV 句柄级 vs Raw 级(symMode=0)",
               MaxAbsDiff(yAHandle, yARaw));

    if (XfOper_SpMVTranspose(aMat, xg.data(), yTHandle.data(), 1.0, 0.0) != XF_OK ||
        XfCsr_SpMVTransposeRawSym(ra.rowPtr, ra.colIdx, ra.val, ra.n, 0,
                                  xg.data(), yTRaw.data(), 1.0, 0.0) != XF_OK) {
        std::printf("一般矩阵转置乘法失败\n");
        return 1;
    }
    ExpectZero("9 一般矩阵 SpMVTranspose 句柄级 vs Raw 级(symMode=0)",
               MaxAbsDiff(yTHandle, yTRaw));

    // T-a2：Aᵀᵀ == A 只在一般（全存储）矩阵上成立 ⇒ 转置入口作用在 Aᵀ 上
    std::vector<double> yATH(static_cast<size_t>(gen.n), 0.0);
    if (XfOper_SpMVTranspose(atMat, xg.data(), yATH.data(), 1.0, 0.0) != XF_OK) {
        std::printf("Aᵀ 的转置乘法失败\n");
        return 1;
    }
    ExpectLe("10 T-a2 一般矩阵 Aᵀᵀ vs A（句柄级）",
              MaxAbsDiff(yAHandle, yATH), 1e-13);
    // 非退化守卫：转置 ≠ 正向（矩阵确实不对称）
    ExpectNonZero("11 非退化：一般矩阵 转置 vs 正向", MaxAbsDiff(yTHandle, yAHandle));

    // ══ 判据 12：失败路径（不出参、不越界）════════════════════════════════
    {
        std::vector<double> guard(static_cast<size_t>(g.n), -7.0);
        const XfStatus st = XfOper_SpMV(sym, nullptr, guard.data(), 1.0, 0.0);
        if (st == XF_BAD_PARAM) {
            std::printf("  [ OK ] %-56s (%d)\n", "12a 空 x ⇒ XF_BAD_PARAM",
                        static_cast<int>(st));
        } else {
            ++g_fail;
            std::printf("  [FAIL] %-56s (%d)\n", "12a 空 x ⇒ XF_BAD_PARAM",
                        static_cast<int>(st));
        }
        // 失败**不写出参**（`00 篇 §1.3`）：哨兵值必须原封不动
        bool untouched = true;
        for (size_t i = 0; i < guard.size(); ++i) {
            untouched = untouched && (guard[i] == -7.0);
        }
        if (untouched) {
            std::printf("  [ OK ] %-56s\n", "12c 失败不写出参（y 保持哨兵值）");
        } else {
            ++g_fail;
            std::printf("  [FAIL] %-56s\n", "12c 失败不写出参（y 保持哨兵值）");
        }
        const XfStatus st2 = XfOper_SpMV(XF_HANDLE_NULL, x.data(), guard.data(),
                                         1.0, 0.0);
        if (st2 == XF_STALE_HANDLE) {
            std::printf("  [ OK ] %-56s (%d)\n", "12b 空矩阵句柄 ⇒ XF_STALE_HANDLE",
                        static_cast<int>(st2));
        } else {
            ++g_fail;
            std::printf("  [FAIL] %-56s (%d)\n", "12b 空矩阵句柄 ⇒ XF_STALE_HANDLE",
                        static_cast<int>(st2));
        }
    }

    XfMat_Destroy(sym);
    XfMat_Destroy(sameShapeGeneral);
    XfMat_Destroy(aMat);
    XfMat_Destroy(atMat);
    XfArena_Destroy(arena);

    std::printf("== probe_oper_sym: %s (fail=%d) ==\n",
                (g_fail == 0) ? "全部判据通过" : "存在失败判据", g_fail);
    return (g_fail == 0) ? 0 : 1;
}
