/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestEstimateFill.cpp
 *  模块:   tests / unit / linalg（L2 排序 · 填充预估）
 *  职责:   ORDER-ESTFILL：AMDe 填充预估与真分解**同口径**的对账
 *          （`txt/XF/16_测试与验证方法学.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件验的是「预估的口径与真分解是不是同一个」**，不是排序算法的质量。
 *      公共头 `include/XF/Linalg/Ordering.h:231` 承诺：预估入口的 `opts`
 *      「须与随后 `XfOrder_Create` 同口径」。修复前该承诺**未兑现**：预估的
 *      AMDe 分支调的是 `OrderAmdLike(&g, nn, nullptr, …)` ⇒ **外部度被丢弃**
 *      ⇒ 预估 ≡ 普通 AMD ⇒ 对 AMDe **系统性低估填充**。
 *
 *      **后果链（本套件的端到端判据）**：调用方按低估的填充设 `fillLimit`
 *      ⇒ 真分解时超限 ⇒ `XF_LINALG_FILL_EXCEED` ⇒ **选型阶段看不出问题、
 *      运行期才炸**。故除「预估 vs 实际」外，另有一条**以 `fillLimit` 为
 *      载体**的判据：按预估设限 ⇒ 分解**必须**成功。
 *
 *      **oracle 独立**：预估与实际的对比里，「实际」一律取自**真实分解结果**
 *      ——`XfOrder_Create` 造出的句柄的 `XfOrderStats.nnzFactorEst`（即
 *      `fillLimit` 判定所用的那个 nnz(L)）。**不用实现内部中间量自证**。
 *
 *      **「预估与实际的关系」是可对账的**：在 **XF 实现内**，预估与真分解走
 *      同一条路径（同一建图、同一排序、同一 `XfCsr_SymbolicAnalyze`）⇒
 *      **逐位相等**；⚠ 它**不是跨实现的承诺**（公共头那条「不同实现 nnz(L)
 *      之比 1.2–1.5」讲的是**别的实现**）⇒ 容量规划仍须乘余量。
 *
 *      **外部度取值必须非均匀**：均匀取值（全体 +k）不改变任何节点的相对
 *      次序 ⇒ 排序逐位不变 ⇒ 拿它当「外部度被消费」的证据会**假通过**。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/ordering、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（ORDER-ESTFILL：AMDe 预估口径与负路径对账）
 *============================================================================*/
#include "XF/Linalg/Ordering.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

// ── 测试基：5 点 Laplacian（2D，只存下三角）与 7 点 Laplacian（3D）─────────
struct Grid {
    int64_t               n = 0;
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
};

int32_t Node2(int32_t k, int32_t i, int32_t j)
{
    return j * k + i;
}

/// 2D 五点 Laplacian 的下三角存储（行内列索引升序）。
Grid MakeGrid2(int32_t k)
{
    Grid g;
    g.n = static_cast<int64_t>(k) * k;
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = Node2(k, i, j);
            if (i > 0) { g.colIdx.push_back(Node2(k, i - 1, j)); }
            if (j > 0) { g.colIdx.push_back(Node2(k, i, j - 1)); }
            g.colIdx.push_back(me);
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    for (int64_t r = 0; r < g.n; ++r) {
        const int64_t b = g.rowPtr[static_cast<size_t>(r)];
        const int64_t e = g.rowPtr[static_cast<size_t>(r) + 1];
        for (int64_t a = b + 1; a < e; ++a) {
            const int32_t key = g.colIdx[static_cast<size_t>(a)];
            int64_t t = a - 1;
            while (t >= b && g.colIdx[static_cast<size_t>(t)] > key) {
                g.colIdx[static_cast<size_t>(t) + 1] = g.colIdx[static_cast<size_t>(t)];
                --t;
            }
            g.colIdx[static_cast<size_t>(t) + 1] = key;
        }
    }
    return g;
}

/// 3D 七点 Laplacian 的下三角存储（行内列索引升序；层 → 行 → 列的编号序）。
Grid MakeGrid3(int32_t k)
{
    Grid g;
    g.n = static_cast<int64_t>(k) * k * k;
    g.rowPtr.push_back(0);
    for (int32_t l = 0; l < k; ++l) {
        for (int32_t j = 0; j < k; ++j) {
            for (int32_t i = 0; i < k; ++i) {
                const int32_t me = (l * k + j) * k + i;
                if (i > 0) { g.colIdx.push_back(me - 1); }
                if (j > 0) { g.colIdx.push_back(me - k); }
                if (l > 0) { g.colIdx.push_back(me - k * k); }
                g.colIdx.push_back(me);
                g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
            }
        }
    }
    for (int64_t r = 0; r < g.n; ++r) {
        const int64_t b = g.rowPtr[static_cast<size_t>(r)];
        const int64_t e = g.rowPtr[static_cast<size_t>(r) + 1];
        for (int64_t a = b + 1; a < e; ++a) {
            const int32_t key = g.colIdx[static_cast<size_t>(a)];
            int64_t t = a - 1;
            while (t >= b && g.colIdx[static_cast<size_t>(t)] > key) {
                g.colIdx[static_cast<size_t>(t) + 1] = g.colIdx[static_cast<size_t>(t)];
                --t;
            }
            g.colIdx[static_cast<size_t>(t) + 1] = key;
        }
    }
    return g;
}

/// 建矩阵句柄（对称下三角存储）。**不吞返回码**——调用方须经 `XF_REQUIRE_ST` 判码。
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
    return XfMat_CreatePattern(arena, &desc, mat);
}

/// `XfOrdering` 在公共头里**只有前向声明**（不完整类型），调用方只能自备
/// 一个存放句柄的槽位——与 `Core/Handle.h` 的句柄位布局同款做法。
struct OrdSlot {
    void* p = nullptr;
    XfOrdering* As() { return static_cast<XfOrdering*>(static_cast<void*>(&p)); }
    const XfOrdering* AsC() const
    {
        return static_cast<const XfOrdering*>(static_cast<const void*>(&p));
    }
};

/// 前置条件失败即中止该用例（判码宏，含 `return`，只能用在 void 用例体内）。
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

#define XF_REQUIRE_HANDLE(mat)                                                   \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if ((mat) == XF_HANDLE_NULL) {                                           \
            ::XfTest::Fail(__FILE__, __LINE__, #mat " != XF_HANDLE_NULL");        \
            std::printf("       XF_OK 却交回空句柄 -- 建模式违约, 中止本用例\n"); \
            return;                                                              \
        }                                                                        \
    } while (0)

/// 置换的位级校验和（与 `Ordering.cpp` 的 `Fingerprint` 同构：FNV-1a 显式
/// 展开 ⇒ 与主机字节序无关）。用于「置换本体逐位不变」的证据。
uint64_t PermChecksum(const int32_t* p, int64_t n)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (int64_t i = 0; i < n; ++i) {
        const uint32_t v = static_cast<uint32_t>(p[i]);
        for (int32_t b = 0; b < 4; ++b) {
            const uint8_t byte = static_cast<uint8_t>((v >> (8 * b)) & 0xFFu);
            h ^= static_cast<uint64_t>(byte);
            h *= 0x100000001B3ull;
        }
    }
    return h;
}

/// 非均匀外部度（**均匀取值不改变排序 ⇒ 不能当消费性证据**）。
std::vector<int32_t> MakeExtDeg(int64_t n)
{
    std::vector<int32_t> ext(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        ext[static_cast<size_t>(i)] = static_cast<int32_t>((i * 7 + 3) % 11);
    }
    return ext;
}

/// 排序选项（外部度已挂上）。
XfOrderingOpts MakeOpts(const int32_t* ext, int32_t nums)
{
    XfOrderingOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
    opts.externalDeg = ext;
    opts.externalDegNums = nums;
    return opts;
}

// ── 用例 1：AMDe 的预估与真分解**同口径**（判据①：est ≥ actual，且相等）───
// ⚠ 「实际」取自**真实分解结果**（`XfOrder_Create` 的 `nnzFactorEst`），
//   不用实现内部中间量自证。
void CaseAmdeSameCaliber()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g2 = MakeGrid2(10);
    const Grid g3 = MakeGrid3(6);
    XfMat m2 = XF_HANDLE_NULL;
    XfMat m3 = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern(2D)", BuildMat(g2, arena, &m2));
    XF_REQUIRE_HANDLE(m2);
    XF_REQUIRE_ST("XfMat_CreatePattern(3D)", BuildMat(g3, arena, &m3));
    XF_REQUIRE_HANDLE(m3);

    struct Sub {
        const char* tag;
        XfMat       mat;
        int64_t     n;
    };
    const Sub subs[2] = {
        { "grid2 10x10  n=100", m2, g2.n },
        { "grid3 6x6x6 n=216", m3, g3.n }
    };

    for (int s = 0; s < 2; ++s) {
        const std::vector<int32_t> ext = MakeExtDeg(subs[s].n);
        XfOrderingOpts opts = MakeOpts(ext.data(), static_cast<int32_t>(subs[s].n));

        // ① 预估（排序**之前**）
        int64_t estN = -1;
        int64_t estB = -1;
        XF_REQUIRE_ST("XfOrder_EstimateFill(AMDe)",
                      XfOrder_EstimateFill(subs[s].mat, XF_ORDER_AMDE, &opts,
                                           &estN, &estB));

        // ② oracle：**真实分解结果**（`XfOrder_Create` 的 nnz(L)）
        OrdSlot slot;
        XF_REQUIRE_ST("XfOrder_Create(AMDe)",
                      XfOrder_Create(arena, subs[s].mat, XF_ORDER_AMDE, &opts,
                                     slot.As()));
        XfOrderStats st;
        std::memset(&st, 0, sizeof(st));
        st.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
        XF_REQUIRE_ST("XfOrder_AskStats", XfOrder_AskStats(slot.AsC(), &st));
        uint64_t fp = 0;
        XF_REQUIRE_ST("XfOrder_AskFingerprint",
                      XfOrder_AskFingerprint(slot.AsC(), &fp));
        const int32_t* perm = nullptr;
        const int32_t* inv = nullptr;
        XF_REQUIRE_ST("XfOrder_AskPerm", XfOrder_AskPerm(slot.AsC(), &perm, &inv));
        const uint64_t chk = PermChecksum(perm, subs[s].n);

        // ③ 判据①：预估**不得低估**真实 nnz(L)；且两者**同口径**（相等）
        XF_ASSERT_GE(estN, st.nnzFactorEst);
        XF_ASSERT_EQ(estN, st.nnzFactorEst);
        XF_ASSERT_EQ(estB, st.bandwidth);

        // ④ 外部度**真被消费**：AMDe 的预估 ≠ AMD 的预估（AMD 忽略外部度）
        int64_t amdEstN = -1;
        XF_REQUIRE_ST("XfOrder_EstimateFill(AMD)",
                      XfOrder_EstimateFill(subs[s].mat, XF_ORDER_AMD, &opts,
                                           &amdEstN, nullptr));
        XF_ASSERT_NE(estN, amdEstN);

        // ⑤ 后果链（端到端）：按**旧的（漏了外部度的）**预估设 `fillLimit`
        //    ⇒ 真分解超限 ⇒ XF_LINALG_FILL_EXCEED（这正是修复前的现象）；
        //    按**修正后的**预估设限 ⇒ 分解**必须**成功（不再运行期才炸）。
        XfOrderingOpts tight = opts;
        tight.fillLimit = amdEstN;
        OrdSlot slotTight;
        XF_ASSERT_ST(XfOrder_Create(arena, subs[s].mat, XF_ORDER_AMDE, &tight,
                                     slotTight.As()),
                     XF_LINALG_FILL_EXCEED);
        XfOrderingOpts loose = opts;
        loose.fillLimit = estN;
        OrdSlot slotLoose;
        XF_ASSERT_OK(XfOrder_Create(arena, subs[s].mat, XF_ORDER_AMDE, &loose,
                                     slotLoose.As()));
        // 失败时**出参保持原值**（`Ordering.h` 失败矩阵）
        XF_ASSERT_TRUE(slotTight.p == nullptr);

        // ⑥ 真分解路径的**排序基线**（本次修复**未改**分解侧 ⇒ 必须不变）
        //    ⚠ 基线变更必须显式（见 `Ordering.cpp` 盒式头的变更段）。
        const uint64_t fps[2] = { 0x63d5449dc2b7a5d5ull, 0x51377c8590d61ea5ull };
        const int64_t acts[2] = { 696, 3933 };
        XF_ASSERT_EQ(fp, fps[s]);
        XF_ASSERT_EQ(st.nnzFactorEst, acts[s]);
        XF_ASSERT_EQ(chk, fp);   // 置换校验和与指纹同源（perm 逐位可复现）

        std::printf("  %s  AMDe+ext：est nnz(L)=%lld  actual nnz(L)=%lld  "
                    "est bw=%lld  actual bw=%lld  指纹=0x%016llx  "
                    "（AMD 的 est=%lld ⇒ 修复前低估 %lld）\n",
                    subs[s].tag, static_cast<long long>(estN),
                    static_cast<long long>(st.nnzFactorEst),
                    static_cast<long long>(estB),
                    static_cast<long long>(st.bandwidth),
                    static_cast<unsigned long long>(fp),
                    static_cast<long long>(amdEstN),
                    static_cast<long long>(st.nnzFactorEst - amdEstN));
    }

    XfMat_Destroy(m2);
    XfMat_Destroy(m3);
    XfArena_Destroy(arena);
}

// ── 用例 2：外部度长度错配 ⇒ XF_BAD_PARAM，且**不写出参** ───────────────────
// ⚠ 负路径的数组按「声明长度」精确分配 ⇒ 「没校验 ⇒ 越界读」在 ASan 下可观测。
void CaseExtDegLengthRejected()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid2(10);
    const int32_t n = static_cast<int32_t>(g.n);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    const int32_t badLens[5] = { n - 1, n + 1, 1, 0, -1 };
    const char* badWhy[5] = { "短 1", "长 1", "只有 1", "声明 0", "声明 -1" };
    for (int t = 0; t < 5; ++t) {
        const int32_t len = badLens[t];
        std::vector<int32_t> arr(static_cast<size_t>(len > 0 ? len : 1), 7);
        int32_t dummy = 0;
        const int32_t* ptr = (len > 0) ? arr.data() : &dummy;
        const XfOrderingOpts opts = MakeOpts(ptr, len);

        // 出参哨兵：失败时实现**不得**写这两个槽位
        int64_t estN = -12345;
        int64_t estB = -6789;
        const XfStatus st = XfOrder_EstimateFill(mat, XF_ORDER_AMDE, &opts,
                                                  &estN, &estB);
        XF_ASSERT_ST(st, XF_BAD_PARAM);
        XF_ASSERT_EQ(estN, -12345);
        XF_ASSERT_EQ(estB, -6789);
        std::printf("  AMDe 外部度长度 %d（%s）⇒ st=%d 出参未改写 = %s\n",
                    static_cast<int>(len), badWhy[t], static_cast<int>(st),
                    (estN == -12345 && estB == -6789) ? "是" : "否");
    }

    // ⚠ **判据不按算法族分支**（与 `XfOrder_Create` 同一判据）：承诺以
    //   「指针非空」为条件 ⇒ 非 AMDe 族带长度不自洽的外部度数组同样被拒。
    {
        std::vector<int32_t> arr(3, 1);
        const XfOrderingOpts opts = MakeOpts(arr.data(), 3);
        int64_t estN = -12345;
        XF_ASSERT_ST(XfOrder_EstimateFill(mat, XF_ORDER_RCM, &opts, &estN, nullptr),
                     XF_BAD_PARAM);
        XF_ASSERT_EQ(estN, -12345);
    }

    // 失败**零副作用**：随后同矩阵的正常预估仍可用
    {
        int64_t estN = -1;
        XF_ASSERT_OK(XfOrder_EstimateFill(mat, XF_ORDER_AMD, nullptr, &estN, nullptr));
        XF_ASSERT_GT(estN, 0);
    }

    // 外部度指针为**空** ⇒ 不受长度约束（契约只约束「非空」的情形）
    {
        const XfOrderingOpts opts = MakeOpts(nullptr, 12345);
        int64_t estN = -1;
        int64_t estB = -1;
        XF_ASSERT_OK(XfOrder_EstimateFill(mat, XF_ORDER_AMDE, &opts, &estN, &estB));
        XF_ASSERT_GT(estN, 0);
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 3：确定性 —— 同一输入两次预估**逐位相同** ──────────────────────────
void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid3(6);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);
    const std::vector<int32_t> ext = MakeExtDeg(g.n);
    const XfOrderingOpts opts = MakeOpts(ext.data(), static_cast<int32_t>(g.n));

    int64_t estN = -1;
    int64_t estB = -1;
    XF_REQUIRE_ST("XfOrder_EstimateFill",
                  XfOrder_EstimateFill(mat, XF_ORDER_AMDE, &opts, &estN, &estB));
    for (int r = 0; r < 100; ++r) {
        int64_t n2 = -1;
        int64_t b2 = -1;
        XF_ASSERT_OK(XfOrder_EstimateFill(mat, XF_ORDER_AMDE, &opts, &n2, &b2));
        XF_ASSERT_EQ(n2, estN);
        XF_ASSERT_EQ(b2, estB);
    }
    std::printf("  AMDe+ext 100 次预估逐位相同：est nnz(L)=%lld  est bw=%lld\n",
                static_cast<long long>(estN), static_cast<long long>(estB));

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 4：AMDe 之外的族**逐位不变**（指纹 / nnz(L) / 带宽 / 置换校验和）──
// ⚠ 黄金基线取自本仓库的**排序基线**（与 `TestOrdering.cpp` 的族基线同源）；
//   基线变更**必须显式**（在实现盒式头的变更段里写明），否则本判据会红。
void CaseOtherFamiliesUnchanged()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid2(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    // ⚠ 族记录**一条一行**（不并行数组）：并行数组一旦增删条目就会**错位**
    //   （曾把 COLAMD 的基线错取成 AMDe 的 ⇒ 假红）。
    struct Fam {
        XfOrderingKind kind;
        const char*    name;
        uint64_t       fp;
        int64_t        nnz;
        int64_t        bw;
    };
    const Fam fams[7] = {
        { XF_ORDER_NATURAL, "NATURAL", 0x3cea9f2d76102aa5ull, 1009, 10 },
        { XF_ORDER_RCM,     "RCM",     0x679cf44095278525ull,  805, 10 },
        { XF_ORDER_ND,      "ND",      0xc83c137b135bb945ull,  758, 95 },
        { XF_ORDER_NDS,     "NDS",     0xc83c137b135bb945ull,  758, 95 },
        { XF_ORDER_AMD,     "AMD",     0xa634fdcc9c092a55ull,  656, 82 },
        { XF_ORDER_AMDE,    "AMDE",    0xa634fdcc9c092a55ull,  656, 82 },
        { XF_ORDER_COLAMD,  "COLAMD",  0x30f03c8cbdf10045ull,  656, 97 }
    };

    for (int t = 0; t < 7; ++t) {
        // 预估（排序之前）
        int64_t estN = -1;
        int64_t estB = -1;
        XF_REQUIRE_ST("XfOrder_EstimateFill",
                      XfOrder_EstimateFill(mat, fams[t].kind, nullptr, &estN, &estB));
        // 实际（真实分解）
        OrdSlot slot;
        XF_REQUIRE_ST("XfOrder_Create",
                      XfOrder_Create(arena, mat, fams[t].kind, nullptr, slot.As()));
        XfOrderStats st;
        std::memset(&st, 0, sizeof(st));
        st.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
        XF_REQUIRE_ST("XfOrder_AskStats", XfOrder_AskStats(slot.AsC(), &st));
        uint64_t fp = 0;
        XF_REQUIRE_ST("XfOrder_AskFingerprint",
                      XfOrder_AskFingerprint(slot.AsC(), &fp));
        const int32_t* perm = nullptr;
        const int32_t* inv = nullptr;
        XF_REQUIRE_ST("XfOrder_AskPerm", XfOrder_AskPerm(slot.AsC(), &perm, &inv));

        // 族基线：指纹 / nnz(L) / 带宽 —— 与修复前**逐位相同**
        XF_ASSERT_EQ(fp, fams[t].fp);
        XF_ASSERT_EQ(st.nnzFactorEst, fams[t].nnz);
        XF_ASSERT_EQ(st.bandwidth, fams[t].bw);
        XF_ASSERT_EQ(PermChecksum(perm, g.n), fams[t].fp);
        // 预估 ≡ 实际（这些族的预估与分解本就同路径）
        XF_ASSERT_EQ(estN, st.nnzFactorEst);
        XF_ASSERT_EQ(estB, st.bandwidth);
        std::printf("  %-7s 指纹=0x%016llx  nnz(L)=%lld  带宽=%lld  est=%lld\n",
                    fams[t].name, static_cast<unsigned long long>(fp),
                    static_cast<long long>(st.nnzFactorEst),
                    static_cast<long long>(st.bandwidth),
                    static_cast<long long>(estN));
    }

    // ⚠ **非 AMDe 族忽略外部度取值**：带一个**长度合法**的外部度数组时，
    //   预估与实际必须与「不带外部度」时**逐位相同**（外部度只被 AMDe 消费）。
    {
        const std::vector<int32_t> ext = MakeExtDeg(g.n);
        const XfOrderingOpts opts = MakeOpts(ext.data(), static_cast<int32_t>(g.n));
        for (int t = 0; t < 7; ++t) {
            if (fams[t].kind == XF_ORDER_AMDE) {
                continue;   // AMDe **要**消费外部度（见用例 1）
            }
            int64_t estN = -1;
            int64_t estB = -1;
            XF_REQUIRE_ST("XfOrder_EstimateFill(+ext)",
                          XfOrder_EstimateFill(mat, fams[t].kind, &opts, &estN, &estB));
            XF_ASSERT_EQ(estN, fams[t].nnz);
            XF_ASSERT_EQ(estB, fams[t].bw);
            OrdSlot slot;
            XF_REQUIRE_ST("XfOrder_Create(+ext)",
                          XfOrder_Create(arena, mat, fams[t].kind, &opts, slot.As()));
            uint64_t fp = 0;
            XF_REQUIRE_ST("XfOrder_AskFingerprint",
                          XfOrder_AskFingerprint(slot.AsC(), &fp));
            XF_ASSERT_EQ(fp, fams[t].fp);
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
    std::printf("== L2 排序 · ORDER-ESTFILL 预估口径对账 ==\n");
    CaseAmdeSameCaliber();
    CaseExtDegLengthRejected();
    CaseDeterminism();
    CaseOtherFamiliesUnchanged();
    XfTest::Report("LinalgEstFill");
    return XfTest::FailCount();
}
