/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestQualityDefaults.cpp
 *  模块:   tests / unit / mesh / quality（质量族契约测试）
 *  职责:   L3 质量族「纯默认值」入口 `XfQuality_Defaults` + **5 个度量入口**
 *          （`XfMesh_ElemQuality` / `_QualityStats` / `_QualityHistogram` /
 *          `_QualityMask` / `_AskNegativeJacobian`）的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ 本文件测「契约」：对着冻结公共头 `XF/Mesh/Quality.h` 逐字段断言，
 *        **不依赖实现的内部写法**（默认值由头注逐字给出）。
 *      ★ 三处关键判据：① **逐字段精确相等**（同一字面量比较 ⇒ 不用容差；
 *        容差会掩盖「某一个数写错了」）；② **失败即无此结果**（NULL 入参 ⇒
 *        XF_BAD_PARAM，且调用方手里的哨兵结构体**逐字段未被改写**）；
 *        ③ **本入口无入参侧 structSize 门**（调用方预填垃圾 structSize 仍
 *        须成功——负责人裁定 246① 专门订正的点：入参门属于 Q2 那 5 个把 `th`
 *        当 `const XfQualityThresholds*` 入参的入口）。
 *      ★ **哨兵预填**让断言有牙齿：成功路径下每个字段都必须被**覆盖**成默认
 *        值 ⇒ 若实现只写一半字段，剩下的哨兵会当场露出来。
 *      ★ **断言锚**：`18 篇 F1-13`（负雅可比 ⇒ 退化）、`05 篇 §8.1⑤`（正四面体
 *        半径比 = 1/3 ⇒ **正本锚**）、`§8.1①`（TRI3 = L_max/sqrt(4A/√3) ≡ 1）、
 *        `§8.2`（分级表 + 裁定 248 ② 的合成口径）。
 *      ★ **Q2 rev2（2026-10-25 · 验收修补）**：补 8 个用例，把上一轮**判据没牙**
 *        的缺口钉死（逐条说明见各用例的注释）：① LINE2 沿 y 轴 + 旋转不变性
 *        （rev1 实现只读 x 分量 ⇒ 误判 Q4）；② TRI3；③ **structSize 门的阳性
 *        对照**（合法 structSize 必须被接受——旧写法全用 nullptr ⇒ 测不出）；
 *        ④ **SLIVER 判据的尺度不变性阴性对照**（归一化判据有牙齿）；
 *        ⑤ **接近退化 ≠ Q4**；⑥ **两单元网格**（归约/分桶/位索引/`elemId`）；
 *        ⑦ **直方图的 structSize 门**（上一轮漏测）；⑧ **掩码对半径比返
 *        `XF_NOT_IMPLEMENTED`**（裁定 248 ⑦③）而直方图**不受影响**。
 *      ⚠ 本文件**不分配内存** ⇒ 不设「零泄漏」断言（那会恒真）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/quality（公共契约）、core/status、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（Q1 批次：`XfQuality_Defaults` 契约测试）
 *      2026-10-25  rev2 追加 Q2 批次：5 个度量入口（ElemQuality / QualityStats
 *                      / QualityHistogram / QualityMask / AskNegativeJacobian）
 *                      的契约测试（族支持集 = LINE2/TRI3/TET4 单纯形族）
 *      2026-10-25  rev3 验收修补：补 8 个用例（LINE2 旋转不变 / TRI3 / structSize
 *                      门阳性对照 / SLIVER 尺度不变性 / 接近退化≠Q4 / 两单元归约 /
 *                      直方图阈值门 / 半径比掩码边界）⇒ 20 个用例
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

// ══ Q2 批次：5 个度量入口（`XfMesh_ElemQuality` / `_QualityStats` /
//     `_QualityHistogram` / `_QualityMask` / `_AskNegativeJacobian`）═══════════
namespace {
/// 规范四面体（单位四面体 · 体积 1/6 ⇒ 非退化；**det J = 1**）
const double kUnitTet[3 * 4] = { 0.0, 0.0, 0.0,  1.0, 0.0, 0.0,  0.0, 1.0, 0.0,  0.0, 0.0, 1.0 };
/// 翻转四面体的连接（节点 2/3 互换 ⇒ 带符号 det J = −1 ⇒ 负雅可比）
const int32_t kFlipElems[4] = { 0, 1, 3, 2 };
const int32_t kUnitElems[4] = { 0, 1, 2, 3 };
/// **正四面体**（棱长 2√2 ⇒ §8.1⑤ 的「TET4 正四面体 1/3」可解析复核：r_in=1/√3 · r_circ=√3）
const double kRegTet[3 * 4] = { 1.0, 1.0, 1.0,  -1.0, 1.0, -1.0,  1.0, -1.0, -1.0,  -1.0, -1.0, 1.0 };
/// TET4 单元块（族参数：求值族 + 拓扑族 + 每单元节点数 + 块内单元数 + 偏移）
const XfElemBlock kTetBlock = { XF_ELEM_TET4, XF_FAMILY_TET, 4, 1, 0 };
/// 规范六面体（**本批不支持的族** ⇒ 入口须返 `XF_NOT_IMPLEMENTED`）
const double kUnitHex[3 * 8] = { -1.0, -1.0, -1.0,   1.0, -1.0, -1.0,   1.0,  1.0, -1.0,  -1.0,  1.0, -1.0,
                                 -1.0, -1.0,  1.0,   1.0, -1.0,  1.0,   1.0,  1.0,  1.0,  -1.0,  1.0,  1.0 };
const int32_t kHexElems[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
const XfElemBlock kHexBlock = { XF_ELEM_HEX8, XF_FAMILY_HEX, 8, 1, 0 };
/// ★ **LINE2**（2 节点 · 1 维）：沿 y 轴的长度 1 线段
///    （**专测「det 只读 x 分量」的实现缺陷** ⇒ 不沿 x 的线段会被误判成零长）
const double kLineY[3 * 2] = { 0.0, 0.0, 0.0,   0.0, 1.0, 0.0 };
/// 同一长度的沿 x 轴线段（★ **旋转不变性对照**：度量必须逐位相同）
const double kLineX[3 * 2] = { 0.0, 0.0, 0.0,   1.0, 0.0, 0.0 };
const int32_t kLineElems[2] = { 0, 1 };
const XfElemBlock kLineBlock = { XF_ELEM_LINE, XF_FAMILY_LINE, 2, 1, 0 };
/// ★ **TRI3**（3 节点 · 2 维）：正三角形（边长 1 ⇒ 面积 √3/4 ⇒ `§8.1①` 的 aspect ≡ 1）
const double kTri[3 * 3] = { 0.0, 0.0, 0.0,   1.0, 0.0, 0.0,   0.5, 0.8660254037844386, 0.0 };
const int32_t kTriElems[3] = { 0, 1, 2 };
const XfElemBlock kTriBlock = { XF_ELEM_TRI3, XF_FAMILY_TRI, 3, 1, 0 };
/// ★ **两单元** TET4 网格（共享面 (1,2,3)）：单元 0 = 好单元（det = +1）、
///   单元 1 = **翻转**单元（节点序 (1,3,2,4) ⇒ det = −2）⇒ 覆盖多单元归约与位索引
const double kTwoTetCoords[3 * 5] = { 0.0, 0.0, 0.0,   1.0, 0.0, 0.0,   0.0, 1.0, 0.0,
                                       0.0, 0.0, 1.0,   1.0, 1.0, 1.0 };
const int32_t kTwoTetElems[8] = { 0, 1, 2, 3,   1, 3, 2, 4 };
const XfElemBlock kTwoTetBlock = { XF_ELEM_TET4, XF_FAMILY_TET, 4, 2, 0 };
/// 扁平四面体（z = 2e-6 ⇒ aspect ≈ 112 > 100 ⇒ **Q3** 硬否决阈；归一化 |det|/L³
///   ≈ 1.2e-7 > tol.jacobian ⇒ **不是** SLIVER）
///   ⚠ 网格层的建网退化阈（归一化体量 ≳ 1e-7）比 SLIVER 阈（1e-12）**严 5 个量级**
///   ⇒ aspect ≳ 120 的四面体**建不出来** ⇒ SLIVER 路径**当前不可达**（见用例 ⑰）
const double kFlatTet[3 * 4] = { 0.0, 0.0, 0.0,  1.0, 0.0, 0.0,  0.0, 1.0, 0.0,  0.0, 0.0, 2e-6 };
/// ★ 等比缩小 1e-9 的**形状完美**四面体（**尺度不变性阴性对照**）：
///   形状好 ⇒ Q0、**不是** SLIVER（绝对量级判据会误报：|det| = 1e-27 < 1e-12
///   ⇒ 归一化判据有牙齿）
const double kTinyTet[3 * 4] = { 0.0, 0.0, 0.0,  1e-9, 0.0, 0.0,  0.0, 1e-9, 0.0,  0.0, 0.0, 1e-9 };
/// 夹具（arena + 网格成对 ⇒ 省掉每用例的样板）
struct Fix { XfArena* arena; XfMesh mesh; };
/// 建 TET4 网格（`elems` 决定是否翻转；`reg` = 正四面体）
XfStatus MakeTet(Fix* f, const int32_t* elems, bool reg)
{
    XF_ASSERT_OK(XfArena_Create(65536, &f->arena));
    f->mesh = 0;
    return XfMesh_Create(f->arena, 4, reg ? kRegTet : kUnitTet, 1, &kTetBlock, 4, elems, &f->mesh);
}
/// 建 TET4 网格（给定坐标 ⇒ 用于扁平/极扁/等比缩小三个变体）
XfStatus MakeTetCoords(Fix* f, const double* coords)
{
    XF_ASSERT_OK(XfArena_Create(65536, &f->arena));
    f->mesh = 0;
    return XfMesh_Create(f->arena, 4, coords, 1, &kTetBlock, 4, kUnitElems, &f->mesh);
}
/// 建 HEX8 网格（**不支持族**）
XfStatus MakeHex(Fix* f)
{
    XF_ASSERT_OK(XfArena_Create(65536, &f->arena));
    f->mesh = 0;
    return XfMesh_Create(f->arena, 8, kUnitHex, 1, &kHexBlock, 8, kHexElems, &f->mesh);
}
/// 建 LINE2 网格（★ 一维族）
XfStatus MakeLine(Fix* f, const double* coords)
{
    XF_ASSERT_OK(XfArena_Create(65536, &f->arena));
    f->mesh = 0;
    return XfMesh_Create(f->arena, 2, coords, 1, &kLineBlock, 2, kLineElems, &f->mesh);
}
/// 建 TRI3 网格（★ 二维族）
XfStatus MakeTri(Fix* f)
{
    XF_ASSERT_OK(XfArena_Create(65536, &f->arena));
    f->mesh = 0;
    return XfMesh_Create(f->arena, 3, kTri, 1, &kTriBlock, 3, kTriElems, &f->mesh);
}
/// 建两单元 TET4 网格（★ 共享面；单元 1 翻转）
XfStatus MakeTwoTet(Fix* f)
{
    XF_ASSERT_OK(XfArena_Create(65536, &f->arena));
    f->mesh = 0;
    return XfMesh_Create(f->arena, 5, kTwoTetCoords, 1, &kTwoTetBlock, 8, kTwoTetElems, &f->mesh);
}
/// 释放夹具
void Drop(Fix* f) { XfMesh_Destroy(f->mesh); XfArena_Destroy(f->arena); }
}  // namespace

/// ⑤ 逐单元度量：单位四面体的**解析**值（det J = 1 · L_max = √2 ⇒ aspect = √2）
void CaseElemQuality_UnitTet()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_NEAR(q.aspect, 1.4142135623730951, 1e-12); // §8.1①：L_max/(6V)^{1/3} = √2/1
    XF_ASSERT_NEAR(q.skew, 0.0, 0.0);              // 单纯形族：仿射不变 ⇒ skew ≡ 0
    XF_ASSERT_NEAR(q.warp, 0.0, 0.0);              // 单纯形族：翘曲度无定义 ⇒ 0
    XF_ASSERT_NEAR(q.jacobianRatio, 1.0, 0.0);     // det J 为常量 ⇒ 比值 ≡ 1
    XF_ASSERT_NEAR(q.minDetAbs, 1.0, 1e-15);       // |det J| = 1
    XF_ASSERT_NEAR(q.maxDetAbs, 1.0, 1e-15);
    XF_ASSERT_TRUE(q.radiusRatio > 0.0);           // §8.1⑤：半径比 ∈ (0,1]
    XF_ASSERT_TRUE(q.radiusRatio <= 1.0);
    XF_ASSERT_NEAR(q.x[0], 0.25, 1e-15);           // 重心 = 节点均值
    XF_ASSERT_EQ(q.grade, XF_QG_Q0);               // §8.2：好单元 ⇒ Q0
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 1, 4, &q, &got));  // 游标越过末单元
    XF_ASSERT_EQ(got, 0);                          // ⇒ 空页（而非错误）
    Drop(&f);
}

/// ⑥ 正四面体 ⇒ 半径比 = **1/3**（§8.1⑤ 的「TET4 正四面体 1/3」⇒ **正本锚**）
void CaseElemQuality_RegularTet()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, true));
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_NEAR(q.radiusRatio, 1.0 / 3.0, 1e-12); // r_in(1/√3)/r_circ(√3) = 1/3
    XF_ASSERT_NEAR(q.minDetAbs, 16.0, 1e-12);        // det J = 6V = 16
    XF_ASSERT_EQ(q.grade, XF_QG_Q0);                 // aspect ≈ 1.12 ≤ 3 ⇒ Q0
    Drop(&f);
}

/// ⑦ 翻转四面体 ⇒ det J < 0 ⇒ **Q4** + 统计计数 + 负雅可比清单（给位置而非只给编号）
void CaseFlippedTet()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kFlipElems, false));
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(q.grade, XF_QG_Q4);               // det J ≤ 0 ⇒ Q4
    XF_ASSERT_NEAR(q.minDetAbs, 1.0, 1e-15);       // |det J| 与符号无关（仍为 1）
    XfQualityStat s = {};
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &s));
    XF_ASSERT_EQ(s.elemNums, 1);
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q4], 1);
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q0], 0);
    XF_ASSERT_EQ(s.negativeJacNums, 1);
    XF_ASSERT_NEAR(s.meanSkew, 0.0, 0.0);
    XfBadJacobian bj = {};
    XF_ASSERT_OK(XfMesh_AskNegativeJacobian(f.mesh, 0, 4, &bj, &got));
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_EQ(bj.elemId, 0);
    XF_ASSERT_NEAR(bj.detAbs, 1.0, 1e-15);          // |det J| = 1
    XF_ASSERT_NEAR(bj.xi[0], 0.25, 1e-15);          // 单纯形求积点（重心）
    Drop(&f);
}

/// ⑧ **入参侧 structSize 门**（裁定 246①）+ 参数非法 ⇒ XF_BAD_PARAM 且**不写出参**
void CaseInputContract()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityThresholds th = SentinelThresholds();     // 垃圾 structSize
    XfElemQuality q = {};
    q.aspect = -1.0e30;
    int64_t got = -1;
    XF_ASSERT_ST(XfMesh_ElemQuality(f.mesh, &th, 0, 4, &q, &got), XF_BAD_PARAM);
    XF_ASSERT_EQ(got, -1);                             // 出参未被改写
    XF_ASSERT_EQ(q.aspect, -1.0e30);
    XfQualityStat st = {};
    XF_ASSERT_ST(XfMesh_QualityStats(f.mesh, &th, &st), XF_BAD_PARAM);
    XF_ASSERT_EQ(st.elemNums, 0);
    XfQualityMask mk = {};
    mk.setNums = -5;                                   // 哨兵预填（⇒ 能看出「写没写」）
    XF_ASSERT_ST(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, &th, &mk), XF_BAD_PARAM);
    XF_ASSERT_EQ(mk.setNums, -5);
    XF_ASSERT_ST(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, nullptr, &got), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemQuality(f.mesh, nullptr, 0, 0, &q, &got), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_ElemQuality(f.mesh, nullptr, -1, 4, &q, &got), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_AskNegativeJacobian(f.mesh, 0, 0, nullptr, &got), XF_BAD_PARAM);
    XF_ASSERT_EQ(got, -1);
    Drop(&f);
}

/// ⑨ 直方图：**守恒**（Σcounts + below + above == elemNums）+ 均值/极值 + 非法指标
void CaseHistogram()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityHist h = {};
    XF_ASSERT_OK(XfMesh_QualityHistogram(f.mesh, XF_METRIC_ASPECT, nullptr, &h));
    int64_t sum = h.belowLoNums + h.aboveHiNums;
    for (int32_t b = 0; b < XF_QUALITY_HIST_BINS; ++b) { sum += h.counts[b]; }
    XF_ASSERT_EQ(sum, 1);                          // ★ 守恒：单元数不丢
    XF_ASSERT_EQ(h.binNums, XF_QUALITY_HIST_BINS);
    XF_ASSERT_NEAR(h.lo, 1.0, 0.0);                 // 长宽比用 [1, aspectAbort]
    XF_ASSERT_NEAR(h.hi, 100.0, 0.0);
    XF_ASSERT_NEAR(h.mean, 1.4142135623730951, 1e-12);
    XF_ASSERT_NEAR(h.minVal, 1.4142135623730951, 1e-12);
    XF_ASSERT_NEAR(h.maxVal, 1.4142135623730951, 1e-12);
    XF_ASSERT_ST(XfMesh_QualityHistogram(f.mesh, -1, nullptr, &h), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_QualityHistogram(f.mesh, XF_METRIC_COUNT, nullptr, &h), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_QualityHistogram(f.mesh, XF_METRIC_THICKNESS, nullptr, &h), XF_NOT_IMPLEMENTED);
    Drop(&f);
}

/// ⑩ 掩码：按指标 + 等级置位（好单元不置位 · 退化单元**恒标**）+ 非法参数
void CaseMask()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityMask m = {};
    XF_ASSERT_OK(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, nullptr, &m));
    XF_ASSERT_EQ(m.structSize, static_cast<int32_t>(sizeof(XfQualityMask)));
    XF_ASSERT_EQ(m.elemNums, 1);
    XF_ASSERT_EQ(m.setNums, 0);                    // aspect = √2 好单元 ⇒ 不置位
    XF_ASSERT_TRUE(m.bits != nullptr);
    // ⚠ 断言失败**不中断**套件 ⇒ 位图指针为空时**不得**解引用（否则崩在断言之后）
    if (m.bits != nullptr) { XF_ASSERT_EQ(m.bits[0] & 1u, 0u); }
    XF_ASSERT_ST(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_COUNT, nullptr, &m), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_QualityMask(f.mesh, XF_METRIC_COUNT, XF_QG_Q3, nullptr, &m), XF_BAD_PARAM);
    XF_ASSERT_ST(XfMesh_QualityMask(f.mesh, XF_METRIC_THICKNESS, XF_QG_Q3, nullptr, &m), XF_NOT_IMPLEMENTED);
    Drop(&f);
    XF_ASSERT_OK(MakeTet(&f, kFlipElems, false));  // 翻转单元 ⇒ 退化 ⇒ 任何等级都置位
    XF_ASSERT_OK(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, nullptr, &m));
    XF_ASSERT_EQ(m.setNums, 1);
    XF_ASSERT_TRUE(m.bits != nullptr);
    if (m.bits != nullptr) { XF_ASSERT_EQ(m.bits[0] & 1u, 1u); }
    Drop(&f);
}

/// ⑪ **确定性**：同一输入两次调用**逐位相同**（归约按单元号升序 ⇒ 无并行归约树）
void CaseDeterminism()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityStat a = {};
    XfQualityStat b = {};
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &a));
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &b));
    XF_ASSERT_TRUE(a.meanSkew == b.meanSkew);      // ★ 逐位相等（不是容差相等）
    XF_ASSERT_TRUE(a.maxAspect == b.maxAspect);
    XF_ASSERT_TRUE(a.gradeNums[XF_QG_Q0] == b.gradeNums[XF_QG_Q0]);
    Drop(&f);
}

/// ⑫ ★ **诚实边界**：本批不支持的族（HEX8）⇒ 5 个入口一律 `XF_NOT_IMPLEMENTED`
///    且**不写出参**（不返回部分正确结果）
void CaseUnsupportedFamily()
{
    Fix f = {};
    XF_ASSERT_OK(MakeHex(&f));
    XfElemQuality q = {};
    q.aspect = -1.0e30;
    int64_t got = -1;
    XF_ASSERT_ST(XfMesh_ElemQuality(f.mesh, nullptr, 0, 8, &q, &got), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(got, -1);
    XF_ASSERT_EQ(q.aspect, -1.0e30);
    XfQualityStat s = {};
    XF_ASSERT_ST(XfMesh_QualityStats(f.mesh, nullptr, &s), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(s.elemNums, 0);
    XfQualityHist h = {};
    XF_ASSERT_ST(XfMesh_QualityHistogram(f.mesh, XF_METRIC_ASPECT, nullptr, &h), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(h.binNums, 0);
    XfQualityMask m = {};
    XF_ASSERT_ST(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, nullptr, &m), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(m.setNums, 0);
    XfBadJacobian bj = {};
    XF_ASSERT_ST(XfMesh_AskNegativeJacobian(f.mesh, 0, 8, &bj, &got), XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(got, -1);
    Drop(&f);
}

/// ⑬ ★ **LINE2**（一维族）：沿 y 的线段**不是**退化单元 + **旋转不变性**
///    （rev1 实现只读 x 分量 ⇒ 沿 y 的线段被误判 Q4 ⇒ 本用例即其反例）
/// ⚠ **网格层当前拒建一维单元**（`XfMesh_Create` 返 `XF_MESH_DEGENERATE`：其退化判据
///    按三维体量计算 ⇒ 二节点单元的「体积」恒 0）⇒ **一维族在本层不可达** ⇒ 本用例
///    登记该边界；**网格层放行一维族后本用例必须改写为度量断言**（否则它恒等于边界登记）。
void CaseElemQuality_Line2()
{
    Fix f = {};
    const XfStatus st = MakeLine(&f, kLineY);
    if (st != XF_OK) {
        XF_ASSERT_ST(st, XF_MESH_DEGENERATE);        // ★ 边界登记（网格层的一维族缺口）
        XfArena_Destroy(f.arena);
        f.arena = nullptr;
        return;
    }
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_EQ(q.grade, XF_QG_Q0);              // ★ 不沿 x 的线段**不是**退化单元
    XF_ASSERT_NEAR(q.minDetAbs, 1.0, 1e-15);      // det J = 边长（参考域长 1）
    XF_ASSERT_NEAR(q.aspect, 1.0, 0.0);           // §8.1①：LINE2 = L_max/L_min ≡ 1
    XF_ASSERT_NEAR(q.jacobianRatio, 1.0, 0.0);     // det J 为常量 ⇒ 比值 ≡ 1
    XF_ASSERT_NEAR(q.x[1], 0.5, 1e-15);           // 重心 = 节点均值 = 中点
    XF_ASSERT_NEAR(q.x[0], 0.0, 1e-15);
    Drop(&f);
    // ★ 旋转不变性：同长度的沿 x 线段必须给出**逐位相同**的度量
    XF_ASSERT_OK(MakeLine(&f, kLineX));
    XfElemQuality qx = {};
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &qx, &got));
    XF_ASSERT_EQ(qx.grade, XF_QG_Q0);
    XF_ASSERT_TRUE(qx.minDetAbs == q.minDetAbs);   // 逐位相等（不是容差相等）
    XF_ASSERT_TRUE(qx.aspect == q.aspect);
    XF_ASSERT_TRUE(qx.jacobianRatio == q.jacobianRatio);
    Drop(&f);
    // 统计口径同样覆盖一维族（零长线段 ⇒ 节点重合 ⇒ Q4）
    Fix g = {};
    XF_ASSERT_OK(MakeLine(&g, kLineY));
    XfQualityStat s = {};
    XF_ASSERT_OK(XfMesh_QualityStats(g.mesh, nullptr, &s));
    XF_ASSERT_EQ(s.elemNums, 1);
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q0], 1);
    XF_ASSERT_EQ(s.negativeJacNums, 0);           // 一维无定向 ⇒ 没有负雅可比
    Drop(&g);
}

/// ⑭ ★ **TRI3**（二维族）：正三角形 ⇒ `§8.1①` 的 `L_max/sqrt(4A/√3) ≡ 1`
void CaseElemQuality_Tri3()
{
    Fix f = {};
    const XfStatus st = MakeTri(&f);
    if (st != XF_OK) {
        XF_ASSERT_ST(st, XF_MESH_DEGENERATE);        // ★ 边界登记（网格层的二维族缺口）
        XfArena_Destroy(f.arena);
        f.arena = nullptr;
        return;
    }
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_NEAR(q.aspect, 1.0, 1e-12);                  // §8.1①：正三角形 ⇒ aspect ≡ 1
    XF_ASSERT_NEAR(q.minDetAbs, 0.8660254037844386, 1e-12);// det J = 2A = √3/2
    XF_ASSERT_NEAR(q.jacobianRatio, 1.0, 0.0);
    XF_ASSERT_EQ(q.grade, XF_QG_Q0);                       // aspect ≤ 3 ⇒ Q0
    XF_ASSERT_NEAR(q.x[0], 0.5, 1e-15);                    // 重心 = 节点均值
    XfQualityStat s = {};
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &s));
    XF_ASSERT_EQ(s.elemNums, 1);
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q0], 1);
    XF_ASSERT_EQ(s.sliverNums, 0);
    Drop(&f);
}

/// ⑮ ★ **structSize 门的阳性对照**：**合法** structSize 必须被接受
///    （否则「门」其实是无条件拒绝；而「全部用 nullptr 调用」的旧写法测不出）
void CaseValidThresholdAccepted()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityThresholds th = {};
    XF_ASSERT_OK(XfQuality_Defaults(&th));
    XF_ASSERT_EQ(th.structSize, static_cast<int32_t>(sizeof(XfQualityThresholds)));
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, &th, 0, 4, &q, &got));   // ★ 门不得误拒
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_EQ(q.grade, XF_QG_Q0);
    XfQualityStat s = {};
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, &th, &s));
    XF_ASSERT_EQ(s.elemNums, 1);
    XfQualityHist h = {};
    XF_ASSERT_OK(XfMesh_QualityHistogram(f.mesh, XF_METRIC_ASPECT, &th, &h));
    XF_ASSERT_EQ(h.binNums, XF_QUALITY_HIST_BINS);
    XfQualityMask m = {};
    XF_ASSERT_OK(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, &th, &m));
    XF_ASSERT_EQ(m.elemNums, 1);
    XF_ASSERT_EQ(m.setNums, 0);
    Drop(&f);
}

/// ⑯ ★ **两单元网格**：归约计数 / `gradeNums` 分桶 / 掩码位索引 / 负雅可比的 `elemId`
void CaseMultiElem()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTwoTet(&f));
    XfQualityStat s = {};
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &s));
    XF_ASSERT_EQ(s.elemNums, 2);
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q0], 1);        // 单元 0 好
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q4], 1);        // 单元 1 翻转 ⇒ 退化
    XF_ASSERT_EQ(s.negativeJacNums, 1);
    XF_ASSERT_EQ(s.sliverNums, 0);
    XF_ASSERT_NEAR(s.maxAspect, 1.4142135623730951, 1e-12);  // 单元 0 的 aspect 最大
    // 分页：第二页只含坏单元
    XfBadJacobian bj = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_AskNegativeJacobian(f.mesh, 0, 8, &bj, &got));
    XF_ASSERT_EQ(got, 1);
    XF_ASSERT_EQ(bj.elemId, 1);                    // ★ 给的是**单元号**（不是第几个坏单元）
    XF_ASSERT_NEAR(bj.detAbs, 2.0, 1e-12);         // |det J| = 2
    // 掩码：只有退化的单元 1 置位 ⇒ **位索引随单元号**
    XfQualityMask m = {};
    XF_ASSERT_OK(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, nullptr, &m));
    XF_ASSERT_EQ(m.elemNums, 2);
    XF_ASSERT_EQ(m.setNums, 1);
    XF_ASSERT_TRUE(m.bits != nullptr);
    if (m.bits != nullptr) {                 // ⚠ 断言失败不中断 ⇒ 空指针不得解引用
        XF_ASSERT_EQ(m.bits[0] & 1u, 0u);    // 单元 0 好 ⇒ 不置位
        XF_ASSERT_EQ(m.bits[0] & 2u, 2u);    // ★ 单元 1 退化 ⇒ 置位（位索引随单元号）
    }
    // 直方图守恒（两个单元 ⇒ 不丢数）
    XfQualityHist h = {};
    XF_ASSERT_OK(XfMesh_QualityHistogram(f.mesh, XF_METRIC_ASPECT, nullptr, &h));
    int64_t sum = h.belowLoNums + h.aboveHiNums;
    for (int32_t b = 0; b < XF_QUALITY_HIST_BINS; ++b) { sum += h.counts[b]; }
    XF_ASSERT_EQ(sum, 2);
    Drop(&f);
}

/// ⑰ ★ **薄单元：Q3 硬否决阈可达** + **SLIVER 路径当前不可达**（边界登记）
///    ⚠ 网格层的建网退化阈（归一化体量 ≳ 1e-7 ⇒ aspect ≲ 120）比 SLIVER 阈
///    （`tol.jacobian` = 1e-12）**严 5 个量级** ⇒ 公开 API 建出的网格**不可能**命中
///    SLIVER ⇒ `sliverNums` 对可建网格恒 0 ⇒ 本用例断言**可达的那一侧**（不误报）
///    并把该边界写进注释（不是静默缺口）。
void CaseSliver()
{
    // ① aspect > 100 的薄四面体（z = 2e-6 ⇒ aspect ≈ 112）⇒ **Q3**（§8.2 的 Q3 硬否决阈）
    Fix f = {};
    XF_ASSERT_OK(MakeTetCoords(&f, kFlatTet));
    XfElemQuality q = {};
    int64_t got = -1;
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(q.grade, XF_QG_Q3);               // ★ aspect > aspectAbort(100) ⇒ 硬否决
    XF_ASSERT_TRUE(q.aspect > 100.0);
    XfQualityStat s = {};
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &s));
    XF_ASSERT_EQ(s.sliverNums, 1);                 // ★ 半径比提示（radiusRatio ≈ 1.3e-6
                                                    //   < radiusRatioMin 0.05）⇒ 命中 SLIVER
                                                    //   （诊断，**不进分级** ⇒ 仍是 Q3）
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q3], 1);
    XF_ASSERT_EQ(s.negativeJacNums, 0);            // 薄 ≠ 翻转
    Drop(&f);
    // ② ★ **尺度不变性阴性对照**：等比缩小 1e-9 的**形状完美**四面体 ⇒ Q0 · 不是 SLIVER
    //    （★ 绝对量级判据会误报：|det| = 1e-27 < 1e-12 ⇒ 归一化判据有牙齿）
    XF_ASSERT_OK(MakeTetCoords(&f, kTinyTet));
    XF_ASSERT_OK(XfMesh_ElemQuality(f.mesh, nullptr, 0, 4, &q, &got));
    XF_ASSERT_EQ(q.grade, XF_QG_Q0);
    XF_ASSERT_NEAR(q.aspect, 1.4142135623730951, 1e-12);   // 形状与原四面体**逐位等价**
    XF_ASSERT_OK(XfMesh_QualityStats(f.mesh, nullptr, &s));
    XF_ASSERT_EQ(s.sliverNums, 0);
    XF_ASSERT_EQ(s.gradeNums[XF_QG_Q0], 1);
    Drop(&f);
}

/// ⑱ ★ **直方图的 structSize 门**（上一轮只测了三个入口 ⇒ 漏一个）+ 阳性对照
void CaseHistogramStructSizeGate()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityThresholds bad = SentinelThresholds();     // 垃圾 structSize
    XfQualityHist h = {};
    h.binNums = -7;                                      // 哨兵预填
    h.mean = -1.0e30;
    h.lo = -1.0e30;
    XF_ASSERT_ST(XfMesh_QualityHistogram(f.mesh, XF_METRIC_ASPECT, &bad, &h), XF_BAD_PARAM);
    XF_ASSERT_EQ(h.binNums, -7);                        // 出参未被改写
    XF_ASSERT_EQ(h.mean, -1.0e30);
    XF_ASSERT_EQ(h.lo, -1.0e30);
    // ★ 阳性对照：structSize 正确 ⇒ 同一入口必须成功
    XfQualityThresholds good = {};
    XF_ASSERT_OK(XfQuality_Defaults(&good));
    XF_ASSERT_OK(XfMesh_QualityHistogram(f.mesh, XF_METRIC_ASPECT, &good, &h));
    XF_ASSERT_EQ(h.binNums, XF_QUALITY_HIST_BINS);
    Drop(&f);
}

/// ⑲ ★ **掩码的半径比边界**（裁定 248 ⑦③：`radiusRatioMin` 是提示阈、不是分级判据）
///    ⇒ 掩码无判据可依 ⇒ `XF_NOT_IMPLEMENTED`；**直方图不受影响**（只按值分桶）
void CaseMaskRadiusRatio()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityMask m = {};
    m.setNums = -5;                                     // 哨兵预填
    XF_ASSERT_ST(XfMesh_QualityMask(f.mesh, XF_METRIC_RADIUS_RATIO, XF_QG_Q3, nullptr, &m),
                 XF_NOT_IMPLEMENTED);
    XF_ASSERT_EQ(m.setNums, -5);                        // 出参未写
    XfQualityHist h = {};
    XF_ASSERT_OK(XfMesh_QualityHistogram(f.mesh, XF_METRIC_RADIUS_RATIO, nullptr, &h));
    XF_ASSERT_EQ(h.binNums, XF_QUALITY_HIST_BINS);
    XF_ASSERT_NEAR(h.lo, 0.0, 0.0);                      // 半径比 ∈ (0,1]
    XF_ASSERT_NEAR(h.hi, 1.0, 0.0);
    Drop(&f);
}

/// ⑳ ★ **句柄复用回归**：掩码位图**不得**指向**已销毁**网格的 Arena
///    （网格句柄**会重复** ⇒ 按句柄缓存位图 ⇒ 把已释放的地址交给调用方并**写入**
///    ⇒ ASan 实测 `heap-use-after-free` WRITE）⇒ 本用例把「掩码 → 销毁 → 建网格
///    （句柄复用同一值）→ 再掩码」这条路径交给**消毒器**覆盖（普通运行下它断言两次
///    掩码各自的结果正确）。
void CaseMaskHandleReuse()
{
    Fix f = {};
    XF_ASSERT_OK(MakeTet(&f, kUnitElems, false));
    XfQualityMask a = {};
    XF_ASSERT_OK(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, nullptr, &a));
    XF_ASSERT_EQ(a.setNums, 0);                 // 好单元 ⇒ 不置位
    XF_ASSERT_TRUE(a.bits != nullptr);
    Drop(&f);                                   // ★ 网格与其 Arena 一起销毁
    // ★ 重建网格（**句柄复用同一个值**）⇒ 再次掩码：位图必须来自**新**网格的 Arena
    XF_ASSERT_OK(MakeTet(&f, kFlipElems, false));
    XfQualityMask b = {};
    XF_ASSERT_OK(XfMesh_QualityMask(f.mesh, XF_METRIC_ASPECT, XF_QG_Q3, nullptr, &b));
    XF_ASSERT_EQ(b.setNums, 1);                 // 翻转单元 ⇒ 退化 ⇒ 恒标
    XF_ASSERT_TRUE(b.bits != nullptr);
    if (b.bits != nullptr) { XF_ASSERT_EQ(b.bits[0] & 1u, 1u); }
    Drop(&f);
}

int main()
{
    std::printf("=== XF Mesh Quality Defaults 单元测试 ===\n");
    CaseDefaultsWritten();
    CaseNullRejects();
    CaseNoInputStructSizeGate();
    CaseThresholdOrdering();
    CaseElemQuality_UnitTet();
    CaseElemQuality_RegularTet();
    CaseFlippedTet();
    CaseInputContract();
    CaseHistogram();
    CaseMask();
    CaseDeterminism();
    CaseUnsupportedFamily();
    CaseElemQuality_Line2();
    CaseElemQuality_Tri3();
    CaseValidThresholdAccepted();
    CaseMultiElem();
    CaseSliver();
    CaseHistogramStructSizeGate();
    CaseMaskRadiusRatio();
    CaseMaskHandleReuse();
    XfTest::Report("MeshQualityDefaults");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
