# 证据：`tools/verify/run_l2.sh` 改指 `src/Linalg/` 的实测探针

> **性质**：纯实测取数，**不是裁决**。本轮**唯一写面 = 本文件**；未改任何产品文件、脚本、头、测试、台账、队列。
> **被测对象**：`tools/verify/run_l2.sh`（14 行）· 其编译行指向的 `build/wip-linalg/*.cpp`（**未受版本管理的旧副本**）。
> **核心问题**：把编译行改指 `src/Linalg/` 后，**已登载的复算口径 `asserts=1103 failed=0` 会不会变**？
> **§4 一句话结论**：**实测不变** —— 已登载基线 / 现状脚本 / 改指后 三方**逐字节相同**（同一 MD5）。
> **两条限定**：① 改指**不是纯路径替换**（缺 2 处必要补充，见 §2）；② 该脚本自身有 **3 处恒绿/假绿机制**（§5.4）
> ⇒ 「改指后仍全绿」**不能**单独作为「改指正确」的证据。
> **③ 2026-10-24 更新（裁定 255 ④ 已落地）**：脚本已**改指 + 修守卫 + 修 exit 语义** ⇒ 本文件 §5.4 的
> F1–F3 **已修复**；修复后实测见 **§10** 与 `docs/DEFECTS/evidence/run_l2_fix_report.md`
> ⇒ 本文件 §1 / §5.4 记录的是**修复前**的原脚本，**原样保留**作历史快照。

---

## 0. 环境与量具

- **执行环境**：WSL（Ubuntu-26.04）· `g++` · 单线程（本轮实测）· 仓库 `/mnt/e/MiniMax/XF`（脚本第 4 行自带 `cd`）
- **临时产物**：WSL `/tmp/xf_rl2/` · Windows `%TEMP%\xf_rl2\`（**仓内零残留**，§9）
- **未触碰**：`build/dev`（共享构建目录）· `build/wip-linalg/`（**只读**，未删未改）
- **读范围**：`tools/verify/run_l2.sh` · `src/Linalg/**`（grep + 必要片段）· `include/XF/**`（grep）· `docs/DEFECTS/{D-02,D-10,evidence/*}`（grep 定位）· `docs/BACKLOG/queue.json`（只读）

## 1. 原脚本的编译/链接行逐字清单

**全文 14 行**（转引自 `tools/verify/run_l2.sh`，逐字；行号为仓内真实行号）：

```bash
 1  #!/usr/bin/env bash
 2  # L2 稀疏实现当前的实测状态（不含 CMake，直接 g++）
 3  set -u
 4  cd /mnt/e/MiniMax/XF || exit 2
 5  FLAGS="-std=c++20 -Iinclude -Isrc -Itests/Framework -Wall -Wextra -Werror \
 6  -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion"
 7  g++ $FLAGS build/wip-linalg/Csr.cpp build/wip-linalg/Oper.cpp \
 8      build/wip-linalg/Ordering.cpp build/wip-linalg/TestSparse.cpp \
 9      src/Core/Service/Mem.cpp src/Core/Service/Status.cpp \
10      src/Core/Service/Diag.cpp src/Core/Service/Handle.cpp -o /tmp/l2run 2>&1 | head -6
11  if [ ! -x /tmp/l2run ]; then echo "编译失败"; exit 1; fi
12  echo "=== 运行 ==="
13  /tmp/l2run 2>&1 | head -26
14  echo "=== exit=$? ==="
```

**外部命令逐条清点**（本轮实测：逐行分类，非推断）：第 4 行 `cd`（内建）· 第 **7–10 行 `g++`**（**编译 + 链接同一条**，无独立链接行）· 第 10 行 `head -6`（编译输出截断器）· 第 11 行 `[`（内建测试）· 第 13 行 `/tmp/l2run`（第 10 行的产物）· 第 13 行 `head -26`。

★ **没有 `ar`、没有独立链接行、没有 `cmake`**（脚本自述「不含 CMake，直接 g++」）⇒ **编译行与链接行是同一条 `g++`** ⇒ 改指只需改这一条。
★ 指向旧副本的**只有第 7、8 行**（4 个 `.cpp`）；第 9、10 行的 4 个 `src/Core/Service/*.cpp` **已在受管位置**。

**旧副本与 HEAD 的分叉量**（本轮实测，口径 = `git diff --no-index --numstat` 的新增/删除行；逐条复算命令见 §6）：

| 旧副本 → HEAD 对应文件 | 新增行 | 删除行 |
|---|---|---|
| `build/wip-linalg/Csr.cpp` → `src/Linalg/Sparse/Csr.cpp` | 16 | 2 |
| `build/wip-linalg/Oper.cpp` → `src/Linalg/Oper/Oper.cpp` | 376 | 75 |
| `build/wip-linalg/Ordering.cpp` → `src/Linalg/Ordering/Ordering.cpp` | 455 | 79 |
| `build/wip-linalg/TestSparse.cpp` → `tests/Unit/Linalg/TestSparse.cpp` | 0 | 0（**逐字相同**） |

⚠ 登记值（`queue.json:479`「`Oper.cpp` 差 76 行、`Ordering.cpp` 差 37 行」）**与本轮实测口径不同**（实测删除行 75 / 79）；登记值**未给口径与时点** ⇒ 按数字三件套（§6）一律以 `--numstat` 实测为准，不与登记值直接相减。

## 2. 改指副本的实测

**改指映射**（只改副本；旗串照抄脚本原行，未换旗串）：`build/wip-linalg/Csr.cpp` → `src/Linalg/Sparse/Csr.cpp`；`build/wip-linalg/Oper.cpp` → `src/Linalg/Oper/Oper.cpp`；`build/wip-linalg/Ordering.cpp` → `src/Linalg/Ordering/Ordering.cpp`；`build/wip-linalg/TestSparse.cpp` → `tests/Unit/Linalg/TestSparse.cpp`（4 个目标**均存在**，本轮实测）。

### 2.1 PROBE A —— 纯改指（旗串逐字照抄，**不加任何东西**）

**编译失败**（BUILD_RC=1）。第一个错误逐字：

```
src/Linalg/Sparse/Csr.cpp:58:10: fatal error: LinalgInternal.h: No such file or directory
   58 | #include "LinalgInternal.h"
      |          ^~~~~~~~~~~~~~~~~~
compilation terminated.
src/Linalg/Oper/Oper.cpp:89:10: fatal error: LinalgInternal.h: No such file or directory
src/Linalg/Ordering/Ordering.cpp:241:10: fatal error: LinalgInternal.h: No such file or directory
```

**归因**：**缺 include 路径**（非缺文件、非旗串差异、非链接缺符号）。`src/Linalg/LinalgInternal.h` 存在于仓内，但三个 `.cpp` 位于其**子目录** ⇒ 引号包含先查 `.cpp` 自身目录（不中）⇒ 再查 `-Iinclude` `-Isrc` `-Itests/Framework`（均不中）⇒ 须 `-Isrc/Linalg`。
★ 补充事实：CMake 侧**已有**该路径（`xf_linalg` 目标加 `src/Linalg`，转引 `queue.json:479`「已由负责人接线」）⇒ **只有这条裸 `g++` 命令行缺**。

### 2.2 PROBE B —— 改指 + `-Isrc/Linalg`（其余旗串照抄）

**编译通过、链接失败**（BUILD_RC=1）。错误逐字：

```
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/ccTcWPoB.o: in function `(anonymous namespace)::AcquireVecView(unsigned long, double const**, long*)':
Oper.cpp:(.text+0x25c): undefined reference to `XfField_View'
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/ccTcWPoB.o: in function `(anonymous namespace)::AcquireVecViewMut(unsigned long, double**, long*)':
Oper.cpp:(.text+0x343): undefined reference to `XfField_ViewMut'
collect2: error: ld returned 1 exit status
```

**归因**：**链接缺符号**。`XfField_View` / `XfField_ViewMut` 定义在 **`src/Core/Service/Field.cpp`**（本轮 grep 实测命中 `src/Core/Service/Field.cpp:256` 与 `:39` 的导出说明）；HEAD 的 `src/Linalg/Oper/Oper.cpp` 走 ADR-0025 的句柄级通道 ⇒ 引用之；旧副本 `build/wip-linalg/Oper.cpp` **早于**该通道 ⇒ 不引用 ⇒ 旧编译行不需要 `Field.cpp`。脚本第 9、10 行的 4 个 `src/Core/Service/*.cpp` **不含 `Field.cpp`** ⇒ 须补。

### 2.3 PROBE C —— 改指 + `-Isrc/Linalg` + 链接行补 `src/Core/Service/Field.cpp`

**编译成功（BUILD_RC=0）· 运行成功（RUN_RC=0）· 编译输出 0 字节（严格告警集下零告警零错误）**。**关键读数逐字**（本轮实测）：

```
== L2 稀疏 · 阶段 1/2 对账 ==
  SpMV 对稠密对称补全: max|Δ| = 0.000e+00  (‖Ax‖₂ = 20.392379)
  T-a1 对称存储 SpMVTranspose vs SpMV: max|Δ| = 0.000e+00
  T-a2 一般矩阵 Aᵀᵀ vs A: max|Δ| = 0.000e+00
  点积 100 次逐位相同: 是 (值 = -2.166078720206890)
  对称性抽样: asymRel = 0.000e+00  skewRel = 0.000  agree = 1
  NATURAL 指纹 = 0x3cea9f2d76102aa5  100 次逐位相同 = 是  nnz(L) = 1009  带宽 = 10（自然序 10）
  RCM     指纹 = 0x679cf44095278525  100 次逐位相同 = 是  nnz(L) = 805  带宽 = 10（自然序 10）
  ND      指纹 = 0xc83c137b135bb945  100 次逐位相同 = 是  nnz(L) = 758  带宽 = 95（自然序 10）
  AMD     指纹 = 0xa634fdcc9c092a55  100 次逐位相同 = 是  nnz(L) = 656  带宽 = 82（自然序 10）
  COLAMD  指纹 = 0x30f03c8cbdf10045  100 次逐位相同 = 是  nnz(L) = 656  带宽 = 97（自然序 10）
  Apply 后 ‖(PAPᵀ)(Px) − Ax‖∞ = 8.882e-16
  EstimateFill NATURAL nnz(L) =   1739  带宽 =  12  相对自然序 1.00×
  EstimateFill RCM     nnz(L) =   1354  带宽 =  12  相对自然序 0.78×
  EstimateFill AMD     nnz(L) =   1026  带宽 = 123  相对自然序 0.59×
  EstimateFill ND      nnz(L) =   1201  带宽 = 130  相对自然序 0.69×
[LinalgSparse] asserts=1103 failed=0
```

**探针自检**：PROBE C 二次运行输出与首次**逐字节相同**（RERUN_IDENTICAL=YES）。
★ **覆盖面未变**：改指前后仍只编 `Csr`/`Oper`/`Ordering` + `TestSparse` 4 个 TU；`src/Linalg/` 下的 `Dense/` `Iter/` `Solve/` `Eigen/` `Precond/` `Backend/Stub.cpp` **本脚本不编**。

## 3. 与现行基线的逐项对比

### 3.1 三方字节对账（本轮实测，`diff` + `md5sum`）
| 代号 | 内容 | 来源 | 行数 | MD5 |
|---|---|---|---|---|
| A | 已登载基线代码块 | 转引 `nd_isolated_degen.md:261-278` | 18 | `bb203066c62f9f6a72db9c15100fe692` |
| B | 现状脚本读数 | 本轮实测（原脚本原样跑） | 18 | 同上 |
| C | 改指后读数 | 本轮实测（PROBE C） | 18 | 同上 |

**A_EQ_B=YES · A_EQ_C=YES · B_EQ_C=YES** ⇒ 三方**逐字节相同**（A 含末行 `=== exit=0 ===`，C 侧补同形末行后比对）。原脚本整份输出（含 `=== 运行 ===` 头行）19 行、MD5 `1155c1e67b721a7f9c3375b0d6689b6f`，二次重跑同 MD5 ⇒ **确定性成立**。

### 3.2 逐项读数对比（基线 A vs 改指后 C）

| # | 读数项 | 已登载基线（转引 A） | 改指后实测（本轮） | 判定 |
|---|---|---|---|---|
| 1 | SpMV 对稠密对称补全 | `max\|Δ\| = 0.000e+00`（`‖Ax‖₂ = 20.392379`） | 同左 | 一致 |
| 2 | T-a1 对称存储 SpMVTranspose vs SpMV | `max\|Δ\| = 0.000e+00` | 同左 | 一致 |
| 3 | T-a2 一般矩阵 Aᵀᵀ vs A | `max\|Δ\| = 0.000e+00` | 同左 | 一致 |
| 4 | 点积 100 次逐位相同 | 是（`-2.166078720206890`） | 同左 | 一致 |
| 5 | 对称性抽样 | `asymRel = 0.000e+00` `skewRel = 0.000` `agree = 1` | 同左 | 一致 |
| 6 | NATURAL | `0x3cea9f2d76102aa5` / nnz(L) 1009 / 带宽 10 | 同左 | 一致 |
| 7 | RCM | `0x679cf44095278525` / nnz(L) 805 / 带宽 10 | 同左 | 一致 |
| 8 | ND | `0xc83c137b135bb945` / nnz(L) 758 / 带宽 95 | 同左 | 一致 |
| 9 | AMD | `0xa634fdcc9c092a55` / nnz(L) 656 / 带宽 82 | 同左 | 一致 |
| 10 | COLAMD | `0x30f03c8cbdf10045` / nnz(L) 656 / 带宽 97 | 同左 | 一致 |
| 11 | Apply 后残差 | `8.882e-16` | 同左 | 一致 |
| 12 | EstimateFill NATURAL | 1739 / 12 / 1.00× | 同左 | 一致 |
| 13 | EstimateFill RCM | 1354 / 12 / 0.78× | 同左 | 一致 |
| 14 | EstimateFill AMD | 1026 / 123 / 0.59× | 同左 | 一致 |
| 15 | EstimateFill ND | 1201 / 130 / 0.69× | 同左 | 一致 |
| 16 | 断言汇总 | `asserts=1103 failed=0` | 同左 | 一致 |
| 17 | 脚本末行 | `=== exit=0 ===` | 同形（**常量**，见 §5.4） | 一致（但非测量值） |

**17/17 项一致，0 项差异。**

### 3.3 既存陈旧项（★ 与改指**无关**，改指前后同样存在）

`D-02-linalg-sparse-three-defects.md` 的 **§5.4 代码块（第 374–380 行）**记录的是**修 ND 之前**的读数：

| 排序 | D-02 §5.4 记录（转引 `:374-378`） | 现状脚本 & 改指后实测（本轮） | 差异 |
|---|---|---|---|
| NATURAL | nnz(L) 1009 / 带宽 10 | 1009 / 10 | 无 |
| RCM | nnz(L) 805 / 带宽 10 / `0x679cf44095278525` | 同左 | 无 |
| **ND** | **nnz(L) 979 / 带宽 96 / `0xce69f903193f8ce5`** | **nnz(L) 758 / 带宽 95 / `0xc83c137b135bb945`** | **有（既存漂移）** |
| AMD | nnz(L) 656 / 带宽 82 / `0xa634fdcc9c092a55` | 同左 | 无 |
| COLAMD | nnz(L) 656 / 带宽 97 / `0x30f03c8cbdf10045` | 同左 | 无 |

⇒ ND 更新值登记在 **D-02 §6.5 表（`:429`）**，而 §5.4 的代码块**未同步** ⇒ **陈旧漂移在改指前就存在**（本轮实测：原脚本也输出 758/95/`0xc83c…`）⇒ **不能归因于改指**。

## 4. 决定性结论（只给数据与判定，不替负责人裁定）

**判定：改指后，这条复算口径【不变】。**

1. **逐字节相同**：已登载基线（转引 `nd_isolated_degen.md:261-278`）= 现状脚本读数 = 改指后读数，三者 MD5 同为 `bb203066c62f9f6a72db9c15100fe692`（§3.1）。
2. **17/17 项读数一致、0 差异**（§3.2），含 `asserts=1103 failed=0`、5 族排序指纹 / nnz(L) / 带宽、SpMV 对拍、EstimateFill。
3. **旧副本与 HEAD 的分叉不改数**：`Oper.cpp`（+376/−75）与 `Ordering.cpp`（+455/−79）的分叉**未产生任何读数差异** ⇒ 分叉落在**不影响本脚本 17 项读数**的路径上。
4. **覆盖面不变**：改指前后同为 4 个 TU。**确定性**：PROBE C 二次运行逐字节相同；原脚本二次重跑同 MD5。

**但「不变」的前提是补齐 2 处**，否则**根本编不出**（§2.1 / §2.2）：① 旗串补 `-Isrc/Linalg`（私有头 `LinalgInternal.h`）；② 链接行补 `src/Core/Service/Field.cpp`（`XfField_View` / `XfField_ViewMut`）⇒ 这两处**已超出「纯路径替换」** ⇒ 「改指」若按字面只换路径 ⇒ **编译必败**。

**「不变」的范围边界**：只覆盖**该脚本打印的 17 项读数 + 断言汇总**；**不覆盖**逐条断言明细（该二进制只输出汇总，无逐条导出）、**不覆盖** `ctest` 其它测试项、**不覆盖** Windows 侧编译。

## 5. 全仓引用点清单（只列不改）

### 5.1 引用总量（本轮实测，口径 = 全部受版本管理的文件）
| 口径 | 数量 | 复算命令 |
|---|---|---|
| 含 `run_l2` 的**行**数 | **61**（10 个文件） | `git grep -n -e run_l2 -- . \| wc -l` |
| `run_l2` **出现次数** | **74** | `git grep -o -e run_l2 -- . \| wc -l` |
| **可执行形式** `bash tools/verify/run_l2.sh` | **29** 行 / 29 次 | `git grep -o -e "bash tools/verify/run_l2.sh" -- . \| wc -l` |

★ 其余 **45** 行 / 45 次为仅路径·散文引用（74 − 29）。
★ 量具自警：首轮用 ripgrep 扫描只得 9 文件 / 48 次（**漏掉 `D-10-dense-rulings.md` 3 行与 `l2_directsolve_spec.md:425`**）⇒ **以 `git grep` 结果为准**。
★ **读数性质（2026-10-24 订正）**：以上三行是**活集合读数**（分母 = 当下受版本管理的全部文件）⇒ ⇒ **任何一次落盘都可能改变它们**（本轮实测：负责人登记本批缺陷的队列项 `notes` 里写了本脚本路径 ⇒ 命中行数 +1）⇒ ⇒ ⇒ **引用前必须复算**，不得把它们当常量；本节数值对应 **`docs/BACKLOG/queue.json` 的 blob `f1aee0e9f6265445bbc1eda6f6cd027b2f904677`**（测量时刻锚点）⇒ ⇒ 复算命令：`git grep -n -e run_l2 -- . | wc -l` · `git grep -o -e run_l2 -- . | wc -l` · `git grep -o -e "bash tools/verify/run_l2.sh" -- . | wc -l`。

### 5.2 可执行形式（27 处）—— 取的都是「L2 稀疏单测汇总 + 5 族排序指纹/nnz(L)/带宽」

| 文件:行 | 队列项 ID（转引 `queue.json`） | 读数关注点 | 改指后是否失效 |
|---|---|---|---|
| `queue.json:80` | `D02-B` | AMD/COLAMD 商图 nnz(L)=656 与参考逐字相同 | **否** |
| `queue.json:99` | `D02-F` | ND 两侧子域编号 / 带宽照常打印 | **否** |
| `queue.json:122` | `OPER-SYM` | 对称存储 SpMVTranspose vs SpMV 逐位相同 | **否** |
| `queue.json:147` | `L2-ADOPT` | L2 稀疏接回构建后的全量断言 | **否** |
| `queue.json:361` | `D02-A` | 转置 SpMV 的 Aᵀᵀ≠A 结构性错误修复 | **否** |
| `queue.json:380` | `D02-C` | `XfOrder_Apply` 返回码 + Apply 后残差 | **否** |
| `queue.json:399` | `ND-QUALITY` | ND `nnz(L) ≤ 834` + 4 族指纹逐字相同 | **否** |
| `queue.json:402` | `ND-QUALITY`（notes 散文） | 记录「`asserts=1103 failed=0`」 | **否** |
| `queue.json:476` | `G9-SEAM` | 私有头收敛后 L2 单测仍 1103 断言 0 失败 | **否** |
| `queue.json:500` | `PRECOND-INT` | PRECOND 集成后 L2 全量断言 | **否** |
| `queue.json:522` | `OPER-HANDLE-IMPL` | 句柄级入口落地后 L2 全量断言 | **否** |
| `queue.json:542` | `ORDER-EXTDEG` | 外部度长度校验后 L2 全量断言 | **否** |
| `queue.json:1429` | `DENSE-IMPL-BLAS` | 稠密 BLAS-1 批次后 L2 全量断言 | **否** |
| `queue.json:1460` | `DENSE-IMPL-FACTOR` | LU / LDLᵀ 批次后 L2 全量断言 | **否** |
| `queue.json:1490` | `DENSE-IMPL-QR` | QR 批次后 L2 全量断言 | **否** |
| `queue.json:1521` | `DENSE-TRANS` | trans 族批次后 L2 全量断言 | **否** |
| `queue.json:1626` | `ILU-NEGPIVOT` | ILU 负主元后 L2 全量断言 | **否** |
| `queue.json:1653` | `DENSE-CASES-WB` | 稠密白盒判据后 L2 全量断言 | **否** |
| `queue.json:1683` | `ILU-SYM-GATE` | ILU 族对称声明后 L2 全量断言 | **否** |
| `queue.json:1712` | `DENSE-ZERO-SEM` | 零维语义后 L2 全量断言 | **否** |
| `queue.json:4619` | `ND-ISOLATED-DEGEN` | 孤立点图修复后 L2 全量断言 | **否** |
| `D-02:193 / :371 / :433` | — | §4.1 排序质量表 · §5.4 代码块 · §6.x「`asserts=1103 failed=0`」复算命令 | **否**（§5.4 块 ND 行**既存**陈旧，§3.3） |
| `nd_isolated_degen.md:258 / :325` | — | §6.2 完整输出块 · §6.4 命令表「`asserts=1103 failed=0` · `=== exit=0 ===`」 | **否** |
| `ilu_sym_gate_proposal.md:459` | — | Z-8「ctest 全绿」时顺带跑它 | **否** |

⇒ **可执行形式 27 处：改指后读数【无一失效】**（读数逐字节不变）。

### 5.3 仅路径/散文引用（23 行）—— 其中 **8 行会因改指而内容陈旧**

| 文件:行 | 一句上下文（转引） | 改指后的影响 |
|---|---|---|
| `gate_tool_path_dependency.md:470-477` | 「F1 完整相对路径」清单，逐条登记 `run_l2.sh` 的路径依赖（4 条 `build/wip-linalg/*.cpp`） | ★ **会陈旧**（登记的是旧编译行） |
| `D-10-dense-rulings.md:2693 / :5346 / :5349` | 关联章节表「旗串范本」· 裁定 ④「仍指已不存在路径」· 裁定 ⑦「**未动** · 仍指 `build/wip-linalg/`」 | ★ **会陈旧 / 须更新** |
| `queue.json:479 / :7101 / :7117 / :7118` | `G9-SEAM` notes「编的是旧副本」· `CLEANUP-DEAD-VERIFY-SCRIPTS` 标题与判据 ③ 与 notes 裁定 252 | **须更新**（★`queue.json:7101` 的「已不存在」表述**今日已不准确**，见 §5.5） |
| `queue.json:4215 / :4564` | readScope：「只读 · 编译/链接行范本」/「只读 · 旗串范本」 | 引用有效；**范本内容**会陈旧 |
| `l2_directsolve_spec.md:367 / :425` | 「它编的是 `build/wip-linalg/` 的工作副本 ⇒ 现状已滞后」/ 引用清单 | **须更新** / 引用有效 |
| `order_scale_grid.md:17` | 旗串说明称「同 `tools/verify/run_l2.sh` 严格集」 | **须核对**（该文旗串集含更多项） |
| `BACKLOG/README.md:188` | 收工清单：「`ctest` + `run_l2.sh` + 全量门禁」 | 引用有效（命令不变） |
| `tools/verify/demo/README.md:6` | 「`tools/verify/` 是仓内既有的验证工具区（`run_l2.sh` / …）」 | 引用有效 |
| `queue.json:125` | `OPER-SYM` notes：「run_l2.sh 无回退（1103 断言 0 失败）」 | 引用有效（读数不变） |

### 5.4 ★ 脚本自身的 3 处恒绿/假绿机制（本轮实测，**与改指无关但直接影响「改指后仍绿」的证据力**）

| # | 机制 | 触发条件 | 实测证据 |
|---|---|---|---|
| F1 | 第 11 行守卫只查**文件存在**（`[ ! -x /tmp/l2run ]`），**不查本次编译是否成功** | `/tmp/l2run` 存在 + 编译失败 ⇒ 复用陈旧二进制；`/tmp/l2run` 不存在 ⇒ 报「编译失败」 | PROBE D：编译 4 条 fatal error，却**照样打印旧读数并 `exit=0`**（SCRIPT_RC=0）；PROBE E：删掉 `/tmp/l2run` 后同副本 ⇒ 打印「编译失败」+ `SCRIPT_RC=1` |
| F2 | 第 13 行 `\| head -26` ⇒ 第 14 行 `$?` 是 **`head` 的状态**，不是测试二进制的状态 | 恒成立 | PROBE E：管道形态实测打印 `=== exit=0 ===`（即便前一条命令 `false`）⇒ **「`=== exit=0 ===`」是常量，不是测量值** |
| F3 | 脚本末行是 `echo` ⇒ **脚本自身退出码恒为 0**（无 `set -e`、无 `pipefail`） | 恒成立 | PROBE E：末行 `echo` 形态，脚本 rc=0（即便前一条命令 `false`）⇒ **断言红也不会让 acceptance 命令失败** |

★ **推论（数据层面）**：若只做「纯路径替换」而**不**补 `-Isrc/Linalg` 与 `Field.cpp`，在**已有 `/tmp/l2run`** 的机器上 ⇒ 脚本**编译失败但仍打印基线读数并 rc=0** ⇒ **「改指后仍全绿」不能证明改指成功**；在**干净机**上 ⇒ rc=1 报「编译失败」。
★ 另：脚本第 10 行的 `| head -6` 只留 6 行编译诊断 ⇒ PROBE A 的 3 条 fatal error（12 行）会被截断。

### 5.5 ★ 前提校正：`build/wip-linalg/` **今日仍存在**于工作区

- **存在**（5 个文件，含 `D-01-defect.md`）—— 本轮实测 `ls -la build/wip-linalg/`
- **不受版本管理**（`.gitignore:4` 有 `build/`）—— 本轮实测 `git check-ignore -v build/wip-linalg/Csr.cpp`
- **今日跑原脚本成功**（`asserts=1103 failed=0`），**非「已失效」** —— 本轮实测（原脚本原样跑，RC=0）

⇒ 「该目录已不存在」只在**受版本管理的视角**成立（干净 clone 上不存在 ⇒ 脚本 `exit 1` 报「编译失败」，PROBE D/E 佐证）；**在当前工作区它仍存在 ⇒ 脚本仍能跑通**。
★ 文件 mtime（实测）：`Csr.cpp` 2026-10-19 21:20 · `Oper.cpp` 2026-10-19 22:26 · `Ordering.cpp` 2026-10-19 22:58 · `TestSparse.cpp` 2026-10-19 22:17 ⇒ **旧副本是 10-19 的快照，晚于 ND 修复 ⇒ 故它给出的读数已是修后值（758/95/`0xc83c…`）**。

## 6. 数字三件套（来源 / 范围口径 / 复算命令）
| 数字 | 来源 | 范围口径 | 复算命令 |
|---|---|---|---|
| 脚本 14 行 · 外部命令 1 条（`g++`） | 本轮逐行读 `tools/verify/run_l2.sh` | 该文件全量 | `sed -n '1,14p' tools/verify/run_l2.sh` |
| 指向旧副本 2 行（7、8）· 4 个 `.cpp` | 同上 | 含 `build/wip-linalg/` 字样的行 | `git grep -n -e build/wip-linalg -- tools/verify/run_l2.sh` |
| 分叉 +16/−2 · +376/−75 · +455/−79 · 0/0 | 本轮 `git diff --no-index --numstat` | 旧副本 vs HEAD 对应文件（逐条命令见 §1 表） | `git diff --no-index --numstat build/wip-linalg/Oper.cpp src/Linalg/Oper/Oper.cpp` |
| 引用 61 行 / 74 次 / 29 次可执行 | 本轮 `git grep` | 全部受版本管理文件 | `git grep -n -e run_l2 -- . \| wc -l` 等 |
| 断言数 **1103** · 失败 **0** | 本轮实测（PROBE C）＋转引 `nd_isolated_degen.md:277` | 10×10 网格 n=100 的 L2 稀疏单测 | 重跑 PROBE C；或 `git grep -n asserts=1103 -- docs/DEFECTS` |
| 5 族指纹 / nnz(L) / 带宽 | 本轮实测（PROBE C）＋转引 `nd_isolated_degen.md:267-271` | 同上 | 同上 |
| 三方 MD5 `bb203066c62f9f6a72db9c15100fe692` | 本轮实测 | A/B/C 各 18 行读数块 | 见 §8 |

## 7. 未能实测 / 如实登记的限制

1. **未测逐条断言明细**：该二进制只输出汇总 `asserts=N failed=M`，**无逐条导出** ⇒ 「17 项读数不变」**不能**推出「1103 条断言逐条未变」（`failed=0` 与断言总数同时不变是强旁证）。
2. **未测 Windows 侧编译**：全部在 WSL `g++` 下实测；原脚本本身也写死 `/mnt/e/MiniMax/XF` ⇒ 与原脚本口径一致，但「Windows 夜间档」未覆盖。
3. **未测「扩大覆盖面」的改指**：未评估把 `src/Linalg/` 其余 `.cpp`（`Dense/` `Iter/` `Solve/` `Eigen/` `Precond/` `Backend/Stub.cpp`）纳入编译的效果与冲突。
4. **未跑 `ctest`**（`build/dev` 为共享目录，本任务只测不改 ⇒ 未构建、未跑全量门禁）；**未测「改指后能否删掉 `build/wip-linalg/`」**（未删除任何东西（禁删）；PROBE D/E 用「指向不存在路径的副本」间接取到失效形态）。
5. **未裁定**：D-02 §5.4 的 ND 行既存陈旧（§3.3）、§5.3 的陈旧表述、F1–F3 三处假绿机制 ⇒ **是否修、何时修、怎么修**均留给负责人；本文件只给数据。
6. **队列/台账零改动**：`docs/BACKLOG/queue.json` 与 `docs/DEFECTS/**` 本轮**未改**（除本文件）。

## 8. 复算命令汇总（本轮全部落盘于临时区，仓外）

```bash
mkdir -p /tmp/xf_rl2 && cd /mnt/e/MiniMax/XF && bash tools/verify/run_l2.sh   # ① 原脚本现状
sed -n '261,278p' docs/DEFECTS/evidence/nd_isolated_degen.md > /tmp/xf_rl2/A.txt
sed -n '2,19p' /tmp/xf_rl2/orig.out > /tmp/xf_rl2/B.txt
{ cat /tmp/xf_rl2/probe_c_run.log; echo "=== exit=0 ==="; } > /tmp/xf_rl2/C.txt
diff /tmp/xf_rl2/A.txt /tmp/xf_rl2/C.txt && md5sum /tmp/xf_rl2/{A,B,C}.txt   # ② 三方对账
# ③ 改指三档：A 只换 4 个 .cpp 路径 ⇒ 编译败（LinalgInternal.h）；B = A + -Isrc/Linalg
#    ⇒ 链接败（XfField_View/ViewMut）；C = B + 链接行补 src/Core/Service/Field.cpp ⇒ 成
git grep -n -e run_l2 -- . | wc -l; git grep -o -e run_l2 -- . | wc -l        # ④ 引用点复算
git grep -o -e "bash tools/verify/run_l2.sh" -- . | wc -l
```

## 9. 收工自证（仓内零残留）

- **本轮唯一写面**：`docs/DEFECTS/evidence/run_l2_repoint_probe.md`（本文件，新建）
- **临时产物位置**：WSL `/tmp/xf_rl2/`（`probe_a/b/c/d/e.sh` `compare.sh` `count_and_checks.sh` `queue_map2.py` · 日志 · 二进制）· Windows `%TEMP%\xf_rl2\`
- **git 写操作**：**零**（未执行 `add` / `commit` / `restore` / `checkout` / `stash` / `clean` / `reset`）；**被改动的产品文件**：**零**（`tools/verify/run_l2.sh` 未动 · `src/**` `include/**` `tests/**` `txt/XF/**` `docs/ABI/**` `docs/BACKLOG/queue.json` · `docs/DEFECTS/**` 其余文件 未动）
- **复算自证**（收工实测 `git -c core.quotePath=false status --porcelain`）：新增项 = **本文件** + 3 个**他人/负责人原有**的未跟踪文件（`docs/BENCH/flops-model.txt` · `docs/DEFECTS/evidence/cov_anchor_remap.md` · `docs/DEFECTS/evidence/flops_model_note.md`）⇒ **无本任务的临时产物**。
  ⚠ 开工时状态里还有第 4 个未跟踪文件 `docs/DEFECTS/evidence/elem_family_param_prep.md`，收工时已不在状态中 ⇒ **该变动来自其它写入方（本轮未触碰该文件）**。

> **本文件是证据快照，不是裁定。** 「改不改 / 怎么改」由负责人裁定。

---

## 10. 2026-10-24 修正批的实测记录（裁定 255 ④ 落地后）

> **性质**：**修正后**的实测取数。§1–§9 是**修复前**的原脚本快照，**原样保留**（不改写历史读数）。
> **执行报告**：`docs/DEFECTS/evidence/run_l2_fix_report.md`（本节只给读数与判定）。

### 10.1 修正后的脚本形态（`tools/verify/run_l2.sh` · 46 行）

| 项 | 修正前（HEAD · 14 行） | 修正后（2026-10-24 · 46 行） |
|---|---|---|
| 编译行源文件 | `build/wip-linalg/{Csr,Oper,Ordering,TestSparse}.cpp`（**未跟踪残留**） | `src/Linalg/Sparse/Csr.cpp` · `src/Linalg/Oper/Oper.cpp` · `src/Linalg/Ordering/Ordering.cpp` + `tests/Unit/Linalg/TestSparse.cpp`（**受管**） |
| 旗串 | `-std=c++20 -Iinclude -Isrc -Itests/Framework -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion` | 同左 **+ `-Isrc/Linalg`**（其余逐字不动） |
| 链接行 | `src/Core/Service/{Mem,Status,Diag,Handle}.cpp` | 同左 **+ `src/Core/Service/Field.cpp`** |
| 守卫 | `[ ! -x /tmp/l2run ]`（**只查文件可执行** ⇒ 陈旧二进制冒充） | 编译前 `rm -f` 目标 ⇒ 编译输出落 `/tmp/l2run_build.log` ⇒ **判 `g++` 的 rc** ⇒ 失败即 `exit`（非 0）且**完整打印诊断** |
| exit 语义 | `/tmp/l2run 2>&1 \| head -26` ⇒ `$?` 是 **`head` 的**（恒 0） | `"$BIN" > "$RUN_LOG" 2>&1` ⇒ `run_rc=$?` ⇒ `=== exit=$run_rc ===` ⇒ **脚本自身 rc = 被测程序 rc** |

### 10.2 四档判别力实测（同一台机器 · WSL Ubuntu-26.04 · g++ 15.2.0）

| 档 | 场景 | 脚本 rc | 输出要点 |
|---|---|---|---|
| **A**（正确态） | 修正后脚本原样跑 | **0** | 输出 **1338 字节** · md5 = **`1155c1e67b721a7f9c3375b0d6689b6f`**（= 裁定 255 ③ 的黄金串）· `asserts=1103 failed=0` |
| **B**（假绿已修） | 临时副本的旗串插入 `--no-such-option` | **1**（≠ 0） | 输出**无任何读数**（`asserts=` / `指纹` / `nnz` 命中 **0 行**）· 诊断完整：`g++: error: unrecognized command-line option '--no-such-option'` |
| **C**（不复用陈旧） | **先跑 A**（`/tmp/l2run` 存在）**再跑 B** | **1**（≠ 0） | B 跑完后 `/tmp/l2run` **已被删除**（`ls` ⇒ `No such file or directory`）⇒ 上一次的二进制**没有**冒充本次结果 |
| **D**（失败码透传） | 临时副本的被测程序 `return 42;` | **42**（= 被测程序 rc，非 0 非 1） | 末行 `=== exit=42 ===` ⇒ `=== exit=$rc ===` **是被测程序**的 rc，不是常量 |

**确定性**：A 档连跑两次 ⇒ 输出 md5 同为 `1155c1e67b721a7f9c3375b0d6689b6f` · `diff` 无差异。

### 10.3 与本文件旧结论的关系

| 旧结论（§3 / §4） | 修正后是否仍成立 |
|---|---|
| 改指后复算口径**逐字节不变**（md5 `1155c1e67b721a7f9c3375b0d6689b6f`） | **成立**（A 档实测复现同一 md5） |
| 改指需补 `-Isrc/Linalg` + `src/Core/Service/Field.cpp` | **成立**（本次按此实施即编过） |
| §5.4 的 F1–F3 三处恒绿/假绿机制 | **已修复**（B / C / D 三档实测为证）⇒ 三条**历史记录原样保留**，不得再被当作现状 |
| §5.5「`build/wip-linalg/` 今日仍在工作区」 | **仍是事实**（本批**未删**该目录；它只是**不再被脚本引用**） |
| §3.3 D-02 §5.4 的 ND 行陈旧 | **仍是事实** ⇒ 已按裁定 255 ⑤ 在 D-02 §5.4 **加一行指向**，**历史数字一字未改** |
