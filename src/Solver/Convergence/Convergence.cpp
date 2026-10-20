/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/Convergence/Convergence.cpp
 *  模块:   solver（L8 求解） / convergence（收敛诊断规则引擎真实实现）
 *  职责:   实现 Convergence.h 的两个纯函数入口：由故障推出建议动作（确定性规则表）
 *          与把故障渲染成人类可读文本（稳定报告行）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件只承担两个纯函数**。第三个入口 `XfSolver_AskFault`（按 Analysis
 *      句柄取故障）**仍由 `Stub.cpp` 的生成桩承担**：它的前置条件是「层内上下文
 *      的公共来源」这一**尚未裁定**的设计问题（`docs/DEFECTS/D-10-dense-rulings.md`
 *      登记 A）⇒ 在裁定落地前不得由本文件实现，否则会把未裁定的设计偷偷写成事实。
 *
 *      **规则表是表驱动而非 if-else 链**（`Convergence.h` 文件头）：规则表可被测试
 *      穷举，if-else 链不能。故 09 篇 §7.4 的 15 条首版规则在本文件里是一张
 *      **常量表**，**按序求值、命中即返回**（与设计资料同序）。
 *
 *      **冻结结构体缺字段 ⇒ 用可判定的代理并留痕，不改结构体**：09 篇 §7.4 的
 *      规则 1（主导自由度零值）、4（churn 率）、7（maxCutback）、13/14（残差
 *      历史）引用了 `XfConvergeFault` **并不携带**的量。本文件不偷偷扩结构体
 *      （它是被冻结的公共面），而是**逐条给出代理定义**，并在
 *      `docs/DEFECTS/evidence/convergence_pure_impl.md` §4 逐条登记为契约缺口。
 *
 *      **文本不用 snprintf**（`01 篇 §11.3`「内核核心禁 C 风格变参」+既有先例
 *      `src/Core/Service/Handle.cpp`）：十进制与科学计数一律**手写转换**，理由有二
 *      —— ① 变参格式化是 CVE 级风险面；② locale 会让同一个故障在不同进程里打出
 *      不同文本，破坏日志可比性（**确定性**在日志层的延伸）。
 *
 *      **零分配**：本文件不申请任何内存（无 new/delete/malloc），全部工作面是
 *      调用方给出的定长缓冲与栈上定长数组 ⇒ 诊断路径零分配、零失败模式。
 *------------------------------------------------------------------------------
 *  依赖:   solver/convergence（include/XF/Solver/Convergence.h）
 *  导出:   XfSolver_NextAction、XfSolver_FaultText
 *  不变量: 同输入 ⇒ 输出逐字节相同（无时间戳、无 locale、无随机、无哈希序）；
 *          失败时出参保持原值；故障对象全程只读（不写一个字节）
 *  线程:   immutable（纯查表 + 只读输入，无共享可变状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 52 判据 4：fault 通道的两个纯函数入口）
 *============================================================================*/
#include "XF/Solver/Convergence.h"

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

// ── 规则表（09 篇 §7.4 · 15 条 · 按序求值命中即返回）───────────────────────

/// 规则的**判据形态**（表驱动：条件列不是 if-else 链）
enum class RuleKind : int32_t {
    kByCode,        ///< 仅按失败准则类别命中
    kByMode,        ///< 仅按接触失败模式命中
    kByModeAndCode, ///< 接触模式 + 失败准则类别同时命中
    kChurnRate,     ///< 接触模式 + churn 率超阈（代理，见证据报告 §4.2）
    kCutbackBudget, ///< 类别 + 尝试次数超切割预算一半（代理，见 §4.3）
    kMultiDomain,   ///< 类别 + 主导自由度跨 ≥kMultiDomainThreshold 个域
    kContactFace,   ///< 类别 + 主导自由度集中于单一接触面（代理，见 §4.4）
    kNearTolerance, ///< 迭代未达上限 + 残差接近容差（代理，见 §4.5）
    kIterLimit,     ///< 迭代达上限
    kFallback       ///< 其余（默认规则）
};

/// 一条规则（**表内顺序即求值顺序**）
struct Rule {
    RuleKind            kind;    ///< 判据形态
    XfConvergeFaultCode code;    ///< 类别选择子
    XfContactFaultMode  mode;    ///< 接触模式选择子
    XfConvergeAction    action;  ///< 命中后的建议动作
    const char*         hint;    ///< 提示文本模板（{R}=残差比 {T}=容差 {N}=主导自由度数）
};

/// churn 率阈值（09 篇 §7.4 规则 4：>50%）
constexpr double kChurnRateThreshold = 0.5;
/// 最大切割次数**默认值**（09 篇 §6 默认表：maxCutback = 5）——冻结结构体不携带
/// 该选项，故规则 7 用它作代理（见证据报告 §4.3）。
constexpr int32_t kMaxCutbackDefault = 5;
/// 跨域阈值（09 篇 §7.4 规则 11：主导自由度跨 ≥3 个域）
constexpr int32_t kMultiDomainThreshold = 3;
/// 「只差一点点」倍数（09 篇 §7.4 规则 13 的可判定代理，见证据报告 §4.5）
constexpr double kNearToleranceFactor = 2.0;
/// 「集中于一个接触面」所需的**最少主导自由度数**（1 条不构成“集中”，见 §4.4）
constexpr int32_t kMinConcentratedDofs = 2;

/// 首版规则表（**顺序 = 09 篇 §7.4 的规则号顺序**；末行必为兜底规则）
const Rule kRules[] = {
    {RuleKind::kByCode, XF_CONV_F_TANGENT_SINGULAR, XF_CMODE_NONE, XF_ACT_REVIEW_CONSTRAINT,
     "切线近奇异：检查约束/MPC/接触对定义（减小增量无效）"},
    {RuleKind::kByCode, XF_CONV_F_NEGATIVE_JACOBIAN, XF_CMODE_NONE, XF_ACT_REVIEW_MESH,
     "单元雅可比非正：检查网格畸变，必要时重划网格"},
    {RuleKind::kByCode, XF_CONV_F_PLASTIC_REMAP, XF_CMODE_NONE, XF_ACT_REVIEW_MATERIAL,
     "本构返回映射失败：检查材料曲线单调性与软化段"},
    {RuleKind::kChurnRate, XF_CONV_F_NONE, XF_CMODE_OPEN_CLOSE, XF_ACT_RELAX_CONTACT,
     "接触开闭翻转：提高罚刚度或减小增量"},
    {RuleKind::kByMode, XF_CONV_F_NONE, XF_CMODE_PENETRATION, XF_ACT_RELAX_CONTACT,
     "接触穿透超限：提高罚刚度"},
    {RuleKind::kByModeAndCode, XF_CONV_F_SLIP, XF_CMODE_SLIP, XF_ACT_RELAX_CONTACT,
     "摩擦滑移不收敛：启用摩擦稳化或降低摩擦系数梯度"},
    {RuleKind::kCutbackBudget, XF_CONV_F_CONTACT_CHURN, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "接触反复开合：减小该步的初始增量"},
    {RuleKind::kByCode, XF_CONV_F_LINE_SEARCH, XF_CMODE_NONE, XF_ACT_ENABLE_LINE_SEARCH,
     "线搜索失败：开启线搜索以改善牛顿步下降性"},
    {RuleKind::kByCode, XF_CONV_F_DISPLACEMENT_CTRL, XF_CMODE_NONE, XF_ACT_USE_ARCLEN,
     "控制自由度切线刚度非正：改用弧长法"},
    {RuleKind::kByCode, XF_CONV_F_SNAPBACK, XF_CMODE_NONE, XF_ACT_USE_ARCLEN,
     "检测到 snap-back：改用弧长法"},
    {RuleKind::kMultiDomain, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, XF_ACT_REVIEW_LOADING,
     "主导自由度跨多个域：检查载荷施加方式（集中力尖峰）"},
    {RuleKind::kContactFace, XF_CONV_F_FORCE_RESIDUAL, XF_CMODE_NONE, XF_ACT_RELAX_CONTACT,
     "主导自由度集中于单一接触面：调整罚刚度或接触搜索"},
    {RuleKind::kNearTolerance, XF_CONV_F_NONE, XF_CMODE_NONE, XF_ACT_REDUCE_TOLERANCE,
     "残差仅略高于容差：可放宽容差（当前 {R}，目标 {T}）"},
    {RuleKind::kIterLimit, XF_CONV_F_NONE, XF_CMODE_NONE, XF_ACT_ENABLE_LINE_SEARCH,
     "迭代达上限仍未收敛：开启线搜索或减小增量"},
    {RuleKind::kFallback, XF_CONV_F_NONE, XF_CMODE_NONE, XF_ACT_REDUCE_STEP,
     "减小该步的初始增量后重试"}
};

constexpr int32_t kRuleCount = static_cast<int32_t>(sizeof(kRules) / sizeof(kRules[0]));

// ── 故障 → 事实（可判定的量；归约一律按下标升序串行折叠）───────────────────

/// 从故障里抽出的**可判定事实**（规则表的判据只读这一份）
struct Facts {
    int32_t domainCount;   ///< 主导自由度覆盖的域数
    int32_t sharedElemId;  ///< 主导自由度共同所属单元（<0 = 不集中）
    double  churnRate;     ///< churn 率代理（切割次数 / 尝试次数）
    bool    nearTolerance; ///< 迭代未达上限且残差接近容差
    bool    iterLimitHit;  ///< 迭代已达上限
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
    if (f.tryNums > 0) {
        fa.churnRate = f.cutbackCount / static_cast<double>(f.tryNums);
    }

    const bool finite = std::isfinite(f.residRatio) && std::isfinite(f.residTolerance);
    fa.nearTolerance = finite && (f.residTolerance > 0.0) && (f.residRatio >= 0.0) &&
                       (f.iterNums < f.maxIterNums) &&
                       (f.residRatio <= kNearToleranceFactor * f.residTolerance);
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
        case RuleKind::kNearTolerance:
            return fa.nearTolerance;
        case RuleKind::kIterLimit:
            return fa.iterLimitHit;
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
