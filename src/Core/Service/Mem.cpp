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
 *
 *      **计量口径（rev3 · D-10 裁定 214 ①）—— 三个口径必须互相对齐**：
 *          · **宿主字节口径**（`XfMem_Stats`）：记**实际向宿主要到的字节**
 *            （`RoundUp` 之后）⇒ 单次少记量归零；arena **块**在 `ArenaGrow`
 *            记入、在 `XfArena_Destroy` **对称递减**（⚠ **堆侧递减**在 rev4
 *            补齐，见下 ⇒ `Mem.h` 的 `@warning` 已由散文单订正）。
 *            ⚠ **rev4 订正**（裁定 223 ④ · 散文单 `DOC-MEM-RESETPEAK-PROSE` 落地）：
 *            **堆侧**记**用户载荷**（不含 64 B 尺寸前缀）⇒ 与 arena 侧**口径不同源**
 *          · **Arena 全域口径**（`XfArena_Stat`）：`used` = **各块 `used`
 *            之和**、`peak` = **全域已用峰值** ⇒ 与 `capacity` **同口径** ⇒
 *            ⇒ **扩块时 `used` 不再下降**（旧口径取 head 单块 ⇒ 扩块瞬间
 *            3648 → 576 ⇒ 多块场景低报 57%~72%）。
 *          · ⚠ **载荷不重复计入宿主字节口径**：载荷字节**已含在**块的宿主
 *            字节里（块记 / 块减）⇒ 再记一次 = **双计** ⇒ 载荷计入的是
 *            **Arena 全域口径**（`used` / `peak`）。
 *------------------------------------------------------------------------------
 *  依赖:   core/mem、core/status、core/diag
 *  导出:   XfMem_SetHost、XfMem_Alloc、XfMem_Free、XfMem_Stats、
 *          XfMem_ResetPeak、XfMemHost_Count、XfArena_* 全族
 *  不变量: Arena 块全部 64 字节对齐；**全域 `used` 单调不减**（`Reset` 时回到
 *          「各块块头之和」—— **不是 0**：载荷必须跳过块头，见 D-01）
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
 *      2026-10-23  rev3  **计量口径三处订正**（D-10 裁定 214 ① · **纯实现内 ·
 *                        ABI 零漂移** —— 公共头 `Mem.h` 一字未动）：
 *                        ① `XfArena_Stat` 的 `used` 改为**全域已用**（各块
 *                          `used` 之和，O(1) 维护于 `usedTotal`）、`peak` 改为
 *                          **全域已用峰值**（跨块累加维护于 `peakUsed`）⇒ ⇒ 与
 *                          `capacity`（各块容量之和）**同口径** ⇒ ⇒ **扩块时
 *                          `used` 不再下降**（旧口径取 head 单块 ⇒ 扩块瞬间
 *                          3648 → 576 ⇒ 多块场景低报 57%~72%）。
 *                        ② `NoteAlloc` 记的字节改为**实际向宿主要到的字节**
 *                          （`HostBytes()` = `RoundUp` 之后）⇒ ⇒ **单次少记量
 *                          归零**（旧口径记请求字节 ⇒ 每次少记 ∈ [0,63] B）。
 *                          ⚠ **rev4 起堆侧改记「用户载荷」**（前缀不计入，裁定
 *                          220 ⑥③）⇒ 见 rev4 ③ ⇒ arena 侧口径**不变**。
 *                        ③ arena **载荷**计入 **Arena 全域口径**（`usedTotal` /
 *                          `peakUsed` ⇒ 非 head 块的载荷不再「看不见」）；
 *                          ⚠ **不**单独记进宿主字节口径 —— 载荷字节已含在块的
 *                          宿主字节里 ⇒ 再记一次 = **双计**（反向风险：峰值虚高）。
 *                        ④ `XfArena_Destroy` 对**对称递减**（块按 `HostBytes(
 *                          b->capacity)` 减、Arena 对象按 `HostBytes(sizeof(
 *                          XfArena))` 减 ⇒ 与 `ArenaGrow` / `XfMem_Alloc` 的
 *                          记账**同源同量**）⇒ ⇒ arena 块字节不再「只进不出」。
 *                        ⚠ **反向风险**：堆级 `liveBytes` 的语义因此**改变**
 *                          （不再是纯累计：arena 部分会随销毁回落）⇒ 公共头
 *                          `Mem.h` 的散文**须按落地后的实现改写**
 *                          （`DOC-MEM-RESETPEAK-PROSE` 单批 · 本单不碰公共面）。
 *                        ⚠ **公共面零变化**（纯实现内）⇒ ABI 零漂移。
 *      2026-10-23  rev4  **堆侧「真·存活字节」**（D-10 裁定 216 ③ · 队列项
 *                        `MEM-SIZED-FREE-IMPL` · **纯实现内 · ABI 零漂移** ——
 *                        公共头 `Mem.h` 一字未动）：
 *                        ① **尺寸前缀**：`XfMem_Alloc` 向宿主要
 *                          `RoundUp(size) + 64` 字节，把**记账字节**写进块首
 *                          64 B 前缀 ⇒ ⇒ `XfMem_Free` 读回前缀 ⇒ ⇒ **对称
 *                          递减** ⇒ ⇒ `liveBytes` 成为**真·存活字节**
 *                          （分配 +、释放 − ⇒ 配对后**归零**）。
 *                        ② **前缀写在 XF 自己的包装层**（`HostAlloc` 之上）⇒
 *                          ⇒ **宿主注入分配器时同样成立**（前缀不依赖宿主）。
 *                        ③ **前缀字节不计入用户口径**（裁定 220 ⑥③）⇒ 堆侧
 *                          记账记**用户载荷**（`RoundUp(size)`）⇒ ⇒
 *                          `liveBytes` 是宿主持有量的**下界**。
 *                        ③b ⚠ **堆侧与 arena 侧口径不同源（如实标注）**：堆侧
 *                          记**用户载荷**、arena 侧记**块宿主字节**（含块头与
 *                          块尾余量）⇒ ⇒ 两侧**各自**与释放侧同源同量抵消（零
 *                          冲突）⇒ ⇒ `liveBytes` 是**混合口径**（归零性质成立
 *                          ⇒ 但**不可**当作「用户数据字节」单一量解释）⇒ ⇒
 *                          公共头散文须按此改写（`DOC-MEM-RESETPEAK-PROSE`）。
 *                        ④ **非块首指针**：`XfMem_Free` 先用**魔数**自证块首
 *                          身份 ⇒ 不匹配 ⇒ 走诊断通道报告 + **按旧语义释放
 *                          调用方给的指针** + **不递减**（尺寸不可知 ⇒ 计数
 *                          宁可偏高、不可失真）⇒ ⇒ ASan 仍能抓到该形态。
 *                        ⑤ `XfArena_Destroy` 释放 arena 对象改走 `XfMem_Free`
 *                          （arena 对象带前缀 ⇒ 直接 `HostFree` 会把**从未向
 *                          宿主要过的地址**交给宿主 ⇒ 堆破坏）。
 *                        ⚠ **公共面零变化**（纯实现内）⇒ ABI 零漂移。
 *============================================================================*/
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

#include <atomic>
#include <cstdint>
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

/// **向宿主要到的字节数**（宿主字节口径的**唯一来源**）：请求字节向上取整到对齐。
///
/// ⚠ **为什么必须先取整再记账**：`DefaultAlloc` 内部向 `malloc` 要的是
///   `RoundUp(size)` ⇒ 若记账记**请求字节** `size`，则**每次少记**
///   `RoundUp(size) − size` ∈ [0, 63] B（实测 `alloc(1)` ⇒ 记 1、实取 64）
///   ⇒ ⇒ 本函数把「**要多少**」与「**记多少**」绑成同一个数 ⇒ 少记量恒为 0。
///
/// ⚠ 宿主注入路径（`XfMem_SetHost`）下，`alloc` 回调收到的也是**取整后**的
///   字节数 ⇒ 契约「**至少** `size` 字节」仍然成立（要得更多 ⇒ 宿主给得更多）。
inline size_t HostBytes(size_t size)
{
    return RoundUp(size);
}

// ── 尺寸前缀（rev4 · D-10 裁定 216 ③ / 队列项 `MEM-SIZED-FREE-IMPL`）────────
//
// ⚠ **为什么需要它**：`XfMem_Free(p)` **不带尺寸** ⇒ 释放时**读不出**当初分配了
//   多少字节 ⇒ ⇒ 堆侧计数只能**只增不减**（累计口径）⇒ ⇒ 「真·存活字节」
//   不可得。方案 B（尺寸前缀）：**分配时把尺寸写进块首前缀**，**释放时读回**
//   ⇒ ⇒ 公共面**零改动**（ABI 零漂移）· 释放调用点**一处不改**。
//
// ⚠ **为什么前缀必须占「整数个对齐单元」**：`XF_ARENA_ALIGN = 64`
//   （`Mem.h:76` 承诺返回指针 64 对齐）⇒ ⇒ 前缀 = 64 ⇒ `base ≡ 0 (mod 64)`
//   ⇒ ⇒ `base + 64 ≡ 0 (mod 64)` ⇒ **不破对齐契约**（前缀取 8 B 会把载荷
//   对齐降为 8 B ⇒ 不可接受）。
constexpr size_t kPrefixBytes = kAlign;   // 64：前缀 = 一个对齐单元

/// 前缀魔数（"XFMEMPRF"）—— 用于自证「**这是** XF 分配的**块首**」
constexpr uint64_t kPrefixMagic = 0x58464D454D505246ull;

/// 前缀字段偏移（**逐字段 `memcpy`** ⇒ 无对齐要求 ⇒ 野指针也不引出 UB）
constexpr size_t kPrefixMagicOff   = 0;
constexpr size_t kPrefixPayloadOff = 8;   ///< 记账字节（用户载荷 · 对齐取整）
constexpr size_t kPrefixUserOff    = 16;  ///< 原始请求字节（诊断用 · 不参与记账）

/// 写前缀（**由 XF 自己写** ⇒ 宿主注入分配器时同样成立）
/// @param[in] base         宿主返回的**块首**。
/// @param[in] payloadBytes 记账字节（用户载荷 · 对齐取整）。
/// @param[in] userBytes    原始请求字节（诊断用）。
void WritePrefix(void* base, size_t payloadBytes, size_t userBytes)
{
    char* p = static_cast<char*>(base);
    const uint64_t magic = kPrefixMagic;
    std::memcpy(p + kPrefixMagicOff, &magic, sizeof(magic));
    std::memcpy(p + kPrefixPayloadOff, &payloadBytes, sizeof(payloadBytes));
    std::memcpy(p + kPrefixUserOff, &userBytes, sizeof(userBytes));
}

/// 读前缀的**记账字节** + 自证块首身份。
/// @param[in]  user         用户指针（= 块首 + `kPrefixBytes`）。
/// @param[out] payloadBytes 前缀里的记账字节（魔数不匹配时**不可信**）。
/// @return 魔数是否匹配（匹配 ⇒ `user` 是 XF 块首）。
///
/// ⚠ **为什么逐字段 `memcpy` 而不是结构体解引用**：`XfMem_Free` 的入参
///   **可能**是野指针（公共头已声明「释放非 XF 分配的指针是未定义行为」）⇒
///   解引用会引入**未对齐访问**（UBSan 会报）⇒ ⇒ `memcpy` 无对齐要求、无 UB。
bool ReadPrefix(const void* user, size_t* payloadBytes)
{
    const char* p = static_cast<const char*>(user) - kPrefixBytes;
    uint64_t magic = 0;
    size_t payload = 0;
    std::memcpy(&magic, p + kPrefixMagicOff, sizeof(magic));
    std::memcpy(&payload, p + kPrefixPayloadOff, sizeof(payload));
    *payloadBytes = payload;
    return magic == kPrefixMagic;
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
    // ⚠ 调用方（`HostAlloc`）传入的**已是** `HostBytes()` 取整后的字节数 ⇒
    //   此处的 `RoundUp` 是**幂等**的（取整后再取整 = 原值）⇒ 保留它是为了让
    //   本函数**自洽**：任何调用方都拿到满足对齐的块。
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

/// 向宿主要一块内存。
/// @param[in] bytes **已取整**的字节数（= `HostBytes(size)`）⇒ **要多少与记
///            多少同数**（记账口径见文件头「计量口径」段）。
void* HostAlloc(size_t bytes)
{
    void* fn = g_hostAlloc.load(std::memory_order_acquire);
    if (fn != nullptr) {
        g_hostAllocCalls.fetch_add(1, std::memory_order_relaxed);
        return reinterpret_cast<XfAllocFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), bytes, kAlign);
    }
    return DefaultAlloc(bytes, kAlign);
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

/// 记一次**分配**（记账口径见文件头「计量口径」段）。
/// @param[in] bytes **记账字节**（两侧口径**不同源** ⇒ 各自与释放侧同量抵消）：
///            · **堆侧**（`XfMem_Alloc`）：**用户载荷字节**（`HostBytes(size)`）
///              ⇒ ★ **前缀的 64 B 不计入**（裁定 220 ⑥③：前缀是 XF 内部开销 ⇒
///              计进「存活字节」会把开销算成用户数据）。
///            · **arena 侧**（`ArenaGrow`）：**块向宿主要到的字节**
///              （`HostBytes(cap)`，含块头与块尾余量）。
///
/// ⚠ **口径**：`allocNums` 记的是**向宿主要内存的次数**；arena **载荷**分配
///   **不经**此路（载荷是从块内切出来的，不向宿主要内存）⇒ 不计入此处。
///   ⇒ ★ **前缀不为另记一次**（裁定 220 ⑥②：否则口径漂移，且与既有
///   `TestSolve.cpp` 的 `allocNums` 差值断言冲突）。
void NoteAlloc(size_t bytes)
{
    const size_t live = g_liveBytes.fetch_add(bytes, std::memory_order_relaxed) + bytes;
    g_allocNums.fetch_add(1, std::memory_order_relaxed);
    // 峰值用 CAS 循环维护，保证单调（见文件头"O(1) 峰值"）。
    size_t peak = g_peakBytes.load(std::memory_order_relaxed);
    while (live > peak &&
           !g_peakBytes.compare_exchange_weak(peak, live, std::memory_order_relaxed)) {
        // CAS 失败时 peak 已被刷新，循环条件用新值重判。
    }
}

/// 释放侧的**对称递减**（与 `NoteAlloc` 对称）。
/// @param[in] bytes **当初记入的同一个数**（同源 ⇒ 恰好抵消）。
///
/// ⚠ **必须防下溢**：`size_t` 的减法下溢会变成天文数字 ⇒ 计数从此**静默失真**
///   （不报错、不崩）⇒ ⇒ 只在「当前计数 ≥ 待减字节」时才减；否则**拒绝递减**
///   （计数宁可偏高，不可失真）并走断言通道报告（**不静默**）。
/// ⚠ 递减**不影响峰值**（峰值是历史高水位，只在 `NoteAlloc` 时前进）。
void NoteFree(size_t bytes)
{
    size_t cur = g_liveBytes.load(std::memory_order_relaxed);
    for (;;) {
        // ⚠ 计数不足只可能源于「记账与释放不对称」的**编程错误**（见文件头
        //   「计量口径」段）⇒ 断言通道报告 + 拒绝递减。
        XF_ASSERT(cur >= bytes, XF_INVALID_DATA);
        if (cur < bytes) {
            return;
        }
        if (g_liveBytes.compare_exchange_weak(cur, cur - bytes,
                                             std::memory_order_relaxed,
                                             std::memory_order_relaxed)) {
            return;
        }
        // CAS 失败 ⇒ `cur` 已被刷新为当前值 ⇒ 循环重判（下溢检查必须重做）。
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
    size_t        usedTotal;  ///< **全域已用**（各块 `used` 之和 · O(1) 维护）
    size_t        peakUsed;   ///< **全域已用峰值**（跨块累加维护）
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
    // ⚠ **溢出防护**：`size + 前缀` 不得回绕（回绕 ⇒ 向宿主要到小块 ⇒ 写前缀越界）
    if (size > (SIZE_MAX - kPrefixBytes)) {
        *out = nullptr;
        return XF_OVERFLOW;
    }
    // ⚠ **要多少 vs 记多少**（rev4）：**记多少 = 用户载荷**（对齐取整），
    //   **要多少 = 用户载荷 + 前缀**（前缀是 XF 内部开销 ⇒ **不计入**用户口径，
    //   裁定 220 ⑥③）⇒ ⇒ 两侧**各自**对称：分配记 `payloadBytes`、释放减**同一
    //   个数**（前缀里的记账字节）⇒ ⇒ `liveBytes` 成为真·存活字节。
    const size_t payloadBytes = HostBytes(size);
    const size_t hostBytes = payloadBytes + kPrefixBytes;
    void* base = HostAlloc(hostBytes);
    if (base == nullptr) {
        *out = nullptr;
        return XF_OOM;
    }
    WritePrefix(base, payloadBytes, size);
    // ⚠ **对齐守卫**（判据 (a)）：宿主契约要求返回 `align` 对齐的块 ⇒ `base` 是
    //   64 对齐 ⇒ 返回指针 `base + 64` **仍** 64 对齐（`Mem.h:76` 的承诺）⇒ ⇒
    //   ⇒ 违约（宿主没给对齐块）即走断言通道报告，**不静默**。
    XF_ASSERT((reinterpret_cast<uintptr_t>(base) % kAlign) == 0u, XF_INVALID_DATA);
    char* user = static_cast<char*>(base) + kPrefixBytes;
    XF_ASSERT((reinterpret_cast<uintptr_t>(user) % kAlign) == 0u, XF_INVALID_DATA);
    NoteAlloc(payloadBytes);
    *out = user;
    return XF_OK;
}

void XfMem_Free(void* p)
{
    if (p == nullptr) {
        return;
    }
    size_t payloadBytes = 0;
    const bool isXfBlock = ReadPrefix(p, &payloadBytes);
    if (!isXfBlock) {
        // ⚠ **不是 XF 块首**（块内偏移指针 / 外来指针）：公共头已声明「释放非 XF
        //   分配的指针是未定义行为」⇒ ⇒ **不递减账本**（尺寸不可知 ⇒ 计数宁可
        //   偏高、不可失真）⇒ ⇒ **按旧语义释放调用方给的指针**（**不是**
        //   `p - 64`：那会把「从未向宿主要过的地址」交给宿主 ⇒ 堆破坏）⇒ ⇒
        //   ⇒ 同时走诊断通道**显式报告**（不静默）⇒ ⇒ ASan 仍能抓到这一形态。
        XfDiag_Report(XF_DIAG_FATAL, XF_SEG_CORE, XF_INVALID_DATA, -1, -1,
                      "XfMem_Free: not an XF block head");
        HostFree(p);
        return;
    }
    // ⚠ **对称递减**（rev4）：前缀里的记账字节 = 分配时记入的**同一个数** ⇒
    //   ⇒ 恰好抵消 ⇒ ⇒ `liveBytes` 成为**真·存活字节**（分配 +、释放 −）。
    NoteFree(payloadBytes);
    // ⚠ **交给宿主的是「块首」**（`base`）—— 宿主分配时返回的就是它 ⇒ 配对不破。
    HostFree(static_cast<char*>(p) - kPrefixBytes);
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
    a->usedTotal = 0;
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
    // ⚠ **要多少 vs 记多少**：向宿主要 `HostBytes(cap)`（取整后）字节 ⇒ 记账
    //   与实取同数（单次少记量归零）。块的**可用容量**仍是 `cap`（宿主给的
    //   字节数 ≥ `cap` ⇒ 载荷判定用 `cap` 不受影响）。
    const size_t hostBytes = HostBytes(cap);
    XfArenaBlock* blk = static_cast<XfArenaBlock*>(HostAlloc(hostBytes));
    if (blk == nullptr) {
        return XF_OOM;
    }
    NoteAlloc(hostBytes);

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

    // ⚠ **全域已用**：新块的块头（`kBlockHeaderPad`）进入全域已用 ⇒ 旧块的
    //   `used` 不变 ⇒ ⇒ **增块后全域已用继续单调不减**（旧口径取 head 单块 ⇒
    //   扩块瞬间 `used` 从 3648 掉到 576）。
    a->usedTotal += kBlockHeaderPad;
    if (a->usedTotal > a->peakUsed) {
        a->peakUsed = a->usedTotal;
    }

    // 增长倍率：块数越多、单块越小，故按已用块数递增放缓。
    const size_t next = static_cast<size_t>(static_cast<double>(cap) * kGrow);
    a->blockBytes = (next > cap) ? next : cap;
    return XF_OK;
}

/// Arena 内部取一块（不增长；不足返回 nullptr）
///
/// ⚠ **计量（rev3 · 裁定 214 ①③）**：本函数是 arena **载荷**的唯一入口 ⇒
///   载荷字节计入 **Arena 全域口径**（`usedTotal` / `peakUsed`）⇒ ⇒ **非 head
///   块的载荷不再「看不见」**（旧口径只报 head 单块 ⇒ 多块场景低报 57%~72%）。
///   ⚠ 载荷**不**单独记进宿主字节口径：载荷是从**块内**切出来的 ⇒ 其字节
///   **已含**在块的宿主字节里（`ArenaGrow` 记 / `XfArena_Destroy` 减）⇒ 再记
///   一次 = **双计**（且会让峰值虚高）⇒ ⇒ 宿主字节口径只记块。
inline void* ArenaTryAlloc(XfArena* a, size_t size)
{
    if (a->head == nullptr) {
        return nullptr;
    }
    const size_t off = RoundUp(a->head->used);
    if (off + size > a->head->capacity) {
        return nullptr;
    }
    // 本次占用的字节 = 新 `used` − 旧 `used`（含对齐填充）⇒ 全域已用同增。
    const size_t delta = (off + size) - a->head->used;
    a->head->used = off + size;
    a->usedTotal += delta;
    a->allocNums += 1;
    if (a->usedTotal > a->peakUsed) {
        a->peakUsed = a->usedTotal;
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
    // ⚠ **全域已用**：每块只剩块头 ⇒ 全域已用 = 块头 × 块数（**不是 0**：载荷
    //   必须跳过块头 ⇒ 块头字节始终被占用 ⇒ 归零会让首个载荷压住块头，D-01
    //   原样复现）。
    arena->usedTotal = static_cast<size_t>(arena->blockNums) * kBlockHeaderPad;
    // ⚠ **峰值纪元重启**：复位后**当前已用**即新纪元的峰值起点 ⇒ ⇒ 恒有
    //   `peak ≥ used`（旧口径复位后 `peak = 0 < used = 64` ⇒ 读数自相矛盾）。
    arena->peakUsed = arena->usedTotal;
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
    // ⚠ **三口径必须同源**（rev3 · 裁定 214 ①）：
    //   `capacity` = 各块容量之和（**全域**）· `used` = **各块 `used` 之和**
    //   （**全域已用**，O(1) 维护于 `usedTotal`）· `peak` = **全域已用峰值**
    //   （跨块累加维护于 `peakUsed`）⇒ ⇒ 扩块时 `used` **不再下降**（旧口径
    //   取 head 单块 ⇒ 扩块瞬间 3648 → 576 ⇒ 多块场景低报 57%~72%）。
    stat->capacity  = capSum;
    stat->used      = arena->usedTotal;
    stat->peak      = arena->peakUsed;
    stat->allocNums = arena->allocNums;
    stat->blockNums = arena->blockNums;
#ifndef NDEBUG
    // ⚠ **自洽守卫**（仅非 release 构型）：O(1) 维护的 `usedTotal` 必须恒等于
    //   各块 `used` 之和 ⇒ 不等 ⇒ 维护逻辑有漏 ⇒ 属**编程错误** ⇒ 走断言
    //   通道（诊断计数可见）⇒ release 不做这次遍历（保持统计 O(1) 的设计意图）。
    size_t usedSum = 0;
    for (const XfArenaBlock* b = arena->first; b != nullptr; b = b->next) {
        usedSum += b->used;
    }
    XF_ASSERT(usedSum == arena->usedTotal, XF_INVALID_DATA);
#endif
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
        // ⚠ **对称递减**（rev3 · 裁定 214 ④）：块的宿主字节在 `ArenaGrow` 记入
        //   ⇒ 释放时**必须**等量减掉 ⇒ 否则 arena 块字节**只进不出**（旧实现
        //   的 `HostFree` 旁路 ⇒ 永不递减）。
        //   ⚠ 递减数与记账数**同源**：`ArenaGrow` 记的是 `HostBytes(cap)` ⇒
        //   此处减 `HostBytes(b->capacity)`（`b->capacity` 是块头里存的可用
        //   容量 ⇒ 取整规则与记账时一致 ⇒ 恰好抵消）。
        //   ⚠ 读 `b->capacity` 必须在 `HostFree(b)` **之前**（块头随块消失）。
        NoteFree(HostBytes(b->capacity));
        HostFree(b);
        b = next;
    }
    // Arena 对象本身由 `XfArena_Create` → `XfMem_Alloc(sizeof(XfArena))` 分配 ⇒
    //   ⇒ 它**带尺寸前缀**（用户指针 = 块首 + 64）⇒ ⇒ **必须**经 `XfMem_Free`
    //   释放（它会读前缀、减账、释放**块首**）⇒ ⇒ ⚠ 直接 `HostFree(arena)` 会把
    //   「用户指针」交给宿主 ⇒ 宿主释放的是**它从未返回过的地址** ⇒ 堆破坏。
    //   ⇒ 递减数与 `XfMem_Alloc` 记入的**同一个数**（`HostBytes(sizeof(XfArena))`
    //   = 用户载荷口径）⇒ 恰好抵消（口径同源）。
    //   ⚠ arena **块**不带前缀（它们由 `HostAlloc` 直接分配、尺寸记在块头里）
    //   ⇒ ⇒ 块仍走 `HostFree`（见上）⇒ ⇒ 两侧口径各自同源、零冲突。
    XfMem_Free(arena);
}

}  // extern "C"
