/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/TestCore.cpp
 *  模块:   tests / unit / core（L0 契约层）
 *  职责:   Core 层的单元测试：状态码、状态码文本登记完整性、句柄、内存、
 *          诊断、版本对账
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
 *  不变量: 本文件内所有断言均通过；CaseVersionMatchesHeader + CaseVersionMatchesCMake
 *          共同构成**版本三腿对账**（头宏 ⇄ 运行时查询 ⇄ CMake 声明）
 *  线程:   non-thread-safe（串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版
 *      2026-10-20  rev2  新增 `CaseStatusText`：遍历**全部**已定义状态码，
 *                        断言 `XfStatus_Text` 逐条返回非空且非哨兵文本
 *                        （此前 31 个码漏登记，运行期打印「XF_UNKNOWN」）
 *      2026-10-20  rev3  补 SOLVER 段新增 2 码（`XF_SOLVER_NO_STEP` = 6 /
 *                        `XF_SOLVER_COSI_MODEL_FAIL` = 7）的**登记与逐码文本断言**：
 *                        ① `kAllStatus` 表补 2 条（计数 59 → 61）② 新增
 *                        `CaseSolverNewCodeText`：逐码断言文本 ≠ 哨兵且**逐字**
 *                        等于期望文本（与 `Status.cpp` 映射表逐字一致）
 *      2026-10-23  rev4  `CaseStubContract` 的**桩期断言前提失效** ⇒ 订正
 *                        （裁定 228 ① · 随 `S2-MESH-CORE-IMPL` 落地）：
 *                        ① `XfMesh_Stats` 由桩转真实实现 ⇒ 期望值由
 *                        `XF_NOT_IMPLEMENTED` 改为 **`XF_BAD_PARAM`**（依
 *                        `include/XF/Mesh/Mesh.h:233` 的冻结承诺）② 增补
 *                        「出参为 NULL 也被拒」负路径 ③ **桩期纪律改挂**到至今
 *                        仍是桩的 `XfMesh_AskFaceAdjacency`，并**加严**为
 *                        「两个指针出参**身份不变**」（原断言只查值型出参）
 *      2026-10-24  rev5  **补上版本对账的第三腿**（队列项
 *                        `GATE-VERSION-TRIPLE-CHECK`）：新增
 *                        `CaseVersionMatchesCMake` —— 断言 **CMake 侧声明的版本**
 *                        （`project(XF VERSION ...)` 的 `PROJECT_VERSION_*`，由根
 *                        `CMakeLists.txt` 注入）== **公共头宏** `XF_VERSION_*`。
 *                        ⇒ 此前只断言「运行时值 == 头宏」**两腿** ⇒ CMake 侧漂移
 *                        （**实测**：头宏 0.2.0 / CMake 0.1.0）**无任何门禁发现**。
 *                        ⚠ 该断言**带阳性对照**（故意把 CMake 侧改错 ⇒ 判红）
 *============================================================================*/
#include "XF/XF.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Elem/Eval.h"   // XF_ELEM_GEOM_MISMATCH（L5 段序号 4，已归档进 Core/Status.h）

#include "Assert.h"   // include 路径已由 tests/CMakeLists.txt 指向 tests/Framework

// ⚠ **第三腿的编译期前提**：CMake 必须把**它自己声明的版本**注入进来。
//   缺了就**编译期报错**（不是运行期静默跳过）——「静默跳过」= 断言恒真
//   = 第三腿根本没被断言，那比没有这条断言更坏（它会假装门禁已覆盖）。
#ifndef XF_CMAKE_VERSION_MAJOR
#error "XF_CMAKE_VERSION_MAJOR 未定义：版本第三腿断言要求根 CMakeLists.txt 注入 CMake 侧声明的版本（PROJECT_VERSION_*）"
#endif
#ifndef XF_CMAKE_VERSION_MINOR
#error "XF_CMAKE_VERSION_MINOR 未定义：同上"
#endif
#ifndef XF_CMAKE_VERSION_PATCH
#error "XF_CMAKE_VERSION_PATCH 未定义：同上"
#endif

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

// ── 状态码文本登记完整性（防「已定义却打印 XF_UNKNOWN」复发）──────────────

/// 一个已发布状态码的登记条目。
///
/// ⚠ **本表就是「公共头已定义的码」的人工对账清单**：`code` 必须引用公共头
///   的宏（**不得手写数值**），而 `segment`/`number` 把该宏的**段号与段内
///   序号**显式写出来——两处都写，抄错宏才能当场暴露。
///   **新增码须三处同步**：① 公共头定义 ② `src/Core/Service/Status.cpp` 的
///   `XfStatus_Text` 登记 ③ 本表。漏 ② ⇒ 运行期一律打印「XF_UNKNOWN」；
///   漏 ③ ⇒ 本用例失去覆盖（故表规模另有计数断言兜底）。
struct StatusEntry {
    const char* name;     ///< 码名（失败时用于定位）
    XfStatus    code;     ///< 码值（引用公共头宏）
    int32_t     segment;  ///< 期望模块段（XF_SEG_*）
    int32_t     number;   ///< 期望段内序号
};

/// 全部已发布的**错误**码（XF_OK 不在内：它的文本合法地为空串）。
/// ⚠ 计数 61 = `Core/Status.h` 的 61 个**失败码**（不含 `XF_OK`——它的文本合法
///   地为空串；含 `XF_ELEM_GEOM_MISMATCH`——已归档进登记表，`Elem/Eval.h` 只是
///   兼容副本）。**新增码时须同步本计数**。
const StatusEntry kAllStatus[] = {
    // ── Core 段（L0 底座）────────────────────────────────────────────────
    {"XF_BAD_PARAM",        XF_BAD_PARAM,        XF_SEG_CORE, 1},
    {"XF_OOM",              XF_OOM,              XF_SEG_CORE, 2},
    {"XF_STALE_HANDLE",     XF_STALE_HANDLE,     XF_SEG_CORE, 3},
    {"XF_WRONG_DOMAIN",     XF_WRONG_DOMAIN,     XF_SEG_CORE, 4},
    {"XF_NOT_IMPLEMENTED",  XF_NOT_IMPLEMENTED,  XF_SEG_CORE, 5},
    {"XF_OVERFLOW",         XF_OVERFLOW,         XF_SEG_CORE, 6},
    {"XF_INVALID_DATA",     XF_INVALID_DATA,     XF_SEG_CORE, 7},
    {"XF_IO_NO_STREAM",     XF_IO_NO_STREAM,     XF_SEG_CORE, 8},
    // ── Math 段（L1）────────────────────────────────────────────────────
    {"XF_MATH_SINGULAR",    XF_MATH_SINGULAR,    XF_SEG_MATH, 1},
    {"XF_MATH_NO_CONVERGE", XF_MATH_NO_CONVERGE, XF_SEG_MATH, 2},
    {"XF_MATH_DOMAIN",      XF_MATH_DOMAIN,      XF_SEG_MATH, 3},
    // ── Linalg 段（L2）──────────────────────────────────────────────────
    {"XF_LINALG_SINGULAR",      XF_LINALG_SINGULAR,      XF_SEG_LINALG, 1},
    {"XF_LINALG_NO_CONVERGE",   XF_LINALG_NO_CONVERGE,   XF_SEG_LINALG, 2},
    {"XF_LINALG_ILL_COND",      XF_LINALG_ILL_COND,      XF_SEG_LINALG, 3},
    {"XF_LINALG_SHAPE",         XF_LINALG_SHAPE,         XF_SEG_LINALG, 4},
    {"XF_LINALG_ORDER_REJECT",  XF_LINALG_ORDER_REJECT,  XF_SEG_LINALG, 5},
    {"XF_LINALG_FILL_EXCEED",   XF_LINALG_FILL_EXCEED,   XF_SEG_LINALG, 6},
    {"XF_LINALG_PRECOND_APPLIC", XF_LINALG_PRECOND_APPLIC, XF_SEG_LINALG, 7},
    {"XF_LINALG_NO_BACKEND",    XF_LINALG_NO_BACKEND,    XF_SEG_LINALG, 8},
    {"XF_LINALG_BACKEND_CAP",   XF_LINALG_BACKEND_CAP,   XF_SEG_LINALG, 9},
    {"XF_LINALG_EIGEN_REALITY", XF_LINALG_EIGEN_REALITY, XF_SEG_LINALG, 10},
    {"XF_LINALG_EIGEN_BASIS",   XF_LINALG_EIGEN_BASIS,   XF_SEG_LINALG, 11},
    // ── Mesh 段（L3）────────────────────────────────────────────────────
    {"XF_MESH_NOT_FOUND",      XF_MESH_NOT_FOUND,      XF_SEG_MESH, 1},
    {"XF_MESH_DUPLICATE",      XF_MESH_DUPLICATE,      XF_SEG_MESH, 2},
    {"XF_MESH_DEGENERATE",     XF_MESH_DEGENERATE,     XF_SEG_MESH, 3},
    {"XF_MESH_NON_MANIFOLD",   XF_MESH_NON_MANIFOLD,   XF_SEG_MESH, 4},
    {"XF_MESH_NOT_PARTITIONED", XF_MESH_NOT_PARTITIONED, XF_SEG_MESH, 5},
    {"XF_MESH_DOF_MISMATCH",   XF_MESH_DOF_MISMATCH,   XF_SEG_MESH, 6},
    {"XF_MESH_NOT_SEWN",       XF_MESH_NOT_SEWN,       XF_SEG_MESH, 7},
    {"XF_MESH_NOT_CONFORMING", XF_MESH_NOT_CONFORMING, XF_SEG_MESH, 8},
    {"XF_MESH_BAD_ORIENTATION", XF_MESH_BAD_ORIENTATION, XF_SEG_MESH, 9},
    {"XF_MESH_SYMMETRY_BROKEN", XF_MESH_SYMMETRY_BROKEN, XF_SEG_MESH, 10},
    // ── Field 段（L4）───────────────────────────────────────────────────
    {"XF_FIELD_PERM_NOT_BIJECTIVE", XF_FIELD_PERM_NOT_BIJECTIVE, XF_SEG_FIELD, 1},
    {"XF_FIELD_PERM_VERIFY_FAILED",  XF_FIELD_PERM_VERIFY_FAILED,  XF_SEG_FIELD, 2},
    {"XF_FIELD_SUBSET_INVALID",      XF_FIELD_SUBSET_INVALID,      XF_SEG_FIELD, 3},
    {"XF_FIELD_RANK_MISMATCH",       XF_FIELD_RANK_MISMATCH,       XF_SEG_FIELD, 4},
    {"XF_FIELD_DOFMAP_STALE",        XF_FIELD_DOFMAP_STALE,        XF_SEG_FIELD, 5},
    {"XF_FIELD_WEIGHT_ROW",          XF_FIELD_WEIGHT_ROW,          XF_SEG_FIELD, 6},
    // ── Elem 段（L5）────────────────────────────────────────────────────
    {"XF_ELEM_TYPE_MISMATCH", XF_ELEM_TYPE_MISMATCH, XF_SEG_ELEM, 1},
    {"XF_ELEM_JACOBIAN",      XF_ELEM_JACOBIAN,      XF_SEG_ELEM, 2},
    {"XF_ELEM_NOT_SUPPORTED", XF_ELEM_NOT_SUPPORTED, XF_SEG_ELEM, 3},
    {"XF_ELEM_GEOM_MISMATCH", XF_ELEM_GEOM_MISMATCH, XF_SEG_ELEM, 4},
    // ── Material 段（L6）────────────────────────────────────────────────
    {"XF_MATL_STATE_INVALID", XF_MATL_STATE_INVALID, XF_SEG_MATERIAL, 1},
    {"XF_MATL_YIELD",         XF_MATL_YIELD,         XF_SEG_MATERIAL, 2},
    // ── Form 段（L7：约束与接触）────────────────────────────────────────
    {"XF_CONSTRAINT_RANK_DEFICIENT", XF_CONSTRAINT_RANK_DEFICIENT, XF_SEG_FORM, 1},
    {"XF_CONSTRAINT_CONFLICT",       XF_CONSTRAINT_CONFLICT,       XF_SEG_FORM, 2},
    {"XF_CONTACT_PENETRATION",       XF_CONTACT_PENETRATION,       XF_SEG_FORM, 3},
    {"XF_CONTACT_CHATTER",           XF_CONTACT_CHATTER,           XF_SEG_FORM, 4},
    {"XF_CONTACT_FRICTION_STATE",    XF_CONTACT_FRICTION_STATE,    XF_SEG_FORM, 5},
    // ── Solver 段（L8）──────────────────────────────────────────────────
    {"XF_SOLVER_NO_CONVERGE",      XF_SOLVER_NO_CONVERGE,      XF_SEG_SOLVER, 1},
    {"XF_SOLVER_STEP_CUTBACK_MAX", XF_SOLVER_STEP_CUTBACK_MAX, XF_SEG_SOLVER, 2},
    {"XF_SOLVER_SNAPBACK",         XF_SOLVER_SNAPBACK,         XF_SEG_SOLVER, 3},
    {"XF_SOLVER_ENERGY_DIVERGE",   XF_SOLVER_ENERGY_DIVERGE,   XF_SEG_SOLVER, 4},
    {"XF_SOLVER_COUPLE_NOT_CONV",  XF_SOLVER_COUPLE_NOT_CONV,  XF_SEG_SOLVER, 5},
    {"XF_SOLVER_NO_STEP",         XF_SOLVER_NO_STEP,         XF_SEG_SOLVER, 6},
    {"XF_SOLVER_COSI_MODEL_FAIL", XF_SOLVER_COSI_MODEL_FAIL, XF_SEG_SOLVER, 7},
    // ── IO 段（L12）─────────────────────────────────────────────────────
    {"XF_IO_OPEN_FAILED",  XF_IO_OPEN_FAILED,  XF_SEG_IO, 1},
    {"XF_IO_WRITE_FAILED", XF_IO_WRITE_FAILED, XF_SEG_IO, 2},
    {"XF_IO_MALFORMED",    XF_IO_MALFORMED,    XF_SEG_IO, 3},
    {"XF_IO_BOMB",         XF_IO_BOMB,         XF_SEG_IO, 4},
    {"XF_IO_UNSUPPORTED",  XF_IO_UNSUPPORTED,  XF_SEG_IO, 5},
};

/// **门禁用例**：遍历全部已定义码，逐条核对 `XfStatus_Text`。
///
/// 判据（三个都须满足）：① 文本非 NULL ② 文本非空 ③ 文本**不是**未登记
/// 哨兵「XF_UNKNOWN…」。第三条是本用例的核心——漏登记的码会退回哨兵串，
/// 于是「填充超限」被打印成「不知道是什么」，诊断信息当场失去意义。
void CaseStatusText()
{
    // 表规模即「公共头已定义的码数」：防止有人从本表里误删条目而无人察觉。
    XF_ASSERT_EQ(static_cast<int32_t>(sizeof(kAllStatus) / sizeof(kAllStatus[0])), 61);

    int32_t missing = 0;
    for (const StatusEntry& e : kAllStatus) {
        // ① 表项与公共头一致：段号与段内序号必须逐条吻合（防抄错宏）
        XF_ASSERT_EQ(XfStatus_Segment(e.code), e.segment);
        XF_ASSERT_EQ(XfStatus_Number(e.code), e.number);
        // ② 文本已登记：非 NULL、非空、非哨兵串
        const char* text = XfStatus_Text(e.code);
        const bool ok = (text != nullptr) && (text[0] != '\0') &&
                        (std::strncmp(text, "XF_UNKNOWN", 9) != 0);
        if (!ok) {
            std::printf("  MISSING TEXT: %s (seg=%d no=%d)\n", e.name,
                        static_cast<int>(e.segment), static_cast<int>(e.number));
            missing += 1;
        }
        XF_ASSERT_TRUE(ok);
    }
    // 缺文本的码数必须为 0（单独断言，便于 CI 直接读出「缺几个」）
    XF_ASSERT_EQ(missing, 0);

    // 负路径：真正未登记的码仍须返回哨兵串（不得返回 NULL，也不得返回空串）
    const XfStatus unknown = static_cast<XfStatus>(0x7FFF0001);
    XF_ASSERT_TRUE(XfStatus_Text(unknown) != nullptr);
    XF_ASSERT_TRUE(std::strncmp(XfStatus_Text(unknown), "XF_UNKNOWN", 9) == 0);
}

// ── SOLVER 段新增 2 码的**逐码文本断言**（裁定 109 补批：登记了码却没有文本）──

/// SOLVER 段 6–7（`XF_SOLVER_NO_STEP` / `XF_SOLVER_COSI_MODEL_FAIL`）的
/// **逐码**文本断言：文本必须 ① ≠ 哨兵「XF_UNKNOWN…」② **逐字**等于期望文本。
///
/// ⚠ **为什么表遍历不够**：`CaseStatusText` 的表遍历只判「非哨兵」⇒ 判不出
///   「文本写错了但不是哨兵」（如两个码的文本张冠李戴）⇒ 逐码的「逐字相等」
///   断言是唯一的防呆手段。
/// ⚠ 期望文本与 `src/Core/Service/Status.cpp` 映射表里的两行**逐字一致**
///   （两处不得各写各的）⇒ 且与 `Core/Status.h` SOLVER 段注释语义**逐字同源**。
void CaseSolverNewCodeText()
{
    // ① `XF_SOLVER_NO_STEP`（SOLVER 6：步序非法 = 模型/输入非法）
    const char* noStep = XfStatus_Text(XF_SOLVER_NO_STEP);
    XF_ASSERT_TRUE(noStep != nullptr);
    XF_ASSERT_TRUE(std::strncmp(noStep, "XF_UNKNOWN", 9) != 0);
    XF_ASSERT_ST(std::strcmp(noStep, "步序非法（步序号不连续 / 引用未定义步；非数值失败·模型/输入非法）"), 0);

    // ② `XF_SOLVER_COSI_MODEL_FAIL`（SOLVER 7：外部模型本次交换失败）
    const char* cosiFail = XfStatus_Text(XF_SOLVER_COSI_MODEL_FAIL);
    XF_ASSERT_TRUE(cosiFail != nullptr);
    XF_ASSERT_TRUE(std::strncmp(cosiFail, "XF_UNKNOWN", 9) != 0);
    XF_ASSERT_ST(std::strcmp(cosiFail, "外部模型本次交换失败（第三方 FMU 失败，XF 只转述；非数值失败·外部模型侧失败）"), 0);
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
    // ★ 2026-10-23 修订（裁定 228 ① · S2-MESH-CORE-IMPL 落地后）：
    //   `XfMesh_Stats` 已由**桩**转为**真实实现**（`src/Mesh/Mesh/MeshQuery.cpp`）
    //   ⇒ 本用例原前半段的前提「该入口**仍未实现**」**已失效** ⇒ 期望值必须随
    //   **冻结公共头**走：`include/XF/Mesh/Mesh.h:233` 承诺
    //   「mesh/stat 为 NULL 或**句柄非法**返回 XF_BAD_PARAM」。
    //   ⇒ 裁决依据：公共头（[STABLE] 冻结契约）**优先于**桩期旧期望 ⇒
    //     **改测试、不改实现**（若让实现退回 XF_NOT_IMPLEMENTED，即为违反冻结契约）。
    //   ⇒ 保留「失败时**不写出参**」这段更值钱的纪律，并**加严**一条负路径：
    //     出参为 NULL 也必须被拒（头注同一句承诺）。
    XfMeshStat ms{};
    ms.nodeNums = 0x5A5A;                  // 哨兵：失败时若被写则断言失败
    XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, &ms), XF_BAD_PARAM);
    XF_ASSERT_EQ(ms.nodeNums, 0x5A5A);     // 出参未被触碰
    XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, nullptr), XF_BAD_PARAM);

    // ★ 桩期纪律**本身仍然有效**，但必须挂在**至今仍是桩**的入口上：
    //   `XfMesh_AskFaceAdjacency` 是**缝合产物**（面拓扑由 `S2-MESH-SEW` 批产出）
    //   ⇒ 至今仍是生成桩（`src/Mesh/Mesh/Stub.cpp`）⇒ 未实现入口必须诚实返回
    //   XF_NOT_IMPLEMENTED，且**一个出参都不写**（失败即「无此结果」，见 Stub.cpp 头注）。
    const int64_t* rowPtr = &ms.nodeNums;   // 哨兵：非空指针，失败时若被改写则断言失败
    const int64_t* faceElem = &ms.elemNums;
    int64_t faceElemNums = 0x5A5A;
    XF_ASSERT_ST(XfMesh_AskFaceAdjacency(XF_HANDLE_NULL, &rowPtr, &faceElem, &faceElemNums),
                  XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(faceElemNums, 0x5A5A);    // 出参未被触碰
    XF_ASSERT_TRUE(rowPtr == &ms.nodeNums);    // 指针出参未被改写
    XF_ASSERT_TRUE(faceElem == &ms.elemNums);  // 指针出参未被改写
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

// ── 版本对账·**第三腿**：CMake 侧声明的版本 == 公共头宏 ──────────────────
///
/// ⚠ **为什么第三腿必须单独断言**（队列项 `GATE-VERSION-TRIPLE-CHECK`）：
///   前两腿（头宏 ⇄ 运行时查询）**在编译期就恒等** —— `Version.cpp` 直接用
///   `XF_VERSION_*` 宏给运行时量赋值 ⇒ 头宏一改，运行时量跟着改 ⇒ 这条
///   断言**没有牙齿**（它证明不了「CMake 侧没漂移」）。
///   **真正会漂的是构建系统声明的版本**（根 `CMakeLists.txt` 的
///   `project(XF VERSION ...)`）：它与公共头宏是**两条独立事实** ⇒ ⇒ 必须断言。
///   **本仓已实测过这个漂移**：头宏 0.2.0 而 CMake 声明 0.1.0 ⇒ 构型横幅与
///   CMake 派生的安装/导出元数据全是 0.1.0，而**无任何门禁/测试发现** ⇒ ⇒
///   静默缺口（表面全绿，实则第三腿根本没被断言）。
///
/// ⚠ **断言的判别力来自「注入的是什么」**：`XF_CMAKE_VERSION_*` 由根
///   `CMakeLists.txt` 从 **`PROJECT_VERSION_*`**（= CMake 自己声明的版本）
///   注入，**不是**从公共头派生的中间量 ⇒ ⇒ 本断言比的是**两条独立事实**。
///   ⚨ 若哪天改成注入派生量，本断言即退化为**恒真**（派生量按定义等于头宏）
///   ⇒ ⇒ 根 `CMakeLists.txt` 里那段注释是本断言的**存在前提**，不得改动。
/// ⚠ **阳性对照（已实测）**：故意把 CMake 侧版本改错（派生后覆盖 MINOR
///   ⇒ `project()` 声明 0.1.0）⇒ 本用例 `failed=3`（套件 rc=1 / ctest rc=8）
///   ⇒ 恢复后 `failed=0`（rc=0）⇒ 断言**有牙齿**（不是恒真断言）。
void CaseVersionMatchesCMake()
{
    // ① 逐分量对账：CMake 声明的版本 == 公共头宏（谁是真相源：**公共头**）
    XF_ASSERT_EQ(XF_CMAKE_VERSION_MAJOR, XF_VERSION_MAJOR);
    XF_ASSERT_EQ(XF_CMAKE_VERSION_MINOR, XF_VERSION_MINOR);
    XF_ASSERT_EQ(XF_CMAKE_VERSION_PATCH, XF_VERSION_PATCH);
    // ② 整体三元组再对一次（防「分量各自对、拼装/传输中错位」——例如只改了
    //    注入宏的一部分，或把 PATCH 挂到 MINOR 上）
    XF_ASSERT_EQ(XF_CMAKE_VERSION_MAJOR * 10000 + XF_CMAKE_VERSION_MINOR * 100
                     + XF_CMAKE_VERSION_PATCH,
                 XF_VERSION_MAJOR * 10000 + XF_VERSION_MINOR * 100
                     + XF_VERSION_PATCH);
    // ③ 负路径：CMake 侧版本**不得**与头宏相同却与 ABI 标签脱节
    //    （ABI 标签 = 主<<16 | 次；它随 minor 递增，是门禁 G5 的冻结粒度）
    XF_ASSERT_EQ((XF_CMAKE_VERSION_MAJOR << 16) | XF_CMAKE_VERSION_MINOR,
                 XF_ABI_VERSION);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · Core 契约层 ===\n");
    CaseStatus();
    CaseStatusText();
    CaseSolverNewCodeText();
    CaseHandle();
    CaseMem();
    CaseDiag();
    CaseElemInfo();
    CaseStubContract();
    CaseVersionMatchesHeader();
    CaseVersionMatchesCMake();
    XfTest::Report("Unit/Core");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
