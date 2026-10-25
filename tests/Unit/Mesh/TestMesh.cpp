/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestMesh.cpp
 *  模块:   tests / unit / mesh / core（网格核心契约测试）
 *  职责:   L3 网格核心 7 入口对**冻结公共头**的契约测试（D-10 裁定 224 ⑤ 的
 *          `S2-MESH-CORE-TEST` 写面）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件测「契约」，不测「功能」**：它对着**冻结的公共头**
 *      `include/XF/Mesh/Mesh.h` 的 7 个入口逐条断言，**不依赖实现**。
 *
 *      ★ **阴性对照是设计如此**：网格核心实现（`S2-MESH-CORE-IMPL`）与本测试
 *        （`S2-MESH-CORE-TEST`）**并行**，本文件先于实现落地 ⇒ ⇒ 跑起来
 *        **必然红**（桩恒返 `XF_NOT_IMPLEMENTED`）⇒ ⇒ 这证明断言**有牙齿**
 *        （不是恒真断言）⇒ ⇒ **绝不允许**为让测试变绿而放宽/删除断言。
 *
 *      ★ **两处临时约定**（须与实现组员用**同一套值**；**各只在一处定义**）：
 *        ① `fieldSet`：结构场 = 1（3/节点）· 温度场 = 2（1/节点）· 其它任意值
 *           ⇒ `XF_NOT_IMPLEMENTED`（裁定 224 ④ · 开口依赖 A-104）。
 *        ② 连接数组**行宽 = 4（TET4）**：冻结签名 `XfMesh_Create` **没有单元族
 *           参数**，而行宽按公共头 = 族的 `nodeNums` ⇒ 族不可推断（裁定 224 ②）
 *           ⇒ ⇒ **改行宽只改本文件 `kElemNodeNums` 一处**。
 *
 *      ★ **哨兵值**：失败路径用**唯一且与任何真实读数不重样**的哨兵（句柄
 *        `0xDEADBEEFDEADBEEF` / 计数 `0x5A5A…` / 统计结构体逐字节 `0xFF` / 包围盒
 *        `-1.0e+300`）⇒ ⇒ 失败后**逐字节**比对 ⇒ 区分「没写」与「写了同值」。
 *
 *      ★ **rev2 · 四条契约缺口已兑现**（队列项 `ELEM-BEAM-CONTRACT-BATCH`）：
 *        公共面带上**族参数**（单元块数组）与**显式连接表长度** ⇒ 族可推断、
 *        连接表长度可知 ⇒ ⇒ **索引越界 / 连接表长度不符 / 退化单元 / 非流形**
 *        四项**由实现兑现**（`src/Mesh/Mesh/MeshValidate.cpp`）⇒ ⇒ 本文件
 *        **四条断言全部解封并参与断言数/失败数**（不再打 `PENDING`）。
 *        ⚠ **判据只许变严**：解封后这 4 条断言**必须真绿**（否则说明实现漏判）。
 *        ⚠ **非流形的可判定范围**（诚实边界）：边模板只对 LINE / TRI / TET /
 *        QUAD / SHELL 的线性阶形态成立 ⇒ 本文件用 **TET4** 族做阳性对照。
 *
 *      ★ **未覆盖面邻接**：`XfMesh_AskFaceAdjacency` 属缝合批（`S2-MESH-SEW`）
 *        ⇒ 本文件**不**为它写断言（`18 篇 F1-10` 的面邻接判据等 Sew 批）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、core/mem、core/diag、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过；且 XF 诊断计数**零 fatal**
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（D-10 裁定 224 ⑤ 的验收判据）
 *      2026-10-23  rev2  负责人纠偏：连接表相关的 4 项（索引越界 / 连接表长度不符 /
 *                      退化单元 / 非流形）标注「⏳ 待后续批」——**不删断言、不改成
 *                      XF_OK**；只把这 4 条移出本次断言数/失败数并打印 PENDING 行。
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// ── 临时约定（**各只在一处定义**；与实现组员必须同值）──────────────────────

/// 场族选择（裁定 224 ④；`XfFieldSet` 枚举未冻结 ⇒ 不写进公共头）
constexpr int32_t kFieldSetStructural = 1;   ///< 结构场：3 自由度/节点
constexpr int32_t kFieldSetThermal    = 2;   ///< 温度场：1 自由度/节点
constexpr int32_t kFieldSetStructuralRotation = 3;  ///< 结构位移+转角场：6 自由度/节点

/// 连接数组行宽（每单元节点数）—— ★ **本批的第二个临时约定**（见文件头 ②）
constexpr int32_t kElemNodeNums = 4;         ///< TET4：每单元 4 个节点
constexpr int64_t kTetConnLen   = 4;         ///< TET4 × 1 单元 ⇒ 连接表 4 个 int32

/// 单元块描述（**族参数**：求值族 + 拓扑族 + 每单元节点数 + 块内单元数 + 偏移）
/// ★ **一处定义** ⇒ 判据改一处即全体生效（不许散落各用例各写一份）
const XfElemBlock kTetBlock  = { XF_ELEM_TET4, XF_FAMILY_TET, 4, 1, 0 };
const XfElemBlock kTet3Block = { XF_ELEM_TET4, XF_FAMILY_TET, 4, 3, 0 };

// ── 规范网格的规模（**集中一处**）─────────────────────────────────────────

constexpr int64_t kNodeNums       = 4;                  ///< 规范四面体的节点数
constexpr int64_t kElemNums       = 1;                  ///< 规范四面体的单元数
constexpr int64_t kStructDofNums  = 3 * kNodeNums;     ///< 结构场自由度（3/节点）
constexpr int64_t kThermalDofNums = 1 * kNodeNums;     ///< 温度场自由度（1/节点）

// ── ⏳ 待后续批的契约缺口开关（**判据只许变严**）──────────────────────────

/// 连接表相关的四项校验（索引越界 / 连接表长度不符 / 退化单元 / 非流形）
/// **本批是否处于「待后续批」状态**。
/// ⚠ `true` = **待后续批**（断言**保留原文**但**不参与**断言数/失败数）；
///   公共面带上族/长度参数后 ⇒ **改回 `false`** ⇒ 断言立即生效。
/// ★ **rev2 起为 `false`**：公共面已带**族参数**与**显式连接表长度** ⇒ 四项校验
///   **可判定** ⇒ 断言**原文保留**并**参与**断言数/失败数 ⇒
///   ⚠ **判据只许变严** ⇒ 这 4 条断言**必须真绿**（红 ⇒ 实现漏判 ⇒ 不得放宽）。
constexpr bool kCreateConnectivityPending = false;

/// 待兑现条目计数（**不计入** `XfTest::Count()` ⇒ 不影响失败数，但**可见**）
/// ⚠ 函数内 static（Meyers 单例）⇒ 不触发 lint L013（禁的是**文件作用域**静态可变状态）
int& PendingItems()
{
    static int n = 0;
    return n;
}

/// ⏳ **待后续批**清单（**本批不可判定**的契约缺口；**断言原文保留**但**不参与**
///    断言数/失败数；此处打印 ⇒ 缺口**可见**，不被「全绿」掩盖）
/// ⚠ **判据只许变严**：公共面带上族/长度参数后 ⇒ `kCreateConnectivityPending` 改回
///   `false` ⇒ 这 4 条断言**立即生效**（届时必须转绿，否则是实现漏判）。
void ReportPendingItems()
{
    if (!kCreateConnectivityPending) {
        return;
    }
    std::printf("  PENDING [Create/索引越界] 冻结签名无族/长度参数 ⇒ 连接表长度不可知 ⇒ 本批不可判定\n");
    std::printf("  PENDING [Create/连接表长度不符] 冻结签名无数组长度参数 ⇒ 长度不可知 ⇒ 本批不可判定\n");
    std::printf("  PENDING [Create/退化单元] 退化判定需族（体积/面积）⇒ 族不可推断 ⇒ 本批不可判定\n");
    std::printf("  PENDING [Create/非流形] 面/边拓扑属缝合批且需族参数 ⇒ 本批不可判定\n");
    PendingItems() += 4;
}

// ── 哨兵值（**唯一且与任何真实读数不重样**）───────────────────────────────

constexpr XfMesh   kMeshSentinel   = 0xDEADBEEFDEADBEEFull;  ///< 网格句柄出参哨兵
constexpr XfDofMap kDofMapSentinel = 0xDEADBEEFDEADBEEFull;  ///< DOF 映射句柄出参哨兵
constexpr uint32_t kGenSentinel    = 0xA5A5A5A5u;             ///< 世代号出参哨兵
constexpr int64_t  kCountSentinel  = 0x5A5A5A5A5A5A5A5A;     ///< 计数出参哨兵
constexpr double   kBoundsSentinel = -1.0e+300;               ///< 包围盒出参哨兵
constexpr uint8_t  kStatByte       = 0xFF;                   ///< 统计结构体逐字节哨兵

// ── 规范网格的数据（**行主序 x,y,z**；SI 米）──────────────────────────────

/// 规范四面体坐标：单位四面体（体积 1/6 ⇒ 非退化）
const double kTetCoords[3 * 4] = { 0.0, 0.0, 0.0,
                                   1.0, 0.0, 0.0,
                                   0.0, 1.0, 0.0,
                                   0.0, 0.0, 1.0 };

/// 规范四面体连接（行宽 `kElemNodeNums` = 4 ⇒ TET4）
/// ★ 尾部**补零到 24 项**：实现若取更大的行宽，读到的也是合法索引而不是**越界**
///   （本文件自身**不得**制造越界读）。
const int32_t kTetElems[24] = { 0, 1, 2, 3 };

/// 双精度**逐位**相等（`==` 会把 -0.0 与 0.0 判等、把 NaN 判不等 ⇒ 不用它）
bool SameBits(double a, double b)
{
    uint64_t ba = 0;
    uint64_t bb = 0;
    std::memcpy(&ba, &a, sizeof(ba));
    std::memcpy(&bb, &b, sizeof(bb));
    return ba == bb;
}

/// 建规范网格（成功 ⇒ `XF_OK`；失败 ⇒ 出参**未写**）
XfStatus BuildTet(XfArena* arena, XfMesh* mesh)
{
    return XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, kTetElems, mesh);
}

// ══ XfMesh_Create ═════════════════════════════════════════════════════════

/// ① 参数校验：NULL 入参（arena / coords / elems / mesh）⇒ `XF_BAD_PARAM`
void CaseXfMesh_Create_RejectsNullArgs()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));

    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_ST(XfMesh_Create(nullptr, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, nullptr, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, nullptr, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, kTetElems, nullptr),
                 XF_BAD_PARAM);

    XfArena_Destroy(arena);
}

/// ① 长度不符：**可判定的那一支**（`nodeNums < 1` / `elemNums < 1` ⇒ 标量可判）
///    ⇒ 保留断言。
///    ⏳ **连接表长度不符**那一支（传入的连接表比声明的短）⇒ **本批不可判定**
///    ⇒ 标注为待后续批（**不断言 XF_OK** —— 那会把缺口掩盖成成功）。
void CaseXfMesh_Create_RejectsInvalidCounts()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;

    XF_ASSERT_ST(XfMesh_Create(arena, 0, kTetCoords, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 0, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, -1, kTetCoords, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, -1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);

    XfArena_Destroy(arena);
}

/// ⏳ **待后续批** —— 节点索引越界 ⇒ `XF_BAD_PARAM`
///    ⚠ **本批不可判定**：冻结签名**无单元族参数** ⇒ 行宽不可推断 ⇒ 连接表长度
///      不可知 ⇒ 实现侧**不读** `elems`（读了 = 越界读 = UB）⇒ 越界索引**查不出**。
///    ⚠ 公共头 `Mesh.h:195-196` 的 `@return` **确实承诺**了本项 ⇒ **契约缺口**
///      （非实现偷懒）⇒ 随公共面带族/长度参数的合批兑现。
///    ⇒ 断言**原文保留**（**不删**、**不改**成 XF_OK）；公共面补参数后把
///      `kCreateConnectivityPending` 改回 `false` ⇒ 立即生效。
void CaseXfMesh_Create_RejectsNodeIndexOutOfRange()
{
    if (kCreateConnectivityPending) {
        return;   // ⏳ 待后续批（清单见 `ReportPendingItems()`）
    }
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;

    const int32_t over[24] = { 4, 1, 2, 3 };     // == nodeNums ⇒ 越界
    const int32_t far[24]  = { 99, 1, 2, 3 };    // >  nodeNums
    const int32_t neg[24]  = { -1, 1, 2, 3 };    // <  0

    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, over, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, far, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, neg, &mesh),
                 XF_BAD_PARAM);

    XfArena_Destroy(arena);
}

/// ★ **rev2 · 连接表长度不符** ⇒ `XF_BAD_PARAM`
///    判据：各单元块声明的连接表长度之和 ≠ 调用方声明的 `elemsLen`
///    ⇒ **长度不可信** ⇒ 拒绝（否则按声明长度遍历会读越界）。
void CaseXfMesh_Create_RejectsConnectivityLengthMismatch()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;

    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock,
                                 3, kTetElems, &mesh),
                 XF_BAD_PARAM);   // 声明长度 3 ≠ 块声明的 1×4 = 4
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock,
                                 5, kTetElems, &mesh),
                 XF_BAD_PARAM);   // 声明长度 5 ≠ 块声明的 4
    XF_ASSERT_EQ(mesh, kMeshSentinel);   // ★ 失败**没有**写句柄出参

    XfArena_Destroy(arena);
}

/// ① 重合节点（两个节点坐标完全相同）⇒ `XF_BAD_PARAM`
void CaseXfMesh_Create_RejectsCoincidentNodes()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;

    const double dup[3 * 4] = { 0.0, 0.0, 0.0,
                                0.0, 0.0, 0.0,   // ← 与节点 0 完全重合
                                0.0, 1.0, 0.0,
                                0.0, 0.0, 1.0 };
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, dup, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);

    XfArena_Destroy(arena);
}

/// ⏳ **待后续批** —— 退化单元（四节点共线 ⇒ 零体积/零面积）⇒ `XF_MESH_DEGENERATE`
///    ⚠ **本批不可判定**：退化判定要按**族**算体积/面积，而冻结签名**无族参数**
///      ⇒ 族不可推断 ⇒ 实现侧**不读** `elems` ⇒ 单元的几何无从组装。
///    ⚠ 公共头 `Mesh.h:196` 的 `@return` **确实承诺**了本项 ⇒ **契约缺口** ⇒ 随
///      公共面带族参数的合批兑现。⇒ 断言**原文保留**（**不删**、**不改**成 XF_OK）。
void CaseXfMesh_Create_RejectsDegenerateElement()
{
    if (kCreateConnectivityPending) {
        return;   // ⏳ 待后续批（清单见 `ReportPendingItems()`）
    }
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;

    const double line[3 * 4] = { 0.0, 0.0, 0.0,
                                 1.0, 0.0, 0.0,
                                 2.0, 0.0, 0.0,
                                 3.0, 0.0, 0.0 };
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, line, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_MESH_DEGENERATE);

    XfArena_Destroy(arena);
}

/// ⏳ **待后续批** —— 非流形（一条边被 3 个单元共享）⇒ `XF_MESH_NON_MANIFOLD`
///    ⚠ **本批不可判定**：非流形判定要**面/边拓扑**，而面/边是**缝合产物**
///      （`S2-MESH-SEW`）且需**族**给面模板 ⇒ 本批**两头都不具备** ⇒ 不可判定。
///    ⚠ 公共头 `Mesh.h:196` 的 `@return` **确实承诺**了本项 ⇒ **契约缺口** ⇒ 随
///      公共面带族参数的合批 + Sew 批兑现。⇒ 断言**原文保留**（**不删**、**不改**）。
void CaseXfMesh_Create_RejectsNonManifoldEdge()
{
    if (kCreateConnectivityPending) {
        return;   // ⏳ 待后续批（清单见 `ReportPendingItems()`）
    }
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;

    const double coords[3 * 8] = { 0.0,  0.0, 0.0,   1.0,  0.0, 0.0,
                                   0.0,  1.0, 0.0,   0.0,  0.0, 1.0,
                                   0.0, -1.0, 0.0,   0.0,  0.0, -1.0,
                                   0.0,  2.0, 0.0,   0.0,  0.0, 2.0 };
    const int32_t elems[3 * 4] = { 0, 1, 2, 3,
                                   0, 1, 4, 5,
                                   0, 1, 6, 7 };
    XF_ASSERT_ST(XfMesh_Create(arena, 8, coords, 1, &kTet3Block, 12, elems, &mesh),
                 XF_MESH_NON_MANIFOLD);

    XfArena_Destroy(arena);
}

/// ★ **rev2 · 「结构位移 + 转角」DOF 场族** ⇒ **6 自由度/节点**（梁族口径）
///    判据：场族 3 的映射总数 = 6 × 节点数 ⇒ 与「结构 3/节点」**并存且互不相同**。
void CaseXfMesh_DofMap_StructuralRotationIsSixPerNode()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfDofMap map = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructuralRotation, &map));
    int64_t n = kCountSentinel;
    XF_ASSERT_OK(XfDofMap_Count(map, &n));
    XF_ASSERT_EQ(n, 6 * kNodeNums);   // ★ 6 DOF/节点（结构位移 + 转角）

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ② 失败不写出参：句柄出参在失败后**逐字节**保持哨兵
void CaseXfMesh_Create_FailureLeavesOutParamUntouched()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));

    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, nullptr, 1, &kTetBlock, kTetConnLen, kTetElems, &mesh),
                 XF_BAD_PARAM);
    XF_ASSERT_EQ(mesh, kMeshSentinel);   // ★ 失败**没有**写句柄出参

    // · 越界索引那一支同属「⏳ 待后续批」的**索引越界**条目 ⇒ 同样不参与失败数
    if (!kCreateConnectivityPending) {
        const int32_t over[24] = { 99, 1, 2, 3 };
        XF_ASSERT_ST(XfMesh_Create(arena, kNodeNums, kTetCoords, 1, &kTetBlock, kTetConnLen, over, &mesh),
                     XF_BAD_PARAM);
        XF_ASSERT_EQ(mesh, kMeshSentinel);   // ★ 越界路径同样不写
    }

    XfArena_Destroy(arena);
}

/// ③ 成功路径：合法网格建得起来
void CaseXfMesh_Create_SucceedsOnValidMesh()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));

    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));
    XF_ASSERT_NE(mesh, kMeshSentinel);   // ★ 成功**写了**句柄出参

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_AskGen ═════════════════════════════════════════════════════════

/// ③ 成功路径：初建网格的世代号 = 1（公共头：「初建为 1」）
void CaseXfMesh_AskGen_ReturnsOneForFreshMesh()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    uint32_t gen = kGenSentinel;
    XF_ASSERT_OK(XfMesh_AskGen(mesh, &gen));
    XF_ASSERT_EQ(gen, 1u);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ① 参数校验：NULL 入参 ⇒ `XF_BAD_PARAM`
void CaseXfMesh_AskGen_RejectsNullArgs()
{
    uint32_t gen = kGenSentinel;
    XF_ASSERT_ST(XfMesh_AskGen(XF_HANDLE_NULL, &gen), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskGen(XF_HANDLE_NULL, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));
    XF_ASSERT_ST(XfMesh_AskGen(mesh, nullptr), XF_BAD_PARAM);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ② 失败不写出参 + ⑦ 确定性（同一次读两次 ⇒ 读数相同）
void CaseXfMesh_AskGen_FailureLeavesOutParamUntouched()
{
    uint32_t gen = kGenSentinel;
    XF_ASSERT_ST(XfMesh_AskGen(XF_HANDLE_NULL, &gen), XF_BAD_PARAM);
    XF_ASSERT_EQ(gen, kGenSentinel);     // ★ 失败**没有**写出参
}

/// ⑦ 确定性：同一网格连续两次读世代号 ⇒ 完全相同
void CaseXfMesh_AskGen_IsDeterministic()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    uint32_t g1 = kGenSentinel;
    uint32_t g2 = kGenSentinel;
    XF_ASSERT_OK(XfMesh_AskGen(mesh, &g1));
    XF_ASSERT_OK(XfMesh_AskGen(mesh, &g2));
    XF_ASSERT_EQ(g1, g2);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_Stats ══════════════════════════════════════════════════════════

/// ③ 成功路径：六项读数**精确**（裁定 224 ③ 的口径逐项定死）
void CaseXfMesh_Stats_ReportsSixFieldsExactly()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfMeshStat stat{};
    XF_ASSERT_OK(XfMesh_Stats(mesh, &stat));
    XF_ASSERT_EQ(stat.nodeNums, kNodeNums);        // 精确
    XF_ASSERT_EQ(stat.elemNums, kElemNums);        // 精确
    XF_ASSERT_EQ(stat.faceNums, 0);                // 缝合前无面
    XF_ASSERT_EQ(stat.edgeNums, 0);                // 缝合前无边
    XF_ASSERT_EQ(stat.dofNums, kStructDofNums);    // 结构场 3/节点
    XF_ASSERT_EQ(stat.fixedDofNums, 0);            // 约束归 L7
    XF_ASSERT_EQ(stat.linalgNums, 0);              // 线性无关性归求解层

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ① 参数校验：NULL 入参 ⇒ `XF_BAD_PARAM`
void CaseXfMesh_Stats_RejectsNullArgs()
{
    XfMeshStat stat{};
    XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, &stat), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));
    XF_ASSERT_ST(XfMesh_Stats(mesh, nullptr), XF_BAD_PARAM);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ② 失败不写出参：统计结构体在失败后**逐字节**保持哨兵
void CaseXfMesh_Stats_FailureLeavesOutParamUntouched()
{
    XfMeshStat stat{};
    std::memset(&stat, kStatByte, sizeof(stat));
    const XfMeshStat snapshot = stat;              // ★ 逐字节快照

    XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, &stat), XF_BAD_PARAM);
    XF_ASSERT_TRUE(std::memcmp(&stat, &snapshot, sizeof(stat)) == 0);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));
    std::memset(&stat, kStatByte, sizeof(stat));
    XF_ASSERT_ST(XfMesh_Stats(mesh, nullptr), XF_BAD_PARAM);
    XF_ASSERT_TRUE(std::memcmp(&stat, &snapshot, sizeof(stat)) == 0);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑦ 确定性：同一网格连续两次读统计 ⇒ 逐位相同
void CaseXfMesh_Stats_IsDeterministic()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfMeshStat s1{};
    XfMeshStat s2{};
    XF_ASSERT_OK(XfMesh_Stats(mesh, &s1));
    XF_ASSERT_OK(XfMesh_Stats(mesh, &s2));
    XF_ASSERT_TRUE(std::memcmp(&s1, &s2, sizeof(s1)) == 0);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_Bounds ═════════════════════════════════════════════════════════

/// ③ 成功路径：包围盒与给定坐标**逐位**相等（不用容差 ⇒ 口径错一点点就判红）
void CaseXfMesh_Bounds_MatchesCoordinatesBitwise()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    double mn[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    double mx[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    XF_ASSERT_OK(XfMesh_Bounds(mesh, mn, mx));
    XF_ASSERT_TRUE(SameBits(mn[0], 0.0));
    XF_ASSERT_TRUE(SameBits(mn[1], 0.0));
    XF_ASSERT_TRUE(SameBits(mn[2], 0.0));
    XF_ASSERT_TRUE(SameBits(mx[0], 1.0));
    XF_ASSERT_TRUE(SameBits(mx[1], 1.0));
    XF_ASSERT_TRUE(SameBits(mx[2], 1.0));

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ③ 成功路径：公共头写明 `min` / `max` **可空** ⇒ 只给一个也必须成功
void CaseXfMesh_Bounds_AllowsNullMinOrMax()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    double mx[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    XF_ASSERT_OK(XfMesh_Bounds(mesh, nullptr, mx));    // min 可空
    XF_ASSERT_TRUE(SameBits(mx[0], 1.0));

    double mn[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    XF_ASSERT_OK(XfMesh_Bounds(mesh, mn, nullptr));    // max 可空
    XF_ASSERT_TRUE(SameBits(mn[0], 0.0));

    XF_ASSERT_OK(XfMesh_Bounds(mesh, nullptr, nullptr));   // 两者皆空

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ① 参数校验：NULL 句柄 ⇒ `XF_BAD_PARAM`
void CaseXfMesh_Bounds_RejectsNullArgs()
{
    double mn[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    double mx[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    XF_ASSERT_ST(XfMesh_Bounds(XF_HANDLE_NULL, mn, mx), XF_BAD_PARAM);
}

/// ② 失败不写出参：包围盒在失败后**逐字节**保持哨兵
void CaseXfMesh_Bounds_FailureLeavesOutParamsUntouched()
{
    double mn[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    double mx[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    const double snapMn[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };
    const double snapMx[3] = { kBoundsSentinel, kBoundsSentinel, kBoundsSentinel };

    XF_ASSERT_ST(XfMesh_Bounds(XF_HANDLE_NULL, mn, mx), XF_BAD_PARAM);
    XF_ASSERT_TRUE(std::memcmp(mn, snapMn, sizeof(snapMn)) == 0);
    XF_ASSERT_TRUE(std::memcmp(mx, snapMx, sizeof(snapMx)) == 0);
}

/// ⑦ 确定性：同一网格连续两次读包围盒 ⇒ 逐位相同
void CaseXfMesh_Bounds_IsDeterministic()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    double mn1[3] = { 0.0, 0.0, 0.0 };
    double mx1[3] = { 0.0, 0.0, 0.0 };
    double mn2[3] = { 0.0, 0.0, 0.0 };
    double mx2[3] = { 0.0, 0.0, 0.0 };
    XF_ASSERT_OK(XfMesh_Bounds(mesh, mn1, mx1));
    XF_ASSERT_OK(XfMesh_Bounds(mesh, mn2, mx2));
    XF_ASSERT_TRUE(std::memcmp(mn1, mn2, sizeof(mn1)) == 0);
    XF_ASSERT_TRUE(std::memcmp(mx1, mx2, sizeof(mx1)) == 0);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfMesh_DofMap ═════════════════════════════════════════════════════════

/// ③ + ④ 成功路径：结构场（3/节点）与温度场（1/节点）**两条独立映射**
///    （`18 篇 F1-11` 的「同一网格两条映射」判据）
void CaseXfMesh_DofMap_BuildsTwoIndependentMappings()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfDofMap structural = kDofMapSentinel;
    XfDofMap thermal    = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructural, &structural));
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetThermal, &thermal));
    XF_ASSERT_NE(structural, kDofMapSentinel);   // ★ 成功**写了**出参
    XF_ASSERT_NE(thermal, kDofMapSentinel);
    XF_ASSERT_NE(structural, thermal);           // ★ 两条映射是**两条**（句柄不同）

    int64_t nStruct = kCountSentinel;
    int64_t nTherm  = kCountSentinel;
    XF_ASSERT_OK(XfDofMap_Count(structural, &nStruct));
    XF_ASSERT_OK(XfDofMap_Count(thermal, &nTherm));
    XF_ASSERT_EQ(nStruct, kStructDofNums);       // 3 × nodeNums
    XF_ASSERT_EQ(nTherm, kThermalDofNums);       // 1 × nodeNums
    XF_ASSERT_NE(nStruct, nTherm);               // ★ 两条映射的规模**各自独立**

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ① 参数校验：NULL 入参 ⇒ `XF_BAD_PARAM`
void CaseXfMesh_DofMap_RejectsNullArgs()
{
    XfDofMap dofMap = kDofMapSentinel;
    XF_ASSERT_ST(XfMesh_DofMap(XF_HANDLE_NULL, kFieldSetStructural, &dofMap), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));
    XF_ASSERT_ST(XfMesh_DofMap(mesh, kFieldSetStructural, nullptr), XF_BAD_PARAM);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑤ 未支持场族 ⇒ `XF_NOT_IMPLEMENTED`（**不是** `XF_BAD_PARAM`）
void CaseXfMesh_DofMap_UnsupportedFieldSetIsNotImplemented()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfDofMap dofMap = kDofMapSentinel;
    XF_ASSERT_ST(XfMesh_DofMap(mesh, 0, &dofMap), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfMesh_DofMap(mesh, 4, &dofMap), XF_NOT_IMPLEMENTED);   // 3 = 结构位移+转角（已支持）
    XF_ASSERT_ST(XfMesh_DofMap(mesh, -1, &dofMap), XF_NOT_IMPLEMENTED);
    XF_ASSERT_ST(XfMesh_DofMap(mesh, 999, &dofMap), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(dofMap, kDofMapSentinel);        // ★ 失败**没有**写出参

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

// ══ XfDofMap_Count ═════════════════════════════════════════════════════════

/// ③ 成功路径：计数与场族宽度一致（结构 3/节点 · 温度 1/节点）
void CaseXfDofMap_Count_ReportsFieldSetWidth()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfDofMap structural = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructural, &structural));
    int64_t n = kCountSentinel;
    XF_ASSERT_OK(XfDofMap_Count(structural, &n));
    XF_ASSERT_EQ(n, kStructDofNums);

    XfDofMap thermal = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetThermal, &thermal));
    XF_ASSERT_OK(XfDofMap_Count(thermal, &n));
    XF_ASSERT_EQ(n, kThermalDofNums);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ① 参数校验：NULL 入参 ⇒ `XF_BAD_PARAM`
void CaseXfDofMap_Count_RejectsNullArgs()
{
    int64_t n = kCountSentinel;
    XF_ASSERT_ST(XfDofMap_Count(XF_HANDLE_NULL, &n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofMap_Count(XF_HANDLE_NULL, nullptr), XF_BAD_PARAM);

    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));
    XfDofMap dofMap = kDofMapSentinel;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructural, &dofMap));
    XF_ASSERT_ST(XfDofMap_Count(dofMap, nullptr), XF_BAD_PARAM);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ② 失败不写出参：计数出参在失败后**逐字节**保持哨兵
void CaseXfDofMap_Count_FailureLeavesOutParamUntouched()
{
    int64_t n = kCountSentinel;
    const int64_t snapshot = n;
    XF_ASSERT_ST(XfDofMap_Count(XF_HANDLE_NULL, &n), XF_BAD_PARAM);
    XF_ASSERT_EQ(n, snapshot);                    // ★ 失败**没有**写出参
}

// ══ XfMesh_Destroy ════════════════════════════════════════════════════════

/// ⑥ 销毁语义：空句柄是**无操作**（且不得误伤活网格）
void CaseXfMesh_Destroy_NullHandleIsNoOp()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfMesh_Destroy(XF_HANDLE_NULL);               // ★ 空句柄无操作

    XfMeshStat stat{};
    XF_ASSERT_OK(XfMesh_Stats(mesh, &stat));       // ⇒ 空句柄销毁**没有**误伤活网格
    XF_ASSERT_EQ(stat.nodeNums, kNodeNums);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑥ 销毁语义：**重复销毁不得崩**
///    ★ 放在**最后**：它一旦崩，已刷出的 FAIL 行不丢（框架逐条强制刷新），
///      但末行 `asserts=` 汇总会丢 ⇒ 故在它之前先打一行预探读数。
void CaseXfMesh_Destroy_DoubleDestroyIsSafe()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096, &arena));
    XfMesh mesh = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &mesh));

    XfMesh_Destroy(mesh);
    XfMesh_Destroy(mesh);                          // ★ 第二次销毁不得崩

    // 重复销毁不得误伤**其它**网格（⇒ 不得误伤句柄表）
    XfMesh other = kMeshSentinel;
    XF_ASSERT_OK(BuildTet(arena, &other));
    XfMeshStat stat{};
    XF_ASSERT_OK(XfMesh_Stats(other, &stat));
    XF_ASSERT_EQ(stat.nodeNums, kNodeNums);

    XfMesh_Destroy(other);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L3 网格核心契约（D-10 裁定 224 ⑤）===\n");

    // ⏳ **待后续批**的契约缺口清单（**先打印** ⇒ 缺口可见，不被「全绿」掩盖）
    ReportPendingItems();

    // ── XfMesh_Create ──
    CaseXfMesh_Create_RejectsNullArgs();
    CaseXfMesh_Create_RejectsInvalidCounts();
    CaseXfMesh_Create_RejectsNodeIndexOutOfRange();
    CaseXfMesh_Create_RejectsConnectivityLengthMismatch();
    CaseXfMesh_Create_RejectsCoincidentNodes();
    CaseXfMesh_Create_RejectsDegenerateElement();
    CaseXfMesh_Create_RejectsNonManifoldEdge();
    CaseXfMesh_Create_FailureLeavesOutParamUntouched();
    CaseXfMesh_Create_SucceedsOnValidMesh();

    // ── XfMesh_AskGen ──
    CaseXfMesh_AskGen_ReturnsOneForFreshMesh();
    CaseXfMesh_AskGen_RejectsNullArgs();
    CaseXfMesh_AskGen_FailureLeavesOutParamUntouched();
    CaseXfMesh_AskGen_IsDeterministic();

    // ── XfMesh_Stats ──
    CaseXfMesh_Stats_ReportsSixFieldsExactly();
    CaseXfMesh_Stats_RejectsNullArgs();
    CaseXfMesh_Stats_FailureLeavesOutParamUntouched();
    CaseXfMesh_Stats_IsDeterministic();

    // ── XfMesh_Bounds ──
    CaseXfMesh_Bounds_MatchesCoordinatesBitwise();
    CaseXfMesh_Bounds_AllowsNullMinOrMax();
    CaseXfMesh_Bounds_RejectsNullArgs();
    CaseXfMesh_Bounds_FailureLeavesOutParamsUntouched();
    CaseXfMesh_Bounds_IsDeterministic();

    // ── XfMesh_DofMap ──
    CaseXfMesh_DofMap_BuildsTwoIndependentMappings();
    CaseXfMesh_DofMap_RejectsNullArgs();
    CaseXfMesh_DofMap_StructuralRotationIsSixPerNode();
    CaseXfMesh_DofMap_UnsupportedFieldSetIsNotImplemented();

    // ── XfDofMap_Count ──
    CaseXfDofMap_Count_ReportsFieldSetWidth();
    CaseXfDofMap_Count_RejectsNullArgs();
    CaseXfDofMap_Count_FailureLeavesOutParamUntouched();

    // ── XfMesh_Destroy（重复销毁**放最后**：它一旦崩，末行汇总会丢）──
    CaseXfMesh_Destroy_NullHandleIsNoOp();
    std::printf("[pre-probe] asserts=%d failed=%d\n", XfTest::Count(), XfTest::FailCount());
    CaseXfMesh_Destroy_DoubleDestroyIsSafe();

    // · **零 fatal 诊断**：内核自洽守卫一旦触发必在这里显形
    int32_t fatal = 0;
    int32_t serious = 0;
    int32_t warning = 0;
    (void)XfDiag_Count(&fatal, &serious, &warning);
    XF_ASSERT_EQ(fatal, 0);

    XfTest::Report("Unit/Mesh/Core");
    // ⏳ 待兑现条目数（**不计入**上行的断言数/失败数 ⇒ 但必须**可见**）
    std::printf("[Unit/Mesh/Core] pending-items=%d（rev2 起四项校验**已兑现** ⇒ 归零）\n",
                PendingItems());
    std::fflush(stdout);
    return XfTest::FailCount() == 0 ? 0 : 1;
}
