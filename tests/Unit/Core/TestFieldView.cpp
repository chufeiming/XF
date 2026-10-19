/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   TestFieldView.cpp
 *  模块:   tests / unit / core / field
 *  职责:   L0 场数据段登记表单元测试：绑定/取数/解绑 + 负路径 + 确定性
 *          （`txt/XF/21_架构决策记录.md` ADR-0025）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本测试的重点不是"绑了能取到"，而是"删了还能不能找到"**。
 *      登记表用开放寻址 + **反向移位删除**（不留墓碑），而反向移位是
 *      这类实现里**最容易写错**的地方：搬错一个条目 ⇒ 某些句柄**永久
 *      查不到**，症状是"偶发 XF_STALE_HANDLE"，且只在特定删序下出现。
 *      ⇒ 故专门用 CaseClusterDeletion 造出**大量交错删序**并逐一复验。
 *
 *      **零拷贝是可验证的**：取回的指针必须与登记时的指针**逐位相同**，
 *      不是"内容相同"。
 *
 *      **本测试不依赖 L4**：它直接用 L0 的登记入口造句柄 ⇒ L4 的建场
 *      尚未实现（仍是桩）也不影响本层的可测性。
 *------------------------------------------------------------------------------
 *  依赖:   xf/core/field.h、xf/core/handle.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe（测试是串行的）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-19  rev1  初版（实施 ADR-0025）
 *============================================================================*/
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"

#include "Assert.h"

#include <cstdint>

namespace {

/// 造一个形态合法的句柄（域 ≥ 1、槽位 ≥ 1；槽位 0 是保留槽）。
XfHandle MakeHandle(uint64_t slot)
{
    return XF_MAKE_HANDLE(1u, slot, 1u);
}

/// 绑定后取数：指针/长度/值类型三项都须与登记值**逐位相同**。
void CaseBindAndView()
{
    double buf[8] = {0.0};
    const XfField h = MakeHandle(1001u);
    XF_ASSERT_OK(XfField_BindData(h, buf, 8, XF_VALUE_F64));

    const void* got = nullptr;
    int64_t nums = -1;
    XfValueKind kind = XF_VALUE_F64;
    XF_ASSERT_OK(XfField_View(h, &got, &nums, &kind));
    XF_ASSERT_TRUE(got == static_cast<const void*>(buf));   // 零拷贝：同一地址
    XF_ASSERT_EQ(nums, 8);
    XF_ASSERT_EQ(static_cast<int32_t>(kind), static_cast<int32_t>(XF_VALUE_F64));

    // 出参可空：只要指针就够时，不应强迫调用方准备另外两个变量
    const void* only = nullptr;
    XF_ASSERT_OK(XfField_View(h, &only, nullptr, nullptr));
    XF_ASSERT_TRUE(only == static_cast<const void*>(buf));

    XF_ASSERT_OK(XfField_BindData(h, buf, 8, XF_VALUE_F64));   // 重复登记 = 覆盖
    XfField_UnbindData(h);
}

/// 可写视图：写入必须**真的落到登记的缓冲**里。
void CaseMutableView()
{
    double buf[4] = {0.0, 0.0, 0.0, 0.0};
    const XfField h = MakeHandle(1002u);
    XF_ASSERT_OK(XfField_BindData(h, buf, 4, XF_VALUE_F64));

    void* got = nullptr;
    XF_ASSERT_OK(XfField_ViewMut(h, &got, nullptr, nullptr));
    XF_ASSERT_TRUE(got == static_cast<void*>(buf));
    double* asDouble = static_cast<double*>(got);
    asDouble[2] = 3.5;
    XF_ASSERT_NEAR(buf[2], 3.5, 0.0);          // 写穿到登记的缓冲
    XfField_UnbindData(h);
}

/// 负路径：空句柄 / 形态非法 / 出参为空 / 未绑定。
void CaseNegativePaths()
{
    const void* p = nullptr;
    double buf[2] = {0.0};

    XF_ASSERT_ST(XfField_View(XF_HANDLE_NULL, &p, nullptr, nullptr), XF_BAD_PARAM);
    // 域 0 / 槽位 0 都是保留值（Handle.h：槽位 0 永不分配给真实对象）
    XF_ASSERT_ST(XfField_View(XF_MAKE_HANDLE(0u, 5u, 1u), &p, nullptr, nullptr),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfField_View(XF_MAKE_HANDLE(1u, 0u, 1u), &p, nullptr, nullptr),
                 XF_BAD_PARAM);
    // 出参为空
    XF_ASSERT_ST(XfField_View(MakeHandle(1003u), nullptr, nullptr, nullptr),
                 XF_BAD_PARAM);
    // 未绑定 ⇒ 悬垂句柄
    XF_ASSERT_ST(XfField_View(MakeHandle(1004u), &p, nullptr, nullptr),
                 XF_STALE_HANDLE);
    // 绑定参数非法
    XF_ASSERT_ST(XfField_BindData(MakeHandle(1005u), nullptr, 1, XF_VALUE_F64),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfField_BindData(MakeHandle(1005u), buf, -1, XF_VALUE_F64),
                 XF_BAD_PARAM);
}

/// 解绑后取数必须报悬垂；解绑幂等。
void CaseUnbind()
{
    double buf[2] = {0.0};
    const XfField h = MakeHandle(1006u);
    const void* p = nullptr;
    XF_ASSERT_OK(XfField_BindData(h, buf, 2, XF_VALUE_F64));
    XF_ASSERT_OK(XfField_View(h, &p, nullptr, nullptr));
    XfField_UnbindData(h);
    XF_ASSERT_ST(XfField_View(h, &p, nullptr, nullptr), XF_STALE_HANDLE);
    XfField_UnbindData(h);       // 幂等：再解绑不崩、不报错
    XF_ASSERT_ST(XfField_View(h, &p, nullptr, nullptr), XF_STALE_HANDLE);
}

/// **反向移位删除的正确性**：大量句柄 + 交错删序 + 逐一复验。
///
/// 这一条是本文件的核心：若移位逻辑写错，被搬走的条目会"丢失"
/// ⇒ 表现为随机的 XF_STALE_HANDLE，且与删序强相关。
void CaseClusterDeletion()
{
    constexpr uint64_t kCount = 2000u;
    static double bufs[kCount][2];
    for (uint64_t i = 0; i < kCount; ++i) {
        bufs[i][0] = static_cast<double>(i);
        bufs[i][1] = 0.0;
        XF_ASSERT_OK(XfField_BindData(MakeHandle(2000u + i), bufs[i], 2,
                                      XF_VALUE_F64));
    }
    // 全部可查
    for (uint64_t i = 0; i < kCount; ++i) {
        const void* p = nullptr;
        XF_ASSERT_OK(XfField_View(MakeHandle(2000u + i), &p, nullptr, nullptr));
        XF_ASSERT_TRUE(p == static_cast<const void*>(bufs[i]));
    }
    // 交错删序：每隔三个删一个（含首尾两端）
    for (uint64_t i = 0; i < kCount; i += 3u) {
        XfField_UnbindData(MakeHandle(2000u + i));
    }
    // 删掉的查不到，剩下的**一个都不能丢**
    for (uint64_t i = 0; i < kCount; ++i) {
        const void* p = nullptr;
        const XfStatus st = XfField_View(MakeHandle(2000u + i), &p, nullptr, nullptr);
        if (i % 3u == 0u) {
            XF_ASSERT_ST(st, XF_STALE_HANDLE);
        } else {
            XF_ASSERT_OK(st);
            XF_ASSERT_TRUE(p == static_cast<const void*>(bufs[i]));
        }
    }
    // 清理
    for (uint64_t i = 0; i < kCount; ++i) {
        XfField_UnbindData(MakeHandle(2000u + i));
    }
}

/// 确定性：同一串绑定/取数/解绑序列，两次跑出的结果**完全一致**。
void CaseDeterminism()
{
    for (int32_t round = 0; round < 2; ++round) {
        for (uint64_t i = 0; i < 64u; ++i) {
            static double buf[3] = {0.0};
            XF_ASSERT_OK(XfField_BindData(MakeHandle(3000u + i), buf, 3,
                                          XF_VALUE_F64));
        }
        for (uint64_t i = 0; i < 64u; i += 2u) {
            XfField_UnbindData(MakeHandle(3000u + i));
        }
        for (uint64_t i = 0; i < 64u; ++i) {
            const void* p = nullptr;
            const XfStatus st =
                XfField_View(MakeHandle(3000u + i), &p, nullptr, nullptr);
            if (i % 2u == 0u) {
                XF_ASSERT_ST(st, XF_STALE_HANDLE);
            } else {
                XF_ASSERT_OK(st);
            }
        }
        for (uint64_t i = 0; i < 64u; ++i) {
            XfField_UnbindData(MakeHandle(3000u + i));
        }
    }
}

/// 表满：容量用尽后必须报 XF_OOM，**不得**静默覆盖既有登记。
///
/// ⚠ 放在最后：本用例会把登记表填满，须在末尾全部解绑复原。
void CaseTableFull()
{
    static double buf[1] = {0.0};
    // 先解绑可能残留的登记（前面的用例已清理，此处只作保险）
    for (uint64_t i = 0; i < 4096u; ++i) {
        XfField_UnbindData(MakeHandle(10000u + i));
    }
    for (uint64_t i = 0; i < 4096u; ++i) {
        XF_ASSERT_OK(XfField_BindData(MakeHandle(10000u + i), buf, 1,
                                      XF_VALUE_F64));
    }
    // 第 4097 条必须报 OOM
    XF_ASSERT_ST(XfField_BindData(MakeHandle(99999u), buf, 1, XF_VALUE_F64),
                 XF_OOM);
    // 既有登记未被破坏
    const void* p = nullptr;
    XF_ASSERT_OK(XfField_View(MakeHandle(10000u), &p, nullptr, nullptr));
    XF_ASSERT_TRUE(p == static_cast<const void*>(buf));
    // 复原
    for (uint64_t i = 0; i < 4096u; ++i) {
        XfField_UnbindData(MakeHandle(10000u + i));
    }
    // 复原后又能绑定
    XF_ASSERT_OK(XfField_BindData(MakeHandle(99999u), buf, 1, XF_VALUE_F64));
    XfField_UnbindData(MakeHandle(99999u));
}

}  // namespace

int main()
{
    CaseBindAndView();
    CaseMutableView();
    CaseNegativePaths();
    CaseUnbind();
    CaseClusterDeletion();
    CaseDeterminism();
    CaseTableFull();
    XfTest::Report("[Unit/Core/FieldView]");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
