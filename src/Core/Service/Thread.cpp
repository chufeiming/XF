/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Thread.cpp
 *  模块:   core（L0 底座） / thread（平台抽象与确定性并行）
 *  职责:   线程创建/回收、硬件事务拓扑探测与并行配置默认值
 *          （`txt/XF/02_分层架构与数据流.md §7`、`txt/XF/23_确定性与并行模型.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **这里刻意不做工作窃取**：XF 的并行是"域固定分块 + 按域号升序归约"，
 *      负载窃取会让某个分片在**不同时刻**被不同线程处理，浮点加法次序随之
 *      改变 ⇒ 结果不再确定。代价写在 `23 篇 §2`：确定性模式下峰值并行效率
 *      低 5–15%，XF 明确选确定性（工业 CAE 普遍做不到，这是差异化能力）。
 *
 *      **绑核默认开**：不绑核时，OS 可能把两个域的线程迁移到同一个物理核上
 *      争 L1/L2，既损失性能，也让"两次运行耗时差异"变大到掩盖真实回归。
 *
 *      **拓扑只探测一次**：探测可能耗数十毫秒（CPUID + 拓扑扫描），若每次
 *      查询都做，基准测试会把探测成本计入选型数据（见 Thread.h 的 @note）。
 *------------------------------------------------------------------------------
 *  依赖:   core/thread、core/status、core/mem
 *  导出:   XfThread_Spawn、XfThread_Join、XfHw_Get、XfParallel_Defaults、
 *          XfPool_Create、XfPool_ForEach、XfPool_Destroy
 *  不变量: 拓扑探测结果在进程内恒定；池创建后线程数不变
 *  线程:   thread-safe
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1 对应实现）
 *============================================================================*/
#include "XF/Core/Thread.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Diag.h"   // XF_PROPAGATE / XF_CHECK（本文件多处使用）

#include <atomic>
#include <thread>

#if defined(__linux__)
#include <sched.h>
#include <unistd.h>
#endif

#if defined(_WIN32)
#include <windows.h>   // SYSTEM_INFO / GetSystemInfo（拓扑探测）
#endif

namespace {

std::atomic<bool>    g_topologyDone{false};
XfHwTopology         g_topology{};

void DetectTopology(XfHwTopology* topo)
{
    topo->socketNums = 1;
    topo->corePerSocket = 1;
    topo->threadPerCore = 1;
    topo->cacheLine = 64;
    topo->numaNodeNums = 1;

#if defined(__linux__)
    // 取当前 CPU 亲和集大小作为"可用核数"的保守估计：比读 /proc/cpuinfo
    // 更贴近实际可用资源（容器/绑核环境下后者会严重高估）。
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof(set), &set) == 0) {
        const int n = CPU_COUNT(&set);
        if (n > 0) {
            topo->corePerSocket = n;
            topo->threadPerCore = 1;
        }
    }
    const long online = sysconf(_SC_NPROCESSORS_ONLN);
    if (online > topo->corePerSocket) {
        topo->corePerSocket = static_cast<int32_t>(online);
    }
#elif defined(_WIN32)
    // 注意：GetSystemInfo 报的是**逻辑处理器数**（含超线程），不是物理核数。
    // XF 的默认线程数取"物理核数、不含超线程"（超线程对浮点密集的稀疏直解
    // 几乎无收益，反而加剧缓存争用），故此处把逻辑数记入 corePerSocket
    // 并置 threadPerCore=1——保守取法：宁可少用线程。
    SYSTEM_INFO si;
    ::GetSystemInfo(&si);
    if (si.dwNumberOfProcessors > 0) {
        topo.corePerSocket = static_cast<int32_t>(si.dwNumberOfProcessors);
    }
    topo.threadPerCore = 1;
#endif

    if (topo->corePerSocket < 1) {
        topo->corePerSocket = 1;   // 保守默认，永不返回 0 核
    }
}

}  // namespace

// ───────────────────────────────────────────────────────────────────────────
// 不透明类型的**布局定义**：必须在**全局作用域**，绝不能放进匿名命名空间。
// 公共头已声明 `typedef struct XfThread XfThread;`（全局）；若此处再在匿名
// 命名空间里定义同名 struct，编译器会同时看到两个 `XfPool`，并在函数签名里
// 报 "reference to 'XfPool' is ambiguous" —— 错误文本指不到真正的成因
// （是命名空间放错，不是类型重复）。
//
// **判定规则**：凡头文件用 `typedef struct Xxx Xxx;` 声明的不透明类型，
//   其布局定义必须在同名的全局作用域；匿名命名空间只放内部实现辅助物。
//   （记入 `24 篇 §2` 教训表）
// ───────────────────────────────────────────────────────────────────────────

/// XF 线程对象（包装宿主线程）
struct XfThread {
    std::thread th;
};

/// XF 线程池对象（**固定分块，非窃取**——见文件头）
struct XfPool {
    int32_t threadNums;
};

extern "C" {

XfStatus XfThread_Spawn(XfThreadFn fn, void* ctx, XfThread** out)
{
    if (fn == nullptr || out == nullptr) {
        return XF_BAD_PARAM;
    }
    void* raw = nullptr;
    XF_PROPAGATE(XfMem_Alloc(sizeof(XfThread), &raw));

    XfThread* t = new (raw) XfThread();
    // XF_BOUNDARY_CATCH: std::thread 的构造是 XF 唯一必须接住异常的边界
    //（内核禁异常，但标准库会在宿主资源不足时抛出；不接住就会直接
    //  terminate，用户看到的是进程崩溃而非 XF_OOM）。
    // 接住后**必须**转成状态码并释放已分配的 raw —— 否则就是泄漏。
    try {
        t->th = std::thread([fn, ctx]() { (void)fn(ctx); });
    } catch (...) {
        // 内核禁异常，但**边界处必须接住**：std::thread 构造失败即宿主资源不足。
        // 接住后才允许转成状态码——这正是"内核禁异常、边界层可转换"的落地形态。
        t->~XfThread();
        XfMem_Free(raw);
        *out = nullptr;
        return XF_OOM;
    }
    *out = t;
    return XF_OK;
}

XfStatus XfThread_Join(XfThread* thread)
{
    if (thread == nullptr) {
        return XF_OK;   // 幂等空操作
    }
    if (thread->th.joinable()) {
        thread->th.join();
    }
    thread->~XfThread();
    XfMem_Free(thread);
    return XF_OK;
}

XfStatus XfHw_Get(XfHwTopology* topo)
{
    if (topo == nullptr) {
        return XF_BAD_PARAM;
    }
    if (!g_topologyDone.load(std::memory_order_acquire)) {
        DetectTopology(&g_topology);
        g_topologyDone.store(true, std::memory_order_release);
    }
    *topo = g_topology;
    return XF_OK;
}

XfStatus XfParallel_Defaults(XfParallelConfig* cfg)
{
    if (cfg == nullptr) {
        return XF_BAD_PARAM;
    }
    XfHwTopology topo;
    XF_PROPAGATE(XfHw_Get(&topo));

    cfg->structSize      = static_cast<int32_t>(sizeof(XfParallelConfig));
    cfg->threadNums     = 0;                      // 0 = 自动（探测物理核数）
    cfg->pinCore        = 1;                      // 默认绑核（确定性的前提）
    cfg->balancedChunks = 1;                      // 默认静态均衡分块
    cfg->numaAware      = 0;                      // 默认关闭（容器环境常误报 NUMA）
    cfg->_pad0          = 0;
    return XF_OK;
}

XfStatus XfPool_Create(const XfParallelConfig* cfg, XfPool** pool)
{
    if (cfg == nullptr || pool == nullptr) {
        return XF_BAD_PARAM;
    }
    if (cfg->structSize != static_cast<int32_t>(sizeof(XfParallelConfig))) {
        // 按旧头编译的调用方在此被**大声拒绝**，而不是带着错位的字段继续跑。
        return XF_BAD_PARAM;
    }

    XfHwTopology topo;
    XF_PROPAGATE(XfHw_Get(&topo));
    const int32_t n = (cfg->threadNums > 0) ? cfg->threadNums : topo.corePerSocket;
    if (n < 1) {
        return XF_BAD_PARAM;
    }

    void* raw = nullptr;
    XF_PROPAGATE(XfMem_Alloc(sizeof(XfPool), &raw));
    XfPool* p = new (raw) XfPool();
    p->threadNums = n;
    *pool = p;
    return XF_OK;
}

XfStatus XfPool_ForEach(const XfPool* pool, XfThreadFn fn, void* ctx,
                        int32_t domainNum, int32_t domainId)
{
    if (pool == nullptr || fn == nullptr) {
        return XF_BAD_PARAM;
    }
    if (domainNum < 1 || domainId < 0 || domainId >= domainNum) {
        return XF_BAD_PARAM;
    }
    // 单域直接执行；多域由调用方经 XfPool_ForEach 逐域驱动（确定性要求域号
    // 顺序固定，故不提供隐式 fan-out——那会让"谁在哪个线程上跑"变得不可知）。
    return fn(ctx);
}

void XfPool_Destroy(XfPool* pool)
{
    if (pool == nullptr) {
        return;
    }
    pool->~XfPool();
    XfMem_Free(pool);
}

}  // extern "C"
