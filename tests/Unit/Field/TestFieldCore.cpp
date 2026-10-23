/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Field/TestFieldCore.cpp
 *  模块:   tests / unit / field
 *  职责:   `XfField_Data`（L4 转发到 L0 `XfField_View`）的单元测试：
 *          零拷贝逐位一致 + 负路径 + **同族 7 桩的失败语义不变**
 *          （队列项 `CLEANUP-ORPHAN-DATA-STUB` · 裁定 218 ②）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本测试的锚是「迁正前后行为不变」，不是「功能更强」**：`XfField_Data`
 *      的实现文件从 `src/Field/Data/Field.cpp` 迁到 `src/Field/Field/FieldCore.cpp`
 *      （镜像路径纪律），实现体**逐字未动** ⇒ ⇒ 故本用例断言的是**可观察行为**
 *      （状态码 + 出参 + 指针逐位一致），**不是**内部结构。
 *      ⇒ 这条断言是**迁移型变更**唯一诚实的验收方式：断言内部结构会在迁移
 *        本身合法的时刻误报，断言行为则不会。
 *
 *      **零拷贝必须验到「同一地址」而不是「内容相同」**：本入口是 L2 热路径的
 *      取数器，返回的指针若不是登记时的那个指针，就说明中间多了一次拷贝 ⇒
 *      内存带宽翻倍 ⇒ 性能回归。故断言用**指针相等**（`XF_ASSERT_TRUE`），
 *      不用数值比较。
 *
 *      **同族 7 桩一并锁定**：手写桩 `src/Field/Data/Stub.cpp` 被生成桩
 *      `src/Field/Field/Stub.cpp` 取代后，「恒返回 XF_NOT_IMPLEMENTED 且
 *      **不写出参**」这条失败语义必须**逐入口**仍成立（`00 篇 §8`：绝不
 *      返回伪成功；失败即「无此结果」）。⇒ 故本文件对 7 个入口**逐个**断言
 *      状态码与出参未被写。
 *      ⚠ 本用例锁定的是**当前**契约（这 7 个入口**仍是桩**）⇒ ⇒ 任一入口被
 *        真正实现时**必须**同步改本用例 ⇒ 那时的红灯是**有意的**，不是误报。
 *------------------------------------------------------------------------------
 *  依赖:   xf/field/field.h、xf/core/field.h、xf/core/mem.h、xf/core/handle.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe（测试是串行的）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（`CLEANUP-ORPHAN-DATA-STUB`：`XfField_Data`
 *                        镜像迁正的行为不变锚 + 同族 7 桩的失败语义锚）
 *============================================================================*/
#include "XF/Field/Field.h"
#include "XF/Core/Field.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"

#include "Assert.h"

#include <cstdint>

namespace {

/// 造一个形态合法的场句柄（域 ≥ 1、槽位 ≥ 1；槽位 0 是保留槽）。
XfField MakeField(uint64_t slot)
{
    return XF_MAKE_HANDLE(1u, slot, 1u);
}

/// ① **转发通道**：绑定后取数 ⇒ 指针与登记指针**逐位相同**（零拷贝）。
void CaseDataForwardsToL0View()
{
    double buf[8] = {0.0};
    const XfField h = MakeField(1001u);
    XF_ASSERT_OK(XfField_BindData(h, buf, 8, XF_VALUE_F64));

    const void* got = nullptr;
    XF_ASSERT_OK(XfField_Data(h, &got));
    XF_ASSERT_TRUE(got == static_cast<const void*>(buf));

    // 与 L0 只读视图取到的必须是**同一个地址** ⇒ 转发 ⇒ 全局只有一份真相
    const void* view = nullptr;
    XF_ASSERT_OK(XfField_View(h, &view, nullptr, nullptr));
    XF_ASSERT_TRUE(got == view);

    XfField_UnbindData(h);
}

/// ② 负路径：空句柄 / 形态非法 / 出参为空 / 未绑定。
///
/// ⚠ 状态码与 L0 `XfField_View` **逐条一致** ⇒ 这是「转发」契约的可见面。
void CaseDataNegativePaths()
{
    const void* p = nullptr;

    XF_ASSERT_ST(XfField_Data(XF_HANDLE_NULL, &p), XF_BAD_PARAM);
    // 域 0 / 槽位 0 都是保留值（Handle.h：槽位 0 永不分配给真实对象）
    XF_ASSERT_ST(XfField_Data(XF_MAKE_HANDLE(0u, 5u, 1u), &p), XF_BAD_PARAM);
    XF_ASSERT_ST(XfField_Data(XF_MAKE_HANDLE(1u, 0u, 1u), &p), XF_BAD_PARAM);
    // 出参为空
    XF_ASSERT_ST(XfField_Data(MakeField(1003u), nullptr), XF_BAD_PARAM);
    // 未绑定 ⇒ 悬垂句柄
    XF_ASSERT_ST(XfField_Data(MakeField(1004u), &p), XF_STALE_HANDLE);
}

/// ③ 解绑后取数必须报悬垂；解绑幂等。
void CaseDataAfterUnbind()
{
    double buf[2] = {0.0};
    const XfField h = MakeField(1006u);
    const void* p = nullptr;
    XF_ASSERT_OK(XfField_BindData(h, buf, 2, XF_VALUE_F64));
    XF_ASSERT_OK(XfField_Data(h, &p));
    XfField_UnbindData(h);
    XF_ASSERT_ST(XfField_Data(h, &p), XF_STALE_HANDLE);
    XfField_UnbindData(h);       // 幂等：再解绑不崩、不报错
    XF_ASSERT_ST(XfField_Data(h, &p), XF_STALE_HANDLE);
}

/// ④ 同族 7 桩的失败语义：恒 `XF_NOT_IMPLEMENTED` 且**一个出参都不写**。
///
/// ⚠ 「不写出参」是 XF 的失败通则（`00 篇 §8`）：失败即「无此结果」，
///   写 0 与「结果为空」不可区分 ⇒ 调用方无从分辨。
void CaseStubFailureSemantics()
{
    const XfField h = MakeField(2001u);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfFieldSpec spec{};
    spec.structSize = static_cast<int32_t>(sizeof(XfFieldSpec));

    // XfField_Create：出参场句柄不得被写
    XfField created = MakeField(7777u);
    XF_ASSERT_ST(XfField_Create(arena, &spec, &created), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(created == MakeField(7777u));

    // XfField_AskSpec：出参规格不得被写
    XfFieldSpec asked{};
    asked.structSize = 12345;
    XF_ASSERT_ST(XfField_AskSpec(h, &asked), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(asked.structSize, 12345);

    // XfField_DomainRange：两个出参都不得被写
    int64_t begin = 111;
    int64_t count = 222;
    XF_ASSERT_ST(XfField_DomainRange(h, 0, &begin, &count), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(begin, 111);
    XF_ASSERT_EQ(count, 222);

    // XfField_HaloExchange：无出参
    XF_ASSERT_ST(XfField_HaloExchange(h, nullptr, nullptr), XF_NOT_IMPLEMENTED);

    // XfField_Clone：出参不得被写
    XfField dst = MakeField(8888u);
    XF_ASSERT_ST(XfField_Clone(arena, h, &dst), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(dst == MakeField(8888u));

    // XfField_Norm：出参不得被写（失败即「无此结果」）
    double value = 3.25;
    XF_ASSERT_ST(XfField_Norm(h, 0, &value), XF_NOT_IMPLEMENTED);
    XF_ASSERT_NEAR(value, 3.25, 0.0);

    // XfField_Destroy：void 无操作（桩期无对象可释放）⇒ 调它不许崩
    XfField_Destroy(h);
    XfField_Destroy(XF_HANDLE_NULL);

    XfArena_Destroy(arena);       // void 释放（Mem.h：销毁后内部指针全部失效）
}

/// ⑤ 确定性：同一串绑定/取数/解绑序列，两次跑出的指针**逐位相同**。
void CaseDeterminism()
{
    const void* first = nullptr;
    const void* second = nullptr;
    double buf[3] = {0.0};
    const XfField h = MakeField(3001u);

    XF_ASSERT_OK(XfField_BindData(h, buf, 3, XF_VALUE_F64));
    XF_ASSERT_OK(XfField_Data(h, &first));

    for (int32_t round = 0; round < 2; ++round) {
        XF_ASSERT_OK(XfField_BindData(h, buf, 3, XF_VALUE_F64));
        XF_ASSERT_OK(XfField_Data(h, &second));
        XF_ASSERT_TRUE(second == first);
        XfField_UnbindData(h);
    }
    XfField_UnbindData(h);
}

}  // namespace

int main()
{
    CaseDataForwardsToL0View();
    CaseDataNegativePaths();
    CaseDataAfterUnbind();
    CaseStubFailureSemantics();
    CaseDeterminism();
    XfTest::Report("[Unit/Field/FieldCore]");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
