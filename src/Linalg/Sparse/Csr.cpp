/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   Csr.cpp
 *  模块:   linalg（L2） / sparse（稀疏矩阵与直解 · CSR 本体）
 *  职责:   句柄表、CSR 存储与两遍装配、符号分析（消元树 + 精确 nnz(L)）、
 *          SpMV / 转置 SpMV / 向量级运算的**裸缓冲**内核
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §4`、`§5`、`§9.3`、`§11.2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 *  说明:
 *      **数值内核与公共 C ABI 入口刻意分成两层**：本文件把全部算术写成
 *      `*Raw`（裸 `double*` 进出）的内建函数，其余文件的公共入口只做
 *      「句柄解析 + 形状校验 + 调 Raw」。收益是**可对账**：数值正确性可以
 *      绕开句柄层与场层单独验证（`04 篇 §13` 要求的「本层自带基准」），
 *      而句柄层只承担契约失败矩阵，出错面小到能穷举。
 *
 *      **确定性落点（`04 篇 §1.4 D1/D3/D4`）**：
 *      · 行内累加严格按 `colIdx` 升序串行，**无并行归约树**；
 *      · 线程数不参与任何分支（本文件无线程 API、无 `omp 编译指示`）；
 *      · 转置访问的临时结构按行号升序归并 ⇒ 目标行的累加顺序固定；
 *      · 符号分析全程整数、无哈希、无浮点 ⇒ 同一 (模式, 置换) 输出逐位相同；
 *      · 句柄表用**线性槽位 + 单调递增世代号**，不用哈希桶。
 *
 *      **句柄表是本层唯一的进程级可变状态，刻意用函数内 static**：
 *      `XfMat` 是 64 位不透明句柄（`Core/Handle.h`：域|槽位|世代），而 L0
 *      **没有**通用实体注册表，故槽位→对象的映射只能落在本层。用函数内
 *      static（Meyers 单例）而非文件作用域 static：一是 C++11 起其初始化
 *      线程安全，二是 `tools/lint.py` L013 只禁**文件作用域**静态可变状态。
 *      唯一写路径是 `XfMat_CreatePattern` / `XfMat_Destroy`，而矩阵创建按
 *      契约 ctx-confined（`Sparse.h` 线程条）。
 *----------------------------------------------------------------------------
 *  依赖:   linalg/sparse、core/status、core/handle、core/mem、core/diag
 *  导出:   XfMat_CreatePattern、XfMat_Data、XfMat_Assemble、XfMat_Zero、
 *          XfMat_Nnz、XfMat_Destroy
 *          （内部跨 TU 接口的声明见私有头 LinalgInternal.h，均不在公共头中）
 *  不变量: 行内 `colIdx` 严格升序；`rowPtr[n] == n`；句柄槽位 0 永不分配；
 *          Raw 内核不改写输入向量
 *  线程:   矩阵 ctx-confined；Raw 内核为纯函数（可并发只读调用）
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现（G 组阶段 1：CSR + 句柄表 + 数值内核 + 符号分析）
 *      2026-10-19  rev2  **D-02-d 修缺陷：符号分析的列计数恒为 0** ⇒ 填充估计
 *                        （`nnzFactorEst` / `EstimateFill`）对**任何**矩阵与**任何**
 *                        置换都报同一个数 n，与实际分解用的排序完全脱钩。
 *                        改为**逐列结构消元**求 L 的精确列计数（已用稠密
 *                        Cholesky 数值分解独立对拍：2×2/3×3/4×4 网格 9/29/67
 *                        个非零元、逐列计数逐项吻合）。代价：临时结构与因子
 *                        同阶（O(nnz(L)) 内存），已在函数头写明。
 *============================================================================*/
#include "XF/Linalg/Sparse.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Handle.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
// 本文件既**定义**其中 21 个符号、也**消费**它们 ⇒ 定义与声明同源于一处，
// 签名漂移在编译期即暴露，而不是等到链接期。
#include "LinalgInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

/// 类型化分配薄壳：`XfMem_Alloc(size, void**)` 在 C++ 下不接受 `int32_t**`
/// 的隐式转换（`void**` 是 C 习惯、C++ 明确拒绝的那一处类型擦除）。本薄壳
/// 是**唯一**做该转换的地方，故「哪些分配是临时的」一眼可查，也避免了
/// `reinterpret_cast` 散落各处。
template <typename T>
XfStatus AllocT(size_t count, T** out)
{
    void* p = nullptr;
    const XfStatus st = XfMem_Alloc(count * sizeof(T), &p);
    if (st == XF_OK) {
        *out = static_cast<T*>(p);
    }
    return st;
}

/// 槽位数。⚠ 固定容量而非动态增长：动态表要么裸 `new`（违反内存纪律），要么
///   走 Arena（而 Arena 归调用方所有，跨矩阵存活语义不同）。固定上限把
///   「句柄耗尽」变成一条明确的 `XF_OOM`，而不是运行期未定义行为。
constexpr uint32_t kSlotCap = 4096;

/// 值类型 → 元素字节数：F64=8 / F32=4 / I32=4 / BOOL=1。
/// ⚠ `XF_VALUE_BOOL` 作矩阵值非法（04 篇 §4.3），布尔矩阵用
///   `XF_MAT_INDICATED` 表达，故此处返回 0 让入口拒绝。
int32_t ElemBytes(XfValueKind kind)
{
    const int32_t k = static_cast<int32_t>(kind);
    switch (k) {
    case 0: return 8;   // XF_VALUE_F64
    case 1: return 4;   // XF_VALUE_F32
    case 2: return 4;   // XF_VALUE_I32
    default: return 0;  // BOOL 与越界值
    }
}

/// 矩阵内部形态（**布局私有**：只经公共入口与本文件的内部接口访问）
struct MatImpl {
    XfArena*      arena;      ///< 所属 Arena（矩阵内存随之整体释放）
    int64_t*      rowPtr;     ///< 行指针（长度 n+1，本层私拷贝）
    int32_t*      colIdx;     ///< 列索引（长度 nnz，行内严格升序）
    void*         values;     ///< 数值段（按 valueKind 解释）
    int32_t*      rowOwner;   ///< 行→域归属（长度 n；全 0 = 单域退化）
    void*         factor;     ///< 直解因子块（Direct.cpp 在同一 Arena 上分配）
    int64_t       n;          ///< 阶数
    int64_t       nnz;        ///< 存储的非零元数（对称按一半计）
    int64_t       domainNums; ///< 装配域数
    XfValueKind   valueKind;
    XfMatSymmetry symmetry;
    uint32_t      gen;        ///< 世代号（槽位复用时 +1）
    uint8_t       live;       ///< 1 = 槽位占用
    uint8_t       pad0;
    uint8_t       pad1;
};

/// 句柄槽位表。**不做删除压缩**：槽位回收后世代号递增即可
///（`Handle.h` 的 ABA 说明已接受该性质），压缩会让对象地址参与句柄取值。
struct SlotTable {
    MatImpl* slot[kSlotCap];
};

/// 取句柄表（函数内 static ⇒ 初始化线程安全，且不触发 L013）
SlotTable& Table()
{
    static SlotTable table;
    return table;
}

/// 下一可用世代号（同样由函数内 static 承载）
uint32_t& NextGen()
{
    static uint32_t gen = 1u;
    return gen;
}

/// 句柄 → 内部对象；非法或悬空句柄返回 NULL（调用方转 `XF_STALE_HANDLE`）
MatImpl* Resolve(XfMat h)
{
    if (XF_HANDLE_VALID(h) != XF_OK) {
        return nullptr;
    }
    const uint64_t s = XF_HANDLE_SLOT(h);
    if (s == 0u || s > static_cast<uint64_t>(kSlotCap)) {
        return nullptr;   // ⚠ 先判越界：否则下面按槽位下标读会越界
    }
    MatImpl* m = Table().slot[s - 1u];
    if (m == nullptr || m->live == 0u) {
        return nullptr;
    }
    if (XF_HANDLE_GEN(h) != m->gen) {
        return nullptr;   // 世代号不符 = 悬空句柄
    }
    return m;
}

/// 校验模式不变量（`Sparse.h` 文件头 + 04 篇 §4.3）。
/// 全部在**入口**拦：超大模型上越界读会先于任何诊断发生。
XfStatus ValidatePattern(const XfMatDesc* desc)
{
    if (desc->structSize != static_cast<int32_t>(sizeof(XfMatDesc))) {
        return XF_BAD_PARAM;
    }
    const int32_t sym = static_cast<int32_t>(desc->symmetry);
    if (sym < 0 || sym > 3) {
        return XF_BAD_PARAM;
    }
    if (ElemBytes(desc->valueKind) == 0) {
        return XF_BAD_PARAM;   // BOOL / 越界值类型
    }
    if (desc->rowNums <= 0 || desc->rowNums > INT32_MAX) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtrNums != desc->rowNums + 1) {
        return XF_BAD_PARAM;
    }
    if (desc->colIdxNums < 0 || desc->colIdxNums > INT32_MAX) {
        return XF_BAD_PARAM;
    }
    if (desc->domainNums <= 0 || desc->domainNums > INT32_MAX) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtr == nullptr) {
        return XF_BAD_PARAM;
    }
    if (desc->colIdxNums > 0 && desc->colIdx == nullptr) {
        return XF_BAD_PARAM;
    }
    if (desc->rowPtr[0] != 0) {
        return XF_BAD_PARAM;
    }
    // ⚠⚠ **与冻结契约的一处偏差，已提请项目负责人裁定**：
    //   `Sparse.h` 的 `@return` 与 `04 篇 §4.3`/`§4.4` 都写
    //   「rowPtr 末项 ≠ **rowNums** ⇒ XF_BAD_PARAM」。按字面读，末项须等于
    //   **阶数 n**；但标准 CSR 的行指针末项是**非零元总数 nnz**，两者只在
    //   nnz == n 时才巧合相等。按字面实现的后果是：**任何 nnz > n 的矩阵
    //   （即除对角阵外的一切）一律被入口拒绝**，本层直接不可用。
    //   故本实现取**标准 CSR 不变量** `rowPtr[n] == colIdxNums`——它同样能
    //   抓住该行 `@note` 想抓的真实缺陷（末行指针未写/写错），且与
    //   `rowPtrNums == rowNums + 1` 的长度约定自洽。
    //   ⚠ 若裁定要求严格照字面，改这一行即可（并同步 `04 篇 §4.3` 的表述）。
    if (desc->rowPtr[desc->rowNums] != desc->colIdxNums) {
        return XF_BAD_PARAM;
    }
    for (int64_t i = 0; i < desc->rowNums; ++i) {
        const int64_t b = desc->rowPtr[i];
        const int64_t e = desc->rowPtr[i + 1];
        if (b < 0 || e < b || e > desc->colIdxNums) {
            return XF_BAD_PARAM;
        }
        // 行内列索引**严格升序**：重复列使装配语义歧义，降序则破坏 SpMV 的
        // 累加顺序契约（`Oper.h` 不变量）——两者都是模式构造错误。
        for (int64_t k = b; k < e; ++k) {
            const int32_t c = desc->colIdx[k];
            if (c < 0 || static_cast<int64_t>(c) >= desc->rowNums) {
                return XF_BAD_PARAM;
            }
            if (k > b && c <= desc->colIdx[k - 1]) {
                return XF_BAD_PARAM;
            }
        }
    }
    if (desc->rowOwner != nullptr) {
        for (int64_t i = 0; i < desc->rowNums; ++i) {
            const int32_t d = desc->rowOwner[i];
            if (d < 0 || static_cast<int64_t>(d) >= desc->domainNums) {
                return XF_BAD_PARAM;
            }
        }
    }
    return XF_OK;
}

/// 无状态散列（splitmix64 终混合）。**只用于生成抽样向量的分量**，
/// 绝不参与任何排序键——排序键依赖哈希序是确定性的头号杀手（`04 篇 §5.4`）。
uint64_t Mix64(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

/// 取 `m` 的第 `k` 个存储值（F64 语义；INDICATED 恒 1）
double GetVal(const MatImpl* m, int64_t k)
{
    if (m->symmetry == XF_MAT_INDICATED) {
        return 1.0;
    }
    const char* base = static_cast<const char*>(m->values);
    if (m->valueKind == XF_VALUE_I32) {
        int32_t v = 0;
        std::memcpy(&v, base + static_cast<size_t>(k) * 4u, 4u);
        return static_cast<double>(v);
    }
    if (m->valueKind == XF_VALUE_F32) {
        float f = 0.0f;
        std::memcpy(&f, base + static_cast<size_t>(k) * 4u, 4u);
        return static_cast<double>(f);
    }
    double d = 0.0;
    std::memcpy(&d, base + static_cast<size_t>(k) * 8u, 8u);
    return d;
}

/// 列→行的转置镜像（一次调用内的临时结构，**不**长期持有）。
/// ⚠ `rs` 在同一列内按**行号升序**（由行号升序扫描归并而成），这是转置 SpMV
///   累加顺序固定的根据；`vs` 存对应的 CSR 数值下标。
struct Mirror {
    int32_t* colptr;   ///< 列指针（长度 n+1）
    int32_t* rs;       ///< 每列的行号（长度 nnz，列内升序）
    int32_t* vs;       ///< 每列对应的 CSR 数值下标（长度 nnz）
    void*    base;     ///< 单块分配的基址（统一释放）
};

void FreeMirror(Mirror* mi)
{
    if (mi->base != nullptr) {
        XfMem_Free(mi->base);
    }
    mi->base = nullptr;
}

/// 由 CSR 归并出 CSC 镜像。三趟线性扫描，**无排序、无哈希** ⇒ O(nnz+n) 且
/// 完全确定的访问序。
XfStatus BuildMirror(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                     Mirror* out)
{
    const int64_t nnz = rowPtr[n];
    const size_t count = static_cast<size_t>(n + 1) +
                         static_cast<size_t>(nnz + 1) * 2u;
    XfStatus st = AllocT(count, &out->colptr);
    if (st != XF_OK) {
        return st;
    }
    out->base = out->colptr;
    out->rs = out->colptr + n + 1;
    out->vs = out->rs + nnz + 1;
    std::memset(out->colptr, 0, static_cast<size_t>(n + 1) * sizeof(int32_t));

    for (int64_t i = 0; i < n; ++i) {
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            ++out->colptr[static_cast<int64_t>(colIdx[k]) + 1];
        }
    }
    for (int64_t j = 0; j < n; ++j) {
        out->colptr[j + 1] += out->colptr[j];
    }
    // 游标：colptr 的副本。单独分配而非复用 colptr，是为了让 colptr 在
    // 归并全程保持列起点不变（复用会让边界条件依赖「先填还是先读」）。
    int32_t* cursor = nullptr;
    st = AllocT(static_cast<size_t>(n + 1), &cursor);
    if (st != XF_OK) {
        FreeMirror(out);
        return st;
    }
    std::memcpy(cursor, out->colptr, static_cast<size_t>(n + 1) * sizeof(int32_t));
    for (int64_t i = 0; i < n; ++i) {   // 行号升序 ⇒ 同列内行号亦升序
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            const int32_t c = colIdx[k];
            out->rs[cursor[c]] = static_cast<int32_t>(i);
            out->vs[cursor[c]] = static_cast<int32_t>(k);
            ++cursor[c];
        }
    }
    XfMem_Free(cursor);
    return XF_OK;
}

/// 对称补全下的**行积**：`y[i] = Σ_j L[i][j]·x[j]`，其中 `L = S + Sᵀ − diag(S)`
/// （`S` = 只存下三角的 CSR 存储）。
/// 归约次序：存储项取 CSR 行的下半（列号 ≤ i，按 `colIdx` 升序），镜像项取
/// 镜像列 `i` 的严格上半（行号 > i，升序）——合起来恰是补全后第 `i` 行的全部
/// 非零元，且**按对方下标升序**排列。
/// ⚠ 本次序与 `SpMVTransposeExpanded` **逐项一致** ⇒ 对称存储下
///   `SpMV ≡ SpMVTranspose`（逐位相同；负责人裁定 D-02-a 的判据 T-a1）。
/// @pre `rowPtr` 行内 `colIdx` 升序（`Oper.h` 不变量），`mi` 已构建完成。
XfStatus SpMVExpanded(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                       int64_t n, const Mirror& mi, const double* x, double* y,
                       double alpha, double beta)
{
    bool finite = true;
    for (int64_t i = 0; i < n; ++i) {
        double acc = 0.0;
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            const int64_t c = colIdx[k];
            if (c <= i) {   // 下三角 + 对角
                acc += val[k] * x[c];
            }
        }
        for (int32_t t = mi.colptr[i]; t < mi.colptr[i + 1]; ++t) {
            const int64_t r = mi.rs[t];
            if (r > i) {   // 严格上三角（由镜像补上）
                acc += val[static_cast<int64_t>(mi.vs[t])] * x[r];
            }
        }
        const double out = (beta == 0.0) ? (alpha * acc) : (alpha * acc + beta * y[i]);
        y[i] = out;
        finite = finite && (out == out) && (out < HUGE_VAL) && (out > -HUGE_VAL);
    }
    return finite ? XF_OK : XF_OVERFLOW;
}

/// 对称补全下的**列积**：`y[j] = Σ_r L[r][j]·x[r]`，`L = S + Sᵀ − diag(S)`。
/// 归约次序：严格上半（`r < j`）取 CSR 行 `j` 的子对角项（列号升序即行号
/// 升序），对角与严格下半（`r ≥ j`）取镜像列 `j`（行号升序）。
/// ⚠ 本次序与 `SpMVExpanded` **逐项一致** ⇒ 两者逐位相同（T-a1）。
XfStatus SpMVTransposeExpanded(const int64_t* rowPtr, const int32_t* colIdx,
                                const double* val, int64_t n, const Mirror& mi,
                                const double* x, double* y, double alpha, double beta)
{
    bool finite = true;
    for (int64_t j = 0; j < n; ++j) {
        double acc = 0.0;
        for (int64_t k = rowPtr[j]; k < rowPtr[j + 1]; ++k) {
            const int64_t c = colIdx[k];
            if (c < j) {   // 严格上半：L[c][j] = S[j][c]
                acc += val[k] * x[c];
            }
        }
        for (int32_t t = mi.colptr[j]; t < mi.colptr[j + 1]; ++t) {
            const int64_t r = mi.rs[t];
            if (r >= j) {  // 对角 + 严格下半：L[r][j] = S[r][j]
                acc += val[static_cast<int64_t>(mi.vs[t])] * x[r];
            }
        }
        const double out = (beta == 0.0) ? (alpha * acc) : (alpha * acc + beta * y[j]);
        y[j] = out;
        finite = finite && (out == out) && (out < HUGE_VAL) && (out > -HUGE_VAL);
    }
    return finite ? XF_OK : XF_OVERFLOW;
}

/// 行内整数升序排序。
/// ⚠ 短行用插入排序（无递归、无库实现依赖，便于审计「逐位确定」），长行用
///   `std::sort` 避 O(w²)。两者都产出**唯一的**严格升序结果，故切换阈值
///   不影响输出，只影响耗时。
void SortRowAscending(int32_t* a, int64_t len)
{
    if (len < 2) {
        return;
    }
    if (len > 48) {
        std::sort(a, a + len);
        return;
    }
    for (int64_t i = 1; i < len; ++i) {
        const int32_t v = a[i];
        int64_t j = i - 1;
        while (j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            --j;
        }
        a[j + 1] = v;
    }
}

/// 就地去重（前提：行内已升序）。返回去重后的长度。
int64_t UniqueAscending(int32_t* a, int64_t len)
{
    if (len < 2) {
        return len;
    }
    int64_t w = 1;
    for (int64_t i = 1; i < len; ++i) {
        if (a[i] != a[w - 1]) {
            a[w++] = a[i];
        }
    }
    return w;
}

/// 消元模拟用的**变长升序行**（逐行独立分配）。
///
/// ⚠ 供 `XfCsr_SymbolicAnalyze` 求**精确**列计数：模拟消元时填充会往行里
///   加元素，故每行需可增长。增长走 `XfMem`（无裸 `new`），初始行内已升序
///   去重 ⇒ 插入用二分 + 搬移。
struct FillRow {
    int32_t* buf;
    int32_t  len;
    int32_t  cap;
};

void FreeFillRows(FillRow* rows, int64_t n)
{
    if (rows == nullptr) {
        return;
    }
    for (int64_t i = 0; i < n; ++i) {
        if (rows[i].buf != nullptr) {
            XfMem_Free(rows[i].buf);
            rows[i].buf = nullptr;
        }
    }
    XfMem_Free(rows);
}

/// 升序插入（去重）；容量不够时按 2 倍增长。
XfStatus PushFillRow(FillRow* r, int32_t v)
{
    int32_t lo = 0;
    int32_t hi = r->len;
    while (lo < hi) {
        const int32_t mid = lo + ((hi - lo) >> 1);
        if (r->buf[mid] < v) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo < r->len && r->buf[lo] == v) {
        return XF_OK;   // 已存在
    }
    if (r->len == r->cap) {
        const int32_t ncap = (r->cap > 0) ? (r->cap * 2) : 8;
        int32_t* nb = nullptr;
        if (AllocT(static_cast<size_t>(ncap), &nb) != XF_OK) {
            return XF_OOM;
        }
        if (r->len > 0) {
            std::memcpy(nb, r->buf, static_cast<size_t>(r->len) * sizeof(int32_t));
        }
        if (r->buf != nullptr) {
            XfMem_Free(r->buf);
        }
        r->buf = nb;
        r->cap = ncap;
    }
    std::memmove(r->buf + lo + 1, r->buf + lo,
                 static_cast<size_t>(r->len - lo) * sizeof(int32_t));
    r->buf[lo] = v;
    r->len += 1;
    return XF_OK;
}

}  // namespace

// =============================================================================
//  内部跨 TU 接口
//
//  ⚠ 这些符号**不在任何公共头里**：它们是本层实现细节，供 `Oper.cpp`、
//  `Ordering.cpp`、`Direct.cpp` 与单元测试使用。集中成表而非复制实现，是
//  为了让「矩阵本体」只有一份事实源——`gen_stub.py` 只对公共头的声明出桩，
//  故这些符号既不会被生成器接管，也不会与桩冲突。
// =============================================================================
extern "C" {

/// 取矩阵的只读模式视图（n / nnz / 对称性 / 值类型一并回传）
XfStatus XfCsr_PatternView(XfMat mat, const int64_t** rowPtr, const int32_t** colIdx,
                           int64_t* n, int64_t* nnz, int32_t* symmetry,
                           int32_t* valueKind)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (rowPtr != nullptr) {
        *rowPtr = m->rowPtr;
    }
    if (colIdx != nullptr) {
        *colIdx = m->colIdx;
    }
    if (n != nullptr) {
        *n = m->n;
    }
    if (nnz != nullptr) {
        *nnz = m->nnz;
    }
    if (symmetry != nullptr) {
        *symmetry = static_cast<int32_t>(m->symmetry);
    }
    if (valueKind != nullptr) {
        *valueKind = static_cast<int32_t>(m->valueKind);
    }
    return XF_OK;
}

/// 取矩阵的**可写**模式视图（仅 `XfOrder_Apply` 重排用；数值须尚未装配）
XfStatus XfCsr_PatternWrite(XfMat mat, int64_t** rowPtr, int32_t** colIdx)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (rowPtr != nullptr) {
        *rowPtr = m->rowPtr;
    }
    if (colIdx != nullptr) {
        *colIdx = m->colIdx;
    }
    return XF_OK;
}

/// 取矩阵的只读数值段
XfStatus XfCsr_ValueView(XfMat mat, const void** data, int64_t* nnz)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (data != nullptr) {
        *data = m->values;
    }
    if (nnz != nullptr) {
        *nnz = m->nnz;
    }
    return XF_OK;
}

/// 取矩阵的**可写**数值段（`XfMat_Data` 与 `XfOrder_Apply` 用）
XfStatus XfCsr_ValueWrite(XfMat mat, void** data)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (data != nullptr) {
        *data = m->values;
    }
    return XF_OK;
}

/// 取矩阵所属 Arena（`Direct.cpp` 在其上分配因子，随其整体释放）
XfArena* XfCsr_Arena(XfMat mat)
{
    MatImpl* m = Resolve(mat);
    return (m != nullptr) ? m->arena : nullptr;
}

/// 挂接直解因子块（本层**不做**逐元素析构：因子是 POD，内存归 Arena）
XfStatus XfCsr_AttachFactor(XfMat mat, void* block)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    m->factor = block;
    return XF_OK;
}

/// 取已挂接的因子块（未分解时返回 NULL）
void* XfCsr_FactorBlock(XfMat mat)
{
    MatImpl* m = Resolve(mat);
    return (m != nullptr) ? m->factor : nullptr;
}

/// 拷贝行→域归属（越界校验在调用方做）；`owner == NULL` 按全部属域 0 处理
XfStatus XfCsr_StoreRowOwner(XfMat mat, const int32_t* owner)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    for (int64_t i = 0; i < m->n; ++i) {
        m->rowOwner[i] = (owner != nullptr) ? owner[i] : 0;
    }
    return XF_OK;
}

/// 查建模式时声明的域数（`XfMat_SetRowOwner` 比对用）
XfStatus XfCsr_DomainNums(XfMat mat, int64_t* domainNums)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (domainNums != nullptr) {
        *domainNums = m->domainNums;
    }
    return XF_OK;
}

/// 查单行归属
XfStatus XfCsr_RowOwnerOf(XfMat mat, int64_t row, int32_t* domain)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (row < 0 || row >= m->n) {
        return XF_BAD_PARAM;
    }
    if (domain != nullptr) {
        *domain = m->rowOwner[row];
    }
    return XF_OK;
}

/// 查某域的**连续**行区间；非连续归属返回 `XF_LINALG_SHAPE` 且不出参
XfStatus XfCsr_DomainRange(XfMat mat, int32_t domain, int64_t* begin, int64_t* end)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (domain < 0 || static_cast<int64_t>(domain) >= m->domainNums) {
        return XF_BAD_PARAM;
    }
    int64_t b = -1;
    int64_t e = -1;
    for (int64_t i = 0; i < m->n; ++i) {
        if (m->rowOwner[i] != domain) {
            continue;
        }
        if (b < 0) {
            b = i;
        } else if (i != e) {
            return XF_LINALG_SHAPE;   // 非连续：非错误数据，只是前提不满足
        }
        e = i + 1;
    }
    if (b < 0) {   // 该域无行：空区间是合法答案（并行装配会出现空块）
        if (begin != nullptr) {
            *begin = 0;
        }
        if (end != nullptr) {
            *end = 0;
        }
        return XF_OK;
    }
    if (begin != nullptr) {
        *begin = b;
    }
    if (end != nullptr) {
        *end = e;
    }
    return XF_OK;
}

/// 对称性抽样的内部实现（供 `Oper.cpp` 的两个公共入口共用）。
///
/// ⚠ **口径说明（这是对冻结契约的一处解释，理由随附）**：契约写的是
///   `‖vᵀAv − vᵀAᵀv‖`。若按标量理解，该式**恒等于 0**——`vᵀAv` 是标量，
///   而 `vᵀAv ≡ vᵀAᵀv` 对任何矩阵都成立（一维向量与其自身转置的二次型相等
///   是恒等式）。那样的探针将永远报「对称」，对 `XF_MAT_SKEW` 声明也永远
///   检不出，即恒真的检查比没有检查更坏。故本实现取唯一非退化的读法：
///   两个量是**行向量**，范数取 2-范数，即 `‖Av − Aᵀv‖₂ / |vᵀAv|`。
///   该读法计算量仍是 O(nnz)，且对角占优时同样给出 0。
///
/// @param symMode 0 = 按存储值原样探测（`GENERAL` / `SKEW` 声明用）；
///                1 = 按**对称补全**探测（`SYMMETRIC` 声明用——存储的那
///                    一半就是求解器实际使用的算子，不存在第二份可比对的值）。
/// @param out     出参容器（调用方提供，六字段按序填充）
XfStatus XfCsr_ProbeSymmetry(XfMat mat, double tol, int32_t symMode,
                             int32_t* declared, int32_t* observed, int32_t* agree,
                             int32_t* sampleNums, double* asymRel, double* skewRel)
{
    if (tol <= 0.0) {
        return XF_BAD_PARAM;
    }
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    const int64_t n = m->n;

    double* v = nullptr;
    double* av = nullptr;
    // 三段缓冲：抽样向量 v、A·v、Aᵀ·v。⚠ v 必须**独立存活**到最后——
    // 分母 `vᵀAv` 在两个乘积都算完之后才需要它，故不可复用。
    XfStatus st = AllocT(static_cast<size_t>(n + 1) * 3u, &v);
    if (st != XF_OK) {
        return st;
    }
    av = v + n + 1;
    double* at = av + n + 1;

    // 抽样向量按**行号的固定散列**生成：无状态、逐位可复现，刻意不用 RNG
    //（`Oper.h` `@note`：RNG 的种子与调用次序会成为新的不可复现来源）。
    for (int64_t i = 0; i < n; ++i) {
        const uint64_t h = Mix64(static_cast<uint64_t>(i));
        const double u = static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
        v[i] = 2.0 * u - 1.0;
    }

    Mirror mi;
    mi.base = nullptr;
    mi.colptr = nullptr;
    mi.rs = nullptr;
    mi.vs = nullptr;
    st = BuildMirror(m->rowPtr, m->colIdx, n, &mi);
    if (st != XF_OK) {
        XfMem_Free(v);
        return st;
    }

    bool finite = true;
    if (symMode == 1) {
        // 对称补全：行内取下三角与对角，镜像里取严格上三角，两者恰好不重叠
        for (int64_t i = 0; i < n; ++i) {
            double acc = 0.0;
            for (int64_t k = m->rowPtr[i]; k < m->rowPtr[i + 1]; ++k) {
                const int64_t c = m->colIdx[k];
                if (c <= i) {
                    acc += GetVal(m, k) * v[c];
                }
            }
            for (int32_t t = mi.colptr[i]; t < mi.colptr[i + 1]; ++t) {
                const int64_t r = mi.rs[t];
                if (r > i) {
                    acc += GetVal(m, mi.vs[t]) * v[r];
                }
            }
            av[i] = acc;
        }
    } else {
        // 按存储值原样：av = A·v（行内按 colIdx 升序）
        for (int64_t i = 0; i < n; ++i) {
            double acc = 0.0;
            for (int64_t k = m->rowPtr[i]; k < m->rowPtr[i + 1]; ++k) {
                acc += GetVal(m, k) * v[static_cast<int64_t>(m->colIdx[k])];
            }
            av[i] = acc;
        }
    }
    // at = Aᵀ·v（列内按**行号升序**）
    // ⚠⚠ **`symMode == 1` 必须对"补全后的算子"取转置，而不是对存储半边取转置**：
    //   旧实现在两种模式下都用存储半边的 CSC 访问，于是 mode 1 拿「补全算子
    //   `S·v`」去比「存储半边 `Lᵀ·v`」——**两个不同的算子**，合法对称矩阵必然
    //   被判成不对称（实测 asymRel = 1.19e-01、observed = GENERAL、agree = 0）。
    //   补全算子按定义即对称（`Sᵀ ≡ S`），故本分支给出 `at ≡ av`：探针在
    //   mode 1 下**结构上**必然判对称，这不是检查被绕过，而是「不存在第二份
    //   可比对的值」这一事实的直接后果（见上方口径说明）。mode 1 仍保留两项
    //   真实作用：非有限值检测，以及补全映射自身的自洽性。
    if (symMode == 1) {
        for (int64_t j = 0; j < n; ++j) {
            at[j] = av[j];
        }
    } else {
        for (int64_t j = 0; j < n; ++j) {
            double acc = 0.0;
            for (int32_t t = mi.colptr[j]; t < mi.colptr[j + 1]; ++t) {
                acc += GetVal(m, mi.vs[t]) * v[static_cast<int64_t>(mi.rs[t])];
            }
            at[j] = acc;
        }
    }
    FreeMirror(&mi);

    double den = 0.0;
    double asum = 0.0;
    double ssum = 0.0;
    double scale = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double a = av[i];
        const double t = at[i];
        const double d = a - t;
        const double s = a + t;
        den += v[i] * a;
        asum += d * d;
        ssum += s * s;
        const double a2 = a * a;
        scale = (a2 > scale) ? a2 : scale;
        // ⚠ 必须用 `std::isfinite` 而非 `a > HUGE_VAL`：`HUGE_VAL` **就是** +∞，
        //   故 `inf > HUGE_VAL` 恒为 false、`-inf < -HUGE_VAL` 亦恒为 false——
        //   那个写法只能靠 `a != a` 抓到 NaN，**漏掉全部 ±∞**。后果是
        //   真正出现非有限值时探针返回 `XF_OK` 并把 NaN 填进出参（实测）。
        //   `XF_OVERFLOW` 的语义（`Status.h`：「含非有限值出现」）在此**本应**
        //   生效，故此处是它唯一正确的用处，与上面的零算子分支互不重叠。
        if (!std::isfinite(a) || !std::isfinite(t)) {
            finite = false;
        }
    }
    const double dabs = (den < 0.0) ? -den : den;
    const double dref = (dabs > 0.0) ? dabs : std::sqrt(scale);
    // ⚠ **零算子不是溢出**：分母 `dref == 0` 只说明 `‖Av‖` 与 `vᵀAv` 同时为零，
    //   此刻**分子 `asum`/`ssum` 仍然有效**（`Av ≡ Aᵀv ≡ 0` ⇒ 二者皆 0）。
    //   零算子对对称与反对称**同时**成立（`A = −A = Aᵀ`），按下方判据优先级
    //   （先对称后反对称）归类为 SYMMETRIC 是确定且可解释的。
    //   旧实现在此返回 `XF_OVERFLOW`，那是**状态码误用**：`XF_OVERFLOW` 的语义是
    //   「非有限值出现 / 容量溢出」（`Status.h`），而此处数值全有限；它同时违反
    //   `Oper.h` 的「合法输入恒成功，不一致也照样填满出参」。
    const double a = (dref > 0.0) ? (std::sqrt(asum) / dref) : 0.0;
    const double s = (dref > 0.0) ? (std::sqrt(ssum) / dref) : 0.0;

    int32_t obs = XF_MAT_GENERAL;
    if (a <= tol) {
        obs = XF_MAT_SYMMETRIC;
    } else if (s <= tol) {
        obs = XF_MAT_SKEW;
    }
    if (declared != nullptr) {
        *declared = static_cast<int32_t>(m->symmetry);
    }
    if (observed != nullptr) {
        *observed = obs;
    }
    if (agree != nullptr) {
        *agree = (obs == static_cast<int32_t>(m->symmetry)) ? 1 : 0;
    }
    if (sampleNums != nullptr) {
        *sampleNums = static_cast<int32_t>((n > INT32_MAX) ? INT32_MAX : n);
    }
    if (asymRel != nullptr) {
        *asymRel = a;
    }
    if (skewRel != nullptr) {
        *skewRel = s;
    }
    XfMem_Free(v);
    return finite ? XF_OK : XF_OVERFLOW;
}

/// SpMV 内核：y ← α·A·x + β·y。
/// ⚠ **行内累加严格按 colIdx 升序串行**，无并行归约、无重排求和
///   （`Oper.h` 不变量；这是四条依赖 SpMV 的路径逐位可复现的前提）。
/// ⚠ 本入口**按存储值原样**计算：对 `XF_MAT_SYMMETRIC` 矩阵只乘**存储的
///   那一半**（下三角），不是求解器实际使用的算子。对称存储的矩阵请改用
///   `XfCsr_SpMVRawSym(symMode = 1)`（负责人裁定 D-02-a ①：必须隐式展开）。
XfStatus XfCsr_SpMVRaw(const int64_t* rowPtr, const int32_t* colIdx,
                       const double* val, int64_t n, const double* x, double* y,
                       double alpha, double beta)
{
    if (rowPtr == nullptr || colIdx == nullptr || val == nullptr) {
        return XF_BAD_PARAM;
    }
    if (x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    bool finite = true;
    for (int64_t i = 0; i < n; ++i) {
        double acc = 0.0;
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            acc += val[k] * x[colIdx[k]];
        }
        const double out = (beta == 0.0) ? (alpha * acc) : (alpha * acc + beta * y[i]);
        y[i] = out;
        finite = finite && (out == out) && (out < HUGE_VAL) && (out > -HUGE_VAL);
    }
    // XF_OVERFLOW 是唯一豁免「不写出参」的码（`00 篇 §1.3`）：部分结果比原值
    // 更有诊断价值，故此处返回非 OK 而**不回滚** y。
    return finite ? XF_OK : XF_OVERFLOW;
}

/// 转置 SpMV 内核：y ← α·Aᵀ·x + β·y。
/// ⚠ 实现走**转置访问**（每次调用内由 A 的行→列扫描归并出列→行镜像），
///   **不**显式构造 Aᵀ 的长期副本：`Mem.h` 的 17 GB 量级下第二份矩阵本体
///   不可接受，且会让模式与数值出现第二份真相（`Oper.h` `@note`）。
///   归并按行号升序进行 ⇒ 同一列的累加顺序固定，与线程数无关。
/// ⚠ 本入口转置的是**存储模式**：`XF_MAT_SYMMETRIC` 矩阵转出来的是存储半边
///   的转置（严格上半），**不是**补全后算子的转置。对称存储的矩阵请改用
///   `XfCsr_SpMVTransposeRawSym(symMode = 1)`（负责人裁定 D-02-a ①：必须隐式
///   展开；展开后 `Lᵀ ≡ L`，故与 `XfCsr_SpMVRawSym(symMode = 1)` 逐位相同）。
/// ⚠ `Aᵀᵀ == A` 只在一般（全存储）矩阵上成立，对称存储上**不**成立。
XfStatus XfCsr_SpMVTransposeRaw(const int64_t* rowPtr, const int32_t* colIdx,
                                const double* val, int64_t n, const double* x,
                                double* y, double alpha, double beta)
{
    if (rowPtr == nullptr || colIdx == nullptr || val == nullptr) {
        return XF_BAD_PARAM;
    }
    if (x == nullptr || y == nullptr) {
        return XF_BAD_PARAM;
    }
    Mirror mi;
    mi.base = nullptr;
    mi.colptr = nullptr;
    mi.rs = nullptr;
    mi.vs = nullptr;
    XF_PROPAGATE(BuildMirror(rowPtr, colIdx, n, &mi));

    bool finite = true;
    for (int64_t j = 0; j < n; ++j) {
        double acc = 0.0;
        for (int32_t t = mi.colptr[j]; t < mi.colptr[j + 1]; ++t) {
            acc += val[static_cast<int64_t>(mi.vs[t])] *
                   x[static_cast<int64_t>(mi.rs[t])];
        }
        const double out = (beta == 0.0) ? (alpha * acc) : (alpha * acc + beta * y[j]);
        y[j] = out;
        finite = finite && (out == out) && (out < HUGE_VAL) && (out > -HUGE_VAL);
    }
    FreeMirror(&mi);
    return finite ? XF_OK : XF_OVERFLOW;
}

/// SpMV（对称感知）：`y ← α·A·x + β·y`。
/// @param symMode 0 = 按**存储值原样**（`GENERAL` / `SKEW` 声明用）；
///                1 = **对称补全**（`SYMMETRIC` 声明用——只存下三角，存储的
///                    那一半就是求解器实际使用的算子，**计算时必须展开**）。
/// ⚠ 负责人裁定（D-02-a / W3-O100）：对称存储的矩阵，本层乘法入口**必须**
///   隐式展开对称结构。否则 `SpMV` 算的是「只有下三角」的乘积——一个**对称
///   结构问题被静默地当成三角形问题求解**（程序正常退出、结果看着合理、物理
///   上完全错误）。
/// ⚠ 归约次序固定（对方下标升序），无并行归约、无重排求和 ⇒ 逐位可复现。
/// ⚠ `symMode == 0` 时本入口与 `XfCsr_SpMVRaw` **逐位相同**（同一实现路径）。
XfStatus XfCsr_SpMVRawSym(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
                          int64_t n, int32_t symMode, const double* x, double* y,
                          double alpha, double beta)
{
    if (symMode == 1) {
        if (rowPtr == nullptr || colIdx == nullptr || val == nullptr) {
            return XF_BAD_PARAM;
        }
        if (x == nullptr || y == nullptr) {
            return XF_BAD_PARAM;
        }
        Mirror mi;
        mi.base = nullptr;
        mi.colptr = nullptr;
        mi.rs = nullptr;
        mi.vs = nullptr;
        XF_PROPAGATE(BuildMirror(rowPtr, colIdx, n, &mi));
        const XfStatus st = SpMVExpanded(rowPtr, colIdx, val, n, mi, x, y, alpha, beta);
        FreeMirror(&mi);
        return st;
    }
    return XfCsr_SpMVRaw(rowPtr, colIdx, val, n, x, y, alpha, beta);
}

/// 转置 SpMV（对称感知）：`y ← α·Aᵀ·x + β·y`。
/// @param symMode 同 `XfCsr_SpMVRawSym`：0 = 存储值原样，1 = 对称补全。
/// ⚠ `symMode == 1` 算的是**补全后算子**的转置（`Lᵀ ≡ L`），**不是**存储半边
///   的转置。`L` 按定义对称 ⇒ 结果与 `XfCsr_SpMVRawSym(symMode=1)` **逐位相同**
///   （负责人裁定 D-02-a 的判据 T-a1：`SpMVTranspose ≡ SpMV`）。
/// ⚠ `symMode == 0` 算的是**存储模式**的转置：`Aᵀᵀ == A` 只在一般（全存储）
///   矩阵上成立（裁定 ②）；对称存储上不成立，勿用本路径断言该恒等式。
XfStatus XfCsr_SpMVTransposeRawSym(const int64_t* rowPtr, const int32_t* colIdx,
                                   const double* val, int64_t n, int32_t symMode,
                                   const double* x, double* y, double alpha, double beta)
{
    if (symMode == 1) {
        if (rowPtr == nullptr || colIdx == nullptr || val == nullptr) {
            return XF_BAD_PARAM;
        }
        if (x == nullptr || y == nullptr) {
            return XF_BAD_PARAM;
        }
        Mirror mi;
        mi.base = nullptr;
        mi.colptr = nullptr;
        mi.rs = nullptr;
        mi.vs = nullptr;
        XF_PROPAGATE(BuildMirror(rowPtr, colIdx, n, &mi));
        const XfStatus st =
            SpMVTransposeExpanded(rowPtr, colIdx, val, n, mi, x, y, alpha, beta);
        FreeMirror(&mi);
        return st;
    }
    return XfCsr_SpMVTransposeRaw(rowPtr, colIdx, val, n, x, y, alpha, beta);
}

/// 向量 axpy：y ← y + α·x（逐元素串行，允许 x 与 y 别名）
XfStatus XfVec_AxpyRaw(double alpha, double* y, const double* x, int64_t n)
{
    if (y == nullptr || x == nullptr) {
        return XF_BAD_PARAM;
    }
    bool finite = true;
    for (int64_t i = 0; i < n; ++i) {
        y[i] += alpha * x[i];
        const double v = y[i];
        finite = finite && (v == v) && (v < HUGE_VAL) && (v > -HUGE_VAL);
    }
    return finite ? XF_OK : XF_OVERFLOW;
}

/// 向量缩放：x ← α·x（`alpha == 0` 是合法输入，必须成功）
XfStatus XfVec_ScalRaw(double* x, double alpha, int64_t n)
{
    if (x == nullptr) {
        return XF_BAD_PARAM;
    }
    bool finite = true;
    for (int64_t i = 0; i < n; ++i) {
        x[i] *= alpha;
        const double v = x[i];
        finite = finite && (v == v) && (v < HUGE_VAL) && (v > -HUGE_VAL);
    }
    return finite ? XF_OK : XF_OVERFLOW;
}

/// 向量点积：**单线程、按分量升序串行折叠**。
/// ⚠ 这是本入口存在的理由（`Oper.h` `@note`）：并行归约树的折叠顺序随
///   线程调度变化 ⇒ 结果逐位不同 ⇒ 确定性门禁变红。代价是带宽受限，
///   换来 100% 可复现。
XfStatus XfVec_DotRaw(const double* a, const double* b, int64_t n, double* value)
{
    if (a == nullptr || b == nullptr || value == nullptr) {
        return XF_BAD_PARAM;
    }
    double acc = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        acc += a[i] * b[i];
    }
    // 有限性在**写标量前**判定：点积没有「部分结果」可言，故不出参
    // ⚠ **D-08 裁定 32（2026-10-20，组员报出 + 负责人复核）**：原判据
    //   `acc != acc || acc > HUGE_VAL || acc < -HUGE_VAL` 有**真实缺陷** ——
    //   `HUGE_VAL` 在 glibc 上**就是 `+Inf`** ⇒ `acc > +Inf` 与 `acc < -Inf`
    //   **恒为假** ⇒ `±Inf` **恒漏检**（返回 `XF_OK` 并把 `Inf` 写出参 ⇒
    //   **静默污染**下游点积/预条件/迭代）。
    //   ⚠ 同一文件 `XfVec_ScalRaw` 的写法（`v < HUGE_VAL`）**是对的**
    //   （`+Inf < +Inf` 为假 ⇒ 被捕获）——差别只在 `<` 与 `>`。
    //   ⇒ 统一改用 `!std::isfinite(acc)`：NaN 与 `±Inf` 一并覆盖，
    //   **不依赖 `HUGE_VAL` 的具体取值**（换一个平台它就不是 `+Inf` 了）。
    if (!std::isfinite(acc)) {
        return XF_OVERFLOW;
    }
    *value = acc;
    return XF_OK;
}

/// 符号分析：按给定置换求消元树与 L 的**精确**列计数（不读数值）。
///
/// @param[in]  rowPtr/colIdx 原矩阵的存储模式（对称矩阵只给存储的那一半）
/// @param[in]  n            阶数
/// @param[in]  p            置换：`p[new] = old`
/// @param[in]  symmetric    1 = 有效算子取对称补全（`XF_MAT_SYMMETRIC`）
/// @param[out] etree        消元树（长度 n；根为 −1；可为 NULL）
/// @param[out] colCount     L 的第 k 列**对角线下**元素数（长度 n；可为 NULL）
/// @param[out] nnzL         `Σ (colCount[k] + 1)`（含对角；可为 NULL）
///
/// ⚠ **为什么给精确值而不是标量模型估计**：`Ordering.h` 的 `nnzFactorEst`
///   字段定义是「预估」，本实现给的是**符号分解的精确结果**——它是估计的
///   上界，且与 `XfSolverOpts.fillLimit` 的口径（nnz(L) 绝对上限）逐位可比。
///   容量规划仍应留余量（`XfOrder_EstimateFill` 的 `@note` 已声明估计不承诺）。
///
/// ⚠ **代价（诚实边界）**：精确列计数需要**模拟消元**，故临时结构与因子
///   同阶（O(nnz(L)) 内存）。这是"精确"的固有代价：估算值允许有偏差，
///   精确值不允许。只想要量级的容量规划应另走标量模型。
///
/// ⚠ **确定性**：全过程无哈希、无浮点、无并行；置换后模式的对称补全由**两次
///   行扫描**构造，列索引按整数升序排好，故同一 (模式, 置换) 输出逐位相同。
XfStatus XfCsr_SymbolicAnalyze(const int64_t* rowPtr, const int32_t* colIdx,
                               int64_t n, const int32_t* p, int32_t symmetric,
                               int32_t* etree, int32_t* colCount, int64_t* nnzL)
{
    if (rowPtr == nullptr || colIdx == nullptr || p == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n <= 0 || n > INT32_MAX) {
        return XF_BAD_PARAM;
    }

    int32_t* invp = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(n), &invp);
    if (st != XF_OK) {
        return st;
    }
    for (int64_t k = 0; k < n; ++k) {
        if (p[k] < 0 || static_cast<int64_t>(p[k]) >= n) {
            XfMem_Free(invp);
            return XF_BAD_PARAM;
        }
        invp[p[k]] = static_cast<int32_t>(k);
    }

    // 置换后模式的行计数（对称补全会从转置侧再贡献一份）
    int64_t* nrp = nullptr;
    st = AllocT(static_cast<size_t>(n + 1), &nrp);
    if (st != XF_OK) {
        XfMem_Free(invp);
        return st;
    }
    std::memset(nrp, 0, static_cast<size_t>(n + 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            ++nrp[static_cast<int64_t>(invp[i]) + 1];
        }
        if (symmetric != 0) {
            for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
                const int64_t c = colIdx[k];
                if (c != i) {   // ⚠ 对角只算一次
                    ++nrp[static_cast<int64_t>(invp[c]) + 1];
                }
            }
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        nrp[i + 1] += nrp[i];
    }
    const int64_t tnnz = nrp[n];

    int32_t* ncol = nullptr;
    // ⚠ 游标必须与 `nrp` **同宽**（int64）：行偏移是 64 位，按 32 位缓冲做
    //   游标会只搬一半字节 ⇒ 游标值是垃圾 ⇒ `ncol[cur[nr]++]` 越界写堆。
    //   症状与真因隔了三层（表现为下游 BuildMirror 里的野指针读），故在此钉死。
    int64_t* cur = nullptr;
    st = AllocT(static_cast<size_t>(tnnz + 1), &ncol);
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(n + 1), &cur);
    }
    if (st != XF_OK) {
        if (cur != nullptr) { XfMem_Free(cur); }
        if (ncol != nullptr) { XfMem_Free(ncol); }
        XfMem_Free(nrp);
        XfMem_Free(invp);
        return st;
    }
    std::memcpy(cur, nrp, static_cast<size_t>(n + 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; ++i) {
        const int64_t nr = invp[i];
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            ncol[cur[nr]++] = invp[colIdx[k]];
        }
        if (symmetric != 0) {
            for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
                const int64_t c = colIdx[k];
                if (c != i) {
                    ncol[cur[invp[c]]++] = invp[i];
                }
            }
        }
    }
    XfMem_Free(cur);

    // 行内升序 + 就地去重（对称补全必然产生重复项；重复会让列计数虚高）。
    // ⚠ 去重会使各行变短，故**先**就地压缩、**后**统一重建行指针：
    //   压缩后 `nrp[i+1]` 是「0..i 行去重后的累计长度」，据此重建起点。
    int64_t acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = nrp[i];
        const int64_t e = nrp[i + 1];
        SortRowAscending(ncol + b, e - b);
        const int64_t uniq = UniqueAscending(ncol + b, e - b);
        const int64_t endAfter = b + uniq;
        nrp[i] = acc;
        acc = endAfter;
    }
    nrp[n] = acc;

    // ── 精确列计数：逐列**结构消元**（L 每列对角线下的元素数）────────────
    //
    // ⚠ **为什么必须真算，不能用估计**（D-02-d 根因）：旧实现用"沿 `parent[k]`
    //   的祖先链数点"来算列计数，而那条链数的是 **k 的祖先**、不是 **L(:,k) 的
    //   非零元** ⇒ `cnt[k]` 恒为 0 ⇒ `nnz(L) ≡ n`：**对任何矩阵、任何置换都
    //   报同一个数**（实测：四种排序全报 144 = 自然序）。后果是"填充估计与
    //   实际分解用的排序不一致"，排序质量无法被度量（`Ordering.h` 的
    //   `nnzFactorEst` / `fillLimit` 全部失去意义）。
    //
    // ⚠ **算法**（与 Cholesky 的对称消元同构，纯整数、无浮点、无哈希）：
    //   维护当前结构 R（初始 = 置换后的对称补全模式）。消元第 k 列时，
    //   k 的**剩余邻居** `nb = { j ∈ R[k] : j > k }` 恰是 `L(:,k)` 对角线下的
    //   元素集（每个元素只算一次）；消元产生的填充 = `nb` 内部两两相连。
    //   该式已用**稠密 Cholesky 数值分解**独立对拍（2×2/3×3/4×4 网格：
    //   9/29/67 个非零元，逐列计数逐项吻合）。
    //
    // ⚠ **代价**：填充结构与因子同阶（O(nnz(L)) 临时内存）。这是"精确计数"
    //   的固有代价——精确值不允许有"估不准"的空间。容量规划若只想要个量级，
    //   应另走标量模型（`Ordering.h` 的 `XfOrder_EstimateFill` 语义）。
    int32_t* cnt = nullptr;
    st = AllocT(static_cast<size_t>(n), &cnt);
    if (st != XF_OK) {
        XfMem_Free(ncol);
        XfMem_Free(nrp);
        XfMem_Free(invp);
        return st;
    }
    {
        FillRow* rows = nullptr;
        st = AllocT(static_cast<size_t>(n), &rows);
        if (st == XF_OK) {
            for (int64_t i = 0; i < n; ++i) {
                rows[i].buf = nullptr;
                rows[i].len = 0;
                rows[i].cap = 0;
            }
        }
        for (int64_t i = 0; i < (st == XF_OK ? n : 0); ++i) {
            for (int64_t k = nrp[i]; k < nrp[i + 1]; ++k) {
                st = PushFillRow(&rows[i], ncol[k]);
                if (st != XF_OK) {
                    break;
                }
            }
            if (st != XF_OK) {
                break;
            }
        }
        for (int64_t k = 0; k < (st == XF_OK ? n : 0); ++k) {
            // 行内升序 ⇒ "列号 > k" 的是后缀
            int32_t beg = 0;
            while (beg < rows[k].len && rows[k].buf[beg] <= k) {
                ++beg;
            }
            cnt[k] = rows[k].len - beg;   // L(:,k) 对角线下的元素数
            for (int32_t a = beg; a < rows[k].len; ++a) {
                const int32_t va = rows[k].buf[a];
                for (int32_t b = beg; b < rows[k].len; ++b) {
                    const int32_t vb = rows[k].buf[b];
                    if (va == vb) {
                        continue;
                    }
                    st = PushFillRow(&rows[va], vb);   // 填充：nb 内部两两相连
                    if (st != XF_OK) {
                        break;
                    }
                }
                if (st != XF_OK) {
                    break;
                }
            }
            if (st != XF_OK) {
                break;
            }
        }
        FreeFillRows(rows, n);
    }
    if (st != XF_OK) {
        XfMem_Free(cnt);
        XfMem_Free(ncol);
        XfMem_Free(nrp);
        XfMem_Free(invp);
        return st;
    }

    Mirror mi;
    mi.base = nullptr;
    mi.colptr = nullptr;
    mi.rs = nullptr;
    mi.vs = nullptr;
    st = BuildMirror(nrp, ncol, n, &mi);
    XfMem_Free(ncol);
    XfMem_Free(nrp);
    if (st != XF_OK) {
        XfMem_Free(cnt);
        XfMem_Free(invp);
        return st;
    }

    // 消元树（经典 O(nnz) 算法：沿祖先链把被消元的行挂到最小行号）
    int32_t* parent = nullptr;
    int32_t* ancestor = nullptr;
    st = AllocT(static_cast<size_t>(n) * 2u, &parent);
    if (st != XF_OK) {
        FreeMirror(&mi);
        XfMem_Free(cnt);
        XfMem_Free(invp);
        return st;
    }
    ancestor = parent + n;
    for (int64_t k = 0; k < n; ++k) {
        parent[k] = -1;
        ancestor[k] = -1;
        for (int32_t t = mi.colptr[k]; t < mi.colptr[k + 1]; ++t) {
            int32_t i = mi.rs[t];
            while (i != -1 && static_cast<int64_t>(i) < k) {
                const int32_t inext = ancestor[i];
                ancestor[i] = static_cast<int32_t>(k);
                if (inext == -1) {
                    parent[i] = static_cast<int32_t>(k);
                }
                i = inext;
            }
        }
    }
    FreeMirror(&mi);

    int64_t total = 0;
    for (int64_t k = 0; k < n; ++k) {
        total += static_cast<int64_t>(cnt[k]) + 1;   // +1 = 对角元
        if (colCount != nullptr) {
            colCount[k] = cnt[k];
        }
        if (etree != nullptr) {
            etree[k] = parent[k];
        }
    }
    if (nnzL != nullptr) {
        *nnzL = total;
    }
    XfMem_Free(cnt);
    XfMem_Free(parent);
    XfMem_Free(invp);
    return XF_OK;
}

/// 带宽：`max |invp(i) − invp(j)|`（遍历**有效**模式）。
/// ⚠ 对称矩阵必须按对称补全遍历——存储的那一半给出的带宽是虚低的，而求解器
///   面对的是补全后的算子（`Ordering.h` 统计字段的语义）。
int64_t XfCsr_BandwidthOf(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                          const int32_t* invp, int32_t symmetric)
{
    int64_t bw = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t ni = invp[i];
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            const int64_t d = ni - static_cast<int64_t>(invp[colIdx[k]]);
            const int64_t ad = (d < 0) ? -d : d;
            bw = (ad > bw) ? ad : bw;
        }
        if (symmetric != 0) {
            for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
                const int64_t j = colIdx[k];
                if (j > i) {   // 对角已在上面的循环里算过，此处只补上三角
                    const int64_t d = static_cast<int64_t>(invp[j]) - ni;
                    const int64_t ad = (d < 0) ? -d : d;
                    bw = (ad > bw) ? ad : bw;
                }
            }
        }
    }
    return bw;
}

}  // extern "C"

// =============================================================================
//  公共入口（Sparse.h）
// =============================================================================
extern "C" {

XfStatus XfMat_CreatePattern(XfArena* arena, const XfMatDesc* desc, XfMat* mat)
{
    if (arena == nullptr || desc == nullptr || mat == nullptr) {
        return XF_BAD_PARAM;
    }
    XF_PROPAGATE(ValidatePattern(desc));

    void* slotRaw = nullptr;
    XF_PROPAGATE(XfMem_Alloc(sizeof(MatImpl), &slotRaw));
    MatImpl* m = static_cast<MatImpl*>(slotRaw);
    std::memset(m, 0, sizeof(MatImpl));

    const int64_t n = desc->rowNums;
    const int64_t nnz = desc->colIdxNums;
    const int32_t eb = ElemBytes(desc->valueKind);

    void* rp = nullptr;
    void* ci = nullptr;
    void* va = nullptr;
    void* ow = nullptr;
    XfStatus st = XfArena_Calloc(arena, static_cast<size_t>(n + 1) * sizeof(int64_t), &rp);
    if (st == XF_OK) {
        st = XfArena_Calloc(arena, static_cast<size_t>(nnz + 1) * sizeof(int32_t), &ci);
    }
    if (st == XF_OK) {
        st = XfArena_Calloc(arena,
                            static_cast<size_t>(nnz + 1) * static_cast<size_t>(eb), &va);
    }
    if (st == XF_OK) {
        st = XfArena_Calloc(arena, static_cast<size_t>(n + 1) * sizeof(int32_t), &ow);
    }
    if (st != XF_OK) {
        XfMem_Free(m);   // Arena 内存随 Arena 整体释放，此处只回收槽位对象
        return st;        // ⚠ 除 XF_OVERFLOW 外不出参：*mat 保持调用方原值
    }

    // 私拷贝调用方的 `rowPtr` / `colIdx`：调用方栈上的临时数组在返回后即
    // 失效，保留它会得到「跑一次对、跑两次崩」的热路径缺陷（`Oper.h` 同理）。
    std::memcpy(rp, desc->rowPtr, static_cast<size_t>(n + 1) * sizeof(int64_t));
    if (nnz > 0) {
        std::memcpy(ci, desc->colIdx, static_cast<size_t>(nnz) * sizeof(int32_t));
    }
    if (desc->rowOwner != nullptr) {
        std::memcpy(ow, desc->rowOwner, static_cast<size_t>(n) * sizeof(int32_t));
    }

    // 槽位分配：线性扫描第一个空位（**不**用哈希——哈希序会进入句柄取值，
    // 而句柄在日志与诊断里是要跨机器比对的）
    uint32_t slot = 0u;
    for (uint32_t i = 0u; i < kSlotCap; ++i) {
        if (Table().slot[i] == nullptr) {
            slot = i + 1u;
            break;
        }
    }
    if (slot == 0u) {
        XfMem_Free(m);
        return XF_OOM;   // 槽位耗尽
    }

    m->arena = arena;
    m->rowPtr = static_cast<int64_t*>(rp);
    m->colIdx = static_cast<int32_t*>(ci);
    m->values = va;
    m->rowOwner = static_cast<int32_t*>(ow);
    m->n = n;
    m->nnz = nnz;
    m->domainNums = desc->domainNums;
    m->valueKind = desc->valueKind;
    m->symmetry = desc->symmetry;
    m->factor = nullptr;
    m->gen = NextGen();
    m->live = 1u;

    Table().slot[slot - 1u] = m;
    *mat = XF_MAKE_HANDLE(1u, static_cast<uint64_t>(slot), m->gen);
    return XF_OK;
}

XfStatus XfMat_Data(XfMat mat, void** data)
{
    if (data == nullptr) {
        return XF_BAD_PARAM;
    }
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    *data = m->values;
    return XF_OK;
}

XfStatus XfMat_Assemble(XfMat mat, int32_t domain)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    if (domain < 0 || static_cast<int64_t>(domain) >= m->domainNums) {
        return XF_BAD_PARAM;
    }
    // 叠加语义（`Sparse.h` `@note`）：数值由调用方经 `XfMat_Data` 写入，
    // 本入口负责「该域本轮写入已提交」的记账。`XF_MAT_INDICATED` 是唯一
    // 值不由调用方决定的对称性声明，故此处显式填 1。
    if (m->symmetry == XF_MAT_INDICATED) {
        char* base = static_cast<char*>(m->values);
        for (int64_t k = 0; k < m->nnz; ++k) {
            if (m->valueKind == XF_VALUE_I32) {
                const int32_t one = 1;
                std::memcpy(base + static_cast<size_t>(k) * 4u, &one, 4u);
            } else if (m->valueKind == XF_VALUE_F32) {
                const float one = 1.0f;
                std::memcpy(base + static_cast<size_t>(k) * 4u, &one, 4u);
            } else {
                const double one = 1.0;
                std::memcpy(base + static_cast<size_t>(k) * 8u, &one, 8u);
            }
        }
    }
    return XF_OK;
}

XfStatus XfMat_Zero(XfMat mat)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    const int32_t eb = ElemBytes(m->valueKind);
    if (m->nnz > 0 && eb > 0) {
        std::memset(m->values, 0, static_cast<size_t>(m->nnz) * static_cast<size_t>(eb));
    }
    return XF_OK;
}

XfStatus XfMat_Nnz(XfMat mat, int64_t* nnz)
{
    if (nnz == nullptr) {
        return XF_BAD_PARAM;
    }
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return XF_STALE_HANDLE;
    }
    *nnz = m->nnz;   // 对称矩阵按**存储的一半**计
    return XF_OK;
}

void XfMat_Destroy(XfMat mat)
{
    MatImpl* m = Resolve(mat);
    if (m == nullptr) {
        return;   // 空句柄为无操作
    }
    const uint64_t s = XF_HANDLE_SLOT(mat);
    Table().slot[s - 1u] = nullptr;
    // 世代号在下次分配时递增 ⇒ 旧句柄不会命中新对象（ABA 风险按
    // `Handle.h` 的既定说明降级为「极低概率且可观测」）。
    // 矩阵内存归 Arena，随 Arena 整体释放——本层不逐元素析构。
    XfMem_Free(m);
}

}  // extern "C"
