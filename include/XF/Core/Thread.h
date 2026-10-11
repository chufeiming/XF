/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Thread.h
 *  模块:   core（L0 底座） / thread（平台抽象与确定性并行）
 *  职责:   平台线程抽象、确定性并行域与归约顺序约定
 *          （`txt/XF/02_分层架构与数据流.md §7`、`txt/XF/23_确定性与并行模型.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **并行是内核的一部分，不是宿主的事**：Abaqus/LSDYNA 允许用户直接开
 *      N 线程而不承诺结果一致；Fluent 的域分解结果随分块数变化。XF 反过来——
 *      **默认即确定性**：同一输入 + 任意线程数 ⇒ 逐位相同的输出。
 *      为此本层禁掉三件常被当作"优化"的东西：①按线程动态负载窃取
 *      （造成浮点归约顺序随时间变化）；②无序容器遍历后直接喂给浮点累加；
 *      ③线程数参与任何数值公式的分支。
 *      代价写在 `23 篇 §2`：确定性会让峰值并行效率低 5–15%，我们选确定。
 *
 *      **并行域（Domain）是本层的核心抽象**：XF 的并行单位是"域"而非"线程"。
 *      一个域拥有自己的场向量分片与 halo 交换权柄；线程只是执行域的手段。
 *      这样做的收益是：①确定性只依赖域划分（固定不变），与执行它的线程数
 *      无关；②未来的分布式扩展（域跨进程/跨节点）不需要改上层任何一行。
 *
 *      **本头不含互斥原语**：内核热路径的并行全部是"分片写 + 归约"，不需要锁；
 *      需要锁的地方（诊断 Sink、宿主回调）一律在边界层，由宿主自负其责
 *      （`01 篇 §5`：最小权限，XF 不代管宿主的线程策略）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status
 *  导出:   XfThreadFn、XfThread、XfThread_Spawn/XfThread_Join、XfHwTopology、
 *          XfHw_Get、XfPool、XfPool_Create/XfPool_ForEach/XfPool_Destroy、
 *          XfParallelConfig、XfParallel_Defaults
 *  不变量: 线程数 ≥1；域划分对同一输入恒定；归约顺序按域号升序
 *  线程:   thread-safe（除标注 ctx-confined 者）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1：Core 契约层冻结）
 *============================================================================*/
#ifndef XF_CORE_THREAD_H
#define XF_CORE_THREAD_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 线程体函数（宿主实现；XF 不代管其同步）
/// @param[in] ctx 线程上下文，回调期有效。
/// @return 线程级结果码 XF_OK 表示成功（XF 不解释具体值，仅透传）。
typedef int32_t (*XfThreadFn)(void* ctx);

/// 宿主线程句柄（布局私有，仅经 XF 访问器使用）
typedef struct XfThread XfThread;

/**
 * @brief 启动一个宿主线程。[STABLE]
 * @param[in]  fn  线程体。
 * @param[in]  ctx 线程上下文，回调期有效。
 * @param[out] out 出参线程句柄（XF 分配，XF_Thread_Join 释放）。
 * @return XF_OK；fn 为 NULL 或 out 为 NULL 返回 XF_BAD_PARAM。
 * @warning 线程创建失败返回 XF_OOM（宿主资源不足），**不返回半初始化句柄**。
 */
XfStatus XfThread_Spawn(XfThreadFn fn, void* ctx, XfThread** out);

/**
 * @brief 等待线程结束并释放其句柄。[STABLE]
 * @param[in] thread 线程句柄；NULL 为无操作（立即返回）。
 * @return XF_OK；thread 为 NULL 返回 XF_OK（幂等空操作）。
 */
XfStatus XfThread_Join(XfThread* thread);

/**
 * @brief 硬件事务拓扑快照。[STABLE]
 * @note 结构体成员用 `///<` 尾随注释（见 `01 篇 §3.2.1`），故此处不再逐字段
 *       写 `@param`——它是**出参**结构而非入参，由 `XfHw_Get` 的 `@param[out]`
 *       说明语义。
 */
typedef struct XfHwTopology {
    int32_t socketNums;    ///< 物理 CPU 插槽数（NUMA 域数）
    int32_t corePerSocket; ///< 每插槽物理核数
    int32_t threadPerCore; ///< 每核硬件线程数
    int32_t cacheLine;     ///< 缓存行字节数（探测值；未知时 64）
    int32_t numaNodeNums;  ///< NUMA 节点数；单节点为 1
} XfHwTopology;

/**
 * @brief 取硬件事务拓扑。[STABLE]
 * @param[out] topo 出参拓扑（恒以有效值填充，探测失败项取保守默认）。
 * @return XF_OK；topo 为 NULL 返回 XF_BAD_PARAM。
 * @note **只探测一次并缓存**（首次调用可能耗数十毫秒的 CPUID/拓扑扫描）。
 *       基准测试须在计时区外先调用一次预热，否则会把探测成本计入选型数据。
 */
XfStatus XfHw_Get(XfHwTopology* topo);

/// 确定性并行配置 [STABLE]
typedef struct XfParallelConfig {
    int32_t structSize;        ///< **首字段，必须 == sizeof(XfParallelConfig)**（属 ABI）
    int32_t threadNums;       ///< 线程数；0 表示自动（= 物理核数，不含超线程）
    int32_t pinCore;           ///< 1 = 绑核（绑核是确定性的前提，强烈建议开）
    int32_t balancedChunks;   ///< 1 = 静态均衡分块（确定性）；0 = 动态调度（非确定性）
    int32_t numaAware;         ///< 1 = 按 NUMA 亲和分配域；0 = 忽略 NUMA
    int32_t _pad0;             ///< 显式填充至 8 字节对齐
} XfParallelConfig;

/**
 * @brief 初始化默认并行配置（填充 structSize 与全部字段）。[STABLE]
 * @param[out] cfg 出参配置。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 */
XfStatus XfParallel_Defaults(XfParallelConfig* cfg);

/// 线程池（XF 自持；与宿主线程池解耦以便确定性与优先级控制）[STABLE]
typedef struct XfPool XfPool;

/**
 * @brief 创建线程池。[STABLE]
 * @param[in]  cfg  并行配置（structSize 须等于 sizeof(XfParallelConfig)）。
 * @param[out] pool 出参池。
 * @return XF_OK；cfg/pool 为 NULL 返回 XF_BAD_PARAM；结构大小不符返回
 *         XF_BAD_PARAM（**按旧头编译的调用方在此被大声拒绝**，见 Mem.h 同源说明）。
 * @note 池内线程数固定，创建后不可变——变线程数会改变归约顺序，破坏确定性。
 */
XfStatus XfPool_Create(const XfParallelConfig* cfg, XfPool** pool);

/**
 * @brief 在线程池上执行一个并行域任务。[STABLE]
 * @param[in] pool     池。
 * @param[in] fn       域任务（被每个域各调用一次）。
 * @param[in] ctx      任务上下文，回调期有效。
 * @param[in] domainNum 域总数（≥1）。
 * @param[in] domainId  域序号（0 .. domainNum-1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；任务返回非 XF_OK 则原样返回。
 * @note 任务体内部**必须只写自己域内的分片**；跨域写是数据竞争，
 *       TSan 门禁（`01 篇 §2 G7`）会当场判红。
 */
XfStatus XfPool_ForEach(const XfPool* pool, XfThreadFn fn, void* ctx,
                        int32_t domainNum, int32_t domainId);

/**
 * @brief 销毁线程池（等待全部任务完成后返回）。[STABLE]
 * @param[in] pool 池；NULL 为无操作。
 */
void XfPool_Destroy(XfPool* pool);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_THREAD_H */
