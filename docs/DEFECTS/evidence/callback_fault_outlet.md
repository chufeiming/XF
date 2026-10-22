# 耦合族回调边界的 fault 出口 —— 方案对比报告（`SOLVER-FAULT-CALLBACK`）

> **本项只出报告，不改任何源文件、头文件、测试、CMake、队列与裁定文档；不代裁。**
> 取证基线：仓库 `/mnt/e/MiniMax/XF`，提交 `a086d4e`（工作树干净，`git status --porcelain` 为空）。
> 命令全部在 WSL `Ubuntu-26.04` 下执行；一次性测量脚本落 `build/cbfault_survey.sh` /
> `build/cbfault_abi_probe.py` / `build/cbfault_prose_probe.py`（`build/` 已在 `.gitignore` ⇒ 不进版本库）。
> 本报告的唯一交付物是本文件。

---

## 0. 结论速览（各一句）

1. **回调边界的现状一句话结论**：`include/XF/Solver/Coupled.h` 全文**只有一个**函数指针 typedef —— `XfBlockSolveFn`（`typedef int32_t (*XfBlockSolveFn)(void* ctx, XfField* fields, XfField* out);`）；它由 `XfCoupled_Solve` 消费，而 `XfCoupled_Solve` 的实现（`src/Solver/Coupled/Stub.cpp`）是生成桩且写了 `(void)solve;` ⇒ **今天回调的返回值没有任何消费方**；喂它的人也**不存在**（`src/Solver/Analysis/Analysis.cpp` 的 `CallSolveBackend` 对 `XF_STEPKIND_COUPLED` 走「后端未接入」分支，注释明写「COUPLED → `XfCoupled_Solve` 需**子问题回调**与**场**」）。
2. **「回调返回 `int32_t`」承载不了什么**：回调**没有 verdict 出参位置**，且回调的 ctx 是**回调期 ctx**（`Solver/LayerCtx.h` 明文点名排除）⇒ 回调**自己写不了**层内 ctx 的故障槽 ⇒ 子问题不收敛时，宿主/求解层最多拿到**一个整数** ⇒ 拿不到 `XfConvergeFault` ⇒ 走不了 `XfSolver_NextAction` 的 **20 条规则表**（`09 篇 §7.4` rev2）⇒ 诊断降级为「一个码」；**且 `XfConvergeFault` 里没有「是哪个子问题」的字段**（冻结结构体，裁定 164④ 不许改）⇒ 父层代报也标不出子问题身份。
3. **候选路径 4 条**（甲 父层代报 / 乙 新头+新回调 typedef+新入口 / 丙 改返回类型为 `XfStatus` + verdict 出参 / 丁 改用 SOLVER 段预留码 `XF_SOLVER_COUPLE_NOT_CONV`）—— 机制、公共面影响、调用方改动量、风险、可验证判据逐条见 §3，**本报告不代裁**。
4. **必须先裁的决策点 10 条**（D0–D9）见 §4；其中 **D0 是口径张力**（裁定 163①甲「撤 6 处」vs 裁定 73①③「保留段语义码」vs 裁定 78 类甲「删码」），**D6/D7** 是本项实测新发现的**门禁盲区**。
5. **两条实测新发现（与《`l8_fam_write_scope.md》不矛盾，但补上了它没测的两件事）**：
   - ① **`tools/abi.py` 对「返回 `int32_t` 的函数指针 typedef」无牙**：实测保持 `int32_t` 返回、只加 fault 出参 ⇒ ABI 快照**零漂移**（2541 行逐字节相同）；改成 `XfStatus` 返回 ⇒ 快照**多出一行** ⇒ 判红。⇒ 走「保持 `int32_t` + 加出参」的路径**没有 ABI 门禁兜底**。
   - ② **`tools/prose_matrix_check.py` 看不见回调 typedef 的 `@return`**：实测把 `XfBlockSolveFn` 的 `@return` 从 `XF_MATH_NO_CONVERGE` 改成 `XF_LINALG_SINGULAR` ⇒ 发现项 **325 → 325**、对账入口 **281 → 281** 完全不变（`XfBlockSolveFn` 不在工具识别的 429 个入口集合里）⇒ 改回调契约散文**零门禁**。
6. **失败矩阵与散文补正清单**（§6）是**提案**：`Coupled.h` 需**新建**失败矩阵块（今天 `grep -c '入口失败矩阵' = 0`，且无共同纪律段）；行的码集合必须与各自 `@return` 散文**逐条对齐**，否则新建即 PM001/PM002。

---

## 1. 取证方法与基线（命令 + 实测输出摘要）

| 目的 | 命令 | 实测输出摘要 |
|---|---|---|
| 仓库基线 | `git log --oneline -3` / `git status --porcelain` | `a086d4e docs(rulings): 裁定 78（3' 子项② 范围定案…）` / `288850e`（l8 报告交稿）/ `a3ae705`；**工作树干净**（空输出） |
| 回调类型普查 | `bash build/cbfault_survey.sh` §A | `Coupled.h` 内 `typedef …(*…)` **仅 1 条**：`XfBlockSolveFn` |
| 仓内 `int32_t` 回调惯例 | 同上 §B | 全仓 `typedef int32_t (*…)` 共 **41 个 / 13 个头**：`ElemKernel.h` 13 · `MaterialModel.h` 7 · `Runtime/Domain.h` 4 · `Plasticity.h` 3 · `Precond.h` 3 · `Hyperelastic.h` 2 · `Damage.h` 2 · `Backend.h` 2 · `Coupled.h` 1 · `Derived.h` 1 · `Quadrature.h` 1 · `Viscoelastic.h` 1 · `Thread.h` 1 ⇒ **返回 `int32_t` 是仓内回调的既有惯例**，`XfBlockSolveFn` 只是其中之一 |
| 谁引用 / 谁调用 | 同上 §C/§D | `XfBlockSolveFn` 在 `src/` 侧**仅 1 处**：`src/Solver/Coupled/Stub.cpp` 的 `XfCoupled_Solve` 形参；`XfCoupled_Solve` 在 `src/` 侧**无任何调用点**（`Analysis.cpp:488` 只是注释） |
| ABI 门禁的牙口 | `python3 build/cbfault_abi_probe.py` | 基线快照 **2541 行**。变体「保持 `int32_t` + 加 `XfFaultVerdict*` 出参」⇒ **逐字节相同（True）**；变体「保持 `int32_t` + 加 `XfConvergeFault*` 出参」⇒ **True**；变体「返回类型改 `XfStatus`」⇒ **False（多出 1 行 `FN typedef XfStatus (*XfBlockSolveFn)(…)`）**；变体「`XfStatus` + verdict 出参」⇒ **False（同样多 1 行）**。探针副本已删，`docs/ABI/` 未被写入 |
| 散文门禁的牙口 | `python3 build/cbfault_prose_probe.py` | 基线 `analyze()`：`findings 325 / headers 63 / matrix_heads 42 / compared 281 / registry 60`。**把回调 typedef 的 `@return` 承诺换码后，六项统计逐项相同（325/63/42/281/60/2）**；工具识别到的 429 个入口里**不含 `XfBlockSolveFn`**（`False`） |
| 门禁基线（散文↔矩阵） | `python3 tools/prose_matrix_check.py --root .` | 扫 63 个公共头（**42 含块 / 21 无块，本门禁不覆盖**）/ 对账 **281** 个入口 ⇒ **325 处差异（PM001 0、PM002 12、PM003 1、PM004 312）** |
| 门禁基线（实现↔矩阵） | `python3 tools/failmatrix.py --root .` | 63 头 / 状态码登记表 **60 码** / 违规 0、告警 1（W003，`src/Linalg/Sparse/Csr.cpp:1061`）；**已登记** `XF_SOLVER_COUPLE_NOT_CONV`（`include/XF/Core/Status.h:220`）为「段内预留码（SOLVER 5，耦合不收敛）」，登记行原文写明「`Solver/Coupled.h` 无失败矩阵块，散文只复用 `XF_MATH_NO_CONVERGE`」，**消零条件 = 「耦合判据落地且 `Solver/Coupled.h` 把它列进失败矩阵」** |
| 验收门禁 | `python3 tools/lint.py --root .` / `python3 tools/plancheck.py --root .` | `lint: 扫描 186 文件，发现 0 处` / `plancheck: 扫描 169 文件，发现 0 处` |
| 矩阵块粒度实测 | python 扫 42 个含块公共头的矩阵块 | 粗计 **89 行，0 行含 `void` 入口** ⇒ **仓内无 void 入口入矩阵块的先例** |
| 规则表正文 | `txt/XF/09_非线性与线性求解设计.md` §7.4（`:873`） | 「规则表（rev2 · 共 **20 条** · 按序求值，命中即返回）」（`:892`）；表为**唯一设计事实源**，公共头「只引用不复制」 |

⚠ **基线口径说明**：`prose_matrix_check` / `failmatrix` 只扫 `include/**` 的公共头，**不覆盖 `docs/**.md`** ⇒ 本报告本身不影响这两个门禁的读数。

---

## 2. 回调边界的现状普查

### 2.1 `Coupled.h` 里的回调类型：**逐个**列出（只有一条）

| # | 符号 | 定义位置 | 签名 | 稳定性 | 头注承诺 |
|---|---|---|---|---|---|
| 1 | **`XfBlockSolveFn`** | `include/XF/Solver/Coupled.h:128` | `typedef int32_t (*XfBlockSolveFn)(void* ctx, XfField* fields, XfField* out);` | 公共头 `Coupled.h` 的**已发布**契约（ABI 快照以名字形式出现在 `docs/ABI/XF_0.2.0-abi.txt:2077` —— 该 `FN` 行含 `XfBlockSolveFn solve` 形参 ⇒ **名字形式**） | `@param[in] ctx 子问题上下文（由 `XfCoupled_Solve` 传入，**回调期有效**）」；`@return XF_OK；子问题不收敛返回 XF_MATH_NO_CONVERGE（**原样透传**）`；`@note 回调**必须无分配、无异常**，且不得跨调用保存 out 的指针` |

**（`Coupled.h` 内无第二个回调类型）** —— 该头其余 9 个入口全是普通函数声明（`XfOverset_Defaults` / `XfCosi_Defaults` / `XfCoupled_Defaults` / `XfOverset_Create` / `XfCosi_Create` / `XfCosi_Exchange` / `XfCoupled_Solve` / `XfCoupled_AskBlock` / `XfOverset_Destroy` / `XfCosi_Destroy`），另有 6 个结构体/枚举（`XfCouplingKind` / `XfCosiMasterKind` / `XfBlockDesc` / `XfOversetCfg` / `XfCosiCfg` / `XfCoupledConfig`）。

**上下文归属**：`Solver/LayerCtx.h:30` 明文**点名排除**：「`Solver/Coupled.h` 的 `XfBlockSolveFn` **回调期** ctx」**不是**层内上下文；`docs/DEFECTS/evidence/l8_ctx_source_design.md` §6-⑩ 同义（并要求新公共头**点名排除**，不得把两种 ctx 混谈）。
⇒ **事实**：回调的 `ctx` **不能**当层内上下文用 ⇒ `XfSolver_ReportVerdict(ctx, …)` 对它**结构上不成立**（`src/Solver/Fault/Fault.cpp` 的 `SlotOf` 把入参直接当 `XfFaultCtx` 读，首字段尺寸不符即 `XF_BAD_PARAM`）。

### 2.2 定义 / 调用 / 喂它 / 返回值被谁消费 / 怎么判断失败

| 问 | 答（带符号名证据） |
|---|---|
| **谁定义** | `XfBlockSolveFn` 定义于 `include/XF/Solver/Coupled.h`（公共头 · 已发布）。同头无第二回调类型（§2.1 实测）。 |
| **谁调用（谁消费回调）** | 唯一调用点是 `XfCoupled_Solve`（`include/XF/Solver/Coupled.h`，形参 `solve`）。其实现 `src/Solver/Coupled/Stub.cpp` 的 `XfCoupled_Solve` 是 **`tools/gen_stub.py` 生成的桩**（文件头有 `XF_STUB_GENERATED 1` 哨兵）且函数体第一句就是 `(void)ctx; (void)cfg; (void)solve; (void)fields;` ⇒ **回调根本不被调用**。 |
| **谁喂它** | **今天没有人喂**。`src/Solver/Analysis/Analysis.cpp` 的 `CallSolveBackend` 对 `XF_STEPKIND_COUPLED` 落在「本批不接线」分支（`return XF_NOT_IMPLEMENTED;`），注释逐条列明缺口：「COUPLED → `XfCoupled_Solve` 需**子问题回调**与**场**」。⇒ 回调的**生产者**（宿主侧实现）今天也不存在。 |
| **回调的返回值当前被谁消费** | **没有人消费**。`src/` 侧 `XfBlockSolveFn` 只出现 1 次（`Stub.cpp` 的形参）；`src/Solver/**` 返 `NO_CONVERGE` 的实现命中 **0**。⇒ 头注承诺的「原样透传」在实现里**不存在对应代码路径**。 |
| **消费方怎么判断失败** | **尚未存在**。`XfCoupled_Solve` 的 `@return` 承诺是「场间耦合不收敛返回 `XF_MATH_NO_CONVERGE`；块矩阵非奇异失败返回 `XF_LINALG_SINGULAR`」，即**用状态码表达数值失败** ⇒ 与裁定 163① 的分层口径（L8 求解步的不收敛 = outcome + fault，不入状态码）**方向相反**。 |
| **同族另两处「不收敛」承诺** | `XfOverset_Create`（几何/插值搜索失败 ⇒ `XF_MATH_NO_CONVERGE`）· `XfCosi_Exchange`（外部模型不收敛 ⇒ `XF_MATH_NO_CONVERGE`「原样透传，让上层决定是否切步」）⇒ 按裁定 78 类丙，二者**不接 ctx**、**不得**改写成「写 ctx 槽」，须改用各自语义的专属码（**另立裁定**）。 |

**一句话结论**：**回调边界的现状 = 一条已发布的 `int32_t` 回调契约 + 一个恒返 `XF_NOT_IMPLEMENTED` 的桩 + 一个「不接线」的分析层 ⇒ 契约承诺了「原样透传 `XF_MATH_NO_CONVERGE`」，实现里既无回调调用点、也无返回值消费方。**

### 2.3 「回调返回 `int32_t`」承载不了什么（用具体场景说明）

**场景**：弱耦合（`XF_CPL_SEQ_WEAK`，`Coupled.h` 的 `XfCouplingKind` 默认值）的一个增量里，场 0（结构）已收敛、场 1（流体）牛顿迭代打满 ⇒ 子问题回调返回 `XF_MATH_NO_CONVERGE`（`int32_t`）给 `XfCoupled_Solve`。

**缺口 1 —— 没有结构化故障的出口位置**
回调签名里**没有**任何出参能交出 `XfConvergeFault`（`Solver/Convergence.h` 的冻结结构体，裁定 164④ 不许改）⇒ 宿主/求解层拿到的只有「一个整数」。
**缺口 2 —— 回调自己也不能写 ctx 槽**
回调的 `ctx` 是**回调期 ctx**（`LayerCtx.h:30` 点名排除）⇒ `XfSolver_ReportVerdict` 对它不成立 ⇒ **「回调写 ctx」这条路结构上不通**（这是本项与「族侧写 ctx fault 槽」（子项②）**不是同一件事**的根本原因）。
**缺口 3 —— 父层代报只能代报「码」，代报不出「诊断」**
若 `XfCoupled_Solve` 把回调返回码转写进 ctx 槽，它只能填 `XfConvergeFault` 的**部分**字段：`code`（类别）、`iterNums`/`maxIterNums`/`residRatio`/`residTolerance`（若回调肯带）、`contactMode`（若回调肯带）。而 `09 篇 §7.4` 的 **20 条规则**里：

| 规则依赖的字段 | 条数 | 规则号 | 回调只返一个码时 |
|---|---|---|---|
| 只依赖 `code` | **9** | 2、3、8、9、10、14、16、17、20 | 可判（但类别是父层**臆断**的，见缺口 4） |
| 依赖 `contactMode` | **4** | 4、5、6、15 | **不可判** ⇒ 接触类动作（`RELAX_CONTACT`）永不命中 |
| 依赖 `dominantDof[]` 空间分布 | **3** | 1、11、12 | **不可判** ⇒ XF 的招牌诊断维度（规则 11/12 区分「载荷问题」与「接触问题」）完全失效 |
| 依赖 `tryNums` | **1** | 7 | **不可判** |
| 依赖 `iterNums`/`maxIterNums`/残差历史 | **3** | 13、18、19 | **不可判** ⇒ 「只差一点点 ⇒ 放宽容差」「振荡 ⇒ 开线搜索」两类最贵的建议丢失 |

⇒ **推断（由上表推导）**：父层代报最多保住 9/20 条规则，且这 9 条的 `code` 还得靠父层**猜**；⇒ 诊断从「准则级 + 自由度级」降级为「一个码」。
**缺口 4 —— 码 → `XF_CONV_F_*` 类别的映射无诚实来源**
`XF_MATH_NO_CONVERGE` 只说「迭代没收敛」，不说「是力残差 / 接触 / 线搜索 / 弧长 / 切线奇异」⇒ 类别由谁定（族内自判 vs 父层臆断）**没有既有事实**（九族全是桩）。
**缺口 5 —— 没有「是哪个子问题」的字段**
`XfConvergeFault` 的字段清单（`Convergence.h`：`code`/`contactMode`/`action`/`stepId`/`incId`/`tryNums`/`iterNums`/`maxIterNums`/`cutbackCount`/`residRatio`/`residTolerance`/`incSize`/`dominantDof[8]`/`dominantDofNums`/`elementMinJac`/`contactPairNums`/`actionHint`）**没有子问题标识**⇒ 父层代报时**标不出「是场 1 不收敛」**⇒ 多场耦合的诊断定位不了。
**缺口 6 —— 段语义越层**
`XF_MATH_NO_CONVERGE` 是 **MATH 段**（`include/XF/Core/Status.h:120`「迭代不收敛（牛顿/投影/自适应细分）」，L1「算不动」类）；用它在 L8 回调边界表达「子问题不收敛」是**越层**（裁定 163① 分层口径：L8 求解步的不收敛走 outcome + fault，**不入状态码**）。
**缺口 7 —— 回调中途失败时「已提交增量」的记账无处着落**
`XfCoupled_Solve` 的 `fields` 是**就地更新**的（`@param[in] fields 场数组（长度 = cfg->fieldNums；**就地更新**）`），且回调的 `out` **可以与输入同一数组**（`@param[out] out 出参场（长度 = 场数；可与输入同一数组，就地更新）`）⇒ 弱耦合下**场 0 已经写进 `fields`、场 1 失败** ⇒ `fields` 处于**半更新**状态；而 `Coupled.h` **没有任何回滚/记账契约**（无 `out` 之外的出参，无回滚入口）。
⇒ 仓内**有回滚先例**可参照：`include/XF/Material/MaterialModel.h` 的 `XfMatlRollbackFn`（`:236`，其 `@note` 明写「增量被切割时调用。**回滚不完整是『步重启后结果漂移』的头号原因**」）—— 但那是**材料层**的私有机制，耦合层今天没有对应物。

---

## 3. 方案对比（**4 条互斥路径；本报告不代裁**）

> **共同硬约束（对四条全部成立）**：① 零第三方运行时依赖；② 内核禁异常、禁 RTTI、禁裸 `new/delete`（走 `XfMem`/`XfArena`）；③ 确定性优先（禁 RNG、禁哈希序遍历、归约按下标升序串行折叠）；④ **状态码与数值失败严格分离**（数值不收敛不是状态码，走 `XfStepOutcome` + `XfConvergeFault`）；⑤ 裁定 164④：**冻结结构体一律不改**（`XfConvergeFault` / `XfSolverOpts` 不动）⇒ 要扩展就**新建头**（ADR-0016）；⑥ 裁定 78 D8：**不出现第二份诊断事实源**（诊断一律进公共槽 `XfFaultCtx`）。

### 甲：「父层代报」—— 保持 `int32_t` 回调，`XfCoupled_Solve` 代为写 ctx 槽

- **机制**：回调签名与语义**一字不改**；`XfCoupled_Solve` 收到非 `XF_OK` 的回调返回码时，构造一个 `XfConvergeFault`（`code` 由映射表给出，例 `XF_MATH_NO_CONVERGE → XF_CONV_F_ITER_LIMIT`）并调 `XfSolver_ReportVerdict(ctx, outcome, &fault)`。**回调自己不写槽**。
- **公共面影响**：**零新增公共面**（复用 `Solver/Fault.h` 四入口 + `Solver/LayerCtx.h` 的 ctx 槽）；`Coupled.h` 的已发布签名**不动** ⇒ **不触发 ADR-0016**、**不改已冻结头**。
- **调用方改动量**：宿主 **0**（仍调 `XfCoupled_Solve`）；**族内实现** 1 处（`src/Solver/Coupled/`）。
- **风险**：
  - ① **诊断降级**（§2.3 缺口 3）：最多保住 9/20 条规则，接触/自由度级诊断全丢；
  - ② **类别臆断**：父层把「一个码」映射成「一个类别」，是**猜测**（`XF_MATH_NO_CONVERGE` 可能来自力残差、接触、线搜索…）⇒ 可能给宿主**错误建议**（例如误判 `RELAX_CONTACT`）；
  - ③ **标不出是哪个子问题**（缺口 5）；
  - ④ **零拷贝视图的生命周期**：`XfSolver_AskFaultCtx` 返回的是**槽内地址**（`Fault.cpp` 的 `slot->fault`），视图随 ctx（随分析）失效 ⇒ 代报方必须**值拷贝**（`Fault.cpp:111` 的 `slot->fault = *fault;` 已是值拷贝语义）⇒ 此路径**天然无悬垂视图**；
  - ⑤ **线程**：ctx 是 ctx-confined（`Fault.cpp` 头注「同一 ctx 不并发写」）⇒ 代报必须**在 `XfCoupled_Solve` 的调用线程内**完成 ⇒ 回调不得在别的线程异步完成（见 D1/D4）。
- **可验证判据**：① 回调返 `XF_MATH_NO_CONVERGE` ⇒ `XfSolver_AskVerdict(ctx, &v)` 返 `XF_OK` 且 `v.hasFault != 0` 且 `v.fault->code != XF_CONV_F_NONE`（否则 `ReportVerdict` 拒收，`Fault.cpp:107-109`）；② `XfSolver_NextAction(v.fault, &act, hint)` 返 `XF_OK` 且 `act != XF_ACT_NONE`；③ `xf_solver_AskFault`（按 Analysis 句柄的只读转发）读到**同一份**故障；④ 门禁：`prose_matrix_check` 的 PM001 仍为 0（散文里不新增未列进矩阵的码）。

### 乙：「新头 + 新回调 typedef + 新入口」—— 回调把故障**带出**，父层转发

- **机制**：**新建**公共头（例 `include/XF/Solver/CoupledFault.h`），在其中定义
  `typedef int32_t (*XfBlockSolveFaultFn)(void* ctx, XfField* fields, XfField* out, XfFaultVerdict* verdict);`（或 `XfConvergeFault*` 出参）
  与新入口 `XfCoupled_SolveFault(void* ctx, const XfCoupledConfig* cfg, XfBlockSolveFaultFn solve, XfField* fields)`；新入口收到回调交出的故障后 `XfSolver_ReportVerdict`。
  ⇒ **`Coupled.h` 一字不改**（旧 `XfBlockSolveFn` 与旧 `XfCoupled_Solve` 保留）。
- **公共面影响**：**新增 1 个头 + 1 个 typedef + 1 个入口** ⇒ **触发 ADR-0016**（新入口一律新建头、不改已冻结头）⇒ 须走 **minor 提升 + `abi.py --accept`**（裁定 164④ 末句：三个方案都新增公开符号或改签名 ⇒ 落地时须走 minor 提升 + `abi.py --accept`）。
- **调用方改动量**：宿主 **1 处**（改调新入口）；但**回调实现要写两版**（旧 `XfBlockSolveFn` 与新 typedef 并存）。
- **风险**：
  - ① **新旧并存期的规范地位**（未裁 ⇒ 见 D5）：若旧 `XfCoupled_Solve` 仍可用，宿主可能继续走旧路径 ⇒ **故障照样丢**；
  - ② **零拷贝视图的生命周期**：若出参是 `const XfConvergeFault**`（指向回调内部的定长故障）⇒ 视图**随回调栈帧失效** ⇒ 父层必须**在回调返回后立即值拷贝**（否则悬垂）⇒ 契约必须写死这一点；
  - ③ **回调异常**：回调契约已写「必须无分配、无异常」⇒ 但若宿主违约抛异常，内核**无异常边界**（禁异常）⇒ 需裁决是否在契约里加「不得抛出」的后果声明（现状已有该 `@note`，只是无强制手段）；
  - ④ **ABI 门禁盲区**（本项实测）：**保持 `int32_t` 返回 + 加出参 ⇒ `abi.py` 快照零漂移** ⇒ 这条路径的破坏性**不会被 ABI 门禁拦下** ⇒ 必须靠 ADR-0016 流程与人工评审兜住；
  - ⑤ **线程**：同甲 ⑤（回调须在调用线程内完成）。
- **可验证判据**：① 新入口在回调交出故障时，`AskVerdict` 读到成对判定 + 故障；② `abi.py --check` 记录到**新符号**（新入口 + 新 typedef，**但新 typedef 若返回 `int32_t` 则 ABI 快照抓不到它** ⇒ 须在提案里注明「ABI 快照对 `int32_t` 函数指针 typedef 无记录」）；③ 单测覆盖「回调不写故障 ⇒ 父层必须拒收（`XF_BAD_PARAM`）而**不是**报成功」（裁定 164⑤）。

### 丙：「改返回类型为 `XfStatus` + verdict 出参」—— 回调自己写槽，父层只转发

- **机制**：把回调 typedef 改成 `typedef XfStatus (*XfBlockSolveFn2)(void* ctx, XfField* fields, XfField* out, XfFaultVerdict* verdict);`（**新 typedef**，旧名保留为过渡）；回调在失败时**自己**填 `XfFaultVerdict`（判定 + 故障成对）并返回 `XF_OK`；`XfCoupled_Solve` 读回调交出的 verdict 并 `XfSolver_ReportVerdict` 转发。
- **公共面影响**：**新增 1 个 typedef（+ 可能的新入口）** ⇒ 仍需 ADR-0016 批次；⚠ 若**直接改**已发布的 `XfBlockSolveFn` 签名 ⇒ **破坏性变更**（ABI 基线 `docs/ABI/XF_0.2.0-abi.txt:2077` 以名字形式引用该 typedef —— 旧 `0.1.0` 基线已被 `0.2.0` 取代）。
- **调用方改动量**：宿主回调实现**必须重写**（返回值语义从「int32_t 码」变「`XfStatus` + 出参」）。
- **风险**：
  - ① **已编译宿主二进制不兼容**（函数指针类型变了 ⇒ 调用约定不匹配）⇒ 必须 minor 提升 + ABI 重基线；
  - ② **ABI 门禁在这里有牙**（本项实测）：返回类型改为 `XfStatus` ⇒ 快照多出一行 ⇒ `abi.py --check` 判红 ⇒ **这条路径能被门禁兜住**（与乙正相反）；
  - ③ **回调 ctx 语义混淆**：若让回调的 `ctx` 变成层内 ctx（回调自己 `XfSolver_ReportVerdict`）⇒ 与 `LayerCtx.h:30` 的**点名排除**直接冲突 ⇒ 必须新头**显式改写这条例外**（否则新公共头里同一句「回调期 ctx」出现两种解释）；
  - ④ **回调中途失败的半更新状态**（缺口 7）在这条路径上**更突出**：回调已就地改写 `fields` 却失败 ⇒ 父层要不要回滚 `fields`？没有回滚契约；
  - ⑤ 「回调异常」同乙 ③。
- **可验证判据**：① 回调返回 `XF_OK` + verdict 非空 ⇒ 父层 `AskVerdict` 读到成对判定；② `abi.py --check` **判红**（可作为「这条路径确实改了公共面」的客观标记）；③ 旧 typedef 保留期的双路径单测（旧路径行为不变）。

### 丁：「不新建任何符号，改用 SOLVER 段预留码」—— `XF_SOLVER_COUPLE_NOT_CONV`

- **机制**：`int32_t` 回调**继续返回状态码**，但码从 `XF_MATH_NO_CONVERGE`（MATH 段）换成 **`XF_SOLVER_COUPLE_NOT_CONV`**（`include/XF/Core/Status.h:220`，SOLVER 段第 5 号，注释「耦合不收敛（位移-力相对变化或相位差超限）」）—— 该码**已登记**在 `tools/failmatrix.py` 的预留码台账里，登记行明写「**消零条件**：耦合判据落地且 `Solver/Coupled.h` 把它列进失败矩阵」。
- **公共面影响**：**零新符号**；`Coupled.h` 的散文 + 新建的失败矩阵块改码名即可；`Core/Status.h` 的码表**一字不改**（码已存在）⇒ **不触发 ADR-0016**。
- **调用方改动量**：宿主回调实现**改返回的码**（1 处）；判定逻辑（判不收敛）不变。
- **风险**：
  - ① **仍然丢结构化诊断** ⇒ 走不了 20 条规则表 ⇒ **不能替代 fault 通道**（只是把「段语义错误的码」换成「段语义正确的码」）；
  - ② **与总纲有张力**：`00 篇 §1.1` 的「数值失败与状态码严格分离」+ `Core/Status.h` 里 `XF_SOLVER_NO_CONVERGE` 被登记为**制度性留空**（「细节走 `XfConvergeFault`，**不入状态码**」）⇒ 「用状态码表达不收敛」在 SOLVER 段同样受限 ⇒ 本路径最多是**过渡**；
  - ③ **与裁定 78 类甲不一致**：类甲明确「删 `XF_MATH_NO_CONVERGE` + 族写 ctx 故障槽」⇒ 若回调侧改用 SOLVER 码，等于给回调侧**另立了一套口径** ⇒ 两套口径并存的风险；
  - ④ **消零条件一旦满足**（Coupled.h 矩阵块建好并列出该码）⇒ `failmatrix.py` 的预留登记**要同批撤**（否则门禁口径不一致）。
- **可验证判据**：① `tools/failmatrix.py` 对 `XF_SOLVER_COUPLE_NOT_CONV` 的「已被引用」提示消失（登记项同批撤）；② 矩阵块行与散文 `@return` 逐字对齐（否则 PM001/PM002）。

### 3.1 四条路径一句话代价/风险对照

| 路径 | 公共面 | 调用方改动 | 一句话代价 | 一句话风险 |
|---|---|---|---|---|
| **甲 父层代报** | 零新增 | 宿主 0 / 族 1 | 零 ABI、零新符号、不触发 ADR-0016 | **诊断降级到 9/20 条规则**，类别靠父层臆断，且标不出子问题 |
| **乙 新头+新 typedef+新入口** | +1 头 +1 typedef +1 入口 | 宿主 1 + 回调写两版 | 须走 minor 提升 + `abi.py --accept` | **新旧并存期规范地位未定**；**ABI 门禁对该形态无牙**（实测） |
| **丙 返回 `XfStatus` + verdict 出参** | +1 typedef（或改已发布签名） | 回调实现重写 | 已编译宿主二进制不兼容 ⇒ minor + ABI 重基线 | 与 `LayerCtx.h` 的「回调期 ctx 点名排除」冲突，须新头显式改写；**ABI 门禁有牙**（实测） |
| **丁 SOLVER 段预留码** | 零新增 | 回调改码 1 处 | 零新符号、码已存在、failmatrix 有消零条件 | **仍丢结构化诊断**；与总纲及裁定 78 类甲口径分叉 |

---

## 4. 必须先裁的决策点清单（**不代裁**；每条给问题 / 读法 / 后果 / 倾向）

> **倾向仅为技术倾向与理由，不构成裁定；裁定权归负责人。**

**D0（口径张力，最高优先）「撤 6 处承诺」到底撤什么？**
- 读法 A（**撤码**）：裁定 163①甲「把 L8 的 6 处 `@return` 承诺撤到 fault 通道」+ 裁定 78 类甲「**删** `XF_MATH_NO_CONVERGE` + 族写 ctx 故障槽 + 矩阵/散文同批改」⇒ 回调侧的 `XF_MATH_NO_CONVERGE` 承诺**最终要删**。
- 读法 B（**保留码 + 补通道**）：裁定 73①③「3′ 是**增补诊断通道**，不是取消状态码」「凡数值不收敛的族，都可以**同时**返段语义正确的状态码 **+** 写 ctx fault 槽 ⇒ 二者不冲突」「推论：6 处承诺的语义问题**不是『码用错了』**，而是『只有码、没有结构化诊断』」。
- 后果：A ⇒ 回调侧最终**既无码也无 verdict 出参**（`int32_t` 回调必须有一个失败表达位 ⇒ 要么新增位、要么回调恒返 0 ⇒ 后者即伪成功）⇒ **回调必须新增一个承载位**；B ⇒ 回调侧**保留码**且**另加** fault 承载 ⇒ 回调要表达**两件事**。
- **倾向 A**（理由：裁定 78 是**更晚**的裁定且**逐条点名**了类甲的撤法；且 A 与「数值失败必须与状态码分开」的硬规矩同向）。⚠ 但**本倾向只对「最终形态」成立**；在裁定落地前，**回调的码在过渡期留还是删**本身是 D0 的子问题（见 D5）。

**D1 回调是**同步**返回还是可**异步**返回？**
- 读法 A（**同步**）：回调必须在 `XfCoupled_Solve` 的调用栈内完成并返回（今天**无任何反证**：`Coupled.h` 头注「耦合上下文 ctx-confined」，实现是桩）。
- 读法 B（**可异步**）：回调可以先返回「已受理」，故障稍后到达。
- 后果：A ⇒ 父层可在回调返回后立即处理故障，**零生命周期风险**；B ⇒ 故障到达时机不确定 ⇒ 与 ctx-confined 冲突（`Fault.cpp` 头注「同一 ctx 不并发写」）⇒ 必须另定跨线程交付机制（队列？原子槽？），**复杂度与不确定性显著上升**，且违反「确定性优先」。
- **倾向 A**（理由：仓内**所有** `int32_t` 回调（41 个）都是同步返回形态；且 ctx-confined 是硬约束）。

**D2 故障是「**回调带出**」还是「**回调写 ctx**」？**
- 读法 A（**回调带出**）：故障随回调返回值/出参交出，父层转发。
- 读法 B（**回调写 ctx**）：回调自己写层内 ctx 的故障槽。
- 后果：A ⇒ 回调**不碰**层内 ctx ⇒ 与 `LayerCtx.h:30` 的点名排除**一致**（零冲突），但需要**新的承载位**（出参或新 typedef）；B ⇒ 与点名排除**直接冲突**（回调 ctx 不是层内 ctx）⇒ 必须在新公共头里**显式改写**那条排除 ⇒ 语义风险大。
- **倾向 A**（理由：点名排除是**已定案的公开契约**；B 要推翻它）。

**D3 回调**中途失败**时，**已提交增量**如何记账？**
- 读法 A（**就地 + 不回滚**，记为「本次尝试未完成」）：`fields` 保持半更新状态，整次 `XfCoupled_Solve` 作废，调用方重试时**整族重解**。
- 读法 B（**回滚**）：族内保存场快照，失败时回滚（仓内先例：`XfMatlRollbackFn`，`MaterialModel.h:236`，其 `@note` 明写「**回滚不完整是『步重启后结果漂移』的头号原因**」）。
- 后果：A ⇒ 简单，但**重试的起点不干净** ⇒ 可能复现 `XfMatlRollbackFn` 的 `@note` 警告过的「步重启后结果漂移」（**类比推断**，耦合层无实测）；B ⇒ 代价 = 快照内存 + 回滚契约（`Coupled.h` 今天**没有任何回滚入口**）⇒ 公共面变化。
- **倾向 A + 登记**：本项**只做回调边界的出口**；回滚是**族内行为**（`src/Solver/Coupled/`），若选 A 则须在族头散文里写明「失败后 `fields` 不可信，须整族重解」⇒ **登记为 `GATE-COUPLED-PARTIAL-FIELD`**（本报告只登记，不改）。

**D4 **线程边界**上的故障传递（ctx 是 ctx-confined）**
- 读法 A（**回调在调用线程内完成**）：故障在同线程产生、同线程写入 ⇒ ctx-confined 天然满足。
- 读法 B（**回调可派到别的线程**）：则故障的写入与读取跨线程 ⇒ 违反 `Fault.cpp` 的「同一 ctx 不并发写」⇒ 需要同步原语 ⇒ 但内核**禁异常**、要求**确定性**（禁 RNG/禁哈希序）⇒ 跨线程的**故障到达顺序**不确定 ⇒ 直接威胁「同一输入逐位可复现」。
- 后果：A ⇒ 零额外机制；B ⇒ 必须新增「故障交付协议」，且**可复现性**判据要重写。
- **倾向 A**（理由：ctx-confined 是**已定案**的不变量（`Coupled.h:37` 头注「耦合上下文 ctx-confined」· `Fault.h:41`「ctx-confined」）；且 B 与确定性硬规矩冲突）。

**D5 过渡期：新旧回调并存时，**哪条是规范**？**旧 `XfBlockSolveFn` 是废弃、并存还是继续可用？**
- 读法 A（旧路径**冻结为「非规范」**：保留 ABI 兼容，但**不再允许表达 fault**，并在头注写明「新旧并存期，新入口是唯一能表达结构化故障的路径」）。
- 读法 B（旧路径**继续可用**）：宿主可自由选择 ⇒ 两条路径行为不一致。
- 后果：A ⇒ 需要一个**弃用声明**（`@deprecated` 或头注措辞），且需要一条门禁/评审口径防止宿主误用；B ⇒ **故障会静默丢失**（宿主选了旧路径）⇒ 与裁定 164⑤「写不出故障就绝不能报成功」的**精神**相悖。
- **倾向 A**（理由：裁定 164⑤ 是硬判据；且 AB/两条路径并存期必须有唯一规范路径，否则通道等于没建）。

**D6 回调返回的码 → `XF_CONV_F_*` 类别的映射由谁负责？**（本项实测相关）
- 读法 A（**族内自判**）：子问题自己知道是力残差还是接触 ⇒ 但它拿不到 ctx 槽 ⇒ 需要**回传机制**（回到 D2）。
- 读法 B（**父层臆断**）：父层按码映射（如 `XF_MATH_NO_CONVERGE → XF_CONV_F_ITER_LIMIT`）⇒ 简单但**类别是猜的**。
- 后果：A ⇒ 必须有回传位（否则「自判」无处表达）⇒ 与 D2 强耦合；B ⇒ 建议动作可能**误导**宿主（例如误判 `RELAX_CONTACT`）。
- **倾向 A**（理由：类别只有生产方知道；`Convergence.h` 头注已定「`action` 是**生产方**在故障现场的自判值」⇒ 同理，**类别也应由生产方给**）。⚠ 代价是必须解决 D2 的承载位。

**D7 回调返回**未知码 / 非 0 非已知码**怎么办？**
- 事实：回调返回类型是 `int32_t`（**不是 `XfStatus`**）⇒ 回调可以返回**任何整数**（例如 `-1`、或某个业务自定义值）⇒ 父层**无法区分**「不收敛」与「宿主自定义的错误码」。
- 读法 A（**只认白名单码**）：父层只认已登记的码（如 `XF_MATH_NO_CONVERGE` / `XF_LINALG_NO_CONVERGE` / `XF_SOLVER_COUPLE_NOT_CONV`）⇒ 未知码 ⇒ 判定为「**内核失败**」路径（返状态码，不写槽）。
- 读法 B（**非 0 即不收敛**）：任何非 0 都当不收敛 ⇒ 分类过宽 ⇒ 可能把「参数非法」误报成「不收敛」。
- **倾向 A**（理由：`int32_t` 回调没有码域约束 ⇒ 必须显式定白名单，否则「不收敛」与「其他错误」永远分不开）。
- ⚠ **实测补强**：这正是「`int32_t` 承载不了状态码语义」的另一面 —— `XfStatus` 是**带段的编码值**（`Core/Status.h` 的 `XF_MAKE_STATUS(段, 号)`），`int32_t` **丢掉了段信息** ⇒ 父层只能靠**硬编码白名单**还原语义。

**D8 `Coupled.h` 失败矩阵块的**建块时机**：现在建（带类丙两处的**现行**码），还是等类丙裁定后再建？**
- 事实：裁定 78 说「`Coupled.h` 的新建块可**一次到位**（含类丙两处的定性结论），**避免同一头二次改表**」；但同裁定说类丙两处「**应改为各自语义的专属码** ⇒ **这是公共面问题 ⇒ 另立裁定**」。
- 读法 A（**等类丙裁定后一次建**）：块一次到位、无二次改表。
- 读法 B（**现在建，行里先按现行码写**）：块立刻存在（补上「门禁不覆盖」的缺口）⇒ 但类丙裁定后**要改两行** ⇒ 与裁定 78「避免二次改表」的意图相反。
- 后果：A ⇒ `Coupled.h` 继续**无块**（`prose_matrix_check` / `failmatrix` **都不覆盖**它 ⇒ 门禁盲区继续存在）；B ⇒ 一次小改。
- **倾向 B + 登记**：先建块（把「无块」这个**最大的门禁盲区**补上），类丙裁定落地时**只改那两行的码**（改动面被限制在 2 行）⇒ 代价可控；**但这是「先有块还是先有定性」的次序问题，属负责人裁量**。

**D9 回调的**弃用信号**与门禁口径**：回调契约改动**没有任何门禁会拦**（本项实测：ABI 快照对 `int32_t` 函数指针 typedef 无记录；`prose_matrix_check` 不把 typedef 算入口）⇒ 是否要在流程上补一条**人工对账**（每次改 `Coupled.h` 的回调契约，须人工核对散文 ↔ 矩阵 ↔ ABI 三处）？
- 读法 A（**补人工对账条目**）：在报告/台账里登记「回调契约改动 = 三处人工对账」⇒ 零工具改动。
- 读法 B（**改工具**）：给 `tools/abi.py` 加「函数指针 typedef 签名」记录、给 `tools/prose_matrix_check.py` 加「typedef 视为入口」⇒ 属**工具路权**（本项**不拥有**）⇒ 须另立项。
- 后果：A ⇒ 依赖人；B ⇒ 门禁有牙（但会一次性暴露存量差异 ⇒ 可能引发大量 PM001/PM002 噪声）。
- **倾向 A + 登记**（理由：本项只出报告，**不拥有工具路权**；且 B 属另立项）。

**D10 「子问题标识」怎么带？（缺口 5 的正面回答）**
- 事实：`XfConvergeFault` **无子问题字段**且**冻结**（裁定 164④）⇒ 要带「是哪个子问题」只能**另立类型**（新头）。
- 读法 A（**用 `actionHint` 写子问题名**）：`actionHint[96]` 是现成的定长文字缓冲 ⇒ 零公共面变化，但**语义挪用**（该字段的定位是「建议动作的文字补充」）⇒ 不干净。
- 读法 B（**新头 + 新的子问题上下文类型**）：例 `XfSubProblemCtx { int32_t index; ... }` ⇒ 干净但**新增公共类型**（ADR-0016）。
- 后果：A ⇒ 语义挪用（后续规则表/报告解析会踩坑）；B ⇒ 公共面变化 + 走 ADR-0016。
- **倾向 B**（理由：裁定 78 D8「不出现第二份诊断事实源」+ 冻结结构体不许改 ⇒ 挪用 `actionHint` 属于「把诊断信息塞进非诊断字段」⇒ 是**第二份事实源**的变形）。
- ⚠ **注意**：D10 只在「回调带出结构化故障」被裁为规范时才需要；若裁为甲（父层代报 + 一个码），子问题标识**同样缺失**（父层知道是第几个子问题吗？**知道**——父层自己调回调 ⇒ 父层**可以**把子问题序号塞进 `actionHint` 或 `dominantDof`……⇒ 重新落回 A/B 之争）。⇒ **D10 依赖 D2/D6 的裁定结果**。

---

## 5. 与既有通道的一致性（**不得引入第二份事实源**）

| 既有通道 | 位置 | 本项方案与之对齐的方式 |
|---|---|---|
| **ctx 级 fault 槽**（`XfFaultCtx` 作为层内上下文**首字段**） | `include/XF/Solver/Fault.h`（`XfFaultCtx`）· `include/XF/Solver/LayerCtx.h`（`XfSolverCtx` 首个数据成员）· 实现 `src/Solver/Fault/Fault.cpp`（`SlotOf`） | **四条路径的终点都是同一个槽** ⇒ 无论谁写（回调带出 / 父层代报），最终都由 `XfSolver_ReportVerdict` 写入**同一个** `XfFaultCtx` ⇒ **诊断事实源唯一**（裁定 78 D8）。⚠ 回调**自己**不能写（回调 ctx ≠ 层内 ctx，`LayerCtx.h:30`）⇒ **「回调写 ctx」不是选项**（D2）。 |
| **按 Analysis 句柄的只读转发**（`XfSolver_AskFault`） | `include/XF/Solver/Convergence.h` · 实现 `src/Solver/Convergence/Convergence.cpp`（分析句柄 → `XfSolver_AskCtx` → `XfSolver_AskFaultCtx` ⇒ **同一份数据**的两种取法） | 本项**不新增读端**：无论走哪条路径，宿主最终都用**现有**的 `XfSolver_AskFault`（按分析）或 `XfSolver_AskVerdict`（按 ctx）读回 ⇒ **零读端改动**。 |
| **规则表入口**（`XfSolver_NextAction`） | `include/XF/Solver/Convergence.h` · 规则表正文 `txt/XF/09_非线性与线性求解设计.md` §7.4（**20 条**，唯一事实源，公共头只引用不复制） | 回调的故障**必须**是 `XfConvergeFault`（冻结结构体）才能走规则表 ⇒ **不得**为回调另定义一个「回调专用故障结构体」或「回调专用动作枚举」⇒ 那就是第二份事实源。⚠ 走甲（父层代报）时规则表**只能命中 9/20 条**（§2.3 缺口 3）⇒ 这是甲方案的**能力上限**，必须在方案评审时明说。 |
| **步级记账的二次合并** | `src/Solver/Analysis/Analysis.cpp` 的 `MergeStepFault`（族给的诊断 + 步级字段 `stepId`/`incId`/`tryNums`/`cutbackCount`/`incSize`） | 耦合族**不需要**自己填步级字段 ⇒ 回调只需给**族内可知**的字段 ⇒ 与子项②的口径一致。 |
| **分析层兜底（族未写判定 ⇒ 整步失败）** | `Analysis.cpp` 的 `XfAnalysis_RunStep`（族返 `XF_OK` 后立刻 `XfSolver_AskVerdict`；`vs != XF_OK ⇒ return XF_BAD_PARAM`）+ `Fault.cpp` 的 `AskVerdict`（`hasVerdict == 0 ⇒ XF_NOT_IMPLEMENTED`） | ⇒ **耦合族落地后必须每次返回 `XF_OK` 都写一次判定**（收敛写 `XF_STEP_CONVERGED` + 故障为空；不收敛写非 CONVERGED + `code != XF_CONV_F_NONE`）⇒ **回调不收敛 ⇒ 耦合族必须写判定** ⇒ 回调边界若**交不出**故障 ⇒ 耦合族**写不出**判定 ⇒ **整步失败**（不是伪成功）。⚠ 这条把「回调边界没有出口」从「诊断降级」升级为「**耦合族无法满足子项② 的最小落地契约**」⇒ **是本项的硬压力来源**。 |
| **零分配 / 禁异常 / 确定性** | 全局硬规矩 | 故障对象全字段定长、零分配（`Convergence.h` 头注）⇒ 任何回调携带故障都应是**定长值拷贝**（或指向**回调栈内**定长对象的视图，且**必须在回调返回前拷走**）⇒ 零分配纪律不受影响。 |

---

## 6. 失败矩阵与散文补正清单（**提案；最终头由负责人定稿**）

### 6.1 `Coupled.h` 需**新建**失败矩阵块（今天没有）

**事实**：`grep -c '入口失败矩阵' include/XF/Solver/Coupled.h` = **0**；该头**无共同纪律段** ⇒ `tools/prose_matrix_check.py`（只查有块的头）与 `tools/failmatrix.py`（W003 粒度是**头**不是入口，裁定 78 已知缺口②）**都不覆盖**该头 ⇒ 该头是全仓 21 个「无块」头中**耦合相关**的那一个。

**提案的行（10 个入口，码集合与各自 `@return` 散文**逐条对齐**）**：

| 入口（符号名） | 码列（提案） | 出参列 | 依据（`@return` 原文） |
|---|---|---|---|
| `XfOverset_Defaults` | `XF_BAD_PARAM` | 保持原值 | 「cfg 为 NULL 返回 XF_BAD_PARAM」 |
| `XfCosi_Defaults` | `XF_BAD_PARAM` | 保持原值 | 同上 |
| `XfCoupled_Defaults` | `XF_BAD_PARAM` | 保持原值 | 同上 |
| `XfOverset_Create` | `XF_BAD_PARAM` / **`XF_MATH_NO_CONVERGE`**（★类丙，待另立裁定改码） | 保持原值 | 「参数非法返回 XF_BAD_PARAM；网格不重叠返回 XF_BAD_PARAM；插值搜索失败返回 XF_MATH_NO_CONVERGE」 |
| `XfCosi_Create` | `XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_INVALID_DATA` | 保持原值 | 「参数非法…FMU 加载失败返回 XF_NOT_IMPLEMENTED（MILD，可换路径重试）；ABI 版本不符返回 XF_INVALID_DATA」 |
| `XfCosi_Exchange` | `XF_BAD_PARAM` / **`XF_MATH_NO_CONVERGE`**（★类丙，待另立裁定改码） | 保持原值 | 「参数非法返回 XF_BAD_PARAM；外部模型不收敛返回 XF_MATH_NO_CONVERGE（原样透传…）」 |
| `XfCoupled_Solve` | `XF_BAD_PARAM` / `XF_MATH_NO_CONVERGE` / `XF_LINALG_SINGULAR` | 保持原值 | 「参数非法…场间耦合不收敛返回 XF_MATH_NO_CONVERGE；块矩阵非奇异失败返回 XF_LINALG_SINGULAR」 |
| `XfCoupled_AskBlock` | `XF_BAD_PARAM` | 保持原值（**明确不写 block**） | 「参数非法或块号越界返回 XF_BAD_PARAM 且不写 block」 |
| `XfOverset_Destroy` | （**空**） | 无出参（void 入口） | ⚠ **仓内 42 个含块公共头粗计 89 行、0 行含 void 入口** ⇒ **无先例**（新口径，需负责人定：列还是不列） |
| `XfCosi_Destroy` | （**空**） | 无出参（void 入口） | 同上 |

**共同纪律段（提案，4 句）**：
1. 「一切失败**保持出参原值**（`00 篇 §1.3`）：失败即『没有这个结果』」；
2. 「`XF_NOT_IMPLEMENTED` 是**失败码**（MILD），调用方须用 `XfStatus_Severity` 决定是否可忽略，不得用 `XF_SUCCEEDED` 判定」；
3. 「数值上『算不出来』（不收敛）**不是状态码**：走 `XfStepOutcome` + `XfConvergeFault`（`Solver/Fault.h`、`Solver/Convergence.h`），本表的码一律表达『内核没把活干完』」；
4. 「本表每行**前瞻性列** `XF_NOT_IMPLEMENTED`（裁定 156⑥）⇒ `prose_matrix_check` 记 PM004，**不判红**」。

**⚠ 两条纪律必须与裁定 78 同步**：
- ★ **类丙两行**（`XfOverset_Create` / `XfCosi_Exchange`）的码**尚未定性**（裁定 78：应改用各自语义的专属码，**另立裁定**）⇒ 建块时**先按现行码写**（D8-倾向 B）⇒ 类丙裁定落地时**只改这 2 行**。
- ★ **`XfCoupled_Solve` 行**的 `XF_MATH_NO_CONVERGE` 属**类甲**（裁定 78：族落地后**删**）⇒ **建块 ≠ 撤承诺**（裁定 164⑥：撤承诺严禁早于承载落地）⇒ 建块时该码**仍在列**，撤承诺时**同批**删（矩阵 + 散文一起）。

### 6.2 散文补正清单（按 `tools/prose_matrix_check.py` 的对账口径）

**口径（工具自述 + 源码取证）**：**只有 `@return` / `@retval` 算承诺**（`@note` / `@warning` **不算**）；矩阵侧解析复用 `tools/failmatrix.py`；**只有 PM001 判红**（散文有·矩阵无）；PM002（矩阵有·散文无）/ PM003 / PM004 只报不判红。

| # | 位置（符号名） | 补正内容 | 门禁可见性 |
|---|---|---|---|
| 1 | `XfBlockSolveFn` 的 `@return`（`Coupled.h`） | 改成与裁定结果一致的建议措辞：「返回 `XF_OK` = 子问题已解；**子问题不收敛 ⇒ 故障交出（承载位待裁）+ 返回码只表达『子问题求解未完成』**」——⚠ **措辞必须等裁定**，本报告不预写 | ⚠ **门禁完全看不见**（实测：改码后 PM001/PM002/发现项 325 全部不变；`XfBlockSolveFn` 不在 429 个入口集合里）⇒ **必须人工对账** |
| 2 | `XfCoupled_Solve` 的 `@note` | 补 fault 通道指引：「不收敛 ⇒ 返回 `XF_OK` 且把结构化故障写进 ctx 的故障槽（`Solver/Fault.h`）；调用方用 `XfSolver_AskVerdict` 读回（判定 + 故障成对解读）」（措辞取裁定 78 D10 的口径） | `@note` 不算承诺 ⇒ 不产生 PM001；但**门禁不覆盖内容正确性** ⇒ 人工对账 |
| 3 | `XfCoupled_Solve` 的 `@note`（追加） | 明确**回调边界**的表达方式（依裁定结果写：回调带出 / 父层代报 / SOLVER 段码） | 同上 |
| 4 | `XfOverset_Create` / `XfCosi_Exchange` 的 `@return` + `@note` | 按裁定 78 类丙的定性改写（**等另立裁定**）⇒ 届时**与矩阵行同批改**（裁定 163③ / 裁定 78 门禁提醒①） | 可判（是 `@return`）⇒ 改散文不同步改矩阵 ⇒ **PM001 判红** |
| 5 | `Coupled.h` 头注「线程 / 不变量」段 | 若裁定为「回调同步、调用线程内完成」（D1/D4 倾向）⇒ 头注写死，避免宿主派到别的线程 | `@note` 类 ⇒ 人工对账 |

**落地纪律（随裁定 78 门禁提醒）**：
- ① **矩阵与散文必须同批改**（否则既不产生 PM001 也不产生 PM002，但**语义失同步**，门禁不拦）；
- ② 散文里**不得新增未列进矩阵的状态码**（否则 PM001 判红）⇒ **fault 通道本身不引入新状态码** ⇒ 不产生 PM001；
- ③ **不得**为「让门禁安静」而改判据。

---

## 7. 事实 / 推断分离

### 7.1 事实（均有命令 + 输出，§1）

1. `Coupled.h` 内**只有 1 个**函数指针 typedef：`XfBlockSolveFn`（返回 `int32_t`）。
2. 仓内 `typedef int32_t (*…)` 共 **41 个 / 13 个头** ⇒ 返回 `int32_t` 是仓内回调的**既有惯例**。
3. `XfBlockSolveFn` 在 `src/` 侧**只出现 1 次**（`Stub.cpp` 的 `XfCoupled_Solve` 形参）；`XfCoupled_Solve` **无调用点**；`Analysis.cpp` 对 `XF_STEPKIND_COUPLED` 走「后端未接入」。
4. 回调的返回值**今天无人消费**；`src/Solver/**` 返 `NO_CONVERGE` 的实现命中 **0**。
5. 回调 ctx 是**回调期 ctx**（`LayerCtx.h:30` 点名排除）⇒ 回调**自己写不了**层内 ctx 的槽。
6. `XfConvergeFault` **无子问题标识字段**，且**冻结**（裁定 164④）⇒ 标不出「是哪个子问题」。
7. `09 篇 §7.4` 规则表 rev2 = **20 条**，按序求值命中即返回；**唯一事实源**，公共头只引用。
8. 20 条中：**9 条**只依赖 `code`、**4 条**依赖 `contactMode`、**3 条**依赖 `dominantDof[]` 分布、**1 条**依赖 `tryNums`、**3 条**依赖 `iterNums`/残差。
9. `Coupled.h` **无失败矩阵块**、**无共同纪律段**；全仓 21 个头无块。
10. `XF_SOLVER_COUPLE_NOT_CONV`（`Status.h:220`）**已登记**为 SOLVER 段预留码，消零条件 = 「耦合判据落地且 `Solver/Coupled.h` 把它列进失败矩阵」；`XF_SOLVER_NO_CONVERGE` 则被登记为**制度性留空**（不消零）。
11. **ABI 门禁实测**：保持 `int32_t` 返回 + 加出参 ⇒ 快照**零漂移**；返回类型改 `XfStatus` ⇒ 快照**多 1 行** ⇒ 判红。（探针副本已删，`docs/ABI/` 未写）
12. **散文门禁实测**：回调 typedef 的 `@return` 改码 ⇒ 发现项 **325→325**、对账 **281→281** 完全不变；`XfBlockSolveFn` 不在 429 个入口集合里。
13. 门禁基线：`lint` **0**（186 文件）/ `plancheck` **0**（169 文件）/ `prose_matrix_check` **PM001 0**（63 头 · 42 有块 / 21 无块 · 281 入口 · 325 处差异）/ `failmatrix` 违规 0、W003 1。
14. 矩阵块粗计 89 行、**0 行含 void 入口** ⇒ void 入口入块**无先例**。
15. `Coupled.h` 的 `fields` 是**就地更新**、回调 `out` **可与输入同一数组**；该头**无回滚契约**；仓内回滚先例是 `XfMatlRollbackFn`（`MaterialModel.h:236`）。
16. 裁定 78 已把「撤 6 处」**拆成三类**：类甲 3 处（`XfFatigue_Life`/`XfFluid_Solve`/`XfCoupled_Solve`）· **类乙 1 处（`XfBlockSolveFn` ⇒ 本项）** · 类丙 2 处（`XfOverset_Create`/`XfCosi_Exchange` ⇒ 另立裁定）。

### 7.2 推断（**标出为推断**）

1. 父层代报最多保住 **9/20 条规则**（由 §7.1 第 8 项的字段依赖统计推导；**未经实现验证**，因为族全是桩）⇒ 推断。
2. 「回调自判类别」的可行性**依赖 D2 的承载位**：若无承载位，类别只能由父层臆断 ⇒ 推断。
3. 子问题标识若走 `actionHint` ⇒ 属「把诊断信息塞进非诊断字段」⇒ 是第二份事实源的变形 ⇒ 推断（基于裁定 78 D8 的精神，非该裁定的字面）。
4. 弱耦合下 `fields` 处于**半更新**状态会引发「步重启后结果漂移」⇒ 推断（**类比** `XfMatlRollbackFn` 的 `@note`，耦合层**无实测**）。
5. 「ABI 门禁对 `int32_t` 函数指针 typedef 无牙」的**成因**是 `tools/abi.py` 的 `SIG_RE` 只匹配函数声明（实测行为已确证；成因推断为正则要求返回类型是 `Xf` 前缀标识符）⇒ 推断。

### 7.3 未确定 / 本项无法取证

1. **回调实现方（宿主侧）会怎么用返回值**——今天不存在 ⇒ 「消费方怎么判断失败」只能按**契约**推，不能按实现证。
2. **子问题不收敛的 `XF_CONV_F_*` 真实类别**——九族全桩 ⇒ 无既有事实。
3. `09 篇 §7.4` 的规则表与 `src/Solver/Convergence/Convergence.cpp` 的实现**是否已对齐 20 条**（`09 篇 §7.4` 修订记录自述「实现侧当前仍是 15 条」⇒ 属**设计资料的既有登记**，本项未复核实现）。
4. `XF_SOLVER_COUPLE_NOT_CONV` 的**消零条件**是否要求「耦合不收敛判据落地」才可列进矩阵块（登记行只写了「耦合判据落地且列进失败矩阵」）⇒ **口径待明确**。
5. 公共头**冻结范围**的正式清单（ADR-0016 原文未逐字读，只按裁定 164④/裁定 78 的引用口径使用）⇒ 若新头命名/依赖方向有约束，须在定稿前核对 `txt/XF/21_架构决策记录.md`。

---

## 8. readScope 偏差声明（读了路权外的哪些文件）

本项的 readScope（`docs/BACKLOG/queue.json` 的 `SOLVER-FAULT-CALLBACK`）= `include/XF/Solver/Coupled.h` · `include/XF/Solver/Fault.h` · `include/XF/Solver/Convergence.h` · `docs/DEFECTS/evidence/l8_ctx_source_design.md` · `docs/DEFECTS/D-10-dense-rulings.md`。

**在 readScope 内**：`include/XF/Solver/Coupled.h`（整头）· `include/XF/Solver/Fault.h`（整头）· `include/XF/Solver/Convergence.h`（整头）· `docs/DEFECTS/evidence/l8_ctx_source_design.md`（**grep + 片段**：§1.1 的 ctx 分布、§6-⑩/⑪）· `docs/DEFECTS/D-10-dense-rulings.md`（**按符号名搜「裁定 163/52/60/73/78」定位**，读裁定 163·52·73·78 与裁定 172 的相关段）。

**在 readScope 外（披露）**：

| # | 文件 | 读取方式 | 为什么读 |
|---|---|---|---|
| 1 | `include/XF/Solver/LayerCtx.h` | 整头读 | 查「回调期 ctx vs 层内 ctx」的点名排除、`XfSolverCtx` 的首字段约定（`XfFaultCtx` 在偏移 0） |
| 2 | `include/XF/Solver/Analysis.h` | **仅 grep**（`XF_STEPKIND_COUPLED` / `XfStepResult`） | 确认步种类枚举与「公共 `XfStepResult` 无 fault 字段」 |
| 3 | `src/Solver/Analysis/Analysis.cpp` | 部分读（`CallSolveBackend` / `RunStep` / `MergeStepFault`） | 确认「喂回调的人不存在」「族必须写判定否则整步失败」「步级二次合并」 |
| 4 | `src/Solver/Fault/Fault.cpp` | 整头读 | `XfSolver_ReportVerdict` / `AskVerdict` 的确切语义（拒收条件、值拷贝、ctx-confined） |
| 5 | `src/Solver/Convergence/Convergence.cpp` | **仅 grep + 片段** | `XfSolver_AskFault` 的只读转发实现（Analysis 句柄 → ctx 槽） |
| 6 | `src/Solver/Coupled/Stub.cpp` | 整头读 | 确认回调的返回值**无人消费**（`(void)solve;`） |
| 7 | `include/XF/Core/Status.h` | **grep + 片段** | 码表与段语义（`XF_MATH_NO_CONVERGE` / `XF_LINALG_*` / `XF_SOLVER_*`） |
| 8 | `include/XF/Material/MaterialModel.h` | **仅 grep** | 回滚先例（`XfMatlRollbackFn`）与「int32_t 回调惯例」 |
| 9 | `include/XF/Elem/ElemKernel.h` 等 12 个头 | **仅 grep** | 仓内 `int32_t` 回调 typedef 的分布统计（§1 §B） |
| 10 | `tools/prose_matrix_check.py` | 整头读 + **只读运行**（未改） | 对账口径（只有 `@return`/`@retval` 算承诺；PM001 判红）；并**实测**它看不见回调 typedef |
| 11 | `tools/failmatrix.py` | **grep + 只读运行**（未改） | 矩阵块解析、预留码登记（含 `XF_SOLVER_COUPLE_NOT_CONV` 的消零条件） |
| 12 | `tools/abi.py` | 部分读 + **只读运行**（`import` 调 `snapshot()`，未写 `docs/ABI/`） | 判定「改回调签名会不会被 ABI 门禁抓到」⇒ 实测结论 |
| 13 | `tools/lint.py` · `tools/plancheck.py` | **只读运行**（未改） | 验收门禁基线 |
| 14 | `docs/ABI/XF_0.1.0-abi.txt` | **仅 grep** | 回调 typedef 在 ABI 快照里的形态 |
| 15 | `docs/DEFECTS/evidence/l8_fam_write_scope.md` | 整头读（**只读**） | 对齐用（《l8》报告；任务书要求与之对齐、不得矛盾） |
| 16 | `docs/DEFECTS/evidence/l8_ctx_source_design.md` | 见上（readScope 内） | — |
| 17 | `docs/BACKLOG/queue.json` | **仅 grep**（本项的 `SOLVER-FAULT-CALLBACK` 条目） | 取 readScope 与验收口径 |
| 18 | `txt/XF/09_非线性与线性求解设计.md` | **部分读**（§7.4 规则表 `:873-990`） | 规则表 20 条的**逐条判据**（诊断降级论证的必需依据）——⚠ 与《l8》报告 §9.3 第 4 条「未读 09 篇 §7」不同，本项**读了** |
| 19 | `docs/DEFECTS/D-10-dense-rulings.md` 的裁定 172 / 77 段 | 片段读 | 判定「回调 ctx 语义」的既有裁定口径 |

**未读**：`txt/XF/21_架构决策记录.md`（ADR-0016 原文）—— 只按裁定 164④ / 裁定 78 的**引用口径**使用，未读原文 ⇒ 登记为未确定项（§7.3 第 5 条）。

---

## 9. 声明

- **本项未改任何源文件、头文件、测试、CMake、队列与裁定文档。**
- 本次新增文件**仅本报告** `docs/DEFECTS/evidence/callback_fault_outlet.md`，以及三个一次性测量脚本 `build/cbfault_survey.sh` / `build/cbfault_abi_probe.py` / `build/cbfault_prose_probe.py`（`build/` 已在 `.gitignore` ⇒ 不进版本库；探针副本在测量后已删除）。
- **未执行 `git add` / `git commit` / `git push`**；成稿时工作树与基线提交 `a086d4e` 一致（除本报告本身为新增文件）。
- **本报告不代裁**：§3 的 4 条路径、§4 的 D0–D10、§6 的失败矩阵块内容与散文措辞、§8 的建块次序，**均留待负责人裁定**；文中「倾向」仅为技术倾向与理由，不构成裁定。
