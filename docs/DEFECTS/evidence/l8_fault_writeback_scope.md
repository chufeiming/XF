# L8 收敛故障回写范围表 + 「强制 verdict 出参」界定（`L8-FAULT-WRITEBACK-SCOPE`）

> **快照**：2026-10-20 14:38–15:0x (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；HEAD = `3b5175f`。
> **工作区状态**：**14:38 首次取证时** `git status --porcelain` **无输出**（干净）；**14:53 复核时**树内出现了**并行写者**的在飞改动：`M src/Solver/Analysis/Analysis.cpp`（mtime 14:53:47）· `M tests/Unit/Solver/TestAnalysis.cpp`（14:48:56）· `?? tools/abi_ptr.py`（**非本项产物**）。⇒ **本报告的唯一产物是本文件**；`Analysis.cpp` 的行号因此**已漂移**（本报告引用的是 **14:53 复核时刻**的实测值，见 §7.5）。
> **性质**：**只出范围与方案，不实现**。本报告**未改任何实现 / 公共头 / CMake / 测试 / 台账**；唯一新增文件是本文件（`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`）。
> **引用口径**：公共头一律以**符号名为主、行号为辅**（行号会随在飞改动漂移）；行号为成稿时刻实测。
> **复现命令**（WSL Ubuntu-26.04；Python 只在 WSL 可用；临时脚本落 `build/`，已 gitignored，**不进仓库**）：
> ```bash
> cd /mnt/e/MiniMax/XF
> sh build/l8_fault_writeback_scope_accept.sh      # 四条验收命令
> sh build/l8_fault_writeback_scope_evidence.sh     # 承诺点 / 矩阵行 / 生产者·消费者图
> sh build/l8_fault_writeback_scope_evidence2.sh    # 正面先例与自相矛盾取证
> sh build/l8_fault_writeback_scope_evidence3.sh    # 各族 out-param 结构体取证
> ```
> **⚠ readScope 偏差声明**：见 §9（读了路权外哪些文件，逐条列出）。
> **⚠ 本报告不代裁**：§4 与 §8 给的是方案对比与建议，**「该怎么做」的裁定权归负责人**。

---

## 0. 结论速览（各一句）

1. **九族清单**：L8 九个求解族 = Fatigue / Fluid / Coupled / Explicit / Heat / Transient / Spectral / Nonlinear / Optimization，共 **31 个 ctx 首参入口**（实测与裁定 172 的登记数**逐项一致**）。
2. **当前就会把「不收敛」降级成状态码的族 = 5 族**（详见 §1.3）：**Fatigue · Fluid · Coupled · Optimization · Spectral**（其中前 4 家用的是 **MATH 段**码 ⇒ 用错段；Spectral 用 **LINALG 段**码 ⇒ 段语义正确、**不在撤承诺清单**）。另有 **Heat** 1 族把不收敛判为 `XF_BAD_PARAM`（按「模型病态」而非「数值结果」定性 ⇒ **归类待裁定**）。**Explicit** 本层不存在不收敛（无迭代）。
3. **九族实现目前全是桩**：实测 `src/Solver/**` 下 `NO_CONVERGE` **0 命中** ⇒ **今天没有任何一族真的会返不收敛码** ⇒ 上述「降级」全部发生在**契约（散文）层**，实现层尚未兑现。
4. **「强制 verdict 出参」有两个可分辨的界定方向**：**写侧强制**（每个不收敛出口必须过 `XfSolver_ReportVerdict`）vs **读侧强制**（每个可能不收敛的入口必须有一条 verdict 出参）。**前者零公共面变化，后者必然 ABI 破坏**（详见 §4）。
5. **ABI 结论**：**零公共面变化可达成**（复用 `Fault.h` / `LayerCtx.h` 已有的 6 个符号，**全部已在 ABI 基线内**）；但**不是自动达成** —— 一旦采纳「给族入口加 verdict 出参」或「给结果结构体加 fault 字段」，**必然 ABI 破坏**（§5）。
6. **3′ 的最要紧一步不是「写 fault」，而是「接线」**：实测 `src/` 中**没有任何代码**把分析的内嵌 `XfSolverCtx` 传给族入口（`Analysis.cpp` 的 `RunStep` 只有一处**注释标记**的接入点）⇒ 不接线则族写不进槽（§6 R1）。
7. **第 4 步撤的 6 处承诺里，有 3 处 ctx 通道覆盖不了**（`XfBlockSolveFn` 回调 / `XfOverset_Create` / `XfCosi_Exchange` —— 前二者不接 ctx、回调返回值不是 `XfStatus`）⇒ **撤之前必须逐处定性**，否则就是撤成伪成功（§6）。

---

## 1. 九族范围表

### 1.1 事实基线（实测，非推断）

| 事实 | 实测值 | 取证 |
|---|---|---|
| 九族 ctx 首参入口总数 | **31**（Fatigue 2 · Fluid 3 · Coupled 2 · Explicit 4 · Heat 4 · Transient 5 · Spectral 4 · Nonlinear 2 · Optimization 5） | `grep -cE "^XfStatus [A-Za-z_]+\(void\* ctx" include/XF/Solver/<族>.h` |
| 九族桩入口总数 | **52**（6+6+8+5+5+7+5+4+6），**全部** `return XF_NOT_IMPLEMENTED;` | 逐族统计 `src/Solver/<族>/Stub.cpp` |
| `src/Solver/**` 返 `NO_CONVERGE` 的实现 | **0 命中** | `grep -rn "NO_CONVERGE" src/Solver/` |
| `XfSolver_ReportVerdict` 的生产者（`src/`） | **仅步驱动 2 处**：`Analysis.cpp` 的 `RunStep`（每次增量尝试 + 终止判定） | `grep -rn "XfSolver_ReportVerdict" src/` |
| `XfSolver_AskVerdict` / `XfSolver_AskFaultCtx` 的消费者（`src/`） | **0 个**（仅单测调用） | `grep -rn "XfSolver_AskVerdict\|XfSolver_AskFaultCtx" src/` |
| `XfSolver_AskFault(void* analysis,…)` | **仍是生成桩**（`src/Solver/Convergence/Stub.cpp`）⇒ Analysis 句柄侧的读端**至今不通** | `grep -rn "XfSolver_AskFault" src/Solver/` |
| `XfSolver_NextAction` / `XfSolver_FaultText` | **已真实化**（`src/Solver/Convergence/Convergence.cpp`）⇒ `solver_fault_outlet.md` §3 判据④ 的「可读级」**已满足** | 同上 |
| 九族失败矩阵块存在性 | Fatigue ✓ · Fluid ✓ · Coupled **✗** · Explicit ✓ · Heat ✓ · Transient **✗** · Spectral ✓ · Nonlinear ✓ · Optimization ✓ | `grep -c "入口失败矩阵"` |
| ABI 基线 | 版本 `0.1.0`，**2541 条**，`abi.py --check` **快照一致** | §7 实测 |

### 1.2 九族逐一（① 拿得到不收敛信息的点 / ② 当前降级成了什么 / ③ 写 ctx fault 槽缺什么）

> ⚠ 共同前提（对九族全部成立）：**九族实现全是桩** ⇒ 下表的「①」是**契约层**的判定点（公共头的 `@return`/`@note` 承诺），**不是**已存在的实现分支。

---

#### ① Nonlinear —— `include/XF/Solver/Nonlinear.h`（**正面先例**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfNewton_Solve(void* ctx, const XfNewtonConfig* cfg, XfField x, XfNewtonReport* report)` |
| ① 拿得到不收敛的点 | **牛顿迭代的收敛判据**：三类容差（`XfNewtonConfig` 的 `forceTol` / `dispTol` / `energyTol`）+ `maxIter` 上限；切割与重试在本函数内部闭环（`@note`）。契约上以 `report->outcome`（`XfStepOutcome`）暴露 |
| ② 当前降级成什么 | **没有降级**。`@return` 明写「**数值不收敛不产生错误码**，只体现于 `report->outcome`」；共同纪律亦写「不收敛不是状态码」⇒ **正面先例**，且是 `solver_fault_outlet.md` §2 丙 点名的「同构先例」 |
| ③ 写 ctx fault 槽缺什么 | ① **无 fault 产出方**（族不产 `XfConvergeFault`）；② 缺**准则 → 码**映射（力残差/位移修正/能量 ⇒ `XF_CONV_F_FORCE_RESIDUAL` / `XF_CONV_F_DISP_CORRECTION` / `XF_CONV_F_ENERGY`）；③ 缺**主导自由度**（`dominantDof[]` 需按归一化残差排序的前 N 个自由度 ⇒ 非牛顿层内部量）；④ 缺**步级记账**（`stepId`/`incId`/`tryNums`/`cutbackCount`/`incSize` 属步驱动，ctx 无此通道）；⑤ `XfNewtonReport` **无 fault 字段** ⇒ 若要把 fault 交给宿主，**只能**走 ctx 槽（`XfSolver_AskFaultCtx`）⇒ 这正是 ctx 通道的用武之地 |

#### ② Transient —— `include/XF/Solver/Transient.h`（**正面先例**；暴露「跨层不可见」缺口）

| 项 | 内容 |
|---|---|
| 主入口 | `XfTransient_Step(void* ctx, const XfNewmarkConfig* cfg, double time, int32_t* stepInfo)` |
| ① 拿得到不收敛的点 | **内部牛顿迭代不收敛 ⇒ 切步重试闭环**（`@note`「牛顿迭代不收敛 ⇒ 切步重试」）⇒ 不收敛发生在**内部**；外层只看到「步长降到下限」 |
| ② 当前降级成什么 | **没有降级**。「时间步降到下限仍不收敛时返回 `XF_OK` 并在 `stepInfo` 中给出失败计数（**数值失败不走状态码**）」⇒ **正面先例** |
| ③ 写 ctx fault 槽缺什么 | ① **内部不收敛被吞掉** ⇒ 瞬态层**看不到 code**（不知是力残差还是能量不达标）；② `stepInfo` 是 `int32_t*` **裸计数** ⇒ 无 verdict 语义（宿主分不清「切了几次」与「为什么停」）；③ 缺 `XfStepOutcome` 出参；④ 缺 fault 写槽；⑤ Transient.h **无失败矩阵块**（但不承诺该码 ⇒ 撤承诺时无矩阵行可改）；⑥ ⚠ **关键缺口**：Newton 层的不收敛信息**对 Transient 层不可见** ⇒ 需 Newton 层把它写进**同一个 ctx 槽**（Newton 与 Transient 共用同一 ctx）⇒ **ctx 通道相对「出参」的独特优势**（跨层传递零新增参数） |

#### ③ Explicit —— `include/XF/Solver/Explicit.h`（**本层不适用**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfExplicit_Step(void* ctx, const XfExplicitConfig* cfg, double time)` |
| ① 拿得到不收敛的点 | **本层不存在**。`@note`「**显式没有迭代**：一步就是一步。所谓『显式不收敛』在本层不存在，不收敛问题只在接触罚与材料返回映射里，以能量异常的形式出现」 |
| ② 当前降级成什么 | **不适用**（无此现象）。`XfExplicit_Step` 的 `XF_BAD_PARAM` 是「实际步长降到下限」+ 诊断给接触穿透信息 ⇒ **不是**不收敛 |
| ③ 写 ctx fault 槽缺什么 | **不构成 3′ 的必做项**（无「不收敛」出口 ⇒ 无 fault 可写）。⚠ 但**接触罚 / 材料返回映射**的不收敛（`XF_CONV_F_CONTACT_STATE` / `XF_CONV_F_CONTACT_CHURN` / `XF_CONV_F_PLASTIC_REMAP`）在本层以**能量异常**形式出现 ⇒ 若要覆盖，须先定「能量异常 ⇒ fault」的**新判据（未裁定）**。⇒ **建议（不代裁）**：3′ 对 Explicit 只做「无 fault 出口」的**事实登记**，不强加写槽 |

#### ④ Heat —— `include/XF/Solver/Heat.h`（**定性存疑，请负责人明确**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfHeat_Step(void* ctx, const XfHeatConfig* cfg, double time)` |
| ① 拿得到不收敛的点 | **时间步降到下限仍不收敛**；辐射项使问题非线性（每步用上一迭代温度更新等效发射率） |
| ② 当前降级成什么 | **`XF_BAD_PARAM`**（状态码）—— 但**理由不同**：「热传导通常线性，不收敛意味着约束/材料病态」⇒ 即把它当**模型非法**（再跑一次也是错的）而非数值结果。⚠ 九族中**唯一**把不收敛判为「模型非法」的族 |
| ③ 写 ctx fault 槽缺什么 | ① 无 fault 写槽；② `XfHeat_Step` **无任何 verdict 出参**；③ Heat.h **有**失败矩阵块（撤承诺时有矩阵行可改）；④ 缺 `XF_CONV_F_*` 映射（最接近 `XF_CONV_F_ENERGY` / `XF_CONV_F_TANGENT_SINGULAR` ⇒ 语义不严格）⇒ ⚠ **归类问题请负责人裁定**：若「不收敛 ⇒ 模型病态」成立 ⇒ Heat **不属** 3′ 必做项；若不成立 ⇒ Heat 需纳入。**本报告不代裁。** |

#### ⑤ Spectral —— `include/XF/Solver/Spectral.h`（**段语义正确 ⇒ 不在撤承诺清单**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfSpectral_Solve(void* ctx, const XfModalConfig* cfg, XfSpectralReport* report)` |
| ① 拿得到不收敛的点 | **迭代未达容差**（`@return`）—— 谱求解的迭代（`XfSpectralReport.iterTotal` / `fallback`） |
| ② 当前降级成什么 | **`XF_LINALG_NO_CONVERGE`**（**LINALG 段**）⇒ **段语义正确**。裁定 165③ 明定：LINALG 段码 = 「迭代未达容差」，**任何编排层可用**（先例 `Linalg/Sparse.h` 的 `XfMat_Solve` 对迭代族返同码）⇒ **不在裁定 163 甲的「撤 6 处」清单内**（台账 S1「扩到 7 处」**不成立**） |
| ③ 写 ctx fault 槽缺什么 | ① 无 fault 写槽；② `XfSpectralReport.status` 是 **XfStatus**（不是 `XfStepOutcome`）⇒ 加字段 = ABI 破坏，走 ctx 槽 = 零破坏；③ 缺 `XF_CONV_F_*` 映射（迭代未达容差 ⇒ 最接近 `XF_CONV_F_ITER_LIMIT`）；④ ⚠ **口径要点**：3′ 若让 Spectral **额外**把迭代未达容差记进 ctx 槽（**附加**而非替换）⇒ 同一处不收敛**两条通道都报** ⇒ 是否允许，需裁定（§8 R5） |

#### ⑥ Fatigue —— `include/XF/Solver/Fatigue.h`（**撤承诺清单内**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg, const char* curveName, XfFatigueResult* result)` |
| ① 拿得到不收敛的点 | **评估不收敛**（`@return`）—— 寿命评估的迭代（临界平面搜索 + 雨流计数循环） |
| ② 当前降级成什么 | **`XF_MATH_NO_CONVERGE`**（**MATH 段 ⇒ 用错段** ⇒ 在撤承诺清单内）。且 Fatigue.h 的共同纪律块**自陈该码「是数值结果，不是内核失败」** ⇒ 与总纲**直接冲突**；同时该头**没有**通用纪律句「不收敛不是状态码」 |
| ③ 写 ctx fault 槽缺什么 | ① 无 fault 写槽；② `XfFatigueResult.status` 是 **XfStatus**（不是 `XfStepOutcome`）⇒ verdict 只能走 ctx 槽（零破坏）；③ 缺 `XF_CONV_F_*` 映射（寿命评估不收敛 ⇒ 最接近 `XF_CONV_F_ITER_LIMIT`）；④ 缺步级记账（ctx 无通道）；⑤ 撤承诺时 **矩阵行 + 解释条须同批改**（裁定 163③） |

#### ⑦ Fluid —— `include/XF/Solver/Fluid.h`（**撤承诺清单内**；**同文件自相矛盾**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfFluid_Solve(void* ctx, const XfFvConfig* cfg, int32_t steps)` |
| ① 拿得到不收敛的点 | **外迭代超限**（`@return`）；收敛判据是**质量残差 + 残差下降率双条件**（`@note`）⇒ ⚠ **九族中唯一有明确双条件判据、且判据与 `XfConvergeFault.residRatio` / `residTolerance` 直接对应的族** ⇒ 唯一能填出 residRatio 的族 |
| ② 当前降级成什么 | **`XF_MATH_NO_CONVERGE`**（MATH 段 ⇒ 用错段 ⇒ 撤承诺清单内）。⚠ **同文件自相矛盾**：`@return` 承诺 + 失败矩阵行列码 ↔ 共同纪律「不收敛**不是**状态码」。另 `@warning`「外迭代不收敛时返回的是合法状态而不是伪成功」—— 该句把状态码称作「合法状态」，与总纲口径相悖 |
| ③ 写 ctx fault 槽缺什么 | ① 无 fault 写槽；② 缺 `XF_CONV_F_*` 映射（外迭代超限 ⇒ `XF_CONV_F_ITER_LIMIT`；若要定位到质量守恒失衡 ⇒ **无对应码**，`XF_CONV_F_ENERGY` 语义最近但不完全）；③ 缺 `residRatio` / `residTolerance` 的**填充口径**（族内有质量残差，但「能量残差」能否归一到 `residRatio` 须定）；④ `XfFluid_AskResidual(..., int32_t* converged)` **已有**一个「是否收敛」出参 ⇒ 可作 verdict 的**读端旁证**，但**不携带 reason** |

#### ⑧ Coupled —— `include/XF/Solver/Coupled.h`（**撤承诺清单内 · 4 处**；含回调边界）

| 项 | 内容 |
|---|---|
| 主入口 | `XfCoupled_Solve(void* ctx, const XfCoupledConfig* cfg, XfBlockSolveFn solve, XfField* fields)` |
| ① 拿得到不收敛的点 | **场间耦合不收敛**（`@return`）—— 块 Jacobian 的收敛判据；**并经回调边界**：子问题不收敛由 `XfBlockSolveFn` 返回（回调 typedef，返回 `int32_t`，**不是 `XfStatus`** ⇒ **回调边界无 verdict 出参位置**；裁定 172⑪ 已把「改回调签名」登记为独立待裁项 `SOLVER-FAULT-CALLBACK`，**不在本裁定范围**） |
| ② 当前降级成什么 | **`XF_MATH_NO_CONVERGE`**（MATH 段 ⇒ 用错段 ⇒ 撤承诺清单内，**4 处中 3 处属本族**）。⚠ Coupled.h **无失败矩阵块** ⇒ 撤承诺时**无矩阵行可改** ⇒ 须**新建矩阵块** |
| ③ 写 ctx fault 槽缺什么 | ① 无 fault 写槽；② 缺 `XF_CONV_F_*` 映射（耦合残差不收敛 ⇒ `XF_CONV_F_ITER_LIMIT`；接触耦合 ⇒ `XF_CONV_F_CONTACT_STATE`）；③ 缺 `contactMode`（`XF_CMODE_*`）来源 ⇒ Coupled 是**唯一**能填 `contactMode` 的族；④ ⚠ **回调边界**：子问题的 fault **无处可写**（回调只返 int32_t）⇒ 唯一的零破坏解法是：**回调返回的码由 `XfCoupled_Solve` 代为转写进 ctx fault 槽**（回调不自己写槽）⇒ ctx 通道的第二个优势（**父层代报**）；⑤ `XfCoupled_Solve` **无任何 out-param** ⇒ 走「出参」路线必须加参数（破坏性）；⑥ ⚠ 本族 4 处承诺中，**`XfOverset_Create`（插值搜索失败）与 `XfCosi_Exchange`（外部模型不收敛）不接 ctx** ⇒ **ctx 通道对这两处不成立**（见 §6） |

#### ⑨ Optimization —— `include/XF/Solver/Optimization.h`（⚠ **清单缺口**）

| 项 | 内容 |
|---|---|
| 主入口 | `XfOpt_Solve(void* ctx, const XfOptConfig* cfg, XfOptResult* result)` |
| ① 拿得到不收敛的点 | **无可行解**（`@return`）—— 头注自述外层「反复试探而永不收敛」 |
| ② 当前降级成什么 | **`XF_MATH_NO_CONVERGE`**（MATH 段 ⇒ 用错段）⇒ ⚠ **不在裁定 163 甲的「6 处」清单内**（清单 = Fatigue 1 + Fluid 1 + Coupled 4）⇒ **清单缺口**：按裁定 165④ 的「**按段语义用码**」规则，Optimization 这一处与那 6 处**是同现象**（L8 承诺 MATH 段码）⇒ 建议负责人裁定是否**扩到 7 处**。且 Optimization.h 的共同纪律同样写「不收敛不是状态码」⇒ **与 Fluid 同型的同文件自相矛盾** |
| ③ 写 ctx fault 槽缺什么 | ① 无 fault 写槽；② `XfOptResult` 有 `status`（XfStatus）/ `feasible` / `iters` ⇒ 缺 `XfStepOutcome` 与 fault；③ 缺 `XF_CONV_F_*` 映射（优化不收敛 ⇒ `XF_CONV_F_ITER_LIMIT`；「无可行解」⇒ 最接近 `XF_CONV_F_LINE_SEARCH`，**语义不严格，待裁定**）；④ Optimization.h **有**失败矩阵块（撤承诺时有矩阵行可改） |

### 1.3 汇总：当前就会把「不收敛」降级成状态码的族（**最要紧的一张表**）

| 族 | 降级成什么 | 状态码段 | 段语义对否 | 在「撤 6 处」清单内 | 契约层 / 实现层 |
|---|---|---|---|---|---|
| **Fatigue** | `XF_MATH_NO_CONVERGE` | MATH | ❌ 用错段 | ✅（第 1 处） | 契约层已承诺 · 实现层是桩（0 命中） |
| **Fluid** | `XF_MATH_NO_CONVERGE` | MATH | ❌ 用错段 | ✅（第 2 处） | 同上 |
| **Coupled** | `XF_MATH_NO_CONVERGE` | MATH | ❌ 用错段 | ✅（第 3–6 处） | 同上 |
| **Optimization** | `XF_MATH_NO_CONVERGE` | MATH | ❌ 用错段 | ⚠ **清单缺口**（建议扩到 7 处） | 同上 |
| **Spectral** | `XF_LINALG_NO_CONVERGE` | LINALG | ✅ 段语义正确 | ❌ **不在清单内**（裁定 165③ 明定） | 同上 |
| **Heat** | `XF_BAD_PARAM` | — | ⚠ 定性为「模型病态」 | ❌ 不在清单内 | 同上；**归类待裁定** |
| **Nonlinear** | —（`XF_OK` + `report->outcome`） | — | ✅ 正面先例 | — | ✅ |
| **Transient** | —（`XF_OK` + `stepInfo` 失败计数） | — | ✅ 正面先例 | — | ✅ |
| **Explicit** | —（本层无迭代 ⇒ 无此现象） | — | ✅ 不适用 | — | ✅ |

**⇒ 直接回答「哪几族」**：**契约层把不收敛降级成状态码的 = 5 族（Fatigue · Fluid · Coupled · Optimization · Spectral）**，另 **Heat** 1 族把不收敛判成 `XF_BAD_PARAM`（定性不同，待裁定）。
**⇒ 但实现层此刻一族都没有**：九族全是桩，`src/Solver/**` 返 `NO_CONVERGE` **0 命中** ⇒ 所谓「降级」目前**只存在于散文**，实现一旦按散文落地就会变成真的（`math_noconverge_scope.md` §3.3 第 2 点「散文层面已排好队」）。
**⇒ 唯一已经在实现层正确表达的族 = Nonlinear + Transient**（`XF_OK` + verdict 出参）。

---

## 2. 公共面现状（承载通道已就位的部分）

| 事实 | 位置（符号名为主） | 对 3′ 的意义 |
|---|---|---|
| `XfSolverCtx` 的**首个数据成员是 `XfFaultCtx fault`**（偏移 0，硬约定） | `include/XF/Solver/LayerCtx.h` | 九族入口的 `void* ctx` **可直接**交给 `XfSolver_ReportVerdict` ⇒ 写的就是本上下文的故障槽（`Fault.cpp` 的 `SlotOf` 取槽方式） |
| `XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault)` | `include/XF/Solver/Fault.h`（**`[INTERNAL]`**：「调用方是求解层，不是宿主」） | **写侧入口已存在**；「强制」若取「写侧强制」⇒ **零公共面变化** |
| `XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict)` | `include/XF/Solver/Fault.h`（**`[STABLE]`**） | **读侧入口已存在**；`src/` 中零消费者 ⇒ 3′ 需补读端（宿主侧或 Analysis 侧转发） |
| `XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault)` | `include/XF/Solver/Fault.h`（**`[STABLE]`**） | 同上；且是**步驱动二次合并**（读回 + 覆盖步级记账 + 再写）的合法通道 |
| `XfSolver_AskFault(void* analysis, const XfConvergeFault** fault)` | `include/XF/Solver/Convergence.h`（`[STABLE]`） | ⚠ **仍是生成桩** ⇒ Analysis 句柄侧读端**至今不通**（裁定 172 解锁项，**未兑现**）⇒ 建议 3′ 顺带真实化（**零 ABI 变化**：入口已在基线，只是实现换真） |
| `XfSolver_NextAction` / `XfSolver_FaultText` | `include/XF/Solver/Convergence.h` | ✅ **已真实化**（`src/Solver/Convergence/Convergence.cpp`）⇒ `solver_fault_outlet.md` §3 判据④「可读级」**已满足** |
| `XfConvergeFault`（15 个 `XF_CONV_F_*` 类别 + `contactMode` + `action` + 步级记账 + `dominantDof[8]` + `actionHint[]`） | `include/XF/Solver/Convergence.h` | **冻结结构体，一律不改**（裁定 164④）⇒ 3′ **只能往里填，不能改它** |
| `XfStepResult`（`outcome` 等）**无 fault 字段** | `include/XF/Solver/Analysis.h` | 裁定 164⑦ 已定「fault 只存 Analysis 内部，公共面零破坏」⇒ 3′ 不动它 |
| `XfSolverCtx_Init` / `XfSolver_AskCtx` | `include/XF/Solver/LayerCtx.h` | ctx 的创建与借用**已就位**；`XfSolver_AskCtx` 由分析层实现（`Analysis.cpp`）⇒ **一分析一 ctx** |

---

## 3. 「强制 verdict 出参」的含义界定

### 3.1 现状：谁能调用 / 谁该调用（实测）

| 入口 | 头标注记 | 合法调用者（头注口径） | `src/` 现状（实测） | 应当调用者 |
|---|---|---|---|---|
| `XfSolver_ReportVerdict` | **`[INTERNAL]`** | 「**层内**专用：调用方是**求解层**，不是宿主」 | **仅步驱动 2 处**（`Analysis.cpp` 的 `RunStep`）；**九族 0 个** | ① 步驱动（**已有**）；② 九族中会产生不收敛的族（Nonlinear / Transient（代 Newton）/ Fatigue / Fluid / Coupled / Optimization / Spectral（可选）/ Heat（待定性）/ Explicit（不适用）） |
| `XfSolver_AskVerdict` | **`[STABLE]`** | 公共读端 | **零消费者**（仅单测） | **宿主**（读回判定）+ **Analysis 侧转发**（裁定 172 解锁项，至今未实现） |
| `XfSolver_AskFaultCtx` | **`[STABLE]`** | 公共读端 | **零消费者**（仅单测） | 同上 + 步驱动二次合并 |
| `XfSolver_AskFault(analysis)` | **`[STABLE]`** | 公共读端（按 Analysis 句柄） | **仍是桩** | Analysis 侧转发到 ctx 槽（裁定 172 解锁项） |

### 3.2 界定方式 **A**：**写侧强制**（每个不收敛出口都必须经过 `XfSolver_ReportVerdict`）

- **含义**：凡「判定为不收敛」的路径，**必须**调用 `XfSolver_ReportVerdict(ctx, outcome, &fault)` 把**判定 + 结构化故障**同刻写进 ctx 故障槽；**禁止**用状态码表达不收敛；**禁止**返回 `XF_OK` 而不写槽。判定对调用方**可见**（经 `XfSolver_AskVerdict` / `XfSolver_AskFaultCtx` 读回）。
- **载体**：**已存在的公共面**（`Fault.h` 四符号 + `LayerCtx.h` 两符号，**全部已在 ABI 基线内**）。
- **代价**：
  1. 宿主必须**主动查槽** ⇒ 「`XF_OK` 即成功」的观感风险仍在（`solver_fault_outlet.md` §2 丙 自陈的「反向风险」）⇒ 须靠单测 + 门禁钉死，**不能靠散文**。
  2. **步级记账无源**：`XfConvergeFault` 的 `stepId`/`incId`/`tryNums`/`cutbackCount`/`incSize` 属步驱动，族不知道 ⇒ 要么填 `-1`（信息损失），要么**步驱动二次合并**（`AskFaultCtx` 读回 → 覆盖记账 → 再 `ReportVerdict`）—— 后者**零公共面变化**，代价是多一次写 + 一个中间态（ctx-confined 单线程 ⇒ 无并发读风险）。
  3. **跨层传递天然成立**（Transient → Newton 共用同一 ctx）⇒ 无需新增参数。
  4. **不产生 ABI 变化** ⇒ **不需要 minor 提升**。
- **适用性**：**对 31 个 ctx 入口全部成立**（只要它们的 ctx 是分析的内嵌 `XfSolverCtx`）。

### 3.3 界定方式 **B**：**读侧强制 / 出参强制**（每个可能不收敛的入口都必须有一条 verdict 出参）

- **含义**：族入口**必须**新增或复用一个**直接出参**承载 verdict（`int32_t* outcome`（`XfStepOutcome`）或结果结构体里的 `outcome` 字段），且该出参**必填**（`NULL` ⇒ `XF_BAD_PARAM`）。
- **载体**：`XfNewtonReport.outcome` 的同构形态（裁定 164② 引为「同构先例」）。
- **代价**：
  1. **改族入口签名 ⇒ ABI 漂移**（`FN` 行变）⇒ 须 **minor 提升 + `abi.py --accept` + 接口评审**（裁定 164④ 明写「三个方案都新增公开符号或改签名 ⇒ 落地时须走 minor 提升 + `--accept`」）。
  2. 与裁定 172④「九族公共入口签名**一字不改**」**直接冲突**（该条是为 5.5 步写的，3′ 是新步骤 ⇒ **规则是否延续需负责人裁定**）。
  3. 与「零公共面变化」目标**直接矛盾**。
  4. 收益：**宿主不必查槽**，verdict 直接到手 ⇒ 观感风险消失；且**调用方不可能漏看**。
  5. 逐族载体不同：有的族有结果结构体可加字段（`XfNewtonReport` / `XfOptResult` / `XfSpectralReport` / `XfFatigueResult`）⇒ 但**加字段同样是 ABI 破坏**（`FL` 行新增；且 `structSize` 语义 = `sizeof` ⇒ 旧二进制的拷贝方**静默破坏**）；有的族无结构体（Heat / Coupled）⇒ 只能加参数。
  6. 须先定「哪些入口会不收敛」的**子集清单**（31 个 ctx 入口里只是子集）。
  7. **回调边界无解**：`XfBlockSolveFn` 返回 `int32_t`（非 `XfStatus`）⇒ 加 verdict 出参 = **改已发布回调签名** ⇒ 破坏性（裁定 172⑪ 已把该问题登记为独立待裁项 `SOLVER-FAULT-CALLBACK`）。
- **变体 B′（零破坏的读侧强化）**：**不加新出参**，而是把「宿主必须读槽」写成**契约义务** ⇒ 实际等价于 A + 一条读端纪律（见 §3.4）。

### 3.4 界定方式 **C**：**A + B 的分层组合**（写侧强制 + 读端义务 + Analysis 侧兜底）

- **含义**：① 写侧 = A（每个不收敛出口必过 `XfSolver_ReportVerdict`）；② 读端**义务化**：宿主在步末**必须**调 `XfSolver_AskVerdict(ctx,&v)`（`Analysis` 侧可在 `RunStep` 末自动做一次，宿主只读 `XfStepResult`）；③ Analysis 侧**兜底**：若判定为「不收敛」但槽内**无 fault** ⇒ 内部判为契约违反。
- **代价**：
  1. 兜底若要**对外**表达 ⇒ `RunStep` 的返回码语义要变（现为「数值不收敛不产生错误码」）⇒ 需裁定（可改为**内部诊断 + 不改返回码**，则对外不可见 ⇒ 兜底价值打折）。
  2. `XfStepResult` **无 fault 字段**（裁定 164⑦）⇒ 宿主要么查槽、要么 Analysis 侧在 `RunStep` 内校验 ⇒ 宿主侧仍需一次读。
  3. 读端义务无强制机制（公共头无「未读 ⇒ 报错」的可能）⇒ 仍是**纪律**而非**机制** ⇒ 需靠单测/文档。
  4. **公共面零变化**（全部用已有符号）。
- **收益**：在**零 ABI 变化**的前提下把「宿主漏看」的风险压到最低；且对 §6 的 3 处无 ctx 载体承诺**不产生新问题**（它们本来就不走 ctx）。

### 3.5 三种界定的对照

| 维度 | A 写侧强制 | B 出参强制 | C 组合 |
|---|---|---|---|
| 公共面变化 | **零** | **必然有**（签名/字段） | **零** |
| ABI | 快照不变 | **破坏** ⇒ minor + `--accept` | 快照不变 |
| 宿主可否漏看 | **可**（不查槽就看不到） | **不可** | 较难但非机制性 |
| 跨层传递（Newton→Transient） | **天然成立** | 需各层各自出参 | 天然成立 |
| 回调边界（Coupled） | 部分成立（父层代报） | **无解**（改回调签名） | 部分成立 |
| 步级记账 | 需二次合并或填 `-1` | 步驱动侧合并（更自然） | 需二次合并 |
| 与裁定 172④「签名一字不改」 | ✅ 不冲突 | ❌ 冲突（需裁定） | ✅ 不冲突 |
| 落地工作量 | 中（九族写槽 + 接线 + 单测） | 中偏大（九族签名 + 评审 + 兼容期） | 中偏大（+ 读端纪律 + 兜底裁定） |

**建议（不代裁）**：若「零公共面变化」是硬约束（裁定 164④ 的精神 + 裁定 172④），则取 **A（或 C）**；若「宿主不可漏看」是硬约束，则取 **B**，并接受 minor 提升 + 接口评审 + 回调边界另立项。
**⚠ 本报告不代裁**：A/B/C 的取舍、是否延续裁定 172④ 的签名纪律、是否把 Optimization 扩进清单 ⇒ **请负责人裁定**。

---

## 4. ABI 影响评估

### 4.1 结论

**零公共面变化可达成** —— 条件是 3′ 满足以下全部四条：

1. **复用已存在的公共符号**，不新增入口：`XfSolver_ReportVerdict` / `XfSolver_AskVerdict` / `XfSolver_AskFaultCtx`（`Fault.h`）· `XfSolverCtx_Init` / `XfSolver_AskCtx`（`LayerCtx.h`）。
   ⇒ 实测：这 6 个符号**全部已在 ABI 基线内**（`docs/ABI/XF_0.1.0-abi.txt`：`XfFaultCtx_Init` / `ReportVerdict` / `AskFaultCtx` / `AskVerdict` 四行连续；`XfSolverCtx_Init` / `XfSolver_AskCtx` 两行连续）。
2. **不改** `XfConvergeFault`（冻结结构体，`structSize` 语义 = `sizeof` + 调用方被要求拷走 ⇒ 改字段 = 静默破坏拷贝方）。
3. **不改** `XfSolverCtx`（公开布局）、**不改** `XfStepResult`（冻结）、**不改**任何族入口签名。
4. **不新增**公共入口。

⇒ 验收判据：`python3 tools/abi.py --check --root .` 仍输出「**快照一致（版本 0.1.0，2541 条）**」。

### 4.2 什么时候**做不到**零变化（必须明说）

| 触发动作 | ABI 后果 | 是否必须 |
|---|---|---|
| 给族入口加 `int32_t* outcome` 等 verdict 出参（界定方式 B） | `FN` 行变 ⇒ **破坏性** ⇒ minor 提升 + `--accept` + 接口评审 | 若选 B 则**必须** |
| 给 `XfNewtonReport` / `XfOptResult` / `XfSpectralReport` / `XfFatigueResult` 加 `fault` 字段 | `FL` 行新增 ⇒ **破坏性**（且 `structSize` = `sizeof` ⇒ 旧二进制拷贝方**静默破坏**） | **不必须**（ctx 槽可替代） |
| 给 `XfStepResult` 加 fault 字段 | 同上；且与裁定 164⑦ 已定「fault 只存 Analysis 内部，公共面零破坏」**冲突** | **不必须** |
| 新增公共入口 | 纯新增 ⇒ 仍需重基线（`abi.py` 对追加也判红） | **不必须**（A/C 不需要） |
| `XfSolver_AskFault(analysis)` 由桩换真转发 | **零变化**（入口已在基线，只是实现换真）⇒ **强烈建议优先做这一件** | — |
| 把族私有状态挂到 `XfSolverCtx::familyState` | ⚠ **ABI 工具看不见**（`abi.py` 的字段类型表不覆盖 `void*` ⇒ 工具盲点，`l8_ctx_impl.md` §6④ 已登记）⇒ 布局变更**不被 ABI 门禁捕获** ⇒ 判据须靠单测 | — |

---

## 5. 与第 4 步（撤 6 处承诺）的关系

### 5.1 将被撤的 6 处（裁定 163①甲 + 裁定 164⑥；行号成稿时刻实测）

| # | 头 | 入口 | 现承诺（`@return`） | 该入口**接不接 ctx** | ctx 通道能否承载 |
|---|---|---|---|---|---|
| 1 | `Solver/Fatigue.h` | `XfFatigue_Life` | `XF_MATH_NO_CONVERGE`（评估不收敛） | ✅ `void* ctx` | ✅ |
| 2 | `Solver/Fluid.h` | `XfFluid_Solve` | `XF_MATH_NO_CONVERGE`（外迭代超限） | ✅ | ✅ |
| 3 | `Solver/Coupled.h` | `XfBlockSolveFn`（**回调 typedef**） | `XF_MATH_NO_CONVERGE`（子问题不收敛，原样透传） | ⚠ 回调返回值是 `int32_t`，**不是 `XfStatus`** | ⚠ **不成立**（回调边界无 verdict 出参位置；改签名 = 破坏性，裁定 172⑪ 已另立项） |
| 4 | `Solver/Coupled.h` | `XfOverset_Create` | `XF_MATH_NO_CONVERGE`（**插值搜索失败**） | ❌ **不接 ctx**（入参是 `XfArena*` + 两个 mesh） | ❌ **不成立** |
| 5 | `Solver/Coupled.h` | `XfCosi_Exchange` | `XF_MATH_NO_CONVERGE`（**外部模型不收敛**，原样透传） | ❌ **不接 ctx**（入参是 `XfCosiLink`） | ❌ **不成立** |
| 6 | `Solver/Coupled.h` | `XfCoupled_Solve` | `XF_MATH_NO_CONVERGE`（场间耦合不收敛） | ✅ | ✅（含**父层代报**子问题 fault） |

⇒ **6 处里只有 3 处（#1 #2 #6）能被 ctx 通道承载**；#3 #4 #5 分别是**回调边界**、**几何搜索失败**、**外部模型失败** ⇒ **不是 XF 的求解步不收敛** ⇒ 必须逐处定性。

### 5.2 撤承诺之前**必须先具备**的（缺一不可）

| # | 前置 | 现状（实测） | 判据 |
|---|---|---|---|
| P1 | **承载实现落地**（裁定 164⑥ 硬约束：撤承诺严禁早于承载落地） | 九族**全为桩**；`src/Solver/**` 返 `NO_CONVERGE` **0 命中** | `solver_fault_outlet.md` §3 的**四条判据**全部可验：头级 grep=0 / 语义级 verdict 非空 / 出口级「写不出 ⇒ `XF_BAD_PARAM`」/ 可读级三入口真实化（**④ 已满足**） |
| P2 | ⚠ **接线**：族入口必须**拿到分析的内嵌 ctx** | 实测 `src/` 中**没有任何代码**把 `&impl->ctx` 传给族入口；`Analysis.cpp` 的 `RunStep` 只有一处**注释标记**的「求解后端接入点」 | 接线后：族调 `ReportVerdict` **返 `XF_OK`**（返回 `XF_BAD_PARAM` 即为槽不可用）⇒ **这是 3′ 最容易被漏掉的一步** |
| P3 | **#3 #4 #5 三处逐处定性** | 未定性 | 每处给出「是否属 XF 的求解步不收敛」的结论；不属者改语义（外部/几何失败另有其码）或走别的承载 |
| P4 | **矩阵与散文同批改**（裁定 163③） | `Fatigue.h` 有矩阵行 + 解释条；`Fluid.h` 有矩阵行；`Coupled.h` **无矩阵块**（须新建）；`Transient.h` 亦无矩阵块（但不承诺该码） | `python3 tools/failmatrix.py --root .` **0 违规**；散文↔矩阵差异计数**逐项不变** |
| P5 | **`XfSolver_AskFault(analysis)` 只读转发真实化**（裁定 172 解锁项） | ⚠ **仍是生成桩** ⇒ 按 Analysis 句柄读故障**至今不通** | 桩摘除 + 单测（转发到 ctx 槽）⇒ **零 ABI 变化** |
| P6 | **同文件自相矛盾消解**（裁定 163③④） | `Fluid.h`：`@return` + 矩阵行 ↔ 共同纪律「不收敛不是状态码」；`Optimization.h`：同型 | 散文自洽 |
| P7 | **口径对账**（裁定 163①乙 / 裁定 164⑥） | `00 篇 §1.1` 与 `Status.h` 头注的**分层限定**、ADR-2「L1 除外」据 `solver_fault_outlet.md` §5 尚未改 | 与实现**并行**，不阻断（`03 篇:41` 已是对的 ⇒ 不改） |

### 5.3 顺序（不得颠倒）

```
3′（写 fault + 强制 verdict）
   ├─ 接线：族入口拿到分析 ctx          ← 最容易漏
   ├─ 九族（可判定的子集）写 fault 槽
   ├─ 读端落地（AskVerdict 消费者 + AskFault(analysis) 转发）
   └─ 单测：注入不收敛 ⇒ XF_OK ∧ verdict 非空 ∧ fault.code != NONE
        ↓（必须在此之后）
4（撤 6 处承诺 + 矩阵/散文同批改）
```

---

## 6. 风险与反向风险

### 6.1 3′ 自身的风险

| ID | 风险 | 后果 | 缓解（建议） |
|---|---|---|---|
| R1 | ⚠ **接线漏**：族入口拿不到分析 ctx | 族写不进槽（`ReportVerdict` 返 `XF_BAD_PARAM`）⇒ 静默失败（直到单测才暴露） | 接线列为 3′ 的**第一个**子项；单测断言「族内 `ReportVerdict` 返 `XF_OK`」 |
| R2 | **步级记账无源**：`XfConvergeFault` 的 `stepId`/`incId`/`tryNums`/`cutbackCount`/`incSize` 属步驱动，族不知道 | fault 定位不到「哪一步哪一增量」⇒ 诊断价值腰斩 | 二选一：族填 `-1`（明示降级）/ **步驱动二次合并**（`AskFaultCtx` 读回 → 覆盖 → 再 `ReportVerdict`；零公共面） |
| R3 | **主导自由度不可得**：`dominantDof[8]` 需按归一化残差排序的自由度 | **任何族当前都没有** ⇒ 首版 `dominantDofNums = 0` ⇒ **「定位到自由度级」这一 XF 卖点名存实亡** | 首版**明示**「只到步级 / 准则级」；自由度级另立项 |
| R4 | **码映射无权威**：族内收敛判据 ↔ 15 个 `XF_CONV_F_*` 无映射表 | 各族自选 ⇒ 语义漂移（`action` 字段同理：裁定 176 口径 α 是「生产方自判」，**权威建议是 `XfSolver_NextAction`**） | 先出一张**映射表**再写代码；`action` 保持 `XF_ACT_NONE`（规则表才是权威） |
| R5 | **双通道并存**：3′ 只写槽、暂不撤承诺 | 同一处不收敛**既**返状态码**又**有 fault ⇒ 两条通道重复报 | 撤承诺前明确「3′ 期间双通道是**过渡态**」；或先撤（风险见 DR4） |
| R6 | **回调边界**：Coupled 的子问题不收敛仍无处可写 | `XfBlockSolveFn` 覆盖不到 | 父层代报（`XfCoupled_Solve` 把回调返回码转写进槽）⇒ 覆盖「父层可见」的那部分；回调自身仍需另立项（`SOLVER-FAULT-CALLBACK`） |
| R7 | **「已检查且无故障」的表示未裁定** | `XF_CONV_F_NONE` 语义是「**调用方不填**」，不是「已检查且确认无故障」⇒ 收敛路径无法在槽里表达该状态 | 只能用 `outcome == XF_STEP_CONVERGED && hasFault == 0` 组合判定 ⇒ 可行，但须把该组合**写进契约**（否则读端无法区分「没查过」与「查过没问题」） |
| R8 | **门禁盲点** | ① `abi.py` 不收 `void*` 字段 ⇒ `familyState` 布局变更不被捕获；② `failmatrix.py` 的 W003 粒度是**头**不是**入口** ⇒ 逐入口的承诺落差不被抓 | 判据落在**单测**上，不靠门禁 |
| R9 | **并行写者 / 行号漂移** | 本报告行号随时会漂 | 引用以符号名为主 |
| R10 | **G-7 双份初始化**（裁定 72 已登记 `L8-CTX-INIT-SINGLE`） | `Analysis.cpp` 的 `InitCtxInPlace` 与公共 `XfSolverCtx_Init` 是两份等价初始化 ⇒ 将来可能漂移（**恰好影响故障槽的初始化**） | 3′ 若要碰 ctx 初始化，须先做 `L8-CTX-INIT-SINGLE` |

### 6.2 反向风险（3′ 的代价 / 不做的后果）

| ID | 反向风险 | 说明 |
|---|---|---|
| DR1 | 若为了「强制 verdict 出参」给族入口加出参 | ⇒ **公共面变化 + ABI 破坏 + minor 提升 + 接口评审** ⇒ 与裁定 172④ 及「零公共面变化」冲突（§3.3 B） |
| DR2 | ⚠ 若 3′ 只做「九族桩真实化」而**不接 fault** | 步驱动 `RunStep` 仍自己造 `XF_CONV_F_ITER_LIMIT` 的占位故障（原因写死为「求解后端未接入」）⇒ **fault 里永远不是真诊断** ⇒ 撤承诺后宿主拿到的是**假诊断** |
| DR3 | 若 3′ 写槽但**不提供读端** | 宿主无路可读（`AskVerdict` 零消费者）⇒ 通道等于没建 |
| DR4 | 若 3′ 之后**立刻撤 6 处** | #3 #4 #5 无 ctx 载体 ⇒ **伪成功**（直接违反裁定 52⑤「写不出故障的路径必须返回 `XF_BAD_PARAM`，绝不降级成 XF_OK」） |
| DR5 | 若让 Spectral **额外**写槽而不改 `@return` | 同一处不收敛两条通道都报 ⇒ 观感上「报告了两件事」，实为一件事（与 §6.1 R5 同源，但 Spectral 是**段语义正确**的族 ⇒ 撤销它反而**丢失**了 LINALG 段的合法表达） |
| DR6 | 若把 Optimization 纳入而负责人只批了 6 处 | 清单与裁定不一致 ⇒ 门禁与文档对不上（⇒ **须先裁定**） |

---

## 7. 实测证据（真实输出，未编造）

### 7.1 四条验收命令（WSL；**首次取证 14:38（工作区干净）** ⇒ 全绿；**成稿前复核 14:57（树内有并行写者的在飞改动）** ⇒ 仍全绿，见 §7.5）

```
$ git rev-parse HEAD
3b5175fd5058e30ef8832f15b681498244d93057

$ git status --porcelain
（无输出）

$ python3 tools/lint.py --root .
lint: 扫描 185 文件，发现 0 处
--- exit=0 ---

$ python3 tools/plancheck.py --root .
plancheck: 扫描 170 文件，发现 0 处
--- exit=0 ---

$ python3 tools/abi.py --check --root .
abi: 快照一致（版本 0.1.0，2541 条）
--- exit=0 ---

$ python3 tools/failmatrix.py --root .
  src/Linalg/Sparse/Csr.cpp:1061: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h）⇒ 头与实现有落差（公共面未承诺该码）
  include/XF/Core/Status.h:207: [已登记] 段内码 `XF_CONSTRAINT_CONFLICT` 未被任何入口失败矩阵引用（…）
  …（共 11 条「已登记」预留码）
failmatrix: 扫描 63 个公共头（42 个含失败矩阵块 / 21 个无块，本门禁不覆盖）/ 状态码登记表 60 码 / 实现文件 17 个
failmatrix: 发现 0 处违规（0）；告警 1 处（W003 1）；登记 11 处（别名 0 项、预留 11 项）
--- exit=0 ---
```

⇒ **四条全绿（exit=0）**。⚠ `failmatrix` 的 W003 1 处与 11 条「已登记」为**既有基线**，非本报告引入（本报告未改任何被扫文件）。

### 7.1b ⚠ 并行写者导致的**门禁抖动**（**与本报告无关**，如实记录）

第一次跑完验收命令后**复跑**时，`plancheck` 一度报 **1 处**：

```
  P004 /mnt/e/MiniMax/XF/src/Solver/Analysis/Analysis.cpp:2: 盒式头缺字段：不变量、线程
plancheck: 扫描 170 文件，发现 1 处
--- exit=1 ---
```

**根因定位（两条独立证据）**：

1. **门禁扫描范围**（`tools/plancheck.py:175-181`）：
   ```python
   for sub in ("include", "src", "tests", "tools"):
       ...
       if f.suffix not in (".h", ".cpp"):
           continue
   ```
   ⇒ `docs/` **根本不在扫描范围**内，且只扫 `.h` / `.cpp` ⇒ **本报告的 `.md` 文件在原理上不可能触发 `plancheck`**。
   （`scan_box` 的判据是「盒式头 8 字段须落在**前 46 行**内」，见 `tools/plancheck.py:126`：`for line in lines[:46]:`）
2. **并行写者证据**：`git status --porcelain` 在该时刻显示
   ` M src/Solver/Analysis/Analysis.cpp`（mtime **14:53:47**）· ` M tests/Unit/Solver/TestAnalysis.cpp`（14:48:56）· `?? tools/abi_ptr.py`；
   而 14:38 首次取证时 `git status --porcelain` **无输出** ⇒ 该文件在两次取证之间被**他人**改写；`Analysis.cpp` 的盒式头字段行号在两次 grep 之间从 47/50 变为 44/46 ⇒ 文件**正在被并行编辑**。

**复核结果（连跑三次）**：

```
=== [1] 连续三次 plancheck（观察并行写者抖动）===
--- 第 1 次 --- plancheck: 扫描 170 文件，发现 0 处
--- 第 2 次 --- plancheck: 扫描 170 文件，发现 0 处
--- 第 3 次 --- plancheck: 扫描 170 文件，发现 0 处
```

⇒ **该 P004 是并行写者在飞改动的瞬态**，现已回到 **0 处**；**与本报告无关**（本报告未改任何 `.h` / `.cpp`）。
⚠ **给负责人的提示**：树内当前存在**并行写者**的在飞改动（`Analysis.cpp` / `TestAnalysis.cpp` / `tools/abi_ptr.py`）⇒ 验收时**行号会漂移**，判据应以**符号名**为准。

### 7.2 承诺点实测（`build/l8_fault_writeback_scope_evidence.sh`）

```
=== [A] L8 各族承诺 XF_MATH_NO_CONVERGE 的 @return 行 ===
include/XF/Solver/Coupled.h:124: * @return XF_OK；子问题不收敛返回 `XF_MATH_NO_CONVERGE`（**原样透传**）。
include/XF/Solver/Coupled.h:168: *         插值搜索失败返回 XF_MATH_NO_CONVERGE。
include/XF/Solver/Coupled.h:198: *         XF_MATH_NO_CONVERGE（**原样透传，让上层决定是否切步**）。
include/XF/Solver/Coupled.h:213: *         XF_MATH_NO_CONVERGE；块矩阵非奇异失败返回 `XF_LINALG_SINGULAR`。
include/XF/Solver/Fatigue.h:172: *         XF_NOT_IMPLEMENTED（MILD）；评估不收敛返回 XF_MATH_NO_CONVERGE。
include/XF/Solver/Fatigue.h:229: *   XfFatigue_Life          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH_NO_CONVERGE    保持原值
include/XF/Solver/Fatigue.h:244: *  · `XF_MATH_NO_CONVERGE` = 寿命评估**不收敛**（`XfFatigue_Life`）—— 数值结果，
include/XF/Solver/Fluid.h:193: *         XF_MATH_NO_CONVERGE（**数值失败：可诊断的结果，不是崩溃**）。
include/XF/Solver/Fluid.h:224:   XfFluid_Solve              XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE 保持原值
include/XF/Solver/Optimization.h:153: * @return XF_OK；参数非法返回 XF_BAD_PARAM；无可行解返回 `XF_MATH_NO_CONVERGE`
include/XF/Solver/Optimization.h:226:   XfOpt_Solve          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE 保持原值

=== [B] 各族失败矩阵块中的 NO_CONVERGE 行 ===
include/XF/Solver/Spectral.h:38: *                        `XF_LINALG_SINGULAR` 与 `XF_LINALG_NO_CONVERGE`（散文
include/XF/Solver/Spectral.h:135: *         `XF_LINALG_SINGULAR`；迭代未达容差返回 `XF_LINALG_NO_CONVERGE`。
include/XF/Solver/Spectral.h:190: *                              XF_LINALG_NO_CONVERGE
include/XF/Solver/Spectral.h:202: *     本表的 `XF_LINALG_NO_CONVERGE` 即属此类）；**SOLVER 段**码 = **制度性留空**

=== [C] 各族是否有失败矩阵块 ===
  Fatigue.h : 入口失败矩阵块=1
  Fluid.h : 入口失败矩阵块=1
  Coupled.h : 入口失败矩阵块=0
  Explicit.h : 入口失败矩阵块=1
  Heat.h : 入口失败矩阵块=1
  Transient.h : 入口失败矩阵块=0
  Spectral.h : 入口失败矩阵块=1
  Nonlinear.h : 入口失败矩阵块=1
  Optimization.h : 入口失败矩阵块=1

=== [D] src/Solver 下真返 NO_CONVERGE 的实现行（期望 0）===
  (0 命中)

=== [E] src/ 下谁调用 XfSolver_ReportVerdict（生产者）===
src/Solver/Analysis/Analysis.cpp:667:        (void)XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);
src/Solver/Analysis/Analysis.cpp:685:    (void)XfSolver_ReportVerdict(ctx, outcome, &finalFault);
src/Solver/Fault/Fault.cpp:25: *  导出:   XfFaultCtx_Init、XfSolver_ReportVerdict、XfSolver_AskFaultCtx、
src/Solver/Fault/Fault.cpp:76:XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault)
src/Solver/LayerCtx/LayerCtx.cpp:31: *      接交给 `XfSolver_ReportVerdict` 时，写的正是本上下文的故障槽。

=== [F] src/ 下谁调用 XfSolver_AskVerdict / AskFaultCtx（消费者）===
src/Solver/Fault/Fault.cpp:25: *  导出:   XfFaultCtx_Init、XfSolver_ReportVerdict、XfSolver_AskFaultCtx、
src/Solver/Fault/Fault.cpp:26: *          XfSolver_AskVerdict
src/Solver/Fault/Fault.cpp:118:XfStatus XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault)
src/Solver/Fault/Fault.cpp:134:XfStatus XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict)
（⇒ src/ 内除定义外零调用）

=== [G] src/Solver 下 XfSolver_AskFault 的定义位置（转发是否真实化）===
src/Solver/Convergence/Convergence.cpp:11: *      **本文件只承担两个纯函数**。第三个入口 `XfSolver_AskFault`（按 Analysis
src/Solver/Convergence/Stub.cpp:23: *  导出:   XfSolver_AskFault
src/Solver/Convergence/Stub.cpp:38:XfStatus XfSolver_AskFault(void* analysis, const XfConvergeFault** fault)

=== [H] 九族 ctx 首参入口计数（裁定 172 登记：31 入口）===
  Fatigue.h : ctx首参入口=2
  Fluid.h : ctx首参入口=3
  Coupled.h : ctx首参入口=2
  Explicit.h : ctx首参入口=4
  Heat.h : ctx首参入口=4
  Transient.h : ctx首参入口=5
  Spectral.h : ctx首参入口=4
  Nonlinear.h : ctx首参入口=2
  Optimization.h : ctx首参入口=5
  合计 = 31

=== [I] 公共面关键符号的 ABI 快照行 ===
1927:FN XfStatus XfSolver_AskFault(void* analysis, const XfConvergeFault** fault);
2193:FN XfStatus XfFaultCtx_Init(XfFaultCtx* ctx);
2194:FN XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault);
2195:FN XfStatus XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault);
2196:FN XfStatus XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict);
2317:FN XfStatus XfSolverCtx_Init(XfSolverCtx* ctx);
2318:FN XfStatus XfSolver_AskCtx(XfAnalysis* ana, XfSolverCtx** ctx);
```

### 7.3 正面先例与自相矛盾实测（`build/l8_fault_writeback_scope_evidence2.sh` 摘要）

```
=== [K] 各族头中 '不收敛' 的自述行 ===
--- Nonlinear.h ---
146: *         **数值不收敛不产生错误码**，只体现于 `report->outcome`。
198: *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
--- Transient.h ---
117: * @return XF_OK；参数非法返回 XF_BAD_PARAM；时间步降到下限仍不收敛时返回
119: * @note 时间步自适应在本函数内部闭环：牛顿迭代不收敛 ⇒ 切步重试。
--- Explicit.h ---
158: * @note **显式没有迭代**：一步就是一步。所谓"显式不收敛"在本层不存在，
159: *       不收敛问题只在接触罚与材料返回映射里，以能量异常的形式出现。
--- Heat.h ---
129: * @return XF_OK；参数非法返回 XF_BAD_PARAM；时间步降到下限仍不收敛返回
130: *         XF_BAD_PARAM（**热传导通常线性，不收敛意味着约束/材料病态**）。
--- Optimization.h ---
237: *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
--- Fatigue.h ---
172: *         XF_NOT_IMPLEMENTED（MILD）；评估不收敛返回 XF_MATH_NO_CONVERGE。
244: *  · `XF_MATH_NO_CONVERGE` = 寿命评估**不收敛**（`XfFatigue_Life`）—— 数值结果，
--- Fluid.h ---
196: * @warning 外迭代不收敛时返回的是合法状态而不是伪成功；调用方必须检查。
232: *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
--- Coupled.h ---
124: * @return XF_OK；子问题不收敛返回 `XF_MATH_NO_CONVERGE`（**原样透传**）。
197: * @return XF_OK；参数非法返回 XF_BAD_PARAM；外部模型不收敛返回
212: * @return XF_OK；参数非法返回 XF_BAD_PARAM；场间耦合不收敛返回
216: * @warning 耦合残差不收敛时返回的是可诊断状态而非伪成功；调用方必须检查。

=== [L] Fluid.h:186-200 上下文（自相矛盾取证）===
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；外迭代超限返回
 *         XF_MATH_NO_CONVERGE（**数值失败：可诊断的结果，不是崩溃**）。
 …
 * @warning 外迭代不收敛时返回的是合法状态而不是伪成功；调用方必须检查。
（⇒ 同文件共同纪律段却写「不收敛不是状态码」⇒ 自相矛盾成立）

=== [Q] 九族 ctx 语义自述 ===
  Fatigue.h:34  *  线程:   疲劳上下文 ctx-confined；材料曲线为只读视图
  Fluid.h:35    *  线程:   求解上下文 ctx-confined；湍流 vtable immutable
  Coupled.h:37  *  线程:   耦合上下文 ctx-confined；块矩阵只读；共仿真链路每链路独占
  Explicit.h:35 / Heat.h:32 / Transient.h:35 / Spectral.h:32 / Nonlinear.h:33 / Optimization.h:34 同型
（⇒ 九族首参 ctx 全部是「层内上下文」语义 B ⇒ 与 XfSolverCtx 同一对象）
```

### 7.4 各族 out-param 结构体实测（`build/l8_fault_writeback_scope_evidence3.sh` 摘要）

```
  Fatigue.h:117:    int32_t  status;        ///< XfStatus 值            ← 非 XfStepOutcome
  Spectral.h:108:   int32_t  status;       ///< XfStatus 值            ← 非 XfStepOutcome
  Optimization.h:125: int32_t  status;     ///< XfStatus 值            ← 非 XfStepOutcome
  Optimization.h:128: int32_t  feasible;   ///< 1 = 最终解可行
  Nonlinear.h:115:  int32_t  outcome;      ///< XfStepOutcome 取值      ← 唯一已是 verdict 语义
  Explicit.h:98:   typedef struct XfExplicitStat { … }  ← 无 outcome / converged 字段
  Coupled.h        ← 无含 outcome/converged 的结构体；XfCoupled_Solve 无任何 out-param
  Heat.h           ← 无结果结构体；XfHeat_Step 无 out-param
  Transient.h      ← stepInfo 为 int32_t*（裸计数，非 XfStepOutcome）；AskResidual 有 int32_t* converged
  Fluid.h          ← AskResidual 有 int32_t* converged
```

---

### 7.5 复核（**14:53 并行写者改动之后**，`build/l8_fault_writeback_scope_recheck.sh`）

```
=== [6] 复核：src/Solver 下 NO_CONVERGE 实现命中数（期望 0）===
0

=== [7] 复核：九族 ctx 首参入口合计（期望 31）===
  合计 = 31

=== [8] 复核：ABI 快照条数与关键符号 ===
abi: 快照一致（版本 0.1.0，2541 条）
2194:FN XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault);
2195:FN XfStatus XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault);
2196:FN XfStatus XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict);
2317:FN XfStatus XfSolverCtx_Init(XfSolverCtx* ctx);
2318:FN XfStatus XfSolver_AskCtx(XfAnalysis* ana, XfSolverCtx** ctx);

=== [3] 复核：ReportVerdict 生产者的当前行号（并行写者可能已移动）===
667:        (void)XfSolver_ReportVerdict(ctx, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);
685:    (void)XfSolver_ReportVerdict(ctx, outcome, &finalFault);

=== [4] 当前工作树状态 ===
 M src/Solver/Analysis/Analysis.cpp        ← 并行写者（14:53:47）
 M tests/Unit/Solver/TestAnalysis.cpp      ← 并行写者（14:48:56）
?? docs/DEFECTS/evidence/l8_fault_writeback_scope.md   ← 本项唯一产物
?? tools/abi_ptr.py                        ← 并行写者（非本项产物，未触碰）
```

⇒ **本报告 §1.1 的全部事实基线在并行写者改动后依然成立**（31 入口 / `src/Solver` 0 命中 / ABI 2541 条一致 / 6 个承载符号全在基线内）；**仅 `Analysis.cpp` 的行号漂移**（`:650/:668` → `:667/:685`），已在 §7.2 中按新值更正。
⇒ **步驱动仍自造占位故障**（复核确认 `MakeFault` 的 `actionHint` 仍写死「求解后端未接入：增量未获求解」，且「求解后端接入点」注释仍在）⇒ §6.2 DR2 的判断成立。

---

## 8. 未能确定 / 不确定项（**不猜**）

1. **Heat 的定性**：把「时间步降到下限仍不收敛」判为 `XF_BAD_PARAM`（模型病态）是否成立 ⇒ 决定 Heat 是否属 3′ 必做项。**本报告不代裁。**
2. **Optimization 是否并入撤承诺清单**（MATH 段码 ⇒ 按裁定 165④ 的「按段语义用码」规则与那 6 处同现象，但**不在**裁定 163 甲的清单内）⇒ **需负责人裁定**（建议扩到 7 处；未裁定前不动）。
3. **Spectral 是否允许「既返 `XF_LINALG_NO_CONVERGE` 又写 ctx fault 槽」**（双通道并存）⇒ **需负责人裁定**。
4. **「强制」的界定取 A / B / C**；是否延续裁定 172④「九族入口签名一字不改」⇒ **需负责人裁定**。
5. **`XfBlockSolveFn` 回调边界**：`SOLVER-FAULT-CALLBACK` 独立立项的进度与本项的边界 ⇒ **需负责人裁定**（本报告不越界）。
6. **步级记账的填充口径**：族填 `-1` 还是步驱动二次合并 ⇒ 影响 fault 的定位价值 ⇒ **需负责人裁定**。
7. **`dominantDof[]` 首版是否恒为 0**：本报告的判断是「任何族当前都拿不到」⇒ 若第一版就要求自由度级定位，则 3′ 的工作量性质改变（需残差向量通道）⇒ **需负责人裁定**。
8. **`00 篇 §1.1` / `Status.h` 头注 / ADR-2 的分层限定是否已改**：`solver_fault_outlet.md` §5 列出这三处待改；本报告未读 `txt/**` ⇒ **未能确定**其当前状态（裁定 164⑥ 明写该项「可与实现并行，不阻断」）。
9. **九族的实际收敛判据细节**（各族的判据公式、阈值、失败分支）**不可从公共头确定**（九族是桩，无实现可读）⇒ 本报告的「① 拿得到不收敛的点」是**契约层**描述，落地时须以族实现为准。

---

## 9. readScope 偏差声明（读了路权外哪些文件）

**指定读范围内（brief 明列，已读）**：
- `include/XF/Solver/Fault.h` · `LayerCtx.h` · `Convergence.h` · `Analysis.h`
- `src/Solver/Analysis/Analysis.cpp`（**只读**）
- `docs/DEFECTS/evidence/solver_fault_outlet.md` · `l8_analysis_impl.md` · `l8_ctx_impl.md`
- `docs/DEFECTS/D-10-dense-rulings.md` 的**裁定 164 / 60 / 72**（另读了**裁定 163 / 53 / 68 / 65 订正**段以确定承诺清单与顺序 ⇒ **同文件内超出点名段落**，在此声明）

**路权外但**为核实事实而只读**的文件（逐条；**均未修改**）**：

| 文件 | 为什么读 | 读取方式 |
|---|---|---|
| `include/XF/Solver/{Fatigue,Fluid,Coupled,Explicit,Heat,Transient,Spectral,Nonlinear,Optimization}.h` | 九族逐一的头文件是本任务的**交付对象本身**（brief 只点名了 `Analysis.h` 作「九族的宿主」） | 全读 + grep |
| `src/Solver/{Fatigue,Fluid,Coupled,Explicit,Heat,Transient,Spectral,Nonlinear,Optimization}/Stub.cpp` | 核实「九族实现是否真返不收敛码」 | 逐族 grep + 计数 |
| `src/Solver/Fault/Fault.cpp` | 核实 `XfSolver_ReportVerdict` 的**真实校验逻辑**（写不出故障 ⇒ `XF_BAD_PARAM`；槽未初始化 ⇒ 拒收） | 全读 |
| `src/Solver/LayerCtx/LayerCtx.cpp` | 核实过渡绑定表是否已迁移、`XfSolverCtx_Init` 的现状 | 全读 |
| `src/Solver/Convergence/Convergence.cpp` + `src/Solver/Convergence/Stub.cpp` | 核实 `NextAction`/`FaultText` 是否真实化、`XfSolver_AskFault(analysis)` 是否仍是桩 | grep + 定点读 |
| `docs/DEFECTS/evidence/math_noconverge_scope.md` | 「6 处承诺」的**原始清单与口径**来源 | 全读 |
| `docs/DEFECTS/evidence/g15_pm001_ledger.md` | 核实「Spectral 是否算第 7 处」的争议 | **仅 grep 命中行** |
| `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 核实 `action` 字段的口径（裁定 176 口径 α） | **仅 grep 命中行** |
| `docs/ABI/XF_0.1.0-abi.txt` | 核实 6 个关键符号**是否已在 ABI 基线内**（零变化结论的依据） | grep |
| `include/XF/Core/Status.h` | 核实 `XF_MATH_NO_CONVERGE` / `XF_SOLVER_NO_CONVERGE` 的段语义与登记 | grep |
| `include/XF/Linalg/Sparse.h` · `include/XF/Math/Tensor.h` · `include/XF/Math/Quadrature.h` · `include/XF/Post/Result.h` | L1 层同名码的使用面（判「L1 保留 / L8 撤」的边界） | **仅 grep 命中行** |
| `src/Core/Service/Status.cpp` | 核实 `XF_MATH_NO_CONVERGE` 的严重级登记 | **仅 grep 命中行** |
| `tests/Unit/Solver/TestSolverFault.cpp` · `TestLayerCtx.cpp` · `TestAnalysis.cpp` | 核实既有单测对 fault 通道的断言口径 | **仅 grep 命中行** |
| `tools/failmatrix.py` | 核实「Coupled.h 无矩阵块」在门禁侧的处置口径 | **仅 grep 命中行** |
| `docs/BACKLOG/queue.json` | 本项的台账条目与历史任务口径（**未改**） | **仅 grep 命中行** |

**未读**：`src/CMakeLists.txt` · `tests/CMakeLists.txt` · `txt/**` · `include/XF/XF.h` · `include/XF/Core/{Entity,Handle,Mem,Diag,Thread}.h`（除 grep 命中行外）。

⚠ **树内的他人在飞改动（非本项产物，一律未触碰）**：`src/Solver/Analysis/Analysis.cpp`（`M`）· `tests/Unit/Solver/TestAnalysis.cpp`（`M`）· `tools/abi_ptr.py`（`??`）⇒ 本项**只新增本文件**，**未改任何其它文件**，**未 `git add` / `commit` / `push` / `stash`**，文件留在工作树待验收。

---

## 10. 建议（**建议不代裁** —— 裁定权归负责人）

1. **界定取「A（写侧强制）」或「C（A + 读端义务）」** ⇒ **零公共面变化 / ABI 快照不变**，且与裁定 172④「九族入口签名一字不改」不冲突。理由：六个承载符号**全部已在 ABI 基线**；`Fault.h` 的 `XfSolver_ReportVerdict` 本就标注 `[INTERNAL]`「调用方是求解层」⇒ 语义与「九族写槽」**完全吻合**。
2. **3′ 的第一个子项应是「接线」**，不是「写 fault」：实测 `src/` 中没有任何代码把分析的内嵌 `XfSolverCtx` 传给族入口 ⇒ 不接线则一切为空转（且故障会以 `XF_BAD_PARAM` 的形式**静默**出现）。
3. **3′ 落地时同步真实化 `XfSolver_AskFault(analysis)` 的只读转发**（裁定 172 解锁项，至今仍是桩）⇒ **零 ABI 变化**，且让宿主有一条「按 Analysis 句柄读故障」的正路。
4. **撤承诺前必须逐处定性 #3 #4 #5**（回调 / `XfOverset_Create` / `XfCosi_Exchange`）⇒ 这三处**不是** XF 的求解步不收敛（分别是回调边界、几何搜索失败、外部模型失败）⇒ 若确认如此，撤的是**措辞**（改语义归位），不是「换一个码」。
5. **请裁定 Optimization 是否并入清单**（建议并入 ⇒ 7 处），以及 **Heat 的归类**、**Spectral 是否允许双通道**。
6. **首版 fault 的能力边界建议明示**：只有**步级 + 准则级**（`dominantDofNums = 0`、`elementMinJac = 0`），自由度级定位另立项 ⇒ 避免「交出的是空壳诊断」。
7. **单测判据**（建议直接沿用 `solver_fault_outlet.md` §3 四判据 + 3 条变异对照）：注入不收敛 ⇒ `ret == XF_OK` ∧ `outcome != XF_STEP_CONVERGED` ∧ `fault.code != XF_CONV_F_NONE`；族内 `ReportVerdict` 返 `XF_OK`（证明接线成立）；突变「族不写槽」⇒ 变红。

---

**（本报告止于此处：只出范围与方案，未改任何实现 / 公共头 / CMake / 测试 / 台账；文件留在工作树待负责人验收。）**
