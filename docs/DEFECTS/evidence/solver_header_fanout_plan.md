# `include/XF/Solver` 目录扇出治理 —— 取证与搬迁施工计划

> **性质**：**取证 + 施工计划**。本单**未执行任何搬迁**（未 `git mv`、未改任何 include 路径）。
> **依据**：D-10 裁定 180（`include/XF/Solver` 目录目标结构定案）· `docs/BACKLOG/README.md` §4.1（目录包含关系判冲突）/ §4.2（两条排序原则）· `docs/BACKLOG/queue.json` 项 `SOLVER-HEADER-FANOUT`。
> **数字纪律**：本文每个数量均**本机实测**，复现命令见 §6（编号 R1–R12）。
> ⚠ **目录树管理是负责人职责**：本文给**候选方案 + 依据**；**最终子目录名单与每个头的归属由项目负责人裁定**（§2 的「待裁点」列出我无权自行决定的 3 处）。

---

## 0. 一页结论

| # | 结论 | 实测依据 |
|---|---|---|
| 1 | 现状是 **17 个平铺头 / 4179 行**。裁定 180 写的是「16 个 / 3847 行」⇒ **裁定 180 的 6 子目录名单漏了 `CycleSpectrum.h`**（该头是裁定 138/181「载体下沉」后新增的） | R1 |
| 2 | 裁定 180 的 6 子目录 + `CycleSpectrum.h` 补位 ⇒ **「每目录 ≤4 头」在数学上可满足**（最大 4，余量 0 的目录是 `algo/`） | R1 |
| 3 | 全仓指向 Solver 头的 `#include` 指令共 **123 处 / 49 个文件**，且**全部是 `"XF/Solver/X.h"` 这一种形态** —— 无尖括号形态、无相对路径形态、无 `Solver/X.h` 裸形态 ⇒ **改写口径唯一**。⚠ **另有一条同批改写面**：include 守卫宏名**按路径派生**（`tools/plancheck.py:128`）⇒ ⇒ 头下沉后 **17 个头的守卫必须同批改名**（**51 行**）⇒ ⇒ 见 §3.1 的 **A2** 与 §5 批 M1 **步骤 2** | R2 + R1（守卫段） |
| 4 | 搬迁后 **5 个生成的 `Stub.cpp` 必须重新生成**：`tools/gen_stub.py:843` 把 `#include "XF/<头路径>"` **写进桩正文** ⇒ 不重生成则 G11 判红 | R3 |
| 5 | **ABI 条目文本零变化**：Solver 族 **635 条**（FL 384 / FN 80 / EN 171）逐字不动；变的是 **17 条 `# <路径>` 标记行** + **快照内条目顺序** ⇒ `abi.py --check` 退出码 1 ⇒ **需 1 次重基线** | R4 / R5 |
| 6 | ⚠ **搬迁不可按子目录分批**：任何中间态都会让 `abi.py --check` 变红 ⇒ 每批一次重基线 ⇒ 违反裁定 180「头路径只搬一次 ⇒ 基线只重基线一次」⇒ **17 个头必须单批原子搬迁** | R5 |
| 7 | 有 **5 份「路径键入型」基线/清单**会因搬迁漂移（`abi.txt` / `abi-ptr.txt` / `handle-outdepth.txt` / `typedef-prose.txt` / `family_name_list.md` §5.2）⇒ 需 **5 次定向重基线** | R6 |
| 8 | ⚠ **新增 389 处「扑空路径引用」**：文档里 `Solver/X.h:NNN` 形式的带行号引用共 **389 处 / 33 文件**（其中 199 处是全路径形态）⇒ 搬迁后这些路径不存在 ⇒ 读者扑空 ⇒ **与在飞/就绪的文档行号订正项直接相关** | R10 / R11 |
| 9 | ⚠ `tools/failmatrix.py:536` 有一条**活判据**写着 `头rev:include/XF/Solver/Analysis.h>4` ⇒ 搬迁后该判据**静默失效**（工具「不猜 ⇒ 永不到期」，**不判红但失去牙齿**） | R7 |
| 10 | 队列项 `SOLVER-HEADER-FANOUT` 的 **6 个 `blockedBy` 已全部 `done`** ⇒ 技术上已解锁，但 `status` 仍是 `"blocked"` ⇒ **需人工翻成 `ready`** 才能被 `pick_next` 取到 | R9 |

---

## 1. 现状清单

### 1.1 目录实况

| 项 | 实测值 | 复现 |
|---|---|---|
| `include/XF/Solver/` 下的头文件数 | **17** | R1 |
| 这 17 个头的总行数 | **4179** | R1 |
| 仓内公共头总数 | **69** | R4 |
| `depscan` D003 现状 | `include/XF/Solver: 文件数 17 > 软阈 12`（**只告警**，退出码 0） | R8 |
| 子目录 | **无**（`include/XF/Solver/` 下 0 个子目录） | R1 |
| 对照：`src/Solver/` | **已有 15 个按族一目录**：`Analysis/ Convergence/ Coupled/ Explicit/ Fatigue/ FatigueCurve/ Fault/ FaultText/ Fluid/ Heat/ LayerCtx/ Nonlinear/ Optimization/ Spectral/ Transient/`（另有顶层 `SolverInternal.h`）⇒ **无** `CoupledFault/`（其实现 `CoupledFault.cpp` 在 `Coupled/` 里）、**无** `cyclespectrum/`（`CycleSpectrum.h` 是纯载体，无实现） | R1 |

### 1.2 逐头摘要（17 行）

| 头（当前路径） | 行数 | 职责（盒式头「职责」行） | 项目内 include · **Solver 内** | 项目内 include · **其他层** | ABI 条目 FL/FN/EN |
|---|---|---|---|---|---|
| `include/XF/Solver/Analysis.h` | 295 | XfAnalysis/XfStep 生命周期、步序列、载荷 ramp 律、步重启 | `Convergence.h` | Core/Status·Handle·Mem·Thread、Mesh/Mesh、Field/Field | 26 / 8 / 16 |
| `include/XF/Solver/Convergence.h` | 280 | 步进结果枚举、失败准则类别、主导自由度、接触失败模式、建议动作 | — | Core/Status·Handle·Diag、Field/Field | 23 / 3 / 42 |
| `include/XF/Solver/Coupled.h` | 336 | 弱/强耦合、块 Jacobian、重叠网格（overset）、FSI 与 FMI 2.0 共仿真 | — | Core/Status·Handle·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 33 / 10 / 6 |
| `include/XF/Solver/CoupledFault.h` | 257 | 耦合子问题回调的故障带出契约 | `Convergence.h`、`Coupled.h`、`Fault.h` | Core/Status·Diag·Entity、Field/Field | 10 / 3 / 0 |
| `include/XF/Solver/CycleSpectrum.h` | 179 | 循环历程（时程/计数谱/迟滞直方图/频域 PSD）的**纯数据载体** | — | Core/Status | 28 / 0 / 9 |
| `include/XF/Solver/Explicit.h` | 201 | 中心差分、质量缩放、沙漏控制、显式接触与临界时间步 | `Convergence.h` | Core/Status·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 22 / 5 / 8 |
| `include/XF/Solver/Fatigue.h` | 459 | S-N/ε-N、多轴临界平面、焊接、裂纹、TMF、随机振动与 FPM 加速 | `CycleSpectrum.h` | Core/Status·Handle·Mem·Entity、Mesh/Mesh、Field/Field | 49 / 6 / 29 |
| `include/XF/Solver/FatigueCurve.h` | 161 | 疲劳材料曲线（S-N 曲线）的**分析级登记与回读** | `Analysis.h`、`Fatigue.h` | Core/Status·Entity·Mem | 0 / 2 / 0 |
| `include/XF/Solver/Fault.h` | 154 | ctx 级 fault 通道 + 强制 verdict 出参 | `Convergence.h` | Core/Status | 10 / 4 / 0 |
| `include/XF/Solver/FaultText.h` | 142 | 故障文本的**状态码通道** | `Convergence.h` | Core/Status | 0 / 1 / 0 |
| `include/XF/Solver/Fluid.h` | 325 | FVM 控制体离散、SIMPLE/SIMPLEC/PISO、湍流模型注册、多相与组分 | — | Core/Status·Handle·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 30 / 6 / 19 |
| `include/XF/Solver/Heat.h` | 263 | 瞬态热时间积分、相变潜热处理、表面对表面辐射 | — | Core/Status·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 20 / 5 / 7 |
| `include/XF/Solver/LayerCtx.h` | 134 | 层内上下文（`XfSolverCtx`）公共类型与借用入口 | `Fault.h` | Core/Status·Entity | 2 / 2 / 0 |
| `include/XF/Solver/Nonlinear.h` | 205 | 牛顿迭代、增量步长控制、线搜索、位移/力控制与弧长法（含 snap-back） | `Convergence.h` | Core/Status·Mem、Field/Field、Linalg/Sparse | 43 / 4 / 4 |
| `include/XF/Solver/Optimization.h` | 244 | 拓扑/尺寸/形状优化、灵敏度三法、约束处理与代理模型 | — | Core/Status·Handle·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 36 / 6 / 14 |
| `include/XF/Solver/Spectral.h` | 266 | 模态求解、屈曲特征值、谐/瞬态/随机频响与谱结果约定 | — | Core/Status·Handle·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 29 / 5 / 8 |
| `include/XF/Solver/Transient.h` | 278 | Newmark 隐式积分、Rayleigh/比例/模态阻尼与数值阻尼选项 | `Convergence.h` | Core/Status·Mem、Mesh/Mesh、Field/Field、Linalg/Sparse | 23 / 10 / 9 |
| **合计** | **4179** | — | **16 处** | — | **384 / 80 / 171 = 635** |

### 1.3 「谁 include 了它」（仓内出现位置，按区计数 + 文件清单）

| 被 include 的头 | include/ | src/ | tests/ | tools/verify | 文档代码块 | 合计 | 仓内引用它的文件 |
|---|---|---|---|---|---|---|---|
| `Analysis.h` | 3 | 1 | 11 | 1 | 0 | **16** | `include/XF/Runtime/Session.h`、`include/XF/IO/ModelIO.h`、`include/XF/Solver/FatigueCurve.h`、`src/Solver/Analysis/Analysis.cpp`、10 个 `tests/Unit/Solver/Test*.cpp` + `tests/Gate/cases/D001_neg.h.in`、`tools/verify/demo/demo_solver.cpp` |
| `Convergence.h` | 7 | 4 | 7 | 1 | 0 | **19** | `include/XF/Solver/{Analysis,CoupledFault,Fault,Explicit,FaultText,Nonlinear,Transient}.h`、`src/Solver/{Heat/Heat,Fluid/Fluid,FaultText/FaultText,Convergence/Convergence}.cpp`、7 个 `tests/Unit/Solver/Test*.cpp`、`tools/verify/demo/demo_solver.cpp` |
| `Coupled.h` | 1 | 2 | 1 | 0 | 0 | **4** | `include/XF/Solver/CoupledFault.h`、`src/Solver/Coupled/Coupled.cpp`、`src/Solver/Coupled/Stub.cpp`、`tests/Unit/Solver/TestCoupled.cpp` |
| `CoupledFault.h` | 0 | 2 | 2 | 0 | 0 | **4** | `src/Solver/SolverInternal.h`、`src/Solver/Coupled/CoupledFault.cpp`、`tests/Unit/Solver/TestCoupledFault.cpp`、`tests/Unit/Solver/TestCoupled.cpp` |
| `CycleSpectrum.h` | 2 | 0 | 0 | 0 | 0 | **2** | `include/XF/Solver/Fatigue.h`、`include/XF/Post/Result.h` |
| `Explicit.h` | 0 | 1 | 0 | 0 | 0 | **1** | `src/Solver/Explicit/Stub.cpp` |
| `Fatigue.h` | 1 | 3 | 2 | 0 | 4 | **10** | `include/XF/Solver/FatigueCurve.h`、`src/Solver/Fatigue/{Stub,Fatigue}.cpp`、`src/Solver/SolverInternal.h`、2 个 `tests/Unit/Solver/Test*.cpp`、`docs/DEFECTS/evidence/{fatigue_result_struct_design,result_structsize_audit}.md`（代码块） |
| `FatigueCurve.h` | 0 | 2 | 2 | 0 | 0 | **4** | `src/Solver/Fatigue/Fatigue.cpp`、`src/Solver/FatigueCurve/FatigueCurve.cpp`、2 个 `tests/Unit/Solver/Test*.cpp` |
| `Fault.h` | 2 | 9 | 9 | 1 | 0 | **21** | `include/XF/Solver/{CoupledFault,LayerCtx}.h`、9 个 `src/Solver/**` 源文件、9 个 `tests/Unit/Solver/Test*.cpp`、`tools/verify/demo/demo_solver.cpp` |
| `FaultText.h` | 0 | 1 | 1 | 0 | 0 | **2** | `src/Solver/FaultText/FaultText.cpp`、`tests/Unit/Solver/TestFaultText.cpp` |
| `Fluid.h` | 0 | 2 | 1 | 0 | 0 | **3** | `src/Solver/Fluid/Fluid.cpp`、`src/Solver/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestFluid.cpp` |
| `Heat.h` | 0 | 3 | 1 | 1 | 0 | **5** | `src/Solver/Heat/Heat.cpp`、`src/Solver/Analysis/Analysis.cpp`、`src/Solver/SolverInternal.h`、`tests/Unit/Solver/TestHeat.cpp`、`tools/verify/demo/demo_solver.cpp` |
| `LayerCtx.h` | 0 | 10 | 8 | 1 | 0 | **19** | 10 个 `src/Solver/**` 源文件、8 个 `tests/Unit/Solver/Test*.cpp`、`tools/verify/demo/demo_solver.cpp` |
| `Nonlinear.h` | 0 | 1 | 0 | 0 | 0 | **1** | `src/Solver/Nonlinear/Stub.cpp` |
| `Optimization.h` | 0 | 2 | 0 | 0 | 0 | **2** | `src/Solver/Optimization/Stub.cpp`、`src/Solver/Analysis/Analysis.cpp` |
| `Spectral.h` | 0 | 3 | 1 | 1 | 0 | **5** | `src/Solver/Spectral/Spectral.cpp`、`src/Solver/Analysis/Analysis.cpp`、`src/Solver/SolverInternal.h`、`tests/Unit/Solver/TestSpectral.cpp`、`tools/verify/demo/demo_solver.cpp` |
| `Transient.h` | 0 | 3 | 1 | 1 | 0 | **5** | `src/Solver/Transient/Transient.cpp`、`src/Solver/Analysis/Analysis.cpp`、`src/Solver/SolverInternal.h`、`tests/Unit/Solver/TestTransient.cpp`、`tools/verify/demo/demo_solver.cpp` |
| **合计** | **16** | **49** | **47** | **7** | **4** | **123** | **49 个文件** |

> **形态枚举结论（重要）**：全仓 **123 处** Solver 头的 `#include` 指令**全部**是 `#include "XF/Solver/<Name>.h"`（双引号 + `XF/` 前缀 + 正斜杠）这一种形态。
> **不存在**：尖括号形态 `<XF/Solver/...>`、相对路径形态（`"X.h"` / `"../Solver/X.h"`）、`Solver/X.h` 裸形态。
> ⇒ **改写口径唯一**（把 `XF/Solver/X.h` 换成 `XF/Solver/<簇>/X.h`），无需逐形态分支。
> 复现：R2（分目录 content 模式 + 仓级 count 模式）。

---

## 2. 目标归属表

### 2.1 裁定 180 已点名的 16 个头（**直接引用，不自行改动**）

裁定 180 裁定 ④ 原文（`docs/DEFECTS/D-10-dense-rulings.md:3667-3674`）：

> **✅ 裁定 ④（`include/XF/Solver` 目录目标结构定案 —— 现状 16 个平铺头 / 3847 行 · `depscan` D003 软阈 12）**：按**簇**分子目录，**每个 ≤ 4 头** ⇒
> `core/` —— `Analysis.h` · `Convergence.h` · `LayerCtx.h`；
> `fault/` —— `Fault.h` · `FaultText.h`；
> `algo/` —— `Explicit.h` · `Nonlinear.h` · `Optimization.h` · `Transient.h`；
> `coupled/` —— `Coupled.h` · `CoupledFault.h`；
> `physics/` —— `Fluid.h` · `Heat.h` · `Spectral.h`；
> `fatigue/` —— `Fatigue.h` · `FatigueCurve.h`

**定案依据（裁定 180 原文口径）**：按**簇**分子目录 · 每个 ≤4 头 ⇒ 扇出从 16 变 6×≤4 ⇒ 低于 `depscan` 软阈 12；⚠ **不动** `depscan` 的软阈（改阈 = 放松判据 ⇒ 不许）；⚠ D003 **仍只告警不判红**（登记 ≠ 豁免）。
**时序依据（裁定 180 裁定 ③）**：排在所有 Solver 公共面变更之后 ⇒ 头路径**只搬一次** ⇒ ABI 基线**只重基线一次**。

### 2.2 归属表（**候选方案** —— 待负责人裁定）

| 子目录 | 头（目标路径） | 头数 | ≤4 ？ | 归属依据 |
|---|---|---|---|---|
| `include/XF/Solver/core/` | `Analysis.h` · `Convergence.h` · `LayerCtx.h` | 3 | ✅ | 裁定 180 点名（**求解骨架**：步序列容器 / 步进判定 / 层内上下文） |
| `include/XF/Solver/fault/` | `Fault.h` · `FaultText.h` | 2 | ✅ | 裁定 180 点名（**故障通道**：ctx 级 fault 槽 + 故障文本状态码通道） |
| `include/XF/Solver/algo/` | `Explicit.h` · `Nonlinear.h` · `Optimization.h` · `Transient.h` | 4 | ✅（**余量 0**） | 裁定 180 点名（**求解算法**：显式 / 非线性 / 优化 / 瞬态） |
| `include/XF/Solver/coupled/` | `Coupled.h` · `CoupledFault.h` | 2 | ✅ | 裁定 180 点名（**耦合族**：弱/强耦合 + 耦合故障带出） |
| `include/XF/Solver/physics/` | `Fluid.h` · `Heat.h` · `Spectral.h` | 3 | ✅ | 裁定 180 点名（**物理域**：流体 / 热 / 谱） |
| `include/XF/Solver/fatigue/` | `Fatigue.h` · `FatigueCurve.h` · **`CycleSpectrum.h`（← 待裁点 ①）** | 3 | ✅ | 前两个裁定 180 点名；第三个是**补位**（裁定 180 的名单写成时该头尚未下沉，见 §2.3） |
| **合计** | **17 个头** | 6 个子目录 | **✅ 全部 ≤4** | — |

⇒ **「每目录 ≤4 头」在数学上可满足**（无需替代切分），**最大目录 `algo/` 恰好 4**（余量 0 ⇒ 再加一个头就必须再切）。

### 2.3 待裁点 ①：`CycleSpectrum.h` 的归属（**裁定 180 未覆盖**）

**事实**：裁定 180 的名单只覆盖 16 个头；第 17 个头 `CycleSpectrum.h` 是**裁定 138 / 181「载体下沉」**后才落到 `include/XF/Solver/` 的（裁定 180 写的是「16 个 / 3847 行」，实测已是「17 个 / 4179 行」）⇒ **裁定 180 的定案名单对这个头没有规定**。

| 候选 | 方案 | 头数 | 支持依据 | 反向风险 |
|---|---|---|---|---|
| **A（推荐）** | `fatigue/CycleSpectrum.h` | fatigue = 3 | ① 裁定 138/181 的语境就是**疲劳族载体下沉**；② `Fatigue.h` 直接 include 它；③ `include/XF/Post/Result.h` 也 include 它 ⇒ 它是**疲劳族的输入载体**；④ 保持裁定 180 的**「6 个子目录」**不变（不新增第 7 个目录） | 它被 `Post/Result.h`（L9）反向依赖 ⇒ 放在 `fatigue/` 下仍**跨族可见**，不构成新的层序问题（`depscan` 按 `LAYERS["Solver"]=8` 判，`Post`=9 ⇒ Solver→Post 是**向下**，合法） |
| **B** | `core/CycleSpectrum.h` | core = 4 | 它是**纯数据载体**且被 fatigue 与 post **共用** ⇒ 放 core 更像「公共载体」 | core 的三头（Analysis/Convergence/LayerCtx）都是**求解骨架**语义 ⇒ 一个「循环历程数据载体」混进去语义不齐；且 core 达 4 ⇒ **余量归零** |
| **C** | 新增 `cyclespectrum/`（第 7 个目录） | 1 | 与各头盒式头的「模块：solver / cyclespectrum」自述**完全一致**，也与 `src/Solver/` 的**按族一目录**惯例一致 | ⚠ **违反裁定 180 的「6 子目录」定案** ⇒ 需负责人**改裁定**；且 1 头目录对「扇出 ≤4」无增益 |

⇒ **我建议 A**（保持 6 个目录 + 疲劳族语义内聚 + 不改裁定）；**但归属是负责人的决策权**，请裁。

### 2.4 待裁点 ②：子目录名与 `depscan` 词表 / 族名口径的关系

裁定 180 自己留了一条登记：

> ⚠ **登记（不在本波范围）**：`include/XF/Solver` 的**子目录名**（`core` / `fault` / `algo` / `coupled` / `physics` / `fatigue`）在**执行批**时若与既有 `depscan` 词表或族名口径冲突 ⇒ 以**族名口径门禁**（`tools/family_name.py`）为准 ⇒ 届时逐处核对。

**我已逐处核对，结论**：

| 核对对象 | 是否受影响 | 实测 |
|---|---|---|
| `tools/depscan.py` 的 `LAYERS` | ✅ **不受影响** | `LAYERS["Solver"]=8` 是**按第 1 段路径**取层号；子目录化后第 1 段仍是 `Solver` ⇒ 层号判定不变（R8 已实测当前 D003 输出） |
| `tools/depscan.py` 的 `INCLUDE_RE` | ✅ **不受影响** | 正则 `#\s*include\s*"XF/([A-Za-z0-9_/]+)\.h"` 允许路径含 `/` ⇒ `"XF/Solver/core/Analysis.h"` 仍能取到 `Solver` ⇒ D001 依赖向上判定不变 |
| `tools/depscan.py` 的 D003 扇出 | ✅ **按预期消警** | D003 统计的是**目录下的 `.h/.cpp` 文件数**；搬迁后 `include/XF/Solver/` 直挂 0 个、6 个子目录各 ≤4 ⇒ 软阈 12 不再触发 |
| `tools/depscan.py` 的 D004 include/src 镜像 | ✅ **不受影响** | D004 用 `rel.stem`（**文件名**，与目录无关）⇒ `Solver/core/Analysis.h` 的 stem 仍是 `Analysis` ⇒ 镜像判定不变 |
| `tools/family_name.py` | ⚠ **受影响，但只需重生成清单** | `list_drift()` 的比较口径是**四元组（族类型名 · **声明头** · 成员全名 · 简称）** ⇒ **头路径是键的一部分** ⇒ 搬迁后 FN002 会判红 ⇒ 须重生成 `family_name_list.md` §5.2 的机器可读族表块（R6） |

### 2.5 待裁点 ③：include 侧 6 目录 vs src 侧 15 族目录的**不对称**

**事实**：`src/Solver/` **已经**是「按族一目录」（`Analysis/`、`Coupled/`、`Fatigue/`…）；`include/XF/Solver/` 至今是平铺 ⇒ **两侧当前已经不对称**。裁定 180 的 6 子目录方案会把这个不对称**从「平铺 vs 15 族」变成「6 簇 vs 15 族」**。

- `02 篇 §6` 的目录树（`txt/XF/02_分层架构与数据流.md:157-158`）写的是 **`Solver/ Post/ Comp/ Runtime/ IO/`**（**层级**粒度），并标注「`src/` 实现层（目录与 include 镜像）」⇒ **6 子目录不违反该条**（它约束的是层，不是族）。
- `tools/depscan.py` 的 D004 镜像检查按 **stem** 判 ⇒ **没有任何门禁会发现这个不对称**。
- ⇒ **这是设计取舍，不是违规**：若负责人希望 include 侧与 src 侧**逐族对齐**，唯一解是 17 个单头目录（裁定 180「6 子目录」定案需改）。**我不自行裁决，登记为待裁项。**

---

## 3. 施工影响面清单

### 3.1 A 类：编译期 `#include` 指令 —— **123 处 / 49 文件**（**必须改，否则编译失败**）

格式：`文件:行` ⇒ 改成 `XF/Solver/<簇>/<Name>.h`。**A2（include 守卫改名 · 与 A1 同批）**：每个头**三行**（`#ifndef` · `#define` · 收尾 `#endif /* … */`）⇒ **17 头 × 3 = 51 行** ⇒ 改成**路径派生名** `XF_SOLVER_<簇>_<NAME>_H`（例：`core/Analysis.h` ⇒ `XF_SOLVER_CORE_ANALYSIS_H`；`fault/Fault.h` ⇒ `XF_SOLVER_FAULT_FAULT_H`）⇒ 判据 `tools/plancheck.py:128`（`want = rel[:-2].replace("/", "_").upper() + "_H"`）⇒ ⇒ **不改则 P003 判红 17 处**（本机实测：隔离树把 17 头搬进子目录而守卫未改 ⇒ `扫描 69 文件，发现 17 处` ⇒ 退出码 1；按 A2 改名 51 行后 ⇒ `发现 0 处` ⇒ 退出码 0）⇒ ⇒ **A1 与 A2 必须同批**（§5 批 M1 步骤 2）⇒ ⚠ **编译器不会报错**（宏名对 C++ 语义无影响）⇒ **只有 `plancheck.py` 兜得住** ⇒ 必须留在 M1 第 7 步门禁全量里；✅ **不增加 ABI 漂移**（实测：仅差这 51 行时 ABI 快照逐行相同 ⇒ 重基线仍是 **1 次**）。

**`Analysis.h` ⇒ `XF/Solver/core/Analysis.h`（16 处）**
```
include/XF/Runtime/Session.h:66
include/XF/IO/ModelIO.h:54
include/XF/Solver/FatigueCurve.h:77
src/Solver/Analysis/Analysis.cpp:127
tests/Unit/Solver/TestAnalysis.cpp:70
tests/Unit/Solver/TestCoupled.cpp:43
tests/Unit/Solver/TestCoupledFault.cpp:55
tests/Unit/Solver/TestFatigue.cpp:62
tests/Unit/Solver/TestFatigueCurve.cpp:48
tests/Unit/Solver/TestFluid.cpp:52
tests/Unit/Solver/TestHeat.cpp:54
tests/Unit/Solver/TestLayerCtx.cpp:52
tests/Unit/Solver/TestSpectral.cpp:54
tests/Unit/Solver/TestTransient.cpp:51
tests/Gate/cases/D001_neg.h.in:2
tools/verify/demo/demo_solver.cpp:22
```

**`Convergence.h` ⇒ `XF/Solver/core/Convergence.h`（19 处）**
```
include/XF/Solver/Analysis.h:66
include/XF/Solver/CoupledFault.h:100
include/XF/Solver/Fault.h:57
include/XF/Solver/Explicit.h:59
include/XF/Solver/FaultText.h:71
include/XF/Solver/Nonlinear.h:51
include/XF/Solver/Transient.h:74
src/Solver/Heat/Heat.cpp:48
src/Solver/Fluid/Fluid.cpp:55
src/Solver/FaultText/FaultText.cpp:50
src/Solver/Convergence/Convergence.cpp:68
tests/Unit/Solver/TestConvergence.cpp:52
tests/Unit/Solver/TestAnalysis.cpp:73
tests/Unit/Solver/TestCoupled.cpp:44
tests/Unit/Solver/TestFluid.cpp:53
tests/Unit/Solver/TestHeat.cpp:55
tests/Unit/Solver/TestSpectral.cpp:55
tests/Unit/Solver/TestTransient.cpp:52
tools/verify/demo/demo_solver.cpp:23
```

**`Fault.h` ⇒ `XF/Solver/fault/Fault.h`（21 处）**
```
include/XF/Solver/CoupledFault.h:102
include/XF/Solver/LayerCtx.h:64
src/Solver/Heat/Heat.cpp:49
src/Solver/Transient/Transient.cpp:54
src/Solver/Fluid/Fluid.cpp:56
src/Solver/Analysis/Analysis.cpp:131
src/Solver/Spectral/Spectral.cpp:54
src/Solver/Coupled/Coupled.cpp:56
src/Solver/Coupled/CoupledFault.cpp:88
src/Solver/Convergence/Convergence.cpp:70
src/Solver/Fault/Fault.cpp:34
tests/Unit/Solver/TestAnalysis.cpp:74
tests/Unit/Solver/TestCoupled.cpp:46
tests/Unit/Solver/TestCoupledFault.cpp:58
tests/Unit/Solver/TestFluid.cpp:54
tests/Unit/Solver/TestHeat.cpp:56
tests/Unit/Solver/TestLayerCtx.cpp:56
tests/Unit/Solver/TestSolverFault.cpp:30
tests/Unit/Solver/TestSpectral.cpp:56
tests/Unit/Solver/TestTransient.cpp:53
tools/verify/demo/demo_solver.cpp:24
```

**`LayerCtx.h` ⇒ `XF/Solver/core/LayerCtx.h`（19 处）**
```
src/Solver/Heat/Heat.cpp:50
src/Solver/Transient/Transient.cpp:55
src/Solver/Fluid/Fluid.cpp:57
src/Solver/Analysis/Analysis.cpp:132
src/Solver/Spectral/Spectral.cpp:55
src/Solver/SolverInternal.h:102
src/Solver/Coupled/Coupled.cpp:57
src/Solver/Coupled/CoupledFault.cpp:89
src/Solver/Convergence/Convergence.cpp:71
src/Solver/LayerCtx/LayerCtx.cpp:52
tests/Unit/Solver/TestAnalysis.cpp:75
tests/Unit/Solver/TestCoupled.cpp:47
tests/Unit/Solver/TestCoupledFault.cpp:59
tests/Unit/Solver/TestFluid.cpp:55
tests/Unit/Solver/TestHeat.cpp:57
tests/Unit/Solver/TestLayerCtx.cpp:53
tests/Unit/Solver/TestSpectral.cpp:57
tests/Unit/Solver/TestTransient.cpp:54
tools/verify/demo/demo_solver.cpp:25
```

**`Fatigue.h` ⇒ `XF/Solver/fatigue/Fatigue.h`（10 处）**
```
include/XF/Solver/FatigueCurve.h:78
src/Solver/Fatigue/Stub.cpp:34
src/Solver/Fatigue/Fatigue.cpp:61
src/Solver/SolverInternal.h:99
tests/Unit/Solver/TestFatigue.cpp:63
tests/Unit/Solver/TestFatigueCurve.cpp:49
docs/DEFECTS/evidence/fatigue_result_struct_design.md:668   ← 文档代码块（见 §3.3）
docs/DEFECTS/evidence/fatigue_result_struct_design.md:725   ← 文档代码块
docs/DEFECTS/evidence/result_structsize_audit.md:568        ← 文档代码块
docs/DEFECTS/evidence/result_structsize_audit.md:589        ← 文档代码块
```

**其余 12 个头（合计 38 处）**

| 头 ⇒ 新路径 | 处数 | 全部位置 |
|---|---|---|
| `Coupled.h` ⇒ `XF/Solver/coupled/Coupled.h` | 4 | `include/XF/Solver/CoupledFault.h:101` · `src/Solver/Coupled/Coupled.cpp:53` · `src/Solver/Coupled/Stub.cpp:35` · `tests/Unit/Solver/TestCoupled.cpp:40` |
| `CoupledFault.h` ⇒ `XF/Solver/coupled/CoupledFault.h` | 4 | `src/Solver/SolverInternal.h:101` · `src/Solver/Coupled/CoupledFault.cpp:84` · `tests/Unit/Solver/TestCoupledFault.cpp:56` · `tests/Unit/Solver/TestCoupled.cpp:45` |
| `CycleSpectrum.h` ⇒ `XF/Solver/fatigue/CycleSpectrum.h` | 2 | `include/XF/Solver/Fatigue.h:106` · `include/XF/Post/Result.h:80` |
| `Explicit.h` ⇒ `XF/Solver/algo/Explicit.h` | 1 | `src/Solver/Explicit/Stub.cpp:34` |
| `FatigueCurve.h` ⇒ `XF/Solver/fatigue/FatigueCurve.h` | 4 | `src/Solver/Fatigue/Fatigue.cpp:62` · `src/Solver/FatigueCurve/FatigueCurve.cpp:49` · `tests/Unit/Solver/TestFatigue.cpp:64` · `tests/Unit/Solver/TestFatigueCurve.cpp:50` |
| `FaultText.h` ⇒ `XF/Solver/fault/FaultText.h` | 2 | `src/Solver/FaultText/FaultText.cpp:48` · `tests/Unit/Solver/TestFaultText.cpp:36` |
| `Fluid.h` ⇒ `XF/Solver/physics/Fluid.h` | 3 | `src/Solver/Fluid/Fluid.cpp:52` · `src/Solver/Analysis/Analysis.cpp:134` · `tests/Unit/Solver/TestFluid.cpp:49` |
| `Heat.h` ⇒ `XF/Solver/physics/Heat.h` | 5 | `src/Solver/Heat/Heat.cpp:45` · `src/Solver/Analysis/Analysis.cpp:133` · `src/Solver/SolverInternal.h:100` · `tests/Unit/Solver/TestHeat.cpp:51` · `tools/verify/demo/demo_solver.cpp:27` |
| `Nonlinear.h` ⇒ `XF/Solver/algo/Nonlinear.h` | 1 | `src/Solver/Nonlinear/Stub.cpp:33` |
| `Optimization.h` ⇒ `XF/Solver/algo/Optimization.h` | 2 | `src/Solver/Optimization/Stub.cpp:34` · `src/Solver/Analysis/Analysis.cpp:135` |
| `Spectral.h` ⇒ `XF/Solver/physics/Spectral.h` | 5 | `src/Solver/Spectral/Spectral.cpp:52` · `src/Solver/Analysis/Analysis.cpp:136` · `src/Solver/SolverInternal.h:103` · `tests/Unit/Solver/TestSpectral.cpp:51` · `tools/verify/demo/demo_solver.cpp:28` |
| `Transient.h` ⇒ `XF/Solver/algo/Transient.h` | 5 | `src/Solver/Transient/Transient.cpp:52` · `src/Solver/Analysis/Analysis.cpp:137` · `src/Solver/SolverInternal.h:104` · `tests/Unit/Solver/TestTransient.cpp:48` · `tools/verify/demo/demo_solver.cpp:26` |

### 3.2 B 类：**生成的桩** —— 5 个文件（**必须重新生成，否则 G11 判红**）

`tools/gen_stub.py:843` 在桩正文里写 `a(f'#include "{inc_path}"')`，其中 `inc_path = f"XF/{h.rel.as_posix()}"` ⇒ **桩的 include 行随公共头路径变化**。
`tools/gen_stub.py:995` 的桩目标路径 = `src/<层>/<h.rel.stem>/Stub.cpp` ⇒ **用文件名而非目录名** ⇒ 搬迁**不会**把桩挪到 `src/Solver/core/`（**这一点是搬迁可行性的关键**，已逐处核对）。

| 需重生成的桩 | 对应公共头 | 桩内 include 行现状 | 搬迁后应为 |
|---|---|---|---|
| `src/Solver/Coupled/Stub.cpp` | `Coupled.h` | `#include "XF/Solver/Coupled.h"`（:35） | `#include "XF/Solver/coupled/Coupled.h"` |
| `src/Solver/Explicit/Stub.cpp` | `Explicit.h` | `#include "XF/Solver/Explicit.h"`（:34） | `#include "XF/Solver/algo/Explicit.h"` |
| `src/Solver/Fatigue/Stub.cpp` | `Fatigue.h` | `#include "XF/Solver/Fatigue.h"`（:34） | `#include "XF/Solver/fatigue/Fatigue.h"` |
| `src/Solver/Nonlinear/Stub.cpp` | `Nonlinear.h` | `#include "XF/Solver/Nonlinear.h"`（:33） | `#include "XF/Solver/algo/Nonlinear.h"` |
| `src/Solver/Optimization/Stub.cpp` | `Optimization.h` | `#include "XF/Solver/Optimization.h"`（:34） | `#include "XF/Solver/algo/Optimization.h"` |

⇒ 重生成命令：`python3 tools/gen_stub.py --root .`（写盘）；验收：`python3 tools/gen_stub.py --check --root .`。

### 3.3 C 类：**文档路径引用** —— 分两类，处置口径不同（**待裁点 ④**）

| 类别 | 形态 | 数量 | 搬迁后 | 建议处置 |
|---|---|---|---|---|
| **C1 带行号** | `include/XF/Solver/X.h:NNN` / `Solver/X.h:NNN` | **389 处 / 33 文件**（其中全路径形态 **199 处 / 27 文件**，裸形态 190 处） | **路径不存在 ⇒ 读者扑空**（行号本身仍有效，因搬迁不改内容、不改行号） | 见 §3.3.1 两个方案 |
| **C2 纯路径** | `include/XF/Solver/X.h`（无行号） | **1298 处 / 75 文件**（减去 C1 的 199 ⇒ 约 1099 处） | 路径不存在 ⇒ 读者扑空 | 同上 |
| **C3 目录级** | `include/XF/Solver/`（不以 `.h` 结尾） | **81 处** | **不受影响**（目录仍在，只是下面多了 6 个子目录） | 无需改动 |

> 全仓 `include/XF/Solver/` 字面路径合计 **1298 + 81 = 1379 处 / 75 个文件**（R10 / R11）。

**C1 的分布（前 12 个文件）**：`docs/DEFECTS/evidence/hdr_line_ref_audit.md`（67）· `docs/DEFECTS/evidence/result_structsize_audit.md`（65）· `docs/DEFECTS/evidence/fatigue_curve_channel.md`（29）· `docs/DEFECTS/evidence/math_noconverge_scope.md`（18）· `docs/DEFECTS/evidence/l8_fault_writeback_scope.md`（15）· `docs/DEFECTS/evidence/g15_pm001_ledger.md`（15）· `docs/DEFECTS/evidence/fatigue_family_wiring.md`（14）· `docs/DEFECTS/evidence/l8_ctx_source_design.md`（13）· `docs/DEFECTS/evidence/solver_fault_outlet.md`（13）· `docs/DEFECTS/D-10-dense-rulings.md`（33）· `docs/BACKLOG/queue.json`（6）· `txt/XF/22_接口先行与头文件冻结计划.md`（2）。

#### 3.3.1 C1/C2 的两个处置方案（**待裁点 ④ · 请裁**）

| 方案 | 做法 | 优点 | 代价 |
|---|---|---|---|
| **甲（推荐）** | **只改「活文档」**（`docs/BREAKING-CHANGES.md` · `txt/XF/**` · `docs/BACKLOG/**` · 本文件）；**历史证据件逐字保留旧路径**（它们描述的是**当时**的事实），改为在 `docs/BREAKING-CHANGES.md` 的 **B-7** 条目里给一张**新旧路径对照表**（17 行）供读者反查 | 改动量小；**不篡改历史快照**（证据件 = 当时事实，这是本目录的立意） | 读者按旧路径直接查会扑空 ⇒ 靠对照表兜底（不是零信息） |
| **乙** | 历史证据件也逐条改新路径（约 1298 处） | 读者可直接打开 | ⚠ **改写了历史证据件**（违反「证据件 = 当时事实」口径）；工作量 ≈ §3.1 的 6 倍；且 `docs/DEFECTS/D-10-dense-rulings.md`（裁定台账）里那 145 处**裁定原文引用**一旦改写 ⇒ 裁定原文被篡改 ⇒ **不可接受**（裁定 180 自己就强调「不静默改写，原句均保留作考古线索」） |

⇒ **我建议甲**：台账与证据件的旧路径**逐字保留**，只在 `B-7` 给出对照表。
⚠ **D 轴提醒**：裁定 184 的 D 轴只豁免**「自述行号以某 commit 为准」**的文档，**不是**全部证据件 ⇒ 方案甲也不是「自动豁免」，而是**逐件裁定**。
⚠ **本项须等 D 轴复核裁定**（队列项 `DOC-LINE-REF-DAXIS-RECHECK`，采样时 `ready`）⇒ 因为**「哪些引用属历史引用 · 不许改」正是 D 轴要回答的问题** ⇒ ⇒ **D 轴的逐件清单就是方案甲的「保留名单」** ⇒ ⇒ 不等它就拍方案 = 猜。**M1（纯路径搬迁）不必等**。

### 3.4 D 类：**门禁 / 工具侧路径依赖**（**必须改，否则静默失能或判红**）

| 位置 | 形态 | 搬迁后 | 严重级 | 处置 |
|---|---|---|---|---|
| `tools/failmatrix.py:536` | `到期判据=头rev:include/XF/Solver/Analysis.h>4 \|` | 该头路径不存在 ⇒ 工具按「不猜 ⇒ 永不到期」处理 ⇒ 打印 ⚠「到期判据不可解析」⇒ **不判红** | ⚠ **静默失能**（前瞻承诺的到期牙没了） | **必须同批改**成新路径（`include/XF/Solver/core/Analysis.h>4`）。⚠ 改后语义不变（`Analysis.h` 当前 rev = **4**，阈值 `>4` ⇒ 当前**未到期**；新路径读到的仍是 rev 4） |
| `docs/DEFECTS/evidence/family_name_list.md` §5.2 | 机器可读族表块 `F <族类型名> <声明头> <成员全名> <简称>` | **头路径是四元组键的一部分** ⇒ FN002「清单与公共头族表漂移」⇒ **判红** | 🔴 **判红** | 重生成：`python3 tools/family_name.py --emit-family-table --root .`（R6） |
| `docs/ABI/XF_0.2.0-abi.txt` | `# include/XF/Solver/X.h` 标记行 ×17 | 标记行变 ⇒ `abi.py --check` 退出码 1 | 🔴 **判红** | 重基线：`python3 tools/abi.py --accept --root .`（**1 次**，见 §4） |
| `docs/ABI/XF_0.2.0-abi-ptr.txt` | `# include/XF/Solver/X.h` 标记行 ×12 | 标记行变；`abi_ptr.py` 的比较键是 `struct.field`（**不含路径**）⇒ **不产生条目漂移**，但基线文本与树不再一致 | ⚠ 陈旧（不判红） | 同批重基线，保持基线与树同步 |
| `docs/ABI/XF_0.2.0-handle-outdepth.txt` | `P <头路径> <函数> <形参> …`（**路径是键**） | 台账键变 ⇒ HO002「整数句柄族出参消失」⇒ **判红** | 🔴 **判红** | 重基线：`python3 tools/handle_outdepth.py --accept --root .` |
| `docs/ABI/XF_0.2.0-typedef-prose.txt` | `# include/XF/Solver/X.h` 标记行 ×2 | 标记行变；`typedef_prose.py` 的比较键是 typedef **名**（`key = self.name`）⇒ 不产生 TP002 漂移 | ⚠ 陈旧（不判红） | 同批重基线 |
| `tools/plancheck.py:53` / `tools/dispatch.py:29,30,64,65` / `tools/deadopts.py:46,438,474` / `tools/abi_ptr.py:120` | **注释里的路径举例** | 不影响判据 | ⚪ 无 | 可不改（注释），但若追求「全仓路径无旧值」则一并更新 |

### 3.5 E 类：**不需要改**的（已逐处核对，避免过度施工）

| 项 | 结论 | 依据 |
|---|---|---|
| `CMakeLists.txt:159` `install(DIRECTORY include/XF DESTINATION …)` | ✅ **不用改** | 安装规则是**目录级** ⇒ 子目录自动随行 |
| `src/CMakeLists.txt` / `tests/CMakeLists.txt` | ✅ **不用改** | 命中的 `include/XF/Solver/` 全是**注释**（无头文件清单、无 per-file 路径） |
| `tools/gen_stub.py` 的**桩目标目录** | ✅ **不用改** | `module_dir(h) = h.rel.stem`（**文件名**不是目录名）⇒ 桩仍落 `src/Solver/Analysis/Stub.cpp` 等原位 |
| 头文件**内容**（**除 include 守卫宏名外**） | ✅ **不用改** | 搬迁不触碰头正文 ⇒ 行号不变 ⇒ 全部 `X.h:NNN` 行号引用**仍然有效**（只是路径要改）；⚠ **原「include 守卫 `XF_SOLVER_<NAME>_H` 与路径无关 ⇒ 无需改」的论断不成立（本次已就地订正）** —— 守卫名**由路径派生**（`tools/plancheck.py:128`）⇒ ⇒ **必须改名** ⇒ 51 行书写面与改名清单见 §3.1 的 **A2**，施工步骤见 §5 批 M1 **步骤 2** |
| `tools/depscan.py` 的 `LAYERS` / `INCLUDE_RE` / D004 | ✅ **不用改** | 见 §2.4 |

---

## 4. ABI 影响

### 4.1 「按头分组」的口径（`tools/abi.py`）

| 事实 | 位置 | 对搬迁的含义 |
|---|---|---|
| `snapshot()` 逐公共头产出 `# <仓库相对路径>` 作为**分组标记**，其后是该头的 `FN` / `EN` / `FL` 条目 | `tools/abi.py:478-500` | 换头文件 ⇒ **分组标记行变** |
| `fl_entries(text)` 返回 `(所属头文件, 条目文本)` 逐条 | `tools/abi.py:506-515` | 分组键变 ⇒ 同一条目在新旧快照里**归属的头路径不同** |
| `public_headers(root)` = `sorted(base.rglob("*.h"))` | `tools/abi.py:280-282` | ⚠ **子目录自动纳入**（无需改工具）⇒ 但**排序按路径** ⇒ 搬迁会改变**条目在快照中的先后次序** |
| `field_report()` 的「纯重排」分支：`sorted(old_names)==sorted(new_names)` 且 `old_names!=new_names` ⇒ 报 1 条「字段·顺序变化」；若 `sorted(old_lines)==sorted(new_lines)`（**纯搬迁 ⇒ 条目文本完全相同**）⇒ **不再逐条报属性变化** | `tools/abi.py:634-653` | ⇒ **搬迁不会产生「N 条字段新增」**（见 §4.2 的纠正） |
| `--check` 先做**整行集合差**：`set(old)-set(new)` / `set(new)-set(old)` | `tools/abi.py:813-821` | ⇒ 报出 **17 行删除 + 17 行新增**（全是 `# <路径>` 标记行） |

### 4.2 ⚠ 对任务简报原假设的**实测纠正**

任务简报写「换头文件 ⇒ 同名字段算**新增**」。**按 `tools/abi.py` 的实际实现（rev4，本机源码），纯搬迁不会产生「字段新增」**：

- `FIELD_RE` 要求 `^\s{4}` + 类型白名单 ⇒ **不可能**匹配 `#include` 行；
- `SIG_RE` 要求行首是字母且含 `Xf…(…)` ⇒ **不可能**匹配 `#include` 行（行首是 `#`）；
- `ENUM_RE` 匹配 `typedef enum X {…} X;` ⇒ 与 include 行无关。

⇒ **搬迁（只改 `#include` 行 + 守卫宏名 51 行（§3.1-A2）+ 移文件，不动头正文）⇒ `FL`/`FN`/`EN` 条目文本 100% 不变** ⇒ **「新增字段数 = 0」**（守卫三行不是声明：`SIG_RE` 要求行首字母 · `FIELD_RE` 要求 4 空格缩进 + 类型白名单 · 守卫 `#define` 无值 ⇒ `abi.py` 的 `_scan_defines` 不收 ⇒ 改名**不进基线**；已实测：仅差这 51 行时 ABI 快照逐行相同）。
**变的只有两样**：① 17 条 `# <路径>` 标记行；② 快照内条目的**排列顺序**（因为按路径排序）。

### 4.3 量化（实测）

| 量 | 实测值 | 复现 |
|---|---|---|
| 全仓 ABI 基线 | `2688 行 / 2213 条条目`（FL **1262** · FN **450** · EN **501**） | R4 |
| 公共头总数 | **69**（= 基线里 69 条 `# ` 标记行） | R4 |
| **Solver 族条目合计** | **635 条**（FL **384** · FN **80** · EN **171**）＝ 全量的 **28.7 %** | R4 |
| 搬迁后**条目文本变化** | **0 条**（635 条逐字不动） | §4.2 推导 |
| 搬迁后**标记行变化** | **17 行删除 + 17 行新增 = 34 行**（全是 `# include/XF/Solver/…`） | R4 + 路径映射 |
| 搬迁后**条目顺序** | 变（17 个头在 `Solver/` 组内的相对次序由「字母序（平铺）」变为「子目录名序 → 文件名序」） | `sorted(rglob)` 语义 |
| `abi.py --check` 搬迁后的**预期输出** | 17 条 `- 删除：# include/XF/Solver/X.h` + 17 条 `+ 新增：# include/XF/Solver/<簇>/X.h` + **1 条** `[字段·顺序变化]` + 归属不可知提示块；**退出码 1** | 由 §4.1 推导 |
| **需要几次重基线** | **1 次**（`python3 tools/abi.py --accept --root .`）——**前提是 17 个头同批搬** | §4.4 |
| 连带需定向重基线的基线/清单 | **共 5 份**：`abi.txt` · `abi-ptr.txt` · `handle-outdepth.txt` · `typedef-prose.txt` · `family_name_list.md` §5.2 | R6 |

### 4.4 ⚠ 分批 ⇒ 重基线次数的**硬约束**

`public_headers()` 按路径排序 ⇒ **每搬一个头，快照内条目顺序就变一次** ⇒ `abi.py --check` 就红一次 ⇒ 每批都得 `--accept` 一次。

| 切分方式 | 重基线次数 | 是否符合裁定 180 §4.2「公共面变更一次到位 ⇒ 头路径只搬一次 ⇒ 基线只重基线一次」 |
|---|---|---|
| **17 个头单批搬** | **1 次** | ✅ 符合 |
| 按 6 个子目录分 6 批 | **6 次** | ❌ 违反（白搬 5 次） |
| 按 6 个子目录分 6 批 + 只在最后一批 `--accept` | 中间 5 批 `abi.py --check` **红** | ❌ 违反「每批都保证可编译 + 可测」 |

⇒ **结论：搬迁本身不可分批**。可分批的只有**不触碰公共头**的前后置工作（§5 的 M0 / M2）。

---

## 5. 分批施工建议

> 排序原则依据 `docs/BACKLOG/README.md` §4.2：**重基线互斥**（动公共头的批次彼此互斥）+ **公共面变更一次到位**（头路径只搬一次）。
> **M1 是唯一的公共面变更批次**（**含 §3.1-A2 的 17 个守卫改名** —— 守卫名**按路径派生** ⇒ 头一动**必须同批改名**；漏做则 `plancheck.py` **P003 判红 17 处**，而**编译器不会报错** ⇒ 只能靠门禁兜住）⇒ 它与**任何其它动公共头的批次**互斥（当前队列里在飞的是 `SANITIZER-CONFIG` 与 `HDR-LINE-REF-AUDIT`，**均不动公共头** ⇒ 不互斥）。

### 批 M0 —— 解锁与登记（**零公共面变更 ⇒ 不触发任何重基线 ⇒ 可与在飞活并行**）

| 涉及文件 | 动作 | 验收命令 |
|---|---|---|
| `docs/BACKLOG/queue.json` | ① `SOLVER-HEADER-FANOUT` 的 `status` 由 `blocked` 翻成 **`ready`**（**6 个 `blockedBy` 已全部 `done`** ⇒ 技术上已解锁，但 `pick_next` 只取 `status==ready` ⇒ **不翻就永远派不出去**）② `owns` 收敛：`include/XF/Solver/` 目录级所有权保留，但**追加** M1 的 6 个子目录与 5 个基线文件，以满足 §4.1 的目录包含关系判冲突 | `python3 tools/dispatch.py --check`（rc=0）· `--status` |
| `docs/DEFECTS/D-10-dense-rulings.md` | 裁定 180 **补记事实**：「名单写成时 `CycleSpectrum.h` 尚未下沉 ⇒ 6 子目录名单只覆盖 16 头；实测现状 17 头 / 4179 行」+ 登记**归属裁决**（§2.3 待裁点 ① 的结论） | — |
| `docs/BREAKING-CHANGES.md` | 新增 **B-7｜`include/XF/Solver` 目录搬迁**（下一号是 B-7，现存 B-0..B-6）⇒ 写明：**计划中 / 尚未执行**、**影响面**（123 处 include · 5 份基线 · 389 处路径引用）、**新旧路径对照表**（17 行）、**「0.2.0 未发布 ⇒ 对宿主零破坏」**的理由（沿用 B-6 的口径） | — |
| `docs/DEFECTS/evidence/README.md` §1 | 登记本文件一行（**证据件必须在此登记**） | — |

⚠ **M0 的边界**：M0 **不得**在任何文件里写「`include/XF/Solver/core/Analysis.h`」这种**搬迁后才存在**的路径 —— 除非该处明确标注「随批 M1 落地」。否则 M0 自身就制造**扑空路径引用**。

### 批 M1 —— **搬迁原子批**（**唯一的公共面变更批次 · 不可再切分**）

| 步骤 | 内容 | 验收命令（逐条 rc=0） |
|---|---|---|
| 1 | **建 6 个子目录** + `git mv` **17 个头**到 §2.2 的目标路径（**一次全搬**，不分组） | `ls include/XF/Solver/*/` |
| 2 | 改 **123 处** `#include` 指令（§3.1-**A1**）**＋ 同批改 17 个头的 51 行 include 守卫（§3.1-**A2**）**：守卫名改**路径派生名** `XF_SOLVER_<簇>_<NAME>_H` ⇒ **前置**：本步**必须**在步骤 1（定最终路径）**之后**（派生名依赖最终路径）⇒ **A1 与 A2 同批** ⇒ **不可拆批**（中途态：include 未改 = 编译断；include 已改而守卫未改 = 编译过但 **P003 判红**） | A1：`grep -rn 'XF/Solver/[A-Za-z0-9_]*\.h' include src tests tools/verify` ⇒ **旧平铺形态零命中**（新路径含 `/` 不被此式匹配）· A2：`python3 tools/plancheck.py --root .` ⇒ **P003 零命中** ⇒ **失败判据**：出现任一 P003（如「守卫名未按路径派生：实为 `XF_SOLVER_ANALYSIS_H`，应为 `XF_SOLVER_CORE_ANALYSIS_H`」）⇒ 本步**未完成**，**不得**进入步骤 3 |
| 3 | **重生成 5 个桩** | `python3 tools/gen_stub.py --root .` ⇒ `python3 tools/gen_stub.py --check --root .` |
| 4 | 改 `tools/failmatrix.py:536` 的到期判据路径 ⇒ `include/XF/Solver/core/Analysis.h>4` | `python3 tools/failmatrix.py --root .`（该行不再报「不可解析」） |
| 5 | **重基线 5 份**：`abi.py --accept` · `abi_ptr.py --accept` · `handle_outdepth.py --accept` · `typedef_prose.py --accept` · `family_name.py --emit-family-table` | 各自 `--check` |
| 6 | 编译 + 全量 ctest | `cmake --preset dev && cmake --build build/dev && ctest --test-dir build/dev` |
| 7 | 门禁全量 | `abi.py --check` · `abi_ptr.py --check` · `handle_outdepth.py --check` · `typedef_prose.py --check` · `family_name.py --check` · `gen_stub.py --check` · `depscan.py`（D003 应**归零**）· `failmatrix.py` · `plancheck.py` · `lint.py` · `dispatch.py --check` |

⚠ **M1 期间 `build/` 是多人共享暂存区** ⇒ 建议用 `CMakePresets.json` 里的**专属构建目录**（勿用共享的 `build/dev`），或与在飞组员约时间窗。
⚠ **M1 不改任何历史证据件的路径**（按 §3.3.1 方案甲）⇒ **M1 提交态会带 389 处扑空路径引用** ⇒ 这就是**必须立刻有 M2** 的理由；且 **B-7 的对照表是 M1 提交态里唯一的「读者可反查」兜底** ⇒ **B-7 必须在 M0 就写好**。

### 批 M2 —— 文档路径回写（**零公共面变更 ⇒ 不触发重基线**）

⚠ **前置**：M2 的**方案选择（甲/乙）须等 `DOC-LINE-REF-DAXIS-RECHECK` 的 D 轴裁定**（§3.3.1）⇒ M2 **不可先于** D 轴复核开跑。

| 范围 | 动作 |
|---|---|
| **活文档**：`docs/BREAKING-CHANGES.md`（B-7 对照表）· `txt/XF/**`（`09 篇` 5 处 · `22 篇` 3 处）· `docs/BACKLOG/**`（README 1 处 · queue.json 6 处）· `docs/DEFECTS/D-10-dense-rulings.md`（33 处带行号 + 145 处纯路径，**逐件裁定**，台账裁定原文不改写） | 改成新路径 |
| **历史证据件**：`docs/DEFECTS/evidence/**`（约 1000 处） | 按 §3.3.1 **方案甲：逐字保留旧路径** + 在 B-7 对照表给出反查路径；**若负责人选方案乙 ⇒ 另立批次，且 `D-10-dense-rulings.md` 的裁定原文仍不改** |
| **门禁基线**（5 份） | 已在 M1 重基线 ⇒ M2 只处理**散文类**文档 |

### 批 M3 —— 收口（**零公共面变更**）

- `docs/DEFECTS/evidence/README.md` §1 索引登记本文件（若 M0 未做）；
- `docs/DEFECTS/evidence/solver_dir_tree.md`（**队列 `owns` 里列的是这个文件名，与本单指定的 `solver_header_fanout_plan.md` 不一致 ⇒ 见 §7 待裁点 ⑤**）；
- 提交（**由负责人统一做**；本单全程未 `git add` / `git commit` / `git push`）。

### 5.1 排队冲突与互斥矩阵（**队列实况 · 采样于 2026-10-22 10:00**）

> ⚠ **队列在本单取证期间被负责人批量结案**（裁定 186–189）⇒ 下表是**采样时刻**的状态；派工前请以 `dispatch.py --status` 的实时输出为准。

| 其它项 | 状态（采样时） | 与 M1 的冲突 | 处置 |
|---|---|---|---|
| `SOLVER-HEADER-FANOUT` 的 6 个 `blockedBy`（`ABI-FL-DIM-VALUE` · `D10-RULING-NUMBER-COLLISION` · `FATIGUE-CYCLE-CARRIER-SINK` · `FATIGUE-MEAN-STRESS` · `FATIGUE-RESULT-STRUCT` · `POST-CYCLESPECTRUM-DFACTOR-SEMANTICS`） | **全部 `done`** | 无（已解锁） | M0 翻 `ready`（**本项自身 `status` 仍是 `blocked` ⇒ 不翻则永远派不出去**） |
| `SANITIZER-CONFIG` | **已 `done`**（裁定 183 结案） | ✅ **共享 `build/` 的冲突已消失** | M1 可用共享 `build/dev`；仍建议用专属构建目录 |
| `HDR-LINE-REF-AUDIT` | **已 `done`**（普查 1095 行 · 3889 处引用 · 正确 985 / 陈旧 1364 / 历史 31 / 扑空 171 ⇒ 裁定 184 已落） | 无 owns 重叠 | — |
| `DOC-LINE-REF-OOB`（扑空 171 处） | **已 `done`**（裁定 189：扑空批次 37 处 / 11 份被引文档 ⇒ 残留 92 处交下一项） | 无 | ⚠ 其订正结果会因 M1 而**再变扑空** ⇒ M2 必须兜住 |
| `DOC-LINE-REF-DAXIS-RECHECK`（D 轴复核：哪些行号属**历史引用 · 不许改**） | **`ready`** | owns 同为 `hdr_line_ref_audit.md`（与 `DOC-LINE-REF-STALE` 互斥） | ⚠ **D 轴裁决直接决定 M2 的范围**（§3.3.1 方案甲 vs 乙）⇒ **M2 的方案选择须等这项裁定**；M1（纯路径搬迁）**不必等** |
| `DOC-LINE-REF-STALE`（1364 处陈旧行号引用） | `blocked` | owns 同上 | 与上一项互斥；M1 会新增约 199 处**路径形态**的失效引用 |
| `SOLVER-HEADER-FANOUT` 自身的 `owns` | `include/XF/Solver/` · `src/Solver/` · `docs/ABI/XF_0.2.0-abi.txt` · `docs/BREAKING-CHANGES.md` · `docs/DEFECTS/evidence/solver_dir_tree.md` | — | M1 的实际写入面**超出**这一组 `owns`（还要动 `tests/**` · `tools/**` · 4 份 ABI 基线 · `family_name_list.md` · `include/XF/{Runtime,IO,Post}/**`）⇒ **M0 应把 `owns` 扩到真实写入面**，否则 `paths_conflict` 判不出真实冲突 |

---

## 6. 复现命令

> 全部在 **WSL** 里跑：`wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && …"`。
> ⚠ **只读命令**；**不得**跑全量构建 / 全量门禁（`build/` 是多人共享暂存区）。

| # | 目的 | 命令 |
|---|---|---|
| **R1** | 17 个头的行数 + 目录实况 + **17 个头的 include 守卫现状与路径派生判据**（A2 的 51 行书写面与 17 个派生名） | `wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF; wc -l include/XF/Solver/*.h; ls -1 include/XF/Solver; find include/XF/Solver -type d; ls -1 src/Solver; grep -c -E "XF_SOLVER_[A-Z0-9_]+_H" include/XF/Solver/*.h; sed -n "128p" tools/plancheck.py'`（守卫行 **3/头 ⇒ 合计 51 行**） |
| **R2** | 123 处 include 指令（含形态枚举） | 分区：`<grep>` `pattern=^\s*#\s*include\s*[<"][^>"]*Solver[/][^>"]*[>"]` `path=include` / `src` / `tests`（content 模式逐行 + count 模式计总数）；仓级 count 模式 ⇒ 应得 **123 / 49 文件** |
| **R3** | 5 个生成桩 + 桩内 include 行由路径派生 | `wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF; grep -l XF_STUB_GENERATED src/Solver/*/Stub.cpp; grep -n "inc_path" tools/gen_stub.py'` |
| **R4** | ABI 基线状态 + 逐头条目数 | `wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF; python3 tools/abi.py --check --root .; grep -c "^FL " docs/ABI/XF_0.2.0-abi.txt; grep -c "^FN " …; grep -c "^EN " …; grep -c "^# " …; find include/XF -name "*.h" \| wc -l'`；逐头计数用 `sed -n <起>,<止>p docs/ABI/XF_0.2.0-abi.txt \| grep -c ^FL`（头标记行号见下） |
| **R5** | `abi.py` 的分组 / 排序 / 比对逻辑 | `sed -n '478,500p;600,660p;803,835p' tools/abi.py`（快照顺序 / 纯重排分支 / `--check` 集合差） |
| **R6** | 5 份路径键入基线 | `<grep>` `pattern=include/XF/Solver/` `path=docs/ABI`（count 模式）+ `path=docs/DEFECTS/evidence/family_name_list.md`；并读 `tools/family_name.py` 的 `list_drift`（四元组键） |
| **R7** | `failmatrix` 的活判据 | `<grep>` `pattern=到期判据=头rev:include/XF/Solver` `path=tools/failmatrix.py`；`include/XF/Solver/Analysis.h` 当前 rev = **4** |
| **R8** | `depscan` D003 / D004 口径 | `wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF; python3 tools/depscan.py --root .'`；读 `tools/depscan.py` 的 `LAYERS` / `INCLUDE_RE` / `FANOUT_SOFT` / D004 段 |
| **R9** | 队列状态与解锁判定 | `wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF; python3 tools/dispatch.py --status; python3 tools/dispatch.py --check'` |
| **R10** | 路径引用统计 | `<grep>` `pattern=include/XF/Solver/`（count，仓级 ⇒ **1379 / 75 文件**）· `pattern=include/XF/Solver/[A-Za-z]+\.h`（⇒ **1298 / 75**）· `pattern=include/XF/Solver/[A-Za-z]+\.h[:：][0-9]`（⇒ **199 / 27**）· `pattern=Solver/[A-Za-z]+\.h[:：][0-9]`（⇒ **389 / 33**） |
| **R11** | 文档「带行号引用」清单 | `<grep>` `pattern=Solver/[A-Za-z]+\.h[:：][0-9]` `output_mode=content`（逐处取行号） |
| **R12** | 各头 ABI 标记行号（`sed` 区间用） | `<grep>` `pattern=^# include/XF/Solver` `path=docs/ABI/XF_0.2.0-abi.txt` ⇒ 逐头起止行：`Analysis 1898-1962` · `Convergence 1963-2069` · `Coupled 2070-2123` · `CoupledFault 2124-2137` · `CycleSpectrum 2138-2182` · `Explicit 2183-2224` · `Fatigue 2225-2333` · `FatigueCurve 2334-2336` · `Fault 2337-2351` · `FaultText 2352-2353` · `Fluid 2354-2424` · `Heat 2425-2462` · `LayerCtx 2463-2467` · `Nonlinear 2468-2522` · `Optimization 2523-2590` · `Spectral 2591-2639` · `Transient 2640-2688` |

---

## 7. 冲突 / 不可行之处（**只报告，不自行裁决**）

| # | 事项 | 事实 | 需要负责人裁什么 |
|---|---|---|---|
| **①** | `CycleSpectrum.h` 无归属 | 裁定 180 的 6 子目录名单只覆盖 16 头；实测 17 头 | 采纳 §2.3 的 A（`fatigue/`）· B（`core/`）· C（新增 `cyclespectrum/`）—— **我建议 A** |
| **②** | 历史证据件的路径引用（389 处带行号 + 约 1000 处纯路径） | 搬迁后全部扑空；但改写 `docs/DEFECTS/D-10-dense-rulings.md` 的裁定原文 = **篡改台账** | 选 §3.3.1 的**方案甲**（推荐：保留旧路径 + B-7 对照表）还是**方案乙**（改写，但台账原文仍不改） |
| **③** | 6 子目录 vs `src/Solver/` 15 族目录的不对称 | 两侧当前已不对称（include 平铺 / src 按族）；裁定 180 的 6 簇让不对称**从「平铺 vs 15」变成「6 vs 15」**；`02 篇 §3` 只约束**层**不约束族；**没有任何门禁会发现它** | 接受（目录树管理是负责人职责），还是改为「include 侧逐族对齐 src」（则 6 子目录定案需改） |
| **④** | 队列项 `status` 仍是 `blocked` | 6 个 `blockedBy` 已全部 `done`，但 `pick_next` 只取 `status==ready` ⇒ **不翻状态就永远派不出去** | M0 翻 `ready` + 扩 `owns` 到真实写入面 |
| **⑤** | 证据件**文件名**与队列 `owns` 不一致 | 队列 `owns` 写的是 `docs/DEFECTS/evidence/solver_dir_tree.md`；本单指定的是 `docs/DEFECTS/evidence/solver_header_fanout_plan.md` | 改文件名 / 改队列 `owns` / 两份都留 |
| **⑥** | `SOLVER-HEADER-FANOUT` 的 `owns` **覆盖不全** | 实际写入面还包括：`tests/**` · `tools/**`（`failmatrix.py`）· `docs/ABI/*-abi-ptr.txt` · `*-handle-outdepth.txt` · `*-typedef-prose.txt` · `docs/DEFECTS/evidence/family_name_list.md` · `include/XF/{Runtime,IO,Post}/**` | M0 把 `owns` 扩齐（否则 `paths_conflict` 判不出真实撞文件） |
| **⑦** | `tools/failmatrix.py` 的到期判据**静默失能** | `include/XF/Solver/Analysis.h>4` 搬迁后路径不存在 ⇒ 工具「不猜 ⇒ 永不到期」⇒ **不判红但失去牙齿** | 确认随 M1 同批改成新路径（语义不变：`Analysis.h` rev 仍为 4，阈值 `>4` ⇒ 仍未到期） |

---

## 8. 本单的自证（写面合规）

- 本单**唯一写面** = 本文件（`docs/DEFECTS/evidence/solver_header_fanout_plan.md`）。
- **未**执行任何搬迁：未 `git mv`、未改任何 include 路径、未改 `include/**` · `src/**` · `tests/**` · `tools/**` · `CMakeLists.txt` · `docs/BACKLOG/queue.json` · `docs/DEFECTS/D-10-dense-rulings.md` · `txt/**`。
- **未** `git add` / `git commit` / `git push`。
- 本单只跑了**只读**命令（`wc` / `grep` / `sed -n` / `ls` / `find` / `abi.py --check` / `depscan.py` / `dispatch.py --status|--check`）⇒ **未触碰 `build/`**。
- ⚠ **交付时的 `git status` 里另有 4 个 `M`（`README.md` · `docs/BACKLOG/queue.json` · `tests/CMakeLists.txt` · `txt/XF/22 篇`）与 1 个 `??`（`tests/Unit/Core/TestConcurrency.cpp`）——**均非本单所改**（本单只写过本文件这 1 个文件）⇒ 它们的 mtime 早于本文件落盘时刻（10:00:08）⇒ 是**并行的在飞组员 / 负责人**（裁定 186–189 批量结案、`tests/CMakeLists.txt` 注册并发用例）落的盘。**核对时请以「本单只新增 1 个文件」为准。** ⚠ **2026-10-22 修订（队列项 `SOLVER-FANOUT-GUARD-RENAME`）**：§0 结论表第 3 行 / §3.1 的 **A2** / §3.5 E 类 / §4.2 / §5 批 M1 **步骤 2** / §6 **R1** 已**就地改写**（**行数仍 508 ⇒ 零漂移**；差异行号见组员报告）⇒ **上一行的 `git status` 快照是证据单交稿时点的历史状态（已过时）** ⇒ 本次修订**只改本文件这 1 个文件**（未 `git add` / `git commit` / `git push`）。
---

## 9. 批 M1 执行回执（**2026-10-24** · 组员交付 · **追加节** · 上文历史行不改写）

### 9.1 实际执行（同批原子 · 中途未提交）

| 步骤 | 本计划件要求 | 实际 | 读数 |
|---|---|---|---|
| 1 | 建 6 子目录 + 搬 17 头 | ✅ 同批完成 | 各簇头数 = core 3 / fault 2 / algo 4 / coupled 2 / physics 3 / fatigue 3（**每簇 ≤ 4**） |
| 2 | 改 include + 改 51 行守卫 | ✅ 同批完成 | include **122 处 / 46 文件**；守卫 **51 行**（17×3）⇒ `plancheck` **P003 = 0**（「扫描 225 文件，发现 0 处」） |
| 3 | 重生成 5 个桩 | ✅ | `gen_stub --check` ⇒「桩同步问题 **0** 处」；**桩目录未挪位**（`module_dir` 按文件名派生） |
| 4 | 改 `tools/failmatrix.py:536` 的到期判据 | ⚠ **未做 · 该项已失效** | 见 §9.3 ① |
| 5 | 重基线 5 份 + 族表块 | ✅ 全部 6 份（5 基线 + `family_name_list.md` §5.2） | 各自 `--check` 复跑**全 rc=0** |
| 6 | 编译 + 全量 ctest | ✅ | 编译 **218/218 目标 · 零告警**；ctest **100% tests passed, 0 tests failed out of 112（359.90 sec）** |
| 7 | 门禁全量 | ✅ | rc = abi=0 · abi_ptr=0 · depscan=0 · dispatch=0 · failmatrix=0 · family_name=0 · gen_stub=0 · handle_outdepth=0 · lint=0 · plancheck=0 · prose_matrix_check=0 · typedef_prose=0 · xref_anchor=0（**全部常规档** · **未用** `--strict`） |
| — | — | — | `depscan` D003 扇出软阈：**搬迁前 1 处告警 ⇒ 搬迁后 0 处**（扫描 159 文件，发现 0 处违规（软阈告警 0 处）） |

### 9.2 ★ 实测 vs 本计划件的数字差异（**以实测为准** · 口径已写明）

| 项 | 本计划件（§3.1 / R2 等） | **实测（2026-10-24 · 基线提交 `ef6a7e1`）** | 口径与复算命令 |
|---|---|---|---|
| `#include` 指令处数 | **123 处 / 49 文件** | **122 处 / 46 文件** | 口径 = 仅 17 个公共头名 · 扫 `include/ src/ tests/ tools/` 的 `.h`/`.cpp`；**三个独立口径同值**（仅 17 头名 / 任意 `XF/Solver/` / 任意 `Solver/` ⇒ 均 122/46）⇒ **123/49 是本计划件撰写时点的旧值** |
| 守卫行数 | 51（17×3） | **51**（`#ifndef` 17 + `#define` 17 + `#endif /* … */` 17） | 同上 |
| 逐头引用处数 | Analysis 16 · Fault 21 · LayerCtx 19 … | **Analysis 15 · Fault 23 · LayerCtx 21** … | 同上；差异源于头内容随版本增删（非搬迁所致） |
| 17 头行数 | 4179（§2.3）/ 4224（B-8） | **4224**（与 B-8 一致） | 复算：`cat include/XF/Solver/*/*.h`（搬迁后路径为 6 子目录） |
| ABI 条目数 | 635（Solver 族） | **2213（全量）· 零变化**；快照仍 **2688 行** | 复算：`python3 tools/abi.py --check --root .` |
| ABI 基线重基线次数 | 1 次 | **1 次**（与 §4.4 一致） | `python3 tools/abi.py --accept --root .` |

### 9.3 ★ 与本计划件不符 / 已失效之处（**逐条登记**）

① **`tools/failmatrix.py:536` 的「路径依赖到期判据」已不存在 ⇒ 本批无需改（且该文件不在本批写面内）**：本计划件 §3.4 / §7 ⑦ 与 R7 说该行是 `到期判据=头rev:include/XF/Solver/Analysis.h>4`。**实测**：全仓 `到期判据=头rev` 的**活判据**只有 `tools/failmatrix.py:574` 的 **`到期判据=头rev@符号:XfAnalysis_AddStep>4`** ⇒ **已由裁定 200 / W23 改成符号形式**（路径无关）⇒ 搬迁**不会**使其失能。`include/XF/Solver/Analysis.h` 在该文件里只剩 **行 600 的注释举例** 与 **行 773 的注释提及**（不影响判据；按 §3.4「注释里的路径举例 · 不影响判据 · 可不改」处置）。复算：`grep -n '到期判据=头rev' tools/failmatrix.py`。

② **`tools/family_name.py --emit-family-table` 只写 stdout、不写文件** ⇒ §5 批 M1 步骤 5 写的「重生成族表块」**必须额外回写**：实际做法 = 取 `--emit-family-table` 的 stdout（**494 行**）替换 `family_name_list.md` 的 `family-table` 围栏块；回写前做**集合级核对**（非 Solver 行**零漂移** + Solver 行 **169 条**逐条满足「旧头 → 新头」映射）⇒ `family_name --check` ⇒ **FN002 0 / 判红 0**。

③ **重基线顺带吸收了「既有陈旧」（**非本批造成**）**：`--accept` 无条件写当前快照 ⇒ `docs/ABI/XF_0.2.0-family-name.txt` 的计数行由 `headers=67 … families=89 … members=480 … tails=406 … ambiguous=35` 变为 `headers=69 … families=91 … members=494 … tails=415 … ambiguous=39`；`handle-outdepth.txt` 补入 `include/XF/Linalg/EigenGeneral.h` 与 `include/XF/Linalg/PrecondRaw.h` 两组（共 **+4 行**）；`typedef-prose.txt` 补入 `include/XF/Linalg/PrecondRaw.h` + `P XfPrecondApplyRawFn`（**+2 行**）⇒ **这三处陈旧在本批开工前即存在**（纯净对照树实测：`abi` / `abi_ptr` / `handle_outdepth` / `typedef_prose` / `family_name` / `gen_stub` 全部 rc=0 ⇒ **无一条判红被洗掉**；`C` 计数行是**计数快照**不是判据）⇒ **不构成放宽判据**，但**必须登记**。

④ **`tests/Gate/cases/D001_neg.h.in` 未改（且不在写面内）**：该文件是 depscan 的 **D001 反例物料**（运行时写进 `build/` 的 `depscan/D001_neg/src/Math/` ⇒ **不参与编译**）⇒ `depscan` 的 D001 按 **include 路径的首段**（`XF/Solver` ⇒ L8）判层向 ⇒ **旧路径 `XF/Solver/Analysis.h` 仍然触发「L1 向上 include L8」反例** ⇒ 语义不依赖文件是否存在（实测 `tools/depscan.py` **不校验被 include 头文件存在**）⇒ 不改是**安全的**；改反而会把反例移到同层而**削弱判别力**。

⑤ **其余**：`src/CMakeLists.txt`（**注释**里的旧路径，且**只读**）· `tests/CMakeLists.txt`（**注释**）· `tests/Unit/Gate/TestDispatch.py`（**派工器路径归属判定的测试数据字符串**）· `tools/{plancheck,failmatrix,dispatch,depscan,deadopts,abi_ptr}.py`（**注释举例**）· 公共头的**散文**（盒式头「文件:」字段等）⇒ **一律不改**（口径：公共头散文**除守卫行外逐字不改**；文档路径回写归下游批 `SOLVER-DOC-PATH-REWRITE`）。

⑥ **主树 HEAD 在本批期间两次前进**（`ef6a7e1` → `5982568` → **`f689a31`**；累计只动 `AGENTS.md` · `docs/BACKLOG/queue.json` · `docs/DEFECTS/D-10-dense-rulings.md` 三个文件）⇒ **本批写面在全部后续提交中无任何变化** ⇒ 补丁对当前主树仍可 `git apply --check`（已在 `f689a31` 上复验 **RC=0**）。
