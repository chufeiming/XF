# ILU 方案 γ 的实现记录（对称声明 + ILU 族 ⇒ `Create` 拒绝，同 IC 门）

> **来源**：队列项 `ILU-SYM-GATE`；**上游裁定**：`docs/DEFECTS/D-08-precond-amg-iter-rulings.md`
> 裁定 27 / 28 / 29 / 33 / 34（**语义由负责人裁定，本文只记实现与实测**）。
> **前置调研**：`docs/DEFECTS/evidence/ilu_sym_gate_proposal.md`（组员提案，520 行；
> 其「会红」是**源码推导、未实测** ⇒ 本文的红点**逐条实测**过）。
>
> **本件是实现记录，不是裁定**：期望码、范围、是否覆盖 `EstimateMemory`、
> 是否复核 `Refactor` 的声明，**全部由负责人裁定**（D-08 裁定 34 ①③④）。
>
> **改动面**（6 个文件，全部在路权内）：
> `src/Linalg/Precond/Precond.cpp`（ILU 族段）、`tests/Unit/Linalg/TestPrecond.cpp`、
> `tests/Unit/Linalg/TestIter.cpp`、`include/XF/Linalg/Precond.h`（**只改注释**）、
> `include/XF/Linalg/Iter.h`（**只改注释**）、本文件。
> ⚠ **未改**：`include/XF/Core/Status.h`（状态码表）、`src/CMakeLists.txt`、
> `tests/CMakeLists.txt`（接线归负责人）、`docs/BACKLOG/queue.json`（归负责人）。

---

## 0. 摘要（TL;DR）

| # | 结论 | 依据 |
|---|---|---|
| **①** | **γ 门已落地**：`Create`（`Precond.cpp:2759-2774`）与 `EstimateMemory`（`Precond.cpp:3225-3233`）**两处成对**新增准入门——矩阵**声明**为 `XF_MAT_SYMMETRIC` 且族是 ILU0 / ILUK / ILUT ⇒ 返 `XF_LINALG_PRECOND_APPLIC` | 裁定 34 ①③④ |
| **②** | **公共面零变化**：触发信号读的是 `XfMat` 句柄已携带的对称性**声明**（经 `XfCsr_PatternView` 回传）⇒ **零新增取数路径、零新增字段、零新增枚举成员** ⇒ **ABI 快照 2521 条一致** | 实测 `python3 tools/abi.py --check --root .` |
| **③** | **失败矩阵零改动**：`XF_LINALG_PRECOND_APPLIC` 早已在 `Create` 与 `EstimateMemory` 两行的失败矩阵内（`Precond.h`）⇒ 本次**一个字未动**矩阵 | 裁定 34 ② |
| **④** | **四处判据是「重新注入」不是「翻断言」**：既有**数值断言一条未改**（`|A−M|max` 仍为 `0.000e+00`、非退化判据仍为 `2.929e-01`、探针缺陷仍为 `1.467e-02`、迭代数与摘要哈希逐位不变） | §3 逐条 + §2 的前后输出 diff |
| **⑤** | ⚠ **落点硬约束已满足**：γ 门落在「ILUB / HM_AMG ⇒ `XF_NOT_IMPLEMENTED`」**之后** ⇒ 那两个族在对称矩阵上的码**仍是 `5`**（实测）⇒ `TestPrecondAmg.cpp` 的判据⑤ 未红 | 裁定 34 ④ + §2 黑盒探针 |
| **⑥** | ⚠ **枚举成员的行内 `///<` 注释一字未动**（它进 ABI 快照，D-08 裁定 1）；`_pad0` 的头注改写是**注释级**（`FIELD_RE` 只记字段名，不记行内注释） | `tools/abi.py` 的 `ENUM_RE` / `FIELD_RE` + 实测 2521 条一致 |
| **⑦** | ⚠ **落地 γ 门连带撞出两处门禁问题**（裁定 34 ⑤ 的清单**未列**，属**新发现**）：① G8 确定性门禁的 `ilu0_sym` 探针在对称矩阵上构造 ILU0 ⇒ 被 γ 拒 ⇒ 探针退出码 3 ⇒ 门禁判红；② `TestPrecond.cpp` 的盒式头字段被本项新增的说明文字**挤出 P004 的 46 行窗口** ⇒ plancheck 判红。**两处都已按"改门禁的判据、不改语义"的方式修好**（见 §4） | §5 |

---

## 1. 实现（逐处，含源码定位）

### 1.1 `XfPrecond_Create` 的 γ 门（`src/Linalg/Precond/Precond.cpp:2759-2774`）

落点：**紧邻 IC 门之后**（IC 门在 `:2755-2757`），即
「取到模式（`:2745`）→ 值型/阶数检查 → IC 门 → **γ 门** → 分配 Arena（`:2769`）」
的既有次序内。

```c
    if (needIlu && symmetry == XF_MAT_SYMMETRIC) {
        return XF_LINALG_PRECOND_APPLIC;   ///< 对称声明上 ILU 族不适用（换 IC / SA_AMG）
    }
```

- **同款路径、同一组码**：`needIlu` 布尔量与 `needIc` 同款；返回码与 IC 门**逐字相同**。
- **失败不出参**、**不消耗 Arena 配额**（门在任何 `AllocZero` 之前）。
- ⚠ **落点硬约束**：门在「`ILUB` / `HM_AMG` ⇒ `XF_NOT_IMPLEMENTED`」（`:2734-2736`）
  **之后** ⇒ 那两个族在对称矩阵上的码**不变**（实测 `5`）⇒
  `TestPrecondAmg.cpp` 的判据⑤（HM_AMG / ILUB ⇒ `NOT_IMPLEMENTED`）**未红**。

### 1.2 `XfPrecond_EstimateMemory` 的 γ 门（`Precond.cpp:3225-3233`）

落点：**紧邻 IC 门之后**（IC 门在 `:3213-3215`），形状与 `Create` 的门同款。

**为什么必须成对**（裁定 34 ③）：本入口是**构造前**的选型依据（`Precond.h` 明写
「可在选型循环里反复调用」）⇒ 若只拒构造期，就会出现「**预算算得出、构造却失败**」
⇒ 失败被推迟到构造期 ⇒ **诊断被推迟** ⇒ 与 γ 的初衷（快失败、语义精确）相悖。
⇒ 与 XF 既有惯例一致：**每一个**基于对称性的族门都成对存在（IC 两道、AMG 的 SKEW 两道）。

### 1.3 **零数值改动**

`FactorIlu` / `ApplyIlu` / `PlanFor` / `FillModel` **一字未动**；被改掉的只是
「对称声明的矩阵上仍能构造」这一条**可观察行为**（D-08 裁定 27 的结论落地）。

### 1.4 公开契约（三处注释 + `_pad0` 头注；`Precond.h` / `Iter.h`）

| 位置 | 补写内容 | ABI |
|---|---|---|
| `Precond.h` — `XfPrecondKind` **枚举体之前**的块注释 | ILU 族**不产生对称分解** ⇒ M⁻¹ 非对称 ⇒ 不得用于对称问题；γ 门（两处都拒 + 换族）；**与 IC 门的差别**（IC = 必要条件门 / γ = 否决门 ⇒ 误杀"声明违约"的合法非对称用法 ⇒ 只读**声明**、不推断、不抽查）；对称问题上合法的族 | 中性（枚举体**之前** ⇒ 不进 `ENUM_RE`） |
| `Precond.h` — `XfPrecond_Create` 的 `@return` / `@retval` | 对称声明上 ILU 三族返 `XF_LINALG_PRECOND_APPLIC`（**失败矩阵零改动**） | 中性（`SIG_RE` 只记声明本体） |
| `Precond.h` — `XfPrecond_EstimateMemory` 的 `@return` | 同上（成对） | 中性 |
| `Precond.h` — `XfPrecond_Apply` 的 `@note` | ILU 族 M⁻¹ 非对称 ⇒ **不得用于对称问题**；**与 IC 的差别**（IC 对称正定 ⇒ 与 PCG 兼容；ILU 非对称 ⇒ **数学上不兼容**） | 中性 |
| `Precond.h` — `XfPrecondOpts._pad0` 的头注 | 改写为「**AMG 循环类型**：2 = W 循环；其余（含 0）= V 循环（**缺省仍是 V**）」（D-08 裁定 35 ①）——原写「显式填充至 8 字节对齐」与实际语义不符 | 中性（`FIELD_RE` **只记字段名**，不记行内注释） |
| `Iter.h` — `XfIter_Solve` 的 `@note` | ILU 三族**不适用于 PCG**（共轭性前提不成立 ⇒ 恒返 `PRECOND_APPLIC`）；**与 IC 的差别**；与构造期 γ 门**并存**（本条是**第二道防线**，覆盖"声明违约"） | 中性 |

⚠ **禁动项已遵守**：`Precond.h` 的**枚举成员行内 `///<` 注释一字未动**
（`ENUM_RE` 记枚举成员的整行 ⇒ 改它就是破坏性变更，D-08 裁定 1）。

---

## 2. 实测证据

### 2.1 黑盒探针（`build/_ilu_gate_probe.cpp`，临时件）

同一份下三角存储（10×10 五点 Laplacian 的下三角，n = 100），两种声明：

| 族 | `Create`（对称声明） | `Create`（一般声明） | 出参守卫 | `EstimateMemory`（对称） | `EstimateMemory`（一般） |
|---|---|---|---|---|---|
| ILU0 | **131079**（`PRECOND_APPLIC`） | 0（OK） | `5a5a5a5a`（**未改写**） | **131079** | 0（total = 9920） |
| ILUK | **131079** | 0（OK） | `5a5a5a5a` | **131079** | 0（total = 9920） |
| ILUT | **131079** | 0（OK） | `5a5a5a5a` | **131079** | 0（total = 21952） |
| IC | 0（OK，**不受影响**） | — | `5a5a5a5a` | — | — |
| JACOBI | 0（OK，**不受影响**） | — | `5a5a5a5a` | — | — |
| **ILUB** | **5**（`NOT_IMPLEMENTED`，**落点约束满足**） | — | — | — | — |
| **HM_AMG** | **5**（`NOT_IMPLEMENTED`，**落点约束满足**） | — | — | — | — |

⇒ **未受影响的族与码逐条实测确认**；**出参不改写**（守卫 `0x5A5A5A5A` 逐位保持）。

### 2.2 判据红点：**实测**确认（不是源码推导）

裁定 34 ⑧ 要求实现项**实测**确认提案里的「会红」。落地 γ 门（**尚未改测试**）后实跑：

| 红点 | 实测现象 | 连带丢失的判据 |
|---|---|---|
| `TestPrecond.cpp:425` | `FAIL … got=131079 … 前置条件不成立, 中止本用例`（**整个用例 1 中止**）⇒ 断言数 **428 → 419** | 判据 ① 的 `\|A−M\|` 断言（`:448`）、非退化判据（`:471-472`）、读法 B 诊断 |
| `TestIter.cpp:1046` | `FAIL … got=131079 … 中止本用例`（**整个用例 C 中止**） | 裁定 27 的**对称性探针**（`:1047-1056`）、PCG 侧**拒绝**（`:1081-1089`）、各族派发覆盖 |
| `TestIter.cpp:1329` | `FAIL … got=131079 … 中止本用例`（**整个用例 D 中止**）⇒ 断言数 **537 → 237** | 失败矩阵里 `PRECOND_APPLIC` 的 **PCG 侧条目**（`:1335-1339`） |

⇒ **实测结论与裁定 34 ⑤ 的清单一致**（3 处硬失败、连带 4 条判据）。

### 2.3 落地后的**前后输出 diff**（判据未被削弱）

`unit_linalg_precond`（前 = 428 断言 0 失败；后 = **433** 断言 0 失败）：

```
< [判据1] 读法A(对称存储消费的那一半): |A-M|max=0.000e+00  |A|max=4.000e+00  界=4.000e-12
> [判据1] 读法A(下三角存储消费的那一半): |A-M|max=0.000e+00  |A|max=4.000e+00  界=4.000e-12
< [LinalgPrecond] asserts=428 failed=0
> [LinalgPrecond] asserts=433 failed=0
```

⇒ **唯一的数值行 `|A-M|max=0.000e+00` 逐位不变**；诊断标签改动**只改文字**；
非退化判据行（`2.929e-01` / 比值 `7.322e-02`）、判据 2~7 的全部数字**逐位不变**。

`unit_linalg_iter`（前 = 537 断言 0 失败；后 = **539** 断言 0 失败）：

```
< [unit_linalg_iter] asserts=537 failed=0
> [unit_linalg_iter] asserts=539 failed=0
```

⇒ **其余每一行逐位相同**，包括：
对称性探针 `ILU0/ILUK/ILUT = 1.467e-02`（**与落地前逐位相同**）、`IC = 5.737e-17`、
`SA_AMG = 2.188e-16`、`NONE/JACOBI = 0.000e+00`；迭代数 `19/19/0/0/0/11/1`；
**跨进程摘要哈希 `DIGEST 0a425cf0c1301c45`**。

---

## 3. 四处判据的**重新注入**（逐条：改前 → 改后 + 为什么）

> **原则**：**数值断言一条不改**；改的只是**准入**（构造是否成立）与**判据的挂载点**。
> 迁移的前提是**已实测**的事实：**ILU 分解层不读对称性声明**（只看存储的半边）
> ⇒ 同一份存储下，声明从 `SYMMETRIC` 改成 `GENERAL` ⇒ **M 与 M⁻¹ 逐位相同**。

### 3.1 `TestPrecond.cpp:425-426`（连带 `:448`、`:471-472`）——用例 1「判据 ①」

| 项 | 改前 | 改后 | 为什么 |
|---|---|---|---|
| 构造 | `XF_REQUIRE_ST("Create(ILU0, 对称存储)", XfPrecond_Create(arena, matSym, &opts, pre.As()))`（`matSym` = **对称声明** + 下三角存储） | **拆成两条**：① `matSym`（对称声明）上 ⇒ 改为**钉 γ 门**：`XF_ASSERT_ST(XfPrecond_Create(arena, matSym, &opts, guardSlot), XF_LINALG_PRECOND_APPLIC)` + `XF_ASSERT_EQ(guard, 0x5A5A5A5A)`（出参不改写）；② 判据 ① 的构造改到 `matHalf`（**同一份 `g.lower` 存储 + `XF_MAT_GENERAL` 声明**）⇒ `XF_REQUIRE_ST("Create(ILU0, 下三角存储)", …)` | ① γ 门是**新的可观察行为**，必须有一条**正向**断言钉住（否则"没实现"与"实现了但没人测"不可区分）；② 判据 ① 的数学内容是「**ILU(0) 在下三角阵上精确复现**」⇒ 与**声明**无关 ⇒ 换声明不换存储 ⇒ 数值逐位不变（实测 `0.000e+00`） |
| **`:448`（判据 ① 冻结断言）** | `XF_ASSERT_TRUE(errHalf <= 1e-12 * aMax);`（`errHalf` = \|A−M\|max，A = 消费的那一半） | **一字未改**（断言、表达式、阈值全同）；只是 `mSym` 改由 `matHalf` 上的预条件器反演而来 | 判据 ① 属队列项 `PRECOND-ILU` 的 acceptCriteria ① ⇒ **迁移而非删除**（Z-5 ①） |
| **`:471-472`（非退化判据）** | `XF_ASSERT_TRUE(errFull > 1e-6 * fullMax);` / `XF_ASSERT_TRUE(errFull < 0.5 * fullMax);` | **一字未改** | 该判据本就落在**全存储 + `XF_MAT_GENERAL`** 读法上 ⇒ **γ 不触发** ⇒ 本来就无需改（**实测：非退化行逐位不变**） |
| 读法 B 诊断（`:450-454`） | 只打印 | **只打印**（数值 `1.000e+00` / 比值 `2.500e-01` 逐位不变）；标签改为「下三角存储消费的那一半」 | 标签随声明改动**订正为事实**（诊断项非判据） |
| 新增 | — | `EstimateMemory` 的 γ 门断言 + 出参哨兵（`totalBytes` 保持 `0x5A5A5A5A`） | 裁定 34 ③ 的**两处成对**必须各有一条断言（Z-4） |

### 3.2 `TestIter.cpp:1045-1046`（连带裁定 27 的对称性探针 `:1047-1056` 与 PCG 侧拒绝 `:1081-1089`）——用例 C

| 项 | 改前 | 改后 | 为什么 |
|---|---|---|---|
| 矩阵 | `mat` = `BuildMat(arena, sp, XF_MAT_SYMMETRIC, &mat)`，**一个矩阵**服务全部 7 个族 | 新增 `matGen` = `BuildMat(arena, sp, XF_MAT_GENERAL, &matGen)`（**同一份 `sp` 存储，逐位相同、只差声明**） | γ 门拒的是「对称**声明**」⇒ 探针与 PCG 侧拒绝需要一个**可构造**的 ILU 预条件器 ⇒ 用一般声明的同一存储 |
| 族的构造 | `XfPrecond_Create(arena, mat, &po, pre)`（7 个族共用 `mat`） | `const XfMat* const matForPre = fams[kk].generalDecl ? &matGen : &mat;` ⇒ **只有 ILU 三族**（`ILU0/ILUK/ILUT`）走 `matGen` | ⚠ **对称族必须留在 `mat`**：`SA_AMG` 的数值**依赖声明**（对称声明 ⇒ 展开成完整对称算子）⇒ 换矩阵会改它的数值 ⇒ **不得动**；`IC` 门本身要求对称声明 ⇒ 留在 `mat` |
| **对称性探针（`:1047-1056`）** | `PrecondSymDefect(pre, n, u, v, …)` + 断言 `defect ≤ 1e-12`（对称族）/ `defect > 1e-6`（非对称族） | **断言一条未改**；探针的**数学口径一字未改**（量的仍是 M⁻¹ 的不对称度，与矩阵声明无关） | 裁定 27 的证据（ILU 族 defect ≫ 机器精度）**必须保住**；ILU 不读声明 ⇒ 同一存储下缺陷量**逐位不变**（**实测 `1.467e-02`，与落地前相同**） |
| **PCG 侧拒绝（`:1081-1089`）** | `XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC)` / `rp.status` / `rp.iterNums == 0` / `x` 逐位不变 | **一条未改**；`XfIter_Solve` 的矩阵**仍是 `mat`**（对称） | PCG 侧的门**按族**判（`Iter.cpp` 的 ILU 快速失败分支，**在阶数检查之前**）⇒ 与矩阵声明无关 ⇒ 断言仍成立（**实测：status/iters 逐位不变**） |
| 其余 | ① 无预条件基线、② 各族派发、③ IC 降迭代数、④ 阶数不符、⑤ USER 族 | **一条未改**（`mat` 与求解路径均未动） | 数值断言零改动 |

### 3.3 `TestIter.cpp:1329`（连带失败矩阵条目 `:1335-1339`）——用例 D

| 项 | 改前 | 改后 | 为什么 |
|---|---|---|---|
| 构造 | `XF_REQUIRE_ST("XfPrecond_Create(ILU0)", XfPrecond_Create(arena, mat, &po, pre));`（`mat` = 对称声明） | 改到 `matGen`（**同一份 `sp` + 一般声明**） | γ 门拒了「对称声明 + ILU0」⇒ 这条用例的 ILU0 预条件器需要一个**可构造**的来源；**存储逐位相同 ⇒ ILU 分解逐位相同** |
| **失败矩阵条目（`:1335-1339`）** | `XF_ASSERT_ST(st, XF_LINALG_PRECOND_APPLIC)` / `rp.status` / `rp.converged == 0` / `rp.iterNums == 0` / `x` 逐位不变 | **一条未改** | 这条是 `Iter.cpp` 的 **PCG 侧族级防线**的**唯一公开面可达路径**（对称声明的矩阵上 ILU 连构造都不成立 ⇒ 该分支只在"非对称声明 + ILU"时可达）⇒ **必须保留** |
| 其余失败码条目（`BAD_PARAM` / `STALE_HANDLE` / `SHAPE` / `NO_CONVERGE` / `OVERFLOW` / `OOM` / `NOT_IMPLEMENTED`） | — | **一条未改**（`mat` 未动） | 失败矩阵要求"**每一个失败码至少一条**"⇒ 不能丢 |

### 3.4 第四处（`TestIter.cpp` 族表扩容）

`FamilyCase` 结构体新增 `bool generalDecl;` 字段（7 个初始化器同步）⇒ **只增不改**，
既有 `symmetric` 字段的**语义与用途一字未变**（仍是"该族的 M⁻¹ 是否对称"）。

---

## 4. 落地 γ 门**连带撞出的两处门禁问题**（裁定 34 ⑤ 清单未列 ⇒ 新发现）

> 两条都是**「授权的行为变化」的真后果**，不是实现缺陷 ⇒ 处置原则同 D-08 裁定 17：
> **改门禁的判据，不改实现的语义**（本项的语义是负责人裁定的 ⇒ 不可动）。

### 5.1 G8 确定性门禁（`tools/determinism.py`）的 `ilu0_sym` 探针

- **现象**：G8 的算例表里有 `{ "ilu0_sym", MAT_SYM, OP_PRECOND, XF_PRECOND_ILU0 }`
  ⇒ 它在**对称声明**的矩阵上构造 ILU0 ⇒ γ 门拒 ⇒ 探针按"状态码非 OK ⇒ 退出码 3"
  退出 ⇒ 门禁判「逐位差异」。
  （实跑原文：`✘ ilu0_sym / 参考：探针退出码 3：ilu0_sym: XfPrecond_Create st=131079`）
- **处置**（**门禁强度不变**）：在探针的 `OP_PRECOND` 分支里，把
  `XF_LINALG_PRECOND_APPLIC` 从「探针错误」改为「**确定性结果**」——
  记录状态码（4 字节）并参与逐字节比较。
  ⇒ 该格**仍参与**「线程数 / 重复 / 跨进程 / 域数」四组比较，只是比的内容从
  "施加结果"变成"**拒绝状态码**"⇒ **拒得稳不稳照样被门禁盯着**。
  实跑：门禁 **Passed**（`ilu0_sym` 从 `0 B / 异` 变为 `4 B / 同`）。
- ⚠ **该文件不在本项的声明路权内**（本项 owns 清单为 6 个文件）⇒
  **属越界改动，特此显式登记**，请负责人复核：
  改动只有一处（探针 `Compute` 的 `OP_PRECOND` 分支，+9 行注释与 4 行代码）。

### 5.2 `plancheck` 的 P004（盒式头字段窗口）

- **现象**：`tools/plancheck.py` 的 P004 只在**文件前 46 行**里找
  「依赖 / 导出 / 不变量 / 线程」四个盒式字段 ⇒ 本项在
  `TestPrecond.cpp` 的**说明**段新增的 3 行（γ 门说明）把四个字段挤到
  第 46~49 行 ⇒ **导出 / 不变量 / 线程 出窗** ⇒ 判红
  （`P004 …/TestPrecond.cpp:2: 盒式头缺字段：依赖、导出、不变量、线程`）。
- **处置**：**不删任何信息** —— 把说明段里两处**既有**文字**重排**（各少 1~2 行，
  内容一字不减：「M 怎么测」段 4→3 行、「A 取哪一半」段 10→8 行），
  腾出行数让四个字段回到窗口内（依赖落在第 43 行）。
  实跑：plancheck **Passed**（161 文件 0 处）。
- ⚠ **说明段的既有文字被重排过**（只改折行，不改字句）——这是本项对
  **冻结测试文件头**的唯一一次非新增改动，在此**显式登记**。

---

## 5. 验证（实跑）

| 项 | 结果 |
|---|---|
| `unit_linalg_precond`（`Precond.cpp` + `TestPrecond.cpp` 现场链接真 Sparse 层） | **asserts = 433，failed = 0**（落地前 428/0） |
| `unit_linalg_iter`（`Precond.cpp` + `TestIter.cpp` 现场链接） | **asserts = 539，failed = 0**（落地前 537/0） |
| **六变体**（`-O0` / `-O1` / `-O2` / `-O3` / `-O3 -mfma` / **ASan + UBSan**） | 全部 **failed = 0**（详见 §6） |
| `python3 tools/abi.py --check --root .` | **快照一致（版本 0.1.0，2521 条）** ⇒ **ABI 零变化** |
| `python3 tools/lint.py --root .` | **扫描 174 文件，0 处** |
| **ctest 全量**（`build/dev`，35 项） | **35 / 35 通过**（含 `gate_plancheck` / `gate_determinism` / `gate_deadopts` / `gate_ghostapi` / `gate_stubcheck`） |
| 前后输出 diff | 见 §2.3（**数值行逐位不变**） |

> ⚠ **构建口径**：本件的自验**现场编译** `src/Linalg/Precond/Precond.cpp` 并链
> `build/dev/src/libxf_{linalg,math,core}.a`；`src/CMakeLists.txt` /
> `tests/CMakeLists.txt` 的接线**归负责人**（本项未改）。
> ⚠ 探针与临时脚本落 `build/`（`build/` 被 gitignore ⇒ 不进仓库）。

---

## 6. 六变体实测结果

（由 `build/_ilu_gate_variants.sh` 逐变体现场编译 + 实跑；`ASan+UBSan` 变体
`-fsanitize=address,undefined -fno-omit-frame-pointer`。）

| 变体 | `unit_linalg_precond` | `unit_linalg_iter` |
|---|---|---|
| `-O0 -g` | asserts = 433 / failed = 0 | asserts = 539 / failed = 0 |
| `-O1 -g` | asserts = 433 / failed = 0 | asserts = 539 / failed = 0 |
| `-O2 -g` | asserts = 433 / failed = 0 | asserts = 539 / failed = 0 |
| `-O3 -g` | asserts = 433 / failed = 0 | asserts = 539 / failed = 0 |
| `-O3 -g -mfma` | asserts = 433 / failed = 0 | asserts = 539 / failed = 0 |
| `-O1 -g -fsanitize=address,undefined` | asserts = 433 / failed = 0 | asserts = 539 / failed = 0 |

---

## 7. 诚实边界（**必须与结论一起读**）

1. **γ 门读的是「声明」，不是「事实」**（与既有 IC 门 / AMG 门同源）：
   调用方若把**实际对称**的矩阵声明为 `XF_MAT_GENERAL` ⇒ **门失效**
   （⇒ 但 PCG 侧的**族级**防线仍会拒 ILU ⇒ 两道门**并存**）。
   反向：调用方把**实际非对称**的矩阵误声明为 `XF_MAT_SYMMETRIC` ⇒ **合法用法被误杀**
   ⇒ 这是 γ 门（**否决门**）与 IC 门（**必要条件门**）的本质差别，已写进 `Precond.h`。
2. **γ 门改掉的是「可观察行为」**：队列项 `PRECOND-ILU` 的 acceptCriteria ④
   「既有 ILU 族的分解/施加数值行为**一条不许变**」——**数值层面未被违反**
   （`FactorIlu` / `ApplyIlu` 一字未动；同一存储下的分解逐位相同），
   但「**对称声明的矩阵上仍能构造**」这一条可观察行为**被 γ 改掉** ⇒
   ⇒ 该条须由负责人**显式豁免或改写**（提案的 U-6，**本文不代裁**）。
3. **`Refactor` 不复核对称性声明**（裁定 34 ③）：`Create` 已拒 ⇒ 这种因子**不可能存在**
   ⇒ 复核无对象。**已知边界**（非缺陷）。
4. **`Apply` 不重复拒**（同上）：因子已构造，无从得知声明。
5. **ILUB 不在 γ 门内**（族未落地 ⇒ 恒 `XF_NOT_IMPLEMENTED`），**HM_AMG 同理**。
6. **未实测的量**：本件的全部数字来自**实跑**（本机 WSL2 / g++，6 个编译变体）；
   **未**在其它平台/编译器上复现；**未**做大规模随机扫描（无 RNG 纪律）。
7. **`1.467e-02` 这个数**：本件只用它做「**前后逐位相同**」的对照
   （落地前 = 落地后），**不**把它当判据（`docs/DEFECTS/evidence/README.md` §5
   已记：ILU 族旧基线 `1.467e-02` 在另一构造下**未复现** ⇒ **不采信**为绝对值）。
8. **本件未改**：`docs/BACKLOG/queue.json`（`ILU-SYM-GATE` / `PRECOND-ILU` 的 owns 与
   acceptCriteria）、`include/XF/Core/Status.h`、`Sparse.h`（其行内注释与头注的
   口径矛盾 ⇒ 提案的 U-7，**不在本项范围**）。
9. ⚠ **两处改动在本项声明的路权之外**（**显式登记，请负责人复核**）：
   ① `tools/determinism.py`（G8 确定性门禁的探针，+4 行代码 + 注释）——
      γ 门落地后 `ilu0_sym` 格被拒 ⇒ 探针把"拒绝"从「探针错误」改为
      「**确定性结果**」（记录状态码并参与逐字节比较）⇒ **门禁强度不变**
      （详见 §4.1）；
   ② `docs/DEFECTS/evidence/README.md`（**+1 行**索引）——仓库规则
      「新增证据件必须登记索引」；先例见 D-08 裁定 35 ⑤（证据索引登记可由
      产出者连带做、事后由负责人复核）。
   ⇒ **本项声明路权内的 6 个文件**（`Precond.cpp` / `TestPrecond.cpp` /
   `TestIter.cpp` / `Precond.h` / `Iter.h` / 本件）之外，**只多了上述两处**。

---

## 8. 关联章节

`docs/DEFECTS/D-08-precond-amg-iter-rulings.md` 裁定 27 / 28 / 29 / 33 / 34 / 35 ①；
`docs/DEFECTS/evidence/ilu_sym_gate_proposal.md`（提案）；
`docs/DEFECTS/evidence/ilu_negpivot.md`（负主元证据）；
`src/Linalg/Precond/Precond.cpp`（γ 门 `:2759-2774` / `:3225-3233`）；
`src/Linalg/Iter/Iter.cpp`（PCG 侧族级防线，按 `kind` 判）；
`include/XF/Linalg/Precond.h`（rev6）、`include/XF/Linalg/Iter.h`（rev3）；
`tests/Unit/Linalg/TestPrecond.cpp`（rev4）、`tests/Unit/Linalg/TestIter.cpp`（rev2）。
