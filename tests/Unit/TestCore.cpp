/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/TestCore.cpp
 *  模块:   tests / unit / core（L0 契约层）
 *  职责:   Core 层的单元测试：状态码、句柄、内存、诊断、版本对账
 *          （`txt/XF/16_测试与验证方法学.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **每个已发布的公共入口至少一条用例**，且**每条负路径都要覆盖**：
 *      只测 `== XF_OK` 的测试是 XF 门禁明确禁止的形态——负路径（空指针、越界、
 *      悬空句柄、错配结构大小）才是接口契约真正承诺的东西。
 *
 *      **用例即契约的可执行副本**：公共头里的每条 `@retval` 都应在此有对应
 *      断言。反向也要成立——这里断言的行为必须在公共头里有文字承诺。
 *      `tools/abi.py --check` 负责比对二者是否漂移（见 16 篇 §2）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h、xf/mesh/mesh.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件内所有断言均通过；CaseVersionMatchesHeader 是版本事实源
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版
 *============================================================================*/
#include "XF/XF.h"
#include "XF/Mesh/Mesh.h"

#include "Assert.h"   // include 路径已由 tests/CMakeLists.txt 指向 tests/Framework

namespace {

// ── 状态码 ──────────────────────────────────────────────────────────────
void CaseStatus()
{
    XF_ASSERT_EQ(XF_OK, 0);
    XF_ASSERT_EQ(XfStatus_Segment(XF_BAD_PARAM), XF_SEG_CORE);
    XF_ASSERT_EQ(XfStatus_Number(XF_BAD_PARAM), 1);
    XF_ASSERT_EQ(XfStatus_Segment(XF_LINALG_SINGULAR), XF_SEG_LINALG);
    XF_ASSERT_TRUE(XfStatus_Severity(XF_OK) == XF_SEV_NONE);
    XF_ASSERT_TRUE(XfStatus_Severity(XF_NOT_IMPLEMENTED) == XF_SEV_MILD);
    XF_ASSERT_TRUE(XfStatus_Severity(XF_OOM) == XF_SEV_FATAL);
    XF_ASSERT_TRUE(XfStatus_Severity(XF_BAD_PARAM) == XF_SEV_SERIOUS);
    // 未登记码必须按 SERIOUS 处理（见 Status.cpp 文件头）
    XF_ASSERT_TRUE(XfStatus_Severity(static_cast<XfStatus>(0x7FFF0001)) == XF_SEV_SERIOUS);
    // 文本恒非 NULL；未登记码返回哨兵文本而非 NULL
    XF_ASSERT_TRUE(XfStatus_Text(XF_OK) != nullptr);
    XF_ASSERT_TRUE(XfStatus_Text(static_cast<XfStatus>(0x7FFF0001)) != nullptr);
    XF_ASSERT_FALSE(XF_SUCCEEDED(XF_NOT_IMPLEMENTED));  // ⚠ MILD **不是**成功码（00 篇 §8）
    XF_ASSERT_TRUE(XfStatus_Severity(XF_NOT_IMPLEMENTED) == XF_SEV_MILD);  // 但严重级是可忽略
    XF_ASSERT_FALSE(XF_SUCCEEDED(XF_BAD_PARAM));
}

// ── 句柄 ────────────────────────────────────────────────────────────────
void CaseHandle()
{
    XF_ASSERT_EQ(XF_HANDLE_DOMAIN(XF_HANDLE_NULL), 0u);
    XF_ASSERT_EQ(XF_HANDLE_SLOT(XF_HANDLE_NULL), 0u);
    XF_ASSERT_EQ(XF_HANDLE_GEN(XF_HANDLE_NULL), 0u);
    XF_ASSERT_ST(XF_HANDLE_VALID(XF_HANDLE_NULL), XF_BAD_PARAM);   // 约定：空句柄恒非法

    const XfHandle h = XF_MAKE_HANDLE(3, 12, 5);
    XF_ASSERT_EQ(XF_HANDLE_DOMAIN(h), 3u);
    XF_ASSERT_EQ(XF_HANDLE_SLOT(h), 12u);
    XF_ASSERT_EQ(XF_HANDLE_GEN(h), 5u);
    XF_ASSERT_OK(XF_HANDLE_VALID(h));
    XF_ASSERT_TRUE(XfHandle_Text(h) != nullptr);

    // 槽位 0 保留：即便域非零，槽位 0 也必须判非法
    XF_ASSERT_ST(XF_HANDLE_VALID(XF_MAKE_HANDLE(3, 0, 1)), XF_BAD_PARAM);  // 槽位 0 保留
}

// ── 内存与 Arena ────────────────────────────────────────────────────────
void CaseMem()
{
    void* p = nullptr;
    XF_ASSERT_OK(XfMem_Alloc(128, &p));
    XF_ASSERT_TRUE(p != nullptr);
    XfMem_Free(p);

    XF_ASSERT_OK(XfMem_Alloc(0, &p));
    XF_ASSERT_TRUE(p == nullptr);          // 零字节是合法的空块，不是错误

    XfArena* a = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &a));
    XF_ASSERT_TRUE(a != nullptr);
    XF_ASSERT_ST(XfArena_Create(0, &a), XF_BAD_PARAM);   // hintBytes==0 是负路径

    // 对齐：每次分配都必须是 64 字节对齐（ARM/malloc 强制对齐的场景）
    void* q = nullptr;
    XF_ASSERT_OK(XfArena_Alloc(a, 17, &q));
    XF_ASSERT_TRUE(q != nullptr);
    XF_ASSERT_EQ(reinterpret_cast<uintptr_t>(q) % XF_ARENA_ALIGN, 0u);

    XfArenaStat st{};
    XF_ASSERT_OK(XfArena_Stat(a, &st));
    XF_ASSERT_GE(st.used, 17u);
    XF_ASSERT_EQ(st.blockNums, 1u);        // 4 KB 提示 + 17 字节 ⇒ 单块

    XF_ASSERT_OK(XfArena_Reset(a));
    XF_ASSERT_OK(XfArena_Stat(a, &st));
    // ⚠ Reset 后 `used` **不是 0，而是块头起点**（载荷必须跳过块头）。
    //   原期望 0 固化了 D-01 的缺陷：归零会让首个载荷压住块头。
    XF_ASSERT_EQ(st.used, 64u);
    XF_ASSERT_EQ(st.blockNums, 1u);

    XfArena_Destroy(a);
    XfArena_Destroy(nullptr);             // 幂等空操作
}

// ── 诊断 ────────────────────────────────────────────────────────────────
void CaseDiag()
{
    char buf[16];
    XF_ASSERT_EQ(XfDiag_FillText(buf, sizeof(buf), "%d-%s", 42, "ok"), 5);
    XF_ASSERT_ST(std::strcmp(buf, "42-ok"), 0);

    XF_ASSERT_EQ(XfDiag_FillText(buf, sizeof(buf), "%d", 123456789), 9);  // 截断
    XF_ASSERT_EQ(static_cast<int>(std::strlen(buf)), 9);                   // 仍 NUL 收尾
    XF_ASSERT_EQ(XfDiag_FillText(nullptr, 0, "%d", 1), 0);                 // 不崩溃

    XF_ASSERT_OK(XfDiag_Report(XF_DIAG_WARNING, XF_SEG_CORE, 0, -1, -1, "x"));
    XF_ASSERT_ST(XfDiag_Report(XfTest::BadEnum<XfDiagLevel>(99), 0, 0, -1, -1, "x"), XF_BAD_PARAM);  // 非法级别被拒
    XF_ASSERT_ST(XfDiag_Report(XF_DIAG_INFO, XF_SEG_CORE, 0, -1, -1, nullptr), XF_BAD_PARAM);  // 负路径：空文本被拒

    int32_t f = 0, s = 0, w = 0;
    XF_ASSERT_OK(XfDiag_Count(&f, &s, &w));
    XF_ASSERT_GE(w, 1);
    XF_ASSERT_TRUE(XfDiag_Text() != nullptr);
}

// ── 单元族静态表 ────────────────────────────────────────────────────────
void CaseElemInfo()
{
    XfElemInfo info{};
    XF_ASSERT_OK(XfElem_AskInfo(XF_ELEM_HEX8, &info));
    XF_ASSERT_EQ(info.nodeNums, 8);
    XF_ASSERT_EQ(info.dim, 3);
    XF_ASSERT_EQ(info.isSolid, 1);
    XF_ASSERT_ST(std::strcmp(info.name, "HEX8"), 0);

    XF_ASSERT_OK(XfElem_AskInfo(XF_ELEM_SHELL4, &info));
    XF_ASSERT_EQ(info.isShell, 1);
    XF_ASSERT_EQ(info.isSolid, 0);

    // 负路径：越界枚举与空出参都必须被拒
    XF_ASSERT_ST(XfElem_AskInfo(XfTest::BadEnum<XfElemType>(999), &info), XF_BAD_PARAM);
    XF_ASSERT_ST(XfElem_AskInfo(XF_ELEM_TET4, nullptr), XF_BAD_PARAM);
}

// ── 桩期纪律：未实现入口必须返回 XF_NOT_IMPLEMENTED 且不写出参 ──────────
void CaseStubContract()
{
    XfMeshStat ms{};
    ms.nodeNums = 0x5A5A;                  // 哨兵：失败时若被写则断言失败
    XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, &ms), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(ms.nodeNums, 0x5A5A);     // 出参未被触碰
}

// ── 版本对账：头文件宏 == 运行时值 == CMake 注入 ─────────────────────────
void CaseVersionMatchesHeader()
{
    int major = 0, minor = 0, patch = 0;
    XfVersion_Ask(&major, &minor, &patch);
    XF_ASSERT_EQ(major, XF_VERSION_MAJOR);
    XF_ASSERT_EQ(minor, XF_VERSION_MINOR);
    XF_ASSERT_EQ(patch, XF_VERSION_PATCH);
    XF_ASSERT_EQ(XF_ABI_VERSION, (XF_VERSION_MAJOR << 16) | XF_VERSION_MINOR);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · Core 契约层 ===\n");
    CaseStatus();
    CaseHandle();
    CaseMem();
    CaseDiag();
    CaseElemInfo();
    CaseStubContract();
    CaseVersionMatchesHeader();
    XfTest::Report("Unit/Core");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
