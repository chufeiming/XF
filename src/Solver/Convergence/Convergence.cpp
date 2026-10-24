/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/Convergence/Convergence.cpp
 *  模块:   solver（L8 求解） / convergence（收敛诊断规则引擎真实实现）
 *  职责:   实现 Convergence.h 的三个入口：由故障推出建议动作（确定性规则表）、把故障
 *          渲染成人类可读文本（稳定报告行）、按分析取故障的**只读转发**
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件承担 Convergence.h 的三个入口**：两个纯函数（建议动作 / 稳定文本）
 *      与**按分析取故障的只读转发** `XfSolver_AskFault`。后者转发到**该分析的内嵌
 *      ctx** 的故障槽（`Solver/Fault.h`）⇒ 与 ctx 级通道是**同一份数据**的两种取法
 *      （「一分析一 ctx」是转发成立的前提，见 `Solver/LayerCtx.h` 的告警）。
 *
 *      **规则表是表驱动而非 if-else 链**（`Convergence.h` 文件头）：规则表可被测试
 *      穷举，if-else 链不能。故 09 篇 §7.4 **rev2** 的 **20 条**规则在本文件里是一张
 *      **常量表**，**按序求值、命中即返回**（与设计资料同序）。
 *
 *      **rev2 对齐（2026-10-20 · 裁定 176）**：设计资料把规则表由 15 条扩为 20 条 ——
 *      ① 新增 5 条**专属**规则（13 `DISP_CORRECTION` / 14 `ENERGY` / 15 `CONTACT_STATE`
 *      / 16 `ARCLEN` / 17 `ITER_LIMIT`），旧 13/14/15 顺延为 **18/19/20**；② 这 5 条
 *      **必须插在旧 13/14 之前** ⇒ **命中面必然变化**（§7.4「命中面对照」逐条列出）；
 *      ③ 规则 19 追加**收紧 1**（接触类失败不给「开线搜索」）。⇒ 实现与设计表的对应
 *      关系由**编译期断言**（`RulesMatchDesignTable`）钉住：规则号集合必须恰为 1..20
 *      （规则 13 两个动作分支 ⇒ 占两行）⇒ 少一条/多一条都**编译不过**。
 *
 *      **冻结结构体缺字段 ⇒ 用可判定的代理并留痕，不改结构体**：09 篇 §7.4 的规则
 *      1（零值）、4（churn 率）、7（maxCutback）、8（线搜索是否已启用）、12（接触面）、
 *      13/18（单调下降）、19（振荡）引用了 `XfConvergeFault` **并不携带**的量。本文件
 *      不偷偷扩结构体（冻结公共面），而是**逐条给出代理定义**，其**语义边界与偏差方向**
 *      已由 §15.2 的 P-1 ~ P-5 登记（消音不消迹）⇒ **代理不得删除**，也不得把规则改成
 *      「不可判定 ⇒ 不命中」。
 *
 *      **文本不用 snprintf**（`01 篇 §11.3` +既有先例 `src/Core/Service/Handle.cpp`）：
 *      十进制与科学计数一律**手写转换** —— ① 变参格式化是 CVE 级风险面；② locale 会让
 *      同一故障在不同进程打出不同文本 ⇒ 破坏日志可比性（确定性在日志层的延伸）。
 *
 *      **零分配**：本文件不申请任何内存（无 new/delete/malloc），工作面全是调用方给出的定长缓冲与栈上定长数组 ⇒ 诊断路径零分配、零失败模式。
 *------------------------------------------------------------------------------
 *  依赖:   solver/convergence、solver/layerctx、solver/fault（include/XF/Solver/Convergence.h）
 *  导出:   XfSolver_AskFault、XfSolver_NextAction、XfSolver_FaultText
 *  不变量: 同输入 ⇒ 输出逐字节相同（无时间戳、无 locale、无随机、无哈希序）；
 *          失败时出参保持原值；故障对象全程只读（不写一个字节）；转发只读（不写槽）
 *  线程:   immutable（纯查表 + 只读输入，无共享可变状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 164 判据 4：fault 通道的两个纯函数入口）
 *      2026-10-20  rev2  **规则表对齐 09 篇 §7.4 rev2（15 条 ⇒ 20 条）**（裁定 176）：
 *                        ① 新增 5 条专属规则（13–17），旧 13/14/15 顺延为 18/19/20；
 *                        ② 规则 19 加**收紧 1**（接触类失败不给「开线搜索」）；
 *                        ③ 代理**全部保留**（§15.2 的 P-1 ~ P-5 已登记其偏差方向），
 *                           并新增**编译期断言**钉住「规则号集合 == 1..20」。
 *                        ⚠ **公共面零变化**（未动任何公共头 ⇒ ABI 零漂移）。
 *      2026-10-20  rev3  **`XfSolver_AskFault` 换桩为真**（`L8-CTX-WIRING` ·
 *                        D-10 裁定 73 子项 1 · 裁定 172 的解锁项）：**只读转发**
 *                        分析句柄 → 该分析的**内嵌 ctx**（经公共入口
 *                        `XfSolver_AskCtx` 借用）→ ctx 故障槽（经公共入口
 *                        `XfSolver_AskFaultCtx` 读回）⇒ 与 ctx 级通道是**同一份
 *                        数据**的两种取法；**零公共面变化**（入口早已在 ABI 基线）
 *                        ⇒ **不需要 ABI 重基线**。⚠ 入参形态：`analysis` 是**分析
 *                        句柄的地址**（与 `XfSolver_AskCtx` 同形：`XfAnalysis ana;
 *                        XfSolver_AskFault(&ana, &f);`）——公共头的 `void*` 形参
 *                        表达不了「整数句柄」，故以指针形态承载（**未改公共面**）。
 *                        ⚠ 失败**一律不写出参**（分析不存在 / 已销毁 ⇒
 *                        `XF_BAD_PARAM`；槽内无故障 ⇒ `XF_NOT_IMPLEMENTED`（MILD））。
 *============================================================================*/
#include "XF/Solver/core/Convergence.h"

#include "XF/Solver/fault/Fault.h"
#include "XF/Solver/core/LayerCtx.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

// ── 定长文本写入器（零分配 · 无 locale · 无 snprintf）────────────────────────

/// 定长文本缓冲写入器：**恒以 NUL 收尾**，超出容量即**截断**（不失败、不崩溃）。
struct TextBuf {
    char*   buf;   ///< 目标缓冲
    int32_t cap;   ///< 容量（字节；≥1）
    int32_t len;   ///< 已写字符数（不含 NUL）

    /// 追加单字符（截断时静默丢弃多余字符）
    void PutChar(char c)
    {
        if (len < cap - 1) {
            buf[len] = c;
            len += 1;
        }
        buf[len] = '\0';      // len ≤ cap−1 ⇒ 下标恒合法
    }

    /// 追加字符串（逐字符；遇 NUL 停）
    void PutStr(const char* s)
    {
        int32_t i = 0;
        while (s[i] != '\0') {
            PutChar(s[i]);
            i += 1;
        }
    }

    /// 追加无符号十进制（**手写转换**：无 locale、无变参）
    void PutU64(uint64_t v)
    {
        char tmp[24];
        int32_t n = 0;
        do {
            tmp[n] = static_cast<char>('0' + static_cast<int32_t>(v % 10u));
            n += 1;
            v /= 10u;
        } while ((v != 0u) && (n < 24));

        while (n > 0) {
            n -= 1;
            PutChar(tmp[n]);
        }
    }

    /// 追加有符号十进制（负数取绝对值用无符号算，避开 INT64_MIN 取负溢出）
    void PutI64(int64_t v)
    {
        if (v < 0) {
            PutChar('-');
            const uint64_t m = static_cast<uint64_t>(-(v + 1)) + 1u;
            PutU64(m);
        } else {
            PutU64(static_cast<uint64_t>(v));
        }
    }

    /// 追加科学计数（**3 位有效数字**，形如 `8.31e-3` / `5.00e-3` / `1.00e+0`）。
    /// 归一化每步一次舍入 ⇒ 累计相对误差 ≲ 4e-14（远小于 3 位有效数字的判定裕度）。
    void PutSci(double v)
    {
        if (std::isnan(v)) {
            PutStr("nan");
            return;
        }
        if (std::isinf(v)) {
            PutStr((v < 0.0) ? "-inf" : "inf");
            return;
        }
        const bool neg = std::signbit(v);
        double a = v;
        if (a < 0.0) {
            a = -a;
        }
        if (a == 0.0) {
            if (neg) {
                PutChar('-');
            }
            PutStr("0.00e+0");
            return;
        }

        // 归一化到 [1,10)：每次乘/除 10 只引入一次舍入，且中间值恒在 [1,100) ⇒ 不溢出
        int32_t e10 = 0;
        double x = a;
        while (x < 1.0) {
            x *= 10.0;
            e10 -= 1;
        }
        while (x >= 10.0) {
            x /= 10.0;
            e10 += 1;
        }

        int32_t n = static_cast<int32_t>(std::round(x * 100.0));
        if (n >= 1000) {       // 9.995+ 舍入进位 ⇒ 改写为 1.00e(e10+1)
            n = 100;
            e10 += 1;
        }
        PutChar(static_cast<char>('0' + (n / 100)));
        PutChar('.');
        PutChar(static_cast<char>('0' + ((n / 10) % 10)));
        PutChar(static_cast<char>('0' + (n % 10)));
        PutChar('e');
        if (e10 < 0) {
            PutChar('-');
            e10 = -e10;
        } else {
            PutChar('+');
        }
        PutI64(static_cast<int64_t>(e10));
    }

    /// 收尾：补 NUL 并返回**实际写入的字符数**（不含 NUL）
    int32_t Finish()
    {
        buf[len] = '\0';
        return len;
    }
};

/// 把定长缓冲拷进调用方的提示缓冲（**至多 XF_DIAG_TEXT_MAX−1 字符 + NUL**）。
/// ⚠ 调用方的 `hint` **没有容量参数**（`Convergence.h` 的出参契约是「定长缓冲」），
///   故本实现按 `XF_DIAG_TEXT_MAX` 自行封顶，绝不越界写。
void CopyHint(char* dst, const char* src, int32_t len)
{
    int32_t i = 0;
    while ((i < len) && (i < XF_DIAG_TEXT_MAX - 1)) {
        dst[i] = src[i];
        i += 1;
    }
    dst[i] = '\0';
}

// ── 规则表（09 篇 §7.4 rev2 · 20 条 · 按序求值命中即返回）───────────────────

/// 规则的**判据形态**（表驱动：条件列不是 if-else 链）
enum class RuleKind : int32_t {
    kByCode,               ///< 仅按失败准则类别命中（规则 1/2/3/8/9/10/14/16/17）
    kByMode,               ///< 仅按接触失败模式命中（规则 5）
    kByModeAndCode,        ///< 接触模式 + 失败准则类别同时命中（规则 6）
    kChurnRate,            ///< 接触模式 + churn 率超阈（规则 4；代理见 §15.2 P-2）
    kCutbackBudget,        ///< 类别 + 尝试次数超切割预算一半（规则 7；代理见 §15.2 P-3）
    kMultiDomain,          ///< 类别 + 主导自由度跨 ≥kMultiDomainThreshold 个域（规则 11）
    kContactFace,          ///< 类别 + 主导自由度集中于单一接触面（规则 12；代理见 §15.2 P-5）
    kDispCorrectionNear,   ///< 类别 + 「只差一点点」分支（规则 13 的第一支）
    kDispCorrectionFar,    ///< 类别 + 其余分支（规则 13 的第二支）
    kContactState,         ///< 类别 + 「规则 4/5 均不命中」（规则 15）
    kNearTolerance,        ///< 迭代未达上限 + 残差接近容差（规则 18；代理见 §4.5）
    kIterLimitNoContact,   ///< 迭代达上限 + 非接触类（规则 19；含**收紧 1**）
    kFallback              ///< 其余（默认规则 20）
};

/// 一条规则（**表内顺序即求值顺序**）
struct Rule {
    int32_t           no;      ///< 09 篇 §7.4 的**设计规则号**（审计用；不参与判定）
    RuleKind          kind;    ///< 判据形态
    XfConvergeFaultCode code;  ///< 类别选择子
    XfContactFaultMode mode;  ///< 接触模式选择子
    XfConvergeAction  action;  ///< 命中后的建议动作
    const char*       hint;    ///< 提示文本模板（{R}=残差比 {T}=容差 {N}=主导自由度数）
};

/// churn 率阈值（09 篇 §7.4 规则 4：>50%）
constexpr double kChurnRateThreshold = 0.5;
/// 最大切割次数**默认值**（09 篇 §6 默认表：maxCutback = 5）——冻结结构体不携带
/// 该选项，故规则 7 用它作代理（见 §15.2 P-3）。
constexpr int32_t kMaxCutbackDefault = 5;
/// 跨域阈值（09 篇 §7.4 规则 11：主导自由度跨 ≥3 个域）
constexpr int32_t kMultiDomainThreshold = 3;
/// 「只差一点点」倍数（09 篇 §7.4 规则 13/18 的可判定代理，见证据报告 §4.5）
constexpr double kNearToleranceFactor = 2.0;
/// 「集中于一个接触面」所需的**最少主导自由度数**（1 条不构成“集中”，见 §4.4）
constexpr int32_t kMinConcentratedDofs = 2;

/// 规则表（**顺序 = 09 篇 §7.4 rev2 的规则号顺序**；末行必为兜底规则）
///
/// ⚠ **行数 21 ≠ 规则数 20**：规则 13 的动作列是**条件式**（「只差一点点 ⇒ 放宽容差；
///   否则 ⇒ 减小增量」）⇒ 表里拆成**两行**（同一个设计规则号 `no` = 13），
///   靠「按序求值、命中即返回」复现该条件式 ⇒ 表仍是一张**纯判据表**，无 if-else 链。
constexpr Rule kRules[] = {
    // 规则 1（零值子条件不可判定 ⇒ 代理放弃该子条件；偏差见 §15.2 P-1）
    {1, RuleKind::kByCode, XF_CONV_F_TANGENT_SINGULAR, XF_CMODE_NONE, XF_ACT_REVIEW_CONSTRAINT,
     "切线近奇异：检查约束/MPC/接触对定义（减小增量无效）"},
    // 规则 2
    {2, RuleKind::kByCode, XF_CONV_F_NEGATIVE_JACOBIAN, XF_CMODE_NONE, XF_ACT_REVIEW_MESH,
     "单元雅可比非正：检查网格畸变，必要时重划网格"},
    // 规则 3
    {3, RuleKind::kByCode, XF_CONV_F_PLASTIC_REMAP, XF_CMODE_NONE, XF_ACT_REVIEW_MATERIAL,
     "本构返回映射失败：检查材料曲线单调性与软化段"},
    // 规则 4（churn 率不可判定 ⇒ 代理取切割率；语义错位见 §15.2 P-2）
    {4, RuleKind::kChurnRate, XF_CONV_F_NONE, XF_CMODE_OPEN_CLOSE, XF_ACT_RELAX_CONTACT,
     "接触开闭翻转：提高罚刚度或减小增量"},
    // 规则 5
    {5, RuleKind::kByMode, XF_CONV_F_NONE, XF_CMODE_PENETRATION, XF_ACT_RELAX_CONTACT,
     "接触穿透超限：提高罚刚度"},
    // 规则 6
    {6, RuleKind::kByModeAndCode, XF_CONV_F_SLIP, XF_CMODE_SLIP, XF_ACT_RELAX_CONTACT,
     "摩擦滑移不收敛：启用摩擦稳化或降低摩擦系数梯度"},
    // 规则 7（maxCutback 不在契约内 ⇒ 代理取默认值；偏差见 §15.2 P-3）
    {7, RuleKind::kCutbackBudget, XF_CONV_F_CONTACT_CHURN, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "接触反复开合：减小该步的初始增量"},
    // 规则 8（「是否已启用」不可判定 ⇒ 代理恒给前者；偏差见 §15.2 P-4）
    {8, RuleKind::kByCode, XF_CONV_F_LINE_SEARCH, XF_CMODE_NONE, XF_ACT_ENABLE_LINE_SEARCH,
     "线搜索失败：开启线搜索以改善牛顿步下降性"},
    // 规则 9
    {9, RuleKind::kByCode, XF_CONV_F_DISPLACEMENT_CTRL, XF_CMODE_NONE, XF_ACT_USE_ARCLEN,
     "控制自由度切线刚度非正：改用弧长法"},
    // 规则 10
    {10, RuleKind::kByCode, XF_CONV_F_SNAPBACK, XF_CMODE_NONE, XF_ACT_USE_ARCLEN,
     "检测到 snap-back：改用弧长法"},
    // 规则 11
    {11, RuleKind::kMultiDomain, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, XF_ACT_REVIEW_LOADING,
     "主导自由度跨多个域：检查载荷施加方式（集中力尖峰）"},
    // 规则 12（接触面不可判定 ⇒ 代理取「同一 elemId」；偏差见 §15.2 P-5）
    {12, RuleKind::kContactFace, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, XF_ACT_RELAX_CONTACT,
     "主导自由度集中于单一接触面：调整罚刚度或接触搜索"},
    // 规则 13（rev2 新增 · 两支：「只差一点点」⇒ 放宽容差；否则 ⇒ 减小增量）
    {13, RuleKind::kDispCorrectionNear, XF_CONV_F_DISP_CORRECTION, XF_CMODE_NONE,
     XF_ACT_REDUCE_TOLERANCE,
     "残差仅略高于容差：可放宽容差（当前 {R}，目标 {T}）"},
    {13, RuleKind::kDispCorrectionFar, XF_CONV_F_DISP_CORRECTION, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "位移修正量超标：减小该步的初始增量"},
    // 规则 14（rev2 新增 · 步长族 · **显式排除「放宽容差」**）
    {14, RuleKind::kByCode, XF_CONV_F_ENERGY, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "能量失衡：减小该步的初始增量（瞬态则减小时间离散步长）"},
    // 规则 15（rev2 新增 · 接触族 · 与规则 4/5 互斥）
    {15, RuleKind::kContactState, XF_CONV_F_CONTACT_STATE, XF_CMODE_NONE, XF_ACT_RELAX_CONTACT,
     "接触状态跳变超限：调整罚刚度 / 接触搜索 / 摩擦正则"},
    // 规则 16（rev2 新增 · 弧长参数族 · **不得**给 USE_ARCLEN）
    {16, RuleKind::kByCode, XF_CONV_F_ARCLEN, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "弧长法交叉点求解失败：减小弧长增量 Δl（初始弧长）或收紧弧长上限"},
    // 规则 17（rev2 新增 · 症状类兜底 · **与规则 19 显式区分** ⇒ 不给线搜索）
    {17, RuleKind::kByCode, XF_CONV_F_ITER_LIMIT, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "迭代耗尽且无单一准则突出超标：减小该步的初始增量"},
    // 规则 18（旧规则 13 顺延 · 「只差一点点」⇒ 放宽容差）
    {18, RuleKind::kNearTolerance, XF_CONV_F_NONE, XF_CMODE_NONE, XF_ACT_REDUCE_TOLERANCE,
     "残差仅略高于容差：可放宽容差（当前 {R}，目标 {T}）"},
    // 规则 19（旧规则 14 顺延 · **收紧 1**：接触类失败不给「开线搜索」）
    {19, RuleKind::kIterLimitNoContact, XF_CONV_F_NONE, XF_CMODE_NONE, XF_ACT_ENABLE_LINE_SEARCH,
     "迭代达上限仍未收敛：开启线搜索或减小增量"},
    // 规则 20（旧规则 15 顺延 · 默认：减小增量是普适动作）
    {20, RuleKind::kFallback, XF_CONV_F_NONE, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "减小该步的初始增量后重试"}
};

constexpr int32_t kRuleCount = static_cast<int32_t>(sizeof(kRules) / sizeof(kRules[0]));

/// **编译期**校验：本表与 09 篇 §7.4 rev2 的 **20 条**设计规则**一一对应**。
///
/// 判据：① 规则号落在 1..20；② 规则号**非降序**（与「按序求值」同向）；③ 恰好覆盖
/// 20 个不同规则号；④ 规则 13 恰占两行（两个动作分支）⇒ 共 21 行。
/// ⇒ **实现少一条 / 多一条 / 插错位置 ⇒ 编译不过**（而不是"测试碰巧还绿"）。
constexpr bool RulesMatchDesignTable()
{
    bool seen[21] = {};
    int32_t distinct = 0;
    int32_t prev = 0;
    int32_t no13 = 0;
    for (int32_t i = 0; i < kRuleCount; i += 1) {
        const int32_t n = kRules[i].no;
        if ((n < 1) || (n > 20)) {
            return false;                    // 规则号越界
        }
        if (n < prev) {
            return false;                    // 规则号必须非降序（按序求值）
        }
        if (!seen[n]) {
            seen[n] = true;
            distinct += 1;
        }
        if (n == 13) {
            no13 += 1;
        }
        prev = n;
    }
    return (distinct == 20) && (no13 == 2) && (kRuleCount == 21);
}
static_assert(RulesMatchDesignTable(),
              "09 篇 §7.4 rev2：规则表必须恰好覆盖 20 条设计规则（规则 13 占两行）");

// ── 故障 → 事实（可判定的量；归约一律按下标升序串行折叠）───────────────────

/// 从故障里抽出的**可判定事实**（规则表的判据只读这一份）
struct Facts {
    int32_t domainCount;   ///< 主导自由度覆盖的域数（规则 11）
    int32_t sharedElemId;  ///< 主导自由度共同所属单元（<0 = 不集中；规则 12）
    double  churnRate;     ///< churn 率代理（切割次数 / 尝试次数；规则 4）
    bool    nearTolerance; ///< 迭代未达上限且残差接近容差（代理；规则 13/18）
    bool    iterLimitHit;  ///< 迭代已达上限（代理；规则 19）
};

/// 抽取事实（**按下标升序串行折叠**：无并行归约树、无哈希序 ⇒ 逐位可复现）
Facts ComputeFacts(const XfConvergeFault& f)
{
    Facts fa{};
    fa.domainCount = 0;
    fa.sharedElemId = -1;
    fa.churnRate = 0.0;
    fa.nearTolerance = false;
    fa.iterLimitHit = false;

    const int32_t n = f.dominantDofNums;
    int32_t doms[XF_CONV_MAX_DOF];
    int32_t domCount = 0;
    int32_t shared = -1;
    bool sameElem = true;

    for (int32_t i = 0; i < n; i += 1) {
        const XfDominantDof& d = f.dominantDof[i];
        bool seen = false;
        for (int32_t j = 0; j < domCount; j += 1) {
            if (doms[j] == d.domain) {
                seen = true;
                break;
            }
        }
        if (!seen && (domCount < XF_CONV_MAX_DOF)) {
            doms[domCount] = d.domain;
            domCount += 1;
        }
        if (i == 0) {
            shared = d.elemId;
        } else if (d.elemId != shared) {
            sameElem = false;
        }
    }

    fa.domainCount = domCount;
    fa.sharedElemId = ((n > 0) && sameElem) ? shared : -1;

    // churn 率代理：切割次数占尝试次数的比例（冻结结构体不携带接触翻转统计）
    // ⚠ 语义错位（切割率 ≠ 接触翻转率）已由 §15.2 P-2 登记为**双向不可判定**
    if (f.tryNums > 0) {
        fa.churnRate = f.cutbackCount / static_cast<double>(f.tryNums);
    }

    // 「只差一点点」代理（规则 13 第一支 / 规则 18）：
    // 残差**趋势**（单调下降）不可判定 ⇒ 代理取**量级**（≤ 2× 容差）+ 迭代未达上限。
    const bool finite = std::isfinite(f.residRatio) && std::isfinite(f.residTolerance);
    fa.nearTolerance = finite && (f.residTolerance > 0.0) && (f.residRatio >= 0.0) &&
                       (f.iterNums < f.maxIterNums) &&
                       (f.residRatio <= kNearToleranceFactor * f.residTolerance);
    // 「迭代达上限」代理（规则 19）：残差**振荡**不可判定 ⇒ 只保留可判定的半个条件
    fa.iterLimitHit = (f.maxIterNums > 0) && (f.iterNums >= f.maxIterNums);
    return fa;
}

/// 规则命中判定（**表的一行 → 一个判据**；顺序求值，命中即返回）
bool MatchRule(const Rule& r, const XfConvergeFault& f, const Facts& fa)
{
    switch (r.kind) {
        case RuleKind::kByCode:
            return f.code == r.code;
        case RuleKind::kByMode:
            return f.contactMode == r.mode;
        case RuleKind::kByModeAndCode:
            return (f.contactMode == r.mode) && (f.code == r.code);
        case RuleKind::kChurnRate:
            return (f.contactMode == r.mode) && (fa.churnRate > kChurnRateThreshold);
        case RuleKind::kCutbackBudget:
            return (f.code == r.code) && ((f.tryNums * 2) > kMaxCutbackDefault);
        case RuleKind::kMultiDomain:
            return (f.code == r.code) && (fa.domainCount >= kMultiDomainThreshold);
        case RuleKind::kContactFace:
            return (f.code == r.code) && (fa.sharedElemId >= 0) &&
                   (f.dominantDofNums >= kMinConcentratedDofs) && (f.contactPairNums > 0);
        case RuleKind::kDispCorrectionNear:
            // 规则 13 第一支：「只差一点点」⇒ 可放宽容差（与规则 18 同一量级口径）
            return (f.code == r.code) && fa.nearTolerance;
        case RuleKind::kDispCorrectionFar:
            // 规则 13 第二支：其余 ⇒ 减小增量（步长族；**不给** ENABLE_LINE_SEARCH）
            return f.code == r.code;
        case RuleKind::kContactState:
            // 规则 15：**规则 4 与规则 5 均不命中**（§7.4 规则 15 的括注口径：
            // `contactMode != PENETRATION` 且（`contactMode != OPEN_CLOSE` 或 churn 率 ≤ 50%））
            return (f.code == r.code) && (f.contactMode != XF_CMODE_PENETRATION) &&
                   !((f.contactMode == XF_CMODE_OPEN_CLOSE) &&
                     (fa.churnRate > kChurnRateThreshold));
        case RuleKind::kNearTolerance:
            return fa.nearTolerance;
        case RuleKind::kIterLimitNoContact:
            // 规则 19：**收紧 1** —— 接触类失败（`contactMode != NONE`）**不给**
            // 「开线搜索」（接触不收敛靠罚刚度/接触搜索，不靠线搜索）
            return fa.iterLimitHit && (f.contactMode == XF_CMODE_NONE);
        case RuleKind::kFallback:
            return true;
    }
    return false;   // 理论不可达（枚举已全覆盖）
}

/// 按序求值命中第一条规则（**确定性**：同输入 ⇒ 同一条规则）
const Rule& SelectRule(const XfConvergeFault& f)
{
    const Facts fa = ComputeFacts(f);
    for (int32_t i = 0; i < kRuleCount; i += 1) {
        if (MatchRule(kRules[i], f, fa)) {
            return kRules[i];
        }
    }
    return kRules[kRuleCount - 1];   // 兜底（末行恒为 kFallback）
}

// ── 名称表（诊断文本用枚举标识符：冻结契约的权威名字，且 ASCII 可比对）──────

const char* CodeName(XfConvergeFaultCode c)
{
    switch (c) {
        case XF_CONV_F_NONE:              return "XF_CONV_F_NONE";
        case XF_CONV_F_FORCE_RESIDUAL:    return "XF_CONV_F_FORCE_RESIDUAL";
        case XF_CONV_F_DISP_CORRECTION:   return "XF_CONV_F_DISP_CORRECTION";
        case XF_CONV_F_ENERGY:            return "XF_CONV_F_ENERGY";
        case XF_CONV_F_CONTACT_STATE:     return "XF_CONV_F_CONTACT_STATE";
        case XF_CONV_F_CONTACT_CHURN:     return "XF_CONV_F_CONTACT_CHURN";
        case XF_CONV_F_SLIP:              return "XF_CONV_F_SLIP";
        case XF_CONV_F_TANGENT_SINGULAR:  return "XF_CONV_F_TANGENT_SINGULAR";
        case XF_CONV_F_LINE_SEARCH:       return "XF_CONV_F_LINE_SEARCH";
        case XF_CONV_F_ARCLEN:            return "XF_CONV_F_ARCLEN";
        case XF_CONV_F_SNAPBACK:          return "XF_CONV_F_SNAPBACK";
        case XF_CONV_F_NEGATIVE_JACOBIAN: return "XF_CONV_F_NEGATIVE_JACOBIAN";
        case XF_CONV_F_PLASTIC_REMAP:     return "XF_CONV_F_PLASTIC_REMAP";
        case XF_CONV_F_ITER_LIMIT:        return "XF_CONV_F_ITER_LIMIT";
        case XF_CONV_F_DISPLACEMENT_CTRL: return "XF_CONV_F_DISPLACEMENT_CTRL";
        default:                          return "XF_CONV_F_UNKNOWN";
    }
}

const char* ModeName(XfContactFaultMode m)
{
    switch (m) {
        case XF_CMODE_NONE:              return "XF_CMODE_NONE";
        case XF_CMODE_OPEN_CLOSE:        return "XF_CMODE_OPEN_CLOSE";
        case XF_CMODE_SLIP:              return "XF_CMODE_SLIP";
        case XF_CMODE_TIE_OVERCONSTRAIN: return "XF_CMODE_TIE_OVERCONSTRAIN";
        case XF_CMODE_PENETRATION:       return "XF_CMODE_PENETRATION";
        case XF_CMODE_NO_TRANSFER:       return "XF_CMODE_NO_TRANSFER";
        default:                         return "XF_CMODE_UNKNOWN";
    }
}

const char* ActionName(XfConvergeAction a)
{
    switch (a) {
        case XF_ACT_NONE:               return "XF_ACT_NONE";
        case XF_ACT_REDUCE_STEP:        return "XF_ACT_REDUCE_STEP";
        case XF_ACT_REDUCE_TOLERANCE:   return "XF_ACT_REDUCE_TOLERANCE";
        case XF_ACT_ENABLE_LINE_SEARCH: return "XF_ACT_ENABLE_LINE_SEARCH";
        case XF_ACT_SWITCH_LINALG:      return "XF_ACT_SWITCH_LINALG";
        case XF_ACT_RELAX_CONTACT:      return "XF_ACT_RELAX_CONTACT";
        case XF_ACT_USE_DISP_CONTROL:   return "XF_ACT_USE_DISP_CONTROL";
        case XF_ACT_USE_ARCLEN:         return "XF_ACT_USE_ARCLEN";
        case XF_ACT_REVIEW_CONSTRAINT:  return "XF_ACT_REVIEW_CONSTRAINT";
        case XF_ACT_REVIEW_MATERIAL:    return "XF_ACT_REVIEW_MATERIAL";
        case XF_ACT_REVIEW_MESH:        return "XF_ACT_REVIEW_MESH";
        case XF_ACT_REVIEW_LOADING:     return "XF_ACT_REVIEW_LOADING";
        case XF_ACT_FIX_MODEL:          return "XF_ACT_FIX_MODEL";
        default:                        return "XF_ACT_UNKNOWN";
    }
}

// ── 契约校验（失败 ⇒ XF_BAD_PARAM，出参保持原值）────────────────────────────

/// 故障对象是否符合本契约（**结构体尺寸、枚举取值、条数上界**）
bool IsContractFault(const XfConvergeFault& f)
{
    if (f.structSize != static_cast<int32_t>(sizeof(XfConvergeFault))) {
        return false;
    }
    const int32_t code = static_cast<int32_t>(f.code);
    if ((code < static_cast<int32_t>(XF_CONV_F_NONE)) ||
        (code > static_cast<int32_t>(XF_CONV_F_DISPLACEMENT_CTRL))) {
        return false;
    }
    const int32_t mode = static_cast<int32_t>(f.contactMode);
    if ((mode < static_cast<int32_t>(XF_CMODE_NONE)) ||
        (mode > static_cast<int32_t>(XF_CMODE_NO_TRANSFER))) {
        return false;
    }
    if ((f.dominantDofNums < 0) || (f.dominantDofNums > XF_CONV_MAX_DOF)) {
        return false;
    }
    return true;
}

// ── 提示文本（模板展开：{R} 残差比 · {T} 容差 · {N} 主导自由度数）────────────

/// 展开提示模板并写入定长缓冲
void PutHint(TextBuf& tb, const char* tmpl, const XfConvergeFault& f)
{
    int32_t i = 0;
    while (tmpl[i] != '\0') {
        // ⚠ 短路求值保证 tmpl[i+2] 不会越过 NUL 被读
        if ((tmpl[i] == '{') && (tmpl[i + 1] == 'R') && (tmpl[i + 2] == '}')) {
            tb.PutSci(f.residRatio);
            i += 3;
            continue;
        }
        if ((tmpl[i] == '{') && (tmpl[i + 1] == 'T') && (tmpl[i + 2] == '}')) {
            tb.PutSci(f.residTolerance);
            i += 3;
            continue;
        }
        if ((tmpl[i] == '{') && (tmpl[i + 1] == 'N') && (tmpl[i + 2] == '}')) {
            tb.PutI64(static_cast<int64_t>(f.dominantDofNums));
            i += 3;
            continue;
        }
        tb.PutChar(tmpl[i]);
        i += 1;
    }
}

}  // namespace

extern "C" {

XfStatus XfSolver_AskFault(void* analysis, const XfConvergeFault** fault)
{
    if ((analysis == nullptr) || (fault == nullptr)) {
        return XF_BAD_PARAM;      // 参数非法 ⇒ **不写出参**
    }
    // ★ **只读转发**：分析句柄 → 该分析的**内嵌 ctx** → ctx 的故障槽
    //   ⇒ 与 `Solver/Fault.h` 的 ctx 级通道是**同一份数据**的两种取法
    //   （「一分析一 ctx」是转发成立的前提，见 `Solver/LayerCtx.h` 的告警）。
    // ⚠ 入参形态：`analysis` 是**分析句柄的地址**（与 `XfSolver_AskCtx` 同形：
    //   `XfAnalysis ana; XfSolver_AskFault(&ana, &f);`）——公共头的 `void*` 形参
    //   表达不了「整数句柄」，故以指针形态承载（**未改公共面**）。
    XfSolverCtx* ctx = nullptr;
    const XfStatus st = XfSolver_AskCtx(static_cast<XfAnalysis*>(analysis), &ctx);
    if (st != XF_OK) {
        // 分析不存在 / 已销毁 ⇒ 借用不成立 ⇒ 参数非法（**不写出参**）
        // ⚠ `XfSolver_AskCtx` 的 `XF_OOM`（惰性创建失败）在「ctx 内嵌于分析对象」
        //   的模型下**不可达**（无分配）⇒ 归入本分支，不会把 FATAL 降级成 MILD。
        return XF_BAD_PARAM;
    }
    // 槽内无故障 ⇒ `XF_NOT_IMPLEMENTED`（MILD，**不是**失败；**不写出参**）
    return XfSolver_AskFaultCtx(ctx, fault);
}

XfStatus XfSolver_NextAction(const XfConvergeFault* fault, XfConvergeAction* action, char* hint)
{
    if ((fault == nullptr) || (action == nullptr)) {
        return XF_BAD_PARAM;      // 出参保持原值（不写 action、不写 hint）
    }
    if (!IsContractFault(*fault)) {
        return XF_BAD_PARAM;      // 不符合契约的故障 ⇒ 参数非法
    }

    if (fault->code == XF_CONV_F_NONE) {
        // 「无故障」：**不给动作**（action 出参保持原值），只给一句说明
        if (hint != nullptr) {
            char local[XF_DIAG_TEXT_MAX];
            TextBuf tb{local, XF_DIAG_TEXT_MAX, 0};
            tb.PutStr("无故障：本次步进无不收敛诊断");
            CopyHint(hint, local, tb.Finish());
        }
        return XF_OK;
    }

    const Rule& rule = SelectRule(*fault);
    *action = rule.action;
    if (hint != nullptr) {
        char local[XF_DIAG_TEXT_MAX];
        TextBuf tb{local, XF_DIAG_TEXT_MAX, 0};
        PutHint(tb, rule.hint, *fault);
        CopyHint(hint, local, tb.Finish());
    }
    return XF_OK;
}

int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap)
{
    // 诊断路径纪律：**静默返回 0，不崩溃**（与 `XfDiag_FillText` 的既有口径一致）
    if ((fault == nullptr) || (buf == nullptr) || (cap < 1)) {
        return 0;
    }
    if (!IsContractFault(*fault)) {
        return 0;      // 不符合契约 ⇒ 无可渲染的内容 ⇒ 出参保持原值
    }

    TextBuf tb{buf, cap, 0};
    if (fault->code == XF_CONV_F_NONE) {
        tb.PutStr("无故障：本次步进无不收敛诊断");
        return tb.Finish();
    }

    if (fault->stepId >= 0) {
        tb.PutStr("第 ");
        tb.PutI64(fault->stepId);
        tb.PutStr(" 步");
    }
    if (fault->incId >= 0) {
        tb.PutStr("第 ");
        tb.PutI64(fault->incId);
        tb.PutStr(" 增量");
    }
    tb.PutStr("第 ");
    tb.PutI64(fault->tryNums);
    tb.PutStr(" 次尝试第 ");
    tb.PutI64(fault->iterNums);
    tb.PutChar('/');
    tb.PutI64(fault->maxIterNums);
    tb.PutStr(" 次迭代：");
    tb.PutStr(CodeName(fault->code));
    tb.PutStr(" 残差比 ");
    tb.PutSci(fault->residRatio);
    tb.PutChar('/');
    tb.PutSci(fault->residTolerance);
    if (fault->residRatio > fault->residTolerance) {
        tb.PutStr(" 超标");
    }
    if (fault->contactMode != XF_CMODE_NONE) {
        tb.PutStr("，接触模式 ");
        tb.PutStr(ModeName(fault->contactMode));
    }
    tb.PutStr("，主导自由度 ");
    tb.PutI64(fault->dominantDofNums);
    tb.PutStr(" 个");
    if (fault->dominantDofNums > 0) {
        const Facts fa = ComputeFacts(*fault);
        if (fa.sharedElemId >= 0) {
            tb.PutStr("集中于单元 ");
            tb.PutI64(fault->dominantDof[0].elemId);
        } else {
            tb.PutStr("首个 dof ");
            tb.PutI64(fault->dominantDof[0].dofId);
            tb.PutStr("（域 ");
            tb.PutI64(fault->dominantDof[0].domain);
            tb.PutStr(" 分量 ");
            tb.PutI64(fault->dominantDof[0].comp);
            if (fault->dominantDof[0].elemId >= 0) {
                tb.PutStr(" 单元 ");
                tb.PutI64(fault->dominantDof[0].elemId);
            }
            tb.PutChar(')');
        }
    }
    tb.PutStr("，建议 ");
    tb.PutStr(ActionName(SelectRule(*fault).action));
    return tb.Finish();
}

}  // extern "C"
