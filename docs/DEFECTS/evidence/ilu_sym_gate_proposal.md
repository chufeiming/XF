# ILU 方案 γ 的契约提案（对称声明 + ILU ⇒ `Create` 拒绝，同 IC 门）

> **来源**：队列项 `ILU-SYM-GATE-PROPOSE`（`docs/BACKLOG/queue.json:1681-1705`）。
> **作者**：组员（worker-ilu-gate-propose）。**本文只提供证据与候选，不替负责人裁定。**
> **范围**：**零实现改动** —— `src/**` / `tests/**` / `include/XF/**` **一个字未动**；
> 本项 owns 仅本文一个文件（`queue.json:1687-1689`）。
> **上游裁定（不推翻，只补充）**：
> · 裁定 27（`docs/DEFECTS/D-08-precond-amg-iter-rulings.md:338-394`）：ILU 族**不得**用于任何对称问题的预条件（方案 B）。
> · 裁定 28（同上 `:398-414`）：ILU 只查零主元、**不查**负主元；负主元不是"分解算错"。
> · 裁定 33（同上 `:526-571`）：**不采纳 α**（负主元 ⇒ 失败：误杀合法非对称用法，且**实现上不可判** ——
>   ILU 分解层不读对称性声明）；**采纳 γ 为主**（对称声明 + ILU ⇒ `Create` 拒绝，同 IC 门）+ β 的注释级文档化。
> **本文要回答的唯一问题**：**「这个矩阵是对称的」这个信息，在 XF 里从哪来？**

---

## 0. 摘要（TL;DR）

| # | 结论 | 依据 |
|---|---|---|
| **①** | **γ 的触发信号在 XF 里**已经存在** —— 候选 a 零新增公共面**：矩阵句柄自带建模式时的对称性声明，`Precond.cpp` **已经**把它读出来了（`Precond.cpp:2164/2166`），**IC 门就在用它**（`Precond.cpp:2184-2186`） | `Sparse.h` 的 `XfMatDesc.symmetry` 字段 → `Csr.cpp:1436`（存进 `MatImpl::symmetry`）→ `Csr.cpp:532-534`（`XfCsr_PatternView` 回传）→ `Precond.cpp:2166`（`Create` 取数） |
| **②** | **候选 b（`XfPrecondOpts` 加字段）与候选 c（`Create` 加参数）代价最高、收益为零**：① 都改公共面 ⇒ 走 ABI 评审（`abi.py` 快照）；② 更致命的是 `opts->structSize == sizeof(XfPrecondOpts)` 的**严格相等门**（`Precond.cpp:2123`）⇒ 结构体一增长，**所有旧调用方的 opts 立即被拒**；③ 与候选 a **信息重复** ⇒ 制造"两份真相" | `Precond.h` 的 `XfPrecondOpts::structSize` 首字段、`:2123`；`ilu_symmetry.md:279`（`FIELD_RE` 只捕获字段名，**追加字段会进快照**） |
| **③** | **期望码推荐 `XF_LINALG_PRECOND_APPLIC`**（**由负责人裁定**）：该码的**定义文字本身就含"对称性不符"**（`Status.h` 的 `XF_LINALG_PRECOND_APPLIC` 定义行）、**IC 门已在用**（`Precond.cpp:2185`）、**已在 `Create` 的失败矩阵里**（`Precond.h` 入口失败矩阵的 `XfPrecond_Create` 行）⇒ 选它 ⇒ **公共失败矩阵零改动**、**同码同路径** | `Status.h` 的 `XF_LINALG_SHAPE` 定义行（SHAPE）vs `XF_LINALG_PRECOND_APPLIC` 定义行语义差别见 §2 |
| **④** | **γ 可完全复用 IC 的门**：IC 在 `Create` 里的拒绝点是 **`Precond.cpp:2184-2186`**（一行 `if`）；`Create` 在 `:2159-2166` 已经取到了 `symmetry` ⇒ γ **不需要任何新取数路径、不需要新接缝** | `Precond.cpp:2164/2166/2184-2186` |
| **⑤** | ⚠ **γ 的落点有硬约束**：门**必须**放在 `Precond.cpp:2155-2157`（ILUB/HM_AMG 返 `NOT_IMPLEMENTED`）**之后**，否则 `TestPrecondAmg.cpp:1034-1036`（对称矩阵上 ILUB/HM_AMG ⇒ NOT_IMPLEMENTED）会红 | `Precond.cpp:2155-2157` |
| **⑥** | ⚠ **受影响面比任务书已知的大得多**：除 `TestPrecond.cpp:419-426` 外，**`TestIter.cpp` 有两处会红**（`:1045-1046`、`:1329`），且它们**承载着裁定 27 的证据**（对称性探针 `:1047-1056`、PCG 侧 ILU 快失败 `:1081-1089`）与**失败矩阵条目**（`:1335-1339`）⇒ 不是「翻一条断言」，是**四处冻结判据要重新注入**（清单见 §5.1 的 Z-5） | `TestIter.cpp:1005/1029-1032/1046`、`:1187/1326-1339` |
| **⑦** | ⚠ **`EstimateMemory` 有第二道 IC 门**（`Precond.cpp:2634-2636`）⇒ γ 若只改 `Create`，会出现"**能算预算、不能构造**" ⇒ 选型循环里仍会把 ILU 选上 ⇒ 建议**同 IC 惯例，两处都拒**（**待负责人裁定**）—— 旁证：**XF 现存每一个对称性族门都成对存在**（IC `:2184`+`:2634`；AMG `:2052`+`:2649`） | `Precond.cpp:2634-2636` |
| **⑧** | ⚠ **任务书引用的「D-10 裁定 30」不存在**（D-10 的裁定编号从 39 起，见 `D-10-dense-rulings.md:11-436`）。同款精神的**实际落点**是 `Sparse.h:24-32`（对称性只由调用方声明、校验走显式入口）+ `D-10-dense-rulings.md:61-72`（裁定 155 ③/④） | 见 §1.5 候选 a 的"语义风险"小节 |

---

## 1. 触发信号从哪来：逐个候选与各自代价

### 1.0 先把事实摆齐：XF 里「对称性」这条信息链**已经存在**

| 环节 | 位置 | 事实 |
|---|---|---|
| **声明的入口** | `include/XF/Linalg/Sparse.h:259` | `XfMatDesc.symmetry`（类型 `XfMatSymmetry`，`Sparse.h:259`；`XF_MAT_SYMMETRIC = 1` 在 `Sparse.h:259`） |
| **声明的校验** | `src/Linalg/Sparse/Csr.cpp:167-170` | `sym < 0 || sym > 3` ⇒ `XF_BAD_PARAM`（只校**枚举合法性**，不校与实际结构是否相符） |
| **声明的存下** | `src/Linalg/Sparse/Csr.cpp:113`、`:1436` | `MatImpl::symmetry`（`XfMatSymmetry`）= `desc->symmetry` |
| **声明的回传** | `src/Linalg/Sparse/Csr.cpp:512-537`（`:532-534` 填 `*symmetry`） | `XfCsr_PatternView`（层内接缝，声明在 `src/Linalg/LinalgInternal.h:79-81`） |
| **`Create` 取到它** | `src/Linalg/Precond/Precond.cpp:2164`、`:2166` | `int32_t symmetry = XF_MAT_GENERAL;` + `XF_PROPAGATE(XfCsr_PatternView(mat, …, &symmetry, &valueKind));` |
| **IC 门已经在用它** | `src/Linalg/Precond/Precond.cpp:2183-2186` | `const bool needIc = (opts->kind == XF_PRECOND_IC);` / `if (needIc && symmetry != XF_MAT_SYMMETRIC) { return XF_LINALG_PRECOND_APPLIC; }` |
| **AMG 族也在用它**（**两处**） | `src/Linalg/Precond/Precond.cpp:2052-2053`（`CreateAmg` 内，构造期）+ `:2649-2650`（`EstimateMemory` 内，选型期） | `if (symmetry == XF_MAT_SKEW) { return XF_LINALG_PRECOND_APPLIC; }`（反对称矩阵上 AMG 无意义） |
| **公共面** | `include/XF/Linalg/Sparse.h:39-41`（导出清单） | **公共面没有**「读对称性」的入口（`XfMat_CreatePattern / _Data / _Assemble / _Zero / _Nnz / _Solve / _Factorize / _Destroy`）⇒ 读对称性**只能**走 L2 内部接缝（`Precond.cpp:15-18` 已把这条写成文件头纪律） |
| **显式校验入口** | `include/XF/Linalg/Oper.h` 的 `XfMat_CheckSymmetry` 声明 | `XfMat_CheckSymmetry(XfMat mat, XfScalar tol)`（不符 ⇒ `XF_LINALG_ILL_COND`，FATAL，`Oper.h` 的 `XfMat_CheckSymmetry` `@retval XF_LINALG_ILL_COND` 段）；配 `XfMat_ProbeSymmetry`（`Oper.h` 的 `XfMat_ProbeSymmetry` 声明） |

⇒ **结论（先行）**：γ 需要的触发信号**已经现成地躺在 `Create` 的栈上**（`Precond.cpp:2164`），
且**已有两个族在用同一个信号做准入判断**（IC `:2184`、AMG `:2052`/`:2649`）。
⇒ **γ 不是「引入新信息」，而是「把已有信息用到一个新族上」** —— 这是它 ABI 中性的根本原因。

---

### 1.1 候选 a：**读 `XfMat` 句柄已经携带的对称性声明**（`XF_MAT_SYMMETRIC`） —— **推荐**

**形态**：`Create` 里把 IC 的那一行扩成"两个族各有一条前置条件"，对称声明 + ILU 族 ⇒ 拒。

**触发时机**：`XfPrecond_Create` 内、**取到模式之后**、**分配任何 Arena 内存之前**
（`Precond.cpp:2184` 处，`:2188` 才 `AllocZero`）⇒
① 失败**不写出参**（符合 `Precond.cpp` 文件头的失败纪律，`:35-36`）；
② 失败**不消耗 Arena 配额**（比"先分配再失败"干净）。

**代价**：
| 维度 | 代价 | 依据 |
|---|---|---|
| 公共面 | **零变化**（不加分字段、不加参数、不加枚举成员） | `Precond.h` 的 `XfPrecond_Create` 声明签名不动；`Precond.h` 的 `XfPrecondOpts` 结构体不动 |
| ABI | **零变化**（快照条数不变） | `ilu_symmetry.md:276-279`（`FIELD_RE`/`SIG_RE`/`ENUM_RE` 各自捕获什么） |
| 实现 | **一行**条件 + 一行注释 | `Precond.cpp:2184` 已有 `needIc` 模式可仿 |
| 取数 | **零新增**（`symmetry` 已在 `:2164/2166` 取到） | `Precond.cpp:2164` |
| 新接缝 | **零新增** | 接缝 `XfCsr_PatternView` 已在 `LinalgInternal.h:79-81` |
| 语义风险 | ⚠ **声明可能与实际结构矛盾**（见下） | `Sparse.h:24-32` |

**⚠ 语义风险（必须摆到负责人面前）**：

1. **XF 的纪律原文**（`Sparse.h:24-32`）：
   > 「**对称性只由调用方声明，本层不推断、不抽查**」…「**显式校验走 `Oper.h` 的 `XfMat_CheckSymmetry`
   > （确定性、调用方按需自行调用）**；本层不自动做。」

   ⇒ 候选 a **完全站在这条纪律之内**：它读的是**声明**，不是**推断**；
   γ **不会**因为"矩阵其实不对称"而失败（它只因为"调用方**说了**对称"而失败）。
2. **「声明与实际矛盾」的处置**是 `XfMat_CheckSymmetry` 的职责（`Oper.h` 的 `XfMat_CheckSymmetry` 文档块），
   **不是** `Create` 的职责 ⇒ γ 不越权、也不重复校验。
3. **但有一处真实的语义不对称，负责人须知**：
   · IC 门是**必要条件门**（IC 在数学上**要求**对称矩阵 ⇒ 声明错了就是"选错算法"，拒绝是**帮忙**）；
   · γ 门是**否决门**（ILU 在**非对称**问题上是**合法**的 ⇒ 声明错了就**误杀合法用法**）。
   ⇒ **缓解**：XF 的 `XF_MAT_SYMMETRIC` 不只是"我声称对称"，它是**存储契约**
     （`Sparse.h` 的 `XF_MAT_SYMMETRIC` 行内注释「直解只存下三角」；`Csr.cpp:1436` 决定**只装配下三角**）⇒
     **声明为对称 ⇒ 矩阵本体就是一个下三角矩阵** ⇒ 在它上面跑 ILU **不是"算错"**，
     而是"分解了一个三角阵" ⇒ 这正是裁定 27 要禁的那件事 ⇒ 拒绝**不冤枉**这个矩阵。
   ⇒ **残余风险**：调用方**把非对称阵误声明为对称**（违约）⇒ γ 会把合法的非对称用法拒掉。
     但**这同一个违约**在 XF 里已经有三处后果（SpMV 只乘半边、`Oper.h` 的「对称矩阵按**存储的一半**参与计算」注；
     `ExpandSymmetric` 直接拒非下三角模式、`Precond.cpp:1013-1015`；
     IC 门直接拒、`Precond.cpp:2184`）⇒ γ **不新增**风险类别，只是再加一道。
4. **与裁定 27/33 的口径一致性**：`ilu_negpivot.md:375-376` 已写明 γ 的第 2 条代价
   「依赖**调用方的对称性声明**：实际对称却声明 `XF_MAT_GENERAL` ⇒ 门失效（但那属调用方违约；
   **裁定 22/27 的 PCG 门同样基于声明 ⇒ 口径一致**）」⇒ **与既有门同源，不引入新口径**。

**候选 a 的三种变体（触发范围，⚠ 待裁定）**：
| 变体 | 条件 | 代价 / 影响 |
|---|---|---|
| a-1 | `symmetry == XF_MAT_SYMMETRIC` ⇒ ILU 三族拒 | 最小、最贴裁定 27/33 的原文（「对称声明 + ILU」） |
| a-2 | `symmetry ∈ {SYMMETRIC, SKEW}` ⇒ 拒 | 反对称阵上 ILU 同样**分解的是存储半边**（`Precond.cpp:25-28`）⇒ 数学上同类问题；但 `SKEW` 的正确算法是**反对称 LDLᵀ**，XF 无此族 ⇒ 拒了也无替代 |
| a-3 | `symmetry ∈ {SYMMETRIC, SKEW, INDICATED}` ⇒ 拒 | `INDICATED`（`Sparse.h` 的 `XF_MAT_INDICATED` 行内注释，值恒 1）本质是**模式问题**、无对称性可言 ⇒ 拒它**过宽**，且 `INDICATED` 矩阵的 ILU 分解是**良定义的** |

⇒ **推荐 a-1**（与裁定 33 的字面表述「对称声明 + ILU」逐字对齐）；
a-2 / a-3 属**扩大范围**，代价是**多拒**（误杀面变大）⇒ **由负责人裁定**。

---

### 1.2 候选 b：**`XfPrecondOpts` 新增字段**（如"调用方声明本矩阵对称"）—— **不推荐**

**形态**：`Precond.h` 的 `XfPrecondOpts` 结构体加一个 `int32_t assumeSymmetric;` 之类。

**触发时机**：同候选 a（`Create` 内，取数之后、分配之前）。

**代价**：
| # | 代价 | 依据 |
|---|---|---|
| b-1 | **改公共结构体 ⇒ 改公共面 ⇒ 须走 ABI 评审**（提升 minor + 接口评审） | `ilu_symmetry.md:279`「`FIELD_RE` 只捕获字段名 ⇒ **追加字段会进快照**」；D-08 裁定 1（同款精神：**契约面的任何字都是 ABI 面**） |
| b-2 | ⚠ **更致命：`structSize` 严格相等门 ⇒ 旧调用方的 opts 立即被拒**。`Precond.h` 的 `XfPrecondOpts::structSize` 首字段明写「**首字段，必须 == sizeof(XfPrecondOpts)**（属 ABI）」，实现侧 `Precond.cpp:2123` 逐字校验 ⇒ 结构体一增长，**所有按旧尺寸填 `structSize` 的调用方当场收 `XF_BAD_PARAM`** ⇒ 不是"向前兼容"，是**当场硬断** | `Precond.h` 的 `XfPrecondOpts::structSize` 首字段、`:2123` |
| b-3 | **信息与候选 a 重复 ⇒ 两份真相**。同一个事实（矩阵对不对称）已有**唯一权威来源**（`XfMatDesc.symmetry`）⇒ 再加一个 opts 字段就必须回答"**两边不一致时谁说了算**"⇒ 新增一个**永远错不了但会错**的接口 | `Sparse.h` 的 `XfMatDesc.symmetry` 字段是唯一来源 |
| b-4 | **把"矩阵的属性"放进了"算法的选项"** ⇒ 概念错位：`opts` 描述**预条件器怎么造**，`mat` 描述**被预条件的是什么** | `Precond.h` 的 `XfPrecondOpts` 字段区（字段全是算法参数） |
| b-5 | 与 `ilu_symmetry.md:265` 的既有判断一致：「**`XfIterOpts`（加字段做校验）：不做** ——
    加字段 = 破坏性变更…且**没有可校验的新语义**——ILU 是否可用是**族属性**不是**选项**」 | `ilu_symmetry.md:265` |

**反向风险（若强行走 b）**：调用方为了绕开硬断，会开始**填错 `structSize`** 或**跳过声明** ⇒
「结构体尺寸门」这条 XF 用了很多年的 ABI 防线会被腐蚀 ⇒ **代价远大于收益**。

---

### 1.3 候选 c：**`XfPrecond_Create` 新增参数** —— **不推荐**

**形态**：`XfPrecond_Create(arena, mat, opts, pre)`（`Precond.h` 的 `XfPrecond_Create` 声明）加一个对称性参数。

**代价**：
| # | 代价 | 依据 |
|---|---|---|
| c-1 | **改公共函数签名 ⇒ 签名进 ABI 快照** ⇒ 须走 ABI 评审 | `ilu_symmetry.md:278`「`SIG_RE` 只捕获**函数声明本体**（文档注释在声明之前 ⇒ 不捕获）⇒ 改 `@note` 是 ABI 中性的」——**反过来说：改签名就是破坏性变更** |
| c-2 | **硬断**：所有旧调用方**编译不过**（不是运行期拒，是链接/编译期断）⇒ 比候选 b 更狠 | 同上 |
| c-3 | 与候选 a **信息重复**（同 b-3） | — |
| c-4 | **与 XF 的接口纪律正面冲突**：XF 的既有做法是**版本化结构体 + `structSize` 门**承载版本化演进，不是靠加参数 | `Precond.h` 的 `XfPrecondOpts` 版本化结构体注释「**版本化结构体，向前兼容的唯一形式**」；`Precond.h` 的 `XfPrecondVtable`（vtable 的 `structSize` + `version` 双版本门） |

---

### 1.4 候选 d：组合 / 其它

| # | 候选 | 代价 / 结论 |
|---|---|---|
| **d-1** | **在 `Create` 内部调 `XfMat_CheckSymmetry`（把「显式校验」变成 `Create` 的隐式步骤）** | ❌ **与纪律正面冲突**：`Sparse.h:24-32` 明写「本层不自动做」、`Oper.h:18-22` 明写「对称性校验做成**可调用入口**，而非 `XfMat_Solve` 的隐式步骤」⇒ γ 若在 `Create` 里自动校验，等于把**声明**降格成**推断**；而且 `CheckSymmetry` 是 **O(nnz) 抽样**（`Oper.h` 的 `XfMat_ProbeSymmetry` `@warning`：「抽样是 O(nnz) 的等价代价…存在抽样通过但实际不对称的矩阵（对抗性构造）。**它是显式防御，不是证明**」）⇒ 把不证明的东西放进热路径 ⇒ **不可** |
| **d-2** | **新立一个对称专用入口**（如 `XfPrecond_CreateSym`） | ❌ 过重：新增公共入口 ⇒ 走 ADR-0016「新增入口一律新建头」（`D-10-dense-rulings.md:185-186`）⇒ 新头 + 新 ABI 面 + 新测试面，而**问题并不需要一个新入口** |
| **d-3** | **新增一个层内接缝**（暴露对称性） | ❌ **不需要**：`XfCsr_PatternView` 已经回传对称性（`LinalgInternal.h:79-81` / `Csr.cpp:512-537`）⇒ **零新增接缝** |
| **d-4** | **从公共面读对称性**（新增 `XfMat_Symmetry` 公共入口） | ❌ 同 d-2：改公共面 ⇒ ABI 评审；而收益是零（内部接缝已够） |
| **d-5** | **组合 a + b/c（声明以 `opts` 为准，矩阵声明为辅）** | ❌ 制造"两份真相"，且要回答"谁说了算" ⇒ 与 b-3 / c-3 同因 |
| **d-6** | **不设门，只把"ILU 不得用于对称问题"写进头注（β 全量）** | ⚠ 是**合法的兜底**（若负责人裁定 γ **不做**）：但 β 的第 3 条代价已由 `ilu_negpivot.md:357-358` 写明——「β **不解决对称路径的准入**…**其它**使用 ILU 的路径没有闸门」⇒ **只做 β ⇒ 裁定 27 的结论落不到公共契约**（裁定 29 正是为此而立） |

---

### 1.5 候选小结与推荐

| 候选 | 公共面 | ABI | 新取数路径 | 语义风险 | 推荐度 |
|---|---|---|---|---|---|
| **a** 读句柄的对称性声明 | **零变化** | **零变化** | **零** | 依赖调用方声明（与既有门同源） | ★★★★★ |
| b `XfPrecondOpts` 加字段 | 改结构体 | **破坏性**（+ `structSize` 硬断） | 零 | 两份真相 | ★☆☆☆☆ |
| c `Create` 加参数 | 改签名 | **破坏性**（编译期硬断） | 零 | 两份真相 | ★☆☆☆☆ |
| d-1 `Create` 内自动校验对称性 | 零 | 零 | 零 | **违反「不推断」纪律** + O(nnz) 热路径 | ☆☆☆☆☆ |
| d-2/d-4 新公共入口 | 改公共面 | 破坏性 | 零 | 过重 | ☆☆☆☆☆ |

⇒ **推荐候选 a（变体 a-1）**。核心理由一句话：
**γ 要的「这个矩阵是对称的」这个信息，在 XF 里不是"要新增的"，而是"已经在 `Create` 的栈上、且已被两个族用来做准入判断"的**；
⇒ γ 的实现代价 = **一个 `if`**，公共代价 = **零**。

> ⚠ **附注（诚实登记）**：任务书写的「见 `docs/DEFECTS/D-10-dense-rulings.md` 裁定 30 同款精神」——
> **D-10 里没有裁定 30**（该文件的裁定编号自 39 起：`D-10-dense-rulings.md:11-436`）。
> **同款精神的实际落点**是：① `include/XF/Linalg/Sparse.h:24-32`（对称性只由调用方声明、本层不推断不抽查、
> 显式校验走 `Oper.h` 的 `XfMat_CheckSymmetry`）；② `D-10-dense-rulings.md:61-72`（**裁定 155** ③/④：
> 「两者都**不做**对称性自动检查」「`XfDense_CheckSymmetry` 是**唯一的显式校验入口**」）。
> ⇒ 候选 a 与该精神**同向**：γ 读**声明**、不**推断**、不**自动校验**。

---

## 2. 期望码：候选与语义差别（**由负责人裁定**）

### 2.1 三个候选码的**语义差别**

| 码 | 定义原文（`Status.h`） | 严重级 | 语义内核 | 调用方的正确动作 |
|---|---|---|---|---|
| **`XF_LINALG_PRECOND_APPLIC`** | `Status.h` 的 `XF_LINALG_PRECOND_APPLIC` 定义行「预条件器不适用于该矩阵（**形状/对称性不符**）」 | **SERIOUS**（`Status.cpp:173-177` 的 default 分支） | **算法前提不满足** ⇒ 换一个**算法/族** | 换族重试（`Precond.h` 的 `XfPrecond_Create` `@retval XF_LINALG_PRECOND_APPLIC` 段原话：「该算法对当前矩阵不适用——**调用方应换算法而不是调容差**」） |
| **`XF_LINALG_SHAPE`** | `Status.h` 的 `XF_LINALG_SHAPE` 定义行「矩阵形状/行归属不满足调用方前提」 | **SERIOUS** | **形状/归属**不匹配（长度、值型、阶数、矩阵非 SPD） | 改尺寸/改字段/改矩阵前提 |
| **`XF_LINALG_ILL_COND`** | `Status.h` 的 `XF_LINALG_ILL_COND` 定义行「病态：条件数超阈值，**解已不可信**」 | **FATAL**（`Status.cpp:165-171`） | **结果不可信** | 丢弃整个 Analysis |
| `XF_BAD_PARAM` | — | — | **参数本身非法** | 查入参 |
| `XF_NOT_IMPLEMENTED` | — | **MILD**（`Status.cpp:160-163`） | **该族未实现** | 可忽略（重试无意义） |

### 2.2 逐个分析

**① `XF_LINALG_PRECOND_APPLIC`**
- ✅ **码的定义文字本身就含"对称性不符"**（`Status.h` 的 `XF_LINALG_PRECOND_APPLIC` 定义行）⇒ γ 是这个码的**字面用例**。
- ✅ **IC 门已在用同一码**（`Precond.cpp:2185`）⇒ γ ⇒ **同入口、同形状、同码**（这正是裁定 33 ③ 说的「**同 IC 门**」）。
- ✅ **已在 `Create` 的失败矩阵里**（`Precond.h` 入口失败矩阵的 `XfPrecond_Create` 行：「`XfPrecond_Create` BAD_PARAM / **PRECOND_APPLIC** / OOM / NOT_IMPLEMENTED」）⇒ 选它 ⇒ **公共失败矩阵零改动**（选 SHAPE 反而**要**在 `Create` 行**新增**一个码 ⇒ 改冻结头的失败矩阵）。
- ✅ **严重级匹配**：SERIOUS =「操作失败、内核状态完好、可重试」（`Status.cpp:173`）——γ 失败时**内核状态完好**（不写出参、不消耗配额、换个族即可）、**可重试**（换族重试）⇒ **恰好**。
- ⚠ **但要如实登记一条口径分叉**（**不要在提案里藏**）：**同层同错同码**（D-06 裁定 4 / D-08 裁定 16）在 L2 内部**已经分叉**：
  · **Precond 侧**（`Create`）用 `PRECOND_APPLIC` 表达「算法前提不满足」—— IC 非对称（`Precond.cpp:2185`）、IC 非 SPD（`Precond.cpp:625-627`）、AMG 非下三角（`Precond.cpp:1013-1015`）、AMG 前提不足（`Precond.cpp:1166`）、ILU 零主元（`Precond.cpp:453/457/554`）；
  · **Iter 侧**（PCG）用 `SHAPE` 表达「算法前提不满足（矩阵非 SPD）」—— `Iter.h` 的 `XfIter_Solve` `@return`「矩阵非 SPD」句、文件头「矩阵非 SPD 用 `XF_LINALG_SHAPE`」句（明写「矩阵非 SPD 用 `XF_LINALG_SHAPE`，否则调用方会丢弃整个 Analysis」）。
  ⇒ **选 PRECOND_APPLIC = 站 Precond 侧的既有惯例**（γ 的落点就在 Precond 侧 ⇒ 这一侧是对的）；**选 SHAPE = 站 Iter 侧的惯例**。
  ⇒ ⚠ 这条分叉**已登记在案**（D-10 裁定 42「跨族码义分叉登记」：`D-10-dense-rulings.md:50-59`）⇒ **本提案不主张消解它**，只要求负责人知道 γ 会落在哪一侧。

**② `XF_LINALG_SHAPE`**
- ⚠ **码义偏窄**：`Status.h` 的 `XF_LINALG_SHAPE` 定义行说的是「矩阵**形状**/行归属不满足调用方前提」。「对称性不符」被塞进 SHAPE 会让它**同时**承担三种事：长度错配（`Precond.h` 的 `XfPrecond_Apply` `@retval XF_LINALG_SHAPE` 段）、值型错配、算法前提不满足（`Iter.h` 文件头「矩阵非 SPD 用 `XF_LINALG_SHAPE`」句）⇒ **诊断价值下降**。
- ❌ **要改冻结头的失败矩阵**：`Precond.h` 入口失败矩阵的 `XfPrecond_Create` 行**当前没有** SHAPE ⇒ 选它 ⇒ `Create` 行**新增**一个码 ⇒ 动既有冻结头 ⇒ 按 D-10 裁定 42 ② 的同款理由「改既有 `Oper.h` 的失败矩阵 = 动既有冻结头 = ABI 破坏性变更 ⇒ 须走 minor 提升 + 接口评审，**收益远小于代价**」。
- ⚠ **严重级虽然同为 SERIOUS**（`Status.cpp:173-177`），但**补救动作不同**：SHAPE 引导调用方去"改输入/改形状"，而 γ 的正确动作是"**换族**"（ILU → IC / SA_AMG）⇒ SHAPE 会**误导**。

**③ `XF_LINALG_ILL_COND`（不建议）**
- ❌ **FATAL 过重**：D-10 裁定 42 ① 已用同款理由驳过：「『矩阵不对称』是**调用方输入错**（改输入即可）⇒ 惩罚与错误级别不匹配」；`Oper.h` 的 `XfMat_CheckSymmetry` `@retval XF_LINALG_ILL_COND` 段用 ILL_COND 是因为它判的是"**声明与实际不符 ⇒ 解已不可信**"；γ 判的是"**声明对称 ⇒ 这个族不适用**"，**解的可信度毫无问题**（根本没解）⇒ 语义不同层。
- ❌ 且 γ **不该**与 `CheckSymmetry` 同码 —— 后者是"**声明撒谎了**"，γ 是"**声明属实，但族选错了**"。

**④ `XF_BAD_PARAM`（不建议）**：入参**完全合法**（矩阵句柄有效、opts 合法、族合法）⇒ 归到"参数本身非法"会**掩盖**真实原因（`Precond.h` 的 `XfPrecond_Apply` `@retval XF_BAD_PARAM` 段明写 BAD_PARAM 留给「参数**本身**非法（NULL 指针、越界枚举、`structSize` 不符等）」）。

**⑤ `XF_NOT_IMPLEMENTED`（不建议）**：MILD（可忽略）且语义是"**该族未实现**"；ILU 三族**已实现**（`Precond.cpp:276-277` 的 `PlanFor` ILU 分支 + `:2233-2243` 的模式统计分支）⇒ 报"未实现"是**撒谎**。

### 2.3 推荐（**待负责人裁定**）

⇒ **推荐 `XF_LINALG_PRECOND_APPLIC`**。理由按重要性：
1. **码的定义文字直接覆盖**（「形状/**对称性不符**」，`Status.h` 的 `XF_LINALG_PRECOND_APPLIC` 定义行）；
2. **同 IC 门、同码、同路径**（`Precond.cpp:2185`）⇒ 兑现裁定 33 ③ 的字面要求；
3. **公共失败矩阵零改动**（`Precond.h` 入口失败矩阵的 `XfPrecond_Create` 行已列）⇒ **不动冻结头**；
4. **严重级正确**（SERIOUS：内核完好、可换族重试）；
5. **补救动作正确**（换族，不是改输入）。

⚠ **负责人需一并裁定的两个相关点**（不属本提案的选码，但会改落地形态）：
- **γ 是否也覆盖 `XfPrecond_EstimateMemory`？**（IC 的先例是**两处都拒**：`Precond.cpp:2184` 与 `:2634-2636`）⇒ 建议**是**（理由见 §3.3）。
- **γ 的适用范围是 a-1 / a-2 / a-3 哪一个？**（见 §1.1 末表）⇒ 建议 **a-1**。

---

## 3. 与既有 IC 门的一致性：**能否复用同一条路径？**

### 3.1 IC 族现在**怎么**拒的（逐条，指到行）

| # | 事实 | 位置 |
|---|---|---|
| 1 | IC 族在 `Create` 里**由 `needIc` 布尔量**识别 | `src/Linalg/Precond/Precond.cpp:2183` |
| 2 | **拒绝点就在 `Create` 内**，取数之后、分配之前 | `src/Linalg/Precond/Precond.cpp:2184-2186` |
| 3 | 拒绝条件：`symmetry != XF_MAT_SYMMETRIC` | `src/Linalg/Precond/Precond.cpp:2184` |
| 4 | 拒绝码：**`XF_LINALG_PRECOND_APPLIC`** | `src/Linalg/Precond/Precond.cpp:2185` |
| 5 | 该行自带注释：`///< IC 要求对称（SPD）矩阵` | `src/Linalg/Precond/Precond.cpp:2185` |
| 6 | `symmetry` 的来源：`XfCsr_PatternView`（层内接缝） | `src/Linalg/Precond/Precond.cpp:2164`（声明）、`:2166`（取值） |
| 7 | **第二道 IC 门**（`EstimateMemory`） | `src/Linalg/Precond/Precond.cpp:2634-2636`（`if (opts->kind == XF_PRECOND_IC && symmetry != XF_MAT_SYMMETRIC) return XF_LINALG_PRECOND_APPLIC;`） |
| 8 | IC 的**数值级**门（非 SPD ⇒ 负主元） | `src/Linalg/Precond/Precond.cpp:625-627`（`di < 0.0` ⇒ `XF_LINALG_PRECOND_APPLIC`） |
| 9 | 既有测试**已钉住**这条门 | `tests/Unit/Linalg/TestPrecond.cpp:532-535`（「IC 用在非对称矩阵上 ⇒ 前提不满足（PRECOND_APPLIC）」） |

### 3.2 γ 能否**复用同一条路径**？—— **能，且是同一处代码**

**结论：能。** γ 的实现形态 = **把 `Precond.cpp:2184` 的 `needIc` 条件扩成"两个族各有一条前置条件"**，
或者更保守：**紧邻着加一条同形状的 `if`**（两行、同一处、同一码、同一注释风格）。

**为什么必然能**：
1. `symmetry` **已经在 `Create` 的作用域里**（`:2164` 取、`:2166` 得）⇒ **零新增取数**；
2. IC 门**已经**是这个形状 ⇒ γ 是**复制**而不是**发明**；
3. 同样的成对门在 `EstimateMemory` 里也已存在（`:2634-2636`）⇒ **两处都有现成模板**。

**⚠ 但「同一处代码」有一条硬约束（落点顺序）**：

```
Precond.cpp:2129  if (opts->kind < XF_PRECOND_NONE || opts->kind > XF_PRECOND_USER) return XF_BAD_PARAM;
Precond.cpp:2134  if (opts->kind == XF_PRECOND_USER) { … }        // USER 族：参数原样交给用户 ⇒ 不受 γ 影响
Precond.cpp:2155  if (opts->kind == XF_PRECOND_ILUB || opts->kind == XF_PRECOND_HM_AMG) return XF_NOT_IMPLEMENTED;
Precond.cpp:2166  XF_PROPAGATE(XfCsr_PatternView(mat, …, &symmetry, &valueKind));
Precond.cpp:2184  if (needIc && symmetry != XF_MAT_SYMMETRIC) return XF_LINALG_PRECOND_APPLIC;
                   ↑↑↑ γ 的门**必须落在这里或紧邻其后** ↑↑↑
```

| 落点 | 后果 | 判定 |
|---|---|---|
| 放在 `:2155` **之前** | `ILUB` / `HM_AMG` 在对称矩阵上会从 `NOT_IMPLEMENTED` 变成 `PRECOND_APPLIC` ⇒ **`TestPrecondAmg.cpp:1034-1036` 会红** | ❌ **禁止** |
| 放在 `:2134`（USER 族）**之前** | USER 族（调用方自实现）会被 XF 的族级规则管 ⇒ 越权（`Precond.h` 文件头「USER 族例外」段明写 USER 族的码由用户实现自己表达） | ❌ **禁止** |
| 放在 `:2157` **之后 / `:2184` 附近** | ILUB/HM_AMG 仍返 `NOT_IMPLEMENTED`；USER 族不受影响；IC 门与 γ 门并列 | ✅ **唯一可接受** |

### 3.3 γ 是否也要覆盖 `XfPrecond_EstimateMemory`？（**待裁定**，但事实要点清）

| 事实 | 位置 |
|---|---|
| `EstimateMemory` **已有第二道 IC 门**（非对称 ⇒ `PRECOND_APPLIC`） | `Precond.cpp:2634-2636` |
| `EstimateMemory` 的定位是**构造前的选型依据**（"可在选型循环里反复调用对比 ILU0/ILUT/AMG 三条路线的预算"） | `Precond.h` 的 `XfPrecond_EstimateMemory`「本入口不分配任何内存」`@note` |
| `EstimateMemory` 也读对称性（同一接缝） | `Precond.cpp:2630` |
| AMG 族对 `XF_MAT_SKEW` 也拒 —— **且同样是两处** | 构造期 `Precond.cpp:2052-2053`（`CreateAmg` 内）+ 选型期 `:2649-2650`（`EstimateMemory` 内） |

⇒ **若 γ 只改 `Create` 不改 `EstimateMemory`**，会出现「**对称声明 + ILU ⇒ 预算算得出、构造却失败**」⇒
选型循环（`Precond.h` 的 `XfPrecond_EstimateMemory`「本入口不分配任何内存」`@note` 明写它就是给选型循环反复调的）**仍会把 ILU 选上** ⇒
失败被**推迟到构造期** ⇒ **诊断被推迟** ⇒ 与 γ 的初衷（快失败、语义精确）相悖。
⇒ **建议：同 IC 惯例，两处都拒**（**待负责人裁定**）。

> 📌 **XF 既有惯例的旁证（加强这条建议）**：XF 里**每一个**基于对称性的族门**都成对存在**——
> IC 门在 `Create`（`:2184-2186`）**与** `EstimateMemory`（`:2634-2636`）各一道；
> AMG 的 SKEW 门在 `CreateAmg`（`:2052-2053`）**与** `EstimateMemory`（`:2649-2650`）各一道。
> ⇒ **"只改构造期"在本层是例外，不是惯例** ⇒ γ 若只改一处，反而与既有惯例**不一致**。

### 3.4 γ 与**既有 PCG 侧门**的关系（裁定 27 的落点）——**必须一并裁定**

`src/Linalg/Iter/Iter.cpp:397-409` 已有一条**按族**（不按声明）的 ILU 快失败：

```
Iter.cpp:397  if (kindOfPre == XF_PRECOND_ILU0 ||
Iter.cpp:398      kindOfPre == XF_PRECOND_ILUK ||
Iter.cpp:399      kindOfPre == XF_PRECOND_ILUT) {
Iter.cpp:400-407    /* 注释：ILU 族在 PCG 路径上不适用 …  ⇒ 快失败 */
Iter.cpp:408      return Fail(report, XF_LINALG_PRECOND_APPLIC);
```

| 事实 | 后果 |
|---|---|
| 这条门**按 `kind`** 判断，**不读**矩阵的对称性声明 | 它对**任何**矩阵上的 ILU 都拒 ⇒ **比 γ 更严**（γ 只拒"声明对称"的那部分） |
| γ 落地后，**对称声明**的矩阵**连 ILU 预条件器都构造不出来** | ⇒ PCG 侧那条门**从公共面**看，**只在"非对称声明 + ILU"时才可达** |
| ⇒ 这条分支**不是死代码**（仍可达：GENERAL 声明的矩阵上构造 ILU0 ⇒ 传给 PCG ⇒ 仍在 `Iter.cpp:408` 快失败） | ⇒ **G10 死选项门禁不会因 γ 判红**；但**测试的构造方式必须改**（见 §4.A.4） |
| ⇒ **裁定 27 的语义是否被 γ 削弱？** | **没有**：裁定 27 说「ILU 不得用于任何对称问题的预条件」；γ 把它**前移到构造期**（更早、更准）；`Iter.cpp:397-409` 仍是**第二道防线**（拦住"非对称声明但其实是对称矩阵"的违约场景） |

⇒ **建议**：**两条门并存**（γ = 构造期准入；`Iter.cpp` = 迭代期族级防线），**并把这条并存关系写进 `Iter.h` 的 `@note`**（裁定 29 的第三处补写正好在那个位置）。

---

## 4. 受影响面（逐条，带 文件:行）

### 4.A 哪些**既有测试**会红（**不止任务书已知的一处**）

> 判据：**任何在 `XF_MAT_SYMMETRIC` 声明的矩阵上构造 ILU0/ILUK/ILUT 并要求成功的断言**。
> 扫描方法：对 `tests/` 全树 grep `XF_MAT_SYMMETRIC` × `XF_PRECOND_ILU*`（本项只读扫描，未改任何测试文件）。

#### **A.1（任务书已知）`tests/Unit/Linalg/TestPrecond.cpp:419-426` —— 用例 1「判据 ①」**

```
TestPrecond.cpp:419  /* 读法 A：XF_MAT_SYMMETRIC（只存下三角）——判据 ① 的断言对象 */
TestPrecond.cpp:420  const XfMat matSym = MakeRealMat(arena, g.lower, XF_MAT_SYMMETRIC, g.n);
TestPrecond.cpp:423  MakeOpts(&opts, XF_PRECOND_ILU0, 0);
TestPrecond.cpp:425  XF_REQUIRE_ST("Create(ILU0, 对称存储)",
TestPrecond.cpp:426                XfPrecond_Create(arena, matSym, &opts, pre.As()));
```

- **现象**：`XF_REQUIRE_ST`（**硬失败**）⇒ **整个用例 1 中止**（不是"一条断言红"）。
- ⚠ **连带的更大损失**：用例 1 里**还挂着另外两条判据**，γ 一并带走：
  | 判据 | 位置 | 性质 |
  |---|---|---|
  | 判据 ① 的**冻结断言**「\|A−M\|max ≤ 1e-12·\|A\|max」 | `TestPrecond.cpp:434-435`（RecoverM）+ `:444-448`（断言） | 队列项 `PRECOND-ILU` 的 acceptCriteria ①（`queue.json:226`） |
  | 判据 ① 的**非退化判据**（全存储 ILU(0)：`1e-6·\|A\| < \|A_full−M_full\| < 0.5·\|A\|`） | `TestPrecond.cpp:456-472`（`:471-472` 是两条断言） | 队列项 `PRECOND-INT` 的 acceptCriteria ③（`queue.json:460`）**新增**的非退化判据 |
  | 读法 B（对称补全）的**诊断打印** | `TestPrecond.cpp:450-454` | 诊断项（非判据） |
- ⇒ **结论**：这个用例**不能只"翻一条断言"** ⇒ 正确做法是**重构**：把"对称存储 + ILU0 ⇒ 构造成功"改成
  "对称存储 + ILU0 ⇒ `XF_LINALG_PRECOND_APPLIC`"（**新判据**），并把**读法 A 的 \|A−M\| 判据迁移到全存储读法**
  （与既有的读法 C 合并），**保证冻结判据一条不少**。
  ⇒ ⚠ **改既有冻结测试的断言必须由负责人裁定并落 `docs/DEFECTS/`**（`queue.json:1649` 原文如此）。

#### **A.2（新增发现）`tests/Unit/Linalg/TestIter.cpp:1005` + `:1029-1032` + `:1045-1046` —— 用例 C「预条件器通道」**

```
TestIter.cpp:1005  XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
TestIter.cpp:1029-1032  const FamilyCase fams[7] = {{XF_PRECOND_NONE, true}, {XF_PRECOND_JACOBI, true},
                                                  {XF_PRECOND_ILU0, false}, {XF_PRECOND_ILUK, false},
                                                  {XF_PRECOND_ILUT, false}, {XF_PRECOND_IC, true},
                                                  {XF_PRECOND_SA_AMG, true}};
TestIter.cpp:1045  const XfStatus pst = XfPrecond_Create(arena, mat, &po, pre);
TestIter.cpp:1046  XF_REQUIRE_ST("XfPrecond_Create", pst);
```

- **现象**：`mat` 是**对称声明** ⇒ ILU0/ILUK/ILUT 三族构造失败 ⇒ `:1046` 的 `XF_REQUIRE_ST` **硬失败** ⇒ **整个用例 C 中止**。
- ⚠ **连带的更大损失**：用例 C **正是裁定 27 的证据来源**：
  | 证据 | 位置 | 作用 |
  |---|---|---|
  | **对称性探针**（`PrecondSymDefect`，各族 M⁻¹ 的不对称度） | `TestIter.cpp:1047-1056`（断言 `:1052-1055`） | **裁定 27 的实测证据**（ILU 族 defect > 1e-6 vs IC/AMG ≤ 1e-12） |
  | **各内建族各派发一次** | `TestIter.cpp:1016`、`:1057-1069` | 族级派发覆盖 |
  | **PCG 侧对 ILU 族的显式拒绝**（`else` 分支） | `TestIter.cpp:1081-1089`（断言 `:1083`/`:1085`/`:1086`/`:1088`） | **裁定 27 在 PCG 路径上的行为契约**（快失败、0 次迭代、解逐位不变） |
- ⇒ **结论**：这**不是**"改一条断言"，是**要把裁定 27 的证据重新注入**：
  **建议**把 ILU 三族的探针改到**全存储 + `XF_MAT_GENERAL` 声明**的矩阵上（`TestIter.cpp` 里已有 `MakeGeneral3x3` 这类工具，
  `TestIter.cpp:437-463`）⇒ **对称性探针的数学事实一字不变**（探针量的是 M⁻¹ 的不对称度，与矩阵声明无关 ——
  `ilu_symmetry.md:141-142` 已实测「`low` 与 `lowG` 两列逐行相同 ⇒ ILU 族**完全不读对称性声明**」），
  **但要如实登记**：「探针矩阵由对称声明改为一般声明，探针数值口径不变（ILU 不读声明）」。

#### **A.3（新增发现）`tests/Unit/Linalg/TestIter.cpp:1187` + `:1326-1329` —— 用例 D「失败矩阵」**

```
TestIter.cpp:1187  XF_REQUIRE_ST("XfMat_CreatePattern", BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat));
TestIter.cpp:1326  po.kind = XF_PRECOND_ILU0;
TestIter.cpp:1329  XF_REQUIRE_ST("XfPrecond_Create(ILU0)", XfPrecond_Create(arena, mat, &po, pre));
TestIter.cpp:1335  XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC);   // PCG 侧快失败
```

- **现象**：对称声明 ⇒ ILU0 **构造不出来** ⇒ `:1329` 硬失败 ⇒ **整个用例 D 中止** ⇒
  **失败矩阵里 `XF_LINALG_PRECOND_APPLIC` 的 PCG 侧条目（`:1335-1339`）被带走**。
- ⇒ **正确做法**：把这条用例的 ILU0 预条件器**建在 `XF_MAT_GENERAL` 声明的矩阵上** ⇒
  既保住 `Iter.cpp:397-409` 的 PCG 侧快失败（**那条分支仍然可达**、仍然要测），又符合 γ。
  ⇒ **这同时是 γ 落地后该分支可达性的唯一公开面路径** ⇒ **必须保留这条断言**。

#### **A.4（扫描结论）**以下**不**会红（但需在提案里点名，避免落地时误改）

| 位置 | 为什么不受影响 |
|---|---|
| `tests/Unit/Linalg/TestPrecond.cpp:486` + `:503`（ILUK）/ `:515`（ILUT） | `matSym`（`:486`）**只**给 IC 用（`:525`）；ILUK/ILUT 用的是 `matFull`（`:487`，`XF_MAT_GENERAL`）⇒ 声明是 GENERAL ⇒ γ 不触发 |
| `tests/Unit/Linalg/TestPrecond.cpp:547-559`（零对角/缺对角 ⇒ `PRECOND_APPLIC`） | 矩阵是 `XF_MAT_GENERAL`（`:545`/`:555`）⇒ 仍走**零主元**那条路（`Precond.cpp:453/457/554`）⇒ **码不变、断言不变** |
| `tests/Unit/Linalg/TestPrecond.cpp:836-854`、`:912-920`（reuseSymbolic / 确定性） | 矩阵是 `XF_MAT_GENERAL`（`:836-837`、`:912`）⇒ 不受影响 |
| `tests/Unit/Linalg/TestPrecond.cpp:973-1002`（内存模型，ILU0/ILUT 在 `kinds[4]` 里） | 矩阵是 `XF_MAT_GENERAL`（`:970`）⇒ 不受影响 |
| `tests/Unit/Linalg/TestPrecond.cpp:1046-1060`（Refactor 同构/不同构） | `mat` 是 GENERAL（`:1046`）；`matOther` 是 SYMMETRIC（`:1047`）但**只**用于 Refactor 的"模式不同构 ⇒ BAD_PARAM"（`:1060`）⇒ **Refactor 不走 `Create`** ⇒ 不受影响 |
| `tests/Unit/Linalg/TestPrecondAmg.cpp:1026-1036`（HM_AMG/ILUB ⇒ NOT_IMPLEMENTED） | 矩阵是 SYMMETRIC，但 ILUB/HM_AMG 在 `Precond.cpp:2155-2157` **提前**返 `NOT_IMPLEMENTED` ⇒ **只要 γ 的门落在 `:2157` 之后就不受影响**（见 §3.2 的落点约束） |
| `tests/Unit/Linalg/TestIter.cpp:1103`、`:1128-1129`、`:1379`、`:1541`（IC / JACOBI / USER） | 都不是 ILU 族 ⇒ 不受影响 |
| `src/Linalg/Iter/Iter.cpp:397-409`（PCG 侧 ILU 门） | 源码**不改**（γ 不动迭代器）⇒ 不受影响；**但其测试的构造方式要改**（A.3） |

### 4.B 哪些**公开契约**要改

#### **B.1 `include/XF/Linalg/Precond.h`**

| # | 位置 | 改什么 | ABI |
|---|---|---|---|
| 1 | `Precond.h` 的 `typedef enum XfPrecondKind` 及其**之前**的族能力块注释位 | **裁定 29 第①处**：族能力块注释（写在枚举体**之前**）——「ILU 族（ILU0/ILUK/ILUT）**不产生对称分解** ⇒ 其 M⁻¹ 不对称 ⇒ 不得用于对称问题；对称问题上合法族为 NONE / JACOBI / IC / SA_AMG」+ **γ 的新语义**（「矩阵声明 `XF_MAT_SYMMETRIC` 时，ILU 三族在 `Create` 被拒」） | **中性**（枚举体**之前**的注释不进快照；`ilu_symmetry.md:277`） |
| 2 | `Precond.h` 的 `XfPrecond_Create` `@return` / `@retval` 段 | 补写：「矩阵声明 `XF_MAT_SYMMETRIC` 时，ILU0/ILUK/ILUT 返回 `XF_LINALG_PRECOND_APPLIC`」（**`@return` 段已提到 PRECOND_APPLIC** ⇒ **只是把适用面写具体**，不是新增码） | **中性**（文档注释不进快照；`ilu_symmetry.md:278`） |
| 3 | `Precond.h` 的 `XfPrecond_Apply` `@note`「ILU/ILUT 不保证 M⁻¹A 的特征落在单位圆内」旁 | **裁定 29 第③处**：补「**且 ILU 族不产生对称分解 ⇒ 其 M⁻¹ 不对称**（不得用于 PCG）」 | **中性** |
| 4 | `Precond.h` 入口失败矩阵的 `XfPrecond_Create` 行 | **无改动**（`PRECOND_APPLIC` **已列**）⇒ 这是选它的直接收益 | **无** |
| 5 | `Precond.h` 的 `XF_PRECOND_ILU0/ILUK/ILUT` **行内 `///<` 注释** | ⚠ **明令禁止改动** —— 行内注释**进** ABI 快照（D-08 裁定 1；`ilu_symmetry.md:276`）⇒ 族能力说明只能写在**枚举体之前**的块注释里 | **破坏性**（若改） |

#### **B.2 `include/XF/Linalg/Iter.h`**

| # | 位置 | 改什么 | ABI |
|---|---|---|---|
| 1 | `Iter.h` 的 `XfIter_Solve` `@note` 段（裁定 29 第②处建议落在「失败检查的顺序」之前） | 补写：「**ILU 族不适用于本族（PCG）**：M⁻¹ 不对称 ⇒ 共轭性前提不成立 ⇒ 本入口对这三族恒返 `XF_LINALG_PRECOND_APPLIC`（快失败、0 次迭代、解逐位不变）」+ **γ 的并存关系**（「`Create` 侧另有**对称声明门**（γ）：声明为 `XF_MAT_SYMMETRIC` 的矩阵上，ILU 三族**连构造都不成立** ⇒ 本条是**第二道防线**，覆盖"声明违约"的情形」） | **中性** |
| 2 | `Iter.h` 的入口失败矩阵（`XfIter_Solve` 行） | **无改动**（`PRECOND_APPLIC` 已列） | **无** |

#### **B.3 其它公共头**

| 头 | 结论 |
|---|---|
| `include/XF/Linalg/Sparse.h` | **无改动**（对称性声明契约已在 `:152-158`/`:173`） |
| `include/XF/Core/Status.h` | **无改动**（`XF_LINALG_PRECOND_APPLIC` 已定义，`:152`；严重级 SERIOUS 已在 `Status.cpp:173-177`） |

> ⚠ **顺带发现的一处契约缺陷（不属本提案的 owns，登记待负责人处置）**：
> `include/XF/Linalg/Sparse.h:182` 的行内注释写「矩阵对称性（由**调用方**声明，**本层只做抽样校验**）」——
> 而同文件的头注 `:24-32` 明写「**本层不推断、不抽查**…显式校验走 `Oper.h` 的 `XfMat_CheckSymmetry`」⇒
> **同一头内两处口径矛盾**（行内注释是 rev4 之前的残留）⇒ 建议登记为**契约订正项**（纯注释，ABI 中性）。

### 4.C 哪些**行为**会变（族 × 入口）

| 入口 | 族 | 现状 | γ 后 | 依据 |
|---|---|---|---|---|
| `XfPrecond_Create` | **ILU0 / ILUK / ILUT** + 矩阵声明 `XF_MAT_SYMMETRIC` | **构造成功** | **返回 `XF_LINALG_PRECOND_APPLIC`**（不写出参、不消耗配额） | 新门（落点 `Precond.cpp:2184` 附近） |
| `XfPrecond_Create` | ILU 三族 + `XF_MAT_GENERAL`（或 SKEW/INDICATED，取决于范围裁定） | 构造成功 | **不变** | 门只在对称声明下触发 |
| `XfPrecond_Create` | NONE / JACOBI / **IC** / SA_AMG / **USER** / **ILUB** / **HM_AMG** | 各按既有 | **全部不变** | IC 门不动；USER 在 `:2134` 提前返回；ILUB/HM_AMG 在 `:2155` 提前返回 |
| `XfPrecond_EstimateMemory` | ILU 三族 + 对称声明 | 返回预算 | ⚠ **待裁定**（建议同 IC 惯例也拒） | `Precond.cpp:2634-2636` 的 IC 先例 |
| `XfPrecond_Apply` / `AskMem` / `AskAmgConfig` | 全部 | — | **不变**（构造已被拒，压根到不了这里） | — |
| `XfPrecond_Refactor` | ILU 三族 | 校验阶数 + 模式指纹 | **不变**（`Precond.cpp:2501-2503` **不**比对对称性声明） | ⚠ **须登记**：对称性声明在**构造期**被冻结；`Refactor` 传入的矩阵声明**不**被复核 ⇒ 模式相同 ⇒ 实践上同声明 ⇒ 低风险，但**必须写进契约** |
| `XfIter_Solve`（PCG） | ILU 三族 | `PRECOND_APPLIC` 快失败（`Iter.cpp:408`） | **不变**（但**可达性收窄**：对称声明的矩阵上 ILU 构造不出来 ⇒ 该分支只在"非对称声明 + ILU"时可达 ⇒ 见 A.3） | `Iter.cpp:397-409` |
| **数值行为** | ILU 分解 / 施加 | — | **完全不变**（γ 是纯准入门，**不碰** `FactorIlu` 的任何数值路径） | ⚠ 但队列项 `PRECOND-ILU` 的 acceptCriteria ④「既有 ILU 族的分解/施加数值行为**一条不许变**」**在数值层面不被违反**；**被违反的是"对称声明的矩阵上仍能构造"这一条可观察行为** ⇒ 须在裁定里显式豁免/改写该条 |

---

## 5. 消零条件与落地项拆分建议

### 5.1 消零条件（**逐条可执行、可验收**）

| # | 消零条件 | 验收手段 |
|---|---|---|
| Z-1 | 负责人的裁定**落到台账**（期望码 + γ 的范围 + 是否覆盖 `EstimateMemory` + 是否覆盖 `Refactor` 的声明复核） | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md` 新增一条裁定（或新台账篇），**并同步 `docs/BACKLOG/queue.json`** |
| Z-2 | `Precond.cpp` 的 `Create` 里出现对称门：**对称声明 + ILU 三族 ⇒ `XF_LINALG_PRECOND_APPLIC`**，且**落点在 `:2157` 之后** | 源码复核 + 新断言（见 Z-4） |
| Z-3 | （若裁定）`EstimateMemory` 同步有对称门 | 同上 |
| Z-4 | **新断言**（钉住 γ）：对称声明 + ILU0/ILUK/ILUT ⇒ `XF_LINALG_PRECOND_APPLIC`；**且出参槽位未被改写**（沿用 `TestPrecond.cpp:548-552` 的 guard 形态） | `tests/Unit/Linalg/TestPrecond.cpp` |
| Z-5 | **既有冻结判据一条不少**：① ILU0 的 \|A−M\| 判据（`TestPrecond.cpp:448`）② 非退化判据（`:471-472`）③ 裁定 27 的对称性探针证据（`TestIter.cpp:1047-1056`）④ PCG 侧 ILU 快失败条目（`TestIter.cpp:1335-1339`）—— **迁移而非删除** | 逐条对照清单（评审时勾选） |
| Z-6 | **ABI 快照零变化** | `python3 tools/abi.py --check --root .` → 快照一致（当前基线 **2521 条**，`D-10-dense-rulings.md:308`） |
| Z-7 | **lint 0 处** | `python3 tools/lint.py --root .`（注：lint **不扫 `docs/`**，`tools/lint.py:325-332` 只扫 `include`/`src`/`tests`/`tools`） |
| Z-8 | **ctest 全绿**，且三个相关测试项都跑 | `bash tools/verify/run_l2.sh`；关注 `unit_linalg_precond` / `unit_linalg_iter` / `unit_linalg_precond_amg` |
| Z-9 | **裁定 29 的三处注释补写**（`Precond.h` ×2 + `Iter.h` ×1）**同批落** ⇒ 避免同一头被两个写者分两次改（G13 文件所有权；`queue.json:1650` 明确要求「**与本项同批做**（都改 `Precond.h`）」） | 源码复核 + Z-6 |
| Z-10 | **队列项 `ILU-SYM-GATE` 的 owns 扩容**（见 §5.2 的 ownership 缺口） | `docs/BACKLOG/queue.json` 更新 |

### 5.2 落地项拆分建议（三份，**各自的 owns 与先后**）

> ⚠ 拆分理由：`ILU-SYM-GATE`（`queue.json:1626-1650`）当前 owns = `src/Linalg/Precond/Precond.cpp` +
> `tests/Unit/Linalg/TestPrecond.cpp` + `include/XF/Linalg/Precond.h`（`queue.json:1632-1636`）。
> **两处缺口**：① **`tests/Unit/Linalg/TestIter.cpp` 不在 owns 里**，但 γ **必然**让它红（A.2/A.3）⇒
> 若不扩容，实施者会**要么越权改、要么漏改**（后者 = 留下红测试）⇒ **必须显式扩容**；
> ② **`include/XF/Linalg/Iter.h` 不在 owns 里**，但裁定 29 第②处补写**必须**落在它（`Iter.h`）⇒ 同理。

| 项 | owns | 内容 | 先后 |
|---|---|---|---|
| **① 实现项**（现有 `ILU-SYM-GATE`） | `src/Linalg/Precond/Precond.cpp` | ① `Create` 的对称门（落点 `:2157` 之后）；② （若裁定）`EstimateMemory` 的对称门（`:2634` 附近）；③ **零数值改动**（`FactorIlu` 一字不动）；④ 文件头变更记录加一条 | **第一**（其余两项都依赖它的行为） |
| **② 测试项** | `tests/Unit/Linalg/TestPrecond.cpp` **+ `tests/Unit/Linalg/TestIter.cpp`**（⚠ **owns 需扩容**） | ① `TestPrecond.cpp:419-426` 改成"被拒"判据 + **把读法 A 的 \|A−M\| 判据与非退化判据迁移到全存储**（Z-5①②）；② `TestIter.cpp` 的族表探针改到**一般声明**矩阵（Z-5③）；③ `TestIter.cpp:1322-1343` 的 ILU0 预条件器改到**一般声明**矩阵（Z-5④）；④ 新增 γ 的钉住断言（Z-4） | **第二**（与①同 PR；`README.md` 经验 3：「改动不变量时，**先找固化旧不变量的测试**，改测试和改实现同 PR」） |
| **③ 契约注释项** | `include/XF/Linalg/Precond.h` **+ `include/XF/Linalg/Iter.h`**（⚠ **owns 需扩容**） | ① 裁定 29 的三处补写（`Precond.h` 枚举前块注释 + `Precond.h` `Apply` 的 `@note` + `Iter.h` `XfIter_Solve` 的 `@note`）；② γ 的新语义（`Create` 的 `@return`/`@retval`）；③ `Refactor` 的"声明在构造期冻结"注记；④ **纯注释、ABI 中性** | **第三**（纯注释 ⇒ 可与①②同 PR；但**必须**同批落，否则 `Precond.h` 被两个写者分两次改 ⇒ G13） |

> **建议的合并方式**：①②③ **合成一个 PR / 一条实施项**（因为③是纯注释、①②是行为改动，一起走一次 ABI 复验与 ctest 最省事），
> **但文件所有权必须显式列全**（`Precond.cpp` + `TestPrecond.cpp` + `TestIter.cpp` + `Precond.h` + `Iter.h`）。
> ⇒ ⚠ **`TestIter.cpp` 与 `Iter.h` 的扩容是本提案发现的新缺口**，请负责人在派工时一并处理。

---

## 6. 未决项（**请负责人裁定**）

| # | 未决项 | 本提案的倾向 | 依据 |
|---|---|---|---|
| U-1 | **期望码**：`XF_LINALG_PRECOND_APPLIC` vs `XF_LINALG_SHAPE` vs 其它 | **`XF_LINALG_PRECOND_APPLIC`** | §2.3（码义含"对称性不符"、IC 门同码、失败矩阵零改动、严重级与补救动作均正确） |
| U-2 | **γ 的适用范围**：a-1（仅 `SYMMETRIC`）/ a-2（+`SKEW`）/ a-3（+`INDICATED`） | **a-1** | §1.1 末表（a-2/a-3 扩大误杀面；a-3 与"INDICATED 无对称性可言"矛盾） |
| U-3 | **γ 是否也覆盖 `XfPrecond_EstimateMemory`** | **覆盖**（同 IC 惯例） | §3.3（否则"能算预算、不能构造" ⇒ 失败被推迟 ⇒ 诊断被推迟） |
| U-4 | **`Refactor` 是否复核对称性声明** | **不复核、但写进契约**（声明在构造期冻结） | §4.C（`Precond.cpp:2501-2503` 只比阶数+模式指纹） |
| U-5 | **`TestIter.cpp` 与 `Iter.h` 的 owns 扩容**（`ILU-SYM-GATE` 当前不含这两个文件） | **必须扩容** | §5.2 缺口①②；A.2/A.3 + 裁定 29 第②处 |
| U-6 | **是否豁免 / 改写队列项 `PRECOND-ILU` 的 acceptCriteria ④**（「既有 ILU 族的分解/施加数值行为**一条不许变**」） | **数值层面不变、但"对称声明上仍能构造"这一可观察行为被 γ 改掉** ⇒ 该条须**显式豁免或改写**，不能装作没发生 | §4.C 末行 |
| U-7 | **`Sparse.h:152` 行内注释与同文件头注 `:24-32` 的口径矛盾**（"本层只做抽样校验" vs "本层不推断、不抽查"） | 登记为**契约订正项**（纯注释，ABI 中性）—— **不属本项 owns** | §4.B.3 末 |

---

## 附录 A：本提案的取证方法与**诚实边界**

**取证方法**：**逐条读源码**（不按惯例推断），全部结论指到 `文件:行`：
`src/Linalg/Precond/Precond.cpp`（`Create` 全段 `:2117-2330`、IC 门 `:2183-2186`、IC 数值门 `:625-627`、
`EstimateMemory` 段 `:2613-2690`、AMG 的 SKEW 门 `:2052-2053` 与 `:2649-2650`、`ExpandSymmetric` 的非下三角门 `:1013-1015`）；
`src/Linalg/Sparse/Csr.cpp`（`MatImpl::symmetry` `:113`、建模式校验 `:167-170`、赋值 `:1436`、
`XfCsr_PatternView` `:512-537`、对称性探针 `:840-860`）；`src/Linalg/Iter/Iter.cpp`（PCG 侧 ILU 门 `:397-409`）；
`include/XF/Linalg/{Precond.h,Sparse.h,Oper.h,Iter.h}`；`include/XF/Core/Status.h`；
`src/Core/Service/Status.cpp`（严重级登记 `:151-178`）；
`tests/Unit/Linalg/{TestPrecond.cpp,TestIter.cpp,TestPrecondAmg.cpp}`（全树 grep `XF_MAT_SYMMETRIC` × `XF_PRECOND_ILU*`）；
`docs/DEFECTS/{D-08-precond-amg-iter-rulings.md,D-10-dense-rulings.md,README.md}`；
`docs/DEFECTS/evidence/{ilu_symmetry.md,ilu_negpivot.md}`；`docs/BACKLOG/queue.json`。

**⚠ 诚实边界**（本提案**没有**做的事）：
1. **未改任何实现/测试/公共头** ⇒ 本文的"会红"是**源码推导**，**不是实测**（本项 owns 仅一个文档，不许跑实现改动）。
2. **未做新的数值实测** ⇒ 文中引用的所有数字（`2.500000e-01` / `1.520376e-01` / `1.467e-02` 等）
   **一律来自** `ilu_symmetry.md` / `ilu_negpivot.md` / `D-08 裁定 27`，**不作为本提案的新证据**。
   ⇒ ⚠ 特别地：`ilu_symmetry.md:336`（R7）与 `D-08 裁定 27`（`:377-380`）已把 `1.467e-02` 订正为 **不采信**
   （同口径下未复现，恒为 `2.500000e-01`）⇒ 本提案**不引用** `1.467e-02` 作判据。
3. **未替负责人裁定**：期望码（U-1）、适用范围（U-2）、`EstimateMemory` 覆盖（U-3）、
   `Refactor` 语义（U-4）、owns 扩容（U-5）、判据豁免（U-6）**全部留给负责人**。
4. **任务书的一处引用有出入**：「D-10 裁定 30」**不存在**（D-10 裁定自 39 起）⇒ 已按**实际落点**
   （`Sparse.h:24-32` + D-10 裁定 155 ③/④）给出同款精神，**未据此编造条文**（§1.5 末的注）。
5. **未审 `include/XF/Linalg/Dense.h` / `src/Linalg/Dense/*`**（本项不 owns 稠密族；γ 不涉及稠密族）。
