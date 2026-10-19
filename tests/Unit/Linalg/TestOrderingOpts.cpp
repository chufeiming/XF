/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestOrderingOpts.cpp
 *  模块:   tests / unit / linalg（L2 排序选项）
 *  职责:   ORDER-OPTS：`XfOrderingOpts` 两个「读了不用」选项的契约兑现对账
 *          （`coarsenRatio` / `deep`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件验的是「公共头承诺的选项语义有没有被兑现」**，不是排序算法本身
 *      的质量。契约写在 `include/XF/Linalg/Ordering.h` 的 `XfOrderingOpts` 上：
 *
 *      ① `coarsenRatio`：头注承诺「须 ∈ (0,1)」（默认 0.1）。实现此前是
 *         `(void)coarsen;` ⇒ **越界值被静默接受**（0 / 1 / −0.5 / 2 全部照收）。
 *         现在的处置：**越界（含 NaN）与「合法但未实现」的非默认值都 ⇒
 *         XF_BAD_PARAM**，且**零副作用**（出参未写、Arena 未动、图未建）。
 *         ⚠ **零值 = 未设置**（零初始化的版本化结构体的常规写法）⇒ 取默认 0.1。
 *
 *      ② `deep`：头注承诺「1 = 允许更久的排序换更少填充」。实现此前读入即丢弃
 *         ⇒ 旋钮**无任何效果**。现在的处置：**ND/NDS 真实现**（更深的剖分 +
 *         实测 nnz(L) 仲裁 ⇒ 填充**保证不劣**），其余族**显式拒绝** deep=1
 *         （XF_BAD_PARAM，不静默忽略）。
 *
 *      **判据分三层**：① 负路径（拒绝 ⇒ 状态码 + 出参未写 + Arena 零副作用）；
 *      ② 正路径（deep=1 与 deep=0 的**实测对比**：指纹不同、填充更少）；
 *      ③ 回归（其余族的指纹/nnz(L)/带宽**逐位不变**——黄金基线取自本仓库的
 *      排序基线，与 `TestOrdering.cpp` 的同名用例同源）。
 *
 *      **「更少填充」用构造保证而非期望**：deep=1 跑两遍剖分（基础 + 更深），
 *      以 `XfOrder_AskStats.nnzFactorEst` 同口径的精确 nnz(L) 仲裁 ⇒ 永远不劣。
 *      测试因此断言的是**关系**（deep1 ≤ deep0，且在本用例的网格上严格小于），
 *      而不是记下来的魔法数——魔法数只出现在**回归基线**里。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/ordering、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（ORDER-OPTS：两个「读了不用」选项的契约兑现对账）
 *============================================================================*/
#include "XF/Linalg/Ordering.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {

// ── 测试基：k×k 的 5 点 Laplacian，**只存下三角**（XF_MAT_SYMMETRIC 契约）──
struct Grid {
    int64_t               n = 0;
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
};

int32_t Node(int32_t k, int32_t i, int32_t j)
{
    return j * k + i;
}

/// 构造 5 点 Laplacian 的下三角存储（行内列索引升序）。
Grid MakeGrid(int32_t k)
{
    Grid g;
    g.n = static_cast<int64_t>(k) * k;
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            const int32_t me = Node(k, i, j);
            if (i > 0) { g.colIdx.push_back(Node(k, i - 1, j)); }
            if (j > 0) { g.colIdx.push_back(Node(k, i, j - 1)); }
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

/// 构造 3D 7 点 Laplacian 的下三角存储（n = k³）。
/// ⚠ **行内列索引必须升序**（`Sparse.h` 的模式契约：`ValidatePattern` 拒降序）。
///   ⚠ 3D 的邻居**不是**天然升序：`id(i-1,j,l) = id−1` 比 `id(i,j-1,l) = id−k`
///   **更靠前** ⇒ 逐行插入序是降序 ⇒ 必须逐行排一次（2D 里 `id(i-1,j) = id−1`
///   恰好天然升序，故 2D 的构造里那段排序是冗余的——保留它只为两族同形）。
Grid MakeGrid3(int32_t k)
{
    Grid g;
    g.n = static_cast<int64_t>(k) * k * k;
    auto id = [k](int32_t i, int32_t j, int32_t l) {
        return (l * k + j) * k + i;
    };
    g.rowPtr.push_back(0);
    for (int32_t l = 0; l < k; ++l) {
        for (int32_t j = 0; j < k; ++j) {
            for (int32_t i = 0; i < k; ++i) {
                if (i > 0) { g.colIdx.push_back(id(i - 1, j, l)); }
                if (j > 0) { g.colIdx.push_back(id(i, j - 1, l)); }
                if (l > 0) { g.colIdx.push_back(id(i, j, l - 1)); }
                g.colIdx.push_back(id(i, j, l));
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

/// 排序选项（**零初始化** ⇒ `coarsenRatio=0` = 未设置、`deep=0` = 关）。
XfOrderingOpts MakeOpts(double coarsen, int32_t deep)
{
    XfOrderingOpts o;
    std::memset(&o, 0, sizeof(o));
    o.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
    o.coarsenRatio = static_cast<XfScalar>(coarsen);
    o.deep = deep;
    return o;
}

/// 一次排序的**可比对快照**（指纹 + 填充 + 带宽 + 置换本体）。
struct Snap {
    uint64_t fingerprint = 0;
    int64_t  nnzFactorEst = 0;
    int64_t  bandwidth = 0;
    std::vector<int32_t> perm;
};

/// 取排序快照（`order` 必须是**成功**创建出来的句柄）。
XfStatus TakeSnapshot(const XfOrdering* order, int64_t n, Snap* out)
{
    XfOrderStats s;
    std::memset(&s, 0, sizeof(s));
    s.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
    if (XfOrder_AskStats(order, &s) != XF_OK) {
        return XF_BAD_PARAM;
    }
    uint64_t fp = 0;
    if (XfOrder_AskFingerprint(order, &fp) != XF_OK) {
        return XF_BAD_PARAM;
    }
    const int32_t* perm = nullptr;
    const int32_t* inv = nullptr;
    if (XfOrder_AskPerm(order, &perm, &inv) != XF_OK || perm == nullptr) {
        return XF_BAD_PARAM;
    }
    out->fingerprint = fp;
    out->nnzFactorEst = s.nnzFactorEst;
    out->bandwidth = s.bandwidth;
    out->perm.assign(perm, perm + n);
    return XF_OK;
}

/// 排一次序并取快照（成功 ⇒ true；失败 ⇒ false，调用方自行判码）。
bool Order(XfArena* arena, XfMat mat, XfOrderingKind kind,
           const XfOrderingOpts* opts, int64_t n, Snap* out, XfStatus* stOut)
{
    OrdSlot slot;
    const XfStatus st = XfOrder_Create(arena, mat, kind, opts, slot.As());
    if (stOut != nullptr) {
        *stOut = st;
    }
    if (st != XF_OK) {
        return false;
    }
    return TakeSnapshot(slot.AsC(), n, out) == XF_OK;
}

// ── 用例 1：`coarsenRatio` 越界 / 未实现的非默认值 ⇒ XF_BAD_PARAM + 零副作用 ──
// ⚠ 判据分三件：**状态码**、**出参未写**、**Arena 零副作用**（used 与 allocNums
//   都不变 ⇒ 没建图、没排序、没分配）。少任何一件，这个「拒绝」都可能只是
//   「报错前已经干了活」——那对调用方不是零成本的失败。
void CaseCoarsenRatioRejected()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    struct Bad {
        double v;
        const char* why;
    };
    const Bad bad[5] = {
        { 1.0, "上界" },
        { -0.5, "负值" },
        { 2.0, "远超上界" },
        { 0.2, "合法但粗化未实现" },
        { std::numeric_limits<double>::quiet_NaN(), "NaN" }
    };

    for (int i = 0; i < 5; ++i) {
        const XfOrderingOpts opts = MakeOpts(bad[i].v, 0);

        // ── 创建入口：拒绝 + 出参未写 + Arena 零副作用 ──────────────────
        XfArenaStat s0;
        std::memset(&s0, 0, sizeof(s0));
        XF_ASSERT_OK(XfArena_Stat(arena, &s0));
        int32_t sentinel = 0;
        OrdSlot slot;
        slot.p = &sentinel;
        const XfStatus st = XfOrder_Create(arena, mat, XF_ORDER_ND, &opts,
                                            slot.As());
        XfArenaStat s1;
        std::memset(&s1, 0, sizeof(s1));
        XF_ASSERT_OK(XfArena_Stat(arena, &s1));
        XF_ASSERT_ST(st, XF_BAD_PARAM);
        XF_ASSERT_TRUE(slot.p == &sentinel);   // ⚠ 出参未被改写
        XF_ASSERT_EQ(s1.used, s0.used);        // ⚠ Arena 未动
        XF_ASSERT_EQ(s1.allocNums, s0.allocNums);

        // ── 预估入口：**同一份判据**（公共头承诺 opts 与 Create 同口径）────
        int64_t estN = -777;
        int64_t estB = -777;
        const XfStatus est = XfOrder_EstimateFill(mat, XF_ORDER_ND, &opts, &estN,
                                                   &estB);
        XF_ASSERT_ST(est, XF_BAD_PARAM);
        XF_ASSERT_EQ(estN, -777);              // ⚠ 出参保持哨兵
        XF_ASSERT_EQ(estB, -777);

        std::printf("  coarsenRatio %.3f（%s）⇒ st=%d 出参未改写 = %s\n",
                    bad[i].v, bad[i].why, static_cast<int>(st),
                    (slot.p == &sentinel) ? "是" : "否");
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 2：`coarsenRatio` 的**可接受取值**（0 = 未设置 / 0.1 = 默认）──────────
// ⚠ 零初始化的 opts（`memset` 后只填 `structSize`）是调用方的常规写法 ⇒ 0 必须
//   被接受（当作「未设置 ⇒ 默认」）⇒ 否则一次无害的零初始化就会把排序打死。
void CaseCoarsenRatioAccepted()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    Snap base;
    {
        OrdSlot slot;
        XF_REQUIRE_ST("XfOrder_Create(默认)",
                      XfOrder_Create(arena, mat, XF_ORDER_ND, nullptr, slot.As()));
        XF_REQUIRE_ST("TakeSnapshot", TakeSnapshot(slot.AsC(), g.n, &base));
    }

    const double ok[2] = { 0.0, 0.1 };
    for (int i = 0; i < 2; ++i) {
        const XfOrderingOpts opts = MakeOpts(ok[i], 0);
        Snap s;
        XfStatus st = XF_OK;
        if (!Order(arena, mat, XF_ORDER_ND, &opts, g.n, &s, &st)) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        // 未设置 / 默认 ⇒ 与「不传 opts」**逐位相同**（该选项不改变任何结果）
        XF_ASSERT_EQ(s.fingerprint, base.fingerprint);
        XF_ASSERT_EQ(s.nnzFactorEst, base.nnzFactorEst);
        XF_ASSERT_EQ(s.bandwidth, base.bandwidth);
        std::printf("  coarsenRatio %.1f ⇒ XF_OK，指纹 0x%016llx nnz(L)=%lld\n",
                    ok[i], static_cast<unsigned long long>(s.fingerprint),
                    static_cast<long long>(s.nnzFactorEst));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 3：`deep=1` 在 ND/NDS 上**真的生效**（设了 vs 没设，结果不同）────────
// ⚠ 判据是**实测对比**，不是记下来的数：同一矩阵、同一族，只改 `deep` ⇒
//   ① 指纹**必须不同**（否则 deep 是空气）；② nnz(L) **必须更小**（这就是
//   「更久的排序换更少填充」的可观测形态）；③ 预估与实际**同口径**（相等）。
void CaseDeepTakesEffect()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    const XfOrderingOpts d0 = MakeOpts(0.1, 0);
    const XfOrderingOpts d1 = MakeOpts(0.1, 1);
    const XfOrderingKind kinds[2] = { XF_ORDER_ND, XF_ORDER_NDS };
    const char* names[2] = { "ND", "NDS" };

    for (int t = 0; t < 2; ++t) {
        Snap s0;
        Snap s1;
        XfStatus st = XF_OK;
        if (!Order(arena, mat, kinds[t], &d0, g.n, &s0, &st)) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        if (!Order(arena, mat, kinds[t], &d1, g.n, &s1, &st)) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        // ① 设了 vs 没设 ⇒ 结果**不同**（指纹不同）
        XF_ASSERT_NE(s1.fingerprint, s0.fingerprint);
        XF_ASSERT_TRUE(s1.perm != s0.perm);
        // ② 更少填充（实测关系；不劣由用例 4 的「不劣」判据兜底）
        XF_ASSERT_LT(s1.nnzFactorEst, s0.nnzFactorEst);
        // ③ 预估与实际**同口径**（`deep` 在预估入口也走同一条路径）
        int64_t estN = 0;
        int64_t estB = 0;
        XF_ASSERT_OK(XfOrder_EstimateFill(mat, kinds[t], &d1, &estN, &estB));
        XF_ASSERT_EQ(estN, s1.nnzFactorEst);
        std::printf("  %s  deep=0: nnz(L)=%lld 带宽=%lld 指纹=0x%016llx\n", names[t],
                    static_cast<long long>(s0.nnzFactorEst),
                    static_cast<long long>(s0.bandwidth),
                    static_cast<unsigned long long>(s0.fingerprint));
        std::printf("  %s  deep=1: nnz(L)=%lld 带宽=%lld 指纹=0x%016llx（est=%lld）\n",
                    names[t], static_cast<long long>(s1.nnzFactorEst),
                    static_cast<long long>(s1.bandwidth),
                    static_cast<unsigned long long>(s1.fingerprint),
                    static_cast<long long>(estN));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 4：`deep=1` 的填充**保证不劣**于 `deep=0`（构造保证，不是期望）────────
// ⚠ deep=1 跑两遍剖分并以精确 nnz(L) 仲裁 ⇒ 恒有 nnz(deep1) ≤ nnz(deep0)。
//   这条是「更少填充」这句承诺的**可证形式**：即便某张图上更深的剖分更差，
//   结果也退回基础剖分 ⇒ 调用方不会因为设了 deep 而**变差**。
void CaseDeepNeverWorse()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(256u << 20, &arena));
    const Grid g2 = MakeGrid(10);
    const Grid g3 = MakeGrid3(6);
    XfMat m2 = XF_HANDLE_NULL;
    XfMat m3 = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern(2D)", BuildMat(g2, arena, &m2));
    XF_REQUIRE_HANDLE(m2);
    XF_REQUIRE_ST("XfMat_CreatePattern(3D)", BuildMat(g3, arena, &m3));
    XF_REQUIRE_HANDLE(m3);

    const XfOrderingOpts d0 = MakeOpts(0.1, 0);
    const XfOrderingOpts d1 = MakeOpts(0.1, 1);
    const struct {
        XfMat       mat;
        int64_t     n;
        const char* tag;
    } subs[2] = { { m2, g2.n, "grid2 10x10  n=100" },
                   { m3, g3.n, "grid3 6x6x6 n=216" } };

    for (int i = 0; i < 2; ++i) {
        Snap s0;
        Snap s1;
        XfStatus st = XF_OK;
        if (!Order(arena, subs[i].mat, XF_ORDER_ND, &d0, subs[i].n, &s0, &st)) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        if (!Order(arena, subs[i].mat, XF_ORDER_ND, &d1, subs[i].n, &s1, &st)) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        XF_ASSERT_LE(s1.nnzFactorEst, s0.nnzFactorEst);
        std::printf("  %s  deep=0 nnz(L)=%lld ⇒ deep=1 nnz(L)=%lld（%+.1f%%）\n",
                    subs[i].tag, static_cast<long long>(s0.nnzFactorEst),
                    static_cast<long long>(s1.nnzFactorEst),
                    (s0.nnzFactorEst > 0)
                        ? (100.0 * static_cast<double>(s1.nnzFactorEst - s0.nnzFactorEst) /
                           static_cast<double>(s0.nnzFactorEst))
                        : 0.0);
    }

    XfMat_Destroy(m2);
    XfMat_Destroy(m3);
    XfArena_Destroy(arena);
}

// ── 用例 5：未实现 `deep` 的族 ⇒ **显式拒绝**（不静默忽略）────────────────────
// ⚠ XF 的 AMD/AMDe/COLAMD 是显式最小度（无质量消除/吸收、无前瞻），RCM 的目标
//   量是带宽、NATURAL 按定义不排序 ⇒ 这些族**没有**「更久换更少填充」的实现
//   路径 ⇒ 传 deep=1 ⇒ XF_BAD_PARAM（**显式**，而不是读了不用）。
void CaseDeepRejectedForOtherKinds()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    const XfOrderingOpts d1 = MakeOpts(0.1, 1);
    const XfOrderingKind kinds[5] = {
        XF_ORDER_NATURAL, XF_ORDER_RCM, XF_ORDER_AMD, XF_ORDER_AMDE, XF_ORDER_COLAMD
    };
    const char* names[5] = { "NATURAL", "RCM", "AMD", "AMDE", "COLAMD" };

    for (int t = 0; t < 5; ++t) {
        XfArenaStat s0;
        std::memset(&s0, 0, sizeof(s0));
        XF_ASSERT_OK(XfArena_Stat(arena, &s0));
        int32_t sentinel = 0;
        OrdSlot slot;
        slot.p = &sentinel;
        const XfStatus st = XfOrder_Create(arena, mat, kinds[t], &d1, slot.As());
        XfArenaStat s1;
        std::memset(&s1, 0, sizeof(s1));
        XF_ASSERT_OK(XfArena_Stat(arena, &s1));
        XF_ASSERT_ST(st, XF_BAD_PARAM);
        XF_ASSERT_TRUE(slot.p == &sentinel);
        XF_ASSERT_EQ(s1.used, s0.used);
        XF_ASSERT_EQ(s1.allocNums, s0.allocNums);
        std::printf("  %-7s deep=1 ⇒ st=%d（显式拒绝，非静默忽略）\n", names[t],
                    static_cast<int>(st));
    }

    // ── `deep` 的**取值域**：0/1 之外未定义 ⇒ 拒（不留「读了不用」）────────
    const int32_t badDeep[3] = { 2, -1, 7 };
    for (int i = 0; i < 3; ++i) {
        const XfOrderingOpts opts = MakeOpts(0.1, badDeep[i]);
        int32_t sentinel = 0;
        OrdSlot slot;
        slot.p = &sentinel;
        const XfStatus st = XfOrder_Create(arena, mat, XF_ORDER_ND, &opts,
                                            slot.As());
        XF_ASSERT_ST(st, XF_BAD_PARAM);
        XF_ASSERT_TRUE(slot.p == &sentinel);
        std::printf("  ND     deep=%d ⇒ st=%d（未定义取值被拒）\n", badDeep[i],
                    static_cast<int>(st));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 6：`deep=1` 的**确定性**（同一输入两次逐位相同）──────────────────────
void CaseDeepDeterministic()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    const XfOrderingOpts d1 = MakeOpts(0.1, 1);
    Snap a;
    Snap b;
    XfStatus st = XF_OK;
    if (!Order(arena, mat, XF_ORDER_ND, &d1, g.n, &a, &st)) {
        XF_ASSERT_ST(st, XF_OK);
        XfMat_Destroy(mat);
        XfArena_Destroy(arena);
        return;
    }
    if (!Order(arena, mat, XF_ORDER_ND, &d1, g.n, &b, &st)) {
        XF_ASSERT_ST(st, XF_OK);
        XfMat_Destroy(mat);
        XfArena_Destroy(arena);
        return;
    }
    XF_ASSERT_EQ(a.fingerprint, b.fingerprint);
    XF_ASSERT_EQ(a.nnzFactorEst, b.nnzFactorEst);
    XF_ASSERT_EQ(a.bandwidth, b.bandwidth);
    XF_ASSERT_TRUE(a.perm == b.perm);
    std::printf("  ND deep=1 两次 ⇒ 指纹 0x%016llx 逐位相同\n",
                static_cast<unsigned long long>(a.fingerprint));

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 7：其余排序族的**黄金基线**（本项改动前后逐位不变）─────────────────
// ⚠ 基线取自本仓库的**排序基线**（与 `TestOrdering.cpp` 同源）⇒ 本项对
//   `Ordering.cpp` 的任何改动若动了基线，本用例会红——这正是「排序基线变更必须
//   显式」这条纪律的可执行形态。
void CaseFamilyBaselines()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    const XfOrderingKind kinds[7] = {
        XF_ORDER_NATURAL, XF_ORDER_RCM, XF_ORDER_ND, XF_ORDER_NDS,
        XF_ORDER_AMD, XF_ORDER_AMDE, XF_ORDER_COLAMD
    };
    const char* names[7] = { "NATURAL", "RCM", "ND", "NDS", "AMD", "AMDE", "COLAMD" };
    const uint64_t fps[7] = {
        0x3cea9f2d76102aa5ull, 0x679cf44095278525ull, 0xc83c137b135bb945ull,
        0xc83c137b135bb945ull, 0xa634fdcc9c092a55ull, 0xa634fdcc9c092a55ull,
        0x30f03c8cbdf10045ull
    };
    const int64_t nnzLs[7] = { 1009, 805, 758, 758, 656, 656, 656 };
    const int64_t bws[7]  = { 10, 10, 95, 95, 82, 82, 97 };

    for (int t = 0; t < 7; ++t) {
        Snap s;
        XfStatus st = XF_OK;
        if (!Order(arena, mat, kinds[t], nullptr, g.n, &s, &st)) {
            XF_ASSERT_ST(st, XF_OK);
            continue;
        }
        XF_ASSERT_EQ(s.fingerprint, fps[t]);
        XF_ASSERT_EQ(s.nnzFactorEst, nnzLs[t]);
        XF_ASSERT_EQ(s.bandwidth, bws[t]);
        std::printf("  %-7s 指纹 = 0x%016llx  nnz(L) = %lld  带宽 = %lld\n", names[t],
                    static_cast<unsigned long long>(s.fingerprint),
                    static_cast<long long>(s.nnzFactorEst),
                    static_cast<long long>(s.bandwidth));
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace


int main()
{
    // ⚠ 行缓冲：段错误时全缓冲会丢失全部输出，表现为「空输出 + 退出码 0」的假象
    //   （docs/DEFECTS/D-01 §D-01-C）。
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== L2 排序选项 · ORDER-OPTS 契约兑现对账 ==\n");
    CaseCoarsenRatioRejected();
    CaseCoarsenRatioAccepted();
    CaseDeepTakesEffect();
    CaseDeepNeverWorse();
    CaseDeepRejectedForOtherKinds();
    CaseDeepDeterministic();
    CaseFamilyBaselines();
    XfTest::Report("LinalgOrdOpts");
    return XfTest::FailCount();
}
