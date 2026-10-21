# Heat 族「不收敛」定性 —— **前瞻性复核**（队列项 `GATE-HEAT-NOCONVERGE`）

> **队列项**：`GATE-HEAT-NOCONVERGE`（`docs/BACKLOG/queue.json`，`status=ready` · `owner=worker-heat-nc` · `owns=[docs/DEFECTS/evidence/heat_noconverge_class.md]`）
> **来源**：裁定 73 裁定 ①（`docs/DEFECTS/D-10-dense-rulings.md`，按符号名「裁定 73」定位）
> **快照**：2026-10-20 18:06–18:25 (+08:00) · 仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）· HEAD = `c46c432`（2026-10-20 18:07:50 +0800）
> **⚠ 工作区有并行写者**：成稿时 `git status --porcelain` = **11 项 M/D（10 M + 1 D）+ 4 项 ??**（其中 1 项 ?? 是本报告自身；清单见附录 B.3）⇒ **本报告行号以成稿时刻为准**，他人改稿后可能漂移。
> **⚠ 本项只出报告**：**未改任何源文件、头文件、测试、CMake、队列、裁定文档**（实测 `git diff HEAD -- include/XF/Solver/Heat.h` 为空 ⇒ 见 §0.2）；**未代裁**（所有结论一律标「**供裁定**」）；**未 `git add` / `commit` / `push`**。
> **唯一交付物**：本文件（`docs/DEFECTS/evidence/heat_noconverge_class.md`）。
> **引用口径**：公共头**以符号名为主、行号为辅**（裁定 6 纪律 ①：行号是移动靶）。

---

## 0. 结论摘要

### 0.1 六问速答

| 问 | 答（一句话） |
|---|---|
| ① 现状 | 【事实】`include/XF/Solver/Heat.h` 共 **5 个入口**（4 个 ctx 首参），**失败矩阵块存在**（`Heat.h:165–183`），散文有 **1 处真缺口**（`XfHeat_Step` 的「不收敛」被塞进 `XF_BAD_PARAM`）。 |
| ② 「不收敛」指什么 | 【事实】今天 Heat 族只有 **1 条**明文的「不收敛」承诺（`XfHeat_Step` → `XF_BAD_PARAM`）；另有 **4 条**可能被读成不收敛的分支**无任何码**（奇异 / 条件数 / 辐射 Picard 迭代 / 「模型病态」）。 |
| ③ 前提—结论绑定 | 【事实+推断】**前提已在散文层部分失效**：`Heat.h` 自己的 `@note` 写明「辐射项使问题非线性：每步用上一迭代温度更新等效发射率即可收敛，通常 2–3 次」⇒ 「Heat 当前是线性问题」**只对实现层（桩）成立**，**对契约文本不成立**。可机械检查的触发条件见 §3.3。 |
| ④ 横向对照 | 【事实】**Heat / Transient / Spectral 三者的「不收敛」互不同类**：Heat = 模型病态（契约层，桩未兑现）· Transient = **执行性**步长可行性（已真写 fault 槽）· Spectral = **数值**线性代数迭代未达容差（**双通道**，LINALG 段码保留）⇒ **Heat 的定性不可照抄到任一族**。 |
| ⑤ 待裁决策点 | §5 列 **6 条**（D1–D6），含「Heat 要不要 `XfConvergeFault` 通道」「模型病态要不要自己的码」「与 `XF_SOLVER_ENERGY_DIVERGE` 的关系」等。 |
| ⑥ 门禁对账 | §6：三道门禁**当前全绿**（PM001 **0** · failmatrix **0 违规** · matrix_geom **0 违规**）；若 Heat 头要动，**必须同批**改矩阵行 + 散文 + **几何列位**（码列余量只剩 **1** ⇒ 加码必溢出）。 |

### 0.2 「未改任何源文件」的可核验证据

```bash
cd /mnt/e/MiniMax/XF
git diff --stat HEAD -- include/XF/Solver/Heat.h   # → 空输出
git status --porcelain                              # → Heat.h 不在列表内
```

（本项写入的文件只有 `docs/DEFECTS/evidence/heat_noconverge_class.md`；临时脚本落 `build/hn_*.py`、`build/hn_*.sh`，该目录已 gitignored。）

### 0.3 本报告**最重要的一条发现**（提前给出，供负责人优先判断）

> **裁定 73① 保留 Heat 的理由，依赖一个只对「实现层（桩）」成立、对「契约文本」不成立的前提。**
> 裁定 73① 的理由原文是：「把它写进 fault 槽反而**丢失**『模型病态 ⇒ 改模型』这个明确信号」，
> 而其成立前提是「Heat 当前是**线性**问题 ⇒ 线性性前提成立」。
> 【事实】`Heat.h` 的 `XfHeat_Step` 的 `@note`（`Heat.h:131–132`）**自己写着**：
> 「**辐射项使问题非线性**：每步用上一迭代温度更新等效发射率即可收敛，通常 2–3 次。」
> ⇒ **辐射路径的 Picard 迭代已在契约层写明**，「Heat 是线性问题」在契约层**已经不成立**。
> 【事实】同时，`include/XF/Solver/Convergence.h` 的 `XfConvergeAction` 枚举**已经**含
> `XF_ACT_FIX_MODEL = 12`（「模型非法必须改（不可用参数绕过）」）·
> `XF_ACT_REVIEW_CONSTRAINT = 8`（「检查约束/MPC/接触对定义」）·
> `XF_ACT_REVIEW_MATERIAL = 9`（「检查材料曲线（单调性/软化段）」）
> ⇒ **「模型病态 ⇒ 改模型」这个信号若改走 fault 通道，并不会丢失**（可由 `action` + `actionHint` 承载）。
> ⇒ **裁定 73① 的「保留」理由，在证据层面已被部分推翻** ⇒ 触发「重新复核」的不是「将来某个假设的变动」，
> 而是**已经存在的散文**。是否据此提前定性 ⇒ **供裁定**（见 §5 D1/D3/D5）。

---

## 1. 现状普查：`include/XF/Solver/Heat.h` 的全部入口

### 1.1 入口逐个清单（实测总数 = **5**）

【事实】普查命令与输出见附录 A.1；`Heat.h` **未被本次或任何并行改动**（§0.2）。

| # | 符号名 | 签名 | 失败码承诺（`@return` 原文口径） | 失败矩阵行（块内 `Heat.h:170–174`） |
|---|---|---|---|---|
| 1 | `XfHeat_Defaults` | `XfStatus XfHeat_Defaults(XfHeatConfig* cfg)` | `@return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。`（`Heat.h:102`） | 行 170：`XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW` → 出参「保持原值」 |
| 2 | `XfHeat_AskEnthalpy` | `XfStatus XfHeat_AskEnthalpy(void* ctx, XfField x, XfField h)` | `@return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 h；相变区间未设返回 XF_BAD_PARAM。`（`Heat.h:114–115`） | 行 171：同上码集 |
| 3 | `XfHeat_Step` | `XfStatus XfHeat_Step(void* ctx, const XfHeatConfig* cfg, double time)` | `@return XF_OK；参数非法返回 XF_BAD_PARAM；**时间步降到下限仍不收敛返回 XF_BAD_PARAM**（**热传导通常线性，不收敛意味着约束/材料病态**）。`（`Heat.h:129–130`） | 行 172：同上码集 |
| 4 | `XfHeat_ViewFactor` | `XfStatus XfHeat_ViewFactor(void* ctx, const int64_t* faces, int32_t count, double* view)` | `@return XF_OK；参数非法或 faces 非升序返回 XF_BAD_PARAM 且不写 view；面数超限返回 XF_BAD_PARAM。`（`Heat.h:143–144`） | 行 173：同上码集 |
| 5 | `XfHeat_AskTemperature` | `XfStatus XfHeat_AskTemperature(void* ctx, int64_t stepId, XfField* temp)` | `@return XF_OK；参数非法返回 XF_BAD_PARAM；步号越界返回 XF_BAD_PARAM。`（`Heat.h:158`） | 行 174：同上码集 |

【事实】交叉核对：

- **ctx 首参入口 = 4**（`AskEnthalpy` / `Step` / `ViewFactor` / `AskTemperature`；`XfHeat_Defaults` 无 ctx）⇒ **与裁定 73 事实②「九族 ctx 首参入口合计 31（… Heat 4 …）」一致**。
- 失败矩阵块内的 **5 个数据行入口名与 5 个入口逐字对应，无遗漏、无多列**（实测：矩阵行集合 == 入口集合）。
- 实现侧：`src/Solver/Heat/Stub.cpp` 是 `tools/gen_stub.py` 生成的**桩**（哨兵行 `XF_STUB_GENERATED 1`），**5 个入口恒返 `XF_NOT_IMPLEMENTED`**、一个出参都不写 ⇒ **今天实现侧真返的 Heat 失败码只有 `XF_NOT_IMPLEMENTED` 一个**（实测：桩内 `return XF_*` 计数 = `{'XF_NOT_IMPLEMENTED': 5}`）。
- ⇒ **裁定 73 事实①「`src/Solver/**` 返 `NO_CONVERGE` 的实现命中 0」在 Heat 族成立**（实测 `Heat.h` 内 `XF_MATH_NO_CONVERGE` / `XF_LINALG_NO_CONVERGE` / `XF_SOLVER_NO_CONVERGE` / `XF_CONV_F_` **各 0 命中**）。

### 1.2 失败矩阵块：**存在**

【事实】`Heat.h:165–183` 是一块完整失败矩阵块：

- 记号行 `Heat.h:166`（「入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）」）
- 表头行 `Heat.h:168`（三列：`入口` / `失败状态码` / `出参`）
- 分隔线 `Heat.h:169`（3 组横线，组起点 5 / **25** / **73**）
- 5 个数据行 `Heat.h:170–174`
- 共同纪律段 `Heat.h:177–182`（4 条：保持出参原值 · `XF_NOT_IMPLEMENTED` 是失败码须用 `XfStatus_Severity` · **「数值上『算不出来』（不收敛）不是状态码：走 `XfStepOutcome` + `XfConvergeFault`」** · 本表码只表达「内核没把活干完」）

⇒ **块存在且结构完整**；`tools/matrix_geom.py` 判其 **0 违规**（§6.1）。

### 1.3 散文的缺口（逐条）

| # | 缺口 | 性质 | 证据 |
|---|---|---|---|
| G1 | **「不收敛」用状态码表达，与同文件共同纪律段自相矛盾** | 【事实】**真缺口** | `Heat.h:129–130` 的 `@return` 承诺「不收敛返回 `XF_BAD_PARAM`」；`Heat.h:181–182` 的共同纪律段写「数值上『算不出来』（不收敛）**不是状态码**：走 `XfStepOutcome` + `XfConvergeFault`」⇒ **同一文件内两条规则对撞**。 |
| G2 | **「模型病态」无码承载** | 【事实】真缺口 | `Heat.h:130` 的「约束/材料病态」是**散文语**，全仓无对应段内码；`Heat.h` 内 `XF_LINALG_ILL_COND` **0 命中**（该码语义是「条件数超阈值，解已不可信」= **数值属性**，与「约束/材料病态」= **模型属性** 不是同一件事）。 |
| G3 | **辐射 Picard 迭代「不收敛」无任何承诺** | 【事实】真缺口 | `Heat.h:131–132` 只承诺「即可收敛，通常 2–3 次」；**没有**任何一条说明迭代超限怎么办 ⇒ 头承诺了迭代的存在，却没承诺迭代失败的出口。 |
| G4 | **矩阵奇异 / 条件数超阈无承诺** | 【事实】真缺口 | `Heat.h` 内 `XF_MATH_SINGULAR` / `XF_LINALG_SINGULAR` / `XF_LINALG_ILL_COND` / `XF_MATH_DOMAIN` **各 0 命中**；矩阵块码列也只列 `XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW`。 |
| G5 | **`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` 未在散文里逐条承诺** | 【事实】**不是缺口** | 共同纪律段已声明 ⇒ `tools/prose_matrix_check.py` 判为 **PM004**（照常打印、**不判红**）；实测 Heat.h 命中 **10 条 PM004**（5 行 × 2 码）、**PM001 = 0**。 |
| G6 | 矩阵块**没有**「模型病态」这条解释条 | 【事实】口径缺口 | 对比 `include/XF/Solver/Fatigue.h` 的共同纪律段**有**逐码解释条，Heat 块**没有** ⇒ 若要保留「模型病态 ⇒ 改模型」的信号，块内**无处安放**（本报告建议放散文，不放块内解释条）。 |

---

## 2. 「不收敛」在 Heat 族今天到底指什么（逐分支 · 带码）

### 2.1 逐条清单（**每一个**可能被读成「不收敛」的分支）

| # | 分支（触发条件） | 今天的码 | 严重级 | 依据（散文 / 码表 / 实现） | 实现侧今天真返？ |
|---|---|---|---|---|---|
| **B1** | **参数非法**（`cfg` 为 NULL / 非法枚举 / `faces` 非升序 / 步号越界 / 相变区间未设） | **`XF_BAD_PARAM`**（CORE 段 1） | **SERIOUS** | 散文 `Heat.h:102/114–115/129/143–144/158`；码表 `Core/Status.h`「参数非法（含空指针/越界/非法枚举）」；严重级 `src/Core/Service/Status.cpp` **default ⇒ SERIOUS**（未在 MILD/FATAL 名单内） | ❌ 桩恒返 `XF_NOT_IMPLEMENTED` |
| **B2** | **时间步降到下限仍不收敛**（`XfHeat_Step` 唯一的明文「不收敛」） | **`XF_BAD_PARAM`** | SERIOUS | 散文 `Heat.h:129–130`；**这是 Heat 族唯一的「不收敛」码承诺** ⇒ 段语义 = CORE「参数非法」，而「时间步降到下限」是**数值结果** ⇒ **段语义不符** | ❌ 同上 |
| **B3** | **矩阵奇异**（热传导矩阵 / 辐射稠密块 `H_ij` 满秩耦合退化） | **无码** | — | `Heat.h` 内 `XF_MATH_SINGULAR` / `XF_LINALG_SINGULAR` **0 命中**；矩阵块码列亦无 ⇒ **实现落地时无码可依** | ❌ |
| **B4** | **条件数超阈 / 解不可信** | **无码**（`XF_LINALG_ILL_COND` 0 命中） | — | `XF_LINALG_ILL_COND` 语义是「病态：条件数超阈值，解已不可信（FATAL）」= **数值属性**；与 `Heat.h:130` 的「约束/材料病态」= **模型属性** **不同语义** ⇒ 不能直接复用 | ❌ |
| **B5** | **「模型病态」**（约束/材料设置问题，Heat 族的**自有定性**） | **无专属码**（散文语；现由 `XF_BAD_PARAM` 代用） | SERIOUS（经 B2） | 散文 `Heat.h:130`；`Core/Status.h` 无对应码；`failmatrix.py` 的 `RESERVED` 表**无**相关登记 ⇒ **既非已登记预留码，也非已承诺码** | ❌ |
| **B6** | **辐射 Picard 迭代超限**（头注明写有 2–3 次迭代 ⇒ 迭代不收敛是**物理上可达**的） | **无码** | — | 散文 `Heat.h:131–132`（只承诺收敛，不承诺失败）；`Heat.h` 内 `XF_CONV_F_` **0 命中** | ❌ |
| **B7** | **相变强非线性源项导致的不稳定**（CN 格式下温度振荡） | **无码** | — | 头注 `Heat.h:12–14`（CN 不保单调、相变下会振荡 ⇒ 退回 BE）⇒ 这是**格式选择问题**，**不是**不收敛；但读起来最像「算不动」 | ❌ |
| **B8** | **无解**（可行域为空） | **不适用** | — | `XF_MATH_NO_CONVERGE` 在 `Heat.h` **0 命中**；Heat 族无「无可行解」语义（那是 `Optimization` 族的，裁定 73① 判为「模型事实」类） | ❌ |
| **B9** | **数值溢出 / 非有限值出现** | **`XF_OVERFLOW`**（CORE 段 6） | SERIOUS | 矩阵块 5 行均列；共同纪律段 `Heat.h:178` 声明「**除 `XF_OVERFLOW` 外**，一切失败保持出参原值」⇒ 该码是**唯一**允许写坏出参的码 | ❌ |
| **B10** | **本族私有工作面尚未就绪** | **`XF_NOT_IMPLEMENTED`**（MILD） | **MILD** | 矩阵块 5 行均列；实现侧**真返**（桩）⇒ **今天 Heat 族实现侧唯一真返的码** | ✅ **真返 5 次** |

### 2.2 本节的结论

【事实】

1. **「不收敛」在 Heat 族今天只有 B2 一条明文承诺**（`XF_BAD_PARAM`）。
2. **B3 / B4 / B5 / B6 / B7 五条分支没有任何码** ⇒ 若 Heat 族真落地，这五条要么被并进 `XF_BAD_PARAM`（继续丢失区分度），要么被临时发明新码（= 换码，不解决根因）。
3. **B2 的段语义不符**：`XF_BAD_PARAM` 的码表语义是「参数非法」，而 B2 是「时间步降到下限」⇒ **数值结果被表达成参数错误** ⇒ 严重级落到 **SERIOUS**（`Status.cpp` default）⇒ 调用方按 `00 篇` 口径会把「数值结果」推向「编程/数据错误」路径 —— **这正是 `math_noconverge_scope.md` §3.3 对 `Fluid.h` 判定的同型结构**（该文 §3.3 第 3 点：「同一文件自相矛盾」）。
4. **「模型病态」今天没有专属码，但 fault 通道已能承载它**（`XfConvergeAction` 的 `XF_ACT_FIX_MODEL` / `XF_ACT_REVIEW_CONSTRAINT` / `XF_ACT_REVIEW_MATERIAL`，见 §0.3）⇒ **B5 缺的是「码/通道的选择」，不是「承载能力」**。

【推断】若 Heat 族落地而不先定性，B1–B10 会被压进 3 个码（`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW`）⇒ 调用方**无法区分**「改模型」与「减小步长重试」⇒ 这恰是 `Core/Status.h` 头注（`Status.h:24–30`）要消除的失败模式。

---

## 3. 前提—结论的绑定分析（**本项核心**）

### 3.1 前提与结论的显式化

裁定 73① 隐含的推理链，本报告显式写成可检查的三段：

> **前提 P（Heat 族当前是线性问题 ⇒ 不存在「非线性迭代不收敛」这回事）**
> - **P1（线性性）**：Heat 族求解的物理问题**当前是线性的** ⇒ 不存在「迭代不收敛」这一失败类别。
> - **P2（穷尽性）**：Heat 族在「不收敛」时能观察到的现象**只有一种** ⇒ 即可归因于「约束/材料病态」⇒ **模型事实**类。
> - **P3（载体合适）**：用**状态码** `XF_BAD_PARAM` 表达「模型病态」是合适的载体 ⇒ 因为它表达的是「内核没把活干完」，而「模型病态」正是「内核没把活干完」的一种。
>
> **结论 C**：`XfHeat_Step` 的「时间步降到下限仍不收敛」⇒ 返回 **`XF_BAD_PARAM`**（模型病态）⇒ **不纳入 3′ 写回清单、不改**（裁定 73① 的处置栏）。

### 3.2 逐条前提的**当前成立性**（实测）

| 前提 | 当前成立？ | 【事实】依据 |
|---|---|---|
| **P1 线性性** | **不成立（契约层）**；成立（实现层） | 契约层：`Heat.h:131–132` `@note`「**辐射项使问题非线性**：每步用上一迭代温度更新等效发射率即可收敛，通常 2–3 次」；头注 `Heat.h:20–22`「后续按**非线性辐射系数迭代**」⇒ **契约文本自己声明了非线性 + 迭代次数**。实现层：`src/Solver/Heat/Stub.cpp` 全 5 入口恒返 `XF_NOT_IMPLEMENTED` ⇒ **没有任何迭代代码**，故「不收敛」今日**不可达**。 |
| **P2 穷尽性** | **不成立** | B3/B4/B6/B7 四条分支**无码**（§2.1）⇒ 「时间步降到下限」并非唯一可观察现象，只是**当前唯一被写下来的**现象。 |
| **P3 载体合适** | **不成立** | `XF_BAD_PARAM` 的码表语义是「参数非法（含空指针/越界/非法枚举）」，与「模型病态」**不是同一语义**；且同文件 `Heat.h:181–182` 共同纪律段明写「不收敛**不是状态码**」⇒ **P3 与本文件自己的规则冲突**。 |

⇒ 【推断】**裁定 73① 的结论 C（不改）在今天仍然是对的**（因为实现是桩 ⇒ 改不改都不改变行为，且队列项纪律写明「本轮不改 · 前瞻性复核」）；
但 **C 所依赖的 P1/P2/P3 三条前提，在契约文本层面已全部不成立** ⇒
**「待复核」项要复核的真正对象不是「要不要现在改」，而是「改的触发条件是什么」—— 本报告的答案见 §3.3。**

### 3.3 **前提失效的可机械检查条件**（本项交付的核心产物）

#### 3.3.1 一句话结论

> **触发条件（可机械检查）**：`include/XF/Solver/Heat.h` 出现**任一**下列标记 ⇒ 「Heat 是线性问题」的前提失效 ⇒ **结论 C 必须重审**：
> **① 头内出现迭代语义（`迭代` / `非线性` / `收敛` 的迭代化承诺）② 头内出现 `XF_CONV_F_*` 引用 ③ 某入口的散文承诺 `XfStepOutcome` / `XfConvergeFault`（区别于共同纪律段的通用引用）④ `src/Solver/Heat/` 出现非桩实现（`XF_STUB_GENERATED` 哨兵消失）⑤ `src/Solver/SolverInternal.h` 出现 `XF_FAMILY_HEAT` 族槽 ⑥ 某入口的 `@return` 用「段语义不符」的码表达不收敛。**

#### 3.3.2 逐条条件 + 检查方法 + **当前实测取值**

| ID | 条件（语义） | **检查方法（可复制的命令）** | **当前实测** |
|---|---|---|---|
| **T1** | 头内出现**迭代语义**（辐射 Picard / 非线性迭代 / 迭代次数承诺） | `grep -n '迭代\|非线性\|收敛' include/XF/Solver/Heat.h` | 🔴 **已触发**（`Heat.h:12,21,22,129,130,131,181`） |
| **T2** | 头内引用 **`XF_CONV_F_*`**（fault 通道已族级化） | `grep -n 'XF_CONV_F_' include/XF/Solver/Heat.h` | 🟢 未触发（**0 命中**） |
| **T3** | **某入口**散文承诺 `XfStepOutcome` / `XfConvergeFault`（**区别于**共同纪律段的通用引用） | `grep -n 'XfStepOutcome\|XfConvergeFault' include/XF/Solver/Heat.h` → 命中行须**落在某入口的 `@return`/`@note` 段内**（本报告用「入口散文段」判定脚本，见附录 A.3） | 🟢 未触发（2 处命中**全在共同纪律段** `Heat.h:181–182`，非任何入口承诺） |
| **T4** | `src/Solver/Heat/` 出现**非桩实现** | `grep -L 'XF_STUB_GENERATED' src/Solver/Heat/*.cpp`（无输出 = 全是桩） | 🟢 未触发（1 个文件，**全是桩**） |
| **T5** | `SolverInternal.h` 出现 **`XF_FAMILY_HEAT`** 族槽（族开始持有私有状态） | `grep -n 'XF_FAMILY_HEAT' src/Solver/SolverInternal.h` | 🟢 未触发（当前只有 `XF_FAMILY_TRANSIENT` / `XF_FAMILY_SPECTRAL`） |
| **T6** | 某入口的 `@return` 用**段语义不符**的码表达不收敛 | `grep -n '不收敛返回' include/XF/Solver/Heat.h` + 与 `Core/Status.h` 码表语义对读 | 🔴 **已触发**（`Heat.h:129–130`：`不收敛返回 XF_BAD_PARAM` ⇒ CORE 段「参数非法」） |

**⇒ 当前已触发 T1 + T6（2/6）。**

#### 3.3.3 **触发后的结论改法**（**建议，供裁定**）

| 触发情形 | 结论 C 怎么改 | 改动的**判据**（何时算改完） |
|---|---|---|
| **T1 或 T4 触发**（出现迭代/非桩实现） | 「不收敛 ⇒ `XF_BAD_PARAM`（模型病态）」**不能继续单源表达** ⇒ 至少要拆成**两个来源**：① **数值迭代不收敛**（新判据）② **模型病态**（旧判据）⇒ 前者走 fault 通道，后者走 fault 通道的 `action`（`XF_ACT_FIX_MODEL` / `XF_ACT_REVIEW_CONSTRAINT` / `XF_ACT_REVIEW_MATERIAL`）⇒ **两者都不再用状态码** | 判据 = ①`Heat.h` 出现 `XF_CONV_F_*`；②`XfHeat_Step` 的 `@return` 出现「数值失败不走状态码」措辞（`Transient.h` 的 `@return` 已有同款措辞先例）；③`Heat.h` 的 `XfHeat_Step` 矩阵行**不含** `XF_BAD_PARAM` 用于表达不收敛（但仍可列它表达**参数非法**） |
| **T2 或 T3 触发**（族级 fault 承诺已写进头） | 结论 C 自动失效（头已自陈新口径）⇒ 只需复核矩阵行与散文是否**同批**对齐 | 判据 = `tools/prose_matrix_check.py` **PM001 = 0** + `tools/failmatrix.py` **0 违规** |
| **T5 触发**（Heat 有了族私有槽） | Heat 进入 3′ 子项② 的族序列 ⇒ 需按裁定 78/88 的范式落地 | 判据 = 族实现内**每次返回 `XF_OK` 都写一次判定**（裁定 88 范式）+ 私有槽只填自己的槽 |
| **T6 单独触发**（今天就是） | 若不动 `Heat.h` ⇒ 维持现状（裁定 73① + 队列项纪律「本轮不改」）；但**该矛盾须登记** | 判据 = 登记项写明「消零条件：T1 或 T4 触发时同批修」+「责任项」 |

**⇒ 一句话给负责人**：**触发条件是「头里出现迭代语义」或「实现不再是桩」；触发后，「不收敛」必须拆成「数值迭代不收敛（走 fault 通道的 `code`）」与「模型病态（走 fault 通道的 `action = XF_ACT_FIX_MODEL` 等）」两个来源，状态码一条都不再承担。**

---

## 4. 与其他族的横向对照（**Heat vs Transient vs Spectral**）

### 4.1 同一张表

| 维度 | **Heat** | **Transient**（已落地 · 裁定 88） | **Spectral**（双通道 · 裁定 78/87） |
|---|---|---|---|
| 「不收敛」的**语义** | 时间步降到下限仍不收敛 ⇒「**模型病态**（约束/材料）」（**契约层**；实现是桩 ⇒ 不可达） | 子步长 < `dtMin` ⇒ `XF_STEP_TERM_MININC` + `XF_CONV_F_ITER_LIMIT` ⇒「**执行性**」（本次步进可推进与否），**不是物理收敛** | 迭代未达容差 ⇒「**数值**（Krylov/AMG 迭代未达容差）」 |
| **状态码通道** | `XF_BAD_PARAM`（**CORE 段**「参数非法」⇒ 段语义不符） | **无**（返 `XF_OK` + `stepInfo` 失败计数） | **有且保留**：`XF_LINALG_NO_CONVERGE`（**LINALG 段**「迭代未达容差」⇒ **段语义正确**） |
| **fault 通道** | **无**（`XF_CONV_F_` 0 命中；`XfSolver_ReportVerdict` 0 引用） | **有·真写**（实现内 `XfSolver_ReportVerdict(` 调用 **2** 处、`XF_CONV_F_` 写入 **2** 处） | **有·真写**（`XfSolver_ReportVerdict(` **2** 处、`XF_CONV_F_` **2** 处）⇒ **双通道** |
| **判定写在哪** | 无 | ctx 故障槽（`Solver/Fault.h`）· 收敛 `XF_STEP_CONVERGED` + 故障空；不收敛 `XF_STEP_TERM_MININC` + `XF_CONV_F_ITER_LIMIT` | 同形制；不收敛写 `XF_STEP_TERM_NOSOLUTION` + `XF_CONV_F_ITER_LIMIT` |
| **族私有槽** | **无**（`SolverInternal.h` 只有 `XF_FAMILY_TRANSIENT` / `XF_FAMILY_SPECTRAL`） | `XfTransientState` | `XfSpectralState` |
| **头注的诚实边界** | 无 | 有：「本族当前**不组装方程、不求解** ⇒ `XF_STEP_CONVERGED` = **执行性**，不得据此宣称求解已完成」（裁定 89 补） | 有：「本族当前**不求解特征值** ⇒ 报告的 `modeNums` 恒 0 ⇒ 是**分析计划**的自述，不是判据」 |
| **是否同一种** | — | **❌ 不是** | **❌ 不是** |

### 4.2 横向对照的一句话结论

> **Heat / Transient / Spectral 三者的「不收敛」互不同类：Heat = 模型病态（模型属性）· Transient = 执行性步长可行性（控制流属性）· Spectral = 数值线性代数迭代未达容差（数值属性）⇒ 三者唯一的共同点只是「都没算完」这一个笼统说法；因此「把 Heat 的定性照抄到别的族」（或反向照抄）都会失真 —— Transient 照抄 Spectral 会把「步长不可行」误报成「迭代未达容差」，Spectral 照抄 Heat 会把「Krylov 未达容差」误报成「模型病态」。**

### 4.3 防止照抄的三条具体防线

1. **别把 Transient 的「执行性」口径当通用口径**：裁定 89 明写 Transient 的 `XF_STEP_CONVERGED` 是「**本次步进可推进**」不是「物理量已收敛」⇒ Heat 族若照抄，会把「温度场算完没有」与「步子能不能迈」混同（**Heat 族的温度场是真实物理量** ⇒ 它的收敛判据**可以是**物理性的，与 Transient 不同）。
2. **别把 Spectral 的「双通道」当默认**：双通道之所以成立，是因为 `XF_LINALG_NO_CONVERGE` 的**段语义正确**（LINALG 段 = 「迭代未达容差」，任何编排层可用）⇒ **Heat 若引入的是编排层自己的迭代，且无段语义正确的码可用，就不该硬凑双通道** ⇒ 默认应是 Transient 范式（**纯状态码 0**）。
3. **别把 Heat 的「模型病态」当通用定性**：它是 Heat **特有**的因果归因（约束/材料）⇒ 对 Spectral（矩阵奇异）/Transient（步长下限）**都不成立**。

---

## 5. 必须先裁的决策点清单

> 全部条目**只列问题与读法，不代裁**；「倾向」栏是我的建议，最终以负责人裁定为准。

### D1（必裁）· Heat 族**是否需要** `XfConvergeFault` 通道（今天没有）

| 项 | 内容 |
|---|---|
| **问题** | `Heat.h` 今天**没有** fault 通道（`XF_CONV_F_` 0 命中、族级 `XfStepOutcome` 承诺 0 处）。是否要**预留/建立**该通道？ |
| **读法 A（维持现状）** | 不需要。理由：Heat 当前是线性问题 ⇒ 无迭代不收敛 ⇒ fault 槽**无内容可写** ⇒ 建了就是空承诺（裁定 73① 的处置）。 |
| **读法 B（先建通道）** | 需要。理由：① 承接符号 7 个**全在 ABI 基线**（裁定 73 事实④）⇒ **零公共面变化**、接入成本低；② Transient 已把范式跑通（裁定 88）⇒ 复用不新造；③ 若等族落地再补，族侧第一版实现很容易**先返状态码**（改公共头 = ABI 破坏）⇒ 返工成本高。 |
| **后果 A** | 族落地时需**新造**通道（公共面变更 ⇒ 走接口评审）⇒ 工期与 ABI 风险都更高。 |
| **后果 B** | 今天零改动（只登记）；代价是「登记 ≠ 豁免」⇒ 须写明**消零条件**（T1/T4 触发）与**责任项**。 |
| **我的倾向** | **倾向 B（先建通道，但今天只登记不写）**。理由：① 「Heat 线性」在**契约层**已不成立（§0.3 / §3.2 P1）⇒ 读法 A 的前提不稳；② 通道承载符号**全在 ABI 基线**⇒ B 的**今天成本≈0**；③ 裁定 88 已证明范式可跑通 ⇒ B 不新造机制。**反向风险**：若 Heat 永不引入迭代，B 会留下一处空通道（**可由裁定 77 的登记范式兜住**）。**供裁定。** |

### D2（必裁）· 若引入非线性，**判定与故障写进哪里**

| 读法 | 形态 | 后果 |
|---|---|---|
| **甲** | `XfHeat_Step` 返 `XF_OK` + 写 ctx fault 槽（**Transient 范式**：状态码 0） | 需 Heat 族私有槽（`SolverInternal.h` 加 `XF_FAMILY_HEAT`）⇒ **私有头改动（已在飞，须串行）**；公共面零变化。 |
| **乙** | 返**段语义正确**的状态码 **+** 写 fault 槽（**Spectral 范式**：双通道） | 要求 Heat 的不收敛**有一个段语义正确的码** ⇒ Heat 族**没有这样的码**（§2.1 B3–B6 全无）⇒ 须**新增段内码** ⇒ 公共面变更 ⇒ 走接口评审。 |
| **丙** | 只返状态码（**今天 Heat 的形态**，但换成新码） | **最省事但与总纲冲突**：`Core/Status.h` 头注（`Status.h:24–30`）+ `09 篇 §14` 的 **ADR-2**（`09 篇:1468`：「`XfStepOutcome` + `XfConvergeFault` 承载不收敛；状态码不承载」⇒ 否决「不收敛用错误码」）⇒ 不得采用。 |
| **我的倾向** | **倾向甲**。理由：① 裁定 73③ 已定「3′ 是**增补诊断通道**，不是取消状态码」，但**不要求**每个族都双通道；② Spectral 的双通道是**因为它段语义正确**才有，Heat 没有 ⇒ 乙要**先新增码**（成本与风险都更高）；③ 甲是 Transient 的**已验收**范式（裁定 88）。**前置**：D3 必须先定（「模型病态」怎么表达），否则甲里 `code` 与 `action` 的分工不定。**供裁定。** |

### D3（必裁）· 「模型病态」**应否有自己的码**

| 读法 | 后果 |
|---|---|
| **甲（不给码）** | 「模型病态」由 fault 通道的 **`action`** 承载：`XF_ACT_FIX_MODEL`（「模型非法必须改（不可用参数绕过）」）/ `XF_ACT_REVIEW_CONSTRAINT`（「检查约束/MPC/接触对定义」）/ `XF_ACT_REVIEW_MATERIAL`（「检查材料曲线」）+ `actionHint` 文字。⇒ **零新增码**；且**恰好对应** `Heat.h:130` 的「约束/材料病态」两字。 |
| **乙（给专属码）** | 新增一个 SOLVER 段码（如「模型病态」）⇒ 公共面变更 ⇒ 走接口评审；且**与 `XF_SOLVER_ENERGY_DIVERGE` 等预留码争夺同一段**（§D4）。 |
| **丙（沿用 `XF_BAD_PARAM`）** | 维持今天 ⇒ 但**段语义不符**（CORE 段「参数非法」≠ 模型病态）⇒ 且与同文件共同纪律段冲突（§1.3 G1）⇒ **不可持续**。 |
| **我的倾向** | **倾向甲**。理由：① 【事实】`XfConvergeAction` 枚举**已经**有 3 个精确对口的动作值（§0.3）⇒ 承载能力**已经存在**，不需要新码；② 裁定 73① 保留 Heat 的理由是「写进 fault 槽反而**丢失**『模型病态 ⇒ 改模型』这个明确信号」⇒ **甲不丢这个信号** ⇒ **裁定 73① 的理由在证据层面被推翻**（这是本报告 §0.3 的落点）；③ 乙要动公共面 ⇒ 在族尚未落地时动**为时过早**。**反向风险**：甲的前提是 Heat **真的**走 fault 通道（依赖 D1=读法 B、D2=读法甲）⇒ 若 D1 选 A，则甲不可行 ⇒ **D3 依赖 D1/D2**。**供裁定。** |

### D4（必裁）· 与 **`XF_SOLVER_ENERGY_DIVERGE`** 的关系

| 项 | 内容 |
|---|---|
| **事实** | ① `XF_SOLVER_ENERGY_DIVERGE` 是 SOLVER 段 4 号码（`Core/Status.h`），语义「能量平衡发散（数值结果不可信）」。② 【事实】`tools/failmatrix.py` 的 `RESERVED` 表**已登记**它，登记理由原文：「**消零条件**：同上（非线性族落地且 `Solver/Nonlinear.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED」⇒ **该码的归属族是 `Nonlinear`（非线性族），不是 Heat**。③ 【事实】`include/XF/Solver/Spectral.h` 的共同纪律段明写「**SOLVER 段码 = 制度性留空**（数值结果走 `XfStepOutcome` + `XfConvergeFault`）」⇒ 用 SOLVER 段码表达数值结果**与该纪律冲突**。 |
| **读法 A** | **Heat 永不消费该码**（它归 `Nonlinear` 族）⇒ Heat 若引入能量守恒判据，走 fault 的 **`XF_CONV_F_ENERGY`**（`Convergence.h` 枚举 3 号，「能量类未达标」）⇒ **零公共面变化**。 |
| **读法 B** | **Heat 可以消费**（热-结构耦合能量不守恒 ⇒ 能量发散）⇒ 则 `failmatrix.py` 的 `RESERVED` 登记理由**必须同批改**（消零条件从「`Nonlinear.h` 列进」扩到「`Heat.h` 也列进」）⇒ **登记表属负责人路权**（`tools/`）⇒ 须负责人改。 |
| **后果 A** | 无公共面变化；但若 Heat 落地能量判据，**能量发散只有 fault 一条通道**（无状态码）⇒ 与 Transient/Spectral 的做法**一致**（它们也没用 SOLVER 段码）。 |
| **后果 B** | 登记表要改（负责人路权）＋ 可能动 `Core/Status.h` 段内码表（公共面）⇒ 且与「SOLVER 段码 = 制度性留空」纪律**正面冲突** ⇒ 须一并裁「是否修改该纪律」。 |
| **我的倾向** | **倾向 A 为基线**。理由：① 「登记 ≠ 豁免」⇒ 登记表写明的归属是 `Nonlinear` 族，Heat 越界消费会**静默抹掉**该码的归属语义；② SOLVER 段「制度性留空」是 `Spectral.h` 共同纪律段**明写**的现行口径，Heat 单独破例会**制造族间不一致**；③ `XF_CONV_F_ENERGY` 已能承载能量类不达标 ⇒ 零成本。**反向风险**：若 Heat 的能量发散**确实**需要状态码（宿主要靠码分流而非读 fault）⇒ 则 A 不够 ⇒ 需 B + 改纪律。**供裁定。** |
| **⚠ 附带发现（不在本项路权，报负责人）** | 【事实】**SOLVER 段码表在 `txt/XF/09_非线性与线性求解设计.md §7.6` 与 `include/XF/Core/Status.h` 之间存在实质分歧**：`09 篇 §7.6` 列 `XF_SOLVER_NO_STEP`(1) / `XF_SOLVER_SPEC_MISMATCH`(2) / `XF_SOLVER_TANGENT_SINGULAR`(3) / `XF_SOLVER_CUTBACK_EXHAUSTED`(4) / `XF_SOLVER_ARCLEN_FAILED`(5) / `XF_SOLVER_SNAPBACK`(**6**) / `XF_SOLVER_DAMPING_INVALID`(7) / `XF_SOLVER_ARCLEN_DISABLED`(8) / `XF_SOLVER_LINALG_FALLBACK`(9)；而 `Core/Status.h` 是 `XF_SOLVER_NO_CONVERGE`(1) / `XF_SOLVER_STEP_CUTBACK_MAX`(2) / `XF_SOLVER_SNAPBACK`(**3**) / `XF_SOLVER_ENERGY_DIVERGE`(4) / `XF_SOLVER_COUPLE_NOT_CONV`(5) ⇒ **同名 `XF_SOLVER_SNAPBACK` 序号冲突（3 vs 6）**，另有 4 个码只在 `Status.h`、8 个码只在 `09 篇`。⇒ **任何「Heat 该用哪个 SOLVER 段码」的讨论都建立在这张分歧表上** ⇒ 建议**先裁这张表哪个是准**，再裁 D4。**本项只报不改。** |

### D5（建议裁）· 今天 `Heat.h` **文件内自相矛盾**（G1）要不要现在修

| 读法 | 后果 |
|---|---|
| **甲（现在修）** | 改 `Heat.h:129–130` 的 `@return`（纯散文 ⇒ 零 ABI）⇒ 但**与裁定 73①「不改」+ 队列项纪律「本轮不改」正面冲突** ⇒ 需负责人明写授权。 |
| **乙（只登记不改）** | 登记「`Heat.h` 共同纪律段 vs `XfHeat_Step` 的 `@return` 对撞」+ 消零条件（T1/T4 触发时同批修）+ 责任项 ⇒ 遵从裁定 73① 与队列项纪律（**登记 ≠ 豁免**）。 |
| **我的倾向** | **倾向乙**。理由：① 裁定 73① 已**显式接受** Heat 的实质定性（且理由是「保留模型病态信号」，非「忽略矛盾」）⇒ 实质问题已裁；② 今天改散文**没有任何行为可对齐**（实现是桩）⇒ 改了也是「空转」；③ 队列项纪律明写「本轮**不改** · 本项是**前瞻性复核**，不是当前缺陷」。**反向风险**：若 Heat 头因**其它原因**被动修改 ⇒ **必须同批修 G1**（否则矛盾被固化进 ABI 快照）。**供裁定。** |

### D6（建议裁）· 「不收敛」的定性要不要**现在**就从「模型病态」扩成「双来源」

| 读法 | 后果 |
|---|---|
| **甲（现在扩）** | `Heat.h` 散文立即写明「不收敛有两个来源：数值迭代（走 fault）/ 模型病态（走 fault 的 action）」⇒ **契约先行**（`Transient.h` / `Spectral.h` 都是先有散文再落地）。 |
| **乙（等族落地再扩）** | 维持契约与实现同步推进 ⇒ 等 T4 触发时再一并改（散文 + 矩阵行 + 几何）。 |
| **我的倾向** | **倾向乙**。理由：① T1 虽已在**散文层**触发，但 T4（实现非桩）**未触发** ⇒ **判据没有可对齐的行为**；② §3.2 结论：裁定 73① 的「不改」今天仍然对（桩 ⇒ 行为不变）⇒ 提前改只增加无行为可对齐的契约漂移；③ 真正的风险不是「定性不全」，而是「族落地时忘了改」⇒ 应对办法是**把 §3.3 的 T1–T6 写进队列项的消零条件**（登记范式），而不是今天改散文。**供裁定。** |

---

## 6. 门禁对账清单

### 6.1 三道门禁的**当前实测基线**（只读运行，附录 A.4 有完整输出）

| 门禁 | 命令 | 当前结果 | 与 Heat 的关系 |
|---|---|---|---|
| `tools/prose_matrix_check.py` | `python3 tools/prose_matrix_check.py --root .` | **exit=0**；扫描 63 头 / 对账 288 入口 / 登记表 60 码；**PM001 0**、PM002 12、PM003 1、PM004 317 | Heat.h 命中 **10 条 PM004**（`XF_NOT_IMPLEMENTED`×5 + `XF_OVERFLOW`×5，共同纪律段已声明 ⇒ 已知约定、**不判红**）；**PM001 = 0** ⇒ **Heat 头今天散文↔矩阵是对齐的** |
| `tools/failmatrix.py` | `python3 tools/failmatrix.py --root .` | **exit=0**；**0 违规**、1 告警（W003，落在 `src/Linalg/Sparse/Csr.cpp:1061`，**与 Heat 无关**）、11 登记（别名 0 + 预留 11） | **Heat.h 命中 0 条** ⇒ 矩阵块与 `Core/Status.h` 登记表**双向对账干净** |
| `tools/matrix_geom.py` | `python3/tools/matrix_geom.py --root .` | **exit=0**；345 码行（289 数据行 + 56 续行）/ 292 出参单元格；**0 违规** | **Heat.h 命中 0 条** ⇒ 几何对齐 |

### 6.2 若 Heat 头要动，**必须同批**改什么

| 触发 | 必须同批改的**具体位置** | 判据 / 门禁后果 |
|---|---|---|
| **加一个失败码到 `XfHeat_Step` 的矩阵行** | ① `Heat.h` 的 `XfHeat_Step` 行（矩阵块 `Heat.h:172`）**码列**；② 该入口 `@return`/`@note` 散文（`Heat.h:129–132`）**同步** | 【事实】**码列余量只剩 1**（见 §6.3）⇒ 加 `XF_LINALG_NO_CONVERGE`（23 字符）会使码列**侵入出参区** ⇒ **MG004 判红**（溢出余量 < 1）⇒ 必须**改用续行**或**加宽分隔线并右移第三组**。散文与矩阵不同步 ⇒ **PM001 判红**（散文有·矩阵无）。 |
| **用续行承载加长的码列** | 按 `include/XF/Mesh/Topology.h` 的**续行约定**（裁定 86 D5 沿用）：① 首行末尾码后带 `/`、**出参单元格写在首行**；② 续行**只带剩余码**、**不写出参**、**码列仍对齐同一 G2 锚** | 【事实】Topology.h 续行实测：续行 入口@-1、码列起点 = G2（Δ=0）、出参@-1（**无出参单元格**）⇒ 门禁按「56 个续行」单独判定。 |
| **散文改而矩阵不改** | — | ⇒ **PM001 判红**（真实契约缺口，裁定 162 ⑤：**只有 PM001 判红**）⇒ 必须同批改矩阵行 |
| **矩阵改而散文不改** | — | ⇒ **PM002**（矩阵有·散文未提 ⇒ **已知约定，不判红**）⇒ 仍建议同批改散文（避免下一轮被 PM001 反咬） |
| **Heat 族开始真返某个非 `XF_NOT_IMPLEMENTED` 的码** | ① 该码必须**先归档进 `Core/Status.h`**（否则 **W001 未归档码 ⇒ 判红**）；② 必须**列进 Heat 的矩阵行**（否则 **W003**）；③ 若该码是**段内预留码**（如 `XF_SOLVER_ENERGY_DIVERGE`），必须**同批改 `tools/failmatrix.py` 的 `RESERVED` 登记表**（否则 W002 告警 + 登记失效提示） | ⚠ 【事实】**W003 对生成桩整文件跳过**（`XF_STUB_GENERATED` 哨兵，裁定 86 门禁盲区）⇒ **Heat 桩真返的码无门禁兜底** ⇒ 矩阵行必须**手写**该码。 |
| **Heat 头动 ⇒ ABI** | 纯散文 / 纯空白 ⇒ ABI 快照零变化（`abi.py --check` 应仍「快照一致」）；**任何签名/结构体改动 ⇒ 公共面变更 ⇒ 走接口评审** | 本项**不动**任何头 ⇒ 无 ABI 风险 |

### 6.3 Heat 失败矩阵块的**几何列位**（实测，供改稿时对位）

【事实】用 `tools/matrix_geom.py` **自带的解析器**测得（附录 A.5）：

- 记号行 `Heat.h:166` · 分隔线行 `Heat.h:169` · 分隔线 3 组横线 **(起点, 长度) = (5,19) / (25,47) / (73,20)**
- ⇒ **G2（码列锚）= 25** · **G3（出参锚）= 73**
- 5 个数据行**全部**：码列区间 `[25, 72)`（**Δ码 = 0**）· 出参单元格 **@73**（**Δ出参 = 0**）· **溢出余量 = 1**
- 表头标签同锚：「失败状态码」**@25** · 「出参」**@73**
- ⇒ **码列恰好用满 47 列**（`XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW` = 47 字符）⇒ **余量 1 是硬约束** ⇒ **任何加码都必须改续行或加宽分隔线**（裁定 76：全仓最小余量就是 1，门禁须容许余量 1 而不判红）
- ⇒ 续行模板（`Topology.h` 实测）：G2=30 / G3=90；续行 **入口@-1 · 码列起点 = G2（Δ=0）· 出参@-1** ⇒ Heat 若用续行，**续行码列也须从 25 起**

### 6.4 门禁对账的一句话

> **Heat 头今天三道门禁全绿（PM001 0 / 0 违规 / 0 违规），但它的码列余量只剩 1 ⇒ 「加码」这件事在 Heat 头里不是纯文本编辑，而是必须连带「矩阵行 +（必要时）续行 + 分隔线列位 + 散文」四件同批的事；且若 Heat 族落地真返新码，还须同批动 `Core/Status.h`（W001）与 `tools/failmatrix.py` 的 `RESERVED` 登记表（预留码归属）—— 后者属负责人路权。**

---

## 7. 未能确定（**不猜**）

1. **Heat 族「时间步降到下限」的具体判据**（下限是什么、相对还是绝对、几步之后触发）：`Heat.h` 散文**只写**「时间步降到下限仍不收敛」，**未写判据** ⇒ 本报告**不推测**。
2. **「约束/材料病态」如何被识别**（哪个判据把它与「数值不收敛」分开）：`Heat.h` **无任何判据文字** ⇒ 未定。
3. **辐射 Picard 迭代的容差与上限**：`Heat.h:131–132` 只写「通常 2–3 次」，**未写容差/上限** ⇒ 未定（`11 篇 §2.6` 只给辐射模型与互易性，**未给迭代判据** ⇒ 见附录 B 路权外披露）。
4. **`09 篇 §7.6` 与 `Core/Status.h` 的 SOLVER 段码表**哪张是准（见 §D4 附带发现）⇒ **须负责人裁定**，本项不代裁。
5. **`Heat.h` 的 `@return` 承诺「不收敛返回 `XF_BAD_PARAM`」当年是「有意设计」到什么程度**（裁定 73⑦ 引了原文，但未展开设计依据）⇒ 未定；本报告只陈述**原文与当前码表语义的落差**。

---

## 附录 A：复现命令与实测输出摘要

> 全部命令在 **WSL Ubuntu-26.04** 侧执行（`wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && …"`）；Python3 仅 WSL 侧可用。临时脚本落 `build/hn_*.py`（已 gitignored）。

### A.1 入口普查（§1.1）

```bash
# 跨行签名合并后的入口普查（脚本 build/hn_fix.py）
python3 build/hn_fix.py
```

实测输出摘要：

```
  入口总数 = 5
  ctx 首参入口数 = 4 （裁定 73 记 Heat=4）
    XfHeat_Defaults        声明行 107      签名(XfHeatConfig* cfg)
    XfHeat_AskEnthalpy     声明行 122      签名(void* ctx, XfField x, XfField h)
    XfHeat_Step            声明行 135      签名(void* ctx, const XfHeatConfig* cfg, double time)
    XfHeat_ViewFactor      声明行 150-151  签名(void* ctx, const int64_t* faces, int32_t count, double* view)
    XfHeat_AskTemperature  声明行 163      签名(void* ctx, int64_t stepId, XfField* temp)
  失败矩阵块内数据行入口 = ['XfHeat_Defaults', 'XfHeat_AskEnthalpy', 'XfHeat_Step', 'XfHeat_ViewFactor', 'XfHeat_AskTemperature'] 共 5 行
  矩阵行覆盖全部入口 = True
```

### A.2 码命中与实现侧真返（§1.1 / §2.1）

```bash
python3 build/hn_summary.py   # §1/§2 段
```

实测输出摘要：

```
Heat.h 内 XF_MATH_NO_CONVERGE        命中 0 次
Heat.h 内 XF_MATH_SINGULAR           命中 0 次
Heat.h 内 XF_LINALG_SINGULAR          命中 0 次
Heat.h 内 XF_LINALG_NO_CONVERGE       命中 0 次
Heat.h 内 XF_LINALG_ILL_COND          命中 0 次
Heat.h 内 XF_SOLVER_NO_CONVERGE       命中 0 次
Heat.h 内 XF_SOLVER_ENERGY_DIVERGE    命中 0 次
Heat.h 内 XF_CONV_F_                  命中 0 次
Heat.h 内 XF_ACT_                     命中 0 次
Heat.h 内 XF_BAD_PARAM                命中 14 次
Heat.h 内 XF_NOT_IMPLEMENTED          命中  7 次
Heat.h 内 XF_OVERFLOW                 命中  7 次
实现侧真返的码（src/Solver/Heat/Stub.cpp）: {'XF_NOT_IMPLEMENTED': 5}
桩文件数 = 1 ；非桩实现存在 = False
```

### A.3 触发条件 T1–T6 的当前取值（§3.3.2）

```bash
python3 build/hn_summary.py   # §3 段   +   python3 build/hn_fix.py   # T3 精确化
```

实测输出摘要：

```
T1 Heat.h 含迭代/非线性语义（辐射 Picard）              = True
T2 Heat.h 引用 XF_CONV_F_*                              = False
T3 Heat.h 族级引用 XfStepOutcome/XfConvergeFault        = False   （精确化后）
T4 src/Solver/Heat/ 出现非桩实现                        = False
T5 SolverInternal.h 出现 XF_FAMILY_HEAT                 = False
T6 Heat.h 的 @return 用段语义不符的码表达不收敛           = True
⇒ 已触发条件数 = 2   (T1 + T6)

T3 精确化实测：Heat.h 中 XfStepOutcome / XfConvergeFault 的全部出现位置
    L181: *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
    L182: *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
  ⇒ 两处均在共同纪律段（起于 L177），非任何入口的承诺 ⇒ 族级承诺 = False
族私有槽现状（src/Solver/SolverInternal.h）: XF_FAMILY_TRANSIENT / XF_FAMILY_SPECTRAL
```

### A.4 三道门禁基线（§6.1）

```bash
python3 tools/prose_matrix_check.py --root . ; echo "EXIT=$?"
python3 tools/failmatrix.py --root .                ; echo "EXIT=$?"
python3 tools/matrix_geom.py --root .               ; echo "EXIT=$?"
```

实测输出摘要：

```
prose_matrix_check: 扫描 63 个公共头（43 个含失败矩阵块 / 20 个无块，本门禁不覆盖） / 对账 288 个入口 / 状态码登记表 60 码
prose_matrix_check: 发现 330 处差异（PM001 0、PM002 12、PM003 1、PM004 317）
  Heat.h 命中 10 条（其中 PM001 = 0）
failmatrix: 发现 0 处违规（0）；告警 1 处（W003 1）；登记 11 处（别名 0 项、预留 11 项）
  Heat.h 命中 0 条
matrix_geom: 判定 345 个码行（289 个入口数据行 / 56 个续行） / 292 个出参单元格
matrix_geom: 发现 0 处违规（0）
  Heat.h 命中 0 条
```

### A.5 几何列位（§6.3，复用门禁自带解析器）

```bash
python3 build/hn_geom2.py
```

实测输出摘要：

```
Heat.h 失败矩阵块：记号行 166 / 分隔线行 169 / 组(起点,长度)=[(5,19), (25,47), (73,20)]
⇒ 码列锚 G2 = 25   出参锚 G3 = 73
  行170 入口@ 3 码列[25,72) Δ码=+0 出参@73 Δ出参=+0 余量= 1  XfHeat_Defaults
  行171 … 行174 同上（5 行全部 Δ=+0，余量 = 1）
表头：「失败状态码」@ 25  「出参」@ 73

Topology.h 续行约定：分隔线行 298 / G2=30 G3=90
  行299 入口@ 5 码列[30,85) Δ=+0 出参@ 90
  行300 入口@-1 码列[30,51) Δ=+0 出参@-1     ← 续行：无入口名、码列同锚、无出参单元格
```

### A.6 SOLVER 段码表对账（§D4 附带发现）

```bash
python3 build/hn_solver_seg.py
```

实测输出摘要：

```
Core/Status.h : XF_SOLVER_NO_CONVERGE(1) / XF_SOLVER_STEP_CUTBACK_MAX(2) / XF_SOLVER_SNAPBACK(3)
                / XF_SOLVER_ENERGY_DIVERGE(4) / XF_SOLVER_COUPLE_NOT_CONV(5)
09 篇 §7.6    : XF_SOLVER_NO_STEP(1) / XF_SOLVER_SPEC_MISMATCH(2) / XF_SOLVER_TANGENT_SINGULAR(3)
                / XF_SOLVER_CUTBACK_EXHAUSTED(4) / XF_SOLVER_ARCLEN_FAILED(5) / XF_SOLVER_SNAPBACK(6)
                / XF_SOLVER_DAMPING_INVALID(7) / XF_SOLVER_ARCLEN_DISABLED(8) / XF_SOLVER_LINALG_FALLBACK(9)
同名但序号不同: {'XF_SOLVER_SNAPBACK': ('3', '6')}   ⇒ 序号冲突
```

---

## 附录 B：读过的文件清单（**路权外披露**）

### B.1 readScope 内（队列项 `readScope` 明确授权）

- `include/XF/Solver/Heat.h` —— 全文
- `txt/XF/09_非线性与线性求解设计.md` —— §7（`§7.3` 数据结构 / `§7.4` 规则引擎 / `§7.6` SOLVER 段状态码）+ 全文目录
- `docs/DEFECTS/evidence/math_noconverge_scope.md` —— 全文（195 行）〔前序证据件，本项的直接方法先例〕

### B.2 readScope 外（**披露**：只读、未改）

| 文件 | 读它是为了什么 |
|---|---|
| `include/XF/Core/Status.h` | 码表语义 + 段内码表（brief 明确要求「`Core/Status.h` 的码表语义」） |
| `include/XF/Solver/Transient.h` · `src/Solver/Transient/Transient.cpp` | 裁定 88 的落地范式（横向对照） |
| `include/XF/Solver/Spectral.h` · `src/Solver/Spectral/Spectral.cpp` | 双通道口径（横向对照；裁定 78/87） |
| `include/XF/Solver/Fault.h` · `include/XF/Solver/Convergence.h` | `XfStepOutcome` / `XfConvergeFault` / `XfConvergeFaultCode` / `XfConvergeAction` 的定义（`XF_ACT_FIX_MODEL` 的依据） |
| `include/XF/Solver/LayerCtx.h` · `src/Solver/SolverInternal.h` | `familyState` 挂载点契约 + 族私有槽现状（T5 的判据） |
| `src/Solver/Heat/Stub.cpp` | Heat 族实现侧真返什么（§2.1 的「实现侧」栏） |
| `src/Core/Service/Status.cpp` | 严重级逐码登记（`XF_BAD_PARAM` ⇒ SERIOUS 的依据） |
| `include/XF/Mesh/Topology.h` | 续行约定的现成模板（§6.3） |
| `include/XF/Solver/Coupled.h` | 裁定 86 的续行先例是否已落地（**实测：尚未落地**，该头**无**失败矩阵块 ⇒ 模板只能取 `Topology.h`） |
| `include/XF/Solver/Nonlinear.h` | 仅据命中行核对其 fault 语义（未通读） |
| `docs/DEFECTS/D-10-dense-rulings.md` | 裁定 73 / 78 / 85 / 86 / 88 原文（按符号名定位） |
| `docs/BACKLOG/queue.json` | 队列项 `GATE-HEAT-NOCONVERGE` 的登记文本 + 裁定 73 登记段 |
| `tools/failmatrix.py` · `tools/prose_matrix_check.py` · `tools/matrix_geom.py` | 门禁口径 + `RESERVED` 预留码台账（**只读，只复用其解析器，未改一字**） |
| `txt/XF/11_热传导与流体求解设计.md` | Heat 族的物理设计（§2.5 相变 / §2.6 辐射）—— 判定「辐射路径是否本就有迭代」 |

### B.3 并行写者状态（成稿时 `git status --porcelain`）

```
 M docs/BACKLOG/queue.json
 M docs/DEFECTS/D-10-dense-rulings.md
 M include/XF/Solver/Spectral.h
 M src/CMakeLists.txt
 M src/Linalg/Precond/Precond.cpp
 M src/Solver/Analysis/Analysis.cpp
 M src/Solver/SolverInternal.h
D  src/Solver/Spectral/Stub.cpp
 M tests/CMakeLists.txt
 M tests/Unit/Linalg/TestPrecondAmg.cpp
 M tests/Unit/Solver/TestAnalysis.cpp
?? docs/DEFECTS/evidence/amg_dense_threshold.md
?? docs/DEFECTS/evidence/heat_noconverge_class.md   ← 本项交付物（本报告）
?? src/Solver/Spectral/
?? tests/Unit/Solver/TestSpectral.cpp
```

⇒ 计数：**M = 10 · D = 1 · ?? = 4**（其中 1 项 ?? 是本报告自身）。
⇒ **`include/XF/Solver/Heat.h` 不在修改列表内** ⇒ 本报告关于 Heat 头的全部实测**对应 HEAD `c46c432` 的工作树状态**。
⇒ ⚠ 上述 M/D 项**全部是并行写者所致**（Spectral 族落地 + AMG + 队列/裁定同步），**本项一个字节都没碰**（逐文件核对见附录 B.4）。

### B.4 逐文件核对：哪些文件**不是**本项改的

【事实】核对命令与输出（`build/hn_final_check.sh` 第 4 段）：

```bash
for f in include/XF/Solver/Heat.h include/XF/Core/Status.h include/XF/Solver/Transient.h \
         include/XF/Solver/Spectral.h include/XF/Solver/Fault.h include/XF/Solver/Convergence.h \
         include/XF/Solver/LayerCtx.h src/Solver/SolverInternal.h src/Solver/Heat/Stub.cpp \
         src/Core/Service/Status.cpp tools/failmatrix.py tools/prose_matrix_check.py \
         tools/matrix_geom.py docs/BACKLOG/queue.json docs/DEFECTS/D-10-dense-rulings.md \
         CMakeLists.txt src/CMakeLists.txt tests/CMakeLists.txt; do
  git diff --quiet HEAD -- "$f" && echo "  未改  $f" || echo "  已改  $f"
done
```

实测输出摘要：

```
  未改  include/XF/Solver/Heat.h          未改  include/XF/Solver/Fault.h
  未改  include/XF/Core/Status.h          未改  include/XF/Solver/Convergence.h
  未改  include/XF/Solver/Transient.h     未改  include/XF/Solver/LayerCtx.h
  未改  src/Solver/Heat/Stub.cpp          未改  src/Core/Service/Status.cpp
  未改  tools/failmatrix.py               未改  tools/prose_matrix_check.py
  未改  tools/matrix_geom.py              未改  CMakeLists.txt
  已改  include/XF/Solver/Spectral.h      已改  src/Solver/SolverInternal.h
  已改  docs/BACKLOG/queue.json           已改  docs/DEFECTS/D-10-dense-rulings.md
  已改  src/CMakeLists.txt                已改  tests/CMakeLists.txt
```

⇒ 「已改」6 项**全部是并行写者**（Spectral 族落地 / 队列与裁定同步），**本项未触碰**（本项只在 `build/` 下写临时脚本 + 本报告一个文件）。
⇒ **三道门禁在成稿后复跑仍全绿**：`prose_matrix_check` EXIT=0 · `failmatrix` EXIT=0 · `matrix_geom` EXIT=0。

---

> **本项到此为止：只出报告，未改任何源文件 / 头文件 / 测试 / CMake / 队列 / 裁定文档；未代裁；未 `git add` / `commit` / `push`。**
