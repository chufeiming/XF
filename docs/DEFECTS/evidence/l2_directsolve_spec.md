# L2 直解器（Krylov / 直接法）落地的契约调研与用例设计

> **性质**：契约调研 + 用例设计，**不含任何实现**。
> **作者**：XF 组员（Worker）｜**日期**：2026-10-20
> **所有权**：`docs/DEFECTS/evidence/l2_directsolve_spec.md`（新建，唯一）
> **只读范围**：`include/XF/Linalg/{Sparse,Precond,Oper,Backend,Ordering}.h`、`include/XF/Core/{Field,Status,Entity}.h`、
> `src/Linalg/Sparse/Csr.cpp`、`src/Linalg/Ordering/Ordering.cpp`、`src/Linalg/Precond/Precond.cpp`、
> `src/Linalg/Backend/Stub.cpp`、`src/Core/Service/Status.cpp`、`docs/BACKLOG/queue.json`、`docs/DEFECTS/README.md`、
> `txt/XF/04_线性代数与稀疏求解设计.md`、`txt/XF/20_风险登记册.md`、`txt/XF/21_架构决策记录.md`。
> ⚠ **在飞文件**：`src/Linalg/Eigen/Eigen.cpp`、`src/Linalg/Sparse/Csr.cpp`、`src/Linalg/Ordering/Ordering.cpp`、
> `src/Linalg/Precond/Precond.cpp` 正被其他组员改 ⇒ 本文引用它们时**一律写符号名，不写行号**。
> ⚠ 本次**未改任何** `src/**`、公共头、`tests/**`、`CMakeLists.txt`；未执行构建与 ctest（无实现可测）。

---

## 1. 摘要与结论

**一句话结论**：`Sparse.h` 的两条冻结入口**可以在不改任何公共头的前提下开始实现**（`Backend.h` 已把后端槽签名冻结成与
`XfMat_Solve`/`XfMat_Factorize` 逐字一致），但**有 7 条契约缺口必须先由负责人裁定**——其中 2 条是硬阻塞：
① **求解器没有任何通道能收到调用方的预条件器句柄**（`XfMat_Solve` 无参、`XfSolverOpts` 无字段、`XfBackendDesc` 无槽）；
② **预条件施加是场级接口，而 Krylov 的工作向量不是场**（`Core/Field.h` 明令 L2 不得自造场）。
⇒ **Krylov 路径缺的不是实现，是公共面**；**直接法路径的阻塞只有一个：奇阵该报哪个码**（契约矩阵里根本没写 `XF_LINALG_SINGULAR`）。

| # | 结论 | 依据 |
|---|---|---|
| C-1 | 直接法落地**不需要改任何公共头**：`Backend.h` 的 `XfBackendDesc::factorize`/`::solve` 槽签名与 `Sparse.h` 两个入口**逐字一致** | `include/XF/Linalg/Backend.h` 的 `XfBackendFactorizeFn`/`XfBackendSolveFn` typedef |
| C-2 | 推荐的落地形态是**"后端 + 分派器"**：`XfMat_Solve`/`XfMat_Factorize` 作分派器，内建直解后端经 `XfBackend_Register` 登记 | `Backend.h` 文件头「后端必须可被替换」+ `Sparse.h` 文件头第②条价值 |
| C-3 | **失败矩阵对不上**：冻结矩阵只承诺 `BAD_PARAM`/`NO_CONVERGE`/`OOM`，而 GATE-UNI 判据要求的 `XF_LINALG_SINGULAR` 在 `Sparse.h` 全文**从未出现** | `Sparse.h` 的 `XfMat_Solve`/`XfMat_Factorize` `@return` vs `Status.h` L2 段 1–11 |
| C-4 | **两处冻结头自相矛盾**：`Sparse.h` 文件头说在 `XfMat_Solve` 前做对称性抽样校验并报 `ILL_COND`；`Oper.h` 文件头明写"对称性校验做成可调用入口，**而非 `XfMat_Solve` 的隐式步骤**"且 `XfMat_CheckSymmetry` 已落地 | 两头盒式头对读 |
| C-5 | **任务简报中"depscan 的 D002/D003 口径"的前提有误**：D002/D003 是**目录扇出**阈值（软 12 / 硬 20），同层依赖由 **D001（依赖向上）** 管；L2→L2 不判红 | `tools/depscan.py` 的 `FANOUT_SOFT/FANOUT_HARD` 与 `D001` 分支 |
| C-6 | **`fillLimit` 与 `maxIter` 没有优先级问题**（任务点名项）：两者作用域由字段注释已划清（`fillLimit` 直解专用、`iterativeMax` 迭代法专用）⇒ **不是缺口** | `Sparse.h` 的 `XfSolverOpts` 字段注释 |
| C-7 | **"失败时 x 保持原值"已被契约覆盖**（任务点名项）⇒ 用例"出参不被写成成功值"**有契约依据，无需裁定** | `Sparse.h` `XfMat_Solve` 的 `@note`「求解失败绝不清零解向量」 |
| C-8 | 稠密 oracle **不必永远现写**：`DENSE-CONTRACT`（ready，owner=mavis）将新建 `include/XF/Linalg/Dense.h`（含稠密 LU/LDLT/QR）⇒ 落地后可得**第二重**交叉验证 | `docs/BACKLOG/queue.json` 的 `DENSE-CONTRACT` 条目 |
| C-9 | `XfSolveReport.factorNums`（int32）在 3D 直解下会溢出 ⇒ 直解落地后 `factorBytes` 是唯一可信的填充口径 | `Sparse.h` 的 `XfSolveReport.factorNums` 头注 + 04 篇 G-04-12 |
| C-10 | `XF_LINALG_ILL_COND` 实现上登记为 **FATAL**，而 04 篇 §12 写 SERIOUS ⇒ 用它表达"用户把对称性声明错了"会**丢弃整个 Analysis**，惩罚过重 | `src/Core/Service/Status.cpp` 的 `XfStatus_Severity` 逐码登记 + `Status.h` 头注 |

---

## 2. 冻结契约的精确解读

### 2.1 契约**承诺了什么**

逐条读 `include/XF/Linalg/Sparse.h` 的头注与 `@note`，可确认为"已承诺"的有：

| # | 承诺 | 出处 | 性质 |
|---|---|---|---|
| P-1 | 两遍装配是**唯一合法**的矩阵构造路径（`XfMat_CreatePattern` → `XfMat_Assemble`） | `Sparse.h` 文件头说明段 | 硬纪律 |
| P-2 | **对称性由调用方声明，本层只做抽样校验**（O(nnz)、1e-3 抽样比例），偏差超阈值报 `XF_LINALG_ILL_COND` | `Sparse.h` 文件头说明段 | 硬纪律（**归属有争议**，见 CS-08） |
| P-3 | 确定性：非零元顺序由装配顺序决定、排序算法无哈希序依赖 ⇒ **数值结果与线程数无关** | `Sparse.h` 文件头说明段 | 硬纪律 |
| P-4 | L2 **不认 FEM**：接口里只有行/列/值，只依赖 `XfField`（向量）与自己的矩阵格式 | `Sparse.h` 文件头说明段 | 硬纪律 |
| P-5 | `XfSolverOpts.kind` 选算法族（6 值枚举）；`iterativeMax` 对**直解法忽略**；`iterativeTol` 默认 1e-8 | `XfSolverOpts` 字段注释 | 弱承诺（**族名 ≠ 算法规范**，见 CS-01） |
| P-6 | `fillLimit` 单位 = **因子 L 的非零元数 nnz(L) 的绝对上限**（0 = 不限），与 `XfSolveReport.factorNums` 同口径 | `Sparse.h` 的 `fillLimit` 补写块（B13） | 已补写（G-04-11 已闭环） |
| P-7 | `memoryLimitBytes` 超限 ⇒ **降级到迭代法**，且 `report->fallback` 置 1，**调用方必须检查该位** | `XfSolverOpts.memoryLimitBytes` 注释 + `XfMat_Solve` 的 `@warning` | 强承诺（**与 Factorize 的 OOM 文本不一致**，见 CS-07） |
| P-8 | **`XfMat_Factorize` 内存超限返回 `XF_OOM` 且不静默降级**（由调用方决定） | `XfMat_Factorize` 的 `@return` | 强承诺 |
| P-9 | **求解失败绝不清零解向量**：`x` 保持调用方原值（"绝不返回部分正确结果"纪律） | `XfMat_Solve` 的 `@note` | 强承诺（**用例判据的依据**） |
| P-10 | 迭代未达容差 ⇒ `XF_LINALG_NO_CONVERGE`，**是可诊断的数值结果，不是崩溃** | `XfMat_Solve` 的 `@return` | 强承诺 |
| P-11 | `iterNums`：直解法为 1；`residNorm`：直解为 0；`factorNums`：**仅在填充未超 `fillLimit` 时有意义**（int32 溢出） | `XfSolveReport` 字段注释 | 强承诺（适用区间已写死） |
| P-12 | 线程纪律：单个矩阵 **ctx-confined**；不同矩阵可被不同线程并发求解 | `Sparse.h` 头注「线程」 | 硬纪律 |

**契约**没**承诺的关键项**（= 缺口的根源，逐条在 2.2 展开）：
收敛判据的**度量**（何种范数、相对还是绝对）、奇阵的**状态码**、填充超限的**后果**、
求解器与**预条件器**的关系、**值类型/长度错配**的处理、`x` 的**写入范围**、
`Solve` 能否复用先前 `Factorize` 的因子、**报告字段的写入时机**。

### 2.2 契约缺口清单（CS-01 … CS-14）

标注含义：**需裁定** = 必须由负责人裁定（涉及冻结头的承诺，改契约 = 新建头或追加，需走冻结流程）；
**文档级** = 只改头注文字、零 ABI 影响；**可由实现决定** = 实现可自定，但须登记。

| # | 缺口 | 现状（事实） | 后果 | 类别 |
|---|---|---|---|---|
| **CS-01** | **收敛判据的度量未定义** | `iterativeTol` 只给了一个数；`residRelative` 的注释是"相对残差 ‖b-ax‖/‖b‖"，但**从未说"以 residRelative ≤ iterativeTol 为收敛判据"**；范数类型（2-范数/无穷范数）未写 | 同一 opts 在不同实现下收敛点不同 ⇒ 迭代数不可比、跨实现对账无基准 | **需裁定** |
| **CS-02** | **奇阵的状态码未在冻结矩阵中** | `XF_LINALG_SINGULAR`（L2 段 #1）在 `Sparse.h` **全文从未出现**；而 GATE-UNI 的 `acceptCriteria` 明写"奇阵必须报 `XF_LINALG_SINGULAR`" | **GATE-UNI 的判据在当前冻结契约下无依据** ⇒ 判据与契约互斥 | **需裁定**（阻塞 GATE-UNI） |
| **CS-03** | **求解器没有任何通道能收到预条件器句柄** | `XfMat_Solve` 无 precond 形参；`XfSolverOpts` 无 precond 字段（ADR-04-9 明令"预条件器不进 `XfSolverOpts`"）；`XfBackendDesc` 无 precond 槽；而 `Precond.h` 写"调用方持有句柄并**在迭代器里施加**" ⇒ **该迭代器在公共面上不存在**（04 篇 §11.1 列了 `Iter.h` 草案，从未冻结） | 用户预条件器与用户 vtable 在 Krylov 路径上**完全无法到达求解器**；"预条件器开/关对照"用例**无 API 可写** | **需裁定**（阻塞 Krylov + 阻塞用例 C-07/C-08） |
| **CS-04** | **预条件施加是场级，而 L2 的 Krylov 需要裸工作缓冲** | `XfPrecond_Apply(pre, residual, out)` 的 residual/out 是 `XfField`；Krylov 的工作向量（r/z/p/q/s）是纯计算缓冲，**不是 L4 的场**；而 `Core/Field.h` 明令"`XfField_BindData` **只应由拥有层（L4）调用**，其它层调用它等于**伪造一个场**" | L2 要用公共预条件器 ⇒ 必须以场形式持有工作向量 ⇒ **与 `Core/Field.h` 的纪律直接冲突** | **需裁定**（阻塞 Krylov） |
| **CS-05** | **`fillLimit` 超限的后果未定义** | `Sparse.h` 未说超限是报 `XF_LINALG_FILL_EXCEED`、降级（`fallback=1`）、还是两者兼有；`Backend.h` 的 `XfFallbackPolicy.onFill` 默认 1（⇒ 降级） | 两种实现的行为对调用方完全不同（一个报错、一个给可用解） | **需裁定** |
| **CS-06** | **`fillLimit` 的判定口径未定义（两个口径并存）** | ① `XfOrder_EstimateFill` 给的是**标量模型估计**（`Ordering.h` 自述"不承诺"）；② `Csr.cpp` 的 `XfCsr_SymbolicAnalyze` 给出**符号分解后的精确 nnz(L)**（rev2 起是精确值）。`Sparse.h` 未说用哪个 | 用估计判定 ⇒ 误报超限（白白降级）；用精确值判定 ⇒ 需要先做符号分解（时间前置） | **需裁定** |
| **CS-07** | **降级路径在 `Solve` 与 `Factorize` 之间文本不一致** | `XfMat_Factorize` 写"内存超限返回 `XF_OOM`（**不静默降级**）"；`XfMat_Solve` 写"`memoryLimitBytes` 触发降级 ⇒ `fallback=1`" | 调用方无法确定"该在哪一步看到 OOM"；"降级"到底发生在哪一步未定义 | **需裁定** |
| **CS-08** | **对称性校验的归属：两个冻结头自相矛盾** | `Sparse.h` 文件头："本层在 `XfMat_Solve` 前做一次…并在偏差超阈值时报 `XF_LINALG_ILL_COND`"；`Oper.h` 文件头："对称性校验做成可调用入口，**而非 `XfMat_Solve` 的隐式步骤**"，且 `XfMat_CheckSymmetry` 已落地、`Oper.h` 的失败矩阵已列 `ILL_COND` | 实现方不知该实现哪一个；若两处都做 ⇒ 每次求解多一次 O(nnz) 抽样（可忽略）但语义重复 | **需裁定**（**文档级**，零 ABI） |
| **CS-09** | **`XF_LINALG_ILL_COND` 严重级过重 + 文档漂移** | `src/Core/Service/Status.cpp` 的 `XfStatus_Severity` 把 `XF_LINALG_ILL_COND` 登记为 **FATAL**（"内核状态不可信，须丢弃 Analysis 重建"），`Status.h` 头注同；但 04 篇 §12 写 SERIOUS | 用它表达"用户把非对称阵声明成了对称"这种**输入错误**，代价是丢弃整个 Analysis ⇒ 惩罚与错误级别不匹配；且 04 篇已与实现漂移（R-028） | **需裁定**（**文档级** + 严重级归属） |
| **CS-10** | **值类型/长度错配与 `XF_STALE_HANDLE` 不在矩阵中** | `Sparse.h` 的矩阵只有 `BAD_PARAM`；但 ADR-0025 的 `XfField_View`/`ViewMut` 规定"场**未绑定**数据段 ⇒ `XF_STALE_HANDLE`"⇒ `XfMat_Solve` 取 rhs/x 时**必然**会撞上这个码，而 `Sparse.h` 没列它；另 `rhs`/`x` 的 `valueKind` 与矩阵 `valueKind` 不一致（F64 矩阵 + F32 场）时怎么办，未定义 | 实现只能自选 ⇒ 调用方按头写不出正确错误处理 | **需裁定** |
| **CS-11** | **`x` 的写入范围未声明** | `XfMat_Solve` 的 `x` 是 `@param[out]` ⇒ 实现必然写满 x 的**全部分量**；而 `Core/Field.h`/`ADR-0026` 只授权"调用方**只**写自己负责的行区间，halo 重叠区只能经 `XfField_HaloExchange` 更新" | 调用方按 ADR-0026 只授权部分行 ⇒ 读到**半解**且不报错 ⇒ 极难定位 | **需裁定**（**文档级**，零 ABI） |
| **CS-12** | **`Solve` 能否复用先前 `Factorize` 的因子；`iterNums` 在复用时的含义** | `XfMat_Factorize` 的 `@note` 说"后续每增量 `Assemble` 后**直接 Factorize**（符号分解已缓存，只做数值分解）"；但 `XfMat_Solve` 的 `@note` **未说**它会用上一步的因子；`iterNums` 对直解恒为 1 | 04 篇 §10.1 的时序是 Factorize→Solve（复用因子），但冻结头没写 ⇒ "因子缓存"这一隐含状态无契约 | 可由实现决定（须登记） |
| **CS-13** | **报告字段的写入时机与 `status` 的冗余关系未定义** | `XfSolveReport.status` 的注释是"复用的 `XfStatus` 值"，但没说它是否恒等于函数返回值、失败时是否写 report（`00 篇 §1.3` 的总纪律是"失败不写出参"）；`iterNums`/`residNorm` 在**降级后**指哪一段也没说 | 失败时 `report` 里的旧值可能被误读成"本次结果" | 可由实现决定（须登记；建议：成功时 `status`==返回值；失败时 report 不写） |
| **CS-14** | **`x` 的输入语义（能否作迭代初值）未声明** | `x` 是 `@param[out]`；而 04 篇 §10.1 的时序（`Zero`→`Assemble`→`Factorize`→`Solve`）暗示每次都是从零开始。Krylov 的 warm start 是非线性迭代的关键杠杆，但契约没说实现**可以读** x | 实现若读 x（warm start）而调用方以为 x 是纯输出 ⇒ 读到上一次的陈旧解 | **需裁定**（建议：x 只作输出，迭代初值恒零；warm start 另辟机制） |

### 2.3 契约**没承诺但调用方会依赖**、且**可由实现决定**的（6 条）

| # | 事项 | 建议取值 | 依据 |
|---|---|---|---|
| I-1 | 迭代法不收敛时**是否返回已收敛的近似解** | **不返回**（`x` 保持原值）—— 契约已明确（P-9），此处仅作重申 | `XfMat_Solve` 的 `@note` |
| I-2 | 失败时**是否写出部分结果** | **不写**（含 `report`） | `00 篇 §1.3` 总纪律 + P-9 |
| I-3 | `reuseSymbolic` 的**粒度**（只复用符号、还是连数值一起复用） | 复用符号（位置集合/消元树），数值每增量重算 | `XfPrecond_Refactor` 的 `@note` 同款约定可作类比 |
| I-4 | `fillLimit` 与 `iterativeMax` 的**优先级** | **无优先级问题**：作用域由字段注释划清（直解 vs 迭代） | `XfSolverOpts` 字段注释（**任务点名项，结论：不是缺口**） |
| I-5 | 同一矩阵**多次 `Solve`** 是否复用因子 | 复用（因子缓存挂在矩阵上，ctx-confined） | 04 篇 §10.1 时序 |
| I-6 | 奇异判定阈值（"近零主元"的量化） | 由 `03 篇` 的主元阈值容差定（**不在本层自定**） | 04 篇 §16「L2 → L1：容差（主元阈值）」 |

### 2.4 失败矩阵一致性检查（⚠ 本项目的反复出问题点）

**检查方法**：`Sparse.h` 的两个 `@return` + 文件头承诺，逐条比对 `include/XF/Core/Status.h` 的 **L2 段实际编号（1–11，全部存在、全部已定义）**。

| `Sparse.h` 承诺的码 | `Status.h` L2 段实际编号 | 对得上？ |
|---|---|---|
| `XF_BAD_PARAM` | Core 段 #1 | ✅ |
| `XF_LINALG_NO_CONVERGE` | L2 **#2** | ✅ |
| `XF_OOM`（仅 `Factorize`） | Core 段 #2 | ✅ |
| `XF_LINALG_ILL_COND`（仅文件头，不在 `@return` 矩阵） | L2 **#3** | ⚠ 编号对得上，但**严重级 FATAL 与用法不匹配**（CS-09），且**归属与 `Oper.h` 冲突**（CS-08） |

**对不上的一侧**（`Status.h` 里有、`Sparse.h` 的矩阵里没有）：

| 码 | L2 段编号 | 谁在用它 | `Sparse.h` 为何缺它 |
|---|---|---|---|
| **`XF_LINALG_SINGULAR`** | **#1** | `Backend.h` 的 `XfFallbackReason.XF_FALLBACK_SINGULAR`、`XfFallbackPolicy.onSingular`；GATE-UNI 判据 | **缺口 CS-02**：奇阵是直解的**第一号**失败态，冻结矩阵里竟没有 |
| `XF_LINALG_FILL_EXCEED` | #6 | `Ordering.h`（`XfOrder_Create` 预估超 `XfOrderingOpts.fillLimit` 时） | 缺口 CS-05/CS-06：`XfSolverOpts.fillLimit` 超限的后果未定义 |
| `XF_LINALG_NO_BACKEND` | #8 | `Backend.h` 的 `XfBackend_Select` | 若 `XfMat_Solve` 走后端分派，"没有可用直解后端"必须有个码可报（Sparse.h 无） |
| `XF_LINALG_BACKEND_CAP` | #9 | `Backend.h`（能力不匹配） | 同上 |
| `XF_LINALG_SHAPE` | #4 | `Oper.h`（向量长度/块数/行区间与阶数不符） | 长度错配在 `Sparse.h` 里只能落到 `BAD_PARAM`（可接受，但**未明说**） |
| `XF_LINALG_ILL_COND` | #3 | `Oper.h` 的 `XfMat_CheckSymmetry` | 与 `Sparse.h` 文件头**重复承诺**（CS-08） |
| `XF_OVERFLOW` | Core #6 | 04 篇 §12 列为 L2 用码（数值溢出/非有限值） | `Sparse.h` 未列；`Precond.h` 的矩阵列了 ⇒ L2 内部口径不一致 |

**另一处一致性问题（低优先，观察项）**：L2 段有 **6 个码被双定义**——`Status.h` 与各模块头各写一次
（`SHAPE`: `Status.h`/`Oper.h`；`ORDER_REJECT`+`FILL_EXCEED`: `Status.h`/`Ordering.h`；
`PRECOND_APPLIC`: `Status.h`/`Precond.h`；`NO_BACKEND`+`BACKEND_CAP`: `Status.h`/`Backend.h`；
`EIGEN_REALITY`+`EIGEN_BASIS`: `Status.h`/`Eigen.h`）。两处**替换列表相同** ⇒ C++ 合法（同名同替换的重定义无诊断），
实测 `plancheck` **不报**（P005 只查头↔实现镜像，2026-10-20 实跑：140 文件 / 1 处发现，且那 1 处是 `Eigen.cpp` 盒式头缺字段，属在飞）。
⇒ 风险是**语义漂移**而非编译失败：两处注释已不一致（如 `SHAPE`：`Status.h` 写"矩阵形状/行归属不满足调用方前提"，
`Oper.h` 写"向量长度/块数/行区间与矩阵阶数不符"）⇒ 建议**收敛到 `Status.h` 单一事实源**（本次**未改**，登记待裁）。

**结论（给负责人）**：`Sparse.h` 的失败矩阵**对不上** `Status.h` 的 L2 段——缺 5 个码（`SINGULAR`、`FILL_EXCEED`、
`NO_BACKEND`、`BACKEND_CAP`、`OVERFLOW`），多 1 处重复承诺（`ILL_COND`），且 `FACTORIZE` 与 `SOLVE` 两个入口的
内存/降级语义互相不一致。**建议的最小动作**：在 `Sparse.h` 的失败矩阵块（追加式，不改既有行）补齐
`SINGULAR`/`FILL_EXCEED`/`NO_BACKEND`/`OVERFLOW` 四行，并把 `ILL_COND` 的归属写清（依 CS-08 裁定结果）。

---

## 3. 实现路径的候选方案与对比

### 3.1 方案 A：直接法（稀疏 LU / LDLᵀ）

- **契约是否需要改**：**不需要**。`Sparse.h` 已有 `XF_DIRECT_LU`/`XF_DIRECT_LDLT` 两个枚举 + `XfMat_Factorize`/`XfMat_Solve` 两个入口；
  `Backend.h` 的 `XfBackendDesc::factorize`/`::solve` 槽签名与它们**逐字一致** ⇒ 直解器可作为**一个内建后端**登记，
  `XfMat_Solve` 变成分派器。**改契约 = 新建头**这条规则在本方案下**不触发**。
- **数据流（谁装填 A、谁提供 b/x）**：
  - A 的数值：调用方经 `XfMat_Data`（可写零拷贝视图）批量填值，或逐域 `XfMat_Assemble`；
    求解器侧经 **L2 内部接缝**（`XfCsr_ValueView` 一类，`src/Linalg/LinalgInternal.h`）取裸缓冲。
  - b/x：调用方提供 `XfField`；求解器侧 b 走 `XfField_View`（**只读/检查通道**）、x 走 `XfField_ViewMut`（**可写/计算通道**）——ADR-0026 纪律。
  - 符号/数值分解的因子缓冲：挂在**矩阵**上（ctx-confined），⇒ 与线程数无关（P-3）。
- **代价**：
  1. **填充量风险（主因）**：L2 现有的 AMD 是**显式最小度 + 稠密行封顶近似**，**不含** aggressive absorption 与
     variable/element 稠密行加权 ⇒ 同构型图的填充分组**比完整 AMD 略差**（`Ordering.cpp` 盒式头诚实边界 ①）⇒ 因子量偏大。
  2. **无稠密层**：04 篇 §3.2 的多 frontal 超节点要稠密微核（BLAS-3 面板）⇒ L2 现在**没有稠密线代**
     （`DENSE-CONTRACT` 尚未冻结）⇒ 第一版直解只能做**逐列稀疏 LU/LDLᵀ**（up-looking/left-looking 的简化形）。
     ⇒ 依据 `Ordering.cpp` 盒式头诚实边界 ③ 的同款论断："排序只影响**填充与时间**，不影响解的**正确性**"⇒
     **建议：第一版先拿正确性（稀疏列式），性能（多 frontal 超节点）另起批次。**
  3. **排序接入点是登记在册的缺口**（04 篇 G-04-1，`XfMatDesc` 无排序字段、无 `XfMat_Sort`）⇒ 现可行路径是
     `XfMat_CreatePattern` → `XfOrder_Create` → **`XfOrder_Apply(order, mat)`**（重排行列顺序、模式与数值不变）
     → `XfMat_Assemble` ⇒ **不必等 G-04-1 就能排序**，但"排序接入点"仍是未决项，直接决定因子量。
  4. **`Backend.h` 的 9 个入口目前全是桩**（`src/Linalg/Backend/Stub.cpp`，恒 `XF_NOT_IMPLEMENTED`）⇒
     走"后端"路线有**前置批次**。
- **风险**：奇异检出时机（`XF_DIRECT_LDLT` 注释明写"无 pivot" ⇒ 遇零/负对角必须能报出 CS-02 待裁定的码）；
  内存峰值不可预测（20 篇 R-016）；因子量爆炸（R-014）。
- **与 ADR-0025/0026 相容性**：✅ 相容（x 走可写计算通道、b 走只读检查通道）。

### 3.2 方案 B：Krylov（PCG / GMRES / BiCGStab）

- **契约是否需要改**：**需要**（比 A 多一步）。`Sparse.h` 侧**不改**（`XF_ITER_PCG` 枚举已在），
  但要满足"调用方持有预条件器句柄"这条 `Precond.h` 的明文承诺，**必须新增公共面** ⇒ 按 ADR-0016 ⇒ **新建头**。
- **数据流**：A 的取值同 A；b/x 同 A；**残差与工作向量**是新增的第三类数据（见下）。
- **代价（两条硬阻塞，均为契约缺口）**：
  - **CS-03**：预条件器句柄**到不了**求解器（`XfMat_Solve` 无参、`XfSolverOpts` 无字段、`XfBackendDesc` 无槽）。
    ⇒ 04 篇 §11.1 早已列出 `Linalg/Iter.h`（Krylov 迭代器）但**从未冻结** ⇒ **契约里存在一个"在迭代器里施加"却没有迭代器**。
  - **CS-04**：`XfPrecond_Apply` 是**场级**接口，而 Krylov 的工作向量（r/z/p/q/s）**不是场**；
    L2 要以场形式持有它们 ⇒ 只能调 `XfField_BindData` **自造场** ⇒ `Core/Field.h` 明令禁止（"其它层调用它等于伪造一个场"）。
    ⇒ **唯一守纪律的出路是新增裸缓冲级的施加入口**（见 §4.3）。
  - ⇒ 结论：**方案 B 不是"实现难度大"，是"公共面缺失"**。先做 B 会卡在两个契约裁定上。
- **风险**：AMG 收敛性不足（R-003）；病态矩阵迭代停滞（R-004）；收敛判据的度量未定义（CS-01）会让迭代数不可比。
- **与 ADR-0025/0026 相容性**：✅ 相容（b/x 通道同 A），但**工作缓冲**部分与 ADR-0026 的"分区独占写"无关
  （工作向量是纯计算缓冲，不是 L4 的场）——这恰恰说明它**不该**用场来承载。

### 3.3 方案 C：直接法 + Krylov 双轨

- **契约是否需要改**：**不需要**（`XfSolverOpts.kind` 已是分流开关；`Backend.h` 的 `XfBackend_Select` 是已冻结的**纯函数**决策树：
  显式动力学→BiCGStab；阶数<10⁵→直解；对称→`XF_DIRECT_LDLT`；因子超内存→迭代并置 `fallbackRisk=1`；阶数>10⁷→迭代）。
  ⇒ **分流逻辑本身已有契约**，双轨不是新增能力，而是**把已有契约填上**。
- **数据流**：`XfMat_Solve` → 查后端登记表 → 按 `opts->kind`/决策树选后端 → 调后端槽 → 写 `report`。
- **代价**：Backend.h 的 9 个桩要先落地（前置批次）；两条路径的失败语义要统一（直解 `SINGULAR` vs 迭代 `NO_CONVERGE`）；
  降级路径要贯穿（`XfBackend_NoteFallback` + `report->fallback` + `XfBackend_AskFallback` 回查）。
- **风险**：后端能力表自述不实（`Backend.h` 明写"本入口只校验存在性，不校验该组合的合理性"）⇒ 能力表写错 ⇒ 选型错 ⇒ 静默慢/错；
  降级原因与处置动作的对应必须严格遵守（内存⇒换迭代；填充⇒换排序；奇异⇒**查约束、不要降级**）。

### 3.4 对比表

| 维度 | A 直接法 | B Krylov | C 双轨 |
|---|---|---|---|
| 需改公共头 | ❌ 不需要 | ✅ **需要**（新头 `Iter.h` 类） | ❌ 不需要 |
| 契约缺口阻塞 | CS-02（奇阵码） | **CS-03 + CS-04**（两条硬阻塞） | CS-02（+ B 的两条） |
| 前置依赖 | `Backend.h` 落地（若走后端形态） | 同 A + 预条件裸缓冲入口 | 同 A |
| 填充量风险 | **高**（AMD 诚实边界 ① + 无稠密层） | 低（O(nnz) 级内存） | 高（同 A） |
| 内存画像 | 因子 O(nnz(L))，3D 可达 TB 级 | O(nnz + 若干工作向量) | 同 A |
| 立即可支撑 GATE-UNI 对账？ | ✅（奇阵判据待 CS-02 裁定） | ⚠（预条件对照判据待 CS-03/CS-04） | ✅（先上 A） |
| 兑现 Sparse.h"可换后端"纪律 | ✅（以基类后端形态） | ✅ | ✅✅ |

### 3.5 推荐与反向风险

**推荐：方案 C 的骨架，先落 A（以"内建后端 + 分派器"形态）**，Krylov 作为同一骨架下的第二个后端，在 CS-03/CS-04 裁定后接入。

**依据**：
1. 唯一**零公共头改动**的路径（`Backend.h` 的槽签名与 `Sparse.h` 逐字一致）⇒ 不触碰"冻结头只增不改"的红线；
2. 兑现 `Sparse.h` 文件头第②条价值（"求解器可被独立基准与替换，未来可换后端而不动上层"）与 `Backend.h` 的立头理由；
3. `XfBackend_Select` + `XfFallbackPolicy` + `fallback` 位 + `AskFallback` 回查**整套机制已冻结**，不必新造；
4. 先上 A 可让 **GATE-UNI 的对账判据**（稀疏直解 vs 稠密直解、奇阵报 SINGULAR）尽早有证据；
5. Krylov 的两条硬阻塞（CS-03/CS-04）**不因先做 A 而恶化**，但**必须先裁定**才能动 B。

**反向风险（必须写进台账）**：
- **R-1 填充量**：AMD 的诚实边界 ① 使因子量偏大 ⇒ 频繁触发 `fillLimit` 降级 ⇒ `fallback` 位成噪声。
  **缓解**：第一版即接 `XfOrder_Apply` + `XfOrder_AskStats` 的 `nnzFactorEst` 做事前判定，并在 `report->factorBytes` 上做事后归因
  （**注意** `factorNums` 是 int32，3D 会溢出 ⇒ 以 `factorBytes` 为准，C-9）。
- **R-2 无稠密层**：第一版直解只能是稀疏列式 LU/LDLᵀ ⇒ 性能远低于 04 篇 §6.2 的超节点目标 ⇒
  **必须如实登记为"性能未达标"**，不得用"功能已实现"掩盖（04 篇 §13「实测栏一律 TBD，不编造」）。
- **R-3 前置批次被低估**：`Backend.h` 的 9 个入口全是桩 ⇒ "后端 + 分派器"的前置比"直接写一个求解器"大。
  **缓解**：分派器与后端可**分两步**——先在 `XfMat_Solve` 内实现（直连），后端登记表落地后再切（**但要避免两套路径并存**，见 R-4）。
- **R-4 双路径风险**：直连实现 + 后端分派若同时存在 ⇒ 行为漂移且难定位。**缓解**：只保留一条路径，后端形态**一次成型**；
  若必须分两步，则第一步就把求解内核做成**可被后端槽直接调用的独立函数**（`factorize`/`solve` 两个槽形），第二步只换调用方式。
- **R-5 奇异语义**：CS-02 未裁定前就实现奇异路径 ⇒ 可能先写成 `XF_BAD_PARAM` 或 `XF_OVERFLOW` ⇒ 与 GATE-UNI 判据冲突。
  **缓解**：先裁定再写；或先写"可识别的奇异"但**暂不提交**该路径。

---

## 4. 与 `Precond.h` / `Backend.h` 的接线方案

### 4.1 同层依赖怎么写（⚠ depscan 口径的事实修正）

**任务简报的前提有误，此处按实际工具口径纠正**：

| 规则 | **实际含义**（`tools/depscan.py`） | 对本任务的意义 |
|---|---|---|
| **D001** | **依赖向上**：include 的层号 > 本文件层号 ⇒ 判红 | 同层（L2→L2）**不判红** ⇒ `Sparse.h` 与 `Precond.h`/`Oper.h`/`Backend.h` 互相 include 不会被 D001 拦，但会形成**头文件环** |
| **D002** | **目录扇出硬阈**：`> 20` 个 `.h/.cpp` ⇒ 判红 | 与"同层依赖"无关 |
| **D003** | **目录扇出软阈**：`> 12` ⇒ 告警 | 同上 |
| D004 | include/src 镜像（公共头须有实现或桩） | 新建公共头须有实现或桩 |

**实测**：`src/Linalg` 各子目录文件数为 1–2（`Backend` 1、`Eigen` 2、`Oper` 2、`Ordering` 1、`Precond` 1、`Sparse` 2），
**远低于软阈 12** ⇒ 新建 `src/Linalg/Solve/`（或 `Direct/` + `Iter/`）**不会**触发 D002/D003。

**但"同层可 include" ≠ "应当 include"** —— XF 的既有范式是**层内模块间走私有接缝**：
`Precond.cpp` 的盒式头明写"ILU 族必须有 A 的行结构，而 `Sparse.h` 公共面**没有**模式取数入口；L2 内部惯例是
`XfCsr_PatternView` / `XfCsr_ValueView`"（G9-SEAM 正把这些接缝收敛到私有头 `src/Linalg/LinalgInternal.h`）。

**⇒ 接线纪律（本任务的落地口径）**：
1. **公共头方向**：`Sparse.h` 是 L2 公共面的**上游**（`Precond.h`/`Oper.h`/`Backend.h` 都 include 它）
   ⇒ **`Sparse.h` 不得 include 它们**（成环；且类型可见性会依赖包含顺序——先含 `Precond.h` 时 `Sparse.h` 看不到 `XfPrecond` 类型）。
   **推论**：任何"求解器接受预条件器"的新入口**必须放在新头**（该新头 include `Sparse.h` + `Precond.h`）——这是唯一干净、可编译的形态。
2. **实现层方向**：新建 `src/Linalg/<新模块>/`，公共面由 `Sparse.h` 的两个既有入口承接；
   模块间数值互调走 `LinalgInternal.h` 的**内部缝**（与 `Precond.cpp` 同款），**不**走公共面 `Oper.h`/`Precond.h` 的入口
   （避免同一能力两条路径 ⇒ R-4）。
3. **层间方向**：只 include `XF/Core/*`（`Core/Field.h` 的两条通道、`Core/Mem.h`、`Core/Status.h`）与 `XF/Math/Value.h`；
   **禁** include `XF/Field/*`（那会取到 L4 的 `XfField_Data` ⇒ 依赖向上，D001 判红）。

### 4.2 预条件器句柄如何到达求解器（CS-03 的落法）

**现状三条路都不通**：
- `XfMat_Solve` 是**已冻结**签名（ABI 快照 `docs/ABI/XF_0.2.0-abi.txt` 已含该行）⇒ 改它 = **破坏性 ABI 变更** ❌；
- `XfSolverOpts` 无预条件字段（ADR-04-9 明令"预条件器不进 `XfSolverOpts`"，理由是两族内存画像差 100 倍）❌；
- `XfBackendDesc` 无预条件槽（其槽集合已冻结）❌。

**⇒ 唯一与既有 ADR 相容的形态：新建公共头承载"迭代器"**，形状与 04 篇 §11.1 预留的 `Linalg/Iter.h` 一致：

```c
/* include/XF/Linalg/Iter.h（草案，未冻结 —— 需负责人裁定） */
typedef struct XfIterOpts { int32_t structSize; XfSolverKind kind;
                             int32_t maxIter; double tol; int32_t _pad; } XfIterOpts;
XfStatus XfIter_Solve(XfMat mat, XfField rhs, XfField x,
                      const XfIterOpts* opts, XfPrecond* pre /*可为 NULL ⇒ 不预条件*/,
                      XfSolveReport* report);
```
- `pre == NULL` ⇒ 不预条件 ⇒ **"预条件器开/关对照"用例有了 API**（用例 C-07）；
- 该头 include `Sparse.h` + `Precond.h`（**单向**）⇒ 无环；
- `XfMat_Solve` 保持冻结签名；Krylov 能力既可由 `XfIter_Solve` 独立提供，也可由 `XfMat_Solve` 在 `kind` 为迭代族时**转发**（转发不破坏签名）。

### 4.3 裸工作缓冲 vs 场级施加（CS-04 的落法）

**冲突**：`XfPrecond_Apply(pre, residual, out)` 的 residual/out 是 `XfField`；Krylov 的工作向量是纯计算缓冲。
L2 要以场承载它们 ⇒ 只能调 `XfField_BindData` 自造场 ⇒ `Core/Field.h` 明令禁止（"其它层调用它等于伪造一个场"）。

**⇒ 三条落法**：

| 落法 | 做法 | 代价 | 评价 |
|---|---|---|---|
| **(a) 追加裸缓冲施加** | 在 `Precond.h` 的 `XfPrecondVtable` **末尾追加** `applyRaw` 槽 + `version++`；并追加 `XfPrecond_ApplyRaw(pre, const double* r, double* z, int64_t n)` | 改**冻结头**（但走的是 `Precond.h` 头注明写的"**末尾只追加**"合法路径，与 `Sparse.h` rev3 追加 `rowOwner` 同形）⇒ 需 ABI 快照更新 | **推荐**：机制已在契约内预留；用户 vtable 旧版本（无 `applyRaw`）自动按"槽可空"降级 |
| (b) 新建头定义 **vtable v2** | 新头定义 `XfPrecondVtable2`（含裸缓冲槽） | 新头 + 双 vtable 体系 | 可行但制造"两个 vtable"的长期负担 |
| (c) L2 内建 ILU0，**不用**公共预条件器 | Krylov 内部自带 ILU0 | 用户预条件器与 vtable 在迭代路径上**完全失效** | ❌ 与 `Precond.h` 的立头理由（"用户预条件器走 vtable"）直接冲突 |

**⇒ 建议 (a)**，并注意三个连带项：① vtable `version` 必须校验（`PRECOND-INT` 判据④已要求）⇒ 旧用户 vtable 因版本不符被拒，**兼容性代价已知**；
② 用户 vtable 的 `apply`（场级）与 `applyRaw`（裸缓冲）**语义须一致**（`z = M⁻¹ r`），否则用户实现两套行为 ⇒ 需在头注写死；
③ 内建族（NONE/JACOBI/ILU0/ILUK/ILUT/IC）的裸缓冲版由内核提供 ⇒ `Precond.cpp` 内部把场级 Apply 转成裸缓冲版（或反之），**单一实现源**。

### 4.4 vtable 通道在直解/迭代路径上的可用性

| 路径 | vtable 能否用 | 依据 |
|---|---|---|
| **直解（`XF_DIRECT_LU`/`LDLT`）** | **不能，且不需要** | 直解分解**不施加预条件器**；`XfPrecondVtable` 是"预条件器能力表"，与直接法无关。用户想替换的是**求解后端** ⇒ 那是 `Backend.h` 的 `XfBackendDesc`/`XfBackendPlugin`（槽签名已冻结、`abiVersion` 对账已定义），**不是** `Precond` vtable |
| **迭代（`XF_ITER_*`）** | **能，但当前断在两处** | ① 句柄到不了求解器（CS-03）；② 施加是场级、工作向量不是场（CS-04）⇒ 修掉这两处后，`XfPrecond_RegisterVtable` 注册的用户预条件器即可在迭代路径生效 |

**补充事实**：`Backend.h` 的插件式后端通道（`XfBackend_LoadPlugin` + `abiVersion` 对账 + "同族重复注册拒不覆盖"）
是 XF 兑现"MUMPS/PaStiX 兼容"承诺的**唯一**机制 ⇒ **直解路径的扩展点是后端，不是预条件器 vtable**。
这纠正了一个容易混淆的直觉：**"用户可换直解器"与"用户可换预条件器"是两条独立通道**。

### 4.5 与 ADR-0025 / ADR-0026 的通道纪律相容性

| ADR-0026 通道 | 本任务的用法 | 结论 |
|---|---|---|
| 检查通道 `XfField_View`（只读） | `rhs`（b）只读 | ✅ 相容 |
| 计算通道 `XfField_ViewMut`（可写） | `x`（解）写入 | ✅ 相容，但**须补 CS-11 的文档声明**（"本入口写满 x 的全部分量"）⇒ 否则调用方按 ADR-0026 只授权部分行 ⇒ 读到半解 |
| 生命周期 | 视图随场销毁失效 ⇒ 求解器**不得缓存**视图指针跨调用持有（只能在本次调用内用） | ✅ 需在实现纪律里写明 |
| "分区独占写" | 单矩阵全局求解 ⇒ x 的全部分量都是本矩阵的行 ⇒ 不冲突；**域分解/子域求解**时才会重叠写 halo 行 ⇒ 需上层保证或改用 04 篇 §10.3 的"上层按域复制矩阵" | ⚠ 登记为域分解路径的约束（非本批次阻断） |
| ADR-0025 的 `XF_STALE_HANDLE` | 场未绑定数据段 ⇒ `XfMat_Solve` 必然撞上 ⇒ **不在 `Sparse.h` 的矩阵里** | ⚠ 缺口 **CS-10** |

---

## 5. 用例设计

### 5.1 独立 oracle（判据可信度的地基）

**主 oracle = 测试内现写的稠密朴素解**（**不依赖 XF 的任何代码**）：

- SPD 问题 ⇒ 现写**朴素 Cholesky**（不下三角消元、无 pivot 的标准三循环，稠密 `n×n` 行主序）；
  为避免"实现与 oracle 同源"，**不**复用 XF 的 `XfCsr_SymbolicAnalyze` / `XfOrder_EstimateFill` / `XfMat_SpMV` 任何一环；
- 非对称问题 ⇒ 现写**带部分选主元的稠密高斯消元**（列主元，行交换）；
- 残差校验用的 A·x ⇒ **测试内现写一份独立的 CSR SpMV**（按列索引升序累加），**不用**被测的 `XfMat_SpMV`（否则是"自己给自己作证"，DEFECTS README 经验 2）。

**第二重 oracle（交叉验证，非主判据）**：`DENSE-CONTRACT` 落地后的 `include/XF/Linalg/Dense.h`（稠密 LU/LDLT/QR）。
⚠ 独立性弱于测试内现写（同一仓、同一作者族）⇒ 只作**交叉验证**，不作唯一判据。

**⚠ 数据退化防线（DEFECTS README 经验 5）**：任何 SPD 测试矩阵，**先用独立手段**（测试内的 Jacobi 特征值迭代或
显式特征多项式）算出 `cond₂`，并**先断言 `cond₂ < 1e3`** ⇒ 再断言解的相对误差 < 1e-10。
理由：稠密 Cholesky 的误差量级 ~ `κ·n·ε`，`n=200` 时 `κ=1e3` ⇒ `≈ 4.4e-11` ⇒ 1e-10 的门限**只有在 κ 受限时才可达**；
若不显式约束 κ，就是"数据退化 ⇒ 断言永不可能成立/恒成立"。

### 5.2 判据表（13 条，逐条带**容差来源**）

| # | 判据 | 断言 | 容差/阈值来源 | 契约依据 |
|---|---|---|---|---|
| **C-01** | SPD 对账（直解 vs 稠密 Cholesky） | `max|x_sparse − x_dense| / max|x_dense| < 1e-10`，且 `cond₂(A) < 1e3` **先断言** | 1e-10 = **GATE-UNI `acceptCriteria` 原文**；cond₂ 上限 = 由 `κ·n·ε ≤ 1e-10` 反推（`n ≤ 200` ⇒ `κ ≤ 1e3`），**来源=误差传播分析** | P-9 |
| **C-02** | 非对称对账（LU vs 稠密部分选主元） | 同上，相对误差 < 1e-10 | 同上 | P-9 |
| **C-03** | 残差后验 | `‖b − A·x‖₂ / ‖b‖₂ < 1e-10`（A·x 用**测试内现写**的 CSR SpMV） | 同上；范数取 2-范数（`XfSolveReport.residNorm` 的口径） | P-11 |
| **C-04** | **奇阵报 `XF_LINALG_SINGULAR` 而非错解** | 返回值 == `XF_LINALG_SINGULAR`；**且** `x` 仍为调用方哨兵值（未被改写）；**且** `report` 未被写成成功值 | 无容差（离散）；哨兵值 = `x` 预填 `NaN` 之外的可识别常量（如 `-1.0e30`） | **CS-02 待裁定**（GATE-UNI 原判据） |
| **C-05** | **不收敛路径** | `iterativeMax = 1`（SPD 病态或良态均可）⇒ 返回 `XF_LINALG_NO_CONVERGE`；**且** `x` 保持调用方原值；**且** `report` 不含"成功值" | 无容差；**不得**用"残差很小"作为不收敛的判据（要的是**码**，不是精度） | P-9 + P-10（**契约已明确，无需裁定**） |
| **C-06** | **失败不写出参** | `opts->structSize` 故意写错 ⇒ 返回 `XF_BAD_PARAM`；`x` 与 `report` **均未被改写** | 离散 | `00 篇 §1.3` |
| **C-07** | **预条件对照（相对判据）** | 同一 SPD 问题：不预条件的迭代数 **>** 预条件（ILU0）的迭代数（**相对**比较，不断言绝对迭代数） | **无绝对容差**；判据为**严格不等式**；相对判据的来源 = GATE-UNI/04 篇 §6.5「AMG/ILU 显著降低迭代数」 | **CS-03/CS-04 待裁定**（API 存在才可写） |
| **C-08** | **预条件开/关的解一致** | 两种设置下 `max|Δx| / max|x| < 1e-10` | 1e-10 同 C-01（同一 SPD、同一 tol ⇒ 收敛解应一致） | P-9 |
| **C-09** | **确定性（逐位）** | 同一输入连续两次 `Solve` ⇒ `x` 的字节**逐位相同**（`memcmp`）；`report.factorBytes` 相同 | **逐位**，无容差；前提 = **同机、同编译器、同编译旗串**（`04 篇 §13.1` 的 `-ffp-contract=off -fno-fast-math`）⇒ 依据 **R-034 已接受**（跨机只做容差不做逐位） | P-3 |
| **C-10** | **降级位** | `memoryLimitBytes` 设成极小 ⇒ `report->fallback == 1`；且（若走 Backend 路径）`XfBackend_AskFallback` 能回查原因 | 离散；**判据只认 `fallback` 位与可回查性**，不断言降级后的具体算法 | P-7 + `Backend.h` 的 `XfFallbackPolicy` |
| **C-11** | **奇异不降级** | 奇阵 ⇒ 返回 `XF_LINALG_SINGULAR` 而**不是**降级成迭代（`onSingular` 内建默认 0） | 离散；来源 = `Backend.h` 文件头「奇异默认不降级」+ `XfFallbackPolicy.onSingular` 默认 0 | CS-02 + `Backend.h` |
| **C-12** | **长度/值型错配** | `rhs`/`x` 长度 ≠ 阶数 ⇒ `XF_BAD_PARAM` 且 `x` 未改写；场未绑定 ⇒ `XF_STALE_HANDLE` | 离散 | **CS-10 待裁定**（码的选择） |
| **C-13** | **填充上限口径** | `fillLimit` 设成小于实际 `nnz(L)` ⇒ 按裁定口径报 `XF_LINALG_FILL_EXCEED` 或降级（`fallback=1`）；`report.factorBytes` 与实际分配一致 | 离散 + `factorBytes` 精确相等（内部计数，非浮点） | **CS-05/CS-06 待裁定** |

### 5.3 落位与构建接线（**CMake 改动由负责人做**，本报告只给方案）

| 文件 | 目标 | 归属 | 注意事项 |
|---|---|---|---|
| `tests/Numeric/TestSolverAgreement.cpp`（GATE-UNI 已 owns） | 新目标，如 `xf_tests_solver_agreement`，`add_test(NAME solver_agreement ...)` | GATE-UNI | ⚠ **`tests/Numeric/` 现有纪律是"不链接任何 XF 库"**（`tests/CMakeLists.txt` 的 foreach 块：两个 Numeric 目标都不 link）⇒ 本文件**必须**链接 `xf_linalg xf_math xf_core` ⇒ **需独立目标**，不能塞进现有 foreach |
| `tests/Unit/Linalg/TestSparseSolve.cpp`（**尚不存在**） | 新目标 `xf_tests_linalg_sparse_solve` + `add_test(NAME unit_linalg_sparse_solve ...)` | 建议归入**新队列项**（见 §6.3） | 与 `Unit/Linalg/TestSparse.cpp`（CSR/SpMV/排序）、`TestPrecond.cpp` 分开，避免巨型文件 |
| 断言框架 | 复用 `tests/Framework/`（自研，零依赖） | — | 测试层也在 `-Werror` 覆盖内（`tests/CMakeLists.txt` 文件头） |

⚠ **GATE-UNI 的 acceptance 命令不验证其判据**：现 acceptance 是 `bash tools/verify/hdrcheck.sh`，而该脚本只做
**公共头独立语法检查**（`-fsyntax-only`），**根本不跑测试** ⇒ 建议改为 `ctest -R solver_agreement`（或同时保留 hdrcheck 作为附加）。
（`tools/verify/run_l2.sh` 亦然：它编的是 `build/wip-linalg/` 的工作副本，**不是**受管的 `src/Linalg/` ⇒ 现状已滞后。）

> ⚠ **2026-10-24 已订正**（裁定 255 ④）：上一句是**订正前**的实况（保留原文，不改写历史）⇒ 该脚本现改指受管源码
> `src/Linalg/Sparse/Csr.cpp` · `src/Linalg/Oper/Oper.cpp` · `src/Linalg/Ordering/Ordering.cpp` +
> `tests/Unit/Linalg/TestSparse.cpp`，旗串增 `-Isrc/Linalg`（私有头 `src/Linalg/LinalgInternal.h`），
> 链接行增 `src/Core/Service/Field.cpp`（`XfField_View` / `XfField_ViewMut`）⇒ **复算口径逐字节不变**
> （输出 md5 = `1155c1e67b721a7f9c3375b0d6689b6f` · `asserts=1103 failed=0`）⇒ 证据：
> `docs/DEFECTS/evidence/run_l2_fix_report.md`。

---

## 6. 风险与未决项

### 6.1 性能与内存风险

| 风险 | 依据 | 缓解（建议） |
|---|---|---|
| **填充量偏大**（AMD 诚实边界 ①：无 absorption） | `Ordering.cpp` 盒式头 | 第一版即接 `XfOrder_Create` + `XfOrder_Apply`；用 `XfOrder_AskStats` 的 `nnzFactorEst` 事前判定、`report->factorBytes` 事后归因（**`factorNums` 是 int32，3D 溢出**） |
| **因子内存不可预测** | 20 篇 R-016；04 篇 §6.5（3D 因子可达 TB 级） | `memoryLimitBytes` + `fallback=1` 必须显式记录（04 篇 §14「内存上限」门禁） |
| **无稠密层 ⇒ 性能远低于目标** | 04 篇 §3.2（超节点 BLAS-3 面板）；`DENSE-CONTRACT` 未落地 | 第一版只保证**正确性**；性能另起批次；**如实登记为"性能未达标"**，不得编造实测值 |
| **两套 fill 口径并存**（标量估计 vs 精确 nnz(L)） | `Ordering.h` 的 `XfOrder_EstimateFill` vs `Csr.cpp` 的 `XfCsr_SymbolicAnalyze` | 裁定后**只留一个判定口径**（建议：判定用精确值，事前规划用标量估计，二者用途分离） |
| **浮点环境差异** | R-034（已接受） | 逐位判据（C-09）只在**同机同编译器同旗串**下成立；跨机只做容差断言 |
| **门禁假绿**（测试未注册进 ctest ⇒ 缺陷隐形） | R-024；`tests/CMakeLists.txt` 里"两个测试长期存在却从未注册"的历史 | 新目标**必须**同时 `add_test` 注册，并在交付说明里给出 ctest 名单 |

### 6.2 与 `txt/XF/20 篇`风险登记册的关系（建议登记/更新）

| 现有条目 | 与本任务的关系 | 建议 |
|---|---|---|
| **R-014**（自研线性代数精度/鲁棒性不足：填充爆炸、pivot 策略缺陷） | **本任务正是 R-014 的兑现场景**：其判据已写"与稠密参考解对比超差；`factorBytes` 超估算 2×；`XF_LINALG_SINGULAR` 在应可解问题上出现" | 把本报告的 **C-01/C-02/C-04** 作为 R-014 的**首批可执行判据**登记进 R-014 的"缓解"列 |
| **R-031**（自研线性代数精度不足：与稠密高精度参考解对比、迭代法与直解在小规模上结果差超容差） | 同上 | C-01 + C-08（迭代 vs 直解）即 R-031 的最小证据 |
| **R-016**（内存峰值不可预测） | 直解落地后立即可观测 | C-10（`fallback` + `factorBytes`） |
| **R-003**（AMG 收敛性不足） | 迭代路径落地后 | 待 Krylov 批次 |
| **R-004**（病态矩阵） | 与 CS-01（收敛判据度量）、CS-09（ILL_COND 严重级）直接相关 | 建议在 R-004 补一条"收敛判据的度量必须写进契约" |
| **R-026**（零外部依赖的性能天花板，**已接受**） | 与"稠密 oracle 只能现写/依赖 Dense.h"同源 | 建议在 R-026 补注：**稠密对账参考只作测试环境资产，不入库、不链接**（与 04 篇 §16 同款纪律） |
| **R-034**（浮点环境差异，**已接受**） | 限定 C-09 逐位判据的适用范围 | 在 R-034 补注"C-09 类逐位判据的适用边界" |
| **R-028**（文档与实现漂移） | **CS-09 已实证**：04 篇 §12 写 `ILL_COND`=SERIOUS，实现是 FATAL | 建议把这条实证写进 R-028 的"案例"列（**先订正 04 篇**，不擅自改实现） |
| **R-021**（接口冻结滞后于设计） | **CS-03/CS-04 正是它的实例**：`Precond.h` 承诺"在迭代器里施加"却无迭代器 | 建议在 R-021 补注本条 |
| **R-027**（数值层测试空白：T2 缺失导致"能跑"被当作"算对"） | GATE-UNI 就是 T2 缺口 | 本报告的 13 条判据 + 独立 oracle 是对 R-027 的直接补位 |

### 6.3 待负责人裁定的未决项（逐条，可直接派工）

| # | 待裁项 | 阻塞对象 | 建议裁定 | 不裁的后果 |
|---|---|---|---|---|
| **1** | **CS-02**：奇阵返回哪个码？ | GATE-UNI 全部判据 + 直解奇异路径 | 把 `XF_LINALG_SINGULAR` 写进 `XfMat_Solve`/`XfMat_Factorize` 的失败矩阵（追加式） | 判据与冻结契约互斥 ⇒ GATE-UNI 无法验收 |
| **2** | **CS-03**：预条件器如何进入迭代器？ | Krylov 全部；用例 C-07/C-08 | 新建 `include/XF/Linalg/Iter.h`（形状见 §4.2），`pre` 可空 | 用户预条件器与 vtable 在迭代路径上永久失效；ADR-04-9 落空 |
| **3** | **CS-04**：裸缓冲施加入口怎么加？ | 同上 | 在 `XfPrecondVtable` **末尾追加** `applyRaw` 槽 + `version++`，并追加 `XfPrecond_ApplyRaw`（走 `Precond.h` 头注自带的"末尾只追加"合法路径） | L2 只能自造场（违反 `Core/Field.h`）或放弃公共预条件器 |
| **4** | **CS-01**：收敛判据的度量（范数类型、相对/绝对）？ | 迭代数可比性、跨实现对账 | 以 `residRelative ≤ iterativeTol` 为判据，2-范数，写进头注 | 同一 opts 在不同实现下收敛点不同 ⇒ 迭代数不可比 |
| **5** | **CS-05 + CS-06**：`fillLimit` 超限的后果（报错 vs 降级）与判定口径（估计 vs 精确）？ | 直解降级路径、填充统计 | 后果：**降级**（与 `Backend.h` 的 `onFill` 默认一致）并同时置 `fallback=1`；口径：**判定用精确 nnz(L)**，事前规划用标量估计 | `fallback` 位成噪声；填充统计两套数字打架 |
| **6** | **CS-07**：`Solve` 与 `Factorize` 的内存/降级语义（`XF_OOM` vs `fallback=1`）？ | 直解内存路径 | `Factorize` 报 `XF_OOM`（不降级，已承诺）；`Solve` 降级并置 `fallback=1`（已承诺）⇒ **两者同时写清**即可 | 调用方不知该在哪一步看到 OOM |
| **7** | **CS-08 + CS-09**：对称性校验归属（`Sparse.h` 文件头 vs `Oper.h` 入口）与 `ILL_COND` 严重级（FATAL vs SERIOUS）？ | 文档一致性；求解前校验的归属 | 归属以 `Oper.h` 为准（已落地入口）⇒ **订正 `Sparse.h` 文件头**（零 ABI）；严重级：把"声明错对称"从 `ILL_COND` 改用 `XF_BAD_PARAM`（SERIOUS，"修调用方，不重试"），`ILL_COND` 留给真正的病态 | 两头互斥 ⇒ 实现方二选一猜；或用户的笔误导致整个 Analysis 被丢弃 |
| **8** | **CS-10**：`XF_STALE_HANDLE` 与长度/值型错配的码归属 | 句柄级入口的错误处理 | 长度/类型 ⇒ `XF_BAD_PARAM`；未绑定 ⇒ `XF_STALE_HANDLE`；写进 `Sparse.h` 矩阵 | 调用方无法写正确错误处理 |
| **9** | **CS-11**：`x` 的写入范围（文档级） | 域分解路径 | 头注写明"本入口写满 x 的全部分量" | 调用方按 ADR-0026 只授权部分行 ⇒ 读到半解 |
| **10** | **CS-12/CS-13/CS-14**：`Solve` 复用因子、`report` 写入时机、`x` 能否作迭代初值 | 报告语义；非线性迭代的 warm start | 登记为实现口径即可；建议：`x` 只作输出、初值恒零（warm start 另辟机制） | 报告里的旧值被误读成本次结果 |
| **11** | **队列归属**：**`Sparse.h` 的 2 个句柄级入口当前无队列项认领** | 排期 | 新建队列项（如 `SOLVE-HANDLE-IMPL`，owns `src/Linalg/Solve/*` 与 `src/Linalg/Sparse/Stub.cpp` 的对应两条）；`OPER-HANDLE-IMPL` 保持只管 `Oper.h` 的 8 条 | 这 2 条入口**无人认领** ⇒ 永远停在桩上 |
| **12** | **GATE-UNI 的 acceptance 命令不验证判据** | 门禁有效性 | 改为 `ctest -R solver_agreement`（`hdrcheck.sh` 只查头语法） | 门禁"绿"但判据从未被验证（R-024 形态） |

---

## 7. 本次核对的证据与未做的事

**已核对的证据**（全部为实读，非引用二手结论）：
- `include/XF/Linalg/{Sparse,Precond,Oper,Backend,Ordering}.h`、`include/XF/Core/{Field,Status,Entity}.h` 全文；
- `src/Linalg/{Sparse/Csr.cpp,Ordering/Ordering.cpp,Precond/Precond.cpp}` 的盒式头（≤70 行）；
- `src/Linalg/Backend/Stub.cpp`（9 个入口全为桩）、`src/Core/Service/Status.cpp` 的 `XfStatus_Severity` 逐码登记；
- `docs/BACKLOG/queue.json` 全 20 项（`GATE-UNI`=blocked/`OPER-HANDLE-IMPL`=blocked/`DENSE-CONTRACT`=ready 等）；
- `docs/DEFECTS/README.md`、`docs/DEFECTS/evidence/README.md`、`tools/verify/{hdrcheck,run_l2}.sh`、`tests/CMakeLists.txt`；
  - ⚠ **2026-10-24 补注**：上列 `tools/verify/run_l2.sh` 已按裁定 255 ④ 改指受管源码 `src/Linalg/**` +
    `tests/Unit/Linalg/TestSparse.cpp`（旗串增 `-Isrc/Linalg`；链接行增 `src/Core/Service/Field.cpp`）
    ⇒ 该脚本**自足且可复现** ⇒ 「它编的是工作副本」这一观察**已失效**（原文保留，不改写）。
- `tools/depscan.py`（D001/D002/D003 的真实口径）、`tools/plancheck.py`（**实跑：140 文件 / 1 处发现，且该处属在飞的 `Eigen.cpp`**）;
- `docs/ABI/XF_0.2.0-abi.txt`（`XfMat_Solve`/`XfMat_Factorize` 已在快照内 ⇒ 改签名 = 破坏性变更）；
- `txt/XF/04 篇`（§6、§7、§10、§11、§12、§14、§15、附录 A）、`txt/XF/20 篇`（R-003/004/014/016/021/024/026/027/028/031/034）、
  `txt/XF/21 篇`（ADR-0025/0026）；
- WSL 实跑 `plancheck.py`（全绿）与 `grep` L2 段码定义点（6 处双定义）。

**未做的事（明确声明）**：
- ❌ **未写任何实现**（`src/**` 零字节改动）；❌ 未改任何公共头；❌ 未改 `tests/**`；❌ 未改任何 `CMakeLists.txt`；
- ❌ 未构建、未跑 ctest（**无实现可测**；且本次未在 WSL 侧做全量构建）；
- ❌ 未改动 6 个双定义状态码（登记为观察项，**建议由负责人收敛**）；
- ❌ 未裁定任何契约缺口（本报告只提出裁定建议，不代替负责人决策）；
- ⚠ 临时探针脚本只落在 `build/probe_l2_spec.sh`（`build/` 已 gitignore）。

**引用纪律**：对在飞文件（`Csr.cpp`/`Ordering.cpp`/`Precond.cpp`/`Eigen.cpp`）一律用**符号名**引用，未引用行号；
对冻结头与设计文档用了行号（其内容稳定）。
