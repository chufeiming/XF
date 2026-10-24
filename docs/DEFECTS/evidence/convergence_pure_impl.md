# L8 收敛诊断规则引擎：两个纯函数入口的真实化（`SOLVER-FAULT-PURE`）

> **快照**：2026-10-20 12:12–13:40 (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；工具链 WSL Ubuntu-26.04 + GCC 15.2.0（**Python 只在 WSL 可用**）。
> **本项归属**：`docs/BACKLOG/queue.json` 的 `SOLVER-FAULT-PURE`（owner = `worker-faultpure`）⇒ `owns` 恰为三个文件：
> `src/Solver/Convergence/Convergence.cpp`、`tests/Unit/Solver/TestConvergence.cpp`、`docs/DEFECTS/evidence/convergence_pure_impl.md`。
> **本项只做两个纯函数**：`XfSolver_NextAction` 与 `XfSolver_FaultText`。第三个入口 `XfSolver_AskFault`（按 Analysis 句柄取故障）**原样保留在 `src/Solver/Convergence/Stub.cpp` 的生成桩里**，未改一个字节 —— 它的前置条件是「层内上下文的公共来源」这一**尚未裁定**的设计问题（`docs/DEFECTS/D-10-dense-rulings.md` 登记 A）。
> **公共面零变化**：`include/XF/Solver/Convergence.h` **只读**（本项成稿期间该头被**他人**并发改动过一次，纯注释、ABI 不变，详见 §9.6）。契约缺口一律**只报告不修改**（§4）。
>
> **复现命令**（WSL）：
> ```bash
> cd /mnt/e/MiniMax/XF
> # ① 实现按项目严格旗串单独编译（零告警）
> /usr/bin/c++ -DXF_LAYER=8 -I include -I src -std=c++20 -fPIC \
>   -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Wcast-qual \
>   -Wcast-align -Wold-style-cast -Woverloaded-virtual -Wredundant-decls \
>   -Wnon-virtual-dtor -Wnull-dereference -Wformat=2 -Wundef -Werror \
>   -fno-fast-math -fno-finite-math-only -fno-associative-math -fno-reciprocal-math \
>   -ffp-contract=off -fno-omit-frame-pointer -msse2 \
>   -o /tmp/Convergence.o -c src/Solver/Convergence/Convergence.cpp
> # ② 单测（仓库的 CMake 接线归负责人 ⇒ 此处直接编译运行）
> /usr/bin/c++ -I include -I tests/Framework -std=c++20 <同一套告警旗串> \
>   src/Solver/Convergence/Convergence.cpp tests/Unit/Solver/TestConvergence.cpp \
>   build/dev/src/libxf_core.a -o /tmp/test_conv && /tmp/test_conv
> # ③ 门禁
> python3 tools/lint.py --root . ; python3 tools/plancheck.py --root .
> python3 tools/abi.py --check --root . ; python3 tools/gen_stub.py --check --root .
> ```

---

## 0. 结论（各一句）

1. **`XfSolver_NextAction` 与 `XfSolver_FaultText` 已从生成桩变成真实实现**（新文件 `src/Solver/Convergence/Convergence.cpp`）：前者是一张**表驱动、按序求值、命中即返回**的 15 条规则表（09 篇 §7.4），后者把这些故障渲染成**逐字节可复现**的稳定报告行。
2. **判据表覆盖冻结枚举的全部 15 个取值**（`XF_CONV_F_NONE` + 14 个故障类别），每类至少一条断言；单测 **asserts=136 failed=0**。
3. **九条判据分支逐条做过变异**（阈值、动作、契约校验、「无故障」语义各改一处）⇒ **九处全部变红**（failed=1…6），证明断言有牙齿、不是恒真。
4. **确定性成立**：同一输入两次调用 ⇒ 动作 / 提示 / 文本**逐字节相同**；**跨进程 stdout 逐字节相同**（128 字节 vs 128 字节）。
5. **契约缺口 13 条已登记**（§4）：其中 5 条是 09 篇 §7.4 的规则引用了**冻结结构体里根本没有的量**（零值 / churn 率 / maxCutback / 残差历史 / 接触面标识），1 条是**公共头失败矩阵对 `int32_t` 返回值不可表达**，1 条是**类别计数与任务书不一致**。**本项一律只报告、不改公共面**。

---

## 1. 交付物与文件所有权

| 文件 | 状态 | 行数 | 说明 |
|---|---|---|---|
| `src/Solver/Convergence/Convergence.cpp` | **新建** | 578 | 两个纯函数的真实实现；零分配、零变参、零异常、零 RTTI |
| `tests/Unit/Solver/TestConvergence.cpp` | **新建** | 500 | 单测：15 类别全覆盖 + 负路径 + 截断 + 确定性 + 只读性 |
| `docs/DEFECTS/evidence/convergence_pure_impl.md` | **新建** | 本文件 | 证据报告 |

**未改动**（逐条核对过 `git status`）：`include/**`（**只读**）、`src/CMakeLists.txt`、`tests/CMakeLists.txt`、`src/Solver/Convergence/Stub.cpp`（`XfSolver_AskFault` 的桩**原样保留**）、其它任何文件。

> **工作区有并行写者**：成稿时 `git status --porcelain` 显示 **32 个公共头被他人并发修改**（含 `include/XF/Solver/Convergence.h`）、`src/Linalg/Precond/Precond.cpp` 在飞、`tools/enccheck.py` 新增。本项**只**新增上述三个文件，未触碰他人任何文件。

---

## 2. 两个入口的判据表（全文）

### 2.1 `XfSolver_NextAction` 的规则表（09 篇 §7.4 的 15 条 → 实现的一行）

实现形态：**常量表 `kRules[]`**（`Convergence.cpp:223-254`）+ **按序求值、命中即返回**（`SelectRule`，`Convergence.cpp:351-360`）⇒ 与头注「规则表是表驱动而非 if-else 链：规则表可被测试穷举，if-else 链不能」一致。
**代理列**（`代理` 标记的判据在冻结结构体里**不可判定**，代理定义见 §4.2，登记为契约缺口 G2–G7）：

| 规则 # | 09 篇 §7.4 的条件 | 实现判据（`RuleKind`） | 动作 | 提示（`{R}`=残差比 `{T}`=容差） | 代理? |
|---|---|---|---|---|---|
| 1 | `code == TANGENT_SINGULAR` 且主导自由度零值且 ≤8 | `kByCode` | `REVIEW_CONSTRAINT` | 切线近奇异：检查约束/MPC/接触对定义（减小增量无效） | **是**（G2：零值不可判定） |
| 2 | `code == NEGATIVE_JACOBIAN` | `kByCode` | `REVIEW_MESH` | 单元雅可比非正：检查网格畸变，必要时重划网格 | 否 |
| 3 | `code == PLASTIC_REMAP` | `kByCode` | `REVIEW_MATERIAL` | 本构返回映射失败：检查材料曲线单调性与软化段 | 否 |
| 4 | `contactMode == OPEN_CLOSE` 且 churn 率 > 50% | `kChurnRate` | `RELAX_CONTACT` | 接触开闭翻转：提高罚刚度或减小增量 | **是**（G3：churn 率不可判定） |
| 5 | `contactMode == PENETRATION` | `kByMode` | `RELAX_CONTACT` | 接触穿透超限：提高罚刚度 | 否 |
| 6 | `contactMode == SLIP` 且 `code == SLIP` | `kByModeAndCode` | `RELAX_CONTACT` | 摩擦滑移不收敛：启用摩擦稳化或降低摩擦系数梯度 | 否 |
| 7 | `code == CONTACT_CHURN` 且 `tryNums > maxCutback/2` | `kCutbackBudget` | `REDUCE_STEP` | 接触反复开合：减小该步的初始增量 | **是**（G4：`maxCutback` 不在故障里） |
| 8 | `code == LINE_SEARCH` | `kByCode` | `ENABLE_LINE_SEARCH` | 线搜索失败：开启线搜索以改善牛顿步下降性 | **是**（G5：线搜索是否已启用不可判定） |
| 9 | `code == DISPLACEMENT_CTRL` | `kByCode` | `USE_ARCLEN` | 控制自由度切线刚度非正：改用弧长法 | 否 |
| 10 | `code == SNAPBACK` | `kByCode` | `USE_ARCLEN` | 检测到 snap-back：改用弧长法 | 否 |
| 11 | `code == FORCE_RESIDUAL` 且主导自由度跨 ≥3 个域 | `kMultiDomain` | `REVIEW_LOADING` | 主导自由度跨多个域：检查载荷施加方式（集中力尖峰） | 否（域数可判定） |
| 12 | `code == FORCE_RESIDUAL` 且主导自由度集中于一个接触面 | `kContactFace` | `RELAX_CONTACT` | 主导自由度集中于单一接触面：调整罚刚度或接触搜索 | **是**（G6：无接触面标识） |
| 13 | `iterNums < maxIterNums` 且残差单调下降 | `kNearTolerance` | `REDUCE_TOLERANCE` | 残差仅略高于容差：可放宽容差（当前 {R}，目标 {T}） | **是**（G7：无残差历史） |
| 14 | `iterNums == maxIterNums` 且残差振荡 | `kIterLimit` | `ENABLE_LINE_SEARCH` | 迭代达上限仍未收敛：开启线搜索或减小增量 | **是**（G7：无残差历史） |
| 15 | 其余 | `kFallback` | `REDUCE_STEP` | 减小该步的初始增量后重试 | 否 |

**代理的精确定义**（实现里的常量，逐条有单测钉住）：

| 常量 | 值 | 定义 | 来源 |
|---|---|---|---|
| `kChurnRateThreshold` | `0.5` | churn 率代理 = `cutbackCount / tryNums`（切割次数占尝试次数的比例） | G3 |
| `kMaxCutbackDefault` | `5` | 规则 7 的 `maxCutback/2` 用 09 篇 §6 默认表的 `maxCutback = 5` | G4 |
| `kMultiDomainThreshold` | `3` | 规则 11 的「跨 ≥3 个域」 | 09 篇 §7.4 原文 |
| `kNearToleranceFactor` | `2.0` | 规则 13 的「只差一点点」= 残差 ≤ 2 × 容差 | G7 |
| `kMinConcentratedDofs` | `2` | 规则 12 的「集中」至少 2 条主导自由度 | G6 |

> **代理的保真度自证**：09 篇 §7.5 的样例故障（`code = CONTACT_CHURN`、`contactMode = OPEN_CLOSE`、`tryNums = 4`、切割 3 次）在本实现下 churn 率代理 = 3/4 = 0.75 > 0.5 ⇒ **命中规则 4 ⇒ `RELAX_CONTACT`** —— 与样例报告里给出的 `Action : XF_ACT_RELAX_CONTACT` **一致** ✓。

### 2.2 15 个类别的逐条映射（单测的覆盖表逐行）

`XF_CONV_F_NONE` 之外的 **14 个故障类别**各有一行；加上 `XF_CONV_F_NONE` 共 **15 个取值全覆盖**（**注意：任务书写「15 个值 + NONE」=16，与冻结头不符，见 G1**）：

| # | 类别 | 单测夹具 | 命中规则 | 动作 | 提示（节选） |
|---|---|---|---|---|---|
| 1 | `XF_CONV_F_FORCE_RESIDUAL` | 3 个域 | 11 | `REVIEW_LOADING` | 主导自由度跨多个域… |
| 2 | `XF_CONV_F_DISP_CORRECTION` | 迭代未达上限 + 残差远 | 15 | `REDUCE_STEP` | 减小该步的初始增量后重试 |
| 3 | `XF_CONV_F_ENERGY` | 同上 | 15 | `REDUCE_STEP` | 同上 |
| 4 | `XF_CONV_F_CONTACT_STATE` | 同上 | 15 | `REDUCE_STEP` | 同上 |
| 5 | `XF_CONV_F_CONTACT_CHURN` | `OPEN_CLOSE` + 切割 3/4 | 4 | `RELAX_CONTACT` | 接触开闭翻转：提高罚刚度或减小增量 |
| 6 | `XF_CONV_F_SLIP` | `contactMode = SLIP` | 6 | `RELAX_CONTACT` | 摩擦滑移不收敛… |
| 7 | `XF_CONV_F_TANGENT_SINGULAR` | 默认 | 1 | `REVIEW_CONSTRAINT` | 切线近奇异… |
| 8 | `XF_CONV_F_LINE_SEARCH` | 默认 | 8 | `ENABLE_LINE_SEARCH` | 线搜索失败… |
| 9 | `XF_CONV_F_ARCLEN` | 迭代未达上限 + 残差远 | 15 | `REDUCE_STEP` | 减小该步的初始增量后重试 |
| 10 | `XF_CONV_F_SNAPBACK` | 默认 | 10 | `USE_ARCLEN` | 检测到 snap-back：改用弧长法 |
| 11 | `XF_CONV_F_NEGATIVE_JACOBIAN` | 默认 | 2 | `REVIEW_MESH` | 单元雅可比非正… |
| 12 | `XF_CONV_F_PLASTIC_REMAP` | 默认 | 3 | `REVIEW_MATERIAL` | 本构返回映射失败… |
| 13 | `XF_CONV_F_ITER_LIMIT` | 默认（迭代 8/8） | 14 | `ENABLE_LINE_SEARCH` | 迭代达上限仍未收敛… |
| 14 | `XF_CONV_F_DISPLACEMENT_CTRL` | 默认 | 9 | `USE_ARCLEN` | 控制自由度切线刚度非正… |
| 15 | `XF_CONV_F_NONE` | 「无」 | —（特殊分支） | **不给动作**（出参保持原值） | 无故障：本次步进无不收敛诊断 |

> 类别 2/3/4/9/13 **在 09 篇 §7.4 里没有专属规则**（设计资料本身的覆盖缺口，G10）⇒ 按设计资料落默认规则（15）或迭代上限规则（14）。本项**不自造规则**（自造即改设计）。

### 2.3 `XF_CONV_F_NONE` 的语义

* `XfSolver_NextAction`：**返回 `XF_OK`**，**不写 `*action`**（调用方的值原样保留 ⇒ 「没有故障」与「建议 `XF_ACT_NONE`」可分辨），只把提示写成「无故障：本次步进无不收敛诊断」。
* `XfSolver_FaultText`：返回**非空**文本「无故障：本次步进无不收敛诊断」。

### 2.4 `XfSolver_FaultText` 的文本格式（逐字节定义）

```
[第 {stepId} 步][第 {incId} 增量]第 {tryNums} 次尝试第 {iterNums}/{maxIterNums} 次迭代：
{CODE_NAME} 残差比 {residRatio}/{residTolerance}[ 超标][，接触模式 {MODE_NAME}]，
主导自由度 {n} 个[集中于单元 {E} | 首个 dof {dofId}（域 {domain} 分量 {comp}[ 单元 {elemId}]）]，
建议 {ACTION_NAME}
```

* `{CODE_NAME}` / `{MODE_NAME}` / `{ACTION_NAME}` 用**枚举标识符**（冻结契约的权威名字，ASCII ⇒ 日志可比、可 grep）。
* `stepId`/`incId` 为 `-1`（与步无关）⇒ 该片段不出现。
* 残差比用**手写科学计数**（3 位有效数字，形如 `8.31e-3`）⇒ **无 locale、无 `snprintf`**（见 §6.2）。
* 单测逐字节钉住了一个完整样例（`TestConvergence.cpp:389-402`，`CaseTextFormat`）：
  ```
  第 3 步第 17 增量第 4 次尝试第 8/8 次迭代：XF_CONV_F_FORCE_RESIDUAL 残差比 8.31e-3/5.00e-3 超标，主导自由度 1 个集中于单元 10442，建议 XF_ACT_ENABLE_LINE_SEARCH
  ```

---

## 3. 实测输出摘要（六条验收命令）

| # | 命令 | 实测结果 | 判定 |
|---|---|---|---|
| ① | `cmake --build build/dev -j` | **失败**：`src/Linalg/Precond/Precond.cpp` 两处 `-Werror` 报错（`format '%d'` 期望 `int` 实得 `long long`；`InterpTermsOfLevel` defined but not used）。**该文件是他人并发在飞改动**；把 **HEAD 版本**单独取出用同一套旗串编译 ⇒ **零告警通过** ⇒ **失败与本项无关**（本项的文件此刻尚未接线进构建，见 §8） | ⚠ 非本项所致 |
| ② | `ctest --preset dev` | 在**临时接好线的副本**（§3.1）里：**`100% tests passed, 0 tests failed out of 39`**，其中第 25 项 `unit_solver_convergence` **Passed**（0.00 sec）。仓库自身的 `build/dev` 因 ① 未完成 ⇒ 其二进制是上一次成功构建的产物（**不作为本次证据**） | ✅（副本口径） |
| ③ | `python3 tools/lint.py --root .` | 本项三个文件 **0 处**（L001/L003/L004/L005/L007/L013 全过）。⚠ 成稿末次全仓扫描为 `扫描 184 文件，发现 1 处`，该 1 处在**他人在飞文件** `src/Linalg/Precond/Precond.cpp:1957`（`[L003] 行宽 140 > 120`），与本项无关 | ✅（本项） |
| ④ | `python3 tools/plancheck.py --root .` | `plancheck: 扫描 169 文件，发现 0 处` | ✅ |
| ⑤ | `python3 tools/abi.py --check --root .` | **本项隔离口径（HEAD + 本项两个文件 + 接线，见 §3.1 的副本）**：`abi: 快照一致（版本 0.1.0，**2536 条**）` ⇒ **零漂移**。⚠ 成稿末次**全仓**扫描出现漂移，差异**恰好 3 行且全部来自他人在 12:38 新建的公共头** `include/XF/Solver/LayerCtx.h`（`XfSolverCtx_Init` / `XfSolver_AskCtx`）⇒ **与本项零关联**（本项未改任何公共头） | ✅（本项零漂移） |
| ⑥ | `python3 tools/gen_stub.py --check --root .`（附加，G11 桩同步） | `公共头 61 个 / 入口 427 个；真实实现 191 个 / 桩 270 个；桩同步问题 0 处；公共头契约缺口 0 处` ⇒ 本项的新文件**未进构建** ⇒ 那两个桩**仍然必需**（G13） | ✅ |

> ⚠ **成稿期间工作区在并发变动**（他人写者）：末次扫描的文件数从 181 涨到 184（多了 3 个他人文件），并新增了公共头 `include/XF/Solver/LayerCtx.h`。因此 ③⑤ 的**全仓数字**会随他人改动漂移；**本项的隔离口径**（HEAD 基线 + 本项文件）已在 §3.1 的副本上实测为全绿。

### 3.1 ② 为什么在副本里跑（接线归负责人）

`src/CMakeLists.txt` 与 `tests/CMakeLists.txt` **本项不得改**（负责人统一接线）。为了给出一条**含本项单测的端到端绿灯**，在**系统临时目录**（`/tmp/xf_conv/copy`，**不进仓库**）造了一个副本并**只在副本里**接线：

1. 副本 = `git archive HEAD`（已提交的干净基线，不含他人在飞改动）+ 本项的两个新文件；
2. 副本的 `src/CMakeLists.txt` 增加 `Solver/Convergence/Convergence.cpp`；
3. 副本里重跑 `python3 tools/gen_stub.py --root .` ⇒ 生成器**自动摘掉**那两个桩：
   `gen_stub: 真实实现 191 个 → 193 个 / 桩 270 个 → 268 个`，
   `Stub.cpp 仍含 NextAction: False`、`Stub.cpp 仍含 FaultText : False` ✓（否则链接期重复定义）；
4. 副本的 `tests/CMakeLists.txt` 注册 `xf_tests_solver_convergence`；
5. `cmake --preset dev` → `cmake --build build/dev -j` → `ctest --preset dev` ⇒ **39/39 全绿**。

> ⚠ **WSL 的 `/tmp` 是 tmpfs**：实例停机即清空 ⇒ 副本与日志不持久（本报告 §3 的数字来自当次运行的输出；复现命令见报告头）。
> ⚠ 副本跑的是 **HEAD 基线**，不含他人并发在飞改动 ⇒ 其 ctest 数字**不代表**当前工作区的全貌，但**代表**「本项接线后不破坏既有套件」这一结论。

### 3.2 单测断言数 / 失败数

| 口径 | 数字 |
|---|---|
| 单测套件 | **`asserts=136 failed=0`**（`[Unit/Solver/Convergence]`，退出码 0） |
| ctest 项名 | `unit_solver_convergence`（第 25 项，Passed） |

---

## 4. 契约缺口报告（**只报告，不改公共面**）

### 4.1 类别计数与任务书不一致（G1）

* 任务书写「分类枚举 `XF_CONV_F_*` 共 **15 个值** + `XF_CONV_F_NONE`」⇒ 读作 16 个取值。
* 冻结头 `include/XF/Solver/Convergence.h:70-86` 实为 **15 个取值**：`XF_CONV_F_NONE = 0` … `XF_CONV_F_DISPLACEMENT_CTRL = 14` ⇒ **故障类别 14 个 + 「无」1 个**。
* **本项按冻结头为准**：覆盖全部 15 个取值（14 类别 + NONE），每类 ≥1 断言；单测用 `XF_ASSERT_EQ(static_cast<int32_t>(XF_CONV_F_DISPLACEMENT_CTRL), 14)` 把这个计数**钉在测试里**，将来枚举一变即红。

### 4.2 规则引用了冻结结构体里**不存在**的量（G2–G7）

设计资料 09 篇 §7.4 的 15 条规则有 5 条引用了 `XfConvergeFault` **不携带**的信息。**公共头不扩、本项不改结构体**（它是被冻结的公共面），故逐条给出**可判定的代理**并留痕：

| 编号 | 缺口 | 09 篇的位置 | 冻结头的事实 | 本项的代理 | 方向性偏差 |
|---|---|---|---|---|---|
| **G2** | 「主导自由度**零值**」不可判定 | §7.4 规则 1 | `XfDominantDof`（`Convergence.h:116-122`）**无值字段**；而设计资料 09:838-848 的同名结构体**有** `value`/`residual`/`residRatio` ⇒ 公共头把它们删了 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以成稿时刻为准；成稿时该行号区间指向结构体 `XfDominantDof`（`dofId` / `domain` / `comp` / `elemId` / `gpId` 五字段，**无值字段**），至 HEAD 该区间已落在枚举 `XfConvergeFaultCode` 的开头（`typedef enum XfConvergeFaultCode : int {` 起），而 `XfDominantDof` 结构体仍在文件中（`typedef struct XfDominantDof {` 起，五字段未变）⇒ **本行结论不变，请按符号名核对、勿按行号**。 | 零值子条件**放弃**（保留「数量 ≤ 8」，由结构体不变量保证）⇒ `TANGENT_SINGULAR` 一律给 `REVIEW_CONSTRAINT` | 与 09 篇 §9.3:1078-1079 给出的理由一致（「切线奇异不能用 cutback 解决 ⇒ 直接判 `REVIEW_CONSTRAINT`」）⇒ **方向保守** |
| **G3** | 「**churn 率** > 50%」不可判定 | §7.4 规则 4 | 结构体**无接触翻转统计**；而 09 篇 §7.5 的样例报告里有「接触翻转率 76%」这一行 ⇒ **该行不可由冻结结构体生成** | churn 率代理 = `cutbackCount / tryNums` | 在 09 篇 §7.5 的样例故障上给出 0.75 ⇒ 命中规则 4 ⇒ 与样例报告的 `Action` 一致 ✓（§2.1 自证） |
| **G4** | 「`maxCutback`」不在故障里 | §7.4 规则 7 | `maxCutback` 是**步选项**（`include/XF/Solver/Analysis.h:102`），不在 `XfConvergeFault` 里 | 用 09 篇 §6 默认表的 `maxCutback = 5`（txt/XF/09:561）⇒ 判据 `tryNums × 2 > 5` | 若宿主改了 `maxCutback`（步选项），判据阈值不变 ⇒ 建议阈值偏保守（更早判「切割预算过半」） |
| **G5** | 「线搜索**若未启用 / 若已启用**」不可判定 | §7.4 规则 8 | 故障不携带求解器配置 | 恒给 `ENABLE_LINE_SEARCH`（设计资料把 `ENABLE_LINE_SEARCH` 列在前） | 「已启用却仍失败 ⇒ 应给 `REDUCE_STEP`」这一分支**不可达** ⇒ 该分支**永远给不出** |
| **G6** | 「一个**接触面**」无标识 | §7.4 规则 12 | `XfDominantDof` 无接触面/从-从面标识；只有 `elemId`（-1 = 纯节点自由度） | 同一 `elemId`（≥0）+ `contactPairNums > 0` + 条数 ≥ 2 | 单个单元 ≠ 一个接触面（一个接触面可跨多单元、一个单元可含多接触面）⇒ **代理偏粗** |
| **G7** | 「残差**单调下降** / **振荡**」需要残差**历史** | §7.4 规则 13/14 | 故障只有**末次** `residRatio`，无序列 | 规则 13 用「残差接近容差（≤2 倍）」代替「单调下降」；规则 14 用「迭代达上限」代替「振荡」 | 规则 14 在迭代达上限时**总会**命中（比设计资料更宽）⇒ 偏保守（宁给线搜索建议，不误给「放宽容差」） |

> **这 5 条的共同后果**：09 篇 §7.4 规则表**不可能在冻结结构体上被完整实现**。若要「设计资料逐字落地」，只有两条路：**① 扩 `XfConvergeFault`**（**破坏冻结公共面** ⇒ 不可，裁定 164④ 明令冻结）⇒ **② 另立公共头承载诊断上下文**（如 ADR-0016 的成例 `Linalg/Dense.h`）——**属总体设计决策，归负责人裁定**，本项只报告。

### 4.3 公共头失败矩阵与实现不一致（G8）

* `Convergence.h:193-201` 的入口失败矩阵把 `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW` 也列给了 **`XfSolver_FaultText`**。
* 但 `XfSolver_FaultText` 的返回类型是 **`int32_t`（写入字符数）** ⇒ **无法表达状态码**（返回 `XF_BAD_PARAM` 的数值 `0x00010001` 会被调用方当成「写了 65537 个字符」）。
* **本项的处置**（与项目既有口径一致）：`fault`/`buf` 为 `NULL`、`cap < 1` 或故障不符合契约 ⇒ **返回 0 且不写出参**（`XfDiag_FillText` 对 `buf == NULL`/`cap < 1` 的既有口径就是「静默返回 0」）。
* **建议负责人**：把该行改成「返回 0，buf 保持原值」；`XF_BAD_PARAM` 只保留给 `XfSolver_NextAction`。

### 4.4 其余缺口

| 编号 | 缺口 | 事实与影响 |
|---|---|---|
| **G9** | `XfConvergeFault::action` 字段语义未定义 | 该字段是「③ 建议动作（枚举）」，但**谁写它**（生产方预填？`XfSolver_NextAction` 回填？）与它是否应等于规则表结果，头里**没写**。**本实现不读该字段**：`FaultText` 打印的是**规则表算出的**建议（与 `XfSolver_NextAction` 同源 ⇒ 二者必然一致）。若生产方预填了别的值，**文本与该字段会不一致** ⇒ 需要负责人明确口径（建议：该字段定义为「由 `XfSolver_NextAction` 回填的规则表结果」） |
| **G10** | 09 篇 §7.4 的规则表**未覆盖 5 个类别** | `DISP_CORRECTION` / `ENERGY` / `CONTACT_STATE` / `ARCLEN` / `ITER_LIMIT` **无专属规则** ⇒ 落默认规则（15）或迭代上限规则（14）。这是**设计资料的覆盖缺口**，不是实现缺口；本项不自造规则 |
| **G11** | `XF_CONV_F_NONE` 时 `*action` 的语义未写 | 头里只说 NONE 的语义是「无（**调用方不填**）」，**没规定** `XfSolver_NextAction` 是否写 `*action`。本项按任务书实现：**不写**（出参保持原值）⇒ 与 `XF_ACT_NONE = 0` 可分辨 |
| **G12** | `hint` 出参**没有容量参数** | 头注写「定长缓冲；可空」，但签名里不传容量 ⇒ 调用方必须自己保证 ≥ `XF_DIAG_TEXT_MAX`（96）。本实现**自行按 96 封顶**（栈上 96 字节局部缓冲 + 拷入调用方缓冲）⇒ 绝不越界写。**建议头注补一句容量要求** |
| **G13** | **构建接线未做 ⇒ 链接期重复定义** | `src/CMakeLists.txt` 未列入 `Solver/Convergence/Convergence.cpp`，且 `src/Solver/Convergence/Stub.cpp` **仍含** `XfSolver_NextAction`/`XfSolver_FaultText` 两个桩 ⇒ 直接接线会**重复定义**。**正确顺序见 §8** |

---

## 5. 反向自证（变异对照）

方法：在**系统临时目录**的副本上把**某一条判据分支改错** ⇒ 重编译 + 跑单测 ⇒ **必须失败**。基线（未变异）：**`asserts=136 failed=0`**。

| 变异 | 改了什么 | 单测结果 | 失败断言（节选） |
|---|---|---|---|
| M1 | 规则 2 的动作 `REVIEW_MESH` → `REVIEW_LOADING` | `failed=1` | `action == cases[i].expect` |
| M2 | 跨域阈值 `kMultiDomainThreshold` 3 → 99 | `failed=2` | `action == cases[i].expect`；`action == XF_ACT_REVIEW_LOADING` |
| M3 | churn 阈值 `kChurnRateThreshold` 0.5 → 0.9 | `failed=2` | `action == cases[i].expect`；`action == XF_ACT_RELAX_CONTACT` |
| M4 | 兜底动作 `REDUCE_STEP` → `FIX_MODEL` | `failed=6` | 覆盖表 4 行 + 空间规则 1 行 + 切割预算 1 行 |
| M5 | 「无故障」分支改成**写动作**（伪成功） | `failed=1` | `action == XF_ACT_FIX_MODEL`（哨兵被改写） |
| M6 | 去掉 `structSize` 契约校验 | `failed=5` | 状态码断言 + 出参哨兵 ×2 + `FaultText` 返回 0 断言 |
| M7 | 容差倍数 `kNearToleranceFactor` 2.0 → 100.0 | `failed=1` | `action == XF_ACT_REDUCE_STEP`（倍数边界被钉住） |
| M8 | 「集中」最少条数 `kMinConcentratedDofs` 2 → 1 | `failed=1` | `action == XF_ACT_ENABLE_LINE_SEARCH` |
| M9 | 切割预算默认值 `kMaxCutbackDefault` 5 → 20 | `failed=1` | `action == XF_ACT_REDUCE_STEP` |

**对照数字**：基线 `failed=0` ⇒ 九处变异后 `failed = 1, 2, 2, 6, 1, 5, 1, 1, 1`（**九处全部变红，无一漏网**）。

> **M7 的来历（诚实留痕）**：第一轮变异时 M7（容差倍数）**没有变红** ⇒ 说明单测**没钉住**这个阈值 ⇒ 补了一条「残差为容差 10 倍 ⇒ 不算『只差一点点』」的断言 ⇒ 重跑后 M7 变红。**这正是反向自证的价值**：它抓的是**测试自身的漏洞**。

---

## 6. 确定性、纪律与零分配自检

### 6.1 确定性

| 检查 | 实测 |
|---|---|
| 同进程两次调用（动作 / 提示 / 文本） | 逐字节相同（`memcmp` 断言在单测里，`CaseDeterminism`） |
| **跨进程**两次运行 | **stdout 逐字节相同**：`len=128 vs 128`，`True` |
| 时间戳 / 随机 / 哈希序 | **无**：实现里没有时间函数、没有 RNG、没有无序容器；归约一律**按下标升序串行折叠**（域计数用 8 元定长数组扫描，`ComputeFacts`） |
| locale | **无**：数值格式化是手写整数/定点转换（见 §6.2），**不用 `snprintf`** ⇒ 不受 `LC_NUMERIC` 影响 |

### 6.2 为什么不用 `snprintf`（项目既有纪律，不是个人偏好）

* `01 篇 §11.3`：「内核核心禁用 C 风格变参（`...`）；诊断格式化走 `XfDiag_FillText`（唯一豁免）」⇒ **必须不**。
* 既有先例 `src/Core/Service/Handle.cpp:15-19` 明写：「**诊断文本用固定 32 字节缓冲而非 snprintf** … snprintf 是 XF 明确禁入诊断路径的变参入口 … **手写十进制转换**保证它在任何环境下都能工作，且**无 locale 依赖**（locale 会让同样的句柄在不同进程里打出不同文本，破坏日志的可比对性——这是『确定性』在日志层的延伸）」。
* 本实现照此办理：十进制（`PutU64`/`PutI64`）与科学计数（`PutSci`，3 位有效数字，形如 `8.31e-3`）**全部手写**；归一化每步一次舍入 ⇒ 累计相对误差 ≲ 4e-14（远小于 3 位有效数字的判定裕度）。

### 6.3 其它纪律

| 纪律 | 落实 |
|---|---|
| 零第三方依赖 | 只用标准头 `<cmath>` `<cstdint>` `<cstring>`（均在 lint L001 白名单内） |
| 禁异常 / 禁 RTTI | 无 `throw`/`try`/`catch`/`dynamic_cast`/`typeid`（lint L005 覆盖） |
| 禁裸 `new`/`delete`/`malloc`/`free` | **零分配**：全部工作面是调用方缓冲 + 栈上定长数组（lint L004 覆盖） |
| 无 RTTI / 无可变静态状态 | 无文件作用域静态可变状态（lint L013 覆盖） |
| 严格告警集 | 用 `compile_commands.json` 里 `src/Solver/Fault/Fault.cpp` 的**同一套旗串**编译 ⇒ **零告警通过**（`-Werror` 在内） |
| 公共面零变化 | `include/**` **未改** ⇒ ABI 快照 2536 条**零漂移** |

---

## 7. 关键实现取舍（供评审复核）

1. **规则表 vs if-else**：表驱动（头注明写「规则表可被测试穷举，if-else 链不能」）⇒ `kRules[]` 是数据、顺序即规则号、命中即返回。
2. **`FaultText` 打印的动作取自规则表**（不是 `fault->action` 字段）⇒ 与 `XfSolver_NextAction` 的输出**必然一致**（G9 记录了该字段语义未定义的敞口）。
3. **失败即保持出参原值**：`XfSolver_NextAction` 的所有 `XF_BAD_PARAM` 路径**不写** `*action`、**不写** `hint`；`XfSolver_FaultText` 的所有失败路径**不写** `buf`。
4. **契约校验**：`structSize` 必须 `== sizeof(XfConvergeFault)`、`code`/`contactMode` 必须在枚举范围内、`dominantDofNums ∈ [0, 8]` ⇒ 越界一律 `XF_BAD_PARAM`（与 `src/Solver/Fault/Fault.cpp` 的槽校验同族纪律）。
5. **`hint` 自行按 `XF_DIAG_TEXT_MAX` 封顶**：调用方签名不带容量 ⇒ 实现先写栈上 96 字节缓冲再拷入（G12）。

---

## 8. 给负责人的接线指引（本项**未改**任何 CMake 文件）

```cmake
# ① src/CMakeLists.txt：xf_solver 的 SOURCES 增加一行
xf_add_library(xf_solver SOURCES
    ...
    Solver/Convergence/Stub.cpp
    Solver/Convergence/Convergence.cpp      # ← 新增（真实实现）
    ...)
```
```cmake
# ② tests/CMakeLists.txt：注册单测（照 unit_solver_fault 的写法）
add_executable(xf_tests_solver_convergence Unit/Solver/TestConvergence.cpp)
target_link_libraries(xf_tests_solver_convergence PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_convergence PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_convergence CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_convergence COMMAND xf_tests_solver_convergence)
set_tests_properties(unit_solver_convergence PROPERTIES TIMEOUT 120)
```

**③ 顺序很重要**：接线后**必须重跑生成器**，否则 `src/Solver/Convergence/Stub.cpp` 里那两个桩会与真实实现**重复定义**：

```bash
python3 tools/gen_stub.py --root .      # 自动摘掉这两个桩（实测：真实实现 191→193、桩 270→268）
```

副本实测（§3.1）：该顺序下 `cmake --build` 与 `ctest --preset dev` **39/39 全绿**。

**④ 建议的台账动作**：`queue.json` 的 `SOLVER-FAULT-PURE` 可转 `done`（本项的验收命令已全部实跑，见 §3）；`XfSolver_AskFault` 仍属 `L8-CTX-SOURCE-DESIGN`（登记 A），**不要**在本项里补它。

---

## 9. 假设与遗留风险

1. **假设**：09 篇 §7.4 的 15 条规则表是**当前**的契约基线；若负责人后续修订该表（补 `ARCLEN`/`ITER_LIMIT` 等专属规则），实现只需改 `kRules[]` 一张表 ⇒ 单测的覆盖表会立刻指出哪些类别需要补断言。
2. **风险（高）**：§4.2 的 5 条代理（尤其 **G7 规则 14 总会命中**、**G5 规则 8 的第二分支不可达**）会让建议动作在部分真实故障上**偏保守**。若要消掉这些偏差，须扩诊断上下文 ⇒ 属公共面变更 ⇒ **归负责人裁定**。
3. **风险（中）**：`FaultText` 的失败矩阵（G8）在公共头修好之前，**任何按「返回码判失败」的调用方都会误读**（把 0 当成功）。本项的处置（返回 0 + 不写出参）已写进报告，但**调用方契约仍需负责人补齐**。
4. **风险（低）**：`XfSolver_FaultText` 的数值格式是**3 位有效数字**的手写科学计数；若将来要求更高精度或固定小数位，格式层需重做（不影响判据层）。
5. **环境依赖**：全部验证在 WSL Ubuntu-26.04 + GCC 15.2.0 完成；**Windows 侧无 `python3`**，门禁只能在该环境跑。
6. **并行写者**：成稿期间工作区有 32 个公共头被他人并发修改（其中 `include/XF/Solver/Convergence.h` 的改动为**纯注释**：失败矩阵块的码列整表归一为全名，ABI 不变）⇒ 本报告的行号以成稿时刻为准。
