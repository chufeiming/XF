# 证据件：`tools/unimplscan.py` 的 `[U000]` 死分支与「进度事实源少报」

> **对应缺陷单**：队列项 `GATE-UNIMPLSCAN-U000`（负责人 2026-10-23 门禁覆盖面审计 G-6）
> **修的工具**：`tools/unimplscan.py`（G12 未达标实现检测）
> **性质**：**已确证缺陷** —— `[U000]` 是**死分支，永不触发** ⇒ 工具**在少报**
>   （注册表真值 82 个 ctest 用例，工具报 81）⇒ 且名单里混进**幽灵名**（截断名）。
> ⚠ **为什么危险**：「进度事实源少报」比「报错」更危险 —— 少报**没人会发现**，
>   而报错会被人看见。正本 `txt/XF/18 篇 §1.3` 的判据①依赖本工具的读数。
> **基线 commit**：`a66900f`（HEAD，本项开工时的树）
> ⚠ **数字口径**：本文所有计数**均以实测为准**，且**不得**被抄成常量
>   （XF 纪律：会过期的数字写死 = 自造缺陷）⇒ 每条都附**复算命令**。

---

## 1. 口径定义（修后）

| 项 | 口径 |
|---|---|
| **公共头入口** | `include/XF/**/*.h` 里**解析式**识别出的 `Xf*` 函数声明数（**注释内的示例不算**） |
| **非桩实现覆盖** | `src/**/*.cpp`（**不含**含哨兵 `XF_STUB_GENERATED` 的文件）里定义的 `Xf*` 入口 ∩ 公共头入口 |
| **仅桩** | 公共头入口 − 非桩实现覆盖 |
| **测试目标** | `tests/CMakeLists.txt` 里 `add_executable(...)` 的**目标名**（**展开 `foreach` 后**） |
| **ctest 用例** | `tests/CMakeLists.txt` 里 `add_test(NAME ...)` 的**用例名**（**展开 `foreach` 后**） |
| **未决项** | 名字里**含 CMake 变量插值 `${...}` 且静态解不开** ⇒ 该名**不进名单**，改列入 `[U000]` |

⚠ **「测试目标 / ctest 用例」的权威数是 `ctest -N` 的实际注册表**，本工具的静态解析
   是**对照件**（两条路径都跑，见 §5）。

---

## 2. 根因（已确证，逐条带文件:行）

### 2.1 死分支：`[U000]` 永不触发

| 位置 | 内容 |
|---|---|
| `tools/unimplscan.py:39`（旧） | `EXE_RE = re.compile(r"add_executable\s*\(\s*(\w+)")` |
| `tools/unimplscan.py:41`（旧） | `TEST_RE = re.compile(r"add_test\s*\(\s*NAME\s+(\w+)")` |
| `tools/unimplscan.py:92`（旧） | `exes_var = {e for e in exes if not e.isidentifier()}` |
| `tools/unimplscan.py:93`（旧） | `tests_var = {t for t in tests if not t.isidentifier()}` |
| `tools/unimplscan.py:96-98`（旧） | `if exes_var or tests_var:` → 打印 `[U000]` |

⇒ `\w+` 在 `$` 处**截断** ⇒ 抓到的是 `xf_tests_numeric_` / `numeric_`
   ⇒ 而**这两个都是合法 Python 标识符** ⇒ `not e.isidentifier()` **恒为 False**
   ⇒ `exes_var` / `tests_var` **恒空** ⇒ **`[U000]` 永不进入**。
⇒ 旧判据「名字是否合法标识符」与「是否含变量插值」**毫无关系** ⇒ 判据本身错了。

### 2.2 解析缺口：`foreach` 展开后的用例抓不到

`tests/CMakeLists.txt:576-586`（HEAD）：

```cmake
foreach(_pair "analytic;TestNumericAnalytic" "convergence;TestNumericConvergence")
    list(GET _pair 0 _s)
    list(GET _pair 1 _src)
    add_executable(xf_tests_numeric_${_s} Numeric/${_src}.cpp)
    add_test(NAME numeric_${_s} COMMAND xf_tests_numeric_${_s})
    ...
endforeach()
```

⇒ 静态正则只抓到字面量 `numeric_`（1 个），展开出的
   `numeric_analytic` / `numeric_convergence` **抓不到**
   ⇒ **这是工具的解析缺口，不是注册缺陷**（旧工具自报的 `[U001]`「数量必须人工核对」正是这条）。

### 2.3 入口识别缺口：返回类型是**枚举白名单**

`tools/unimplscan.py:43`（旧）：

```python
ENTRY_RE = re.compile(r"^\s*(?:void|int32_t|int64_t|double|const char\*|XfStatus)\s+(Xf[A-Za-z0-9_]+)\s*\(", re.M)
```

⇒ 返回类型白名单 ⇒ 下列入口落在白名单之外、被漏掉（队列 notes 已点名）：

| 入口 | 返回类型 | 声明处 |
|---|---|---|
| `XfCsr_Arena` | `XfArena*` | `src/Linalg/LinalgInternal.h:123` |
| `XfCsr_FactorBlock` | `void*` | `src/Linalg/LinalgInternal.h:129` |
| `XfStatus_Severity` | `XfSeverity` | `include/XF/Core/Status.h:293` |

---

## 3. 处置（改了什么）

| # | 处置 | 依据 |
|---|---|---|
| 1 | **未决判据换成「源文本里是否含 CMake 变量插值 `${...}`」**（不再看标识符合法性） | §2.1：旧判据恒假 |
| 2 | **名字记号改捕获整枚**（`([^\s\)]+)`）⇒ **不再产生截断名** | §2.2：截断名是幽灵名的来源 |
| 3 | **新增 CMake 解析器**（`foreach` + `list(GET)` + `set`/`list(APPEND)` 变量展开）⇒ 静态解析能展开出真名 | 队列 notes 处置方向 |
| 4 | **新增 `--ctest-root <build-dir>`**：以 `ctest -N` 的**实际注册表**做权威对照，逐名比对，不一致 ⇒ 判红 | 正本 `18 篇 §1.3`「ctest 项数以 `ctest -N` 实测为准」 |
| 5 | **`ENTRY_RE` 改解析式**（任意类型名 + 指针/引用），并排除控制词（`return`/`new`/`throw`/`static`/`typedef`/…） | 队列 notes ③「须改为解析而非枚举」 |
| 6 | **入口扫描前先剥注释** ⇒ 注释里的「示例声明」不再算入口 | 避免文档示例冒充公共面 |
| 7 | **新增 `--selftest`**：阳性对照（注入变量插值名 ⇒ 必须报出）+ 阴性对照（注入前 / 恢复后 ⇒ 必须不报），**走真实 CLI 路径** | 队列项验收判据 ④ |
| 8 | **未决项计入「前提缺失」⇒ 判红**（第四层前提） | 计数不是事实 ⇒ 假绿（`24 篇 §8`） |
| 9 | **新增 `[U004]`**：注册表实测对照（不一致 ⇒ 判红） | 规则号**只追加**，U001/U002/U003 语义未动 |

⚠ **行号纪律**：本工具的 1..171 行被 `docs/DEFECTS/**` 引用
   （`:36` / `:69` / `:77` / `:97` / `:100-122` / `:154-171`）
   ⇒ **新增代码一律落在 171 行之后**，既有引用面**行号零漂移**（实测见 §6.1）。

---

## 4. 实测命令与读数

### 4.1 环境与前置

- WSL：`/mnt/e/MiniMax/XF`；**独占**构建目录 `build/w-u000`（`build/dev` 是共享目录，**未使用**）。
- HEAD 干净树：`git worktree add --detach <tmp> a66900f`（AGENTS.md 认可的方式；**未**用 `git archive`）。

### 4.2 注册表真值（`ctest -N`）

```bash
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && cmake -S . -B build/w-u000 -DCMAKE_BUILD_TYPE=Debug && ctest --test-dir build/w-u000 -N"
```

| 树 | 注册表用例数 |
|---|---|
| HEAD 干净树（`a66900f`） | **82** |
| 当前工作树（含他人在飞改动，见 §7.3） | **84** |

⇒ **HEAD 上：旧工具报 81（少 1），真值 82** —— 缺陷复现。

### 4.3 可执行目标数（CMake 自己的目标目录）

```bash
ls -d build/w-u000/tests/CMakeFiles/*.dir | wc -l        # 49（HEAD 干净树）
```

⇒ **49** 个真实可执行目标。⚠ 注意：`grep -c add_executable` 给的是 **48**（**行数**），
   而其中 1 行在 `foreach` 里 ⇒ **展开后是 49 个目标** ⇒ **「行数」≠「目标数」**。

### 4.4 工具输出（HEAD 干净树，同一棵树 ⇒ 差分可归因）

| 工具 | 公共头入口 | 非桩实现覆盖 | 仅桩 | 测试目标 | ctest 用例 |
|---|---|---|---|---|---|
| 旧（`a66900f`） | 448 | 203 | 245 | **48** | **81** |
| 新（本项） | **449** | **204** | **245** | **49** | **82** |
| 注册表真值 | — | — | — | 49（CMake 目标目录） | **82** |

---

## 5. 权威数来源：为什么是「静态解析 + 注册表对照」两条腿

**处置路径取兼取**（队列验收判据②允许二选一或兼取）：

- **主路径 = 静态解析（能展开 `foreach`）**：本工具**不依赖构建目录**⇒ 任何时候都能出数，
  且计数**可解释**（每个名字来自哪条 `add_test`）。
  ⚠ 静态解析的**上限**：CMake 语义不止 `foreach`（还有 `if`/`function`/`macro` 等）⇒
  一旦出现本解析器**解不开**的写法，静态计数就**不是事实** ⇒ 必须显式暴露，而不是悄悄少报。
- **对照路径 = `--ctest-root <build-dir>` ⇒ `ctest -N` 的实际注册表**：
  正本 `18 篇 §1.3` 明写「ctest 项数一律以 `ctest -N` 实测为准」⇒
  **注册表才是事实**，静态解析只是对照件。
  ⇒ 显式给出构建目录时，工具**逐名比对**（不是比数量）⇒ 不一致 ⇒ 判红。

⚠ **为什么不让工具自动去找构建目录**：`build/dev` 是**共享**目录（AGENTS.md 明禁并行任务共用）
   ⇒ 自动发现会读到**别人正在构建的混合态** ⇒ 注册表读数不可信 ⇒ 必须**显式**指定。

⚠ **注册表对照不判「数量相等」**：逐名比对 ⇒ 名字不同就点名（「仅注册表有 / 仅静态解析有」）。

---

## 6. 阳性对照与回归验证（实测读数）

### 6.1 行号锚点零漂移（`docs/DEFECTS` 引用面）

```bash
python3 - <<'PY'   # 逐行核对 36/69/77/97/100/122/154/155/171
PY
```

实测：`anchor_drift=0`（9 个锚点全 OK）⇒ 引用面**零漂移**。

### 6.2 入口集合差分（**只增不减**）

| 集合 | 旧 | 新 | 新增 | 丢失 |
|---|---|---|---|---|
| 公共头入口（`include/XF`） | 448 | 449 | `XfStatus_Severity` | **0** |
| 非桩实现（`src`） | 236 | 239 | `XfCsr_Arena` / `XfCsr_FactorBlock` / `XfStatus_Severity` | **0** |
| 交集（非桩实现覆盖） | 203 | 204 | `XfStatus_Severity` | **0** |
| 差集（仅桩） | 245 | **245** | — | **0** |

⚠ **只增不减** ⇒ 判据**没有被放宽**（放宽 = 某个入口从「缺实现」变成「有实现」而**没有**对应事实）。
⚠ **只桩数不变（245）** ⇒ 新识别的 3 个入口里，只有 `XfStatus_Severity` 同时在头与实现里
   ⇒ **「已实现能力」的读数 +1** ⇒ 这正是 notes 指出的「口径差 5 个」的成因之一。

### 6.3 `--selftest`（阳性 + 阴性 + 恢复）

```bash
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/unimplscan.py --selftest --root ."
```

实测读数：

```
[selftest] ✔  ① 阴性对照（注入前）：未报 [U000]（rc=0）
[selftest] ✔  ① 计数基线：静态解析 = 1 个目标 / 1 个用例
[selftest] ✔  ② 阳性对照（注入插值名）：[U000] 报出未决记号（rc=1）
[selftest] ✔  ② 幽灵名不入名单：截断名 'trunc_' 未混入 ctest 用例名单
[selftest] ✔  ③ foreach 展开：展开出 2 个用例且无幽灵名（rc=0）
[selftest] ✔  ④ 恢复后：回到注入前读数（rc=0）
[selftest] 合计 6 项，失败 0
```

⇒ **注入前不报 / 注入后必报 / 恢复后不报** ⇒ 断言**不恒真**。
⚠ 沙箱只落**系统临时目录**（`tempfile.mkdtemp`）⇒ **不写仓内任何受管基线**
   （`docs/ABI/`、`docs/BENCH/` 一律不碰）。
⚠ 走**真实 CLI 路径**（子进程跑本脚本自身），与 `tools/benchgate.py --selftest` 同款。

### 6.4 已注册门禁的回归（`gate_premise` / `gate_premise_exempt`）

这两个套件**直接断言本工具的 CLI 语义**（退出码 1 = 前提缺失、豁免路径 rc=0、计数器留痕）
⇒ 本项改动必须让它们**逐条仍绿**。

```bash
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tests/Unit/Gate/TestGatePremise.py"
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tests/Unit/Gate/TestGatePremiseExempt.py"
```

实测：见 §6.5 的汇总表。

### 6.5 四道必跑命令 + 已注册门禁回归（实测读数）

| 命令 | 实测读数 | rc |
|---|---|---|
| `python3 tools/unimplscan.py --root .` | 公共头入口 449 / 非桩实现覆盖 204 / 仅桩 245；测试目标 50 个，ctest 用例 84 个 | **0** |
| `python3 tools/lint.py --root .` | `lint: 扫描 247 文件，发现 0 处` | **0** |
| `python3 tools/plancheck.py --root .` | `plancheck: 扫描 208 文件，发现 0 处` | **0** |
| `python3 tools/dispatch.py --check` | `dispatch: 队列 284 项  blocked=3  done=247  in-flight=5  ready=29` + `队列校验通过` | **0** |
| `python3 tests/Unit/Gate/TestGatePremise.py` | `asserts=21 failed=0` | **0** |
| `python3 tests/Unit/Gate/TestGatePremiseExempt.py` | `asserts=30 failed=0` | **0** |
| `python3 tools/unimplscan.py --selftest --root .` | `[selftest] 合计 6 项，失败 0` | **0** |

⚠ 上面「工具读数」是**当前工作树**的读数（含他人在飞改动，见 §7.3）；
   **HEAD 干净树**的同项读数见 §4.4。

### 6.6 `[U004]` 的**阳性对照**（判别力自证）

⚠ 只证明「一致时绿」**不能**证明这道判据有判别力 ⇒ 必须再做一次**故意失配**：

```bash
# 拿 HEAD 树的注册表（82 个用例）去比当前树（84 个用例）⇒ 应报不一致并判红
python3 tools/unimplscan.py --root . --ctest-root <HEAD 干净树>/build/w-u000
```

实测读数：

```
  [U004] 注册表实测（ctest -N，…/headtree/build/w-u000）：ctest 用例 82 个
         vs 静态解析 84 个 ⇒ **不一致**
         仅静态解析有: ['unit_mem_sized', 'unit_mem_sized_host']
```

⇒ **rc=1** ⇒ 失配时确实判红 ⇒ `[U004]` **不是恒绿**。
⇒ 一致时（`--ctest-root build/w-u000`）实测：
   `[U004] 注册表实测（ctest -N，…/build/w-u000）：ctest 用例 84 个 ⇒ 与静态解析**逐名一致**（静态解析同样 84 个）` ⇒ **rc=0**。

---

## 7. 差分逐项说明（哪些数字变了、为什么）

| 数字 | 变？ | 原因 |
|---|---|---|
| 公共头入口 448 → 449 | ✅变 | `ENTRY_RE` 改解析式 ⇒ 多认出 `XfStatus_Severity`（返回 `XfSeverity`，旧白名单无此项） |
| 非桩实现覆盖 203 → 204 | ✅变 | 同上（该入口在 `include/XF/Core/Status.h:293` 有声明、在 `src/Core/Service/Status.cpp:164` 有实现 ⇒ 交集 +1） |
| 仅桩 245 → 245 | ⬜**未变** | 新识别的 `XfCsr_Arena` / `XfCsr_FactorBlock` 声明在 **`src/Linalg/LinalgInternal.h`**（**私有头**，不在 `include/XF`）⇒ 不进「公共头入口」⇒ 差集不变 |
| 测试目标 48 → 49 | ✅变 | `foreach` 展开：1 行 `add_executable` ⇒ **2** 个目标（`xf_tests_numeric_analytic` / `xf_tests_numeric_convergence`）；旧的截断名 `xf_tests_numeric_` 被**真名**取代 |
| ctest 用例 81 → 82 | ✅变 | 同上：`numeric_analytic` / `numeric_convergence` 取代截断名 `numeric_` ⇒ **与注册表真值 82 一致** |
| `[U000]` 出现？ | ✅变 | 旧：**永不出现**（死分支）⇒ 新：**判据落到源文本插值上**，能报出未决记号 |
| `[U001]`/`[U002]`/`[U003]` 语义 | ⬜**未变** | 措辞、判据、触发条件逐字保留（只随上面的计数变化而改数字） |
| 前提缺失退出码 | ⬜**未变** | 仍是 **1**（`TestGatePremiseExempt.py` 的 `PREMISE_RC["unimplscan"]` 逐字锁定） |
| 幽灵名 `xf_tests_numeric_` / `numeric_` | ✅变 | **从名单里消失**（换成真名）；若确有解不开的插值，则以 `[U000]` **显式**点名 |

### 7.1 ⚠ 一处**必须**登记的反向风险：解析器判「未决」⇒ 判红

新判据把「静态解不开的插值名」计入**前提缺失** ⇒ **判红**。
⇒ 好处：计数不是事实时**不会假装是事实**（这正是本项要修的失效）。
⇒ 代价：将来若有人写了一个本解析器解不开的 CMake 写法（如 `function()`/`if()` 包裹的注册），
   本工具会**判红** ⇒ **这是「假红」风险**，须由写代码的人改用可静态解析的写法，
   或由负责人扩展解析器。
⚠ **当前实测：真树与 HEAD 干净树的未决项均为 0** ⇒ 判红**未触发**。

### 7.2 ⚠ 入口识别放宽方向（判据只许变严的核对）

`ENTRY_RE` 改宽 ⇒ 可能把**非入口**当成入口 ⇒ 那是**放宽** ⇒ 须核对。
⇒ 实测：**丢失 0 条**（旧的 448/236 条**一条没少**），新增的 3 条**逐条有声明/定义**
   （见 §6.2）⇒ 净效果是**只补真漏、不引入假认**。
⚠ 唯一被排除的形态是**函数指针 typedef**（`typedef XfStatus (*XfFn)(...)`）：
   解析式初版会把它误认成「名为 `XfStatus` 的函数」⇒ 已把 `typedef` 加进排除词
   ⇒ 实测 `declared` 集合里**不含** `XfStatus` ⇒ **假认已消**。

### 7.3 ⚠ 本项读数**受他人在飞改动影响**（必须随数字一起读）

开工后（会话期间）另一名组员**在主树**改了 `tests/CMakeLists.txt`（+21 行，
新增 `xf_tests_mem_sized` 目标 + `unit_mem_sized` / `unit_mem_sized_host` 两个用例）
⇒ **同一份工具在两棵树上的读数不同**：

| 树 | 测试目标 | ctest 用例 | 注册表真值 |
|---|---|---|---|
| HEAD 干净树（`a66900f`，**可复现**） | 49 | 82 | 82 |
| 当前工作树（含他人在飞改动） | 50 | 84 | 84 |

⇒ 本文档的**差分表一律用 HEAD 干净树**（⇒ 差分**只**可归因于本项）。
⇒ **数字以实测为准**（复算命令见 §4.2 / §4.3）。

---

## 8. 局限性（诚实列出）

1. **静态解析器不是完整 CMake**：只实现 `foreach`（**引号实参按一枚记号取值**，
   `;` 不拆迭代项 —— 已用 CMake 实测定死）+ `list(GET)` + `list(APPEND)` + `set`。
   ⇒ 遇到 `function()`/`macro()`/`if()` 包裹的注册 ⇒ **解不开 ⇒ 判红**（§7.1）。
2. **`--ctest-root` 依赖 `ctest` 在 PATH**：缺 `ctest` ⇒ 该路径判红（显式请求 ⇒ 失败即报）。
   ⇒ 默认路径（不带该开关）**不依赖** `ctest` ⇒ 门禁的常态运行不受影响。
3. **注册表对照不做「数量相等」判定**，只做**逐名比对** ⇒ 静态多出/少掉的都会点名。
4. **入口识别的下限**：只认 `^` 行首的声明 ⇒ **返回类型与函数名跨行**的声明仍会漏
   （与旧版同款局限，**未放宽也未修窄**）。
5. **基集口径**：`unimplscan` = **全树 + 非哨兵文件**；`gen_stub` = **构建内 + 非生成文件**
   ⇒ **两数不可相减**（notes 已明确）⇒ 本项**未**统一基集（`tools/gen_stub.py` 由另一名组员在改，
   **不在本项写面**）⇒ **基集统一仍是开口项**。
6. **未实测**：本工具**本身尚未注册进 ctest**（G14 `GATE-REGISTER-MISSING` 项下）
   ⇒ 本项的 `--selftest` 只能在**手工/集成批**跑；本项**未改** `tests/CMakeLists.txt`（共享文件）。
7. **本项不涉及公共面**（不改任何冻结头）⇒ 与其它项可并行。

---

## 9. 复算命令（全部可复跑）

```bash
# 注册表真值（独占构建目录；build/dev 是共享目录，禁用）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && cmake -S . -B build/w-u000 -DCMAKE_BUILD_TYPE=Debug && ctest --test-dir build/w-u000 -N"

# 工具读数 + 注册表对照（--ctest-root ⇒ 逐名比对，不一致判红）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/unimplscan.py --root . --ctest-root build/w-u000"

# 量具自检（阳性 + 阴性 + 恢复）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/unimplscan.py --selftest --root ."

# 已注册门禁的回归（本工具 CLI 语义被这两个套件逐条锁定）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tests/Unit/Gate/TestGatePremise.py"
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tests/Unit/Gate/TestGatePremiseExempt.py"

# 四道必跑门禁
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/lint.py --root ."
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/plancheck.py --root ."
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/dispatch.py --check"
```
