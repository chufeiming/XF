# D-05 — L2 直解器/Krylov 落地的契约裁定（2026-10-20）

> **来源**：`docs/DEFECTS/evidence/l2_directsolve_spec.md`（KRYLOV-RESEARCH 组员的调研，
> 440 行，14 条契约缺口 CS-01…CS-14 + 13 条用例设计 + 失败矩阵一致性检查）。
> **裁定人**：项目负责人（主窗口）。**组员无权改判据**；本文件每一条都是负责人裁定。
> **本文件不新增任何公共入口**，但**改了一个冻结头的失败矩阵与两条自相矛盾的说明**
> （`include/XF/Linalg/Sparse.h` rev4，**纯文档修正**：接口签名不变、ABI 条目数不变）。

---

## 0. 先更正我自己的两处 brief 错误（组员查出来的）

我在给该组员的 brief 里写了两句**不成立**的前提，组员查证后当场纠正，**纠正得对**：

| 我写的 | 实况 |
|---|---|
| "`depscan` 的 D002/D003 是同层依赖规则" | **错**：D002/D003 是**目录扇出阈值**（软 12 / 硬 20），同层依赖由 **D001** 管；实测 `src/Linalg` 各子目录仅 1–2 文件，新增子目录不触发 |
| "`fillLimit` 与 `maxIter` 的优先级未定义" | **错**：字段注释已划清作用域（`fillLimit` 只对直解法、`iterativeMax` 只对迭代法），**不是缺口**；"失败时 x 保持原值"也已被契约覆盖 |

⇒ **教训（已并入 `docs/DEFECTS/README.md` 的用法）**：给组员的 brief **不要替它先下结论**；
凡是我没亲自读过的字段与规则，brief 里只能写"去查"，不能写"是 X"——
**错误的 brief 比没有 brief 更坏**（它会把组员带进错误的预设）。

---

## 裁定 1（CS-02 / CS-10）：`Sparse.h` 的失败矩阵**漏写**了 5 个已存在的码 ⇒ 补写（已实施，rev4）

### 事实（负责人亲自复核）

`include/XF/Core/Status.h` 的 L2 段**早已定义**：

| 码 | 号 | Status.h 原文注释 |
|---|---|---|
| `XF_LINALG_SINGULAR` | 1 | 直解遇零/近零主元，LU 分解失败 |
| `XF_LINALG_NO_CONVERGE` | 2 | Krylov/AMG 迭代未达容差 |
| `XF_LINALG_ILL_COND` | 3 | 病态：条件数超阈值，解已不可信（FATAL） |
| `XF_LINALG_FILL_EXCEED` | 6 | 预估填充 nnz(L) 超上限 |
| `XF_LINALG_NO_BACKEND` | 8 | 无可用求解后端 |
| `XF_LINALG_BACKEND_CAP` | 9 | 已注册后端不满足请求的能力约束 |

而 `Sparse.h` 的 `XfMat_Solve` @return 只承诺 `BAD_PARAM` / `NO_CONVERGE`，
`XfMat_Factorize` 只承诺 `OOM` ⇒ **队列项 GATE-UNI 的判据「奇阵必须报
`XF_LINALG_SINGULAR`」在冻结契约下不可满足**（这是 CS-02）。

### 裁定：**矩阵是漏写，不是「禁止使用」**

三条独立证据指向"漏写"：

1. `Status.h` 里 `SINGULAR` 的注释就是"直解遇零/近零主元，LU 分解失败"——**正是本入口的场景**。
2. `Backend.h` 的 `XfFallbackPolicy.onSingular`（**默认 0**）与 `XF_BACKEND_WHY_*` 理由码
   **早已按「奇异可降级」设计** ⇒ 契约早就假定奇异是可处理的结果，不是禁止发生。
3. `XfMatDesc` 的 rev3 注释里有同一族的自证纪律：错报不如大声拒绝，但**"大声拒绝"要有码**。

⇒ 补写 `Sparse.h` 的两个失败矩阵（**纯文档**）：`Solve` 增 `SINGULAR` /
`FILL_EXCEED` / `NO_BACKEND` / `BACKEND_CAP` / `STALE_HANDLE` / `ILL_COND`；
`Factorize` 增 `FILL_EXCEED` / `SINGULAR` / `NO_BACKEND`。
**状态码一个不加**（`Status.h` 不动 ⇒ ABI 段内编号不变），
**入口签名一个不改** ⇒ `abi.py --check` 条目数不变。

---

## 裁定 2（CS-08）：删除「随机向量对称性抽查」——它违反确定性纪律，且与同段自相矛盾（已实施，rev4）

`Sparse.h` 原说明段（rev3 原文）：

> **对称性只由调用方声明，不由本层推断**：…故本层在 `XfMat_Solve` 前做一次
> **代价可忽略的随机向量对称性抽查**（O(nnz)，1e-3 抽样）并在偏差超阈值时报
> `XF_LINALG_ILL_COND`。

**同一段里两句话互相打脸**：先说"不由本层推断"，后说"本层做抽查"——**抽查就是推断**。

更要命的是**随机抽样与 XF 的核心纪律冲突**：`23 篇 §3` 要求同一输入**逐位相同**；
而随机抽样点不同 ⇒ 同一个矩阵在两次求解里可能一次通过、一次报 `ILL_COND`
⇒ **求解结果不可复现**。XF 宁愿让用户犯"声明错"的错，也不接受**不可复现**的防御。

⇒ **裁定**：删除抽样；对称性**只由调用方声明**；显式校验由 `Oper.h` 的
`XfMat_CheckSymmetry`（**确定性**、调用方按需自行调用）承担；本层不自动做。
**反向风险登记**：声明错仍会得到"看起来合理但错误的结果"——但这是**契约的明示责任**
（声明由调用方给出），比"不可复现的自动防御"更可控。

---

## 裁定 3（CS-09）：`XF_LINALG_ILL_COND` 的严重级以 `Status.h` 为准（FATAL）

`Status.h` 写 **FATAL**，`04 篇` 写 **SERIOUS**。⇒ 以 `Status.h` 为准：
**状态码表是 ABI 面**（对外契约），`04 篇` 是设计文档（可修订）。
理由：病态解**不可信**（Status.h 原注释："解已不可信"）⇒ 必须让调用方**显式**处理
⇒ 严重级高是安全的默认。⇒ `04 篇` 需补一句对齐（登记为 04 篇修订项 `D-05-R1`）。

---

## 裁定 4（CS-03 / CS-04）：预条件器通道 ⇒ **新建 `Linalg/Iter.h`**，不改 `XfSolverOpts`

### 4.1 为什么不能把预条件器加进 `XfSolverOpts`

`Sparse.h` rev3 的自述里写死了本项目的纪律：

> ⚠ 该追加需在**下一次 ABI 快照生成前**合入；**快照一旦入库打 tag，
> 再动 `XfMatDesc` 即为破坏性变更**。

ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（2466 条）**已入库打 tag** ⇒
**在 `XfSolverOpts` 末尾追加 `precond` 字段 = 破坏性变更**，不允许。
（`structSize` 首字段会让旧调用方被大声拒绝，但那是**运行时拒**，不是 ABI 兼容。）

### 4.2 为什么不能新建一个 `XfIter_Solve` 而把 `XF_ITER_PCG` 留在 `Sparse.h` 里"两处都有"

`XfSolverKind` 是**跨族共享的算法族词汇**（`Backend.h` 的 `XfBackendDecision.kind` 也用它）
⇒ 枚举项**留在** `Sparse.h` 是对的；**执行入口**归新头。
⇒ `Sparse.h` 的 `XfMat_Solve` 对 `kind == XF_ITER_PCG` 明确返回 `XF_NOT_IMPLEMENTED`
并在 @note 写明"PCG 走 `Linalg/Iter.h`" ⇒ **不伪装成功，也不静默改跑别的算法**。

### 4.3 裁定内容（`Linalg/Iter.h` 的骨架，负责人起草）

- 新头 `include/XF/Linalg/Iter.h`（L2，Krylov 族），冻结内容：
  - `XfIter_Solve(arena, mat, rhs, x, const XfPrecond* precond, const XfIterOpts* opts, XfIterReport* report)`
    ——**预条件器是显式参数**，不放进选项结构体（选项结构的通道已冻结）。
  - `XfIterOpts`：`structSize` 版本化 + 迭代上限 + 相对残差容差 + 初值策略 + 是否复用上一解。
  - `XfIterReport`：迭代数、最终残差（绝对/相对）、是否收敛、预条件器族、降级原因。
- **`XfPrecondVtable` 末尾追加 `applyRaw` 槽**（裸缓冲通道）+ **`version` 语义明确为「布局版本」**：
  host **先读 `version`**，`version < 2` 时**不读** `applyRaw` ⇒ 旧插件的 vtable 不被越界读取。
  ⚠ 这正是 `version` 字段存在的意义，而它此前**从未被读取**（G10 抓出的真实缺陷）⇒
  本裁定让 `version` **第一次有了用途**，与已裁定的「注册入口必须校验版本号」一致。

---

## 裁定 5（CS-01 / CS-05 / CS-06 / CS-07 / CS-10…CS-14）：逐条定口径

| 缺口 | 裁定 |
|---|---|
| CS-01 收敛判据的度量 | **相对残差** ‖b−Ax‖₂ / ‖b‖₂ ≤ `iterativeTol`（默认 1e-8）；**‖b‖=0 时用绝对残差** ‖b−Ax‖₂ ≤ `iterativeTol`（避免 0/0）。容差来源必须在报告里能对回 |
| CS-05/06 `fillLimit` 后果与口径 | **契约不改**（`Sparse.h` 已定"因子 nnz(L) 的绝对上限"，`Ordering.h` 有 int64 版）。实现须：超限**报 `XF_LINALG_FILL_EXCEED`**（**不静默截断**），是否降级由 `Backend.h` 的 `XfFallbackPolicy.onFill` 决定 |
| CS-07 `Solve`/`Factorize` 降级语义 | 已写进 rev4：**`Factorize` 不降级**（失败由调用方决定改选项还是改走迭代），**降级只归 `XfMat_Solve`**，且降级必须置 `report->fallback = 1`。理由：把降级藏进分解里会让报告指标不可信 |
| CS-10 错配码 | `XF_STALE_HANDLE` 等错配码**补进矩阵**（已实施，rev4） |
| CS-11 `x` 的写入范围 | `x` 长度**须 == 阶数**；求解器**整场写**（不做部分写）；**初值策略由 `Iter.h` 的 opts 显式声明**（零初值 / 上一增量解）⇒ 与 ADR-0026 的「分区独占写」相容（求解器 ctx-confined，并行时由调用方分片） |
| CS-12 因子复用 | `Factorize` 缓存**符号分解**（`reuseSymbolic == 1` 时复用位置集合，只重算数值）——与 `Sparse.h` 的"单增量成本降至约 1/3"承诺一致 |
| CS-13 `report` 写入时机 | **每次调用后覆盖，不累加**（与 `Eigen.h` 的报告纪律一致）；多次运行的对比由调用方自行保存 |
| CS-14 `x` 能否作迭代初值 | 由 CS-11 的"初值策略"统一回答：**可以，但必须显式声明**（否则按零初值） |

---

## 裁定 6：**实施顺序 = 先直接法，后 Krylov**

| 批次 | 项 | 前置 | 理由 |
|---|---|---|---|
| **第一批** | **L2-SOLVE-IMPL**（`Sparse.h` 的 `XfMat_Factorize` / `XfMat_Solve`，直解族） | 裁定 1（矩阵已补齐） | **零公共头改动**（签名与 `Backend.h` 的槽逐字一致）⇒ 不受 CS-03/CS-04 阻塞；且它是 GATE-UNI 对账的落地者 |
| **第二批** | **ITER-CONTRACT**（我出 `Linalg/Iter.h` 冻结头）+ **ITER-IMPL** | 裁定 4 | 需要新头 + vtable 扩展 ⇒ 公共头层的工作，排在后面 |
| 并行 | `OPER-HANDLE-IMPL`（`Oper.h` 的 8 个句柄级入口） | ADR-0025 已落地 | 独立于上面两条 |

**GATE-UNI 的 acceptance 同时修正**：原 acceptance 是 `bash tools/verify/hdrcheck.sh`
——**它只查头语法、不跑测试** ⇒ 判据不可执行。⇒ 改为「编译并运行对账测试 +
注册为 ctest 项」，判据「奇阵必须报 `XF_LINALG_SINGULAR`」在裁定 1 之后**才可满足**。

---

## 附：本轮集成验证实测（负责人亲自跑）

| 项 | 结果 |
|---|---|
| `unit_linalg_precond` | **asserts=404 failed=0**（接真 Sparse 后；判据①恒等式 + 新增非退化判据 + vtable 版本门 1/1 + 替换释放 0→1 + `reuseSymbolic` 两路径可区分） |
| `unit_linalg_sparse` | 1103 断言 0 失败（私有头收敛后**数值逐位不变**：SpMV 对拍 max\|Δ\| = 0.000e+00） |
| G9 `ghostapi --check` | 判红 **0** 处；层内接缝 23 处；已登记 0 处 |
| G10 `deadopts --check` | 违规 **0** 处；已登记 15 处；`--strict` 退出码 1；`--selftest` 退出码 **0** |
| `gate_counterexamples` | asserts=105 failed=0（新增 `L001p` 私有头正反例） |
| ctest | 18 项 17 绿（唯一红 = 在飞组员的 `Eigen.cpp` 盒式头 P004） |
| ABI | 2466 条一致（`Sparse.h` rev4 纯文档修正后**仍一致**） |
