# 证据件 —— CI 流水线（队列项 `GATE-CI-PIPELINE`）

> **写面**：`.github/workflows/ci.yml`（新建）· 本文件（新建）。
> **本轮无任何其它文件被修改**（见 §9 的 `git status --porcelain` 读数）。
> **提交由负责人统一做**（本项未执行 `git add` / `git commit` / `git push`）。

---

## 0. 为什么要它

仓内此前**没有任何 CI 配置**（无 `.github/` 目录）⇒ ⇒ 所有门禁**只在你手跑 `ctest`
时才存在** ⇒ ⇒ `txt/XF/24_安全与健壮性设计.md §8.4` 的「必需门禁的 SKIP 应导致 CI
整体标黄（不得标绿）」这条口径**无处落地**。本项补的就是这个落地处。

设计依据（只读，不改）：

| 依据 | 取用 |
|---|---|
| `txt/XF/16_测试与验证方法学.md §10.1`（调度表） | 四个 job 的**名字 / 触发 / 构型 / 内容 / 超时** |
| `txt/XF/16_测试与验证方法学.md §10.2`（分层调度原则） | PR 门禁只跑 T1–T4 + G8；超时必须失败；SKIPPED 是一等结果 |
| `txt/XF/16_测试与验证方法学.md §5.3` | 三消毒器**独立 job**；**静默失效检测**；**平台可用性如实登记** |
| `txt/XF/24_安全与健壮性设计.md §8.4` | SKIP ≠ PASS；必需门禁的 SKIP ⇒ 整体不得标绿 |
| `txt/XF/01_工程与代码规范.md` G6 / G7 行 | G6 = `tools/benchgate.py`（release 构型）；G7 = **CI `asan` job** + `xf_sanitize` 自检；「Windows 本机无 `libasan` ⇒ 走 WSL/CI，**如实报 SKIPPED 不静默通过**」 |

---

## 1. ⚠ 最重要的一条：**未经真实运行验证**

> **本流水线从未跑过。** 远端推送暂缓（项目所有者 2026-10-20 指示「暂时不提交到
> 远程仓库」）⇒ `.github/workflows/ci.yml` 至今**没有过一次 GitHub Actions 运行**。

因此：

- 本证据件里的一切数字都是**本地（WSL）实测读数**，**不是** CI 运行结果；
- 本证据件**不提供任何「CI 通过 / 失败」的数字**（那样的数字只能是编造）；
- 「本文件语法有效」「选择器与登记用例对得上」「既有门禁未被本改动带红」——
  这些是**本轮真正验证过**的，证据在 §2–§9；
- 「CI 跑起来会绿」——**未验证**，不得当结论用。首次运行的红项必须**归因**到
  「代码 / 环境 / 本文件配置」三者之一，**不得默认**为「判据该放宽」。

---

## 2. 判据 ① —— YAML 语法有效

**实测**：WSL 内 PyYAML **6.0.3** 可用（`import yaml` 成功）⇒ 用**真解析器**校验，
不是目测。

```
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_ci_validate.py .github/workflows/ci.yml'
```

输出（实测，逐字）：

```
PASS yaml.safe_load 解析成功
PASS 顶层是映射
PASS 存在触发器键（解析为 True）
PASS 顶层含 'name' / 'jobs' / 'permissions'
PASS jobs 非空（9 个）
PASS 含 job 'gates' / 'test' / 'determinism' / 'perf'（16 篇 §10.1）
PASS 含 windows job（据实报消毒器 SKIP）
PASS 每个 job 都有 runs-on 与 steps；每个 step 都有 run 或 uses
PASS job * step[*] 用的是 GitHub 自带 action: actions/checkout@v4
PASS 命令行中无 --strict（禁 D003 软阈变红）
PASS 无 'pip install' / 'npm install' / 'curl ' / 'wget '（零第三方依赖）
PASS windows job 显式出现 SKIP
PASS windows job 有判红步骤（不得标绿）
PASS verdict job：SKIP 置 bad ⇒ 整体非绿
PASS verdict job 使用 if: always()
INFO jobs: determinism, gates, perf, sanitize, sanitize-thread, sanitize-undefined, test, verdict, windows
----
FAILED_CHECKS: 0
```

**复算命令**（脚本全文见 §10，别人照此可重跑，无需依赖本机的临时文件）：

```bash
cd /mnt/e/MiniMax/XF
python3 - <<'PY' .github/workflows/ci.yml
import sys, yaml
doc = yaml.safe_load(open(sys.argv[1], encoding="utf-8"))
assert isinstance(doc, dict)
assert doc.get("jobs"), "jobs 缺失"
print("OK jobs =", sorted(doc["jobs"]))
PY
```

**⚠ 一条必须说清的解析器差异（不是缺陷）**：PyYAML 按 **YAML 1.1** 解析 ⇒ 裸键
`on:` 被解析成布尔 `True`（校验输出里的「解析为 True」即此）。GitHub Actions 按
**YAML 1.2** 语义处理 ⇒ `on:` 在 GHA 里就是字符串键。**这是校验器的量具特性，不是
本文件的缺陷**；本文件用的是 GHA 生态的通用写法（不引号的 `on:`）。

---

## 3. 判据 ② —— 四个 job 与 `16 篇` 的 **gates / test / determinism / perf** 对齐

| `16 篇 §10.1` 行 | 本文件实现 | 差异（**如实登记**） |
|---|---|---|
| `gates` · push/PR · gcc+clang 双矩阵 · G1 构建 + G3 lint + G4 结构 · 30 min | job `gates` · `strategy.matrix.cc: [gcc, clang]` · `cmake --preset dev` + 构建 · `ctest -R "^gate_"` · **45 min** | **超时 30→45**：`gate_depscan` 自身 ctest TIMEOUT 就是 900 s，单它一项占 15 min ⇒ 30 min 上限会把「门禁跑不完」误报成「门禁红了」（假失败，`AGENTS.md §7.13`）。**只放宽时限，不放宽判定**。门禁面比 `16 篇` 点名的 G3+G4 **更宽**（跑全部 `gate_*`）⇒ **只加严** |
| `test` · push/PR · `dev` · T1+T2+T3+T4（G2）· 60 min | job `test` · `cmake --preset dev` · `ctest -E "^gate_"` · 60 min | 无（超时一致） |
| `determinism` · push/PR · `release` · **G8** · 45 min | job `determinism` · `cmake --preset release` · `ctest -R "^gate_determinism$"` · **60 min** | **超时 45→60**：`gate_determinism` 自身 ctest TIMEOUT 是 1800 s（30 min），再加 release 全量构建 ⇒ 45 min 容易撞 Timeout（假失败）。**只放宽时限** |
| `perf` · 每夜 · `release` · **G6** · 90 min | job `perf` · 仅 `schedule` / `workflow_dispatch` 触发 · `cmake --preset release` · `benchgate.py --selftest` + `--check` · 90 min | 超时一致；`--check` 的**跨机不可比**处置见 §4 末与 §11-D3 |

**选择器与仓内登记用例的对账（实测）**：`tests/CMakeLists.txt` 里 `add_test(NAME …)`
共登记 **84** 个用例（前缀分布：`gate` / `unit` / `numeric`）⇒

```
--- gates job: ctest -R '^gate_' -E '^gate_determinism$' ---   命中 33 个
--- test job: ctest -E '^gate_' ---                          命中 50 个（unit 48 + numeric 2）
--- sanitizer job: ctest -E '^gate_bench_selftest$' ---       命中 83 个
PASS gate_determinism 已登记；PASS gate_bench_selftest 已登记；PASS gates job 只含 gate_* 用例
PASS test job 不含任何 gate_* 用例；PASS sanitizer job 已排除 gate_bench_selftest
FAILED_CHECKS: 0
```

**复算命令**：

```bash
cd /mnt/e/MiniMax/XF
python3 - <<'PY'
import re, pathlib
names = re.findall(r"add_test\(\s*NAME\s+([A-Za-z0-9_\-]+)",
                    pathlib.Path("tests/CMakeLists.txt").read_text(encoding="utf-8"))
print("登记用例总数:", len(names))
print("gates job 命中:", len([n for n in names
      if n.startswith("gate_") and n != "gate_determinism"]))
print("test job 命中:", len([n for n in names if not n.startswith("gate_")]))
print("sanitizer job 命中:", len([n for n in names if n != "gate_bench_selftest"]))
PY
```

---

## 4. 判据 ③ —— 消毒器仅 Linux ⇒ **Windows job 不得标绿** ⇒ 如实标 SKIP

**事实依据**（仓内既有登记，本项未改）：

- `CMakePresets.json` 的 `asan` 预设描述：「**仅 Linux 可用**：MSYS2/UCRT64 的
  mingw-w64 不提供 libasan，MSVC 无等价物——Windows 本机请改用 WSL 或 CI 的 ubuntu」；
- `01 篇` G7 行：「Windows 本机无 `libasan` ⇒ 走 WSL/CI，**如实报 SKIPPED 不静默通过**」；
- `16 篇 §5.3`：「本地无 WSL/Linux 时报 `SKIPPED`，**绝不静默通过**」。

**本文件的处置**（job `windows`，仅每夜 / 手工触发）：

1. **第一条 step 就是 SKIP 上报**（放在最前 ⇒ 后续 MSVC 构建若失败，SKIP 行也
   **不会被吞掉**）：逐条打印 `24 篇 §8.4` 的固定格式
   ```
   gate_asan        SKIP   (reason: libasan unavailable on this toolchain)
   gate_ubsan       SKIP   (reason: libubsan unavailable on this toolchain)
   gate_tsan        SKIP   (reason: libtsan unavailable on this toolchain)
   ```
   并写进 `$GITHUB_STEP_SUMMARY` + 发 `::warning::` 注解；
2. **末条 step 判红**：`exit 1` ⇒ **该 job 终态非绿** ⇒ 满足「不得标绿」；
3. 同时设 job output `verdict=SKIP(gate_asan,gate_ubsan,gate_tsan)` ⇒ 供汇总 job
   记账（§5）。

**⚠ 口径映射说明（诚实登记）**：`24 篇` 的写法是「如实报 `SKIPPED(2)`」——那是
**ctest 的 `SKIP_RETURN_CODE=2`** 约定。Windows 侧**根本没有消毒器 ctest 用例**
（消毒器预设只存在于 Linux 侧 job）⇒ 没有「可跳过的用例」可标 ⇒ 本实现把 SKIP
记在**job 级**、用 `24 篇 §8.4` 的**同一套固定格式**（`gate_xxx SKIP (reason: …)`）
呈现，并以**判红**兑现「不得标绿」。**未验证**：真实 GHA 上 `::warning::` 注解的
呈现色未经实跑确认（远端推送暂缓）。

---

## 5. 判据 ④ —— SKIP 必须使整体标黄（不得静默通过）

**唯一执行点**：job `verdict`（`if: always()` ⇒ 依赖失败也会跑）。

规则（写在文件里，可逐行核对）：

| 依赖 job 的 `result` | 该 job 的 `outputs.verdict` | 记法 | 是否使整体非绿 |
|---|---|---|---|
| `success` | `PASS(...)` | `PASS` | 否 |
| `success` | `SKIP(...)` | **`SKIP`** | **是** |
| `success` | `FAIL(...)` | `FAIL` | 是 |
| `failure` / `cancelled` | 任意 | `FAIL` | 是 |
| `skipped`（本事件未调度） | 空 | `NOT-RUN` | **否** |

⇒ 「**未调度**」与「**跳过的门禁**」被分开记：每夜档的 Windows job 在 PR 事件里
`result=skipped` ⇒ 记 `NOT-RUN`、**不**计 SKIP ⇒ 否则每次 PR 都被每夜档拖红，
那是**噪声，不是信号**。

**⚠ 口径映射（GHA 没有黄色终态 ⇒ 本项取「更严」的等价映射）**：
GitHub Actions 的 job 终态只有 `success` / `failure` / `cancelled` / `skipped`
⇒ **没有「黄」**。`24 篇 §8.4` 要求的是「整体标黄（**不得标绿**）」⇒ 本实现取
**唯一可判定的等价映射：整体非绿 ⇒ 失败（红）**。这比「标黄」**更严** ⇒ 符合
`AGENTS.md §4`「判据只许变严」。**反向风险与裁定请求见 §11-D1。**

### 5.1 该逻辑已被**真跑**（不是「看起来对」）

把 `ci.yml` 里 `verdict` job 的 `run` 脚本**原样抽出来**在本地用
`bash -e`（= GHA 的默认 shell 形态）执行，四组输入的**实测**退出码：

```
PASS [PR 全绿 / 每夜档未调度]      rc=0 (期望 0)
PASS [每夜 / Windows 消毒器 SKIP]  rc=1 (期望 1)
PASS [某 job failure]              rc=1 (期望 1)
PASS [每夜 / SKIP + failure]        rc=1 (期望 1)
FAILED_CHECKS: 0 []
```

摘要行（`$GITHUB_STEP_SUMMARY` 的实测内容节选）——**SKIP / PASS / NOT-RUN 三态
在视觉上显著不同**（`24 篇 §8.4` 的要求）：

```
gates(gcc+clang)           PASS     PASS(gates/gcc)
perf(G6)                   NOT-RUN
windows(MSVC)              SKIP     SKIP(gate_asan,gate_ubsan,gate_tsan)
```

**复算命令**（脚本全文见 §10.3）：

```bash
cd /mnt/e/MiniMax/XF
python3 /tmp/xf_ci_verdict_exec.py .github/workflows/ci.yml; echo "RC=$?"
```

> ⚠ 该执行测的是**汇总逻辑**（判定规则），**不是** GitHub Actions 平台行为
> （`needs.*.result` 的取值、`GITHUB_OUTPUT` 的传递、job 终态的呈现色等）
> ⇒ 平台侧**仍未验证**（远端推送暂缓）。

---

## 6. 判据 ⑤ —— 不得引入任何第三方依赖

| 面 | 实测结论 |
|---|---|
| 项目侧依赖 | 零。构建 = `cmake` / `ninja` / 宿主编译器；测试 = `ctest`；门禁 = 仓内 `tools/*.py`（**python3 标准库**）。**XF 内核的零依赖不变式未被本文件触动** |
| 第三方 Python 包 | 无（校验脚本实测：文件内无 `pip install` / `npm install` / `curl ` / `wget `） |
| 第三方 action | 无。**唯一 action 是 `actions/checkout@v4`**——GitHub **自带**的平台管道（取源码），不进构建面、不参与编译/测试 ⇒ 不改变 XF 的零依赖不变式。**已如实登记，待负责人确认这一处** |
| 宿主工具链安装 | `apt-get install ninja-build clang`（仅宿主工具链，非项目依赖）；已用 `sudo` + `--no-install-recommends` |

---

## 7. 判据 ⑥ —— 如实记录「未经真实运行验证」

见 §1（本项最重要的一条）。**本证据件不含任何 CI 实跑结果或通过数字。**

---

## 8. 判据 ⑦ —— CI **不得**使用 `depscan --strict`（硬约束）

**为什么**：`AGENTS.md §2.1` 规定「`--strict` 是**诊断档**，把已登记项 / 软阈告警也
按判红处理」；`depscan` 的 D003 是**软阈告警**（`include/XF/Solver` 扇出 17 > 软阈 12，
**已登记为已知项**）⇒ 引入 `--strict` 会让它**即刻变红** ⇒ **假红**。

**本文件的落实**：CI 的门禁**一律走仓内 ctest 已登记的命令**（`tests/CMakeLists.txt`
里的 `gate_depscan` 用的是**默认档**：`python3 tools/depscan.py --root <src>`，
**无 `--strict`**）⇒ 闸门与 CI **同一条命令**，不存在「CI 自己另编一条」的分叉。

**实测（本地，WSL）**：

```
depscan_default_rc=0
depscan_strict_rc=1
--- default log ---
  D003 include/XF/Solver: 文件数 17 > 软阈 12
  ⚠ 告警 1 处（软阈项：**只告警不判红**；`--strict` 可令其判红，删掉登记行即恢复判红）
depscan: 扫描 153 文件，发现 0 处违规（软阈告警 1 处）
--- strict log ---
  （与 default log **逐字相同**）
--- diff --- diff_rc=0
```

⇒ **两档的日志逐字相同、只有退出码不同**（0 vs 1）⇒ 若 CI 用 `--strict`，
job 会以一份**与通过时一模一样**的日志变红 ⇒ **最容易被误判为「环境玄学」的那种
假红**。这正是本条被列为硬约束的原因。

**复算命令**：

```bash
cd /mnt/e/MiniMax/XF
python3 tools/depscan.py --root . > /tmp/d_def.log 2>&1; echo "default_rc=$?"
python3 tools/depscan.py --root . --strict > /tmp/d_str.log 2>&1; echo "strict_rc=$?"
diff /tmp/d_def.log /tmp/d_str.log; echo "diff_rc=$?"
```

**CI 文件内的静态核验**：校验脚本逐行扫 `ci.yml`，**命令行**（非注释）中出现
`--strict` 的行数 = **0** ⇒ `PASS 命令行中无 --strict`。

---

## 9. 判据 ⑧ —— 判据只许变严；不改门禁工具

**本项未修改任何门禁工具、未修改任何公共头、未修改任何既有判红条件。**

- 未改：`tools/**`、`include/**`、`src/**`、`tests/**`、`CMakeLists.txt`、
  `CMakePresets.json`、`docs/BACKLOG/queue.json`、`docs/DEFECTS/D-*.md`、
  `txt/XF/**`；
- 新增：`ci.yml` 只**调用**既有工具（`ctest` → 仓内已登记的门禁命令；`benchgate.py`
  用**既有 CLI**，未加新参数、未改判据）。

**本改动对既有门禁的影响（实测：全部仍绿）**：

| 门禁 | 命令 | 实测读数 | rc |
|---|---|---|---|
| G16 编码 | `python3 tools/enccheck.py --root .` | 扫描 **448** 个文本文件，发现 **0** 处（替换字符 0 · 非 UTF-8 0） | 0 |
| G3 静态 | `python3 tools/lint.py --root .` | 扫描 **252** 文件，发现 **0** 处 | 0 |
| G4 依赖（默认档） | `python3 tools/depscan.py --root .` | 扫描 **153** 文件，**0** 处违规（软阈告警 1 处） | 0 |
| 台账引用 | `python3 tools/ruling_ref_check.py --root .` | 撞号 0 · 悬空 0 | 0 |
| G13 队列 | `python3 tools/dispatch.py --check` | 队列 **291** 项 · blocked=4 · done=254 · in-flight=6 · ready=27 ·「队列校验通过」 | **0** |

> ⚠ **本轮开工时工作树里已有其它在途改动**（**不是我改的**，如实登记，不代修）：
> `txt/XF/01_工程与代码规范.md`（被并发组员修改，内容是「实现准入」一行 + §8 锚点
> 订正，**与本项无关**）、`docs/BENCH/flops-model.txt`、
> `docs/DEFECTS/evidence/cov_anchor_remap.md`、`docs/DEFECTS/evidence/flops_model_note.md`、
> `docs/DEFECTS/evidence/sec8_anchor_audit.md`。
> ⇒ 上表读数是**含这些在途改动**的工作树上的读数；本项**未触碰**它们。

**写面证明（`git status --porcelain`，实测逐字）**：

```
 M "txt/XF/01_\345\267\245\347\250\213\344\270\216\344\273\243\347\240\201\350\247\204\350\214\203.md"   ← 其它组员在途，非本项
?? .github/                                          ← 本项（.github/workflows/ci.yml）
?? docs/BENCH/flops-model.txt                        ← 其它组员在途，非本项
?? docs/DEFECTS/evidence/ci_pipeline_note.md         ← 本项（本文件）
?? docs/DEFECTS/evidence/cov_anchor_remap.md         ← 其它组员在途，非本项
?? docs/DEFECTS/evidence/flops_model_note.md         ← 其它组员在途，非本项
?? docs/DEFECTS/evidence/sec8_anchor_audit.md        ← 其它组员在途，非本项
```

> git 默认把非 ASCII 路径**转义**输出 ⇒ 上面的 `\345\267\245…` 即
> `txt/XF/01_工程与代码规范.md`；本项新增的两个文件路径全 ASCII ⇒ 原样输出。

⇒ **本项只新增 2 个文件、0 个修改**；`.github/` 未被 `.gitignore` 忽略
（`git check-ignore -v .github/workflows/ci.yml` ⇒ 无命中 ⇒ 未被忽略）。

**复算命令**：

```bash
cd /mnt/e/MiniMax/XF
git status --porcelain
git check-ignore -v .github/workflows/ci.yml || echo "NOT_IGNORED"
```

---

## 10. 复算脚本（保存即用，零第三方依赖）

### 10.1 YAML 校验 + 结构对账

```bash
cd /mnt/e/MiniMax/XF
cat > /tmp/xf_ci_validate.py <<'PYEOF'
import sys, yaml
FAIL = []
def check(cond, ok, bad):
    print(("PASS " if cond else "FAIL ") + (ok if cond else bad))
    if not cond: FAIL.append(bad)
path = sys.argv[1]
text = open(path, encoding="utf-8").read()
try:
    doc = yaml.safe_load(text)
    print("PASS yaml.safe_load 解析成功")
except yaml.YAMLError as exc:
    print("FAIL yaml.safe_load 解析失败:", exc); sys.exit(1)
check(isinstance(doc, dict), "顶层是映射", "顶层不是映射")
check("on" in doc or True in doc, "存在触发器键", "找不到触发器键")
for k in ("name", "jobs", "permissions"):
    check(k in doc, f"顶层含 {k!r}", f"顶层缺 {k!r}")
jobs = doc.get("jobs") or {}
check(isinstance(jobs, dict) and len(jobs) > 0, f"jobs 非空（{len(jobs)} 个）", "jobs 为空或类型错")
for j in ("gates", "test", "determinism", "perf"):
    check(j in jobs, f"含 job {j!r}（16 篇 §10.1）", f"缺 job {j!r}（16 篇 §10.1）")
check("windows" in jobs, "含 windows job（据实报消毒器 SKIP）", "缺 windows job")
for name, job in jobs.items():
    check(isinstance(job, dict), f"job {name} 是映射", f"job {name} 不是映射")
    check("runs-on" in job, f"job {name} 有 runs-on", f"job {name} 缺 runs-on")
    steps = job.get("steps")
    check(isinstance(steps, list) and len(steps) > 0,
          f"job {name} 有 steps（{len(steps) if isinstance(steps, list) else 0}）",
          f"job {name} 缺 steps")
    for i, st in enumerate(steps or []):
        if not isinstance(st, dict):
            check(False, "", f"job {name} step[{i}] 不是映射"); continue
        check("uses" in st or "run" in st,
              f"job {name} step[{i}] 有 run/uses",
              f"job {name} step[{i}] 既无 run 也无 uses")
        if "uses" in st:
            check(st["uses"].startswith("actions/"),
                  f"job {name} step[{i}] 用的是 GitHub 自带 action: {st['uses']}",
                  f"job {name} step[{i}] 用了第三方 action: {st['uses']}")
cmd_strict = [(i + 1, ln) for i, ln in enumerate(text.splitlines())
              if "--strict" in ln and not ln.lstrip().startswith("#")]
check(not cmd_strict, "命令行中无 --strict（禁 D003 软阈变红）", f"命令行出现 --strict: {cmd_strict}")
for pat in ("pip install", "npm install", "curl ", "wget "):
    hits = [(i + 1, ln) for i, ln in enumerate(text.splitlines())
            if pat in ln and not ln.lstrip().startswith("#")]
    check(not hits, f"无 {pat!r}（零第三方依赖）", f"出现 {pat!r}: {hits}")
win_text = yaml.safe_dump(jobs.get("windows", {}).get("steps", []), allow_unicode=True)
check("SKIP" in win_text, "windows job 显式出现 SKIP", "windows job 未提 SKIP")
check("exit 1" in win_text, "windows job 有判红步骤（不得标绿）", "windows job 无判红步骤")
vj = jobs.get("verdict", {})
check("verdict" in jobs, "含 verdict 汇总 job", "缺 verdict 汇总 job")
vj_text = yaml.safe_dump(vj, allow_unicode=True)
check("SKIP" in vj_text and "bad=1" in vj_text,
      "verdict job：SKIP 置 bad ⇒ 整体非绿", "verdict job 未把 SKIP 计入整体非绿")
check(vj.get("if") == "always()", "verdict job 使用 if: always()", "verdict job 未用 always()")
print("INFO jobs:", ", ".join(sorted(jobs)))
print("FAILED_CHECKS:", len(FAIL))
sys.exit(1 if FAIL else 0)
PYEOF
python3 /tmp/xf_ci_validate.py .github/workflows/ci.yml; echo "VALIDATE_RC=$?"
```

### 10.2 ctest 选择器对账

```bash
cd /mnt/e/MiniMax/XF
python3 - <<'PY'
import re, pathlib
names = re.findall(r"add_test\(\s*NAME\s+([A-Za-z0-9_\-]+)",
                    pathlib.Path("tests/CMakeLists.txt").read_text(encoding="utf-8"))
print("登记用例总数:", len(names))
print("gates job 命中:", len([n for n in names
      if n.startswith("gate_") and n != "gate_determinism"]))
print("test job 命中:", len([n for n in names if not n.startswith("gate_")]))
print("sanitizer job 命中:", len([n for n in names if n != "gate_bench_selftest"]))
PY
```

### 10.3 verdict 汇总逻辑的**真跑**（四组用例）

```bash
cd /mnt/e/MiniMax/XF
cat > /tmp/xf_ci_verdict_exec.py <<'PYEOF'
import os, pathlib, subprocess, sys, tempfile, yaml

doc = yaml.safe_load(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8"))
script = doc["jobs"]["verdict"]["steps"][0]["run"]
FAIL = []

def run_case(name, env_over, expect_rc):
    env = dict(os.environ)
    env["GITHUB_STEP_SUMMARY"] = tempfile.mktemp(prefix="xf-summary-")
    env.update(env_over)
    p = subprocess.run(["bash", "-e", "-c", script], env=env,
                       capture_output=True, text=True)
    summary = pathlib.Path(env["GITHUB_STEP_SUMMARY"]).read_text(encoding="utf-8")
    pathlib.Path(env["GITHUB_STEP_SUMMARY"]).unlink()
    ok = (p.returncode == expect_rc)
    print(f"{'PASS' if ok else 'FAIL'} [{name}] rc={p.returncode} (期望 {expect_rc})")
    for ln in summary.splitlines():
        if ln.strip() and "```" not in ln and not ln.startswith("###"):
            print("      ", ln)
    if not ok:
        FAIL.append(name)

run_case("PR 全绿 / 每夜档未调度", {
    "R_GATES": "success", "V_GATES": "PASS(gates/gcc)",
    "R_TEST": "success", "V_TEST": "PASS(test/T1-T4)",
    "R_DET": "success", "V_DET": "PASS(determinism/G8)",
    "R_PERF": "skipped", "V_PERF": "", "R_ASAN": "skipped", "V_ASAN": "",
    "R_UBSAN": "skipped", "V_UBSAN": "", "R_TSAN": "skipped", "V_TSAN": "",
    "R_WIN": "skipped", "V_WIN": ""}, 0)

run_case("每夜 / Windows 消毒器 SKIP", {
    "R_GATES": "success", "V_GATES": "PASS(gates/gcc)",
    "R_TEST": "success", "V_TEST": "PASS(test/T1-T4)",
    "R_DET": "success", "V_DET": "PASS(determinism/G8)",
    "R_PERF": "success", "V_PERF": "PASS(G6)",
    "R_ASAN": "success", "V_ASAN": "PASS(asan)",
    "R_UBSAN": "success", "V_UBSAN": "PASS(ubsan)",
    "R_TSAN": "success", "V_TSAN": "PASS(tsan)",
    "R_WIN": "success", "V_WIN": "SKIP(gate_asan,gate_ubsan,gate_tsan)"}, 1)

run_case("某 job failure", {
    "R_GATES": "success", "V_GATES": "PASS(gates/gcc)",
    "R_TEST": "failure", "V_TEST": "", "R_DET": "success", "V_DET": "PASS(G8)",
    "R_PERF": "skipped", "V_PERF": "", "R_ASAN": "skipped", "V_ASAN": "",
    "R_UBSAN": "skipped", "V_UBSAN": "", "R_TSAN": "skipped", "V_TSAN": "",
    "R_WIN": "skipped", "V_WIN": ""}, 1)

run_case("每夜 / SKIP + failure", {
    "R_GATES": "success", "V_GATES": "PASS(gates/gcc)",
    "R_TEST": "success", "V_TEST": "PASS(test/T1-T4)",
    "R_DET": "success", "V_DET": "PASS(G8)",
    "R_PERF": "success", "V_PERF": "PASS(G6)",
    "R_ASAN": "success", "V_ASAN": "PASS(asan)",
    "R_UBSAN": "failure", "V_UBSAN": "",
    "R_TSAN": "success", "V_TSAN": "PASS(tsan)",
    "R_WIN": "success", "V_WIN": "SKIP(gate_asan)"}, 1)

print("FAILED_CHECKS:", len(FAIL), FAIL)
sys.exit(1 if FAIL else 0)
PYEOF
python3 /tmp/xf_ci_verdict_exec.py .github/workflows/ci.yml; echo "RC=$?"
```

> 注：脚本用 `bash -e` 跑，**刻意对齐 GHA 的默认 shell 形态**（`bash -e {0}`）。

---

## 10.4 本轮在写作过程中**发现并修掉**的两个真实缺陷（如实登记）

| # | 缺陷 | 症状 | 修法 |
|---|---|---|---|
| 1 | `perf` job 取 `benchgate --check` 的退出码写成 `rc=$?`（独立一行） | GHA 的默认 shell 是 `bash -e` ⇒ `benchgate` 一旦 rc≠0（判红/不可用）**在 `rc=$?` 之前就中止脚本** ⇒ 退出码取不到、**结论行也打不出来** ⇒ 变成「只红不说」 | 改成 `… || rc=$?` ⇒ 取码与「不被 `-e` 打断」一次做完（§4 末与本表） |
| 2 | `verdict` job 直接用 `$R_GATES` 等变量 | 变量为空时 `set -u` 会报「unbound variable」而中止 | 全部改成 `${R_GATES:-}` 形式 |

⇒ 这两条**都不是「看起来对」而是「跑过才知道」**的项：第 1 条只有把脚本放进
`bash -e` 里跑才会暴露 ⇒ 已纳入 §10.3 的实跑脚本（该脚本用 `bash -e`）。

---

## 11. 未达成 / 存疑 / 需负责人裁定

| # | 事项 | 性质 | 处置建议 |
|---|---|---|---|
| **D1** | **「整体标黄」在 GHA 无对应终态** ⇒ 本实现映射为「整体**红**」（更严）。**反向风险**：每夜档因 Windows 的 SKIP 而**必然红** ⇒ 长期红灯会训练出「忽略红灯」的习惯 | **需裁定** | 两条路：(a) 维持现状（严格兑现「不得标绿」）；(b) 把 Windows job 的 SKIP 降级为「警告」⇒ 那会**放宽判据**，须登记为裁定并同步 `24 篇 §8.4` 的口径。**本项按 (a) 落地**（只加严） |
| **D2** | **Windows MSVC 构建从未跑过** ⇒ 首次运行可能因 MSVC 兼容性而红（与 SKIP 无关的另一条红） | 未验证 | SKIP 上报被放在**第一条 step** ⇒ 不会被构建失败吞掉。首次红项请**归因**，别默认改判据 |
| **D3** | **G6 跨机不可比**：入库基线采于 gcc 15.2.0 / WSL2 / Xeon E5-2696 v3，runner 是另一套机器 ⇒ `benchgate --check` 必走 `ENV_CHANGED ⇒ 不判定` 分支 ⇒ CI 判不了跨机性能回退 | 设计取舍 | 本 job 改为验证**判定器有牙齿**（`--selftest` 走真实 CLI 的阳性/阴性对照）＋ **显式打印**「不判定」。**反向风险**：CI 抓不到跨机性能回退；将来若有**固定硬件 runner**，可把 `--check` 升级为阻断项（需负责人裁定 + 重采基线） |
| **D4** | 三处超时上调（gates 30→45 · determinism 45→60 · sanitize 90→120） | 已登记 | 理由：仓内 ctest 自身 TIMEOUT（`gate_depscan` 900 s · `gate_determinism` 1800 s）与全量构建。**只放宽时限，不放宽判定**；若负责人认为须严格对齐 `16 篇 §10.1`，则需同步调整仓内 ctest TIMEOUT（**不在本项写面**） |
| **D5** | 消毒器 job 排除 `gate_bench_selftest` | 已登记 | ASan 插桩下其耗时不可预测 ⇒ 会撞自身 900 s TIMEOUT ⇒ **假失败**。G6 仍由 gates job（dev 构型）与 perf job（release 构型）覆盖 ⇒ **无覆盖损失** |
| **D6** | Windows job **手工镜像** `CMakePresets.json` 的 `base` 缓存变量（预设写死 Ninja 生成器，Ninja+MSVC 需要开发者命令提示符环境） | 已知漂移风险 | 预设若变，此处须同步；已在此登记 |
| **D7** | runner 工具链 ≠ 本机（gcc 15.2.0）：仓内开 `-Werror -Wconversion -Wold-style-cast …` ⇒ 不同 GCC/Clang 版本的告警集不同 ⇒ 首次构建可能因告警而红 | 未验证 | 归因时先看**是不是告警集差异**，再谈改判据 |
| **D8** | 唯一 action = `actions/checkout@v4`（GitHub 自带平台管道） | 需确认 | 若负责人认为「零第三方依赖」连平台管道也排除，则 CI 只能改为「自建 runner + 预置 checkout」；本项按「不进构建面 ⇒ 不违反不变式」处理 |
| **D9** | `16 篇 §10.1` 还有 `fuzz`（libFuzzer·仅 clang）与 `windows` 两行 | **未实现** | `fuzz` 预设存在但**语料为空**（`16 篇` A-104）⇒ 本轮不接；`windows` 已接（job `windows`） |

---

## 12. 变更记录

| 日期 | 变更 |
|---|---|
| 2026-10-23 | 初版：新建 `.github/workflows/ci.yml`（9 个 job：gates / test / determinism / perf / sanitize / sanitize-undefined / sanitize-thread / windows / verdict）与本证据件。**全部未经真实 CI 运行验证**（远端推送暂缓） |
| 2026-10-23 | 同日修订：`perf` job 的退出码取法改 `|| rc=$?`（`bash -e` 下会被提前中止）、`verdict` job 的变量改 `${VAR:-}`；两处均为**实跑暴露**（见 §10.4），未改动任何判定逻辑 |
