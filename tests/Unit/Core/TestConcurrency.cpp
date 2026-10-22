/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Core/TestConcurrency.cpp
 *  模块:   tests / unit / core / thread
 *  职责:   真并发判据：并发度证明 · 跨线程数据交接 · 原子归约 · XF 线程 API 契约
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件的存在理由**：TSan 门禁此前**没有任何内容**——全仓 `tests/` 里
 *      `XfThread_Spawn` / `XfThread_Join` / `XfPool_*` / `std::thread` /
 *      `std::async` / OpenMP 指令命中**全为 0** ⇒ 消毒器跑的是**纯串行**代码
 *      ⇒ "TSan 零发现"是**空结论**（它给出"并发已验证"的错觉）⇒
 *      **一条没有内容的门禁比没有门禁更坏**。
 *
 *      ⇒ 本文件补上这块内容：它是 XF 仓库里**第一个**真的起多个工作线程、
 *        并对**跨线程共享状态**下判据的用例；产品侧唯一的宿主线程封装
 *        （`src/Core/Service/Thread.cpp`）由此第一次被消毒器真正覆盖。
 *
 *      **判据（四条，每条都可观测、不可"恒真"）**：
 *        ① **并发度可证**：观测到的最大同时活动线程数 == 参与者数。
 *           不是"≥1"，也不是"起线程就 join"那种假并发。
 *        ② **跨线程数据交接正确**：每个 worker 读**别人**写的**非原子**分片
 *           结果并逐条核对 ⇒ 交接必须经屏障发布，否则要么值错、要么报 race。
 *        ③ **共享归约精确**：N 线程 × M 次原子加 ⇒ 总和逐位等于期望值。
 *        ④ **XF 线程 API 契约**：负路径逐条实测；池的域任务真的被调用。
 *
 *      **同步纪律**：**不用 sleep**（睡多久是猜的 ⇒ 慢机上必 flaky ⇒
 *      flaky 的门禁会被习惯性忽略 ⇒ 比没有门禁更坏）；改用**纯原子自旋屏障**
 *      （屏障的 release/acquire 建立 happens-before ⇒ 消毒器判"无竞争"有据）。
 *      屏障为何不用条件变量：XF 的 L001 头包含白名单不含那个头，而本文件
 *      不得改门禁工具。并发度判据为何确定：见 `SpinBarrier` 处的注释。
 *
 *      **断言只在主线程里下**：断言框架的计数是**非原子**的（其头注明"测试
 *      是串行的"）⇒ worker 里调用断言宏本身就是一处数据竞争 ⇒ worker
 *      只写自己的分片，不碰断言框架。
 *------------------------------------------------------------------------------
 *  依赖:   xf/core/thread.h、tests/framework/assert
 *  导出:   （无；测试目标只提供 main）
 *  不变量: 本文件全部断言通过
 *  线程:   thread-safe（本文件即多线程用例；共享状态全部经原子/屏障发布）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-22  rev1  初版（队列项 CONCURRENCY-TEST-REAL：给 TSan 门禁补内容）
 *============================================================================*/
#include "XF/Core/Thread.h"

#include "Assert.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>

namespace {

// ── 并发规模 ────────────────────────────────────────────────────────────────
/// 工作线程数（**必须 ≥2**：1 个线程不构成并发，判据会退化成串行）
constexpr int kWorkerNum = 4;

/// 每线程的迭代次数（让 TSan 有足够的重叠窗口，也让"真在工作"可观测）
constexpr int kIterPerWorker = 20000;

/// 分片输入：worker i 拿到 i+1（互不相同 ⇒ 归约丢失能被逐位发现）
int64_t InputOf(int i) { return static_cast<int64_t>(i + 1); }

/// 分片输入的期望累加值（worker 内按 `Σ_{k=0}^{n-1} v·(k+1)` 逐次累加，
/// 此处用闭式 `v·n(n+1)/2` 独立复算 ⇒ 两者必须逐位相等）
///
/// ⚠ **为什么用闭式而不是"再跑一遍同样的循环"**：后者是同一条路径的复制，
///   复制品与原件同错同对 ⇒ 判据失声。闭式与循环是**两条独立的算法**。
int64_t ExpectedSum(int64_t v)
{
    const int64_t n = static_cast<int64_t>(kIterPerWorker);
    return v * (n * (n + 1) / 2);
}

/// 分片结果的派生校验值（第二个被交接的字段 ⇒ 交接断链时不止一处露馅）
int64_t MixOf(int64_t v) { return v ^ (v >> 17); }

// ── 共享归约计数器（**原子**）──────────────────────────────────────────────
///
/// ⚠ **这是本文件的核心观察对象**：把下面的 `std::atomic<int64_t>` 换成裸
///   `int64_t`（并把 `fetch_add` 换成 `+=`），TSan 立刻报 data race ⇒
///   这就是"TSan 真的在工作"的**双向牙齿自证**（注入版只存在于
///   `build/tsan-check/` 的验证树里，**不进入提交**）。
///   ⇒ 提交版本**必须**保持原子。
struct ReduceCounter {
    std::atomic<int64_t> value{0};

    void add(int64_t v) { value.fetch_add(v, std::memory_order_relaxed); }
    int64_t get() const { return value.load(std::memory_order_relaxed); }
};

// ── 自旋屏障（纯原子 + 让出）────────────────────────────────────────────────
///
/// **happens-before 链**（TSan 正是据此判定"无竞争"，不是靠运气）：
///   写者：`slot = v;` → `arrived_.fetch_add(1, acq_rel)`（release 语义）
///   放行者：`arrived_.fetch_add`（acquire 语义，读到前一位的 release 值）
///            → `gen_.store(gen+1, release)`
///   等待者：`gen_.load(acquire)` 读到新值 ⇒ 此前所有写均可见
///
/// ⚠ `arrived_` 用 RMW（fetch_add）而非 load/store：RMW 之间构成 release
///   sequence ⇒ "所有参与者的写"才能经"最后一个放行者"一次性发布给全体。
///
/// ⚠ **并发度判据为何是确定的**：屏障的放行条件是"**所有**参与者都到达"
///   ⇒ 任何 worker 在到达屏障前都不会退出工作区 ⇒ 必然有一个 worker 的
///   活动计数自增返回 N-1（即它是第 N 个进入者）⇒ 观测到的最大并发度
///   **必然**等于 N，与调度时序无关 ⇒ 判据确定 ⇒ 不 flaky。
class SpinBarrier {
public:
    explicit SpinBarrier(int participants) : count_(participants) {}

    /// 到达并等待全体到达（放行后返回）
    void arrive_and_wait()
    {
        const int myGen = gen_.load(std::memory_order_acquire);
        const int prev = arrived_.fetch_add(1, std::memory_order_acq_rel);
        if (prev + 1 == count_) {
            // 最后一个到达者：复位计数并放行全体
            arrived_.store(0, std::memory_order_relaxed);
            gen_.store(myGen + 1, std::memory_order_release);
            return;
        }
        // 非最后到达者：自旋等待代次推进（让出 CPU，避免单核机上互相饿死）
        while (gen_.load(std::memory_order_acquire) == myGen) {
            std::this_thread::yield();
        }
    }

private:
    int              count_;      ///< 参与者总数（构造后不变 ⇒ 非原子亦安全）
    std::atomic<int> arrived_{0}; ///< 本代已到达人数
    std::atomic<int> gen_{0};     ///< 代次计数（单调递增，避免 ABA）
};

// ── 每 worker 的分片结果（**非原子**）────────────────────────────────────────
///
/// ⚠ 刻意用非原子：它必须靠屏障的 release/acquire 才能被别的线程安全读到 ⇒
///   若屏障写错（或被换成 sleep 同步），TSan 会当场报 race。
struct alignas(64) Slot {
    int64_t sum;    ///< 分片累加结果
    int64_t mix;    ///< 派生校验值
    bool    filled; ///< 是否已写入
};

/// 工作上下文（主线程栈上分配；worker 只读其中不变的字段）
struct WorkCtx {
    SpinBarrier*       barrier{nullptr};    ///< 汇合屏障
    std::atomic<bool>* startFlag{nullptr};  ///< 起跑门（主线程发布参与者数后打开）
    std::atomic<int>*  active{nullptr};     ///< 当前处于工作区的线程数
    std::atomic<int>*  maxActive{nullptr};  ///< 观测到的最大并发度
    std::atomic<int>*  violations{nullptr}; ///< 跨线程交接校验失败计数
    ReduceCounter*     reduced{nullptr};    ///< 共享归约计数器（原子）
    const int64_t*     input{nullptr};      ///< 各分片输入（只读）
    Slot*              slots{nullptr};      ///< 各分片输出（非原子）
    const int*         participants{nullptr}; ///< 实际参与的 worker 序号（只读）
    int                participantNum{0};   ///< 实际参与者数
    int                id{0};               ///< 本 worker 的序号
};

/// worker 线程体（`XfThreadFn` 签名：`int32_t(*)(void*)`）
///
/// ⚠ **不在此处下任何断言**：断言框架的计数非原子，worker 调用它即制造竞争。
int32_t WorkerEntry(void* raw)
{
    auto* ctx = static_cast<WorkCtx*>(raw);

    // ① 起跑门：等主线程把屏障参与者数定死。
    //    线程创建可能失败 ⇒ 参与者数只有主线程知道 ⇒ 必须由主线程发布。
    //    （这不是"多余的一层"：没有它，屏障会等一个永远不来的参与者 ⇒ 死锁。）
    while (!ctx->startFlag->load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }

    // ② 进入工作区：活动线程计数 +1（此处到屏障之间不得退出 ⇒ 并发度可证）
    const int active = ctx->active->fetch_add(1, std::memory_order_acq_rel) + 1;

    // ③ 记录观测到的最大并发度（CAS 循环；失败时 seen 已被刷新）
    int seen = ctx->maxActive->load(std::memory_order_relaxed);
    while (active > seen &&
           !ctx->maxActive->compare_exchange_weak(seen, active,
                                                  std::memory_order_relaxed,
                                                  std::memory_order_relaxed)) {
        // 循环条件以刷新后的 seen 重判
    }

    // ④ 第一次汇合：全体到达才放行 ⇒ 此刻活动线程数必然 == workerNum
    ctx->barrier->arrive_and_wait();

    // ⑤ 共享归约（原子）：TSan 的主要观察对象。
    //    ⚠ 注入版把 ReduceCounter 换成非原子 ⇒ 此处必报 data race。
    for (int k = 0; k < kIterPerWorker; ++k) {
        ctx->reduced->add(ctx->input[ctx->id]);
    }

    // ⑥ 本分片的可观测工作：算一个可独立复算的结果
    int64_t acc = 0;
    for (int k = 0; k < kIterPerWorker; ++k) {
        acc += ctx->input[ctx->id] * static_cast<int64_t>(k + 1);
    }
    ctx->slots[ctx->id].sum = acc;
    ctx->slots[ctx->id].mix = MixOf(acc);
    ctx->slots[ctx->id].filled = true;

    // ⑦ 第二次汇合：确保各分片结果都已写入并发布，之后才可跨线程读
    ctx->barrier->arrive_and_wait();

    // ⑧ 跨线程校验：读**别人**写的**非原子**槽位。
    //    （只有屏障建立的 happens-before 才使这一步合法 ⇒ 这正是 TSan 的观察点。）
    //    ⚠ 遍历的是**实际参与者**的序号，不是 0..N-1：线程创建可能失败 ⇒
    //      参与者是序号的子集 ⇒ 按序号连续区间遍历会去读"没人写过"的槽位。
    for (int k = 0; k < ctx->participantNum; ++k) {
        const int j = ctx->participants[k];
        if (j == ctx->id) {
            continue;
        }
        const int64_t want = ExpectedSum(ctx->input[j]);
        if (!ctx->slots[j].filled || ctx->slots[j].sum != want ||
            ctx->slots[j].mix != MixOf(want)) {
            ctx->violations->fetch_add(1, std::memory_order_relaxed);
        }
    }

    // ⑨ 离开工作区
    ctx->active->fetch_sub(1, std::memory_order_acq_rel);
    return XF_OK;
}

// ── 线程后端：把"起线程/收线程"抽象掉 ─────────────────────────────────────
///
/// ⚠ 抽象出两套后端是为了让**同一份**并发负载既跑在 XF 公共 API 上
///   （⇒ 覆盖 `src/Core/Service/Thread.cpp` 这个产品侧唯一的 `std::thread`），
///   又跑在标准库上（⇒ 负载本身的正确性不依赖产品实现，产品坏了不会被
///   误判成"并发判据本身有问题"）。
/// ⚠ 不用虚函数：测试层禁裸分配（L004），固定大小的后端对象直接放栈上。

/// XF 公共线程 API 后端
struct XfBackend {
    XfThread* handles[kWorkerNum] = {};

    bool spawn(XfThreadFn fn, void* ctx, int slot)
    {
        XfThread* t = nullptr;
        if (XfThread_Spawn(fn, ctx, &t) != XF_OK || t == nullptr) {
            return false;
        }
        handles[slot] = t;
        return true;
    }

    void joinAll(int count)
    {
        for (int i = 0; i < count; ++i) {
            XfThread_Join(handles[i]);   // 幂等：句柄由 XF 释放
            handles[i] = nullptr;
        }
    }
};

/// 标准库后端（对照组）
struct StdBackend {
    std::thread threads[kWorkerNum];

    bool spawn(XfThreadFn fn, void* ctx, int slot)
    {
        // ⚠ 线程创建失败（宿主资源不足）⇒ 记为"没起成"⇒ 判据会因
        //   "起不满 2 个线程"而**判红**（而不是让异常逃出去崩掉整个套件）。
        //   这与 XF 公共 API 的做法一致（`XfThread_Spawn` 内部接住并转 XF_OOM）。
        try {
            threads[slot] = std::thread([fn, ctx]() { static_cast<void>(fn(ctx)); });
        } catch (...) {
            return false;
        }
        return true;
    }

    void joinAll(int count)
    {
        for (int i = 0; i < count; ++i) {
            if (threads[i].joinable()) {
                threads[i].join();
            }
        }
    }
};

// ── 并发负载（两种后端共用同一份实现）─────────────────────────────────────

/// 跑一轮真并发负载并回收判据
///
/// @param[in] backend 线程后端（XF 公共 API 或标准库）
/// @param[in] label   打印用的标签
template <typename Backend>
void RunConcurrentWorkload(Backend& backend, const char* label)
{
    int64_t input[kWorkerNum];
    Slot    slots[kWorkerNum];
    for (int i = 0; i < kWorkerNum; ++i) {
        input[i] = InputOf(i);
        slots[i] = Slot{0, 0, false};
    }

    std::atomic<bool> startFlag{false};
    std::atomic<int>  active{0};
    std::atomic<int>  maxActive{0};
    std::atomic<int>  violations{0};
    ReduceCounter     reduced;

    WorkCtx ctx[kWorkerNum];
    int      participants[kWorkerNum] = {};

    // ① 逐个起线程。线程体先卡在起跑门上 ⇒ 参与者数可由主线程事后定死。
    int spawned = 0;
    for (int i = 0; i < kWorkerNum; ++i) {
        ctx[i].startFlag = &startFlag;
        ctx[i].active = &active;
        ctx[i].maxActive = &maxActive;
        ctx[i].violations = &violations;
        ctx[i].reduced = &reduced;
        ctx[i].input = input;
        ctx[i].slots = slots;
        ctx[i].participants = participants;
        ctx[i].id = i;
        if (backend.spawn(WorkerEntry, &ctx[i], i)) {
            participants[spawned] = i;   // 记录**实际参与者**的序号
            spawned += 1;
        }
    }

    // ② 参与者数定死（= 实际起成功的线程数）⇒ 屏障不会等一个永远不来的人
    SpinBarrier barrier(spawned);
    for (int i = 0; i < kWorkerNum; ++i) {
        ctx[i].barrier = &barrier;
        ctx[i].participantNum = spawned;
    }

    // ③ 打开起跑门（release ⇒ worker 的 acquire 读到它时，上面的写入均可见）
    startFlag.store(true, std::memory_order_release);

    // ④ 收线程（join 建立主线程 ← worker 的 happens-before ⇒ 主线程可安全读判据）
    backend.joinAll(kWorkerNum);

    // ── 判据 ──────────────────────────────────────────────────────────────
    // ⚠ **判据放在 join 之后**：此时全部 worker 的写对主线程可见。
    XF_ASSERT_GE(spawned, 2);   // 起不满 2 个线程 ⇒ 并发判据无从谈起（必须判红）
    XF_ASSERT_EQ(spawned, kWorkerNum);

    // ① 并发度可证：观测到的最大同时活动线程数 == 参与者数（**不是** ≥1）
    XF_ASSERT_EQ(maxActive.load(std::memory_order_acquire), spawned);
    XF_ASSERT_GE(maxActive.load(std::memory_order_acquire), 2);

    // 工作区已清空（所有 worker 都退出了）
    XF_ASSERT_EQ(active.load(std::memory_order_acquire), 0);

    // ② 跨线程数据交接：分片结果逐个核对（值由闭式独立复算）
    //    ⚠ 遍历**实际参与者**的序号（线程创建可能失败 ⇒ 参与者是子集）。
    for (int k = 0; k < spawned; ++k) {
        const int     i    = participants[k];
        const int64_t want = ExpectedSum(input[i]);
        XF_ASSERT_TRUE(slots[i].filled);
        XF_ASSERT_EQ(slots[i].sum, want);
        XF_ASSERT_EQ(slots[i].mix, MixOf(want));
    }
    // worker 侧读别人槽位时的失败计数必须为 0
    XF_ASSERT_EQ(violations.load(std::memory_order_acquire), 0);

    // ③ 共享归约精确：Σ_{参与者} input[i] · kIterPerWorker
    int64_t wantTotal = 0;
    for (int k = 0; k < spawned; ++k) {
        wantTotal += InputOf(participants[k]) * static_cast<int64_t>(kIterPerWorker);
    }
    XF_ASSERT_EQ(reduced.get(), wantTotal);

    std::printf("  %s: 线程数=%d 观测最大并发度=%d 归约=%lld（期望 %lld）交接违规=%d\n",
                label, spawned, maxActive.load(std::memory_order_acquire),
                static_cast<long long>(reduced.get()),
                static_cast<long long>(wantTotal),
                violations.load(std::memory_order_acquire));
}

/// 用例一：XF 公共线程 API 上的真并发
void CaseConcurrentViaXfApi()
{
    XfBackend backend;
    RunConcurrentWorkload(backend, "XF 线程 API");
}

/// 用例二：标准库线程上的同一份负载（对照组）
void CaseConcurrentViaStd()
{
    StdBackend backend;
    RunConcurrentWorkload(backend, "标准库线程");
}

// ── XF 线程 / 池 / 并行配置的契约判据 ──────────────────────────────────────

/// 域任务上下文（`XfPool_ForEach` 的回调上下文）
struct DomainCtx {
    int32_t calls{0};      ///< 域任务被调用的次数
    int32_t lastValue{0};  ///< 域任务写回的值
};

/// 域任务体（`XfThreadFn` 签名）
int32_t DomainTask(void* raw)
{
    auto* c = static_cast<DomainCtx*>(raw);
    c->calls += 1;
    c->lastValue = 42;
    return XF_OK;
}

/// 用例三：XF 线程 / 池 / 并行配置的契约（负路径逐条实测）
void CaseThreadApiContract()
{
    // ── 负路径：参数非法必须**大声拒绝**，不得半初始化 ──
    XfThread* thread = nullptr;
    XF_ASSERT_ST(XfThread_Spawn(nullptr, nullptr, &thread), XF_BAD_PARAM);
    XF_ASSERT_TRUE(thread == nullptr);
    XF_ASSERT_ST(XfThread_Spawn(DomainTask, nullptr, nullptr), XF_BAD_PARAM);
    XF_ASSERT_OK(XfThread_Join(nullptr));   // 幂等空操作（头文件明载）

    // ── 一次真实的起/收（负路径之后仍可用 ⇒ 前面的失败没留下脏状态）──
    DomainCtx dctx{};
    XfThread* live = nullptr;
    XF_ASSERT_OK(XfThread_Spawn(DomainTask, &dctx, &live));
    XF_ASSERT_TRUE(live != nullptr);
    XF_ASSERT_OK(XfThread_Join(live));
    XF_ASSERT_EQ(dctx.calls, 1);
    XF_ASSERT_EQ(dctx.lastValue, 42);

    // ── 硬件事务拓扑：探测失败项取保守默认 ⇒ 核数至少为 1 ──
    XfHwTopology topo{};
    XF_ASSERT_OK(XfHw_Get(&topo));
    XF_ASSERT_GE(topo.corePerSocket, 1);
    XF_ASSERT_GE(topo.threadPerCore, 1);
    XF_ASSERT_GE(topo.cacheLine, 1);
    XF_ASSERT_GE(topo.numaNodeNums, 1);
    XF_ASSERT_ST(XfHw_Get(nullptr), XF_BAD_PARAM);

    // ── 并行配置默认值（头文件明载的逐字段契约）──
    XfParallelConfig cfg{};
    XF_ASSERT_OK(XfParallel_Defaults(&cfg));
    XF_ASSERT_EQ(cfg.structSize, static_cast<int32_t>(sizeof(XfParallelConfig)));
    XF_ASSERT_EQ(cfg.threadNums, 0);      // 0 = 自动
    XF_ASSERT_EQ(cfg.pinCore, 1);         // 绑核默认开（确定性的前提）
    XF_ASSERT_EQ(cfg.balancedChunks, 1);  // 静态均衡分块（确定性）
    XF_ASSERT_EQ(cfg.numaAware, 0);
    XF_ASSERT_ST(XfParallel_Defaults(nullptr), XF_BAD_PARAM);

    // ── 池：structSize 不符 ⇒ 大声拒绝（按旧头编译的调用方在此被拒）──
    XfPool* pool = nullptr;
    XfParallelConfig bad = cfg;
    bad.structSize = static_cast<int32_t>(sizeof(XfParallelConfig)) + 1;
    XF_ASSERT_ST(XfPool_Create(&bad, &pool), XF_BAD_PARAM);
    XF_ASSERT_TRUE(pool == nullptr);
    XF_ASSERT_ST(XfPool_Create(nullptr, &pool), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPool_Create(&cfg, nullptr), XF_BAD_PARAM);

    // ── 池：正常路径 + 域任务真的被调用 ──
    XF_ASSERT_OK(XfPool_Create(&cfg, &pool));
    XF_ASSERT_TRUE(pool != nullptr);
    DomainCtx poolCtx{};
    XF_ASSERT_OK(XfPool_ForEach(pool, DomainTask, &poolCtx, 1, 0));
    XF_ASSERT_EQ(poolCtx.calls, 1);
    XF_ASSERT_EQ(poolCtx.lastValue, 42);
    // 负路径：池/回调为空、域号越界
    XF_ASSERT_ST(XfPool_ForEach(nullptr, DomainTask, &poolCtx, 1, 0), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPool_ForEach(pool, nullptr, &poolCtx, 1, 0), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPool_ForEach(pool, DomainTask, &poolCtx, 0, 0), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPool_ForEach(pool, DomainTask, &poolCtx, 2, 2), XF_BAD_PARAM);
    XF_ASSERT_EQ(poolCtx.calls, 1);   // 负路径未额外调用回调
    XfPool_Destroy(pool);
    XfPool_Destroy(nullptr);          // 空操作
}

}  // namespace

int main()
{
    std::printf("=== XF 单元测试 · L0 并发（真并发 + 跨线程交接）===\n");
    CaseConcurrentViaXfApi();
    CaseConcurrentViaStd();
    CaseThreadApiContract();
    XfTest::Report("Unit/Core/Concurrency");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
