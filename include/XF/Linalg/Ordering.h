/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Ordering.h
 *  模块:   linalg（L2） / ordering（填充缩减排序）
 *  职责:   fill-reducing ordering（AMD/COLAMD/RCM/ND/AMDe）的计算、置换的
 *          零拷贝视图、填充与带宽统计、填充上限的单位定义
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §5`、`§15 G-04-1/G-04-10/G-04-11`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **排序是 3D 直接法能不能用的分水岭，不是可选优化**：填充量 nnz(L) 与
 *      直解时间、因子内存都是超线性关系（`04 篇 §5.3`），经验上 AMD 相对自然
 *      序把 nnz(L) 降低 2–4 倍，在 3D 上是数小时与数天的差别。无排序的直解
 *      因子量会让内存模型（§6.5）直接爆掉，故本头是直解路径的**前置能力**。
 *
 *      **确定性是硬约束而非优化目标**：标准 AMD/COLAMD 实现普遍用哈希表查找，
 *      同度数节点的遍历顺序依赖哈希桶布局，于是同一图在不同运行（ASLR、堆布局）
 *      下给出不同排序 ⇒ nnz(L) 与消元序不同 ⇒ 结果逐位不同。XF 的取舍是：同度数
 *      由**节点自然编号**打破平局、哈希不得作为排序键、排序**一律单线程**
 *      （`04 篇 §5.4`）。代价是预处理多约 20% 墙钟（TBD-04-2），换来 100% 可复现。
 *
 *      **`fillLimit` 的单位在此定死**（台账 G-04-11）：它是**因子非零元数
 *      nnz(L) 的绝对上限**（对称按存储的一半计），与 `XfSolveReport.factorNums`
 *      同口径；选绝对值而非倍数，理由写在 `XfOrderingOpts.fillLimit` 的注释里。
 *
 *      **排序与矩阵解耦**：`XfOrder_Create` 只吃矩阵**模式**，产出的句柄可施加到
 *      任意同构矩阵（同一几何的不同载荷步、模态与屈曲共用一次排序）；矩阵重排由
 *      `XfOrder_Apply` 单独一步完成，使算排序与改矩阵在时序上可分别约束。
 *
 *      **METIS 类排序是注册槽而非内建实现**：零外部依赖主张与链接 METIS 静态库
 *      直接冲突，而它正是 TBD-04-1 的对照基准。故未注册时返回
 *      `XF_NOT_IMPLEMENTED` 而不是**静默退回自然序**——静默退回会让"配置里写了
 *      METIS"与实际行为不一致，且这种不一致只在因子量变大之后才被察觉。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、math/value、linalg/sparse
 *  导出:   XF_LINALG_ORDER_REJECT、XF_LINALG_FILL_EXCEED、XfOrderingKind、
 *          XfOrdering、XfOrderingOpts、XfOrderStats、XfOrder_Create、
 *          XfOrder_AskPerm、XfOrder_MapRow、XfOrder_Apply、XfOrder_AskStats、
 *          XfOrder_AskFingerprint、XfOrder_EstimateFill
 *  不变量: 同一 (矩阵模式, kind, opts) 的排序结果**逐位相同**且与线程数无关；
 *          perm 与 invPerm 互为逆（`invPerm[perm[k]] == k`）；XfOrder_Apply
 *          只改行列顺序、不改模式（非零元集合）与数值
 *  线程:   XfOrder_Create/Apply 为 ctx-confined（读取矩阵模式）；Ask* 视图
 *          immutable，可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B3：补 G-04-1 排序接入点、
 *                        G-04-10 置换查询，并定义 G-04-11 的 fillLimit 单位）
 *      2026-10-12  rev2  新增 L2 段状态码 `XF_LINALG_ORDER_REJECT`(5)、
 *                        `XF_LINALG_FILL_EXCEED`(6)
 *      2026-10-20  rev3  **失败矩阵补写**（纯文档，接口与 ABI 未动）：按实现取数
 *                        路径的逐条实测，补三个入口的漏列码 ⇒ `XfOrder_Create` 补
 *                        `XF_STALE_HANDLE`（模式视图助手对悬空句柄原样透传，
 *                        `Ordering.cpp:1811`）；`XfOrder_Apply` 补 `XF_OOM`（重排缓冲
 *                        分配失败，`:2016`、`:2053`、`:2059`、`:2071`）与
 *                        `XF_STALE_HANDLE`（`:1985`、`:1990`、`:2003`）；
 *                        `XfOrder_EstimateFill` 补 `XF_NOT_IMPLEMENTED`（METIS 未
 *                        注册，`:2202`）、`XF_OOM`（`:2255`）与 `XF_STALE_HANDLE`
 *                        （`:2225`）。⚠ 均为**契约兑现与自洽性修正**，非新增能力。
 *      2026-10-20  rev4  **散文层补写**（纯文档，接口与 ABI 未动；G14-DOC-LAYER
 *                        批次）：按本头失败矩阵**逐入口**回填 `@return` 的漏列码
 *                        ⇒ `XfOrder_Create` 补 `XF_STALE_HANDLE`（`XF_NOT_IMPLEMENTED`
 *                        原只写在 `@warning` 里，本条同时回填进 `@return`）；
 *                        `XfOrder_Apply` 补 `XF_OOM` 与 `XF_STALE_HANDLE`；
 *                        `XfOrder_EstimateFill` 补 `XF_NOT_IMPLEMENTED` / `XF_OOM` /
 *                        `XF_STALE_HANDLE`。⚠ 矩阵层先于散文层落地（D-10 裁定 152 ③
 *                        登记的落差）⇒ 本条把两层拉齐：**矩阵块一字未动**，只改散文。
 *      2026-10-20  rev5  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `295–306`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `BAD_PARAM` / `FILL_EXCEED` /
 *                        `NOT_IMPLEMENTED` …）⇒ 读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_BAD_PARAM` / `XF_FILL_EXCEED` / `XF_NOT_IMPLEMENTED` …
 *                        …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-21  rev6  **`XfOrderStats` 的「预估」表述订正**（D-10 裁定 124 · **纯注释 ·
 *                        接口/字段/枚举/宏一字未动 ⇒ ABI 条目逐字不动**）：原表述称
 *                        `nnzFactorEst` 是「**预估**因子非零元数 nnz(L)（符号分解前的标量模型）」、
 *                        且整个结构体是「**估计值，非实测**」⇒ **与实现不符**：`nnzFactorEst`
 *                        来自 `XfOrder_AskStats`（**排序之后**）、由 `XfCsr_SymbolicAnalyze`
 *                        （消元树 + 列计数）算出**符号分解后的精确 nnz(L)**（实现盒式头
 *                        `Ordering.cpp:26–27` 本就写「精确值」）⇒ ⇒ 本条改为「**实测值**」
 *                        并在字段注里点明 **它与 `XfOrder_EstimateFill` 的 `estFactorNums`
 *                        （排序**前**的标量估计）不是同一个量** ⇒ 两个同名字段的语义不再
 *                        被混读。⚠ **订正依据**：`ORDER-NNZ-INDEPENDENT` 的**独立复算**
 *                        （自写符号分解，不调用实现的统计路径）在 17 图 × 9 档 = **151/151 项
 *                        与实现逐字相同**（差恒为 0）⇒ 独立证实「精确」而非「预估」。
 *                        ⚠ `XF_LINALG_FILL_EXCEED` 与 `XfOrder_EstimateFill` 那几处的
 *                        「预估」**是对的**（走排序前的标量模型）⇒ **一字未动**。
 *============================================================================*/
#ifndef XF_LINALG_ORDERING_H
#define XF_LINALG_ORDERING_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfMat 句柄类型（L0 登记）
#include "XF/Math/Value.h"    // XfScalar（L1 标量别名）
#include "XF/Linalg/Sparse.h" // XfMat（同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/* ── L2 段新增状态码（序号自 4 起，永不复用；见 Oper.h 的同段说明）────── */
#define XF_LINALG_ORDER_REJECT XF_MAKE_STATUS(XF_SEG_LINALG, 5)  ///< 排序被拒：矩阵过小/模式退化/AMDe 外部度长度不符
#define XF_LINALG_FILL_EXCEED  XF_MAKE_STATUS(XF_SEG_LINALG, 6)  ///< 预估填充 nnz(L) 超上限（单位见 XfOrderingOpts）

/// 排序算法族 [STABLE]
typedef enum XfOrderingKind : int {
    XF_ORDER_NATURAL = 0,  ///< 自然序（不排序）：对照基线，用于量化排序收益
    XF_ORDER_AMD     = 1,  ///< 近似最小度：**对称直解默认**（`04 篇 §5.1`）
    XF_ORDER_AMDE    = 2,  ///< 带外部度权重的 AMD：已知分块/分区时的更优选择
    XF_ORDER_COLAMD  = 3,  ///< 列近似最小度：**非对称直解默认**（LU 路径）
    XF_ORDER_RCM     = 4,  ///< 反向柯西曼：带状/规则网格快速路径，规则网格下接近最优
    XF_ORDER_ND      = 5,  ///< 嵌套剖分：二维最优，且同时给出并行分区结构
    XF_ORDER_NDS     = 6,  ///< 嵌套剖分 + RCM：**二维直解默认**
    XF_ORDER_METIS   = 7   ///< 外部 METIS 类排序：本层**不内置**，须宿主先注册后端
} XfOrderingKind;

/// 排序结果句柄（**不透明**：布局私有，只经 `XfOrder_*` 接口访问）[STABLE]
typedef struct XfOrdering XfOrdering;

/// 排序选项（版本化结构体，向前兼容的唯一形式）[STABLE]
typedef struct XfOrderingOpts {
    int32_t        structSize;      ///< **首字段，必须 == sizeof(XfOrderingOpts)**（属 ABI）
    int32_t        _pad0;           ///< 显式填充至 8 字节对齐
    const int32_t* externalDeg;     ///< AMDe 的外部度权重（可空；其余算法忽略）
    int32_t        externalDegNums; ///< 长度；`externalDeg` 非空时须 == 矩阵阶数
    int32_t        _pad1;           ///< 显式填充至 8 字节对齐
    XfScalar       coarsenRatio;    ///< ND/NDS 粗化目标（细网格占比，默认 0.1）：**0 = 未设置**
                                    ///< （取默认 0.1）；⚠ **当前粗化未实现**（XF 的 ND/NDS
                                    ///< 不含图粗化步骤）⇒ **只接受 0 或 0.1**，其余取值
                                    ///< （含越界与 NaN）⇒ XF_BAD_PARAM（不写出参、零副作用）。
                                    ///< **消零条件**：ND/NDS 引入商图粗化 + 置换提升。
    int64_t        fillLimit;       ///< 填充上限，**单位 = 因子非零元数 nnz(L) 的绝对值**（0 = 不限）
    int32_t        deep;            ///< 1 = 允许更久的排序换更少填充（时间/填充旋钮）：**0 = 关**；
                                    ///< **1 = 开，仅 ND/NDS 支持**（更深的剖分 + 实测 nnz(L)
                                    ///< 仲裁 ⇒ 填充**保证不劣**于 deep=0）；⚠ **其余族及 0/1
                                    ///< 以外取值 ⇒ XF_BAD_PARAM**（不静默忽略）。
                                    ///< **消零条件**：为 AMD/AMDe/COLAMD 落前瞻或质量消除、
                                    ///< 为 RCM 定「更久」的目标量。
    int32_t        _pad2;           ///< 显式填充至 8 字节对齐
} XfOrderingOpts;

/// 排序统计（填充与带宽归因；**实测值，非估计**）[STABLE]
typedef struct XfOrderStats {
    int32_t structSize;      ///< **首字段，必须 == sizeof(XfOrderStats)**（属 ABI）
    int32_t identity;        ///< 1 = 置换为恒等（自然序或模式本已排好）
    int64_t nnzInput;        ///< 输入非零元数（对称按存储的一半计）
    int64_t nnzFactorEst;    ///< 因子非零元数 nnz(L)（**符号分解的精确值**；≠ `XfOrder_EstimateFill` 的估计）
    int64_t bandwidth;       ///< 排序后矩阵带宽 max|p(i,j)|（p 为非零位置）
    int64_t bandwidthNat;    ///< 排序前（自然序）带宽：相对改善的分母
    uint64_t fingerprint;    ///< 置换的位级指纹（与 `XfOrder_AskFingerprint` 同值）
    int32_t _pad0;           ///< 显式填充至 8 字节对齐
} XfOrderStats;

/**
 * @brief 计算填充缩减排序（**单线程、确定性**）。[STABLE]
 * @param[in]  arena 排序结果的作用域 Arena（排序对象随其整体释放）。
 * @param[in]  mat   矩阵句柄（**模式**须已建立；本入口不读数值）。
 * @param[in]  kind  排序算法族（`XfOrderingKind`）。
 * @param[in]  opts  排序选项（可空 ⇒ 全默认；非空时 structSize 须匹配）。
 * @param[out] order 出参排序句柄。
 * @return XF_OK；参数非法（含 `kind` 越界）返回 XF_BAD_PARAM 且不写 order；
 *         矩阵过小或模式退化返回 `XF_LINALG_ORDER_REJECT`；AMDe 外部度长度
 *         不符返回 XF_BAD_PARAM；预估填充超 `opts->fillLimit` 返回
 *         `XF_LINALG_FILL_EXCEED`；Arena 不足返回 XF_OOM；**`XF_ORDER_METIS`
 *         （本层不内置）返回 `XF_NOT_IMPLEMENTED`（MILD）**；**矩阵句柄
 *         悬空/失效返回 `XF_STALE_HANDLE`**（模式视图助手原样透传）。
 * @retval XF_LINALG_FILL_EXCEED 预估 nnz(L) 超上限——**调用方应改用迭代法**
 *         并在 `XfSolveReport.fallback` 置 1，而不是放宽上限硬解（§6.6 第 3 级）。
 * @retval XF_LINALG_ORDER_REJECT 阶数过小（排序的索引开销大于收益）或模式退化
 *         （结构性零行）。**这不是错误**而是"此处不该排序"，调用方可用
 *         `XF_ORDER_NATURAL` 继续。
 * @note **`fillLimit` 在此定死单位（台账 G-04-11）**：它是**因子非零元数
 *       nnz(L) 的绝对上限**（对称矩阵按存储的一半计），与
 *       `XfSolveReport.factorNums` 同口径。选绝对值而非倍数，理由是①倍数
 *       基准 nnz(A) 本身受存储形式（对称只存一半）与 valueKind 影响，跨配置
 *       不可比；②绝对值可直接与报告字段比对，不需调用方换算；③本层用
 *       **int64** 而 `XfSolverOpts.fillLimit` 因 ABI 冻结仍是 int32，故本
 *       入口能在 nnz(L) 达到 1e10 量级（`04 篇 §6.5` 的 3D 数字）时**先于
 *       int32 上限**给出判定，而不是先溢出再判断。
 * @note **确定性纪律写进契约**：同度数节点由节点自然编号打破平局、哈希不得
 *       作为排序键、一律单线程。`XfOrder_AskFingerprint` 是这条纪律的可检
 *       证据——100 次独立运行的指纹必须逐位相同（`04 篇 §14` 确定性门禁）。
 * @retval XF_BAD_PARAM `opts->coarsenRatio` 越界/非默认（粗化未实现），或
 *         `opts->deep` 不被该族支持（当前仅 ND/NDS）——**不写出参、零副作用**
 *         （判定发生在任何分配之前）。
 * @warning `XF_ORDER_METIS` **本层不内置 METIS**：未先注册对应后端时返回
 *          `XF_NOT_IMPLEMENTED`（MILD，可换 AMD 继续），不会静默退回自然序
 *          ——静默退回会让"我用了 METIS"的配置说明与实际行为不一致。
 * @see XfOrder_Apply(), XfOrder_AskPerm(), XfOrder_AskStats()
 */
XfStatus XfOrder_Create(XfArena* arena, XfMat mat, XfOrderingKind kind,
                        const XfOrderingOpts* opts, XfOrdering* order);

/**
 * @brief 取置换与逆置换的**零拷贝只读视图**（装配与结果提取用）。[STABLE]
 * @param[in]  order  排序句柄。
 * @param[out] perm   出参置换：`perm[k]` = 新编号 k 对应的**原**行/列号。
 * @param[out] invPerm 出参逆置换：`invPerm[old]` = 原编号 old 对应的新编号。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 perm/invPerm（可空）。
 * @note **两个视图的方向必须分清**：装配按新编号遍历原模式用 `perm`；
 *       结果场从求解编号映射回原编号用 `invPerm`（G-04-10）。写反了不会报错，
 *       只会让结果场的自由度编号错位——这类缺陷在对称网格上完全看不出来。
 * @note 视图指向内核内只读存储，**禁止改写**；随 Arena 整体释放而失效。
 * @warning 视图不是拷贝：调用方若需跨 Arena 生命周期持有，须自行拷贝。
 * @see XfOrder_Create()
 */
XfStatus XfOrder_AskPerm(const XfOrdering* order, const int32_t** perm,
                         const int32_t** invPerm);

/**
 * @brief 单行编号映射（旧编号 → 新编号）。[STABLE]
 * @param[in]  order  排序句柄。
 * @param[in]  row    原编号（0 ≤ row < 阶数）。
 * @param[out] newRow 出参新编号（0 ≤ newRow < 阶数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；行号越界返回 XF_BAD_PARAM；
 *         恒等排序时返回 XF_OK 且 `newRow == row`。
 * @note 结果提取（`15 篇`）按自由度逐个回映射时走本入口，而不是先取整条
 *       `invPerm` 再自行索引：前者不给调用方"可写视图"的错觉，也不必为一次
 *       单行查询付出取数组的成本。
 * @note 恒等排序（自然序、或模式本已排好）是**合法结果**而不是"无需排序"：
 *       装配与提取的代码路径必须无条件走映射，才能在换排序时不漏改调用点。
 * @see XfOrder_AskPerm()
 */
XfStatus XfOrder_MapRow(const XfOrdering* order, int64_t row, int64_t* newRow);

/**
 * @brief 把排序施加到矩阵（**重排行列顺序，模式与数值不变**）。[STABLE]
 * @param[in] order 排序句柄。
 * @param[in] mat   待重排的矩阵句柄（**模式须与排序来源同构**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；模式与排序来源不同构返回
 *         XF_BAD_PARAM 且不改动矩阵；**重排缓冲分配失败返回 XF_OOM**（矩阵
 *         保持原状）；**矩阵句柄悬空/失效返回 `XF_STALE_HANDLE`**（视图助手
 *         原样透传）。
 * @retval XF_BAD_PARAM 模式与排序来源不同构（阶数或非零元结构不符）——**不改动
 *         矩阵**：一半重排后失败会让模式与数值错位，而这种状态无法从接口上察觉。
 * @note **调用时机是硬约束**：必须在 `XfMat_CreatePattern` 之后、任何
 *       `XfMat_Assemble` 之前。重排已装配数值的矩阵会让数值与模式错位，
 *       且本层**不校验**（校验成本与重排同阶，而调用方漏调是唯一现实场景）。
 * @note 本入口**不改变非零元集合**，只改变排列；排序引入的 fill 是分解阶段
 *       的事（`§6.1` 符号阶段），不是本入口的产物。
 * @note 多次对同一矩阵施加不同排序是**允许但无意义**的（后一次覆盖前一次
 *       的排列）；本层不阻止，因为它同样是"上层知道自己想干什么"的场景。
 * @warning 本入口 ctx-confined，且**期间矩阵不可被并发访问**（重排原地改写
 *          模式与数值）。
 * @see XfOrder_Create(), XfOrder_AskPerm()
 */
XfStatus XfOrder_Apply(const XfOrdering* order, XfMat mat);

/**
 * @brief 取排序统计（填充预估、带宽、指纹）。[STABLE]
 * @param[in]  order 排序句柄。
 * @param[out] stats 出参统计（`structSize` 须 == sizeof(XfOrderStats)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 stats。
 * @note `nnzFactorEst` 是**标量模型估计**（`04 篇 §6.5` 的同族公式），不是
 *       实测的 nnz(L)；实测值由 `XfMat_Factorize` 的 `XfSolveReport.factorNums`
 *       给出。两者用途不同：估计用于**事前**选型与触发 `fillLimit`，实测用于
 *       **事后**归因。把估计当实测是容量规划差 5 倍的直接原因。
 * @note 统计里**故意没有耗时字段**：耗时受线程数与机器状态影响，写进结构体
 *       会让"逐位相同"的比对在统计上失败；耗时由基准工具单独采集（TBD-04-2）。
 * @see XfOrder_AskFingerprint(), XfMat_Factorize()
 */
XfStatus XfOrder_AskStats(const XfOrdering* order, XfOrderStats* stats);

/**
 * @brief 取置换的位级指纹（**确定性自检证据**）。[STABLE]
 * @param[in]  order      排序句柄。
 * @param[out] fingerprint 出参指纹（置换序列的 64 位滚动散列）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 fingerprint。
 * @note **用法是"同一输入排序 N 次比指纹"**：这是 `04 篇 §14` 确定性门禁里
 *       "排序在 100 次独立运行中给出逐位相同的置换"的可执行形式——比逐元素
 *       比对快，且与进程布局无关（只用序列本身）。
 * @note 指纹**不是密码学哈希**：它只用于同机同输入的自检，不用于防篡改。
 *       跨机比对排序结果应比对置换数组本身。
 * @see XfOrder_AskStats()
 */
XfStatus XfOrder_AskFingerprint(const XfOrdering* order, uint64_t* fingerprint);

/**
 * @brief 预估某排序下的填充与带宽（**排序之前**的容量规划）。[STABLE]
 * @param[in]  mat          矩阵句柄（**只需模式**，不读数值）。
 * @param[in]  kind         待评估的排序算法族。
 * @param[in]  opts         排序选项（可空 ⇒ 全默认；须与随后 `XfOrder_Create` 同口径）。
 * @param[out] estFactorNums 出参预估因子非零元数 nnz(L)（标量模型，**估计值**）。
 * @param[out] estBandwidth 出参预估带宽（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不出参；矩阵过小返回
 *         `XF_LINALG_ORDER_REJECT` 且不出参；**`XF_ORDER_METIS`（本层不内置）
 *         返回 `XF_NOT_IMPLEMENTED`（MILD）**；**置换数组分配失败返回 XF_OOM**；
 *         **矩阵句柄悬空/失效返回 `XF_STALE_HANDLE`**（模式视图助手原样透传）。
 * @note **回答的是"不排序/换排序各要多少内存"**：容量规划（§6.5 的决策表）发生
 *       在求解之前，那时排序还没算、因子更没分解。本入口不分配、不排序，只跑
 *       标量模型，因此可以在选型循环里对多种 `kind` 各调一次做对比。
 * @note 估计值**不承诺**：3D 网格上同一矩阵不同实现的 nnz(L) 比可达 1.2–1.5
 *       （TBD-04-1 的对照口径）。把估计当上限会让容量预算偏紧，当承诺会让
 *       OOM 来得比预期早；正确用法是乘上余量并与 `memoryLimitBytes` 比。
 * @note 与 `XfOrder_AskStats` 的区别：那是**排序之后**基于实际置换的统计，本
 *       入口是**排序之前**的标量估计；两者不可互相替代。
 * @see XfOrder_Create(), XfOrder_AskStats()
 */
XfStatus XfOrder_EstimateFill(XfMat mat, XfOrderingKind kind,
                              const XfOrderingOpts* opts,
                              int64_t* estFactorNums, int64_t* estBandwidth);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除 XF_OVERFLOW 外，一切失败**不写出参**）
 *
 *   入口                        失败状态码                                                 出参
 *   ------------------------- ----------------------------------------------------- --------
 *   XfOrder_Create            XF_BAD_PARAM / XF_LINALG_ORDER_REJECT /               保持原值
 *                             XF_LINALG_FILL_EXCEED / XF_OOM / XF_NOT_IMPLEMENTED /
 *                             XF_STALE_HANDLE
 *   XfOrder_AskPerm           XF_BAD_PARAM                                          保持原值
 *   XfOrder_MapRow            XF_BAD_PARAM                                          保持原值
 *   XfOrder_Apply             XF_BAD_PARAM / XF_OOM / XF_STALE_HANDLE               矩阵保持原状
 *   XfOrder_AskStats          XF_BAD_PARAM                                          保持原值
 *   XfOrder_AskFingerprint    XF_BAD_PARAM                                          保持原值
 *   XfOrder_EstimateFill      XF_BAD_PARAM / XF_LINALG_ORDER_REJECT /               保持原值
 *                             XF_NOT_IMPLEMENTED / XF_OOM / XF_STALE_HANDLE
 *   ------------------------- ----------------------------------------------------- --------
 *
 *  ⚠ **rev3 补写的三个码**（补写依据 = 实现取数路径的逐条实测，**非**按惯例推断）：
 *  · `XF_STALE_HANDLE` —— **矩阵句柄悬空/失效**。`XfOrder_Create` / `XfOrder_Apply`
 *    / `XfOrder_EstimateFill` 都经 `XfCsr_PatternView` / `PatternWrite` / `ValueWrite`
 *    取视图，这些助手对悬空句柄**原样透传** `XF_STALE_HANDLE`（`Ordering.cpp:1811`
 *    / `:1985`、`:1990`、`:2003` / `:2225`）⇒ 按本表写 `switch` 的调用方必须留
 *    这一支（ADR-0028）。
 *  · `XF_OOM` —— **分配失败**：`XfOrder_Apply` 的重排缓冲（`:2016`、`:2053`、`:2059`、
 *    `:2071`）与 `XfOrder_EstimateFill` 的置换数组（`:2255`）⇒ 与本头 `XfOrder_Create`
 *    的「Arena 不足返回 `XF_OOM`」**同码**（D-06 裁定 4「同层同错同码」）。
 *  · `XF_NOT_IMPLEMENTED` —— `XF_ORDER_METIS` **本层不内置**：`XfOrder_EstimateFill`
 *    遇该族直接拒（`:2202`），与 `XfOrder_Create` 的同款处置（`:1838`）⇒ **不静默
 *    退回自然序**（本头文件头已明写该纪律）。
 *
 *  共同纪律：`XF_LINALG_ORDER_REJECT` 是"此处不该排序"而非"内核坏了"，
 *  调用方用 `XF_ORDER_NATURAL` 继续即可；`XF_LINALG_FILL_EXCEED` 的正确反应
 *  是改用迭代法（§6.6 第 3 级），**不是**放宽上限硬解——放宽的后果是 XF_OOM，
 *  而 XF_OOM 的处置（丢弃 Analysis 重建）比迭代法慢一个数量级。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_ORDERING_H */