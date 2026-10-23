/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tools/bench/BenchMain.cpp
 *  模块:   tools / bench（性能基准驱动）
 *  职责:   基准套件注册、计时与基线比对的数据产出
 *          （`txt/XF/17_性能基准与验收.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **骨架期只交付"基准驱动器"，不交付基准用例**——这一区分是有意的：
 *      基准驱动器一旦和用例耦合，调整测量方法就要改用例代码，而用例代码
 *      往往是别人正在写的模块，耦合会制造合并冲突。驱动器独立演进。
 *
 *      **测量方法学的三条纪律全部在驱动器里强制**（否则靠每个用例自觉，
 *      迟早有人不照做）：
 *      ① 预热：先跑 `warmup` 轮再计时——首次触页的缺页延迟若计入基线，
 *         第二次运行的"回归"其实是首次运行的噪声。
 *      ② 采样取 min：线程抖动只会让耗时变长，不会变短，故 min 是最稳的统计量。
 *      ③ 峰值内存复位：`XfMem_ResetPeak` 必须在计时区**外**调用一次，
 *         否则第二次运行永远显示首轮的峰值——这是基准工具最常见的假信号。
 *
 *      **计时器用 steady_clock 而非 high_resolution_clock**：后者在部分
 *      Windows 实现上是系统时钟，NTP 校时会造成负的耗时。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h
 *  导出:   （无；工具目标只提供 main）
 *  不变量: 每个套件的样本数 ≥ warmup + 1；输出格式与基线文件严格一致
 *  线程:   non-thread-safe（串行驱动）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（基准驱动器；套件随子系统落地补齐）
 *============================================================================*/
#include "XF/XF.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

/// 单个基准套件的运行结果
struct SuiteResult {
    std::string name;
    double      bestMs;      ///< 最快样本（ms）
    double      medianMs;    ///< 中位样本（ms）
    int         samples;     ///< 样本数
    size_t      peakBytes;   ///< 峰值内存（字节）
};

/// 测量学配置（对应文件头三条纪律）
struct MeasureCfg {
    int warmup = 1;      ///< 预热轮数
    int repeats = 5;     ///< 计时轮数
};

std::vector<SuiteResult> g_results;

void RunSuite(const std::string& name, int (*body)(), MeasureCfg cfg)
{
    (void)XfMem_ResetPeak();

    for (int i = 0; i < cfg.warmup; ++i) {
        (void)body();
    }

    std::vector<double> samples;
    samples.reserve(static_cast<size_t>(cfg.repeats));
    for (int i = 0; i < cfg.repeats; ++i) {
        const auto t0 = Clock::now();
        (void)body();
        const auto t1 = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::milli>(t1 - t0).count());
    }

    std::sort(samples.begin(), samples.end());
    SuiteResult r;
    r.name      = name;
    r.bestMs    = samples.front();
    r.medianMs  = samples[samples.size() / 2];
    r.samples   = cfg.repeats;
    size_t peak = 0;
    // ⚠ **本列的语义与实现不一致 —— 登记于裁定 212 ⑧**：`XfMem_Stats` 的 live/peak
    //   是**累计分配量**口径（`XfMem_Free` 不带尺寸 ⇒ 从不递减）⇒ ⇒ 本列填的是
    //   「**累计分配字节**」，**不是**「峰值驻留内存」⇒ ⇒ 键名 `peak_bytes` 由
    //   `17 篇 §5.3` 的基线格式规定 ⇒ **键名不得擅改**；但该格式**承诺的语义**
    //   应为「真实峰值驻留字节」⇒ ⇒ 正确修法 = 改用 **RSS 高水位**（`VmHWM`）
    //   ⇒ ⇒ **随 G6 基线生成器（`tools/benchgate.py`，尚不存在）一并落地**，
    //   届时同批重生成 `docs/BENCH/current-bench.txt` ⇒ 本驱动是**占位骨架**，
    //   单独改它的语义只会制造「已修」的假象而门禁仍不可用。
    (void)XfMem_Stats(nullptr, &peak, nullptr);
    r.peakBytes = peak;
    g_results.push_back(r);
}

/// 占位套件：骨架期无实际分析用例，此处只验证驱动器自身可用。
/// ⚠ 它**不产生**任何可进基线的数字——基线文件里不会出现它的名字。
int PlaceholderSuite()
{
    XfHwTopology topo;
    (void)XfHw_Get(&topo);
    return 0;
}

}  // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    std::printf("# XF 基准（构型与硬件决定数字的可比性——跨机器的绝对速度对比无意义）\n");
    std::printf("# build: %s\n", XfBuild_Ask());
    std::printf("# method: warmup=%d repeats=%d stat=min/median\n", 1, 5);

    RunSuite("core/topo-probe", PlaceholderSuite, MeasureCfg{});

    for (const auto& r : g_results) {
        std::printf("suite=%s best_ms=%.4f median_ms=%.4f samples=%d peak_bytes=%zu\n",
                    r.name.c_str(), r.bestMs, r.medianMs, r.samples, r.peakBytes);
    }
    return 0;
}
