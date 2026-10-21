/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestOperHandle.cpp
 *  模块:   tests / unit / linalg（L2 句柄级运算入口）
 *  职责:   `Oper.h` 的 8 个冻结句柄级入口的逐条对账：句柄级 vs Raw 级逐位
 *          相同、对称展开由声明驱动、负路径不写出参、确定性、**值型错配码**
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **对账基准是独立的，不是「跑两遍比一致」**（ADR-0024）：判据 1 比的
 *      是**同一实现路径**（句柄级 vs Raw 级 ⇒ 必须逐位相同，误差 0.000e+00）；
 *      判据 2/3 比的是**独立双重循环**构造的稠密矩阵（对称补全 / 半边）。
 *
 *      **「逐位相同」在本文件的口径**：逐元素**精确相等**（不是容差相等），
 *      且最大绝对差恰为 0.0 ⇒ 打印 `max|Δ| = 0.000e+00` 即达标。
 *      ⚠ 稠密基准的累加次序必须与被测实现**逐项一致**（列号升序），否则
 *        浮点结合律会让「逐位相同」假红——那是**基准**的问题，不是实现的
 *        问题，故稠密基准按同一列序独立累加。
 *
 *      **负路径测「不写出参」**：出参先填哨兵值，失败后逐位复验哨兵未被改。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/oper、xf/linalg/sparse、xf/core/field、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 * 变更:
 *      2026-10-20  rev1  初版（OPER-HANDLE-IMPL：8 个冻结的句柄级入口）
 *      2026-10-21  rev2  **判据 7：值型错配 ⇒ `XF_LINALG_SHAPE`**（`OPER-VALUETYPE`）：
 *                        新增 `BuildMatF32`（F32 数值段的矩阵，**独立 float 缓冲**
 *                        ⇒ 不可复用 `BuildMat` 的 double 拷贝）与 `CaseValueTypeMismatch`
 *                        ⇒ 钉住 `AcquireMatView` / `AcquireVecView` / `AcquireVecViewMut`
 *                        **三处**独立改码点（缺一条 ⇒ 实现退回旧码时仍可能全绿）。
 *                        ⚠ **既有断言一条未改**（本文件 rev1 **无**任何值型错配断言
 *                        ⇒ 本判据的断言**全部是新增**）⇒ 判据只增不减。
 *                        ⚠ 另钉一条**严重级**断言（`XF_LINALG_SHAPE` = SERIOUS）⇒
 *                        把「MILD → SERIOUS = 变严」这一事实钉在可执行处。
 *============================================================================*/
#include "XF/Linalg/Oper.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ── 层内核对的内部接缝（定义于 Sparse/Csr.cpp；不在公共头中）────────────────
// ⚠ 与 `TestSparse.cpp` 同款做法：测试层**不**引用层内私有头
//   （`LinalgInternal.h` 在 `src/` 下；lint L001 的「层内私有头」分支只放行
//   `src/` 下的引用者），故此处**自备声明**——签名与实现处逐字一致，
//   不一致即链接期报错。
extern "C" {
XfStatus XfCsr_SpMVRaw(const int64_t* rowPtr, const int32_t* colIdx,
                       const double* val, int64_t n, const double* x, double* y,
                       double alpha, double beta);
XfStatus XfCsr_SpMVRawSym(const int64_t* rowPtr, const int32_t* colIdx,
                          const double* val, int64_t n, int32_t symMode,
                          const double* x, double* y, double alpha, double beta);
XfStatus XfCsr_SpMVTransposeRawSym(const int64_t* rowPtr, const int32_t* colIdx,
                                   const double* val, int64_t n, int32_t symMode,
                                   const double* x, double* y, double alpha,
                                   double beta);
XfStatus XfVec_AxpyRaw(double alpha, double* y, const double* x, int64_t n);
XfStatus XfVec_ScalRaw(double* x, double alpha, int64_t n);
XfStatus XfVec_DotRaw(const double* a, const double* b, int64_t n, double* value);
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz);
}

namespace {

// ── 前置条件判码：失败即**中止当前用例**（理由见各宏的说明）────────────────

/// 判码失败 ⇒ 记一条失败 + 打印**状态码与文本** + **立刻中止当前用例**。
///
/// ⚠ 不复用 `XF_ASSERT_OK`（`00 篇 §6`：API 边界一律判码，测试同样适用）：
///   框架的断言**记录失败但继续**，而「建矩阵没建成」是**前置条件不成立**
///   ——带着无效句柄继续跑，后面每个入口只会报 `XF_STALE_HANDLE`，**真因被
///   盖住**，排障成本翻倍。
/// ⚠ 宏内含 `return`，**只能**用在返回 `void` 的用例函数体内。
#define XF_REQUIRE_ST(label, st)                                                 \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const XfStatus xf_st = (st);                                             \
        if (xf_st != XF_OK) {                                                    \
            ::XfTest::Fail(__FILE__, __LINE__, label " == XF_OK");               \
            std::printf("       got=%d (%s) -- 前置条件不成立, 中止本用例\n",    \
                        static_cast<int>(xf_st), XfStatus_Text(xf_st));          \
            return;                                                              \
        }                                                                        \
    } while (0)

/// 句柄非空校验（接在 `XF_REQUIRE_ST` 之后用）。
#define XF_REQUIRE_HANDLE(mat)                                                   \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if ((mat) == XF_HANDLE_NULL) {                                           \
            ::XfTest::Fail(__FILE__, __LINE__, #mat " != XF_HANDLE_NULL");        \
            std::printf("       XF_OK 却交回空句柄 -- 建模式违约, 中止本用例\n"); \
            return;                                                              \
        }                                                                        \
    } while (0)

// ── 测试基：对称矩阵，**只存下三角**（`XF_MAT_SYMMETRIC` 的存储契约）──────
//
// ⚠ 稠密副本由**独立的双重循环**填（不看 colIdx）⇒ 与 CSR 路径不共享任何
//   代码——这才是「对拍」而非「自证」（ADR-0024 的基准纪律）。
struct Base {
    int64_t      n;        ///< 阶数
    std::vector<int64_t> rowPtr;   ///< 行指针（行内严格升序）
    std::vector<int32_t> colIdx;   ///< 列索引（行内严格升序）
    std::vector<double>  val;      ///< 存储值（与 colIdx 一一对应）
    std::vector<double>  dense;    ///< 稠密 n×n **对称补全**（L = S + Sᵀ − diag(S)）
    std::vector<double>  half;     ///< 稠密 n×n **只含存储的半边**（S 本身）
};

/// 造 k×k 的测试基（n = k²）：下三角**全存**。
///
/// ⚠ 选「下三角全存」而非稀疏网格：镜像补全的**每一行**都参与 ⇒ 判据 2 的
///   「展开真的发生了」无法被「某行恰好没镜像项」蒙混过去（非退化）。
Base MakeBase(int32_t k)
{
    Base b;
    b.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    const int64_t n = b.n;
    const size_t nn = static_cast<size_t>(n);
    b.dense.assign(nn * nn, 0.0);
    b.half.assign(nn * nn, 0.0);
    b.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t j = 0; j <= i; ++j) {
            const double v = (j == i)
                ? (4.0 + static_cast<double>(i))
                : (1.0 + 0.25 * static_cast<double>(i) - 0.5 * static_cast<double>(j));
            b.colIdx.push_back(static_cast<int32_t>(j));
            b.val.push_back(v);
            b.half[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] = v;
            b.dense[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] = v;
            if (j < i) {
                // 对称补全：下三角 (i,j) 的值搬到上三角 (j,i)
                b.dense[static_cast<size_t>(j) * nn + static_cast<size_t>(i)] = v;
            }
        }
        b.rowPtr.push_back(static_cast<int64_t>(b.colIdx.size()));
    }
    return b;
}

/// 按给定**声明**建矩阵句柄（同一份模式与数值，只改 `symmetry`）。
///
/// @return 首个失败的原样状态码（调用方**必须**判码：丢弃返回码会让
///         「矩阵没建成」退化成后续入口的 `XF_STALE_HANDLE`，真因被盖住）。
XfStatus BuildMat(const Base& b, XfMatSymmetry sym, XfArena* arena, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = sym;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = b.n;
    desc.rowPtrNums = b.n + 1;
    desc.colIdxNums = static_cast<int64_t>(b.colIdx.size());
    desc.rowPtr = b.rowPtr.data();
    desc.colIdx = b.colIdx.data();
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
    std::memcpy(data, b.val.data(), b.val.size() * sizeof(double));
    return XfMat_Assemble(*mat, 0);
}

/// 按同一份模式建一个 **F32 数值段**的矩阵句柄（值型错配负路径用）。
///
/// ⚠ **与 `BuildMat` 不共用**：F32 的数值段是 `nnz * 4` 字节，把 `double` 数组
///   拷进去会**越界写坏 Arena 邻块** ⇒ 必须是**独立的 float 缓冲 + 独立拷贝**。
///   （本函数只服务于**值型错配**的负路径：矩阵建好后本层在**取数阶段**就判
///   失败 ⇒ 数值内容不参与任何计算，只需把段写满合法值。）
///
/// @return 首个失败的原样状态码（口径同 `BuildMat`）。
XfStatus BuildMatF32(const Base& b, XfMatSymmetry sym, XfArena* arena, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = sym;
    desc.valueKind = XF_VALUE_F32;
    desc.rowNums = b.n;
    desc.rowPtrNums = b.n + 1;
    desc.colIdxNums = static_cast<int64_t>(b.colIdx.size());
    desc.rowPtr = b.rowPtr.data();
    desc.colIdx = b.colIdx.data();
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
    std::vector<float> v32(b.val.size());
    for (size_t i = 0; i < b.val.size(); ++i) {
        v32[i] = static_cast<float>(b.val[i]);
    }
    std::memcpy(data, v32.data(), v32.size() * sizeof(float));
    return XfMat_Assemble(*mat, 0);
}

/// 确定性向量（splitmix 固定序列；**不用 RNG**：RNG 的种子与调用次序会成为
/// 新的不可复现来源——`Oper.h` 的抽样向量纪律同源）。
double Sample(int64_t i)
{
    uint64_t x = static_cast<uint64_t>(i) + 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x = x ^ (x >> 31);
    const double u = static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
    return 2.0 * u - 1.0;
}

/// 稠密朴素乘积：`y[i] = α·Σ_j D[i][j]·x[j] + β·y[i]`（**列号升序**累加）。
///
/// ⚠ 累加次序必须与被测实现**逐项一致**（CSR 行内按 `colIdx` 升序），否则
///   浮点结合律会让「逐位相同」假红。`D` 里的零项对累加器无影响
///   （`acc + ±0.0 == acc`，且累加器从 `+0.0` 出发恒不为 `-0.0`）。
void DenseMul(const std::vector<double>& D, int64_t n, const std::vector<double>& x,
              double alpha, double beta, std::vector<double>& y)
{
    const size_t nn = static_cast<size_t>(n);
    for (int64_t i = 0; i < n; ++i) {
        double acc = 0.0;
        for (int64_t j = 0; j < n; ++j) {
            acc += D[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] *
                   x[static_cast<size_t>(j)];
        }
        y[static_cast<size_t>(i)] = (beta == 0.0)
            ? (alpha * acc)
            : (alpha * acc + beta * y[static_cast<size_t>(i)]);
    }
}

/// 最大绝对差（0.0 = 逐位相同）。
double MaxAbsDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size()) {
        return 1.0e300;
    }
    double m = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double d = std::fabs(a[i] - b[i]);
        if (d > m) {
            m = d;
        }
    }
    return m;
}

/// 逐元素**精确相等**（不是容差相等；NaN 判为不等）。
bool ExactEqual(const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (!(a[i] == b[i])) {
            return false;
        }
    }
    return true;
}

/// 造一个形态合法的场句柄（域 ≥ 1、槽位 ≥ 1；槽位 0 是保留槽）。
XfField MakeFieldHandle(uint64_t slot)
{
    return XF_MAKE_HANDLE(1u, slot, 1u);
}

// ═══════════════════════════════════════════════════════════════════════════
//  判据 1：句柄级 vs Raw 级 **逐位相同**（同一矩阵、同一向量、同一参数）
// ═══════════════════════════════════════════════════════════════════════════
void CaseSpMVBitwiseVsRaw()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(b, XF_MAT_GENERAL, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    std::vector<double> x(static_cast<size_t>(n));
    std::vector<double> y0(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 3);
        y0[static_cast<size_t>(i)] = Sample(i + 100);
    }
    std::vector<double> ybuf = y0;

    const XfField hx = MakeFieldHandle(7001u);
    const XfField hy = MakeFieldHandle(7002u);
    XF_REQUIRE_ST("bind x", XfField_BindData(hx, x.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind y", XfField_BindData(hy, ybuf.data(), n, XF_VALUE_F64));

    const double alpha = 1.5;
    const double beta = -0.25;
    XF_REQUIRE_ST("XfMat_SpMV", XfMat_SpMV(mat, hx, hy, alpha, beta));

    // Raw 级参照：**同一个矩阵**（自句柄取模式与数值）、同一向量、同一参数
    const int64_t* rp = nullptr;
    const int32_t* ci = nullptr;
    int64_t rn = 0;
    const void* val = nullptr;
    XF_REQUIRE_ST("XfCsr_PatternView",
                  XfCsr_PatternView(mat, &rp, &ci, &rn, nullptr, nullptr, nullptr));
    XF_REQUIRE_ST("XfCsr_ValueView", XfCsr_ValueView(mat, &val, nullptr));
    std::vector<double> ref = y0;
    XF_REQUIRE_ST("XfCsr_SpMVRaw",
                  XfCsr_SpMVRaw(rp, ci, static_cast<const double*>(val), rn,
                                x.data(), ref.data(), alpha, beta));

    const double diff = MaxAbsDiff(ybuf, ref);
    const bool exact = ExactEqual(ybuf, ref);
    std::printf("  [C1] 句柄级 XfMat_SpMV vs XfCsr_SpMVRaw: max|Δ| = %.3e "
                "(逐元素精确相等=%s, n=%d)\n", diff, exact ? "是" : "否",
                static_cast<int>(n));
    XF_ASSERT_TRUE(exact);
    XF_ASSERT_EQ(diff, 0.0);

    // 对称声明下与**对称感知** Raw 级同参数比较（symMode = 1）
    XfMat symMat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create sym", BuildMat(b, XF_MAT_SYMMETRIC, arena, &symMat));
    std::vector<double> ysym = y0;
    const XfField hys = MakeFieldHandle(7003u);
    XF_REQUIRE_ST("bind ys", XfField_BindData(hys, ysym.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("XfMat_SpMV sym", XfMat_SpMV(symMat, hx, hys, alpha, beta));
    std::vector<double> refSym = y0;
    XF_REQUIRE_ST("XfCsr_SpMVRawSym",
                  XfCsr_SpMVRawSym(rp, ci, static_cast<const double*>(val), rn, 1,
                                   x.data(), refSym.data(), alpha, beta));
    const double diffSym = MaxAbsDiff(ysym, refSym);
    std::printf("  [C1'] 句柄级 SpMV(对称声明) vs XfCsr_SpMVRawSym(symMode=1): "
                "max|Δ| = %.3e (逐元素精确相等=%s)\n", diffSym,
                ExactEqual(ysym, refSym) ? "是" : "否");
    XF_ASSERT_TRUE(ExactEqual(ysym, refSym));
    XF_ASSERT_EQ(diffSym, 0.0);

    XfField_UnbindData(hx);
    XfField_UnbindData(hy);
    XfField_UnbindData(hys);
    XfArena_Destroy(arena);
}

// ═══════════════════════════════════════════════════════════════════════════
//  判据 2/3：对称展开**由声明驱动**（对称 ⇒ 显式展开；一般 ⇒ 回到半边）
// ═══════════════════════════════════════════════════════════════════════════
void CaseSymmetryExpansion()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;

    // ⚠ **同一份模式与数值，只改声明** ⇒ 结果之差只能来自「声明」
    XfMat symMat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create sym", BuildMat(b, XF_MAT_SYMMETRIC, arena, &symMat));
    XfMat genMat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create gen", BuildMat(b, XF_MAT_GENERAL, arena, &genMat));

    std::vector<double> x(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 3);
    }
    const XfField hx = MakeFieldHandle(7101u);
    XF_REQUIRE_ST("bind x", XfField_BindData(hx, x.data(), n, XF_VALUE_F64));

    std::vector<double> ySym(static_cast<size_t>(n), 0.0);
    std::vector<double> yGen(static_cast<size_t>(n), 0.0);
    const XfField hySym = MakeFieldHandle(7102u);
    const XfField hyGen = MakeFieldHandle(7103u);
    XF_REQUIRE_ST("bind ys", XfField_BindData(hySym, ySym.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind yg", XfField_BindData(hyGen, yGen.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("SpMV sym", XfMat_SpMV(symMat, hx, hySym, 1.0, 0.0));
    XF_REQUIRE_ST("SpMV gen", XfMat_SpMV(genMat, hx, hyGen, 1.0, 0.0));

    // 朴素基准：独立双重循环构造的稠密「对称补全」与「半边」
    std::vector<double> refDense(static_cast<size_t>(n), 0.0);
    std::vector<double> refHalf(static_cast<size_t>(n), 0.0);
    DenseMul(b.dense, n, x, 1.0, 0.0, refDense);
    DenseMul(b.half, n, x, 1.0, 0.0, refHalf);

    const double dSym = MaxAbsDiff(ySym, refDense);   // 判据 2
    const double dGen = MaxAbsDiff(yGen, refHalf);     // 判据 3
    const double dCross = MaxAbsDiff(ySym, yGen);      // 非退化：两者必须不同
    std::printf("  [C2] 对称声明 vs 朴素「显式对称展开」: max|Δ| = %.3e "
                "(逐元素精确相等=%s)\n", dSym,
                ExactEqual(ySym, refDense) ? "是" : "否");
    std::printf("  [C3] 一般声明 vs 朴素「半边乘积」: max|Δ| = %.3e "
                "(逐元素精确相等=%s)\n", dGen,
                ExactEqual(yGen, refHalf) ? "是" : "否");
    std::printf("  [C2/C3 非退化] 两种声明的结果之差: max|Δ| = %.3e "
                "(必须 > 0 ⇒ 展开真的发生了)\n", dCross);
    XF_ASSERT_TRUE(ExactEqual(ySym, refDense));
    XF_ASSERT_EQ(dSym, 0.0);
    XF_ASSERT_TRUE(ExactEqual(yGen, refHalf));
    XF_ASSERT_EQ(dGen, 0.0);
    XF_ASSERT_GT(dCross, 0.0);

    XfField_UnbindData(hx);
    XfField_UnbindData(hySym);
    XfField_UnbindData(hyGen);
    XfArena_Destroy(arena);
}

// ═══════════════════════════════════════════════════════════════════════════
//  转置入口：与 Raw 级对称感知转置同参数比较（对称存储上 ≡ 非转置）
// ═══════════════════════════════════════════════════════════════════════════
void CaseTranspose()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create", BuildMat(b, XF_MAT_SYMMETRIC, arena, &mat));

    std::vector<double> x(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 3);
    }
    std::vector<double> yT(static_cast<size_t>(n), 0.0);
    std::vector<double> yN(static_cast<size_t>(n), 0.0);
    const XfField hx = MakeFieldHandle(7201u);
    const XfField hyT = MakeFieldHandle(7202u);
    const XfField hyN = MakeFieldHandle(7203u);
    XF_REQUIRE_ST("bind x", XfField_BindData(hx, x.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind yt", XfField_BindData(hyT, yT.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind yn", XfField_BindData(hyN, yN.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("SpMVTranspose", XfMat_SpMVTranspose(mat, hx, hyT, 1.0, 0.0));
    XF_REQUIRE_ST("SpMV", XfMat_SpMV(mat, hx, hyN, 1.0, 0.0));

    const int64_t* rp = nullptr;
    const int32_t* ci = nullptr;
    int64_t rn = 0;
    const void* val = nullptr;
    XF_REQUIRE_ST("pattern", XfCsr_PatternView(mat, &rp, &ci, &rn, nullptr, nullptr, nullptr));
    XF_REQUIRE_ST("value", XfCsr_ValueView(mat, &val, nullptr));
    std::vector<double> refT(static_cast<size_t>(n), 0.0);
    XF_REQUIRE_ST("raw sym transpose",
                  XfCsr_SpMVTransposeRawSym(rp, ci, static_cast<const double*>(val),
                                           rn, 1, x.data(), refT.data(), 1.0, 0.0));
    const double dT = MaxAbsDiff(yT, refT);
    const double dTN = MaxAbsDiff(yT, yN);
    std::printf("  [T] 句柄级 SpMVTranspose vs XfCsr_SpMVTransposeRawSym: "
                "max|Δ| = %.3e (逐元素精确相等=%s)\n", dT,
                ExactEqual(yT, refT) ? "是" : "否");
    std::printf("  [T-a1] 对称存储上 SpMVTranspose vs SpMV: max|Δ| = %.3e\n", dTN);
    XF_ASSERT_TRUE(ExactEqual(yT, refT));
    XF_ASSERT_EQ(dT, 0.0);
    XF_ASSERT_TRUE(ExactEqual(yT, yN));
    XF_ASSERT_EQ(dTN, 0.0);

    XfField_UnbindData(hx);
    XfField_UnbindData(hyT);
    XfField_UnbindData(hyN);
    XfArena_Destroy(arena);
}

// ═══════════════════════════════════════════════════════════════════════════
//  判据 4：向量级三入口 vs Raw 级（Axpy / Scal / Dot）
// ═══════════════════════════════════════════════════════════════════════════
void CaseVecOps()
{
    const int64_t n = 8;
    std::vector<double> a(static_cast<size_t>(n));
    std::vector<double> b(static_cast<size_t>(n));
    std::vector<double> y0(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        a[static_cast<size_t>(i)] = Sample(i + 11);
        b[static_cast<size_t>(i)] = Sample(i + 29);
        y0[static_cast<size_t>(i)] = Sample(i + 47);
    }
    const XfField ha = MakeFieldHandle(7301u);
    const XfField hb = MakeFieldHandle(7302u);
    const XfField hy = MakeFieldHandle(7303u);
    XF_REQUIRE_ST("bind a", XfField_BindData(ha, a.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind b", XfField_BindData(hb, b.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind y", XfField_BindData(hy, y0.data(), n, XF_VALUE_F64));

    // ⚠ **基准的初值必须取「调用前」的副本**：场的缓冲是**就地**改写的，若拿
    //   调用后的缓冲当基准，基准本身就带上了被测结果 ⇒ 比的是「结果 vs
    //   结果⊕增量」，必然不等。故每项都先留一份原值副本。
    std::vector<double> yOrig = y0;
    std::vector<double> aOrig = a;

    // Axpy：y ← y + α·x
    const double alpha = 2.5;
    XF_REQUIRE_ST("XfVec_Axpy", XfVec_Axpy(alpha, hy, ha));
    std::vector<double> refAxpy = yOrig;
    XF_REQUIRE_ST("XfVec_AxpyRaw", XfVec_AxpyRaw(alpha, refAxpy.data(), a.data(), n));
    const double dAxpy = MaxAbsDiff(y0, refAxpy);
    std::printf("  [C4a] XfVec_Axpy vs XfVec_AxpyRaw: max|Δ| = %.3e "
                "(逐元素精确相等=%s)\n", dAxpy,
                ExactEqual(y0, refAxpy) ? "是" : "否");
    XF_ASSERT_TRUE(ExactEqual(y0, refAxpy));
    XF_ASSERT_EQ(dAxpy, 0.0);

    // Dot：单线程、按分量升序折叠（**非退化**：点积非零）
    XfScalar dot = -1.0;
    XF_REQUIRE_ST("XfVec_Dot", XfVec_Dot(ha, hb, &dot));
    double refDot = 0.0;
    XF_REQUIRE_ST("XfVec_DotRaw", XfVec_DotRaw(a.data(), b.data(), n, &refDot));
    std::printf("  [C4c] XfVec_Dot vs XfVec_DotRaw: Δ = %.3e (点积 = %.17g)\n",
                std::fabs(static_cast<double>(dot) - refDot),
                static_cast<double>(dot));
    XF_ASSERT_EQ(static_cast<double>(dot), refDot);
    XF_ASSERT_EQ(std::fabs(static_cast<double>(dot) - refDot), 0.0);
    XF_ASSERT_NE(static_cast<double>(dot), 0.0);   // 非退化：点积不能恒为 0

    // Scal：x ← α·x（就地）
    XF_REQUIRE_ST("XfVec_Scal", XfVec_Scal(ha, 0.5));
    std::vector<double> refScal = aOrig;
    XF_REQUIRE_ST("XfVec_ScalRaw", XfVec_ScalRaw(refScal.data(), 0.5, n));
    const double dScal = MaxAbsDiff(a, refScal);
    std::printf("  [C4b] XfVec_Scal vs XfVec_ScalRaw: max|Δ| = %.3e "
                "(逐元素精确相等=%s)\n", dScal,
                ExactEqual(a, refScal) ? "是" : "否");
    XF_ASSERT_TRUE(ExactEqual(a, refScal));
    XF_ASSERT_EQ(dScal, 0.0);
    // α = 0 合法（清零）且必须成功：**另用一条场**，避免把已对拍的 a 清零
    std::vector<double> zeroBuf(static_cast<size_t>(n), 1.0);
    const XfField hz = MakeFieldHandle(7304u);
    XF_REQUIRE_ST("bind z", XfField_BindData(hz, zeroBuf.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("XfVec_Scal(0)", XfVec_Scal(hz, 0.0));
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(zeroBuf[static_cast<size_t>(i)], 0.0);
    }
    XfField_UnbindData(hz);

    XfField_UnbindData(ha);
    XfField_UnbindData(hb);
    XfField_UnbindData(hy);
}

// ═══════════════════════════════════════════════════════════════════════════
//  块入口：块乘 ≡ 逐列单入口（逐位相同）；负路径**不写任何列**
// ═══════════════════════════════════════════════════════════════════════════
void CaseBlock()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create", BuildMat(b, XF_MAT_SYMMETRIC, arena, &mat));

    constexpr int32_t kCols = 3;
    std::vector<std::vector<double>> xb(static_cast<size_t>(kCols));
    std::vector<std::vector<double>> yb(static_cast<size_t>(kCols));
    std::vector<std::vector<double>> yref(static_cast<size_t>(kCols));
    XfField hx[kCols];
    XfField hy[kCols];
    for (int32_t k = 0; k < kCols; ++k) {
        const size_t uk = static_cast<size_t>(k);
        xb[uk].resize(static_cast<size_t>(n));
        yb[uk].assign(static_cast<size_t>(n), 0.0);
        yref[uk].assign(static_cast<size_t>(n), 0.0);
        for (int64_t i = 0; i < n; ++i) {
            xb[uk][static_cast<size_t>(i)] =
                Sample(i + static_cast<int64_t>(k) * 13);
        }
        hx[k] = MakeFieldHandle(7400u + static_cast<uint64_t>(k) * 2u);
        hy[k] = MakeFieldHandle(7401u + static_cast<uint64_t>(k) * 2u);
        XF_REQUIRE_ST("bind x",
                      XfField_BindData(hx[k], xb[uk].data(), n, XF_VALUE_F64));
        XF_REQUIRE_ST("bind y",
                      XfField_BindData(hy[k], yb[uk].data(), n, XF_VALUE_F64));
    }

    // MulVecBlock ≡ 逐列 MulVec
    XF_REQUIRE_ST("XfMat_MulVecBlock",
                  XfMat_MulVecBlock(mat, hx, kCols, hy));
    for (int32_t k = 0; k < kCols; ++k) {
        XF_REQUIRE_ST("XfMat_MulVec", XfMat_MulVec(mat, hx[k], hy[k]));
        // 参照：逐列单入口（同一列、同一矩阵）
        std::vector<double> ref(static_cast<size_t>(n), 0.0);
        DenseMul(b.dense, n, xb[static_cast<size_t>(k)], 1.0, 0.0, ref);
        yref[static_cast<size_t>(k)] = ref;
        const double d = MaxAbsDiff(yb[static_cast<size_t>(k)], ref);
        std::printf("  [C7] MulVecBlock 第 %d 列 vs 朴素对称乘积: max|Δ| = %.3e\n",
                    static_cast<int>(k), d);
        XF_ASSERT_TRUE(ExactEqual(yb[static_cast<size_t>(k)], ref));
        XF_ASSERT_EQ(d, 0.0);
    }

    // SpMVBlock(α,β) ≡ 逐列 SpMV(α,β)
    const double alpha = 1.5;
    const double beta = 0.5;
    for (int32_t k = 0; k < kCols; ++k) {
        yb[static_cast<size_t>(k)].assign(static_cast<size_t>(n), 2.0);
    }
    XF_REQUIRE_ST("XfMat_SpMVBlock",
                  XfMat_SpMVBlock(mat, hx, kCols, hy, alpha, beta));
    for (int32_t k = 0; k < kCols; ++k) {
        std::vector<double> ref(static_cast<size_t>(n), 2.0);
        DenseMul(b.dense, n, xb[static_cast<size_t>(k)], alpha, beta, ref);
        const double d = MaxAbsDiff(yb[static_cast<size_t>(k)], ref);
        std::printf("  [C7] SpMVBlock 第 %d 列 vs 朴素逐列: max|Δ| = %.3e\n",
                    static_cast<int>(k), d);
        XF_ASSERT_TRUE(ExactEqual(yb[static_cast<size_t>(k)], ref));
        XF_ASSERT_EQ(d, 0.0);
    }

    // ── 负路径：第 2 列长度错配 ⇒ 整块失败，且**任何一列都不得被写** ──
    const XfField hBad = MakeFieldHandle(7499u);
    std::vector<double> badBuf(static_cast<size_t>(n) - 1u, 0.0);
    XF_REQUIRE_ST("bind bad",
                  XfField_BindData(hBad, badBuf.data(), n - 1, XF_VALUE_F64));
    for (int32_t k = 0; k < kCols; ++k) {
        yb[static_cast<size_t>(k)].assign(static_cast<size_t>(n), -777.0);
    }
    XfField hxBad[kCols];
    hxBad[0] = hx[0];
    hxBad[1] = hx[1];
    hxBad[2] = hBad;
    const XfStatus stBad =
        XfMat_MulVecBlock(mat, hxBad, kCols, hy);
    std::printf("  [C5] 块内某列长度错配 ⇒ 状态码 = %d (%s)\n",
                static_cast<int>(stBad), XfStatus_Text(stBad));
    XF_ASSERT_ST(stBad, XF_LINALG_SHAPE);
    for (int32_t k = 0; k < kCols; ++k) {
        bool untouched = true;
        for (int64_t i = 0; i < n; ++i) {
            if (yb[static_cast<size_t>(k)][static_cast<size_t>(i)] != -777.0) {
                untouched = false;
            }
        }
        XF_ASSERT_TRUE(untouched);   // 失败不写出参：先前列也不得被写
    }

    // ── 负路径：块数非法 / 数组为空 ──
    XF_ASSERT_ST(XfMat_MulVecBlock(mat, hx, 0, hy), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMat_MulVecBlock(mat, nullptr, kCols, hy), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMat_MulVecBlock(mat, hx, kCols, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMat_SpMVBlock(mat, hx, -1, hy, 1.0, 0.0), XF_BAD_PARAM);

    // ── 负路径：别名（xBlock[k] 与 yBlock[k] 同一数据段）⇒ 拦下 ──
    std::vector<double> aliasBuf(static_cast<size_t>(n), 0.0);
    const XfField hAlias = MakeFieldHandle(7498u);
    XF_REQUIRE_ST("bind alias",
                  XfField_BindData(hAlias, aliasBuf.data(), n, XF_VALUE_F64));
    XfField hxAlias[1];
    XfField hyAlias[1];
    hxAlias[0] = hAlias;
    hyAlias[0] = hAlias;
    XF_ASSERT_ST(XfMat_MulVecBlock(mat, hxAlias, 1, hyAlias), XF_BAD_PARAM);

    for (int32_t k = 0; k < kCols; ++k) {
        XfField_UnbindData(hx[k]);
        XfField_UnbindData(hy[k]);
    }
    XfField_UnbindData(hBad);
    XfField_UnbindData(hAlias);
    XfArena_Destroy(arena);
}

// ═══════════════════════════════════════════════════════════════════════════
//  判据 5：负路径（长度错配 / 句柄未绑定 / 句柄形态非法）—— 且**不写出参**
// ═══════════════════════════════════════════════════════════════════════════
void CaseNegativePaths()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create", BuildMat(b, XF_MAT_SYMMETRIC, arena, &mat));

    std::vector<double> x(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 3);
    }
    // 哨兵：出参先填它，失败后必须**逐位未变**
    const double kSentinel = -1234.5678;

    const XfField hx = MakeFieldHandle(7501u);
    XF_REQUIRE_ST("bind x", XfField_BindData(hx, x.data(), n, XF_VALUE_F64));
    std::vector<double> ybuf(static_cast<size_t>(n), kSentinel);
    const XfField hy = MakeFieldHandle(7502u);
    XF_REQUIRE_ST("bind y", XfField_BindData(hy, ybuf.data(), n, XF_VALUE_F64));
    // 长度错配的 y（比阶数少 1）
    std::vector<double> yShort(static_cast<size_t>(n) - 1u, kSentinel);
    const XfField hyShort = MakeFieldHandle(7503u);
    XF_REQUIRE_ST("bind yshort",
                  XfField_BindData(hyShort, yShort.data(), n - 1, XF_VALUE_F64));
    // 长度错配的 x
    std::vector<double> xShort(static_cast<size_t>(n) - 1u, 0.0);
    const XfField hxShort = MakeFieldHandle(7504u);
    XF_REQUIRE_ST("bind xshort",
                  XfField_BindData(hxShort, xShort.data(), n - 1, XF_VALUE_F64));
    // 从未绑定的句柄（形态合法但无数据段）
    const XfField hUnbound = MakeFieldHandle(7505u);

    // ① x 长度 ≠ 阶数 ⇒ 形状错，且 y 不被写
    XF_ASSERT_ST(XfMat_SpMV(mat, hxShort, hy, 1.0, 0.0), XF_LINALG_SHAPE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(ybuf[static_cast<size_t>(i)], kSentinel);
    }
    // ② y 长度 ≠ 阶数 ⇒ 形状错，且 y 不被写
    XF_ASSERT_ST(XfMat_SpMV(mat, hx, hyShort, 1.0, 0.0), XF_LINALG_SHAPE);
    for (size_t i = 0; i < yShort.size(); ++i) {
        XF_ASSERT_EQ(yShort[i], kSentinel);
    }
    // ③ 句柄未绑定 ⇒ 悬空句柄
    XF_ASSERT_ST(XfMat_SpMV(mat, hUnbound, hy, 1.0, 0.0), XF_STALE_HANDLE);
    XF_ASSERT_ST(XfMat_SpMV(mat, hx, hUnbound, 1.0, 0.0), XF_STALE_HANDLE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(ybuf[static_cast<size_t>(i)], kSentinel);
    }
    // ④ 句柄形态非法（NULL）⇒ 参数非法
    XF_ASSERT_ST(XfMat_SpMV(mat, XF_HANDLE_NULL, hy, 1.0, 0.0), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMat_SpMV(mat, hx, XF_HANDLE_NULL, 1.0, 0.0), XF_BAD_PARAM);
    // ⑤ 矩阵句柄悬空 ⇒ 悬空句柄
    XF_ASSERT_ST(XfMat_SpMV(XF_HANDLE_NULL, hx, hy, 1.0, 0.0), XF_STALE_HANDLE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(ybuf[static_cast<size_t>(i)], kSentinel);
    }
    // ⑥ MulVec / SpMVTranspose 同样拦
    XF_ASSERT_ST(XfMat_MulVec(mat, hxShort, hy), XF_LINALG_SHAPE);
    XF_ASSERT_ST(XfMat_SpMVTranspose(mat, hxShort, hy, 1.0, 0.0), XF_LINALG_SHAPE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(ybuf[static_cast<size_t>(i)], kSentinel);
    }
    // ⑦ 向量级入口的负路径
    std::vector<double> yv(static_cast<size_t>(n), kSentinel);
    const XfField hyv = MakeFieldHandle(7506u);
    XF_REQUIRE_ST("bind yv", XfField_BindData(hyv, yv.data(), n, XF_VALUE_F64));
    XF_ASSERT_ST(XfVec_Axpy(1.0, hyv, hxShort), XF_LINALG_SHAPE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(yv[static_cast<size_t>(i)], kSentinel);
    }
    XfScalar dot = kSentinel;
    XF_ASSERT_ST(XfVec_Dot(hx, hxShort, &dot), XF_LINALG_SHAPE);
    XF_ASSERT_EQ(static_cast<double>(dot), kSentinel);
    XF_ASSERT_ST(XfVec_Dot(hx, hx, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfVec_Scal(hUnbound, 1.0), XF_STALE_HANDLE);
    XF_ASSERT_ST(XfVec_Axpy(1.0, hUnbound, hx), XF_STALE_HANDLE);
    XF_ASSERT_ST(XfVec_Scal(XF_HANDLE_NULL, 1.0), XF_BAD_PARAM);

    XfField_UnbindData(hx);
    XfField_UnbindData(hy);
    XfField_UnbindData(hyShort);
    XfField_UnbindData(hxShort);
    XfField_UnbindData(hyv);
    XfArena_Destroy(arena);
}

// ═══════════════════════════════════════════════════════════════════════════
//  判据 7：值型错配 ⇒ `XF_LINALG_SHAPE`（**与长度错配同码** · 变严）
// ═══════════════════════════════════════════════════════════════════════════
//
//  ⚠ **本文件 rev1 时没有任何值型错配断言** ⇒ 本判据的断言**全部是新增**
//    （**不是**「改既有断言」）⇒ 既有断言**一条未改**。
//  ⚠ **三条取数路径各钉一条**（三处是**独立**的改码点，缺一条就有一处没被
//    钉住 ⇒ 实现退回旧码时仍可能全绿）：
//    ① `AcquireMatView`    —— 矩阵的数值段值型非 F64；
//    ② `AcquireVecView`    —— **只读**通道的场值型非 F64；
//    ③ `AcquireVecViewMut` —— **可写**通道的场值型非 F64。
//  ⚠ **出参保持原值**：值型错配在**任何写入之前**判定 ⇒ 失败后出参逐位未变。
//  ⚠ **严重级变化（MILD → SERIOUS）**：值型错配此前报 `XF_NOT_IMPLEMENTED`
//    （**MILD** = 「可忽略的降级」）⇒ 本项换到 `XF_LINALG_SHAPE`（**SERIOUS**）
//    ⇒ **变严**（调用方须更重视）⇒ 下面一条断言把该事实**钉在可执行处**。
void CaseValueTypeMismatch()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;

    // F64 矩阵（正常对照）与 F32 矩阵（值型错配用）
    XfMat mat64 = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create F64", BuildMat(b, XF_MAT_SYMMETRIC, arena, &mat64));
    XfMat mat32 = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create F32", BuildMatF32(b, XF_MAT_SYMMETRIC, arena, &mat32));

    // 场：F64 对照 + F32（值型错配用）。哨兵先填，失败后必须**逐位未变**。
    const double kSentinel64 = -777.0;
    const float  kSentinel32 = -777.0f;
    std::vector<double> x64(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        x64[static_cast<size_t>(i)] = Sample(i + 3);
    }
    std::vector<double> y64(static_cast<size_t>(n), kSentinel64);
    std::vector<float>  x32(static_cast<size_t>(n), kSentinel32);
    std::vector<float>  y32(static_cast<size_t>(n), kSentinel32);

    const XfField hx64 = MakeFieldHandle(7801u);
    const XfField hy64 = MakeFieldHandle(7802u);
    const XfField hx32 = MakeFieldHandle(7803u);
    const XfField hy32 = MakeFieldHandle(7804u);
    XF_REQUIRE_ST("bind hx64", XfField_BindData(hx64, x64.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind hy64", XfField_BindData(hy64, y64.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind hx32", XfField_BindData(hx32, x32.data(), n, XF_VALUE_F32));
    XF_REQUIRE_ST("bind hy32", XfField_BindData(hy32, y32.data(), n, XF_VALUE_F32));

    // ① 矩阵值型错配（`AcquireMatView`）⇒ 形状错（调用方前提不满足）
    XF_ASSERT_ST(XfMat_SpMV(mat32, hx64, hy64, 1.0, 0.0), XF_LINALG_SHAPE);
    for (size_t i = 0; i < y64.size(); ++i) {
        XF_ASSERT_EQ(y64[i], kSentinel64);
    }
    // ② 只读通道的场值型错配（`AcquireVecView`）
    XF_ASSERT_ST(XfMat_SpMV(mat64, hx32, hy64, 1.0, 0.0), XF_LINALG_SHAPE);
    for (size_t i = 0; i < y64.size(); ++i) {
        XF_ASSERT_EQ(y64[i], kSentinel64);
    }
    // ③ 可写通道的场值型错配（`AcquireVecViewMut`）
    XF_ASSERT_ST(XfMat_SpMV(mat64, hx64, hy32, 1.0, 0.0), XF_LINALG_SHAPE);
    for (size_t i = 0; i < y32.size(); ++i) {
        XF_ASSERT_EQ(y32[i], kSentinel32);
    }
    // ④ 转置入口同一口径
    XF_ASSERT_ST(XfMat_SpMVTranspose(mat32, hx64, hy64, 1.0, 0.0), XF_LINALG_SHAPE);
    XF_ASSERT_ST(XfMat_SpMVTranspose(mat64, hx32, hy64, 1.0, 0.0), XF_LINALG_SHAPE);
    for (size_t i = 0; i < y64.size(); ++i) {
        XF_ASSERT_EQ(y64[i], kSentinel64);
    }
    // ⑤ 向量级三入口：可写通道（Axpy 的 y / Scal）与只读通道（Dot 的 a）
    XF_ASSERT_ST(XfVec_Axpy(1.0, hy32, hx64), XF_LINALG_SHAPE);
    XF_ASSERT_ST(XfVec_Scal(hy32, 1.0), XF_LINALG_SHAPE);
    XF_ASSERT_ST(XfVec_Dot(hx32, hx64, nullptr), XF_BAD_PARAM);  // 前置：出参空 ⇒ 参数错
    XfScalar dot = 0.0;
    XF_ASSERT_ST(XfVec_Dot(hx32, hx64, &dot), XF_LINALG_SHAPE);
    for (size_t i = 0; i < y32.size(); ++i) {
        XF_ASSERT_EQ(y32[i], kSentinel32);
    }
    // ⑥ 块入口：某一列值型错配 ⇒ 整块失败，且**任何一列都不得被写**
    XfField hxBlock[1];
    XfField hyBlock[1];
    hxBlock[0] = hx32;      // F32 列
    hyBlock[0] = hy64;
    XF_ASSERT_ST(XfMat_MulVecBlock(mat64, hxBlock, 1, hyBlock), XF_LINALG_SHAPE);
    XF_ASSERT_ST(XfMat_SpMVBlock(mat64, hxBlock, 1, hyBlock, 1.0, 0.0),
                 XF_LINALG_SHAPE);
    for (size_t i = 0; i < y64.size(); ++i) {
        XF_ASSERT_EQ(y64[i], kSentinel64);
    }
    // ⑦ 严重级登记（本项**变严**：MILD → SERIOUS）
    XF_ASSERT_TRUE(XfStatus_Severity(XF_LINALG_SHAPE) == XF_SEV_SERIOUS);
    XF_ASSERT_FALSE(XF_SUCCEEDED(XF_LINALG_SHAPE));

    std::printf("  [C7] 值型错配（矩阵 F32 / 场 F32）⇒ XF_LINALG_SHAPE"
                "（严重级 SERIOUS，与长度错配同码）\n");

    XfField_UnbindData(hx64);
    XfField_UnbindData(hy64);
    XfField_UnbindData(hx32);
    XfField_UnbindData(hy32);
    XfArena_Destroy(arena);
}

// ═══════════════════════════════════════════════════════════════════════════
//  判据 6：确定性（同一输入两次运行逐位相同）
// ═══════════════════════════════════════════════════════════════════════════
void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));
    const Base b = MakeBase(4);
    const int64_t n = b.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("create", BuildMat(b, XF_MAT_SYMMETRIC, arena, &mat));

    std::vector<double> x(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 3);
    }
    std::vector<double> r1(static_cast<size_t>(n), 0.0);
    std::vector<double> r2(static_cast<size_t>(n), 0.0);
    const XfField hx = MakeFieldHandle(7601u);
    const XfField h1 = MakeFieldHandle(7602u);
    const XfField h2 = MakeFieldHandle(7603u);
    XF_REQUIRE_ST("bind x", XfField_BindData(hx, x.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind r1", XfField_BindData(h1, r1.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind r2", XfField_BindData(h2, r2.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("run 1", XfMat_SpMV(mat, hx, h1, 1.5, -0.25));
    XF_REQUIRE_ST("run 2", XfMat_SpMV(mat, hx, h2, 1.5, -0.25));
    const double d = MaxAbsDiff(r1, r2);
    std::printf("  [C6] 同一输入两次运行: max|Δ| = %.3e (逐元素精确相等=%s)\n", d,
                ExactEqual(r1, r2) ? "是" : "否");
    XF_ASSERT_TRUE(ExactEqual(r1, r2));
    XF_ASSERT_EQ(d, 0.0);

    // 块乘的确定性
    std::vector<double> b1(static_cast<size_t>(n), 0.0);
    std::vector<double> b2(static_cast<size_t>(n), 0.0);
    const XfField hb1 = MakeFieldHandle(7604u);
    const XfField hb2 = MakeFieldHandle(7605u);
    XF_REQUIRE_ST("bind b1", XfField_BindData(hb1, b1.data(), n, XF_VALUE_F64));
    XF_REQUIRE_ST("bind b2", XfField_BindData(hb2, b2.data(), n, XF_VALUE_F64));
    XfField hxb[1];
    XfField hyb1[1];
    XfField hyb2[1];
    hxb[0] = hx;
    hyb1[0] = hb1;
    hyb2[0] = hb2;
    XF_REQUIRE_ST("block 1", XfMat_MulVecBlock(mat, hxb, 1, hyb1));
    XF_REQUIRE_ST("block 2", XfMat_MulVecBlock(mat, hxb, 1, hyb2));
    const double db = MaxAbsDiff(b1, b2);
    std::printf("  [C6] 块乘两次运行: max|Δ| = %.3e\n", db);
    XF_ASSERT_TRUE(ExactEqual(b1, b2));
    XF_ASSERT_EQ(db, 0.0);

    XfField_UnbindData(hx);
    XfField_UnbindData(h1);
    XfField_UnbindData(h2);
    XfField_UnbindData(hb1);
    XfField_UnbindData(hb2);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    CaseSpMVBitwiseVsRaw();
    CaseSymmetryExpansion();
    CaseTranspose();
    CaseVecOps();
    CaseBlock();
    CaseNegativePaths();
    CaseValueTypeMismatch();
    CaseDeterminism();
    XfTest::Report("[Unit/Linalg/OperHandle]");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
