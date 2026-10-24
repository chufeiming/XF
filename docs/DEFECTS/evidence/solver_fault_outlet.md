# L8 求解层的收敛故障承载设计（`SOLVER-FAULT-OUTLET`）

> **快照**：2026-10-20 11:17–11:52 (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；HEAD = `11e3403`（2026-10-20 11:16:57 +0800）。
> **⚠ 工作区有并行写者**：成稿时 `git status --porcelain` **无输出**（工作区干净），但仓库为并行开发 ⇒ **本报告行号以成稿时刻为准**，他人改稿后会漂移。
> **复现命令**（WSL，唯一可用工具链；Windows 侧无 `python3`/`rg`）：
> ```bash
> cd /mnt/e/MiniMax/XF
> grep -n "AskFault\|ConvergeFault" include/XF/Solver/{Convergence,Analysis,Fatigue,Fluid,Coupled,Transient,Nonlinear}.h
> grep -rn "XF_MATH_NO_CONVERGE" include/XF/Solver/ | grep -E "Fatigue|Fluid|Coupled"
> grep -n "FL \|FN " docs/ABI/XF_0.1.0-abi.txt | grep -n "AskFault\|actionHint"
> python3 tools/failmatrix.py --root .
> ```
> **⚠ readScope 偏差声明**（均为**只读**，未改一字）：为回答 Q1「实现是桩还是真的」与 Q2「是否触发 ABI 流程」，另读了 4 处超 readScope 的文件 —— `src/Solver/Convergence/Stub.cpp`、`include/XF/Linalg/Sparse.h`（`XfSolverOpts` 定义）、`tools/abi.py`（ABI 门禁判红条件）、`docs/ABI/XF_0.1.0-abi.txt` 与 `docs/BACKLOG/queue.json`（本设计项自身台账条目，`queue.json:2492-2517` 已登记 `owns` = 本文件）。先例：`math_noconverge_scope.md:11` 同体例。

---

## 0. 五问结论（各一句）

1. **现状**：`XfConvergeFault` 是**全字段定长、零分配、只读视图**的冻结结构体（`include/XF/Solver/Convergence.h:125-144`），唯一出口 `XfSolver_AskFault(void* analysis, ...)`（`Convergence.h:157`）**绑死 Analysis 句柄**，且**实现是恒返 `XF_NOT_IMPLEMENTED` 的桩**（⚠ **该桩已删除、rev3（2026-10-20）起换真实现** —— 现 `src/Solver/Convergence/Convergence.cpp:595` ⇒ 本条结论**已过期**，见 `DOC-LINE-REF-STALE`）；`Fatigue`/`Fluid`/`Coupled` 三头的 `ctx` **全是 `void*`**（`Fatigue.h:171`、`Fluid.h:193`、`Coupled.h:219`），**各自是层内上下文**（`Fatigue.h:34`/`Fluid.h:35`/`Coupled.h:37` 均自述 `ctx-confined`）⇒ **拿不到 fault 通道，三头 0 命中 `XfConvergeFault`**。
2. **三方案**：甲（ctx 无关的通用 sink 通道）、乙（L8 各层各配 Analysis 句柄）、丙（**ctx 级 fault 通道 + 强制 verdict 出参**，推荐）；三者**都不需要改**冻结的 `XfConvergeFault` / `XfSolverOpts`，但**都新增公开符号或改签名 ⇒ 都走「提升 minor + `--accept`」的 ABI 流程**（`tools/abi.py:99-114`）。
3. **改冻结结构体 ⇒ 破坏性**：`XfConvergeFault` 的 `structSize` 语义是「== `sizeof`」（`Convergence.h:126`）且调用方**被要求拷走**（`Convergence.h:152`）⇒ 加字段会静默破坏拷贝方；`XfSolverOpts` 由**调用方分配**（`Fluid.h:129`、`Coupled.h:116`、`Transient.h:85`、`Nonlinear.h:104`）且 `structSize` 属 ABI（`include/XF/Linalg/Sparse.h:320`）⇒ 加字段使旧二进制传旧 `structSize` ⇒ `XF_BAD_PARAM` ⇒ **故一律不改；非改不可则新建头**（先例：`docs/DEFECTS/D-10-dense-rulings.md:7` 的 `Dense.h` 纯新增 26 条）。
4. **禁伪成功**：可验证判据 = 「不收敛 ⇒ 返回 `XF_OK` **且** 强制 verdict（`outcome != XF_STEP_CONVERGED` 或 `fault.code != XF_CONV_F_NONE`）**必须**存在」；**无 verdict 通道 ⇒ 返 `XF_BAD_PARAM`，绝不降级成 `XF_OK`**。
5. **落地顺序**：核事实 → **负责人裁定承载形态** → 承载实现落地（桩真实化 + 通道 + verdict 出参）→ **撤 6 处承诺（必须排在承载落地之后）** → 门禁与台账。

---

## 1. 现状取证

### 1.1 `XfConvergeFault` 的形态（`include/XF/Solver/Convergence.h`）

| 事实 | 位置 |
|---|---|
| 结构体定义：首字段 `structSize`（须 == `sizeof(XfConvergeFault)`） | `Convergence.h:125-126` |
| 字段：`code` / `contactMode` / `action` / `stepId` / `incId` / `tryNums` / `iterNums` / `maxIterNums` / `cutbackCount` / `residRatio` / `residTolerance` / `incSize` / `dominantDof[8]` / `dominantDofNums` / `elementMinJac` / `contactPairNums` / `actionHint[]` | `Convergence.h:127-143` |
| 不变量：**全字段定长、不含指针所有权（诊断零分配）** | `Convergence.h:36`（头注）、`:124` |
| 线程：immutable，**故障对象随分析存活**（⇒ 归属分析） | `Convergence.h:37`、`:152` |
| 分类枚举 `XF_CONV_F_*`（15 值）+ `XF_CONV_F_NONE`（语义「无（**调用方不填**）」） | `Convergence.h:70-86`（`:71`） |
| 建议动作枚举 `XF_CONV_ACT`/`XfConvergeAction`（13 值） | `Convergence.h:99-113` ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `11e3403` 为准；成稿时该行号区间指向枚举 `XfConvergeAction` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_ACT_NONE` … `XF_ACT_FIX_MODEL` 共 13 个建议动作），至 HEAD 该区间已落在 include 守卫收尾、宏 `XF_CONV_MAX_DOF` 与枚举 `XfStepOutcome` 开头处，而该枚举仍在文件更靠后处（`typedef enum XfConvergeAction : int {` 起，13 个成员与取值未变）⇒ **本行结论不变（13 值不变），请按符号名 `XfConvergeAction` 核对**。 |

⇒ **该结构体是「内核产出、调用方只读」的**，公共入口里它**只以指针出现**（`Convergence.h:157/171/185`）⇒ 承载设计**无需给它加字段**。

### 1.2 `XfSolver_AskFault` 的绑定与实现

- **声明**：`XfStatus XfSolver_AskFault(void* analysis, const XfConvergeFault** fault);` —— **第一参数就是 Analysis 句柄**（`Convergence.h:157`）；文档：出参**恒非 NULL**（`:149`）、本分析尚未发生不收敛时返 `XF_NOT_IMPLEMENTED`（`:151`）、**视图随分析销毁失效、调用方须拷走**（`:152`）。
- **实现**：⚠ **该桩已删除、rev3（2026-10-20）起三入口均换真实现**（现 `src/Solver/Convergence/Convergence.cpp:595` / `:618` / `:649` ⇒ 本条结论**已过期**，见 `DOC-LINE-REF-STALE`）—— **恒返 `XF_NOT_IMPLEMENTED`、`fault` 出参从不写** ⇒ **fault 通道整条尚未落地**；姊妹入口 `XfSolver_NextAction`（`:618`）、`XfSolver_FaultText`（`:649`，返 0）**同为桩** ⇒ 三个入口都是桩。
- **归属佐证**：公共 `XfStepResult`（`include/XF/Solver/Analysis.h:100-109`）**没有 fault 字段**；`Analysis.h` 只在 `:49` include `Convergence.h` ⇒ **fault 存在 Analysis 内部**（与 `Convergence.h:152` 的「随分析销毁而失效」一致）。⚠ 设计资料伪码 `txt/XF/09_非线性与线性求解设计.md:1291-1294` 写的是 `res->fault` ⇒ **设计资料与公共头有 1 处字段缺口**（见 §5 附注）。
- **既有纪律（正面先例）**：`Analysis.h:150-151`「**数值不收敛不产生错误码**，只体现于 `result.outcome`」；`Solver/Nonlinear.h:139-140` 同句；`Solver/Transient.h:117-118`「返回 `XF_OK` 并在 `stepInfo` 中给出失败计数（**数值失败不走状态码**）」；`Solver/Nonlinear.h:159` `XfNewton_AskReport(void* ctx, ...)` = **「按 ctx 取诊断」的既有同构入口**；`Solver/Transient.h:186-187` `... int32_t* converged` = **「不收敛用 converged 出参」的既有先例**。

### 1.3 L8 三层 `ctx` 的类型与承载力

| 层 | 入口（`ctx` 形态） | 类型 | 线程声明 | 能否承载 fault |
|---|---|---|---|---|
| Fatigue | `XfFatigue_Life(void* ctx, ...)` `:171`；`XfFatigue_CriticalPlane(void* ctx, ...)` `:191` | `void*` | 「疲劳上下文 ctx-confined」`:34` | **不能**（无 fault 引用；三头 0 命中 `XfConvergeFault`） |
| Fluid | `XfFluid_BuildCells(void* ctx, ...)` `:178`；`XfFluid_Solve(void* ctx, ...)` `:193`；`XfFluid_AskResidual(void* ctx, ...)` `:206` | `void*` | 「求解上下文 ctx-confined」`:35` | **不能** |
| Coupled | `XfCoupled_Solve(void* ctx, ...)` `:219`；`XfCoupled_AskBlock(void* ctx, ...)` `:232` | `void*` | 「耦合上下文 ctx-confined」`:37` | **不能** |

⇒ 三层 `ctx` 是**层内上下文**（`void*` 不透明），**与 Analysis 无类型关系**；`Coupled.h:124` 的 `XfBlockSolveFn` 回调的 `ctx` 亦为 `void*`（由 `XfCoupled_Solve` 传入）。
⇒ **甲/丙的前提**：只要 `ctx` 背后是**内核自有上下文对象**，就可在其内部挂 fault 槽（**内核私有**，公共头零破坏）；若 `ctx` 背后其实是 Analysis 本身，则直接挂到 Analysis 上即可。⇒ **该事实 readScope 内无法确定**（见 §6.1）。

### 1.4 ABI 事实（`tools/abi.py`，只读）

- 快照**只取签名 / 枚举 / 字段名，不取注释**（`tools/abi.py:20-22`；正则 `:32-35`）⇒ **改散文（`@return`、矩阵块、头注）不触发 ABI 门禁**；**改签名 / 枚举 / 结构体字段**才触发。
- 判红条件：`--check` 与基线 `docs/ABI/XF_0.2.0-abi.txt`（路径由版本宏推导，`abi.py:91`；版本 `0.2.0` 见 `include/XF/XF.h:39/51/53`）**整文本不等即红**（`abi.py:99-114`），提示「**变更须走「提升 minor + 接口评审」**」（`abi.py:113`）⇒ **追加字段亦红**（`FL` 行新增），不是「只增不红」。
- 现基线已收录 `FN XfStatus XfSolver_AskFault(void* analysis, const XfConvergeFault** fault);`（`docs/ABI/XF_0.2.0-abi.txt:1964`）与 fault 的 `FL` 字段行（`:2052` 起 · `structSize` / `code` / …）⇒ **改 `XfConvergeFault` 字段 = 新增 FL 行 = 漂移 = 破坏性**。

---

## 2. 三个候选方案

> 共同前提：**三者都不新增 `XfConvergeFault` 字段、不改 `XfSolverOpts`** ⇒ 均**不**触发「改冻结结构体」那条破坏性路径；但**都新增公开符号或改签名** ⇒ 均需「提升 minor + `abi.py --accept`」+ 接口评审（性质为**纯新增/签名演进**，先例 `D-10-dense-rulings.md:7`）。

### 甲：ctx 无关的通用故障通道（**fault sink / 接收器**）

- **形态**：**新建头** `include/XF/Solver/FaultChannel.h`，定义 `XfFaultSink`（定长 fault 槽 + 有效标志）与两个入口：生产者 `XfSolver_ReportFault(sink, fault)`、消费者 `XfSolver_AskFaultSink(sink, &fault)`；L8 会不收敛的入口**新增一个必填 `XfFaultSink*` 参数**。
- **波及面**：① 新头（公共面纯新增）；② 会不收敛的入口签名 +1 参数：`Fatigue.h:171`、`Fluid.h:193`、`Coupled.h:219`、以及 `Coupled.h:124` 的回调 typedef（回调也要能上报）；③ **失败矩阵块 + 散文同批改**（`Fatigue.h:222`、`:237-238`；`Fluid.h:218`、`:226-227`；`Coupled.h` 无矩阵块，全文 253 行 `:249-253` 收尾 ⇒ 需**新建**矩阵块）；④ 门禁：`abi.py` 判红（FN 行变）⇒ minor bump + `--accept`；`failmatrix.py` 校验矩阵与散文一致 ⇒ 同批改才不红。
- **改动量**：**中**（1 个新头 + 4~6 处签名 + 实现 + 单测）；**不改冻结结构体**。
- **优点**：**完全 ctx 无关** ⇒ 不依赖任何未核事实；支持**多生产者汇聚**（耦合子问题各报一条）。
- **缺点/风险**：入口签名多一个参数（污染）；sink 生命周期（谁建谁销）需定；宿主漏传 sink ⇒ 必须 `XF_BAD_PARAM`（见 §3）。

### 乙：L8 各层**各配一个 Analysis 句柄**（走 Analysis 既有 fault 通道）

- **形态**：L8 入口加 `void* analysis` 参数；层把 fault 写进 Analysis 的槽；**读端零改动**（仍 `XfSolver_AskFault(analysis)`，`Convergence.h:157`）。Analysis 侧需新增一个「写 fault」的 `[INTERNAL]` 入口（公共面 +1 符号）。
- **波及面**：同 4~6 处签名 + **Analysis 内部改造**（新增写入口与存储）+ 全部调用方须持有 Analysis 句柄。
- **改动量**：**中偏大**（比甲多一处 Analysis 内部改造与一个公共符号）。
- **⚠ 致命风险（撞禁止条款）**：L8 三层的公共入口形态是 `void* ctx + cfg`（`Fatigue.h:171`、`Fluid.h:193`、`Coupled.h:219`），**并不要求**调用方持有 Analysis ⇒ 对「宿主直接调层入口」的路径就是**拿不到句柄 ⇒ 无出口** ⇒ 除非把「必须持有 Analysis」写成硬前置（等于改掉这三层的调用契约，影响面远大于本项）。
- **结论**：**单独不成立**；仅当第 0 步核出「宿主调 L8 必持 Analysis」时才可退化为「乙的简化版」。

### 丙（**推荐**）：**ctx 级 fault 通道 + 强制 verdict 出参**（沿用 Nonlinear / Transient 既有纪律）

- **形态（三件）**：
  - **C1 通道下沉到 ctx**：新增公开入口 `XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault)`（**新符号**）；内核在**求解上下文**内嵌一个 fault 槽（`src/` 私有）；`XfSolver_AskFault(void* analysis, ...)`（`Convergence.h:157`）**保留为只读转发**（analysis → 其 ctx 槽）⇒ **读端行为不变、向后兼容**。
    - 同构先例：`XfNewton_AskReport(void* ctx, XfNewtonReport* report)`（`Nonlinear.h:159`）=「按 ctx 取诊断」的成例。
  - **C2 强制 verdict 出参**：凡可能不收敛的 L8 入口加**必填**出参（`int32_t* outcome`，取 `XfStepOutcome`，`Convergence.h:58-67`），或仿 `XfNewtonReport.outcome`（`Nonlinear.h:109`）的 `outcome` 字段。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `11e3403` 为准；成稿时该行号区间指向枚举 `XfStepOutcome` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_STEP_CONTINUE` … `XF_STEP_TERM_NOSOLUTION` 共 8 个步进结局），至 HEAD 该区间已落在文件头『变更』段 rev4 记录中部，而该枚举仍在文件更靠后处（`typedef enum XfStepOutcome : int {` 起，8 个成员与取值未变）⇒ **本行结论不变，请按符号名 `XfStepOutcome` 核对**。
    - 先例：`Nonlinear.h:139-140`「数值不收敛不产生错误码，只体现于 `report->outcome`」；`Transient.h:117-118`（`XF_OK` + 失败计数）；`Transient.h:186-187`（`int32_t* converged`）。
  - **C3 不收敛 ⇒ 写 fault**：层在判定不收敛时把 `XfConvergeFault`（`Convergence.h:125-144`，**结构体不改**）填入 ctx 槽，`code` 取 `XF_CONV_F_*`（`Convergence.h:70-86`）。
- **波及面**：① 公共面**纯新增** 1~2 个符号（`AskFaultCtx` + 可能的 verdict 载体）；② 4~6 处入口**加出参**（FN 行变 ⇒ minor bump + `--accept`）；③ `src/` 内部 ctx 加槽 + 层内写 fault；④ `Analysis.h` **无需改**（`AskFault` 转发即可）；⑤ 散文/矩阵同批改（同甲④）。
- **改动量**：**中**（比甲少一个新头与 sink 生命周期；比乙少一处 Analysis 内部改造）。
- **关键优点**：**设计对「ctx 是否与步驱动 ctx 同型」不敏感** —— 槽挂在 ctx 上即可，ctx 背后是不是 `xf::SolverCtx`（`09 篇:1240` 的伪码类型）只影响槽放在哪，不影响公共面 ⇒ **不押未核事实**。
- **反向风险**：宿主忽略 verdict 出参 ⇒ 观感上「`XF_OK` 即成功」⇒ 靠 C2 的「必填 + 单测 + 门禁」堵死（§3 判据 2/3）。

---

## 3. 硬约束：**不得**出现「没有出口 ⇒ 退化成返 `XF_OK` 伪成功」

**三条方案各自的保证与可验证判据**（判据均须写成单测，不靠人眼）：

| 方案 | 保证机制 | 可验证判据 |
|---|---|---|
| 甲 | sink **必填**；`NULL` ⇒ `XF_BAD_PARAM`（不静默）；不收敛 ⇒ sink 内 `hasFault=1` ∧ `fault.code != XF_CONV_F_NONE` | 单测：注入不收敛 ⇒ 断言 `hasFault==1` ∧ `code != XF_CONV_F_NONE` ∧ `XfSolver_FaultText()` 输出非空（该入口原为生成桩（**桩文件已删除**）—— ⚠ **rev3 起换真实现** `src/Solver/Convergence/Convergence.cpp:649` ⇒ 须一并真实化）；传 `NULL` sink ⇒ 断言返 `XF_BAD_PARAM`（**不是** `XF_OK`） |
| 乙 | `analysis == NULL` ⇒ `XF_BAD_PARAM`，**不得**静默丢弃 fault | 单测：断言传 `NULL` 时返 `XF_BAD_PARAM`；**并断言「宿主不持 Analysis 时该入口不可被调用」**（调用契约约束） |
| 丙（推荐） | verdict 出参**必填**（`NULL` ⇒ `XF_BAD_PARAM`）；不收敛 ⇒ 返 `XF_OK` **且** `outcome ∈ {XF_STEP_TERM_*}`（`Convergence.h:63-66`）**且** ctx fault 槽 `code != XF_CONV_F_NONE` | 单测：注入不收敛 ⇒ 断言 `ret==XF_OK` ∧ `outcome != XF_STEP_CONVERGED` ∧ `fault.code != XF_CONV_F_NONE`；`outcome==NULL` ⇒ 断言 `XF_BAD_PARAM` |

**通用四判据（任一方案通用，作为撤承诺的准入门槛）**：

1. **头级**：`grep -c XF_MATH_NO_CONVERGE include/XF/Solver/{Fatigue,Fluid,Coupled}.h` ⇒ **0**；且**失败矩阵块同步清零**（`Fatigue.h:222`、`Fluid.h:218`；`Coupled.h` 需新建块）⇒ 由 `tools/failmatrix.py --root .` 校验（裁定 163③「矩阵与散文同批改」）。
2. **语义级**：数值不收敛 ⇒ `XF_OK` **必须**伴随非空 verdict（`outcome != XF_STEP_CONVERGED` 或 `fault.code != XF_CONV_F_NONE`）；**「verdict 缺失 + `XF_OK`」= 伪成功** ⇒ 逐入口单测断言。
3. **出口级**：任何「写不出 fault」的路径（缺 sink / 缺 ctx / ctx 非本层型 / Analysis 不可得）⇒ **必须** `XF_BAD_PARAM`，**不得**降级成 `XF_OK`。
4. **可读级**：fault 通道的**三个**入口（`Convergence.h:157/171/185`）**必须全部真实化**（⚠ **原生成桩文件已删除、rev3 起三入口均已真实化** `src/Solver/Convergence/Convergence.cpp:595`/`:618`/`:649`）⇒ 否则「有 fault 读不出」= 事实上的无出口。⚠ **此条最易漏**：`NextAction` / `FaultText` 仍是桩。

**本报告的硬结论**：**在 `src/Solver/Convergence/` 的旧桩被真实化（⚠ rev3 起已是真实现 `Convergence.cpp:595`/`:618`/`:649`）、且上述任一方案的出口落地之前，撤 L8 的 6 处承诺必然产生伪成功** ⇒ **撤承诺必须排在承载落地之后**（§4 第 4 步）。

---

## 4. 落地顺序

| 步 | 内容 | 前置 / 阻断 | 责任 |
|---|---|---|---|
| **0** | **核事实**（不需裁定）：(a) L8 三层 `ctx` 背后的实型与是否同源于步驱动 ctx（`09 篇:1240` 的 `xf::SolverCtx`）；(b) 内部 ctx 是否已预留 fault 槽；(c) 宿主调 L8 三层时是否持有 Analysis 句柄 | 无 | 组员（读 `src/Solver/**` 内部定义） |
| **1** | **负责人裁定承载形态**（丙 / 甲；若 (c) 为真则乙的简化版可入选项）+ 是否允许 L8 入口签名变更（⇒ ABI minor bump）+ verdict 载体（`outcome` 出参 / sink） | **阻断项**：裁定 163② 的硬前置；**本报告不代裁** | 负责人 |
| **2** | **乙（口径先行，裁定 163①）**：`00 篇 §1.1` + `Status.h:24-30` 头注补**分层限定**；`09 篇:1376` ADR-2 补「L1 除外」；`03 篇:41` **不改** | 可与 1 并行，不阻断 3/4 | 组员/负责人 |
| **3** | **承载实现落地**：Convergence 三入口真实化（原生成桩**已删除**；rev3 起真实现 `src/Solver/Convergence/Convergence.cpp:595`/`:618`/`:649`）+ ctx 级 fault 槽 + L8 层写 fault + verdict 出参 + 单测（§3 四判据） | 依赖 0、1 | 组员 |
| **4** | **撤 L8 的 6 处承诺**（裁定 163①甲）：`Fatigue.h:165`、`Fluid.h:187`、`Coupled.h:124/168/198/213` 的 `@return` 措辞改写；**同批**改派生矩阵行 `Fatigue.h:222`/`Fluid.h:218`、解释条 `Fatigue.h:237-238`，并消解 `Fluid.h:226-227` 与 `:186-187`/`:218` 的**同文件自相矛盾**（裁定 163③④） | **必须在 3 之后** | 组员 |
| **5** | **门禁与台账**：`abi.py --accept`（基线 `docs/ABI/XF_0.1.0-abi.txt`）+ `failmatrix.py` + 单测接入 + D-10 追加裁定 + `queue.json` 的 `SOLVER-FAULT-OUTLET`（`:2492`）状态更新 | 依赖 3、4 | 组员/负责人 |

**关键路径**：`0 → 1 → 3 → 4`（`2` 可并行；`5` 收尾）。⚠ **4 严禁提前到 3 之前**（⇒ 伪成功）。

---

## 5. 与既有口径的对账（**只提建议，不动手**）

| 位置 | 现状 | 建议 | 成本 |
|---|---|---|---|
| `txt/XF/00_总纲与架构设计.md` §1.1（`:29-57`；两类表 `:45-48`） | 表已写「算出来了，但不满足准则 ⇒ `XfStepOutcome` + `XfConvergeFault`」（`:48`），但**无分层限定** | **要改**：在 `:48` 表后补 1 句「**L1 MATH 段的三码 = 「算不动」类数值失败（可作状态码）；L8 求解步的不收敛 = outcome + fault，不入状态码**」；**表本身不动** | 低（散文） |
| `txt/XF/09_非线性与线性求解设计.md` ADR-2（`:1376`） | 「`XfStepOutcome` + `XfConvergeFault` 承载不收敛；状态码不承载」 | **要改**：该行补「（**L1 数学原语的「算不动」除外**）」，否则与 `00 篇` 新增限定**相向表述**（裁定 163④ 已认定此为同步义务）；§7.6（`:923` 起）如涉 SOLVER 段码表述，同步补同一句 | 低（散文） |
| `txt/XF/03_数学与数值内核设计.md` P4（`:41`） | **已含**分层限定：「L1 只把『算不动』表达为 `XF_MATH_SINGULAR`/`XF_MATH_NO_CONVERGE`/`XF_MATH_DOMAIN` 三个粗粒度码」 | **不改** —— 它是本次口径的**依据**（裁定 163①乙「对齐既有口径，不是新造制度」）；`:711`「**上层**（接触/本构）把它转成自己的结构化结果」正是**丙方案上行通道**的表述锚点，可引用 | 零 |
| `include/XF/Core/Status.h` 头注（`:24-30`） | 已写「与『数值失败』严格分离」，**无分层限定** | **要改**（裁定 163①乙点名）：补同一句分层限定 | **极低**：纯注释 ⇒ `abi.py:20-22` 快照不含注释 ⇒ **不触发 ABI 门禁** |
| 附注：设计资料 vs 公共头的字段缺口 | `09 篇:1291-1294` 伪码用 `res->fault`，但公共 `XfStepResult`（`Analysis.h:100-109`）**无 fault 字段** | 建议在承载设计里一并定：① 给 `XfStepResult` 加 fault 字段 ⇒ **破坏性**（改冻结结构体 + `structSize` 语义，`Convergence.h:126`）；② **fault 只存 Analysis 内部**（与 `Convergence.h:152`「随分析销毁而失效」一致）⇒ **推荐 ②**（公共面零破坏） | 建议随裁定一并定 |

---

## 6. 未能确定（不猜）

1. **L8 三层 `ctx` 背后的实型**，以及是否与步驱动 ctx（`09 篇:1240` 伪码的 `xf::SolverCtx`）同型/同源 —— readScope 内无内部定义 ⇒ §2 甲/乙/丙的**内部改动量**待第 0 步核实（**公共面结论不受影响**）。
2. 内部 ctx **是否已预留 fault 槽**（若有 ⇒ 丙的改动量进一步下降）。
3. **宿主直接调 L8 三层入口时是否持有 Analysis 句柄** ⇒ 决定乙是否可行（§2 乙）。
4. `XfConvergeFault` 的**「无故障」表示**：`XF_CONV_F_NONE`（`Convergence.h:71`）语义是「无（**调用方不填**）」，**不是**「已检查且确认无故障」⇒ 是否需要新增「已检查且无故障」表示（会改冻结结构体或新增枚举 ⇒ **须负责人裁定**）。
5. `XfSolver_NextAction` / `XfSolver_FaultText`（`Convergence.h:171/185`）是否随承载方案**一并真实化**（建议：必须，否则「有 fault 读不出」）。
6. `docs/ABI/XF_0.1.0-abi.txt` 是否已收录 `Convergence.h` 的**全部**现有条目（本次仅核到 `FN ...AskFault`（`:1927`）与部分 `FL` 行）⇒ 未逐条核对。

---

## 附录：口径速查（本报告引用的既有纪律）

- 数值失败 ≠ 状态码：`include/XF/Core/Status.h:24-30`；`include/XF/Solver/Convergence.h:201-202`；`include/XF/Solver/Analysis.h:238-239`；`include/XF/Solver/Nonlinear.h:192-193`；`include/XF/Solver/Fluid.h:226-227`。
- L8 的**正面先例**（不承诺该码、另有出口）：`Solver/Transient.h:117-118`、`Solver/Nonlinear.h:139-140`、`:159`。
- L8 的**反面样本**（同文件自相矛盾）：`Solver/Fluid.h:186-187`（承诺）↔ `:218`（矩阵列码）↔ `:226-227`（通用纪律说不收敛不是状态码）。
- L1 可用 `XF_MATH_NO_CONVERGE`：`include/XF/Core/Status.h:120`；`txt/XF/03_数学与数值内核设计.md:41`、`:711`。
- SOLVER 段 `XF_SOLVER_NO_CONVERGE` **制度性留空**（"不入状态码"）：`include/XF/Core/Status.h:215-216`。
- 总纲两类表：`txt/XF/00_总纲与架构设计.md:45-48`；ADR-2：`txt/XF/09_非线性与线性求解设计.md:1376`；5 个合法终止出口：`09 篇:1222-1224`。
- 裁定 163（含硬前置）：`docs/DEFECTS/D-10-dense-rulings.md:1163-1196`（前置条款 `:1174-1177`）。
- 本设计项台账：`docs/BACKLOG/queue.json:2492-2517`（`owns` = 本文件）。
