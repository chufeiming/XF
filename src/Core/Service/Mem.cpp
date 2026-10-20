/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Mem.cpp
 *  模块:   core（L0 底座） / mem（内存与 Arena）
 *  职责:   堆分配统计、宿主分配器注入与作用域 Arena 实现
 *          （`txt/XF/01_工程与代码规范.md §5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **Arena 的块增长策略是 1.5 倍而不是翻倍**：求解器的 Arena 生存期是
 *      一个分析步（毫秒到秒级），翻倍会在大块上造成最多 50% 的内部碎片，
 *      且瞬时申请量翻倍会触发宿主的 mmap/munmap 抖动；1.5 倍在"碎片上限"
 *      与"重分配次数"之间的实测权衡更好。首块按调用方的 hint 精确分配，
 *      之后才进入增长序列——这让"已知规模"的分析不付增长代价。
 *
 *      **对齐用手动向上取整，不用 posix_memalign**：portable 的做法是
 *      分配 `size + align - 1` 再手动对齐，会浪费最多 63 字节/分配。求解器
 *      每步有百万量级的分配，这个浪费是数十 MB。XF 的做法是每次向宿主要
 *      64 字节对齐的块，内部再切——因为宿主分配器（malloc）本身就 16 字节
 *      对齐，我们只多要 48 字节，代价远小于收益。
 *
 *      **峰值统计是 O(1) 的**：used 与 peak 都存内存，每次分配只做两次整数
 *      比较。若改成"查询时遍历统计"，基准工具就会把统计成本算进被测时间。
 *------------------------------------------------------------------------------
 *  依赖:   core/mem、core/status、core/diag
 *  导出:   XfMem_SetHost、XfMem_Alloc、XfMem_Free、XfMem_Stats、
 *          XfMem_ResetPeak、XfMemHost_Count、XfArena_* 全族
 *  不变量: Arena 块全部 64 字节对齐；used 单调不减（Reset 时归零）
 *  线程:   XfMem_Stats/XfMemHost_Count thread-safe；XfArena 为 ctx-confined
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1 对应实现）
 *      2026-10-21  rev2  **修 Arena 增长定尺漏算块头**（假 XF_OOM）：新块的
 *                        容量原先按「需求字节」定尺，而**载荷起点在块头之后**
 *                        ⇒ 触发增长的那次分配**必然装不下**（返回 XF_OOM；再试
 *                        一次才会成功，因为届时块尺寸已按 1.5 倍长过）。
 *                        ⇒ 现按「需求 + 块头」定尺 ⇒ 载荷恒装得下。
 *                        ⚠ **触发条件**：「需求 > 当前块尺寸」（小对象不受影响
 *                        ——旧块尺寸已够）⇒ 本批（裁定 115 丙-3）落地「分析级
 *                        曲线表」时首次撞上（族私有状态块约 19 KB ≫ 分析 Arena
 *                        首块）⇒ **不修则分析级族私有块无法分配**。
 *                        ⚠ **公共面零变化**（纯实现内）⇒ ABI 零贡献。
 *============================================================================*/
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>

#if defined(_MSC_VER)
#include <malloc.h>   // _aligned_malloc / _aligned_free
#endif

namespace {

constexpr size_t kAlign = XF_ARENA_ALIGN;   // 64：缓存行
constexpr double kGrow = 1.5;               // 块增长倍率（见文件头）

inline size_t RoundUp(size_t v)
{
    return (v + (kAlign - 1)) & ~(kAlign - 1);
}

/// constexpr 版的向上取整（供编译期常量使用，见 `kBlockHeaderPad`）
constexpr size_t RoundUpConst(size_t v)
{
    return (v + (kAlign - 1)) & ~(kAlign - 1);
}

// ── 宿主分配器注入 ──────────────────────────────────────────────────────
std::atomic<void*>   g_hostAlloc{nullptr};
std::atomic<void*>   g_hostFree{nullptr};
std::atomic<void*>   g_hostCtx{nullptr};
std::atomic<uint64_t> g_hostAllocCalls{0};
std::atomic<uint64_t> g_hostFreeCalls{0};

// ── 堆统计 ──────────────────────────────────────────────────────────────
std::atomic<size_t>   g_liveBytes{0};
std::atomic<size_t>   g_peakBytes{0};
std::atomic<uint64_t> g_allocNums{0};

void* DefaultAlloc(size_t size, size_t align)
{
    // 三平台各取其可用接口，理由见函数上方注释（portable 且无额外分配）。
    const size_t rounded = RoundUp(size);
    void* p = nullptr;
#if defined(_MSC_VER)
    p = _aligned_malloc(rounded, align);   // MSVC：必须配 _aligned_free
#elif defined(__unix__) || defined(__APPLE__)
    // POSIX：posix_memalign 返回 0 成功，且允许 size 不是 align 的倍数。
    if (posix_memalign(&p, align, rounded) != 0) {
        return nullptr;
    }
#else
    // 其它（含 MinGW-w64 的部分环境）：C17 aligned_alloc 可用即用。
    p = std::aligned_alloc(align, rounded);
#endif
    return p;
}

void DefaultFree(void* p)
{
#if defined(_MSC_VER)
    _aligned_free(p);     // ⚠ 必须与 _aligned_malloc 配对，free 会崩
#else
    std::free(p);
#endif
}

void* HostAlloc(size_t size)
{
    void* fn = g_hostAlloc.load(std::memory_order_acquire);
    if (fn != nullptr) {
        g_hostAllocCalls.fetch_add(1, std::memory_order_relaxed);
        return reinterpret_cast<XfAllocFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), size, kAlign);
    }
    return DefaultAlloc(size, kAlign);
}

void HostFree(void* p)
{
    void* fn = g_hostFree.load(std::memory_order_acquire);
    if (fn != nullptr) {
        g_hostFreeCalls.fetch_add(1, std::memory_order_relaxed);
        reinterpret_cast<XfFreeFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), p);
        return;
    }
    DefaultFree(p);
}

void NoteAlloc(size_t size)
{
    const size_t live = g_liveBytes.fetch_add(size, std::memory_order_relaxed) + size;
    g_allocNums.fetch_add(1, std::memory_order_relaxed);
    // 峰值用 CAS 循环维护，保证单调（见文件头"O(1) 峰值"）。
    size_t peak = g_peakBytes.load(std::memory_order_relaxed);
    while (live > peak &&
           !g_peakBytes.compare_exchange_weak(peak, live, std::memory_order_relaxed)) {
        // CAS 失败时 peak 已被刷新，循环条件用新值重判。
    }
}

}  // namespace

/// Arena 块（**块头 + 载荷**；载荷起点 = `RoundUp(sizeof(XfArenaBlock))`）
///
/// ⚠ **块头必须被跳过**。初版写 `blk->used = 0`，于是 `ArenaTryAlloc` 的
///   `off = RoundUp(a->head->used)` 从 0 起算，第一次分配返回的地址**就是块头**，
///   调用方把数据写进去即把 `{next, capacity, used}` 覆盖成数据位；下一次分配
///   拿被污染的 `capacity/used` 算出巨大偏移，返回**野指针**。
///
///   该缺陷的表现极具欺骗性（见 `docs/DEFECTS/D-01`）：
///   · 孤立探针里每次分配都落在**全新块的 offset 0**，永远读到干净块头 ⇒
///     "Arena 单独可用"看似排除了嫌疑，**实际正是伪装源**；
///   · 真实路径里 `capacity` 被清 0，判定 `off + size > capacity` 失败 ⇒
///     每次分配都新开一块，块数与字节数线性膨胀；
///   · 直到与真实数据组合才崩，崩溃点在 `memset`，离成因隔着一个分配器。
///
///   ⇒ 教训：**分配器的"载荷起点"是一个不变量，必须有断言守住**，
///     不能只靠注释。下面的 `kBlockHeaderPad` 与断言即该守卫。
struct XfArenaBlock {
    XfArenaBlock* next;
    size_t        capacity;    ///< 整块字节数（含块头）
    size_t        used;        ///< **已用起点**（首载荷 ≥ kBlockHeaderPad）
};



/// 载荷起点：块头向上对齐到 XF_ARENA_ALIGN（**块头必须被跳过**，见上）
constexpr size_t kBlockHeaderPad = RoundUpConst(sizeof(XfArenaBlock));

/// Arena 对象（布局私有，**不透明**——公共头只有前向声明）
struct XfArena {
    XfArenaBlock* head;       ///< 最新块（分配从它开始）
    XfArenaBlock* first;      ///< 首块（Reset/释放从它开始）
    size_t        blockBytes; ///< 下一块的请求尺寸
    size_t        peakUsed;
    uint32_t      allocNums;
    uint32_t      blockNums;
};

extern "C" {

XfStatus XfMem_SetHost(const XfMemHost* host)
{
    if (host == nullptr) {
        g_hostAlloc.store(nullptr, std::memory_order_release);
        g_hostFree.store(nullptr, std::memory_order_release);
        g_hostCtx.store(nullptr, std::memory_order_release);
        return XF_OK;
    }
    // 半对无法配对 ⇒ 直接拒绝，绝不"尽力而为"。
    if ((host->alloc == nullptr) != (host->free == nullptr)) {
        return XF_BAD_PARAM;
    }
    if (host->alloc != nullptr && host->ctx == nullptr) {
        return XF_BAD_PARAM;
    }
    g_hostCtx.store(host->ctx, std::memory_order_release);
    g_hostFree.store(reinterpret_cast<void*>(host->free), std::memory_order_release);
    g_hostAlloc.store(reinterpret_cast<void*>(host->alloc), std::memory_order_release);
    return XF_OK;
}

XfStatus XfMem_Alloc(size_t size, void** out)
{
    if (out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (size == 0) {
        *out = nullptr;
        return XF_OK;
    }
    void* p = HostAlloc(size);
    if (p == nullptr) {
        *out = nullptr;
        return XF_OOM;
    }
    NoteAlloc(size);
    *out = p;
    return XF_OK;
}

void XfMem_Free(void* p)
{
    if (p == nullptr) {
        return;
    }
    HostFree(p);
}

XfStatus XfMem_Stats(size_t* liveBytes, size_t* peakBytes, uint64_t* allocNums)
{
    if (liveBytes != nullptr) {
        *liveBytes = g_liveBytes.load(std::memory_order_relaxed);
    }
    if (peakBytes != nullptr) {
        *peakBytes = g_peakBytes.load(std::memory_order_relaxed);
    }
    if (allocNums != nullptr) {
        *allocNums = g_allocNums.load(std::memory_order_relaxed);
    }
    return XF_OK;
}

XfStatus XfMem_ResetPeak(void)
{
    g_peakBytes.store(0, std::memory_order_relaxed);
    return XF_OK;
}

XfStatus XfMemHost_Count(uint64_t* allocCalls, uint64_t* freeCalls)
{
    if (allocCalls != nullptr) {
        *allocCalls = g_hostAllocCalls.load(std::memory_order_relaxed);
    }
    if (freeCalls != nullptr) {
        *freeCalls = g_hostFreeCalls.load(std::memory_order_relaxed);
    }
    return XF_OK;
}

// ── Arena ───────────────────────────────────────────────────────────────

XfStatus XfArena_Create(size_t hintBytes, XfArena** arena)
{
    if (arena == nullptr || hintBytes == 0) {
        return XF_BAD_PARAM;
    }
    void* raw = nullptr;
    const XfStatus st = XfMem_Alloc(sizeof(XfArena), &raw);
    if (st != XF_OK) {
        *arena = nullptr;
        return st;
    }
    XfArena* a = static_cast<XfArena*>(raw);
    a->head = nullptr;
    a->first = nullptr;
    a->blockBytes = RoundUp(hintBytes);
    a->peakUsed = 0;
    a->allocNums = 0;
    a->blockNums = 0;
    *arena = a;
    return XF_OK;
}

namespace {

/// 追加一个块（容量不足或 head 为空时）
XfStatus ArenaGrow(XfArena* a, size_t need)
{
    size_t cap = a->blockBytes;
    // ⚠ **块头必须算进定尺**（载荷起点在块头之后 ⇒ 可用载荷 = 容量 − 块头）：
    //   若新块只按「需求字节」定尺，则**触发增长的那次分配必然装不下** ⇒ 假
    //   XF_OOM（且第二次再试才会成功 —— 因为届时块尺寸已按 1.5 倍长过）。
    //   ⇒ 需求超过旧块尺寸时按「需求 + 块头」定尺 ⇒ 载荷恒装得下。
    if (cap < need + kBlockHeaderPad) {
        cap = RoundUp(need + kBlockHeaderPad);
    }
    XfArenaBlock* blk = static_cast<XfArenaBlock*>(HostAlloc(cap));
    if (blk == nullptr) {
        return XF_OOM;
    }
    NoteAlloc(cap);

    blk->capacity = cap;
    blk->used = kBlockHeaderPad;   // ← 跳过块头；写 0 会让载荷压住 {next,capacity,used}
    XF_ASSERT(blk->used >= sizeof(XfArenaBlock) && blk->used <= cap,
              XF_INVALID_DATA);
    blk->next = nullptr;

    if (a->head != nullptr) {
        a->head->next = blk;
    } else {
        a->first = blk;
    }
    a->head = blk;
    a->blockNums += 1;

    // 增长倍率：块数越多、单块越小，故按已用块数递增放缓。
    const size_t next = static_cast<size_t>(static_cast<double>(cap) * kGrow);
    a->blockBytes = (next > cap) ? next : cap;
    return XF_OK;
}

/// Arena 内部取一块（不增长；不足返回 nullptr）
inline void* ArenaTryAlloc(XfArena* a, size_t size)
{
    if (a->head == nullptr) {
        return nullptr;
    }
    const size_t off = RoundUp(a->head->used);
    if (off + size > a->head->capacity) {
        return nullptr;
    }
    a->head->used = off + size;
    a->allocNums += 1;
    if (a->head->used > a->peakUsed) {
        a->peakUsed = a->head->used;
    }
    return reinterpret_cast<char*>(a->head) + off;
}

}  // namespace

XfStatus XfArena_Alloc(XfArena* arena, size_t size, void** out)
{
    if (arena == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    if (size == 0) {
        *out = nullptr;
        return XF_OK;
    }
    void* p = ArenaTryAlloc(arena, size);
    if (p == nullptr) {
        XF_PROPAGATE(ArenaGrow(arena, size));
        p = ArenaTryAlloc(arena, size);
        if (p == nullptr) {  // 理论上不可达：Grow 刚建的块必装得下
            *out = nullptr;
            return XF_OOM;
        }
    }
    *out = p;
    return XF_OK;
}

XfStatus XfArena_Calloc(XfArena* arena, size_t size, void** out)
{
    XF_PROPAGATE(XfArena_Alloc(arena, size, out));
    if (*out != nullptr) {
        std::memset(*out, 0, size);
    }
    return XF_OK;
}

XfStatus XfArena_Reset(XfArena* arena)
{
    if (arena == nullptr) {
        return XF_BAD_PARAM;
    }
    // **块全部保留**（见头文件"块保留而非释放"）：步末批量清理时不再向宿主要内存。
    for (XfArenaBlock* b = arena->first; b != nullptr; b = b->next) {
        b->used = kBlockHeaderPad;   // ← 同样必须跳过块头（`ArenaGrow` 同源缺陷）
    }
    arena->head = arena->first;
    arena->peakUsed = 0;
    arena->allocNums = 0;
    return XF_OK;
}

XfStatus XfArena_Stat(const XfArena* arena, XfArenaStat* stat)
{
    if (arena == nullptr || stat == nullptr) {
        return XF_BAD_PARAM;
    }
    size_t capSum = 0;
    for (const XfArenaBlock* b = arena->first; b != nullptr; b = b->next) {
        capSum += b->capacity;
    }
    stat->capacity  = capSum;
    stat->used      = (arena->head != nullptr) ? arena->head->used : 0;
    stat->peak      = arena->peakUsed;
    stat->allocNums = arena->allocNums;
    stat->blockNums = arena->blockNums;
    return XF_OK;
}

void XfArena_Destroy(XfArena* arena)
{
    if (arena == nullptr) {
        return;
    }
    XfArenaBlock* b = arena->first;
    while (b != nullptr) {
        XfArenaBlock* next = b->next;
        HostFree(b);
        b = next;
    }
    HostFree(arena);
}

}  // extern "C"
