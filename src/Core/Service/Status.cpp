/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Status.cpp
 *  模块:   core（L0 底座） / status（状态码实现）
 *  职责:   状态码分段路由、严重级判定与稳定文本
 *          （`txt/XF/00_总纲与架构设计.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **严重级必须逐码显式登记，不靠段推断**：用"段 → 默认严重级"的分段规则
 *      会把新码自动判成某一级，而 XF 的教训恰恰是"一个码被错判严重级，调用方
 *      就会做出相反的动作"。最典型的是 XF_NOT_IMPLEMENTED 判 MILD（可忽略的
 *      降级）——若把"磁盘满"也塞进这个码，调用方就会**主动忽略一次已经丢了
 *      数据的操作**。故新码一律显式登记，登记时必须回答：
 *      "调用方对这个失败能采取的不同动作是什么？"
 *
 *      **未登记码按 SERIOUS 处理**（而不是 NONE，也不是 FATAL）：SERIOUS 的
 *      定义是"操作失败但内核状态完好、调用方可重试"，这正是一个未知码最可能
 *      的情形。判 NONE 会让未知错误被静默吞掉，判 FATAL 则会因一个笔误的码
 *      而丢弃整个分析——两者都比 SERIOUS 更糟。
 *------------------------------------------------------------------------------
 *  依赖:   core/status
 *  导出:   XfStatus_Segment、XfStatus_Number、XfStatus_Severity、XfStatus_Text
 *  不变量: XF_OK 的 Text() 为空串（不是 NULL）；任何码的 Text() 恒非 NULL
 *  线程:   immutable（纯查表，无状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1 对应实现）
 *============================================================================*/
#include "XF/Core/Status.h"

namespace {

/// 段名表（索引 = 段号低 16 位；未登记段返回 nullptr）
const char* const kSegName[] = {
    "core",     /* XF_SEG_CORE     */ "math",      /* XF_SEG_MATH     */
    "linalg",   /* XF_SEG_LINALG   */ "mesh",      /* XF_SEG_MESH     */
    "field",    /* XF_SEG_FIELD    */ "elem",      /* XF_SEG_ELEM     */
    "material", /* XF_SEG_MATERIAL */ "form",      /* XF_SEG_FORM     */
    "solver",   /* XF_SEG_SOLVER   */ "post",      /* XF_SEG_POST     */
    "comp",     /* XF_SEG_COMP     */ "runtime",   /* XF_SEG_RUNTIME  */
    "io"        /* XF_SEG_IO       */ "ext"        /* XF_SEG_EXT      */
};

constexpr int32_t kSegCount =
    static_cast<int32_t>(sizeof(kSegName) / sizeof(kSegName[0]));

/// 状态码 → 稳定文本。**每个已发布码都必须在此登记**（漏登记不崩溃，
/// 但会退回哨兵文本，使日志失去可读性——故由 tools/lint.py 的 L013 规则
/// 扫描「公共头定义但此处未登记」的码并判红）。
const char* const kTextBadParam   = "非法参数（含空指针/越界/非法枚举）";
const char* const kTextOom        = "内存不足或超出 Arena 配额";
const char* const kTextStale      = "句柄悬空（世代号不匹配）";
const char* const kTextWrongDom   = "跨域引用（句柄所属 Analysis 与当前不一致）";
const char* const kTextNotImpl    = "未实现（可忽略的降级）";
const char* const kTextOverflow   = "容量或数值溢出（含非有限值出现）";
const char* const kTextInvalid    = "数据不变量被破坏（内部一致性检查失败）";
const char* const kTextNoStream   = "宿主未注册流回调：内核无从写出";
const char* const kTextSingular   = "奇异：矩阵不可逆/退化切线/零向量归一化";
const char* const kTextNoConv     = "迭代不收敛（牛顿/投影/自适应细分）";
const char* const kTextDomain     = "求值超出参数域";
const char* const kTextLinSing    = "直解遇零/近零主元，LU 分解失败";
const char* const kTextLinNoConv  = "Krylov/AMG 迭代未达容差";
const char* const kTextIllCond    = "病态：条件数超阈值，解已不可信";
const char* const kTextNotFound   = "实体不存在";
const char* const kTextDuplicate  = "重复实体（编号冲突/节点重合）";
const char* const kTextDegenerate = "退化单元（零体积/零面积/负雅可比）";
const char* const kTextNonManifold = "非流形：边被超过两个单元共享";
const char* const kTextTypeMism   = "单元类型与所求数据族不匹配";
const char* const kTextJac        = "雅可比退化或行列式非正";
const char* const kTextNoSupport  = "该单元族尚未实现此能力";
const char* const kTextMatlState  = "本构状态量非法";
const char* const kTextYield      = "塑性返回映射失败";
const char* const kTextOpenFail   = "打开失败：路径非法/权限不足/目录不存在";
const char* const kTextWriteFail  = "写出或刷盘失败：磁盘满/短写";
const char* const kTextMalformed  = "数据畸形：语法错误/截断（已拒绝）";
const char* const kTextBomb       = "超出限额：实例数/递归深度/展开体积超上限";
const char* const kTextIoUnsup    = "格式/特性在当前版本不支持";
const char* const kTextUnknown    = "XF_UNKNOWN（未登记状态码）";

}  // namespace

extern "C" {

int32_t XfStatus_Segment(XfStatus st)
{
    return static_cast<int32_t>(static_cast<uint32_t>(st) >> 16);
}

int32_t XfStatus_Number(XfStatus st)
{
    return static_cast<int32_t>(static_cast<uint32_t>(st) & 0xFFFFu);
}

XfSeverity XfStatus_Severity(XfStatus st)
{
    if (st == XF_OK) {
        return XF_SEV_NONE;
    }

    // ── 逐码登记（见文件头：严禁按段推断） ────────────────────────────────
    switch (st) {
        // MILD：调用方**可以**忽略，忽略后结果仍可用。
        case XF_NOT_IMPLEMENTED:
        case XF_ELEM_NOT_SUPPORTED:
        case XF_IO_UNSUPPORTED:
            return XF_SEV_MILD;

        // FATAL：内核状态不可信，必须丢弃 Analysis 重建。
        case XF_OOM:
        case XF_INVALID_DATA:
        case XF_MESH_DUPLICATE:
        case XF_MESH_NON_MANIFOLD:
        case XF_LINALG_ILL_COND:
            return XF_SEV_FATAL;

        // 其余已登记码一律 SERIOUS（操作失败、内核状态完好、可重试）。
        default:
            break;
    }
    return XF_SEV_SERIOUS;
}

const char* XfStatus_Text(XfStatus st)
{
    switch (st) {
        case XF_OK:                 return "";
        case XF_BAD_PARAM:          return kTextBadParam;
        case XF_OOM:                return kTextOom;
        case XF_STALE_HANDLE:       return kTextStale;
        case XF_WRONG_DOMAIN:       return kTextWrongDom;
        case XF_NOT_IMPLEMENTED:    return kTextNotImpl;
        case XF_OVERFLOW:           return kTextOverflow;
        case XF_INVALID_DATA:       return kTextInvalid;
        case XF_IO_NO_STREAM:       return kTextNoStream;
        case XF_MATH_SINGULAR:      return kTextSingular;
        case XF_MATH_NO_CONVERGE:   return kTextNoConv;
        case XF_MATH_DOMAIN:        return kTextDomain;
        case XF_LINALG_SINGULAR:    return kTextLinSing;
        case XF_LINALG_NO_CONVERGE: return kTextLinNoConv;
        case XF_LINALG_ILL_COND:    return kTextIllCond;
        case XF_MESH_NOT_FOUND:     return kTextNotFound;
        case XF_MESH_DUPLICATE:     return kTextDuplicate;
        case XF_MESH_DEGENERATE:    return kTextDegenerate;
        case XF_MESH_NON_MANIFOLD:  return kTextNonManifold;
        case XF_ELEM_TYPE_MISMATCH: return kTextTypeMism;
        case XF_ELEM_JACOBIAN:      return kTextJac;
        case XF_ELEM_NOT_SUPPORTED: return kTextNoSupport;
        case XF_MATL_STATE_INVALID: return kTextMatlState;
        case XF_MATL_YIELD:         return kTextYield;
        case XF_IO_OPEN_FAILED:     return kTextOpenFail;
        case XF_IO_WRITE_FAILED:    return kTextWriteFail;
        case XF_IO_MALFORMED:       return kTextMalformed;
        case XF_IO_BOMB:            return kTextBomb;
        case XF_IO_UNSUPPORTED:     return kTextIoUnsup;
        default:                    return kTextUnknown;
    }
}

/// 段名文本（诊断用；未登记段返回哨兵串，恒非 NULL）
const char* XfStatus_SegmentText(int32_t segment)
{
    if (segment >= 0 && segment < kSegCount) {
        return kSegName[segment];
    }
    return "unknown";
}

}  // extern "C"
