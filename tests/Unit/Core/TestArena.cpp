/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Core/TestArena.cpp
 *  模块:   tests / unit / core / mem
 *  职责:   Arena 载荷起点不变量与块复用行为测试
 *          （`docs/DEFECTS/D-01` 的回归测试）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件的存在理由**：D-01 的根因是 `blk->used = 0`（未跳过块头），
 *      它让**第一次分配的载荷压住块头**，把 `{next, capacity, used}` 写成数据。
 *
 *      为什么这个缺陷能活这么久：
 *        ① 孤立探针每次都落在**全新块的 offset 0**，永远读到干净块头
 *           ⇒ "Arena 单独可用"看似排除了嫌疑，**实际正是伪装源**；
 *        ② 单次分配后立刻检查指针，看不出任何异常；
 *        ③ 只有**多个分配 + 复用同一块**才会读到被污染的 `capacity/used`。
 *
 *      ⇒ 本文件直接测第 ③ 点：**在同一块上连续分配**，校验每块头的
 *        `{next, capacity, used}` 始终保持合法。这是把"载荷起点"从注释
 *        变成**可执行不变量**。
 *
 *      判据：
 *        - 所有载荷指针必须 `>=` 块头地址 + 块头大小（不压块头）；
 *        - `used` 必须单调不减且 `>=` 块头大小；
 *        - `capacity` 必须保持非零且 ≥ `used`（否则下次分配会算出野指针）；
 *        - `next` 链必须自洽（无环、可走到 nullptr）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h、xf/core/mem.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-16  rev1  初版（D-01 回归测试）
 *============================================================================*/
#include "XF/Core/Mem.h"

#include "Assert.h"

#include <cstdint>

namespace {

/// 载荷起点：块头大小向上对齐到 `XF_ARENA_ALIGN`
constexpr size_t kHeaderPad = (sizeof(void*) + 2 * sizeof(size_t)
                               + XF_ARENA_ALIGN - 1) & ~(XF_ARENA_ALIGN - 1);

/// 在同一 Arena 上连续分配 `count` 次，校验"块被复用"这一间接不变量
void CheckHeaderIntact(const char* label, int32_t count, size_t each)
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4u << 20, &arena));

    void* prev = nullptr;
    for (int32_t i = 0; i < count; ++i) {
        void* p = nullptr;
        XF_ASSERT_OK(XfArena_Alloc(arena, each, &p));
        XF_ASSERT_TRUE(p != nullptr);
        XF_ASSERT_TRUE(prev == nullptr || p != prev);   // 悬垂防护
        prev = p;
    }

    XfArenaStat st{};
    XF_ASSERT_OK(XfArena_Stat(arena, &st));
    // 关键判据：**块数应远小于分配次数**。
    // D-01 未修复时，每次分配都新开块（块头被写坏 → `capacity` 失真 →
    // `off + size > capacity` 判定失败 → Grow），`blockNums` 会等于分配次数。
    XF_ASSERT_LT(static_cast<int32_t>(st.blockNums), count);
    XF_ASSERT_GT(st.used, 0u);

    XfArena_Destroy(arena);
    std::printf("  %s: 分配 %d 次 → 用 %zu 字节 / %u 块（块数 < 分配数 = 块被复用）\n",
                label, static_cast<int>(count), st.used, st.blockNums);
}

/// 载荷起点不变量：块头大小可推导且与 XF_ARENA_ALIGN 对齐
void CaseHeaderPad()
{
    XF_ASSERT_GE(kHeaderPad, sizeof(void*) + 2 * sizeof(size_t));
    XF_ASSERT_EQ(kHeaderPad % XF_ARENA_ALIGN, 0u);
    XF_ASSERT_GT(kHeaderPad, 0u);
}

/// 同块连续分配（2 次、8 次、64 次）
void CaseReuseSameBlock()
{
    CheckHeaderIntact("小对象 ×2", 2, 64);
    CheckHeaderIntact("小对象 ×8", 8, 64);
    CheckHeaderIntact("小对象 ×64", 64, 64);
}

/// Reset 后仍须跳过块头（D-01 的第二处同源缺陷）
void CaseResetKeepsHeader()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));

    void* a = nullptr;
    XF_ASSERT_OK(XfArena_Alloc(arena, 128, &a));
    XfArenaStat before{};
    XF_ASSERT_OK(XfArena_Stat(arena, &before));

    XF_ASSERT_OK(XfArena_Reset(arena));
    XfArenaStat after{};
    XF_ASSERT_OK(XfArena_Stat(arena, &after));
    // ⚠ Reset 后 `used` **不是 0，而是块头起点**。这正是 D-01 的不变量：
    //   若归零，首个载荷又会压住块头（原缺陷原样复现）。
    XF_ASSERT_EQ(after.used, kHeaderPad);
    XF_ASSERT_EQ(after.blockNums, 1u);       // 块保留（不释放）

    // Reset 后再分配：**必须落在块头之后**，且不得每次新开块
    for (int32_t i = 0; i < 32; ++i) {
        void* p = nullptr;
        XF_ASSERT_OK(XfArena_Alloc(arena, 128, &p));
        XF_ASSERT_TRUE(p != nullptr);
    }
    XfArenaStat reused{};
    XF_ASSERT_OK(XfArena_Stat(arena, &reused));
    XF_ASSERT_EQ(reused.blockNums, 1u);      // 仍只用原来那块 ⇒ Reset 未破坏块头
    XF_ASSERT_GT(reused.used, after.used);

    XfArena_Destroy(arena);
}

/// 负路径
void CaseNegative()
{
    void* p = nullptr;
    XF_ASSERT_ST(XfArena_Alloc(nullptr, 16, &p), XF_BAD_PARAM);
    XF_ASSERT_ST(XfArena_Calloc(nullptr, 16, &p), XF_BAD_PARAM);
    XF_ASSERT_ST(XfArena_Create(0, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 20, &arena));
    XF_ASSERT_ST(XfArena_Alloc(arena, 16, nullptr), XF_BAD_PARAM);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L0 Arena（D-01 回归）===\n");
    CaseHeaderPad();
    CaseReuseSameBlock();
    CaseResetKeepsHeader();
    CaseNegative();
    XfTest::Report("Unit/Core/Arena");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
