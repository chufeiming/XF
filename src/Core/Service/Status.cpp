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
 *      2026-10-20  rev2  补齐 **31 个「已定义但无文本」**的状态码（L2 4–11 /
 *                        L3 5–10 / L4 1–6 / L5 4 / L7 1–5 / L8 1–5）——此前它们
 *                        运行期一律打印「XF_UNKNOWN（未登记状态码）」；并订正本
 *                        文件中「lint L013 会扫描未登记码」的错误说法（真门禁是
 *                        `tests/Unit/TestCore.cpp` 的 `CaseStatusText`）
 *      2026-10-20  rev3  补 SOLVER 段 2 码的**运行期文本**（`XF_SOLVER_NO_STEP`
 *                        = 6 / `XF_SOLVER_COSI_MODEL_FAIL` = 7）：裁定 107 已把两码
 *                        登记进 `Core/Status.h`，但此前**只登记了码、没登记文本**
 *                        ⇒ 运行期一律退回哨兵「XF_UNKNOWN（未登记状态码）」⇒ 现把
 *                        文本**逐字**取自该头 SOLVER 段注释语义补进映射表（既有
 *                        31 条文本**一字未改**；纯常量与注释 ⇒ ABI 快照不变）。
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

/// L5 段序号 4 的码（`XF_ELEM_GEOM_MISMATCH`）由公共头 `XF/Elem/Eval.h` 分配，
/// **不在 `Core/Status.h` 里**（该头已冻结；且本层 L0 **不得** include L5 头
/// ——depscan D001 会判「依赖向上」）⇒ 此处按「段常量 + 段内序号」表达，语义
/// 与该宏一致。若该码日后归档进 `Core/Status.h`，本常量须改回宏引用（否则
/// 重定义 ⇒ 编译报错，这正是有意的强制同步点）。
constexpr XfStatus kElemGeomMismatch = XF_MAKE_STATUS(XF_SEG_ELEM, 4);

/// 状态码 → 稳定文本。**每个已发布码都必须在此登记**（漏登记不崩溃，
/// 但会退回哨兵文本，使日志失去可读性）。
/// ⚠ **门禁不在本文件**：登记完整性由 `tests/Unit/TestCore.cpp` 的
///   `CaseStatusText` 逐码核对（遍历公共头定义的**每一个**码，断言其文本
///   非空且非哨兵串）⇒ 新增码而漏登记 ⇒ 该单测判红。
/// ⚠ 此前此处写的是「由 tools/lint.py 的 L013 规则扫描并判红」——**该说法
///   不成立**：L013 实为「文件作用域静态可变状态」规则，与码登记无关。
///   缺了真门禁正是「已定义却打印 XF_UNKNOWN」得以留存的原因，故在此点明。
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
// L2 段补码 4–11（B13 批次；语义取自 `Linalg/{Oper,Ordering,Precond,Backend,Eigen}.h`）
const char* const kTextLinShape   = "形状不符：向量长度/块数/行区间与矩阵阶数不一致";
const char* const kTextLinOrder   = "排序被拒：阶数过小/模式退化（此处不该排序，可改用自然序）";
const char* const kTextLinFill    = "预估填充 nnz(L) 超上限：改用迭代法（放宽 fillLimit 硬解易致 OOM）";
const char* const kTextLinPrecond = "预条件器不适用：算法前提不满足（如 SA-AMG 用于非对称矩阵），换预条件器";
const char* const kTextLinNoBack  = "无可用求解后端：登记后端或放宽能力约束";
const char* const kTextLinBkCap   = "后端能力不匹配（对称性/规模区间/ABI）：换后端或改问题";
const char* const kTextEigReal    = "实 Schur 无法实化：未给出完整复共轭对（放宽收敛判据或改用复数谱）";
const char* const kTextEigBasis   = "模态基不正交：完全重正交后基向量仍近似相关（调大块宽或换算法）";
const char* const kTextNotFound   = "实体不存在";
const char* const kTextDuplicate  = "重复实体（编号冲突/节点重合）";
const char* const kTextDegenerate = "退化单元（零体积/零面积/负雅可比）";
const char* const kTextNonManifold = "非流形：边被超过两个单元共享";
// L3 段补码 5–10（B12 批次；语义取自 `Mesh/{Topology,Sew,Symmetry}.h`）
const char* const kTextUnPart      = "网格未做域划分：改用单域求解或先执行域划分";
const char* const kTextDofMismatch  = "DOF 布局与 dofMap 不同步：重排后须重建映射";
const char* const kTextNotSewn      = "未缝合即查询派生索引：先执行网格缝合";
const char* const kTextNotConform   = "网格非协调（存在悬挂节点）：加约束处理过渡区或对齐细化";
const char* const kTextBadOrient    = "定向传播遇奇环：法向无法全局一致，壳单元应力符号会反转";
const char* const kTextSymmBroken   = "对称性五项校验不通过：按破坏清单修载荷/约束/材料/接触";
// L4 段 1–6（ADR-0018；语义取自 `Field/DofReorder.h`）
const char* const kTextPermNotBij  = "置换非双射（重复号/漏号）：重建置换表";
const char* const kTextPermVerify  = "逆置换回读不一致：内核一致性故障，不可继续计算";
const char* const kTextSubsetBad   = "子集定义非法（越界/非单调/重名）：修子集或权重行结构";
const char* const kTextRankMism    = "自由度计数与掩码推得的预期不符：掩码与自由度不同源";
const char* const kTextDofmapStale = "场规格与子集/置换不同源：场与矩阵已错位，须重建映射";
const char* const kTextWeightRow   = "插值权重行和偏离 1 超容差：常值场不再守恒，须重算权重";
const char* const kTextTypeMism   = "单元类型与所求数据族不匹配";
const char* const kTextJac        = "雅可比退化或行列式非正";
const char* const kTextNoSupport  = "该单元族尚未实现此能力";
// ⚠ L5 段序号 4 的码：见 `kElemGeomMismatch`（该码由 `XF/Elem/Eval.h` 分配，
//   不在 `Core/Status.h` 里，故此处用「段常量 + 段内序号」表达）。
const char* const kTextGeomMism   = "几何上下文与单元族静态契约不符（节点数/层数/积分点数对不上）";
const char* const kTextMatlState  = "本构状态量非法";
const char* const kTextYield      = "塑性返回映射失败";
// L7 段 1–5（ADR-0018；约束与接触；语义取自 `Core/Status.h` 登记）
const char* const kTextConsRankDef = "约束矩阵秩亏（约束冗余或互斥）：删冗余约束或改约束集";
const char* const kTextConsClash   = "约束相互矛盾（如同节点既 SPC 又 Dirichlet 异值）：改约束定义";
const char* const kTextPenetrate   = "穿透超限（超过容许比例）：调罚刚度/间隙容差或修正几何";
const char* const kTextChatter     = "接触状态抖动（开闭/滑移粘着振荡）：调接触刚度或加阻尼";
const char* const kTextFrictionOsc = "摩擦状态振荡（滑移符号反复变号）：调摩擦正则化";
// L8 段 1–5（求解；**非收敛类属数值结果，不是内核失败**——见 `Core/Status.h` 文件头）
const char* const kTextSolNoConv   = "迭代达上限仍未满足准则（数值结果，非内核失败）：放松判据/改初值/减小步长";
const char* const kTextCutbackMax  = "步长二分达上限（无法再缩小）：改初值、放宽容差或改加载路径";
const char* const kTextSnapback    = "弧长法检测到 snap-back：需换弧长参数化（如改用位移控制）";
const char* const kTextEnergyDiv   = "能量平衡发散（数值结果不可信）：减小步长或查模型与边界条件";
const char* const kTextCoupleOsc   = "耦合不收敛（位移-力相对变化或相位差超限）：放松耦合判据或减小步长";
// L8 段 6–7（裁定 107 登记的**非数值失败**类：模型/输入非法与外部模型侧失败，
//   **不受**「数值失败不入状态码」的制度性约束）
// ⚠ 这两码此前**只登记了码、没登记文本** ⇒ 运行期一律退回哨兵「XF_UNKNOWN」；
//   现把文本**逐字**取自 `Core/Status.h` 的 SOLVER 段注释语义（**不自造措辞**，
//   也不改动上列 5 条既有文本）。
const char* const kTextNoStep     = "步序非法（步序号不连续 / 引用未定义步；非数值失败·模型/输入非法）";
const char* const kTextCosiFail    = "外部模型本次交换失败（第三方 FMU 失败，XF 只转述；非数值失败·外部模型侧失败）";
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
        // L2 段补码 4–11（B13 批次）
        case XF_LINALG_SHAPE:          return kTextLinShape;
        case XF_LINALG_ORDER_REJECT:   return kTextLinOrder;
        case XF_LINALG_FILL_EXCEED:    return kTextLinFill;
        case XF_LINALG_PRECOND_APPLIC: return kTextLinPrecond;
        case XF_LINALG_NO_BACKEND:     return kTextLinNoBack;
        case XF_LINALG_BACKEND_CAP:    return kTextLinBkCap;
        case XF_LINALG_EIGEN_REALITY:  return kTextEigReal;
        case XF_LINALG_EIGEN_BASIS:    return kTextEigBasis;
        case XF_MESH_NOT_FOUND:     return kTextNotFound;
        case XF_MESH_DUPLICATE:     return kTextDuplicate;
        case XF_MESH_DEGENERATE:    return kTextDegenerate;
        case XF_MESH_NON_MANIFOLD:  return kTextNonManifold;
        // L3 段补码 5–10（B12 批次）
        case XF_MESH_NOT_PARTITIONED: return kTextUnPart;
        case XF_MESH_DOF_MISMATCH:    return kTextDofMismatch;
        case XF_MESH_NOT_SEWN:        return kTextNotSewn;
        case XF_MESH_NOT_CONFORMING:  return kTextNotConform;
        case XF_MESH_BAD_ORIENTATION: return kTextBadOrient;
        case XF_MESH_SYMMETRY_BROKEN: return kTextSymmBroken;
        // L4 段 1–6（ADR-0018）
        case XF_FIELD_PERM_NOT_BIJECTIVE: return kTextPermNotBij;
        case XF_FIELD_PERM_VERIFY_FAILED:  return kTextPermVerify;
        case XF_FIELD_SUBSET_INVALID:     return kTextSubsetBad;
        case XF_FIELD_RANK_MISMATCH:      return kTextRankMism;
        case XF_FIELD_DOFMAP_STALE:       return kTextDofmapStale;
        case XF_FIELD_WEIGHT_ROW:         return kTextWeightRow;
        case XF_ELEM_TYPE_MISMATCH: return kTextTypeMism;
        case XF_ELEM_JACOBIAN:      return kTextJac;
        case XF_ELEM_NOT_SUPPORTED: return kTextNoSupport;
        // L5 段序号 4（码由 `XF/Elem/Eval.h` 分配，见 kElemGeomMismatch）
        case kElemGeomMismatch:    return kTextGeomMism;
        case XF_MATL_STATE_INVALID: return kTextMatlState;
        case XF_MATL_YIELD:         return kTextYield;
        // L7 段 1–5（约束与接触）
        case XF_CONSTRAINT_RANK_DEFICIENT: return kTextConsRankDef;
        case XF_CONSTRAINT_CONFLICT:       return kTextConsClash;
        case XF_CONTACT_PENETRATION:       return kTextPenetrate;
        case XF_CONTACT_CHATTER:           return kTextChatter;
        case XF_CONTACT_FRICTION_STATE:    return kTextFrictionOsc;
        // L8 段 1–5（求解）
        case XF_SOLVER_NO_CONVERGE:      return kTextSolNoConv;
        case XF_SOLVER_STEP_CUTBACK_MAX: return kTextCutbackMax;
        case XF_SOLVER_SNAPBACK:         return kTextSnapback;
        case XF_SOLVER_ENERGY_DIVERGE:   return kTextEnergyDiv;
        case XF_SOLVER_COUPLE_NOT_CONV:  return kTextCoupleOsc;
        // L8 段 6–7（裁定 107 登记的非数值失败类；文本逐字取自 Core/Status.h）
        case XF_SOLVER_NO_STEP:         return kTextNoStep;
        case XF_SOLVER_COSI_MODEL_FAIL:  return kTextCosiFail;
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
