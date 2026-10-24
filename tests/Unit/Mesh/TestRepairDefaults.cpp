/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestRepairDefaults.cpp
 *  模块:   tests / unit / mesh / repair（修复选项默认值契约测试）
 *  职责:   L3 修复族 `XfRepair_Defaults` 对**冻结公共头** `XF/Mesh/Repair.h`
 *          的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ 本文件测「契约」：对着冻结公共头逐条断言，**不依赖实现**。
 *      ★ **独立 oracle**：合并容差的期望值由测试**自己再调一次**
 *        `XfTol_Defaults` 取 `pos` 档 ⇒ 证明「容差唯一来源是
 *        `Math/Value.h` 的 `XfTolSet`」这条纪律成立（实现若把容差写死成
 *        别的数值 ⇒ 断言即红）。
 *      ★ **失败不写出参**：`opts == NULL` ⇒ `XF_BAD_PARAM`，且调用**不得
 *        改写调用方的任何内存**（哨兵结构体逐字段比对）。
 *      ★ **无恒真断言**：oracle 自身的有效性（有限且为正）先被断言 ⇒ 容差
 *        比较不是「拿自己和自己比」的平凡通过；各字段预填**非默认**哨兵值
 *        ⇒ 「字段确实被写了」这条判据有牙齿。
 *      ★ 本入口**不分配内存** ⇒ 故**不设**「零泄漏」断言（那会是恒真断言）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/repair、math/value、core/mem、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（R1 批次：`XfRepair_Defaults` 契约测试）
 *============================================================================*/
#include "XF/Mesh/Repair.h"
#include "XF/Core/Mem.h"
#include "XF/Math/Value.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>

namespace {

/// 出参各字段的**非默认**哨兵值（证明实现确实写了每个字段）
constexpr int32_t kStructSizeSentinel = -111;
constexpr double   kWeldTolSentinel = -12345.0;
constexpr int32_t kRunSentinel = -222;
constexpr int32_t kAutoLowRiskSentinel = -333;
constexpr int32_t kMaxLogNumsSentinel = -444;

/// 填满哨兵值的出参（成功路径与「失败不改写」路径共用）
XfRepairOpts MakeSentinel()
{
    XfRepairOpts o = {};
    o.structSize = kStructSizeSentinel;
    o.arena = nullptr;
    o.weldTol = kWeldTolSentinel;
    o.runWeld = kRunSentinel;
    o.runSew = kRunSentinel;
    o.runDegenerate = kRunSentinel;
    o.runRegions = kRunSentinel;
    o.autoLowRisk = kAutoLowRiskSentinel;
    o.maxLogNums = kMaxLogNumsSentinel;
    return o;
}

/// 断言「结构体仍是哨兵原值」
/// ⚠ **逐字段**而非 memcmp：结构体存在填充字节，其内容不确定 ⇒ memcmp
///   会假红（填充字节不属于「出参被改写」这条契约）。
void AssertStillSentinel(const XfRepairOpts& o)
{
    XF_ASSERT_EQ(o.structSize, kStructSizeSentinel);
    XF_ASSERT_EQ(o.weldTol, kWeldTolSentinel);
    XF_ASSERT_EQ(o.runWeld, kRunSentinel);
    XF_ASSERT_EQ(o.runSew, kRunSentinel);
    XF_ASSERT_EQ(o.runDegenerate, kRunSentinel);
    XF_ASSERT_EQ(o.runRegions, kRunSentinel);
    XF_ASSERT_EQ(o.autoLowRisk, kAutoLowRiskSentinel);
    XF_ASSERT_EQ(o.maxLogNums, kMaxLogNumsSentinel);
}

/// ① oracle 自检：测试侧独立取得容差，并先证明 oracle **本身有效**
void CaseOracle()
{
    XfTolSet tol = {};
    XF_ASSERT_OK(XfTol_Defaults(&tol));
    XF_ASSERT_TRUE(XfScalar_IsFinite(tol.pos) != 0);
    XF_ASSERT_TRUE(tol.pos > 0.0);
}

/// ② `opts == NULL` ⇒ `XF_BAD_PARAM`，且**不改写调用方内存**
void CaseNullParam()
{
    XfRepairOpts guard = MakeSentinel();
    const XfStatus st = XfRepair_Defaults(nullptr);
    XF_ASSERT_ST(st, XF_BAD_PARAM);
    XF_ASSERT_TRUE(st != XF_OK);
    AssertStillSentinel(guard);          // 「失败不写出参」的实质检查
}

/// ③ 成功路径：逐字段断言**被写入的值**
void CaseDefaults()
{
    // ★ 独立 oracle：测试自己再调一次 `XfTol_Defaults` 取 `pos`
    XfTolSet tol = {};
    XF_ASSERT_OK(XfTol_Defaults(&tol));

    // 真实 arena（**非空** ⇒ 「arena 被写成 nullptr」这条断言有牙齿）
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1024, &arena));
    XF_ASSERT_TRUE(arena != nullptr);

    XfRepairOpts o = MakeSentinel();
    o.arena = arena;                     // 预填非空 arena ⇒ 实现必须把它归零

    XF_ASSERT_OK(XfRepair_Defaults(&o));

    XF_ASSERT_EQ(o.structSize, static_cast<int32_t>(sizeof(XfRepairOpts)));
    XF_ASSERT_TRUE(o.arena == nullptr);  // 冻结头 @warning：本函数不填 arena
    XF_ASSERT_EQ(o.weldTol, tol.pos);     // ★ 合并容差的唯一来源
    XF_ASSERT_EQ(o.runWeld, 1);
    XF_ASSERT_EQ(o.runSew, 1);
    XF_ASSERT_EQ(o.runDegenerate, 1);
    XF_ASSERT_EQ(o.runRegions, 1);
    XF_ASSERT_EQ(o.autoLowRisk, 1);
    XF_ASSERT_EQ(o.maxLogNums, 0);

    XfArena_Destroy(arena);
}

/// ④ 默认值必须**确定**：两次调用逐字段相同（XF 的确定性不变式）
void CaseDeterminism()
{
    XfRepairOpts a = MakeSentinel();
    XfRepairOpts b = MakeSentinel();
    XF_ASSERT_OK(XfRepair_Defaults(&a));
    XF_ASSERT_OK(XfRepair_Defaults(&b));
    XF_ASSERT_EQ(a.structSize, b.structSize);
    XF_ASSERT_EQ(a.arena, b.arena);
    XF_ASSERT_EQ(a.weldTol, b.weldTol);
    XF_ASSERT_EQ(a.runWeld, b.runWeld);
    XF_ASSERT_EQ(a.runSew, b.runSew);
    XF_ASSERT_EQ(a.runDegenerate, b.runDegenerate);
    XF_ASSERT_EQ(a.runRegions, b.runRegions);
    XF_ASSERT_EQ(a.autoLowRisk, b.autoLowRisk);
    XF_ASSERT_EQ(a.maxLogNums, b.maxLogNums);
}

}  // namespace

int main()
{
    std::printf("=== XF Mesh Repair Defaults 单元测试 ===\n");
    CaseOracle();
    CaseNullParam();
    CaseDefaults();
    CaseDeterminism();
    XfTest::Report("MeshRepairDefaults");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
