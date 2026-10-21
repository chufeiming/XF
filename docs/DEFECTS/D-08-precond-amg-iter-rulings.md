# D-08 — PRECOND-AMG 验收、Iter.h 冻结前定案、G10 盲区规则裁定（2026-10-20）

> **来源**：① PRECOND-AMG 组员交付（`src/Linalg/Precond/Precond.cpp` +1288 行、`tests/Unit/Linalg/TestPrecondAmg.cpp`）；② ITER 契约**独立复核**组员（VERDICT: FAIL，附独立 oracle 实测）；③ GATE-DEADOPT-EXTRACT 组员（DO04 规则）。
> **裁定人**：项目负责人。**组员无权改判据**；本文件每一条都是负责人裁定。
> **本文件改了公共头**：`include/XF/Linalg/Precond.h` 升 rev3（**注释与失败矩阵订正，字段/枚举成员一字未动**）；`include/XF/Linalg/Iter.h` 新建（rev1，Krylov 族公共面）。

---

## 裁定 1（ABI 事实扩展，**本轮新发现**）：**公共枚举成员的「行内注释」也进 ABI 快照**

`tools/abi.py` 的 `ENUM_RE` 记录枚举成员的**整行**（含 `///<` 后的行内注释）。
⇒ **给公共枚举成员改注释 = 破坏性变更**，与「追加枚举成员」同级。

**实测证据（负责人亲自复现）**：本轮给 `XF_PRECOND_SA_AMG` 的行内注释加「（**已落地**）」⇒
`abi.py --check` 判红：
```
- 删除：EN XfPrecondKind.///< 光滑聚合 AMG：**3D 默认主路径**（ADR-04-8）
+ 新增：EN XfPrecondKind.///< 光滑聚合 AMG：**3D 默认主路径**（ADR-04-8，**已落地**）
```
⇒ **已回退该改动**（abi 复验 2466 → 一致）。

**为什么这条重要**：此前项目对 ABI 纪律的理解是「**追加**字段/成员才破坏」；
实际上**改文字也破坏**。⇒ 公共枚举成员的注释是**契约的一部分**，不是文档。
⇒ 与 ADR-0028（失败矩阵必须与 `Status.h` 对账）同源：**契约面的任何字都是 ABI 面**。

---

## 裁定 2：PRECOND-AMG **验收通过**（真实现，非桩），但**诚实边界**必须明写

`XF_PRECOND_SA_AMG` 由 `XF_NOT_IMPLEMENTED` 变为**真实现**（SA 判据的贪心最大独立集聚合
+ 分片常数插值 + Galerkin 粗层算子 + 对称 Gauss–Seidel 平滑 + V 循环 / FGMRES(d)）。

**实测（组员交付，负责人独立复现构建与 ctest）**：`unit_linalg_precond_amg` 通过；
`unit_linalg_precond` 由 **SEGFAULT 转绿**（见裁定 4）；ABI 2466 条一致；G10 登记 **15 → 10**
（5 个 `amg*` 选项因真被读取而消零）。

**诚实边界（写进 `Precond.h` rev3 头注与 `XfPrecond_Create` 的 @note）**：
- 延拓是**分片常数插值**，**不是** Falgout 双线性（`Precond.h` 原文宣称 Falgout ⇒ **头注曾宣称了未实现的能力**，rev3 已订正）；
- 实测 V 循环单步 A-范数误差比约 **0.85**（经典 AMG 应 0.1–0.2）⇒ 粗空间弱（贪心 MIS 在二维格点上长出 L 形各向异性聚合）；
- **Falgout 双线性延拓 + W 循环登记为后续项 `AMG-QUALITY`**（本轮不实施）。

⇒ **裁决**：落地**接受**（预条件真实生效：迭代数 171→51、稠密 oracle 下优于 Jacobi 45×、M⁻¹ 对称性 2.09e-16），
**收敛品质不达工业级**的部分**如实登记**并**进入队列**，不因「已落地」而掩盖。

---

## 裁定 3：`Precond.h` 升 rev3 —— 四处契约订正（**字段与枚举成员零变化**）

| # | 订正 | 依据 |
|---|---|---|
| ① | **失败矩阵补 `XF_NOT_IMPLEMENTED`**：`Create`（ILUB / HM_AMG 未落地族）、`EstimateMemory`（未落地族 + USER 族） | ADR-0028：矩阵漏写 ⇒ 调用方无从知道会收到什么。既有实现**已经**返该码（`Precond.cpp:1970-1972`、`:2425-2430`）⇒ 是**头落后于实现** |
| ② | **订正 vtable「末尾只追加」的错误承诺** | D-07 裁定 3：登记门是 `structSize == sizeof` **严格相等** ⇒ 结构体一增长旧表**当场被拒**；原文承诺「老实现填 NULL 即可」会让插件作者写出**装不进去**的表 |
| ③ | **订正 AMG 延拓能力的头注**（宣称 Falgout 而实现是分片常数） | 同 ADR-0028 同型：头注宣称了未实现的能力 |
| ④ | **写明 `EstimateMemory` 的两族口径差异** | ILU/ILUK/ILUT/IC/JACOBI 族是**解析式**，与 `AskMem` **逐位同值**；AMG 族是**量级估计**（层级规模取决于实际聚合结果，解析式给不出精确值）⇒ **不保证逐位同值** |

⚠ **订正 ③ 的连带处理**：AMG 族原实现走「试算式」（临时 Arena 跑一遍层级）⇒ **违反**冻结头
「**本入口不分配任何内存**（O(1) + O(层数) 的标量模型）」的注记 ⇒ 已派工改为
**O(1) 标量模型**（判据：调用前后 `XfArena_Stat` 的 `used`/`allocNums` **完全相同**，
且估计/实测同数量级）。**这是契约回归，不是可选优化。**

---

## 裁定 4：`TestPrecond.cpp` 的 **guard 写坏栈**是测试代码的真实缺陷；判据 3 是**迁移**不是放宽

**缺陷**：`int32_t guard = 0x5A5A;` 被 `reinterpret_cast<XfPrecond*>` 当作**句柄出参槽**，
而 `XfPrecond*` 是 **8 字节** ⇒ 构造成功时写坏 4 字节 ⇒ **栈损坏** ⇒
`unit_linalg_precond` **SEGFAULT**（组员 gdb 定位 `TestPrecond.cpp:593`，负责人独立复现）。
⇒ 修法：guard 改 `int64_t`（哨兵 `0x5A5A5A5A`），**判据语义一字未变**（仍是「失败不写出参」）。

**判据 3 的迁移（**不是放宽**）**：`SA_AMG` 已落地 ⇒ 它不再属于「未实现族」⇒ 从
`{ILUB, SA_AMG, HM_AMG}` 移出，**继续覆盖 ILUB / HM_AMG**。
⇒ **判据强度变化**：SA_AMG 的行为由**更强**的判据覆盖（构造必须成功 + 5 个 `amg*` 选项
真被读取 + Apply 真实生效 + 稠密 oracle 独立复现）⇒ **判据只许变严**的纪律成立。
⚠ **同处修掉一个越界**：判据 3 末尾的 vtable 循环上界 `i < 3` 随 `kinds` 缩为 2 ⇒ 同步改为 `i < 2`（否则越界读）。

---

## 裁定 5（**推翻 D-07 裁定 7-7**）：失败时 **`x` 保持原值**，但 **`report` 回填 `status`**

D-07 裁定 7-7 写的是「失败时 `report` 一个字节都不写」⇒ **与既有实现和既有冻结测试相反**，
负责人**独立核实**（`src/Linalg/Solve/Solve.cpp`）：

- 入口**先清零**报告的 7 个字段（`:1238-1246`）；
- **每一次失败都回填 `report->status = st`**（`:1270-1274` 等 **8 处**同款）；
- 而 **`x` 保持调用方原值**（`:1362` 注释「求解失败绝不清零 x」）；
- 既有冻结测试 `tests/Unit/Linalg/TestSolve.cpp` **断言** `rep.status == XF_LINALG_SINGULAR / NO_CONVERGE / OOM / NOT_IMPLEMENTED`（`:553/562/633/708/926`）。

⇒ **裁定**：`XfIter_Solve` **照 `XfMat_Solve` 同款** —— 失败时 **`x` 保持原值**（硬纪律），
**`report` 回填 `status`**（只回填状态码，**不写「成功值」**：迭代数/残差在失败时是清零态）。

**为什么必须这样**：若照 D-07 原裁定，`XfIterReport.status`（"本次求解的 XfStatus 值"）
**永远是 `XF_OK`** ⇒ 字段语义空转 + 与裁定 6 的「与 `XfSolveReport` 逐字对齐」同时失效
+ 案卷 10 条「report 保持哨兵」的用例会**把这个错误固化进测试**（DEFECTS README 经验 3）。

⚠ **连带**：`00 篇 §1.3` 的通则「除 `XF_OVERFLOW` 外，一切失败不写出参」**需订正**为
「**解场不写出参；诊断报告回填状态码**」⇒ 登记为设计资料同步项（`DOC-SYNC2`）。

---

## 裁定 6：PCG **breakdown**（ρ ≤ 0，预条件后矩阵非正定）⇒ `XF_LINALG_NO_CONVERGE`

复核组员指出：案卷承认用「确定性 breakdown」检出非正定，但**失败矩阵里没有 breakdown 的码**
⇒ 实现方自选 ⇒ 落 `SHAPE` 语义错（调用方改不了输入）、落 `ILL_COND` 惩罚过重（FATAL）。

⇒ **裁定**：`XF_LINALG_NO_CONVERGE`（SERIOUS）。理由：它是**数值事件**（不是输入错误），
与「迭代达上限未收敛」同属一类；**不用** `SHAPE`（调用方改输入也改不了矩阵的正定性）、
**不用** `ILL_COND`（FATAL 会让调用方丢弃整个 Analysis）。
⚠ 代价：调用方**不能**只凭状态码区分「达上限」与「breakdown」。
⚠ **订正（2026-10-20，D-08 裁定 6 自身修正）**：本条原文写着"头注已明写
『二者同码，靠 `iterNums` 与 `maxIterUsed` 的关系区分』"——**这句是错的**：
失败时报告的诊断字段是**清零态**（D-08 裁定 5）⇒ `iterNums` 恒 0 ⇒
**二者不可区分**。⇒ 正确表述：**「达上限」与「breakdown」同码且不可区分**；
`Iter.h` rev2 的 @return 只写"迭代未达容差（含 PCG breakdown）"，
**未**承诺任何区分手段 ⇒ 头与裁定现已一致。
⚠ 将来若要可区分，**唯一**不破坏 ABI 的做法是**新头**（新报告字段），
而不是给 `XfIterReport` 追加字段（那会改 ABI 快照）。

---

## 裁定 7：USER 族预条件器与未实现的 Krylov 族 ⇒ **逐个列出** `XF_NOT_IMPLEMENTED`

- `precond` 传入 **USER 族**（用户 vtable）⇒ `XF_NOT_IMPLEMENTED`（MILD）——
  裸缓冲通道要改 vtable 布局 = 破坏性变更 ⇒ 登记 **ITER-VTABLE2**；
- `kind` 为 `XF_ITER_GMRES` / `XF_ITER_BICGSTAB` / `XF_ITER_CG_HYPER` ⇒ **逐个**列
  `XF_NOT_IMPLEMENTED`（**绝不静默退回 PCG** —— 静默退回会让调用方误判算法族与收敛行为）；
- `kind` 为 `XF_DIRECT_LU` / `XF_DIRECT_LDLT`（**非 Krylov**）⇒ `XF_BAD_PARAM`。

---

## 裁定 8：`‖b‖ = 0` 分支沿用 D-05 口径，但**必须明写该分支不具尺度不变性**

复核实测：同一问题 A 与 1e-12·A 在该分支迭代数 **26 → 0** ⇒ 把无量纲 `iterativeTol`
当绝对阈值是**量纲混用**。
⇒ **裁定**：**不新增字段**（Iter.h 虽是新头，但 G10「宁少勿多」+ 契约简洁优先），
沿用 D-05 裁定 5 的口径（`‖b‖=0` 时判**绝对**残差 `‖r‖₂ ≤ tolUsed`），
**并在 `Iter.h` 头注明写「该分支不具尺度不变性，跨问题比较迭代数须同时看 `tolUsed` 与问题尺度」**。
⇒ 这与 D-06 裁定 1 同款处理：**口径不理想就如实写明代价，而不是偷偷改判据或加字段**。

---

## 裁定 9：`Iter.h` 的公共依赖 ⇒ **include `Sparse.h` + `Precond.h`**（不靠前向声明）

`XfSolverKind` 在 `Sparse.h`；`XfPrecond` 在 `Precond.h`（`Precond.h` 已 include `Sparse.h`
⇒ **无依赖环**）。复核组员问「用前向声明还是 include」⇒ **裁定 include**：
前向声明会与 `Precond.h` 的 typedef 形式**双源**（一处改 typedef 形态 ⇒ 前向声明静默失配），
而多一条同层依赖边的代价远小于失配风险。

---

## 裁定 10：0.1.0 **永不降级** ⇒ `fallback` 恒 0；`XfIterFallbackReason` 定义 **NONE + PRECOND**

- 内建 PCG **不静默降级**（XF 核心纪律）⇒ 预条件器不可用 ⇒ **报 `XF_NOT_IMPLEMENTED`**（MILD），
  **不**退回无预条件运行 ⇒ `fallback` 恒 0、`fallbackReason` 恒 `NONE` ⇒ **头注明写**。
- 枚举成员进 ABI 快照（裁定 1）⇒ **一次性**把将来要用的 `XF_ITER_FALLBACK_PRECOND` 登记进去
  （ITER-VTABLE2 之后的降级语义），避免将来再追加成员时又要走破坏性变更。
- ⚠ 与 `Backend.h` 的降级原因枚举**并存**（两份词汇的代价是明写的，D-07 裁定 4 的原意）。

---

## 裁定 11：**单次调用内预条件器必须固定**（M 变化 ⇒ 那不是 PCG）

`XfIter_Solve` **不**在迭代过程中重分解 M。若未来放开可变预条件器（共轭性不成立），
必须换 FGMRES 变体 ⇒ **头注写死**，否则 ITER-VTABLE2 放开时会**静默算错**。

---

## 裁定 12：报告指标是**后向误差** —— 头注必须写明

复核实测：2D Laplacian 后向 4.36e-9 / 前向 1.65e-9；1D n=200 后向 4.83e-14 而 cond₂=1.64e4。
⇒ `residRelative` **不等于「解已准」**；前向误差上界 ≈ **cond₂(A) × 本值**。
⇒ 头注写明（已写入 `Iter.h`），否则调用方会在病态问题上拿到「看着收敛、实则偏 1e-4」的解。

---

## 裁定 13：**不做域校验** —— 后果由调用方负责

本入口**不**校验 mat / rhs / x 是否属同一 Analysis ⇒ 头注明写。

---

## 裁定 14：迭代上限默认 = n 的**精确表述**与后果

「Krylov 维数 n ⇒ 精确算术下 n 步内收敛」；**浮点下 n 步可能仍达不到容差**
⇒ **达到上限未收敛是合法的数值结果**（`XF_LINALG_NO_CONVERGE`），不是内核错误 ⇒ 头注写明。

---

## 裁定 15（GATE-DEADOPT-EXTRACT 的三个待裁点）：**三项全部按组员建议采纳**

| # | 事项 | 裁定 | 理由 |
|---|---|---|---|
| ① | **DO04-B**（只用于「空 then 分支且无 else」的 if 条件）算不算缺陷 | **算缺陷，保留判红** | 「读了不用」就是死选项；XF 的纪律是不让"读了不用"隐形。⚠ 判据的**已知漏报形态**（7 条）已在工具头注登记 |
| ② | **DO04-C**（实参传给不读该形参的函数）与 **DO02** 是否重复报 | **保留两处** | 事实位置不同（被调侧 vs 调用侧）⇒ **修复路径不同**，与 DO01/DO02/DO03 的分工精神一致 |
| ③ | **登记键形态** `<路径>::<局部量>#<字段>`（`@arg`/`@empty` 区分形态） | **接受** | `#` 不与既有三类键（`<结构>.<字段>` / `<路径>::<函数>.<形参>`）冲突 ⇒ 不会误吞另一规则的登记 |

⚠ **登记纪律不变**（裁定 6 in D-05）：登记 ≠ 豁免；真实缺口**不**登记为豁免。

---

## 裁定 16：复核组员报出的**既有头失败矩阵漏写** ⇒ 登记为缺陷项，**本轮不改**

复核组员（负责人**部分独立核实**：已亲自核对 `Solve.cpp` 的 report 写入口径、
`Status.cpp` 的逐码严重级登记）报出下列漏写。⇒ **全部登记为新队列项**，本轮**不动**
（避免与在飞组员冲突，且改既有实现会动既有冻结测试的断言）：

| 头 | 入口 | 漏写 | 备注 |
|---|---|---|---|
| `Sparse.h` | `XfMat_Solve` | `XF_NOT_IMPLEMENTED` | 已实际返回（`kind==XF_ITER_PCG` ⇒ `Solve.cpp:1265`；`TestSolve.cpp:925` 断言） |
| `Sparse.h` | `XfMat_Solve` | `XF_OOM` | `memoryLimitBytes` 超限 ⇒ 已实际返回 |
| `Sparse.h` | `XfMat_Solve` | 长度/值型错配的码 | 实现返 `XF_BAD_PARAM`（`:1342-1345`），而**同层 `Oper.h` 对同一类错误用 `XF_LINALG_SHAPE`** ⇒ **同层同错两码**（本轮 `Iter.h` 跟 `Oper.h` 的 SHAPE） |
| `Sparse.h` | `XfMat_Factorize` | `XF_NOT_IMPLEMENTED` | rev4 的 @note 只写了 `XfMat_Solve` ⇒「PCG 归 Iter.h」在冻结头里只落了一半 |
| `Eigen.h` | `XfEigen_Create` | `XF_NOT_IMPLEMENTED` | 头内自相矛盾（头注说未实现能力恒返该码，矩阵行只有 `BAD_PARAM / OOM`） |
| `Ordering.h` | `XfOrder_EstimateFill` | `XF_NOT_IMPLEMENTED` | 同一个 `kind` 在 `XfOrder_Create` 行已列，本行未列 ⇒ 同头同 kind 两行不一致 |
| `Oper.h` / `Precond.h` | 场级入口 | `XF_STALE_HANDLE` | `Core/Field.h` 明写「场未绑定数据段 ⇒ `XF_STALE_HANDLE`」，但矩阵无一行列它 |

⚠ **本轮 `Iter.h` 的对应口径**（已写入冻结头）：`XF_STALE_HANDLE`（场未绑定）、
`XF_LINALG_SHAPE`（长度/值型/前提不符）、`XF_LINALG_PRECOND_APPLIC`（预条件器与矩阵不符）、
`XF_LINALG_NO_CONVERGE`（未达容差 **含 breakdown**）、`XF_OOM`、`XF_OVERFLOW`、
`XF_NOT_IMPLEMENTED`（未实现 kind / USER 族预条件器）、`XF_BAD_PARAM`。

⚠ **本表第 3 行的实现侧事实已过期（负责人 2026-10-20 订正，裁定 16 的实现分叉已闭合）**：
该行原写「实现返 `XF_BAD_PARAM`（`:1342-1345`）」。**现 `src/Linalg/Solve/Solve.cpp:1342-1352`
已返 `XF_LINALG_SHAPE`**，代码注释明写「同层同错同码（D-06 裁定 4 + D-08 裁定 16）」
⇒ **实现侧的历史分叉已闭合**，本行的**头侧**漏写（`Sparse.h` 失败矩阵未列该码）仍**未改**
（仍归 `FAILMATRIX-01` 队列项，本轮不动既有冻结头）。
⇒ 教训：裁定文档里引用**实现行号**的陈述会随实现演进过期 ⇒ 引用应优先用**符号名**，
行号只作定位辅助（与 D-09 裁定 38 同款纪律）。

---

## 裁定 17（门禁自身补洞）：**L004 缺了 L005 已有的「按后缀过滤」**（同源遗漏）

GATE-DEADOPT-EXTRACT 组员新加的 `tools/deadopts.py` 类型词表注释里写着
`delete p;` ⇒ **lint L004 判红 2 处**。

**根因（负责人亲自读 `tools/lint.py` 确认）**：`check_bare_alloc` **不按后缀过滤**
⇒ 把 **Python 脚本**套上了 C/C++ 的裸分配规则；而 C++ 侧本来没问题
（`_code_only` 已剥离注释）⇒ **真正的缺口是「后缀」不是「注释」**。
同源的 `check_exceptions`（L005）**已有**后缀过滤（其注释明写「第一版未按后缀过滤」
把三个门禁脚本自身的 `try/except` 判成违规）⇒ **L004 是同款遗漏**。

⇒ **裁定**：`L004` 与 `L005` 同款，**只对 `.h` / `.cpp` 生效**。
**代价明写**：Python 脚本里的真裸分配不再被本规则覆盖 ⇒ 门禁脚本自身的分配纪律
由**负责人逐个过目**承担。
**反例已补**：`tests/Gate/cases/L004_py_ok.py.in`（正例片段，钉住这条豁免）⇒
改回原样时反例会红。

⚠ **这是「为绕过门禁而改文字」的反面**：组员的注释**一个字没动**，
是**门禁的判据本身有洞** ⇒ 改门禁，不改注释。

---

## 裁定 18（GATE-DET 独立复现的既有缺陷）：**立缺陷单，本轮不修**

GATE-DET 组员用**自写 oracle + 黑盒探针**独立复现了前任上报的疑似缺陷，
**结论：成立**（且给出了精确触发条件）：

- **根因**：`src/Linalg/Ordering/Ordering.cpp` 的 `BuildSymGraph` 压缩趟
  `g->off[i]=w; w+=u;` 改了偏移，但 `Unique` 是**原地**去重 ⇒
  **去重后的邻接没有移到前部** ⇒ 图被重复边污染（模型实测：全存储下 **144/144** 行
  有重复邻居、**143/144** 行邻接被污染）。
- **后果**：RCM 出**非双射**置换（144 项里 114 重复 + 114 缺失）⇒ 命中双射校验 ⇒
  `XF_LINALG_ORDER_REJECT`；ND/NDS 的拒绝点是**另一处**（置换没写满，`k != n`）
  ⇒ **状态码相同、归因不同**。
- **触发条件（精确）**：**存储模式里同时含 (i,j) 与 (j,i)**（对称矩阵按**全存储**存放）。
  黑盒实测 3 形态 × 6 族：下三角 **6/6 OK**、上三角（非对称）**6/6 OK**、
  全存储 **RCM/ND/NDS → `XF_LINALG_ORDER_REJECT`**；AMD/AMDe/COLAMD 在全存储下**仍合法双射**。
  ⇒ **XF 契约内不触发**（对称矩阵只存下三角）⇒ 不是**当前**的正确性缺陷，
  但**是真实的鲁棒性缺陷**（用户用全存储 + RCM 就会撞上）。
- **不是 G8 引入的**（门禁只读返回值，不改 `src/`）。

⇒ **裁定**：**立缺陷单 `ORDER-SYMGRAPH`**（队列项），**本轮不修**（不在任何在飞组员的
路权内，且修它要动 `Ordering.cpp` 的核心压缩趟 ⇒ 必须单独一轮 + 独立 oracle）。
⚠ **连带登记**：G8 门禁**目前根本没覆盖**「全存储 + RCM/ND/NDS」（该组合恒失败）
⇒ **缺陷修好之前不加这三个用例**（加了就是恒红 ⇒ 门禁被整体忽略）。

---

## 裁定 19：Krylov 用 **`XfIterOpts` 的自有字段** ⇒ `XfSolverOpts` 的迭代字段**永不被 Krylov 读**

`D-05` 裁定 5 定的消零条件是「**Krylov 路径落地并读取 `XfSolverOpts.iterativeMax/iterativeTol`
时必须消零**」。本轮冻结 `Iter.h` 时，Krylov 的迭代参数落在**新头自己的 `XfIterOpts`**
（`iterativeMax` / `iterativeTol` / `initPolicy` / `kind`）⇒ **Krylov 不会读
`XfSolverOpts` 的这两个字段** ⇒ 那两条 G10 登记的**消零条件不会发生**
⇒ **过期的假登记**（登记纪律：登记理由必须写"什么时候必须消零"）。

⇒ **裁定**：`XfSolverOpts.iterativeMax` / `.iterativeTol` 的登记理由**订正**为
「消零条件 = **`XfSolverOpts` 被彻底下线时**（届时 `XfMat_Solve` 的迭代族入口一并迁走）」。
**已改**（`tools/deadopts.py` 的登记表 + 注释）。

⚠ **顺带记录一个设计后果**：`XfSolverOpts` 与 `XfIterOpts` **各有一对同名的迭代参数**
⇒ 同一语义在两个公共结构里各存一份 ⇒ 调用方若同时持有两套选项会困惑。
⇒ **这是「公共面零变化」的代价**（不能给 `XfSolverOpts` 追加字段，也不能删它的字段）
⇒ 登记为**已知分叉**；将来若下线 `XfSolverOpts`，两套选项自然合一。

---

## 裁定 20~26（ITER-CASES-V2 回写后的定案；对应 `docs/DEFECTS/evidence/iter_contract_cases_v2.md`）

回写组员把 33 条回写成 **37 条**（33 + 新增 4），逐条修正了 6 条**实测不成立/不可判定**的判据
与 4 条**不可执行**的用例，并补了 O-6 的**数据退化**防线。**全部数字来自实跑**（WSL 纯 Python、
无 numpy、无 RNG；5 个 `PYTHONHASHSEED` 输出 md5 全等；文档自检脚本核对**50 个实测数字全部命中实验输出**）。

| # | 事项 | 裁定 | 依据 / 代价 |
|---|---|---|---|
| 20 | 对账容差 `thr = C·(iterativeTol + κ·n·u)` 的系数 `C` 取什么形式 | **`C = max(κ, 2)`** | 前向误差 = κ·(后向误差) + 舍入项 κ·n·u ⇒ tol 项要求 `C ≥ κ`、舍入项要求 `C ≥ 2` ⇒ `max(κ,2)` 是**最小合法值**（更小则不成立）。⚠ 代价：`tol < 2e-12` 时舍入项主导，判据退化为"只看舍入" ⇒ 已在 v2 写明 |
| 21 | 失败时 `report.structSize` 写什么 | **保持调用方写的值（不清零）** | 既有 `XfMat_Solve` 的清零块（`Solve.cpp:1239-1245`）**只清 7 个数据字段**，不含 `structSize`（它是 ABI 版本门，不是数据）⇒ **照既有实现**。**已写进 `Iter.h` rev2 的 @note** |
| 22 | "对称性不符"怎么判定（公开面可判定） | **读调用方声明的 `symmetry` + 确定性 breakdown；不做任何抽样** | `XF_MAT_GENERAL` 而算法要求 SPD ⇒ `XF_LINALG_SHAPE`（前提不符，调用方改声明即可）；ρ≤0 的 breakdown 另走 `XF_LINALG_NO_CONVERGE`（D-08 裁定 6）。⚠ 抽样即推断（`Sparse.h` rev4 已删随机对称性抽查）⇒ 不得回头 |
| 23 | `XF_OVERFLOW` 的**确定性**触发构造 | **b 含 Inf/NaN ⇒ 初始残差即非有限 ⇒ 首次迭代就溢出** | 判据必须可复现 ⇒ 不得靠"随机数溢出"。⚠ 由实现侧确认溢出点在迭代内（而非入口的输入检查）—— **实现收工时核对** |
| 24 | `XF_OOM` 的**确定性**构造 | **给极小 Arena 配额**（如 16 B）⇒ 工作缓冲分配失败 | 同上，必须可复现；⚠ 配额字节数由实现定 ⇒ 判据写成"配额 < 工作缓冲需求 ⇒ XF_OOM"，**不钉死字节数** |
| 25 | `SHAPE` 与 `PRECOND_APPLIC` 同时成立时的检查顺序 | **先 SHAPE（长度/值型/前提）→ 再 PRECOND_APPLIC（预条件器与矩阵不匹配）→ 再 NOT_IMPLEMENTED（族可用性）** | 多个前提同时不成立时，调用方拿到的**第一个码**必须是**离输入最近**的那个（改输入即可解决的那个）。**已写进 `Iter.h` rev2 的 @note** |
| 26 | **复核组员的数字与回写组员的数字不一致** | **采信回写组员的 D-1 为 v2 基线**；复核组员的数字标为「**不可复现**」 | **根因**：复核组员的**数据集构造未在 v1 文档中给出** ⇒ 其具体数字无法被第三方重算。⚠ **现象一致**（同量级、同方向）⇒ 结论不受影响，但**数字不可引用**。⇒ **登记为方法论缺口**：组员交付的实测数字必须**附带可复现的数据构造**（数据集 + 边界条件 + 规模），否则数字不可采信。 |

⚠ 裁定 20~26 中的 21 与 25 **已落进 `include/XF/Linalg/Iter.h` rev2**（**注释级**，
字段与枚举成员零变化 ⇒ **ABI 快照 2495 条不变**）。

⚠ **未实测声明（诚实登记）**：v2 的 37 条**全部**尚未在 XF 实现上跑过（`XfIter_Solve` 尚不存在）
⇒ v2 的数字是 **oracle 侧基线**，**不是实现证据**。实现验收由 `ITER-IMPL` 项承接
（8 条未实测项已由回写组员逐条列明）。

---

## 附：负责人对复核组员主张的独立核验记录

| 复核主张 | 负责人核验 | 结论 |
|---|---|---|
| 失败时 `report` 被回填 `status`（与 D-07 裁定 7-7 相反） | 亲自读 `Solve.cpp:1238-1246`、`:1270-1274`（8 处） | ✅ **成立** ⇒ 裁定 5 推翻 D-07 裁定 7-7 |
| `XF_LINALG_SHAPE` 是 SERIOUS（不是 FATAL） | 亲自读 `Status.cpp:158-177` 逐码登记 | ✅ **成立**（`ILL_COND`/`OOM` 是 FATAL；`NOT_IMPLEMENTED` 是 **MILD**） |
| `XF_LINALG_PRECOND_APPLIC` 在 `Status.h` 与 `Precond.h` 双定义 | 亲自读两处定义（同替换 ⇒ 合法） | ✅ **成立** ⇒ `Iter.h` 只 include `Status.h`（D-07 裁定 6） |
| 枚举成员的行内注释进 ABI 快照 | 亲自加「（已落地）」触发 `abi.py` 判红 | ✅ **成立** ⇒ 裁定 1 |
| 4 条用例不可执行、6 条判据实测不成立 | 未逐条复现（**未实测**） | ⚠ **采纳为"回写用例"的前置**，不作为"实现判据"直接使用 |

⚠ **未实测声明**：裁定 5/6/7/8 的**具体数值**（如"26→0"、"171→51"）来自组员报告；
负责人**独立复现**的是构建、ctest、ABI、门禁与源码事实。**数值未逐个复现，不作实现判据。**

---

## 裁定 27（ILU 族在 PCG 路径上的处置）：**方案 B 成立** —— ILU 族**不得**用于任何对称问题的预条件

**来源**：`docs/DEFECTS/evidence/ilu_symmetry.md`（ILU 对称性证据调查，387 行；
探针 `build/ilu_probe/ilu_symmetry_probe.cpp` 链真 `build/dev/libxf_linalg.a`）。
口径沿用 `TestPrecond.cpp`（外部反演 M⁻¹）+ `TestPrecondAmg.cpp` 判据 1c
（`max|M⁻¹−(M⁻¹)ᵀ| / max|M⁻¹|`）+ LDLᵀ 判 SPD。

**背景与两方案**：
- 既有裁定已定：**ILU0 / ILUK / ILUT 在 PCG 路径上快失败**（`XF_LINALG_PRECOND_APPLIC`），
  因为 PCG 要求 **M⁻¹ 对称正定**，而 ILU 族对对称存储矩阵的分解**非对称**。
- 遗留两问：① **方案 A**「让 ILU 吃**全存储**（不只下三角）」能否救回对称性？
  ② **方案 B**「明确限定 ILU 只用于非对称问题」？
- 组员实测（对称性残差 ratio，**半存储 → 全存储**）：

  | 矩阵 | ILU0 | ILUK2 | ILUT | IC | SA_AMG |
  |---|---|---|---|---|---|
  | A3 4×4（有填充） | 2.5e-01 → **0.0** | 2.5e-01 → **7.142857e-02** | 2.5e-01 → **7.142857e-02** | 0.0 | 9.42e-18 |
  | A6 6×6 Laplacian | 2.5e-01 → 7.699913e-17 | 2.5e-01 → **1.520376e-01** | 2.5e-01 → **1.554839e-01** | 7.699913e-17 | 2.404490e-16 |
  | A4 对称不定 | 1.0 → 0.0（**但不定**，LDLᵀ min = −3.0） | 同 | 同 | 拒 | 拒 |

**决策**：

1. **方案 A 无效**（对 ILUK / ILUT）：全存储下**仍然不对称**（7.14e-02 ~ 1.55e-01，
   比机器精度高 **14 个数量级**）⇒ 根因是 **ILU 的填充只落 U 侧**
   （`src/Linalg/Precond/Precond.cpp:485,495`）⇒ 喂全存储**救不回**对称性。
2. **方案 A 对 ILU0 成立但收益为零**：`cap = 0` ⇒ 无填充 ⇒ 全存储下确实对称；
   但 **A6 上 `IC` 的 M⁻¹ 与全存储 ILU0 的 M⁻¹ 逐位相同** ⇒ **"改用 ILU0"拿不到任何收益**，
   反而失去 IC 的正定性保证。⇒ **不为 ILU0 开例外**。
3. ⇒ **方案 B 成立并定案**：**ILU 族不得用于任何对称问题的预条件**（PCG 路径恒返
   `XF_LINALG_PRECOND_APPLIC`；USER 族与未来非对称 Krylov 另议）。
   ILU 族的正当用途限于**非对称问题的直接法不完全分解**（`XfMat_Factorize` 路径）。
4. **PCG 后果实测**（组员自写稠密 PCG）：半存储 ILU **200 步不收敛**（残差 1.615478e-01，
   共轭缺陷 0.91）；全存储 ILU0 **13 步收敛**（与 IC 同值）；全存储 ILUK / ILUT 仍 **200 步不收敛**
   ⇒ 与决策 1、2 完全一致。
5. **契约落点**（ABI 中性，组员已实测）：`Precond.h` 的 `XfPrecondKind` 之前加**块注释**写族能力；
   `Precond.h` 的 `XfPrecond_Apply` `@note` 补「ILU 族 M⁻¹ 不对称」；
   `Iter.h` 的 `XfIter_Solve` `@note` 补「ILU 三族恒返 `XF_LINALG_PRECOND_APPLIC`」。
   **不动**枚举行内 `///<` 注释、**不加**字段/枚举成员 ⇒ ABI 快照零变化（组员实测 2521 条一致）。

**⚠ 负责人数字更正（按 D-08 裁定 26「组员数字必须可复现」）**：
本人此前记录的 ILU 族 M⁻¹ 对称性残差基线 **`1.467e-02`** —— 在本次**统一口径**下
（`TestPrecondAmg.cpp` 判据 1c）**未复现**（同一 Laplacian 族恒为 **`2.500000e-01`**）
⇒ **该数字不采信**，以组员的 `2.5e-01` 为准。
⇒ **结论方向不变**（ILU 族非对称 ⇒ PCG 不可用），且**更强**：全存储也救不回。

**后果与代价**：

- 正面：① PCG 的**前置条件**（M⁻¹ 对称正定）现在是**可判的**（对称性 + SPD 两条检查都能写成断言）；
  ② 排除了"ILU 全存储就能用"这条**看似可行、实则无效**的路（省掉一次契约变更 + 一次 ABI 重拍）。
- 代价：① **ILU 族在非对称 Krylov 落地前无正当用途**（如实登记，队列项 `ILU-SYMMETRY` 关闭说明里写明）；
  ② 「ILU0 全存储 ⇒ 对称且正定」属**未证实**（620 例无反例，但样本含退化）⇒ **不开放**；
  ③ 未来若要支持非对称 Krylov（BiCGSTAB / GMRES），ILU 才重新成为候选 ⇒ 届时另立 ADR。

**关联章节**：`docs/DEFECTS/evidence/ilu_symmetry.md`；`src/Linalg/Precond/Precond.cpp`
（填充只落 U 侧：`:485,495`）；`include/XF/Linalg/Precond.h`（`XfPrecondKind` /
`XfPrecond_Apply`）；`include/XF/Linalg/Iter.h`（`XfIter_Solve`）；
`tests/Unit/Linalg/TestPrecondAmg.cpp`（判据 1c 口径）；D-08 裁定 26。

---

## 裁定 28：ILU 族的**真实缺陷**登记 —— 只查零主元、**不查负主元**（`ILU-NEGPIVOT`）

- 组员实测发现：`src/Linalg/Precond/Precond.cpp:456-457,552-555` 的 ILU 路径**只查零主元**、
  **不查负主元** ⇒ 可构造「**对称但不定**」的 M⁻¹（A4 实测 LDLᵀ 的 min = **−3.0**）。
- ⇒ **裁定**：
  ① 登记为**真实缺陷**（队列项 `ILU-NEGPIVOT`）——**不**在裁定 27 的同批里改
     （避免与 ILU 路径的其它改动混在一起，且该缺陷的**影响面**取决于 ILU 族的最终用途）。
  ② 但**边界必须写明**：对**一般非对称**问题，LU 型分解的**负主元是合法的**（不要求正定）
     ⇒ 该缺陷**不是**"ILU 分解算错了"，而是"ILU 作为**对称问题**的预条件器时不安全"
     ⇒ 与裁定 27 的结论**同源**：**ILU 族不得进入对称问题路径**。
  ③ 若将来因**非对称 Krylov** 而解禁 ILU，则**必须**同时补上「负主元 ⇒ 明确定义」
     （是失败、是继续、还是带符号继续）——**那是一个契约决策**，不是实现细节。
- ⇒ **不采信**的部分：组员标为 S2/S3 的「填充只落 U 侧」「ILUT 双阈值不对称」
  是**既有族内约定**（不是 bug），本裁定**不**把它们登记为缺陷。

**关联章节**：`src/Linalg/Precond/Precond.cpp:456-457,552-555`；
`docs/DEFECTS/evidence/ilu_symmetry.md`；裁定 27。

---

## 裁定 29：ILU 族的**公开契约补写**（ABI 中性，三处注释）

- 裁定 27 的结论必须**落到公共契约**（否则调用方无从知道"ILU 不能用于 PCG"）。
- ⇒ **裁定**：在 `Precond.h`（`XfPrecondKind` 之前的块注释 + `XfPrecond_Apply` 的 `@note`）
  与 `Iter.h`（`XfIter_Solve` 的 `@note`）补写三句族能力说明，
  **纯注释级**、**不加字段/枚举成员** ⇒ **ABI 快照零变化**（组员已实测 2521 条一致）。
- ⚠ **本轮不落**：这三处属**既有公共头**的注释改动，而 `FAILMATRIX-01`（`Oper.h`/`Precond.h`）
  与 `FAILMATRIX-02`（双定义收敛）**同批要改这两个头** ⇒ **合并到那一批**做，
  避免同一头被两个写者分两次改（G13 文件所有权）。

**关联章节**：`include/XF/Linalg/Precond.h`；`include/XF/Linalg/Iter.h`；
`docs/BACKLOG/queue.json`（`FAILMATRIX-01` / `FAILMATRIX-02`）；裁定 27。

---

## 裁定 30：`Oper.h` 的失败矩阵**按实现事实补齐**（双层漏写，ABI 中性）

- `FAILMATRIX-01` 拆分后本项只负责 `Oper.h` 与 `Precond.h` 的 `XF_STALE_HANDLE`。
  取证（**逐条读实现取数路径，不按惯例推断**）后确认：`Oper.h` 的漏写是**双层**的 ——
  ① **逐入口 `@return`** 文档未写 `XF_STALE_HANDLE` / `XF_NOT_IMPLEMENTED`；
  ② **文件末尾的汇总失败矩阵表**同样未写。
- ⇒ **裁定**：
  ① **13 个入口**的逐入口 `@return` 与汇总矩阵**双层**补写两个码；
  ② 补写**依据是实现的取数路径**，逐条对应：

     | 入口 | 取数路径 | 补入的码 |
     |---|---|---|
     | `XfMat_SpMV` / `MulVec` / `SpMVTranspose` / `SpMVBlock` / `MulVecBlock` | `AcquireMatView` + `AcquireVecView` + `AcquireVecViewMut` | `STALE_HANDLE` + `NOT_IMPLEMENTED` |
     | `XfVec_Axpy` / `Scal` / `Dot` | `AcquireVecView` / `AcquireVecViewMut` | `STALE_HANDLE` + `NOT_IMPLEMENTED` |
     | `XfMat_ProbeSymmetry` / `CheckSymmetry` | `XfCsr_PatternView` + `XfCsr_ProbeSymmetry` | `STALE_HANDLE`（**不**含 `NOT_IMPLEMENTED`：不检查数值值型） |
     | `XfMat_SetRowOwner` | `XfCsr_DomainNums` + `PatternView` + `StoreRowOwner` | `STALE_HANDLE` |
     | `XfMat_RowOwner` | `XfCsr_RowOwnerOf` | `STALE_HANDLE` |
     | `XfMat_AskDomainRange` | `XfCsr_DomainRange` | `STALE_HANDLE` |

  ③ **`NOT_IMPLEMENTED` 的语义写进头注**：场的数据段值型不是 F64 时，本层数值内核
     （`double`）无法直接使用 —— 把 F32 段当 `double` 读会得到**静默错误**的乘积
     ⇒ 本层**不代为转换**，明确报「不支持」。
  ④ **`STALE_HANDLE` 的语义写进头注**：句柄失效 / 场未绑定数据段 ⇒ 调用方该查的是
     **绑定生命周期**（建了没？绑了没？注销了没？），不是「参数传错了」⇒ 与
     `XF_BAD_PARAM` 分码，排查路径完全不同。
  ⑤ **纯注释订正**（接口、字段、枚举成员均未动 ⇒ **ABI 快照零变化**）。

**关联章节**：`include/XF/Linalg/Oper.h`（rev3）；`src/Linalg/Oper/Oper.cpp`
（`AcquireMatView` / `AcquireVecView` / `AcquireVecViewMut` / `CheckBlock`）；
`src/Linalg/Sparse/Csr.cpp`（`XfCsr_DomainNums` / `RowOwnerOf` / `DomainRange`）；裁定 16。

---

## 裁定 31：`XfPrecond_Apply` 的「场未绑定数据段」⇒ 撤回归一，改返 `XF_STALE_HANDLE`

- 事实：`src/Linalg/Precond/Precond.cpp` 曾把「场未绑定数据段」**归一为 `XF_BAD_PARAM`**，
  代码里的理由是「本入口的失败矩阵（头文件冻结）只列 BAD_PARAM / OVERFLOW」。
  底层 `Core/Service/Field.cpp` 的 `XfField_ViewMut` 对「登记表中找不到」的场
  **本来就返 `XF_STALE_HANDLE`** ⇒ 归一是**主动丢弃**了一个更精确的码。
- ⇒ **裁定**：
  ① **撤回该归一**：`XfPrecond_Apply` 对未绑定数据段的场**原样透传**
     `XF_STALE_HANDLE`（`Precond.h` rev5 已把该码列进失败矩阵与 `@return`）。
  ② **同层同错同码**（D-06 裁定 4）：同层 `Oper.h` / `Sparse.h` / `Iter.h` 均用
     `XF_STALE_HANDLE` 表达「句柄/场未绑定」⇒ 本头归队，不再是唯一的例外。
  ③ **诊断价值**：「绑定生命周期问题」与「参数值非法」的**排查路径完全不同**
     （前者查建场/绑定次序，后者查入参）⇒ 混成一个码即丢失诊断信息。
  ④ **判据边界不动**：`XF_BAD_PARAM` 仍留给**参数本身非法**（NULL 指针等）。
  ⑤ **顺带订正 rev4 的 ③**：rev4 记的「实现尚未对齐（长度/值型仍返 BAD_PARAM）」
     **已不成立** —— `Precond.cpp` 的长度/值型检查**现已**返回 `XF_LINALG_SHAPE`。
  ⑥ **既有冻结测试的断言同步订正**：`TestPrecond.cpp` 的
     `CaseApplyShapeMismatch` 注释（原写「未绑定数据段**仍**是 `XF_BAD_PARAM`」）
     改为指向新用例；新增 `CaseApplyStaleHandle` 钉住该码，并复验
     **失败时 `out` 逐位保持哨兵值**（不写出参）。
- ⚠ **为什么改冻结测试是允许的**：改的是**注释里对码的描述** + **新增一条断言**，
  既有断言**一条未删未改**；且判据变更由本裁定落档（`docs/DEFECTS/`），不是顺手改。

**关联章节**：`include/XF/Linalg/Precond.h`（rev5）；`src/Linalg/Precond/Precond.cpp`；
`tests/Unit/Linalg/TestPrecond.cpp`；`src/Core/Service/Field.cpp`（`XfField_ViewMut`）；
裁定 16、裁定 30。

---

## 裁定 32：`XfVec_DotRaw` 的 `±Inf` **恒漏检**（真实缺陷，已修）

- **报出来源**：DENSE-IMPL-BLAS 批次的组员在实现 `XfDense_Dot` 时发现 —— 复用层内既有核
  `XfVec_DotRaw` 时，其有限性判据**抓不到 `±Inf`**。
- **根因（负责人已复核）**：`src/Linalg/Sparse/Csr.cpp` 的 `XfVec_DotRaw` 原判据为
  ```c
  if (acc != acc || acc > HUGE_VAL || acc < -HUGE_VAL) { return XF_OVERFLOW; }
  ```
  而 `HUGE_VAL` 在 glibc 上**就是 `+Inf`** ⇒ `acc > +Inf` 与 `acc < -Inf` **恒为假**
  ⇒ **`±Inf` 恒漏检**（只有 NaN 被 `acc != acc` 抓到）⇒ 返回 `XF_OK` 并把 `Inf`
  **写出参** ⇒ **静默污染**下游的点积 / 预条件 / 迭代。
- ⇒ **裁定**：
  ① **登记为真实缺陷**并**已修复**：判据改为 `!std::isfinite(acc)`（NaN 与 `±Inf`
     一并覆盖，**不依赖 `HUGE_VAL` 的具体取值** —— 换一个平台它就不是 `+Inf` 了）。
  ② **不影响同文件的 `XfVec_ScalRaw`**：它的写法是 `v < HUGE_VAL`（**严格小于**）
     ⇒ `+Inf < +Inf` 为假 ⇒ **本来就能捕获** ⇒ 差别只在 `<` 与 `>`。**不动它**
     （它是对的）。
  ③ **同层影响面**：稀疏族公共入口 `XfVec_Dot`（`Oper.cpp`）经 `XfVec_DotRaw` ⇒
     **同洞**；Krylov 族 PCG 的点积（`Iter.cpp`）亦然 ⇒ 一并由本次修复闭合。
  ④ **契约无需改**：`Oper.h` 的 `XfVec_Dot` 失败矩阵**早已列出** `XF_OVERFLOW`
     ⇒ 本次是**实现向契约靠拢**，不是契约变更 ⇒ **既有断言一条未改**。
  ⑤ **组员的本地兜底**（`XfDense_Dot` 自行做了一次 `isfinite` 检查）：**保留**
     —— 理由不是"修完就该删"，而是**稠密族入口不依赖层内核的有限性判据**，
     这样的冗余让稠密族的正确性不随共享核的改动而漂移（代价是 O(1)、
     不产生第二份算术、不增扫描遍数）。

**关联章节**：`src/Linalg/Sparse/Csr.cpp`（`XfVec_DotRaw`）；`src/Linalg/Oper/Oper.cpp`
（`XfVec_Dot`）；`src/Linalg/Iter/Iter.cpp`（PCG 点积）；裁定 30。

---

## 裁定 33：负主元的**定性** = 「矩阵是否对称」的信号；**不采纳 α**，采纳 **γ 为主 + β 的文档化**

- **报出来源**：`ILU-NEGPIVOT` 批次的组员交稿 `docs/DEFECTS/evidence/ilu_negpivot.md`
  （探针 + **精确有理数 oracle**，连跑 3 次 md5 全等；文档 194 个实测数字 **100% 命中
  原始输出**；lint 0）。组员**未自行选定语义**，把三方案的代价摆出来交负责人裁定。
- **实测事实**（组员独立复现，负责人采信 —— 依据是「独立算法路径的 oracle + 3 次
  md5 一致 + 数字全可追溯」满足本项目对组员数字的采信标准）：
  · **对称 + 负主元 ⇒ M⁻¹ 不定**：S1 = tridiag(下1, diag(−2,3,3,2), 上1) ⇒ 主元
    `[−2,3,3,2]`；M⁻¹ 特征值 `[−1/2, 1/3, 1/3, 1/2]` ⇒ **不定**；XF 实测
    LDLᵀ(M⁻¹) 的 min = **−5.000000e-01**。S2 = tridiag(2,3,2) ⇒ `low` 存储的主元
    `[3,3,3,3]`（**无负主元**）、`full` 存储的主元 `[3, 5/3, 3/5, −11/3]` ⇒
    **存储模式依赖**；M⁻¹ 对称且 LDLᵀ = `[−3/11, 5/3, 3/5, 1/3]`、det = **−1/11**
    ⇒ 不定；XF 实测 min = **−2.727273e-01** = −3/11。
  · **一般非对称问题下负主元合法**：N1 主元 `[3,1,−1,7]` ⇒ 经 ILU 的解
    `A·x−b = [0,0,0,0]`（**精确**，容差 0）、`x = [13/21, −3/7, 5/7, 6/7]`、
    XF 偏差 1.665335e-16、GMRES **1** 步；N2 主元 `[3,7/3,9/7,−8/3,15/4]`、
    `M ≠ A`（`|M−A| = 2/3`）⇒ `M·x−b = [0,0,0,0,0]`（**精确**）、GMRES **16** 步、
    真残差 4.255428e-13。18 组 M⁻¹ 对拍全 PASS（最大偏差 3.633457e-16，
    thr 1.162706e-14）。
- ⇒ **裁定**：
  ① **负主元在 XF 语境下**本身不是缺陷** —— 它是「矩阵是否对称」的**信号**。
     边界只落在**对称路径**：对称 + 负主元 ⇒ M⁻¹ 不定 ⇒ 不可作对称预条件器；
     **一般非对称问题下负主元合法**（LU 型分解不要求正定）。
     ⇒ XF 现状（只查零主元）**在非对称路径上没错**；真缺口在**对称路径准入**
     （裁定 27 已在 PCG 侧覆盖到）。
  ② **不采纳 α（负主元 ⇒ 失败）**：**误杀合法非对称用法**，且**实现上不可判** ——
     ILU 分解层**不读对称性声明** ⇒ 它没有判断"该不该失败"的信号。
  ③ **采纳 γ 为主（对称声明 + ILU ⇒ `Create` 拒绝，同 IC 门）+ β 的注释级文档化**：
     - **γ** 的形式：「调用方声明矩阵对称 + 选了 ILU 族 ⇒ `Create` 拒」。
       代价：须改 `tests/Unit/Linalg/TestPrecond.cpp:419-426` 的**既有断言**
       （该用例当前正是「对称存储 + ILU0 ⇒ 构造成功」）⇒ **另立实现项**（含冻结
       测试与 ABI 复验），**本轮不动**。
       收益：它治的是**更根本**的问题 —— ILU 在对称存储下分解的**根本就不是那个
       算子**（填充只落 U 侧 + 只读存储半区）。
     - **β** 只以**注释级**落在公开契约（说明负主元的含义与边界），**不改数值行为**。
  ④ **订正裁定 28 的 T3 口径**：「**LU 主元**」与「**M⁻¹ 的 LDLᵀ 主元**」是**两个量**
     （A4 数据上分别是 **−3** 与 **−1/3**）⇒ 裁定 28 引用的「−3.0」是**前者**。
     本裁定引用的 **−5.000000e-01 / −2.727273e-01** 是**后者**（M⁻¹ 的不定性度量）。
     ⚠ 两者**不可混用** ⇒ 后续引用时必须写明是哪一个。
  ⑤ **诚实边界**（随裁定一并登记）：「负主元普遍合法」是**数学事实 + 两例复现**，
     **不是统计结论**（本次不引 RNG、未做大规模扫描）；XF 的**主元不可直读**
     （组员经「oracle 语义对齐 + M⁻¹ 逐位一致 + 模式封闭时 M=A 的唯一性」归属）；
     非对称 Krylov 未落地，GMRES 证据来自**自写**实现。

**关联章节**：`docs/DEFECTS/evidence/ilu_negpivot.md`；`src/Linalg/Precond/Precond.cpp`
（ILU 族分解段）；裁定 27、裁定 28。

---

## 裁定 34：ILU 方案 γ 的**触发信号与期望码定案**（依据组员提案 + 负责人复核）

- **报出来源**：`ILU-SYM-GATE-PROPOSE` 批次交稿
  `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md`（**520 行**；`src/`/`tests/`/`include/`
  **零改动**；lint 0 · ABI 2521 一致）。组员**未自行选定**语义，把候选与代价摆出来
  交负责人裁定。⚠ 组员**更正了任务书的一处错误引用**（我 brief 里写的「D-10 裁定 30」
  **不存在** —— D-10 裁定自 39 起；同款精神实际在 `Sparse.h` 头注 + D-10 裁定 155 ③/④）。
- **负责人复核的事实**：对称性声明的传递链已存在
  （`Sparse.h:173` → `Csr.cpp:1436` → `Csr.cpp:532-534` → `Precond.cpp:2164/2166`），
  且 **IC 门就在用它**（`Precond.cpp:2184-2186`）⇒ γ 只是把那一行**扩到 ILU 族**。
- ⇒ **裁定**：
  ① **触发信号 = 读 `XfMat` 句柄已携带的对称性声明**（`XF_MAT_SYMMETRIC`）——
     **公共面零变化、零新增取数路径**。**不采纳**「`XfPrecondOpts` 加字段」（被
     `structSize` 严格相等门**当场硬断**旧调用方，且与声明信息**重复**⇒ 两份真相）
     与「`Create` 加参数」（改公共签名 ⇒ 走 ABI 评审）。
  ② **期望码 = `XF_LINALG_PRECOND_APPLIC`**：码义本身含「对称性不符」
     （`Status.h:152`）、**IC 门同码**、**已在 `Create` 的失败矩阵内**
     ⇒ **失败矩阵零改动**。⚠ `XF_LINALG_SHAPE` 语义偏窄且要改**冻结头**的失败矩阵
     ⇒ 不采纳。
  ③ **范围 = 两处成对**（与 IC 对齐）：`Create` **与** `EstimateMemory` 各一道门
     —— 依据是 **IC 的两道门成对存在**（`Precond.cpp:2184` 与 `:2634`）。
     ⚠ `Apply` 阶段**不重复拒**（因子已构造，无从得知声明）；`Refactor` **不复核**
     声明（`Create` 已拒 ⇒ 这种因子**不可能存在**）⇒ 登记为已知边界即可。
  ④ **落点硬约束**：γ 门必须落在 `Precond.cpp:2157` **之后** ⇒ 否则
     `TestPrecondAmg.cpp:1034-1036` 会红。
  ⑤ **受影响面（组员推导，负责人采信其结构）**：**会红 3 处硬失败**（比已知多 2 处）
     —— `TestPrecond.cpp:425-426`（连带 `:448`、`:471-472` 两条冻结判据）、
     **`TestIter.cpp:1045-1046`**（连带裁定 27 的对称性探针 `:1047-1056` 与 PCG 侧
     拒绝 `:1081-1089`）、**`TestIter.cpp:1329`**（连带失败矩阵条目 `:1335-1339`）
     ⇒ **不是翻断言，而是四处判据重新注入**。
  ⑥ **契约改动范围**：`Precond.h` 三处（枚举前块注释 / `Create` 的 `@return` /
     `Apply` 的 `@note`）+ `Iter.h` 的 `XfIter_Solve` 的 `@note`（裁定 29）；
     **失败矩阵零改动**。⚠ **禁动** `Precond.h` 枚举行内 `///<` 注释（**进 ABI 快照**）。
  ⑦ **门禁债登记**：`Sparse.h` 的行内注释与头注**自相矛盾**（一处说某码、另一处说
     另一个）⇒ 另立小项订正，**不在本项范围**。
  ⑧ ⚠ **组员的一处诚实声明**：文档中的「会红」是**源码推导，未实测**
     （该组员的 owns 仅一个文档）⇒ 实现项必须**实测**确认，不得据此直接改断言。

**关联章节**：`docs/DEFECTS/evidence/ilu_sym_gate_proposal.md`；
`src/Linalg/Precond/Precond.cpp`（IC 门 `:2184` / `EstimateMemory` 门 `:2634`）；
`tests/Unit/Linalg/TestPrecond.cpp` · `tests/Unit/Linalg/TestIter.cpp`；裁定 27、裁定 33。

---

## 裁定 35：AMG 质量改进的验收与四项裁定点（`AMG-QUALITY` 第二轮）

- **交稿**：`src/Linalg/Precond/Precond.cpp`（**仅 AMG 段**，+641/−85，**ILU 段零改动**）
  + `docs/DEFECTS/evidence/amg_quality_baseline.md`（新建）。
- ⇒ **裁定**：
  ① **`XfPrecondOpts._pad0` 作为 W 循环类型载体：采纳方案 C**（读 `_pad0`：`2` ⇒ W、
     其余 ⇒ V；**既有调用方逐位不变**），**否决方案 A**（把 `_pad0` **改名**为
     `amgCycleType`）—— ⚠ **方案 A 并不 ABI 中性**：`tools/abi.py` 的 `FIELD_RE`
     记录公共结构体**字段名**（与 `ENUM_RE` 记枚举成员整行同理）⇒ 改名会改 ABI
     条目。⇒ 改名方案**留待 0.2.0 走接口评审**。
     ⚠ 但 `_pad0` 的**头注必须同步改写**（说明它现在是 W 循环类型，缺省仍为 V）——
     **注释级改动 ABI 中性**，否则「填充字段」与「实际语义」不符 ⇒ 契约缺口。
  ② **目标②（单步 A-范数比 ≤ 0.2）**在**默认深层层级未达成**：实测 20² **0.7381 →
     0.3527**、40² 0.8545 → 0.6751、48² 0.8691 → 0.7117（**比基线改善 20%~50%**）⇒
     **判据不放宽、也不谎报达成**：登记为「**部分达成**」+ **分区可达性实测**
     （≤2 层 0.1458 · ν≥2 且 W 循环 0.1293 · ν=3 时 0.1014–0.1519 · 12² 0.1768）⇒
     另立后续项攻「默认深层层级」的两个已定位残余断点：**粗层插值退化为分片常数**
     （逐层实测 L0 插值 3.6–3.8 条/点 → **L1+ 仅 1.00**）与**强各向异性需按方向线聚合**。
  ③ **目标①的判据形式被证明「数学上不可实现」**：字面版「聚合上为常数」在双线性下
     **不成立**（`Range(Q) ⊄ Range(P)`，已证；实测 3.646e-01）⇒ **判据形式须改**为
     「**插值空间残差**」或「**理想 A-投影残差**」⇒ 这是**判据缺陷而非实现缺陷** ⇒
     落裁定并订正判据文档（组员已用「插值空间残差」形式实测：7.531e-16 → 5.375e-16，
     ≤4e-15，余量 7.4×，**未退化**）。
  ④ **根因与断点已定位**（组员实测，负责人采信）：断点在**粗空间**（非权重构造、
     非 oracle、非平滑器、非算子装配）—— 证据链：D2（一阶模态的粗校正 A-投影残差）
     **0.5798 → 0.1850（3.13×）**；聚合密度 **0.50 → 0.25** 且**全部 4 成员（2×2 箱）**；
     插值条目/点 **0 → 3.61**。⚠ 线索①（4 邻域 MIS ⇒ 棋盘格）**独立复现**：
     基线聚合密度**恒 0.500** ⇒ **已改用角感知（L∞ 距离）种子**。
  ⑤ **组员越权改 `docs/DEFECTS/evidence/README.md` +1 行索引** ⇒ **接受**
     （仓库规则要求「新增证据件必须登记索引」），但**记入纪律**：证据索引登记
     可由产出者连带做、**事后由负责人复核**。
  ⑥ **既有测试零回归**：每变体既有单测 **522 断言 0 失败** × 6 变体；ILU 族
     `unit_linalg_precond` **428 断言 0 失败**；ABI **2521 条一致**；lint / plancheck /
     gen_stub / deadopts 全 0 处；探针两次运行**逐字节相同**。
  ⑦ **基线复现**（组员用**同一份探针源码**编出「改造前(git HEAD)/后」两个二进制 ⇒
     协议逐字相同）：登记的 **0.85 = 一阶模态协议下的单步 A-范数比**（40² **0.8545**、
     48² **0.8691**，且**随网格变差**：12² 0.5688 → 48² 0.8691）；上一名组员记的
     0.5803 是**同一协议下 @20² 的「平滑误差」** ⇒ **两者不矛盾，是不同量**。
  ⑧ **遗留风险登记**：① 粗层插值需换稳健规则（共享邻居计数式能量极小化）；
     ② 强各向异性需按方向线聚合；③ 粗层直解阈值 512 使 k=48² 的精确性两侧都不成立
     （基线 1.483e-01 / 新版 3.955e-02，**非本轮引入**）。

**关联章节**：`src/Linalg/Precond/Precond.cpp`（AMG 段 + `_pad0` 语义）；
`docs/DEFECTS/evidence/amg_quality_baseline.md`；`include/XF/Linalg/Precond.h`；
裁定 27、裁定 28。
