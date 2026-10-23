/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Core/TestMem.cpp
 *  模块:   tests / unit / core / mem
 *  职责:   内存计量口径的单元测试（D-10 裁定 214 ① 的验收判据）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件测的是「口径」，不是「功能」**：Arena 与堆的分配功能早已有
 *      回归测试（`TestArena.cpp` / `TestCore.cpp`）⇒ ⇒ 本文件专门钉住
 *      **计量口径**（D-10 裁定 214 ① 的四条判据）：
 *
 *        ① `XfArena_Stat.used` = **全域已用**（各块 `used` 之和）、`peak` =
 *           **全域已用峰值** ⇒ 与 `capacity`（各块容量之和）**同口径**
 *           ⇒ ⇒ **扩块时 `used` 不再下降**。
 *        ② 堆级记账记的是**实际向宿主要到的字节**（取整后）⇒ 单次少记归零。
 *        ③ arena **载荷**计入计量（全域口径；宿主字节口径**不双计**载荷）。
 *        ④ `XfArena_Destroy` 对**对称递减**（与分配同源同量）。
 *
 *      **为什么必须用多块场景**：旧口径（`used`/`peak` 取 head 单块）**只在
 *      单块 arena 上成立** ⇒ 单块测试**测不出**这个缺陷 ⇒ ⇒ 本文件的核心
 *      判据全部建在**多块**场景上（hint 小、分配多 ⇒ 必然扩块），并在用例
 *      里显式断言「确实扩了块」⇒ 否则判据会**空转**（恒真）。
 *
 *      **载荷尺寸取 64 的倍数**（512 B）：`ArenaTryAlloc` 的块内起点是
 *      `RoundUp(used)` ⇒ 尺寸是 64 的倍数 ⇒ **无对齐填充** ⇒ ⇒ 「全域已用」
 *      的**期望值可精确算出** = 块头 × 块数 + 载荷总量 ⇒ 判据是**等值**而
 *      非「约等于」⇒ 口径错一点点就会判红。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h、xf/core/mem.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过；且 XF 诊断计数**零 fatal**
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（D-10 裁定 214 ① 的验收判据）
 *============================================================================*/
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>

namespace {

/// 块头大小（向上对齐到 `XF_ARENA_ALIGN`）—— 与实现的 `kBlockHeaderPad` 同式
constexpr size_t kHeaderPad = (sizeof(void*) + 2 * sizeof(size_t)
                               + XF_ARENA_ALIGN - 1) & ~(XF_ARENA_ALIGN - 1);

/// 堆级计量读数（宿主字节口径）
struct HeapStats {
    size_t   live;    ///< 向宿主要到的字节累计（arena 部分会随销毁回落）
    size_t   peak;    ///< 上述累计量的历史峰值
    uint64_t allocs;  ///< 向宿主要内存的次数
};

/// 读堆级计量
HeapStats ReadHeap()
{
    HeapStats h{0, 0, 0};
    (void)XfMem_Stats(&h.live, &h.peak, &h.allocs);
    return h;
}

/// ② 堆级记账的**粒度**：记的是**实际向宿主要到的字节**（取整到对齐之后）
///    ⇒ 单次少记量（`RoundUp(size) − size` ∈ [0,63] B）**归零**。
void CaseHeapByteGranularity()
{
    const HeapStats h0 = ReadHeap();

    void* p1 = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(1, &p1));
    XF_ASSERT_TRUE(p1 != nullptr);
    const HeapStats h1 = ReadHeap();
    // 实取 64 B（向上取整到对齐）⇒ 记 64，**不是** 1（旧口径记请求字节）
    XF_ASSERT_EQ(h1.live - h0.live, kHeaderPad);
    XF_ASSERT_EQ(h1.allocs - h0.allocs, 1u);

    void* p2 = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(64, &p2));
    XF_ASSERT_TRUE(p2 != nullptr);
    const HeapStats h2 = ReadHeap();
    XF_ASSERT_EQ(h2.live - h1.live, 64u);

    void* p3 = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(65, &p3));
    XF_ASSERT_TRUE(p3 != nullptr);
    const HeapStats h3 = ReadHeap();
    XF_ASSERT_EQ(h3.live - h2.live, 128u);   // RoundUp(65) = 128

    // size == 0：合法的空块 ⇒ **不计量**
    void* q = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(0, &q));
    XF_ASSERT_TRUE(q == nullptr);
    const HeapStats h4 = ReadHeap();
    XF_ASSERT_EQ(h4.live - h3.live, 0u);
    XF_ASSERT_EQ(h4.allocs - h3.allocs, 0u);

    XfMem_Free(p1);
    XfMem_Free(p2);
    XfMem_Free(p3);
}

/// ① + ⑤b：**多块** arena 场景下的全域口径。
///    · `used` **单调不减**（扩块时**不下降**）
///    · `used` **精确等于** 块头 × 块数 + 载荷总量（尺寸取 64 倍数 ⇒ 无填充）
///    · `capacity` 与 `used` **同口径**（都含块头；`used ≤ capacity`）
///    · `peak` 是**全域峰值**（恰等于全程观测到的 `used` 最大值）
void CaseArenaMultiBlockGlobal()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));   // hint 小 ⇒ 必然扩块

    const size_t each = 512;      // 64 的倍数 ⇒ 块内无对齐填充
    const int32_t count = 40;     // 40 × 512 = 20480 B ⇒ 必然多块
    size_t payload = 0;
    size_t prevUsed = 0;
    size_t runMax = 0;
    uint32_t prevBlocks = 0;
    int32_t growEvents = 0;
    XfArenaStat st{};

    for (int32_t i = 0; i < count; ++i) {
        void* p = nullptr;
        XF_ASSERT_OK(XfArena_Alloc(arena, each, &p));
        XF_ASSERT_TRUE(p != nullptr);
        payload += each;

        XF_ASSERT_OK(XfArena_Stat(arena, &st));

        // · **单调不减**（含扩块瞬间：旧口径在此处 `used` 会**下降**）
        XF_ASSERT_GE(st.used, prevUsed);
        // · **全域已用**：块头 × 块数 + 载荷总量（精确等值 ⇒ 口径错即判红）
        XF_ASSERT_EQ(st.used,
                     static_cast<size_t>(st.blockNums) * kHeaderPad + payload);
        // · **与 `capacity` 同口径**：`used ≤ capacity`，且 `capacity` 也含块头
        XF_ASSERT_LE(st.used, st.capacity);
        XF_ASSERT_GE(st.capacity, static_cast<size_t>(st.blockNums) * kHeaderPad);
        // · **峰值不小于当前已用**（全域峰值的定义）
        XF_ASSERT_GE(st.peak, st.used);
        // · 累计分配次数
        XF_ASSERT_EQ(st.allocNums, static_cast<uint32_t>(i + 1));

        if (st.used > runMax) {
            runMax = st.used;
        }
        if (st.blockNums > prevBlocks) {
            // 扩块瞬间：`used` **不得下降**（旧口径在此处 3648 → 576）
            XF_ASSERT_GE(st.used, prevUsed);
            prevBlocks = st.blockNums;
            growEvents += 1;
        }
        prevUsed = st.used;
    }

    // · **确实走了多块路径**（单块下旧口径也成立 ⇒ 不扩块则判据是空的）
    XF_ASSERT_GE(st.blockNums, 2u);
    XF_ASSERT_GE(growEvents, 1);
    // · `peak` **恰为**全域峰值（= 全程观测到的 `used` 最大值）
    XF_ASSERT_EQ(st.peak, runMax);
    XF_ASSERT_EQ(st.used, runMax);   // 末态即峰值（最后一次分配使已用最大）

    std::printf("  多块 arena：%u 块 / 载荷 %zu B / used=%zu / capacity=%zu"
                " / peak=%zu\n",
                st.blockNums, payload, st.used, st.capacity, st.peak);
    XfArena_Destroy(arena);
}

/// ③ 载荷**不双计** + ④ `XfArena_Destroy` 的**对称递减**。
void CaseArenaDestroySymmetry()
{
    const HeapStats h0 = ReadHeap();

    // ── 单块 arena（hint 是 64 的倍数 ⇒ 首块容量恰为 hint）──
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));   // 1 MiB
    XfArenaStat st{};
    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    XF_ASSERT_EQ(st.blockNums, 0u);        // 尚未分配 ⇒ 尚无块
    XF_ASSERT_EQ(st.used, 0u);
    XF_ASSERT_EQ(st.capacity, 0u);

    const HeapStats h1 = ReadHeap();
    // · Arena 对象本身（`XfMem_Alloc(sizeof(XfArena))`）也计入宿主字节口径
    const size_t objBytes = h1.live - h0.live;
    XF_ASSERT_GE(objBytes, 1u);

    void* p = nullptr;
    XF_ASSERT_OK(XfArena_Alloc(arena, 4096, &p));
    XF_ASSERT_TRUE(p != nullptr);
    const HeapStats h2 = ReadHeap();
    // · 块向宿主要 1 MiB ⇒ 计量 +1 MiB
    XF_ASSERT_EQ(h2.live - h1.live, static_cast<size_t>(1u << 20));
    // · **载荷不双计**：载荷分配**不**再往宿主字节口径加一次
    //   （载荷字节已含在块的 1 MiB 里 ⇒ 若双计，这里会多出 4096）
    XF_ASSERT_EQ(h2.live - h1.live, static_cast<size_t>(1u << 20));

    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    XF_ASSERT_EQ(st.blockNums, 1u);
    XF_ASSERT_EQ(st.capacity, static_cast<size_t>(1u << 20));
    // · **同口径的交叉核对**：堆级增量 = Arena 对象 + 各块容量（全域）
    XF_ASSERT_EQ(h2.live - h0.live, objBytes + st.capacity);

    XfArena_Destroy(arena);
    const HeapStats h3 = ReadHeap();
    // · **对称递减**：arena 的字节全部归还 ⇒ 回到创建前
    XF_ASSERT_EQ(h3.live, h0.live);
}

/// `XfArena_Reset` 的计量语义：**块保留** ⇒ 宿主字节**不变**；全域已用回到
/// 「各块块头之和」（**不是 0**）；峰值纪元重启（`peak` = 当前已用）。
void CaseArenaResetAccounting()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));

    uint64_t hostA0 = 0;
    uint64_t hostF0 = 0;
    (void)XfMemHost_Count(&hostA0, &hostF0);
    const HeapStats h0 = ReadHeap();

    for (int32_t i = 0; i < 20; ++i) {
        void* p = nullptr;
        XF_ASSERT_OK(XfArena_Alloc(arena, 512, &p));
        XF_ASSERT_TRUE(p != nullptr);
    }
    XfArenaStat st{};
    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    XF_ASSERT_GE(st.blockNums, 2u);
    const HeapStats h1 = ReadHeap();
    XF_ASSERT_GT(h1.live, h0.live);

    XF_ASSERT_OK(XfArena_Reset(arena));
    XF_ASSERT_OK(XfArena_Stat(arena, &st));

    // · 全域已用 = 块头 × 块数（**不是 0**：载荷必须跳过块头 ⇒ 见 D-01）
    XF_ASSERT_EQ(st.used, static_cast<size_t>(st.blockNums) * kHeaderPad);
    XF_ASSERT_EQ(st.allocNums, 0u);
    XF_ASSERT_EQ(st.peak, st.used);      // 峰值纪元重启
    XF_ASSERT_GE(st.capacity, st.used);  // 块保留 ⇒ 容量不变

    // · 宿主字节**不变**（块保留而非释放）
    const HeapStats h2 = ReadHeap();
    XF_ASSERT_EQ(h2.live, h1.live);
    uint64_t hostA1 = 0;
    uint64_t hostF1 = 0;
    (void)XfMemHost_Count(&hostA1, &hostF1);
    XF_ASSERT_EQ(hostA1, hostA0);
    XF_ASSERT_EQ(hostF1, hostF0);

    XfArena_Destroy(arena);
}

/// 负路径（口径改动不得放宽入参校验）
void CaseNegative()
{
    XF_ASSERT_ST(XfMem_Alloc(16, nullptr), XF_BAD_PARAM);

    XfArenaStat st{};
    XF_ASSERT_ST(XfArena_Stat(nullptr, &st), XF_BAD_PARAM);
    XF_ASSERT_ST(XfArena_Stat(nullptr, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_ST(XfArena_Create(0, &arena), XF_BAD_PARAM);
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XF_ASSERT_ST(XfArena_Alloc(arena, 16, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfArena_Reset(nullptr), XF_BAD_PARAM);
    XfArena_Destroy(arena);
    XfArena_Destroy(nullptr);             // 幂等空操作
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===\n");
    CaseHeapByteGranularity();
    CaseArenaMultiBlockGlobal();
    CaseArenaDestroySymmetry();
    CaseArenaResetAccounting();
    CaseNegative();

    // · **零 fatal 诊断**：实现内的自洽守卫（O(1) 维护的 `usedTotal` vs 各块
    //   `used` 之和）与「计数不足即拒绝递减」都走断言通道 ⇒ 任何触发都在
    //   这里显形（否则就是**静默失真**）。
    int32_t fatal = 0;
    int32_t serious = 0;
    int32_t warning = 0;
    (void)XfDiag_Count(&fatal, &serious, &warning);
    XF_ASSERT_EQ(fatal, 0);

    XfTest::Report("Unit/Core/Mem");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
