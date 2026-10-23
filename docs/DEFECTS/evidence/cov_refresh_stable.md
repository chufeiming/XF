# COV-REFRESH-STABLE —— F0 / F6 / F9 / F11 四族的符号刷新证据

> **本文件只出证据，不改正本。** `txt/XF/18_功能覆盖矩阵.md` 由负责人统一落。
> 范围：**仅** F0（§15）/ F6（§7）/ F9（§10）/ F11（§12）四张表 B，共 **52 行**。
> F1 / F2 / F3 / F4 / F5 / F7 / F8 / F10 / F12 / F13 的行**未评估**（底层实现正在并行变动，留给 `COV-REFRESH-S2`）。

---

## 0. 必读声明（先读这一节）

### 0.1 「上次 ctest 通过」≠「现在通过」

**本文件的所有"通过"结论，基于两次既有 ctest 记录的读数，本次判定未重新执行任何测试：**

| 读点 | 文件 | 时间戳（实测 `LastWriteTime`） | 规模 | 状态 |
|---|---|---|---|---|
| **R1（主，可复算）** | `build/release/Testing/Temporary/LastTest.log` | **2026-10-22 09:34:48** | 全量 | **0 失败**（`Failed\.` 0 命中） |
| **R2（次，已被覆盖）** | `build/dev/Testing/Temporary/LastTest.log` | **2026-10-23 10:21:14**（读时 266,663 B） | 全量 79 用例 | **0 失败**（`Failed\.` 0 命中） |
| R3（增量） | `build/dev/Testing/Temporary/LastTest.log` | **2026-10-23 11:01:14**（读时 2,545 B） | **残缺**（仅到 64/79） | `gate_abi` 等 3 项通过 |

> ⚠ **R2 的盘上证据已被并发任务覆盖。** `build/dev` 是**共享**构建目录；2026-10-23 11:01:14 有另一任务在 `build/dev` 跑 ctest，把 266,663 B 的全量日志覆盖成 2,545 B 的**残段**（文件首行 `Start testing: Oct 23 11:01 CST`，内容止于 `64/79 gate_abi_ptr_selftest`）。
> ⇒ **本文件引用 R2 的数值以本文件的抄录为准**（逐条抄录在 §3–§6 表中）；**负责人复算请走 R1 或独占目录**，不要依赖 `build/dev` 的当前内容。

### 0.2 本次**未**执行的动作（遵守派工禁令）

- ❌ 未编译、未运行任何测试、未跑 `ctest`、未跑任何门禁脚本（`lint.py` / `depscan.py` / `abi.py` / `plancheck.py` / `unimplscan.py` 等一律未运行）。
- ❌ 未修改 `src/**`、`include/**`、`tests/**`、`tools/**`、`build/**`、`txt/XF/**`。
- ❌ 未 `git add` / `git commit` / `git push`。
- ✅ 唯一的写操作：新建本文件。

### 0.3 符号与证据的绑定规则（本文件自定，供负责人复核）

| 证据强度 | 判据 |
|---|---|
| **实测** | 该行**判定标准的主干**有可定位的断言挂靠（`Case*` 函数 + `file:line`），且**所属套件在 R1/R2 中 `failed=0`** |
| **推断** | 公共头**契约已冻结**（`include/XF/**` 有声明，可给 `file:line`），但判定标准**主干无断言** |
| **未实测** | 契约与断言**均无证据** ⇒ **无法判定**，符号不动 |

**建议符号的升级档位：**

- `▲` = 主干有断言且通过，但**存在明确未断言的子项**（逐项列出）。
- `◐` = 契约已冻结 / 实现骨架已落地，但判定标准主干**无断言** ⇒ **不可用于生产**。
- `●` = §1.3 三条硬标准**同时**满足。**本轮 52 行一律不给 `●`**，理由见 §2 硬发现 H-A。

---

## 1. `18 篇 §1.4` 基线快照的实测读数（建议值）

> 全部数字为**本次实测**（读数时点见 §0.1），**不是**引用 `18 篇` 或其它文档的旧数字。
> 复算命令见 §7。

| `18 篇 §1.4` 现记 | 建议改为 | 实测依据 |
|---|---|---|
| 公共头 **9** 个已冻结 | **69** 个 | `include/XF/**` 下 `*.h` 计数 = **69** |
| `src/` **尚未建立** | **78** 个 `.cpp`（**37** 个 `Stub.cpp` + **41** 个真实实现文件，共 **25,261** 行） | `src/**` 递归计数 |
| —（新增） | **245** 条**非桩**实现入口 | 41 个非 `Stub.cpp` 文件内 `^XfStatus\s+Xf…(` 计数之和 = **245**（派工 brief 给的「217~253 条非桩实现」区间**被本次实测命中**） |
| 已实现能力 **0** | 见 §2 H-A：**断言锚列全表失效**，故"能力数"无法直接由本表推出；可核的替代读数：**52 行中 8 行有实测断言、34 行契约已冻结、9 行无任何证据** | §3–§6 |
| `ctest` **5/5** 全绿 | **79** 个注册用例；上次全量运行 **79 个、0 失败** | `build/dev/tests/CTestTestfile.cmake` 的 `add_test` 计数 = **79**；R1/R2 日志 `Failed\.` = **0 命中** |
| 契约冻结进行中 **13** 项 | 由 **22 篇 §3.2** 判定（**本文件未自验**，属越界） | — |

### 1.1 `18 篇 §16.1` 总量统计的投影（本轮只动 4 族 52 行，其余 141 行符号不动）

| 功能族 | 能力项数 | ● | ▲ | ◐ | ◻ | ✖ |
|---|---|---|---|---|---|---|
| F0 底座 | 10 | 0 | **3** | **7** | 0 | 0 |
| F6 求解类型 | 18 | 0 | 0 | **11** | **7** | 0 |
| F9 场与后处理 | 14 | 0 | 0 | **11** | **2** | 1 |
| F11 疲劳 | 10 | 0 | **5** | **5** | 0 | 0 |
| **本轮 4 族小计** | **52** | **0** | **8** | **34** | **9** | **1** |
| **全表投影（193 项）** | **193** | **0** | **8** | **40** | **136** | **9** |

> 投影算式：`◐` = 34 + 其余族原有 `◐` 6；`◻` = 9 + 其余族原有 `◻` 127；`▲` = 8 + 其余族 0；`✖` 9 不变（F9-12 早已是 `✖`）。
> ⚠ **`●` 仍为 0**，且**本轮不得因刷新而变成 0→>0**：52 行**无一**同时满足 §1.3 三条（见 H-A）。

---

## 2. 硬发现（负责人落正本前必读）

### H-A ★ `断言锚` 列**全表失效** ⇒ 本轮不给任何 `●`

- `18 篇` 表 B 的「断言锚」列写的是 `TestL0_Status_Segments` / `TestL8_Static_Cantilever` / `TestL11_SN_Cantilever` 这类标识符。
- **全仓检索：这些标识符在 `tests/**` 内 0 命中，在全仓仅出现在 `18 篇` 自身**（`grep -rE 'Test(L0|L2|L3|L4|L5|L8|L9|L11|T2|T4|G8|ABI)_[A-Za-z0-9_]*'` ⇒ 只有 `txt/XF/18_功能覆盖矩阵.md` 命中）。
- XF 的**真实**测试约定是 **`<文件>.cpp` + `Case<能力>()` 函数**（`tests/Framework/Assert.h` 的 `XF_ASSERT_*` 宏，套件末尾 `XfTest::Report("<套件名>")` 打印 `[套件] asserts=N failed=N`）。
- ⇒ **`18 篇 §1.3` 判据①「有断言挂靠的测试」若以「断言锚」列为准，则 52 行全部不成立** ⇒ **任何行都不得给 `●`**。
- ⇒ 两条可选出路（**由负责人裁定，本文件不选**）：
  1. **重指锚**：把表 B 的「断言锚」列改写成真实的 `Case*` 函数名（须同时补 `file:line`）——本文件 §3–§6 的「实际挂靠」列已给出候选；
  2. **立册**：建一份**断言锚登记表**（锚 ID → `file:line` → 所属套件），表 B 只引锚 ID，并让 `tools/xref_anchor.py` 校验 —— 这样「锚」才可被门禁机械校验。

### H-B ★ NV 台账**两套编号**并存 ⇒ F6-03 / F6-05 / F6-13 的 `NV-xx` 引用在实现侧对不上号

- `16 篇 §4` 的 NV 台账：NV-01 悬臂梁(Tipper) · **NV-02 起重机梁屈曲(Oppelt)** · NV-03 充气梁屈曲(Selberg) · **NV-04 厚壁圆筒(Lamé)** · NV-05 充气薄壁球 · **NV-06 层流 Nusselt** · **NV-07 矩形声腔本征频率** · **NV-08 一维热传导(erf)** · NV-09 空间框架悬臂 · NV-10 热弹性耦合。
- `tests/Numeric/TestNumericAnalytic.cpp` **实现的**编号：NV-01 悬臂梁（**一致**）· **NV-02 闭合圆环拉伸** · **NV-03 厚壁圆筒(Lamé)** · **NV-04 线性热传导半无限体** · **NV-05 层流 Nusselt** · **NV-06 声学箱体本征频率** · **NV-07 膜/板纯弯曲** · **NV-08 构造已知谱**。
- ⇒ **NV-01 之后全部错位**。`18 篇` 的引用跟 `16 篇` 走（这是对的，它是设计资料口径），但**实现侧的 NV-02..NV-08 与之语义不同**。
- ⇒ 后果：**F6-03（Oppelt λ_cr / NV-02）**、**F6-05（箱体频率 / NV-07）**、**F6-13（erf / NV-08）** 三行引用的基准号，在测试代码里**指向的是别的基准**。
- ⇒ 建议：负责人**统一 NV 编号口径**（改测试侧对齐 `16 篇`，或改 `16 篇` 对齐实现侧 —— 二选一，不要两套并存），否则「断言挂靠」永远无法机械核。

### H-C ★ 解析基准验的是**闭式解本身**，不是**求解器结果** ⇒ F6「vs 解析」判据**无一**被实测覆盖

- `tests/Numeric/TestNumericAnalytic.cpp:6` 自述职责：「**逐个验证 NV-01..NV-08 基准的闭式解本身是对的**，并打印基准台账」——即验证**oracle**，不跑 FE 求解器。
- `tests/Unit/Solver/TestAnalysis.cpp:547 CaseRunStepBackendNotWired` ⇒ **分析步的后端未接线**。
- ⇒ F6 的「悬臂梁挠度 vs 解析」「Oppelt λ_cr ≤1%」「箱体频率 ≤0.5%」「erf 二阶」等**全部**属于**求解器结果对照**，当前**没有一条**被断言覆盖 ⇒ 全部只能 `◐` 或 `◻`，**不得 `▲`/`●`**。
- ⇒ `tests/Numeric/TestSolverAgreement.cpp` 是**稀疏族 vs 稠密族直解对账**（`XfMat_Solve` / `XfDense_LdltFactor`），**不是**物理场对照。
- ⇒ `tests/Numeric/TestNumericConvergence.cpp:6` 自述：「验证 Numeric.h 的**收敛阶 / GCI / 守恒 / 逐位** 原语各自成立」——是**量具自检**，不是求解器收敛阶验证。

### H-D ★ 共享 `build/dev` 被并发写 ⇒ 证据源会自我销毁

见 §0.1。**本轮之后，任何依赖 `build/dev/Testing/Temporary/LastTest.log` 的结论都会在并发下失真。** 建议负责人：把「性能基线采集」与「证据采集」分到**不同构型目录**，或统一到独占 worktree。

### H-E ★ F6 / F9 大量行的**公共头契约已冻结但实现是桩**

- `src/**` 中 **37** 个文件是 `Stub.cpp`；`Post/`、`IO/` **全层为桩**（`src/Post/Result/Stub.cpp`、`src/Post/Derived/Stub.cpp`、`src/IO/ResultIO/Stub.cpp` …），`Solver/` 中 `Nonlinear`、`Optimization`、`Explicit` 亦为桩。
- ⇒ F9 任何一行**都到不了 `▲`**（无 Post/IO 层断言）；F6-10 / F6-11 只能 `◐`。
- ⇒ 特别地：`src/Mesh/Data/Stub.cpp:72` 的 `XfElem_AskInfo` 是**桩文件里的真实实现**（该文件自述：「单元族静态描述表是例外，它现在就是真的」），其余入口恒返 `XF_NOT_IMPLEMENTED`。

---

## 3. F0 底座（表 B-0.1，10 行）

> 套件读数（R1 `build/release/.../LastTest.log` / R2 `build/dev/...`）：
> `[Unit/Core] asserts=261 failed=0`（R1:11）· `[[Unit/Core/FieldView]] asserts=13712 failed=0`（R1:27）· `[LinalgSparse] asserts=1103 failed=0`（R1:59）· `[LinalgPrecondAmg] asserts=539 failed=0`（R1:133）· `[Unit/Core/Concurrency] asserts=74 failed=0`（R1:1091）· `[Unit/Core/Arena] asserts=316 failed=0`（R1:1072）

| 编号 | 旧符号 | **建议新符号** | 判据依据（判定标准主干 vs 实际覆盖） | 断言锚是否存在 | 证据出处（file:line） | 证据强度 |
|---|---|---|---|---|---|---|
| F0-01 | ◐ | **▲** | 主干覆盖：段号/严重级/字符串化（`XfStatus_Segment/Number/Severity/Text`）、未知码→`XF_SEV_SERIOUS`（:56）、`XF_OK==0` 且 severity==NONE（:47,51）⇒ 实测。**未断言子项**：「段号唯一」无独立断言（:168 只断言 61 条无缺失） | 名义锚 `TestL0_Status_Segments` **不存在**；实际：`CaseStatus`（`tests/Unit/TestCore.cpp:45`）+ `CaseStatusText`（:165） | `tests/Unit/TestCore.cpp:47-62,168-192`；套件 `[Unit/Core] asserts=261 failed=0` | **实测** |
| F0-02 | ◐ | **◐** | 主干**未覆盖**：判定标准要求「世代失配 → `XF_STALE_HANDLE`」，`CaseHandle` 只测位域解析与 `XF_HANDLE_VALID`，**无世代失配断言** | 名义锚 `TestL0_Handle_Generation` **不存在**；实际：`CaseHandle`（:221）**无** STALE 断言 | `tests/Unit/TestCore.cpp:221-236`；`grep STALE_HANDLE tests/` ⇒ 仅 `:90`（状态码登记表）与 `tests/Unit/Core/TestFieldView.cpp:120`（L0 Field 解绑后，非 Core 句柄世代） | **推断** |
| F0-03 | ◐ | **▲** | 主干覆盖：「`XfMem_ResetPeak` 后峰值重置」**实测**（`XfMem_ResetPeak()` + `XfMem_Stats` 峰值比对）。**未断言子项**：「配额超限 → `XF_OOM`」无任何断言（`XfMem_Quota/XfMem_SetLimit` 全仓 0 命中） | 名义锚 `TestL0_Mem_QuotaAndPeak` **不存在**；实际：`tests/Unit/Linalg/TestPrecondAmg.cpp:867,877-885` | `tests/Unit/Linalg/TestPrecondAmg.cpp:867,877-885`；套件 `[LinalgPrecondAmg] asserts=539 failed=0` | **实测** |
| F0-04 | ◐ | **◐** | 主干**未覆盖**：`XF_CHECK`/`XF_PROPAGATE`/`XF_UNREACHABLE` 宏语义**零断言**；已有断言只覆盖 `XfDiag_FillText`/`XfDiag_Report` | 名义锚 `TestL0_Diag_MacroSemantics` **不存在**；实际：`tests/Unit/TestCore.cpp:281-288`（Diag 文本/上报） | 契约：`include/XF/Core/Diag.h:159,170,192`；`grep -rE 'XF_CHECK\|XF_PROPAGATE\|XF_UNREACHABLE' tests/` ⇒ **0 命中** | **推断** |
| F0-05 | ◐ | **▲** | 主干覆盖：`XfPool_Create`/`XfPool_ForEach` 正负路径（:442-471）+ 归约**逐位**无损（:366 `violations==0`、:373 `reduced==wantTotal`）⇒ 实测。**未断言子项**：「**域数改变**结果 `BITWISE` 相同（G8）」无断言（`ForEach` 只以 1 域调用，2 域只验 `XF_BAD_PARAM`） | 名义锚 `TestG8_Pool_Determinism` **不存在**；实际：`CaseConcurrentViaXfApi`/`CaseConcurrentViaStd`（`tests/Unit/Core/TestConcurrency.cpp:383,390`） | `tests/Unit/Core/TestConcurrency.cpp:346-373,442-471`；套件 `[Unit/Core/Concurrency] asserts=74 failed=0` | **实测** |
| F0-06 | ◐ | **◐** | 主干**未覆盖**：「模式建立后 `Assemble` **不改变 nnz**」无断言。已有：`XfMat_CreatePattern` 负路径（:322-396）、`XfMat_Assemble` 返回 `XF_OK`（:769）；`nnz` 断言全部是**填充估计** `nnzFactorEst`（:692-708），**不是**模式 nnz 前后比对 | 名义锚 `TestL2_Mat_PatternStable` **不存在**；实际：`tests/Unit/Linalg/TestSparse.cpp:322-396,769` | `tests/Unit/Linalg/TestSparse.cpp:322-396,692-708,769`；套件 `[LinalgSparse] asserts=1103 failed=0` | **推断** |
| F0-07 | ◐ | **◐** | 主干**未覆盖**：「halo 交换后重叠区逐位一致、乱序发送结果不变」**零断言**（`tests/` 内 `halo`/`Halo` **0 命中**） | 名义锚 `TestL4_Field_HaloOrdered` **不存在**；**无实际挂靠** | 契约：`include/XF/Field/Field.h:159`（`XfField_HaloExchange`）、:144（重叠区不变量）；`grep -riE 'halo' tests/` ⇒ **0 命中** | **推断** |
| F0-08 | ◐ | **◐** | 主干**未覆盖**：「统计计数与实际数组长度一致」**无任何 Mesh 测试文件**（`tests/**` 内不存在 `TestMesh.cpp` / `tests/Unit/Mesh/`） | 名义锚 `TestL3_Mesh_SoAInvariant` **不存在**；**无实际挂靠** | 契约：`include/XF/Mesh/Mesh.h:41,258`；`glob tests/**` ⇒ 无 Mesh 套件 | **推断** |
| F0-09 | ◐ | **◐** | 主干**部分覆盖、远未达标**：判定标准要求「**23 族**字段自洽」，实际只断言 **2 族**（`XF_ELEM_HEX8` :302、`XF_ELEM_SHELL4` :308）+ 坏枚举（:313）+ 空出参（:314） | 名义锚 `TestL5_ElemInfo_SelfConsistent` **不存在**；实际：`CaseElemInfo`（`tests/Unit/TestCore.cpp:299`） | `tests/Unit/TestCore.cpp:299-314`；实现：`src/Mesh/Data/Stub.cpp:72`（真实实现，所在目录不对应任何头） | **推断** |
| F0-10 | ◐ | **▲** | 主干覆盖：`XF_ABI_VERSION` 与头常量一致（:334）+ `tools/abi.py --check` **零漂移**（`abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）`）⇒ ①② **实测**。**③ 文档节**：本文件**未自验**（`22 篇 §3.2` 属越界）⇒ **不得给 `●`**；负责人核对 `22 篇 §3.2` 后**可直接升 `●`** | 名义锚 `TestABI_Snapshot_Check` **不存在**；实际：`CaseVersionMatchesHeader`（:327）+ ctest `gate_abi` | `tests/Unit/TestCore.cpp:334`；R3 读点 `build/dev/Testing/Temporary/LastTest.log:10`（11:01:14）；`build/dev/tests/CTestTestfile.cmake:107`（`gate_abi` 注册） | **实测** |

---

## 4. F6 求解类型（表 B-6.1，18 行）

> 套件读数（R1）：`[Unit/Solver/Analysis] asserts=315 failed=0`（:1176）· `[Unit/Solver/Transient] asserts=174 failed=0`（:1193）· `[Unit/Solver/Spectral] asserts=177 failed=0`（:1210）· `[Unit/Solver/Heat] asserts=202 failed=0`（:1227）· `[Unit/Solver/Fluid] asserts=249 failed=0`（:1244）· `[Unit/Solver/Coupled] asserts=105 failed=0`（:685）· `[Unit/Solver/CoupledFault] asserts=208 failed=0`（:668）· `[Unit/Solver/Convergence] asserts=369 failed=0`（:1125）· `[Unit/Solver/Fault] asserts=81 failed=0`（:1108）· `[Unit/Solver/FaultText] asserts=49239 failed=0`（:1142）· `[Numeric/Analytic] asserts=173 failed=0`（:1000）· `[Numeric/Convergence] asserts=115 failed=0`（:1021）· `[Numeric/SolverAgreement] asserts=181 failed=0`（:1052）
>
> ⚠ **全部 F6 行的「断言锚」名义锚均不存在**，且按 H-C，**没有一行**满足「求解器结果 vs 解析」的主干 ⇒ 本表**无 `▲`、无 `●`**。

| 编号 | 旧符号 | **建议新符号** | 判据依据 | 断言锚是否存在 | 证据出处（file:line） | 证据强度 |
|---|---|---|---|---|---|---|
| F6-01 | ◻ | **◐** | 契约已冻结（`XF_STEPKIND_STATIC`）；**主干未覆盖**：NV-01 悬臂梁解析基准存在但只验**闭式解本身**；求解步后端**未接线** | 名义锚 `TestL8_Static_Cantilever` **不存在**；实际：`CaseNV01Cantilever`（`tests/Numeric/TestNumericAnalytic.cpp:94`，**仅验基准**） | `include/XF/Solver/Analysis.h`；`tests/Numeric/TestNumericAnalytic.cpp:94,643`；`tests/Unit/Solver/TestAnalysis.cpp:547`（`CaseRunStepBackendNotWired`） | **推断** |
| F6-02 | ◻ | **◐** | 契约已冻结（`Solver/Nonlinear.h` + `Solver/Fault.h` + `Convergence.h:105` 的 `XfStepOutcome`）；**主干半覆盖**：「不收敛走 `XfStepOutcome` + `XfConvergeFault`、**不塞状态码**」**实测**（`RunStep` 返 `XF_OK` + 写非 `CONVERGED` 判定与 fault）；「拉伸-卸载路径**可逆**」**未断言**（`Nonlinear` 族实现是桩） | 名义锚 `TestL8_Nonlinear_NoStatusCode` **不存在**；实际：`tests/Unit/Solver/TestTransient.cpp:273-283`、`tests/Unit/Solver/TestAnalysis.cpp:694-740` | `include/XF/Solver/Convergence.h:105-114`；`tests/Unit/Solver/TestTransient.cpp:283`；`tests/Unit/Solver/TestAnalysis.cpp:694-740`；`src/Solver/Nonlinear/Stub.cpp` | **推断** |
| F6-03 | ◻ | **◻** | **无契约**：全仓无屈曲族公共头（`include/XF` 内 `Buckl` **0 命中**）；**NV-02 编号错位**（H-B） | 名义锚 `TestL8_Buckling_Oppelt` **不存在**；**无实际挂靠** | `grep -riE 'buckl' include/XF` ⇒ **0 命中**；`txt/XF/16_测试与验证方法学.md:194`（NV-02 = Oppelt）vs `tests/Numeric/TestNumericAnalytic.cpp:172-187`（NV-02 = 闭合圆环拉伸） | **未实测** |
| F6-04 | ◻ | **◻** | **无契约**：`include/XF` 内 `ArcLen` **0 命中**；且现有测试**显式断言不用弧长**（`CaseArclenNeverUseArclen`） | 名义锚 `TestL8_ArcLength_ThroughLimitPoint` **不存在**；**无实际挂靠**（`tests/Unit/Solver/TestConvergence.cpp:536` 断言的是**不用**弧长） | `tests/Unit/Solver/TestConvergence.cpp:536`；`grep -riE 'arclen' include/XF` ⇒ **0 命中** | **未实测** |
| F6-05 | ◻ | **◻** | **无模态族公共头**（`Linalg/Eigen.h` 是通用特征值，**不是**模态提取契约）；**NV-07 编号错位**（H-B：测试侧 NV-07 是膜/板纯弯曲，声学箱体是 NV-06） | 名义锚 `TestL8_Mode_RigidBox` **不存在**；**无实际挂靠** | `txt/XF/16_测试与验证方法学.md:199`（NV-07 = 矩形声腔）vs `tests/Numeric/TestNumericAnalytic.cpp:336,348`（NV-06 = 声学箱体） | **未实测** |
| F6-06 | ◻ | **◐** | 契约已冻结且**实现为真**（`src/Solver/Transient/Transient.cpp` 真实实现，7 个入口）；**主干未覆盖**：「无阻尼自由振动的周期误差随 Δt **二阶收敛**」无断言。`Numeric/Convergence` 只验**收敛阶原语本身**（H-C） | 名义锚 `TestL8_Transient_SecondOrder` **不存在**；实际：`tests/Unit/Solver/TestTransient.cpp`（族协议：收敛判定/不收敛故障/跨步不串台/确定性） | `include/XF/Solver/Transient.h`；`src/Solver/Transient/Transient.cpp`；`tests/Numeric/TestNumericConvergence.cpp:6`（自述＝原语自检） | **推断** |
| F6-07 | ◻ | **◐** | 契约已冻结（`Solver/Spectral.h`）且实现为真（5 入口）；**主干未覆盖**：「SDOF 共振峰位置与幅值 vs 解析」无断言（现有断言＝频谱**族协议**） | 名义锚 `TestL8_FreqResponse_SDOF` **不存在**；实际：`tests/Unit/Solver/TestSpectral.cpp`（`CaseVerdictOnConvergence` 等） | `include/XF/Solver/Spectral.h`；`src/Solver/Spectral/Spectral.cpp`；套件 `[Unit/Solver/Spectral] asserts=177 failed=0` | **推断** |
| F6-08 | ◻ | **◐** | 契约已冻结（`Solver/CycleSpectrum.h:73 XF_CYCLE_PSD`）；**主干未覆盖**：「白噪声输入下单自由度响应方差 vs 解析」无断言 | 名义锚 `TestL8_RandomVib_Variance` **不存在**；**无实际挂靠** | `include/XF/Solver/CycleSpectrum.h:73,160-172` | **推断** |
| F6-09 | ◻ | **◐** | 契约已冻结（`CycleSpectrum.h`）；**主干未覆盖**：「标准谱输入下等效静力 vs 谱方法解析」无断言 | 名义锚 `TestL8_ResponseSpectrum_EquivalentStatic` **不存在**；**无实际挂靠** | `include/XF/Solver/CycleSpectrum.h:144-173` | **推断** |
| F6-10 | ◻ | **◐** | 契约已冻结（`Solver/Explicit.h`）；**实现是桩**（`src/Solver/Explicit/Stub.cpp`）⇒ 不可用于生产；「临界时间步由 CFL/波速限制给出、能量漂移 ≤1%」无断言 | 名义锚 `TestL8_Explicit_EnergyDrift` **不存在**；**无实际挂靠** | `include/XF/Solver/Explicit.h`；`src/Solver/Explicit/Stub.cpp` | **推断** |
| F6-11 | ◻ | **◐** | 契约已冻结（`Material/Viscoelastic.h`）；**实现是桩**；「储能/损耗模量主频位置与 Prony 参数一致」无断言（`Prony`/`Viscoelastic` 在 `tests/` **0 命中**） | 名义锚 `TestL8_Viscoelastic_ModalStorage` **不存在**；**无实际挂靠** | `include/XF/Material/Viscoelastic.h`；`src/Material/Viscoelastic/Stub.cpp` | **推断** |
| F6-12 | ◻ | **◐** | 契约已冻结（`Solver/Heat.h`）且实现为真（5 入口）；**主干未覆盖**：「一维平板温度线性分布、末端热流 = 解析」无断言（现有断言＝热族**协议**：收敛判定/故障/跨步隔离/确定性） | 名义锚 `TestT2_HeatSteady_Linear` **不存在**；实际：`tests/Unit/Solver/TestHeat.cpp`（`CaseVerdictOnConvergence` 等） | `include/XF/Solver/Heat.h`；`src/Solver/Heat/Heat.cpp`；套件 `[Unit/Solver/Heat] asserts=202 failed=0` | **推断** |
| F6-13 | ◻ | **◐** | 同 F6-12；且 **NV-08 编号错位**（H-B：测试侧 NV-04 才是半无限体 erf，NV-08 是已知谱） | 名义锚 `TestT2_HeatTransient_erf` **不存在**；实际：`tests/Numeric/TestNumericAnalytic.cpp:253`（NV-04 半无限体，**仅验闭式解**） | `txt/XF/16_测试与验证方法学.md:200` vs `tests/Numeric/TestNumericAnalytic.cpp:252-280` | **推断** |
| F6-14 | ◻ | **◐** | 契约已冻结（`Solver/Coupled.h`）且实现为真；**耦合通道实测**（数值失败翻译、跨步不串台、确定性、跨分析隔离）；**主干未覆盖**：「热场收敛后再算结构、**两步间不迭代**」无直接断言（`grep '不迭代\|两步\|sequential' tests/Unit/Solver/TestCoupled.cpp` ⇒ 0 命中） | 名义锚 `TestL8_SeqCoupling_OnePass` **不存在**；实际：`tests/Unit/Solver/TestCoupled.cpp:192`（`CaseSuccess`）、`tests/Unit/Solver/TestCoupledFault.cpp:366` | `include/XF/Solver/Coupled.h`；`src/Solver/Coupled/Coupled.cpp`；套件 `[Unit/Solver/Coupled] asserts=105 failed=0` | **推断** |
| F6-15 | ◻ | **◻** | **无契约**：无热弹性耦合公共头；`Form/Load.h:180 XfLoad_AddThermal` 是**温升载荷**，非热弹性解算契约 | 名义锚 `TestL8_ThermalDeformation` **不存在**；**无实际挂靠** | `include/XF/Form/Load.h:180` | **未实测** |
| F6-16 | ◻ | **◻** | **无契约**：`include/XF` 内 `Prestress` **0 命中** | 名义锚 `TestL8_PrestressedMode` **不存在**；**无实际挂靠** | `grep -riE 'prestress' include/XF` ⇒ **0 命中** | **未实测** |
| F6-17 | ◻ | **◻** | **无契约**：无瞬态-静态混合公共头 | 名义锚 `TestL8_MixedTransientStatic` **不存在**；**无实际挂靠** | `include/XF/Solver/` 下无对应头（枚举清单见 §8 命令 8） | **未实测** |
| F6-18 | ◻ | **◻** | **无契约**：`include/XF` 内 `PostBuckl` **0 命中** | 名义锚 `TestL8_PostBuckling_Path` **不存在**；**无实际挂靠** | `grep -riE 'postbuckl' include/XF` ⇒ **0 命中** | **未实测** |

---

## 5. F9 场与后处理（表 B-9.1，14 行）

> 套件读数（R1）：`[[Unit/Core/FieldView]] asserts=13712 failed=0`（:27）· `[Unit/Post/ResultModel] asserts=71 failed=0`（:702）
> ⚠ **`Post/` 与 `IO/` 全层为桩**（H-E）⇒ **F9 无一行能到 `▲`**；且 `tests/` 内 `Export|VTK|EnergyBalance|Mises|Interpolat|ResultDb|XfDerived` **0 命中** ⇒ F9 **无一条**有导出/派生/插值/数据库的断言。

| 编号 | 旧符号 | **建议新符号** | 判据依据 | 断言锚是否存在 | 证据出处（file:line） | 证据强度 |
|---|---|---|---|---|---|---|
| F9-01 | ◐ | **◐** | 契约已冻结（`XF_LOC_NODE/CENT/GP`、`dofNums`、`dofMap`）；**主干未覆盖**：「节点场长度 = `XfDofMap_Count`」「三位置分类语义」无断言（`tests/` 内 `DofMap` **0 命中**；`XfField` 断言只覆盖 **L0** 的 `BindData/View`） | 名义锚 `TestL4_Field_NodeSemantics` **不存在**；实际：`tests/Unit/Core/TestFieldView.cpp:47`（L0 视图契约，非 L4 场语义） | `include/XF/Field/Field.h:81-96`；`grep -rE 'DofMap\|LOC_CENT\|LOC_GP' tests/` ⇒ **0 命中** | **推断** |
| F9-02 | ◐ | **◐** | 契约已冻结（`XF_LOC_GP` + 「不常驻场向量」头注）；**主干未覆盖**：GP 不常驻无断言 | 名义锚 `TestL4_Field_GPNotResident` **不存在**；**无实际挂靠** | `include/XF/Field/Field.h:83`（`XF_LOC_GP` 及其「**不常驻场向量**」注） | **推断** |
| F9-03 | ◻ | **◐** | 契约已冻结（`Post/Derived.h` 的 `XfInterpMode`/`XfAveraging`）；**主干未覆盖**：「积分点场可导出且与单元内插值一致」无断言 | 名义锚 `TestL9_GPField_ConsistentAveraging` **不存在**；**无实际挂靠** | `include/XF/Post/Derived.h:26,95-117` | **推断** |
| F9-04 | ◻ | **◻** | **无契约**：无路径取样公共头（`include/XF` 内无 path-sampling 入口） | 名义锚 `TestL9_Path_Sampling` **不存在**；**无实际挂靠** | `include/XF/Post/Derived.h`（无路径取样入口） | **未实测** |
| F9-05 | ◻ | **◐** | 契约已冻结（`Post/Result.h:152/165/186` 帧序 + `IO/ResultIO.h`）；**主干未覆盖**：「帧序列写出与回读一致」无断言（`IO/` 全层为桩） | 名义锚 `TestL9_Frames_Roundtrip` **不存在**；**无实际挂靠** | `include/XF/Post/Result.h:152-186`；`include/XF/IO/ResultIO.h`；`src/IO/ResultIO/Stub.cpp` | **推断** |
| F9-06 | ◻ | **◐** | 契约已冻结（`Post/Result.h:201 XfResult_EnergyCheck` + `XfEnergyCheck`）；`XfTransient_AskEnergy` 有 **API 级**断言（收敛 OK / 未收敛 `XF_NOT_IMPLEMENTED` / 空 ctx `XF_BAD_PARAM`）；**主干未覆盖**：「内功 = 应变能 + 外功 + 耗散，残差 ≤1e-8 相对」无断言 | 名义锚 `TestL9_EnergyBalance` **不存在**；实际：`tests/Unit/Solver/TestTransient.cpp:444-495,557-560`（**族级**能量，非法则结果库级） | `include/XF/Post/Result.h:201`；`tests/Unit/Solver/TestTransient.cpp:444-495` | **推断** |
| F9-07 | ◻ | **◐** | 契约已冻结（`Form/Contact.h:104 XfContactHistory`）；**主干未覆盖**：「每步最大穿透、激活面积、平均压力可导出」无断言 | 名义锚 `TestL9_ContactDiag_Export` **不存在**；**无实际挂靠** | `include/XF/Form/Contact.h:104-112` | **推断** |
| F9-08 | ◻ | **◐** | 契约已冻结（`Post/Result.h` 的 `XfResult_Create/AddStep/AskStep` ⇒ 按 index 寻址）；**主干未覆盖**：「按帧/按场寻址 O(1)；并发只读」无断言；`src/Post/Result/Stub.cpp` 为桩 | 名义锚 `TestL9_ResultDb_Addressable` **不存在**；实际：`tests/Unit/Post/TestResultModel.cpp:296-391`（验的是 **`XfCycleSpectrum` 结构体布局/容量/枚举纪律**，**不是**结果数据库寻址） | `include/XF/Post/Result.h:152-186`；`tests/Unit/Post/TestResultModel.cpp:296-391`；套件 `[Unit/Post/ResultModel] asserts=71 failed=0` | **推断** |
| F9-09 | ◻ | **◐** | 契约已冻结（`IO/ResultIO.h`）；**主干未覆盖**：「VTK/CSV/JSON 三格式往返一致」无断言（`tests/` 内 `Export|VTK` **0 命中**）；实现为桩 | 名义锚 `TestL9_Export_Roundtrip` **不存在**；**无实际挂靠** | `include/XF/IO/ResultIO.h`；`src/IO/ResultIO/Stub.cpp` | **推断** |
| F9-10 | ◻ | **◐** | 契约已冻结（`Post/Derived.h` 派生量注册/求值 + `Math/Tensor.h:132` Mises `σ_eq`）；**主干未覆盖**：「von Mises、主应力（特征值）、安全系数逐点对照手算」无断言（`Mises` 在 `tests/` **0 命中**） | 名义锚 `TestL9_Derived_Mises` **不存在**；**无实际挂靠** | `include/XF/Post/Derived.h:134,160,173`；`include/XF/Math/Tensor.h:132`；`src/Post/Derived/Stub.cpp` | **推断** |
| F9-11 | ◻ | **◐** | 契约已冻结（`Post/Derived.h` 的 `XfInterpMode`/`XfAveraging`/`XfThicknessDir`）；**主干未覆盖**：「跨单元线性插值与解析线性场一致」无断言 | 名义锚 `TestL9_FieldInterpolate_Linear` **不存在**；**无实际挂靠** | `include/XF/Post/Derived.h:26,95-117` | **推断** |
| F9-12 | ✖ | **✖** | 边界裁定维持（可视化与 Web 查看器属展示层，XF 写标准格式由外部工具消费） | —（裁定行，无锚） | `txt/XF/18_功能覆盖矩阵.md:458`（§17 明确不做清单） | **未实测**（维持裁定） |
| F9-13 | ◻ | **◐** | 契约已冻结（`Solver/Convergence.h` 的规则表与收敛历史）；**主干未覆盖**：「每增量残差/能量/接触状态可导出并可快照」无断言 | 名义锚 `TestT4_ConvergenceHistory` **不存在**；实际：`tests/Unit/Solver/TestConvergence.cpp`（验**规则表**语义，非历史导出） | `include/XF/Solver/Convergence.h`；`tests/Unit/Solver/TestConvergence.cpp:179-787` | **推断** |
| F9-14 | ◻ | **◻** | **无契约**：无自动报告公共头 | 名义锚 `TestL9_Report_Template` **不存在**；**无实际挂靠** | `include/XF/` 全树无报告生成入口 | **未实测** |

---

## 6. F11 疲劳（表 B-11.1，10 行）

> 套件读数：R1 `[Unit/Solver/Fatigue] asserts=**222** failed=0`（`build/release/.../LastTest.log:720`）；**R2 `[Unit/Solver/Fatigue] asserts=**283** failed=0`（10-23 10:21 读数，文件已被覆盖）** ⇒ **疲劳族在两读点之间增长（222 → 283）⇒ 该族处于活跃变动期，符号落正本前应复跑。**
> `[Unit/Solver/FatigueCurve] asserts=78 failed=0`（R1:651）。
> 契约：`include/XF/Solver/Fatigue.h:135-140` 的 `XF_FAT_SN/EPSN/WELD/CRITICAL/CRACK/TMF`；`include/XF/Solver/CycleSpectrum.h:69-74` 的 `XF_CYCLE_*` + `XF_CYCLEM_RAINFLOW`。

| 编号 | 旧符号 | **建议新符号** | 判据依据 | 断言锚是否存在 | 证据出处（file:line） | 证据强度 |
|---|---|---|---|---|---|---|
| F11-01 | ◻ | **▲** | 主干**部分覆盖**：「寿命查表**插值**单调」**实测**（`CaseInterpolation` + `CaseDamageMonotonic`）；**未断言子项**：「悬臂梁疲劳应力幅 vs 解析」无解析对照（无 FE 应力幅来源） | 名义锚 `TestL11_SN_Cantilever` **不存在**；实际：`tests/Unit/Solver/TestFatigue.cpp:176`（`CaseInterpolation`）、`:291`（`CaseDamageMonotonic`） | `tests/Unit/Solver/TestFatigue.cpp:176,291,226`；`include/XF/Solver/Fatigue.h:135` | **实测** |
| F11-02 | ◻ | **◐** | 契约已冻结（`XF_FAT_EPSN`）；**主干未覆盖**：「低周区 Coffin-Manson 外推」**零断言**（`Coffin` 在 `tests/` **0 命中**） | 名义锚 `TestL11_EpsilonN_CoffinManson` **不存在**；**无实际挂靠** | `include/XF/Solver/Fatigue.h:136`；`grep -rE 'Coffin' tests/` ⇒ **0 命中** | **推断** |
| F11-03 | ◻ | **◐** | 契约已冻结（`XF_CYCLEM_RAINFLOW`）；**主干未覆盖**：「给定载荷历程的循环点识别与手算一致」**零断言**（`Rainflow` 在 `tests/` **0 命中**） | 名义锚 `TestL11_Rainflow_Counting` **不存在**；**无实际挂靠** | `include/XF/Solver/CycleSpectrum.h:69-74`；`grep -rE 'Rainflow' tests/` ⇒ **0 命中** | **推断** |
| F11-04 | ◻ | **◐** | 契约已冻结（`XF_FAT_WELD`）；**主干未覆盖**：「SCF 与网格细化无关（外插验证）」**零断言**（`Weld` 在 `tests/` **0 命中**） | 名义锚 `TestL11_Weld_SCFConverged` **不存在**；**无实际挂靠** | `include/XF/Solver/Fatigue.h:137`；`grep -rE 'Weld' tests/` ⇒ **0 命中** | **推断** |
| F11-11 | ◻ | **◐** | 契约已冻结（`XF_FAT_CRACK`，头注「Paris 律；需初始裂纹与几何」）；**主干未覆盖**：「Paris 律 da/dN-N 曲线 vs 积分解析」**零断言**（`Paris` 在 `tests/` **0 命中**） | 名义锚 `TestL11_CrackGrowth_Paris` **不存在**；**无实际挂靠** | `include/XF/Solver/Fatigue.h:139`；`grep -rE 'Paris' tests/` ⇒ **0 命中** | **推断** |
| F11-06 | ◻ | **◐** | 契约已冻结（`XF_FAT_TMF`）；**主干未覆盖**：「同相位/异相位加载寿命比」**零断言**（`TMF` 在 `tests/` **0 命中**） | 名义锚 `TestL11_TMF_PhaseEffect` **不存在**；**无实际挂靠** | `include/XF/Solver/Fatigue.h:140`；`grep -rE 'TMF' tests/` ⇒ **0 命中** | **推断** |
| F11-07 | ◻ | **▲** | 主干**部分覆盖**：「**Miner 累积损伤**」**实测**（闭式反解 + 单调 + 过载）；**未断言子项**：「**应力谱密度（PSD）**的 Miner 累积损伤与解析一致」无 PSD 路径断言 | 名义锚 `TestL11_RandomFatigue_Miner` **不存在**；实际：`tests/Unit/Solver/TestFatigue.cpp:226`（`CaseDamageAndLife`）、`:291`、`:315`；谱路径负例 `:902`（`CaseLifeSpectrumInvalid`） | `tests/Unit/Solver/TestFatigue.cpp:225-330,902`；`include/XF/Solver/Fatigue.h:417`（多载荷谱 Miner）；`include/XF/Solver/CycleSpectrum.h:73` | **实测** |
| F11-08 | ◻ | **▲** | 主干**覆盖**：「损伤 >1 须**报失效**并给剩余寿命估计」有判定/故障/不可算三态断言（`CaseLifeVerdictConverged` / `CaseLifeVerdictNotComputable` / `CaseLifeNotComputable`）；**未断言子项**：「剩余寿命**估计**」的数值口径未单列 | 名义锚 `TestL11_RemainingLife` **不存在**；实际：`tests/Unit/Solver/TestFatigue.cpp:872,1029,1080` | `tests/Unit/Solver/TestFatigue.cpp:872,1029,1080,1163` | **实测** |
| F11-09 | ◻ | **▲** | 主干**强覆盖**：Goodman / Gerber / Soderberg 三档寿命与**独立复算**的期望值逐位对照（相对误差 ≤1e-12），并验「保守性区间 = 三档最小/最大」；**未断言子项**：「两条线**交于** S-N 曲线」的几何性质未直接断言 | 名义锚 `TestL11_MeanStress_Corrections` **不存在**；实际：`tests/Unit/Solver/TestFatigue.cpp:634`（`CaseLifeThreeTiers`）、`:692`（`CaseLifeSelectedCorrection`）、`:728`（`CaseLifePartialStrength`） | `tests/Unit/Solver/TestFatigue.cpp:659,661,666,707,715,744`；`include/XF/Solver/Fatigue.h:162-165,251-255` | **实测** |
| F11-10 | ◻ | **▲** | 主干**覆盖**：临界平面**纯剪切**工况有断言（另有单轴/旋转/退化基/坏路径）；**未断言子项**：判定标准点名的「**Fatemi-Socie** 参数」——**该模型名全仓 0 命中**，头里用的是未具名的临界平面参数 ⇒ **模型口径待核** | 名义锚 `TestL11_CriticalPlane_PureShear` **不存在**；实际：`tests/Unit/Solver/TestFatigue.cpp:367`（`CaseCriticalPlaneShear`） | `tests/Unit/Solver/TestFatigue.cpp:344,367,405,435,460`；`include/XF/Solver/Fatigue.h:138,411`；`grep -riE 'fatemi' .` ⇒ **0 命中** | **实测** |

> **编号笔误沿用 `18 篇:530` 的登记**：F11-05 与 F11-11 同指裂纹扩展，以 **F11-11** 为准，F11-05 号作废（编号只增不减）——本表未新增 F11-05 行，也未复用任何号。

---

## 7. 可复算命令清单（每条结论背后一条命令）

> 全部在 **WSL** 内执行（Windows 侧 `python`/`python3` 是 Microsoft Store 占位程序，不可用）。
> ⚠ **模式一律不加空格**（本仓已实测：带空格的模式会被外层吞掉）；多模式用 `grep -e A -e B`（`|` 会被当管道拆）。
> ⚠ **不要在 `build/dev` 上跑 ctest**（H-D：共享目录已被并发覆盖过一次）。

```bash
# ── 0. 基线计数（对应 §1）────────────────────────────────────────────
cd /mnt/e/MiniMax/XF
find include/XF -name '*.h' | wc -l                                  # ⇒ 69（公共头）
find src -name '*.cpp' | wc -l                                       # ⇒ 78
find src -name 'Stub.cpp' | wc -l                                    # ⇒ 37（桩文件）
find src -name '*.cpp' ! -name 'Stub.cpp' -exec cat {} + | wc -l     # ⇒ 25261（非桩行数）
find src -name '*.cpp' ! -name 'Stub.cpp' -exec grep -hE '^XfStatus[[:space:]]+Xf[A-Za-z0-9_]*\(' {} + | wc -l   # ⇒ 245（非桩实现入口）
grep -c '^add_test(' build/dev/tests/CTestTestfile.cmake               # ⇒ 79（注册用例数）

# ── 1. 断言锚列全表失效（H-A，52 行的共同根因）───────────────────────
grep -rEn 'Test(L0|L2|L3|L4|L5|L8|L9|L11|T2|T4|G8|ABI)_[A-Za-z0-9_]*' . \
  | grep -v 'txt/XF/18_功能覆盖矩阵.md'                                # ⇒ 0 命中
grep -rn 'CaseStatus\|CaseHandle\|CaseMem\|CaseDiag\|CaseElemInfo' tests/Unit/TestCore.cpp
grep -rn 'XfTest::Report(' tests/ | sed -e 's/.*Report("//' -e 's/").*//'   # ⇒ 真实套件名清单

# ── 2. ctest 读数（§0.1；两读点可复算，R1 仍在盘上）──────────────────
ls -l --time-style=full-iso build/release/Testing/Temporary/LastTest.log \
       build/dev/Testing/Temporary/LastTest.log                        # ⇒ 时间戳
grep -n 'asserts=' build/release/Testing/Temporary/LastTest.log       # ⇒ 逐套件 断言数/失败数
grep -c 'Failed\.' build/release/Testing/Temporary/LastTest.log        # ⇒ 0（无失败）
grep -c 'Failed\.' build/dev/Testing/Temporary/LastTest.log            # ⇒ 0（当前残段亦无失败）

# ── 3. F0 逐行证据 ───────────────────────────────────────────────────
grep -n 'XF_ASSERT' tests/Unit/TestCore.cpp                           # ⇒ F0-01..F0-09 的断言行号
grep -rn 'STALE_HANDLE' tests/                                        # ⇒ 仅登记表 + FieldView（非 Core 世代）
grep -rn 'XfMem_ResetPeak\|XfMem_Stats' tests/                        # ⇒ F0-03 峰值重置
grep -rn 'XfPool_Create\|XfPool_ForEach' tests/                        # ⇒ F0-05
grep -rn 'XfMat_CreatePattern\|XfMat_Assemble\|nnz' tests/Unit/Linalg/TestSparse.cpp   # ⇒ F0-06
grep -rniE 'halo' tests/                                              # ⇒ 0 命中（F0-07）
grep -rn 'XfElem_AskInfo' tests/ src/Mesh/Data/Stub.cpp               # ⇒ F0-09（2 族）
grep -rn 'XF_ABI_VERSION' tests/                                      # ⇒ F0-10
grep -n 'abi:' build/dev/Testing/Temporary/LastTest.log                # ⇒ F0-10 零漂移读数

# ── 4. F6 逐行证据 ───────────────────────────────────────────────────
grep -rEn 'Oppelt|ArcLen|Arclen|SDOF|RandomVib|ResponseSpectrum|Prony|Viscoelastic|Prestress|PostBuckl|Buckl' tests/ \
  | grep -v 'TestXrefAnchor.py'                                       # ⇒ 仅 1 处无关命中 ⇒ 这些能力零断言
grep -rniE 'buckl|arclen|prestress|postbuckl' include/XF              # ⇒ 0 命中 ⇒ 无对应公共头
grep -rn 'XfStepOutcome' include/XF/Solver/Convergence.h              # ⇒ F6-02（类型确实存在）
grep -rn 'XfConvergeFault' tests/                                     # ⇒ F6-02 数值失败通道
grep -n 'CaseRunStepBackendNotWired' tests/Unit/Solver/TestAnalysis.cpp # ⇒ F6-01 后端未接线
grep -n '职责' tests/Numeric/TestNumericAnalytic.cpp tests/Numeric/TestNumericConvergence.cpp  # ⇒ H-C
grep -n 'NV-0[1-8]' txt/XF/16_测试与验证方法学.md tests/Numeric/TestNumericAnalytic.cpp    # ⇒ H-B 编号错位

# ── 5. F9 逐行证据 ───────────────────────────────────────────────────
grep -rn 'XfField_\|LOC_CENT\|LOC_GP\|DofMap' tests/                  # ⇒ 仅 L0 BindData/View；无 DofMap/LOC 断言
grep -rn 'Export\|VTK\|EnergyBalance\|Mises\|Interpolat\|ResultDb\|XfDerived' tests/   # ⇒ 0 命中
grep -rn 'XfResult_' include/XF/Post/Result.h                         # ⇒ F9-05/06/08 契约入口
grep -rn 'XfDerived_\|XfInterpMode\|XfAveraging' include/XF/Post/Derived.h  # ⇒ F9-03/10/11 契约
grep -rn 'XfEnergyCheck\|XfEnergyBalance' include/XF tests/           # ⇒ F9-06
grep -n 'XfContactHistory' include/XF/Form/Contact.h                  # ⇒ F9-07

# ── 6. F11 逐行证据 ──────────────────────────────────────────────────
grep -n 'XF_FAT_[A-Z_]*' include/XF/Solver/Fatigue.h                  # ⇒ F11 契约枚举（:135-140）
grep -rEn 'Coffin|Rainflow|Weld|Paris|TMF|Fatemi' tests/              # ⇒ 0 命中 ⇒ 5 行主干未覆盖
grep -n 'CaseLifeThreeTiers\|CaseLifeSelectedCorrection\|CaseCriticalPlaneShear\|CaseDamageAndLife\|CaseLifeVerdict' \
  tests/Unit/Solver/TestFatigue.cpp                                   # ⇒ F11-01/07/08/09/10 的实际挂靠
grep -n 'lifeGoodman\|lifeSoderberg' tests/Unit/Solver/TestFatigue.cpp # ⇒ F11-09 的 1e-12 期望值

# ── 7. 桩覆盖（H-E）──────────────────────────────────────────────────
find src -name 'Stub.cpp' | sed -e 's#^src/##' -e 's#/Stub.cpp##' | sort   # ⇒ 37 个桩族
grep -rn 'XF_NOT_IMPLEMENTED' src/Mesh/Data/Stub.cpp | head -20
```

---

## 8. 未决项 / 风险（交负责人裁定，本文件不越界处理）

| # | 事项 | 性质 | 建议 |
|---|---|---|---|
| R1 | **`18 篇` 断言锚列需整体重指或立册** | **阻塞 `●`** | 由负责人裁定「重指 `Case*`」或「立锚 ID 登记表 + 门禁校验」两方案之一 |
| R2 | **NV 编号两套并存**（H-B） | 口径冲突 | 统一到 `16 篇`（改测试侧）或统一到实现侧，**不得两套并存** |
| R3 | **F6 全族缺「求解器结果 vs 解析」的对照**（H-C） | 能力缺口 | 需先接线分析步后端（`CaseRunStepBackendNotWired`），否则 F6 无法脱离 `◐`/`◻` |
| R4 | **F9 依赖的 `Post/`、`IO/` 全层为桩**（H-E） | 能力缺口 | F9 的 `◐` 只能在 IO/Post 落地后才有资格升 `▲` |
| R5 | **疲劳族在两个读点间增长（222 → 283 断言）** | 读数时效 | 该族活跃变动 ⇒ 落正本前请在**独占目录**复跑确认 |
| R6 | **`build/dev` 被并发覆盖**（H-D） | 流程风险 | 性能基线采集与证据采集分目录，或统一用独占 worktree |
| R7 | **F0-10 的 `●` 差一步** | 低风险 | 仅缺 §1.3③「文档节对应」的自验（`22 篇 §3.2`）⇒ 负责人核对后可由 `▲` 直升 `●` |
| R8 | **F11-10 的模型口径** | 口径待核 | 判定标准写「Fatemi-Socie」，全仓 0 命中 ⇒ 确认头里实现的是哪个临界平面模型 |
| R9 | **越界申请（未执行）** | 待批 | ① 改 `txt/XF/18 篇`（§1.4 / §16.1 / 四张表 B 的符号与锚列）；② 改 `txt/XF/16 篇` 的 NV 台账口径（若裁定 R2 归 `16 篇`）。**本文件一律未动。** |

---

## 9. 交稿自检

- ✅ 未改任何非本文件路径：**本次唯一写入 = `docs/DEFECTS/evidence/cov_refresh_stable.md`**（`git status` 中为未跟踪新增 `??`）。
  ⚠ 工作树中**另有并行任务的改动**（`docs/BACKLOG/queue.json`、`docs/BENCH/*`、`tools/abi.py`、`tools/xref_anchor.py`、`tools/bench/*` 及其它 `docs/DEFECTS/evidence/*` 新文件）——**非本任务产物，本任务未触碰**。
- ✅ 未编译、未跑测试、未跑门禁、未 `git add` / `commit` / `push`。
- ✅ 符号**单向升级**：F0 `◐→▲×3`（其余 `◐→◐`）；F6 `◻→◐×11`（`◻→◻×7`）；F9 `◻→◐×11`、`◐→◐×2`、`✖→✖×1`；F11 `◻→▲×5`、`◻→◐×5`。**无任何降级。**
- ✅ `●` 一律未给（理由：H-A 判据①对 52 行全部不成立）。
- ✅ 每行都给出可复算的 grep 命令（§7）。
- ⚠ `plancheck.py --root .` **未运行**（派工禁令：禁跑门禁脚本）⇒ **本文件的格式未过 plancheck 自检**；本文件是纯 Markdown 证据件、不新增公共头/源文件，故风险极低，但**如实报未实测**。
