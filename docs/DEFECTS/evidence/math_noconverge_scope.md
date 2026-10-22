# `XF_MATH_NO_CONVERGE` 口径归属核查（**只查不改**）

> **快照**：2026-10-20 11:07–11:20 (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；HEAD = `bf17ec3`。
> **⚠ 工作区有并行写者**：成稿时 `git status --porcelain` = `M include/XF/Elem/ElemKernel.h`、`M include/XF/Elem/Eval.h`、`?? tools/prose_matrix_check.py` ⇒ **本报告行号以成稿时刻为准**，他人改稿后可能漂移。
> **复现命令**（WSL，唯一可用工具链；Windows 侧无 `rg`/`python3`）：
> ```bash
> cd /mnt/e/MiniMax/XF
> grep -rn "XF_MATH_NO_CONVERGE" . --exclude-dir=.git --exclude-dir=build   # → 51 行
> grep -rho "XF_MATH_NO_CONVERGE" . --exclude-dir=.git --exclude-dir=build | wc -l  # → 58 处
> ```
> ⚠ **readScope 偏差声明**：brief 指向的 `include/XF/Core/Converge.h` **不存在**；`XfConvergeFault` 的真实定义在 `include/XF/Solver/Convergence.h`。为回答 Q2（实现是否真返）与 Q3（谁在填 fault），本报告另只读了 `src/Solver/{Convergence,Coupled}/Stub.cpp`、`src/Math/Tensor/Tensor.cpp`、`src/Math/Quadrature/Quadrature.cpp`、`src/Core/Service/Status.cpp` 五处（均只读，未改）。散文中不在 readScope 的文件（`03 篇`/`04 篇`/`Math/Tensor.h`/`Math/Quadrature.h`/`Post/Result.h`/`Solver/Optimization.h`）**仅据全局搜命中行**引用，已逐条标注。

---

## 0. 五问结论（各一句）

1. **承诺面**：**6 处** `@return` 明文承诺 `XF_MATH_NO_CONVERGE`，全部在 **L8 Solver 层**（`Fatigue.h:165` 1 处、`Fluid.h:187` 1 处、`Coupled.h:124/168/198/213` 4 处）；L1 Math 层的承诺（`Math/Tensor.h:164`、`Math/Quadrature.h:127`）与总纲不冲突。
2. **实现面**：**真会返的只有 2 个 L1 入口**（`XfEigen_Symmetric3`、`XfQuad_SimpsonAdaptive`）；**6 处 L8 承诺全部「承诺了但实现不返」**（`src/Solver/**` 全域 `XF_MATH_NO_CONVERGE` **0 命中**，实现是恒返 `XF_NOT_IMPLEMENTED` 的桩）⇒ **散文超前于实现**。
3. **是否重叠**：**当前不重叠**（两条通道都还没上线：`XfSolver_AskFault` 本身还是桩，`src/Solver/Convergence/Convergence.cpp:595`），**但散文已排好队**——L8 一旦按散文实现，「本层迭代不收敛」会既走 outcome+fault 又以状态码返回 ⇒ 同一处不收敛**两条通道都报**；且 `Fluid.h` / `Optimization.h` **同一文件内**已存在显式矛盾。
4. **先例口径**：`Solver/Fluid.h:218` 那个先例是**「矩阵行写法」的先例，不是「语义合规」的先例**——同文件 `Fluid.h:226-227` 的通用纪律恰恰写着「不收敛**不是状态码**」；同层的**正面**先例是 `Transient.h:117-118`（「数值失败不走状态码」）与 `Nonlinear.h`（全程不承诺该码）。
5. **可选口径**：给 **甲（撤 L8 承诺改走 fault）/ 乙（补分层限定，承认 MATH 段为例外）/ 丙（启用 `XF_SOLVER_NO_CONVERGE` 改制度）** 三个，各附代价与波及面；**首选是「乙 + 甲」组合**（理由见 §5.4，**以负责人裁定为准**）。

## 1. 承诺面：哪些 `@return` 明文承诺了 `XF_MATH_NO_CONVERGE`

**判定口径**：只有 `@return` 算承诺；`@note`/`@warning`/失败矩阵块**单列**为「非承诺」。

### 1.1 L8 Solver 层（本次张力的全部来源）

| 文件:行 | 入口 | 原文摘录 | 判定 |
|---|---|---|---|
| `include/XF/Solver/Fatigue.h:164-165` | `XfFatigue_Life` | `@return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 result；曲线未注册返回 XF_NOT_IMPLEMENTED（MILD）；评估不收敛返回 XF_MATH_NO_CONVERGE。` | **承诺** |
| `include/XF/Solver/Fluid.h:186-187` | `XfFluid_Solve` | `@return XF_OK；参数非法返回 XF_BAD_PARAM；外迭代超限返回 XF_MATH_NO_CONVERGE（**数值失败：可诊断的结果，不是崩溃**）。` | **承诺** |
| `include/XF/Solver/Coupled.h:124` | `XfBlockSolveFn`（**回调 typedef**，非内核入口） | `@return XF_OK；子问题不收敛返回 XF_MATH_NO_CONVERGE（**原样透传**）。` | **承诺（回调契约）** |
| `include/XF/Solver/Coupled.h:167-168` | `XfOverset_Create` | `@return …；插值搜索失败返回 XF_MATH_NO_CONVERGE。` | **承诺** |
| `include/XF/Solver/Coupled.h:197-198` | `XfCosi_Exchange` | `@return …；外部模型不收敛返回 XF_MATH_NO_CONVERGE（**原样透传，让上层决定是否切步**）。` | **承诺** |
| `include/XF/Solver/Coupled.h:212-213` | `XfCoupled_Solve` | `@return …；场间耦合不收敛返回 XF_MATH_NO_CONVERGE；块矩阵非奇异失败返回 XF_LINALG_SINGULAR。` | **承诺** |

### 1.2 L1 Math 层与其它层（**超出 readScope，仅据全局搜命中行**）

| 文件:行 | 入口 | 判定 |
|---|---|---|
| `include/XF/Math/Tensor.h:164` | `XfEigen_Symmetric3`（QL 迭代超上限返回该码且不写出参） | **承诺**（L1，与总纲不冲突） |
| `include/XF/Math/Quadrature.h:127` | 自适应积分触顶返回该码且不写出参 | **承诺**（L1） |
| `include/XF/Solver/Optimization.h:147` | `XfOpt_Solve`（无可行解） | **承诺**（L8，越界面同 Fluid） |
| `include/XF/Post/Result.h:177` | `XfResult_AskExtreme` | **承诺**（L12 post，超出 readScope） |

### 1.3 **非承诺**（`@note`/`@warning`/矩阵块）

- `include/XF/Solver/Fatigue.h:222` — 失败矩阵行；**且该矩阵的码列口径自陈于 `Fatigue.h:228-231`**：「**码列口径** = 本头各入口 `@return` 散文**明文承诺**的失败码」⇒ **矩阵行 222 是从 `@return` 散文派生的产物，不是独立承诺**（这正是裁定 160 ⑥「矩阵照散文列」的机制）。
- `include/XF/Solver/Fatigue.h:237-238` — 矩阵块「共同纪律」里的解释条：「`XF_MATH_NO_CONVERGE` = 寿命评估**不收敛**（`XfFatigue_Life`）—— 数值结果，不是内核失败」⇒ **非承诺**，但**自陈该码表达的是「数值结果」**（与 `Status.h:24-30` 冲突，见 §3）。
- `include/XF/Solver/Fluid.h:218`、`Solver/Optimization.h:220`、`Post/Result.h:203`、`Math/Tensor.h:260` — 同类矩阵行，**派生**；`include/XF/Solver/Coupled.h` **没有失败矩阵块**（文件在 `:249-253` 直接收尾；旁证 `tools/failmatrix.py:292`、`g14_warning_ledger.md:147`）。

## 2. 实现面：哪些实现真的会返回它

### 2.1 **真会返**（2 个入口，**全在 L1 Math 层**）

| 文件:行 | 所属入口 | 触发条件 |
|---|---|---|
| `src/Math/Tensor/Tensor.cpp:225` | `tridiagQL`（内部函数，起于 `Tensor.cpp:109`），由 `XfEigen_Symmetric3`（`Tensor.cpp:555`）调用 | 对称三对角 QL 特征分解中 `iter > 64`（判据在 `Tensor.cpp:224`）⇒ **迭代上限触顶** |
| `src/Math/Tensor/Tensor.cpp:594` | `XfEigen_Symmetric3` | 原样透传上行的 `st`（即 `tridiagQL` 的 `XF_MATH_NO_CONVERGE`）；注释「不写出参」 |
| `src/Math/Quadrature/Quadrature.cpp:432` | `XfQuad_SimpsonAdaptive`（起于 `Quadrature.cpp:401`） | `adaptiveRecurse` 返回 false（`:431`）⇒ **自适应细分深度/次数触顶**；注释「合法数值结果，不写出参」 |

⇒ 与 `txt/XF/03_数学与数值内核设计.md:41`（P4，超 readScope，据全局搜命中行）一致：「**L1** 只把"算不动"表达为 `XF_MATH_SINGULAR` / `XF_MATH_NO_CONVERGE` / `XF_MATH_DOMAIN` 三个粗粒度码」。

### 2.2 **承诺了但实现不返**（散文超前于实现）

| 文件:行 | 入口 | 实际返回 |
|---|---|---|
| `src/Solver/Fatigue/Fatigue.cpp:743`（`XfFatigue_Life` ⚠ **rev3 起已是真实现** ⇒ 本条「桩」结论**已过期**，见 `DOC-LINE-REF-STALE`） | `XfFatigue_Life` | 恒 `XF_NOT_IMPLEMENTED`（桩不变量见 `src/Solver/Fatigue/Stub.cpp:25`；生成器 `tools/gen_stub.py`，`src/Solver/Fatigue/Stub.cpp:33` 哨兵行） |
| `src/Solver/Fluid/Fluid.cpp:486`（`XfFluid_Solve` ⚠ **rev3 起已是真实现** ⇒ 本条「桩」结论**已过期**，见 `DOC-LINE-REF-STALE`；`return XF_NOT_IMPLEMENTED` 在 `:507`） | `XfFluid_Solve` | 恒 `XF_NOT_IMPLEMENTED`（`src/Solver/Fluid/Fluid.cpp:507` 族态未注册分支） |
| `src/Solver/Coupled/Stub.cpp:58-61` / `:70-73` / `:76-79` | `XfOverset_Create` / `XfCosi_Exchange` / `XfCoupled_Solve` | 恒 `XF_NOT_IMPLEMENTED`（全文件 8 个入口皆桩） |

⇒ **全局搜在 `src/Solver/**` 下 0 命中** ⇒ Solver 层至今**没有任何实现**返过 `XF_MATH_NO_CONVERGE`；且收敛报告通道本身也还是桩 —— `src/Solver/Convergence/Convergence.cpp:595` 的 `XfSolver_AskFault` 恒返 `XF_NOT_IMPLEMENTED`、`fault` 出参**从不写** ⇒ **fault 通道尚未落地**。

## 3. 与 `XfConvergeFault` 收敛报告通道是否冲突

### 3.1 规则出处

- `include/XF/Core/Status.h:24-30`（文件头「与『数值失败』严格分离」）：求解不收敛**不**作状态码表达，走 `XfStepOutcome` + 结构化 `XfConvergeFault`（Solver 层）；状态码只表达「内核没把活干完」。
- `include/XF/Core/Status.h:215-216`：`XF_SOLVER_NO_CONVERGE` = 迭代达上限仍未满足准则（数值结果，非内核失败），细节走 `XfConvergeFault`，**不入状态码**（`00 篇 §1.1`）。
- `txt/XF/00_总纲与架构设计.md:45-48`：类别「**算出来了，但不满足准则**」→ `XfStepOutcome` + `XfConvergeFault`，严重级「非错误，是**结果**」；`:39-41` 说明动机：「把不收敛塞进状态码后，调用方无法区分"减小步长重试即可"与"模型非法"」。
- `txt/XF/09_非线性与线性求解设计.md:1376`（ADR-2）：「`XfStepOutcome` + `XfConvergeFault` 承载不收敛；状态码不承载」——**否决"不收敛用错误码"**。
- `txt/XF/09_非线性与线性求解设计.md:1222-1224`：步驱动 5 个合法终止出口「**没有任何一个路径会"以错误表示不收敛"**」。
- **谁在填 fault**：步驱动器 `XfSolver_RunStep`（`09 篇:1240`）在切割链耗尽时调 `xfSolver_BuildFault(ctx, &res->fault)`（`09 篇:1291-1294`），并**同时**发一条诊断事件 `xfDiag_Report(..., XF_SOLVER_CUTBACK_EXHAUSTED, ...)`（`09 篇:1295-1297`）⇒ **产出 fault 的是步驱动器，经 `XfSolver_AskFault`（`include/XF/Solver/Convergence.h:157`）取回**。注意 `XfSolver_RunStep` 返回的是 `XfStepOutcome` 而**非** `XfStatus` ⇒ 该处不产生状态码。

### 3.2 分层判据（关键，裁定时别混为一谈）

- **L1 Math 层**用 `XF_MATH_NO_CONVERGE` = 「算不动」的粗粒度码（`03 篇:41`，超 readScope、据命中行），并规定「**上层**（接触/本构）把它转成自己的结构化结果」（`03 篇:711`，同）⇒ **L1 用它是被总纲认可的**。
- **L8 Solver 层**的「本层迭代达上限」（`XfFatigue_Life` / `XfFluid_Solve` / `XfCoupled_Solve`）**正是 `XfConvergeFault` 通道要承载的东西** ⇒ **用 MATH 段状态码表达它 = 越层**。

### 3.3 是否真的重叠？分三层回答

1. **当前（实现面）不重叠**：两条通道都还没上线（§2.2）⇒ 今日没有任何一处数值不收敛会同时报两遍。
2. **散文层面已排好队（潜在重叠）**：一旦 L8 三处按散文实现，「本层迭代不收敛」会**既**走 outcome+fault（`Fatigue.h:237-238` 自陈该码「是数值结果」）**又**以状态码返回 ⇒ **同一处数值不收敛两条通道都报**。
3. **文件内已存在显式矛盾（非推测）**：`Fluid.h:226-227`（共同纪律「不收敛**不是状态码**」）←→ 同文件 `:186-187` 承诺、`:218` 列码 ⇒ **同一文件自相矛盾**；`Optimization.h:231` vs `:147`/`:220`（超 readScope，据命中行）同型；`Fatigue.h` 的共同纪律（`:227-243`）**没有**那条通用纪律（改写成解释条 `:237-238`）⇒ 文件内自洽但**与 `Status.h:24-30` / `00 篇 §1.1` 矛盾**。
4. **严重级佐证**：`XF_MATH_NO_CONVERGE` 未在 `Status.cpp:158-176` 的逐码登记表中特判 ⇒ 落 `default` ⇒ **SERIOUS**（`:173-177`「操作失败、内核状态完好、可重试」）；而 `00 篇:47` 说 SERIOUS 状态码「多数应视为编程或数据错误」⇒ 用它表达「数值结果」会把调用方推向 `00 篇:39-41` 明确要消除的那条错误路径。

### 3.4 结论

**不是「两条口径各自成立」，而是分层判据被 L8 头越界使用。** `XF_MATH_NO_CONVERGE` 在 **L1 Math 层**的用法（Tensor/Quadrature）与总纲不冲突；冲突**来自 L8 Solver 头的承诺**（readScope 内 6 处：Fatigue 1 + Fluid 1 + Coupled 4；readScope 外另有 `Solver/Optimization.h:147`）。真正缺的不是「第三条通道」，而是 **`00 篇 §1.1` 的分层限定**（它只约束 L8 求解步，没写 L1 怎么办）。

## 4. 先例口径

### 4.1 `Solver/Fluid.h` 那处（含上下文）

- `include/XF/Solver/Fluid.h:186-187`（`XfFluid_Solve` 的 `@return`）：「…外迭代超限返回 XF_MATH_NO_CONVERGE（**数值失败：可诊断的结果，不是崩溃**）。」
- `include/XF/Solver/Fluid.h:218`（失败矩阵行）：`XfFluid_Solve  XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_NO_CONVERGE 保持原值`
- `include/XF/Solver/Fluid.h:226-227`（**同文件**共同纪律）：「数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome + XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。」
- `include/XF/Solver/Fluid.h:190`（`@warning`，**非承诺**）：「外迭代不收敛时返回的是合法状态而不是伪成功；调用方必须检查。」
- ⇒ **该先例是「自相矛盾」的先例**（同文件 `:186-187`/`:218` 与 `:226-227` 对撞）。`docs/DEFECTS/evidence/g14_b_class_plan.md:243` 称其为「已有先例」，指的是**矩阵行列码写法**的先例，不是语义先例。

### 4.2 `Solver/` 下其它头

| 头 | 承诺该码？ | 收敛报告通道 | 判定 |
|---|---|---|---|
| `include/XF/Solver/Nonlinear.h` | **无**（该文件 0 命中；`@return` 仅 BAD_PARAM/NOT_IMPLEMENTED：`:153`、`:167`；矩阵块 `:180-186` 不列） | **有**：`:172` `@see XfConvergeFaultCode`、`:170-171` `@warning` 提到 `XF_CONV_F_SNAPBACK` 切步重试；`:192-193` 通用纪律 | **正面先例** |
| `include/XF/Solver/Transient.h` | **无**（0 命中） | **有**：`:117-118` `@return` 明写「时间步降到下限仍不收敛时返回 XF_OK 并在 `stepInfo` 中给出失败计数（**数值失败不走状态码**）」；`:135` `@see XfStepOutcome` | **正面先例**（L8 层已有"不走状态码"的成例，不需新造机制） |
| `include/XF/Solver/Coupled.h` | **有 4 处**（`:124/168/198/213`） | **无**（无矩阵块；无 `XfConvergeFault` 引用） | **反面 + 无出口** |
| `include/XF/Solver/Fatigue.h` | **有 1 处**（`:165`） | **无**（无 `XfConvergeFault` 引用；`:237-238` 解释条反而自陈该码是「数值结果」） | **反面** |
| `include/XF/Math/Value.h`（L1，模块行 `:5`） | **无**（0 命中） | 无 | 无涉 |
| 通用纪律句分布 | — | — | 在 `Analysis.h:238`、`Explicit.h:183`、`Convergence.h:201`、`Nonlinear.h:192`、`Spectral.h:188`、`Fluid.h:226`、`Optimization.h:231`、`Heat.h:175`；**缺席** `Fatigue.h`、`Coupled.h`（`Transient.h` 用 `:117-118` 的另一种写法表达了同一纪律） |

## 5. 可选口径（**只给代价与波及面，不拍板**）

### 5.1 甲：撤掉 L8 的 `XF_MATH_NO_CONVERGE` 承诺，改走 `XfConvergeFault` 通道

- **波及头（6 处承诺 → 0）**：`Fatigue.h:165`（连带派生矩阵行 `:222`、解释条 `:237-238`）、`Fluid.h:187`（连带 `:218`）、`Coupled.h:124/168/198/213`；**散文侧 `00 篇 §1.1` / `09 篇 §7` 均不需改**（其语义与甲一致）。
- **波及测试/工具**：`tests/Unit/TestCore.cpp:92` 是**码表**测试（码 → 段/序号），**不受影响**（码不删，只是不再被承诺）；`tools/failmatrix.py` 校验矩阵块与散文一致性 ⇒ 散文改而矩阵不改 ⇒ **门禁会红**（矩阵块须同步改）。
- **代价（实质工作量）**：`XfSolver_AskFault(void* analysis, ...)`（`Convergence.h:157`）绑定 **Analysis 句柄**，而疲劳/流体/耦合各自的 ctx 是**层内上下文** ⇒ **L8 各层目前没有现成的 fault 出口**，需先定「fault 如何覆盖非 Analysis 层的层上下文」这一独立设计项。
- **反向风险**：直接撤承诺而不给替代出口 ⇒ 落地时只能返 `XF_OK`（伪成功），或临时发明新码（等于换码，问题未解）。

### 5.2 乙：划出例外（L1 MATH 段允许「算不动」作状态码，L8 SOLVER 段仍制度性留空）

- **波及头**：**零散文改动**（现状即乙的形态）。
- **波及总纲**：需在 `00 篇 §1.1`（或 `Status.h:24-30` 头注）**补一句分层限定**：「本条只约束 **L8 求解步**的不收敛；L1 数学原语的『算不动』由 MATH 段三码表达」—— 事实是 `03 篇:41` **已经这么写了**（`03 篇` 不在 readScope，据全局搜命中行），缺的只是 `00 篇 §1.1` 的同一句 ⇒ **口径缺口在 `00 篇 §1.1`，不在 `09 篇 §7`**。
- **波及测试/工具**：`tests/Unit/TestCore.cpp:92` 不受影响；`tools/failmatrix.py` 不受影响。
- **代价**：**不解决 L8 越界**（Fatigue/Fluid/Coupled 仍在 L8 用 MATH 码表达「本层迭代不收敛」）⇒ 宜与甲**组合**使用。
- **反向风险**：`09 篇:1376`（ADR-2）明写「否决"不收敛用错误码"」；乙若只补 `00 篇 §1.1` 而不动 ADR-2 ⇒ 总纲内部仍留两处相向表述 ⇒ 建议同步在 ADR-2 补「L1 除外」。

### 5.3 丙：启用已预留的 `XF_SOLVER_NO_CONVERGE`（把「不收敛」从 MATH 段搬到 SOLVER 段）

- **形态**：该码已存在且**制度性留空**（`Status.h:215-216`；台账 `docs/DEFECTS/evidence/g14_warning_ledger.md:143` 记为 W002-38 / `G14-C-RESERVED`，注明「制度变更（`00 篇 §1.1` / `09 篇 §7` 改口径）才可能启用」）。
- **波及**：6 处 L8 承诺改码名 + 矩阵同步 + `src/Core/Service/Status.cpp` 文本映射需另加（现 `:193` 只是 MATH 码的映射）+ ABI 台账（`docs/ABI/`）登记。
- **代价**：最大（动制度 + 动 ABI 面）。
- **反向风险**：与 `09 篇:1376`（ADR-2）、`Status.h:215-216` 的「**不入状态码**」**直接冲突**；且 §3.4 第 4 点表明即便换码，**SERIOUS 严重级仍会把「数值结果」推成「编程/数据错误」** ⇒ 代价与收益比最差。

### 5.4 首选建议（**供负责人裁定，不代替裁定**）

**乙 + 甲 的组合**：先在 `00 篇 §1.1` / `Status.h` 头注**补上分层限定**（L1 MATH 段三码 =「算不动」；L8 求解步的不收敛 = outcome + fault），再把 L8 的 6 处承诺**撤到 fault 通道**。理由：

1. `03 篇:41` **已有**分层限定 ⇒ 补 `00 篇 §1.1` 是**对齐既有口径**，不是新造制度（成本最低、争议最小）。
2. L8 的 6 处承诺是**唯一真正越界**的点，且**尚无实现**（`src/Solver/**` 0 命中）⇒ 现在撤的**改造成本最低**。
3. 撤承诺的真实成本不在注释，而在「**fault 通道如何覆盖非 Analysis 层的层上下文**」⇒ 这是一个**独立设计项**，宜与口径裁定**分开排期**（先裁口径，再做设计项）。
4. ⚠ 本建议**不涉及**「让门禁安静」；门禁（`tools/failmatrix.py` / `tools/plancheck.py`）只是口径落地后的**校验手段**，不是裁决依据。

---

## 6. **未能确定**（不猜）

1. **`XF_MATH_NO_CONVERGE` 的登记严重级**：`Status.h:120` 只有语义注释、无严重级标注；`Status.cpp:158-176` 的逐码登记表未特判 ⇒ 实际为 `default` ⇒ SERIOUS。`04 篇:1091` 记为 SERIOUS（`04 篇` 不在 readScope，仅据命中行）⇒ **未能确定**它是否曾被显式登记过。
2. **L8 头承诺它是「设计意图」还是「沿袭笔误」**：散文与矩阵一致、且 D-10 裁定 160 ⑥ 已认账（`docs/DEFECTS/D-10-dense-rulings.md:1067-1074`）⇒ 无从区分 ⇒ **未能确定**，须负责人裁定。
3. **`Fatigue/Fluid/Coupled` 的 ctx 与 `XfSolver_AskFault(void* analysis, ...)` 的关系**：`include/XF/Solver/Analysis.h` 不在 readScope ⇒ **未能确定**。
4. **`Post/Result.h` / `Math/Tensor.h` / `Math/Quadrature.h` / `Solver/Optimization.h` 的 `@return` 原文**：仅据全局搜命中行判为「承诺」，**未逐行核对上下文**（超 readScope）。
5. **`00 篇 §1.1` 是否有分层限定**：已读 `00 篇:20-94`（§1.1 全段在 `:29-57`）⇒ **未见**分层限定；`00 篇` 其余章节未通读。

---

## 附录 A：全局搜 `XF_MATH_NO_CONVERGE` 命中清单（**51 行 / 58 处 / 20 文件**）

复现命令见文件头。readScope 内 0 命中的文件：`Solver/Nonlinear.h`、`Solver/Transient.h`、`Math/Value.h`、`src/Solver/Fatigue/Stub.cpp`、`src/Solver/Fluid/Stub.cpp`。

| 文件 | 命中行 | readScope | 本报告覆盖 |
|---|---|---|---|
| `docs/BACKLOG/queue.json` | 3（`:2407`、`:2431`、`:2432`） | 外 | 任务来源（非事实） |
| `docs/DEFECTS/D-10-dense-rulings.md` | 2（`:1068`、`:1072`） | **内** | 裁定 160 ⑥ 背景 |
| `docs/DEFECTS/evidence/g14_b_class_plan.md` | 1（`:243`） | 外 | §4.1 |
| `docs/DEFECTS/evidence/g14_warning_ledger.md` | 9 | 外 | §1.3 / §3 / §5.3（`:143` W002-38、`:147` W002-42） |
| `include/XF/Core/Status.h` | 1（`:120`） | **内** | 码定义、§3.1 |
| `include/XF/Math/Quadrature.h` | 1（`:127`） | 外 | §1.2 |
| `include/XF/Math/Tensor.h` | 2（`:164`、`:260`） | 外 | §1.2 / §1.3 |
| `include/XF/Post/Result.h` | 2（`:177`、`:203`） | 外 | §1.2 / §1.3 |
| `include/XF/Solver/Coupled.h` | 4（`:124`、`:168`、`:198`、`:213`） | **内** | §1.1 全覆盖 |
| `include/XF/Solver/Fatigue.h` | 3（`:165`、`:222`、`:237`） | **内** | §1.1 / §1.3 全覆盖 |
| `include/XF/Solver/Fluid.h` | 2（`:187`、`:218`） | **内** | §1.1 / §4.1 全覆盖 |
| `include/XF/Solver/Optimization.h` | 2（`:147`、`:220`） | 外 | §1.2 / §3.3 |
| `src/Core/Service/Status.cpp` | 1（`:193`） | 外 | §3.3 第 4 点 / §6.1 |
| `src/Math/Quadrature/Quadrature.cpp` | 2（`:66`、`:432`） | 外 | §2.1 |
| `src/Math/Tensor/Tensor.cpp` | 3（`:102`、`:225`、`:594`） | 外 | §2.1 |
| `tests/Unit/TestCore.cpp` | 1（`:92`） | 外 | §5.1 / §5.2（码表测试，不受影响） |
| `tools/failmatrix.py` | 1（`:292`） | 外 | §1.3 / §4.2 |
| `tools/snapshot/SnapshotMain.cpp` | 1（`:56`） | 外 | 未展开（快照工具的码枚举） |
| `txt/XF/03_数学与数值内核设计.md` | 8 | 外 | §2.1 / §3.2 / §5.2（据命中行） |
| `txt/XF/04_线性代数与稀疏求解设计.md` | 2 | 外 | §6.1（据命中行） |

> ⚠ 行号差异提示：harness 内置 `grep` 工具对 `docs/BACKLOG/queue.json` 报的行号（2409/2433/2434）比 WSL `grep`（2407/2431/2432）**偏移 2 行**；本报告**一律采用 WSL `grep` 行号**（与上述复现命令一致）。
