# 取证报告 —— `ABI-FL-DIM-VALUE`：G5 `FL` 族维数口径 rev3（记「符号 + 解析值」）

> **本报告对应已由项目负责人裁定的「方案 E —— `FL` 维数记解析值」**。
> 本组员**只执行、不改判据**：实现逐条对应裁定给出的 11 条边界；
> 遇到边界与仓库现实冲突处，按边界处理并在 §7「需要负责人裁定」单列。

| 项 | 值 |
|---|---|
| **基准 commit** | `7ecbb41`（2026-10-22，任务书给定） |
| 报告生成 | 2026-10-22（实施组员 · worker 角色） |
| 工具版本 | `tools/abi.py` **`TOOL_VERSION = "rev3"`**（改前 `rev2`） |
| 基线自洽性 | `python3 tools/abi.py --check --root .` ⇒ **「快照一致（版本 0.2.0，2641 行 / 2179 条条目）」· rc=0** |
| 快照构成 | **2641 行** = 头注释 **68** + `FN` **450** + `EN` **487** + `FL` **1242** + `EN` 成员**跨行续行** **394** |
| 本次变更条目 | **16 条** `FL` 条目的**维数文本**变更（`git diff --numstat` = **16 增 / 16 删**，且**全部**落在 `FL ` 行） |
| 受控实验树 | `build/_abifdv_20261022/`（`build/` 在 `.gitignore` 内 ⇒ 仓库本体零改动） |

**方法学要点**：

1. 受控实验在**真实公共头树的副本**上做（`build/_abifdv_20261022/base` ← `include/` + `tools/` + `docs/ABI/`），
   每例 = 复制一份 `work/` → 施加**唯一一处**变异 → 跑**真实 CLI**
   `python3 tools/abi.py --check --root .` ⇒ 取**退出码 + 诊断原文**。
2. 变异后**复核变异确实落盘**（见 E3/E4 的行尾取证）⇒ 杜绝「改了个寂寞」
   （**首轮 E3 就是这样翻车的**：目标头是 CRLF，`sed` 的 `$` 锚点没命中 ⇒ 门禁绿 ⇒ 已修正重测）。
3. 「只许变严、不许放松」的判定口径 = **诊断类别**必须落在「维数变化」上，
   **不得**退化成「新增 / 消失」这类噪声类别。
4. 退化安全的判定口径 = **记录形态**（记 token、不追加 `=值`）+ **工具不崩**。

---

## ① 改了什么

| 文件 | 改动 | 归属 |
|---|---|---|
| `tools/abi.py` | **rev3**：维数从「只记符号」升级为「记符号 + 其解析出的整数值」；头注按族写准；`--selftest` 扩到正控 13 / 负控 7 | 本组员 |
| `docs/ABI/XF_0.2.0-abi.txt` | **重基线 1 份**（16 条 `FL` 条目的维数文本变更） | 本组员 |
| `docs/DEFECTS/evidence/abi_fl_dim_value.md` | 本报告（新建） | 本组员 |

### ①.1 `tools/abi.py` 的代码级改动

| 位置 | 改动 | 说明 |
|---|---|---|
| `TOOL_VERSION` | `rev2` → **`rev3`** | 工具口径版本号 |
| 顶部头注 | **按族写准** + 新增「【rev3】`FL` 维数口径」整块 | 头注是唯一事实源（历史错述已造成 22 处证据文档误引） |
| `变更:` 日志 | 新增 `2026-10-22 rev3` 条目 | — |
| 新增正则 | `DEFINE_RE` / `COND_IF_RE` / `COND_ENDIF_RE` / `COND_ELSE_RE` / `INT_LIT_RE` / `IDENT_RE` / `LINE_COMMENT_RE` / `BLOCK_COMMENT_RE` | 纯文本解析用 |
| 新增函数 | `_int_value` / `_next_is_define_of` / `_conditional_map` / `_scan_defines` / `_enum_values_at` / `value_tables` / `resolve_dim` | rev3 维数解析模块 |
| `snapshot()` | 接入 `value_tables(root)` + 对每个维数 token 调 `resolve_dim(...)` | **只改 `FL` 族的维数表示** |
| `--selftest` | `SELFTEST_HEADER` 增 1 个宏 + 1 个枚举 + 2 个字段；新增 **2 正控 + 5 负控** | 正控 11→13、负控 2→7、asserts 25→**41** |

### ①.2 `FN` / `EN` 两族：**一字未动**

- `SIG_RE` / `ENUM_RE` / `FIELD_RE` 三个采集判据**逐字未改**；
- `snapshot()` 里 `FN` 与 `EN` 的发射代码**逐字未改**（只改了 `FL` 分支里的 `dims`）；
- 实测：`FN` / `EN` 两族与改前基线**逐字节相同**（见 §3）。

---

## ② 逐条对应裁定的 11 条边界

| # | 边界（裁定原文要点） | 本实现 | 落地位置 |
|---|---|---|---|
| **1** | **纯文本、零编译**：只解析 `#define <NAME> <整数>` 这类**整数字面量**；不做 sizeof、不做表达式求值、不引编译器依赖 | 只用 `re` + `int()` 解析**整数字面量**（十/八/十六 + 可选 `u`/`l` 后缀）；**无 `sizeof`、无表达式求值、无编译器调用** | `_int_value()` / `INT_LIT_RE` |
| **2** | **解析不到 ⇒ 退化安全**：照旧只记 token（现状行为）⇒ 绝不能因为解析失败而放松任何判红 | `resolve_dim()` 的兜底分支 `return token`；**不解析 ⇒ 快照行与 rev2 逐字相同** | `resolve_dim()` |
| **3** | **只许变严，不许放松**：宏值 96→128 **必须判红**；**先读现有诊断代码再决定是否需要新诊断类别**；能复用就复用 | 维数文本 `XF_DIAG_TEXT_MAX=96` → `=128` 本身就是**维数文本变化** ⇒ **复用既有「[字段·维数变化]」诊断**，**未新增任何诊断类别** | 实测见 §3 正控 E1/E2/E3/E4 |
| **4** | **枚举项不许依赖「枚举的最后一项」**：只允许「维数 token 本身是**带显式赋值**的枚举成员名」时记其显式值 | 只认 `名字 = 整数字面量`；**无显式赋值 ⇒ 不解析**（隐式递增的末项一律不碰） | `_enum_values_at()` |
| **5** | **宏必须定义在公共头**（`include/XF/**`，即 `public_headers()` 范围内）；私有头里的宏不解析 | 值表**只扫 `public_headers(root)`** ⇒ `src/**` 等私有头的宏**不解析** | `value_tables()`；实测 D2 |
| **6** | **同名宏出现在多个公共头 ⇒ 歧义 ⇒ 记 token**（不许挑一个 ⇒ 保证确定性） | 同名 ⇒ 定义数 > 1 ⇒ **剔出值表** ⇒ 记 token | `value_tables()`；实测 D4 |
| **7** | **只取「无条件定义」**：宏定义若位于 `#if`/`#ifdef`/`#ifndef` 条件块内 ⇒ 不解析 ⇒ 记 token | 逐行算「是否在条件块内」（**include guard 透明**，见 §7-①）；条件块内的定义既不取值、也进**遮蔽集**（同名 ⇒ 歧义） | `_conditional_map()` / `_scan_defines()`；实测 D3 |
| **8** | **`FN` / `EN` 两族采集器一字不动** | 三个采集正则与两族发射代码**逐字未改**；实测两族**逐字节相同** | §1.2 / §3 |
| **9** | **不得**改 `tools/abi_ptr.py` / `tests/Unit/Gate/TestAbiPtr.py` / `docs/BACKLOG/queue.json` / `tests/CMakeLists.txt` / `src/CMakeLists.txt` / 任何 `docs/DEFECTS/D-*.md` | **均未改**（§6 的 `git status` 可证） | §6 |
| **10** | **只重基线 1 份**；另 4 份基线 sha256 **逐字节不变** | 只 `--accept` 了 `docs/ABI/XF_0.2.0-abi.txt`；另 4 份 sha256 **前后一致**（§4） | §4 |
| **11** | `tools/abi.py` 顶部头注**按族写准**地更新为 rev3 口径 | 头注「快照按族采集」段按族改写 + 新增「【rev3】`FL` 维数口径」整块（含 include guard 透明、歧义、退化安全、诊断复用、口径变更须重基线） | 工具头注 |

---

## ③ 受控实验表（真实树副本；rc 与诊断原文）

**基线树自洽性**：`abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）` · **rc=0**。

### ③.1 正控（必须判红，且诊断类别 = 「维数变化」）

| # | 变异（**唯一一处**） | 实测 rc | 诊断原文（节选） |
|---|---|---|---|
| **E1** | `include/XF/Core/Diag.h:60`：`#define XF_DIAG_TEXT_MAX 96` → `128` | **1** | `[字段·维数变化] include/XF/Core/Diag.h：text（[XF_DIAG_TEXT_MAX=96] → [XF_DIAG_TEXT_MAX=128]）`<br>`[字段·维数变化] include/XF/Comp/Registry.h：text（[XF_DIAG_TEXT_MAX=96] → [XF_DIAG_TEXT_MAX=128]）`<br>`[字段·维数变化] include/XF/Solver/Convergence.h：actionHint（…）`<br>`[字段·维数变化] include/XF/Solver/CoupledFault.h：actionHint（…）` |
| **E2** | `include/XF/Mesh/Quality.h:82`：`XF_QG_COUNT  = 5` → `= 6`（**枚举成员显式值**） | **1** | `[字段·维数变化] include/XF/Mesh/Quality.h：gradeNums（[XF_QG_COUNT=5] → [XF_QG_COUNT=6]）` |
| **E3** | `include/XF/Mesh/Mesh.h:159`：`#define XF_ELEM_MAX_NODE 24` → `25`（**多维字段的第二维**） | **1** | `[字段·维数变化] include/XF/Mesh/Mesh.h：dNdx（[3][XF_ELEM_MAX_NODE=24] → [3][XF_ELEM_MAX_NODE=25]）`<br>`[字段·维数变化] include/XF/Mesh/Mesh.h：N（[XF_ELEM_MAX_NODE=24] → [XF_ELEM_MAX_NODE=25]）` |
| **E4** | `include/XF/Material/MaterialModel.h:64`：`#define XF_MATL_STATE_CAP 32` → `33`（**该头是 CRLF**） | **1** | `[字段·维数变化] include/XF/Material/MaterialModel.h：unit（[XF_MATL_STATE_CAP=32] → [XF_MATL_STATE_CAP=33]）`<br>`[字段·维数变化] …：name（…）` / `…：v（…）` |

⇒ **四例的诊断类别全部是「[字段·维数变化]」，没有一例退化成「[字段·新增]」/「[字段·消失]」**
（**边界 3 满足**：复用既有诊断，未新增诊断类别）。

> ⚠ 工具的**集合差打印**（`- 删除：` / `+ 新增：`）在 E1/E2 里仍会列出变化的 `FL` 行 ——
> 那是 **rev2 就有的**既有输出（任何维数文本变化都会触发），**不是**「新增/消失」型**字段级**诊断类别；
> 字段级诊断类别是 `[字段·维数变化]`（实测原文见上）。

### ③.2 负控（必须判绿）

| # | 变异 | 实测 rc | 工具输出 |
|---|---|---|---|
| **N1** | 新建无关文件 `docs/README.md` | **0** | `abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）` |
| **N2** | 改公共头的**散文块注释**（`Diag.h`：`@param[in] fmt 调用方保证其为可信常量` → 追加「（rev3 复核）」） | **0** | `abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）` |
| **N3** | 改**未被用作维数**的整型宏（`Eval.h`：`#define XF_EVAL_BIT_ALL 0x00000FFFu` → `0x00000FFEu`） | **0** | `abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）` |
| **N4** | 改枚举前的**独立行注释**（`Diag.h`：`/// 诊断级别（…）[STABLE]`） | **0** | `abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）` |

### ③.3 退化安全（解析不到 ⇒ **只记 token**）

**判定口径**：记录形态 = 记 token、**不追加 `=值`**；且工具**不崩**。
（维数**文本**本身若变了，仍按 **rev2 既有口径**判红 —— 那是 rev2 已有能力，不是 rev3 放松/收紧。）

| # | 变异 | 实测 rc | 快照行实测（**记录形态**） |
|---|---|---|---|
| **D1** | 维数写成**表达式**：`char text[8 * 12];` | 1（维数**文本**变了，rev2 既有） | `FL text char[8 * 12] …` ⇒ **无 `=值`** ✓ |
| **D2** | 宏挪到**私有头** `src/Private.h` | 1（同上） | `FL text char[XF_DIAG_TEXT_MAX] …` ⇒ **无 `=96`** ✓ |
| **D3** | 宏挪进**条件块**（`#ifdef XF_OPT`） | 1（同上） | `FL text char[XF_DIAG_TEXT_MAX] …` ⇒ **无 `=96`** ✓ |
| **D4** | **同名宏**出现在两个公共头（新增 `include/XF/Dup.h`） | 1（同上） | `FL text char[XF_DIAG_TEXT_MAX] …` ⇒ **无 `=96`** ✓ |
| **D5** | 枚举成员**去掉显式赋值**（`XF_QG_COUNT  = 5` → `XF_QG_COUNT`） | 1（同上） | `FL gradeNums int64_t[XF_QG_COUNT] …` ⇒ **无 `=5`** ✓ |

---

## ④ 基线重基线与「只重基线 1 份」的自证

```
$ sha256sum docs/ABI/XF_0.2.0-abi.txt docs/ABI/XF_0.2.0-abi-ptr.txt \
          docs/ABI/XF_0.2.0-typedef-prose.txt docs/ABI/XF_0.2.0-family-name.txt \
          docs/ABI/XF_0.2.0-handle-outdepth.txt
1934b689fc060c82c0d10164fc3f6312ac27a68672d5e61256ebc5e2e5b0fbdd  docs/ABI/XF_0.2.0-abi.txt
2cc41e872ced74b038ebc225feb122344e5aec11789ddf217809068ec23cac0d  docs/ABI/XF_0.2.0-abi-ptr.txt
e6a016188580ba6b75d58bb31c6bc5fc871603eda6c869f0aa575b0264a402f6  docs/ABI/XF_0.2.0-typedef-prose.txt
7730c891fdc18a89e5b03495a19e6b84f6693da23f8ce98d265f42ce2f9867dc  docs/ABI/XF_0.2.0-family-name.txt
04420fc6a48fa8730bb77028904a56d43db6e09c9b0c4d08de311c5917b9e2a9  docs/ABI/XF_0.2.0-handle-outdepth.txt
（重基线前）

$ python3 tools/abi.py --accept --root .
abi: 已接受基线 docs/ABI/XF_0.2.0-abi.txt（2641 行 / 2179 条条目）        rc=0

$ sha256sum …（重基线后）
71a92f7fc915d13fd84a851f97fd1e4fe95c0f494cae6b487fce2395162343b7  docs/ABI/XF_0.2.0-abi.txt   ← 变了（重基线的目的）
2cc41e872ced74b038ebc225feb122344e5aec11789ddf217809068ec23cac0d  docs/ABI/XF_0.2.0-abi-ptr.txt      ← 不变
e6a016188580ba6b75d58bb31c6bc5fc871603eda6c869f0aa575b0264a402f6  docs/ABI/XF_0.2.0-typedef-prose.txt ← 不变
7730c891fdc18a89e5b03495a19e6b84f6693da23f8ce98d265f42ce2f9867dc  docs/ABI/XF_0.2.0-family-name.txt  ← 不变
04420fc6a48fa8730bb77028904a56d43db6e09c9b0c4d08de311c5917b9e2a9  docs/ABI/XF_0.2.0-handle-outdepth.txt ← 不变
```

⇒ **另 4 份基线 sha256 逐字节不变**（`diff` 清单为空，`build/_abifdv_sha_before.txt` vs `…_after.txt`）。

---

## ⑤ 实测数字（每个数字都附复现命令）

| 量 | 实测 | 复现命令 |
|---|---|---|
| 基线总行数 | **2641** | `wc -l < docs/ABI/XF_0.2.0-abi.txt` |
| `FL` / `FN` / `EN` 分布 | **1242 / 450 / 487** | `grep -c '^FL ' / '^FN ' / '^EN ' docs/ABI/XF_0.2.0-abi.txt` |
| `FL` 名字序列逐条不变 | **是** | `diff <(grep '^FL ' 基线 \| awk '{print $2}') <(grep '^FL ' 新快照 \| awk '{print $2}')` |
| `FN` / `EN` 逐字节不变 | **是** | `diff <(grep '^FN ' 基线) <(grep '^FN ' 新快照)`（`EN` 同） |
| 变更条目数 | **16** 条 `FL` | `git diff --numstat docs/ABI/XF_0.2.0-abi.txt` ⇒ **16 增 / 16 删**，且全部落在 `FL ` 行 |
| 已解析（记 `符号=值`）的维数 | **8 个 token / 16 处** | `python3 build/probe6.py` |
| 未解析（只记 token）的维数 | **10 个 token / 53 处**（全是数字 + 1 个表达式 `256 * 8`） | 同上 |
| 维数 token 总处数 | **69** | 同上 |
| `--selftest` | **正控 13 / 负控 7 · asserts=41 failed=0** | `python3 tools/abi.py --selftest --root .` |
| 既有门禁测试 | `TestAbiFieldType` asserts=31 failed=0 · `TestAbiPtr` asserts=40 failed=0 · `TestTypedefProse` asserts=45 failed=0 | `python3 tests/Unit/Gate/TestAbiFieldType.py` 等 |
| 全量 ctest | 见 §5.1 | `cmake --preset dev && cmake --build build/dev -j && ctest --test-dir build/dev` |

### ⑤.1 全量 ctest（WSL · GCC 15.2.0 / CMake 4.2.3 / Ninja）

```
$ cmake --preset dev
-- XF: 编译纪律已施加于 58 个目标
-- XF 0.1.0 构型=Dev 线程=0 消毒器='' 测试=ON
-- Build files have been written to: /mnt/e/MiniMax/XF/build/dev
preset rc=0

$ cmake --build build/dev -j
[0/2] Re-checking globbed directories...
ninja: no work to do.            ← 本次**未改任何 C++ 源码**（只改 Python 工具 + 基线）
build rc=0

$ ctest --test-dir build/dev
47/64 Test #47: gate_abi .........................   Passed    7.08 sec
55/64 Test #55: gate_abi_ptr .....................   Passed    1.95 sec
59/64 Test #59: gate_typedef_prose ...............   Passed    2.57 sec
61/64 Test #61: gate_family_name .................   Passed    4.47 sec
63/64 Test #63: gate_handle_outdepth .............   Passed    1.71 sec
64/64 Test #64: gate_handle_outdepth_selftest ....   Passed    3.61 sec

100% tests passed, 0 tests failed out of 64
Total Test time (real) = 258.10 sec
ctest rc=0
```

⇒ **64/64 全绿**；其中 `gate_abi` 就是 `tools/abi.py --check`（`tests/CMakeLists.txt:806` 口径）⇒ **判绿**。

> **复测（交付窗口末，工作树已并入他人在飞的 `gate_dispatch_selftest`）**：
> `cmake --preset dev` → `cmake --build build/dev -j`（`ninja: no work to do`）
> → `ctest --test-dir build/dev` ⇒ **「100% tests passed, 0 tests failed out of 65」**
> · `gate_abi` **Passed** · `gate_dispatch_selftest`（他人新增）**Passed**
> · Total Test time (real) = 189.86 sec · **ctest rc=0**。

### ⑤.2 已解析符号一览（定义位置 + 命中处数）

| 符号 | 定义位置 | 命中处数 |
|---|---|---|
| `XF_CONV_MAX_DOF` | `include/XF/Solver/Convergence.h:102`（`#define … 8`） | 1 |
| `XF_DIAG_TEXT_MAX` | `include/XF/Core/Diag.h:60`（`#define … 96`） | 4 |
| `XF_ELEM_MAX_NODE` | `include/XF/Mesh/Mesh.h:159`（`#define … 24`，**CRLF 头**） | 2 |
| `XF_MATL_STATE_CAP` | `include/XF/Material/MaterialModel.h:64`（`#define … 32`，**CRLF 头**） | 3 |
| `XF_QUALITY_HIST_BINS` | `include/XF/Mesh/Quality.h:62`（`#define … 32`） | 1 |
| `XF_VISCO_PRONY_MAX` | `include/XF/Material/Viscoelastic.h:54`（`#define … 8`） | 2 |
| `XF_QG_COUNT` | `include/XF/Mesh/Quality.h:82`（**枚举成员**`= 5`） | 1 |
| `XF_SYMCHK_COUNT` | `include/XF/Mesh/Symmetry.h:73`（**枚举成员**`= 6`） | 2 |

---

## ⑥ 边界 9（不得改的文件）的自证

`git status --porcelain`（本组员交付态）：

```
 M docs/ABI/XF_0.2.0-abi.txt          ← 本组员（重基线 1 份）
 M tools/abi.py                       ← 本组员（rev3）
?? docs/DEFECTS/evidence/abi_fl_dim_value.md   ← 本组员（本报告）
```

> ⚠ 交付期间仓库里另有**他人在飞**的改动（`docs/BACKLOG/queue.json`、
> `tests/CMakeLists.txt`、`tools/dispatch.py`、`tests/Unit/Gate/TestDispatch.py`、
> `tools/ruling_ref_check.py`、`docs/DEFECTS/D-10-dense-rulings.md`（206 增 / 206 删）、
> `docs/DEFECTS/evidence/abi_layout_fingerprint.md` —— 均为 G13 常驻开发队列门禁
> 「裁定 180」那条线）⇒ **不属本组员路权，本组员未触碰**。
> 逐条核对：`tools/abi_ptr.py`、`tests/Unit/Gate/TestAbiPtr.py`、`docs/BACKLOG/queue.json`、
> `tests/CMakeLists.txt`、`src/CMakeLists.txt`、任何 `docs/DEFECTS/D-*.md`
> ⇒ **本组员一个字都没改**（`git diff --stat` 对这些路径为空 ⇒ 由他人在飞的那几条
> 发生在本组员工作窗口内，与本组员无因果关系）。

---

## ⑦ 需要负责人裁定（**未擅自实现**）

### ① 边界 7「条件块」与 **include guard** 的冲突 —— **已按边界精神处理，但字面口径被突破，须裁定**

**冲突事实**：XF 的 **68 个公共头一律**用
`#ifndef XF_X_H` / `#define XF_X_H` / … / `#endif` 把全文包住
⇒ **公共头里的每一个 `#define` 都位于 `#ifndef` 条件块内**
（实测：`build/probe_fl_dims.py` 打出全部 80 个整型宏的 `depth=1`）。
⇒ ⇒ **若把边界 7 字面执行（含 include guard），全仓一条宏都解析不到**
⇒ ⇒ rev3 **退化成空转**，裁定要求的「正控：改宏值 ⇒ 判红」**不可能成立**。

**本实现怎么处理的（未改判据，只补一个被字面口径挡住的必要判据）**：
**include guard 透明** —— 判据 = **文件首个**条件指令是 `#ifndef <G>` 且**紧邻下一条**指令是
`#define <G>`（同名、对象式）⇒ 该块**不计入条件深度**；
**其余一切** `#if` / `#ifdef` / `#ifndef`（含 `#else` / `#elif` 分支）**一律计入**
⇒ **配置相关假红的防护强度不变**（这正是边界 7 的立法意图）。

**为什么判定这符合边界 7 的意图而不是放松它**：
边界 7 的原文括注是「**避免配置相关假红**」⇒ 指的是**配置相关**的条件编译；
而 include guard 是**同一头只被包含一次**的机制，与配置无关，且 XF 无一例外。
若把 guard 也当条件块，则边界 7 反而**挡住了它自己要保护的那类检出**。

**需要裁定的点**（二选一，本组员已按前者实现，随时可回退）：
- **(a) 采纳「include guard 透明」**（当前实现）—— 建议；
- **(b) 坚持字面口径** —— 则 rev3 在 XF 当前头结构下**恒为空转**，
  需另设判据（例如「只认 `src/**` 之外的显式维数值表」或引入「编译期求值」路线），
  而 (b) 与裁定「纯文本、零编译」的前提也已冲突。

**实测支撑**：68 个公共头**全部**是规范的 `#ifndef G` + 紧邻 `#define G` 形态
（`build/probe4.py` ⇒ 「非规范 guard 的头文件数=**0**」）；
非 guard 的条件指令共 **142** 条 = `#ifdef __cplusplus` **136** 条（`extern "C"` 包装）
+ `#ifndef <状态码>` **6** 条（`Eval.h:91` / `Sew.h:114,123,132` / `Topology.h:93,96`
—— 状态码的幂等守卫，值是 `XF_MAKE_STATUS(...)` 表达式，**本来就不是整数字面量**）
⇒ 它们**不含任何被当作维数的整型宏**（`build/probe8.py`）。

### ② 边界 7 的加强解释（保守方向，已实现，请确认）

边界 7 字面只说「条件块内的定义不解析」。本实现**额外**把
「同名符号在**别的公共头的条件块**里另有定义」判为**歧义**（记 token），
理由：那种定义**可能**因配置而生效 ⇒ 记它的值有**假红**风险。
当前仓库**零命中**（16 处解析结果不受影响），属**只收紧解析面、不放松门禁**的方向。

---

## ⑧ 仍存疑 / 未覆盖的点

| # | 点 | 说明 |
|---|---|---|
| 1 | **括号值 / 表达式值一律不解析** | 边界 1 只授权「整数字面量」⇒ `#define X (96)`、`#define X 96 + 1`、跨行宏**都不解析**（记 token）。若日后需要覆盖，属**扩口径**，不在本次范围 |
| 2 | **只覆盖带 `typedef enum <Tag> {…} <Tag>;` 形态的枚举** | 复用 `ENUM_RE`（与 `EN` 族同一判据）⇒ 匿名枚举 / 非 typedef 枚举的成员**不可作维数解析源**（记 token） |
| 3 | **同名符号既是宏又是枚举成员 ⇒ 记 token** | 边界 6 只写了「同名宏出现在多个公共头」；跨族同名本实现按**歧义**处理（保守、确定性）。当前仓库**零命中** |
| 4 | **本项只封「宏的值」这条盲区，不封「布局指纹」** | `FL` 行仍**不带 owner**、不记 `sizeof`/偏移 ⇒ 「同名字段跨结构体归属」这一 rev2 已登记的诊断缺陷**依然存在**（rev3 未碰它） |
| 5 | **`EN` 族 394 行「跨行续行」** | 基线里 394 行既不是 `FL`/`FN`/`EN`/头注释 —— 是 `EN` 成员**跨行**导致的续行（rev2 既有行为，rev3 未改）。**它不在本次口径范围内**，故 §5 的「2641 行」按此口径计数 |
| 6 | **受控实验的变异用 `sed`** | E3 首轮即因 **CRLF 头**导致 `sed` 的 `$` 锚点失配（门禁假绿）⇒ 已修正并**逐例复核变异落盘**。后续若复用本报告的实验脚本，须保留「变异落盘复核」这一步 |
| 7 | **未覆盖的宏种类** | 位标志宏（`XF_EVAL_BIT_*`、`XF_SEG_*`、`XF_ELEM_CAP_*`，共 60 余个）**不是维数** ⇒ 不进快照 ⇒ 改它们的值**判绿**（N3 实测）。这是**正确**的：它们不改变任何数组维数 ⇒ 不改变布局 |
| 8 | **枚举体按 `,` 切分**（与 `EN` 族同一局限） | 若枚举成员的值里出现**含逗号的字符字面量**（如 `','`），切分会切脏成员名 ⇒ 该成员**不解析**（记 token）。XF 现有枚举的字符值只有 `'A'`/`'L'`/`'S'`（`Eval.h`）⇒ **零命中**；且该局限**`EN` 族本来就有**（同一切分逻辑）⇒ 不是 rev3 引入的新面 |

---

## ⑨ 复现命令清单（全部在 WSL · Ubuntu-26.04 下执行）

**环境**：`wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && …"`
（Windows 侧无 cmake/g++，Python 是 Store 桩 ⇒ **一切编译/运行走 WSL**）。

| # | 目的 | 命令 |
|---|---|---|
| 1 | 门禁自洽 | `python3 tools/abi.py --check --root .` |
| 2 | 工具自测 | `python3 tools/abi.py --selftest --root .` |
| 3 | 既有门禁 | `python3 tools/abi_ptr.py --check --root .` · `python3 tools/typedef_prose.py --check --root .` · `python3 tools/family_name.py --check --root .` · `python3 tools/handle_outdepth.py --check --root .` |
| 4 | 既有门禁测试 | `python3 tests/Unit/Gate/TestAbiFieldType.py` · `python3 tests/Unit/Gate/TestAbiPtr.py` · `python3 tests/Unit/Gate/TestTypedefProse.py` |
| 5 | 条目数 / 族分布 | `wc -l < docs/ABI/XF_0.2.0-abi.txt` · `grep -c '^FL ' / '^FN ' / '^EN ' docs/ABI/XF_0.2.0-abi.txt` |
| 6 | `FN`/`EN` 逐字节不变 | `diff <(grep '^FN ' 基线) <(grep '^FN ' 新快照)`（`EN` 同） |
| 7 | `FL` 名字序列不变 | `diff <(grep '^FL ' 基线 \| awk '{print $2}') <(grep '^FL ' 新快照 \| awk '{print $2}')` |
| 8 | 变更条目数 | `git diff --numstat docs/ABI/XF_0.2.0-abi.txt` |
| 9 | 5 份基线 sha256 | `sha256sum docs/ABI/XF_0.2.0-abi.txt docs/ABI/XF_0.2.0-abi-ptr.txt docs/ABI/XF_0.2.0-typedef-prose.txt docs/ABI/XF_0.2.0-family-name.txt docs/ABI/XF_0.2.0-handle-outdepth.txt` |
| 10 | 重基线 | `python3 tools/abi.py --accept --root .` |
| 11 | 全量 ctest | `cmake --preset dev && cmake --build build/dev -j && ctest --test-dir build/dev` |
| 12 | 受控实验（§3 全表） | `bash build/_abifdv_experiments.sh` · `bash build/_abifdv_experiments2.sh` |
| 13 | 验收复核（一条命令跑完 §5 全部） | `bash build/_abifdv_final.sh` |
| 14 | 探查脚本（本文引用的全部结构事实） | `python3 build/probe_fl_dims.py` · `python3 build/probe2.py` · `python3 build/probe3.py` · `python3 build/probe4.py` · `python3 build/probe5.py` · `python3 build/probe6.py` · `python3 build/probe8.py` |

> ⚠ 脚本与实验树都在 `build/`（`.gitignore` 已排除）⇒ **仓库本体零改动**。
> ⚠ **实验脚本的可复用性前提**：变异用 `sed`，而**目标头可能是 CRLF**
> （公共头里 **5** 个是 CRLF：`Field.h` / `Load.h` / `Sparse.h` / `MaterialModel.h` / `Mesh.h`）
> ⇒ `sed` 的 `$` 锚点会失配 ⇒ **首轮 E3 因此假绿**（已修正并逐例复核变异落盘）。
> **复用本表脚本时务必保留「变异落盘复核」这一步。**
> （**工具本身不受 CRLF 影响**：`read_text` 的 universal newline 会把 `\r\n` 归一为 `\n`
> ⇒ `XF_MATL_STATE_CAP=32` 在 CRLF 头 `MaterialModel.h` 里被正确解析（基线实测），
> E4 亦实测判红。）
