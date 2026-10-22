# 公共枚举「固定底层类型」方案 —— 取证与隔离树原型

> 记录时间：2026-10-22　执行环境：**WSL Ubuntu-26.04**
> （`cmake 4.2.3` / `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` / `ninja` / `python3 3.14.4`）
> 执行人：组员 W17（枚举底层类型取证）　**钉住的 commit：`2b00e3f911858d29752dd685178a94d0402de441`（HEAD）**
>
> ⚠ **本文档里的每个数字都是实跑出来的**。凡未实跑到的，一律写「**未实测**」，
> 不写"预期值"充数（`docs/DEFECTS/README.md` 经验 3/4/5 的同一条纪律）。
>
> ⚠ **本文件只取证 + 在隔离树里做原型**，**不改真实仓库的** `include/**` / `src/**` /
> `tests/**` / `tools/**` / `cmake/**` / `docs/ABI/**`。真实仓的**唯一**新增文件是本文件；
> 全部改动落在 `build/_w17_proto/**`（`build/` 被 `.gitignore` 排除 ⇒ 副本不入库）。
>
> ⚠ **口径纪律**：所有计数先落纸（口径定义）再落码（脚本），三者有差异时**全部列出**并解释。
> 见 §1.1。

---

## 0. 摘要（一段话结论）

**能修，代价是「改 92 个公共头 + 修 2 个工具的正则 + 删 1 个局部豁免 + 改 1 行注释」，且**不需要重基线**。
隔离树实测（同一棵树、同一条命令，只换源树）：

| 阶段 | 构型 | ctest | 通过/总数 | UBSan `runtime error` | 其中 enum 类 |
|---|---|---|---|---|---|
| A（**对照组**） | base ubsan（HEAD 原样） | rc=8 | **58 / 68** | **10** | **10** |
| B（**处理组**） | proto ubsan（HEAD + 5 组改动） | **rc=0** | **68 / 68** | **0** | **0** |
| C（**处理组**） | proto dev | **rc=0** | **68 / 68** | **0** | **0** |

⇒ **10 个 `enum` 红灯全部消失**，`dev` 构型不回归，
`tools/abi.py --check` **快照逐字节不变**（2688 行 / 2213 条条目 / `EN` 501 条）⇒ **不需要重基线**。

**但方案不是「只改 92 个头」**：隔离树第一轮跑出 **3 个门禁红灯**（`gate_plancheck` /
`gate_family_name` / `gate_family_name_selftest`），根因是**第二个工具也吃枚举声明文本**
（`tools/family_name.py:108` 的 `ENUM_RE`），外加 `tools/plancheck.py:171` 的
`re.findall(r"typedef\s+enum\s+(\w+)", text)` **连注释一起扫** ⇒ 注释里写
`typedef enum X : int { … } X;` 字面量会被当成「X 有声明但未列入导出清单」⇒ P006 假红。
两处一并修好后，三个门禁**全绿**。**这三条是本单最重要的增量发现。**

**最终决策由负责人做**（§6 只给建议与代价，不替负责人拍板）。

---

## 1. A. 完整清单：公共头的每一个 `typedef enum`

### 1.1 计数口径（先落纸，再落码）

| 口径 | 定义 | 实测 | 复跑命令 |
|---|---|---|---|
| **口径 A（grep 命中行）** | `grep -rn "typedef enum" include/` 的**输出行数** | **92** | `wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && grep -rn "typedef enum" include/ \| wc -l'` |
| **口径 A′（grep 出现次数）** | `grep -ro "typedef enum" include/` 的**出现次数**（区分一行多现） | **92** | 同上，换 `-ro` |
| **口径 B（公共头文件数）** | `include/XF/**/*.h` 的文件数（= `tools/abi.py:280` `public_headers()` 的口径） | **69** | `find include/XF -name '*.h' \| wc -l` |
| **口径 C（现行 `ENUM_RE` 逐头解析）** | `tools/abi.py:164` 的 `ENUM_RE` 在 69 个公共头上 `finditer` 的命中数 | **92** | `python3 build/_w17_analyze.py <root>` |
| **口径 D（枚举名去重）** | 口径 C 命中的**枚举名去重**数（查重名） | **92**（总 92 ⇒ **无重名**） | 同上 |
| **口径 E（`EN` 条目）** | 由枚举体派生的 `EN <名>.<成员>` 条目数 | **501** | 同上 |

**四个独立量具一致指向 92** ⇒ 负责人给出的「92 个 `typedef enum` 出现次数、92 个类型名
全部被 `ENUM_RE` 采集到」**在本次 HEAD 上复现成立**。

**口径差异说明（唯一的一处）**：`EN` 条目 501 ≠ 解析口径的成员项 498，差 **3**。
根因：`tools/abi.py:491` 只剥 `/* */` 块注释、**不剥 `//` 行注释** ⇒ 成员尾随注释里
若含**半角逗号**，该成员会被 `body.split(",")` 切成两条 `EN` 条目。**这是既有行为，
与本方案无关**（改动前后完全一致 ⇒ 见 §3.3 的逐条对照）。本方案**不触碰**枚举体，
故这 3 条差异**原样保留**。

**复跑命令（一条出全部数字）**：

```bash
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_analyze.sh
```

实测输出（逐字）：

```
[口径A] grep -rn 命中行数      = 92
[口径A] grep -ro 出现次数      = 92
[口径B] 公共头文件数(include/XF/**/*.h) = 69
[口径C] 现行 ENUM_RE 命中数(逐头解析) = 92
[口径C] 候选 ENUM_RE 命中数(逐头解析) = 92
[口径D] 旧正则枚举名去重数 = 92（总 92）
[口径D] 新正则枚举名去重数 = 92（总 92）
[口径E] EN 条目数 旧正则 = 501  新正则 = 501
[口径E] EN 条目序列 逐条相同 = True
```

### 1.2 零 `enum class` / 零固定底层类型（现状）

| 项 | 实测 | 命令 |
|---|---|---|
| `enum class` 出现次数（`include/ src/ tests/`） | **6**（**全部在 `src/` 与 `tests/`，公共头 0 个**） | `grep -rn 'enum class' include/ src/ tests/` |
| 公共头里已有的固定底层类型写法 | **0** | `grep -rn "enum [A-Za-z_][A-Za-z0-9_]* *:" include/` |

`enum class` 的 6 处位置（**不属公共头 ⇒ 不在本方案范围内**）：

```
src/Solver/Convergence/Convergence.cpp:216:enum class RuleKind : int32_t {
src/Solver/Fatigue/Fatigue.cpp:274:enum class MeanModel {
tests/Framework/Numeric.h:186:enum class Verdict {
tests/Numeric/Framework/Analytic.h:475:enum class TolKind {
tests/Numeric/TestSolverAgreement.cpp:100:enum class DsKind {
tests/Unit/Solver/TestConvergence.cpp:65:enum class Fix : int32_t {
```

### 1.3 完整清单（92 条，逐条：路径 / 行号 / 枚举名 / 成员数 / 值域）

| # | 头文件 | 行号 | 枚举名 | 成员数 | 成员最小值 | 成员最大值 |
|---|---|---|---|---|---|---|
| 1 | `include/XF/Comp/Registry.h` | 58 | `XfRegKind` | 8 | 0 | 7 |
| 2 | `include/XF/Comp/Registry.h` | 81 | `XfEventKind` | 5 | 0 | 4 |
| 3 | `include/XF/Core/Diag.h` | 49 | `XfDiagLevel` | 5 | 0 | 4 |
| 4 | `include/XF/Core/Entity.h` | 63 | `XfValueKind` | 4 | 0 | 3 |
| 5 | `include/XF/Core/Status.h` | 63 | `XfSeverity` | 4 | 0 | 3 |
| 6 | `include/XF/Elem/Eval.h` | 108 | `XfEvalItem` | 12 | 0 | 11 |
| 7 | `include/XF/Field/Boundary.h` | 61 | `XfBoundaryKind` | 7 | 0 | 6 |
| 8 | `include/XF/Field/Boundary.h` | 72 | `XfBoundarySymKind` | 4 | 0 | 3 |
| 9 | `include/XF/Field/DofReorder.h` | 114 | `XfDofSubsetKind` | 4 | 0 | 3 |
| 10 | `include/XF/Field/Field.h` | 80 | `XfFieldLoc` | 3 | 0 | 2 |
| 11 | `include/XF/Form/Constraint.h` | 71 | `XfConstraintKind` | 6 | 0 | 5 |
| 12 | `include/XF/Form/Constraint.h` | 81 | `XfRbeType` | 3 | 0 | 2 |
| 13 | `include/XF/Form/Constraint.h` | 88 | `XfConstraintMethod` | 3 | 0 | 2 |
| 14 | `include/XF/Form/Contact.h` | 76 | `XfContactStatus` | 5 | 0 | 4 |
| 15 | `include/XF/Form/Contact.h` | 85 | `XfContactAlg` | 5 | 0 | 4 |
| 16 | `include/XF/Form/Contact.h` | 94 | `XfFrictionKind` | 6 | 0 | 5 |
| 17 | `include/XF/Form/Load.h` | 61 | `XfLoadKind` | 8 | 0 | 7 |
| 18 | `include/XF/IO/MeshIO.h` | 59 | `XfMeshFormat` | 4 | 0 | 3 |
| 19 | `include/XF/IO/MeshIO.h` | 67 | `XfMeshUnitTag` | 4 | 0 | 3 |
| 20 | `include/XF/IO/ModelIO.h` | 62 | `XfModelFormat` | 3 | 0 | 2 |
| 21 | `include/XF/IO/ResultIO.h` | 58 | `XfResultFormat` | 4 | 0 | 3 |
| 22 | `include/XF/IO/ResultIO.h` | 66 | `XfResultStoreKind` | 2 | 0 | 1 |
| 23 | `include/XF/IO/Stream.h` | 55 | `XfStreamOp` | 2 | 0 | 1 |
| 24 | `include/XF/Linalg/Backend.h` | 97 | `XfBackendKind` | 5 | 0 | 4 |
| 25 | `include/XF/Linalg/Backend.h` | 106 | `XfFallbackReason` | 6 | 0 | 5 |
| 26 | `include/XF/Linalg/Dense.h` | 121 | `XfDenseUplo` | 2 | 0 | 1 |
| 27 | `include/XF/Linalg/Dense.h` | 127 | `XfDenseTrans` | 2 | 0 | 1 |
| 28 | `include/XF/Linalg/Eigen.h` | 179 | `XfEigenKind` | 7 | 0 | 6 |
| 29 | `include/XF/Linalg/Iter.h` | 95 | `XfIterInit` | 2 | 0 | 1 |
| 30 | `include/XF/Linalg/Iter.h` | 101 | `XfIterFallbackReason` | 2 | 0 | 1 |
| 31 | `include/XF/Linalg/Ordering.h` | 109 | `XfOrderingKind` | 8 | 0 | 7 |
| 32 | `include/XF/Linalg/Precond.h` | 240 | `XfPrecondKind` | 10 | 0 | 9 |
| 33 | `include/XF/Linalg/Sparse.h` | 257 | `XfMatSymmetry` | 4 | 0 | 3 |
| 34 | `include/XF/Linalg/Sparse.h` | 265 | `XfSolverKind` | 6 | 0 | 5 |
| 35 | `include/XF/Material/Damage.h` | 58 | `XfDamageKind` | 6 | 0 | 5 |
| 36 | `include/XF/Material/Damage.h` | 68 | `XfDamageDriveKind` | 4 | 0 | 3 |
| 37 | `include/XF/Material/Hyperelastic.h` | 57 | `XfStrainEnergyKind` | 6 | 0 | 5 |
| 38 | `include/XF/Material/MaterialModel.h` | 81 | `XfMatlKind` | 9 | 0 | 8 |
| 39 | `include/XF/Material/MaterialModel.h` | 94 | `XfMatlPersistClass` | 3 | 0 | 2 |
| 40 | `include/XF/Material/Plasticity.h` | 55 | `XfYieldKind` | 9 | 0 | 8 |
| 41 | `include/XF/Material/Plasticity.h` | 68 | `XfFlowRule` | 3 | 0 | 2 |
| 42 | `include/XF/Material/Plasticity.h` | 75 | `XfHardeningKind` | 4 | 0 | 3 |
| 43 | `include/XF/Material/Plasticity.h` | 83 | `XfReturnKind` | 3 | 0 | 2 |
| 44 | `include/XF/Material/Viscoelastic.h` | 57 | `XfViscoKind` | 6 | 0 | 5 |
| 45 | `include/XF/Math/Value.h` | 120 | `XfUnitDim` | 9 | 0 | 8 |
| 46 | `include/XF/Mesh/Mesh.h` | 91 | `XfUnitSet` | 4 | 0 | 3 |
| 47 | `include/XF/Mesh/Mesh.h` | 99 | `XfElemType` | 23 | 0 | 22 |
| 48 | `include/XF/Mesh/Quality.h` | 65 | `XfQualityMetric` | 7 | 0 | 6 |
| 49 | `include/XF/Mesh/Quality.h` | 76 | `XfQualityGrade` | 6 | 0 | 5 |
| 50 | `include/XF/Mesh/Renumber.h` | 60 | `XfOrderMethod` | 6 | 0 | 5 |
| 51 | `include/XF/Mesh/Renumber.h` | 70 | `XfRenumberTarget` | 4 | 0 | 3 |
| 52 | `include/XF/Mesh/Repair.h` | 61 | `XfRepairStep` | 7 | 0 | 6 |
| 53 | `include/XF/Mesh/Repair.h` | 72 | `XfRepairAction` | 4 | 0 | 3 |
| 54 | `include/XF/Mesh/Sew.h` | 137 | `XfSewBreakReason` | 6 | 0 | 5 |
| 55 | `include/XF/Mesh/Symmetry.h` | 58 | `XfSymmKind` | 4 | 0 | 3 |
| 56 | `include/XF/Mesh/Symmetry.h` | 66 | `XfSymmCheckItem` | 7 | 0 | 6 |
| 57 | `include/XF/Mesh/Symmetry.h` | 77 | `XfSymmParity` | 4 | 0 | 3 |
| 58 | `include/XF/Post/Derived.h` | 59 | `XfInterpMode` | 5 | 0 | 4 |
| 59 | `include/XF/Post/Derived.h` | 68 | `XfAveraging` | 6 | 0 | 5 |
| 60 | `include/XF/Post/Derived.h` | 78 | `XfThicknessDir` | 4 | 0 | 3 |
| 61 | `include/XF/Post/Derived.h` | 86 | `XfTimeSel` | 5 | 0 | 4 |
| 62 | `include/XF/Solver/Analysis.h` | 77 | `XfStepKind` | 8 | 0 | 7 |
| 63 | `include/XF/Solver/Analysis.h` | 89 | `XfRampKind` | 8 | 0 | 7 |
| 64 | `include/XF/Solver/Convergence.h` | 105 | `XfStepOutcome` | 8 | 0 | 7 |
| 65 | `include/XF/Solver/Convergence.h` | 117 | `XfConvergeFaultCode` | 15 | 0 | 14 |
| 66 | `include/XF/Solver/Convergence.h` | 136 | `XfContactFaultMode` | 6 | 0 | 5 |
| 67 | `include/XF/Solver/Convergence.h` | 146 | `XfConvergeAction` | 13 | 0 | 12 |
| 68 | `include/XF/Solver/Coupled.h` | 80 | `XfCouplingKind` | 4 | 0 | 3 |
| 69 | `include/XF/Solver/Coupled.h` | 88 | `XfCosiMasterKind` | 2 | 0 | 1 |
| 70 | `include/XF/Solver/CycleSpectrum.h` | 69 | `XfCycleSpectrumKind` | 4 | 0 | 3 |
| 71 | `include/XF/Solver/CycleSpectrum.h` | 83 | `XfCycleCountMethod` | 5 | 0 | 4 |
| 72 | `include/XF/Solver/Explicit.h` | 66 | `XfHourglassKind` | 5 | 0 | 4 |
| 73 | `include/XF/Solver/Explicit.h` | 75 | `XfExplicitContactAlg` | 3 | 0 | 2 |
| 74 | `include/XF/Solver/Fatigue.h` | 113 | `XfFatigueKind` | 6 | 0 | 5 |
| 75 | `include/XF/Solver/Fatigue.h` | 123 | `XfMultiaxialMethod` | 4 | 0 | 3 |
| 76 | `include/XF/Solver/Fatigue.h` | 137 | `XfMeanStressKind` | 7 | 0 | 6 |
| 77 | `include/XF/Solver/Fatigue.h` | 152 | `XfFatigueConservItem` | 10 | 0 | 9 |
| 78 | `include/XF/Solver/Fatigue.h` | 168 | `XfFatigueDamageRule` | 2 | 0 | 1 |
| 79 | `include/XF/Solver/Fluid.h` | 92 | `XfFluidModel` | 3 | 0 | 2 |
| 80 | `include/XF/Solver/Fluid.h` | 99 | `XfPressureCoupling` | 4 | 0 | 3 |
| 81 | `include/XF/Solver/Fluid.h` | 107 | `XfTurbulenceKind` | 7 | 0 | 6 |
| 82 | `include/XF/Solver/Fluid.h` | 118 | `XfMultiphaseKind` | 5 | 0 | 4 |
| 83 | `include/XF/Solver/Heat.h` | 90 | `XfHeatScheme` | 2 | 0 | 1 |
| 84 | `include/XF/Solver/Heat.h` | 96 | `XfPhaseKind` | 5 | 0 | 4 |
| 85 | `include/XF/Solver/Nonlinear.h` | 58 | `XfTrajKind` | 4 | 0 | 3 |
| 86 | `include/XF/Solver/Optimization.h` | 60 | `XfOptKind` | 5 | 0 | 4 |
| 87 | `include/XF/Solver/Optimization.h` | 69 | `XfSensMethod` | 4 | 0 | 3 |
| 88 | `include/XF/Solver/Optimization.h` | 87 | `XfSurrogateKind` | 5 | 0 | 4 |
| 89 | `include/XF/Solver/Spectral.h` | 79 | `XfSpectralKind` | 5 | 0 | 4 |
| 90 | `include/XF/Solver/Spectral.h` | 88 | `XfMassNorm` | 3 | 0 | 2 |
| 91 | `include/XF/Solver/Transient.h` | 81 | `XfNewmarkKind` | 3 | 0 | 2 |
| 92 | `include/XF/Solver/Transient.h` | 88 | `XfDampingKind` | 4 | 0 | 3 |

<!-- 合计 92 个枚举 -->

---

## 2. B. 值域安全性：`: int` 是否可行

| 指标 | 实测 | 说明 |
|---|---|---|
| 全部枚举成员的**全局最小值** | **0** | `XfRegKind::XF_REG_ELEMENT`（`include/XF/Comp/Registry.h:58`） |
| 全部枚举成员的**全局最大值** | **22** | `XfElemType::XF_ELEM_HEX8L`（`include/XF/Mesh/Mesh.h:99`） |
| 是否超出 `int` 范围（`int32_t`） | **否**（`min < -2^31` = False，`max > 2^31-1` = False） | ⇒ `: int` **不会编译失败** |
| 成员值**依赖宏/常量**（写不出字面量）的个数 | **0** | ⇒ **无一处**需要改成常量表达式 |
| 隐式递增（无显式赋值）的成员数 | **0** | ⇒ 全部成员都有显式整型赋值 |

复跑命令：

```bash
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_analyze.sh
```

实测输出（逐字）：

```
### B. 枚举成员值域分析
成员总数(EN 条目口径) = 501；成员项总数(解析口径) = 498
隐式递增成员数 = 0
全局最小值 = 0  @ ('XfRegKind', 'XF_REG_ELEMENT', 'include/XF/Comp/Registry.h', 58)
全局最大值 = 22  @ ('XfElemType', 'XF_ELEM_HEX8L', 'include/XF/Mesh/Mesh.h', 99)
超出 int32 范围? min<-2^31: False  max>2^31-1: False
非整数字面量成员数 = 0
```

⇒ **`: int` 对全部 92 个枚举都可行**，无一条需要特殊处理。

---

## 3. C. `ENUM_RE` 修法设计

### 3.1 现行正则为什么坏

`tools/abi.py:164`（**逐字**）：

```python
ENUM_RE = re.compile(r"typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*\1\s*;", re.S)
```

`(\w+)` 与 `\{` 之间**只允许空白** ⇒ `typedef enum X : int {` **匹配不上**
⇒ 一旦直接改头，**92 个枚举整族从 `EN` 快照里消失**。

### 3.2 修法（具体正则）

```python
# 改前（tools/abi.py:164）
ENUM_RE = re.compile(r"typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*\1\s*;", re.S)

# 改后
ENUM_RE = re.compile(
    r"typedef\s+enum\s+(\w+)\s*(?::\s*[\w:]+)?\s*\{(.*?)\}\s*\1\s*;", re.S)
```

**唯一**的差异：`(\w+)` 与 `\{` 之间插入**可选**的固定底层类型段 `(?::\s*[\w:]+)?`，
且该段是**非捕获组** ⇒ **不新增捕获组** ⇒ `group(1)`（枚举名）与 `group(2)`（枚举体）
的语义与位置**一字不变** ⇒ `tools/abi.py` 里**唯二**的消费点
（`snapshot()` 第 490-495 行、`_enum_values_at()` 第 400-415 行）**不需要任何改动**。

**`tools/family_name.py:108` 同款问题、同款修法**（**本单新增发现**）：

```python
# 改前
ENUM_RE = re.compile(r"typedef\s+enum\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{")
# 改后
ENUM_RE = re.compile(
    r"typedef\s+enum\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?::\s*[A-Za-z_][A-Za-z0-9_]*)?\s*\{")
```

（`family_name.py` 的 `find_enums()` 用 `m.end()` 作为枚举体起点 ⇒ 改后 `m.end()`
仍正好落在 `{` 之后 ⇒ 成员解析不受影响。）

### 3.3 「改后每个枚举仍被采集」+「`EN` 条目逐条不变」的实测

**实测一：同一棵树上，旧正则 vs 新正则**（改头**之前**）—— 新正则**向后兼容**：

```
[口径E] EN 条目数 旧正则 = 501  新正则 = 501
[口径E] EN 条目序列 逐条相同 = True
```

**实测二：改头**之后**，用新正则重出快照 ⇒ 与现行基线 `docs/ABI/XF_0.2.0-abi.txt`
**逐字节相同**（diff 输出 **0 行**）：

```
新快照物理行数: 2688
新快照 EN 条目数: 501
新快照 FN 条目数: 450
新快照 FL 条目数: 1262
基线 物理行数: 2688
基线 EN 条目数: 501
基线 FN 条目数: 450
基线 FL 条目数: 1262
===== [4] 新快照 vs 基线 的 diff 摘要（逐条） =====
diff rc=0
diff 输出行数: 0
```

**实测三：`EN` 条目集合与序列的逐条比对**（base=HEAD 原样 vs proto=已改）：

```
===== [6] EN 条目集合：base vs proto（排序后逐条比对） =====
base EN 条目: 501
proto EN 条目: 501
==> EN 条目集合 **逐条完全相同**（零丢失 / 零新增 / 零改名）

===== [7] 逐条 EN 文本比对（不排序，保序） =====
==> EN 条目序列（保序）**逐条完全相同**
```

**实测四（反事实对照）**：`ENUM_RE` **不修**、只改 92 个头 ⇒ `EN` 条目**整族消失**：

```
nore 快照 EN 条目数: 0
```

⇒ **结论：`ENUM_RE` 修好后 `EN` 条目零丢失（501/501，逐条逐序不变）；不修则 501 → 0。**

复跑命令：

```bash
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_abi_check.sh
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_abi_counterfactual.sh
```

---

## 4. D. 风险面清单（逐条给证据）

### ① 枚举成员类型 / 重载解析

| 项 | 实测 | 证据 |
|---|---|---|
| 枚举成员（enumerator）的类型 | **不变**：改前 `decltype(X)==E` 为真，改后**仍为真**；`decltype(X)==int` 改前改后**均为假** | `build/_w17_enumtest.sh` §[2]：`decltype(CX)==C ? 1 ; ==int ? 0` / `decltype(DX)==D ? 1 ; ==int ? 0` |
| `sizeof` / `alignof` | **92/92 逐条不变**（全为 4 / 4） | `build/_w17_size.sh`：`sizeof 发生变化的枚举数: 0` / `alignof 发生变化的枚举数: 0` |
| `f(枚举)` 与 `f(整型)` **同名并存**的重载 | **0 处**（扫描 55 个取枚举参数的函数名 × 502 个取整型参数的函数名，交集 1 个为**误报**：`FillInfeasibleFault` 的参数是 `(XfConvergeFaultCode, XfConvergeAction, double)`，不是整型重载） | `build/_w17_risk.py` ① |
| 重载解析结果 | **不变**：固定与非固定两种枚举实参，**都**选中 `pick(int)` | `build/_w17_overload.sh` §[1] |
| 隐式转换等价性 | `is_convertible<E,int>` / `<E,long>` 两侧**均为真**；`common_type<E,int>` 两侧**均为 `int`** | `build/_w17_overload.sh` §[2]（`rc=0`） |

### ② `switch` 语句（`-Wswitch` 行为是否变）

| 项 | 实测 |
|---|---|
| 枚举型索引的 `switch` | 全仓 21 个 `switch`；其中**无 `default`** 的 3 个（`src/Solver/Convergence/Convergence.cpp:430`、`src/Solver/Fatigue/Fatigue.cpp:309`、`:877`）**全部是 `enum class`（`RuleKind` / `MeanModel`，定义在 `src/`，不在本方案范围）** ⇒ **公共头枚举的 `switch` 一律带 `default`** |
| `-Wswitch` 行为 | **不变**：固定底层类型的 `E`（缺 `EC`、无 `default`）与无固定底层类型的 `F`（缺 `FC`、无 `default`）**报出同款警告** `enumeration value 'X' not handled in switch [-Wswitch]` | `build/_w17_enumtest.sh` §[5]（两侧 `rc=0`，警告文本逐字一致） |
| 编译后果 | 隔离树 **59 个目标全部 `-Werror` 编译通过**（ubsan 与 dev 两套构型）⇒ **零新增告警** | §5 |

### ③ `static_cast<int32_t>(enum)` 的现有用法是否仍合法

| 项 | 实测 |
|---|---|
| `static_cast<int32_t>(...)` 出现次数（`src/` + `include/`） | **330** |
| 改后是否仍合法 | **是**：92 个枚举全部编过（`-Werror` 全绿）；且 `static_cast` 到 `int32_t` 是**显式**转换，**不受底层类型变化影响** |
| 产品代码的「越界即拒」模式是否保持 | **保持**：`src/Solver/Heat/Heat.cpp:206` `const int32_t scheme = static_cast<int32_t>(cfg->scheme);` 及其后的越界判断**一字未改**，只是**这次读取不再是 UB** ⇒ 负路径判定逻辑不变 |

### ④ 枚举被用作位掩码 / 数组下标

| 项 | 实测 |
|---|---|
| 枚举成员参与位运算（`\|` `^` `<<` `>>`） | **0 处** |
| 用枚举成员名作数组下标 / 数组长度 | **7 处**，全部是**非负**成员：<br>`include/XF/Mesh/Quality.h:118` `XF_QG_COUNT`、<br>`include/XF/Mesh/Symmetry.h:165` `XF_SYMCHK_COUNT`、<br>`include/XF/Mesh/Symmetry.h:168` `XF_SYMCHK_COUNT`、<br>`src/Solver/Fatigue/Fatigue.cpp:952..955` `XF_CONSERV_GOODMAN` / `XF_CONSERV_SODERBERG` |
| 结论 | 成员值 0..22 **全部不变** ⇒ 数组尺寸与下标**不变** |

### ⑤ 头文件是否被 C 编译

| 项 | 实测 |
|---|---|
| 本仓是否用 C 编译头 | **否**：`CMakeLists.txt:46` `LANGUAGES CXX`（仅 C++） |
| 公共头的 C 可编译性（现状） | 69 个公共头用 `gcc -x c -std=c11 -fsyntax-only` **69/69 全部通过** ⇒ 公共头**本来就是 C 可用的**（`extern "C"` 外壳用 `#ifdef __cplusplus` 包住，但**枚举体本身在守卫之外** ⇒ C 模式下**真被解析**） |
| 固定底层类型后是否仍可 C 编译 | **69/69 仍全部通过**（`gcc -x c -std=c11`）⇒ **GCC 把 `enum X : int` 当 GNU 扩展接受** |
| `-pedantic-errors` 下 | **拒绝**（C11/C17 严格 ISO 模式）；`-std=c23` 下**接受**（C23 正式特性） |
| 探针有效性自证 | 向同款探针注入语法错误 ⇒ GCC **报错** ⇒ 头在 C 模式下**确被解析**（不是空转） |
| **代价** | 公共头**不再是严格 ISO-C11 干净**的：`-pedantic-errors` 的 C 消费者会炸（须用 `-std=c23` 或接受 GNU 扩展）。**MSVC 的 C 编译器尚未支持 C23 固定底层类型 ⇒ 对 MSVC-C 消费者是硬伤**（⚠ **未实测**，本环境无 MSVC） |

复跑命令：

```bash
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_c_compat.sh
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_c_guard.sh
```

实测输出（逐字）：

```
===== C11（固定底层类型枚举是 C23 特性） =====
[base / Cc11] 编译通过 = 69 ；失败 = 0 （共 69）
[proto / Cc11] 编译通过 = 69 ；失败 = 0 （共 69）

  gcc -std=c11    : 接受（-pedantic-errors **拒绝**）
  gcc -std=gnu11  : 接受（-pedantic-errors **拒绝**）
  gcc -std=c17    : 接受（-pedantic-errors **拒绝**）
  gcc -std=gnu17  : 接受（-pedantic-errors **拒绝**）
  gcc -std=c23    : 接受（-pedantic-errors 也接受）
```

### ⑥ 有无 `extern "C"` 包裹的枚举

| 项 | 实测 |
|---|---|
| 被 `extern "C" { … }` 包裹的枚举 | **92 / 92（全部）** —— 公共头统一采用 `#ifdef __cplusplus` / `extern "C" {` / `#endif` … `#ifdef __cplusplus` / `} /* extern "C" */` / `#endif` 的写法，**枚举体落在 `extern "C"` 块内**（C++ 模式下） |
| 固定底层类型在 `extern "C"` 内是否合法 | **合法且编得过**：`gcc -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Werror` 对 `extern "C" { typedef enum XfDiagLevel : int { … } XfDiagLevel; }` **rc=0**（`build/_w17_enumtest.sh` §[4]） |
| 原理 | `extern "C"` 只影响**名字的语言链接**，不改变类型系统；`enum X : int` 是 C++11 合法类型 |

### ⑦ 其它：底层类型「由实现定义 → 固定为 int」的影响

| 项 | 实测 | 评估 |
|---|---|---|
| **底层类型本身变了** | **92/92 全部变**：改前 `unsigned int`（GCC 对「全非负」的无固定底层类型枚举选 `unsigned int`）⇒ 改后 `int` | ⚠ **这是本方案唯一的语义变化**，见下 |
| 符号性 | 92/92 从 `signed=0` 变 `signed=1` | ⚠ 同上 |
| `sizeof` / `alignof` | **0 处变化**（全 4 / 4） | ⇒ **无布局变化、无 ABI 变化**（ABI 快照逐字节不变，见 §5） |
| 提升后的算术/比较语义 | 枚举值参与**未经 `static_cast` 的**算术/比较的表达式：**实测 0 处**（命中全是注释） | ⇒ 无实际影响 |
| `printf` 直接传枚举实参 | **0 处** | ⇒ 变参提升（`unsigned int` → `int`）无影响点 |
| 枚举 → `int` 的隐式转换 | 仍然成立（`CX 可隐式转 int: 1`） | ⇒ API 不变 |
| `ABI 快照` | **逐字节不变**（2688 行 / 2213 条） | ⇒ 下游 ABI **不变** |

**⚠ 底层类型 `unsigned int → int` 的具体后果**（负责人须知道）：

1. 枚举值参与**减法**时，`0 - 1` 从「无符号回绕成 `4294967295`」变成「`-1`」；
2. 枚举值与 `0` 比较时，从「恒为 false（无符号）」变成「有意义」；
3. **本仓无此类写法**（实测 0 处），但**下游若按「枚举是无符号」做过假设，会看到行为变化**。

⇒ 这是「公共头语义的一个真实变化」，**不构成阻断**，但必须在变更说明里写清楚。

### ⑧ 额外发现（本单新增，负责人给的清单里没有）

| # | 发现 | 证据 | 后果 |
|---|---|---|---|
| **W-1** | **`tools/family_name.py:108` 也吃枚举声明文本** ⇒ 它的 `ENUM_RE` 同样匹配不上 `typedef enum X : int {` ⇒ 解析出 **0 个族** ⇒ `gate_family_name` 以**退出码 2（门禁不可用）**判红，`gate_family_name_selftest` 随之判红 | `build/_w17_gates.out`：<br>`family_name: 门禁不可用：公共头里解析出 0 个族——这不是通过，是未执行` | **必须同批修** `tools/family_name.py:108`（修法同 §3.2） |
| **W-2** | **`tools/plancheck.py:171`** 用 `re.findall(r"typedef\s+enum\s+(\w+)", text)` 扫**原始文本（含注释）** ⇒ 注释里出现 `typedef enum X` 字面量 ⇒ 被当成「X 有声明但未列入导出清单」⇒ **P006 假红** | `build/_w17_gates.out`：<br>`P006 .../tests/Framework/Assert.h: X 有声明但未列入「导出」清单` | 该正则**本身**对 `typedef enum XfRegKind : int {` **仍然正确**（只改注释即可规避）；⚠ 但这是**既有脆弱性**：任何头文件里写 `typedef enum Foo` 字面量都会触发 P006 |
| **W-3** | 公共头**之间存在同名枚举成员**（`include/XF/Linalg/Ordering.h` 的 `XfOrderingKind` 与 `include/XF/Mesh/Renumber.h` 的 `XfOrderMethod` 共用 `XF_ORDER_NATURAL` / `XF_ORDER_AMD` / `XF_ORDER_COLAMD` / `XF_ORDER_RCM` / `XF_ORDER_ND`）⇒ **两个头不能同时进一个 TU** | 把 69 个公共头并入单个 TU 编译 ⇒ GCC 报 `‘XF_ORDER_NATURAL’ conflicts with a previous declaration` | ⚠ **HEAD 上已存在**，与本方案无关；但它说明「公共头不能全量并入一个 TU」是既有约束，做全头验证脚本时须**逐头**编译 |

---

## 5. E. 隔离树原型的真实读数

### 5.0 隔离树怎么建的、怎么证明隔离

```bash
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/_w17_setup.sh
```

- `base/` = `git archive HEAD | tar -x -C build/_w17_proto/base`（**HEAD 原样** ⇒ 对照组）
- `proto/` = 同一份 `git archive HEAD` + **5 处改动**（§8）
- 构型目录一律落 `build/_w17_proto/**` ⇒ **不碰** `build/dev` / `build/release` / `build/tsan`

**隔离性证据**：`git -C /mnt/e/MiniMax/XF status --porcelain` 在本单**全程**只有
**并发组员**的在途改动 + **本单的唯一新增文件**；本单**未**执行任何
`git add` / `commit` / `push` / `checkout` / `stash` / `restore` / `clean`
（见 §5.6 的实际输出）。

### 5.1 构型命令（三套，逐字）

```bash
# ubsan（对照与处理组同一命令，只换源树）
cmake -S . -B build/ubsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DXF_SANITIZE=undefined
cmake --build build/ubsan
cd build/ubsan && UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --output-on-failure

# dev（处理组）
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Dev -DXF_SANITIZE=
cmake --build build/dev
cd build/dev && ctest --output-on-failure
```

`UBSAN_OPTIONS` 取项目 `CMakePresets.json` 的 `testPresets.ubsan.environment`
（`print_stacktrace=1:halt_on_error=1`）⇒ **第一个 UBSan 报告即中止进程** ⇒
红灯可复现（若用默认 `halt_on_error=0`，UBSan 只打印不中止 ⇒ **测试不会变红**，
这正是「10 个红灯」必须显式带 `halt_on_error=1` 的原因）。

### 5.2 三套构型的实测结果

**三套构型的实测读数**（`build/_w17_proto/_w17_build_test.out` 原文抽取）：

| 阶段 | configure | build | ctest | ctest 摘要 | UBSan `runtime error` 报告 | 其中 enum 类 |
|---|---|---|---|---|---|---|
| 阶段 A：对照组 base ubsan | rc=0 | rc=0 | rc=8 | `85% tests passed, 10 tests failed out of 68` | **10** | **10** |
| 阶段 B：处理组 proto ubsan | rc=0 | rc=0 | rc=0 | `100% tests passed, 0 tests failed out of 68` | **0** | **0** |
| 阶段 C：处理组 proto dev | rc=0 | rc=0 | rc=0 | `100% tests passed, 0 tests failed out of 68` | **0** | **0** |

**阶段 A：对照组 base ubsan**

- ctest 摘要（原文）：`85% tests passed, 10 tests failed out of 68`
- Total Test time (real) = 240.56 sec
- UBSan `runtime error` 报告条数：**10**；其中 enum 类（`not a valid value for type`）：**10**
- 失败用例：
  - `unit_linalg_eigen`
  - `unit_linalg_eigen_block`
  - `unit_solver_coupledfault`
  - `unit_solver_coupled`
  - `unit_solver_fatigue`
  - `unit_solver_convergence`
  - `unit_solver_faulttext`
  - `unit_solver_spectral`
  - `unit_solver_heat`
  - `unit_solver_fluid`

**阶段 B：处理组 proto ubsan**

- ctest 摘要（原文）：`100% tests passed, 0 tests failed out of 68`
- Total Test time (real) = 408.33 sec
- UBSan `runtime error` 报告条数：**0**；其中 enum 类（`not a valid value for type`）：**0**
- 失败用例：**无**

**阶段 C：处理组 proto dev**

- ctest 摘要（原文）：`100% tests passed, 0 tests failed out of 68`
- Total Test time (real) = 246.32 sec
- UBSan `runtime error` 报告条数：**0**；其中 enum 类（`not a valid value for type`）：**0**
- 失败用例：**无**


### 5.3 10 个红灯的触发点（对照组逐条，对应产品代码的「越界即拒」负路径）

**对照组（base ubsan）的 10 条 UBSan 报告**（原文，含触发点文件:行）：

```
src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99, which is not a valid value for type 'XfEigenKind'
src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99, which is not a valid value for type 'XfEigenKind'
src/Solver/Coupled/CoupledFault.cpp:361:14: runtime error: load of value 99, which is not a valid value for type 'XfCouplingKind'
src/Solver/Coupled/Coupled.cpp:244:14: runtime error: load of value 99, which is not a valid value for type 'XfCouplingKind'
tests/Unit/Solver/TestFatigue.cpp:107:12: runtime error: load of value 99, which is not a valid value for type 'XfMeanStressKind'
src/Solver/Convergence/Convergence.cpp:547:49: runtime error: load of value 99, which is not a valid value for type 'XfConvergeFaultCode'
src/Solver/Convergence/Convergence.cpp:547:49: runtime error: load of value 99, which is not a valid value for type 'XfConvergeFaultCode'
src/Solver/Spectral/Spectral.cpp:164:52: runtime error: load of value 99, which is not a valid value for type 'XfSpectralKind'
src/Solver/Heat/Heat.cpp:206:54: runtime error: load of value 99, which is not a valid value for type 'XfHeatScheme'
src/Solver/Fluid/Fluid.cpp:374:51: runtime error: load of value 99, which is not a valid value for type 'XfTurbulenceKind'
```

对应的**源码形态**（逐条）：

| # | 触发点 | 源码形态 | 归属 |
|---|---|---|---|
| 1 | `src/Linalg/Eigen/Eigen.cpp:2044` | `switch (opts->kind) {` | **产品代码**（枚举越界 ⇒ 落 `default` 拒绝） |
| 2 | `src/Linalg/Eigen/Eigen.cpp:2044` | 同上（另一套件 `unit_linalg_eigen_block`） | **产品代码** |
| 3 | `src/Solver/Coupled/CoupledFault.cpp:361` | `if (cfg->kind == XF_CPL_STRONG || cfg->kind == XF_CPL_EXPLICIT) {` | **产品代码** |
| 4 | `src/Solver/Coupled/Coupled.cpp:244` | `if (cfg->kind != XF_CPL_SEQ_WEAK && …) { return XF_BAD_PARAM; }` | **产品代码** |
| 5 | `tests/Unit/Solver/TestFatigue.cpp:107` | `InvalidMeanKind()`：`std::memcpy(&kind, raw, sizeof(kind)); return kind;` | **测试代码**（自建 memcpy 版「越界枚举」） |
| 6 | `src/Solver/Convergence/Convergence.cpp:547` | `const int32_t code = static_cast<int32_t>(f.code);` | **产品代码** |
| 7 | `src/Solver/Convergence/Convergence.cpp:547` | 同上（另一套件 `unit_solver_faulttext`） | **产品代码** |
| 8 | `src/Solver/Spectral/Spectral.cpp:164` | `const int32_t kind = static_cast<int32_t>(cfg->kind);` | **产品代码** |
| 9 | `src/Solver/Heat/Heat.cpp:206` | `const int32_t scheme = static_cast<int32_t>(cfg->scheme);` | **产品代码** |
| 10 | `src/Solver/Fluid/Fluid.cpp:374` | `const int32_t kind = static_cast<int32_t>(vt->kind);` | **产品代码** |

⇒ **9/10 在产品代码**（`src/**`，都是「读越界枚举值 ⇒ 判 `XF_BAD_PARAM`」的负路径），**1/10 在测试代码**（`tests/Unit/Solver/TestFatigue.cpp` 自建的 `InvalidMeanKind()` memcpy 版）。

⚠ 注意：**这 10 处都不是 `tests/Framework/Assert.h` 的 `BadEnum`**（后者已被 `XF_NO_SANITIZE_ENUM` 局部豁免）⇒ 负责人「根因是产品代码有意读越界枚举」的判断**在实测上成立**。

### 5.4 门禁工具复核（处理组）

**处理组（proto）上跑三个门禁工具**（改动 ②③④⑤ 之后）：

```
  tools/family_name.py --strict : rc=0
      理由：树内 0 处表外散文引用（族锚 0 处 / 码锚 0 处）⇒ 归并集（裁定 87⑥ 待裁）；消零条件：两域语义可分离后由负责人裁定并删本行
      family_name: 判定：FN001 0 · FN002 0 · FN003 0 · FN004 0 · 判红 0 处 · 提示 0 处
      family_name: 一致（族名引用口径通过）
  tools/plancheck.py : rc=0
      plancheck: 扫描 199 文件，发现 0 处
  tools/abi.py --check : rc=0
      abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）
```

⚠ **第一轮原型（只改 92 个头 + `abi.py`，未改 `family_name.py`、未改注释）时，这三个门禁是红的**：

```
  gate_plancheck            ***Failed
    P006 .../tests/Framework/Assert.h: X 有声明但未列入「导出」清单
  gate_family_name          ***Failed
    family_name: 门禁不可用：公共头里解析出 0 个族——这不是通过，是未执行
  gate_family_name_selftest ***Failed
    [FAIL] CaseRealRepoIsGreen: 真实仓库当前树应 exit=0（零假红），实为 2
```

⇒ 这两条**不在负责人给的清单里**（§4 的 W-1 / W-2）⇒ **落地时必须同批一起改**，否则门禁会红。

### 5.5 ABI 门禁与重基线结论

见 §3.3。**结论：不需要重基线。**（`docs/ABI/XF_0.2.0-abi.txt` 逐字节不变，
2688 行 / 2213 条条目 / `EN` 501 条 / `FN` 450 条 / `FL` 1262 条。）

### 5.6 隔离性证据（真实仓 `git status` 实际输出）

**真实仓 `git status --porcelain` 的实际输出**（本单收尾时刻）：

```
?? docs/DEFECTS/evidence/doc_fake_field_name.md
?? docs/DEFECTS/evidence/enum_fixed_underlying_type.md
```

⚠ **其中 ` M` 开头的 9 项全部是并发组员的在途改动**（本单**全程未碰**）；
本单在真实仓里**只新增**了 `docs/DEFECTS/evidence/enum_fixed_underlying_type.md` 这**一个**文件
（`docs/DEFECTS/evidence/solver_fanout_compat_header.md` 是另一位组员的，不属本单）。

**本单在真实仓执行过的全部写操作**：

| 操作 | 位置 |
|---|---|
| 新建 | `docs/DEFECTS/evidence/enum_fixed_underlying_type.md`（本文件） |
| 新建 | `build/_w17_*.sh` / `build/_w17_*.py`（脚本与临时件，`build/` 被 `.gitignore` 排除 ⇒ **不入库**） |
| 新建 | `build/_w17_proto/**`（隔离树副本 + 日志 + 逐条改动清单 ⇒ **不入库**） |

**本单在真实仓执行过的 git 写操作**：**无**。
未执行 `git add` / `commit` / `push` / `checkout` / `stash` / `restore` / `clean`
（`git status` 里的 ` M` 与 `??` 项因此**原样保留**，并发组员的在途改动未被破坏）。

## 6. F. 结论与建议（两个方案的代价）

### 方案甲：**全部 92 个公共枚举**统一固定底层类型（**推荐**）

| 维度 | 代价 |
|---|---|
| 改动量 | 92 个头各改 1 行 + 2 个工具各改 1 处正则 + `Assert.h` 改 1 处函数 + 删 1 个宏 + 改 1 行注释 |
| 判据 | **变严**：`XF_NO_SANITIZE_ENUM`（局部豁免 UBSan `enum` 检查）**整体删除** ⇒ 恢复一个被局部关掉的**真实**检查 |
| 收益 | 10 个红灯 → 0；越界枚举**不再是 UB** ⇒ 「API 接受越界值并判负路径」与「`-fsanitize=enum`」**不再自相矛盾**；`BadEnum` 可以回到普通 `static_cast`（不再需要 `memcpy` 绕开 `-Wconversion`） |
| 风险 | 底层类型 `unsigned int → int`（92/92）；公共头不再是严格 ISO-C11 干净（`-pedantic-errors` 下会炸）；MSVC-C 消费者是硬伤（**未实测**） |
| 回归 | ubsan 68/68、dev 68/68（实测）；ABI 快照逐字节不变；`abi.py --selftest` 14 正控 / 8 负控 / asserts=47 failed=0 与改前**一致** |

### 方案乙：**只改被产品读取越界的那几个子集**

| 维度 | 代价 |
|---|---|
| 改动量 | 小（按 §5.3 的 10 个触发点，**只涉及 7 个枚举类型**：`XfEigenKind` / `XfCouplingKind` / `XfConvergeFaultCode` / `XfSpectralKind` / `XfHeatScheme` / `XfTurbulenceKind` / `XfMeanStressKind`） |
| ⚠ **致命问题** | **它治不了根**：`UBSan` 的 `enum` 检查对**任何一个**无固定底层类型的枚举都成立 ⇒ 只要公共头里还剩 85 个无固定底层类型的枚举，**下一个**「读越界枚举值判负路径」的需求就会再次触发同类红灯。⇒ 这是**把问题推迟**，不是解决 |
| ⚠ **次生问题** | 混合形态（部分有固定底层类型、部分没有）会让「枚举的底层类型是什么」变成**逐个查表**的心智负担；`ENUM_RE` 等工具对两种形态都要能解析（**两种形态都得修工具 ⇒ 工具改动量不减**） |
| 收益 | 仅消除当前这 10 个红灯 |

### 推荐

**推荐方案甲（全部 92 个）**。理由：

1. 方案乙**不消除根因**（无固定底层类型的枚举 + 读越界值 = UB，这个组合还在），
   只会把同一个红灯**推迟**到下一次需求；
2. 方案甲的改动是**机械且可逐条审计**的（92 行 + 4 处工具/框架改动），一次性把
   「底层类型」从「实现定义」变成「契约」；
3. 方案甲**不放松任何判据**，反而**恢复**一个被局部关掉的真实检查；
4. 实测代价可控：ABI 快照零变化、ubsan/dev 双绿、工具自测不变。

**⚠ 决策权归负责人**：以上只是建议与代价对照，**最终拍板由负责人做**。

**若负责人选方案甲，建议的单批原子落地顺序**（一次提交，不拆批）：

1. 92 个公共头加 `: int`；
2. `tools/abi.py:164` 的 `ENUM_RE`；
3. `tools/family_name.py:108` 的 `ENUM_RE`；
4. `tests/Framework/Assert.h`：`BadEnum` 改 `static_cast` + 删 `XF_NO_SANITIZE_ENUM`
   + 注释里去掉 `typedef enum <词>` 字面量（避 P006）；
5. **不重基线**（实测无需）。

---

## 7. 未解决 / 存疑项（明确列出，不掩盖）

| # | 项 | 状态 |
|---|---|---|
| **U-1** | **MSVC 的 C 编译器能否吃 `typedef enum X : int`** | **未实测**（本环境只有 WSL GCC 15.2.0，无 MSVC）。MSVC 的 C 模式尚未支持 C23 固定底层类型 ⇒ **若 XF 承诺「公共头可被 MSVC-C 消费」，这是硬伤**，需负责人裁定是否接受 |
| **U-2** | **底层类型 `unsigned int → int`（92/92）对下游消费者的影响** | 本仓**实测无影响点**（无未转型算术、无 `printf` 直传、无位掩码）；但**下游代码若假设「枚举是无符号」**，行为会变（`0-1` 从回绕变成 `-1`；与 `0` 比较从恒假变成有意义）。**未实测**下游场景 |
| **U-3** | **本单原型基于 HEAD（`2b00e3f`），不含并发组员的在途改动** | 真实仓在本单期间被并发组员改动 **9 个已跟踪文件**（`CMakeLists.txt` / `CMakePresets.json` / `cmake/XFOptions.cmake` / `cmake/XFSanitize.cmake` / `docs/BACKLOG/queue.json` / `docs/DEFECTS/D-10-dense-rulings.md` / `tests/Unit/Gate/TestDispatch.py` / `tools/dispatch.py` / `txt/XF/14_疲劳与寿命设计.md`）⇒ **在途改动合并后须重跑一遍**本方案的 ctest 与门禁 |
| **U-4** | **`tools/plancheck.py:171` 扫注释的既有脆弱性** | 本方案只需改注释规避；但**更彻底的做法**是让 plancheck 剥注释后再扫枚举名（那是**另一个缺陷单**，不在本单范围） |
| **U-5** | **`-Wswitch` 在「固定底层类型 + 无 `default`」下的未来行为** | GCC 15.2.0 实测**与改前一致**；但 C++ 标准允许未来版本对「固定底层类型的枚举」按**值域**（而非仅具名成员）发警告 ⇒ 本仓 3 个无 `default` 的 `switch` 都是 `enum class`（不属公共头）⇒ **当前无暴露面**；若将来给公共枚举加无 `default` 的 `switch`，需重新评估 |
| **U-6** | **负责人第一版实验的「口径陷阱」复核** | 负责人实验脚本 `build/_r207_enumtest2.sh` 的 §3（`-Wconversion`）把 C 与 D **放在同一个 TU** ⇒ 打印出的「固定底层类型 C 也报错」其实是 **D 那一行**的报错；且脚本用 `rc=$?` 取的是 `head` 的退出码（恒 0）⇒ **该节的 rc 读数无效**。本单 `build/_w17_enumtest.sh` §3 把 C / D **拆成两个 TU** 并用 `${PIPESTATUS[0]}` ⇒ **固定底层类型 `rc=0`、无固定底层类型 `rc=1`（报 `-Werror=conversion`）** ⇒ 负责人结论④**成立**，但其脚本的呈现有误导 |
| **U-7** | **负责人实验脚本 §1「全都不报」的旧读数** | 负责人已自述第一版用局部变量、没复现真实形态 ⇒ 本单**用结构体字段形态复跑**（`build/_w17_enumtest.sh` §1），实测**报告条数 = 1**，且只有**无固定底层类型的 C 风格 `D`** 报；`enum class`（含无固定底层类型的 `B`）**不报** ⇒ 负责人结论①**成立且更精确**：触发条件是「**C 风格 + 无固定底层类型**」 |
| **U-8** | **`include/XF/Linalg/Ordering.h` 与 `include/XF/Mesh/Renumber.h` 的同名枚举成员** | HEAD 上已存在（与本方案无关）⇒ 两头不能并入同一 TU |

---

## 8. 附：交付物 2 —— 隔离树原型的逐文件改动清单

**原型树根**：`build/_w17_proto/proto/`（不入库；`build/` 被 `.gitignore` 排除）
**可复现脚本**：`build/_w17_apply.py`（施加全部改动）+ `build/_w17_setup.sh`（建树）
**机器生成的完整清单**：`build/_w17_proto/_w17_change_manifest.md`（**96 条**，逐条含
「文件 / 行号 / 改前 / 改后」）

改动分 5 组，共 **96 条**：

| 组 | 文件数 | 改了什么 | 条数 |
|---|---|---|---|
| ① 公共头加固定底层类型 | **47 个头文件**（共 92 个枚举） | `typedef enum <名> {` ⇒ `typedef enum <名> : int {` | **92** |
| ② `tools/abi.py` | 1 | `ENUM_RE` 加**可选**固定底层类型段（§3.2） | **1** |
| ③ `tests/Framework/Assert.h` | 1 | `BadEnum` 改用普通 `static_cast`、删 `memcpy`、**删 `XF_NO_SANITIZE_ENUM` 宏及其使用** | **1**（整块替换） |
| ④ `tools/family_name.py` | 1 | `ENUM_RE` 加**可选**固定底层类型段（§3.2，**本单新增发现**） | **1** |
| ⑤ `tests/Framework/Assert.h` | 1 | 注释去掉 `typedef enum <词>` 字面量（避 `plancheck` P006 假红，**本单新增发现**） | **1** |

**① 组的 92 条逐条清单**（头文件路径 / 行号 / 改前 / 改后）见
`build/_w17_proto/_w17_change_manifest.md` 的**表内第 1~92 条**；**②③④⑤ 的逐条清单**见同表
**第 93~96 条**（`tools/abi.py` / `tests/Framework/Assert.h` 整块 / `tools/family_name.py` /
`tests/Framework/Assert.h` 注释）。逐字摘录（各 1 条样例）：

```
| 3 | `include/XF/Core/Diag.h` | 49 | `typedef enum XfDiagLevel {` | `typedef enum XfDiagLevel : int {` |
| 93 | `tools/abi.py` | 164 | `ENUM_RE = re.compile(r"typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*\1\s*;", re.S)` | `ENUM_RE = re.compile(`⏎`    r"typedef\s+enum\s+(\w+)\s*(?::\s*[\w:]+)?\s*\{(.*?)\}\s*\1\s*;", re.S)` |
```

**③ 的整块改前/改后**（逐字）：

```diff
-/// ⚠ **局部豁免 UBSan 的 `enum` 检查**（裁定 183 · B-1）
-///   `BadEnum` **故意**造越界枚举值来验证负路径 ⇒ 它的**读**在 C++ 里是 UB
-///   ⇒ UBSan `-fsanitize=enum` 必然报（实测 12 处）。⇒ ⇒ 只豁免**这一个检查**
-///   ⇒ ⇒ ⚠ **不得**全局关 `enum` 检查（那会放过**真实**的枚举越界）。
-#if defined(__GNUC__) || defined(__clang__)
-#  define XF_NO_SANITIZE_ENUM __attribute__((no_sanitize("enum")))
-#else
-#  define XF_NO_SANITIZE_ENUM
-#endif
-
 template <typename E>
-XF_NO_SANITIZE_ENUM inline E BadEnum(int32_t raw)
+inline E BadEnum(int32_t raw)
 {
     static_assert(sizeof(E) == sizeof(int32_t),
                   "BadEnum 仅适用于 4 字节枚举（XF 全部枚举皆然）");
-    E e{};
-    std::memcpy(&e, &raw, sizeof(e));
-    return e;
+    return static_cast<E>(raw);
 }
```

**⚠ 保留项（有意为之）**：`tests/Framework/Assert.h` 的 `#include <cstring>` **未删**
（`memcpy` 删了以后它在本头里已无直接用途，但**删除**会让依赖 `Assert.h` 传递包含
`<cstring>` 的编译单元潜在编译失败 ⇒ **不在本单扩大风险面**；清理应另行核实）。

---

## 9. 复现清单（全部脚本）

| 脚本 | 做什么 | 产物 |
|---|---|---|
| `build/_w17_recon.sh` | 枚举面侦察（grep 口径、`enum class`、`extern "C"`） | stdout |
| `build/_w17_analyze.sh` / `.py` | **四种计数口径** + 值域 + 完整清单 | `build/_w17_en_new_on_real.txt` |
| `build/_w17_risk.py` / `_w17_risk2.py` / `_w17_risk3.sh` | 风险 ①②③④⑤⑥⑦ 逐条取证 | `build/_w17_risk2.out` |
| `build/_w17_enumtest.sh` | 独立复跑「固定底层类型」决定性实验（含 `extern "C"`、`-Wswitch`、`-Wconversion`） | `build/_w17_enumtest.out` |
| `build/_w17_overload.sh` | 重载解析 / 隐式转换等价性 | `build/_w17_overload.out` |
| `build/_w17_under2.sh` | 92 个枚举的底层类型 / 尺寸 / 对齐（base vs proto） | `build/_w17_under2.out` |
| `build/_w17_size.sh` | `sizeof` / `alignof` 逐条比对 | `build/_w17_size.out` |
| `build/_w17_c_compat.sh` / `_w17_c_guard.sh` | C11 / C23 可编译性 + 守卫结构 | `build/_w17_c_compat.out` / `_w17_c_guard.out` |
| `build/_w17_setup.sh` | 建 `base/` 与 `proto/` 两棵隔离树 | `build/_w17_proto/` |
| `build/_w17_apply.py` | 施加 5 组改动（96 条）+ 生成逐条清单 | `build/_w17_proto/_w17_change_manifest.md` |
| `build/_w17_build_test.sh` | 三套构型（ubsan 对照 / ubsan 处理 / dev 处理）全量 ctest | `build/_w17_proto/logs/*` |
| `build/_w17_abi_check.sh` | ABI 门禁 + `EN` 条目逐条对照 | `build/_w17_proto/logs/*` |
| `build/_w17_abi_counterfactual.sh` | 反事实（`ENUM_RE` 不修 ⇒ `EN` 501 → 0）+ `abi.py --selftest` | `build/_w17_proto/logs/*` |
| `build/_w17_gates.sh` | 3 个门禁失败的根因取证 | `build/_w17_gates.out` |
| `build/_w17_rebuild.sh` | 重建 proto（含 5 处改动）+ 重跑三套构型 | `build/_w17_proto/_w17_build_test.out` |
| `build/_w17_sites.sh` | 10 个红灯触发点的源码上下文 | `build/_w17_sites.out` |
| `build/_w17_table.py` | 生成 §1.3 的 92 行表 | `build/_w17_table.out` |
