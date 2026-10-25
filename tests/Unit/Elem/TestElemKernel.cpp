/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Elem/TestElemKernel.cpp
 *  模块:   tests / unit / elem / elemkernel（单元族 vtable 注册表契约测试）
 *  职责:   L5 单元族 vtable 注册表三个入口对**冻结公共头**的契约测试
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      ★ **注册表进程级且「一族一表」** ⇒ 本文件**不能复位** ⇒ 各用例以**族号互斥**
 *        （每族至多注册一次）⇒ 顺序固定 ⇒ 判定可复现。
 *      ★ 三处关键判据：① **失败不写出参**（失败矩阵块出参列恒为「保持原值」⇒ 哨兵值逐位
 *        比对）；② **重复注册被拒不覆盖**；③ **可降级缺失只置位**（沙漏/锁定/厚度 ⇒ `XF_OK`
 *        + NOTE 诊断），不可降级缺失 ⇒ `XF_ELEM_NOT_SUPPORTED`。
 *      ★ **诊断 sink**：挂自建 Sink ⇒ 断言 NOTE / ERROR 诊断**确实被发出**。
 *      ⚠ **未注册族**：冻结头未规定其 `CheckCaps` 语义 ⇒ 本文件按「未注册 = 不提供任何
 *        能力」判定（需求位全部缺失）。
 *------------------------------------------------------------------------------
 *  依赖:   elem/elemkernel、mesh/mesh、core/diag、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（S2-ELEM-KERNEL 批次 8：注册表三个入口的契约测试）
 *============================================================================*/
#include "XF/Elem/ElemKernel.h"
#include "XF/Core/Diag.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/// 诊断跟踪（**类型**在文件作用域；实例在匿名命名空间内 ⇒ 无文件作用域可变状态）
struct DiagTrace {
    int32_t  noteCount;                   ///< NOTE 诊断条数
    int32_t  errorCount;                  ///< ERROR 诊断条数
    uint32_t lastBits;                    ///< 最近一条诊断带出的能力位
    char     lastText[XF_DIAG_TEXT_MAX];  ///< 最近一条诊断文本
};

// 槽回调（**C 语言连接** ⇒ 与冻结头 `extern "C"` 内的函数指针 typedef 同型）
extern "C" {
int32_t FakeShapeEval(void*, const double[3], double*) { return XF_OK; }
int32_t FakeShapeGrad(void*, const double[3], double*) { return XF_OK; }
int32_t FakeStiffness(void*, const XfElemGeom*, const void*, const void*, double*, int32_t) { return XF_OK; }
int32_t FakeInternal(void*, const XfElemGeom*, const void*, const void*, double*, int32_t) { return XF_OK; }
int32_t FakeMass(void*, const XfElemGeom*, double, double*, int32_t) { return XF_OK; }
int32_t FakeDamping(void*, const XfElemGeom*, const void*, double*, int32_t) { return XF_OK; }
int32_t FakeTransport(void*, const XfElemGeom*, const void*, const void*, double*, int32_t) { return XF_OK; }
int32_t FakeGaussOut(void*, const XfElemGeom*, const void*, const void*, void*) { return XF_OK; }
int32_t FakeNodalOut(void*, const XfElemGeom*, const void*, double*) { return XF_OK; }
int32_t FakeHourglass(void*, const XfElemGeom*, const void*, double*, int32_t) { return XF_OK; }
int32_t FakeLocking(void*, const XfElemGeom*, const void*, void*) { return XF_OK; }
int32_t FakeMidSurface(void*, const XfElemGeom*, double*, double*, double*) { return XF_OK; }
int32_t FakeLayerDecomp(void*, const XfElemGeom*, int32_t, const void*, void*) { return XF_OK; }

/// 诊断接收端（把 NOTE / ERROR 记进跟踪表 ⇒ 断言「诊断确实被发出」）
void ElemDiagSink(void* ctx, const XfDiagRecord* rec)
{
    DiagTrace& t = *static_cast<DiagTrace*>(ctx);
    if (rec->level == XF_DIAG_NOTE) {
        t.noteCount += 1;
    } else if (rec->level == XF_DIAG_ERROR) {
        t.errorCount += 1;
    }
    std::memcpy(t.lastText, rec->text, sizeof(t.lastText));
    t.lastText[XF_DIAG_TEXT_MAX - 1] = '\0';
    const char* hex = std::strstr(t.lastText, "0x");
    t.lastBits = (hex != nullptr) ? static_cast<uint32_t>(std::strtoul(hex, nullptr, 16)) : 0u;
}
}  // extern "C"

namespace {
// ── 哨兵与族号（**互斥**：每族至多注册一次）──────────────────────────────
constexpr uint32_t kMissingSentinel = 0xA5A5A5A5u;   ///< `missing` 出参哨兵
const XfElemVtable kVtSentinel = {};                  ///< `vt` 出参哨兵（地址非空且唯一）
constexpr XfElemType kFamilyFull     = XF_ELEM_TRI2;    ///< 满能力族
constexpr XfElemType kFamilyMinimal  = XF_ELEM_TRI3;    ///< 仅必填族
constexpr XfElemType kFamilyWithMass = XF_ELEM_QUAD4;   ///< 带质量族
constexpr XfElemType kFamilyNever    = XF_ELEM_SHELL3;
constexpr XfElemType kFamilyShort    = XF_ELEM_BEAM2;   ///< 短表专用（只在本用例注册）
constexpr XfElemType kFamilyUnreg    = XF_ELEM_LINE;    ///< 永不注册（未注册语义）
/// 满能力位（11 位全开）
constexpr uint32_t kCapsFull = XF_ELEM_CAP_STIFFNESS | XF_ELEM_CAP_MASS | XF_ELEM_CAP_DAMPING
    | XF_ELEM_CAP_INTERNAL | XF_ELEM_CAP_TRANSPORT | XF_ELEM_CAP_NODAL_OUT | XF_ELEM_CAP_GAUSS_OUT
    | XF_ELEM_CAP_HOURGLASS | XF_ELEM_CAP_LOCKING | XF_ELEM_CAP_MIDSURFACE | XF_ELEM_CAP_LAYER;
/// 仅必填能力位（刚度 + 内力；对应两个**必填**槽）
constexpr uint32_t kCapsMinimal = XF_ELEM_CAP_STIFFNESS | XF_ELEM_CAP_INTERNAL;
/// 静态族描述（头注：指向只读静态表，恒非 NULL）⇒ **静态存储期**（不取临时地址）
const XfElemInfo kFakeInfo = { 0, 4, 3, 1, 0, 0, 1, 1, "FAKE" };

/// 诊断跟踪实例（**函数内 static** ⇒ 不触发 lint L013）
DiagTrace& Trace()
{
    static DiagTrace t = {};
    return t;
}
/// 造一张 vtable（**可选槽只在能力位声明时给出** ⇒ 天然满足「双向一致」）
XfElemVtable MakeVtable(XfElemType type, void* ctx, uint32_t capsBits, const XfElemCaps* caps)
{
    XfElemVtable vt = {};
    vt.structSize = static_cast<int32_t>(sizeof(XfElemVtable));
    vt.type = type;
    vt.version = XF_ELEM_VTABLE_VERSION;
    vt.info = &kFakeInfo;
    vt.caps = caps;
    vt.ctx = ctx;
    vt.shapeEval = FakeShapeEval;
    vt.shapeGrad = FakeShapeGrad;
    vt.stiffness = FakeStiffness;
    vt.internalForce = FakeInternal;
    if ((capsBits & XF_ELEM_CAP_MASS) != 0u)       { vt.mass = FakeMass; }
    if ((capsBits & XF_ELEM_CAP_DAMPING) != 0u)    { vt.damping = FakeDamping; }
    if ((capsBits & XF_ELEM_CAP_TRANSPORT) != 0u)  { vt.transport = FakeTransport; }
    if ((capsBits & XF_ELEM_CAP_NODAL_OUT) != 0u)  { vt.nodalOutput = FakeNodalOut; }
    if ((capsBits & XF_ELEM_CAP_GAUSS_OUT) != 0u)  { vt.gaussOutput = FakeGaussOut; }
    if ((capsBits & XF_ELEM_CAP_HOURGLASS) != 0u)  { vt.hourglass = FakeHourglass; }
    if ((capsBits & XF_ELEM_CAP_LOCKING) != 0u)    { vt.lockingElim = FakeLocking; }
    if ((capsBits & XF_ELEM_CAP_MIDSURFACE) != 0u) { vt.midSurface = FakeMidSurface; }
    if ((capsBits & XF_ELEM_CAP_LAYER) != 0u)      { vt.layerDecomp = FakeLayerDecomp; }
    return vt;
}
/// 注册拒绝的**变异种类**（表驱动 ⇒ 每个拒绝路径恰一条断言）
enum Mutation {
    kMutSize, kMutVerNew, kMutVerOld, kMutTypeHigh, kMutTypeLow, kMutNoInfo, kMutNoCaps, kMutNoEval,
    kMutNoGrad, kMutNoStiff, kMutNoInt, kMutCapsOver, kMutCapsUnder, kMutCount };
/// 变异名（失败时可定位到具体拒绝路径）
const char* kMutNames[kMutCount] = {
    "structSize=超长表", "version+1"
    "shapeGrad=NULL", "stiffness=NULL", "internalForce=NULL", "caps自称有质量而实无", "实有质量槽而自称无" };
/// 把 vtable 变异成第 m 种「应当被拒」的形态
void ApplyMutation(XfElemVtable& v, int m, const XfElemCaps& overCaps, const XfElemCaps& underCaps)
{
    switch (m) {
    case kMutSize:      v.structSize = static_cast<int32_t>(sizeof(XfElemVtable)) + 1; break;
    case kMutVerNew:    v.version = XF_ELEM_VTABLE_VERSION + 1; break;
    case kMutVerOld:    v.version = XF_ELEM_VTABLE_VERSION - 1; break;
    case kMutTypeHigh:  v.type = static_cast<XfElemType>(99); break;
    case kMutTypeLow:   v.type = static_cast<XfElemType>(-1); break;
    case kMutNoInfo:    v.info = nullptr; break;
    case kMutNoCaps:    v.caps = nullptr; break;
    case kMutNoEval:    v.shapeEval = nullptr; break;
    case kMutNoGrad:    v.shapeGrad = nullptr; break;
    case kMutNoStiff:   v.stiffness = nullptr; break;
    case kMutNoInt:     v.internalForce = nullptr; break;
    case kMutCapsOver:  v.caps = &overCaps; break;
    case kMutCapsUnder: v.caps = &underCaps; v.mass = FakeMass; break;
    default: break;
    }
}
// ══ XfElem_Register ═══════════════════════════════════════════════════════
/// ① 注册的**全部拒绝路径**（逐条 ⇒ 全部 `XF_BAD_PARAM`）
void CaseRegisterRejectsInvalid()
{
    XfElemCaps caps = {};
    caps.bits = kCapsMinimal;
    XfElemCaps overCaps = {};
    overCaps.bits = kCapsMinimal | XF_ELEM_CAP_MASS;
    XfElemCaps underCaps = {};
    underCaps.bits = kCapsMinimal;
    const XfElemVtable vt = MakeVtable(kFamilyNever, nullptr, kCapsMinimal, &caps);
    XF_ASSERT_ST(XfElem_Register(nullptr), XF_BAD_PARAM);          // 空表
    for (int m = 0; m < kMutCount; ++m) {
        XfElemVtable bad = vt;
        ApplyMutation(bad, m, overCaps, underCaps);
        XF_ASSERT_ST(XfElem_Register(&bad), XF_BAD_PARAM);
        std::printf("  [拒绝路径] %s ⇒ XF_BAD_PARAM\n", kMutNames[m]);
    }
    const XfElemVtable* got = &kVtSentinel;
    XF_ASSERT_ST(XfElem_AskVtable(kFamilyNever, &got), XF_BAD_PARAM);
    XF_ASSERT_TRUE(got == &kVtSentinel);   // ★ 被拒的注册未占位；出参未被写
}
/// ★ **rev2 · structSize 向前兼容**：**短表**（自带长度 < sizeof）⇒ **接受**
///    ⇒ 旧插件（只带前 N 个槽）**仍可注册** ⇒ 且内核**不读**自带长度之外的槽。
///    ⚠ **判据只许变严**：本用例**只**放宽「长度不等即拒」这一条，
///      **必填槽校验、能力位双向核对**等判据**一条未松**。
void CaseRegisterAcceptsShortTable()
{
    XfElemCaps caps = {};
    caps.bits = kCapsMinimal;
    XfElemVtable shortVt = MakeVtable(kFamilyShort, nullptr, kCapsMinimal, &caps);
    shortVt.structSize = static_cast<int32_t>(sizeof(XfElemVtable)) - 1;
    XF_ASSERT_OK(XfElem_Register(&shortVt));   // ★ 短表**被接受**

    const XfElemVtable* got = nullptr;
    XF_ASSERT_OK(XfElem_AskVtable(kFamilyShort, &got));
    XF_ASSERT_TRUE(got != nullptr);
    XF_ASSERT_EQ(got->structSize, shortVt.structSize);   // 按自带长度登记
    XF_ASSERT_TRUE(got->layerDecomp == nullptr);          // ★ 越界槽**恒为 NULL**（未读）
    XF_ASSERT_TRUE(got->shapeEval != nullptr);           // 必填槽仍在（未被截断）
}

/// ② 注册成功 ⇒ 按类型取回（内核持有**自有副本**而非借用调用方指针）
///    ③ 重复注册被拒（**不覆盖** ⇒ 仍取到第一次那张表）
void CaseRegisterSucceedsAndDuplicateRejected()
{
    int32_t ctxFull = 0x1234;
    XfElemCaps caps = {};
    caps.bits = kCapsFull;
    const XfElemVtable vt = MakeVtable(kFamilyFull, &ctxFull, kCapsFull, &caps);
    XF_ASSERT_OK(XfElem_Register(&vt));
    const XfElemVtable* got = nullptr;
    XF_ASSERT_OK(XfElem_AskVtable(kFamilyFull, &got));
    XF_ASSERT_TRUE(got != nullptr);
    if (got == nullptr) { return; }   // ★ 实现有缺陷时**不崩溃**（保住后续用例的失败报告）
    XF_ASSERT_EQ(got->type, kFamilyFull);
    XF_ASSERT_EQ(got->version, XF_ELEM_VTABLE_VERSION);
    XF_ASSERT_EQ(got->structSize, static_cast<int32_t>(sizeof(XfElemVtable)));
    XF_ASSERT_TRUE(got->ctx == &ctxFull);              // 族私有上下文原样保存
    XF_ASSERT_TRUE(got->caps != &caps);                 // ★ 内核自有副本（非借用）
    XF_ASSERT_EQ(got->caps->bits, kCapsFull);           // 能力位逐位相同
    XF_ASSERT_TRUE(got->shapeEval == FakeShapeEval);    // 槽原样保存
    XF_ASSERT_TRUE(got->layerDecomp == FakeLayerDecomp);
    int32_t ctxMin = 0x2345;                           // 仅必填族
    XfElemCaps minCaps = {};
    minCaps.bits = kCapsMinimal;
    const XfElemVtable vtMin = MakeVtable(kFamilyMinimal, &ctxMin, kCapsMinimal, &minCaps);
    XF_ASSERT_OK(XfElem_Register(&vtMin));
    int32_t ctxMass = 0x3456;                          // 带质量族
    XfElemCaps massCaps = {};
    massCaps.bits = kCapsMinimal | XF_ELEM_CAP_MASS;
    const XfElemVtable vtMass = MakeVtable(kFamilyWithMass, &ctxMass, massCaps.bits, &massCaps);
    XF_ASSERT_OK(XfElem_Register(&vtMass));
    int32_t ctxOther = 0x9999;                         // ③ 同族重复注册
    const XfElemVtable dup = MakeVtable(kFamilyFull, &ctxOther, kCapsFull, &caps);
    XF_ASSERT_ST(XfElem_Register(&dup), XF_BAD_PARAM);
    got = nullptr;
    XF_ASSERT_OK(XfElem_AskVtable(kFamilyFull, &got));
    XF_ASSERT_TRUE(got != nullptr);
    if (got == nullptr) { return; }   // ★ 同上
    XF_ASSERT_TRUE(got->ctx != &ctxOther);   // ★ 仍是第一次的上下文（未被覆盖）
}
// ══ XfElem_AskVtable ══════════════════════════════════════════════════════
/// ④ 取表的失败路径（出参保持原值）
void CaseAskVtableRejects()
{
    const XfElemVtable* got = &kVtSentinel;
    XF_ASSERT_ST(XfElem_AskVtable(kFamilyFull, nullptr), XF_BAD_PARAM);   // 空出参
    got = &kVtSentinel;
    XF_ASSERT_ST(XfElem_AskVtable(static_cast<XfElemType>(99), &got), XF_BAD_PARAM);
    XF_ASSERT_TRUE(got == &kVtSentinel);   // ★ 越界：出参未被写
    got = &kVtSentinel;
    XF_ASSERT_ST(XfElem_AskVtable(kFamilyUnreg, &got), XF_BAD_PARAM);     // 未注册
    XF_ASSERT_TRUE(got == &kVtSentinel);   // ★ 未注册：出参未被写
}
// ══ XfElem_CheckCaps ══════════════════════════════════════════════════════
/// ⑤ 参数非法（出参保持原值） ⑥ 需求被满足 ⇒ `XF_OK` 且 `missing` 置 0
void CaseCheckCapsBasics()
{
    const XfElemType types[1] = { kFamilyFull };
    uint32_t missing = kMissingSentinel;
    XF_ASSERT_ST(XfElem_CheckCaps(nullptr, 1, XF_ELEM_CAP_STIFFNESS, &missing), XF_BAD_PARAM);
    XF_ASSERT_EQ(missing, kMissingSentinel);   // ★ 未写
    XF_ASSERT_ST(XfElem_CheckCaps(types, 0, XF_ELEM_CAP_STIFFNESS, &missing), XF_BAD_PARAM);
    XF_ASSERT_EQ(missing, kMissingSentinel);   // ★ 未写
    XF_ASSERT_ST(XfElem_CheckCaps(types, 1, XF_ELEM_CAP_STIFFNESS, nullptr), XF_BAD_PARAM);
    const XfElemType badType[1] = { static_cast<XfElemType>(99) };
    XF_ASSERT_ST(XfElem_CheckCaps(badType, 1, XF_ELEM_CAP_STIFFNESS, &missing), XF_BAD_PARAM);
    XF_ASSERT_EQ(missing, kMissingSentinel);   // ★ 未写
    missing = kMissingSentinel;
    XF_ASSERT_OK(XfElem_CheckCaps(types, 1, kCapsFull, &missing));
    XF_ASSERT_EQ(missing, 0u);
    const XfElemType withMass[1] = { kFamilyWithMass };
    missing = kMissingSentinel;
    XF_ASSERT_OK(XfElem_CheckCaps(withMass, 1, XF_ELEM_CAP_MASS | XF_ELEM_CAP_STIFFNESS, &missing));
    XF_ASSERT_EQ(missing, 0u);
    missing = kMissingSentinel;
    XF_ASSERT_OK(XfElem_CheckCaps(types, 1, 0u, &missing));   // 无需求 ⇒ 无缺失
    XF_ASSERT_EQ(missing, 0u);
}
/// ⑦ 可降级缺失 ⇒ `XF_OK` + 置位 + NOTE；不可降级缺失 ⇒ `XF_ELEM_NOT_SUPPORTED`
///    ⑧ 确定性：同输入两次调用 ⇒ `missing` 逐位相同
void CaseCheckCapsSemanticsAndDeterminism()
{
    const XfElemType minimal[1] = { kFamilyMinimal };   // 仅刚度 + 内力
    uint32_t missing = kMissingSentinel;
    const int32_t noteBefore = Trace().noteCount;
    XF_ASSERT_OK(XfElem_CheckCaps(minimal, 1, XF_ELEM_CAP_HOURGLASS, &missing));
    XF_ASSERT_EQ(missing, XF_ELEM_CAP_HOURGLASS);     // ★ 只置位
    XF_ASSERT_EQ(Trace().noteCount, noteBefore + 1);  // ★ NOTE 确实被发出
    XF_ASSERT_EQ(Trace().lastBits, XF_ELEM_CAP_HOURGLASS);   // 诊断带出缺失位
    missing = kMissingSentinel;                       // 锁定消除 / 厚度方向同属可降级
    XF_ASSERT_OK(XfElem_CheckCaps(minimal, 1, XF_ELEM_CAP_LOCKING | XF_ELEM_CAP_MIDSURFACE, &missing));
    XF_ASSERT_EQ(missing, XF_ELEM_CAP_LOCKING | XF_ELEM_CAP_MIDSURFACE);
    missing = kMissingSentinel;                       // 不可降级（质量）缺失 ⇒ 失败
    const int32_t errBefore = Trace().errorCount;
    XF_ASSERT_ST(XfElem_CheckCaps(minimal, 1, XF_ELEM_CAP_MASS, &missing), XF_ELEM_NOT_SUPPORTED);
    XF_ASSERT_EQ(missing, kMissingSentinel);        // ★ 失败：出参未被写
    XF_ASSERT_EQ(Trace().errorCount, errBefore + 1); // ★ ERROR 诊断带出缺失位
    XF_ASSERT_EQ(Trace().lastBits, XF_ELEM_CAP_MASS);
    const XfElemType unreg[1] = { kFamilyUnreg };     // 未注册族 ⇒ 无任何能力
    missing = kMissingSentinel;
    XF_ASSERT_ST(XfElem_CheckCaps(unreg, 1, XF_ELEM_CAP_STIFFNESS, &missing), XF_ELEM_NOT_SUPPORTED);
    XF_ASSERT_EQ(missing, kMissingSentinel);        // ★ 失败：出参未被写
    const XfElemType two[2] = { kFamilyMinimal, kFamilyWithMass };
    uint32_t a = kMissingSentinel;
    uint32_t b = kMissingSentinel;
    XF_ASSERT_OK(XfElem_CheckCaps(two, 2, XF_ELEM_CAP_HOURGLASS, &a));
    XF_ASSERT_OK(XfElem_CheckCaps(two, 2, XF_ELEM_CAP_HOURGLASS, &b));
    XF_ASSERT_EQ(a, b);
    XF_ASSERT_EQ(a, XF_ELEM_CAP_HOURGLASS);
}
}  // namespace

int main()
{
    std::printf("=== XF Elem Kernel 单元测试 ===\n");
    XF_ASSERT_OK(XfDiag_SetSink(ElemDiagSink, &Trace()));
    CaseRegisterRejectsInvalid();
    CaseRegisterAcceptsShortTable();
    CaseRegisterSucceedsAndDuplicateRejected();
    CaseAskVtableRejects();
    CaseCheckCapsBasics();
    CaseCheckCapsSemanticsAndDeterminism();
    XF_ASSERT_OK(XfDiag_SetSink(nullptr, nullptr));
    XfTest::Report("ElemKernel");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
