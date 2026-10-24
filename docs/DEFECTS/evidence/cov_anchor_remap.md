# COV-REPOINT-ANCHORS —— 表 B「断言锚」列的「现锚 → 真实锚 / 待建」逐行映射（证据件）

> **本文件只出证据，不改正本。**
> `txt/XF/18_功能覆盖矩阵.md` 表 B 的「断言锚」列**由负责人统一落**；本文件**未**改动该文件，
> 也**未**改动 `tests/**`、`src/**`、`include/**`、`tools/**`、`docs/BACKLOG/queue.json`、
> `docs/DEFECTS/evidence/README.md`。
> **未** `git add` / `git commit` / `git push`。

---

## 0. 必读声明

### 0.1 本项的产出边界

| 项 | 内容 |
|---|---|
| **产出** | 一张**逐行**的映射表：表 B 每一行 → 现锚 → **实测存在的** `tests/` 内 `Case*` 锚（含 `file:line`）**或**「待建 + 该建什么用例」 |
| **产出不覆盖** | 判据①的达标结论（`●`/`▲`/`◐`/`◻` 档位）、正本改写、门禁上线、锚 ID 登记表设计 |
| **写面** | `docs/DEFECTS/evidence/cov_anchor_remap.md`（**本文件，唯一**） |
| **时点** | commit `7874e54`（网格核心批已入库）+ 工作树余量（并行任务，见 §10.3）。⚠ **树在移动**：`tests/` 树在本件取证期间发生变化（`tests/Unit/Mesh/` 新增并入库）⇒ 本件所有 `file:line` 是**时点快照**，**权威解析器是 §4 每行的「复算命令」** |
| **树摘要** | `tests/` 树 117 个文件；`Case*` 定义 484 行 / 49 个文件 / 404 个 distinct 名 |

### 0.2 前提订正：「52」不是锚列规模（**已实测**）

旧登记（`docs/DEFECTS/evidence/README.md:47`）写的是「表 B 的断言锚列共 **52** 个标识符」——
**该数字是错的**：「52」是**上一轮刷新覆盖的行数**（F0/F6/F9/F11 四族，见
`docs/DEFECTS/evidence/cov_refresh_stable.md:4`），**不是**锚列的规模。

本次实测（复算见 §8.1）：

| 口径 | 实测值 |
|---|---|
| 表 B 段表数（表头行 `\| 编号 \| XF \| 优先级 \| 批次 \| 判定标准（可验证） \| 断言锚 \|` 出现次数） | **14** |
| 表 B 有效行（6 列且编号形如 `F1-01`） | **193** |
| 其中末列为**单个标识符**锚的行 | **184** |
| 全文 `Test*` 标识符 **distinct** | **183** |
| 锚列为 `—` 的行（「明确不做」） | **9** |
| **183 个现锚在 `tests/` 内的命中数** | **0** |

⇒ **本文件的映射表覆盖全部 193 行 / 183 个锚，不是 52 行。**

### 0.3 本次**未**执行的动作（遵守派工禁令）

- ❌ 未改 `txt/XF/**`（正本）、`tests/**`、`src/**`、`include/**`、`tools/**`、
  `docs/BACKLOG/queue.json`、`docs/DEFECTS/evidence/README.md`。
- ❌ 未编译、未运行任何测试、未跑 `ctest`、未跑任何门禁脚本
  （`lint.py` / `depscan.py` / `abi.py` / `plancheck.py` / `unimplscan.py` / `xref_anchor.py` 一律未运行）。
- ❌ 未 `git add` / `git commit` / `git push` / `git stash`。
- ✅ 唯一的写操作：新建本文件。
- ✅ 本次执行的**只读**命令：解析正本、遍历 `tests/**`、逐点 `grep` 复算、**两个自校验器**（§8.4 / §8.6）。

---

## 1. 根因与真实约定

### 1.1 根因：锚列写的是**占位名**，XF 的真实约定是 `Case<能力>()`

- 表 B 的锚列写的是 `TestL0_Status_Segments` / `TestL8_Static_Cantilever` / `TestL11_SN_Cantilever`
  这类标识符 ⇒ **183 个锚在 `tests/` 内 0 命中**（本次实测，§8.1）⇒
  读者按锚列去查证**全部扑空**（与已登记的 `DOC-LINE-REF-OOB`「旧 ABI 路径扑空」同族缺陷）。
- XF 的真实测试约定（实测自 `tests/**`）：
  - 套件入口 = **`void Case<能力>()`**（**无参**），定义在 `tests/<族>/<套件>.cpp`；
  - 断言宏 = `tests/Framework/Assert.h` 的 `XF_ASSERT_*`；
  - 套件末尾 = `XfTest::Report("<套件名>")`，打印 `[套件] asserts=N failed=N`。
- ⇒ **重指的方向就是「现锚 → 实测存在的 `Case*` 标识符 + `file:line`」**。

### 1.2 `tests/` 内 `Case*` 的实测规模

| 口径 | 实测值 | 复算命令 |
|---|---|---|
| `void Case<名字>()` 形态的**定义**行数 | **484** | `P='^[[:space:]]*(static[[:space:]]+)?(inline[[:space:]]+)?void[[:space:]]+Case[A-Za-z0-9_]*[[:space:]]*\([[:space:]]*\)[[:space:]]*$'`；`grep -rhE "$P" tests/ --include=*.cpp \| wc -l` |
| 分布在 `*.cpp` 文件数 | **49** | `grep -rlE "$P" tests/ --include=*.cpp \| wc -l` |
| **distinct** 名字数 | **404** | `grep -rhoE "$P" tests/ --include=*.cpp \| grep -oE 'Case[A-Za-z0-9_]*' \| sort -u \| wc -l` |
| **同名多义**（跨套件重名）名字数 | **32** | `grep -rhoE "$P" tests/ --include=*.cpp \| grep -oE 'Case[A-Za-z0-9_]*' \| sort \| uniq -d \| wc -l` |
| 带参的 `Case*` **辅助函数**（**非**套件入口） | **31** | `grep -rnE 'void +Case[A-Za-z0-9_]*\(' tests/ --include=*.cpp \| grep -vE '\([[:space:]]*\)[[:space:]]*$' \| wc -l` |

> ⚠ **口径陷阱（实测踩过）**：若用 `grep -rhoE '^void +Case…\(\)$'`（**不带** `static`/`inline` 前缀、
> **不带**前导空白容差），实测只得 **445** 行 / **365** 个 distinct 名 ⇒ **少了 10 个定义**。
> ⇒ 表 B 的锚**必须**用**完整形态**匹配，否则会漏掉带前缀的定义。
>
> ⚠ **`Case*` 名字不是全局唯一的**：32 个名字跨套件重名（如 `CaseDeterminism` 出现 23 次、
> `CaseCrossAnalysisIsolation` 4 次、`CaseBadParams` 5 次）⇒
> **重指时必须带 `file:line`，只写名字不构成可解引用**。这是本文件把 `file:line` 列为**必填**的原因。

---

## 2. 判据与处置口径（本文件自定，供负责人复核）

### 2.1 四种处置

| 处置 | 定义 | 落正本时的含义 |
|---|---|---|
| **重指** | 存在实测存在的 `Case*`，其断言**主干**直接承载该行判定标准 | 该行「断言锚」列可**整行替换**为该 `Case*` |
| **部分重指** | 存在实测存在的 `Case*`，但只覆盖该行判定标准的**部分子项** | 该行可**部分替换**，但**必须**同时给出「待建补全」用例，否则该行不得给 `▲` |
| **待建** | `tests/` 内**无**实测存在的对应 `Case*` | 该行锚列应指向一个**尚未存在**的用例 ⇒ 本文件给出**拟用名 + 它要断言什么** |
| **不适用（`—`）** | 锚列本身是 `—`（「**明确不做**」） | **不需要锚**；保持 `—` |

### 2.2 「反向证据」**不得**当锚（H-F，本文件新增硬发现）

`tests/` 内存在若干用例，其断言内容恰恰**证明该能力尚未实现**：

| 断言位置 | 断言内容 | 含义 |
|---|---|---|
| `tests/Unit/Field/TestFieldCore.cpp:142`（`CaseStubFailureSemantics`） | `XfField_HaloExchange` 返 `XF_NOT_IMPLEMENTED` | halo **未实现** |
| `tests/Unit/Solver/TestFluid.cpp:780`（`CaseBuildCellsNotImplemented`） | `XfFluid_BuildCells` 返 `XF_NOT_IMPLEMENTED` | CFD **控制体未建** |

⇒ **这两处绝不能被当成「halo / CFD 能力有锚」**。
本文件在相应行（**F0-07**、**F12-02**、**F7-02** 等）一律标「待建」，
并把上述位置写进「择一依据 · 备注」列作为**反向证据**。

> ⚠ **第三处（`XfMesh_Stats`）在取证期间已失效** ⇒ 见 §7.1：网格核心实现落地后，
> `tests/Unit/TestCore.cpp` 的 `CaseStubContract` 断言与新实现**冲突**
> （**测试侧缺陷线索**，不属本件写面）⇒ ★ 该缺陷**已被并发任务按建议订正**（裁定 228 ①）⇒ **闭环**。

### 2.3 「候选集」规则

- 某行存在**多个**真实 `Case*` 与之相关时 ⇒ 本文件**列出候选集**（全部带 `file:line`），
  并在「择一依据 · 备注」列写明**为什么选哪一个**（或为什么它们只能作**弱旁证**）。
- 候选**必须**实测存在 ⇒ 本文件所有 **96** 处候选引用**逐一**校验过「该 `file:line` 上确实是
  `void <名字>()` 的定义行」（校验器见 §8.4，输出 `VERIFY_RC=0`）。

### 2.4 「取证期间变动过的套件」规则（`tests/Unit/Mesh/**`）

取证期间**并行任务**在 `tests/Unit/Mesh/` 落地了 `TestMesh.cpp`（29 个用例 / 145 条断言），
并已注册为 ctest 目标 `unit_mesh`（`tests/CMakeLists.txt:111`）。
★ 该套件与网格实现已**同批入库**（commit `7874e54`）⇒ **不再是在途文件**；
但它在本件取证期间**在途未入库且多次变化** ⇒ 其 `file:line` 仍是**时点快照**。

⇒ 本文件对该套件采取**三条**特殊处理（如实标注，不粉饰）：

| # | 处理 | 理由 |
|---|---|---|
| 1 | 引用它时**必须**同时标注「**该套件在取证期间在途未入库、现已入库 ⇒ 行号是时点快照**」 | 该文件在本件取证期间**多次变化**（实测 29 269 → 34 918 字节，行号整体位移）⇒ `file:line` 只是**时点快照**，**权威解析器是该行的「复算命令」** |
| 2 | 断言**有效性**逐条判定（`kCreateConnectivityPending` 守卫） | 该套件有 4 个用例被 `kCreateConnectivityPending`（文件内 `constexpr bool kCreateConnectivityPending = true;`）**提前 return 跳过** ⇒ 断言**写在但不执行** ⇒ 不算覆盖（**入库后复测仍为 `true`**，见 §9 U13） |
| 3 | **运行结果未实测** | 本件**未编译、未跑 ctest**；该套件作者自述「跑起来**必然红**」（与网格实现同批落地）⇒ **不得**据本文件推断其当前是绿是红 |

---

## 3. 全局统计

### 3.1 处置分布（193 行）

| 处置 | 行数 | 说明 |
|---|---|---|
| **重指** | **3** | F0-01 · F0-08 · F0-10 |
| **部分重指** | **54** | 见表 §4 |
| **待建** | **127** | 见表 §4 |
| **不适用（`—`）** | **9** | F1-15 · F2-09 · F2-11 · F5-11 · F7-05 · F7-09 · F7-16 · F9-12 · F12-11 |
| **合计** | **193** | — |

> ⇒ **可挂真实锚的行 = 57**（重指 3 + 部分重指 54）；**纯待建 = 127**；**不需要锚 = 9**。
> ⇒ **没有任何一行被编造出锚名**：127 行如实标「待建」，并给出拟用名与断言内容。
> ⇒ **待建用例名共 181 个**（「部分重指」的 54 行也各带一个「待建补全」用例名），
> 与 `tests/` 内现有 **404** 个 `Case*` 名字**零冲突**（校验器 C3 通过）。
> ⚠ **口径**：404 = **零参 `void Case*()` 定义的互异名**（**484** 个定义行 · **49** 个含定义文件），
> 读数时点 = HEAD `7874e54` + 工作树余量（**含带参辅助函数则 515 行 / 427 名**；与正本读数的对账见 §7.0）。

### 3.2 契约已冻结、但 `tests/` 内**零断言**的面（本次实测对照）

> **口径（必读，防止复算对不上）**：两列都是「**含匹配的行数**」
> （模式 `\bXf<前缀>[A-Za-z0-9_]*`；`include/XF/**/*.h` 与 `tests/**/*.cpp` 各自统计**含该模式的行数**，
> 非出现次数、非去重标识符数）⇒ 与首稿读数逐项吻合（23/27 行原值不变）。
> 复算（以 `XfMesh_` 为例，其余同理）：
> `grep -rcE '\bXfMesh_[A-Za-z0-9_]*' include/XF --include=*.h | awk -F: '{s+=$2} END {print s}'`
> ⚠ 本表是**时点快照**（网格套件在取证期间在途变动、现已入库）⇒ **复算即为准**。

| 公共面 | `include/XF` 内命中 | `tests/` 内命中 | 影响的表 B 行族 |
|---|---|---|---|
| `XfMesh_` | 188 | **95**（`tests/Unit/Mesh/TestMesh.cpp`、`tests/Unit/TestCore.cpp`） | F1-10 / F0-08（已部分覆盖） |
| `XfDofMap_` | 18 | **10**（`tests/Unit/Mesh/TestMesh.cpp`） | F1-11（已部分覆盖） |
| `XfLoad_` | 26 | **0** | F3-01…F3-09 / F3-11 |
| `XfConstraint_` | 34 | **0** | F4 全族 |
| `XfContact_` | 29 | **0** | F5 全族 |
| `XfDerived_` | 16 | **0** | F9-03 / F9-04 / F9-10 / F9-11 |
| `XfResult_` | 20 | **0** | F9-05 / F9-08 / F12-07 |
| `XfPlastic_` | 19 | **0** | F2-02 / F2-18 |
| `XfDamage_` | 18 | **0** | F2-07 / F2-08 |
| `XfMatl_` | 22 | **0** | F2-03 / F2-06 / F2-13 / F13-05 |
| `XfExplicit_` | 17 | **0** | F6-10 |
| `XfVisco_` | 18 | **0** | F6-11 |
| `XfNewton_` | 12 | **0** | F6-04 |
| `XfOpt_` / `XfSurrogate_` | 12 / 6 | **0 / 0** | F10 全族 / F8-10 |
| `XfCosi_` / `XfOverset_` | 15 / 11 | **0 / 0** | F7-13 / F8-05 / F12-08 |
| `XfElem_`（`Eval.h`/`ElemKernel.h`） | 66 | **4**（仅 `XfElem_AskInfo`，在 `tests/Unit/TestCore.cpp`） | F1-01…F1-09 / F13-06 |
| `XfResultIO_` / `XfMeshIO_` / `XfModelIO_` / `XfStream_` | 17 / 14 / 14 / 30 | **0 / 0 / 0 / 0** | F1-12 / F9-09 / F12-07 / F12-10 / F12-12 |
| `XfFluid_` | 28 | **77**（**全在** `tests/Unit/Solver/TestFluid.cpp`，且控制体未建） | F7 全族 |
| `XfField_` | 58 | **206**（L0 视图层：`tests/Unit/Linalg/TestOperHandle.cpp`、`tests/Unit/Field/TestFieldCore.cpp`） | F9-01 |
| `XfMem_` | 12 | **58**（`tests/Unit/Core/TestMemSized.cpp`、`tests/Unit/Core/TestMem.cpp`） | F0-03 / F12-05 |
| `XfDiag_` | 19 | **12**（`tests/Unit/TestCore.cpp`、`tests/Unit/Core/TestMem.cpp`） | F12-06 / F13-09 |
| `XfPool_` | 4 | **16**（`tests/Unit/Core/TestConcurrency.cpp`、`tests/Unit/Core/TestMemSized.cpp`） | F12-01 |

> ⇒ **这是本项最重要的横向结论**：
> XF 的断言覆盖面**集中在 L0 Core / L2 Linalg / L2 Math / L10 Solver 族协议**，
> **Form（载荷·约束·接触）/ Material / Element / IO / TopoOpt / Multiphysics / Script / CLI / Export**
> 这九个面**要么只有契约、要么只有桩、要么连契约都没有** ⇒ 表 B 的多数行**现在没有、也不可能有**真实锚。
> ⇒ **唯一例外是 Mesh**：并行任务在取证期间落地了 `tests/Unit/Mesh/TestMesh.cpp`（29 用例），
> 使 F1-10 / F1-11 / F0-08 / F4-01 / F9-01 有了**部分**挂靠（详见 §2.4）。

---

## 4. 逐行映射表（14 族 · 193 行）

> **列含义**
> | 列 | 含义 |
> |---|---|
> | 编号 | 表 B 行号（`F<族>-<序>`） |
> | 现锚 | 表 B「断言锚」列**当前**写的标识符（`—` = 明确不做） |
> | 判定标准（摘要） | 该行判定标准的摘要（**取自正本原文**，非本文件改写） |
> | 处置 | §2.1 的四种处置之一 |
> | 候选真实锚 | **实测存在**的 `Case*` + `file:line`；多候选时以 `<br>` 分隔 |
> | 择一依据 · 备注 | 为什么选它 / 为什么只能作弱旁证 / 为什么标待建 |
> | 待建用例 | 拟用 `Case*` 名 ⇒ 它**要断言什么** |
> | 复算命令 | 该行**至少一条**可复算命令（在 WSL 内执行） |

### 4.1 F1 单元与网格（18 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F1-01 | `TestL5_ElemInfo_All23Types` | 23 族全部在 `XfElem_AskInfo` 返回正确的 `nodeNums/dim/gpNums/order`… | **部分重指** | `CaseElemInfo`（`tests/Unit/TestCore.cpp:307`） | 现锚只覆盖 HEX8/SHELL4 **2 族**（该用例内 **HEX8 族断言块** · **SHELL4 族断言块**）+ 坏枚举/空出参（该用例内**负路径两条断言**）⇒ 23 族主干未覆盖 | `CaseElemInfoAll23Types` ⇒ 遍历 23 个 `XF_ELEM_*` 族逐族断言 `XfElem_AskInfo` 的 `nodeNums/dim/gpNums/order` 自洽；TET10/HEX20 求积权重和 = 解析体积 | `grep -rn 'void CaseElemInfo()' tests/ --include=*.cpp` |
| F1-02 | `TestL5_Shell4_Sphere` | 壳单元给出弯曲解 vs 球壳解析（NV-05），含厚度方向 5 点积分与边缘刚体模态 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 单元**求值/刚度**层零断言 ⇒ 壳单元弯曲解无断言 | `CaseShell4SphereBending` ⇒ 壳单元弯曲解 vs 球壳解析（NV-05）；含厚度方向 5 点积分与边缘刚体模态计数 | `grep -rnE -e 'XfElem_Evaluate' -e 'XfElem_Stiffness' -e 'XfElem_Mass' -e 'XfElem_InternalForce' -e 'XfElem_NodalOutput' -e 'XfElem_Transport' -e 'XfElem_Resolve' -e 'XfElem_Shape' -e 'XfElem_GaussCount' -e 'XfElem_GaussOutput' tests/ --include=*.cpp` |
| F1-03 | `TestL5_Line3_Timoshenko` | 空间框架悬臂挠度 vs Timoshenko 解（NV-09），且剪切项显著非零 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 空间框架/梁单元零断言；且测试侧 NV 台账**无**「空间框架悬臂」基准（见 §6 NV 对照表） | `CaseLine3Timoshenko` ⇒ 空间框架悬臂挠度 vs Timoshenko 解（NV-09）；剪切项显著非零 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Beam' -e '^void Case[A-Za-z0-9_]*Frame' -e '^void Case[A-Za-z0-9_]*Truss' -e '^void Case[A-Za-z0-9_]*Timoshenko' tests/ --include=*.cpp` |
| F1-04 | `TestL6_Superelement_Consistent` | 子结构凝聚矩阵与整体矩阵解在凝聚自由度上一致（位级，线性情形） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 子结构凝聚零断言 | `CaseSuperelementConsistent` ⇒ 子结构凝聚矩阵与整体矩阵解在凝聚自由度上**位级**一致（线性情形） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Superelem' -e '^void Case[A-Za-z0-9_]*Substruct' -e '^void Case[A-Za-z0-9_]*Condens' tests/ --include=*.cpp` |
| F1-05 | `TestL5_Layer4_Interface` | 层状单元层间可分裂，层内解与整体解在界面连续 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 层状单元零断言（`tests/Unit/Solver/TestLayerCtx.cpp` 是**求解器层上下文**，其用例名为 `CaseLayout`/`CaseInit` 等，与层状单元无关） | `CaseLayer4InterfaceSplit` ⇒ 层状单元层间可分裂；层内解与整体解在界面连续 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Layer4' -e '^void Case[A-Za-z0-9_]*Laminate' -e '^void Case[A-Za-z0-9_]*LayerInterface' tests/ --include=*.cpp` |
| F1-06 | `TestL8_Mode_RigidBox` | 箱体本征频率 vs 解析式（NV-07）误差 ≤0.5% | **部分重指** | `CaseNV06AcousticBox`（`tests/Numeric/TestNumericAnalytic.cpp:337`） | 候选只验**闭式解本身**（f=(c/2)·k），非求解器结果；且 **NV 编号错位**（测试侧 NV-06=声腔箱体，正本侧 NV-07=箱体） | `CaseModeRigidBoxFrequency` ⇒ FE 求解器模态频率 vs 解析式误差 ≤0.5%；刚体模态 6 个零频 | `grep -rn 'void CaseNV06AcousticBox()' tests/ --include=*.cpp` |
| F1-07 | `TestL5_Cohesive_Traction` | 断裂面单元牵引-分离本构，界面法向/切向刚度与断裂判据可断言 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 断裂面单元零断言 | `CaseCohesiveTractionSeparation` ⇒ 断裂面单元牵引-分离本构；界面法向/切向刚度与断裂判据可断言 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Cohesive' -e '^void Case[A-Za-z0-9_]*Crack' -e '^void Case[A-Za-z0-9_]*Fracture' tests/ --include=*.cpp` |
| F1-08 | `TestL5_Spring_Series` | 弹簧单元串联网络解 vs 解析（等效刚度串联） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 弹簧单元零断言 | `CaseSpringSeriesEquivalent` ⇒ 弹簧单元串联网络解 vs 解析（等效刚度串联） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Spring' tests/ --include=*.cpp` |
| F1-09 | `TestL7_MixedMesh_TieContinuity` | 实体-壳绑定（Tie）后应力连续、位移协调，无多余刚体模态 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 绑定（Tie/装配）零断言 | `CaseTieShellSolidContinuity` ⇒ 实体-壳绑定（Tie）后应力连续、位移协调，无多余刚体模态 | `grep -rnE -e 'XfConstraint_' -e 'XfContact_' -e 'XfAssembly_' tests/ --include=*.cpp` |
| F1-10 | `TestL3_Mesh_TopologyConsistency` | `XfMesh_Stats` 计数与手工建模一致，`XfMesh_AskFaceAdjacency` 邻接对称且无重复 | **部分重指** | `CaseXfMesh_Stats_ReportsSixFieldsExactly`（`tests/Unit/Mesh/TestMesh.cpp:391`）<br>`CaseXfMesh_Stats_IsDeterministic`（`tests/Unit/Mesh/TestMesh.cpp:451`） | 「统计计数」主干**已逐字段精确断言**（该用例内逐项断言 nodeNums/elemNums/faceNums/edgeNums/dofNums/fixedDofNums/linalgNums）+ 确定性用例 ⇒ 半覆盖；**面邻接 `XfMesh_AskFaceAdjacency` 未覆盖**（该套件自述属缝合批 `S2-MESH-SEW`）⇒ 面邻接判据仍待建；⚠ 该套件**已接入构建**（`tests/CMakeLists.txt:111` `add_test(NAME unit_mesh ...)`），它与网格实现**同批入库**（`7874e54`）且作者自述「跑起来必然红」⇒ 本文件**未编译/未跑 ctest** ⇒ 该锚的**运行结果未实测**；⚠ 该套件在本件取证期间**在途未入库**、现已入库（commit `7874e54`）⇒ 行号仍是**时点快照**，**复核请用本列命令重定位**（备注内不写子行号，理由同上） | `CaseMeshFaceAdjacencySymmetric` ⇒ `XfMesh_AskFaceAdjacency` 的邻接**对称**、无重复、无自环（并与手工建模的邻接表逐项一致） | `grep -rn 'void CaseXfMesh_Stats_ReportsSixFieldsExactly()' tests/ --include=*.cpp` |
| F1-11 | `TestL3_DofMap_TwoFieldSets` | 同一网格建结构 3/节点 + 温度 1/节点两条映射且自由度不重复编号 | **部分重指** | `CaseXfMesh_DofMap_BuildsTwoIndependentMappings`（`tests/Unit/Mesh/TestMesh.cpp:560`）<br>`CaseXfDofMap_Count_ReportsFieldSetWidth`（`tests/Unit/Mesh/TestMesh.cpp:624`） | 「结构 3/节点 + 温度 1/节点两条映射」**已覆盖且断言有效**（该用例**不受** `kCreateConnectivityPending` 守卫；用例内断言：两条句柄不同、计数分别 = 3×nodeNums 与 1×nodeNums、彼此不等；另见计数用例 `CaseXfDofMap_Count_ReportsFieldSetWidth` 断言计数与场族宽度一致）；「**自由度不重复编号**」**未单独断言** ⇒ 仍需补全；⚠ 该套件**已接入构建**（`tests/CMakeLists.txt:111`）与网格实现**同批入库**（`7874e54`）、作者自述「跑起来必然红」⇒ 本文件**未编译/未跑 ctest** ⇒ **运行结果未实测**；⚠ 该套件在本件取证期间**在途未入库**、现已入库（commit `7874e54`）⇒ 行号仍是**时点快照**，**复核请用本列命令重定位** | `CaseMeshDofMapNoDuplicateNumbering` ⇒ 两条映射（结构 3/节点 · 温度 1/节点）合并后的**全局自由度编号无重复**（逐位核对编号集合） | `grep -rn 'void CaseXfMesh_DofMap_BuildsTwoIndependentMappings()' tests/ --include=*.cpp` |
| F1-12 | `TestIO_BdfInpMsh_Roundtrip` | 读入 Nastran BDF / Abaqus INP / Gmsh MSH 各 1 例；畸形文件 → `XF_IO_MALFORMED`… | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ IO 读入/写出零断言（`IO/` 层全为桩） | `CaseBdfInpMshRoundtrip` ⇒ 读入 Nastran BDF / Abaqus INP / Gmsh MSH 各 1 例；畸形文件 → `XF_IO_MALFORMED`，超限 → `XF_IO_BOMB` | `grep -rnE -e 'XfMeshIO_' -e 'XfModelIO_' -e 'XfResultIO_' -e 'XfStream_' tests/ --include=*.cpp` |
| F1-13 | `TestL3_Mesh_QualityGuards` | 负雅可比 → `XF_MESH_DEGENERATE`；重复节点 → `XF_MESH_DUPLICATE`… | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | ⚠ **三个子项本批均无有效断言**：退化（`XF_MESH_DEGENERATE`）与非流形（`XF_MESH_NON_MANIFOLD`）的断言**被 `kCreateConnectivityPending` 守卫提前 return 跳过**（该常量在文件内定义且当前 = `true`）⇒ 作者自述「**本批不可判定**·契约缺口」；重复节点用例（`CaseXfMesh_Create_RejectsCoincidentNodes`）**有效断言的是 `XF_BAD_PARAM`**，**不是** `XF_MESH_DUPLICATE` ⇒ 三个子项**无一**被有效覆盖 ⇒ 仍须待建；⚠ 本列命令**实为 3 处命中**（网格套件内 2 处：标「待后续批」的**注释行** + 守卫内被跳过的**断言行**；`tests/Unit/TestCore.cpp` 的**状态码登记表** 1 处）⇒ **无一是有效断言**，与上句一致；⚠ 该套件在本件取证期间**在途未入库**、现已入库（commit `7874e54`）⇒ **复核请用本列命令重定位** | `CaseMeshQualityGuards` ⇒ 退化单元 ⇒ `XF_MESH_DEGENERATE`、重复节点 ⇒ `XF_MESH_DUPLICATE`、非流形边 ⇒ `XF_MESH_NON_MANIFOLD`（三者**齐备**；现有 `CaseXfMesh_Create_Rejects*` 因 `kCreateConnectivityPending` 本批跳过 ⇒ 须随公共面带族参数的合批启用） | `grep -rnF 'XF_MESH_DEGENERATE' tests/ --include=*.cpp` |
| F1-14 | `TestG8_DomainBalance` | 分区负载不均衡度 ≤ 1.2（单元数口径），且域数改变后结果 `BITWISE` 一致 | **部分重指** | `CaseConcurrentViaXfApi`（`tests/Unit/Core/TestConcurrency.cpp:383`）<br>`CaseConcurrentViaStd`（`tests/Unit/Core/TestConcurrency.cpp:390`） | 现候选验的是**线程并发度 + 归约精确**（:350 观测并发度 == 参与者数；:366 违规计数 == 0；:373 归约 == 期望），**不是**域数改变后的逐位一致 ⇒ 域数口径仍无断言 | `CaseDomainBalanceBitwise` ⇒ 分区负载不均衡度 ≤1.2（单元数口径）；**域数改变后结果 `BITWISE` 一致** | `grep -rn 'void CaseConcurrentViaXfApi()' tests/ --include=*.cpp` |
| F1-15 | `—` | 明确不做（ADR-0012）：XF 消费网格，不生成网格。理由见 §16.1 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，ADR-0012）⇒ 不需要锚 | — | `grep -n 'F1-15' txt/XF/18_功能覆盖矩阵.md` |
| F1-16 | `TestL5_Adaptivity_Converged` | h 自适应按误差指示器加密，收缩后场量变化 ≤ 收敛判据 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ h 自适应零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rnF 'Adapt'`（区分大小写）实测 **5** 处命中，**全部**是 `XfQuad_SimpsonAdaptive`（自适应**积分**，tests/Unit/Math/TestMath.cpp:1029-1050）） | `CaseAdaptivityConverged` ⇒ h 自适应按误差指示器加密；收缩后场量变化 ≤ 收敛判据 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Adapt' -e '^void Case[A-Za-z0-9_]*Refine' tests/ --include=*.cpp` |
| F1-17 | `TestL7_PeriodicSector_EqualFull` | 周期对称扇区模型 vs 完整模型解一致（线性静力） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 周期对称零断言 | `CasePeriodicSectorEqualFull` ⇒ 周期对称扇区模型 vs 完整模型解一致（线性静力） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Periodic' -e '^void Case[A-Za-z0-9_]*Sector' tests/ --include=*.cpp` |
| F1-18 | `TestF13_Script_BuildIdentical` | 经 C API 或脚本接口建模的模型与手工建模结果 `BITWISE` 一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 脚本建模零断言（`CaseBuildCellsNotImplemented` 是 CFD 控制体的桩契约，与脚本无关） | `CaseScriptBuildIdentical` ⇒ 经 C API 或脚本接口建模的模型与手工建模结果 `BITWISE` 一致 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Script' tests/ --include=*.cpp` |

### 4.2 F2 材料（18 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F2-01 | `TestL6_Isoelastic_Analytic` | 各向同性弹性：悬臂梁刚度 `PL³/(3EI)` 与解析一致（NV-01）；泊松效应单轴拉伸横向应变 = −νε | **部分重指** | `CaseNV01Cantilever`（`tests/Numeric/TestNumericAnalytic.cpp:94`） | 现候选验的是**闭式解自身**（:104 w(L) vs PL³/3EI），不含 FE 求解器结果；泊松效应无断言 | `CaseIsoelasticCantileverStiffness` ⇒ FE 悬臂梁刚度 `PL³/(3EI)` 与解析一致（NV-01）；泊松效应单轴拉伸横向应变 = −νε | `grep -rn 'void CaseNV01Cantilever()' tests/ --include=*.cpp` |
| F2-02 | `TestL6_J2_ReturnMapping` | J2 返回映射：应力状态必须落在屈服面上（‖s‖ = √3σy），路径无关（16 篇属性表） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 塑性本构（`XfPlastic_ReturnMap`/`XfPlastic_Yield`）零断言 | `CaseJ2ReturnMapping` ⇒ J2 返回映射后应力必落在屈服面上（‖s‖ = √3σy）；路径无关 | `grep -rnE -e 'XfPlastic_' tests/ --include=*.cpp` |
| F2-03 | `TestL6_Orthotropic_Compliance` | 正交各向异性单轴加载的轴向/横向/剪切柔度与解析倒数一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 材料模型（`XfMatl_*`）与各向异性零断言 | `CaseOrthotropicCompliance` ⇒ 正交各向异性单轴加载的轴向/横向/剪切柔度与解析倒数一致 | `grep -rnE -e 'XfMatl_' -e 'Orthotrop' -e 'Anisotrop' tests/ --include=*.cpp` |
| F2-04 | `TestL6_Hyperelastic_NoLock` | 超弹性：不可压本构的体积保持 `J ≈ 1`（≤1e-10）；大转动 180° 无单元翻转（无体积锁，B-18） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 超弹性零断言 | `CaseHyperelasticNoVolumeLock` ⇒ 不可压本构体积保持 `J ≈ 1`（≤1e-10）；大转动 180° 无单元翻转（无体积锁） | `grep -rnE -e 'XfHyper_' tests/ --include=*.cpp` |
| F2-05 | `TestL6_Visco_PronyRelaxation` | 黏弹性：阶跃应力松弛曲线 vs Prony 解析式；存储/损耗模量主频对应正确 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 黏弹性零断言 | `CaseViscoPronyRelaxation` ⇒ 阶跃应力松弛曲线 vs Prony 解析式；存储/损耗模量主频位置正确 | `grep -rnE -e 'XfVisco_' tests/ --include=*.cpp` |
| F2-06 | `TestL6_Creep_Norton` | 蠕变：恒应力下的应变-时间曲线 vs Norton 闭式 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 状态相关本构（蠕变等）零断言 | `CaseCreepNorton` ⇒ 恒应力下的应变-时间曲线 vs Norton 闭式 | `grep -rnE -e 'XfMatl_Evaluate' -e 'XfMatl_Tangent' -e 'XfMatl_InitState' -e 'XfMatl_CommitState' tests/ --include=*.cpp` |
| F2-07 | `TestL6_Damage_StiffnessSPD` | 损伤：达到阈值后刚度退化，断裂后单元失效掩码置位且刚度阵仍正定 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ **材料**损伤零断言（`damage` 的多处命中是**疲劳族** `XfFatigue_Damage`，非材料损伤） | `CaseDamageStiffnessSPD` ⇒ 达到阈值后刚度退化；断裂后单元失效掩码置位且**刚度阵仍正定** | `grep -rnE -e 'XfDamage_' tests/ --include=*.cpp` |
| F2-08 | `TestL6_Laminate_DamageOnset` | 分层渐进：损伤起始判据满足后该铺层刚度归零，界面牵引-分离曲线单调 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 分层渐进零断言 | `CaseLaminateDamageOnset` ⇒ 损伤起始判据满足后该铺层刚度归零；界面牵引-分离曲线单调 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Laminate' -e '^void Case[A-Za-z0-9_]*Delamination' -e '^void Case[A-Za-z0-9_]*DamageOnset' tests/ --include=*.cpp` |
| F2-09 | `—` | 明确不做（§16.3）：超塑性需与高温本构、氧化与工艺历史联合建模，超出 XF 目标域 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.3 超塑性） | — | `grep -n 'F2-09' txt/XF/18_功能覆盖矩阵.md` |
| F2-10 | `TestL6_TempDep_ThermalStrain` | 温度相关材料：参数随温度插值，热-结构顺序耦合的位移与解析热膨胀一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 温度相关材料零断言 | `CaseTempDepThermalStrain` ⇒ 参数随温度插值；热-结构顺序耦合的位移与解析热膨胀一致 | `grep -rnE -e '^void Case[A-Za-z0-9_]*TempDep' -e '^void Case[A-Za-z0-9_]*ThermalStrain' tests/ --include=*.cpp` |
| F2-11 | `—` | 明确不做（§16.3）：环境软化依赖长期加速试验数据库，非内核可负责 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.3 环境软化） | — | `grep -n 'F2-11' txt/XF/18_功能覆盖矩阵.md` |
| F2-12 | `TestL6_Lamina_Stiffness` | 层合板：Abaqus 风格的 3D 刚度退化；单层主方向拉伸刚度与解析一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 层合板零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rniF 'lamina'`（**不区分大小写**）实测 **5** 处命中，**全部**是**湍流** `XF_TURB_LAMINAR`） | `CaseLaminaStiffness` ⇒ Abaqus 风格 3D 刚度退化；单层主方向拉伸刚度与解析一致 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Lamina' -e '^void Case[A-Za-z0-9_]*Laminate' tests/ --include=*.cpp` |
| F2-13 | `TestL6_UserMaterial_vtableParity` | 用户材料经 vtable 注册；同一 vtable 与内置材料在同输入下结果 `BITWISE` 相同（ADR-0011） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 材料 vtable 零断言；写法范式可参照 `CaseUserVtableReplace`（tests/Unit/Linalg/TestPrecond.cpp:842），但那是**预条件子** vtable，**不是材料** vtable ⇒ 不可作锚 | `CaseUserMaterialVtableParity` ⇒ 用户材料经 vtable 注册；同一 vtable 与内置材料在同输入下结果 `BITWISE` 相同（ADR-0011） | `grep -rnE -e 'XfMatl_Register' -e 'XfMatl_AskVtable' tests/ --include=*.cpp` |
| F2-14 | `TestL8_Thermoelastic_Boussinesq` | 热膨胀位移 vs Boussinesq 热弹性解析解（NV-10） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 热弹性零断言 | `CaseThermoelasticBoussinesq` ⇒ 热膨胀位移 vs Boussinesq 热弹性解析解（NV-10） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Thermoelastic' -e '^void Case[A-Za-z0-9_]*Boussinesq' tests/ --include=*.cpp` |
| F2-15 | `TestL6_Fluid_PowerLaw` | 幂律非牛顿流的表观黏度随剪切率正确变化 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 非牛顿流零断言 | `CaseFluidPowerLawViscosity` ⇒ 幂律非牛顿流的表观黏度随剪切率正确变化 | `grep -rnE -e '^void Case[A-Za-z0-9_]*PowerLaw' -e '^void Case[A-Za-z0-9_]*NonNewton' tests/ --include=*.cpp` |
| F2-16 | `TestL9_MagStruct_LorentzForce` | 磁-结构：B-H 曲线回线上磁滞损耗能量 >0，线圈力 vs 解析洛伦兹力一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 磁-结构零断言 | `CaseMagStructLorentzForce` ⇒ B-H 曲线回线上磁滞损耗能量 >0；线圈力 vs 解析洛伦兹力一致 | `grep -rnE -e '^void Case[A-Za-z0-9_]*MagStruct' -e '^void Case[A-Za-z0-9_]*Lorentz' -e '^void Case[A-Za-z0-9_]*Coil' -e '^void Case[A-Za-z0-9_]*Magnet' tests/ --include=*.cpp` |
| F2-17 | `TestL6_Viscoplastic_Overstress` | 黏塑性过应力模型在过应力 →0 时收敛到黏塑性，速率随应力单调 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 黏塑性零断言 | `CaseViscoplasticOverstress` ⇒ 过应力 →0 时收敛到黏塑性；速率随应力单调 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Viscoplastic' -e '^void Case[A-Za-z0-9_]*Overstress' tests/ --include=*.cpp` |
| F2-18 | `TestL6_CyclicPlastic_Ratcheting` | 循环塑性：对称循环下 ratcheting 量 ≤ 判据（低周疲劳累积的物理前提） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 循环塑性零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rniF 'cyclic'`（**不区分大小写**）实测 **3** 处命中，**全部**是疲劳族的 `RotateCyclic120` 辅助函数） | `CaseCyclicPlasticRatcheting` ⇒ 对称循环下 ratcheting 量 ≤ 判据（低周疲劳累积的物理前提） | `grep -rnE -e 'ratchet' -e 'Ratchet' -e 'CyclicPlastic' tests/ --include=*.cpp` |

### 4.3 F3 载荷（14 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F3-01 | `TestL7_Load_GlobalEquilibrium` | 集中力装配后合力矩与外载荷精确平衡（ΣF、ΣM 残差 ≤1e-12 相对） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CaseLoadGlobalEquilibrium` ⇒ 集中力装配后合力矩与外载荷精确平衡（ΣF、ΣM 残差 ≤1e-12 相对） | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-02 | `TestL7_DistLoad_Integral` | 分布载荷积分后总合力 = 载荷密度×面积（解析） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CaseDistLoadIntegral` ⇒ 分布载荷积分后总合力 = 载荷密度×面积（解析） | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-03 | `TestL7_Pressure_Resultant` | 压力面等效合力 = `p·A`，方向为外法向反向 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CasePressureResultant` ⇒ 压力面等效合力 = `p·A`，方向为外法向反向 | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-04 | `TestL7_Gravity_Cantilever` | 自重工况：悬臂梁端部挠度与自重分布载荷解析解一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CaseGravityCantilever` ⇒ 自重工况：悬臂梁端部挠度与自重分布载荷解析解一致 | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-05 | `TestL7_Centrifugal_Soften` | 旋转工况：离心刚度软化方向正确，且能量随转速单调 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CaseCentrifugalSoften` ⇒ 离心刚度软化方向正确；能量随转速单调 | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-06 | `TestL7_ThermalLoad_ThermalStrain` | 温度场载荷经热膨胀产生位移，与解析一致（NV-10 子项） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CaseThermalLoadThermalStrain` ⇒ 温度场载荷经热膨胀产生位移，与解析一致（NV-10 子项） | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-07 | `TestL7_InitialStress_Relaxation` | 导入预应力：释放后位移与预应力场平衡（残余应力 = 导入值，≤1e-10） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 初始应力/预应力载荷零断言 | `CaseInitialStressRelaxation` ⇒ 导入预应力：释放后位移与预应力场平衡（残余应力 = 导入值，≤1e-10） | `grep -rnE -e 'XfLoad_AddPrestress' tests/ --include=*.cpp` |
| F3-08 | `TestL8_AcousticLoad_BoxMode` | 声压载荷驱动声固耦合，箱体响应 vs 解析本征频率（NV-07） | **部分重指** | `CaseNV06AcousticBox`（`tests/Numeric/TestNumericAnalytic.cpp:337`） | 候选只验闭式（f=(c/2)·k）；NV 编号错位（测试侧 NV-06 / 正本侧 NV-07） | `CaseAcousticLoadBoxMode` ⇒ 声压载荷驱动声固耦合；箱体响应 vs 解析本征频率（NV-07） | `grep -rn 'void CaseNV06AcousticBox()' tests/ --include=*.cpp` |
| F3-09 | `TestL7_FluidLoad_Resultant` | 压差载荷在流固耦合下产生面力分布，法向合力 = Δp·A | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 载荷面（`XfLoad_Add*`）零断言 | `CaseFluidLoadResultant` ⇒ 压差载荷在流固耦合下产生面力分布；法向合力 = Δp·A | `grep -rnE -e 'XfLoad_' tests/ --include=*.cpp` |
| F3-10 | `TestL7_BoltPretension` | 预紧力：预紧后接触面压力 = 预紧力/接触面积（解析） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 螺栓预紧零断言 | `CaseBoltPretension` ⇒ 预紧后接触面压力 = 预紧力/接触面积（解析） | `grep -rnE -e 'XfConstraint_' -e 'XfContact_' -e 'BoltPretension' tests/ --include=*.cpp` |
| F3-11 | `TestL8_Transient_StepResponse` | 时间历程载荷：阶跃响应 vs 冲激响应解析（模态叠加） | **部分重指** | `CaseRamp`（`tests/Unit/Solver/TestAnalysis.cpp:775`） | 候选只验 **ramp 形状函数**（恒定/线性/阶跃的 λ、dλ），**不是**时程响应对拍 | `CaseTransientStepResponse` ⇒ 时间历程载荷：阶跃响应 vs 冲激响应解析（模态叠加） | `grep -rn 'void CaseRamp()' tests/ --include=*.cpp` |
| F3-12 | `TestT2_CFD_MassConservation` | 入口质量流量给定则出口流量差 ≤ 收敛判据（质量守恒，16 篇 §4.3） | **部分重指** | `CaseConservation`（`tests/Numeric/TestNumericConvergence.cpp:380`） | 候选是**守恒原语自检**（:399 `massDrift`），不含 CFD 控制体 ⇒ CFD 质量守恒未覆盖 | `CaseCfdMassConservation` ⇒ 入口质量流量给定则出口流量差 ≤ 收敛判据（质量守恒） | `grep -rn 'void CaseConservation()' tests/ --include=*.cpp` |
| F3-13 | `TestT2_HeatFlux_erfSolution` | 傅里叶热流解析：半无限体温度 vs `erf` 解（NV-08） | **部分重指** | `CaseNV04Heat`（`tests/Numeric/TestNumericAnalytic.cpp:253`） | 候选验**闭式解自身**（:259 能量守恒、:266 表面热流积分 vs 导数）；NV 编号错位（测试侧 NV-04 / 正本侧 NV-08） | `CaseHeatFluxErfSolution` ⇒ 傅里叶热流解析：半无限体温度 vs `erf` 解（NV-08） | `grep -rn 'void CaseNV04Heat()' tests/ --include=*.cpp` |
| F3-14 | `TestT2_Explicit_Conservation` | 冲击载荷：能量/动量守恒（单步 + 全程累积，16 篇守恒断言） | **部分重指** | `CaseConservation`（`tests/Numeric/TestNumericConvergence.cpp:380`） | 候选是**守恒原语自检**（:385 能量、:396 动量、:399 质量）；显式步驱动未接线 ⇒ 无「单步 + 全程累积」断言 | `CaseExplicitConservation` ⇒ 冲击载荷：能量/动量守恒（单步 + 全程累积） | `grep -rn 'void CaseConservation()' tests/ --include=*.cpp` |

### 4.4 F4 约束（14 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F4-01 | `TestL7_Spc_DofCount` | 约束后自由度减少数 = 被约束自由度数（`XfMesh_Stats.fixedDofNums` 对账） | **部分重指** | `CaseXfMesh_Stats_ReportsSixFieldsExactly`（`tests/Unit/Mesh/TestMesh.cpp:391`） | 候选只断言**未约束网格**的 `fixedDofNums == 0`（该用例内，注释「约束归 L7」）⇒ 是**基线**而非对账 ⇒ 「约束后减少数 = 被约束数」仍缺；⚠ 该套件**已接入构建**（`tests/CMakeLists.txt:111`）但**运行结果未实测**；⚠ 该套件在本件取证期间**在途未入库**、现已入库（commit `7874e54`）⇒ 行号仍是**时点快照**，**复核请用本列命令重定位** | `CaseSpcDofCount` ⇒ 约束施加后 `XfMesh_Stats.fixedDofNums` 的减少数 = 被约束自由度数（与 `XfConstraint_AddSpc` 逐条对账） | `grep -rn 'void CaseXfMesh_Stats_ReportsSixFieldsExactly()' tests/ --include=*.cpp` |
| F4-02 | `TestT2_RigidModes_SixZero` | 圆柱约束：轴向自由、径向与周向锁定；自由-自由结构刚体模态恰为 6 个零频（16 篇守恒表） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 刚体模态零断言 | `CaseRigidModesSixZero` ⇒ 圆柱约束：轴向自由、径向与周向锁定；自由-自由结构刚体模态恰为 6 个零频 | `grep -rnE -e '^void Case[A-Za-z0-9_]*RigidMode' -e '^void Case[A-Za-z0-9_]*RigidBody' -e '^void Case[A-Za-z0-9_]*Rigid' tests/ --include=*.cpp` |
| F4-03 | `TestL7_MPC_ForceBalance` | MPC 线性方程组求出的约束力与被约束自由度上的合力一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ MPC 零断言 | `CaseMpcForceBalance` ⇒ MPC 线性方程组求出的约束力与被约束自由度上的合力一致 | `grep -rnE -e 'XfConstraint_AddLinearMpc' tests/ --include=*.cpp` |
| F4-04 | `TestL7_RBE3_Rigid` | RBE3 刚性区域的板件在该区域内不产生相对变形（应变能恒为 0） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ RBE3 / 刚性区域零断言 | `CaseRbe3Rigid` ⇒ RBE3 刚性区域内不产生相对变形（应变能恒为 0） | `grep -rnE -e 'XfConstraint_AddRigidRegion' tests/ --include=*.cpp` |
| F4-05 | `TestL7_RigidSurface_Flatness` | 刚性面：面上法向位移恒定，面内应变恒为 0 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 刚性面零断言 | `CaseRigidSurfaceFlatness` ⇒ 刚性面：面上法向位移恒定，面内应变恒为 0 | `grep -rnE -e '^void Case[A-Za-z0-9_]*RigidSurface' -e '^void Case[A-Za-z0-9_]*RigidFace' tests/ --include=*.cpp` |
| F4-06 | `TestL7_BoltPretension_Split` | 螺栓预紧力分解为轴向 + 接触面压力，二者之和 = 预紧力 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 螺栓预紧分解零断言 | `CaseBoltPretensionSplit` ⇒ 螺栓预紧力分解为轴向 + 接触面压力，二者之和 = 预紧力 | `grep -rnE -e 'XfConstraint_' -e 'BoltPretension' tests/ --include=*.cpp` |
| F4-07 | `TestL7_Tie_DisplacementContinuous` | Tie 连接：两侧位移协调且牵引/分离力成对出现（无净体力） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ Tie 连接零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rniF 'tie'`（**不区分大小写**）实测 **6** 处命中 = `XF_CMODE_TIE_OVERCONSTRAIN` **收敛规则枚举**（2 处）· `CaseLifeThreeTiers`（2 处）· `XfNum::rayleighQuotient` 的**子串** `tie`（2 处）⇒ **无一是 Tie 断言**） | `CaseTieDisplacementContinuous` ⇒ Tie 连接：两侧位移协调且牵引/分离力成对出现（无净体力） | `grep -rnE -e 'XfConstraint_' -e 'XfContact_' tests/ --include=*.cpp` |
| F4-08 | `TestL7_Bond_Softening` | 胶接：失效前位移连续、失效后载荷-位移沿软化曲线 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 胶接零断言 | `CaseBondSoftening` ⇒ 胶接：失效前位移连续、失效后载荷-位移沿软化曲线 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Bond' -e '^void Case[A-Za-z0-9_]*Adhesi' tests/ --include=*.cpp` |
| F4-09 | `TestL7_Joint_DofReduction` | 球铰：仅约束平动；铰链：仅约束一个转动——刚体模态数从 6 降到对应值 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 球铰/铰链（连接器）零断言 | `CaseJointDofReduction` ⇒ 球铰仅约束平动、铰链仅约束一个转动 ⇒ 刚体模态数从 6 降到对应值 | `grep -rnE -e 'XfConstraint_AddConnector' tests/ --include=*.cpp` |
| F4-10 | `TestL7_Periodic_BitwiseEqual` | 周期扇区模型与完整模型在同一载荷下解 `BITWISE` 一致（线性） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 周期对称零断言 | `CasePeriodicBitwiseEqual` ⇒ 周期扇区模型与完整模型在同一载荷下解 `BITWISE` 一致（线性） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Periodic' -e '^void Case[A-Za-z0-9_]*Sector' tests/ --include=*.cpp` |
| F4-11 | `TestL7_PilotNode_EqualDirect` | 远程力经刚性链传递，与直接施加在目标点解一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 远程力/刚性链零断言 | `CasePilotNodeEqualDirect` ⇒ 远程力经刚性链传递，与直接施加在目标点解一致 | `grep -rnE -e 'XfConstraint_AddRigidRegion' -e 'XfConstraint_AddConnector' tests/ --include=*.cpp` |
| F4-12 | `TestL7_AccelSensor_Constraint` | 加速度计：约束自由度的加速度等于测点加速度 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 传感器约束零断言 | `CaseAccelSensorConstraint` ⇒ 加速度计：约束自由度的加速度等于测点加速度 | `grep -rnE -e 'XfConstraint_' tests/ --include=*.cpp` |
| F4-13 | `TestL7_OverConstraint_Diagnosed` | 过约束（同一自由度两个冲突 SPC）→ 结构化状态码，且模型不被改写 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 过约束诊断零断言 | `CaseOverConstraintDiagnosed` ⇒ 过约束（同一自由度两个冲突 SPC）→ 结构化状态码，且模型不被改写 | `grep -rnE -e 'XfConstraint_' tests/ --include=*.cpp` |
| F4-14 | `TestL7_SpringLink_Series` | 弹簧连接：串联网络等效刚度与解析一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 弹簧连接零断言 | `CaseSpringLinkSeries` ⇒ 弹簧连接：串联网络等效刚度与解析一致 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Spring' tests/ --include=*.cpp` |

### 4.5 F5 接触（15 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F5-01 | `TestL7_Contact_Hertz` | 节点-面接触：板压球解析 Hertz 接触力与接触半径 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseContactHertz` ⇒ 节点-面接触：板压球解析 Hertz 接触力与接触半径 | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-02 | `TestL7_Contact_Surface` | 面-面接触：压力分布满足全局力平衡；刚体滑块-斜面解 vs 解析（NAFEMS 参考集） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseContactSurfaceBalance` ⇒ 面-面接触：压力分布满足全局力平衡；刚体滑块-斜面解 vs 解析（NAFEMS） | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-03 | `TestL7_Penalty_Convergence` | 罚函数：罚参数提高时穿透单调下降、残差单调下降；罚参数过大须报诊断而非发散 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言；`CaseArclenNeverUseArclen` 之类是**收敛规则表**语义，不是接触力学 | `CasePenaltyConvergence` ⇒ 罚参数提高时穿透单调下降、残差单调下降；**罚参数过大须报诊断而非发散** | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-04 | `TestL7_Lagrange_NoPenetration` | 拉格朗日：无穿透且满足全局平衡；需扩自由度（矩阵阶数变化可断言） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseLagrangeNoPenetration` ⇒ 无穿透且满足全局平衡；需扩自由度（矩阵阶数变化可断言） | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-05 | `TestL7_ALM_IterLessPenalty` | 增广拉格朗日：无条件穿透 ≤ 容差且迭代数少于纯罚函数 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseAlmIterLessPenalty` ⇒ 无条件穿透 ≤ 容差且迭代数少于纯罚函数 | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-06 | `TestL7_FiniteSlide_Torsion` | 有限滑移：大位移接触面法向更新正确（扭转圆柱对解析） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseFiniteSlideTorsion` ⇒ 大位移接触面法向更新正确（扭转圆柱对解析） | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-07 | `TestL7_SelfContact_Balance` | 自接触：同物体两面接触，接触力成对（自平衡） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseSelfContactBalance` ⇒ 自接触：同物体两面接触，接触力成对（自平衡） | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-08 | `TestL7_Friction_CriticalAngle` | 摩擦：斜面滑块临界角 `tanθ = μ`（解析），静/动摩擦区分正确 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 摩擦零断言；`friction` 仅命中状态码**登记表** `XF_CONTACT_FRICTION_STATE`（`tests/Unit/TestCore.cpp` 的状态码登记表），非断言 | `CaseFrictionCriticalAngle` ⇒ 斜面滑块临界角 `tanθ = μ`（解析）；静/动摩擦区分正确 | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-09 | `TestL7_Wear_Archard` | 磨损：累积滑移→体积损失线性关系（Archard 解析） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 磨损零断言 | `CaseWearArchard` ⇒ 累积滑移 → 体积损失线性关系（Archard 解析） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Wear' -e '^void Case[A-Za-z0-9_]*Archard' tests/ --include=*.cpp` |
| F5-10 | `TestL7_ThermalContact_Resistance` | 热接触：接触热阻与并联/串联热阻解析值一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CaseThermalContactResistance` ⇒ 接触热阻与并联/串联热阻解析值一致 | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-11 | `—` | 明确不做（§16.3）：电接触需电路拓扑求解，属 XF 目标域外的独立物理域 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.3 电接触） | — | `grep -n 'F5-11' txt/XF/18_功能覆盖矩阵.md` |
| F5-12 | `TestL7_Penetration_Bounded` | 穿透量随刚体位移单调且不超过声明容差；`xf_bench` 可量出接触时间占比 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言 | `CasePenetrationBounded` ⇒ 穿透量随刚体位移单调且不超过声明容差；`xf_bench` 可量出接触时间占比 | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-13 | `TestT4_Contact_ActiveSetSnapshot` | 激活集诊断可导出：每步激活对数、状态迁移序列可快照 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触力学（`XfContact_*`）零断言；`CaseHitSurfaceBeforeAfter`（tests/Unit/Solver/TestConvergence.cpp:449）验的是**收敛规则表**的接触命中前后，不是激活集快照 | `CaseContactActiveSetSnapshot` ⇒ 激活集诊断可导出：每步激活对数、状态迁移序列可快照 | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |
| F5-14 | `TestL7_CohesiveContact_Separation` | 黏结-分离：界面牵引-分离曲线、失效后载荷归零 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 黏结-分离零断言 | `CaseCohesiveContactSeparation` ⇒ 界面牵引-分离曲线、失效后载荷归零 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Cohesive' -e '^void Case[A-Za-z0-9_]*CohesiveContact' tests/ --include=*.cpp` |
| F5-15 | `TestL7_FrictionHeat_Power` | 摩擦生热：热流 = 摩擦功率（解析对账，≤1e-10 相对） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 摩擦生热零断言；`friction` 仅命中状态码登记表（`tests/Unit/TestCore.cpp` 的状态码登记表） | `CaseFrictionHeatPower` ⇒ 热流 = 摩擦功率（解析对账，≤1e-10 相对） | `grep -rnE -e 'XfContact_' tests/ --include=*.cpp` |

### 4.6 F6 求解类型（18 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F6-01 | `TestL8_Static_Cantilever` | 线性静力：悬臂梁挠度 vs 解析（NV-01）；刚度阵正定且约束后无非物理零频 | **部分重指** | `CaseNV01Cantilever`（`tests/Numeric/TestNumericAnalytic.cpp:94`）<br>`CaseRunStepBackendNotWired`（`tests/Unit/Solver/TestAnalysis.cpp:547`） | 候选一验**闭式解自身**；候选二**证明分析步后端未接线**（反向证据）⇒ 主干未覆盖。沿用 cov_refresh_stable.md:145 | `CaseStaticCantileverVsAnalytic` ⇒ 线性静力：悬臂梁挠度 vs 解析（NV-01）；刚度阵正定且约束后无非物理零频 | `grep -rn 'void CaseNV01Cantilever()' tests/ --include=*.cpp` |
| F6-02 | `TestL8_Nonlinear_NoStatusCode` | 非线性静力：拉伸-卸载路径可逆；不收敛走 `XfStepOutcome` + `XfConvergeFault`，不塞状态码（09 篇 §7） | **部分重指** | `CaseNonConvergedFault`（`tests/Unit/Solver/TestTransient.cpp:273`）<br>`CaseAskFaultForward`（`tests/Unit/Solver/TestAnalysis.cpp:694`） | 「不塞状态码 + 走 fault」主干**已实测**；「拉伸-卸载可逆」未断言（Nonlinear 族实现是桩）。沿用 cov_refresh_stable.md:146 | `CaseNonlinearUnloadReversible` ⇒ 非线性静力：拉伸-卸载路径可逆；**不收敛走 `XfStepOutcome` + `XfConvergeFault`，不塞状态码** | `grep -rn 'void CaseNonConvergedFault()' tests/ --include=*.cpp` |
| F6-03 | `TestL8_Buckling_Oppelt` | 特征值屈曲：Oppelt 梁 `λ_cr` 相对误差 ≤1%（NV-02）；前 10 阶特征值正交 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；全仓无屈曲族公共头；NV-02 编号错位（测试侧 NV-02=闭合圆环拉伸）。沿用 cov_refresh_stable.md:147 | `CaseBucklingOppelt` ⇒ 特征值屈曲：Oppelt 梁 `λ_cr` 相对误差 ≤1%（NV-02）；前 10 阶特征值正交 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Buckl' -e '^void Case[A-Za-z0-9_]*Oppelt' tests/ --include=*.cpp` |
| F6-04 | `TestL8_ArcLength_ThroughLimitPoint` | 弧长法：越过极限点不失败，路径连续；路径长度单调（`LSD` 弧长型判据） | **待建** | `CaseArclenNeverUseArclen`（`tests/Unit/Solver/TestConvergence.cpp:536`） | 0 命中 ⇒ 非线性族（`XfNewton_Solve`/`XfNewton_DetectSnapback`）零断言；⚠ **订正 cov_refresh_stable.md:148**：「`include/XF` 内 `ArcLen` 0 命中」已过时——契约**存在**（include/XF/Solver/Nonlinear.h:88 `XfArcLenSpec`、:109 `arcLen` 字段）；现有 `CaseArclenNeverUseArclen`（tests/Unit/Solver/TestConvergence.cpp:536）断言的是**不用**弧长 ⇒ 仍无正向锚 | `CaseArcLengthThroughLimitPoint` ⇒ 弧长法：越过极限点**不失败**，路径连续；路径长度单调 | `grep -rnE -e 'XfNewton_' tests/ --include=*.cpp` |
| F6-05 | `TestL8_Mode_RigidBox` | 模态：箱体频率 vs 解析（NV-07）误差 ≤0.5%；刚体模态 6 个零频 | **部分重指** | `CaseNV06AcousticBox`（`tests/Numeric/TestNumericAnalytic.cpp:337`） | 候选只验闭式；NV-07 编号错位（测试侧 NV-06=声腔箱体）。沿用 cov_refresh_stable.md:149 | `CaseModeRigidBoxFrequency` ⇒ 模态：箱体频率 vs 解析（NV-07）误差 ≤0.5%；刚体模态 6 个零频 | `grep -rn 'void CaseNV06AcousticBox()' tests/ --include=*.cpp` |
| F6-06 | `TestL8_Transient_SecondOrder` | 瞬态：无阻尼自由振动的周期误差随 Δt 以二阶收敛（NV 式对拍，16 篇 §4.2） | **部分重指** | `CaseNonConvergedFault`（`tests/Unit/Solver/TestTransient.cpp:273`）<br>`CaseDefaults`（`tests/Unit/Solver/TestTransient.cpp:128`） | 候选是**瞬态族协议**（默认配置/收敛判定/不收敛故障），非收敛阶；`tests/Numeric/TestNumericConvergence.cpp` 只验**收敛阶原语自身**。沿用 cov_refresh_stable.md:150 | `CaseTransientSecondOrder` ⇒ 瞬态：无阻尼自由振动的周期误差随 Δt 以二阶收敛 | `grep -rn 'void CaseDefaults()' tests/ --include=*.cpp` |
| F6-07 | `TestL8_FreqResponse_SDOF` | 频响：单自由度 SDOF 的共振峰位置与幅值 vs 解析 | **部分重指** | `CaseVerdictOnConvergence`（`tests/Unit/Solver/TestSpectral.cpp:185`） | 候选是**频谱族协议**，不含 SDOF 解析对拍。沿用 cov_refresh_stable.md:151 | `CaseFreqResponseSdof` ⇒ 频响：单自由度 SDOF 的共振峰位置与幅值 vs 解析 | `grep -rn 'void CaseVerdictOnConvergence()' tests/ --include=*.cpp` |
| F6-08 | `TestL8_RandomVib_Variance` | 随机振动：白噪声输入下单自由度响应方差 vs 解析（模态叠加） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；`include/XF/Solver/CycleSpectrum.h:73 XF_CYCLE_PSD` 契约在，无断言。沿用 cov_refresh_stable.md:152 | `CaseRandomVibVariance` ⇒ 随机振动：白噪声输入下单自由度响应方差 vs 解析（模态叠加） | `grep -rnE -e '^void Case[A-Za-z0-9_]*RandomVib' -e '^void Case[A-Za-z0-9_]*WhiteNoise' tests/ --include=*.cpp` |
| F6-09 | `TestL8_ResponseSpectrum_EquivalentStatic` | 响应谱：标准谱输入下等效静力 vs 谱方法解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中。沿用 cov_refresh_stable.md:153 | `CaseResponseSpectrumEquivalentStatic` ⇒ 响应谱：标准谱输入下等效静力 vs 谱方法解析 | `grep -rnE -e '^void Case[A-Za-z0-9_]*ResponseSpectrum' -e '^void Case[A-Za-z0-9_]*EquivalStatic' tests/ --include=*.cpp` |
| F6-10 | `TestL8_Explicit_EnergyDrift` | 显式：临界时间步由 CFL/波速限制给出；能量漂移 ≤1%（16 篇守恒断言） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；`src/Solver/Explicit/Stub.cpp` 是桩。沿用 cov_refresh_stable.md:154 | `CaseExplicitEnergyDrift` ⇒ 显式：临界时间步由 CFL/波速限制给出；能量漂移 ≤1% | `grep -rnE -e 'XfExplicit_' tests/ --include=*.cpp` |
| F6-11 | `TestL8_Viscoelastic_ModalStorage` | 黏弹性：储能/损耗模量主频位置与 Prony 参数一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；`src/Material/Viscoelastic/Stub.cpp` 是桩。沿用 cov_refresh_stable.md:155 | `CaseViscoelasticModalStorage` ⇒ 黏弹性：储能/损耗模量主频位置与 Prony 参数一致 | `grep -rnE -e 'XfVisco_' tests/ --include=*.cpp` |
| F6-12 | `TestT2_HeatSteady_Linear` | 稳态热：一维平板温度线性分布，末端热流 = 解析 | **部分重指** | `CaseVerdictOnConvergence`（`tests/Unit/Solver/TestHeat.cpp:212`） | 候选是**热族协议**（收敛判定/故障/跨步隔离/确定性），不含平板解析对拍。沿用 cov_refresh_stable.md:156 | `CaseHeatSteadyLinear` ⇒ 稳态热：一维平板温度线性分布，末端热流 = 解析 | `grep -rn 'void CaseVerdictOnConvergence()' tests/ --include=*.cpp` |
| F6-13 | `TestT2_HeatTransient_erf` | 瞬态热：半无限体 vs `erf` 解（NV-08），时间阶 2 | **部分重指** | `CaseNV04Heat`（`tests/Numeric/TestNumericAnalytic.cpp:253`） | 候选验**闭式解自身**；NV-08 编号错位（测试侧 NV-04 才是半无限体 erf）。沿用 cov_refresh_stable.md:157 | `CaseHeatTransientErf` ⇒ 瞬态热：半无限体 vs `erf` 解（NV-08），时间阶 2 | `grep -rn 'void CaseNV04Heat()' tests/ --include=*.cpp` |
| F6-14 | `TestL8_SeqCoupling_OnePass` | 顺序耦合：热场收敛后再算结构，两步间不迭代 | **部分重指** | `CaseSuccess`（`tests/Unit/Solver/TestCoupled.cpp:192`） | 候选验耦合通道成功路径；「两步间不迭代」无直接断言。沿用 cov_refresh_stable.md:158 | `CaseSeqCouplingOnePass` ⇒ 顺序耦合：热场收敛后再算结构，**两步间不迭代** | `grep -rn 'void CaseSuccess()' tests/ --include=*.cpp` |
| F6-15 | `TestL8_ThermalDeformation` | 静热变形：均匀温升位移 vs 解析（NV-10） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；公共面无热弹性耦合入口。沿用 cov_refresh_stable.md:159 | `CaseThermalDeformationStatic` ⇒ 静热变形：均匀温升位移 vs 解析（NV-10） | `grep -rnE -e '^void Case[A-Za-z0-9_]*ThermalDeform' -e '^void Case[A-Za-z0-9_]*ThermalStrain' tests/ --include=*.cpp` |
| F6-16 | `TestL8_PrestressedMode` | 静力模态：预应力后的频率相对刚体分析按预期方向移动 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；⚠ **订正 cov_refresh_stable.md:160**：「`include/XF` 内 `Prestress` 0 命中」已过时——契约**存在**（include/XF/Form/Load.h:243 `XfLoad_AddPrestress`）⇒ 契约已冻结、断言为零 | `CasePrestressedModeShift` ⇒ 静力模态：预应力后的频率相对刚体分析按预期方向移动 | `grep -rnE -e 'XfLoad_AddPrestress' tests/ --include=*.cpp` |
| F6-17 | `TestL8_MixedTransientStatic` | 瞬态-静态混合：冲击后残余静强度场可提取且与准静态解对比有据可依 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；公共面无瞬态-静态混合入口。沿用 cov_refresh_stable.md:161 | `CaseMixedTransientStatic` ⇒ 瞬态-静态混合：冲击后残余静强度场可提取且与准静态解对比有据可依 | `grep -rnE -e '^void Case[A-Za-z0-9_]*MixedTransient' -e '^void Case[A-Za-z0-9_]*Hybrid' tests/ --include=*.cpp` |
| F6-18 | `TestL8_PostBuckling_Path` | 后屈曲路径：极限点后载荷-位移曲线连续、无回跳 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中。沿用 cov_refresh_stable.md:162 | `CasePostBucklingPath` ⇒ 后屈曲路径：极限点后载荷-位移曲线连续、无回跳 | `grep -rnE -e '^void Case[A-Za-z0-9_]*PostBuckl' tests/ --include=*.cpp` |

### 4.7 F7 流体力学（16 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F7-01 | `TestT2_CFD_FlatPlate_Nu` | 不可压层流：平板强迫对流 `Nu` vs 解析（NV-06），偏差 ≤2%；质量守恒 | **部分重指** | `CaseNV05FlatPlate`（`tests/Numeric/TestNumericAnalytic.cpp:298`） | 候选验**闭式 Nu 律**（:304 Nu_avg=2·Nu_x、:310 √Re 律、:317 Pr 律），不含 CFD 结果；NV 编号错位（测试侧 NV-05 / 正本侧 NV-06） | `CaseCfdFlatPlateNu` ⇒ 不可压层流：平板强迫对流 `Nu` vs 解析（NV-06），偏差 ≤2%；质量守恒 | `grep -rn 'void CaseNV05FlatPlate()' tests/ --include=*.cpp` |
| F7-02 | `TestT2_CFD_Nozzle_Choked` | 可压流：喷管解析临界流量与出口 Mach | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 6 处命中（1 处注释 :764 + 5 处断言 :780/:785-:790），**断言内容全部是**「返 `XF_NOT_IMPLEMENTED` / `XF_BAD_PARAM`」⇒ **控制体未建** ⇒ 喷管/可压流物理能力零断言 | `CaseCfdNozzleChoked` ⇒ 可压流：喷管解析临界流量与出口 Mach | `grep -rnF 'XfFluid_BuildCells' tests/ --include=*.cpp` |
| F7-03 | `TestT2_CFD_Turbulence_GCI` | 湍流：标准算例（圆柱绕流/管流）阻力系数在文献区间内；网格收敛 GCI 达标 | **部分重指** | `CaseTurbulenceRegistry`（`tests/Unit/Solver/TestFluid.cpp:210`）<br>`CaseGci`（`tests/Numeric/TestNumericConvergence.cpp:248`） | 候选一验**湍流族注册表**（k-ε 的 nEq=2 等），候选二验 **GCI 原语**（Fs·e_fine 退化）⇒ 两者都不是「算例 + GCI 达标」 | `CaseCfdTurbulenceGci` ⇒ 湍流：标准算例阻力系数在文献区间内；网格收敛 GCI 达标 | `grep -rn 'void CaseTurbulenceRegistry()' tests/ --include=*.cpp` |
| F7-04 | `TestT2_CFD_NonNewtonian` | 非牛顿流：幂律流压降 vs 解析（圆管 Hagen-Poiseuille 修正式） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 非牛顿流零断言 | `CaseCfdNonNewtonian` ⇒ 非牛顿流：幂律流压降 vs 解析（圆管 Hagen-Poiseuille 修正式） | `grep -rnE -e '^void Case[A-Za-z0-9_]*NonNewton' -e '^void Case[A-Za-z0-9_]*PowerLaw' tests/ --include=*.cpp` |
| F7-05 | `—` | 明确不做（§16.2）：多相 VOF/自由面需界面捕获与破碎模型，与 XF"确定性优先"的红线（ADR-0005）冲突且验证资产缺 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.2 多相 VOF） | — | `grep -n 'F7-05' txt/XF/18_功能覆盖矩阵.md` |
| F7-06 | `TestT2_CFD_Species_Diffusion` | 组分输运：扩散层解 vs 稳态一维解析（误差函数解） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 组分输运零断言 | `CaseCfdSpeciesDiffusion` ⇒ 组分输运：扩散层解 vs 稳态一维解析（误差函数解） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Species' -e '^void Case[A-Za-z0-9_]*Diffusion' tests/ --include=*.cpp` |
| F7-07 | `TestT2_CFD_FlameSpeed` | 燃烧：预混火焰传播速度 vs 解析层流火焰速度 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 燃烧零断言 | `CaseCfdFlameSpeed` ⇒ 燃烧：预混火焰传播速度 vs 解析层流火焰速度 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Flame' -e '^void Case[A-Za-z0-9_]*Combust' tests/ --include=*.cpp` |
| F7-08 | `TestT2_CFD_Radiation_ParallelPlates` | 辐射：两平行灰体表面净辐射热流 vs 解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 6 处命中**全部**是**负路径**断言（空指针 / 单面无辐射 ⇒ `XF_BAD_PARAM`，tests/Unit/Solver/TestHeat.cpp:705-709）⇒ **辐射物理**（两平行灰体净辐射热流 vs 解析）零断言 | `CaseCfdRadiationParallelPlates` ⇒ 辐射：两平行灰体表面净辐射热流 vs 解析 | `grep -rnE -e 'XfHeat_ViewFactor' tests/ --include=*.cpp` |
| F7-09 | `—` | 明确不做（§16.2）：自由面破碎/飞溅需专用算法族，与 F7-05 同因 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.2 自由面破碎） | — | `grep -n 'F7-09' txt/XF/18_功能覆盖矩阵.md` |
| F7-10 | `TestL6_EOS_IdealGas` | 状态方程：理想气体 + 真实气体的 Cp/Cv 一致（γ 关系） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 状态方程零断言 | `CaseEosIdealGas` ⇒ 状态方程：理想气体 + 真实气体的 Cp/Cv 一致（γ 关系） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Eos' -e '^void Case[A-Za-z0-9_]*IdealGas' tests/ --include=*.cpp` |
| F7-11 | `TestT2_CFD_LES_Spectrum` | LES：合成湍流能谱 vs Kolmogorov 解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ LES 零断言 | `CaseCfdLesSpectrum` ⇒ LES：合成湍流能谱 vs Kolmogorov 解析 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Les' -e '^void Case[A-Za-z0-9_]*Kolmogorov' tests/ --include=*.cpp` |
| F7-12 | `TestT2_GCI_Asymptotic` | GCI 工具：给定 3 档网格自动给出阶与 GCI，渐近判据 `GCI21/GCI32 < 1.3` | **部分重指** | `CaseGci`（`tests/Numeric/TestNumericConvergence.cpp:248`）<br>`CaseOrderAccuracy`（`tests/Numeric/TestNumericConvergence.cpp:116`） | 候选验 **GCI 计算原语**（:250 安全因子、:264 幂律退化）与**观测阶原语**；「3 档网格自动给出 + 渐近判据」未覆盖 | `CaseGciAsymptotic` ⇒ GCI 工具：给定 3 档网格自动给出阶与 GCI，渐近判据 `GCI21/GCI32 < 1.3` | `grep -rn 'void CaseGci()' tests/ --include=*.cpp` |
| F7-13 | `TestL9_FSI_OneWayCoupled` | 流固耦合：单向耦合下固体应力与 CFD 压力场一致；双向下位移影响流场 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 共仿真/overset/耦合块寻址零断言（`XfCoupled_Solve` 被断言，但那是**顺序耦合协议**） | `CaseFsiOneWayCoupled` ⇒ 流固耦合：单向耦合下固体应力与 CFD 压力场一致；双向下位移影响流场 | `grep -rnE -e 'XfCosi_' -e 'XfOverset_' -e 'XfCoupled_AskBlock' tests/ --include=*.cpp` |
| F7-14 | `TestT9_Rotating_Unbalance` | 旋转机械：转子不平衡响应 vs 临界转速理论 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 旋转机械零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rniE 'rotat'`（**不区分大小写**）实测 **9** 处命中 = 数学辅助函数 `buildKnownSpectrum` 的**形参** `rotate`（**4** 处：`tests/Unit/Math/TestMath.cpp`、`tests/Unit/Math/TestTensor.cpp` 各 2 处）+ 疲劳族 `RotateCyclic120` / `CaseCriticalPlaneRotation` 等**命名**（**5** 处）⇒ **无一是旋转机械断言**；⚠ `CaseCriticalPlaneRotation` **不含**子串 `rotate`（含 `Rotation`）⇒ 只在 `rotat` 口径下计入） | `CaseRotatingUnbalance` ⇒ 旋转机械：转子不平衡响应 vs 临界转速理论 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Unbalance' -e '^void Case[A-Za-z0-9_]*Rotor' tests/ --include=*.cpp` |
| F7-15 | `TestT2_CFD_RelaxationOptimum` | 松弛因子扫描：残差下降速率存在最优值（两側变差，16 篇参数收敛） | **部分重指** | `CaseDefaults`（`tests/Unit/Solver/TestFluid.cpp:164`） | 候选只断言**默认松弛因子取值**（:180 relaxU=0.7、:181 relaxP=0.3），不含扫描与最优性 | `CaseCfdRelaxationOptimum` ⇒ 松弛因子扫描：残差下降速率存在最优值（两侧变差） | `grep -rn 'void CaseDefaults()' tests/ --include=*.cpp` |
| F7-16 | `—` | 明确不做：与 F1-15 同源（ADR-0012） | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，与 F1-15 同源） | — | `grep -n 'F7-16' txt/XF/18_功能覆盖矩阵.md` |

### 4.8 F8 多物理场（12 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F8-01 | `TestL8_Coupling_SymmetricBlock` | 强耦合热-结构：耦合块对称性验证；稳态解与顺序耦合解一致（≤收敛判据） | **部分重指** | `CaseSuccess`（`tests/Unit/Solver/TestCoupled.cpp:192`）<br>`CaseSolveSuccess`（`tests/Unit/Solver/TestCoupledFault.cpp:366`） | 候选验**耦合通道成功/故障翻译**协议；耦合块对称性与「强耦合 vs 顺序耦合」一致性别断言 | `CaseCouplingSymmetricBlock` ⇒ 强耦合热-结构：耦合块对称性验证；稳态解与顺序耦合解一致（≤收敛判据） | `grep -rn 'void CaseSolveSuccess()' tests/ --include=*.cpp` |
| F8-02 | `TestL9_Piezo_ThicknessMode` | 压电：厚度伸缩振子谐振频率 vs 解析（含介电常数与耦合系数） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 压电零断言（公共面**无**压电族入口：`include/XF/Solver/` 下无对应头） | `CasePiezoThicknessMode` ⇒ 压电：厚度伸缩振子谐振频率 vs 解析（含介电常数与耦合系数） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Piezo' tests/ --include=*.cpp` |
| F8-03 | `TestL9_EMStruct_Lorentz` | 电磁-结构：线圈-铁芯洛伦兹力 vs 解析（圆形线圈磁场） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 电磁-结构零断言（公共面**无**电磁族入口） | `CaseEmStructLorentz` ⇒ 电磁-结构：线圈-铁芯洛伦兹力 vs 解析（圆形线圈磁场） | `grep -rnE -e '^void Case[A-Za-z0-9_]*EmStruct' -e '^void Case[A-Za-z0-9_]*Lorentz' -e '^void Case[A-Za-z0-9_]*Coil' -e '^void Case[A-Za-z0-9_]*Magnet' tests/ --include=*.cpp` |
| F8-04 | `TestL9_AcousticStruct_ModeSplit` | 声-结构：声腔-壁板耦合系统的共振频率随板厚单调移动（弱耦合） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 声-结构耦合零断言（`CaseNV06AcousticBox`（tests/Numeric/TestNumericAnalytic.cpp:337）只验**声腔闭式解本身**，不是声-结构耦合）；公共面**无**声学族入口 | `CaseAcousticStructModeSplit` ⇒ 声-结构：声腔-壁板耦合系统的共振频率随板厚单调移动（弱耦合） | `grep -rnE -e '^void Case[A-Za-z0-9_]*AcousticStruct' -e '^void Case[A-Za-z0-9_]*AcousticStrong' tests/ --include=*.cpp` |
| F8-05 | `TestL9_FSI_TwoWay` | 双向流固：管道流固耦合振动的 Strouhal 数与阻尼比在物理合理区间 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 双向流固零断言（`XfCoupled_Solve` 被断言，但那是**顺序耦合协议**） | `CaseFsiTwoWay` ⇒ 双向流固：管道流固耦合振动的 Strouhal 数与阻尼比在物理合理区间 | `grep -rnE -e 'XfCosi_' -e 'XfOverset_' -e 'XfCoupled_AskBlock' tests/ --include=*.cpp` |
| F8-06 | `TestL9_MHD_LorentzDeflect` | 磁流体：外加磁场下的洛伦兹力与流场偏转方向一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ MHD 零断言（公共面**无** MHD 族入口） | `CaseMhdLorentzDeflect` ⇒ 磁流体：外加磁场下的洛伦兹力与流场偏转方向一致 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Mhd' tests/ --include=*.cpp` |
| F8-07 | `TestL9_AcousticStrong_DampingMonotone` | 声腔-结构强耦合：共振峰与阻尼随结构阻尼比单调 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 强耦合声固零断言（公共面**无**声学族入口） | `CaseAcousticStrongDampingMonotone` ⇒ 声腔-结构强耦合：共振峰与阻尼随结构阻尼比单调 | `grep -rnE -e '^void Case[A-Za-z0-9_]*AcousticStrong' tests/ --include=*.cpp` |
| F8-08 | `TestL11_FatigueCumulation_Miner` | 疲劳-应力耦合：多工况载荷路径按顺序累积，累积损伤可加（ Miner） | **部分重指** | `CaseDamageAndLife`（`tests/Unit/Solver/TestFatigue.cpp:226`）<br>`CaseDamageMonotonic`（`tests/Unit/Solver/TestFatigue.cpp:291`）<br>`CaseLifeSpectrumInvalid`（`tests/Unit/Solver/TestFatigue.cpp:902`） | 候选验**单工况 Miner 闭式反解 + 单调性 + 谱路径负例**；「多工况路径按顺序累积 + 损伤可加」未覆盖 | `CaseFatigueCumulationMiner` ⇒ 疲劳-应力耦合：多工况载荷路径按顺序累积，累积损伤可加（Miner） | `grep -rn 'void CaseDamageAndLife()' tests/ --include=*.cpp` |
| F8-09 | `TestL9_ThermalTransfer_Jump` | 温度-温度传递：接触热阻两侧温度跳变 = q·R 解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 温度传递零断言 | `CaseThermalTransferJump` ⇒ 温度-温度传递：接触热阻两侧温度跳变 = q·R 解析 | `grep -rnE -e '^void Case[A-Za-z0-9_]*ThermalTransfer' -e '^void Case[A-Za-z0-9_]*ContactResist' tests/ --include=*.cpp` |
| F8-10 | `TestL10_TopoOpt_Acoustic` | 声学拓扑优化：目标频带内目标函数下降且约束满足 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；`src/Solver/Optimization/Stub.cpp` 是桩 ⇒ 声学拓扑优化零断言 | `CaseTopoOptAcoustic` ⇒ 声学拓扑优化：目标频带内目标函数下降且约束满足 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F8-11 | `TestL9_InductionHeat_Joule` | 感应加热：焦耳热源项积分 = I²Rt 解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 感应加热零断言（公共面**无**感应族入口） | `CaseInductionHeatJoule` ⇒ 感应加热：焦耳热源项积分 = I²Rt 解析 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Induction' tests/ --include=*.cpp` |
| F8-12 | `TestL9_Lumped_Resonance` | 集中参数：等效电路-结构耦合系统的固有频率 vs 解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 集中参数零断言（公共面**无**集中参数族入口） | `CaseLumpedResonance` ⇒ 集中参数：等效电路-结构耦合系统的固有频率 vs 解析 | `grep -rnE -e '^void Case[A-Za-z0-9_]*Lumped' tests/ --include=*.cpp` |

### 4.9 F9 场与后处理（14 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F9-01 | `TestL4_Field_NodeSemantics` | 节点场长度 = `XfDofMap_Count`，三位置分类语义被单测覆盖 | **部分重指** | `CaseBindAndView`（`tests/Unit/Core/TestFieldView.cpp:47`）<br>`CaseDataForwardsToL0View`（`tests/Unit/Field/TestFieldCore.cpp:60`）<br>`CaseXfDofMap_Count_ReportsFieldSetWidth`（`tests/Unit/Mesh/TestMesh.cpp:624`） | 候选一/二覆盖 **L0 场视图契约**（绑定/取数/转发）；候选三覆盖**场族宽度与自由度计数**（tests/Unit/Mesh/TestMesh.cpp:627）⇒ 「节点场长度 = `XfDofMap_Count`」**已部分覆盖**；但**三位置分类**（`XF_LOC_CENT`/`XF_LOC_GP`）在 tests/ 内仍 0 命中 ⇒ 未覆盖。沿用 cov_refresh_stable.md:173 | `CaseFieldNodeSemantics` ⇒ 节点场长度 = `XfDofMap_Count`；三位置分类（`XF_LOC_NODE/CENT/GP`）语义被单测覆盖 | `grep -rn 'void CaseBindAndView()' tests/ --include=*.cpp` |
| F9-02 | `TestL4_Field_GPNotResident` | `XF_LOC_CENT`/`XF_LOC_GP` 语义；GP 不常驻（内存论证见 `Field.h` 头注） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中。沿用 cov_refresh_stable.md:174 | `CaseFieldGpNotResident` ⇒ `XF_LOC_CENT`/`XF_LOC_GP` 语义；GP 不常驻（内存论证见 `Field.h` 头注） | `grep -rnE -e 'XF_LOC_CENT' -e 'XF_LOC_GP' tests/ --include=*.cpp` |
| F9-03 | `TestL9_GPField_ConsistentAveraging` | 积分点场可导出且与单元内插值一致（守恒求和） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中（公共头有 `XfDerived_*` 4 个入口）⇒ 积分点场派生零断言。沿用 cov_refresh_stable.md:175 | `CaseGpFieldConsistentAveraging` ⇒ 积分点场可导出且与单元内插值一致（守恒求和） | `grep -rnE -e 'XfDerived_' tests/ --include=*.cpp` |
| F9-04 | `TestL9_Path_Sampling` | 路径取样：直线路径上的场插值 vs 单元内解析插值 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；公共面无路径取样入口。沿用 cov_refresh_stable.md:176 | `CasePathSampling` ⇒ 路径取样：直线路径上的场插值 vs 单元内解析插值 | `grep -rnE -e 'XfDerived_' -e 'PathSampl' tests/ --include=*.cpp` |
| F9-05 | `TestL9_Frames_Roundtrip` | 帧序列写出与回读一致（自描述格式） | **部分重指** | `CaseRoundTripAndDeterminism`（`tests/Unit/Post/TestResultModel.cpp:351`） | 候选验的是 **`XfCycleSpectrum` 结构体**的 memcpy 往返（:357 memcmp + 语义字段逐项回读），**不是**帧序列写出/回读；`XfResult_` 在 tests/ 内 0 命中。沿用 cov_refresh_stable.md:177 | `CaseFramesRoundtrip` ⇒ 帧序列写出与回读一致（自描述格式） | `grep -rn 'void CaseRoundTripAndDeterminism()' tests/ --include=*.cpp` |
| F9-06 | `TestL9_EnergyBalance` | 能量平衡检查：内功 = 应变能 + 外功 + 耗散（残差 ≤1e-8 相对） | **部分重指** | `CaseNonConvergedFault`（`tests/Unit/Solver/TestTransient.cpp:273`） | ⚠ **本行命令实返 8 处**（**全部**是 `XfTransient_AskEnergy` = **族级**能量接口：`tests/Unit/Solver/TestTransient.cpp`）⇒ 而 `XfResult_EnergyCheck` / `XfMatl_EnergyCheck` **各 0 命中**（实测）⇒ ⇒ **结果库级**能量平衡零断言（现有只到**族级**能量）。沿用 cov_refresh_stable.md:178 | `CaseEnergyBalanceResidual` ⇒ 能量平衡检查：内功 = 应变能 + 外功 + 耗散（残差 ≤1e-8 相对） | `grep -rnE -e 'XfResult_EnergyCheck' -e 'XfMatl_EnergyCheck' -e 'XfTransient_AskEnergy' tests/ --include=*.cpp` |
| F9-07 | `TestL9_ContactDiag_Export` | 接触诊断：每步最大穿透、激活面积、平均压力可导出 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 接触诊断导出零断言。沿用 cov_refresh_stable.md:179 | `CaseContactDiagExport` ⇒ 接触诊断：每步最大穿透、激活面积、平均压力可导出 | `grep -rnE -e 'XfContact_AskStats' tests/ --include=*.cpp` |
| F9-08 | `TestL9_ResultDb_Addressable` | 结果数据库：按帧/按场寻址 O(1)；并发只读 | **部分重指** | `CaseLayout`（`tests/Unit/Post/TestResultModel.cpp:296`）<br>`CaseCapacity`（`tests/Unit/Post/TestResultModel.cpp:316`）<br>`CaseThreePaths`（`tests/Unit/Post/TestResultModel.cpp:466`） | ⚠ **择一依据**：这三个候选**全部**验的是 `XfCycleSpectrum` 结构体（布局/容量/三条路径），**不是**结果数据库寻址 ⇒ 只能作**旁证**（Post 层确有单测存在），不能作锚。沿用 cov_refresh_stable.md:180 | `CaseResultDbAddressable` ⇒ 结果数据库：按帧/按场寻址 O(1)；并发只读 | `grep -rn 'void CaseLayout()' tests/ --include=*.cpp` |
| F9-09 | `TestL9_Export_Roundtrip` | 导出：VTK/CSV/JSON 三格式往返一致（浮点按位数保真） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 导出零断言。沿用 cov_refresh_stable.md:181 | `CaseExportRoundtrip` ⇒ 导出：VTK/CSV/JSON 三格式往返一致（浮点按位数保真） | `grep -rnE -e 'XfResultIO_' -e 'XfStream_' tests/ --include=*.cpp` |
| F9-10 | `TestL9_Derived_Mises` | 派生量：von Mises、主应力（特征值）、安全系数逐点对照手算 | **部分重指** | `CaseTensorInvariants`（`tests/Unit/Math/TestMath.cpp:477`）<br>`CaseInvariantContract`（`tests/Unit/Math/TestTensor.cpp:68`）<br>`CaseEigenKnownSpectrum`（`tests/Unit/Math/TestTensor.cpp:278`） | ⚠ **择一依据**：候选一/二验 `XfTensor_EquivalentStress`（等效应力 ⇒ Mises 家族量，:492）与不变量；候选三验**主应力 = 特征值**。三者都在 **L2 Math** 层，**不是** `Post/Derived` 的逐点派生量；安全系数无断言。`Mises` 字面在 tests/ 内 0 命中 | `CaseDerivedMisesPointwise` ⇒ 派生量：von Mises、主应力（特征值）、安全系数逐点对照手算 | `grep -rn 'void CaseTensorInvariants()' tests/ --include=*.cpp` |
| F9-11 | `TestL9_FieldInterpolate_Linear` | 场插值/投影：跨单元线性插值与解析线性场一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 场插值/投影零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rnF 'Interp'`（**大写 I**，区分大小写）实测 **4** 处命中，**全部**是疲劳族 `CaseInterpolation` 的寿命查表插值）。沿用 cov_refresh_stable.md:183 | `CaseFieldInterpolateLinear` ⇒ 场插值/投影：跨单元线性插值与解析线性场一致 | `grep -rnE -e 'XfDerived_' -e 'XfDofPerm_' -e 'XfDofSubset_' tests/ --include=*.cpp` |
| F9-12 | `—` | 明确不做（§16.1）：可视化与 Web 查看器属展示层；XF 写标准格式由外部工具消费 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.1 可视化/Web 查看器） | — | `grep -n 'F9-12' txt/XF/18_功能覆盖矩阵.md` |
| F9-13 | `TestT4_ConvergenceHistory` | 收敛历史：每增量残差/能量/接触状态可导出并可快照 | **部分重指** | `CaseRuleTableCoversAllCodes`（`tests/Unit/Solver/TestConvergence.cpp:179`）<br>`CaseFaultIsReadOnly`（`tests/Unit/Solver/TestConvergence.cpp:771`） | 候选验的是**收敛规则表语义**与 fault 只读性，非历史导出。沿用 cov_refresh_stable.md:185 | `CaseConvergenceHistorySnapshot` ⇒ 收敛历史：每增量残差/能量/接触状态可导出并可快照 | `grep -rn 'void CaseRuleTableCoversAllCodes()' tests/ --include=*.cpp` |
| F9-14 | `TestL9_Report_Template` | 自动报告：模板化输出含收敛、GCI、不确定度（17 篇 §9 口径） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 自动报告零断言（`CaseReport`（tests/Unit/Linalg/TestSolve.cpp:792）是**求解器报告**，非模板化报告）；公共面无报告生成入口。沿用 cov_refresh_stable.md:186 | `CaseReportTemplate` ⇒ 自动报告：模板化输出含收敛、GCI、不确定度 | `grep -rnE -e '^void Case[A-Za-z0-9_]*ReportTemplate' -e '^void Case[A-Za-z0-9_]*AutoReport' tests/ --include=*.cpp` |

### 4.10 F10 优化（10 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F10-01 | `TestL10_TopoOpt_SIMP` | SIMP 拓扑优化：悬臂梁经典算例目标体积下柔度单调下降；每迭代耗时 ≤ 单次静力 2.5× | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；`src/Solver/Optimization/Stub.cpp` 是桩 ⇒ 拓扑优化零断言 | `CaseTopoOptSimp` ⇒ SIMP 拓扑优化：悬臂梁经典算例目标体积下柔度单调下降；每迭代耗时 ≤ 单次静力 2.5× | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-02 | `TestL10_SizeOpt_Analytic` | 尺寸优化：单变量解析可解问题的最优尺寸与解析一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 尺寸优化零断言 | `CaseSizeOptAnalytic` ⇒ 尺寸优化：单变量解析可解问题的最优尺寸与解析一致 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-03 | `TestL10_ShapeOpt_AdjointGradient` | 形状优化：灵敏度伴随梯度 vs 中心差分相对误差 ≤1e-5 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 形状优化零断言 | `CaseShapeOptAdjointGradient` ⇒ 形状优化：灵敏度伴随梯度 vs 中心差分相对误差 ≤1e-5 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-04 | `TestL10_MultiLoad_MaxCase` | 多工况：最坏工况驱动的解对全部工况可行 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 多工况优化零断言 | `CaseMultiLoadMaxCase` ⇒ 多工况：最坏工况驱动的解对全部工况可行 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-05 | `TestL10_ParamId_Recover` | 参数辨识：由响应反推参数与真值误差 ≤1%（无噪声情形） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 参数辨识零断言 | `CaseParamIdRecover` ⇒ 参数辨识：由响应反推参数与真值误差 ≤1%（无噪声情形） | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-06 | `TestL10_Adjoint_GradCheck` | 伴随法敏感性：一次求解得全场灵敏度，与有限差分一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 伴随灵敏度零断言（`XfOpt_AskSens` 是伴随结果的唯一公共入口） | `CaseAdjointGradCheck` ⇒ 伴随法敏感性：一次求解得全场灵敏度，与有限差分一致 | `grep -rnE -e 'XfOpt_AskSens' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-07 | `TestL10_DiscreteOpt` | 离散变量（截面型材库）搜索最优且给出可行解 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 离散优化零断言 | `CaseDiscreteOpt` ⇒ 离散变量（截面型材库）搜索最优且给出可行解 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-08 | `TestL10_Robust_Reliability` | 稳健性：分布不确定性下的可靠度估计单调（更安全的设计可靠度更高） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 稳健性/可靠度零断言 | `CaseRobustReliability` ⇒ 稳健性：分布不确定性下的可靠度估计单调（更安全的设计可靠度更高） | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-09 | `TestL10_Manufact_Constraint` | 铸造约束（最小尺寸/拔模）生效且结果可制造 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 制造约束零断言 | `CaseManufactConstraint` ⇒ 铸造约束（最小尺寸/拔模）生效且结果可制造 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |
| F10-10 | `TestL10_Projection_Valid` | 投影/平滑后场仍满足结构性能判据，且最小特征尺寸达标 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 投影/平滑零断言 | `CaseProjectionValid` ⇒ 投影/平滑后场仍满足结构性能判据，且最小特征尺寸达标 | `grep -rnE -e 'XfOpt_' -e 'XfSurrogate_' tests/ --include=*.cpp` |

### 4.11 F11 疲劳（10 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F11-01 | `TestL11_SN_Cantilever` | S-N：悬臂梁疲劳应力幅 vs 解析；寿命查表插值单调 | **部分重指** | `CaseInterpolation`（`tests/Unit/Solver/TestFatigue.cpp:176`）<br>`CaseDamageMonotonic`（`tests/Unit/Solver/TestFatigue.cpp:291`） | 「寿命查表插值单调」**已实测**；「悬臂梁疲劳应力幅 vs 解析」无 FE 应力幅来源。沿用 cov_refresh_stable.md:198 | `CaseSnCantileverStressAmplitude` ⇒ S-N：悬臂梁疲劳应力幅 vs 解析；寿命查表插值单调 | `grep -rn 'void CaseInterpolation()' tests/ --include=*.cpp` |
| F11-02 | `TestL11_EpsilonN_CoffinManson` | ε-N：低周区 Coffin-Manson 外推与解析一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ Coffin-Manson 外推零断言；`XF_FAT_EPSN` 档位虽被断言，但断言的是**能力边界**（返 `XF_NOT_IMPLEMENTED`，tests/Unit/Solver/TestFatigue.cpp:492/:817）。沿用 cov_refresh_stable.md:199 | `CaseEpsilonNCoffinManson` ⇒ ε-N：低周区 Coffin-Manson 外推与解析一致 | `grep -rnE -e 'Coffin' tests/ --include=*.cpp` |
| F11-03 | `TestL11_Rainflow_Counting` | 雨流计数：给定载荷历程的循环点识别与手算一致 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 本行命令实返 **1** 处 = `CaseEnumDiscipline` 的**枚举纪律**断言（`XF_CYCLEM_RAINFLOW`，tests/Unit/Post/TestResultModel.cpp:342）⇒ **雨流计数算法零断言**（⚠ 字面**区分大小写**：`grep -rnF 'RAINFLOW'` 命中 **1** 处，`grep -rnF 'Rainflow'` 命中 **0** 处 ⇒ 本行命令取**大写**字面）。沿用 cov_refresh_stable.md:200 | `CaseRainflowCounting` ⇒ 雨流计数：给定载荷历程的循环点识别与手算一致 | `grep -rnE -e 'RAINFLOW' tests/ --include=*.cpp` |
| F11-04 | `TestL11_Weld_SCFConverged` | 焊接：应力集中因子（SCF）与网格细化无关（外插验证） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ SCF 外插零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rnF 'weld'`（区分大小写）实测 **1** 处命中 = 疲劳曲线的**焊接喉厚配置字段** `cfg.weldThroat`，tests/Unit/Solver/TestFatigue.cpp:159）。沿用 cov_refresh_stable.md:201 | `CaseWeldScfConverged` ⇒ 焊接：应力集中因子（SCF）与网格细化无关（外插验证） | `grep -rnE -e 'XF_FAT_WELD' -e 'SCF' tests/ --include=*.cpp` |
| F11-11 | `TestL11_CrackGrowth_Paris` | 裂纹扩展：Paris 律 da/dN-N 曲线 vs 积分解析 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 裂纹扩展零断言。沿用 cov_refresh_stable.md:202 | `CaseCrackGrowthParis` ⇒ 裂纹扩展：Paris 律 da/dN-N 曲线 vs 积分解析 | `grep -rnE -e 'XF_FAT_CRACK' -e 'Paris' tests/ --include=*.cpp` |
| F11-06 | `TestL11_TMF_PhaseEffect` | TMF：同相位/异相位加载寿命比在文献区间 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ TMF 零断言。沿用 cov_refresh_stable.md:203 | `CaseTmfPhaseEffect` ⇒ TMF：同相位/异相位加载寿命比在文献区间 | `grep -rnE -e 'XF_FAT_TMF' tests/ --include=*.cpp` |
| F11-07 | `TestL11_RandomFatigue_Miner` | 随机振动：应力谱密度的 Miner 累积损伤与解析一致 | **部分重指** | `CaseDamageAndLife`（`tests/Unit/Solver/TestFatigue.cpp:226`）<br>`CaseDamageMonotonic`（`tests/Unit/Solver/TestFatigue.cpp:291`）<br>`CaseDamageOverload`（`tests/Unit/Solver/TestFatigue.cpp:315`）<br>`CaseLifeSpectrumInvalid`（`tests/Unit/Solver/TestFatigue.cpp:902`） | 「Miner 累积损伤」**已实测**（闭式反解 + 单调 + 过载）；「**应力谱密度（PSD）**路径的 Miner 累积」无断言。沿用 cov_refresh_stable.md:204 | `CaseRandomFatigueMinerPsd` ⇒ 随机振动：应力谱密度的 Miner 累积损伤与解析一致 | `grep -rn 'void CaseDamageAndLife()' tests/ --include=*.cpp` |
| F11-08 | `TestL11_RemainingLife` | 剩余寿命：损伤 >1 须报失效并给剩余寿命估计 | **部分重指** | `CaseLifeNotComputable`（`tests/Unit/Solver/TestFatigue.cpp:872`）<br>`CaseLifeVerdictConverged`（`tests/Unit/Solver/TestFatigue.cpp:1029`）<br>`CaseLifeVerdictNotComputable`（`tests/Unit/Solver/TestFatigue.cpp:1080`） | 三态判定（收敛/不可算/失效）**已实测**；「剩余寿命**估计**的数值口径」未单列。沿用 cov_refresh_stable.md:205 | `CaseRemainingLifeEstimate` ⇒ 剩余寿命：损伤 >1 须报失效并给剩余寿命估计 | `grep -rn 'void CaseLifeVerdictConverged()' tests/ --include=*.cpp` |
| F11-09 | `TestL11_MeanStress_Corrections` | 平均应力修正： Goodman 与 Soderberg 两条线交于 S-N 曲线 | **部分重指** | `CaseLifeThreeTiers`（`tests/Unit/Solver/TestFatigue.cpp:634`）<br>`CaseLifeSelectedCorrection`（`tests/Unit/Solver/TestFatigue.cpp:692`）<br>`CaseLifePartialStrength`（`tests/Unit/Solver/TestFatigue.cpp:728`） | 三档寿命与**独立复算**期望值逐位对照（相对误差 ≤1e-12）+ 保守性区间已实测；「两线交于 S-N 曲线」的**几何性质**未直接断言。沿用 cov_refresh_stable.md:206 | `CaseMeanStressCorrectionsIntersection` ⇒ 平均应力修正：Goodman 与 Soderberg 两条线**交于** S-N 曲线 | `grep -rn 'void CaseLifeThreeTiers()' tests/ --include=*.cpp` |
| F11-10 | `TestL11_CriticalPlane_PureShear` | 多轴临界平面：纯剪切工况 Fatemi-Socie 参数不出现（非物理） | **部分重指** | `CaseCriticalPlaneShear`（`tests/Unit/Solver/TestFatigue.cpp:367`） | 纯剪切工况**已断言**；但判定标准点名的「**Fatemi-Socie**」模型名**全仓 0 命中** ⇒ 模型口径待核。沿用 cov_refresh_stable.md:207 | `CaseCriticalPlaneFatemiSocie` ⇒ 多轴临界平面：纯剪切工况 Fatemi-Socie 参数不出现（非物理） | `grep -rn 'void CaseCriticalPlaneShear()' tests/ --include=*.cpp` |

### 4.12 F12 平台与运行时（14 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F12-01 | `TestG8_Determinism_SMP` | SMP：并行效率 `E(8) ≥ 0.65`（17 篇 B-25），且结果 `BITWISE` 一致 | **部分重指** | `CaseConcurrentViaXfApi`（`tests/Unit/Core/TestConcurrency.cpp:383`）<br>`CaseConcurrentViaStd`（`tests/Unit/Core/TestConcurrency.cpp:390`） | 候选验**真并发 + 归约精确 + 交接零违规**（:350/:366/:373），但**无并行效率 E(8) 指标**、无「8 域逐位一致」 | `CaseSmpParallelEfficiency` ⇒ SMP：并行效率 `E(8) ≥ 0.65`；结果 `BITWISE` 一致 | `grep -rn 'void CaseConcurrentViaXfApi()' tests/ --include=*.cpp` |
| F12-02 | `TestG8_Determinism_Dist` | 分布式：`XfField_HaloExchange` 的 comm 路径落地；域数 1/2/4 逐位一致（G8） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 2 处命中（tests/Unit/Field/TestFieldCore.cpp:141-142）断言 `XfField_HaloExchange` 返 `XF_NOT_IMPLEMENTED` ⇒ **反向证据** ⇒ 分布路径零断言；⚠ **订正 cov_refresh_stable.md:130**（该件原记「halo 在 tests/ 内零命中」，已过时） | `CaseHaloExchangeDistributed` ⇒ `XfField_HaloExchange` 的 comm 路径落地；域数 1/2/4 逐位一致（G8） | `grep -rnF 'Halo' tests/ --include=*.cpp` |
| F12-03 | `TestG8_CheckpointRestart` | 检查点重启 ≡ 一次跑完（`BITWISE`，16 篇 D-06） | **部分重指** | `CaseRestart`（`tests/Unit/Solver/TestAnalysis.cpp:851`） | ⚠ **择一依据**：候选验的是 `XfStep_Restart` 的**增量索引合法性**（:861 合法 0、:862/:863 非法 1/−1、:867 销毁后失效），**不是**检查点-重启逐位一致 ⇒ 只能作**弱旁证** | `CaseCheckpointRestartBitwise` ⇒ 检查点重启 ≡ 一次跑完（`BITWISE`） | `grep -rn 'void CaseRestart()' tests/ --include=*.cpp` |
| F12-04 | `TestL12_Batch_Isolation` | 批处理：多作业串行执行互不污染（全局状态隔离断言） | **部分重指** | `CaseCrossAnalysisIsolation`（`tests/Unit/Solver/TestTransient.cpp:411`）<br>`CaseCrossAnalysisIsolation`（`tests/Unit/Solver/TestHeat.cpp:500`）<br>`CaseCrossAnalysisIsolation`（`tests/Unit/Solver/TestSpectral.cpp:459`）<br>`CaseCrossAnalysisIsolation`（`tests/Unit/Solver/TestFluid.cpp:597`） | ⚠ **择一依据**：四个候选同名，**跨 4 个套件各一份**（同名不同义风险）⇒ 重指必须写 `file:line` 才能定位；且它们验的是**同进程跨分析**隔离，不是**多作业批处理**隔离 | `CaseBatchIsolation` ⇒ 批处理：多作业串行执行互不污染（全局状态隔离断言） | `grep -rn 'void CaseCrossAnalysisIsolation()' tests/ --include=*.cpp` |
| F12-05 | `TestL12_Monitor_Callbacks` | 监控：进度/内存峰值/诊断计数可订阅（`XfMem_Stats` 对账） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 监控/订阅零断言 | `CaseMonitorCallbacks` ⇒ 监控：进度/内存峰值/诊断计数可订阅（`XfMem_Stats` 对账） | `grep -rnE -e 'XfSession_' -e 'XfReg_Subscribe' tests/ --include=*.cpp` |
| F12-06 | `TestL0_Diag_CountMatches` | 日志：状态码序列 + 严重级完整；`XfDiag_Count` 与日志条数一致 | **部分重指** | `CaseDiag`（`tests/Unit/TestCore.cpp:286`） | 候选断言 `XfDiag_Count` 返回值（该用例内 `XfDiag_Count(&f,&s,&w)` 三个计数 + `w >= 1` 断言）与 `XfDiag_Report` 正负路径，**未**做「计数 == 日志条数」对账 ⇒ 弱旁证 | `CaseDiagCountMatchesLog` ⇒ 日志：状态码序列 + 严重级完整；`XfDiag_Count` 与日志条数一致 | `grep -rn 'void CaseDiag()' tests/ --include=*.cpp` |
| F12-07 | `TestL9_BigResult_ChunkedWrite` | 大结果集：分帧写出，峰值内存与总结果量解耦 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 分帧写出零断言 | `CaseBigResultChunkedWrite` ⇒ 大结果集：分帧写出，峰值内存与总结果量解耦 | `grep -rnE -e 'XfResult_' -e 'XfResultIO_' tests/ --include=*.cpp` |
| F12-08 | `TestL12_CoSim_Adapter` | 共仿真：外部求解器数据经适配层映射为 `XfField`，接口稳定 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 共仿真适配层零断言 | `CaseCoSimAdapter` ⇒ 共仿真：外部求解器数据经适配层映射为 `XfField`，接口稳定 | `grep -rnE -e 'XfCosi_' tests/ --include=*.cpp` |
| F12-09 | `TestL12_ParamStudy_Repeatable` | 参数化研究：同一模型 N 次改参数求解，结果独立且可复现 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 参数化研究零断言（⚠ 下列计数**非本行命令**：本行命令实返 **0** 处；另以 `grep -rniF 'sweep'`（**不区分大小写**）实测 **14** 处命中，**全部**是数值基准的 **JacobiSweep** / `amgSweep` 等**迭代参数**） | `CaseParamStudyRepeatable` ⇒ 参数化研究：同一模型 N 次改参数求解，结果独立且可复现 | `grep -rnE -e '^void Case[A-Za-z0-9_]*ParamStudy' -e '^void Case[A-Za-z0-9_]*ParamId' -e '^void Case[A-Za-z0-9_]*Sweep' tests/ --include=*.cpp` |
| F12-10 | `TestL12_ModelStore_Roundtrip` | 模型库：序列化往返后网格/材料/边界条件逐项相等 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 模型库序列化零断言 | `CaseModelStoreRoundtrip` ⇒ 模型库：序列化往返后网格/材料/边界条件逐项相等 | `grep -rnE -e 'XfModelIO_' tests/ --include=*.cpp` |
| F12-11 | `—` | 明确不做（§16.1）：许可证与商业配额不属内核职责；XF 只提供内存配额与诊断计数作为技术手段 | **不适用（`—`）** | —（锚列为 `—`，**明确不做** ⇒ 不需要锚） | 锚列为 `—`（**明确不做**，§16.1 许可证与商业配额） | — | `grep -n 'F12-11' txt/XF/18_功能覆盖矩阵.md` |
| F12-12 | `TestL12_CLI_EndToEnd` | CLI：命令行可完成建模→求解→导出全链，退出码反映状态（0/非 0） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ CLI 全链零断言 | `CaseCliEndToEnd` ⇒ CLI：命令行可完成建模→求解→导出全链，退出码反映状态（0/非 0） | `grep -rnE -e 'XfStream_' -e 'XfSession_' tests/ --include=*.cpp` |
| F12-13 | `TestL12_FaultInjection_Recover` | 故障注入：进程中断后从检查点恢复得到 `BITWISE` 相同结果 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 检查点/恢复零断言 | `CaseFaultInjectionRecover` ⇒ 故障注入：进程中断后从检查点恢复得到 `BITWISE` 相同结果 | `grep -rnE -e 'XfSession_SaveCheckpoint' -e 'XfSession_Restart' -e 'XfSession_AskCheckpoint' tests/ --include=*.cpp` |
| F12-14 | `TestBench_Smoke` | `xf_bench` 可构建并生成 `docs/BENCH/current-bench.txt`（17 篇 A-201 清偿） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中；相近物是 ctest 目标 `gate_bench_selftest`（`tools/benchgate.py --selftest`），**不是** `tests/` 内的 `Case*` | `CaseBenchSmoke` ⇒ `xf_bench` 可构建并生成 `docs/BENCH/current-bench.txt` | `grep -rnF 'xf_bench' tests/ --include=*.cpp` |

### 4.13 F13 生态与可移植性（10 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F13-01 | `TestABI_CCompile_Snippet` | C API 全族可被 C 编译器（不经 C++）编译链接 | **部分重指** | `CaseVersionMatchesHeader`（`tests/Unit/TestCore.cpp:358`） | 候选只做**版本宏对账**（该用例内 major/minor/patch 三条 + `XF_ABI_VERSION` 一条）；「C 编译器实际编译链接」无 `Case*` 断言（ctest `gate_abi` 是另一条路径） | `CaseAbiCCompileSnippet` ⇒ C API 全族可被 C 编译器（不经 C++）编译链接 | `grep -rn 'void CaseVersionMatchesHeader()' tests/ --include=*.cpp` |
| F13-02 | `TestLint_NoCppInPublicHeader` | `xf::` 内部 API 仅在 `src/` 使用，公共头零 C++ 内部符号（lint 判据） | **部分重指** | `CaseLint`（`tests/Gate/TestGateCounterexamples.cpp:303`） | 候选是 **lint 规则的阳性对照**（:307 判 L001、:326 判 L003）⇒ 证明「规则会红」，**不是**对**真实**公共头树的断言 | `CaseNoCppInPublicHeader` ⇒ `xf::` 内部 API 仅在 `src/` 使用，公共头零 C++ 内部符号 | `grep -rn 'void CaseLint()' tests/ --include=*.cpp` |
| F13-03 | `TestF13_Script_Parity` | 脚本建模与 C API 建模结果 `BITWISE` 相同（脚本只是包装，不引入语义） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 脚本建模零断言 | `CaseScriptParity` ⇒ 脚本建模与 C API 建模结果 `BITWISE` 相同（脚本只是包装） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Script' tests/ --include=*.cpp` |
| F13-04 | `TestABI_OldPlugin_Loads` | vtable 只增不改：新增方法后旧插件二进制可继续加载（ABI 快照零漂移验证） | **部分重指** | `CaseVersionMatchesHeader`（`tests/Unit/TestCore.cpp:358`） | 候选只做版本宏对账；「旧插件二进制可加载」无 `Case*` 断言（ctest `gate_abi` 走另一条路径） | `CaseAbiOldPluginLoads` ⇒ vtable 只增不改：新增方法后旧插件二进制可继续加载（ABI 快照零漂移验证） | `grep -rn 'void CaseVersionMatchesHeader()' tests/ --include=*.cpp` |
| F13-05 | `TestL6_UserMaterial_Parity` | 用户材料经 vtable 注册，与内置材料同输入 `BITWISE` 相同 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 用户材料 vtable 零断言；`CaseUserVtableReplace`（tests/Unit/Linalg/TestPrecond.cpp:842）是**预条件子** vtable，语义不同 ⇒ 不可作锚 | `CaseUserMaterialParity` ⇒ 用户材料经 vtable 注册，与内置材料同输入 `BITWISE` 相同 | `grep -rnE -e 'XfMatl_Register' -e 'XfMatl_AskVtable' tests/ --include=*.cpp` |
| F13-06 | `TestL5_UserElem_Quality` | 用户单元：求积权重和 = 体积；刚度阵对称正定 | **部分重指** | `CaseQuadGauss`（`tests/Unit/Math/TestMath.cpp:770`）<br>`CaseQuadSimplex`（`tests/Unit/Math/TestMath.cpp:851`） | 候选验**通用求积规则**（:780 Σw=2、:870 Σw=1）⇒ 「权重和 = 体积」的方法论已具备，但**用户单元族**无断言（`XfElem_AskInfo` 只覆盖 2 族） | `CaseUserElemQuality` ⇒ 用户单元：求积权重和 = 体积；刚度阵对称正定 | `grep -rn 'void CaseQuadGauss()' tests/ --include=*.cpp` |
| F13-07 | `TestL13_SolverBackend_Parity` | 后端替换：同一矩阵经不同后端求解，解差 ≤ 容差 | **部分重指** | `CaseSingularCrossFamily`（`tests/Numeric/TestSolverAgreement.cpp:802`）<br>`CaseSpMVBitwiseVsRaw`（`tests/Unit/Linalg/TestOperHandle.cpp:300`） | ⚠ **择一依据**：候选一验**稀疏族 vs 稠密族**对账，候选二验 **SpMV vs 原始算法**逐位一致 ⇒ 两者都是「实现路径」对账，**不是**「后端注册/替换」对账 ⇒ 只能作方法论旁证 | `CaseSolverBackendParity` ⇒ 后端替换：同一矩阵经不同后端求解，解差 ≤ 容差 | `grep -rn 'void CaseSingularCrossFamily()' tests/ --include=*.cpp` |
| F13-08 | `TestL9_ExporterPlugin` | 导出器扩展：新导出器注册不影响既有格式输出 | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 导出器/后端插件注册零断言 | `CaseExporterPlugin` ⇒ 导出器注册：新导出器注册不影响既有格式输出 | `grep -rnE -e 'XfReg_Register' -e 'XfReg_LoadPlugin' -e 'XfBackend_Register' -e 'XfBackend_LoadPlugin' tests/ --include=*.cpp` |
| F13-09 | `TestL0_DiagSink_Counting` | sink 收到的记录数与计数一致 | **部分重指** | `CaseDiag`（`tests/Unit/TestCore.cpp:286`） | 候选断言 `XfDiag_Count`（该用例内 `XfDiag_Count` 调用）与 `XfDiag_Report`（该用例内正负路径两条），**未验 sink**（`XfDiag_SetSink` 在 tests/ 内 0 命中）⇒ 弱旁证 | `CaseDiagSinkCounting` ⇒ `XfDiag_SetSink`/`XfDiag_Count` 契约：sink 收到的记录数与计数一致 | `grep -rn 'void CaseDiag()' tests/ --include=*.cpp` |
| F13-10 | `TestDocs_ExamplesCompile` | 示例工程可从文档复制运行（示例即测试，失败即门禁红） | **待建** | —（`tests/` 内**无**实测存在的对应 `Case*`） | 0 命中 ⇒ 示例工程零断言（`docs` 在 tests/ 内的多处命中全是**注释里的路径引用**，非示例夹具） | `CaseDocsExamplesCompile` ⇒ 示例工程可从文档复制运行（示例即测试，失败即门禁红） | `grep -rnE -e '^void Case[A-Za-z0-9_]*Example' -e '^void Case[A-Za-z0-9_]*Docs' tests/ --include=*.cpp` |

### 4.14 F0 底座（10 行）

| 编号 | 现锚 | 判定标准（摘要） | 处置 | 候选真实锚（实测 `file:line`） | 择一依据 · 备注 | 待建用例（拟名 ⇒ 断言内容） | 复算命令 |
|---|---|---|---|---|---|---|---|
| F0-01 | `TestL0_Status_Segments` | 段号唯一、未知码按 SERIOUS、0 恒为成功 | **重指** | `CaseStatus`（`tests/Unit/TestCore.cpp:53`）<br>`CaseStatusText`（`tests/Unit/TestCore.cpp:173`） | 段号/严重级/字符串化 + 未知码→SERIOUS + `XF_OK==0` **已实测**；「段号唯一」无独立断言。沿用 cov_refresh_stable.md:124 | — | `grep -rn 'void CaseStatus()' tests/ --include=*.cpp` |
| F0-02 | `TestL0_Handle_Generation` | 世代失配 → `XF_STALE_HANDLE` | **部分重指** | `CaseHandle`（`tests/Unit/TestCore.cpp:229`） | 候选只测位域解析与 `XF_HANDLE_VALID`，**无**世代失配断言 ⇒ 弱旁证。沿用 cov_refresh_stable.md:125 | `CaseHandleGenerationStale` ⇒ 世代失配 → `XF_STALE_HANDLE` | `grep -rn 'void CaseHandle()' tests/ --include=*.cpp` |
| F0-03 | `TestL0_Mem_QuotaAndPeak` | 配额超限 → `XF_OOM`；`XfMem_ResetPeak` 后峰值重置 | **部分重指** | `CaseAmgEstimateMemory`（`tests/Unit/Linalg/TestPrecondAmg.cpp:820`）<br>`CasePairingAndPeak`（`tests/Unit/Core/TestMemSized.cpp:214`）<br>`CaseMem`（`tests/Unit/TestCore.cpp:248`） | ⚠ **择一依据**：`CaseAmgEstimateMemory` 内含 `XfMem_ResetPeak()`（:867）+ `peak1 == peak0`（:894）⇒ 是**唯一**实测到峰值重置语义的用例；`CasePairingAndPeak` 验 peak ≥ live（:229）；`CaseMem` 验基本分配/对齐/Reset。「配额超限 → `XF_OOM`」**无**断言（`XfMem_Quota`/`XfMem_SetLimit` 全仓 0 命中）。沿用 cov_refresh_stable.md:126 | `CaseMemQuotaOom` ⇒ 配额超限 → `XF_OOM`；`XfMem_ResetPeak` 后峰值重置 | `grep -rn 'void CaseAmgEstimateMemory()' tests/ --include=*.cpp` |
| F0-04 | `TestL0_Diag_MacroSemantics` | 断言失败返回状态码而非崩溃 | **部分重指** | `CaseDiag`（`tests/Unit/TestCore.cpp:286`） | 候选只覆盖 `XfDiag_FillText`/`XfDiag_Report`；三个断言宏 `XF_CHECK` / `XF_PROPAGATE` / `XF_UNREACHABLE` 在 tests/ 内**各 0 命中**（逐个实测）。沿用 cov_refresh_stable.md:127 | `CaseDiagMacroSemantics` ⇒ `XF_CHECK`/`XF_PROPAGATE`/`XF_UNREACHABLE`：断言失败返回状态码而非崩溃 | `grep -rn 'void CaseDiag()' tests/ --include=*.cpp` |
| F0-05 | `TestG8_Pool_Determinism` | 域数改变结果 `BITWISE` 相同（G8） | **部分重指** | `CaseConcurrentViaXfApi`（`tests/Unit/Core/TestConcurrency.cpp:383`）<br>`CaseConcurrentViaStd`（`tests/Unit/Core/TestConcurrency.cpp:390`） | 候选验**线程并发 + 归约精确**；「域数改变结果逐位相同」无断言（`ForEach` 只以 1 域调用）。沿用 cov_refresh_stable.md:128 | `CasePoolDomainBitwise` ⇒ `XfPool`/`XfParallelConfig`：域数改变结果 `BITWISE` 相同（G8） | `grep -rn 'void CaseConcurrentViaXfApi()' tests/ --include=*.cpp` |
| F0-06 | `TestL2_Mat_PatternStable` | 模式建立后 `Assemble` 不改变 nnz；对称性抽样检出谎报 | **部分重指** | `CaseCreatePatternNegative`（`tests/Unit/Linalg/TestSparse.cpp:322`）<br>`CaseSymmetry`（`tests/Unit/Linalg/TestSparse.cpp:609`）<br>`CaseOrderingDeterminism`（`tests/Unit/Linalg/TestSparse.cpp:646`） | ⚠ **择一依据**：候选一验模式建立负路径；候选二/三验对称性与排序确定性。**无一条**做「模式 nnz 前后比对」⇒ 弱旁证。沿用 cov_refresh_stable.md:129 | `CaseMatPatternStable` ⇒ 模式建立后 `Assemble` 不改变 nnz；对称性抽样检出谎报 | `grep -rn 'void CaseCreatePatternNegative()' tests/ --include=*.cpp` |
| F0-07 | `TestL4_Field_HaloOrdered` | halo 交换后重叠区逐位一致，乱序发送结果不变 | **部分重指** | `CaseStubFailureSemantics`（`tests/Unit/Field/TestFieldCore.cpp:113`） | 2 处命中（tests/Unit/Field/TestFieldCore.cpp:141-142）断言 `XfField_HaloExchange` 返 `XF_NOT_IMPLEMENTED` ⇒ **反向证据**（halo 未实现），非正向锚；⚠ **订正 cov_refresh_stable.md:130**（该件原记「halo 在 tests/ 内零命中」，已过时） | `CaseHaloOverlapBitwise` ⇒ halo 交换后重叠区逐位一致；乱序发送结果不变 | `grep -rnF 'Halo' tests/ --include=*.cpp` |
| F0-08 | `TestL3_Mesh_SoAInvariant` | 统计计数与实际数组长度一致 | **重指** | `CaseXfMesh_Stats_ReportsSixFieldsExactly`（`tests/Unit/Mesh/TestMesh.cpp:391`） | 统计 7 个字段**逐项精确断言**（该用例内逐字段），且按构造网格的**已知**节点/单元数比对 ⇒ 「统计计数与实际数组长度一致」主干已覆盖；⚠ 该套件**已接入构建**（`tests/CMakeLists.txt:111`），与网格实现**同批入库**（`7874e54`）、作者自述「跑起来必然红」⇒ 本文件**未编译/未跑 ctest** ⇒ **运行结果未实测**；⚠ 该套件在本件取证期间**在途未入库**、现已入库（commit `7874e54`）⇒ 行号仍是**时点快照**，**复核请用本列命令重定位** | — | `grep -rn 'void CaseXfMesh_Stats_ReportsSixFieldsExactly()' tests/ --include=*.cpp` |
| F0-09 | `TestL5_ElemInfo_SelfConsistent` | 23 族字段自洽（nodeNums×order、dim、gpNums） | **部分重指** | `CaseElemInfo`（`tests/Unit/TestCore.cpp:307`） | 候选只断言 **2 族**（该用例内 HEX8 族断言块 · SHELL4 族断言块）+ 坏枚举 + 空出参（该用例内负路径两条）⇒ 23 族未覆盖。沿用 cov_refresh_stable.md:132 | `CaseElemInfoSelfConsistent` ⇒ `XfElemInfo` 族静态描述：23 族字段自洽（nodeNums×order、dim、gpNums） | `grep -rn 'void CaseElemInfo()' tests/ --include=*.cpp` |
| F0-10 | `TestABI_Snapshot_Check` | `tools/abi.py --check` 可运行并零漂移 | **重指** | `CaseVersionMatchesHeader`（`tests/Unit/TestCore.cpp:358`） | `XF_ABI_VERSION` 与头常量一致**已实测**（该用例内 `XF_ABI_VERSION` 断言）；`tools/abi.py --check` 零漂移走 ctest `gate_abi`（另一条路径，非 `Case*`）。沿用 cov_refresh_stable.md:133 | — | `grep -rn 'void CaseVersionMatchesHeader()' tests/ --include=*.cpp` |

---

## 5. 待建用例清单

### 5.1 按族统计

| 族 | 处置=待建 行数 | 待建用例名数 | 族 | 处置=待建 行数 | 待建用例名数 |
|---|---|---|---|---|---|
| F1 | 12 | 17 | F8 | 10 | 12 |
| F2 | 15 | 16 | F9 | 7 | 13 |
| F3 | 9 | 14 | F10 | 10 | 10 |
| F4 | 13 | 14 | F11 | 5 | 10 |
| F5 | 14 | 14 | F12 | 9 | 13 |
| F6 | 10 | 18 | F13 | 4 | 10 |
| F7 | 9 | 13 | F0 | 0 | 7 |
| **合计** | **127** | **181** | — | — | — |

> ⇒ **「处置=待建」行 127 个**；**待建用例名 token 数 181** ⇒ ★ **互异拟名 = 180**
> （`CaseModeRigidBoxFrequency` 被 **F1-06** 与 **F6-05** **共用**一个名 ⇒ 181 − 1 = 180）。
> ⚠ **口径**：第 3 列是**该族全部行**（待建行 + 部分重指行的「待建补全」名）带的名字数，
> **不是**「处置=待建」行数 ⇒ 故两列不相等（F0 族「待建行 0」但「名字 7」——7 个名全部来自「部分重指」行）。
> ⚠ **另**：备注里出现的 `CaseXfMesh_Create_Rejects*` 是**对既有测试的引用**（不是拟名），**不计入** 181。
> ⇒ 180 个互异拟名**与 `tests/` 内现有 404 个 `Case*` 名字零冲突**（校验器 C3 通过 ⇒ 逐个按**集合交**核对）。
> 复算：见 §8.4 的 C3（输出 `C3_todo_total 181` / `C3_todo OK`）与 §8.6 的互异名复算。

### 5.2 拟用名的命名约定（建议，供负责人裁定）

- 形态：`Case<能力驼峰>`，与现有约定一致（`CaseElemInfo` / `CaseNV01Cantilever` / `CaseNV05FlatPlate`）。
- **不复用** XF 既有约定中「**基准台账**」前缀 `CaseNVxx`——那表示「验闭式解本身」，
  而表 B 的判定标准多要求「**求解器结果 vs 解析**」⇒ 二者语义不同，**不可混用**（见 §6）。
- 拟名**不含**层号（`L0`/`L3`/`L9`…）：层号会随架构调整漂移，`Case*` 名不应编码层级。

---

## 6. NV 编号对照（本次实测，**两套编号并存**）

`txt/XF/16_测试与验证方法学.md` 的 NV 台账与 `tests/Numeric/TestNumericAnalytic.cpp` 的**实现侧编号**
自 NV-02 起**全部错位**：

| 基准语义 | 正本侧（`16 篇`） | 测试侧（`TestNumericAnalytic.cpp`） | 对应 `Case*` |
|---|---|---|---|
| 悬臂梁 | NV-01 | NV-01 | `CaseNV01Cantilever`（`:94`） |
| 起重机梁屈曲（Oppelt） | NV-02 | NV-02 = **闭合圆环拉伸** | `CaseNV02Ring`（`:173`） |
| 厚壁圆筒（Lamé） | NV-03 | NV-03 = 厚壁圆筒 | `CaseNV03Lame`（`:207`） |
| 充气薄壁球 | NV-04 | — | — |
| 层流 Nusselt | NV-05 | — | — |
| 矩形声腔本征频率 | NV-06 | **NV-05 = 平板 Nusselt** | `CaseNV05FlatPlate`（`:298`） |
| 一维热传导（erf） | NV-07 | **NV-06 = 声学箱体** | `CaseNV06AcousticBox`（`:337`） |
| 热弹性耦合 | NV-08 | **NV-07 = 膜/板纯弯曲** | `CaseNV07PureBend`（`:398`） |
| 空间框架悬臂 | NV-09 | — | — |
| 热弹性（Boussinesq） | NV-10 | **NV-08 = 构造已知谱** | `CaseNV08KnownSpectrum`（`:538`） |

⇒ 影响行：**F1-02**（NV-05 球壳）、**F1-03**（NV-09 空间框架）、**F1-06** / **F6-05** / **F3-08**（NV-07 箱体）、
**F3-13** / **F6-13**（NV-08 erf）、**F7-01**（NV-06 平板 Nu）、**F2-14** / **F3-06** / **F6-15**（NV-10）。
⇒ **处置建议（由负责人裁定）**：把 `16 篇` 的 NV 台账**对齐到实现侧**，或把实现侧改名对齐 `16 篇`，
**不得两套并存**（本文件**不选**）。

---

## 7. 对既有证据件 `cov_refresh_stable.md` 的订正 + 本件自查（本次实测）

> 本文件**沿用** `cov_refresh_stable.md` 的 52 行逐行判定（F0/F6/F9/F11 四族），
> 并在对应行的「择一依据 · 备注」列**逐条标注来源行号**（形如「沿用 `cov_refresh_stable.md:124`」）。
> 同时订正该件的 **3 处**已过时读数（**均因并行任务的落地，契约/断言面在两次取证之间发生了变化**）：

| # | `cov_refresh_stable.md` 原文 | 本次实测 | 影响行 |
|---|---|---|---|
| 1 | `:148`「`include/XF` 内 `ArcLen` **0 命中**」⇒ F6-04 判「**无契约**」 | 契约**存在**：`include/XF/Solver/Nonlinear.h:88` `XfArcLenSpec`、`:109` `arcLen` 字段 | **F6-04**（仍无正向锚：现有 `CaseArclenNeverUseArclen` 断言的是**不用**弧长） |
| 2 | `:160`「`include/XF` 内 `Prestress` **0 命中**」⇒ F6-16 判「**无契约**」 | 契约**存在**：`include/XF/Form/Load.h:243` `XfLoad_AddPrestress` | **F6-16**（仍无正向锚：`tests/` 内 0 命中） |
| 3 | `:130`「`grep -riE 'halo' tests/` ⇒ **0 命中**」（F0-07） | 现有 **2 处**：`tests/Unit/Field/TestFieldCore.cpp:141-142`，断言 `XfField_HaloExchange` 返 `XF_NOT_IMPLEMENTED` | **F0-07**、**F12-02**（是**反向证据**，仍无正向锚） |

⇒ **共同教训**：既有证据件的「0 命中」类读数**会随并行落地而失效** ⇒
凡以「0 命中」为据的结论，**落正本前须复算**（本文件 §4 每行都给了复算命令）。

### 7.0 ★ 正本 `18 篇` 已按本件结论订正（裁定 222）⇒ **互证成立**；`Case*` 计数亦已订正 ⇒ **本件与正本一致**

取证期间上游提交 `667e843`（「裁定 222 —— 18 篇锚列规模数字订正」）把正本
`txt/XF/18_功能覆盖矩阵.md` **§1.4**（`:66-75`）的锚列规模订正为：

> 本表表 B 的「断言锚」列覆盖 **193 行**（末列为单个锚标识符者 **184** 行 · 互异锚 **183** 个 …）——
> **全部 183 个在 `tests/` 内 0 命中** … 复算命令与逐行映射见 `docs/DEFECTS/evidence/cov_anchor_remap.md`；
> 锚列存在性门禁见队列 `GATE-COVERAGE-ANCHOR-EXISTS`

⇒ **与本件实测逐字一致**（193 行 / 184 / 183 / 0 命中）⇒ **本件结论已被正本采纳**（互证成立 ✅）。

⇒ ★ **`Case*` 计数亦已被上游订正**（**本件复验时点的正本原文**）：

> 全树现有**零参** `void Case*()` 定义 **484** 行 / **互异名 404** 个
> （★ **口径**：零参 `void Case*()` 定义行；含带参辅助函数则为 515 行 / 427 名 · 读数钉在 commit `181bc97` + 网格核心批）

⇒ **与本件实测逐字一致**（484 定义行 / 404 互异名 / 含带参 515 行 427 名）⇒ **本件与正本已无偏差** ✅。

⇒ **历史留档**（本件曾报的那 1 处偏差，现已不存在）：
正本 `667e843` 当时写的是「**398** 个 · 读数钉在 commit `a66900f`」，
而本件实测 `a66900f` 处零参口径仅 **368** 个（368 < 398 < 404）⇒ **398 测于「在途文件落地中途」**，
⇒ ⚠ 其标注的时点（`a66900f`）**并非**它的测量时点。
⇒ 该读数**已由上游订正为 484 / 404 并补上口径** ⇒ **本件的订正建议已闭环，无需再提**。
⇒ **本件的 404 同样带时点属性** ⇒ 故 §3.1 与本节均标注了口径与时点，**且 §4 每行给了复算命令**。

### 7.1 ★ 本件报出的测试侧缺陷**已被并发任务采纳并订正**（裁定 228 ①）⇒ 线索闭环

取证期间并行任务落地了网格核心实现（`src/Mesh/Mesh/{MeshCore,MeshDof,MeshQuery}.cpp`），
本件据此报出 1 条**测试侧缺陷线索**（**当时**的实测）：

| 位置 | 断言 / 实现 | **当时**实测 |
|---|---|---|
| `tests/Unit/TestCore.cpp`（`CaseStubContract`，**当时** `:322`） | `XF_ASSERT_ST(XfMesh_Stats(XF_HANDLE_NULL, &ms), XF_NOT_IMPLEMENTED)` | **期望 `XF_NOT_IMPLEMENTED`** |
| `src/Mesh/Mesh/MeshQuery.cpp`（真实实现，**当时** `:54` = `return XF_BAD_PARAM;`，注释：「句柄非法（冻结头：句柄非法 ⇒ XF_BAD_PARAM）」） | 句柄非法 ⇒ `XfMeshInt_Resolve` 返空 ⇒ **`return XF_BAD_PARAM;`** | **实际 `XF_BAD_PARAM`** |

⇒ **当时**的结论：因 `xf_tests_core` 链接 `xf_mesh`（`tests/CMakeLists.txt:28`）⇒
**`unit_core` ctest 目标预期会红**（`CaseStubContract` 的期望值已过时）。
⇒ 处置建议（**由负责人裁定**）：① 把期望改为 `XF_BAD_PARAM`（依冻结公共头 `include/XF/Mesh/Mesh.h:233`）
（并另找真正未实现的入口来承载「桩期纪律」断言）；② 或把该断言挪到 Mesh 套件里。
⚠ **不得**为了让 `unit_core` 变绿而放宽/删除断言（XF 纪律：判据只许变严）。

✅ **闭环状态（本件复验时点）**：该缺陷**已由并发任务按上述建议订正**——
`tests/Unit/TestCore.cpp` 的 `CaseStubContract` 现（`:326` 起）为：

- `XfMesh_Stats` 期望值已改为 **`XF_BAD_PARAM`**（依 `include/XF/Mesh/Mesh.h:233` 的冻结承诺），
  并**加严**一条负路径（出参为 `nullptr` 也必须被拒）；
- 「桩期纪律」改挂到**至今仍是桩**的 `XfMesh_AskFaceAdjacency`（`src/Mesh/Mesh/Stub.cpp`）
  ⇒ 期望 `XF_NOT_IMPLEMENTED`；
- 且**加严**为「**指针出参身份不变**」（`rowPtr` / `faceElem` 的哨兵指针未被改写）。

⇒ **判据只许变严**这条纪律被遵守（**未放宽、未删除**任何断言）⇒ **本条线索闭环**。
⇒ ⚠ **本件未编译、未跑 `ctest`** ⇒ **不得**据此断言 `unit_core` 现在是绿是红（见 §9 U10）。
⇒ ⚠ 因该文件被并行修改，**本件内一切指向 `tests/Unit/TestCore.cpp` 的行号已失效**
⇒ 故 §4 的候选锚改为**生成时自动重定位**，备注内**不写**该文件的子行号（改用内容化引用）。

### 7.2 ★ 本件第一稿的自查：26 行的「0 命中」是**假零命中**（量具缺陷，非内容缺陷）

第一稿有 **26 行**的「0 命中」结论**站不住**，根因有二：

| # | 缺陷形态 | 例 | 修法 |
|---|---|---|---|
| ① | **空探针**：模式指向**公共面根本不存在的符号** ⇒ 0 命中**证明力为零** | `XfSpc_`（真实名是 `XfConstraint_AddSpc`）、`XfShell_`/`XfBeam_`/`XfTopo`/`XfAdjoint`/`XfExport_`/`XfCli_`… | 改用**普查确认存在的公共入口名**（本件以 414 个公共入口的普查结果为准，见 §3.2） |
| ② | **过宽探针**：宽泛词误命中无关内容 | `-e j2` 命中 `proj2`；`-e doc` 命中 `docs/DEFECTS/…`；`-e tie` 命中 `XF_CMODE_TIE_OVERCONSTRAIN` / `CaseLifeThreeTiers` | 收紧到**可归因**的形态（API 全名 / 用例名空间 `^void Case…<Kw>`） |

⇒ 修法落地为**三个可复算的机制**：
① §8.4 的**引用校验器**（逐处核对 `file:line`）；
② §8.6 的**待建行探针**（把 §4 待建行的命令**逐条实跑**，核对备注中的命中数 ⇒ `PROBE_RC=0`）；
③ ★ §8.7 的**扩展探针**（把**全部 193 行**的命令逐条实跑 ⇒ `PROBE_ALL_RC=0`）。
⇒ ★ **本轮（复核实测）又抓到 1 处同族缺陷**：**F9-06** 的命令含 `XfTransient_AskEnergy`（实返 **8** 处）
而备注原写「0 命中」⇒ **已订正**（备注写明 8 处 + 另两个符号各 0 命中）。
⇒ ⇒ **教训（升级）**：**只查「待建」行是不够的**——「部分重指」行同样会藏假零命中
⇒ ⇒ **探针的覆盖面必须等于映射表的覆盖面**（193 行全跑）。
⇒ **教训**：**「搜不到」的第一嫌疑是「搜错了」**，不是「不存在」；
**「0 命中」必须实跑验证，否则它只是「我没搜对」的同义词**。

---

## 8. 复算命令清单

> 全部在 **WSL** 内执行（Windows 侧 `python` / `python3` 是 Microsoft Store 占位程序，不可用）。
> ⚠ **模式一律不加空格**（本仓已实测：带空格的模式会被外层吞掉）。
> ⚠ **多模式一律用 `grep -rnE -e 'p1' -e 'p2'`**，**不要**用 `grep -rnE 'p1|p2'`：
> 后者的 `|` 落在 markdown 表格单元内会**撑破列数**（本仓已登记的量具陷阱），
> 且**无法**既复制粘贴又不破表（见 §7.2 ②）。

### 8.1 §0.2 的规模读数（表 B 解析）

```bash
cd /mnt/e/MiniMax/XF
# 表头行出现次数 ⇒ 段表数（期望 14）
grep -c '^| 编号 | XF | 优先级 | 批次 | 判定标准（可验证） | 断言锚 |' txt/XF/18_功能覆盖矩阵.md
# 有效行数（期望 193）/ 单标识符锚行数（期望 184）/ distinct 锚数（期望 183）
# —— 解析脚本见 §8.4（输出 table_b_rows / SINGLE_IDENT_ANCHOR_ROWS / DISTINCT_ANCHORS）
```

### 8.2 「183 个现锚在 `tests/` 内 0 命中」

```bash
cd /mnt/e/MiniMax/XF
# 现锚在「受管代码面」的命中数 ⇒ 期望 0
grep -rEn 'Test(L0|L2|L3|L4|L5|L6|L7|L8|L9|L10|L11|T2|T4|T9|G8|ABI|IO|F13|Bench)_[A-Za-z0-9_]*' \
  tests/ src/ include/ tools/ | wc -l
# ⇒ 0
# ⚠ 现锚在 docs/ 下有 229 处命中（既有证据件对它们的**引用**，非测试代码）
grep -rEn 'Test(L0|L2|L3|L4|L5|L6|L7|L8|L9|L10|L11|T2|T4|T9|G8|ABI|IO|F13|Bench)_[A-Za-z0-9_]*' \
  docs/ | wc -l
# ⇒ 229（实测；随证据件增减而变）
# 逐个锚在 tests/ 内的命中数 ⇒ 期望全部 0（脚本见 §8.4）
```

### 8.3 `Case*` 规模与同名多义

```bash
cd /mnt/e/MiniMax/XF
P='^[[:space:]]*(static[[:space:]]+)?(inline[[:space:]]+)?void[[:space:]]+Case[A-Za-z0-9_]*[[:space:]]*\([[:space:]]*\)[[:space:]]*$'
grep -rhE "$P" tests/ --include=*.cpp | wc -l                                          # ⇒ 484
grep -rhoE "$P" tests/ --include=*.cpp | grep -oE 'Case[A-Za-z0-9_]*' | sort -u | wc -l  # ⇒ 404
grep -rhoE "$P" tests/ --include=*.cpp | grep -oE 'Case[A-Za-z0-9_]*' | sort | uniq -d | wc -l  # ⇒ 32 个重名
```

### 8.4 本文件的**自校验器**（逐行复算 + 引用解析）

```bash
cd /mnt/e/MiniMax/XF
# 校验器（本次产出，非入库脚本；随本件落盘时附于临时目录）
#   C1 覆盖：193 行全覆盖、无重复、顺序与表 B 一致
#   C2 引用：96 处候选锚逐处核对「该 file:line 上确实是 void <名字>() 定义行」
#   C3 待建：181 个拟名 token / 180 个互异拟名 与现有锚零冲突（集合交），且每个拟名都带断言描述
#   C4 命令：每个非「不适用」行都带复算命令与备注
# ⇒ 输出末行 VERIFY_RC=0 为通过（本次实测 VERIFY_RC=0）
#
# 另有「探针自检」两支：
#   ① 待建行探针（127 行）：逐条实跑，核对备注里的命中数
#      ⇒ 本次实测 PROBE_RC=0（FALSE_ZERO_CLAIMS=0 · UNSTATED_COUNT=0）
#   ② ★ 扩展探针（全部 193 行）：区分「零断言探测」与「候选锚验证」两类命令
#      ⇒ 本次实测 PROBE_ALL_RC=0（ZERO_PROBE_COUNT_MISMATCH=0）—— 详见 §8.7
```

### 8.5 单行复算示例（§4 表内「复算命令」列即全部逐行命令，此处给 3 条样例）

```bash
# 样例 1 —— 验证「候选锚存在」：F1-01 的候选 CaseElemInfo
cd /mnt/e/MiniMax/XF && grep -rn 'void CaseElemInfo()' tests/ --include=*.cpp
# ⇒ tests/Unit/TestCore.cpp:307:void CaseElemInfo()

# 样例 2 —— 验证「该能力面零断言」：F5-01 的待建依据
cd /mnt/e/MiniMax/XF && grep -rnF 'XfContact_' tests/ --include=*.cpp
# ⇒ 0 命中

# 样例 3 —— 验证「反向证据」：F7-02 的 CFD 控制体桩契约
cd /mnt/e/MiniMax/XF && grep -rnF 'XfFluid_BuildCells' tests/ --include=*.cpp
# ⇒ 6 处命中（1 处注释 + 5 处断言，均为「返 XF_NOT_IMPLEMENTED / XF_BAD_PARAM」）
```

### 8.6 待建行探针的实跑汇总（本次实测）

| 口径 | 值 |
|---|---|
| 「待建」行数 | **127** |
| 其探针命中数 = **0** 的行数 | **122** |
| 其探针命中数 > **0** 的行数 | **5**（**全部**在备注中写明命中数与命中性质） |
| **备注声称「0 命中」但实测非 0** 的行数 | **0**（`PROBE_RC=0`） |

> ⇒ **这 5 行**（命中数与性质见备注）：**F1-13**（3 处：注释行 + 守卫内断言行 + 状态码登记表）·
> **F7-02**（6 处：`XfFluid_BuildCells` 桩契约）· **F7-08**（6 处：`XfHeat_ViewFactor` 负路径）·
> **F12-02**（2 处：`XfField_HaloExchange` 反向断言）· **F11-03**（1 处：`XF_CYCLEM_RAINFLOW` 枚举纪律）。
> ⚠ **F11-03 由 0 命中变为 1 命中**：本轮把该行命令的字面由 `Rainflow` 改为 **`RAINFLOW`**，
> 使命令实返与备注所述（1 处）**一致**（原文大小写不一致 ⇒ 复算者照抄会误判，见 §7.2 的同类教训）。

原始输出（可复现）：

```
TODO_rows_zero_hit	122
TODO_rows_nonzero_hit	5
FALSE_ZERO_CLAIMS	0
UNSTATED_COUNT	0
PROBE_RC=0
```

> ⇒ **这条是本件的方法学底线**：每条「0 命中」都必须**实跑验证过**，
> 否则「0 命中」只是「我没搜对」的同义词（本件第一稿就有 26 行犯过此错，见 §7.2）。

### 8.7 ★ 扩展探针：**全部 193 行**的复算命令都实跑（本次实测）

⇒ **为什么要有它**：§8.6 的探针只覆盖 **127 条「待建」行** ⇒ 「部分重指」的 54 行**从未被实跑核对**
⇒ ★ **本次复核实测到 1 处假零命中**：**F9-06** 的命令含 `XfTransient_AskEnergy`（实返 **8** 处），
而备注原写「0 命中」⇒ **已订正**（备注改为写明 8 处 + `XfResult_EnergyCheck` / `XfMatl_EnergyCheck` **各 0 命中**）。
⇒ ⇒ 探针**已扩到全部 193 行**，并区分两类命令：

| 命令类别 | 判据 | 判红条件 |
|---|---|---|
| **零断言探测**（`ZERO_PROBE`） | 命令探测某能力面**是否有断言** | 实返 0 ⇒ 备注须含「0 命中」；实返 > 0 ⇒ 备注**须写明该数字** |
| **候选锚验证**（`CANDIDATE_VERIFY`） | `grep -rn 'void CaseX()'` | 命中 ≥ 1 **属预期**；备注里的「0 命中」指**另一个**断言对象 ⇒ 只列作**人工复核项**、不判红 |

原始输出（可复现；脚本随本件落盘时附于临时目录）：

```
rows_total	193
zero_probe_rows	129
zero_probe_rows_with_0_hits	122
---- ZERO-PROBE count mismatch (note count != real count) ----
ZERO_PROBE_COUNT_MISMATCH	0
---- CANDIDATE-VERIFY rows whose note says '0 命中' (manual review only) ----
F9-01    hits=1  grep -rn 'void CaseBindAndView()' tests/ --include=*.cpp
F9-05    hits=1  grep -rn 'void CaseRoundTripAndDeterminism()' tests/ --include=*.cpp
F9-10    hits=1  grep -rn 'void CaseTensorInvariants()' tests/ --include=*.cpp
F11-10   hits=1  grep -rn 'void CaseCriticalPlaneShear()' tests/ --include=*.cpp
F13-09   hits=1  grep -rn 'void CaseDiag()' tests/ --include=*.cpp
F0-03    hits=1  grep -rn 'void CaseAmgEstimateMemory()' tests/ --include=*.cpp
F0-04    hits=1  grep -rn 'void CaseDiag()' tests/ --include=*.cpp
CANDIDATE_WITH_ZERO_CLAIM	7
PROBE_ALL_RC=0
```

⚠ **上表 7 行「人工复核项」的复核结论（本次逐条实测）**：这些备注里的「0 命中」**均指向另一个已点名的断言对象**，
且该对象在 `tests/` 内**逐个实测为 0** ⇒ **均真、不是缺陷**：

| 行 | 备注点名的「0 命中」对象 | 实测命中 |
|---|---|---|
| F9-01 | `XF_LOC_CENT` / `XF_LOC_GP` | **0 / 0** |
| F9-05 | `XfResult_` | **0** |
| F9-10 | `Mises` | **0** |
| F11-10 | `Fatemi` / `Socie` | **0 / 0** |
| F13-09 | `XfDiag_SetSink` | **0** |
| F0-03 | `XfMem_Quota` / `XfMem_SetLimit` | **0 / 0** |
| F0-04 | `XF_CHECK` / `XF_PROPAGATE` / `XF_UNREACHABLE` | **0 / 0 / 0** |

---

## 9. 未覆盖 / 未验证的部分（**如实列出**）

| # | 项 | 状态 | 原因 |
|---|---|---|---|
| U1 | **本次未编译、未跑 `ctest`** | 未验证 | 派工禁令；本文件的结论全部基于**源码静态实测**（行号级），不依赖运行 |
| U2 | **未跑任何门禁脚本**（`lint.py` / `depscan.py` / `abi.py` / `plancheck.py` / `unimplscan.py` / `xref_anchor.py`） | 未验证 | 同上 ⇒ **本文件的 Markdown 格式未经 `plancheck.py` 自检**（本文件是纯 Markdown 证据件、不新增公共头/源文件，风险低，但**如实报未实测**） |
| U3 | **候选锚的「断言是否通过」未运行验证** | 未验证 | 本文件只核**锚存在**与**断言内容**，不断言其运行结果；套件 `failed=0` 的读数属 `cov_refresh_stable.md` §0.1 的 R1/R2 时点（**该读数非本次采集，且 `build/dev` 已被并发覆盖过一次**） |
| U4 | **「择一依据」是工程判断，非机械判据** | 部分主观 | 例：F9-10 选 `CaseTensorInvariants` 而非 `CaseEigenKnownSpectrum` 属「等效应力 vs 主应力」的分派判断；负责人可另择 |
| U5 | **127 行「待建」的用例名与断言内容是拟案**，未经实现验证 | 拟案 | 本文件**未**在 `tests/` 内建任何用例（写面不含 `tests/**`）；拟名与断言内容需负责人/组员评审后才可落地 |
| U6 | **NV 编号口径未裁定** | 未决 | §6 只列对照表，**不选**方案（越界：属 `16 篇` 口径裁定） |
| U7 | **`F11-05` 号沿用正本笔误** | 沿用 | 正本表 B 内 F11 族为 10 行且含 `F11-11`、**无** `F11-05`（见 §4.11）；本文件**未新增** `F11-05`、**未复用**任何号 |
| U8 | **部分「0 命中」判定可能因本仓在途并行改动而再次失效** | 已知风险 | §7.2 已给出同族事故（本案在取证期间就实测到 26 行的探针失真）；落正本前建议**复跑 §4 表内的复算命令列** |
| U9 | **`tests/Unit/Mesh/**` 的 `file:line` 是时点快照**（该套件已在 `7874e54` 入库，但本件取证期间它**在途未入库且多次变化**） | 时点快照 | 见 §2.4；**权威解析器是 §4 该行的「复算命令」**，不是行号 |
| U10 | **`unit_mesh` / `unit_core` 的运行结果未实测** | 未验证 | 本件**未编译、未跑 ctest**；§7.1 的冲突**已由并发任务订正**（裁定 228 ①）⇒ 「`unit_core` 预期会红」的**前提已消失**，但本件**仍不得**断言它现在是绿 |
| U11 | **本文件自身未经 `plancheck.py` 等门禁自检** | 未验证 | 见 U2 |
| U12 | ~~正本 `18 篇` §1.4 的 `Case*` 计数（398）与本件实测（404）的偏差~~ | **已闭环** | ★ 上游已把该读数订正为 **484 行 / 互异名 404**（含带参 515 行 / 427 名）并补上口径 ⇒ **与本件实测逐字一致** ⇒ 本件此前报出的偏差**已不存在**（见 §7.0） |
| U13 | **网格套件的守卫常量 `kCreateConnectivityPending` 入库后复测仍为 `true`** | 已复测 | ⇒ F1-13 的三个子项（退化 / 非流形 / 重复节点）**仍无有效断言** ⇒ 该行**仍判「待建」**；守卫何时改 `false` 由该批作者裁定（**不在本件写面**） |

---

## 10. 交稿自检

### 10.1 写面自检

- ✅ **唯一写入** = `docs/DEFECTS/evidence/cov_anchor_remap.md`（新建）。
- ✅ 未改 `txt/XF/**`（正本）、`tests/**`、`src/**`、`include/**`、`tools/**`、
  `docs/BACKLOG/queue.json`、`docs/DEFECTS/evidence/README.md`。
- ✅ 未 `git add` / `git commit` / `git push` / `git stash`。
- ✅ 未编译、未跑 `ctest`、未跑门禁脚本。

### 10.2 产物自检

- ✅ **193/193 行全覆盖**，顺序与表 B 一致（校验器 C1 通过）。
- ✅ **96 处候选锚引用逐处核对**：该 `file:line` 上**确实**是 `void <名字>()` 定义行（校验器 C2 通过 ⇒ **零编造**）。
- ✅ **181 个待建名与现有 404 个 `Case*` 名字零冲突**（校验器 C3 通过 ⇒ 「待建」确实**尚不存在**）。
- ✅ 每个非「不适用」行都带**至少一条复算命令**与**择一依据/备注**（校验器 C4 通过）。
- ✅ 多候选行**均列出候选集 + 择一依据**，**未**「猜一个就写上」。
- ✅ 反向证据（§2.2 的两处 `XF_NOT_IMPLEMENTED` 断言）**未被**当成锚。
- ✅ **每条「0 命中」都实跑验证过**（探针自检 `PROBE_RC=0`）⇒ 无「没搜对却写成 0 命中」的假断言。
- ✅ 每行的复算命令**不含裸 `|`**（多模式一律 `grep -rnE -e 'p1' -e 'p2'`）⇒ 表格列数不被撑破
  （**逐行复算器**复核：193 行**全部 8 列**，`E2E_RC=0`）。

### 10.3 工作树说明

⚠ 取证期间工作树中**另有并发任务的改动**——**非本任务产物，本任务未触碰**：

| 路径 | 性质 |
|---|---|
| `tests/Unit/Mesh/`（新增） | 并行任务的网格契约测试套件；取证期间**在途未入库**、现已入库（commit `7874e54`）；本件据此改判 6 行（§2.4） |
| `src/Mesh/Mesh/{MeshCore,MeshDof,MeshQuery}.cpp` | 并行任务的网格核心实现；现已入库（commit `7874e54`） |
| `docs/BACKLOG/queue.json` · `AGENTS.md` · `README.md` · `tools/gen_stub.py` · `tools/unimplscan.py` · `docs/DEFECTS/**`（若干） | 并行任务的其它改动 |
| `src/Core/Service/Mem.cpp` · `tests/Unit/Core/TestMemSized.cpp` | 并行任务的其它改动（已入库） |

本文件的读数时点 = commit `7874e54`（网格核心批）+ 工作树余量
（⚠ 见 §7.0：正本 `18 篇` §1.4 的 `Case*` 读数**已被上游订正为 484 / 404**，与本件**一致**）。
⚠ **因树在移动，本件的 `file:line` 是时点快照**；§4 每行的「复算命令」才是权威解析器。

---

## 11. 待登记的证据索引行（**供负责人登记到 `docs/DEFECTS/evidence/README.md`；本文件未改该索引**）

```markdown
| `cov_anchor_remap.md` | **表 B「断言锚」列逐行重指映射（证据件）**：覆盖表 B **全部 193 行 / 183 个互异现锚**（**不是**上一轮的 52 行——52 是刷新覆盖行数）⇒ 现锚在 `tests/` 内 **0 命中**（实测）⇒ 逐行给出「现锚 → **实测存在**的 `Case*`（带 `file:line`）/ 待建（拟用名 + 断言内容）」：**重指 3 行 · 部分重指 54 行 · 待建 127 行 · 不适用 9 行**（锚列为 `—`）⇒ 引用锚 **96 处逐处核对存在**（零编造）· 待建名 token **181** 个 / **互异拟名 180** 个（`CaseModeRigidBoxFrequency` 被 F1-06 与 F6-05 共用）与现有 **404** 个 `Case*` **零冲突**（零参 `void Case*()` 口径 · 484 定义行 / 49 文件 / 含带参 515 行 427 名 · 时点 HEAD `7874e54`）· **193 行的复算命令已全部实跑**（扩展探针）⇒ 其中 **127 条待建行**的「0 命中」逐条验证（`FALSE_ZERO_CLAIMS=0`）⇒ 横向结论：**Form / Material / Element / IO / TopoOpt / Multiphysics / Script / CLI / Export 九个面契约已冻结但断言为零**（Mesh 面因并行任务落地 `tests/Unit/Mesh/TestMesh.cpp` 而**部分**覆盖）⇒ ★ **正本 `18 篇` §1.4 已按本件结论订正（裁定 222）⇒ 193 行 / 184 / 183 / 0 命中逐字互证成立**；其 `Case*` 读数**亦已被上游订正为 484 行 / 互异名 404**（含带参 515 / 427）⇒ **与本件逐字一致，无偏差** ⇒ 订正 `cov_refresh_stable.md` **3 处**已过时读数（`ArcLen` / `Prestress` 契约实存 · `halo` 现为 2 处反向证据）⇒ ★ 另报 **1 条测试侧缺陷线索**：`tests/Unit/TestCore.cpp` 的 `CaseStubContract` 期望 `XfMesh_Stats` → `XF_NOT_IMPLEMENTED`，而新落地实现返 `XF_BAD_PARAM` ⇒ **该线索已被并发任务采纳并订正**（裁定 228 ① · 期望改 `XF_BAD_PARAM` + 加严负路径 + 桩期纪律改挂 `XfMesh_AskFaceAdjacency`）⇒ **闭环** | —（队列项 `COV-REPOINT-ANCHORS`；尚无验收裁定） | ⚠ **反向证据不得当锚**：`XfField_HaloExchange` / `XfFluid_BuildCells` 两处断言的是「返 `XF_NOT_IMPLEMENTED`」⇒ **不得**用作 halo / CFD 的锚；⚠ **取证期间变动过的文件行号会漂移**（`tests/Unit/Mesh/**` 取证期间在途未入库、现已入库 `7874e54`）⇒ 复核请用各行「复算命令」重定位 |
```
