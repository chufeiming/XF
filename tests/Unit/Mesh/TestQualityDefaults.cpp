/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestQualityDefaults.cpp
 *  模块:   tests / unit / mesh / quality（质量阈值默认值契约测试）
 *  职责:   L3 质量族「纯默认值」入口 `XfQuality_Defaults` 的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ 本文件测「契约」：对着冻结公共头 `XF/Mesh/Quality.h` 逐字段断言，
 *        **不依赖实现的内部写法**（默认值由头注逐字给出）。
 *      ★ 三处关键判据：① **逐字段精确相等**（同一字面量比较 ⇒ 不用容差；
 *        容差会掩盖「某一个数写错了」）；② **失败即无此结果**（NULL 入参 ⇒
 *        XF_BAD_PARAM，且调用方手里的哨兵结构体**逐字段未被改写**）；
 *        ③ **本入口无入参侧 structSize 门**（调用方预填垃圾 structSize 仍
 *        须成功——这是负责人裁定 246① 专门订正的点：入参门属于 Q2 那 5 个
 *        把 `th` 当 `const XfQualityThresholds*` 入参的入口）。
 *      ★ **哨兵预填**让断言有牙齿：成功路径下每个字段都必须被**覆盖**成
 *        默认值 ⇒ 若实现只写一半字段，剩下的哨兵会当场露出来。
 *      ⚠ 本入口**不分配内存** ⇒ 不设「零泄漏」断言（那会恒真）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/quality（公共契约）、core/status、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（Q1 批次：`XfQuality_Defaults` 契约测试）
 *============================================================================*/
#include "XF/Mesh/Quality.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>

namespace {
/// 哨兵值（**调用方预填** ⇒ 实现若只写一半字段，哨兵会露出来）
constexpr double kSentinel = -1.0e30;
/// 哨兵 structSize（与头注的 sizeof 恒不相等 ⇒ 可识别「没写」）
constexpr int32_t kSentinelSize = -12345;

/// 填满哨兵的阈值结构体（**每个字段都要填** ⇒ 不用聚合初始化，避免漏写）
XfQualityThresholds SentinelThresholds()
{
    XfQualityThresholds th = {};
    th.structSize = kSentinelSize;
    th.skewGood = kSentinel;
    th.skewAccept = kSentinel;
    th.skewPoor = kSentinel;
    th.jacGood = kSentinel;
    th.jacAccept = kSentinel;
    th.jacPoor = kSentinel;
    th.warpLimit = kSentinel;
    th.aspectGood = kSentinel;
    th.aspectAbort = kSentinel;
    th.detAbsFloor = kSentinel;
    th.radiusRatioMin = kSentinel;
    return th;
}

/// 断言结构体**仍是哨兵**（逐字段 ⇒ 不受结构体填充字节影响）
void AssertStillSentinel(const XfQualityThresholds& th)
{
    XF_ASSERT_EQ(th.structSize, kSentinelSize);
    XF_ASSERT_EQ(th.skewGood, kSentinel);
    XF_ASSERT_EQ(th.skewAccept, kSentinel);
    XF_ASSERT_EQ(th.skewPoor, kSentinel);
    XF_ASSERT_EQ(th.jacGood, kSentinel);
    XF_ASSERT_EQ(th.jacAccept, kSentinel);
    XF_ASSERT_EQ(th.jacPoor, kSentinel);
    XF_ASSERT_EQ(th.warpLimit, kSentinel);
    XF_ASSERT_EQ(th.aspectGood, kSentinel);
    XF_ASSERT_EQ(th.aspectAbort, kSentinel);
    XF_ASSERT_EQ(th.detAbsFloor, kSentinel);
    XF_ASSERT_EQ(th.radiusRatioMin, kSentinel);
}
}  // namespace

/// ① 逐字段默认值：头注的默认值**必须被精确写入**（同一字面量 ⇒ 精确相等）
void CaseDefaultsWritten()
{
    XfQualityThresholds th = SentinelThresholds();
    XF_ASSERT_OK(XfQuality_Defaults(&th));
    XF_ASSERT_EQ(th.structSize, static_cast<int32_t>(sizeof(XfQualityThresholds)));
    XF_ASSERT_EQ(th.skewGood, 0.5);          // 头注：Q0 上限
    XF_ASSERT_EQ(th.skewAccept, 0.85);       // 头注：Q1 上限
    XF_ASSERT_EQ(th.skewPoor, 0.95);         // 头注：Q2 上限
    XF_ASSERT_EQ(th.jacGood, 0.5);           // 头注：Q0 下限
    XF_ASSERT_EQ(th.jacAccept, 0.2);         // 头注：Q1 下限
    XF_ASSERT_EQ(th.jacPoor, 0.02);          // 头注：Q2 下限
    XF_ASSERT_EQ(th.warpLimit, 0.1);         // 头注：翘曲度上限
    XF_ASSERT_EQ(th.aspectGood, 3.0);        // 头注：长宽比上限
    XF_ASSERT_EQ(th.aspectAbort, 100.0);     // 头注：长宽比拒绝阈
    XF_ASSERT_EQ(th.detAbsFloor, 1e-12);     // 头注：|det J| 绝对量级下限
    XF_ASSERT_EQ(th.radiusRatioMin, 0.05);   // 头注：半径比下限
}

/// ② NULL 入参 ⇒ XF_BAD_PARAM，且**调用方的哨兵结构体未被改写**
///    （失败即「无此结果」：失败路径不留下任何半写痕迹）
void CaseNullRejects()
{
    XfQualityThresholds th = SentinelThresholds();
    XF_ASSERT_ST(XfQuality_Defaults(nullptr), XF_BAD_PARAM);
    AssertStillSentinel(th);
    // ★ 失败**不得污染内部状态**：紧接着的一次成功调用仍须给出完整默认值。
    XfQualityThresholds ok = SentinelThresholds();
    XF_ASSERT_OK(XfQuality_Defaults(&ok));
    XF_ASSERT_EQ(ok.skewGood, 0.5);
    XF_ASSERT_EQ(ok.radiusRatioMin, 0.05);
}

/// ③ **本入口无入参侧 structSize 门**：调用方预填垃圾 structSize 也必须成功
///    （负责人裁定 246①：入参门属于 Q2 的 5 个入口，不属于本入口）
void CaseNoInputStructSizeGate()
{
    XfQualityThresholds th = SentinelThresholds();
    th.structSize = 0;                      // 故意不预填正确值
    XF_ASSERT_OK(XfQuality_Defaults(&th));  // ★ 若实现加了入参门，这里必红
    XF_ASSERT_EQ(th.structSize, static_cast<int32_t>(sizeof(XfQualityThresholds)));
    XF_ASSERT_EQ(th.skewPoor, 0.95);        // 且仍须写出完整默认值
    XF_ASSERT_EQ(th.detAbsFloor, 1e-12);
}

/// ④ 分级单调性：§8.2 的等级随质量单调下降 ⇒ 阈值必须自洽（**跨字段不变量**）
void CaseThresholdOrdering()
{
    XfQualityThresholds th = {};
    XF_ASSERT_OK(XfQuality_Defaults(&th));
    XF_ASSERT_TRUE(th.skewGood < th.skewAccept);      // Q0 严于 Q1
    XF_ASSERT_TRUE(th.skewAccept < th.skewPoor);       // Q1 严于 Q2
    XF_ASSERT_TRUE(th.jacPoor < th.jacAccept);         // Q2 严于 Q1（比值型）
    XF_ASSERT_TRUE(th.jacAccept < th.jacGood);         // Q1 严于 Q0（比值型）
    XF_ASSERT_TRUE(th.aspectGood < th.aspectAbort);    // 好单元严于拒绝阈
    XF_ASSERT_TRUE(th.warpLimit > 0.0);                // §8.1③：warp 的物理下界
    XF_ASSERT_TRUE(th.detAbsFloor > 0.0);              // |det J| 绝对量级下限为正
    XF_ASSERT_TRUE(th.radiusRatioMin > 0.0);           // §8.1⑤：半径比下界为正
    XF_ASSERT_TRUE(th.radiusRatioMin < 1.0);           // §8.1⑤：半径比 ≤ 1（1 = 球）
}

int main()
{
    std::printf("=== XF Mesh Quality Defaults 单元测试 ===\n");
    CaseDefaultsWritten();
    CaseNullRejects();
    CaseNoInputStructSizeGate();
    CaseThresholdOrdering();
    XfTest::Report("MeshQualityDefaults");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
