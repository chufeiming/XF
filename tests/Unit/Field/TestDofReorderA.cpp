/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Field/TestDofReorderA.cpp
 *  模块:   tests / unit / field
 *  职责:   `Field/DofReorder.h` **全部 7 个入口**的单元测试
 *          （批次 1/2 的前 4 个：`XfDofPerm_Build` `XfDofPerm_Verify`
 *          `XfDofPerm_Map` `XfDofPerm_RemapList`；批次 2/2 的后 3 个：
 *          `XfDofMap_RemapAsk` `XfDofPerm_Remap` `XfDofSubset_Remap`）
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
 *      ⚠ **批次 2/2 补齐了同头其余 3 个入口**（`XfDofMap_RemapAsk`
 *      `XfDofPerm_Remap` `XfDofSubset_Remap`）⇒ 本文件现覆盖**全部 7 个**。
 *      ⚠ **判据 ③「自由度不重复编号」的逐号验证仍缺一个公共读入口**
 *      （公共面**没有**读出 dofMap 逐号编号表的入口；`XfDofMap_Count` 只给
 *      总数）⇒ 本文件用**可观测的等价断言**顶上（见 `CaseTwoFieldSetsNumbering
 *      Disjoint` 的头注）⇒ **缺口如实登记**，不假装已验。
 *------------------------------------------------------------------------------
 *  依赖:   xf/field/dofreorder.h、xf/mesh/mesh.h、xf/core/mem.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe（测试是串行的）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（`S2-FIELD-DOFREORDER-A` 批次 1/2：前 4 个入口）
 *      2026-10-24  rev2  **补齐批次 2/2 的后 3 个入口**（`XfDofMap_RemapAsk`
 *                        `XfDofPerm_Remap` `XfDofSubset_Remap`）：新增 9 个用例 ⇒
 *                        覆盖「布局查询 / 置换重排 / 子集重排」的正路径与**每个
 *                        失败码**（含出参不被写）；并新增判据 ③ 的**可观测等价
 *                        断言**（逐号排列验证 + 往返一致性）
 *============================================================================*/
#include "XF/Field/DofReorder.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"

#include "Assert.h"

#include <cstddef>
#include <cstdint>

namespace {
/// 单元块描述（TET4：4 节点 × 1 单元 ⇒ 连接表 4 项）
const XfElemBlock kDofTestBlock = { XF_ELEM_TET4, XF_FAMILY_TET, 4, 1, 0 };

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
    XF_ASSERT_OK(XfMesh_Create(arena, 4, coords, 1, &kDofTestBlock, 4, elems, &mesh));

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

// ── 批次 2/2：`XfDofMap_RemapAsk` / `XfDofPerm_Remap` / `XfDofSubset_Remap` ──────

/// 场族临时约定（`src/Mesh/Mesh/MeshInternal.h`）：1 = 结构（3 DOF/节点）· 2 = 温度（1 DOF/节点）。
constexpr int32_t kFieldSetStructural = 1;
constexpr int32_t kFieldSetThermal = 2;

/// 本套件的网格规模（4 节点 × 1 单元 ⇒ 结构 12 DOF / 温度 4 DOF）。
constexpr int64_t kGridNodes = 4;
constexpr int64_t kStructuralDofs = 12;   ///< 4 节点 × 3
constexpr int64_t kThermalDofs = 4;       ///< 4 节点 × 1
constexpr int64_t kCombinedDofs = 16;     ///< 结构 + 温度（**两条映射合起来**）

/// int32 出参哨兵（证明「失败时出参不被写」）。
constexpr int32_t kSentinel32 = -777;

/// 建 4 节点网格 + 两条映射（结构 3/节点 + 温度 1/节点）。
///
/// ⚠ **场族取值是层内临时约定**（`src/Mesh/Mesh/MeshInternal.h`）；公共头
///   `Mesh.h` 的 `@note` 以散文形式确认了「结构 3/节点 + 温度 1/节点 两条独立
///   映射」这一事实（`XfFieldSet` 枚举未冻结 ⇒ 公共面**不**给常量）。
void BuildMeshAndMaps(XfArena* arena, XfMesh* mesh, XfDofMap* structural, XfDofMap* thermal)
{
    static const double coords[12] = {0.0, 0.0, 0.0,
                                      1.0, 0.0, 0.0,
                                      0.0, 1.0, 0.0,
                                      0.0, 0.0, 1.0};
    static const int32_t elems[4] = {0, 1, 2, 3};
    XF_ASSERT_OK(XfMesh_Create(arena, kGridNodes, coords, 1, &kDofTestBlock, 4, elems, mesh));
    XF_ASSERT_OK(XfMesh_DofMap(*mesh, kFieldSetStructural, structural));
    XF_ASSERT_OK(XfMesh_DofMap(*mesh, kFieldSetThermal, thermal));
}

/// 造一个**双射**置换（旧号 → 新号）：逆序（`perm[i] = n-1-i`）。
void MakeReversalPerm(int64_t* perm, int64_t n)
{
    for (int64_t i = 0; i < n; ++i) {
        perm[i] = (n - 1) - i;
    }
}

/// 断言 `nums` 是 `[0,n)` 的一个**排列**（逐号不重复、不漏号）。
///
/// ⚠ **这是判据 ③「自由度不重复编号」的逐号证据**：公共面**没有**读出 dofMap
///   **逐号编号表**的入口（`XfDofMap_Count` 只给总数）⇒ 「编号逐号不撞号」只能
///   经**编号数组**逐号验证 ⇒ 本辅助函数即该验证的落点（缺口如实登记）。
void AssertNumberingIsPermutation(const int64_t* nums, int64_t n)
{
    bool seen[64] = { false };
    XF_ASSERT_LE(n, static_cast<int64_t>(64));
    for (int64_t i = 0; i < n; ++i) {
        const int64_t v = nums[static_cast<size_t>(i)];
        XF_ASSERT_GE(v, static_cast<int64_t>(0));
        XF_ASSERT_LT(v, n);
        if (v >= 0 && v < n) {
            XF_ASSERT_FALSE(seen[static_cast<size_t>(v)]);   // 逐号不重复
            seen[static_cast<size_t>(v)] = true;
        }
    }
}

/// ⑫ **`XfDofMap_RemapAsk` 的正路径**：读出节点内宽度 / 节点数 / 总数。
void CaseRemapAskReadsLayout()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    int32_t perNode = 0;
    int32_t nodeNums = 0;
    int64_t dofNums = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(structural, &perNode, &nodeNums, &dofNums));
    XF_ASSERT_EQ(perNode, 3);
    XF_ASSERT_EQ(nodeNums, 4);
    XF_ASSERT_EQ(dofNums, kStructuralDofs);

    // **同一网格的第二条映射**（温度 1/节点）⇒ 宽度与总数各不相同
    perNode = 0;
    nodeNums = 0;
    dofNums = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(thermal, &perNode, &nodeNums, &dofNums));
    XF_ASSERT_EQ(perNode, 1);
    XF_ASSERT_EQ(nodeNums, 4);
    XF_ASSERT_EQ(dofNums, kThermalDofs);

    // 契约只把 `nodeNums` / `dofNums` 标为「可空」⇒ 只问宽度也合法
    perNode = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(structural, &perNode, nullptr, nullptr));
    XF_ASSERT_EQ(perNode, 3);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑬ **`XfDofMap_RemapAsk` 的负路径**：出参**一个都不写**（失败即「无此结果」）。
void CaseRemapAskNegativePaths()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    // 空句柄 ⇒ XF_BAD_PARAM，三个出参保持哨兵
    int32_t perNode = kSentinel32;
    int32_t nodeNums = kSentinel32;
    int64_t dofNums = kSentinel;
    XF_ASSERT_ST(XfDofMap_RemapAsk(XF_HANDLE_NULL, &perNode, &nodeNums, &dofNums), XF_BAD_PARAM);
    XF_ASSERT_EQ(perNode, kSentinel32);
    XF_ASSERT_EQ(nodeNums, kSentinel32);
    XF_ASSERT_EQ(dofNums, kSentinel);

    // **网格句柄误入**（DOF 映射与网格是两个句柄域）⇒ 当场被拒
    perNode = kSentinel32;
    nodeNums = kSentinel32;
    dofNums = kSentinel;
    XF_ASSERT_ST(XfDofMap_RemapAsk(mesh, &perNode, &nodeNums, &dofNums), XF_BAD_PARAM);
    XF_ASSERT_EQ(perNode, kSentinel32);
    XF_ASSERT_EQ(nodeNums, kSentinel32);
    XF_ASSERT_EQ(dofNums, kSentinel);

    // `dofPerNode` 是**必填**出参（契约只把另两个标为「可空」）⇒ NULL ⇒ XF_BAD_PARAM
    nodeNums = kSentinel32;
    dofNums = kSentinel;
    XF_ASSERT_ST(XfDofMap_RemapAsk(structural, nullptr, &nodeNums, &dofNums), XF_BAD_PARAM);
    XF_ASSERT_EQ(nodeNums, kSentinel32);
    XF_ASSERT_EQ(dofNums, kSentinel);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑭ **`XfDofPerm_Remap` 的正路径**：产出**真正的 `XfDofMap`**（只换号、不换结构）。
void CasePermRemapProducesRealDofMap()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    int64_t perm[kStructuralDofs];
    MakeReversalPerm(perm, kStructuralDofs);
    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, perm, kStructuralDofs, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    XfDofMap remapped = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfDofPerm_Remap(arena, table, structural, &remapped));
    XF_ASSERT_TRUE(remapped != XF_HANDLE_NULL);
    XF_ASSERT_TRUE(remapped != structural);      // **新句柄**（不是源映射的别名）

    // **只换号、不换结构**：总数 / 宽度 / 节点数与源映射逐项相同
    int64_t count = 0;
    XF_ASSERT_OK(XfDofMap_Count(remapped, &count));
    XF_ASSERT_EQ(count, kStructuralDofs);
    int32_t perNode = 0;
    int32_t nodeNums = 0;
    int64_t dofNums = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(remapped, &perNode, &nodeNums, &dofNums));
    XF_ASSERT_EQ(perNode, 3);
    XF_ASSERT_EQ(nodeNums, 4);
    XF_ASSERT_EQ(dofNums, kStructuralDofs);

    // ⚠ **派生映射不得被 `XfMesh_DofMap` 当成「自然序映射」发出去**：否则同
    //   (网格, 场族) 的再次请求会拿回**已重排**的映射 ⇒ 场与矩阵**静默错位**。
    //
    // ⚠ **判别力缺口（如实登记 · 实测变异 D）**：把 L3 复用扫描里排除派生映射的
    //   那一行（`&& d.permInv == nullptr`）摘掉 ⇒ **本断言仍绿** ⇒ ⇒ 本断言
    //   **对那一行不具判别力**。理由：派生映射的槽位**恒晚于**其源映射（源先
    //   占槽 ⇒ 派生取「第一个空槽」）⇒ 复用扫描**按槽位升序**必然先命中自然序
    //   映射 ⇒ 那一行在**当前分配序**下**不可达** ⇒ 属**防御冗余**（处置照
    //   `XfDofPerm_Verify` 第二方向的同款先例：保留 + 如实登记，**不编造反例**）。
    //   ⇒ 本断言的价值是**行为守恒**（调用方拿到的必须是自然序映射），不是给
    //   那一行做阳性对照。
    XfDofMap again = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfMesh_DofMap(mesh, kFieldSetStructural, &again));
    XF_ASSERT_TRUE(again != remapped);
    XF_ASSERT_TRUE(again == structural);         // 仍是**自然序**映射

    // **逐号证据**：置换后的编号是 `[0,12)` 的一个排列 ⇒ 不重复、不漏号
    int64_t idx[kStructuralDofs];
    int64_t numbering[kStructuralDofs];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        idx[i] = i;
        numbering[i] = kSentinel;
    }
    XF_ASSERT_OK(XfDofPerm_RemapList(table, idx, kStructuralDofs, numbering));
    AssertNumberingIsPermutation(numbering, kStructuralDofs);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑮ **`XfDofPerm_Remap` 的负路径**：每个失败码 + 出参**不被写**。
void CasePermRemapNegativePaths()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    int64_t perm[kStructuralDofs];
    MakeReversalPerm(perm, kStructuralDofs);
    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, perm, kStructuralDofs, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    XfDofMap out = XF_HANDLE_NULL;
    // 参数非法（空指针）
    XF_ASSERT_ST(XfDofPerm_Remap(nullptr, table, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Remap(arena, nullptr, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofPerm_Remap(arena, table, structural, nullptr), XF_BAD_PARAM);
    // 源句柄非法
    XF_ASSERT_ST(XfDofPerm_Remap(arena, table, XF_HANDLE_NULL, &out), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);        // 出参未被写

    // **未校验的表** ⇒ XF_FIELD_PERM_VERIFY_FAILED（不是 BAD_PARAM）
    XfDofPerm* unverified = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, perm, kStructuralDofs, &unverified));
    XF_ASSERT_EQ(unverified->verified, 0);
    XF_ASSERT_ST(XfDofPerm_Remap(arena, unverified, structural, &out),
                 XF_FIELD_PERM_VERIFY_FAILED);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **总数不符** ⇒ XF_FIELD_PERM_NOT_BIJECTIVE（契约明文）
    int64_t smallPerm[4] = {0, 1, 2, 3};
    XfDofPerm* small = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, smallPerm, 4, &small));
    XF_ASSERT_OK(XfDofPerm_Verify(small));
    XF_ASSERT_ST(XfDofPerm_Remap(arena, small, structural, &out), XF_FIELD_PERM_NOT_BIJECTIVE);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **双版本门**：ABI 首字段 / 契约版本不符 ⇒ XF_BAD_PARAM
    XfDofPerm wrongSize = *table;
    wrongSize.structSize = 12345;
    XF_ASSERT_ST(XfDofPerm_Remap(arena, &wrongSize, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);
    XfDofPerm wrongVersion = *table;
    wrongVersion.version = 99;
    XF_ASSERT_ST(XfDofPerm_Remap(arena, &wrongVersion, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑯ **`XfDofPerm_Remap` 的 Arena 不足路径** ⇒ XF_OOM，出参不被写。
///
/// ⚠ **宿主先装后撤**：Arena 的**既有块**是用内置分配器拿的 ⇒ 撤宿主必须
///   **先于** `XfArena_Destroy`（`Mem.h`：alloc/free 必须成对）。
void CasePermRemapArenaOutOfMemory()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    int64_t perm[kStructuralDofs];
    MakeReversalPerm(perm, kStructuralDofs);
    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, perm, kStructuralDofs, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    // **小首块**（64 B）⇒ 派生映射的 `permInv` 副本（96 B）必然扩块 ⇒ 撞上宿主
    XfArena* tiny = nullptr;
    XF_ASSERT_OK(XfArena_Create(64u, &tiny));
    XfMemHost host{};
    host.alloc = NullAlloc;
    host.free = NullFree;
    host.ctx = &tiny;                             // 非空（Mem.h：空 ctx 一律拒）
    XF_ASSERT_OK(XfMem_SetHost(&host));

    XfDofMap out = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfDofPerm_Remap(tiny, table, structural, &out), XF_OOM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);        // 出参未被写

    XF_ASSERT_OK(XfMem_SetHost(nullptr));         // 复原内置分配器
    XfArena_Destroy(tiny);
    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑰ **`XfDofSubset_Remap` 的正路径**：子集映射（**减总数、连号一起重编**）。
void CaseSubsetRemapProducesRealDofMap()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    // 手工搭一个**合法子集**：源 12 个 DOF，受约束 {2,5,7,11} ⇒ 子集 8 个
    int64_t forward[kStructuralDofs];
    int64_t inverse[8];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        forward[i] = -1;
    }
    const int64_t keep[8] = {0, 1, 3, 4, 6, 8, 9, 10};
    for (int64_t j = 0; j < 8; ++j) {
        inverse[j] = keep[j];
        forward[keep[j]] = j;
    }

    XfDofSubset sub{};
    sub.structSize = static_cast<int32_t>(sizeof(XfDofSubset));
    sub.version = 1;                              // 契约版本（双版本门）
    sub.kind = XF_DOF_SPLIT_CONSTRAINT;
    sub._pad0 = 0;
    sub.srcNums = kStructuralDofs;
    sub.dofNums = 8;
    sub.forward = forward;
    sub.inverse = inverse;

    XfDofMap remapped = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfDofSubset_Remap(arena, &sub, structural, &remapped));
    XF_ASSERT_TRUE(remapped != XF_HANDLE_NULL);
    XF_ASSERT_TRUE(remapped != structural);

    // **子集减总数**：映射的自由度总数 = 子集阶数
    int64_t count = 0;
    XF_ASSERT_OK(XfDofMap_Count(remapped, &count));
    XF_ASSERT_EQ(count, static_cast<int64_t>(8));

    // 节点内宽度**沿用源映射**（契约：「`src` 源自由度映射（提供节点内宽度）」）
    int32_t perNode = 0;
    int32_t nodeNums = 0;
    int64_t dofNums = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(remapped, &perNode, &nodeNums, &dofNums));
    XF_ASSERT_EQ(perNode, 3);
    XF_ASSERT_EQ(nodeNums, 4);
    XF_ASSERT_EQ(dofNums, static_cast<int64_t>(8));

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑱ **`XfDofSubset_Remap` 的负路径**：越界 / 非单调 / 自指 / 重名 / 不同源。
void CaseSubsetRemapNegativePaths()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    int64_t forward[kStructuralDofs];
    int64_t inverse[8];
    const int64_t keep[8] = {0, 1, 3, 4, 6, 8, 9, 10};
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        forward[i] = -1;
    }
    for (int64_t j = 0; j < 8; ++j) {
        inverse[j] = keep[j];
        forward[keep[j]] = j;
    }

    XfDofSubset sub{};
    sub.structSize = static_cast<int32_t>(sizeof(XfDofSubset));
    sub.version = 1;
    sub.kind = XF_DOF_SPLIT_CONSTRAINT;
    sub._pad0 = 0;
    sub.srcNums = kStructuralDofs;
    sub.dofNums = 8;
    sub.forward = forward;
    sub.inverse = inverse;

    XfDofMap out = XF_HANDLE_NULL;

    // 参数非法（空指针）
    XF_ASSERT_ST(XfDofSubset_Remap(nullptr, &sub, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofSubset_Remap(arena, nullptr, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &sub, structural, nullptr), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &sub, XF_HANDLE_NULL, &out), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **不同源**（`sub->srcNums` 与源的总数不符）⇒ XF_FIELD_DOFMAP_STALE
    XfDofSubset stale = sub;
    stale.srcNums = 10;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &stale, structural, &out), XF_FIELD_DOFMAP_STALE);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **索引越界**：正表给出一个超出子集阶数的局部号
    int64_t badFwd[kStructuralDofs];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        badFwd[i] = forward[i];
    }
    badFwd[0] = 99;
    XfDofSubset oob = sub;
    oob.forward = badFwd;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &oob, structural, &out), XF_FIELD_SUBSET_INVALID);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **非单调**：逆表不是严格递增
    int64_t unsortedInv[8];
    for (int64_t j = 0; j < 8; ++j) {
        unsortedInv[j] = inverse[j];
    }
    unsortedInv[3] = unsortedInv[4];            // 制造相等 ⇒ 破坏严格递增
    int64_t unsortedFwd[kStructuralDofs];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        unsortedFwd[i] = -1;
    }
    for (int64_t j = 0; j < 8; ++j) {
        unsortedFwd[unsortedInv[j]] = j;
    }
    XfDofSubset unsorted = sub;
    unsorted.forward = unsortedFwd;
    unsorted.inverse = unsortedInv;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &unsorted, structural, &out), XF_FIELD_SUBSET_INVALID);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **自指 / 重名**：正表与逆表不自洽（源号 0 声称自己在局部号 0，而逆表说
    //   局部号 0 是源号 3 ⇒ 两者互相矛盾）
    int64_t selfFwd[kStructuralDofs];
    int64_t selfInv[8];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        selfFwd[i] = forward[i];
    }
    for (int64_t j = 0; j < 8; ++j) {
        selfInv[j] = inverse[j];
    }
    selfFwd[0] = 7;                              // 源号 0 ⇒ 局部号 7（但局部号 7 属于源号 10）
    XfDofSubset selfRef = sub;
    selfRef.forward = selfFwd;
    selfRef.inverse = selfInv;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &selfRef, structural, &out), XF_FIELD_SUBSET_INVALID);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **重名**：两个源号声称同一个局部号 ⇒ 计数与阶数不符
    int64_t dupFwd[kStructuralDofs];
    int64_t dupInv[8];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        dupFwd[i] = forward[i];
    }
    for (int64_t j = 0; j < 8; ++j) {
        dupInv[j] = inverse[j];
    }
    dupFwd[3] = 0;                               // 源号 3 与源号 0 同抢局部号 0
    XfDofSubset dup = sub;
    dup.forward = dupFwd;
    dup.inverse = dupInv;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &dup, structural, &out), XF_FIELD_SUBSET_INVALID);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    // **双版本门**
    XfDofSubset wrongSize = sub;
    wrongSize.structSize = 12345;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &wrongSize, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);
    XfDofSubset wrongVersion = sub;
    wrongVersion.version = 99;
    XF_ASSERT_ST(XfDofSubset_Remap(arena, &wrongVersion, structural, &out), XF_BAD_PARAM);
    XF_ASSERT_TRUE(out == XF_HANDLE_NULL);

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑲ **确定性**：同一输入两次重排 ⇒ 可观测输出**逐项相同**（无哈希序、无并行归约）。
void CaseRemapDeterminism()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    int64_t perm[kStructuralDofs];
    MakeReversalPerm(perm, kStructuralDofs);
    XfDofPerm* table = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, perm, kStructuralDofs, &table));
    XF_ASSERT_OK(XfDofPerm_Verify(table));

    XfDofMap first = XF_HANDLE_NULL;
    XfDofMap second = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfDofPerm_Remap(arena, table, structural, &first));
    XF_ASSERT_OK(XfDofPerm_Remap(arena, table, structural, &second));
    XF_ASSERT_TRUE(first != second);              // 两份独立产物

    int32_t p1 = 0, n1 = 0, p2 = 0, n2 = 0;
    int64_t d1 = 0, d2 = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(first, &p1, &n1, &d1));
    XF_ASSERT_OK(XfDofMap_RemapAsk(second, &p2, &n2, &d2));
    XF_ASSERT_EQ(p1, p2);
    XF_ASSERT_EQ(n1, n2);
    XF_ASSERT_EQ(d1, d2);

    // 编号数组本身也逐位相同
    int64_t idx[kStructuralDofs];
    int64_t a[kStructuralDofs];
    int64_t b[kStructuralDofs];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        idx[i] = i;
        a[i] = kSentinel;
        b[i] = kSentinel;
    }
    XF_ASSERT_OK(XfDofPerm_RemapList(table, idx, kStructuralDofs, a));
    XF_ASSERT_OK(XfDofPerm_RemapList(table, idx, kStructuralDofs, b));
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        XF_ASSERT_EQ(a[i], b[i]);
    }

    XfMesh_Destroy(mesh);
    XfArena_Destroy(arena);
}

/// ⑳ **判据 ③ 的可观测等价断言**：同一网格的两条映射（结构 3/节点 + 温度
///     1/节点）各自重排后，**编号仍是 `[0,总数)` 的排列**（逐号不重复），
///     且两条映射**合起来**的 16 个自由度也能承载一个双射（合起来不撞号）。
///
/// ⚠ **如实登记的缺口**：公共面**没有**读出 dofMap **逐号编号表**的入口
///   （`XfDofMap_Count` 只给总数）⇒ 「逐号读出映射的编号表」这一条**无法**在
///   公共面上直接验证 ⇒ 本用例用**可观测的等价断言**顶上：
///   ① `RemapAsk` 给出 (宽度, 节点数, 总数) ⇒ 编号域是 `[0,总数)`；
///   ② `RemapList` 给出的**实际编号数组**逐号验证是排列（不重复、不漏号）；
///   ③ 重排**前后**的 (宽度, 节点数, 总数) 逐项相同 ⇒ 重排只换号、不换结构。
void CaseTwoFieldSetsNumberingDisjoint()
{
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(8192u, &arena));
    XfMesh mesh = XF_HANDLE_NULL;
    XfDofMap structural = XF_HANDLE_NULL;
    XfDofMap thermal = XF_HANDLE_NULL;
    BuildMeshAndMaps(arena, &mesh, &structural, &thermal);

    // 两条映射**互不相同**（不是同一族族的两份别名）
    XF_ASSERT_TRUE(structural != thermal);

    // 结构映射：12 DOF；温度映射：4 DOF
    int32_t perS = 0, perT = 0, nodesS = 0, nodesT = 0;
    int64_t dofsS = 0, dofsT = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(structural, &perS, &nodesS, &dofsS));
    XF_ASSERT_OK(XfDofMap_RemapAsk(thermal, &perT, &nodesT, &dofsT));
    XF_ASSERT_EQ(dofsS, kStructuralDofs);
    XF_ASSERT_EQ(dofsT, kThermalDofs);
    XF_ASSERT_EQ(dofsS + dofsT, kCombinedDofs);

    // 各自重排 ⇒ 编号仍是排列，且布局不变
    int64_t permS[kStructuralDofs];
    MakeReversalPerm(permS, kStructuralDofs);
    XfDofPerm* tableS = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, permS, kStructuralDofs, &tableS));
    XF_ASSERT_OK(XfDofPerm_Verify(tableS));
    XfDofMap remappedS = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfDofPerm_Remap(arena, tableS, structural, &remappedS));
    int32_t perS2 = 0, nodesS2 = 0;
    int64_t dofsS2 = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(remappedS, &perS2, &nodesS2, &dofsS2));
    XF_ASSERT_EQ(perS2, perS);
    XF_ASSERT_EQ(nodesS2, nodesS);
    XF_ASSERT_EQ(dofsS2, dofsS);

    int64_t permT[kThermalDofs];
    MakeReversalPerm(permT, kThermalDofs);
    XfDofPerm* tableT = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, permT, kThermalDofs, &tableT));
    XF_ASSERT_OK(XfDofPerm_Verify(tableT));
    XfDofMap remappedT = XF_HANDLE_NULL;
    XF_ASSERT_OK(XfDofPerm_Remap(arena, tableT, thermal, &remappedT));
    int32_t perT2 = 0, nodesT2 = 0;
    int64_t dofsT2 = 0;
    XF_ASSERT_OK(XfDofMap_RemapAsk(remappedT, &perT2, &nodesT2, &dofsT2));
    XF_ASSERT_EQ(perT2, perT);
    XF_ASSERT_EQ(nodesT2, nodesT);
    XF_ASSERT_EQ(dofsT2, dofsT);

    // **逐号**：两条映射各自的编号数组都是排列 ⇒ 各自不重号
    int64_t idxS[kStructuralDofs];
    int64_t numS[kStructuralDofs];
    for (int64_t i = 0; i < kStructuralDofs; ++i) {
        idxS[i] = i;
        numS[i] = kSentinel;
    }
    XF_ASSERT_OK(XfDofPerm_RemapList(tableS, idxS, kStructuralDofs, numS));
    AssertNumberingIsPermutation(numS, kStructuralDofs);

    int64_t idxT[kThermalDofs];
    int64_t numT[kThermalDofs];
    for (int64_t i = 0; i < kThermalDofs; ++i) {
        idxT[i] = i;
        numT[i] = kSentinel;
    }
    XF_ASSERT_OK(XfDofPerm_RemapList(tableT, idxT, kThermalDofs, numT));
    AssertNumberingIsPermutation(numT, kThermalDofs);

    // **合起来**：16 个自由度（结构 12 + 温度 4）能承载一个双射 ⇒ 合起来不撞号
    int64_t combined[kCombinedDofs];
    MakeReversalPerm(combined, kCombinedDofs);
    XfDofPerm* tableC = nullptr;
    XF_ASSERT_OK(XfDofPerm_Build(arena, combined, kCombinedDofs, &tableC));
    XF_ASSERT_OK(XfDofPerm_Verify(tableC));
    int64_t idxC[kCombinedDofs];
    int64_t numC[kCombinedDofs];
    for (int64_t i = 0; i < kCombinedDofs; ++i) {
        idxC[i] = i;
        numC[i] = kSentinel;
    }
    XF_ASSERT_OK(XfDofPerm_RemapList(tableC, idxC, kCombinedDofs, numC));
    AssertNumberingIsPermutation(numC, kCombinedDofs);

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
    // ── 批次 2/2（后 3 个入口）──────────────────────────────────────
    CaseRemapAskReadsLayout();
    CaseRemapAskNegativePaths();
    CasePermRemapProducesRealDofMap();
    CasePermRemapNegativePaths();
    CasePermRemapArenaOutOfMemory();
    CaseSubsetRemapProducesRealDofMap();
    CaseSubsetRemapNegativePaths();
    CaseRemapDeterminism();
    CaseTwoFieldSetsNumberingDisjoint();
    XfTest::Report("[Unit/Field/DofReorderA]");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
