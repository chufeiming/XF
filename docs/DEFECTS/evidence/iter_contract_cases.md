# Krylov 族（`Linalg/Iter.h`）契约细则与用例设计（ITER-USE-CASE）

> **性质**：契约**细化** + 用例设计，**不含任何公共头、不含任何实现**。
> **作者**：XF 组员（Worker）｜**日期**：2026-10-20
> **所有权**：`docs/DEFECTS/evidence/iter_contract_cases.md`（新建，唯一）
> **只读范围**：`include/XF/Linalg/{Sparse,Precond,Backend,Oper}.h`、`include/XF/Core/{Field,Status,Mem,Entity,Handle}.h`、
> `include/XF/Math/Value.h`、`src/Linalg/Precond/Precond.cpp`、`docs/DEFECTS/D-05-l2-directsolve-contract-rulings.md`、
> `docs/DEFECTS/evidence/l2_directsolve_spec.md`、`docs/DEFECTS/README.md`、`docs/BACKLOG/queue.json`、`tests/Framework/Assert.h`。
> ⚠ **在飞文件**：`src/Linalg/Solve/`（L2 直解组员在飞）、`src/Linalg/Ordering/Ordering.cpp`（ORDER-ESTFILL 在飞）
> ⇒ 本报告对它们**只读**，且**一律引用符号名、不写行号**（行号是移动靶）。
> ⚠ 本次**未改任何** `src/**`、公共头、`tests/**`、`tools/**`、任何 `CMakeLists.txt`；
> **未构建、未跑 ctest**（本报告是契约文档，无实现可测）；**未裁定任何契约缺口**（只提建议，决策权在负责人）。

---

## 0. 结论摘要（先行）

### 0.1 一句话结论

**`include/XF/Linalg/Iter.h` 的契约可以现在就起草案，且草案所需的全部信息都已由 D-05 裁定 1/4/5/6 与现有冻结头给定**——
**只有一处例外**：D-05 裁定 4 的「`version` 语义 = 布局版本、host 先读 `version`、`< 2` 时不读 `applyRaw`」
**在现有 `XfPrecondVtable` 双版本门下不可实现**（`structSize` 与 `version` 均为**严格相等**门 ⇒ version≠2 的表在**登记时**即被拒，
`version < 2` 的分支永不可达）⇒ **必须由负责人裁一次"门语义"**（§6 未决项 1），其余全部可落地。

### 0.2 规模总表

| 项 | 数 | 说明 |
|---|---|---|
| `XfIter_Solve` 入口 | **1** | Iter.h 内唯一公共入口 |
| 配套裸通道入口 | **1（建议）** | `XfPrecond_ApplyRaw`，落在 **`Precond.h`**（§2.1） |
| `XfIterOpts` 字段 | **6** | 5 语义 + 1 显式对齐填充 |
| `XfIterReport` 字段 | **13** | 12 语义 + 1 显式对齐填充 |
| 新增枚举 | **1** | `XfIterInit`（2 值） |
| `XfPrecondVtable` 追加 | **1 槽 + 1 typedef** | `applyRaw` + `XfPrecondApplyRawFn` |
| 用例 | **33** | 6 组（§3.3） |
| 独立 oracle | **9 类** | §3.1（**均不引用被测实现的中间量**） |
| 失败矩阵 | **1 入口 × 8 失败码** | §4.1（另 1 行标注"建议不使用"的 `ILL_COND`；§4.3 另有 **8 个 L2 码故意不列**，分 6 组给理由） |
| 冲突点 | **11 处** | §5（**2 处阻塞** / 5 处需改文档或需裁定 / 4 处观察） |
| 未决项 | **8 条** | §6（逐条给倾向与后果） |

### 0.3 六条必须先知道的结论

1. **预条件器是显式参数这条不需要再论证**——`Sparse.h` rev4 已把 `XF_ITER_PCG` 标注为"本入口不承担"并指向新头；
   草案里 `precond` **不进门 `XfIterOpts`**（裁定 4.3）。
2. **`XfIterOpts` 应当带 `kind` 字段**（裁定 4.3 的字段清单里**没有**它）——因为 `XfSolverKind` 是**跨族共享的算法族词汇**
   （裁定 4.2 明写"枚举项留在 `Sparse.h` 是对的"），而 `XfSolverKind` 里有 **4 个 Krylov 值**（PCG/GMRES/BICGSTAB/CG_HYPER）；
   若 `XfIter_Solve` 不带 `kind`，这 4 个值里除 PCG 外**没有任何执行入口** ⇒ 建议带（§6 未决项 2）。**这是本报告对裁定 4.3 字段清单的唯一增补。**
3. **收敛判据按裁定 5 CS-01 原样实现，但存在一个单位问题**：`‖b‖=0` 时改用**绝对**残差 ≤ 同一个 `iterativeTol`，
   而 `iterativeTol` 是**无量纲**的相对残差比 ⇒ 同一个数同时管两个不同量纲的量（§2.6）。
   ⇒ 本报告**照裁定实现**，并把量纲问题登记为未决项（§6 未决项 4），**不擅自改判据**。
4. **失败矩阵必须逐条对账 `Core/Status.h` 的 L2 段 11 个码**（裁定 1 的教训："矩阵是漏写，不是禁止使用"）——
   本报告逐条给"用 / 不用 + 理由"，**没有一句"不许用"**（§4.2、§4.3）。
5. **`Iter.h` 的实现不能经 `Backend.h` 的后端登记表挂载**：`XfBackendSolveFn` 的槽签名被冻结在
   `XfSolverOpts`/`XfSolveReport` 上、**没有预条件器参数** ⇒ Krylov 后端拿不到预条件器（§5 冲突 C-1）。
   ⇒ 建议 0.1.0 **内建 PCG、不查后端登记表** ⇒ `NO_BACKEND`/`BACKEND_CAP` **故意不列入**失败矩阵（§4.3）。
6. **两道门禁会直接约束新头的形状**：`tools/deadopts.py`（G10）会把"公共结构体字段写了从不读"判红
   ⇒ `XfIterOpts`/`XfIterReport` 的**每个字段都必须被实现真实读取**（这直接否掉"再加一个 `reuseSolution` 字段"的冗余设计，§2.2）；
   `tools/plancheck.py`（P004/P005）+ `tools/gen_stub.py --check`（G11）要求**新头必须有镜像实现或桩**
   ⇒ 冻结头不能"只出头不出实现"（§6 未决项 8）。

### 0.4 与前一份调研（`l2_directsolve_spec.md`）的分工

前一份调研是**跨族的契约缺口清单**（CS-01…CS-14），结论是"Krylov 路径缺的不是实现，是公共面"。
**本报告不重复它**，只做它**明确做不了**的那一步——把公共面**定形**：

| 前一份调研的结论 | 本报告的落点 |
|---|---|
| CS-03：预条件器到不了求解器 ⇒ 该迭代器在公共面上不存在 | §2.1 给出该迭代器的**完整签名草案** |
| CS-04：预条件施加是场级，而 Krylov 工作向量不是场 | §2.1 给出裸通道方案 + §5 冲突 C-4 |
| C-07/C-08（预条件开/关对照）**"无 API 可写"** | §3.3 C 组 **TC-09/TC-10** 现在**可写了**（给出逐条判据） |
| CS-01：收敛判据度量未定义 | §2.6 按裁定 5 写死度量 + 量纲问题登记 |
| C-01…C-13（13 条直解族判据） | **不重复**（直解族，非本头） |

---

## 1. 取证：D-05 裁定 ⇒ 本报告的契约义务

| 裁定 | 条款（摘要） | 本报告落点 | 状态 |
|---|---|---|---|
| **裁定 1** | 冻结头的失败矩阵**漏写**已存在的码 ⇒ 补写；**状态码一个不加** | §4.2 对账表（11 个 L2 码逐条"用/不用+理由"） | ✅ 已落 |
| **裁定 2** | 删除随机向量对称性抽查；**对称性只由调用方声明** | §2.7「SPD 前提怎么查」（**只能靠声明 + 确定性 breakdown，不许抽样**） | ✅ 已落 |
| **裁定 3** | `XF_LINALG_ILL_COND` 严重级以 `Status.h` 为准 = **FATAL** | §4.3（**建议 Iter.h 不用它**，理由见 §5 冲突 C-5） | ✅ 已落 |
| **裁定 4** | 另立新头 `Linalg/Iter.h`；预条件器作**显式参数**；`XfPrecondVtable` 末尾追加 `applyRaw`；`version` = **布局版本**，host 先读 version | §2.1 / §2.3 / §5 冲突 C-2 / §6 未决项 1 | ⚠ **1 处不可实现**（C-2） |
| **裁定 5 CS-01** | 收敛判据 = 相对残差 ≤ `iterativeTol`（默认 1e-8）；`‖b‖=0` 用绝对残差；**容差来源必须能对回** | §2.2 `iterativeTol` / §2.3 `tolUsed` / §2.6 | ✅ 已落（+1 条未决） |
| **裁定 5 CS-05/06** | `fillLimit` 口径与后果（**直解专属**） | §2.2：**`XfIterOpts` 不含 `fillLimit`**（迭代法无因子） | ✅ 不适用（已显式排除） |
| **裁定 5 CS-07** | 降级只归 `Solve`；降级**必须置 `report->fallback = 1`** | §2.3 `fallback`/`fallbackReason` | ✅ 已落（+1 条未决） |
| **裁定 5 CS-10** | 错配码（`XF_STALE_HANDLE` 等）补进矩阵 | §4.1（长度错配 / 未绑定 / 值型错配各一行） | ✅ 已落 |
| **裁定 5 CS-11** | `x` 长度须 == 阶数；求解器**整场写**；**初值策略由 opts 显式声明** | §2.2 `initPolicy` / §2.4 | ✅ 已落 |
| **裁定 5 CS-12** | 因子复用（**直解专属**） | §2.2：本族的类比项是**warm start**（`initPolicy`），不是因子复用 | ✅ 不适用（已显式排除） |
| **裁定 5 CS-13** | `report` **每次覆盖、不累加** | §3.3 F 组 **TC-31** | ✅ 已落 |
| **裁定 5 CS-14** | `x` **可以**作迭代初值，但**必须显式声明** | §2.2 `initPolicy` / §2.4 | ✅ 已落 |
| **裁定 6** | 实施顺序 = 先直接法，后 Krylov；Krylov 批次前置 = 裁定 4 | §0.1（本族契约**不依赖**直解实现落地） | ✅ 已落 |
| **裁定 6 附** | GATE-UNI 的 acceptance 改为"编译并运行对账测试 + 注册为 ctest 项" | §3.5（给出目标名与 ctest 名，**CMake 改动由负责人做**） | ✅ 已落 |

---

## 2. 入口与结构体草案

### 2.1 入口清单

#### 2.1.1 主入口（Iter.h，1 个）

```c
/* include/XF/Linalg/Iter.h（草案，未冻结 —— 冻结是负责人职责，ADR-0016） */

/**
 * @brief Krylov 族求解：解 A x = b（对称正定时为预条件共轭梯度）。[STABLE]
 * @param[in]  arena   工作缓冲作用域（Arena 配额不足 ⇒ XF_OOM；不分配则工作向量无处安放）
 * @param[in]  mat     矩阵句柄（数值须已装配完成）
 * @param[in]  rhs     右端场（实向量；长度须 == 矩阵阶数；**只读**）
 * @param[out] x       解场（实向量；长度须 == 矩阵阶数；**整场写**）
 * @param[in]  precond 预条件器（**显式参数**；NULL = 不预条件）
 * @param[in]  opts    迭代选项（structSize 须 == sizeof(XfIterOpts)；NULL = 全默认）
 * @param[out] report  迭代报告（可空）
 * @return ...
 */
XfStatus XfIter_Solve(XfArena* arena, XfMat mat, XfField rhs, XfField x,
                      const XfPrecond* precond,
                      const XfIterOpts* opts, XfIterReport* report);
```

**逐项设计依据**：

| 形参 | 依据 |
|---|---|
| `arena` **必须有** | Krylov 的工作向量（r/z/p/q/s）是 O(n) 级裸缓冲；`Core/Mem.h` 明令"**禁裸 new/delete**"且"Arena 只支持整体释放" ⇒ 无 arena 参数则工作向量无处安放。与 `Precond.h` 的 `XfPrecond_Create(arena, …)` 形态一致。⚠ `Sparse.h` 的 `XfMat_Solve` **没有** arena（直解不需工作缓冲）⇒ 两者不同不是不一致，是**需求差异**。 |
| `precond` 为 `const XfPrecond*` | 与 `Precond.h` 的 `XfPrecond_Apply(const XfPrecond*, …)` **逐字同型** ⇒ 预条件器在 Krylov 路径上是**被施加方**，不改其状态（其内部工作向量由 Precond 层自己管）。 |
| `precond` **可为 NULL** | 这是"预条件器开/关对照"用例（TC-09/TC-10）**有 API 可写**的唯一前提（裁定 4.3「预条件器是显式参数」的自然推论；`Precond.h` 的 `XF_PRECOND_NONE` 族是"仅用于对照与残差核对"）。 |
| `opts` **可为 NULL** | 全默认可跑 ⇒ 最小调用面。⚠ 这是**本报告的建议**（裁定未明说），若负责人要求"opts 必填"则改 `NULL ⇒ XF_BAD_PARAM`，用例 TC-27 相应改写。 |
| `report` 可空 | 与 `Sparse.h` 的 `XfMat_Solve(…, report)` 同纪律（"可空"）。 |
| **不设** `xfSolverKind` 之外的算法参数 | G10（`tools/deadopts.py`）会判红"写了从不读"的字段 ⇒ 宁少勿多。 |

#### 2.1.2 配套裸通道入口（**建议**落在 `Precond.h`，1 个）

```c
/* include/XF/Linalg/Precond.h —— 追加（末尾只追加路径） */

/* 裸缓冲施加槽（追加到 XfPrecondVtable 末尾；NULL = 该 vtable 无裸通道） */
typedef int32_t (*XfPrecondApplyRawFn)(void* ctx, const double* r, double* z, int64_t n);

/**
 * @brief 施加预条件：z ← M⁻¹·r（**裸缓冲通道**）。[STABLE]
 * @param[in]  pre 预条件器句柄
 * @param[in]  r   输入残差（长度 n）
 * @param[out] z   输出（长度 n；**允许与 r 原地**）
 * @param[in]  n   向量长度（须 == 矩阵阶数）
 * @return XF_OK；参数非法/长度错配返回 XF_BAD_PARAM；数值非有限返回 XF_OVERFLOW；
 *         该预条件器**无裸通道**（vtable version < 2）返回 `XF_NOT_IMPLEMENTED`（MILD）
 */
XfStatus XfPrecond_ApplyRaw(const XfPrecond* pre, const double* r, double* z, int64_t n);
```

**为什么必须有它**（三条独立理由）：

1. **架构必需**：`Core/Field.h` 明令 `XfField_BindData` "**只应由拥有层（L4）调用**，其它层调用它等于**伪造一个场**"
   ⇒ Krylov 的裸工作向量**不能**用场承载 ⇒ 公共预条件器必须有一条**裸缓冲**通道。
2. **实测事实**：`src/Linalg/Precond/Precond.cpp` 的盒式头说明"**内建族不经 vtable 通道构造**（构造入口是 `XfPrecond_Create`）"
   ⇒ 内建族的 `apply`/`applyRaw` 槽是**安全桩**（恒 `XF_NOT_IMPLEMENTED`）⇒ **Krylov 拿不到 vtable 里的 `applyRaw`**
   ⇒ 必须有一个**按句柄**的公共入口，内建族由 Precond 层内部派发到与 `XfPrecond_Apply` **同一份实现**。
3. **可测性**：没有公共入口，TC-11（内建族两通道逐位相同）**无法写**。

**"两通道同源"的责任边界**（必须写进头注）：

- **内建族**：同源由 **Precond 层保证**（一个实现、两条入口）⇒ XF 的义务；
- **用户 vtable**：`apply`（场级）与 `applyRaw`（裸缓冲）由**插件作者**同时实现 ⇒ XF 的义务是**在头注写死两者语义相同**
  （`z = M⁻¹·r`，同一矩阵同一向量），并**提供判据**（TC-12）让插件作者自证。

### 2.2 `XfIterOpts` 字段表

```c
typedef struct XfIterOpts {
    int32_t      structSize;    /* 首字段，必须 == sizeof(XfIterOpts)（属 ABI） */
    XfSolverKind kind;          /* 算法族：仅 Krylov 子集 */
    int32_t      iterativeMax;  /* 迭代上限 */
    double       iterativeTol;  /* 相对残差容差 */
    XfIterInit   initPolicy;    /* 初值策略 */
    int32_t      _pad0;         /* 显式填充至 8 字节对齐 */
} XfIterOpts;
```

| 字段 | 含义 | 默认 | 谁写 | 谁读 |
|---|---|---|---|---|
| `structSize` | ABI 版本门（首字段） | 调用方必填 `sizeof(XfIterOpts)` | 调用方 | 入口（不匹配 ⇒ `XF_BAD_PARAM`） |
| `kind` | 算法族（`XF_ITER_*`） | `XF_ITER_PCG` | 调用方 | 入口（选算法；非 Krylov 值 ⇒ `XF_BAD_PARAM`；未实现的 Krylov 值 ⇒ `XF_NOT_IMPLEMENTED`） |
| `iterativeMax` | 迭代次数上限 | `<= 0` ⇒ **默认 = 矩阵阶数 n**（CG 在精确算术下 ≤ n 步收敛，故 n 是**有数学依据**的默认） | 调用方 | 入口（达到上限未收敛 ⇒ `XF_LINALG_NO_CONVERGE`） |
| `iterativeTol` | 收敛容差（相对残差比） | `<= 0` ⇒ **默认 1e-8** | 调用方 | 入口（收敛判据）+ 报告回显 `tolUsed` |
| `initPolicy` | 初值策略 | `XF_ITER_INIT_ZERO` | 调用方 | 入口（决定读不读 `x` 的入口内容） |
| `_pad0` | 8 字节对齐填充 | 0 | — | —（不读不写） |

**取值范围与容差·单位来源**（逐字段）：

| 字段 | 取值范围 | 越界/非法 ⇒ | **容差与单位来源** |
|---|---|---|---|
| `kind` | `XF_ITER_PCG`(2) / `XF_ITER_GMRES`(3) / `XF_ITER_BICGSTAB`(4) / `XF_ITER_CG_HYPER`(5) | 越界或非 Krylov ⇒ `XF_BAD_PARAM`；合法的 Krylov 值但未实现 ⇒ `XF_NOT_IMPLEMENTED` | 枚举定义源：`Sparse.h` 的 `XfSolverKind`（**跨族共享词汇**，裁定 4.2）。`XF_NOT_IMPLEMENTED` = MILD（`Precond.h` 的 ILUB/SA_AMG/HM_AMG 先例 + `Eigen.h` 队列纪律"**禁止静默退回**"）。 |
| `iterativeMax` | `>= 1` 有效；`<= 0` 取默认 | 负数**不**当错误（当默认），避免"没填"与"填错"两种情形混成一个码 | 默认 = n 的依据：CG 精确算术下 ≤ n 步收敛（Krylov 维数 = n）；`int32_t` 足够（n 受 `int32` 上界约束）。⚠ 报告回显 `maxIterUsed` ⇒ 默认值**可审计**（`Precond.h` 的 `XfAmgConfig` "回显实际生效值而非请求值"同款纪律）。 |
| `iterativeTol` | `> 0` 有效；`<= 0` 取默认；**必须有限** | 非有限（NaN/Inf）⇒ `XF_BAD_PARAM`；负数当默认 | **无量纲**（相对残差比 ‖b−Ax‖₂/‖b‖₂）。**两个独立来源同值 1e-8**：`Sparse.h` 的 `XfSolverOpts.iterativeTol` 注释"默认 1e-8" ＋ `Math/Value.h` 的 `XfTolSet.resFrac`"求解残差相对容差 [–]（默认 1e-8，**与 Sparse.h 一致**）" ⇒ 默认值有据可依（§6 未决项 4 记其量纲问题）。 |
| `initPolicy` | `XF_ITER_INIT_ZERO`(0) / `XF_ITER_INIT_PREV_SOLUTION`(1) | 越界 ⇒ `XF_BAD_PARAM` | 裁定 5 CS-11/CS-14："初值策略由 `Iter.h` 的 opts 显式声明（零初值 / 上一增量解）"；"可以，但必须显式声明（否则按零初值）"。 |

**为什么不设的字段（以及为什么）**：

| 候选字段 | 不设的理由 |
|---|---|
| `fillLimit` | **直解专属**（因子 nnz(L) 上限）。迭代法无因子 ⇒ 字段必被 G10（`tools/deadopts.py`）判红。裁定 5 CS-05/06 因此**对本族不适用**。 |
| `memoryLimitBytes` | 迭代法工作缓冲是 O(n)，由 **Arena 配额**兜底（`Mem.h` 的 `XfArena_Alloc` 配额不足 ⇒ `XF_OOM`）⇒ 再加一个字节上限字段是**双重限额**，且必然触发 G10。 |
| `reuseSolution`（裁定 4.3 提到的"是否复用上一解"） | 与 `initPolicy = XF_ITER_INIT_PREV_SOLUTION` **语义重复**（同一个意思两个字段）⇒ 两个字段必有一个"写了从不读" ⇒ G10 判红。⇒ **建议裁定 4.3 里的"是否复用上一解"就是"初值策略"的另一种说法，合并为一个字段**（§6 未决项 3）。 |
| `precond` | **裁定 4 明令**：预条件器是**显式参数**，不进选项结构体。 |

### 2.3 `XfIterReport` 字段表

```c
typedef struct XfIterReport {
    int32_t  structSize;      /* 首字段，必须 == sizeof(XfIterReport)（属 ABI） */
    int32_t  status;          /* 本次求解的 XfStatus 值 */
    int32_t  iterNums;        /* 实际迭代次数 */
    int32_t  converged;       /* 1 = 收敛；0 = 未收敛 */
    int32_t  precondKind;     /* 实际生效的预条件器族（XfPrecondKind） */
    int32_t  fallback;        /* 1 = 曾降级运行 */
    int32_t  fallbackReason;  /* 降级原因（XfFallbackReason） */
    int32_t  _pad0;           /* 显式填充至 8 字节对齐 */
    double   residNorm;       /* 最终残差 2-范数（绝对） */
    double   residRelative;   /* 最终相对残差 ‖b−Ax‖₂/‖b‖₂ */
    double   tolUsed;         /* 实际使用的容差（回显） */
    int32_t  maxIterUsed;     /* 实际使用的迭代上限（回显） */
    int64_t  workspaceBytes;  /* 本次工作缓冲占用字节 */
} XfIterReport;
```

| 字段 | 含义 | 默认 | 谁写 | 谁读 |
|---|---|---|---|---|
| `structSize` | ABI 版本门 | 调用方必填 | 调用方 | 入口 |
| `status` | 本次求解状态码 | — | 入口 | 调用方（与返回值**同值**） |
| `iterNums` | 实际迭代次数 | — | 入口 | 调用方（调参主指标） |
| `converged` | 是否满足收敛判据 | — | 入口 | 调用方（**不得**用返回值代替） |
| `precondKind` | 实际生效的预条件器族 | 无预条件 ⇒ `XF_PRECOND_NONE`(0) | 入口 | 调用方 |
| `fallback` | 是否降级运行过 | 0 | 入口 | 调用方（**必须检查**，裁定 5 CS-07） |
| `fallbackReason` | 降级原因 | `XF_FALLBACK_NONE`(0) | 入口 | 调用方（**处置动作与原因一一对应**，`Backend.h` 文件头的原话） |
| `residNorm` | 最终残差 2-范数（绝对） | — | 入口 | 调用方 |
| `residRelative` | 最终相对残差 | — | 入口 | 调用方（**`‖b‖=0` 时必须定义为有限值，不得 NaN**） |
| `tolUsed` | 实际使用的容差 | — | 入口 | 调用方（裁定 5 CS-01："**容差来源必须在报告里能对回**"） |
| `maxIterUsed` | 实际使用的迭代上限 | — | 入口 | 调用方（默认值是 f(n) ⇒ 必须回显才可审计） |
| `workspaceBytes` | 工作缓冲字节（内存归因） | — | 入口 | 调用方（`Sparse.h` 的 `factorBytes` 同款"内存归因主指标"） |

**取值范围与依据**：

- `status`：**恒等于函数返回值**（`Sparse.h` 的 `XfSolveReport.status` 注释"复用的 XfStatus 值"同款）。失败时 `report` 整体不写（§4.4）。
- `iterNums`：`>= 0`；**0 合法**（初值已满足判据 ⇒ 一步都不用走，§3.3 A 组 TC-04）。
- `residNorm` / `residRelative`：**无量纲的比值**与**有 b 量纲的绝对值**并置 ⇒ 两个字段的量纲不同，**不可互相换算**（报告纪律：每个指标要能对回一个事实）。`Sparse.h` 的 `XfSolveReport` 已有同名字段 ⇒ **口径必须一致**（§5 冲突 C-6）。
- `residRelative` 在 `‖b‖ = 0` 时：**定义为 0**（当残差也为 0 时）；**不得 NaN**（`Assert.h` 的 `XF_ASSERT_NEAR` 显式检查 NaN ⇒ 会被抓住）。
- `precondKind`：取值域 = `XfPrecondKind`（`Precond.h`）；`XF_PRECOND_NONE` = 未预条件。
- `fallbackReason`：取值域 = `XfFallbackReason`（`Backend.h`）⇒ **该枚举当前没有"迭代路径上预条件器失效"的成员**（§5 冲突 C-3，§6 未决项 5）。
- `workspaceBytes`：`>= 0`；**不含**矩阵与场的数据段（只算本次求解的临时工作缓冲）⇒ 与 `Sparse.h` 的 `factorBytes`（只算因子）口径对齐。

### 2.4 新增枚举

```c
/// 迭代初值策略 [STABLE]
typedef enum XfIterInit {
    XF_ITER_INIT_ZERO          = 0,  ///< 零初值（**默认**；不读 x 的入口内容）
    XF_ITER_INIT_PREV_SOLUTION = 1   ///< 上一增量解（读 x 的入口内容作初值）
} XfIterInit;
```

**两条必须写进头注的语义**：

1. **`XF_ITER_INIT_PREV_SOLUTION` 下 `x` 是"入 + 出"**：入口读 `x` 的当前内容作初值；
   **失败时 `x` 必须回到入口时的内容**（不是回到零）⇒ 求解器必须在**内部副本**上迭代，只在成功时写回 `x`。
   这条直接支撑 TC-32（失败不写出参）。
2. **`XF_ITER_INIT_ZERO` 下 `x` 是"纯出"**：入口**不读** `x` 的内容 ⇒ 调用方可以在 `x` 里放垃圾。

### 2.5 收敛判据的精确写法

```
r  = b − A·x                     (A·x 由实现算)
r0 = ‖r‖₂   (初值残差)
每轮迭代后：rn = ‖r‖₂
收敛判据：
    若 ‖b‖₂ > 0 :  rn / ‖b‖₂  <=  tolUsed
    若 ‖b‖₂ = 0 :  rn          <=  tolUsed          ← 裁定 5 CS-01 的绝对残差分支
不收敛：迭代次数达到 maxIterUsed 仍未满足 ⇒ XF_LINALG_NO_CONVERGE
```

**三条必须写死的细节**（否则实现会各行其是）：

| # | 细节 | 依据 |
|---|---|---|
| 1 | 范数是 **2-范数**（不是 ∞-范数、不是能量范数） | `Sparse.h` 的 `XfSolveReport.residNorm` 注释"最终残差 **2-范数**" ⇒ 同族口径必须一致 |
| 2 | 判据用**最终**残差（不是"相对初值残差的下降量"） | 裁定 5 CS-01 原文"**相对残差** ‖b−Ax‖₂ / ‖b‖₂" ⇒ 分母是 **‖b‖**（右端范数），**不是** `r0` |
| 3 | `‖b‖₂ = 0` 时 `residRelative` **报告为 0**（不是 NaN） | 见 §2.3 |

### 2.6 「SPD 前提」怎么查（裁定 2 的直接约束）

裁定 2 已删掉 `Sparse.h` 头注里的"**随机向量对称性抽查**"，理由是"抽查就是推断"且**违反确定性纪律**
（同一矩阵两次求解可能一次通过一次报 `ILL_COND`）⇒ **`Iter.h` 绝不许做抽样**。

| 能做的（确定性） | 不能做的 |
|---|---|
| 读**调用方声明的对称性**（`XfMatDesc.symmetry`，随矩阵句柄可得）⇒ 声明为 `XF_MAT_GENERAL` 而算法要求 SPD ⇒ 拒绝 | ❌ 随机抽样测对称性（裁定 2 已删） |
| **确定性 breakdown 检出**：CG 的 `ρ = (rᵀz)(r_prevᵀz_prev) ≤ 0` ⇒ 预条件后矩阵非正定 ⇒ 这是**数值事件**，不是抽样 | ❌ 采样估 `cond₂` 再决定收不收敛（不可复现） |
| 失败时**不写出参**（`x` 保持原值）⇒ 错误不会被"半解"掩盖 | ❌ 报 `XF_LINALG_ILL_COND` 来表达"矩阵不是 SPD"（FATAL 级别过重，见 §5 冲突 C-5） |

**⇒ 前提不满足用哪个码**：见 §4.1 与 §6 未决项 6。**本报告的建议是 `XF_LINALG_SHAPE`**
（其 `Status.h` 文档已是"矩阵形状/行归属**不满足调用方前提**"⇒ 语义正好，且**不需要新增状态码**
⇒ 符合裁定 1"**状态码一个不加**"的精神）。

### 2.7 数据取用通道（ADR-0025/0026 纪律）

| 用途 | 通道 | 入口 | 依据 |
|---|---|---|---|
| 读 `rhs`（b） | **只读** | `XfField_View` | `Core/Field.h`：只读 = **检查通道** |
| 写 `x` | **可写** | `XfField_ViewMut` | `Core/Field.h`：可写 = **计算通道**（写权限是合同授予的） |
| 读 `x`（仅 `initPolicy = PREV_SOLUTION`） | **可写**通道取指针后**只读** | `XfField_ViewMut` | 需要可写视图才能拿到指针；**只读不写** |
| 读矩阵数值 | **L2 内部接缝**（`src/Linalg/LinalgInternal.h` 的 `XfCsr_*`） | — | ⚠ **不得**用 L4 的 `XfField_Data`（depscan **D001 依赖向上**判红）；Krylov 的工作向量是裸缓冲，**不是场** |

**两条纪律**：

1. **视图随场销毁而失效** ⇒ 求解器**不得跨调用缓存**视图指针（只能在本次调用内用）。
2. **整场写**（裁定 5 CS-11："求解器**整场写**（不做部分写）"）⇒ 头注必须写明"本入口写满 `x` 的全部分量"，
   否则调用方按 ADR-0026"只写自己负责的行区间"授权 ⇒ 读到半解（裁定 5 CS-11 的原话）。

---

## 3. 用例设计（可直接落成 `tests/Unit/Linalg/TestIter.cpp`）

### 3.1 独立 oracle 清单（9 类，**均不引用被测实现的中间量**）

| # | oracle | 实现方式 | 独立性论证 |
|---|---|---|---|
| **O-1** | **稠密 Cholesky**（SPD 主 oracle） | 测试内现写：稠密 `n×n` 行主序 + 标准三循环无 pivot Cholesky + 前代/回代 | 不调用 XF 任何线代入口（`Dense.h` 未冻结落地 ⇒ 也不可能调用） |
| **O-2** | **朴素共轭梯度**（无预条件） | 测试内现写标准 CG 迭代（与被测的 PCG **不同代码路径**：无预条件、无缩放、无残差替换） | 与被测实现不共源；用于交叉验证 |
| **O-3** | **测试内现写 CSR SpMV** | 按列索引升序累加，测试内自己读 `rowPtr`/`colIdx`/数值数组 | 残差后验**不许**用 `XfMat_SpMV`（DEFECTS README 经验 2：自己给自己作证） |
| **O-4** | **`cond₂` 独立计算** | 稠密 Jacobi 特征值迭代（测试内）⇒ σ_max/σ_min | 用于**先**断言数据不退化（§3.2） |
| **O-5** | **解析闭式** | 二维五点 Laplacian 的 `λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))` | **天然独立 oracle**，不依赖任何参考实现（与 `Eigen` 队列项同款闭式） |
| **O-6** | **已知解构造** | 构造 `A = L·D·Lᵀ`，`x*` 已知 ⇒ 检验 `A·x* = b` 的恒等式 | 判据是**构造出来的**，不依赖求解器 |
| **O-7** | **逐位比较 + FNV-1a 摘要** | `memcmp` + 测试内自写 FNV-1a 64 位摘要 | 跨进程比较用摘要（`std::hash` 不保证跨进程稳定 ⇒ 不用） |
| **O-8** | **固定整数数据生成** | 整数公式/LCG（**不用 `rand`/`mt19937`**：实现相关 ⇒ 不可复现） | 跨平台可复现 |
| **O-9** | **槽调用计数器探针** | 用户 vtable 的 `apply`/`applyRaw` 各自计数 | 证明"**读/不读**新槽"（比"靠 ASAN 抓越界"更可观测） |

⚠ **独立性判据的正确表述**：oracle 不得使用**被测代码路径**的量；**用 XF 的其它入口做第二重 oracle 是允许的**
（例：`XfMat_SpMV` 不在 Krylov 路径上 ⇒ 可作 TC-02 的**次级**校验），但**不得**用它替代 O-3 作主判据。

### 3.2 数据退化防线（先于一切误差断言）

**顺序纪律**（DEFECTS README 经验 5）：**先独立算 `cond₂` 并断言 `cond₂ < 上限`，再断言解的相对误差**。

| # | 防线 | 做法 | 阈值来源 |
|---|---|---|---|
| **G-1** | **条件数上限** | 每个 SPD 测试矩阵先用 **O-4** 算 `cond₂`，**先**断言 `cond₂ < 1e3` | 误差界 `κ·n·ε`：相对误差阈值 1e-10 ⇒ `κ ≤ 1e3 / n`；取 `n ≤ 200` ⇒ `κ ≤ 1e3` ⇒ **由误差传播分析反推**，不是拍脑袋 |
| **G-2** | **阶数上限** | 主对账用例 `n ≤ 200` | 同 G-1（`κ·n·ε` 的 `n` 因子） |
| **G-3** | **右端非退化** | `‖b‖₂` 不得为 0（`‖b‖=0` 是**专门用例** TC-04，不混进对账用例）；`‖b‖₂` 与 `‖x*‖₂` 量级差不超 1e12 | 否则相对判据被量级掩盖 |
| **G-4** | **病态矩阵必须独立构造并独立验证** | 不收敛用例的病态矩阵：先由 **O-4** 证明 `cond₂ ≥ 1e8`，**再**断言"不收敛" | ⛔ **不许**用"实现不收敛"反推"它是病态的"（循环论证） |
| **G-5** | **对称存储读法** | `XF_MAT_SYMMETRIC` **只存下三角** ⇒ ① 测试自己保留**完整对称矩阵**；② 送进 XF 的只填下三角；③ **oracle 用完整对称矩阵** | ⛔ 常见错：用**存储的一半**当 oracle ⇒ 解错一半还"看起来对"。**依据**：`Oper.h` 的 SpMV 约定（对称矩阵按存储的一半参与计算，隐式展开在 `Csr.cpp` 的 `SpMVRawSym` 一处）⇒ **数学问题**是完整矩阵，**实现**只拿一半。⚠ 与 ILU 判据的差别要分清：**矩阵-向量积 = 完整对称阵**；**ILU 分解消费 = 下三角**（`TestPrecond.cpp` 盒式头的同款区分） |
| **G-6** | **数值健康** | 每次迭代后的残差必须有限（NaN/Inf ⇒ 立即报错，**不继续迭代**） | `Value.h` 的 `XfScalar_IsFinite` + `Status.h` 的 `XF_OVERFLOW`（"含非有限值出现"） |

### 3.3 判据总表（**33 条**）

**通用约定**（每条用例都遵守）：

- **失败不写出参**：所有失败路径断言 `x` **逐位**保持调用方预置的**哨兵值**（用 `-1.0e30` 这类可识别常量，**不用 NaN**——
  NaN 会让"逐位相同"的比较失去意义），且 `report` 保持调用方预置的哨兵（TC-16/17/18/22/23/24/25 逐条断言）。
- **哨兵初值**：`x` 在调用前写入哨兵 ⇒ 失败后必须逐位等于哨兵 ⇒ 可区分"没写"与"写了别的东西"。
- **相对判据**：凡"迭代数更少"类断言，一律**相对**（严格不等式），**不断言绝对迭代数**。
- **绝不放宽判据求绿**（用户纪律）：阈值全部来自上表，不因实现未达标而调整。

#### A 组 · 正路径与数值对账（5 条）

| # | 判据 | 断言 | 容差/阈值来源 | oracle |
|---|---|---|---|---|
| **TC-01** | SPD 良态对账 | `maxᵢ|x_pcg[i] − x_chol[i]| / maxᵢ|x_chol[i]| < 1e-10`，**且先**断言 `cond₂ < 1e3` | 1e-10 = GATE-UNI `acceptCriteria` 原文口径（`queue.json` 的 `GATE-UNI` 条目）；`cond₂` 上限由 `κ·n·ε` 反推（§3.2 G-1） | O-1 + O-4 |
| **TC-02** | 残差后验 | `‖b − A·x‖₂ / ‖b‖₂ ≤ tolUsed`（`A·x` 用 **O-3** 算） | 直接用契约的收敛判据（§2.5）；`tolUsed` 从报告回读（不假定它等于 opts） | O-3 |
| **TC-03** | 报告自洽 | `report.status == 返回值`；`report.converged == 1`；`report.iterNums ≥ 1`；`report.residRelative ≤ report.tolUsed`；`report.tolUsed == opts.iterativeTol`；`report.maxIterUsed == opts.iterativeMax`；`report.precondKind == XF_PRECOND_NONE`；`report.fallback == 0` | 离散（无浮点容差）；字段语义源 = §2.3 | — |
| **TC-04** | `‖b‖ = 0` 路径 | 返回 `XF_OK`；`report.converged == 1`；**`report.residRelative` 有限（非 NaN）**；`report.iterNums == 0`（初值已满足判据） | 离散；NaN 检查由 `Assert.h` 的 `XF_ASSERT_NEAR` 承担（它显式查 NaN/Inf） | O-3 |
| **TC-05** | 初值策略 `PREV_SOLUTION` | ① `iterNums(PREV) ≤ iterNums(ZERO)`（**相对**判据，不断言绝对数）；② 解仍与 **O-1** 一致（< 1e-10）；③ **`x` 的入口内容不被破坏**（失败时逐位回入口值，见 TC-32） | ①为相对严格不等式；② 同 TC-01 | O-1 |

#### B 组 · 第二重 oracle（2 条）

| # | 判据 | 断言 | 容差来源 | oracle |
|---|---|---|---|---|
| **TC-06** | 朴素 CG 交叉验证 | 无预条件时，PCG 解 vs **O-2** 朴素 CG 解：相对误差 < 1e-10 | 同 TC-01 | O-2 |
| **TC-07** | 多结构复验 | 把 TC-01/TC-02 在**两种不同结构**上各跑一遍（① 稠密带状 SPD；② 稀疏 5 点 Laplacian）⇒ 两次都过 | 同 TC-01 | O-1 + O-5 |

#### C 组 · 预条件器通道（8 条）

| # | 判据 | 断言 | 容差/阈值来源 | oracle |
|---|---|---|---|---|
| **TC-08** | **预条件器不适用** | 给一个**形状/对称性不符**的预条件器（如 AMG 用在非对称矩阵上，或长度不匹配的预条件器）⇒ 返回 `XF_LINALG_PRECOND_APPLIC`；**`x` 逐位保持哨兵**；`report` 保持哨兵 | 离散；码源 = `Status.h` L2 段 #7（`Precond.h` 头注"算法前提不满足"） | — |
| **TC-09** | **预条件开/关相对对照** | 同一 SPD 问题：`iterNums(带 ILU0) < iterNums(不带)`（**严格不等式**；**不断言绝对迭代数**） | **无绝对容差**；判据为严格不等式。依据 = "预条件显著降低迭代数"这一**方向性**事实（不预设倍数） | — |
| **TC-10** | 预条件开/关**解一致** | 两种设置下 `maxᵢ|Δxᵢ| / maxᵢ|xᵢ| < 1e-10` | 同 TC-01（同一 SPD、同一 tol ⇒ 收敛解应一致） | O-1 |
| **TC-11** | **内建族：两通道逐位相同** | 同一矩阵、同一残差向量：`XfPrecond_Apply`（场级）结果 vs `XfPrecond_ApplyRaw`（裸缓冲）结果 ⇒ **逐位相同**（`memcmp`） | **逐位**（无容差）。前提 = 内建族两通道**同源实现**（§2.1.2 责任边界） | O-7 |
| **TC-12** | **用户 vtable：两通道逐位相同** | 插件把 `apply` 实现为 `applyRaw` 的薄包装 ⇒ 两条通道结果**逐位相同** | 逐位；这是**插件侧**的义务，XF 提供判据让插件自证 | O-7 + O-9 |
| **TC-13** | **vtable `version = 1` ⇒ 宿主不读新槽** | ① 注册/使用一个 **v1 布局**（无 `applyRaw`）的 vtable ⇒ **新槽的调用计数器 == 0**（**不越界的可观测证据**）；② 且**任何路径都不报"成功"**（要么被拒，要么明确报"无裸通道"） | 离散（计数器）。⚠ **不越界的第二重证据**：v1 表必须分配在**恰好 v1 布局大小**的堆块里（`malloc(v1Size)` + `memcpy` 填），这样任何越界读都会命中 ASAN 红区（见 §3.4 注意事项） | O-9 |
| **TC-14** | **vtable `version = 2` ⇒ 走 `applyRaw`** | 新槽的调用计数器 **> 0**，且求解结果与 TC-10 的无预条件路径**一致** | 离散 + 同 TC-10 | O-9 |
| **TC-15** | **版本不匹配 ⇒ `XF_BAD_PARAM`** | `version = 0`（非法）与 `version = 3`（**未知更新版本**）⇒ 均返回 `XF_BAD_PARAM`，**不留下半注册状态** | 离散；`Precond.h` 的 `XfPrecond_RegisterVtable` 已有"版本号不符 ⇒ 拒绝登记"的既定纪律 | — |

#### D 组 · 失败矩阵与出参语义（12 条）

| # | 判据 | 断言 | 码来源 | oracle |
|---|---|---|---|---|
| **TC-16** | `opts->structSize` 错 | 返回 `XF_BAD_PARAM`；`x` 逐位保持哨兵；`report` 保持哨兵 | `Status.h` Core #1（`Precond.h`/`Sparse.h` 同款"版本门"纪律） | — |
| **TC-17** | 场未绑定数据段 | `rhs` 或 `x` 未经 `XfField_BindData` ⇒ 返回 `XF_STALE_HANDLE`；`x` 不变 | `Core/Field.h` 的 `XfField_View`/`ViewMut` 明写"未绑定 ⇒ `XF_STALE_HANDLE`" | — |
| **TC-18** | 长度错配 | `rhs`/`x` 长度 ≠ 阶数 ⇒ 返回 `XF_LINALG_SHAPE`（或 `XF_BAD_PARAM`，§6 未决项 6）；`x` 不变 | `Oper.h` 的 `XfMat_SpMV` 失败矩阵**已用** `XF_LINALG_SHAPE` 表"长度/块数/行区间不符" ⇒ 同类先例 | — |
| **TC-19** | **值型错配** | `rhs`/`x` 的 `valueKind` ≠ 矩阵 `valueKind`（F64 矩阵 + F32 场）⇒ 返回规定码（§6 未决项 6）；`x` 不变 | ⚠ **既有契约未定义**（`Sparse.h`/`Oper.h` 均未列）⇒ 缺口 | — |
| **TC-20** | `kind` 越界 / 非 Krylov | `kind = XF_DIRECT_LU` 或越界值 ⇒ `XF_BAD_PARAM` | `Status.h` Core #1"含非法枚举" | — |
| **TC-21** | `kind` 是未实现的 Krylov 族 | `kind = XF_ITER_GMRES`（0.1.0 只做 PCG）⇒ `XF_NOT_IMPLEMENTED`（MILD），**不静默改跑 PCG** | `Precond.h` 的 ILUB/SA_AMG/HM_AMG 先例 + `Eigen` 队列纪律"**禁止静默退回**" | — |
| **TC-22** | **不收敛路径** | `iterativeMax = 1`（病态或良态均可）⇒ 返回 `XF_LINALG_NO_CONVERGE`；**`x` 逐位保持哨兵**；`report` 保持哨兵（**不被写成"成功值"**） | `Sparse.h` rev4（`NO_CONVERGE` 已在矩阵）＋ 裁定 5 CS-13/CS-14 精神；⛔ **不得**用"残差很小"当不收敛判据（要的是**码**） | — |
| **TC-23** | Arena 配额耗尽 | 预先把 arena 的可用配额压到极小 ⇒ 返回 `XF_OOM`；`x` 不变 | `Core/Mem.h`（配额不足 ⇒ `XF_OOM`） | — |
| **TC-24** | 非法容差 | `iterativeTol = NaN` / `Inf` / 负数 ⇒ NaN/Inf 返回 `XF_BAD_PARAM`；负数按"取默认"处理（§2.2） | `Status.h` Core #1 | — |
| **TC-25** | 非有限中间量 | 构造使迭代中出现 NaN/Inf 的输入 ⇒ 返回 `XF_OVERFLOW`；`x` 不变 | `Status.h` Core #6"含非有限值出现" | — |
| **TC-26** | `report == NULL` | 合法调用，**不崩**，返回 `XF_OK` | `Sparse.h` 的 `report` "可空"先例 | — |
| **TC-27** | `precond == NULL` | 合法调用（不预条件），返回 `XF_OK`，`report.precondKind == XF_PRECOND_NONE` | `XF_PRECOND_NONE` 族的定义"仅用于对照与残差核对" | — |

#### E 组 · 确定性（3 条）

| # | 判据 | 断言 | 前提/来源 | oracle |
|---|---|---|---|---|
| **TC-28** | **同进程两次逐位相同** | 同一输入连续两次 `XfIter_Solve` ⇒ `x` 的**字节逐位相同**（`memcmp`）；`report` 的每个字段逐位相同 | 逐位，无容差。前提 = **同机同编译器同旗串**（`-ffp-contract=off -fno-fast-math`）⇒ 20 篇 **R-034 已接受**（跨机只做容差） | O-7 |
| **TC-29** | **跨进程两次逐位相同** | 测试内**派生/再执行自身**（带 `--digest` 开关）两次 ⇒ 两次输出的 **FNV-1a 摘要相同** | 逐位。⚠ 实现要点：摘要须**自写 FNV-1a**（`std::hash` 不保证跨进程稳定）；子进程用**绝对路径**（`argv[0]` 可能相对） | O-7 + O-8 |
| **TC-30** | 预条件路径的确定性 | 带预条件连续两次 ⇒ `x` 逐位相同，**且 `report.iterNums` 逐位相同** | 同 TC-28 | O-7 |

#### F 组 · 契约纪律（3 条）

| # | 判据 | 断言 | 来源 | oracle |
|---|---|---|---|---|
| **TC-31** | **报告覆盖而非累加** | 连续两次调用（第二次 `iterativeMax` 更小 ⇒ 迭代数更少）⇒ `report.iterNums` **等于第二次的值**（不是两次之和） | 裁定 5 CS-13"每次调用后覆盖，**不累加**" | — |
| **TC-32** | **失败不写出参（含初值）** | `initPolicy = PREV_SOLUTION` 下制造失败 ⇒ `x` 逐位等于**入口内容**（不是哨兵、不是零、不是半解） | 裁定 5 CS-11/CS-14 + §2.4 第 1 条 | — |
| **TC-33** | `rhs` 只读 | 调用前后 `rhs` 的字节**逐位不变** | `Core/Field.h` 的只读通道纪律 | O-7 |

### 3.4 测试骨架（`tests/Unit/Linalg/TestIter.cpp`）

**文件级纪律**（照 `tests/Unit/Linalg/TestPrecond.cpp` 的盒式头形态）：

- 文件头盒式头：**职责 / 依赖 / 导出 / 不变量 / 线程 / 变更**六段齐全（P004 门禁）；
- 断言用 `tests/Framework/Assert.h`（`XF_ASSERT_TRUE/EQ/LT/GT/NEAR/OK/ST`），**零外部依赖**；
- **前置条件失败即中止本用例**：`#define XF_REQUIRE_ST(label, st)`（含 `return`，只用在 `void` 用例函数体内）——照 `TestPrecond.cpp` 同款；
- 越界枚举用 `XfTest::BadEnum<T>(raw)`（**不用** `static_cast<E>(99)`：C++ 规定该转换结果未指定，GCC `-Wconversion` + `-Werror` 会让"负路径测试"**编不过**）。

```cpp
/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestIter.cpp
 *  模块:   tests / unit / linalg（Krylov 族迭代器）
 *  职责:   验收 Iter.h 冻结契约：33 条判据（6 组）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **独立 oracle 是本文件的地基**（DEFECTS README 经验 2）：
 *        O-1 稠密 Cholesky / O-2 朴素 CG / O-3 测试内 CSR SpMV /
 *        O-4 cond₂ / O-5 解析闭式 / O-6 已知解 / O-7 逐位+FNV 摘要 /
 *        O-8 固定整数数据（无 RNG）/ O-9 槽调用计数器
 *      **数据退化防线先于误差断言**（经验 5）：先独立算 cond₂ 并断言 cond₂ < 1e3。
 *      ⚠ 对称矩阵只存下三角 ⇒ oracle 用**完整对称矩阵**，送进 XF 的只填下三角。
 *----------------------------------------------------------------------------*/

#include "XF/Linalg/Iter.h"     // 待冻结（本文件随头冻结后落地）
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Linalg/Precond.h"
#include "XF/Linalg/Sparse.h"

#include "Assert.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

/* ── 独立 oracle 工具（**不引用被测实现的任何中间量**）────────────────────── */

/** 稠密 Cholesky（O-1）：稠密行主序 + 无 pivot 三循环。返回 false = 非正定。 */
bool DenseCholeskySolve(std::vector<double>& a, int n,
                         const std::vector<double>& b, std::vector<double>& x);

/** 朴素共轭梯度（O-2）：无预条件、无缩放的标准 CG。 */
void NaiveCG(const std::vector<double>& a, int n,
             const std::vector<double>& b, std::vector<double>& x, int maxIter);

/** 测试内 CSR SpMV（O-3）：按列索引升序累加。 */
void CsrSpMV(const int64_t* rowPtr, const int32_t* colIdx, const double* val,
             int n, const double* x, double* y);

/** cond₂ 独立计算（O-4）：稠密 Jacobi 特征值迭代 ⇒ σ_max/σ_min。 */
double DenseCond2(const std::vector<double>& a, int n);

/** FNV-1a 64 摘要（O-7）：跨进程稳定（std::hash 不保证）。 */
uint64_t Fnv1a64(const void* data, size_t len);

/** 固定整数数据生成（O-8）：**不用 rand/mt19937**（实现相关 ⇒ 不可复现）。 */
void FixedData(int n, std::vector<double>& out, uint64_t seed);

/* ── 用例组 ────────────────────────────────────────────────────────────── */

void CaseA_NormalPathAndOracle();   /* TC-01..TC-05  */
void CaseB_SecondOracle();          /* TC-06..TC-07  */
void CaseC_PrecondChannel();        /* TC-08..TC-15  */
void CaseD_FailureMatrix();         /* TC-16..TC-27  */
void CaseE_Determinism();           /* TC-28..TC-30  */
void CaseF_ContractDiscipline();    /* TC-31..TC-33  */

}  // namespace

int main()
{
    CaseA_NormalPathAndOracle();
    CaseB_SecondOracle();
    CaseC_PrecondChannel();
    CaseD_FailureMatrix();
    CaseE_Determinism();
    CaseF_ContractDiscipline();
    XfTest::Report("unit_linalg_iter");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
```

**用例内的两条通用动作**（每条失败路径都要做）：

```cpp
/** 哨兵：失败后 x 必须逐位等于它。⚠ 不用 NaN（NaN 让"逐位相同"失去意义）。 */
constexpr double kSentinel = -1.0e30;

/** 装配一个真 SPD 矩阵（公共两遍装配契约：CreatePattern → Data → Assemble）。
 *  ⚠ XF_MAT_SYMMETRIC 只存下三角 ⇒ 这里只填下三角；oracle 另用完整矩阵。 */
XfStatus MakeSpdMatrix(XfArena* arena, XfMat* mat, int n,
                        const std::vector<double>& full /* n*n 行主序，完整对称 */);
```

**TC-13 的"不越界"证据写法（关键）**：

```cpp
/* v1 布局的 vtable 必须放在**恰好 v1 大小**的堆块里：
 *  放在一个更大的结构体里 ⇒ 越界读会读到自己的填充字节 ⇒ ASAN 抓不到。 */
const size_t v1Size = offsetof(XfPrecondVtable, applyRaw);  /* v1 布局的末尾 */
void* raw = std::malloc(v1Size);                            /* 精确大小 */
std::memset(raw, 0, v1Size);
XfPrecondVtable vt1{};
std::memcpy(&vt1, raw, v1Size);   /* 只拷 v1 的那部分 */
vt1.structSize = static_cast<int32_t>(v1Size);
vt1.version    = 1;               /* v1：无 applyRaw 槽 */
...
/* 断言：新槽计数器 == 0（宿主没走新槽） */
```

### 3.5 接线要求（**CMake 改动由负责人做**，本报告只给方案）

| 项 | 建议值 | 依据 |
|---|---|---|
| 测试文件 | `tests/Unit/Linalg/TestIter.cpp` | 与 `tests/Unit/Linalg/` 的既有布局一致 |
| 目标名 | `xf_tests_linalg_iter` | 照 `xf_tests_linalg_precond` / `xf_tests_linalg_sparse` 的命名 |
| 链接 | `xf_linalg xf_math xf_core` | 同 `xf_tests_linalg_precond`（⚠ **不要**同时编 `Precond.cpp`，会链接期重复定义） |
| ctest 名 | `unit_linalg_iter` | 照 `add_test(NAME unit_linalg_precond …)` 的形态；**必须注册**（未注册 = 缺陷隐形，20 篇 **R-024** 形态） |
| 实现文件 | `src/Linalg/Iter/Iter.cpp`（或 `Stub.cpp`） | `tools/plancheck.py` P004/P005 要求**公共头须有镜像实现或桩**；`tools/gen_stub.py --check`（G11）要求桩与公共头逐字节一致 ⇒ 头冻结后必须同步出实现或桩（§6 未决项 8） |
| 验收命令 | `python3 tools/abi.py --check --root .`、`python3 tools/gen_stub.py --check`、`ctest -R unit_linalg_iter` | 照 `queue.json` 的 `ITER-CONTRACT` 条目 `acceptance` 字段 |

---

## 4. 失败矩阵草案 + 与 `Core/Status.h` 的逐条对账

### 4.1 失败矩阵（1 入口 × **8 个失败码** + 1 行"建议不使用"）

**入口：`XfIter_Solve`**（Iter.h 唯一公共入口）

| 码 | 触发条件 | 出参语义 | 码的来源 |
|---|---|---|---|
| `XF_OK` | 收敛 | `x` = 解（整场）；`report` 写满 | — |
| `XF_BAD_PARAM` | `arena`/`mat`/`rhs`/`x` 为 NULL；`opts->structSize != sizeof(XfIterOpts)`；`kind` 越界或非 Krylov 子集；`iterativeTol` 非有限；`initPolicy` 越界 | `x` 保持原值；`report` 保持原值 | `Status.h` Core #1（含空指针/越界/非法枚举） |
| `XF_STALE_HANDLE` | `rhs`/`x` **未绑定**数据段；句柄世代号不匹配 | 同上 | `Core/Field.h`（`XfField_View`/`ViewMut` 明写） |
| `XF_LINALG_SHAPE` | `rhs`/`x` 长度 ≠ 矩阵阶数；**算法族前提不满足**（PCG 要求 SPD 而矩阵不满足，见 §2.6） | 同上 | `Status.h` L2 #4（"不满足调用方前提"）+ `Oper.h` 的 `XfMat_SpMV` 同类先例 |
| `XF_LINALG_NO_CONVERGE` | 迭代达 `maxIterUsed` 仍未满足判据 | `x` 保持原值；`report` 保持原值 | `Status.h` L2 #2（裁定 5 CS-01） |
| `XF_LINALG_PRECOND_APPLIC` | 预条件器与该矩阵**形状/对称性不符**（算法前提不满足） | 同上 | `Status.h` L2 #7（`Precond.h` 头注"算法前提不满足"） |
| `XF_LINALG_ILL_COND` | ⚠ **建议不使用**（见 §4.3） | — | `Status.h` L2 #3（**FATAL**） |
| `XF_OOM` | Arena 配额不足（工作缓冲分配失败） | 同上 | `Core/Mem.h` |
| `XF_OVERFLOW` | 迭代中出现非有限值（NaN/Inf） | 同上 | `Status.h` Core #6 |
| `XF_NOT_IMPLEMENTED` | `kind` 是 0.1.0 未实现的 Krylov 族（GMRES/BiCGSTAB/CG_HYPER） | 同上 | `Status.h` Core #5（MILD）+ `Precond.h` 的 ILUB/SA_AMG/HM_AMG 先例 |
| `XF_LINALG_APPLIC`（**建议新增** L2 #12） | ⚠ **仅当负责人否决 `XF_LINALG_SHAPE` 时才需要**（§6 未决项 6） | 同上 | 建议；**默认不新增**（裁定 1"状态码一个不加"） |

### 4.2 与 `Core/Status.h` 的 L2 段逐条对账（11 个码，**无一遗漏**）

| `Status.h` L2 码 | 段内号 | 本族是否使用 | 理由 |
|---|---|---|---|
| `XF_LINALG_SINGULAR` | #1 | ❌ **不用** | 语义是"**直解**遇零/近零主元，LU 分解失败" ⇒ 迭代法**不分解** ⇒ 不产生此状态。⚠ 注意：这**不是"禁止使用"**（裁定 1 的教训）——是"该族在本路径上不可发生"。 |
| `XF_LINALG_NO_CONVERGE` | #2 | ✅ **用** | 迭代未达容差（裁定 5 CS-01；`Sparse.h` rev4 已在矩阵） |
| `XF_LINALG_ILL_COND` | #3 | ❌ **不用**（建议） | **严重级 FATAL**（裁定 3 确认以 `Status.h` 为准）⇒ 用来表达"矩阵不是 SPD"会让调用方**丢弃整个 Analysis** ⇒ 惩罚与错误级别不匹配。⚠ **风险登记**：`Sparse.h` rev4 的"对称性声明与矩阵结构矛盾返回 `XF_LINALG_ILL_COND`"与本建议**分叉**（§5 冲突 C-5）⇒ 若负责人裁定沿用 `ILL_COND`，本族照用，但**头注必须写明 FATAL 后果**。 |
| `XF_LINALG_SHAPE` | #4 | ✅ **用** | 长度/块数/行区间与阶数不符（`Oper.h` 先例）+ 建议兼作"算法族前提不满足" |
| `XF_LINALG_ORDER_REJECT` | #5 | ❌ **不用** | 语义是"**排序结果**不满足前置条件" ⇒ 迭代法**不排序**（排序是直解的填充优化） |
| `XF_LINALG_FILL_EXCEED` | #6 | ❌ **不用** | 语义是"预估填充 nnz(L) 超上限" ⇒ 迭代法**无因子** ⇒ `XfIterOpts` 也**不含** `fillLimit`（§2.2） |
| `XF_LINALG_PRECOND_APPLIC` | #7 | ✅ **用** | 预条件器与矩阵形状/对称性不符（裁定 4.3 + `Precond.h` 头注） |
| `XF_LINALG_NO_BACKEND` | #8 | ❌ **不用**（见 §4.3 第 1 条） | 0.1.0 内建 PCG，**不查后端登记表** |
| `XF_LINALG_BACKEND_CAP` | #9 | ❌ **不用**（见 §4.3 第 1 条） | 同上 |
| `XF_LINALG_EIGEN_REALITY` | #10 | ❌ **不用** | 特征值实虚性 ⇒ 属 `Eigen.h` 族 |
| `XF_LINALG_EIGEN_BASIS` | #11 | ❌ **不用** | 模态基正交性 ⇒ 属 `Eigen.h` 族 |

**Core 段通用码**（`Status.h` Core #1–#8）中本族用到的：`XF_BAD_PARAM`(#1)、`XF_OOM`(#2)、`XF_STALE_HANDLE`(#3)、
`XF_NOT_IMPLEMENTED`(#5)、`XF_OVERFLOW`(#6)——**全部已列入 §4.1**；
`XF_WRONG_DOMAIN`(#4，跨域引用) 与 `XF_INVALID_DATA`(#7) 与 `XF_IO_NO_STREAM`(#8) **不适用**（本族不做域校验、不做内部一致性检查、不碰流）。

**对账结论**：

1. **无漏写**：L2 段 11 个码**逐条有交代**（**用 3 / 不用 8**），Core 段用到的 5 个**全部在矩阵里**。
2. **无新增（默认）**：本族**不新增任何状态码** ⇒ 符合裁定 1"**状态码一个不加**"（ABI 段内编号不变）。
   ⇒ 唯一例外是 §4.1 末行的 `XF_LINALG_APPLIC`（**仅在负责人否决 `XF_LINALG_SHAPE` 时**才需要）。
3. **本族与 `Sparse.h` 的矩阵存在一处口径差**：`ILL_COND`（§5 冲突 C-5）——**已显式登记**，不是遗漏。

### 4.3 故意不列的码及理由（**逐条**，不是"禁止使用"）

| # | 码 | 不列理由 | 什么情况下会变成"要列" |
|---|---|---|---|
| 1 | `NO_BACKEND` / `BACKEND_CAP` | `XfIter_Solve` 走**内建 PCG**，**不查 `Backend.h` 的后端登记表** ⇒ "没有可用后端"在本路径上不可发生。⚠ 根因见 §5 冲突 **C-1**（后端槽签名冻结在 `XfSolverOpts`/`XfSolveReport` 上，**带不了预条件器**） | 若负责人裁定 Krylov 走**后端分派** ⇒ 这两个码**必须**进矩阵，且冲突 C-1 **必须先解** |
| 2 | `SINGULAR` | 迭代法不分解 ⇒ 无主元概念 | 若未来加"直接法回退"路径（不建议） |
| 3 | `FILL_EXCEED` | 迭代法无因子 ⇒ 无填充量 | 同上 |
| 4 | `ORDER_REJECT` | 迭代法不排序 | 同上 |
| 5 | `EIGEN_REALITY` / `EIGEN_BASIS` | 属 `Eigen.h` 族 | 同上 |
| 6 | `ILL_COND` | 见 §4.2（**建议**不用；负责人若裁定沿用 `Sparse.h` 口径则**必须列入**） | 负责人裁定沿用 `Sparse.h` rev4 的口径 |

### 4.4 出参语义纪律（逐条，与 `00 篇 §1.3` 对齐）

| 情形 | `x` | `report` |
|---|---|---|
| 成功（`XF_OK`） | **整场写**为解（裁定 5 CS-11） | 写满（§2.3） |
| **任何失败** | **保持调用方原值**（逐位不变） | **保持调用方原值**（不写"成功值"） |
| `report == NULL` | — | 不写（入口须容忍空指针） |
| `precond == NULL` | 正常写 | `precondKind = XF_PRECOND_NONE` |
| `opts == NULL` | 正常写 | `tolUsed`/`maxIterUsed` 回显**默认生效值** |

⚠ **`report` 在失败时到底写不写**：`Sparse.h` 的 `XfSolveReport.status` 注释"复用的 XfStatus 值"曾留有歧义
（前一份调研 CS-13 标为"可由实现决定"）⇒ **本报告建议：失败时 `report` 一个字节都不写**
（与 `00 篇 §1.3`"除 `XF_OVERFLOW` 外，一切失败**不写出参**"一致）⇒ **代价**：调用方在失败时拿不到"迭代了几次、残差多少"
⇒ **缓解**：`XF_LINALG_NO_CONVERGE` 是**可诊断的数值结果**（`Sparse.h` 原文），调用方需要这些数时
**由负责人裁定是否允许失败时也写 `report`**（§6 未决项 7）。

---

## 5. 与既有契约的冲突点清单（11 处）

| # | 冲突 | 证据 | 影响 | 建议 |
|---|---|---|---|---|
| **C-1** | **🔴 阻塞**：`Backend.h` 的后端登记表**带不了预条件器** ⇒ Krylov 后端无法经该机制挂载 | `Backend.h` 的 `XfBackendSolveFn`/`XfBackendFactorizeFn` 槽签名**冻结在** `XfSolverOpts`/`XfSolveReport` 上，**无预条件器形参**；`XfBackendDesc` 的槽集已冻结 | 决定 `XfIter_Solve` 能否走后端分派 ⇒ 连带决定 `NO_BACKEND`/`BACKEND_CAP` 是否入矩阵（§4.3 第 1 条） | **0.1.0 走内建 PCG，不查登记表**（最小改动、不动冻结头）；未来若要可换 Krylov 后端 ⇒ 需给 `XfBackendDesc` **追加** Krylov 专用槽（走 `Precond.h` 头注自带的"末尾只追加"路径） |
| **C-2** | **🔴 阻塞**：`XfPrecondVtable` 的**双版本门是严格相等** ⇒ 裁定 4 的"version < 2 时不读 `applyRaw`"分支**永不可达** | `src/Linalg/Precond/Precond.cpp` 的 `XfPrecond_RegisterVtable` 内：`vt->structSize != sizeof(XfPrecondVtable)` ⇒ `XF_BAD_PARAM`；`vt->version != kVtableVersion` ⇒ `XF_BAD_PARAM`（`kVtableVersion == 1`） | 裁定 4 的**核心安全条款**（"旧插件不被越界读取"）在现门下**由"拒绝登记"实现，而非由"读 version 分支"实现** ⇒ 措辞与机制不符 | §6 未决项 1（三个方案 + 推荐） |
| **C-3** | 🟠 需裁定：`XfFallbackReason`（`Backend.h`，冻结枚举）**没有**"迭代路径上预条件器失效"的成员 | `XfFallbackReason` 的 6 个值：`NONE/MEMORY/FILL/SINGULAR/NO_CONVERGE/ABI`；其中 `NO_CONVERGE` 的注释明写"**直解**后端自述不可用" | `XfIterReport.fallbackReason` 无对应取值 ⇒ 降级原因**写不出**（裁定 4.3 要求报告含"降级原因"） | **末尾追加** `XF_FALLBACK_PRECOND = 6`（枚举值追加**不改结构体布局** ⇒ ABI 安全）；或本族自定义枚举（代价：两份"降级原因"词汇） |
| **C-4** | 🟠 需改文档：预条件施加是**场级**，而 Krylov 工作向量**不是场** | `Precond.h` 的 `XfPrecond_Apply(const XfPrecond*, XfField, XfField)`；`Core/Field.h` 明令"其它层调用 `XfField_BindData` 等于**伪造一个场**" | ⇒ `Precond.h` **必然**要改（追加 `applyRaw` 槽 + 公共裸入口）⇒ 这不是可选项，是裁定 4 的必要配套 | 照 §2.1.2 追加（**末尾只追加**路径）⇒ 需 ABI 快照更新（条目**只增不改**） |
| **C-5** | 🟠 需裁定：`ILL_COND` 的**严重级与用法不匹配** | `Sparse.h` rev4："对称性声明与矩阵结构矛盾返回 `XF_LINALG_ILL_COND`"；`Status.h` L2 #3 = **FATAL**（裁定 3 确认以 `Status.h` 为准） | "矩阵不是 SPD"用 `ILL_COND` ⇒ 调用方**丢弃整个 Analysis**（惩罚过重） | 本族**不用** `ILL_COND`，改用 `XF_LINALG_SHAPE`（§2.6）⇒ **与 `Sparse.h` 口径分叉**，需负责人登记该分叉 |
| **C-6** | 🟡 观察：两份报告**字段重叠** | `Sparse.h` 的 `XfSolveReport` 与本族 `XfIterReport` 同名字段：`status`/`iterNums`/`fallback`/`residNorm`/`residRelative` | 同名指标若口径不同 ⇒ 跨路径比较得到互相矛盾的数字 | 口径**逐字对齐**（§2.3 已逐字段写明）；`XfIterReport` **不带** `factorBytes`/`factorNums`（直解专属） |
| **C-7** | 🟡 观察：`Sparse.h` 与 `Precond.h` 的 `XF_LINALG_PRECOND_APPLIC` **双定义** | `Status.h` L2 #7 与 `Precond.h` 各定义一次（同名同替换 ⇒ C++ 合法），但**注释不同** ⇒ 语义漂移风险 | `Iter.h` 若第三次定义 ⇒ 漂移面再扩一层 | `Iter.h` **只 include `Status.h`**、**不重复定义**任何状态码 |
| **C-8** | 🟠 需改文档：`Precond.h` 头注承诺的"**末尾只追加**…老实现填 NULL 即可"与 `structSize` 严格相等门**不自洽** | `Precond.h` 的 `XfPrecondVtable` 头注"末尾只追加" vs `structSize` 必须 == `sizeof(XfPrecondVtable)`（**追加即改 sizeof ⇒ 旧实现立即被拒**） | 头注承诺的机制在结构体增长时**当场失效** ⇒ 插件作者会按头注写出**装不进去**的 vtable | 追加 `applyRaw` 时**同步订正头注**：明确"结构体增长 ⇒ 旧 vtable 的 `structSize` 不等 ⇒ **被登记拒绝**（大声拒绝，不是静默）" |
| **C-9** | 🟠 需裁定：`valueKind` 错配（F64 矩阵 + F32 场）**无既有码** | `Sparse.h`/`Oper.h` 的失败矩阵均未列；`Core/Field.h` 的 `XfField_View` 会回传 `valueKind` ⇒ 错配**可检测** | TC-19 无判据可依 | 纳入 §6 未决项 6（建议 `XF_LINALG_SHAPE`） |
| **C-10** | 🟡 观察：G10（`tools/deadopts.py`）**约束新头的字段集** | `tools/deadopts.py` 规则 DO01–DO03："公共结构体字段 / 函数形参 / 被丢弃的字段访问「**写了从不读**」" | `XfIterOpts`/`XfIterReport` 的**每个字段都必须被实现真实读取**，否则判红（或登记） | ⇒ 支撑了 §2.2 砍掉 `reuseSolution`/`memoryLimitBytes`/`fillLimit` 的决定 |
| **C-11** | 🟡 观察：`applyRaw` 的**原地语义**未定义 | `Precond.h` 的 `XfPrecond_Apply` 要求"调用方**保证可原地**"（部分实现不允许） | Krylov 的工作向量常需原地（`z` 覆盖 `r`）⇒ 两通道的 in-place 口径**必须一致**，否则用户 vtable 会两套行为 | 建议**允许** in-place（与 `XfPrecond_Apply` 同口径），并在 `XfPrecondApplyRawFn` 的注释里写死 |

---

## 6. 留给负责人裁定的未决项（逐条，含本报告的倾向与后果）

| # | 未决项 | 阻塞对象 | **本报告的倾向** | 不裁的后果 |
|---|---|---|---|---|
| **1** | **🔴 `XfPrecondVtable` 的双版本门怎么改？**（裁定 4 的 `version` 语义在现门下不可实现） | `applyRaw` 槽落地 + TC-13/TC-14/TC-15 | **方案 A（推荐）**：**保留严格相等门**（`structSize == sizeof`、`version == kVtableVersion`），追加 `applyRaw` 后把 `kVtableVersion` 由 1 提到 2 ⇒ **v1 表在登记时被大声拒绝**（`XF_BAD_PARAM`）⇒ "旧插件不被越界读取"由**拒绝**实现；**再在唯一解引用 `applyRaw` 的函数里加一道防御**（`version < 2` ⇒ 不读）⇒ 裁定 4 的字面条款也成立。**方案 B**：把门放宽为"区间 + 布局长度"（接受 v1/v2，`structSize` 改为"生产者实际填的字节数"）⇒ v1 插件继续可用，但**要改 `Precond.h` 的 `structSize` 文档 + `Precond.cpp` 的两处门**，且**放弃"杜绝静默错配"的大声拒绝纪律**。**方案 C**：不动门，`version` 只作文档 ⇒ 裁定的"version 第一次有了用途"落空 | 裁定 4 的核心安全条款**无法按字面实现** ⇒ 冻结头起草者要么擅自改门、要么写出一条**永不可达**的分支（⇒ 变成死代码，且 G10 可能判红） |
| **2** | **`XfIterOpts` 带不带 `kind`？**（裁定 4.3 的字段清单里没有它） | 冻结头字段表 | **带**。理由：`XfSolverKind` 是跨族共享词汇（裁定 4.2），其中有 **4 个 Krylov 值**；不带 `kind` ⇒ 另 3 个值**没有执行入口** ⇒ 枚举半悬空。取值域限定为 Krylov 子集；非 Krylov 值 ⇒ `XF_BAD_PARAM`，未实现的 Krylov 值 ⇒ `XF_NOT_IMPLEMENTED` | 草案要按**裁定 4.3 的 5 字段**写，还是按**加 `kind` 的 6 字段**写 ⇒ 起草者只能猜；猜错 ⇒ 后续加 `kind` 又是**破坏性变更**（ABI 已打 tag） |
| **3** | **裁定 4.3 的"是否复用上一解"是独立字段还是 `initPolicy` 的别名？** | `XfIterOpts` 字段表 | **合并为一个 `initPolicy`**（`XF_ITER_INIT_ZERO` / `XF_ITER_INIT_PREV_SOLUTION`）。理由：两者语义重复 ⇒ 两个字段必有一个"写了从不读" ⇒ **G10 判红**（C-10） | 起草者可能写两个语义重叠的字段 ⇒ 门禁判红 ⇒ 返工 |
| **4** | **`iterativeTol` 的量纲问题**：`‖b‖=0` 时用**绝对**残差 ≤ 同一个**无量纲**的 `iterativeTol` | 收敛判据的头注 | **照裁定实现**（不擅自改判据），并在头注写明"该分支下 `iterativeTol` 被当作**绝对残差阈值**，与 `residRelative` 的无量纲语义**不同**"。同时在报告里用 `residNorm`（绝对）+ `residRelative`（相对）两个字段分别呈现 ⇒ 调用方不会混用 | 头注含糊 ⇒ 调用方误以为 `iterativeTol` 永远是相对比 ⇒ 在 `‖b‖=0` 的问题上把绝对阈值当相对阈值用 |
| **5** | **`XfIterReport.fallbackReason` 的取值域**（C-3） | 报告字段 | **末尾追加** `XF_FALLBACK_PRECOND = 6` 到 `Backend.h` 的 `XfFallbackReason`（枚举值追加**不改布局** ⇒ ABI 安全），语义 = "预条件器不适用于本路径，退回无预条件运行" | 报告的"降级原因"**写不出** ⇒ 降级不可审计 ⇒ 违反 `Backend.h` 文件头"降级必须可查，而不是可猜" |
| **6** | **"矩阵非 SPD"与"长度/值型错配"各用哪个码？** | 失败矩阵 | **都用 `XF_LINALG_SHAPE`**（其 `Status.h` 文档已是"不满足**调用方前提**"；`Oper.h` 的长度错配先例同族）⇒ **不新增状态码**（裁定 1 精神）。⚠ 备选：`XF_BAD_PARAM`（语义泛）或**新增** `XF_LINALG_APPLIC`（语义最准但要加码） | 冻结头的失败矩阵**写不出这三行** ⇒ 实现方自选 ⇒ 调用方按头写不出正确错误处理 |
| **7** | **失败时 `report` 写不写？** | §4.4 | **失败时一个字节都不写**（`00 篇 §1.3`）⇒ 代价是 `NO_CONVERGE` 时调用方拿不到"迭代了几次、残差多少"；若负责人认为 `NO_CONVERGE` 作为**可诊断数值结果**需要报告数据 ⇒ 允许**仅此一码**写 `report`（并写明 `converged = 0`） | 调用方与实现方对"`report` 在失败后的内容"的预期不一致 ⇒ 读到**上次调用的旧值**并误读成本次结果（`Sparse.h` 的 CS-13 同款歧义） |
| **8** | **新头的实现/桩归谁、什么时候出？** | 冻结头能否通过 G11/P005 门禁 | 冻结头**必须**同批产出 `src/Linalg/Iter/Iter.cpp`（或 `Stub.cpp`）＋ `src/CMakeLists.txt` 的 L2 段接线（`tools/plancheck.py` P005 镜像 + `tools/gen_stub.py --check` 逐字节一致）⇒ 建议**与冻结头同批**（否则头冻结了但门禁红，CI 不可用） | 头冻结 ⇒ 门禁判红（G11 桩过期 / P005 无镜像）⇒ **CI 长期红** ⇒ 头冻结等于自伤 |

---

## 附录 A · 出处索引（本报告引用的全部落点）

**裁定与台账**
- `docs/DEFECTS/D-05-l2-directsolve-contract-rulings.md`：**裁定 1**（失败矩阵对账）、**裁定 2**（删随机对称性抽查）、
  **裁定 3**（`ILL_COND` = FATAL）、**裁定 4**（新头 / 预条件显式参数 / vtable `applyRaw` / `version` = 布局版本）、
  **裁定 5**（CS-01 收敛度量、CS-05/06 `fillLimit`、CS-07 降级、CS-10 错配码、CS-11 `x` 写入范围与初值策略、
  CS-12 因子复用、CS-13 报告写入时机、CS-14 初值）、**裁定 6**（实施顺序 + GATE-UNI acceptance 修正）。
- `docs/DEFECTS/README.md`：**经验 2**（自己写的探针替自己的 bug 作证 ⇒ 独立 oracle）、**经验 5**（测试数据会退化 ⇒ 三问顺序）。
- `docs/DEFECTS/evidence/l2_directsolve_spec.md`（**只读，本报告不重复**）：CS-01…CS-14、C-01…C-13 判据、§4.1 接线纪律、§6.3 待裁项。
- `docs/BACKLOG/queue.json`：`ITER-CONTRACT`（owns / readScope / acceptance / acceptCriteria / blockedBy）、`GATE-UNI`（1e-10 容差口径）、`EIGEN`（"禁止静默退回"纪律）。

**公共头**
- `include/XF/Linalg/Sparse.h`：`XfSolverKind`（6 值）、`XfSolverOpts`（`iterativeTol` 默认 1e-8、`fillLimit` 直解专属）、
  `XfSolveReport`（`residNorm` = 2-范数、`factorBytes`/`factorNums` 直解专属、`fallback` 位）、
  `XfMat_Solve` 的失败矩阵（rev4 补写 5 个码）、`XfMat_Solve` 的 `@note`（`XF_ITER_PCG` ⇒ `XF_NOT_IMPLEMENTED`；
  "求解失败绝不清零解向量"；`factorBytes` = 内存归因主指标）、头注的"对称性只由调用方声明"。
- `include/XF/Linalg/Precond.h`：`XfPrecondKind`（`XF_PRECOND_NONE` = 对照用）、`XfPrecondOpts`（`memoryLimitBytes`）、
  `XfPrecondVtable`（`structSize`/`version` 双版本门、"末尾只追加"头注）、`XfPrecondApplyFn`（**场级**）、
  `XfPrecond_Apply`（"允许原地"）、`XfPrecond_RegisterVtable`（"版本号不符 ⇒ 拒绝登记"）、
  `XfPrecond_AskVtable`（"内建族恒可用"）、失败矩阵块。
- `include/XF/Linalg/Backend.h`：`XfBackendSolveFn`/`XfBackendFactorizeFn`（**槽签名冻结在 `XfSolverOpts`/`XfSolveReport`**）、
  `XfBackendDesc`（槽集已冻结）、`XfBackendCaps.krylovSupport`、`XfFallbackReason`（6 值）、`XfFallbackPolicy`、
  文件头"降级必须可查，而不是可猜" + "奇异默认不降级"。
- `include/XF/Linalg/Oper.h`：`XfMat_SpMV` 的失败矩阵（`XF_LINALG_SHAPE` 先例）、`XfMat_CheckSymmetry`（对称性校验归属）。
- `include/XF/Core/Status.h`：L2 段 **11 个码**（#1–#11）+ Core 段 #1–#8 + `XF_SUCCEEDED`（"MILD ≠ 成功"）。
- `include/XF/Core/Field.h`：`XfField_View`（只读/检查通道）、`XfField_ViewMut`（可写/计算通道）、
  `XfField_BindData`（"只应由拥有层（L4）调用"）、未绑定 ⇒ `XF_STALE_HANDLE`。
- `include/XF/Core/Mem.h`：`XfArena_Alloc`（配额不足 ⇒ `XF_OOM`）、"禁裸 new/delete"、"Arena 只支持整体释放"。
- `include/XF/Core/Entity.h`：`XfField`/`XfMat` 不透明句柄、`XfValueKind`。
- `include/XF/Math/Value.h`：`XfTolSet.resFrac`（"求解残差相对容差 [–]（默认 1e-8，**与 Sparse.h 一致**"）、
  `XfScalar_IsFinite`（"任何产生 NaN/Inf 的运算路径都必须在此类判定处拦下并报 `XF_OVERFLOW`"）。

**实现与测试（本报告只读）**
- `src/Linalg/Precond/Precond.cpp`：`XfPrecond_RegisterVtable` 的两处门（`structSize` 严格相等、`version` 严格相等）、
  `kVtableVersion`（= 1）、`BuiltinTable`（"内建族**不经 vtable 通道**构造" ⇒ `apply`/`applyRaw` 是安全桩）。
- `tests/Framework/Assert.h`：`XF_ASSERT_*` 全族、`XfTest::BadEnum`（"编译纪律会悄悄地把负路径测试挡在门外"）、
  `XF_ASSERT_NEAR`（显式检查 NaN/Inf）。
- `tests/Unit/Linalg/TestPrecond.cpp`：盒式头六段形态、`XF_REQUIRE_ST` 宏、"M 由外部反演得到（对拍而非自证）"的测量路径、
  "A 取预条件器实际消费的那一半"与"全存储非退化判据"的区分。
- `tests/CMakeLists.txt`：目标命名（`xf_tests_linalg_*`）、链接（`xf_linalg xf_math xf_core`）、
  `add_test(NAME unit_linalg_*)` + `TIMEOUT 900`、门禁目标（`gate_abi`/`gate_plancheck`/`gate_stubcheck`/`gate_deadopts`/`gate_ghostapi`）。

**门禁（对本头的直接约束）**
- `tools/deadopts.py`（G10，DO01–DO03）：公共结构体字段"写了从不读" ⇒ 字段集必须最小（§2.2、§5 C-10）。
- `tools/plancheck.py`（P004 盒式头 / P005 头↔实现镜像）：新头须有镜像实现或桩。
- `tools/gen_stub.py --check`（G11）：桩与公共头逐字节一致。
- `tools/abi.py --check`：ABI 快照条目**只增不改**。
- `tools/depscan.py`（D001 依赖向上）：**禁** include L4 的 `XF/Field/Field.h`（取数走 L0 的 `XfField_View`/`ViewMut`）。

---

## 附录 B · 本次核对的证据与未做的事

**已核对（实读，非二手引用）**：
`include/XF/Linalg/{Sparse,Precond,Backend,Oper}.h` 全文；`include/XF/Core/{Status,Field,Mem,Entity}.h` 全文；
`include/XF/Math/Value.h` 的 `XfTolSet`/`XfScalar_IsFinite` 段；`docs/DEFECTS/D-05-…md` 全文；
`docs/DEFECTS/README.md` 全文；`docs/DEFECTS/evidence/l2_directsolve_spec.md` 全文；`docs/DEFECTS/evidence/README.md`；
`docs/BACKLOG/queue.json` 的 `ITER-CONTRACT`/`DENSE-*`/`KRYLOV-RESEARCH`/`GATE-UNI` 条目；
`src/Linalg/Precond/Precond.cpp` 的 `BuiltinTable` 与 `XfPrecond_RegisterVtable` 段（**符号名引用**）；
`tests/Framework/Assert.h` 全文；`tests/Unit/Linalg/TestPrecond.cpp` 的盒式头与前 80 行；
`tests/CMakeLists.txt` 的 L2 段与门禁段；`src/Linalg/**` 目录清单（`Solve/Solve.cpp` 在飞）。

**未做的事（明确声明）**：
❌ 未写 `include/XF/Linalg/Iter.h`（**冻结头是负责人职责**，ADR-0016）；❌ 未改任何已有公共头（含 `Precond.h` 的 `applyRaw` 追加）；
❌ 未改任何 `src/**`（含 `src/Linalg/Solve/`、`src/Linalg/Ordering/Ordering.cpp` 两个**在飞**文件）；
❌ 未改 `tests/**`、未改 `tools/**`、未改任何 `CMakeLists.txt`；
❌ **未构建、未跑 ctest**（无实现可测；本报告是契约文档）；
❌ 未裁定任何契约缺口（只提建议，**决策权在负责人**）；
❌ 未重复前一份调研（`l2_directsolve_spec.md`）的 14 条缺口与 13 条判据（分工见 §0.4）；
⚠ 临时文件：无（本次未生成任何临时文件；`build/` 未被写入）。

**引用纪律**：对**在飞文件**（`src/Linalg/Solve/`、`src/Linalg/Ordering/Ordering.cpp`）一律用**符号名**引用，未写行号；
对**冻结头**同样以符号名为主（行号会随 rev 漂移，前一份调研已实证"引用有时效"）。
