# 公共出参结构体的 `structSize` 全仓普查（只读取证）

> **性质**：**只读取证**。本件由组员产出，**不改动任何受管文件**
> （未碰 `include/**`、`src/**`、`tests/**`、`tools/**`、`txt/**`、
> `docs/DEFECTS/D-*.md`、`docs/BACKLOG/queue.json`、`docs/BREAKING-CHANGES.md`、
> `docs/DEFECTS/evidence/fatigue_result_struct_design.md`）。
> 全部中间产物落在 `build/_rs_audit/`（`.gitignore` 已排除 `build/`）。
>
> **取证基线**：`master` @ `3505de82bbf7630b78cd5fc0debdeb11e963c41b`（2026-10-22T02:14:06+08:00）
> · g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0 · Python 3.14.4 · cmake 4.2.3
> · WSL `Ubuntu-26.04`（Windows 侧无 cmake/g++，Python 为 Store 桩 ⇒ **全部走 WSL**）
>
> **一句话结论**：XF 的「`structSize` 首字段」纪律是**全局约定**（90 个缓冲型出参结构体里
> **51 个已按它执行**），但**执行有 39 处漏项**；`XfFatigueResult` 是其中之一，
> **不是局部特例**。这 39 个里 **13 个的出参入口今天就有真实实现**（内核**此刻就在**往宿主缓冲里写），
> **26 个的出参入口仍是生成桩**（今天不写，但入口契约已是 `[out]` ⇒ 桩一落地就激活）。
>
> **与同事交付物的关系**（独立复核，未采信）：同事《fatigue_result_struct_design.md》关于
> `XfFatigueResult` **漏打 `structSize`** 与 **A-nnn 登记缺失** 两条结论 —— **独立复核成立**；
> 但其 §3.1.3/§3.1.4 报的体积数字（296 B / 304 B）**与其自己 §3.1.2 列的字段清单不自洽**
> （实测 **312 B / 320 B**）⇒ 详见 §8.2。

---

## 1. 结论摘要

### 1.1 数字总览（全部实测，见 §7 复现命令）

| 量 | 值 | 口径 |
|---|---|---|
| 公共头 | **68** | `include/XF/**/*.h` |
| 公共结构体 typedef | **169** | `typedef struct … Xf…`（含 10 个不透明句柄） |
| 公共入口 | **449** | 与仓库自己的 ABI 基线 `docs/ABI/XF_0.2.0-abi.txt` 的 450 条 `FN` 比对：**命中 449，多出的 1 条是回调 typedef 不是入口**（见 §2.4） |
| **出参结构体（缓冲型）** | **90** | 判据 C1（§2.1） |
| ├ 有 `structSize`（合规） | **51** | 首字段实测为 `structSize` |
| └ **无 `structSize`（违例）** | **39** | 首字段不是 `structSize` |
| 出参结构体（句柄槽型 · 不透明） | **3** | `XfEigen` / `XfOrdering` / `XfPrecond`（见 §1.5） |
| 违例中「出参入口有**真实实现**」 | **13** | **A 档** —— 内核今天就在写宿主缓冲 |
| 违例中「出参入口**全为生成桩**」 | **26** | **B 档** —— 今天不写，桩落地即激活 |
| 违例中「追加 `int32_t` **不增长**」 | **3** | 尾部有 8 B 填充（`XfEnergyBalance` / `XfModelIoStat` / `XfResultStep`） |

### 1.2 违例清单（39 个，按风险排序）

完整的逐条表见 **§4**（含 `sizeof` / `alignof` / 越界字节 / 实现态 / 仓内消费者）。
风险分档：

| 档 | 判据 | 个数 | 含义 |
|---|---|---|---|
| **A** | 出参入口**有真实实现** ⇒ 内核**此刻就在**往宿主缓冲写 | **13** | 追加字段 ⇒ **今天的旧宿主立刻越界写** |
| **B** | 出参入口**全为生成桩** ⇒ 今天恒返 `XF_NOT_IMPLEMENTED`、不写出参 | **26** | 追加字段本身**今天无害**；但桩一换真实实现，**越界写立刻激活** |

**A 档 13 个**（`src/` 命中数降序）：

`XfSolverCtx`（424 B · src 44 · tests 10 文件/153 命中）·
`XfMat3`（72 B · src 26 · 4 个出参入口）·
`XfQuat`（32 B · src 10）·
`XfTolSet`（64 B · src 7 · tests 13 命中）·
`XfSpectralReport`（56 B · src 6）·
`XfHwTopology`（20 B · alignof **4** · src 5）·
`XfStepResult`（48 B · src 3 · tests 5 文件/65 命中）·
`XfSolveReport`（48 B · src 3 · tests 2 文件/23 命中）·
`XfEnergyBalance`（64 B · src 3）·
`XfRot3`（72 B · src 3）·
`XfArenaStat`（32 B · src 1 · tests 5 文件/19 命中）·
`XfFvCell`（128 B · src 1）·
`XfModalMode`（72 B · src 1）

**B 档 26 个**（全桩）里体积最大 / 命中最多者：
`XfQualityHist`（312 B）· `XfMatlState`（264 B · 3 个出参入口）· `XfRepairReport`（112 B）·
`XfExtreme`（104 B）· `XfRenumberReport`（88 B）· `XfElemQuality`（88 B）· `XfSewReport`（80 B）·
`XfQualityStat`（80 B）· **`XfFatigueResult`（64 B · 批 C-2 的目标）** · `XfOptResult`（64 B）·
`XfNewtonReport`（64 B）· `XfModelIoStat`（40 B）· `XfResultIoStat`（40 B）· …

### 1.3 「今天没人用」与「有宿主在用」的区分（**必须分开说**）

| 分类 | 判据 | 结果 |
|---|---|---|
| **① 内核今天就在写** | 出参入口在 `src/` 有**非桩**实现 | **13 个**（A 档）⇒ 追加字段 ⇒ 旧宿主**此刻**越界写 |
| **② 内核今天不写** | 出参入口全在 `*/Stub.cpp`（恒返 `XF_NOT_IMPLEMENTED`、不写出参） | **26 个**（B 档）⇒ 追加字段**今天不炸**；桩落地即激活 |
| **③ 仓内有消费者** | `tests/` 里有该结构体的取值点 | A 档 9/13、B 档 3/26 有；见 §4 表 |
| **④ 仓内零消费者** | `src/`+`tests/` 全域命中 0 | `XfFatigueResult` 属此类（§4.3） |

⚠ **关于 `XfFatigueResult` 的精确说法**（同事文档亦同此口径，我独立复核成立）：
- 出参入口 `XfFatigue_Life`（`include/XF/Solver/Fatigue.h:203`）的实现是
  **`src/Solver/Fatigue/Stub.cpp:51` 的生成桩** ⇒ **今天内核不写这个缓冲**；
- `src/` 对 `XfFatigueResult` 的命中 **1** 处（就是那行桩的原型），`tests/` 命中 **0** 处；
- ⇒ 所以「追加字段 ⇒ 今天越界」这句话**今天不成立**；
  ⇒ **成立的时间点是「桩换真实实现」的那一版** —— 而疲劳族**批 C 恰好同时做这两件事**
  （换真实实现 + 追加字段）⇒ **风险与触发器被排在了同一批**。
  ⇒ 结论：**这是「已排期、尚未引爆」的缺陷，不是「今天正在流血」的缺陷**。

### 1.4 越界字节数的量级（实测，不是估算）

对每个违例，在**隔离副本树**里真实追加一个字段（`int32_t` / `double`）后重新编译测量：

- 追加 `int32_t`：**39 个里 36 个增长 8 B**（= 4 B 字段 + 4 B 对齐填充），
  **3 个不增长**（`XfEnergyBalance` / `XfModelIoStat` / `XfResultStep`，尾部已有 8 B 填充）；
- 追加 `double`：**39 个全部增长 8 B**；
- ⇒ 对 `XfFatigueResult`（`sizeof` = 64）：追加任一字段 ⇒ **新 `sizeof` = 72** ⇒
  旧宿主的 64 B 缓冲被**写穿 8 B**（即 `structSize` 字段 + 填充的那一格），
  且**宿主收不到任何错误**（没有校验位、没有 `XF_BAD_PARAM`）。

### 1.5 三类**不计入违例**、但需登记的形态（判据的边界）

| 类别 | 个数 | 例子 | 为什么不计入违例 |
|---|---|---|---|
| **句柄槽型出参**（不透明类型） | **3** | `XfEigen`（`Linalg/Eigen.h:200`）、`XfOrdering`（`Linalg/Ordering.h:121`）、`XfPrecond`（`Linalg/Precond.h:254`） | 类型**不透明**（`typedef struct XfEigen XfEigen;`）⇒ 无字段可追加、`sizeof` 恒为指针宽 ⇒ **本次不适用**。⚠ 但它们是 **0.2.0 整数句柄族迁移**的产物（`XF.h` 的 `XF_VERSION_MINOR 2` 注释：`T**` 归一为 `T*`）⇒ 若将来**补全类型定义**（把不透明改成有字段），旧宿主的句柄槽会从 8 B 变成结构体大小 ⇒ **另一种**越界机制，须单独盯 |
| **出参视图指针**（`const S**`） | 16 | `XfFatigueCurve`（`Fatigue.h:187` `XfFatigue_AskCurve`）、`XfConvergeFault`、`XfElemVtable`、`XfMatlVtable`、… | 宿主拿到的是**只读视图指针**，不是缓冲 ⇒ 不存在「宿主缓冲比新结构小」的越界写 |
| **XF 分配的对象指针**（`S**` 非 const） | 5 | `XfElemPlan`、`XfDenseLu`、`XfDenseLdlt`、`XfDenseQr`、`XfEigenGeneral` | 出参是**XF 分配的对象**，不是宿主提供的缓冲 |

---

## 2. 判据与量具自证

### 2.1 判据（主判据 **C1**）

> **C1**：结构体 `S` 判定为「**公共出参结构体**」 ⟺ 同时满足
> ① `S` 是公共头里的具名结构体（`typedef struct … Xf…`）**且有字段定义**（非不透明）；
> ② 存在**公共入口** `E` 的形参 `P`，其类型**恰为 `S*`**（**非 const**、**单层指针**）
>    ⇒ 语义上 = **宿主提供的一个可写缓冲**；
> ③ `E` 的头注释把 `P` 标为 **`@param[out]`**（或 `[in,out]`）
>    ⇒ 契约上 = **内核要往这个缓冲里写**。

**为什么 ②③ 缺一不可**：
- 只有 ②（指针非 const）会把**入参**误判成出参 —— 实测有 **4 个**结构体踩这个坑
  （`XfArena` / `XfMatlCtx` / `XfPool` / `XfThread`，它们的指针形参全是 `[in]`），
  甚至 `XfMatlState` 同时有 `[out]` 与 `[in]` 两种用法（`XfMatl_CommitState(st)[in]`）；
  ⇒ **「非 const 指针」≠「出参」**。
- 只有 ③（文档方向）不够 —— 文档可能没写方向；本次实测**全部 449 个入口都能从
  `/** */` 块解出方向**（无方向注释者 0 个）⇒ ③ 可作主判据。

### 2.2 结构性排除（不靠主观判断）

| 编号 | 形态 | 判据 | 排除理由 |
|---|---|---|---|
| **E1** | `const S*` | 只读视图 / 入参 | 宿主不提供可写缓冲 |
| **E2** | `const S**` | 出参**视图指针** | 宿主拿到的是指针，不是缓冲 |
| **E3** | `S**`（非 const） | XF 分配的对象指针 | 出参是 XF 的对象 |
| **E4** | `S` 不透明（无字段定义） | 句柄 | 无字段可追加；`sizeof` 恒为指针宽 |
| **E5** | `S` 按值返回 | 值类型 | 本仓**实测 0 个**入口按值返回结构体（已核） |

### 2.3 反例自证（量具的分辨力：四个「看起来像出参」的都被正确排除）

| 反例 | 为什么「看起来像出参」 | 量具的判定 | 依据 |
|---|---|---|---|
| **`XfFatigueCurve`**（`Fatigue.h:107`，**有** `structSize`） | 是疲劳族的结构体、被 `XfFatigue_AskCurve` 当出参用 | **排除**（E2） | `include/XF/Solver/Fatigue.h:187`：`XfStatus XfFatigue_AskCurve(const char* name, const XfFatigueCurve** curve);` ⇒ 宿主拿到**只读视图** |
| **`XfFatigueConfig`**（`Fatigue.h:119`，**有** `structSize`） | **既入参又出参** | **计入**（C1）且**合规** | 出参用法 `Fatigue.h:156` `XfFatigue_Defaults(XfFatigueConfig* cfg)`（`@param[out]`）；入参用法 `Fatigue.h:203`/`:231` 为 `const XfFatigueConfig*` ⇒ **同一类型两种角色，靠方向注释区分** |
| **`XfMatlCtx`**（`MaterialModel.h:148`，**无** `structSize`） | 指针形参**非 const**，出现在 4 个入口上 | **排除**（方向为 `[in]`） | `MaterialModel.h:336/353/367/396` 的 `ctx` 全部标 `@param[in]` ⇒ 是**求值上下文**，不是出参缓冲 |
| **`XfArena`**（`Mem.h:109`，不透明） | 在 **45 个**入口上以非 const 指针出现 | **排除**（E4 + 方向为 `[in]`） | `Mem.h:109` `typedef struct XfArena XfArena;`（不透明）；45 处全是 `[in]` 的分配器句柄 |

⇒ **分辨力结论**：量具**不会**把「有 `structSize`」「是结构体」「指针非 const」
「被公共入口提到」中的任何一条单独当成出参判据 ⇒ 它有分辨力，**不是**「有 typedef 就算」。

### 2.4 覆盖面自证（量具没有漏抓）

- **入口覆盖**：我的解析器抓到 **449** 个公共入口；与仓库自己的 ABI 基线
  `docs/ABI/XF_0.2.0-abi.txt` 的 **450** 条 `FN` 条目做**集合差**：
  **「我多出来的」= 0 条**，「基线多出来的」= **1 条**（`typedef XfStatus (*XfCoupledBlockFn)(...)`
  —— 是**回调 typedef**，不是公共入口）⇒ **公共入口 100% 覆盖**。
- **结构体覆盖**：解析到 **169** 个 `typedef struct … Xf…`；其中 **159 个有字段定义**
  （全部成功编译测量，**0 编译错误**）、**10 个不透明**（句柄）。
- **原型正则与仓库同源**：入口正则与 `tools/abi.py:133` 的 `SIG_RE` 同族
  （同样的 `^[A-Za-z_][\w \t\*]*\bXf…\s*\([^;{]*\)\s*;` 形态）。

### 2.5 量具的确定性自证（**两次跑逐字相同**）

完整取证流程（含两次 `g++` 编译测量）**独立跑两遍**，逐字节比对 10 份产物：

| 产物 | run1 vs run2 |
|---|---|
| `inventory.json`（解析结果） | **IDENTICAL**（md5 `074dc273…`） |
| `census_summary.txt`（判定分布） | **IDENTICAL**（md5 `5c4a0da0…`） |
| `sizes_base.json`（`sizeof`/`alignof`/`offsetof`） | **IDENTICAL**（md5 `44c21a2d…`） |
| `sizes_append_i32.json`（追加 `int32` 后） | **IDENTICAL**（md5 `96dc2932…`） |
| `sizes_append_f64.json`（追加 `double` 后） | **IDENTICAL**（md5 `809be77f…`） |
| `specs_i32.txt` / `specs_f64.txt`（追加实验规格） | **IDENTICAL** |
| `final.json`（合并产物） | **IDENTICAL**（md5 `515a5d6c…`） |
| `detail.txt` / `fulltable.txt`（报告表） | **IDENTICAL** |
| `probe.log`（探针日志） | ⚠ 原始**有 2 行差异**，**仅因临时目录名不同**（`run1/` vs `run2/`）；**路径归一化后逐字相同**（md5 `92cbf637…` 双份全等） |

⇒ **量具是确定性的**：无时间戳、无随机数、无路径依赖的数值（路径只出现在日志文本里）。

---

## 3. 全量清单表（93 个出参结构体）

`sizeof` / `alignof` 为 **g++ `-std=c++20` 实测**（逐头一个 TU，避免跨头枚举撞名）。

| # | 结构体 | 头:行 | 形态 | structSize | sizeof | alignof | 出参入口（入口名 头:行） |
|---|---|---|---|---|---|---|---|
| 1 | `XfParallelConfig` | `Core/Thread.h:96` | 缓冲 | ✅ 有 | 24 | 4 | `XfParallel_Defaults` `Core/Thread.h:110` |
| 2 | `XfEvalOut` | `Elem/Eval.h:175` | 缓冲 | ✅ 有 | 112 | 8 | `XfElem_Evaluate` `Elem/Eval.h:241`；`XfElem_Shape` `:261`；`XfElem_Stiffness` `:279`；`XfElem_InternalForce` `:294`；`XfElem_Mass` `:309`；`XfElem_Transport` `:323`；`XfElem_GaussOutput` `:355`；`XfElem_NodalOutput` `:370` |
| 3 | `XfBoundarySpec` | `Field/Boundary.h:90` | 缓冲 | ✅ 有 | 104 | 8 | `XfBoundary_AskSpec` `Field/Boundary.h:137` |
| 4 | `XfDofPerm` | `Field/DofReorder.h:126` | 缓冲 | ✅ 有 | 48 | 8 | `XfDofPerm_Verify` `Field/DofReorder.h:199` |
| 5 | `XfDofSubset` | `Field/DofReorder.h:142` | 缓冲 | ✅ 有 | 48 | 8 | `XfDofSubset_Split` `Field/DofReorder.h:308`；`XfDofSubset_Independent` `:329` |
| 6 | `XfDofWeights` | `Field/DofReorder.h:158` | 缓冲 | ✅ 有 | 40 | 8 | `XfDofSubset_Weights` `Field/DofReorder.h:398` |
| 7 | `XfFieldSpec` | `Field/Field.h:87` | 缓冲 | ✅ 有 | 48 | 8 | `XfField_AskSpec` `Field/Field.h:134` |
| 8 | `XfMeshIoLimits` | `IO/MeshIO.h:75` | 缓冲 | ✅ 有 | 56 | 8 | `XfMeshIO_Defaults` `IO/MeshIO.h:105` |
| 9 | `XfModelIoLimits` | `IO/ModelIO.h:69` | 缓冲 | ✅ 有 | 40 | 8 | `XfModelIO_Defaults` `IO/ModelIO.h:96` |
| 10 | `XfResultIoOpts` | `IO/ResultIO.h:72` | 缓冲 | ✅ 有 | 48 | 8 | `XfResultIO_Defaults` `IO/ResultIO.h:103` |
| 11 | `XfStreamLimits` | `IO/Stream.h:61` | 缓冲 | ✅ 有 | 48 | 8 | `XfStream_AskLimits` `IO/Stream.h:204` |
| 12 | `XfBackendDecision` | `Linalg/Backend.h:165` | 缓冲 | ✅ 有 | 40 | 8 | `XfBackend_Select` `Linalg/Backend.h:331` |
| 13 | `XfFallbackInfo` | `Linalg/Backend.h:176` | 缓冲 | ✅ 有 | 32 | 8 | `XfBackend_AskFallback` `Linalg/Backend.h:368` |
| 14 | `XfFallbackPolicy` | `Linalg/Backend.h:187` | 缓冲 | ✅ 有 | 40 | 8 | `XfBackend_AskFallbackPolicy` `Linalg/Backend.h:396` |
| 15 | `XfEigenReport` | `Linalg/Eigen.h:236` | 缓冲 | ✅ 有 | 56 | 8 | `XfEigen_AskReport` `Linalg/Eigen.h:396` |
| 16 | `XfEigenGeneralReport` | `Linalg/EigenGeneral.h:117` | 缓冲 | ✅ 有 | 32 | 8 | `XfEigenGeneral_AskReport` `Linalg/EigenGeneral.h:255` |
| 17 | `XfIterReport` | `Linalg/Iter.h:118` | 缓冲 | ✅ 有 | 72 | 8 | `XfIter_Solve` `Linalg/Iter.h:195` |
| 18 | `XfSymmetryProbe` | `Linalg/Oper.h:113` | 缓冲 | ✅ 有 | 48 | 8 | `XfMat_ProbeSymmetry` `Linalg/Oper.h:265` |
| 19 | `XfOrderStats` | `Linalg/Ordering.h:146` | 缓冲 | ✅ 有 | 56 | 8 | `XfOrder_AskStats` `Linalg/Ordering.h:265` |
| 20 | `XfAmgConfig` | `Linalg/Precond.h:275` | 缓冲 | ✅ 有 | 48 | 8 | `XfPrecond_AskAmgConfig` `Linalg/Precond.h:465` |
| 21 | `XfPrecondMemModel` | `Linalg/Precond.h:288` | 缓冲 | ✅ 有 | 48 | 8 | `XfPrecond_AskMem` `Linalg/Precond.h:451`；`XfPrecond_EstimateMemory` `:501` |
| 22 | `XfDamageParams` | `Material/Damage.h:76` | 缓冲 | ✅ 有 | 56 | 8 | `XfDamage_Defaults` `Material/Damage.h:136` |
| 23 | `XfHyperParams` | `Material/Hyperelastic.h:67` | 缓冲 | ✅ 有 | 112 | 8 | `XfHyper_Defaults` `Material/Hyperelastic.h:126` |
| 24 | `XfPlasticParams` | `Material/Plasticity.h:90` | 缓冲 | ✅ 有 | 88 | 8 | `XfPlastic_Defaults` `Material/Plasticity.h:173` |
| 25 | `XfViscoParams` | `Material/Viscoelastic.h:73` | 缓冲 | ✅ 有 | 160 | 8 | `XfVisco_Defaults` `Material/Viscoelastic.h:117` |
| 26 | `XfQualityThresholds` | `Mesh/Quality.h:86` | 缓冲 | ✅ 有 | 96 | 8 | `XfQuality_Defaults` `Mesh/Quality.h:168` |
| 27 | `XfQualityMask` | `Mesh/Quality.h:140` | 缓冲 | ✅ 有 | 40 | 8 | `XfMesh_QualityMask` `Mesh/Quality.h:246` |
| 28 | `XfRenumberOpts` | `Mesh/Renumber.h:78` | 缓冲 | ✅ 有 | 40 | 8 | `XfRenumber_Defaults` `Mesh/Renumber.h:113` |
| 29 | `XfRepairOpts` | `Mesh/Repair.h:80` | 缓冲 | ✅ 有 | 48 | 8 | `XfRepair_Defaults` `Mesh/Repair.h:139` |
| 30 | `XfSewOpts` | `Mesh/Sew.h:159` | 缓冲 | ✅ 有 | 40 | 8 | `XfSew_Defaults` `Mesh/Sew.h:193` |
| 31 | `XfSymmProbeOpts` | `Mesh/Symmetry.h:106` | 缓冲 | ✅ 有 | 40 | 8 | `XfSymm_Defaults` `Mesh/Symmetry.h:184` |
| 32 | `XfSymmVerifyReport` | `Mesh/Symmetry.h:162` | 缓冲 | ✅ 有 | 104 | 8 | `XfMesh_VerifySymmetry` `Mesh/Symmetry.h:233` |
| 33 | `XfResultMeta` | `Post/Result.h:85` | 缓冲 | ✅ 有 | 88 | 8 | `XfResult_AskMeta` `Post/Result.h:163` |
| 34 | `XfDomainLayout` | `Runtime/Domain.h:122` | 缓冲 | ✅ 有 | 1048 | 8 | `XfDomain_Plan` `Runtime/Domain.h:143` |
| 35 | `XfCheckpointInfo` | `Runtime/Session.h:93` | 缓冲 | ✅ 有 | 112 | 8 | `XfSession_SaveCheckpoint` `Runtime/Session.h:157`；`XfSession_AskCheckpoint` `:175` |
| 36 | `XfStepSpec` | `Solver/Analysis.h:101` | 缓冲 | ✅ 有 | 64 | 8 | `XfStep_AskSpec` `Solver/Analysis.h:230` |
| 37 | `XfBlockDesc` | `Solver/Coupled.h:94` | 缓冲 | ✅ 有 | 32 | 8 | `XfCoupled_AskBlock` `Solver/Coupled.h:284` |
| 38 | `XfOversetCfg` | `Solver/Coupled.h:104` | 缓冲 | ✅ 有 | 40 | 8 | `XfOverset_Defaults` `Solver/Coupled.h:168` |
| 39 | `XfCosiCfg` | `Solver/Coupled.h:115` | 缓冲 | ✅ 有 | 48 | 8 | `XfCosi_Defaults` `Solver/Coupled.h:178` |
| 40 | `XfCoupledConfig` | `Solver/Coupled.h:127` | 缓冲 | ✅ 有 | 144 | 8 | `XfCoupled_Defaults` `Solver/Coupled.h:188` |
| 41 | `XfCoupledFaultReport` | `Solver/CoupledFault.h:122` | 缓冲 | ✅ 有 | 144 | 8 | `XfCoupled_AskFaultReport` `Solver/CoupledFault.h:229` |
| 42 | `XfExplicitConfig` | `Solver/Explicit.h:82` | 缓冲 | ✅ 有 | 88 | 8 | `XfExplicit_Defaults` `Solver/Explicit.h:119` |
| 43 | `XfFatigueConfig` | `Solver/Fatigue.h:119` | 缓冲 | ✅ 有 | 64 | 8 | `XfFatigue_Defaults` `Solver/Fatigue.h:156` |
| 44 | `XfFaultCtx` | `Solver/Fault.h:64` | 缓冲 | ✅ 有 | 408 | 8 | `XfFaultCtx_Init` `Solver/Fault.h:88` |
| 45 | `XfFaultVerdict` | `Solver/Fault.h:73` | 缓冲 | ✅ 有 | 24 | 8 | `XfSolver_AskVerdict` `Solver/Fault.h:128` |
| 46 | `XfFvConfig` | `Solver/Fluid.h:149` | 缓冲 | ✅ 有 | 112 | 8 | `XfFluid_Defaults` `Solver/Fluid.h:207` |
| 47 | `XfHeatConfig` | `Solver/Heat.h:116` | 缓冲 | ✅ 有 | 128 | 8 | `XfHeat_Defaults` `Solver/Heat.h:140` |
| 48 | `XfNewtonConfig` | `Solver/Nonlinear.h:99` | 缓冲 | ✅ 有 | 184 | 8 | `XfNewton_Defaults` `Solver/Nonlinear.h:137` |
| 49 | `XfOptConfig` | `Solver/Optimization.h:107` | 缓冲 | ✅ 有 | 104 | 8 | `XfOpt_Defaults` `Solver/Optimization.h:146` |
| 50 | `XfModalConfig` | `Solver/Spectral.h:95` | 缓冲 | ✅ 有 | 88 | 8 | `XfSpectral_Defaults` `Solver/Spectral.h:146` |
| 51 | `XfNewmarkConfig` | `Solver/Transient.h:96` | 缓冲 | ✅ 有 | 104 | 8 | `XfTransient_Defaults` `Solver/Transient.h:136` |
| 52 | `XfArenaStat` | `Core/Mem.h:112` | 缓冲 | ❌ **无** | 32 | 8 | `XfArena_Stat` `Core/Mem.h:172` |
| 53 | `XfHwTopology` | `Core/Thread.h:78` | 缓冲 | ❌ **无** | 20 | **4** | `XfHw_Get` `Core/Thread.h:93` |
| 54 | `XfLoadResultant` | `Form/Load.h:91` | 缓冲 | ❌ **无** | 64 | 8 | `XfLoad_Resultant` `Form/Load.h:258` |
| 55 | `XfMeshIoStat` | `IO/MeshIO.h:86` | 缓冲 | ❌ **无** | 48 | 8 | `XfMeshIO_Write` `IO/MeshIO.h:122`；`XfMeshIO_AskStat` `:153` |
| 56 | `XfModelIoStat` | `IO/ModelIO.h:79` | 缓冲 | ❌ **无** | 40 | 8 | `XfModelIO_Write` `IO/ModelIO.h:112`；`XfModelIO_AskStat` `:142` |
| 57 | `XfResultIoStat` | `IO/ResultIO.h:85` | 缓冲 | ❌ **无** | 40 | 8 | `XfResultIO_Close` `IO/ResultIO.h:145`；`XfResultIO_AskStat` `:153` |
| 58 | `XfEigen` | `Linalg/Eigen.h:200` | **句柄槽** | —(不透明) | — | — | `XfEigen_Create` `Linalg/Eigen.h:274` |
| 59 | `XfOrdering` | `Linalg/Ordering.h:121` | **句柄槽** | —(不透明) | — | — | `XfOrder_Create` `Linalg/Ordering.h:194` |
| 60 | `XfPrecond` | `Linalg/Precond.h:254` | **句柄槽** | —(不透明) | — | — | `XfPrecond_Create` `Linalg/Precond.h:373` |
| 61 | `XfSolveReport` | `Linalg/Sparse.h:384` | 缓冲 | ❌ **无** | 48 | 8 | `XfMat_Solve` `Linalg/Sparse.h:450`；`XfMat_Factorize` `:492` |
| 62 | `XfDamageState` | `Material/Damage.h:88` | 缓冲 | ❌ **无** | 32 | 8 | `XfDamage_Evolve` `Material/Damage.h:167` |
| 63 | `XfMatlState` | `Material/MaterialModel.h:123` | 缓冲 | ❌ **无** | 264 | 8 | `XfMatl_Evaluate` `Material/MaterialModel.h:336`；`XfMatl_InitState` `:367`；`XfMatl_CommitState` `:379`（**`[in]`** 方向 ⇒ 同类型另有入参用法） |
| 64 | `XfPlasticState` | `Material/Plasticity.h:107` | 缓冲 | ❌ **无** | 72 | 8 | `XfPlastic_ReturnMap` `Material/Plasticity.h:204` |
| 65 | `XfViscoState` | `Material/Viscoelastic.h:84` | 缓冲 | ❌ **无** | 72 | 8 | `XfVisco_Update` `Material/Viscoelastic.h:130` |
| 66 | `XfMat3` | `Math/Value.h:75` | 缓冲 | ❌ **无** | 72 | 8 | `XfTensor_Product33` `Math/Tensor.h:77`；`XfTensor_Deviatoric` `:88`；`XfTensor_VoigtToTensor6` `:151`；`XfEigen_Symmetric3` `:177` |
| 67 | `XfQuat` | `Math/Value.h:85` | 缓冲 | ❌ **无** | 32 | 8 | `XfQuat_Mul` `Math/Tensor.h:205`；`XfQuat_Normalize` `:216`；`XfRot3_ToQuat` `:238`；`XfQuat_FromAxisAngle` `:249` |
| 68 | `XfRot3` | `Math/Value.h:93` | 缓冲 | ❌ **无** | 72 | 8 | `XfQuat_ToRot3` `Math/Tensor.h:226` |
| 69 | `XfTolSet` | `Math/Value.h:108` | 缓冲 | ❌ **无** | 64 | 8 | `XfTol_Defaults` `Math/Value.h:151`；`XfTol_Derive` `:193` |
| 70 | `XfElemInfo` | `Mesh/Mesh.h:130` | 缓冲 | ❌ **无** | 40 | 8 | `XfElem_AskInfo` `Mesh/Mesh.h:151` |
| 71 | `XfMeshStat` | `Mesh/Mesh.h:175` | 缓冲 | ❌ **无** | 56 | 8 | `XfMesh_Stats` `Mesh/Mesh.h:235` |
| 72 | `XfElemQuality` | `Mesh/Quality.h:102` | 缓冲 | ❌ **无** | 88 | 8 | `XfMesh_ElemQuality` `Mesh/Quality.h:189` |
| 73 | `XfQualityStat` | `Mesh/Quality.h:116` | 缓冲 | ❌ **无** | 80 | 8 | `XfMesh_QualityStats` `Mesh/Quality.h:207` |
| 74 | `XfQualityHist` | `Mesh/Quality.h:126` | 缓冲 | ❌ **无** | 312 | 8 | `XfMesh_QualityHistogram` `Mesh/Quality.h:225` |
| 75 | `XfBadJacobian` | `Mesh/Quality.h:151` | 缓冲 | ❌ **无** | 48 | 8 | `XfMesh_AskNegativeJacobian` `Mesh/Quality.h:267` |
| 76 | `XfRenumberReport` | `Mesh/Renumber.h:90` | 缓冲 | ❌ **无** | 88 | 8 | `XfMesh_Renumber` `Mesh/Renumber.h:138`；`XfMesh_RenumberDof` `:162` |
| 77 | `XfRepairPending` | `Mesh/Repair.h:102` | 缓冲 | ❌ **无** | 32 | 8 | `XfMesh_AskDegenerateElems` `Mesh/Repair.h:227` |
| 78 | `XfRepairReport` | `Mesh/Repair.h:111` | 缓冲 | ❌ **无** | 112 | 8 | `XfMesh_Repair` `Mesh/Repair.h:164` |
| 79 | `XfSewReport` | `Mesh/Sew.h:169` | 缓冲 | ❌ **无** | 80 | 8 | `XfMesh_Sew` `Mesh/Sew.h:214`；`XfMesh_AskSewReport` `:226` |
| 80 | `XfSymmBreak` | `Mesh/Symmetry.h:117` | 缓冲 | ❌ **无** | 32 | 8 | `XfMesh_VerifySymmetry` `Mesh/Symmetry.h:233` |
| 81 | `XfResultStep` | `Post/Result.h:74` | 缓冲 | ❌ **无** | 48 | 8 | `XfResult_AskStep` `Post/Result.h:173` |
| 82 | `XfEnergyCheck` | `Post/Result.h:104` | 缓冲 | ❌ **无** | 64 | 8 | `XfResult_EnergyCheck` `Post/Result.h:188` |
| 83 | `XfExtreme` | `Post/Result.h:117` | 缓冲 | ❌ **无** | 104 | 8 | `XfResult_AskExtreme` `Post/Result.h:204` |
| 84 | `XfStepResult` | `Solver/Analysis.h:117` | 缓冲 | ❌ **无** | 48 | 8 | `XfSession_RunJob` `Runtime/Session.h:141`；`XfAnalysis_RunStep` `Solver/Analysis.h:196` |
| 85 | `XfExplicitStat` | `Solver/Explicit.h:98` | 缓冲 | ❌ **无** | 72 | 8 | `XfExplicit_AskStat` `Solver/Explicit.h:176` |
| 86 | `XfFatigueResult` | `Solver/Fatigue.h:134` | 缓冲 | ❌ **无** | 64 | 8 | `XfFatigue_Life` `Solver/Fatigue.h:203` |
| 87 | `XfFvCell` | `Solver/Fluid.h:127` | 缓冲 | ❌ **无** | 128 | 8 | `XfFluid_BuildCells` `Solver/Fluid.h:230` |
| 88 | `XfSolverCtx` | `Solver/LayerCtx.h:77` | 缓冲 | ❌ **无** | 424 | 8 | `XfSolverCtx_Init` `Solver/LayerCtx.h:90` |
| 89 | `XfNewtonReport` | `Solver/Nonlinear.h:114` | 缓冲 | ❌ **无** | 64 | 8 | `XfNewton_Solve` `Solver/Nonlinear.h:152`；`XfNewton_AskReport` `:165` |
| 90 | `XfOptResult` | `Solver/Optimization.h:124` | 缓冲 | ❌ **无** | 64 | 8 | `XfOpt_Solve` `Solver/Optimization.h:161`；`XfOpt_AskResult` `:171` |
| 91 | `XfModalMode` | `Solver/Spectral.h:112` | 缓冲 | ❌ **无** | 72 | 8 | `XfSpectral_TakeMode` `Solver/Spectral.h:214` |
| 92 | `XfSpectralReport` | `Solver/Spectral.h:123` | 缓冲 | ❌ **无** | 56 | 8 | `XfSpectral_Solve` `Solver/Spectral.h:177`；`XfSpectral_AskReport` `:196` |
| 93 | `XfEnergyBalance` | `Solver/Transient.h:115` | 缓冲 | ❌ **无** | 64 | 8 | `XfTransient_AskEnergy` `Solver/Transient.h:182` |

> 表中 `:NNN`（无头前缀）表示**同一头文件内**的行号。

---

## 4. 违例逐条风险量化（39 个）

**列的含义**：
`sizeof/alignof` = 实测；`+i32` / `+f64` = 在**隔离副本树**里真实追加一个 `int32_t` / `double`
字段后重新编译测得的新 `sizeof`；**越界** = 新 `sizeof` − 旧 `sizeof`（= 旧宿主缓冲被写穿的字节数）；
`src 命中` = `src/` 下**源码类后缀**（`.cpp/.h/.hpp/.py/.in/.txt/.md`）的**词边界**命中数
（⚠ 与 §7.5 命令的「扫全部文件」口径差在无扩展名的 `src/CMakeLists.txt`，见 §7.5 注）；
`tests` = `tests/` 命中（文件数/命中数），同口径。
**实现**列：`（实）` = `src/` 里的真实实现；`**[桩]**` = 生成桩（`*/Stub.cpp`，恒返 `XF_NOT_IMPLEMENTED`、不写出参）。

| # | 档 | 结构体 | 头:行 | sizeof/alignof | +i32/+f64 | 越界 | 出参入口 | 实现 | src 命中 | tests（文件/命中） |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | **A** | `XfSolverCtx` | `Solver/LayerCtx.h:77` | 424/8 | 432/432 | 8/8 B | `XfSolverCtx_Init` | `src/Solver/LayerCtx/LayerCtx.cpp:56`（实） | 44 | 10 / 153 |
| 2 | **A** | `XfMat3` | `Math/Value.h:75` | 72/8 | 80/80 | 8/8 B | `XfTensor_Product33`；`XfTensor_Deviatoric`；`XfTensor_VoigtToTensor6`；`XfEigen_Symmetric3` | `src/Math/Tensor/Tensor.cpp:333/356/511/555`（实） | 26 | 2 / 29 |
| 3 | **A** | `XfQuat` | `Math/Value.h:85` | 32/8 | 40/40 | 8/8 B | `XfQuat_Mul`；`XfQuat_Normalize`；`XfRot3_ToQuat`；`XfQuat_FromAxisAngle` | `src/Math/Tensor/Tensor.cpp:735/761/814/872`（实） | 10 | 1 / 10 |
| 4 | **A** | `XfTolSet` | `Math/Value.h:108` | 64/8 | 72/72 | 8/8 B | `XfTol_Defaults`；`XfTol_Derive` | `src/Math/Value/Value.cpp:110/202`（实） | 7 | 1 / 13 |
| 5 | **A** | `XfSpectralReport` | `Solver/Spectral.h:123` | 56/8 | 64/64 | 8/8 B | `XfSpectral_Solve`；`XfSpectral_AskReport` | `src/Solver/Spectral/Spectral.cpp:275/368`（实） | 6 | 1 / 8 |
| 6 | **A** | `XfHwTopology` | `Core/Thread.h:78` | **20/4** | 24/32 | **4/12 B** | `XfHw_Get` | `src/Core/Service/Thread.cpp:160`（实） | 5 | 0 / 0 |
| 7 | **A** | `XfStepResult` | `Solver/Analysis.h:117` | 48/8 | 56/56 | 8/8 B | `XfSession_RunJob`；`XfAnalysis_RunStep` | `src/Solver/Analysis/Analysis.cpp:890`（实）；`src/Runtime/Session/Stub.cpp:51` **[桩]** | 3 | 5 / 65 |
| 8 | **A** | `XfSolveReport` | `Linalg/Sparse.h:384` | 48/8 | 56/56 | 8/8 B | `XfMat_Solve`；`XfMat_Factorize` | `src/Linalg/Solve/Solve.cpp:1465/1471`（实） | 3 | 2 / 23 |
| 9 | **A** | `XfEnergyBalance` | `Solver/Transient.h:115` | 64/8 | 64/72 | **0**/8 B | `XfTransient_AskEnergy` | `src/Solver/Transient/Transient.cpp:312`（实） | 3 | 1 / 7 |
| 10 | **A** | `XfRot3` | `Math/Value.h:93` | 72/8 | 80/80 | 8/8 B | `XfQuat_ToRot3` | `src/Math/Tensor/Tensor.cpp:778`（实） | 3 | 1 / 4 |
| 11 | **A** | `XfArenaStat` | `Core/Mem.h:112` | 32/8 | 40/40 | 8/8 B | `XfArena_Stat` | `src/Core/Service/Mem.cpp:397`（实） | 1 | 5 / 19 |
| 12 | **A** | `XfFvCell` | `Solver/Fluid.h:127` | 128/8 | 136/136 | 8/8 B | `XfFluid_BuildCells` | `src/Solver/Fluid/Fluid.cpp:465`（实） | 1 | 1 / 1 |
| 13 | **A** | `XfModalMode` | `Solver/Spectral.h:112` | 72/8 | 80/80 | 8/8 B | `XfSpectral_TakeMode` | `src/Solver/Spectral/Spectral.cpp:381`（实） | 1 | 1 / 1 |
| 14 | B | `XfMatlState` | `Material/MaterialModel.h:123` | 264/8 | 272/272 | 8/8 B | `XfMatl_Evaluate`；`XfMatl_InitState`；`XfMatl_CommitState` | `src/Material/MaterialModel/Stub.cpp:57/71/77` **[桩]** | 6 | 0 / 0 |
| 15 | B | `XfOptResult` | `Solver/Optimization.h:124` | 64/8 | 72/72 | 8/8 B | `XfOpt_Solve`；`XfOpt_AskResult` | `src/Solver/Optimization/Stub.cpp:45/51` **[桩]** | 3 | 0 / 0 |
| 16 | B | `XfElemInfo` | `Mesh/Mesh.h:130` | 40/8 | 48/48 | 8/8 B | `XfElem_AskInfo` | `src/Mesh/Data/Stub.cpp:72` **[桩]** | 2 | 1 / 1 |
| 17 | B | `XfDamageState` | `Material/Damage.h:88` | 32/8 | 40/40 | 8/8 B | `XfDamage_Evolve` | `src/Material/Damage/Stub.cpp:51` **[桩]** | 2 | 0 / 0 |
| 18 | B | `XfMeshIoStat` | `IO/MeshIO.h:86` | 48/8 | 56/56 | 8/8 B | `XfMeshIO_Write`；`XfMeshIO_AskStat` | `src/IO/MeshIO/Stub.cpp:44/58` **[桩]** | 2 | 0 / 0 |
| 19 | B | `XfModelIoStat` | `IO/ModelIO.h:79` | 40/8 | 40/48 | **0**/8 B | `XfModelIO_Write`；`XfModelIO_AskStat` | `src/IO/ModelIO/Stub.cpp:44/58` **[桩]** | 2 | 0 / 0 |
| 20 | B | `XfNewtonReport` | `Solver/Nonlinear.h:114` | 64/8 | 72/72 | 8/8 B | `XfNewton_Solve`；`XfNewton_AskReport` | `src/Solver/Nonlinear/Stub.cpp:44/50` **[桩]** | 2 | 0 / 0 |
| 21 | B | `XfPlasticState` | `Material/Plasticity.h:107` | 72/8 | 80/80 | 8/8 B | `XfPlastic_ReturnMap` | `src/Material/Plasticity/Stub.cpp:52` **[桩]** | 2 | 0 / 0 |
| 22 | B | `XfRenumberReport` | `Mesh/Renumber.h:90` | 88/8 | 96/96 | 8/8 B | `XfMesh_Renumber`；`XfMesh_RenumberDof` | `src/Mesh/Renumber/Stub.cpp:46/52` **[桩]** | 2 | 0 / 0 |
| 23 | B | `XfRepairPending` | `Mesh/Repair.h:102` | 32/8 | 40/40 | 8/8 B | `XfMesh_AskDegenerateElems` | `src/Mesh/Repair/Stub.cpp:70` **[桩]** | 2 | 0 / 0 |
| 24 | B | `XfResultIoStat` | `IO/ResultIO.h:85` | 40/8 | 48/48 | 8/8 B | `XfResultIO_Close`；`XfResultIO_AskStat` | `src/IO/ResultIO/Stub.cpp:57/63` **[桩]** | 2 | 0 / 0 |
| 25 | B | `XfResultStep` | `Post/Result.h:74` | 48/8 | 48/56 | **0**/8 B | `XfResult_AskStep` | `src/Post/Result/Stub.cpp:57` **[桩]** | 2 | 0 / 0 |
| 26 | B | `XfSewReport` | `Mesh/Sew.h:169` | 80/8 | 88/88 | 8/8 B | `XfMesh_Sew`；`XfMesh_AskSewReport` | `src/Mesh/Sew/Stub.cpp:45/51` **[桩]** | 2 | 0 / 0 |
| 27 | B | `XfSymmBreak` | `Mesh/Symmetry.h:117` | 32/8 | 40/40 | 8/8 B | `XfMesh_VerifySymmetry` | `src/Mesh/Symmetry/Stub.cpp:51` **[桩]** | 2 | 0 / 0 |
| 28 | B | `XfMeshStat` | `Mesh/Mesh.h:175` | 56/8 | 64/64 | 8/8 B | `XfMesh_Stats` | `src/Mesh/Data/Stub.cpp:95` **[桩]** | 1 | 1 / 1 |
| 29 | B | `XfBadJacobian` | `Mesh/Quality.h:151` | 48/8 | 56/56 | 8/8 B | `XfMesh_AskNegativeJacobian` | `src/Mesh/Quality/Stub.cpp:72` **[桩]** | 1 | 0 / 0 |
| 30 | B | `XfElemQuality` | `Mesh/Quality.h:102` | 88/8 | 96/96 | 8/8 B | `XfMesh_ElemQuality` | `src/Mesh/Quality/Stub.cpp:45` **[桩]** | 1 | 0 / 0 |
| 31 | B | `XfEnergyCheck` | `Post/Result.h:104` | 64/8 | 72/72 | 8/8 B | `XfResult_EnergyCheck` | `src/Post/Result/Stub.cpp:63` **[桩]** | 1 | 0 / 0 |
| 32 | B | `XfExplicitStat` | `Solver/Explicit.h:98` | 72/8 | 80/80 | 8/8 B | `XfExplicit_AskStat` | `src/Solver/Explicit/Stub.cpp:63` **[桩]** | 1 | 0 / 0 |
| 33 | B | `XfExtreme` | `Post/Result.h:117` | 104/8 | 112/112 | 8/8 B | `XfResult_AskExtreme` | `src/Post/Result/Stub.cpp:69` **[桩]** | 1 | 0 / 0 |
| 34 | B | **`XfFatigueResult`** | `Solver/Fatigue.h:134` | 64/8 | 72/72 | 8/8 B | `XfFatigue_Life` | `src/Solver/Fatigue/Stub.cpp:51` **[桩]** | 1 | 0 / 0 |
| 35 | B | `XfLoadResultant` | `Form/Load.h:91` | 64/8 | 72/72 | 8/8 B | `XfLoad_Resultant` | `src/Form/Load/Stub.cpp:98` **[桩]** | 1 | 0 / 0 |
| 36 | B | `XfQualityHist` | `Mesh/Quality.h:126` | 312/8 | 320/320 | 8/8 B | `XfMesh_QualityHistogram` | `src/Mesh/Quality/Stub.cpp:58` **[桩]** | 1 | 0 / 0 |
| 37 | B | `XfQualityStat` | `Mesh/Quality.h:116` | 80/8 | 88/88 | 8/8 B | `XfMesh_QualityStats` | `src/Mesh/Quality/Stub.cpp:52` **[桩]** | 1 | 0 / 0 |
| 38 | B | `XfRepairReport` | `Mesh/Repair.h:111` | 112/8 | 120/120 | 8/8 B | `XfMesh_Repair` | `src/Mesh/Repair/Stub.cpp:46` **[桩]** | 1 | 0 / 0 |
| 39 | B | `XfViscoState` | `Material/Viscoelastic.h:84` | 72/8 | 80/80 | 8/8 B | `XfVisco_Update` | `src/Material/Viscoelastic/Stub.cpp:44` **[桩]** | 1 | 0 / 0 |

### 4.1 两个「反直觉」的实测细节（不可估算，必须实测）

1. **追加 `int32_t` 不一定增长**：39 个里有 **3 个不增长**
   （`XfEnergyBalance` / `XfModelIoStat` / `XfResultStep`）——它们的末字段结束处与 `sizeof` 之间
   已有 **8 B 尾部填充**（实测末字段偏移分别 = 56 / 32 / 40，`sizeof` 分别 = 64 / 40 / 48）
   ⇒ 追加 `int32_t` 落在填充里 ⇒ **不越界**；但追加 `double` 一定增长 8 B ⇒ **越界**。
2. **`XfHwTopology` 的对齐是 4 不是 8**（`sizeof`=20 / `alignof`=4）⇒ 追加 `double` 时
   增长 **12 B**（8 B 字段 + 4 B 对齐填充），是 39 个里**唯一越界 ≠ 8 B**的。

### 4.2 `XfFatigueResult` 的完整画像（brief 点名的那个）

| 项 | 实测值 | 证据位置 |
|---|---|---|
| 定义 | 10 字段，**首字段是 `int32_t status`（不是 `structSize`）** | `include/XF/Solver/Fatigue.h:134-145` |
| `sizeof` / `alignof` | **64 / 8** | g++ `-std=c++20` 实测（§7.1 命令 ①） |
| 字段偏移 | `status`@0 `kind`@4 `criticalFound`@8 `_pad0`@12 `lifeMin`@16 `lifeAtMax`@24 `damage`@32 `safetyUsed`@40 `planeAngle`@48 `hotElemId`@56 | `offsetof` 实测 |
| 追加 `int32_t` 后 | `sizeof` = **72** ⇒ 旧宿主 64 B 缓冲**被写穿 8 B** | 隔离树实测（§7.1 命令 ③） |
| 追加 `double` 后 | `sizeof` = **72** ⇒ 同上 | 同上 |
| 出参入口 | `XfFatigue_Life`（`Fatigue.h:203`，`@param[out] result` **必填**） | 头注释 `Fatigue.h:194` |
| 实现 | `src/Solver/Fatigue/Stub.cpp:51` —— **生成桩**，恒返 `XF_NOT_IMPLEMENTED`、**不写出参** | 桩文件头注「本文件所有可失败入口恒返回 `XF_NOT_IMPLEMENTED` 且**不写出参**」 |
| 仓内消费者 | `src/` 命中 **1**（那行桩的原型本身）· `tests/` 命中 **0** | 全域词边界扫描 |
| 同头对照 | `XfFatigueCurve`（`:107`）与 `XfFatigueConfig`（`:119`）**都有** `structSize` ⇒ 是**同头内的局部漏项** | 头文件实测 |

⇒ **`XfFatigueResult` 是 39 个违例里风险评级偏中的一位**：
它**今天不写**（桩）· 仓内**零消费者** · 体积小（64 B）·
⇒ 但它被**批 C-2 直接点名要追加字段**，而批 C 同时会把桩换成真实实现 ⇒ **两件事同批落地**。

### 4.3 「今天没人用」与「有宿主在用」——**按档分清**

| | A 档（13） | B 档（26） |
|---|---|---|
| 内核今天写这个缓冲？ | **是**（`src/` 有真实实现） | **否**（全是 `*/Stub.cpp` 生成桩） |
| 追加字段 ⇒ 今天越界？ | **是** | **否**（今天不写） |
| 追加字段 ⇒ 桩落地后越界？ | **是** | **是** |
| 仓内有 `tests/` 消费者 | 9 / 13 | 3 / 26 |
| 仓内零消费者 | 4 / 13（`XfHwTopology`·`XfFvCell`·`XfModalMode` 等） | 23 / 26 |

⚠ **「仓内零消费者」≠「无宿主在用」**：XF 公共头是**给外部宿主用的 C API**
⇒ 仓外宿主**不可观测** ⇒ 「仓内没人用」**只能**降级仓内修复成本，
**不能**用来论证「追加字段是安全的」。

---

## 5. 设计资料核对

### 5.1 `structSize` 约定的原文（逐字 + 行号）

**来源 A —— `txt/XF/22_接口先行与头文件冻结计划.md` §2.1（行 37–56，节选行 39–55）：**

```
 39| 追加字段本身也有代价：**按旧头编译的调用方会读到新结构**。XF 的处置是
 40| **所有选项/参数结构体的首字段一律是 `int32_t structSize`**：
 41|
 42| ```c
 43| typedef struct XfSolverOpts {
 44|     int32_t        structSize;     ///< 首字段，必须 == sizeof(XfSolverOpts)（属 ABI）
 45|     XfSolverKind   kind;
 46|     ...
 47| } XfSolverOpts;
 48| ```
 49|
 50| 读取侧据 `structSize` 立即以 `XF_BAD_PARAM` 拒收 ⇒ **旧调用方被大声拒绝**，
 51| 而不是静默读到错位的字段。`structSize` 的意义正是这个。
 52|
 53| > 若某个结构体**漏了** `structSize`，本文件把它登记为缺陷（`A-nnn`），
 54| > 而不是等它变成静默越界读。漏打头的结构体是**待修复的债**，
 55| > 新增结构体一律不得再犯（门禁 `tools/deadopts.py` 的对偶规则会查）。
```

**来源 B —— `txt/XF/21_架构决策记录.md` ADR-0017（行 826–851，节选行 836–849）：**

```
 836| **背景**：C 结构体按值传递参数时，调用方按**自己编译时的** `sizeof` 分配。若内核日后给选项结构体追加字段，而调用方仍是按旧头编译的二进制，调用方传入的结构体就比内核预期小——**静默越界读**或字段错位。
 837|
 838| **决策**：所有可版本化的选项结构体（`XfMatDesc`/`XfSolverOpts`/`XfFieldSpec`/`XfParallelConfig` 等）**首字段一律 `int32_t structSize`**，入口校验 `structSize == sizeof(T)`，不符返回 `XF_BAD_PARAM`。**追加字段只允许加在末尾**（保持既有偏移不变）。
 839|
 840| **备选与否决理由**：
 ...
 848| - 正面：错配**被大声拒绝**（`XF_BAD_PARAM`）；新增字段对旧调用方是安全的（它们只是看不到新字段）。
 849| - 代价：①按旧头编译的调用方在**结构体变大后必须重编译**（这是**破坏性变更**，须在 minor 版本边界声明）；②每个选项结构体的入口都要写一条校验（样板，但值得）。
```

**来源 C —— `txt/XF/22_接口先行与头文件冻结计划.md` **§4 评审必问五问**（第 4 问 · ⚠ **改为章节锚引用，不引行号** —— 本正本持续演进 ⇒ 行号必然漂移 ⇒ **2026-10-22 改锚** · 裁定 189）：**

```
     | 4 | 这个结构体有没有 `structSize`？以后追加字段会不会静默越界？ | —— |
```

⚠ **口径提醒（重要，见 §8.1）**：来源 A/B 的字面主语是「**选项/参数结构体**」
（ADR-0017 更窄：「**可版本化的选项结构体**」），
其描述的失效模式是**入参**方向的「**静默越界读**」。
**出参**方向的后果相反：**旧宿主缓冲更小 ⇒ 内核越界写**（§4.1 实测 8 B）。
⇒ 但 22 篇 §4 第 4 问把该纪律**无差别地施加于评审中的每一个结构体**，
且**实践上** 90 个缓冲型出参结构体里 **51 个已按它执行**（§3 表）
⇒ 结论：**这 39 个不是「未规定」，是「漏执行」**。

### 5.2 A-nnn 登记表**是否漏登记了 `XfFatigueResult`** —— **独立复核**

**复核方法**（不采信同事结论，三路独立取证）：

**第 1 路：把 22 篇 §5.1 的 A-nnn 家族全部编号抽出来**（`A-nnn` 登记表在 `22 篇:195-209`）：

```
  A-101  22篇:195   XfElemPoint.dNdx 固定 [3][24]，最多 24 节点单元 …
  A-102  22篇:196   XfMesh_AskFaceAdjacency 暴露内部数组只读视图 …
  A-104  22篇:197   XfMesh_DofMap 的 fieldSet 用 int32_t 而非枚举
  A-105  22篇:198   XfElem_AskInfo 返回结构体拷贝 …
  A-106  22篇:199   句柄世代号 8 位，槽位复用 256 次后旧句柄可能重新合法（ABA）
  A-107  22篇:200   XfDiag_ResetCount 只在 .cpp 声明、未进公共头
  A-108  22篇:201   XfMesh_AskFaceAdjacency 只输出一个数组 …
  A-109  22篇:202   XfMesh_Create 列入「导出」但头内无声明 …
  A-110  22篇:203   XfElem_AskInfo 出参带 const ⇒ 实现无法写入（编译级）
  A-111  22篇:204   XfMat_Data 被 XfMat_CreatePattern 的 @note 引用却从未声明 …
  A-112  22篇:205   Status.h 线代段第三条码拼作 XF_LINALF_ILL_COND …
  A-113  22篇:206   Mesh.h/Field.h 守卫名未按路径派生
  A-114  22篇:207   三处「导出」清单与实际声明不符 …
  A-115  22篇:208   Mem.h 头注「千万自由度刚度矩阵约 80–160 GB」口径含混 …
  A-116  22篇:209   XfSolveReport.factorNums 为 int32，3D 因子非零元数可达 1e10 ⇒ 溢出
```

⇒ **共 15 条**（A-101…A-116，缺 A-103）；**没有任何一条与 `structSize` 有关**。

**第 2 路：把 22 篇 §5.2 的 B-nnn 家族全部编号抽出来**（行 105–118 与行 220–235）
⇒ 共 14 条（B-01…B-14）⇒ **同样没有 `structSize` 相关条目**。

**第 3 路：全 `txt/XF` 语料（25 篇）扫描「漏 + structSize」同段文本**
⇒ **命中 1 行**，就是 `22 篇:53` 那句**规则陈述本身**；
⇒ **全语料没有任何一条「某结构体漏打了 structSize」的登记**。

**第 4 路：全 `txt/XF` 语料扫描 `XfFatigueResult`**
⇒ 只命中 **2 行**，**都在 `14_疲劳与寿命设计.md`**：
- `14 篇:203` —— 导出清单里列了 `XfFatigueResult`；
- `14 篇:1270` —— TBD-5「`XfSNCard` / `XfEpsNCard` / `XfFatigueResult` 在已冻结公共头中不存在，
  需 B3 新增 `XF/Solver/Fatigue.h`」（**该陈述已过期** —— 头早已存在）。
⇒ **`22 篇` 的两处台账里，`XfFatigueResult` 一次都没出现过。**

**第 5 路（补充）**：`docs/BACKLOG/queue.json` 中含 `structSize` 的行
（**取样时点 22 行** —— 该文件在取证期间被并发改动：02:56 由他人修改，
初测为 17 行、复核为 22 行；**增加的都是 vtable / 报告清零之类的实现细节**，
**无一条**是「某结构体漏打 `structSize`」的登记项），
逐行读过 ⇒ **全部**是 vtable 版本门 / 报告 `structSize` 清零之类的**实现细节**，
**没有一条**是「某结构体漏打 `structSize`」的登记项。

### 5.3 独立结论

> **同事的「登记缺失」结论成立。**
> `22 篇 §2.1`（行 53）明文要求「若某个结构体**漏了** `structSize`，本文件把它登记为缺陷（`A-nnn`）」，
> 而 **A-101…A-116 这 15 条里没有任何一条登记了它**；
> `XfFatigueResult` 在**全 `txt/XF` 语料**里从未进入任何缺口台账。
> ⇒ **登记缺失，确认。**
>
> ⚠ **但登记缺失的范围远不止它**：按同一判据，**39 个出参结构体全部未被登记**
> （而且它们连「漏了 `structSize`」这件事本身都没被登记过一次）⇒
> 若要补登，**补 1 条还是补 39+ 条**，是**登记策略问题**，应一并裁。

### 5.4 附带发现：`22 篇:55` 声称的「门禁会查」**并未落地**（独立发现）

`22 篇:55` 写「新增结构体一律不得再犯（门禁 `tools/deadopts.py` 的**对偶规则会查**）」。
**实测 `tools/` 全目录**：

| 工具 | 实际行为 | 是否检查「首字段必须有 `structSize`」 |
|---|---|---|
| `tools/abi.py` | 把 `structSize` 记成一条 `FL` 条目（**改它会判红**） | **否**（只冻结「有没有/是什么」，不检查「**是不是首字段**」或「**有没有**」） |
| `tools/deadopts.py` | `ABI_SIZE_FIELD = "structSize"`；`Field.excluded` 把它**排除**在死选项分析之外（行 201 / 516–517） | **否**（只**排除**，从不**要求**） |
| `tools/abi_ptr.py` | 头注承认「XF 的 `structSize` 已由宿主按 `sizeof` 校验」（行 37–40 / 467–469） | **否** |
| 其余 `tools/*.py` | 无 `structSize` 相关规则 | **否** |

⇒ **没有任何门禁检查「公共结构体首字段是否为 `structSize`」**。
⇒ 这就是 39 个漏项能长期存活、且**新增结构体仍会继续漏**的**机制性原因**
（`22 篇:55` 承诺的「对偶规则」**在当前仓库里不存在**）。
⚠ 措辞严谨性：22 篇说的是「**新增**结构体一律不得再犯」+「对偶规则**会**查」
⇒ 该承诺**尚未兑现**；这本身是**第 2 个可登记的缺口**（编号待裁）。

---

## 6. 建议（**只给选项与代价，不自行定案**）

> 措辞：本节全部标「**建议**」；**决策权在项目负责人**。
> 下面是**选项 + 代价**，不是结论。

### 6.1 三个方向（适用于全部 39 个违例）

| 选项 | 做什么 | 代价（体积 / ABI 条目 / 宿主侧动作） | 适用性 |
|---|---|---|---|
| **① 补 `structSize`** | 在首字段插 `int32_t structSize;` + 入口加 `structSize == sizeof(T)` 校验（返回 `XF_BAD_PARAM`） | **体积**：每个结构体 **+4 B**（多数因对齐 +8 B）· **ABI**：每个结构体 **+1 条 `FL`** + **1 条 `FN`**（原型文本变）⇒ 39 个 ⇒ **约 +78 `FL` / +39 `FN`**（**须同批重基线** `docs/ABI/XF_0.2.0-abi.txt`）· **宿主侧**：**所有 C 调用方必须重编**（`sizeof` 变了）⇒ **这是破坏性变更** | **A 档 13 个**：收益最大（把静默越界写变成运行期大声拒绝）· **B 档 26 个**：今天无收益，只是**先把债记上** |
| **② 先冻结尺寸并登记** | 不动结构体；在 `22 篇 §5.1` 补登 A-nnn 条目（**39 条，或按批次分组**）＋ 头注写死「本结构体尺寸冻结，追加字段须走 minor 提升 + 显式破坏性变更公告」 | **体积**：0 · **ABI**：0 · **宿主侧**：0 | **B 档 26 个**（今天不写 ⇒ 冻结成本≈0）· 也可作为 A 档的**第一步**（先登记、再择机补） |
| **③ 另立平行类型** | 新增 `XfFatigueResultV2` 之类，老类型冻结不用 | **体积**：旧类型不减 ⇒ 总体积 **翻倍** · **ABI**：**+1 条** `FL` 组 + **+N 条** `FN` · **宿主侧**：宿主要**迁移到新入口** ⇒ 公共面翻倍 | **不推荐**（22 篇 §5.2 的 B-14 处置理由里已用过同款论证：「逐条加裸版本入口会让公共面翻倍」） |

### 6.2 逐个违例的选项建议（**建议**口径，非裁定）

| 违例 | 档 | **建议** | 理由（基于实测） |
|---|---|---|---|
| `XfSolverCtx`（424 B · src 44 · tests 10 文件） | A | **① 补 `structSize`** | 暴露面最大；补上后旧宿主立刻被 `XF_BAD_PARAM` 拒 |
| `XfMat3`（72 B · 4 个出参入口 · src 26） | A | **① 补 `structSize`** | 纯值类型被 4 个入口当出参 ⇒ 追加字段影响面最广 |
| `XfQuat` / `XfRot3` | A | **① 或 ②** | 体量小（32/72 B）⇒ ① 的体积代价可忽略 |
| `XfTolSet` / `XfSpectralReport` / `XfSolveReport` / `XfStepResult` | A | **① 补 `structSize`** | 报告类结构体是「宿主最常读」的一类 ⇒ 越界写后果最直接 |
| `XfHwTopology` | A | **①**（注意 `alignof`=**4** ⇒ 补 `structSize` 后 `sizeof` 20→**24**） | 唯一 `alignof`≠8 的 ⇒ ABI 数字要单独算 |
| `XfArenaStat` / `XfFvCell` / `XfModalMode` / `XfEnergyBalance` | A | **① 或 ②** | `src` 命中少（1–3）· 但**今天就在写** ⇒ ① 收益明确 |
| `XfFatigueResult` | B | **① 补 `structSize`（且须与批 C-2 同批）** | 批 C-2 要追加字段 ⇒ **先补 `structSize` 再追加** ⇒ 追加当天的破坏性变更就变成「大声拒绝」而不是「静默写穿」。⚠ 补 `structSize` 会**移动既有 10 个字段的偏移**（`status` 0→4 … `hotElemId` 56→**64**）⇒ 须进 `docs/BREAKING-CHANGES.md`（**但 `docs/BREAKING-CHANGES.md` 不在本次取证的可写范围内 ⇒ 未执行**） |
| `XfMatlState`（264 B） | B | **② 先登记**（体量大、3 个入口、回调槽也用它 ⇒ 补 `structSize` 会波及**回调 typedef**） | 回调签名里的 `XfMatlState*` 也得同步 ⇒ 影响面超出「出参」 |
| 其余 24 个 B 档 | B | **② 先冻结尺寸并登记** | 今天零风险 · 零 ABI 成本 |

### 6.3 两个**流程性**建议（不涉及公共面）

1. **建议**：把「公共结构体首字段是否为 `structSize`」做成**门禁规则**
   （22 篇:55 已经**承诺过**「对偶规则会查」，但实测**不存在** ⇒ §5.4）
   ⇒ 否则**新增结构体仍会继续漏**（本次 39 个里有几个是**后来新增**的头，如 `Solver/Analysis.h`、`Solver/Nonlinear.h`）。
2. **建议**：把「补 `structSize`」与「批 C-2 追加字段」**同批**，
   避免「先追加、后补 `structSize`」造成的**两次破坏性变更**。

---

## 7. 复现命令清单（每条数字可一键复算）

### 7.0 环境

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && git rev-parse HEAD && g++ --version | head -1 && python3 --version"
# ⇒ 3505de82bbf7630b78cd5fc0debdeb11e963c41b
# ⇒ g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0
# ⇒ Python 3.14.4
```

### 7.1 ① 单个结构体的 `sizeof` / `alignof` / `offsetof`（实测）

```bash
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && cat > /tmp/p.cpp <<EOF
#include "XF/Solver/Fatigue.h"
#include <cstdio>
#include <cstddef>
int main(){ printf("sizeof=%zu alignof=%zu status@%zu hotElemId@%zu\n",
  sizeof(XfFatigueResult), alignof(XfFatigueResult),
  offsetof(XfFatigueResult,status), offsetof(XfFatigueResult,hotElemId)); }
EOF
g++ -std=c++20 -I include /tmp/p.cpp -o /tmp/p && /tmp/p'
# ⇒ sizeof=64 alignof=8 status@0 hotElemId@56
```

### 7.2 ② 「追加一个字段后」的 `sizeof`（**隔离副本树**，绝不碰仓库 `include/`）

```bash
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && rm -rf /tmp/xf_tree && mkdir -p /tmp/xf_tree && cp -r include /tmp/xf_tree/ && python3 - <<EOF
import re,pathlib
p=pathlib.Path("/tmp/xf_tree/include/XF/Solver/Fatigue.h"); t=p.read_text()
i=t.index("typedef struct XfFatigueResult {"); j=t.index("\n}", i)
p.write_text(t[:j+1]+"    double __rs_appended;\n"+t[j+1:])
EOF
cat > /tmp/p2.cpp <<EOF
#include "XF/Solver/Fatigue.h"
#include <cstdio>
int main(){ printf("appended sizeof=%zu\n", sizeof(XfFatigueResult)); }
EOF
g++ -std=c++20 -I /tmp/xf_tree/include /tmp/p2.cpp -o /tmp/p2 && /tmp/p2'
# ⇒ appended sizeof=72   （⇒ 旧宿主 64 B 缓冲被写穿 8 B）
```

### 7.3 ③ 全量普查（**自足脚本**，§7.5 给出源码）

```bash
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 /tmp/verify_onefile.py /mnt/e/MiniMax/XF'
# ⇒ 公共头 68 个 / 结构体 typedef 169 个 / 公共入口 449 个
# ⇒ 出参结构体（缓冲型）90 个 ⇒ 有 structSize 51 / 无 structSize 39
# ⇒ 出参句柄槽型（不透明）3 个: ['XfEigen', 'XfOrdering', 'XfPrecond']
# ⇒ 互斥判定分布：IN_OR_UNUSED=51 / NONCONST_PTR_IN=4 / OUT_OBJ_PTR2=5 / OUT_STRUCT=93 / VIEW_ONLY=16
```

### 7.4 ④ 设计资料核对（逐字 + 行号）

```bash
# A-nnn 登记表全部编号
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && grep -nE '^\| *\*{0,2}A-[0-9]+' txt/XF/22_接口先行与头文件冻结计划.md"
# ⇒ 15 条：A-101 A-102 A-104 A-105 A-106 A-107 A-108 A-109 A-110 A-111 A-112 A-113 A-114 A-115 A-116

# 22 篇里是否出现过 XfFatigueResult
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && grep -c 'XfFatigueResult' txt/XF/22_接口先行与头文件冻结计划.md"
# ⇒ 0

# 全语料里 XfFatigueResult 的全部出现位置
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && grep -rn 'XfFatigueResult' txt/XF/ | sed 's/^/  /'"
# ⇒ 2 行，都在 txt/XF/14_疲劳与寿命设计.md（:203 导出清单、:1270 TBD-5）

# 全语料里「漏 + structSize」同段文本
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && grep -rn 'structSize' txt/XF/ | grep -E '漏|登记为缺陷|A-nnn'"
# ⇒ 1 行：22_接口先行与头文件冻结计划.md:53（规则陈述本身）
```

### 7.5 ⑤ 仓内消费者（`XfFatigueResult` / `XfFatigue_Life`）

```bash
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && for n in XfFatigueResult XfFatigue_Life; do
  for d in src tests; do
    c=$(grep -rInw "$n" $d 2>/dev/null | wc -l); echo "$n  $d/ 命中 $c"
  done; done'
# ⇒ XfFatigueResult  src/ 命中 1     （src/Solver/Fatigue/Stub.cpp:51 —— 那行桩的原型）
# ⇒ XfFatigueResult  tests/ 命中 0
# ⇒ XfFatigue_Life    src/ 命中 5     （2 处代码注释 + 1 处桩头注「导出」+ 1 处桩原型
#                                    + 1 处 src/CMakeLists.txt:245 的注释）
# ⇒ XfFatigue_Life    tests/ 命中 0
```

⚠ **口径差异（§4 表的 `src 命中` 列用的是另一套口径，勿混用）**：
§4 表的命中数按「**源码类后缀**（`.cpp/.h/.hpp/.py/.in/.txt/.md`）」统计
⇒ **`src/CMakeLists.txt` 因无扩展名不在该口径内** ⇒ `XfFatigue_Life` 在 §4 口径下是 **4**，
在 §7.5 命令（扫全部文件）口径下是 **5**。
⇒ 差的那一行是 `src/CMakeLists.txt:245` 的**注释**，不含任何代码行为 ⇒ **不影响任何结论**。

### 7.6 ⑥ 「门禁会查」是否落地（§5.4）

```bash
# （--include='*.py' 排除 tools/__pycache__/*.pyc 的二进制误命中）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  grep -rn --include='*.py' 'structSize' tools/ | grep -vE '^\S+:[0-9]+:\s*#' | wc -l"
# ⇒ 15    （非 `#` 注释的命中：含 `--selftest` 的样本字符串；
#          全部是「记录 / 排除 / 样本」语义，**无一处是判定**）

wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  grep -rn --include='*.py' 'structSize' tools/ | grep -E '首字段|必须.*structSize|要求.*structSize'"
# ⇒ 6 行，**逐行读过**：
#    tools/abi.py:755            —— 在 `--selftest` 的样本头字符串里（**不是判定规则**）
#    tools/deadopts.py:57        —— 注释（把 structSize **排除**在死选项分析之外）
#    tools/deadopts.py:201       —— 常量定义 `ABI_SIZE_FIELD = "structSize"`
#    tools/deadopts.py:1721/1773/1811 —— `--selftest` 的样本结构体（**不是判定规则**）
# ⇒ **无任何一处是「检查首字段必须是 structSize」的运行时判定**
```

### 7.7 ⑦ 同事文档体积数字的独立复核（§8.2）

```bash
# 用同事文档 §3.1.2 的 16 字段清单逐字构造 ⇒ 实测 312 B；S-2（structSize 置首）⇒ 320 B
# 而 §3.1.3/§3.1.4 报的是 296 B / 304 B
# 差 16 B / 2 个 double 字段 ⇒ 与其自报「ΔFL = +14」（代码块实为 +16）自洽
# 复算：去掉任意 2 个 double 追加字段 ⇒ 296 B（S-2 ⇒ 304 B）⇒ 与其数字**逐字吻合**
```

### 7.8 ⑧ 本报告的量具源码（§7.3 用的自足脚本，**未随本交付物入库**）

⚠ **重要**：`build/` 被 `.gitignore` 排除 ⇒ 本次取证的**工具脚本不在仓库里**，
也**不在本交付物的可写范围内**（brief 限定只写这一个文件）⇒
**下面把自足验证脚本全文附上**，使 §1.1 / §3 / §4 的每个数字都能被独立复算。

```python
#!/usr/bin/env python3
# verify_onefile.py — 「公共出参结构体 + structSize」全量普查（单文件自足版）
# 用法: python3 verify_onefile.py /mnt/e/MiniMax/XF
import pathlib, re, subprocess, sys, tempfile

ROOT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
INC = ROOT / "include" / "XF"

def strip_comments(t):                      # 剥注释但保留行号
    out, i, n, st = [], 0, len(t), 0
    while i < n:
        c = t[i]
        if st == 0:
            if c == '"': st = 1; out.append(c); i += 1
            elif c == "'": st = 2; out.append(c); i += 1
            elif c == "/" and i+1 < n and t[i+1] == "/": st = 3; out.append("  "); i += 2
            elif c == "/" and i+1 < n and t[i+1] == "*": st = 4; out.append("  "); i += 2
            else: out.append(c); i += 1
        elif st in (1, 2):
            out.append(c)
            if c == "\\": out.append(t[i+1]); i += 2; continue
            if (st == 1 and c == '"') or (st == 2 and c == "'"): st = 0
            i += 1
        elif st == 3:
            out.append("\n" if c == "\n" else " "); i += 1
            if c == "\n": st = 0
        else:
            if c == "*" and i+1 < n and t[i+1] == "/": out.append("  "); i += 2; st = 0
            else: out.append("\n" if c == "\n" else " "); i += 1
    return "".join(out)

def parse_structs(code, rel):              # 结构体 + 首字段名
    out = []
    for m in re.finditer(r"typedef\s+struct\s+(\w+)?\s*\{", code):
        depth, j = 0, m.end()-1
        while j < len(code):
            if code[j] == "{": depth += 1
            elif code[j] == "}":
                depth -= 1
                if depth == 0: break
            j += 1
        if j >= len(code): continue
        am = re.match(r"\s*(\w+)?\s*;", code[j+1:j+80])
        if not am: continue
        alias = am.group(1) or m.group(1)
        if not alias or not alias.startswith("Xf"): continue
        items, buf, d = [], [], 0
        for ch in code[m.end():j]:
            if ch in "([{": d += 1
            elif ch in ")]}": d -= 1
            if ch == ";" and d == 0: items.append("".join(buf)); buf = []
            else: buf.append(ch)
        fields = []
        for it in items:
            s = " ".join(it.split())
            if not s or s.startswith("typedef"): continue
            mm = re.search(r"((?:\s*\[[^\]]*\])+)$", s)
            if mm: s = s[:mm.start()].strip()
            mm = re.search(r":\s*\d+$", s)
            if mm: s = s[:mm.start()].strip()
            mm = re.search(r"([A-Za-z_]\w*)$", s)
            fields.append(mm.group(1) if mm else None)
        out.append({"alias": alias, "header": rel,
                    "line": code.count("\n", 0, m.start())+1,
                    "first": fields[0] if fields else None, "n": len(fields)})
    for m in re.finditer(r"typedef\s+struct\s+([A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*;", code):
        out.append({"alias": m.group(2), "header": rel,
                    "line": code.count("\n", 0, m.start())+1,
                    "first": None, "n": 0})
    return out

FN_RE = re.compile(r"(?m)^[A-Za-z_][A-Za-z0-9_ \t\*]*?\b(Xf[A-Za-z0-9_]+)\s*\("
                    r"([^;{()]*(?:\([^()]*\)[^;{()]*)*)\)\s*;")
PDOC = re.compile(r"@param\s*\[([^\]]*)\]\s*([A-Za-z_]\w*)")

def split_params(t):
    parts, buf, d = [], [], 0
    for ch in t:
        if ch in "([{": d += 1
        elif ch in ")]}": d -= 1
        if ch == "," and d == 0: parts.append("".join(buf)); buf = []
        else: buf.append(ch)
    if "".join(buf).strip(): parts.append("".join(buf))
    return [p.strip() for p in parts if p.strip()]

def parse_param(t):
    s = " ".join(t.split())
    if s in ("void", ""): return None
    mm = re.search(r"((?:\s*\[[^\]]*\])+)$", s)
    if mm: s = s[:mm.start()].strip()
    mm = re.search(r":\s*\d+$", s)
    if mm: s = s[:mm.start()].strip()
    const = bool(re.match(r"^const\b", s)); s = re.sub(r"^const\b", "", s).strip()
    ptr = s.count("*"); s = " ".join(s.replace("*", " ").split())
    mm = re.search(r"([A-Za-z_]\w*)$", s)
    if not mm: return None
    return {"base": s[:mm.start()].strip(), "name": mm.group(1),
            "ptr": ptr, "const": const}

structs, entries = {}, []
for h in sorted(INC.rglob("*.h")):
    raw = h.read_text(encoding="utf-8")
    code = strip_comments(raw)
    rel = h.relative_to(ROOT).as_posix()
    for s in parse_structs(code, rel):
        structs.setdefault(s["alias"], s)
    blocks = [(m.start(), m.end(), m.group(1))
              for m in re.finditer(r"/\*\*(.*?)\*/", raw, re.S)]
    for m in FN_RE.finditer(code):
        dirs, last = {}, None
        for (bs, be, bt) in blocks:
            if be <= m.start(): last = bt
        if last:
            for d, n in PDOC.findall(last): dirs[n] = d
        ps = []
        for p in split_params(m.group(2)):
            d = parse_param(p)
            if d: d["dir"] = dirs.get(d["name"]); ps.append(d)
        entries.append({"name": m.group(1), "header": rel,
                        "line": code.count("\n", 0, m.start())+1, "params": ps})

outbuf, inview, objptr, nonconst_in = {}, {}, {}, {}
for e in entries:
    for p in e["params"]:
        if p["base"] not in structs: continue
        a = p["base"]
        if p["ptr"] == 1 and not p["const"]:
            if p["dir"] and "out" in p["dir"]:
                outbuf.setdefault(a, []).append((e["name"], e["header"], e["line"]))
            else:
                nonconst_in.setdefault(a, []).append((e["name"], p["dir"]))
        elif p["ptr"] == 2 and p["const"]: inview.setdefault(a, []).append(e["name"])
        elif p["ptr"] == 2 and not p["const"]: objptr.setdefault(a, []).append(e["name"])

verdict = {}
for a in structs:
    verdict[a] = ("OUT_STRUCT" if a in outbuf else
                  "NONCONST_PTR_IN" if a in nonconst_in else
                  "OUT_OBJ_PTR2" if a in objptr else
                  "VIEW_ONLY" if a in inview else "IN_OR_UNUSED")

viol = sorted(a for a in outbuf if structs[a]["n"] > 0 and structs[a]["first"] != "structSize")
ok   = sorted(a for a in outbuf if structs[a]["n"] > 0 and structs[a]["first"] == "structSize")
slot = sorted(a for a in outbuf if structs[a]["n"] == 0)

def probe(by_hdr):                          # g++ -std=c++20 实测 sizeof/alignof
    res = {}
    with tempfile.TemporaryDirectory() as td:
        for rel, names in by_hdr.items():
            if not names: continue
            src = [f'#include "{rel[len("include/"):]}"', "#include <cstdio>",
                   "#include <cstddef>", "#include <type_traits>", ""]
            for n in names:
                src += [f"static void d_{n}(){{",
                        f'  printf("S {n} %zu %zu\\n",sizeof({n}),alignof({n}));', "}"]
            src.append("int main(){")
            for n in names: src.append(f"  d_{n}();")
            src.append("  return 0;}")
            cf = pathlib.Path(td)/"p.cpp"; cf.write_text("\n".join(src)+"\n")
            ex = pathlib.Path(td)/"p.bin"
            cp = subprocess.run(["g++", "-std=c++20", "-I", str(ROOT/"include"),
                                 str(cf), "-o", str(ex)], capture_output=True, text=True)
            if cp.returncode: continue
            for ln in subprocess.run([str(ex)], capture_output=True, text=True).stdout.split("\n"):
                q = ln.split()
                if q and q[0] == "S": res[q[1]] = (int(q[2]), int(q[3]))
    return res

by_hdr = {}
for a in outbuf: by_hdr.setdefault(structs[a]["header"], []).append(a)
sizes = probe(by_hdr)

print(f"公共头 {len(list(INC.rglob('*.h')))} 个 / 结构体 typedef {len(structs)} 个 / "
      f"公共入口 {len(entries)} 个")
print(f"出参结构体（缓冲型）{len(ok)+len(viol)} 个 ⇒ 有 structSize {len(ok)} / "
      f"无 structSize {len(viol)}")
print(f"出参句柄槽型（不透明）{len(slot)} 个: {slot}")
counts = {}
for a, v in verdict.items(): counts[v] = counts.get(v, 0) + 1
print("互斥判定分布：" + " / ".join(f"{k}={counts[k]}" for k in sorted(counts)))
print()
print("=== 违例（出参缓冲型 且 无 structSize）===")
for a in viol:
    s = structs[a]; sz = sizes.get(a, ("?", "?"))
    print(f"  {a:24s} {s['header'].split('/XF/')[-1]}:{s['line']:<5} "
          f"sizeof={sz[0]:>4} alignof={sz[1]:>3}  "
          f"entries={','.join(e[0] for e in outbuf[a])}")
print()
print("=== 合规（出参缓冲型 且 有 structSize）===")
print("  " + ", ".join(ok))
```

### 7.9 未能独立验证的点（如实列出）

| # | 未能验证的点 | 为什么 | 影响 |
|---|---|---|---|
| 1 | **仓外宿主是否真的在用这 39 个结构体** | 仓外代码不可观测 | ⇒ 「仓内零消费者」**不能**推出「无宿主在用」⇒ §4.3 已明确保留这一点 |
| 2 | **旧宿主二进制在真机上是否会真的被写穿** | 我做的是**尺寸/偏移实测**（隔离树 + 真实编译），**没有**构造「旧头编译的宿主 + 新内核」的**混版本二进制**去跑 ASan | ⇒ §4 的越界字节数是**布局层面的确定性结论**（旧缓冲 64 B、新内核写 72 B ⇒ 必然越界 8 B），但**未做端到端运行时复现** |
| 3 | **39 个中每一个追加字段后的 ABI 快照增量** | 需要逐个改头再跑 `tools/abi.py --accept`（会改 `docs/ABI/` ⇒ **不在本取证可写范围**） | ⇒ §6.1 的「约 +78 `FL` / +39 `FN`」是**按每结构体 +1 `FL` / +1 `FN` 线性外推**，**未实测** |
| 4 | **`XfFatigueConfig` 之外的「既是入参又是出参」类型是否还有别的判据需求** | brief 只点名了 `XfFatigueConfig` | 实测：`XfMatlState` 同时有 `[out]`（`XfMatl_Evaluate`/`XfMatl_InitState`）与 `[in]`（`XfMatl_CommitState`）用法 ⇒ **同类形态确实存在**，已在 §3 表第 63 行标注 |
| 5 | **`docs/DEFECTS/evidence/README.md` §5 要求「新证据件必须在本索引登记一行」** | 本次取证**只允许写一个文件** ⇒ **未登记** | ⇒ **该索引行需由负责人补登记**（文件名 `result_structsize_audit.md` · 主题：公共出参结构体 `structSize` 普查 · 裁定编号「—」· 状态「实测」） |
| 6 | **同事文档 §3.1.3/§3.1.4 的 296/304 B 究竟测的是哪 14 个字段** | 文档只给了「甲」的**描述**（掩码×2 + 2 个 `double[10]`）与 **ΔFL=+14**，**没给完整字段清单** | ⇒ 我**证实了差值**（16 B / 2 个 double）并**证实了「去 2 个 double 即 296/304」**，但**无法断定**具体去的是哪两个字段 ⇒ §8.2 只陈述差值与自洽性，**不替同事改稿** |

---

## 8. 与 brief / 与同事交付物不一致的地方（如实指出，不迎合）

### 8.1 与 brief 的出入

| # | brief 的说法 | 实测结论 | 处置 |
|---|---|---|---|
| 1 | 「`XfFatigueResult`（出参结构体）没有 `structSize` ⇒ **是局部违例**」 | **「局部」这半句成立**（同头的 `XfFatigueCurve` / `XfFatigueConfig` 都有 ⇒ 确实是同头内的漏项）；**但漏项不止它** —— 全仓共 **39 个**缓冲型出参结构体无 `structSize` | 本报告按全量 39 个给清单与分档（§3/§4） |
| 2 | 「`structSize` 双向校验 ⇒ 旧调用方被大声拒绝」 | **对入参成立**（22 篇/ADR-0017 的字面口径）；**对出参，机制是反的** —— 缺 `structSize` ⇒ 内核**无位可查** ⇒ 旧宿主缓冲更小 ⇒ **内核越界写**，宿主**收不到任何错误** | 已在 §5.1 加「口径提醒」，并把两个方向的失效模式分开写 |
| 3 | 「追加字段 ⇒ 旧宿主缓冲少多少字节」 | **不是恒定值**：39 个里 **3 个追加 `int32_t` 不增长**（尾部已有 8 B 填充）⇒ 须**逐个实测**（§4.1） | §4 表逐个给了 `+i32`/`+f64` 两列 |
| 4 | 「`g++ -std=c++20` 实测，别估算」 | 已做；另补：**逐头一个 TU**（全部 68 个头**不能**共存 —— `Linalg/Ordering.h` 与 `Mesh/Renumber.h` 的 `XF_ORDER_*` 枚举撞号 ⇒ 单独 include 会编译失败） | §7.3 脚本按头分 TU |
| 5 | 「独立复核，不要采信同事的取证」 | 已做：同事关于 `XfFatigueResult` **漏打 `structSize`**、**A-nnn 登记缺失**、`sizeof`=64/`alignof`=8/字段偏移、**tests 0 命中**、**`XfFatigue_Life` 仍是桩** —— **五条全部独立复核成立**；但其**体积数字 296/304 B 不成立** | §5.2、§8.2 |
| 6 | 「只许写这一个文件」 | 已遵守；**但** `docs/DEFECTS/evidence/README.md` §5 要求新证据件**必须**在该索引登记一行 ⇒ **本次未登记**（超出可写范围） | §7.9 第 5 条已登记为待办，请负责人补 |

### 8.2 与同事交付物《fatigue_result_struct_design.md》的出入（**独立复核，未采信**）

| # | 同事的说法 | 我的独立实测 | 结论 |
|---|---|---|---|
| 1 | `XfFatigueResult` **没有** `structSize` 首字段（`Fatigue.h:134-145`，10 字段） | **完全一致**（实测首字段 = `int32_t status`） | ✅ **成立** |
| 2 | `sizeof` = **64**、`alignof` = **8**、字段偏移 `status@0 … hotElemId@56` | **逐个一致**（我的 `offsetof` 实测同值） | ✅ **成立** |
| 3 | A-nnn 登记表（末条 A-116）**没有** `XfFatigueResult` 条目 ⇒ 登记缺失 | **成立**（并**扩大**：39 个违例**全部**未登记；全语料从未登记过任何「漏打 `structSize`」） | ✅ **成立** |
| 4 | `XfFatigue_Life` 仍是生成桩 `src/Solver/Fatigue/Stub.cpp`；`tests/` 全域 **0** 命中 | **完全一致**（⚠ rev3 起该入口已真实化 `src/Solver/Fatigue/Fatigue.cpp:743`；原生成桩**已删除** ⇒ 本条**结论已过期**，见 `DOC-LINE-REF-STALE`） | ✅ **成立** |
| 5 | **§3.1.3/§3.1.4 的 `sizeof`：甲 = 296 B，S-1 = 296 B，S-2 = 304 B** | 把同事**自己 §3.1.2（行 369–397）列的 16 个追加字段**逐字构造后实测：**312 B**；S-2（`structSize` 置首）= **320 B** | ❌ **不成立（差 16 B）** |
| 6 | 差 16 B 的成因 | 同事自报 **ΔFL = +14**，而 §3.1.2 的代码块实为 **+16 个字段** ⇒ 差 **2 个字段**；实测「去掉任意 2 个 `double` 追加字段」⇒ **296 B / 304 B** ⇒ **与其数字逐字吻合** | ⇒ 其 296/304 **对应的是少 2 个 double 的字段集**，**与其公布清单不一致** |

⚠ **说明**：上表第 5/6 条**不是**「同事错了」的指责 —— 296/304 **这两个数字本身是可复现的**
（我实测复现了），**问题在于它与同一文档 §3.1.2 的字段清单不自洽**
⇒ 若批 C-2 按 §3.1.2 的清单落地，**实际体积是 312 B / 320 B，比决策依据大 16 B**。
⇒ **我没有替同事改稿**（那份是同事的交付物，本件只提供独立实测与差值归因）。
⚠ **本项对批次的影响是实的**：ABI 条目数与体积是批 C-2 决策依据 ⇒ **建议**负责人
在裁定批 C-2 字段清单时，**以 §3.1.2 的 16 字段清单为准**（实测 312 B），
或明确「甲」的完整字段清单后再复核。

### 8.3 与仓库现状的不一致（**取证发现的、别人没提的**）

| # | 发现 | 证据 |
|---|---|---|
| 1 | `22 篇:55` 承诺「门禁 `tools/deadopts.py` 的**对偶规则会查**」——**该规则在当前仓库里不存在**（`deadopts.py` 只**排除** `structSize`、从不**要求**；`abi.py` 只把它当一条 `FL` 冻结） | §5.4 的 `tools/` 全目录扫描 |
| 2 | 3 个**不透明句柄**（`XfEigen`/`XfOrdering`/`XfPrecond`）以**非 const 指针**作 `[out]`（`T**`→`T*` 迁移的产物）⇒ 它们**不能**用 `structSize`（无字段、尺寸恒为指针宽）⇒ **需要另立一条「句柄槽」纪律**，否则将来**补全类型定义**时会出现**另一种**越界 | `Linalg/Eigen.h:200/274`、`Linalg/Ordering.h:121/194`、`Linalg/Precond.h:254/373`；`XF.h` 的 `XF_VERSION_MINOR 2` 注释 |
| 3 | 全仓 **68 个公共头无法共存于一个 TU**（`Linalg/Ordering.h` 与 `Mesh/Renumber.h` 的 `XF_ORDER_NATURAL`/`XF_ORDER_AMD`/`XF_ORDER_COLAMD`/`XF_ORDER_RCM`/`XF_ORDER_ND` **枚举撞号**）⇒ 任何「全头 include」的探针/聚合工具都会编译失败 | 实测 `g++ -std=c++20` 编译全头 TU ⇒ 5 处 `conflicts with a previous declaration` |

---

## 9. 交付说明

- **本件只新增这一个文件**：`docs/DEFECTS/evidence/result_structsize_audit.md`。
- **未执行**（受 brief 范围限制，**列出待负责人决定**）：
  ① `docs/DEFECTS/evidence/README.md` §5 要求的**索引登记行**；
  ② `docs/BREAKING-CHANGES.md` 的**破坏性变更公告**（补 `structSize` 会移动既有字段偏移）；
  ③ `22 篇 §5.1` 的 **A-nnn 补登**（登记 39 个 / 或按批次分组）；
  ④ `docs/ABI/XF_0.2.0-abi.txt` 的**同批重基线**（若采纳「补 `structSize`」）；
  ⑤ 任何**公共头**改动（`include/**` 属负责人职责，见 `XF.h` 的 `XF_VERSION_MINOR` 注释）。
- **未执行** `git add` / `commit` / `push`（brief 明令）。
