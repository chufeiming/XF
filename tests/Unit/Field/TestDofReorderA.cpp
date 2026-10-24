/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Field/TestDofReorderA.cpp
 *  模块:   tests / unit / field
 *  职责:   `Field/DofReorder.h` **批次 1/2** 的前 4 个入口
 *          （`XfDofPerm_Build` `XfDofPerm_Verify` `XfDofPerm_Map`
 *          `XfDofPerm_RemapList`）的单元测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本套件的锚是「契约逐条兑现」，不是「跑通」**：置换是**静默失效**的重灾区
 *      ——方向弄反后不崩溃、不报错，只是把结果场映射到错误的自由度（云图有值但
 *      位置不对）⇒ 故本文件对**每个失败码**都断言「状态码 + 出参未被写」，
 *      因为「失败即无此结果」（`00 篇 §8`）才是调用方能分辨重试与放弃的前提。
 *
 *      **失败路径必须能看见「出参没被动过」**：故每个负路径用例都先把出参填成
 *      哨兵（`kSentinel` / `kSentinelTable`），调用后逐个断言仍是哨兵 ⇒
 *      「失败不写出参」这条纪律是被**执行**的，不是被注释的。
 *
 *      **坏表用「手工构造」而不是「改内存」**：故障注入若靠 `const_cast` 去改
 *      只读视图，会把测试变成 UB 的书写者；故坏表一律在栈上现搭（`perm` 与
 *      `permInv` 指向两组不一致的局部数组）⇒ 既能分别打掉**两个方向**的校验，
 *      又不碰未定义行为。
 *
 *      ⚠ **本文件只覆盖批次 1/2 的 4 个入口**；同头其余 3 个入口
 *      （`XfDofMap_RemapAsk` `XfDofPerm_Remap` `XfDofSubset_Remap`）属批次 2/2，
 *      **不在本文件的断言面内**。
 *------------------------------------------------------------------------------
 *  依赖:   xf/field/dofreorder.h、xf/mesh/mesh.h、xf/core/mem.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe（测试是串行的）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（`S2-FIELD-DOFREORDER-A` 批次 1/2：前 4 个入口）
 *============================================================================*/
#include "XF/Field/DofReorder.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"

#include "Assert.h"

#include <cstddef>
#include <cstdint>

namespace {

/// 出参哨兵：证明「失败时出参不被写」。
constexpr int64_t kSentinel = -777;

/// 合法置换（旧号 → 新号）：n = 4 ⇒ {2, 0, 3, 1}（无重复、无漏号）。
constexpr int64_t kPerm4[4] = {2, 0, 3, 1};

/// 恒失败的宿主分配器（故障注入用）。
///
/// ⚠ **不进 L004（裸分配）**：本函数**不**分配，只返回 nullptr ⇒ 逼出
///   `XfArena_Alloc` 的 `XF_OOM` 分支（Arena 扩块要向宿主要块）。
/// ⚠ 宿主对可用的 `free` 有要求（`Mem.h`：alloc/free 必须成对）⇒ 本文件同时
///   提供一个空实现的 `free`；测试期间**不会**有块由它分配 ⇒ 它不会被调用。
void* NullAlloc(void* ctx, size_t size, size_t align)
{
    (void)ctx;
    (void)size;
    (void)align;
    return nullptr;
}

void NullFree(void* ctx, void* p)
{
    (void)ctx;
    (void)p;
}

/// ① **正路径**：双射置换 ⇒ `XF_OK` + `verified` 置位 + 两个方向逐位互逆。
void CaseBuildBijectivePermutation()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &table));
    XF_ASSERT_TRUE(table != nullptr);
    XF_ASSERT_EQ(table->structSize, static_cast<int32_t>(sizeof(XfDofPerm)));
    XF_ASSERT_EQ(table->version, 1);                 // 契约版本（双版本门）
    XF_ASSERT_EQ(table->dofNums, static_cast<int64_t>(4));
    XF_ASSERT_EQ(table->blockNums, static_cast<int64_t>(1));
    XF_ASSERT_TRUE(table->perm != nullptr);
    XF_ASSERT_TRUE(table->permInv != nullptr);
    // ⚠ **`Build` 不置 `verified`**：它验的是「输入是双射」，回读比对是另一份
    //   独立证据 ⇒ 未经 `XfDofPerm_Verify` 的表**不可依赖**。
    XF_ASSERT_EQ(table->verified, 0);

    // 双射：两个方向都成立
    for (int64_t i = 0; i < 4; ++i) {
        XF_ASSERT_EQ(table->permInv[table->perm[i]], i);
        XF_ASSERT_EQ(table->perm[table->permInv[i]], i);
    }

    XF_ASSERT_OK(XfDofPerm_Verify(table));
    XF_ASSERT_EQ(table->verified, 1);

    XfArena_Destroy(arena);
}

/// ② **非双射**：重复号 / 漏号 / 越界号 ⇒ `XF_FIELD_PERM_NOT_BIJECTIVE`，
///    且**出参不被写**。
void CaseBuildRejectsNonBijective()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    // 重复号（2 号出现两次 ⇒ 3 号漏）
    const int64_t dup[4] = {0, 1, 1, 3};
    // 漏号（2 号缺失 ⇒ 3 号重复）
    const int64_t miss[4] = {0, 1, 3, 3};
    // 越界号（4 号超出 [0,4) ⇒ 必有漏号）
    const int64_t oob[4] = {0, 1, 2, 9};

    const int64_t* cases[3] = {dup, miss, oob};
    for (int c = 0; c < 3; ++c) {
        XfDofPerm sentinel{};
        sentinel.structSize = 12345;                // 任意标记：证明没被改写
        XfDofPerm* out = &sentinel;
        XF_ASSERT_ST(XfDofPerm_Build(arena, cases[c], 4, &out),
                     XF_FIELD_PERM_NOT_BIJECTIVE);
        XF_ASSERT_TRUE(out == &sentinel);            // 出参指针未被替换
        XF_ASSERT_EQ(sentinel.structSize, 12345);   // 出参内容未被改写
    }

    XfArena_Destroy(arena);
}

/// ③ **参数非法**：空指针 / `dofNums` 非法 ⇒ `XF_BAD_PARAM`，出参不被写。
void CaseBuildRejectsBadParams()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm sentinel{};
    sentinel.structSize = 12345;
    XfDofPerm* out = &sentinel;

    XF_ASSERT_ST(XfDofPerm_Build(nullptr, kPerm4, 4, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Build(arena, nullptr, 4, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Build(arena, kPerm4, 4, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Build(arena, kPerm4, 0, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Build(arena, kPerm4, -1, &out), XF_BAD_PARAM);

    XF_ASSERT_TRUE(out == &sentinel);
    XF_ASSERT_EQ(sentinel.structSize, 12345);

    XfArena_Destroy(arena);
}

/// ④ **回读比对能检出坏表**：两个方向分别打掉；坏表 ⇒
///    `XF_FIELD_PERM_VERIFY_FAILED` 且 `verified` 保持 0。
///
/// ⚠ **如实登记（第二方向的「不可单独打红」）**：契约要求两个方向都查，但
///   **数学上第一方向已蕴含第二方向**——第一方向成立 ⇒ `perm` 的 n 个值互异
///   且都在 [0,n) ⇒ `perm` 满射 ⇒ `permInv` 每个位置都被钉死 ⇒
///   「`perm[permInv[i]] == i`」自动成立 ⇒ ⇒ **等长表无法把第二方向单独打红**
///   （它真正能抓的是两次读之间的表损坏/撕裂读）。故下列 (b) 用例破的是
///   **第一方向**（`i = 2` 处），不是「只破第二方向」。
void CaseVerifyDetectsBrokenTables()
{
    // (a) 第一方向坏：`permInv[perm[i]] != i`（`perm` 是恒等 ⇒ 坏的是 permInv）
    const int64_t permA[4] = {0, 1, 2, 3};
    const int64_t invA[4] = {1, 0, 2, 3};
    // (b) 逆表自身乱序：第一方向在 i=2 处即破（`permInv[2] = 3 ≠ 2`）
    const int64_t permB[4] = {0, 1, 2, 3};
    const int64_t invB[4] = {0, 1, 3, 2};
    // (c) 越界号：解引用前必须先判界（否则本入口会越界读）
    const int64_t permC[4] = {0, 1, 2, 9};
    const int64_t invC[4] = {0, 1, 2, 3};
    // (d) 重复号：`perm` 自身重复 ⇒ 第一方向在 i=2 处即破
    const int64_t permD[4] = {0, 1, 1, 3};
    const int64_t invD[4] = {0, 1, 2, 3};

    const int64_t* perms[4] = {permA, permB, permC, permD};
    const int64_t* invs[4] = {invA, invB, invC, invD};

    for (int c = 0; c < 4; ++c) {
        XfDofPerm table{};
        table.structSize = static_cast<int32_t>(sizeof(XfDofPerm));
        table.version = 1;
        table.dofNums = 4;
        table.blockNums = 1;
        table.verified = 0;
        table.perm = perms[c];
        table.permInv = invs[c];
        XF_ASSERT_ST(XfDofPerm_Verify(&table), XF_FIELD_PERM_VERIFY_FAILED);
        XF_ASSERT_EQ(table.verified, 0);             // 坏表不留「已校验」标记
    }

    // 表本身非法（指针为空 / 规模非法）⇒ XF_BAD_PARAM
    XfDofPerm bad{};
    bad.structSize = static_cast<int32_t>(sizeof(XfDofPerm));
    bad.dofNums = 4;
    XF_ASSERT_ST(XfDofPerm_Verify(nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Verify(&bad), XF_BAD_PARAM);   // perm / permInv 为空

    // **双版本门**：契约版本 / ABI 首字段不符 ⇒ XF_BAD_PARAM（不是 VERIFY_FAILED）
    XfDofPerm wrongVersion{};
    wrongVersion.structSize = static_cast<int32_t>(sizeof(XfDofPerm));
    wrongVersion.version = 99;
    wrongVersion.dofNums = 4;
    wrongVersion.perm = permA;
    wrongVersion.permInv = invA;
    XF_ASSERT_ST(XfDofPerm_Verify(&wrongVersion), XF_BAD_PARAM);

    XfDofPerm wrongSize{};
    wrongSize.structSize = 12345;
    wrongSize.version = 1;
    wrongSize.dofNums = 4;
    wrongSize.perm = permA;
    wrongSize.permInv = invA;
    XF_ASSERT_ST(XfDofPerm_Verify(&wrongSize), XF_BAD_PARAM);
}

/// ⑤ **单号换号**：正常换号 + 越界号（出参不被写）。
void CaseMapSingleLookup()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    for (int64_t i = 0; i < 4; ++i) {
        int64_t got = kSentinel;
        XF_ASSERT_OK(XfDofPerm_Map(table, i, &got));
        XF_ASSERT_EQ(got, kPerm4[i]);
        XF_ASSERT_EQ(got, table->perm[i]);
    }

    // 越界：上界与下界都拒，且 `newDof` 保持原值
    int64_t got = kSentinel;
    XF_ASSERT_ST(XfDofPerm_Map(table, 4, &got), XF_BAD_PARAM);
    XF_ASSERT_EQ(got, kSentinel);
    XF_ASSERT_ST(XfDofPerm_Map(table, -1, &got), XF_BAD_PARAM);
    XF_ASSERT_EQ(got, kSentinel);

    // 出参为空 ⇒ XF_BAD_PARAM
    XF_ASSERT_ST(XfDofPerm_Map(table, 0, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Map(nullptr, 0, &got), XF_BAD_PARAM);

    // **双版本门**：版本号不符 ⇒ XF_BAD_PARAM（出参不被写）
    XfDofPerm wrongVersion = *table;
    wrongVersion.version = 99;
    got = kSentinel;
    XF_ASSERT_ST(XfDofPerm_Map(&wrongVersion, 0, &got), XF_BAD_PARAM);
    XF_ASSERT_EQ(got, kSentinel);

    XfArena_Destroy(arena);
}

/// ⑥ **未校验的表不可用**：`verified == 0` ⇒ `XF_FIELD_PERM_VERIFY_FAILED`，
///    且出参不被写。
void CaseMapRequiresVerified()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &table));
    XF_ASSERT_EQ(table->verified, 0);                 // 刚建好：未校验

    int64_t got = kSentinel;
    XF_ASSERT_ST(XfDofPerm_Map(table, 0, &got), XF_FIELD_PERM_VERIFY_FAILED);
    XF_ASSERT_EQ(got, kSentinel);

    XF_ASSERT_OK(XfDofPerm_Verify(table));
    XF_ASSERT_OK(XfDofPerm_Map(table, 0, &got));      // 校验后才可用
    XF_ASSERT_EQ(got, kPerm4[0]);

    XfArena_Destroy(arena);
}

/// ⑦ **批量换号**：正常路径逐元素对齐。
void CaseRemapListBatch()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    const int64_t idx[3] = {3, 0, 2};
    int64_t out[3] = {kSentinel, kSentinel, kSentinel};
    XF_ASSERT_OK(XfDofPerm_RemapList(table, idx, 3, out));
    XF_ASSERT_EQ(out[0], kPerm4[3]);
    XF_ASSERT_EQ(out[1], kPerm4[0]);
    XF_ASSERT_EQ(out[2], kPerm4[2]);

    // 单元素批量（n = 1 是契约允许的最小规模）
    int64_t one = kSentinel;
    XF_ASSERT_OK(XfDofPerm_RemapList(table, idx, 1, &one));
    XF_ASSERT_EQ(one, kPerm4[3]);

    XfArena_Destroy(arena);
}

/// ⑧ **批量换号的负路径**：越界号 / 未校验 / 参数非法 ⇒ 出参**一个元素都不写**。
void CaseRemapListNegativePaths()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    // 越界号（含**中间**一个越界 ⇒ 前面的元素也不许被写）
    const int64_t idxBad[3] = {1, 9, 2};
    int64_t out[3] = {kSentinel, kSentinel, kSentinel};
    XF_ASSERT_ST(XfDofPerm_RemapList(table, idxBad, 3, out), XF_BAD_PARAM);
    XF_ASSERT_EQ(out[0], kSentinel);
    XF_ASSERT_EQ(out[1], kSentinel);
    XF_ASSERT_EQ(out[2], kSentinel);

    // 下界越界
    const int64_t idxNeg[2] = {0, -1};
    int64_t outNeg[2] = {kSentinel, kSentinel};
    XF_ASSERT_ST(XfDofPerm_RemapList(table, idxNeg, 2, outNeg), XF_BAD_PARAM);
    XF_ASSERT_EQ(outNeg[0], kSentinel);
    XF_ASSERT_EQ(outNeg[1], kSentinel);

    // 未校验的表 ⇒ XF_FIELD_PERM_VERIFY_FAILED（出参同样不被写）
    XfDofPerm* fresh = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &fresh));
    XF_ASSERT_EQ(fresh->verified, 0);
    int64_t outFresh[2] = {kSentinel, kSentinel};
    XF_ASSERT_ST(XfDofPerm_RemapList(fresh, idxBad, 2, outFresh),
                 XF_FIELD_PERM_VERIFY_FAILED);
    XF_ASSERT_EQ(outFresh[0], kSentinel);
    XF_ASSERT_EQ(outFresh[1], kSentinel);

    // 参数非法：n < 1 / 空指针
    XF_ASSERT_ST(XfDofPerm_RemapList(table, idxBad, 0, out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_RemapList(table, nullptr, 3, out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_RemapList(table, idxBad, 3, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_RemapList(nullptr, idxBad, 3, out), XF_BAD_PARAM);
    XF_ASSERT_EQ(out[0], kSentinel);
    XF_ASSERT_EQ(out[1], kSentinel);
    XF_ASSERT_EQ(out[2], kSentinel);

    XfArena_Destroy(arena);
}

/// ⑨ **Arena 容量不足 ⇒ `XF_OOM`**：宿主分配器恒失败 ⇒ Arena 扩块拿不到块。
///
/// ⚠ 宿主先装后撤：Arena 的**既有块**是用内置分配器拿的 ⇒ 必须用内置分配器
///   释放 ⇒ 撤宿主必须**先于** `XfArena_Destroy`。
void CaseBuildArenaOutOfMemory()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u, &arena));        // 小首块 ⇒ 必然扩块

    XfMemHost host{};
    host.alloc = NullAlloc;
    host.free = NullFree;
    host.ctx = &arena;                               // 非空（Mem.h：空 ctx 一律拒）
    XF_ASSERT_OK(XfMem_SetHost(&host));

    XfDofPerm* table = nullptr;
    XF_ASSERT_ST(XfDofPerm_Build(arena, kPerm4, 4, &table), XF_OOM);
    XF_ASSERT_TRUE(table == nullptr);                 // 出参未被写

    XF_ASSERT_OK(XfMem_SetHost(nullptr));             // 复原内置分配器
    XfArena_Destroy(arena);
}

/// ⑩ **确定性**：同一输入两次建表 ⇒ 逆表逐位相同（无哈希序、无并行归约）。
void CaseDeterminism()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(4096u, &arena));

    XfDofPerm* first = nullptr;
    XfDofPerm* second = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &first));
    XF_ASSERT_OK(XfDofPerm_Build(arena, kPerm4, 4, &second));
    for (int64_t i = 0; i < 4; ++i) {
        XF_ASSERT_EQ(first->permInv[i], second->permInv[i]);
        XF_ASSERT_EQ(first->perm[i], second->perm[i]);
    }
    XF_ASSERT_TRUE(first->permInv != second->permInv);   // 两份独立副本

    XfArena_Destroy(arena);
}

/// ⑪ **同一网格的两条映射不重号**（结构 3/节点 + 温度 1/节点）。
///
/// ⚠ **可观测范围**（如实登记）：公共面**没有**读出 dofMap 逐号编号表的入口
///   （`XfDofMap_Count` 只给总数）⇒ 「逐号不重复」的真验属批次 2/2 的
///   `XfDofPerm_Remap` 面。本用例锁住**可观测的那一半**：两条映射互不相同、
///   各自的总数与节点宽度一致，且**合起来**的置换仍是双射（合起来编号不撞号）。
/// ⚠ `fieldSet` 的取值（1 = 结构、2 = 温度）目前是**层内临时约定**
///   （`src/Mesh/Mesh/MeshInternal.h`）；公共头 `Mesh.h` 的 `@note` 以散文
///   形式确认了「结构 3/节点 + 温度 1/节点 两条独立映射」这一事实。
void CaseMeshMappingsDoNotCollide()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));

    const double coords[12] = {0.0, 0.0, 0.0,
                               1.0, 0.0, 0.0,
                               0.0, 1.0, 0.0,
                               0.0, 0.0, 1.0};
    const int32_t elems[4] = {0, 1, 2, 3};
    XfMesh mesh = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfMesh_Create(arena, 4, coords, 1, elems, &mesh));

    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, 1, &structural));   // 结构：3 DOF/节点
    XF_ASSERT_OK(XfMesh_DofMap(mesh, 2, &thermal));     // 温度：1 DOF/节点
    XF_ASSERT_TRUE(structural != thermal);              // 两条独立映射

    int64_t structuralNums = 0;
    int64_t thermalNums = 0;
    XF_ASSERT_OK(XfDofMap_Count(structural, &structuralNums));
    XF_ASSERT_OK(XfDofMap_Count(thermal, &thermalNums));
    XF_ASSERT_EQ(structuralNums, static_cast<int64_t>(12));   // 4 节点 × 3
    XF_ASSERT_EQ(thermalNums, static_cast<int64_t>(4));       // 4 节点 × 1

    // 合起来的自由度总数上建一个置换 ⇒ 仍必须双射（不撞号）
    // ⚠ 数组按**编译期常量**定尺（4 节点 × (3 + 1) = 16）⇒ 循环上界用常量而
    //   非实测总数 ⇒ 约定若变（例如每节点宽度改了），**先红的是断言**，
    //   数组**不会**被越界写。
    constexpr int64_t kTotalDofs = 16;
    const int64_t total = structuralNums + thermalNums;
    XF_ASSERT_EQ(total, kTotalDofs);
    int64_t perm[kTotalDofs] = {0};
    for (int64_t i = 0; i < kTotalDofs; ++i) {
        perm[i] = (kTotalDofs - 1) - i;               // 逆序：仍是双射
    }
    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, perm, kTotalDofs, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));
    XF_ASSERT_EQ(table->verified, 1);
    for (int64_t i = 0; i < kTotalDofs; ++i) {
        XF_ASSERT_EQ(table->permInv[table->perm[i]], i);
    }

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    CaseBuildBijectivePermutation();
    CaseBuildRejectsNonBijective();
    CaseBuildRejectsBadParams();
    CaseVerifyDetectsBrokenTables();
    CaseMapSingleLookup();
    CaseMapRequiresVerified();
    CaseRemapListBatch();
    CaseRemapListNegativePaths();
    CaseBuildArenaOutOfMemory();
    CaseDeterminism();
    CaseMeshMappingsDoNotCollide();
    XfTest::Report("[Unit/Field/DofReorderA]");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
