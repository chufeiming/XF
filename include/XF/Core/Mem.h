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
 *      2026-10-23  rev2  **散文订正：`XfMem_Stats` 的 `liveBytes` / `peakBytes` 语义
 *                        与实现对账**（裁定 212 ⑧；**纯文档 · ABI 中性**）：实现侧
 *                        `XfMem_Free` **不带尺寸** ⇒ **从不递减**累计量 ⇒ `liveBytes`
 *                        的**实际语义**是「**进程启动以来累计分配的字节数**」，
 *                        `peakBytes` 是该累计量的峰值（复位后重新爬升）⇒ ⇒ 而 rev1
 *                        的散文写的是「**当前存活字节**」/「**历史峰值字节**」
 *                        ⇒ ⇒ **契约与实现不符**（W35 批次的性能基线采集时撞上）。
 *                        ⇒ 现按实现事实**改写散文**（**不承诺做不到的事**：与本仓
 *                        「矩阵不列永不返回的码」同款口径）⇒ ⇒ 「**存活字节**」口径
 *                        登记为**已知能力缺口**（要提供它须给释放接口带上尺寸 ⇒
 *                        **破坏性变更** ⇒ 须走公共头评审 + ABI 重基线）。
 *                        ⚠ **接口 / 字段 / 枚举成员 / 宏一字未动** ⇒ ABI 零漂移。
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
 * @warning 释放非 XF 分配的指针是未定义行为；XF 不做来源校验（成本高于收益）。
 */
void XfMem_Free(void* p);

/**
 * @brief 查询堆统计（用于 OOM 前兆监控与基准归因）。[STABLE]
 * @param[out] liveBytes **累计分配字节**（可空）——⚠ **不是**「当前存活字节」，见 @warning。
 * @param[out] peakBytes **累计分配字节的峰值**（可空）——累计量单调不减 ⇒ 峰值**通常
 *         恒等于** `liveBytes`；`XfMem_ResetPeak` 复位后从 0 重新爬升 ⇒ **不等于**
 *         「存活字节峰值」。
 * @param[out] allocNums 累计分配次数（可空）。
 * @note 峰值只增不减，XF_Mem_ResetPeak 可复位（基准测试需要）。
 * @warning ⚠ **`liveBytes` 的实际语义 = 「进程启动以来累计分配的字节数」**（与
 *          `allocNums` 同款**累计**口径；且它**从不**被复位 —— 只有 `peakBytes`
 *          可经 `XfMem_ResetPeak` 复位）：XF 的 `XfMem_Free` **不带尺寸** ⇒ 实现
 *          **无法**在释放时递减累计量 ⇒ ⇒ **内存门禁不得把它当「峰值内存」引用**
 *          （须用进程 RSS）⇒ ⇒ 「存活字节」口径是**已知能力缺口**：要提供它，须给
 *          释放接口**带上尺寸**（**破坏性变更** ⇒ 须走公共头评审 + ABI 重基线）
 *          ⇒ 已登记（裁定 212 ⑧）。
 * @note **判据口径**：本接口适合回答「**这一段区间内分配了多少**」（用**差值**）与
 *       「**分配了几次**」，**不适合**回答「**现在占了多少**」（须用 RSS）。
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
 * @brief Arena 重置（used 归零，块全部保留供复用）。[STABLE]
 * @param[in] arena Arena。
 * @return XF_OK；arena 为 NULL 返回 XF_BAD_PARAM。
 * @note 这是**步末批量清理临时量**的主路径；复位后旧指针全部失效。
 *       块保留而非释放，是为了让下一步的分配不重新向宿主要内存——
 *       步内反复 alloc/free 是求解器最常见的性能陷阱之一。
 */
XfStatus XfArena_Reset(XfArena* arena);

/**
 * @brief 查询 Arena 统计。[STABLE]
 * @param[in]  arena Arena。
 * @param[out] stat  出参统计。
 * @return XF_OK；arena/stat 为 NULL 返回 XF_BAD_PARAM。
 */
XfStatus XfArena_Stat(const XfArena* arena, XfArenaStat* stat);

/**
 * @brief 复位堆峰值计数（基准测试专用）。[STABLE]
 * @return XF_OK。
 * @note 基准的"内存-时间"归因必须复位后重测，否则第二次运行永远显示首轮的
 *       峰值——这是基准工具最常见的一处假信号。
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
