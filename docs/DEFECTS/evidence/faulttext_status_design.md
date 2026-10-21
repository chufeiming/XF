# `XfSolver_FaultTextStatus` 的**新公共头形态与影响面**调查报告（`GATE-FAULT-TEXT-DESIGN`）

> **本项只出报告**：**未改任何源文件、头文件、测试、CMake、队列与裁定文档；未代裁**（裁定权在负责人）。
> 取证基线：仓库 `/mnt/e/MiniMax/XF`，提交 `b4fd711`（`docs(rulings): AMG 上界回写 …`）；工作树**非干净**——`include/XF/Solver/Heat.h`、`src/Solver/SolverInternal.h`（M）、`src/Solver/Heat/Heat.cpp`、`tests/Unit/Solver/TestHeat.cpp`（??）为**他人在飞项**的改动，**非本项所改**。
> ⚠ **版本中途变动（如实登记）**：本项开跑时 `include/XF/XF.h` 为 `XF_VERSION_MINOR 1`、ABI 基线文件为 `docs/ABI/XF_0.1.0-abi.txt`；**中途他人在飞项把 minor 提到 2**，`docs/ABI/XF_0.2.0-*.txt` 四份基线随之出现 ⇒ 本报告引用的基线版本以**各次实测当时的树**为准（§1 表内已逐行标注）。
> 命令全部在 WSL `Ubuntu-26.04` 下执行；一次性脚本落 `build/ft_*.sh`（`build/` 已在 `.gitignore` ⇒ 不进版本库）。
> **沙盒实测**：所有「建新头后门禁会怎么判」的读数，都由 `build/probe*/` 下的 **`include/` + `docs/` + `src/`（+ `CMakeLists.txt`）副本**实测得到 ⇒ **仓库源文件零改动**。
> 本报告的唯一交付物是本文件。

### 标记口径（全文统一）

| 标记 | 含义 | 判据 |
|---|---|---|
| **【事实】** | **实测得到**的读数或**逐字可核对**的原文 | 有命令 + 有输出（或有文件行号 / 符号名）可复核 |
| **【推断】** | 由事实**推出**的结论、分类、倾向、建议 | **不是**实测；依赖前提已写明 |
| **【做不到】** | 本项**无法实测**的事项 + **原因** | 如实登记，不以推断冒充事实 |

> §1、§3、§4 的表格与代码块**全部是【事实】**（逐条附命令与输出）；§2.2 的分类、§5 的「倾向」、§6.3 的范式、§7 的建议**全部是【推断】**（各自标出）。

---

## 0. 结论速览（各一句）

1. **现状一句话** —— `XfSolver_FaultText` 返回 `int32_t`（**写入字符数**；`0 = 未写入` 是**唯一**失败信号，正常路径恒 ≥1 ⇒ 裁定 69/80 已定，**它表达不了任何状态码**）；**需要「真状态码」通道的是宿主侧「按码分派」的调用方**（按「参数非法 / 容量不足 / 成功」分支处理），而**按文本解析**的调用方（只把文本写进日志或 GUI 面板）**不需要**。
2. **候选形态 4 条**（见 §3）：**形态甲**（新头 + 并列新入口 `XfSolver_FaultTextStatus`）· **形态乙**（改原入口返回类型〔**破坏性**〕）· **形态丙**（原入口加 out 参数〔**同符号改签名，亦破坏性**〕）· **形态丁**（新头 + 并列新入口但**返回 `int32_t` 字符数 + `XfStatus*` 出参**）—— 四条**实测**下来：形态甲/丁 **ABI 净增 2 条**（纯新增）；形态乙/丙 **ABI 条目数不变但内容漂移**（`abi --check` 判红、须重基线 + 提 minor）。
3. **ABI 行为实测**（§1 表）：**新增一个公共函数 ⇒ `abi.py` 快照净增 2 条**（新头 1 条 `# include/...` 注释行 + 1 条 `FN` 行）；**在既有头内新增 ⇒ 净增 1 条**；**改既有入口签名 ⇒ 条目数不变（`FN` 行 1 删 1 增）但 `--check` 判红**。
4. **必须先裁的决策点 8 条**（D1–D8，见 §5），其中题面点名的三条是 **D1（新头的名字与落位）**、**D2（形态：真状态码走返回值还是走 out 参数）**、**D3（新头自带失败矩阵块的码集合）**。
5. **建议的头名与导出符号**（供负责人直接起草）：头 `include/XF/Solver/FaultText.h`（守卫 `XF_SOLVER_FAULTTEXT_H`）· 导出符号 **`XfSolver_FaultTextStatus`**（**建议签名**：`XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf, int32_t cap, int32_t* written);`，实测该形态在全部 8 道门禁下**零新增违规**）。

---

## 1. 取证方法与基线（命令 + 实测输出摘要）

| 目的 | 命令 | 实测输出摘要 |
|---|---|---|
| 仓库基线 | `git log --oneline -1` / `git status --porcelain` | `b4fd711`；工作树**非干净**（他人在飞项的 Heat 族改动，见文首） |
| 状态码登记表清点 | `python3 -c "import failmatrix as fm; fm.parse_registry(...)"` | **60 码**（`XF_MAKE_STATUS` 定义 **59** + `XF_OK` **1**）；逐段：CORE 8 / MATH 3 / LINALG 11 / MESH 10 / FIELD 6 / ELEM 4 / MATERIAL 2 / FORM 5 / **SOLVER 5** / IO 5 |
| 门禁基线（散文↔矩阵） | `python3 tools/prose_matrix_check.py --root .` | 扫 **63** 头（**43 含块 / 20 无块**）/ 对账 **288** 入口 / 登记表 **60** 码 ⇒ **320 处差异（PM001 0、PM002 12、PM003 1、PM004 307）** |
| 门禁基线（块几何） | `python3 tools/matrix_geom.py --check --root .` | **0 处违规**；扫 63 头 / 43 块 / 345 码行 / 292 出参单元格 |
| 门禁基线（实现↔矩阵） | `python3 tools/failmatrix.py --root .` | **违规 0**；告警 **1**（W003）；登记 **11**（别名 0 / 预留 11） |
| 门禁基线（ABI 指针面） | `python3 tools/abi_ptr.py --check --root .` | 指针字段契约一致（**140 条槽位 / 48 个结构体**） |
| 门禁基线（回调 typedef 散文） | `python3 tools/typedef_prose.py --check --root .` | 回调 typedef 散文承诺一致（**55 个 typedef / 39 个有承诺 / 72 个对账码**） |
| 门禁基线（桩同步 G11） | `python3 tools/gen_stub.py --check --root .` | **桩同步问题 0 处**；公共头 62 个 / 入口 429 个 / 真实实现 216 个 / 桩 247 个 |
| 门禁基线（幽灵 API G9） | `python3 tools/ghostapi.py --check --root .` | 判红 **0**；已登记 **0**；层内接缝 28 个 |
| 门禁基线（依赖扇出） | `python3 tools/depscan.py --root .` | 扫描 134 文件，**违规 0**；软阈告警 1（`D003 include/XF/Solver: 文件数 13 > 软阈 12`） |
| 门禁基线（杂项） | `python3 tools/lint.py --root .` / `plancheck.py --root .` | lint **0**；plancheck 1（`P004 src/Solver/SolverInternal.h:2`，**他人在飞项**，与本项无关） |
| **ABI 增量实测（形态甲）** | 见 §3.1 表 | 基线 **2541** 条 ⇒ 加新头 **2543** 条（**+2**） |
| **ABI 增量实测（形态乙）** | 见 §3.2 表 | **2541 → 2541**（条目数不变），但 `FN` 行 **1 删 1 增** ⇒ `--check` 判红 |
| **ABI 增量实测（形态丙）** | 见 §3.3 表 | **2541 → 2541**（条目数不变），`FN` 行 **1 删 1 增** ⇒ `--check` 判红 |
| **ABI 增量实测（同头加函数）** | `build/ft_probe4.sh` §D | **2541 → 2542**（**+1**，无新头行） |
| **新失败矩阵块的列位实测** | `build/ft_probe9.sh` / `ft_probe_final.sh` | 见 §3.4：**g2 = 30 / g3 = 78 / slack = 1 ⇒ 违规 0**；手工排歪 ⇒ **MG001 + MG002 + MG004 三红** |
| **新头全门禁成对读数** | `build/ft_probe_final.sh`（同一次运行内基线树 vs 新头树） | 见 §4 表 |

⚠ **基线口径说明**：`prose_matrix_check` / `failmatrix` / `matrix_geom` / `abi` 只扫 `include/**` 的公共头（`failmatrix` 另扫 `src/**`）⇒ **本报告本身（`docs/**.md`）不影响这些门禁的读数**。

---

## 2. 现状：谁需要一条「真状态码」通道

### 2.1 现状**【事实】**（逐条，带符号名）

| # | 事实 | 证据 |
|---|---|---|
| F1 | `XfSolver_FaultText` 的签名是 `int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap);` | `include/XF/Solver/Convergence.h`（`XfSolver_FaultText` 声明处） |
| F2 | 其 `@return` 写明：写入字符数（不含 NUL）；**返回 0 表示未写入**；**正常路径恒 ≥1**（无故障时也返回非空说明文本）⇒ **「0」是唯一失败信号** | 同上（`@return` 段） |
| F3 | 实现对 `fault == nullptr` / `buf == nullptr` / `cap < 1` / 故障结构不符契约（`structSize` 不符、`code` 越界、`contactMode` 越界）**一律 `return 0`**，**从不返回任何状态码** | `src/Solver/Convergence/Convergence.cpp`（`XfSolver_FaultText` 定义 + `IsContractFault`） |
| F4 | 失败矩阵块中 `XfSolver_FaultText` 那一行的**码列为空**（该行**无可达状态码**） | `include/XF/Solver/Convergence.h`（失败矩阵块 `XfSolver_FaultText` 行） |
| F5 | 仓内调用点：**实现 1 处** + **单测 13 处**（其中 **5 处**负路径断言已把「返 0」钉成事实） | `src/Solver/Convergence/Convergence.cpp`；`tests/Unit/Solver/TestConvergence.cpp`（13 处调用） |
| F6 | 同类形态在仓内**已有先例**：`XfDiag_FillText` 同样是 `int32_t` 字符数 + `cap` 缓冲 + 「NULL/cap<1 静默返 0」的诊断路径纪律 | `include/XF/Core/Diag.h`（`XfDiag_FillText` 声明 + `@warning`） |
| F7 | 登记表共 **60 码**；**SOLVER 段 5 码全部处于「预留」状态**（`NO_CONVERGE` 是**制度性留空**，其余 4 个是判据未落地） | `include/XF/Core/Status.h`；`tools/failmatrix.py` 的 `RESERVED` 表（11 项，含全部 5 个 SOLVER 码） |
| F8 | 严重级**逐码登记**：`XF_NOT_IMPLEMENTED` = MILD；`XF_BAD_PARAM` / `XF_OVERFLOW` 走 `default` ⇒ **SERIOUS** | `src/Core/Service/Status.cpp`（`XfStatus_Severity`） |
| F9 | 失败时出参的通则：**除 `XF_OVERFLOW` 外一切失败保持出参原值**；`XF_OVERFLOW`（容量不足）对**计数类出参**则**必须写入需求数** | `txt/XF/00_总纲与架构设计.md` §1.3（不变式 12 展开） |

### 2.2 谁需要「真状态码」通道（逐条：按码分派 vs 按文本解析）

> **【推断】**（据 F1–F9 的语义分层）—— 判定依据是**调用方拿到这个值之后要做什么决定**。**本表不是实测清单**（仓外调用方不可见，见 §8）。

| 类别 | 需要真状态码？ | 理由 | 现行可用性 |
|---|---|---|---|
| **① 宿主侧按码分派**（如 GUI 前端要区分「参数非法」→ 提示改调用 /「容量不足」→ 自动扩容重试 /「成功」→ 正常显示） | **需要** | 它要做**控制流分支**，而文本是给人看的、不可作控制流依据（`Core/Status.h` 的 `XfStatus_Text` 头注明写「文本不作为控制流依据（不解析字符串判错）」） | **无通道**（F1–F4）⇒ 这就是 G8 未闭合的**诚实边界** |
| **② 批处理 / 优化内层**（同一入口在成千上万次调用中要统计「失败原因分布」） | **需要** | 要**按码聚合**，不能按文本正则 | **无通道** |
| **③ 遥测 / 诊断上报**（把失败原因按码上送监控） | **需要** | 同上 | **无通道** |
| **④ 按文本解析的调用方**（只把文本写进日志行、GUI 面板、报告段落） | **不需要** | 只要一段人类可读文本 | **够用**（F2/F3：正常路径恒 ≥1 ⇒ 「0 = 未写入」已可判失败） |
| **⑤ 仓内单测**（断言「返 0」表示未写入） | **不需要** | 负路径断言已钉「返 0」（F5） | **够用** |
| **⑥ 只读 `fault` 结构本身的调用方** | **不需要** | 直接读 `XfConvergeFault` 字段即可，不必经文本 | 不涉及本入口 |

⚠ **【做不到】**：「仓外宿主影响面**未知**」（裁定 69 已如实登记）⇒ §2.2 的①②③是**按调用形态推的**，不是实测的仓外清单。**本项无法实测仓外调用方**（**原因**：仓外宿主代码不在本仓库内，无可复现的观测面）。

### 2.3 一句话现状（**【事实】F1–F4 + 【推断】§2.2 的分类**）

> `XfSolver_FaultText` 是一个**纯文本渲染器**，返回**字符数**；它**能表达「写没写出来」，不能表达「为什么写不出来」** ⇒ 需要**按码分派**的调用方（§2.2 ①②③）**今天拿不到任何状态码**；而**按文本解析**的调用方（④⑤）**已经够用** ⇒ 新通道的**唯一受益者**是前者。

---

## 3. 形态对比（4 条，逐条给签名 / 出参契约 / ABI / 几何对账 / 门禁）

> ⚠ **本节的「签名 / 出参契约 / ABI / 几何 / 门禁」各栏全部是【事实】**（每条都附沙盒实测读数，见 §1 表与 §4 表）；**「代价 / 软伤 / 与裁定 69 的关系」三栏是【推断】**（依据是全仓既有范式与裁定 69 的既有文本）。

### 3.0 四条一览

| | 形态甲 | 形态乙 | 形态丙 | 形态丁 |
|---|---|---|---|---|
| **一句话** | 新头 + 并列新入口，**状态码走返回值** | **改原入口返回类型**为 `XfStatus` | **原入口加 out 参数** | 新头 + 并列新入口，**状态码走 out 参数**、返回值仍是字符数 |
| **ABI 净增** | **+2 条**（实测） | **0 条但漂移**（实测） | **0 条但漂移**（实测） | **+2 条**（实测） |
| **破坏性** | 否（纯新增） | **是** | **是** | 否（纯新增） |
| **与裁定 69 的关系** | **路线丁**（已采纳为方向） | **路线丙**（已否） | 裁定 69 **未列**（新增的第四条路） | 裁定 69 **未列** |
| **ADR-0016** | 合规（**新建头**，不改冻结头） | **不合规**（改已冻结的 `Convergence.h`） | **不合规**（改已冻结的 `Convergence.h`） | 合规 |

---

### 3.1 形态甲 —— 新头 + 并列新入口（**裁定 69 路线丁**）

**签名（建议）**

```c
XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf,
                                   int32_t cap, int32_t* written);
```

**出参契约（建议）**

| 出参 | 成功（`XF_OK`） | `XF_BAD_PARAM` | `XF_OVERFLOW` |
|---|---|---|---|
| `buf` | 写入文本（恒非空、无故障时亦为「无故障：…」说明文本） | **保持原值**（不写） | 按 §1.3 通则**允许**写入前 `min(cap, 需求)` 个，但**调用方不得依赖其内容** |
| `written` | 写入实际字符数（不含 NUL） | **保持原值** | **必须写入需求数**（§1.3 对**计数类出参**的明文要求） |

**ABI 影响（实测）**

```
$ python3 tools/abi.py --root <基线树> | wc -l          ⇒ 2541
$ python3 tools/abi.py --root <加新头树> | wc -l        ⇒ 2543      （delta +2）
  + 新增: # include/XF/Solver/FaultText.h
  + 新增: FN XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf, int32_t cap, int32_t* written);
```

⚠ **要点（实测得出，容易被想当然）**：`abi.py` 的快照**每头一行 `# <相对路径>` 注释** ⇒ **新建一个头就自带 1 条条目** ⇒ 「新增一个公共函数」的净增是 **2 条**（新头行 + `FN` 行），**不是 1 条**。
⚠ **队列项 `GATE-FAULT-TEXT-STATUS` 的验收写「ABI 快照 +1 FN」** ⇒ 那只算了 `FN` 行，**漏了新头的 `#` 行** ⇒ 实测净增是 **+2**（条目数 **2541 → 2543**）⇒ 建议负责人在该队列项的验收口径上补这一条。

**几何与对账影响**（新头自带失败矩阵块 ⇒ 块内码集合建议 `{XF_BAD_PARAM, XF_NOT_IMPLEMENTED, XF_OVERFLOW}`，理由见 §5-D3）⇒ **必须按 §3.4 的列位规则排版**。

**门禁影响**：见 §4 表（实测：**零新增违规**；仅 `prose` 的 PM004 **+1**）。

---

### 3.2 形态乙 —— 改原入口返回类型（**破坏性**）

**签名**：`XfStatus XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap);`
⚠ **连字符数都拿不到了** ⇒ 要字符数就得再加 out 参数 ⇒ 形态乙单独用不成立。

**出参契约**：`buf` 失败时保持原值；**字符数无处可取** ⇒ 现有 5 处「返 0」负路径断言（F5）**全部要改**（它们断言的是返回**值**）。

**ABI 影响（实测）**：条目数 **2541 → 2541**（**不变**），但快照内容 **1 删 1 增**：

```
  - 删除：FN int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap);
  + 新增：FN XfStatus XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap);
```

⇒ `abi.py --check` **判红** ⇒ 须**提 minor + 接口评审 + 重基线**。**裁定 69 路线丙已否**（本报告实测**复核**该否决：条目数虽不变，但**内容漂移照样判红** ⇒ 「条目数不变」**不等于**「零 ABI 成本」）。

**几何与对账影响**：`Convergence.h` 的失败矩阵块该行**码列要回填**（现在是空的）⇒ **改的是已冻结头** ⇒ 与裁定 69 路线甲的成果**直接冲突**。

**门禁影响**：`prose_matrix_check` 该入口的散文与矩阵**由「码列空」变为「码列有码」** ⇒ 需同步散文 ⇒ `PM002` 口径变化；`failmatrix` 的 W003（实现↔矩阵）该入口**从「无码可比」变为「可比」** ⇒ 实现仍返 0 不返码 ⇒ **W003 会出现一条新差异**。

---

### 3.3 形态丙 —— 原入口加 out 参数（**同符号改签名，亦破坏性**）

**签名**：`int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap, XfStatus* status);`
（**保留**字符数返回值，**加**一个状态码 out 参数。）

**出参契约**：`status` 在**成功**时写 `XF_OK`；失败时写实际码。⚠ **这与 XF 的主流范式相反** —— 全仓的可失败 API 都是「**返回 `XfStatus` + 出参后置**」（`Core/Status.h` 头注：「所有可失败 API 返回 XfStatus、出参后置」）⇒ 形态丙**把状态码放在出参**⇒ **与全仓范式相悖**（这是它最大的软伤，**不止** ABI）。

**ABI 影响（实测）**：条目数 **2541 → 2541**（不变），内容 **1 删 1 增**：

```
  - 删除：FN int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap);
  + 新增：FN int32_t XfSolver_FaultText(const XfConvergeFault* fault, char* buf, int32_t cap, XfStatus* status);
```

⇒ 同形态乙：**判红 + 须重基线 + 须提 minor**。且**现有 13 处调用点全部要加实参**（F5）⇒ 源码级破坏面比形态乙**更大**。

**几何与对账影响**：同形态乙（改冻结头的矩阵行）。

**门禁影响**：同形态乙，另加「散文须写明 `status` 出参语义」。

---

### 3.4 新失败矩阵块的**列位规则**（实测，这是起草新头最容易踩的坑）

**规则（来自 `tools/matrix_geom.py`，实测复现）**：

| 量 | 定义 | 判据 |
|---|---|---|
| `g2` | 分隔线**第二组**横线的**起点**（原始行字符下标） | 码列首字符下标 **必须 == `g2`**（否则 **MG001**） |
| `g3` | 分隔线**第三组**横线的**起点** | 出参单元格**首字符**下标 **必须 == `g3`**（否则 **MG002**） |
| `slack` | `g3` − 码列**末字符后一位** | **必须 ≥ 1**（否则 **MG004**「码列侵入出参区」） |
| 组数 | 分隔线横线组数 | **必须 == 3**（否则 **MG003**） |

⚠ **列位基准是「原始行字符下标」**，不是「剥掉注释前缀后的下标」⇒ **前缀形态（` *   ` 5 字符 vs 3 空格）不改变列位下标**（工具头注的已知覆盖缺口①：入口列**不判**，故入口名可任意缩进）。

**实测对照**（同一次运行内）：

| 变体 | 分隔线组起点 | 码列首字符 | 出参首字符 | slack | `matrix_geom` 读数 |
|---|---|---|---|---|---|
| 手工排歪（第一次尝试） | `(5,24) (30,24) (55,15)` | **31** | **63** | **−2** | **MG001 + MG002 + MG004 三红** |
| 手工排歪（第二次尝试） | `(5,24) (30,36) (67,20)` | **31** | **78** | **−11** | MG002 + MG004 |
| 第三次尝试 | `(5,18) (24,47) (72,20)` | **30** | **78** | **−5** | MG002 |
| **按规则排（终稿形态）** | `(5,24) (30,47) (78,18)` | **30** | **78** | **1** | **违规 0** ✅ |

**⇒ 给负责人的可直接照抄的配方**：
- 码文本 `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW` 恰 **47 字符**；
- 入口名 `XfSolver_FaultTextStatus`（**24 字符**）放在第 **3** 列起 ⇒ 其结束位 **27**；
- 码列起点 `g2` **必须 ≥ 28**（否则与入口名相撞）⇒ 取 **30**；
- 码列末字符下标 = `g2 + 47 − 1` = **76** ⇒ 出参列起点 `g3` **必须 ≥ 78**（`slack ≥ 1`）⇒ 取 **78**；
- 分隔线三组横线：**入口列 24 字符**（起于第 5 列）/ **码列 47 字符**（起于第 30 列）/ **出参列 18 字符**（起于第 78 列）。

⚠ **抄 `Convergence.h` 现有块的列宽（`g2=24 / g3=72`）会判红** —— 因为本头入口名比 `XfSolver_AskFault` 长 7 字符 ⇒ 码列与出参列**都要右移**。**这是实测踩到并修正的坑，不是推演。**

---

## 4. 门禁影响（**成对实测**：同一次运行内的基线树 vs 加新头树）

> 变体 = 形态甲的新头（精确对齐，§3.4 配方）+ `src/Solver/FaultText/FaultText.cpp`（真实实现，**已接入** `src/CMakeLists.txt` 的 `SOURCES`）。
> 命令：`python3 tools/<门禁>.py [--check] --root <树>`（`build/ft_probe_final.sh`）。

| 门禁 | 基线树 | 加新头树 | 变化 | 结论 |
|---|---|---|---|---|
| `abi.py`（条目数） | **2541** | **2543** | **+2** | 纯新增（§3.1） |
| `abi_ptr.py` | 140 槽位 / 48 结构体 | 140 槽位 / 48 结构体 | **0** | 新头**无指针字段** ⇒ 本门禁**不覆盖**（**盲区，非覆盖**） |
| `typedef_prose.py` | 55 typedef / 39 有承诺 / 72 对账码 | 同 | **0** | 新头**无回调 typedef** ⇒ 本门禁**不覆盖** |
| `matrix_geom.py` | **0 违规**（63 头 / 43 块 / 345 码行 / 292 单元格） | **0 违规**（64 头 / 44 块 / 346 码行 / 293 单元格） | 违规 **0** | ✅ **列位按 §3.4 配方 ⇒ 零违规** |
| `prose_matrix_check.py` | 320 差异（PM001 **0** / PM002 12 / PM003 1 / PM004 **307**）；对账 288 入口 | 321 差异（PM001 **0** / PM002 12 / PM003 1 / PM004 **308**）；对账 289 入口 | **+1 PM004** | ✅ **PM001 仍 0**（唯一判红项）；+1 的是 `XF_NOT_IMPLEMENTED` 的**前瞻性列码**（**只报不判红**） |
| `failmatrix.py` | 违规 0 / 告警 1（W003）/ 登记 11 | **同** | **0** | ✅ 新码集合全在登记表内 ⇒ **无 F001 悬空码** |
| `gen_stub.py --check`（G11） | 桩同步问题 **0** | 桩同步问题 **0** | **0** | ✅ 见 §4.1 的**路径陷阱** |
| `ghostapi.py --check`（G9） | 判红 0 / 登记 0 | 判红 0 / 登记 0 | **0** | ✅ **前提**：实现已在 `src/` 且被识别（§4.1） |
| `depscan.py` | 违规 0 / 告警 1（`D003 include/XF/Solver: 13 > 软阈 12`） | 违规 0 / 告警 1（**14** > 软阈 12） | 违规 **0** | ⚠ **D003 告警本就存在**（基线已 13 > 12）⇒ 新头**只是把 13 变 14**，**不新增违规**；但**离硬阈更近了一步**（硬阈值未查，`FANOUT_HARD` 未触发） |
| `lint.py` | 0 | 0 | **0** | ✅ |
| `plancheck.py` | 1（`P004 SolverInternal.h`） | 1（同） | **0** | 与新头**无关**（他人在飞项） |

### 4.1 ⚠ **实测踩到的两个陷阱**（起草新头/接线时必看）

**陷阱①：`G11`（`gen_stub`）的桩路径是「**头名即目录名**」，不是「实现文件在哪」**

- `gen_stub.module_dir(h)` = **头名** ⇒ 头 `include/XF/Solver/FaultText.h` ⇒ 生成器要的桩路径是 **`src/Solver/FaultText/Stub.cpp`**。
- 实测：把实现放在 `src/Solver/Convergence/FaultText.cpp`（**队列项 `GATE-FAULT-TEXT-STATUS` 登记的路径**）⇒ `gen_stub --check` 仍报 **2 处**：
  ```
  缺失的桩文件 src/Solver/FaultText/Stub.cpp（本应含 1 个入口的桩：XfSolver_FaultTextStatus）
  缺失的实现 XfSolver_FaultTextStatus（公共头有声明、无真实实现、也无桩）
  ```
- **根因（实测）**：`gen_stub.real_implementations` **只认「在构建清单里」的实现**（`built_sources` 解析 `src/CMakeLists.txt` 的 `SOURCES` / `GLOB`）⇒ 树上有、构建外的实现**不算已实现**（工具头注明写「在飞实现（树上有、构建外）⇒ 其桩仍必需」）。
- **⇒ 正确的落地序列**（实测转绿）：实现放 `src/Solver/FaultText/FaultText.cpp`（**或** `src/Solver/Convergence/FaultText.cpp`）+ **接入 `src/CMakeLists.txt` 的 `SOURCES`** ⇒ `gen_stub --check` 读数从「桩同步问题 2 处」变为「**桩同步问题 0 处**」，`ghostapi` 登记项从 1 变 0。
- ⚠ **但接线（改 `src/CMakeLists.txt`）归负责人**（ADR-0022 + 队列项 notes 明写「接线与桩手术由负责人统一做」）⇒ **本项只报事实，不代做**。

**陷阱②：`ghostapi` 认得的实现写法有三种，其中一种认不得**

实测 `ghostapi.scan_source` 对同一入口的三种写法：

| 写法 | `def` 识别 | 后果 |
|---|---|---|
| `extern "C" { XfStatus Xf…(…) {…} }`（**花括号块**） | ✅ 识别 | 正常 |
| `extern "C" XfStatus Xf…(…) {…}`（**单行 `extern "C"` 前缀**） | ❌ **认不出** | `ghostapi` 报 **G902**「公共头有声明、`src/` 无实现」 |
| 裸 `XfStatus Xf…(…) {…}`（无 `extern "C"`，靠头里的 `extern "C" { }` 生效） | ✅ 识别 | 正常 |

⇒ **实现文件里不要用「`extern "C"` + 签名」的单行写法**（仓内既有实现也用裸写法，见 `src/Solver/Convergence/Convergence.cpp`）。

---

## 5. 必须先裁的决策点清单（逐条：问题 / 读法 / 后果 / 倾向）

> **本报告不代裁**（裁定权在负责人）。「倾向」一栏是**【推断】**（组员的建议，供负责人裁决）；「问题 / 读法 / 后果」三栏是**【事实】**（读法引自既有制度原文，后果引自 §1/§3/§4 的实测读数）。

### D1 —— 新头的**名字与落位**（题面点名）

- **问题**：新头叫什么？放 `include/XF/Solver/` 下的哪个文件？⇒ 直接决定**生成器要的桩路径**（§4.1 陷阱①）与 `depscan` 的**目录扇出**。
- **读法**：`ADR-0016`（新增入口一律新建头，不改已冻结头）要求**新头**；`gen_stub.module_dir` = **头名** ⇒ **头名 = 实现目录名**。
- **后果**：若头名与实现目录不一致 ⇒ G11 报「缺失的桩文件」+「缺失的实现」**两条**（实测）。另：`include/XF/Solver/` 已有 **13** 个头、**已超 `depscan` 软阈 12**（基线即告警）⇒ 新头把它推到 **14**。
- **倾向**：头名 **`FaultText.h`**（⇒ 实现目录 `src/Solver/FaultText/`）—— 与**队列项 `GATE-FAULT-TEXT-STATUS` 登记的 `src/Solver/Convergence/FaultText.cpp` 不一致**，**须裁**：要么改实现目录到 `src/Solver/FaultText/`（**与生成器规则一致**），要么接受 G11 的两条误报（**不倾向**）。**头名 `FaultText.h` 与符号名 `XfSolver_FaultTextStatus` 的词根一致**，比叫 `FaultTextStatus.h` 更短且不重复。

### D2 —— **真状态码走返回值还是走 out 参数**（题面点名；决定形态甲 vs 形态丁）

- **问题**：新入口的**返回类型**是 `XfStatus`（形态甲）还是 `int32_t` 字符数 + `XfStatus*` 出参（形态丁）？
- **读法**：全仓范式是「**所有可失败 API 返回 `XfStatus`、出参后置**」（`Core/Status.h` 头注明写）⇒ 形态甲**合范式**；形态丁**把状态码塞进出参**，与范式相悖。
- **后果**：形态甲下**字符数无处可取** ⇒ 宿主若要字符数需再加一个 `int32_t* written` 出参（**这正是形态甲建议签名里带 `written` 的原因**）⇒ 形态甲**带 `written`** 与形态丁**不带 `written`** 的差别只剩「**返回码 vs 出参码**」这一处。形态丁的额外代价：**宿主可能忘记判 out 参数**（返回值仍是字符数 ⇒ 忘了判就误读为成功）⇒ **这正是 G8 当初要消灭的观感风险**。
- **倾向**：**形态甲 + `int32_t* written` 出参**（`XfStatus` 返回 + 字符数出参）—— 既合范式，又不丢字符数，且**宿主判返回值即可**（不会漏判）。

### D3 —— 新头失败矩阵块的**码集合**（题面点名）

- **问题**：新头自带的失败矩阵块，那一行列哪些码？
- **读法**：三个候选码各自在登记表里的**含义**（`Core/Status.h` 逐字）：
  - `XF_BAD_PARAM`（CORE 段内 1）：「参数非法（含空指针/越界/非法枚举）」——**严重级 SERIOUS**（实测：走 `default` 分支）。
  - `XF_NOT_IMPLEMENTED`（CORE 段内 5）：「未实现（骨架期显式声明，MILD 级）」——**严重级 MILD**（实测：显式登记）。
  - `XF_OVERFLOW`（CORE 段内 6）：「容量或数值溢出（含非有限值出现）」——**严重级 SERIOUS**。
- **后果**：`XF_OVERFLOW` 对本入口的语义是「**缓冲容量不足**」⇒ 与 `00 篇 §1.3` 的「容量不足 ⇒ 计数出参**必须写入需求数**」正好对上 ⇒ **是本入口唯一有实义的重载**（其余失败都是参数非法）。另：裁定 156 ⑥ 规定「失败矩阵块**每行**都前瞻性列 `XF_NOT_IMPLEMENTED`」⇒ 该码**几乎必然在块里**（实测：本报告的新头块含它 ⇒ PM004 **+1**，**只报不判红**）。
- **倾向**：**`XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW`** 三码（即与 `Convergence.h` 现有两行**同集合**）—— 与既有块的**形状一致**，且**无需新造码**（⇒ **不动 `Core/Status.h` 的 60 码表** ⇒ **无 ABI 风险**）。
- ⚠ **须一并裁**：`XF_OVERFLOW` 在本入口是「**缓冲不足**」还是「**不写、只报溢出**」？—— 若宿主**永远不扩容**、只把文本塞进固定缓冲，则 `XF_OVERFLOW` 是**常态**而非异常 ⇒ 可能需要一个「截断但不失败」的口径（**这与旧入口的「截断时返回 cap−1」语义冲突** ⇒ **旧入口不截断报错，新入口报错** ⇒ 两者对同一场景给不同信号 ⇒ **必须写进新头散文里说清**）。

### D4 —— 新入口与**旧入口的语义分工**（是否并存、谁是权威）

- **问题**：新旧两个入口并存时，**文本内容**以谁为准？**失败判定**以谁为准？
- **读法**：裁定 69 路线甲**已落地**旧入口的「0 = 未写入」语义 ⇒ 旧入口**不改**（队列项 notes 明写「不改旧入口语义」）。新入口若**另起一份渲染逻辑**，两份文本会漂移。
- **后果**：若新入口**另写渲染** ⇒ 同一故障在两个入口给出**可能不同**的文本 ⇒ 宿主看到不一致文本会困惑；且**实现侧要维护两套**。
- **倾向**：**新入口复用旧入口的渲染**（实现侧调同一个内部渲染函数）⇒ 文本**逐字节相同**（可测：同一 `fault` 两入口的 `buf` 应逐字节相等 ⇒ **建议作为实现批次的断言**）⇒ 差别**只在失败判定与出参**这一层。

### D5 —— **实现文件放哪** + **接线归谁**（与 D1 联动）

- **问题**：`src/Solver/FaultText/FaultText.cpp`（合生成器规则）还是 `src/Solver/Convergence/FaultText.cpp`（队列项登记）？`src/CMakeLists.txt` 谁改？
- **读法**：`gen_stub` 只认**构建清单里**的实现（实测）⇒ 不接线 ⇒ G11 判红。
- **后果**：**不接线 ⇒ G11 报 2 处 + `ghostapi` 报 1 处 G902**（实测）。
- **倾向**：实现放 **`src/Solver/FaultText/FaultText.cpp`**（头名即目录名）⇒ **接线由负责人做**（ADR-0022 与队列项 notes 均如此规定）⇒ **本项只报事实**。

### D6 —— **`abi` 基线重基线的范围**（是「提 minor + 重基线」还是「本 minor 内只增不改」）

- **问题**：新头 ⇒ 快照 **+2 条**（实测）⇒ 走哪条流程？
- **读法**：ABI 冻结粒度是 **minor**（`01 篇 §2` G5）⇒ 快照变更须「**提升 minor + 接口评审**」（`tools/abi.py` 头注明写）。但队列项 `GATE-FAULT-TEXT-STATUS` 写「**属本 minor 内只增不改**」⇒ **二者口径不同**。
- **后果**：若走「本 minor 只增不改」⇒ **基线文件须重生成**（`abi.py --accept`）⇒ 0.2.0 基线内容变（**+2 条**）⇒ 历史可比性受影响；若走「提 minor」⇒ 另开 0.3.0 基线。
- **倾向**：**由负责人裁**（这是**流程性授权**，不是技术判断）⇒ 但须注意**实测口径**：**净增 2 条不是 1 条**（队列项的验收写「+1 FN」⇒ 漏了 `#` 行）⇒ 无论走哪条，**验收数字都要改成 +2**。

### D7 —— **`XF_SUCCEEDED` 与 MILD 的判读**是否写进新头散文

- **问题**：新入口返 `XF_NOT_IMPLEMENTED`（MILD）时，宿主该怎么判？
- **读法**：`Core/Status.h` 明写「`XF_NOT_IMPLEMENTED` 的严重级是 MILD…但它**不是成功码**，`XF_SUCCEEDED(XF_NOT_IMPLEMENTED)` 为**假**」⇒ 宿主**必须**先判 `XF_SUCCEEDED`，不成功再依 `XfStatus_Severity` 决定是否可忽略。
- **后果**：若新头散文不写这一条 ⇒ 宿主可能用 `XF_SUCCEEDED` 之外的口径乱判 ⇒ **伪成功**风险复活。
- **倾向**：**写进新头的 `@return` 与失败矩阵块的「共同纪律」段**（实测：写成「`XF_NOT_IMPLEMENTED` 是**失败码**（MILD），调用方须用 `XfStatus_Severity` 决定是否可忽略，不得用 `XF_SUCCEEDED` 判定」⇒ **PM004 把它识别为「已声明」** ⇒ 不产生 PM002）。

### D8 —— **新头是否纳入伞头 `include/XF/XF.h`**

- **问题**：伞头要不要 `#include "XF/Solver/FaultText.h"`？
- **读法**：伞头头注明写「**伞头只聚合 L0 Core 契约**，其余模块头**由调用方按需包含**（避免全量包含拖慢编译，也避免模块间隐式耦合）」⇒ **按此纪律，Solver 层的头不进伞头**。
- **后果**：若加了 ⇒ 伞头引入 L8 依赖 ⇒ **违反伞头纪律**；若不加 ⇒ 调用方须自行 include（**与既有 `Solver/Fault.h` / `Solver/Convergence.h` 的做法一致** ⇒ 仓内它们**都不在伞头里**）。
- **倾向**：**不加**（与既有 Solver 层各头的做法一致）。

---

## 6. 调用范式：宿主拿到状态码后该做什么（与 60 码表怎么对账）

### 6.1 宿主侧的判码顺序（**判码在前、读出参在后**）

> 依据：`Core/Status.h`（`XF_SUCCEEDED` 宏的说明）＋ `00 篇 §1.3`（「调用侧义务…**判码在前、读出参在后**是硬要求」）。

```
1. 调 XfSolver_FaultTextStatus(fault, buf, cap, &written)
2. 先判 XF_SUCCEEDED(st)            ← 唯一正确的成功判据（低 16 位为 0）
3. 不成功 ⇒ 依 XfStatus_Severity(st) 分流：
     XF_SEV_MILD    ⇒ 可忽略地继续（典型：XF_NOT_IMPLEMENTED）
     XF_SEV_SERIOUS ⇒ 操作失败、数据未产生、模型状态完好可重试
     XF_SEV_FATAL   ⇒ 内核状态不可信 ⇒ 丢弃该 Analysis 重建
4. 成功 ⇒ 才读 buf 与 written
```

### 6.2 状态码 ↔ 登记表 60 码的对账表

| 码 | 段内序号 | 登记表原文 | 严重级（实测） | 本入口的可达性 | 宿主该做什么 |
|---|---|---|---|---|---|
| `XF_OK` | — | 成功（唯一为 0 的码） | NONE | ✅ 可达 | 读 `buf`（恒非空文本）＋ `written`（字符数） |
| `XF_BAD_PARAM` | CORE 1 | 非法参数（含空指针/越界/非法枚举） | **SERIOUS** | ✅ 可达（`fault`/`buf` 为 NULL、`cap < 1`、故障结构不符契约） | **这是调用方的 bug** ⇒ 修调用点，不要重试 |
| `XF_NOT_IMPLEMENTED` | CORE 5 | 未实现（骨架期显式声明，MILD 级） | **MILD** | ⚠ **前瞻性**（裁定 156 ⑥）⇒ 实现落地后可能不可达 | 可忽略地继续（**但不是成功**）⇒ 用 `XfStatus_Severity` 判，**不要**用 `XF_SUCCEEDED` |
| `XF_OVERFLOW` | CORE 6 | 容量或数值溢出（含非有限值出现） | **SERIOUS** | ✅ 可达（`cap` 不足） | **扩容重试**：`written` 已给出**需求数**（§1.3 明文）⇒ 按它申请缓冲再调一次 |
| **SOLVER 段 5 码** | SOLVER 1–5 | `NO_CONVERGE` / `STEP_CUTBACK_MAX` / `SNAPBACK` / `ENERGY_DIVERGE` / `COUPLE_NOT_CONV` | — | ❌ **本入口不应返回** | ⚠ 全部 5 个 SOLVER 码**都处于「预留」状态**（`NO_CONVERGE` 是**制度性留空**）⇒ **新入口不碰 SOLVER 段**（见 D3 倾向） |

⚠ **对账纪律**：**新入口返回的码必须全部在 `Core/Status.h` 的 60 码登记表内** ⇒ `failmatrix` 的 **F001（悬空码）** 会判红 ⇒ **不要在新头里就地新造码**（`Elem/Eval.h` 的 `XF_ELEM_GEOM_MISMATCH` 那种「就地定义后归档」的做法**在总纲上不被允许**，见 `Status.h` 头注「新增码追加到所属模块段」+ ADR-0018「任何工作流**不得自行取号**」）。
⚠ **数值失败不是状态码**：`Core/Status.h` 与 `Solver/Fault.h` 都明写「不收敛**不是**状态码，走 `XfStepOutcome` + `XfConvergeFault`」⇒ **本入口返回的码只表达「内核没把活干完」**（参数非法 / 容量不足 / 未实现），**绝不表达「不收敛」**。

### 6.3 一段可直接抄给宿主的调用范式（C 风格）**【推断】**（码与严重级均**【事实】**，调用顺序按 `Core/Status.h` / `00 篇 §1.3` 的**明文义务**推出）

```c
char    text[512];
int32_t written = 0;
XfStatus st = XfSolver_FaultTextStatus(fault, text, (int32_t)sizeof(text), &written);

if (XF_SUCCEEDED(st)) {
    /* 正常路径：text 恒非空（含「无故障：本次步进无不收敛诊断」这一说明文本） */
    log_line("%.*s", written, text);
} else if (XfStatus_Severity(st) == XF_SEV_MILD) {
    /* 典型：XF_NOT_IMPLEMENTED —— 可忽略地继续（**但它不是成功**） */
} else if (st == XF_OVERFLOW) {
    /* 容量不足：written 已给出需求数 ⇒ 扩容后重试 */
    char* bigger = (char*)xmalloc((size_t)written);
    st = XfSolver_FaultTextStatus(fault, bigger, written, &written);
} else {
    /* XF_BAD_PARAM 等 SERIOUS：调用方的 bug ⇒ 修调用点，不重试 */
}
```

---

## 7. 建议的头名与导出符号（供负责人直接起草）

> ⚠ **本节全部是【推断】**（建议）—— 唯二例外：① §7.2 表中的**快照行文本**与**净增数字**是**【事实】**（实测）；② §7.3 的**列位配方**是**【事实】**（实测转绿）。

### 7.1 命名建议

| 项 | 建议 | 理由 |
|---|---|---|
| **头路径** | `include/XF/Solver/FaultText.h` | ADR-0016（新建头）✔；与符号 `XfSolver_FaultTextStatus` 词根一致 ✔；**头名即实现目录名**（§4.1 陷阱①）⇒ 实现落 `src/Solver/FaultText/` |
| **守卫宏** | `XF_SOLVER_FAULTTEXT_H` | 与仓内既有形态一致（`XF_SOLVER_CONVERGENCE_H` / `XF_SOLVER_FAULT_H`） |
| **导出符号** | `XfSolver_FaultTextStatus` | 与裁定 69 路线丁、队列项 `GATE-FAULT-TEXT-STATUS` 登记的名字**逐字一致** ⇒ 无第二事实源 |
| **实现文件** | `src/Solver/FaultText/FaultText.cpp`（真实实现） | 与「头名即目录名」一致（**注意与队列项登记的 `src/Solver/Convergence/FaultText.cpp` 不同** ⇒ 见 D1/D5） |
| **测试文件** | `tests/Unit/Solver/TestFaultText.cpp` | 与队列项登记一致 |

### 7.2 建议签名（形态甲 + `written` 出参；**实测该形态零新增违规**）

```c
XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf,
                                   int32_t cap, int32_t* written);
```

**四条候选签名的 ABI 实测对照**（全部为「新头 + 该签名」⇒ 净增均为 **+2**）：

| 变体 | 快照行 | 净增 |
|---|---|---|
| (a) `XfStatus …(const XfConvergeFault*, char*, int32_t, int32_t* written)` | `FN XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf, int32_t cap, int32_t* written);` | **+2** |
| (b) `int32_t …(const XfConvergeFault*, char*, int32_t, XfStatus* status)` | `FN int32_t XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf, int32_t cap, XfStatus* status);` | **+2** |
| (c) `XfStatus …(const XfConvergeFault*, char*, int32_t)`（不给出参） | `FN XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf, int32_t cap);` | **+2** |
| (d) 同头内新增（**不加新头**） | `FN XfStatus XfSolver_FaultTextStatus(…)`（**无 `#` 行**） | **+1** ⚠ **不合 ADR-0016**（改已冻结头） |

⇒ **D2 的倾向（a）** 与**D1 的倾向（新建头）** 组合起来 = **(a) + 新头 ⇒ 净增 +2**。

### 7.3 新头内容要点（负责人起草时的清单）

1. **盒式头**（照 `Solver/Fault.h` 的形态：文件 / 模块 / 职责 / 版权 / 说明 / 依赖 / 导出 / 不变量 / 线程 / 变更）—— `lint.py` 的 **L006** 判公共头的**盒式头形态与派生**。
2. **依赖**：`XF/Core/Status.h`（状态码）＋ `XF/Solver/Convergence.h`（`XfConvergeFault` 的**只读引用**，**不改其定义**——ADR-0016 要求的「引用冻结契约」）。
3. **导出**：`XfSolver_FaultTextStatus`（**一个**符号；**不**顺带加别的入口）。
4. **入口失败矩阵块**（**措辞必须是「入口失败矩阵」六字**——`failmatrix.MATRIX_MARK` 的字面量；**块标题行**）：
   - 码集合 **`XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW`**（D3 倾向）；
   - 出参「**保持原值**」；
   - **列位严格按 §3.4 配方**（`g2 = 30` / `g3 = 78` / `slack = 1`）⇒ 实测**零违规**；
   - 「共同纪律」段写明 **`XF_OVERFLOW` 的例外**（计数出参**必须写入需求数**）＋ **`XF_NOT_IMPLEMENTED` 是 MILD 失败码**（D7）。
5. **散文**（`@return` / `@note`）：
   - 「**正常路径恒返回 `XF_OK` 且文本非空**」（含无故障时的说明文本）；
   - 「**`XF_OVERFLOW` 时 `written` 已写入需求数**」（§1.3 引用）；
   - 「**失败时 `buf` 保持原值**」；
   - 「**与旧入口 `XfSolver_FaultText` 的分工**：**文本内容相同**、**失败判定不同**（旧入口以「0 = 未写入」表达，新入口以状态码表达）」（D4）—— ⚠ **这句必须写**，否则宿主会以为两者可互相替代。
6. **变更记录**：新头 rev1（初版）＋ 注明来源（裁定 69 路线丁 / 队列项 `GATE-FAULT-TEXT-STATUS`）。

---

## 8. 本项的诚实边界

| 项 | 说明 |
|---|---|
| **仓外宿主影响面** | **未知**（裁定 69 已登记）⇒ §2.2 的调用方分类是**按调用形态推的**，非实测清单 |
| **未做的实测** | ① **未编译**新头与实现（只做了门禁读数与列位计算）；② **未跑 `ctest`**（本项无测试改动）；③ **未做「新头 + 实现 + 接线」的完整构建**——实测到 `gen_stub` 读数转绿为止（接线那一步是**改 `src/CMakeLists.txt`**，属**负责人路权**，本项**未做**） |
| **基线版本漂移** | 本项期间 minor 由 1 提到 2（**他人在飞项**）⇒ §1 各行的基线版本以**各次实测当时的树**为准；本报告的「成对读数」（§4）全部取自**同一次运行**，**不受**该漂移影响 |
| **工作树非干净** | `include/XF/Solver/Heat.h`、`src/Solver/SolverInternal.h`、`src/Solver/Heat/Heat.cpp`、`tests/Unit/Solver/TestHeat.cpp` 为**他人在飞项**；**本项结束时复核 `git status --porcelain` 与本项开始时逐字相同**（本项只新增了 `docs/DEFECTS/evidence/faulttext_status_design.md` 与 `build/ft_*.sh`） |
| **索引登记** | `docs/DEFECTS/evidence/README.md` §5 要求「新增证据件必须在本索引登记一行」——**该文件不在本项路权**（`owns` 仅 `faulttext_status_design.md`）⇒ **请负责人代为登记一行**（建议主题：「`XfSolver_FaultTextStatus` 新公共头形态与影响面调查报告（4 形态对比 · ABI 净增实测 · 矩阵块列位配方 · 8 条待裁点）」；裁定编号按 README §5 的口径写 **`D-10` 裁定 69 + 裁定 80/83**） |

---

## 9. 读过的文件清单（**路权外文件已披露**）

> 本项**只读**下列文件；**未修改任何一项**。★ 标记 = **路权外**（不在 `owns` 的 `docs/DEFECTS/evidence/faulttext_status_design.md` 范围内，但为完成调查必须读）。

**公共头（只读）**
- ★ `include/XF/Solver/Convergence.h` —— 冻结头（**未改**）：`XfSolver_FaultText` 声明、`@return`、失败矩阵块、共同纪律段
- ★ `include/XF/Solver/Fault.h` —— 同层的 ctx 级 fault 通道成例
- ★ `include/XF/Core/Status.h` —— 60 码登记表、`XF_SUCCEEDED`、严重级定义
- ★ `include/XF/Core/Diag.h` —— `XfDiag_FillText` 同形态先例
- ★ `include/XF/XF.h` —— 伞头（是否纳入新头，D8）
- ★ `include/XF/Form/Assembly.h` · `Constraint.h` · `Contact.h` · `Load.h` · `include/XF/Material/MaterialModel.h` · `include/XF/Solver/Analysis.h` · `include/XF/Solver/Heat.h` —— **他人在飞项**，仅在 ABI 差集里被工具提及，**未读内容**（除 `Heat.h` 因版本漂移被提及外）

**实现（只读）**
- ★ `src/Solver/Convergence/Convergence.cpp` —— `XfSolver_FaultText` 实现、`IsContractFault`、`TextBuf`
- ★ `src/Core/Service/Status.cpp` —— `XfStatus_Severity`（逐码登记）、`XfStatus_Text`

**门禁工具（只读）**
- ★ `tools/abi.py` · `tools/abi_ptr.py` · `tools/matrix_geom.py` · `tools/prose_matrix_check.py` · `tools/typedef_prose.py` · `tools/failmatrix.py` —— 队列项 `readScope` 内的 6 个
- ★ `tools/gen_stub.py` · `tools/ghostapi.py` · `tools/depscan.py` · `tools/lint.py` · `tools/plancheck.py` —— **超出 `readScope`**：为查明「新公共头会触发哪些门禁」而读（**只读，未改**）

**裁定与队列（只读）**
- ★ `docs/DEFECTS/D-10-dense-rulings.md` —— 裁定 **69**（路线甲/丙/丁）、**80**（几何门禁）、**83**（typedef 散文门禁）
- ★ `docs/BACKLOG/queue.json` —— 队列项 `GATE-FAULT-TEXT-STATUS`（**实现批次**）与 `GATE-FAULT-TEXT-DESIGN`（本项）
- ★ `docs/ABI/XF_0.1.0-abi.txt` · `docs/ABI/XF_0.2.0-abi.txt` · `XF_0.2.0-abi-ptr.txt` · `XF_0.2.0-typedef-prose.txt` —— 基线快照

**设计资料（只读）**
- ★ `txt/XF/00_总纲与架构设计.md` §1.3 —— 出参语义通则
- ★ `txt/XF/21_架构决策记录.md` —— ADR-0016（新建头）、ADR-0022（CMake 接线归负责人）、ADR-0028（矩阵块与段内码对账）

**证据件与索引（只读）**
- ★ `docs/DEFECTS/evidence/README.md` —— 索引与登记规则（§5）
- ★ `docs/DEFECTS/evidence/coupled_geom_code.md` —— **同类「只出报告」件的体例范本**（结论速览 / 取证方法表 / 事实-推断分离 / 诚实边界 / 读过的文件清单）

**本项自产的临时脚本（`build/`，已 gitignored）**
`ft_baseline.sh` · `ft_probe_abi.sh` · `ft_probe_geom.sh` · `ft_probe_geom2.sh` · `ft_probe4.sh` · `ft_probe5.sh` · `ft_probe6.sh` · `ft_probe7.sh` · `ft_probe8.sh` · `ft_probe9.sh` · `ft_probe10.sh` · `ft_probe11.sh` · `ft_probe12.sh` · `ft_probe13.sh` · `ft_probe14.sh` · `ft_probe15.sh` · `ft_probe16.sh` · `ft_probe17.sh` · `ft_probe19.sh` · `ft_probe_final.sh` · `ft_gen_header.py`
（各探针的**副本树**已删除；`build/` 下只剩脚本。）

---

## 10. 关联章节

`include/XF/Solver/Convergence.h`（`XfSolver_FaultText` · `XfConvergeFault` · 失败矩阵块）· `include/XF/Solver/Fault.h` · `include/XF/Core/Status.h`（60 码表 · `XF_SUCCEEDED`）· `include/XF/Core/Diag.h`（`XfDiag_FillText` 同形态先例）· `src/Solver/Convergence/Convergence.cpp` · `src/Core/Service/Status.cpp` · `docs/DEFECTS/D-10-dense-rulings.md` 裁定 69 / 80 / 83 · `docs/BACKLOG/queue.json`（`GATE-FAULT-TEXT-STATUS` · `GATE-FAULT-TEXT-DESIGN`）· `tools/{abi,abi_ptr,matrix_geom,prose_matrix_check,typedef_prose,failmatrix,gen_stub,ghostapi,depscan,lint,plancheck}.py` · `txt/XF/00_总纲与架构设计.md` §1.3 · `txt/XF/21_架构决策记录.md`（ADR-0016 / ADR-0022 / ADR-0028）。
