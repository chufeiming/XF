# L8 第 3′ 步 子项②：九族侧真实写 ctx fault 槽 —— 范围与方案对比（`L8-CTX-FAM-WRITE-SCOPE`）

> **本项只出报告，不改任何源文件、头文件、测试、CMake、队列与裁定文档；不代裁。**
> 取证基线：仓库 `/mnt/e/MiniMax/XF`，提交 `a3ae705`（工作树干净，`git status --short` 为空）。
> 命令全部在 WSL `Ubuntu-26.04` 下执行；一次性测量脚本落在 `build/l8_fam_survey{,2,3}.sh`（`build/` 已在 `.gitignore` ⇒ 不进版本库）。

---

## 0. 结论速览（各一句）

1. **九族现状（实测）**：9/9 族实现都是 `tools/gen_stub.py` 生成的桩（`XF_STUB_GENERATED` 哨兵），`src/Solver/**` 返 `NO_CONVERGE` 命中 **0**；**九族公共头对 `Solver/Fault.h` 与 `verdict` 的引用均为 0** ⇒ **没有任何一族在公共契约上承诺「把不收敛写进 ctx fault 槽」**；失败矩阵块 **7 有 / 2 无**（无块：`Coupled.h`、`Transient.h`）。
2. **「撤 6 处承诺」**：**找到了**，逐条对应裁定 163①甲 登记的 6 个 `文件:行`，已在 §3 换成**符号名**并给出当前状态（其中 `Coupled` 占 4 处、且该头**无失败矩阵块** ⇒ 撤承诺必须连带建块）。
3. **最小可行落地路径**：子项② 的**公共面需求为零**（`Solver/Fault.h` 四入口齐备且在 ABI 基线）；真正的门槛是**每族的形参是否有诚实来源**——实测只有 `Transient` / `Spectral` 两个族**既已接线、又能立即写槽**；`Fluid` / `Fatigue` / `Coupled` / `Nonlinear` 四族在**接线层面**就缺来源（`Analysis.cpp` 的 `CallSolveBackend` 注释逐条列了）。**本报告不代裁先后顺序**（§4）。
4. **族私有状态挂 `familyState`**：挂载点今天**完全未用**（全仓唯一写入点是 `ctx->familyState = nullptr;`）⇒ 挂载点规则**无既有事实来源**，10 个必须先裁的决策点在 §5（每条给了问题 / 读法 / 后果 / 倾向）。
5. **需要新公共面的只有三处**，且**都不是子项② 的必需项**：耦合回调边界（已另立项 `SOLVER-FAULT-CALLBACK`）、Optimization 两码区分（裁定 73① 已登记「另立裁定」）、以及「宿主观察族是否启用」（今天无此需求 ⇒ 不做）。
6. **失败矩阵与散文补正清单**（§7）：当前散文↔矩阵**对账是绿的**（`PM001 0`）⇒ 子项② 落地**不需要新增任何状态码**；要改的是**散文补「fault 通道」指引** + 给 `Coupled.h` / `Transient.h` **新建失败矩阵块**；**撤承诺那一步**才动 3 行的码列（`Fatigue` / `Fluid` / `Coupled`）。

---

## 1. 取证方法与基线（命令 + 实测输出摘要）

| 目的 | 命令 | 实测输出摘要 |
|---|---|---|
| 门禁基线（散文↔矩阵） | `python3 tools/prose_matrix_check.py --root .` | 扫 63 个公共头（**42 个含失败矩阵块 / 21 个无块，本门禁不覆盖**）/ 对账 **281** 个入口 ⇒ **325 处差异（PM001 0、PM002 12、PM003 1、PM004 312）**；PM002 逐码分布 `XF_BAD_PARAM` 11 / `XF_MESH_NOT_FOUND` 1；「共同纪律」段解析到声明的头 **40** 个 |
| 门禁基线（实现↔矩阵） | `python3 tools/failmatrix.py --root .` | 扫 63 头 / 状态码登记表 **60 码** / 实现文件 **17** 个 ⇒ **违规 0**、告警 1（W003）、登记 11；登记项里 `XF_SOLVER_COUPLE_NOT_CONV` 明确写着「`Solver/Coupled.h` **无失败矩阵块**，散文只复用 `XF_MATH_NO_CONVERGE`」 |
| 桩同步 | `python3 tools/gen_stub.py --check` | 公共头 62 个 / 入口 **429** 个；真实实现 **204** / 桩 **259**；**桩同步问题 0 处** |
| 未实现覆盖 | `python3 tools/unimplscan.py --root .` | 公共头入口 **434** / 非桩实现覆盖 **175** / 仅桩 **259** |
| 死选项 | `python3 tools/deadopts.py --root .` | 公共头 63 / 公共结构体 153 / 字段 1194；**违规 0**、已登记 10 |
| 九族普查 | `bash build/l8_fam_survey.sh` / `l8_fam_survey2.sh` | 见 §2 各表 |
| ABI 基线 | `grep -c <符号> docs/ABI/XF_0.1.0-abi.txt` | `XfSolver_ReportVerdict` / `XfSolver_AskVerdict` / `XfSolver_AskFaultCtx` / `XfSolver_AskFault` / `XfSolver_AskCtx` / `XfSolver_NextAction` / `XfSolver_FaultText` **各命中 1**（`AskFault` 的 2 是 `AskFaultCtx` 子串）⇒ **零 ABI 变化可行**（与裁定 73 事实 4 一致） |

⚠ **基线口径说明**：`prose_matrix_check` / `failmatrix` 只扫 `include/**` 的公共头，**不覆盖 `docs/**.md`** ⇒ 本报告本身不影响这两个门禁的读数（与裁定 76 的同类归因一致）。

---

## 2. 九族现状普查（逐族）

### 2.1 汇总表（实测）

| 族（头） | 公共头承诺「写 ctx fault 槽」？ | 不收敛的现有表达 | 失败矩阵块 | 实现形态 | 散文缺口（摘要） |
|---|---|---|---|---|---|
| **Fatigue** | **否**（`Solver/Fault.h` 0 / `verdict` 0 / `XfStepOutcome` 0 / `XfConvergeFault` 0） | `XfFatigue_Life` @return 承诺 `XF_MATH_NO_CONVERGE` | **有** | `src/Solver/Fatigue/Stub.cpp` 生成桩，6 入口 | 共同纪律段**把不收敛定义成状态码**（与其余族的标准措辞相反）；无 fault 通道指引 |
| **Fluid** | **否** | `XfFluid_Solve` @return 承诺 `XF_MATH_NO_CONVERGE` | **有** | `src/Solver/Fluid/Stub.cpp` 生成桩，6 入口 | **同文件自相矛盾**（@return + 矩阵行说「是状态码」，共同纪律段说「不收敛不是状态码」）；无 fault 通道指引 |
| **Coupled** | **否** | **4 处** `XF_MATH_NO_CONVERGE`（`XfBlockSolveFn` / `XfOverset_Create` / `XfCosi_Exchange` / `XfCoupled_Solve`） | **无 ⇒ 门禁不覆盖** | `src/Solver/Coupled/Stub.cpp` 生成桩，8 入口 | **无失败矩阵块**（最大缺口）；回调返回值是 `int32_t` ⇒ 回调边界**无 verdict 出参位置**；`XfOverset_Create` / `XfCosi_Exchange` **不接 ctx** ⇒ ctx 通道结构上不可达 |
| **Explicit** | **否** | 不承诺 `XF_MATH_NO_CONVERGE`；`XfExplicit_Step` 把「步长降到下限」表达为 `XF_BAD_PARAM` | **有** | `src/Solver/Explicit/Stub.cpp` 生成桩，5 入口 | 本层无迭代 ⇒ **不适用**（裁定 73①）；其 `XF_BAD_PARAM` 属「模型病态型」信号（与 Heat 同型）⇒ 登记不动 |
| **Heat** | **否** | `XfHeat_Step` 把「时间步降到下限仍不收敛」表达为 `XF_BAD_PARAM`（「热传导通常线性，不收敛意味着约束/材料病态」） | **有** | `src/Solver/Heat/Stub.cpp` 生成桩，5 入口 | 裁定 73① **不纳入不改**；但「不收敛」与「参数非法」的调用方动作不同（改模型 vs 改参数）⇒ 一旦 Heat 引入非线性该定性失效 ⇒ 登记为待复核（`GATE-HEAT-NOCONVERGE`） |
| **Transient** | **否** | `XfTransient_Step` @return：「不收敛时返回 **XF_OK** 并在 `stepInfo` 中给出失败计数（**数值失败不走状态码**）」⇒ **语义已正确** | **无 ⇒ 门禁不覆盖** | `src/Solver/Transient/Stub.cpp` 生成桩，7 入口 | **无失败矩阵块**；`stepInfo` 的「失败计数」语义未定义；无 fault 通道指引 |
| **Spectral** | **否** | `XfSpectral_Solve` @return 承诺 `XF_LINALG_SINGULAR` + `XF_LINALG_NO_CONVERGE`（**LINALG 段 ⇒ 段语义正确**） | **有** | `src/Solver/Spectral/Stub.cpp` 生成桩，5 入口 | 共同纪律段**已按三段语义写**（明写「SOLVER 段码 = 制度性留空（数值结果走 `XfStepOutcome` + `XfConvergeFault`）」）⇒ **双通道已被契约承认**；但头里**没有一处指向 `Solver/Fault.h`** ⇒ 指路缺失 |
| **Nonlinear** | **否** | `XfNewton_Solve` @return：「**数值不收敛不产生错误码**，只体现于 `report->outcome`」⇒ **正面先例** | **有** | `src/Solver/Nonlinear/Stub.cpp` 生成桩，4 入口 | `report->outcome` 与 ctx fault 槽**两条并行通道的关系未说清**；`XfNewton_DetectSnapback` 的 @warning 建议「先按 `XF_CONV_F_SNAPBACK` 切步重试」⇒ **隐含要求能把该类别写出去**，但 `XfNewtonReport` 无 fault 字段、族无 ctx fault 出口 ⇒ **可证实的契约缺口** |
| **Optimization** | **否** | `XfOpt_Solve` @return：「**无可行解**返回 `XF_MATH_NO_CONVERGE`」⇒ 该码在 Optimization 同时承担「不可行」与「不收敛」两义 | **有** | `src/Solver/Optimization/Stub.cpp` 生成桩，6 入口 | 两义未分 ⇒ 需两个码 ⇒ 公共面问题 ⇒ 裁定 73① 已登记「另立裁定」；**不并入**撤承诺清单 |

### 2.2 普查用的实测命令与输出

`build/l8_fam_survey.sh`（族头块有无 / 入口数 / ctx 首参入口数 / 实现形态）：

```
Fatigue       block=1 entry=6 ctxEntry=2 noConvCode=3 faultMention=0
Fluid         block=1 entry=6 ctxEntry=3 noConvCode=2 faultMention=0
Coupled       block=0 entry=8 ctxEntry=2 noConvCode=4 faultMention=0
Explicit      block=1 entry=5 ctxEntry=4 noConvCode=0 faultMention=0
Heat          block=1 entry=5 ctxEntry=4 noConvCode=0 faultMention=0
Transient     block=0 entry=7 ctxEntry=5 noConvCode=0 faultMention=0
Spectral      block=1 entry=5 ctxEntry=4 noConvCode=4 faultMention=0
Nonlinear     block=1 entry=4 ctxEntry=2 noConvCode=0 faultMention=0
Optimization  block=1 entry=6 ctxEntry=5 noConvCode=2 faultMention=0
```

（`noConvCode` = 头内 `XF_MATH_NO_CONVERGE` / `XF_LINALG_NO_CONVERGE` 命中数；`faultMention` = `XfSolver_ReportVerdict` / `XfFaultCtx` / `familyState` 命中数 ⇒ **九族全 0**。）

`build/l8_fam_survey2.sh`（通道措辞 + 共同纪律覆盖）：

```
[A] 九族公共头：Solver/Fault.h 命中 = 0（九族全 0）；verdict 命中 = 0（九族全 0）
[D] 失败矩阵块的共同纪律段是否声明「数值失败不是状态码」
      Fatigue 块=有 命中=0（其纪律段改用「XF_MATH_NO_CONVERGE = 数值结果，不是内核失败」）
      Fluid 块=有 命中=1   Coupled 块=无   Explicit 块=有 命中=1   Heat 块=有 命中=1
      Transient 块=无   Spectral 块=有 命中=0（其纪律段改用裁定 165④ 的三段语义措辞）
      Nonlinear 块=有 命中=1   Optimization 块=有 命中=1
[E] Solver 头中无失败矩阵块者：include/XF/Solver/Coupled.h、include/XF/Solver/Transient.h
[F] src/ 下的内核私有头（先例）：src/Linalg/LinalgInternal.h
```

`src/Solver/**` 返 `NO_CONVERGE` 的实现命中：**0**（逐族亦全 0）⇒ 裁定 73 事实 1 复现成立。

### 2.3 「首参是不是 `void* ctx`」（决定 ctx 通道可达性）

`build/l8_fam_survey2.sh` §B 逐符号列出首参为 `void* ctx` 的入口：

| 族 | 首参 `void* ctx` 的入口（符号名） |
|---|---|
| Fatigue | `XfFatigue_Life`、`XfFatigue_CriticalPlane` |
| Fluid | `XfFluid_BuildCells`、`XfFluid_Solve`、`XfFluid_AskResidual` |
| Coupled | `XfCoupled_Solve`、`XfCoupled_AskBlock`（另：`XfOverset_Create` / `XfCosi_Exchange` / `XfCosi_Create` **不接 ctx**） |
| Explicit | `XfExplicit_CriticalDt`、`XfExplicit_ApplyMassScaling`、`XfExplicit_Step`、`XfExplicit_AskStat` |
| Heat | `XfHeat_AskEnthalpy`、`XfHeat_Step`、`XfHeat_ViewFactor`、`XfHeat_AskTemperature` |
| Transient | `XfTransient_Step`、`XfTransient_AskEnergy`、`XfTransient_ApplyDamping`、`XfTransient_AskResidual`、`XfTransient_NumericalDamping` |
| Spectral | `XfSpectral_Solve`、`XfSpectral_AskReport`、`XfSpectral_TakeMode`、`XfSpectral_FreqResponse` |
| Nonlinear | `XfNewton_Solve`、`XfNewton_AskReport` |
| Optimization | `XfOpt_Solve`、`XfOpt_AskResult`、`XfOpt_AskSens`、`XfSurrogate_Build`、`XfSurrogate_Predict` |

---

## 3. 「撤 6 处承诺」到底是哪 6 处（自行定位）

### 3.1 检索方法（可复现）

1. **按符号名**在 `docs/DEFECTS/D-10-dense-rulings.md` 搜「裁定 163」「裁定 164」「裁定 73」，取原始登记（**不按行号定位**）。
   - 裁定 163①甲 原文：「把 L8 的 **6 处 `@return` 承诺**（`Solver/Fatigue.h:165` · `Solver/Fluid.h:187` · `Solver/Coupled.h:124/168/198/213`）**撤到 fault 通道**」。
   - 裁定 164⑥ 把它定为**顺序硬约束**（撤承诺严禁早于承载落地）。
   - 裁定 73① 复核并**维持 6 处**（「Optimization 不并入 ⇒ 清单维持 6 处，**不扩为 7**」）。
2. **独立复核当前树**：`grep -rn 'XF_MATH_NO_CONVERGE' include/XF/Solver/` ⇒ 命中 **11** 处，分布在 **4** 个头。
3. **矩阵块覆盖**：`grep -c '入口失败矩阵' include/XF/Solver/*.h` ⇒ `Coupled.h` / `Transient.h` = 0。
4. **ABI 无关性**：`grep -c <7 个承载符号> docs/ABI/XF_0.1.0-abi.txt` ⇒ 各 1（§1）。

### 3.2 定位结果：**找到 6 处**，逐条与裁定 163①甲 对应

| # | 文件 | 符号（主键） | 当前 `@return` 承诺 | 当前行 | 失败矩阵行 | 首参是不是 `void* ctx` | 实现现状 |
|---|---|---|---|---|---|---|---|
| **1** | `include/XF/Solver/Fatigue.h` | **`XfFatigue_Life`** | 评估不收敛 → `XF_MATH_NO_CONVERGE` | :172 | 有（:229） | ✅ | 桩（恒 `XF_NOT_IMPLEMENTED`） |
| **2** | `include/XF/Solver/Fluid.h` | **`XfFluid_Solve`** | 外迭代超限 → `XF_MATH_NO_CONVERGE`（「数值失败：可诊断的结果，不是崩溃」） | :193 | 有（:224） | ✅ | 桩 |
| **3** | `include/XF/Solver/Coupled.h` | **`XfBlockSolveFn`**（**回调 typedef**） | 子问题不收敛 → `XF_MATH_NO_CONVERGE`（「**原样透传**」） | :124 | **无块** | ⚠ 回调返回值是 `int32_t`（**不是 `XfStatus`**） | 桩 |
| **4** | `include/XF/Solver/Coupled.h` | **`XfOverset_Create`** | 插值搜索失败 → `XF_MATH_NO_CONVERGE` | :168 | **无块** | ❌ 入参是 `XfArena*` + 两个 `XfMesh` | 桩 |
| **5** | `include/XF/Solver/Coupled.h` | **`XfCosi_Exchange`** | 外部模型不收敛 → `XF_MATH_NO_CONVERGE`（「原样透传，让上层决定是否切步」） | :198 | **无块** | ❌ 入参是 `XfCosiLink` | 桩 |
| **6** | `include/XF/Solver/Coupled.h` | **`XfCoupled_Solve`** | 场间耦合不收敛 → `XF_MATH_NO_CONVERGE`（同行另承诺 `XF_LINALG_SINGULAR`） | :213 | **无块** | ✅ | 桩 |

**行号漂移说明**：裁定 163①甲 记的是 `Fatigue.h:165` / `Fluid.h:187`，当前树是 **:172 / :193**（族头 rev 后移）；`Coupled.h` 的四处 **:124/168/198/213 未漂移**。⇒ **行号不可作主键，须以符号名为准**。

### 3.3 两处**容易混进来但不属这 6 处**的（必须排除）

| 位置 | 符号 | 为什么不在 6 处清单内 |
|---|---|---|
| `include/XF/Solver/Optimization.h` :153（矩阵行 :226） | `XfOpt_Solve` | 承诺的是 `XF_MATH_NO_CONVERGE`，但语义是「**无可行解**」⇒ 裁定 73① 判为「模型事实（不可行 ≠ 不收敛）」⇒ **不并入** ⇒ 清单维持 6 处 |
| `include/XF/Solver/Spectral.h` :134-135（矩阵行 :189-190） | `XfSpectral_Solve` | 承诺的是 `XF_LINALG_NO_CONVERGE` ⇒ **LINALG 段码**（迭代未达容差，编排层透传有先例）⇒ 裁定 165③ / 裁定 73① ⇒ **允许双通道，不入清单** |

⇒ 对账式核验：全仓 `XF_MATH_NO_CONVERGE` 在 `include/XF/Solver/` 的 11 处命中 = **6 处的 @return（6）+ 3 处的矩阵/纪律段附带（`Fatigue.h` 矩阵行 :229、纪律段 :244；`Fluid.h` 矩阵行 :224）+ Optimization 的 2 处（:153、:226）** ⇒ 逐条可核。

### 3.4 6 处的「通道可达性」（决定撤承诺的写法）

- **可达（首参是 `void* ctx`）**：#1 `XfFatigue_Life`、#2 `XfFluid_Solve`、#6 `XfCoupled_Solve` ⇒ 族可把故障写进同一 ctx 的故障槽。
- **不可达**：
  - #3 `XfBlockSolveFn` —— 回调返回值是 `int32_t` ⇒ **没有 verdict 出参位置**；改签名 = 破坏性变更 ⇒ 队列已另立项 **`SOLVER-FAULT-CALLBACK`**（产出 `docs/DEFECTS/evidence/callback_fault_outlet.md`）。
  - #4 `XfOverset_Create` —— 几何搜索失败，**不接 ctx** ⇒ 不是「XF 的求解步不收敛」⇒ 属**几何/搜索失败**，另有其码（`XF_MATH_NO_CONVERGE` 是 MATH 段「算不动」码 ⇒ 用错段）。
  - #5 `XfCosi_Exchange` —— **外部模型**不收敛，原样透传 ⇒ 不是 XF 的步不收敛 ⇒ 同上。

⇒ **6 处里只有 3 处（#1 #2 #6）能被 ctx 通道承载**；#3 #4 #5 必须**逐处定性**后再决定是「改语义」还是「走别的承载」。

---

## 4. 最小可行落地路径（候选与取舍，**不代裁**）

### 4.1 三条硬约束（**代码事实**，非偏好）

| 约束 | 证据 | 后果 |
|---|---|---|
| **族必须写判定，否则整步失败** | `Analysis.cpp` 的 `RunStep`：族返回 `XF_OK` 后立刻 `XfSolver_AskVerdict(ctx, &v)`；`if (vs != XF_OK) return XF_BAD_PARAM;`（:788-791）。而 `XfSolver_AskVerdict` 在 `hasVerdict == 0` 时返 `XF_NOT_IMPLEMENTED`（`Fault.cpp` :143-145） | ⇒ **族的最小落地形态不是「只在不收敛时写槽」，而是「每次返回 `XF_OK` 都写一次判定」**：收敛写 `XF_STEP_CONVERGED` + 无故障（`Fault.cpp` :89-97 支持 `fault == nullptr`），不收敛写非 CONVERGED + `code != XF_CONV_F_NONE` 的故障（否则 `ReportVerdict` 拒收，`Fault.cpp` :101-109） |
| **公共面零新增即可承载写侧** | `Solver/Fault.h` 四入口齐备；`XfSolver_ReportVerdict` 的 `[INTERNAL]` 语义正是「调用方是求解层」；7 个承载符号**全在 ABI 基线**（§1） | ⇒ **子项② 不需要任何新公共入口** ⇒ **不触发 ADR-0016** |
| **步级记账由分析层二次合并** | `MergeStepFault`（`Analysis.cpp` :401-411）覆盖 `stepId`/`incId`/`tryNums`/`cutbackCount`/`incSize` | ⇒ 族只需给**族内可知**的字段（类别 / 接触模式 / 残差 / 迭代数 / 主导自由度）；**族写不写步级字段都不影响宿主读数** |

### 4.2 候选族逐条（按「全部形参有诚实来源」实测筛选）

| 候选族（入口） | 裁定 73① 归类 | 是否已接线 | 形参诚实来源 | 族私有状态需求 | 对「撤 6 处」的贡献 | 主要成本 / 阻塞 |
|---|---|---|---|---|---|---|
| **Transient** `XfTransient_Step` | 已正确（语义不动） | ✅ `CallSolveBackend` 的 `XF_STEPKIND_TRANSIENT` | ✅ ctx（分析内嵌）+ cfg（`XfTransient_Defaults`）+ time（步）+ `stepInfo`（调用方局部） | 需要（能量账累计、迭代统计） | **0** | 低：只增写槽，不改语义 ⇒ 适合当**模板** |
| **Spectral** `XfSpectral_Solve` | 段语义已正确 · 允许双通道 | ✅ `XF_STEPKIND_MODAL` | ✅ ctx + cfg（Defaults）+ report（局部） | 需要（振型批次缓冲、报告） | **0** | 低：双通道已被共同纪律承认 |
| **Nonlinear** `XfNewton_Solve` | 已正确 | ❌ `XF_STEPKIND_STATIC` 走「后端未接入」 | ❌ 需**场** `XfField x`；`XfAnalysisSpec` 只持 `XfMesh`、**不持场** | 需要（牛顿骨架、线搜索统计） | 0 | 中：先解「场哪来」（**公共面问题**） |
| **Fluid** `XfFluid_Solve` | **真 3′ 对象** | ❌ | ⚠ `steps`（目标时间步数）**无诚实来源**（步驱动每次只推进一个增量）；`XfFluid_BuildCells` 需**出参缓冲** `XfFvCell*` ⇒ 得靠族私有状态 | 需要（控制体、单元排序、残差历史） | **1**（#2） | 中高：先定 `steps` 口径 + 出参缓冲归属 |
| **Fatigue** `XfFatigue_Life` | **真 3′ 对象** | ❌ | ❌ 需**曲线名** + 循环历程/应力场；曲线注册表是**进程级**（`XfFatigue_RegisterCurve`）⇒ 曲线名属宿主语义 | 需要（曲线缓存、平面扫描） | **1**（#1） | 高：曲线名无来源 |
| **Coupled** `XfCoupled_Solve` | **真 3′ 对象** | ❌ | ❌ 需**子问题回调** `XfBlockSolveFn` + **场数组** `XfField*` | 需要（块 Jacobian、块描述） | **1**（#6）+ 回调边界（#3）另立项 | 高：回调边界未裁 |
| **Optimization** `XfOpt_Solve` | 模型事实（**不并入**） | ✅ `XF_STEPKIND_OPTIMIZE` | ✅ | 需要 | 0 | 两义未分 ⇒ 先另立裁定 |
| **Heat** `XfHeat_Step` | 模型病态（**不纳入不改**） | ✅ `XF_STEPKIND_HEAT` | ✅ | 需要 | 0 | 登记待复核 |
| **Explicit** `XfExplicit_Step` | 不适用（本层无迭代） | ❌ | ✅ | 需要 | 0 | 无 |

### 4.3 三条顺序方案（列代价，**本报告不代裁**）

| 方案 | 内容 | 好处 | 代价 |
|---|---|---|---|
| **甲「模板先行」** | `Transient` → `Spectral` → 再打真 3′（`Fluid` / `Fatigue` / `Coupled`） | 零公共面、零 ABI；`familyState` 挂载点在**最简单**的场景下先被验证；`Transient` / `Spectral` 的不收敛判据最接近 `XfConvergeFault` 现有类别 | **不解除任何一处撤承诺** ⇒ 第 4 步仍被 3 族阻塞 |
| **乙「直取可达的 3 处」** | `Fluid` → `Fatigue` → `Coupled` | 直接推进第 4 步的解锁 | 每族都要先解「诚实来源」（`steps` / 出参缓冲 / 曲线名 / 回调+场）⇒ 引入**公共面或宿主语义**问题 ⇒ 与「子项② = 族侧写槽」的边界混淆；且真 3′ 族的不收敛判据 ↔ `XF_CONV_F_*` 映射**无任何既有事实**（族全是桩） |
| **丙「先裁 familyState，再甲后乙」** | 把 §5 的 D1–D10 先裁完，再按甲推进 | `familyState` 的分配/释放/复位规则**先定** ⇒ 真 3′ 族的状态需求上来时不会推翻模板 | 前置裁定量最大；且部分决策点（如 Optimization 两码）**本项无权定** |

⇒ **只给一条事实性观察，不给排序建议**：按「全部形参有诚实来源」实测，**`Transient` 与 `Spectral` 是当前唯一两个既已接线、又能立即写槽的族**；`Fluid` / `Fatigue` / `Coupled` / `Nonlinear` 在**接线层面**就缺来源（`Analysis.cpp` 的 `CallSolveBackend` 注释逐条列了：STATIC 需场、FLUID 需外迭代步数、COUPLED 需回调与场、FATIGUE 需曲线名）。**先落哪一族由负责人裁定。**

---

## 5. 族私有状态如何挂 `familyState`（**必须先裁的决策点**）

### 5.1 现状事实（实测）

| 事实 | 证据 |
|---|---|
| 挂载点是 `XfSolverCtx` 的第三个成员，类型 `void*` | `include/XF/Solver/LayerCtx.h`：`void* familyState;`（:80） |
| 公共面只承诺「为空或非空」；**宿主不得解引用**；布局由 `src/Solver/` 下的层内私有头定义（**尚未落地**） | `LayerCtx.h` 头注 :75-76 |
| 措辞指向「**一张**族私有状态**表**」 | `LayerCtx.h`：「内核私有族状态**表**的挂载点」；`XfSolver_AskCtx` @note：「族私有状态**表**的挂载点保持为空（**空壳上下文**：只有故障槽是就绪的）」 |
| 表名 `XfFamilyTable` 已被门禁测试**预置** | `tests/Unit/Gate/TestAbiPtr.py` 的挂载点变异样本含 `"XfFamilyTable* familyState;"` |
| **挂载点今天完全未用** | 全仓 `familyState` 引用点只有 4 类：`LayerCtx.h`（声明 + 注释）、`src/Solver/LayerCtx/LayerCtx.cpp`（**唯一写入点** `ctx->familyState = nullptr;`）、`tools/abi_ptr.py` 的 `MOUNT_SLOTS` 登记、测试里的「恒为 `nullptr`」断言 ⇒ **没有任何代码把它置为非空** |
| 门禁口径：挂载点级**只冻结存在性与序号**，**不冻结指针类别** | `tools/abi_ptr.py` 的 `MOUNT_SLOTS`（`"XfSolverCtx.familyState"`）+ 裁定 75（挂载点级变更单列、不计入公共面契约漂移） |
| ctx 本身是分析对象的**内嵌定长成员** | `Analysis.cpp`：`XfSolverCtx* ctx = &impl->ctx;` ⇒ ctx 随分析；但 `familyState` 指向的表**不在 ctx 内** ⇒ 其分配器与释放者必须显式决定 |
| 内核私有头有先例 | `src/Linalg/LinalgInternal.h`（`src/` 下唯一的私有头） |

### 5.2 必须先裁的决策点（每条：问题 / 读法 / 后果 / 倾向）

**D1 挂载点的实体：一张「族私有状态表」还是每族一块？**
- 读法 A：单一表 `XfFamilyTable`（表内按族分槽）—— 措辞证据三处一致（`LayerCtx.h`「族私有状态**表**」+ `XfSolver_AskCtx`「族私有状态**表**的挂载点」+ `TestAbiPtr.py` 的 `XfFamilyTable` 样本）。
- 读法 B：挂载点直接是当前族的状态块（族自己 cast）。
- 后果：A ⇒ **一次分配**、释放责任集中、未启用的族槽为空、族间切换不换指针；B ⇒ 每族各自分配/释放、责任分散、宿主看到的「是谁的」不明确。
- **倾向 A**（三条措辞证据一致；「表」字面即此意）。

**D2 谁分配？**
- 读法 A：族侧懒分配（首次进入时）—— `ctx` 里**没有分配器**，且「禁裸 new/delete」⇒ 只能族自建 Arena（释放责任落回族）或新增公共分配器入口。
- 读法 B：**分析层**分配（分析对象有 `XfArena`，销毁即整体释放）⇒ `CallSolveBackend` 的 switch 知道当前族 ⇒ 分配点唯一。
- 读法 C：`XfSolverCtx_Init` 里分配 —— **排除**：该入口的公共契约是「**不分配内存**」（`LayerCtx.h` @note）。
- **倾向 B**（不破坏零分配契约 + Arena 归属让释放自动 + 分配点唯一 ⇒ 可审计）。

**D3 访问路径：内核私有头 还是 公共新头？**
- 读法 A：内核私有头（如 `src/Solver/FamilyState.h`；先例 `src/Linalg/LinalgInternal.h`）⇒ 公共面零变化 ⇒ **不触发 ADR-0016**。
- 读法 B：公共新头 `include/XF/Solver/FamilyState.h` 暴露表结构 —— **排除**：宿主可解引用 ⇒ 直接违反 `LayerCtx.h` 明写的「宿主不得解引用」。
- **倾向 A**。

**D4 挂载点何时变非空（「启用族」的定义）？**
- 读法 A：分析层在**首次分派到某族**前确保表存在（族启用 = 该族被调用过）。
- 读法 B：族入口自己保证（懒分配）⇒ 回到 D2 的分配器问题。
- 读法 C：宿主显式「启用族」公共入口 —— **排除**：与 `XfSolver_AskCtx` 的现有承诺「本入口**不**要求宿主先声明要用哪个族」冲突 ⇒ 须改已冻结头。
- **倾向 A**（与 D2-B 同源：分析层既是分配者也是启用者）。

**D5 跨步复位（不串台）？**
- 事实：故障槽在步首由 `XfFaultCtx_Init(&ctx->fault)` 复位（`Analysis.cpp` :751）⇒ **故障槽不串台**；但**族私有状态不复位**。
- 读法 A：族私有状态**随步复位**（步首清零迭代计数/残差历史）—— 复位者 = 族（私有，无需公共面）。
- 读法 B：随增量复位（更细；一次步内多次尝试 ⇒ 诊断只保留「末次尝试」）。
- 读法 C：随分析存活、只增不减 —— **排除**：`XfConvergeFault` 的 `iterNums` / `residRatio` 会跨步累计，与步末 `MergeStepFault` 覆盖的 `stepId` 口径**自相矛盾**（同一份 fault 里 stepId 是本步、计数是上步的）。
- **倾向 A**（步是公共的记账单位 ⇒ 族私有状态与之对齐）；B 也可行，但必须同时裁定「族入口一次调用 = 一次增量尝试」这一前提。

**D6 跨分析隔离（不串台）？**
- 读法 A：表随**分析**（分析对象的 Arena）⇒ 一分析一表 ⇒ 天然隔离。
- 读法 B：进程级全局表 —— **排除**：`LayerCtx.h` 明写「一分析一 ctx」⇒ 全局表必然串台。
- **倾向 A**（与 D2-B 一致）。

**D7 `familyState` 的类型保持 `void*` 还是改成具体类型？**
- 读法 A：保持 `void*`（内核私有头里 cast）⇒ 公共面**零变化** ⇒ 不触发 ADR-0016。
- 读法 B：改成 `XfFamilyTable*` 且表定义进公共头 —— **排除**（宿主可解引用）。
- 读法 C：改成 `XfFamilyTable*` 但表定义留在内核私有头 ⇒ 公共头要前置声明一个不公开的类型 ⇒ ABI 快照变（指针类别）⇒ **门禁不拦**（挂载点级不冻结类别）但**仍属改已冻结头** ⇒ 需负责人裁定。
- **倾向 A**（零公共面变化是本项最想要的性质）。

**D8 族私有状态与公共故障槽的分工？**
- 读法 A：诊断细节（类别 / 残差 / 迭代数 / 主导自由度）写**公共故障槽**（`XfConvergeFault`，冻结结构体不改）；族私有表只放**族内工作数据**（网格、控制体、能量账、批次缓冲）。
- 读法 B：细节也放私有表 ⇒ 宿主读不到 ⇒ 诊断通道白建。
- **倾向 A**（与 `Fault.h` 头注的分工一致：槽 = 对外诊断；私有表 = 内核工作区）。

**D9 收敛路径的「已检查且无故障」怎么表示？**
- 事实：`XfSolver_ReportVerdict(ctx, XF_STEP_CONVERGED, nullptr)` **已被实现支持**（`Fault.cpp` :89-97：清故障、置 `hasVerdict = 1`）⇒ 裁定 164⑧ 的登记项**已由实现回答**：「已收敛 + 无故障」= `outcome == XF_STEP_CONVERGED && hasFault == 0`。
- 剩余待裁：**族是否必须在收敛时也上报一次**？—— 事实是**必须**（否则 `AskVerdict` 返 `XF_NOT_IMPLEMENTED` ⇒ 分析层 `XF_BAD_PARAM` ⇒ 整步失败，§4.1 约束一）。
- ⇒ 这条**不是读法分歧而是代码事实**；我把它列出来，是因为它**改变了「族侧写槽」的最小形态**（写侧强制 ≠ 只在失败时写）。

**D10 族头散文要不要提「族私有状态」与「fault 通道」？**
- 读法 A：族头散文**不提**（它是内核私有的，宿主不得解引用 ⇒ 宿主无需知道）。
- 读法 B：族头散文**提**「本族的私有状态挂在 ctx 的族私有状态表里（内核私有、宿主不可见）」+「不收敛 ⇒ 写 ctx fault 槽」。
- **倾向 B**（只改散文、不改接口 ⇒ 零 ABI；且它是「公共头是否承诺 fault 槽」这一空白的自然填充点）—— 但这属**散文补正**，须与 §7 的清单同批走。

---

## 6. 需要哪些公共面

### 6.1 结论：**子项② 本身零新增公共面**

| 需要的能力 | 现有承载 | 依据 |
|---|---|---|
| 族侧写槽（写侧） | `Solver/Fault.h` 的 **`XfSolver_ReportVerdict`** | 头注明写 `[INTERNAL]`「调用方是求解层，不是宿主」；且 7 个承载符号**全在 ABI 基线**（§1）⇒ 零 ABI 变化 |
| 读回判定 + 故障 | `Solver/Fault.h` 的 **`XfSolver_AskVerdict`** / **`XfSolver_AskFaultCtx`** | 同上 |
| 按 Analysis 句柄读故障（宿主入口） | `Solver/Convergence.h` 的 **`XfSolver_AskFault`**（裁定 77 已换桩为真 = 只读转发） | `src/Solver/Convergence/Convergence.cpp` :595-615 |
| 族私有状态表 | **内核私有头**（`src/Solver/` 下）⇒ **不进公共面** | D3 / D7 ⇒ 不触发 ADR-0016 |
| 步级记账 | 分析层 `MergeStepFault` 二次合并 | `Analysis.cpp` :401-411 |

⇒ **写侧强制 + 强制 verdict 出参（裁定 73② 路线 C 的 A 写侧与 C 兜底）已由现有公共面全部承载**。

### 6.2 必须走**新头**（ADR-0016）的三处 —— **都不是子项② 的必需项**

| # | 事项 | 为什么必须新头 | 现状 |
|---|---|---|---|
| 1 | **耦合回调边界的 fault 出口**（6 处之 #3 `XfBlockSolveFn`） | 回调返回值是 `int32_t`（非 `XfStatus`）⇒ 无 verdict 出参位置；改已发布签名 = **破坏性变更** ⇒ ADR-0016 ⇒ 新回调 typedef + 新头 | 队列已另立项 **`SOLVER-FAULT-CALLBACK`**（产出 `docs/DEFECTS/evidence/callback_fault_outlet.md`） |
| 2 | **Optimization 的「不可行 vs 不收敛」两码区分** | 一个码承担两义 ⇒ 需两个码 ⇒ 公共面问题（`Core/Status.h` 段内码表 + 族头矩阵） | 裁定 73① 已登记「可能要两个码 ⇒ 公共面问题 ⇒ 另立裁定」 |
| 3 | **宿主观察「族是否已启用 / 私有表是否非空」** | 若要暴露 ⇒ 必须给公共类型 ⇒ 公共头 | **今天无此需求** ⇒ **不做**（公共面只承诺「为空或非空」已够） |

⇒ 另需提醒：若最终选择 D7-读法 C（把 `familyState` 改成具体类型），则 `include/XF/Solver/LayerCtx.h` 属**已冻结头** ⇒ ADR-0016 ⇒ 需负责人裁定 + 走 ABI 流程（`abi.py --accept`）。

---

## 7. 失败矩阵与散文补正清单

### 7.1 对账口径（`tools/prose_matrix_check.py` 自述）

- **PM001** = 散文有·矩阵无（**唯一判红**的类；裁定 162⑤）⇒ 真实契约缺口。
- **PM002** = 矩阵有·散文无 ⇒ 只读 `@return` 的调用方会漏码。
- **PM003** = 矩阵有行·无散文可对账。
- **PM004** = 矩阵**前瞻性列码**·散文未提（**已知约定**，照常打印、**不判红**）。
- `tools/failmatrix.py` 管另一侧：实现返的码 ⇒ 公共头矩阵是否列了（W003）。
- **判红口径**：只有 PM001 判红 ⇒ **PM001 = 0 时对账是绿的**（实测基线：全仓 PM001 0）。

### 7.2 九族逐族清单（**本项只出清单，不改**）

| 族 | 失败矩阵块 | **子项② 落地时**的矩阵改动 | **子项② 落地时**的散文补正 | **撤承诺时（第 4 步）**的矩阵改动 |
|---|---|---|---|---|
| **Fatigue** | 有 | **无**（不承诺该码 ⇒ 不增行） | `XfFatigue_Life` 的 `@note` 补：「不收敛 ⇒ 返回 `XF_OK` 且把结构化故障写进 ctx 的故障槽（`Solver/Fault.h`）；调用方用 `XfSolver_AskVerdict` 读回（判定 + 故障成对解读）」 | `XfFatigue_Life` 行**删** `XF_MATH_NO_CONVERGE`；共同纪律段**删/改**该码那条（:244-245） |
| **Fluid** | 有 | 无 | `XfFluid_Solve` 的 `@note` 同上 | `XfFluid_Solve` 行**删** `XF_MATH_NO_CONVERGE`；**同文件自相矛盾消解**（@return + 矩阵行 vs 共同纪律） |
| **Coupled** | **无 ⇒ 须新建块** | **新建失败矩阵块**（8 个入口）+ 共同纪律段（含标准措辞「数值上『算不出来』（不收敛）**不是状态码**：走 `XfStepOutcome` + `XfConvergeFault`」）| `XfCoupled_Solve` 的 `@note` 补 fault 通道；**#3 `XfBlockSolveFn` / #4 `XfOverset_Create` / #5 `XfCosi_Exchange` 三处按 §3.4 逐处定性后再改**（不是「都改成写槽」） | 新建块时**一次到位**（含 3 处的定性结论）⇒ 避免同一头二次改表 |
| **Explicit** | 有 | 无 | 无（不适用） | 无 |
| **Heat** | 有 | 无 | 无（不纳入不改） | 无 |
| **Transient** | **无 ⇒ 须新建块** | **新建失败矩阵块**（7 个入口）+ 共同纪律段 | `XfTransient_Step` 的 `@note` 补 fault 通道；**`stepInfo` 的「失败计数」语义补一句**（是几次失败？还是哪类？）| 无（不承诺该码） |
| **Spectral** | 有 | 无 | `XfSpectral_Solve` 的 `@note` 补「**双通道**：状态码（LINALG 段）保留，同时写 ctx fault 槽」 | 无（LINALG 段码保留） |
| **Nonlinear** | 有 | 无 | `XfNewton_Solve` 的 `@note` 补 fault 通道；**`report->outcome` 与 ctx fault 槽的关系**（谁优先？两条并行通道怎么读？）| 无 |
| **Optimization** | 有 | 无 | 无 | **不在本批**（裁定 73①：两义未分 ⇒ 另立裁定） |

### 7.3 落地时的门禁判据（口径对账）

1. **矩阵与散文必须同批改**（裁定 163③）⇒ 散文里不再提 `XF_MATH_NO_CONVERGE` 时，矩阵行必须同批删 ⇒ 否则该头既不产生 PM001 也不产生 PM002，但**语义失同步**（须靠人工对账，门禁不拦）。
2. **散文里不得新增未列进矩阵的状态码**（否则 PM001 判红）⇒ 子项② 若要在散文里提码，只能提已在矩阵里的码；fault 通道本身**不引入新状态码**（`Solver/Fault.h` 的四入口已在 ABI 基线且不新增码）⇒ **不产生 PM001**。
3. **新建 `Coupled.h` / `Transient.h` 的块**时，行的码集合必须与各自 `@return` 散文**逐条对齐** ⇒ 否则新建即 PM001/PM002（`Coupled.h` 现有 4 处 `XF_MATH_NO_CONVERGE` 若在撤承诺时改掉，矩阵**同批**改）。
4. **`failmatrix.py` W003**：族开始真返某个码时（例如真返 `XF_BAD_PARAM`），该头矩阵必须已列 ⇒ 本清单按现散文列全，**无需增行**。
5. **不得**为「让门禁安静」而改判据（裁定 163⑥）⇒ 上述只用于**发现真实缺口**，不作「消音」用途。

---

## 8. 与「撤 6 处承诺」的先后顺序

- **裁定 52⑥ 硬约束**：撤 6 处承诺**严禁早于**族侧落地（否则出现「无出口 ⇒ 退化成返 `XF_OK` 伪成功」）。
- **裁定 73④ 的 4 个子项**：① 接线（**已由裁定 77 验收通过**）→ ② **族侧写 fault 槽（本项范围）** → ③ Analysis 兜底检出「族未写 verdict」→ ④ 读端义务。
- ⚠ **子项③ 似已部分兑现**（**须负责人确认**）：`Analysis.cpp` 的 `RunStep` 已有「族返回 `XF_OK` 但 `AskVerdict` 失败 ⇒ `return XF_BAD_PARAM`」这段逻辑（:788-791）⇒ 「族未写判定 ⇒ 整步失败」这条**兜底事实上已生效**。是否等同于子项③「落地」，请负责人核。
- **建议的落地批次顺序（不代裁）**：
  1. **先裁** §5 的 D1–D10（尤其 D1 表形态 / D2 分配者 / D5 复位 / D7 类型）—— 它们决定族私有状态能不能落。
  2. **族侧按族落地**：每族三件套 = 族内写槽 + 单测（断言「族内 `XfSolver_ReportVerdict` 返 `XF_OK`」+「宿主读到判定非空且 `fault.code != XF_CONV_F_NONE`」）+ 门禁回归（`failmatrix` / `prose_matrix_check` / `gen_stub --check`）。
  3. **族侧全部落地后**才进入第 4 步「撤 6 处承诺 + 矩阵/散文同批改」（§7.2 右列）。
  4. **#3 / #4 / #5 三处**在第 4 步前必须先有**逐处定性结论**（§3.4）——它们**不是**「都改成写槽」。

---

## 9. 事实 / 推断分离 与 未确定项

### 9.1 事实（均有命令 + 输出，§1）

1. 九族 9/9 族实现是生成桩；`src/Solver/**` 返 `NO_CONVERGE` 命中 **0**。
2. 九族公共头对 `Solver/Fault.h` / `verdict` 的引用 **0** ⇒ **零族承诺「写 ctx fault 槽」**。
3. 失败矩阵块 **7 有 / 2 无**（`Coupled.h`、`Transient.h`）。
4. 「撤 6 处承诺」**已定位到符号**，与裁定 163①甲 逐条对应；另两处易混项（`XfOpt_Solve`、`XfSpectral_Solve`）**不属清单**。
5. `familyState` 全仓仅 4 类引用点，**唯一写入点是 `ctx->familyState = nullptr;`** ⇒ 挂载点完全未用。
6. **族必须写判定，否则整步失败**（`Analysis.cpp` :788-791 + `Fault.cpp` :143-145）。
7. `XfSolver_ReportVerdict` 支持「已收敛 + 无故障」（`Fault.cpp` :89-97）⇒ 裁定 164⑧ 的登记项已由实现回答。
8. 7 个承载符号**全在 ABI 基线**（各命中 1）⇒ 零 ABI 变化可行。
9. `XF_CONV_F_NONE` 的故障会被 `ReportVerdict` 拒收（`Fault.cpp` :107-109）⇒ 族必须给**有判别力**的类别。
10. `prose_matrix_check` 基线 **PM001 0**（对账是绿的）⇒ 子项② 落地**不要求新增状态码**。

### 9.2 推断（**标出为推断**）

1. 「族私有状态表」宜为**一张表内按族分槽**——依据是三处措辞与门禁测试里的 `XfFamilyTable` 名字，**但无既有代码实现** ⇒ 属推断。
2. `XfFluid_Solve` 的 `steps` 能否以 `0`（语义为「稳态跑到收敛」）当作诚实值 —— 属**语义判断**，本报告不主张。
3. 族私有状态「随步复位」优于「随增量复位」—— 取决于「族入口一次调用 = 一次增量尝试」这一前提是否成立，**该前提未取证**。
4. 9 族的不收敛判据 ↔ `XF_CONV_F_*` 的映射**无任何既有事实**（族全是桩）⇒ 只能等族真实化后逐族复核（与裁定 73 的「诚实边界」一致）。

### 9.3 未确定 / 本项无法取证

1. 九族各自的**真实不收敛判据**与 `XF_CONvergeFault` 类别映射（⇒ 族侧落地的语义工作量在实现期才暴露）。
2. `XfConvergeFault::dominantDof[8]` 在首版**没有任何族能填** ⇒ 诊断只能到「准则级 / 步级」；XF 的「定位到自由度级」卖点在族真实化前**名存实亡**。
3. Optimization 两义的拆分方式（需另立裁定）。
4. `09 篇 §7`（规则表 20 条）正文**未读**（只读了 `Convergence.h` 头注里的引用）⇒ 族内类别 ↔ 规则表的映射未取证。

---

## 10. readScope 偏差声明（读了路权外的哪些文件）

本项的 readScope（`docs/BACKLOG/queue.json` 的 `L8-CTX-FAM-WRITE-SCOPE`）与实际读取的差异：

**在 readScope 内**：`include/XF/Solver/Fault.h`；`include/XF/Solver/LayerCtx.h`；九族族头 `{Transient,Heat,Spectral,Optimization,Nonlinear,Fluid,Coupled,Fatigue}.h`；`src/Solver/Analysis/Analysis.cpp`；`src/Solver/*/Stub.cpp`；`docs/DEFECTS/D-10-dense-rulings.md`（裁定 73 / 77 段，**另读了裁定 163 / 52 / 53 段**）；`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`；`tools/prose_matrix_check.py` 与 `tools/failmatrix.py`（**只读 + 运行，未改**）。

**在 readScope 外（披露）**：

| # | 文件 | 读取方式 | 为什么读 |
|---|---|---|---|
| 1 | `include/XF/Solver/Explicit.h` | **整头读** | ⚠ **九族之一却不在 readScope 的族头列表里** ⇒ 为普查完整性读了整头 |
| 2 | `include/XF/Solver/Convergence.h` | 整头读 | `XfConvergeFault` / `XfStepOutcome` / `XfSolver_AskFault` / 规则表口径 |
| 3 | `include/XF/Solver/Analysis.h` | 部分读（grep + 片段） | `XfStepResult` 无 fault 字段；`XfAnalysisSpec` **只持 `XfMesh`、不持场**；步种类枚举 |
| 4 | `src/Solver/LayerCtx/LayerCtx.cpp` | 整头读 | `familyState = nullptr` 的**唯一写入点** |
| 5 | `src/Solver/Fault/Fault.cpp` | 整头读 | `ReportVerdict` / `AskVerdict` 语义 ⇒ 「族必须写判定」的依据 |
| 6 | `src/Solver/Convergence/Convergence.cpp` | **仅 grep** | `XfSolver_AskFault` 的只读转发实现 |
| 7 | `docs/BACKLOG/queue.json` | 部分读 | 本项的验收口径；`SOLVER-FAULT-CALLBACK` 的立项状态 |
| 8 | `txt/XF/21_架构决策记录.md` | 部分读（grep + 片段） | ADR-0016 原文 |
| 9 | `tools/abi_ptr.py` · `tests/Unit/Gate/TestAbiPtr.py` · `tests/Unit/Solver/TestAnalysis.cpp` · `tests/Unit/Solver/TestLayerCtx.cpp` | **仅 grep** | `familyState` 引用点与 `XfFamilyTable` 名字证据 |
| 10 | `include/XF/Core/Status.h` | **仅经门禁输出间接读到** | 码表行（`XF_SOLVER_*` 预留码登记） |
| 11 | `tools/gen_stub.py` · `tools/unimplscan.py` · `tools/deadopts.py` | **只读运行，未改** | 取基线数字 |
| 12 | `docs/ABI/XF_0.1.0-abi.txt` | **仅 grep** | 7 个承载符号的基线命中数 |

**未读**：`txt/XF/09 篇 §7` 规则表正文（§9.3 第 4 条）。

---

## 11. 声明

- **本项未改任何源文件、头文件、测试、CMake、队列与裁定文档。**
- 本次新增文件仅两个：**本报告** `docs/DEFECTS/evidence/l8_fam_write_scope.md`，以及三个一次性测量脚本 `build/l8_fam_survey.sh` / `build/l8_fam_survey2.sh` / `build/l8_fam_survey3.sh`（`build/` 已在 `.gitignore` ⇒ 不进版本库）。
- **未执行 `git add` / `git commit` / `git push`**；工作树在我成稿前已是干净状态（`a3ae705`），本次未再改动。
- **本报告不代裁**：§4 的族先后顺序、§5 的 D1–D10、§6.2 的三项公共面、§8 的批次顺序，**均留待负责人裁定**；文中「倾向」仅为技术倾向与理由，不构成裁定。
