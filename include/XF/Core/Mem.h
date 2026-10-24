/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Mem.h
 *  模块:   core（L0 底座） / mem（内存与算子分配）
 *  职责:   分配器注入、Arena 作用域内存、解析内存在池
 *          （`txt/XF/01_工程与代码规范.md §5`、`txt/XF/02_分层架构与数据流.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **内存是求解器的一等公民（区别于几何内核之处）**：CAE 求解的内存
 *      画像与 CAD 截然不同——峰值在"装配"与"直解"两个瞬间，且**单个大数组
 *      常以 GB 计**。以 N = 2×10⁷ 自由度（千万节点级 3D 模型）为例：
 *      · CSR **矩阵本体**约 17 GB（每行约 80 个非零元 × 12 B）
 *      · 多 frontal **分解因子**约 70 GB（n⁴/3 量级随自由度超线性增长，
 *        这才是"刚度矩阵要 80–160 GB"这类经验数字的真正所指）
 *      ⇒ 容量规划必须区分这两者，混用会让预算差 5 倍。本数字为**量级估算**，
 *        实测见 `txt/XF/17 篇` 与 `04 篇 §6.5` 的内存模型。
 *      ①**配额可查**（分位数/峰值/当前值随即可取，用于 OOM 前兆告警而非事后
 *        才知道失败）；②**对齐可控**（AVX2/AVX-512 边界对齐，稀疏元数据按
 *        cache line 对齐）；③**大页建议**（透传给宿主分配器，Linux 走 MADV_
 *        HUGEPAGE 可显著降低 TLB miss）。
 *
 *      **Arena 只支持整体释放**（XK 同源纪律）：这是刻意的取舍——
 *      求解内层的临时量（单元内矩阵、插值点缓存、接触候选集）在步末**一定**
 *      整体失效，逐个释放只会把分配器拖回通用堆、抵消 Arena 的全部收益。
 *      需要跨步存活的量走显式分配 + 显式释放，**不混用两套纪律**。
 *
 *      **禁裸 new/delete**（01 篇 §5）：`operator new` 的全局重载**不提供**，
 *      强制所有分配经过 XfMem/XfArena，这样配额统计与消毒器覆盖才完整。
 *
 *      **计量口径（与 `src/Core/Service/Mem.cpp` 文件头「计量口径」段同源）**：
 *          堆级 `liveBytes` = 堆侧**用户载荷**（**不含**每分配 64 B 尺寸前缀）
 *          + **当前存活 arena 块**的宿主字节 ⇒ ⇒ **两侧口径不同源** ⇒ ⇒ 宿主
 *          **持有量**的**下界**（**不可**当「用户数据字节」）。
 *          Arena 全域口径（`XfArena_Stat`）：`used` = 各块 `used` 之和、
 *          `peak` = **全域已用峰值**（与 `capacity` 同口径）⇒ ⇒ 载荷**只**计入
 *          该口径（双计）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle
 *  导出:   XfArena、XfMemHost、XfAllocFn、XfFreeFn、XfArenaStat、XF_ARENA_ALIGN、
 *          XfMem_SetHost、XfMem_Alloc、XfMem_Free、XfMem_Stats、XfMem_ResetPeak、
 *          XfMemHost_Count、XfArena_Create、XfArena_Alloc、XfArena_Calloc、
 *          XfArena_Reset、XfArena_Stat、XfArena_Destroy
 *  不变量: Arena 销毁后其内部全部指针失效；XF_ARENA_ALIGN 为 64（cache line）
 *  线程:   XfArena 非 thread-safe（按线程/按任务独占）；XfMem_Stats thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1：Core 契约层冻结）
 *      2026-10-24  rev2  **散文订正**（队列项 `DOC-MEM-RESETPEAK-PROSE` · 裁定
 *                        223 ④ · **纯散文 · ABI 零漂移**：接口签名 / 结构体字
 *                        段 / 枚举 / 宏 **一字未动**）：① `liveBytes` = 真·存活
 *                        字节（堆侧用户载荷 + 当前存活 arena 块字节 ⇒ 两侧口径
 *                        不同源 ⇒ 宿主持有量的**下界**；64 B 尺寸前缀不计入；
 *                        arena 部分随销毁**回落** ⇒ 非单调）② `peakBytes` = 存
 *                        活字节的历史峰值（复位后 `peak < live` **合法**）
 *                        ③ `allocNums` = 向宿主要内存的次数（arena 载荷不计
 *                        入 · 尺寸前缀不另计）④ `XfArena_Reset` / `XfArena_Stat`
 *                        补**峰值纪元重启**语义 ⑤ `@warning` 补「不得当『峰值
 *                        内存』引用（须用进程 RSS）」+「**RSS 与 `liveBytes`
 *                        无固定大小关系**」（⚠ **原拟措辞「RSS ≥ liveBytes」
 *                        不落地** —— 实现**不保证**该不等式 ⇒ arena 块按整块
 *                        计入而只有被触页才驻留 ⇒ 理由见裁定 257）
 *                        ⑥ 头注补「计量口径」段（与 `Mem.cpp` 文件头对齐）。
 *============================================================================*/
#ifndef XF_CORE_MEM_H
#define XF_CORE_MEM_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 任意对象对齐字节数：取 64（缓存行），覆盖 AVX2/AVX-512 边界对齐需求
#define XF_ARENA_ALIGN 64

/// 堆分配宿主扩展（宿主可注入自定义分配器以接内存池 / 大页 / 显存池）
/// @param[in] ctx     宿主上下文。
/// @param[in] size    请求字节数（>0）。
/// @param[in] align   请求对齐（>= 1）。
/// @return 至少 `size` 字节且满足 `align` 对齐的块；失败返回 NULL。
typedef void* (*XfAllocFn)(void* ctx, size_t size, size_t align);

/// 堆释放宿主扩展
/// @param[in] ctx  宿主上下文。
/// @param[in] p    由 XfAllocFn 返回的指针。
typedef void (*XfFreeFn)(void* ctx, void* p);

/// 宿主分配器对（注入后 XF 的全部堆分配走此对）[STABLE]
typedef struct XfMemHost {
    XfAllocFn alloc;   ///< 分配函数；NULL 表示恢复为 XF 内置分配器
    XfFreeFn  free;    ///< 释放函数；与 alloc 配对使用
    void*     ctx;     ///< 宿主上下文，回调期有效
} XfMemHost;

/**
 * @brief 注入宿主分配器（传全 0 恢复内置）。[STABLE]
 * @param[in] host 宿主分配器对。
 * @return XF_OK；alloc/free 只给其一时返回 XF_BAD_PARAM（**半对无法配对**）。
 * @warning 必须在任何分配发生**之前**调用；注入后 XF 持有的全部堆内存都由
 *          宿主对释放，替换宿主必须先确保无存活 XF 对象。
 */
XfStatus XfMem_SetHost(const XfMemHost* host);

/**
 * @brief 堆分配（对齐 64，返回非 NULL；失败即 OOM 状态码，不返回 NULL）。[STABLE]
 * @param[in] size 请求字节数。
 * @return 成功返回指针；size==0 返回 NULL 且 st 为 XF_OK（合法的空块）。
 * @note 与 XF 的"失败用状态码表达"纪律一致：分配失败返回 NULL，
 *       调用方须同时检查返回值——**只查指针不查语义是不可靠的**。
 */
XfStatus XfMem_Alloc(size_t size, void** out);

/**
 * @brief 堆释放（配对 XfMem_Alloc / XfArena_Alloc）。[STABLE]
 * @param[in] p 待释放指针（NULL 为无操作）。
 * @warning 释放非 XF 分配的指针是未定义行为；XF 以**块首魔数**自证来源 ⇒ ⇒
 *          **不匹配**时走**诊断通道报告**（**不静默**）且**不递减**计量（尺寸
 *          不可知 ⇒ 计数宁可偏高、不可失真）⇒ ⇒ 并**按旧语义**释放调用方
 *          给的指针。
 */
void XfMem_Free(void* p);

/**
 * @brief 查询堆统计（用于 OOM 前兆监控与基准归因）。[STABLE]
 * @param[out] liveBytes **真·存活字节**（可空）：堆侧**用户载荷**（请求字节
 *              对齐到 64 B，**不含**每分配的 64 B 尺寸前缀）+ **当前存活
 *              arena 块**的宿主字节 ⇒ ⇒ 分配记入、释放**对称递减** ⇒ ⇒
 *              **成对释放后归零**。
 *              ⚠ **两侧口径不同源**（堆侧不含尺寸前缀；arena 侧含块头与块
 *              尾余量）⇒ ⇒ **不是单一物理量**、**不可**当作「用户数据字节」
 *              ⇒ ⇒ 是宿主**持有量**的**下界**。
 *              ⚠ arena 部分**随 arena 销毁回落** ⇒ ⇒ **非单调**（历史「累计
 *              分配字节」的语义已作废）。
 * @param[out] peakBytes **存活字节的历史峰值**（可空）：只在分配时前进 ⇒ ⇒
 *              释放**不**使其回落；`XfMem_ResetPeak` **从 0 重启纪元** ⇒ ⇒
 *              ⇒ **复位后 `peak < live` 是合法读数**（非矛盾、非缺陷）。
 * @param[out] allocNums **向宿主要内存的次数**（可空，累计口径）：arena
 *              **载荷**分配不经此路（载荷从块内切出、不向宿主要内存）⇒ ⇒
 *              **不计入**；每分配的**尺寸前缀不另计一次**（同一次请求）。
 * @note 峰值在**本纪元内**只增不减，`XfMem_ResetPeak` 可复位（基准测试需要）。
 * @warning ⚠ **不得**把 `liveBytes` / `peakBytes` 当「**峰值内存**」引用 ⇒ ⇒
 *          「进程真实驻留」须用**进程 RSS**（`VmHWM` 高水位）⇒ ⇒ 且
 *          **RSS 与 `liveBytes` 无固定大小关系**（`liveBytes` = XF **向宿主要到**
 *          的字节数 · 是宿主持有量的**下界**：**不含**分配器碎片与**非 XF 内存**）
 *          ⇒ ⇒ **两个方向都可能发生**：① **arena 块按整块计入、而只有被触页才驻留**
 *          ⇒ ⇒ `RSS < liveBytes` **可发生**（1 MB 块只用 10 KB 即属此例）；
 *          ② **RSS 另含代码段/栈/分配器元数据等非 XF 内存** ⇒ ⇒ `RSS > liveBytes`
 *          **亦可发生** ⇒ ⇒ ⇒ **两者互不可替代，不可由其一推算另一**。
 */
XfStatus XfMem_Stats(size_t* liveBytes, size_t* peakBytes, uint64_t* allocNums);

/// 作用域分配器（**不透明**：布局私有，只经 `XfArena_*` 接口访问）[STABLE]
typedef struct XfArena XfArena;

/// Arena 作用域统计 [STABLE]
typedef struct XfArenaStat {
    size_t   capacity;    ///< 容量字节
    size_t   used;        ///< 已用字节（含对齐填充）
    size_t   peak;        ///< 已用峰值字节
    uint32_t allocNums;   ///< 累计分配次数
    uint32_t blockNums;   ///< 已向宿主申请的块数
} XfArenaStat;

/**
 * @brief 创建作用域分配器。[STABLE]
 * @param[in]  hintBytes 期望容量提示（0 表示由 XF 决定；仅影响首次块大小）。
 * @param[out] arena     出参 Arena。
 * @return XF_OK；out 为 NULL 返回 XF_BAD_PARAM；hintBytes 为 0 返回 XF_BAD_PARAM。
 * @note Arena 对象本身由 XF 堆分配、须经 XfArena_Destroy 释放。
 */
XfStatus XfArena_Create(size_t hintBytes, XfArena** arena);

/**
 * @brief 销毁作用域分配器（整体释放其内全部块）。[STABLE]
 * @param[in] arena Arena；NULL 为无操作。
 * @warning 销毁后**所有**由该 Arena 分配的内核内部指针失效（含出参视图）。
 *          调用方若在外部持有点向 Arena 内部的指针，须在此前拷走。
 */
void XfArena_Destroy(XfArena* arena);

/**
 * @brief Arena 分配（64 字节对齐）。[STABLE]
 * @param[in]  arena Arena。
 * @param[in]  size  字节数（0 返回 NULL，XF_OK）。
 * @param[out] out   出参指针。
 * @return XF_OK；arena 为 NULL 返回 XF_BAD_PARAM；容量不足返回 XF_OOM。
 * @note **不缩容**（不归还宿主），只增长；理由见文件头"Arena 只支持整体释放"。
 */
XfStatus XfArena_Alloc(XfArena* arena, size_t size, void** out);

/**
 * @brief Arena 零初始化分配（避免首触页的缺页延迟进入基准）。[STABLE]
 * @param[in]  arena Arena。
 * @param[in]  size  字节数（0 返回 NULL，XF_OK）。
 * @param[out] out   出参指针。
 * @return XF_OK；arena 为 NULL 返回 XF_BAD_PARAM；容量不足返回 XF_OOM。
 */
XfStatus XfArena_Calloc(XfArena* arena, size_t size, void** out);

/**
 * @brief Arena 重置（**载荷归零**、块全部保留供复用；峰值纪元重启）。[STABLE]
 * @param[in] arena Arena。
 * @return XF_OK；arena 为 NULL 返回 XF_BAD_PARAM。
 * @note 这是**步末批量清理临时量**的主路径；复位后旧指针全部失效。
 *       块保留而非释放，是为了让下一步的分配不重新向宿主要内存——
 *       步内反复 alloc/free 是求解器最常见的性能陷阱之一。
 * @note ⚠ 复位后 `used` **不是 0**（= 块头字节 × 块数；载荷必须跳过块头 ⇒
 *       归零会让首个载荷压住块头 ⇒ `docs/DEFECTS/D-01`）⇒ 且 `peak` **纪元
 *       重启**（= 复位后的**当前已用**，不是 0）⇒ ⇒ 恒有 **`peak ≥ used`**。
 */
XfStatus XfArena_Reset(XfArena* arena);

/**
 * @brief 查询 Arena 统计。[STABLE]
 * @param[in]  arena Arena。
 * @param[out] stat  出参统计。
 * @return XF_OK；arena/stat 为 NULL 返回 XF_BAD_PARAM。
 * @note ⚠ **三口径同源**：`capacity` = 各块容量之和（**全域**）· `used` =
 *       **各块 `used` 之和**（全域已用；**含块头字节**）· `peak` = **全域已用
 *       峰值** ⇒ ⇒ 与 `capacity` **同口径** ⇒ ⇒ **扩块时 `used` 不再下降**。
 * @note ⚠ arena **载荷**计入本口径（`used` / `peak`）而**不**重复计入堆级
 *       `liveBytes`（载荷字节**已含**在块的宿主字节里 ⇒ 再记一次 = **双计**）
 *       ⇒ ⇒ 本结构的 `allocNums` = **载荷分配次数**（`XfArena_Reset` 后归零），
 *       与 `XfMem_Stats` 的 `allocNums`（= 向宿主要内存的次数）**不同口径**。
 */
XfStatus XfArena_Stat(const XfArena* arena, XfArenaStat* stat);

/**
 * @brief 复位堆峰值计数（基准测试专用）。[STABLE]
 * @return XF_OK。
 * @note 基准的"内存-时间"归因必须复位后重测，否则第二次运行永远显示首轮的
 *       峰值——这是基准工具最常见的一处假信号。
 * @note ⚠ 复位 = **峰值纪元从 0 重启**（只清 `peakBytes`，**不动**
 *       `liveBytes`）⇒ ⇒ 复位后 `peak` 从 0 重新爬升 ⇒ ⇒ **复位后
 *       `peak < live` 是合法读数**（不是矛盾、不是缺陷）。
 */
XfStatus XfMem_ResetPeak(void);

/**
 * @brief 查询宿主分配器调用次数（用于断言"零宿主调用"的自测）。[STABLE]
 * @param[out] allocCalls 分配调用次数（可空）。
 * @param[out] freeCalls  释放调用次数（可空）。
 * @note 自研内核的"零外部依赖"主张需要可验证的证据；此计数即证据之一。
 */
XfStatus XfMemHost_Count(uint64_t* allocCalls, uint64_t* freeCalls);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_MEM_H */
