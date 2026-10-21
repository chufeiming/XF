# 失败矩阵块「出参列」形态全仓普查 · 口径方案对比（**只出方案，不代裁**）

> **文件**：`docs/DEFECTS/evidence/matrix_outcol_policy.md`
> **任务**：队列项 `GATE-MATRIX-OUTCOL`（owner = `worker-outcol`，status = `ready`）——
> 来源为 D-10 **裁定 177 订正**（`docs/DEFECTS/D-10-dense-rulings.md`）。
> **本件性质**：**纯分析**。未改任何公共头、未改任何工具、未改队列；只新增本文件。
> **裁定权**：口径由**负责人**裁定。本件只给普查数据 + 方案对比 + 建议（建议不代裁）。

---

## 0. 摘要（结论先行）

1. **全仓 42 块失败矩阵中，出参列的「多值结构」只有 1 块**：`include/XF/Linalg/Sparse.h`
   （2 个入口：`XfMat_Solve` 3 个出参子项、`XfMat_Factorize` 2 个子项；另有 4 行**纯续行**出参为空）。
   其余 41 块均为「每个入口至多 1 个出参单元格」。
2. **裁定 177 订正里 `Sparse.h` 的三个数字（85 / 87 / 92）对应的是两种不同锚点**：
   `85` = **单元格起点**（出参区第一个非空白字符），`87` / `92` = **值文本起点**
   （剥掉前导 ASCII 标记词 `x ` / `report ` 之后的第一个字符）。
   ⇒ 「`Sparse.h` 出参列不齐平」**只在值文本锚点下成立**；按单元格起点锚点，
   `Sparse.h` 的 **10 个出参单元格全部落在第 85 列 == 分隔线第三组起点（偏差 0）**，
   它是全仓 **41 个零偏差块**之一（42 块中唯一的例外是 `Solver/LayerCtx.h`）。
3. **全仓真正的列位错位只有 1 块**：`include/XF/Solver/LayerCtx.h`
   （数据行出参单元格 @56 vs 第三组起点 @54 = **+2**；同一张表的标签行「出参」@48 = **−6**、
   码列 @27 vs 第二组起点 @26 = **+1**）⇒ 它的表内**三者互不齐**，属**真错位**，
   与「多值形态」是**两回事**。
4. **两个既有门禁都不读出参列**：`tools/failmatrix.py` 的 `_parse_matrix_at()` 在码列遇到
   第一个非码 token 即停（`tools/failmatrix.py:481` 的注释原文：「出了码列（出参列是中文/小写）⇒ 停」），
   `tools/prose_matrix_check.py` 复用它做散文↔矩阵对账 ⇒ **全仓没有任何一道门禁在做列位几何判定**
   ⇒ 任何口径都要**新写**几何门禁（`GATE-MATRIX-OUTCOL` 目前**无工具**）。
5. **建议（不代裁）**：采**方案乙**——把「出参列起点」锚点定为**单元格起点**，
   判据 =「每个出参单元格的首字符 == 分隔线第三组起点」，**允许多子项**（但子项边界须在该头
   共同纪律段声明）。该口径在现有 42 块上命中 **41/42**，唯一判红的是 `Solver/LayerCtx.h`（真错位）
   ⇒ **只许变严**、**零假红**、**不需改写任何表格几何**。
   同时建议把 `Solver/LayerCtx.h` 的错位**单独立项**（它与多值无关）。

---

## 1. 口径前提：三个候选锚点（**必须先定锚点，否则判据无从判定**）

裁定 177 订正已登记「判据必须写清『测什么』与『不测什么』」「几何类判据必须以『被测对象的起点』为基准」。
本件据此把「出参列起点」拆成三个**互不等价**的候选锚点（本仓表格的**数据域**全是 ASCII，
CJK 只出现在表头标签与出参值文本里 ⇒ 这三个锚点在 CJK 存在处必然分叉）：

| 锚点 | 定义 | 本件测量用字段 | 备注 |
|---|---|---|---|
| **A · 单元格起点** | 出参区（第三组及其右侧）内**第一个非空白字符**的下标 | `devA` | 「这一列从哪一列开始」——**列位**语义 |
| **B · 值文本起点** | 剥掉前参前导 ASCII 标记词（`x` / `report` / `status` 等）后，**值文本**的首字符下标 | `devB` | 「这一项的值从哪一列开始」——**内容**语义 |
| **C · 单元格文本整体起点** | = A（把 `x 保持原值` 整体当作一个单元格） | = `devA` | 与 A 同值，列出仅为免歧义 |

**裁定 177 订正的 Sparse.h 数字落在 B 上**：`85`（`保持原值`，无标记词 ⇒ A=B）·
`87`（`x 保持原值` 的 `保持原值`）· `92`（`report 回填` 的 `回填`）。
而**分隔线第三组起点 = 85**，标签行「出参」= 85 ⇒ **A 口径下 `Sparse.h` 无偏差**。

> ⚠ 本件**不主张**裁定 177 订正的数字有误——它在 B 口径下**完全正确**。
> 本件主张的是：**该数字不能用来支撑「`Sparse.h` 出参列不齐平」**这句结论**，
> 因为在 A 口径（列位口径）下 `Sparse.h` 是零偏差**。这是**锚点依赖**，不是事实分歧。

---

## 2. 全仓普查（42 块 · 实测）

**普查范围**：`include/XF/**` 全部 63 个公共头（42 个含失败矩阵块 / 21 个无块，本项不覆盖）。
**块定位**：复用 `tools/failmatrix.py` 的 `parse_matrix()`（**不另写第二份解析器**）。
**列位口径**：字符下标（裁定 177 已定案为本项目表格列位的现行惯例）。
**分隔线三组起点**记作 `G1`（入口列组）/ `G2`（码列组）/ `G3`（出参列组）。
**总账**：42 块 · **281 个数据行（入口）** · 56 个续行（其中 53 行出参为空）·
**284 个出参单元格** · 出参单元格文本 **15 种**（其中「保持原值」261 个 = 92 %）。

### 2.1 普查主表

| # | 公共头 | 分隔线行 | G2(码列组) | G3(出参列组) | 标签行「出参」 | 码行数 | 出参单元格数 | 空续行 | 单元格起点(devA) | 值文本起点(devB) | 形态 | 块最宽行 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | `Comp/Registry.h` | 209 | 30 | 98 | 98 | 9 | 8 | 1 | {+0} | {+0} | 单值 · 含空续行 | 102（:210） |
| 2 | `Elem/ElemKernel.h` | 375 | 28 | 92 | 92 | 3 | 3 | 0 | {+0} | {+0} | 单值 | 96（:376） |
| 3 | `Elem/Eval.h` | 377 | 28 | 92 | 92 | 17 | 10 | 7 | {+0} | {+0} | 单值 · 含空续行 | 96（:378） |
| 4 | `Field/Boundary.h` | 172 | 30 | 98 | 98 | 4 | 4 | 0 | {+0} | {+0} | 单值 | 102（:173） |
| 5 | `Field/DofReorder.h` | 426 | 30 | 100 | 100 | 17 | 13 | 4 | {+0} | {+0} | 单值 · 含空续行 | 104（:427） |
| 6 | `Form/Assembly.h` | 199 | 30 | 98 | 98 | 8 | 8 | 0 | {+0} | {+0} | 单值 | 102（:200） |
| 7 | `Form/Constraint.h` | 236 | 33 | 101 | 101 | 9 | 8 | 1 | {+0} | {+0} | 单值 · 含空续行 | 105（:237） |
| 8 | `Form/Contact.h` | 249 | 31 | 99 | 99 | 7 | 7 | 0 | {+0} | {+0} | 单值 | 103（:250） |
| 9 | `IO/MeshIO.h` | 159 | 24 | 106 | 106 | 7 | 4 | 3 | {+0} | {+0} | 单值 · 含空续行 | 110（:160） |
| 10 | `IO/ModelIO.h` | 148 | 30 | 112 | 112 | 6 | 4 | 2 | {+0} | {+0} | 单值 · 含空续行 | 116（:149） |
| 11 | `IO/ResultIO.h` | 159 | 24 | 93 | 93 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 97（:160） |
| 12 | `IO/Stream.h` | 220 | 24 | 106 | 106 | 11 | 9 | 2 | {+0} | {+0} | 单值 · 含空续行 | 110（:221） |
| 13 | `Linalg/Backend.h` | 402 | 34 | 82 | 82 | 11 | 9 | 2 | {+0} | {+0} | 单值 · 含空续行 | 87（:403） |
| 14 | `Linalg/Dense.h` | 549 | 27 | 90 | 90 | 20 | 19 | 1 | {+0} | {+0,+2} | 单值 · 含空续行 | 96（:561） |
| 15 | `Linalg/Eigen.h` | 376 | 31 | 81 | 81 | 10 | 7 | 3 | {+0} | {+0} | 单值 · 含空续行 | 85（:377） |
| 16 | `Linalg/Iter.h` | 190 | 21 | 81 | 81 | 3 | 1 | 2 | {+0} | {+2} | 单值 · 含空续行 | 87（:191） |
| 17 | `Linalg/Oper.h` | 370 | 29 | 83 | 83 | 22 | 13 | 9 | {+0} | {+0} | 单值 · 含空续行 | 89（:390） |
| 18 | `Linalg/Ordering.h` | 296 | 31 | 85 | 85 | 10 | 7 | 3 | {+0} | {+0} | 单值 · 含空续行 | 91（:302） |
| 19 | `Linalg/Precond.h` | 474 | 32 | 85 | 85 | 11 | 8 | 3 | {+0} | {+0} | 单值 · 含空续行 | 90（:484） |
| 20 | `Linalg/Sparse.h` | 473 | 30 | 85 | 85 | 14 | 10 | 4 | {+0} | {+0,+2,+7} | **多值**（同入口多个出参子项） · 含空续行 | 94（:480） |
| 21 | `Material/Damage.h` | 197 | 24 | 96 | 96 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 100（:198） |
| 22 | `Material/Hyperelastic.h` | 186 | 24 | 72 | 72 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 76（:187） |
| 23 | `Material/Plasticity.h` | 240 | 24 | 112 | 112 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 116（:241） |
| 24 | `Material/Viscoelastic.h` | 172 | 24 | 72 | 72 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 76（:173） |
| 25 | `Math/Tensor.h` | 255 | 29 | 99 | 99 | 17 | 17 | 0 | {+0} | {+0} | 单值 | 103（:256） |
| 26 | `Mesh/Sew.h` | 297 | 31 | 91 | 91 | 9 | 7 | 2 | {+0} | {+0} | 单值 · 含空续行 | 95（:298） |
| 27 | `Mesh/Topology.h` | 298 | 30 | 90 | 90 | 11 | 10 | 1 | {+0} | {+0} | 单值 · 含空续行 | 94（:299） |
| 28 | `Post/Derived.h` | 188 | 24 | 72 | 72 | 4 | 4 | 0 | {+0} | {+0} | 单值 | 76（:189） |
| 29 | `Post/Result.h` | 203 | 24 | 94 | 94 | 6 | 6 | 0 | {+0} | {+0} | 单值 | 98（:204） |
| 30 | `Runtime/Domain.h` | 201 | 26 | 92 | 92 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 96（:202） |
| 31 | `Runtime/Session.h` | 199 | 30 | 99 | 99 | 8 | 6 | 2 | {+0} | {+0} | 单值 · 含空续行 | 103（:200） |
| 32 | `Solver/Analysis.h` | 241 | 27 | 95 | 95 | 7 | 7 | 0 | {+0} | {+0} | 单值 | 99（:242） |
| 33 | `Solver/Convergence.h` | 259 | 24 | 72 | 72 | 3 | 2 | 0 | {+0} | {+0} | 单值 | 76（:260） |
| 34 | `Solver/Explicit.h` | 182 | 36 | 105 | 105 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 109（:183） |
| 35 | `Solver/Fatigue.h` | 225 | 29 | 88 | 88 | 6 | 6 | 0 | {+0} | {+0} | 单值 | 92（:226） |
| 36 | `Solver/Fault.h` | 134 | 30 | 64 | 64 | 4 | 4 | 0 | {+0} | {+0} | 单值 | 68（:135） |
| 37 | `Solver/Fluid.h` | 219 | 30 | 100 | 100 | 6 | 6 | 0 | {+0} | {+0} | 单值 | 104（:220） |
| 38 | `Solver/Heat.h` | 169 | 25 | 73 | 73 | 5 | 5 | 0 | {+0} | {+0} | 单值 | 77（:170） |
| 39 | `Solver/LayerCtx.h` | 106 | 26 | 54 | 48（dev -6） | 2 | 2 | 0 | {+2} | {+2} | 单值 · **列位错位** | 60（:107） |
| 40 | `Solver/Nonlinear.h` | 187 | 27 | 75 | 75 | 4 | 4 | 0 | {+0} | {+0} | 单值 | 79（:188） |
| 41 | `Solver/Optimization.h` | 224 | 24 | 94 | 94 | 6 | 6 | 0 | {+0} | {+0} | 单值 | 98（:225） |
| 42 | `Solver/Spectral.h` | 187 | 32 | 101 | 101 | 6 | 5 | 1 | {+0} | {+0} | 单值 · 含空续行 | 105（:188） |

**形态分布**：**多值**（同入口多个出参子项） · 含空续行 = 1 块 · 单值 = 22 块 · 单值 · **列位错位** = 1 块 · 单值 · 含空续行 = 18 块

### 2.2 形态分类结论（按形态归并）

| 形态 | 块数 | 头清单 |
|---|---|---|
| **单值**形态合计（每入口至多 1 个出参单元格） | **41** | = 下面三行之和（**不含** `Linalg/Sparse.h`） |
| ├ 单值（**不含**空续行） | 22 | `Elem/ElemKernel.h` · `Field/Boundary.h` · `Form/Assembly.h` · `Form/Contact.h` · `IO/ResultIO.h` · `Material/Damage.h` · `Material/Hyperelastic.h` · `Material/Plasticity.h` · `Material/Viscoelastic.h` · `Math/Tensor.h` · `Post/Derived.h` · `Post/Result.h` · `Runtime/Domain.h` · `Solver/Analysis.h` · `Solver/Convergence.h` · `Solver/Explicit.h` · `Solver/Fatigue.h` · `Solver/Fault.h` · `Solver/Fluid.h` · `Solver/Heat.h` · `Solver/Nonlinear.h` · `Solver/Optimization.h` |
| ├ 单值 · **含空续行** | 18 | `Comp/Registry.h` · `Elem/Eval.h` · `Field/DofReorder.h` · `Form/Constraint.h` · `IO/MeshIO.h` · `IO/ModelIO.h` · `IO/Stream.h` · `Linalg/Backend.h` · `Linalg/Dense.h` · `Linalg/Eigen.h` · `Linalg/Iter.h` · `Linalg/Oper.h` · `Linalg/Ordering.h` · `Linalg/Precond.h` · `Mesh/Sew.h` · `Mesh/Topology.h` · `Runtime/Session.h` · `Solver/Spectral.h` |
| └ 单值 · **列位错位**（真缺陷，另立项） | 1 | **`Solver/LayerCtx.h`** |
| **多值**（同一入口在出参列堆多个子项单元格）· 含空续行 | **1** | **`Linalg/Sparse.h`** |

> 合计 22 + 18 + 1 + 1 = **42 块**。
> 「单值」与「含空续行」**不是互斥形态**：18 块同时具备两者。
> **全仓 53 个「有码无出参」行 100 % 是纯续行**（**无入口名**），
> **0 行**是「有入口名但出参为空」⇒ **出参列不存在「入口有行、契约缺格」的情形**。

### 2.3 两个关键量（影响方案代价）

- **码列 → 出参列的溢出余量**（= `G3` − 末码末字符下标）：**全仓最小 = 1**，
  **无一行 ≤ 0** ⇒ 「出参单元格必须落在 `G3`」这条判据在**当前码列下全部可满足**，
  **不要求任何一行折行改码**。最紧的 12 行余量均为 1（如 `Linalg/Backend.h:405`）。
  `Linalg/Sparse.h` 的最小余量 = 4，`Linalg/Dense.h` = 3，`Linalg/Iter.h` = 3。
- **表块最宽行**：全仓最宽 = **120 列**（`Solver/Fluid.h:226` · `Material/Plasticity.h:246` ·
  `IO/Stream.h:232` · `IO/ModelIO.h:155` · `IO/MeshIO.h:167` ——
  **5 块已顶满 120 列上限**，余量 0）；`Linalg/Sparse.h` 的块最宽行 = **94 列**（行 480，余量 26）
  ⇒ 其出参区当前可用宽度 = 94 − 85 = **9 字符**。
  ⇒ 「新增一列出参」对 `Sparse.h` 本身**不触顶**（推算：若出参列须容下最长的候选单元格文本
  「`report 回填 status`」（16 字符），块右边界从 94 移到 ≈ 85 + 16 + 1 = **102 列**，仍 < 120），
  但对**任何已顶满 120 列的头**都触顶。

### 2.4 逐行明细（337 个码行逐行列出偏差）

见**文末附录 A**（由脚本生成，含每行的码起点 / 出参单元格起点 / 值文本起点及其对 `G2`/`G3` 的偏差）。

---

## 3. `Sparse.h` 多值形态的**具体内容与语义**（从本头散文与共同纪律段读出，非猜测）

`include/XF/Linalg/Sparse.h` 的失败矩阵块（**行 472–488 共 17 行** = 标签行 1 + 分隔线 2 + **码行 14**）：

| 行 | 类型 | 入口 | 码列 | 出参单元格 | 单元格起点 | 值文本起点 |
|---|---|---|---|---|---|---|
| 474 | 数据行 | `XfMat_CreatePattern` | `XF_BAD_PARAM / XF_OOM` | `保持原值` | 85 | 85 |
| 475 | 数据行 | `XfMat_Data` | `XF_BAD_PARAM / XF_STALE_HANDLE` | `保持原值` | 85 | 85 |
| 476 | 数据行 | `XfMat_Assemble` | `XF_BAD_PARAM / XF_STALE_HANDLE` | `保持原值` | 85 | 85 |
| 477 | 数据行 | `XfMat_Zero` | `XF_STALE_HANDLE` | `保持原值` | 85 | 85 |
| 478 | 数据行 | `XfMat_Nnz` | `XF_BAD_PARAM / XF_STALE_HANDLE` | `保持原值` | 85 | 85 |
| 479 | 数据行 | `XfMat_Solve` | `XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /` | `x 保持原值` | 85 | **87** |
| 480 | 续行 | — | `XF_LINALG_ILL_COND / XF_LINALG_SINGULAR /` | `report 回填` | 85 | **92** |
| 481 | 续行 | — | `XF_LINALG_FILL_EXCEED / XF_INVALID_DATA / XF_OOM /` | `status` | 85 | 85 |
| 482 | 续行 | — | `XF_LINALG_NO_CONVERGE / XF_LINALG_NO_BACKEND /` | **（空）** | — | — |
| 483 | 续行 | — | `XF_LINALG_BACKEND_CAP / XF_NOT_IMPLEMENTED` | **（空）** | — | — |
| 484 | 数据行 | `XfMat_Factorize` | `XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_ILL_COND /` | `report 回填` | 85 | **92** |
| 485 | 续行 | — | `XF_LINALG_SINGULAR / XF_LINALG_FILL_EXCEED /` | `status` | 85 | 85 |
| 486 | 续行 | — | `XF_INVALID_DATA / XF_OOM / XF_LINALG_NO_BACKEND /` | **（空）** | — | — |
| 487 | 续行 | — | `XF_LINALG_BACKEND_CAP / XF_NOT_IMPLEMENTED` | **（空）** | — | — |

三类形态的语义（**逐条给出出处**）：

1. **「`x` 保持原值」**（`XfMat_Solve` 行的子项 1）：解场 `x` 在失败时**保持调用方原值**。
   出处：`XfMat_Solve` 的 `@note`——「**求解失败绝不清零解向量**：XF 的"绝不返回部分正确结果"纪律
   要求失败时 x 保持调用方原值，避免上层误用"半解"继续算（这类 bug 在非线性迭代里会以
   "收敛到错误答案"的形式出现，极难定位）」。
   ⇒ 前导 ASCII 词 `x` 是**出参对象名**（哪一条出参），`保持原值` 是**处置**。
2. **「`report 回填」+「status」**（`XfMat_Solve` 的子项 2/3、`XfMat_Factorize` 的子项 1/2）：
   诊断报告 `XfSolveReport` 在失败时被**回填**，回填内容是 **`status`**（失败码）；
   而迭代数/残差等指标**保持入口清零态**（**不写"半结果"**）。
   出处：本块**共同纪律**段第 1 条——「本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**；
   唯一的例外是 `XfSolveReport`：`XfMat_Solve` / `XfMat_Factorize` 失败时**回填 `status`**，
   而迭代数/残差等指标保持入口清零态（**不写"半结果"**）」。
   ⚠ **表内歧义（须负责人裁定）**：「`report 回填`」与「`status`」是**两项**（`report` 被回填 +
   `status` 字段被写）还是**一项被折成两行**（「`report 回填 status`」），**表本身判不出**——
   两个候选读法都与共同纪律段自洽，而现有门禁**不读出参列**⇒ 机器无从区分。
   这条歧义**直接决定**方案甲的改写目标形态（合并为一个单元格 vs 拆成两列）。
3. **空续行**（4 行：482 / 483 / 486 / 487）：**只有码、没有出参** ⇒ 语义 = 「本入口的出参契约
   已在该入口首行的出参单元格写明，本行只是**码列的折行**」。
   ⇒ 与全仓其余 49 个空续行**同义**（不是 `Sparse.h` 独有形态），也与
   `failmatrix.py` 的解析语义一致（续行只贡献码，不新建入口）。

---

## 4. 跨头一致性观察（**登记待裁，不在本项路权内**）

同一个语义「report 回填 status（失败不写出参通则的唯一例外）」，在三个头里有**三种表内表达**：

| 头 | 表内出参列 | 共同纪律段 |
|---|---|---|
| `Linalg/Sparse.h` | **显式列出** 2 个子项（`report 回填` / `status`） | 明写例外与「不写半结果」 |
| `Linalg/Iter.h` | **只有** `x 保持原值`（1 个子项） | 明写「**但诊断报告照 `XfMat_Solve` 同款回填 `status`**」 |
| `Linalg/Dense.h` | `x 保持原值` / `不产生因子` / `本入口不出参` 等 | 明写「本族**无报告出参**，故不存在"报告回填 status"的例外」 |

⇒ `Linalg/Iter.h` 的**表**未写 `report` 出参（该事实只在其**散文**里）⇒
若口径要求「表内必须写全本入口的出参契约」，`Linalg/Iter.h` 需要**补 1~2 行**；
若口径只管**列位**，它**不需要改**。
⚠ 这是**矩阵 ↔ 纪律段**层的表达不一致（与 `prose_matrix_check` 的 PM002/PM003 同族），
**不是列位问题** ⇒ 本件只登记，不判为缺陷（是否构成缺口由负责人裁定）。

---

## 5. 门禁现状（本项口径的影响面）

- `tools/failmatrix.py`：`_parse_matrix_at()` 只解析**码列**——遇到第一个非码 token 即 `break`
  （源码注释原文：「出了码列（出参列是中文/小写）⇒ 停」）⇒ **从不读出参列**；
  `_is_separator()` 只判「全是 `-`」，**不解析组起点** ⇒ **当前无任何列位几何判定**。
- `tools/prose_matrix_check.py`：复用 `failmatrix.parse_matrix()` 做矩阵侧解析 ⇒ **同样不读出参列**。
- ⇒ **`GATE-MATRIX-OUTCOL` 目前无工具**；任何方案落地都需**新写**一道几何门禁
  （新工具文件属 `tools/**` 路权 ⇒ **须负责人另行派工**，不属本件路权）。
- ⚠ 新门禁若落在 `tools/` 并接入 `ctest`，须遵守本仓既有纪律：判红项必须是**真缺陷**、
  登记项「照常打印 / 单列计数 / `--strict` 判红 / 删行即恢复判红」（`failmatrix.py` 的 `ALIASES`/`RESERVED` 体例）。

---

## 6. 口径方案对比（4 条 · 代价 / 误报风险 / 对既有门禁判据的影响）

> 共同前提：**判据只许变严**；**不确定就说不确定**；**不替负责人下结论**。
> 「现有 42 块命中数」= 用该口径在**当前树**上跑一遍的结果（实测）。

### 方案甲 · 统一为单值（多子项合并或拆列）

- **形态**：出参列只允许**每个入口 1 个单元格**。`Sparse.h` 的 5 个子项要么
  **合并成一个单元格**（如「`x` 保持原值；report 回填 status`」），要么
  **拆成独立列**（如「出参(解场)」/「出参(报告)」两列，各自一组分隔线起点）。
- **代价**：
  - 改写面 = **`include/XF/Linalg/Sparse.h` 1 头 · 2 个入口 · 5 个子项单元格**
    （`XfMat_Solve` 3 个 + `XfMat_Factorize` 2 个）+ 4 个空续行的重排；
    块内 **17 行**（标签 1 + 分隔线 2 + 码行 14）中，**9 个码行**受影响
    （5 行有子项：479 / 480 / 481 / 484 / 485；4 行空续行：482 / 483 / 486 / 487）。
  - 拆列式：`Sparse.h` 块最宽行 94 → 推算 ≈ **102 列**（**不触 120 上限**，余量 18），
    但**几何判据从「第三组」扩到「第三组及以后每一组」**（判据复杂度上升）。
  - 合并式：**表宽不变**，但引入了**单元格内的次级语法**（多项分隔符）⇒ 门禁必须定义
    该语法的解析规则（否则无法机器判「一个单元格里有几项」）。
  - 合并式还会**改写契约表述**（把「report 回填」与「status」两项合并成一项）
    ⇒ 触及 §3 的**语义歧义**，属**契约表述变更**，须走公头变更流程（含变更记录 rev）。
- **误报风险**：**低**（判据确定），但**语义歧义风险高**——
  合并式若把「两项」误并为「一项」，会把 `report` 与 `status` 的区别抹掉，
  可能与散文/共同纪律段冲突 ⇒ 需**负责人先裁定 §3 的歧义**。
- **对既有门禁判据的影响**：**无**（现有两门禁都不读出参列）。
  ⚠ 但 `Sparse.h` 的矩阵块文本会变 ⇒ `prose_matrix_check` 的 PM002/PM003/PM004 计数
  **须复跑自证不变**（出参文本不参与对账，预期不变；**未实测**）。

### 方案乙 · 允许多值（判据锚点 = 单元格起点；子项边界须声明）

- **形态**：
  1. **锚点 = A（单元格起点）**：每个出参单元格的首字符 **必须**落在分隔线第三组起点 `G3`；
  2. **允许多子项**：同一入口可有多条出参单元格；
  3. **子项边界须在该头共同纪律段声明**（如「`XfMat_Solve` 行有 2 个出参对象：`x` 与 `report`」）。
- **代价**：
  - **表格几何改动面 = 0 头 0 行**（`Sparse.h` 现状即满足 A 锚点：10/10 单元格 @85 == G3）。
  - 唯一散文改动（若采纳第 3 条）：`include/XF/Linalg/Sparse.h` 共同纪律段 **+1~2 句**
    （纯注释 · ABI 中性 · 不动表格）。
  - 判据实现成本中等：新门禁要能判「哪些续行属于同一入口的子项」
    （**门禁已有该能力**：`failmatrix.parse_matrix` 只在遇到入口名时新建 `Row` ⇒ 续行天然归属上一入口）。
  - 需补一条**子项数与纪律段声明一致**的判据（否则纪律段与表可各自漂移）。
- **误报风险**：**低**。在现有 42 块上：该口径命中 **41/42**，唯一不命中的是
  `Solver/LayerCtx.h`（+2）⇒ 那是**真错位**（连标签行也不齐），不是假红。
  ⚠ **前提**：锚点必须是 A。若误用 B 锚点，则 `Linalg/Dense.h`（`x 保持原值`，devB=+2）
  与 `Linalg/Sparse.h`（+2/+7）会被判红 ⇒ **假红**（Dense 的 `x` 只是对象名，不是第二列）。
- **对既有门禁判据的影响**：**无**。

### 方案丙 · 门禁按形态分判（单值头严判 / 多值头按白名单）

- **形态**：默认对所有块判「出参单元格首字符 == `G3`」；
  对**登记为多值头**的白名单（当前只有 `Linalg/Sparse.h`）改判
  「每个子项首字符 == `G3` 且子项数与纪律段声明一致」。
- **代价**：
  - 表格改动面 = **0 头 0 行**；但要**新写**门禁工具（`tools/**`，须另行派工）
    + 引入**白名单登记机制**（仿 `failmatrix.py` 的 `RESERVED`/`ALIASES` 纪律：
    照常打印 / 单列计数 / `--strict` 判红 / **删行即恢复判红**）。
  - 白名单是**长期挂账**（登记 ≠ 豁免）⇒ 需要消零条件与责任项（队列项体例）。
  - 工具工作量 **> 方案乙**（多一套登记与生命周期管理）。
- **误报风险**：**中**。白名单写错 ⇒ 该头**漏判**（假绿）；白名单机制本身存在
  「新增即豁免」的滥用面 ⇒ 须靠「删行即恢复判红 + `--strict` 判红 + 单列计数」三件套约束。
  ⚠ 但若白名单只列 `Sparse.h` 一个头，其收益（承认多值）与方案乙（直接允许多子项）**完全重合**，
  而多出的是登记维护成本。
- **对既有门禁判据的影响**：**无**。

### 方案丁 · 只裁锚点 + 把「多值」从几何判据里摘出去（**记录订正**）

- **形态**：裁定「出参列起点 = **单元格起点**（A 锚点）」；
  据此把「`Sparse.h` 出参列不齐平」**订正为**「`Sparse.h` 出参列**单元格起点精确齐平**，
  值文本因 ASCII 标记词（`x ` / `report `）而落在 +2 / +7」；
  新门禁只判「单元格起点 == `G3`」⇒ 命中 41/42。
- **代价**：**0 头 0 行 0 散文**改动（只改**裁定记录**与队列项的措辞）。
  ⚠ 代价是**放弃**对子项数量的机器约束（子项边界仍靠人读）。
- **误报风险**：**最低**（判据唯一确定，且与现有 41 块同构）；
  ⚠ 唯一漏判面 = `Solver/LayerCtx.h`（真错位，须由**另一项**承接，否则长期挂着）。
- **对既有门禁判据的影响**：**无**。

### 6.1 方案对比一览

| | 甲 · 统一单值 | 乙 · 允许多值 + A 锚点 | 丙 · 分判 + 白名单 | 丁 · 只裁锚点 |
|---|---|---|---|---|
| 表格改动面 | **1 头 / 9 码行** | **0 头 0 行**（+ 纪律段 1~2 句） | **0 头 0 行** | **0 头 0 行** |
| 现有 42 块命中 | 需先改 `Sparse.h` 才谈得上 | **41 / 42** | **41 / 42**（+白名单 1 块另判） | **41 / 42** |
| 误报风险 | 低（但**语义歧义高**） | 低（前提：锚点 = A） | 中（白名单漏判 / 滥用面） | 最低 |
| 引入新语法 | 合并式引入单元格内次级语法 | 无 | 无 | 无 |
| 引入新机制 | 无 | 纪律段声明 + 子项数一致性判据 | 白名单登记机制 | 无（只裁锚点） |
| 触 120 列上限 | 拆列式不触（推算 ≈ 102 列，余量 ≈ 18） | 不触 | 不触 | 不触 |
| 对既有门禁 | 无 | 无 | 无 | 无 |

---

## 7. 建议（**建议不代裁**）

**推荐：方案乙**（锚点 = **单元格起点**；判据 =「每个出参单元格的首字符 == 分隔线第三组起点」；
允许多子项；子项边界与数量在该头共同纪律段声明）。理由：

1. **零几何改写**：A 锚点下 `Sparse.h` 已零偏差 ⇒ **不需要碰任何公共头的表格**，
   改动面 = **0 头 0 行**（纪律段 1~2 句散文可选）。
2. **只许变严且有牙齿**：在现有 42 块上命中 41/42，**唯一判红项是 `Solver/LayerCtx.h`**，
   且它**确属真错位**（表内标签行/分隔线/数据行三者互不齐）⇒ 判红不是假红。
3. **不误报 `Dense.h` / `Iter.h`**：这两头的 `x 保持原值` 是**单值单元格 + 前导对象名**，
   不是「第二列」⇒ 只要锚点是 A 就不会误判（这正是必须先定锚点的实证理由）。
4. **不引入新语法与新机制**：相比甲（单元格内次级语法）与丙（白名单登记），
   乙 的长期维护面最小。
5. **保留可推翻口**：若负责人后续裁定 §3 的歧义（「`report 回填` + `status`」是一项还是两项）
   并倾向单值化，乙 的子项声明条款可**直接升级**为甲（只需再加一条「每入口 ≤ 1 子项」判据），
   不必推倒重来。

**配套建议（单独立项，勿并入口径项）**：`include/XF/Solver/LayerCtx.h` 的**表内列位错位**
（数据行 +2 / 标签行 −6 / 码列 +1）应**单独走一项**修齐（1 头 5 行：
标签行 1 + 分隔线 2 + 数据行 2）——它与「多值形态」无关，**不属于** `GATE-MATRIX-OUTCOL`。

**若负责人选甲**：受影响清单 = `include/XF/Linalg/Sparse.h` **1 头**、
**2 个入口**（`XfMat_Solve` / `XfMat_Factorize`）、**5 个出参子项单元格**
（`x 保持原值` ×1 · `report 回填` ×2 · `status` ×2）、**4 个空续行**需重排，
块内 **17 行**（标签 1 + 分隔线 2 + 码行 14）中 **9 个码行**受影响
（479 / 480 / 481 / 484 / 485 + 482 / 483 / 486 / 487）。
若同时采纳「表内须写全出参契约」（§4），另加 `include/XF/Linalg/Iter.h` **1 头 · 1~2 行**。

---

## 8. 待裁清单（交负责人）

| # | 待裁项 | 本件给的依据 | 不裁的后果 |
|---|---|---|---|
| C1 | **「出参列起点」的锚点**：A（单元格起点）/ B（值文本起点） | §1 · §2（A 下 42 块中 41 块零偏差；B 下 Dense/Sparse 出现 +2/+7） | 判据写不出「测什么」⇒ 门禁无法实现（裁定 177 订正已登记此方法论） |
| C2 | `report 回填` + `status` 是**一项折两行**还是**两项** | §3（两种读法都与共同纪律段自洽，表本身判不出） | 方案甲的改写目标形态定不下来；子项计数判据也定不下来 |
| C3 | 是否要求「子项数与纪律段声明一致」 | §3 · §6 乙 | 表与纪律段可各自漂移（`Iter.h` 已是类似形态） |
| C4 | `Solver/LayerCtx.h` 的真错位是否**单独立项** | §2.2 · §3 配套建议 | 该块长期挂在 `GATE-MATRIX-OUTCOL` 名下 ⇒ 与多值问题混淆 |
| C5 | `Linalg/Iter.h` 表内未列 `report` 出参是否算缺口 | §4 | 「表 vs 纪律段」表达不一致无归属 |

---

## 9. 实测证据

### 9.1 测量脚本（全部落 `build/`，**已 gitignore，不进仓库**）

| 脚本 | 作用 |
|---|---|
| `build/outcol_measure.py` | 普查 42 块：组起点 / 标签 / 形态 / 偏差集（汇总表） |
| `build/outcol_detail.py` | 逐行普查（两种锚点）+ 字符级 ruler dump + 出参文本全集 + 空行种类 |
| `build/outcol_table.py` | 生成本件 §2.1 主表与附录 A（数字全部脚本产出，无手抄） |
| `build/outcol_assemble.py` | 把主表与附录嵌入正文 → 写出本件（唯一的仓库写入点） |
| `build/outcol_slack.py` | 码列 → 出参列溢出余量 |
| `build/outcol_width.py` | 块内最宽行（120 列上限余量） |
| `build/outcol_gates.sh` | 跑四道验收门禁 |

> 纪律：矩阵块定位**复用** `tools/failmatrix.py` 的 `parse_matrix()`（**不另写第二份解析器**）；
> 几何测量回到**原始行**取字符下标（门禁的 `_strip_comment_prefix` 会 `strip()` 掉行首空白 ⇒ 丢失列位）。

### 9.2 验收命令（WSL · `/mnt/e/MiniMax/XF`）

```
$ python3 tools/prose_matrix_check.py --root .
prose_matrix_check: 扫描 63 个公共头（42 个含失败矩阵块 / 21 个无块，本门禁不覆盖） / 对账 281 个入口 / 状态码登记表 60 码
prose_matrix_check: 发现 326 处差异（PM001 0、PM002 13、PM003 1、PM004 312）
prose_matrix_check: 逐码分布 `XF_NOT_IMPLEMENTED` 173、`XF_OVERFLOW` 139、`XF_BAD_PARAM` 12、`XF_MESH_NOT_FOUND` 1
prose_matrix_check: PM002 逐码分布 `XF_BAD_PARAM` 12、`XF_MESH_NOT_FOUND` 1
prose_matrix_check: PM004 逐码分布 `XF_NOT_IMPLEMENTED` 173、`XF_OVERFLOW` 139
prose_matrix_check: 「共同纪律」段解析到声明的头 40 个（**逐头**判定 ⇒ 不用全局硬编码码集合；裁定 156 ⑥ 的 `XF_NOT_IMPLEMENTED` 另计）
prose_matrix_check: 散文里的**非承诺提及** 6 处（否定式 1 / 历史引述·对比性 5） ⇒ 未计入承诺集（消音不消迹：计数在此，措辞表在文件内可查可改）
   ⇒ 退出码 0

$ python3 tools/failmatrix.py --root .
failmatrix: 扫描 63 个公共头（42 个含失败矩阵块 / 21 个无块，本门禁不覆盖）/ 状态码登记表 60 码 / 实现文件 17 个
failmatrix: 发现 0 处违规（0）；告警 1 处（W003 1）；登记 11 处（别名 0 项、预留 11 项）
   ⇒ 退出码 0

$ python3 tools/lint.py --root .
lint: 扫描 186 文件，发现 0 处
   ⇒ 退出码 0

$ python3 tools/plancheck.py --root .
plancheck: 扫描 169 文件，发现 0 处
   ⇒ 退出码 0
```

> ⚠ **文件计数漂移的归因（诚实披露）**：本件写入前实测 `lint 187 文件` / `plancheck 170 文件`，
> 写入后实测 **186 / 169** ⇒ 各少 1 个。
> **归因**：工作树有**他人在飞改动**（`git status`：`src/Solver/Convergence/Stub.cpp` 被**删除**、
> `src/CMakeLists.txt` / `src/Solver/{Analysis,Convergence}/*.cpp` / `tests/Unit/Solver/TestAnalysis.cpp`
> 被修改）⇒ 该 `.cpp` 被删 ⇒ 两门禁的扫描集各少 1 个。
> **与本件无关**：`tools/lint.py` 只扫 `include/ src/ tests/ tools/` 的 `.h/.cpp/.py`
> （`tools/lint.py:325-331`），`tools/plancheck.py` 只扫同四个目录的 `.h/.cpp`
> （`tools/plancheck.py:175-181`）⇒ 本件（`docs/**` 下的 `.md`）**根本不在两者的扫描集内**。
> ⇒ 本件的写入**不可能**改变这两个计数。**本件未触碰上述在飞文件。**

> 说明：四道门禁在本件写入前后**判定结果一致**（PM001 0 / 违规 0 / lint 0 / plancheck 0）。
> ⚠ `prose_matrix_check` 的 PM002/PM004 计数与旧裁定记载的数字（14 / 314）不同 ⇒
> 这是**当前树**的实测值，本件**不追溯**差异来源（不在本项路权内）。

### 9.3 普查输出（实测摘录）

```
$ python3 build/outcol_measure.py
# 公共头总数（有矩阵块）: 42 / 扫描 63
...
=== include/XF/Linalg/Sparse.h ===
  分隔线 :473  组起点 G1=5 G2=30 G3=85  组宽=[(5, 24), (30, 54), (85, 7)]
  标签行 :472  {'入口': 5, '失败状态码': 30, '出参': 85}
  形态   : 单值含空续行  出参单元格 10 个 / 码行 14 行  空续行 4  偏差集 [0]
    出参起点  85 (dev +0)  行=[474, 475, 476, 477, 478, 479, 480, 481, 484, 485]  文本=['report 回填', 'status', 'x 保持原值', '保持原值']
  码文本起点偏差集(相对 G2): [0]
...
=== include/XF/Solver/LayerCtx.h ===
  分隔线 :106  组起点 G1=5 G2=26 G3=54  组宽=[(5, 20), (26, 27), (54, 20)]
  标签行 :105  {'入口': 5, '失败状态码': 25, '出参': 48}
  形态   : 单值  出参单元格 2 个 / 码行 2 行  空续行 0  偏差集 [2]
    出参起点  56 (dev +2)  行=[107, 108]  文本=['保持原值']
  码文本起点偏差集(相对 G2): [1]
```

```
$ python3 build/outcol_detail.py
--- ruler dump Sparse.h lines 469..489 ---
      0         1         2         3         4         5         6         7         8         9         0         1
      012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789
  472 | *   入口                       失败状态码                                                  出参
  473 | *   ------------------------ ------------------------------------------------------ -------
  479 | *   XfMat_Solve              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /     x 保持原值
  480 | *                            XF_LINALG_ILL_COND / XF_LINALG_SINGULAR /              report 回填
  481 | *                            XF_LINALG_FILL_EXCEED / XF_INVALID_DATA / XF_OOM /     status
...
### include/XF/Linalg/Sparse.h  sep=473 G2=30 G3=85 标签={'入口': 5, '失败状态码': 30, '出参': 85}  (devA=单元格起点-G3, devB=值文本起点-G3)
    479 data XfMat_Solve                code@  30(dev   0) cell@  85(devA    0) val@  87(devB    2)  | x 保持原值
    480 cont                            code@  30(dev   0) cell@  85(devA    0) val@  92(devB    7)  | report 回填
    481 cont                            code@  30(dev   0) cell@  85(devA    0) val@  85(devB    0)  | status
    482 cont                            code@  30(dev   0) cell@None(devA None) val@None(devB None)  |
...
# 汇总：两种锚点口径下的全仓偏差
  单元格起点口径(A) 偏差全集 = [0, 2]
  值文本起点口径(B) 偏差全集 = [0, 2, 7]
  A 口径下多起点块数 = 0 -> []
  B 口径下多起点块数 = 2 -> [('include/XF/Linalg/Dense.h', [0, 2]), ('include/XF/Linalg/Sparse.h', [0, 2, 7])]

# 出参单元格文本全集（15 种）
  'report 回填' × 2 · 'status' × 2 · 'x 保持原值' × 5 · '不产生因子' × 3 · '不登记' × 1 ·
  '保持原值' × 261 · '全部不登记' × 1 · '写出条目数' × 1 · '归属保持原值' × 1 · '挂接不变' × 1 ·
  '无出参' × 1 · '本入口不出参' × 1 · '注册表不变' × 2 · '矩阵保持原状' × 1 · '策略不变' × 1

# 「有码无出参」行的种类
  纯续行（无入口名）合计 = 53   有入口名但出参为空 = 0
```

```
$ python3 build/outcol_slack.py
# 全仓最紧的 12 行（余量 = G3 − 末码末字符）
  余量   1  Comp/Registry.h:213
  余量   1  Field/Boundary.h:174
  ...
  余量   1  Linalg/Backend.h:405
（最小余量 = 1，无一行 ≤ 0 ⇒ 码列从未侵入出参区）
```

```
$ python3 build/outcol_width.py
# 各块最宽行（字符数）· 降序 —— 前 12
  宽  120  余量    0  Solver/Fluid.h:226
  宽  120  余量    0  Material/Plasticity.h:246
  宽  120  余量    0  IO/Stream.h:232
  宽  120  余量    0  IO/ModelIO.h:155
  宽  120  余量    0  IO/MeshIO.h:167
  ...
# 超过 120 列的块数 = 0
# 全仓最宽 = 120（Solver/Fluid.h:226）
```

### 9.4 交叉校验（本件测量与既有门禁独立对账）

- 本件解析出的**数据行（入口）数 = 281** ⇒ 与 `prose_matrix_check` 的「对账 **281** 个入口」**一致**
  ⇒ 本件的表区间与门禁解析器**同构**（不是另写了一份表区间规则）。
- 本件解析出的**含块公共头 = 42** ⇒ 与两门禁的「**42** 个含失败矩阵块」**一致**。
- 本件测得**码列起点偏差集 = [0]**（除 `LayerCtx.h` 的 [1]）⇒ 与裁定 177「码列四者精确齐平」**一致**。

---

## 10. 披露

- **路权内新增文件**：仅 `docs/DEFECTS/evidence/matrix_outcol_policy.md`（本件）。
- **未做**：`git add` / `git commit` / `git push` / `git stash`（**一律未执行**）；
  未改 `include/**` / `src/**` / `tests/**` / `tools/**` / `txt/**` /
  `docs/BACKLOG/queue.json` / `docs/DEFECTS/D-10-dense-rulings.md`。
- **临时脚本**：`build/outcol_{measure,detail,table,slack,width}.py` · `build/outcol_gates.sh`
  —— 全部落 `build/`（**已 gitignore**，不进仓库）；仓库根**无** `.o` / 0 字节垃圾文件。
- **读了路权（`readScope`）以外的文件**（**只读**，逐条披露）：
  1. `docs/BACKLOG/queue.json`（**只读** `GATE-MATRIX-OUTCOL` 条目与 `GATE-CODENAME-UNIFY` 条目；
     **未修改**）——用队列项的 `acceptCriteria` 校准本件的覆盖面；
  2. `include/XF/Linalg/{Dense,Iter,Backend,Oper}.h`（只读，查「report 回填 status」的跨头表达，
     §4）；
  3. `include/XF/Solver/LayerCtx.h`（只读，查唯一列位错位块）；
  4. `include/XF/Linalg/Sparse.h`（只读，在路权内：普查对象 + 语义出处）；
  5. `tools/failmatrix.py`（只读，**在简报给定的读范围内**：`_parse_matrix_at` / `parse_matrix` /
     `_is_separator` / `_strip_comment_prefix` / `ENTRY_RE` / `CODE_TOKEN_RE`）；
  6. `tools/prose_matrix_check.py`（只读，在读范围内；确认它复用 `failmatrix` 的解析器）；
  7. `docs/DEFECTS/D-10-dense-rulings.md`（只读，在读范围内：裁定 169 / 61 / 65 / 65 订正）。
- **未做**：不代裁、不改任何公共头或工具；不引用未复现的数字（全部数字附命令与输出）。

---

## 附录 A · 逐行明细（337 个码行 · 由 `build/outcol_table.py` 生成）

> `devA` = 出参**单元格起点** − `G3`；`devB` = **值文本起点** − `G3`；`dev码` = 码文本起点 − `G2`。
> 「（空 · 纯续行）」= 该行有码、无出参单元格（全仓 53 行，**全部**为无入口名的纯续行）。

```text
### Comp/Registry.h   分隔线行=209  G2=30  G3=98  标签行入口=5 失败状态码=30 出参=98
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  210 数据行   XfReg_Register                 30      0       98      0     98      0  保持原值
  211 数据行   XfReg_Find                     30      0       98      0     98      0  保持原值
  212 数据行   XfReg_Catalog                  30      0       98      0     98      0  保持原值
  213 数据行   XfReg_LoadPlugin               30      0       98      0     98      0  保持原值
  214 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  215 数据行   XfReg_Subscribe                30      0       98      0     98      0  保持原值
  216 数据行   XfReg_Emit                     30      0       98      0     98      0  保持原值
  217 数据行   XfReg_Count                    30      0       98      0     98      0  保持原值
  218 数据行   XfReg_Abi                      30      0       98      0     98      0  保持原值

### Elem/ElemKernel.h   分隔线行=375  G2=28  G3=92  标签行入口=5 失败状态码=28 出参=92
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  376 数据行   XfElem_Register                28      0       92      0     92      0  保持原值
  377 数据行   XfElem_AskVtable               28      0       92      0     92      0  保持原值
  378 数据行   XfElem_CheckCaps               28      0       92      0     92      0  保持原值

### Elem/Eval.h   分隔线行=377  G2=28  G3=92  标签行入口=5 失败状态码=28 出参=92
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  378 数据行   XfElem_Resolve                 28      0       92      0     92      0  保持原值
  379 数据行   XfElem_Evaluate                28      0       92      0     92      0  保持原值
  380 续行    —                              28      0     None   None   None   None  （空 · 纯续行）
  381 数据行   XfElem_Shape                   28      0       92      0     92      0  保持原值
  382 数据行   XfElem_Stiffness               28      0       92      0     92      0  保持原值
  383 续行    —                              28      0     None   None   None   None  （空 · 纯续行）
  384 数据行   XfElem_InternalForce           28      0       92      0     92      0  保持原值
  385 续行    —                              28      0     None   None   None   None  （空 · 纯续行）
  386 数据行   XfElem_Mass                    28      0       92      0     92      0  保持原值
  387 续行    —                              28      0     None   None   None   None  （空 · 纯续行）
  388 数据行   XfElem_Transport               28      0       92      0     92      0  保持原值
  389 续行    —                              28      0     None   None   None   None  （空 · 纯续行）
  390 数据行   XfElem_GaussCount              28      0       92      0     92      0  保持原值
  391 数据行   XfElem_GaussOutput             28      0       92      0     92      0  保持原值
  392 续行    —                              28      0     None   None   None   None  （空 · 纯续行）
  393 数据行   XfElem_NodalOutput             28      0       92      0     92      0  保持原值
  394 续行    —                              28      0     None   None   None   None  （空 · 纯续行）

### Field/Boundary.h   分隔线行=172  G2=30  G3=98  标签行入口=5 失败状态码=30 出参=98
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  173 数据行   XfBoundary_Create              30      0       98      0     98      0  保持原值
  174 数据行   XfBoundary_Add                 30      0       98      0     98      0  保持原值
  175 数据行   XfBoundary_AskSpec             30      0       98      0     98      0  保持原值
  176 数据行   XfBoundary_Symmetry            30      0       98      0     98      0  保持原值

### Field/DofReorder.h   分隔线行=426  G2=30  G3=100  标签行入口=5 失败状态码=30 出参=100
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  427 数据行   XfDofPerm_Build                30      0      100      0    100      0  保持原值
  428 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  429 数据行   XfDofPerm_Verify               30      0      100      0    100      0  保持原值
  430 数据行   XfDofPerm_Map                  30      0      100      0    100      0  保持原值
  431 数据行   XfDofPerm_RemapList            30      0      100      0    100      0  保持原值
  432 数据行   XfDofMap_RemapAsk              30      0      100      0    100      0  保持原值
  433 数据行   XfDofPerm_Remap                30      0      100      0    100      0  保持原值
  434 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  435 数据行   XfDofSubset_Remap              30      0      100      0    100      0  保持原值
  436 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  437 数据行   XfDofSubset_Split              30      0      100      0    100      0  保持原值
  438 数据行   XfDofSubset_Independent        30      0      100      0    100      0  保持原值
  439 数据行   XfDofSubset_ExtractField       30      0      100      0    100      0  保持原值
  440 数据行   XfDofSubset_MergeField         30      0      100      0    100      0  保持原值
  441 数据行   XfDofSubset_Weights            30      0      100      0    100      0  保持原值
  442 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  443 数据行   XfDofSubset_CheckSync          30      0      100      0    100      0  保持原值

### Form/Assembly.h   分隔线行=199  G2=30  G3=98  标签行入口=5 失败状态码=30 出参=98
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  200 数据行   XfAssembly_Create              30      0       98      0     98      0  保持原值
  201 数据行   XfAssembly_Attach              30      0       98      0     98      0  保持原值
  202 数据行   XfAssembly_RowOwner            30      0       98      0     98      0  保持原值
  203 数据行   XfAssembly_ElemNodes           30      0       98      0     98      0  保持原值
  204 数据行   XfAssembly_DomainElems         30      0       98      0     98      0  保持原值
  205 数据行   XfAssembly_BeginDomain         30      0       98      0     98      0  保持原值
  206 数据行   XfAssembly_Apply               30      0       98      0     98      0  保持原值
  207 数据行   XfAssembly_EndDomain           30      0       98      0     98      0  保持原值

### Form/Constraint.h   分隔线行=236  G2=33  G3=101  标签行入口=5 失败状态码=33 出参=101
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  237 数据行   XfConstraint_Create            33      0      101      0    101      0  保持原值
  238 数据行   XfConstraint_AddSpc            33      0      101      0    101      0  保持原值
  239 数据行   XfConstraint_AddLinearMpc      33      0      101      0    101      0  保持原值
  240 数据行   XfConstraint_AddRigidRegion     33      0      101      0    101      0  保持原值
  241 数据行   XfConstraint_AddConnector      33      0      101      0    101      0  保持原值
  242 数据行   XfConstraint_ChooseMethod      33      0      101      0    101      0  保持原值
  243 数据行   XfConstraint_Apply             33      0      101      0    101      0  保持原值
  244 续行    —                              33      0     None   None   None   None  （空 · 纯续行）
  245 数据行   XfConstraint_AskReaction       33      0      101      0    101      0  保持原值

### Form/Contact.h   分隔线行=249  G2=31  G3=99  标签行入口=5 失败状态码=31 出参=99
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  250 数据行   XfContact_Create               31      0       99      0     99      0  保持原值
  251 数据行   XfContact_AddPair              31      0       99      0     99      0  保持原值
  252 数据行   XfContact_DeriveStiffness      31      0       99      0     99      0  保持原值
  253 数据行   XfContact_Prepare              31      0       99      0     99      0  保持原值
  254 数据行   XfContact_Assemble             31      0       99      0     99      0  保持原值
  255 数据行   XfContact_StateScan            31      0       99      0     99      0  保持原值
  256 数据行   XfContact_AskStats             31      0       99      0     99      0  保持原值

### IO/MeshIO.h   分隔线行=159  G2=24  G3=106  标签行入口=5 失败状态码=24 出参=106
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  160 数据行   XfMeshIO_Defaults              24      0      106      0    106      0  保持原值
  161 数据行   XfMeshIO_Write                 24      0      106      0    106      0  保持原值
  162 数据行   XfMeshIO_Read                  24      0      106      0    106      0  保持原值
  163 续行    —                              24      0     None   None   None   None  （空 · 纯续行）
  164 续行    —                              24      0     None   None   None   None  （空 · 纯续行）
  165 续行    —                              24      0     None   None   None   None  （空 · 纯续行）
  166 数据行   XfMeshIO_AskStat               24      0      106      0    106      0  保持原值

### IO/ModelIO.h   分隔线行=148  G2=30  G3=112  标签行入口=5 失败状态码=30 出参=112
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  149 数据行   XfModelIO_Defaults             30      0      112      0    112      0  保持原值
  150 数据行   XfModelIO_Write                30      0      112      0    112      0  保持原值
  151 数据行   XfModelIO_Read                 30      0      112      0    112      0  保持原值
  152 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  153 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  154 数据行   XfModelIO_AskStat              30      0      112      0    112      0  保持原值

### IO/ResultIO.h   分隔线行=159  G2=24  G3=93  标签行入口=5 失败状态码=24 出参=93
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  160 数据行   XfResultIO_Defaults            24      0       93      0     93      0  保持原值
  161 数据行   XfResultIO_Open                24      0       93      0     93      0  保持原值
  162 数据行   XfResultIO_WriteStep           24      0       93      0     93      0  保持原值
  163 数据行   XfResultIO_Close               24      0       93      0     93      0  保持原值
  164 数据行   XfResultIO_AskStat             24      0       93      0     93      0  保持原值

### IO/Stream.h   分隔线行=220  G2=24  G3=106  标签行入口=5 失败状态码=24 出参=106
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  221 数据行   XfStream_Register              24      0      106      0    106      0  保持原值
  222 数据行   XfStream_Open                  24      0      106      0    106      0  保持原值
  223 续行    —                              24      0     None   None   None   None  （空 · 纯续行）
  224 续行    —                              24      0     None   None   None   None  （空 · 纯续行）
  225 数据行   XfStream_Read                  24      0      106      0    106      0  保持原值
  226 数据行   XfStream_Write                 24      0      106      0    106      0  保持原值
  227 数据行   XfStream_Seek                  24      0      106      0    106      0  保持原值
  228 数据行   XfStream_Tell                  24      0      106      0    106      0  保持原值
  229 数据行   XfStream_Close                 24      0      106      0    106      0  保持原值
  230 数据行   XfStream_AskLimits             24      0      106      0    106      0  保持原值
  231 数据行   XfStream_SetLimits             24      0      106      0    106      0  保持原值

### Linalg/Backend.h   分隔线行=402  G2=34  G3=82  标签行入口=5 失败状态码=34 出参=82
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  403 数据行   XfBackend_Register             34      0       82      0     82      0  注册表不变
  404 数据行   XfBackend_Ask                  34      0       82      0     82      0  保持原值
  405 数据行   XfBackend_Catalog              34      0       82      0     82      0  写出条目数
  406 数据行   XfBackend_LoadPlugin           34      0       82      0     82      0  全部不登记
  407 续行    —                              34      0     None   None   None   None  （空 · 纯续行）
  408 数据行   XfBackend_Select               34      0       82      0     82      0  保持原值
  409 续行    —                              34      0     None   None   None   None  （空 · 纯续行）
  410 数据行   XfBackend_NoteFallback         34      0       82      0     82      0  不登记
  411 数据行   XfBackend_AskFallback          34      0       82      0     82      0  保持原值
  412 数据行   XfBackend_SetFallbackPolicy     34      0       82      0     82      0  策略不变
  413 数据行   XfBackend_AskFallbackPolicy     34      0       82      0     82      0  保持原值

### Linalg/Dense.h   分隔线行=549  G2=27  G3=90  标签行入口=5 失败状态码=27 出参=90
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  550 数据行   XfDense_Axpy                   27      0       90      0     90      0  保持原值
  551 数据行   XfDense_Scal                   27      0       90      0     90      0  保持原值
  552 数据行   XfDense_Dot                    27      0       90      0     90      0  保持原值
  553 数据行   XfDense_Nrm2                   27      0       90      0     90      0  保持原值
  554 数据行   XfDense_Gemv                   27      0       90      0     90      0  保持原值
  555 数据行   XfDense_Symv                   27      0       90      0     90      0  保持原值
  556 数据行   XfDense_Trsv                   27      0       90      0     90      0  保持原值
  557 数据行   XfDense_Gemm                   27      0       90      0     90      0  保持原值
  558 数据行   XfDense_Syrk                   27      0       90      0     90      0  保持原值
  559 数据行   XfDense_Trsm                   27      0       90      0     90      0  保持原值
  560 数据行   XfDense_LuFactor               27      0       90      0     90      0  不产生因子
  561 数据行   XfDense_LuSolve                27      0       90      0     92      2  x 保持原值
  562 数据行   XfDense_LdltFactor             27      0       90      0     90      0  不产生因子
  563 数据行   XfDense_LdltSolve              27      0       90      0     92      2  x 保持原值
  564 数据行   XfDense_QrFactor               27      0       90      0     90      0  不产生因子
  565 续行    —                              27      0     None   None   None   None  （空 · 纯续行）
  566 数据行   XfDense_QrSolve                27      0       90      0     92      2  x 保持原值
  567 数据行   XfDense_QrApply                27      0       90      0     90      0  保持原值
  568 数据行   XfDense_QrApplyT               27      0       90      0     90      0  保持原值
  569 数据行   XfDense_CheckSymmetry          27      0       90      0     90      0  本入口不出参

### Linalg/Eigen.h   分隔线行=376  G2=31  G3=81  标签行入口=5 失败状态码=31 出参=81
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  377 数据行   XfEigen_Create                 31      0       81      0     81      0  保持原值
  378 数据行   XfEigen_BuildShifted           31      0       81      0     81      0  保持原值
  379 数据行   XfEigen_AttachFactor           31      0       81      0     81      0  挂接不变
  380 数据行   XfEigen_Solve                  31      0       81      0     81      0  保持原值
  381 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  382 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  383 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  384 数据行   XfEigen_AskModes               31      0       81      0     81      0  保持原值
  385 数据行   XfEigen_AskVectors             31      0       81      0     81      0  保持原值
  386 数据行   XfEigen_AskReport              31      0       81      0     81      0  保持原值

### Linalg/Iter.h   分隔线行=190  G2=21  G3=81  标签行入口=5 失败状态码=21 出参=81
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  191 数据行   XfIter_Solve                   21      0       81      0     83      2  x 保持原值
  192 续行    —                              21      0     None   None   None   None  （空 · 纯续行）
  193 续行    —                              21      0     None   None   None   None  （空 · 纯续行）

### Linalg/Oper.h   分隔线行=370  G2=29  G3=83  标签行入口=5 失败状态码=29 出参=83
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  371 数据行   XfMat_SpMV                     29      0       83      0     83      0  保持原值
  372 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  373 数据行   XfMat_MulVec                   29      0       83      0     83      0  保持原值
  374 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  375 数据行   XfMat_MulVecBlock              29      0       83      0     83      0  保持原值
  376 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  377 数据行   XfMat_SpMVBlock                29      0       83      0     83      0  保持原值
  378 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  379 数据行   XfMat_SpMVTranspose            29      0       83      0     83      0  保持原值
  380 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  381 数据行   XfVec_Axpy                     29      0       83      0     83      0  保持原值
  382 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  383 数据行   XfVec_Scal                     29      0       83      0     83      0  保持原值
  384 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  385 数据行   XfVec_Dot                      29      0       83      0     83      0  保持原值
  386 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  387 数据行   XfMat_ProbeSymmetry            29      0       83      0     83      0  保持原值
  388 数据行   XfMat_CheckSymmetry            29      0       83      0     83      0  无出参
  389 续行    —                              29      0     None   None   None   None  （空 · 纯续行）
  390 数据行   XfMat_SetRowOwner              29      0       83      0     83      0  归属保持原值
  391 数据行   XfMat_RowOwner                 29      0       83      0     83      0  保持原值
  392 数据行   XfMat_AskDomainRange           29      0       83      0     83      0  保持原值

### Linalg/Ordering.h   分隔线行=296  G2=31  G3=85  标签行入口=5 失败状态码=31 出参=85
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  297 数据行   XfOrder_Create                 31      0       85      0     85      0  保持原值
  298 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  299 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  300 数据行   XfOrder_AskPerm                31      0       85      0     85      0  保持原值
  301 数据行   XfOrder_MapRow                 31      0       85      0     85      0  保持原值
  302 数据行   XfOrder_Apply                  31      0       85      0     85      0  矩阵保持原状
  303 数据行   XfOrder_AskStats               31      0       85      0     85      0  保持原值
  304 数据行   XfOrder_AskFingerprint         31      0       85      0     85      0  保持原值
  305 数据行   XfOrder_EstimateFill           31      0       85      0     85      0  保持原值
  306 续行    —                              31      0     None   None   None   None  （空 · 纯续行）

### Linalg/Precond.h   分隔线行=474  G2=32  G3=85  标签行入口=5 失败状态码=32 出参=85
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  475 数据行   XfPrecond_Create               32      0       85      0     85      0  保持原值
  476 续行    —                              32      0     None   None   None   None  （空 · 纯续行）
  477 数据行   XfPrecond_Apply                32      0       85      0     85      0  保持原值
  478 续行    —                              32      0     None   None   None   None  （空 · 纯续行）
  479 数据行   XfPrecond_Refactor             32      0       85      0     85      0  保持原值
  480 数据行   XfPrecond_AskMem               32      0       85      0     85      0  保持原值
  481 数据行   XfPrecond_AskAmgConfig         32      0       85      0     85      0  保持原值
  482 数据行   XfPrecond_EstimateMemory       32      0       85      0     85      0  保持原值
  483 续行    —                              32      0     None   None   None   None  （空 · 纯续行）
  484 数据行   XfPrecond_RegisterVtable       32      0       85      0     85      0  注册表不变
  485 数据行   XfPrecond_AskVtable            32      0       85      0     85      0  保持原值

### Linalg/Sparse.h   分隔线行=473  G2=30  G3=85  标签行入口=5 失败状态码=30 出参=85
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  474 数据行   XfMat_CreatePattern            30      0       85      0     85      0  保持原值
  475 数据行   XfMat_Data                     30      0       85      0     85      0  保持原值
  476 数据行   XfMat_Assemble                 30      0       85      0     85      0  保持原值
  477 数据行   XfMat_Zero                     30      0       85      0     85      0  保持原值
  478 数据行   XfMat_Nnz                      30      0       85      0     85      0  保持原值
  479 数据行   XfMat_Solve                    30      0       85      0     87      2  x 保持原值
  480 续行    —                              30      0       85      0     92      7  report 回填
  481 续行    —                              30      0       85      0     85      0  status
  482 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  483 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  484 数据行   XfMat_Factorize                30      0       85      0     92      7  report 回填
  485 续行    —                              30      0       85      0     85      0  status
  486 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  487 续行    —                              30      0     None   None   None   None  （空 · 纯续行）

### Material/Damage.h   分隔线行=197  G2=24  G3=96  标签行入口=5 失败状态码=24 出参=96
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  198 数据行   XfDamage_Defaults              24      0       96      0     96      0  保持原值
  199 数据行   XfDamage_Drive                 24      0       96      0     96      0  保持原值
  200 数据行   XfDamage_Evolve                24      0       96      0     96      0  保持原值
  201 数据行   XfDamage_Register              24      0       96      0     96      0  保持原值
  202 数据行   XfDamage_Ask                   24      0       96      0     96      0  保持原值

### Material/Hyperelastic.h   分隔线行=186  G2=24  G3=72  标签行入口=5 失败状态码=24 出参=72
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  187 数据行   XfHyper_Defaults               24      0       72      0     72      0  保持原值
  188 数据行   XfHyper_Energy                 24      0       72      0     72      0  保持原值
  189 数据行   XfHyper_Stress                 24      0       72      0     72      0  保持原值
  190 数据行   XfHyper_Register               24      0       72      0     72      0  保持原值
  191 数据行   XfHyper_Ask                    24      0       72      0     72      0  保持原值

### Material/Plasticity.h   分隔线行=240  G2=24  G3=112  标签行入口=5 失败状态码=24 出参=112
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  241 数据行   XfPlastic_Defaults             24      0      112      0    112      0  保持原值
  242 数据行   XfPlastic_Yield                24      0      112      0    112      0  保持原值
  243 数据行   XfPlastic_ReturnMap            24      0      112      0    112      0  保持原值
  244 数据行   XfPlastic_Register             24      0      112      0    112      0  保持原值
  245 数据行   XfPlastic_Ask                  24      0      112      0    112      0  保持原值

### Material/Viscoelastic.h   分隔线行=172  G2=24  G3=72  标签行入口=5 失败状态码=24 出参=72
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  173 数据行   XfVisco_Defaults               24      0       72      0     72      0  保持原值
  174 数据行   XfVisco_Update                 24      0       72      0     72      0  保持原值
  175 数据行   XfVisco_Modulus                24      0       72      0     72      0  保持原值
  176 数据行   XfVisco_Register               24      0       72      0     72      0  保持原值
  177 数据行   XfVisco_Ask                    24      0       72      0     72      0  保持原值

### Math/Tensor.h   分隔线行=255  G2=29  G3=99  标签行入口=5 失败状态码=29 出参=99
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  256 数据行   XfTensor_Contract33            29      0       99      0     99      0  保持原值
  257 数据行   XfTensor_Product33             29      0       99      0     99      0  保持原值
  258 数据行   XfTensor_Deviatoric            29      0       99      0     99      0  保持原值
  259 数据行   XfTensor_I1                    29      0       99      0     99      0  保持原值
  260 数据行   XfTensor_I2                    29      0       99      0     99      0  保持原值
  261 数据行   XfTensor_I3                    29      0       99      0     99      0  保持原值
  262 数据行   XfTensor_J2                    29      0       99      0     99      0  保持原值
  263 数据行   XfTensor_EquivalentStress      29      0       99      0     99      0  保持原值
  264 数据行   XfTensor_VoigtToTensor6        29      0       99      0     99      0  保持原值
  265 数据行   XfTensor_TensorToVoigt6        29      0       99      0     99      0  保持原值
  266 数据行   XfEigen_Symmetric3             29      0       99      0     99      0  保持原值
  267 数据行   XfEigen_Symmetric3Fast         29      0       99      0     99      0  保持原值
  268 数据行   XfQuat_Mul                     29      0       99      0     99      0  保持原值
  269 数据行   XfQuat_Normalize               29      0       99      0     99      0  保持原值
  270 数据行   XfQuat_ToRot3                  29      0       99      0     99      0  保持原值
  271 数据行   XfRot3_ToQuat                  29      0       99      0     99      0  保持原值
  272 数据行   XfQuat_FromAxisAngle           29      0       99      0     99      0  保持原值

### Mesh/Sew.h   分隔线行=297  G2=31  G3=91  标签行入口=5 失败状态码=31 出参=91
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  298 数据行   XfSew_Defaults                 31      0       91      0     91      0  保持原值
  299 数据行   XfMesh_Sew                     31      0       91      0     91      0  保持原值
  300 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  301 续行    —                              31      0     None   None   None   None  （空 · 纯续行）
  302 数据行   XfMesh_AskSewReport            31      0       91      0     91      0  保持原值
  303 数据行   XfMesh_AskBoundaryFaces        31      0       91      0     91      0  保持原值
  304 数据行   XfMesh_AskFreeEdges            31      0       91      0     91      0  保持原值
  305 数据行   XfMesh_AskFaceOrientation      31      0       91      0     91      0  保持原值
  306 数据行   XfMesh_AskBrokenFaces          31      0       91      0     91      0  保持原值

### Mesh/Topology.h   分隔线行=298  G2=30  G3=90  标签行入口=5 失败状态码=30 出参=90
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  299 数据行   XfMesh_ElemNodes               30      0       90      0     90      0  保持原值
  300 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  301 数据行   XfMesh_ElemType                30      0       90      0     90      0  保持原值
  302 数据行   XfMesh_ElemFaces               30      0       90      0     90      0  保持原值
  303 数据行   XfMesh_FaceNodes               30      0       90      0     90      0  保持原值
  304 数据行   XfMesh_ElemEdges               30      0       90      0     90      0  保持原值
  305 数据行   XfMesh_EdgeNodes               30      0       90      0     90      0  保持原值
  306 数据行   XfMesh_AskEdgeAdjacency        30      0       90      0     90      0  保持原值
  307 数据行   XfMesh_DomainNums              30      0       90      0     90      0  保持原值
  308 数据行   XfMesh_DomainElems             30      0       90      0     90      0  保持原值
  309 数据行   XfMesh_DofRange                30      0       90      0     90      0  保持原值

### Post/Derived.h   分隔线行=188  G2=24  G3=72  标签行入口=5 失败状态码=24 出参=72
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  189 数据行   XfDerived_Register             24      0       72      0     72      0  保持原值
  190 数据行   XfDerived_AskInfo              24      0       72      0     72      0  保持原值
  191 数据行   XfDerived_Evaluate             24      0       72      0     72      0  保持原值
  192 数据行   XfDerived_Catalog              24      0       72      0     72      0  保持原值

### Post/Result.h   分隔线行=203  G2=24  G3=94  标签行入口=5 失败状态码=24 出参=94
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  204 数据行   XfResult_Create                24      0       94      0     94      0  保持原值
  205 数据行   XfResult_AddStep               24      0       94      0     94      0  保持原值
  206 数据行   XfResult_AskMeta               24      0       94      0     94      0  保持原值
  207 数据行   XfResult_AskStep               24      0       94      0     94      0  保持原值
  208 数据行   XfResult_EnergyCheck           24      0       94      0     94      0  保持原值
  209 数据行   XfResult_AskExtreme            24      0       94      0     94      0  保持原值

### Runtime/Domain.h   分隔线行=201  G2=26  G3=92  标签行入口=5 失败状态码=26 出参=92
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  202 数据行   XfDomain_Plan                  26      0       92      0     92      0  保持原值
  203 数据行   XfDomain_AskRange              26      0       92      0     92      0  保持原值
  204 数据行   XfDomain_Exchange              26      0       92      0     92      0  保持原值
  205 数据行   XfDomain_Reduce                26      0       92      0     92      0  保持原值
  206 数据行   XfDomain_AskComm               26      0       92      0     92      0  保持原值

### Runtime/Session.h   分隔线行=199  G2=30  G3=99  标签行入口=5 失败状态码=30 出参=99
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  200 数据行   XfSession_Create               30      0       99      0     99      0  保持原值
  201 数据行   XfSession_RegisterJob          30      0       99      0     99      0  保持原值
  202 数据行   XfSession_RunJob               30      0       99      0     99      0  保持原值
  203 数据行   XfSession_SaveCheckpoint       30      0       99      0     99      0  保持原值
  204 数据行   XfSession_AskCheckpoint        30      0       99      0     99      0  保持原值
  205 续行    —                              30      0     None   None   None   None  （空 · 纯续行）
  206 数据行   XfSession_Restart              30      0       99      0     99      0  保持原值
  207 续行    —                              30      0     None   None   None   None  （空 · 纯续行）

### Solver/Analysis.h   分隔线行=241  G2=27  G3=95  标签行入口=5 失败状态码=27 出参=95
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  242 数据行   XfAnalysis_Create              27      0       95      0     95      0  保持原值
  243 数据行   XfAnalysis_AddStep             27      0       95      0     95      0  保持原值
  244 数据行   XfAnalysis_RunStep             27      0       95      0     95      0  保持原值
  245 数据行   XfAnalysis_AskStep             27      0       95      0     95      0  保持原值
  246 数据行   XfStep_AskSpec                 27      0       95      0     95      0  保持原值
  247 数据行   XfStep_Restart                 27      0       95      0     95      0  保持原值
  248 数据行   XfRamp_Eval                    27      0       95      0     95      0  保持原值

### Solver/Convergence.h   分隔线行=259  G2=24  G3=72  标签行入口=5 失败状态码=24 出参=72
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  260 数据行   XfSolver_AskFault              24      0       72      0     72      0  保持原值
  261 数据行   XfSolver_NextAction            24      0       72      0     72      0  保持原值

### Solver/Explicit.h   分隔线行=182  G2=36  G3=105  标签行入口=5 失败状态码=36 出参=105
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  183 数据行   XfExplicit_Defaults            36      0      105      0    105      0  保持原值
  184 数据行   XfExplicit_CriticalDt          36      0      105      0    105      0  保持原值
  185 数据行   XfExplicit_ApplyMassScaling     36      0      105      0    105      0  保持原值
  186 数据行   XfExplicit_Step                36      0      105      0    105      0  保持原值
  187 数据行   XfExplicit_AskStat             36      0      105      0    105      0  保持原值

### Solver/Fatigue.h   分隔线行=225  G2=29  G3=88  标签行入口=5 失败状态码=29 出参=88
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  226 数据行   XfFatigue_Defaults             29      0       88      0     88      0  保持原值
  227 数据行   XfFatigue_RegisterCurve        29      0       88      0     88      0  保持原值
  228 数据行   XfFatigue_AskCurve             29      0       88      0     88      0  保持原值
  229 数据行   XfFatigue_Life                 29      0       88      0     88      0  保持原值
  230 数据行   XfFatigue_CriticalPlane        29      0       88      0     88      0  保持原值
  231 数据行   XfFatigue_Damage               29      0       88      0     88      0  保持原值

### Solver/Fault.h   分隔线行=134  G2=30  G3=64  标签行入口=5 失败状态码=30 出参=64
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  135 数据行   XfFaultCtx_Init                30      0       64      0     64      0  保持原值
  136 数据行   XfSolver_ReportVerdict         30      0       64      0     64      0  保持原值
  137 数据行   XfSolver_AskFaultCtx           30      0       64      0     64      0  保持原值
  138 数据行   XfSolver_AskVerdict            30      0       64      0     64      0  保持原值

### Solver/Fluid.h   分隔线行=219  G2=30  G3=100  标签行入口=5 失败状态码=30 出参=100
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  220 数据行   XfFluid_Defaults               30      0      100      0    100      0  保持原值
  221 数据行   XfFluid_RegisterTurbulence     30      0      100      0    100      0  保持原值
  222 数据行   XfFluid_AskTurbulence          30      0      100      0    100      0  保持原值
  223 数据行   XfFluid_BuildCells             30      0      100      0    100      0  保持原值
  224 数据行   XfFluid_Solve                  30      0      100      0    100      0  保持原值
  225 数据行   XfFluid_AskResidual            30      0      100      0    100      0  保持原值

### Solver/Heat.h   分隔线行=169  G2=25  G3=73  标签行入口=5 失败状态码=25 出参=73
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  170 数据行   XfHeat_Defaults                25      0       73      0     73      0  保持原值
  171 数据行   XfHeat_AskEnthalpy             25      0       73      0     73      0  保持原值
  172 数据行   XfHeat_Step                    25      0       73      0     73      0  保持原值
  173 数据行   XfHeat_ViewFactor              25      0       73      0     73      0  保持原值
  174 数据行   XfHeat_AskTemperature          25      0       73      0     73      0  保持原值

### Solver/LayerCtx.h   分隔线行=106  G2=26  G3=54  标签行入口=5 失败状态码=25 出参=48
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  107 数据行   XfSolverCtx_Init               27      1       56      2     56      2  保持原值
  108 数据行   XfSolver_AskCtx                27      1       56      2     56      2  保持原值

### Solver/Nonlinear.h   分隔线行=187  G2=27  G3=75  标签行入口=5 失败状态码=27 出参=75
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  188 数据行   XfNewton_Defaults              27      0       75      0     75      0  保持原值
  189 数据行   XfNewton_Solve                 27      0       75      0     75      0  保持原值
  190 数据行   XfNewton_AskReport             27      0       75      0     75      0  保持原值
  191 数据行   XfNewton_DetectSnapback        27      0       75      0     75      0  保持原值

### Solver/Optimization.h   分隔线行=224  G2=24  G3=94  标签行入口=5 失败状态码=24 出参=94
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  225 数据行   XfOpt_Defaults                 24      0       94      0     94      0  保持原值
  226 数据行   XfOpt_Solve                    24      0       94      0     94      0  保持原值
  227 数据行   XfOpt_AskResult                24      0       94      0     94      0  保持原值
  228 数据行   XfOpt_AskSens                  24      0       94      0     94      0  保持原值
  229 数据行   XfSurrogate_Build              24      0       94      0     94      0  保持原值
  230 数据行   XfSurrogate_Predict            24      0       94      0     94      0  保持原值

### Solver/Spectral.h   分隔线行=187  G2=32  G3=101  标签行入口=5 失败状态码=32 出参=101
    行 类型    入口                            码起点   dev码     单元起点   devA    值起点   devB  出参单元格文本
  188 数据行   XfSpectral_Defaults            32      0      101      0    101      0  保持原值
  189 数据行   XfSpectral_Solve               32      0      101      0    101      0  保持原值
  190 续行    —                              32      0     None   None   None   None  （空 · 纯续行）
  191 数据行   XfSpectral_AskReport           32      0      101      0    101      0  保持原值
  192 数据行   XfSpectral_TakeMode            32      0      101      0    101      0  保持原值
  193 数据行   XfSpectral_FreqResponse        32      0      101      0    101      0  保持原值

```
