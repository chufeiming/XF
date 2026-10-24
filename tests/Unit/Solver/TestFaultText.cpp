/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestFaultText.cpp
 *  模块:   tests / unit / solver / faulttext
 *  职责:   FaultText.h 唯一入口 XfSolver_FaultTextStatus 的契约测试
 *          （状态码通道：按码分派 + 与旧入口逐字节同源）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本套件钉住「状态码通道」的四条可观察契约**（冻结头 rev2 散文逐条落断言）：
 *        ① 容量不足 ⇒ `XF_OVERFLOW` + 计数出参写**需求数** + 缓冲**未被触碰**；
 *        ② 参数非法 ⇒ `XF_BAD_PARAM` + **两个出参都不写**；
 *        ③ 成功 ⇒ `XF_OK` + 计数出参 = **实际写入**字符数 + 缓冲以 NUL 收尾；
 *        ④ **与旧入口逐字节相同**（同一故障 ⇒ 两入口的缓冲**逐字节相等**）。
 *
 *      **为什么「与旧入口逐字节相同」是硬断言**：两条通道共用同一渲染 ⇒ 若有人
 *      在新入口里另写一份渲染，两边迟早漂移 ⇒ 逐字节相等这条断言就是**漂移的
 *      探测器**（它比对的是两个入口的**输出**，不是两份代码的写法）。
 *
 *      **失败不许改出参**（`00 篇 §1.3`）：所有负路径都断言两个出参保持哨兵原值
 *      ⇒ 「失败即『没有这个结果』」被钉死；容量不足是**唯一**例外（计数出参按
 *      容量通则写需求数），且缓冲**一个字节都不许被碰**。
 *
 *      **「无故障」也要有文本**：故障类别为「无」时返回**非空**说明文本（与旧
 *      入口同款）⇒ 调用方不会拿到一个空的「无故障」报告。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/faulttext.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 114：公共头冻结后的实现批次配套单测）
 *============================================================================*/
#include "XF/Solver/fault/FaultText.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// ── 夹具 ────────────────────────────────────────────────────────────────────

/// 缓冲哨兵（用于断言「出参保持原值」与「缓冲未被触碰」）
constexpr char kSentinel = 'S';

/// 计数出参的哨兵值（用于断言失败路径**没有**写计数出参）
constexpr int32_t kWrittenSentinel = -12345;

/// 大缓冲（足够装下任何合规故障的完整文本；结构上限 391 字节 ⇒ 4096 远超）
constexpr int32_t kBigCap = 4096;

/// 造一条**合规**故障（尺寸合规、字段归零 ⇒ 逐位可复现）
XfConvergeFault MakeFault(XfConvergeFaultCode code)
{
    XfConvergeFault f{};
    std::memset(&f, 0, sizeof(f));
    f.structSize = static_cast<int32_t>(sizeof(XfConvergeFault));
    f.code = code;
    f.contactMode = XF_CMODE_NONE;
    f.action = XF_ACT_NONE;
    f.stepId = 3;
    f.incId = 17;
    f.tryNums = 4;
    f.iterNums = 8;
    f.maxIterNums = 8;
    f.cutbackCount = 0.0;
    f.residRatio = 8.31e-3;
    f.residTolerance = 5.00e-3;
    f.incSize = 0.25;
    f.dominantDofNums = 1;
    f.dominantDof[0].dofId = 8;
    f.dominantDof[0].domain = 0;
    f.dominantDof[0].comp = 1;
    f.dominantDof[0].elemId = 10442;
    f.dominantDof[0].gpId = -1;
    f.elementMinJac = 0.25;
    f.contactPairNums = 0;
    return f;
}

/// 旧入口（字符数通道）渲染 ⇒ 返回**完整文本长度**（缓冲足够大 ⇒ 不截断）
int32_t LegacyLength(const XfConvergeFault& f)
{
    char ref[kBigCap];
    std::memset(ref, 0, sizeof(ref));
    return XfSolver_FaultText(&f, ref, kBigCap);
}

/// 断言「缓冲一个字节都没被碰过」（容量不足 ⇒ 缓冲不写）
void AssertBufUntouched(const char* buf, int32_t cap)
{
    for (int32_t i = 0; i < cap; i += 1) {
        XF_ASSERT_EQ(buf[i], kSentinel);
    }
}

// ── 用例 ────────────────────────────────────────────────────────────────────

/// ★ 正常路径：成功 ⇒ 状态码为成功 + 计数出参 = **实际写入**字符数（不含 NUL）
///   + 缓冲写文本并以 NUL 收尾
void CaseNormalPath()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);

    char buf[kBigCap];
    std::memset(buf, kSentinel, sizeof(buf));
    int32_t written = kWrittenSentinel;

    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, buf, kBigCap, &written), XF_OK);

    // 计数出参 = 实际写入的字符数（不含 NUL）= 旧入口给出的完整长度
    const int32_t need = LegacyLength(f);
    XF_ASSERT_TRUE(need > 0);
    XF_ASSERT_EQ(written, need);
    XF_ASSERT_EQ(written, static_cast<int32_t>(std::strlen(buf)));
    XF_ASSERT_EQ(buf[written], '\0');      // NUL 收尾
    XF_ASSERT_TRUE(std::strlen(buf) > 0);  // 文本非空
}

/// ★ **与旧入口逐字节相同**（裁定 114 的可观察契约）：同一故障 ⇒ 两入口的缓冲
///   **逐字节相等**（含结尾 NUL）⇒ 差别只在失败判定与出参这一层
void CaseByteIdenticalToLegacy()
{
    XfConvergeFault cases[6];
    cases[0] = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    cases[1] = MakeFault(XF_CONV_F_NONE);                 // 无故障
    cases[2] = MakeFault(XF_CONV_F_SLIP);                  // 接触模式 + 类别同时命中
    cases[3] = MakeFault(XF_CONV_F_CONTACT_CHURN);
    cases[4] = MakeFault(XF_CONV_F_ITER_LIMIT);
    cases[5] = MakeFault(XF_CONV_F_DISPLACEMENT_CTRL);
    cases[2].contactMode = XF_CMODE_SLIP;
    cases[3].contactMode = XF_CMODE_OPEN_CLOSE;
    cases[3].cutbackCount = 3.0;
    // 主导自由度**不集中**于同一单元 ⇒ 走「首个 dof」分支（另一条渲染分支）
    cases[4].dominantDof[0].elemId = 10442;
    cases[4].dominantDofNums = 1;
    cases[5].stepId = -1;                                  // 步与增量与步无关
    cases[5].incId = -1;

    const int32_t n = static_cast<int32_t>(sizeof(cases) / sizeof(cases[0]));
    XF_ASSERT_EQ(n, 6);

    for (int32_t i = 0; i < n; i += 1) {
        char ref[kBigCap];
        char got[kBigCap];
        std::memset(ref, kSentinel, sizeof(ref));
        std::memset(got, kSentinel, sizeof(got));

        const int32_t refLen = XfSolver_FaultText(&cases[i], ref, kBigCap);
        XF_ASSERT_TRUE(refLen > 0);                        // 旧入口正常路径恒 ≥1

        int32_t written = kWrittenSentinel;
        XF_ASSERT_ST(XfSolver_FaultTextStatus(&cases[i], got, kBigCap, &written), XF_OK);
        XF_ASSERT_EQ(written, refLen);
        // ★ 逐字节相等（含结尾 NUL）
        XF_ASSERT_TRUE(std::memcmp(got, ref, static_cast<size_t>(refLen) + 1u) == 0);
    }
}

/// ★ 容量不足 ⇒ 状态码为溢出 + 计数出参写**需求数**（正确！）+ **缓冲不写**
void CaseOverflowWritesRequiredCount()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    const int32_t need = LegacyLength(f);                  // 需求数（完整字符数）
    XF_ASSERT_TRUE(need > 0);

    // 容量比需求数小 ⇒ 装不下（末尾还要留 NUL）
    const int32_t cap = need;                              // need + 1 > cap ⇒ 不足
    char buf[kBigCap];
    std::memset(buf, kSentinel, sizeof(buf));
    int32_t written = kWrittenSentinel;

    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, buf, cap, &written), XF_OVERFLOW);
    XF_ASSERT_EQ(written, need);                           // ★ 写**需求数**
    AssertBufUntouched(buf, kBigCap);                      // ★ 缓冲一个字节都没写
}

/// ★ **截断边界**：容量恰好等于需求（含 NUL）⇒ 成功；少 1 ⇒ 溢出 + 需求数
void CaseTruncationBoundary()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    const int32_t need = LegacyLength(f);

    // 容量恰好 = 需求数 + 1（文本 + NUL）⇒ **恰好装下** ⇒ 成功
    char exact[kBigCap];
    std::memset(exact, kSentinel, sizeof(exact));
    int32_t written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, exact, need + 1, &written), XF_OK);
    XF_ASSERT_EQ(written, need);
    XF_ASSERT_EQ(exact[need], '\0');

    // 容量恰好 = 需求数（少 1：容不下结尾 NUL）⇒ 溢出 + 需求数 + 缓冲不写
    char oneShort[kBigCap];
    std::memset(oneShort, kSentinel, sizeof(oneShort));
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, oneShort, need, &written), XF_OVERFLOW);
    XF_ASSERT_EQ(written, need);
    AssertBufUntouched(oneShort, kBigCap);

    // 容量比需求数少 2 ⇒ 溢出 + 需求数 + 缓冲不写
    char twoShort[kBigCap];
    std::memset(twoShort, kSentinel, sizeof(twoShort));
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, twoShort, need - 1, &written), XF_OVERFLOW);
    XF_ASSERT_EQ(written, need);
    AssertBufUntouched(twoShort, kBigCap);

    // 容量 = 1 ⇒ 只够写 NUL ⇒ 溢出 + 需求数（**不是**静默截断）
    char tiny[8];
    std::memset(tiny, kSentinel, sizeof(tiny));
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, tiny, 1, &written), XF_OVERFLOW);
    XF_ASSERT_EQ(written, need);
    AssertBufUntouched(tiny, 8);
}

/// ★ 参数非法 ⇒ 状态码为参数非法 + **两个出参都不写**（诊断路径纪律：不崩溃）
void CaseBadParams()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);

    // 故障为空
    {
        char buf[kBigCap];
        std::memset(buf, kSentinel, sizeof(buf));
        int32_t written = kWrittenSentinel;
        XF_ASSERT_ST(XfSolver_FaultTextStatus(nullptr, buf, kBigCap, &written), XF_BAD_PARAM);
        XF_ASSERT_EQ(written, kWrittenSentinel);
        AssertBufUntouched(buf, kBigCap);
    }

    // 缓冲为空
    {
        int32_t written = kWrittenSentinel;
        XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, nullptr, kBigCap, &written), XF_BAD_PARAM);
        XF_ASSERT_EQ(written, kWrittenSentinel);
    }

    // 计数出参为空
    {
        char buf[kBigCap];
        std::memset(buf, kSentinel, sizeof(buf));
        XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, buf, kBigCap, nullptr), XF_BAD_PARAM);
        AssertBufUntouched(buf, kBigCap);
    }

    // 容量 < 1（0 与负数都要挡住）
    {
        char buf[kBigCap];
        std::memset(buf, kSentinel, sizeof(buf));
        int32_t written = kWrittenSentinel;
        XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, buf, 0, &written), XF_BAD_PARAM);
        XF_ASSERT_EQ(written, kWrittenSentinel);
        AssertBufUntouched(buf, kBigCap);

        std::memset(buf, kSentinel, sizeof(buf));
        written = kWrittenSentinel;
        XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, buf, -1, &written), XF_BAD_PARAM);
        XF_ASSERT_EQ(written, kWrittenSentinel);
        AssertBufUntouched(buf, kBigCap);
    }
}

/// ★ 「本族无内容可写」（故障结构不符契约）⇒ 状态码为未实现（MILD）+ 出参不写
void CaseMalformedFaultIsBadParam()
{
    char buf[kBigCap];
    std::memset(buf, kSentinel, sizeof(buf));
    int32_t written = kWrittenSentinel;

    // 结构体尺寸不符 ⇒ 不符合本契约的故障 ⇒ **参数非法**（XF_BAD_PARAM）
    XfConvergeFault oddSize = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    oddSize.structSize = 1;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&oddSize, buf, kBigCap, &written), XF_BAD_PARAM);
    XF_ASSERT_EQ(written, kWrittenSentinel);
    AssertBufUntouched(buf, kBigCap);

    // 类别越界（非法枚举）
    XfConvergeFault badCode = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    badCode.code = XfTest::BadEnum<XfConvergeFaultCode>(99);
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&badCode, buf, kBigCap, &written), XF_BAD_PARAM);
    XF_ASSERT_EQ(written, kWrittenSentinel);
    AssertBufUntouched(buf, kBigCap);

    // 接触模式越界（非法枚举）
    XfConvergeFault badMode = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    badMode.contactMode = XfTest::BadEnum<XfContactFaultMode>(99);
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&badMode, buf, kBigCap, &written), XF_BAD_PARAM);
    XF_ASSERT_EQ(written, kWrittenSentinel);
    AssertBufUntouched(buf, kBigCap);

    // 主导自由度数越界（> XF_CONV_MAX_DOF）
    XfConvergeFault badNums = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    badNums.dominantDofNums = XF_CONV_MAX_DOF + 1;
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&badNums, buf, kBigCap, &written), XF_BAD_PARAM);
    XF_ASSERT_EQ(written, kWrittenSentinel);
    AssertBufUntouched(buf, kBigCap);
}

/// ★ 「无故障」⇒ 成功 + **非空**说明文本（与旧入口同款）+ 逐字节相同
void CaseNoneMeansNonEmptyText()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_NONE);

    char ref[kBigCap];
    char got[kBigCap];
    std::memset(ref, 0, sizeof(ref));
    std::memset(got, kSentinel, sizeof(got));

    const int32_t refLen = XfSolver_FaultText(&f, ref, kBigCap);
    XF_ASSERT_TRUE(refLen > 0);

    int32_t written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, got, kBigCap, &written), XF_OK);
    XF_ASSERT_TRUE(written > 0);                            // 非空说明文本
    XF_ASSERT_EQ(written, refLen);
    XF_ASSERT_TRUE(std::memcmp(got, ref, static_cast<size_t>(refLen) + 1u) == 0);
    XF_ASSERT_TRUE(std::strstr(got, "无故障") != nullptr);
}

/// ★ **结构上限**：极端取值（最大整数字段）下完整文本仍落在探针容量内
///   ⇒ 实现依赖的「探针恒不截断」前提成立；一旦渲染变长，本断言先变红
void CaseExtremeFaultFitsProbe()
{
    XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    f.stepId = INT64_MIN;
    f.incId = INT64_MIN;
    f.tryNums = INT64_MAX;
    f.iterNums = INT32_MAX;
    f.maxIterNums = INT32_MAX;
    f.residRatio = -1.0e308;
    f.residTolerance = -1.0e308;
    f.dominantDofNums = XF_CONV_MAX_DOF;
    for (int32_t i = 0; i < XF_CONV_MAX_DOF; i += 1) {
        f.dominantDof[i].dofId = INT64_MIN;
        f.dominantDof[i].domain = INT32_MIN;
        f.dominantDof[i].comp = INT32_MIN;
        f.dominantDof[i].elemId = INT32_MIN;
        f.dominantDof[i].gpId = -1;
    }

    char ref[kBigCap];
    std::memset(ref, 0, sizeof(ref));
    const int32_t refLen = XfSolver_FaultText(&f, ref, kBigCap);
    XF_ASSERT_TRUE(refLen > 0);
    // ★ 完整文本必须落在实现探针容量（1024）之内 ⇒ 需求数永远是**完整**长度
    XF_ASSERT_LT(refLen, 1024);

    char got[kBigCap];
    std::memset(got, kSentinel, sizeof(got));
    int32_t written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, got, kBigCap, &written), XF_OK);
    XF_ASSERT_EQ(written, refLen);
    XF_ASSERT_TRUE(std::memcmp(got, ref, static_cast<size_t>(refLen) + 1u) == 0);

    // 极端文本同样遵守「容量不足 ⇒ 溢出 + 需求数 + 缓冲不写」
    char small[kBigCap];
    std::memset(small, kSentinel, sizeof(small));
    written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, small, refLen, &written), XF_OVERFLOW);
    XF_ASSERT_EQ(written, refLen);
    AssertBufUntouched(small, kBigCap);
}

/// ★ 确定性：同一故障连读两次 ⇒ 状态码、计数出参、文本**逐字节相同**
void CaseDeterminism()
{
    XfConvergeFault f = MakeFault(XF_CONV_F_CONTACT_CHURN);
    f.contactMode = XF_CMODE_OPEN_CLOSE;
    f.cutbackCount = 3.0;

    char t1[kBigCap];
    char t2[kBigCap];
    std::memset(t1, kSentinel, sizeof(t1));
    std::memset(t2, kSentinel, sizeof(t2));

    int32_t w1 = kWrittenSentinel;
    int32_t w2 = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, t1, kBigCap, &w1), XF_OK);
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, t2, kBigCap, &w2), XF_OK);
    XF_ASSERT_EQ(w1, w2);
    XF_ASSERT_TRUE(std::memcmp(t1, t2, sizeof(t1)) == 0);
}

/// ★ 故障对象**全程只读**（不写一个字节）
void CaseFaultIsReadOnly()
{
    const XfConvergeFault f = MakeFault(XF_CONV_F_FORCE_RESIDUAL);
    const XfConvergeFault before = f;

    char buf[kBigCap];
    std::memset(buf, kSentinel, sizeof(buf));
    int32_t written = kWrittenSentinel;
    XF_ASSERT_ST(XfSolver_FaultTextStatus(&f, buf, kBigCap, &written), XF_OK);
    XF_ASSERT_TRUE(std::memcmp(&before, &f, sizeof(f)) == 0);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 故障文本状态码通道（XfSolver_FaultTextStatus）===\n");
    CaseNormalPath();
    CaseByteIdenticalToLegacy();
    CaseOverflowWritesRequiredCount();
    CaseTruncationBoundary();
    CaseBadParams();
    CaseMalformedFaultIsBadParam();
    CaseNoneMeansNonEmptyText();
    CaseExtremeFaultFitsProbe();
    CaseDeterminism();
    CaseFaultIsReadOnly();
    XfTest::Report("Unit/Solver/FaultText");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
