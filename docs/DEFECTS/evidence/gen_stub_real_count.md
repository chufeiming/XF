# 证据件：`gen_stub.py --check` 的「真实实现 N」**构成披露**

> **性质**：*只增行披露 —— 不改口径、不改判据、不改退出码*。本件登记
> `tools/gen_stub.py` 本次增列的构成披露段（`real_composition` /
> `report_real_composition`）的**实测读数**与**复算命令**。
> **基准 commit**：`a66900f`（工作树另含两份他人在飞文件，见 §7 局限性）。
> **对照基线**：`tools/unimplscan.py` @ `a66900f`（该文件正被另一名组员并行修改
> ⇒ **必须钉住基线**，否则差值不可归因）。
> **写面**：`tools/gen_stub.py` + 本件。**未改** `src/**` · `include/**` ·
> `tests/**` · 其他任何 `tools/*.py`。

---

## 0. 一句话事实

`gen_stub.py --check` 打印的「真实实现 N」= **构建成员内的非生成文件所定义的入口数**，
它**含手写桩**（人工写的、恒返回失败哨兵的实现文件）⇒ 只看 N 会以为能力比实际多。

本项**不改动**该数字的定义，只**增列**它的构成：

* **N1** = 手写文件内**字面含** `XF_NOT_IMPLEMENTED` 的入口数 —— **上界**
  （真实实现把哨兵当错误分支 / 分支标签用时也会被计入）；
* **N2** = 手写文件内**整体为桩形态**的入口数 —— = 「真实实现 N 里有多少
  其实是桩」的**真值**。

★ **N1 与 N2 不是同一个数**（口径不同 ⇒ 数必然不同）：N1 只按字面哨兵计，
**会漏掉**指针型（`"NOT_IMPLEMENTED"`）与判定型（`0`）桩 ⇒ ⇒ 差值由
「同计 / 仅 N1 / 仅 N2」三段**逐条**给出（§3）。

---

## 1. 口径定义

### 1.1 既有口径（**一条未动**）

| 名 | 定义 | 位置 |
|---|---|---|
| 真实实现 N | 扫**构建成员**（`src/CMakeLists.txt` 的 SOURCES + GLOB）里的 `.cpp`，**排除含哨兵 `XF_STUB_GENERATED` 的生成物**，取其中定义的 `Xf*` 入口 | `tools/gen_stub.py:529`（`real_implementations`） |
| 桩 M | 公共头有声明、且**不在**上述集合里的入口（生成器本应为其出桩） | `tools/gen_stub.py:1011`（`render_all`） |

⇒ **手写桩文件（非生成物）里的入口被计入「真实实现 N」** —— 这正是本项要披露的构成问题。

### 1.2 新增的桩形态判据（**只用于披露，不参与任何判定**）

| 项 | 判据 |
|---|---|
| 桩形态 | 函数体**只有** `(void)形参;` 抑制语句 + **至多一个**哨兵返回 |
| 哨兵形态 | 与生成器**同源**（`stub_return_for`，`tools/gen_stub.py:909`）：`XfStatus` → `XF_NOT_IMPLEMENTED`；指针返回 → `"NOT_IMPLEMENTED"`；判定型 → `0`；`void` 入口 → **无返回** |
| 判据函数 | `is_pure_stub`（`:639`）· `stub_body_sentinel`（`:628`）· `definitions_with_body`（`:599`）· `stmt_body`（`:582`） |

⚠ **必须逐入口取体，不能按文件判**：真实实现**合法地**返回 `XF_NOT_IMPLEMENTED`
（错误分支 / `case` 标签是常态）⇒ 若按**文件**判「含哨兵 ⇒ 是桩」，整份真实实现
会被误判成桩。★ 正是这条推论把「字面计数」与「真实构成分解」区分成了**两个数**。

⚠ **桩形态判据与生成器产物同源**：`stub_return`（`:923`）已改为委托
`stub_return_for`（`:909`），**输出逐字不变** ⇒ 生成物不变 ⇒ `GEN_VERSION`
仍为 `rev1`（改它会让全部桩文件变旧 ⇒ `--check` 报「桩与头不同步」而假红）。

---

## 2. 改前 / 改后差分

### 2.1 既有两行口径行 —— **逐字未变**（脚本实测 `diff` 判定）

**改前**（`git show a66900f:tools/gen_stub.py`）：

```
gen_stub --check: 公共头 68 个 / 入口 443 个；真实实现 239 个 / 桩 245 个
gen_stub --check: 桩同步问题 0 处；公共头契约缺口 0 处（默认只告警）
```

**改后**（工作树 `tools/gen_stub.py`）：

```
gen_stub --check: 公共头 68 个 / 入口 443 个；真实实现 239 个 / 桩 245 个
gen_stub --check: 桩同步问题 0 处；公共头契约缺口 0 处（默认只告警）
```

⇒ `diff` 判定：**逐字相同** ⇒ 「真实实现 / 桩」两个计数的**定义与读数都没动**。

| 项 | 改前 | 改后 | 判定 |
|---|---|---|---|
| 公共头 / 入口 | 68 / 443 | 68 / 443 | **未变** |
| 真实实现 N | 239 | 239 | **未变** |
| 桩 M | 245 | 245 | **未变** |
| 桩同步问题 | 0 处 | 0 处 | **未变** |
| 公共头契约缺口 | 0 处（默认只告警） | 0 处（默认只告警） | **未变** |
| 退出码 | `rc=0` | `rc=0` | **未变** |
| **新增** | —— | 构成披露 4 行 + 逐入口清单 | **只增不减** |

### 2.2 新增的输出行（**逐字**，`--check` 末段）

```
gen_stub --check: 口径：上一行的「真实实现 N」= 构建成员内**非生成文件**所定义的入口数（**含手写桩**）；「桩 M」= 生成桩文件（哨兵 XF_STUB_GENERATED）所覆盖的入口数
gen_stub --check: 真实实现构成：纯桩形态 0 个（N2）/ 真实现 239 个（N-N2）
gen_stub --check: 手写文件内字面含 XF_NOT_IMPLEMENTED 的入口 42 个（N1）
gen_stub --check: N1/N2 差值构成：同计 0 个；仅 N1（字面含哨兵但整体非桩形态 ⇒ 真实实现，哨兵出现在其分支/标签里）42 个；仅 N2（纯桩形态但哨兵非 XF_NOT_IMPLEMENTED）0 个
```

其后接**逐入口清单**（§3.2 / §3.3）⇒ 共新增 4 行汇总 + N1/N2 个清单行。

---

## 3. 逐入口清单

### 3.1 三个数的定义关系

| 数 | 定义 | 本次实测 |
|---|---|---|
| N | 真实实现总数（既有口径，未动） | **239** |
| N2 | 手写文件内**整体为桩形态**的入口数 | **0** |
| N − N2 | 真实现（构建内定义、且**不是**桩形态） | **239** |
| N1 | 手写文件内**字面含** `XF_NOT_IMPLEMENTED` 的入口数 | **42** |

差值三段：`同计`（既是纯桩形态、又字面含哨兵）+ `仅 N1`（字面含哨兵但**整体不是**
桩形态 ⇒ **真实实现**）+ `仅 N2`（纯桩形态但哨兵**不是** `XF_NOT_IMPLEMENTED`
⇒ 指针型 / 判定型 / void 型桩）= N1 / N2 各自闭合。

### 3.2 N2 清单（纯桩形态入口 —— **「真实实现里其实是桩」的真值**）

```
（空 —— 本次实测 N2 = 0，见 §7 局限性 L1）
```

### 3.3 仅 N1 清单（字面含哨兵、但**整体不是桩形态** ⇒ **真实实现**，不是桩）

```
  [构成] 仅 N1（真实实现，**不是桩**）：XfAnalysis_RunStep ← src/Solver/Analysis/Analysis.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfCoupled_AskFaultReport ← src/Solver/Coupled/CoupledFault.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfEigen_Create ← src/Linalg/Eigen/Eigen.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfEigen_Solve ← src/Linalg/Eigen/Eigen.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFatigueCurve_Ask ← src/Solver/FatigueCurve/FatigueCurve.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFatigueCurve_Register ← src/Solver/FatigueCurve/FatigueCurve.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFatigue_CriticalPlane ← src/Solver/Fatigue/Fatigue.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFatigue_Life ← src/Solver/Fatigue/Fatigue.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFluid_AskResidual ← src/Solver/Fluid/Fluid.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFluid_AskTurbulence ← src/Solver/Fluid/Fluid.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFluid_BuildCells ← src/Solver/Fluid/Fluid.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfFluid_Solve ← src/Solver/Fluid/Fluid.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfHeat_AskEnthalpy ← src/Solver/Heat/Heat.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfHeat_AskTemperature ← src/Solver/Heat/Heat.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfHeat_Step ← src/Solver/Heat/Heat.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfHeat_ViewFactor ← src/Solver/Heat/Heat.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfIter_Solve ← src/Linalg/Iter/Iter.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfIter_SolveKrylov ← src/Linalg/Iter/IterKrylov.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfOrder_Create ← src/Linalg/Ordering/Ordering.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfOrder_EstimateFill ← src/Linalg/Ordering/Ordering.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrec_ApplyRaw ← src/Linalg/Precond/Precond.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrecondRaw_AskVtable ← src/Linalg/Precond/PrecondRaw.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrecond_AskAmgConfig ← src/Linalg/Precond/Precond.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrecond_AskVtable ← src/Linalg/Precond/Precond.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrecond_Create ← src/Linalg/Precond/Precond.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrecond_EstimateMemory ← src/Linalg/Precond/Precond.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfPrecond_Refactor ← src/Linalg/Precond/Precond.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfQuad_Ask ← src/Math/Quadrature/Quadrature.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfQuad_AskCount ← src/Math/Quadrature/Quadrature.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfSolver_AskFaultCtx ← src/Solver/Fault/Fault.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfSolver_AskVerdict ← src/Solver/Fault/Fault.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfSpectral_AskReport ← src/Solver/Spectral/Spectral.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfSpectral_FreqResponse ← src/Solver/Spectral/Spectral.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfSpectral_Solve ← src/Solver/Spectral/Spectral.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfSpectral_TakeMode ← src/Solver/Spectral/Spectral.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfStatus_Severity ← src/Core/Service/Status.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfStatus_Text ← src/Core/Service/Status.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfTransient_ApplyDamping ← src/Solver/Transient/Transient.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfTransient_AskEnergy ← src/Solver/Transient/Transient.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfTransient_AskResidual ← src/Solver/Transient/Transient.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfTransient_NumericalDamping ← src/Solver/Transient/Transient.cpp
  [构成] 仅 N1（真实实现，**不是桩**）：XfTransient_Step ← src/Solver/Transient/Transient.cpp
```

★ 这 42 个**全部是真实实现**：哨兵出现在它们的**错误分支**或
**`case` 标签**里（如 `src/Solver/Heat/Heat.cpp` 的 `st == nullptr` 分支、
`src/Core/Service/Status.cpp` 的 `case XF_NOT_IMPLEMENTED:`）⇒ **不能**据此说
「这些是桩」⇒ ⇒ 这正是**只按字面计数会读错**的地方。

---

## 4. 阳性对照（断言不恒真）

**在临时副本上做**（`%TEMP%/xfgen_copy`：`cp -r` 拷贝 `include/` `src/` `tools/`，
**不入仓库**、**不保留 mtime**、**主树 `src/` 一字未动**）。

注入目标：`src/Math/Value/Value.cpp` —— **手写**（无哨兵）且是**构建成员**
（`Math` 走 `file(GLOB_RECURSE …)`）⇒ 落在「真实实现 N」的基集内。

| 阶段 | 动作 | 真实实现 N | N1 | N2 | rc |
|---|---|---|---|---|---|
| C1 | 注入前（副本基线） | **239** | **42** | **0** | 0 |
| C2 | 注入 1 个**状态码形态**桩（`XfProbe_Status`） | **240**（+1） | **43**（+1） | **1**（+1） | 0 |
| C3 | 再注入其余 3 种形态（指针 / 判定 / void） | **243**（+4） | **43**（+1） | **4**（+4） | 0 |
| C4 | 恢复（从主树拷回原件） | **239** | **42** | **0** | 0 |

C2 的逐字读数：

```
gen_stub --check: 公共头 68 个 / 入口 443 个；真实实现 240 个 / 桩 245 个
gen_stub --check: 桩同步问题 0 处；公共头契约缺口 0 处（默认只告警）
gen_stub --check: 口径：上一行的「真实实现 N」= 构建成员内**非生成文件**所定义的入口数（**含手写桩**）；「桩 M」= 生成桩文件（哨兵 XF_STUB_GENERATED）所覆盖的入口数
gen_stub --check: 真实实现构成：纯桩形态 1 个（N2）/ 真实现 239 个（N-N2）
gen_stub --check: 手写文件内字面含 XF_NOT_IMPLEMENTED 的入口 43 个（N1）
gen_stub --check: N1/N2 差值构成：同计 1 个；仅 N1（字面含哨兵但整体非桩形态 ⇒ 真实实现，哨兵出现在其分支/标签里）42 个；仅 N2（纯桩形态但哨兵非 XF_NOT_IMPLEMENTED）0 个
```

C3 的逐字读数：

```
gen_stub --check: 公共头 68 个 / 入口 443 个；真实实现 243 个 / 桩 245 个
gen_stub --check: 桩同步问题 0 处；公共头契约缺口 0 处（默认只告警）
gen_stub --check: 口径：上一行的「真实实现 N」= 构建成员内**非生成文件**所定义的入口数（**含手写桩**）；「桩 M」= 生成桩文件（哨兵 XF_STUB_GENERATED）所覆盖的入口数
gen_stub --check: 真实实现构成：纯桩形态 4 个（N2）/ 真实现 239 个（N-N2）
gen_stub --check: 手写文件内字面含 XF_NOT_IMPLEMENTED 的入口 43 个（N1）
gen_stub --check: N1/N2 差值构成：同计 1 个；仅 N1（字面含哨兵但整体非桩形态 ⇒ 真实实现，哨兵出现在其分支/标签里）42 个；仅 N2（纯桩形态但哨兵非 XF_NOT_IMPLEMENTED）3 个
```

★ **C3 是本项最重要的一次对照**：注入 4 个桩形态入口后，
**N2 +4 而 N1 只 +1** ⇒ **实证「字面计数」与「真实构成分解」不是同一个数**，
且指针型 / 判定型 / void 型桩**不贡献** N1 —— 若只按字面 `XF_NOT_IMPLEMENTED` 计数，
这 3 个桩会被**整体漏掉**。

C4 恢复后：脚本实测**恢复后输出与注入前输出逐字相同**（`diff -q` 判定）。

### 4.1 复算命令

```bash
# 副本 + 注入 + 读数（脚本：%TEMP%/xfgen_probe.sh · %TEMP%/xfgen_inject.py）
cp -r include src tools "$T/xfgen_copy/"
cd "$T/xfgen_copy" && python3 tools/gen_stub.py --check     # 注入前读数
python3 "$T/xfgen_inject.py" "$T/xfgen_copy" status         # 注入状态码形态
cd "$T/xfgen_copy" && python3 tools/gen_stub.py --check     # 注入后读数（N2 +1）
python3 "$T/xfgen_inject.py" "$T/xfgen_copy" restore        # 恢复
```

---

## 5. 负向对照（**判据未被放宽**：门禁仍会判红）

在另一份临时副本上移走一个**生成桩**文件：

```
  缺失的桩文件 src/Mesh/Quality/Stub.cpp（本应含 6 个入口的桩：XfQuality_Defaults、XfMesh_ElemQuality、XfMesh_QualityStats、XfMesh_QualityHistogram、XfMesh_QualityMask、XfMesh_AskNegativeJacobian）
gen_stub --check: 桩同步问题 7 处；公共头契约缺口 0 处（默认只告警）
```

⇒ `rc=1` 且报「缺失的桩文件」⇒ **G11 的判红能力未被本次改动削弱**；
放回后 `rc=0`。⇒ 本项是**纯披露**。

---

## 6. 与 `tools/unimplscan.py` 的交叉对照（基线 = commit `a66900f`）

### 6.1 三个集合的基数

| 集合 | 定义 | 基数 |
|---|---|---|
| **G** | gen_stub 真实实现（构建成员 · 非生成物 · **不限**返回类型） | **239** |
| **U** | unimplscan 非桩实现（全树 · 非哨兵 · **返回类型白名单**） | **236** |
| **D** | unimplscan 口径的公共头入口声明 | **448** |
| D′ | gen_stub 口径的公共头入口声明 | **443** |

### 6.2 G 与 U 的差值构成（**这才是「同一集合数出两个数」的部分**）

| 项 | 基数 | 逐条构成 |
|---|---|---|
| \|G ∩ U\| | 236 | —— |
| **\|G − U\|** | **3** | `XfCsr_Arena`（返回 `XfArena*`）· `XfCsr_FactorBlock`（返回 `void*`）· `XfStatus_Severity`（返回 `XfSeverity`）⇒ **三者都落在 unimplscan 的返回类型白名单之外**（`void\|int32_t\|int64_t\|double\|const char*\|XfStatus`） |
| **\|U − G\|** | **0** | —— |

### 6.3 大差额的来源：**基集不同**，不是「同一集合数出两个数」

| 可比口径 | 数值 |
|---|---|
| gen_stub 侧 \|G ∩ D\|（构建内非生成文件定义 **且** 在公共头声明） | **203** |
| unimplscan 侧 \|U ∩ D\|（非桩 **且** 在公共头声明） | **203** |
| ⇒ **对齐到同一公共头声明集 D 后的差** | **0** |

而 G = 239 = **203**（公共头非桩）+ **33**（层内接缝 / 公共面之外的入口）
+ **3**（公共头入口、但返回类型在白名单外）。
⇒ ⇒ **「239 vs 203」的大差额来自基集不同（构建内 + 公共头声明集的交集）**，
**不是**同一集合数出两个数 ⇒ ⇒ ⇒ **禁止把两者相减当「差了多少」**。

### 6.4 ⚠ 与负责人派工 brief 的一处**实测分歧**（须登记）

brief 与 `README.md:228` 均称「`unimplscan` 多认 **2 个在飞实现**」。
**在 `a66900f` 上实测为 0 个**：`src/` 下 **78 个 `.cpp` 全部是构建成员**
（显式 SOURCES 74 个 + GLOB 前缀 `Math`），非构建成员 **0 个**
⇒ 量具自检：`in_build("Core/Service/Status.cpp") = True`、
`in_build("NoSuchDir/NoSuch.cpp") = False` ⇒ `in_build` 本身工作正常。
⇒ 归因：原「在飞实现」（`EigenAsym.cpp` / `EigenGeneral.cpp` / `IterKrylov.cpp` /
`PrecondRaw.cpp`）已于 2026-10-23 **接线进构建**（`src/CMakeLists.txt:102/111/126`）
⇒ 两个工具现在都认它们 ⇒ 「多认 2 个」已**过时**。
⚠ 该结论**只对 `a66900f` 成立**；`tools/unimplscan.py` 正在被并行修改 ⇒
若其判据变了，须**重新钉基线**再比。

---

## 7. 局限性

| 编号 | 局限 | 说明 |
|---|---|---|
| **L1** | **本次实测 N2 = 0** | 本树里**已无手写桩文件**：全部 `Stub.cpp` 都带哨兵 `XF_STUB_GENERATED` ⇒ 全是**生成物** ⇒ 「真实实现 N」里**当前不含**桩。⇒ 本项交付的是**披露机制**（+ §4 阳性对照证明机制有效），**不是**「当前有 N 个桩」的结论。★ brief 里点名的 6 个「手写桩样本」（`src/Mesh/{Quality,Topology,Renumber,Repair,Symmetry,Sew}/Stub.cpp`）在 `a66900f` 上**全部已是生成物** ⇒ 该前提**已过时**。 |
| **L2** | 在飞文件导致的计数漂移 | 全部读数取自**含在途改动**的工作树（取数当时主树含两份他人在飞文件：`src/Core/Service/Mem.cpp`（已改）与 `tests/Unit/Core/TestMemSized.cpp`（未跟踪））。⇒ **两者已被负责人集成后复跑，读数逐字相同**（239 / 245 / N1=42 / N2=0）⇒ ⇒ 在飞文件**未影响**本件的计数。⚠ 但 `tools/unimplscan.py` 已被并行组员改动 ⇒ 本件的交叉对照**只对 `a66900f` 基线成立**。 |
| **L3** | 桩形态判据的**假阳性**边界 | 判据是「函数体与生成器产物形态一致」。若某个**真实实现**恰好只由 `(void)形参;` + 一个哨兵返回构成（如恒返回 `0` 的判定型入口），会被判成桩。**当前实测无此情形**（N2 = 0），但该边界**存在** ⇒ 判据只用于披露、不参与判定，故误判**不致红**。 |
| **L4** | 桩形态判据的**假阴性**边界 | 若手写桩写了**生成器不会写的形态**（如 `return XF_NOT_IMPLEMENTED;` 但**额外写了日志**），则**不算**纯桩形态 ⇒ 会被计入 N1 的「仅 N1」段 ⇒ **偏保守**（宁可说它不是桩）。 |
| **L5** | 只覆盖 `--check` | `--report` 档**未**增列构成披露（本次范围限定在门禁档）。 |
| **L6** | 清单长度 | 「仅 N1」清单随真实实现数量线性增长（当前 42 行）⇒ 未来可能变长；**未做截断**（截断会掩盖构成）。 |

---

## 7.1 ⚠ 本次改动造成的**行号漂移**（副作用 · 须由负责人一并订正）

本次在 `tools/gen_stub.py` 内**净增 172 行**（文件 1031 → 1203 行）⇒ **该文件的行号
整体下移** ⇒ 仓内**既有**的 `gen_stub.py:NNN` 引用随之失效。
⚠ **本项不修**：README.md / D-10 台账 / queue.json **均不在本项写面**内。

下表由**内容逐字比对**算出（取 HEAD `a66900f` 该行的**逐字内容**，在工作树里找
**同一内容**的行号）⇒ **可直接照抄订正**：

| 引用位置 | 旧 | 新 | 该行内容（HEAD 版） |
|---|---|---|---|
| `README.md:233` | `526-543` | **`529-546`** | `real_implementations()` |
| `docs/BACKLOG/queue.json:7417` | `526` | **`529`** | 同上 |
| `docs/DEFECTS/D-10-dense-rulings.md:4607` · `:4613` · `:4697` | `526` | **`529`** | 同上 |
| `docs/DEFECTS/D-10-dense-rulings.md:4607` | `543` | **`546`** | `return real` |
| `docs/DEFECTS/D-10-dense-rulings.md:4607` | `77-83` | **`80-86`** | 头 → 桩目录映射 |
| `docs/DEFECTS/D-10-dense-rulings.md:3873` · `:3882` | `609` | **`770`** | `inc_path = ...` |
| `docs/DEFECTS/D-10-dense-rulings.md:3873` · `:3882` · `solver_header_fanout_plan.md:17` · `:292` | `682` | **`843`** | 桩正文的 include 行 |
| `docs/DEFECTS/D-10-dense-rulings.md:3873` · `:3882` | `82` | **`85`** | `def module_dir(h)` |
| `docs/DEFECTS/D-10-dense-rulings.md:4607` · `:4631` | `482-517` | **`485-520`** | `built_sources()` |
| `docs/DEFECTS/D-10-dense-rulings.md:4607` · `:4631` | `824-838` | **`994-1008`** | `target_path()` / `writable()` |
| `docs/DEFECTS/evidence/fatigue_family_wiring.md:539` | `482` / `516` | **`485`** / **`519`** | `built_sources()` |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:258` | `50` | **`53`** | `GEN_MARK` |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:246` | `55` | **`58`** | `BuildManifestError` 文档 |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:246` | `498` | **`501`** | `cm = root / "src" / "CMakeLists.txt"` |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:246` | `502` | **`505`** | `raise BuildManifestError(...)` |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:265` | `683` | **`844`** | `a('#include "XF/Core/Diag.h"')` |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:392` | `408` | **`411`** | `by_value_opaque()` 文档 |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:393` | `483` | **`486`** | `built_sources()` 文档 |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:396` | `520` | **`523`** | `in_build()` 文档 |
| `docs/DEFECTS/evidence/gate_tool_path_dependency.md:399` · `:400` | `829` | **`999`** | `writable()` 文档 |
| `docs/DEFECTS/evidence/solver_fanout_compat_header.md:140` · `:281` | `863` | **`1033`** | `if not stubs:` |
| `docs/DEFECTS/evidence/solver_header_fanout_plan.md:293` | `825` | **`995`** | `target_path()` 返回 |
| `docs/DEFECTS/evidence/l8_ctx_source_design.md:132` · `:543` | `925` | **`1095`** | `changed, stale = 0, []` |
| `docs/DEFECTS/evidence/l8_ctx_source_design.md:132` · `:543` | `8` | **8（未变）** | 盒式头「职责」行 |

⚠ **既存漂移（与本次改动无关）**：`docs/DEFECTS/evidence/hdr_line_ref_audit.md:437`
引用的 `gen_stub.py:1099` 在 **HEAD `a66900f` 上就已越界**（该文件仅 1031 行）⇒
**既存缺陷**，请一并登记。

---

## 8. 复算命令（全部实测）

```bash
# 门禁（常规档，**不加 --strict** —— 那是诊断档，按设计 rc=1）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/gen_stub.py --check"     # rc=0
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/lint.py --root ."        # rc=0 · 0 处
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/plancheck.py --root ."   # rc=0 · 0 处

# 改前对照（取 HEAD 的旧版工具跑同一棵主树）
git show a66900f:tools/gen_stub.py > "$T/gen_stub_HEAD.py"
python3 "$T/gen_stub_HEAD.py" --check        # 同样的 239 / 245，无构成披露行

# 交叉对照（基线钉在 a66900f 的 unimplscan）
git show a66900f:tools/unimplscan.py > "$T/unimplscan_HEAD.py"
python3 "$T/unimplscan.py" --root .          # 公共头入口 448 / 非桩实现覆盖 203 / 仅桩 245
```

### 8.1 门禁实测读数

| 门禁 | rc | 末行 |
|---|---|---|
| `gen_stub.py --check` | **0** | `桩同步问题 0 处；公共头契约缺口 0 处（默认只告警）` |
| `lint.py --root .` | **0** | `lint: 扫描 247 文件，发现 0 处` |
| `plancheck.py --root .` | **0** | `plancheck: 扫描 208 文件，发现 0 处` |
| `xref_anchor.py --root .` | **0** | `xref_anchor: 一致（只登记不判红档 · 判红集合 = ∅）` · **本证据件未出现在其输出里** |

⚠ **扫描文件数会漂移**（247 / 208 含**并行组员在途文件**）⇒ **以实测为准**，
复算命令见上。

---

## 9. 结论

1. 「真实实现 N」的定义**未动**（239），读数**未变**，退出码语义**未变**（rc=0）——
   本项是**纯披露**。
2. 「真实实现 N」里**含手写桩**这一事实，现在**每次跑 `--check` 都看得见**
   （口径行 + N1/N2/三段差值 + 逐入口清单）。
3. **N1 ≠ N2** 已由**阳性对照 C3 实证**：注入 4 个桩形态入口后 N2 +4 而 N1 只 +1
   ⇒ 「字面计数」漏掉指针型 / 判定型 / void 型桩 ⇒ 「字面计数」**不能**当
   「真实实现里有多少其实是桩」的答案。
4. 本树当前 **N2 = 0** ⇒ 「真实实现 239」里**当前不含**手写桩；
   brief 点名的 6 个手写桩样本在 `a66900f` 上**已全部是生成物**（前提已过时）。
5. 与 `unimplscan` 的差值已**逐条归因**：\|G − U\| = 3（返回类型白名单外）、
   \|U − G\| = **0**（实测；brief 说的「多认 2 个在飞实现」在 `a66900f` 上已过时）、
   对齐到同一公共头声明集 D 后 **203 = 203** ⇒ **大差额来自基集不同**。
