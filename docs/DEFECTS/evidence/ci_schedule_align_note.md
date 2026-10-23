# 证据件 —— CI 调度对齐（队列项 `CI-SCHEDULE-ALIGN`）

> **写面**：`.github/workflows/ci.yml`（改）· 本文件（新建）。
> **本轮无任何其它文件被修改**（见 §7 的 `git status --porcelain` 读数）。
> **提交由负责人统一做**（本项未执行 `git add` / `git commit` / `git push`）。

---

## 0. 本批是什么

`GATE-CI-PIPELINE`（裁定 213 结案）已把仓内**第一份** CI 流水线落库，但它与正本
`txt/XF/16_测试与验证方法学.md §10.1`（调度表）+ `§10.2`（分层调度原则）**有 6 处未对齐**
⇒ 本批是**对齐批**（不是重写批）⇒ 只动「谁跑 / 跑在哪个平台 / 触发条件 / 结论怎么汇总」，
**不动任何门禁工具与判据**（判据⑦）。**交付形态**：`.github/workflows/ci.yml`
**559 → 817 行**（`git diff --stat`：+270 / −12）· **10 个 job**（`16 篇 §10.1` 的 9 行 +
`hot-path` 判定 job）· 本证据件 ≤ 300 行。

---

## 1. ⚠ 最重要的一条：**未经真实运行验证**

> **本流水线从未跑过。** 远端推送暂缓（项目所有者 2026-10-20 指示「暂时不提交到远程
> 仓库」）⇒ `.github/workflows/ci.yml` 至今**没有过一次 GitHub Actions 运行**。

因此：

- 本件里的一切数字都是**本地（WSL2）实测**或**静态复算**读数，**不是** CI 运行结果；
- 本件**不提供任何「CI 通过 / 失败」的数字**（那样的数字只能是编造）；
- 「YAML 语法有效」「选择器与注册用例对得上」「**43** 段 shell 通过 `bash -n`」
  「hot-path 判定逻辑的**阳性/阴性对照**成立」——这些是**本轮真跑过**的（§4）；
- 「CI 跑起来会绿」——**未验证**。首次运行的红项必须**归因**到「代码 / 环境 / 本文件
  配置」三者之一，**不得默认**为「判据该放宽」。

---

## 2. 逐条对账（判据①~⑥ ＋ 裁定 213 订正①）

### 2.1 ① 三个 sanitize job 超时 90 → 120：**保留**，但**因果陈述订正**

| 项 | 内容 |
|---|---|
| 正本 | `txt/XF/16_测试与验证方法学.md:564-566`（每夜 · 90 min） |
| 改前的问题 | 注释把 **ctest 的 TIMEOUT 上限**当成**实际占用**来推理超时（`gate_determinism` 上限 1800 s ⇒「＋全量构建 ⇒ 90 min 容易撞 Timeout」）⇒ **失准因果** |
| 订正依据 | `tests/CMakeLists.txt:1167` 明载**实测** `gate_depscan` **76.04 s**（优化前 328.58 s）；`:1182` 明载**实测** `gate_bench_selftest` **149.46 s**（dev 构型） |
| 本轮处置 | **时限保留 120**（超时只许放宽不放紧）⇒ 注释重写为「按 TIMEOUT **上限**留余量（保守上界）＋ 实测读数单列 ＋ runner 实际占用**未实测**」。⚠ 订正①是「**三处同款**」（gates `ci.yml:71-91` ＋ determinism `ci.yml:203-214` ＋ 本处）⇒ 本轮**三处同改**（见 §2.7） |

**改后原文**（`ci.yml:438-448`，三个 sanitize job 共用的注释块）：

```
  # ⚠ 超时取 120（不是 90）⇒ **只放宽时限，不放宽判定**（超时只许放宽不放紧）。
  #   **依据（不把 TIMEOUT 上限当作实际占用 · 裁定 213 订正①）**：
  #   · 全量 ctest 含 `gate_determinism`（自身 ctest TIMEOUT **1800 s**，
  #     `tests/CMakeLists.txt:995`）⇒ 它是**单条用例的挂死上限**，**不是**占用；
  #   · 消毒器构型下的**实际占用未实测**（runner 读数无；仓内 WSL2 的读数与
  #     插桩构型不可直接外推）⇒ **未实测**；
```

### 2.2 ② `fuzz` job：**不接**，按「未验证」登记（判据②）

| 项 | 内容 |
|---|---|
| 正本 | `txt/XF/16_测试与验证方法学.md:567`（每夜 · `fuzz` 构型 · 仅 clang · 4 入口 × ≥10⁶ 次 · 120 min） |
| 事实 | **语料为空、四入口未实现**（`txt/XF/16_测试与验证方法学.md:588` = A-104）；全仓检索 `LLVMFuzzerTestOneInput` ⇒ **0 命中**（无任何 libFuzzer 入口）。`fuzz` **预设存在**（`CMakePresets.json:86-95`：`XF_SANITIZE=fuzz` ＋ `XF_BUILD_TESTS=OFF`）⇒ 该构型**不注册任何 ctest 条目** ⇒ 跑它只能得到「空跑」 |
| 口径 | `txt/XF/24_安全与健壮性设计.md:214`「未配反例测试的规则不得在 CI 中被标为『通过』」⇒ ⇒ **不造 job**（空跑冒充覆盖＝假绿）⇒ 按**未验证**登记 |
| 落地 | `ci.yml:455-464`（sanitize 注释块末尾）写明**不接的理由 + 清偿条件**；`ci.yml:682-684`（Windows 覆盖率说明）与 `ci.yml:809`（汇总）同时登记「fuzz 覆盖档：全局未实现 ⇒ 记未验证」 |
| 依赖 | 清偿条件 = `16 篇 A-104`（每入口 ≥3 个种子 ＋ libFuzzer 目标可构建） |

### 2.3 ③ `windows` 的 **MSVC2** 通道：**依赖项缺失**（判据③）

| 项 | 内容 |
|---|---|
| 正本 | `txt/XF/16_测试与验证方法学.md:568`（windows 行写「MSVC / MSVC2」） |
| 事实 | 全仓检索 `MSVC2` ⇒ 命中**只有** `txt/XF/16_测试与验证方法学.md:568` 与队列文本 ⇒ **零实现**：无第二套 VS 工具集、无预设、无 `-D` 组合、无对照表 |
| 依赖 | ① **MSVC2 是什么**（第二套 VS 工具集？x64/ARM64？另一版本？—— 正本**未定义** ⇒ 须负责人给口径）；② **提供它的 runner**（GitHub 托管的 `windows-latest` 只预置**一套** MSVC（v143）⇒ 第二套需自建 runner 或定制镜像）；③ 落地时还须证明它**测的是不同的东西**（否则第二套只是**重复覆盖** ⇒ 白花一倍机时） |
| 本轮处置 | **不造第二个「假装是 MSVC2」的 job**（同 ② 的口径）⇒ 登记为**依赖项缺失**（`ci.yml:576-595`） |

### 2.4 ④ `perf` 的「PR 触热路径」：**已实现**（判据④）

| 项 | 内容 |
|---|---|
| 正本 | `txt/XF/16_测试与验证方法学.md:563`（perf 行的触发 = 「每夜 / **PR 触热路径**」） |
| 改前 | 只有 `schedule` ＋ `workflow_dispatch` ⇒ PR 档**永不**跑 perf |
| 本轮处置 | 新增 **job `hot-path`**（`ci.yml:252-329`）做**路径级**判定；`perf` 改为 `needs: hot-path`（`ci.yml:346-352`）⇒ PR 事件下「触热」才跑 |
| 触热清单 | `src/Linalg/` `include/XF/Linalg/` `src/Math/` `include/XF/Math/` `src/Core/` `include/XF/Core/` `CMakePresets.json` `cmake/`。**依据**：G6 的**全部**基准套件都在 `linalg/*` 族（`tools/bench/BenchMain.cpp:110-139`）⇒ 改动上述路径就可能改动 G6 读数 |
| 正本关系 | 正本只写「PR 触热路径」四字、**没给清单** ⇒ 清单是**流水线侧**实现细节 ⇒ **不改正本**（改正本须走「正文＋台账＋变更记录」三处 ⇒ 不在本项写面） |
| fail-safe | 取不到 `base.sha` / `base.sha` 不在历史里 / diff 出空 ⇒ 一律按「触热」处理 ⇒ 覆盖**不静默丢失**；`perf` 的 `if` 带 `always()` ＋ `needs.hot-path.result != 'success'` ⇒ 判定 job 失败时 perf **仍跑** |
| **已知漏检** | 清单**之外**的路径（如 `src/Solver/`、`src/Form/`）改动**不触发** perf ⇒ 清单是**保守子集** ⇒ 将来 G6 套件扩到非 linalg 族则须同步（登记为待复核项） |
| 判定力 | PR 档的 perf 仍受**跨机不可比**限制（基线采于 gcc 15.2.0 / WSL2）⇒ PR 档能证明的是「**判定器有牙齿**」（`--selftest`），**不是**「本 PR 引入了性能回退」 |

### 2.5 ⑤ PR 档门禁集：**未收窄**，登记为**已知偏离**（判据⑤ · **须负责人裁定**）

| 项 | 内容 |
|---|---|
| 正本 | `txt/XF/16_测试与验证方法学.md:572`「PR 门禁只跑 T1–T4 + G8（目标 ≤15 min）」 |
| 现状 | PR 档的 `gates` job 跑**全量** `gate_*`：**33** 条（仓内 34 条 `gate_*` 减去 `gate_determinism`）⇒ **覆盖**超出正本下限（只加严）⇒ 但**耗时**大概率超 15 min |
| 现状（另一半） | `test` job 跑的正是**全部非门禁**用例（**50** 条 ＝ `unit_*` 48 ＋ `numeric_*` 2）⇒ **本档与 §10.2① 对齐** |
| 现状（空条款） | `§10.2①` 的「T5–T7 走每夜全量」**当前是空条款**：仓内**没有** T5–T7 专属注册族（`[fuzz]`/`[slow]`/`[stress]` 标签用例检索 0 命中）⇒ 每夜全量覆盖到的仍是同一批 T1–T4 ⇒ **分层尚未真正分家** |
| 本轮处置 | ⚠ **收窄 = 降低覆盖 = 放宽判据 ⇒ 组员不得自行决定** ⇒ **保持现状** ＋ 登记为**已知偏离**（`ci.yml:86-91` ＋ 汇总 `ci.yml:811`） |

**方案对比（**由负责人裁定**，本项不选）**：

| 方案 | 做法 | 覆盖 | 代价 / 风险 |
|---|---|---|---|
| **A（现状）** | PR 档跑全量 `gate_*` ＋ T1–T4 ＋ G8 | **最高** | PR 耗时 ≫ 15 min ⇒ 分支保护等 PR 的时间变长；「≤15 min」目标**未兑现** |
| **B（收窄）** | PR 档只跑门禁**白名单**（如 lint / depscan / abi / plancheck）＋ T1–T4 ＋ G8 | **降低**（其余门禁只在每夜跑） | ⚠ **判据放宽** ⇒ 须裁定 ＋ 须把白名单写进正本；PR 上的门禁红灯要等一夜才暴露 |
| **C（推荐）** | 覆盖**不动**；把「≤15 min」从**门禁集**改成**分级目标**：PR 档保留全量，另出「**快档**」结论行（哪些门禁在 15 min 内跑完） | **最高**（不变） | 需流水线侧多算一次分段耗时（`ctest` 的逐例耗时）⇒ 仍是流水线改动，不动判据；正向风险：「快档」是**报告**不是**门禁** ⇒ 不会把慢门禁变绿 |

⇒ **本项按 A 落地**（不动判据、不自行收窄）⇒ **请负责人在 A / B / C 之间裁定**。

### 2.6 ⑥ `16 篇 §10.2④` 的 Windows 侧兜底：**已实现**（判据⑥）

| 项 | 内容 |
|---|---|
| 正本 | `txt/XF/16_测试与验证方法学.md:575`「消毒器不可用时，门禁的覆盖率必须说明：§5.3 的规则 + §9.2 的 `live` 归零断言构成 Windows 侧的兜底」 |
| ⚠ **正本内部引用有偏** | `live` 归零断言实际在 **`§3.2`**（`txt/XF/16_测试与验证方法学.md:119`）；`§9.2` 是「断言数台账」（`:533`）⇒ ⇒ **正本引用有偏**（订正须走「正文＋台账＋变更记录」三处 ⇒ **不在本项写面**）⇒ 本实现按 **§3.2** 落 |
| 承载者 | `unit_mem`（`xf_tests_mem` · `tests/CMakeLists.txt:73`）—— 其内含 `live` 基线断言（`tests/Unit/Core/TestMem.cpp:210` `XF_ASSERT_EQ(h3.live, h0.live)`）＋ 宿主计数自证（`:251-252` `XfMemHost_Count`）⇒ 即「消毒器不可用时仍能抓泄漏」的兜底 |
| 落地① | `ci.yml:656-657`：**显式**单跑 `ctest --test-dir build/msvc -C Debug -R "^unit_mem$" --no-tests=error --output-on-failure` ⇒ 兜底**不依赖** `-E "^gate_"` 选择器的偶然性；`--no-tests=error` 防「一条都没匹配上」时的静默通过（`24 篇 §8.2` 第 7 次假绿形态） |
| 落地② | `ci.yml:662-689`：Windows job 的 **覆盖率说明**（未覆盖项 ＋ 兜底 ＋ 权威覆盖处 ＋ fuzz 未验证）⇒ `if: always()` ⇒ 前序步骤失败时**仍出现** |
| 落地③ | `ci.yml:804-812`：**汇总**（verdict job）里同样说明覆盖率 ⇒ PR 事件里 Windows 未调度时也能读到 |

### 2.7 裁定 213 订正①（超时因果）的三处订正

三处同款失准因果（把 **ctest 的 TIMEOUT 上限**当成**实际占用**），本轮**全部**改为
「按上限留余量（保守上界）＋ 实测读数单列 ＋ runner 占用**未实测**」：

| 位置 | 改前（失准） | 改后 |
|---|---|---|
| `ci.yml:71-91`（gates） | 「`gate_depscan` 自身的 ctest TIMEOUT 就是 900 s，单它一项就占 15 min ⇒ 30 min 上限会把『门禁跑不完』误报成『门禁红了』」 | 上限口径 ＋ 实测 **76.04 s** / **149.46 s** 单列 ＋ 占用**未实测** |
| `ci.yml:203-214`（determinism） | 「`gate_determinism` 自身的 ctest TIMEOUT 是 1800 s（30 min），再加 release 全量构建 ⇒ 45 min 容易撞 Timeout」 | TIMEOUT 是**挂死上限**、**不是**占用；实测未得；首跑由 CI 自己量 |
| `ci.yml:438-448`（sanitize×3） | 「全量 ctest 含 `gate_determinism`（自身 TIMEOUT 1800 s = 30 min）＋ 全量构建 ⇒ 90 min 容易撞 Timeout」 | 同上口径（见 §2.1） |

---

## 3. 数字（三件套：来源 / 范围口径 / 复算命令）

| 数字 | 值 | 来源 | 范围口径 | 复算命令（§4） |
|---|---|---|---|---|
| 仓内 ctest 注册用例 | **84**（`gate_*` **34** ＋ 非门禁 **50** ＝ `unit_*` 48 ＋ `numeric_*` 2） | `tests/CMakeLists.txt` 的 `add_test(NAME …)` | **去重后**（`foreach` 展开的 `numeric_*` 只按字面名计 1 条 ＋ 显式 1 条） | ④-① |
| gates 档选中条数 | **33** | `ctest -R "^gate_" -E "^gate_determinism$"` | 34 减去 `gate_determinism` | ④-① |
| gates 档 TIMEOUT **上限**合计 | **10 860 s ≈ 181 min** | `tests/CMakeLists.txt` 的 `set_tests_properties(... TIMEOUT n)` | **上界口径**（每条都撞自己的 TIMEOUT 的病态值）⇒ **不是**占用估计；33 条里 **31 条未逐项实测** | ④-① |
| `gate_depscan` 实测 | **76.04 s** | `tests/CMakeLists.txt:1167` 的登记 | 仓内 WSL2 / dev 构型（优化前 328.58 s） | 读该行 |
| `gate_bench_selftest` 实测 | **149.46 s**（两项合计 **225.50 s**） | `tests/CMakeLists.txt:1182` 的登记 | 仓内 WSL2 / dev 构型（受限档 4 族 × `--repeats=3`） | 读该行 |
| `bash -n` 通过的 shell 片段 | **43** 段 | `.github/workflows/ci.yml` 的 `run` 块 | **排除** `shell: pwsh` 的块（本地是 PS 5.1，runner 是 PS 7 ⇒ pwsh 块**未**做可执行语法检查） | ④-④ |
| hot-path 逻辑对照用例 | **5** 全过 | §4-⑤ 的脚本 | 从 ci.yml **原样抽出**被测 shell（不复制）⇒ 改 YAML 即改被测物 | ④-⑤ |

**⚠ 一个量具坑（Windows 侧，如实登记）**：`Get-Content` **不带** `-Encoding UTF8` 时，PowerShell 5.1
按 ANSI 代码页（GBK）解码 ⇒ 本文件的行数读成 **631**（真值 **814**）⇒ ⇒ **量具读数小于真值**时
先怀疑解码口径，再怀疑文件。（本件所有行数读数均用 WSL `wc -l` 与
`Get-Content -Encoding UTF8` 双向对过：两者同为 **814**。）

---

## 4. 复算命令（WSL 内 · 零第三方依赖 · 粘贴即用）

```bash
cd /mnt/e/MiniMax/XF
```

**④-① / ④-② / ④-③ · ctest 注册清单（84 条）＋ gates 档条数（33）＋ TIMEOUT 上限合计（10 860 s）**

```bash
python3 - <<'PY'
import re
t = open("tests/CMakeLists.txt", encoding="utf-8").read()
n = sorted(set(re.findall(r"add_test\(NAME\s+([A-Za-z0-9_]+)", t)))
print("total =", len(n),
      "| gate =", sum(1 for x in n if x.startswith("gate_")),
      "| non-gate =", sum(1 for x in n if not x.startswith("gate_")))
tmo = {}
for m in re.finditer(r"set_tests_properties\(([^)]*?)\s+PROPERTIES\s+TIMEOUT\s+(\d+)", t, re.S):
    for nm in re.findall(r"[A-Za-z0-9_]+", m.group(1)):
        tmo[nm] = int(m.group(2))
g = [(x, tmo.get(x, 1500)) for x in n if x.startswith("gate_") and x != "gate_determinism"]
print("gates 档 =", len(g), "条 · TIMEOUT 上限合计 =", sum(v for _, v in g), "s")
print("未显式设 TIMEOUT 的：", [x for x, _ in g if x not in tmo] or "无")
PY
```

**④-④ · YAML 解析 ＋ `bash -n`（43 段）**

```bash
python3 - <<'PY'
import re, subprocess, tempfile, yaml
doc = yaml.safe_load(open(".github/workflows/ci.yml", encoding="utf-8").read())
print("jobs =", sorted(doc["jobs"]))
expr = re.compile(r"\$\{\{.*?\}\}")
n = 0
for name, j in doc["jobs"].items():
    for s in j.get("steps", []):
        if "run" not in s or s.get("shell") == "pwsh":
            continue
        with tempfile.NamedTemporaryFile("w", suffix=".sh", encoding="utf-8", delete=False) as tf:
            tf.write(expr.sub("GHA_EXPR", s["run"])); p = tf.name
        r = subprocess.run(["bash", "-n", p]); n += 1
        if r.returncode != 0:
            print("BASH_N_FAIL", name)
print("bash -n 片段数 =", n)
PY
```

**④-⑤ · hot-path 判定逻辑的阳性/阴性对照（5 例）**

**要点：被测 shell 是从 ci.yml 里 `原样抽出`的**（不是副本）⇒ 改 YAML 即改被测物。
基准提交取**真实历史**（`git log` 里最近 60 个提交中，diff 含/不含触热路径者各取一）。

```bash
python3 - <<'PY'
import os, re, subprocess, tempfile, yaml
doc = yaml.safe_load(open(".github/workflows/ci.yml", encoding="utf-8").read())
body = [s for s in doc["jobs"]["hot-path"]["steps"] if s.get("id") == "detect"][0]["run"]
hr = re.search(r"hot_re='([^']+)'", body).group(1)
def case(ev, base):
    with tempfile.TemporaryDirectory() as td:
        env = dict(os.environ, EVENT_NAME=ev, BASE_SHA=base,
                   GITHUB_OUTPUT=os.path.join(td, "o"),
                   GITHUB_STEP_SUMMARY=os.path.join(td, "s"))
        subprocess.run(["bash", "-e", "-c", body], env=env, capture_output=True)
        for ln in open(env["GITHUB_OUTPUT"], encoding="utf-8"):
            if ln.startswith("hot="):
                return ln.strip().split("=", 1)[1]
    return None
def files(c):
    return subprocess.run(["git", "diff", "--name-only", c, "HEAD"],
                          capture_output=True, text=True).stdout.split()
cs = subprocess.run(["git", "log", "-n", "60", "--format=%H"],
                    capture_output=True, text=True).stdout.split()
hot_c = next(c for c in cs if any(re.search(hr, f) for f in files(c)))
cold_c = next(c for c in cs if files(c) and not any(re.search(hr, f) for f in files(c)))
for label, ev, base, exp in [("push", "push", "", "false"),
                             ("hot", "pull_request", hot_c, "true"),
                             ("cold", "pull_request", cold_c, "false"),
                             ("nosha", "pull_request", "", "true"),
                             ("bogus", "pull_request", "0" * 40, "true")]:
    got = case(ev, base)
    print(("PASS " if got == exp else "FAIL ") + label, "hot=" + str(got), "expect=" + exp)
PY
```

⇒ 本轮实测 **5/5 通过**（`LOGICTEST_RC=0`）。⚠ 阴性基准**必须**是「diff 非空且不含触热路径」的
提交：**空 diff** 走的是 fail-safe 分支（按设计：diff 出空 ⇒ 按「触热」处理）⇒ 不是「不触热」那一档。

---

## 5. 需负责人裁定的点

| # | 事项 | 本项的处置 | 待裁 |
|---|---|---|---|
| **C1** | **PR 档门禁集**（判据⑤ · `16 篇 §10.2①`） | **未收窄**（A 方案落地）⇒ 登记为已知偏离 | 在 **A / B / C**（§2.5）之间选。★ **B 会降低覆盖 = 放宽判据** ⇒ 必须由你裁定并落台账 |
| **C2** | **`fuzz` 的处置口径**（判据②） | **不造 job** ＋ 按「未验证」登记（`24 篇 §8.3`） | 是否认可「不接 ＋ 登记未验证」为终态口径；或改为「造一个**恒报未验证**的占位 job」⇒ 那需要你定其失败语义（占位 job 恒绿 ＝ 假绿风险） |
| **C3** | **MSVC2 依赖**（判据③） | 登记为**依赖项缺失**（定义 + runner + 覆盖差异三问） | 给 MSVC2 的口径（工具集？架构？）；或裁定「Windows 档只做 MSVC」⇒ 则须**改正本** `16 篇 §10.1:568`（三处落地） |
| **C4** | **正本引用有偏**：`§10.2④` 把 `live` 归零断言写成「§9.2」 | 本实现按 **§3.2** 落（并在该处注明） | 订正 `txt/XF/16_测试与验证方法学.md:575`（正文 ＋ 台账 ＋ 变更记录）——**不在本项写面** |
| **C5** | **正本内部张力**：`§10.1` 把 `gates` 排在 push/PR，`§10.2①` 却说「PR 门禁只跑 T1–T4 + G8」 | 本实现按「PR 跑全量」＝ 两者并集（更严） | 哪个是 PR 的**阻断集**？（决定 C1 的选法） |
| **C6** | **触热路径清单**是流水线侧实现细节 | 已落地（Linalg/Math/Core ＋ 构建旗串） | 认可该清单？或指定更宽/更窄的清单（清单**放宽**＝更多机时，清单**收窄**＝漏检） |

---

## 6. 未完成 / 未验证 / 存疑（如实登记）

| # | 事项 | 性质 | 处置 |
|---|---|---|---|
| **R1** | **本流水线从未真实运行**（远端推送暂缓）⇒ 「10 个 job 能否跑通」「PR 触热路径能否在真实 PR 上触发」**均未验证** | 未验证 | 首跑红项请**归因**（代码/环境/本文件配置），别默认改判据 |
| **R2** | **`shell: pwsh` 的块未做可执行语法检查**（本地 PS 5.1 vs runner PS 7；`utf8NoBOM` 是 PS 6+ 写法）⇒ 只做了 YAML 解析与**目视**复核 | 未验证 | 首次运行若红在 pwsh 块 ⇒ 归因于 PS 版本差异 |
| **R3** | **runner 上的实际占用未实测**（gates / determinism / sanitize 三个时限的余量依据）⇒ 三个时限都是「正本值 ＋ 余量」的推断 | 未实测 | 首跑量到真实占用后再定是否**上调**（只许上调） |
| **R4** | **`perf` 的 PR 触热档在真实 PR 上的行为未验证**（含 `fetch-depth: 0` 的取历史成本、PR merge ref 与 `base.sha` 的 diff 语义；另 `always()` 的代价 = 工作流被取消时本 job 仍可能被拉起再被取消 ⇒ 只是多一次调度，**不是覆盖损失**） | 未验证 | 逻辑层已用**真实历史**做阳性/阴性对照（§4-⑤）⇒ 但 GHA 侧的真实事件上下文未跑过 |
| **R5** | **触热清单的漏检面**：`src/Solver/`、`src/Form/` 等改动**不触发** perf（清单是保守子集） | 已知 | 登记为待复核项；G6 套件扩族时同步 |
| **R6** | **本证据件落库后** `xref_anchor` 会**首次**扫到它（该工具只扫**已跟踪**文件 ⇒ 本轮未扫到）；且 `docs/DEFECTS/evidence/README.md` 的**证据索引**未登记本件（该文件**不在本项写面**）⇒ 按其 §5「新增证据件必须在此登记一行」 | 待办 | 提交后复跑 `gate_xref_anchor` ＋ 请负责人登记索引一行 |

---

## 7. 写面自证

`git status --porcelain`（本轮结束时的快照；**期间其他 worker 有在飞改动** ⇒ 读数随时会变）：

```
 M .github/workflows/ci.yml
?? =802
?? docs/BENCH/flops-model.txt
?? docs/DEFECTS/evidence/ci_schedule_align_note.md
?? docs/DEFECTS/evidence/cov_anchor_remap.md
?? docs/DEFECTS/evidence/flops_model_note.md
```

⇒ **本轮触碰的只有我的两个文件**（`M .github/workflows/ci.yml` ＋
`?? docs/DEFECTS/evidence/ci_schedule_align_note.md`）；其余 **4** 条是
**其他 worker 的在飞产物**（其中 `?? =802` 是**别的**命令的重定向产物 —— 同一名字在本轮
不同时刻还出现过 `=1` ⇒ **不是**本项留下的）⇒ 本轮**未碰**（本项写面不含它们）。
本项**未**执行 `git add` / `git commit` / `git push`。

---

## 8. 变更记录

| 日期 | 变更 |
|---|---|
| 2026-10-24 | 初版：`CI-SCHEDULE-ALIGN` 调度对齐批。`.github/workflows/ci.yml` 559 → 817 行（+270 / −12）· 10 个 job（新增 `hot-path` 判定 job）· 订正裁定 213 订正① 的**三处**超时因果 · `windows` job 补 `live` 归零断言与覆盖率说明 · `verdict` job 补覆盖率汇总与 `hot-path` 记账。**全部未经真实 CI 运行验证**（远端推送暂缓） |
| 2026-10-24 | 同日修订：`gates` 注释里「上界合计 11 160 s ≈ 186 min」经**复算脚本**证伪（实为 **10 860 s ≈ 181 min**）⇒ 改正；两处**量具自身**的缺陷（`--strict` 检查误扫注释、`base.sha` 检查扫错字段）⇒ 改量具、不改判据；阴性对照基准误取「空 diff 提交」（空 diff 走 fail-safe 分支）⇒ 改取非空 diff 的基准 |
