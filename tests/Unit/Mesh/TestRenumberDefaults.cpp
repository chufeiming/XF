/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Mesh/TestRenumberDefaults.cpp
 *  模块:   tests / unit / mesh / renumber（重排选项默认值契约测试）
 *  职责:   L3 重排族「纯默认值」入口 `XfRenumber_Defaults` 的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ 本文件测「契约」：对着冻结公共头 `XF/Mesh/Renumber.h` 逐字段断言，
 *        **不依赖实现的内部写法**（默认值由头注逐字给出）。
 *      ★ 五处关键判据：
 *        ① **逐字段精确相等**（同一字面量比较 ⇒ 不用容差；容差会掩盖
 *           「某一个数写错了」）；
 *        ② **失败即无此结果**（NULL 入参 ⇒ XF_BAD_PARAM，且调用方手里的
 *           哨兵结构体**逐字段未被改写**）；
 *        ③ **arena 不被填**（头注 `:109-110` 明写「不会被本函数填」）⇒ 出参
 *           里 arena 恒为 nullptr ⇒ 用**非空哨兵**预填来验证它被清成
 *           nullptr ⇒ 该断言**有牙齿**（若实现原样保留调用方的 arena，必红）；
 *        ④ **本入口无入参侧 structSize 门**（纯出参 ⇒ 预填垃圾 structSize
 *           仍须成功；structSize 门属于把 opts 当入参的其余七个入口）；
 *        ⑤ **无状态残留**（两次调用用**不同**哨兵 ⇒ 结果必须逐字段相同 ⇒
 *           实现若有静态状态残留，第二次会带上第一次的痕迹）。
 *      ★ **哨兵预填**让断言有牙齿：成功路径下每个字段都必须被**覆盖**成
 *        默认值 ⇒ 若实现只写一半字段，剩下的哨兵会当场露出来。
 *      ⚠ 本入口**不分配内存** ⇒ 不设「零泄漏」断言（那会恒真）。
 *      ⚠ `target` / `domainNums` / `bandLimit` 的默认值是**契约缺口**
 *        （冻结头散文未给）⇒ 本文件按实现取的值断言，并在注释里标明
 *        「★ 契约缺口 · 待负责人裁定」；**不改公共头**。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/renumber（公共契约）、core/status、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（R1 批次：`XfRenumber_Defaults` 契约测试）
 *============================================================================*/
#include "XF/Mesh/Renumber.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>

namespace {
/// 哨兵值（**调用方预填** ⇒ 实现若只写一半字段，哨兵会露出来）
constexpr int32_t kSentinelSize = -12345;
constexpr int32_t kSentinelMethod = 777;
constexpr int32_t kSentinelTarget = 888;
constexpr int32_t kSentinelDomainNums = 999;
constexpr int32_t kSentinelDomainContiguous = 7;
constexpr int32_t kSentinelBandLimit = 555;
constexpr int32_t kSentinelPad = 42;

/// 非空 Arena 哨兵（`XfArena` 是**不透明**类型 ⇒ 取一个稳定的非空地址；
/// 本入口**不解引用**它 ⇒ 它只是「出参被改写」的探针）
XfArena* SentinelArena()
{
    static int dummy = 0;
    return reinterpret_cast<XfArena*>(&dummy);
}

/// 填满哨兵的重排选项（`tag` 区分不同哨兵值 ⇒ 可验证「无状态残留」：
/// 两次调用用**不同**哨兵，结果必须仍完全一致）
/// ⚠ 每个字段都要填 ⇒ 不用聚合初始化，避免漏写
XfRenumberOpts SentinelOpts(int32_t tag)
{
    XfRenumberOpts o = {};
    o.structSize = kSentinelSize + tag;
    o.arena = SentinelArena();
    o.method = kSentinelMethod + tag;
    o.target = kSentinelTarget + tag;
    o.domainNums = kSentinelDomainNums + tag;
    o.domainContiguous = kSentinelDomainContiguous + tag;
    o.bandLimit = kSentinelBandLimit + tag;
    o._pad0 = kSentinelPad + tag;
    return o;
}

/// 断言结构体**仍是哨兵**（逐字段 ⇒ 不受结构体填充字节影响）
void AssertStillSentinel(const XfRenumberOpts& o, int32_t tag)
{
    XF_ASSERT_EQ(o.structSize, kSentinelSize + tag);
    XF_ASSERT_TRUE(o.arena == SentinelArena());
    XF_ASSERT_EQ(o.method, kSentinelMethod + tag);
    XF_ASSERT_EQ(o.target, kSentinelTarget + tag);
    XF_ASSERT_EQ(o.domainNums, kSentinelDomainNums + tag);
    XF_ASSERT_EQ(o.domainContiguous, kSentinelDomainContiguous + tag);
    XF_ASSERT_EQ(o.bandLimit, kSentinelBandLimit + tag);
    XF_ASSERT_EQ(o._pad0, kSentinelPad + tag);
}
}  // namespace

/// ① 逐字段默认值：冻结头散文给出的默认值**必须被精确写入**（同一字面量 ⇒ 精确相等）
void CaseDefaultsWritten()
{
    XfRenumberOpts o = SentinelOpts(0);
    XF_ASSERT_OK(XfRenumber_Defaults(&o));
    XF_ASSERT_EQ(o.structSize, static_cast<int32_t>(sizeof(XfRenumberOpts)));
    XF_ASSERT_TRUE(o.arena == nullptr);                          // 头注 `:109-110`：本函数不填 arena
    XF_ASSERT_EQ(o.method, static_cast<int32_t>(XF_ORDER_AUTO));  // 头注 `:106`
    XF_ASSERT_EQ(o.method, 5);        // ★ 冻结枚举字面量（`:66`）⇒ 枚举漂移即红
    XF_ASSERT_EQ(o.target, static_cast<int32_t>(XF_RENUM_NONE));  // ★ 契约缺口 · 待裁定
    XF_ASSERT_EQ(o.domainNums, 1);    // ★ 契约缺口 · 待裁定
    XF_ASSERT_EQ(o.domainContiguous, 1);                  // 头注 `:84`（默认 1）
    XF_ASSERT_EQ(o.bandLimit, 0);     // ★ 契约缺口 · 待裁定
    XF_ASSERT_EQ(o._pad0, 0);         // 显式填充字段（对齐用；不承载语义）
}

/// ② NULL 入参 ⇒ XF_BAD_PARAM，且**调用方的哨兵结构体未被改写**
///    （失败即「无此结果」：失败路径不留下任何半写痕迹）
void CaseNullRejects()
{
    XfRenumberOpts o = SentinelOpts(0);
    XF_ASSERT_ST(XfRenumber_Defaults(nullptr), XF_BAD_PARAM);
    AssertStillSentinel(o, 0);
    // ★ 失败**不得污染内部状态**：紧接着的一次成功调用仍须给出完整默认值。
    XfRenumberOpts ok = SentinelOpts(0);
    XF_ASSERT_OK(XfRenumber_Defaults(&ok));
    XF_ASSERT_EQ(ok.method, static_cast<int32_t>(XF_ORDER_AUTO));
    XF_ASSERT_EQ(ok.domainContiguous, 1);
}

/// ③ **本入口无入参侧 structSize 门**：调用方预填垃圾 structSize 也必须成功
///    （纯出参 ⇒ structSize 门属于把 opts 当入参的其余七个入口）
void CaseNoInputStructSizeGate()
{
    XfRenumberOpts o = SentinelOpts(0);
    o.structSize = 0;                      // 故意不预填正确值
    XF_ASSERT_OK(XfRenumber_Defaults(&o));  // ★ 若实现加了入参门，这里必红
    XF_ASSERT_EQ(o.structSize, static_cast<int32_t>(sizeof(XfRenumberOpts)));
    XF_ASSERT_EQ(o.bandLimit, 0);          // 且仍须写出完整默认值
}

/// ④ **arena 恒为 nullptr**（头注 `:109-110`「不会被本函数填」）：调用方**预填
///    非空 Arena** ⇒ 返回后必须被清成 nullptr ⇒ 这条断言**有牙齿**
///    （若实现原样保留调用方的 arena，这里必红）
void CaseArenaLeftUnset()
{
    XfRenumberOpts o = SentinelOpts(0);
    XF_ASSERT_TRUE(o.arena != nullptr);     // 前置：哨兵确实非空（否则断言恒真）
    XF_ASSERT_OK(XfRenumber_Defaults(&o));
    XF_ASSERT_TRUE(o.arena == nullptr);
}

/// ⑤ **无状态残留**：两次调用用**不同**哨兵 ⇒ 结果必须逐字段相同
///    （实现若有静态状态残留，第二次会带上第一次的痕迹）
void CaseDeterministicNoStateCarry()
{
    XfRenumberOpts a = SentinelOpts(0);
    XfRenumberOpts b = SentinelOpts(1000);
    XF_ASSERT_OK(XfRenumber_Defaults(&a));
    XF_ASSERT_OK(XfRenumber_Defaults(&b));
    XF_ASSERT_EQ(a.structSize, b.structSize);
    XF_ASSERT_EQ(a.method, b.method);
    XF_ASSERT_EQ(a.target, b.target);
    XF_ASSERT_EQ(a.domainNums, b.domainNums);
    XF_ASSERT_EQ(a.domainContiguous, b.domainContiguous);
    XF_ASSERT_EQ(a.bandLimit, b.bandLimit);
    XF_ASSERT_EQ(a._pad0, b._pad0);
    XF_ASSERT_TRUE(a.arena == nullptr);
    XF_ASSERT_TRUE(b.arena == nullptr);
    XF_ASSERT_EQ(b.method, static_cast<int32_t>(XF_ORDER_AUTO));  // 第二次不残留第一次的哨兵
    XF_ASSERT_EQ(b.bandLimit, 0);
}

int main()
{
    std::printf("=== XF Mesh Renumber Defaults 单元测试 ===\n");
    CaseDefaultsWritten();
    CaseNullRejects();
    CaseNoInputStructSizeGate();
    CaseArenaLeftUnset();
    CaseDeterministicNoStateCarry();
    XfTest::Report("MeshRenumberDefaults");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
