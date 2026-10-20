# `DOC-SOLVER-SEG-TABLE` 对账报告 —— 09 篇 §7.6 的 SOLVER 段码表 ↔ `include/XF/Core/Status.h`

> **本报告只对账 SOLVER 段**（其他段不在本项范围）⇒ **只改 `txt/XF/09_非线性与线性求解设计.md` 的 §7.6 码表**，
> **未改 `Core/Status.h`（码表的定义处 = 权威源）**，未改 `include/` / `src/` / `tests/` / 队列 / 裁定文档，
> **未 `git add` / `commit` / `push`**。
> 任务：`DOC-SOLVER-SEG-TABLE`（`docs/BACKLOG/queue.json:3893-3912` · 开工时 `status=ready` / `owner=null`；
> **负责人已于交稿期间改为 `status=in-flight` / `owner=worker-solver-seg`** · `owns=["txt/XF/09_非线性与线性求解设计.md"]`）
> 来源：`docs/DEFECTS/D-10-dense-rulings.md` **裁定 96**（`D-10:2403`）
> 交稿：2026-10-20 · 复核对象：`txt/XF/09_非线性与线性求解设计.md`（改动前 1575 行 / 改动后 1605 行）

---

## 0. 一句话结论

> **裁定 96 记的「序号冲突」是真实存在的，但只说了冲突的九分之一** —— 实测两张表的**同名码只有 1 个**
> （`XF_SOLVER_SNAPBACK`）：**4 个码只在 `Core/Status.h`**、**8 个码只在 09 篇** ⇒ 冲突**不止序号**，
> 还有**码名集合分歧**（属设计意图分歧 ⇒ 已如实登记、**未代裁**）。
> ⇒ 本次已做的订正：把 09 篇 §7.6 的码表按**登记状态拆成两部** —— 上半部是**已登记**的 5 个码
> （段内序号逐字取自 `Core/Status.h`），下半部是**设计稿拟增、尚未登记**的 8 个码（拟用序号标注**作废**）
> ⇒ **9 篇不再与权威源矛盾，且一个码名、一个语义都没丢**。

---

## 1. 取证方法与实测摘要

### 1.1 命令（脚本落 `build/`，已 gitignored；本次未新增任何仓内跟踪文件）

```
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_solverseg_probe.sh    # 码名命中分布
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_solverseg_probe2.sh   # 严重级实现 / 行字节 / 跨篇引用
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_solverseg_probe3.sh   # failmatrix 预留登记 / 制度性留空
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_solverseg_probe4.sh   # 引号字节 / 编码事实
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_solverseg_probe5.sh   # 章节定位 / 全 txt/ 引用图
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_verify1.sh            # diff 范围 / 编码复验
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_gates.sh              # 三门禁
wsl -d Ubuntu-26.04 -- bash /mnt/e/MiniMax/XF/build/w_final.sh              # 终测数据
```

### 1.2 实测输出摘要（逐条，非目标值）

| # | 事实 | 实测 |
|---|---|---|
| E-1 | **权威侧 SOLVER 段共 5 个码** | `include/XF/Core/Status.h:215-220`：`XF_SOLVER_NO_CONVERGE`(1) / `XF_SOLVER_STEP_CUTBACK_MAX`(2) / `XF_SOLVER_SNAPBACK`(3) / `XF_SOLVER_ENERGY_DIVERGE`(4) / `XF_SOLVER_COUPLE_NOT_CONV`(5) ⇒ **段内序号 1–5，无空洞** |
| E-2 | **09 篇 §7.6 原表共 9 行 / 9 个码** | 改动前 `09:1026-1034`，段内序号 1–9（**9 行连续**） |
| E-3 | **两表同名码只有 1 个** | 交集 = {`XF_SOLVER_SNAPBACK`} ⇒ **权威侧独有 4 个 + 09 篇独有 8 个** ⇒ 冲突**不止序号** |
| E-4 | **裁定 96 的示例方向写反了** | 裁定原文（`D-10:2403`）：「`XF_SOLVER_SNAPBACK` 在 **09 篇写 3**、在 `Status.h` **写 6**」；**实测相反**：**09 篇 = 6**（原 `:1031`）、**`Status.h` = 3**（`:218`）⇒ **冲突本身成立，示例的方向反了**（派工 brief 沿用了该反例）。组员原始报告 `heat_noconverge_class.md:454` 写的是「同名但序号不同: {'XF_SOLVER_SNAPBACK': ('3', '6')}」——其中 **3 在 `Status.h`、6 在 09 篇** ⇒ **组员原始报告的方向是对的，抄进裁定时反了** |
| E-5 | **权威侧序号被单测锁定** | `tests/Unit/TestCore.cpp:139-143` 逐条断言 5 个码的 `XF_SEG_SOLVER` + 段内序号 1–5 ⇒ **序号是 ABI 级事实，不能凭文档改** |
| E-6 | **权威侧文本表逐个落地** | `src/Core/Service/Status.cpp:239-243` 的 5 个 `case` → `kTextSolNoConv` / `kTextCutbackMax` / `kTextSnapback` / `kTextEnergyDiv` / `kTextCoupleOsc`（文案在 `:125-129`） |
| E-7 | **严重级实测：5 码全为 SERIOUS** | `src/Core/Service/Status.cpp:151-178` 的 `XfStatus_Severity` 按**逐码登记**判级：MILD 名单 = {`XF_NOT_IMPLEMENTED`, `XF_ELEM_NOT_SUPPORTED`, `XF_IO_UNSUPPORTED`}；FATAL 名单 = {`XF_OOM`, `XF_INVALID_DATA`, `XF_MESH_DUPLICATE`, `XF_MESH_NON_MANIFOLD`, `XF_LINALG_ILL_COND`} ⇒ **SOLVER 段 5 码均不在名单内 ⇒ 一律 SERIOUS** |
| E-8 | **5 码已登记进 `failmatrix.py` 的 `RESERVED` 表** | `tools/failmatrix.py:267-294` 逐条登记 5 个码 ⇒ 是「**段内预留码**」（"有意保留"⇒ 消音不消迹）；其中 `XF_SOLVER_NO_CONVERGE` 的登记结论是「**制度性留空** ⇒ **不消零**」（`:267-274`），其余 4 码是「判据尚未落地 ⇒ 纯预留」 |
| E-9 | **09 篇 8 个拟增码在代码树中命中全 0** | 逐名 grep（`include/` `src/` `tests/` 各 **0** 命中 · `tools/` 各 **0** 命中 · `Core/Status.h` 各 **0** 命中）⇒ **未登记**（对照：权威侧 5 码各 `include/src/tests` **3** 命中 · `tools` **1** 命中 · `Status.h` **1** 命中） |
| E-10 | **「SOLVER 段码 = 制度性留空」是现行纪律** | `include/XF/Solver/Spectral.h:253` 明写：「**SOLVER 段**码 = **制度性留空**（数值结果走 `XfStepOutcome` + `XfConvergeFault`，`09 篇 §7`）」 |
| E-11 | **串行纪律：本项是 `DOC-CONTRACT-5-RESIDUAL` 的前置** | `queue.json` 实测（开工时）：`DOC-SOLVER-SEG-TABLE` = `status=ready` / `owns=[09 篇]` / `blockedBy=None`；`DOC-CONTRACT-5-RESIDUAL` = `status=blocked` / `blockedBy=['DOC-SOLVER-SEG-TABLE']` ⇒ **09 篇无并行写者**，同文件并行的风险已排除（交稿期间负责人已把本项置 `in-flight`，`DOC-CONTRACT-5-RESIDUAL` 仍 `blocked`） |
| E-12 | **09 篇内 `XF_SOLVER_` 的引用面只有 3 处** | 改动前：`09:1026-1034`（表 9 行）+ `09:1037`（关键澄清散文）+ `09:1417`（**§12 全流程伪代码**引用 `XF_SOLVER_CUTBACK_EXHAUSTED`）⇒ **`:1417` 的引用决定了「不能直接删掉 8 个拟增码」**（删了会在同篇留下悬空引用，而 `:1417` 不在本项路权内）<br>**改动后行号后移 +30**：表行 → `:1043` · 关键澄清 → `:1066`（其引用行 `:1067`）· §12 伪码 → `:1447` |
| E-13 | **改动后 09 篇的码名集合 = 5 已登记 + 8 拟增** | 改动后 `grep -c '^| \`XF_SOLVER_'` = **13** 行（5 + 8）⇒ **一个码名都没丢** |

---

## 2. 逐条对账表（权威侧 **5 码** × 09 篇对应行 × 判定）

**判定口径**：**一致** = 号 / 名字 / 语义三项全对 · **序号错** = 名字对得上、号对不上 ·
**名字错** = 该行（或缺行）所指的宏名在权威侧不存在 / 权威侧该码在 09 篇无对应行 ·
**语义差异** = 名字与号对得上，但语义表述与权威注释**冲突**（不止序号）。

| # | 权威侧码（`Core/Status.h`） | 号 | 权威侧语义注释 | 09 篇对应行（改动前） | 判定 |
|---|---|---|---|---|---|
| 1 | `XF_SOLVER_NO_CONVERGE` | 1 | 迭代达上限仍未满足准则（数值结果，非内核失败）〔+ `:216` 续行：细节走 `XfConvergeFault`，**不入状态码**〕 | **无对应行**（09 篇原表 9 行无此名） | **名字错（09 篇缺行）** ⇒ 号 / 语义亦随之缺 |
| 2 | `XF_SOLVER_STEP_CUTBACK_MAX` | 2 | 步长二分达上限（无法再缩小） | **无对应行** | **名字错（09 篇缺行）** ⇒ 号 / 语义亦随之缺 |
| 3 | `XF_SOLVER_SNAPBACK` | 3 | 弧长法检测到 snap-back（需换弧长参数化） | `:1031` `XF_SOLVER_SNAPBACK`（号 = **6**） | **序号错**（名字一致；语义为**精简表述**，缺「弧长法」「需换弧长参数化」⇒ **属细节缺失、非冲突**，已登记不代裁） |
| 4 | `XF_SOLVER_ENERGY_DIVERGE` | 4 | 能量平衡发散（数值结果不可信） | **无对应行** | **名字错（09 篇缺行）** ⇒ 号 / 语义亦随之缺 |
| 5 | `XF_SOLVER_COUPLE_NOT_CONV` | 5 | 耦合不收敛（位移-力相对变化或相位差超限） | **无对应行** | **名字错（09 篇缺行）** ⇒ 号 / 语义亦随之缺 |

**判定分布（权威侧 5 码）**：**序号错 1 · 名字错（缺行）4 · 一致 0 · 语义差异 0**（另有 1 处**语义细节缺失**，见第 3 行备注）。
**本表行数 = 5 = 权威侧 SOLVER 段码数，无遗漏。**

### 2.1 反向对账（09 篇有、权威侧无的 **8 码**）

> ⚠ **反向表不属于上表 5 行**（上表严格以权威侧码数为准）⇒ 另列，供负责人裁「登记还是作废」。

| 09 篇原行 | 号 | 语义 | 权威侧 | 判定 |
|---|---|---|---|---|
| `:1026` `XF_SOLVER_NO_STEP` | 1 | 步序非法（步序号不连续/引用未定义步） | **不存在** | **名字错**（未登记） |
| `:1027` `XF_SOLVER_SPEC_MISMATCH` | 2 | `structSize` 或选项组合非法（如弧长已启用又指定位移控制） | **不存在** | **名字错**（未登记） |
| `:1028` `XF_SOLVER_TANGENT_SINGULAR` | 3 | 切线分解遇零/近零主元，**且**已由 `XfConvergeFault` 报告过 | **不存在** | **名字错**（未登记） |
| `:1029` `XF_SOLVER_CUTBACK_EXHAUSTED` | 4 | 切割次数耗尽（**注意：若走 `XfStepOutcome` 路径则不产生本码**，本码仅供"宿主强制以错误终止"的入口） | **不存在** | **名字错**（未登记） |
| `:1030` `XF_SOLVER_ARCLEN_FAILED` | 5 | 弧长法交叉点求解失败 | **不存在** | **名字错**（未登记） |
| `:1032` `XF_SOLVER_DAMPING_INVALID` | 7 | 阻尼/黏性参数非法（非正、非有限） | **不存在** | **名字错**（未登记） |
| `:1033` `XF_SOLVER_ARCLEN_DISABLED` | 8 | 请求弧长但该步类型不支持 | **不存在** | **名字错**（未登记） |
| `:1034` `XF_SOLVER_LINALG_FALLBACK` | 9 | 已降级到迭代法（**MILD**：结果通常仍可用） | **不存在** | **名字错**（未登记） |

**反向判定分布**：**名字错（未登记）8**。
⇒ **两表合计：9 篇原 9 码 ↔ 权威侧 5 码 ⇒ 重叠 1 · 09 篇独有 8 · 权威侧独有 4。**

---

## 3. 本次对 09 篇的改动（**只改 §7.6 的 SOLVER 段码表**）

### 3.1 处置原则（为什么不是「单改一个号」）

| 候选 | 后果 | 取舍 |
|---|---|---|
| 只把 `XF_SOLVER_SNAPBACK` 的号 6 → 3 | **撞号**：该号已被 `XF_SOLVER_TANGENT_SINGULAR` 占用 ⇒ 同表两行都是 3 | ❌ 自相矛盾 |
| 删掉 8 个拟增码 | `09:1417`（§12 伪码）对 `XF_SOLVER_CUTBACK_EXHAUSTED` 的引用变成**悬空引用**，而 `:1417` **不在本项路权内** ⇒ 无法同批修 | ❌ 制造新缺陷 |
| **按登记状态拆成两部**（已采纳） | 上半部逐字对齐权威源；下半部保留全部 8 个码名 + 语义 + 拟用序号（标注**作废**）⇒ **零信息丢失、零悬空引用、与权威源不再矛盾** | ✅ |

### 3.2 改动范围（实测）

- `git diff --numstat -- txt/` ⇒ **32 insertions(+) / 2 deletions(-)**（净 **+30** 行；文件 1575 → **1605** 行）
- `git diff -U0` 的 **4 个 hunk 旧侧锚点 = 1022 / 1025 / 1031 / 1035**（其中 1025、1035 两处是「在其后插入」）⇒ **全部落在 §7.6 码表（含表后空行）内**
- `git diff` 中**没有任何一行**触及 `09:66` / `09:1066` / `09:1344-1345` / `09:1497`（实测：`git diff | grep -E '(数值失败时：状态码|段语义错误|以错误表示不收敛|状态码不承载)'` ⇒ **无命中**）⇒ **那 4 处待补点（属 `DOC-CONTRACT-5-RESIDUAL`）未被碰**（行号因新增 30 行而后移，内容未变）
- **未改**：`include/` / `src/` / `tests/` / `tools/` / 队列 / 裁定文档 / `Core/Status.h`
- **未 `git add` / `commit` / `push`**

### 3.3 改动后的 §7.6 码表（**最终原文**，供复核）

```markdown
### 7.6 SOLVER 段状态码（**追加，不复用**）

按 `Core/Status.h` 的纪律，新码只能追加到段末尾，序号不复用。XF_SEG_SOLVER = 0x0008，
段内序号从 1 起。**本表以 `include/XF/Core/Status.h`（码表的定义处）为准** ⇒ 分两部：
上半部是**已登记**的码（段内序号即权威值），下半部是本篇**设计稿拟增、尚未登记进
`Core/Status.h`** 的码（其拟用序号**已作废**，不可对外使用，也不可据此取号）。

**已登记（权威：`include/XF/Core/Status.h`）**

| 宏 | 段内序号 | 语义 | 严重级 |
|---|---|---|---|
| `XF_SOLVER_NO_CONVERGE` | 1 | 迭代达上限仍未满足准则（数值结果，非内核失败）；细节走 `XfConvergeFault`，**不入状态码** | SERIOUS |
| `XF_SOLVER_STEP_CUTBACK_MAX` | 2 | 步长二分达上限（无法再缩小） | SERIOUS |
| `XF_SOLVER_SNAPBACK` | 3 | 弧长法检测到 snap-back（需换弧长参数化） | SERIOUS |
| `XF_SOLVER_ENERGY_DIVERGE` | 4 | 能量平衡发散（数值结果不可信） | SERIOUS |
| `XF_SOLVER_COUPLE_NOT_CONV` | 5 | 耦合不收敛（位移-力相对变化或相位差超限） | SERIOUS |

**拟增（**未登记进 `Core/Status.h`** · 设计稿 · 拟用序号**作废**）**

| 宏 | 拟用序号（作废） | 语义 | 严重级 |
|---|---|---|---|
| `XF_SOLVER_NO_STEP` | 1 | 步序非法（步序号不连续/引用未定义步） | SERIOUS |
| `XF_SOLVER_SPEC_MISMATCH` | 2 | `structSize` 或选项组合非法（如弧长已启用又指定位移控制） | SERIOUS |
| `XF_SOLVER_TANGENT_SINGULAR` | 3 | 切线分解遇零/近零主元，**且**已由 `XfConvergeFault` 报告过 | SERIOUS |
| `XF_SOLVER_CUTBACK_EXHAUSTED` | 4 | 切割次数耗尽（**注意：若走 `XfStepOutcome` 路径则不产生本码**，本码仅供"宿主强制以错误终止"的入口） | SERIOUS |
| `XF_SOLVER_ARCLEN_FAILED` | 5 | 弧长法交叉点求解失败 | SERIOUS |
| `XF_SOLVER_DAMPING_INVALID` | 7 | 阻尼/黏性参数非法（非正、非有限） | SERIOUS |
| `XF_SOLVER_ARCLEN_DISABLED` | 8 | 请求弧长但该步类型不支持 | MILD |
| `XF_SOLVER_LINALG_FALLBACK` | 9 | 已降级到迭代法（**MILD**：结果通常仍可用） | MILD |

**表下注（权威源 · 登记状态 · 裁定 96 / `DOC-SOLVER-SEG-TABLE`）**：

- **权威源是 `include/XF/Core/Status.h`**（码表的**定义处**）⇒ **上半表 5 个码的段内序号即权威值**
  （与 `tests/Unit/TestCore.cpp` 的段/号断言、`src/Core/Service/Status.cpp` 的文本表一致）
  ⇒ **下半表的拟用序号已作废**（原 6 号 `XF_SOLVER_SNAPBACK` 已随该码归入上半表）。
- **⚠ 上半表 5 个码目前都是「段内预留码」**：已登记进 `tools/failmatrix.py` 的 `RESERVED` 表
  （「有意保留」⇒ 消音不消迹）⇒ 其中 `XF_SOLVER_NO_CONVERGE` 的登记结论是**制度性留空、不消零**
  ⇒ **本表列的是可用码位，不是「已在用的码」**（`include/XF/Solver/Spectral.h` 的共同纪律段
  明写「**SOLVER 段**码 = **制度性留空**」）。
- **⚠ 严重级一栏取自实现**：`src/Core/Service/Status.cpp` 的 `XfStatus_Severity` 按**逐码登记**
  判级，本段 5 个码均不在 MILD / FATAL 名单内 ⇒ 一律 `SERIOUS`。
- **⚠ 下半表 8 个码是本篇的设计稿**（`Core/Status.h` / `include/` / `src/` / `tests/` / `tools/`
  命中均为 **0**）⇒ **未登记** ⇒ 其语义与严重级是**拟案**，未经实现与单测验证；本节下文
  「关键澄清」段与 §12 伪码对它们的引用**均指拟增码**。
- **⚠ 待裁（负责人）**：这 8 个拟增码是「按「只追加、不复用」登记进 `Core/Status.h`
  （⇒ 段内序号 6–13）」还是「作废」⇒ 属**公共面变更**，须另立裁定 ⇒ 本表**如实登记、不代裁**。
```

---

## 4. 待裁项（**已如实登记，未代裁**）

| # | 待裁内容 | 依据 | 本次处置 |
|---|---|---|---|
| P-1 | **8 个拟增码（`NO_STEP` / `SPEC_MISMATCH` / `TANGENT_SINGULAR` / `CUTBACK_EXHAUSTED` / `ARCLEN_FAILED` / `DAMPING_INVALID` / `ARCLEN_DISABLED` / `LINALG_FALLBACK`）是「登记进 `Core/Status.h`（按只追加、不复用 ⇒ 段内序号 **6–13**）」还是「作废」** | 属**公共面变更**（新状态码 ⇒ 须走接口评审）；`tools/failmatrix.py` 的 `RESERVED` 登记与 `tests/Unit/TestCore.cpp` 的断言都要同批改 | 09 篇**如实登记为「拟增 · 未登记 · 拟用序号作废」**，不代裁 |
| P-2 | **`XF_SOLVER_SNAPBACK` 的语义表述**：09 篇原文「检测到 snap-back」vs 权威原文「弧长法检测到 snap-back（需换弧长参数化）」⇒ 09 篇是**精简表述**（缺「弧长法」与补救提示），**不是冲突** | `Status.h:218` vs 09 篇原 `:1031` | 已按权威原文对齐（**逐字取自 `Status.h`**，非改写）；差异在此登记 |
| P-3 | **裁定 96 与派工 brief 的示例方向反了**（09 篇 = 6 / `Status.h` = 3，而两处都写成「09 篇 3 / `Status.h` 6」） | E-4 | **只报不改裁定文档**（不在路权内）⇒ 请负责人在裁定 96 处订正 |
| P-4 | **`09:1037`（改动后 `:1067`）「关键澄清」段说 `XF_SOLVER_CUTBACK_EXHAUSTED`「存在」**，而该码现在是**未登记的拟增码** ⇒ 措辞与登记状态轻微不符 | 该码改动前就不在 `Core/Status.h`（E-9）⇒ **不是本次改动造成的** | 已在新表下注声明「本节下文『关键澄清』段与 §12 伪码对它们的引用**均指拟增码**」⇒ **未改该段散文**（超出「只改码表」范围） |
| P-5 | **`09:1417`（改动后 `:1447`，§12 伪码）引用未登记码 `XF_SOLVER_CUTBACK_EXHAUSTED`** | E-12 | 同 P-4，登记不追改 |

---

## 5. 越界观察（**路权外，只报不改**）

| # | 观察 | 实测 | 处置 |
|---|---|---|---|
| O-1 | `txt/XF/12_耦合与多物理场设计.md` 引用 **`XF_SOLVER_NOT_CONVERGE`**（`:1132` / `:1203` / `:1223` / `:1281`），该码**全仓不存在**（`Core/Status.h` 里是 `XF_SOLVER_NO_CONVERGE`）⇒ **疑似同一场分歧的兄弟篇** | `grep` 实测：12 篇 4 处引用，`include/` `src/` `tests/` `tools/` 命中 0 | **未改**（不同文件，不在本项路权）⇒ 建议负责人另立一项 |
| O-2 | `txt/XF/13_优化与参数辨识设计.md` 引用 **`XF_SOLVER_GRADIENT_INVALID`**（`:285` / `:1115`），该码**全仓不存在**；该篇 `:1115` 自陈「与 `09 篇 §7.6` 的清单**合并登记**」⇒ **与本项同源** | 同上，实测命中 0 | **未改**（不同文件）⇒ 建议与 P-1 一并裁 |
| O-3 | `09:66` 仍写「数值失败时：状态码 `XfStatus`（`XF_SEG_SOLVER` 段，`§7.6`）」，而 §7.6 的 SOLVER 段对数值失败是**制度性留空**（E-8 / E-10）⇒ 该表述与新表下注的「可用码位」定位**仍不吻合** | 该行是 `DOC-CONTRACT-5-RESIDUAL` 的 **待补点 ①** | **未碰**（明令不碰）⇒ 提示：该项开工时应把 §7.6 的新口径一并纳入 |
| O-4 | `tools/failmatrix.py` 的 `RESERVED` 表把 `XF_SOLVER_NO_CONVERGE` 的消零条件写成「**制度变更（`00 篇 §1.1` / `09 篇 §7` 改口径）才可能启用 ⇒ 不消零**」⇒ **09 篇 §7 的口径一旦裁定，这张登记表的结论会变** | `tools/failmatrix.py:267-274` | **未改**（`tools/` 不在路权）⇒ 登记给负责人 |

---

## 6. 门禁实测数字（**本项对既有门禁零增量**）

| 门禁 | 命令 | 实测输出 | exit |
|---|---|---|---|
| 编码 | `python3 tools/enccheck.py --root .` | `enccheck: 扫描 325 个文本文件，发现 0 处（替换字符 0 · 非 UTF-8 0）` | **0** |
| lint | `python3 tools/lint.py --root .` | `lint: 扫描 198 文件，发现 0 处` | **0** |
| plancheck | `python3 tools/plancheck.py --root .` | `plancheck: 扫描 173 文件，发现 0 处` | **0** |

⇒ **三个门禁均 0 处**（`lint` / `plancheck` 只扫 `include|src|tests|tools` ⇒ 本项只改 `txt/` ⇒ 对二者必然 **0 增量**）。
⇒ **扫描文件数在两次跑之间有 ±1 的漂移（199→198 / 174→173）**：同一时段有**他人在飞**（Heat 族落地：
`src/CMakeLists.txt`、`tests/CMakeLists.txt`、`tests/Unit/Solver/TestAnalysis.cpp`、`src/Solver/Heat/Stub.cpp`（已暂存删除）、
未跟踪的 `src/Solver/Heat/`、`tests/Unit/Solver/TestHeat.cpp` 等）⇒ **漂移不来自本项**（本项只改 1 个 txt 文件 + 新增 1 个 .md）
⇒ **两次跑的违规数都是 0**。
⇒ **本项在 git 中的落点**：`txt/XF/09_…md` 是**未暂存**的工作树修改（`git diff --cached --stat` 里**不含**本项文件
⇒ **未 `git add`**）；`docs/DEFECTS/evidence/solver_seg_table_reconcile.md` 是**未跟踪**文件
（`git ls-files --error-unmatch` ⇒ "did not match any file(s) known to git" ⇒ **未 `git add`**）
⇒ **未 `commit` / 未 `push`**。

**编码事实（改动后实测）**：UTF-8 可解码 · **无 BOM**（首 3 字节 `23 20 30`）· **CR 0**（纯 LF）· **U+FFFD 0** · **1605 行** · 118 297 字节。

---

## 7. 路权与串行纪律

- 本项 `owns` = **`["txt/XF/09_非线性与线性求解设计.md"]`**（`queue.json:3899-3901`）。
- **`DOC-CONTRACT-5-RESIDUAL` 实测 `status=blocked` / `blockedBy=['DOC-SOLVER-SEG-TABLE']`** ⇒ **本项是其前置** ⇒
  09 篇当前**无并行写者** ⇒ 同文件串行要求**已满足**（E-11）。
- 本项**未改** `Core/Status.h`（权威源）、`include/`、`src/`、`tests/`、`tools/`、队列、裁定文档；
  **未 `git add` / `commit` / `push`**。
- 临时探针脚本全部落在 **`build/`（已 gitignored）**；**本项在仓内新增的唯一文件** = 本报告
  `docs/DEFECTS/evidence/solver_seg_table_reconcile.md`（**未跟踪** ⇒ **未 `git add`**）。

### 本项读过的文件（路权外只读，便于复核）

`include/XF/Core/Status.h`（只读 · 权威）· `src/Core/Service/Status.cpp`（只读 · 文本表 + 严重级）·
`tests/Unit/TestCore.cpp`（只读 · 段/号断言）· `tools/failmatrix.py`（只读 · `RESERVED` 表）·
`include/XF/Solver/Spectral.h`（只读 · 制度性留空）· `txt/XF/09_非线性与线性求解设计.md`（**唯一改动对象**）·
`txt/XF/12_耦合与多物理场设计.md` · `txt/XF/13_优化与参数辨识设计.md`（只读 · O-1 / O-2）·
`docs/DEFECTS/D-10-dense-rulings.md`（只读 · 裁定 96 / 98 / 99）· `docs/DEFECTS/evidence/heat_noconverge_class.md`
（只读 · 组员原始报告）· `docs/DEFECTS/evidence/contract5_l1_review.md`（只读 · 体例参考）·
`docs/BACKLOG/queue.json`（只读 · 队列状态）。

---

## 8. 未做项与残余风险

| # | 未做 / 风险 | 说明 |
|---|---|---|
| R-1 | **8 个拟增码的最终去向未裁**（P-1） | 本项只登记 ⇒ 09 篇下半表仍是**拟案**；若负责人裁「登记」，须同批改 `Core/Status.h` + `failmatrix.py` 的 `RESERVED` 表 + `tests/Unit/TestCore.cpp` 的断言表（**公共面变更**） |
| R-2 | **09 篇 §7 的其余散文未与新表口径逐句拉齐** | 例：`09:66`（O-3）仍说「数值失败时：状态码 `XfStatus`（`XF_SEG_SOLVER` 段，`§7.6`）」⇒ **明令不碰**，归 `DOC-CONTRACT-5-RESIDUAL` |
| R-3 | **裁定 96 / 派工 brief 的示例方向错误未订正**（P-3） | 裁定文档不在路权内 ⇒ 只报 |
| R-4 | **本项未跑 `ctest`** | 本项只改 `txt/`（纯文档）⇒ 不影响编译与单测；且工作树有他人在途的 Heat 族改动（`src/Solver/Heat/Heat.cpp` 未跟踪）⇒ 此刻跑 `ctest` 的结果会混入他人产物，**不作为本项证据** |
