/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Linalg/Precond/Precond.cpp
 *  模块:   linalg（L2 线代） / precond（预条件器 · 真实实现）
 *  职责:   实现 Precond.h 的 8 个入口：NONE / JACOBI / ILU0 / ILUK / ILUT / IC
 *          的构造与施加、USER vtable 通道、内存估算模型与 AMG 配置回显
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **落地族**：NONE、JACOBI、ILU0、ILUK、ILUT、IC。**未落地族**：ILUB、
 *      SA_AMG、HM_AMG 恒返回 XF_NOT_IMPLEMENTED（MILD），**绝不静默退回
 *      ILU(0)**——静默退回会让调用方误判预条件效果（`00 篇 §8` 禁止的假成功）。
 *
 *      **矩阵取数走 L2 内部接缝**：ILU 族必须有 A 的行结构才能消元，而
 *      Sparse.h 公共面**没有**模式取数入口；L2 内部惯例（同层兄弟模块共享
 *      Sparse 的 CSR 内核，见 tests/Unit/Linalg/TestSparse.cpp）是
 *      XfCsr_PatternView / XfCsr_ValueView。本文件只依赖这两个**内部缝**。
 *
 *      **场取数走 L0 已落地的可写视图**（ADR-0025/0026）：Apply 的 out 是
 *      @param[out]，故取 Core/Field.h 的 XfField_ViewMut（**可写**零拷贝视
 *      图），而不是只读的 XfField_View；未绑定数据段的场按 XF_BAD_PARAM 拒
 *      （保持在头文件冻结的失败矩阵内）。
 *
 *      **对称矩阵按存储的那一半参与计算**：Sparse 存储契约是 XF_MAT_SYMMETRIC
 *      只存下三角（`Sparse.h`），L2 各层一律"按存储的一半参与计算、不镜像
 *      上三角"（`Oper.h` 的 SpMV 同款约定）。ILU 族与本文件一致地分解存储的
 *      那一半；IC 例外：它按**对称**矩阵做不完全 Cholesky（下三角即其下半部）。
 *
 *      **族内语义**：L 的模式恒为 A 的严格下三角模式；U 的模式 = A 的上三角
 *      模式 + 每行至多 fillLimit 个**填充元**（只落在 U 侧；|值| 降序取、
 *      并列取列号小者）⇒ ILU0 无填充可丢，其分解在闭包模式上精确。
 *
 *      **确定性**：消元与回代按行号升序、行内列号升序串行执行，无并行归约树、无哈希序遍历、无 RNG。
 *      **失败语义**：除 XF_OVERFLOW 外一切失败不写出参；零主元/缺对角报 XF_LINALG_PRECOND_APPLIC
 *      （该码在 Create 的冻结失败矩阵内）；**不得**让除零产生 inf/NaN 混进迭代器。**存储**全走 XfArena
 *      （随分析步整体释放），无裸 new/delete。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond、linalg/sparse、core/mem、core/status、core/handle、core/field
 *  导出:   XfPrecond_Create、XfPrecond_Apply、XfPrecond_Refactor、XfPrecond_AskMem、
 *          XfPrecond_AskAmgConfig、XfPrecond_EstimateMemory、XfPrecond_RegisterVtable、
 *          XfPrecond_AskVtable
 *  不变量: 构造结果与线程数无关；Apply 只依赖 r 与内部状态；失败不写出参；ILUB/
 *          SA_AMG/HM_AMG 恒返回 XF_NOT_IMPLEMENTED 且不退回其它族；AskMem 与
 *          EstimateMemory 的 totalBytes 恒等于三项之和
 *  线程:   预条件器 ctx-confined（Apply 有内部工作向量，不可并发施加）；vtable
 *          注册 thread-safe（进程级一次）
 *------------------------------------------------------------------------------
 *  生成:   本文件为手写真实实现（非 gen_stub.py 生成）：生成器拒绝覆盖手写文件；
 *          Precond/Stub.cpp 由接线方删除
 *  变更:
 *      2026-10-19  rev1  初版（ILU 族 / IC / JACOBI / NONE / USER 通道 + 内存
 *                        估算模型 + AMG 配置回显）
 *============================================================================*/
#include "XF/Linalg/Precond.h"

#include "XF/Core/Diag.h"
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"

#include "LinalgInternal.h"   // L2 层内接缝的唯一事实源（私有头，不进公共面）

#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>

/* ---------------------------------------------------------------------------
 *  内部接缝声明（**不是公共 API**，不出现在 include/ 下）
 *  · XfCsr_PatternView：Sparse 层的 L2 内部入口（模式 / 阶数 / 对称性 / 值类型）
 *  · XfCsr_ValueView：Sparse 层的 L2 内部入口（数值段，只读视图）
 *
 *  ⚠ 声明已收敛到**层内私有头** `src/Linalg/LinalgInternal.h`（G9-SEAM 裁定：
 *    同一签名曾有 N 份拷贝，漂移时只有链接期才发现 ⇒ 静默 UB）。本文件以裸
 *    文件名 include 它（XK 范式），由 `xf_linalg` 目标把 `src/Linalg` 加进
 *    包含路径。**不得**在本文件里再写一份本地声明。
 * ------------------------------------------------------------------------- */

namespace {

/* ── 常量 ──────────────────────────────────────────────────────────────── */

/// 双精度机器 epsilon（1.11e-16）。用字面量而非 <cfloat>：XF 的头包含白名单
///   （lint L001）不含 <cfloat>，而字面量在本层无歧义。
constexpr double kEps = 2.220446049250313e-16;

/// ILUT 的每行填充元上限缺省值（opts.iluFill == 0 时取此值）。
constexpr int32_t kDefaultIlutFill = 10;

/// vtable 契约版本（与 structSize 构成双版本门）。
constexpr int32_t kVtableVersion = 1;

/// 列索引用 int32（与 Sparse 的 colIdx 同型）⇒ 阶数须能装进 int32。
constexpr int64_t kMaxOrder = 2147483647;

/// 标记代次的回绕上限（回绕即清零标记数组）。
constexpr int32_t kGenMax = 2147483647;

/* ── 预条件器内部布局（**私有**：公共头只有前向声明，调用方无从窥探）──────
 *
 *  **可变态一律放在非 const 指针后面**：契约给的是 `const XfPrecond*`，而
 *  Refactor 必须更新因子。若把因子直接放在结构体里，就得 const_cast（-Wcast-qual
 *  判红，且"句柄不可变"被打破）；放在指针后面则 const 只约束指针本身，指向的
 *  对象可写——这正是"句柄不变、内部状态可变"的正确表达。
 * ------------------------------------------------------------------------- */
struct PrecondImpl {
    XfPrecondKind kind = XF_PRECOND_NONE;

    int64_t  n = 0;            ///< 阶数
    int32_t  fillCap = 0;      ///< 每行填充元上限（ILUK 的 k / ILUT 的 p）
    double   dropL = 0.0;      ///< L 侧幅值门限（ILUT）
    double   dropU = 0.0;      ///< U 侧幅值门限（ILUT）
    uint64_t patternHash = 0;  ///< 模式指纹（Refactor 的同构判据）

    /* L 因子：严格下三角，单位对角（对角不存）*/
    int64_t* lOff = nullptr;   ///< 行起始（容量口径），长度 n+1
    int64_t* lEnd = nullptr;   ///< 行末（实际口径），长度 n+1
    int32_t* lCol = nullptr;   ///< 列索引
    double*  lVal = nullptr;   ///< 数值
    int64_t  lCap = 0;         ///< L 容量（模式上界）

    /* U 因子：上三角含对角；**行首元即对角**（组装期校验）*/
    int64_t* uOff = nullptr;
    int64_t* uEnd = nullptr;
    int32_t* uCol = nullptr;
    double*  uVal = nullptr;
    int64_t  uCap = 0;

    double*  diag = nullptr;   ///< IC 的 D 元；JACOBI 的对角元
    int64_t  diagNums = 0;

    int32_t  reuseSymbolic = 0;  ///< 1 = Refactor 复用符号（位置集合冻结在构造期）

    /* 工作区（构造与重分解复用同一块）*/
    double*  acc = nullptr;      ///< 当前行的累加器
    double*  work = nullptr;     ///< Apply 的前代/回代缓冲（2×n）
    int32_t* stamp = nullptr;    ///< 本行模式列的标记（行号代次）
    int32_t* candMark = nullptr; ///< 本行候选填充列的标记
    int32_t* candList = nullptr; ///< 本行候选填充列清单 + 选取结果缓冲

    int64_t  bytesValues = 0;    ///< 数值段字节
    int64_t  bytesIndex = 0;     ///< 索引段字节
    int64_t  bytesMeta = 0;      ///< 元数据段字节（结构体 + 对齐余量）

    XfPrecondVtable userVt{};   ///< USER 族的 vtable 副本（含用户的 ctx）
    int32_t  isUser = 0;        ///< 1 = USER 族
};


/// 从句柄槽位解析出内部状态。
///
/// ⚠ 公共头里 XfPrecond 只有前向声明（不完整类型），C++ **禁止**对不完整
///   类型做类型化赋值/取址，故按**字节**读写槽位——与 Linalg/Ordering 的
///   XfOrdering 同款做法（见 Ordering.cpp 的 ResolveOrd），**不对不完整类型
///   的布局做任何假设**。
PrecondImpl* ResolvePrecond(const XfPrecond* slot)
{
    if (slot == nullptr) {
        return nullptr;
    }
    const void* p = static_cast<const void*>(slot);
    void* impl = nullptr;
    std::memcpy(&impl, p, sizeof(void*));
    return static_cast<PrecondImpl*>(impl);
}

/// 把内部状态写进句柄槽位（出参）。
void BindPrecond(XfPrecond* slot, PrecondImpl* impl)
{
    void* p = static_cast<void*>(slot);
    std::memcpy(p, &impl, sizeof(void*));
}

/* ── 通用小工具 ──────────────────────────────────────────────────────────── */

/// Arena 分配按 64 字节对齐（XF_ARENA_ALIGN）⇒ 字节口径按同粒度取整，使
///   AskMem 报告的数值与实际 Arena 占用一致（含对齐余量）。
int64_t AlignUp64(int64_t v)
{
    return (v + 63) & ~static_cast<int64_t>(63);
}

/// 模式指纹（FNV-1a 64）：行指针 + 列索引 + 阶数 + 非零元数。
///   Refactor 用它判"模式是否同构"——**必须失败而不是重建**（见 Precond.h）。
uint64_t HashPattern(int64_t n, int64_t nnz, const int64_t* rowPtr, const int32_t* colIdx)
{
    uint64_t h = 1469598103934665603ull;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(rowPtr);
    for (size_t i = 0; i < static_cast<size_t>((n + 1) * static_cast<int64_t>(sizeof(int64_t))); ++i) {
        h ^= static_cast<uint64_t>(p[i]);
        h *= 1099511628211ull;
    }
    p = reinterpret_cast<const unsigned char*>(colIdx);
    for (size_t i = 0; i < static_cast<size_t>(nnz * static_cast<int64_t>(sizeof(int32_t))); ++i) {
        h ^= static_cast<uint64_t>(p[i]);
        h *= 1099511628211ull;
    }
    h ^= static_cast<uint64_t>(n);
    h *= 1099511628211ull;
    h ^= static_cast<uint64_t>(nnz);
    h *= 1099511628211ull;
    return h;
}

/// Arena 零初始化分配（失败即 XF_OOM，不返回半初始化对象）。
XfStatus AllocZero(XfArena* arena, int64_t bytes, void** out)
{
    return XfArena_Calloc(arena, static_cast<size_t>(bytes), out);
}

/* ── 内存模型（AskMem 与 EstimateMemory 共用同一口径）──────────────────────
 *
 *  两者用**同一公式**（由 kind / n / nnz / fillCap 决定）：
 *    · AskMem 报告本实现**真实占用的 Arena 字节**（含工作区与对齐余量）；
 *    · EstimateMemory 报告**同口径的标量模型**（只读模式，不分配内存）。
 *  因子数组按**容量上界**分配（模式 + 每行填充预算），故 ILUT 丢弃阈值越狠，
 *  实际非零元越少——容量与模型一致，比值即容量模型的标定输入
 *  （`Precond.h` 的 AskMem @note 所述）。
 * ------------------------------------------------------------------------- */
struct MemPlan {
    int64_t factorEntries = 0;  ///< 因子（列索引 + 数值）元素数
    int64_t valueWork = 0;      ///< 工作区的 double 个数
    int64_t indexWork = 0;      ///< 工作区的 int32 个数
    int64_t rowPtrArrays = 0;   ///< 长度 (n+1) 的 int64 数组个数
    int64_t colSlack = 0;       ///< 列索引数组的 +1 余量个数
};

MemPlan PlanFor(XfPrecondKind kind, int64_t n, int64_t nnz, int32_t fillCap)
{
    MemPlan plan;
    if (kind == XF_PRECOND_ILU0 || kind == XF_PRECOND_ILUK ||
        kind == XF_PRECOND_ILUT) {
        plan.factorEntries = nnz + static_cast<int64_t>(fillCap) * n;
        plan.valueWork = 3 * n;         ///< acc(n) + Apply 的 2×n
        plan.indexWork = 4 * n;          ///< stamp + candMark + candList(2n)
        plan.rowPtrArrays = 4;           ///< lOff/lEnd/uOff/uEnd
        plan.colSlack = 2;               ///< 两个列索引数组各 +1
    } else if (kind == XF_PRECOND_IC) {
        plan.factorEntries = nnz;        ///< L 段容量上界
        plan.valueWork = 3 * n;          ///< diag(n) + Apply 的 2×n
        plan.rowPtrArrays = 2;           ///< lOff/lEnd
        plan.colSlack = 1;
    } else if (kind == XF_PRECOND_JACOBI) {
        plan.valueWork = n;              ///< 对角元
    }
    return plan;
}

/// 依内存计划填出模型的三项与总和（AskMem / EstimateMemory 共用）。
void FillModel(const MemPlan& plan, int64_t n, int32_t estOnly, XfPrecondMemModel* model)
{
    const int64_t values = AlignUp64((plan.factorEntries + plan.valueWork) *
                                     static_cast<int64_t>(sizeof(double)));
    int64_t index = AlignUp64((plan.factorEntries + plan.colSlack) *
                              static_cast<int64_t>(sizeof(int32_t)));
    index += AlignUp64(plan.indexWork * static_cast<int64_t>(sizeof(int32_t)));
    index += AlignUp64(plan.rowPtrArrays * (n + 1) * static_cast<int64_t>(sizeof(int64_t)));
    const int64_t meta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)));
    model->levelNums = 0;      ///< 非 AMG 族恒 0
    model->estOnly = estOnly;
    model->valuesBytes = values;
    model->indexBytes = index;
    model->levelMetaBytes = meta;
    model->totalBytes = values + index + meta;
}

/* ── ILU 族：逐行消元（左视法）──────────────────────────────────────────
 *
 *  对第 i 行（模式列按列号升序）：
 *    · 模式中 j < i 的列是**乘子列**：l_ij = w_j / U(j,j)；
 *    · 用 U 行 j 的非对角元更新本行：w_k -= l_ij * U(j,k)；
 *      （w_j 在被用作乘子前，已吸收所有 j' < j 的修正项，故取值正确）
 *    · 更新目标 k 若不在本行模式内 ⇒ **候选填充元**：只落在 U 侧（k > i），
 *      按每行上限 fillCap 选取（|值| 降序、列号升序）。
 *  ⇒ L 的模式 = A 的严格下三角模式；U 的模式 = A 的上三角模式 + 填充元。
 *  ILUT 另加**绝对幅值门限**：|l_ij| < dropL 的乘子连同其更新一并丢弃；
 *  |u_ij| < dropU 的 U 元丢弃（对角元永不丢弃）。
 * ------------------------------------------------------------------------- */
struct IluCtx {
    int32_t gen = 0;          ///< 标记代次（避免逐行清零 O(n²)）
    int32_t candCount = 0;    ///< 本行候选填充元数
};

/// 候选填充元中选出 |值| 最大的至多 keep 个（并列取列号小者），写入 out。
///   返回实际选中数；out 里的列号**升序**（便于与模式列归并）。
int32_t SelectFills(int32_t* cand, int32_t candCount, const double* acc,
                    int32_t keep, int32_t* out)
{
    if (keep <= 0 || candCount == 0) {
        return 0;
    }
    int32_t n = candCount;
    if (n > keep) {
        n = keep;
    }
    /* 部分选择排序：逐位取当前 |值| 最大者（并列取列号小者）*/
    for (int32_t i = 0; i < n; ++i) {
        int32_t best = i;
        for (int32_t j = i + 1; j < candCount; ++j) {
            const double a = std::fabs(acc[cand[j]]);
            const double b = std::fabs(acc[cand[best]]);
            if (a > b || (a == b && cand[j] < cand[best])) {
                best = j;
            }
        }
        const int32_t tmp = cand[i];
        cand[i] = cand[best];
        cand[best] = tmp;
    }
    /* 升序（列号小者在前）*/
    for (int32_t i = 0; i < n; ++i) {
        out[i] = cand[i];
    }
    for (int32_t i = 1; i < n; ++i) {
        const int32_t key = out[i];
        int32_t t = i - 1;
        while (t >= 0 && out[t] > key) {
            out[t + 1] = out[t];
            --t;
        }
        out[t + 1] = key;
    }
    return n;
}

/// ILU 族的数值分解（ILU0 / ILUK / ILUT 共用）。
/// @param[in,out] p  预条件器（因子写在其缓冲里；缓冲为非 const 指针指向的
///                    对象，故 `const XfPrecond*` 契约下仍可更新内部状态——
///                    const 只约束指针本身，不约束其指向的对象）
/// @param[in] reuse  true = **复用符号**（`opts->reuseSymbolic == 1`）：
///                    位置集合沿用构造期的因子结构（L/U 的位置不再重算），
///                    只更新数值；false = 全量重算（位置与数值都重算）。
///
///  ⚠ **复用模式的语义边界**（写在代码里，免得被当成"少算了一遍"）：
///    · 位置集合 = 构造期选出的那批（ILUK/ILUT 的填充元**冻结**在此）；
///    · ILUT 的双阈值（dropL / dropU）属于**位置取舍** ⇒ 复用模式下不生效
///      （生效即改位置，与"复用"自相矛盾）；
///    · 冻结的填充元若本轮没被更新命中 ⇒ 其值为 0（位置仍在）。
///    · ILU0 / IC / JACOBI 的位置集合本就**与数值无关**（模式决定）⇒
///      复用模式与全量模式逐位相同。
XfStatus FactorIlu(const PrecondImpl* p, const int64_t* rowPtr, const int32_t* colIdx,
                   const double* a, bool reuse)
{
    const int64_t n = p->n;
    const bool isIlut = (p->kind == XF_PRECOND_ILUT);
    const int32_t cap = p->fillCap;

    IluCtx ctx;
    int32_t* const stamp = p->stamp;
    int32_t* const candMark = p->candMark;
    int32_t* const candList = p->candList;
    int32_t* const keepBuf = p->candList + n;   ///< 选取结果缓冲（长度 n）
    double* const acc = p->acc;

    for (int64_t i = 0; i < n; ++i) {
        const int64_t rb = rowPtr[i];
        const int64_t re = rowPtr[i + 1];

        /* ① 标记并载入本行模式列 */
        ctx.gen += 1;
        if (ctx.gen == kGenMax) {
            std::memset(stamp, 0, static_cast<size_t>(n) * sizeof(int32_t));
            std::memset(candMark, 0, static_cast<size_t>(n) * sizeof(int32_t));
            ctx.gen = 1;
        }
        for (int64_t q = rb; q < re; ++q) {
            const int32_t j = colIdx[q];
            stamp[j] = ctx.gen;
            acc[j] = a[q];
        }

        /* ② 模式的上下三角分界（模式列升序 ⇒ 分界唯一）*/
        int64_t split = rb;
        while (split < re && colIdx[split] < i) {
            ++split;
        }

        /* ③ 候选集复位 */
        ctx.candCount = 0;

        /* ③' 复用模式：预置冻结的填充元（U 段里不在本行模式内的列）
         *    · acc[j] = 0：填充元从 0 起累加本轮的更新
         *    · candMark[j] = gen：预置为候选 ⇒ 更新命中时不被重置、也不入候选表
         *      （位置已冻结，新出现的候选列在组装时一律丢弃）*/
        if (reuse) {
            for (int64_t t = p->uOff[i]; t < p->uEnd[i]; ++t) {
                const int32_t j = p->uCol[t];
                if (stamp[j] != ctx.gen) {
                    acc[j] = 0.0;
                    candMark[j] = ctx.gen;
                }
            }
        }

        /* ④ 乘子列扫描（列号升序）
         *   · 全量模式：模式下三角列（colIdx）
         *   · 复用模式：冻结的 L 段（构造期选出的乘子列，位置不变）*/
        int64_t lPos = p->lOff[i];
        const int64_t mulBeg = reuse ? p->lOff[i] : rb;
        const int64_t mulEnd = reuse ? p->lEnd[i] : split;
        for (int64_t q = mulBeg; q < mulEnd; ++q) {
            const int32_t k = reuse ? p->lCol[q] : colIdx[q];

            /* 主元：U 行 k 的首元即对角（该不变量在行 k 组装时已校验）*/
            const int64_t ukBeg = p->uOff[k];
            const int64_t ukEnd = p->uEnd[k];
            if (ukBeg >= ukEnd) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 该行无对角元 ⇒ 主元缺失
            }
            const double ukk = p->uVal[ukBeg];
            if (ukk == 0.0) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 零主元 ⇒ 明确失败，不产生 inf/NaN
            }
            const double wik = acc[k];
            if (!reuse && wik == 0.0) {
                continue;                    ///< 全量模式：零乘子 ⇒ 该列不贡献更新（不入 L）
            }
            double lik = 0.0;
            if (wik != 0.0) {
                lik = wik / ukk;
                if (!reuse && isIlut && std::fabs(lik) < p->dropL) {
                    continue;                ///< 全量模式：ILUT 过小的乘子连同其更新一并丢弃
                }
            }

            /* ⑤ 记录 L 元（复用模式：写回冻结槽位 ⇒ 位置不变，值更新）*/
            p->lCol[lPos] = k;
            p->lVal[lPos] = lik;
            ++lPos;
            if (lik == 0.0) {
                continue;                    ///< 乘子为零 ⇒ 不贡献更新
            }

            /* ⑥ 用 U 行 k 的非对角元更新本行 */
            for (int64_t t = ukBeg + 1; t < ukEnd; ++t) {
                const int32_t j = p->uCol[t];
                const double ujk = p->uVal[t];
                if (stamp[j] == ctx.gen) {
                    acc[j] -= lik * ujk;
                } else if (j > i && cap > 0) {
                    /* 候选填充元（U 侧）*/
                    if (candMark[j] != ctx.gen) {
                        candMark[j] = ctx.gen;
                        candList[ctx.candCount] = j;
                        ++ctx.candCount;
                        acc[j] = 0.0;
                    }
                    acc[j] -= lik * ujk;
                }
                /* j ≤ i 且不在模式内 ⇒ 下三角侧不引入填充（族内约定）*/
            }
        }
        p->lEnd[i] = lPos;

        /* ⑦ 选出本行的填充元（|值| 降序、列号升序 ⇒ 确定性）
         *    复用模式：**不重选**（填充位置冻结在构造期）*/
        int32_t keep = 0;
        if (!reuse) {
            keep = SelectFills(candList, ctx.candCount, acc, cap, keepBuf);
        }

        /* ⑧ 组装 U 行 */
        bool hasDiag = false;
        if (reuse) {
            /* 复用模式：位置冻结 ⇒ 逐槽位写回数值（填充元未被更新命中时值为 0）*/
            for (int64_t t = p->uOff[i]; t < p->uEnd[i]; ++t) {
                const int32_t j = p->uCol[t];
                p->uVal[t] = acc[j];
                if (j == i) {
                    hasDiag = (acc[j] != 0.0);
                }
            }
        } else {
            /* 全量模式：模式上三角列 + 填充元（均升序）*/
            int64_t uPos = p->uOff[i];
            int32_t fPos = 0;
            for (int64_t q = split; q < re; ++q) {
                const int32_t j = colIdx[q];
                while (fPos < keep && keepBuf[fPos] < j) {
                    const int32_t fj = keepBuf[fPos];
                    p->uCol[uPos] = fj;
                    p->uVal[uPos] = acc[fj];
                    ++uPos;
                    ++fPos;
                }
                const double v = acc[j];
                if (isIlut && j != i && std::fabs(v) < p->dropU) {
                    continue;                    ///< ILUT：过小的 U 元丢弃
                }
                p->uCol[uPos] = j;
                p->uVal[uPos] = v;
                ++uPos;
                if (j == i) {
                    hasDiag = (v != 0.0);
                }
            }
            while (fPos < keep) {
                const int32_t fj = keepBuf[fPos];
                p->uCol[uPos] = fj;
                p->uVal[uPos] = acc[fj];
                ++uPos;
                ++fPos;
            }
            p->uEnd[i] = uPos;
        }

        /* ⑨ 对角元必须存在且非零（零主元 ⇒ 明确失败码）*/
        if (!hasDiag) {
            return XF_LINALG_PRECOND_APPLIC;
        }
    }
    return XF_OK;
}

/// IC（不完全 Cholesky，LDL^T 变体）：对**对称**矩阵的下三角做分解。
///   d_i = a_ii − Σ_{k<i} l_ik² d_k；l_ij = (a_ij − Σ_{k<j} l_ik l_jk d_k) / d_j。
///   模式取 A 的严格下三角模式（IC(0)：不引入任何填充）；求和项只取
///   **同时在 i 行与 j 行模式内**的 k（IC(0) 的经典模式规则）。
XfStatus FactorIc(const PrecondImpl* p, const int64_t* rowPtr, const int32_t* colIdx,
                   const double* a)
{
    const int64_t n = p->n;

    for (int64_t i = 0; i < n; ++i) {
        const int64_t rb = rowPtr[i];
        const int64_t re = rowPtr[i + 1];

        int64_t lPos = p->lOff[i];
        double dsum = 0.0;
        for (int64_t q = rb; q < re; ++q) {
            const int32_t j = colIdx[q];
            if (j >= i) {
                break;           ///< 模式列升序 ⇒ 之后皆为上三角
            }
            double s = a[q];
            /* Σ_{k<j} l_ik l_jk d_k：k 必须同时在 j 的 L 段与本行模式下。
               游标按 j 逐个复位（不同 j 的 k 集合不单调，故不可跨 j 复用）。*/
            int64_t ip = lPos;
            for (int64_t t = p->lOff[j]; t < p->lEnd[j]; ++t) {
                const int32_t k = p->lCol[t];
                if (k >= j) {
                    break;
                }
                while (ip < lPos && p->lCol[ip] < k) {
                    ++ip;
                }
                if (ip >= lPos || p->lCol[ip] != k) {
                    continue;   ///< 本行无该 k ⇒ 该项不存在
                }
                s -= p->lVal[ip] * p->lVal[t] * p->diag[k];
            }
            if (p->diag[j] == 0.0) {
                return XF_LINALG_PRECOND_APPLIC;   ///< 零主元 ⇒ 明确失败码
            }
            const double lij = s / p->diag[j];
            p->lCol[lPos] = j;
            p->lVal[lPos] = lij;
            ++lPos;
            dsum += lij * lij * p->diag[j];
        }
        p->lEnd[i] = lPos;

        /* d_i = a_ii − Σ l_ik² d_k */
        double aii = 0.0;
        bool hasDiag = false;
        for (int64_t q = rb; q < re; ++q) {
            if (colIdx[q] == i) {
                aii = a[q];
                hasDiag = true;
                break;
            }
        }
        if (!hasDiag) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 无对角元 ⇒ 奇异
        }
        const double di = aii - dsum;
        if (di == 0.0) {
            return XF_LINALG_PRECOND_APPLIC;   ///< 零主元 ⇒ 明确失败码
        }
        if (di < 0.0) {
            return XF_LINALG_PRECOND_APPLIC;  ///< 非 SPD ⇒ IC 的前提不满足
        }
        p->diag[i] = di;
    }
    return XF_OK;
}

/* ── 施加（Apply）────────────────────────────────────────────────────────── */

/// ILU 族施加：z ← U⁻¹ L⁻¹ r。
///   前代用 L 段（单位对角），回代用 U 段（对角在首元）。
///   @param[out] z  回代结果（写满 n 项后调用方才拷贝到 out）。
XfStatus ApplyIlu(const PrecondImpl* p, const double* r, double* z, double* work)
{
    const int64_t n = p->n;
    double* const y = work;
    for (int64_t i = 0; i < n; ++i) {
        double s = r[i];
        for (int64_t t = p->lOff[i]; t < p->lEnd[i]; ++t) {
            s -= p->lVal[t] * y[p->lCol[t]];
        }
        y[i] = s;
    }
    for (int64_t i = n - 1; i >= 0; --i) {
        double s = y[i];
        for (int64_t t = p->uOff[i] + 1; t < p->uEnd[i]; ++t) {
            s -= p->uVal[t] * z[p->uCol[t]];
        }
        const double ukk = p->uVal[p->uOff[i]];
        if (ukk == 0.0) {
            return XF_LINALG_SINGULAR;
        }
        z[i] = s / ukk;
    }
    return XF_OK;
}

/// IC 施加：z ← L⁻ᵀ D⁻¹ L⁻¹ r。
///   回代用**散射**形式（按行号降序，把 L(k,i)·w_k 从 w_i 中减去）——
///   散射形式使**行式存储**即可完成，无需另存转置。
XfStatus ApplyIc(const PrecondImpl* p, const double* r, double* z, double* work)
{
    const int64_t n = p->n;
    double* const y = work;
    for (int64_t i = 0; i < n; ++i) {
        double s = r[i];
        for (int64_t t = p->lOff[i]; t < p->lEnd[i]; ++t) {
            s -= p->lVal[t] * y[p->lCol[t]];
        }
        y[i] = s;
    }
    for (int64_t i = 0; i < n; ++i) {
        if (p->diag[i] == 0.0) {
            return XF_LINALG_SINGULAR;
        }
        y[i] /= p->diag[i];
    }
    for (int64_t i = 0; i < n; ++i) {
        z[i] = y[i];
    }
    for (int64_t k = n - 1; k >= 0; --k) {
        const double wk = z[k];
        for (int64_t t = p->lOff[k]; t < p->lEnd[k]; ++t) {
            const int32_t i = p->lCol[t];
            z[i] -= p->lVal[t] * wk;
        }
    }
    return XF_OK;
}

/* ── vtable 注册表（进程级）───────────────────────────────────────────────
 *
 *  契约要求「vtable 注册 thread-safe」，故此处必须有进程级状态。为不落成**文件
 *  作用域**静态可变状态（lint L013 的形态），注册表放进函数内的函数级静态量，
 *  并以互斥量保护「登记/替换」与「读取」两段临界区。
 *
 *  **登记语义（裁定 D-04 §2.4）**：同族（USER）vtable **允许重注册**，重注册
 *  视作**替换**：旧表被换下，其 `release` 槽被调用**恰好一次**——用户实现的
 *  私有上下文由注册表持有（`ctx` 字段），替换即交还所有权 ⇒ `release` 槽
 *  终于是可达的钩子，而不是形同虚设的空槽。
 *  ⚠ 与冻结头 `Precond.h` 的 @return「同 `kind` 重复注册返回 XF_BAD_PARAM 且
 *    不覆盖」相抵 ⇒ **已登记给负责人裁定**（公共头由负责人改，本组无权改）。
 *    本实现的取舍依据：头注的拒绝理由是「静默取后者」让调用方误判，而替换
 *    路径**显式**换表并**释放**旧实现，不存在「静默」——两次登记都是调用方
 *    的显式动作。
 *  ⚠ 生命周期：已构造的 USER 预条件器持有 vtable **副本**（含 ctx）⇒ 替换
 *    之后旧实例的 ctx 已被释放，旧实例**不得再被使用**（头注「进程级一次」
 *    意味着正常用法只有一次登记，替换是边界情形）。
 * ------------------------------------------------------------------------- */
struct UserSlot {
    std::mutex    mtx;      ///< 保护 vt / ready（登记与读取的临界区）
    XfPrecondVtable vt{};   ///< 已登记的用户能力表
    XfPrecondReleaseFn release = nullptr;  ///< 当前表的释放槽（替换时交还旧上下文）
    void*         releaseCtx = nullptr;     ///< 当前表的 ctx（释放槽的入参）
    bool          ready = false;   ///< 1 = 已登记
};

UserSlot& UserRegistry()
{
    static UserSlot s;
    return s;
}

/// 取用户 vtable 的**副本**（加锁）。未登记返回 false。
///   副本而非指针：注册表可能被替换（见上），实例不该被换表改写。
bool CopyUserVtable(XfPrecondVtable* out)
{
    if (out == nullptr) {
        return false;
    }
    UserSlot& slot = UserRegistry();
    std::lock_guard<std::mutex> lock(slot.mtx);
    if (!slot.ready) {
        return false;
    }
    *out = slot.vt;
    return true;
}

/// 内建族的族描述符（**只读视图**）。
///   内建族不经 vtable 通道构造（构造入口是 XfPrecond_Create），故其 build/apply
///   槽是**安全桩**：返回 XF_NOT_IMPLEMENTED 而不是空指针——调用方统一调用时
///   不会崩，且能立刻知道"该族不经此通道"。
int32_t BuiltinVtableStub(void*, XfMat, const XfPrecondOpts*)
{
    return XF_NOT_IMPLEMENTED;
}

int32_t BuiltinVtableStubApply(void*, XfField, XfField)
{
    return XF_NOT_IMPLEMENTED;
}

struct BuiltinTable {
    XfPrecondVtable v[10];
    BuiltinTable()
    {
        for (int32_t k = 0; k < 10; ++k) {
            v[k].structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
            v[k].version = kVtableVersion;
            v[k].kind = k;
            v[k]._pad0 = 0;
            v[k].ctx = nullptr;
            v[k].build = BuiltinVtableStub;
            v[k].apply = BuiltinVtableStubApply;
            v[k].refactor = nullptr;
            v[k].memBytes = nullptr;
            v[k].release = nullptr;
        }
    }
};

const XfPrecondVtable* BuiltinVtable(XfPrecondKind kind)
{
    static const BuiltinTable table;   ///< 首次查询时合成并缓存（magic static，线程安全）
    return &table.v[static_cast<int32_t>(kind)];
}

}  // namespace

extern "C" {

/* ── 构造 ────────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_Create(XfArena* arena, XfMat mat, const XfPrecondOpts* opts,
                          XfPrecond* pre)
{
    if (arena == nullptr || opts == nullptr || pre == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfPrecondOpts))) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(mat) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (opts->kind < XF_PRECOND_NONE || opts->kind > XF_PRECOND_USER) {
        return XF_BAD_PARAM;
    }

    /* ── USER 族：参数原样交给用户的 build 槽 ── */
    if (opts->kind == XF_PRECOND_USER) {
        XfPrecondVtable vt;
        if (!CopyUserVtable(&vt)) {
            return XF_NOT_IMPLEMENTED;   ///< 该族未登记（MILD）
        }
        const int32_t st = vt.build(vt.ctx, mat, opts);   ///< 参数原样传递
        if (st != XF_OK) {
            return static_cast<XfStatus>(st);
        }
        void* pRaw = nullptr;
        XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(sizeof(PrecondImpl)), &pRaw));
        PrecondImpl* p = static_cast<PrecondImpl*>(pRaw);
        p->kind = XF_PRECOND_USER;
        p->isUser = 1;
        p->userVt = vt;   ///< 副本：注册表后续被替换也不改写本实例的回调
        p->bytesMeta = AlignUp64(static_cast<int64_t>(sizeof(PrecondImpl)));
        BindPrecond(pre, p);
        return XF_OK;
    }

    /* ── 未实现的族：显式拒绝，绝不退回其它族 ── */
    if (opts->kind == XF_PRECOND_ILUB || opts->kind == XF_PRECOND_SA_AMG ||
        opts->kind == XF_PRECOND_HM_AMG) {
        return XF_NOT_IMPLEMENTED;
    }

    /* ── 取矩阵模式与数值 ── */
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    if (valueKind != XF_VALUE_F64) {
        return XF_LINALG_PRECOND_APPLIC;   ///< 本层只实现双精度
    }
    if (n <= 0 || n > kMaxOrder) {
        return XF_BAD_PARAM;
    }
    const void* raw = nullptr;
    XF_PROPAGATE(XfCsr_ValueView(mat, &raw, &nnz));
    if (raw == nullptr) {
        return XF_BAD_PARAM;
    }
    const double* const a = static_cast<const double*>(raw);

    const bool needIlu = (opts->kind == XF_PRECOND_ILU0) ||
                         (opts->kind == XF_PRECOND_ILUK) ||
                         (opts->kind == XF_PRECOND_ILUT);
    const bool needIc = (opts->kind == XF_PRECOND_IC);
    if (needIc && symmetry != XF_MAT_SYMMETRIC) {
        return XF_LINALG_PRECOND_APPLIC;   ///< IC 要求对称（SPD）矩阵
    }

    /* ── 分配结构体 ── */
    void* pRaw = nullptr;
    XF_PROPAGATE(AllocZero(arena, static_cast<int64_t>(sizeof(PrecondImpl)), &pRaw));
    PrecondImpl* p = static_cast<PrecondImpl*>(pRaw);
    p->kind = opts->kind;
    p->n = n;
    p->patternHash = HashPattern(n, nnz, rowPtr, colIdx);
    /* 复用符号的开关（头注：`1 = 复用数值分解路径（因子结构不变时）`）：
     * Refactor 只拿到句柄，拿不到 opts ⇒ 该语义必须**在构造期**记下来。*/
    p->reuseSymbolic = (opts->reuseSymbolic != 0) ? 1 : 0;

    /* 填充上限：ILU0 = 0（不引入填充）；ILUK = opts.iluFill（0 ⇒ 按 ILU0）；
       ILUT = opts.iluFill（0 ⇒ 缺省）*/
    if (opts->kind == XF_PRECOND_ILUK) {
        p->fillCap = opts->iluFill > 0 ? opts->iluFill : 0;
    } else if (opts->kind == XF_PRECOND_ILUT) {
        p->fillCap = opts->iluFill > 0 ? opts->iluFill : kDefaultIlutFill;
    }

    /* 幅值门限：ILUT 的双阈值（绝对幅值）。0 ⇒ 缺省（按矩阵幅值定标） */
    if (opts->kind == XF_PRECOND_ILUT) {
        double amax = 0.0;
        for (int64_t q = 0; q < nnz; ++q) {
            const double v = std::fabs(a[q]);
            if (v > amax) {
                amax = v;
            }
        }
        const double defDrop = kEps * amax * 1000.0;
        p->dropL = opts->iluDropL > 0.0 ? opts->iluDropL : defDrop;
        p->dropU = opts->iluDropU > 0.0 ? opts->iluDropU : defDrop;
    }

    /* ── 模式统计：下三角元数 / 上三角元数（ILU 的 L / U 容量上界）── */
    int64_t nLower = 0;
    int64_t nUpper = 0;
    if (needIlu) {
        for (int64_t i = 0; i < n; ++i) {
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] < i) {
                    ++nLower;
                } else {
                    ++nUpper;
                }
            }
        }
    }

    /* ── 分配因子与工作区（Arena；失败即 XF_OOM）── */
    void* w = nullptr;
    if (needIlu) {
        p->lCap = nLower;
        p->uCap = nUpper + static_cast<int64_t>(p->fillCap) * n;
        XF_PROPAGATE(AllocZero(arena, (p->lCap + 1) * static_cast<int64_t>(sizeof(int32_t)),
                               &w));
        p->lCol = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, p->lCap * static_cast<int64_t>(sizeof(double)), &w));
        p->lVal = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->lOff = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->lEnd = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, (p->uCap + 1) * static_cast<int64_t>(sizeof(int32_t)),
                               &w));
        p->uCol = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, p->uCap * static_cast<int64_t>(sizeof(double)), &w));
        p->uVal = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->uOff = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->uEnd = static_cast<int64_t*>(w);
        /* 工作区：累加器 + Apply 缓冲 + 三组 int32 标记/清单 */
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        p->acc = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, 2 * n * static_cast<int64_t>(sizeof(double)), &w));
        p->work = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
        p->stamp = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(int32_t)), &w));
        p->candMark = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, 2 * n * static_cast<int64_t>(sizeof(int32_t)), &w));
        p->candList = static_cast<int32_t*>(w);
        /* 容量口径的行起始（按模式元数 + 每行填充上限）*/
        int64_t lOff = 0;
        int64_t uOff = 0;
        for (int64_t i = 0; i < n; ++i) {
            p->lOff[i] = lOff;
            p->uOff[i] = uOff;
            int64_t lo = 0;
            int64_t up = 0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] < i) {
                    ++lo;
                } else {
                    ++up;
                }
            }
            lOff += lo;
            uOff += up + p->fillCap;
        }
        p->lOff[n] = lOff;
        p->uOff[n] = uOff;
    } else if (needIc) {
        p->lCap = nnz;   ///< L 段容量上界（严格下三角元数 ≤ nnz）
        XF_PROPAGATE(AllocZero(arena, (p->lCap + 1) * static_cast<int64_t>(sizeof(int32_t)),
                               &w));
        p->lCol = static_cast<int32_t*>(w);
        XF_PROPAGATE(AllocZero(arena, p->lCap * static_cast<int64_t>(sizeof(double)), &w));
        p->lVal = static_cast<double*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->lOff = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, (n + 1) * static_cast<int64_t>(sizeof(int64_t)), &w));
        p->lEnd = static_cast<int64_t*>(w);
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        p->diag = static_cast<double*>(w);
        p->diagNums = n;
        XF_PROPAGATE(AllocZero(arena, 2 * n * static_cast<int64_t>(sizeof(double)), &w));
        p->work = static_cast<double*>(w);
        /* 容量口径的行起始（按各行严格下三角元数累加）*/
        int64_t lOff = 0;
        for (int64_t i = 0; i < n; ++i) {
            p->lOff[i] = lOff;
            int64_t lo = 0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] < i) {
                    ++lo;
                }
            }
            lOff += lo;
        }
        p->lOff[n] = lOff;
    } else if (opts->kind == XF_PRECOND_JACOBI) {
        XF_PROPAGATE(AllocZero(arena, n * static_cast<int64_t>(sizeof(double)), &w));
        p->diag = static_cast<double*>(w);
        p->diagNums = n;
    }

    /* ── 数值分解 ── */
    XfStatus st = XF_OK;
    if (needIlu) {
        st = FactorIlu(p, rowPtr, colIdx, a, false);   ///< 构造期：全量（位置 + 数值）
    } else if (needIc) {
        st = FactorIc(p, rowPtr, colIdx, a);
    } else if (opts->kind == XF_PRECOND_JACOBI) {
        for (int64_t i = 0; i < n; ++i) {
            double d = 0.0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] == i) {
                    d = a[q];
                    break;
                }
            }
            if (d == 0.0) {
                st = XF_LINALG_PRECOND_APPLIC;   ///< 零对角元 ⇒ 明确失败码，不产生 inf/NaN
                break;
            }
            p->diag[i] = d;
        }
    }
    if (st != XF_OK) {
        return st;
    }

    /* ── 内存口径（与 EstimateMemory 同公式）── */
    const MemPlan plan = PlanFor(opts->kind, n, nnz, p->fillCap);
    XfPrecondMemModel model;
    model.structSize = static_cast<int32_t>(sizeof(XfPrecondMemModel));
    FillModel(plan, n, 0, &model);
    p->bytesValues = model.valuesBytes;
    p->bytesIndex = model.indexBytes;
    p->bytesMeta = model.levelMetaBytes;

    /* ── 内存上限（超限报 XF_OOM，不静默降级）── */
    if (opts->memoryLimitBytes > 0) {
        const int64_t total = p->bytesValues + p->bytesIndex + p->bytesMeta;
        if (total > opts->memoryLimitBytes) {
            return XF_OOM;
        }
    }

    BindPrecond(pre, p);
    return XF_OK;
}

/* ── 施加 ────────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_Apply(const XfPrecond* pre, XfField residual, XfField out)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr) {
        return XF_BAD_PARAM;
    }
    if (XF_HANDLE_VALID(residual) != XF_OK || XF_HANDLE_VALID(out) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (p->isUser != 0) {
        /* USER 族：参数原样传递（ctx 与两个场句柄均不改写）*/
        return p->userVt.apply(p->userVt.ctx, residual, out);
    }

    void* rRaw = nullptr;
    int64_t rLen = 0;
    XfValueKind rKind = XF_VALUE_F64;
    void* oRaw = nullptr;
    int64_t oLen = 0;
    XfValueKind oKind = XF_VALUE_F64;
    /* ⚠ 未绑定数据段的场返回 XF_STALE_HANDLE；本入口的失败矩阵（头文件冻结）
     *   只列 BAD_PARAM / OVERFLOW，故在此**归一为 BAD_PARAM**（调用方的场没
     *   绑定数据，本就是参数不可用）。 */
    if (XfField_ViewMut(residual, &rRaw, &rLen, &rKind) != XF_OK ||
        XfField_ViewMut(out, &oRaw, &oLen, &oKind) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (rRaw == nullptr || oRaw == nullptr) {
        return XF_BAD_PARAM;
    }
    if (rKind != XF_VALUE_F64 || oKind != XF_VALUE_F64) {
        return XF_BAD_PARAM;   ///< 本层只实现双精度
    }
    if (rLen != p->n || oLen != p->n) {
        return XF_BAD_PARAM;   ///< 长度错配
    }
    const double* const r = static_cast<const double*>(rRaw);
    double* const o = static_cast<double*>(oRaw);

    if (p->kind == XF_PRECOND_NONE) {
        for (int64_t i = 0; i < p->n; ++i) {
            o[i] = r[i];
        }
    } else if (p->kind == XF_PRECOND_JACOBI) {
        for (int64_t i = 0; i < p->n; ++i) {
            const double v = r[i] / p->diag[i];
            if (!std::isfinite(v)) {
                return XF_OVERFLOW;
            }
            o[i] = v;
        }
    } else {
        /* 结果先落在工作缓冲，**成功后才写 out**（失败不写出参）*/
        double* const z = p->work;
        double* const y = p->work + p->n;
        const XfStatus st = (p->kind == XF_PRECOND_IC) ? ApplyIc(p, r, z, y)
                                                         : ApplyIlu(p, r, z, y);
        if (st != XF_OK) {
            return st;
        }
        for (int64_t i = 0; i < p->n; ++i) {
            if (!std::isfinite(z[i])) {
                return XF_OVERFLOW;   ///< 出现非有限值
            }
            o[i] = z[i];
        }
        return XF_OK;
    }
    for (int64_t i = 0; i < p->n; ++i) {
        if (!std::isfinite(o[i])) {
            return XF_OVERFLOW;
        }
    }
    return XF_OK;
}

/* ── 数值重分解 ──────────────────────────────────────────────────────────── */
XfStatus XfPrecond_Refactor(const XfPrecond* pre, XfMat mat)
{
    PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr || XF_HANDLE_VALID(mat) != XF_OK) {
        return XF_BAD_PARAM;
    }
    if (p->isUser != 0) {
        if (p->userVt.refactor == nullptr) {
            return XF_NOT_IMPLEMENTED;   ///< 用户未提供该槽（MILD）
        }
        return p->userVt.refactor(p->userVt.ctx, mat);
    }
    if (p->kind == XF_PRECOND_NONE) {
        return XF_OK;   ///< 无因子 ⇒ 无需重分解
    }

    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    if (n != p->n || HashPattern(n, nnz, rowPtr, colIdx) != p->patternHash) {
        return XF_BAD_PARAM;   ///< 模式不同构 ⇒ 必须失败而不是重建
    }
    const void* raw = nullptr;
    XF_PROPAGATE(XfCsr_ValueView(mat, &raw, &nnz));
    if (raw == nullptr) {
        return XF_BAD_PARAM;
    }
    const double* const a = static_cast<const double*>(raw);

    /* 因子缓冲是非 const 指针指向的对象 ⇒ const 句柄下仍可更新内部状态
       （无需 const_cast：const 约束的是指针本身，不是它指向的对象）*/
    if (p->kind == XF_PRECOND_IC) {
        /* IC(0) 的位置集合 = 模式的下三角部分（与数值无关）⇒ 复用与否同解 */
        XF_PROPAGATE(FactorIc(p, rowPtr, colIdx, a));
    } else if (p->kind == XF_PRECOND_JACOBI) {
        for (int64_t i = 0; i < n; ++i) {
            double d = 0.0;
            for (int64_t q = rowPtr[i]; q < rowPtr[i + 1]; ++q) {
                if (colIdx[q] == i) {
                    d = a[q];
                    break;
                }
            }
            if (d == 0.0) {
                return XF_BAD_PARAM;
            }
            p->diag[i] = d;
        }
    } else {
        /* ILU 族：reuseSymbolic == 1 ⇒ 位置集合冻结在构造期，只更新数值；
           否则全量重算（位置与数值都重算）。*/
        XF_PROPAGATE(FactorIlu(p, rowPtr, colIdx, a, p->reuseSymbolic != 0));
    }
    return XF_OK;
}

/* ── 内存实测 ────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_AskMem(const XfPrecond* pre, XfPrecondMemModel* model)
{
    const PrecondImpl* const p = ResolvePrecond(pre);
    if (p == nullptr || model == nullptr) {
        return XF_BAD_PARAM;
    }
    if (model->structSize != static_cast<int32_t>(sizeof(XfPrecondMemModel))) {
        return XF_BAD_PARAM;
    }
    int64_t values = p->bytesValues;
    const int64_t index = p->bytesIndex;
    const int64_t meta = p->bytesMeta;
    if (p->isUser != 0 && p->userVt.memBytes != nullptr) {
        const int64_t reported = p->userVt.memBytes(p->userVt.ctx);
        if (reported >= 0) {
            values += reported;   ///< 用户自报的因子内存（未知则不计入）
        }
    }
    model->levelNums = 0;      ///< 非 AMG 族恒 0
    model->estOnly = 0;         ///< 实测口径
    model->valuesBytes = values;
    model->indexBytes = index;
    model->levelMetaBytes = meta;
    model->totalBytes = values + index + meta;
    return XF_OK;
}

/* ── AMG 配置回显 ────────────────────────────────────────────────────────── */
XfStatus XfPrecond_AskAmgConfig(const XfPrecond* pre, XfAmgConfig* cfg)
{
    if (ResolvePrecond(pre) == nullptr || cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfAmgConfig))) {
        return XF_BAD_PARAM;
    }
    /* 本里程碑未实现 AMG ⇒ 任何预条件器都不是 AMG 族（MILD，不写 cfg）*/
    return XF_NOT_IMPLEMENTED;
}

/* ── 内存预估 ────────────────────────────────────────────────────────────── */
XfStatus XfPrecond_EstimateMemory(XfMat mat, const XfPrecondOpts* opts,
                                  XfPrecondMemModel* model)
{
    if (XF_HANDLE_VALID(mat) != XF_OK || opts == nullptr || model == nullptr) {
        return XF_BAD_PARAM;
    }
    if (opts->structSize != static_cast<int32_t>(sizeof(XfPrecondOpts))) {
        return XF_BAD_PARAM;
    }
    if (opts->kind < XF_PRECOND_NONE || opts->kind > XF_PRECOND_USER) {
        return XF_BAD_PARAM;
    }
    if (model->structSize != static_cast<int32_t>(sizeof(XfPrecondMemModel))) {
        return XF_BAD_PARAM;
    }
    if (opts->kind == XF_PRECOND_ILUB || opts->kind == XF_PRECOND_SA_AMG ||
        opts->kind == XF_PRECOND_HM_AMG) {
        return XF_NOT_IMPLEMENTED;   ///< 未实现的族 ⇒ 不编造预算
    }
    if (opts->kind == XF_PRECOND_USER) {
        return XF_NOT_IMPLEMENTED;   ///< 用户族的内存由用户实现自报，事前模型不可知
    }

    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    (void)rowPtr;
    (void)colIdx;
    (void)valueKind;
    if (n <= 0) {
        return XF_BAD_PARAM;
    }
    if (opts->kind == XF_PRECOND_IC && symmetry != XF_MAT_SYMMETRIC) {
        return XF_LINALG_PRECOND_APPLIC;
    }

    int32_t fillCap = 0;
    if (opts->kind == XF_PRECOND_ILUK) {
        fillCap = opts->iluFill > 0 ? opts->iluFill : 0;
    } else if (opts->kind == XF_PRECOND_ILUT) {
        fillCap = opts->iluFill > 0 ? opts->iluFill : kDefaultIlutFill;
    }

    const MemPlan plan = PlanFor(opts->kind, n, nnz, fillCap);
    FillModel(plan, n, 1, model);   ///< 标量模型口径（estOnly = 1）
    return XF_OK;
}

/* ── vtable 登记 ─────────────────────────────────────────────────────────── */
XfStatus XfPrecond_RegisterVtable(const XfPrecondVtable* vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (vt->structSize != static_cast<int32_t>(sizeof(XfPrecondVtable))) {
        return XF_BAD_PARAM;
    }
    /* 契约版本门（与 structSize 构成**双版本门**，头注「末尾只追加」）：
     * 版本号与本层实现的契约版本不符（未来版本或更旧的版本）⇒ 拒绝登记，
     * 杜绝"调用方以为内核懂新槽、内核其实不认"的静默错配。 */
    if (vt->version != kVtableVersion) {
        return XF_BAD_PARAM;
    }
    if (vt->kind != XF_PRECOND_USER) {
        return XF_BAD_PARAM;   ///< 用户表的 kind 须为 XF_PRECOND_USER
    }
    if (vt->build == nullptr || vt->apply == nullptr) {
        return XF_BAD_PARAM;   ///< build / apply 为必填槽
    }
    const XfPrecondReleaseFn rel = vt->release;   ///< 释放槽（可空）

    /* 登记/替换：临界区内换表，临界区外释放旧实现（用户的 release 回调不得
       在本层持锁时执行——它可能回调本层其它入口而死锁）。*/
    XfPrecondReleaseFn oldRelease = nullptr;
    void* oldCtx = nullptr;
    bool had = false;
    {
        UserSlot& slot = UserRegistry();
        std::lock_guard<std::mutex> lock(slot.mtx);
        had = slot.ready;
        oldRelease = slot.release;
        oldCtx = slot.releaseCtx;
        slot.vt = *vt;
        slot.release = rel;        ///< 新表的释放钩子（下次替换时交还旧上下文）
        slot.releaseCtx = vt->ctx;
        slot.ready = true;
    }
    if (had && oldRelease != nullptr) {
        oldRelease(oldCtx);        ///< 替换 ⇒ 旧实现的私有上下文交还（恰好一次）
    }
    return XF_OK;
}

/* ── vtable 查询 ─────────────────────────────────────────────────────────── */
XfStatus XfPrecond_AskVtable(XfPrecondKind kind, const XfPrecondVtable** vt)
{
    if (vt == nullptr) {
        return XF_BAD_PARAM;
    }
    if (kind < XF_PRECOND_NONE || kind > XF_PRECOND_USER) {
        return XF_BAD_PARAM;
    }
    if (kind == XF_PRECOND_USER) {
        UserSlot& slot = UserRegistry();
        std::lock_guard<std::mutex> lock(slot.mtx);
        if (!slot.ready) {
            return XF_NOT_IMPLEMENTED;   ///< 该族未登记（MILD）
        }
        *vt = &slot.vt;
        return XF_OK;
    }
    *vt = BuiltinVtable(kind);
    return XF_OK;
}

}  // extern "C"
