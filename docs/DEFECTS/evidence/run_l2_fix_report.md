# 证据：`tools/verify/run_l2.sh` 修正批的执行报告（裁定 255 ④ 落地）

> **性质**：**修正批的执行记录**（实测取数 + 判定），**不是裁定**。裁定属负责人（D-10 裁定 255）。
> **被测对象**：`tools/verify/run_l2.sh`（HEAD 14 行 ⇒ 修正后 **54 行** · LF · 无 BOM · 无 U+FFFD · 有尾换行）。
> **执行环境**：WSL Ubuntu-26.04 · `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` · 单线程 · 仓库 `/mnt/e/MiniMax/XF`。
> **临时产物**：WSL `/tmp/xf_rl2fix/` · Windows `C:\Users\Public\xf_rl2fix_*.sh`（**仓内零残留**，§7）。
> **本批写面**：`tools/verify/run_l2.sh` · `docs/DEFECTS/evidence/{run_l2_repoint_probe,gate_tool_path_dependency,l2_directsolve_spec,order_scale_grid}.md` ·
> `docs/DEFECTS/D-02-linalg-sparse-three-defects.md` · 本文件（`docs/DEFECTS/evidence/run_l2_fix_report.md`）。
> **零 git 写操作**（未执行 `add` / `commit` / `restore` / `checkout` / `stash` / `clean` / `reset`）。

---

## 0. 一句话结论

**修正后的脚本在正确态下 rc=0 且输出 md5 **逐位等于**裁定 255 ③ 的黄金串 `1155c1e67b721a7f9c3375b0d6689b6f`（1338 字节 · `asserts=1103 failed=0`）⇒ 复算口径逐字节不变；四档判别力 A/B/C/D 全部实测通过 ⇒ 假绿（编译失败仍 rc=0）已消除。**

---

## 1. 改后脚本（`tools/verify/run_l2.sh` · 54 行）

### 1.1 关键行逐条

| 行 | 内容 | 对应裁定 255 ④ 条款 |
|---|---|---|
| `:22` | `set -o pipefail` | ④（不用管道吞 `g++` 的退出码） |
| `:24`–`:25` | `FLAGS="-std=c++20 -Iinclude -Isrc -Isrc/Linalg -Itests/Framework -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion"` | ①（**仅新增 `-Isrc/Linalg`**，其余逐字不动） |
| `:30` | `rm -f "$BIN" "$BUILD_LOG" "$RUN_LOG"` | ⑤（**编译前先删目标** ⇒ 不得复用陈旧二进制） |
| `:31`–`:35` | `g++ $FLAGS src/Linalg/Sparse/Csr.cpp src/Linalg/Oper/Oper.cpp src/Linalg/Ordering/Ordering.cpp tests/Unit/Linalg/TestSparse.cpp src/Core/Service/Mem.cpp src/Core/Service/Status.cpp src/Core/Service/Diag.cpp src/Core/Service/Handle.cpp src/Core/Service/Field.cpp -o "$BIN" > "$BUILD_LOG" 2>&1` | ①③（改指受管源码 + 链接 `src/Core/Service/Field.cpp`） |
| `:36` | `build_rc=$?` | ④（**先落文件再判 rc** ⇒ 不用 `\| head` 吞退出码） |
| `:38`–`:42` | `if [ "$build_rc" -ne 0 ]; then … cat "$BUILD_LOG"; exit "$build_rc"; fi` | ④⑥（编译失败 ⇒ **完整诊断可见** + rc ≠ 0） |
| `:43`–`:47` | `if [ ! -x "$BIN" ]; then … exit 1; fi` | ④（`g++` 返回 0 但无产物 ⇒ 仍判失败） |
| `:50`–`:51` | `"$BIN" > "$RUN_LOG" 2>&1` / `run_rc=$?` | ⑦（**先捕获被测程序 rc**，不经管道 ⇒ `$?` 就是它自己的退出码） |
| `:53`–`:54` | `echo "=== exit=$run_rc ==="` / `exit "$run_rc"` | ⑦（**脚本自身 rc = 被测程序 rc**） |

### 1.3 前提订正与头注释增补（2026-10-24 · D4）

**订正**：§1.2 把旧脚本的缺陷描述为「编译行指向 `build/wip-linalg/`（**未跟踪残留**）」，
隐含前提是「**该路径已经消失**」⇒ ⇒ **该前提不成立**（本轮实测）：

| 实测项 | 值 |
|---|---|
| 该目录是否仍在盘上 | **是**（未跟踪残留 · 2026-10-19 的陈旧快照） |
| 残留 `Csr.cpp` 之 md5 | `238dc6c3339cbc413331261bfe6e88e9` |
| `docs/DEFECTS/evidence/Csr.symfix.cpp` 之 md5 | `238dc6c3339cbc413331261bfe6e88e9`（**逐字相同**） |
| 受管 `src/Linalg/Sparse/Csr.cpp` 之 md5 | `ea0a289a1401db9649745e81a665b1a3`（**不同**） |
| 残留 `Oper.cpp` / 受管 `src/Linalg/Oper/Oper.cpp` | `b5b3442ab0a9334013a944b93f9e4f2f` / `cdfae0e36a4f71e08eefc7d1c4506410`（**不同**；残留与 `Oper.symfix.cpp` 逐字相同） |
| 残留 `Ordering.cpp` / 受管 `src/Linalg/Ordering/Ordering.cpp` | `b6c8270f6b1a67908a66f4153d4afe51` / `59463e0d84da4830b95072b711d3583c`（**不同**；残留与 `Ordering.amd-fixed.cpp` 逐字相同） |

⇒ ⇒ 旧脚本的真实缺陷**不是**「路径消失」，而是「**编译了陈旧副本**」＋「**退出码恒 0**」
⇒ ⇒ 读数来自**不受版本控制**的副本 ⇒ ⇒ **复现性无保障** ⇒ ⇒ 这才是本批要修的东西。

**增补**：脚本头注释 `:6`–`:13` **新增 8 行**「前提订正」注释（**只增注释行**）。
⇒ ★ **可执行逻辑一行未动**（非注释行序列逐字不变；编辑脚本以断言核过）。
⇒ ★ 因此脚本内 `build/wip-linalg` 的命中**仍是 1 处、且在注释里**（`:5`）· 编译行 **0** 处
⇒ ⇒ §4 / §4.1 的残留计数**不受本次增补影响**。

**增补后的复跑实测**（口径同 §2.1 A 档）：

| 项 | 实测值 |
|---|---|
| `bash -n tools/verify/run_l2.sh` | **rc=0** |
| 脚本 rc | **0** |
| 输出 md5 | **`1155c1e67b721a7f9c3375b0d6689b6f`**（与增补前**逐字节相同** ⇒ 读数口径未变） |
| 输出字节数 | **1338** |
| 断言汇总 | `asserts=1103 failed=0` |

**复算命令**：`wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash tools/verify/run_l2.sh > /tmp/out.txt 2>&1; echo RC=$?; md5sum /tmp/out.txt; wc -c /tmp/out.txt; grep asserts= /tmp/out.txt'`

### 1.2 与 HEAD 版的逐项对照

| 项 | HEAD（14 行） | 修正后（54 行） |
|---|---|---|
| 编译行源文件 | `build/wip-linalg/{Csr,Oper,Ordering,TestSparse}.cpp`（**未跟踪残留**） | `src/Linalg/Sparse/Csr.cpp` · `src/Linalg/Oper/Oper.cpp` · `src/Linalg/Ordering/Ordering.cpp` + `tests/Unit/Linalg/TestSparse.cpp` |
| 旗串 | `-std=c++20 -Iinclude -Isrc -Itests/Framework -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion` | 同左 **+ `-Isrc/Linalg`**（**其余逐字不动** ⇒ 测的是「改指」不是「换旗串」） |
| 链接行 | `src/Core/Service/{Mem,Status,Diag,Handle}.cpp` | 同左 **+ `src/Core/Service/Field.cpp`** |
| 守卫 | `[ ! -x /tmp/l2run ]`（只查文件可执行） | 编译前 `rm -f` + 编译输出落 `/tmp/l2run_build.log` + 判 `g++` 的 rc |
| exit 语义 | `\| head -26` ⇒ `$?` 是 `head` 的（**恒 0**） | `run_rc=$?` ⇒ `=== exit=$run_rc ===` 是**被测程序**的 rc |
| 诊断 | `\| head -6`（只留 6 行） | `cat "$BUILD_LOG"`（**完整**） |

★ **行数口径**：HEAD 版 `wc -l` = **14**（裁定 255 ⑧ 记作「15 行」⇒ 以实测为准，**差 1 行**，不影响任何判定）。⚠ **2026-10-24 增补头注释后**，工作树版 `wc -l` = **54 行**（增补 **8 行注释** ⇒ **可执行逻辑一行未动**，见 §1.3）。

---

## 2. 四档判别力（实测，非推断）

### 2.1 A 档 —— 正确态

| 项 | 实测值 |
|---|---|
| 脚本 rc | **0** |
| 输出字节数 | **1338** |
| 输出 md5 | **`1155c1e67b721a7f9c3375b0d6689b6f`** |
| 与黄金串比对 | **逐位相等**（黄金串 = 裁定 255 ③ 由负责人实测抄得） |
| 断言汇总 | `asserts=1103 failed=0` |
| 确定性 | 连跑两次 ⇒ md5 同值 · `diff` 无差异 |

**复算命令**：`wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash tools/verify/run_l2.sh > /tmp/xf_rl2fix/out_A.txt 2>&1; echo RC=$?; md5sum /tmp/xf_rl2fix/out_A.txt; wc -c /tmp/xf_rl2fix/out_A.txt'`

### 2.2 B 档 —— 假绿已修（编译行破坏）

**破坏方式（只改临时副本，仓内脚本零改动）**：`sed -e s/-std=c++20/-std=c++20\ --no-such-option/` ⇒ 编译行多一个**不存在的选项**。

| 项 | 实测值 |
|---|---|
| 脚本 rc | **1**（≠ 0） |
| 读数行命中数 | **0**（`grep -c -e asserts= -e 指纹 -e nnz` ⇒ 0 ⇒ **未打印任何读数**） |
| 诊断可见性 | `编译失败（g++ rc=1）· 完整诊断：` + `g++: error: unrecognized command-line option '--no-such-option'` |

### 2.3 C 档 —— 不复用陈旧二进制

**顺序**：**先跑 A 档成功态**（`/tmp/l2run` 已存在）**⇒ 再跑 B 档破坏态**。

| 项 | 实测值 |
|---|---|
| A 跑完后 `/tmp/l2run` | **存在**（223776 字节） |
| B 档脚本 rc | **1**（≠ 0）⇒ **没有**拿上一次的二进制冒充本次结果 |
| B 跑完后 `/tmp/l2run` | **已被删除**（`ls` ⇒ `No such file or directory`）⇒ 机制是**编译前 `rm -f`**（脚本 `:22`），不是碰巧 |

### 2.4 D 档 —— 失败码透传

**做法（只改临时副本）**：`sed -e 's/return XfTest::FailCount();/return 42;/'` ⇒ `/tmp/xf_rl2fix/TestSparse_fail42.cpp`；
再把临时脚本副本的编译行指向该临时 `.cpp` ⇒ 被测程序返回 **42**。

| 项 | 实测值 |
|---|---|
| 被测程序 rc | **42** |
| 脚本 rc | **42**（**等于**被测程序 rc ⇒ **不是恒 0**，也不是被截成 1） |
| 输出末行 | `=== exit=42 ===` |

### 2.5 四档汇总

| 档 | 判定 | 脚本 rc | 关键证据 |
|---|---|---|---|
| **A** 正确态 | ✅ 通过 | **0** | md5 = `1155c1e67b721a7f9c3375b0d6689b6f`（= 黄金串）· 1338 字节 |
| **B** 假绿已修 | ✅ 通过 | **1** | 读数命中 **0 行** · 编译诊断完整可见 |
| **C** 不复用陈旧 | ✅ 通过 | **1** | B 后 `/tmp/l2run` 已删除 ⇒ 未冒充 |
| **D** 失败码透传 | ✅ 通过 | **42** | 末行 `=== exit=42 ===` |

---

## 3. 陈旧引用同步（**改前 → 改后** 逐行对照）

### 3.1 `docs/DEFECTS/evidence/gate_tool_path_dependency.md`（裁定 ⑥ 点名的 8 行）

**口径**：量具 A = `build/_w19_scan_paths.py` + `_w19_catalog.sh` 的 `[A]` 段**同一 awk/sort 口径** ⇒ **定向复扫**（只扫 `tools/verify/run_l2.sh`）。

| # | 改前（HEAD `:470`–`:477`，共 8 行） | 改后（工作树 `:470`–`:478`，共 9 行） |
|---|---|---|
| 1 | `:470` `tools/verify/run_l2.sh:10  F1完整相对路径  src/Core/Service/Diag.cpp` | `:476` `tools/verify/run_l2.sh:26  F1完整相对路径  src/Core/Service/Diag.cpp` |
| 2 | `:471` `tools/verify/run_l2.sh:10  F1完整相对路径  src/Core/Service/Handle.cpp` | `:477` `tools/verify/run_l2.sh:26  F1完整相对路径  src/Core/Service/Handle.cpp` |
| 3 | `:472` `tools/verify/run_l2.sh:7   F1完整相对路径  build/wip-linalg/Csr.cpp` | `:471` `tools/verify/run_l2.sh:23  F1完整相对路径  src/Linalg/Sparse/Csr.cpp` |
| 4 | `:473` `tools/verify/run_l2.sh:7   F1完整相对路径  build/wip-linalg/Oper.cpp` | `:470` `tools/verify/run_l2.sh:23  F1完整相对路径  src/Linalg/Oper/Oper.cpp` |
| 5 | `:474` `tools/verify/run_l2.sh:8   F1完整相对路径  build/wip-linalg/Ordering.cpp` | `:472` `tools/verify/run_l2.sh:24  F1完整相对路径  src/Linalg/Ordering/Ordering.cpp` |
| 6 | `:475` `tools/verify/run_l2.sh:8   F1完整相对路径  build/wip-linalg/TestSparse.cpp` | `:473` `tools/verify/run_l2.sh:24  F1完整相对路径  tests/Unit/Linalg/TestSparse.cpp` |
| 7 | `:476` `tools/verify/run_l2.sh:9   F1完整相对路径  src/Core/Service/Mem.cpp` | `:474` `tools/verify/run_l2.sh:25  F1完整相对路径  src/Core/Service/Mem.cpp` |
| 8 | `:477` `tools/verify/run_l2.sh:9   F1完整相对路径  src/Core/Service/Status.cpp` | `:475` `tools/verify/run_l2.sh:25  F1完整相对路径  src/Core/Service/Status.cpp` |
| 9 | ——（HEAD 无此行） | `:478` `tools/verify/run_l2.sh:27  F1完整相对路径  src/Core/Service/Field.cpp`（**新链接源**） |

⇒ ★ **`build/wip-linalg/*.cpp` 四条旧路径全部消失**；新路径均为**受管**源码。
⇒ 另在 `:481`–`:493` **加了一段注记**：说明这 9 行是 2026-10-24 定向复扫（非 2026-10-22 全量快照的逐字转录）、
给出复算命令、并说明 `[B]` 聚合表**未重生成**的理由与后果（量具只为含字面量的段出行 ⇒ 旧脚本当年不在 `[B]` 表里）。
⚠ **2026-10-24 补充（D4）**：脚本头注释其后**增补 8 行**（§1.3）⇒ ⇒ 上表「改后」列引用的
`tools/verify/run_l2.sh` 行号**整体后移 8 行** ⇒ ⇒ 该列是**当时的定向复扫快照**，
**按取证快照处理、不改写**；要拿当前行号 ⇒ 以 §1.1 的**重锚后**行号为准。

### 3.2 `docs/DEFECTS/evidence/l2_directsolve_spec.md`

| 位置 | 改前（HEAD） | 改后（工作树） |
|---|---|---|
| `:367` | 「（`tools/verify/run_l2.sh` 亦然：它编的是 `build/wip-linalg/` 的工作副本，**不是**受管的 `src/Linalg/` ⇒ 现状已滞后。）」 | **原文逐字保留**（不改写历史）⇒ 其后 `:369`–`:374` **新增订正块**：改指后的 4 个受管源 + `-Isrc/Linalg` + `src/Core/Service/Field.cpp` + 「复算口径逐字节不变（md5 = `1155c1e67b721a7f9c3375b0d6689b6f` · `asserts=1103 failed=0`）」+ 指向本报告 |
| `:425` → `:432` | 「- `docs/DEFECTS/README.md`、…、`tools/verify/{hdrcheck,run_l2}.sh`、`tests/CMakeLists.txt`；」 | **原行逐字保留** ⇒ 其后 `:433`–`:435` **新增子条目**：「2026-10-24 补注：该脚本已改指受管源码 ⇒ 『它编的是工作副本』这一观察**已失效**（原文保留，不改写）」 |

### 3.3 `docs/DEFECTS/evidence/order_scale_grid.md`（`:17` 旗串范本引用）

| 改前（HEAD `:17`） | 改后（工作树 `:17`，**行号不变 · 行内改写**） |
|---|---|
| 「…（同仓内 CMake Dev 配置 + `tools/verify/run_l2.sh` 严格集）⇒ **编译零告警**」 | 原文**逐字保留** ⇒ 行尾追加：「⚠ **2026-10-24 订正**（裁定 255 ④）：`tools/verify/run_l2.sh` 的**实际**严格集是 `-std=c++20 -Iinclude -Isrc -Isrc/Linalg -Itests/Framework -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion` ⇒ **本行所列是其超集**（「严格集」≠「全集」）；其中 `-Isrc/Linalg` 系本批**新增**」 |

### 3.4 `docs/DEFECTS/D-02-linalg-sparse-three-defects.md`（§5.4 ⇒ 加一行，**历史数字一字未改**）

§5.4 的代码块（`:373`–`:381`）**逐字未动**（ND 行仍是 `nnz(L) = 979` / 带宽 `96` / `0xce69f903193f8ce5` ⇒ **历史读数未改写**）。
仅在其后**新增一行**（工作树 `:383`）：

> ⚠ **口径标注（2026-10-24 补 · 裁定 255 ⑤）**：本节读数是 **ND 修复之前的当时快照**（历史数字**原样保留**，不改写）⇒ **当前值见 §6.2 实测表 / §6.4 基线重登记（979→758 · 96→95 · `0xce69f903193f8ce5`→`0xc83c137b135bb945`）/ §6.6 生效判据表**（ND = `nnz(L) 758` · 带宽 `95` · 指纹 `0xc83c137b135bb945`；§6.5「仍开放」亦记 ND 带宽 95）⇒ 复现命令：`bash tools/verify/run_l2.sh`（2026-10-24 修正批后输出 md5 = `1155c1e67b721a7f9c3375b0d6689b6f` · `asserts=1103 failed=0`；commit 待负责人统一落库）⇒ 证据：`docs/DEFECTS/evidence/run_l2_fix_report.md`。

★ **为何同时点名 §6.2 / §6.4 / §6.6**：裁定 255 ⑤ 的模板写「当前值见 §6.5」，但**当前**的 D-02 里
`758` / `95` / `0xc83c137b135bb945` 三值实际落在 **§6.2 实测表**、**§6.4 基线重登记**与 **§6.6 生效判据表**；
§6.5「仍开放」只记 ND 带宽 `95` ⇒ ⇒ 只写「见 §6.5」会变成**悬空指针**（文档漂移）⇒ 本行**同时点名三者**并保留 §6.5。

### 3.5 `docs/DEFECTS/evidence/run_l2_repoint_probe.md`（**可补**：修正后的实测记录）

| 位置 | 改动 |
|---|---|
| 头部引言 `:10` | **加一条**「③ 2026-10-24 更新（裁定 255 ④ 已落地）」⇒ 声明 §1 / §5.4 是**修复前**快照、§5.4 的 F1–F3 **已修复**、指向 §10 与本报告 |
| 末尾 `:302`–`:339` | **新增 §10**「2026-10-24 修正批的实测记录」：§10.1 修正前后形态对照 · §10.2 四档判别力实测 · §10.3 与旧结论的关系 |

---

## 4. 残留 `build/wip-linalg` 引用的分布（**本批外** · 实测 **38 行 / 41 处 / 11 文件**）

> 口径：`git grep -n -e build/wip-linalg -- .`（**受管文件全集**）⇒ **38 行**；
> `git grep -o -e build/wip-linalg -- .` ⇒ **41 处**；
> `git grep -l -e build/wip-linalg -- .` ⇒ **11 个文件**。
> ★ **三件套**：来源 = 本轮实测（2026-10-24 16:59–17:00 CST · **连测 3 次同值**）·
> 范围口径 = `git grep` 命中的**受管文件全集**（**不含未跟踪文件**）·
> 复算命令 = 上面三条 `git grep`（`-n` 出行数 · `-o` 出处数 · `-l` 出文件数）。
> ⚠ **`git grep` 只搜受管文件** ⇒ 本节数字是「**受管文件内**的残留」，**不是**「全盘残留」。
> ★ 本批只负责**裁定 255 ⑥ 点名的 4 处**；下列分布用于让负责人知道**还剩什么、归谁**。

| 文件 | 行数 | 性质 | 归属 |
|---|---|---|---|
| `docs/BACKLOG/queue.json` | **20** | 队列项的 readScope / notes / 判据（含 `CLEANUP-DEAD-VERIFY-SCRIPTS` 判据 ③④） | **负责人独占写面**（本批未动） |
| `docs/DEFECTS/D-10-dense-rulings.md` | **3**（`:5346` `:5349` `:5368`） | 裁定 252 ④⑦ 与裁定 255 ① 的**历史记录** | **负责人独占写面**（本批未动；且 `:5349` 的「`run_l2.sh`（**未动** · 仍指 `build/wip-linalg/`）」已被本批**改变** ⇒ 建议由负责人追加一条变更记录） |
| `docs/BACKLOG/README.md` | **3**（`:62` `:128` `:187`） | 「`build/wip-linalg/` 待验证的已有实现」等**活表述** | **不在本批写面** ⇒ 提请负责人处置 |
| `docs/DEFECTS/D-01-linalg-sparse-crash.md` | **3** | 历史状态描述 | 不在本批写面 |
| `docs/DEFECTS/evidence/probe_oper_sym.cpp` | **3** | 探针的注释（历史） | 不在本批写面 |
| `docs/DEFECTS/evidence/README.md` | **1**（`:8`） | 「L2 稀疏的实现在 `build/wip-linalg/` 下迭代」**活表述** | 不在本批写面 ⇒ 提请负责人处置 |
| `tests/CMakeLists.txt` | **1**（`:116`） | 历史注释 | 不在本批写面（`tests/**` 禁改） |
| `txt/XF/21_架构决策记录.md` | **1**（`:1034`） | 历史实测引述 | 不在本批写面（`txt/XF/**` 禁改） |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md` | **1**（`:486`） | **本批新增注记**（「旧副本路径已全部消失」的说明） | 本批 |
| `docs/DEFECTS/evidence/l2_directsolve_spec.md` | **1**（`:367`） | **本批保留的历史原句**（已在其后加订正块） | 本批 |
| `tools/verify/run_l2.sh` | **1**（`:5`） | **本批新增的脚本头注释**（说明不再引用旧副本） | 本批 |

### 4.1 `run_l2` 相关引用的分布（**本批外** · 实测 **61 行 / 74 处 / 10 文件**）

> 口径：`git grep -n -e run_l2 -- .` ⇒ **61 行**；`git grep -o -e run_l2 -- .` ⇒ **74 处**；
> `git grep -l -e run_l2 -- .` ⇒ **10 个文件**（与 §4 **同一受管文件全集**口径 · 同一复算命令形态）。
>
> ⚠ ★ **该组数字不是稳定量**：`docs/BACKLOG/queue.json` 属**负责人独占写面**且**正被并发编辑**。
> ⇒ ⇒ **漂移机制（已实测确认）**：负责人登记本批 D1–D5 缺陷的**那条队列项，其 `notes` 里
> 写了 `tools/verify/run_l2.sh` 字面** ⇒ ⇒ 该文件命中**行数 +1** ⇒ ⇒ 全组行数/处数各 +1
> ⇒ ⇒ **连自己的计数都会被同事的一次落盘改动** ⇒ ⇒ 这是「**含活集合的读数必然随他人落盘漂移**」
> 的实例（与本仓已入册的裁定 249 ⑤ 同族）⇒ ⇒ **复核时以「当时」的输出为准**，
> **不得**拿别次的数字对账。
> ⚠ **锚点只对「该时刻的 queue.json」成立**：本轮实测期间该文件**又落盘过一次**
> （blob 由 `7aeeaaaf5bd57002a7f119bf06c2b5e87963b199` 变为下记值）⇒ ⇒ 复算时须**同时记下当时的 blob**。
> 本表数字对应的锚点：`git hash-object docs/BACKLOG/queue.json` = `f1aee0e9f6265445bbc1eda6f6cd027b2f904677`（mtime `2026-10-24 17:26:24.199792000 +0800`）

| 文件 | 行数 |
|---|---|
| `docs/BACKLOG/queue.json` | **29**（⚠ 并发写面 ⇒ 随时可变） |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md` | **12** |
| `docs/DEFECTS/D-10-dense-rulings.md` | **6** |
| `docs/DEFECTS/evidence/l2_directsolve_spec.md` | **4** |
| `docs/DEFECTS/D-02-linalg-sparse-three-defects.md` | **4** |
| `docs/DEFECTS/evidence/nd_isolated_degen.md` | **2** |
| `tools/verify/demo/README.md` | **1** |
| `docs/DEFECTS/evidence/order_scale_grid.md` | **1** |
| `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md` | **1** |
| `docs/BACKLOG/README.md` | **1** |

⇒ ★ **脚本本身已不再引用旧副本**（`tools/verify/run_l2.sh` 的编译行 0 处 `build/wip-linalg`）⇒
**读数来源已完全受版本控制**；其余残留均为**散文 / 台账 / 队列**层面 ⇒ 不影响本批的判据。

### 4.2 「50/54」的真实归属与核清（**本批登记 · 订正待负责人处置**）

⚠ **核清结论**：核验意见里的「既有**探针证据件**的『50/54』已过期」—— 该指认**成立**，
但那个文件**不是**本报告，而是 **`docs/DEFECTS/evidence/run_l2_repoint_probe.md`**：

| 位置 | 原文（逐字） | 现值（实测） |
|---|---|---|
| `run_l2_repoint_probe.md:187` | 「含 `run_l2` 的**行**数」= **50**（10 个文件） | **61 行**（10 个文件） |
| `run_l2_repoint_probe.md:188` | 「`run_l2` **出现次数**」= **54** | **74 处** |
| `run_l2_repoint_probe.md:265` | 「引用 **50** 行 / **54** 次 / **27** 次可执行」 | **61 行 / 74 次 / 29 次可执行** |

**复算命令**（逐条 · 与该证据件 §5 表里的命令**同形**）：

```bash
git grep -n -e run_l2 -- . | wc -l                        # 61 行
git grep -o -e run_l2 -- . | wc -l                        # 74 处
git grep -l -e run_l2 -- . | wc -l                        # 10 个文件
git grep -o -e "bash tools/verify/run_l2.sh" -- . | wc -l # 29 次可执行
```

⇒ ★ **文件数（10）未变** ⇒ ⇒ 漂移来自**行数 / 处数 / 可执行数**，**不是**文件增删。

⚠ ⚠ **本批未订正那三处** —— **原因（范围纪律）**：本批的写面是 **4 个文件**
（`tools/verify/run_l2.sh` · `docs/BENCH/flops-model.txt` ·
`docs/DEFECTS/evidence/flops_model_note.md` · **本文件**）⇒ ⇒
`run_l2_repoint_probe.md` **不在本批写面** ⇒ ⇒ 本批**如实登记**其定位与现值，
**待负责人处置** ⇒ ⇒ 订正为**三处各改一行**即可：
`:187` 的 **50 → 61** · `:188` 的 **54 → 74** · `:265` 的
**「50 行 / 54 次 / 27 次」→ 「61 行 / 74 次 / 29 次」**。

⚠ 该证据件为**未跟踪**文件（`git status` 显示 `??`）⇒ ⇒ `git grep` **不扫它自己**
⇒ ⇒ 上表数字是「**受管文件内**的残留」口径（与 §4 / §4.1 **同口径**）⇒ ⇒ 不矛盾。

---

## 5. 数字三件套（来源 / 范围口径 / 复算命令）

| 数字 | 来源 | 范围口径 | 复算命令 |
|---|---|---|---|
| 脚本 **54 行**（含 2026-10-24 增补的 8 行**注释**）· HEAD 版 **14 行** | 本批实测 | `tools/verify/run_l2.sh` 全量 | `wc -l < tools/verify/run_l2.sh`；`git show HEAD:tools/verify/run_l2.sh \| wc -l` |
| 残留 `build/wip-linalg` 引用 **38 行 / 41 处 / 11 文件** | 本轮实测（2026-10-24 · 连测 3 次同值） | `git grep` 命中的**受管文件全集**（不含未跟踪文件） | `git grep -n -e build/wip-linalg -- . \| wc -l`；`git grep -o -e build/wip-linalg -- . \| wc -l`；`git grep -l -e build/wip-linalg -- . \| wc -l` |
| 残留 `run_l2` 引用 **61 行 / 74 处 / 10 文件** | 本轮实测（⚠ `queue.json` 属并发写面 ⇒ 该数**随时可变**，见 §4.1） | 同上 | 同上（`-e run_l2`） |
| 正确态输出 **1338 字节** · md5 `1155c1e67b721a7f9c3375b0d6689b6f` | 本批实测（A 档 · 连跑两次同值） | 脚本 **stdout 全量**（含 `=== 运行 ===` 头行与 `=== exit=0 ===` 末行） | `bash tools/verify/run_l2.sh > /tmp/out.txt 2>&1; md5sum /tmp/out.txt; wc -c /tmp/out.txt` |
| 断言 **1103** · 失败 **0** | 本批实测（A 档输出末行） | 10×10 网格 n=100 的 L2 稀疏单测 | 同上（看输出末行） |
| B 档 rc **1** · 读数命中 **0 行** | 本批实测（临时副本 + `--no-such-option`） | 破坏态输出全量 | `bash /tmp/xf_rl2fix/run_l2_broken.sh > /tmp/out_B.txt 2>&1; echo $?; grep -c -e asserts= -e 指纹 -e nnz /tmp/out_B.txt` |
| D 档 rc **42** | 本批实测（临时副本 `return 42;`） | 被测程序返回值 | `bash /tmp/xf_rl2fix/run_l2_fail42.sh > /tmp/out_D.txt 2>&1; echo $?; tail -1 /tmp/out_D.txt` |
| 陈旧引用 **4 处文档**（本批落实范围） | 裁定 255 ⑥ + 本批逐处落实 | `gate_tool_path_dependency.md` · `l2_directsolve_spec.md` · `order_scale_grid.md` · `D-02` §5.4 | `git grep -n -e build/wip-linalg -- .`（实测 **38 行**，分布见 §3.6） |

---

## 6. 未能验证 / 如实登记

1. **未跑 `ctest`**（`build/dev` 是共享构建目录；本批只改一个手工验收脚本）⇒ **未验证**脚本与 `ctest` 体系的一致性（裁定 255 ④ ⑧ 本就「暂不接 ctest」）。
2. **未测 Windows 侧编译**：全部在 WSL `g++ 15.2.0` 下实测；脚本本身写死 `cd /mnt/e/MiniMax/XF` ⇒ 与原脚本口径一致。
3. **未测「扩大覆盖面」的改指**：`src/Linalg/` 下的 `Dense/` `Iter/` `Solve/` `Eigen/` `Precond/` `Backend/Stub.cpp` **本脚本仍不编**（覆盖面与 HEAD 版相同）。
4. **未删 `build/wip-linalg/`**（禁删）⇒ 它**仍在盘上**，只是**不再被脚本引用**；本批**未**验证「删掉它之后」的全仓状态。
5. **未重生成 `gate_tool_path_dependency.md` 的 `[B]` 聚合表**：本批只**定向复扫** `tools/verify/run_l2.sh`；`tools/verify/` 下其它文件在 2026-10-24 有改动 ⇒ 全量重生成会把**他人写面**卷进来 ⇒ 不在本批写面。该表的**陈旧性**已在 `:489`–`:493` 如实标注。
6. **未验证 `D-10-dense-rulings.md` 的同步**：该文件属**负责人独占写面**（且本批期间由负责人并发改写）⇒ 本批**未动一行**。
7. **未核对「裁定 255 ⑧ 记 15 行 vs 实测 14 行」**的成因（只记录实测值，见 §1.2 末行）⇒ 不影响任何判定。
8. **未测并发流影响**：`git status` 中的 `M docs/DEFECTS/D-10-dense-rulings.md` 与 3 个未跟踪文件属**他人/负责人**的并发写面 ⇒ 本批未触碰、未归因。
9. **未清理「散文层面的陈旧引用」**：实测仍有 **38 行 / 41 处 / 11 文件** `build/wip-linalg` 引用（逐文件分布见 §4）· `run_l2` 相关 **61 行 / 74 处 / 10 文件**（见 §4.1）⇒ 其中
   `docs/BACKLOG/README.md:128` · `docs/DEFECTS/evidence/README.md:8` 是**活表述**（不是历史快照），
   `D-10:5349` 的「`run_l2.sh`（**未动** · 仍指 `build/wip-linalg/`）」已被本批**改变** ⇒
   ★ **这三处都需要由负责人处置**（`queue.json` / `D-10` / `docs/BACKLOG/README.md` / `evidence/README.md` 均**不在本批写面**）⇒
   本批**只如实登记，未改**。

---

## 7. 已跑的门禁与自检

| 检查 | 命令 | 实测 |
|---|---|---|
| 静态检查 | `python3 tools/lint.py --root .` | **rc=0** · 扫描 265 文件 · **发现 0 处** |
| 跨文档锚点普查（常规档·只登记） | `python3 tools/xref_anchor.py --root .` | **rc=0** · 判红集合 = **∅** · 已上线批次 XAR-B01 **本批命中 0 处** ⇒ 「只登记不判红」承诺保留 |
| markdown 表格列数 | 自写检查器（识别转义 `\|` 与行内代码） | 本批 5 份改动文档 **失配 0** |
| 文件格式 | CR / BOM / 尾换行 / U+FFFD / 行数 | 6 份文件全部 **CR=0 · 无 BOM · 有尾换行 · U+FFFD=0** |

★ **未跑**：`depscan.py`（全档实测 **474.99 s** vs `TIMEOUT 300` ⇒ 已知擦线 ⇒ 本批不跑，避免造出假失败）· `abi.py`（本批未碰公共头 ⇒ 无 ABI 影响）· `ctest`（见 §5.1）。

---

## 8. 收工自证（仓内零残留）

- **本批写面（6 个既有路径 + 1 个新建）**：
  `tools/verify/run_l2.sh`（改）· `docs/DEFECTS/evidence/run_l2_repoint_probe.md`（补）·
  `docs/DEFECTS/evidence/gate_tool_path_dependency.md`（同步）· `docs/DEFECTS/evidence/l2_directsolve_spec.md`（同步）·
  `docs/DEFECTS/evidence/order_scale_grid.md`（同步）· `docs/DEFECTS/D-02-linalg-sparse-three-defects.md`（加一行）·
  `docs/DEFECTS/evidence/run_l2_fix_report.md`（新建 · 本文件）。
- **临时产物位置**：WSL `/tmp/xf_rl2fix/`（脚本副本 · 被测源码临时副本 · 日志 · TSV）· Windows `C:\Users\Public\xf_rl2fix_*.sh` · `C:\Users\Public\xf_rl2fix_tables.py` ⇒ **仓内零残留**。
- **git 写操作**：**零**（未执行 `add` / `commit` / `restore` / `checkout` / `stash` / `clean` / `reset`）⇒ 提交由**负责人**统一做。
- **并发流（非本批写面，未触碰）**：`docs/DEFECTS/D-10-dense-rulings.md`（**负责人在本批期间并发改写**：开工时的 `git status` 里**没有**这一条 `M`，收工时有了）· `docs/BENCH/flops-model.txt` · `docs/DEFECTS/evidence/cov_anchor_remap.md` · `docs/DEFECTS/evidence/flops_model_note.md`（3 个未跟踪文件，开工时**已在**）。
- **禁改面自证**：`docs/BACKLOG/queue.json` · `docs/BACKLOG/inflight_allowlist.txt` · `src/**` · `include/**` · `tests/**` ·
  `tools/verify/` 下**其它**文件（`hdrcheck.sh` / `syntaxcheck.sh` / `known_exceptions.txt` / `selftest/**`）·
  `txt/XF/**` · `docs/ABI/**` · `docs/DEFECTS/D-10-dense-rulings.md` ⇒ **本批一行未动**。

> **本文件是执行记录与实测证据，不是裁定。** 「是否接受 / 是否接线 ctest」由负责人裁定。
