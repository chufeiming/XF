# `GATE-SOLVER-CODE-PROMOTION` 方案对比报告 —— 09 篇 §7.6 的 **8 个「拟增码」最终去向**

> **本报告只出方案对比，不代裁**（裁定权在负责人）。
> 来源：`docs/DEFECTS/D-10-dense-rulings.md` **裁定 104**（按符号名搜「裁定 104」定位，`:2554-2567`）·
> 上一轮对账证据：`docs/DEFECTS/evidence/solver_seg_table_reconcile.md`（241 行）。
> 队列项：`docs/BACKLOG/queue.json:4033`（`GATE-SOLVER-CODE-PROMOTION` · `status=in-flight` · `owns=["docs/DEFECTS/evidence/solver_code_promotion.md"]`）。
> **交稿快照时间：2026-10-20 19:36:23 +0800**。
>
> ⚠ **本项未改任何源文件**：未改 `include/` / `src/` / `tests/` / `tools/` / `txt/` / `docs/BACKLOG/queue.json` /
> 裁定文档；未 `git add` / `commit` / `push`。**仓内新增的唯一文件 = 本报告**（未跟踪 ⇒ 未 `git add`）。
> 全部实验在 **`build/` 下的副本树**上做（已 gitignored）。
>
> ⚠ **行号会漂**：`txt/XF/09_…md` 与 `txt/XF/00_…md` 在本报告写作期间**被另一路权工作者并发改动**
> （`DOC-CONTRACT-5-RESIDUAL`，裁定 104 解除其串行阻塞）。
> 实测：09 篇 **1605 行 → 1627 行**（mtime `2026-10-20 19:21:29`），本报告所有 09 篇行号均取自
> **19:36:23 的快照**，复核时请以「符号名 + 行号」双重定位。**12 篇 / 13 篇行号复核未漂**（见 §4）。

---

## 0. 一句话结论

> **8 个拟增码里，6 个是已登记码的同义重复（可合并、不必新增），2 个不重复（`NO_STEP` 已被仓内点名要新增；
> `ARCLEN_FAILED` 不重复但今天无人需要）**；且 **Solver 族 13 个公共头今天对 SOLVER 段码的承诺数 = 0**
> ⇒ **登记它们等于在一条无人走的路上新开一整套码** ⇒ 三条路径中，**「按需登记（只登 `NO_STEP`）」代价最低、分叉风险最小**，
> 「全部登记」会把 **6 组同一诊断**劈成两个码 ⇒ 宿主「按码分派」与「按 fault 分派」结论不一致。
> **登记路径另有 2 个硬约束**：`tools/abi.py` 的快照**不抓 `#define` 宏** ⇒ **不需要 ABI 重基线**（实测）；
> `src/Core/Service/Status.cpp` 的严重级**按逐码登记** ⇒ **MILD 码不同步登记 ⇒ 静默变 SERIOUS**（实测）。

---

## 1. 取证方法与实测摘要

### 1.1 命令（脚本全部落 `build/`，已 gitignored）

```
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p1.sh   # 码名命中分布 + Status.h 段核实
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p2.sh   # 全仓 XF_SOLVER_* 名字全集 vs 登记集
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p3.sh   # txt 悬空引用 + 族头失败矩阵行
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p4.sh   # 同义已承诺的原句 + 两个门禁的机制
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p5.sh   # 22 篇 B-13 + 门禁基线
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p6.sh   # SnapshotMain / 「空段」表述漂移
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p7.sh   # 码数对账 + 12/13 篇上下文
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_promo_p8.sh   # 报告前最终快照（打时间戳）
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_gate_run.sh   # 门禁场景 0-5（副本树）
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_gate_run2.sh  # 门禁场景 2''/4'/6（全新副本）
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_gate_run3.sh  # 场景 2''（RESERVED 锚点修正）
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_gate_run4.sh  # 场景 5'（作废路径 · 全新副本）
```

### 1.2 实测输出摘要（逐条，非目标值）

| # | 事实 | 实测 |
|---|---|---|
| E-1 | **权威侧 SOLVER 段 = 5 个码，段内序号 1–5，无空洞** | `include/XF/Core/Status.h:215-220`：`XF_SOLVER_NO_CONVERGE`(1) / `XF_SOLVER_STEP_CUTBACK_MAX`(2) / `XF_SOLVER_SNAPBACK`(3) / `XF_SOLVER_ENERGY_DIVERGE`(4) / `XF_SOLVER_COUPLE_NOT_CONV`(5)。`grep -c '^#define XF_SOLVER_' include/XF/Core/Status.h` = **5**；`grep -c 'XF_MAKE_STATUS(XF_SEG_SOLVER' …` = **5** ⇒ **新增只能从 6 起** |
| E-2 | **8 个拟增码在代码树里命中全 0** | 逐名 grep：`include/` **0** · `src/` **0** · `tests/` **0** · `tools/` **0**；只有 `docs/`（4–9 处，历史报告）与 `txt/`（1–3 处，09 篇）命中 ⇒ **未登记** |
| E-3 | **对照：5 个已登记码各命中 4 处** | 每个码恰好 `include` 1 + `src` 1 + `tests` 1 + `tools` 1 ⇒ 登记一个码的**最少联动面 = 4 个文件** |
| E-4 | **Solver 族头对 SOLVER 段码的承诺数 = 0** | `grep -rho 'XF_SOLVER_[A-Z0-9_]*' include/XF/Solver/ \| grep -v '_H$'` ⇒ **0 个不同名字**（`include/XF/Solver/` 下 `XF_SOLVER_` 的全部命中都是 `#ifndef/#define/#endif` **包含守卫**）⇒ **13 个族头没有一个承诺任何 SOLVER 段码**（含已登记的 5 个） |
| E-5 | **已登记 5 码全是「段内预留码」** | `tools/failmatrix.py:267-294` 的 `RESERVED` 表逐条登记 5 个 SOLVER 码；基线输出 `failmatrix: … 登记 11 处（别名 0 项、预留 11 项）` |
| E-6 | **SOLVER 段码 = 「制度性留空」是现行明文纪律** | `include/XF/Solver/Spectral.h:253`：「**SOLVER 段**码 = **制度性留空**（数值结果走 `XfStepOutcome` + `XfConvergeFault`，`09 篇 §7`）」；`include/XF/Core/Status.h:215-216`：「迭代达上限仍未满足准则（数值结果，非内核失败）」+「细节走 `XfConvergeFault`，**不入状态码**（`00 篇 §1.1`）」 |
| E-7 | **双通道的仓内成例只有「一码 + 一故障槽」** | `include/XF/Solver/Spectral.h:253-259`：「迭代未达容差**既**返回 LINALG 段的状态码 `XF_LINALG_NO_CONVERGE`**又**写 ctx 的故障槽（步进判定 + 结构化故障）⇒ 两条通道**并存、互不替代** ⇒ **该码不撤**」⇒ **一个码 + 一个故障槽**，**不是**三个通道 |
| E-8 | **严重级 = 逐码登记，default 兜底 SERIOUS** | `src/Core/Service/Status.cpp:151-178`：MILD 名单 = {`XF_NOT_IMPLEMENTED`, `XF_ELEM_NOT_SUPPORTED`, `XF_IO_UNSUPPORTED`}；FATAL 名单 = {`XF_OOM`, `XF_INVALID_DATA`, `XF_MESH_DUPLICATE`, `XF_MESH_NON_MANIFOLD`, `XF_LINALG_ILL_COND`}；`default: break;` ⇒ **返回 `XF_SEV_SERIOUS`** ⇒ **SOLVER 段 5 码全 SERIOUS 是 default 兜底、不是显式登记** |
| E-9 | **ABI 快照不抓 `#define` 宏** | `tools/abi.py:31-36`：`SIG_RE`（FN）/ `ENUM_RE`（EN）/ `FIELD_RE`（FL）三类正则；`snapshot()` 只输出这三类 + `# 头路径` 行 ⇒ **追加 `#define XF_SOLVER_*` 不改 ABI 快照 ⇒ 不需要 `--accept` 重基线**（对照裁定 103 的「+2」是**新增文件**情形，不是本情形） |
| E-10 | **`tools/snapshot/SnapshotMain.cpp` 的 `codes[]` 不含任何 SOLVER 码，且无门禁核对** | `tools/snapshot/SnapshotMain.cpp:53-63` 共 **29** 个码元素（`Status.h` 登记 60 码），`grep -o 'XF_SOLVER_[A-Z_]*'` ⇒ **无命中**（5 个已登记 SOLVER 码也不在）；`tools/*.py` **无一引用** `SnapshotMain`（只有 `CMakeLists.txt:149` 编译它）⇒ **登记 SOLVER 码不必改它**（但它 `:51` 自称「新增码必在此显形」，口径与现状不符 ⇒ 可登记为可选） |
| E-11 | **门禁基线（真树，19:2x）** | `python3 tools/failmatrix.py --root .` ⇒ **exit 0** · 扫描 63 个公共头（43 含矩阵块 / 20 无块）· 状态码登记表 **60 码** · 实现文件 20 个 · **0 处违规** · 告警 **1**（W003 1）· 登记 **11**（别名 0 / 预留 11）。`python3 tools/prose_matrix_check.py --root .` ⇒ **exit 0** · 对账 288 个入口 · **320 处差异**（PM001 **0** · PM002 **12** · PM003 1 · PM004 307） |
| E-12 | **`Status.h` 登记 60 码的口径对账** | `grep -c 'XF_MAKE_STATUS(' include/XF/Core/Status.h` = **61**（含 `:96` 的 `XF_MAKE_STATUS` 宏定义本身）⇒ **码 = 60** ✓ 与 `failmatrix` 的「登记表 60 码」逐字一致；其中 **SOLVER 段 5**。另有 **14 处（14 个码）**在别的公共头里以 `XF_MAKE_STATUS` **再定义一次**（`Elem/Eval.h`、`Linalg/{Backend,Eigen,Oper,Ordering,Precond}.h`、`Mesh/{Sew,Topology}.h`）—— ⚠ 但它们是 **`#ifndef` 条件编译守卫的「兼容副本」**（如 `Elem/Eval.h:91-93`、`Mesh/Topology.h:93-98`），**登记表在场时守卫自动失效**（裁定 153 ④）⇒ **不是额外的码**，只是同一批码的第二处出现 ⇒ 与「登记表 60 码」口径一致。⇒ 这也说明 `failmatrix` 认「公共状态面」的②路径（「已定义但未归档」的中间态）**目前为空** ⇒ 8 个拟增码若登记，**只需动 `Status.h` 一处**（无需在族头就地定义） |
| E-13 | **`XF_SEG_SOLVER`「空段」的表述已漂移（10 处）** | 03 篇:1179 / 04 篇:1548 / 08 篇:1176 / 08 篇:1421 / 08 篇:1518 / 11 篇:1508 / 12 篇:44 / 12 篇:1203 / 12 篇:1334 / 22 篇:234 —— 仍称 SOLVER 段（0x0008）「**为空段**」／「**当前均为空段**」⇒ 而它**已有 5 个码** ⇒ `22 篇 §5` B-13「必撞号」的推论**前提已失效**（`21 篇:141` 写「**曾**为空段」是历史 ADR，不算漂移） |
| E-14 | **另有一枚并行的 SOLVER 段取号提议** | `docs/DEFECTS/evidence/coupled_geom_code.md` 的 `XF_SOLVER_COSI_MODEL_FAIL` 明确写「**SOLVER 段第 6 号**」（该文件 `:152` / `:338`）⇒ ⇒ **6 号已被另一条在飞的公共面提议占住**（全仓命中 11 次，全在 `docs/DEFECTS/evidence/`） |

---

## 2. 逐码定性（8 个）

> **定性三档**：**【重复】** = 语义已被某个**已登记**码覆盖 ⇒ 可合并、不必新增；
> **【弱重复】** = 语义已被覆盖、但「段可路由」是唯一新增价值；
> **【不重复】** = 无已登记码覆盖其语义。
> 「今天哪些族头真的需要它」一栏 = **`include/XF/Solver/*.h` 的失败矩阵行 / `@return` / `@note` 里是否已承诺同义码**（grep 取证，E-4）。

| # | 码 | 语义（09 篇） | 严重级 | 与已登记 5 码重复/可合并？ | 今天哪些族头真的需要它（grep 取证） | 若登记 ⇒ 序号 | 联动面 |
|---|---|---|---|---|---|---|---|
| 1 | `XF_SOLVER_NO_STEP` | 步序非法（步序号不连续/引用未定义步） | SERIOUS | **不重复**（5 码全是数值结果类）⇒ **唯一被仓内点名要新增的码** | **`include/XF/Solver/Analysis.h`（`XfAnalysis_AskStep`）**：`@note` `:210-212` 逐字写「步序号不连续返回 `XF_MESH_NOT_FOUND`（步不是网格实体，故复用该码的「实体不存在」语义；**新增专用码需在 `Status.h` 的 SOLVER 段追加，见 `22 篇 §5` B-13**）」⇒ **仓内已明文要求新增专用码**。⚠ 该头 `@return` `:209` 却承诺「序号越界返回 `XF_BAD_PARAM`」、`@note` 承诺 `XF_MESH_NOT_FOUND` ⇒ **散文本身已分叉**（`prose_matrix_check` 的 PM002 `XF_MESH_NOT_FOUND` 1 处就是它） | **6** | 7 处（见 §2.2） |
| 2 | `XF_SOLVER_SPEC_MISMATCH` | `structSize` 或选项组合非法（如弧长已启用又指定位移控制） | SERIOUS | **弱重复** ⇒ 可与 **`XF_BAD_PARAM`** 合并（差在「段可路由」：`XF_BAD_PARAM` 注释是「参数非法（含空指针/越界/非法枚举）」，**不含「选项组合互斥」**） | **`include/XF/Solver/Analysis.h`（`XfAnalysis_AddStep`）** `@return` `:171-172` 逐字：「选项组合非法（如**已启用弧长又指定位移控制**）返回 XF_BAD_PARAM」⇒ **与本码语义逐字同义** ⇒ ⇒ **该码已被 `XF_BAD_PARAM` 覆盖** | 6（若登） | 同上 |
| 3 | `XF_SOLVER_TANGENT_SINGULAR` | 切线分解遇零/近零主元，**且**已由 `XfConvergeFault` 报告过 | SERIOUS | **重复** ⇒ 与 **`XF_MATH_SINGULAR`**（`Status.h:119`「奇异：矩阵不可逆/**退化切线**/零向量归一化」）+ **`XF_LINALG_SINGULAR`**（`Status.h:126`「直解遇**零/近零主元**，LU 分解失败」）**双重重叠** ⇒ **三码描述同一诊断** | **三个族头已在用 LINALG 段的奇异码**：`Solver/Coupled.h:212-213`「块矩阵非奇异失败返回 `XF_LINALG_SINGULAR`」· `Solver/Explicit.h:126-127`「质量矩阵缺秩返回 `XF_LINALG_SINGULAR`」· `Solver/Spectral.h:154-155`「质量矩阵缺秩（约束不足）返回 `XF_LINALG_SINGULAR`」⇒ ⇒ **登记本码 ⇒ 同一诊断两段两个码** ⇒ **分叉风险最高** | 6（若登） | 同上 |
| 4 | `XF_SOLVER_CUTBACK_EXHAUSTED` | 切割次数耗尽（**若走 `XfStepOutcome` 路径则不产生本码**） | SERIOUS | **重复** ⇒ 与**已登记的 `XF_SOLVER_STEP_CUTBACK_MAX`**（`Status.h:217`「步长二分达上限（无法再缩小）」）**高度重叠** ⇒ **同段两个码表达同一诊断** ⇒ 最有资格的「合并」候选 | **无族头需要**。`Analysis.h:190-191` 的 `@note` 逐字：「`XF_STEP_TERM_MAXCUTBACK` / `TERM_MININC` / `TERM_TOLERANCE` 都是**合法终止**：已提交增量的结果全部保留可读，调用方自行决定是接受部分结果续跑还是报错终止」⇒ ⇒ **切割耗尽 today 走 outcome，不走状态码** ⇒ **登记它 = 打开「数值失败进状态码」的口子** ⇒ 违 `Status.h:215-216` 与 `Spectral.h:253` | 6（若登） | 同上 |
| 5 | `XF_SOLVER_ARCLEN_FAILED` | 弧长法交叉点求解失败 | SERIOUS | **不重复**（与 `XF_SOLVER_SNAPBACK` 同族但不同义；与 `XF_MATH_NO_CONVERGE` 语义可映射） | **无族头引用**。`Solver/Nonlinear.h:191` `XfNewton_DetectSnapback` 的矩阵行只列 `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW` ⇒ **连已登记的 `SNAPBACK` 都没进矩阵** ⇒ 弧长族整体未落地（`failmatrix.py:281-286` 的登记结论同此：「弧长法 snap-back 判据尚未落地，L8 非线性/弧长族未实现」）⇒ **唯一「将来可能真需要、今天无人需要」的码** | 6（若登） | 同上 |
| 6 | `XF_SOLVER_DAMPING_INVALID` | 阻尼/黏性参数非法（非正、非有限） | SERIOUS | **重复** ⇒ 两个成分都已被覆盖：非正 ⇒ **`XF_BAD_PARAM`**；非有限 ⇒ **`XF_OVERFLOW`** | **`include/XF/Solver/Transient.h`**：`XfTransient_ApplyDamping` `:191-193`「参数非法返回 XF_BAD_PARAM」· `XfRayleigh_Fit` `:213-214`「标定结果出现非有限值返回 XF_OVERFLOW」⇒ ⇒ **已全覆盖** | 6（若登） | 同上 |
| 7 | `XF_SOLVER_ARCLEN_DISABLED` | 请求弧长但该步类型不支持 | **MILD** | **重复** ⇒ 与 **`XF_NOT_IMPLEMENTED`**（`Status.h:107`「未实现（骨架期显式声明，**MILD 级**）」）**语义完全重合** | **无族头引用**。`Transient.h:193`「本入口当前未实现 ⇒ XF_NOT_IMPLEMENTED（MILD）」就是同一件事的既有写法 | 6（若登） | 同上 + **MILD 名单**（E-8） |
| 8 | `XF_SOLVER_LINALG_FALLBACK` | 已降级到迭代法（**MILD**：结果通常仍可用） | **MILD** | **重复** ⇒ `Status.h:65` 的严重级注释逐字：「MILD = 可忽略的降级：如**近似求值回退**、格式回退到兼容模式」⇒ 「已降级到迭代法」正是「近似求值回退」同类 ⇒ 与 **`XF_NOT_IMPLEMENTED`** 语义重合 | **无族头引用**。且「降级」今天走**报告结构**：`Linalg/Sparse.h` 的 `XfSolveReport.fallback`（12 篇:42 列有）⇒ ⇒ 登记它 ⇒ **状态码 + 报告字段 + 严重级**三处表达「降级」⇒ 又一处分叉风险。⚠ 基线的 W003 1 处正是 `src/Linalg/Sparse/Csr.cpp:1061` 实返 `XF_OVERFLOW` 而其公共头矩阵未列该码 | 6（若登） | 同上 + **MILD 名单** |

### 2.1 重复性归总（**这是本报告的核心结论**）

| 档 | 码 | 数量 |
|---|---|---|
| **【重复】**（语义已被已登记码覆盖 ⇒ 可合并、不必新增） | `TANGENT_SINGULAR`（vs `XF_LINALG_SINGULAR` / `XF_MATH_SINGULAR`）· `CUTBACK_EXHAUSTED`（vs `XF_SOLVER_STEP_CUTBACK_MAX`）· `DAMPING_INVALID`（vs `XF_BAD_PARAM` + `XF_OVERFLOW`）· `ARCLEN_DISABLED`（vs `XF_NOT_IMPLEMENTED`）· `LINALG_FALLBACK`（vs `XF_NOT_IMPLEMENTED` 的「降级」语义） | **5** |
| **【弱重复】**（已覆盖，仅「段可路由」有新增价值） | `SPEC_MISMATCH`（vs `XF_BAD_PARAM`） | **1** |
| **【不重复】** | `NO_STEP`（**且仓内已点名要新增**）· `ARCLEN_FAILED`（不重复但今天无人需要） | **2** |

⇒ **6/8 可合并**；**真正值得新增的只有 `NO_STEP` 1 个**。

### 2.2 登记路径的**联动面清单**（每个码 **7 处**，逐文件）

| # | 文件 | 改什么 | 依据 |
|---|---|---|---|
| 1 | `include/XF/Core/Status.h` | SOLVER 段末尾追加 `#define XF_SOLVER_xxx XF_MAKE_STATUS(XF_SEG_SOLVER, N)`（**N 从 6 起**） | E-1 |
| 2 | `src/Core/Service/Status.cpp` | ① `kText*` 文本常量（`:125` 区）② 文本表 `case`（`:239-243` 区）③ **严重级表 `XfStatus_Severity`**（MILD 名单 `:159-163` / FATAL 名单 `:167-172`）—— ⚠ **MILD 的两个码不加入 ⇒ default ⇒ 静默变 SERIOUS**（E-8） | E-8 |
| 3 | `tests/Unit/TestCore.cpp` | 段/号断言表（`:139-143` 区）加 1 行（该表逐条钉住段号 ⇒ **ABI 级事实**） | E-3 |
| 4 | `tools/failmatrix.py` | `RESERVED` 预留码台账（`:267-294` 区）加 1 条 + **消零条件** | E-5 |
| 5 | `include/XF/Solver/<族>.h` | 该码**真正被承诺**的族头的**失败矩阵行 + `@return` 散文**（两者必须同改 ⇒ 否则多一条 PM002） | §5 场景 6 |
| 6 | `txt/XF/09_非线性与线性求解设计.md` | §7.6 拟增表 8 行 → 已登记表（换成权威序号）· 表下注「下半表 8 个码」措辞 · `:1075` 澄清段 · `:1463` §12 伪码 | §4 |
| 7 | `txt/XF/12_*.md` / `txt/XF/13_*.md` | 悬空引用（12 篇 3 处 + 13 篇 2 处） | §4 |

> ✅ **不需要动的**：`tools/abi.py` 的 ABI 基线（**实测**：快照只抓 FN/EN/FL，不抓 `#define` 宏 ⇒ **不需要 `--accept` 重基线**）·
> `tools/snapshot/SnapshotMain.cpp` 的 `codes[]`（实测：5 个已登记 SOLVER 码也不在里面，且无 python 门禁核对 ⇒ 可选）。
> ⚠ `CMakeLists.txt` / `src/CMakeLists.txt` / `tests/CMakeLists.txt` **不需要动**（不加头、不加文件）。

---

## 3. 三条路径对比（**给对比，不替负责人选**）

### 路径 甲：**全部登记**（8 码 → SOLVER 6–13）

| 维度 | 内容 |
|---|---|
| **代价** | 改 **7 类文件**（§2.2 的 1–7）+ 8 个族头矩阵行/散文 + 09 篇 3 处 + 12 篇 3 处 + 13 篇 2 处 ⇒ **约 25–30 处**。**不动 ABI 快照**（实测 E-9）⇒ 不需要接口 ABI 重基线，但**新状态码 ⇒ 须走接口评审**（裁定 104 已定性为公共面变更）。⚠ **6 号位与 `XF_SOLVER_COSI_MODEL_FAIL` 的「SOLVER 段第 6 号」提议冲突**（E-14） |
| **误用风险** | **最高**：6/8 是重复码 ⇒ **6 组同一诊断劈成两个码**（`XF_LINALG_SINGULAR`↔`TANGENT_SINGULAR`；`XF_SOLVER_STEP_CUTBACK_MAX`↔`CUTBACK_EXHAUSTED`；`XF_BAD_PARAM`↔`SPEC_MISMATCH`/`DAMPING_INVALID`；`XF_NOT_IMPLEMENTED`↔`ARCLEN_DISABLED`/`LINALG_FALLBACK`）⇒ 宿主「按码分派」与「按 fault 分派」**结论不一致**。⚠ `TANGENT_SINGULAR` 的 09 篇语义**自带**「**且**已由 `XfConvergeFault` 报告过」⇒ **两个通道表达同一诊断**（题面点名）；而仓内既有的双通道成例（`Spectral.h:253-259`）是「**一码 + 一故障槽**」⇒ 登记它变成「**SOLVER 码 + 已存在的 MATH/LINALG 码 + 故障槽**」= **三通道**（E-7）。⚠ `CUTBACK_EXHAUSTED` 直接违 `Status.h:215-216`「数值结果**不入状态码**」与 `Spectral.h:253`「SOLVER 段**制度性留空**」 |
| **可验证判据** | ① `grep -c '^#define XF_SOLVER_' include/XF/Core/Status.h` = **13**；② `grep -c 'XF_MAKE_STATUS(XF_SEG_SOLVER' include/XF/Core/Status.h` = **13**；③ `python3 tools/failmatrix.py --root .` ⇒ **0 处违规** · 登记 **19**（11 + 8）；④ `python3 tools/prose_matrix_check.py --root .` ⇒ **PM001 保持 0**（PM002 随矩阵/散文同步而变）；⑤ `tests/Unit/TestCore.cpp` 段/号断言 **+8 行**；⑥ `src/Core/Service/Status.cpp` 文本表 **+8 case**、MILD 名单 **+2** |

### 路径 乙：**全部作废**（8 码不进 `Status.h`）

| 维度 | 内容 |
|---|---|
| **代价** | 改 **09 篇 3 处**（表 8 行 + `:1075` 澄清段 + `:1463` 伪码）+ **12 篇 3 处** + **13 篇 2 处** = **16 处**，**全部在 `txt/`**。**公共面零改动**（`Status.h` / `Status.cpp` / `TestCore.cpp` / `failmatrix.py` / CMake / ABI 快照 **全不动**）⇒ **不需要接口评审**。⚠ 09 篇的 §7.6 要从「两部表」退回「单部表」⇒ 表下注 4 条注要重写 |
| **误用风险** | **最低**：不新增第二套码 ⇒ 不制造任何新的分叉。真实风险是**设计意图丢失**（弧长/阻尼/降级/切线的判据无处落）⇒ 若将来要登记，须重新评审 + 重新取号（**没登记就不占号** ⇒ 段内序号 6 以后仍可用）⇒ 须在裁定文档里**留档设计意图**，否则将来无人记得为何需要这 8 个码。⚠ 12 篇:1132 的 `@return` 承诺「未收敛返回某码」与 XF 制度（数值不收敛**不产生错误码**）冲突 ⇒ 作废路径**不能只换码名**，要改写散文 |
| **可验证判据** | ① `grep -rn 'XF_SOLVER_NO_STEP\|XF_SOLVER_SPEC_MISMATCH\|XF_SOLVER_TANGENT_SINGULAR\|XF_SOLVER_CUTBACK_EXHAUSTED\|XF_SOLVER_ARCLEN_FAILED\|XF_SOLVER_DAMPING_INVALID\|XF_SOLVER_ARCLEN_DISABLED\|XF_SOLVER_LINALG_FALLBACK' include/ src/ tests/ tools/` ⇒ **0 命中**；② `python3 tools/failmatrix.py --root .` ⇒ **exit 0 / 0 违规 / 告警 1 / 登记 11 / 登记表 60 码**（**与基线逐字相同**）；③ `python3 tools/prose_matrix_check.py --root .` ⇒ **320 处差异（PM001 0）不变**；④ ⚠ **副本删表后 5 个门禁 exit 全 0、数字与基线逐字相同（实测）⇒ 门禁完全不覆盖 `txt/` 里的码名 ⇒ `:1075` / `:1463` 两处残留悬空引用门禁不会报 ⇒ 必须人工同步改** |

### 路径 丙：**按需登记**（只登今天真有族头需要的）

| 维度 | 内容 |
|---|---|
| **代价** | 登记 **1 个**（`XF_SOLVER_NO_STEP` ⇒ SOLVER **6**）⇒ 改 **6 处公共面**（`Status.h` / `Status.cpp` 2 处 / `TestCore.cpp` / `failmatrix.py` RESERVED）+ **`Analysis.h` 2 处**（`XfAnalysis_AskStep` 矩阵行 + `@return`/`@note` 同改）+ 09 篇 3 处 + 12 篇 3 处 + 13 篇 2 处 ⇒ **约 14 处**。**不动 ABI 快照**（实测）。⚠ **6 号位仍与 `XF_SOLVER_COSI_MODEL_FAIL` 冲突**（E-14）⇒ 仍须走接口评审 |
| **误用风险** | **最低**：只新增 1 个**无重复**的码（`NO_STEP` 的语义在已登记 60 码里无对应物）⇒ 不产生新的双通道分叉。⚠ 留一个**未决口子**：其余 7 码的拟案继续以「拟增·未登记·序号作废」留在 09 篇（**这正是今天的现状**）⇒ 09 篇继续含未登记码名 ⇒ 读者需靠表下注的「均指拟增码」声明才不会误用（该声明在 `:1068-1070`） |
| **可验证判据** | ① `grep -c '^#define XF_SOLVER_' include/XF/Core/Status.h` = **6**；② `grep -rn 'XF_SOLVER_NO_STEP' include/` ⇒ **≥ 2**（`Status.h` + `Analysis.h` 矩阵行）；③ `python3 tools/failmatrix.py --root .` ⇒ **0 违规**、登记 **12**（11 + 1）；④ `python3 tools/prose_matrix_check.py --root .` ⇒ **PM002 不增**（必须同改 `@return`；否则 **+1**，实测见 §5 场景 6）、**PM001 保持 0**；⑤ ⚠ `grep -rn 'XF_SOLVER_NO_STEP' txt/` ⇒ 表行已改成「已登记」 |

### 3.1 三条路径的**共同前置**（无论选哪条都要先做）

> ⚠ **`XF_SEG_SOLVER`「空段」的表述已漂 10 处**（E-13）⇒ 若走登记路径而不同步订正，`08 篇`/`11 篇`/`12 篇` 的
> 「本篇提议的码进 SOLVER 段」全部建立在错误前提上 ⇒ **登记号位时才发现别人已占了 1–5** ⇒
> ⇒ **登记裁定下达时，必须一并订正这 10 处表述**（本项只报不改，路权外）。

---

## 4. 12 篇 / 13 篇的悬空引用（**逐处列出 + 处置建议；只出建议，不改**）

> ⚠ 两个码名全仓命中数：`XF_SOLVER_NOT_CONVERGE` **4 次**（全在 12 篇）· `XF_SOLVER_GRADIENT_INVALID` **3 次**（全在 13 篇）⇒
> **`include/` / `src/` / `tests/` / `tools/` 命中 0** ⇒ 确为悬空。
> 行号复核（19:36:23）：**12 篇 1132 / 1203 / 1223 与 13 篇 285 / 1115 均未漂**。

### 4.1 12 篇（3 处）—— 引用 **`XF_SOLVER_NOT_CONVERGE`**（不存在的码）

| # | 位置 | 原文（截断） | 性质 | **处置建议** |
|---|---|---|---|---|
| 1 | `txt/XF/12_耦合与多物理场设计.md:1132` | `* @return XF_OK；收敛返回 XF_OK；未收敛返回 **XF_SOLVER_NOT_CONVERGE**` | **散文承诺了一个不存在的码** ⇒ 调用方按它写 `switch` 会落进 `default`（与 `failmatrix` F001 的判红理由同一逻辑） | **改引用为 `XF_SOLVER_NO_CONVERGE`**（已登记 SOLVER 1，语义逐字对应「迭代达上限仍未满足准则」）⇒ 零公共面成本。⚠ **但更深的修正是改写口径**：XF 制度是「数值不收敛**不产生错误码**」（`Analysis.h:190-191`「**数值不收敛不产生错误码**，只体现于 `result.outcome`」）⇒ ⇒ 建议把该行改成「未收敛**不产生错误码**，只体现于 `result.outcome`」，**而不是只换码名** ⇒ **这一条须负责人裁**（涉及 12 篇散文，路权外） |
| 2 | `txt/XF/12_耦合与多物理场设计.md:1203` | `\| **G5** \| `XF_SEG_SOLVER`（0x0008）**为空段** \| `XF_SOLVER_NOT_CONVERGE` 等无处安放 \| **必须由批次 C2 统一分配**…` | **双重失效**：① 引用的码不存在 ② 「**为空段**」的事实前提**已错**（该段已有 5 码，E-1） | **改引用 + 订正「空段」表述** ⇒ 建议改为「`XF_SEG_SOLVER`（0x0008）**已登记 5 码**（`NO_CONVERGE`/`STEP_CUTBACK_MAX`/`SNAPBACK`/`ENERGY_DIVERGE`/`COUPLE_NOT_CONV`）| `XF_SOLVER_NOT_CONVERGE` 应为 `XF_SOLVER_NO_CONVERGE`」 |
| 3 | `txt/XF/12_耦合与多物理场设计.md:1223` | `\| **D5** \| `XF_SOLVER_NOT_CONVERGE` 归 `XF_SEG_SOLVER` 还是 `XF_SEG_FORM` \| 归 SOLVER（它是**求解**层的数值结果）。**须批次 C2 裁定** \|` | **决策项已被事实消解**：该码**已经在** SOLVER 段（`Status.h:215`）⇒ D5 的问题本身过期 | **改引用 + 关闭该决策项**（D5 已被 `Status.h` 消解）⇒ 建议注明「已由 `Status.h` 登记为 SOLVER 1」 |

### 4.2 13 篇（2 处）—— 引用 **`XF_SOLVER_GRADIENT_INVALID`**（不存在的码）

| # | 位置 | 原文（截断） | 性质 | **处置建议** |
|---|---|---|---|---|
| 4 | `txt/XF/13_优化与参数辨识设计.md:285` | `XfDiag_Report(XF_DIAG_NOTE, XF_SEG_SOLVER,` / `XF_SOLVER_GRADIENT_INVALID, -1, k,` / `"gradient unavailable; falling back to der-free");` | **§3.7 伪码**把该码喂给 `XfDiag_Report`（诊断通道的第 3 参数）⇒ **不是入口返回码**，是「诊断事件携带的码」 | **倾向【登记该码】**（理由：该伪码是**诊断通道**用的码，`XfDiag_Report` 的码位参数需要**真实存在的枚举/码值**；且「梯度不可信 ⇒ 回退 der-free」是 13 篇 `:283` 自陈的**安全相关**语义（「**绝不静默用『半可信』的梯度**：它会把优化导向错误方向，而表面上看起来完全收敛」）⇒ 09 篇的 8 码里**没有对应物** ⇒ 用 `XF_NOT_IMPLEMENTED`(MILD) 替代会**丢掉「不可信」与「不可用」的区别**）⇒ ⚠ 登记须与 §5 决策点 **D2**（号位）**合并分配**，且严重级建议 **MILD**（可降级回退 ⇒ 结果仍可用） |
| 5 | `txt/XF/13_优化与参数辨识设计.md:1115` | `\| TBD-7 \| 新增 SOLVER 段状态码 `XF_SOLVER_GRADIENT_INVALID`（`§3.7` 伪码引用）——按 `Status.h` 纪律追加到段末尾、序号不复用（与 `09 篇 §7.6` 的清单合并登记） \|` | **决策项本身**（自陈「与 09 篇 §7.6 的清单**合并登记**」）⇒ **与本项同源** | **与 D2/D7 一并裁** ⇒ 若取登记 ⇒ TBD-7 转为「已登记（SOLVER N）」并回填号；**⚠ 号位须与 8 码 + `XF_SOLVER_COSI_MODEL_FAIL` 一次性合并分配**（E-14） |

### 4.3 09 篇内的 8 码自身引用（10 处，行号取自 19:36:23 快照）

| 位置 | 原文（截断） | 处置建议 |
|---|---|---|
| `09:1048`–`09:1055` | §7.6 **拟增表 8 行**（`§7.6` 标题 `:1027`；「已登记」小标题 `:1034`；「拟增」小标题 `:1044`） | **登记路径**：8 行改为「已登记」部、序号换成权威值、语义逐字取自 `Status.h`、严重级取自实现（E-8）⇒ **下半表整部消失** ⇒ 表下注第 4 条（`:1068-1070`「下半表 8 个码是本篇的设计稿…均指拟增码」）与第 5 条（`:1071-1072`「待裁…段内序号 6–13」）**一并改写**。**作废路径**：8 行删除 ⇒ 下半表整部删除 ⇒ 同两条注改写 |
| `09:1075` | `` `XF_SOLVER_CUTBACK_EXHAUSTED` 存在**不意味着**"切割耗尽必须以错误返回"。 `` | **登记路径**（若 `CUTBACK_EXHAUSTED` 作废则改）：改引 `XF_SOLVER_STEP_CUTBACK_MAX` 或改写为不点名的散文。**作废路径**：**必须改**（否则这行继续指向一个不存在的码） |
| `09:1463` | `XF_SOLVER_CUTBACK_EXHAUSTED, step->id, incId,`（§12 全流程伪码） | **登记路径**：保留。**作废路径**：**必须改**（该伪码把它当返回码）⇒ ⚠ **实测：副本删 8 行后 5 个门禁 exit 全 0、数字与基线逐字相同 ⇒ 门禁不会发现这条悬空引用 ⇒ 必须人工同步改** |

### 4.4 附带发现（**超出 8 码范围，登记为待裁，不代裁**）

| # | 事实（实测） | 建议 |
|---|---|---|
| 4.4-1 | **`XF_SOLVER_DEFAULT_MAX_INC`**（`txt/XF/09_…md:170`，注释「最大增量数上限（0 = 取 `XF_SOLVER_DEFAULT_MAX_INC`）」）**全仓命中 1 次**（只有这行注释）⇒ **该常量在任何地方都未定义** ⇒ 它**不是状态码**（是常量），但**同样是悬空引用** | **单列登记**：不在本项 8 码范围内 ⇒ 建议负责人**另立小项**或与本项一并处置（作废路径下若只清 8 个码 ⇒ 这条会留下） |
| 4.4-2 | **`XF_SOLVER_COSI_MODEL_FAIL`**（`docs/DEFECTS/evidence/coupled_geom_code.md` 11 处命中，全在 `docs/`）自陈要占「**SOLVER 段第 6 号**」⇒ **与本项 8 码的取号正面冲突** | **必须并入 D2 一并裁** ⇒ 否则两条公共面提议撞号（撞号 = 静默故障，两语义共享一码） |

---

## 5. 门禁实测（**全部在副本树上做；真树零改动**）

### 5.1 场景设计与结果（每个场景用**全新副本树**，避免污染）

| 场景 | 动作 | `failmatrix.py` | `prose_matrix_check.py` |
|---|---|---|---|
| **0** 基线 | 无 | **exit 0** · 0 违规 · 告警 **1**（W003 1）· 登记 **11** · 登记表 **60 码** | **exit 0** · **320 处差异**（PM001 **0** · PM002 12 · PM003 1 · PM004 307） |
| **1** 只登记 | `Status.h` 加 `XF_SOLVER_NO_STEP`=SOLVER **6** | **exit 0** · 0 违规 · 告警 **2**（**W002 1** + W003 1）· 登记仍 11 · 登记表 **61 码** | exit 0（不变） |
| **2''** 登记 + 台账 | ① + 在 `failmatrix.py` 的 `RESERVED` 表登记该码 | **exit 0** · 0 违规 · 告警 **1**（W003 1）· 登记 **12** ⇒ 输出由 `[W002]` 变为 `[已登记] 段内码 …（**登记为有意保留的预留码**）` | — |
| **6** 登记 + 族头矩阵行列码 | ① + `Analysis.h` 的 `XfAnalysis_AskStep` 行加该码（**不进** RESERVED） | **exit 0** · 0 违规 · 告警 **1**（W003 1）· 登记表 61 ⇒ ⇒ **矩阵引用 ⇒ W002 消失** | **exit 0** · **321 处差异**（PM002 **13**，新增 `XF_SOLVER_NO_STEP` 1 处）· `--strict` 仍 **exit 0**（PM002 不判红） |
| **5'** 作废路径 | 09 篇删拟增表 8 行（**全新副本**） | **exit 0** · 0 违规 · 告警 1 · 登记 11 · 登记表 60 ⇒ **与基线逐字相同** | **exit 0** · 320 处差异（PM001 0）⇒ **与基线逐字相同** |
| **4'** 误用（悬空码） | 族头矩阵行引用**未登记**码 | **exit 1** · **F001 1 处违规**：「入口 `XfAnalysis_AskStep` 的矩阵行引用了悬空码 `XF_SOLVER_NO_STEP`：公共状态面（`Core/Status.h` 段内码表 + 公共头就地定义）无此码 ⇒ **调用方按它写 switch 会落进 default**」 | exit 0 · 320 处差异（**不变** ⇒ 悬空码不被本门禁重复报） |

**同批 5 门禁（作废路径，全新副本）**：`failmatrix.py` exit 0 · `prose_matrix_check.py` exit 0 · `lint.py` exit 0（198 文件 / 0 处）· `plancheck.py` exit 0（173 文件 / 0 处）· `enccheck.py` exit 0（319 文件 / 0 处）⇒ **全部与基线逐字相同**。

### 5.2 从实测读出的**门禁规则**（写给裁定时用）

1. **登记一个码 ⇒ `failmatrix` 不会判红，但会多一条 W002 告警**（场景 1）⇒ ⇒ **必须**同步写进 `RESERVED` 预留码台账（场景 2''）否则刷屏；
2. **`RESERVED` 台账只改「落在汇总哪一栏」，不改判据**（工具自述「**只登记、不改判据**：W002 的判定条件**一字未动**」）⇒ 登记后 **W002 仍照常打印**（场景 2'' 输出里 `[已登记] 段内码 … 未被任何入口失败矩阵引用`）⇒ **消音不消迹**；
3. **让 W002 真正消失的唯一办法是「族头矩阵行真的引用它」**（场景 6）⇒ ⇒ **预留码台账的「消零条件」标准写法 =「该判据落地且 `Solver/<族>.h` 把它列进失败矩阵」**（与 `failmatrix.py:296-314` 现有 5 条 SOLVER 登记的措辞一致）；
4. **矩阵列码必须同改 `@return` 散文**，否则 **PM002 +1**（场景 6：PM002 12→13）⇒ 但 **PM002 不判红**（默认与 `--strict` 均 exit 0，E-11 + 场景 6）；
5. **PM001（散文承诺了·矩阵没列）才是 prose 门禁唯一判红的差异类**（`prose_matrix_check.py` 头注：「**只有 PM001 判红**（裁定 162 ⑤）」）⇒ ⇒ **登记路径只要「矩阵与散文同改」，prose 门禁零增量**；
6. **作废路径对门禁零增量**（场景 5'：5 个门禁 exit 全 0、数字逐字相同）⇒ ⚠ **但门禁完全不覆盖 `txt/` 里的码名** ⇒ **09 篇 `:1075` / `:1463` 两处残留悬空引用，门禁不会报 ⇒ 必须人工同步改**；
7. **作废路径的机器后果可验证**：谁在族头里承诺一个作废码 ⇒ **F001 判红、exit 1**（场景 4'）⇒ ⇒ **这是「作废」路径的可验证判据**；
8. **ABI 不受影响**：`tools/abi.py` 的 `snapshot()` 只抓 **FN/EN/FL**（`tools/abi.py:31-36`）⇒ **追加 `#define XF_SOLVER_*` 不改 ABI 快照 ⇒ 不需要 `--accept` 重基线**（E-9）⇒ 与裁定 103 的「新头 +2」**不是同一情形**，勿混用数字。

---

## 6. 必须先裁的决策点清单

> 逐条：**问题 / 两种以上读法 / 各自后果 / 倾向 + 理由**。**倾向仅供参考，裁定权在负责人。**

### D1 · SOLVER 段到底是不是「制度性留空」？（**最上游**）

- **事实**：`Status.h:215-216`（`NO_CONVERGE`「数值结果，**不入状态码**」）+ `Spectral.h:253`（「**SOLVER 段**码 = **制度性留空**」）⇒ 制度侧说「空」；但 `Status.h` 里 SOLVER 段**已经有 5 个码**，且 `failmatrix.py` 的 `RESERVED` 表把它们**逐条登记**（E-5）⇒ 制度与现实**互相矛盾**。且 5 码的 SERIOUS 是 **default 兜底**（E-8）⇒ 说明它们**事实上从未被真正用过**（E-4：族头对 SOLVER 段码的承诺数 = 0）。
- **读法 A**：SOLVER 段 = **数值结果专用** ⇒ 8 码里 3 个数值失败类（`TANGENT_SINGULAR` / `CUTBACK_EXHAUSTED` / `ARCLEN_FAILED`）**一律作废**，只可能登记参数类（`NO_STEP` / `SPEC_MISMATCH` / `DAMPING_INVALID`）。
- **读法 B**：SOLVER 段 = 编排层的「**内核没把活干完**」⇒ 数值失败**可以**进 SOLVER 段 ⇒ 8 个都可登记。
- **后果**：A ⇒ `00 篇 §1.1` + `09 篇 §7` 的总纲保持不变，改动面最小；B ⇒ **打开「数值失败进状态码」的口子** ⇒ `Status.h:215-216` 与 `Spectral.h:253` 的口径要**同步改写**，且 `XF_SOLVER_NO_CONVERGE` 的「制度性留空·不消零」登记结论也要重写。
- **倾向 A**。理由：三处明文（`Status.h:215-216`、`Spectral.h:253`、XF「数值失败与状态码严格分离」总纲）一致指向 A；而 B 需要同时推翻三处已生效的制度。

### D2 · SOLVER 段新码从几号起？（**6 号已被占**）

- **事实**：现 5 码 = 1–5 ⇒ 按「只追加、不复用」⇒ **6 起**；但 `XF_SOLVER_COSI_MODEL_FAIL` 的提议**明写「SOLVER 段第 6 号」**（E-14）；且 `22 篇 §5` B-13 明确「本文档集**不预占号**，由 B6/B7 批次统一分配」。
- **读法 A**：本项 8 码从 **6** 起（6–13），`COSI_MODEL_FAIL` 改号或并入本批。
- **读法 B**：先裁 `COSI_MODEL_FAIL`（另一条在飞的公共面提议），本项从其后的号起 ⇒ **一次性合并 08/11/12 篇 + coupled_geom 的所有 SOLVER 提议**。
- **后果**：A ⇒ 改动耦合族的取号前提（`coupled_geom_code.md` + 12 篇）；B ⇒ 本项序号待定、但**一次解决撞号**（撞号 = 两个不同语义的失败共享一码 = **静默故障**，比缺码更糟）。
- **倾向 B**。理由：`22 篇 §5` B-13 的「**统一分配、本文档集不预占号**」是现行明文纪律；且 B-13 的「必撞号」推论所依赖的「SOLVER 是空段」前提**已失效**（E-13）⇒ 正好借这次一并订正。

### D3 · 「双通道码」（`TANGENT_SINGULAR` 这类）要不要进公共状态面？

- **事实**：仓内双通道成例只有「**一码 + 一故障槽**」（`Spectral.h:253-259`，E-7）；`TANGENT_SINGULAR` 登记后是「SOLVER 码 + 已存在的 MATH/LINALG 码 + 故障槽」= **三通道**；且三个族头已在用 LINALG 段的奇异码（`Coupled.h:213` / `Explicit.h:127` / `Spectral.h:155`）。
- **读法 A**：登记 ⇒ 双通道（状态码 + 故障槽）合法，先例可循。
- **读法 B**：不登记 ⇒ 切线奇异**统一**走 `XF_LINALG_SINGULAR` + 故障槽 ⇒ 宿主只需认一个码。
- **后果**：A ⇒ 宿主「按码分派」与「按 fault 分派」**结论不一致**（题面点名的分叉风险）；B ⇒ 现有 3 个族头的承诺**一字不用改**。
- **倾向 B（不登记）**。理由：统一已有承诺比新增第二套码便宜；且 B 与 D1/A（数值失败不入状态码）方向一致。

### D4 · 09 篇的「拟用序号作废」是永久作废，还是登记时另分配？

- **事实**：拟用序号 = 1,2,3,4,5,7,8,9 ⇒ **1–5 与已登记 5 码逐个撞号**；**6 号缺席**（6 曾是 `SNAPBACK`）。
- **后果**：沿用拟用序号 ⇒ **撞号**（静默故障）；另分配 6–13 ⇒ 09 篇的表 + 表下注要改写。
- **倾向另分配 6–13**（已登记的段内序号永不复用 ⇒ 1–5 **永久作废**；6 起顺延，并与 D2 合并最终定案）。

### D5 · MILD 码的严重级：「设计稿声明」还是「实现登记」为准？

- **事实**：`src/Core/Service/Status.cpp:151-178` **按逐码登记**判级，MILD 名单只有 3 个 ⇒ **新登记的码若不同步加进 MILD 名单 ⇒ default ⇒ SERIOUS**（E-8）⇒ ⇒ `ARCLEN_DISABLED` / `LINALG_FALLBACK` 的拟案 **MILD 会静默变 SERIOUS**（09 篇表上写的是 MILD）⇒ **设计稿与实现不一致**。
- **后果**：MILD 与 SERIOUS 的调用方动作**完全不同**（MILD = 可忽略、结果仍可用；SERIOUS = 操作失败、可重试）⇒ 静默升级是**真实缺陷**。
- **倾向「实现登记为准」** ⇒ **登记 MILD 码必须同步改 `Status.cpp` 的 MILD 名单**（⇒ §2.2 联动面第 2 项**不可漏**）。

### D6 · `XF_SOLVER_NOT_CONVERGE`（12 篇）：改引用，还是并入本批新登记？

- **事实**：`XF_SOLVER_NO_CONVERGE` **已登记**（SOLVER 1）⇒ 12 篇 3 处引用的是**不存在的同义名**；`12:1223` 的 D5 还在问「归 SOLVER 还是 FORM」（**已被事实消解**）。
- **后果**：改引用（3 处 + 顺带订正 12:44 / 12:1203 的「空段」）⇒ **零公共面成本**；并入本批新登记 ⇒ 要给「同一个不收敛」再造一个 SOLVER 码 ⇒ **直接违 D1/A**。
- **倾向改引用**。理由：权威名已存在，且 12:1132 的 `@return` 承诺本身与 XF「数值不收敛不产生错误码」的制度冲突 ⇒ **建议连口径一起改**（§4.1 第 1 条）。

### D7 · `XF_SOLVER_GRADIENT_INVALID`（13 篇）：登记，还是改写伪码？

- **事实**：13:1115 TBD-7 自陈「与 `09 篇 §7.6` 的清单**合并登记**」；13:285 伪码把它喂给 `XfDiag_Report(..., XF_SEG_SOLVER, ...)` ⇒ 是**诊断通道**的码位，不是入口返回码；13:283 自陈「**绝不静默用『半可信』的梯度**」⇒ 安全相关语义。
- **后果**：登记 ⇒ 改 4 处公共面（`Status.h` / `Status.cpp` / `TestCore.cpp` / `failmatrix.py`）+ 与 D2 合并取号；改写 ⇒ 只能用已登记码，而 60 码里**没有**「梯度不可信」的对应物 ⇒ 只能退到 `XF_NOT_IMPLEMENTED`(MILD) ⇒ **丢掉「不可信 vs 不可用」的区别**。
- **倾向登记**（严重级建议 MILD）。理由：它是**唯一有真实、具体、安全相关语义的待登记码**，且不在 8 码之列 ⇒ 登记它等于**扩大本项的公共面范围** ⇒ **须负责人显式决定是否并入本批**。

### D8 · 「`XF_SEG_SOLVER` 是空段」这 10 处表述要不要随本项一起订正？

- **事实**：E-13 列出 10 处（03/04/08×3/11/12×3/22 篇）。
- **后果**：留着 ⇒ `22 篇 §5` B-13 的「必撞号」推论前提错误、`08/11/12 篇` 的取号提议全部基于错误前提 ⇒ **这是登记路径最大的隐性风险**；订正 ⇒ 触及 **7 个文件、10 处**，**全部路权外**（本项 `owns` 只有本报告）。
- **倾向：本项只报不改**（路权外）⇒ **登记裁定下达时一并订正** ⇒ 建议负责人把它作为**登记裁定的附带项**（而不是另开项，否则 8 码与 10 处表述会长期不一致）。

### D9 · `XF_SOLVER_DEFAULT_MAX_INC` 是什么？

- **事实**：全仓 **1 处命中**（`09:170` 注释「0 = 取 `XF_SOLVER_DEFAULT_MAX_INC`」）⇒ **该常量在任何地方都未定义** ⇒ 不是状态码、是常量，但**同样是悬空引用**。
- **后果**：作废路径若只清 8 个码 ⇒ 这条会留下；登记路径若误当码处理 ⇒ 错。
- **倾向单列登记**（不在本项 8 码范围）⇒ 建议**另立小项**或与本项一并处置。

---

## 7. 路权与纪律

- **本项 `owns` = `["docs/DEFECTS/evidence/solver_code_promotion.md"]`**（`queue.json:4043-4045`）。
- **本项未改任何源文件**：未改 `include/` / `src/` / `tests/` / `tools/` / `txt/` / `CMakeLists.txt` / 队列 / 裁定文档；未 `git add` / `commit` / `push`。
- **真树终核（19:36:23）**：`git status --short` 只有 **3 个 `M`** — `docs/BACKLOG/queue.json`（**开工时即已存在**）· `txt/XF/00_*.md` · `txt/XF/09_*.md`（**后两者是另一路权工作者 `DOC-CONTRACT-5-RESIDUAL` 的并发改动**，非本项）⇒ **本项零文件改动**；
  `include/XF/Core/Status.h` 仍 **5 码 / 316 行**；`tools/failmatrix.py` 与 `include/XF/Solver/Analysis.h` 里 `XF_SOLVER_NO_STEP` 命中 **0**；真树 `failmatrix.py --root .` ⇒ **exit 0 / 0 违规 / 登记 11 / 登记表 60 码**（= 基线）。
- **全部实验在 `build/` 下的副本树**上做（`build/gatecopy*`，已 gitignored）⇒ 真树从未被写入。
- **临时脚本**（均在 `build/`，已 gitignored）：`w_promo_p1..p8.sh` · `w_gate_edit.py` · `w_gate_run.sh` · `w_gate_run2.sh` · `w_gate_run3.sh` · `w_gate_run4.sh`。

### 本项读过的文件（**路权外一律只读**，便于复核）

**公共面（只读）**：`include/XF/Core/Status.h`（权威段表）· `src/Core/Service/Status.cpp`（文本表 + 严重级）· `tests/Unit/TestCore.cpp`（段/号断言）· `tools/failmatrix.py`（`RESERVED` 台账 + 判据）· `tools/prose_matrix_check.py`（散文侧口径）· `tools/abi.py` + `tools/snapshot/SnapshotMain.cpp`（ABI 快照口径）· `tools/{lint,plancheck,enccheck}.py`（只跑，未读全文）。
**Solver 族头（只读，13 个）**：`include/XF/Solver/{Analysis,Convergence,Coupled,Explicit,Fatigue,Fault,Fluid,Heat,LayerCtx,Nonlinear,Optimization,Spectral,Transient}.h`。
**设计稿（只读）**：`txt/XF/09_*.md`（§7.6 + `:1075` + `:1463`）· `txt/XF/12_*.md` · `txt/XF/13_*.md` · `txt/XF/{03,04,08,11,21,22}_*.md`（只 grep 「空段」表述与 B-13）。
**裁定与证据（只读）**：`docs/DEFECTS/D-10-dense-rulings.md`（裁定 96 / 104）· `docs/DEFECTS/evidence/solver_seg_table_reconcile.md` · `docs/DEFECTS/evidence/{heat_noconverge_class,coupled_geom_code,coupled_partial_field,faulttext_status_design}.md` · `docs/BACKLOG/queue.json`（本项队列项 + B-13 上下文）。

---

## 8. 交稿自检

- [x] 8 个拟增码**逐个**给了：语义 · 严重级 · 与已登记 5 码是否重复/可合并 · 今天哪些族头真的需要它（grep 取证）· 若登记序号 · 联动面。
- [x] 三条路径（全部登记 / 全部作废 / 按需登记）各自的**代价 / 误用风险 / 可验证判据**，**未替负责人选**。
- [x] 必须先裁的决策点 **9 条**（D1–D9）：问题 / 读法 / 后果 / 倾向 + 理由。
- [x] 12 篇（3 处）+ 13 篇（2 处）悬空引用**逐处列出**（文件 · 行号 · 码名）+ 处置建议，**只出建议、不改**。
- [x] 门禁影响**实测**（副本树 6 个场景 + 5 门禁对照），数字**全部来自实测输出**，无目标值。
- [x] 每个码名**逐字 grep 核实存在**（`include/` `src/` `tests/` `tools/` 命中数逐条列出）。
- [x] `Status.h` 的段内码数与号**逐字核实**（5 码 / 1–5 / 无空洞）。
- [x] **本项未改任何源文件**；未 `git add` / `commit` / `push`。
