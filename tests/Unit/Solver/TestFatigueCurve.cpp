/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Solver/TestFatigueCurve.cpp
 *  模块:   tests / unit / solver / fatiguecurve
 *  职责:   疲劳曲线**分析级登记与回读**的契约测试
 *          （D-10 裁定 115 丙-3：携带归属的分析级入口）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **这套件钉住的是「归属」**：曲线**归分析所有** ⇒ ① 登记后释放宿主副本
 *      仍可回读（**深拷贝**）；② 同一分析内同名重复登记 ⇒ **XF_BAD_PARAM** 且
 *      **原曲线逐字未变**（绝不静默覆盖）；③ 不同分析的同名曲线**互不影响**；
 *      ④ 查不到的名字 ⇒ **XF_NOT_IMPLEMENTED** 且**不写出参**；⑤ 分析销毁后
 *      登记/回读 ⇒ **XF_STALE_HANDLE**；⑥ **旧入口登记的曲线对本入口不可见**
 *      （两张表互不串台 —— 归属语义的核心断言）。
 *
 *      **失败码逐条对冻结头的失败矩阵块**：`structSize` 不符 / 空指针 / 数据点数
 *      < 3 / 数据非升序 ⇒ XF_BAD_PARAM；内存不足（曲线表容量耗尽）⇒ XF_OOM；
 *      查不到名字 ⇒ XF_NOT_IMPLEMENTED；句柄世代号不匹配 ⇒ XF_STALE_HANDLE。
 *
 *      **确定性也要钉**：同一 (分析, 名字) 两次回读 ⇒ 视图**指向同一地址**且内容
 *      **逐位相同** ⇒ 表里没有隐藏的时间戳、指针抖动或未初始化填充。
 *
 *      **为什么要有「变红」的能力才算判据**：一条只会绿的断言等于没有断言。
 *      故本套件的每条负路径断言都对应实现里的一个分支；把实现的分支改坏（把
 *      深拷贝改成持有宿主指针、把同名改成静默覆盖、把查不到改成写出参）时本套件
 *      必须变红。
 *
 *      **失败不许变成崩溃**：断言框架**不中断**套件 ⇒ 取到的视图若无效，后续的
 *      逐字段断言若直接解引用就会变成**段错误**（判据失声）⇒ 一律经
 *      `ViewCopy()` 取**值副本**（无效 ⇒ 记一次失败并返回零值）。
 *
 *      **诚实边界**：旧入口 `XfFatigue_RegisterCurve` **今天仍是生成桩**（恒返
 *      XF_NOT_IMPLEMENTED）⇒ 「旧入口登记 ⇒ 分析级查不到」这一半在今天**是由
 *      桩本身保证**的（断言仍然成立，因为两张表本就独立）；本套件只断言**两张表
 *      互不可见**这一**语义**，不依赖旧入口的具体行为。
 *------------------------------------------------------------------------------
 *  依赖:   xf/solver/fatiguecurve.h、xf/solver/fatigue.h、xf/solver/analysis.h、
 *          tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   non-thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（D-10 裁定 115 丙-3 承载实现回归）
 *============================================================================*/
#include "XF/Solver/core/Analysis.h"
#include "XF/Solver/fatigue/Fatigue.h"
#include "XF/Solver/fatigue/FatigueCurve.h"

#include "XF/Core/Handle.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

/// 造一份**合法的分析规格**（版本化字段逐项填对）
XfAnalysisSpec MakeSpec()
{
    XfAnalysisSpec spec{};
    std::memset(&spec, 0, sizeof(spec));
    spec.structSize = static_cast<int32_t>(sizeof(XfAnalysisSpec));
    spec.mesh = XF_HANDLE_NULL;            // 网格可空（本项不校验网格活性）
    spec.domainNums = 1;
    spec.stepReserve = 0;
    spec.parallel.structSize = static_cast<int32_t>(sizeof(XfParallelConfig));
    spec.parallel.threadNums = 1;
    spec.parallel.pinCore = 1;
    spec.parallel.balancedChunks = 1;
    spec.parallel.numaAware = 0;
    return spec;
}

/// 造一个**分析**（出参是单指针：整数句柄族 ⇒ 传**句柄变量的地址**）
bool CreateAnalysis(XfAnalysis* ana)
{
    const XfAnalysisSpec spec = MakeSpec();
    return XfAnalysis_Create(&spec, ana) == XF_OK;
}

/// 造一条**合法**的疲劳曲线（点数 ∈ [3, 32]、应力幅严格升序）
XfFatigueCurve MakeCurve(double base, int32_t points)
{
    XfFatigueCurve c{};
    std::memset(&c, 0, sizeof(c));
    c.structSize = static_cast<int32_t>(sizeof(XfFatigueCurve));
    c.points = points;
    for (int32_t i = 0; i < points; ++i) {
        c.logN[i] = 3.0 + static_cast<double>(i);
        c.stress[i] = base + static_cast<double>(i);
    }
    c.fatigueLimit = base * 0.5;
    c.eModulus = 2.1e11;
    c.nuRatio = 0.3;
    return c;
}

/// 造一个**指针哨兵**（用于验证「失败不写出参」）
const XfFatigueCurve* Sentinel()
{
    return reinterpret_cast<const XfFatigueCurve*>(static_cast<std::uintptr_t>(0x1234));
}

/// 安全取一份**值副本**（视图无效 ⇒ 记一次失败并返回零值 ⇒ 绝不崩溃）
XfFatigueCurve ViewCopy(const XfFatigueCurve* view)
{
    XfFatigueCurve out{};
    std::memset(&out, 0, sizeof(out));
    if (view == nullptr || view == Sentinel()) {
        XF_ASSERT_TRUE(false);            // 视图无效 ⇒ 记失败（不中断套件）
        return out;
    }
    return *view;
}

/// 两条曲线的**数据是否逐字相同**（比较全部字段，不比填充字节）
bool SameCurveData(const XfFatigueCurve* a, const XfFatigueCurve* b)
{
    if (a->structSize != b->structSize || a->points != b->points) {
        return false;
    }
    for (int32_t i = 0; i < a->points; ++i) {
        if (a->logN[i] != b->logN[i] || a->stress[i] != b->stress[i]) {
            return false;
        }
    }
    return a->fatigueLimit == b->fatigueLimit && a->eModulus == b->eModulus &&
           a->nuRatio == b->nuRatio;
}

/// ★ **深拷贝**：登记后**搅乱宿主的副本** ⇒ 回读内容仍逐字正确
///
/// ⚠ 宿主释放自己的副本 ⇒ 内核数据若持有宿主指针 ⇒ 此刻已被破坏 ⇒ 本用例能
///   把「持有指针」的实现当场判红。
void CaseDeepCopy()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));

    char nameBuf[6];                      // "SSSSS"（5 字符 + NUL）
    std::memset(nameBuf, 'S', sizeof(nameBuf));
    nameBuf[sizeof(nameBuf) - 1u] = '\0';

    XfFatigueCurve host = MakeCurve(100.0, 5);
    XF_ASSERT_OK(XfFatigueCurve_Register(&ana, nameBuf, &host));

    // 宿主「释放」自己的副本（等价：内存内容被覆盖）
    std::memset(&host, static_cast<int>(0xA5), sizeof(host));
    std::memset(nameBuf, static_cast<int>(0xA5), sizeof(nameBuf));

    // 名字也被覆盖 ⇒ 只能靠内核的**深拷贝**找回这条曲线
    const XfFatigueCurve* view = Sentinel();
    XF_ASSERT_OK(XfFatigueCurve_Ask(&ana, "SSSSS", &view));
    XF_ASSERT_TRUE(view != Sentinel());
    const XfFatigueCurve got = ViewCopy(view);
    XF_ASSERT_EQ(got.points, 5);
    XF_ASSERT_NEAR(got.stress[0], 100.0, 0.0);
    XF_ASSERT_NEAR(got.stress[4], 104.0, 0.0);
    XF_ASSERT_NEAR(got.fatigueLimit, 50.0, 0.0);
    XF_ASSERT_NEAR(got.eModulus, 2.1e11, 0.0);

    XfAnalysis_Destroy(&ana);
}

/// ★ **同名即失败，绝不静默覆盖**：原曲线逐字未变
void CaseDuplicateName()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));

    const XfFatigueCurve first = MakeCurve(100.0, 4);
    const XfFatigueCurve second = MakeCurve(999.0, 6);   // 数据完全不同
    XF_ASSERT_OK(XfFatigueCurve_Register(&ana, "S355_SN", &first));

    const XfFatigueCurve* view = nullptr;
    XF_ASSERT_OK(XfFatigueCurve_Ask(&ana, "S355_SN", &view));

    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "S355_SN", &second), XF_BAD_PARAM);

    // 原曲线**逐字未变**（没有被第二次登记覆盖）
    const XfFatigueCurve* again = nullptr;
    XF_ASSERT_OK(XfFatigueCurve_Ask(&ana, "S355_SN", &again));
    XF_ASSERT_TRUE(view == again);
    const XfFatigueCurve got = ViewCopy(again);
    XF_ASSERT_EQ(got.points, 4);
    XF_ASSERT_NEAR(got.stress[0], 100.0, 0.0);
    XF_ASSERT_NEAR(got.stress[3], 103.0, 0.0);
    XF_ASSERT_TRUE(!SameCurveData(&got, &second));

    XfAnalysis_Destroy(&ana);
}

/// ★ **不同分析的同名曲线互不影响**（各查各的）
void CaseCrossAnalysis()
{
    XfAnalysis a1 = XF_HANDLE_NULL;
    XfAnalysis a2 = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&a1));
    XF_ASSERT_TRUE(CreateAnalysis(&a2));

    const XfFatigueCurve c1 = MakeCurve(100.0, 4);
    const XfFatigueCurve c2 = MakeCurve(700.0, 7);
    XF_ASSERT_OK(XfFatigueCurve_Register(&a1, "shared", &c1));
    XF_ASSERT_OK(XfFatigueCurve_Register(&a2, "shared", &c2));   // 同名、不同分析 ⇒ 各自成功

    const XfFatigueCurve* v1 = nullptr;
    const XfFatigueCurve* v2 = nullptr;
    XF_ASSERT_OK(XfFatigueCurve_Ask(&a1, "shared", &v1));
    XF_ASSERT_OK(XfFatigueCurve_Ask(&a2, "shared", &v2));
    XF_ASSERT_TRUE(v1 != v2);                                   // 两张表 ⇒ 两个视图
    const XfFatigueCurve g1 = ViewCopy(v1);
    const XfFatigueCurve g2 = ViewCopy(v2);
    XF_ASSERT_EQ(g1.points, 4);
    XF_ASSERT_EQ(g2.points, 7);
    XF_ASSERT_NEAR(g1.stress[0], 100.0, 0.0);
    XF_ASSERT_NEAR(g2.stress[0], 700.0, 0.0);

    XfAnalysis_Destroy(&a1);
    XfAnalysis_Destroy(&a2);
}

/// ★ **查不到 ⇒ XF_NOT_IMPLEMENTED 且不写出参**（出参保持哨兵）
void CaseAskMissing()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));

    // 本分析内**一条曲线都没登记** ⇒ 查不到
    const XfFatigueCurve* view = Sentinel();
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, "never_registered", &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == Sentinel());

    // 登记过别的名字 ⇒ 查不到的名字仍是 NOT_IMPLEMENTED，且**不写**出参
    const XfFatigueCurve c = MakeCurve(100.0, 3);
    XF_ASSERT_OK(XfFatigueCurve_Register(&ana, "present", &c));
    view = Sentinel();
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, "absent", &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == Sentinel());

    // 空指针 ⇒ XF_BAD_PARAM（参数本身非法），出参同样不写
    view = Sentinel();
    XF_ASSERT_ST(XfFatigueCurve_Ask(nullptr, "present", &view), XF_BAD_PARAM);
    XF_ASSERT_TRUE(view == Sentinel());
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, nullptr, &view), XF_BAD_PARAM);
    XF_ASSERT_TRUE(view == Sentinel());
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, "present", nullptr), XF_BAD_PARAM);

    XfAnalysis_Destroy(&ana);
}

/// ★ **分析销毁后 ⇒ XF_STALE_HANDLE**（曲线随分析释放 ⇒ 登记与回读必然失败）
void CaseStaleHandle()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));
    const XfFatigueCurve c = MakeCurve(100.0, 3);
    XF_ASSERT_OK(XfFatigueCurve_Register(&ana, "doomed", &c));
    XfAnalysis_Destroy(&ana);            // 分析销毁 ⇒ 句柄悬空

    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "doomed", &c), XF_STALE_HANDLE);
    const XfFatigueCurve* view = Sentinel();
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, "doomed", &view), XF_STALE_HANDLE);
    XF_ASSERT_TRUE(view == Sentinel());  // 失败不写出参

    // 句柄**形态**非法（不是有效句柄）⇒ XF_BAD_PARAM（参数本身非法）
    XfAnalysis bogus = XF_HANDLE_NULL;
    XF_ASSERT_ST(XfFatigueCurve_Register(&bogus, "x", &c), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigueCurve_Ask(&bogus, "x", &view), XF_BAD_PARAM);
    XF_ASSERT_TRUE(view == Sentinel());
}

/// ★ **参数非法 ⇒ XF_BAD_PARAM**：structSize 不符 / 空指针 / 点数 < 3 / 非升序
void CaseBadParams()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));
    const XfFatigueCurve c = MakeCurve(100.0, 4);

    XF_ASSERT_ST(XfFatigueCurve_Register(nullptr, "n", &c), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, nullptr, &c), XF_BAD_PARAM);
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "n", nullptr), XF_BAD_PARAM);

    // structSize 不符（版本化结构体：尺寸必须逐字相符）
    XfFatigueCurve odd = c;
    odd.structSize = static_cast<int32_t>(sizeof(XfFatigueCurve)) + 1;
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "n", &odd), XF_BAD_PARAM);
    odd.structSize = 0;
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "n", &odd), XF_BAD_PARAM);

    // 数据点数 < 3
    XfFatigueCurve few = c;
    few.points = 2;
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "n", &few), XF_BAD_PARAM);
    few.points = 0;
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "n", &few), XF_BAD_PARAM);

    // 数据非升序（应力幅倒序 ⇒ 插值无定义）
    XfFatigueCurve unsorted = c;
    unsorted.stress[1] = unsorted.stress[0] - 1.0;
    XF_ASSERT_ST(XfFatigueCurve_Register(&ana, "n", &unsorted), XF_BAD_PARAM);

    // 上面每条负路径都**没有**登记成功 ⇒ 表里没有 "n"
    const XfFatigueCurve* view = Sentinel();
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, "n", &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == Sentinel());

    XfAnalysis_Destroy(&ana);
}

/// ★ **内存不足 ⇒ XF_OOM**（曲线表容量耗尽）
///
/// ⚠ 容量是**实现内定的上界**（定容的族私有状态块）⇒ 本用例**不写死**容量，
///   而是「一直登记到失败」⇒ 失败码必须是 XF_OOM（不是别的失败）。
void CaseOutOfMemory()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));
    const XfFatigueCurve c = MakeCurve(100.0, 3);

    int32_t registered = 0;
    XfStatus st = XF_OK;
    for (int32_t i = 0; i < 4096; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap_%d", static_cast<int>(i));
        st = XfFatigueCurve_Register(&ana, name, &c);
        if (st != XF_OK) {
            break;
        }
        registered += 1;
    }
    XF_ASSERT_ST(st, XF_OOM);
    XF_ASSERT_TRUE(registered > 0);       // 至少登记成功过一条 ⇒ 失败来自容量而非参数

    XfAnalysis_Destroy(&ana);
}

/// ★ **确定性**：同一 (分析, 名字) 两次回读 ⇒ 同一地址 + 逐位相同
void CaseDeterminism()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));
    const XfFatigueCurve c = MakeCurve(100.0, 5);
    XF_ASSERT_OK(XfFatigueCurve_Register(&ana, "det", &c));

    const XfFatigueCurve* v1 = nullptr;
    const XfFatigueCurve* v2 = nullptr;
    XF_ASSERT_OK(XfFatigueCurve_Ask(&ana, "det", &v1));
    XF_ASSERT_OK(XfFatigueCurve_Ask(&ana, "det", &v2));
    XF_ASSERT_TRUE(v1 == v2);                       // 同一处地址
    if (v1 != nullptr && v2 != nullptr) {
        XF_ASSERT_TRUE(std::memcmp(v1, v2, sizeof(*v1)) == 0);   // 内容逐位相同
    } else {
        XF_ASSERT_TRUE(false);
    }
    XF_ASSERT_TRUE(v1 != &c);                       // 是内核的副本，不是宿主的缓冲

    XfAnalysis_Destroy(&ana);
}

/// ★ **归属语义的核心断言**：旧入口（进程级）与分析级**两张表互不串台**
void CaseOwnershipIsolation()
{
    XfAnalysis ana = XF_HANDLE_NULL;
    XF_ASSERT_TRUE(CreateAnalysis(&ana));
    const XfFatigueCurve c = MakeCurve(100.0, 4);

    // ① 分析级登记的曲线 ⇒ 旧入口查不到（两张表独立）
    XF_ASSERT_OK(XfFatigueCurve_Register(&ana, "analysis_only", &c));
    const XfFatigueCurve* legacy = Sentinel();
    XF_ASSERT_ST(XfFatigue_AskCurve("analysis_only", &legacy), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(legacy == Sentinel());

    // ② 旧入口登记的曲线 ⇒ 分析级查不到
    //    ⚠ 旧入口今天是**生成桩**（恒返 XF_NOT_IMPLEMENTED）⇒ 这里**不断言**它
    //       的返回码（将来它落地后应是 XF_OK）⇒ 只断言「两张表互不可见」这一
    //       **语义**（今天与将来都成立）。
    const XfStatus legacySt = XfFatigue_RegisterCurve("legacy_only", &c);
    (void)legacySt;
    const XfFatigueCurve* view = Sentinel();
    XF_ASSERT_ST(XfFatigueCurve_Ask(&ana, "legacy_only", &view), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(view == Sentinel());

    // ③ 分析级的那条**仍**可回读（旧入口的调用没有污染它）
    XF_ASSERT_OK(XfFatigueCurve_Ask(&ana, "analysis_only", &view));
    XF_ASSERT_TRUE(view != Sentinel());

    XfAnalysis_Destroy(&ana);
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L8 疲劳曲线分析级登记与回读（裁定 115 丙-3）===\n");
    CaseDeepCopy();
    CaseDuplicateName();
    CaseCrossAnalysis();
    CaseAskMissing();
    CaseStaleHandle();
    CaseBadParams();
    CaseOutOfMemory();
    CaseDeterminism();
    CaseOwnershipIsolation();
    XfTest::Report("Unit/Solver/FatigueCurve");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
