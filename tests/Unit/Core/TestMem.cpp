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
 *      2026-10-24  rev2  **判别力补强**（纯测试 · ABI 零漂移 · 生产代码零改动）：
 *                    新增 `CaseHostCountDiscrimination` —— 注入**计数宿主**
 *                    ⇒ 把「宿主分配/释放计数」**真的驱动起来** ⇒ ⇒ 原
 *                    `CaseArenaResetAccounting` 末尾的「计数不变」断言在
 *                    **默认宿主**上下文里**恒真**（默认宿主**不计数** ⇒
 *                    读数恒为 0 ⇒ 0 == 0）⇒ 本 rev 补上**有牙**的判据
 *                    （计数必须前进 + 复位不动 + 销毁前进）。
 *============================================================================*/
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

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

// ── 计数宿主（宿主调用计数的**判别力**装置）──────────────────────────────
///
/// ⚠ **为什么必须注入宿主**：XF 的宿主调用计数（`XfMemHost_Count` 读的两个
///   计数器）**只在注入了自定义宿主时**才递增（实现侧 `HostAlloc` /
///   `HostFree` 的**注入分支**里 `fetch_add`）⇒ ⇒ **默认宿主不计数** ⇒ ⇒
///   在默认宿主上下文里读到的计数**恒为 0** ⇒ ⇒ 任何「计数不变」型断言在
///   默认宿主下**恒真**（两边都是 0 ⇒ 判别力为零）⇒ ⇒ 必须**注入计数宿主**
///   把计数**真的驱动起来**，断言才有牙。
/// ⚠ 探针状态放**函数内静态**（避开 L013 的文件作用域静态可变状态）。
struct HostProbe {
    uint64_t allocCalls = 0;   ///< 宿主分配回调被调次数
    uint64_t freeCalls  = 0;   ///< 宿主释放回调被调次数
};

/// 计数宿主的探针（单例）
HostProbe& Probe()
{
    static HostProbe p;
    return p;
}

/// 注入宿主的分配实现（**必须**返回 `align` 对齐、至少 `size` 字节的块；
///   XF 请求的字节数**已含 64 B 尺寸前缀** ⇒ 不得少给）
void* ProbeAlloc(void* ctx, size_t size, size_t align)
{
    (void)ctx;
    HostProbe& p = Probe();
    p.allocCalls += 1;
    // ⚠ `aligned_alloc` 要求 size 是 align 的倍数 ⇒ 取整（XF 请求的恒是 64 倍数）
    const size_t rounded = (size + (align - 1)) & ~(align - 1);
    return std::aligned_alloc(align, rounded);
}

/// 注入宿主的释放实现（**必须**与 `ProbeAlloc` 配对）
void ProbeFree(void* ctx, void* q)
{
    (void)ctx;
    HostProbe& p = Probe();
    p.freeCalls += 1;
    std::free(q);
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
    // ⚠ **口径提示（判别力）**：此处读的是**默认宿主**上下文 ⇒ 默认宿主
    //   **不计入**这两个计数器 ⇒ ⇒ 读数**恒为 0** ⇒ ⇒ 下面两条断言在**默认
    //   宿主**下是「0 == 0」的**恒真**断言（判别力为零）⇒ ⇒ **有牙**的等价
    //   判据在 `CaseHostCountDiscrimination`（注入计数宿主 ⇒ 计数真的动）。
    uint64_t hostA1 = 0;
    uint64_t hostF1 = 0;
    (void)XfMemHost_Count(&hostA1, &hostF1);
    XF_ASSERT_EQ(hostA1, hostA0);
    XF_ASSERT_EQ(hostF1, hostF0);

    XfArena_Destroy(arena);
}

/// **宿主分配/释放计数断言的判别力验证**。
///   · `XfMemHost_Count` 的两个计数**只在注入自定义宿主时**递增 ⇒ ⇒ 默认
///     宿主上下文里读到的计数**恒为 0** ⇒ ⇒ 「计数不变」型断言在默认宿主
///     下**恒真**（无判别力）⇒ ⇒ 本用例**注入计数宿主**把计数驱动起来。
///   · 判据：① 注入后计数从 **0** 起（**只打印不断言**：口径未裁定）；② 分配
///     ⇒ **分配计数前进**（这是「量具有牙」的**前置条件** —— 没有它，下面
///     两条仍是「两边都是 0」的恒真）；③ `XfArena_Reset` ⇒ **块保留**（公共
///     头承诺「块保留而非释放」⇒ 步末批量清理不再向宿主要内存）⇒ ⇒ 两个
///     计数**都不动**；④ `XfArena_Destroy` ⇒ **归还宿主** ⇒ ⇒ 释放计数**前进**。
void CaseHostCountDiscrimination()
{
    // · 前置：换宿主契约（`Mem.h` 的 `XfMem_SetHost` 警告）要求**无存活
    //   XF 对象** ⇒ 此刻堆计量必须归零（此前各用例均已配对释放）
    const HeapStats hPre = ReadHeap();
    XF_ASSERT_EQ(hPre.live, 0u);

    // · **默认宿主上下文**的计数读数（实测口径）：此前各用例已做过多次
    //   分配/释放 ⇒ 若默认宿主**也计入**这两个计数器，此处读数应 > 0 ⇒ ⇒
    //   实测为 0 ⇒ ⇒ **默认宿主不计入**（口径的事实依据）。
    //   ⚠ **只打印不断言**：计数口径在公共头散文（「宿主分配器调用次数」）与
    //   实现（**只计注入宿主**的调用）之间**有漂移** ⇒ ⇒ 公共面裁定不在本批
    //   ⇒ ⇒ 不把未裁定的口径**钉死**成断言（避免造出未来的假红灯）。
    uint64_t aDef = 0;
    uint64_t fDef = 0;
    XF_ASSERT_OK(XfMemHost_Count(&aDef, &fDef));

    // · 注入计数宿主（**必须在任何分配之前** —— `Mem.h` 的契约）
    XfMemHost host;
    host.alloc = &ProbeAlloc;
    host.free  = &ProbeFree;
    // ⚠ `ctx` **不得为 NULL**（实现侧 `XfMem_SetHost` 的入参校验：注入宿主时
    //   ctx 为空 ⇒ `XF_BAD_PARAM`）⇒ ⇒ 传探针单例的地址
    host.ctx   = &Probe();
    XF_ASSERT_OK(XfMem_SetHost(&host));

    uint64_t a0 = 0;
    uint64_t f0 = 0;
    XF_ASSERT_OK(XfMemHost_Count(&a0, &f0));
    // ⚠ 不对 `a0`/`f0` 断「等于 0」（口径未裁定 ⇒ 同上，只留实测读数）

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    for (int32_t i = 0; i < 20; ++i) {
        void* p = nullptr;
        XF_ASSERT_OK(XfArena_Alloc(arena, 512, &p));
        XF_ASSERT_TRUE(p != nullptr);
    }
    XfArenaStat st{};
    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    XF_ASSERT_GE(st.blockNums, 2u);  // 确实扩了块（否则下面两条不成立）

    uint64_t a1 = 0;
    uint64_t f1 = 0;
    XF_ASSERT_OK(XfMemHost_Count(&a1, &f1));
    // ★ **量具有牙的前置条件**：计数**真的前进**了 ⇒ ⇒ 下面的「计数不动」
    //   才不是「两边都是 0」的恒真
    XF_ASSERT_GT(a1, a0);
    XF_ASSERT_EQ(f1, f0);             // 尚未释放 ⇒ 释放计数不动

    // · `XfArena_Reset`：**块保留** ⇒ ⇒ 既不向宿主要新块、也不归还宿主
    XF_ASSERT_OK(XfArena_Reset(arena));
    uint64_t a2 = 0;
    uint64_t f2 = 0;
    XF_ASSERT_OK(XfMemHost_Count(&a2, &f2));
    XF_ASSERT_EQ(a2, a1);
    XF_ASSERT_EQ(f2, f1);

    // · `XfArena_Destroy`：**归还宿主** ⇒ ⇒ 释放计数**前进**
    XfArena_Destroy(arena);
    uint64_t a3 = 0;
    uint64_t f3 = 0;
    XF_ASSERT_OK(XfMemHost_Count(&a3, &f3));
    XF_ASSERT_GT(f3, f2);

    std::printf("  默认宿主上下文计数：alloc %llu / free %llu\n",
                static_cast<unsigned long long>(aDef),
                static_cast<unsigned long long>(fDef));
    std::printf("  计数宿主：块 %u / alloc %llu→%llu→%llu / free %llu→%llu→%llu\n",
                st.blockNums,
                static_cast<unsigned long long>(a0),
                static_cast<unsigned long long>(a1),
                static_cast<unsigned long long>(a2),
                static_cast<unsigned long long>(f0),
                static_cast<unsigned long long>(f1),
                static_cast<unsigned long long>(f2));

    // · 复原内置分配器（此后 XF 走默认宿主；此刻**无存活 XF 对象** ⇒ 合规）
    XF_ASSERT_OK(XfMem_SetHost(nullptr));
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
    CaseHostCountDiscrimination();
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
