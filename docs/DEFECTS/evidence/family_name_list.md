# GATE-FAMILY-NAME —— 族名简称清单（`GATE-FAMILY-NAME` 门禁基线的**前提**）

> **本项性质**：**先落「族名简称清单」，再落引用口径门禁**。
> **未改任何公共头 / 源文件 / 测试 / CMake / 队列 / 裁定文档**；**未自行改写任何散文**；
> **未 `git add` / `commit` / `push`**。
> 全文数字均为**脚本实测**（命令见 §7）；**事实**（§1–§3）与**规则**（§4–§6）分节标注。
> **裁定权归负责人** —— 本清单只给事实与可机械执行的判据，不代裁。

- 取证基线：`HEAD = babc3b7` + 落地时的工作区（**本清单的数字绑定该状态**）。
- 门禁工具：`tools/family_name.py`（**独立新门禁**，不并入 `tools/prose_matrix_check.py`）。
- 门禁基线快照：`docs/ABI/XF_0.1.0-family-name.txt`（**消歧登记 + 计数快照**）。
- 权威依据：`docs/DEFECTS/D-10-dense-rulings.md` **裁定 87**（**按符号名搜「裁定 87」定位**）
  + `docs/DEFECTS/evidence/codename_family_policy.md`（上一轮普查与方案对比）。

---

## 1. 事实：族表规模（实测）

| 项 | 实测 | 口径 |
|---|---|---|
| 公共头 | **63** | `include/XF/**/*.h`（**只扫公共头**；`src/**` 散文不在本项口径内） |
| 族（枚举声明） | **87** | `typedef enum XfName { … } XfName;`（**排除** `Core/Status.h` ⇒ 裁定 87⑤） |
| 族类型名（去重） | **87** | 同名族类型名出现在不同头时按**声明处**分族 |
| 族成员（枚举成员） | **471** | 含同名成员（**同一成员名在两个头各有一族**） |
| 不同成员名 | **466** | 同名成员 5 个（见 §2.3） |
| 不同简称（tail） | **400** | 成员名去掉该族**公共前缀**（前缀 = 族成员最小/最大名的公共前缀截到最后一个 `_`） |
| ├ 多词 tail（含 `_`） | **99** | **机械零误报面**（英文散文里不存在含 `_` 的记号） |
| └ 单词 tail | **301** | **与英文散文词不可机械区分 ⇒ 只报不判** |
| 歧义 tail（多族共享） | **34** | 见 §2.2 |
| 两表撞名 tail | **9** | 族尾 ∩ 状态码末段 ⇒ 见 §2.1 与 §4.5 |
| 状态码登记表 | **60** | `include/XF/Core/Status.h` 的 `#define XF_*`（排除守卫 / `XF_SEG_*` / 函数式宏） |

> ⚠ **族前缀规则的边界**：「前缀 = 族成员最小/最大名的公共前缀截到最后一个 `_`」
> ⇒ **单成员族**的前缀会退化成「成员名去掉最后一段」⇒ 其 tail 偏短。
> 实测公共头**无单成员族**（成员数最少 2 个）⇒ 本项不受影响；
> 新增单成员族时须复核其 tail。

## 2. 事实：两表撞名与歧义 tail（实测）

### 2.1 两表撞名（族尾 ∩ 状态码末段）= 9 个

裁定 87⑤：状态码登记表是**码域**，其全名化已由裁定 173 覆盖 ⇒ **这 9 个 tail
在族域与码域之间撞名** ⇒ 逐条给出**域判定**（§4.5 · D1），并**登记待裁**（裁定 87⑥）。

| tail | 候选族（族类型名 @ 声明头） | 可解析它的状态码（后缀命中） | 域判定（实测推导） | 表外散文引用 | 族锚 / 码锚 |
|---|---|---|---|---|---|
| `DUPLICATE` | `XfSewBreakReason` @ `include/XF/Mesh/Sew.h` | XF_MESH_DUPLICATE | **BOTH** | 0 | 0 / 0 |
| `NON_MANIFOLD` | `XfSewBreakReason` @ `include/XF/Mesh/Sew.h` | XF_MESH_NON_MANIFOLD | **BOTH** | 0 | 0 / 0 |
| `NO_CONVERGE` | `XfFallbackReason` @ `include/XF/Linalg/Backend.h` | XF_LINALG_NO_CONVERGE / XF_MATH_NO_CONVERGE / XF_SOLVER_NO_CONVERGE | **CODE-DOMAIN** | 1 | 0 / 1 |
| `PARAM` | `XfOptKind` @ `include/XF/Solver/Optimization.h` | XF_BAD_PARAM | **BOTH** | 0 | 0 / 0 |
| `PENETRATION` | `XfContactFaultMode` @ `include/XF/Solver/Convergence.h` | XF_CONTACT_PENETRATION | **BOTH** | 0 | 0 / 0 |
| `SHAPE` | `XfEvalItem` @ `include/XF/Elem/Eval.h` / `XfOptKind` @ `include/XF/Solver/Optimization.h` | XF_LINALG_SHAPE | **FAMILY-DOMAIN** | 1 | 1 / 0 |
| `SINGULAR` | `XfFallbackReason` @ `include/XF/Linalg/Backend.h` | XF_LINALG_SINGULAR / XF_MATH_SINGULAR | **BOTH** | 0 | 0 / 0 |
| `SNAPBACK` | `XfConvergeFaultCode` @ `include/XF/Solver/Convergence.h` | XF_SOLVER_SNAPBACK | **BOTH** | 0 | 0 / 0 |
| `YIELD` | `XfRegKind` @ `include/XF/Comp/Registry.h` | XF_MATL_YIELD | **BOTH** | 0 | 0 / 0 |

### 2.2 歧义 tail（多族共享）= 34 个

**简称不足以唯一确定所属族** ⇒ 门禁的锚点判据按**候选族并集**判定（§4.4）：
该头里**任一**候选族被点名即算有锚。

| tail | 共享族数 | 候选族（族类型名 @ 声明头） |
|---|---|---|
| `AMD` | 2 | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `ARCLEN` | 2 | `XfConvergeFaultCode` @ `include/XF/Solver/Convergence.h` / `XfTrajKind` @ `include/XF/Solver/Nonlinear.h` |
| `AUTO` | 2 | `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` / `XfRepairAction` @ `include/XF/Mesh/Repair.h` |
| `COLAMD` | 2 | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `CONSTRAINT` | 2 | `XfDofSubsetKind` @ `include/XF/Field/DofReorder.h` / `XfSymmCheckItem` @ `include/XF/Mesh/Symmetry.h` |
| `COUNT` | 3 | `XfQualityMetric` @ `include/XF/Mesh/Quality.h` / `XfQualityGrade` @ `include/XF/Mesh/Quality.h` / `XfSymmCheckItem` @ `include/XF/Mesh/Symmetry.h` |
| `CRACK` | 2 | `XfSewBreakReason` @ `include/XF/Mesh/Sew.h` / `XfFatigueKind` @ `include/XF/Solver/Fatigue.h` |
| `ENERGY` | 3 | `XfDamageDriveKind` @ `include/XF/Material/Damage.h` / `XfUnitDim` @ `include/XF/Math/Value.h` / `XfConvergeFaultCode` @ `include/XF/Solver/Convergence.h` |
| `F32` | 2 | `XfValueKind` @ `include/XF/Core/Entity.h` / `XfResultStoreKind` @ `include/XF/IO/ResultIO.h` |
| `F64` | 2 | `XfValueKind` @ `include/XF/Core/Entity.h` / `XfResultStoreKind` @ `include/XF/IO/ResultIO.h` |
| `GENERAL` | 2 | `XfMatSymmetry` @ `include/XF/Linalg/Sparse.h` / `XfNewmarkKind` @ `include/XF/Solver/Transient.h` |
| `GP` | 2 | `XfFieldLoc` @ `include/XF/Field/Field.h` / `XfInterpMode` @ `include/XF/Post/Derived.h` |
| `MASS` | 3 | `XfEvalItem` @ `include/XF/Elem/Eval.h` / `XfUnitDim` @ `include/XF/Math/Value.h` / `XfMassNorm` @ `include/XF/Solver/Spectral.h` |
| `MATERIAL` | 2 | `XfRegKind` @ `include/XF/Comp/Registry.h` / `XfSymmCheckItem` @ `include/XF/Mesh/Symmetry.h` |
| `MIRROR` | 2 | `XfBoundarySymKind` @ `include/XF/Field/Boundary.h` / `XfSymmKind` @ `include/XF/Mesh/Symmetry.h` |
| `MIXED` | 2 | `XfSymmParity` @ `include/XF/Mesh/Symmetry.h` / `XfMultiphaseKind` @ `include/XF/Solver/Fluid.h` |
| `MODAL` | 3 | `XfStepKind` @ `include/XF/Solver/Analysis.h` / `XfSpectralKind` @ `include/XF/Solver/Spectral.h` / `XfDampingKind` @ `include/XF/Solver/Transient.h` |
| `NATURAL` | 2 | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `ND` | 2 | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `NODE` | 2 | `XfFieldLoc` @ `include/XF/Field/Field.h` / `XfRenumberTarget` @ `include/XF/Mesh/Renumber.h` |
| `NONE` | 22 | `XfFallbackReason` @ `include/XF/Linalg/Backend.h` / `XfEigenKind` @ `include/XF/Linalg/Eigen.h` / `XfIterFallbackReason` @ `include/XF/Linalg/Iter.h` / `XfPrecondKind` @ `include/XF/Linalg/Precond.h` / `XfHardeningKind` @ `include/XF/Material/Plasticity.h` / `XfRenumberTarget` @ `include/XF/Mesh/Renumber.h` / `XfRepairStep` @ `include/XF/Mesh/Repair.h` / `XfRepairAction` @ `include/XF/Mesh/Repair.h` / `XfSewBreakReason` @ `include/XF/Mesh/Sew.h` / `XfSymmKind` @ `include/XF/Mesh/Symmetry.h` / `XfSymmCheckItem` @ `include/XF/Mesh/Symmetry.h` / `XfInterpMode` @ `include/XF/Post/Derived.h` / `XfAveraging` @ `include/XF/Post/Derived.h` / `XfThicknessDir` @ `include/XF/Post/Derived.h` / `XfTimeSel` @ `include/XF/Post/Derived.h` / `XfConvergeFaultCode` @ `include/XF/Solver/Convergence.h` / `XfContactFaultMode` @ `include/XF/Solver/Convergence.h` / `XfConvergeAction` @ `include/XF/Solver/Convergence.h` / `XfMeanStressKind` @ `include/XF/Solver/Fatigue.h` / `XfPhaseKind` @ `include/XF/Solver/Heat.h` / `XfSurrogateKind` @ `include/XF/Solver/Optimization.h` / `XfDampingKind` @ `include/XF/Solver/Transient.h` |
| `PENALTY` | 2 | `XfConstraintMethod` @ `include/XF/Form/Constraint.h` / `XfExplicitContactAlg` @ `include/XF/Solver/Explicit.h` |
| `POST` | 2 | `XfRegKind` @ `include/XF/Comp/Registry.h` / `XfSymmCheckItem` @ `include/XF/Mesh/Symmetry.h` |
| `PRECOND` | 2 | `XfBackendKind` @ `include/XF/Linalg/Backend.h` / `XfIterFallbackReason` @ `include/XF/Linalg/Iter.h` |
| `RCM` | 2 | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `SHAPE` | 2 | `XfEvalItem` @ `include/XF/Elem/Eval.h` / `XfOptKind` @ `include/XF/Solver/Optimization.h` |
| `SKEW` | 2 | `XfMatSymmetry` @ `include/XF/Linalg/Sparse.h` / `XfQualityMetric` @ `include/XF/Mesh/Quality.h` |
| `SLIP` | 2 | `XfConvergeFaultCode` @ `include/XF/Solver/Convergence.h` / `XfContactFaultMode` @ `include/XF/Solver/Convergence.h` |
| `STEP` | 2 | `XfMatlPersistClass` @ `include/XF/Material/MaterialModel.h` / `XfRampKind` @ `include/XF/Solver/Analysis.h` |
| `STIFF` | 2 | `XfEvalItem` @ `include/XF/Elem/Eval.h` / `XfMassNorm` @ `include/XF/Solver/Spectral.h` |
| `STRESS` | 2 | `XfDamageDriveKind` @ `include/XF/Material/Damage.h` / `XfUnitDim` @ `include/XF/Math/Value.h` |
| `THERMAL` | 2 | `XfLoadKind` @ `include/XF/Form/Load.h` / `XfMatlKind` @ `include/XF/Material/MaterialModel.h` |
| `USER` | 15 | `XfFrictionKind` @ `include/XF/Form/Contact.h` / `XfBackendKind` @ `include/XF/Linalg/Backend.h` / `XfPrecondKind` @ `include/XF/Linalg/Precond.h` / `XfDamageKind` @ `include/XF/Material/Damage.h` / `XfStrainEnergyKind` @ `include/XF/Material/Hyperelastic.h` / `XfMatlKind` @ `include/XF/Material/MaterialModel.h` / `XfYieldKind` @ `include/XF/Material/Plasticity.h` / `XfFlowRule` @ `include/XF/Material/Plasticity.h` / `XfReturnKind` @ `include/XF/Material/Plasticity.h` / `XfViscoKind` @ `include/XF/Material/Viscoelastic.h` / `XfRampKind` @ `include/XF/Solver/Analysis.h` / `XfMultiaxialMethod` @ `include/XF/Solver/Fatigue.h` / `XfMeanStressKind` @ `include/XF/Solver/Fatigue.h` / `XfTurbulenceKind` @ `include/XF/Solver/Fluid.h` / `XfPhaseKind` @ `include/XF/Solver/Heat.h` |
| `WELD` | 2 | `XfRepairStep` @ `include/XF/Mesh/Repair.h` / `XfFatigueKind` @ `include/XF/Solver/Fatigue.h` |

### 2.3 同名成员（同一成员名在两个头各有一族）= 5 个

**事实**（不是本门禁引入的缺陷）：`Mesh/Renumber.h` 与 `Linalg/Ordering.h` 各声明了一个
`XfOrderMethod`，成员名部分重合 ⇒ 简称归属**多义** ⇒ 按候选族并集判定（不猜）。

| 成员全名 | 所属族 |
|---|---|
| `XF_ORDER_AMD` | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `XF_ORDER_COLAMD` | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `XF_ORDER_NATURAL` | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `XF_ORDER_ND` | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |
| `XF_ORDER_RCM` | `XfOrderingKind` @ `include/XF/Linalg/Ordering.h` / `XfOrderMethod` @ `include/XF/Mesh/Renumber.h` |

## 3. 事实：散文里的族简称引用（实测）

| 项 | 实测 |
|---|---|
| 散文记号命中（裸 token） | **858** 处（族简称 + 全名） |
| 符号语境过滤后 | **565** 处（**门禁的判定面**） |
| ├ 表外散文（PLAIN） | **489** 处 |
| ├ 变更记录区（CHANGELOG） | **76** 处（裁定 173④「不改」⇒ 不判） |
| └ 表内（TABLE） | **0** 处（裁定 87②「表内不动」⇒ 不判） |
| 表外散文里的**多词**简称记号 | **17** 处（**判红面**） |
| 表外散文里的**单词**简称记号 | **472** 处（**只报不判**） |

> ⚠ **为什么单词 tail 只报不判**：单词记号与英文散文词**不可机械区分**
> （上一轮实测可证误报：`SI` / `ABI` / `N` / `T` / `GP` 共 272 处）⇒ 判红必误报
> ⇒ 门禁对单词 tail **只统计并打印**，并在 `--report` 里逐条列出。
> ⇒ **这是本门禁的诚实边界**：单词简称的「同头并存」**未被机械覆盖**。

---

## 4. 规则：门禁判据（可机械执行 · 照裁定 87，不自行改判）

### 4.1 族表与简称的构造

- **族表** = 公共头 `typedef enum XfName { … } XfName;` 的**枚举成员**；
  **排除** `include/XF/Core/Status.h`（裁定 87⑤：那是状态码登记表，不是族表）。
- **族前缀** = 该族成员**最小名 / 最大名**的公共前缀，截到**最后一个 `_`**（含）；
  无 `_` 时取公共前缀本身（单成员族的边界见 §1 的注）。
- **简称（tail）** = 成员全名去掉族前缀。

### 4.2 符号语境判别（**不用裸 token**）

- **多词记号**（含 `_`）⇒ **恒为符号引用**（英文散文里不存在这种记号）⇒ 误报面为零；
- **单词记号** ⇒ 须有**符号语境证据**：① 在反引号内；② 紧邻符号分隔符
  （`/ | , ; 、 （ ）` 等，允许中间隔空白）；③ 紧邻另一 ALLCAPS 记号
  （记号并列，允许中间隔空白）。
- **单词 tail 即使处于符号语境，也只报不判**（§3 的诚实边界）。

### 4.3 表内 / 表外 / 变更记录区（分场景）

- **表内**（裁定 87②「表内不动」）：同一注释块内「**首条表分隔行～末条表分隔行**」之间的行
  （含表头行）。表分隔行 = **至少两段** `-` / `=` / `+` / `*` / `_` 组构成的列分隔行
  ⇒ 盒式头的单段 `-----` 分隔线**不算**（否则整个盒式头会被误判成表内）。
- **变更记录区**（裁定 173④「变更记录不改」）：盒式头「变更:」标记**之后**的行，
  以及任何含 `YYYY-MM-DD revN` 的行。
- **表外散文** = 其余注释行 ⇒ **判定面**。

### 4.4 族锚（裁定 87①「同头并存收口」·「读者可反查」）

> **判据（FN001）**：**凡用族简称处，其所属族必须在同一头某处出现一次**
> ⇒ 锚 = 该头（**代码或散文**）出现候选族的**族类型名**（`XfXxx`）或该族
> **任一成员全名**（`XF_...`）⇒ 读者可在**同头**反查该简称属于哪个族。
>
> - 候选族集合 = 拥有该 tail 的**全部族**（歧义 tail 取**并集**）；
> - **多词 tail 缺锚 ⇒ 判红**；**单词 tail 缺锚 ⇒ 只报不判**（§4.2）。
> - 「其所属清单的**全名**」的机械读法：**族类型名**（清单自身的全名）与
>   **族成员全名**（清单条目的全名）二者**任一**出现即算有锚 ⇒ 读者两条
>   路都能反查到族。

### 4.5 撞名 tail 的消歧方案（裁定 87⑥ 的落点 · 逐条可机械执行）

> **逐条规则（写在门禁基线里，不是代码里）**：
> **D1（逐条域判定）**：撞名 tail 在族域与码域之间**逐条**判定归属域：
> `FAMILY-DOMAIN`（归族域，锚查族）/ `CODE-DOMAIN`（归码域，锚查码）/
> `BOTH`（归并集，锚查任一）。域判定由**树内引用证据机械推出**
> （`--accept` 生成）：表外散文里该 tail 的引用**全部有族锚、无码锚** ⇒
> `FAMILY-DOMAIN`；**全部有码锚、无族锚** ⇒ `CODE-DOMAIN`；其余（含树内
> 无引用）⇒ `BOTH`。
> **D2（消歧登记）**：每个撞名 tail 必须在基线里**登记一行**（域判定 +
> 候选族 + 可解析它的状态码 + 理由 + 消零条件）⇒ **逐条待裁**。
> **D3（删行即恢复判红）**：**删掉某条登记** ⇒ 该 tail 改回**族域**判定
> ⇒ 族锚缺失即 **FN001 判红** ⇒ 登记**不是豁免**。
> **D4（未登记即红）**：出现**未登记**的撞名 tail ⇒ **FN004**（`--strict`
> 判红）⇒ 撞名必须逐条登记，不许「撞了就撞了」。
> **D5（登记行须写全）**：登记行缺**域判定**或**理由** ⇒ **FN003 判红**
> ⇒ 登记必须写清「为什么现在不是缺陷」与「什么时候必须消零」。

### 4.6 判据汇总

| 规则号 | 判据 | 档位 |
|---|---|---|
| **FN001** | 表外散文里的**多词**族简称在同头**无族锚** ⇒ 读者无从反查 | **判红** |
| **FN002** | 族名简称清单的族表与公共头族表**漂移** ⇒ 前提失效 | **判红** |
| **FN003** | 消歧登记行缺**域判定**或**理由** | **判红** |
| **FN004** | 撞名 tail **未登记**消歧规则 | 提示（`--strict` 判红） |

---

## 5. 族清单（逐族 · 逐成员）

### 5.1 逐族一览

| 族类型名 | 声明头 | 成员数 | 族前缀 | 成员全名 | 简称 |
|---|---|---|---|---|---|
| `XfRegKind` | `include/XF/Comp/Registry.h` | 8 | `XF_REG_` | XF_REG_ELEMENT XF_REG_MATERIAL XF_REG_YIELD XF_REG_DERIVED XF_REG_QUAD XF_REG_LINALG XF_REG_POST XF_REG_PLUGOUT | ELEMENT MATERIAL YIELD DERIVED QUAD LINALG POST PLUGOUT |
| `XfEventKind` | `include/XF/Comp/Registry.h` | 5 | `XF_EVENT_` | XF_EVENT_PROGRESS XF_EVENT_STEP_DONE XF_EVENT_DIAG XF_EVENT_PLUGIN XF_EVENT_CANCEL | PROGRESS STEP_DONE DIAG PLUGIN CANCEL |
| `XfDiagLevel` | `include/XF/Core/Diag.h` | 5 | `XF_DIAG_` | XF_DIAG_INFO XF_DIAG_NOTE XF_DIAG_WARNING XF_DIAG_ERROR XF_DIAG_FATAL | INFO NOTE WARNING ERROR FATAL |
| `XfValueKind` | `include/XF/Core/Entity.h` | 4 | `XF_VALUE_` | XF_VALUE_F64 XF_VALUE_F32 XF_VALUE_I32 XF_VALUE_BOOL | F64 F32 I32 BOOL |
| `XfEvalItem` | `include/XF/Elem/Eval.h` | 12 | `XF_EVAL_ITEM_` | XF_EVAL_ITEM_SHAPE XF_EVAL_ITEM_STIFF XF_EVAL_ITEM_INT_FORCE XF_EVAL_ITEM_MASS XF_EVAL_ITEM_DAMPING XF_EVAL_ITEM_TRANSPORT XF_EVAL_ITEM_MIDSURF XF_EVAL_ITEM_HOURGLASS XF_EVAL_ITEM_LOCKING XF_EVAL_ITEM_LAYER XF_EVAL_ITEM_GAUSS_OUT XF_EVAL_ITEM_NODAL_OUT | SHAPE STIFF INT_FORCE MASS DAMPING TRANSPORT MIDSURF HOURGLASS LOCKING LAYER GAUSS_OUT NODAL_OUT |
| `XfBoundaryKind` | `include/XF/Field/Boundary.h` | 7 | `XF_BC_` | XF_BC_DIRICHLET XF_BC_NEUMANN XF_BC_ROBIN XF_BC_SYMMETRY XF_BC_ANTI XF_BC_RADIATE XF_BC_FARFIELD | DIRICHLET NEUMANN ROBIN SYMMETRY ANTI RADIATE FARFIELD |
| `XfBoundarySymKind` | `include/XF/Field/Boundary.h` | 4 | `XF_SYM_` | XF_SYM_PERIODIC XF_SYM_MIRROR XF_SYM_ANTIMIRROR XF_SYM_CYCLIC_AXIS | PERIODIC MIRROR ANTIMIRROR CYCLIC_AXIS |
| `XfDofSubsetKind` | `include/XF/Field/DofReorder.h` | 4 | `XF_DOF_SPLIT_` | XF_DOF_SPLIT_ROW_OWNER XF_DOF_SPLIT_SCHEMA XF_DOF_SPLIT_CONSTRAINT XF_DOF_SPLIT_OVERSET | ROW_OWNER SCHEMA CONSTRAINT OVERSET |
| `XfFieldLoc` | `include/XF/Field/Field.h` | 3 | `XF_LOC_` | XF_LOC_NODE XF_LOC_CENT XF_LOC_GP | NODE CENT GP |
| `XfConstraintKind` | `include/XF/Form/Constraint.h` | 6 | `XF_CON_` | XF_CON_SPC XF_CON_DPC XF_CON_MPC_LINEAR XF_CON_MPC_RIGID XF_CON_MPC_RBE XF_CON_CONNECTOR | SPC DPC MPC_LINEAR MPC_RIGID MPC_RBE CONNECTOR |
| `XfRbeType` | `include/XF/Form/Constraint.h` | 3 | `XF_` | XF_RBE1 XF_RBE2 XF_RBE3 | RBE1 RBE2 RBE3 |
| `XfConstraintMethod` | `include/XF/Form/Constraint.h` | 3 | `XF_CONMETHOD_` | XF_CONMETHOD_DIRECT_ROW XF_CONMETHOD_STATIC_COND XF_CONMETHOD_PENALTY | DIRECT_ROW STATIC_COND PENALTY |
| `XfContactStatus` | `include/XF/Form/Contact.h` | 5 | `XF_CONTACT_` | XF_CONTACT_OPEN XF_CONTACT_CLOSED_SLIP XF_CONTACT_STICK XF_CONTACT_SEPARATED XF_CONTACT_QUARANTINE | OPEN CLOSED_SLIP STICK SEPARATED QUARANTINE |
| `XfContactAlg` | `include/XF/Form/Contact.h` | 5 | `XF_CONTACT_ALG_` | XF_CONTACT_ALG_SYMMETRIC_PENALTY XF_CONTACT_ALG_ASYM_PENALTY XF_CONTACT_ALG_AUGMENTED_LAGRANGE XF_CONTACT_ALG_LAGRANGE XF_CONTACT_ALG_MORTAR | SYMMETRIC_PENALTY ASYM_PENALTY AUGMENTED_LAGRANGE LAGRANGE MORTAR |
| `XfFrictionKind` | `include/XF/Form/Contact.h` | 6 | `XF_FRICTION_` | XF_FRICTION_REGULARIZED XF_FRICTION_COULOMB XF_FRICTION_TANAKA XF_FRICTION_DP XF_FRICTION_ANISO XF_FRICTION_USER | REGULARIZED COULOMB TANAKA DP ANISO USER |
| `XfLoadKind` | `include/XF/Form/Load.h` | 8 | `XF_LOAD_` | XF_LOAD_CONCENTRATED XF_LOAD_DISTRIBUTED XF_LOAD_PRESSURE XF_LOAD_THERMAL XF_LOAD_GRAVITY XF_LOAD_INERTIA XF_LOAD_CENTRIFUGAL XF_LOAD_PRESTRESS | CONCENTRATED DISTRIBUTED PRESSURE THERMAL GRAVITY INERTIA CENTRIFUGAL PRESTRESS |
| `XfMeshFormat` | `include/XF/IO/MeshIO.h` | 4 | `XF_MESHIO_` | XF_MESHIO_XCM XF_MESHIO_VTK_LEGACY XF_MESHIO_VTU XF_MESHIO_XT | XCM VTK_LEGACY VTU XT |
| `XfMeshUnitTag` | `include/XF/IO/MeshIO.h` | 4 | `XF_MESHUNIT_` | XF_MESHUNIT_M XF_MESHUNIT_MM XF_MESHUNIT_CM XF_MESHUNIT_IN | M MM CM IN |
| `XfModelFormat` | `include/XF/IO/ModelIO.h` | 3 | `XF_MODELIO_` | XF_MODELIO_XFM XF_MODELIO_XFT XF_MODELIO_JSON | XFM XFT JSON |
| `XfResultFormat` | `include/XF/IO/ResultIO.h` | 4 | `XF_RESIO_` | XF_RESIO_XCR XF_RESIO_VTK XF_RESIO_HDF5 XF_RESIO_TEXT | XCR VTK HDF5 TEXT |
| `XfResultStoreKind` | `include/XF/IO/ResultIO.h` | 2 | `XF_STORE_` | XF_STORE_F64 XF_STORE_F32 | F64 F32 |
| `XfStreamOp` | `include/XF/IO/Stream.h` | 2 | `XF_STREAM_` | XF_STREAM_READ XF_STREAM_WRITE | READ WRITE |
| `XfBackendKind` | `include/XF/Linalg/Backend.h` | 5 | `XF_BACKEND_` | XF_BACKEND_DIRECT XF_BACKEND_ITERATIVE XF_BACKEND_PRECOND XF_BACKEND_EIGEN XF_BACKEND_USER | DIRECT ITERATIVE PRECOND EIGEN USER |
| `XfFallbackReason` | `include/XF/Linalg/Backend.h` | 6 | `XF_FALLBACK_` | XF_FALLBACK_NONE XF_FALLBACK_MEMORY XF_FALLBACK_FILL XF_FALLBACK_SINGULAR XF_FALLBACK_NO_CONVERGE XF_FALLBACK_ABI | NONE MEMORY FILL SINGULAR NO_CONVERGE ABI |
| `XfDenseUplo` | `include/XF/Linalg/Dense.h` | 2 | `XF_DENSE_UPLO_` | XF_DENSE_UPLO_LOWER XF_DENSE_UPLO_UPPER | LOWER UPPER |
| `XfDenseTrans` | `include/XF/Linalg/Dense.h` | 2 | `XF_DENSE_TRANS_` | XF_DENSE_TRANS_N XF_DENSE_TRANS_T | N T |
| `XfEigenKind` | `include/XF/Linalg/Eigen.h` | 7 | `XF_EIGEN_` | XF_EIGEN_NONE XF_EIGEN_LANCZOS_SYM XF_EIGEN_BLOCK_LANCZOS XF_EIGEN_LOBPCG XF_EIGEN_ARNOLDI XF_EIGEN_INVERSE_ITER XF_EIGEN_KRYLOV_SCHUR | NONE LANCZOS_SYM BLOCK_LANCZOS LOBPCG ARNOLDI INVERSE_ITER KRYLOV_SCHUR |
| `XfIterInit` | `include/XF/Linalg/Iter.h` | 2 | `XF_ITER_INIT_` | XF_ITER_INIT_ZERO XF_ITER_INIT_PREV_SOLUTION | ZERO PREV_SOLUTION |
| `XfIterFallbackReason` | `include/XF/Linalg/Iter.h` | 2 | `XF_ITER_FALLBACK_` | XF_ITER_FALLBACK_NONE XF_ITER_FALLBACK_PRECOND | NONE PRECOND |
| `XfOrderingKind` | `include/XF/Linalg/Ordering.h` | 8 | `XF_ORDER_` | XF_ORDER_NATURAL XF_ORDER_AMD XF_ORDER_AMDE XF_ORDER_COLAMD XF_ORDER_RCM XF_ORDER_ND XF_ORDER_NDS XF_ORDER_METIS | NATURAL AMD AMDE COLAMD RCM ND NDS METIS |
| `XfPrecondKind` | `include/XF/Linalg/Precond.h` | 10 | `XF_PRECOND_` | XF_PRECOND_NONE XF_PRECOND_JACOBI XF_PRECOND_ILU0 XF_PRECOND_ILUK XF_PRECOND_ILUT XF_PRECOND_ILUB XF_PRECOND_IC XF_PRECOND_SA_AMG XF_PRECOND_HM_AMG XF_PRECOND_USER | NONE JACOBI ILU0 ILUK ILUT ILUB IC SA_AMG HM_AMG USER |
| `XfMatSymmetry` | `include/XF/Linalg/Sparse.h` | 4 | `XF_MAT_` | XF_MAT_GENERAL XF_MAT_SYMMETRIC XF_MAT_SKEW XF_MAT_INDICATED | GENERAL SYMMETRIC SKEW INDICATED |
| `XfSolverKind` | `include/XF/Linalg/Sparse.h` | 6 | `XF_` | XF_DIRECT_LU XF_DIRECT_LDLT XF_ITER_PCG XF_ITER_GMRES XF_ITER_BICGSTAB XF_ITER_CG_HYPER | DIRECT_LU DIRECT_LDLT ITER_PCG ITER_GMRES ITER_BICGSTAB ITER_CG_HYPER |
| `XfDamageKind` | `include/XF/Material/Damage.h` | 6 | `XF_DAMAGE_` | XF_DAMAGE_SCALAR_ISOTROPIC XF_DAMAGE_TENSOR_KRON XF_DAMAGE_MULTIAXIAL XF_DAMAGE_J2_PLASTIC XF_DAMAGE_COHESIVE XF_DAMAGE_USER | SCALAR_ISOTROPIC TENSOR_KRON MULTIAXIAL J2_PLASTIC COHESIVE USER |
| `XfDamageDriveKind` | `include/XF/Material/Damage.h` | 4 | `XF_DAMAGE_DRIVE_` | XF_DAMAGE_DRIVE_STRESS XF_DAMAGE_DRIVE_ENERGY XF_DAMAGE_DRIVE_STRAIN XF_DAMAGE_DRIVE_TRACTION | STRESS ENERGY STRAIN TRACTION |
| `XfStrainEnergyKind` | `include/XF/Material/Hyperelastic.h` | 6 | `XF_HYPER_` | XF_HYPER_STVK XF_HYPER_MOONEY XF_HYPER_NEO_HOOKEAN XF_HYPER_ARRUDA XF_HYPER_NEEL XF_HYPER_USER | STVK MOONEY NEO_HOOKEAN ARRUDA NEEL USER |
| `XfMatlKind` | `include/XF/Material/MaterialModel.h` | 9 | `XF_MATL_` | XF_MATL_ELASTIC XF_MATL_ORTHO_ELASTIC XF_MATL_PLASTIC XF_MATL_HYPERELASTIC XF_MATL_VISCOELASTIC XF_MATL_DAMAGE XF_MATL_CREEP XF_MATL_THERMAL XF_MATL_USER | ELASTIC ORTHO_ELASTIC PLASTIC HYPERELASTIC VISCOELASTIC DAMAGE CREEP THERMAL USER |
| `XfMatlPersistClass` | `include/XF/Material/MaterialModel.h` | 3 | `XF_MATL_PERSIST_` | XF_MATL_PERSIST_EPHEMERAL XF_MATL_PERSIST_STEP XF_MATL_PERSIST_HISTORY | EPHEMERAL STEP HISTORY |
| `XfYieldKind` | `include/XF/Material/Plasticity.h` | 9 | `XF_YIELD_` | XF_YIELD_J2 XF_YIELD_TRESCA XF_YIELD_HILL48 XF_YIELD_HILL49 XF_YIELD_MOHRCOLUMB XF_YIELD_DRUCKER_PRAGER XF_YIELD_GURSON XF_YIELD_JOHNSON_COOK XF_YIELD_USER | J2 TRESCA HILL48 HILL49 MOHRCOLUMB DRUCKER_PRAGER GURSON JOHNSON_COOK USER |
| `XfFlowRule` | `include/XF/Material/Plasticity.h` | 3 | `XF_FLOW_` | XF_FLOW_ASSOCIATED XF_FLOW_NONASSOC XF_FLOW_USER | ASSOCIATED NONASSOC USER |
| `XfHardeningKind` | `include/XF/Material/Plasticity.h` | 4 | `XF_HARD_` | XF_HARD_NONE XF_HARD_ISOTROPIC XF_HARD_KINEMATIC XF_HARD_COMBINED | NONE ISOTROPIC KINEMATIC COMBINED |
| `XfReturnKind` | `include/XF/Material/Plasticity.h` | 3 | `XF_RETURN_` | XF_RETURN_BACKWARD_EULER XF_RETURN_FORWARD_EXPLICIT XF_RETURN_USER | BACKWARD_EULER FORWARD_EXPLICIT USER |
| `XfViscoKind` | `include/XF/Material/Viscoelastic.h` | 6 | `XF_VISCO_` | XF_VISCO_MAXWELL XF_VISCO_GN XF_VISCO_PRONY_SERIES XF_VISCO_BURGERS XF_VISCO_POTTS XF_VISCO_USER | MAXWELL GN PRONY_SERIES BURGERS POTTS USER |
| `XfUnitDim` | `include/XF/Math/Value.h` | 9 | `XF_UNITDIM_` | XF_UNITDIM_LENGTH XF_UNITDIM_MASS XF_UNITDIM_TIME XF_UNITDIM_FORCE XF_UNITDIM_STRESS XF_UNITDIM_ENERGY XF_UNITDIM_TEMPERATURE XF_UNITDIM_DENSITY XF_UNITDIM_VELOCITY | LENGTH MASS TIME FORCE STRESS ENERGY TEMPERATURE DENSITY VELOCITY |
| `XfUnitSet` | `include/XF/Mesh/Mesh.h` | 4 | `XF_UNIT_` | XF_UNIT_SI XF_UNIT_MM_MKG_S XF_UNIT_M_KG_MS XF_UNIT_INCH_LBF | SI MM_MKG_S M_KG_MS INCH_LBF |
| `XfElemType` | `include/XF/Mesh/Mesh.h` | 23 | `XF_ELEM_` | XF_ELEM_POINT XF_ELEM_LINE XF_ELEM_TRI2 XF_ELEM_TRI3 XF_ELEM_QUAD4 XF_ELEM_QUAD8 XF_ELEM_TET4 XF_ELEM_TET10 XF_ELEM_HEX8 XF_ELEM_HEX20 XF_ELEM_PENTA6 XF_ELEM_PENTA15 XF_ELEM_PYRAM5 XF_ELEM_WEDGE6 XF_ELEM_WEDGE15 XF_ELEM_SHELL3 XF_ELEM_SHELL4 XF_ELEM_SHELL6 XF_ELEM_SHELL8 XF_ELEM_VOICE8 XF_ELEM_LAYER4 XF_ELEM_PENTA6L XF_ELEM_HEX8L | POINT LINE TRI2 TRI3 QUAD4 QUAD8 TET4 TET10 HEX8 HEX20 PENTA6 PENTA15 PYRAM5 WEDGE6 WEDGE15 SHELL3 SHELL4 SHELL6 SHELL8 VOICE8 LAYER4 PENTA6L HEX8L |
| `XfQualityMetric` | `include/XF/Mesh/Quality.h` | 7 | `XF_METRIC_` | XF_METRIC_ASPECT XF_METRIC_SKEW XF_METRIC_WARP XF_METRIC_JACOBIAN_RATIO XF_METRIC_RADIUS_RATIO XF_METRIC_THICKNESS XF_METRIC_COUNT | ASPECT SKEW WARP JACOBIAN_RATIO RADIUS_RATIO THICKNESS COUNT |
| `XfQualityGrade` | `include/XF/Mesh/Quality.h` | 6 | `XF_QG_` | XF_QG_Q0 XF_QG_Q1 XF_QG_Q2 XF_QG_Q3 XF_QG_Q4 XF_QG_COUNT | Q0 Q1 Q2 Q3 Q4 COUNT |
| `XfOrderMethod` | `include/XF/Mesh/Renumber.h` | 6 | `XF_ORDER_` | XF_ORDER_NATURAL XF_ORDER_AMD XF_ORDER_COLAMD XF_ORDER_RCM XF_ORDER_ND XF_ORDER_AUTO | NATURAL AMD COLAMD RCM ND AUTO |
| `XfRenumberTarget` | `include/XF/Mesh/Renumber.h` | 4 | `XF_RENUM_` | XF_RENUM_NONE XF_RENUM_NODE XF_RENUM_ELEM XF_RENUM_DOF | NONE NODE ELEM DOF |
| `XfRepairStep` | `include/XF/Mesh/Repair.h` | 7 | `XF_REPAIR_STEP_` | XF_REPAIR_STEP_NONE XF_REPAIR_STEP_WELD XF_REPAIR_STEP_SEW XF_REPAIR_STEP_DEGEN XF_REPAIR_STEP_ORIENT XF_REPAIR_STEP_REGION XF_REPAIR_STEP_QUALITY | NONE WELD SEW DEGEN ORIENT REGION QUALITY |
| `XfRepairAction` | `include/XF/Mesh/Repair.h` | 4 | `XF_REPAIR_ACT_` | XF_REPAIR_ACT_NONE XF_REPAIR_ACT_AUTO XF_REPAIR_ACT_REPORT XF_REPAIR_ACT_REJECTED | NONE AUTO REPORT REJECTED |
| `XfSewBreakReason` | `include/XF/Mesh/Sew.h` | 6 | `XF_SEW_BREAK_` | XF_SEW_BREAK_NONE XF_SEW_BREAK_NOT_CONFORM XF_SEW_BREAK_CRACK XF_SEW_BREAK_DUPLICATE XF_SEW_BREAK_ORIENTATION XF_SEW_BREAK_NON_MANIFOLD | NONE NOT_CONFORM CRACK DUPLICATE ORIENTATION NON_MANIFOLD |
| `XfSymmKind` | `include/XF/Mesh/Symmetry.h` | 4 | `XF_SYMM_` | XF_SYMM_NONE XF_SYMM_MIRROR XF_SYMM_ROT XF_SYMM_ROT_MIRROR | NONE MIRROR ROT ROT_MIRROR |
| `XfSymmCheckItem` | `include/XF/Mesh/Symmetry.h` | 7 | `XF_SYMCHK_` | XF_SYMCHK_NONE XF_SYMCHK_LOAD XF_SYMCHK_CONSTRAINT XF_SYMCHK_MATERIAL XF_SYMCHK_CONTACT XF_SYMCHK_POST XF_SYMCHK_COUNT | NONE LOAD CONSTRAINT MATERIAL CONTACT POST COUNT |
| `XfSymmParity` | `include/XF/Mesh/Symmetry.h` | 4 | `XF_SYMM_PARITY_` | XF_SYMM_PARITY_UNVERIFIED XF_SYMM_PARITY_EVEN XF_SYMM_PARITY_ODD XF_SYMM_PARITY_MIXED | UNVERIFIED EVEN ODD MIXED |
| `XfInterpMode` | `include/XF/Post/Derived.h` | 5 | `XF_INTERP_` | XF_INTERP_NONE XF_INTERP_GP XF_INTERP_NODAL_EXT XF_INTERP_NODAL_AVG XF_INTERP_CELL | NONE GP NODAL_EXT NODAL_AVG CELL |
| `XfAveraging` | `include/XF/Post/Derived.h` | 6 | `XF_AVE_` | XF_AVE_NONE XF_AVE_PLAIN XF_AVE_AREA XF_AVE_VOLUME XF_AVE_EDGE_MID XF_AVE_IGAUSS_WEIGHT | NONE PLAIN AREA VOLUME EDGE_MID IGAUSS_WEIGHT |
| `XfThicknessDir` | `include/XF/Post/Derived.h` | 4 | `XF_THICK_` | XF_THICK_NONE XF_THICK_EXCLUDE XF_THICK_INCLUDE XF_THICK_TOP_BOT | NONE EXCLUDE INCLUDE TOP_BOT |
| `XfTimeSel` | `include/XF/Post/Derived.h` | 5 | `XF_TIME_` | XF_TIME_NONE XF_TIME_LAST XF_TIME_PEAK XF_TIME_RANGE_INTEG XF_TIME_RANGE_AVG | NONE LAST PEAK RANGE_INTEG RANGE_AVG |
| `XfStepKind` | `include/XF/Solver/Analysis.h` | 8 | `XF_STEPKIND_` | XF_STEPKIND_STATIC XF_STEPKIND_TRANSIENT XF_STEPKIND_MODAL XF_STEPKIND_HEAT XF_STEPKIND_FLUID XF_STEPKIND_COUPLED XF_STEPKIND_OPTIMIZE XF_STEPKIND_FATIGUE | STATIC TRANSIENT MODAL HEAT FLUID COUPLED OPTIMIZE FATIGUE |
| `XfRampKind` | `include/XF/Solver/Analysis.h` | 8 | `XF_RAMP_` | XF_RAMP_CONST XF_RAMP_LINEAR XF_RAMP_STEP XF_RAMP_EXP XF_RAMP_SIN XF_RAMP_SMOOTH XF_RAMP_TABLE XF_RAMP_USER | CONST LINEAR STEP EXP SIN SMOOTH TABLE USER |
| `XfStepOutcome` | `include/XF/Solver/Convergence.h` | 8 | `XF_STEP_` | XF_STEP_CONTINUE XF_STEP_CONVERGED XF_STEP_CUTBACK XF_STEP_POSTFAILURE XF_STEP_TERM_MAXCUTBACK XF_STEP_TERM_TOLERANCE XF_STEP_TERM_MININC XF_STEP_TERM_NOSOLUTION | CONTINUE CONVERGED CUTBACK POSTFAILURE TERM_MAXCUTBACK TERM_TOLERANCE TERM_MININC TERM_NOSOLUTION |
| `XfConvergeFaultCode` | `include/XF/Solver/Convergence.h` | 15 | `XF_CONV_F_` | XF_CONV_F_NONE XF_CONV_F_FORCE_RESIDUAL XF_CONV_F_DISP_CORRECTION XF_CONV_F_ENERGY XF_CONV_F_CONTACT_STATE XF_CONV_F_CONTACT_CHURN XF_CONV_F_SLIP XF_CONV_F_TANGENT_SINGULAR XF_CONV_F_LINE_SEARCH XF_CONV_F_ARCLEN XF_CONV_F_SNAPBACK XF_CONV_F_NEGATIVE_JACOBIAN XF_CONV_F_PLASTIC_REMAP XF_CONV_F_ITER_LIMIT XF_CONV_F_DISPLACEMENT_CTRL | NONE FORCE_RESIDUAL DISP_CORRECTION ENERGY CONTACT_STATE CONTACT_CHURN SLIP TANGENT_SINGULAR LINE_SEARCH ARCLEN SNAPBACK NEGATIVE_JACOBIAN PLASTIC_REMAP ITER_LIMIT DISPLACEMENT_CTRL |
| `XfContactFaultMode` | `include/XF/Solver/Convergence.h` | 6 | `XF_CMODE_` | XF_CMODE_NONE XF_CMODE_OPEN_CLOSE XF_CMODE_SLIP XF_CMODE_TIE_OVERCONSTRAIN XF_CMODE_PENETRATION XF_CMODE_NO_TRANSFER | NONE OPEN_CLOSE SLIP TIE_OVERCONSTRAIN PENETRATION NO_TRANSFER |
| `XfConvergeAction` | `include/XF/Solver/Convergence.h` | 13 | `XF_ACT_` | XF_ACT_NONE XF_ACT_REDUCE_STEP XF_ACT_REDUCE_TOLERANCE XF_ACT_ENABLE_LINE_SEARCH XF_ACT_SWITCH_LINALG XF_ACT_RELAX_CONTACT XF_ACT_USE_DISP_CONTROL XF_ACT_USE_ARCLEN XF_ACT_REVIEW_CONSTRAINT XF_ACT_REVIEW_MATERIAL XF_ACT_REVIEW_MESH XF_ACT_REVIEW_LOADING XF_ACT_FIX_MODEL | NONE REDUCE_STEP REDUCE_TOLERANCE ENABLE_LINE_SEARCH SWITCH_LINALG RELAX_CONTACT USE_DISP_CONTROL USE_ARCLEN REVIEW_CONSTRAINT REVIEW_MATERIAL REVIEW_MESH REVIEW_LOADING FIX_MODEL |
| `XfCouplingKind` | `include/XF/Solver/Coupled.h` | 4 | `XF_CPL_` | XF_CPL_SEQ_WEAK XF_CPL_STRONG XF_CPL_EXPLICIT XF_CPL_SEMI_IMPLICIT | SEQ_WEAK STRONG EXPLICIT SEMI_IMPLICIT |
| `XfCosiMasterKind` | `include/XF/Solver/Coupled.h` | 2 | `XF_COSI_XF_` | XF_COSI_XF_MASTER XF_COSI_XF_SLAVE | MASTER SLAVE |
| `XfCycleSpectrumKind` | `include/XF/Solver/CycleSpectrum.h` | 4 | `XF_CYCLE_` | XF_CYCLE_NONE XF_CYCLE_TIMEHIST XF_CYCLE_SPECTRUM XF_CYCLE_PSD | NONE TIMEHIST SPECTRUM PSD |
| `XfCycleCountMethod` | `include/XF/Solver/CycleSpectrum.h` | 5 | `XF_CYCLEM_` | XF_CYCLEM_NONE XF_CYCLEM_RAINFLOW XF_CYCLEM_DIRLIK XF_CYCLEM_MORROW XF_CYCLEM_NARROWBAND | NONE RAINFLOW DIRLIK MORROW NARROWBAND |
| `XfHourglassKind` | `include/XF/Solver/Explicit.h` | 5 | `XF_HG_` | XF_HG_NONE_VISCOUS XF_HG_VISCOUS XF_HG_BBAR XF_HG_BROYDEN XF_HG_STIFFENING | NONE_VISCOUS VISCOUS BBAR BROYDEN STIFFENING |
| `XfExplicitContactAlg` | `include/XF/Solver/Explicit.h` | 3 | `XF_EXCONTACT_` | XF_EXCONTACT_PENALTY XF_EXCONTACT_TIE XF_EXCONTACT_LAG | PENALTY TIE LAG |
| `XfFatigueKind` | `include/XF/Solver/Fatigue.h` | 6 | `XF_FAT_` | XF_FAT_SN XF_FAT_EPSN XF_FAT_WELD XF_FAT_CRITICAL XF_FAT_CRACK XF_FAT_TMF | SN EPSN WELD CRITICAL CRACK TMF |
| `XfMultiaxialMethod` | `include/XF/Solver/Fatigue.h` | 4 | `XF_MPFA_` | XF_MPFA_EQUIV_STRESS XF_MPFA_CRITICAL_PLANE XF_MPFA_TENSOR XF_MPFA_USER | EQUIV_STRESS CRITICAL_PLANE TENSOR USER |
| `XfMeanStressKind` | `include/XF/Solver/Fatigue.h` | 7 | `XF_MEAN_` | XF_MEAN_NONE XF_MEAN_MORROW XF_MEAN_SMITH XF_MEAN_GOODMAN XF_MEAN_USER XF_MEAN_GERBER XF_MEAN_SODERBERG | NONE MORROW SMITH GOODMAN USER GERBER SODERBERG |
| `XfFatigueDamageRule` | `include/XF/Solver/Fatigue.h` | 2 | `XF_DAMRULE_` | XF_DAMRULE_NONE XF_DAMRULE_MINER | NONE MINER |
| `XfFatigueConservItem` | `include/XF/Solver/Fatigue.h` | 10 | `XF_CONSERV_` | XF_CONSERV_GOODMAN XF_CONSERV_SODERBERG XF_CONSERV_NOMINAL XF_CONSERV_HOTSPOT XF_CONSERV_MINER XF_CONSERV_VONMISES XF_CONSERV_RESIDUAL XF_CONSERV_DIRLIK XF_CONSERV_BASE_SN XF_CONSERV_GRID | GOODMAN SODERBERG NOMINAL HOTSPOT MINER VONMISES RESIDUAL DIRLIK BASE_SN GRID |
| `XfFluidModel` | `include/XF/Solver/Fluid.h` | 3 | `XF_FLUID_` | XF_FLUID_INCOMPRESSIBLE XF_FLUID_WEAK_COMPRESS XF_FLUID_COMPRESSIBLE | INCOMPRESSIBLE WEAK_COMPRESS COMPRESSIBLE |
| `XfPressureCoupling` | `include/XF/Solver/Fluid.h` | 4 | `XF_PC_` | XF_PC_SIMPLE XF_PC_SIMPLEC XF_PC_PISO XF_PC_ROSSI | SIMPLE SIMPLEC PISO ROSSI |
| `XfTurbulenceKind` | `include/XF/Solver/Fluid.h` | 7 | `XF_TURB_` | XF_TURB_LAMINAR XF_TURB_STD_KE XF_TURB_RNG_KE XF_TURB_KW_SST XF_TURB_KW XF_TURB_LES XF_TURB_USER | LAMINAR STD_KE RNG_KE KW_SST KW LES USER |
| `XfMultiphaseKind` | `include/XF/Solver/Fluid.h` | 5 | `XF_MP_` | XF_MP_SINGLE XF_MP_VOF XF_MP_MIXED XF_MP_EULERIAN XF_MP_DPM | SINGLE VOF MIXED EULERIAN DPM |
| `XfHeatScheme` | `include/XF/Solver/Heat.h` | 2 | `XF_HEAT_` | XF_HEAT_BE XF_HEAT_CN | BE CN |
| `XfPhaseKind` | `include/XF/Solver/Heat.h` | 5 | `XF_PHASE_` | XF_PHASE_NONE XF_PHASE_MELT XF_PHASE_FREEZE XF_PHASE_SUBLIM XF_PHASE_USER | NONE MELT FREEZE SUBLIM USER |
| `XfTrajKind` | `include/XF/Solver/Nonlinear.h` | 4 | `XF_TRAJ_` | XF_TRAJ_TIME_CONTROL XF_TRAJ_DISP_CONTROL XF_TRAJ_FORCE_CONTROL XF_TRAJ_ARCLEN | TIME_CONTROL DISP_CONTROL FORCE_CONTROL ARCLEN |
| `XfOptKind` | `include/XF/Solver/Optimization.h` | 5 | `XF_OPT_` | XF_OPT_TOPOLOGY XF_OPT_SIZE XF_OPT_SHAPE XF_OPT_THICK XF_OPT_PARAM | TOPOLOGY SIZE SHAPE THICK PARAM |
| `XfSensMethod` | `include/XF/Solver/Optimization.h` | 4 | `XF_SENS_` | XF_SENS_ADJOINT XF_SENS_FD XF_SENS_COMPLEX XF_SENS_ENHANCED | ADJOINT FD COMPLEX ENHANCED |
| `XfSurrogateKind` | `include/XF/Solver/Optimization.h` | 5 | `XF_SURRO_` | XF_SURRO_NONE XF_SURRO_RBF XF_SURRO_POD XF_SURRO_GPR XF_SURRO_NN | NONE RBF POD GPR NN |
| `XfSpectralKind` | `include/XF/Solver/Spectral.h` | 5 | `XF_SPEC_` | XF_SPEC_MODAL XF_SPEC_BUCKLING XF_SPEC_HARMONIC XF_SPEC_TRANSIENT_R XF_SPEC_RANDOM | MODAL BUCKLING HARMONIC TRANSIENT_R RANDOM |
| `XfMassNorm` | `include/XF/Solver/Spectral.h` | 3 | `XF_MASSNORM_` | XF_MASSNORM_MASS XF_MASSNORM_UNIT XF_MASSNORM_STIFF | MASS UNIT STIFF |
| `XfNewmarkKind` | `include/XF/Solver/Transient.h` | 3 | `XF_NEWMARK_` | XF_NEWMARK_AVERAGE_ACCEL XF_NEWMARK_LINEAR_ACCEL XF_NEWMARK_GENERAL | AVERAGE_ACCEL LINEAR_ACCEL GENERAL |
| `XfDampingKind` | `include/XF/Solver/Transient.h` | 4 | `XF_DAMP_` | XF_DAMP_NONE XF_DAMP_RAYLEIGH XF_DAMP_MODAL XF_DAMP_NUMERIC | NONE RAYLEIGH MODAL NUMERIC |

### 5.2 机器可读族表块（**门禁的前提** · 门禁据此对拍公共头族表）

> 由 `python3 tools/family_name.py --emit-family-table --root .` 生成；
> 格式：`F <族类型名> <声明头> <成员全名> <简称>`。

```family-table
F XfRegKind include/XF/Comp/Registry.h XF_REG_ELEMENT ELEMENT
F XfRegKind include/XF/Comp/Registry.h XF_REG_MATERIAL MATERIAL
F XfRegKind include/XF/Comp/Registry.h XF_REG_YIELD YIELD
F XfRegKind include/XF/Comp/Registry.h XF_REG_DERIVED DERIVED
F XfRegKind include/XF/Comp/Registry.h XF_REG_QUAD QUAD
F XfRegKind include/XF/Comp/Registry.h XF_REG_LINALG LINALG
F XfRegKind include/XF/Comp/Registry.h XF_REG_POST POST
F XfRegKind include/XF/Comp/Registry.h XF_REG_PLUGOUT PLUGOUT
F XfEventKind include/XF/Comp/Registry.h XF_EVENT_PROGRESS PROGRESS
F XfEventKind include/XF/Comp/Registry.h XF_EVENT_STEP_DONE STEP_DONE
F XfEventKind include/XF/Comp/Registry.h XF_EVENT_DIAG DIAG
F XfEventKind include/XF/Comp/Registry.h XF_EVENT_PLUGIN PLUGIN
F XfEventKind include/XF/Comp/Registry.h XF_EVENT_CANCEL CANCEL
F XfDiagLevel include/XF/Core/Diag.h XF_DIAG_INFO INFO
F XfDiagLevel include/XF/Core/Diag.h XF_DIAG_NOTE NOTE
F XfDiagLevel include/XF/Core/Diag.h XF_DIAG_WARNING WARNING
F XfDiagLevel include/XF/Core/Diag.h XF_DIAG_ERROR ERROR
F XfDiagLevel include/XF/Core/Diag.h XF_DIAG_FATAL FATAL
F XfValueKind include/XF/Core/Entity.h XF_VALUE_F64 F64
F XfValueKind include/XF/Core/Entity.h XF_VALUE_F32 F32
F XfValueKind include/XF/Core/Entity.h XF_VALUE_I32 I32
F XfValueKind include/XF/Core/Entity.h XF_VALUE_BOOL BOOL
F XfBeamModel include/XF/Elem/Beam.h XF_BEAM_EULER_BERNOLLI EULER_BERNOLLI
F XfBeamModel include/XF/Elem/Beam.h XF_BEAM_TIMOSHENKO TIMOSHENKO
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_SHAPE SHAPE
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_STIFF STIFF
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_INT_FORCE INT_FORCE
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_MASS MASS
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_DAMPING DAMPING
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_TRANSPORT TRANSPORT
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_MIDSURF MIDSURF
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_HOURGLASS HOURGLASS
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_LOCKING LOCKING
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_LAYER LAYER
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_GAUSS_OUT GAUSS_OUT
F XfEvalItem include/XF/Elem/Eval.h XF_EVAL_ITEM_NODAL_OUT NODAL_OUT
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_DIRICHLET DIRICHLET
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_NEUMANN NEUMANN
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_ROBIN ROBIN
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_SYMMETRY SYMMETRY
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_ANTI ANTI
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_RADIATE RADIATE
F XfBoundaryKind include/XF/Field/Boundary.h XF_BC_FARFIELD FARFIELD
F XfBoundarySymKind include/XF/Field/Boundary.h XF_SYM_PERIODIC PERIODIC
F XfBoundarySymKind include/XF/Field/Boundary.h XF_SYM_MIRROR MIRROR
F XfBoundarySymKind include/XF/Field/Boundary.h XF_SYM_ANTIMIRROR ANTIMIRROR
F XfBoundarySymKind include/XF/Field/Boundary.h XF_SYM_CYCLIC_AXIS CYCLIC_AXIS
F XfDofSubsetKind include/XF/Field/DofReorder.h XF_DOF_SPLIT_ROW_OWNER ROW_OWNER
F XfDofSubsetKind include/XF/Field/DofReorder.h XF_DOF_SPLIT_SCHEMA SCHEMA
F XfDofSubsetKind include/XF/Field/DofReorder.h XF_DOF_SPLIT_CONSTRAINT CONSTRAINT
F XfDofSubsetKind include/XF/Field/DofReorder.h XF_DOF_SPLIT_OVERSET OVERSET
F XfFieldLoc include/XF/Field/Field.h XF_LOC_NODE NODE
F XfFieldLoc include/XF/Field/Field.h XF_LOC_CENT CENT
F XfFieldLoc include/XF/Field/Field.h XF_LOC_GP GP
F XfConstraintKind include/XF/Form/Constraint.h XF_CON_SPC SPC
F XfConstraintKind include/XF/Form/Constraint.h XF_CON_DPC DPC
F XfConstraintKind include/XF/Form/Constraint.h XF_CON_MPC_LINEAR MPC_LINEAR
F XfConstraintKind include/XF/Form/Constraint.h XF_CON_MPC_RIGID MPC_RIGID
F XfConstraintKind include/XF/Form/Constraint.h XF_CON_MPC_RBE MPC_RBE
F XfConstraintKind include/XF/Form/Constraint.h XF_CON_CONNECTOR CONNECTOR
F XfRbeType include/XF/Form/Constraint.h XF_RBE1 RBE1
F XfRbeType include/XF/Form/Constraint.h XF_RBE2 RBE2
F XfRbeType include/XF/Form/Constraint.h XF_RBE3 RBE3
F XfConstraintMethod include/XF/Form/Constraint.h XF_CONMETHOD_DIRECT_ROW DIRECT_ROW
F XfConstraintMethod include/XF/Form/Constraint.h XF_CONMETHOD_STATIC_COND STATIC_COND
F XfConstraintMethod include/XF/Form/Constraint.h XF_CONMETHOD_PENALTY PENALTY
F XfContactStatus include/XF/Form/Contact.h XF_CONTACT_OPEN OPEN
F XfContactStatus include/XF/Form/Contact.h XF_CONTACT_CLOSED_SLIP CLOSED_SLIP
F XfContactStatus include/XF/Form/Contact.h XF_CONTACT_STICK STICK
F XfContactStatus include/XF/Form/Contact.h XF_CONTACT_SEPARATED SEPARATED
F XfContactStatus include/XF/Form/Contact.h XF_CONTACT_QUARANTINE QUARANTINE
F XfContactAlg include/XF/Form/Contact.h XF_CONTACT_ALG_SYMMETRIC_PENALTY SYMMETRIC_PENALTY
F XfContactAlg include/XF/Form/Contact.h XF_CONTACT_ALG_ASYM_PENALTY ASYM_PENALTY
F XfContactAlg include/XF/Form/Contact.h XF_CONTACT_ALG_AUGMENTED_LAGRANGE AUGMENTED_LAGRANGE
F XfContactAlg include/XF/Form/Contact.h XF_CONTACT_ALG_LAGRANGE LAGRANGE
F XfContactAlg include/XF/Form/Contact.h XF_CONTACT_ALG_MORTAR MORTAR
F XfFrictionKind include/XF/Form/Contact.h XF_FRICTION_REGULARIZED REGULARIZED
F XfFrictionKind include/XF/Form/Contact.h XF_FRICTION_COULOMB COULOMB
F XfFrictionKind include/XF/Form/Contact.h XF_FRICTION_TANAKA TANAKA
F XfFrictionKind include/XF/Form/Contact.h XF_FRICTION_DP DP
F XfFrictionKind include/XF/Form/Contact.h XF_FRICTION_ANISO ANISO
F XfFrictionKind include/XF/Form/Contact.h XF_FRICTION_USER USER
F XfLoadKind include/XF/Form/Load.h XF_LOAD_CONCENTRATED CONCENTRATED
F XfLoadKind include/XF/Form/Load.h XF_LOAD_DISTRIBUTED DISTRIBUTED
F XfLoadKind include/XF/Form/Load.h XF_LOAD_PRESSURE PRESSURE
F XfLoadKind include/XF/Form/Load.h XF_LOAD_THERMAL THERMAL
F XfLoadKind include/XF/Form/Load.h XF_LOAD_GRAVITY GRAVITY
F XfLoadKind include/XF/Form/Load.h XF_LOAD_INERTIA INERTIA
F XfLoadKind include/XF/Form/Load.h XF_LOAD_CENTRIFUGAL CENTRIFUGAL
F XfLoadKind include/XF/Form/Load.h XF_LOAD_PRESTRESS PRESTRESS
F XfMeshFormat include/XF/IO/MeshIO.h XF_MESHIO_XCM XCM
F XfMeshFormat include/XF/IO/MeshIO.h XF_MESHIO_VTK_LEGACY VTK_LEGACY
F XfMeshFormat include/XF/IO/MeshIO.h XF_MESHIO_VTU VTU
F XfMeshFormat include/XF/IO/MeshIO.h XF_MESHIO_XT XT
F XfMeshUnitTag include/XF/IO/MeshIO.h XF_MESHUNIT_M M
F XfMeshUnitTag include/XF/IO/MeshIO.h XF_MESHUNIT_MM MM
F XfMeshUnitTag include/XF/IO/MeshIO.h XF_MESHUNIT_CM CM
F XfMeshUnitTag include/XF/IO/MeshIO.h XF_MESHUNIT_IN IN
F XfModelFormat include/XF/IO/ModelIO.h XF_MODELIO_XFM XFM
F XfModelFormat include/XF/IO/ModelIO.h XF_MODELIO_XFT XFT
F XfModelFormat include/XF/IO/ModelIO.h XF_MODELIO_JSON JSON
F XfResultFormat include/XF/IO/ResultIO.h XF_RESIO_XCR XCR
F XfResultFormat include/XF/IO/ResultIO.h XF_RESIO_VTK VTK
F XfResultFormat include/XF/IO/ResultIO.h XF_RESIO_HDF5 HDF5
F XfResultFormat include/XF/IO/ResultIO.h XF_RESIO_TEXT TEXT
F XfResultStoreKind include/XF/IO/ResultIO.h XF_STORE_F64 F64
F XfResultStoreKind include/XF/IO/ResultIO.h XF_STORE_F32 F32
F XfStreamOp include/XF/IO/Stream.h XF_STREAM_READ READ
F XfStreamOp include/XF/IO/Stream.h XF_STREAM_WRITE WRITE
F XfBackendKind include/XF/Linalg/Backend.h XF_BACKEND_DIRECT DIRECT
F XfBackendKind include/XF/Linalg/Backend.h XF_BACKEND_ITERATIVE ITERATIVE
F XfBackendKind include/XF/Linalg/Backend.h XF_BACKEND_PRECOND PRECOND
F XfBackendKind include/XF/Linalg/Backend.h XF_BACKEND_EIGEN EIGEN
F XfBackendKind include/XF/Linalg/Backend.h XF_BACKEND_USER USER
F XfFallbackReason include/XF/Linalg/Backend.h XF_FALLBACK_NONE NONE
F XfFallbackReason include/XF/Linalg/Backend.h XF_FALLBACK_MEMORY MEMORY
F XfFallbackReason include/XF/Linalg/Backend.h XF_FALLBACK_FILL FILL
F XfFallbackReason include/XF/Linalg/Backend.h XF_FALLBACK_SINGULAR SINGULAR
F XfFallbackReason include/XF/Linalg/Backend.h XF_FALLBACK_NO_CONVERGE NO_CONVERGE
F XfFallbackReason include/XF/Linalg/Backend.h XF_FALLBACK_ABI ABI
F XfDenseUplo include/XF/Linalg/Dense.h XF_DENSE_UPLO_LOWER LOWER
F XfDenseUplo include/XF/Linalg/Dense.h XF_DENSE_UPLO_UPPER UPPER
F XfDenseTrans include/XF/Linalg/Dense.h XF_DENSE_TRANS_N N
F XfDenseTrans include/XF/Linalg/Dense.h XF_DENSE_TRANS_T T
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_NONE NONE
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_LANCZOS_SYM LANCZOS_SYM
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_BLOCK_LANCZOS BLOCK_LANCZOS
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_LOBPCG LOBPCG
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_ARNOLDI ARNOLDI
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_INVERSE_ITER INVERSE_ITER
F XfEigenKind include/XF/Linalg/Eigen.h XF_EIGEN_KRYLOV_SCHUR KRYLOV_SCHUR
F XfIterInit include/XF/Linalg/Iter.h XF_ITER_INIT_ZERO ZERO
F XfIterInit include/XF/Linalg/Iter.h XF_ITER_INIT_PREV_SOLUTION PREV_SOLUTION
F XfIterFallbackReason include/XF/Linalg/Iter.h XF_ITER_FALLBACK_NONE NONE
F XfIterFallbackReason include/XF/Linalg/Iter.h XF_ITER_FALLBACK_PRECOND PRECOND
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_NATURAL NATURAL
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_AMD AMD
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_AMDE AMDE
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_COLAMD COLAMD
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_RCM RCM
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_ND ND
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_NDS NDS
F XfOrderingKind include/XF/Linalg/Ordering.h XF_ORDER_METIS METIS
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_NONE NONE
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_JACOBI JACOBI
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_ILU0 ILU0
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_ILUK ILUK
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_ILUT ILUT
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_ILUB ILUB
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_IC IC
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_SA_AMG SA_AMG
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_HM_AMG HM_AMG
F XfPrecondKind include/XF/Linalg/Precond.h XF_PRECOND_USER USER
F XfMatSymmetry include/XF/Linalg/Sparse.h XF_MAT_GENERAL GENERAL
F XfMatSymmetry include/XF/Linalg/Sparse.h XF_MAT_SYMMETRIC SYMMETRIC
F XfMatSymmetry include/XF/Linalg/Sparse.h XF_MAT_SKEW SKEW
F XfMatSymmetry include/XF/Linalg/Sparse.h XF_MAT_INDICATED INDICATED
F XfSolverKind include/XF/Linalg/Sparse.h XF_DIRECT_LU DIRECT_LU
F XfSolverKind include/XF/Linalg/Sparse.h XF_DIRECT_LDLT DIRECT_LDLT
F XfSolverKind include/XF/Linalg/Sparse.h XF_ITER_PCG ITER_PCG
F XfSolverKind include/XF/Linalg/Sparse.h XF_ITER_GMRES ITER_GMRES
F XfSolverKind include/XF/Linalg/Sparse.h XF_ITER_BICGSTAB ITER_BICGSTAB
F XfSolverKind include/XF/Linalg/Sparse.h XF_ITER_CG_HYPER ITER_CG_HYPER
F XfDamageKind include/XF/Material/Damage.h XF_DAMAGE_SCALAR_ISOTROPIC SCALAR_ISOTROPIC
F XfDamageKind include/XF/Material/Damage.h XF_DAMAGE_TENSOR_KRON TENSOR_KRON
F XfDamageKind include/XF/Material/Damage.h XF_DAMAGE_MULTIAXIAL MULTIAXIAL
F XfDamageKind include/XF/Material/Damage.h XF_DAMAGE_J2_PLASTIC J2_PLASTIC
F XfDamageKind include/XF/Material/Damage.h XF_DAMAGE_COHESIVE COHESIVE
F XfDamageKind include/XF/Material/Damage.h XF_DAMAGE_USER USER
F XfDamageDriveKind include/XF/Material/Damage.h XF_DAMAGE_DRIVE_STRESS STRESS
F XfDamageDriveKind include/XF/Material/Damage.h XF_DAMAGE_DRIVE_ENERGY ENERGY
F XfDamageDriveKind include/XF/Material/Damage.h XF_DAMAGE_DRIVE_STRAIN STRAIN
F XfDamageDriveKind include/XF/Material/Damage.h XF_DAMAGE_DRIVE_TRACTION TRACTION
F XfStrainEnergyKind include/XF/Material/Hyperelastic.h XF_HYPER_STVK STVK
F XfStrainEnergyKind include/XF/Material/Hyperelastic.h XF_HYPER_MOONEY MOONEY
F XfStrainEnergyKind include/XF/Material/Hyperelastic.h XF_HYPER_NEO_HOOKEAN NEO_HOOKEAN
F XfStrainEnergyKind include/XF/Material/Hyperelastic.h XF_HYPER_ARRUDA ARRUDA
F XfStrainEnergyKind include/XF/Material/Hyperelastic.h XF_HYPER_NEEL NEEL
F XfStrainEnergyKind include/XF/Material/Hyperelastic.h XF_HYPER_USER USER
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_ELASTIC ELASTIC
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_ORTHO_ELASTIC ORTHO_ELASTIC
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_PLASTIC PLASTIC
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_HYPERELASTIC HYPERELASTIC
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_VISCOELASTIC VISCOELASTIC
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_DAMAGE DAMAGE
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_CREEP CREEP
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_THERMAL THERMAL
F XfMatlKind include/XF/Material/MaterialModel.h XF_MATL_USER USER
F XfMatlPersistClass include/XF/Material/MaterialModel.h XF_MATL_PERSIST_EPHEMERAL EPHEMERAL
F XfMatlPersistClass include/XF/Material/MaterialModel.h XF_MATL_PERSIST_STEP STEP
F XfMatlPersistClass include/XF/Material/MaterialModel.h XF_MATL_PERSIST_HISTORY HISTORY
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_J2 J2
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_TRESCA TRESCA
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_HILL48 HILL48
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_HILL49 HILL49
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_MOHRCOLUMB MOHRCOLUMB
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_DRUCKER_PRAGER DRUCKER_PRAGER
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_GURSON GURSON
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_JOHNSON_COOK JOHNSON_COOK
F XfYieldKind include/XF/Material/Plasticity.h XF_YIELD_USER USER
F XfFlowRule include/XF/Material/Plasticity.h XF_FLOW_ASSOCIATED ASSOCIATED
F XfFlowRule include/XF/Material/Plasticity.h XF_FLOW_NONASSOC NONASSOC
F XfFlowRule include/XF/Material/Plasticity.h XF_FLOW_USER USER
F XfHardeningKind include/XF/Material/Plasticity.h XF_HARD_NONE NONE
F XfHardeningKind include/XF/Material/Plasticity.h XF_HARD_ISOTROPIC ISOTROPIC
F XfHardeningKind include/XF/Material/Plasticity.h XF_HARD_KINEMATIC KINEMATIC
F XfHardeningKind include/XF/Material/Plasticity.h XF_HARD_COMBINED COMBINED
F XfReturnKind include/XF/Material/Plasticity.h XF_RETURN_BACKWARD_EULER BACKWARD_EULER
F XfReturnKind include/XF/Material/Plasticity.h XF_RETURN_FORWARD_EXPLICIT FORWARD_EXPLICIT
F XfReturnKind include/XF/Material/Plasticity.h XF_RETURN_USER USER
F XfViscoKind include/XF/Material/Viscoelastic.h XF_VISCO_MAXWELL MAXWELL
F XfViscoKind include/XF/Material/Viscoelastic.h XF_VISCO_GN GN
F XfViscoKind include/XF/Material/Viscoelastic.h XF_VISCO_PRONY_SERIES PRONY_SERIES
F XfViscoKind include/XF/Material/Viscoelastic.h XF_VISCO_BURGERS BURGERS
F XfViscoKind include/XF/Material/Viscoelastic.h XF_VISCO_POTTS POTTS
F XfViscoKind include/XF/Material/Viscoelastic.h XF_VISCO_USER USER
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_LENGTH LENGTH
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_MASS MASS
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_TIME TIME
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_FORCE FORCE
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_STRESS STRESS
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_ENERGY ENERGY
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_TEMPERATURE TEMPERATURE
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_DENSITY DENSITY
F XfUnitDim include/XF/Math/Value.h XF_UNITDIM_VELOCITY VELOCITY
F XfUnitSet include/XF/Mesh/Mesh.h XF_UNIT_SI SI
F XfUnitSet include/XF/Mesh/Mesh.h XF_UNIT_MM_MKG_S MM_MKG_S
F XfUnitSet include/XF/Mesh/Mesh.h XF_UNIT_M_KG_MS M_KG_MS
F XfUnitSet include/XF/Mesh/Mesh.h XF_UNIT_INCH_LBF INCH_LBF
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_POINT POINT
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_LINE LINE
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_TRI2 TRI2
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_TRI3 TRI3
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_QUAD4 QUAD4
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_QUAD8 QUAD8
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_TET4 TET4
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_TET10 TET10
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_HEX8 HEX8
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_HEX20 HEX20
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_PENTA6 PENTA6
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_PENTA15 PENTA15
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_PYRAM5 PYRAM5
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_WEDGE6 WEDGE6
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_WEDGE15 WEDGE15
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_SHELL3 SHELL3
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_SHELL4 SHELL4
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_SHELL6 SHELL6
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_SHELL8 SHELL8
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_VOICE8 VOICE8
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_LAYER4 LAYER4
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_PENTA6L PENTA6L
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_HEX8L HEX8L
F XfElemType include/XF/Mesh/Mesh.h XF_ELEM_BEAM2 BEAM2
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_POINT POINT
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_LINE LINE
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_TRI TRI
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_QUAD QUAD
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_TET TET
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_HEX HEX
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_PENTA PENTA
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_PYRAMID PYRAMID
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_WEDGE WEDGE
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_SHELL SHELL
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_VOICE VOICE
F XfElemFamily include/XF/Mesh/Mesh.h XF_FAMILY_LAYER LAYER
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_ASPECT ASPECT
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_SKEW SKEW
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_WARP WARP
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_JACOBIAN_RATIO JACOBIAN_RATIO
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_RADIUS_RATIO RADIUS_RATIO
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_THICKNESS THICKNESS
F XfQualityMetric include/XF/Mesh/Quality.h XF_METRIC_COUNT COUNT
F XfQualityGrade include/XF/Mesh/Quality.h XF_QG_Q0 Q0
F XfQualityGrade include/XF/Mesh/Quality.h XF_QG_Q1 Q1
F XfQualityGrade include/XF/Mesh/Quality.h XF_QG_Q2 Q2
F XfQualityGrade include/XF/Mesh/Quality.h XF_QG_Q3 Q3
F XfQualityGrade include/XF/Mesh/Quality.h XF_QG_Q4 Q4
F XfQualityGrade include/XF/Mesh/Quality.h XF_QG_COUNT COUNT
F XfOrderMethod include/XF/Mesh/Renumber.h XF_ORDER_NATURAL NATURAL
F XfOrderMethod include/XF/Mesh/Renumber.h XF_ORDER_AMD AMD
F XfOrderMethod include/XF/Mesh/Renumber.h XF_ORDER_COLAMD COLAMD
F XfOrderMethod include/XF/Mesh/Renumber.h XF_ORDER_RCM RCM
F XfOrderMethod include/XF/Mesh/Renumber.h XF_ORDER_ND ND
F XfOrderMethod include/XF/Mesh/Renumber.h XF_ORDER_AUTO AUTO
F XfRenumberTarget include/XF/Mesh/Renumber.h XF_RENUM_NONE NONE
F XfRenumberTarget include/XF/Mesh/Renumber.h XF_RENUM_NODE NODE
F XfRenumberTarget include/XF/Mesh/Renumber.h XF_RENUM_ELEM ELEM
F XfRenumberTarget include/XF/Mesh/Renumber.h XF_RENUM_DOF DOF
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_NONE NONE
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_WELD WELD
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_SEW SEW
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_DEGEN DEGEN
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_ORIENT ORIENT
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_REGION REGION
F XfRepairStep include/XF/Mesh/Repair.h XF_REPAIR_STEP_QUALITY QUALITY
F XfRepairAction include/XF/Mesh/Repair.h XF_REPAIR_ACT_NONE NONE
F XfRepairAction include/XF/Mesh/Repair.h XF_REPAIR_ACT_AUTO AUTO
F XfRepairAction include/XF/Mesh/Repair.h XF_REPAIR_ACT_REPORT REPORT
F XfRepairAction include/XF/Mesh/Repair.h XF_REPAIR_ACT_REJECTED REJECTED
F XfSewBreakReason include/XF/Mesh/Sew.h XF_SEW_BREAK_NONE NONE
F XfSewBreakReason include/XF/Mesh/Sew.h XF_SEW_BREAK_NOT_CONFORM NOT_CONFORM
F XfSewBreakReason include/XF/Mesh/Sew.h XF_SEW_BREAK_CRACK CRACK
F XfSewBreakReason include/XF/Mesh/Sew.h XF_SEW_BREAK_DUPLICATE DUPLICATE
F XfSewBreakReason include/XF/Mesh/Sew.h XF_SEW_BREAK_ORIENTATION ORIENTATION
F XfSewBreakReason include/XF/Mesh/Sew.h XF_SEW_BREAK_NON_MANIFOLD NON_MANIFOLD
F XfSymmKind include/XF/Mesh/Symmetry.h XF_SYMM_NONE NONE
F XfSymmKind include/XF/Mesh/Symmetry.h XF_SYMM_MIRROR MIRROR
F XfSymmKind include/XF/Mesh/Symmetry.h XF_SYMM_ROT ROT
F XfSymmKind include/XF/Mesh/Symmetry.h XF_SYMM_ROT_MIRROR ROT_MIRROR
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_NONE NONE
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_LOAD LOAD
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_CONSTRAINT CONSTRAINT
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_MATERIAL MATERIAL
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_CONTACT CONTACT
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_POST POST
F XfSymmCheckItem include/XF/Mesh/Symmetry.h XF_SYMCHK_COUNT COUNT
F XfSymmParity include/XF/Mesh/Symmetry.h XF_SYMM_PARITY_UNVERIFIED UNVERIFIED
F XfSymmParity include/XF/Mesh/Symmetry.h XF_SYMM_PARITY_EVEN EVEN
F XfSymmParity include/XF/Mesh/Symmetry.h XF_SYMM_PARITY_ODD ODD
F XfSymmParity include/XF/Mesh/Symmetry.h XF_SYMM_PARITY_MIXED MIXED
F XfInterpMode include/XF/Post/Derived.h XF_INTERP_NONE NONE
F XfInterpMode include/XF/Post/Derived.h XF_INTERP_GP GP
F XfInterpMode include/XF/Post/Derived.h XF_INTERP_NODAL_EXT NODAL_EXT
F XfInterpMode include/XF/Post/Derived.h XF_INTERP_NODAL_AVG NODAL_AVG
F XfInterpMode include/XF/Post/Derived.h XF_INTERP_CELL CELL
F XfAveraging include/XF/Post/Derived.h XF_AVE_NONE NONE
F XfAveraging include/XF/Post/Derived.h XF_AVE_PLAIN PLAIN
F XfAveraging include/XF/Post/Derived.h XF_AVE_AREA AREA
F XfAveraging include/XF/Post/Derived.h XF_AVE_VOLUME VOLUME
F XfAveraging include/XF/Post/Derived.h XF_AVE_EDGE_MID EDGE_MID
F XfAveraging include/XF/Post/Derived.h XF_AVE_IGAUSS_WEIGHT IGAUSS_WEIGHT
F XfThicknessDir include/XF/Post/Derived.h XF_THICK_NONE NONE
F XfThicknessDir include/XF/Post/Derived.h XF_THICK_EXCLUDE EXCLUDE
F XfThicknessDir include/XF/Post/Derived.h XF_THICK_INCLUDE INCLUDE
F XfThicknessDir include/XF/Post/Derived.h XF_THICK_TOP_BOT TOP_BOT
F XfTimeSel include/XF/Post/Derived.h XF_TIME_NONE NONE
F XfTimeSel include/XF/Post/Derived.h XF_TIME_LAST LAST
F XfTimeSel include/XF/Post/Derived.h XF_TIME_PEAK PEAK
F XfTimeSel include/XF/Post/Derived.h XF_TIME_RANGE_INTEG RANGE_INTEG
F XfTimeSel include/XF/Post/Derived.h XF_TIME_RANGE_AVG RANGE_AVG
F XfHourglassKind include/XF/Solver/algo/Explicit.h XF_HG_NONE_VISCOUS NONE_VISCOUS
F XfHourglassKind include/XF/Solver/algo/Explicit.h XF_HG_VISCOUS VISCOUS
F XfHourglassKind include/XF/Solver/algo/Explicit.h XF_HG_BBAR BBAR
F XfHourglassKind include/XF/Solver/algo/Explicit.h XF_HG_BROYDEN BROYDEN
F XfHourglassKind include/XF/Solver/algo/Explicit.h XF_HG_STIFFENING STIFFENING
F XfExplicitContactAlg include/XF/Solver/algo/Explicit.h XF_EXCONTACT_PENALTY PENALTY
F XfExplicitContactAlg include/XF/Solver/algo/Explicit.h XF_EXCONTACT_TIE TIE
F XfExplicitContactAlg include/XF/Solver/algo/Explicit.h XF_EXCONTACT_LAG LAG
F XfTrajKind include/XF/Solver/algo/Nonlinear.h XF_TRAJ_TIME_CONTROL TIME_CONTROL
F XfTrajKind include/XF/Solver/algo/Nonlinear.h XF_TRAJ_DISP_CONTROL DISP_CONTROL
F XfTrajKind include/XF/Solver/algo/Nonlinear.h XF_TRAJ_FORCE_CONTROL FORCE_CONTROL
F XfTrajKind include/XF/Solver/algo/Nonlinear.h XF_TRAJ_ARCLEN ARCLEN
F XfOptKind include/XF/Solver/algo/Optimization.h XF_OPT_TOPOLOGY TOPOLOGY
F XfOptKind include/XF/Solver/algo/Optimization.h XF_OPT_SIZE SIZE
F XfOptKind include/XF/Solver/algo/Optimization.h XF_OPT_SHAPE SHAPE
F XfOptKind include/XF/Solver/algo/Optimization.h XF_OPT_THICK THICK
F XfOptKind include/XF/Solver/algo/Optimization.h XF_OPT_PARAM PARAM
F XfSensMethod include/XF/Solver/algo/Optimization.h XF_SENS_ADJOINT ADJOINT
F XfSensMethod include/XF/Solver/algo/Optimization.h XF_SENS_FD FD
F XfSensMethod include/XF/Solver/algo/Optimization.h XF_SENS_COMPLEX COMPLEX
F XfSensMethod include/XF/Solver/algo/Optimization.h XF_SENS_ENHANCED ENHANCED
F XfSurrogateKind include/XF/Solver/algo/Optimization.h XF_SURRO_NONE NONE
F XfSurrogateKind include/XF/Solver/algo/Optimization.h XF_SURRO_RBF RBF
F XfSurrogateKind include/XF/Solver/algo/Optimization.h XF_SURRO_POD POD
F XfSurrogateKind include/XF/Solver/algo/Optimization.h XF_SURRO_GPR GPR
F XfSurrogateKind include/XF/Solver/algo/Optimization.h XF_SURRO_NN NN
F XfNewmarkKind include/XF/Solver/algo/Transient.h XF_NEWMARK_AVERAGE_ACCEL AVERAGE_ACCEL
F XfNewmarkKind include/XF/Solver/algo/Transient.h XF_NEWMARK_LINEAR_ACCEL LINEAR_ACCEL
F XfNewmarkKind include/XF/Solver/algo/Transient.h XF_NEWMARK_GENERAL GENERAL
F XfDampingKind include/XF/Solver/algo/Transient.h XF_DAMP_NONE NONE
F XfDampingKind include/XF/Solver/algo/Transient.h XF_DAMP_RAYLEIGH RAYLEIGH
F XfDampingKind include/XF/Solver/algo/Transient.h XF_DAMP_MODAL MODAL
F XfDampingKind include/XF/Solver/algo/Transient.h XF_DAMP_NUMERIC NUMERIC
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_STATIC STATIC
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_TRANSIENT TRANSIENT
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_MODAL MODAL
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_HEAT HEAT
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_FLUID FLUID
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_COUPLED COUPLED
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_OPTIMIZE OPTIMIZE
F XfStepKind include/XF/Solver/core/Analysis.h XF_STEPKIND_FATIGUE FATIGUE
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_CONST CONST
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_LINEAR LINEAR
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_STEP STEP
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_EXP EXP
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_SIN SIN
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_SMOOTH SMOOTH
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_TABLE TABLE
F XfRampKind include/XF/Solver/core/Analysis.h XF_RAMP_USER USER
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_CONTINUE CONTINUE
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_CONVERGED CONVERGED
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_CUTBACK CUTBACK
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_POSTFAILURE POSTFAILURE
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_TERM_MAXCUTBACK TERM_MAXCUTBACK
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_TERM_TOLERANCE TERM_TOLERANCE
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_TERM_MININC TERM_MININC
F XfStepOutcome include/XF/Solver/core/Convergence.h XF_STEP_TERM_NOSOLUTION TERM_NOSOLUTION
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_NONE NONE
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_FORCE_RESIDUAL FORCE_RESIDUAL
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_DISP_CORRECTION DISP_CORRECTION
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_ENERGY ENERGY
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_CONTACT_STATE CONTACT_STATE
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_CONTACT_CHURN CONTACT_CHURN
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_SLIP SLIP
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_TANGENT_SINGULAR TANGENT_SINGULAR
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_LINE_SEARCH LINE_SEARCH
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_ARCLEN ARCLEN
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_SNAPBACK SNAPBACK
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_NEGATIVE_JACOBIAN NEGATIVE_JACOBIAN
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_PLASTIC_REMAP PLASTIC_REMAP
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_ITER_LIMIT ITER_LIMIT
F XfConvergeFaultCode include/XF/Solver/core/Convergence.h XF_CONV_F_DISPLACEMENT_CTRL DISPLACEMENT_CTRL
F XfContactFaultMode include/XF/Solver/core/Convergence.h XF_CMODE_NONE NONE
F XfContactFaultMode include/XF/Solver/core/Convergence.h XF_CMODE_OPEN_CLOSE OPEN_CLOSE
F XfContactFaultMode include/XF/Solver/core/Convergence.h XF_CMODE_SLIP SLIP
F XfContactFaultMode include/XF/Solver/core/Convergence.h XF_CMODE_TIE_OVERCONSTRAIN TIE_OVERCONSTRAIN
F XfContactFaultMode include/XF/Solver/core/Convergence.h XF_CMODE_PENETRATION PENETRATION
F XfContactFaultMode include/XF/Solver/core/Convergence.h XF_CMODE_NO_TRANSFER NO_TRANSFER
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_NONE NONE
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_REDUCE_STEP REDUCE_STEP
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_REDUCE_TOLERANCE REDUCE_TOLERANCE
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_ENABLE_LINE_SEARCH ENABLE_LINE_SEARCH
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_SWITCH_LINALG SWITCH_LINALG
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_RELAX_CONTACT RELAX_CONTACT
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_USE_DISP_CONTROL USE_DISP_CONTROL
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_USE_ARCLEN USE_ARCLEN
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_REVIEW_CONSTRAINT REVIEW_CONSTRAINT
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_REVIEW_MATERIAL REVIEW_MATERIAL
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_REVIEW_MESH REVIEW_MESH
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_REVIEW_LOADING REVIEW_LOADING
F XfConvergeAction include/XF/Solver/core/Convergence.h XF_ACT_FIX_MODEL FIX_MODEL
F XfCouplingKind include/XF/Solver/coupled/Coupled.h XF_CPL_SEQ_WEAK SEQ_WEAK
F XfCouplingKind include/XF/Solver/coupled/Coupled.h XF_CPL_STRONG STRONG
F XfCouplingKind include/XF/Solver/coupled/Coupled.h XF_CPL_EXPLICIT EXPLICIT
F XfCouplingKind include/XF/Solver/coupled/Coupled.h XF_CPL_SEMI_IMPLICIT SEMI_IMPLICIT
F XfCosiMasterKind include/XF/Solver/coupled/Coupled.h XF_COSI_XF_MASTER MASTER
F XfCosiMasterKind include/XF/Solver/coupled/Coupled.h XF_COSI_XF_SLAVE SLAVE
F XfCycleSpectrumKind include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLE_NONE NONE
F XfCycleSpectrumKind include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLE_TIMEHIST TIMEHIST
F XfCycleSpectrumKind include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLE_SPECTRUM SPECTRUM
F XfCycleSpectrumKind include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLE_PSD PSD
F XfCycleCountMethod include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLEM_NONE NONE
F XfCycleCountMethod include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLEM_RAINFLOW RAINFLOW
F XfCycleCountMethod include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLEM_DIRLIK DIRLIK
F XfCycleCountMethod include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLEM_MORROW MORROW
F XfCycleCountMethod include/XF/Solver/fatigue/CycleSpectrum.h XF_CYCLEM_NARROWBAND NARROWBAND
F XfFatigueKind include/XF/Solver/fatigue/Fatigue.h XF_FAT_SN SN
F XfFatigueKind include/XF/Solver/fatigue/Fatigue.h XF_FAT_EPSN EPSN
F XfFatigueKind include/XF/Solver/fatigue/Fatigue.h XF_FAT_WELD WELD
F XfFatigueKind include/XF/Solver/fatigue/Fatigue.h XF_FAT_CRITICAL CRITICAL
F XfFatigueKind include/XF/Solver/fatigue/Fatigue.h XF_FAT_CRACK CRACK
F XfFatigueKind include/XF/Solver/fatigue/Fatigue.h XF_FAT_TMF TMF
F XfMultiaxialMethod include/XF/Solver/fatigue/Fatigue.h XF_MPFA_EQUIV_STRESS EQUIV_STRESS
F XfMultiaxialMethod include/XF/Solver/fatigue/Fatigue.h XF_MPFA_CRITICAL_PLANE CRITICAL_PLANE
F XfMultiaxialMethod include/XF/Solver/fatigue/Fatigue.h XF_MPFA_TENSOR TENSOR
F XfMultiaxialMethod include/XF/Solver/fatigue/Fatigue.h XF_MPFA_USER USER
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_NONE NONE
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_MORROW MORROW
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_SMITH SMITH
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_GOODMAN GOODMAN
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_USER USER
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_GERBER GERBER
F XfMeanStressKind include/XF/Solver/fatigue/Fatigue.h XF_MEAN_SODERBERG SODERBERG
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_GOODMAN GOODMAN
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_SODERBERG SODERBERG
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_NOMINAL NOMINAL
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_HOTSPOT HOTSPOT
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_MINER MINER
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_VONMISES VONMISES
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_RESIDUAL RESIDUAL
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_DIRLIK DIRLIK
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_BASE_SN BASE_SN
F XfFatigueConservItem include/XF/Solver/fatigue/Fatigue.h XF_CONSERV_GRID GRID
F XfFatigueDamageRule include/XF/Solver/fatigue/Fatigue.h XF_DAMRULE_NONE NONE
F XfFatigueDamageRule include/XF/Solver/fatigue/Fatigue.h XF_DAMRULE_MINER MINER
F XfFluidModel include/XF/Solver/physics/Fluid.h XF_FLUID_INCOMPRESSIBLE INCOMPRESSIBLE
F XfFluidModel include/XF/Solver/physics/Fluid.h XF_FLUID_WEAK_COMPRESS WEAK_COMPRESS
F XfFluidModel include/XF/Solver/physics/Fluid.h XF_FLUID_COMPRESSIBLE COMPRESSIBLE
F XfPressureCoupling include/XF/Solver/physics/Fluid.h XF_PC_SIMPLE SIMPLE
F XfPressureCoupling include/XF/Solver/physics/Fluid.h XF_PC_SIMPLEC SIMPLEC
F XfPressureCoupling include/XF/Solver/physics/Fluid.h XF_PC_PISO PISO
F XfPressureCoupling include/XF/Solver/physics/Fluid.h XF_PC_ROSSI ROSSI
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_LAMINAR LAMINAR
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_STD_KE STD_KE
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_RNG_KE RNG_KE
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_KW_SST KW_SST
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_KW KW
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_LES LES
F XfTurbulenceKind include/XF/Solver/physics/Fluid.h XF_TURB_USER USER
F XfMultiphaseKind include/XF/Solver/physics/Fluid.h XF_MP_SINGLE SINGLE
F XfMultiphaseKind include/XF/Solver/physics/Fluid.h XF_MP_VOF VOF
F XfMultiphaseKind include/XF/Solver/physics/Fluid.h XF_MP_MIXED MIXED
F XfMultiphaseKind include/XF/Solver/physics/Fluid.h XF_MP_EULERIAN EULERIAN
F XfMultiphaseKind include/XF/Solver/physics/Fluid.h XF_MP_DPM DPM
F XfHeatScheme include/XF/Solver/physics/Heat.h XF_HEAT_BE BE
F XfHeatScheme include/XF/Solver/physics/Heat.h XF_HEAT_CN CN
F XfPhaseKind include/XF/Solver/physics/Heat.h XF_PHASE_NONE NONE
F XfPhaseKind include/XF/Solver/physics/Heat.h XF_PHASE_MELT MELT
F XfPhaseKind include/XF/Solver/physics/Heat.h XF_PHASE_FREEZE FREEZE
F XfPhaseKind include/XF/Solver/physics/Heat.h XF_PHASE_SUBLIM SUBLIM
F XfPhaseKind include/XF/Solver/physics/Heat.h XF_PHASE_USER USER
F XfSpectralKind include/XF/Solver/physics/Spectral.h XF_SPEC_MODAL MODAL
F XfSpectralKind include/XF/Solver/physics/Spectral.h XF_SPEC_BUCKLING BUCKLING
F XfSpectralKind include/XF/Solver/physics/Spectral.h XF_SPEC_HARMONIC HARMONIC
F XfSpectralKind include/XF/Solver/physics/Spectral.h XF_SPEC_TRANSIENT_R TRANSIENT_R
F XfSpectralKind include/XF/Solver/physics/Spectral.h XF_SPEC_RANDOM RANDOM
F XfMassNorm include/XF/Solver/physics/Spectral.h XF_MASSNORM_MASS MASS
F XfMassNorm include/XF/Solver/physics/Spectral.h XF_MASSNORM_UNIT UNIT
F XfMassNorm include/XF/Solver/physics/Spectral.h XF_MASSNORM_STIFF STIFF
```

---

## 6. 门禁接口、退出码与登记范式

### 6.1 接口与退出码

| 命令 | 作用 | 退出码 |
|---|---|---|
| `python3 tools/family_name.py --check --root .` | 判定 | `0` 一致 / `1` 违规 / `2` 门禁不可用 |
| `python3 tools/family_name.py --check --strict --root .` | 判定 + 严档 | 同上 |
| `python3 tools/family_name.py --accept --root .` | 重写基线（**只写自己的基线**） | `0` |
| `python3 tools/family_name.py --report --root .` | 打印全部散文记号 | `0` |
| `python3 tools/family_name.py --emit-family-table --root .` | 打印机器可读族表块 | `0` |

- **退出码 `2`（门禁不可用，绝不静默变绿）**：族名简称清单缺失 / 基线缺失 /
  公共头 0 个 / 族 0 个 / 枚举体判不了 / 成员行判不了 / 登记行判不了。
- **零白名单 / 零豁免**：**没有**「跳过某些头 / 某些族」的名单 ⇒ 每个公共头、每个族
  一律进扫描、进判定。
- **登记 ≠ 豁免**（裁定 87④ · 借 `tools/failmatrix.py` 的 `ALIASES` 范式）：
  登记项**每次运行照常打印**、汇总里**单列计数**、`--strict` 可判红、
  **删掉登记行即恢复判红**。

### 6.2 基线快照（`docs/ABI/XF_0.1.0-family-name.txt`）

- `C` 行：普查计数快照（族 / 成员 / 简称 / 歧义 tail / 撞名 tail / 公共头 / 版本）；
- `R` 行：**消歧登记**（§4.5 的 D2），逐条含**域判定**、候选族、可解析它的
  状态码、理由与消零条件。

---

## 7. 复现命令（全部只读；脚本落 `build/`，已 gitignored）

```bash
# ① 门禁判定（落地验收口径）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/family_name.py --check --root . ; echo exit=\$?"
# ② 严档
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/family_name.py --check --strict --root . ; echo exit=\$?"
# ③ 重新生成机器可读族表块（清单漂移时）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/family_name.py --emit-family-table --root ."
# ④ 重建基线（**只在族表变化后**执行；只写自己的基线文件）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/family_name.py --accept --root ."
# ⑤ 反例自测（变异组：先红后绿）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tests/Unit/Gate/TestFamilyName.py"
```

---

## 8. 读过的文件清单（**路权外披露**）

| 类别 | 文件 |
|---|---|
| **裁定依据与对照面**（只读） | `docs/DEFECTS/D-10-dense-rulings.md`（**按符号名搜「裁定 87」定位**，未按行号；另读裁定 160⑥ / 61 / 65 段）· `docs/DEFECTS/evidence/codename_family_policy.md`（全文 · 只读）· `tools/prose_matrix_check.py`（只读 · **未改**）· `tools/failmatrix.py`（`resolve_code` / `ALIASES` 范式段 · 只读 · **未改**）· `tools/abi_ptr.py`（**退出码与登记范式的对齐对象** · 只读 · **未改**）· `tools/typedef_prose.py`（**同族门禁的形态参照** · 只读 · **未改**）· `tools/lint.py` / `tools/plancheck.py`（只读 · **未改**）· `.gitignore`（确认 `build/` 被忽略） |
| **普查对象（全部读取）** | `include/XF/**` 全部 **63** 个公共头 |
| **抽样逐行核读** | `include/XF/Linalg/{Precond,Iter,Sparse,Eigen,Backend,Ordering,Dense}.h` · `include/XF/Solver/{Analysis,Convergence}.h` · `include/XF/Elem/Eval.h` · `include/XF/Mesh/{Renumber,Sew}.h` · `include/XF/Comp/Registry.h` · `include/XF/Core/Status.h` |
| **测试与基线的形态参照**（只读） | `tests/Unit/Gate/TestTypedefProse.py`（反例自测的形态参照）· `docs/ABI/XF_0.1.0-typedef-prose.txt`（基线快照的形态参照） |
| **未读取** | `src/**`（实现散文不在本项口径内）· `txt/XF/**`（设计资料）· `docs/BACKLOG/queue.json`（队列；**未改**）· 其余既有证据报告 |

**明确声明**：本项**未改任何公共头 / 源文件 / 测试 / CMake / 队列 / 裁定文档**、
**未自行统一改写任何散文**、**未触碰** `docs/ABI/XF_0.1.0-abi.txt` /
`docs/ABI/XF_0.1.0-abi-ptr.txt`（**一个字都不动**）、**未 `git add` / `commit` / `push`**。
