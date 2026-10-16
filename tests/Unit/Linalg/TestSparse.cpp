/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   TestSparse.cpp
 *  模块:   tests / unit / linalg（L2 稀疏与直解）
 *  职责:   阶段 1（CSR + SpMV + 行归属）与阶段 2（排序）的**逐条对账**
 *          （`txt/XF/16_测试与验证方法学.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 *  说明:
 *      **对账基准是独立的，不是"跑两遍比一致"**（ADR-0024）：SpMV 对拍的是
 *      稠密三元组朴素实现（数学事实），排序对拍的是**同一矩阵在自然序下的
 *      填充/带宽**（可解析计算的基线）。两个基准都与被测实现不共享代码路径。
 *
 *      **打印实测数字**：填充、带宽、指纹、残差都要能看到具体值——「跑通不崩」
 *      不是证据，「填充从 12034 降到 3102」才是。
 *----------------------------------------------------------------------------
 *  依赖:   xf/linalg/sparse、xf/linalg/oper、xf/linalg/ordering、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（G 组阶段 1/2 对账）
 *      2026-10-16  rev2  **D-02 修缺陷：调用侧判码缺失**（只改测试，不改实现）
 *                        ① `BuildMat` 不再丢弃 `XfMat_CreatePattern` 的返回码——它
 *                           原样把码交给调用方。丢弃它意味着「矩阵没建成」会被后面
 *                           每个入口报成 `XF_STALE_HANDLE`，真因被盖住；
 *                        ② 新增 `XF_REQUIRE_ST` / `XF_REQUIRE_HANDLE` 两个**前置
 *                           条件**判码宏：失败即打印状态码文本（`XfStatus_Text`）并
 *                           **中止该用例**，而不是带着无效句柄继续跑；
 *                        ③ 补 `XfMat_CreatePattern` 负路径：空 Arena、空 desc、
 *                           `rowPtrNums != rowNums + 1`，以及**失败不写出参**的
 *                           出参哨兵校验。
 *                          断言计数口径不变（套件级宏调用次数之和）。
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Oper.h"
#include "XF/Linalg/Ordering.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

// ── 本层内部数值内核（定义于 Sparse/Csr.cpp）─────────────────────────────
extern "C" {
XfStatus XfCsr_SpMVRaw(const int64_t* rowPtr, const int32_t* colIdx,
                       const double* val, int64_t n, const double* x, double* y,
                       double alpha, double beta);
XfStatus XfCsr_SpMVTransposeRaw(const int64_t* rowPtr, const int32_t* colIdx,
                                const double* val, int64_t n, const double* x,
                                double* y, double alpha, double beta);
XfStatus XfVec_AxpyRaw(double alpha, double* y, const double* x, int64_t n);
XfStatus XfVec_ScalRaw(double* x, double alpha, int64_t n);
XfStatus XfVec_DotRaw(const double* a, const double* b, int64_t n, double* value);
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind);
}

namespace {

// ── 测试基：k×k 的 5 点 Laplacian，**只存下三角**（XF_MAT_SYMMETRIC 契约）──
struct Grid {
    int32_t      k;      ///< 每边节点数
    int64_t      n;      ///< 阶数 = k²
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;      ///< 与 colIdx 一一对应（下三角）
    std::vector<double>  dense;    ///< 稠密 n×n **对称补全**（诊断用）
    std::vector<double>  stored;   ///< 稠密 n×n **只含存储的半边**（SpMV 对拍基准）
};

int32_t Node(const Grid& g, int32_t i, int32_t j)
{
    return static_cast<int32_t>(j * g.k + i);
}

/// 构造 5 点 Laplacian 的下三角存储 + 稠密副本。
/// ⚠ 稠密副本由**独立的双重循环**填（不看 colIdx），故它与 CSR 路径不共享
///   任何代码——这才是「对拍」而非「自证」。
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
            // 下三角：只收 (me, 左) (me, 上) (me, me)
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
    // ⚠ 行内列索引必须**升序**：`(左, 上, 对角)` 在 i>0 且 j>0 时不是升序，
    //   故按行排序（同时搬运数值）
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

/// 确定性向量（splitmix 固定序列，不用 RNG：RNG 的调用次序是新的不可复现源）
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

// ── 前置条件判码：失败即**中止当前用例**（理由见各宏的说明）────────────────

/// 判码失败 ⇒ 记一条失败 + 打印**状态码与文本** + **立刻中止当前用例**。
///
/// ⚠ 为何不复用 `XF_ASSERT_OK`（`00 篇 §6`：API 边界一律判码，测试同样适用）：
///   框架的断言**记录失败但继续**（一次运行暴露多个问题，见 Assert.h 文件头），
///   而「建模式失败」是**前置条件不成立**——此时句柄仍是 `XF_HANDLE_NULL`，
///   带着它继续跑，后面每个入口只会报 `XF_STALE_HANDLE`，**真因被盖住**，
///   排障成本翻倍。故此处的正确反应是立刻停，而不是"跑完再看"。
/// ⚠ 宏内含 `return`，**只能**用在返回 `void` 的用例函数体内。
/// ⚠ 计数口径不变：与 `XF_ASSERT_OK` 相同，每次宏调用计 1 条套件级断言。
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
///
/// ⚠ 为什么光判码还不够：`XF_OK` 却交回 `XF_HANDLE_NULL` 是内核违约，而它对后续
///   调用链的表现与"压根没判码"完全一样（`XF_STALE_HANDLE`），同样盖住真因。
#define XF_REQUIRE_HANDLE(mat)                                                   \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if ((mat) == XF_HANDLE_NULL) {                                           \
            ::XfTest::Fail(__FILE__, __LINE__, #mat " != XF_HANDLE_NULL");        \
            std::printf("       XF_OK 却交回空句柄 -- 建模式违约, 中止本用例\n"); \
            return;                                                              \
        }                                                                        \
    } while (0)

/// 建矩阵句柄（对称下三角存储）。
///
/// @return `XfMat_CreatePattern` 的**原样返回码**——本辅助**不吞码**。
/// @note  调用方**必须**经 `XF_REQUIRE_ST` 判码：丢弃返回码会让"矩阵没建成"
///        退化成后续入口的 `XF_STALE_HANDLE` 或段错误（D-02 的原缺陷）。
/// @note  失败时 `*mat` 保持调用方传入的值（`00 篇 §1.3`：失败不写出参），
///        故调用方须先自行初始化为 `XF_HANDLE_NULL`。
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
    desc.domainNums = 4;
    desc.rowOwner = nullptr;
    return XfMat_CreatePattern(arena, &desc, mat);
}

/// `XfOrdering` 在公共头里**只有前向声明**（不完整类型），调用方无法声明该
/// 类型的对象。契约的形态是「调用方自备句柄槽位 + 指针进出」，故此处用一个
/// 自备的 8 字节槽来持有它——与 `Core/Handle.h` 的句柄位布局同款做法。
struct OrdSlot {
    void* p = nullptr;
    XfOrdering* As() { return static_cast<XfOrdering*>(static_cast<void*>(&p)); }
    const XfOrdering* AsC() const
    {
        return static_cast<const XfOrdering*>(static_cast<const void*>(&p));
    }
};

// ── 用例 1：CSR 建模式的负路径（模式错误必须在**入口**拦）─────────────────
void CaseCreatePatternNegative()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    Grid g = MakeGrid(4);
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
    XfMat mat = XF_HANDLE_NULL;

    // structSize 不匹配（ABI 版本门）
    XfMatDesc bad = desc;
    bad.structSize = 3;
    XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &mat), XF_BAD_PARAM);

    // ⚠ 最常见的模式构造错误：rowPtr 末项 ≠ 阶数
    std::vector<int64_t> rp = g.rowPtr;
    rp[static_cast<size_t>(g.n)] = rp[static_cast<size_t>(g.n)] + 1;
    bad = desc;
    bad.rowPtr = rp.data();
    XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &mat), XF_BAD_PARAM);

    // 行内列索引非升序
    std::vector<int32_t> ci = g.colIdx;
    if (g.rowPtr[1] - g.rowPtr[0] >= 2) {
        const int32_t t = ci[0];
        ci[0] = ci[1];
        ci[1] = t;
        bad = desc;
        bad.colIdx = ci.data();
        XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &mat), XF_BAD_PARAM);
    }

    // 布尔矩阵值非法（04 篇 §4.3）
    bad = desc;
    bad.valueKind = XF_VALUE_BOOL;
    XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &mat), XF_BAD_PARAM);

    // 空 Arena / 空描述符：入口参数非法（`Sparse.h` 的 @return：参数非法 → BAD_PARAM）
    bad = desc;
    XfMat matNoArena = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfMat_CreatePattern(nullptr, &bad, &matNoArena), XF_BAD_PARAM);
    XF_ASSERT_EQ(matNoArena, XF_HANDLE_NULL);   // 失败不写出参
    XfMat matNoDesc = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfMat_CreatePattern(arena, nullptr, &matNoDesc), XF_BAD_PARAM);
    XF_ASSERT_EQ(matNoDesc, XF_HANDLE_NULL);

    // ⚠ rowPtr **数组长度**与「rowNums+1」这个强制不变量不符。
    //   与上面"rowPtr 末项 ≠ 阶数"是**两种不同的错**：那条查内容，这条查长度——
    //   长度错配在超大模型上正是越界读的来源（`Oper.h` 的 XF_LINALG_SHAPE 同源
    //   论证：「长度错配必须入口拦」），故同样必须是 XF_BAD_PARAM。
    bad = desc;
    bad.rowPtrNums = g.n;
    XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &mat), XF_BAD_PARAM);

    // ⚠ 出参哨兵：失败路径**不得**改写出参（`00 篇 §1.3`：除 XF_OVERFLOW 外一切
    //   失败不写出参）。哨兵取非零值：实现若"顺手"把出参清成 XF_HANDLE_NULL，
    //   这条立刻把它抓出来——而不是留给下一次调用报 STALE_HANDLE。
    XfMat matGuard = static_cast<XfMat>(0xA5A5A5A5A5A5A5A5ull);
    bad = desc;
    bad.structSize = 3;
    XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &matGuard), XF_BAD_PARAM);
    XF_ASSERT_EQ(matGuard, static_cast<XfMat>(0xA5A5A5A5A5A5A5A5ull));

    // 悬空句柄
    XF_ASSERT_ST(XfMat_Zero(XF_HANDLE_NULL), XF_STALE_HANDLE);
    XF_ASSERT_ST(XfMat_Nnz(XF_HANDLE_NULL, nullptr), XF_BAD_PARAM);

    XfArena_Destroy(arena);
}

// ── 用例 2：SpMV 对拍**稠密三元组朴素实现**（阶段 1 的核心对账）─────────
void CaseSpMVAgainstDense()
{
    const Grid g = MakeGrid(9);          // n = 81
    std::vector<double> x(g.n), y(g.n, 0.0), ref(g.n, 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i);
    }
    // 基准：稠密 n×n 的三重循环（独立路径，不读 colIdx）。
    // ⚠ 用 `stored` 而非对称补全 `dense`：契约规定对称矩阵**只存一半**，
    //   SpMV 只按存储的那一半参与计算（`Oper.h` 的 `@note`）。用补全当基准
    //   会对拍一个契约上不存在的算子。
    for (int64_t r = 0; r < g.n; ++r) {
        double acc = 0.0;
        for (int64_t c = 0; c < g.n; ++c) {
            acc += g.stored[static_cast<size_t>(r) * g.n + c] *
                   x[static_cast<size_t>(c)];
        }
        ref[static_cast<size_t>(r)] = acc;
    }
    XF_ASSERT_OK(XfCsr_SpMVRaw(g.rowPtr.data(), g.colIdx.data(), g.val.data(),
                               g.n, x.data(), y.data(), 1.0, 0.0));
    const double err = MaxAbsDiff(y, ref);
    std::printf("  SpMV 对稠密三元组: max|Δ| = %.3e  (‖Ax‖₂ = %.6f)\n",
                err, Norm2(ref));
    XF_ASSERT_TRUE(err <= 1e-13);

    // β=1 的累加路径与 α=0 的覆写路径
    // y2 = 2·A·x + 3·y
    std::vector<double> y2 = y;
    XF_ASSERT_OK(XfCsr_SpMVRaw(g.rowPtr.data(), g.colIdx.data(), g.val.data(),
                               g.n, x.data(), y2.data(), 2.0, 3.0));
    for (size_t i = 0; i < y2.size(); ++i) {
        y2[i] -= 3.0 * y[i];
    }
    for (size_t i = 0; i < ref.size(); ++i) {
        ref[i] *= 2.0;
    }
    XF_ASSERT_TRUE(MaxAbsDiff(y2, ref) <= 1e-13);
}

// ── 用例 3：转置 SpMV 的 **Aᵀᵀ == A** ────────────────────────────────────
void CaseTransposeRoundTrip()
{
    const Grid g = MakeGrid(9);
    std::vector<double> x(g.n), t(g.n, 0.0), back(g.n, 0.0), ref(g.n, 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 7);
    }
    XF_ASSERT_OK(XfCsr_SpMVRaw(g.rowPtr.data(), g.colIdx.data(), g.val.data(),
                               g.n, x.data(), ref.data(), 1.0, 0.0));
    // 先转置再转置 ⇒ 回到 A·x
    XF_ASSERT_OK(XfCsr_SpMVTransposeRaw(g.rowPtr.data(), g.colIdx.data(),
                                        g.val.data(), g.n, x.data(), t.data(),
                                        1.0, 0.0));
    XF_ASSERT_OK(XfCsr_SpMVTransposeRaw(g.rowPtr.data(), g.colIdx.data(),
                                        g.val.data(), g.n, t.data(), back.data(),
                                        1.0, 0.0));
    const double err = MaxAbsDiff(back, ref);
    std::printf("  转置 SpMV: ‖(Aᵀᵀx) − Ax‖∞ = %.3e\n", err);
    XF_ASSERT_TRUE(err <= 1e-13);

    // ⚠ **不**断言「对称矩阵下 Aᵀ == A」：XF 的对称存储只存下三角，其转置
    //   是上三角，`Oper.h` 明写「上三角装配了不会被镜像」。Aᵀ == A 只在**有效
    //   算子**（对称补全）上成立，那是 `XfOrder_Apply` 与直解层关心的事。
    //   这里要验的是结构性恒等式 Aᵀᵀ == A（上一段已验）。
    std::vector<double> t2(g.n, 0.0);
    XF_ASSERT_OK(XfCsr_SpMVTransposeRaw(g.rowPtr.data(), g.colIdx.data(),
                                        g.val.data(), g.n, x.data(), t2.data(),
                                        1.0, 0.0));
    XF_ASSERT_TRUE(MaxAbsDiff(t, t2) == 0.0);   // 同输入同输出 ⇒ 逐位可复现
}

// ── 用例 4：向量级运算（点积的单线程串行折叠 = 确定性载体）────────────────
void CaseVectorOps()
{
    const int64_t n = 257;
    std::vector<double> a(n), b(n), y(n), copy(n);
    for (int64_t i = 0; i < n; ++i) {
        a[static_cast<size_t>(i)] = Sample(i);
        b[static_cast<size_t>(i)] = Sample(i + 1000);
        y[static_cast<size_t>(i)] = Sample(i + 2000);
    }
    // axpy：别名（x 与 y 同场）必须给出与"先拷贝再累加"逐位相同的结果
    copy = y;
    XF_ASSERT_OK(XfVec_AxpyRaw(2.5, y.data(), a.data(), n));
    XF_ASSERT_OK(XfVec_AxpyRaw(2.5, copy.data(), a.data(), n));
    XF_ASSERT_TRUE(MaxAbsDiff(y, copy) == 0.0);

    // scal：alpha == 0 是合法输入且必须成功（清零路径）
    XF_ASSERT_OK(XfVec_ScalRaw(copy.data(), 0.0, n));
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_TRUE(copy[static_cast<size_t>(i)] == 0.0);
    }
    // dot：串行折叠，重算 100 次必须逐位相同
    double first = 0.0;
    XF_ASSERT_OK(XfVec_DotRaw(a.data(), b.data(), n, &first));
    bool same = true;
    for (int i = 0; i < 100; ++i) {
        double again = 0.0;
        XF_ASSERT_OK(XfVec_DotRaw(a.data(), b.data(), n, &again));
        same = same && (again == first);
    }
    XF_ASSERT_TRUE(same);
    std::printf("  点积 100 次逐位相同: %s (值 = %.15f)\n",
                same ? "是" : "否", first);
}

// ── 用例 5：行→域归属（并行装配纪律底座）─────────────────────────────────
void CaseRowOwner()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    const Grid g = MakeGrid(6);          // n = 36
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    // 未设置归属时按单域 0（"没并行"的退化情形，必须成功而非报错）
    int32_t d = -1;
    XF_ASSERT_OK(XfMat_RowOwner(mat, 5, &d));
    XF_ASSERT_EQ(d, 0);
    int64_t b = -1;
    int64_t e = -1;
    XF_ASSERT_OK(XfMat_AskDomainRange(mat, 0, &b, &e));
    XF_ASSERT_EQ(b, 0);
    XF_ASSERT_EQ(e, g.n);

    // 连续归属 ⇒ 单一区间
    std::vector<int32_t> owner(static_cast<size_t>(g.n));
    for (int64_t i = 0; i < g.n; ++i) {
        owner[static_cast<size_t>(i)] = static_cast<int32_t>(i / 9);
    }
    XF_ASSERT_OK(XfMat_SetRowOwner(mat, owner.data(), 4));
    XF_ASSERT_OK(XfMat_AskDomainRange(mat, 2, &b, &e));
    XF_ASSERT_EQ(b, 18);
    XF_ASSERT_EQ(e, 27);
    XF_ASSERT_OK(XfMat_RowOwner(mat, 19, &d));
    XF_ASSERT_EQ(d, 2);

    // 非连续归属 ⇒ XF_LINALG_SHAPE 且**不出参**
    owner[20] = 0;
    owner[21] = 2;
    XF_ASSERT_OK(XfMat_SetRowOwner(mat, owner.data(), 4));
    b = 777;
    e = 888;
    XF_ASSERT_ST(XfMat_AskDomainRange(mat, 2, &b, &e), XF_LINALG_SHAPE);
    XF_ASSERT_EQ(b, 777);      // ⚠ 出参保持原值
    XF_ASSERT_EQ(e, 888);

    // 越界域号与域数不符 ⇒ BAD_PARAM，且归属**不改**
    owner[0] = 9;
    XF_ASSERT_ST(XfMat_SetRowOwner(mat, owner.data(), 4), XF_BAD_PARAM);
    XF_ASSERT_OK(XfMat_RowOwner(mat, 0, &d));
    XF_ASSERT_EQ(d, 0);
    XF_ASSERT_ST(XfMat_SetRowOwner(mat, owner.data(), 8), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMat_RowOwner(mat, -1, &d), XF_BAD_PARAM);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 6：对称性抽样（声明与观测必须一致）───────────────────────────────
void CaseSymmetry()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    const Grid g = MakeGrid(5);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);
    XfSymmetryProbe probe;
    std::memset(&probe, 0, sizeof(probe));
    probe.structSize = static_cast<int32_t>(sizeof(XfSymmetryProbe));
    XF_ASSERT_OK(XfMat_ProbeSymmetry(mat, 1e-9, &probe));
    XF_ASSERT_EQ(probe.declared, XF_MAT_SYMMETRIC);
    XF_ASSERT_EQ(probe.observed, XF_MAT_SYMMETRIC);
    XF_ASSERT_EQ(probe.agree, 1);
    std::printf("  对称性抽样: asymRel = %.3e  skewRel = %.3f  agree = %d\n",
                probe.asymRel, probe.skewRel, probe.agree);
    XF_ASSERT_TRUE(probe.asymRel <= 1e-9);

    // 探针确定性：同一矩阵两次抽样逐位相同
    XfSymmetryProbe probe2 = probe;
    XF_ASSERT_OK(XfMat_ProbeSymmetry(mat, 1e-9, &probe2));
    XF_ASSERT_TRUE(probe2.asymRel == probe.asymRel);
    XF_ASSERT_TRUE(probe2.skewRel == probe.skewRel);

    XF_ASSERT_OK(XfMat_CheckSymmetry(mat, 1e-9));
    XF_ASSERT_ST(XfMat_CheckSymmetry(mat, 0.0), XF_BAD_PARAM);
    // structSize 门
    XfSymmetryProbe bad = probe;
    bad.structSize = 1;
    XF_ASSERT_ST(XfMat_ProbeSymmetry(mat, 1e-9, &bad), XF_BAD_PARAM);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 7：排序的**确定性**（R-01 的头号风险：100 次指纹逐位相同）────────
void CaseOrderingDeterminism()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(16u << 20, &arena));
    const Grid g = MakeGrid(10);          // n = 100
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    const XfOrderingKind kinds[5] = {
        XF_ORDER_NATURAL, XF_ORDER_RCM, XF_ORDER_ND, XF_ORDER_AMD, XF_ORDER_COLAMD
    };
    const char* names[5] = { "NATURAL", "RCM", "ND", "AMD", "COLAMD" };
    for (int t = 0; t < 5; ++t) {
        uint64_t first = 0;
        bool same = true;
        XfOrderStats st0;
        std::memset(&st0, 0, sizeof(st0));
        st0.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
        for (int r = 0; r < 100; ++r) {
            OrdSlot o;
            XfStatus st = XfOrder_Create(arena, mat, kinds[t], nullptr, o.As());
            if (st != XF_OK) {
                std::printf("  %s: XfOrder_Create 返回 %d（跳过确定性对账）\n",
                            names[t], static_cast<int>(st));
                same = false;
                break;
            }
            uint64_t fp = 0;
            XF_ASSERT_OK(XfOrder_AskFingerprint(o.AsC(), &fp));
            if (r == 0) {
                first = fp;
                XfOrderStats s;
                std::memset(&s, 0, sizeof(s));
                s.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
                XF_ASSERT_OK(XfOrder_AskStats(o.AsC(), &s));
                st0 = s;
            } else if (fp != first) {
                same = false;
            }
        }
        std::printf("  %-7s 指纹 = 0x%016llx  100 次逐位相同 = %s  "
                    "nnz(L) = %lld  带宽 = %lld（自然序 %lld）\n",
                    names[t], static_cast<unsigned long long>(first),
                    same ? "是" : "否",
                    static_cast<long long>(st0.nnzFactorEst),
                    static_cast<long long>(st0.bandwidth),
                    static_cast<long long>(st0.bandwidthNat));
        XF_ASSERT_TRUE(same);
        if (t != 0) {
            // 质量：排序后带宽**不高于**自然序（否则排序没起作用）
            XF_ASSERT_TRUE(st0.bandwidth <= st0.bandwidthNat);
        }
    }
    // METIS 未注册 ⇒ NOT_IMPLEMENTED，**不**静默退回自然序
    OrdSlot mo;
    XF_ASSERT_ST(XfOrder_Create(arena, mat, XF_ORDER_METIS, nullptr, mo.As()),
                 XF_NOT_IMPLEMENTED);

    // 填充满限 ⇒ FILL_EXCEED 且不出参
    XfOrderingOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
    opts.fillLimit = 10;      // 必然超出
    int sentinel = 0x5A5A;
    void* guard = &sentinel;
    XF_ASSERT_ST(XfOrder_Create(arena, mat, XF_ORDER_AMD, &opts,
                                static_cast<XfOrdering*>(guard)),
                 XF_LINALG_FILL_EXCEED);
    XF_ASSERT_EQ(sentinel, 0x5A5A);   // ⚠ 出参未被改写

    // 统计出参的 structSize 门
    XfOrderStats st;
    std::memset(&st, 0, sizeof(st));
    st.structSize = 7;
    OrdSlot o3;
    XF_ASSERT_OK(XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, o3.As()));
    XF_ASSERT_ST(XfOrder_AskStats(o3.AsC(), &st), XF_BAD_PARAM);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 8：置换视图的不变量 + Apply 的**语义保持**────────────────────────
void CaseOrderApply()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(16u << 20, &arena));
    const Grid g = MakeGrid(8);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);
    // 装配数值（Apply 必须连数值一起搬）
    void* data = nullptr;
    XF_ASSERT_OK(XfMat_Data(mat, &data));
    std::memcpy(data, g.val.data(), g.val.size() * sizeof(double));
    XF_ASSERT_OK(XfMat_Assemble(mat, 0));

    std::vector<double> x(g.n), before(g.n, 0.0), xp(g.n, 0.0), after(g.n, 0.0);
    for (int64_t i = 0; i < g.n; ++i) {
        x[static_cast<size_t>(i)] = Sample(i + 3);
    }
    const int64_t* rp = nullptr;
    const int32_t* ci = nullptr;
    int64_t n = 0;
    XF_ASSERT_OK(XfCsr_PatternView(mat, &rp, &ci, &n, nullptr, nullptr, nullptr));

    OrdSlot o;
    XF_ASSERT_OK(XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, o.As()));
    const int32_t* perm = nullptr;
    const int32_t* inv = nullptr;
    XF_ASSERT_OK(XfOrder_AskPerm(o.AsC(), &perm, &inv));
    // 不变量：inv[perm[k]] == k
    bool bij = true;
    for (int64_t k = 0; k < n; ++k) {
        bij = bij && (inv[perm[k]] == static_cast<int32_t>(k));
    }
    XF_ASSERT_TRUE(bij);
    for (int64_t k = 0; k < n; ++k) {
        int64_t nr = -1;
        XF_ASSERT_OK(XfOrder_MapRow(o.AsC(), perm[k], &nr));
        XF_ASSERT_EQ(nr, static_cast<int64_t>(k));
    }

    XF_ASSERT_OK(XfCsr_SpMVRaw(rp, ci, static_cast<const double*>(data), n,
                               x.data(), before.data(), 1.0, 0.0));
    // 施加排序后，(PA Pᵀ)(P x) 必须等于 A x
    XF_ASSERT_OK(XfOrder_Apply(o.AsC(), mat));
    for (int64_t k = 0; k < n; ++k) {
        xp[static_cast<size_t>(k)] = x[static_cast<size_t>(perm[k])];
    }
    XF_ASSERT_OK(XfCsr_PatternView(mat, &rp, &ci, &n, nullptr, nullptr, nullptr));
    XF_ASSERT_OK(XfMat_Data(mat, &data));
    XF_ASSERT_OK(XfCsr_SpMVRaw(rp, ci, static_cast<const double*>(data), n,
                               xp.data(), after.data(), 1.0, 0.0));
    const double err = MaxAbsDiff(after, before);
    std::printf("  Apply 后 ‖(PAPᵀ)(Px) − Ax‖∞ = %.3e\n", err);
    XF_ASSERT_TRUE(err <= 1e-12);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 9：EstimateFill（排序**之前**的容量规划）─────────────────────────
void CaseEstimateFill()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    const Grid g = MakeGrid(12);          // n = 144
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);
    const XfOrderingKind kinds[4] = {
        XF_ORDER_NATURAL, XF_ORDER_RCM, XF_ORDER_AMD, XF_ORDER_ND
    };
    const char* names[4] = { "NATURAL", "RCM", "AMD", "ND" };
    int64_t base = 0;
    for (int t = 0; t < 4; ++t) {
        int64_t est = 0;
        int64_t bw = 0;
        XF_ASSERT_OK(XfOrder_EstimateFill(mat, kinds[t], nullptr, &est, &bw));
        if (t == 0) {
            base = est;
        }
        std::printf("  EstimateFill %-7s nnz(L) = %6lld  带宽 = %3lld  "
                    "相对自然序 %.2f×\n",
                    names[t], static_cast<long long>(est),
                    static_cast<long long>(bw),
                    static_cast<double>(est) / static_cast<double>(base));
        if (t != 0) {
            XF_ASSERT_TRUE(est <= base);   // 排序不得比自然序更差
        }
    }
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace


int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出，表现为「空输出 + 退出码 0」的假象
    //   （docs/DEFECTS/D-01 §D-01-C）。此项由测试组发现，与实现无关。
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 稀疏 · 阶段 1/2 对账 ==\n");
    CaseCreatePatternNegative();
    CaseSpMVAgainstDense();
    CaseTransposeRoundTrip();
    CaseVectorOps();
    CaseRowOwner();
    CaseSymmetry();
    CaseOrderingDeterminism();
    CaseOrderApply();
    CaseEstimateFill();
    XfTest::Report("LinalgSparse");
    return XfTest::FailCount();
}
