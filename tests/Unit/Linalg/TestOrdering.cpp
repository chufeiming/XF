/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestOrdering.cpp
 *  模块:   tests / unit / linalg（L2 排序）
 *  职责:   ① ORDER-EXTDEG：AMDe **外部度长度语义**的契约兑现对账
 *          ② ORDER-SYMGRAPH：三种**存储形态**下的排序合法性与置换双射对账
 *          ③ ND-ISOLATED-DEGEN：含孤立点 / 孤立边的图上 ND **不得整块退化**
 *            为 RCM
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
 *      2026-10-20  rev2  **只新增**用例 5 / 6（ORDER-SYMGRAPH：三种存储形态下的
 *                        排序合法性与置换双射）。**既有 4 个用例的断言与输出
 *                        一字未改**。新增判据：
 *                        ① 三形态 × 六族**全部** `XF_OK`，且置换是 `[0,n)` 的
 *                           **排列**（独立 oracle：自备 seen 表判越界/重复/缺失，
 *                           另核 `invPerm[perm[k]] == k`）；
 *                        ② **跨形态恒等**：只依赖图的族（RCM/ND/NDS/AMD/AMDe）
 *                           在三种存储形态下必须给出**同一个置换**（该事实由
 *                           `BuildSymGraph` 的**契约**给出：行 i 的邻接 =
 *                           {c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储} ⇒ 与「存哪
 *                           一半」无关）⇒ 对「图是否被重复边污染」可观测。
 *      2026-10-21  rev3  **只新增**用例 7（ND-ISOLATED-DEGEN：含孤立点的图上 ND
 *                        **不得整块退化为 RCM**）。**既有用例 1–6 的断言与输出
 *                        一字未改**。新增判据（**只加严**）：
 *                        ① NATURAL / RCM / ND 在「含孤立点」「含孤立边」的图上
 *                           全部 `XF_OK`，且置换是 `[0,n)` 的**排列**（独立 oracle）；
 *                        ② **ND 的置换与 RCM 的置换不得逐元素相同**（退化信号）
 *                           ——**修前此断言为红**（ND ≡ RCM 指纹逐位相同）；
 *                        ③ ND 的 nnz(L) **小于**自然序、且**不大于** RCM
 *                           （D-02 §6.5「真实二分 + 不劣于 RCM」的填充侧在含
 *                           孤立点的图上仍成立）；
 *                        ④ 确定性：同一输入重复排序 3 次，指纹逐位相同。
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

// ── 测试基（扩展）：同一个 5 点 Laplacian 的**三种存储形态** ────────────────
// ⚠ **三种形态的「对称图」按构造相同**：行 i 的邻接 =
//   {c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储} ⇒ 与「存哪一半」无关。
//   ⇒ 只依赖图的族（RCM / ND / NDS / AMD / AMDe）在三种形态下**必须给出
//     同一个置换**（用例 6 的判据）。
// ⚠ **全存储形态是缺陷的触发条件**：存储里同时含 (i,j) 与 (j,i) ⇒ 对称补全
//   后每行都有重复邻居 ⇒ 修复前的压缩趟（改了偏移却**不搬数据**）会把图污染
//   ⇒ RCM / ND / NDS 在该形态下直接返 `XF_LINALG_ORDER_REJECT`。
enum StorageForm {
    kFormLower = 0,   ///< 只存下三角（XF_MAT_SYMMETRIC 的存储契约）
    kFormFull  = 1,   ///< 全存储（XF_MAT_GENERAL；存储里同时含 (i,j) 与 (j,i)）
    kFormUpper = 2    ///< 只存上三角（XF_MAT_GENERAL，非对称存储）
};

const char* FormName(int form)
{
    switch (form) {
    case kFormLower: return "下三角";
    case kFormFull:  return "全存储";
    default:         return "上三角";
    }
}

/// 构造 5 点 Laplacian 的**指定存储形态**（行内列索引升序）。
Grid MakeGridForm(int32_t k, int form)
{
    Grid g;
    g.n = static_cast<int64_t>(k) * k;
    g.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            if (form != kFormUpper) {              // 下三角项：列号 < 行号
                if (i > 0) { g.colIdx.push_back(Node(k, i - 1, j)); }
                if (j > 0) { g.colIdx.push_back(Node(k, i, j - 1)); }
            }
            g.colIdx.push_back(Node(k, i, j));     // 对角元
            if (form != kFormLower) {              // 上三角项：列号 > 行号
                if (i + 1 < k) { g.colIdx.push_back(Node(k, i + 1, j)); }
                if (j + 1 < k) { g.colIdx.push_back(Node(k, i, j + 1)); }
            }
            g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
        }
    }
    // 行内列索引**升序**（`Sparse.h` 的模式契约：降序会被拒）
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

/// 建矩阵句柄（按形态选对称性）。**不吞返回码**——调用方须经 `XF_REQUIRE_ST` 判码。
XfStatus BuildMatForm(const Grid& g, int form, XfArena* arena, XfMat* mat)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = (form == kFormLower) ? XF_MAT_SYMMETRIC : XF_MAT_GENERAL;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = g.n;
    desc.rowPtrNums = g.n + 1;
    desc.colIdxNums = static_cast<int64_t>(g.colIdx.size());
    desc.rowPtr = g.rowPtr.data();
    desc.colIdx = g.colIdx.data();
    desc.domainNums = 4;
    return XfMat_CreatePattern(arena, &desc, mat);
}

/// **独立 oracle**：置换是否为 `[0,n)` 的**排列**。
/// ⚠ 判据用**自己的一份** seen 表（不复用被测实现的任何数据结构）逐项判：
///   越界 / 重复 / 缺失；再独立核对 `invPerm[perm[k]] == k`。
struct Bijection {
    int32_t bad = 0;       ///< 越界项数
    int32_t dup = 0;       ///< 重复项数
    int32_t missing = 0;   ///< 缺失的节点数
    int32_t invBad = 0;    ///< `invPerm[perm[k]] != k` 的处数
    bool IsPermutation() const
    {
        return bad == 0 && dup == 0 && missing == 0 && invBad == 0;
    }
};

Bijection CheckBijection(int64_t n, const int32_t* perm, const int32_t* inv)
{
    Bijection b;
    std::vector<int8_t> seen(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        const int32_t x = perm[i];
        if (x < 0 || x >= n) { ++b.bad; continue; }
        if (seen[static_cast<size_t>(x)] != 0) { ++b.dup; }
        seen[static_cast<size_t>(x)] = 1;
    }
    for (int64_t i = 0; i < n; ++i) {
        if (seen[static_cast<size_t>(i)] == 0) { ++b.missing; }
    }
    for (int64_t i = 0; i < n; ++i) {
        const int32_t x = perm[i];
        if (x < 0 || x >= n) { ++b.invBad; continue; }
        if (inv[x] != static_cast<int32_t>(i)) { ++b.invBad; }
    }
    return b;
}

/// 取一个排序的置换（失败 ⇒ 返回**空**向量）。
std::vector<int32_t> PermOf(XfArena* arena, XfMat mat, XfOrderingKind kind, int64_t n,
                             const int32_t* extDeg, int32_t extNums)
{
    XfOrderingOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
    if (extDeg != nullptr) {
        opts.externalDeg = extDeg;
        opts.externalDegNums = extNums;
    }
    OrdSlot slot;
    if (XfOrder_Create(arena, mat, kind, &opts, slot.As()) != XF_OK) {
        return std::vector<int32_t>();
    }
    const int32_t* perm = nullptr;
    const int32_t* inv = nullptr;
    if (XfOrder_AskPerm(slot.AsC(), &perm, &inv) != XF_OK || perm == nullptr) {
        return std::vector<int32_t>();
    }
    return std::vector<int32_t>(perm, perm + n);
}

// ── 用例 5：三种存储形态 × 六个族**全部合法**，且置换是 `[0,n)` 的排列 ────
// ⚠ 判据（`Ordering.h` 的不变量）：`perm` 是双射、`invPerm[perm[k]] == k`。
//   本用例把**存储形态**从「XF 契约内的下三角」扩到「全存储 / 上三角」：
//   全存储是**缺陷的触发条件**（存储里同时含 (i,j) 与 (j,i)）⇒ 修复前
//   RCM / ND / NDS 在该形态下直接返 `XF_LINALG_ORDER_REJECT`（ND/NDS 的拒绝点
//   另在「置换没写满」，RCM 的拒绝点是双射校验 ⇒ 状态码相同、归因不同）。
void CaseStorageFormsAllFamilies()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const int32_t k = 12;                       // n = 144
    const int64_t n = static_cast<int64_t>(k) * k;
    const XfOrderingKind kinds[6] = {
        XF_ORDER_AMD, XF_ORDER_AMDE, XF_ORDER_COLAMD,
        XF_ORDER_RCM, XF_ORDER_ND, XF_ORDER_NDS
    };
    const char* names[6] = { "AMD", "AMDe", "COLAMD", "RCM", "ND", "NDS" };
    const int forms[3] = { kFormLower, kFormFull, kFormUpper };

    // AMDe 的外部度：**非均匀**（均匀取值不改变排序 ⇒ 拿它当证据会假通过）
    std::vector<int32_t> ext(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        ext[static_cast<size_t>(i)] = static_cast<int32_t>((i * 7 + 3) % 11);
    }

    for (int f = 0; f < 3; ++f) {
        const Grid g = MakeGridForm(k, forms[f]);
        XfMat mat = XF_HANDLE_NULL;
        XF_REQUIRE_ST("XfMat_CreatePattern", BuildMatForm(g, forms[f], arena, &mat));
        XF_REQUIRE_HANDLE(mat);
        for (int t = 0; t < 6; ++t) {
            XfOrderingOpts opts;
            std::memset(&opts, 0, sizeof(opts));
            opts.structSize = static_cast<int32_t>(sizeof(XfOrderingOpts));
            if (kinds[t] == XF_ORDER_AMDE) {
                opts.externalDeg = ext.data();
                opts.externalDegNums = static_cast<int32_t>(n);
            }
            OrdSlot slot;
            const XfStatus st = XfOrder_Create(arena, mat, kinds[t], &opts, slot.As());
            XF_ASSERT_ST(st, XF_OK);
            if (st != XF_OK) {
                std::printf("  %-6s %-6s st=%d（≠XF_OK）\n", FormName(forms[f]),
                            names[t], static_cast<int>(st));
                continue;
            }
            const int32_t* perm = nullptr;
            const int32_t* inv = nullptr;
            XF_ASSERT_OK(XfOrder_AskPerm(slot.AsC(), &perm, &inv));
            XF_ASSERT_TRUE(perm != nullptr && inv != nullptr);
            if (perm == nullptr || inv == nullptr) { continue; }
            const Bijection b = CheckBijection(n, perm, inv);
            XF_ASSERT_TRUE(b.IsPermutation());
            std::printf("  %-6s %-6s st=0 XF_OK | 越界=%d 重复=%d 缺失=%d "
                        "invPerm[perm[k]]!=k=%d\n",
                        FormName(forms[f]), names[t],
                        static_cast<int>(b.bad), static_cast<int>(b.dup),
                        static_cast<int>(b.missing), static_cast<int>(b.invBad));
        }
        XfMat_Destroy(mat);
    }
    XfArena_Destroy(arena);
}

// ── 用例 6：**跨形态恒等**（只依赖图的族）——「图未被重复边污染」的强判据 ──
// ⚠ 推论（由 `BuildSymGraph` 的**契约**给出，与实现无关）：行 i 的邻接 =
//   {c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储} ⇒ 与「存哪一半」无关 ⇒ 三种存储形态
//   的**对称图相同** ⇒ 只依赖图的族（RCM / ND / NDS / AMD / AMDe）必须给出
//   **同一个置换**。
//   ⇒ 修复前「全存储」的图被重复边污染 ⇒ 该形态的置换与另两种**不同**
//     （RCM / ND / NDS 更糟：直接被拒）⇒ 本判据对「图是否被污染」**可观测**。
// ⚠ **COLAMD 不参与本判据**：CAM 的消元树取自**矩阵自身模式**
//   （`XfCsr_SymbolicAnalyze` 吃 `rowPtr/colIdx`）⇒ 按构造随存储形态变化。
void CaseGraphEquivalentAcrossForms()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));
    const int32_t k = 12;                       // n = 144
    const int64_t n = static_cast<int64_t>(k) * static_cast<int64_t>(k);
    const XfOrderingKind kinds[5] = {
        XF_ORDER_AMD, XF_ORDER_AMDE, XF_ORDER_RCM, XF_ORDER_ND, XF_ORDER_NDS
    };
    const char* names[5] = { "AMD", "AMDe", "RCM", "ND", "NDS" };
    const int forms[3] = { kFormLower, kFormFull, kFormUpper };

    // AMDe 的外部度：**非均匀**（均匀取值不改变排序 ⇒ 拿它当证据会假通过）
    std::vector<int32_t> ext(static_cast<size_t>(n), 0);
    for (int64_t i = 0; i < n; ++i) {
        ext[static_cast<size_t>(i)] = static_cast<int32_t>((i * 7 + 3) % 11);
    }

    // 三个矩阵句柄（每形态一个，**同存于一个 Arena**）
    XfMat mats[3] = { XF_HANDLE_NULL, XF_HANDLE_NULL, XF_HANDLE_NULL };
    for (int f = 0; f < 3; ++f) {
        const Grid g = MakeGridForm(k, forms[f]);
        XF_REQUIRE_ST("XfMat_CreatePattern",
                      BuildMatForm(g, forms[f], arena, &mats[f]));
        XF_REQUIRE_HANDLE(mats[f]);
    }

    for (int t = 0; t < 5; ++t) {
        const int32_t* deg = (kinds[t] == XF_ORDER_AMDE) ? ext.data() : nullptr;
        const int32_t degN = (kinds[t] == XF_ORDER_AMDE) ? static_cast<int32_t>(n) : 0;
        std::vector<int32_t> perms[3];
        for (int f = 0; f < 3; ++f) {
            perms[f] = PermOf(arena, mats[f], kinds[t], n, deg, degN);
        }
        // ⚠ 任一形态失败 ⇒ 恒等判据无从谈起 ⇒ 先断言三者都**建出来了**
        for (int f = 0; f < 3; ++f) {
            XF_ASSERT_TRUE(perms[f].size() == static_cast<size_t>(n));
        }
        const bool eq01 = !perms[0].empty() && !perms[1].empty() && perms[0] == perms[1];
        const bool eq02 = !perms[0].empty() && !perms[2].empty() && perms[0] == perms[2];
        const bool eq12 = !perms[1].empty() && !perms[2].empty() && perms[1] == perms[2];
        XF_ASSERT_TRUE(eq01);
        XF_ASSERT_TRUE(eq02);
        XF_ASSERT_TRUE(eq12);
        std::printf("  %-6s 下三角≡全存储: %s  下三角≡上三角: %s  全存储≡上三角: %s\n",
                    names[t], eq01 ? "是" : "否", eq02 ? "是" : "否",
                    eq12 ? "是" : "否");
    }

    for (int f = 0; f < 3; ++f) {
        XfMat_Destroy(mats[f]);
    }
    XfArena_Destroy(arena);
}

// ── 用例 7：**含孤立点的图上 ND 不得整块退化为 RCM**（ND-ISOLATED-DEGEN）─────
// ⚠ 缺陷（D-10 裁定 121 立的 `ND-ISOLATED-DEGEN`）：`FindSeparator` 的 BFS
//   **起点取「度最小者」** ⇒ 在含孤立点（对称图内度 0）的图上**必然命中孤立点**
//   ⇒ BFS 只覆盖它自己 ⇒ 层集合只有一层 ⇒ 没有「两侧非空」的层 ⇒ 分隔集为空
//   ⇒ `NdRec` 走「**整块退回 RCM**」的兜底 ⇒ **ND 的置换与 RCM 逐位相同**
//   （嵌套剖分整块退化）。
// ⚠ 修法方向（负责人裁定）：**孤立点应在当前层被单独剥离**（作叶子并入结果），
//   **不得让整块退回 RCM**。
// ⚠ 判据（**只加严**：既有 6 个用例的断言一条未改、只**新增**本用例）：
//   ① ND / RCM / NATURAL 都必须成功，且置换是 `[0,n)` 的**排列**（独立 oracle）；
//   ② **ND 的置换与 RCM 的置换不得逐元素相同**（退化信号）——**修前此断言为红**；
//   ③ ND 的 nnz(L) **小于**自然序的 nnz(L)，且**不大于** RCM 的 nnz(L)
//      （D-02 §6.5「真实二分 + 不劣于 RCM」的填充侧在含孤立点的图上仍成立）；
//   ④ 确定性：同一输入重复排序 3 次，指纹逐位相同。

/// 构造「k×k 的 5 点 Laplacian + `extra` 个**孤立点**」的下三角存储。
/// ⚠ 孤立点 = **只有对角元**、没有任何邻居的行（对称图内度 0）⇒ ND 的分隔集
///   搜索必然命中它 ⇒ 修前整块退回 RCM。
Grid MakeGridPlusIsolated(int32_t k, int32_t extra)
{
    Grid g = MakeGrid(k);
    for (int32_t e = 0; e < extra; ++e) {
        const int32_t me = static_cast<int32_t>(g.n) + e;
        g.colIdx.push_back(me);       // 只存对角元 ⇒ 该点无邻居（孤立点）
        g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
    }
    g.n += extra;
    return g;
}

/// 构造「k×k 的 5 点 Laplacian + 1 条**孤立边**」的下三角存储。
/// ⚠ 孤立边的两个端点**互为唯一邻居** ⇒ 全图最小度 = 1 ⇒ ND 的 BFS 起点落在
///   它身上 ⇒ BFS 只覆盖 2 个顶点 ⇒ 层数 = 2 ⇒ 没有「两侧非空」的层 ⇒
///   分隔集为空 ⇒ 修前整块退回 RCM（**与孤立点同一类退化的第二个触发面**）。
Grid MakeGridPlusIsolatedEdge(int32_t k)
{
    Grid g = MakeGrid(k);
    const int32_t v0 = static_cast<int32_t>(g.n);
    g.colIdx.push_back(v0);           // 行 v0：只有对角元
    g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
    g.colIdx.push_back(v0);           // 行 v0+1：{v0, v0+1}（行内列索引升序）
    g.colIdx.push_back(v0 + 1);
    g.rowPtr.push_back(static_cast<int64_t>(g.colIdx.size()));
    g.n += 2;
    return g;
}

/// 「含不可分点」的图上跑 ND 的**抗退化**判据（前置条件不成立即中止本用例）。
void CheckNoDegenerateOn(XfArena* arena, const Grid& g, const char* label)
{
    const int64_t n = g.n;
    XfMat mat = XF_HANDLE_NULL;
    XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(g, arena, &mat));
    XF_REQUIRE_HANDLE(mat);

    OrdSlot nat;
    XF_REQUIRE_ST("XfOrder_Create(NATURAL)",
                  XfOrder_Create(arena, mat, XF_ORDER_NATURAL, nullptr, nat.As()));
    Snap sNat;
    XF_REQUIRE_ST("TakeSnapshot(NATURAL)", TakeSnapshot(nat.AsC(), n, &sNat));

    OrdSlot rcm;
    XF_REQUIRE_ST("XfOrder_Create(RCM)",
                  XfOrder_Create(arena, mat, XF_ORDER_RCM, nullptr, rcm.As()));
    Snap sRcm;
    XF_REQUIRE_ST("TakeSnapshot(RCM)", TakeSnapshot(rcm.AsC(), n, &sRcm));

    OrdSlot nd;
    XF_REQUIRE_ST("XfOrder_Create(ND)",
                  XfOrder_Create(arena, mat, XF_ORDER_ND, nullptr, nd.As()));
    Snap sNd;
    XF_REQUIRE_ST("TakeSnapshot(ND)", TakeSnapshot(nd.AsC(), n, &sNd));

    // ── ① 置换是 `[0,n)` 的**排列**（独立 oracle：不复用被测实现的数据结构）──
    const OrdSlot* slots[3] = { &nat, &rcm, &nd };
    for (int t = 0; t < 3; ++t) {
        const int32_t* perm = nullptr;
        const int32_t* inv = nullptr;
        XF_ASSERT_OK(XfOrder_AskPerm(slots[t]->AsC(), &perm, &inv));
        XF_ASSERT_TRUE(perm != nullptr && inv != nullptr);
        if (perm == nullptr || inv == nullptr) { continue; }
        const Bijection b = CheckBijection(n, perm, inv);
        XF_ASSERT_TRUE(b.IsPermutation());
    }

    // ── ② **ND 不得与 RCM 逐元素相同**（退化信号；修前此处为红）────────────
    int32_t diff = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (sNd.perm[static_cast<size_t>(i)] != sRcm.perm[static_cast<size_t>(i)]) {
            ++diff;
        }
    }
    XF_ASSERT_TRUE(diff > 0);
    XF_ASSERT_NE(sNd.fingerprint, sRcm.fingerprint);

    // ── ③ 填充侧判据：ND 优于自然序、且不劣于 RCM（D-02 §6.5 / §6.6）──────
    XF_ASSERT_TRUE(sNd.nnzFactorEst < sNat.nnzFactorEst);
    XF_ASSERT_TRUE(sNd.nnzFactorEst <= sRcm.nnzFactorEst);

    // ── ④ 确定性：同一输入重复排序 3 次 ⇒ 指纹逐位相同 ────────────────────
    for (int r = 0; r < 3; ++r) {
        OrdSlot o;
        XF_REQUIRE_ST("XfOrder_Create(ND,重复)",
                      XfOrder_Create(arena, mat, XF_ORDER_ND, nullptr, o.As()));
        uint64_t fp = 0;
        XF_ASSERT_OK(XfOrder_AskFingerprint(o.AsC(), &fp));
        XF_ASSERT_EQ(fp, sNd.fingerprint);
    }

    std::printf("  %s：n=%lld | ND 指纹 0x%016llx nnz(L)=%lld 带宽=%lld | "
                "RCM 指纹 0x%016llx nnz(L)=%lld | NATURAL nnz(L)=%lld\n"
                "    ⇒ ND ≡ RCM = %s（置换不同的位置 %d / %lld）| ND < 自然序 = %s | "
                "ND ≤ RCM = %s\n",
                label, static_cast<long long>(n),
                static_cast<unsigned long long>(sNd.fingerprint),
                static_cast<long long>(sNd.nnzFactorEst),
                static_cast<long long>(sNd.bandwidth),
                static_cast<unsigned long long>(sRcm.fingerprint),
                static_cast<long long>(sRcm.nnzFactorEst),
                static_cast<long long>(sNat.nnzFactorEst),
                (diff == 0) ? "是（退化！）" : "否",
                diff, static_cast<long long>(n),
                (sNd.nnzFactorEst < sNat.nnzFactorEst) ? "是" : "否",
                (sNd.nnzFactorEst <= sRcm.nnzFactorEst) ? "是" : "否");

    XfMat_Destroy(mat);
}

void CaseIsolatedVertexNoDegenerate()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u << 20, &arena));

    const Grid g1 = MakeGridPlusIsolated(10, 3);      // n = 103
    CheckNoDegenerateOn(arena, g1, "10×10 网格 + 3 个孤立点");

    const Grid g2 = MakeGridPlusIsolatedEdge(10);     // n = 102
    CheckNoDegenerateOn(arena, g2, "10×10 网格 + 1 条孤立边");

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
    std::printf("== L2 排序 · ORDER-SYMGRAPH 存储形态 × 排序族对账 ==\n");
    CaseStorageFormsAllFamilies();
    CaseGraphEquivalentAcrossForms();
    std::printf("== L2 排序 · ND-ISOLATED-DEGEN 含孤立点的图上 ND 不得退化 ==\n");
    CaseIsolatedVertexNoDegenerate();
    XfTest::Report("LinalgOrdering");
    return XfTest::FailCount();
}
