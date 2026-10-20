/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Field.cpp
 *  模块:   core（L0 底座） / field（场数据段的句柄解析）
 *  职责:   实现 Core/Field.h 的 4 个入口：句柄 → 裸数据段的解析
 *          （只读视图 / 可写视图）与绑定登记
 *          （`txt/XF/21_架构决策记录.md` ADR-0025）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **L0 为什么需要一个「登记表」**：`XfField` 是不透明句柄
 *      （域 | 槽位 | 世代），L0 没有实体注册表 ⇒ 光把句柄类型下移并不够，
 *      还得有「句柄 → 数据段」的映射（ADR-0025 的补充事实第 4 条）。
 *      本文件是那个映射的**唯一**实现：L4 在建场时登记、销场时注销。
 *
 *      **固定容量 + 开放寻址，不做动态扩容**：
 *      ① 登记表是**全局**状态，生命周期长于任何 Arena ⇒ 不能挂在 Arena 上；
 *      ② 一旦允许扩容，就要处理「扩容瞬间的并发读」——读者手里的槽位指针
 *         可能已经搬家。固定容量把这类问题**一次性消掉**：槽位永不搬家，
 *         读者在锁内把内容**拷出来**再写出参，锁外不碰表。
 *      ③ 代价：登记表满 ⇒ XF_OOM。容量取 4096 条（约 128 KiB 静态），
 *         相对 XF 动辄 GB 级的模型内存可忽略；真到 4096 个**同时存活**的场
 *         时，调用方应改为分批处理。
 *
 *      **删除用「反向移位」而不是墓碑**：开放寻址的墓碑会在反复
 *      建场/销场后堆积，把表填满却一个活对象都没有。反向移位（把探测簇里
 *      「理想位置已经落在删除点之前」的条目搬回来）让删除后**不留空洞**，
 *      探测链永不断裂。代价是删除是 O(簇长)，而簇在实践中极短。
 *
 *      **锁用自旋而非互斥量**：临界区只有一次哈希与几次拷贝（几十纳秒），
 *      互斥量的内核态切换反而是主要成本。`Diag.cpp` / `Mem.cpp` 的
 *      `std::atomic` 用法是同一层的一贯风格。
 *
 *      **不变量**：同一句柄至多一条登记；解绑后再取数返回 XF_STALE_HANDLE；
 *      视图指针与登记时的指针逐位相同（零拷贝）。
 *------------------------------------------------------------------------------
 *  依赖:   core/field、core/handle、core/entity
 *  导出:   XfField_View、XfField_ViewMut、XfField_BindData、XfField_UnbindData
 *  不变量: 同一句柄的绑定至多一条；解绑后再取数返回 XF_STALE_HANDLE；
 *          视图指针与登记时的指针逐位相同
 *  线程:   全部入口线程安全（自旋锁保护登记表）；取数在锁内拷值、锁外写出参
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  初版（实施 ADR-0025）
 *============================================================================*/
#include "XF/Core/Field.h"

#include <atomic>
#include <thread>

namespace {

/// 登记表容量（2 的幂，便于用位与取模）。
constexpr int32_t kCap = 4096;
constexpr uint64_t kMask = static_cast<uint64_t>(kCap) - 1u;

/// 槽位键：0 = 空槽；1 = 已删除（墓碑）。
/// ⚠ 合法句柄的域 ≥ 1、槽位 ≥ 1 ⇒ 句柄值 ≥ 1<<44 ⇒ 0 与 1 都不可能是
///   真实句柄，可安全用作哨兵。
constexpr XfHandle kEmpty = 0u;
constexpr XfHandle kTomb   = 1u;

/// 一条登记。
struct Entry {
    XfHandle   key;    ///< 句柄；kEmpty = 空槽，kTomb = 墓碑
    void*      data;   ///< 数据段首地址
    int64_t    nums;   ///< 元素个数
    XfValueKind kind;  ///< 值类型
};

/// 全局登记表。**静态存储、无动态分配**——理由见文件头。
Entry g_table[kCap];

/// 登记表自旋锁。临界区极短（见文件头），自旋优于互斥量。
std::atomic_flag g_lock{};

/// 取锁（自旋 + 让出）。@return 获得锁。
void Lock()
{
    while (g_lock.test_and_set(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
}

/// 放锁。
void Unlock()
{
    g_lock.clear(std::memory_order_release);
}

/// 句柄散列（splitmix64 终结器）。
/// ⚠ 句柄的**低位是世代号、中位是槽位** ⇒ 直接取低位会拿到同一槽位的
///   不同世代挤在一起（世代号只 8 位，散列质量极差）。故先做一次
///   乘法混合再取高半部。
uint64_t Hash(XfHandle h)
{
    uint64_t x = static_cast<uint64_t>(h);
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return x;
}

/// 查一条登记（**调用方须已持锁**）。
/// @return 命中返回槽位下标；未命中返回 -1。
int64_t FindLocked(XfHandle h)
{
    uint64_t idx = Hash(h) & kMask;
    for (uint64_t step = 0; step < kCap; ++step) {
        const Entry& e = g_table[idx];
        if (e.key == kEmpty) {
            return -1;            // 空槽 ⇒ 探测链到此为止
        }
        if (e.key == h) {
            return static_cast<int64_t>(idx);
        }
        idx = (idx + 1u) & kMask;
    }
    return -1;
}

/// 插入/覆盖一条登记（**调用方须已持锁**）。
/// @return 成功返回 XF_OK；表满返回 XF_OOM。
XfStatus InsertLocked(XfHandle h, void* data, int64_t nums, XfValueKind kind)
{
    uint64_t idx = Hash(h) & kMask;
    int64_t firstFree = -1;
    for (uint64_t step = 0; step < kCap; ++step) {
        Entry& e = g_table[idx];
        if (e.key == h) {
            e.data = data;
            e.nums = nums;
            e.kind = kind;
            return XF_OK;         // 覆盖既有登记
        }
        if (e.key == kEmpty) {
            if (firstFree < 0) {
                firstFree = static_cast<int64_t>(idx);
            }
            break;                // 探测链终止
        }
        if (e.key == kTomb && firstFree < 0) {
            firstFree = static_cast<int64_t>(idx);
        }
        idx = (idx + 1u) & kMask;
    }
    if (firstFree < 0) {
        return XF_OOM;            // 表满（活对象与墓碑合计占满）
    }
    Entry& slot = g_table[static_cast<uint64_t>(firstFree)];
    slot.key = h;
    slot.data = data;
    slot.nums = nums;
    slot.kind = kind;
    return XF_OK;
}

/// 删除一条登记并**修复探测链**（**调用方须已持锁**）。
///
/// 开放寻址的删除有两种做法：留墓碑（探测链不断，但墓碑会堆积），
/// 或反向移位（不留空洞，代价是搬动少量条目）。这里选后者：
/// 反复建场/销场是 XF 的常态（每分析步一批场），
/// 墓碑堆积会让表"满"却几乎无活对象。
void RemoveLocked(XfHandle h)
{
    // ① 先定位：未命中就**什么都不做**（不得误删探测链上的邻居）。
    uint64_t idx = Hash(h) & kMask;
    bool found = false;
    for (uint64_t step = 0; step < kCap; ++step) {
        const Entry& e = g_table[idx];
        if (e.key == kEmpty) {
            return;                // 探测链终止 ⇒ 未命中
        }
        if (e.key == h) {
            found = true;
            break;
        }
        idx = (idx + 1u) & kMask;
    }
    if (!found) {
        return;
    }

    // ② 反向移位：把探测簇里「理想位置已落在被删点之前」的条目搬回空洞，
    //    使删除后**不留墓碑**、探测链永不断裂。
    //
    // ⚠ `scan` 必须**独立于 hole 前进**：若每次从 hole 重算 scan，
    //   遇到「不可搬」的条目就会原地打转 ⇒ 探测链根本没走完 ⇒
    //   空洞后面的条目永远不会被搬回 ⇒ 那些句柄**永久查不到**
    //   （症状：随机的 XF_STALE_HANDLE，且与删序强相关）。
    uint64_t hole = idx;
    g_table[hole].key = kEmpty;
    g_table[hole].data = nullptr;
    uint64_t scan = hole;
    for (uint64_t step = 0; step < kCap; ++step) {
        scan = (scan + 1u) & kMask;
        Entry& cand = g_table[scan];
        if (cand.key == kEmpty) {
            return;                // 簇已到头 ⇒ 探测链闭合
        }
        const uint64_t ideal = Hash(cand.key) & kMask;
        const uint64_t distIdeal = (ideal - hole) & kMask;
        const uint64_t distScan = (scan - hole) & kMask;
        // 理想位置落在 (hole, scan] 之内 ⇒ 该条目不能搬到 hole（会破坏查找）
        if (distIdeal != 0u && distIdeal <= distScan) {
            continue;             // 不可搬 ⇒ 继续看下一个候选
        }
        g_table[hole] = cand;
        g_table[scan].key = kEmpty;
        g_table[scan].data = nullptr;
        hole = scan;
    }
}

}  // namespace

extern "C" {

XfStatus XfField_View(XfField field, const void** data, int64_t* nums,
                       XfValueKind* valueKind)
{
    if (data == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(field) != XF_OK) {
        return XF_BAD_PARAM;
    }
    void*      buf = nullptr;
    int64_t    cnt = 0;
    XfValueKind kind = XF_VALUE_F64;
    Lock();
    const int64_t idx = FindLocked(field);
    if (idx >= 0) {
        const Entry& e = g_table[static_cast<uint64_t>(idx)];
        buf = e.data;
        cnt = e.nums;
        kind = e.kind;
    }
    Unlock();
    if (idx < 0) {
        return XF_STALE_HANDLE;    // 未绑定 / 已注销
    }
    *data = buf;
    if (nums != nullptr) {
        *nums = cnt;
    }
    if (valueKind != nullptr) {
        *valueKind = kind;
    }
    return XF_OK;
}

XfStatus XfField_ViewMut(XfField field, void** data, int64_t* nums,
                          XfValueKind* valueKind)
{
    if (data == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(field) != XF_OK) {
        return XF_BAD_PARAM;
    }
    void*      buf = nullptr;
    int64_t    cnt = 0;
    XfValueKind kind = XF_VALUE_F64;
    Lock();
    const int64_t idx = FindLocked(field);
    if (idx >= 0) {
        const Entry& e = g_table[static_cast<uint64_t>(idx)];
        buf = e.data;
        cnt = e.nums;
        kind = e.kind;
    }
    Unlock();
    if (idx < 0) {
        return XF_STALE_HANDLE;
    }
    *data = buf;
    if (nums != nullptr) {
        *nums = cnt;
    }
    if (valueKind != nullptr) {
        *valueKind = kind;
    }
    return XF_OK;
}

XfStatus XfField_BindData(XfField field, void* data, int64_t nums,
                           XfValueKind valueKind)
{
    if (data == nullptr || nums < 0) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(field) != XF_OK) {
        return XF_BAD_PARAM;
    }
    Lock();
    const XfStatus st = InsertLocked(field, data, nums, valueKind);
    Unlock();
    return st;
}

void XfField_UnbindData(XfField field)
{
    if (XF_HANDLE_VALID(field) != XF_OK) {
        return;                    // 未绑定 / 形态非法 ⇒ 无操作（幂等）
    }
    Lock();
    RemoveLocked(field);
    Unlock();
}

}  // extern "C"
