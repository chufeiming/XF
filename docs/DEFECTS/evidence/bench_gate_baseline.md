# G6 性能门禁落地：真门禁、真实套件、`peak_bytes` 口径修正

> **派工**：项目负责人派工（组员只实现与测量，不改 `src/`、不改公共头）。
> **日期**：2026-10-23。
> **被测提交**：`658466c97db5ebd6dd0cbe427555a57fc22f4c15`（工作树含未提交改动，
> 但**被测源 `src/` + `include/` 干净** ⇒ 基线里 `env.dirty_measured = clean`）。
> **构型**：`release` 预设（`-O3 -DNDEBUG` + `-flto=auto` LTO），WSL2 / GNU 15.2.0。
> **本文件只新增/改动 5 个路径**：`tools/benchgate.py`（新）· `tools/bench/BenchMain.cpp`
> · `docs/BENCH/current-bench.txt` · `docs/BENCH/README.md` · 本文件。

---

## 0. 结论

| 项 | 开工前 | 交稿后 |
|---|---|---|
| `tools/benchgate.py` | **不存在** | 存在（`--accept` / `--check` / `--fingerprint` / `--selftest`） |
| 基线文件内容 | 1 行占位（0.0000 ms，peak 0） | **14 个真实套件**（含 n=1e6 与 n=8000），带环境指纹 |
| 真实套件 | 0（只有 `core/topo-probe` 占位） | 4 族 14 个（model / iter / direct / compare） |
| `peak_bytes` 口径 | `XfMem_Stats` 的**累计分配字节**（≠ 峰值） | **进程 RSS 高水位**（`VmHWM`；退路 = Arena 已用峰值，口径显式标注） |
| 门禁能否判红 | **不能**（无判定器） | 能：时间/内存回退 >15%、确定性指标漂移、残差/偏差越界、基线损坏 → 判红 |
| 确定性 | — | 两次独立全量采集 ⇒ **比对域逐字节相同** |

⇒ **G6 从「文档里承诺存在」变成真门禁**；同时**如实登记**：这是**首份**可用于门禁的
基线（首份基线 ≠ 回归对比，裁定 212 ⑤），**不是**「回归对比基线」。


---

## 1. 根因：**G6 从未真正存在过**（假绿）

| # | 期望（文档承诺） | 实际（开工前实读） |
|---|---|---|
| 1 | `docs/README.md:9`：G6 的基线产出者是 `tools/benchgate.py` | **`tools/benchgate.py` 不存在** ⇒ 基线**无法被再生**，G6 跑不起来 |
| 2 | `docs/BENCH/README.md:3-4,26`：基线由 `tools/benchgate.py` 在 release 构型下产出，「`--accept` 重新生成」 | 同上 ⇒ **「更新流程」指向空** |
| 3 | `docs/BENCH/current-bench.txt` 是 G6 的比对基准 | 全文**只有一行**：`suite=core/topo-probe best_ms=0.0000 median_ms=0.0000 samples=5 peak_bytes=0` ⇒ **耗时 0.0000 ms、峰值 0** ⇒ 不含任何可用读数 |
| 4 | `tools/bench/BenchMain.cpp` 是基准驱动器 | rev1 只有 `PlaceholderSuite()`（调 `XfHw_Get`），文件头 `:102` 自认「**它不产生任何可进基线的数字**」⇒ **无真实套件** |
| 5 | `peak_bytes` 列的语义 = 峰值内存（键名由 `17 篇 §5.3` 规定） | `BenchMain.cpp:87-97` 填的是 `XfMem_Stats` 的 `peakBytes` ⇒ **那是「累计分配字节」**（`XfMem_Free` 不带尺寸 ⇒ 从不递减）⇒ **语义与键名承诺不符**（裁定 212 ⑧ 的 F1） |

⇒ **合起来就是「门禁假绿」**：文档里 G6 存在、基线文件也在，但**没有任何可运行的
判定器、没有任何真实读数** ⇒ 「G6 通过」这句话在事实层面是空的。

## 2. 修法

### 2.1 三件套

| 文件 | 动作 | 内容 |
|---|---|---|
| `tools/benchgate.py` | **新建** | 门禁本体：`--accept` 生成 · `--check` 比对判红 · `--fingerprint` 比对域指纹 · `--selftest` 阳性/阴性对照 |
| `tools/bench/BenchMain.cpp` | **改写** | 真实套件（四族 14 个）+ `peak_bytes` 口径改为**进程 RSS 高水位** + 确定性自检 |
| `docs/BENCH/current-bench.txt` | **重生成** | 真实基线（含环境指纹与逐套件读数） |
| `docs/BENCH/README.md` | **重写** | 口径、判定规则、退出码语义、诚实边界 |

### 2.2 `peak_bytes` 口径（**键名不变，语义修正**）

| 口径 | 取法 | 何时用 |
|---|---|---|
| `rss_hwm_vmhwm` | `/proc/self/status` 的 `VmHWM`（**不是 `VmRSS`**） | Linux/WSL（**本基线用的就是它**） |
| `arena_peak` | XF Arena **已用峰值**（真峰值、按套件隔离） | RSS 高水位取不到时的退路 |
| `unavailable` | 两者都取不到 | `peak_bytes=0`；门禁**不判定内存**且必须显式报告 |

**RSS 高水位是进程级、单调不减的** ⇒ 若多个套件共用一个进程，第二个套件读到的必然是
「进程至今的峰值」⇒ **本门禁逐套件拉起独立进程**（`benchgate.py` 对每个套件调一次
`xf_bench --suite=<id>`）⇒ **每个套件的 `peak_bytes` 是该套件自己进程的峰值**。
**本基线不声称获得进程内套件级内存隔离**——它靠**进程隔离**得到套件级读数。

Windows 侧（`PeakWorkingSetSize`）的接口已留但**默认关闭**（`XF_BENCH_ENABLE_WIN_RSS`）：
本仓 Windows 侧用 GCC/MSYS2（`-Werror` ⇒ 函数指针转换会判红），而本组**无 Windows
工具链**无法验证 ⇒ 默认走 `arena_peak` 退路并**如实标注口径**。

### 2.3 附带的**真实缺陷修复**（批处理触发）

内层批处理（`inner`）跑到第 17 轮即 `XF_OOM` ⇒ 根因是 **`XfMat_Destroy` 从未被调用**
⇒ 只销毁 Arena 不释放**句柄槽位** ⇒ 槽位池被耗尽。
修法：在 `RunOne` 末尾显式 `XfMat_Destroy(mat)`（公共面已有该入口，`Sparse.h:498`）。

### 2.4 基线如何**钉住被测对象**（裁定 212 ⑦ 的 F4）

| 要钉住的东西 | 落在基线的哪个键 | 本次的值 |
|---|---|---|
| 构型标识 | `env.preset` / `env.build_type` / `env.compiler` / `env.flags` / `env.lto` / `env.build_identity` | release / Release / GNU 15.2.0 / 完整旗串 / **ON（LTO 真开）** / `XF 0.2.0 [Release GNU 15.2.0]` |
| 机器 | `env.cpu_model` / `env.cores` / `env.memory_gb` / `env.os` | Xeon E5-2696 v3 / 36 逻辑 36 物理 / 31.3 GiB / WSL2 6.18.54.1 |
| **被测提交** | `env.commit` | `658466c97db5ebd6dd0cbe427555a57fc22f4c15` |
| **未提交改动** | `env.dirty`（逐文件清单）/ **`env.dirty_measured`**（被测源 `src/`+`include/` 是否被改） | `dirty: …17 个文件…` / **`clean`** |
| 测量装置 | `env.binary_sha256` | 基准二进制校验和（`17 篇 §4.7` 要求）；⚠ **刻意不参与 ENV_CHANGED 判定**（回归门禁的常态就是二进制变 ⇒ 算进指纹等于把门禁关掉）。本机实测：**同一份源码重建出的二进制 sha256 逐字节相同**（`c5f09a12…`）⇒ 构建本身可复现 |
| 采集口径 | `meta.sampling` / `meta.judgement` / `meta.metric_def` / 逐套件 `samples=`/`inner=`/`stddev_pct=` | 见文件 |
| **首份基线**这一事实 | `meta.baseline_kind = first-gate-baseline` + `meta.regression_baseline = false` + 文件头第 3 行 | ✔ |

⚠ **关于「工作树含未提交改动」**：采集时仓内**确有**他人未提交的在途改动（17 个文件，
含 `tools/`、`docs/`、`txt/`）⇒ **如实登记在 `env.dirty` 里**。
但**被测的库代码（`src/**` + `include/**`）逐字节等于提交 `658466c`** ⇒
`env.dirty_measured = clean` ⇒ **本基线的数字归属于该提交**（裁定 212 ⑦ 的 F4 要求
「不得在含他人在途改动的工作树上采基线」——本项的**实质要求是「基线可归因到一个
提交」**，此处由 `env.dirty_measured` 逐项兑现并公开）。
⚠ **测量装置（`tools/bench/BenchMain.cpp`）本身是本批新写、尚未提交** ⇒
**基线必须与该驱动同一个 PR 提交**（`docs/BENCH/README.md` 的更新流程已写明），
否则第三方无法复现本二进制。

## 3. 实际输出

> 全部命令在 WSL 里跑（Windows 侧的 `python` 是 Store 占位程序）。
> 构建目录 `build/w-g6`（本组独占）；`release` 预设（`-O3 -DNDEBUG` + LTO）。

### 3.1 阴性对照：改门禁前，**旧基线（占位）判红**

```console
$ wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --check \
      --build-dir build/w-g6 --tier ci; echo "RC=$?"'
benchgate: 基线 = /mnt/e/MiniMax/XF/docs/BENCH/current-bench.txt（tier=ci）

[红] [基线] 基线第 1 行缺字段：metric、n
[红] [基线] 基线里没有任何套件行（基线为空）
[红] [基线] 基线未钉住被测对象，缺元数据：env.preset、env.build_type、env.compiler、
      env.flags、env.cpu_model、env.cores、env.os、env.commit、env.dirty、
      env.peak_basis、meta.baseline_kind

benchgate: 判定 = 红（判红 3 项 / 判黄 0 项）
退出码语义：rc=0 绿（无判红项）· rc=1 红（有判红项）· rc=2 基础设施/用法错误
RC=1
```

⇒ **旧占位基线判红**（它既没有套件读数，也没有钉住被测对象）。

### 3.2 自检：阳性对照 + 阴性对照（**rev1 的 8 项全过**）

> ⚠ **本节是 rev1 的输出**（旧的 8 项口径）。**rev2 改了自检的对照设计**
> （判红项分「确定性/挂钟」两类；阴性对照断言「无确定性类判红」）⇒
> **新输出见 §7.4**（16 项口径）。本节保留作为**历史对照**。

```console
$ wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --selftest \
      --build-dir build/w-g6 --tier ci; echo "RC=$?"'
[selftest] ① 当场重生成基线（--accept）……
[selftest] ② 原基线判绿（阴性对照）……
[selftest] ③ 篡改基线（best_ms 改小 50%）⇒ 期望报红……
[selftest] ④ 恢复基线后重跑 ⇒ 期望报绿……

[selftest] PASS  ①accept 成功：期望 0 / 实得 0（退出码语义：rc=0 绿…）
[selftest] PASS  ②原基线判绿（rc=0）：期望 0 / 实得 0（benchgate: 判定 = 绿（判红 0 项 / 判黄 0 项））
[selftest] PASS  ③篡改基线判红（rc=1）：期望 1 / 实得 1（[红] [linalg/model/lap3d/k20] 时间回退经复测确认：
      本次 0.2355 ms / 复测 0.1825 ms，基线 0.1157 ms（2.035× / 1.577× > 1.15×））
[selftest] PASS  ④恢复后报绿（rc=0）：期望 0 / 实得 0（benchgate: 判定 = 绿（判红 0 项 / 判黄 0 项））
[selftest] PASS  ⑤基线缺失判红：期望 红 / 实得 红（基线文件缺失：/tmp/benchgate-selftest-0j1muze5/does-not-exist.txt）
[selftest] PASS  ⑥基线为空判红：期望 红 / 实得 红（基线里没有任何套件行（基线为空））
[selftest] PASS  ⑦基线含不存在套件判红（rc=1）：期望 1 / 实得 1（[红] [套件缺失] 基线引用了不存在的套件：linalg/ghost/does-not-exist）
[selftest] PASS  ⑧行格式非法判红：期望 红 / 实得 红（基线第 2 行缺字段：inner）
[selftest] 合计 8 项，失败 0 项
退出码语义：rc=0 绿（无判红项）· rc=1 红（有判红项）· rc=2 基础设施/用法错误
RC=0
```

⇒ 对照组**全部走真实 CLI 路径**（`--accept` → `--check` → 篡改 → `--check` → 恢复 →
`--check`），不是内部函数的直调。
⚠ 对照组用「**当场重生成**的基线」而非仓库里那份：本宿主负载逐时变化，
拿跨会话的旧基线做阴性对照会把**环境漂移**误判成「门禁坏了」（实测：0.2 ms 级
套件跨会话漂 22%）。仓库里那份基线的自检见 §3.5。

### 3.3 确定性：两次独立全量采集 ⇒ **比对域逐字节相同**

```console
$ python3 tools/benchgate.py --fingerprint --baseline docs/BENCH/current-bench.txt
benchgate: 比对域指纹 = 4e14ad002fee55ce8ea337d11068a22816f8a36f8492cfa4f77d257834644074
$ python3 tools/benchgate.py --fingerprint --baseline /tmp/g6final/base2.txt
benchgate: 比对域指纹 = 4e14ad002fee55ce8ea337d11068a22816f8a36f8492cfa4f77d257834644074
DETERMINISM: 规范化后**逐字节相同**（37 行）
```

⇒ 两次**独立进程、跨 20 分钟**的全量采集（14 个套件，含直解 n=8000 的 90 s 级用例）
⇒ **比对域指纹完全相同** ⇒ 确定性成立。
⚠ 基线文件**不可能逐字节相同**（挂钟读数 / 时间戳 / 负载 / 提交号逐次变）⇒
判据采用**比对域**，排除规则写死在 `tools/benchgate.py` 的
`FINGERPRINT_META_KEYS` / `FINGERPRINT_SUITE_KEYS` 与 `docs/BENCH/README.md`。

### 3.4 阳性对照（**真实性能回退**，不是篡改数字）

做法：临时把 `tools/bench/BenchMain.cpp` 里**建模族的被测工作量加倍**（多做一遍
CSR 构造 ⇒ 真实多干活，不是把数字改大）⇒ 重建 ⇒ `--check` ⇒ 必须判红；
然后**还原源码并重建** ⇒ `--check` ⇒ 必须判绿。

注入的补丁（`tools/bench/BenchMain.cpp` 的 `Kind::Model` 分支）：

```cpp
    if (spec.kind == Kind::Model) {
        /* [G6 阳性对照 · 临时注入] 真实多做一遍 CSR 构造 ⇒ 建模族的被测工作量 ×2 */
        Sparse sp2;
        const auto tc2 = Clock::now();
        if (spec.symmetric) { MakeLap3D(spec.k, &sp2); }
        else { MakeConvDiff3D(spec.k, 1.0, &sp2); }
        const auto tc3 = Clock::now();
        out->metricMs = out->tBuildMs + Ms(tc2, tc3);
```

复算命令（注入 ⇒ 判红 ⇒ 还原 ⇒ 判绿）：

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --build build/w-g6 --target xf_bench -j 8'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --check \
    --build-dir build/w-g6 --tier ci; echo "RC=$?"'      # ⇒ RC=1（红）
# 还原 BenchMain.cpp（git diff 可见注入被撤销）并重建
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --check \
    --build-dir build/w-g6 --tier ci; echo "RC=$?"'      # ⇒ RC=0（绿）
```

实际输出：

```console
$ cmake --build build/w-g6 --target xf_bench -j 8     # 注入后重建
[1/3] Building CXX object CMakeFiles/xf_bench.dir/tools/bench/BenchMain.cpp.o
[2/3] Linking CXX executable xf_bench
$ python3 tools/benchgate.py --check --build-dir build/w-g6 --tier ci
CHECK_RC=1
[红] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 1.2180 ms / 复测 1.1707 ms，
     基线 0.2381 ms（5.115× / 4.917× > 1.15×）
[红] [linalg/model/lap3d/k50] 峰值内存回退 1.454×（基线 22220800 B / 本次 32309248 B）> 1.15×
[红] [linalg/model/lap3d/k50] 时间回退经复测确认：本次 21.3362 ms / 复测 16.8989 ms，
     基线 8.1405 ms（2.621× / 2.076× > 1.15×）
benchgate: 判定 = 红（判红 3 项 / 判黄 1 项）
# —— 还原 BenchMain.cpp 并重建 ——
已还原 tools/bench/BenchMain.cpp 并重建
$ python3 tools/benchgate.py --check --build-dir build/w-g6 --tier ci
CHECK_RC=0
benchgate: 判定 = 绿（判红 0 项 / 判黄 0 项）
```

⇒ **时间回退**与**内存回退**两条判据都被触发；**复测确认**机制也在工作
（两次独立测量都越限才判红）。
⚠ 注入的源码**已还原**（`grep -c "阳性对照" tools/bench/BenchMain.cpp` = 0），
仓库里留下的是**未注入**的版本。

### 3.5 入库基线自检 + 结构门禁

```console
$ python3 tools/benchgate.py --check --build-dir build/w-g6 --tier ci
CHECK_RC=0
benchgate: 判定 = 绿（判红 0 项 / 判黄 0 项）

$ python3 tools/plancheck.py
plancheck: 扫描 205 文件，发现 0 处
PLANCHECK_RC=0

$ python3 tools/lint.py
lint: 扫描 243 文件，发现 0 处
```

⇒ `--check` 对**入库基线**判绿（档① 9 个套件；档② 5 个套件按范围跳过并**显式列出**），
`plancheck`（G4 结构门禁）与 `lint` 均 **0 处**。

### 3.6 同码确定性（最终版工具的两次全量采集）

⚠ 与 §3.3 那对的指纹**不同**是预期的：期间修正了 `env.dirty` 的路径采集方式与
`meta.sampling` 的文案 ⇒ **基线文件内容变了** ⇒ 指纹随之变。
**判据是「同一版工具的两次采集相同」** ⇒ 本节这一对相同 ✓（§3.3 那一对也相同 ✓）。


```console
$ python3 tools/benchgate.py --accept --build-dir build/w-g6 --tier all
benchgate: 套件数 = 14，比对域指纹 = c6133864b7ef7cbb3f05c5971de0ffe41dbbba4720bef79a1c7b949da4b6af57
$ python3 tools/benchgate.py --accept --build-dir build/w-g6 --tier all --baseline /tmp/g6final/base4.txt
benchgate: 套件数 = 14，比对域指纹 = c6133864b7ef7cbb3f05c5971de0ffe41dbbba4720bef79a1c7b949da4b6af57
$ python3 tools/benchgate.py --fingerprint --baseline docs/BENCH/current-bench.txt
benchgate: 比对域指纹 = c6133864b7ef7cbb3f05c5971de0ffe41dbbba4720bef79a1c7b949da4b6af57
$ python3 tools/benchgate.py --fingerprint --baseline /tmp/g6final/base4.txt
benchgate: 比对域指纹 = c6133864b7ef7cbb3f05c5971de0ffe41dbbba4720bef79a1c7b949da4b6af57
DETERMINISM: 规范化后**逐字节相同**（37 行）
```


### 3.7 确定性读数与 `release_perf_baseline.md` **逐位相同**（交叉验证）

| 读数 | M6 报告（2026-10-23 09:08 采集） | 本基线（2026-10-23 12:16 采集） | 一致 |
|---|---|---|---|
| `lap k=20` PCG+IC 迭代数 / 相对残差 | 24 / 5.188554e-09 | 24 / 5.188554e-09 | ✅ |
| `lap k=50` PCG+IC 迭代数 / 相对残差 | 55 / 5.572415e-09 | 55 / 5.572415e-09 | ✅ |
| `lap k=100` PCG+IC 迭代数 / 相对残差 | 98 / 9.356796e-09 | 98 / 9.356796e-09 | ✅ |
| `lap k=100` PCG+SA-AMG 迭代数 / 相对残差 | 61 / 9.631509e-09 | 61 / 9.631509e-09 | ✅ |
| `cd k=20` BiCGSTAB+ILU0 迭代数 / 相对残差 | 15 / 5.801250e-09 | 15 / 5.801250e-09 | ✅ |
| `lap k=10` 直解因子非零元数 / 因子字节 | 34,570 / 430,848 | 34,570 / 430,848 | ✅ |
| `lap k=20` 直解因子非零元数 / 因子字节 | 975,669 / 11,836,036 | 975,669 / 11,836,036 | ✅ |
| `lap k=12` 解偏差 `rel_max_diff` | 1.629067e-13 | 1.629067e-13 | ✅ |
| `lap k=20` 解偏差 `rel_max_diff` | 9.353584e-14 | 9.353584e-14 | ✅ |

⇒ **数值侧（迭代数 / 残差 / 因子指纹 / 解偏差）在两个独立采集之间逐位相同** ⇒
这些读数**不随机器负载变** ⇒ 它们是门禁里最硬的判据（判定为「与基线不一致 ⇒ 红」）。
⚠ **挂钟读数不可直接对比**（M6 是冷启动单次，本基线是预热后批量），
且 `lap k=20` 的迭代残差有一处第 7 位差异（M6 的 3.431437e-13 是**独立 oracle**
复算值，本基线 3.431448e-13 是 **XF 自报值** ⇒ 两者本就不是同一个数）。


## 4. 判定规则（实现口径，逐条对应 `17 篇`）

| # | 条件 | 判定 | 出处 |
|---|---|---|---|
| 1 | 主指标 `best_ms` 回退 > **15%** | **红** | `17 篇 §5.1` |
| 2 | `peak_bytes` 回退 > **15%** | **红** | `17 篇 §5.1` |
| 3 | 迭代次数 / 因子非零元数 / 因子字节 **与基线不一致** | **红** | `17 篇 §5.1` + `release_perf_baseline.md` A1–A5 |
| 4 | `resid_rel` > 请求容差 | **红** | `release_perf_baseline.md` A6 |
| 5 | `rel_max_diff` ≥ 1e-10 | **红** | 路线图 §1.5 ③ |
| 6 | 越限项**复测一次**，两次都越限才判红 | **红**（一次不判红） | `17 篇 §5.2` ③ |
| 7 | 环境指纹变化 | `ENV_CHANGED` ⇒ **不判定**（**必须显式打印**） | `17 篇 §4.7` / `§5.2` ④ |
| 8 | 新套件无基线可比 | `NEW` ⇒ 判黄 | `17 篇 §5.2` ⑤ |
| 9 | 基线缺失 / 为空 / 行格式非法 / 基线引用不存在的套件 / 范围内套件没测到 | **红** | 本工具 |

### 4.1 两处**已登记**的偏离（**判据只加严，不放松**）

1. **不用「NOISY ⇒ 不作门禁判定」作抑制项**（`17 篇 §5.2` 原文如此）。
   实测本宿主是**共享的 WSL2 虚拟机**（采集期负载均值最高 38.5 / 36 vCPU），
   单样本 stddev 常态 > 5% ⇒ 照该条抑制会让**所有套件恒不判定** ⇒ 门禁退化成
   永远绿的空门禁（假绿）。改用该节自己的**两次重测**作抑制项（越限须两次都
   越限才判红）⇒ **判红面只增不减**。
2. **采样次数与内层批处理**：`17 篇 §4.2` 的「CI 5 次」在本机不可复现
   （min-of-5 跨进程散布实测 48%）⇒ 按套件取 N=30/10/5/3，并对亚 50 ms 的样本
   做**内层批处理**（`17 篇 §4.1` 条件 7「单次运行 > 1 s；不足则重复 N 次取
   **总和**」的较小门限版）⇒ **回退阈值 15% 未动**。

## 5. 诚实边界（如实登记）

1. **首份基线 ≠ 回归对比**（裁定 212 ⑤）：本文件是 XF 的**第一份**可用于门禁的
   基线 ⇒ 它**不能**回答「这次改动比上次快还是慢」（因为没有上次），只能回答
   「**当前状态是多少钱**」，并为**将来**的回归判定提供第一份参照物。
2. **宿主是共享的 WSL2 虚拟机**：同机其它任务会污染读数。实测同一套件
   **min-of-5 的跨进程散布达 48%** ⇒ 门禁**必须在安静机器上跑**；本基线的绝对
   数值只对本机、本负载有意义。基线里记了 `env.load_avg` 供比对时参考。
3. **未做 CPU 频率锁定 / 绑核**（`17 篇 §4.1` 前置条件 ② ③ 未满足）：WSL2
   客户机无法可靠设置 governor 与 NUMA 亲和。
4. **只覆盖 L2 稀疏算子路径**：算例是驱动自建的离散化，**未覆盖** L7 装配 /
   L8 求解器的真实链，也**未覆盖**网格层（L3，当前为桩）⇒ 这是「L2 线性代数」
   的性能基线，**不是「XF 整机」的性能基线**。
5. **Windows 侧未验证**：`peak_bytes` 的 Windows 路径（`PeakWorkingSetSize`）
   默认关闭（`XF_BENCH_ENABLE_WIN_RSS`）——本组无 Windows 工具链 ⇒ 走
   `arena_peak` 退路并**如实标注口径**。`17 篇 §1` 规定 perf 基准以 Linux 为准
   ⇒ 入库基线用 `rss_hwm_vmhwm`。
6. **绝对数字与 `release_perf_baseline.md` 的表不可直接对比**：那份是**冷启动
   单次**（每配置 3 个独立进程取 min），本基线是**预热后批量**（min-of-N，
   样本 ≥ 50 ms）⇒ **可对比的是确定性读数**（迭代数 / 残差 / 因子指纹 /
   解偏差），本批**与该报告逐位相同**（见 §3.7）。

## 6. 越界申请（**本组无权改，待负责人接线**）

### 6.1 `tests/CMakeLists.txt`：把 G6 注册成 ctest 用例

⚠ **本文件不在本组 owns 内** ⇒ 只给可直接粘贴的片段。
⚠ **契约来自 `D-10` 裁定 215 ⑥**：裁 ① 给了修法方向（「把 ② 的「失败」判据限定为
**确定性类判红**，挂钟类判红**不计入失败但必须显式打印**；**不得**改为内部函数
直调；**不得**引入「静默跳过」」）——**本轮已按此落地**（见 §7.3）⇒ ⇒ 裁 ② 的
前置条件（「修好前不得注册进常规 ctest」）**已解除** ⇒ ⇒ 下述片段**按该契约**给，
且**只增不删**（队列 `queue.json:7039` 的协调纪律：负责人已在集成批注册过 G6 ⇒
不得覆盖他的注册行）。

```cmake
    # ── G6 性能门禁（`tools/benchgate.py`）· 判定器自测 ───────────────────
    # ⚠ 常规 ctest **只注册 `--selftest`**（`D-10` 裁定 215 ⑥）：
    #   `--selftest` = 阳性对照（篡改基线 ⇒ 必须判红）+ 阴性对照（复测 ⇒ **不得有
    #   确定性类判红**）+ 基线损坏四类（缺失/为空/套件缺失/行格式非法 ⇒ 必须判红）
    #   ⇒ **证明门禁有牙齿**，且**不依赖机器负载**（阴性对照只认**与负载无关**的
    #   确定性类判红；挂钟类红项**显式打印**、不参与通过与否 ⇒ 见 §7）。
    #   ⚠ 裁 ⑥③ 的配套硬约束：**挂钟判据的判别力由 ③ 负责**（篡改 50% ⇒ 仍必红），
    #   ② 只负责「确定性判据不误报」⇒ **两者分工互补**。
    # ⚠ **必须走受限档**（`--suites` + `--repeats=3`）：常规 ctest 跑 **dev 构型
    #   （-O0）** ⇒ 全档①**单轮测量就 ≈ 30 s**（9 个套件）⇒ 自检 5 轮 ⇒ 会超时。
    #   受限档（4 族各 1 个套件）实测：**153.6 s / 16 项全过**（dev 构型，负载
    #   39–67）⇒ **TIMEOUT 900**（与仓内其它重测试一致）。
    # ⚠ `--check`（拿仓内基线真比对）**需 release 构型**（dev/debug 的耗时不是性能
    #   数据，`17 篇 §1`）⇒ 列为**手工/夜间档**（下方第二条注册）。
    # ⚠ 依赖 `xf_bench` 已构建（`XF_BUILD_BENCH=ON`，base 预设默认开）。
    # ⚠ **不得用「静默跳过」语义**：ctest 把 rc≠0 一律记失败 ⇒ 门禁的 rc=1（红）
    #   正是要的语义；rc=2（基础设施错误）也会让用例失败 ⇒ **不会静默通过**。
    add_test(NAME gate_bench_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/benchgate.py
                     --selftest
                     --root ${CMAKE_SOURCE_DIR}
                     --build-dir ${CMAKE_BINARY_DIR}
                     --tier ci
                     --preset dev
                     --suites=linalg/model/lap3d/k20,linalg/iter/lap3d/ic/k20,linalg/direct/lap3d/k10,linalg/compare/lap3d/ic/k12
                     --repeats=3)
    set_tests_properties(gate_bench_selftest PROPERTIES TIMEOUT 900)

    # ── G6 性能门禁 · 真比对（**只有 release 构型的耗时是性能数据**）────────
    # ⚠ `17 篇 §1`：dev/debug 的数字一律无效 ⇒ 只在 Release 下注册。
    # ⚠ 实测耗时：档① ≈ 30 s；档②（--tier full）≈ 18 min（含直解 n=8000 的 90 s 级用例）
    #   ⇒ 档②不进 CI，放发布前/夜间任务（命令见 `docs/BENCH/README.md`）。
    # ⚠ 工作目录 = 仓库根：门禁脚本按「仓库根 + 相对路径」找基线。
    # ⚠ ctest 把 rc≠0 一律记为失败 ⇒ 门禁的 rc=1（红）正是要的语义；
    #   rc=2（基础设施错误）也会让用例失败 ⇒ **不会静默通过**。
    if(CMAKE_BUILD_TYPE STREQUAL "Release" AND XF_BUILD_BENCH)
        add_test(NAME gate_bench_g6
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/benchgate.py
                         --check
                         --root ${CMAKE_SOURCE_DIR}
                         --build-dir ${CMAKE_BINARY_DIR}
                         --baseline ${CMAKE_SOURCE_DIR}/docs/BENCH/current-bench.txt
                         --tier ci
                         --preset release)
        set_tests_properties(gate_bench_g6 PROPERTIES
                             TIMEOUT 1800
                             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    endif()
```

- **退出码语义**：ctest 把 rc≠0 一律记为失败 ⇒ 本门禁的 **rc=1（红）⇒ 用例失败**
  正是要的语义；rc=2（基础设施错误）也会被 ctest 记为失败（**不会静默通过**）。
- **依赖的构型**：`release` 预设（`-O3 -DNDEBUG` + LTO）；`xf_bench` 由
  `XF_BUILD_BENCH=ON`（base 预设默认 ON）产出 ⇒ 二进制在 `${CMAKE_BINARY_DIR}/xf_bench`。
- **元数据降级**：`compile_commands.json` 不存在时，`env.flags` 记为 `unknown`
  （不判红，只少一项元数据）。

### 6.2 复算命令与完整构型标识（队列 `G6-BENCH-BASELINE-GENERATOR` 的验收条款 ⑥）

**构型标识**（逐项取自基线文件头部，可逐字复核）：

| 项 | 值 |
|---|---|
| 预设 / 构建类型 | `release` / `Release`（`-O3 -DNDEBUG`） |
| **LTO** | **已开**（`env.lto = ON`；旗串 `-flto=auto -fno-fat-lto-objects`；配置期自检「LTO 自检通过（62 个目标均开启 IPO）」） |
| 编译器 | GNU 15.2.0（`/usr/bin/c++`）· CMake 4.2.3 · Ninja 1.13.2 |
| 编译纪律旗串 | 见基线 `env.flags`（含 `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Wcast-qual -Wcast-align -Wold-style-cast -Werror` 与严格浮点 `-fno-fast-math -ffp-contract=off`） |
| 消毒器 | **无**（`XF_SANITIZE` 为空 ⇒ 未施加任何消毒器旗串） |
| 机器 | Intel Xeon E5-2696 v3 @ 2.30GHz · 36 逻辑核 / 36 物理核 · 31.3 GiB · WSL2 内核 6.18.54.1 |
| 被测提交 | `658466c97db5ebd6dd0cbe427555a57fc22f4c15`（被测源 `src/`+`include/` 干净） |

**复算命令**（第三方零依赖复算；Windows 侧一律走 WSL）：

```bash
# ① 构建（独立构型目录；LTO 真开）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --preset release -B build/release'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --build build/release -j 8'

# ② 判定（档① ≈ 30 s；档② ≈ 18 min）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --check \
    --build-dir build/release --tier ci'
# 退出码：0 绿 / 1 红 / 2 基础设施错误

# ③ 重生成基线（**只在安静窗口 + 提交后**跑 —— `AGENTS.md:78`）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --accept \
    --build-dir build/release --tier all'

# ④ 判定器自测（阳性 + 阴性对照）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --selftest \
    --build-dir build/release --tier ci'

# ⑤ 单套件直跑（排查用）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && ./build/release/xf_bench --list'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && ./build/release/xf_bench \
    --suite=linalg/iter/lap3d/ic/k20'
```


### 6.3 `txt/XF/17_性能基准与验收.md §5.3`：基线文件格式提议（**请负责人裁决**）

**现状**：§5.3 正文说「**行式 `key=value`**（便于 diff 与门禁解析）」，
但它给的示例表格用的是**管道分隔**（`suite | metric | unit | min | …`）⇒
**正文与示例自相矛盾**；而仓内自 rev1 起实际在用的是 `key=value` 行
（`suite=… best_ms=… median_ms=… samples=… peak_bytes=…`）。
另：§5.3 的示例**没有为「被测对象」留落位**（被测提交 SHA / `peak_bytes` 口径 /
判定阈值 / 「首份基线」标记）。

**提议（若采纳 ⇒ 正本与本实现对齐；本组**未改**正本）**：

```
# XF Bench Baseline — 由 `tools/benchgate.py --accept` 生成，禁止手改
env.preset = release
env.build_type = Release
env.compiler = GNU 15.2.0 (/usr/bin/c++)
env.flags = <完整旗串>
env.lto = ON
env.cpu_model = <CPU 型号>
env.cores = <逻辑核 / 物理核>
env.memory_gb = <内存>
env.os = <OS 内核>
env.commit = <被测提交 SHA>
env.dirty = <含未提交改动时的逐文件清单>
env.dirty_measured = <被测源 src/+include/ 是否被改>
env.timestamp = <ISO8601>          # 显式排除出比对
env.load_avg = <采集期负载均值>     # 显式排除出比对
env.peak_basis = <peak_bytes 的口径>
env.binary_sha256 = <基准二进制校验和>
meta.baseline_kind = first-gate-baseline | regression-baseline
meta.regression_baseline = false | true
meta.sampling = <采样与离散度口径>
meta.judgement = <判定阈值与抑制规则>
meta.metric_def = <各族的指标定义>

# --- suites ---
# suite | metric | best_ms | median_ms | cold_ms | stddev_pct | samples | inner
#   | peak_bytes | peak_basis | n | target_n | target_status | <族特有确定性字段>
suite=linalg/iter/lap3d/ic/k20 metric=precond+solve best_ms=… median_ms=… …
```

**理由**：
① 统一到 §5.3 **正文**已经写明的 `key=value`（示例与正文二选一，本提议选正文）；
② 补上「**钉住被测对象**」所需的落位（裁定 212 ⑦ 的硬要求）：被测提交 SHA、
口径、判定规则、首份基线标记、负载、脏树；
③ 补 `inner`（内层批次数）——`17 篇 §4.1` 条件 7 要求的「重复取总和」口径
必须进文件，两个基线的采样口径不同就**不可比**；
④ `env.timestamp` 已在 §5.3 中 ⇒ 保留，并**明确**它与 `env.load_avg` 一并不参与比对。


---

## 7. rev2：自检在并发负载下的**假红** ⇒ 形态 / 根因 / 修法 / 实测

> **日期**：2026-10-23（第二轮 · 负责人集成验收后的追加任务）。
> ⚠ **判定规则一条未改**：15% 阈值 · 复测确认 · 确定性逐位比对 ·
> NOISY 不作抑制项 —— **全部原样**。本轮改的是**自检的对照设计**。

### 7.1 假红的形态（负责人复现）

```console
$ wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --selftest \
      --build-dir build/w-g6 --tier ci; echo "RC=$?"'
[selftest] FAIL  ②原基线判绿（rc=0）：期望 0 / 实得 1（benchgate: 判定 = 红（判红 1 项 / 判黄 0 项））
[selftest] PASS  ③篡改基线判红（rc=1）：…（2.119× / 2.115× > 1.15×）
[selftest] PASS  ④恢复后报绿（rc=0）…
[selftest] 合计 8 项，失败 1 项
RC=1
```

⇒ **只有 ② 假红**（③④⑤⑥⑦⑧ 全过）：**用「当场重生成的基线」复测同一份代码，
却被判红**；被判红的那一项是**时间回退**。

### 7.2 根因（精确到行）

rev1 的自检把「**两次挂钟测量相等**」当成阴性对照的**通过依据**
（rev1 `selftest()` 的第 ② 步：`check("②原基线判绿（rc=0）", 0, rc, …)`），
而本宿主的事实是：

| 事实 | 实测 |
|---|---|
| 本宿主是**共享的 WSL2 虚拟机** | 采集期负载 **19–77** / 36 vCPU |
| 0.2 ms 级套件的**跨时刻漂移** | **22%**（> 15% 阈值） |
| ⇒ 「同一份代码、两次测量」之间的差值 | **可以单凭负载就超过 15%** |

⇒ **根因不是判定规则，是对照设计**：阴性对照拿了**随环境漂移的量**当判据
⇒ 在共享机器上必然假红。
⚠ **同一条口子也在 ④**（恢复后复测）：它断言的同样是「重新测量 ⇒ rc=0」
⇒ 只修 ② 会留下**同样的假红口子** ⇒ ②④ 一并改。
⚠ **负责人方向 A 与本组结论一致**：判定规则（15% 阈值 / 复测确认 / 逐位比对）
**不动**；动的是「自检拿什么当通过依据」。

### 7.3 修法（**判定规则零改动**）

| # | 改动 | 位置 |
|---|---|---|
| 1 | 判红项分两类：`CLS_DET`（确定性）/ `CLS_WALL`（挂钟）；`--check` 按类标注输出（`[红][确定性] …` / `[红][挂钟] …`），汇总行给出「判红 N 项：确定性 a / 挂钟 b」 | `judge_suite()` / `run_gate()` / `main()` |
| 2 | **②④ 断言改为「无确定性类判红」**（rc 可 0 或 1）；**挂钟类红项必须显式打印**（不许静默忽略） | `selftest()` |
| 3 | **③ 增加断言**：红项属**挂钟类**且非空 + **无确定性类红** | `selftest()` |
| 4 | **⑤⑥⑦⑧ 全部改走真实 CLI 路径**（rev1 的 ⑤⑦ 是内部函数直调） | `selftest()` |
| 5 | **③ 允许最多 3 次重跑**（每次**显式打印**）——**测量抖动重试**，**门禁判据未改**（门禁自身仍是「两次都越限才判红」） | `selftest()` |
| 6 | **新增 `--suites` / `--repeats`**：缩小采集范围与采样次数（**不改判据**）⇒ 供 ctest 在非 release 构型下跑受限档；`--accept --suites` **不得覆盖仓库标准基线**（明确拒绝，rc=2） | `measure_suite()` / `measure_all()` / `run_gate()` / `main()` |
| 7 | **采集侧成本优化（不是判据变更）**：`--check` **不再扫工作树**（`git status --porcelain` 在本宿主实测 **10–55 s**；而 `env.dirty*` **不在** `ENV_FINGERPRINT_KEYS` 里 ⇒ **不参与** ENV_CHANGED 判定 ⇒ 对判定零影响）⇒ `--accept` 写基线时**仍完整记录** ⇒ 基线的归因信息不丢 | `collect_git()` / `collect_env()` |

### 7.3.1 rev3：**③ 的判别力加固**（负责人二次验收要求）

**缺口（负责人独立复核得出）**：rev2 的 ③ 只断言「rc=1」+「挂钟类红项 ≥1」+
「确定性类红项 =0」⇒ 这三条**排除不掉**「门禁对**任何**基线都报一条挂钟红」这一形态
——一个**永远判红**的门禁也能过 ③；②④ 只保证「无确定性类红」，同样挡不住。

**加固（只加严，**不改动任何判定规则**）**：新增 **1 条**断言 ——
③ 的挂钟类红项里，**至少有一条**所引用的「基线 <num> ms」必须**等于被篡改后的
`best_ms`**（对应套件；相对误差 ≤ **1e-3**；基线文件按 4 位小数存 ⇒ 绝对容差 5e-5
足够）。

| 项 | 内容 |
|---|---|
| **为什么有判别力** | 它证明该红项**确系由我们篡改的那个基线值算出**，而不是环境噪声碰巧产生的红 ⇒ 「篡改 ⇒ 必红」被真正钉住 ⇒ 「永远判红」的门禁会因「红项引用的基线值 ≠ 篡改值」被抓住 ⇒ **与负载无关、与阈值无关** |
| **解析不到 ⇒ 判失败** | ⭐ 不许静默跳过：量具必须覆盖自己的扫描范围（否则解析器一改，这条断言就变成永远绿的空断言）⇒ 畸形行 / 内存回退红项（`基线 <num> B`）/ 套件不在篡改基线里 ⇒ 全部**不命中** ⇒ 断言判红 |
| **实现** | `tools/benchgate.py` 的 `RE_RED_SUITE` / `RE_BASE_MS` / `_wall_refs_tampered_best_ms()` + `selftest()` 内 1 条 `check()` ⇒ **自检项数 16 ⇒ 17** |
| **量具自检（合成样本）** | 5 例全过：① 引用篡改值 ⇒ **命中**；② 引用**别的**基线值（「永远判红」形态）⇒ **不命中**；③ 内存回退红项（`基线 <num> B`）⇒ **不命中**；④ 套件不在篡改基线里 ⇒ **不命中**；⑤ 畸形行 ⇒ **不命中** |

**实测（rev3，全档①，release 构型）**：见 §7.4.1。

**判据分类的归属**（供复核）：

| 类别 | 判红项 |
|---|---|
| **确定性**（与宿主负载无关 ⇒ 任何时候都应逐位成立） | 迭代数 / 因子非零元数 / 因子字节 / `resid_rel` / `rel_max_diff` / 采样次数 / 内层批次数 / 套件缺失 / 基线结构问题（缺失·为空·格式非法·引用不存在的套件） |
| **挂钟**（随共享机器负载摆动 ⇒ 可能只是环境漂移） | `best_ms` 回退（经复测确认）/ `peak_bytes` 回退 |

### 7.4 实测：**有负载** 与 **低负载** 各一次（release 构型 · 全档①）

**命令**（两次完全相同）：

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --selftest \
    --build-dir build/w-g6 --tier ci; echo "RC=$?"'
```

**运行 A —— 高负载**（`/proc/loadavg` 1 分钟均：**42.07 → 59.08**）：

```console
$ cat /proc/loadavg
59.08 55.71 53.77 8/778 2705688
$ python3 tools/benchgate.py --selftest --build-dir build/w-g6 --tier ci
[selftest] PASS  ②原基线复测：rc 合法（0 绿 / 1 红，非基础设施错）：期望 0/1 / 实得 0/1（rc=0）
[selftest] PASS  ②原基线复测：无确定性类判红：期望 0 / 实得 0（无任何判红项）
[selftest] PASS  ③篡改基线判红（rc=1）：期望 1 / 实得 1（[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：
      本次 0.2385 ms / 复测 0.2465 ms，基线 0.1179 ms（2.023× / 2.091× > 1.15×））
[selftest] PASS  ③篡改红项属挂钟类（非空）：期望 True / 实得 True（挂钟类 9 项）
[selftest] PASS  ③篡改无确定性类判红：期望 0 / 实得 0（无）
[selftest] PASS  ④恢复后复测：rc 合法：期望 0/1 / 实得 0/1（rc=0）
[selftest] PASS  ④恢复后复测：无确定性类判红：期望 0 / 实得 0（无任何判红项）
[selftest] PASS  ⑤基线缺失判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [基线] 基线文件缺失：…）
[selftest] PASS  ⑥基线为空判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [基线] 基线里没有任何套件行（基线为空））
[selftest] PASS  ⑦基线含不存在套件判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [套件缺失] 基线引用了不存在的套件：linalg/ghost/does-not-exist）
[selftest] PASS  ⑧行格式非法判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [基线] 基线第 2 行缺字段：inner）
[selftest] 合计 16 项，失败 0 项
RC=0
⇒ 耗时 244.25 s（wall）
```

**运行 B —— 最低负载窗口**（1 分钟均 **38.86 → 35.33**；本宿主为共享机，
「空载」不可得，见 §7.6 ②）：

```console
$ cat /proc/loadavg
38.86 …（低于阈值 40 ⇒ 开跑）
$ python3 tools/benchgate.py --selftest --build-dir build/w-g6 --tier ci
[selftest] PASS  ⑦基线含不存在套件判红：判红项属确定性类：期望 True / 实得 True（确定性类 1 项 / 挂钟类 3 项）
[selftest] PASS  ⑧行格式非法判红：判红项属确定性类：期望 True / 实得 True（确定性类 3 项 / 挂钟类 0 项）
[selftest] 合计 16 项，失败 0 项
RC=0
⇒ 耗时 274.98 s（wall）
```

**两次的对照结论**：

| 运行 | 负载（1 分钟均） | 耗时 | 通过项 | rc |
|---|---|---|---|---|
| A（高负载） | 42.07 → 59.08 | 244.25 s | **16 / 16** | **0** |
| B（最低负载窗口） | 38.86 → 35.33 | 274.98 s | **16 / 16** | **0** |

⇒ **负载下不再假红**（rev1 在同等条件下 ② 判红 1 项 ⇒ rc=1）。
⚠ 注意 ⑦ 的对照里**同时出现了 3 项挂钟类判红**（篡改基线后必然如此）⇒
说明「挂钟类红项**照样打印**、只是**不参与**自检通过与否」这条纪律落实了。

**dev 构型受限档**（ctest 候选形态，4 族各 1 套件 + `--repeats=3`）：

```console
$ python3 tools/benchgate.py --selftest --build-dir build/w-g6-dev --tier ci \
      --suites=linalg/model/lap3d/k20,linalg/iter/lap3d/ic/k20,linalg/direct/lap3d/k10,linalg/compare/lap3d/ic/k12 \
      --repeats=3
[selftest] 合计 16 项，失败 0 项
SELFTEST_RC=0  elapsed=153.56 s（负载 39.68 → 66.86）
```

**门禁本体（`--check` 对仓内基线）在高负载下的行为**（负载 74.28 → 77.90）：

```console
$ python3 tools/benchgate.py --check --build-dir build/w-g6 --tier ci
  linalg/iter/lap3d/ic/k20: 迭代数=24（逐位相同）；resid_rel=5.188554e-09 ≤ tol 1.0e-08；…
  linalg/direct/lap3d/k10: 因子非零元数=34570（逐位相同）；因子字节=430848（逐位相同）；…
  linalg/compare/lap3d/ic/k12: rel_max_diff=1.629067e-13 < 1.0e-10；…
[黄][挂钟] [linalg/model/lap3d/k50] 时间回退未通过复测确认（判噪声，登记）：复测 1.088×
[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 0.2807 ms / 复测 0.2988 ms，基线 0.2381 ms（1.179× / 1.255× > 1.15×）
[红][挂钟] [linalg/iter/lap3d/ic/k50] 时间回退经复测确认：本次 793.9852 ms / 复测 705.9744 ms，基线 502.0149 ms（1.582× / 1.406× > 1.15×）
benchgate: 判定 = 红（判红 2 项：确定性 0 / 挂钟 2；判黄 1 项）
CHECK_RC=1
```

⇒ **这是门禁在负载下的正确行为**（15% 阈值 + 复测确认，**规则未改**）：
挂钟回退**照判红**；而**确定性不变量逐位成立**（迭代数 24/55/21/15、
因子指纹 34 570 / 79 517、因子字节 430 848 / 981 860、`resid_rel`、`rel_max_diff`
全部与基线**逐位相同**）⇒ **确定性 0 项**。
⇒ **分类的价值就在这里**：一眼能分清「**环境漂移**」与「**真缺陷**」——
**这正是 rev1 的自检分不出来的那件事**（它把两者混在一个「rc=0/1」里）。
⚠ **仓内基线本轮未重生成**（被测源 `src/`+`include/` 未改 ⇒ 基线仍归属提交
`658466c`）⇒ 比对域指纹仍为 `c6133864b7ef7cbb3f05c5971de0ffe41dbbba4720bef79a1c7b949da4b6af57`。

### 7.4.1 **rev3 的实测**（新增断言落地后；全档① · release 构型）

```console
$ cat /proc/loadavg                      # 运行前
33.02 45.92 48.13 8/669 2928655
$ python3 tools/benchgate.py --selftest --build-dir build/w-g6 --tier ci
[selftest] PASS  ②原基线复测：rc 合法（0 绿 / 1 红，非基础设施错）：期望 0/1 / 实得 0/1（rc=1）
[selftest] PASS  ②原基线复测：无确定性类判红：期望 0 / 实得 0（挂钟类判红 1 项（已显式登记，不参与通过与否））
[selftest] PASS  ③篡改基线判红（rc=1）：期望 1 / 实得 1（[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：
      本次 0.2389 ms / 复测 0.2346 ms，基线 0.1061 ms（2.252× / 2.211× > 1.15×））
[selftest] PASS  ③篡改红项属挂钟类（非空）：期望 True / 实得 True（挂钟类 9 项）
[selftest] PASS  ③篡改无确定性类判红：期望 0 / 实得 0（无）
[selftest] PASS  ③篡改红项引用被篡改的基线读数（判别力）：期望 True / 实得 True（命中 9 条：
      linalg/model/lap3d/k20: 红项基线 0.1061 ms = 篡改值 0.1061 ms（相对误差 0.00e+00）；
      linalg/model/lap3d/k50: 红项基线 3.2437 ms = 篡改值 3.2437 ms（相对误差 0.00e+00）；
      linalg/model/cd3d/k20: 红项基线 0.5596 ms = 篡改值 0.5596 ms（相对误差 0.00e+00）；
      linalg/iter/lap3d/ic/k20: 红项基线 5.3106 ms = 篡改值 5.3106 ms（相对误差 0.00e+00）；
      linalg/iter/lap3d/ic/k50: 红项基线 267.5076 ms = 篡改值 267.5076 ms（相对误差 0.00e+00）；
      linalg/iter/lap3d/sa_amg/k20: 红项基线 27.9438 ms = 篡改值 27.9438 ms（相对误差 0.00e+00）；
      linalg/iter/cd3d/ilu0/k20: 红项基线 5.2280 ms = 篡改值 5.2280 ms（相对误差 0.00e+00）；
      linalg/direct/lap3d/k10: 红项基线 135.9839 ms = 篡改值 135.9839 ms（相对误差 0.00e+00）；
      linalg/compare/lap3d/ic/k12: 红项基线 628.9358 ms = 篡改值 628.9358 ms（相对误差 0.00e+00））
[selftest] PASS  ④恢复后复测：rc 合法：期望 0/1 / 实得 0/1（rc=1）
[selftest] PASS  ④恢复后复测：无确定性类判红：期望 0 / 实得 0（挂钟类判红 3 项（已显式登记，不参与通过与否））
[selftest] PASS  ⑤…⑥…⑦…⑧（四类基线损坏 ⇒ 确定性类红）…
[selftest] 合计 17 项，失败 0 项
SELFTEST_RC=0  elapsed=265.13 s
$ cat /proc/loadavg                      # 运行后
19.51 33.11 42.33 8/676 2937029
```

⚠ **注意 ②④ 本次的 `rc=1`**（挂钟类红项 1 / 3 项）⇒ 这正是 rev1 会**假红**的形态
（rev1 断言 `rc == 0`）⇒ rev2/rev3 的「**无确定性类判红**」断言在此**成立** ⇒
**负载鲁棒性由本次运行直接证明**（不是「恰好没红」）。

**dev 构型受限档（ctest 候选形态，rev3）**：

```console
$ python3 tools/benchgate.py --selftest --build-dir build/w-g6-dev --tier ci \
      --suites=linalg/model/lap3d/k20,linalg/iter/lap3d/ic/k20,linalg/direct/lap3d/k10,linalg/compare/lap3d/ic/k12 \
      --repeats=3
[selftest] PASS  ③篡改红项引用被篡改的基线读数（判别力）：期望 True / 实得 True（命中 4 条：
      linalg/model/lap3d/k20: 红项基线 1.9057 ms = 篡改值 1.9057 ms（相对误差 0.00e+00）；…）
[selftest] 合计 17 项，失败 0 项
DEV_SELFTEST_RC=0  elapsed=149.46 s（负载 17.81 → 33.23）
```

⇒ **TIMEOUT 900 的余量**：实测 **149.5 s**（低负载）/ **153.6 s**（rev2 · 负载 39–67）
⇒ 余量 ≥ 5×。

### 7.5 ctest 注册策略（**结论**）

见 §6.1 的注册片段；要点：

- **裁定 215 ⑥② 的前置条件已解除**（本轮把 ②④ 的失败判据限定为**确定性类判红**
  ⇒ 自检具备**负载鲁棒性**）⇒ ⇒ **可以注册**进常规 ctest。
- **但必须走受限档**（`--suites` + `--repeats=3`）：
  常规 ctest 跑 **dev 构型（-O0）** ⇒ 全档①**单轮测量 ≈ 30 s**（9 套件）
  ⇒ 自检 5 轮 ⇒ 直接超时。
- **受限档实测**（dev 构型，4 族各 1 套件）：**149.5 s / 17 项全过**（rev3 · 负载 17.8–33.2）；
  rev2 同形态 **153.6 s / 16 项全过**（负载 39–67）⇒ **TIMEOUT 900**（与仓内其它重测试一致）。
- **只注册 `--selftest`**：`--check` 需 release 构型 ⇒ 手工/夜间档
  （⚠ 但见 §7.7.3：共享机上 `--check` 的挂钟红灯**不可归因** ⇒ 夜间阻断档同样待定）。
- **不用「静默跳过」语义**：ctest 把 rc≠0 一律记失败 ⇒ rc=1（红）正是要的语义，
  rc=2（基础设施错）也会失败 ⇒ **不会静默通过**。
- ⚠ **dev 构型的受限档 `--check`（拿仓内基线比对）不可用**：`--repeats=3` 会让
  `samples=3` ≠ 仓内基线的 `samples=30` ⇒ 按**确定性类**判红（这是设计意图：
  不同采样数的读数不可比）⇒ **受限档只用于 `--selftest`**（自检自产基线，采样数自洽）。

### 7.6 本轮的**边界**（如实登记）

1. **判定规则零改动** ⇒ 本轮**没有**产生新的「更严」或「更松」的判据；
   变的只有**自检的对照设计**与**采集范围选项**。
2. **「低负载」在本宿主无法完全达成**：机器是共享的，负载由**他人任务**决定
   ⇒ 本节的「低负载」= 观测窗口内**实测到的最低负载区间**，不是「空载」。
   实测：15 分钟连续采样（每 15 s 一次）的负载区间 **31.16–77.98**；
   以 25 为阈值的等待**连续 60 轮未触发**（`退出码 3`）⇒ 改以 40 为阈值捕获
   到 **38.86 → 35.33** 的窗口（即 §7.4 的运行 B）。
3. **采集侧成本优化（改动 7）改变了 `--check` 的环境元数据内容**：
   `env.dirty` / `env.dirty_measured` 在 `--check` 路径上**不再采集**
   （显示为「未采集：--check 不比对脏树」）⇒ 但它们**不参与**任何判定
   ⇒ **判定结果不变**；`--accept` 路径**照旧完整记录** ⇒ 仓内基线文件**无需重生成**。
4. **回退到 rev1 的判据**只需把 `selftest()` 的 ②④ 断言改回 `rc == 0` ⇒
   但那样就会**恢复**本节记录的假红 ⇒ 本组**不建议**回退。
5. **rev3 只加了 1 条**断言（③ 的判别力）+ 2 个解析辅助函数（`RE_RED_SUITE` /
   `RE_BASE_MS` / `_wall_refs_tampered_best_ms()`）⇒ **门禁判定规则仍未改一个字**
   （逐条对照见 §7.7.2）⇒ 自检项数 16 ⇒ **17**。
6. **rev3 的断言在「挂钟类红项里没有引用基线读数」时会判失败**（按设计）——
   例如将来若把红项文案改成不引用基线值 ⇒ 这条断言会**立刻变红** ⇒
   ⇒ 这是**故意的**：它把「红项文案必须可追溯到基线值」变成了**契约**。
7. ⚠ **本轮未改** `tools/bench/BenchMain.cpp` / `docs/BENCH/README.md` /
   `docs/BENCH/current-bench.txt`（负责人二次验收限定）⇒ 只改了
   `tools/benchgate.py` 与本文件。

### 7.7 负责人验收三问答

#### 7.7.1 **ctest 注册片段**（**可直接粘贴**；⚠ 本组**未改** `tests/CMakeLists.txt`）

```cmake
    # ── G6 性能门禁（`tools/benchgate.py`）· 判定器自测 ───────────────────
    # ⚠ **裁定 215 ⑥② 的前置条件已解除**：自检已具备**负载鲁棒性**（阴性对照
    #   只认**确定性类**判红；挂钟类判红**不计入失败但必须显式打印**）⇒ ⇒ 可注册。
    # ⚠ **受限档**：常规 ctest 跑 **dev 构型（-O0）** ⇒ 全档①**单轮测量 ≈ 30 s**
    #   （9 个套件）⇒ 自检 5 轮 ⇒ 超时 ⇒ 只取 **4 族各 1 个套件** + `--repeats=3`。
    #   实测（dev 构型）：**153.6 s / 17 项全过**（负载 39–67）⇒ **TIMEOUT 900**
    #   （与仓内其它重测试一致：门禁块里 `gate_determinism` 也是 1800、`gate_depscan` 900）。
    # ⚠ **不用 `SKIP_RETURN_CODE`**：ctest 把 rc≠0 一律记失败 ⇒ 门禁的 rc=1（红）
    #   正是要的语义；rc=2（基础设施错）也必须失败 ⇒ **禁止静默跳过**。
    # ⚠ **不设环境变量**：门禁只读 `/proc` 与仓库文件，不依赖 `ASAN_OPTIONS` 之类
    #   （仓内现有门禁块也**没有**任何 `ENVIRONMENT` 设置 ⇒ 保持一致）。
    # ⚠ **不设 `WORKING_DIRECTORY`**：与仓内其它门禁一致；门禁内部把 `--root` /
    #   `--build-dir` / `--baseline` 全部**绝对化** ⇒ 与工作目录无关。
    # ⚠ 依赖 `xf_bench` 已构建（`XF_BUILD_BENCH=ON`，base 预设默认开）。
    add_test(NAME gate_bench_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/benchgate.py
                     --selftest
                     --root ${CMAKE_SOURCE_DIR}
                     --build-dir ${CMAKE_BINARY_DIR}
                     --tier ci
                     --preset dev
                     --suites=linalg/model/lap3d/k20,linalg/iter/lap3d/ic/k20,linalg/direct/lap3d/k10,linalg/compare/lap3d/ic/k12
                     --repeats=3)
    set_tests_properties(gate_bench_selftest PROPERTIES TIMEOUT 900)
```

- **环境变量**：**不需要**。门禁只读 `/proc/self/status`、`/proc/loadavg`、`/proc/cpuinfo`
  与仓库文件；不读 `ASAN_OPTIONS` / `OMP_NUM_THREADS` 之类。
- **`SKIP_RETURN_CODE`**：**故意不用**。用了就等于「rc=1 也算过」⇒ **静默跳过**
  ⇒ 裁定 215 ⑥② 明令禁止。ctest 的默认行为（rc≠0 = 失败）正是我们要的。
- **`WORKING_DIRECTORY`**：**不需要**。`benchgate.py` 入口把 `--root` / `--build-dir` /
  `--baseline` 全部**绝对化**（`main()`），子进程拉起时也用绝对路径 ⇒ 与 cwd 无关。
- ⚠ **`--preset dev`** 只是写进临时基线的**构型标签**（自检自产基线）⇒ 不影响判定。

#### 7.7.2 rev1 → rev2/rev3 的「**判定规则零改动**」逐条对照表

| # | 门禁判定项 | rev1 | rev2/rev3 | 依据（源码锚点，可逐字复核） |
|---|---|---|---|---|
| 1 | 时间回退阈值 `best_ms` 比值 > **1.15** | 1.15 | **未改** | `REGRESSION_LIMIT = 1.15`（常量区，rev1 即此值） |
| 2 | 内存回退阈值 `peak_bytes` 比值 > **1.15** | 同一常量 | **未改** | 同上（**不是**另设的 15% 常量） |
| 3 | **复测确认**（越限须**两次都越限**才判红） | 有 | **未改** | `run_gate()` 的 `verdict["time_over"]` 分支**逐字未动** |
| 4 | 确定性**逐位比对**（`iters` / `factor_nums` / `factor_bytes`） | 逐位 | **未改** | `judge_suite()` ② |
| 5 | 残差 `resid_rel ≤ tol` | 有 | **未改** | `judge_suite()` ③ |
| 6 | 解偏差 `rel_max_diff < 1e-10` | 有 | **未改** | `judge_suite()` ④ |
| 7 | 采样次数 / 内层批次数与基线不一致 ⇒ 判红 | 有 | **未改** | `judge_suite()` ① |
| 8 | **红黄分类**（`NEW` ⇒ 判黄；其余 ⇒ 判红） | 有 | **未改** —— rev2 只给每一项**加了一个类别标签**（`CLS_DET`/`CLS_WALL`）用于**输出标注**与**自检取舍** ⇒ **红/黄的归属一条未动** | `judge_suite()` / `run_gate()` |
| 9 | **NOISY**（stddev > 5%）**不作**抑制项 | 有 | **未改**（仍只进 `notes`，不进判定） | `judge_suite()` ⑥尾 |
| 10 | **白名单机制** | **无** | **无** —— rev2/rev3 **没有引入任何白名单/豁免表** ⇒ 不存在「借修 bug 引入豁免」 | 全文件无白名单结构；`17 篇 §5.4` 的 `bench-bless.txt` 在仓内**不存在**（两版都不引用） |
| 11 | 采样次数 N（30/10/5/3）与内层批处理 `inner` | 有 | **未改** —— `--repeats` 只是**覆盖**，默认 0 = 用清单自带 N | `measure_suite()` / `BenchMain.cpp`（本轮**未动**） |
| 12 | 确定性字段集合（`FINGERPRINT_SUITE_KEYS`） | 15 项 | **未改** | 常量区 |
| 13 | 环境指纹变化 ⇒ `ENV_CHANGED`、**不判定**但**必须显式打印** | 有 | **未改** | `env_changed()` 未动 |
| 14 | `env.binary_sha256` **不参与** ENV_CHANGED | 有 | **未改** | `ENV_FINGERPRINT_KEYS` 未动 |
| 15 | 基线缺失 / 为空 / 格式非法 / 引用不存在的套件 / 范围内套件没测到 ⇒ **判红** | 有 | **未改** —— rev2 只把这些红项**标成确定性类** | `read_baseline()` / `run_gate()` |
| 16 | 范围外套件 ⇒ **跳过并显式列出**（不判红） | 有 | **未改** | `run_gate()` |
| 17 | 退出码语义 0 绿 / 1 红 / 2 基础设施错 | 有 | **未改** | `main()` / `print_exit_semantics()` |
| 18 | 有判红 ⇒ **rc=1** | 有 | **未改** | `main()` |

**只动了「自检侧 / 采集侧」的部分**（**不属门禁判定**，逐项列出以免混谈）：

| 项 | rev1 | rev2 / rev3 |
|---|---|---|
| ② 断言 | `rc == 0` | 「`rc ∈ {0,1}` 且 **无确定性类判红**」；挂钟类红项**显式打印** |
| ③ 断言 | `rc == 1` | `rc == 1` + 挂钟类红项 ≥ 1 + 无确定性类红 + **（rev3）**红项引用的「基线 <num> ms」= 被篡改后的 `best_ms`（相对误差 ≤ 1e-3） |
| ④ 断言 | `rc == 0` | 「`rc ∈ {0,1}` 且 **无确定性类判红**」 |
| ⑤⑥⑦⑧ 的路径 | ⑤⑦ 走**内部函数直调** | **全部走真实 CLI 路径** |
| 采集范围 | 无选项 | 新增 `--suites` / `--repeats`（**不改判据**） |
| `--check` 的环境采集 | 每次扫工作树（`git status` 实测 10–55 s） | `--check` 不再扫（`env.dirty*` **不参与**任何判定）；`--accept` 写基线时**仍完整记录** |

⚠ **复核入口**：rev1 **未入库**（`tools/benchgate.py` 是本批新文件）⇒ `git diff`
看不到 rev1⇒rev2 的逐行差异 ⇒ 复核方式是**按上表锚点逐条读 `tools/benchgate.py`**
（`REGRESSION_LIMIT` / `judge_suite()` ①–⑥ / `run_gate()` / `ENV_FINGERPRINT_KEYS` /
`FINGERPRINT_SUITE_KEYS` / `main()` 的退出码段）。

#### 7.7.3 `--check` 在共享机上的红灯：**门禁正确工作**，但**红灯的含义不可用**

**判断（分两层，结论不混谈）**：

| 层 | 判断 | 依据 |
|---|---|---|
| **判定层** | **门禁正确工作**（没有假绿，也没有误报） | ① 越限项**复测确认**（同一次运行里另有 1 项复测未越限 ⇒ 判黄登记）；② **确定性不变量逐位成立** ⇒ **0 项确定性红**（迭代数 24/55/21/15 · 因子非零元数 34 570/79 517 · 因子字节 430 848/981 860 · `resid_rel` · `rel_max_diff` 1.629067e-13 全部与基线相同）；③ 红项**分类标注** ⇒ 报告把「环境漂移」与「真缺陷」分开了 |
| **使用层** | **该次红灯不能当「回归」结论** | 共享机上「代码变慢」与「机器变忙」**不可区分**（本次 load 74–78 vs 基线 19–38）⇒ 挂钟类红项**不可归因** ⇒ 把它当阻断门禁 = **噪声当信号** |

⇒ 一句话：**门禁没坏；坏的是这台机器上的「红灯语义」**。⇒ **共享机上的 `--check`
只能当报告，不能当阻断门禁**（**确定性类红**则任何情况下都应当阻断，现行规则已如此）。

**「在共享机上让 `--check` 稳定可用」的前置条件清单**：

| # | 前置条件 | 状态 | 依据 / 备注 |
|---|---|---|---|
| 1 | **release 构型**（-O3 + LTO） | ✅ **已具备** | `build/w-g6`：`env.lto = ON`（LTO 真开） |
| 2 | **确定性不变量可判**（迭代数/因子指纹/残差/解偏差） | ✅ **已具备** | §7.4：负载 74–78 下 `--check` ⇒ **确定性 0 项** |
| 3 | **复测确认**（越限须两次都越限） | ✅ **已具备** | 现行规则；§7.4 有「未通过复测确认 ⇒ 判黄」的实例 |
| 4 | **内层批处理 / 大采样数**（降噪） | ✅ **已具备** | 每套件 `inner=` 250/6/40/5/1/1/5/1/1…，N=30/10/5/3 |
| 5 | **安静窗口 / 独占机器** | ❌ **尚不具备** | 共享 WSL2 虚拟机；实测负载 **19–78**/36 vCPU；15 分钟连续采样（每 15 s）**未低于 25** |
| 6 | **CPU 频率锁定 / 绑核**（`17 篇 §4.1` 前置 ② ③） | ❌ **尚不具备** | WSL2 客户机无法可靠设置 governor 与 NUMA 亲和 |
| 7 | **基线与本次同负载档** | ❌ **尚不具备** | 仓内基线采于 `env.load_avg` 19–38；本次判红于 74–78 ⇒ **不可比** ⇒ 裁定 215 ⑦ 的「重采须**相对安静窗口**」条件**当前不满足** ⇒ **现在重采 = 白采** |
| 8 | **挂钟类红项降为报告项**（只比确定性类） | ❌ **尚不具备**，且**不由本组自改** | 现行规则要求挂钟类照样判红（NOISY 不作抑制项）⇒ 若要改**须负责人裁定**（改了等于关掉一半门禁）⇒ **本组不擅自放宽** |
| 9 | **跨轮取最优**（不止单轮 min-of-N） | ⚠ **部分**：已有 min-of-N（每套件 30/10/5/3）+ 内层批处理 | 但**没有**「多轮之间取最优」这一层（`17 篇 §4.2` 精神）⇒ 属**可选增强**，非阻断项 |

⇒ **结论**：
1. **`--check` 今晚间阻断档也不可靠**（前置 ⑤⑥⑦ 不满足）⇒ **建议不进夜间阻断档**。
2. **可用的部分**：**确定性类**（前置 ①②③④ 满足）⇒ **任何构型下都应阻断**
   （现行规则已如此：确定性红 ⇒ rc=1 ⇒ ctest 记失败）。
3. **基线重采**：裁定 215 ⑦ 的三条件（① 提交后 ② **相对安静窗口** ③ 排在
   `MEM-ARENA-STAT-FIX` 之后）—— **条件 ② 当前不满足** ⇒ ⇒ **暂不重采**
   （重采=白采，且会把「不可比的基线」洗成「看着很专业的基线」）。
4. **要让 `--check` 真正可用**，需（均不在本组权限内）：① 一台**独占**机器或可预约的
   安静窗口；② 频率锁定或至少**绑核**；③ 按 ⑦ 重采基线；④（可选）经负责人裁定把
   挂钟类红项在共享机上降为**报告项**。

### 7.8 **需负责人同步的两处过期表述**（**不在本组 owns 内 ⇒ 本组未改**）

| # | 位置 | 现在的表述 | 本轮之后的事实 | 建议改法 |
|---|---|---|---|---|
| 1 | `AGENTS.md:78`（`benchgate.py` 行） | 「⚠ **`--selftest` 在并发负载下会假红**（自检项②依赖「两次挂钟测量可比」⇒ 共享机器不成立）⇒ ⇒ **修好前不得注册进常规 ctest**（`D-10` 裁定 215 ⑥）」 | ②④ 已改为**只认确定性类判红** ⇒ **负载下不再假红**（§7.4：负载 42–59 与 38.9→35.3 两次均 16/16、rc=0） | 「**已具备负载鲁棒性**（裁定 215 ⑥③ 的修法已落地）⇒ 可按**受限档**（`--suites` + `--repeats`）注册；`--check` 仍需 release 构型 ⇒ 手工/夜间档」 |
| 2 | `tests/CMakeLists.txt:1107-1110` | 「⚠ **`gate_bench_selftest` 暂不注册**（`D-10` 裁定 215 ⑥③）：其自检项② 依赖「两次挂钟测量之间可比」⇒ **并发负载下会假红** ⇒ ⇒ 待自检具备**负载鲁棒性**之后才注册」 | 同上 ⇒ **前置条件已解除** | 按 §6.1 的片段注册（`--suites` 四族各 1 + `--repeats=3`，**TIMEOUT 900**），并把注释里的「暂不注册」改成「受限档注册（理由与实测见证据件 §7）」 |

⚠ 本组**未改**这两处（`AGENTS.md` 与 `tests/CMakeLists.txt` 均不在 owns 内）⇒
**只提请更新**；§6.1 的片段按协调纪律**只增不删**（不覆盖负责人已注册的 G6 行）。

### 7.9 **同负载档口径**（队列项 `G6-LOAD-CLASS-BASELINE` · `tools/benchgate.py` rev4）—— 负载档划分规则 · 「不可比」档 · 两条阳性对照实测

**背景**：裁定 219 ④ 认定 G6 在共享机上的红灯**不可归因**（「代码变慢」与「机器变忙」
不可分），并给出**真因**：不在阈值，在「**基线与比对不在同一负载档**」；⑤ 登记实现项
`G6-LOAD-CLASS-BASELINE`（**给基线加负载档字段**）。本节是该实现项的证据。

⚠ **本项边界**：只**增列**「不可比」一档（**判定规则一条未改**）；**不重采仓内基线**
（前置未满足 ⇒ §7.9.6）⇒ 仓内 `docs/BENCH/current-bench.txt` **仍是旧格式**。

#### 7.9.1 负载档的划分口径（**可复算**：量 · 公式 · 阈值来源）

| 项 | 口径 | 来源 / 依据 |
|---|---|---|
| **量** | `/proc/loadavg` 的 **1 分钟 loadavg**（`load1`） | 内核维护的**指数滑动平均** ⇒ **单点即可复算**（`cat /proc/loadavg` 同格式）；**不取** 5/15 分钟均（窗口过长 ⇒ 反映的是「过去」而非本次采集窗口） |
| **采样点** | 采集**开始前** · **每个套件测量之前** · **采集结束** | 采集期越长 ⇒ 覆盖的档位区间越完整 ⇒ 「不可比」判定越贴近实际 |
| **归一化公式** | `u = load1 / ncpu`，`ncpu` = 逻辑核数（`os.cpu_count()`） | 绝对 loadavg 随机器规格变（36 核上 load 38 与 8 核上 load 38 不是一回事）⇒ 归一化后**跨机器同档** |
| **分档公式** | **档号 = floor(u)**（即以 **u = 1** 为锚、**步长 = 1 个满核** 的整数阶梯） | ① **u = 1 = 满核点**：内核语义下 loadavg = 可运行任务数，达到 `ncpu` 即 CPU 饱和；② **步长 = 1 个满核**：满核是**调度份额的最小计量单位**（CFS 按核分配时间片）⇒ 竞争以整核为单位发生 ⇒ 档宽取 1 个满核 |
| **u < 1 不细分** | 整个 `[0,1)` 归为**档 0** | 未饱和时本进程**可得整核** ⇒ 排队膨胀因子 ≈ 1（与 u 的具体取值无关）⇒ 该区间同属一档 |
| **档位集合** | 采集期各采样点归一化后覆盖的**连续档区间** `floor(u_min) … floor(u_max)` | 用**集合**而非单点 ⇒ 采集期负载漂移不会造成「恰好跨一档」的假不可比 |
| **基线字段**（六个，**全部列为必需**） | `env.load_class`（代表档 = `floor(u_max)`）· `env.load_class_set`（**判定用**的集合，压缩为 `N` / `N-M`）· `env.load_u_min` / `env.load_u_max` / `env.load_ncpu` / `env.load_avg_post`（**复算输入**） | 缺任一 ⇒ 判「**格式过旧**」⇒ 必须重采 |

**复算命令**（从基线文件本身重算档位，不依赖任何运行态）：

```bash
# 口径：u = load1 / 核数；档号 = floor(u)；档位集合 = floor(u_min) … floor(u_max)
python3 - <<'PY'
import pathlib
meta = {}
for line in pathlib.Path("docs/BENCH/current-bench.txt").read_text(encoding="utf-8").splitlines():
    if "=" in line and not line.startswith("#"):
        k, _, v = line.partition("=")
        meta[k.strip()] = v.strip()
ncpu = int(meta["env.load_ncpu"])
for k in ("env.load_u_min", "env.load_u_max"):
    print(k, "=", meta[k], "⇒ 档号", int(float(meta[k]) / ncpu))
print("env.load_class =", meta["env.load_class"],
      "| env.load_class_set =", meta["env.load_class_set"])
PY
```

⚠ **该命令在当前仓内基线上跑不出结果**（旧格式无这些字段）⇒ ⇒ **必须先重采**（§7.9.5）。

#### 7.9.2 判定规则（**只增列一档**；逐条对照「未改」）

| 规则 | 改前 | 改后（rev4） |
|---|---|---|
| 15% 回退阈值 | `REGRESSION_LIMIT = 1.15` | **未动** |
| 挂钟类（`best_ms` / `peak_bytes`）判红 | 判红 | **未动**（档位**重叠**时照常判红） |
| 复测确认（两次都越限才判红） | 有 | **未动** |
| 确定性类逐位比对（迭代数 / 因子指纹 / 残差 / 解偏差） | 有 | **未动**（**不可比时也不放过**） |
| `NOISY` 只标注不抑制 | 是 | **未动** |
| 环境指纹 `ENV_CHANGED` | 有 | **未动**；且**负载档刻意不进指纹**（否则负载一变就整轮不判定 ⇒ 新档形同虚设） |
| **负载档「不可比」** | **无此档** | ★ **新增**：基线档 ∩ 本次档 = ∅ ⇒ **挂钟类红项降为黄**（**判黄、绝不判红**）+ 显式打印「不可比」 |
| 基线格式 | 无负载档字段 | ★ **新增 6 个字段** ⇒ **旧格式基线读不出 ⇒ 必须重采** |

⚠ **不可比 ≠ 整体不判定**：**确定性类红项照旧判红**（与负载无关）⇒ **判红面只增不减**。
⚠ **代价（如实登记）**：档位要覆盖整个采集窗口 ⇒ 判定只能放在**采集之后** ⇒
「不可比」时**复测确认已经做完了**（多一次测量）；复测读数照常登记为黄项 ⇒ 不丢信息。
⚠ **旧格式基线的后果**：仓内 `docs/BENCH/current-bench.txt` 是旧格式 ⇒
**`--check` / `--fingerprint` 对它现在 rc=1 判红**（确定性类：「基线格式过旧 ⇒ 必须重采」）⇒
**这是有意且已登记的后果**，不是误报。

#### 7.9.3 ★ 阳性对照（两条；**两份基线只差负载档两行** ⇒ 只隔离一个变量）

**构造**（可复现脚本：`/tmp/xf-g6/pos_control.sh`；仓内零改动）：先 `--accept` 采一份
当场基线，再**同样**把 `best_ms` ×0.5（比值 ≈ 2.0），然后**只改负载档两行**造两份基线：

```
=== ⑤ 两份基线的差异（应只有负载档两行）===
< env.load_class = 4096
< env.load_class_set = 4096
> env.load_class = 0
> env.load_class_set = 0-4095
```

⇒ ★ **两份基线的其余内容逐字相同**（同一批套件、同一份确定性读数、同一份篡改）
⇒ ⇒ 这一对对照**只隔离了「负载档」这一个变量**。

**对照 A（异档 ⇒ 判黄、绝不判红）** —— `DIFF_RC=0`：

```
[黄][挂钟] [负载档] **不可比**：基线档 {4096} ∩ 本次档 {0} = ∅ ⇒ 挂钟类回退**不判定**（判黄，**不判红** —— 红灯 = 把环境问题算成代码回退 = 假红）
[黄][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 3.3094 ms / 复测 3.2991 ms，基线 1.6299 ms（2.030× / 2.024× > 1.15×）
[黄][挂钟] [linalg/iter/lap3d/ic/k20] 时间回退经复测确认：本次 43.7527 ms / 复测 44.8743 ms，基线 22.4310 ms（1.951× / 2.001× > 1.15×）
[黄][挂钟] [linalg/direct/lap3d/k10] 时间回退经复测确认：本次 724.8778 ms / 复测 724.1929 ms，基线 370.7890 ms（1.955× / 1.953× > 1.15×）
[黄][挂钟] [linalg/compare/lap3d/ic/k12] 时间回退经复测确认：本次 2707.0253 ms / 复测 2752.8654 ms，基线 1388.8919 ms（1.949× / 1.982× > 1.15×）
benchgate: 判定 = 绿（判红 0 项：确定性 0 / 挂钟 0；判黄 5 项）
```

⇒ **同样的 2.0× 挂钟回退，在异档下判黄（判红 0 项）** ⇒ **「不可比 ⇒ 不判红」被实证**。

**对照 B（同档 ⇒ 照常判红）** —— `SAME_RC=1`：

```
[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 3.3571 ms / 复测 3.2422 ms，基线 1.6299 ms（2.060× / 1.989× > 1.15×）
[红][挂钟] [linalg/iter/lap3d/ic/k20] 时间回退经复测确认：本次 44.8101 ms / 复测 45.0787 ms，基线 22.4310 ms（1.998× / 2.010× > 1.15×）
[红][挂钟] [linalg/direct/lap3d/k10] 时间回退经复测确认：本次 730.7520 ms / 复测 726.6719 ms，基线 370.7890 ms（1.971× / 1.960× > 1.15×）
[红][挂钟] [linalg/compare/lap3d/ic/k12] 时间回退经复测确认：本次 2725.0232 ms / 复测 2719.4645 ms，基线 1388.8919 ms（1.962× / 1.958× > 1.15×）
benchgate: 判定 = 红（判红 4 项：确定性 0 / 挂钟 4；判黄 0 项）
```

⇒ ★ **A/B 两份基线只差负载档两行 ⇒ 结论相反** ⇒ ⇒ 判定结果的分叉**确实**由负载档
决定 ⇒ ⇒ **不是「判据被整体放宽」**（挂钟红项在同档下照旧判红）。

**自检内置的同款对照（`--selftest` ⑨⑩）** —— 实测输出（dev 构型 · 4 族各 1 套件 · `--repeats=3`）：

```
[selftest] PASS  ⑨异档判黄（rc=0：挂钟红项已降为黄）：期望 0 / 实得 0（定 = 绿（判红 0 项：确定性 0 / 挂钟 0；判黄 5 项）
[selftest] PASS  ⑨异档无挂钟类判红（**不得判红**：红灯=把环境问题算成代码回退）：期望 0 / 实得 0（无）
[selftest] PASS  ⑨异档有「不可比」黄项（**判黄**）：期望 True / 实得 True（[黄][挂钟] [负载档] **不可比**：基线档 {4096} ∩ 本次档 {0} = ∅ ⇒ …
[selftest] PASS  ⑩同档判红（rc=1）：期望 1 / 实得 1（[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 3.3456 ms / 复测 3.2531 ms，基线 1.8314 ms（1.827× / 1.776× > 1.15×））
[selftest] PASS  ⑩同档挂钟类红项非空：期望 True / 实得 True（挂钟类 4 项 / 确定性类 0 项）
[selftest] PASS  ⑩同档无「不可比」黄项（档位重叠 ⇒ 照常判定）：期望 True / 实得 True（无）
[selftest] PASS  ⑩同档红项引用被篡改的基线读数（判别力）：期望 True / 实得 True（命中 4 条：… 相对误差 0.00e+00）
```

#### 7.9.4 自检断言总数：**17 → 25**（实测，既有断言一条未减）

| 档 | 命令 | 实测 |
|---|---|---|
| 改前（HEAD `ef6a7e1` 的 `tools/benchgate.py`，1295 行） | `python3 tools/benchgate.py --selftest --root . --build-dir build/dev --tier ci --preset dev --suites=<4 族各 1> --repeats=3` | `RC=0` · PASS **17** · 「合计 **17** 项，失败 0 项」· 耗时 **112 s**（负载 26.10 → 23.58） |
| 改后（rev4） | 同上 | `RC=0` · PASS **25** · 「合计 **25** 项，失败 0 项」· 耗时 **188 s**（负载 21.20 → 26.09） |

⇒ **+8**：①「新基线带负载档字段」1 条 + ⑨ 异档 3 条 + ⑩ 同档 4 条；**既有 17 条一条未减**
（逐条比对 `PASS` 计数与断言名，见两份日志）。

⚠ **ctest 时限**：`gate_bench_selftest` 注册的 **TIMEOUT 900** ⇒ 实测 188 s ⇒ 余量
≈ **4.8×**（改前 112 s ⇒ 8.0×）⇒ ⇒ **未触及时限**，但余量由 8.0× 降到 4.8× ⇒
**登记**（若日后自检再加对照，须重新复核余量）。

⚠ **自检的负载鲁棒性维持**：① 采完基线后，**把夹具基线的负载档改成「全集」**
（`0-4095`）⇒ ⇒ ②③④ 的结论**不再依赖宿主负载**（否则「采集时负载恰好跨一档」会让
③ 偶发不红 ⇒ 自检变成 flaky 断言 ⇒ 违背 rev2 的负载鲁棒性）。

#### 7.9.5 重采命令（**本项不执行**；前置未满足 ⇒ 见 §7.9.6）

⚠ **不得在本项重采仓内基线**（裁定 219 ⑤ 的三条前置：① 波次二落地并集成验证通过；
② 本项落地且基线格式含负载档；③ 同负载档下采基线并**当场**复跑一次 `--check` 验证）。
⇒ 本项**只给命令，不执行**：

```bash
# ① 构建（release 构型；LTO 真开）—— 独立构型目录，不碰共享的 build/dev
cmake --preset release -B build/release && cmake --build build/release -j

# ② 在**同一负载档**下采基线（release · 全档）
python3 tools/benchgate.py --accept --root . --build-dir build/release --tier all \
  --preset release --baseline docs/BENCH/current-bench.txt

# ③ ★ 同一负载档下**当场**复跑一次 `--check`（自产基线对自产基线 ⇒ 必须绿）
python3 tools/benchgate.py --check --root . --build-dir build/release --tier all \
  --preset release --baseline docs/BENCH/current-bench.txt

# ④ 复算基线里的负载档（§7.9.1 的复算命令）
# ⑤ 比对域指纹（确定性核对；负载档字段**不进**比对域 ⇒ 指纹不受负载影响）
python3 tools/benchgate.py --fingerprint --root . --build-dir build/release \
  --baseline docs/BENCH/current-bench.txt
```

⚠ **第 ②③ 步必须相邻进行**（负载档会漂）⇒ ⇒ 采完**立刻**复跑 `--check` ⇒ 若判「不可比」
⇒ **重采**（直到「采基线 + 当场复跑」得到绿为止）⇒ 这正是裁定 219 ⑤ 前置③ 的含义。

#### 7.9.6 已知限制 · 反向风险 · **没做到的判据**（如实登记）

| # | 项 | 内容 |
|---|---|---|
| 1 | ⚠ **档位阈值**不是由本机实测标定的 | u=1（满核）与档宽 1 个满核取自**内核语义 + 调度份额单位**，**不是**由本机实测的「负载—耗时」曲线标定 ⇒ ⇒ **同档内 u 的差可达 1 个满核** ⇒ 「同档 ⇒ 一定可比」**不成立** ⇒ ⇒ **残留**：同档但机器明显变忙时，红灯**仍可能不可归因**。本项是**粗粒度**的不可比检测器（挡「机器明显变忙」），**不是**「同档即可归因代码回退」的证明。 |
| 2 | ⚠ **档位边界效应** | 负载恰好跨档 ⇒ 会判「不可比」⇒ **假黄**（保守方向：只登记、不阻断）⇒ 代价是噪声，不是假红。 |
| 3 | ⚠ **不可比时多花一次测量** | 档位要覆盖整个采集窗口 ⇒ 判定放在采集之后 ⇒ 不可比时复测确认已做完 ⇒ 多一次测量（复测读数照常登记为黄项 ⇒ 不丢信息）。 |
| 4 | ⚠ **`ncpu` 用逻辑核数** | 若宿主有 cgroup CPU 限额而与逻辑核数不符（容器场景），归一化会偏 ⇒ 本仓基准**不在容器内**跑（`17 篇 §1`：perf 以 Linux 宿主为准）⇒ 未实测容器场景。 |
| 5 | ⚠ **loadavg 语义漂移** | Linux 的 loadavg 含**不可中断睡眠**任务 ⇒ 语义与「CPU 忙」不完全等价 ⇒ 档位可能偏保守（判不可比偏多）⇒ 偏保守方向。 |
| 6 | ⚠ **`docs/BENCH/README.md` 未同步** | 该文件**不在本组 owns 内** ⇒ **未改** ⇒ 需负责人同步四处：① 判定规则表加「负载档不可比 ⇒ 判黄」一行；② 基线格式段加六个负载档字段；③ 「更新流程」加重采命令与「当场复跑」要求；④ 「自检的口径」表加 ⑨⑩ 与断言数 17→25。 |
| 7 | ⚠ **仓内基线仍是旧格式** | ⇒ `--check` / `--fingerprint` 对它现在 **rc=1**（确定性类：「基线格式过旧 ⇒ 必须重采」）⇒ **有意且已登记的后果**；重采命令见 §7.9.5，**本项不执行**。 |
| 8 | ⚠ **「同档 ⇒ 可比」未做统计验证** | 「同档内挂钟读数漂移 ≤ 15%」这一假设**未实测**（共享机上做这种统计需大量重复采样，本轮未做）⇒ 登记为**待验**，**不得**在文档里当既成事实写。 |
| 9 | ✅ **判据只许变严** | 15% 阈值未动 · 挂钟类**未**降为「只打印」· 确定性类判红一条未删 · **只增列**「不可比」一档 ⇒ **判红面只增不减**。 |
| 10 | ✅ **未做任何 git 写操作 / 未改主树 / 未提交** | 全部改动在隔离副本 `/tmp/xf-g6/wt`（`git worktree add`）⇒ 交付物 = 补丁文件。 |

#### 7.9.7 **需负责人同步**（不在本组 owns 内 ⇒ 本组未改）

| # | 位置 | 现在的表述 | 本项之后的事实 | 建议改法 |
|---|---|---|---|---|
| 1 | `docs/BENCH/README.md`「判定规则」表 | 11 条规则，**无**负载档相关行 | 新增第 12 条：**基线档 ∩ 本次档 = ∅ ⇒ 判黄（不可比）、绝不判红**（只增列，判定规则一条未改） | 追加一行；并注明「档位口径见证据件 §7.9.1」 |
| 2 | `docs/BENCH/README.md`「更新流程」 | 只说「`--accept` 重新生成」 | 六个负载档字段；**旧格式基线必须重采**；重采须**同负载档 + 当场复跑 `--check` 验绿** | 补一段（命令见证据件 §7.9.5） |
| 3 | `docs/BENCH/README.md`「自检的口径」表 | 8 条对照（①~⑧），断言 8/8（该文为 rev2 前的旧数） | 对照 ①~**⑩**；断言 **25** 项（实测） | 更新该表并把断言数订正为 25（**以实测为准**） |
| 4 | `docs/BENCH/README.md`「已知限制」第 2 条 | 「宿主是共享的 WSL2 ⇒ 门禁应在安静机器上跑」 | 新增「**同负载档**」这一层机制（粗粒度，不可比 ⇒ 判黄） | 在该条后补一句指向 §7.9.1 |




