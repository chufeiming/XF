# 整数句柄族出参口径方案对比（`GATE-ANALYSIS-CONTRACT`）

> **本项性质**：**只出方案对比，不代裁**。裁定权在负责人。
> **本项未改任何源文件、头文件、测试、CMake、队列、裁定文档**（详见 §8）。
> 报告日期：2026-10-20 · 登记来源：`docs/DEFECTS/D-10-dense-rulings.md` **裁定 68（G-1）**
> · 队列条目：`docs/BACKLOG/queue.json` → `GATE-ANALYSIS-CONTRACT`（`owns: docs/DEFECTS/evidence/analysis_handle_contract.md`）

---

## 0. 摘要、方法与取证方式

### 0.1 一句话结论

**全仓整数句柄族创建型入口共 32 个**，其中 **`T**` 形态 7 个**、**`T*` 形态 25 个**；**`T**` 形态不只 `Analysis.h` 一个头**（跨 6 个头），而 **32 个里的 25 个已是单指针** ⇒ **多数形态是 `T*`**。
另有 **9 个不透明结构体（真指针）创建型入口**（`T**` 6 个 + 槽位地址惯例 `T*` 3 个）—— **这两类不可混为一谈**（裁定 68 已订正过一次该说法）。
**ABI 实测**：改**形参类型 ⇒ `abi.py --check` 判红**（形参类型进快照）；改**结构体字段类型 ⇒ 判绿**（字段类型不进快照）。

### 0.2 术语与口径（本报告的判定规则，先钉死再算数）

| 口径 | 定义 | 判定依据 |
|---|---|---|
| **整数句柄族** | `typedef XfHandle Xxx;`（`XfHandle` = `uint64_t`） | `include/XF/Core/Entity.h` |
| **不透明结构体（真指针）** | `typedef struct Xxx Xxx;`（**不完整类型**） | 9 个，见 §1.1 |
| **完整结构体** | `typedef struct Xxx { … } Xxx;`（**有公开字段**） | 例：`XfDofPerm` / `XfSolverCtx` / `XfFaultCtx` |
| **创建型入口** | 出参是「实体类型指针」且该入口**建立一个新的实体实例** | 逐条读 `@brief`/`@param[out]` 判定，见 §1.2（整数句柄族）与 §1.3（真指针族） |
| **方向（in/out）** | 紧邻声明的 doxygen 块 `@param[in]`/`@param[out]` 的**参数名** | 无标注时降级为启发式（深度 ≥ 2 → out；深度 = 1 → ambiguous） |

### 0.3 取证方式（可复现）

| 目的 | 命令（在 WSL `Ubuntu-26.04` 下执行） |
|---|---|
| 全仓普查（类型底账 + 入口清单 + 方向判定） | `python3 build/survey_handles.py` · `python3 build/final_table.py` · `python3 build/input_side.py` |
| 文档语义核对 | `python3 build/doc_brief.py <Sym>…` |
| **ABI 实测（全程在 `/tmp` 副本上做）** | `bash build/abi_probe.sh` |
| 调用点精确计数 | `bash build/callsite_exact.sh` |

> 临时脚本全部落 `build/`（`.gitignore` 已排除 `build/`），**不在版本控制内** ⇒ `build/` 被清理后脚本会消失，
> 但**本报告已内嵌全部关键输出摘要**（各类计数、ABI 三次变异的判红/判绿证据、调用点分布）⇒ 证据不随脚本丢失。
> ABI 实测脚本把 `include/` + `docs/ABI/` + `tools/abi.py` 复制到 `/tmp/xf_abi_probe` 后**只改副本**，测完 `rm -rf` ⇒ 仓库源文件零改动（§8 有 `git status` 佐证）。

---

## 1. 全仓普查

### 1.1 类型底账（事实）

**事实**：公共头 **63 个**（`include/XF/**/*.h`）。

- **整数句柄族 22 个**，**全部**在 `include/XF/Core/Entity.h` 唯一登记：
  `XfAnalysis` · `XfAssembly` · `XfBoundarySet` · `XfCheckpoint` · `XfConstraint` · `XfContact` ·
  `XfCosiLink` · `XfDerived` · `XfDofMap` · `XfElemKernel` · `XfField` · `XfJob` · `XfLoad` ·
  `XfMat` · `XfMatl` · `XfMesh` · `XfOverset` · `XfResult` · `XfSession` · `XfSolver` · `XfStep` · `XfStreamHandle`
- **不透明结构体 9 个**（**真指针**，与整数句柄族**不可混同**）：
  `XfArena`（`Core/Mem.h`）· `XfPool` · `XfThread`（`Core/Thread.h`）·
  `XfDenseLu` · `XfDenseLdlt` · `XfDenseQr`（`Linalg/Dense.h`）·
  `XfEigen`（`Linalg/Eigen.h`）· `XfOrdering`（`Linalg/Ordering.h`）· `XfPrecond`（`Linalg/Precond.h`）
- **事实**：22 个整数句柄族里 **18 个有公开产出入口**；**4 个没有**：
  `XfCheckpoint`（只有 `XfCheckpoint_Destroy`）· `XfDerived`（只有 `XfDerived_Register` + `XfDerived_Destroy`）·
  `XfSolver`（只有 `XfBackend_Register`，不产句柄）· `XfElemKernel`
  （`include/XF/Elem/Eval.h` 明写「**`XfElemKernel` 句柄保留但无产出入口（裁定 4）**」）。

### 1.2 创建型入口 —— 整数句柄族（**32 个**）

**事实**（逐条读 doxygen 判定「是否建立新实体」后固化；清单见 `build/final_table.py` 的 `CLASS` 表）：

| 头 | 入口 | 当前出参形态 |
|---|---|---|
| `Field/Boundary.h` | `XfBoundary_Create` | `XfBoundarySet*` |
| `Field/DofReorder.h` | `XfDofPerm_Remap` | `XfDofMap*` |
| `Field/DofReorder.h` | `XfDofSubset_Remap` | `XfDofMap*` |
| `Field/DofReorder.h` | `XfDofSubset_ExtractField` | `XfField*` |
| `Field/DofReorder.h` | `XfDofSubset_MergeField` | `XfField*` |
| `Field/Field.h` | `XfField_Create` | `XfField*` |
| `Field/Field.h` | `XfField_Clone` | `XfField*` |
| **`Form/Assembly.h`** | **`XfAssembly_Create`** | **`XfAssembly**`** |
| **`Form/Constraint.h`** | **`XfConstraint_Create`** | **`XfConstraint**`** |
| **`Form/Contact.h`** | **`XfContact_Create`** | **`XfContact**`** |
| **`Form/Load.h`** | **`XfLoad_Create`** | **`XfLoad**`** |
| `IO/MeshIO.h` | `XfMeshIO_Read` | `XfMesh*` |
| `IO/ModelIO.h` | `XfModelIO_Read` | `XfAnalysis*` |
| `IO/ResultIO.h` | `XfResultIO_Open` | `XfHandle*`（**裸句柄**，非族别名） |
| `IO/Stream.h` | `XfStream_Open` | `XfStreamHandle*` |
| `Linalg/Eigen.h` | `XfEigen_BuildShifted` | `XfMat*` |
| `Linalg/Sparse.h` | `XfMat_CreatePattern` | `XfMat*` |
| **`Material/MaterialModel.h`** | **`XfMatl_Create`** | **`XfMatl**`** |
| `Mesh/Mesh.h` | `XfMesh_Create` | `XfMesh*` |
| `Mesh/Mesh.h` | `XfMesh_DofMap` | `XfDofMap*` |
| `Mesh/Renumber.h` | `XfMesh_Renumber` | `XfMesh*` |
| `Mesh/Renumber.h` | `XfMesh_RenumberDof` | `XfDofMap*` |
| `Mesh/Repair.h` | `XfMesh_Repair` | `XfMesh*` |
| `Post/Result.h` | `XfResult_Create` | `XfResult*` |
| `Runtime/Session.h` | `XfSession_Create` | `XfSession*` |
| `Runtime/Session.h` | `XfSession_RegisterJob` | `XfJob*` |
| **`Solver/Analysis.h`** | **`XfAnalysis_Create`** | **`XfAnalysis**`** |
| **`Solver/Analysis.h`** | **`XfAnalysis_AddStep`** | **`XfStep**`** |
| `Solver/Coupled.h` | `XfCosi_Create` | `XfCosiLink*` |
| `Solver/Coupled.h` | `XfOverset_Create` | `XfOverset*` |
| `Solver/Heat.h` | `XfHeat_AskTemperature` | `XfField*` |
| `Solver/Transient.h` | `XfTransient_ApplyDamping` | `XfMat*` |

> **合计 32 = `T*` 25 + `T**` 7**。
> **`T**` 的 7 个落在 6 个头**：`Form/Assembly.h` · `Form/Constraint.h` · `Form/Contact.h` · `Form/Load.h` ·
> `Material/MaterialModel.h` · `Solver/Analysis.h`（该头 2 个）。

**另 1 个整数句柄族的 `T**` 出参，但不是创建**：`XfAnalysis_AskStep`（`Solver/Analysis.h`，`XfStep** step`）——
文档明写「出参步句柄（**只读视图**，随分析销毁而失效）」⇒ 它**不建立新实体**。
⇒ **全公共面整数句柄族的 `T**` 出参共 8 处**（7 创建 + 1 视图）。

**另有 2 个产出句柄但**非创建**（批量出参，调用方给数组）**：`XfMat_MulVecBlock` / `XfMat_SpMVBlock`
（`Linalg/Oper.h`，出参 `XfField*` 是数组首元素）。

### 1.3 创建型入口 —— 不透明结构体（真指针，**9 个**）

| 头 | 入口 | 当前出参形态 | 语义 |
|---|---|---|---|
| `Core/Mem.h` | `XfArena_Create` | `XfArena**` | **标准 C 惯例（正确）** |
| `Core/Thread.h` | `XfPool_Create` | `XfPool**` | **标准 C 惯例（正确）** |
| `Core/Thread.h` | `XfThread_Spawn` | `XfThread**` | **标准 C 惯例（正确）** |
| `Linalg/Dense.h` | `XfDense_LuFactor` | `XfDenseLu**` | **标准 C 惯例（正确）** |
| `Linalg/Dense.h` | `XfDense_LdltFactor` | `XfDenseLdlt**` | **标准 C 惯例（正确）** |
| `Linalg/Dense.h` | `XfDense_QrFactor` | `XfDenseQr**` | **标准 C 惯例（正确）** |
| `Linalg/Eigen.h` | `XfEigen_Create` | `XfEigen*` | **槽位地址惯例**（见 §2.3） |
| `Linalg/Ordering.h` | `XfOrder_Create` | `XfOrdering*` | **槽位地址惯例** |
| `Linalg/Precond.h` | `XfPrecond_Create` | `XfPrecond*` | **槽位地址惯例** |

> **合计 9 = `T**` 6 + `T*` 3**。
> ⚠ **不透明结构体族内部也不统一**：`Arena`/`Pool`/`Thread`/`Dense*` 用 `T**`（正确惯例），
> 而 `Eigen`/`Ordering`/`Precond` 用 `T*`（**槽位地址**，非 C 惯例）⇒ **「真指针族一律 `T**`」这句话在本仓也不成立**。

### 1.4 输入侧（同一问题的另一半，决策点 ⑥ 用）

**事实**（`build/input_side.py`）—— 整数句柄族形参的（方向, 深度, const）分布：

| 方向 | 深度 | const 性 | 数量 |
|---|---|---|---|
| in | 0（**按值传句柄**） | mutable | **140** |
| in | 0 | const | 1 |
| in | 1（**指针载整数句柄**） | **mutable** | **63**（分布在 **59 个入口 / 13 个头**） |
| in | 1 | const | 2（`const XfField* xBlock` 等批量入参） |
| out | 0（原地覆写） | mutable | 11 |
| out | 1 | mutable | 26 |
| out | 2 | mutable | **8** |

「指针载整数句柄」入参（`T*` 承载整数句柄）逐头分布：
`Form/Assembly.h` 8 入口 · `Form/Constraint.h` 8 · `Form/Contact.h` 6 · `Form/Load.h` 10 ·
`Runtime/Session.h` 7 · `Solver/Analysis.h` 6 · `Post/Result.h` 6 · `Solver/Coupled.h` 3 ·
`Field/Boundary.h` 1 · `IO/ResultIO.h` 1 · `Material/MaterialModel.h` 1 · `Post/Derived.h` 1 ·
`Solver/LayerCtx.h` 1。

---

## 2. 现状形态的分类（四类，**不是两类**）

> ⚠ 裁定 68 已订正过一次「全仓皆单指针」的说法 ⇒ 本报告按**类型语义**分四类，不做笼统归并。

### 2.1 A 类 · 整数句柄族 · **按值传 + 单指针出参**（主流）

- **25 个创建型入口**（§1.2 中非 `T**` 的全部）。
- 特征：句柄**按值**进出（`XfMesh mesh` / `XfMesh* mesh`）。
- 典型：`XfMesh_Create(..., XfMesh* mesh)` · `XfField_Create(..., XfField* field)` · `XfMat_CreatePattern(..., XfMat* mat)`。
- **判定**：语义正确，与 `typedef XfHandle` 的标量本质一致。

### 2.2 B 类 · 整数句柄族 · **指针载槽 + 双指针出参**（`Solver/Analysis.h` 全族）

- **7 个创建型入口 + 1 个视图入口**（§1.2）。
- **实现侧机制（事实）**：`src/Solver/Analysis/Analysis.cpp` 的 `ResolveAnalysis(XfHandle h)` 接收**句柄值**；
  `XfAnalysis_AddStep` / `XfAnalysis_AskStep` 的入参 `XfAnalysis* ana` 在实现里被**解引用**（`ResolveAnalysis(*ana)`）
  ⇒ **`ana` 是「存放整数句柄的槽地址」**，不是句柄本身。
- ⇒ B 类**内部自洽**（`Create` 写 `*ana`，`AddStep` 读 `*ana`），但**与 A 类的调用方变量形态互不兼容**（见 §3.4 误用风险）。

### 2.3 C 类 · 不透明结构体 · **`T**` 出参**（标准 C 惯例，**正确**）

- **6 个**（`XfArena_Create` / `XfPool_Create` / `XfThread_Spawn` / `XfDense_LuFactor` / `XfDense_LdltFactor` / `XfDense_QrFactor`）。
- 判定：`typedef struct X X;` 是**不完整类型** ⇒ 调用方无法声明该类型对象 ⇒ 出参**必须**是 `T**` ⇒ **现状正确，不在待裁范围**。

### 2.4 D 类 · 不透明结构体 · **`T*` 出参 = 槽位地址**（**第三种惯例，风险最高**）

- **3 个**：`XfEigen_Create`（`Linalg/Eigen.h`）· `XfOrder_Create`（`Linalg/Ordering.h`）· `XfPrecond_Create`（`Linalg/Precond.h`）。
- **实现侧事实**：
  - `src/Linalg/Eigen/Eigen.cpp`：`void** slot = reinterpret_cast<void**>(eigen); *slot = static_cast<void*>(self);`
  - `src/Linalg/Ordering/Ordering.cpp`：`ResolveOrd(const XfOrdering* o)` —— 注释明写
    「**把『槽位地址』当成『对象地址』时，小结构也照样跑，只在读 `fingerprint` 等尾部字段时越界——ASan 报的是栈缓冲区溢出，真因却在句柄解包**」。
  - `src/Linalg/Precond/Precond.cpp`：`ResolvePrecond(const XfPrecond* slot)` —— 同样按字节读写槽位。
- **调用方写法（`src/Linalg/Solve/Solve.cpp`）**：
  `void* ordSlot = nullptr; XfOrdering* ordHandle = static_cast<XfOrdering*>(static_cast<void*>(&ordSlot));`
  —— 靠**强转**绕过「不完整类型不可取址」的 C++ 限制。
- ⚠ **该惯例有实测事故记录**：`Solve.cpp` 注释明写「**Create 与 Ask 必须传同一个槽位地址**。传『槽位里装的内容』会被二次解包 ⇒ 野指针（**实测崩**）」。
- ⇒ **D 类与 C 类不可混同**；且 D 类**不是**「整数句柄族」问题，是**不透明结构体族内部**的不一致 ⇒ 建议**单列**（决策点 ⑦）。

### 2.5 E 类（补充）· 完整结构体 · `T*` 出参 = 调用方自备存储

- 例：`XfDofPerm_Build(..., XfDofPerm** out)`（`Field/DofReorder.h`）、`XfSolver_AskCtx(..., XfSolverCtx** ctx)`（`Solver/LayerCtx.h`）。
- `XfDofPerm` / `XfSolverCtx` 是**有公开字段的完整类型** ⇒ 出参 `T**` 表示「调用方提供存储，内核填内容」，**不是**句柄语义。
- ⇒ 本报告**不**把这类计入「整数句柄族」统计（裁定 68 的订正方向一致）。

---

## 3. 方案对比（4 条路径，**互斥性已标注**）

> **给对比，不替负责人选。** 路径 甲/乙/丁 互斥；**丙 ⊃ 甲**（已在表内标明差异点）。

### 3.0 对比总表

| 维度 | **甲 · 整数句柄族全改单指针** | **乙 · 整数句柄族全改双指针** | **丙 · 按实体语义分治**（= 甲 + 真指针族不动 + 槽位地址单列） | **丁 · 零公共面改动，只立规则与门禁** |
|---|---|---|---|---|
| **规则表述** | 凡整数句柄族（`typedef XfHandle`）的出参，一律 `T*` | 凡整数句柄族的出参，一律 `T**` | 整数句柄族 → `T*`；不透明结构体族 → 维持其既有形态并加门禁；槽位地址惯例单列为待裁 | 不改任何已发布签名；只把「整数句柄族出参 = `T**`」写成散文口径 + 门禁锁死 |
| **改冻结头形参类型？** | **是**（8 处，6 个头） | **是**（25 处，**25 个头**） | **是**（同甲，8 处） | **否** |
| **破坏性变更？** | **是** | **是**（面更大） | **是**（同甲） | **否** |
| **要 minor 提升 + `abi.py --accept`？** | **是**（0.1.0 → 0.2.0） | **是** | **是**（同甲） | **否**（ABI 2541 零变化） |
| **调用方改动量** | **46 个调用点**（全在 `tests/`，`src/` = 0） | 25 个头的入口的调用点需逐族清点（**本项未逐条实测**；已知 `Form/*`+`Material` 5 族为 0） | 同甲 | **0** |
| **误用风险（现在能写出什么错代码）** | 现状的 `T**` 形态**大部分是编译期错误**（`XfAnalysis ana;` + `&ana` ⇒ 类型不匹配）⇒ 风险主要是**认知**（照别族直觉写会编译不过）；改后 `T*` 仍是**编译期**拦住错误 | 把整数句柄当不透明结构体 ⇒ `T**` 形式**允许**调用方写 `XfAnalysis* p = ...; p->field` 这类**看着像真指针**的代码 ⇒ 错误**更晚暴露** | 同甲；但**额外**处理 D 类（槽位地址）⇒ 可顺带消灭 `Solve.cpp` 已记录的「实测崩」通道 | 保留全部已知误用通道（§3.4） |
| **可验证判据** | G5 `abi.py --check` 判红（**8 删 8 增**，条目总数不变）＋ 新门禁（§6.3） | 同上（25 删 25 增） | 同甲 ＋ D 类门禁（槽位地址出参判红） | 现有 G5 **判不了**（无漂移）⇒ **必须新立门禁**才有判据 |
| **一句话代价/风险** | 代价：一次 minor 提升 + 46 个测试调用点改写；风险：改动集中在 `tests/`，`src/` 零调用 ⇒ **回归面小** | 代价：25 头的公共面大改 + 25 族调用点；风险：**把整数句柄语义改错**（与裁定 68 订正方向相反） | 代价：同甲，但**多背一个子项**（D 类 3 入口 + 约 166 个 `src/`+`tests/` 命中行，含注释、真实调用点未实测，见 §3.5）；风险：子项拖延使甲迟迟不落地 | 代价：0；风险：**已知的反 C 惯例原样保留**，且「形参类型」类错误**无门禁可判** |

### 3.1 路径甲 —— 整数句柄族全改单指针（范围最小）

- **规则**：出参为整数句柄族时，形参类型必须是 `T*`。
- **公共面影响**：改 **6 个头 / 8 处形参**（明细见 §5.1）⇒ **破坏性变更** ⇒ **须 minor 提升（0.1.0 → 0.2.0）+ `abi.py --accept`**。
  实测（`build/abi_probe.sh` 变异 M3）：**8 删 8 增，条目总数 2541 不变**（`FN` 行数 435 不变）。
- **调用方改动量（实测，`build/callsite_exact.sh`）**：
  | 入口 | 真实调用点 | 分布 |
  |---|---|---|
  | `XfAnalysis_Create` | **15** | `tests/Unit/Solver/TestAnalysis.cpp`(7) + `TestLayerCtx.cpp`(1) + `TestSpectral.cpp`(3) + `TestTransient.cpp`(4) |
  | `XfAnalysis_AddStep` | **25** | `tests/Unit/Solver/TestAnalysis.cpp`(23) + `TestSpectral.cpp`(1) + `TestTransient.cpp`(1) |
  | `XfAnalysis_AskStep` | **6** | `tests/Unit/Solver/TestAnalysis.cpp`(6) |
  | `XfAssembly_Create` / `XfConstraint_Create` / `XfContact_Create` / `XfLoad_Create` / `XfMatl_Create` | **0 / 0 / 0 / 0 / 0** | 实现是 `Stub.cpp` 桩（`src/Form/*/Stub.cpp`、`src/Material/MaterialModel/Stub.cpp`）⇒ 公共面从未被真实实现兑现 ⇒ **零调用点** |
  | **合计** | **46** | **`src/` = 0，`tests/` = 46** |
  > ⚠ **该数是「移动靶」上的快照**：本项与他人并行开发期间，`tests/Unit/Solver/TestSpectral.cpp`（他人新增）带来 4 个新调用点 ⇒ 计数从 42 变为 46 ⇒ **实施前须重跑 `build/callsite_exact.sh` 取当刻值**。
- **误用风险（能写出什么错代码）**：
  1. `XfAnalysis ana; XfAnalysis_Create(&spec, &ana);` ⇒ **编译不过**（`XfAnalysis**` vs `XfAnalysis*`）⇒ 编译期拦住。
  2. `XfAnalysis* ana = XF_HANDLE_NULL; XfAnalysis_Create(&spec, &ana);` ⇒ **正确**（裁定 68 已写入 `Analysis.h` 散文）。
  3. 改后（`T*`）若调用方照旧写 `XfAnalysis* ana; XfAnalysis_Create(&spec, &ana);` ⇒ **编译不过**（`&ana` 是 `XfAnalysis**`）⇒ 编译期拦住，**不会静默出错**。
  4. ⚠ **仍会静默出错的通道**：`XfAnalysis* ana`（槽指针）与 `XfAnalysis ana`（句柄值）**在 C 里是不同类型但都只占 8 字节** ⇒ 任何以 `void*` 收的入口（`XfSolver_AskFault(void* analysis, …)`）都能接收**任意一种** ⇒ 传错 ⇒ 静默取到垃圾。**这条通道不由出参口径批次解决**（见决策点 ⑧）。
- **可验证判据**：① `python3 tools/abi.py --check --root .` 判红（8 行漂移）⇒ 强制走 minor 流程；
  ② 新门禁（§6.3 提案 A）判「整数句柄族出参深度 = 1」⇒ 迁移后**长期守住**。

### 3.2 路径乙 —— 整数句柄族全改双指针（面最大）

- **规则**：出参为整数句柄族时，形参类型一律 `T**`。
- **公共面影响**：**25 处形参**（32 个创建型入口中的 25 个 `T*`）+ 另 1 个 `T**` 视图入口保持不变 ⇒ 破坏性变更 ⇒ minor 提升 + `--accept`。
- **调用方改动量**：**本项未逐族实测**（`build/callsite_exact.sh` 只实测了 `T**` 那 8 个入口）⇒ **不得引用未实测数字**；已知 `Form/*`+`Material` 五族为 0 调用点。
- **误用风险**：`T**` 让调用方的变量类型变成 `XfAnalysis*` ⇒ 调用方**容易**写出「把 `XfAnalysis*` 当真指针解引用」的代码（`ana->x`）⇒ 语义上把整数句柄**伪装成不透明结构体** ⇒ 与裁定 68 已订正的方向相反。
- **可验证判据**：同甲（25 删 25 增）。
- **事实提示**：`T**` 的 25 个族里**已有 5 个零调用点的桩**（`Form/*`+`Material`）—— **迁移面主要是「从来没人调过的桩」** ⇒ 乙的「省事」只对桩族成立，对其余 20 个头不成立。

### 3.3 路径丙 —— 按实体语义分治（= 甲 ＋ 真指针族不动 ＋ D 类单列）

- **规则**：① 整数句柄族 → `T*`；② 不透明结构体族 → **维持其既有形态**（`T**` 6 个 + `T*` 3 个）并**分别**立门禁；③ 完整结构体族 → 不动。
- **公共面影响**：**同甲**（8 处 / 6 头 / 一次 minor 提升）。
- **额外子项**：D 类 3 个入口（`XfEigen_Create` / `XfOrder_Create` / `XfPrecond_Create`）的槽位地址惯例。
  ⚠ **其规模远大于甲**：`src/`+`tests/` **命中行数** `XfEigen_Create` 53 · `XfOrder_Create` 57 · `XfPrecond_Create` 56（**命中行含大量注释**；**真实调用点数本项未逐条实测**）⇒ **不得**把 166 当作调用点数引用。
- **风险**：D 类子项若排期拖延 ⇒ 甲的落地被拖住 ⇒ 建议**甲与 D 类解耦**（D 类单独立项）。

### 3.4 路径丁 —— 零公共面改动，只立规则与门禁

- **规则**：承认现状形态（整数句柄族出参 = `T**`），把它写成散文口径并立门禁锁死；**不改任何签名** ⇒ **零 ABI 变化、不需 minor 提升**。
- **调用方改动量**：**0**。
- **误用风险（保留的已知通道，全部有实测/代码依据）**：
  1. **跨族混用编译不过**（`XfAnalysis ana;` + `&ana`）⇒ 编译期拦住，但**体验差**（调用方须按族记两套写法）。
  2. **`Analysis.h` 与 `Convergence.cpp` 的散文互相不兼容（事实）**：
     - `include/XF/Solver/Analysis.h` 规定：`XfAnalysis* ana = XF_HANDLE_NULL; XfAnalysis_Create(&spec, &ana);`
     - `src/Solver/Convergence/Convergence.cpp` 规定：`XfAnalysis ana; XfSolver_AskFault(&ana, &f);`
     ⇒ **两套调用方变量形态互斥**（前者要 `XfAnalysis*` 变量，后者要 `XfAnalysis` 变量）⇒ 照后者写的代码**无法**调用前者。
     ⇒ **推断**：D 类（槽位地址）惯例在整数句柄族也有同构影子（B 类）—— 即「指针载整数句柄」这一形态在仓内是**成体系的**，不是孤例。
  3. **D 类槽位地址的实测事故**（`Solve.cpp` 注释）：传「槽位里装的内容」⇒ 二次解包 ⇒ **野指针（实测崩）**。
  4. **`void*` 洞**：`XfSolver_AskFault(void* analysis, …)` 的公共散文只写「分析句柄」（`include/XF/Solver/Convergence.h`）⇒ **两种读法**（句柄值 / 句柄地址）⇒ 公共头不可判 ⇒ 须读实现才能确定。
- **可验证判据**：**现有门禁全部判不了**（无漂移 ⇒ G5 绿）⇒ **必须新立门禁**（§6.3）才有牙齿。

### 3.5 附注：D 类（槽位地址）调用点规模

| 入口 | `src/`+`tests/` 命中行数（**含注释命中**） | 真实调用点数 |
|---|---|---|
| `XfEigen_Create` | 53 | **未实测** |
| `XfOrder_Create` | 57 | **未实测** |
| `XfPrecond_Create` | 56 | **未实测** |

> ⚠ 本项**只**实测了 §3.1 表中 8 个 `T**` 入口的真实调用点（46）。上表右列**留空**是因为未逐条核实，**不得**当作数字引用。

---

## 4. 必须先裁的决策点清单

> 每条给出：**问题 / 两种以上读法 / 各自后果 / 倾向 + 理由**。倾向是**建议**，最终由负责人裁定。

### ① 出参形态**是否**统一（整数句柄族）

- **问题**：整数句柄族的创建型出参，要不要收敛成一种形态？
- **读法 A（统一）**：32 个创建型入口的出参形态收敛为 1 种 ⇒ 调用方只学一套规则；新族有样板。
- **读法 B（不统一）**：承认「A 类 25 个 + B 类 7 个」两种形态并存，把各自的调用范式写进散文（`Analysis.h` 已这样做）。
- **各自后果**：A ⇒ 一次 minor 提升 + 46 个测试调用点改写 + 新门禁；B ⇒ 零改动，但**保留**「两套调用方变量形态互斥」这一已知摩擦（§3.4-2），且新族仍可任选其一 ⇒ 摩擦随族增长。
- **倾向**：**倾向 A（统一）**。理由：① **多数形态已是 `T*`（25 : 7）** ⇒ 统一方向是**顺多数**，不是推倒重来；② 46 个调用点**全在 `tests/`、`src/` 为 0** ⇒ 回归面小；③ `Form/*`+`Material` 五族是**零调用点的桩** ⇒ 迁移几乎是「改签名不改行为」；④ 统一后才有**可判定的门禁**（§6.3 提案 A）。

### ② 若统一，是「全部单指针」/「全部双指针」/「按结构体可变性分」

- **读法 A（全部单指针）**：8 处形参改 `T**` → `T*`。
- **读法 B（全部双指针）**：25 处形参改 `T*` → `T**`。
- **读法 C（按可变性分：可变的双指针、不可变的不必）**：
  **事实**：`typedef XfHandle` 是**不可变标量**（`uint64_t`）⇒ 本仓**没有任何「可变」与「不可变」的整数句柄之分** ⇒ **读法 C 在本仓退化为读法 A**（全部单指针）。
  ⇒ 这是本项的**硬事实结论**：**「按可变性分」在本仓不构成第三条独立路径**。
- **各自后果**：A ⇒ 8 处改动 / 46 调用点 / 1 次 minor；B ⇒ 25 处改动 / 调用点未逐族实测 / 1 次 minor，且**把整数句柄语义改错**（伪装成不透明结构体）。
- **倾向**：**倾向 A（全部单指针）**。理由：① 与 `typedef XfHandle` 的标量本质一致；② 与 32 个创建型入口中**已有 25 个**的形态一致；③ 与 A 类族的**入参**形态（按值传，140 处）一致 ⇒ 出参入参**同族同形**；④ 读法 B 会与「真指针惯例」（`XfArena**`）**混同** ⇒ 正是裁定 68 已订正过的错误。

### ③ 迁移期策略（旧形态保留多久 / 是否提供过渡入口）

- **问题**：迁移批次内，旧的双指针形态要保留多久？是否要过渡入口（如 `XfAnalysis_CreateV2`）？
- **读法 A（硬切，零过渡）**：一个批次内把 6 个头的 8 处全改完，**不提供过渡入口** ⇒ 旧调用方编译不过 ⇒ 明确失败而非静默错。
- **读法 B（过渡入口并存）**：新增 `..._CreateEx`（新形态）而保留旧入口 ⇒ 双形态长期并存 ⇒ 与①「统一」自相矛盾。
- **读法 C（分批 + 过渡）**：分批改，旧批次期间保留旧形态。
- **各自后果**：A ⇒ 旧调用方**一次性**编译失败（可定位）；B ⇒ 形态分裂长期化 ⇒ 门禁无法「零白名单」；C ⇒ `abi.py` 基线是**全仓单文件**（`docs/ABI/XF_<ver>-abi.txt`）⇒ **每批都要一次 `--accept`** ⇒ **每批一次 minor 提升** ⇒ 3 批 = 3 次 minor 提升，且中间态在历史里不可见。
- **倾向**：**倾向 A（硬切，1 批做完）**，理由：① 46 个调用点全在仓内（`tests/`），**无外部调用方**（0.1.0 尚未发布任何宿主）；② `abi.py` 基线是单文件 ⇒ 分批 = 多次 minor ⇒ 与⑤「已发布契约只增不改」的审计性相悖；③ 旧形态保留期越长，「按 `Analysis.h` 散文写的那套写法」越会被更多族照抄 ⇒ 摩擦放大。

### ④ **ABI 影响**与 `abi.py` **快照条目数变化**的实测预估

- **事实（实测，`build/abi_probe.sh`）**：
  | 项 | 实测值 |
  |---|---|
  | 当前基线 | `docs/ABI/XF_0.1.0-abi.txt` = **2541 行** = 63 头注释行 + **FN 435** + **EN 478** + **FL 1178** |
  | 改**形参类型**（M1） | **判红**（exit=1），报 1 删 1 增 ⇒ **形参类型进快照** |
  | 8 处 `T**`→`T*` 一次改完（M3） | **判红**，**8 删 8 增**，**总条目数 2541 不变**（`FN` 435 不变） |
  | 改**结构体字段类型**（M2） | **判绿**（exit=0）⇒ **字段类型不进快照** |
- **推断**：路径甲的 ABI 影响 = **8 行 `FN` 内容变化，条目总数 0 变化** ⇒ `--accept` 只会重写那 8 行；路径乙 = **25 行**变化，条目总数仍 0 变化。
- **后果**：`abi.py --check` 对本项**有牙齿**（形参类型可见）⇒ 迁移**必然**触发 minor 流程（不能悄悄改）。
- **倾向**：**无需倾向**（这是实测事实，负责人据此裁 ①/② 即可）。**但请注意**：条目总数不变**不等于**「零 ABI 影响」—— `FN` 行是**整条原型文本**，改了就是**破坏性变更**（`abi.py` 自己也这么判红）。

### ⑤ 与「已发布契约只增不改」纪律的关系

- **读法 A（登记为例外）**：本项属**缺陷订正**，允许在一次 minor 提升内**改既有 `FN` 行**（`FN` 行本来就会随 minor 重基线）。
- **读法 B（只增不改）**：`FN` 行逐字不动 ⇒ **本项不可落地** ⇒ `GATE-ANALYSIS-CONTRACT` 只能以「规则 + 门禁」形式结案（= 路径丁）。
- **各自后果**：A ⇒ 承认「缺陷订正须既有 ABI 条目逐字不动」存在例外（裁定 68 已按此口径**不改**冻结头，本项若采纳甲则是**反例**）⇒ 需负责人**明确写下例外口径**，否则后续争议无据；B ⇒ 结案但遗留 8 处已知摩擦。
- **倾向**：**倾向 A，并请负责人明写例外口径**。理由：① 裁定 68 当时**不改**冻结头的核心理由是「该族此前为桩、从未被真实实现兑现 ⇒ 无外部调用方受影响」—— **实测显示这一理由在本项同样成立**（`Form/*`+`Material` 五族 0 调用点；`Analysis` 族调用点全在 `tests/`）；② 但 **`Analysis.h` 已被真实实现兑现**（裁定 68 / 72）⇒ **调用方已经存在**（`tests/` 46 处）⇒ 本项属「**已有调用方的破坏性变更**」⇒ **必须**走 minor 提升 + 显式评审，**不能**按「缺陷订正零破坏」的口径轻放。

### ⑥ 输入侧口径是否一并统一（63 处「指针载整数句柄」入参）

- **问题**：`XfAnalysis* ana`（指针载整数句柄）这类入参要不要一并改成按值传（`XfAnalysis ana`）？
- **读法 A（只清出参）**：出参统一为 `T*`，入参**不动**（`XfAnalysis* ana` 保持）⇒ 调用方变量形态是 `XfAnalysis*`（`Create` 要 `&ana`，`AddStep` 要 `ana`）⇒ **两套写法仍在**。
- **读法 B（出入参同批统一）**：入参也改按值（`XfAnalysis ana`）⇒ 32 个创建型入口的**族内**形态一致，但**跨族**（`Form/*`+`Post/*`+`Runtime/*` 共 59 个入口 / 13 个头）仍是指针载 ⇒ **范围再翻一倍**。
- **各自后果**：A ⇒ 迁移面小（8 处 / 6 头 / 46 调用点），但**入参形态不动 ⇒ 调用方仍须记两套变量形态**；B ⇒ 范围从 6 头扩到 13 头、调用点从 46 扩到未实测量级。
- **倾向**：**倾向 A（本批只清出参）**，理由：① ①/② 裁的是**出参口径**，入参是**另一个问题**（且**当前无实测证据表明入参形态造成过事故**）；② 入参侧的「指针载整数句柄」在仓内是**成体系**的（59 个入口 / 13 个头）⇒ 它是**另一个独立的一致性问题**，宜单独立项；③ ⚠ 登记 ≠ 豁免：建议**另立队列项**（如 `GATE-HANDLE-INPUT-PARITY`），**不**在本项内处理。

### ⑦ 槽位地址惯例（D 类：Eigen/Ordering/Precond 的 `T*`）是否单列为待裁项

- **问题**：`XfEigen_Create` / `XfOrder_Create` / `XfPrecond_Create` 的 `T*` 出参（实为「槽位地址」）要不要改？
- **读法 A（单列，本项不碰）**：登记为独立待裁项（与「整数句柄族出参」**不是同一件事**）。
- **读法 B（并入本批一起清）**：连同 D 类一起改成 `T**` ⇒ 3 个头 / 3 处形参 + **约 166 个 `src/`+`tests/` 命中行（含注释；真实调用点**未实测**）**。
- **各自后果**：A ⇒ 「实测崩」通道（`Solve.cpp` 注释）继续存在，但**不拖累**出参口径落地；B ⇒ 一次性清干净，但**本项范围显著变大**且**真实调用点数未实测**（不满足「不编造数字」）。
- **倾向**：**倾向 A（单列）**。理由：① D 类是**不透明结构体**问题，与整数句柄族**语义正交**（裁定 68 订正的方向）；② 它的规模（3 头 / 166 命中行）与本项（6 头 / 46 调用点）不同量级；③ 建议**同时**立 §6.3 提案 C（对 D 类判红）作为**待裁登记**，但**门禁落地必须晚于该项的实现改造**（否则门禁一落地即红）——**登记 ≠ 豁免**。

### ⑧ `void*` 洞与「两套调用方变量形态」是否本批一并处理

- **问题**：`XfSolver_AskFault(void* analysis, …)`（`include/XF/Solver/Convergence.h`）的公共散文只写「分析句柄」⇒ 两种读法（值 / 地址）⇒ 且它与 `Analysis.h` 规定的调用方变量形态**互斥**（§3.4-2）。
- **读法 A（本项不碰，登记）**：`void*` 洞**不由出参口径批次解决**（`void*` 装不下 `uint64_t` 句柄 ⇒ 只能传地址 ⇒ 歧义是**入参侧**问题）。
- **读法 B（本批一并改）**：连带把 `Convergence.h` 的散文改清。
- **各自后果**：A ⇒ 歧义保留，但**避与在飞项撞车**；B ⇒ 改 `Convergence.h` 是**另一个头的散文改动**，且该头正被在飞项 `L8-CTX-WIRING`（子项①「`XfSolver_AskFault` 由桩换为真实现」）**同时触碰** ⇒ **同文件多写者冲突**。
- **倾向**：**倾向 A（登记，不在本批处理）**。理由：① `L8-CTX-WIRING` 正在同一符号上工作（队列条目 `3′ 子项①`）⇒ 本项**不得**碰 `Convergence.h` 的散文；② 该问题的**归属是入参侧**（⑥/⑧），与本项的**出参口径**正交；③ 建议把「`Convergence.h` 散文与 `Analysis.h` 散文互斥」这一**实测事实**转交 `L8-CTX-WIRING` 负责人一并处置。

---

## 5. 若采纳「统一」：逐头迁移清单与批次划分

> 前提：负责人裁定为 **① 统一 + ② 全部单指针 + ③ 硬切 1 批**（按 §4 的倾向）。
> 目标形参一律 `T*`（整数句柄族）。

### 5.1 逐头迁移清单（**8 处 / 6 个头**）

| # | 头 | 入口 | 当前形参 | 目标形参 | 破坏性 | 要 minor 提升 | 真实调用点 | 调用点所在 |
|---|---|---|---|---|---|---|---|---|
| 1 | `include/XF/Form/Assembly.h` | `XfAssembly_Create` | `XfAssembly** asmb` | `XfAssembly* asmb` | **是** | **是** | 0 | —（`src/Form/Assembly/Stub.cpp` 桩） |
| 2 | `include/XF/Form/Constraint.h` | `XfConstraint_Create` | `XfConstraint** con` | `XfConstraint* con` | **是** | **是** | 0 | —（桩） |
| 3 | `include/XF/Form/Contact.h` | `XfContact_Create` | `XfContact** con` | `XfContact* con` | **是** | **是** | 0 | —（桩） |
| 4 | `include/XF/Form/Load.h` | `XfLoad_Create` | `XfLoad** load` | `XfLoad* load` | **是** | **是** | 0 | —（桩） |
| 5 | `include/XF/Material/MaterialModel.h` | `XfMatl_Create` | `XfMatl** mat` | `XfMatl* mat` | **是** | **是** | 0 | —（`src/Material/MaterialModel/Stub.cpp` 桩） |
| 6 | `include/XF/Solver/Analysis.h` | `XfAnalysis_Create` | `XfAnalysis** ana` | `XfAnalysis* ana` | **是** | **是** | **15** | `tests/Unit/Solver/TestAnalysis.cpp`(7) · `TestLayerCtx.cpp`(1) · `TestSpectral.cpp`(3) · `TestTransient.cpp`(4) |
| 7 | `include/XF/Solver/Analysis.h` | `XfAnalysis_AddStep` | `XfStep** step` | `XfStep* step` | **是** | **是** | **25** | `tests/Unit/Solver/TestAnalysis.cpp`(23) · `TestSpectral.cpp`(1) · `TestTransient.cpp`(1) |
| 8 | `include/XF/Solver/Analysis.h` | `XfAnalysis_AskStep` | `XfStep** step` | `XfStep* step` | **是** | **是** | **6** | `tests/Unit/Solver/TestAnalysis.cpp`(6) |
| | | | | | | | **46** | **`src/` = 0**（`tests/` 4 个文件） |

**配套的散文改动（ABI 中性，但必须同批）**：
- `include/XF/Solver/Analysis.h`：`XfAnalysis_Create` 的 `@param[out] ana` 段落（现文写着「本出参是 `XfAnalysis**`… 调用方须声明指针变量」）**逐字改写**为 `T*` 口径；
  `XfAnalysis_AddStep` / `XfAnalysis_AskStep` 的 `@param[out] step` 同步改写。
- `include/XF/Core/Handle.h` / `include/XF/Core/Entity.h`：可加一句「整数句柄族出参统一为 `T*`」的**总口径**散文（纯注释，零 ABI）。

### 5.2 批次划分

**硬约束**：`abi.py` 的基线是**全仓单文件** `docs/ABI/XF_<ver>-abi.txt` ⇒ **任何一次 `--accept` 都会覆盖全仓快照** ⇒ 分批 = 每批一次 minor 提升 + 一次 `--accept` ⇒ **中间态在版本历史里不可见** ⇒ 与⑤的审计性相悖。

**建议（1 批）**：
> **批 1 = 6 个头 / 8 处形参 / 1 次 minor 提升（0.1.0 → 0.2.0）+ 1 次 `abi.py --accept` + 1 次新门禁落地（§6.3 提案 A）。**
> 配套：46 个测试调用点改写（`tests/` 4 个文件：`TestAnalysis` / `TestLayerCtx` / `TestSpectral` / `TestTransient`）· 3 处散文改写 · 桩族（5 个 `Create`）签名同步。

**若因排期必须分批**（每批都需**独立** minor 提升 + `--accept`）：

| 批次 | 头 | 形参 | 调用点 | 批内一致性 |
|---|---|---|---|---|
| 批 1 | `Solver/Analysis.h` | 3 处（#6–8） | 46 | 该头 3 个 `T**` 出参**同批**改完 ⇒ 头内形态一致 |
| 批 2 | `Form/Assembly.h` · `Form/Constraint.h` · `Form/Contact.h` · `Form/Load.h` | 4 处（#1–4） | 0 | 4 头各自只有 1 个 `T**` 出参 ⇒ 头内无不一致 |
| 批 3 | `Material/MaterialModel.h` | 1 处（#5） | 0 | 同上 |

> ⚠ **门禁必须放在最后一步**：新门禁（提案 A）落地时，现状 8 处 `T**` **全部会判红** ⇒ 门禁**必须**在迁移完成（或至少在批 1 之后、且规则已按迁移后状态写定）才落地 ⇒ **否则门禁一落地即红 = 失效门禁**（比没有门禁更危险）。

---

## 6. 门禁影响

### 6.1 现有门禁**看得见**什么（实测）

| 门禁 | 工具 | 对本项的判别力 | 实测依据 |
|---|---|---|---|
| **G5 ABI** | `tools/abi.py` | **看得见形参类型**（含出参形态） | 变异 M1：改 `XfAnalysis**`→`XfAnalysis*` ⇒ **判红**（exit=1），报「- 删除：FN … XfAnalysis** ana);」/「+ 新增：FN … XfAnalysis* ana);」 |
| **G5 ABI** | `tools/abi.py` | **看不见结构体字段类型** | 变异 M2：`XfAnalysisSpec.mesh` 由 `XfMesh` 改 `XfMesh*` ⇒ **判绿**（exit=0）⇒ `FIELD_RE`（`tools/abi.py:34-35`）**只记字段名**（`FL <name>`） |
| **G5-ptr** | `tools/abi_ptr.py` | 覆盖**结构体指针字段**的存在性/序号/指针类别（基线 `docs/ABI/XF_0.1.0-abi-ptr.txt` 179 行） | 工具头注自述「**不记**标量字段的类型/宽度」「**不记**回调 typedef 的签名」 |

**机理（`tools/abi.py:32`）**：`SIG_RE = re.compile(r"^[A-Za-z_][\w \t\*]*\bXf[A-Za-z0-9_]+\s*\([^;{]*\)\s*;", re.M)`
⇒ 抓的是**整条原型文本**（含全部形参类型）⇒ 快照行 `FN <整条原型>` ⇒ **形参类型逐字进快照**。

**推论（事实）**：
- **迁移必然判红** ⇒ 强制走 minor 提升 + 显式评审（这与「缺陷订正零破坏」的口径相悖 ⇒ 见决策点⑤）。
- **迁移完成后，G5 对「维持统一」有牙齿**：任何人把某个 `XfField*` 改回 `XfField**` ⇒ `FN` 行变 ⇒ **判红**。
- ⚠ **但 G5 只测「漂移」，不测「规则」**：若采用**路径丁**（不迁移），现状 8 处 `T**` 天然在基线里 ⇒ G5 **永远绿** ⇒ **没有任何现有门禁能判「这一处形态不对」**。

### 6.2 迁移完成后的**守门**能力（分路径）

| 路径 | 哪道门禁能守住 | 守得住什么 |
|---|---|---|
| 甲/丙 | **G5 `abi.py --check`** | **守得住**：任何出参形态**再变**都会判红（因为基线已统一）⇒ 事实上「统一」本身被 G5 冻结 |
| 甲/丙 | **新门禁（提案 A）** | 守得住「规则本身」：新写/新改的入口若用 `T**` ⇒ 判红（不依赖「与基线比」） |
| 乙 | G5 同上 | 同上 |
| 丁 | **仅新门禁** | G5 判不了（无漂移）⇒ 门禁是**唯一**牙齿 |

### 6.3 新门禁提案（**零白名单**）

> 依裁定 177 的方法论纪律：判据必须以「**被测对象的起点**」为基准，且必须配**反例（变异）**自证有牙齿。

**提案 A · 整数句柄族出参深度门禁（主提案，零白名单）**
- **规则**：扫描全部公共头；**凡出参形参的基类型 ∈ `Core/Entity.h` 的整数句柄族（22 个 `typedef XfHandle`）者，其指针深度必须 = 1**；深度 ≥ 2 ⇒ 判红，打印「符号名 + 头 + 行号 + 当前深度」。
- **零白名单的实现方式**：判据**只**看「基类型是否 ∈ 整数句柄族集合」⇒ **真指针族（`XfArena` 等 9 个不透明结构体）天然不在集合内 ⇒ 自动豁免** ⇒ **无需任何白名单条目**。
- **落地时序**：**必须晚于 §5 的迁移**（否则现状 8 处 `T**` 全部判红 ⇒ 门禁一落地即红）。
- **反例自证**：把 `XfAnalysis_Create` 的 `XfAnalysis* ana` 改回 `XfAnalysis** ana` ⇒ 该门禁**必须红**（与 G5 冗余但判据不同源 ⇒ 互为交叉验证）。
- **建议工具名**：`tools/handle_contract.py`（新门禁）＋ `docs/ABI/XF_0.2.0-handle-contract.txt`（形态快照，**可选**：若用快照，则与 G5 一样只测漂移；**建议直接用规则判定**，不设快照 ⇒ 避免「基线里就带着错形态」的盲点）。

**提案 B · 整数句柄族**入参**深度门禁（**暂不落地**）**
- **规则**：整数句柄族作为入参时，深度必须 = 0（按值）。
- **⚠ 现状会红 63 处**（59 个入口 / 13 个头）⇒ **必须先裁决策点 ⑥** ⇒ 否则门禁一落地即红。
- **建议**：作为**提案登记**（`GATE-HANDLE-INPUT-PARITY`），**不在本项落地**。

**提案 C · 不透明结构体出参形态门禁（**暂不落地**）**
- **规则**：不透明结构体族（9 个 `typedef struct X X;`）的出参，深度必须 = 2（标准 C 惯例）⇒ 现状会红 3 处（`XfEigen_Create` / `XfOrder_Create` / `XfPrecond_Create` 的 `T*` 槽位地址）。
- **⚠ 须先裁决策点 ⑦**；且这三处的改造规模（真实调用点**未实测**）大于本项 ⇒ 门禁须**晚于**该项改造。
- **零白名单**：判据只看「基类型 ∈ 9 个不透明结构体」⇒ 自动豁免整数句柄族与完整结构体族。

**提案 D（可选）·「完整结构体族」出参门禁**
- 规则：`typedef struct X { … } X;`（有公开字段）的出参，深度必须 = 1（调用方自备存储 ⇒ 传 `T*`；`T**` 只在「内核分配」时用）。
- ⚠ **现状会红**：`XfDofPerm_Build`（`T**`）· `XfSolver_AskCtx`（`T**`）等 ⇒ **须先裁** ⇒ **本项不落地**。

### 6.4 门禁小结

- **能守住「出参形态」的是 G5 `abi.py --check`**（实测：改形参类型 ⇒ 判红）——**前提是基线已统一**（路径甲/乙/丙）。
- **现有门禁看不见的**（实测）：① **结构体字段的类型**（M2 判绿）；② **「整数句柄族出参深度」这条规则本身**（无任何门禁强制）；③ **回调 typedef 的签名**（`abi_ptr.py` 自述不记）。
- ⇒ **新门禁提案 A** 是**唯一**能在「不依赖基线」的前提下守住该口径的方案，**零白名单**，但**必须晚于迁移落地**。

---

## 7. 读过的文件清单（**路权外披露**）

### 7.1 路权内（`readScope` 允许，只读）

| 文件 | 读法 |
|---|---|
| `include/XF/Solver/Analysis.h` | **全文** |
| `include/XF/Core/Handle.h` | **全文** |
| `include/XF/Core/Mem.h` | 相关段（`XfArena` 声明 + `XfArena_Create`） |
| `include/XF/Core/Thread.h` | 相关段（`XfPool` / `XfThread` 声明 + `XfPool_Create`） |
| `docs/DEFECTS/D-10-dense-rulings.md` | **裁定 68 段**（按符号名定位，未按行号） |

### 7.2 路权外（**为完成「全仓普查」与第 6 条实测而读；全部只读，未修改**）

- **公共头 63 个全部**（`include/XF/**/*.h`）—— 普查的最小充分集。**重点**：`Core/Entity.h`（22 族唯一登记点）· `Elem/Eval.h`（`XfElemKernel` 无产出入口的自述）· `Linalg/{Eigen,Ordering,Precond,Dense,Sparse,Iter,Oper}.h` · `Form/{Assembly,Constraint,Contact,Load}.h` · `Mesh/{Mesh,Renumber,Repair}.h` · `Post/{Result,Derived}.h` · `Runtime/Session.h` · `IO/{MeshIO,ModelIO,ResultIO,Stream}.h` · `Solver/{Analysis,Coupled,Heat,Transient,Fault,LayerCtx,Convergence}.h` · `Material/MaterialModel.h` · `Field/{Field,Boundary,DofReorder}.h` · `Core/{Field,Diag,Status}.h` · `Comp/Registry.h` · `Math/*` · `Linalg/{Backend,Iter}.h` 等其余头（类型底账扫描）。
- **门禁工具**：`tools/abi.py`（**全文**）· `tools/abi_ptr.py`（头部说明段）。
- **门禁基线**：`docs/ABI/XF_0.1.0-abi.txt`（2541 行，只读统计）· `docs/ABI/XF_0.1.0-abi-ptr.txt`（179 行）。
- **裁定/队列**：`docs/BACKLOG/queue.json`（本任务条目 + `XfSolver_AskFault` 相关在飞项的查重）· `docs/DEFECTS/D-10-dense-rulings.md`（裁定 68 之外的关联裁定 72/73 段落，用于查重）。
- **实现侧（只读取证）**：`src/Solver/Analysis/Analysis.cpp`（`ResolveAnalysis` / `XfAnalysis_AddStep` / `XfAnalysis_AskStep`）· `src/Solver/Convergence/Convergence.cpp`（`XfSolver_AskFault` 的 `void*` 解读与散文）· `src/Linalg/Eigen/Eigen.cpp`（槽位地址写法）· `src/Linalg/Ordering/Ordering.cpp`（`ResolveOrd`）· `src/Linalg/Precond/Precond.cpp`（`ResolvePrecond`）· `src/Linalg/Solve/Solve.cpp`（槽位调用范例与「实测崩」记录）· `src/Form/{Assembly,Constraint,Contact,Load}/Stub.cpp` 与 `src/Material/MaterialModel/Stub.cpp`（桩状态取证）。
- **测试（只读计数）**：`tests/Unit/Solver/{TestAnalysis,TestLayerCtx,TestTransient,TestSpectral}.cpp` · `tests/Unit/Linalg/{TestEigen,TestEigenBlock,TestEigenShift,TestOrdering,TestOrderingOpts,TestSparse,TestEstimateFill,TestSolve,TestIter}.cpp`。

### 7.3 未读

`docs/DEFECTS/evidence/` 下的既有报告（仅列目录，未读内容）· `txt/XF/**` 设计资料 · `docs/BENCH/**`。

---

## 8. 本项的改动声明

- **本项未改任何源文件、头文件、测试、CMake、队列、裁定文档。**
- **未** `git add` / `git commit` / `git push`。
- 唯一写入：**本报告** `docs/DEFECTS/evidence/analysis_handle_contract.md`（唯一交付物）+ **临时脚本/输出**落 `build/`（`.gitignore` 已排除 `build/`，不入版本控制）。
- **ABI 实测全程在 `/tmp/xf_abi_probe` 副本上做**（复制 `include/` + `docs/ABI/` + `tools/abi.py` 后只改副本），测完 `rm -rf` ⇒ 仓库源文件零改动。
- **实测时的仓库状态**（`git status --porcelain`，交付前终检时刻打印）：
  ` M src/Linalg/Precond/Precond.cpp` · ` M src/Solver/Analysis/Analysis.cpp` · ` M src/Solver/SolverInternal.h` ·
  ` M tests/Unit/Linalg/TestPrecondAmg.cpp` · `?? docs/ABI/XF_0.1.0-family-name.txt` ·
  `?? docs/DEFECTS/evidence/family_name_list.md` · `?? src/Solver/Spectral/Spectral.cpp` ·
  `?? tests/Unit/Gate/TestFamilyName.py` · `?? tests/Unit/Solver/TestSpectral.cpp` · `?? tools/family_name.py`
  ⇒ **除本报告 `docs/DEFECTS/evidence/analysis_handle_contract.md`（`??`）外，以上全部**均非本项所为**：
  本项只写 `build/`（gitignored）与本报告。`Precond.cpp` 的 mtime 早于本项开工；`Analysis.cpp` / `SolverInternal.h`
  / `TestPrecondAmg.cpp` / `TestSpectral.cpp` / `Spectral.cpp` / `family_name.*` 等是**其他在飞组员**的并行改动。
  **本项未触碰、未暂存、未提交**这些文件。
- ⚠ **并行开发提示**：本报告的普查快照取自 **2026-10-20 17:45–18:10** 的工作树；
  `src/` 与 `tests/` 侧在期间有他人改动（**`include/` 侧未变** ⇒ §1 / §2 / §6.1 的**公共面**结论不受影响），
  但 §3.1 / §5.1 的**调用点数**会随他人新增测试而变（42 → 46）⇒ **实施前须重跑 `build/callsite_exact.sh` 取当刻值**。

---

## 9. 事实 / 推断分界（速查）

| 结论 | 性质 | 依据 |
|---|---|---|
| 整数句柄族 22 个 / 不透明结构体 9 个 / 公共头 63 个 | **事实** | `build/survey_handles.py` |
| 创建型入口 32 个（`T**` 7 / `T*` 25）；真指针族 9 个（`T**` 6 / `T*` 3） | **事实** | `build/final_table.py`（逐条读 doxygen 判定） |
| 8 处 `T**` 的真实调用点 = 46（`src/` 0 / `tests/` 46） | **事实**（移动靶快照，实施前须重测） | `build/callsite_exact.sh` |
| 改形参类型 ⇒ `abi.py --check` 判红 | **事实** | `build/abi_probe.sh` 变异 M1/M3 |
| 改结构体字段类型 ⇒ 判绿 | **事实** | 变异 M2 |
| D 类槽位地址惯例有「实测崩」记录 | **事实** | `src/Linalg/Solve/Solve.cpp` 注释 |
| 「按可变性分」在本仓退化为「全部单指针」 | **事实 + 推断** | 事实：`typedef XfHandle` 是不可变标量（`Core/Handle.h`）；推断：故无可变性之分 |
| 甲/乙/丙/丁 四路径的代价与风险比较 | **推断**（基于上述事实） | §3 |
| 各决策点的倾向 | **建议**（非裁定） | §4 |
| 路径甲 ⇒ 一次 minor 提升 + 8 行 `FN` 变化 | **推断**（基于 M3 实测外推） | M3 已实测 8 行的等价变更 |
