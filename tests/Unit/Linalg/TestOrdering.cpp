/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestOrdering.cpp
 *  模块:   tests / unit / linalg（L2 排序）
 *  职责:   ORDER-EXTDEG：AMDe **外部度长度语义**的契约兑现对账
 *          （`txt/XF/16_测试与验证方法学.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件验的是「公共头承诺的长度语义有没有被兑现」**，不是排序算法本身
 *      的质量。契约写在 `include/XF/Linalg/Ordering.h` 的 `XfOrderingOpts` 上：
 *      外部度指针非空时，其长度必须等于矩阵阶数。该承诺此前在实现里是**占位**
 *      （`Ordering.cpp` 的 `if (extDeg != nullptr) { (void)0; }`）⇒ 长度从未被
 *      校验 ⇒ 调用方传错长度**不会被发现**：短于阶数时内核按阶数去读调用方的
 *      数组（越界读），长于阶数时多出的尾巴被静默忽略。症状与 D-02 系列
 *      「对称存储静默忽略」同族——**不崩、不报错，只让结果悄悄变错**。
 *
 *      **负路径的数组按「声明长度」精确分配**（不是随手给一个大缓冲）：这样
 *      「没校验 ⇒ 越界读」在 ASan 下是**可观测的堆越界**，而不是悄悄读到了
 *      恰好够用的邻接内存。判据因此有两层：状态码必须对，且（ASan 跑时）
 *      不得出现越界读。
 *
 *      **「长度相符 ⇒ 逐位相同」用可证的关系基线**，不用记下来的魔法数：
 *      外部度**全零**时，初始度 = 度 + 0 = 度 ⇒ AMDe 必须与 AMD **逐元素相同**
 *      （置换数组逐个比，指纹 / nnz(L) / 带宽全比）。这条关系是数学事实，
 *      不依赖任何历史数值 ⇒ 不会因换机器或换编译器而假红。
 *      ⚠ 外部度若**均匀非零**（全体 +3）则**不改变**任何节点的相对次序 ⇒
 *      排序逐位不变 ⇒ 拿它当「外部度被消费」的证据会**假通过**。故消费性
 *      判据用**非均匀**取值。
 *------------------------------------------------------------------------------
 *  依赖:   xf/linalg/ordering、xf/linalg/sparse、xf/core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（ORDER-EXTDEG：外部度长度校验的契约兑现对账）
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

/// 一次排序的**可比对快照**（指纹 + 填充 + 带宽 + 置换本体）。
struct Snap {
    uint64_t fingerprint = 0;
    int64_t  nnzFactorEst = 0;
    int64_t  bandwidth = 0;
    int64_t  bandwidthNat = 0;
    int32_t  identity = 0;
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
    out->bandwidthNat = s.bandwidthNat;
    out->identity = s.identity;
    out->perm.assign(perm, perm + n);
    return XF_OK;
}

/// 逐元素比对两份快照（置换本体 + 指纹 + 填充 + 带宽）。
bool SameSnap(const Snap& a, const Snap& b, int64_t n)
{
    if (a.fingerprint != b.fingerprint) { return false; }
    if (a.nnzFactorEst != b.nnzFactorEst) { return false; }
    if (a.bandwidth != b.bandwidth) { return false; }
    if (a.bandwidthNat != b.bandwidthNat) { return false; }
    if (a.identity != b.identity) { return false; }
    if (static_cast<int64_t>(a.perm.size()) != n) { return false; }
    if (static_cast<int64_t>(b.perm.size()) != n) { return false; }
    for (int64_t i = 0; i < n; ++i) {
        if (a.perm[static_cast<size_t>(i)] != b.perm[static_cast<size_t>(i)]) {
            return false;
        }
    }
    return true;
}

// ── 用例 1：外部度**长度不符** ⇒ XF_BAD_PARAM，且**不写出参** ────────────────
// ⚠ 判据（`Ordering.h` 的字段承诺）：外部度指针非空时，其长度必须 == 矩阵阶数。
//   长度不符 ⇒ XF_BAD_PARAM，**出参保持原值**，且不产出任何排序结果。
void CaseExtDegLengthRejected()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);          // n = 100
    const int32_t n = static_cast<int32_t>(g.n);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    // ⚠ **数组按「声明长度」精确分配** ⇒ 「没校验 ⇒ 越界读」在 ASan 下可观测。
    //   长度 0 与 -1 用**非空**的 1 元栈数组充当指针：空 vector 的 data() 可能是
    //   空指针 ⇒ 会被当成「无外部度」而绕过长度判据（那是另一种情形）。
    const int32_t badLens[5] = { n - 1, n + 1, 1, 0, -1 };
    const char* badWhy[5] = { "短 1", "长 1", "只有 1", "声明 0", "声明 -1" };
    for (int t = 0; t < 5; ++t) {
        const int32_t len = badLens[t];
        std::vector<int32_t> arr(len > 0 ? static_cast<size_t>(len) : 1u, 7);
        int32_t dummy = 0;
        const int32_t* ptr = (len > 0) ? arr.data() : &dummy;

        XfOrderingOpts opts;
        std::memset(&opts, 0, sizeof(opts));
        opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
        opts.externalDeg = ptr;
        opts.externalDegNums = len;

        // ── 出参哨兵：槽位里预置一个**非空**指针 ──────────────────────────
        //   失败时实现**不得**写这个槽位 ⇒ 槽位内容必须原样保留。
        //   ⚠ 槽位里的指针是假的 ⇒ **不得**对该槽位调 Ask*（那会把它当句柄
        //     解引用 ⇒ 越界读）；此处只比对槽位字节本身。
        int32_t sentinel = 0;
        OrdSlot slot;
        slot.p = &sentinel;

        const XfStatus st = XfOrder_Create(arena, mat, XF_ORDER_AMDE, &opts,
                                            slot.As());
        XF_ASSERT_ST(st, XF_BAD_PARAM);
        XF_ASSERT_TRUE(slot.p == &sentinel);   // ⚠ 出参未被改写
        std::printf("  AMDe 外部度长度 %d（%s）⇒ st=%d 出参未改写 = %s\n",
                    static_cast<int>(len), badWhy[t], static_cast<int>(st),
                    (slot.p == &sentinel) ? "是" : "否");
    }

    // ── 判据**不按算法族分支**：`externalDegNums` 的承诺以「指针非空」为条件
    //   （`Ordering.h` 的字段注释），与请求哪个族无关；只有**取值**被 AMDe 消费。
    //   故非 AMDe 族带一个**长度不自洽**的外部度数组，同样必须被拒。
    {
        std::vector<int32_t> arr(3, 1);
        XfOrderingOpts opts;
        std::memset(&opts, 0, sizeof(opts));
        opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
        opts.externalDeg = arr.data();
        opts.externalDegNums = 3;
        OrdSlot slot;
        slot.p = nullptr;
        XF_ASSERT_ST(XfOrder_Create(arena, mat, XF_ORDER_RCM, &opts, slot.As()),
                     XF_BAD_PARAM);
        XF_ASSERT_TRUE(slot.p == nullptr);      // 出参未被改写
    }

    // ── 失败**零副作用** ⇒ 同一个 Arena 随后仍能正常出排序 ────────────────
    //   （若失败路径已分配/已建图并留下脏状态，这里会失败或结果异常）
    {
        OrdSlot slot;
        XF_ASSERT_OK(XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, slot.As()));
        uint64_t fp = 0;
        XF_ASSERT_OK(XfOrder_AskFingerprint(slot.AsC(), &fp));
        XF_ASSERT_NE(fp, 0u);
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 2：外部度**长度相符** ⇒ 与基线**逐位相同** ──────────────────────────
// ⚠ 基线取**可证的关系**而非历史魔法数：外部度全零 ⇒ 初始度 = 度 ⇒ AMDe 必须
//   与 AMD **逐元素相同**（置换本体逐个比）。
void CaseExtDegLengthAccepted()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    const int64_t n = g.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    // 基线：AMD（无外部度）
    OrdSlot amd;
    XF_REQUIRE_ST("XfOrder_Create(AMD)",
                  XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, amd.As()));
    Snap sAmd;
    XF_REQUIRE_ST("TakeSnapshot(AMD)", TakeSnapshot(amd.AsC(), n, &sAmd));

    // ① 全零外部度（长度 == n）⇒ 必须与 AMD 逐位相同
    std::vector<int32_t> zero(static_cast<size_t>(n), 0);
    XfOrderingOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
    opts.externalDeg = zero.data();
    opts.externalDegNums = static_cast<int32_t>(n);

    OrdSlot amde0;
    XF_REQUIRE_ST("XfOrder_Create(AMDe,零外部度)",
                  XfOrder_Create(arena, mat, XF_ORDER_AMDE, &opts, amde0.As()));
    Snap sAmde0;
    XF_REQUIRE_ST("TakeSnapshot(AMDe,零外部度)",
                  TakeSnapshot(amde0.AsC(), n, &sAmde0));
    const bool same0 = SameSnap(sAmd, sAmde0, n);
    XF_ASSERT_TRUE(same0);
    std::printf("  AMDe(全零外部度) ≡ AMD：指纹 0x%016llx  nnz(L)=%lld  带宽=%lld  "
                "（与 AMD 逐元素相同 = %s）\n",
                static_cast<unsigned long long>(sAmde0.fingerprint),
                static_cast<long long>(sAmde0.nnzFactorEst),
                static_cast<long long>(sAmde0.bandwidth),
                same0 ? "是" : "否");

    // ② 非均匀外部度（长度 == n）⇒ **必须与 AMD 不同**（证明外部度真被消费）
    //   ⚠ 均匀取值**不改变**排序（全体 +3 不改变相对次序）⇒ 用它当证据会假通过。
    std::vector<int32_t> ext(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        ext[static_cast<size_t>(i)] = static_cast<int32_t>((i * 7 + 3) % 11);
    }
    opts.externalDeg = ext.data();
    OrdSlot amdeN;
    XF_REQUIRE_ST("XfOrder_Create(AMDe,非均匀外部度)",
                  XfOrder_Create(arena, mat, XF_ORDER_AMDE, &opts, amdeN.As()));
    Snap sAmdeN;
    XF_REQUIRE_ST("TakeSnapshot(AMDe,非均匀外部度)",
                  TakeSnapshot(amdeN.AsC(), n, &sAmdeN));
    XF_ASSERT_NE(sAmdeN.fingerprint, sAmd.fingerprint);
    XF_ASSERT_FALSE(SameSnap(sAmd, sAmdeN, n));
    std::printf("  AMDe(非均匀外部度) 指纹 0x%016llx  nnz(L)=%lld  带宽=%lld  "
                "（≠ AMD = %s）\n",
                static_cast<unsigned long long>(sAmdeN.fingerprint),
                static_cast<long long>(sAmdeN.nnzFactorEst),
                static_cast<long long>(sAmdeN.bandwidth),
                (sAmdeN.fingerprint != sAmd.fingerprint) ? "是" : "否");

    // ③ 长度相符时**逐位可复现**：同一输入 100 次，指纹与置换逐位相同
    for (int r = 0; r < 100; ++r) {
        OrdSlot o;
        XF_REQUIRE_ST("XfOrder_Create(AMDe,100 次)",
                      XfOrder_Create(arena, mat, XF_ORDER_AMDE, &opts, o.As()));
        uint64_t fp = 0;
        XF_ASSERT_OK(XfOrder_AskFingerprint(o.AsC(), &fp));
        XF_ASSERT_EQ(fp, sAmdeN.fingerprint);
        const int32_t* perm = nullptr;
        const int32_t* inv = nullptr;
        XF_ASSERT_OK(XfOrder_AskPerm(o.AsC(), &perm, &inv));
        bool same = true;
        for (int64_t i = 0; i < n; ++i) {
            if (perm[i] != sAmdeN.perm[static_cast<size_t>(i)]) { same = false; }
        }
        XF_ASSERT_TRUE(same);
    }
    std::printf("  AMDe(非均匀外部度) 100 次指纹逐位相同 = 0x%016llx\n",
                static_cast<unsigned long long>(sAmdeN.fingerprint));

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 3：外部度指针为**空** ⇒ 不受长度约束（契约只约束「非空」的情形）────
// ⚠ `Ordering.h` 的承诺以「指针非空」为条件 ⇒ 指针为空时长度字段无对应数组，
//   不构成违约；此时 AMDe 退化为与 AMD 相同。
void CaseExtDegNullPointer()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const Grid g = MakeGrid(10);
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    XfOrderingOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
    opts.externalDeg = nullptr;
    opts.externalDegNums = 12345;        // 无对应数组的计数：不被校验

    OrdSlot amde;
    XF_REQUIRE_ST("XfOrder_Create(AMDe,空外部度)",
                  XfOrder_Create(arena, mat, XF_ORDER_AMDE, &opts, amde.As()));
    uint64_t fpAmde = 0;
    XF_ASSERT_OK(XfOrder_AskFingerprint(amde.AsC(), &fpAmde));

    OrdSlot amd;
    XF_REQUIRE_ST("XfOrder_Create(AMD)",
                  XfOrder_Create(arena, mat, XF_ORDER_AMD, nullptr, amd.As()));
    uint64_t fpAmd = 0;
    XF_ASSERT_OK(XfOrder_AskFingerprint(amd.AsC(), &fpAmd));
    XF_ASSERT_EQ(fpAmde, fpAmd);
    std::printf("  AMDe(空外部度) ≡ AMD：指纹 0x%016llx\n",
                static_cast<unsigned long long>(fpAmde));

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

// ── 用例 4：其余排序族的**指纹 / nnz(L) / 带宽**基线（改动前后逐位相同）────
// ⚠ 黄金基线取自本仓库的**排序基线**（`Ordering.cpp` 盒式头 rev5 记录过 ND 的
//   指纹 0xc83c137b135bb945 / nnz(L) 758）。基线变更**必须显式**（在实现盒式头
//   的变更段里写明），否则本判据会红——这正是「排序基线」应有的纪律。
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
        OrdSlot o;
        XF_REQUIRE_ST("XfOrder_Create",
                      XfOrder_Create(arena, mat, kinds[t], nullptr, o.As()));
        XfOrderStats s;
        std::memset(&s, 0, sizeof(s));
        s.structSize = static_cast<int32_t>(sizeof(XfOrderStats));
        XF_ASSERT_OK(XfOrder_AskStats(o.AsC(), &s));
        uint64_t fp = 0;
        XF_ASSERT_OK(XfOrder_AskFingerprint(o.AsC(), &fp));
        XF_ASSERT_EQ(fp, fps[t]);
        XF_ASSERT_EQ(s.nnzFactorEst, nnzLs[t]);
        XF_ASSERT_EQ(s.bandwidth, bws[t]);
        std::printf("  %-7s 指纹 = 0x%016llx  nnz(L) = %lld  带宽 = %lld"
                    "（自然序 %lld）\n", names[t],
                    static_cast<unsigned long long>(fp),
                    static_cast<long long>(s.nnzFactorEst),
                    static_cast<long long>(s.bandwidth),
                    static_cast<long long>(s.bandwidthNat));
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
    std::printf("== L2 排序 · ORDER-EXTDEG 外部度长度语义对账 ==\n");
    CaseExtDegLengthRejected();
    CaseExtDegLengthAccepted();
    CaseExtDegNullPointer();
    CaseFamilyBaselines();
    XfTest::Report("LinalgOrdering");
    return XfTest::FailCount();
}
