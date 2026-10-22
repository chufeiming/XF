# G15 PM001 台账（16 条：散文承诺了、失败矩阵未列）

> **本文件是 G15 门禁（`tools/prose_matrix_check.py`）首跑 16 条 PM001 的落档台账**（裁定 162⑥，`D-10-dense-rulings.md:1150-1152`）。
> 逐条给「入口 · 文件:行 · 散文承诺码 · 矩阵行现列码 · 判定 · 理由 · 波及面」。
> **本项只出台账，不改任何公共头**（`include/` / `src/` / `tests/` / `tools/` / `docs/BACKLOG/` / `docs/DEFECTS/D-10-*.md` 零改动）。

---

## 0. 快照、复现与口径提示

| 项 | 值 |
|---|---|
| 快照时间 | **2026-10-20 11:25 (+08:00)**（末次 `date` 实测 `Tue Oct 20 11:25:09 CST 2026`；成稿过程 11:17–11:25） |
| 仓库 | `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；HEAD = **`f71f358`**（成稿期间负责人追加了 **裁定 164**，D-10 增至 1247 行）⇒ ⚠ **本表引用的 D-10 锚点已逐条复验仍指原内容**：`:896`=裁定 156⑤ · `:1067`=裁定 160⑥ · `:1118`=裁定 162（G15）· `:1150`=裁定 162⑥ · `:1163`=裁定 163 |
| 复现命令 | `wsl -d Ubuntu-26.04 -- sh -c "cd /mnt/e/MiniMax/XF && python3 tools/prose_matrix_check.py --root ."`（WSL 是唯一可用工具链；Windows 侧 `python3` 不可用） |
| 门禁实况 | 汇总行原文（**提交版**工具 `11e3403`）：`扫描 61 个公共头（40 个含失败矩阵块 / 21 个无块）/ 对账 275 个入口 / 状态码登记表 60 码`；`发现 345 处差异（PM001 16、PM002 328、PM003 1）`<br>⚠ 成稿期间负责人**在改门禁工具**（`tools/prose_matrix_check.py` +179/−8，新增 **PM004**「矩阵前瞻性列码·散文未提」＝裁定 162⑤ 的口径化）⇒ 改后汇总为 `发现 345 处差异（PM001 16、PM002 14、PM003 1、PM004 314）` ⇒ **两版 PM001 均为 16，逐条与本表 16 条一一对应、顺序一致** |
| **本台账条数** | **16 条** ⇒ 与门禁实况 **PM001 = 16 一致**（逐条顺序按门禁输出排，便于逐条对回） |
| ⚠ 并行写者 | 成稿期间工作区**确有并行写者**：负责人提交了 `f71f358`（裁定 164 + `solver_fault_outlet.md`），且一度出现 `MM docs/BACKLOG/queue.json` / `MM docs/DEFECTS/D-10-dense-rulings.md`；成稿末段 `tools/prose_matrix_check.py` 亦在被改（见上「门禁实况」行）⇒ **本表行号以成稿时刻为准**，他人改稿后会漂移（§5-S1 已按裁定 164 更新） |
| ⚠ 裁定编号撞号 | `D-10-dense-rulings.md` 内**「裁定 162」「裁定 163」各出现两次**（`:165`/`:193` 是 Dense.h 批；`:1118`/`:1163` 是 G15 批）⇒ 本台账一律**带行号引用**（如「裁定 163（`:1163`）」） |
| ⚠ readScope 偏差 | 为落实「依据实现」的要求，另**只读**了：`src/{Comp/Registry,Field/Boundary,Form/Assembly,Form/Constraint,Form/Contact,IO/ModelIO,Runtime/Domain,Runtime/Session,Solver/Analysis,Solver/Explicit,Solver/Spectral}/Stub.cpp`（11 个桩文件，仅取本台账 15 个入口的 `return` 行）、`tools/failmatrix.py:92-94`/`:756-760`（W003 跳过桩的判据）、`docs/DEFECTS/evidence/{g14_warning_ledger,math_noconverge_scope,solver_fault_outlet}.md`（既有台账，只读引用）。**未改一字**。先例：`math_noconverge_scope.md:11` 同体例 |

---

## 1. 判定口径（本台账的证据基线）

| # | 口径 | 出处 |
|---|---|---|
| **K1** | **承诺源 = `@return` + `@retval`**；`@note` / `@warning` 不算承诺 | 裁定 162③（`:1134-1136`）、裁定 155⑨ |
| **K2** | **矩阵行的码列口径 = 各入口 `@return` 明文承诺的失败码 ∪ `XF_NOT_IMPLEMENTED`**（桩期「列进去是面向未来的正确写法，桩换成真实实现后契约依然成立」） | 8 个公共头明写：`Field/DofReorder.h:440-442`、`Elem/Eval.h:400-403`、`Elem/ElemKernel.h:384-387`、`Solver/Fatigue.h:228-231`、`Mesh/Sew.h:299-303`、`Mesh/Topology.h:308-311`、`Linalg/Sparse.h:481-484`；裁定 156⑥（`:901-904`） |
| **K3** | **散文承诺了而矩阵未列 ⇒「矩阵照散文列」**（保守自洽），**不擅自改散文**（改散文 = 改契约 = 须先裁定） | 裁定 160⑥（`:1067-1074`）；裁定 163③（`:1178-1179`） |
| **K4** | **散文超前于实现 ≠ 散文失真**：桩期散文是**契约**，矩阵落后于散文；「失真」专指**实现已落地**却与散文相反（那种改散文） | 裁定 153①（`:706-712`，Sparse.h 散文按实现事实订正，因其实现是**真的**）；G14 台账 §2.2 / S-2（`g14_warning_ledger.md:51-61`、`:300`） |
| **K5** | **状态码只表达「内核没能把活干完」**（参数非法 / 内存不足 / 数据损坏）；**求解不收敛不是状态码**（走 `XfStepOutcome` + `XfConvergeFault`） | `Core/Status.h:24-30`；裁定 163①乙（`:1169-1171`） |
| **K6** | 改既有公共头 **须先落裁定**（公共头改动属负责人裁定） | 裁定 162⑥（`:1152`） |
| **K7** | **L8 收敛故障的承载形态已裁定**（ctx 级 fault 通道 + **强制 verdict 出参**，公共面新增走**新头**如 `Solver/Fault.h`；冻结结构体 `XfConvergeFault` / `XfSolverOpts` 一律不改）；**落地顺序（硬约束）**：核事实 → 裁定承载形态（已完成）→ **承载实现落地（桩真实化）** → 撤承诺 ⇒ **撤承诺严禁早于承载落地**；禁伪成功硬判据 =「不收敛 ⇒ 返 `XF_OK` **且** verdict 非空」 | 裁定 164（`:1198-1247`，2026-10-20 11:25 新落） |

---

## 2. 逐条台账（16 条）

**PM-01 · `XfReg_LoadPlugin`** — 散文 `Comp/Registry.h:143` → 矩阵行 `Comp/Registry.h:204`
- 散文承诺（`:142-144`）：`XF_IO_OPEN_FAILED` / `XF_INVALID_DATA` / `XF_NOT_IMPLEMENTED`；矩阵行现列（`:204`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` / `XF_IO_OPEN_FAILED` ⇒ **缺 `XF_INVALID_DATA`**
- 实现：`src/Comp/Registry/Stub.cpp:58-62`，`return XF_NOT_IMPLEMENTED`（`:61`）⇒ 该码**当前不可达**（桩期进度事实，非失真）
- **判定：契约应补** — 理由：`XF_INVALID_DATA` = 「数据不变量被破坏（内部一致性检查失败）」（`Core/Status.h:109`），插件 ABI 错配正属此类（`Comp/Registry.h:15-17`「结构体布局错配的后果是静默读到错位的字段」）；同头矩阵行 `:204` **已按散文**列了 `XF_IO_OPEN_FAILED` ⇒ 本行只差散文同款承诺的另一码 ⇒ 按 K2/K3 **补列即让矩阵追平散文，不新增承诺**
- 波及面：**纯注释**（矩阵行码列 +1）⇒ ABI 中性；不动散文 / 实现 / 测试断言。该行已 4 码 ⇒ 须**折成续行**（`tools/lint.py:183` L003 120 列限；体例 `g14_warning_ledger.md:183`）

**PM-02 · `XfBoundary_Create`** — 散文 `Field/Boundary.h:98` → 矩阵行 `Field/Boundary.h:164`
- 散文承诺（`:98`）：`XF_BAD_PARAM` / `XF_OOM`；矩阵行现列（`:164`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_OOM`**
- 实现：`src/Field/Boundary/Stub.cpp:39-43`，`return XF_NOT_IMPLEMENTED`（`:42`）⇒ 当前不可达
- **判定：契约应补** — 理由：`XF_OOM` = 「内存不足或超出 Arena 配额」（`Core/Status.h:104`），本入口正是 arena 上分配 ⇒ 语义成立；**同款先例**：`Field/DofReorder.h:432`/`:435` 的 arena 类入口矩阵行**已列 `XF_OOM`**（散文 `:273`/`:293`/`:332`/`:354`/`:380` 同款措辞）⇒ 按 K2 **补列**；按 K4 不动散文
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-03 · `XfAssembly_Apply`** — 散文 `Form/Assembly.h:155` → 矩阵行 `Form/Assembly.h:194`
- 散文承诺（`:155`）：`XF_BAD_PARAM` / `XF_INVALID_DATA`；矩阵行现列（`:194`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_INVALID_DATA`**
- 实现：`src/Form/Assembly/Stub.cpp:76-80`，`return XF_NOT_IMPLEMENTED`（`:79`）⇒ 当前不可达
- **判定：契约应补** — 理由：`XF_INVALID_DATA` = 「数据不变量被破坏（内部一致性检查失败）」（`Core/Status.h:109`）；「域尚未 Begin」是**状态机不变量被破坏**，正落此语义（散文 `:155`）⇒ 语义成立；按 K2/K3 **补列**（矩阵落后于散文，非失真）
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-04 · `XfAssembly_Create`** — 散文 `Form/Assembly.h:74` → 矩阵行 `Form/Assembly.h:188`
- 散文承诺（`:74`）：`XF_BAD_PARAM` / `XF_OOM`；矩阵行现列（`:188`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_OOM`**
- 实现：`src/Form/Assembly/Stub.cpp:40-44`，`return XF_NOT_IMPLEMENTED`（`:43`）⇒ 当前不可达
- **判定：契约应补** — 理由：同 PM-02（arena 配额不足 ⇒ `XF_OOM`，`Core/Status.h:104`；先例 `Field/DofReorder.h:428-435`）
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-05 · `XfConstraint_Create`** — 散文 `Form/Constraint.h:93` → 矩阵行 `Form/Constraint.h:227`
- 散文承诺（`:93`）：`XF_BAD_PARAM` / `XF_OOM`；矩阵行现列（`:227`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_OOM`**
- 实现：`src/Form/Constraint/Stub.cpp:40-44`，`return XF_NOT_IMPLEMENTED`（`:43`）⇒ 当前不可达
- **判定：契约应补** — 理由：同 PM-02（`XF_OOM` = arena 配额不足，`Core/Status.h:104`；先例 `Field/DofReorder.h:428`）
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-06 · `XfContact_Assemble`** — 散文 `Form/Contact.h:174` → 矩阵行 `Form/Contact.h:242`
- 散文承诺（`:174-175`）：`XF_BAD_PARAM` / `XF_INVALID_DATA`；矩阵行现列（`:242`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_INVALID_DATA`**
- 实现：`src/Form/Contact/Stub.cpp:58-62`，`return XF_NOT_IMPLEMENTED`（`:61`）⇒ 当前不可达
- **判定：契约应补** — 理由：「状态转移非法」= 状态机不变量被破坏 ⇒ `XF_INVALID_DATA`（`Core/Status.h:109`）语义成立；按 K2/K3 **补列**
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-07 · `XfContact_Create`** — 散文 `Form/Contact.h:216` → 矩阵行 `Form/Contact.h:238`
- 散文承诺（`:216`）：`XF_BAD_PARAM` / `XF_OOM`；矩阵行现列（`:238`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_OOM`**
- 实现：`src/Form/Contact/Stub.cpp:77-81`，`return XF_NOT_IMPLEMENTED`（`:80`）⇒ 当前不可达
- **判定：契约应补** — 理由：同 PM-02（`XF_OOM` = arena 配额不足，`Core/Status.h:104`）
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-08 · `XfModelIO_Read`** — 散文 `IO/ModelIO.h:115` → 矩阵行 `IO/ModelIO.h:142-144`
- 散文承诺（`:114-117`）：`XF_IO_NO_STREAM` / `XF_IO_MALFORMED` / `XF_INVALID_DATA`（×2：ABI 不符、网格指纹不符）/ `XF_NOT_IMPLEMENTED` / `XF_IO_BOMB`；矩阵行现列（`:142-144`，**三行折行**）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` / `XF_IO_BOMB` / `XF_IO_MALFORMED` / `XF_IO_NO_STREAM` ⇒ **缺 `XF_INVALID_DATA`**
- 实现：`src/IO/ModelIO/Stub.cpp:51-56`，`return XF_NOT_IMPLEMENTED`（`:55`）⇒ 当前不可达
- **判定：契约应补** — 理由：ABI 不符 / 网格指纹不符 = 「数据损坏」类（`Core/Status.h:24-30` 的三类之一）⇒ `XF_INVALID_DATA`（`:109`）语义成立；**矩阵行已列散文同款的 3 个 IO 码** ⇒ 只差通用码，按 K2/K3 补列
- 波及面：纯注释（矩阵行**续行** +1 码）；不动散文 / 实现 / 测试断言。该行已折行 ⇒ 续行长度仍须 ≤ 120 列

**PM-09 · `XfDomain_Exchange`** — 散文 `Runtime/Domain.h:156` → 矩阵行 `Runtime/Domain.h:196`
- 散文承诺（`:156-157`）：`XF_BAD_PARAM` / `XF_INVALID_DATA`；矩阵行现列（`:196`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_INVALID_DATA`**
- 实现：`src/Runtime/Domain/Stub.cpp:50-55`，`return XF_NOT_IMPLEMENTED`（`:54`）⇒ 当前不可达
- **判定：契约应补** — 理由：「通信未完成」= 内部一致性失败（`Core/Status.h:109`）⇒ 语义成立；按 K2/K3 补列
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-10 · `XfSession_Create`** — 散文 `Runtime/Session.h:89` → 矩阵行 `Runtime/Session.h:189`
- 散文承诺（`:89`）：`XF_BAD_PARAM` / `XF_OOM`；矩阵行现列（`:189`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_OOM`**
- 实现：`src/Runtime/Session/Stub.cpp:39-43`，`return XF_NOT_IMPLEMENTED`（`:42`）⇒ 当前不可达
- **判定：契约应补** — 理由：同 PM-02（`XF_OOM` = 内存不足，`Core/Status.h:104`）
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-11 · `XfSession_Restart`** — 散文 `Runtime/Session.h:160` → 矩阵行 `Runtime/Session.h:195`
- 散文承诺（`:159-161`）：`XF_BAD_PARAM` / `XF_INVALID_DATA` / `XF_IO_MALFORMED`；矩阵行现列（`:195`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` / `XF_IO_MALFORMED` ⇒ **缺 `XF_INVALID_DATA`**
- 实现：`src/Runtime/Session/Stub.cpp:69-73`，`return XF_NOT_IMPLEMENTED`（`:72`）⇒ 当前不可达
- **判定：契约应补** — 理由：「ABI 或输入指纹不匹配」= 数据损坏 ⇒ `XF_INVALID_DATA`（`:109`）语义成立；矩阵行**已按散文**列了 `XF_IO_MALFORMED` ⇒ 只差通用码，按 K2/K3 补列
- 波及面：纯注释（矩阵行 +1，该行已 4 码 ⇒ **须折行**）；不动散文 / 实现 / 测试断言

**PM-12 · `XfSession_SaveCheckpoint`** — 散文 `Runtime/Session.h:130` → 矩阵行 `Runtime/Session.h:192` ⚠ **本条不是「矩阵漏列」**
- 散文承诺（`:129-130`）：`XF_BAD_PARAM` / `XF_IO_WRITE_FAILED`（路径不可写）/ **`XF_OOM`（磁盘满）**；矩阵行现列（`:192`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` / `XF_IO_WRITE_FAILED` ⇒ **缺 `XF_OOM`**
- 实现：`src/Runtime/Session/Stub.cpp:57-61`，`return XF_NOT_IMPLEMENTED`（`:60`）⇒ 当前不可达
- **判定：契约应撤** — 理由（**散文本身承诺了错误的码**）：`Core/Status.h:239` 明写 `XF_IO_WRITE_FAILED` = 「写出或刷盘失败：**磁盘满**/短写（落盘产物不可信）」⇒ **磁盘满已有专属码**，且 `Status.h:232` 正是以「磁盘满 / 目录不可写」为理由把 IO 段独立出来；而 `XF_OOM` = 「内存不足或超出 Arena 配额」（`Status.h:104`）且严重级 **FATAL**（「内核状态不可信：须丢弃该 Analysis 重建」，`Status.h:67`）⇒ 把「磁盘满」报成 `XF_OOM` 会让调用方**丢弃 Analysis**，而正确反应是**腾磁盘**。矩阵行 `:192` **已列 `XF_IO_WRITE_FAILED`** ⇒ 正确处置是**撤散文的 `XF_OOM` 承诺**（磁盘满归 `XF_IO_WRITE_FAILED`），不是给矩阵补 `XF_OOM`
- 波及面：**改散文 = 改契约**（`Runtime/Session.h:130` 一行）⇒ **须先落裁定**；矩阵行**不动**；不动实现（桩）/ 不动既有测试断言

**PM-13 · `XfAnalysis_Create`** — 散文 `Solver/Analysis.h:125` → 矩阵行 `Solver/Analysis.h:225`
- 散文承诺（`:125`）：`XF_BAD_PARAM` / `XF_OOM`；矩阵行现列（`:225`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_OOM`**
- 实现：`src/Solver/Analysis/Analysis.cpp:662`（`XfAnalysis_Create`；⚠ **原生成桩 `src/Solver/Analysis/Stub.cpp` 已删除、rev3 起为真实现** ⇒ 本条「桩 / 当前不可达」的结论**已过期**，见 `DOC-LINE-REF-STALE`）
- **判定：契约应补** — 理由：同 PM-02（`XF_OOM` = 内存不足，`Core/Status.h:104`）
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-14 · `XfExplicit_CriticalDt`** — 散文 `Solver/Explicit.h:116` → 矩阵行 `Solver/Explicit.h:173`
- 散文承诺（`:115-116`）：`XF_BAD_PARAM` / **`XF_LINALG_SINGULAR`**（质量矩阵缺秩）；矩阵行现列（`:173`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_LINALG_SINGULAR`**
- 实现：`src/Solver/Explicit/Stub.cpp:45-49`，`return XF_NOT_IMPLEMENTED`（`:48`）⇒ 当前不可达
- **判定：契约应补** — 理由：「质量矩阵缺秩」= **算不动**类（模型非法：约束不足）⇒ 按 `Core/Status.h:24-30` 属「内核没把活干完」，**可作状态码**（与 PM-15 判「不收敛」相反）；该码在项目内**已被承认为正当状态码**：`Core/Status.h:126` 登记、`Linalg/Sparse.h:366` 散文承诺并已入矩阵、裁定 160②（`:1040-1054`）采纳 `XfPrecond_Apply` 行；同款条件在 `Solver/Spectral.h:123` 用同一码 ⇒ 按 K2/K3 补列
- 波及面：纯注释（矩阵行 +1）；不动散文 / 实现 / 测试断言

**PM-15 · `XfSpectral_Solve`（`XF_LINALG_NO_CONVERGE`）** — 散文 `Solver/Spectral.h:124` → 矩阵行 `Solver/Spectral.h:178` ⚠ **受裁定 163（`:1163`）管辖 · 承载形态已由裁定 164（`:1198`）落定**
- 散文承诺（`:123-124`）：`XF_BAD_PARAM` / `XF_LINALG_SINGULAR` / **`XF_LINALG_NO_CONVERGE`**（迭代未达容差）；矩阵行现列（`:178`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_LINALG_NO_CONVERGE`**（与 `XF_LINALG_SINGULAR` 同入口、两种判 ⇒ 须**分开判**）
- 实现：`src/Solver/Spectral/Spectral.cpp:275`（`XfSpectral_Solve`；⚠ **原生成桩 `src/Solver/Spectral/Stub.cpp` 已删除、rev3 起为真实现**；`return XF_NOT_IMPLEMENTED` 在 `:290` ⇒ 本条「桩 / 当前不可达」的结论**已过期**，见 `DOC-LINE-REF-STALE`）
- **判定：契约应撤（归甲）** — 理由：`XfSpectral_Solve` 是 **L8 求解步**（`Solver/Spectral.h`，`XF_SEG_SOLVER` = L8，`Core/Status.h:84`）；按 K5 与裁定 163①乙（`:1169-1171`）「**L8 求解步的不收敛 = outcome + fault，不入状态码**」+ `Core/Status.h:215-216`（`XF_SOLVER_NO_CONVERGE` 注释明写「细节走 `XfConvergeFault`，**不入状态码**」）⇒ **L8 求解步的不收敛不该以状态码承诺** ⇒ 该散文承诺应撤到 fault 通道（同层正面先例：`Solver/Transient.h:117-118`「数值失败不走状态码」、`Solver/Nonlinear.h:172` 指向 `XfConvergeFaultCode`）
- 波及面：**改散文 = 改契约** ⇒ **须先落裁定**；**本批不动、矩阵不补**（裁定 163③「撤承诺时矩阵与散文同批改」⇒ 先补会造成「矩阵领先散文」）⇒ **本条 PM001 保持红**；⚠ **前置状态（已更新）**：裁定 163② 的承载形态**已由裁定 164 落定**（ctx 级 fault 通道 + 强制 verdict 出参，公共面新增走新头，K7）⇒ **剩余前置 = 承载实现落地（桩真实化）**；按裁定 164⑥「撤承诺**严禁早于承载落地**」⇒ 本条**现在仍不可执行**。且 `XfSpectral_Solve` 当前签名（`Solver/Spectral.h:131-132`）**只有 `XfStatus` + `XfSpectralReport`，无 outcome / fault 出口** ⇒ 承载落地须为它新配 ctx 级 fault 查询 + verdict 出参（裁定 164②/④）⇒ 撤承诺后不收敛走「`XF_OK` + verdict 非空」（裁定 164⑤ 禁伪成功硬判据）⇒ **不是伪成功**

**PM-16 · `XfSpectral_Solve`（`XF_LINALG_SINGULAR`）** — 散文 `Solver/Spectral.h:124` → 矩阵行 `Solver/Spectral.h:178` ⚠ **同入口、与 PM-15 分开判**
- 散文承诺（`:123-124`）：`XF_BAD_PARAM` / **`XF_LINALG_SINGULAR`**（质量矩阵缺秩，约束不足）；矩阵行现列（`:178`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` ⇒ **缺 `XF_LINALG_SINGULAR`**
- 实现：`src/Solver/Spectral/Spectral.cpp:275`（`XfSpectral_Solve`；⚠ **原生成桩 `src/Solver/Spectral/Stub.cpp` 已删除、rev3 起为真实现**；`return XF_NOT_IMPLEMENTED` 在 `:290` ⇒ 本条「桩 / 当前不可达」的结论**已过期**，见 `DOC-LINE-REF-STALE`）
- **判定：契约应补（归乙 · 分层限定后保留）** — 理由：「质量矩阵缺秩（约束不足）」= **算不动 / 模型非法**类，不是「不收敛」⇒ 按 `Core/Status.h:24-30`（状态码只表达「内核没把活干完」）与裁定 163①乙（`:1169-1171`）的「算不动类数值失败**可作状态码**」分层口径，**该码应保留在状态码里**；该码在项目内已被承认为正当状态码（`Core/Status.h:126`、`Linalg/Sparse.h:366`、裁定 160② 采纳 `XfPrecond_Apply` 行）⇒ 与 PM-15 同一入口但**不同类、相反判**
- 波及面：纯注释（矩阵行 +1）⇒ ABI 中性；不动散文 / 实现 / 测试断言。⚠ 执行顺序：PM-15 的承载落地**不影响**本条；但同属 Spectral 行的两次编辑须**同批同文件**、不与他人并行改同一头

---

## 3. 判定分布

| 判定 | 条数 | 分布 |
|---|---|---|
| **契约应补**（矩阵漏列 ⇒ 补进矩阵行） | **14** | PM-01 · 02 · 03 · 04 · 05 · 06 · 07 · 08 · 09 · 10 · 11 · 13 · 14 · 16 |
| **契约应撤**（散文承诺了应撤的码） | **2** | PM-12（`XF_OOM` 用于「磁盘满」· 码选错）· PM-15（`XF_LINALG_NO_CONVERGE` · L8 求解步不收敛不入状态码） |
| **实现应改** | **0** | 15 个入口的实现全是桩（恒返 `XF_NOT_IMPLEMENTED`）⇒ 无「实现与散文都错」的形态；**待裁后落地期再判** |
| **有意保留** | **0** | （PM-15 现状保留待裁，但**保留的是待裁状态**，不是「有理由不补」的承诺 ⇒ 不计入本类） |

**逐条形态**：**14 条 = 散文已承诺 + 桩未落地 ⇒ 矩阵落后于散文**（K2 码列口径 + K3 矩阵照散文列 + K4 桩期散文是契约）；**2 条 = 散文承诺的码本身该撤**（码选错 / 越层）。

---

## 4. 处置顺序（可执行）

### 批 1 —— 可立即做（14 条 · 纯注释 · 不改散文/实现/测试）
- **内容**：PM-01/02/03/04/05/06/07/08/09/10/11/13/14/16 ⇒ 在 11 个头的 14 个矩阵行**补列散文已承诺的码**（`XF_INVALID_DATA` ×5、`XF_OOM` ×5、`XF_LINALG_SINGULAR` ×2、`XF_LINALG_NO_CONVERGE` ×0）。
- **互斥与并行**：跨 **11 个文件**、**14 个行**；同文件的行互不相邻（`Form/Assembly.h:188/194` · `Form/Contact.h:238/242` · `Runtime/Session.h:189/195`）⇒ **按文件派互斥路权即可并行**；同文件多处须**一次改稿**。
- **前置**：⚠ **须先落一条「改既有头」的裁定**（K6 / 裁定 162⑥）——**本台账不代落**。
- **门禁影响（据判据推演，未做 A/B 实测：不得改头故无法复跑）**：G15 **PM001 16 → 2**；**PM002 不增**（补的全是散文已承诺的码 ⇒ 非「矩阵有·散文无」）；G14 **W003 不增**（`tools/failmatrix.py:756-760` 对带 `XF_STUB_GENERATED` 哨兵的桩整段跳过 ⇒ 列与不列都不触发）；**W001/W002 不增**（三码均已在 `Core/Status.h:104/109/126` 登记且已被他行引用）；**ABI 逐字不变**（纯注释，`tools/abi.py` 只取签名与枚举）。
- **版式**：4 行须折成续行（`tools/lint.py:183` L003 120 列限）⇒ 体例 `g14_warning_ledger.md:183`、`Runtime/Session.h:193-194`；码名用**全名**（裁定 156①）。

### 批 2 —— 须先落裁定（2 条 · 改散文 = 改契约）
- **PM-12**（`Runtime/Session.h:130`）：**无其它前置** ⇒ 裁定「磁盘满归 `XF_IO_WRITE_FAILED`（`Core/Status.h:239`）而非 `XF_OOM`（`:104`）」后**即可同批做**（撤散文那一行的 `XF_OOM`；矩阵行不动）⇒ 做完 PM001 再 −1。
- **PM-15**（`Solver/Spectral.h:124`）：**须先扩充裁定 163①甲 的站点清单（见 §5-S1）**，且按裁定 164⑥ **须等承载实现落地**（承载形态已由裁定 164 落定，K7）⇒ **本条不进批 1、不进批 2**；执行时**矩阵与散文同批改**（裁定 163③）⇒ 在此之前 **PM001 保持红**。

### 批 3 —— 可延后
- 本 16 条**无剩余项**（已全部落在批 1 / 批 2 / 待裁）。附带：G15 的 **328 条 PM002** 属系统性差异（裁定 162⑤：矩阵前瞻性列 `NOT_IMPLEMENTED`/`OVERFLOW` 而散文普遍不提）⇒ 另立 `G15-PM002-CLASS` 项口径化，**不在本台账范围**。

---

## 5. 存疑 / 反向风险 / 未能确定

- **S1（须先落裁定 · 最重要）** — **裁定 163①甲 的站点清单未含本处**：裁定 163（`:1163`）甲的 6 处全是 `XF_MATH_NO_CONVERGE`（`Fatigue.h:165` · `Fluid.h:187` · `Coupled.h:124/168/198/213`）；**PM-15 承诺的是 `XF_LINALG_NO_CONVERGE`（L2 段）**，不在该专查（`XF_MATH_NO_CONVERGE`）射程内 ⇒ **是同一现象（求解步不收敛）、不同码名的第 7 处，清单遗漏**。⚠ **裁定 164（`:1198`）已于 11:25 落定，其落地顺序⑥ 仍写「撤 6 处承诺」⇒ 清单仍未纳入本处** ⇒ **须把落地顺序扩充为 7 处**（含 `Solver/Spectral.h:124`）并为它定承载方式（ctx 级 fault 通道 + 强制 verdict 出参，裁定 164②/④）⇒ 承载实现落地后方可撤承诺（裁定 164⑥）。
- **S2（可推翻本台账对 PM-15 的判定）** — **L2 层的正面先例**：`Linalg/Iter.h:29-30`（「迭代未达容差是**可诊断的数值结果**（`XF_LINALG_NO_CONVERGE`，SERIOUS），不是崩溃」）、`Linalg/Eigen.h:290-291`（同款承诺）、`Linalg/Sparse.h:364-365`（同款承诺且已入矩阵）⇒ 若负责人裁定「L2 数值诊断经 L8 入口透传」算**同段合法**（与 PM-14/16 的 `XF_LINALG_SINGULAR` 同款透传），**PM-15 应改判为「契约应补」**。本台账采**归甲**（L8 求解步不收敛不入状态码，`Core/Status.h:24-30`/裁定 163①乙），但**登记为可推翻的待裁点**。
- **S3（口径反向）** — G14 台账 S-2 记有一条相反方向的登记：「FAILMATRIX-01A 的验收标准已把『矩阵列了码但实现从不返』列为**须清**的同类项」（`g14_warning_ledger.md:300`）⇒ 批 1 的 14 条「契约应补」若被推翻，替代口径是「**桩期不补，入口落地时随实现同批补**」。⚠ `FAILMATRIX-01A` 原文（`docs/BACKLOG/queue.json`）**本台账未读** ⇒ 该存疑点**未能确定**；本台账的正面依据是 K2 的 8 头明文码列口径 + 4 个同类先例（`Linalg/Eigen.h:332` · `Linalg/Oper.h:379` · `Linalg/Backend.h:365`，见 `g14_warning_ledger.md:53-56`）。
- **S4（PM-12 的裁定点）** — 「磁盘满」是否另有专属码需求：`Core/Status.h:238-242` 的 IO 段 5 码中**无「磁盘满」专码**，`XF_IO_WRITE_FAILED` 是**兼含**磁盘满/短写 ⇒ 本台账的建议（撤 `XF_OOM`、归 `XF_IO_WRITE_FAILED`）依据是 `Status.h:232` + `:239`；若负责人认为「磁盘满」需单列 ⇒ 属 `Core/Status.h` **追加新码**（IO 段序号 6）⇒ 另一条路径。
- **未能确定（实现侧）** — 16 条的「实现当前返什么」**全部已确定**（15 个入口均为桩，恒返 `XF_NOT_IMPLEMENTED`，逐条文件:行见上）⇒ **无「未能确定」项**。⚠ 但**「入口落地后实际返什么」未能确定**：这些入口的判据条目尚未立项（无判据 ⇒ 无从判断落地后的真实码集）⇒ 批 1 补列的码是**散文口径**下的未来契约，实现落地时须**按实现事实回写**（先例：裁定 153① 的 Sparse.h 散文订正）。

---

## 6. 边界声明

- 本台账**只出台账**：未改 `include/` / `src/` / `tests/` / `tools/` / `docs/BACKLOG/` / `docs/DEFECTS/D-10-*.md` 任一文件；**未 `git add` / commit / push**（集成由负责人做）。
- 全部**判定**均给出 `文件:行` 依据（实现侧证据 = 11 个 `Stub.cpp` 的 `return` 行；散文侧 = 各头 `@return` 行；矩阵侧 = 各头矩阵块行；口径侧 = `Core/Status.h` / `D-10-dense-rulings.md` / 既有 G14 台账）。
- ⚠ **不得以「让门禁安静」为理由**：本台账的 14 条「契约应补」依据是 **K2 码列口径（8 个公共头明文）** 与 **K3 矩阵照散文列（裁定 160⑥）**，不是「门禁别再报」；PM-15 / PM-12 两条**明知门禁会继续红**（PM-15 保持红）仍判「应撤」⇒ 门禁只是口径落地后的校验手段（裁定 163⑥）。
