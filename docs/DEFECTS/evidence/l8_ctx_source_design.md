# L8 层内上下文（`void* ctx`）的公共来源：方案对比与波及面

> **快照**：2026-10-20 12:12–12:58 (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；HEAD = `5e0af54`（`fix(encoding): 17 处 U+FFFD 文本损坏订正…`）。
> **台账**：`docs/BACKLOG/queue.json:2822-2842`（`L8-CTX-SOURCE-DESIGN`，`owner: worker-ctxdesign`，`status: in-flight`，`owns` = 本文件）。
> **任务边界**：**只读设计调研**。本文件是本次交付的**唯一**产物；`include/**`、`src/**`、`tests/**`、`tools/**`、`txt/**`、`docs/**`（除本文件）**一字节未改**（核验见 §8）。
> **⚠ 裁定权归负责人，本报告不代裁。** §4 给出的是**建议**（含理由与反向风险），不是决定。

> **readScope 偏差声明**（先于正文给出，便于审计；**全部为只读，未改一字**）
>
> 台账 readScope（`queue.json:2831-2836`）为 `include/XF/Solver/` · `txt/XF/09_非线性与线性求解设计.md` · `include/XF/Solver/Fault.h` · `docs/DEFECTS/evidence/solver_fault_outlet.md`；任务简报另授权 `docs/DEFECTS/D-10-dense-rulings.md` 与 `docs/BACKLOG/queue.json`。
> **为核实事实而超出 readScope 的文件**（逐项列明「读了什么 / 为什么」）：
>
> | # | 文件 | 为什么必须读 | 用到哪条结论 |
> |---|---|---|---|
> | R1 | `include/XF/Core/Entity.h` | 句柄类型的 **L0 唯一登记点**；不读它就无法判定「新增 ctx 句柄该登记在哪、叫什么、是否与既有名字冲突」 | §1.4、§2.1、§2.3、§6-⑧ |
> | R2 | `include/XF/Core/Handle.h` | `XfHandle` 位布局与 `XF_HANDLE_NULL` 约定 —— 决定「宿主拿到的句柄是什么」 | §1.4、§3 |
> | R3 | `include/XF/Core/Mem.h` | `XfArena` 契约 —— 仓内 14 个 `Create` 的分配惯例来源，决定各方案「谁分配」 | §1.4、§2.1、§3 |
> | R4 | `include/XF/Material/MaterialModel.h` | 仓内**唯一**已存在的「层内 ctx」实体（`XfMatlCtx`）—— 是「层内 ctx」在本仓的语义与命名先例 | §1.4、§6-⑨ |
> | R5 | `include/XF/XF.h` | 版本口径（`XF_VERSION_MINOR` 与「本 minor 内只增不改」的原文）—— 决定各方案的版本号结论 | §2、§4 |
> | R6 | `include/**` 全域扫描 | 核实「**21** 个 `Create`/`Init` 入口」与「`void* ctx` 的全仓分布」两个计数；并发现**第九族** | §1.1、§1.2、§6-① |
> | R7 | `src/Solver/**`（12 个文件：`Fatigue/Stub.cpp` 等 **11** 个 `Stub.cpp` + `Fault/Fault.cpp`） | 核实「ctx 实型今天不存在」与「九族实现全是恒返 `XF_NOT_IMPLEMENTED` 的桩」—— 裁定 164⑧ 与裁定 167⑤① 的事实基础 | §1.3、§5 |
> | R8 | `tools/gen_stub.py` · `tools/abi.py` · `tools/depscan.py` | 核实「新增公共入口的**固定**门禁开销」与「层号表 / 扇出阈值 / ABI 快照记法」—— 否则「波及面」一栏无法量化 | §1.5、§2 |
> | R9 | `docs/ABI/XF_0.2.0-abi.txt` | 核实 ABI 基线的行数与**记法**（`FN`/`EN`/`FL`；`typedef` 记 0 行）—— 否则各方案的「新增 N 条」无法给准 | §1.5、§2 |
>
> 先例同体例：`docs/DEFECTS/evidence/solver_fault_outlet.md:13` 的同名节。

---

## 0. 结论摘要（各一句）

1. **缺口确认，且比登记 A 记的更宽一层**：不是**八**族而是**九**族（`Optimization.h` 另有 5 个 `void* ctx` 首参入口），层内上下文首参入口共 **31** 个（另有 `Fault.h` 3 个）；全仓 **21** 个 `Create`/`Init` 入口**无一**产出层内上下文 —— 登记 A 的两项计数经复核**成立**（§1.1、§1.2）。
2. **缺口在设计资料侧同样成立**：`09 篇` 只在 `:318` / `:1240` 两处伪码里出现内部类型 `xf::SolverCtx`，**无任何公共创建契约**；且 `09 篇 §15.2`「与已冻结接口的缺口」表（`:1404-1418`）**未登记**本项（§6-②）。
3. **裁定 164 的前提确实不成立**：裁定 164② 采纳的「ctx 级 fault 通道」以 ctx 真实存在为前提，而 `src/Solver/**` 九族的实现**全是恒返 `XF_NOT_IMPLEMENTED` 的桩**、**不存在任何 ctx 实型** ⇒ 裁定 167⑧ 登记的「承载体尚不存在」是**硬事实**（§1.3、§5）。
4. **三个方案全部可行但代价悬殊**（§2.4 对比表）：甲（各族各配 `Create`/`Destroy`，18 新入口）**无法满足裁定 164②③ 的「`XfSolver_AskFault(analysis)` 保留为只读转发」**；乙（统一 `Solver/LayerCtx.h`）满足「首字段可验证」但需自行解决「多 ctx ⇒ 转发无唯一目标」；丙（由 `XfAnalysis` 派生）**天然**满足 52②③ 且公共面增量最小（**3~4 FN**），但**不能**让宿主脱离 `XfAnalysis` 单独试算一族。
5. **建议（非裁定）**：取**乙的契约底座 + 丙的归属模型**（`Solver/LayerCtx.h` 定公共基类、首字段 `XfFaultCtx`；唯一实例由 `XfAnalysis` 持有并以借用视图取用），**否决甲**。反向风险见 §4.3，其中最重的一条是**公共面新增 1 个公开结构体 = 1 组新的 `structSize` 冻结负担**（§4.3-①）。
6. **术语歧义是本缺口的成因之一**：`ctx-confined` 一词在仓内被用于**两种互不相干**的语义（§6-④）⇒ 建议在任何裁定中先把这层歧义写死，否则同类缺口会复发。

> **⚠ 编号碰撞警告（必须先读）**：本报告用「甲/乙/丙」编号三个 ctx 来源方案，编号**沿用登记 A `:1529` 的列举顺序**（各族各配 / 统一公共头 / 由 `Analysis` 派生）。但 `docs/DEFECTS/evidence/solver_fault_outlet.md` 另有一套**内容完全不同**的甲/乙/丙（甲 = ctx 无关的 fault sink 通道 · 乙 = L8 各层各配 Analysis 句柄 · 丙 = ctx 级 fault 通道，裁定 164②③ 采纳的就是它的丙）。**引用时必须写全「出处 + 编号」，否则两份报告的「丙」会被混为一谈。**

---

## 1. 现状取证

### 1.1 九族层内上下文的入口全清单（**31** 个族入口 + 3 个 `Fault.h` 入口）

「族入口」= 公共入口**第一参数**为 `void* ctx`、且族头注明该 ctx 为「层内上下文 / ctx-confined」的条目。

| 族 | 头（`include/XF/Solver/`） | ctx 首参入口（行号） | 入口数 | 头注线程口径（行号） |
|---|---|---|---|---|
| Fatigue | `Fatigue.h` | `XfFatigue_Life`（`:171`）· `XfFatigue_CriticalPlane`（`:191`） | 2 | 「疲劳上下文 ctx-confined」（`:34`） |
| Fluid | `Fluid.h` | `XfFluid_BuildCells`（`:178`）· `XfFluid_Solve`（`:193`）· `XfFluid_AskResidual`（`:206`） | 3 | 「求解上下文 ctx-confined」（`:35`） |
| Coupled | `Coupled.h` | `XfCoupled_Solve`（`:219`）· `XfCoupled_AskBlock`（`:232`） | 2 | 「耦合上下文 ctx-confined」（`:37`） |
| Explicit | `Explicit.h` | `XfExplicit_CriticalDt`（`:126`）· `XfExplicit_ApplyMassScaling`（`:142`）· `XfExplicit_Step`（`:158`）· `XfExplicit_AskStat`（`:170`） | 4 | 「求解上下文 ctx-confined」（`:35`） |
| Heat | `Heat.h` | `XfHeat_AskEnthalpy`（`:116`）· `XfHeat_Step`（`:129`）· `XfHeat_ViewFactor`（`:144`）· `XfHeat_AskTemperature`（`:157`） | 4 | 「求解上下文 ctx-confined」（`:32`） |
| Transient | `Transient.h` | `XfTransient_Step`（`:124`）· `XfTransient_AskEnergy`（`:137`）· `XfTransient_ApplyDamping`（`:155`）· `XfTransient_AskResidual`（`:186`）· `XfTransient_NumericalDamping`（`:199`） | 5 | 「求解上下文 ctx-confined」（`:35`） |
| Spectral | `Spectral.h` | `XfSpectral_Solve`（`:136`）· `XfSpectral_AskReport`（`:147`）· `XfSpectral_TakeMode`（`:161`）· `XfSpectral_FreqResponse`（`:174`） | 4 | 「求解上下文 ctx-confined」（`:32`） |
| Nonlinear | `Nonlinear.h` | `XfNewton_Solve`（`:146`）· `XfNewton_AskReport`（`:159`） | 2 | 「求解上下文 ctx-confined」（`:33`） |
| **Optimization** ⚠ | `Optimization.h` | `XfOpt_Solve`（`:155`）· `XfOpt_AskResult`（`:165`）· `XfOpt_AskSens`（`:179`）· `XfSurrogate_Build`（`:195`）· `XfSurrogate_Predict`（`:211`） | **5** | 「优化上下文 ctx-confined」（`:34`） |
| **合计** | 9 族 | — | **31** | — |

⚠ **与登记 A 的偏差（须在裁定中一并订正）**：登记 A（`D-10:1525`）与裁定 164① 列的是**八**族（Fatigue / Fluid / Coupled / Explicit / Heat / Transient / Spectral / Nonlinear），**漏了 `Optimization`** —— 而 `Optimization.h` 同样有 5 个 ctx 首参入口、同样在头注里写「优化上下文 ctx-confined」（`:34`）⇒ **实际是九族、31 个入口**。本报告的全部方案按**九族**核算。

**`Fault.h` 的 3 个 ctx 首参入口**（公共面已有的、依赖 ctx 存在的入口）：
`XfSolver_ReportVerdict(void* ctx, int32_t outcome, const XfConvergeFault* fault)`（`:95`）· `XfSolver_AskFaultCtx(void* ctx, const XfConvergeFault** fault)`（`:108`）· `XfSolver_AskVerdict(void* ctx, XfFaultVerdict* verdict)`（`:121`）。
⇒ 这 3 个入口是**本缺口的直接受害者**：它们的第 1 参数就是宿主**拿不到**的那个 ctx。

**全仓 `void* ctx` 分布（避免把非层内 ctx 混入本议题）**：`include/` 共 23 个文件命中 87 处 `void* ctx`。其中**非**层内 ctx 的 12 处属于另外三种语义，本议题**不涉及**：
- 宿主分配器回调：`Core/Mem.h:60`（`XfAllocFn`）、`:65`（`XfFreeFn`）——「宿主上下文，回调期有效」。
- 事件订阅回调：`Comp/Registry.h`（`XfReg_Subscribe` 的 `void* ctx`）。
- 子问题块求解回调：`Solver/Coupled.h:128`（`XfBlockSolveFn`，头注 `:121` 明写「**由 `XfCoupled_Solve` 传入，回调期有效**」）—— 这是**回调期**上下文，与「层内上下文」不是一回事（§6-⑩）。
- 其余为 `Elem/ElemKernel.h`、`IO/Stream.h`、`Post/Derived.h`、`Math/Quadrature.h`、`Linalg/Backend.h`、`Linalg/Precond.h`、`Runtime/Domain.h`、`Core/Diag.h`、`Core/Thread.h`、`Mesh/Symmetry.h` 的回调/内核内部 ctx。

### 1.2 21 个 `Create`/`Init` 入口：无一产出层内上下文

全仓 `include/**` 的 `Create`/`Init` 公共入口**恰为 21 个**（逐条核出，登记 A 的计数**成立**）：

| # | 入口 | 位置 | 首参 / 产出 | 是否层内 ctx |
|---|---|---|---|---|
| 1 | `XfArena_Create` | `Core/Mem.h:127` | `(size_t hintBytes, XfArena** arena)` | ✗ 分配器 |
| 2 | `XfPool_Create` | `Core/Thread.h:123` | `(const XfParallelConfig*, XfPool**)` | ✗ 线程池 |
| 3 | `XfSession_Create` | `Runtime/Session.h:99` | `(const XfSessionCfg*, XfSession*)` | ✗ 会话 |
| 4 | `XfEigen_Create` | `Linalg/Eigen.h:241` | `(XfArena*, …, XfEigen*)` | ✗ 特征解算器 |
| 5 | `XfMat_CreatePattern` | `Linalg/Sparse.h:263` | `(XfArena*, …)` | ✗ 矩阵 |
| 6 | `XfPrecond_Create` | `Linalg/Precond.h:297` | `(XfArena*, …)` | ✗ 预条件子 |
| 7 | `XfOrder_Create` | `Linalg/Ordering.h:173` | `(XfArena*, …)` | ✗ 排序 |
| 8 | `XfMesh_Create` | `Mesh/Mesh.h:210` | `(XfArena*, …)` | ✗ 网格 |
| 9 | `XfField_Create` | `Field/Field.h:109` | `(XfArena*, …)` | ✗ 场 |
| 10 | `XfBoundary_Create` | `Field/Boundary.h:106` | `(XfArena*, …)` | ✗ 边界集 |
| 11 | `XfLoad_Create` | `Form/Load.h:102` | `(XfArena*, …)` | ✗ 载荷集 |
| 12 | `XfAssembly_Create` | `Form/Assembly.h:85` | `(XfArena*, …)` | ✗ 装配器 |
| 13 | `XfConstraint_Create` | `Form/Constraint.h:102` | `(XfArena*, …)` | ✗ 约束集 |
| 14 | `XfContact_Create` | `Form/Contact.h:228` | `(XfArena*, …)` | ✗ 接触对 |
| 15 | `XfMatl_Create` | `Material/MaterialModel.h:307` | `(XfArena*, …)` | ✗ 本构实例 |
| 16 | `XfMatl_InitState` | `Material/MaterialModel.h:353` | `(XfMatl, XfMatlCtx*, …)` | ✗ 本构**状态**初始化 |
| 17 | `XfResult_Create` | `Post/Result.h:117` | `(XfArena*, …)` | ✗ 结果集 |
| 18 | `XfOverset_Create` | `Solver/Coupled.h:174` | `(XfArena*, XfMesh, XfMesh, …)` | ✗ 重叠网格域 |
| 19 | `XfCosi_Create` | `Solver/Coupled.h:189` | `(const XfCosiCfg*, XfCosiLink*)` | ✗ 共仿真链路 |
| 20 | `XfAnalysis_Create` | `Solver/Analysis.h:134` | `(const XfAnalysisSpec*, XfAnalysis**)` | ✗ **整场分析**（非层内 ctx） |
| 21 | `XfFaultCtx_Init` | `Solver/Fault.h:81` | `(XfFaultCtx*)` | ✗ **只初始化故障槽**，不产出 ctx |

⇒ **登记 A 的结论成立**：**没有一个入口产出层内上下文**。唯一的 `XfAnalysis_Create` 产出 `XfAnalysis*`（`Analysis.h:134`），登记 A 已正确指出它**不是**层内 ctx。
⇒ 特别地，`XfFaultCtx_Init`（`Fault.h:81`）**只把 `XfFaultCtx` 的槽清零**，它**不创建 ctx**（头注 `:78`：「本入口**不分配内存**：故障槽是定长内嵌的」）⇒ 裁定 167① 落地的 `Fault.h` **没有**顺手解决 ctx 来源问题，它**依赖**本项裁定。

**分配惯例（对方案设计有直接影响）**：21 个里有 **14 个**以 `XfArena* arena` 为**第一参数**（表中 #1、#4~#15、#18）⇒ 「**由调用方给 arena、库在其上分配**」是本仓的**主流分配形态**；剩余 7 个是「库自建」（#2、#3、#19、#20、#21）或「调用方给结构体、库填充」（#16、#19）。
⇒ **本仓的 `Create` 惯例并非单一形态**，这正是 §2 各方案必须逐一定「谁分配、谁释放」的原因。

### 1.3 实现侧：ctx 的实型今天**不存在**，九族实现全是桩

- `src/Solver/` 下共 **12** 个文件：`Fatigue/Stub.cpp`、`Fluid/Stub.cpp`、`Coupled/Stub.cpp`、`Explicit/Stub.cpp`、`Heat/Stub.cpp`、`Nonlinear/Stub.cpp`、`Optimization/Stub.cpp`、`Spectral/Stub.cpp`、`Transient/Stub.cpp`、`Analysis/Stub.cpp`、`Convergence/Stub.cpp` 共 **11** 个 `Stub.cpp` + **1** 个真实实现 `Fault/Fault.cpp`。
- 桩的语义（`src/Solver/Fatigue/Stub.cpp:6`、`:14-16`、`:25`）：**恒返回 `XF_NOT_IMPLEMENTED` 且不写出参**；例：`XfFatigue_Life(void* ctx, …)` 的桩体（`:57-61`）只 `(void)ctx;` 后 `return XF_NOT_IMPLEMENTED;` ⇒ **ctx 参数连类型都没被检查**。
- ⇒ 与裁定 167⑤①（`D-10:1357-1358`：「**L8 三层 `ctx` 的实型今天并不存在** —— `src/Solver/*/` 的 11 个子目录**全是 Stub.cpp**，无任何内部 ctx 定义，`xf::SolverCtx` 只存在于设计资料伪码」）**一致**；本报告把该事实从「三层」扩到**九族**并复核了行号。
- ⇒ 裁定 167⑧（`D-10:1383-1387`）登记的「**承载体尚不存在**」= **硬事实**，不是保守表述。

### 1.4 仓内已有的四条可复用先例（**引用而非重造**）

| 先例 | 位置 | 对本议题的价值 |
|---|---|---|
| **同层同形态的完整 `Create`/`Destroy` 对** | `Solver/Coupled.h:174` `XfOverset_Create(XfArena*, XfMesh, XfMesh, …)` ↔ `:240` `XfOverset_Destroy(XfOverset*)`；句柄登记于 `Core/Entity.h:113`（`typedef XfHandle XfOverset;`） | **L8 层内已有一套「arena 分配 + 显式 Destroy + L0 登记不透明句柄」的完整范式** ⇒ 甲/乙/丙的公共面改动**有可直接对标的模板** |
| **句柄纪律：实体句柄一律不透明、登记在 L0 唯一点** | `Core/Entity.h:9-32`（头注「实体句柄的类型声明属于 L0，不属于拥有该实体的层」）、`:34-40`（导出清单）、`:104-115`（L8 段） | 决定 ctx 若为句柄 ⇒ 必须在 `Entity.h` 登记、且**布局私有**；与 §2.1 的「首字段可验证」构成张力 |
| **Arena 作用域分配器** | `Core/Mem.h:108-109`（不透明）、`:127`（`XfArena_Create`）、`:135`（`XfArena_Destroy`）、`:125`（「Arena 对象本身由 XF 堆分配、须经 `XfArena_Destroy` 释放」） | 「谁分配/谁释放」的**仓内标准答案**（库分配、显式 Destroy、arena 作用域回收） |
| **仓内唯一的「层内 ctx」实体：`XfMatlCtx`** | `Material/MaterialModel.h:142-151`（结构体：首字段 `XfArena* arena`（`:144`）· `XfMatlStore* state` · `param` · `unitTol` · `pointId` · `domainId`）；用作入参于 `:322`、`:339`、`:353`、`:382`；头注 `:37`「XfMatl 实例 ctx-confined（每域一份）」 | **命名与语义先例**：本仓的「ctx」是**调用方分配的结构体**（不是句柄），且**自带 arena 引用** ⇒ 本议题的 ctx 命名**不得**再用 `…Ctx` 而不区分（§6-⑨） |

**另两条相关的既有事实**：
- `XfSolver_AskFault(void* analysis, const XfConvergeFault** fault)`（`Solver/Convergence.h:157`）**绑死 Analysis 句柄**；其线程口径「immutable（故障对象随**分析**存活）」（`:37`）、视图随分析销毁失效（`:152`）⇒ **它的归属是 Analysis，不是 ctx**。
- 裁定 164②③（`D-10:1213`）已承诺：「`XfSolver_AskFault(analysis)` 保留为**只读转发** ⇒ **读端零破坏**」⇒ **本议题的方案选择受这条承诺约束**（这是 §2.4 的关键判别轴，§5 展开）。

### 1.5 门禁与 ABI 的**固定**开销（所有方案共同承担）

- **ABI 快照记法**（**0.1.0 快照** · 当时实测）：`docs/ABI/XF_0.1.0-abi.txt` 共 **2536** 行（`wc -l`），其中 `FN` 行 **433** 条、`FL` 行 **1176** 条；**`typedef` 记 0 行**（实测 `grep -c typedef` = 0）⇒ **新增不透明句柄 typedef = ABI 中性**；新增公开结构体 = 每个字段 1 条 `FL`。⚠ **该基线文件已不在仓内**（2026-10-20 起改名）⇒ 现行为 `docs/ABI/XF_0.2.0-abi.txt`（2688 行 / `FN` 450 / `FL` 1262 / `typedef` **1** 行· `:2125`）⇒ 「typedef 记 0 行」这条**已不适用于现行基线**（裁定 190 纪律：D 轴覆盖「结论数字」⇒ 此处保留原值 + 就地旁注，不改结论）。
  - **交叉验证**：`Solver/Fault.h` 落地时的增量为 4 `FN` + `XfFaultCtx` 5 字段 + `XfFaultVerdict` 6 字段 = **15 行**，与裁定 168②（`D-10:1410-1411`「2521 → **2536** 条（**+15**、0 删除）」）**逐条吻合** ⇒ 计数口径可信。
- **版本口径**：`include/XF/XF.h:41-43`「本 minor 内**只增不改**公共头签名——任何需要改签名的发现都记入 `txt/XF/22_接口先行与头文件冻结计划.md` 的批次台账，**不得就地改签名**」；`XF_VERSION_MINOR` = 1（`:44`）⇒ **0.1.0 内只允许纯新增**；0.1.0 **未发布** ⇒ 同 minor 内重基线是既有做法（裁定 167③ / 56②：2466 → 2495 → 2521 → 2536）。
- **桩同步门禁**：`tools/gen_stub.py --check`「**桩与头不同步即判红**；缺失与多余都要点名」（`gen_stub.py:8`、`:1095`）⇒ **任何新增公共入口都必须同步生成桩或真实实现**（并由负责人做 `src/CMakeLists.txt` 接线，裁定 167④ 的先例）。
- **层与扇出**：`tools/depscan.py:34-48` 的层号表（`Core`=0 … `Solver`=8 … `IO`=12）是唯一事实源；`:51-52` 扇出**软阈 12 / 硬阈 20**（`02 篇 §4`）⇒ 新增统一头会让 9 个族头各 +1 include，**必须实测扇出**（本报告未跑 `depscan`，见 §8）。

---

## 2. 三个候选方案

> **共同前提**（三条硬约束，来自既有裁定，不是本报告新立）：
> ① **只增不改**：`XF.h:41-43` + 裁定 167③ ⇒ 三个方案**都不得改任何已发布入口的签名**；
> ② **冻结结构体一律不改**：`XfConvergeFault`（`Convergence.h:125-144`）与 `XfSolverOpts`（调用方分配、`structSize` 属 ABI）⇒ 裁定 164④；ctx 若需扩展 ⇒ **新建头**（ADR-0016 的成例：`Linalg/Dense.h`）；
> ③ **ctx 首成员必须是 `XfFaultCtx`**：裁定 167⑥④（`D-10:1376-1377`）已把它「**入契约**」，`Fault.h:56` 写明「**层内上下文的首字段**：硬约定，不是巧合」，`Fault.h:58` 给出 `structSize` 运行期校验位。

### 2.1 甲：各族各配 `Create`/`Destroy`（**九族 × 2 = 18 个新入口**）

- **形态**：每个族头各加两个入口，形如
  `XfStatus XfFatigue_Create(XfArena* arena, const XfFatigueConfig* cfg, XfFatigueCtx** out);`
  `void XfFatigue_Destroy(XfFatigueCtx* ctx);`
  九族同理（Fatigue / Fluid / Coupled / Explicit / Heat / Transient / Spectral / Nonlinear / Optimization）。ctx 的类型按「不透明句柄」登记在 `Core/Entity.h` 的 L8 段（`:104-115`）。
- **公共面改动清单**（逐头）：

  | 头 | 新增入口 | 类型 | 签名 | 备注 |
  |---|---|---|---|---|
  | `Solver/Fatigue.h` | `XfFatigue_Create` / `XfFatigue_Destroy` | `XfFatigueCtx` | `(XfArena*, const XfFatigueConfig*, XfFatigueCtx**)` / `(XfFatigueCtx*)` | 句柄登记 `Entity.h` L8 段 |
  | `Solver/Fluid.h` | `XfFluid_Create` / `XfFluid_Destroy` | `XfFluidCtx` | 同上（`const XfFvConfig*`） | |
  | `Solver/Coupled.h` | `XfCoupled_Create` / `XfCoupled_Destroy` | `XfCoupledCtx` | 同上（`const XfCoupledConfig*`） | 头内已有 `XfOverset`/`XfCosiLink` 两个 Create 家族 |
  | `Solver/Explicit.h` | `XfExplicit_Create` / `XfExplicit_Destroy` | `XfExplicitCtx` | 同上（`const XfExplicitConfig*`） | |
  | `Solver/Heat.h` | `XfHeat_Create` / `XfHeat_Destroy` | `XfHeatCtx` | 同上（`const XfHeatConfig*`） | |
  | `Solver/Transient.h` | `XfTransient_Create` / `XfTransient_Destroy` | `XfTransientCtx` | 同上（`const XfNewmarkConfig*`） | |
  | `Solver/Spectral.h` | `XfSpectral_Create` / `XfSpectral_Destroy` | `XfSpectralCtx` | 同上（`const XfModalConfig*`） | |
  | `Solver/Nonlinear.h` | `XfNewton_Create` / `XfNewton_Destroy` | `XfNewtonCtx` | 同上（`const XfNewtonConfig*`） | |
  | `Solver/Optimization.h` | `XfOpt_Create` / `XfOpt_Destroy` | `XfOptCtx` | 同上（`const XfOptConfig*`） | |
  | `Core/Entity.h` | — | 9 个 `typedef XfHandle Xf…Ctx;` | — | **L0 唯一登记点**；`typedef` **不入 ABI 快照**（实测 0 行） |

  ⇒ **已发布入口的签名改动数 = 0**（全部为新增）⇒ 满足约束 ①。
- **ABI 影响**：
  - 新增 **`FN` 18 条**（9 × 2）。
  - 新增 **`FL` 0 条**（若 ctx 是不透明句柄）⇒ **共 18 条**快照增量。
  - 版本号：**不提升**，保持 `0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 167③）⇒ **须重基线** `docs/ABI/XF_0.1.0-abi.txt`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为准）。⚠ **历史计划文本**：该基线已于 2026-10-20 改名为 `docs/ABI/XF_0.2.0-abi.txt`（现 2688 行）⇒ 原推断值保留不改（改它 = 改写当时的决策推理）。
  - ⚠ 若改用**公开结构体**承载各族 ctx（为让「首字段 = `XfFaultCtx`」在公共面可验证）⇒ 每族 ctx 的字段各 1 条 `FL` ⇒ 增量 = 18 + Σ(各族 ctx 字段数)，**远大于 18**。
- **生命周期与线程口径**：
  - 分配：**库分配**（`XfArena*` 由宿主给，库在其上分配 ctx 主体）+ 宿主给 arena（14/21 仓内主流形态，§1.2）。
  - 释放：宿主显式调 `Xf…_Destroy`；arena 作用域内的临时量随 arena 回收。
  - 宿主取句柄：`Xf…_Create(arena, cfg, &ctx)` 的出参。
  - 并发：**ctx-confined**（各族头注已如此声明）⇒ 一个 ctx 只在一个线程使用；**跨族并发不受限**（各族 ctx 互不相干）。
- **对裁定 164 前置的满足情况**：
  - ✅ ctx **真实存在**、宿主**拿得到** ⇒ 裁定 164② 的前提成立。
  - ⚠ **「首字段是 `XfFaultCtx`」只能在公共面「不可见」**：若 ctx 是不透明句柄，则 `Fault.h:56` 那条「硬约定」**无法由任何公共面代码验证**（只能由内核 `reinterpret` + `structSize` 运行期校验，`Fault.h:58`）⇒ 契约**悬空**（§6-⑤）。
  - ❌ **不满足裁定 164②③**：`XfSolver_AskFault(analysis)`（`Convergence.h:157`）要「转发到 ctx 槽」⇒ 需要 **analysis → 唯一 ctx** 的映射；甲下宿主持 **9 个** ctx、Analysis 不知道它们 ⇒ **要么破坏该已裁承诺，要么给 Analysis 加一张「ctx 注册表」**（新增公共面 + 新增生命周期表 + 新增注销路径）⇒ 甲的代价远不止 18 条。
- **反向风险**：
  1. **9 套平行生命周期口径**（9 × Create/Destroy、9 套参数形状）⇒ 长期维护面最大，且每族新增能力都要同步两处（Create 的参数 + 族入口的 ctx 来源）。
  2. **公共面 9 个新句柄名 + 9 个 `Entity.h` 登记** ⇒ `Entity.h` 的 L8 段从 5 个膨胀到 14 个（`Entity.h:104-115`）。
  3. **与「一分析一 ctx」的直觉相悖**：多 ctx ⇒ `XfSolver_AskFault(analysis)` 的转发承诺无法兑现（裁定 164②③ 被迫重开）。
  4. **宿主侧伪代码冗长**（9 次 Create + 9 次 Destroy + 顺序约束），与「宿主只管一个分析」的编排模型不合。

### 2.2 乙：统一层内上下文公共头 `Solver/LayerCtx.h`（**基类 + 各族在其上扩展 + 统一 `Create`/`Destroy`**）

- **形态**：**新建** `include/XF/Solver/LayerCtx.h`，定义
  - **公共基类** `XfSolverCtx`：首字段 `XfFaultCtx fault;`（直接满足裁定 167⑥④，**公共面可见可验证**）+ 通用字段（`XfArena* arena`、当前步/增量引用、域号等）；
  - **统一入口** `XfSolverCtx_Create(...)` / `XfSolverCtx_Destroy(...)`（+ 可选 `XfSolverCtx_Init`）；
  - **各族扩展**：各族头 include `LayerCtx.h`，定义 `typedef struct XfFatigueCtx { XfSolverCtx base; …族状态… } XfFatigueCtx;` 并提供 `XfFatigue_Create/Destroy`。
  - ⚠ **不可行形态（须排除）**：把 9 个族的扩展结构体**全部**塞进 `LayerCtx.h` ⇒ 该头必须 include 9 个族头 ⇒ **循环依赖**（族头要 include 它）⇒ 不可编译。
- **公共面改动清单**（逐头）：

  | 头 | 改动 | 入口 / 类型 | 签名 | 备注 |
  |---|---|---|---|---|
  | `Solver/LayerCtx.h`（**新**） | 新增 | `XfSolverCtx` | 公开结构体，首字段 `XfFaultCtx fault` | 依赖 `Core/Status.h`、`Core/Handle.h`、`Core/Mem.h`、`Solver/Fault.h`（**全为 L0 + 同层 L8 ⇒ 不触发 depscan D001**，依据 `depscan.py:34-48`） |
  | `Solver/LayerCtx.h` | 新增 | `XfSolverCtx_Create` / `XfSolverCtx_Destroy` | `(const XfSolverCtxSpec*, XfSolverCtx**)` / `(XfSolverCtx*)` | |
  | `Solver/{Fatigue,Fluid,Coupled,Explicit,Heat,Transient,Spectral,Nonlinear,Optimization}.h`（9 个） | ① 各 +1 include（`Solver/LayerCtx.h`）② 各 +1 扩展结构体 ③ 各 +2 入口 | `Xf…Ctx` / `Xf…_Create` / `Xf…_Destroy` | 同甲 | **+9 include ⇒ 须实测扇出（软阈 12 / 硬阈 20，`depscan.py:51-52`）** |
  | `Core/Entity.h` | 0（若各族 ctx 是**公开结构体**而非句柄） | — | — | **本方案与「实体句柄一律不透明」（`Entity.h:9-32`）存在张力**（§4.3-②） |

  ⇒ **已发布入口的签名改动数 = 0** ⇒ 满足约束 ①。
- **ABI 影响**：
  - 新增 **`FN`**：`LayerCtx.h` 2~3 条 + 9 族 × 2 = 18 条 ⇒ **共 20~21 条**。
  - 新增 **`FL`**：`XfSolverCtx` 字段数 + Σ(9 族扩展结构体字段数)（内嵌的 `XfFaultCtx` 5 字段计入 `XfSolverCtx`）⇒ **不确定，且显著大于甲**。
  - 版本号：**不提升**（纯新增）⇒ 须重基线。
- **生命周期与线程口径**：
  - 分配：**库分配**（`XfArena*`）；各族 `Create` 内部先建基类再挂族扩展 ⇒ **单一所有权点**（各族 `Destroy` 释放自己的扩展；基类随扩展一并释放）。
  - 释放：宿主调各族 `Destroy`（基类 `Destroy` 只在「未挂族扩展」的裸基类场景使用 ⇒ **需明确「裸基类 Create 是 [INTERNAL]」**，否则出现两条释放路径）。
  - 宿主取句柄：各族 `Create` 出参。
  - 并发：**ctx-confined**（一 ctx 一线程）；**若各族共用同一基类实例**（见下），则跨族也共享同一 ctx ⇒ 并发口径要按「一 ctx 一线程」收严。
- **对裁定 164 前置的满足情况**：
  - ✅ ctx 真实存在；✅ **「首字段是 `XfFaultCtx`」在公共面可验证**（基类布局公开，任何调用方都能断言 `ctx->fault.structSize == sizeof(XfFaultCtx)`）⇒ 裁定 167⑥④ 的契约**不再是口头约定**。
  - ⚠ **裁定 164②③（`AskFault(analysis)` 只读转发）**：若九族各有独立 ctx 实例 ⇒ Analysis 仍不知道「转发到哪个」⇒ **同甲的困难**；**除非**九族的扩展**全部挂在同一个基类实例上**（基类唯一 + 族状态挂槽）⇒ 此时乙与丙的差别只剩「谁拥有那个基类实例」。
  - ⇒ **本方案的关键分叉**（**推断**，须由裁定钉死）：
    - **乙-1（多实例）**：九族各一个 ctx ⇒ 转发问题未解。
    - **乙-2（单实例）**：唯一 `XfSolverCtx` + 九族状态挂槽（`void* familyState[]` 或各族私有块）⇒ 转发问题**自动消解**，且**不需要** Analysis 派生（宿主自己建唯一 ctx 即可）⇒ 但「宿主建唯一 ctx」与「Analysis 内部建唯一 ctx」是**两种归属**（丙）。
- **反向风险**：
  1. **公共布局负担最大**：1 个基类 + 9 个扩展结构体 = **10 个新的公开结构体**，每个都要背 `structSize`（`Convergence.h:126` 式的「== sizeof」语义）⇒ 一旦要加字段就是 ABI 破坏（裁定 164④ 的同款陷阱在 ctx 上重演）。
  2. **「基类 + 扩展」的继承在 C 里靠嵌套** ⇒ 各族 ctx 的**首字段是 `XfSolverCtx base`**，而 `XfSolverCtx` 的首字段才是 `XfFaultCtx` ⇒ 「ctx 首字段是 `XfFaultCtx`」这句话对**族 ctx** **字面不成立**（成立的是「族 ctx 的首字段是 `XfSolverCtx`，`XfSolverCtx` 的首字段是 `XfFaultCtx`」）⇒ **契约表述必须改写**（`Fault.h:56` 的措辞要跟着改 ⇒ 动公共头散文 ⇒ ABI 中性但需同批改矩阵）。
  3. **扇出风险**：9 个族头各 +1 include（`LayerCtx.h`）⇒ 逼近扇出软阈 12（`depscan.py:51`）⇒ **未实测**（§8）。
  4. **两条释放路径**（基类 `Destroy` vs 族 `Destroy`）⇒ 若不钉死，会出现 double-free 形态的缺陷。
  5. **10 个新结构体 vs 1 个**：公共面体量是甲的 2~3 倍，而收益仅是「首字段可验证」。

### 2.3 丙：由 `XfAnalysis` 派生（Analysis 内部持 ctx，新增取用入口）

- **形态**：`XfAnalysis` 内部持**唯一**的层内上下文（`XfSolverCtx` 或其族化形态）；新增**借用**入口
  `XfStatus XfAnalysis_AskSolverCtx(XfAnalysis* ana, void** ctx);`
  （形态对标既有 `XfAnalysis_AskStep(XfAnalysis*, int64_t, XfStep**)`（`Analysis.h:175`）——「按序号取**只读视图**，随分析销毁而失效」（`:140` 措辞））。
  宿主流程：`XfAnalysis_Create` → `XfAnalysis_AskSolverCtx` → 用该 ctx 调任意族入口 → `XfAnalysis_Destroy`。
- **公共面改动清单**（逐头）：

  | 头 | 改动 | 入口 / 类型 | 签名 | 备注 |
  |---|---|---|---|---|
  | `Solver/LayerCtx.h`（**新**） | 新增 | `XfSolverCtx` | 公开结构体，首字段 `XfFaultCtx fault` | 同乙；或直接放进 `Solver/Analysis.h`（见下） |
  | `Solver/LayerCtx.h` | 新增 | `XfSolverCtx_Create` / `XfSolverCtx_Destroy` | `(const XfSolverCtxSpec*, XfSolverCtx**)` / `(XfSolverCtx*)` | **仅供「脱离 Analysis 单独试算」的可选路径**（否则不必公开） |
  | `Solver/Analysis.h` | 新增 | `XfAnalysis_AskSolverCtx` | `(XfAnalysis* ana, void** ctx)` | **借用**视图；不转移所有权 |
  | `Solver/Analysis.h` | **零改动** | `XfAnalysisSpec` | — | ⚠ **冻结结构体**（`Analysis.h:117` `structSize` == `sizeof`）⇒ **不可加「启用哪些族」字段** ⇒ 族的选择只能走「惰性创建」或「全建」 |
  | `Solver/{9 族}.h` | **零改动** | — | — | 族入口签名**不变**（仍是 `void* ctx`）⇒ 本方案**不动任何已发布入口** |

  ⇒ **已发布入口的签名改动数 = 0** ⇒ 满足约束 ①，且是三方案中**唯一完全不动族头**的。
- **ABI 影响**：
  - 新增 **`FN`**：`XfAnalysis_AskSolverCtx` 1 条 +（可选）`XfSolverCtx_Create/Destroy` 2 条 ⇒ **共 1~3 条**。
  - 新增 **`FL`**：`XfSolverCtx` 字段数（1 个新结构体）⇒ **少量**。
  - 版本号：**不提升**（纯新增）⇒ 须重基线（2536 → 约 **2538~2540**，**推断**，以 `abi.py --accept` 实测为准）。
  - ⇒ **三方案中 ABI 增量最小**。
- **生命周期与线程口径**：
  - 分配：**库分配**（Analysis 内部建 ctx；arena 由 Analysis 持有或由 `XfAnalysisSpec` 的 `XfParallelConfig` 决定 ⇒ `Analysis.h:122`）。
  - 释放：**随 `XfAnalysis_Destroy` 自动释放**（`Analysis.h:222`「销毁分析（**连带全部步与步内状态**）」）⇒ **宿主零负担、零遗忘风险**。
  - 宿主取句柄：`XfAnalysis_AskSolverCtx(ana, &ctx)` 得到**借用**指针（不拥有、不可单独释放）。
  - 并发：ctx-confined ⇒ **一个分析一个 ctx，一个 ctx 一个线程**；`XfAnalysis` 本身「加步操作内部加锁」（`Analysis.h:35`）⇒ **取 ctx 与加步的关系须在契约里写清**（取到的 ctx 与分析步状态绑定，跨步调用语义待定）。
- **对裁定 164 前置的满足情况**：
  - ✅ ctx 真实存在、宿主拿得到 ⇒ 裁定 164② 的前提成立。
  - ✅ **裁定 164②③ 天然满足**：Analysis 持**唯一** ctx ⇒ `XfSolver_AskFault(analysis)`（`Convergence.h:157`）转发到「analysis 的那个 ctx 槽」**有唯一目标** ⇒ **读端零破坏**（这正是裁定 164②③ 的原话）。
  - ✅ 裁定 164⑤「禁伪成功」可落地：层内不收敛 ⇒ `XfSolver_ReportVerdict(ctx, outcome, &fault)`（`Fault.h:95`）写入 ⇒ 宿主经 `XfSolver_AskVerdict(ctx, &v)`（`Fault.h:121`）读回 ⇒ 「`XF_OK` + 判定非空」成立。
  - ⚠ 「首字段是 `XfFaultCtx`」若 ctx 类型公开 ⇒ 可验证（与乙同）；若 ctx 类型不公开 ⇒ 仅运行期校验（同甲的弱点）。
- **反向风险**：
  1. **宿主不能脱离 `XfAnalysis` 单独试算一族**（除非同时公开 `XfSolverCtx_Create`）⇒ 单元测试与「单族算例」的宿主体验变差。
  2. **族的选择无处表达**（`XfAnalysisSpec` 冻结 ⇒ 不能加「族开关」）⇒ 只剩「惰性创建（首次 `AskSolverCtx` 时建）」或「Analysis 启动时全建九族」两条路，**后者浪费资源**、前者引入「首次调用时可能失败」的时序（`AskSolverCtx` 可能返 `XF_OOM`）。
  3. **耦合模型与 Analysis 的耦合被放大**：宿主要算一次疲劳寿命，也得先造一个 `XfAnalysisSpec`（要 mesh：`Analysis.h:118`）⇒ **过度耦合**（这是本方案最实质的代价）。
  4. **「ctx 与分析步的关系」是新的未定义面**：`XfFatigue_Life(ctx, cfg, …)` 里的 ctx 绑定了一个分析 ⇒ 跨分析复用 ctx 不可能；这可能是对的，但**必须写进契约**。
  5. **`void**` 出参弱类型**：`XfAnalysis_AskSolverCtx(ana, void** ctx)` 的类型安全靠调用方自觉 ⇒ 与仓内「实体句柄类型化」（`Core/Handle.h:11-15`）的纪律有落差（**推断**：仓内既有先例是 `XfAnalysis_AskStep(ana, stepId, XfStep**)`（`Analysis.h:175`）**带类型** ⇒ 更好的形态是 `(XfAnalysis*, XfSolverCtx**)`，前提是 ctx 类型公开 ⇒ 与乙的「公开基类」绑定）。

### 2.4 三方案对比表

| 维度 | **甲**（各族各配 `Create`/`Destroy`） | **乙**（统一 `Solver/LayerCtx.h`） | **丙**（由 `XfAnalysis` 派生） |
|---|---|---|---|
| **公共面新增 `FN`** | **18**（9 族 × 2） | **20~21**（基类 2~3 + 9 族 × 2） | **1~3**（`AskSolverCtx` 1 + 可选基类 2） |
| **公共面新增 `FL`（新结构体字段）** | **0**（不透明句柄时） | **基类 + 9 族扩展** ⇒ 显著增多 | **1 个基类** ⇒ 少量 |
| **公共面新增公开结构体数** | 0（若不透明） | **10** | **1** |
| **已发布入口签名改动** | **0** | **0** | **0** |
| **需动的既有头** | 9 族头 + `Core/Entity.h` | 9 族头（+1 include each） | `Solver/Analysis.h`（+1 入口） |
| **版本号** | 不提升（0.1.0） | 不提升（0.1.0） | 不提升（0.1.0） |
| **ABI 重基线** | 必须（2536 → **2554**〔推断〕） | 必须（增量更大） | 必须（2536 → **约 2538~2540**〔推断〕） |
| **「首字段 = `XfFaultCtx`」可验证性** | ⚠ 仅运行期（`structSize`）⇒ 契约悬空 | ✅ **公共面可验证** | ✅ 可验证（若 ctx 类型公开） |
| **裁定 164②③（`AskFault(analysis)` 只读转发）** | ❌ **不满足**（9 个 ctx ⇒ 无唯一转发目标） | ⚠ 取决于分叉：乙-1 不满足 / **乙-2 满足** | ✅ **天然满足**（唯一 ctx） |
| **裁定 164⑤（禁伪成功）** | ✅ 满足 | ✅ 满足 | ✅ 满足 |
| **分配者** | 库（宿主给 arena） | 库（宿主给 arena） | 库（Analysis 内部建） |
| **释放者** | 宿主显式 `Destroy`（9 次） | 宿主显式 `Destroy`（9 次，基类路径须钉死） | **`XfAnalysis_Destroy` 自动连带**（宿主零负担） |
| **宿主拿句柄的方式** | `Create` 出参（**拥有**） | `Create` 出参（**拥有**） | `AskSolverCtx` 出参（**借用**，随分析失效） |
| **线程口径** | ctx-confined（各 ctx 独立） | ctx-confined（单实例时跨族共享） | ctx-confined（**一分析一 ctx** ⇒ 天然最严） |
| **单独试算一族** | ✅ 天然支持 | ✅ 天然支持 | ❌ 需额外公开 `XfSolverCtx_Create` |
| **宿主侧伪代码长度** | 长（9×Create + 9×Destroy） | 长（同甲） | **最短**（Create/ Ask / Destroy） |
| **与「实体句柄一律不透明」纪律** | ✅ 一致 | ⚠ 张力（公开结构体） | ⚠ 同乙（若公开）/ ✅ 一致（若不公开但失去可验证性） |
| **与仓内既有范式** | ✅ `XfOverset_Create/Destroy`（`Coupled.h:174`/`:240`）同层同形态先例 | ✅ `Arena` 分配惯例（14/21） | ✅ `XfAnalysis_AskStep` 借用视图先例（`Analysis.h:175`/`:140`） |
| **主要反向风险** | 9 套平行生命周期；逼走裁定 164②③ | 10 个公开结构体 = 10 组 `structSize` 冻结负担；扇出逼近软阈 | 宿主不能脱离 Analysis 试算；族选择无处表达（`XfAnalysisSpec` 冻结） |

---

## 3. 明确回答：八个（九个）族的 ctx —— **谁分配、谁释放、宿主怎么拿到句柄**

> **本节按「推荐方案（§4）」的口径回答**；三方案各自的答案在表末并列，便于负责人横向对账。

### 3.1 推荐口径（乙的契约底座 + 丙的归属模型）

- **谁分配**：**XF 内核分配**，不由宿主分配（与仓内 14/21 的 `Create` 惯例一致：`XfArena* arena` 由宿主给，**实体由库在 arena 上分配**，`Core/Mem.h:125-127`）。
- **谁释放**：**内核释放** —— ctx 随 `XfAnalysis` 存活，由 `XfAnalysis_Destroy`（`Analysis.h:222`）**连带释放**；宿主**不拥有** ctx，**无需也无法**单独释放。
- **宿主怎么拿到句柄**：经 `XfAnalysis_AskSolverCtx(ana, &ctx)` 取**借用**视图（对标 `XfAnalysis_AskStep` 的「只读视图，随分析销毁而失效」，`Analysis.h:140`/`:175`）。
- **ctx 是什么**：一个**公开的**层内上下文结构体，**首字段**是 `XfFaultCtx`（裁定 167⑥④）⇒ 「首字段是 `XfFaultCtx`」在**公共面可验证**（`ctx->fault.structSize == sizeof(XfFaultCtx)`，`Fault.h:58`）。
- **单实例性**：一个 `XfAnalysis` ⇒ **一个** ctx ⇒ `XfSolver_AskFault(analysis)`（`Convergence.h:157`）的转发有**唯一目标**（裁定 164②③ 兑现）。

### 3.2 宿主侧伪代码（可直接改写为宿主实现）

```c
/* ── 宿主侧：建分析 → 取层内上下文 → 调族入口 → 读判定 → 销毁 ───────────── */

XfAnalysis* ana = NULL;
XfStatus    st;

/* 1) 建分析（内含唯一层内上下文；宿主不单独建 ctx） */
{
    XfAnalysisSpec spec;                 /* structSize == sizeof(XfAnalysisSpec) */
    XfAnalysisSpec_Init(&spec);          /* 宿主填 mesh / domainNums / parallel */
    st = XfAnalysis_Create(&spec, &ana); /* Analysis.h:134 */
    if (st != XF_OK) { /* 宿主自决：状态码 = 内核没把活干完 */ return st; }
}

/* 2) 取层内上下文（借用视图；不拥有、不可单独释放） */
void* ctx = NULL;
st = XfAnalysis_AskSolverCtx(ana, &ctx);   /* 【本报告建议的新增入口】 */
if (st != XF_OK) { XfAnalysis_Destroy(ana); return st; }

/* 3) 用它调任意族的公共入口（签名一字未改） */
{
    XfFatigueConfig cfg;  XfFatigueConfig_Init(&cfg);   /* Fatigue.h:131 Defaults */
    XfFatigueResult res;                                  /* 出参 */
    st = XfFatigue_Life(ctx, &cfg, "S-N", &res);          /* Fatigue.h:171，首参 void* ctx */
    /* 数值不收敛 ⇒ st == XF_OK，但判定非空（裁定 52⑤） */
}

/* 4) 读步进判定 + 结构化故障（裁定 164 的落点；Fault.h） */
{
    XfFaultVerdict v;
    st = XfSolver_AskVerdict(ctx, &v);          /* Fault.h:121：ctx 级读判定 */
    if (st == XF_OK && v.hasVerdict) {
        if (v.outcome != XF_STEP_CONVERGED) {
            /* 数值失败：不是状态码，是判定 + 故障（Convergence.h:58-67） */ ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `5e0af54` 为准；成稿时该行号区间指向枚举 `XfStepOutcome` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_STEP_CONTINUE` … `XF_STEP_TERM_NOSOLUTION` 共 8 个步进结局），至 HEAD 该区间已落在文件头『变更』段 rev4 记录中部，而该枚举仍在文件更靠后处（`typedef enum XfStepOutcome : int {` 起，8 个成员与取值未变）⇒ **本行结论不变，请按符号名 `XfStepOutcome` 核对**。
            XfConvergeAction act;
            XfSolver_NextAction(v.fault, &act, NULL);   /* Convergence.h:171 */
            /* 宿主自行决定：切割 / 放宽 / 换求解器 …（枚举化建议动作，Convergence.h:99-113） */ ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `5e0af54` 为准；成稿时该行号区间指向枚举 `XfConvergeAction` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_ACT_NONE` … `XF_ACT_FIX_MODEL` 共 13 个建议动作），至 HEAD 该区间已落在 include 守卫收尾、宏 `XF_CONV_MAX_DOF` 与枚举 `XfStepOutcome` 开头处，而该枚举仍在文件更靠后处（`typedef enum XfConvergeAction : int {` 起，13 个成员与取值未变）⇒ **本行结论不变，请按符号名 `XfConvergeAction` 核对**。
        }
    }
    /* 分析级读端（零破坏，裁定 164②③）：analysis → 其 ctx 槽 的只读转发 */
    {
        const XfConvergeFault* f = NULL;
        st = XfSolver_AskFault(ana, &f);        /* Convergence.h:157 */
    }
}

/* 5) 销毁分析 ⇒ 连带释放 ctx（宿主不单独释放） */
XfAnalysis_Destroy(ana);                        /* Analysis.h:222 */
/* ⚠ ctx 自此失效：此后不得再传给任何族入口 */
```

### 3.3 三方案下的「分配 / 释放 / 取用」一句话对照

| | 分配者 | 释放者 | 宿主取句柄 | 宿主伪代码要点 |
|---|---|---|---|---|
| **甲** | 库（宿主给 `XfArena*`） | **宿主**显式 `Xf…_Destroy`（9 次） | `Xf…_Create(arena, cfg, &ctx)` 出参（**拥有**） | 9 次 Create + 9 次 Destroy，顺序敏感 |
| **乙** | 库（宿主给 `XfArena*`） | **宿主**显式 `Xf…_Destroy`（9 次；基类路径须钉死为 [INTERNAL]） | `Xf…_Create(…)` 出参（**拥有**） | 同甲 + 「谁先 Destroy」须排期 |
| **丙** | 库（Analysis 内部） | **库**（`XfAnalysis_Destroy` 连带） | `XfAnalysis_AskSolverCtx(ana, &ctx)`（**借用**） | 1 次 Create + 1 次 Ask + 1 次 Destroy，**零遗忘风险** |

---

## 4. 推荐方案 + 理由 + 反向风险

> **⚠ 裁定权归负责人，本报告不代裁。** 以下是**建议**，不是决定；负责人可整体否决或改选任一方案，报告只承诺「每条事实可指到文件与行号、每条推断已标注」。

### 4.1 建议

**建议采纳「乙的契约底座 + 丙的归属模型」**，即：

1. **新建公共头** `include/XF/Solver/LayerCtx.h`，定义**唯一**的层内上下文类型（**公开结构体**，**首字段 `XfFaultCtx fault;`**，对齐裁定 167⑥④ 与 `Fault.h:56`/`:58`）；
2. **唯一实例由 `XfAnalysis` 持有**（Analysis 内部建 ctx），宿主经**新增借用入口** `XfAnalysis_AskSolverCtx(XfAnalysis* ana, XfSolverCtx** ctx)` 取用 ⇒ 生命周期单点、宿主零负担；
3. **九族公共入口签名一字不改**（仍是 `void* ctx`）⇒ 满足「本 minor 内只增不改」（`XF.h:41-43`）；
4. **否决甲**（9 套平行 ctx 生命周期 + **无法兑现裁定 164②③ 的只读转发承诺**）；
5. 若后续确需「脱离 Analysis 单独试算一族」，再**增补** `XfSolverCtx_Create/Destroy`（纯新增，不破前向兼容）⇒ **留门而不先开**。

### 4.2 理由

| # | 理由 | 依据 |
|---|---|---|
| R1 | **唯一能同时兑现两条已裁承诺**：裁定 164②③（`AskFault(analysis)` 只读转发 ⇒ 读端零破坏）与裁定 167⑥④（ctx 首成员必须是 `XfFaultCtx`）。前者要求 **analysis → 唯一 ctx** 的映射；后者要求 ctx 布局**公共可见**。**单实例 + 公开基类** 是唯一同时满足二者的形态 | `D-10:1213`；`D-10:1376-1377`；`Fault.h:56`/`:58`；`Convergence.h:157` |
| R2 | **公共面增量最小**：3 个 `FN` + 1 个结构体 ⇒ ABI 快照只动约 **2~4 行**（推断），而甲 18 条、乙 20~21 条 ⇒ 在「只增不改」的 minor 内，改动面越小越安全 | §1.5 记法；裁定 167③ / 56② 的重基线先例 |
| R3 | **零遗忘风险**：ctx 随 `XfAnalysis_Destroy` 连带释放（`Analysis.h:222`）⇒ 不存在「宿主忘了 Destroy ⇒ 泄漏」这一类**必然发生**的缺陷（9 套并行 Destroy 时是 9 倍概率） | `Analysis.h:222` |
| R4 | **线程口径天然最严**：一分析一 ctx ⇒ ctx-confined（各族头注口径）自动成立，且不需要额外声明「哪些族可并发」 | 9 族头注（§1.1 表末列） |
| R5 | **有同层同形态的仓内先例对标**：`XfOverset_Create(XfArena*, …)`/`XfOverset_Destroy`（`Coupled.h:174`/`:240`）+ `Entity.h:113` 的 L0 登记 ⇒ 「arena 分配 + 显式释放 + L0 登记」是本仓既有范式，方案不引入新范式 | §1.4 |
| R6 | **把「首字段 = `XfFaultCtx`」从口头约定变成可断言的契约** ⇒ 直接消解 `Fault.h` 那条**目前悬空**的约定（§6-⑤） | `Fault.h:56`/`:58`/`:85`/`:99`/`:112` |
| R7 | **给「设计资料本身的缺口」一个落点**：可在 `09 篇` 补一节「层内上下文的公共创建契约」，与 §1.2 责任分配表（`:37-49`）对齐 ⇒ 裁定 167⑧ 登记的「承载体尚不存在」有明确的实现目标 | `09 篇:37-49`；`D-10:1383-1387` |

### 4.3 反向风险（**建议须一并承担**）

| # | 风险 | 严重度 | 缓解建议 |
|---|---|---|---|
| **①** | **公共面新增 1 个公开结构体 ⇒ 新增一组 `structSize` 冻结负担**：`XfSolverCtx` 一旦要加字段就是 ABI 破坏（`Convergence.h:126` 式的「== sizeof」语义在 ctx 上重演） | 中 | ctx 结构体**只放真正必需**的通用字段；族私有状态**不进公共结构体**（各族自己持有） |
| **②** | **与「实体句柄一律不透明」纪律的张力**（`Entity.h:9-32`）：公开结构体让调用方看得见布局 | 中 | 明写「`XfSolverCtx` 是**公开布局**的唯一例外，理由是 `XfFaultCtx` 首字段约定必须可验证」⇒ 把例外**显式登记**而不是默默破例 |
| **③** | **宿主不能脱离 `XfAnalysis` 单独试算一族**（丙的固有代价） | 中 | 保留 `XfSolverCtx_Create/Destroy` 的**预留位**（§4.1-5），单测可用独立 ctx；也可先不做，等真实需求 |
| **④** | **族的选择无处表达**：`XfAnalysisSpec` 是冻结结构体（`Analysis.h:117`）⇒ **不可加「启用哪些族」字段** | 中 | 走「惰性创建」（首次 `AskSolverCtx` 时建该族状态）⇒ 代价是 `AskSolverCtx` 可能返 `XF_OOM`，须在契约里写明；**不得**为此改 `XfAnalysisSpec` |
| **⑤** | **`void*` 出参的弱类型**：`AskSolverCtx(ana, void**)` 丢掉类型安全 | 低 | 用 `(XfAnalysis*, XfSolverCtx**)` 替代（前提是 ctx 类型公开，本建议已公开） |
| **⑥** | **ctx 与分析步的关系是新语义面**：`XfFatigue_Life(ctx, …)` 的 ctx 绑定了一个分析 ⇒ 跨分析复用不可能；「ctx 是否可跨步使用」未定 | 中 | 契约里写死「ctx 的有效期 = 该分析的生命周期；跨步调用由族入口自行定义」 |
| **⑦** | **扇出未实测**：9 族头各 +1 include（若走乙的「各族扩展」）⇒ 逼近软阈 12（`depscan.py:51`） | 低（若走推荐口径：族头**零改动**） | 推荐口径下**族头不动** ⇒ 扇出风险自然消解；此项**须在落地前实测** `depscan` |
| **⑧** | **与裁定 164③「否决方案乙」的措辞冲突风险**：裁定 164③ 否决的是「L8 各层**各配一个 Analysis 句柄参数**」（改签名）；本建议**不改任何族入口签名** ⇒ **不撞该否决**，但**表述上极易被误读为「复活被否的乙」** | 中 | 落地文档里必须写明二者区别：**被否的是「加参数」，本建议是「Analysis 派生唯一 ctx 且加参数数为零」**；建议在裁定里重述该区分 |
| **⑨** | **术语歧义**：`ctx-confined` 一词在仓内已是双义（§6-④）⇒ 新契约若沿用旧措辞，读者仍会误解 | 低 | 新公共头的措辞用**「层内上下文（layer-internal context）」** 显式定义一次，并在头注声明「本处 `ctx-confined` 指上下文受限，与 `Analysis.h:35` 的用法不同」 |

### 4.4 若负责人不采纳本建议（退路）

- 选**甲** ⇒ 须**同时**重开裁定 164②③（`AskFault(analysis)` 转发）或给 Analysis 加 ctx 注册表；建议**不选**。
- 选**纯乙（多实例）** ⇒ 同上，转发问题未解。
- 选**纯乙（单实例）+ 宿主自建** ⇒ 转发问题消解，但**不满足**「analysis → ctx」的转发（Analysis 拿不到 ctx）⇒ 裁定 164②③ 仍需重开；除非 Analysis 也持一份并**注册**到宿主建的 ctx（那等于丙 + 乙的合流）。
- 选**纯丙（ctx 类型不公开）** ⇒ 公共面最小，但「首字段 = `XfFaultCtx`」退回运行期校验 ⇒ `Fault.h:56` 的「硬约定」失去公共面可证性（§6-⑤）。

---

## 5. 对裁定 164 前置满足情况的判定

> 裁定 164②③ 采纳的承载形态是「**ctx 级 fault 通道 + 强制 verdict 出参**」，其前提是 **ctx 真实存在**（`D-10:1210` 理由①「不押未核事实」的前提、`D-10:1238` 登记 6 项之首）。
> 本节**逐条**判定三个方案对裁定 164 的**前置满足度**。

| 裁定 164 的要素 | 条款（`D-10`） | 现状（裁定 167 落地后） | 甲 | 乙（多实例） | 乙（单实例） | 丙（推荐） |
|---|---|---|---|---|---|---|
| **前提：ctx 真实存在** | `:1209-1214` ② | ❌ **不成立**：`src/Solver/**` 九族实现全为桩，**无任何 ctx 实型**（§1.3） | ✅ 成立 | ✅ 成立 | ✅ 成立 | ✅ 成立 |
| **前提：宿主拿得到 ctx** | `:1215-1217` ③（否决乙的理由） | ❌ 不成立（21 个 Create 无一产出 ctx，§1.2） | ✅ | ✅ | ✅ | ✅ |
| **C1 通道下沉到 ctx** | `:1211` 丙 C1 | 契约已在（`Fault.h`），**承载体仍缺** | ✅ | ✅ | ✅ | ✅ |
| **C2 强制 verdict 出参** | `:1212` 丙 C2 | 契约已在（`Fault.h:121`） | ✅ | ✅ | ✅ | ✅ |
| **C3 不收敛 ⇒ 写 fault** | `:1215` 丙 C3 | 契约已在（`Fault.h:95`） | ✅ | ✅ | ✅ | ✅ |
| **「`XfSolver_AskFault(analysis)` 保留为只读转发」** | **`:1213` ②③** | ❌ 不可实现（无 ctx 可转发） | ❌ **不满足** | ❌ **不满足** | ✅ | ✅ **天然满足** |
| **「`XfFaultCtx` 作为 ctx 首字段」** | 裁定 167⑥④ `:1376-1377` | ⚠ 契约已写进 `Fault.h:56`，但**无 ctx 类型可承载** ⇒ 约定**悬空** | ⚠ 仅运行期 | ✅ 公共面可验证 | ✅ | ✅ |
| **⑤ 禁伪成功** | `:1227-1229` | 契约已在（`Fault.h:89-91`） | ✅ | ✅ | ✅ | ✅ |
| **④ 冻结结构体一律不改** | `:1220-1226` | ✅ 已遵守 | ✅ 不改 | ✅ 不改 | ✅ 不改 | ✅ 不改 |
| **⑥ 落地顺序（撤承诺须等承载落地）** | `:1230-1232` | **顺序约束继续有效** ⇒ 本项**在**承载落地**之前** | — | — | — | — |

**判定结论**：

1. **裁定 164 的前提今天不成立**（ctx 实型不存在，§1.3）⇒ 裁定 167⑧（`D-10:1383-1387`）登记的「承载体尚不存在」是**硬事实**；裁定 163② 与 52⑥ 的**顺序约束继续有效** ⇒ 「撤 L8 那 6 处承诺」**仍须等**本项落地并接入 fault 通道之后。
2. **`Fault.h` 的落地并没有解决 ctx 来源**：`XfFaultCtx_Init`（`Fault.h:81`）**只清零故障槽**、不创建 ctx（`Fault.h:78`）⇒ `Fault.h` 是**通道契约**，不是**承载体** ⇒ 本项与 `SOLVER-FAULT-PURE`（`queue.json:2844-2868`）**互不替代**（该项的 notes 明写第三个入口 `XfSolver_AskFault` 须等本项裁定）。
3. **甲与乙（多实例）不满足裁定 164②③ 的「只读转发」承诺** ⇒ 选它们就等于**重开裁定 164②③**（或给 Analysis 加一张 ctx 注册表）。
4. **乙（单实例）与丙满足全部前置**；二者只差「唯一 ctx 实例**归谁持有**」：宿主自建（乙-2）⇒ Analysis 拿不到 ⇒ 转发仍需注册表；**Analysis 持有（丙）** ⇒ 转发**天然成立** ⇒ **本报告推荐丙的归属模型**。

---

## 6. 其它设计缺口（本报告核出，**均建议登记待裁**）

> 以下 10 条均为**本报告在核事实时核出**、且**不在** `D-10` 登记 A / 裁定 164 / 裁定 167 的覆盖范围内者。**建议由负责人决定是否登记**（本报告不代裁、不改任何台账文件）。

**① 第九族 `Optimization` 被遗漏（计数缺口）**
`Optimization.h` 有 **5** 个 ctx 首参入口（`:155`/`:165`/`:179`/`:195`/`:211`），头注写「优化上下文 ctx-confined」（`:34`）⇒ 登记 A（`D-10:1525`）与裁定 164① 列的「八族」**漏了它** ⇒ 实际 **9 族 / 31 个族入口**。**影响**：任何按「八族」核算的方案（尤其甲的「8 族 × 2 = 16 个新入口」）会**少建一个族的 ctx** ⇒ 建议在裁定中把「八族」订正为「九族」并把甲的入口数从 16 改为 18。

**② `09 篇 §15.2`「与已冻结接口的缺口」未登记本项（设计资料侧双缺口）**
`09 篇:1404-1418` 的缺口表已有 **G-0a…G-6** 七条（含 `G-1`「类型在已冻结的公共头中尚不存在」），但**没有** ctx 来源条目 ⇒ 建议在裁定落地时**同批**向 `09 篇 §15.2` 补一行（G-7），否则「设计资料侧同样空白」只停留在 `D-10` 登记里，**设计资料本身不会自我修复**。

**③ `09 篇 §1.2` 责任分配表没有 ctx 归属（谁持有层内上下文）**
`09 篇:37-49` 的责任分配表列了 L12→L2 的调用关系，**没有一行**说明「层内上下文由谁创建、由谁持有、跨层如何传递」⇒ ctx 的归属一旦裁定，需**同批**回写该表（否则设计资料与公共头两处都不改 ⇒ 下一个人还会踩同一个坑）。

**④ 术语歧义：`ctx-confined` 在仓内是**双义**的（本报告认为这是本缺口的成因之一）**
- 语义 A =「上下文受限」：`Analysis.h:35`「**XfStep ctx-confined**；XfAnalysis 的加步操作内部加锁」· `09 篇:134` 同句 ⇒ 指**句柄的使用受限于某个上下文/线程**。
- 语义 B =「层内上下文」：9 族头的「求解/疲劳/耦合/优化上下文 ctx-confined」（§1.1 表末列）⇒ 指**层内上下文这个对象**。
⇒ 两义在**同一仓库、同一缩写**下并存 ⇒ 读者把 `void* ctx` 理解成 A（句柄的使用限制）时，就不会追问「这个 ctx 从哪来」⇒ **建议**：新公共头显式定义「层内上下文（layer-internal context）」并声明本处 `ctx-confined` 取义 B。

**⑤ `Fault.h` 的「首字段」约定目前**悬空**（无 ctx 类型可承载，也无从验证）**
`Fault.h:56` 写「故障槽（**层内上下文的首字段**：硬约定，不是巧合）」，`:85`/`:99`/`:112` 三处 `@param` 重复「首字段必须是 `XfFaultCtx`」⇒ 但仓内**没有任何 ctx 类型**（§1.2/§1.3）⇒ 这条约定**当前无承载物、无可验证对象** ⇒ 它是「悬空契约」的典型：看起来已定，实则无法执行也无法测。

**⑥ `xf::SolverCtx` 只在两处伪码里出现，且两处语义不同（设计资料内部也不自洽）**
`09 篇:318`：`xfSolver_SolveInc(xf::SolverCtx* ctx, XfStep* step, int64_t inc)` —— ctx 名为**求解上下文**、与 `XfStep` 并列；`09 篇:1240`：`XfSolver_RunStep(xf::SolverCtx* ctx, XfStep* step, XfStepResult* res)` —— 头注 `:1234` 写「ctx-confined（**每 Analysis 一个驱动上下文**）」⇒ **后者明写「每 Analysis 一个」** ⇒ **设计资料其实已经倾向「Analysis 派生」**（与本报告推荐一致），只是该句只出现在**头注**里、**没有任何公共契约**支撑 ⇒ **这是支持推荐方案丙的一条设计资料侧证据**。

**⑦ `xf::SolverCtx` 的作用域未在设计资料里定义**
两处伪码都把 `xf::SolverCtx` 当**已存在**的入参用，但设计资料**未定义**它是什么（字段？状态？与 `XfStep` 的关系？）⇒ 这是登记 A「设计资料侧同样空白」的**具体表现**（登记 A 只说了「未定义任何 ctx 的公共创建契约」）。

**⑧ `Core/Entity.h:111` 的 `XfSolver` 名字**已被占用**且语义不同（新公共面的命名约束）**
`typedef XfHandle XfSolver;`，头注 `:110` 写「**求解后端句柄**（不透明：注册于 `Solver/`；用于替换直解/迭代实现）」⇒ 该名字**已被预留**给「求解后端」，且**至今无创建入口**（21 个 Create 里没有）⇒ **新的层内上下文公共类型不宜复用 `XfSolver`**（会与既注释义冲突）⇒ 建议命名 `XfSolverCtx` 或 `XfLayerCtx`（并注意 `XfMatlCtx` 已被占用，见 ⑨）。

**⑨ `XfMatlCtx` 已占用「…Ctx」这一命名位，且其形态与层内 ctx 不同**
`MaterialModel.h:142-151` 的 `XfMatlCtx` 是**调用方分配的结构体**（首字段 `XfArena* arena`），用作 `XfMatl_Evaluate`/`_Tangent`/`_InitState`/`_EnergyCheck` 的入参（`:322`/`:339`/`:353`/`:382`）⇒ 仓内已有的「ctx」是**每次求值传一份**的**求值上下文**，而 L8 九族要的是**长生命周期的层内上下文** ⇒ **同名不同物** ⇒ 建议新类型用 `…Ctx` 时**必须**在头注区分，否则会重演本缺口（**推断**：本缺口之所以长期未被发现，与「ctx」一词在仓内已有多义有关）。

**⑩ `Coupled.h:128` 的 `XfBlockSolveFn` 是**第二种 ctx 语义**，易被误并入本议题**
回调头注 `:121` 明写 ctx「**由 `XfCoupled_Solve` 传入，回调期有效**」⇒ 它是**回调期**上下文（与 `Mem.h:60-65` 的宿主分配器 ctx 同类）⇒ **不属于**层内 ctx ⇒ 任何「统一 ctx」的方案都**不得**把这两种 ctx 混为一谈；建议在新公共头里**点名排除**。

**⑪ 附带发现（与本议题相邻，可供负责人顺带处置）**
`Coupled.h:124` 承诺子问题不收敛返回 `XF_MATH_NO_CONVERGE`（**原样透传**）⇒ 该承诺在裁定 163①甲 的「撤 6 处承诺」清单内（`D-10:1172-1173` 列 `Coupled.h:124/168/198/213`）⇒ 但**它是回调返回值**（`int32_t`），不是 `XfStatus` ⇒ **「状态码 vs 判定」的段语义问题在回调签名上更尖锐**（回调没有「强制 verdict 出参」的位置）⇒ 建议在 ctx 来源裁定时**顺带确认回调侧怎么办**（否则耦合族的 fault 通道在回调边界上仍无出口）。

---

## 7. 落地顺序建议（供裁定参考，**非裁定**）

> 与 `docs/DEFECTS/evidence/solver_fault_outlet.md:124-135` 的 §4 落地顺序**衔接**（该报告的第 0 步「核事实」= 本报告；第 1 步「负责人裁定承载形态」= 裁定 164，已完成；**新增了第 0.5 步「裁定 ctx 来源」**）。

| 步 | 内容 | 前置 / 阻断 | 责任 |
|---|---|---|---|
| **0.5（新）** | **负责人裁定 ctx 公共来源**（本报告 §2/§4）+ 订正「八族 ⇒ 九族」 | 无（可与 1 并行） | **负责人** |
| **5.5（新，插在 3 与 4 之间）** | **ctx 公共面落地**（新头/新入口 + 族头零改动）+ 桩/真实实现 + `gen_stub.py --check` 同步 + `depscan` 扇出实测 + `abi.py --accept` 重基线 | 依赖 0.5 | 组员（接线由负责人做，裁定 167④ 先例） |
| **3′（裁定 164 落地）** | L8 层把不收敛写进 ctx fault 槽（`XfSolver_ReportVerdict`，`Fault.h:95`）+ 强制 verdict 出参 | 依赖 **5.5**（ctx 必须先存在） | 组员 |
| **4（撤 6 处承诺）** | 撤 `Fatigue.h:165` · `Fluid.h:187` · `Coupled.h:124/168/198/213` 的 `@return` 承诺，**矩阵与散文同批改** | **必须在 3′ 之后**（否则伪成功） | 组员 |
| **6（新）** | `XfSolver_AskFault(analysis)` 只读转发**真实化**（`Convergence.h:157`；`SOLVER-FAULT-PURE` 的 notes 明写本项等 ctx 来源裁定） | 依赖 5.5 | 组员 |
| **7（新）** | 撤 6 处承诺后，`09 篇` 回写（§1.2 责任分配表 + §15.2 缺口表 + ctx 契约小节） | 依赖 0.5 | 组员/负责人 |

**关键路径**：`0.5 → 5.5 → 3′ → 4`。⚠ **4 严禁提前到 3′ 之前**（⇒ 伪成功，裁定 164⑥）。
⚠ 另：`6`（`AskFault` 真实化）是 `SOLVER-FAULT-PURE` 的**明确前置**（`queue.json:2868`）⇒ 本项的裁定**同时解锁**该项的第三入口。

---

## 8. 交付自证（**只读合规与实测记录**）

- **本文件是本次唯一产物**：`docs/DEFECTS/evidence/l8_ctx_source_design.md`（新建，**545 行**，LF 行尾，无 BOM）。
- **未改动**：`include/**`、`src/**`、`tests/**`、`tools/**`、`txt/**`、`docs/**`（除本文件）—— 本会话**只对这一个路径执行过一次写操作**，其余全部为 `read` / `grep` / `glob` / 只读 shell。
  - **工作区实测**（`git status --porcelain`，成稿时）：`?? docs/DEFECTS/evidence/l8_ctx_source_design.md`（本文件）＋ ` M src/Linalg/Precond/Precond.cpp`。
  - ⚠ **后者不是本会话的改动**：它在**本会话开工前的第一次 `git status` 里就已存在**（属裁定 171 登记的 AMG-QUALITY-3 返工的并行写者）⇒ 本报告对该文件**零触碰**。
- **未 commit、未 `git add`、未 push**。
- **已跑门禁（台账 `queue.json:2838-2839` 列的验收命令）——实测结果**：
  - `python3 tools/lint.py --root .` ⇒ 「lint: 扫描 **179** 文件，发现 **0** 处」，**退出码 0**。
  - `python3 tools/plancheck.py --root .` ⇒ 「plancheck: 扫描 **164** 文件，发现 **0** 处」，**退出码 0**。
  - ⇒ **本报告未引入格式门禁红**（**实测**，非假设）。
- **未跑**：`cmake --build` / `ctest`（本项不产出实现，无可编译产物）；`tools/depscan.py`（扇出）、`tools/abi.py --check`（ABI 零漂移）、`tools/gen_stub.py --check`（桩同步）—— 均因**未改任何源码/公共头**而其结论必然不变（不构成对本议题的证据）；本报告的 ABI 数字为**按记法推算（已标「推断」）**，落地时须以 `abi.py --accept` 的实测为准。
- **事实与推断的分界**：每条「事实」均可指到「文件:行号」；凡属推算/判断处**已就地标注「推断」**（§2.2 的分叉、§2.4 的 ABI 数字、§4.3-⑦、§6-⑨）；**未能确定**者集中列于本节末条。
- **未能确定（不猜）**：
  1. `xf::SolverCtx` 的**实型**（设计资料伪码类型，`09 篇:318`/`:1240`）—— 两处伪码的用法不同（见 §6-⑥），**无法从伪码反推字段**；
  2. 各族 ctx **实际需要承载什么状态**（今天全是桩 ⇒ 无从得知）⇒ 各方案的**公共结构体字段数**无法预估（这是 §2 各处 ABI 数字只给「FL 行数随字段数变」的原因）；
  3. **宿主是否需要「脱离 Analysis 单独试算一族」**（`queue.json:2841` 的验收标准只要求「由谁分配、谁释放、宿主怎么拿到句柄」，未涉及此场景）⇒ 推荐方案把 `XfSolverCtx_Create/Destroy` 留作**预留位**而非必做项；
  4. `depscan` 的**实际扇出余量**（9 族头各 +1 include 是否越软阈 12）⇒ 未实测（推荐口径下族头零改动，风险自然消解）。

---

## 附录 A：本报告的引用锚点速查（**可逐条回查**）

| 主题 | 位置 |
|---|---|
| ctx 首字段约定（硬约定） | `include/XF/Solver/Fault.h:56`、`:58`、`:85`、`:99`、`:112` |
| `XfFaultCtx` / `XfFaultVerdict` / 4 入口 | `include/XF/Solver/Fault.h:57-63` / `:66-72` / `:81`、`:95`、`:108`、`:121` |
| `XfFaultCtx_Init` 只清零槽、**不创建 ctx** | `include/XF/Solver/Fault.h:78`、`:81` |
| Analysis 句柄上的 fault 出口 | `include/XF/Solver/Convergence.h:157`（+ `:37`、`:152`） |
| 裁定 164（承载形态） | `docs/DEFECTS/D-10-dense-rulings.md:1198-1247`（②③ 在 `:1213`；③ 否决乙 在 `:1215-1217`；④ 冻结结构体 在 `:1220-1226`；⑤ 禁伪成功 在 `:1227-1229`；⑥ 顺序 在 `:1230-1232`；⑧ 登记 6 项 在 `:1238-1242`） |
| 裁定 167（Fault.h 落地验收） | `docs/DEFECTS/D-10-dense-rulings.md:1336-1392`（③ 版本不提升 `:1347-1353`；⑤ 核事实 `:1357-1364`；⑥④ ctx 首字段 `:1376-1377`；⑧ 承载体尚不存在 `:1383-1387`） |
| 裁定 168（ABI 重基线 +15） | `docs/DEFECTS/D-10-dense-rulings.md:1409-1413` |
| 登记 A（本议题的由来） | `docs/DEFECTS/D-10-dense-rulings.md:1523-1529` |
| 承载形态三方案对比（**另一套编号**） | `docs/DEFECTS/evidence/solver_fault_outlet.md:68-99`（甲 `:72-78` · 乙 `:80-86` · 丙 `:88-99`） |
| 其 readScope 偏差声明体例 | `docs/DEFECTS/evidence/solver_fault_outlet.md:13` |
| 版本口径 | `include/XF/XF.h:41-43`（只增不改）· `:44`（MINOR=1） |
| 句柄登记（L0 唯一点） | `include/XF/Core/Entity.h:9-32`（纪律）· `:104-115`（L8 段）· `:110-111`（`XfSolver`）· `:113`（`XfOverset`） |
| Arena 契约 | `include/XF/Core/Mem.h:108-109`·`:125`·`:127`·`:135` |
| 同层 Create/Destroy 先例 | `include/XF/Solver/Coupled.h:174`·`:240`（+ `:189`·`:247` 另一形态） |
| 「按句柄取只读视图」先例 | `include/XF/Solver/Analysis.h:140`·`:175` |
| 仓内唯一既存 ctx 实体 | `include/XF/Material/MaterialModel.h:37`·`:142-151`·`:322`·`:339`·`:353`·`:382` |
| 设计资料伪码 | `txt/XF/09_非线性与线性求解设计.md:318`·`:1234`·`:1240` |
| 设计资料责任表 / 缺口表 | `txt/XF/09_非线性与线性求解设计.md:37-49` · `:1404-1418` |
| 门禁 | `tools/gen_stub.py:8`·`:1095` · `tools/abi.py:91`·`:99` · `tools/depscan.py:34-52` |
| ABI 基线 | `docs/ABI/XF_0.1.0-abi.txt`（2536 行；`FN` 433 / `FL` 1176 / `typedef` 0）· ⚠ **0.1.0 快照** · 该文件已不在仓内 ⇒ 现行为 `docs/ABI/XF_0.2.0-abi.txt`（2688 行；`FN` 450 / `FL` 1262 / `typedef` 1） |
| 本项台账 | `docs/BACKLOG/queue.json:2822-2842`（`owns` = 本文件）· `:2844-2868`（`SOLVER-FAULT-PURE`，其第三入口等本项裁定） |
