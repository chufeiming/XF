/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Core/TestMemSized.cpp
 *  模块:   tests / unit / core / mem
 *  职责:   「尺寸前缀」方案的验收判据（D-10 裁定 216 ③ · `MEM-SIZED-FREE-IMPL`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件测的是「口径」与「前缀布局」，不是「功能」**：堆分配功能早已有
 *      回归测试（`TestCore.cpp`）⇒ ⇒ 本文件专门钉住**尺寸前缀**方案落地后的
 *      计量口径（裁定 216 ③ 的四项前置验证 + 落地判据）：
 *
 *        ① **布局与对齐**：返回指针仍满足 `XF_ARENA_ALIGN`（64 B）⇒ 前缀必须
 *           占**整数个对齐单元**（= 64）⇒ 实测多种尺寸的返回指针对齐余数。
 *        ② **宿主注入路径**：前缀写在 **XF 自己的包装层**（`HostAlloc` 之上）
 *           ⇒ ⇒ 宿主注入分配器时**同样成立**（观测宿主被要求的字节 = 用户载荷
 *           + 64 ⇒ 证明前缀是 **XF** 加的，不是宿主加的 ⇒ 不依赖宿主实现）。
 *        ③ **增长路径的尺寸更新**：新分配写新尺寸 ⇒ 释放读到**自己那一块**的
 *           最新值 ⇒ 「陈旧尺寸」陷阱**结构上不成立**（正序 / 反序释放都归零）。
 *        ④ **3 处跨层定源的动态复核**：`Thread.cpp:156` / `Thread.cpp:235`
 *           （本文件动态覆盖）+ `Csr.cpp:282`（由 L2 套件在 ASan 下覆盖）。
 *
 *      **本文件锁定的三条口径**：
 *        · `liveBytes` = **真·存活字节**（分配 +、释放 − ⇒ 配对后**归零**）。
 *        · 堆侧记账 = **用户载荷字节**（对齐取整）⇒ 前缀 64 B **不计入**
 *          （裁定 220 ⑥③：前缀是 XF 内部开销 ⇒ 计进「存活字节」会把开销
 *          算成用户数据）。
 *        · `allocNums` = **向宿主要内存的次数** ⇒ 前缀**不为另记一次**
 *          （裁定 220 ⑥② ⇒ 既有 `TestSolve.cpp` 的差值断言零回归）。
 *
 *      **三种运行模式**（同一二进制 · 用 argv[1] 选）：
 *        · 默认：XF 内置分配器。
 *        · `--host`：注入**计数宿主**（`XfMem_SetHost`）⇒ 用来**实测**前缀
 *          开销（观测宿主被要求的字节数）⇒ 契约要求**在任何分配之前**注入。
 *        · `--free-abuse`：**ASan 阳性对照** —— 故意把「块内偏移指针」交给
 *          `XfMem_Free` ⇒ 期望 XF 诊断通道报告**且** ASan 报出「释放的不是
 *          块首」⇒ 证明该形态**抓得到**（此模式**预期非零退出** ⇒ 不注册
 *          进 ctest，只作人工复核用）。
 *------------------------------------------------------------------------------
 *  依赖:   core/mem、core/diag、core/thread、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过；且 XF 诊断计数**零 fatal**
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（`MEM-SIZED-FREE-IMPL` 的验收判据）
 *============================================================================*/
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Thread.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

/// 64 B 对齐（公共头承诺）—— 与实现的 `kAlign` 同值
constexpr size_t kAlign = XF_ARENA_ALIGN;

/// 对齐取整（与实现的 `RoundUp` 同式；本文件**独立复算**，不引用实现内部量）
constexpr size_t RoundUp64(size_t v)
{
    return (v + (kAlign - 1)) & ~(kAlign - 1);
}

/// 堆级计量读数
struct HeapStats {
    size_t   live;    ///< 存活字节（真·存活：分配 +、释放 −）
    size_t   peak;    ///< 上述量的历史峰值
    uint64_t allocs;  ///< 向宿主要内存的次数
};

/// 读堆级计量
HeapStats ReadHeap()
{
    HeapStats h{0, 0, 0};
    (void)XfMem_Stats(&h.live, &h.peak, &h.allocs);
    return h;
}

// ── 注入宿主的观测探针（**实测前缀开销**用）──────────────────────────────

/// 宿主侧观测到的分配事实
struct HostProbe {
    uint64_t allocCalls  = 0;  ///< 宿主分配调用次数
    uint64_t freeCalls   = 0;  ///< 宿主释放调用次数
    size_t   lastSize    = 0;  ///< 最近一次向宿主要到的字节
    size_t   lastAlign   = 0;  ///< 最近一次要求的对齐
    uint64_t liveBlocks  = 0;  ///< 当前存活的块数
    uint64_t peakBlocks  = 0;  ///< 峰值存活块数
    uint64_t foreignFree = 0;  ///< 释放了**非**本宿主返回的指针（应恒为 0）
};

/// 探针单例（**函数内静态** ⇒ 避开 L013 的文件作用域静态可变状态）
HostProbe& Probe()
{
    static HostProbe p;
    return p;
}

/// 本宿主返回过、且尚未释放的块（用于验证「释放的指针 = 宿主返回过的指针」）
std::vector<void*>& LivePtrs()
{
    static std::vector<void*> v;
    return v;
}

/// 注入宿主的分配实现（**必须**返回 `align` 对齐、至少 `size` 字节的块）
void* ProbeAlloc(void* ctx, size_t size, size_t align)
{
    (void)ctx;
    HostProbe& p = Probe();
    p.allocCalls += 1;
    p.lastSize = size;
    p.lastAlign = align;
    // ⚠ `aligned_alloc` 要求 size 是 align 的倍数 ⇒ 取整（XF 请求的恒是 64 倍数）
    const size_t rounded = (size + (align - 1)) & ~(align - 1);
    void* q = std::aligned_alloc(align, rounded);
    if (q != nullptr) {
        p.liveBlocks += 1;
        if (p.liveBlocks > p.peakBlocks) {
            p.peakBlocks = p.liveBlocks;
        }
        LivePtrs().push_back(q);
    }
    return q;
}

/// 注入宿主的释放实现（**必须**与 `ProbeAlloc` 配对）
void ProbeFree(void* ctx, void* q)
{
    (void)ctx;
    HostProbe& p = Probe();
    p.freeCalls += 1;
    // ⚠ **配对自证**：释放的指针必须是本宿主返回过的那个 ⇒ 若 XF 把「用户指针」
    //   （= 块首 + 64）交给宿主 ⇒ 这里就判红 ⇒ ⇒ 直接证明「前缀没破配对」。
    std::vector<void*>& v = LivePtrs();
    size_t found = v.size();
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == q) {
            found = i;
            break;
        }
    }
    if (found == v.size()) {
        p.foreignFree += 1;
    } else {
        v.erase(v.begin() + static_cast<std::ptrdiff_t>(found));
        p.liveBlocks -= 1;
    }
    std::free(q);
}

/// 注入计数宿主（**必须在任何分配之前**调用 —— `Mem.h:90` 的契约）
void InstallProbeHost()
{
    XfMemHost host;
    host.alloc = &ProbeAlloc;
    host.free = &ProbeFree;
    host.ctx = &Probe();
    (void)XfMem_SetHost(&host);
}

/// 是否处于「注入宿主」模式
bool HostMode()
{
    return Probe().allocCalls != 0u || Probe().freeCalls != 0u;
}

// ── 判据 ①：布局与对齐 ───────────────────────────────────────────────────

/// **判据 (a)**：尺寸前缀的布局与对齐。
///   · 返回指针**仍**满足 64 B 对齐（公共头 `Mem.h:65` 的承诺）⇒ 前缀必须是
///     64 的倍数（= 一个对齐单元）。
///   · 记账 = **用户载荷**（对齐取整）⇒ 前缀 64 B **不计入**（裁定 220 ⑥③）。
///   · `allocNums` 只 +1（**前缀不为另记一次**，裁定 220 ⑥②）。
///   · 配对释放后 `liveBytes` **归零**（真·存活字节的核心性质）。
void CasePrefixLayoutAndAlignment()
{
    const size_t sizes[] = {1, 2, 63, 64, 65, 127, 128, 1000, 4096, 65536, 1u << 20};
    for (size_t s : sizes) {
        const HeapStats h0 = ReadHeap();
        void* p = nullptr;
        XF_ASSERT_OK(XfMem_Alloc(s, &p));
        XF_ASSERT_TRUE(p != nullptr);
        // · 返回指针的对齐余数必须为 0（前缀占整数个对齐单元 ⇒ 不破契约）
        XF_ASSERT_EQ(reinterpret_cast<uintptr_t>(p) % kAlign, static_cast<uintptr_t>(0));
        const HeapStats h1 = ReadHeap();
        // · 记账 = 用户载荷（对齐取整）⇒ **前缀 64 B 不计入**（裁定 220 ⑥③）
        XF_ASSERT_EQ(h1.live - h0.live, RoundUp64(s));
        // · 分配次数只 +1（前缀**不为另记一次** ⇒ 裁定 220 ⑥②）
        XF_ASSERT_EQ(h1.allocs - h0.allocs, 1u);
        XfMem_Free(p);
        const HeapStats h2 = ReadHeap();
        // · 配对后归零（分配 +、释放 − ⇒ 恰好抵消）
        XF_ASSERT_EQ(h2.live, h0.live);
        // · ⚠ `allocNums` 是**累计**口径（= 向宿主要内存的**次数**）⇒ **不**随
        //   释放回落 ⇒ 只增 1（口径落定：分配次数 ≡ `NoteAlloc` 次数）
        XF_ASSERT_EQ(h2.allocs - h0.allocs, 1u);
        // · 峰值是历史高水位 ⇒ 释放**不**让它回落
        XF_ASSERT_GE(h2.peak, h1.peak);
    }
}

// ── 判据 ⑤：配对归零 + 峰值口径 ──────────────────────────────────────────

/// **判据 ⑤**：`liveBytes` 是**真·存活字节**（分配 +、释放 −）· 峰值口径正确。
void CasePairingAndPeak()
{
    const HeapStats base = ReadHeap();
    void* ptrs[8] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    const size_t sizes[8] = {1, 64, 100, 1024, 4096, 65536, 100000, 1u << 20};
    size_t expect = 0;
    for (size_t i = 0; i < 8; ++i) {
        XF_ASSERT_OK(XfMem_Alloc(sizes[i], &ptrs[i]));
        XF_ASSERT_TRUE(ptrs[i] != nullptr);
        expect += RoundUp64(sizes[i]);
    }
    const HeapStats during = ReadHeap();
    // · 存活字节 = 各块用户载荷之和（**精确等值** ⇒ 口径错一点点就判红）
    XF_ASSERT_EQ(during.live - base.live, expect);
    // · 峰值 ≥ 当前存活（峰值是历史高水位）
    XF_ASSERT_GE(during.peak, during.live);
    // · 逐块释放 ⇒ 存活字节单调回落
    for (size_t i = 0; i < 8; ++i) {
        XfMem_Free(ptrs[i]);
        const HeapStats h = ReadHeap();
        XF_ASSERT_LE(h.live, during.live);
        XF_ASSERT_GE(h.live, base.live);
    }
    const HeapStats after = ReadHeap();
    // · ★ 全部配对释放后**归零**（这在 rev3 的累计口径下**不可能**）
    XF_ASSERT_EQ(after.live, base.live);
    // · `allocNums` 累计（8 次分配 ⇒ +8，**不**随释放回落）
    XF_ASSERT_EQ(after.allocs - base.allocs, 8u);
    // · 峰值**不**因释放而回落（它是历史高水位）
    XF_ASSERT_GE(after.peak, during.live);

    // · `ResetPeak` 只复位峰值、不动存活字节（峰值纪元重启）
    XF_ASSERT_OK(XfMem_ResetPeak());
    const HeapStats reset = ReadHeap();
    XF_ASSERT_EQ(reset.peak, static_cast<size_t>(0));
    XF_ASSERT_EQ(reset.live, base.live);
    // · 复位后重新爬升
    void* q = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(4096, &q));
    const HeapStats climbed = ReadHeap();
    XF_ASSERT_GE(climbed.peak, 4096u);
    XfMem_Free(q);
    XF_ASSERT_EQ(ReadHeap().live, base.live);
}

// ── 判据 (c)：增长路径的尺寸更新 ──────────────────────────────────────────

/// **判据 (c)**：realloc / 增长路径的尺寸**更新**语义。
///   · 新分配写**新**尺寸 ⇒ 释放读到的是**自己那一块**的最新值。
///   · ⇒ 「陈旧尺寸」陷阱**结构上不成立**（尺寸随块走，不依赖任何局部变量）。
///   · 正序 / 反序释放都归零 ⇒ 释放顺序不影响读数。
void CaseGrowthPathSizeUpdate()
{
    const HeapStats base = ReadHeap();

    // ── 正序：先释放旧块、再释放新块 ──
    void* oldp = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(100, &oldp));       // RoundUp(100) = 128
    const HeapStats h1 = ReadHeap();
    XF_ASSERT_EQ(h1.live - base.live, 128u);
    void* newp = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(4096, &newp));       // 新尺寸写进**新块**的前缀
    const HeapStats h2 = ReadHeap();
    XF_ASSERT_EQ(h2.live - h1.live, 4096u);
    XfMem_Free(oldp);                             // 递减的是**旧块自己的** 128
    const HeapStats h3 = ReadHeap();
    XF_ASSERT_EQ(h3.live, h2.live - 128u);
    XfMem_Free(newp);                             // 递减的是新块的 4096
    const HeapStats h4 = ReadHeap();
    XF_ASSERT_EQ(h4.live, base.live);

    // ── 反序：先释放新块、再释放旧块 ⇒ 读数同样归零 ──
    XF_ASSERT_OK(XfMem_Alloc(100, &oldp));
    XF_ASSERT_OK(XfMem_Alloc(4096, &newp));
    const HeapStats r1 = ReadHeap();
    XfMem_Free(newp);
    const HeapStats r2 = ReadHeap();
    XF_ASSERT_EQ(r2.live, r1.live - 4096u);
    XfMem_Free(oldp);
    const HeapStats r3 = ReadHeap();
    XF_ASSERT_EQ(r3.live, base.live);
}

// ── 判据 (b)：宿主注入路径 ────────────────────────────────────────────────

/// **判据 (b)**：前缀写在 **XF 自己的包装层** ⇒ 宿主注入分配器时**同样成立**。
///   · 宿主被要求的字节 = **用户载荷 + 64** ⇒ 证明前缀是 XF 加的（宿主只给
///     一块对齐内存，前缀由 XF 自己写）⇒ ⇒ **不依赖宿主实现**。
///   · 宿主被要求的对齐 = 64 ⇒ 返回指针仍 64 对齐。
///   · 释放时宿主收到的指针 = **宿主自己返回过的那个** ⇒ 前缀没破配对。
void CaseHostInjection()
{
    if (!HostMode()) {
        std::printf("  （前缀开销实测需 --host 模式：本用例跳过）\n");
        return;
    }
    const HeapStats base = ReadHeap();
    const uint64_t calls0 = Probe().allocCalls;
    void* p = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(1000, &p));       // RoundUp(1000) = 1024
    XF_ASSERT_TRUE(p != nullptr);
    // · 宿主被要求的字节 = 用户载荷 + **前缀 64 B**（前缀由 XF 的包装层加）
    XF_ASSERT_EQ(Probe().lastSize, RoundUp64(1000) + 64u);
    // · 宿主被要求的对齐 = 64（公共头 `XF_ARENA_ALIGN`）
    XF_ASSERT_EQ(Probe().lastAlign, kAlign);
    // · 返回指针仍 64 对齐（宿主给的是对齐块 ⇒ XF 的前缀不破对齐）
    XF_ASSERT_EQ(reinterpret_cast<uintptr_t>(p) % kAlign, static_cast<uintptr_t>(0));
    // · 宿主分配调用 +1（**前缀不为另记一次** ⇒ 分配次数口径不漂移）
    XF_ASSERT_EQ(Probe().allocCalls - calls0, 1u);
    // · 记账仍是**用户载荷**（前缀不计入用户口径）
    const HeapStats h1 = ReadHeap();
    XF_ASSERT_EQ(h1.live - base.live, RoundUp64(1000));
    XfMem_Free(p);
    const HeapStats h2 = ReadHeap();
    XF_ASSERT_EQ(h2.live, base.live);
    // · ⚠ **配对自证**：宿主收到的释放指针必须是宿主返回过的那个（否则判红）
    XF_ASSERT_EQ(Probe().foreignFree, 0u);
}

// ── 判据 ④：arena 侧对称递减（复用 `MEM-ARENA-STAT-FIX` 的成果）──────────

/// **判据 ④**：arena 侧载荷计量与 `XfArena_Destroy` 的**对称递减**。
///   ⇒ arena **块**与 **arena 对象**都在销毁时等量减掉 ⇒ 归零。
///   ⇒ 与堆侧**零冲突**（两侧各自同源同量抵消）。
void CaseArenaSymmetry()
{
    const HeapStats base = ReadHeap();
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    void* q = nullptr;
    XF_ASSERT_OK(XfArena_Alloc(arena, 512, &q));
    XF_ASSERT_TRUE(q != nullptr);
    XfArenaStat st{};
    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    XF_ASSERT_GE(st.used, 64u);
    const HeapStats during = ReadHeap();
    XF_ASSERT_GT(during.live, base.live);
    XfArena_Destroy(arena);
    const HeapStats after = ReadHeap();
    // · arena 对象（带前缀，走 `XfMem_Free`）+ arena 块（走 `HostFree`）**都减**
    XF_ASSERT_EQ(after.live, base.live);
    // · `allocNums` 累计（arena 对象 1 + 块 1 ⇒ +2）
    XF_ASSERT_EQ(after.allocs - base.allocs, 2u);
}

// ── 判据 (d)：跨层定源的动态复核 ──────────────────────────────────────────

/// 线程体（空实现 —— 本用例只关心**分配/释放的配对**）
int32_t NoopThread(void* ctx)
{
    (void)ctx;
    return XF_OK;
}

/// **判据 (d)**：3 处跨层定源的**动态**复核。
///   · `Thread.cpp:156`（`XfThread_Join` 释放形参）与 `Thread.cpp:235`
///     （`XfPool_Destroy` 释放形参）—— 本文件**动态**覆盖：释放后账本归零 ⇒
///     ⇒ 被释放的确实是 `XfMem_Alloc` 的**块首**（否则 ASan 会报 / 账本漂移）。
///   · `Csr.cpp:282`（`mi->base`）—— 在 L2 层 ⇒ 由 L2 套件在 ASan 下覆盖
///     （见证据件的复算命令）。
void CaseCrossLayerSources()
{
    const HeapStats base = ReadHeap();

    XfThread* th = nullptr;
    XF_ASSERT_OK(XfThread_Spawn(&NoopThread, nullptr, &th));
    XF_ASSERT_TRUE(th != nullptr);
    XF_ASSERT_OK(XfThread_Join(th));          // ← Thread.cpp:156

    XfParallelConfig cfg{};
    XF_ASSERT_OK(XfParallel_Defaults(&cfg));
    XfPool* pool = nullptr;
    XF_ASSERT_OK(XfPool_Create(&cfg, &pool));
    XF_ASSERT_TRUE(pool != nullptr);
    XfPool_Destroy(pool);                     // ← Thread.cpp:235

    const HeapStats after = ReadHeap();
    XF_ASSERT_EQ(after.live, base.live);
    // · `allocNums` 累计（线程 1 + 池 1 ⇒ +2）
    XF_ASSERT_EQ(after.allocs - base.allocs, 2u);
}

// ── 契约边界：零字节 / 空指针 ─────────────────────────────────────────────

/// 契约边界：零字节是**合法的空块**（不计量）；空指针释放是**无操作**。
void CaseZeroAndNull()
{
    const HeapStats base = ReadHeap();
    void* p = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(0, &p));
    XF_ASSERT_TRUE(p == nullptr);
    const HeapStats h1 = ReadHeap();
    XF_ASSERT_EQ(h1.live, base.live);
    XF_ASSERT_EQ(h1.allocs, base.allocs);
    XfMem_Free(nullptr);                      // 无操作
    const HeapStats h2 = ReadHeap();
    XF_ASSERT_EQ(h2.live, base.live);
    XF_ASSERT_EQ(h2.allocs, base.allocs);
}

// ── ASan 阳性对照（非块首指针被释放）────────────────────────────────────

/// **ASan 阳性对照**：故意把「块内偏移指针」交给 `XfMem_Free`。
/// @return 0 = 未被抓到（判据失效）；非 0 = 被抓到（期望路径）。
///
/// ⚠ 期望：XF 诊断通道报告「非块首」+ ASan 报出「释放的不是块首」。
///   ⇒ ⇒ 证明 ASan **抓得到**该形态（否则「ASan 复核通过」是假通过）。
int RunFreeAbuse()
{
    void* p = nullptr;
    if (XfMem_Alloc(256, &p) != XF_OK) {
        std::printf("[abuse] 分配失败\n");
        return 2;
    }
    std::printf("[abuse] 故意把块内偏移指针（p+8）交给 XfMem_Free\n");
    std::fflush(stdout);
    XfMem_Free(static_cast<char*>(p) + 8);
    std::printf("[abuse] ⚠ 未被 ASan 抓住 ⇒ 判据失效\n");
    std::fflush(stdout);
    return 1;
}

}  // namespace

int main(int argc, char** argv)
{
    const bool abuse = (argc > 1) && (std::strcmp(argv[1], "--free-abuse") == 0);
    const bool hostMode = (argc > 1) && (std::strcmp(argv[1], "--host") == 0);

    if (abuse) {
        return RunFreeAbuse();
    }
    // ⚠ 宿主注入**必须在任何分配之前**（`Mem.h:90` 的契约）⇒ 放在最前。
    if (hostMode) {
        InstallProbeHost();
        std::printf("=== XF 单元测试 · L0 尺寸前缀（注入计数宿主模式）===\n");
    } else {
        std::printf("=== XF 单元测试 · L0 尺寸前缀（内置分配器模式）===\n");
    }

    CasePrefixLayoutAndAlignment();
    CasePairingAndPeak();
    CaseGrowthPathSizeUpdate();
    CaseHostInjection();
    CaseArenaSymmetry();
    CaseCrossLayerSources();
    CaseZeroAndNull();

    // · **零 fatal 诊断**：前缀自证失败与「计数不足即拒绝递减」都走断言/诊断
    //   通道 ⇒ 任何触发都在这里显形（否则就是**静默失真**）。
    int32_t fatal = 0;
    int32_t serious = 0;
    int32_t warning = 0;
    (void)XfDiag_Count(&fatal, &serious, &warning);
    XF_ASSERT_EQ(fatal, 0);

    // · 注入宿主模式下：**宿主侧**也必须零存活块（端到端「归零」）
    if (hostMode) {
        XF_ASSERT_EQ(Probe().liveBlocks, 0u);
        XF_ASSERT_EQ(Probe().foreignFree, 0u);
        XF_ASSERT_EQ(Probe().allocCalls, Probe().freeCalls);
        std::printf("  宿主侧：alloc=%llu free=%llu peakLive=%llu\n",
                    static_cast<unsigned long long>(Probe().allocCalls),
                    static_cast<unsigned long long>(Probe().freeCalls),
                    static_cast<unsigned long long>(Probe().peakBlocks));
    }

    XfTest::Report("Unit/Core/MemSized");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
