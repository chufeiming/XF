# GATE-CODENAME-FAMILY —— 全仓普查 + 码名（全名 / 简称）口径方案对比

> **本项性质**：**只出报告**。**未改任何源文件 / 头文件 / 测试 / CMake / 队列 / 裁定文档**；
> **未自行统一改写散文**；**未 `git add` / `commit` / `push`**。
> 全文数字均为**脚本实测**（命令见 §7）；**事实**（§1–§2）与**方案 / 推断**（§3–§5）分节标注。
> **裁定权归负责人** —— 本报告只给对比，不代裁。

- 取证基线：`HEAD = f065aa2`（2026-10-20 17:05:36）+ 工作区。
  ⚠ **取证期间仓内有他人在飞改动**（会话期间 `git status` 观测到的**他 worker** 产物）：
  `include/XF/Solver/Transient.h`（16:55:37 被改）· `src/CMakeLists.txt` · `src/Solver/Analysis/Analysis.cpp` ·
  `src/Solver/SolverInternal.h` · `src/Solver/Transient/Transient.cpp` · `tests/Unit/Solver/TestTransient.cpp` ·
  `docs/DEFECTS/evidence/amg_iso48_anchor.md` · `docs/DEFECTS/evidence/coupled_geom_code.md`
  ⇒ 普查结果**已包含** `Transient.h` 的 17:04 状态（普查输出落盘 17:04:49，晚于其修改时间 16:55:37）；
  **本项对这些文件零改动**（见 §8）。
- 证据脚本全部落 `build/`（已 gitignored，`.gitignore:4`）：`build/census_family.py`（普查主脚本）·
  `build/census_family_out.txt`（普查输出）· `build/probe_resolve.py` · `build/probe_promise.py` ·
  `build/probe_suffix.py` · `build/probe_singletoken.py` · `build/probe_eval.py` · `build/probe_fp.py` ·
  `build/q*.sh`（只读核查）。

---

## 1. 事实：全仓普查（实测数字）

### 1.1 普查口径（可复现）

| 维度 | 口径 |
|---|---|
| 族符号表 | 公共头 `typedef enum XfName { … } XfName;` 的**枚举成员**（**不是** `#define` 状态码） |
| 散文 | **注释**文本（`//` / `///` / `///<` / `/* */` / `/** */`）；代码文本一律不参与 |
| 三形态 | **全名** FULL（`XF_PRECOND_SA_AMG`）/ **简称** SHORT（`SA_AMG` / `NONE` / `JACOBI` / `IC`）/ **连字符** HYPHEN（`SA-AMG`） |
| 简称的构造 | 成员名去掉该枚举成员的**公共前缀**（`XF_PRECOND_` ⇒ 简称 `SA_AMG`） |
| 区域 | `CHANGELOG`（变更记录区）/ `MATRIX_CODE`（失败矩阵码列）/ `MATRIX_DISCIPLINE`（共同纪律段）/ `DOCTAG_*`（`@note`/`@return`/`@param`/…）/ `TABLE` / `PLAIN` / `MEMBER_DECL`（枚举成员声明处行内注） |
| 两级计数 | **RAW**（裸 token，无语境过滤）= 上界；**SYMCTX**（符号语境过滤后）= 保守集 |

**符号语境判据（机械可执行）**：① 含 `_` 或 `-` 的**多词记号** ⇒ **恒为符号语境**（英文散文里不存在这种记号）；
② **单词记号** ⇒ 需证据：在反引号内 / 紧邻符号分隔符（`/ | , ; 、 （ ）` 等，**允许中间隔空白**）/
紧邻另一 ALLCAPS 记号（记号列表并列，**允许中间隔空白**）。

### 1.2 规模

| 项 | 实测 |
|---|---|
| 公共头 | **63** |
| 族（枚举） | **88** |
| 族符号（枚举成员） | **470** |
| 不同简称（tail） | **402** |
| 状态码登记表项（`Core/Status.h` 的 `#define XF_* XF_MAKE_STATUS`） | **59**（门禁 `fm.parse_registry` 口径 = **60**） |

### 1.3 三种形态的出现次数（**事实**）

| 口径 | 合计 | 全名 FULL | 简称 SHORT | 连字符 HYPH | 涉及头数 |
|---|---|---|---|---|---|
| **RAW**（裸 token · 无语境过滤） | **1086** | **103** | **981** | **2** | **60** |
| **SYMCTX**（符号语境过滤后） | **786** | **103** | **681** | **2** | **59** |

简称再分（**关键**）：

- **多词简称**（含 `_`，如 `SA_AMG` / `INT_FORCE` / `NO_CONVERGE`）= RAW **23** / SYMCTX **23**
  ⇒ **英文散文里不存在这种记号 ⇒ 机械上 0 误报面**。
- **单词简称**（如 `NONE` / `JACOBI` / `IC` / `USER` / `SI` / `ABI` / `N` / `T` / `M` / `GP` / `F64` /
  `MILD` / `FATAL`）= RAW **958** / SYMCTX **658**
  ⇒ **与英文散文词不可机械区分**。
- 语境过滤掉的 token 实例 = **286**（**全部**是单词记号）⇒ 这 286 处里含**大量真实族引用**
  （例：`ILUK` / `ILUT` / `DOF` / `MILD`）⇒ **SYMCTX 是保守下界，RAW 是上界**。

连字符变体 **2 处**，**全部是 `SA-AMG`**（`include/XF/Linalg/Precond.h`）⇒ **实测印证**裁定 177 的判断：
连字符形式是**算法名**、不是符号引用。

### 1.4 分布：哪些头（SYMCTX 口径；头名 + 符号名为主，行号为辅）

| 头 | FULL | SHORT | HYPH | | 头 | FULL | SHORT | HYPH |
|---|---|---|---|---|---|---|---|---|
| `Linalg/Precond.h` | 8 | **73** | **2** | | `Linalg/Dense.h` | 2 | 37 | 0 |
| `Linalg/Ordering.h` | 6 | 30 | 0 | | `Linalg/Backend.h` | 4 | 24 | 0 |
| `Linalg/Iter.h` | 7 | 30 | 0 | | `Linalg/Eigen.h` | **24** | 9 | 0 |
| `Linalg/Oper.h` | 2 | 13 | 0 | | `Linalg/Sparse.h` | 7 | 12 | 0 |
| `Elem/Eval.h` | 0 | **28** | 0 | | `Mesh/Quality.h` | 6 | 22 | 0 |
| `Math/Value.h` | 1 | 22 | 0 | | `Mesh/Renumber.h` | 5 | 21 | 0 |
| `Solver/Fluid.h` | 0 | 21 | 0 | | `Solver/Transient.h` | 9 | 21 | 0 |
| `Form/Load.h` | 0 | 20 | 0 | | `Solver/Heat.h` | 0 | 15 | 0 |
| `Form/Contact.h` | 0 | 18 | 0 | | `Solver/Explicit.h` | 0 | 15 | 0 |
| `IO/ResultIO.h` | 0 | 17 | 0 | | `Solver/Fatigue.h` | 0 | 14 | 0 |
| `Form/Constraint.h` | 0 | 16 | 0 | | `Material/MaterialModel.h` | 0 | 14 | 0 |
| `IO/MeshIO.h` | 1 | 14 | 0 | | `Material/Viscoelastic.h` | 0 | 11 | 0 |
| `Field/DofReorder.h` | 1 | 10 | 0 | | `Material/Hyperelastic.h` | 0 | 10 | 0 |
| `Material/Plasticity.h` | 0 | 10 | 0 | | `Material/Damage.h` | 0 | 9 | 0 |
| `Math/Tensor.h` | 0 | 8 | 0 | | `Core/Status.h` | 2 | 11 | 0 |
| `Mesh/Mesh.h` | 0 | 6 | 0 | | `Field/Field.h` | 0 | 5 | 0 |
| `Solver/Analysis.h` | 5 | 6 | 0 | | `IO/ModelIO.h` / `IO/Stream.h` / `Post/Derived.h` / `Post/Result.h` / `Solver/Optimization.h` / `Solver/Spectral.h` / `XF.h` | 0/1 | 5 ×6 / 5 | 0 |
| `Solver/Convergence.h` | 7 | 5 | 0 | | `Mesh/Symmetry.h` | 3 | 5 | 0 |
| `Elem/ElemKernel.h` | 0 | 6 | 0 | | `Comp/Registry.h` | 0 | 4 | 0 |
| `Field/Boundary.h` | 0 | 3 | 0 | | `Math/Predicate.h` | 0 | 3 | 0 |
| `Form/Assembly.h` | 0 | 2 | 0 | | `Mesh/Topology.h` / `Runtime/Session.h` / `Solver/LayerCtx.h` | 0 | 2 ×3 | 0 |
| `Core/Mem.h` / `Core/Thread.h` / `Math/Quadrature.h` / `Mesh/Repair.h` / `Mesh/Sew.h` / `Runtime/Domain.h` / `Solver/Coupled.h` / `Solver/Fault.h` / `Solver/Nonlinear.h` | 0/1 | 1/1/2/2/2/3/3/3/3 | 0 | | | | | |

**区域分布（SYMCTX）**：`PLAIN` 277 · `DOCTAG_RETURN` 99 · `DOCTAG_PARAM` 97 · `CHANGELOG` 90 ·
`DOCTAG_NOTE` 74 · `MATRIX_DISCIPLINE` 44 · `MEMBER_DECL` 34 · `DOCTAG_RETVAL` 28 · `DOCTAG_WARNING` 21 ·
`DOCTAG_BRIEF` 13 · `MATRIX_CODE` 9。

### 1.5 简称的三个硬事实（**事实**，全部实测）

#### (a) 简称**不足以确定所指族** —— 30 / 402 个 tail 被 ≥2 个族共享

| tail | 共享族数 | tail | 共享族数 |
|---|---|---|---|
| `NONE` | **23** | `AUTO` `CONSTRAINT` `CRACK` `F32` `F64` `FATAL` `GENERAL` `GP` `MATERIAL` `MIRROR` `MIXED` `NODE` `PENALTY` `POST` `PRECOND` `SHAPE` `SKEW` `SLIP` `STEP` `STIFF` `STRESS` `THERMAL` `WELD` | 各 2 |
| `USER` | **15** | `COUNT` `ENERGY` `MASS` `MODAL` | 各 3 |
| `ARCLEN` | 2 | | |

⇒ 例：`NONE` 同时属于 `XF_PRECOND_NONE` / `XF_SEV_NONE` / `XF_CONV_F_NONE` / `XF_ACT_NONE` / `XF_EIGEN_NONE` /
`XF_FALLBACK_NONE` / `XF_CMODE_NONE` / `XF_MEAN_NONE` / `XF_PHASE_NONE` / `XF_DAMP_NONE` / `XF_THICK_NONE` /
`XF_TIME_NONE` / `XF_ITER_FALLBACK_NONE` / `XF_SURRO_NONE` / `XF_RENUM_NONE` / `XF_SYMM_NONE` / `XF_SYMCHK_NONE` /
`XF_SEW_BREAK_NONE` / `XF_REPAIR_ACT_NONE` / `XF_REPAIR_STEP_NONE` / `XF_AVE_NONE` / `XF_HARD_NONE` /
`XF_INTERP_NONE`（共 23）。

#### (b) 两张表在**短名层面确有交集** —— 8 个族尾是某个状态码的**唯一后缀**

| 族尾 | 会被 `resolve_code` 解析成 | 族尾 | 会被解析成 |
|---|---|---|---|
| `PARAM` | `XF_BAD_PARAM` | `SHAPE` | `XF_LINALG_SHAPE` |
| `YIELD` | `XF_MATL_YIELD` | `SNAPBACK` | `XF_SOLVER_SNAPBACK` |
| `PENETRATION` | `XF_CONTACT_PENETRATION` | `DUPLICATE` | `XF_MESH_DUPLICATE` |
| `NON_MANIFOLD` | `XF_MESH_NON_MANIFOLD` | `ORIENTATION` | `XF_MESH_BAD_ORIENTATION` |

（口径 = 族尾是否等于某个状态码去 `XF_<段>_` 后的末段。若按「状态码去 `XF_` 前缀」的口径，碰撞 = **0** 个。）

**实测跨表误归属**：`NO_CONVERGE` 既是族 `XfFallbackReason` 的成员尾（`XF_FALLBACK_NO_CONVERGE`），
又是状态码短名；散文里 **5 处命中（`Linalg/Iter.h` / `Linalg/Precond.h` / `Linalg/Sparse.h` ×3）逐条核读后
全部是状态码语义**（`Sparse.h:210` 甚至明写 `` `NO_CONVERGE` → `XF_LINALG_NO_CONVERGE` ``）
⇒ **纯按 tail 归族的机械普查在这 5 处必然误判**。

#### (c) 可证误报 = **272 处**（**模式化机械核验** + 4 处逐条核读）

核验脚本 `build/probe_fp.py`（把「非族引用」写成可复现的上下文模式，逐条比对）：

| 记号 | SYMCTX 命中 | 判定为**非族引用** | 判定为**真族引用** | 未归类 |
|---|---|---|---|---|
| `SI` | 141 | **141**（国际单位制："SI kg/m³" / "（SI，米）" / "恒为 SI" / "相对 SI 的比"） | 0 | 4（逐条核读 ⇒ 全为非族引用） |
| `ABI` | 94 | **94**（"ABI 快照 / ABI 中性 / ABI 对账 / ABI 版本 / 属 ABI / C ABI"） | 0 | 0 |
| `N` | 43 | **30**（"SI N"（牛顿）/ "S-N" / "ε-N" / "O(N)" / "N 次" / "N = 2×10⁷"） | **13**（全在 `Linalg/Dense.h` ⇒ `XF_DENSE_TRANS_N` 真引用） | 0 |
| `T` | 18 | **4**（"系数矩阵 T" / "LDL^T"） | **14**（全在 `Linalg/Dense.h` ⇒ `XF_DENSE_TRANS_T` 真引用） | 0 |
| `GP` | 5 | **3**（"GP 数"（高斯点数）） | **2**（全在 `Field/Field.h` ⇒ `XF_LOC_GP` 真引用） | 0 |
| **合计** | 301 | **272** | **29** | **4** |

⇒ **272 / 681 = 39.9%** 的 SYMCTX 简称命中已被**机械证明不是族引用**；
**剩余 681 − 272 − 29 = 380 处**（含 5 处跨表误归属）**未能机械判定**。

### 1.6 与现有门禁 `tools/prose_matrix_check.py` 的实测对照

**基线（实测 `python3 tools/prose_matrix_check.py`）**：扫描 63 公共头（**42** 个含失败矩阵块）/
对账 **281** 个入口 / 状态码登记表 **60** 码 ⇒ **PM001 0 · PM002 12 · PM003 1 · PM004 312**。

| 门禁口径 | 实测行为 |
|---|---|
| 散文侧 token 正则 `CODE_TOKEN_RE` = `\b(?:XF_[A-Z0-9_]+\|[A-Z][A-Z0-9_]*(?:_[A-Z0-9]+)+)\b` | 只认**全名**与**含下划线**的短名 ⇒ **单词族简称（`NONE`/`JACOBI`/`IC`/`USER`/`SI`/`ABI`/`N`/`T`/`M`/`GP`/`F64`/`MILD`/`FATAL`/`SHAPE`/`PARAM`/…）对现有门禁完全失明** |
| 多词族简称（`SA_AMG`/`HM_AMG`/`INT_FORCE`/`GAUSS_OUT`/`NODAL_OUT`/`LANCZOS_SYM`/`NO_CONVERGE`/`TERM_MININC`/`TERM_TOLERANCE`） | **可见**；但 `resolve_code` 的 `known` 只是**状态码面 60 码** ⇒ 实测对它们**一律返回 `dangling`** ⇒ **不会**变成假的状态码承诺（**当前是安全的**） |
| 若把散文侧 token 口径放宽到单词记号 | ⚠ **立刻产生假 PM001**：`Elem/Eval.h` 的 `XfElem_Resolve` 的 `@return`（`SHAPE/STIFF/INT_FORCE` 之内）里 `SHAPE` ⇒ 被后缀匹配解析成状态码 `XF_LINALG_SHAPE` ⇒ 该入口矩阵行只列 `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED` ⇒ **1 处假 PM001**（探针 `build/probe_eval.py` 实测） |
| 若把**族符号**并入 `known` 码集 | ⚠ 实测 **5 处**族符号会进入「状态码承诺集」：`Linalg/Precond.h:286/294/334/404`（`SA_AMG`/`HM_AMG`）+ `Linalg/Eigen.h:236`（`XF_EIGEN_LANCZOS_SYM`）⇒ 假 PM001（探针 `build/probe_promise.py`） |

⇒ **结论（事实）**：现有门禁对族简称**当前是免疫的**，但这种免疫**依赖「`known` 只含状态码面」这一条**；
任何「把族符号并进 `known`」或「把 token 口径放宽到单词」的动作**都会立即产生假 PM001**（PM001 是
**唯一判红项**，裁定 162 ⑤ ⇒ 假红直接破门禁）。

---

## 2. 事实：同头并存清单

### 2.1 A 类 —— **代码用全名（枚举声明）+ 同头散文用简称** = **19 头**（裁定 177 点名的 `Precond.h` 型）

| 头 | 族符号（枚举 · 声明行） | 同头散文里的简称（出现行） |
|---|---|---|
| `Core/Status.h` | `XF_SEV_FATAL`（`XfSeverity` · L67） | `FATAL`(128) |
| `Core/Status.h` | `XF_SEV_MILD`（`XfSeverity` · L65） | `MILD`(143/232/242/246/247/251) |
| `Elem/Eval.h` | `XF_EVAL_ITEM_{SHAPE,STIFF,INT_FORCE,MASS,DAMPING,TRANSPORT,HOURGLASS,LOCKING,MIDSURF,GAUSS_OUT,NODAL_OUT}`（L109–120） | `SHAPE`(202) `STIFF`(202/231) `INT_FORCE`(158/202/231) `MASS`(231) `DAMPING`(231) `TRANSPORT`(231) `HOURGLASS`(231) `LOCKING`(232) `MIDSURF`(232) `GAUSS_OUT`(182/191) `NODAL_OUT`(182/192) |
| `Field/Field.h` | `XF_LOC_NODE`(L81) `XF_LOC_CENT`(L82) `XF_LOC_GP`(L83) | `NODE`(17) `CENT`(20) `GP`(18/24) |
| `Form/Constraint.h` | `XF_CON_SPC`(L67) `XF_CON_DPC`(L68) `XF_RBE1`(L77) | `SPC`(6/20) `DPC`(6) `RBE1`(71/146) |
| `IO/ModelIO.h` | `XF_MODELIO_JSON`（L65） | `JSON`(65) |
| `IO/ResultIO.h` | `XF_RESIO_VTK`(L60) `XF_RESIO_XCR`(L59) `XF_RESIO_HDF5`(L61) | `VTK`(5/11/12/60) `XCR`(5/11/99) `HDF5`(11/12/61) |
| `Linalg/Backend.h` | `XF_FALLBACK_ABI`（L112） | `ABI`(71/94/138/151/166/177/188/211/225/227/238/286/294) |
| `Linalg/Dense.h` | `XF_DENSE_TRANS_N`(L128) `XF_DENSE_TRANS_T`(L129) | `N`(72/205/209/212/214/218/220/254/281/284/303/308/326) `T`(72/205/210/212/214/218/220/222/254/281/284/303/308/326) |
| `Linalg/Iter.h` | `XF_ITER_FALLBACK_NONE`（L90） | `NONE`(21) |
| `Linalg/Ordering.h` | `XF_ORDER_NDS`（L102） | `NDS`(116/117/120/123/173) |
| `Linalg/Precond.h` | `XF_PRECOND_{NONE,JACOBI,ILU0,ILUK,ILUT,ILUB,IC,SA_AMG,HM_AMG}`（L188–196） | `NONE`(105/180/186/294/333) `JACOBI`(105/180/186/294/333/413) `ILU0`(103/171/176/291/340/407/412) `ILUK`(103/171/177/291/340/407/413) `ILUT`(103/171/177/192/291/337/340/407/412/413/425) `ILUB`(286/404) `IC`(6/105/107/108/180/181/186/294/328/332/343/413) `SA_AMG`(105/167/180/186/289/294/334) `HM_AMG`(286/404) |
| `Material/Plasticity.h` | `XF_YIELD_J2`（L56） | `J2`(11) |
| `Mesh/Mesh.h` | `XF_UNIT_SI`（L92） | `SI`(34/168) |
| `Mesh/Quality.h` | `XF_QG_{Q0,Q1,Q2}`（L77–79） | `Q0`(40/88/91/162) `Q1`(89/92) `Q2`(93) |
| `Mesh/Renumber.h` | `XF_ORDER_{AMD,COLAMD,ND,RCM}`（L62–65） | `AMD`(6/12/66/150) `COLAMD`(6/12/150) `ND`(6/12) `RCM`(6/85) |
| `Solver/Convergence.h` | `XF_CMODE_NONE`（L137） | `NONE`(70) |
| `Solver/Fatigue.h` | `XF_FAT_TMF`（L68） | `TMF`(6) |
| `Solver/Fluid.h` | `XF_PC_SIMPLE`(L69) `XF_PC_SIMPLEC`(L70) `XF_PC_PISO`(L71) `XF_TURB_LES`(L82) | `SIMPLE`(6/13/69) `SIMPLEC`(6/70/164) `PISO`(6/16/71/132) `LES`(21) |
| `Solver/Heat.h` | `XF_HEAT_CN`（L59） | `CN`(11/31) |

### 2.2 B 类 —— **散文内部**同一族同时出现全名与简称 = **10 头**（比 A 类更尖锐：同一段散文里两种写法）

| 头 | 族符号 | 散文全名行 / 散文简称行 |
|---|---|---|
| `IO/MeshIO.h` | `XF_MESHIO_XCM` | 全名 130 / 简称 5, 130 |
| `Linalg/Eigen.h` | `XF_EIGEN_LANCZOS_SYM` | 全名 236, 393 / 简称 55, 236, 393 |
| `Linalg/Eigen.h` | `XF_EIGEN_LOBPCG` | 全名 70, 86, 232, 391 / 简称 70, 86, 158, 232, 391 |
| `Linalg/Ordering.h` | `XF_ORDER_METIS` | 全名 153, 175, 275, 318 / 简称 31, 58, 153, 175, 275, 318 |
| `Linalg/Precond.h` | `XF_PRECOND_USER` | 全名 268, 438, 460 / 简称 268, 438, 460, 492 |
| `Math/Value.h` | `XF_DIAG_NOTE` | 全名 53 / 简称 53, 148 |
| `Mesh/Quality.h` | `XF_QG_Q3` | 全名 233 / 简称 75, 90, 96, 143, 163, 202, 233 |
| `Mesh/Quality.h` | `XF_QG_Q4` | 全名 261 / 简称 40, 75, 143, 202, 233, 261 |
| `Mesh/Renumber.h` | `XF_ORDER_AUTO` | 全名 106 / 简称 59, 91, 106 |
| `Mesh/Renumber.h` | `XF_RENUM_DOF` | 全名 82, 122 / 简称 6, 82, 93, 122, 123, 192, 206 |
| `Mesh/Symmetry.h` | `XF_SYMM_PARITY_UNVERIFIED` | 全名 28, 38 / 简称 28, 38, 167 |
| `Solver/Convergence.h` | `XF_ACT_NONE` | 全名 71, 225 / 简称 70, 71, 225 |
| `Solver/Convergence.h` | `XF_CONV_F_NONE` | 全名 70, 224, 248 / 简称 70, 224, 248 |

> ⚠ **A 类清单里有一半是「词法并存、语义不并存」**：如 `ABI`(94 处) / `SI`(141 处) / `N` / `T` / `GP` 的散文用法
> **不是族引用**（§1.5c）⇒ 「同头并存」这一现象**必须逐条判读，不能机械收编**。

---

## 3. 口径方案对比（4 条互斥方案 · **只给对比，不替负责人选**）

### 方案甲：散文里**族名一律全名**（把族名纳入裁定 173 的全名化口径）

| 维度 | 内容 |
|---|---|
| **规则表述** | 公共头散文里凡引用族成员，一律写全名（`XF_PRECOND_SA_AMG`）；族清单亦然；变更记录区按裁定 173④ **不改**。 |
| **影响面（实测）** | 待改写候选 = SYMCTX 简称 **681** 处（RAW **981** 处），落在 **59** 头；**其中 272 处已证不可改**（量纲 / ABI 术语 / 矩阵记号）+ **5 处属状态码域** ⇒ 真正待逐条判读 **404** 处；机械可证的族引用仅 **18** 处（多词简称 23 − `NO_CONVERGE` 5）。**改动面 = 404 处分散在 59 个头上**（平均每头 ≈ 7 处，最高的 `Linalg/Precond.h` 73 处）。 |
| **误报风险** | 对**真实**族引用零误报；但**改写过程**误报风险高：272 处不可改的词若被批量正则替换会直接改坏散文（"SI kg/m³" → "XF_UNIT_SI kg/m³"）⇒ **必须逐条人工判读，不可批量替换**。另：全名普遍更长（`XF_PRECOND_SA_AMG` 17 字符 vs `SA_AMG` 6）⇒ 需复核 100 列行宽（`tools/lint.py` L003）。 |
| **与既有制度相容性** | 与裁定 173③「当前契约散文全名化」方向一致；与 61④（变更记录不改）一致，须显式豁免；与 `prose_matrix_check` 无冲突（族名不进 `known` 即不被判码）；但会**推翻裁定 177 的「不扩展到枚举成员」**，等于改写已生效的裁定。 |
| **可验证判据** | 机械可判：公共头散文（变更记录区除外）不得出现任何族成员的 tail。**但需要一张「非族引用」例外表**（`SI`/`ABI`/`N`/`T`/`GP`/`NOTE`/…），否则必然误红 ⇒ 例外表本身就是白名单风险源。 |

### 方案乙：**分场景简称**（清单内允许简称，表外 / 单成员指称写全名）

| 维度 | 内容 |
|---|---|
| **规则表述** | 见 §5 的 R1–R4（**全部机械可判**）。一句话：**族清单内允许简称（清单内须有全名锚）；清单外的单成员指称写全名。** |
| **影响面（实测）** | **R2**（多词简称 + 非清单 ⇒ 必写全名）= **10 处**（`Elem/Eval.h` / `Linalg/Eigen.h` / `Linalg/Iter.h` / `Linalg/Precond.h` / `Linalg/Sparse.h`）；**R3**（单词简称 + 非清单）= **556 处 / 58 头**，**只提示不判红**；清单语境 **137 处**保留简称。⇒ **散文实际改动面 ≈ 10 处 + 若干「加全名锚」**。 |
| **误报风险** | **R2 零误报**（多词记号在英文散文里不存在 ⇒ 判定不含歧义）；**R3 不可判红**（若判红，至少 272 处可证误报会变红）⇒ R3 必须**只报不判红**。 |
| **与既有制度相容性** | 与裁定 173 的分场景思路同构；**不触碰 `prose_matrix_check`** ⇒ **零回归风险**；与裁定 177「登记 ≠ 豁免」兼容（不一致处逐条登记）。 |
| **可验证判据** | §5 的 R1–R4 **全部机械可判**，无需例外表即可判 R2；R3 需例外表或只报。 |

### 方案丙：**新增独立门禁，只提示不判红**（散文零改动）

| 维度 | 内容 |
|---|---|
| **规则表述** | 新增独立工具（码集 = **族符号表**，与状态码登记表**完全隔离**），逐头打印不一致处 + 归类统计，**不判红**；逐头登记欠账。 |
| **影响面（实测）** | 散文改动 **0**；门禁输出 = 与 §1 同一份清单（RAW 981 / SYMCTX 681 / 清单 137 / A 类 19 头 / B 类 10 头）。 |
| **误报风险** | **零**（不改散文 ⇒ 不产生假绿/假红）；但**台账噪声大**：681 条打印若无归类与消零条件，等同没管。 |
| **与既有制度相容性** | 与裁定 177「本轮不扩大改动面」一致；与 `prose_matrix_check` **零耦合**（不同码集、不同解析语义）⇒ **零回归风险**；符合「登记 ≠ 豁免」。 |
| **可验证判据** | 门禁输出须与 `build/census_family.py` 口径**逐项对拍**（可交叉验证）。 |

### 方案丁：**不设口径，只登记**（族名问题永久挂起）

| 维度 | 内容 |
|---|---|
| **规则表述** | 族名不设散文口径；`GATE-CODENAME-FAMILY` 保持登记状态，只在台账记录本报告数字与清单。 |
| **影响面（实测）** | 散文改动 **0**；门禁改动 **0**。 |
| **误报风险** | **零**。 |
| **与既有制度相容性** | 与裁定 177 前半句（族名不是码名）完全一致 ⇒ 零新增风险；**但与裁定 177 后半句有张力** —— 裁定 177 明写「同头两种写法并存**确属一致性缺口**，且全仓 42 头的口径需一致」⇒ **纯登记不满足该句**。 |
| **可验证判据** | 无。 |

### 方案对比速览

| | 散文改动面 | 误报风险 | 回归风险 | 与裁定 177 的关系 | 可机械验证 |
|---|---|---|---|---|---|
| 甲（全名化） | **404 处 / 59 头** | 改写过程高（272 处不可改） | 低 | **推翻**「不扩展到枚举成员」 | 需例外表 |
| 乙（分场景） | **≈10 处** + 加锚 | R2 零 / R3 不可判红 | **零** | **补全**（同向） | **全部机械可判** |
| 丙（只提示门禁） | **0** | 零 | **零** | **维持** | 门禁输出可对拍 |
| 丁（只登记） | **0** | 零 | 零 | 前半句吻合 / 后半句**不满足** | 无 |

---

## 4. 必须先裁的决策点（**6 条**，逐条给两种以上读法 / 各自后果 / 倾向及理由）

### ① 简称是否算「错」？

- **读法 A（算错）**：散文写族简称即不一致 ⇒ 须改全名。
  **后果**：需逐条判读并改写 **404 处 / 59 头**；须新建「非族引用」例外表（否则 272 处变红）。
- **读法 B（不算错）**：族简称是「族名」的自然写法，与状态码不是一回事。
  **后果**：缺口只剩「同头并存」的 19（A）+ 10（B）个头。
- **倾向：读法 B + 局部收敛**。理由：① 裁定 177 已裁「族名不是码名」；② 族名在散文里本就承担「给读者看的族标签」角色（`NONE / JACOBI / IC / SA_AMG` 是**列举一族**）；③ **简称歧义实测 30 个 tail 被多族共享（`NONE` ×23）⇒ 简称不足以确定所指族** ⇒ 硬性要求全名 = 要求散文放弃「列举一族」的能力。
  **但 B ≠「同头并存不算缺口」**：同一头里既有全名又有简称，读者确实会困惑 ⇒ 倾向 **B + 「清单内至少一个全名锚」**。

### ② 表内 vs 表外的散文是否同口径？

- **读法 A（同口径）**：表内表外一律全名。
  **后果**：清单语境 **137 处**（含 11 处多词）全部要改；族清单在表内会显著变宽 ⇒ 可能触碰裁定 169①「表内自洽」与裁定 177 定案的**字符下标列位坐标系** ⇒ 须重测 42 块几何（高风险面）。
- **读法 B（分场景）**：清单 / 表内允许简称，表外单成员指称写全名。
  **后果**：表**不动**；只处理 10 处非清单多词。
- **倾向：读法 B，且表内不动**。理由：列位坐标系已由裁定 177 定案并成为独立风险面；本项无必要把族名争议引进表内几何。

### ③ 若设门禁：**新增独立门禁** vs **并入 `prose_matrix_check`**？

- **读法 A（独立门禁）**。
- **读法 B（并入）**。
- **B 的实测回归风险（两条，均已复现）**：
  ① 散文侧 token 口径放宽到单词记号 ⇒ `Elem/Eval.h` 的 `XfElem_Resolve.@return` 里的 `SHAPE` 被后缀匹配解析成状态码 `XF_LINALG_SHAPE` ⇒ 该入口矩阵行未列 ⇒ **立刻 1 处假 PM001**（`build/probe_eval.py`）。
  ② 把族符号并入 `known` 码集 ⇒ `SA_AMG`/`HM_AMG`/`XF_EIGEN_LANCZOS_SYM` 进入**状态码承诺集** ⇒ **5 处**假 PM001（`build/probe_promise.py`）。
  ⇒ PM001 是**唯一判红项**（裁定 162 ⑤）⇒ 假红直接破门禁。
- **倾向：读法 A（新增独立门禁）**。理由：族符号表与状态码登记表是**两张表**（裁定 177），解析语义不同（族是「前缀 + 词」，码是「段 + 码」）；共用 `known`/`resolve_code` 必然把两表混算。

### ④ 登记 ≠ 豁免：若某些头暂不统一，登记行怎么写才不变成白名单？

- **读法 A（按头登记「本头暂不统一」）**：一旦登记 = 该头永久豁免（无期限）⇒ **白名单化**。
- **读法 B（按「记号 + 上下文」登记，并带消零条件 + 计数 + 期限）**。
- **后果**：B 需要一张带「为什么现在不是缺陷」与「什么时候必须消零」的表；A 不需要维护，但永久欠账。
- **倾向：读法 B**，并直接借用仓库既有范式 `tools/failmatrix.py` 的 `ALIASES`（其头注已写明：登记项**每次运行照常打印**、汇总里**单列计数**、`--strict` **一并判红**、**删掉本表中的一行 ⇒ 该短名立即变回悬空码（判红）**）⇒ **登记不是白名单，是可消零的欠账**。

### ⑤ `Core/Status.h` 里的枚举算不算「族符号表」？

- **事实**：`Core/Status.h` **同时**是状态码登记表（59 个 `#define XF_*` 码）与 2 个枚举的宿主（`XfSeverity` 等）⇒ 按「一切枚举成员都是族符号」的机械口径，族表 = 88 族。
- **读法 A（算）**：⇒ `MILD`(110) / `FATAL`(7) / `SERIOUS`(6) / `NONE`(7) 这些**严重度等级**被纳入族口径 ⇒ 全名化会把 110 处 "（MILD）" 改成 "（XF_SEV_MILD）" ⇒ 措辞显著变重。
- **读法 B（不算）**：状态码登记表是「码表」，其内的枚举是**码的严重度分级** ⇒ 仍属码域 ⇒ 族表 = 86 族。
- **倾向：读法 B**。理由：① 裁定 177 已把 `Core/Status.h` 明确划为「状态码登记表」；② `XfSeverity` 的值是**状态码的严重度**，语义上属码域；③ 这 110 处 "（MILD）" 是**刻意的散文措辞**（"（MILD，可换名重试）"），不是不一致。

### ⑥ 两张表在短名层面撞名（8 个族尾）怎么处理？

- **事实**：§1.5b 的 8 个族尾会被 `resolve_code` 解析成唯一状态码；`NO_CONVERGE` 的 **5 处**散文命中**全部**是状态码语义。
- **读法 A（族口径只看「本头声明了哪个族」）** ⇒ `NO_CONVERGE` 在 `Sparse.h`/`Iter.h`/`Precond.h` 会被当族简称误判（**5 处**）。
- **读法 B（族口径显式排除「同时是状态码短名」的记号）**。
- **后果**：B 需维护一张「族尾 ∩ 状态码末段」表（实测 **8** 个）；不维护则必然假阳。
- **倾向：读法 B**。理由：两张表在短名层面确有交集，机械门禁**必须显式排除**，否则假阳不可避免。

---

## 5. 若采信「分场景简称」：**可机械执行的规则** + 真实例子

### 5.1 规则（R1–R4，全部机械可判）

| 规则 | 表述 | 机械判据 |
|---|---|---|
| **R1** | **族清单语境** ⇒ 允许简称，**但清单内至少一个成员写全名（锚）** | 「相邻两个族记号之间只隔『空白 + 可选反引号 + **一个**分隔符（`/` `、` `,` `，` `;` `；`）+ 可选反引号 + 空白』」⇒ 二者同属一个族清单；清单内**出现 ≥1 个全名** ⇒ 清单合规。 |
| **R2** | **非清单语境 + 多词记号**（含 `_` 或 `-`）⇒ **必须写全名** | 记号含 `_`/`-` 且不满足 R1 ⇒ 判红。**多词记号在英文散文里不存在 ⇒ 判定不含歧义 ⇒ 零误报**。 |
| **R3** | **非清单语境 + 单词记号** ⇒ **只提示，不判红** | 单词记号与英文散文词不可机械区分 ⇒ 只能打印；判红必误报（≥272 处可证误报）。 |
| **R4** | **连字符变体 / 变更记录区 / 非族引用** ⇒ **不改** | ① 连字符变体若不在族符号表内 ⇒ 是**算法名**不是符号引用（`SA-AMG` vs 族表里的 `SA_AMG`）；② 变更记录区 = 注释块内 `变更:` 标记之后的行，或含 `YYYY-MM-DD revN` 的行及其后（裁定 173④）；③ 非族引用 = 记号不属于任何族符号表。 |

**额外辅助判据（用于 R3 的人工判读提效）**：**「本头是否声明该族」** —— 若该头未声明该记号所属的族，则该记号在本头**不是**族引用（可机械排除）。⚠ 该判据**不完美**：`Mesh/Mesh.h` 声明了 `XfUnitSet`（`XF_UNIT_SI`），而其 L34/L168 的 "SI 基本单位 / （SI，米）" 仍是量纲用法 ⇒ 仍需人工判读（实测 2 处）。

### 5.2 真实例子（逐条演示，**均为当前仓库原文**）

| # | 位置（符号名为主 · 行号为辅） | 原文 | 判定 | 依据 |
|---|---|---|---|---|
| 1 | `Linalg/Precond.h` · `XF_PRECOND_NONE` 族清单 | "（NONE / JACOBI / IC / SA_AMG），**不是**调容差。" | **R1 清单语境 ⇒ 允许简称**，但清单内**无全名锚** ⇒ 需加锚（如 `XF_PRECOND_NONE / JACOBI / IC / SA_AMG`） | 相邻族记号斜杠分隔；清单内 0 个全名 |
| 2 | `Linalg/Precond.h` · 合法族清单 | "· 对称问题上合法的族：**NONE / JACOBI / IC / SA_AMG**。" | **R1**，同上（需加锚） | 同上 |
| 3 | `Elem/Eval.h` · `XF_EVAL_ITEM_INT_FORCE` | "已解析；resolved 含 INT_FORCE 时恒非 NULL" | **R2 ⇒ 必须写全名 `XF_EVAL_ITEM_INT_FORCE`**（**可判红**） | 多词记号 + 非清单语境（实测 `清单=N`） |
| 4 | `Linalg/Precond.h` · `XF_LINALG_PRECOND_APPLIC` 的行内注 | "预条件器不适用：算法前提不满足（如 SA-AMG 用于非对称矩阵）" | **R4 ⇒ 不改**（`SA-AMG` 是**算法名**，不在族符号表内 ⇒ 族表里是 `SA_AMG`） | 连字符变体不在族表 ⇒ 非符号引用；与裁定 177 判断一致（实测全仓连字符变体仅 2 处，均为 `SA-AMG`） |
| 5 | `Linalg/Dense.h` · `XF_DENSE_TRANS_N` / `_T` | "@param[in] trans A 的转置标志（`N` ⇒ 用 A；`T` ⇒ 用 Aᵀ）" | **R3**（单词记号 + 非清单）⇒ 语义上是真引用，但 `N`/`T` 与 "SI N"（牛顿）**不可机械区分** ⇒ **只提示，不判红** | 单词记号（实测 `清单=N`）；同头另有 30 处 "SI N" 等用法 |
| 6 | `Form/Constraint.h` · 系数矩阵 `T` | "一般线性多点头约束 `T·u = c`（**T 稀疏**）" | **R4 ⇒ 不改**（该头**不声明** `XfDenseTrans` ⇒ `T` 非本头族成员） | 「本头是否声明该族」辅助判据；⚠ 同形记号在同仓的 `Linalg/Dense.h` 里**是**真引用 ⇒ token 级门禁**必然**误伤 |
| 7 | `Solver/Analysis.h` · `XF_STEP_TERM_MAXCUTBACK` 族清单 | "@note `XF_STEP_TERM_MAXCUTBACK` / `TERM_MININC` / `TERM_TOLERANCE` 都是" | **R1 ⇒ 合规，不改**（清单内**已有全名锚** `XF_STEP_TERM_MAXCUTBACK`） | 「清单内至少一个全名锚」规则的价值：同一条散文**已自洽**（实测 `清单=Y`，`TERM_MININC`/`TERM_TOLERANCE` 各命中 1 处） |
| 8 | `Elem/Eval.h` · `XfEvalItem` 族清单 | "**矩阵类项（STIFF/INT_FORCE/MASS/DAMPING/TRANSPORT/HOURGLASS/LOCKING/MIDSURF）**" | **R1 ⇒ 允许简称**（清单语境，8 个成员斜杠分隔） | 相邻族记号斜杠分隔（实测 8 处均 `清单=Y`） |

> 例 1/2 与例 7 的对照说明「**清单内至少一个全名锚**」这条子规则的实际作用：**同一个族清单，只因为清单里有没有一个全名，结论就从「需改」变成「合规」** —— 这正是方案乙把改动面压到 10 处的机制来源。
> 例 5 与例 6 的对照说明 **token 级门禁不可能正确**：`N`/`T` 在两个头里语义完全不同，而它们在词法上同形。

---

## 6. 本普查自身的局限（**诚实边界**）

1. **按 tail 归族有歧义**：30 / 402 个 tail 被 ≥2 族共享（`NONE` ×23）⇒ 普查对这些 tail 的「所属族」是**任选其一**的标注，**不代表实际所指**；「按族」维度的统计（§2.1/§2.2）只在该 tail 唯一时可靠。
2. **跨登记表误归属**：纯按 tail 归族会在 `NO_CONVERGE` 的 **5 处**把状态码当成族引用（实测逐条核读确认）⇒ 普查的「族引用数」在这 5 处**虚高**。
3. **词法 ≠ 语义**：**272 处**已用可复现的上下文模式**机械证明**为**非**族引用；另有 **29 处**被机械证明为**真**族引用（`Linalg/Dense.h` 的 13+14、`Field/Field.h` 的 2）；其余 **380 处**（681 − 272 − 29）**未能机械判定** ⇒ 「族引用」的精确个数**不可机械给出**；本报告给的是**上界 681（保守集）/ 981（全集）**与**下界 18（机械可证的多词族引用）+ 103（全名）**。
4. **散文 = 注释**：`src/**` 的散文**未普查**（本项口径是**公共头**）⇒ 若裁定把口径扩到实现侧，须重跑（脚本已支持扩目录）。⚠ 另：全仓 **42 个含失败矩阵块的头**中，有 **21 个无失败矩阵块的头本门禁不覆盖** —— 族名普查覆盖**全部 63 头**，不限于 42 头。
5. **族前缀的机械定义**：`XfRbeType`（`XF_RBE1/2/3`）与 `XfSolverKind`（`XF_DIRECT_LU` 等）的公共前缀只有 `XF_`（**命名空间前缀**，非族前缀）⇒ 其「简称」为 `RBE1` / `DIRECT_LU` 之类；「族」与「命名空间」的边界在机械上只能这样定，若裁定认为应按 `XF_RBE_` / `XF_SOLVER_` 归族，**简称集合与相关计数会变**。⚠ **`XF_SOLVER_*` 在本仓不是枚举族**，而是 `Core/Status.h` 的**状态码段** `XF_SEG_SOLVER` 下的 5 个 `#define` 码（`XF_SOLVER_NO_CONVERGE` 等）⇒ **属裁定 173 的码名域，不属本项族域**（这是任务书举例与仓库实况的一处**出入**，据实登记）。
6. **并发**：取证期间仓内有他人在飞改动（`include/XF/Solver/Transient.h` 等）⇒ 数字绑定 `HEAD f065aa2` + 17:04 工作区状态；若在他人的改动落地后重跑，`Solver/Transient.h` 一行的计数会变。

---

## 7. 复现命令（全部只读；脚本落 `build/`，已 gitignored）

```bash
# ① 全仓普查（主证据）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 build/census_family.py > build/census_family_out.txt 2>&1"
#    关键段：按形态合计 / 按区域 / 逐头计数 / token×头矩阵 / 简称可解析率 /
#            族清单语境 + R2/R3 影响面 / 同头并存 A·B 类 / 跨登记表碰撞 / RAW→SYMCTX 落差

# ② 现有门禁基线（只读跑）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/prose_matrix_check.py"
#    实测：扫描 63 公共头（42 含失败矩阵块）/ 对账 281 入口 / 登记表 60 码
#          ⇒ PM001 0 · PM002 12 · PM003 1 · PM004 312

# ③ 解析器口径探针
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/probe_suffix.py"      # 族尾 vs 状态码解析器
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/probe_promise.py"      # 族符号被当成状态码承诺的处数
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/probe_eval.py"         # 放宽 token 口径后的假 PM001
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/probe_singletoken.py"  # 新增承诺种类
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/probe_fp.py"            # 可证误报的模式化核验
```

**脚本清单**：`build/census_family.py`（普查主脚本）· `build/census_family_out.txt`（普查输出）·
`build/probe_resolve.py` · `build/probe_promise.py` · `build/probe_suffix.py` · `build/probe_singletoken.py` ·
`build/probe_eval.py` · `build/probe_fp.py` · `build/q.sh` · `build/qtok.sh` · `build/qcol.sh` ·
`build/qmulti.sh` · `build/qmulti2.sh` · `build/qex.sh`。

---

## 8. 读过的文件清单（**路权外披露**）

**本项路权**：只出报告，不得改任何源文件 / 头文件 / 测试 / CMake / 队列 / 裁定文档。

| 类别 | 文件 |
|---|---|
| **路权外读取**（裁定依据与对照面） | `docs/DEFECTS/D-10-dense-rulings.md`（裁定 173 / 64 / 65 / 65 订正 / 66–68 段 · **按符号名搜定位**，未按行号）· `tools/prose_matrix_check.py`（全文 · 只读）· `tools/failmatrix.py`（`XF_NAME_RE` / `resolve_code` / `ALIASES` / `parse_registry` 相关段 · 只读）· `.gitignore`（确认 `build/` 被忽略） |
| **普查对象（全部读取）** | `include/XF/**` 全部 **63** 个公共头 |
| **抽样逐行核读** | `include/XF/Linalg/{Precond,Dense,Eigen,Iter,Ordering,Sparse,Backend,Oper}.h` · `include/XF/Elem/{Eval,ElemKernel}.h` · `include/XF/Form/{Constraint,Contact,Load,Assembly}.h` · `include/XF/Mesh/{Mesh,Quality,Renumber,Topology,Symmetry,Repair,Sew}.h` · `include/XF/Solver/{Analysis,Convergence,Fault,Fatigue,Fluid,Heat,Transient,Explicit,LayerCtx,Nonlinear,Optimization,Spectral,Coupled}.h` · `include/XF/Core/{Status,Thread,Mem}.h` · `include/XF/IO/{MeshIO,ModelIO,ResultIO,Stream}.h` · `include/XF/Material/{Plasticity,Damage,Hyperelastic,MaterialModel,Viscoelastic}.h` · `include/XF/{Math/Value,Math/Tensor,Math/Predicate,Math/Quadrature,Field/Field,Field/DofReorder,Field/Boundary,Comp/Registry,Post/Derived,Post/Result,Runtime/Domain,Runtime/Session,XF}.h` |
| **未读取** | `src/**`（实现散文不在本项口径内）· `tests/**` · `txt/XF/**`（设计资料）· `docs/BACKLOG/queue.json`（队列；**未改**）· `docs/DEFECTS/evidence/*`（除本报告外的既有证据报告） |

**明确声明**：本项**未改任何源文件**、**未改任何头文件**、**未改测试 / CMake / 队列 / 裁定文档**、
**未自行统一改写任何散文**、**未 `git add` / `commit` / `push`**；全部产物落 `build/`（gitignored）。
