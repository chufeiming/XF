# 头文件行号引用漂移普查 —— 全仓 `路径:行号` 引用逐处核对（只取证 · 不改任何既有文件）

> **性质**：**只出清单、不改任何既有文件**。本报告是一张**登记表**，**不是**订正单；
> 订正由负责人执行（行号属各自文件的owner路权）。
> **基准 commit**：`4b90171bc6850cec2ea5e5843846fedccea11ee4`（分支 `master`）
> ⇒ **全仓行号读数一律取自该 commit 的 blob**（`git show 4b90171:<path>`）⇒ **不受工作树并发改动影响**。
> **观测时点**：2026-10-22（WSL / Ubuntu-26.04）。
> **取证人**：取证/登记组员（worker）　**可写文件**：仅本文件。
> **暂存脚本**（`build/` 为多组员共享暂存区 ⇒ 文件名一律带本批前缀 `_hlref_`）：
> `build/_hlref/audit.py`（抽取 + 核对，主脚本）· `build/_hlref/summary.py`（分布）
> · `build/_hlref/stats.py`（统计）· `build/_hlref/mkreport.py`（本报告表格生成）
> · `build/_hlref/selftest.py`（量具分辨力自证）· `build/_hlref/sample.py`（抽样复核）
> · `build/_hlref/dump.py` · `build/_hlref/rootdist.py` · `build/_hlref/inspect1.py`
> **一键复核命令**：见 §8。

---

## 0. 一句话事实

全仓 **3889 处** `路径:行号` 形态的引用：

| 判定 | 处数 | 占比 | 一句话 |
|---|---:|---:|---|
| **正确** | **985** | 25.3 % | 文档的逐字断言**确实落在**被引行上（高置信 898 / 中置信 87） |
| **陈旧** | **1364** | 35.1 % | 文档的逐字断言**不在**被引行上：其中 **936 处自写下即错**、**428 处写出时对、现已漂移** |
| **历史引用** | **31** | 0.8 % | 文档**自述**「全部行号以某 commit 为准」⇒ 行号是**当时**的事实 ⇒ **不许改**（只登记） |
| 越界 / 文件不存在 / 路径歧义 / 上下文不可解析 | **171** | 4.4 % | 读者按它去查会**直接扑空**（29 + 27 + 33 + 82） |
| 疑似漂移（低置信） | **267** | 6.9 % | 只有标识符锚点、无逐字断言 ⇒ **未下结论**，待人工判读 |
| 未能独立验证 | **1071** | 27.5 % | 文档**只给了定位器、没有任何内容断言** ⇒ 机械不可判 |

⇒ **本轮最大的发现不是「有多少处陈旧」，而是「本仓绝大多数 `路径:行号` 是『定位指针』而非『断言对象』」**
⇒ ⇒ **它们本来就会随文件增删行而漂移** ⇒ ⇒ **这不是逐处笔误，是一族的系统性维护债**：
⇒ **要么给这类引用加一个「基准 commit」声明（仓内已有此惯例，见 §5），要么把行号从文档里拿掉。**

---

## 1. 抽取口径与覆盖率自证

### 1.1 书写形态枚举与正则

主正则（`build/_hlref/audit.py`）：

```python
EXT_RE   = r"(?:h|hpp|hh|ipp|cpp|cxx|cc|inc|inl|in|py|md|txt|json|cmake|yml|yaml|sh|ps1|bat|cu|cuh|def)"
PATH_CORE= r"[^\s:：,，;；)）】」』\"'`｜|【]+"

# 形态 A：路径 + `:` + 行号（可带 L 前缀 / 区间）
PAT_PATHLINE = re.compile(rf"(?P<path>{PATH_CORE}\.{EXT_RE}):(?P<l>L)?(?P<num>\d{{1,6}})"
                           rf"(?:\s*[-–—~]\s*(?P<num2>\d{{1,6}}))?")
# 形态 B：路径 + `第 N 行`
PAT_DI   = re.compile(rf"(?P<path>{PATH_CORE}\.{EXT_RE})\s*(?:的\s*)?第\s*(?P<num>\d{{1,6}})\s*行")
# 形态 C：路径 + `行 N`
PAT_LINE = re.compile(rf"(?P<path>{PATH_CORE}\.{EXT_RE})\s*行\s*(?P<num>\d{{1,6}})")
# 形态 D：裸 `第 N 行`（目标靠上下文解析）
PAT_BARE_DI   = re.compile(r"第\s*(?P<num>\d{1,6})\s*行")
# 形态 E：裸 `行 N`
PAT_BARE_LINE = re.compile(r"(?<![0-9])行\s*(?P<num>\d{1,6})(?![0-9])")
```

⇒ **反引号包裹与否**：正则的字符类**排除**反引号，但**不要求**反引号 ⇒
`` `include/XF/Solver/Fatigue.h:139` `` 与裸写 `include/XF/Solver/Fatigue.h:139` **都命中**。

⇒ **实测命中形态分布**（按 `kind`，合计 3889）：

| 形态 | 处数 |
|---|---:|
| `path:line`（含 `:139` · `:139-145` · `:L139` · 路径简写 `Fatigue.h:139`） | **3694** |
| `bare:行N`（裸「行 N」） | **145**（其中 **61** 处因上下文不可解析而单列于表 A4） |
| `bare:第N行`（裸「第 N 行」） | **50**（其中 **21** 处同上证入表 A4） |

⇒ **路径解析**（把文档写出来的路径片段落到仓库真实文件）：
`exact`（仓库内字面命中）**1178** 处 · `suffix`（后缀命中）**2569** 处 ·
`ambiguous`（同名多候选，须人工择一）**33** 处 · `missing`（仓内不存在）**27** 处 ·
`no-path`（上下文不可解）**82** 处。

### 1.2 抽到多少处 · 分布

- **扫描面**：401 个文本文件（`docs/` `txt/` `include/` `src/` `tests/` `tools/` + `README.md`）。
- **抽到**：**3889 处**引用，分布在 **113 个文档**里，指向 **218 个**唯一目标文件（其中 **66 个**是公共头 `include/XF/**`）。
- **按扫描根**：`docs/` 3757 · `txt/` 46 · `include/` 40 · `tools/` 19 · `tests/` 17 · `src/` 10。
- **引用最密集的文档**：`result_structsize_audit.md` 310 · `D-10-dense-rulings.md` 270 ·
  `g14_warning_ledger.md` 262 · `ilu_sym_gate_proposal.md` 212 · `fatigue_curve_channel.md` 203 ·
  `queue.json` 164。

### 1.3 覆盖率自证 —— **换写法还会漏什么**（已知缺口，如实登记）

| # | 漏掉的形态 | 实测规模 | 为什么漏 | 影响 |
|---|---|---|---|---|
| G1 | **`L####` 形态的台账行号**（如 `L3557`） | **205 处**（`docs/BREAKING-CHANGES.md` 33 · `txt/XF/21_架构决策记录.md` 12 · `txt/XF/01_工程与代码规范.md` 12 · `D-10-dense-rulings.md` 7 …） | 该形态**不带路径**（路径靠同句的「台账」指代），本普查的 `PAT_PATHLINE` 要求「路径 + 冒号 + 行号」 | **另一族引用漂移**（台账行号同样随台账演进漂移）⇒ 建议单开一轮 |
| G2 | **逗号多行号**（`IO/Stream.h:78,155`） | 未单独统计 | 正则在 `:78` 处匹配即止，`,155` 被当作**省略式引用**（`:155`）⇒ **漏计后半 | 每处漏一个定位点 |
| G3 | 中文数字行号（「第三百八十九行」） | **0 处** | 正则只认阿拉伯数字 | 无影响 |
| G4 | 「见上 / 见下 / 见 §7.4」式指向 | 未统计 | 无行号 | 不可机械核对 |
| G5 | 只给文件名不给行号的引用 | 未统计 | 本普查口径就是 `行号` | 不可机械核对 |
| G6 | 引用**仓外**路径 | 27 处（表 A1） | 仓内无此文件 | 已在表 A1 登记 |
| G7 | `docs/BACKLOG/queue.json` | 164 处 | 负责人路权 ⇒ **只登记不判** | 判定仍照做，仅登记性质不同 |

⚠ **口径声明**：任务给的口径是「`include/XF/<头路径>:<行号>`」；本普查**扩到全仓**（含 `src/` `tools/` `tests/`
与**文档→文档**的引用），因为**同一失效机制**在这些面上同样成立 ⇒ ⇒ 分列在 §3 的「目标类型」维度里。

---

## 2. 量具分辨力自证（**证明本量具不是恒绿的**）

### 2.1 阴性对照（故意引一个**明显正确**的行号 ⇒ 量具必须判「正确」）

在 `build/_hlref/ctlrepo/` 建**一次性 scratch git 仓库**（**不是** XF 仓库 ⇒ **不触碰 XF 的 git 历史**），
内含从 `4b90171` 复制的真实头 `include/XF/Solver/Fatigue.h` 与人工构造的引用文档，跑**同一份** `audit.py`：

```
真实头文件行数 = 307 ；对照行 = 108
对照行内容 = 'int32_t  structSize;   ///< **首字段，必须 == sizeof(XfFatigueCurve)**'

=== ① 阴性对照（未变异）===
  verdict=CORRECT    n=1  → include/XF/Solver/Fatigue.h:108
  verdict=OOB        n=1  → include/XF/Solver/Fatigue.h:99999
  verdict=NOFILE     n=1  → include/XF/Solver/__NoSuch__.h:10
  verdict=REVIEW     n=1  → include/XF/Solver/Fatigue.h:7（无内容断言）
  ✔ CORRECT 命中：目标=include/XF/Solver/Fatigue.h 行号=108 实际='int32_t  structSize; …'
  期望 OOB 命中：✔   期望 NOFILE 命中：✔
```

⇒ **四类对照全部按预期判**：正确 ⇒ `CORRECT`；越界 ⇒ `OOB`；文件不存在 ⇒ `NOFILE`；无断言 ⇒ `REVIEW`。

### 2.2 变异对照（**把原本正确的引用弄陈旧 ⇒ 量具必须翻脸**）

在同一个 scratch 仓库里，把目标头**顶部插入 5 行**（模拟并发组员在公共头上的改动）后重跑**同一份** `audit.py`：

```
=== ② 变异对照（目标头顶部插入 5 行）===
  verdict=STALE      n=1
  ✔ 变异后原引用被判 STALE（目标=include/XF/Solver/Fatigue.h 行号=108）
    被引行实际内容 = '    XF_MEAN_USER       = 4   ///< 用户修正（回调）'
    订正候选（实测）= [113] （期望真实行 108 + 5 = 113）

SELFTEST_OK
```

⇒ **订正行号实测 = 113 = 真实行 108 + 5，精确吻合** ⇒ ⇒
**量具有分辨力**：它能察觉「同一引用在文件增删行后失效」，并给出**实测**的新行号；**不是恒绿**。

### 2.3 人工抽检一致性（人眼逐条核对量具结论）

在 `build/_hlref/sample.py` 上按固定种子 `20261022` 分层抽样，逐条人眼核对：

| 抽样 | 池 | 抽样 | 结论 |
|---|---:|---:|---|
| `STALE` | 1364 | 8 | **7 条确认为真阳性**（含「写出时对、现已漂移」与「自始误引」两类），**1 条存疑**（同行多引用的断言串味） |
| `CORRECT` | 985 | 8 | **7 条确认正确**，**1 条存疑**（`Fault.h:95`：文档给的是**调用签名**而非声明 ⇒ 弱锚点命中） |
| `HISTORICAL`（**收紧前的旧判**） | 9 | 9 | **9 条全部复核为「活指针」而非历史陈述** ⇒ 据此**收紧判据**（见 §5.3） |

⇒ **已复核样本的一致率 = 14/16 = 87.5 %**（STALE 87.5 % / CORRECT 87.5 %）⇒
**偏差方向是「偏保守」**（把可疑的留成 `REVIEW`/`SUSPECT`，而不是硬判）⇒ 与 §0 的分布一致。

### 2.4 量具的**已知失效模式**（本次逐条修正，每条都有实测后果）

量具在成型过程中被自己的抽检打脸 **5 次**，修正记录如下（**这是「量具有分辨力」的反面证据**：
如果它恒绿，这 5 条就不会被发现）：

| # | 失效模式 | 症状 | 修正 | 实测后果 |
|---|---|---|---|---|
| M1 | 区间引用未拼接 | `:127-128` 只看首行 ⇒ 断言在第二行 ⇒ 假「陈旧」 | 被引文本 = 区间**拼接** | 假阳性大幅下降 |
| M2 | 同行多引用取「最近的内联码」 | 一行 3 个引用各配不同内容 ⇒ 张冠李戴 | 断言**按最近引用分配**（每行内 Voronoi 分配） | `g14_warning_ledger.md` 假阳性清零 |
| M3 | 省略式引用被当内容断言 | `:204-205`（= 行引用）被当成「该行应有的文字」 | 路径/省略号形态**不作内容断言** | 假阳性再降 |
| M4 | 无漂移证据也判「陈旧」 | 断言在目标文件里**根本不存在**也判陈旧 | **陈旧必须有正向漂移证据**（断言/锚点在**别处**存在） | 不可核对者一律落 `REVIEW` |
| M5 | 「当前第 N 行」被当历史陈述 | `ilu_symmetry.md` 的「（当前第 98 行）」被划进历史引用 | `当前/现在/现行/今` 前缀 ⇒ **排除**出 assert 模式 | 历史引用 9 → 1（收紧后靠文档级声明回升到 **31**） |

---

## 3. 判定分布

### 3.1 总分布

| 判定 | 处数 | 占比 | 目标：头文件 | 目标：源文件 | 目标：文档 | 不可解析 |
|---|---:|---:|---:|---:|---:|---:|
| 正确 `CORRECT` | 985 | 25.3 % | 606 | 273 | 81 | 25 |
| 陈旧 `STALE` | 1364 | 35.1 % | 876 | 430 | 32 | 26 |
| 历史引用 `HISTORICAL` | 31 | 0.8 % | 21 | 8 | 1 | 1 |
| 越界 `OOB` | 29 | 0.7 % | 11 | 13 | 3 | 2 |
| 文件不存在 `NOFILE` | 27 | 0.7 % | — | — | — | 27 |
| 路径歧义 `AMBIG` | 33 | 0.8 % | — | — | — | 33 |
| 上下文不可解析 `NOPATH` | 82 | 2.1 % | — | — | — | 82 |
| 疑似漂移 `SUSPECT` | 267 | 6.9 % | 145 | 99 | 16 | 7 |
| 未能独立验证 `REVIEW` | 1071 | 27.5 % | 471 | 383 | 193 | 24 |
| **合计** | **3889** | 100 % | **2130** | **1206** | **326** | **142** |

### 3.2 陈旧的两种成因（**这两类的处置完全不同**）

| 成因 | 处数 | 头 | 源 | 文档 | 处置 |
|---|---:|---:|---:|---:|---|
| **自始误引**（写下时就在错的行） | **936** | 571 | 322 | 31 | **必订正**（它从来不是对过去的忠实记录） |
| **活指针漂移**（写出时对、现已漂移） | **428** | 305 | 108 | 1 | **必订正**（订正的是**定位器**，结论不动） |

### 3.3 「正确」的置信度分层（**高置信可依赖，低置信只作参考**）

| 置信度 | 处数 | 含义 |
|---|---:|---|
| **高** | **898** | 文档的**逐字断言**（内联代码 / 引号原文）落在被引行上 |
| 中 | 87 | 只有**标识符锚点**落在被引行上（无逐字断言）⇒ 可能命中同名的别处 |

### 3.4 陈旧项的「订正候选」唯一性（**订正行号是不是实测唯一**）

| 订正候选 | 处数 | 含义 |
|---|---:|---|
| **唯一** | **426** | 断言文本在目标文件中**只出现一次** ⇒ 订正行号**唯一且实测** |
| 多候选 | **938** | 断言文本在目标文件中出现多次（如 `XF_BAD_PARAM`）⇒ 给出**候选集**，**须人工在候选中择一** |
| 无候选 | 0 | — |

⚠ **表 B / 表 C 给出的「订正候选」是实测候选集；首选行按文档语义词（矩阵 / 散文 / 实现）打分择优**，
**但多候选的 938 处不能直接当订正值用** ⇒ 这是 §9 的第 1 条存疑。

---

## 4. 必须立刻订正的清单（**按严重度排序**）

⚠ **本组员不改任何既有文件** ⇒ 以下全部**只登记**，由负责人按各自 owner 路权订正。

### S1 · 读者按引用去查**直接扑空**（171 处，全量见表 A1–A4）

| 子类 | 处数 | 典型 | 后果 |
|---|---:|---|---|
| **A1 目标文件不存在** | **27** | `docs/ABI/XF_0.1.0-abi.txt:2040`（旧版 ABI 基线已被 `0.2.0` 取代）、`docs/ABI/XF_0.1.0-typedef-prose.txt:95`、`include/XF/Core/Demo.h:11`（自测夹具，非仓内文件）、`run_output.txt:111`（运行产物，非仓内文件） | 读者按它去查 ⇒ **查无此物** |
| **A2 行号越界** | **29** | 引用行号 > 目标文件当前行数（多为文件**变短**或行号**从旧基线沿用**） | 读者跳过去 ⇒ **空行 / 越界** |
| **A3 目标路径歧义** | **33** | `Stub.cpp:45-55` ⇒ 仓内 **39 个同名 `Stub.cpp`** | 读者无法定位 ⇒ **二义** |
| **A4 上下文式引用不可解析** | **82** | 裸「第 N 行」/「行 N」且上下文未给出可解析的目标文件 | 读者**无从查起** |

### S2 · **自始误引**（936 处 —— 写下时就在错的行 ⇒ 与历史无关，**必订正**）

- 全量清单：**表 B**（按文档顺序，附被引行实际内容 + 文档断言 + 实测订正候选行号）。
- 头文件聚集度 Top：`include/XF/Solver/Fatigue.h` 128 · `include/XF/Core/Status.h` 111 ·
  `include/XF/Linalg/Sparse.h` 66 · `include/XF/Solver/Convergence.h` 66 ·
  `include/XF/Linalg/Oper.h` 49 · `include/XF/Linalg/Precond.h` 40。
- 文档聚集度 Top：`g14_warning_ledger.md` 192 · `ilu_sym_gate_proposal.md` 115 ·
  `convergence_rule_gaps.md` 81 · `D-10-dense-rulings.md` 72 · `dense_contract_research.md` 67。

### S3 · **活指针漂移**（428 处 —— 写出时对、现已漂移 ⇒ 结论仍成立，**订正的是定位器**）

- 全量清单：**表 C**。
- 典型（我已逐字核对，见 §2.3）：
  `fatigue_family_ruling_candidates.md:39` → `include/XF/Solver/Fatigue.h:211`（断言「`loadSpectrum` 载荷谱…」）
  ⇒ 基准 commit `4f6da37c` 处**确实命中**该行 ⇒ 现被引行是 `stress 该点应力张量历程` ⇒ **实测订正候选 238 / 249 / 261**。
  `eigen_howmany.md:263` → `include/XF/Linalg/Eigen.h:307-309` ⇒ **实测订正候选 335**。
  `eigen_howmany.md:1112` → `src/Linalg/Eigen/Eigen.cpp:123` ⇒ 被引行现为 `#include "XF/Linalg/Eigen.h"` ⇒ **实测订正候选 148**。
  `D-10-dense-rulings.md:1571` → `include/XF/Core/Entity.h:111` ⇒ **实测订正候选 114**。

### S4 · 疑似漂移（267 处 —— **未下结论**，待人工判读）

全量：**表 E**（附被引行实际内容 + 锚点 + 锚点实测行号）。

---

## 5. 「历史引用」类 —— **故意不改**（**判据 + 清单**）

### 5.1 本类**为什么单列**

任务给的分辨点是：**「陈旧」= 现在指错了行（该订正）** vs
**「历史引用」= 指的是当时的行号（属决策链的一部分 ⇒ 不许改）**。
⇒ **改错一边就是篡改历史** ⇒ ⇒ 必须有**可复核的判据**，不能靠感觉。

### 5.2 判据（**三轴**，逐条可复核）

| 轴 | 名称 | 怎么判 | 为什么这样判 |
|---|---|---|---|
| **W** | **写出时是否正确** | 把**目标文件**回放到**该文档的基准 commit**（文档自述的基准 commit；无自述则取**该文档自身最后一次改动的 commit**）⇒ 文档的断言是否落在**被引行**上 | **W=False ⇒ 自始误引** ⇒ 它**从来不是**对过去的忠实记录 ⇒ **与历史无关 ⇒ 必订正**。W=True ⇒ 写下时是对的 ⇒ **不是笔误** |
| **D** | **文档级时点声明** | 文档**自述**「**全部行号均以 commit X 为准**」⇒ 该文档的行号引用**按设计**是 X 时的行号 | 这是**仓内既有惯例**（§5.4 列了 6 份样板）⇒ **声明本身就是「这是历史引用」的自证** |
| **M** | **行号是断言对象还是定位指针** | 句子断言的是**那一行的内容/位置本身**（「第 N 行」「该处写着…」）⇒ **assert**；句子断言的是某个**代码实体**，行号只是「它在哪」的标注（「头已承诺：`X.h:127`」）⇒ **locator** | 决定**漂移后要改什么**：assert ⇒ 行号**就是结论** ⇒ 改它 = 篡改历史；locator ⇒ 行号只是定位器 ⇒ 结论仍成立 ⇒ **改定位器** |

**判定矩阵（与实现一致）**：

| W | D | 判定 | 处置 |
|---|---|---|---|
| **False**（写下时就错） | 任意 | **陈旧 · 自始误引** | **必订正**（它不是历史记录的一部分） |
| **True**（写出时对） | **是**（文档自述行号以某 commit 为准） | **历史引用** | **不许改** ⇒ 只登记 |
| **True** | 否 | **陈旧 · 活指针漂移** | **必订正**（订正定位器，结论不动） |
| — | — | M 轴为**辅助**：无 D 声明、但句子是「时点锚定 + assert」时，也判历史引用 | 兜底 |

⚠ **与量具自证的联动**：§2.3 的历史引用 9 条人工复核**全部**判为「活指针」
⇒ ⇒ 判据据此收紧（排除「**当前**第 N 行」这类**明示现在在哪**的活指针）⇒
⇒ **收紧后历史引用反而回升到 31 处**，因为**文档级声明（D 轴）比句级线索更硬**。

### 5.3 本类的**边界与反例**（**故意不列进去的**）

- `ilu_symmetry.md:285` 写「`Precond.h` … （**当前**第 98 行）」⇒ **活指针**（明示现在在哪）⇒ **列入 S3，不列入历史引用**。
- `g14_warning_ledger.md:143` 写「`Status.h:211-212` **自己写着**「迭代达上限仍未满足准则…」」⇒
  **locator**（断言落在那句话上，行号只是定位器）⇒ **列入 S3，不列入历史引用**。
- `eigen_howmany.md:388` 写「`Eigen.h:240` **逐字**「调 Arena 提示值…」」⇒ 同上 ⇒ **列入 S3**。
- ⇒ **判据的实质**：**「当时那行写着什么」是历史陈述；「哪一行写着它」是定位器。**

### 5.4 仓内「行号以某 commit 为准」的**样板文档**（6 份，实测原文）

| 文档 | 原文（实测） |
|---|---|
| `docs/BREAKING-CHANGES.md:8` | 「**引用口径**：每条依据给出「**裁定号**（稳定锚点）+ **基线行号**（该 commit 下的行号，仅作辅助定位）+ **原话摘录**」 |
| `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:7` | 「⇒ 本报告**全部行号均以该 commit 的工作树内容为准**；工作树与基准不一致处单独标注」 |
| `docs/DEFECTS/evidence/abi_layout_fingerprint.md:507` | 「**行号基准**：本报告所有代码行号均以 **commit `e6c03c4`** 为准」 |
| `docs/DEFECTS/evidence/abi_remaining_gaps.md:339` | 「**行号与结论基准**：代码行号与结论均以 commit **`7ecbb41`** 为基准」 |
| `docs/DEFECTS/evidence/fatigue_family_wiring.md:5` | 「**全部行号均以该 commit 的工作区快照为准；他人后续提交会造成行号漂移（见 §0.3）**」 |
| `docs/DEFECTS/evidence/fatigue_psd_formulas.md:6` | 「⇒ 全部 `txt/XF/14_疲劳与寿命设计.md` 行号引用均以此 commit 为准」 |

⚠ **`fatigue_family_wiring.md` 这一条最典型**：它**自己就预告了行号漂移** ⇒
它的行号引用**按设计**是快照行号 ⇒ **不许改**。

### 5.5 历史引用清单（**31 处，全量见表 D**）

| 文档 | 处数 | 基准 commit |
|---|---:|---|
| `docs/DEFECTS/evidence/fatigue_family_wiring.md` | 26 | `d8e15cbfad92` |
| `docs/DEFECTS/evidence/abi_layout_fingerprint.md` | 4 | `e6c03c405237` |
| `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 1 | `cd0a2868cdf7` |

⚠ **对本轮题目的直接影响**：**`abi_enum_comment_stale_refs.md` 自己声明「全部行号均以该 commit 为准」**
⇒ ⇒ **该报告里那些「过期行号」按其自身口径属历史引用** ⇒ ⇒
**在负责人裁定「15 项必须立刻订正」时，其中「过期行号」那几项需要先过 D 轴**：
**若它们落在自述了基准 commit 的文档里 ⇒ 属历史引用 ⇒ 不该改**（改了就把「当时核过、后来漂了」这条考古线索抹掉）。

---

## 6. 未能独立验证 / 疑似漂移（**如实登记，不硬判**）

| 桶 | 处数 | 为什么判不了 | 负责人怎么用 |
|---|---:|---|---|
| `REVIEW` 未能独立验证 | **1071** | 文档**只给了定位器**（`X.h:127`），**没有任何内容断言** ⇒ 机械上无从判断「它当初指的是不是这行」 | 人工抽样判读；`sample.py REVIEW <n> <seed>` |
| `SUSPECT` 疑似漂移 | **267** | 只有**标识符锚点**不在被引行、但锚点在目标文件**别处**存在 ⇒ 证据弱 | 表 E 给了被引行实际内容 + 锚点 + 锚点实测行号 ⇒ 人工判读 |

⚠ **`REVIEW` 占 27.5 %，是本轮最大的盲区** ⇒ ⇒ 它本身是一条**结论**：
**本仓大量 `路径:行号` 引用是「纯定位器」，既无内容断言、也无时点声明**
⇒ ⇒ 既**不可机器核对**，也**不可机器订正** ⇒ ⇒ 只能人工，或改用**符号锚 + 章节号**替代行号。

---

## 7. 并发组员在途改动的影响（**时点标注**）

| 项 | 实测 |
|---|---|
| 基准 commit | `4b90171bc6850cec2ea5e5843846fedccea11ee4`（`git rev-parse HEAD`，观测时点 **2026-10-22**） |
| 读数来源 | **全部行号读数取自 `git show 4b90171:<path>`（commit blob）** ⇒ **结论对工作树漂移免疫**（可复现） |
| 另一组员的在途面 | `include/XF/Solver/*` + `include/XF/Post/*` 共 **18 个文件** |
| **时点观测** | 逐个比对 `git hash-object <file>`（工作树） vs `git rev-parse 4b90171:<file>`（commit blob）⇒ **18/18 相同** ⇒ 该组员**当时尚未落盘**改动（或已提交） |
| **受影响的引用** | 指向这 18 个头的引用共 **900 处**：陈旧 367 · 未能独立验证 218 · 正确 213 · 疑似 79 · 历史引用 21 · 越界 2 |
| **结论的时点性** | ⚠ **本报告对「指向这 18 个头」的 900 处结论，只对 `4b90171` 成立** ⇒ ⇒ **该组员一旦落盘，这 900 处必须重跑**（重跑命令见 §8，只需改 `XF_AUDIT_PIN`） |
| 对「历史引用」判定的影响 | ⚠ 目标文件若在其后**变长**，被引行**下移** ⇒ **W 判据（写出时是否命中）会翻转** ⇒ ⇒ **历史引用与陈旧的划分对该组员在途头**存在时点依赖 ⇒ ⇒ **以本报告记录的基准 commit 为准** |

⚠ **另需注意**：`include/XF/Solver/Fatigue.h` 是**陈旧项最集中的头（128 处）**，且**正落在另一组员的在途面内**
⇒ ⇒ **该头的订正应等其落盘后一次性做**，否则会**二次漂移**。

---

## 8. 一键复核命令

```bash
# ① 全量重跑（抽取 + 核对 + 分布 + 统计 + 本报告表格）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 build/_hlref/audit.py && python3 build/_hlref/summary.py && \
  python3 build/_hlref/stats.py && python3 build/_hlref/mkreport.py > build/_hlref/tables.md"

# ② 量具分辨力自证（阴性对照 + 变异对照；用 scratch 仓库，不碰 XF 的 git 历史）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/_hlref/selftest.py"

# ③ 逐行复核某一处引用（把 <目标文件> / <行号> 换成表里的值）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && git show 4b90171:<目标文件> | sed -n '<行号>p'"

# ④ 抽样人工判读（<class> ∈ CORRECT|STALE|HISTORICAL|SUSPECT|REVIEW|OOB|NOFILE|AMBIG|NOPATH）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/_hlref/sample.py STALE 20 20261022"

# ⑤ 并发组员落盘后重跑（改 PIN；先确认工作树已含其改动）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  XF_AUDIT_PIN=<新commit> python3 build/_hlref/audit.py"
```

⚠ ⑤ 需注意：`audit.py` 默认读 **`git show <PIN>:<path>`** ⇒ 换 PIN 即换基准 ⇒ **结论与基准绑定**。

---

## 9. 仍存疑 / 待负责人裁定

1. **938 处陈旧的订正候选不唯一**（§3.4）⇒ 表 B/C 给的是**实测候选集**，首选行按语义词打分择优
   ⇒ **多候选处不能直接当订正值用** ⇒ 需人工在候选中择一（典型：断言文本是 `XF_BAD_PARAM` 这类**多处出现**的码）。
2. **267 处疑似漂移未下结论**（§6）⇒ 只有标识符锚点，证据弱 ⇒ 未列入「必订正」。
3. **1071 处未能独立验证**（§6）= **27.5 % 的引用无法机器核对** ⇒ 本轮**给不出**它们的漂移结论 ⇒
   ⇒ 这是**本轮最大的盲区**，也可能是**最大的系统性风险**（纯定位器引用既不可核对也不可订正）。
4. **`L####` 台账行号族未纳入**（G1，205 处）⇒ **另一族引用漂移** ⇒ 建议单开一轮。
5. **逗号多行号形态漏计后半**（G2）⇒ 形如 `IO/Stream.h:78,155` 的引用只登记了 `:78`。
6. **33 处路径歧义**（A3）⇒ 仓内 **39 个同名 `Stub.cpp`** ⇒ 需要一条**目录语义消歧规则**（不是行号问题，是命名问题）。
7. **82 处裸「第 N 行 / 行 N」不可解析**（A4）⇒ 其目标需人眼读上下文才知。
8. **`docs/BACKLOG/queue.json`（164 处）属负责人路权** ⇒ 本报告**只登记不判**。
9. ⚠ **本轮只出清单、未改任何既有文件** ⇒ **订正尚未发生** ⇒ 订正后本报告的「陈旧」计数会变（自证闭环缺失）⇒
   ⇒ 建议负责人订正后**重跑一次并把结果附在本文件下**（§8 ①），形成「登记 → 订正 → 复核」闭环。

---

## 附：自动生成的逐处清单（表 A1 – 表 G）

<!-- 以下表格由 `build/_hlref/mkreport.py` 从 `build/_hlref/refs.json` 自动生成；输入 = 本报告 §8 ① 的重跑结果 -->

<!-- ===== 自动生成：build/_hlref/mkreport.py（输入 build/_hlref/refs.json） ===== -->

#### 表 A1 · 目标文件不存在（读者按它去查直接扑空）—— 27 处，全量

| # | 引用位置 | 引用原文 | 判定 | 实测原因 |
|---|---|---|---|---|
| A1-1 | `docs/BACKLOG/queue.json:139` | `行 42` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-2 | `docs/BACKLOG/queue.json:139` | `行 141` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-3 | `docs/DEFECTS/D-10-dense-rulings.md:1451` | `行 5` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-4 | `docs/DEFECTS/D-10-dense-rulings.md:1452` | `行 3` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-5 | `docs/DEFECTS/D-10-dense-rulings.md:3617` | `行 3381` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-6 | `docs/DEFECTS/evidence/abi_voidptr_impact.md:77` | `行 2541` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-7 | `docs/DEFECTS/evidence/amg_iso48_anchor.md:379` | `第 4 行` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-8 | `docs/DEFECTS/evidence/callback_fault_outlet.md:50` | `docs/ABI/XF_0.1.0-abi.txt:2040` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-9 | `docs/DEFECTS/evidence/callback_fault_outlet.md:138` | `docs/ABI/XF_0.1.0-abi.txt:2040` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-10 | `docs/DEFECTS/evidence/coupled_partial_field.md:23` | `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-11 | `docs/DEFECTS/evidence/coupled_partial_field.md:253` | `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-12 | `docs/DEFECTS/evidence/coupled_partial_field.md:367` | `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-13 | `docs/DEFECTS/evidence/coupled_partial_field.md:397` | `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-14 | `docs/DEFECTS/evidence/deadopts_selftest.md:80` | `include/XF/Core/Demo.h:11` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-15 | `docs/DEFECTS/evidence/deadopts_selftest.md:81` | `src/Core/Demo.cpp:4` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-16 | `docs/DEFECTS/evidence/deadopts_selftest.md:82` | `src/Core/Demo.cpp:8` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-17 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:571` | `abi.txt:2169` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-18 | `docs/DEFECTS/evidence/ghostapi_selftest.md:95` | `include/XF/Core/Demo.h:8` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-19 | `docs/DEFECTS/evidence/ghostapi_selftest.md:96` | `src/Core/Demo/Demo.cpp:10` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-20 | `docs/DEFECTS/evidence/ghostapi_selftest.md:97` | `src/Core/Demo/Demo.cpp:16` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-21 | `docs/DEFECTS/evidence/ghostapi_selftest.md:98` | `src/Core/Demo/Other.cpp:3` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-22 | `docs/DEFECTS/evidence/heat_noconverge_class.md:341` | `行 107` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-23 | `docs/DEFECTS/evidence/heat_noconverge_class.md:342` | `行 122` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-24 | `docs/DEFECTS/evidence/heat_noconverge_class.md:343` | `行 135` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-25 | `docs/DEFECTS/evidence/ilu_negpivot.md:43` | `run_output.txt:111` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-26 | `docs/DEFECTS/evidence/solver_fault_outlet.md:64` | `docs/ABI/XF_0.1.0-abi.txt:1927` | **文件不存在** | 目标路径在仓库中不存在（missing） |
| A1-27 | `tools/ruling_ref_check.py:35` | `...md:271` | **文件不存在** | 目标路径在仓库中不存在（missing） |

#### 表 A2 · 行号越界（文件存在，但行号超过文件行数）—— 29 处，全量

| # | 引用位置 | 引用的目标 | 被引行实际内容 | 实测原因 |
|---|---|---|---|---|
| A2-1 | `docs/BACKLOG/queue.json:183` | `tests/Unit/Math/TestTensor.cpp:582` |  | 行号 582 越界（文件共 412 行） |
| A2-2 | `docs/BACKLOG/queue.json:183` | `tests/Unit/Math/TestTensor.cpp:484` |  | 行号 484 越界（文件共 412 行） |
| A2-3 | `docs/BACKLOG/queue.json:3227` | `CMakeLists.txt:195` |  | 行号 195 越界（文件共 178 行） |
| A2-4 | `docs/DEFECTS/D-10-dense-rulings.md:508` | `src/Linalg/Dense/DenseTrans.cpp:0` |  | 行号 0 越界（文件共 491 行） |
| A2-5 | `docs/DEFECTS/D-10-dense-rulings.md:1979` | `include/XF/Solver/LayerCtx.h:217` |  | 行号 217 越界（文件共 134 行） |
| A2-6 | `docs/DEFECTS/D-10-dense-rulings.md:3350` | `tools/gen_stub.py:1099` |  | 行号 1099 越界（文件共 1031 行） |
| A2-7 | `docs/DEFECTS/D-10-dense-rulings.md:3381` | `docs/DEFECTS/evidence/l8_l9_layer_conflict.md:629` |  | 行号 629 越界（文件共 106 行） |
| A2-8 | `docs/DEFECTS/D-10-dense-rulings.md:3381` | `docs/DEFECTS/evidence/l8_l9_layer_conflict.md:1704` |  | 行号 1704 越界（文件共 106 行） |
| A2-9 | `docs/DEFECTS/D-10-dense-rulings.md:3381` | `docs/DEFECTS/evidence/l8_l9_layer_conflict.md:1787` |  | 行号 1787 越界（文件共 106 行） |
| A2-10 | `docs/DEFECTS/D-10-dense-rulings.md:3608` | `include/XF/Linalg/Ordering.h:3381` |  | 行号 3381 越界（文件共 346 行） |
| A2-11 | `docs/DEFECTS/D-10-dense-rulings.md:3608` | `include/XF/Linalg/Ordering.h:1704` |  | 行号 1704 越界（文件共 346 行） |
| A2-12 | `docs/DEFECTS/D-10-dense-rulings.md:3608` | `include/XF/Linalg/Ordering.h:1787` |  | 行号 1787 越界（文件共 346 行） |
| A2-13 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:112` | `include/XF/Solver/Convergence.h:2050` |  | 行号 2050 越界（文件共 281 行） |
| A2-14 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:251` | `tools/abi.py:2050` |  | 行号 2050 越界（文件共 1099 行） |
| A2-15 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:197` | `docs/ABI/XF_0.2.0-abi.txt:0` |  | 行号 0 越界（文件共 2641 行） |
| A2-16 | `docs/DEFECTS/evidence/amg_iso48_anchor.md:404` | `include/XF/Linalg/Precond.h:2079` |  | 行号 2079 越界（文件共 577 行） |
| A2-17 | `docs/DEFECTS/evidence/contract5_l1_review.md:100` | `include/XF/Core/Status.h:802` |  | 行号 802 越界（文件共 318 行） |
| A2-18 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:412` | `include/XF/XF.h:2541` |  | 行号 2541 越界（文件共 92 行） |
| A2-19 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:23` | `include/XF/Linalg/Dense.h:0` |  | 行号 0 越界（文件共 587 行） |
| A2-20 | `docs/DEFECTS/evidence/determinism_selftest.md:862` | `src/Linalg/Ordering/Ordering.cpp:0` |  | 行号 0 越界（文件共 2372 行） |
| A2-21 | `docs/DEFECTS/evidence/determinism_selftest.md:863` | `src/Linalg/Ordering/Ordering.cpp:0` |  | 行号 0 越界（文件共 2372 行） |
| A2-22 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:364` | `src/Solver/Fatigue/Stub.cpp:57` |  | 区间终点 61 越界（文件共 57 行） |
| A2-23 | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:268` | `src/Solver/Fatigue/Stub.cpp:70` |  | 行号 70 越界（文件共 57 行） |
| A2-24 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:155` | `src/Solver/Fatigue/Stub.cpp:57` |  | 区间终点 61 越界（文件共 57 行） |
| A2-25 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:156` | `src/Solver/Fatigue/Stub.cpp:63` |  | 行号 63 越界（文件共 57 行） |
| A2-26 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:157` | `src/Solver/Fatigue/Stub.cpp:70` |  | 行号 70 越界（文件共 57 行） |
| A2-27 | `docs/DEFECTS/evidence/math_noconverge_scope.md:69` | `src/Solver/Fatigue/Stub.cpp:57` |  | 区间终点 61 越界（文件共 57 行） |
| A2-28 | `docs/DEFECTS/evidence/matrix_outcol_policy.md:435` | `include/XF/Linalg/Sparse.h:0` |  | 行号 0 越界（文件共 553 行） |
| A2-29 | `tests/Unit/Linalg/TestDenseTrans.cpp:36` | `include/XF/Linalg/Dense.h:0` |  | 行号 0 越界（文件共 587 行） |

#### 表 A3 · 目标路径歧义（仓内有多个同名候选，需人工择一）—— 33 处，全量

| # | 引用位置 | 引用原文 | 候选目标（实测） |
|---|---|---|---|
| A3-1 | `docs/BACKLOG/queue.json:301` | `L4（Field/Field.h:111` | :include/XF/Core/Field.h、include/XF/Field/Field.h |
| A3-2 | `docs/BACKLOG/queue.json:1180` | `第 0 行` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-3 | `docs/BACKLOG/queue.json:2520` | `src/Solver/Convergence/Stub.cpp:38-42` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-4 | `docs/DEFECTS/D-10-dense-rulings.md:1206` | `src/Solver/Convergence/Stub.cpp:38-42` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-5 | `docs/DEFECTS/D-10-dense-rulings.md:1245` | `src/Solver/Convergence/Stub.cpp:38-54` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-6 | `docs/DEFECTS/D-10-dense-rulings.md:1960` | `行 120` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-7 | `docs/DEFECTS/D-10-dense-rulings.md:1980` | `第 209 行` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-8 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:400` | `Stub.cpp:45-55` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-9 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:597` | `Stub.cpp:45-55` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-10 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:599` | `Stub.cpp:57-61` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-11 | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:136` | `.\Solver\Fatigue\Stub.cpp:45` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-12 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:531` | `Stub.cpp:6` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-13 | `docs/DEFECTS/evidence/g15_pm001_ledger.md:114` | `src/Solver/Analysis/Stub.cpp:39-43` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-14 | `docs/DEFECTS/evidence/g15_pm001_ledger.md:126` | `src/Solver/Spectral/Stub.cpp:45-49` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-15 | `docs/DEFECTS/evidence/g15_pm001_ledger.md:132` | `src/Solver/Spectral/Stub.cpp:45-49` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-16 | `docs/DEFECTS/evidence/ghostapi_selftest.md:99` | `src/Core/Demo/Stub.cpp:3` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-17 | `docs/DEFECTS/evidence/l8_fault_writeback_scope.md:456` | `src/Solver/Convergence/Stub.cpp:23` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-18 | `docs/DEFECTS/evidence/l8_fault_writeback_scope.md:457` | `src/Solver/Convergence/Stub.cpp:38` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-19 | `docs/DEFECTS/evidence/math_noconverge_scope.md:19` | `Convergence/Stub.cpp:41` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-20 | `docs/DEFECTS/evidence/math_noconverge_scope.md:69` | `Stub.cpp:25` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-21 | `docs/DEFECTS/evidence/math_noconverge_scope.md:69` | `Stub.cpp:33` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-22 | `docs/DEFECTS/evidence/math_noconverge_scope.md:70` | `src/Solver/Fluid/Stub.cpp:63-67` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-23 | `docs/DEFECTS/evidence/math_noconverge_scope.md:70` | `Stub.cpp:25` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-24 | `docs/DEFECTS/evidence/math_noconverge_scope.md:73` | `src/Solver/Convergence/Stub.cpp:38-42` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-25 | `docs/DEFECTS/evidence/result_structsize_audit.md:907` | `Stub.cpp:51` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-26 | `docs/DEFECTS/evidence/solver_fault_outlet.md:19` | `src/Solver/Convergence/Stub.cpp:38-42` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-27 | `docs/DEFECTS/evidence/solver_fault_outlet.md:45` | `src/Solver/Convergence/Stub.cpp:38-42` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-28 | `docs/DEFECTS/evidence/solver_fault_outlet.md:109` | `Stub.cpp:50-54` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-29 | `docs/DEFECTS/evidence/solver_fault_outlet.md:118` | `Stub.cpp:38-54` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-30 | `docs/DEFECTS/evidence/solver_fault_outlet.md:131` | `Stub.cpp:38-54` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |
| A3-31 | `txt/XF/09_非线性与线性求解设计.md:1587` | `Field.h:38` | :include/XF/Core/Field.h、include/XF/Field/Field.h |
| A3-32 | `txt/XF/11_热传导与流体求解设计.md:1408` | `Field.h:37` | :include/XF/Core/Field.h、include/XF/Field/Field.h |
| A3-33 | `txt/XF/19_开发路线图与里程碑.md:87` | `行 3` | :src/Comp/Registry/Stub.cpp、src/Elem/ElemKernel/Stub.cpp、src/Elem/Eval/Stub.cpp…（共 37 个） |

#### 表 A4 · 上下文式引用（裸「第 N 行」/「行 N」）无法解析出目标文件 —— 82 处，全量

| # | 引用位置 | 引用原文 | 实测原因 |
|---|---|---|---|
| A4-1 | `docs/BACKLOG/queue.json:4032` | `行 1099` | 上下文未能解析出目标文件 |
| A4-2 | `docs/BACKLOG/queue.json:4420` | `行 212` | 上下文未能解析出目标文件 |
| A4-3 | `docs/BACKLOG/queue.json:5758` | `第 104 行` | 上下文未能解析出目标文件 |
| A4-4 | `docs/DEFECTS/D-10-dense-rulings.md:139` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-5 | `docs/DEFECTS/D-10-dense-rulings.md:2414` | `行 688` | 上下文未能解析出目标文件 |
| A4-6 | `docs/DEFECTS/D-10-dense-rulings.md:2428` | `行 688` | 上下文未能解析出目标文件 |
| A4-7 | `docs/DEFECTS/evidence/Ordering.amd-fixed.cpp:433` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-8 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:196` | `行 394` | 上下文未能解析出目标文件 |
| A4-9 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:376` | `行 394` | 上下文未能解析出目标文件 |
| A4-10 | `docs/DEFECTS/evidence/abi_voidptr_impact.md:334` | `行 12` | 上下文未能解析出目标文件 |
| A4-11 | `docs/DEFECTS/evidence/abi_voidptr_impact.md:334` | `行 0` | 上下文未能解析出目标文件 |
| A4-12 | `docs/DEFECTS/evidence/abi_voidptr_impact.md:337` | `行 22` | 上下文未能解析出目标文件 |
| A4-13 | `docs/DEFECTS/evidence/abi_voidptr_impact.md:337` | `行 0` | 上下文未能解析出目标文件 |
| A4-14 | `docs/DEFECTS/evidence/coupled_partial_field.md:347` | `行 120` | 上下文未能解析出目标文件 |
| A4-15 | `docs/DEFECTS/evidence/deadopts_selftest.md:117` | `行 3` | 上下文未能解析出目标文件 |
| A4-16 | `docs/DEFECTS/evidence/deadopts_selftest.md:120` | `行 3` | 上下文未能解析出目标文件 |
| A4-17 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:225` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-18 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:517` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-19 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:526` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-20 | `docs/DEFECTS/evidence/dense_impl_design.md:711` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-21 | `docs/DEFECTS/evidence/determinism_selftest.md:685` | `行 0` | 上下文未能解析出目标文件 |
| A4-22 | `docs/DEFECTS/evidence/determinism_selftest.md:691` | `行 1` | 上下文未能解析出目标文件 |
| A4-23 | `docs/DEFECTS/evidence/determinism_selftest.md:698` | `行 0` | 上下文未能解析出目标文件 |
| A4-24 | `docs/DEFECTS/evidence/faulttext_status_design.md:26` | `行 1` | 上下文未能解析出目标文件 |
| A4-25 | `docs/DEFECTS/evidence/heat_noconverge_class.md:344` | `行 150` | 上下文未能解析出目标文件 |
| A4-26 | `docs/DEFECTS/evidence/heat_noconverge_class.md:429` | `行 166` | 上下文未能解析出目标文件 |
| A4-27 | `docs/DEFECTS/evidence/heat_noconverge_class.md:429` | `行 169` | 上下文未能解析出目标文件 |
| A4-28 | `docs/DEFECTS/evidence/ilu_sym_gate_impl.md:213` | `第 43 行` | 上下文未能解析出目标文件 |
| A4-29 | `docs/DEFECTS/evidence/matrix_outcol_policy.md:130` | `行 100` | 上下文未能解析出目标文件 |
| A4-30 | `docs/DEFECTS/evidence/matrix_outcol_policy.md:299` | `行 0` | 上下文未能解析出目标文件 |
| A4-31 | `docs/DEFECTS/evidence/matrix_outcol_policy.md:343` | `行 14` | 上下文未能解析出目标文件 |
| A4-32 | `docs/DEFECTS/evidence/order_bw_independent.md:99` | `行 1` | 上下文未能解析出目标文件 |
| A4-33 | `docs/DEFECTS/evidence/order_bw_independent.md:103` | `行 1` | 上下文未能解析出目标文件 |
| A4-34 | `docs/DEFECTS/evidence/order_bw_independent.md:107` | `行1` | 上下文未能解析出目标文件 |
| A4-35 | `docs/DEFECTS/evidence/order_bw_independent.md:107` | `行2` | 上下文未能解析出目标文件 |
| A4-36 | `docs/DEFECTS/evidence/order_bw_independent.md:108` | `行1` | 上下文未能解析出目标文件 |
| A4-37 | `docs/DEFECTS/evidence/order_bw_independent.md:111` | `行 3` | 上下文未能解析出目标文件 |
| A4-38 | `docs/DEFECTS/evidence/order_bw_independent.md:111` | `行 0` | 上下文未能解析出目标文件 |
| A4-39 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:298` | `行 0` | 上下文未能解析出目标文件 |
| A4-40 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:303` | `行 0` | 上下文未能解析出目标文件 |
| A4-41 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:310` | `行 1` | 上下文未能解析出目标文件 |
| A4-42 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:316` | `行 0` | 上下文未能解析出目标文件 |
| A4-43 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:323` | `行 0` | 上下文未能解析出目标文件 |
| A4-44 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:328` | `行 0` | 上下文未能解析出目标文件 |
| A4-45 | `docs/DEFECTS/evidence/ordering_symgraph_fix.md:344` | `行 1` | 上下文未能解析出目标文件 |
| A4-46 | `docs/DEFECTS/evidence/result_structsize_audit.md:423` | `行 174` | 上下文未能解析出目标文件 |
| A4-47 | `docs/DEFECTS/evidence/result_structsize_audit.md:504` | `行 201` | 上下文未能解析出目标文件 |
| A4-48 | `docs/DEFECTS/evidence/result_structsize_audit.md:505` | `行 37` | 上下文未能解析出目标文件 |
| A4-49 | `docs/DEFECTS/evidence/result_structsize_audit.md:881` | `第 63 行` | 上下文未能解析出目标文件 |
| A4-50 | `docs/DEFECTS/evidence/ruling_renumber_map.md:9` | `行 11` | 上下文未能解析出目标文件 |
| A4-51 | `docs/DEFECTS/evidence/ruling_renumber_map.md:9` | `行 629` | 上下文未能解析出目标文件 |
| A4-52 | `docs/DEFECTS/evidence/ruling_renumber_map.md:10` | `行 1704` | 上下文未能解析出目标文件 |
| A4-53 | `docs/DEFECTS/evidence/ruling_renumber_map.md:10` | `行 1787` | 上下文未能解析出目标文件 |
| A4-54 | `docs/DEFECTS/evidence/solver_seg_table_reconcile.md:73` | `第 3 行` | 上下文未能解析出目标文件 |
| A4-55 | `include/XF/Linalg/Dense.h:78` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-56 | `include/XF/Linalg/Dense.h:79` | `第 1 行` | 上下文未能解析出目标文件 |
| A4-57 | `src/Linalg/Dense/DenseTrans.cpp:429` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-58 | `src/Linalg/Dense/DenseTrans.cpp:429` | `第 1 行` | 上下文未能解析出目标文件 |
| A4-59 | `src/Linalg/Ordering/Ordering.cpp:603` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-60 | `tests/Unit/Linalg/TestDenseBlas.cpp:829` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-61 | `tests/Unit/Linalg/TestDenseBlas.cpp:831` | `第 1 行` | 上下文未能解析出目标文件 |
| A4-62 | `tests/Unit/Linalg/TestDenseTrans.cpp:1165` | `第 0 行` | 上下文未能解析出目标文件 |
| A4-63 | `tests/Unit/Linalg/TestDenseTrans.cpp:1165` | `第 1 行` | 上下文未能解析出目标文件 |
| A4-64 | `tests/Unit/Linalg/TestLinalgSeam.cpp:376` | `行 0` | 上下文未能解析出目标文件 |
| A4-65 | `tests/Unit/Linalg/TestLinalgSeam.cpp:376` | `行 1` | 上下文未能解析出目标文件 |
| A4-66 | `tests/Unit/Linalg/TestLinalgSeam.cpp:376` | `行 2` | 上下文未能解析出目标文件 |
| A4-67 | `tests/Unit/Linalg/TestLinalgSeam.cpp:376` | `行 3` | 上下文未能解析出目标文件 |
| A4-68 | `tests/Unit/Linalg/TestSolve.cpp:337` | `行 0` | 上下文未能解析出目标文件 |
| A4-69 | `tests/Unit/Linalg/TestSolve.cpp:341` | `行 1` | 上下文未能解析出目标文件 |
| A4-70 | `tests/Unit/Linalg/TestSolve.cpp:347` | `行 2` | 上下文未能解析出目标文件 |
| A4-71 | `tools/ruling_ref_check.py:12` | `第 11 行` | 上下文未能解析出目标文件 |
| A4-72 | `tools/ruling_ref_check.py:12` | `第 629 行` | 上下文未能解析出目标文件 |
| A4-73 | `txt/XF/03_数学与数值内核设计.md:94` | `行 4` | 上下文未能解析出目标文件 |
| A4-74 | `txt/XF/04_线性代数与稀疏求解设计.md:240` | `行 20` | 上下文未能解析出目标文件 |
| A4-75 | `txt/XF/04_线性代数与稀疏求解设计.md:483` | `行 7` | 上下文未能解析出目标文件 |
| A4-76 | `txt/XF/04_线性代数与稀疏求解设计.md:495` | `行 0` | 上下文未能解析出目标文件 |
| A4-77 | `txt/XF/04_线性代数与稀疏求解设计.md:496` | `行 1` | 上下文未能解析出目标文件 |
| A4-78 | `txt/XF/04_线性代数与稀疏求解设计.md:497` | `行 2` | 上下文未能解析出目标文件 |
| A4-79 | `txt/XF/04_线性代数与稀疏求解设计.md:498` | `行 3` | 上下文未能解析出目标文件 |
| A4-80 | `txt/XF/04_线性代数与稀疏求解设计.md:499` | `行 4` | 上下文未能解析出目标文件 |
| A4-81 | `txt/XF/04_线性代数与稀疏求解设计.md:501` | `行 9` | 上下文未能解析出目标文件 |
| A4-82 | `txt/XF/04_线性代数与稀疏求解设计.md:502` | `行10` | 上下文未能解析出目标文件 |

#### 表 B · 自始误引（写下时就指错 ⇒ 与历史无关，必订正）（936 处）

| # | 引用位置 | 引用的目标 | 被引行实际内容（前 60 字） | 文档断言 | 订正候选（实测行号） |
|---|---|---|---|---|---|
| B1 | `docs/BACKLOG/queue.json:63` | `src/Linalg/Ordering/Ordering.cpp:764` | } | 分隔集为空 ⇒ 整块退回 RCM | `818` |
| B2 | `docs/BACKLOG/queue.json:483` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | XF_LINALG_SHAPE | `153` |
| B3 | `docs/BACKLOG/queue.json:504` | `src/Linalg/Ordering/Ordering.cpp:1541` | // ⚠⚠ **更新对象必须是 N(pk)（距离 1），不是 `newset`（距离 2）** | if (extDeg != nullptr) { (void)0; } | `98` |
| B4 | `docs/BACKLOG/queue.json:530` | `docs/DEFECTS/evidence/dense_contract_research.md:6` | > **只读依据**：`include/XF/Linalg/{Sparse,Oper,Precond,Backend}.… | 失败不写出参 | `42` |
| B5 | `docs/BACKLOG/queue.json:685` | `include/XF/Linalg/Ordering.h:231` | * @param[in] order 排序句柄。 | opts 须与随后 `XfOrder_Create` 同口径 | `63` |
| B6 | `docs/BACKLOG/queue.json:802` | `include/XF/Linalg/Precond.h:66` | * 裁定 16「同层同错两码」）：L2 层同一类错误此前有 | XF_LINALG_PRECOND_APPLIC | `551` |
| B7 | `docs/BACKLOG/queue.json:802` | `include/XF/Core/Status.h:152` | * ──────────────────────────────────────────────────────────… | XF_LINALG_PRECOND_APPLIC | `156` |
| B8 | `docs/BACKLOG/queue.json:1050` | `src/Linalg/Solve/Solve.cpp:1350` | // ⚠ **判据**（D-10 裁定 132）：这是**调用方前提不满足**（把矩阵按对称 | XF_LINALG_SHAPE | `1266` |
| B9 | `docs/BACKLOG/queue.json:1139` | `src/Linalg/Solve/Solve.cpp:1265` | if (block == nullptr \|\| block->magic != kFactorMagic) { | XF_OOM | `1062` |
| B10 | `docs/BACKLOG/queue.json:1139` | `src/Linalg/Eigen/Eigen.cpp:1664` | } | XF_NOT_IMPLEMENTED | `2067` |
| B11 | `docs/BACKLOG/queue.json:1643` | `tests/Unit/Linalg/TestPrecond.cpp:419` | /// | 对称存储 + ILU0 ⇒ 构造成功 | `60` |
| B12 | `docs/BACKLOG/queue.json:1644` | `src/Linalg/Precond/Precond.cpp:2759` | /// ⚠ **粗化停止条件**（三者任一即停）：本层规模 ≤ coarseNums（粗到阈值即直解）、 | Create | `3432` |
| B13 | `docs/BACKLOG/queue.json:1699` | `tests/Unit/Linalg/TestPrecond.cpp:419` | /// | 对称存储 + ILU0 ⇒ 构造成功 | `60` |
| B14 | `docs/BACKLOG/queue.json:1700` | `include/XF/Linalg/Sparse.h:173` | * `XF_STALE_HANDLE` / `XF_LINALG_ILL_COND` / | XF_MAT_SYMMETRIC | `259` |
| B15 | `docs/BACKLOG/queue.json:1700` | `src/Linalg/Sparse/Csr.cpp:1436` | m->symmetry = desc->symmetry; | XF_MAT_SYMMETRIC | `842` |
| B16 | `docs/BACKLOG/queue.json:1700` | `src/Linalg/Sparse/Csr.cpp:532` | if (symmetry != nullptr) { | XF_MAT_SYMMETRIC | `842` |
| B17 | `docs/BACKLOG/queue.json:1700` | `src/Linalg/Precond/Precond.cpp:2164` | /// ⚠ **两遍构造**：第 ① 遍数条目、第 ② 遍填数值（重算同一组条目 ⇒ 逐位一致）。 | XF_MAT_SYMMETRIC | `3851` |
| B18 | `docs/BACKLOG/queue.json:1700` | `src/Linalg/Precond/Precond.cpp:2184` | for (int64_t i = 0; i < n; ++i) { | XfPrecondOpts | `836` |
| B19 | `docs/BACKLOG/queue.json:1700` | `src/Linalg/Precond/Precond.cpp:2157` | /// @param[out] robustRows 用「修正经典插值」的细点数（0 ⇒ 本层全是箱/轴或分片常数） | Refactor | `212` |
| B20 | `docs/BACKLOG/queue.json:1700` | `tests/Unit/Linalg/TestIter.cpp:1045` | struct FamilyCase { | Refactor | `1231` |
| B21 | `docs/BACKLOG/queue.json:1942` | `include/XF/Linalg/Precond.h:238` | /// 走 `Oper.h` 的 `XfMat_CheckSymmetry`）⇒ 与既有族门同源。 | @return | `353` |
| B22 | `docs/BACKLOG/queue.json:1943` | `src/Linalg/Precond/Precond.cpp:656` | ++ip; | ILU-SYM-GATE | `722` |
| B23 | `docs/BACKLOG/queue.json:1943` | `src/Linalg/Precond/Precond.cpp:685` | return XF_LINALG_PRECOND_APPLIC; ///< 无对角元 ⇒ 奇异 | 补进 `Create`/`EstimateMemory | `3819` |
| B24 | `docs/BACKLOG/queue.json:2042` | `src/Linalg/Ordering/Ordering.cpp:2225` | std::memcpy(colIdx, ncol, static_cast<size_t>(nnz) * sizeof(… | XF_PROPAGATE(XfCsr_PatternView(...)) | `346` |
| B25 | `docs/BACKLOG/queue.json:2066` | `include/XF/Field/DofReorder.h:343` | * `XfDofSubset_Remap` 显式造一个与本子集**同源**的映射，再交给 | @note | `123` |
| B26 | `docs/BACKLOG/queue.json:2092` | `include/XF/Core/Status.h:172` | * 字面写法，门禁就判成「声明落在注释内」。门禁会扫到**关于它自己的说明 | #ifndef | `45` |
| B27 | `docs/BACKLOG/queue.json:2092` | `tools/failmatrix.py:436` | "落地且 `Form/Contact.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED", | 首个含 `入口失败矩阵` 字面串的行 | `290` |
| B28 | `docs/BACKLOG/queue.json:2116` | `include/XF/Mesh/Sew.h:77` | * `STALE_HANDLE`）共 11 处改为**登记表全名**——逐个查 | #ifndef | `86` |
| B29 | `docs/BACKLOG/queue.json:2116` | `include/XF/Core/Status.h:165` | * 序号 1–4 为 B2 冻结内容。5–10 为 B12 网格工具链批次补入： | #ifndef | `45` |
| B30 | `docs/BACKLOG/queue.json:2117` | `include/XF/Core/Status.h:172` | * 字面写法，门禁就判成「声明落在注释内」。门禁会扫到**关于它自己的说明 | #ifndef | `45` |
| B31 | `docs/BACKLOG/queue.json:2195` | `include/XF/Elem/Eval.h:67` | * 进 `Core/Status.h` 的单元段（段内序号 4）⇒ 不触发 | XF_MAKE_STATUS(XF_SEG_ELEM, 4) | `92` |
| B32 | `docs/BACKLOG/queue.json:2242` | `src/Linalg/Eigen/Eigen.cpp:1787` | return w; | XF_NOT_IMPLEMENTED | `14` |
| B33 | `docs/BACKLOG/queue.json:2243` | `src/Linalg/Eigen/Eigen.cpp:1784` | } | XF_NOT_IMPLEMENTED | `14` |
| B34 | `docs/BACKLOG/queue.json:2266` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | #ifndef | `45` |
| B35 | `docs/BACKLOG/queue.json:2266` | `include/XF/Core/Status.h:165` | * 序号 1–4 为 B2 冻结内容。5–10 为 B12 网格工具链批次补入： | #ifndef | `45` |
| B36 | `docs/BACKLOG/queue.json:2313` | `tools/failmatrix.py:436` | "落地且 `Form/Contact.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED", | *首个**含 `入口失败矩阵` 字面串的行 | `290` |
| B37 | `docs/BACKLOG/queue.json:2402` | `include/XF/Solver/Convergence.h:154` | XF_ACT_USE_ARCLEN = 7, ///< 改用弧长法 | @warning | `206` |
| B38 | `docs/BACKLOG/queue.json:2402` | `include/XF/Linalg/Sparse.h:456` | * @param[in] opts 求解选项。 | 表头「出参 | `200` |
| B39 | `docs/BACKLOG/queue.json:2402` | `include/XF/Mesh/Topology.h:290` | */ | // TODO | `64` |
| B40 | `docs/BACKLOG/queue.json:2434` | `include/XF/Solver/Fluid.h:218` | * @note **顺序固定是确定性的前提**：面通量与归约都按体号升序做，线程数 | 09 篇 §7 | `247` |
| B41 | `docs/BACKLOG/queue.json:2468` | `include/XF/Solver/Spectral.h:124` | int32_t status; ///< XfStatus 值 | XF_LINALG_NO_CONVERGE | `38` |
| B42 | `docs/BACKLOG/queue.json:2468` | `include/XF/Linalg/Sparse.h:364` | int32_t iterativeMax; ///< 迭代法最大迭代数（直解法忽略） | XfMat_Solve | `511` |
| B43 | `docs/BACKLOG/queue.json:2468` | `include/XF/Core/Status.h:239` | * ──────────────────────────────────────────────────────────… | XF_IO_WRITE_FAILED | `241` |
| B44 | `docs/BACKLOG/queue.json:2671` | `docs/DEFECTS/D-10-dense-rulings.md:5` | > **裁定人**：项目负责人。**组员无权改判据**；本文件每一条都是负责人裁定。 | notes | `2993` |
| B45 | `docs/BACKLOG/queue.json:2921` | `include/XF/Solver/Coupled.h:128` | int32_t structSize; ///< **首字段，必须 == sizeof(XfCoupledConfig)… | ctx-confined | `43` |
| B46 | `docs/BACKLOG/queue.json:2922` | `include/XF/Solver/Fault.h:85` | * @note 本入口**不分配内存**：故障槽是定长内嵌的 ⇒ 诊断路径零分配。 | fault | `109` |
| B47 | `docs/BACKLOG/queue.json:2945` | `include/XF/Solver/Coupled.h:124` | } XfCosiCfg; | typedef int32_t (*XfBlockSolveFn)(void* … | `158` |
| B48 | `docs/BACKLOG/queue.json:2946` | `include/XF/Solver/Coupled.h:124` | } XfCosiCfg; | int32_t | `95` |
| B49 | `docs/BACKLOG/queue.json:4627` | `src/Linalg/Ordering/Ordering.cpp:1141` | const int32_t beg = seg[si]; | deep=1 | `168` |
| B50 | `docs/BACKLOG/queue.json:4651` | `src/Linalg/Ordering/Ordering.cpp:1141` | const int32_t beg = seg[si]; | deep=1 | `168` |
| B51 | `docs/DEFECTS/D-02-linalg-sparse-three-defects.md:126` | `src/Linalg/Ordering/Ordering.cpp:372` | --j; | BuildSymGraph | `611` |
| B52 | `docs/DEFECTS/D-02-linalg-sparse-three-defects.md:215` | `src/Linalg/Ordering/Ordering.cpp:955` | // ⇒ 取**起点自身**作分隔集：它在覆盖分量里是叶子 ⇒ 去掉它后剩余集 | OrderAmdLike | `107` |
| B53 | `docs/DEFECTS/D-02-linalg-sparse-three-defects.md:407` | `src/Linalg/Ordering/Ordering.cpp:764` | } | 分隔集为空 ⇒ 整块退回 RCM | `818` |
| B54 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:51` | `src/Linalg/Precond/Precond.cpp:1970` | } | EstimateMemory | `3819` |
| B55 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:208` | `src/Linalg/Solve/Solve.cpp:1265` | if (block == nullptr \|\| block->magic != kFactorMagic) { | kind==XF_ITER_PCG | `13` |
| B56 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:208` | `tests/Unit/Linalg/TestSolve.cpp:925` | std::vector<double> denseSym; | kind==XF_ITER_PCG | `944` |
| B57 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:222` | `src/Linalg/Solve/Solve.cpp:1342` | } | 实现返 `XF_BAD_PARAM`（`:1342-1345`） | `1299` |
| B58 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:307` | `src/Linalg/Solve/Solve.cpp:1239` | x[f->perm[k]] = y[k]; | XfMat_Solve | `6` |
| B59 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:327` | `src/Linalg/Solve/Solve.cpp:1238` | for (int64_t k = 0; k < n; ++k) { | status | `1288` |
| B60 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:595` | `src/Linalg/Precond/Precond.cpp:2184` | for (int64_t i = 0; i < n; ++i) { | Create | `77` |
| B61 | `docs/DEFECTS/D-10-dense-rulings.md:39` | `src/Linalg/Oper/Oper.cpp:281` | } | tol <= 0 | `276` |
| B62 | `docs/DEFECTS/D-10-dense-rulings.md:572` | `include/XF/Linalg/Precond.h:382` | * `XF_STALE_HANDLE`**；**长度/值型错配返回 `XF_LINALG_SHAPE`**；**ILU … | @return | `353` |
| B63 | `docs/DEFECTS/D-10-dense-rulings.md:685` | `src/Linalg/Eigen/Eigen.cpp:1784` | } | XF_NOT_IMPLEMENTED | `14` |
| B64 | `docs/DEFECTS/D-10-dense-rulings.md:687` | `include/XF/Linalg/Oper.h:73` | * rev9 **一致** ⇒ 全仓该码的**定义处只剩 `Status.h` 一处**。 | XF_LINALG_SHAPE | `61` |
| B65 | `docs/DEFECTS/D-10-dense-rulings.md:688` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | XF_LINALG_SHAPE | `153` |
| B66 | `docs/DEFECTS/D-10-dense-rulings.md:711` | `src/Linalg/Solve/Solve.cpp:920` |  | XF_INVALID_DATA | `939` |
| B67 | `docs/DEFECTS/D-10-dense-rulings.md:711` | `src/Linalg/Solve/Solve.cpp:1249` | /// ⚠ **只读因子**：本函数与它的调用者**不写因子任何字段** ⇒ 同一矩阵的因子 | XF_INVALID_DATA | `939` |
| B68 | `docs/DEFECTS/D-10-dense-rulings.md:724` | `src/Linalg/Eigen/Eigen.cpp:1787` | return w; | XF_NOT_IMPLEMENTED | `14` |
| B69 | `docs/DEFECTS/D-10-dense-rulings.md:733` | `include/XF/Mesh/Topology.h:76` | #include "XF/Mesh/Mesh.h" | #ifndef | `70` |
| B70 | `docs/DEFECTS/D-10-dense-rulings.md:753` | `include/XF/Linalg/Oper.h:73` | * rev9 **一致** ⇒ 全仓该码的**定义处只剩 `Status.h` 一处**。 | XF_LINALG_SHAPE | `61` |
| B71 | `docs/DEFECTS/D-10-dense-rulings.md:757` | `include/XF/Mesh/Repair.h:161` | * 返回 XF_MESH_NOT_SEWN。 | @warning | `135` |
| B72 | `docs/DEFECTS/D-10-dense-rulings.md:758` | `include/XF/Field/DofReorder.h:343` | * `XfDofSubset_Remap` 显式造一个与本子集**同源**的映射，再交给 | @note | `123` |
| B73 | `docs/DEFECTS/D-10-dense-rulings.md:817` | `src/Linalg/Precond/Precond.cpp:2759` | /// ⚠ **粗化停止条件**（三者任一即停）：本层规模 ≤ coarseNums（粗到阈值即直解）、 | Create | `77` |
| B74 | `docs/DEFECTS/D-10-dense-rulings.md:824` | `tests/Unit/Linalg/TestPrecond.cpp:425` | /// （拒绝 + 出参不改写）——**判据是迁移，不是删除，也不是翻断言**。 | TestPrecondAmg | `629` |
| B75 | `docs/DEFECTS/D-10-dense-rulings.md:850` | `src/Linalg/Eigen/Eigen.cpp:996` | /// @return XF_OK | 归一（标准问题：欧氏 2-范数） | `705` |
| B76 | `docs/DEFECTS/D-10-dense-rulings.md:854` | `src/Linalg/Eigen/Eigen.cpp:1784` | } | XF_NOT_IMPLEMENTED | `14` |
| B77 | `docs/DEFECTS/D-10-dense-rulings.md:1073` | `include/XF/Solver/Fluid.h:218` | * @note **顺序固定是确定性的前提**：面通量与归约都按体号升序做，线程数 | XfConvergeFault | `310` |
| B78 | `docs/DEFECTS/D-10-dense-rulings.md:1131` | `include/XF/Solver/Spectral.h:124` | int32_t status; ///< XfStatus 值 | @return | `138` |
| B79 | `docs/DEFECTS/D-10-dense-rulings.md:1172` | `include/XF/Solver/Fatigue.h:165` | * @note **必须内部拷贝**：曲线数据来自宿主（可能是模型文件解析出的临时缓冲）， | @return | `150` |
| B80 | `docs/DEFECTS/D-10-dense-rulings.md:1175` | `include/XF/Solver/Convergence.h:157` | XF_ACT_REVIEW_MESH = 10, ///< 检查网格（畸变/加密热点） | XfConvergeFault | `12` |
| B81 | `docs/DEFECTS/D-10-dense-rulings.md:1184` | `src/Math/Tensor/Tensor.cpp:225` | return XF_MATH_NO_CONVERGE; | XfEigen_Symmetric3 | `31` |
| B82 | `docs/DEFECTS/D-10-dense-rulings.md:1185` | `src/Math/Quadrature/Quadrature.cpp:432` | return XF_MATH_NO_CONVERGE; // 触顶：合法数值结果，不写出参 | XfQuad_SimpsonAdaptive | `33` |
| B83 | `docs/DEFECTS/D-10-dense-rulings.md:1188` | `include/XF/Solver/Transient.h:117` | double strainEn; ///< 应变能（SI J） | 数值失败不走状态码 | `147` |
| B84 | `docs/DEFECTS/D-10-dense-rulings.md:1235` | `include/XF/Solver/Analysis.h:100` | /// 分析步规格（**版本化结构体**） | fault | `30` |
| B85 | `docs/DEFECTS/D-10-dense-rulings.md:1267` | `include/XF/Core/Status.h:239` | * ──────────────────────────────────────────────────────────… | XF_OOM | `104` |
| B86 | `docs/DEFECTS/D-10-dense-rulings.md:1273` | `include/XF/Solver/Spectral.h:124` | int32_t status; ///< XfStatus 值 | XfSpectral_Solve | `240` |
| B87 | `docs/DEFECTS/D-10-dense-rulings.md:1277` | `include/XF/Linalg/Sparse.h:364` | int32_t iterativeMax; ///< 迭代法最大迭代数（直解法忽略） | XF_LINALG_NO_CONVERGE | `514` |
| B88 | `docs/DEFECTS/D-10-dense-rulings.md:1476` | `src/Linalg/Eigen/Eigen.cpp:1704` | // ── 收尾（**与单向量路径同一套**）── | self->opts = *opts; | `2106` |
| B89 | `docs/DEFECTS/D-10-dense-rulings.md:1535` | `include/XF/Solver/Coupled.h:171` | * @brief 填充共仿真默认值。[STABLE] | 放错了会得到 | `201` |
| B90 | `docs/DEFECTS/D-10-dense-rulings.md:1546` | `include/XF/Runtime/Domain.h:172` | const XfHaloCommVtable* comm, XfHaloPackFn pack); | @param[out] total | `178` |
| B91 | `docs/DEFECTS/D-10-dense-rulings.md:1548` | `include/XF/Solver/Fatigue.h:137` | int32_t criticalFound; ///< 1 = 找到控制平面/热点 | *必须内部拷贝** | `165` |
| B92 | `docs/DEFECTS/D-10-dense-rulings.md:1549` | `src/Core/Service/Field.cpp:93` | /// ⚠ 句柄的**低位是世代号、中位是槽位** ⇒ 直接取低位会拿到同一槽位的 | 不同世代挤在一起 | `94` |
| B93 | `docs/DEFECTS/D-10-dense-rulings.md:1555` | `txt/XF/14_疲劳与寿命设计.md:620` | **XF 的裁定**：残余应力与软化**都是"用户选数据卡 + 输出残余应力"**， | txt/XF/14:616 | `616` |
| B94 | `docs/DEFECTS/D-10-dense-rulings.md:1570` | `include/XF/Solver/Optimization.h:155` | * @note 设计变量的更新由上层提供映射（元素 → 密度/截面）；本函数只做 | 优化上下文 ctx-confined | `34` |
| B95 | `docs/DEFECTS/D-10-dense-rulings.md:1575` | `include/XF/Solver/Coupled.h:174` | * @note 默认 XF 为**从**（外部主控决定步长）：这是共仿真的常见拓扑，因为 | XfOverset_Create(XfArena*, …) | `40` |
| B96 | `docs/DEFECTS/D-10-dense-rulings.md:1578` | `include/XF/Solver/Fault.h:56` | #include "XF/Core/Status.h" | 层内上下文的首字段 | `63` |
| B97 | `docs/DEFECTS/D-10-dense-rulings.md:1588` | `include/XF/Material/MaterialModel.h:142` | int32_t count; ///< data 元素数 | XfMatlCtx | `29` |
| B98 | `docs/DEFECTS/D-10-dense-rulings.md:1590` | `include/XF/Core/Entity.h:9` | *-----------------------------------------------------------… | 实体句柄一律不透明 | `111` |
| B99 | `docs/DEFECTS/D-10-dense-rulings.md:1594` | `include/XF/Solver/Coupled.h:124` | } XfCosiCfg; | int32_t | `95` |
| B100 | `docs/DEFECTS/D-10-dense-rulings.md:1614` | `include/XF/Solver/Convergence.h:154` | XF_ACT_USE_ARCLEN = 7, ///< 改用弧长法 | NOT_IMPLEMENTED` 是正常的 | `57` |
| B101 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Linalg/Precond.h:466` |  | 失败状态码 | `147` |
| B102 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Solver/Fault.h:126` | * @see XfSolver_ReportVerdict() | 失败状态码 | `47` |
| B103 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Solver/Fatigue.h:217` | * @note 角度扫描用**固定步长**（默认 36 步）而不是自适应细分：自适应会让 | 失败状态码 | `268` |
| B104 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Linalg/Sparse.h:456` | * @param[in] opts 求解选项。 | 失败状态码 | `504` |
| B105 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Mesh/Sew.h:282` | * @note 清单被 `opts->maxBreakNums` 截断时，`XfSewReport.breakTrunc… | 失败状态码 | `296` |
| B106 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Mesh/Topology.h:290` | */ | 失败状态码 | `297` |
| B107 | `docs/DEFECTS/D-10-dense-rulings.md:1617` | `include/XF/Field/DofReorder.h:418` | * @see XfField_AskSpec() | 失败状态码 | `425` |
| B108 | `docs/DEFECTS/D-10-dense-rulings.md:1658` | `include/XF/Solver/Coupled.h:128` | int32_t structSize; ///< **首字段，必须 == sizeof(XfCoupledConfig)… | ctx-confined | `43` |
| B109 | `docs/DEFECTS/D-10-dense-rulings.md:1659` | `include/XF/Solver/Fault.h:85` | * @note 本入口**不分配内存**：故障槽是定长内嵌的 ⇒ 诊断路径零分配。 | *首字段必须是 `XfFaultCtx`** | `135` |
| B110 | `docs/DEFECTS/D-10-dense-rulings.md:2377` | `tests/Unit/Solver/TestAnalysis.cpp:681` | XF_ASSERT_OK(XfSolver_AskCtx(&ana, &ctx)); | asserts=306 failed=3 | `621` |
| B111 | `docs/DEFECTS/D-10-dense-rulings.md:2740` | `docs/DEFECTS/D-10-dense-rulings.md:2716` | - ⇒ **来源在宿主那边**（材料曲线库是**宿主的资产**）⇒ ⇒ **内核不得自造**（自造 = 造一个假曲线名 … | HEAD 版已含 3 处 U+FFFD | `2740` |
| B112 | `docs/DEFECTS/D-10-dense-rulings.md:2801` | `include/XF/Linalg/Eigen.h:191` | #define XF_EIGEN_WHICH_LARGE 'L' ///< 取 **L** 端（最大特征值侧，如屈曲） | tol=1e-10 | `231` |
| B113 | `docs/DEFECTS/D-10-dense-rulings.md:2801` | `include/XF/Linalg/Eigen.h:206` | int32_t howMany; ///< 需要特征对个数（对称 = 最小阶数；非对称 = 每侧） | residRel | `231` |
| B114 | `docs/DEFECTS/D-10-dense-rulings.md:2809` | `src/Linalg/Solve/Solve.cpp:1191` | } | XfMat_Solve | `6` |
| B115 | `docs/DEFECTS/D-10-dense-rulings.md:2896` | `src/Linalg/Solve/Solve.cpp:636` | } | TriSolve | `1198` |
| B116 | `docs/DEFECTS/D-10-dense-rulings.md:2900` | `src/Linalg/Solve/Solve.cpp:1192` |  | TriSolve | `1198` |
| B117 | `docs/DEFECTS/D-10-dense-rulings.md:2900` | `src/Linalg/Precond/Precond.cpp:628` | /// 模式取 A 的严格下三角模式（IC(0)：不引入任何填充）；求和项只取 | p->diag[k] | `661` |
| B118 | `docs/DEFECTS/D-10-dense-rulings.md:2900` | `src/Linalg/Dense/DenseFactor.cpp:396` | for (int64_t i = 0; i < n; ++i) { // 前代：L·z = b（L 对角为 1） | XfDense_LdltSolve | `38` |
| B119 | `docs/DEFECTS/D-10-dense-rulings.md:2901` | `src/Linalg/Precond/Precond.cpp:2359` | const int64_t rb = next->rowPtr[a]; | DenseCholesky | `2892` |
| B120 | `docs/DEFECTS/D-10-dense-rulings.md:2991` | `src/Linalg/Ordering/Ordering.cpp:1141` | const int32_t beg = seg[si]; | deep=1 | `168` |
| … | *（余 816 处，见 §8 复核命令全量导出）* | | | | |

#### 表 C · 活指针漂移（写出时对、现已漂移 ⇒ 结论仍成立、定位器失效）（428 处）

| # | 引用位置 | 引用的目标 | 被引行实际内容（前 60 字） | 文档断言 | 订正候选（实测行号） |
|---|---|---|---|---|---|
| C1 | `docs/BACKLOG/queue.json:2167` | `include/XF/Elem/Eval.h:91` | #ifndef XF_ELEM_GEOM_MISMATCH | XfStatus | `212` |
| C2 | `docs/BACKLOG/queue.json:2195` | `include/XF/Core/Status.h:135` | #define XF_MESH_DEGENERATE XF_MAKE_STATUS(XF_SEG_MESH, 3) //… | XF_MAKE_STATUS(XF_SEG_ELEM, 4) | `144` |
| C3 | `docs/BACKLOG/queue.json:4706` | `src/Linalg/Solve/Solve.cpp:1189` | *outFactor = f; | XfCsr_LdltCheckPositive(XfMat mat, int32… | `1574` |
| C4 | `docs/DEFECTS/D-01-linalg-sparse-crash.md:65` | `src/Core/Service/Mem.cpp:335` | return nullptr; | memset(*out, 0, size) | `377` |
| C5 | `docs/DEFECTS/D-10-dense-rulings.md:647` | `src/Linalg/Sparse/Csr.cpp:1061` | return XF_OVERFLOW; | XfVec_DotRaw | `1041` |
| C6 | `docs/DEFECTS/D-10-dense-rulings.md:1571` | `include/XF/Core/Entity.h:111` | /// ⚠ **勿与 `Solver/LayerCtx.h` 的 `XfSolverCtx` 混用**：那是**层内上下… | typedef XfHandle XfSolver; | `114` |
| C7 | `docs/DEFECTS/D-10-dense-rulings.md:3428` | `include/XF/Solver/Analysis.h:277` | * XfAnalysis_AskStep XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_… | XF_MESH_NOT_FOUND | `211` |
| C8 | `docs/DEFECTS/adr_draft_d04_d06.md:82` | `include/XF/Linalg/Precond.h:276` | int32_t structSize; ///< **首字段，必须 == sizeof(XfAmgConfig)**（属… | version | `324` |
| C9 | `docs/DEFECTS/adr_draft_d04_d06.md:107` | `include/XF/Core/Status.h:152` | * ──────────────────────────────────────────────────────────… | 段内码对账 | `156` |
| C10 | `docs/DEFECTS/adr_draft_d04_d06.md:230` | `include/XF/Linalg/Precond.h:66` | * 裁定 16「同层同错两码」）：L2 层同一类错误此前有 | XF_LINALG_PRECOND_APPLIC | `142` |
| C11 | `docs/DEFECTS/adr_draft_d04_d06.md:230` | `include/XF/Core/Status.h:152` | * ──────────────────────────────────────────────────────────… | XF_LINALG_PRECOND_APPLIC | `156` |
| C12 | `docs/DEFECTS/adr_draft_d04_d06.md:438` | `include/XF/Linalg/Precond.h:66` | * 裁定 16「同层同错两码」）：L2 层同一类错误此前有 | XF_LINALG_PRECOND_APPLIC | `142` |
| C13 | `docs/DEFECTS/adr_draft_d04_d06.md:438` | `include/XF/Core/Status.h:152` | * ──────────────────────────────────────────────────────────… | XF_LINALG_PRECOND_APPLIC | `156` |
| C14 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:25` | `tools/abi.py:105` | # 变更: | old == cur | `683` |
| C15 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:37` | `tools/abi.py:34` | # 只对**成员行内注释**成立，而它**本来就该**计入（它就是契约文本）。 | FIELD_RE | `44` |
| C16 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:37` | `tools/abi.py:68` | # **【rev3】`FL` 维数口径：从「只记符号」升级为「记符号 + 解析出的整数值」**： | FIELD_RE | `44` |
| C17 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:232` | `tools/abi.py:105` | # 变更: | old == cur | `683` |
| C18 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:275` | `docs/BACKLOG/queue.json:5364` | "priority": 4, | 改 ⇒ `FL` 的**字段类型**也不再被冻结 ⇒ **放松**了字段布局的检… | `5379` |
| C19 | `docs/DEFECTS/evidence/callback_fault_outlet.md:50` | `include/XF/Solver/Coupled.h:128` | int32_t structSize; ///< **首字段，必须 == sizeof(XfCoupledConfig)… | typedef int32_t (*XfBlockSolveFn)(void* … | `158` |
| C20 | `docs/DEFECTS/evidence/callback_fault_outlet.md:117` | `src/Solver/Fault/Fault.cpp:107` | if (fault->code == XF_CONV_F_NONE) { | ReportVerdict | `76` |
| C21 | `docs/DEFECTS/evidence/convergence_pure_impl.md:182` | `include/XF/Solver/Convergence.h:70` | * ② **G11（NONE 的出参语义）**：`XfSolver_NextAction` 在 `code == XF_… | XF_CONV_F_NONE = 0 | `118` |
| C22 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:4` | `docs/BACKLOG/queue.json:3013` | "include/XF/Solver/Convergence.h", | CONVERGENCE-RULE-GAPS | `2869` |
| C23 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:100` | `src/Solver/Convergence/Convergence.cpp:308` | // 规则 16（rev2 新增 · 弧长参数族 · **不得**给 USE_ARCLEN） | RuleKind::kChurnRate | `270` |
| C24 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:130` | `src/Solver/Convergence/Convergence.cpp:298` | XF_ACT_REDUCE_TOLERANCE, | 共享单元 | `294` |
| C25 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:57` | `src/Core/Service/Status.cpp:170` | // ── 逐码登记（见文件头：严禁按段推断） ──────────────────────────────── | ILL_COND | `183` |
| C26 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:70` | `src/Linalg/LinalgInternal.h:142` | /// 对称感知 SpMV 内核（**展开逻辑只在 Csr.cpp 一处**；`symMode` 透传） | XfVec_AxpyRaw/ScalRaw/DotRaw | `6` |
| C27 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:71` | `include/XF/Linalg/Oper.h:319` | * 报错——装配顺序里本入口可以先于 `XfMat_SetRowOwner` 调用。 | XfVec_Dot | `417` |
| C28 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:71` | `include/XF/Linalg/Oper.h:215` | * （别名返回 `XF_BAD_PARAM`，rev4 补写）。 | CheckSymmetry | `539` |
| C29 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:71` | `include/XF/Linalg/Oper.h:294` | * @retval XF_BAD_PARAM 归属数组含越界域号，或 `domainNums` 与建模式时声明不符 | alpha == 0 | `369` |
| C30 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:109` | `include/XF/Core/Status.h:100` | * 通用状态码（Core 段，段内序号自 1 起单调递增） | uplo | `103` |
| C31 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:110` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | m < n | `153` |
| C32 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:111` | `include/XF/Core/Status.h:123` | /* ─────────────────────────────────────────────────────────… | XF_LINALG_SINGULAR | `126` |
| C33 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:112` | `include/XF/Core/Status.h:105` | #define XF_STALE_HANDLE XF_MAKE_STATUS(XF_SEG_CORE, 3) ///< … | XF_OVERFLOW | `108` |
| C34 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:113` | `include/XF/Core/Status.h:101` | * ──────────────────────────────────────────────────────────… | XF_OOM | `104` |
| C35 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:116` | `src/Core/Service/Status.cpp:170` | // ── 逐码登记（见文件头：严禁按段推断） ──────────────────────────────── | XF_LINALG_ILL_COND | `183` |
| C36 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:133` | `include/XF/Linalg/Sparse.h:312` | * **只含下三角/对角**部分，长度 = `colIdxNums`）。 | 求解失败绝不清零解向量 | `440` |
| C37 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:172` | `include/XF/Linalg/Oper.h:319` | * 报错——装配顺序里本入口可以先于 `XfMat_SetRowOwner` 调用。 | XfVec_Dot | `417` |
| C38 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:173` | `include/XF/Linalg/Oper.h:215` | * （别名返回 `XF_BAD_PARAM`，rev4 补写）。 | XfMat_CheckSymmetry | `539` |
| C39 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:174` | `include/XF/Linalg/Oper.h:294` | * @retval XF_BAD_PARAM 归属数组含越界域号，或 `domainNums` 与建模式时声明不符 | alpha == 0` 是合法输入 | `369` |
| C40 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:220` | `tests/Unit/Linalg/TestSolve.cpp:425` | void CaseSpdReconcile() | cond < 1e3 | `438` |
| C41 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:310` | `include/XF/Linalg/Oper.h:294` | * @retval XF_BAD_PARAM 归属数组含越界域号，或 `domainNums` 与建模式时声明不符 | alpha == 0 | `369` |
| C42 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:400` | `src/Linalg/LinalgInternal.h:142` | /// 对称感知 SpMV 内核（**展开逻辑只在 Csr.cpp 一处**；`symMode` 透传） | XfVec_* | `6` |
| C43 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:423` | `tests/Unit/Linalg/TestSolve.cpp:58` | #include "Assert.h" | extern "C" | `68` |
| C44 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:550` | `src/Linalg/Oper/Oper.cpp:281` | } | tol <= 0 | `276` |
| C45 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:551` | `include/XF/Linalg/Oper.h:204` | * @param[out] yBlock 输出向量场数组（长度 ≥ `blockNums`）。 | XfDense_CheckSymmetry | `61` |
| C46 | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:553` | `tests/Unit/Linalg/TestSolve.cpp:58` | #include "Assert.h" | extern "C" | `68` |
| C47 | `docs/DEFECTS/evidence/dense_contract_research.md:5` | `docs/BACKLOG/queue.json:250` | { | docs/DEFECTS/evidence/ | `139` |
| C48 | `docs/DEFECTS/evidence/dense_contract_research.md:19` | `include/XF/Core/Status.h:123` | /* ─────────────────────────────────────────────────────────… | XF_LINALG_ILL_COND | `128` |
| C49 | `docs/DEFECTS/evidence/dense_contract_research.md:35` | `include/XF/Linalg/Sparse.h:239` | * `XfCsr_LdltApplyRaw`）——那不是公共面入口。 | XfMat_Factorize | `516` |
| C50 | `docs/DEFECTS/evidence/dense_contract_research.md:35` | `include/XF/Linalg/Sparse.h:270` | XF_ITER_BICGSTAB = 4, ///< 预条件双共轭稳定法（流固弱耦合常用） | XfMat_Solve | `511` |
| C51 | `docs/DEFECTS/evidence/dense_contract_research.md:44` | `include/XF/Linalg/Sparse.h:126` | * 必须同码（D-06 裁定 4「以冻结头为准」+ D-08 裁定 16 | == sizeof(X) | `458` |
| C52 | `docs/DEFECTS/evidence/dense_contract_research.md:44` | `include/XF/Linalg/Precond.h:87` | * `XF_BAD_PARAM`（理由写的是「头文件冻结，只列 | == sizeof(X) | `394` |
| C53 | `docs/DEFECTS/evidence/dense_contract_research.md:64` | `include/XF/Linalg/Oper.h:88` | #ifndef XF_LINALG_OPER_H | XF_OVERFLOW | `352` |
| C54 | `docs/DEFECTS/evidence/dense_contract_research.md:105` | `include/XF/Linalg/Oper.h:101` | /* ── L2 段状态码 `XF_LINALG_SHAPE`（序号 4，永不复用）──────────────────… | XfMat_SpMV | `402` |
| C55 | `docs/DEFECTS/evidence/dense_contract_research.md:105` | `include/XF/Linalg/Oper.h:172` | */ | XfMat_SpMV | `402` |
| C56 | `docs/DEFECTS/evidence/dense_contract_research.md:105` | `include/XF/Linalg/Backend.h:73` | * `NOT_IMPLEMENTED` …）⇒ 读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；… | XfBackendKind | `35` |
| C57 | `docs/DEFECTS/evidence/dense_contract_research.md:123` | `include/XF/Linalg/Oper.h:101` | /* ── L2 段状态码 `XF_LINALG_SHAPE`（序号 4，永不复用）──────────────────… | XfMat_SpMV(mat, x, y, alpha, beta) | `130` |
| C58 | `docs/DEFECTS/evidence/dense_contract_research.md:144` | `include/XF/Linalg/Sparse.h:109` | * ④ **连带订正 @warning**：本层**无后端注册表** ⇒ 超限**不降级** | Symv | `259` |
| C59 | `docs/DEFECTS/evidence/dense_contract_research.md:144` | `include/XF/Linalg/Oper.h:94` | #include "XF/Math/Value.h" // XfScalar（L1 标量别名；公共签名禁裸 double… | 对称正定（结构刚度）——直解只存下三角，内存/时间近半 | `150` |
| C60 | `docs/DEFECTS/evidence/dense_contract_research.md:160` | `include/XF/Linalg/Oper.h:129` | * @param[out] y 输出/累加向量场（`beta == 0` 时覆写，否则累加）。 | @warning | `280` |
| C61 | `docs/DEFECTS/evidence/dense_contract_research.md:180` | `include/XF/Core/Status.h:123` | /* ─────────────────────────────────────────────────────────… | XF_LINALG_SINGULAR | `126` |
| C62 | `docs/DEFECTS/evidence/dense_contract_research.md:184` | `include/XF/Linalg/Sparse.h:266` | XF_DIRECT_LU = 0, ///< 多frontal 直接法（超节点 LU）——大规模稀疏主力 | 内存超限返回 XF_OOM（**不静默降级**） | `506` |
| C63 | `docs/DEFECTS/evidence/dense_contract_research.md:185` | `include/XF/Linalg/Sparse.h:251` | #endif | 求解失败绝不清零解向量 | `440` |
| C64 | `docs/DEFECTS/evidence/dense_contract_research.md:196` | `include/XF/Linalg/Oper.h:211` | * @note **每列仍是独立 SpMV**，列间不共享累加器：AMG 粗层求解要把多右端摊到 | XfMat_CheckSymmetry | `539` |
| C65 | `docs/DEFECTS/evidence/dense_contract_research.md:196` | `include/XF/Linalg/Sparse.h:245` | #include "XF/Core/Handle.h" | XfMat_CheckSymmetry | `31` |
| C66 | `docs/DEFECTS/evidence/dense_contract_research.md:225` | `include/XF/Linalg/Oper.h:172` | */ | XfMat_SpMVTranspose | `410` |
| C67 | `docs/DEFECTS/evidence/dense_contract_research.md:226` | `include/XF/Linalg/Precond.h:205` | #include "XF/Core/Mem.h" | XfPrecond_Apply | `553` |
| C68 | `docs/DEFECTS/evidence/dense_contract_research.md:239` | `include/XF/Linalg/Oper.h:211` | * @note **每列仍是独立 SpMV**，列间不共享累加器：AMG 粗层求解要把多右端摊到 | XfMat_CheckSymmetry | `539` |
| C69 | `docs/DEFECTS/evidence/dense_contract_research.md:240` | `include/XF/Linalg/Oper.h:176` | * @brief 多右端块乘 Y ← A·X（逐列独立，Y 的列序与 X 的列序一一对应）。[STABLE] | XfMat_CheckSymmetry | `539` |
| C70 | `docs/DEFECTS/evidence/dense_contract_research.md:258` | `include/XF/Linalg/Oper.h:290` | * @param[in] domainNums 域数（须与建模式时声明的 `XfMatDesc.domainNums` … | alpha == 0 | `369` |
| C71 | `docs/DEFECTS/evidence/dense_contract_research.md:264` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | 矩阵形状/行归属不满足调用方前提 | `153` |
| C72 | `docs/DEFECTS/evidence/dense_contract_research.md:266` | `include/XF/Linalg/Oper.h:337` | * `XfMat_RowOwner` 逐行判定，而不是改写归属数组。 | 它允许写出已算出的部分结果，因为溢出后部分结果比原值更有诊断价值 | `352` |
| C73 | `docs/DEFECTS/evidence/dense_contract_research.md:274` | `include/XF/Linalg/Oper.h:89` | #define XF_LINALG_OPER_H | XF_LINALG_SHAPE | `61` |
| C74 | `docs/DEFECTS/evidence/dense_contract_research.md:291` | `tools/plancheck.py:150` | """P005/P006：「导出」清单与实际声明双向一致（幽灵 API 的静态前置检查） | \b(Xf[A-Za-z0-9_]+)\b | `164` |
| C75 | `docs/DEFECTS/evidence/dense_contract_research.md:320` | `include/XF/Linalg/Precond.h:181` | * 落在 `Linalg/PrecondRaw.h`（ITER-VTABLE2 新头）⇒ | XfPrecond_Create(arena, ..., pre) | `423` |
| C76 | `docs/DEFECTS/evidence/dense_contract_research.md:335` | `include/XF/Linalg/Sparse.h:285` | const int32_t* rowOwner; ///< 行→域归属（可空；长度 == rowNums，值 ∈ [0,… | XfMat_Destroy | `41` |
| C77 | `docs/DEFECTS/evidence/dense_contract_research.md:351` | `include/XF/Linalg/Oper.h:315` | * @param[out] domain 出参归属域号（0 .. domainNums-1）。 | XfVec_Dot | `417` |
| C78 | `docs/DEFECTS/evidence/dense_contract_research.md:556` | `include/XF/Core/Status.h:123` | /* ─────────────────────────────────────────────────────────… | ），也不是 `ILL_COND`（ | `128` |
| C79 | `docs/DEFECTS/evidence/dense_contract_research.md:557` | `include/XF/Linalg/Sparse.h:285` | const int32_t* rowOwner; ///< 行→域归属（可空；长度 == rowNums，值 ∈ [0,… | XfMat_Destroy | `499` |
| C80 | `docs/DEFECTS/evidence/dense_contract_research.md:557` | `include/XF/Linalg/Precond.h:32` | * 决策表靠因子字节判断直解是否可行），故 `XfPrecond_EstimateMemory` 给出 | 不提供单独析构 | `35` |
| C81 | `docs/DEFECTS/evidence/dense_contract_research.md:558` | `include/XF/Linalg/Oper.h:211` | * @note **每列仍是独立 SpMV**，列间不共享累加器：AMG 粗层求解要把多右端摊到 | XF_LINALG_ILL_COND | `61` |
| C82 | `docs/DEFECTS/evidence/dense_contract_research.md:558` | `include/XF/Linalg/Oper.h:200` | * @brief 分块 SpMV：Y ← α·A·X + β·Y（供 AMG 与显式推进的并行路径）。[STABLE] | ILL_COND | `61` |
| C83 | `docs/DEFECTS/evidence/dense_contract_research.md:558` | `include/XF/Linalg/Sparse.h:245` | #include "XF/Core/Handle.h" | XfMat_Solve | `511` |
| C84 | `docs/DEFECTS/evidence/dense_contract_research.md:558` | `include/XF/Core/Status.h:125` | * ──────────────────────────────────────────────────────────… | ILL_COND | `128` |
| C85 | `docs/DEFECTS/evidence/dense_contract_research.md:558` | `include/XF/Linalg/Oper.h:195` | */ | XF_LINALG_ILL_COND | `61` |
| C86 | `docs/DEFECTS/evidence/dense_contract_research.md:558` | `include/XF/Linalg/Sparse.h:239` | * `XfCsr_LdltApplyRaw`）——那不是公共面入口。 | XF_LINALG_ILL_COND | `534` |
| C87 | `docs/DEFECTS/evidence/dense_contract_research.md:559` | `include/XF/Linalg/Oper.h:315` | * @param[out] domain 出参归属域号（0 .. domainNums-1）。 | XfDense_Dot | `417` |
| C88 | `docs/DEFECTS/evidence/dense_contract_research.md:560` | `include/XF/Linalg/Oper.h:311` | /** | 本层**不复用** L4 的 `XfField_Norm`…范数类需求由 L4 … | `391` |
| C89 | `docs/DEFECTS/evidence/dense_contract_research.md:564` | `include/XF/Math/Value.h:49` | typedef double XfScalar; | 全内核内部恒为双精度 | `48` |
| C90 | `docs/DEFECTS/evidence/dense_contract_research.md:565` | `include/XF/Linalg/Precond.h:66` | * 裁定 16「同层同错两码」）：L2 层同一类错误此前有 | PRECOND_APPLIC | `142` |
| C91 | `docs/DEFECTS/evidence/dense_contract_research.md:565` | `include/XF/Linalg/Backend.h:70` | * 本条把两层拉齐：**矩阵块一字未动**，只改散文。 | NO_BACKEND | `35` |
| C92 | `docs/DEFECTS/evidence/dense_contract_research.md:565` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | BACKEND_CAP | `158` |
| C93 | `docs/DEFECTS/evidence/dense_contract_research.md:565` | `include/XF/Core/Status.h:145` |  | 条件编译守卫 | `43` |
| C94 | `docs/DEFECTS/evidence/dense_contract_research.md:596` | `include/XF/Linalg/Oper.h:172` | */ | XfMat_SpMVTranspose | `410` |
| C95 | `docs/DEFECTS/evidence/dense_contract_research.md:596` | `include/XF/Linalg/Backend.h:216` | const char* provider; ///< 提供方标识（"builtin" 或插件名） | 同名拒绝覆盖 | `243` |
| C96 | `docs/DEFECTS/evidence/dense_contract_research.md:598` | `include/XF/Linalg/Sparse.h:126` | * 必须同码（D-06 裁定 4「以冻结头为准」+ D-08 裁定 16 | == sizeof(X) | `458` |
| C97 | `docs/DEFECTS/evidence/dense_contract_research.md:598` | `include/XF/Linalg/Precond.h:87` | * `XF_BAD_PARAM`（理由写的是「头文件冻结，只列 | == sizeof(X) | `394` |
| C98 | `docs/DEFECTS/evidence/dense_contract_research.md:601` | `include/XF/Linalg/Sparse.h:246` | #include "XF/Core/Mem.h" | XfIter_Solve | `479` |
| C99 | `docs/DEFECTS/evidence/dense_contract_research.md:613` | `include/XF/Linalg/Oper.h:200` | * @brief 分块 SpMV：Y ← α·A·X + β·Y（供 AMG 与显式推进的并行路径）。[STABLE] | XF_LINALG_ILL_COND | `61` |
| C100 | `docs/DEFECTS/evidence/dense_contract_research.md:613` | `include/XF/Linalg/Sparse.h:245` | #include "XF/Core/Handle.h" | XF_LINALG_ILL_COND | `173` |
| C101 | `docs/DEFECTS/evidence/dense_impl_design.md:890` | `include/XF/Linalg/Oper.h:287` | * @brief 设置行→域归属（装配的**并行纪律底座**）。[STABLE] | XfVec_Dot | `417` |
| C102 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:67` | `src/CMakeLists.txt:101` | Linalg/Dense/DenseBlas.cpp | xf_linalg | `157` |
| C103 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:74` | `docs/BACKLOG/queue.json:1459` | "priority": 2, | DENSE-TRANS | `1390` |
| C104 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:74` | `src/CMakeLists.txt:101` | Linalg/Dense/DenseBlas.cpp | DENSE-TRANS | `121` |
| C105 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:87` | `docs/BACKLOG/queue.json:1597` | "tests/Unit/Linalg/TestDenseWhitebox.cpp" | DENSE-CASES-WB | `1590` |
| C106 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:87` | `tests/CMakeLists.txt:308` | # 判据核心：数值失败**也返 XF_OK**（判定 + 结构化故障写 ctx 故障槽）· **MATH | unit_linalg_dense_whitebox | `446` |
| C107 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:112` | `tests/CMakeLists.txt:308` | # 判据核心：数值失败**也返 XF_OK**（判定 + 结构化故障写 ctx 故障槽）· **MATH | unit_linalg_dense_whitebox | `446` |
| C108 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:119` | `tests/CMakeLists.txt:387` | # DCW-03 残差 **2.775558e-17**、DCW-04 ∏dᵢ **7.865521e+06** vs … | numeric_solveragreement | `529` |
| C109 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:140` | `include/XF/Linalg/Eigen.h:194` | /// 重正交策略（Lanczos 伪迹修正的对症手段，`04 篇 §8.2`）[STABLE] | LOBPCG | `417` |
| C110 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:147` | `docs/BACKLOG/queue.json:891` | "owner": "worker-amg", | PRECOND-AMG | `888` |
| C111 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:155` | `docs/BACKLOG/queue.json:1252` | ] | unit_linalg_precond | `227` |
| C112 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:161` | `docs/BACKLOG/queue.json:945` | "owner": "worker-iter", | ITER-IMPL | `998` |
| C113 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:212` | `docs/BACKLOG/queue.json:1005` | "owner": "worker-amg-quality", | 19:92 | `1988` |
| C114 | `docs/DEFECTS/evidence/doc_crosscheck_report.md:237` | `docs/BACKLOG/queue.json:1252` | ] | 19:92 | `1988` |
| C115 | `docs/DEFECTS/evidence/eigen_general_precheck.md:48` | `include/XF/Form/Constraint.h:191` | * @param[in] condPivotMax 凝聚允许的最大主元条件数倒数下界（>0）。 | double condPivotMax | `204` |
| C116 | `docs/DEFECTS/evidence/eigen_general_seam.md:93` | `src/Linalg/Solve/Solve.cpp:750` | if (a > mx) { | symOp | `1005` |
| C117 | `docs/DEFECTS/evidence/eigen_general_seam.md:95` | `include/XF/Linalg/Oper.h:253` | * （`XfMat_SpMV` 等）。 | XfMat_CheckSymmetry | `539` |
| C118 | `docs/DEFECTS/evidence/eigen_general_seam.md:107` | `src/Linalg/Precond/Precond.cpp:131` | * 两套表**互不串台**（v1 表进不了 v2 入口，反之亦然）； | 层内私有头 | `168` |
| C119 | `docs/DEFECTS/evidence/eigen_general_seam.md:107` | `src/Linalg/Dense/DenseBlas.cpp:46` | #include "LinalgInternal.h" | 层内私有头 | `33` |
| C120 | `docs/DEFECTS/evidence/eigen_general_seam.md:116` | `src/Linalg/Solve/Solve.cpp:491` | /// | lVal | `611` |
| … | *（余 308 处，见 §8 复核命令全量导出）* | | | | |

#### 表 D · 历史引用（**故意不改**）（31 处，全量）

| # | 引用位置 | 引用的目标 | 被引行实际内容（前 60 字） | 文档断言 | 当时（基准 commit）该行内容 | 判据 |
|---|---|---|---|---|---|---|
| D1 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:147` | `docs/DEFECTS/README.md:184` | > ⚠ **若将来要放开**（让枚举成员注释不进入 ABI）⇒ ⇒ 那是**判据变更** ⇒ ⇒ 须走 | *枚举成员行**（= ABI 变更 ⇒ 走公共面变更流程）· **结… | > **枚举成员行**（= ABI 变更 ⇒ 走公共面变更流程）· **结构体字段行**（可改 · 不进 ABI）。 >… | 文档自述行号以 cd0a2868 为准 |
| D2 | `docs/DEFECTS/evidence/abi_layout_fingerprint.md:29` | `tools/abi.py:87` | # **多个公共头**、名字**既是宏又是枚举成员**、名字在**条件块**里 | TOOL_VERSION = "rev2" | TOOL_VERSION = "rev2" | 文档自述行号以 e6c03c40 为准 |
| D3 | `docs/DEFECTS/evidence/abi_layout_fingerprint.md:167` | `tools/abi.py:92` | # 本身就是**维数变化** ⇒ **复用既有「[字段·维数变化]」诊断** | FIELD_RE | # ⚠ **rev2 只把 rev1 的捕获组改成具名组**（`FIELD_RE` 的**匹配集合与 rev1 # 逐条… | 文档自述行号以 e6c03c40 为准 |
| D4 | `docs/DEFECTS/evidence/abi_layout_fingerprint.md:385` | `tools/abi.py:92` | # 本身就是**维数变化** ⇒ **复用既有「[字段·维数变化]」诊断** | FIELD_RE | # ⚠ **rev2 只把 rev1 的捕获组改成具名组**（`FIELD_RE` 的**匹配集合与 rev1 # 逐条… | 文档自述行号以 e6c03c40 为准 |
| D5 | `docs/DEFECTS/evidence/abi_layout_fingerprint.md:388` | `tools/abi.py:393` | ⚠ **歧义 ⇒ 不解析**（规则 6，不许挑一个 ⇒ 保证确定性）： | -selftest | ap.add_argument("--selftest", action="store_true", help="跑门禁… | 文档自述行号以 e6c03c40 为准 |
| D6 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:80` | `include/XF/Solver/Fatigue.h:227` | * @warning 法向符号不唯一（n 与 −n 等价）：本层约定"使第三剪应变为正"的 | XF_OVERFLOW | /* ---------------------------------------------------------… | 文档自述行号以 d8e15cbf 为准 |
| D7 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:84` | `include/XF/Solver/Fatigue.h:138` | int32_t _pad0; ///< 显式填充至 8 字节对齐 | XfStatus XfFatigue_Defaults(XfFati… | XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg); | 文档自述行号以 d8e15cbf 为准 |
| D8 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:93` | `include/XF/Solver/Fatigue.h:154` | * @see XfFatigue_Life() | XfStatus XfFatigue_RegisterCurve(c… | XfStatus XfFatigue_RegisterCurve(const char* name, const XfF… | 文档自述行号以 d8e15cbf 为准 |
| D9 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:100` | `include/XF/Solver/Fatigue.h:169` | * 入口 · 不随分析释放）⇒ **新代码不得**用它登记将要参与分析的曲线。 | XfStatus XfFatigue_AskCurve(const … | XfStatus XfFatigue_AskCurve(const char* name, const XfFatigu… | 文档自述行号以 d8e15cbf 为准 |
| D10 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:112` | `include/XF/Solver/Fatigue.h:235` |  | XF_BAD_PARAM | * XfFatigue_Life XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH… | 文档自述行号以 d8e15cbf 为准 |
| D11 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:127` | `include/XF/Solver/Fatigue.h:236` | /** | XF_BAD_PARAM | * XfFatigue_CriticalPlane XF_BAD_PARAM / XF_NOT_IMPLEMENTED … | 文档自述行号以 d8e15cbf 为准 |
| D12 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:142` | `include/XF/Solver/Fatigue.h:237` | * @brief Miner 累积损伤（**多载荷谱**）。[STABLE] | XF_BAD_PARAM | * XfFatigue_Damage XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MA… | 文档自述行号以 d8e15cbf 为准 |
| D13 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:153` | `src/Solver/Fatigue/Stub.cpp:45` | XfStatus XfFatigue_AskCurve(const char* name, const XfFatigu… | XfFatigue_RegisterCurve | XfStatus XfFatigue_RegisterCurve(const char* name, const XfF… | 文档自述行号以 d8e15cbf 为准 |
| D14 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:154` | `src/Solver/Fatigue/Stub.cpp:51` | XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cf… | XfFatigue_AskCurve | XfStatus XfFatigue_AskCurve(const char* name, const XfFatigu… | 文档自述行号以 d8e15cbf 为准 |
| D15 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:165` | `include/XF/Solver/Fatigue.h:89` | /// 多轴处理方法 | XfFatigueCurve | typedef struct XfFatigueCurve { int32_t structSize; ///< **首… | 文档自述行号以 d8e15cbf 为准 |
| D16 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:183` | `include/XF/Solver/Fatigue.h:180` | * @note 视图随注册表生命周期有效；XF 的材料曲线数量是几十量级，全量拷贝 | 结果元数据**必须**带网格尺寸 | * @warning 结果元数据**必须**带网格尺寸：局部应变法的寿命随网格细化而变， * 不带网格尺寸的寿命数值没有… | 文档自述行号以 d8e15cbf 为准 |
| D17 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:282` | `src/Solver/Fault/Fault.cpp:76` | XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, … | XfSolver_AskFaultCtx | XfStatus XfSolver_ReportVerdict(void* ctx, int32_t outcome, … | 文档自述行号以 d8e15cbf 为准 |
| D18 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:404` | `include/XF/Solver/Fatigue.h:192` | * @param[in] cfg 疲劳配置。 | 长度 = 时程数 × 6，Voigt 序 | * @param[in] stress 该点应力张量历程（**长度 = 时程数 × 6**，Voigt 序）。 | 文档自述行号以 d8e15cbf 为准 |
| D19 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:421` | `src/Solver/Analysis/Analysis.cpp:1119` | XfStatus XfSolver_AskCtxFamilyState(XfSolverCtx* ctx, XfFami… | XfSolver_AskFamilyState | XfStatus XfSolver_AskCtxFamilyState(XfSolverCtx* ctx, XfFami… | 文档自述行号以 d8e15cbf 为准 |
| D20 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:423` | `docs/BACKLOG/queue.json:4106` | "include/XF/Solver/Fatigue.h（**本项获授权改**：散文 + 矩阵块）", | L8-FAM-FATIGUE-VERDICT | "tests/Unit/Solver/TestFatigue.cpp" | 文档自述行号以 d8e15cbf 为准 |
| D21 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:466` | `include/XF/Solver/Fatigue.h:184` | * 的只读视图）⇒ 同名曲线跨分析共用 ⇒ 新代码请走分析级入口。 | XfFatigue_Life | XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cf… | 文档自述行号以 d8e15cbf 为准 |
| D22 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:682` | `include/XF/Solver/Fatigue.h:132` |  | XF_BAD_PARAM | * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。 | 文档自述行号以 d8e15cbf 为准 |
| D23 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:690` | `include/XF/Solver/Fatigue.h:217` | * @note 角度扫描用**固定步长**（默认 36 步）而不是自适应细分：自适应会让 | XF_MATH_DOMAIN | * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；曲线外推返回 * XF_MATH_D… | 文档自述行号以 d8e15cbf 为准 |
| D24 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:692` | `include/XF/Solver/Fatigue.h:215` | * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；时程步数不足返回 | damage | * @param[out] damage 出参累积损伤（≥0；>1 即失效）。 | 文档自述行号以 d8e15cbf 为准 |
| D25 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:728` | `include/XF/Solver/Fatigue.h:180` | * @note 视图随注册表生命周期有效；XF 的材料曲线数量是几十量级，全量拷贝 | @warning | * @warning 结果元数据**必须**带网格尺寸：局部应变法的寿命随网格细化而变， * 不带网格尺寸的寿命数值没有… | 文档自述行号以 d8e15cbf 为准 |
| D26 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:728` | `include/XF/Solver/Fatigue.h:116` | } XfFatigueCurve; | 14 篇:410-421 | typedef struct XfFatigueResult { int32_t status; ///< XfStat… | 文档自述行号以 d8e15cbf 为准 |
| D27 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:732` | `include/XF/Solver/Fatigue.h:95` | } XfMultiaxialMethod; | 14 篇:141 | double eModulus; ///< 弹性模量（SI Pa；应变寿命换算用） double nuRatio; //… | 文档自述行号以 d8e15cbf 为准 |
| D28 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:782` | `include/XF/Solver/Fatigue.h:89` | /// 多轴处理方法 | XfFatigueCurve | typedef struct XfFatigueCurve { int32_t structSize; ///< **首… | 文档自述行号以 d8e15cbf 为准 |
| D29 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:793` | `include/XF/Solver/Fatigue.h:211` | * @param[in] stress 该点应力张量历程（**长度 = 时程数 × 6**，Voigt 序）。 | 载荷谱（循环数 n_i 与应力幅 σ_a_i；**长度 = 谱长**… | * @param[in] loadSpectrum 载荷谱（循环数 n_i 与应力幅 σ_a_i；长度 = 谱长）。 | 文档自述行号以 d8e15cbf 为准 |
| D30 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:820` | `include/XF/Solver/Fatigue.h:89` | /// 多轴处理方法 | XfFatigueCurve | typedef struct XfFatigueCurve { int32_t structSize; ///< **首… | 文档自述行号以 d8e15cbf 为准 |
| D31 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:867` | `include/XF/Solver/Fatigue.h:180` | * @note 视图随注册表生命周期有效；XF 的材料曲线数量是几十量级，全量拷贝 | 结果元数据**必须**带网格尺寸：局部应变法的寿命随网格细化而变，不… | * @warning 结果元数据**必须**带网格尺寸：局部应变法的寿命随网格细化而变， * 不带网格尺寸的寿命数值没有… | 文档自述行号以 d8e15cbf 为准 |

#### 表 E · 疑似漂移（低置信，待人工判读）（267 处）

| # | 引用位置 | 引用的目标 | 被引行实际内容（前 60 字） | 锚点 | 锚点实测行号 |
|---|---|---|---|---|---|
| E1 | `docs/BACKLOG/queue.json:162` | `tests/Unit/Math/TestMath.cpp:830` | // 二维张量积矩条件：∫∫ x^2 y^2 dA = (2/3)^2 = 4/9（须在缓冲被复用前算） | `CaseEigenKnownSpectrum` | 579,1114 |
| E2 | `docs/BACKLOG/queue.json:802` | `include/XF/Linalg/Oper.h:61` | * 整表归一为**全名**（`XF_BAD_PARAM` / `XF_LINALG_ILL_COND` / `XF_LI… | `XF_NOT_IMPLEMENTED` | 49,79,84,142,554,558 |
| E3 | `docs/BACKLOG/queue.json:802` | `include/XF/Mesh/Sew.h:63` | * 派工 brief（负责人已认账，登记为 D-10 裁定 156）⇒ | `XF_NOT_IMPLEMENTED` | 51,298,299,302,303,304 |
| E4 | `docs/BACKLOG/queue.json:829` | `docs/ABI/XF_0.2.0-abi.txt:101` | FL capacity size_t ///< 容量字节 | `PrecondRaw` | 965 |
| E5 | `docs/BACKLOG/queue.json:1311` | `src/Linalg/Precond/Precond.cpp:485` | while (split < re && colIdx[split] < i) { | `TestPrecondAmg` | 3388 |
| E6 | `docs/BACKLOG/queue.json:1644` | `tests/Unit/Linalg/TestPrecond.cpp:425` | /// （拒绝 + 出参不改写）——**判据是迁移，不是删除，也不是翻断言**。 | `EstimateMemory` | 17,61,1001,1029,1033,1051 |
| E7 | `docs/BACKLOG/queue.json:1644` | `tests/Unit/Linalg/TestIter.cpp:1045` | struct FamilyCase { | `XF_LINALG_PRECOND_APPLIC` | 34,1019,1041,1107,1109,1137 |
| E8 | `docs/BACKLOG/queue.json:1644` | `tests/Unit/Linalg/TestIter.cpp:1329` | LogCode("SHAPE(值型错配)", st2); | `XF_LINALG_PRECOND_APPLIC` | 34,1019,1041,1107,1109,1137 |
| E9 | `docs/BACKLOG/queue.json:1897` | `include/XF/Linalg/Backend.h:364` | * @note 本入口与 `XfSolveReport.fallback` 一致但不替代它：报告位供断言与门禁， | `INVALID_DATA` | 72 |
| E10 | `docs/BACKLOG/queue.json:2195` | `tests/Unit/TestCore.cpp:93` | {"XF_OVERFLOW", XF_OVERFLOW, XF_SEG_CORE, 6}, | `XF_SEG_ELEM` | 131,132,133,134 |
| E11 | `docs/BACKLOG/queue.json:2221` | `include/XF/Solver/Spectral.h:124` | int32_t status; ///< XfStatus 值 | `NOT_IMPLEMENTED` | 42 |
| E12 | `docs/BACKLOG/queue.json:2242` | `include/XF/Linalg/Eigen.h:288` | * 移位求逆与直解路径共用同一套符号分解缓存、降级策略与内存上限 | `XF_NOT_IMPLEMENTED` | 54,69,85,93,102,110 |
| E13 | `docs/BACKLOG/queue.json:2248` | `include/XF/Linalg/Oper.h:73` | * rev9 **一致** ⇒ 全仓该码的**定义处只剩 `Status.h` 一处**。 | `XF_LINALG_SHAPE` | 33,45,61,65,79,81 |
| E14 | `docs/BACKLOG/queue.json:2248` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | `XF_LINALG_SHAPE` | 153 |
| E15 | `docs/BACKLOG/queue.json:2402` | `include/XF/Linalg/Iter.h:48` | * 变更: | `NOT_IMPLEMENTED` | 52,66 |
| E16 | `docs/BACKLOG/queue.json:2402` | `include/XF/Mesh/Sew.h:282` | * @note 清单被 `opts->maxBreakNums` 截断时，`XfSewReport.breakTrunc… | `MESH_BAD_ORIENTATION` | 76 |
| E17 | `docs/BACKLOG/queue.json:2435` | `include/XF/Solver/Convergence.h:157` | XF_ACT_REVIEW_MESH = 10, ///< 检查网格（畸变/加密热点） | `XF_OK` | 71,203,217,224 |
| E18 | `docs/BACKLOG/queue.json:2702` | `include/XF/Linalg/Ordering.h:3` | *-----------------------------------------------------------… | `XF_BAD_PARAM` | 72,133,139,164,166,186 |
| E19 | `docs/BACKLOG/queue.json:2726` | `src/Linalg/Eigen/Eigen.cpp:1704` | // ── 收尾（**与单向量路径同一套**）── | `XfEigenOpts` | 187,614,639,765,1163,1339 |
| E20 | `docs/BACKLOG/queue.json:2926` | `include/XF/Solver/Coupled.h:124` | } XfCosiCfg; | `int32_t` | 95,96,97,98,105,106 |
| E21 | `docs/BACKLOG/queue.json:2971` | `src/Linalg/Sparse/Csr.cpp:1061` | return XF_OVERFLOW; | `XF_BAD_PARAM` | 165,169,172,175,178,181 |
| E22 | `docs/BACKLOG/queue.json:3324` | `docs/DEFECTS/D-10-dense-rulings.md:120` | **对称入口**（`XfDense_Symv` / `XfDense_LdltFactor`）**不带** `uplo`… | `LayerCtx` | 1577,1636,1654,1656,1660,1671 |
| E23 | `docs/BACKLOG/queue.json:3965` | `include/XF/Core/Status.h:120` | #define XF_MATH_NO_CONVERGE XF_MAKE_STATUS(XF_SEG_MATH, 2) /… | `XF_OK` | 33,36,64,102,288 |
| E24 | `docs/BACKLOG/queue.json:4368` | `include/XF/Linalg/EigenGeneral.h:212` | * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 modes；尚未求解时返回 | `EigenGeneral` | 4 |
| E25 | `docs/BACKLOG/queue.json:4419` | `src/Linalg/Eigen/Eigen.cpp:1784` | } | `XF_LINALG_SINGULAR` | 71,1858,2134 |
| E26 | `docs/BACKLOG/queue.json:4481` | `tools/prose_matrix_check.py:212` | ) | `XfStatus` | 177,178,179,180,795 |
| E27 | `docs/DEFECTS/D-01-linalg-sparse-crash.md:48` | `src/Core/Service/Mem.cpp:335` | return nullptr; | `XfArena_Calloc` | 373 |
| E28 | `docs/DEFECTS/D-01-linalg-sparse-crash.md:49` | `src/Linalg/Ordering/Ordering.cpp:95` | * nnz(L) **逐字不变**。 | `ArenaCallocT` | 272,1927,1929 |
| E29 | `docs/DEFECTS/D-01-linalg-sparse-crash.md:50` | `src/Linalg/Ordering/Ordering.cpp:1214` | int32_t DeepLeafSize(int32_t n) | `XfOrder_Create` | 42,117,121,189,1786,1844 |
| E30 | `docs/DEFECTS/D-01-linalg-sparse-crash.md:51` | `tests/Unit/Linalg/TestSparse.cpp:465` | std::vector<double> x(g.n), t(g.n, 0.0), t2(g.n, 0.0); | `CaseOrderingDeterminism` | 646,876 |
| E31 | `docs/DEFECTS/D-06-eigen-oper-criterion-rulings.md:73` | `include/XF/Core/Status.h:149` | * 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。 | `XF_LINALG_SHAPE` | 153 |
| E32 | `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:67` | `tests/Unit/Linalg/TestPrecond.cpp:593` | const XfMat mat1 = MakeRealMat(arena, c1, XF_MAT_GENERAL, 3)… | `XfPrecond` | 107,112,113,115,312,442 |
| E33 | `docs/DEFECTS/D-10-dense-rulings.md:784` | `src/Linalg/Ordering/Ordering.cpp:2225` | std::memcpy(colIdx, ncol, static_cast<size_t>(nnz) * sizeof(… | `XF_PROPAGATE` | 1883,2057,2062,2075,2297 |
| E34 | `docs/DEFECTS/D-10-dense-rulings.md:913` | `tools/failmatrix.py:436` | "落地且 `Form/Contact.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED", | `DofReorder` | 195,1002 |
| E35 | `docs/DEFECTS/D-10-dense-rulings.md:1211` | `include/XF/Solver/Nonlinear.h:159` | * @return XF_OK；参数非法返回 XF_BAD_PARAM；尚未求解返回 XF_NOT_IMPLEMENTE… | `XfNewton_AskReport` | 30,165,190 |
| E36 | `docs/DEFECTS/D-10-dense-rulings.md:1541` | `CMakeLists.txt:39` | # ── 版本三元组与 ABI 标签：与 include/XF/XF.h 的宏严格一致（由 tests 断言对账）── | `SnapshotMain` | 149 |
| E37 | `docs/DEFECTS/D-10-dense-rulings.md:1541` | `README.md:119` | XF.h 伞头 + 版本三元组 + ABI 常量 | `CMakeLists` | 73 |
| E38 | `docs/DEFECTS/D-10-dense-rulings.md:1574` | `include/XF/Solver/Coupled.h:124` | } XfCosiCfg; | `XfBlockSolveFn` | 36,57,158,272 |
| E39 | `docs/DEFECTS/D-10-dense-rulings.md:1597` | `include/XF/Core/Entity.h:110` | /// 求解后端句柄（**不透明**：注册于 `Solver/`；用于替换直解/迭代实现） | `MaterialModel` | 91 |
| E40 | `docs/DEFECTS/D-10-dense-rulings.md:2250` | `tests/Unit/Solver/TestAnalysis.cpp:633` | res.outcome = 12345; | `CaseRunStepAllKinds` | 59,615,929 |
| E41 | `docs/DEFECTS/D-10-dense-rulings.md:2752` | `include/XF/Solver/Fatigue.h:151` | * @note 默认取名义 S-N + **临界平面** + 不修正平均应力 + 36 个角度步。 | `XfFatigueCurve` | 31,107,108,116,161,172 |
| E42 | `docs/DEFECTS/D-10-dense-rulings.md:2769` | `src/Linalg/Eigen/Eigen.cpp:702` | } | `SelectPicks` | 639,766,1325,1343 |
| E43 | `docs/DEFECTS/D-10-dense-rulings.md:2903` | `src/Linalg/Eigen/Eigen.cpp:1784` | } | `XF_HANDLE_NULL` | 207,2003,2125,2147,2183,2186 |
| E44 | `docs/DEFECTS/D-10-dense-rulings.md:2949` | `src/Linalg/Solve/Solve.cpp:960` | /// @param[in] doNumeric 是否做数值分解（false = 只做符号，供 Factorize 预热… | `XF_LINALG_ILL_COND` | 59,62,64,66,1352,1508 |
| E45 | `docs/DEFECTS/D-10-dense-rulings.md:3153` | `tests/CMakeLists.txt:5` | # 模块: 构建 / tests | `FaultText` | 559 |
| E46 | `docs/DEFECTS/D-10-dense-rulings.md:3352` | `docs/DEFECTS/evidence/contract5_l1_review.md:307` | \| **事实（F）** \| 仓内交叉引用**一律用「章号.节序」**：`04 篇:1129`「`03 篇 §14`」、`… | `XfConvergeFault` | 55,63,109,117,199,204 |
| E47 | `docs/DEFECTS/D-10-dense-rulings.md:3409` | `tests/Unit/Solver/TestFatigueCurve.cpp:94` | c.logN[i] = 3.0 + static_cast<double>(i); | `XfFatigueCurve` | 87,89,91,104,106,110 |
| E48 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:91` | `docs/DEFECTS/evidence/abi_fl_capture_width.md:19` | 1. 每条用例 = 从 `base/` 复制一份 `work/` → 施加**唯一一处**变异 → 重跑 | `abi_fl_capture_width` | 351 |
| E49 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:133` | `docs/DEFECTS/evidence/abi_fl_capture_width.md:1` | # 取证报告 —— `ABI-FL-CAPTURE-WIDTH`：`tools/abi.py` 三采集器口径的能力边界 | `abi_fl_capture_width` | 351 |
| E50 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:248` | `docs/DEFECTS/evidence/g15_pm001_ledger.md:157` | - **门禁影响（据判据推演，未做 A/B 实测：不得改头故无法复跑）**：G15 **PM001 16 → 2**；*… | `g14_warning_ledger` | 20,31,44,158,173 |
| E51 | `docs/DEFECTS/evidence/abi_fl_capture_width.md:306` | `docs/BACKLOG/queue.json:3275` | "notes": "裁定 70 的落地项。⚠ **不收绝对宽度**（structSize 已由宿主按 sizeof 校验… | `abi_voidptr_impact` | 3036,3049,3050,3266,5443 |
| E52 | `docs/DEFECTS/evidence/abi_layout_fingerprint.md:382` | `tools/abi.py:87` | # **多个公共头**、名字**既是宏又是枚举成员**、名字在**条件块**里 | `TOOL_VERSION` | 130 |
| E53 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:310` | `docs/DEFECTS/D-10-dense-rulings.md:3565` | ## 裁定 149：G5 `FL` 采集口径 **rev2** 落地验收（**净增 3 类检出、0 项放松**）· 既有… | `BREAKING` | 3583,3593,3649,3655,3694,3721 |
| E54 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:338` | `include/XF/Linalg/PrecondRaw.h:107` | void* ctx; ///< 实现私有上下文（回调期有效） | `XfPrecondVtableV2` | 21,41,87,102,103,114 |
| E55 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:384` | `docs/DEFECTS/evidence/abi_layout_fingerprint.md:132` | **受控实验 B9（实测）**：给 `typedef enum XfRegKind {` 加底层类型 `: int32_… | `abi_fl_capture_width` | 21 |
| E56 | `docs/DEFECTS/evidence/contract5_l1_review.md:340` | `tools/prose_matrix_check.py:638` | msg, "warn")) | `is_file` | 653,655 |
| E57 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:92` | `include/XF/Solver/Convergence.h:91` |  | `XF_ACT_REVIEW_CONSTRAINT` | 155 |
| E58 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:99` | `include/XF/Solver/Convergence.h:138` | XF_CMODE_OPEN_CLOSE = 1, ///< 开闭反复切换（churn） | `XfSolver_FaultText` | 34,41,66,72,81,176 |
| E59 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:100` | `src/Solver/Convergence/Convergence.cpp:332` | constexpr bool RulesMatchDesignTable() | `RuleKind` | 216,235,261,264,267,270 |
| E60 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:100` | `src/Solver/Convergence/Convergence.cpp:211` | } | `RuleKind` | 216,235,261,264,267,270 |
| … | *（余 207 处）* | | | | |

#### 表 F · 未能独立验证（REVIEW，无逐字断言且无锚点）（1071 处）· 按文档聚合

| 文档 | 未能独立验证处数 |
|---|---|
| `docs/DEFECTS/D-10-dense-rulings.md` | 131 |
| `docs/DEFECTS/evidence/fatigue_curve_channel.md` | 71 |
| `docs/BACKLOG/queue.json` | 62 |
| `docs/DEFECTS/evidence/dense_contract_research.md` | 57 |
| `docs/DEFECTS/evidence/fatigue_result_struct_design.md` | 48 |
| `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 44 |
| `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md` | 43 |
| `docs/DEFECTS/evidence/fatigue_family_wiring.md` | 39 |
| `docs/DEFECTS/evidence/l8_ctx_source_design.md` | 38 |
| `docs/DEFECTS/evidence/doc_crosscheck_report.md` | 37 |
| `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 31 |
| `docs/DEFECTS/evidence/solver_fault_outlet.md` | 29 |
| `docs/DEFECTS/evidence/matrix_outcol_policy.md` | 27 |
| `docs/DEFECTS/evidence/math_noconverge_scope.md` | 26 |
| `docs/DEFECTS/evidence/g14_b_class_plan.md` | 24 |
| `docs/DEFECTS/evidence/g15_pm001_ledger.md` | 23 |
| `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 22 |
| `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md` | 20 |
| `docs/DEFECTS/evidence/eigen_howmany.md` | 18 |
| `docs/DEFECTS/evidence/heat_noconverge_class.md` | 17 |
| `docs/DEFECTS/D-08-precond-amg-iter-rulings.md` | 16 |
| `docs/DEFECTS/evidence/eigen_general_design.md` | 15 |
| `docs/DEFECTS/evidence/eigen_general_seam.md` | 15 |
| `docs/DEFECTS/evidence/abi_fl_capture_width.md` | 14 |
| `docs/DEFECTS/evidence/l8_fault_writeback_scope.md` | 12 |
| `docs/DEFECTS/evidence/ilu_negpivot.md` | 11 |
| `docs/DEFECTS/evidence/ilu_symmetry.md` | 11 |
| `docs/DEFECTS/evidence/result_structsize_audit.md` | 11 |
| `include/XF/Linalg/Sparse.h` | 11 |
| `docs/DEFECTS/evidence/contract5_l1_review.md` | 10 |
| `docs/DEFECTS/evidence/g14_warning_ledger.md` | 9 |
| `docs/DEFECTS/evidence/solver_code_promotion.md` | 8 |
| `docs/DEFECTS/evidence/ordering_symgraph_fix.md` | 7 |
| `docs/DEFECTS/evidence/ilu_sym_gate_impl.md` | 6 |
| `include/XF/Linalg/Eigen.h` | 6 |
| `docs/DEFECTS/evidence/probe_pred_expect.cpp` | 5 |
| `docs/DEFECTS/D-09-dense-contract-rulings.md` | 4 |
| `docs/DEFECTS/evidence/abi_voidptr_impact.md` | 4 |
| `docs/DEFECTS/evidence/dense_contract_cases_v1.md` | 4 |
| `docs/DEFECTS/evidence/eigen_general_precheck.md` | 4 |
| `docs/DEFECTS/evidence/fatigue_curve_ownership.md` | 4 |
| `docs/DEFECTS/evidence/l8_ctx_impl.md` | 4 |
| `docs/DEFECTS/evidence/nd_isolated_degen.md` | 4 |
| `docs/DEFECTS/evidence/oracle_pred_fix.py` | 4 |
| `docs/DEFECTS/evidence/abi_fl_dim_value.md` | 3 |
| `docs/DEFECTS/evidence/callback_fault_outlet.md` | 3 |
| `docs/DEFECTS/evidence/coupled_geom_code.md` | 3 |
| `docs/DEFECTS/evidence/l8_ctx_binding_migrate.md` | 3 |
| `docs/DEFECTS/evidence/order_bw_independent.md` | 3 |
| `tools/prose_matrix_check.py` | 3 |
| `docs/DEFECTS/D-03-predicate-expectation-rulings.md` | 2 |
| `docs/DEFECTS/evidence/convergence_pure_impl.md` | 2 |
| `docs/DEFECTS/evidence/dense_impl_design.md` | 2 |
| `docs/DEFECTS/evidence/determinism_selftest.md` | 2 |
| `docs/DEFECTS/evidence/fatigue_family_ruling.md` | 2 |
| `docs/DEFECTS/evidence/l8_analysis_impl.md` | 2 |
| `docs/DEFECTS/evidence/l8_fam_write_scope.md` | 2 |
| `docs/DEFECTS/evidence/oracle_pred_3.py` | 2 |
| `include/XF/Linalg/EigenGeneral.h` | 2 |
| `include/XF/Linalg/Ordering.h` | 2 |
| `src/Linalg/Ordering/Ordering.cpp` | 2 |
| `tests/Unit/Math/TestTensor.cpp` | 2 |
| `tools/matrix_geom.py` | 2 |
| `txt/XF/21_架构决策记录.md` | 2 |
| `docs/BACKLOG/README.md` | 1 |
| `docs/DEFECTS/D-01-linalg-sparse-crash.md` | 1 |
| `docs/DEFECTS/README.md` | 1 |
| `docs/DEFECTS/evidence/Ordering.amd-fixed.cpp` | 1 |
| `docs/DEFECTS/evidence/coupled_partial_field.md` | 1 |
| `docs/DEFECTS/evidence/faulttext_status_design.md` | 1 |
| `docs/DEFECTS/evidence/ghostapi_selftest.md` | 1 |
| `docs/DEFECTS/evidence/order_nnz_independent.md` | 1 |
| `docs/DEFECTS/evidence/solver_seg_table_reconcile.md` | 1 |
| `include/XF/Linalg/Precond.h` | 1 |
| `include/XF/Post/Result.h` | 1 |
| `src/Linalg/Solve/Solve.cpp` | 1 |
| `src/Math/Tensor/Tensor.cpp` | 1 |
| `src/Solver/Fatigue/Fatigue.cpp` | 1 |
| `tests/Unit/Linalg/TestEstimateFill.cpp` | 1 |
| `tests/Unit/Solver/TestFatigue.cpp` | 1 |
| `tools/lint.py` | 1 |
| `txt/XF/00_总纲与架构设计.md` | 1 |
| `txt/XF/09_非线性与线性求解设计.md` | 1 |

#### 表 G · 正确（985 处）· 按文档聚合 + 置信度分层

置信度分层：
- 高（逐字断言命中被引行）：**898** 处
- 中（标识符锚点命中被引行，无逐字断言）：**87** 处

| 文档 | 正确处数 |
|---|---|
| `docs/DEFECTS/evidence/result_structsize_audit.md` | 285 |
| `docs/DEFECTS/evidence/fatigue_curve_channel.md` | 68 |
| `docs/DEFECTS/evidence/fatigue_family_wiring.md` | 43 |
| `docs/DEFECTS/evidence/g15_pm001_ledger.md` | 40 |
| `docs/DEFECTS/D-10-dense-rulings.md` | 33 |
| `docs/DEFECTS/evidence/fatigue_result_struct_design.md` | 33 |
| `docs/DEFECTS/evidence/dense_contract_research.md` | 32 |
| `docs/DEFECTS/evidence/solver_code_promotion.md` | 32 |
| `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md` | 27 |
| `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md` | 27 |
| `docs/DEFECTS/evidence/eigen_general_seam.md` | 24 |
| `docs/DEFECTS/evidence/l8_ctx_source_design.md` | 24 |
| `docs/DEFECTS/evidence/doc_crosscheck_report.md` | 22 |
| `docs/DEFECTS/evidence/fatigue_curve_ownership.md` | 22 |
| `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 20 |
| `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 19 |
| `docs/DEFECTS/evidence/g14_warning_ledger.md` | 18 |
| `docs/DEFECTS/evidence/l8_fault_writeback_scope.md` | 18 |
| `docs/DEFECTS/evidence/abi_fl_capture_width.md` | 17 |
| `docs/DEFECTS/evidence/math_noconverge_scope.md` | 14 |
| `docs/DEFECTS/evidence/eigen_general_design.md` | 13 |
| `docs/BACKLOG/queue.json` | 12 |
| `docs/DEFECTS/evidence/abi_fl_dim_value.md` | 12 |
| `docs/DEFECTS/evidence/solver_fault_outlet.md` | 12 |
| `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 11 |
| `docs/DEFECTS/evidence/contract5_l1_review.md` | 11 |
| `docs/DEFECTS/evidence/abi_layout_fingerprint.md` | 9 |
| `docs/DEFECTS/evidence/abi_remaining_gaps.md` | 8 |
| `docs/DEFECTS/evidence/callback_fault_outlet.md` | 7 |
| `docs/DEFECTS/evidence/dense_contract_cases_v1.md` | 7 |
| `docs/DEFECTS/evidence/eigen_general_precheck.md` | 7 |
| `docs/DEFECTS/evidence/eigen_howmany.md` | 7 |
| `docs/DEFECTS/evidence/solver_seg_table_reconcile.md` | 7 |
| `docs/DEFECTS/evidence/g14_b_class_plan.md` | 6 |
| `docs/DEFECTS/evidence/heat_noconverge_class.md` | 6 |
| `docs/DEFECTS/evidence/coupled_partial_field.md` | 3 |
| `docs/DEFECTS/evidence/dense_impl_design.md` | 3 |
| `docs/DEFECTS/evidence/order_bw_independent.md` | 3 |
| `docs/DEFECTS/README.md` | 2 |
| `docs/DEFECTS/evidence/ilu_symmetry.md` | 2 |
| `txt/XF/12_耦合与多物理场设计.md` | 2 |
| `docs/DEFECTS/D-03-predicate-expectation-rulings.md` | 1 |
| `docs/DEFECTS/D-06-eigen-oper-criterion-rulings.md` | 1 |
| `docs/DEFECTS/D-08-precond-amg-iter-rulings.md` | 1 |
| `docs/DEFECTS/D-09-dense-contract-rulings.md` | 1 |
| `docs/DEFECTS/adr_draft_d04_d06.md` | 1 |
| `docs/DEFECTS/evidence/codename_family_policy.md` | 1 |
| `docs/DEFECTS/evidence/coupled_geom_code.md` | 1 |
| `docs/DEFECTS/evidence/ilu_negpivot.md` | 1 |
| `docs/DEFECTS/evidence/l8_ctx_binding_migrate.md` | 1 |
| `docs/DEFECTS/evidence/l8_ctx_impl.md` | 1 |
| `docs/DEFECTS/evidence/nd_isolated_degen.md` | 1 |
| `docs/DEFECTS/evidence/order_nnz_independent.md` | 1 |
| `docs/DEFECTS/evidence/order_scale_grid.md` | 1 |
| `include/XF/Elem/Eval.h` | 1 |
| `include/XF/Linalg/Sparse.h` | 1 |
| `tools/deadopts.py` | 1 |
| `txt/XF/09_非线性与线性求解设计.md` | 1 |

---

## 10. 订正执行记录 —— `DOC-LINE-REF-OOB`（2026-10-22 · 组员：worker）

> **性质**：本节是**订正执行记录**（不是第二张登记表）⇒ 依裁定 184 约定「订正后重跑并附于原文件下、**不另起新文件**」。
> **基准 commit**：`da881e8`（分支 `master`；观测时点 2026-10-22 07:5x，WSL / Ubuntu-26.04）。
> **写面**：只改「**引用它的地方**」⇒ **11 个被引文档**（§10.2）**+ 本登记册（追加）** ⇒ ⇒ **未改**任何被引用的 `include/**` `src/**` `tests/**` `tools/**`；
> **未改** `docs/BACKLOG/queue.json` · `docs/BREAKING-CHANGES.md` · `docs/DEFECTS/D-*.md`（裁定台账）· `txt/**`。
> **可写文件**：仅本文件（**追加**，不覆盖）⇒ 已 `git diff --numstat` 自证：**行数净变化 = 0**（全部 1 换 1 / N 换 N）⇒ 引用行的行号本身不受本次订正影响。
> **本轮暂存脚本**（`build/` 已 gitignore ⇒ 不进仓）：`build/_hlref_oob/{audit.py,an1.py,classify.py,waxis.py,dump1.py,verify.sh,gates.sh}`。
> **一键复现**：见 §10.5。

### 10.0 一句话结论

| 桶 | 处数 | 依据 |
|---|---:|---|
| 普查命中（**本项可写面**） | **115** | 全仓 335 处扑空中落在本项可写面的部分（排除：本登记册 126 · `D-10` 台账 19 · `sanitizer_baseline` 9 · `docs/ABI/*` 10 · `include\|src\|tests\|tools/**` · `txt/**`） |
| ✅ **已订正** | **30** | 读者现在按引用去查**查得到**（逐处实测命中，见 §10.2） |
| ⛔ **判为历史引用 · 故意不改** | **21** | **D 轴**（自述行号以某 commit 为准）**且 W=True**（写下时正确）⇒ **不许改**（逐处附证据，见 §10.3） |
| ⚠ **量具误判 · 非扑空 · 不改** | **64** | 这 64 处**根本不是「文件行号」引用**（计数 / 矩阵行 / 程序输出 / 表格序号 / 文档自指）⇒ 改了**破坏语义**（见 §10.4） |
| 另：**同句邻接死路径** | **7** | 不在 115 口径内（路径**无行号** ⇒ 普查抓不到），但读者同样打不开 ⇒ 一并订正（§10.2 表 B） |
| ⇒ **文本改动合计** | **37 处 / 11 个被引文档**（+ 本登记册追加 §10） | |

**全仓扑空实测（`HEAD = da881e8` 工作树）**：**335 → 305**（−30）· 引用总数 5052 → 5054（+2 = 本次订正文本自带的新引用）。

⚠ **与本报告 §0 的数字为何不同**：§0 的「3889 / 171」取自 base pin `4b90171`；此后 **裁定 185（疲劳族批 C）已落盘**（`da881e8`）
⇒ ⇒ 全仓引用增至 5054、扑空增至 335 ⇒ **本轮以 HEAD 实测为准**（§10.5 有前后两次数）。

### 10.1 本轮实际执行的三轴判据（裁定 184 §5.2）+ 一条新增判据

| 轴 | 本轮怎么判 | 实测依据 |
|---|---|---|
| **W** | 目标文件在**文档自述基准 commit**（无自述 ⇒ 取该文档**最后一次改动的 commit**）处**是否存在 / 行号是否越界** | `git show <base>:<path>`（`build/_hlref_oob/waxis.py`） |
| **D** | 文档**自述**「全部行号以某 commit / 工作区快照 / 提交态 X 为准」 | 逐份扫文首 40 行（`build/_hlref_oob/dl.py`） |
| **M** | 行号是**断言对象**（claim）还是**定位指针**（locator） | 逐处人读 |
| **＋ 非引用**（本轮新增） | 该 `行 N` **根本不是文件行号** ⇒ 改它就是**改错东西** | 逐处人读 + 实测（§10.4） |

⚠ **W=False ⇒ 必订正（D 轴不保护）**：写下时就指错 ⇒ 它从来不是对过去的忠实记录。
⚠ **W=True ∧ D=是 ⇒ 不许改**：历史引用 ⇒ 只登记（§10.3）。
⚠ **W=True ∧ D=否 ⇒ 订正定位器**：结论不动，只把指针指对。

### 10.2 表 A · 已订正（**30 处**）—— 逐处：原文 · 判定 · 订正后 · 复现命令

> **复现命令的统一形式**：
> ① **改前原文** = `git show HEAD:<文档> | sed -n '<行号>p'`（`HEAD` 仍是改前态）；
> ② **改后实测** = `sed -n '<行号>p' <目标文件>`（**必须命中**下表所列内容）。

| # | 文件:行 | 引用原文（改前） | 现状判定 | 订正后 | 复现命令（②） |
|---:|---|---|---|---|---|
| 1 | `callback_fault_outlet.md:50` | `docs/ABI/XF_0.1.0-abi.txt:2040` | **A1 文件不存在**（0.1.0 基线已被 0.2.0 取代） | `docs/ABI/XF_0.2.0-abi.txt:2077`（`FN` 行含 `XfBlockSolveFn solve` 形参 ⇒ **名字形式**） | `sed -n '2077p' docs/ABI/XF_0.2.0-abi.txt` |
| 2 | `callback_fault_outlet.md:138` | `docs/ABI/XF_0.1.0-abi.txt:2040` | 同上 | 同上（并注明旧基线已被取代） | 同上 |
| 3 | `coupled_partial_field.md:23` | `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | **A1 文件不存在** | `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | `sed -n '89p' docs/ABI/XF_0.2.0-typedef-prose.txt` |
| 4 | `coupled_partial_field.md:253` | 同上 | **A1** | 同上 | 同上 |
| 5 | `coupled_partial_field.md:367` | 同上 | **A1** | 同上（逐字为 `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`） | 同上 |
| 6 | `coupled_partial_field.md:397` | 同上 | **A1** | 同上 | 同上 |
| 7 | `solver_fault_outlet.md:19` | `src/Solver/Convergence/Stub.cpp:38-42` | **A3 歧义**（该桩文件已删除 ⇒ 只剩同名 `Stub.cpp` 候选 37 个） | `src/Solver/Convergence/Convergence.cpp:595`（`XfSolver_AskFault`）+ ⚠「rev3 起已是真实现」 | `sed -n '595p' src/Solver/Convergence/Convergence.cpp` |
| 8 | `solver_fault_outlet.md:45` | 同上（+ 姊妹入口 `:44-48` / `:50-54`） | **A3** | `:595` / `:618`（`NextAction`）/ `:649`（`FaultText`） | `sed -n '618p;649p' src/Solver/Convergence/Convergence.cpp` |
| 9 | `solver_fault_outlet.md:64` | `docs/ABI/XF_0.1.0-abi.txt:1927`（+ 裸 `:2015`/`:2032`） | **A1 文件不存在** | `docs/ABI/XF_0.2.0-abi.txt:1964`（`FN XfStatus XfSolver_AskFault(...)`）+ `:2052` 起（`FL structSize` / `code` / …） | `sed -n '1964p;2052p' docs/ABI/XF_0.2.0-abi.txt` |
| 10 | `solver_fault_outlet.md:109` | `Stub.cpp:50-54` | **A3 歧义** | `src/Solver/Convergence/Convergence.cpp:649`（`XfSolver_FaultText`） | `sed -n '649p' src/Solver/Convergence/Convergence.cpp` |
| 11 | `solver_fault_outlet.md:118` | `Stub.cpp:38-54` | **A3 歧义** | `:595`/`:618`/`:649` 三入口 | 同上 |
| 12 | `solver_fault_outlet.md:131` | `Stub.cpp:38-54` | **A3 歧义** | 同上 | 同上 |
| 13 | `abi_voidptr_impact.md:77` | 「行 2541」（上下文路径 = 已删除的 `docs/ABI/XF_0.1.0-abi.txt`） | **A1 文件不存在**（量具把**上下文**路径解析成目标） | 见 **表 B #B3**（句首的旧基线路径已改为「0.1.0 快照 + 现路径」） | `sed -n '1p' docs/ABI/XF_0.2.0-abi.txt` |
| 14 | `math_noconverge_scope.md:19` | `Convergence/Stub.cpp:41` | **A3 歧义**（文件已删除） | `src/Solver/Convergence/Convergence.cpp:595` | `sed -n '595p' src/Solver/Convergence/Convergence.cpp` |
| 15 | `math_noconverge_scope.md:69` | `src/Solver/Fatigue/Stub.cpp:57-61` | **A2 越界**（文件现 51 行）+ **A3 歧义** ×2（`Stub.cpp:25` / `Stub.cpp:33`） | `src/Solver/Fatigue/Fatigue.cpp:743`（`XfFatigue_Life` · ⚠ rev3 起真实现）；桩不变量 → `src/Solver/Fatigue/Stub.cpp:25`；哨兵 → `src/Solver/Fatigue/Stub.cpp:33` | `sed -n '743p' src/Solver/Fatigue/Fatigue.cpp` · `sed -n '25p;33p' src/Solver/Fatigue/Stub.cpp` |
| 16 | `math_noconverge_scope.md:70` | `src/Solver/Fluid/Stub.cpp:63-67`（+ 裸 `Stub.cpp:25`） | **A3 歧义** ×2（文件已删除） | `src/Solver/Fluid/Fluid.cpp:486`（`XfFluid_Solve` · ⚠ rev3 起真实现；`return XF_NOT_IMPLEMENTED` 在 `:507`） | `sed -n '486p;507p' src/Solver/Fluid/Fluid.cpp` |
| 17 | `math_noconverge_scope.md:73` | `src/Solver/Convergence/Stub.cpp:38-42` | **A3 歧义**（文件已删除） | `src/Solver/Convergence/Convergence.cpp:595` | `sed -n '595p' src/Solver/Convergence/Convergence.cpp` |
| 18 | `g15_pm001_ledger.md:114` | `src/Solver/Analysis/Stub.cpp:39-43`（+ 裸 `:42`） | **A3 歧义**（文件已删除） | `src/Solver/Analysis/Analysis.cpp:662`（`XfAnalysis_Create` · ⚠ rev3 起真实现） | `sed -n '662p' src/Solver/Analysis/Analysis.cpp` |
| 19 | `g15_pm001_ledger.md:126` | `src/Solver/Spectral/Stub.cpp:45-49`（+ 裸 `:48`） | **A3 歧义**（文件已删除） | `src/Solver/Spectral/Spectral.cpp:275`（`XfSpectral_Solve`；`return XF_NOT_IMPLEMENTED` 在 `:290`） | `sed -n '275p;290p' src/Solver/Spectral/Spectral.cpp` |
| 20 | `g15_pm001_ledger.md:132` | 同上 | **A3 歧义** | 同上 | 同上 |
| 21 | `fatigue_curve_ownership.md:136` | `.\Solver\Fatigue\Stub.cpp:45`（+ 裸 `:51` / `:57`） | **A3 歧义**（**Windows 路径写法** + 缺 `src/` ⇒ 落进 37 个同名候选） | `src/Solver/Fatigue/Stub.cpp:39` / `:45`（现只剩 **2 个待桩**入口；另 3 入口已真实化 `Fatigue.cpp:743`/`:991`/`:653`） | `sed -n '39p;45p' src/Solver/Fatigue/Stub.cpp` |
| 22 | `result_structsize_audit.md:907` | `Stub.cpp:51` | **A3 歧义**（该行原指已删除的 `XfFatigue_Life` 桩） | `src/Solver/Fatigue/Fatigue.cpp:743`（⚠ rev3 起真实现 ⇒ 本条**结论已过期**） | `sed -n '743p' src/Solver/Fatigue/Fatigue.cpp` |
| 23 | `result_structsize_audit.md:423` | 「（行 174–182，第 4 问）」 | **A4 裸形不可解析** | 「（行 220–226，第 4 问在 `:225`）」＋ 引文块前缀 ` 181|` → ` 225|`（目标 = `txt/XF/22_接口先行与头文件冻结计划.md` §4） | `sed -n '220p;225p;226p' 'txt/XF/22_接口先行与头文件冻结计划.md'` |
| 24 | `contract5_l1_review.md:100` | 「（`## 14.` 在第 802 行）」 | **A4 裸形不可解析**（量具把上下文解析到 `Status.h` ⇒ 假「越界」） | 「（`## 14.` 在 `txt/XF/03_数学与数值内核设计.md:802`）」 | `sed -n '802p' 'txt/XF/03_数学与数值内核设计.md'` |
| 25 | `ilu_negpivot.md:43` | `run_output.txt:111` | **A1 文件不存在**（运行产物 ⇒ 不入仓） | **删除该路径**（保留「该文自己的原始输出印的是 oracle 的 **M**」这一事实断言） | `ls build/ilu_probe/run_output.txt`（仓内无 ⇒ 事实为「不入仓」） |
| 26 | `fatigue_family_wiring.md:418` | `include/XF/Post/Result.h:302-331`（+ 裸 `:42-47` / `(:237-242)` / `(:251-257)`） | **A2 越界**（**W=False**：该行在自述基准 `d8e15cb` 处就是越界 ⇒ Result.h 当时仅 224 行） | `include/XF/Solver/CycleSpectrum.h:144-173`（⚠ **2026-10-22 rev1 起自 L9 `Post/Result.h` 下沉到 L8** · 裁定 138 方案 (a)）；枚举 `:69-74` / `:83-89`；头注 `:21` | `sed -n '144p;173p;69p;74p;83p;89p;21p' include/XF/Solver/CycleSpectrum.h` |
| 27 | `fatigue_family_wiring.md:446` | `include/XF/Post/Result.h:302` | **A2 越界**（W=False，同上） | `include/XF/Solver/CycleSpectrum.h:144` + ⚠「依赖冲突已消解（**结论**订正留待 `DOC-LINE-REF-STALE`）」 | `sed -n '144p' include/XF/Solver/CycleSpectrum.h` |

> ⚠ **27 行 ↔ 30 处**：第 **15** 行（`math_noconverge_scope.md:69`）一行含 **3 处**引用（`:57-61` + 裸 `Stub.cpp:25` + 裸 `Stub.cpp:33`）、
> 第 **16** 行（`math_noconverge_scope.md:70`）一行含 **2 处**（`Fluid/Stub.cpp:63-67` + 裸 `Stub.cpp:25`）⇒ **27 行 = 30 处引用**。

#### 表 B · 同句邻接死路径（**7 处** · 不在 115 口径内：路径**无行号** ⇒ 普查抓不到，但读者同样打不开）

| # | 文件:行 | 引用原文 | 判定 | 订正后 | 复现命令 |
|---:|---|---|---|---|---|
| B1 | `solver_fault_outlet.md:63` | 「基线 `docs/ABI/XF_0.1.0-abi.txt`（…版本 `0.1.0` 见 `include/XF/XF.h:39/44/46`）」 | **A1 死路径**（且版本宏行号已漂） | `docs/ABI/XF_0.2.0-abi.txt`（版本 `0.2.0` 见 `include/XF/XF.h:39/51/53`） | `sed -n '39p;51p;53p' include/XF/XF.h` |
| B2 | `solver_fault_outlet.md:120` | 「在 `src/Solver/Convergence/Stub.cpp` 的桩被真实化」 | **A3 死路径** | 「在 `src/Solver/Convergence/` 的旧桩被真实化（⚠ rev3 起已是真实现 `Convergence.cpp:595`/`:618`/`:649`）」 | 同 #7 |
| B3 | `abi_voidptr_impact.md:75` | 「实测快照构成（`docs/ABI/XF_0.1.0-abi.txt`，2541 行）」 | **A1 死路径** | 「（**0.1.0 快照** · 2541 行；⚠ **该基线文件已不在仓内**，现行为 `docs/ABI/XF_0.2.0-abi.txt`）」 | `ls docs/ABI/`（只有 5 份 0.2.0 基线） |
| B4 | `ilu_negpivot.md:44` | 「（`run_output.txt` 详表）」 | **A1 死路径** | 「（同文详表）」 | 同 #25 |
| B5 | `coupled_partial_field.md:45` | 「`grep -n 'XfBlockSolveFn' docs/ABI/XF_0.1.0-typedef-prose.txt` \| `:95`」 | **A1 死路径** | 路径 → `XF_0.2.0-typedef-prose.txt`，行号 → `:89` | `sed -n '89p' docs/ABI/XF_0.2.0-typedef-prose.txt` |
| B6 | `coupled_partial_field.md:371` | 「`docs/ABI/XF_0.1.0-typedef-prose.txt` 用 `tools/typedef_prose.py --accept` 重基线」 | **A1 死路径** | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `ls docs/ABI/` |
| B7 | `coupled_partial_field.md:446` | 「\| 15 \| `docs/ABI/XF_0.1.0-typedef-prose.txt` \|」 | **A1 死路径** | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `ls docs/ABI/` |

### 10.3 表 C · 判为**历史引用**而**故意没改**（**21 处** · D 轴）

⚠ 判据：**D 轴**（文档**自述**行号以某 commit 为准）**且 W=True**（写下时该引用正确）⇒ **不许改**（改了就抹掉「当时核过、后来漂了」这条考古线索）。
⚠ **本报告 §9 第 9 条**的「登记 ≠ 豁免」在此仍然成立：它们**已过期**（读者按 HEAD 查不到）⇒ 属 `DOC-LINE-REF-STALE` 的料。

| # | 文件:行 | 引用原文 | D 轴自述（实测原文） | W 实测（写入时正确） |
|---:|---|---|---|---|
| C1 | `fatigue_family_wiring.md:154` | `src/Solver/Fatigue/Stub.cpp:51-55` | L5「全部行号均以该 commit 的**工作区快照**为准」· base `d8e15cb` | `git show d8e15cb:src/Solver/Fatigue/Stub.cpp` = **77 行** ⇒ `:51-55` 有效 |
| C2 | `fatigue_family_wiring.md:155` | `:57-61` | 同上 | 同上（`:57-61` 有效） |
| C3 | `fatigue_family_wiring.md:156` | `:63-68` | 同上 | 同上 |
| C4 | `fatigue_family_wiring.md:157` | `:70-75` | 同上 | 同上 |
| C5 | `fatigue_family_wiring.md:531` | `Stub.cpp:6` | 同上 | 同上（`:6` = 盒式头「职责」行，77 行文件内有效） |
| C6 | `fatigue_curve_channel.md:17` | `src/Solver/Fatigue/Stub.cpp:45-55` | L9「**行号口径**：本报告所有行号取自上述基线」＋ L4「**取证基线** … HEAD = `13b3883`」 | `git show 13b3883:src/Solver/Fatigue/Stub.cpp` 有效 ⇒ **W=True** |
| C7 | `fatigue_curve_channel.md:244` | 同上 | 同上 | 同上 |
| C8 | `fatigue_curve_channel.md:364` | `:57-61` | 同上 | 同上（引用的桩文本逐字命中） |
| C9 | `fatigue_curve_channel.md:400` | `Stub.cpp:45-55` | 同上 | 同上 |
| C10 | `fatigue_curve_channel.md:597` | `Stub.cpp:45-55` | 同上 | 同上 |
| C11 | `fatigue_curve_channel.md:599` | `Stub.cpp:57-61` | 同上 | 同上 |
| C12 | `fatigue_curve_channel.md:635` | `src/Solver/Fatigue/Stub.cpp:45-55` | 同上 | 同上 |
| C13 | `fatigue_curve_channel.md:571` | `abi.txt:2169` | 同上 | `git show 13b3883:docs/ABI/XF_0.2.0-abi.txt \| sed -n '2169p'` = **`FN XfStatus XfFatigue_Life(...)`** ⇒ **W=True**（路径为简称，基线处可定位） |
| C14 | `fatigue_family_ruling_candidates.md:268` | `src/Solver/Fatigue/Stub.cpp:70` | L13「行号基准 = commit `e859696`」＋ L5「已按 `e859696` 逐条复核」 | `git show e859696:src/Solver/Fatigue/Stub.cpp` 有效 ⇒ **W=True** |
| C15 | `abi_number_consistency_audit.md:392` | `include/XF/Post/Result.h:349` | L20「本报告所有「路径:行号」= **提交态 `3505de8`** 的行号」 | `git show 3505de8:include/XF/Post/Result.h` 该行有效 ⇒ **W=True** |
| C16 | `abi_enum_comment_stale_refs.md:112` | 「第 2050 行」（目标是 **ABI 基线文件**行，非 `Convergence.h`） | L7「本报告全部行号均以该 commit 的工作树内容为准」· base `cd0a2868` | `git show cd0a2868:docs/ABI/XF_0.2.0-abi.txt \| sed -n '2050p'` = `XF_CMODE_NO_TRANSFER = 5 ///< 无接触力传递…` ⇒ **逐字命中该断言** ⇒ **W=True**（量具把它误解析到 `Convergence.h` ⇒ 假「越界」） |
| C17 | `abi_enum_comment_stale_refs.md:251` | 同上 | 同上 | 同上 |
| C18–C21 | `ruling_renumber_map.md:9`（×2）· `:10`（×2） | 「行 11 / 629 / 1704 / 1787」（= `D-10` 的台账行号） | L5「基准 commit：`80a9d34`（裁定 178）· 台账行数**不变** ⇒ 91 处 `D-10:<行号>` 引用不漂移」 | **按设计**记录台账行号（审计轨 ⇒ 同 `BREAKING-CHANGES.md` 的口径）⇒ **不许改** |

### 10.4 表 D · **量具误判 · 非扑空** ⇒ **不改**（**64 处**）

⚠ 这 64 处**不是「文件行号」引用** ⇒ 「订正」它们 = **改错东西**（会把计数改成行号、把矩阵行改成文件行）。
⚠ 普查的 A4 桶（裸形）**误判率 64/115 = 56 %** ⇒ 见 §10.6 第 4 条（工具口径建议）。

| 组 | 处数 | 形态 | 实例（实测） |
|---|---:|---|---|
| D1 **计数 / 百分数 / 字符数** | **14** | 「新增行 12 条」「续行 394」「码行 14」「最长行 120 字符」「行 100 %」 | `abi_voidptr_impact.md:334/337`（各 2 处）· `abi_number_consistency_audit.md:196/197/376` · `coupled_partial_field.md:347` · `deadopts_selftest.md:117/120` · `faulttext_status_design.md:26` · `matrix_outcol_policy.md:130/299/343` |
| D2 **矩阵行 / 图论行号** | **13** | 「A 的**第 0 行** · B 的第 0 列」「对称展开后行 1 = {0,1,2}」 | `dense_contract_cases_v1.md:23/225/517/526` · `dense_impl_design.md:711` · `order_bw_independent.md:99/103/107(×2)/108/111(×2)` · `Ordering.amd-fixed.cpp:433` |
| D3 **程序输出块 / 代码块内字面量** | **22** | 脚本输出、grep 输出、探针 print 文案 | `determinism_selftest.md:685/691/698/862/863` · `ordering_symgraph_fix.md:298/303/310/316/323/328/344` · `heat_noconverge_class.md:341/342/343/344/429(×2)`（`build/hn_fix.py` 输出）· `l8_fault_writeback_scope.md:456/457`（grep 输出块）· `convergence_rule_gaps.md:412`（§10.3 自证脚本输出块，且该文档 L9 声明行号以脚本运行时刻为准）· `matrix_outcol_policy.md:435`（`空续行 0` = 探针输出） |
| D4 **自测样例输出（临时目录夹具 · 不入仓）** | **8** | `include/XF/Core/Demo.h:11` · `src/Core/Demo/Demo.cpp:10` 等 | `deadopts_selftest.md:80/81/82`（块首已写明「样本落在**系统临时目录**…跑完即删」）· `ghostapi_selftest.md:95/96/97/98/99`（块首已写明「违规样本树（系统临时目录，跑完即删）」） |
| D5 **表格序号 / 文档自指 / 上下文可解析且实测正确** | **5** | 「§3 表第 63 行」（= 该表**序号** 63）·「见第 3 行备注」（= 表内第 3 行）·「行 201 / 516–517」（= `tools/deadopts.py`） | `result_structsize_audit.md:881`（该行即 `\| 63 \| XfMatlState \|`）· `solver_seg_table_reconcile.md:73` · `result_structsize_audit.md:504`（实测 `tools/deadopts.py:201` = `ABI_SIZE_FIELD = "structSize"`）· `:505`（`tools/abi_ptr.py:37-40`）· `ilu_sym_gate_impl.md:213`（实测 `tests/Unit/Linalg/TestPrecond.cpp:43` = `依赖:` 行） |
| D6 **量具无法解析的目标**（人可定位） | **2** | 「`.gitignore` 第 4 行」·「裁定 81 ⇒ 行 2079」 | `amg_iso48_anchor.md:379`（实测 `.gitignore:4` = `build/` ⇒ 正确；量具不解析**无扩展名**文件）· `amg_iso48_anchor.md:404`（实测 `D-10-dense-rulings.md:2079` = `## 裁定 81` ⇒ 正确；量具把上下文误解析到 `Precond.h` ⇒ 假「越界」） |
| **合计** | **64** | | 与 §10.0 的「量具误判 64」自洽 |

### 10.5 改后重跑（**闭环**：登记 → 订正 → 复核）

```bash
# ① 普查重跑（与本节同口径；PIN = HEAD ⇒ 读数对工作树漂移免疫）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  XF_AUDIT_PIN=HEAD XF_AUDIT_OUT=/mnt/e/MiniMax/XF/build/_hlref_oob \
  python3 build/_hlref_oob/audit.py"

# ② 逐处订正实测复核（30 处订正后的定位是否真的命中）⇒ 期望全 OK
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && bash build/_hlref_oob/verify.sh"

# ③ 分类汇总（115 = 已订正 30 + 历史引用 21 + 量具误判 64）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/_hlref_oob/classify.py"

# ④ 四道门禁 + 队列校验（期望全 rc=0）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && bash build/_hlref_oob/gates.sh"
```

| 指标 | 改前（HEAD `da881e8` 工作树） | 改后 | Δ |
|---|---:|---:|---:|
| 全仓引用总数 | 5052 | 5054 | +2（订正文本自带新引用） |
| **全仓扑空**（NOFILE+OOB+AMBIG+NOPATH） | **335** | **305** | **−30** |
| ├ NOFILE（目标文件不存在） | 64 | 55 | −9 |
| ├ OOB（行号越界） | 101 | 97 | −4 |
| ├ AMBIG（同名路径歧义） | 63 | 47 | −16 |
| └ NOPATH（裸形不可解析） | 107 | 106 | −1 |
| **本项可写面扑空** | **115** | **85** | **−30** |
| 门禁 | — | `prose_matrix_check` / `plancheck` / `lint` / `enccheck` / `dispatch --check` **全 rc=0** | — |

⚠ **未动的两类面**（**不在本项写面** ⇒ 只登记）：
① `docs/DEFECTS/D-10-dense-rulings.md` **19 处**（裁定台账 ⇒ 归 `DOC-LINE-REF-DAXIS-RECHECK` 的 owns）；
② `docs/DEFECTS/evidence/sanitizer_baseline.md` **9 处**（归在途项 `SANITIZER-CONFIG` 的 owns）。
⇒ 二者的订正手法与 §10.2 完全同构（旧基线 → 0.2.0 / 歧义 → 带目录 / 裸形 → 补路径），**建议由各自 owner 同批套用**。

### 10.6 仍存疑 / 交回负责人的点

1. ⚠ **「D 轴」的边界尚未定义死**：本轮把 **6 份有「自述行号以某 commit 为准」的文档**（`fatigue_family_wiring` · `fatigue_curve_channel` · `fatigue_family_ruling_candidates` · `abi_number_consistency_audit` · `abi_enum_comment_stale_refs` · `ruling_renumber_map`）判为 D=是 ⇒ 不改。
   但另有 **6 份文档只写了「工作区有并行写者…本报告行号以**成稿时刻**为准」**（`heat_noconverge_class` · `math_noconverge_scope` · `solver_fault_outlet` · `l8_fault_writeback_scope` · `convergence_rule_gaps` · `g15_pm001_ledger`）⇒ **口径上它们也像 D 轴**，本轮按「**W=False**（写下时就已失效）」判为**必订正** ⇒ ⇒ **若负责人裁定「成稿时刻型声明也算 D 轴」，本轮 §10.2 的 #7–#22（16 处）应回退** ⇒ **请裁定**。
2. ⚠ **「桩 → 真实现」类的结论已过期**：`Convergence` / `Analysis` / `Spectral` / `Fluid` / `Fatigue` 五族在裁定 164/185 后**已真实化** ⇒ 相关文档里「实现是恒返 `XF_NOT_IMPLEMENTED` 的桩 ⇒ 通道尚未落地」的**结论**已不成立 ⇒ 本轮**只订正定位器**、并逐处加了 ⚠ 标注（未改结论）⇒ **结论订正属 `DOC-LINE-REF-STALE`**。
3. ⚠ **裁定台账里的旧基线路径仍在**：`docs/DEFECTS/D-*.md`（`D-04:143` · `D-05:101` · `D-10` 多处）· `docs/DEFECTS/adr_draft_d04_d06.md:44/126` 仍写 `docs/ABI/XF_0.1.0-abi.txt`（**该文件 2026-10-21 起已不存在**）⇒ 这些是**裁定链的历史陈述**（如「2466 条，已入库打 tag」）⇒ **未改** ⇒ 若要改，须由负责人决定「历史陈述保留原值 + 加时点注记」的口径（与 §5.4 一致）。
4. ⚠ **普查工具的 A4 桶需要收紧**：本轮实测 **裸形误判 64/115 = 56 %** ⇒ 「第 N 行 / 行 N」在中文里**绝大多数不是文件行号**（是计数 / 矩阵行 / 程序输出）⇒ 建议 A4 只认「**同句给出可解析路径**」的形态，其余进 `REVIEW`（人工）⇒ 否则下一轮（`DOC-LINE-REF-STALE`）会重复踩同一批误判。
5. ⚠ **本登记册自身的 126 处「扑空」是故意留着的**（表 A1–A4 登记的正是扑空处本身）⇒ **不改**（改了就把登记抹掉）；改后它们仍会被量具报为扑空 ⇒ **下一轮工具口径应排除本文件**（`AUDIT_TRACK` 同款处理）。
6. ⚠ **时点性**：本节全部行号读数取自 **`da881e8` 的 commit blob**（`git show`）⇒ 若 `include/XF/Solver/Fatigue.h` 等在途头再落盘，§10.2 的行号需重锚（重跑命令见 §10.5 ①，只改 `XF_AUDIT_PIN`）。



## 11. 订正执行记录 —— `DOC-LINE-REF-STALE` **批 1**（两个目标头：`Fatigue.h` / `Status.h`）

> **性质**：**批 1 订正取证**（不是第二张登记表）⇒ 依裁定 184 约定「订正后重跑并附于原文件下、**不另起新文件**」。
> **基准 commit**：`9ac4405`（`master`；观测 2026-10-24，WSL / Ubuntu-26.04）⇒ 目标头 `Fatigue.h` **504** 行 · `Status.h` **318** 行，**工作树 blob == HEAD blob**（`git hash-object` 核对 ⇒ 读数对工作树漂移免疫）。
> **写面**：**仅本文件（追加，不覆盖）** ⇒ **未改**任何被引文档 / 公共头 / 源文件 ⇒ ⇒ **本批只出「实测候选集 + 判定依据 + 复现命令」**，**实际改写待写面授权**（§11.4 第 1 条）。
> **暂存脚本**（`build/` 已 gitignore ⇒ 不进仓）：`build/_hlref_stale/{audit.py,analyze.py,mksec11.py,verify.py}`。

### 11.0 一句话结论

| 桶 | `Fatigue.h` | `Status.h` | 合计 | 本批处置 |
|---|---:|---:|---:|---|
| B1-自始误引 | 99 | 41 | 140 | **必订正**（给实测候选集 + 判定依据） |
| B2-活指针漂移 | 78 | 63 | 141 | **只订正定位器**（结论不动） |
| B3-历史引用（D/M/审计轨） | 26 | 1 | 27 | **不许改**（D 轴 / 审计轨 ⇒ 只登记） |
| B4-公共面待窗口 | 0 | 0 | 0 | **不许改**（公共面 ⇒ 留待合批窗口） |
| B5-代码面待窗口 | 3 | 10 | 13 | 只登记（`src/`/`tests/`/`tools/` ⇒ 源码路权窗口） |
| B6-决策链/台账（只登记） | 16 | 41 | 57 | 只登记（台账 / 队列 ⇒ 负责人路权 + 决策链不可篡改） |
| B0-越界（扑空类·OOB 项已处理） | 3 | 3 | 6 | 只登记（扑空类已由 `DOC-LINE-REF-OOB` 收口） |
| B7-疑似漂移（待人工判读） | 42 | 16 | 58 | 只登记（证据弱 ⇒ 未下结论） |
| B8-未能独立验证（纯定位器） | 74 | 50 | 124 | 只登记（**本仓最大盲区**） |
| B9-当前正确（无需订正） | 13 | 79 | 92 | 不动作 |
| **合计** | **354** | **304** | **658** | —— |

⇒ **订正族 = 自始误引 + 活指针漂移 = 140 + 141 = 281 处**（`Fatigue.h` 177 处 · `Status.h` 104 处）⇒ ⇒ **压缩为 150 组**（按 `(目标头, 断言文本)` 聚合：同一断言在同一头里的订正值**必然相同**）⇒ 每组给出：实测候选行号集 + 唯一性 + 形态候选 + 引用点清单 + 复现命令。

⇒ **组级唯一性（实测）**：`Fatigue.h` **29** 精化唯一 / **32** 原始唯一 / **25** 待择一；`Status.h` **14** / **47** / **3** ⇒ ⇒ **合计 122/150 组（81.3 %）可机械定位**，余 **28 组 / 72 处引用点须人工择一**。

⚠ **与题面「128 / 111」的差异（数字三件套）**：题面数 = 裁定 184 普查（**pin `4b90171`**，2026-10-22，仅「陈旧」族）⇒ 复算 = §11.6 ①（换 `XF_AUDIT_PIN=4b90171`）；本批数 = **实测**（**pin `9ac4405`** = HEAD，同口径）⇒ 复算 = §11.6 ①；**归因（实测）**：`Fatigue.h` 普查后**改了 3 次**（行数 **307 → 459 → 504**）⇒ 旧行号**集体下移** ⇒ 活指针漂移增多；头新增可断言行 ⇒ 候选集变多；引用这两个头的文档涨到 **56** 份 ⇒ 绝对值必变。

### 11.1 本批判据（沿用裁定 184 §5.2 三轴 + 两条本批新增）

| 轴 | 本批怎么判 | 实测依据 |
|---|---|---|
| **W** | 目标头在**文档基准 commit**（自述则取自述，否则取该文档**最后一次改动的 commit**）处，被引行**是否含断言** ⇒ W=False ⇒ **自始误引**；W=True ⇒ **活指针漂移** | `git show <base>:<target>` 接 `sed -n '<行号>p'`（`verify.py`） |
| **D** | 文档**自述**「全部行号以某 commit / 工作区快照为准」⇒ **历史引用** ⇒ **不许改** | 逐份扫全文（`declares_line_baseline()`） |
| **M** | 行号是**断言对象**（claim）还是**定位指针**（locator）⇒ 决定「漂移后改什么」 | 逐处人读（表内「判定」列） |
| **＋新增①** | 引用**所在文件**落在 `include/**` ⇒ **公共面** ⇒ 本批不动 | `doc` 前缀判定 |
| **＋新增②** | 落在 `src/` `tests/` `tools/` ⇒ **代码面**（他人路权）；落在 `docs/DEFECTS/D-*.md` / `docs/BACKLOG/queue.json` / `docs/BREAKING-CHANGES.md` ⇒ **决策链 / 台账** ⇒ 只登记 | `doc` 前缀判定 |

⚠ **边界（三条）**：① **候选集 = 断言文本在该头的全部出现行**（实测）⇒ 是**定位候选**、**不是**「语义正确的行」⇒ 标识符类断言的候选里**散文提及 / 表格提及**与**声明行**同权 ⇒ **非「唯一解」处必须人工择一**；② **「唯一解」只给机械可证的**（候选集恰好 1 行）⇒ 候选集 > 1 行时另给「**形态候选**」= 含 `<标识符>(` 的行（实测）⇒ 唯一 ⇒ **强提示**，**仍须人工确认**；③ **登记表自身**：本报告 §0 / §5.4 引了别的文档的「行号以某 commit 为准」声明原文 ⇒ **D 轴检测器自指命中**（量具假阳性）⇒ 本报告自身行号按**登记册快照**处理 ⇒ **只登记、不改**。

### 11.2 订正表（两个目标头）

> **列义**：`候选行号` = 断言文本在目标头**全部**出现行（实测）· `唯一性` = 候选集大小 · `形态候选` = 含 `<标识符>(` 的行 · `引用点` = 被引位置（文档:行 · 旧引用）· `复现命令` = 候选行实测（`sed -n`）。

#### `include/XF/Solver/Fatigue.h` —— 订正族 **177 处 / 86 组**

| # | 判定（处数） | 断言（逐字·实测） | 候选行号（HEAD 实测） | 精化候选（引文求交） | 唯一性 | 形态候选 | 引用点（文档:行 · 旧引用 · W 轴基准） | 复现命令（候选实测） |
|---:|---|---|---|---|---|---|---|---|
| 1 | B2×1 | `*不是错误**` | 425,486 | — | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:44` · `Fatigue.h:217-218` · base `4f6da37` | `sed -n '425;486p' include/XF/Solver/Fatigue.h` |
| 2 | B2×1 | `*不是错误**：外推段本就不该用` | 425 | 425 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:128` · `Solver/Fatigue.h:203` · base `df923f1` | `sed -n '425p' include/XF/Solver/Fatigue.h` |
| 3 | B2×1 | `*宿主若要 Goodman 须显式选**（`cfg->meanStress = XF_MEAN_GOODMAN`` | 278 | 278 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_adr_default_conflict.md:82` · `Fatigue.h:29` · base `43be5e9` | `sed -n '278p' include/XF/Solver/Fatigue.h` |
| 4 | B2×1 | `*纯注释**：接口/结构体/枚举/宏一字未改` | 51 | 51 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:33` · `Fatigue.h:36-46` · base `4f6da37` | `sed -n '51p' include/XF/Solver/Fatigue.h` |
| 5 | B1×2 | `@brief 注册材料疲劳曲线（进程级，一次性）` | 287 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:120` · `Fatigue.h:141` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:120` · `Fatigue.h:151` · base `2b00e3f` | `sed -n '287p' include/XF/Solver/Fatigue.h` |
| 6 | B2×1 | `@param[out]` | 272,308,326,392,393,422,423 | 272 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/result_structsize_audit.md:147` · `Fatigue.h:203` · base `2b00e3f` | `sed -n '272;308;326;392;393;422;423p' include/XF/Solver/Fatigue.h` |
| 7 | B1×2 | `@param[out] result` | 326 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/result_structsize_audit.md:359` · `Fatigue.h:203` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:359` · `Fatigue.h:194` · base `2b00e3f` | `sed -n '326p' include/XF/Solver/Fatigue.h` |
| 8 | B1×7 | `@return` | 103,273,291,309,328,394,424,460 | — | 8 选 1 | — | `docs/DEFECTS/evidence/l8_ctx_source_design.md:491` · `Fatigue.h:165` · base `181bc97`<br>`docs/DEFECTS/evidence/l8_fam_write_scope.md:108` · `Solver/Fatigue.h:165` · base `7ecbb41`<br>`docs/DEFECTS/evidence/math_noconverge_scope.md:49` · `Fatigue.h:228-231` · base `2b00e3f`<br>`docs/DEFECTS/evidence/math_noconverge_scope.md:49` · `行 222` · base `2b00e3f`<br>`docs/DEFECTS/evidence/solver_fault_outlet.md:132` · `Fatigue.h:165` · base `2b00e3f`<br>`docs/DEFECTS/evidence/solver_fault_outlet.md:132` · `Fatigue.h:222` · base `2b00e3f`<br>`docs/DEFECTS/evidence/solver_fault_outlet.md:132` · `Fatigue.h:237-238` · base `2b00e3f` | `sed -n '103;273;291;309;328;394;424;460p' include/XF/Solver/Fatigue.h` |
| 9 | B1×4 · B2×3 | `@warning` | 374,377,405,407 | 374 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling.md:123` · `Fatigue.h:180-181` · base `992c882`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:681` · `Fatigue.h:23-25` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:804` · `Fatigue.h:180-181` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:804` · `Fatigue.h:23-25` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:45` · `Fatigue.h:180-181` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:655` · `Fatigue.h:180-181` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:674` · `Fatigue.h:180-181` · base `4f6da37` | `sed -n '374;377;405;407p' include/XF/Solver/Fatigue.h` |
| 10 | B1×1 | `AskCurve` | 43,301,318,452 | 43,452 | 4 选 1 | 301、318 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:17` · `Fatigue.h:154` · base `7ecbb41` | `sed -n '43;301;318;452p' include/XF/Solver/Fatigue.h` |
| 11 | B1×3 | `Defaults` | 43,107,284,450,461 | 43,107,284,450,461 | 5 选 1 | 284（唯一 ⇒ 强提示） | `docs/DEFECTS/evidence/fatigue_curve_channel.md:126` · `Fatigue.h:138` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:512` · `Fatigue.h:133` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:327` · `Fatigue.h:151` · base `a8624bf` | `sed -n '43;107;284;450;461p' include/XF/Solver/Fatigue.h` |
| 12 | B2×1 | `Miner 累积损伤` | 45,247,417 | 247 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_result_struct_design.md:332` · `Fatigue.h:141` · base `a8624bf` | `sed -n '45;247;417p' include/XF/Solver/Fatigue.h` |
| 13 | B1×3 · B2×5 | `XF_BAD_PARAM` | 273,291,292,293,309,328,357,367,394,395,424,450… | — | 20 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:189` · `Fatigue.h:145-146` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:189` · `Fatigue.h:160-161` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:222` · `Fatigue.h:241-242` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:467` · `Fatigue.h:196-197` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:275` · `Fatigue.h:288-289` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:277` · `Fatigue.h:288` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:525` · `Fatigue.h:288-289` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:527` · `Fatigue.h:288` · base `a8624bf` | `sed -n '273;291;292;293;309;328;357;367;394;395;424;450p' include/XF/Solver/Fatigue.h` |
| 14 | B1×2 · B2×1 | `XF_MATH_DOMAIN` | 51,114,425,434,455,486 | — | 6 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:263` · `Fatigue.h:212` · base `2b00e3f`<br>`docs/DEFECTS/evidence/g14_b_class_plan.md:126` · `Fatigue.h:203` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:529` · `Fatigue.h:293-295` · base `a8624bf` | `sed -n '51;114;425;434;455;486p' include/XF/Solver/Fatigue.h` |
| 15 | B1×3 | `XF_MATH_NO_CONVERGE` | 483 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g15_pm001_ledger.md:171` · `Fatigue.h:165` · base `2b00e3f`<br>`docs/DEFECTS/evidence/l8_fault_writeback_scope.md:414` · `include/XF/Solver/Fatigue.h:244` · base `658466c`<br>`docs/DEFECTS/evidence/math_noconverge_scope.md:17` · `Fatigue.h:165` · base `2b00e3f` | `sed -n '483p' include/XF/Solver/Fatigue.h` |
| 16 | B2×1 | `XF_MEAN_GOODMAN` | 162,278,348 | — | 3 选 1 | — | `docs/DEFECTS/evidence/fatigue_adr_default_conflict.md:216` · `Fatigue.h:141` · base `43be5e9` | `sed -n '162;278;348p' include/XF/Solver/Fatigue.h` |
| 17 | B2×1 | `XF_MEAN_NONE = 0` | 159 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_result_struct_design.md:327` · `Fatigue.h:99` · base `a8624bf` | `sed -n '159p' include/XF/Solver/Fatigue.h` |
| 18 | B2×2 | `XF_MEAN_SMITH` | 154,161,329,478 | 329 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_adr_default_conflict.md:215` · `Fatigue.h:133` · base `43be5e9`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:715` · `Fatigue.h:83` · base `4f6da37` | `sed -n '154;161;329;478p' include/XF/Solver/Fatigue.h` |
| 19 | B1×5 · B2×5 | `XF_NOT_IMPLEMENTED` | 108,156,292,309,329,330,396,451,452,453,454,462… | — | 13 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:243` · `Fatigue.h:145-146` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:121` · `Fatigue.h:145-146` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:121` · `Fatigue.h:157-158` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling.md:117` · `Fatigue.h:249` · base `992c882`<br>`docs/DEFECTS/evidence/g15_pm001_ledger.md:29` · `Solver/Fatigue.h:228-231` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_adr_default_conflict.md:215` · `Fatigue.h:307` · base `43be5e9`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:649` · `Fatigue.h:249` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:276` · `Fatigue.h:290` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:526` · `Fatigue.h:290` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:833` · `Fatigue.h:290` · base `a8624bf` | `sed -n '108;156;292;309;329;330;396;451;452;453;454;462p' include/XF/Solver/Fatigue.h` |
| 20 | B2×1 | `XF_NOT_IMPLEMENTED` = 曲线未注册（MILD，可换曲线重试）或**该能力尚未落地**` | 477 | 477 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:650` · `Fatigue.h:62-69` · base `4f6da37` | `sed -n '477p' include/XF/Solver/Fatigue.h` |
| 21 | B1×1 | `XfAnalysis` | 218 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:550` · `Fatigue.h:51-55` · base `7ecbb41` | `sed -n '218p' include/XF/Solver/Fatigue.h` |
| 22 | B1×2 · B2×3 | `XfFatigueConfig` | 41,223,224,235,272,284,382,411 | — | 8 选 1 | — | `docs/DEFECTS/evidence/result_structsize_audit.md:147` · `Fatigue.h:119` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:233` · `Solver/Fatigue.h:119` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:649` · `Fatigue.h:101-113` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:711` · `Fatigue.h:101-113` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:231` · `Fatigue.h:120` · base `a8624bf` | `sed -n '41;223;224;235;272;284;382;411p' include/XF/Solver/Fatigue.h` |
| 23 | B1×3 · B2×3 | `XfFatigueCurve` | 41,80,195,196,206,289,296,303,313,318,442 | — | 11 选 1 | — | `docs/DEFECTS/evidence/hdr_line_ref_audit.md:919` · `include/XF/Solver/Fatigue.h:151` · base `4b90171`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:108` · `Fatigue.h:187` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:146` · `Fatigue.h:107` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:649` · `Fatigue.h:89-98` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:711` · `Fatigue.h:89-98` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:231` · `Fatigue.h:108` · base `a8624bf` | `sed -n '41;80;195;196;206;289;296;303;313;318;442p' include/XF/Solver/Fatigue.h` |
| 24 | B1×2 · B2×2 | `XfFatigueResult` | 24,41,72,85,172,238,239,268,327,374,383,439 | 239 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/result_structsize_audit.md:276` · `Solver/Fatigue.h:134` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:334` · `Solver/Fatigue.h:134` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:170` · `Fatigue.h:116-127` · base `7ecbb41`<br>`docs/DEFECTS/evidence/result_structsize_batch_scope.md:160` · `Solver/Fatigue.h:217` · base `2b00e3f` | `sed -n '24;41;72;85;172;238;239;268;327;374;383;439p' include/XF/Solver/Fatigue.h` |
| 25 | B1×1 · B2×2 | `XfFatigue_CriticalPlane` | 44,380,411,454 | 44 | **唯一解（精化）** | 380、411 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:634` · `Fatigue.h:223-225` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:615` · `include/XF/Solver/Fatigue.h:204-207` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:407` · `Fatigue.h:204-207` · base `4f6da37` | `sed -n '44;380;411;454p' include/XF/Solver/Fatigue.h` |
| 26 | B1×2 | `XfFatigue_Damage` | 44,63,107,441,455,462,486,493 | 455,486 | 8 选 1 | 441（唯一 ⇒ 强提示） | `docs/DEFECTS/evidence/fatigue_curve_channel.md:540` · `Fatigue.h:223-225` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_b_class_plan.md:124` · `Solver/Fatigue.h:203` · base `7ecbb41` | `sed -n '44;63;107;441;455;462;486;493p' include/XF/Solver/Fatigue.h` |
| 27 | B1×2 · B2×1 | `XfFatigue_Defaults` | 43,107,284,450,461 | 284 | **唯一解（精化）** | 284（唯一 ⇒ 强提示） | `docs/DEFECTS/evidence/fatigue_family_wiring.md:680` · `Fatigue.h:133` · base `d8e15cb`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:233` · `Solver/Fatigue.h:156` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:181` · `include/XF/Solver/Fatigue.h:151` · base `a8624bf` | `sed -n '43;107;284;450;461p' include/XF/Solver/Fatigue.h` |
| 28 | B1×1 | `XfFatigue_Defaults(XfFatigueConfig* cfg)` | 284 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/result_structsize_audit.md:147` · `Fatigue.h:156` · base `2b00e3f` | `sed -n '284p' include/XF/Solver/Fatigue.h` |
| 29 | B1×7 · B2×1 | `XfFatigue_Life` | 34,44,92,100,114,208,282,382,453,465,482,484… | 44 | **唯一解（精化）** | 282、382 | `docs/DEFECTS/evidence/fatigue_curve_channel.md:16` · `include/XF/Solver/Fatigue.h:184-185` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:633` · `Fatigue.h:184-185` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:17` · `Fatigue.h:167` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:138` · `Fatigue.h:174-175` · base `2b00e3f`<br>`docs/DEFECTS/evidence/math_noconverge_scope.md:31` · `include/XF/Solver/Fatigue.h:164-165` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:84` · `include/XF/Solver/Fatigue.h:203` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:276` · `Solver/Fatigue.h:203` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:677` · `Fatigue.h:184` · base `4f6da37` | `sed -n '34;44;92;100;114;208;282;382;453;465;482;484p' include/XF/Solver/Fatigue.h` |
| 30 | B2×1 | `XfMeanStressKind` | 40,82,158,166,227 | — | 5 选 1 | — | `docs/DEFECTS/evidence/fatigue_result_struct_design.md:328` · `Fatigue.h:98-104` · base `a8624bf` | `sed -n '40;82;158;166;227p' include/XF/Solver/Fatigue.h` |
| 31 | B1×2 | `XfStatus XfFatigue_AskCurve(const char* name, const XfFa` | 318 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:93` · `Fatigue.h:169` · base `7ecbb41`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:146` · `include/XF/Solver/Fatigue.h:187` · base `2b00e3f` | `sed -n '318p' include/XF/Solver/Fatigue.h` |
| 32 | B1×1 | `XfStatus XfFatigue_CriticalPlane(void* ctx, const XfFati` | 411 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:95` · `Fatigue.h:204-207` · base `7ecbb41` | `sed -n '411p' include/XF/Solver/Fatigue.h` |
| 33 | B1×1 | `XfStatus XfFatigue_Damage(const double* loadSpectrum, in` | 441 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:96` · `Fatigue.h:223-225` · base `7ecbb41` | `sed -n '441p' include/XF/Solver/Fatigue.h` |
| 34 | B1×1 | `XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg);` | 284 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:91` · `include/XF/Solver/Fatigue.h:138` · base `7ecbb41` | `sed -n '284p' include/XF/Solver/Fatigue.h` |
| 35 | B1×1 | `XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig` | 382 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:94` · `Fatigue.h:184-185` · base `7ecbb41` | `sed -n '382p' include/XF/Solver/Fatigue.h` |
| 36 | B1×1 | `XfStatus XfFatigue_RegisterCurve(const char* name, const` | 303 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:92` · `Fatigue.h:154` · base `7ecbb41` | `sed -n '303p' include/XF/Solver/Fatigue.h` |
| 37 | B1×1 | `[0, π)` | 400 | 400 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:411` · `Fatigue.h:200-201` · base `4f6da37` | `sed -n '400p' include/XF/Solver/Fatigue.h` |
| 38 | B2×1 | `angleSteps` | 228 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:510` · `Fatigue.h:106` · base `4f6da37` | `sed -n '228p' include/XF/Solver/Fatigue.h` |
| 39 | B1×1 · B2×1 | `const XfFatigueCurve* curve` | 303,442 | — | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:131` · `Fatigue.h:223-225` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:557` · `Fatigue.h:223-225` · base `4f6da37` | `sed -n '303;442p' include/XF/Solver/Fatigue.h` |
| 40 | B1×1 | `const char* curveName` | 383 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:539` · `Fatigue.h:184-185` · base `7ecbb41` | `sed -n '383p' include/XF/Solver/Fatigue.h` |
| 41 | B1×1 | `const double* stress` | 412 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:130` · `Fatigue.h:204-207` · base `7ecbb41` | `sed -n '412p' include/XF/Solver/Fatigue.h` |
| 42 | B1×1 | `ctx-confined` | 46 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/solver_fault_outlet.md:19` · `Fatigue.h:34` · base `2b00e3f` | `sed -n '46p' include/XF/Solver/Fatigue.h` |
| 43 | B1×2 | `curve` | 289,303,308,310,318,325,383,420,442 | 303,420,442 | 9 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:131` · `Fatigue.h:211-218` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:123` · `Fatigue.h:143-144` · base `2b00e3f` | `sed -n '289;303;308;310;318;325;383;420;442p' include/XF/Solver/Fatigue.h` |
| 44 | B1×2 · B2×2 | `curveName` | 325,383 | — | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:399` · `Fatigue.h:184-185` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:125` · `Fatigue.h:178-179` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:30` · `Fatigue.h:204-207` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:648` · `Fatigue.h:204-207` · base `7ecbb41` | `sed -n '325;383p' include/XF/Solver/Fatigue.h` |
| 45 | B2×1 | `eModulus` | 201 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:37` · `Fatigue.h:95-96` · base `4f6da37` | `sed -n '201p' include/XF/Solver/Fatigue.h` |
| 46 | B2×1 | `extrapolated` | 264 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:675` · `Fatigue.h:116-127` · base `4f6da37` | `sed -n '264p' include/XF/Solver/Fatigue.h` |
| 47 | B2×1 | `fatigueLimit` | 200,434 | 200,434 | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:382` · `Fatigue.h:94` · base `4f6da37` | `sed -n '200;434p' include/XF/Solver/Fatigue.h` |
| 48 | B2×1 | `lifeAtMax` | 246 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_result_struct_design.md:329` · `Fatigue.h:139-140` · base `a8624bf` | `sed -n '246p' include/XF/Solver/Fatigue.h` |
| 49 | B1×1 · B2×2 | `lifeMin` | 245 | 245 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:267` · `Fatigue.h:192-193` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:656` · `Fatigue.h:121-126` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:694` · `Fatigue.h:116-127` · base `4f6da37` | `sed -n '245p' include/XF/Solver/Fatigue.h` |
| 50 | B1×1 · B2×2 | `loadSpectrum` | 418,429,441 | 441 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/hdr_line_ref_audit.md:239` · `include/XF/Solver/Fatigue.h:211` · base `4b90171`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:39` · `Fatigue.h:211` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:268` · `Fatigue.h:211` · base `4f6da37` | `sed -n '418;429;441p' include/XF/Solver/Fatigue.h` |
| 51 | B2×1 | `meanStress` | 227,255,278,356,373 | 278 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:649` · `Fatigue.h:223-225` · base `4f6da37` | `sed -n '227;255;278;356;373p' include/XF/Solver/Fatigue.h` |
| 52 | B2×2 | `meanStressAvail` | 255,356,373 | — | 3 选 1 | — | `docs/DEFECTS/evidence/doc_fake_field_name.md:417` · `（include/XF/Solver/Fatigue.h:234` · base `910a9a3`<br>`docs/DEFECTS/evidence/fatigue_adr_default_conflict.md:230` · `Fatigue.h:230-234` · base `43be5e9` | `sed -n '255;356;373p' include/XF/Solver/Fatigue.h` |
| 53 | B2×1 | `normal` | 392,413 | 392 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:42` · `Fatigue.h:194-195` · base `4f6da37` | `sed -n '392;413p' include/XF/Solver/Fatigue.h` |
| 54 | B1×1 | `nuRatio` | 202 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:127` · `Fatigue.h:90-96` · base `7ecbb41` | `sed -n '202p' include/XF/Solver/Fatigue.h` |
| 55 | B1×1 | `param[2]` | 414 | 414 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:465` · `Fatigue.h:198-199` · base `4f6da37` | `sed -n '414p' include/XF/Solver/Fatigue.h` |
| 56 | B1×1 · B2×1 | `status` | 38,240 | — | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:137` · `Fatigue.h:116-127` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:38` · `Fatigue.h:116-127` · base `4f6da37` | `sed -n '38;240p' include/XF/Solver/Fatigue.h` |
| 57 | B2×1 | `stress` | 199,390,412,436 | — | 4 选 1 | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:43` · `Fatigue.h:192` · base `4f6da37` | `sed -n '199;390;412;436p' include/XF/Solver/Fatigue.h` |
| 58 | B1×3 · B2×2 | `stress[]` | 436 | 436 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:117` · `Fatigue.h:93` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_wiring.md:784` · `Fatigue.h:93` · base `d8e15cb`<br>`docs/DEFECTS/evidence/fatigue_family_wiring.md:882` · `Fatigue.h:93` · base `d8e15cb`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:35` · `Fatigue.h:93` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:134` · `Fatigue.h:93` · base `4f6da37` | `sed -n '436p' include/XF/Solver/Fatigue.h` |
| 59 | B1×6 · B2×4 | `structSize` | 85,196,216,224,239,272,289,326,473 | 239 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:129` · `Fatigue.h:90-96` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:129` · `Fatigue.h:173-181` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:170` · `Fatigue.h:180-181` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:325` · `Fatigue.h:116-127` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:354` · `include/XF/Solver/Fatigue.h:134-145` · base `2b00e3f`<br>`docs/DEFECTS/evidence/result_structsize_audit.md:904` · `Fatigue.h:134-145` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_channel.md:602` · `Fatigue.h:116-127` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:228` · `Fatigue.h:134-145` · base `a8624bf`<br>`docs/DEFECTS/evidence/fatigue_result_struct_design.md:342` · `Fatigue.h:108` · base `a8624bf`<br>`docs/DEFECTS/evidence/result_structsize_batch_scope.md:47` · `include/XF/Solver/Fatigue.h:217-218` · base `2b00e3f` | `sed -n '85;196;216;224;239;272;289;326;473p' include/XF/Solver/Fatigue.h` |
| 60 | B2×2 | `uint32_t` | 255,256,262,263 | 255 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/doc_fake_field_name.md:1007` · `include/XF/Solver/Fatigue.h:234` · base `910a9a3`<br>`txt/XF/14_疲劳与寿命设计.md:283` · `Solver/Fatigue.h:234` · base `43be5e9` | `sed -n '255;256;262;263p' include/XF/Solver/Fatigue.h` |
| 61 | B2×1 | `useFpm` | 233 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:657` · `Fatigue.h:106-111` · base `4f6da37` | `sed -n '233p' include/XF/Solver/Fatigue.h` |
| 62 | B1×1 · B2×1 | `void*` | 211,382,411 | 382,411 | 3 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:269` · `include/XF/Solver/Fatigue.h:51-55` · base `7ecbb41`<br>`docs/DEFECTS/evidence/solver_fault_outlet.md:19` · `Fatigue.h:171` · base `2b00e3f` | `sed -n '211;382;411p' include/XF/Solver/Fatigue.h` |
| 63 | B1×1 | `σ_UTS` | 348,349,350,358,359 | — | 5 选 1 | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:695` · `Fatigue.h:89-98` · base `4f6da37` | `sed -n '348;349;350;358;359p' include/XF/Solver/Fatigue.h` |
| 64 | B2×1 | `−1 = 无` | 250 | 250 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_result_struct_design.md:403` · `Fatigue.h:144` · base `a8624bf` | `sed -n '250p' include/XF/Solver/Fatigue.h` |
| 65 | B2×1 | `临界平面搜索（**固定角度步长，保证确定性**）` | 386 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:41` · `Fatigue.h:188` · base `4f6da37` | `sed -n '386p' include/XF/Solver/Fatigue.h` |
| 66 | B1×1 | `保证确定性` | 45,386 | — | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_family_wiring.md:710` · `Fatigue.h:198-199` · base `d8e15cb` | `sed -n '45;386p' include/XF/Solver/Fatigue.h` |
| 67 | B1×1 | `共同纪律` | 68,70,113,458 | — | 4 选 1 | — | `docs/DEFECTS/evidence/math_noconverge_scope.md:50` · `include/XF/Solver/Fatigue.h:237-238` · base `2b00e3f` | `sed -n '68;70;113;458p' include/XF/Solver/Fatigue.h` |
| 68 | B1×1 | `出参曲线（**只读视图**，调用方禁止改写）` | 308 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:128` · `Fatigue.h:157-169` · base `7ecbb41` | `sed -n '308p' include/XF/Solver/Fatigue.h` |
| 69 | B2×1 | `参数非法返回 XF_BAD_PARAM` | 328,394,424 | — | 3 选 1 | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:573` · `XF_BAD_PARAM（Fatigue.h:217` · base `4f6da37` | `sed -n '328;394;424p' include/XF/Solver/Fatigue.h` |
| 70 | B2×1 | `名义应力 S-N` | 135 | 135 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:715` · `Fatigue.h:63` · base `4f6da37` | `sed -n '135p' include/XF/Solver/Fatigue.h` |
| 71 | B2×1 | `对数应力幅` | 199 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:184` · `Fatigue.h:93` · base `4f6da37` | `sed -n '199p' include/XF/Solver/Fatigue.h` |
| 72 | B2×1 | `对数循环数（base 10）` | 198 | 198 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:34` · `Fatigue.h:89-98` · base `4f6da37` | `sed -n '198p' include/XF/Solver/Fatigue.h` |
| 73 | B1×1 | `寿命结果为正有限；Miner 累积损伤单调不减且 ≤ 1 时判失效；临界平面搜索的角度步长固定（保证确定性）` | 45 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:48` · `Fatigue.h:32-33` · base `4f6da37` | `sed -n '45p' include/XF/Solver/Fatigue.h` |
| 74 | B2×1 | `幅值/均值；长度 ≥ 2` | 393 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:414` · `Fatigue.h:195` · base `4f6da37` | `sed -n '393p' include/XF/Solver/Fatigue.h` |
| 75 | B1×1 | `循环历程` | 34,36,90,91,210,219,322,323,346,361 | 34 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:375` · `Fatigue.h:173` · base `7ecbb41` | `sed -n '34;36;90;91;210;219;322;323;346;361p' include/XF/Solver/Fatigue.h` |
| 76 | B2×1 | `循环次数截断（超过即按该值取寿命）` | 421 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:269` · `Fatigue.h:214` · base `4f6da37` | `sed -n '421p' include/XF/Solver/Fatigue.h` |
| 77 | B1×1 | `恒非 NULL，不释放；进结果元数据` | 288 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:124` · `Fatigue.h:142` · base `2b00e3f` | `sed -n '288p' include/XF/Solver/Fatigue.h` |
| 78 | B1×1 | `按该值取寿命` | 421 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling.md:12` · `Fatigue.h:214` · base `992c882` | `sed -n '421p' include/XF/Solver/Fatigue.h` |
| 79 | B1×1 | `曲线未注册` | 328,477 | 328,477 | 2 选 1 | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:151` · `Fatigue.h:247-249` · base `7ecbb41` | `sed -n '328;477p' include/XF/Solver/Fatigue.h` |
| 80 | B2×1 | `本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）` | 471 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_result_struct_design.md:783` · `Fatigue.h:286-287` · base `a8624bf` | `sed -n '471p' include/XF/Solver/Fatigue.h` |
| 81 | B2×1 | `由损伤 = 1 反解` | 423 | 423 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:270` · `Fatigue.h:216` · base `4f6da37` | `sed -n '423p' include/XF/Solver/Fatigue.h` |
| 82 | B1×1 | `疲劳上下文 ctx-confined；材料曲线为只读视图` | 46 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:242` · `Fatigue.h:34` · base `7ecbb41` | `sed -n '46p' include/XF/Solver/Fatigue.h` |
| 83 | B2×2 | `疲劳极限（低于此循环数视为无限寿命）` | 200 | 200 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:36` · `Fatigue.h:94` · base `4f6da37`<br>`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:137` · `Fatigue.h:94` · base `4f6da37` | `sed -n '200p' include/XF/Solver/Fatigue.h` |
| 84 | B1×1 | `线程: 疲劳上下文 ctx-confined` | 46 | 46 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:255` · `Fatigue.h:34` · base `7ecbb41` | `sed -n '46p' include/XF/Solver/Fatigue.h` |
| 85 | B1×1 | `线程: 疲劳上下文 ctx-confined；材料曲线为只读视图` | 46 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:188` · `Fatigue.h:34` · base `7ecbb41` | `sed -n '46p' include/XF/Solver/Fatigue.h` |
| 86 | B1×3 | `进结果元数据` | 288 | 288 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/fatigue_curve_channel.md:170` · `Fatigue.h:142` · base `7ecbb41`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:172` · `Fatigue.h:142` · base `2b00e3f`<br>`docs/DEFECTS/evidence/fatigue_curve_ownership.md:266` · `Fatigue.h:142` · base `2b00e3f` | `sed -n '288p' include/XF/Solver/Fatigue.h` |

#### `include/XF/Core/Status.h` —— 订正族 **104 处 / 64 组**

| # | 判定（处数） | 断言（逐字·实测） | 候选行号（HEAD 实测） | 精化候选（引文求交） | 唯一性 | 形态候选 | 引用点（文档:行 · 旧引用 · W 轴基准） | 复现命令（候选实测） |
|---:|---|---|---|---|---|---|---|---|
| 1 | B1×3 | `00 篇 §1.1` | 216 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/math_noconverge_scope.md:95` · `Status.h:24-30` · base `2b00e3f`<br>`docs/DEFECTS/evidence/math_noconverge_scope.md:135` · `Status.h:24-30` · base `2b00e3f`<br>`docs/DEFECTS/evidence/solver_fault_outlet.md:130` · `Status.h:24-30` · base `2b00e3f` | `sed -n '216p' include/XF/Core/Status.h` |
| 2 | B1×1 | `@return` | 269,278,287,298,309 | — | 5 选 1 | — | `docs/DEFECTS/evidence/contract5_l1_review.md:260` · `include/XF/Core/Status.h:115-121` · base `2b00e3f` | `sed -n '269;278;287;298;309p' include/XF/Core/Status.h` |
| 3 | B2×1 | `BACKEND_CAP` | 158 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/dense_contract_research.md:565` · `Status.h:149` · base `318c51d` | `sed -n '158p' include/XF/Core/Status.h` |
| 4 | B1×1 · B2×2 | `ILL_COND` | 128 | 128 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/hdr_line_ref_audit.md:794` · `include/XF/Core/Status.h:123` · base `4b90171`<br>`docs/DEFECTS/evidence/dense_contract_research.md:556` · `Status.h:123-125` · base `318c51d`<br>`docs/DEFECTS/evidence/dense_contract_research.md:558` · `Status.h:125` · base `318c51d` | `sed -n '128p' include/XF/Core/Status.h` |
| 5 | B2×1 | `PRECOND_APPLIC` | 156 | 156 | **唯一解（精化）** | — | `docs/DEFECTS/adr_draft_d04_d06.md:107` · `Status.h:152` · base `1932f6f` | `sed -n '156p' include/XF/Core/Status.h` |
| 6 | B2×1 | `XF_BAD_PARAM` | 103 | 103 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:109` · `Status.h:100` · base `346d83f` | `sed -n '103p' include/XF/Core/Status.h` |
| 7 | B2×1 | `XF_CONSTRAINT_CONFLICT` | 207 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:138` · `include/XF/Core/Status.h:203` · base `df923f1` | `sed -n '207p' include/XF/Core/Status.h` |
| 8 | B2×1 | `XF_CONSTRAINT_RANK_DEFICIENT` | 206 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:137` · `include/XF/Core/Status.h:202` · base `df923f1` | `sed -n '206p' include/XF/Core/Status.h` |
| 9 | B2×1 | `XF_CONTACT_CHATTER` | 209 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:140` · `include/XF/Core/Status.h:205` · base `df923f1` | `sed -n '209p' include/XF/Core/Status.h` |
| 10 | B2×1 | `XF_CONTACT_FRICTION_STATE` | 210 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:141` · `include/XF/Core/Status.h:206` · base `df923f1` | `sed -n '210p' include/XF/Core/Status.h` |
| 11 | B2×1 | `XF_CONTACT_PENETRATION` | 208 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:139` · `include/XF/Core/Status.h:204` · base `df923f1` | `sed -n '208p' include/XF/Core/Status.h` |
| 12 | B1×1 · B2×1 | `XF_ELEM_JACOBIAN` | 142 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:93` · `Status.h:139` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:115` · `include/XF/Core/Status.h:139` · base `df923f1` | `sed -n '142p' include/XF/Core/Status.h` |
| 13 | B1×1 · B2×1 | `XF_ELEM_NOT_SUPPORTED` | 143 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:94` · `Status.h:140` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:116` · `include/XF/Core/Status.h:140` · base `df923f1` | `sed -n '143p' include/XF/Core/Status.h` |
| 14 | B1×1 · B2×1 | `XF_ELEM_TYPE_MISMATCH` | 141 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:92` · `Status.h:138` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:114` · `include/XF/Core/Status.h:138` · base `df923f1` | `sed -n '141p' include/XF/Core/Status.h` |
| 15 | B1×1 · B2×1 | `XF_FIELD_DOFMAP_STALE` | 197 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:112` · `Status.h:193` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:121` · `include/XF/Core/Status.h:193` · base `df923f1` | `sed -n '197p' include/XF/Core/Status.h` |
| 16 | B1×1 · B2×1 | `XF_FIELD_PERM_NOT_BIJECTIVE` | 193 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:108` · `Status.h:189` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:117` · `include/XF/Core/Status.h:189` · base `df923f1` | `sed -n '193p' include/XF/Core/Status.h` |
| 17 | B1×1 · B2×1 | `XF_FIELD_PERM_VERIFY_FAILED` | 194 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:109` · `Status.h:190` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:118` · `include/XF/Core/Status.h:190` · base `df923f1` | `sed -n '194p' include/XF/Core/Status.h` |
| 18 | B1×1 · B2×1 | `XF_FIELD_RANK_MISMATCH` | 196 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:111` · `Status.h:192` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:120` · `include/XF/Core/Status.h:192` · base `df923f1` | `sed -n '196p' include/XF/Core/Status.h` |
| 19 | B1×1 · B2×1 | `XF_FIELD_SUBSET_INVALID` | 195 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:110` · `Status.h:191` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:119` · `include/XF/Core/Status.h:191` · base `df923f1` | `sed -n '195p' include/XF/Core/Status.h` |
| 20 | B1×1 · B2×1 | `XF_FIELD_WEIGHT_ROW` | 198 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:113` · `Status.h:194` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:122` · `include/XF/Core/Status.h:194` · base `df923f1` | `sed -n '198p' include/XF/Core/Status.h` |
| 21 | B2×1 | `XF_INVALID_DATA` | 109 | 109 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:299` · `include/XF/Core/Status.h:106` · base `df923f1` | `sed -n '109p' include/XF/Core/Status.h` |
| 22 | B2×1 | `XF_IO_BOMB` | 243 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:96` · `include/XF/Core/Status.h:237` · base `df923f1` | `sed -n '243p' include/XF/Core/Status.h` |
| 23 | B2×1 | `XF_IO_MALFORMED` | 242 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:95` · `include/XF/Core/Status.h:236` · base `df923f1` | `sed -n '242p' include/XF/Core/Status.h` |
| 24 | B2×1 | `XF_IO_NO_STREAM` | 110 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:92` · `include/XF/Core/Status.h:107` · base `df923f1` | `sed -n '110p' include/XF/Core/Status.h` |
| 25 | B2×1 | `XF_IO_OPEN_FAILED` | 240 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:93` · `include/XF/Core/Status.h:234` · base `df923f1` | `sed -n '240p' include/XF/Core/Status.h` |
| 26 | B2×1 | `XF_IO_UNSUPPORTED` | 244 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:97` · `include/XF/Core/Status.h:238` · base `df923f1` | `sed -n '244p' include/XF/Core/Status.h` |
| 27 | B1×3 · B2×1 | `XF_IO_WRITE_FAILED` | 241 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g15_pm001_ledger.md:109` · `Core/Status.h:239` · base `2b00e3f`<br>`docs/DEFECTS/evidence/g15_pm001_ledger.md:161` · `Core/Status.h:239` · base `2b00e3f`<br>`docs/DEFECTS/evidence/g15_pm001_ledger.md:174` · `Status.h:232` · base `2b00e3f`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:94` · `include/XF/Core/Status.h:235` · base `df923f1` | `sed -n '241p' include/XF/Core/Status.h` |
| 28 | B1×1 · B2×1 | `XF_LINALG_BACKEND_CAP` | 158 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:134` · `Status.h:154` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:129` · `include/XF/Core/Status.h:154` · base `df923f1` | `sed -n '158p' include/XF/Core/Status.h` |
| 29 | B1×4 · B2×1 | `XF_LINALG_ILL_COND` | 128 | 128 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:188` · `Status.h:125` · base `7ecbb41`<br>`txt/XF/04_线性代数与稀疏求解设计.md:1154` · `Status.h:125` · base `b568edd`<br>`txt/XF/04_线性代数与稀疏求解设计.md:1268` · `Status.h:119` · base `b568edd`<br>`txt/XF/09_非线性与线性求解设计.md:1586` · `Core/Status.h:119` · base `b568edd`<br>`docs/DEFECTS/evidence/dense_contract_research.md:19` · `Status.h:123-125` · base `318c51d` | `sed -n '128p' include/XF/Core/Status.h` |
| 30 | B1×1 · B2×2 | `XF_LINALG_PRECOND_APPLIC` | 156 | 156 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:186` · `Status.h:152` · base `7ecbb41`<br>`docs/DEFECTS/adr_draft_d04_d06.md:230` · `Status.h:152` · base `1932f6f`<br>`docs/DEFECTS/adr_draft_d04_d06.md:438` · `Status.h:152` · base `1932f6f` | `sed -n '156p' include/XF/Core/Status.h` |
| 31 | B1×2 · B2×1 | `XF_LINALG_SHAPE` | 153 | 153 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/hdr_line_ref_audit.md:892` · `include/XF/Core/Status.h:149` · base `4b90171`<br>`docs/DEFECTS/evidence/hdr_line_ref_audit.md:909` · `include/XF/Core/Status.h:149` · base `4b90171`<br>`docs/DEFECTS/evidence/dense_contract_cases_v1.md:110` · `Status.h:149` · base `346d83f` | `sed -n '153p' include/XF/Core/Status.h` |
| 32 | B1×2 · B2×2 | `XF_LINALG_SINGULAR` | 126 | 126 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/dense_contract_research.md:20` · `Status.h:24-30` · base `318c51d`<br>`docs/DEFECTS/evidence/g15_pm001_ledger.md:172` · `Core/Status.h:24-30` · base `2b00e3f`<br>`docs/DEFECTS/evidence/dense_contract_cases_v1.md:111` · `Status.h:123` · base `346d83f`<br>`docs/DEFECTS/evidence/dense_contract_research.md:180` · `Status.h:123` · base `318c51d` | `sed -n '126p' include/XF/Core/Status.h` |
| 33 | B2×1 | `XF_MAKE_STATUS(XF_SEG_ELEM, 4)` | 144 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:358` · `Status.h:135-140` · base `7ecbb41` | `sed -n '144p' include/XF/Core/Status.h` |
| 34 | B1×1 · B2×1 | `XF_MATH_DOMAIN` | 121 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:124` · `Status.h:118` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:128` · `include/XF/Core/Status.h:118` · base `df923f1` | `sed -n '121p' include/XF/Core/Status.h` |
| 35 | B2×1 | `XF_MATH_NO_CONVERGE` | 120 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:99` · `include/XF/Core/Status.h:117` · base `df923f1` | `sed -n '120p' include/XF/Core/Status.h` |
| 36 | B2×1 | `XF_MATH_SINGULAR` | 119 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:98` · `include/XF/Core/Status.h:116` · base `df923f1` | `sed -n '119p' include/XF/Core/Status.h` |
| 37 | B2×1 | `XF_MATL_STATE_INVALID` | 227 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:104` · `include/XF/Core/Status.h:221` · base `df923f1` | `sed -n '227p' include/XF/Core/Status.h` |
| 38 | B2×1 | `XF_MATL_YIELD` | 228 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:105` · `include/XF/Core/Status.h:222` · base `df923f1` | `sed -n '228p' include/XF/Core/Status.h` |
| 39 | B1×1 · B2×1 | `XF_MESH_BAD_ORIENTATION` | 180 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:123` · `Status.h:176` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:127` · `include/XF/Core/Status.h:176` · base `df923f1` | `sed -n '180p' include/XF/Core/Status.h` |
| 40 | B2×1 | `XF_MESH_DEGENERATE` | 135 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:102` · `include/XF/Core/Status.h:132` · base `df923f1` | `sed -n '135p' include/XF/Core/Status.h` |
| 41 | B1×1 · B2×1 | `XF_MESH_DOF_MISMATCH` | 177 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:120` · `Status.h:173` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:124` · `include/XF/Core/Status.h:173` · base `df923f1` | `sed -n '177p' include/XF/Core/Status.h` |
| 42 | B2×1 | `XF_MESH_DUPLICATE` | 134 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:101` · `include/XF/Core/Status.h:131` · base `df923f1` | `sed -n '134p' include/XF/Core/Status.h` |
| 43 | B2×1 | `XF_MESH_NON_MANIFOLD` | 136 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:103` · `include/XF/Core/Status.h:133` · base `df923f1` | `sed -n '136p' include/XF/Core/Status.h` |
| 44 | B1×1 · B2×1 | `XF_MESH_NOT_CONFORMING` | 179 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:122` · `Status.h:175` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:126` · `include/XF/Core/Status.h:175` · base `df923f1` | `sed -n '179p' include/XF/Core/Status.h` |
| 45 | B2×1 | `XF_MESH_NOT_FOUND` | 133 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:100` · `include/XF/Core/Status.h:130` · base `df923f1` | `sed -n '133p' include/XF/Core/Status.h` |
| 46 | B1×1 · B2×1 | `XF_MESH_NOT_PARTITIONED` | 176 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:119` · `Status.h:172` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:123` · `include/XF/Core/Status.h:172` · base `df923f1` | `sed -n '176p' include/XF/Core/Status.h` |
| 47 | B1×1 · B2×1 | `XF_MESH_NOT_SEWN` | 178 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_b_class_plan.md:121` · `Status.h:174` · base `7ecbb41`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:125` · `include/XF/Core/Status.h:174` · base `df923f1` | `sed -n '178p' include/XF/Core/Status.h` |
| 48 | B2×2 | `XF_MESH_SYMMETRY_BROKEN` | 181 | 181 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:142` · `include/XF/Core/Status.h:177` · base `df923f1`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:142` · `Status.h:177` · base `df923f1` | `sed -n '181p' include/XF/Core/Status.h` |
| 49 | B2×1 | `XF_OOM` | 104 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:113` · `Status.h:101` · base `346d83f` | `sed -n '104p' include/XF/Core/Status.h` |
| 50 | B2×1 | `XF_OVERFLOW` | 108 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/dense_contract_cases_v1.md:112` · `Status.h:105` · base `346d83f` | `sed -n '108p' include/XF/Core/Status.h` |
| 51 | B2×1 | `XF_SOLVER_COUPLE_NOT_CONV` | 220 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:147` · `include/XF/Core/Status.h:216` · base `df923f1` | `sed -n '220p' include/XF/Core/Status.h` |
| 52 | B2×1 | `XF_SOLVER_ENERGY_DIVERGE` | 219 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:146` · `include/XF/Core/Status.h:215` · base `df923f1` | `sed -n '219p' include/XF/Core/Status.h` |
| 53 | B2×2 | `XF_SOLVER_NO_CONVERGE` | 215 | 215 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:143` · `include/XF/Core/Status.h:211` · base `df923f1`<br>`docs/DEFECTS/evidence/g14_warning_ledger.md:143` · `Status.h:211-212` · base `df923f1` | `sed -n '215p' include/XF/Core/Status.h` |
| 54 | B2×1 | `XF_SOLVER_SNAPBACK` | 218 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:145` · `include/XF/Core/Status.h:214` · base `df923f1` | `sed -n '218p' include/XF/Core/Status.h` |
| 55 | B2×1 | `XF_SOLVER_STEP_CUTBACK_MAX` | 217 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:144` · `include/XF/Core/Status.h:213` · base `df923f1` | `sed -n '217p' include/XF/Core/Status.h` |
| 56 | B2×1 | `XF_WRONG_DOMAIN` | 106 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:106` · `include/XF/Core/Status.h:103` · base `df923f1` | `sed -n '106p' include/XF/Core/Status.h` |
| 57 | B1×1 | `XfStatus_Segment` | 34,35,273,280,312 | 34,35,273,280,312 | 5 选 1 | 273、280 | `docs/DEFECTS/evidence/mesh_core_stat.md:62` · `Status.h:68` · base `7874e54` | `sed -n '34;35;273;280;312p' include/XF/Core/Status.h` |
| 58 | B1×4 | `对称性不符` | 156 | 156 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:22` · `Status.h:152` · base `7ecbb41`<br>`docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:22` · `Status.h:149` · base `7ecbb41`<br>`docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:195` · `Status.h:152` · base `7ecbb41`<br>`docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:206` · `Status.h:149` · base `7ecbb41` | `sed -n '156p' include/XF/Core/Status.h` |
| 59 | B2×1 | `数据不变量被破坏（内部一致性检查失败）` | 109 | 109 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:162` · `Status.h:106` · base `df923f1` | `sed -n '109p' include/XF/Core/Status.h` |
| 60 | B2×1 | `条件编译守卫` | 43,150,169 | — | 3 选 1 | — | `docs/DEFECTS/evidence/dense_contract_research.md:565` · `Status.h:145-147` · base `318c51d` | `sed -n '43;150;169p' include/XF/Core/Status.h` |
| 61 | B1×1 | `段内序号只追加` | 91 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/dense_contract_research.md:105` · `Status.h:273` · base `318c51d` | `sed -n '91p' include/XF/Core/Status.h` |
| 62 | B1×1 · B2×1 | `矩阵形状/行归属不满足调用方前提` | 153 | 153 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:187` · `Status.h:149` · base `7ecbb41`<br>`docs/DEFECTS/evidence/dense_contract_research.md:264` · `Status.h:149` · base `318c51d` | `sed -n '153p' include/XF/Core/Status.h` |
| 63 | B1×1 | `磁盘满 / 目录不可写` | 234 | — | **唯一解（原始）** | — | `docs/DEFECTS/evidence/g15_pm001_ledger.md:109` · `Status.h:232` · base `2b00e3f` | `sed -n '234p' include/XF/Core/Status.h` |
| 64 | B2×1 | `细节走 `XfConvergeFault`，**不入状态码**` | 216 | 216 | **唯一解（精化）** | — | `docs/DEFECTS/evidence/g14_warning_ledger.md:287` · `Status.h:211-212` · base `df923f1` | `sed -n '216p' include/XF/Core/Status.h` |

### 11.3 不改类清单（D 轴历史引用 / 公共面 / 代码面 / 决策链）

**B3 历史引用（D 轴）= 27 处** ⇒ **一律不许改**（改了就把「当时核过、后来漂了」这条考古线索抹掉）：

- `docs/DEFECTS/evidence/fatigue_family_wiring.md` × **24**（基准 `d8e15cbf` · D轴：> 全部行号均以该 commit 的**工作区快照**为准；他）⇒ 行 80 · 84 · 93 · 100 · 112 · 127 · 142 · 165 · 178 · 180 · 183 · 404 · 466 · 682 · 690 · 692 · 728 · 728 · 731 · 732 · 782 · 793 · 820 · 867
- `docs/DEFECTS/evidence/hdr_line_ref_audit.md` × **2**（基准 `4b90171b` · D轴：| **历史引用** | **31** | 0.8 % | 文）⇒ 行 901 · 848
- `docs/DEFECTS/evidence/result_structsize_batch_scope.md` × **1**（基准 `2b00e3f9` · M轴兜底（时点锚定+assert））⇒ 行 354

**B5 代码面（`src/` `tests/` `tools/` ⇒ 他人路权 ⇒ 只登记） = 13 处**：

`src/Solver/Fatigue/Fatigue.cpp`：124·`Fatigue.h:93`、1320·`Fatigue.h:200-201`；`tests/Unit/Gate/TestXrefAnchor.py`：78·`include/XF/Core/Status.h:6`、80·`include/XF/Core/Status.h:999`、81·`第 7 行`、81·`行 4`、82·`第 2 行`、83·`行
  3`；`tests/Unit/Solver/TestFatigue.cpp`：29·`Fatigue.h:227-256`；`tools/prose_matrix_check.py`：23·`Status.h:149`；`tools/xref_anchor.py`：1407·`include/XF/Core/Status.h:6`、1411·`include/XF/Core/Status.h:999`、1542·`include/XF/Core/Status.h:999`

**B6 决策链 / 台账（`docs/DEFECTS/D-*.md` · `queue.json` · `BREAKING-CHANGES.md` ⇒ 只登记） = 57 处**：

`docs/BACKLOG/queue.json`：525·`Status.h:149`、779·`Status.h:125`、844·`Status.h:152`、2134·`Status.h:172-173`、2158·`Status.h:165`、2159·`Status.h:172-173`、2237·`Status.h:135-140`、2290·`Status.h:149`、2308·`Status.h:149`、2308·`Status.h:165`、2444·`Solver/Fatigue.h:217`、2510·`Status.h:239`、4007·`Status.h:120`、4052·`Status.h:120`、6010·`include/XF/Solver/Fatigue.h:217-218`、7740·`include/XF/Core/Status.h:273`、7740·`Status.h:68`；`docs/DEFECTS/D-06-eigen-oper-criterion-rulings.md`：73·`include/XF/Core/Status.h:149`；`docs/DEFECTS/D-08-precond-amg-iter-rulings.md`：591·`Status.h:152`；`docs/DEFECTS/D-09-dense-contract-rulings.md`：135·`Status.h:11-14`；`docs/DEFECTS/D-10-dense-rulings.md`：688·`Status.h:149`、698·`include/XF/Core/Status.h:149`、734·`Status.h:165`、754·`Status.h:149`、858·`Status.h:149`、860·`Status.h:165`、877·`include/XF/Core/Status.h:149`、928·`Status.h:172-173`、946·`include/XF/Core/Status.h:172-173`、1172·`Solver/Fatigue.h:165`、1193·`include/XF/Core/Status.h:120`、1267·`Core/Status.h:239`、1275·`Core/Status.h:124`、1292·`include/XF/Core/Status.h:124`、1535·`Solver/Fatigue.h:137`、1548·`include/XF/Solver/Fatigue.h:137`、1617·`Solver/Fatigue.h:217`、2481·`Status.h:120`、2487·`Status.h:120`、2558·`include/XF/Core/Status.h:215-220`、2567·`include/XF/Core/Status.h:215-220`、2591·`Status.h:127`、2608·`Status.h:65`、2623·`include/XF/Core/Status.h:215-220`、2752·`include/XF/Solver/Fatigue.h:151`、3324·`Fatigue.h:204-207`、3406·`Fatigue.h:217-218`、3407·`Fatigue.h:214`、3409·`Fatigue.h:223-225`、3410·`Fatigue.h:249`、3410·`Fatigue.h:180-181`、3511·`Status.h:233-236`、3879·`include/XF/Solver/Fatigue.h:217-218`、3888·`include/XF/Solver/Fatigue.h:311`、3889·`Fatigue.h:29`、4906·`include/XF/Core/Status.h:273`、4999·`include/XF/Core/Status.h:136`

**B0 越界（扑空类 ⇒ 已由 `DOC-LINE-REF-OOB` 收口 ⇒ 本批只登记） = 6 处**：

`docs/DEFECTS/evidence/fatigue_adr_default_conflict.md`：294·`第 1245
  行`；`docs/DEFECTS/evidence/hdr_line_ref_audit.md`：115·`include/XF/Solver/Fatigue.h:99999`、448·`include/XF/Core/Status.h:802`；`docs/DEFECTS/evidence/xref_anchor_policy.md`：168·`include/XF/Solver/Fatigue.h:99999`、540·`include/XF/Core/Status.h:999`、565·`include/XF/Core/Status.h:999`

**B4 公共面（引用落在 `include/**` 内）= 0 处** ⇒ 题面举例的「公共头注释里引用 `Status.h:NNN`」在本批**未发生**（实测 0）：

```bash
git grep -n -E 'Fatigue\.h[:：][0-9]+|Status\.h[:：][0-9]+' 9ac4405 -- include/   # ⇒ 0 行
git grep -n -E '(Fatigue|Status)\.h[^0-9]*(第|行)[ ]*[0-9]+' 9ac4405 -- include/   # ⇒ 0 行
```

**B7 疑似漂移 = 58 处 · B8 未能独立验证 = 124 处** ⇒ **只登记**（前者证据弱、后者机械不可判 ⇒ 本批**不下结论**）。

### 11.4 未完成 / 未验证 / 存疑（如实登记）

1. ⚠ **本批只出候选集，未改任何被引文档** ⇒ 队列项 `owns` 仅含本登记册 ⇒ **实际改写需负责人追认写面**（先例：`DOC-LINE-REF-OOB`「实际写面超出 `owns` ⇒ 已追认」）⇒ **本节 = 可直接执行的订正单**（候选集 + 复现命令齐备）。
2. ⚠ **候选不唯一**：站点级**原始候选集 > 1 行**的有 **119 处引用点** ⇒ 经「精化候选（引文求交）」后，**122 组**收敛为唯一行 ⇒ ⇒ 仍需**人工择一**的是 **28 组 / 72 处引用点**（本表**不替人拍板**）。
3. ⚠ **候选集 ≠ 语义正确的行**：标识符类断言的候选里散文 / 表格提及与声明行同权 ⇒ **以「形态候选」+ 上下文人工确认**为准。
4. ⚠ **本批未覆盖**：其它目标头（`Sparse.h` 66 · `Convergence.h` 66 · `Oper.h` 49 · `Precond.h` 40 …）⇒ **留待后续批次**；文档族 `g14_warning_ledger.md`（48 处活指针）· `ilu_sym_gate_proposal.md` 亦在范围外。
5. ⚠ **D 轴自指假阳性已隔离**（本报告自身行号按登记册快照处理）⇒ 但**量具下次普查仍会自指命中** ⇒ 建议下轮修检测器（跳过被引文档自身）。
6. ⚠ **在途文档 / 基准漂移复核（已闭环）**：读数窗口内 `docs/DEFECTS/D-10-dense-rulings.md` · `docs/DEFECTS/evidence/README.md` · `docs/BACKLOG/queue.json` · `include/XF/IO/Stream.h` 被他人改动并已提交（HEAD 由 `9ac4405` 前移到 `080f3d7`）⇒ ⇒ **已逐处复核**：本批落在这 4 个文件里的 **54 处**引用点**全部仍在原行号**（`build/_hlref_stale/driftcheck.py` 逐处原文命中）⇒ ⇒ **本节 `doc_line` 仍有效**；且**两个目标头自 pin 起 blob 未变**（`bb2881b…` / `f9d3f01…`）⇒ ⇒ **候选行号仍有效**。
7. ⚠ **`L####` 台账行号族（205 处）本批未纳入**（题面判据 ⑥）⇒ **另立一轮**（队列项 `DOC-LINE-REF-LFAMILY`）⇒ **登记 ≠ 豁免**。
8. ⚠ **行数口径量具警告（凡以本文件行号定位者必读）**：`Get-Content`（PowerShell 5.1 · 默认 ANSI 解码）把本文件（追加前）数成 **1133** 行 ⇒ **真值 1273 行**（LF 口径 = `sed -n` / Python `splitlines()` 语义）⇒ 追加 §11 后为 **1555** 行 ⇒ ⇒ **一律用 LF 口径数行**，勿用 PowerShell 的 `Get-Content` 计数（实测：同一文件两法差 **140** 行）。

### 11.5 门禁读数（本批实测）

| 门禁 | 命令（WSL 内 · 常规档 · 禁 `--strict`） | 读数 | rc |
|---|---|---|---:|
| 散文矩阵 | `python3 tools/prose_matrix_check.py --root .` | **313** 处差异（PM001 **0** / PM002 **11** / PM003 **0** / PM004 **302**） | **0** |
| 盒式头 | `python3 tools/plancheck.py --root .` | 扫描 **213** 文件 · 发现 **0** 处 | **0** |
| 静态检查 G3 | `python3 tools/lint.py --root .` | 扫描 **252** 文件 · 发现 **0** 处 | **0** |
| 编码 | `python3 tools/enccheck.py --root .` | 扫描 **452** 个文本文件 · 发现 **0** 处（替换字符 **0** · 非 UTF-8 **0**） | **0** |
| ABI 冻结 G5 | `python3 tools/abi.py --check --root .` | **快照一致**（版本 **0.2.0** · **2688** 行 / **2213** 条条目）⇒ **零漂移** | **0** |
| 队列 G13 | `python3 tools/dispatch.py --check` | 队列 **293** 项 · **校验通过**（blocked/done/in-flight/ready 的分布是**活计数**，随他人落盘变动 ⇒ **不作断言**） | **0** |

⇒ **读数取自「追加 §11 前」与「追加 §11 后」两次独立复跑**，两次**逐字相同**（`dispatch` 的队列分布为活计数 ⇒ 见该行说明）⇒ ⇒ **回填本身未改变任何门禁判定**。
⇒ ⚠ **全部为常规档**（**未用 `--strict`**）：`--strict` 是把「已登记项」也判红的**诊断档**，当门禁跑必 rc=1 ⇒ 假失败。

### 11.6 一键复现（本批）

```bash
# ① 全量普查（换基准：XF_AUDIT_PIN=<commit>）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cp build/_hlref_oob/audit.py build/_hlref_stale/ && \
  XF_AUDIT_PIN=9ac4405f141923671cba6e48db88c263912caf13 XF_AUDIT_OUT=/mnt/e/MiniMax/XF/build/_hlref_stale \
  python3 build/_hlref_stale/audit.py'
# ② 分类 + 候选集（sites.tsv）· ③ 四联证据（verify.txt）· ④ 本节表格重生成
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/_hlref_stale/analyze.py && \
  python3 build/_hlref_stale/verify.py && python3 build/_hlref_stale/mksec11.py'
# ⑤ 逐处复核（<文档> / <行号> / <base> 按表内值代入）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git show 9ac4405:<文档> | sed -n "<行号>p"'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git show <base>:include/XF/Solver/Fatigue.h | sed -n "<被引行号>p"'
# ⑥ 六道门禁（常规档；判成败看脚本自己打印的 *_RC= 行）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/prose_matrix_check.py --root . && \
  python3 tools/plancheck.py --root . && python3 tools/lint.py --root . && \
  python3 tools/enccheck.py --root . && python3 tools/abi.py --check --root . && \
  python3 tools/dispatch.py --check'
```

## 12. 订正执行记录 —— `DOC-LINE-REF-STALE` **批 2**（把订正**真正落到被引文档**）

> **性质**：**批 1（§11）订正单的实际落地**。批 1 只出「实测候选集 + 判定依据 + 复现命令」；本批把订正**写到被引文档上**。
> **被引文档**：`docs/DEFECTS/evidence/g14_warning_ledger.md`（**本批唯一**）⇒ `fatigue_curve_channel.md`（约 53 处）**本批不碰**，留待下一批。
> **写面**：仅 `g14_warning_ledger.md` + 本文件（**追加 §12，不改 §11 及以前任何一字**）⇒ **未改**任何公共头 / 源文件 / 其它文档。
> **基准 commit**：pin `9ac4405` · HEAD `f362a9f`（观测 2026-10-24，WSL / Ubuntu-26.04）⇒ **两个目标头自 pin 起 blob 逐字未变**
> （`Fatigue.h` = `bb2881bc5df51c9b22493b69fc5943f6e0ddd8a9` · `Status.h` = `f9d3f01ce70f7ba8312a3fd28ae9298f459516bf`）
> ⇒ ⇒ **批 1 的候选行号仍然有效**（本批**自行复核**，未照抄负责人结论）。

### 12.0 一句话结论

| 桶 | 处数 | 本批处置 |
|---|---:|---|
| **订正（改行号）** | **48** | **已落到 `g14_warning_ledger.md`**（改动 **45** 行；引用总数改前改后均 **48**） |
| 保留 · 候选不唯一 | **0** | 本文档 48 处**全部**是 §11 表里标「**唯一解**」的组 ⇒ **无一处需人工择一** |
| 保留 · D 轴历史快照 | **0** | 本文档**无**「行号以某 commit 为准」自述 ⇒ §11.3 的 B3 清单**不含**本文件 |
| 保留 · 非目标头 | **216** | 本文档内指向 `IO/Stream.h` / `Math/Tensor.h` / `src/**` 等**别的头**的引用 ⇒ **一律不动**（本批只订正 `Fatigue.h` / `Status.h`） |

⇒ **48 处全部订正、0 处保留、0 处待人工择一** ⇒ ⇒ **「候选不唯一 ⇒ 不许替人拍板」这条纪律本批未被触发**（不是绕过，是该文档恰好无此类）。

### 12.1 订正口径（三轴沿用 §11.1，未放宽）

| 轴 | 本批怎么判 | 结果 |
|---|---|---|
| **W** | 目标头在**文档基准 commit**（`df923f1`）处，被引行**是否含断言** | 48 处**全部 W=True** ⇒ 全是**活指针漂移** ⇒ **只改行号，结论文字一字不动** |
| **D** | 文档**自述**「全部行号以某 commit / 工作区快照为准」 | 本文档**无此自述**（全文 326 行通读）⇒ **无 D 轴豁免** |
| **M** | 行号是**断言对象**还是**定位指针** | 48 处**全部是定位指针**（M 轴）⇒ 订正后**结论/分类/消零条件/责任项一字未动** |

⇒ **改后自检（程序化）**：把改前改后两版里**全部目标头引用挖空**后**逐字相等** ⇒ ⇒ 证明**除行号外无任何文字改动**。

### 12.2 逐条订正（48 处 · 改前 → 改后 + 判定依据）

> **列义**：`改前/改后` = 台账里的引用全串（含头名前缀）· `旧行现状` = **改前的旧行号在 HEAD 上现在是什么**（证明指针确实漂了）·
> `新行原文` = 新行号在 HEAD 上的**逐字原文**（证明新指针正确）· `断言` = 台账引用的断言文本（**逐字**含于新行）。

| # | 台账行 | 断言 | 改前 | 改后 | 旧行现状（HEAD · 已失效） | 新行原文（HEAD · 逐字） |
|---:|---:|---|---|---|---|---|
| 1 | 92 | `XF_IO_NO_STREAM` | `include/XF/Core/Status.h:107` | `include/XF/Core/Status.h:110` | #define XF_NOT_IMPLEMENTED      XF_MAKE_STATUS(XF_S… | #define XF_IO_NO_STREAM         XF_MAKE_STATUS(XF_SEG_CORE, 8)   ///< 宿主未注册流回调：内核无从写出（宿主集成问题） |
| 2 | 93 | `XF_IO_OPEN_FAILED` | `include/XF/Core/Status.h:234` | `include/XF/Core/Status.h:240` | * MILD（语义是"可忽略的降级"）。而"磁盘满 / 目录不可写 / 宿主没注册写 | #define XF_IO_OPEN_FAILED       XF_MAKE_STATUS(XF_SEG_IO, 1)      ///< 打开失败：路径非法/权限不足/目录不存在 |
| 3 | 94 | `XF_IO_WRITE_FAILED` | `include/XF/Core/Status.h:235` | `include/XF/Core/Status.h:241` | * 回调"是一次真实的、用户可处置的失败，归到 MILD 等于邀请调用方忽略一次 | #define XF_IO_WRITE_FAILED      XF_MAKE_STATUS(XF_SEG_IO, 2)      ///< 写出或刷盘失败：磁盘满/短写（落盘产物不可信） |
| 4 | 95 | `XF_IO_MALFORMED` | `include/XF/Core/Status.h:236` | `include/XF/Core/Status.h:242` | * 已经丢了数据的操作；且它与"该格式尚未实现"共用一码，调用方无法区分 | #define XF_IO_MALFORMED         XF_MAKE_STATUS(XF_SEG_IO, 3)      ///< 数据畸形：语法错误/截断（已拒绝，未产生半个模型） |
| 5 | 96 | `XF_IO_BOMB` | `include/XF/Core/Status.h:237` | `include/XF/Core/Status.h:243` | * 能力缺失与操作失败——而这两者正确反应完全相反（前者跳过，后者重试/报错）。 | #define XF_IO_BOMB              XF_MAKE_STATUS(XF_SEG_IO, 4)      ///< 超出限额：实例数/递归深度/展开体积超上限 |
| 6 | 97 | `XF_IO_UNSUPPORTED` | `include/XF/Core/Status.h:238` | `include/XF/Core/Status.h:244` | * 分级判据同 XK IO 段（L2 系列）经 R241 裁决的先例。 | #define XF_IO_UNSUPPORTED       XF_MAKE_STATUS(XF_SEG_IO, 5)      ///< 格式/特性在当前版本不支持（MILD，可降级） |
| 7 | 98 | `XF_MATH_SINGULAR` | `include/XF/Core/Status.h:116` | `include/XF/Core/Status.h:119` | * 奇异（改初值/换算法）、不收敛（松弛/改判据/改步长）、求值越界（缩区间）。 | #define XF_MATH_SINGULAR        XF_MAKE_STATUS(XF_SEG_MATH, 1)   ///< 奇异：矩阵不可逆/退化切线/零向量归一化 |
| 8 | 99 | `XF_MATH_NO_CONVERGE` | `include/XF/Core/Status.h:117` | `include/XF/Core/Status.h:120` | * 再细的分类属数值方法内部细节，内核不重复表达。 | #define XF_MATH_NO_CONVERGE     XF_MAKE_STATUS(XF_SEG_MATH, 2)   ///< 迭代不收敛（牛顿/投影/自适应细分） |
| 9 | 100 | `XF_MESH_NOT_FOUND` | `include/XF/Core/Status.h:130` | `include/XF/Core/Status.h:133` | /* ────────────────────────────────────────────────… | #define XF_MESH_NOT_FOUND       XF_MAKE_STATUS(XF_SEG_MESH, 1)   ///< 实体不存在（节点/单元/面/集） |
| 10 | 101 | `XF_MESH_DUPLICATE` | `include/XF/Core/Status.h:131` | `include/XF/Core/Status.h:134` | * 网格段（L3） | #define XF_MESH_DUPLICATE       XF_MAKE_STATUS(XF_SEG_MESH, 2)   ///< 重复实体（编号冲突/节点重合） |
| 11 | 102 | `XF_MESH_DEGENERATE` | `include/XF/Core/Status.h:132` | `include/XF/Core/Status.h:135` | * ─────────────────────────────────────────────────… | #define XF_MESH_DEGENERATE      XF_MAKE_STATUS(XF_SEG_MESH, 3)   ///< 退化单元（零体积/零面积/负雅可比） |
| 12 | 103 | `XF_MESH_NON_MANIFOLD` | `include/XF/Core/Status.h:133` | `include/XF/Core/Status.h:136` | #define XF_MESH_NOT_FOUND       XF_MAKE_STATUS(XF_S… | #define XF_MESH_NON_MANIFOLD    XF_MAKE_STATUS(XF_SEG_MESH, 4)   ///< 非流形：边被超过两个单元共享 |
| 13 | 104 | `XF_MATL_STATE_INVALID` | `include/XF/Core/Status.h:221` | `include/XF/Core/Status.h:227` | #define XF_SOLVER_NO_STEP            XF_MAKE_STATUS… | #define XF_MATL_STATE_INVALID   XF_MAKE_STATUS(XF_SEG_MATERIAL, 1) ///< 本构状态量非法（硬化变量越界/非单调） |
| 14 | 105 | `XF_MATL_YIELD` | `include/XF/Core/Status.h:222` | `include/XF/Core/Status.h:228` | #define XF_SOLVER_COSI_MODEL_FAIL    XF_MAKE_STATUS… | #define XF_MATL_YIELD           XF_MAKE_STATUS(XF_SEG_MATERIAL, 2) ///< 塑性返回映射失败（应力修正量超上限） |
| 15 | 106 | `XF_WRONG_DOMAIN` | `include/XF/Core/Status.h:103` | `include/XF/Core/Status.h:106` | #define XF_BAD_PARAM            XF_MAKE_STATUS(XF_S… | #define XF_WRONG_DOMAIN         XF_MAKE_STATUS(XF_SEG_CORE, 4)   ///< 跨域引用（句柄所属 Analysis 与当前不一致） |
| 16 | 114 | `XF_ELEM_TYPE_MISMATCH` | `include/XF/Core/Status.h:138` | `include/XF/Core/Status.h:141` | /* ────────────────────────────────────────────────… | #define XF_ELEM_TYPE_MISMATCH   XF_MAKE_STATUS(XF_SEG_ELEM, 1)    ///< 单元类型与所求数据族不匹配 |
| 17 | 115 | `XF_ELEM_JACOBIAN` | `include/XF/Core/Status.h:139` | `include/XF/Core/Status.h:142` | * 单元段（L5） | #define XF_ELEM_JACOBIAN        XF_MAKE_STATUS(XF_SEG_ELEM, 2)    ///< 雅可比退化或行列式非正 |
| 18 | 116 | `XF_ELEM_NOT_SUPPORTED` | `include/XF/Core/Status.h:140` | `include/XF/Core/Status.h:143` | * ─────────────────────────────────────────────────… | #define XF_ELEM_NOT_SUPPORTED   XF_MAKE_STATUS(XF_SEG_ELEM, 3)    ///< 该单元族尚未实现此能力（MILD） |
| 19 | 117 | `XF_FIELD_PERM_NOT_BIJECTIVE` | `include/XF/Core/Status.h:189` | `include/XF/Core/Status.h:193` | * 的分配人统一发出，任何工作流**不得自行取号**，只能登记待分配语义。 | #define XF_FIELD_PERM_NOT_BIJECTIVE XF_MAKE_STATUS(XF_SEG_FIELD, 1) ///< 置换非双射（重复号/漏号） |
| 20 | 118 | `XF_FIELD_PERM_VERIFY_FAILED` | `include/XF/Core/Status.h:190` | `include/XF/Core/Status.h:194` | * | #define XF_FIELD_PERM_VERIFY_FAILED  XF_MAKE_STATUS(XF_SEG_FIELD, 2)  ///< 逆置换回读逐位比对不一致 |
| 21 | 119 | `XF_FIELD_SUBSET_INVALID` | `include/XF/Core/Status.h:191` | `include/XF/Core/Status.h:195` | * 粒度判据沿用数学段：**调用方能采取的不同动作**，而非穷举失败原因。 | #define XF_FIELD_SUBSET_INVALID      XF_MAKE_STATUS(XF_SEG_FIELD, 3)  ///< 子集索引越界/非单调/重名 |
| 22 | 120 | `XF_FIELD_RANK_MISMATCH` | `include/XF/Core/Status.h:192` | `include/XF/Core/Status.h:196` | * ─────────────────────────────────────────────────… | #define XF_FIELD_RANK_MISMATCH       XF_MAKE_STATUS(XF_SEG_FIELD, 4)  ///< 提取后线性无关 DOF 计数与掩码预期不符 |
| 23 | 121 | `XF_FIELD_DOFMAP_STALE` | `include/XF/Core/Status.h:193` | `include/XF/Core/Status.h:197` | #define XF_FIELD_PERM_NOT_BIJECTIVE XF_MAKE_STATUS(… | #define XF_FIELD_DOFMAP_STALE        XF_MAKE_STATUS(XF_SEG_FIELD, 5)  ///< 场规格与子集/置换不同源（场与矩阵已错位） |
| 24 | 122 | `XF_FIELD_WEIGHT_ROW` | `include/XF/Core/Status.h:194` | `include/XF/Core/Status.h:198` | #define XF_FIELD_PERM_VERIFY_FAILED  XF_MAKE_STATUS… | #define XF_FIELD_WEIGHT_ROW          XF_MAKE_STATUS(XF_SEG_FIELD, 6)  ///< 插值权重行和偏离 1 超容差 |
| 25 | 123 | `XF_MESH_NOT_PARTITIONED` | `include/XF/Core/Status.h:172` | `include/XF/Core/Status.h:176` | *   字面写法，门禁就判成「声明落在注释内」。门禁会扫到**关于它自己的说明 | #define XF_MESH_NOT_PARTITIONED      XF_MAKE_STATUS(XF_SEG_MESH, 5) ///< 网格未做域划分（补救：改用单域或先划分） |
| 26 | 124 | `XF_MESH_DOF_MISMATCH` | `include/XF/Core/Status.h:173` | `include/XF/Core/Status.h:177` | *   文字**——这正是 `24 篇 §8.2`「语义规则必须先剥注释」要防的那类问题， | #define XF_MESH_DOF_MISMATCH         XF_MAKE_STATUS(XF_SEG_MESH, 6) ///< DOF 布局与 dofMap 不同步（补救：… |
| 27 | 125 | `XF_MESH_NOT_SEWN` | `include/XF/Core/Status.h:174` | `include/XF/Core/Status.h:178` | *   在此由它自己表演了一遍。 | #define XF_MESH_NOT_SEWN             XF_MAKE_STATUS(XF_SEG_MESH, 7) ///< 未缝合即查询派生索引（先 `XfMesh_S… |
| 28 | 126 | `XF_MESH_NOT_CONFORMING` | `include/XF/Core/Status.h:175` | `include/XF/Core/Status.h:179` | * ─────────────────────────────────────────────────… | #define XF_MESH_NOT_CONFORMING       XF_MAKE_STATUS(XF_SEG_MESH, 8) ///< 存在悬挂节点（缝合后仍有自由边/孤立点） |
| 29 | 127 | `XF_MESH_BAD_ORIENTATION` | `include/XF/Core/Status.h:176` | `include/XF/Core/Status.h:180` | #define XF_MESH_NOT_PARTITIONED      XF_MAKE_STATUS… | #define XF_MESH_BAD_ORIENTATION      XF_MAKE_STATUS(XF_SEG_MESH, 9) ///< 定向传播遇奇环（法向不可全局一致） |
| 30 | 128 | `XF_MATH_DOMAIN` | `include/XF/Core/Status.h:118` | `include/XF/Core/Status.h:121` | * ─────────────────────────────────────────────────… | #define XF_MATH_DOMAIN          XF_MAKE_STATUS(XF_SEG_MATH, 3)   ///< 求值超出参数域（映射/样条/积分点越界） |
| 31 | 128 | `XF_MATH_DOMAIN` | `Solver/Fatigue.h:203` | `Solver/Fatigue.h:425` | double   _pad0;        ///< 显式填充至 8 字节对齐 | *         XF_MATH_DOMAIN（**不是错误**：外推段本就不该用，需换曲线）；曲线 |
| 32 | 129 | `XF_LINALG_BACKEND_CAP` | `include/XF/Core/Status.h:154` | `include/XF/Core/Status.h:158` | #define XF_LINALG_ORDER_REJECT     XF_MAKE_STATUS(X… | #define XF_LINALG_BACKEND_CAP      XF_MAKE_STATUS(XF_SEG_LINALG, 9)  ///< 已注册后端不满足请求的能力约束 |
| 33 | 137 | `XF_CONSTRAINT_RANK_DEFICIENT` | `include/XF/Core/Status.h:202` | `include/XF/Core/Status.h:206` | * | #define XF_CONSTRAINT_RANK_DEFICIENT XF_MAKE_STATUS(XF_SEG_FORM, 1) ///< 约束矩阵秩亏（约束冗余或互斥） |
| 34 | 138 | `XF_CONSTRAINT_CONFLICT` | `include/XF/Core/Status.h:203` | `include/XF/Core/Status.h:207` | * 同上，由项目负责人统一分配。`Form/Constraint.h` 与 `Form/Contact… | #define XF_CONSTRAINT_CONFLICT       XF_MAKE_STATUS(XF_SEG_FORM, 2) ///< 约束相互矛盾（如同节点既 SPC 又 Dir… |
| 35 | 139 | `XF_CONTACT_PENETRATION` | `include/XF/Core/Status.h:204` | `include/XF/Core/Status.h:208` | * 在并行情形下各自提出了序号，现合并到本段。 | #define XF_CONTACT_PENETRATION       XF_MAKE_STATUS(XF_SEG_FORM, 3) ///< 穿透超限（超过容许比例） |
| 36 | 140 | `XF_CONTACT_CHATTER` | `include/XF/Core/Status.h:205` | `include/XF/Core/Status.h:209` | * ─────────────────────────────────────────────────… | #define XF_CONTACT_CHATTER           XF_MAKE_STATUS(XF_SEG_FORM, 4) ///< 接触状态抖动（开闭/滑移粘着振荡） |
| 37 | 141 | `XF_CONTACT_FRICTION_STATE` | `include/XF/Core/Status.h:206` | `include/XF/Core/Status.h:210` | #define XF_CONSTRAINT_RANK_DEFICIENT XF_MAKE_STATUS… | #define XF_CONTACT_FRICTION_STATE    XF_MAKE_STATUS(XF_SEG_FORM, 5) ///< 摩擦状态振荡（滑移符号反复变号） |
| 38 | 142 | `XF_MESH_SYMMETRY_BROKEN` | `include/XF/Core/Status.h:177` | `include/XF/Core/Status.h:181` | #define XF_MESH_DOF_MISMATCH         XF_MAKE_STATUS… | #define XF_MESH_SYMMETRY_BROKEN      XF_MAKE_STATUS(XF_SEG_MESH, 10) ///< 对称性五项全链路校验不通过（详见 `Sym… |
| 39 | 142 | `XF_MESH_SYMMETRY_BROKEN` | `Status.h:177` | `Status.h:181` | #define XF_MESH_DOF_MISMATCH         XF_MAKE_STATUS… | #define XF_MESH_SYMMETRY_BROKEN      XF_MAKE_STATUS(XF_SEG_MESH, 10) ///< 对称性五项全链路校验不通过（详见 `Sym… |
| 40 | 143 | `XF_SOLVER_NO_CONVERGE` | `include/XF/Core/Status.h:211` | `include/XF/Core/Status.h:215` |  | #define XF_SOLVER_NO_CONVERGE        XF_MAKE_STATUS(XF_SEG_SOLVER, 1) ///< 迭代达上限仍未满足准则（数值结果，非内核… |
| 41 | 143 | `XF_SOLVER_NO_CONVERGE` | `Status.h:211-212` | `Status.h:215-216` |  ⏎ /* ─────────────────────────────────────────────… | #define XF_SOLVER_NO_CONVERGE        XF_MAKE_STATUS(XF_SEG_SOLVER, 1) ///< 迭代达上限仍未满足准则（数值结果，非内核… |
| 42 | 144 | `XF_SOLVER_STEP_CUTBACK_MAX` | `include/XF/Core/Status.h:213` | `include/XF/Core/Status.h:217` | * 求解段（L8） | #define XF_SOLVER_STEP_CUTBACK_MAX   XF_MAKE_STATUS(XF_SEG_SOLVER, 2) ///< 步长二分达上限（无法再缩小） |
| 43 | 145 | `XF_SOLVER_SNAPBACK` | `include/XF/Core/Status.h:214` | `include/XF/Core/Status.h:218` | * ─────────────────────────────────────────────────… | #define XF_SOLVER_SNAPBACK           XF_MAKE_STATUS(XF_SEG_SOLVER, 3) ///< 弧长法检测到 snap-back（需换弧… |
| 44 | 146 | `XF_SOLVER_ENERGY_DIVERGE` | `include/XF/Core/Status.h:215` | `include/XF/Core/Status.h:219` | #define XF_SOLVER_NO_CONVERGE        XF_MAKE_STATUS… | #define XF_SOLVER_ENERGY_DIVERGE     XF_MAKE_STATUS(XF_SEG_SOLVER, 4) ///< 能量平衡发散（数值结果不可信） |
| 45 | 147 | `XF_SOLVER_COUPLE_NOT_CONV` | `include/XF/Core/Status.h:216` | `include/XF/Core/Status.h:220` | ///< 细节走 `XfConvergeFault`，**不入状态码**（`00 篇 §1.1`） | #define XF_SOLVER_COUPLE_NOT_CONV    XF_MAKE_STATUS(XF_SEG_SOLVER, 5) ///< 耦合不收敛（位移-力相对变化或相位差超限） |
| 46 | 162 | `数据不变量被破坏（内部一致性检查失败）` | `Status.h:106` | `Status.h:109` | #define XF_WRONG_DOMAIN         XF_MAKE_STATUS(XF_S… | #define XF_INVALID_DATA         XF_MAKE_STATUS(XF_SEG_CORE, 7)   ///< 数据不变量被破坏（内部一致性检查失败） |
| 47 | 287 | ``细节走 `XfConvergeFault`，**不入状态码**`` | `Status.h:211-212` | `Status.h:216` |  ⏎ /* ─────────────────────────────────────────────… | ///< 细节走 `XfConvergeFault`，**不入状态码**（`00 篇 §1.1`） |
| 48 | 299 | `XF_INVALID_DATA` | `include/XF/Core/Status.h:106` | `include/XF/Core/Status.h:109` | #define XF_WRONG_DOMAIN         XF_MAKE_STATUS(XF_S… | #define XF_INVALID_DATA         XF_MAKE_STATUS(XF_SEG_CORE, 7)   ///< 数据不变量被破坏（内部一致性检查失败） |

### 12.3 保留未改的清单（**0 处保留** ⇒ 明细为空 + 原因）

| 保留类别 | 处数 | 说明 |
|---|---:|---|
| 候选不唯一（需人工择一） | **0** | §11 表内本文档 48 处**逐处**为「唯一解（原始）」或「唯一解（精化）」⇒ **无待择一组** |
| D 轴历史快照 | **0** | 本文档**无**「行号以某 commit / 工作区快照为准」自述 ⇒ 不属 §11.3 的 B3 清单 |
| 非目标头 | **216** | 指向 `IO/Stream.h` / `IO/MeshIO.h` / `Math/Tensor.h` / `Form/*.h` / `src/**` / `tools/**` 等**别的目标** ⇒ **本批一律不动**（批 1 §11.3 已分桶登记） |

### 12.4 复算命令（本批 · 可逐字重放）

```bash
# ① pin 自查：两个目标头自 9ac4405 起 blob 是否变更（变更 ⇒ 候选行号失效 ⇒ 停手）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && for f in include/XF/Solver/Fatigue.h include/XF/Core/Status.h; \
  echo "$f"; git rev-parse 9ac4405:$f; git rev-parse HEAD:$f; done'
# ② 被引文档内目标头引用的全集枚举（宽松模式，含全角冒号 / 「行 N」变体）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b2/scan_loose.py'
# ③ 独立推导新行号（按「XF 码在目标头的唯一定义行」）+ 与批 1 §11 互校
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b2/derive.py'
# ④ 订正落盘（含「除行号外无文字改动」自检）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b2/apply_ledger.py'
# ⑤ 逐处逐字校验（48/48）+ 8 处抽核对照
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b2/verify_final.py'
# ⑥ 六道门禁 + 队列（常规档；⚠ 禁 --strict）+ 差异概览
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/lint.py --root . && \
  python3 tools/plancheck.py --root . && python3 tools/enccheck.py --root . && \
  python3 tools/prose_matrix_check.py --root . && python3 tools/failmatrix.py --root . && \
  python3 tools/ruling_ref_check.py --root . && python3 tools/dispatch.py --check'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git -c core.quotePath=false diff --stat -- docs/DEFECTS/evidence/'
```

### 12.5 门禁读数（本批实测 · **常规档** · 禁 `--strict`）

| 门禁 | 命令 | 读数 | rc |
|---|---|---|---:|
| 静态检查 G3 | `python3 tools/lint.py --root .` | 扫描 **253** 文件 · 发现 **0** 处 | **0** |
| 盒式头 | `python3 tools/plancheck.py --root .` | 扫描 **213** 文件 · 发现 **0** 处 | **0** |
| 编码 | `python3 tools/enccheck.py --root .` | 扫描 **455** 个文本文件 · 发现 **0** 处（替换字符 0 · 非 UTF-8 0） | **0** |
| 散文矩阵 | `python3 tools/prose_matrix_check.py --root .` | **rc=0**（PM002 逐码分布 `XF_BAD_PARAM` 11；PM004 `XF_NOT_IMPLEMENTED` 166 / `XF_OVERFLOW` 134 / `XF_LINALG_ILL_COND` 2） | **0** |
| 失败矩阵 G14 | `python3 tools/failmatrix.py --root .` | 扫描 **69** 个公共头 · **违规 0** · 告警 **197**（W003 6 / W005 191）· 登记 **11** | **0** |
| 裁定引用闭合 | `python3 tools/ruling_ref_check.py --root .` | **一致**（撞号 **0** · 悬空 **0**） | **0** |
| 队列 G13 | `python3 tools/dispatch.py --check` | 队列 **293** 项 · **校验通过**（分布为活计数） | **0** |

### 12.6 未决问题与反向风险（**如实登记**）

1. ⚠ **台账的前提（51 处告警）已被后续执行消解** —— 本批实跑 `failmatrix.py`：**W002 = 0**（告警 197 = W003 6 + W005 191）⇒
   ⇒ 台账 §3 的 42 条 W002 **已不是当前门禁输出** ⇒ 「文件:行」列现在表示的是「**该码在 `Status.h` 的定义行**」这一**定位指针**（本批即按此口径订正）。
   ⇒ **但台账 §0 / §1 / §10 的「51 处告警」统计口径本身已陈旧** —— 那是**结论文字**，按纪律 2「不许动结论」**本批未改** ⇒ **登记为未决**（建议下批或负责人裁定：台账是否整体改写为「历史快照 + 现况」双栏）。
2. ⚠ **反向风险（若不订正）**：48 处指针全部指向**错误的行**（例：`Status.h:116` 现在是散文行、根本不是 `XF_MATH_SINGULAR`）⇒ 读者按台账定位会落到**无关代码**上。
3. ⚠ **反向风险（若订正）**：台账从「2026-10-20 那次门禁输出的逐字记录」变成「**当前定义行**的定位表」⇒ ⇒ **该列不再可与门禁输出逐字比对** ⇒ 本批已在 §12.6 第 1 条**显式登记**该口径变更（⇒ **消音不消迹**）。
4. ⚠ **本批未覆盖**：`fatigue_curve_channel.md`（约 53 处）· 其它目标头（`Sparse.h` / `Convergence.h` / `Oper.h` / `Precond.h` …）· `L####` 行号族 ⇒ 均**留待后续批次**。
5. ⚠ **并行态读数**：本批跑门禁时仓内有**他人并发改动**（`.github/workflows/ci.yml` · `tools/depscan.py` · `tools/determinism.py` · `tools/gen_stub.py` · `tests/Gate/TestGateCounterexamples.cpp` 等在本批读数窗口内变为 `M`）⇒ ⇒ 门禁读数是**该时刻**的快照；本批**只改 Markdown**，未触碰任何参与门禁判定的源码 ⇒ **未引入**新的判定变化 ⇒ ⇒ **本批写面可核**：`git status --porcelain` 中属本批的**仅 2 个 `M`**（`g14_warning_ledger.md` · `hdr_line_ref_audit.md`）· 暂存区**为空**（未 `git add` / `commit` / `push`）。

---

## 13. 订正执行记录 —— `DOC-LINE-REF-STALE` **批 3**（被引文档 = `fatigue_curve_channel.md`）

> **性质**：**批 1（§11）订正单的第二份落地**（第一份 = 批 2 的 `g14_warning_ledger.md`）。
> **被引文档**：`docs/DEFECTS/evidence/fatigue_curve_channel.md`（**本批唯一**）⇒ 批 2 留下的 `fatigue_curve_channel.md`（约 53 处）**本批收口**。
> **写面**：仅 `fatigue_curve_channel.md` + 本文件（**追加 §13；§11 / §12 及以前一字未改**）⇒ **未改**任何公共头 / 源文件 / 其它文档。
> **基准 commit**：pin `9ac4405` · HEAD `3ef81d9`（观测 2026-10-24，WSL / Ubuntu-26.04）⇒ **两个目标头自 pin 起 blob 逐字未变**
> （`Fatigue.h` = `bb2881bc5df51c9b22493b69fc5943f6e0ddd8a9` · `Status.h` = `f9d3f01ce70f7ba8312a3fd28ae9298f459516bf`）
> ⇒ ⇒ **批 1 的候选行号仍然有效**（本批**自行复核**，未照抄负责人结论）。
> **暂存脚本**（`build/` 已 gitignore ⇒ 不进仓）：`build/stale-b3/{00_probe.sh,scan_doc.py,scan_bare.py,scan_bare2.py,
> pull_sites.py,dump_sites.py,write_time.py,drift_analyze.py,precheck.py,apply.py,gen_sec13.py,verify_final.py,run_gates.sh}`。

### 13.0 一句话结论

| 桶 | 处数 | 本批处置 |
|---|---:|---|
| **订正（改行号 · 内容逐字未变）** | **37** | **已落到 `fatigue_curve_channel.md`**（改动 **33** 行；引用总数改前改后均 **69**） |
| 保留 · 内容已变（D 轴历史引用） | **29** | 被引内容在 HEAD **已消失 / 区间已变 / 关联断言已不成立** ⇒ 改指即造假陈述 ⇒ **原样保留 + 逐条说明** |
| 保留 · 无须动（仍正确） | **3** | 同号内容在 HEAD **仍逐字相同** ⇒ **一行未改** |
| 保留 · 非目标头（指向**别的 `.h`**） | **73** | 一律不动（复算：`scan_doc.py` → `OTHER_REFS=73`） |

⇒ **69 处目标头引用逐处处理完**（37 改 + 29 保留 + 3 无须动）⇒ ⇒ **本批与批 2 的差别在「有一半不能改」**：
⇒ 被引文档 `fatigue_curve_channel.md` 是**取证快照**（自述「取证基线 = HEAD `13b3883`」）⇒ 其中 **29 处**指向的内容**在 HEAD 已变化或消失** ⇒ 改指会把「基线态事实」挂到「HEAD 的别处」。

### 13.1 订正口径（沿用 §11.1 三轴 + 本批两条新增判据，**未放宽**）

| 轴 / 判据 | 本批怎么判 | 结果 |
|---|---|---|
| **W**（写出时对否） | 目标头在**文档自述基线 `13b3883`**（§11.1「**自述则取自述**」）处，被引行**是否含断言** | **69/69 全部命中** ⇒ 全是**活指针漂移** ⇒ **只改行号，结论文字一字不动** |
| **D**（文档自述历史引用） | 文档自述「全部行号以某 commit / 快照为准」 | 本文档**自述行号口径**（§1.1「本报告所有行号取自上述基线」）⇒ 但**它自述的是「取证基线」**（引用**当时**的原文）⇒ 与批 2 的台账（活指针表）**不同类** ⇒ 见 13.7-① |
| **M**（断言对象 vs 定位指针） | 逐处人读 | **69 处里 37 处是定位指针且内容逐字未变 ⇒ 可改**；**29 处内容已变 ⇒ 不可改**；**3 处无须动** |
| **＋新增①** | 被引内容在 HEAD 是否**逐字存在且唯一定位** | **37 处是** ⇒ 改指后【事实】**仍可逐字复核** |
| **＋新增②** | 被引内容在 HEAD 是否**已消失 / 区间已变 / 关联断言已不成立** | **29 处是** ⇒ 改指 = 把基线态陈述挂到 HEAD 的别处 ⇒ **造假** ⇒ **一律保留** |

⚠ **批 1 对本文件的分类已被本批订正**：§11.2 把本文件 **33 处**标为「B1-自始误引」⇒ **那是量具口径错**——批 1 用 `7ecbb41`（本文件**最后一次改动的 commit**）作基线，
而本文件**自述**的取证基线是 `13b3883`（该 commit 上 `Fatigue.h` 仅 **261** 行、`7ecbb41` 已 **306** 行）⇒ 按 §11.1「自述则取自述」⇒ 本文件 **69 处全部是「活指针漂移」**。
⇒ **本批不继承该误分类**（复算命令见 §13.5 ③）。

### 13.2 逐条订正（**37** 处 · 改前 → 改后 + 判定依据）

> **列义**：`改前/改后` = 被引文档里的引用全串（含头名前缀 / 裸续引）· `判定依据` = 改指的机械判据。
> **统一判据**：被引内容在 HEAD **逐字存在**且**唯一定位** ⇒ 改指后【事实】仍可逐字复核 ⇒ **只改行号**。

| # | 文档行 | 改前 | 改后 | 判定依据 |
|---:|---|---|---|---|
| 1 | 16 | `include/XF/Solver/Fatigue.h:184-185` | `include/XF/Solver/Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 2 | 16 | ``:223-225`` | ``:441-443`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 3 | 16 | ``:204-207`` | ``:411-414`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 4 | 17 | `Fatigue.h:154` | `Fatigue.h:303` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 5 | 17 | ``:169`` | ``:318`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 6 | 30 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 7 | 91 | `include/XF/Solver/Fatigue.h:138` | `include/XF/Solver/Fatigue.h:284` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 8 | 92 | `Fatigue.h:154` | `Fatigue.h:303` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 9 | 93 | `Fatigue.h:169` | `Fatigue.h:318` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 10 | 94 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 11 | 95 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 12 | 96 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 13 | 126 | `Fatigue.h:138` | `Fatigue.h:284` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 14 | 128 | `Fatigue.h:157-169` | `Fatigue.h:306-318` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 15 | 130 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 16 | 131 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 17 | 170 | `Fatigue.h:142` | `Fatigue.h:288` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 18 | 188 | `Fatigue.h:34` | `Fatigue.h:46` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 19 | 189 | `Fatigue.h:160-161` | `Fatigue.h:309-310` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 20 | 238 | ``:154`` | ``:303`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 21 | 239 | ``:169`` | ``:318`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 22 | 240 | `Fatigue.h:149-151` | `Fatigue.h:296-298` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 23 | 241 | `Fatigue.h:149-151` | `Fatigue.h:296-298` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 24 | 242 | `Fatigue.h:34` | `Fatigue.h:46` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 25 | 243 | ``:160-161`` | ``:309-310`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 26 | 245 | `Fatigue.h:149-151` | `Fatigue.h:296-298` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 27 | 255 | `Fatigue.h:34` | `Fatigue.h:46` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 28 | 399 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 29 | 539 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 30 | 540 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 31 | 549 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 32 | 559 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 33 | 615 | `include/XF/Solver/Fatigue.h:204-207` | `include/XF/Solver/Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 34 | 633 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 35 | 634 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 36 | 634 | ``:204-207`` | ``:411-414`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |
| 37 | 648 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号 |

### 13.3 保留未改的清单（**29** 处 · 原样保留 + 原因）

> **保留理由**（与被引文档 `fatigue_curve_channel.md` §13.3 逐条说明互补）：该文档是**取证快照** ⇒ 其【事实】断言描述的是**基线 `13b3883` 态**；
> 下列 29 处指向的内容**在 HEAD 已消失 / 区间已变 / 关联断言已不成立** ⇒ **改指会把「基线态陈述」挂到「HEAD 的别处」⇒ 造伪陈述** ⇒ **一律保留**。
| 原因分类 | 处数 | 文档行 · 旧引用 |
|---|---:|---|
| 内容已消失（HEAD 无逐字对应行） | 15 | L98 · `Fatigue.h:28-31`<br>L129 · `Fatigue.h:173-181`<br>L131 · `Fatigue.h:211-218`<br>L135 · `include/XF/Solver/Fatigue.h:171-181`<br>L151 · `Fatigue.h:247-249`<br>L151 · `:177-178`<br>L153 · `Fatigue.h:227-256`<br>L170 · `Fatigue.h:180-181`<br>L189 · `Fatigue.h:145-146`<br>L243 · `Fatigue.h:145-146`<br>L255 · `Fatigue.h:173`<br>L375 · `Fatigue.h:173`<br>L543 · `Fatigue.h:173`<br>L564 · `Fatigue.h:173`<br>L672 · `Fatigue.h:173` |
| 区间形态已变（内容仍在但区间不等长） | 3 | L109 · `Fatigue.h:89-98`<br>L170 · `Fatigue.h:116-127`<br>L602 · `Fatigue.h:116-127` |
| 关联断言在 HEAD 已不成立（改指即造伪陈述） | 3 | L269 · `include/XF/Solver/Fatigue.h:51-55`<br>L550 · `Fatigue.h:51-55`<br>L643 · `Fatigue.h:51-55` |
| 本报告已逐字引用该块（块前缀 = 基线行号 ⇒ 指针须与块同制） | 3 | L127 · `Fatigue.h:90-96`<br>L129 · `Fatigue.h:90-96`<br>L179 · `include/XF/Solver/Fatigue.h:149-151` |
| 在逐字引用块 / 自检日志内（录的是当时事实） | 5 | L476 · `include/XF/Solver/Fatigue.h:151`<br>L718 · `include/XF/Solver/Fatigue.h:184`<br>L719 · `include/XF/Solver/Fatigue.h:175`<br>L720 · `include/XF/Solver/Fatigue.h:151`<br>L721 · `include/XF/Solver/Fatigue.h:178` |
| **合计** | **29** | —— |

### 13.4 无须动的 **3** 处（**同号内容在 HEAD 仍逐字相同**）

| 文档行 | 引用 | 判据 |
|---|---|---|
| 166 | `include/XF/Core/Status.h:107` | `XF_NOT_IMPLEMENTED` 的定义行 ⇒ HEAD 仍在 `:107` ⇒ 无须动 |
| 166 | `:246-258` | 「**MILD 不等于成功**」散文块 ⇒ HEAD 仍在 `:246-258`（逐字相同）⇒ 无须动 |
| 672 | `Fatigue.h:11-13` | 文件头「寿命评估必须是『循环』…」三行 ⇒ HEAD 仍在 `:11-13`（逐字相同）⇒ 无须动 |

### 13.5 复算命令（本批 · 可逐字重放）

```bash
# ① pin 自查：两目标头自 9ac4405 起 blob 是否变更（变更 ⇒ 候选行号失效 ⇒ 停手）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && for f in include/XF/Solver/Fatigue.h include/XF/Core/Status.h; \
  echo "$f"; git rev-parse 9ac4405:$f; git rev-parse HEAD:$f; done'
# ② 引用全集枚举（显式 `X.h:N` + 裸 `:N` 续引）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/scan_doc.py docs/DEFECTS/evidence/fatigue_curve_channel.md'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/scan_bare2.py'
# ③ 写时基线复核（13b3883 vs 7ecbb41）+ 内容漂移分析（逐行 → HEAD 命中）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/write_time.py && python3 build/stale-b3/drift_analyze.py'
# ④ 订正落盘（幂等；含「除行号外无文字改动」自检）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/apply.py'
# ⑤ 逐处逐字校验（37 改 + 29 保留 + 3 无须动 + 引用集不变 + 抽核 8 处）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/verify_final.py'
# ⑥ 六道门禁 + 队列（常规档；⚠ 禁 --strict）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash build/stale-b3/run_gates.sh'
```

### 13.6 门禁读数（本批实测 · **常规档** · 禁 `--strict`）

| 门禁 | 命令 | 读数 | rc |
|---|---|---|---:|
| 静态检查 G3 | `python3 tools/lint.py --root .` | 扫描 **256** 文件 · 发现 **0** 处 | **0** |
| 盒式头 | `python3 tools/plancheck.py --root .` | 扫描 **215** 文件 · 发现 **0** 处 | **0** |
| 编码 | `python3 tools/enccheck.py --root .` | 扫描 **458** 个文本文件 · 发现 **0** 处（替换字符 0 · 非 UTF-8 0） | **0** |
| 散文矩阵 | `python3 tools/prose_matrix_check.py --root .` | rc=0（PM004 逐码分布 `XF_NOT_IMPLEMENTED` 166 / `XF_OVERFLOW` 134 / `XF_LINALG_ILL_COND` 2；散文里**非承诺提及** 10 处未计入承诺集） | **0** |
| 失败矩阵 G14 | `python3 tools/failmatrix.py --root .` | 扫描 **69** 个公共头 · **违规 0** · 告警 **200**（W003 6 / W005 194）· 登记 **11** | **0** |
| 裁定引用闭合 | `python3 tools/ruling_ref_check.py --root .` | **一致**（撞号 **0** · 悬空 **0**） | **0** |
| 队列 G13 | `python3 tools/dispatch.py --check` | 队列 **293** 项 · **校验通过**（分布为活计数） | **0** |

### 13.7 未决问题与反向风险（**如实登记**）

1. ⚠ **本文件是「取证快照」，不是活指针表** —— 它的行号自述「取自取证基线 `13b3883`」⇒ **29/69 处**指向的内容在 HEAD 已变 ⇒ **改指即造假** ⇒ 本批只改 **37** 处「内容逐字未变」的定位器，
   **并在该文档内追加 §13「两制行号口径」+ 头部 1 行注记**（**非行号改动仅此 2 处，已在此登记**）⇒ ⇒ 文档内同时存在「HEAD 现址」与「基线行号」两制 ⇒ **靠 §13 说明，不可混用**。
   ⇒ **反向风险**：读者若把 §13.3 的旧行号当成 HEAD 现址去定位 ⇒ 仍会落到无关代码上 ⇒ 故 §13.3 逐条给出了「HEAD 上该内容**已消失 / 已变形**」的说明。
2. ⚠ **3 条本文件断言在 HEAD 已不成立**（**登记 · 不在本批订正范围**）：① 「`XfFatigueResult` **无 `structSize`**」⇒ HEAD 该结构体**首字段就是 `structSize`**；
   ② 「`Fatigue.h` **未** include `Entity.h`」⇒ HEAD **已 include**；③ 「**曲线结构体的全部字段**」⇒ HEAD 的 `XfFatigueCurve` **增了 2 个字段**。
   ⇒ 按纪律「不许动结论」**本批未改正文** ⇒ ⇒ **须负责人裁定**是否另批改写这三处断言（属**内容**订正，不是行号订正）。
3. ⚠ **批 1 §11.2 对本文件的 B1/B2 分类已被本批订正**（41 处误判为「自始误引」⇒ 实为「活指针漂移」）⇒ ⇒ §11.2 的表**未改**（本批无权改写 §11）⇒ **以本节 13.1 为准**。
4. ⚠ **量具缺口（已登记，建议下轮修）**：批 1 的 D 轴检测器 `declares_line_baseline()` 要求「**行号**」与「**commit**」**同行** ⇒ 本文档写的是「行号口径：……取自上述基线」（**无 `commit` 字样**）⇒ **未被识别为 D 轴**；
   且 W 轴基线取「文档最后改动 commit」而非「文档**自述**基线」⇒ 本文档被系统性误判。⇒ **建议**：检测器增「自述基线」口径（W 轴取自述 commit；D 轴识别「基线/快照/取证基线」措辞）。
5. ⚠ **本批未覆盖**：其它目标头（`Sparse.h` / `Convergence.h` / `Oper.h` / `Precond.h` …）· `L####` 行号族 ⇒ 均**留待后续批次**。
6. ⚠ **并发态**：仓内另有他人未跟踪产物（`docs/BENCH/flops-model.txt` · `docs/DEFECTS/evidence/cov_anchor_remap.md` · `docs/DEFECTS/evidence/flops_model_note.md` · `src/Elem/ElemKernel/ElemKernelCore.cpp` · `tests/Unit/Elem/`）⇒ **均非本批所写**，本批**未触碰**。
   ⇒ 本批**只改 2 个文件**（`fatigue_curve_channel.md` · 本文件），**未** `git add` / `commit` / `push`。

## 14. 订正执行记录 —— `DOC-LINE-REF-STALE` **批 4**（目标头 `Sparse.h` / `Convergence.h` · **只审计 · 未改目标文档**）

> **性质**：**批 4 审计件**（实测清单 + 逐处判定 + 处置建议）⇒ **未改任何目标文档**。
> **写面**：**仅本文件追加 §14**（§11 / §12 / §13 **逐字未改**）⇒ **未改**任何公共头 / 源文件 / 目标文档 / 门禁工具。
> **目标头**：`include/XF/Linalg/Sparse.h`（HEAD **553** 行）· `include/XF/Solver/Convergence.h`（HEAD **281** 行）。
> **基准 commit**：HEAD `9ab368be71a3233f955c23aff314d3ecb83a72c6`（观测 2026-10-24 · WSL）· **暂存脚本**：`build/task_b4/{extract_refs,measure,gen_sec14,append_sec14,verify}.py`（`build/` 已 gitignore ⇒ 不进仓）。

### 14.0 一句话结论

| 桶 | 处数 | 本批处置 |
|---|---:|---|
| **改指**（活指针漂移 · 被引内容在 HEAD 逐字存在且唯一可定位） | **87** | 建议**只改行号**（结论文字一字不动）· **本批未落**（§14.5-①） |
| **保留**（内容已消失 / 已变形 / 候选不唯一 / 越界 / 强 D 轴取证快照） | **76** | **原样保留** + 逐处说明 HEAD 现状 |
| **无须动**（HEAD 同号内容仍逐字命中） | **119** | **一行未改** |

⇒ **目标文档 32 份 > 1** ⇒ 依派工纪律「目标文档多于 1 个 ⇒ **只做审计报告**」⇒ ⇒ **本批未改任何目标文档**，逐处清单交回负责人**分批**。

⚠ **三条体例**（严格照裁定 240 执行 · **未放宽任何判据**）：① **自述基线优先**（裁定 240 ①）⇒ 逐文档先判「是否自述行号基线」（§14.1）⇒ **强 D 轴一律不改指**；② **逐处分类**（裁定 240 ②）⇒ 同一文档内两种引用可并存 ⇒ 本表**逐处**给处置；③ **改即造假的拒绝逐处留证**（裁定 240 ③）⇒ 每处「保留」都带 HEAD 实测依据。 **量具口径**：**基线 commit 取法** = 自述基线优先，未自述则取该文档末次改动 commit（若该末次改动**本身**是本族行号订正批 ⇒ 取其**父提交**，避开被订正批污染的写入态）；**内容状态量具** = 去注释语义块匹配 + flat 文本匹配 + 标识符序列存活检测（**不按逐字全等** ⇒ 否则 `ILL_COND` → `XF_LINALG_ILL_COND` 这类**族码改名**会被误判成「内容已消失」）。

### 14.1 目标文档清单与**自述基线判定**

> **三档强度**：**强** = 自述「**全部行号**以某 commit / 取证基线为准」⇒ **取证快照 ⇒ 绝不改指**；**弱** = 自述「成稿时刻 / 脚本运行时刻为准」⇒ **时点快照 ⇒ 逐处判**（内容仍在 HEAD 且唯一 ⇒ 可改指；已变 ⇒ 保留）；**无** = 未自述 ⇒ **活指针 ⇒ 可改指**。

| # | 文档 | 自述基线 | 基线 commit | 处数 | 改指 | 保留 | 无须动 | 依据（文档自述原文） |
|---:|---|---|---|---:|---:|---:|---:|---|
| 1 | `abi_enum_comment_stale_refs.md` | **强** | `cd0a2868` | 4 | 0 | 0 | 4 | L6-7「⇒ **本报告全部行号均以该 commit 的工作树内容为准**」 |
| 2 | `abi_fl_dim_value.md` | **强** | `7ecbb41` | 1 | 0 | 0 | 1 | L9 表「**基准 commit** = `7ecbb41`」 |
| 3 | `bench_gate_baseline.md` | **弱** | `658466c9` | 1 | 0 | 0 | 1 | L5「**被测提交** = `658466c9`」 |
| 4 | `codename_family_policy.md` | **弱** | `f065aa2` | 1 | 0 | 0 | 1 | L8「取证基线：`HEAD = f065aa2`」 |
| 5 | `convergence_pure_impl.md` | **弱** | — | 3 | 0 | 3 | 0 | L323「⇒ **本报告的行号以成稿时刻为准**」 |
| 6 | `convergence_rule_gaps.md` | **弱** | `b88f1da` | 54 | 35 | 14 | 5 | L9「⇒ **本报告的行号以 §10.3 自证脚本运行时刻为准**」 |
| 7 | `cov_refresh_stable.md` | **无** | — | 2 | 0 | 0 | 2 | 无行号基线声明 |
| 8 | `dense_contract_cases_v1.md` | **弱** | — | 3 | 1 | 1 | 1 | L162「核对时点：2026-10-20（本文档写作时）」+ L166「引用一律以**符号名**为准，行号只作定位辅助」 |
| 9 | `dense_contract_research.md` | **强** | — | 37 | 0 | 28 | 9 | L35-36「⇒ 本报告的全部行号与语义**以 rev4 为准**」 |
| 10 | `doc_fake_field_name.md` | **无** | — | 7 | 0 | 2 | 5 | 无行号基线声明 |
| 11 | `eigen_general_design.md` | **弱** | — | 9 | 0 | 0 | 9 | L85「其余内容仍是**当时的实测快照**」 |
| 12 | `eigen_general_precheck.md` | **弱** | — | 4 | 1 | 0 | 3 | L260「其余内容仍是**当时的实测快照**」 |
| 13 | `eigen_general_seam.md` | **弱** | — | 3 | 1 | 0 | 2 | L16「**HEAD 基线树**」 |
| 14 | `fatigue_family_ruling_candidates.md` | **强** | `e859696` | 2 | 0 | 0 | 2 | L13「行号基准 = commit `e859696`」 |
| 15 | `fatigue_family_wiring.md` | **强** | `d8e15cb` | 3 | 0 | 3 | 0 | L4-5「**全部行号均以该 commit 的工作区快照为准**」 |
| 16 | `flops_model_note.md` | **强** | `181bc97` | 1 | 0 | 0 | 1 | L14「推导时内核提交 `181bc97`」 |
| 17 | `g14_b_class_plan.md` | **弱** | — | 10 | 2 | 3 | 5 | L14「行号以本文件成稿时为准」+ L299「`Sparse.h` 行号是**本批成稿时的快照**」 |
| 18 | `g14_warning_ledger.md` | **无** | — | 7 | 3 | 2 | 2 | 无行号基线声明（批 2 已落地 48 处订正） |
| 19 | `g15_pm001_ledger.md` | **弱** | `f71f358` | 4 | 4 | 0 | 0 | L14「HEAD = **`f71f358`**」+ L18「⇒ **本表行号以成稿时刻为准**」 |
| 20 | `hdr_line_ref_audit.md` | — | — | 29 | 0 | 4 | 25 | **登记册自身**（§11.1 边界③：只登记、不改） |
| 21 | `ilu_negpivot.md` | **无** | — | 2 | 0 | 0 | 2 | 无行号基线声明 |
| 22 | `ilu_sym_gate_proposal.md` | **无** | — | 16 | 4 | 1 | 11 | 无行号基线声明 |
| 23 | `ilu_symmetry.md` | **无** | — | 2 | 2 | 0 | 0 | 无行号基线声明 |
| 24 | `l8_ctx_impl.md` | **弱** | `7b580dd` | 1 | 1 | 0 | 0 | L3「快照 · HEAD = `7b580dd`」 |
| 25 | `l8_ctx_source_design.md` | **弱** | `5e0af54` | 15 | 11 | 4 | 0 | L3「快照 · HEAD = `5e0af54`」 |
| 26 | `math_noconverge_scope.md` | **弱** | `bf17ec3` | 3 | 3 | 0 | 0 | L3「HEAD = `bf17ec3`」+ L4「⇒ **本报告行号以成稿时刻为准**」 |
| 27 | `order_bw_independent.md` | **弱** | — | 1 | 0 | 0 | 1 | L6「⚠ 该行号为**写报告时**的行号」 |
| 28 | `result_structsize_audit.md` | **强** | `3505de8` | 3 | 0 | 0 | 3 | L9「> **取证基线**：`master` @ `3505de8`」 |
| 29 | `result_structsize_batch_scope.md` | **强** | `cc24ef3` | 1 | 0 | 0 | 1 | L11「> **取证基线**：`master` @ `cc24ef3`」 |
| 30 | `ruling_renumber_occurrences.tsv` | — | — | 26 | 0 | 7 | 19 | L1「基准 commit 80a9d34」· 逐字引用 `queue.json`（决策链不可篡改） |
| 31 | `s2_scope_ruling.md` | **无** | — | 1 | 0 | 0 | 1 | L6「行号锚为**实测当前行号**」 |
| 32 | `solver_fault_outlet.md` | **弱** | `11e3403` | 26 | 19 | 4 | 3 | L3「HEAD = `11e3403`」+ L4「⇒ **本报告行号以成稿时刻为准**」 |

- **强 D 轴 ⇒ 一律不改指**（行号按设计锁定在基线态 ⇒ 改指 = 篡改取证记录 = 造假）⇒ 本批**只登记** + 说明 HEAD 现状；**弱 / 无 D 轴 ⇒ 逐处判**：被引内容在 HEAD **仍在且唯一** ⇒ 可改指，**已变 / 已消失 / 不唯一** ⇒ 保留；**登记册自身 / 台账 ⇒ 永不属可改目标**（§11.1 边界③ + 决策链不可篡改）⇒ **只登记**。

### 14.2 逐处引用清单（**282 处 / 188 组** · 文档行 + 引用原文 + 处置 + 依据）

> **分组口径**：同一文档内**引用串与处置均相同**的处合并为一行（`文档行` 列列全行号）⇒ 同一行出现两次者 = 该行含 2 处同形引用。**「处置」列**：**改指** = 建议只改行号 · **保留** = 原样保留（改指即造假）· **无须动** = 一行未改。**守恒自检见 §14.3**。

| # | 文档 | 文档行 | 引用原文 | 断言文本 | 处置 | 依据（HEAD 实测） |
|---:|---|---|---|---|---|---|
| 1 | `abi_enum_comment_stale_refs.md` | 111 | `include/XF/Solver/Convergence.h:178-180` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 2 | `abi_enum_comment_stale_refs.md` | 112, 113, 250 | `Convergence.h:142` | XF_CMODE_NO_TRANSFER = 5 ///< 无接触力传递（刚体分离，罚过软） | **无须动** | 被引断言文本在 HEAD :142-142 逐字命中（同引用同处置 3 处） |
| 3 | `abi_fl_dim_value.md` | 203 | `include/XF/Solver/Convergence.h:102` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 4 | `bench_gate_baseline.md` | 75 | `Sparse.h:498` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 5 | `codename_family_policy.md` | 129 | `Sparse.h:210` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 6 | `convergence_pure_impl.md` | 182 | `include/XF/Solver/Convergence.h:70-86` | XF_CONV_F_NONE = 0 · XF_CONV_F_DISPLACEMENT_CTRL = 14 | **保留** | 被引断言文本在 HEAD 命中 **2 处** [118, 132] ⇒ 候选不唯一 |
| 7 | `convergence_pure_impl.md` | 191 | `Convergence.h:116-122` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :117-122 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 8 | `convergence_pure_impl.md` | 202 | `Convergence.h:193-201` | XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW | **保留** | 被引断言文本在 HEAD 命中 **2 处** [260, 261] ⇒ 候选不唯一 |
| 9 | `convergence_rule_gaps.md` | 24, 41, 99, 119, 194 | `Convergence.h:138-157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :185-204（同引用同处置 5 处） |
| 10 | `convergence_rule_gaps.md` | 40, 89, 129, 198 | `Convergence.h:129-135` | （纯定位器 · 无断言文本） | **保留** | 被引块仍在但**注释被改** ⇒ 行号已漂，唯一落于 :176（同引用同处置 4 处） |
| 11 | `convergence_rule_gaps.md` | 40, 139, 360 | `Convergence.h:149` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :196-196（同引用同处置 3 处） |
| 12 | `convergence_rule_gaps.md` | 41, 338 | `Convergence.h:139` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :186-186（同引用同处置 2 处） |
| 13 | `convergence_rule_gaps.md` | 43, 90, 360 | `Convergence.h:35` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :42-42（同引用同处置 3 处） |
| 14 | `convergence_rule_gaps.md` | 47, 269 | `Convergence.h:178` | 规则表见 `09 篇 §7.4`（15 条，按序求值命中即返回） · 15 条，按序求值命中即返回 | **保留** | 被引**断言文本已变形**（注释/散文被改）但被引块仍在 :234 ⇒ 改指即造假陈述 ⇒ **保留**（同引用同处置 2 处） |
| 15 | `convergence_rule_gaps.md` | 92 | `Convergence.h:91` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :132-132 |
| 16 | `convergence_rule_gaps.md` | 122, 155, 233, 304 | `Convergence.h:26-27` | 建议动作必须枚举化：批处理、优化内层、交互宿主都要能对建议动作做分支 | **无须动** | 被引断言文本在 HEAD :26-27 逐字命中（同引用同处置 4 处） |
| 17 | `convergence_rule_gaps.md` | 151, 229, 250, 330, 363 | `Convergence.h:142` | XfConvergeAction action; ///< ③ 建议动作（枚举） | **改指** | 被引断言文本在 HEAD **唯一**命中 :182（同引用同处置 5 处） |
| 18 | `convergence_rule_gaps.md` | 163, 280 | `Convergence.h:86` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :127-127（同引用同处置 2 处） |
| 19 | `convergence_rule_gaps.md` | 166, 283 | `Convergence.h:93` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形（同引用同处置 2 处） |
| 20 | `convergence_rule_gaps.md` | 176 | `Convergence.h:178-180` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :234-236 |
| 21 | `convergence_rule_gaps.md` | 199 | `Convergence.h:148` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :195-195 |
| 22 | `convergence_rule_gaps.md` | 203, 205 | `Convergence.h:156` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :203-203（同引用同处置 2 处） |
| 23 | `convergence_rule_gaps.md` | 205 | `Convergence.h:29` | 规则表可被测试穷举 | **无须动** | 被引断言文本在 HEAD :29-29 逐字命中 |
| 24 | `convergence_rule_gaps.md` | 212, 485 | `include/XF/Solver/Convergence.h:178-180` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :234-236（同引用同处置 2 处） |
| 25 | `convergence_rule_gaps.md` | 212 | `Convergence.h:41` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 26 | `convergence_rule_gaps.md` | 241, 251 | `Convergence.h:37` | immutable（故障对象随分析存活，全程只读） | **改指** | 被引断言文本在 HEAD **唯一**命中 :44（同引用同处置 2 处） |
| 27 | `convergence_rule_gaps.md` | 262 | `Convergence.h:83-99` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 28 | `convergence_rule_gaps.md` | 276 | `Convergence.h:178` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :234-234 |
| 29 | `convergence_rule_gaps.md` | 281 | `Convergence.h:87` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :128-128 |
| 30 | `convergence_rule_gaps.md` | 282 | `Convergence.h:88` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :129-129 |
| 31 | `convergence_rule_gaps.md` | 282 | `Convergence.h:102-109` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 32 | `convergence_rule_gaps.md` | 284 | `Convergence.h:97` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :138-138 |
| 33 | `convergence_rule_gaps.md` | 338 | `Convergence.h:165` | （纯定位器 · 无断言文本） | **保留** | 被引块（逐字）在 HEAD 命中 3 处 [199, 212, 236] ⇒ 候选不唯一 |
| 34 | `convergence_rule_gaps.md` | 368 | `Convergence.h:70-86` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 35 | `convergence_rule_gaps.md` | 483 | `include/XF/Solver/Convergence.h:129-135` | （纯定位器 · 无断言文本） | **保留** | 被引块仍在但**注释被改** ⇒ 行号已漂，唯一落于 :176 |
| 36 | `convergence_rule_gaps.md` | 484 | `include/XF/Solver/Convergence.h:138-157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :185-204 |
| 37 | `convergence_rule_gaps.md` | 486 | `include/XF/Solver/Convergence.h:37` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :44-44 |
| 38 | `cov_refresh_stable.md` | 146 | `Convergence.h:105` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 39 | `cov_refresh_stable.md` | 146 | `include/XF/Solver/Convergence.h:105-114` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 40 | `dense_contract_cases_v1.md` | 133 | `Sparse.h:312` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :440-440 |
| 41 | `dense_contract_cases_v1.md` | 177 | `Sparse.h:24-32` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 42 | `dense_contract_cases_v1.md` | 177 | `Sparse.h:24` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 43 | `dense_contract_research.md` | 35, 566, 566 | `Sparse.h:24-32` | Solve 前做 1e-3 随机向量对称性抽查 · 2026-10-20 | **无须动** | 被引断言文本在 HEAD :24-32 逐字命中（同引用同处置 3 处） |
| 44 | `dense_contract_research.md` | 35, 558 | `Sparse.h:239-245` | Solve 前做 1e-3 随机向量对称性抽查 · 2026-10-20 | **保留** | 被引断言文本在 HEAD 命中 **10 处** [26, 71, 91, 122, 137, 156] ⇒ 候选不唯一（同引用同处置 2 处） |
| 45 | `dense_contract_research.md` | 35 | `Sparse.h:270-273` | Solve 前做 1e-3 随机向量对称性抽查 · 2026-10-20 | **保留** | 被引断言文本在 HEAD 命中 **10 处** [26, 71, 91, 122, 137, 156] ⇒ 候选不唯一 |
| 46 | `dense_contract_research.md` | 36, 566, 566, 566, 568 | `Sparse.h:106` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形（同引用同处置 5 处） |
| 47 | `dense_contract_research.md` | 42, 185, 270 | `Sparse.h:251-253` | （纯定位器 · 无断言文本） | **保留** | **强 D 轴（取证快照）⇒ 绝不改指**（改指即篡改取证记录）· 被引块（逐字）在 HEAD **唯一**落于 :440-442（同引用同处置 3 处） |
| 48 | `dense_contract_research.md` | 44, 598 | `Sparse.h:126` | （纯定位器 · 无断言文本） | **保留** | **强 D 轴（取证快照）⇒ 绝不改指**（改指即篡改取证记录）· 被引块（逐字）在 HEAD **唯一**落于 :276-276（同引用同处置 2 处） |
| 49 | `dense_contract_research.md` | 48, 598 | `Sparse.h:64-66` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 50 | `dense_contract_research.md` | 48 | `Sparse.h:57-70` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 51 | `dense_contract_research.md` | 144 | `Sparse.h:109` | （纯定位器 · 无断言文本） | **保留** | **强 D 轴（取证快照）⇒ 绝不改指**（改指即篡改取证记录）· 被引块（逐字）在 HEAD **唯一**落于 :259-259 |
| 52 | `dense_contract_research.md` | 184 | `Sparse.h:266` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 53 | `dense_contract_research.md` | 196, 558, 613 | `Sparse.h:245` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形（同引用同处置 3 处） |
| 54 | `dense_contract_research.md` | 197, 240 | `Sparse.h:24-32` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形（同引用同处置 2 处） |
| 55 | `dense_contract_research.md` | 222 | `Sparse.h:258` | XfSolveReport* report | **保留** | 被引断言文本在 HEAD 命中 **2 处** [451, 493] ⇒ 候选不唯一 |
| 56 | `dense_contract_research.md` | 316, 327 | `Sparse.h:274-276` | 单增量成本降至约 1/3 | **保留** | **强 D 轴（取证快照）⇒ 绝不改指**（改指即篡改取证记录）· 被引断言文本在 HEAD **唯一**命中 :489（同引用同处置 2 处） |
| 57 | `dense_contract_research.md` | 318, 327 | `Sparse.h:17-22` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 58 | `dense_contract_research.md` | 335, 557 | `Sparse.h:285` | （纯定位器 · 无断言文本） | **保留** | **强 D 轴（取证快照）⇒ 绝不改指**（改指即篡改取证记录）· 被引块（逐字）在 HEAD **唯一**落于 :499-499（同引用同处置 2 处） |
| 59 | `dense_contract_research.md` | 597 | `Sparse.h:107-112` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :257-262 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 60 | `dense_contract_research.md` | 601, 601 | `Sparse.h:246-250` | `XfIter_Solve`，待建 | **保留** | **强 D 轴（取证快照）⇒ 绝不改指**（改指即篡改取证记录）· 被引断言文本在 HEAD **唯一**命中 :437（同引用同处置 2 处） |
| 61 | `dense_contract_research.md` | 624 | `include/XF/Linalg/Sparse.h:17-22` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 62 | `doc_fake_field_name.md` | 267, 390, 1039 | `include/XF/Linalg/Sparse.h:261` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 3 处） |
| 63 | `doc_fake_field_name.md` | 296 | `include/XF/Solver/Convergence.h:105` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 64 | `doc_fake_field_name.md` | 407, 1023 | `include/XF/Solver/Convergence.h:163-169` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 65 | `doc_fake_field_name.md` | 1099 | `include/XF/Solver/Convergence.h:105-114` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :105-114 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 66 | `eigen_general_design.md` | 64 | `Sparse.h:238-246` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 67 | `eigen_general_design.md` | 77 | `Sparse.h:24-32` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 68 | `eigen_general_design.md` | 77 | `Sparse.h:231-236` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 69 | `eigen_general_design.md` | 78 | `Sparse.h:507-509` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 70 | `eigen_general_design.md` | 79 | `Sparse.h:452-455` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 71 | `eigen_general_design.md` | 80 | `Sparse.h:469-511` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 72 | `eigen_general_design.md` | 349 | `Sparse.h:250` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 73 | `eigen_general_design.md` | 350 | `Sparse.h:343` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 74 | `eigen_general_design.md` | 362 | `Sparse.h:64-66` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 75 | `eigen_general_precheck.md` | 262 | `include/XF/Linalg/Sparse.h:241` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 76 | `eigen_general_precheck.md` | 263 | `Sparse.h:507-509` | **算法族与存储对称性矛盾** | **改指** | 被引断言文本在 HEAD **唯一**命中 :461 |
| 77 | `eigen_general_precheck.md` | 274 | `Sparse.h:24-32` | **对称性只由调用方声明，本层不推断、不抽查** | **无须动** | 被引断言文本在 HEAD :24-32 逐字命中 |
| 78 | `eigen_general_precheck.md` | 279 | `include/XF/Linalg/Sparse.h:40-41` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 79 | `eigen_general_seam.md` | 43 | `include/XF/Linalg/Sparse.h:39-42` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 80 | `eigen_general_seam.md` | 174 | `Sparse.h:460` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :492-492 |
| 81 | `eigen_general_seam.md` | 315 | `Sparse.h:43` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 82 | `fatigue_family_ruling_candidates.md` | 88 | `Convergence.h:117-133` | XF_CONV_F_NONE=0 · XF_CONV_F_DISPLACEMENT_CTRL=14 | **无须动** | 被引断言文本在 HEAD :117-133 逐字命中 |
| 83 | `fatigue_family_ruling_candidates.md` | 89 | `Convergence.h:156` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 84 | `fatigue_family_wiring.md` | 317, 730 | `include/XF/Solver/Convergence.h:117-133` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :117-133 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明（同引用同处置 2 处） |
| 85 | `fatigue_family_wiring.md` | 318 | `Convergence.h:146-160` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :146-160 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 86 | `flops_model_note.md` | 973 | `include/XF/Linalg/Sparse.h:391-395` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 87 | `g14_b_class_plan.md` | 134 | `Linalg/Sparse.h:290` | 本层无后端注册表 | **保留** | 被引断言文本在 HEAD 命中 **2 处** [117, 411] ⇒ 候选不唯一 |
| 88 | `g14_b_class_plan.md` | 135 | `Linalg/Sparse.h:287` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 89 | `g14_b_class_plan.md` | 139 | `Linalg/Sparse.h:292` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 90 | `g14_b_class_plan.md` | 308 | `Sparse.h:265` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 91 | `g14_b_class_plan.md` | 308 | `Sparse.h:253-258` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :256-259 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 92 | `g14_b_class_plan.md` | 309 | `Sparse.h:287` | mat 非法返回 `XF_BAD_PARAM` | **改指** | 被引断言文本在 HEAD **唯一**命中 :162 |
| 93 | `g14_b_class_plan.md` | 309 | `Sparse.h:282-285` | mat 非法返回 `XF_BAD_PARAM` | **改指** | 被引断言文本在 HEAD **唯一**命中 :162 |
| 94 | `g14_b_class_plan.md` | 310 | `Sparse.h:298` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 95 | `g14_b_class_plan.md` | 310 | `Sparse.h:293-296` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 96 | `g14_b_class_plan.md` | 326 | `Sparse.h:239-241` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 97 | `g14_warning_ledger.md` | 129 | `Linalg/Sparse.h:290` | ⚠ **两者本层当前不可达**：本层无后端注册表 ⇒ 实现从不返回这两个码；**保留**以备后端接入后的语义，删属改契… | **保留** | 被引断言文本在 HEAD 命中 **19 处** [73, 89, 91, 114, 122, 142] ⇒ 候选不唯一 |
| 98 | `g14_warning_ledger.md` | 160 | `Linalg/Sparse.h:287` | 直解遇零/近零主元返回 `XF_LINALG_SINGULAR`（rev4 补入本矩阵） · rev4 补入本矩阵 | **保留** | 被引断言文本在 HEAD 命中 **2 处** [408, 470] ⇒ 候选不唯一 |
| 99 | `g14_warning_ledger.md` | 164 | `Linalg/Sparse.h:292` | 矩阵/场句柄失效返回 `XF_STALE_HANDLE` | **改指** | 被引断言文本在 HEAD **唯一**命中 :413 |
| 100 | `g14_warning_ledger.md` | 301 | `Linalg/Sparse.h:290` | **保留**以备后端接入后的语义，**删属改契约，须走 minor 提升 + 接口评审** | **改指** | 被引断言文本在 HEAD **唯一**命中 :412 |
| 101 | `g14_warning_ledger.md` | 301 | `include/XF/Linalg/Sparse.h:289-292` | **保留**以备后端接入后的语义，**删属改契约，须走 minor 提升 + 接口评审** | **改指** | 被引断言文本在 HEAD **唯一**命中 :412 |
| 102 | `g14_warning_ledger.md` | 302 | `include/XF/Linalg/Sparse.h:287` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 103 | `g14_warning_ledger.md` | 307 | `Sparse.h:71-96` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 104 | `g15_pm001_ledger.md` | 29 | `Linalg/Sparse.h:481-484` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :530-533 |
| 105 | `g15_pm001_ledger.md` | 121, 133 | `Linalg/Sparse.h:366` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :408-408（同引用同处置 2 处） |
| 106 | `g15_pm001_ledger.md` | 172 | `Linalg/Sparse.h:364-365` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :406-407 |
| 107 | `hdr_line_ref_audit.md` | 444 | `include/XF/Solver/Convergence.h:2050` | （纯定位器 · 无断言文本） | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引行号 2050 > HEAD 该头 281 行 ⇒ 扑空 |
| 108 | `hdr_line_ref_audit.md` | 459 | `include/XF/Linalg/Sparse.h:0` | （纯定位器 · 无断言文本） | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 109 | `hdr_line_ref_audit.md` | 604 | `include/XF/Linalg/Sparse.h:173` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 110 | `hdr_line_ref_audit.md` | 627, 690 | `include/XF/Solver/Convergence.h:154` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 111 | `hdr_line_ref_audit.md` | 628, 694 | `include/XF/Linalg/Sparse.h:456` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 112 | `hdr_line_ref_audit.md` | 632, 677 | `include/XF/Linalg/Sparse.h:364` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 113 | `hdr_line_ref_audit.md` | 670, 895 | `include/XF/Solver/Convergence.h:157` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 114 | `hdr_line_ref_audit.md` | 737 | `include/XF/Solver/Convergence.h:70` | NONE 的出参语义 | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引断言文本在 HEAD :70-70 逐字命中 |
| 115 | `hdr_line_ref_audit.md` | 752 | `include/XF/Linalg/Sparse.h:312` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 116 | `hdr_line_ref_audit.md` | 765, 802 | `include/XF/Linalg/Sparse.h:239` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 117 | `hdr_line_ref_audit.md` | 766 | `include/XF/Linalg/Sparse.h:270` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 118 | `hdr_line_ref_audit.md` | 767, 812 | `include/XF/Linalg/Sparse.h:126` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 119 | `hdr_line_ref_audit.md` | 774 | `include/XF/Linalg/Sparse.h:109` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 120 | `hdr_line_ref_audit.md` | 778 | `include/XF/Linalg/Sparse.h:266` | **不静默降级** | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引断言文本在 HEAD 命中 **2 处** [426, 465] ⇒ 候选不唯一 |
| 121 | `hdr_line_ref_audit.md` | 779 | `include/XF/Linalg/Sparse.h:251` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 122 | `hdr_line_ref_audit.md` | 781, 799, 816 | `include/XF/Linalg/Sparse.h:245` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 3 处） |
| 123 | `hdr_line_ref_audit.md` | 792, 795 | `include/XF/Linalg/Sparse.h:285` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 124 | `hdr_line_ref_audit.md` | 814 | `include/XF/Linalg/Sparse.h:246` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 125 | `hdr_line_ref_audit.md` | 935 | `include/XF/Solver/Convergence.h:91` | （纯定位器 · 无断言文本） | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形 |
| 126 | `hdr_line_ref_audit.md` | 936 | `include/XF/Solver/Convergence.h:138` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 127 | `ilu_negpivot.md` | 28, 116 | `Sparse.h:155` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 128 | `ilu_sym_gate_proposal.md` | 20, 120 | `Sparse.h:173` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 129 | `ilu_sym_gate_proposal.md` | 27, 70, 74, 148, 519 | `Sparse.h:24-32` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 5 处） |
| 130 | `ilu_sym_gate_proposal.md` | 37 | `include/XF/Linalg/Sparse.h:173` | XF_MAT_SYMMETRIC = 1 | **改指** | 被引断言文本在 HEAD **唯一**命中 :259 |
| 131 | `ilu_sym_gate_proposal.md` | 37 | `Sparse.h:152-158` | XF_MAT_SYMMETRIC = 1 | **改指** | 被引断言文本在 HEAD **唯一**命中 :259 |
| 132 | `ilu_sym_gate_proposal.md` | 37 | `Sparse.h:155` | XF_MAT_SYMMETRIC = 1 | **改指** | 被引断言文本在 HEAD **唯一**命中 :259 |
| 133 | `ilu_sym_gate_proposal.md` | 44 | `include/XF/Linalg/Sparse.h:39-41` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 134 | `ilu_sym_gate_proposal.md` | 86 | `Sparse.h:155` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 135 | `ilu_sym_gate_proposal.md` | 102 | `Sparse.h:157` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 136 | `ilu_sym_gate_proposal.md` | 173 | `include/XF/Linalg/Sparse.h:24-32` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 137 | `ilu_sym_gate_proposal.md` | 427 | `include/XF/Linalg/Sparse.h:152` | 矩阵对称性（由**调用方**声明，**本层只做抽样校验**） · 由**调用方**声明，**本层只做抽样校验** | **改指** | 被引断言文本在 HEAD **唯一**命中 :182 |
| 138 | `ilu_sym_gate_proposal.md` | 493 | `Sparse.h:152` | 纯注释，ABI 中性 | **保留** | 被引断言文本在 HEAD 命中 **2 处** [181, 189] ⇒ 候选不唯一 |
| 139 | `ilu_symmetry.md` | 132 | `include/XF/Linalg/Sparse.h:155` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :259-259 |
| 140 | `ilu_symmetry.md` | 319 | `Sparse.h:155` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :259-259 |
| 141 | `l8_ctx_impl.md` | 87 | `Convergence.h:126` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :179-179 |
| 142 | `l8_ctx_source_design.md` | 83 | `Linalg/Sparse.h:263` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :305-305 |
| 143 | `l8_ctx_source_design.md` | 124 | `Solver/Convergence.h:157` | XfSolver_AskFault(void* analysis, const XfConvergeFault** f… | **保留** | 被引断言文本在 HEAD 命中 **2 处** [44, 210] ⇒ 候选不唯一 |
| 144 | `l8_ctx_source_design.md` | 141 | `Convergence.h:125-144` | （纯定位器 · 无断言文本） | **保留** | 被引块仍在但**注释被改** ⇒ 行号已漂，唯一落于 :178 |
| 145 | `l8_ctx_source_design.md` | 179, 254, 300, 346, 383, 492 | `Convergence.h:157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :210-210（同引用同处置 6 处） |
| 146 | `l8_ctx_source_design.md` | 219, 395 | `Convergence.h:126` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :179-179（同引用同处置 2 处） |
| 147 | `l8_ctx_source_design.md` | 337 | `Convergence.h:58-67` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :105-114 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 148 | `l8_ctx_source_design.md` | 339 | `Convergence.h:171` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :233-233 |
| 149 | `l8_ctx_source_design.md` | 340 | `Convergence.h:99-113` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :146-160 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 150 | `l8_ctx_source_design.md` | 528 | `include/XF/Solver/Convergence.h:157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :210-210 |
| 151 | `math_noconverge_scope.md` | 84 | `include/XF/Solver/Convergence.h:157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :210-210 |
| 152 | `math_noconverge_scope.md` | 121 | `Convergence.h:201` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :269-269 |
| 153 | `math_noconverge_scope.md` | 129 | `Convergence.h:157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :210-210 |
| 154 | `order_bw_independent.md` | 47 | `include/XF/Linalg/Sparse.h:286–288` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 155 | `result_structsize_audit.md` | 251, 308 | `Linalg/Sparse.h:384` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 156 | `result_structsize_audit.md` | 251 | `Linalg/Sparse.h:450` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 157 | `result_structsize_batch_scope.md` | 124 | `Linalg/Sparse.h:384` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 158 | `ruling_renumber_occurrences.tsv` | 106, 107 | `Solver/Convergence.h:154` | @warning | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引断言文本在 HEAD 命中 **4 处** [56, 206, 230, 250] ⇒ 候选不唯一（同引用同处置 2 处） |
| 159 | `ruling_renumber_occurrences.tsv` | 130, 131, 132, 969 | `Convergence.h:125-144` | （纯定位器 · 无断言文本） | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块在 HEAD **无对应** ⇒ 内容已消失/已变形（同引用同处置 4 处） |
| 160 | `ruling_renumber_occurrences.tsv` | 446, 447 | `Linalg/Sparse.h:456` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 161 | `ruling_renumber_occurrences.tsv` | 703 | `Convergence.h:70-86` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 162 | `ruling_renumber_occurrences.tsv` | 853 | `Linalg/Sparse.h:290` | 本层无后端注册表 | **保留** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引断言文本在 HEAD 命中 **2 处** [117, 411] ⇒ 候选不唯一 |
| 163 | `ruling_renumber_occurrences.tsv` | 854 | `Linalg/Sparse.h:287` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 164 | `ruling_renumber_occurrences.tsv` | 856 | `Linalg/Sparse.h:292` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 165 | `ruling_renumber_occurrences.tsv` | 880 | `Linalg/Sparse.h:481-484` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 166 | `ruling_renumber_occurrences.tsv` | 887, 897, 898 | `Linalg/Sparse.h:366` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 3 处） |
| 167 | `ruling_renumber_occurrences.tsv` | 911 | `Linalg/Sparse.h:364-365` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 168 | `ruling_renumber_occurrences.tsv` | 916, 921 | `Sparse.h:24-32` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 2 处） |
| 169 | `ruling_renumber_occurrences.tsv` | 974, 983, 984, 990, 996, 997 | `Convergence.h:157` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂（同引用同处置 6 处） |
| 170 | `ruling_renumber_occurrences.tsv` | 980 | `Convergence.h:126` | （纯定位器 · 无断言文本） | **无须动** | 登记册/台账 ⇒ **只登记、不改**（§11.1 边界③ / 决策链不可篡改）· 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 171 | `s2_scope_ruling.md` | 133 | `Linalg/Sparse.h:258-261` | （纯定位器 · 无断言文本） | **无须动** | 被引块（逐字）在 HEAD 同号仍在 ⇒ 指针未漂 |
| 172 | `solver_fault_outlet.md` | 19 | `include/XF/Solver/Convergence.h:125-144` | （纯定位器 · 无断言文本） | **保留** | 被引块仍在但**注释被改** ⇒ 行号已漂，唯一落于 :178 |
| 173 | `solver_fault_outlet.md` | 19, 40, 44, 82, 91, 118 | `Convergence.h:157` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :210-210（同引用同处置 6 处） |
| 174 | `solver_fault_outlet.md` | 21, 147 | `Convergence.h:126` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :179-179（同引用同处置 2 处） |
| 175 | `solver_fault_outlet.md` | 21, 46, 147 | `Convergence.h:152` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :205-205（同引用同处置 3 处） |
| 176 | `solver_fault_outlet.md` | 21 | `include/XF/Linalg/Sparse.h:320` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :362-362 |
| 177 | `solver_fault_outlet.md` | 33 | `Convergence.h:125-126` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :178-179 |
| 178 | `solver_fault_outlet.md` | 34 | `Convergence.h:127-143` | （纯定位器 · 无断言文本） | **保留** | 被引块仍在但**注释被改** ⇒ 行号已漂，唯一落于 :180 |
| 179 | `solver_fault_outlet.md` | 35 | `Convergence.h:36` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :43-43 |
| 180 | `solver_fault_outlet.md` | 36 | `Convergence.h:37` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :44-44 |
| 181 | `solver_fault_outlet.md` | 37, 95 | `Convergence.h:70-86` | XF_CONV_F_* | **无须动** | 被引断言文本在 HEAD :70-86 逐字命中（同引用同处置 2 处） |
| 182 | `solver_fault_outlet.md` | 38 | `Convergence.h:99-113` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :146-160 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 183 | `solver_fault_outlet.md` | 93 | `Convergence.h:58-67` | （纯定位器 · 无断言文本） | **保留** | 被引块在 HEAD **已变形但标识符序列仍在** :105-114 （族码改名 / 枚举底层类型落地一类）⇒ 按裁定 240② 保留 + 说明 |
| 184 | `solver_fault_outlet.md` | 95 | `Convergence.h:125-144` | XF_CONV_F_* | **无须动** | 被引断言文本在 HEAD :125-144 逐字命中 |
| 185 | `solver_fault_outlet.md` | 111 | `Convergence.h:63-66` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :110-113 |
| 186 | `solver_fault_outlet.md` | 156 | `Convergence.h:71` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :118-118 |
| 187 | `solver_fault_outlet.md` | 157 | `Convergence.h:171` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :233-233 |
| 188 | `solver_fault_outlet.md` | 164 | `include/XF/Solver/Convergence.h:201-202` | （纯定位器 · 无断言文本） | **改指** | 被引块（逐字）在 HEAD **唯一**落于 :269-270 |

### 14.3 处置汇总 + **守恒自检**

| 项 | 数 |
|---|---:|
| **改指** | **87** |
| **保留** | **76** |
| **无须动** | **119** |
| **合计（引用处数）** | **282** |
| 抽取器原始命中数（`extract_refs.py` → `TOTAL_REF_HITS`） | **282** |
| 逐处清单「文档行」个数之和（`gen_sec14.py` 累加） | **282** |
| 逐处清单**分组**数（文档 × 引用串 × 处置） | **188** |
| 目标文档数 | **32** |
| **守恒结论** | **✅ 相等（282 == 282）** |

**内容状态分桶**（交叉核对 · `measure.py` v5 独立测得，与处置桶互校）：`AT_SAME_LINE` **119** · `MOVED_UNIQUE` **99** · `MOVED_AMBIG` **18** · `DEFORMED_EXISTS` **11** · `MOVED_COMMENT_EDIT` **8** · `CLAIM_EDITED` **2** · `GONE` **24** · `OOB` **1**（合计 **282**）。

> **规模数字三件套**：**来源** = 本批 `build/task_b4/{extract_refs,measure}.py` 实测；**范围口径** = `docs/DEFECTS/evidence/` 全目录递归、`.md` + `.tsv`、引用形态 `[path]*(Sparse|Convergence).h:<N>[-<M>]`（**提取器排除本登记册自身 §14 段**，否则自引重复计数 ⇒ 282 → 470）；**复算命令** = `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/task_b4/extract_refs.py && python3 build/task_b4/measure.py'`。

### 14.4 复算命令（本批 · 可逐字重放）

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/task_b4/extract_refs.py'   # ① 引用全集（命中数 = 282；提取器已排除本登记册自身 §14 段，避免自引重复计数）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/task_b4/measure.py'         # ② 逐处测量
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/task_b4/gen_sec14.py'       # ③ 本节重生成（幂等）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && sed -n '127p' include/XF/Solver/Convergence.h"   # ④ 逐处复核
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/lint.py --root .'            # ⑤ 门禁（常规档；⚠ 禁 --strict）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/enccheck.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/dispatch.py --check'
```

### 14.5 未决问题与反向风险（如实登记）

1. ⚠ **本批只出清单、不改目标文档** —— 目标文档 **32** 份 > 1 ⇒ 依派工纪律「只做审计报告」⇒ **87 处「改指」建议尚未落盘** ⇒ ⇒ 须负责人**分批**（建议顺序：**无 D 轴**文档 → **弱 D 轴**逐份 → **强 D 轴**只补 HEAD 现状说明）。
2. ⚠ **弱 D 轴（成稿时刻型）的处置口径待裁定** —— 本批按「**时点快照**」处理（内容仍在 HEAD 且唯一 ⇒ 仍判**改指**；已变 ⇒ **保留**）。⚠ 若裁定「成稿时刻型声明**也算**强 D 轴（绝不改指）」⇒ 本表**改指**类判定须重算（**只影响处置结论，不影响清单完整性**）。
3. ⚠ **强 D 轴文档「一律不改」** —— 依裁定 240 ①，其行号是**取证快照** ⇒ 改指 = 篡改取证记录 = 造假 ⇒ 本批**只登记**（依据列给出 HEAD 现状）⇒ ⇒ **反向风险**：读者按这些行号去查**会扑空**，但这是**设计意图**（保住「当时核过、后来漂了」这条考古线索）⇒ 正确处置是**在文档内补一句 HEAD 现状说明**，**不是改行号**。
4. ⚠ **「候选不唯一」的一律未自动改指** —— 凡 `MOVED_AMBIG` / `CLAIM_EDITED_AMBIG` ⇒ 一律判「**保留 · 须人工择一**」⇒ **不得**由工具自动改指。
5. ⚠ **本批未覆盖**：其余目标头（`Oper.h` / `Precond.h` / `Iter.h` / `Ordering.h` / `Eigen.h` / `Backend.h` …）· **裸续引**形态（`:142` 式、省略头名）· `txt/XF/**` 与 `docs/` 其余子目录 ⇒ 均**留待后续批次**。
6. ⚠ **并发态**：仓内另有他人未跟踪产物（`docs/BENCH/flops-model.txt` · `docs/DEFECTS/evidence/cov_anchor_remap.md` · `docs/DEFECTS/evidence/flops_model_note.md` · `src/Mesh/Symmetry/Symmetry*.cpp` · `tests/Unit/Mesh/TestSymmetry.cpp`）⇒ **均非本批所写**，本批**未触碰** ⇒ 本批**只改 1 个文件**（本文件），**未** `git add` / `commit` / `push`。

## 15. 订正执行记录 —— `DOC-LINE-REF-STALE` **批 5**（10 处改指 · 目标头 `Sparse.h`）

> **性质**：**订正落地件**（裁定 247 ② D 轴口径下「可改指」的逐处改指）⇒ 改了 **4 份**目标文档的 **10 处行号定位器**（共 **7 行**：组 100/101 同在一行、组 130/131/132 同在一行 ⇒ 10 处引用 ⇒ 7 行）⇒ **结论文字一字未改**（裁定 240 ② / 裁定 247 ②）。
> **写面**：4 份目标文档（`dense_contract_cases_v1.md` · `g14_warning_ledger.md` · `ilu_sym_gate_proposal.md` · `ilu_symmetry.md`）+ **本文件追加 §15**（**§0–§14 逐字节未改**）⇒ **未改**任何公共头 / 源文件 / 测试 / 门禁工具 / 队列。
> **目标头**：`include/XF/Linalg/Sparse.h`（HEAD **553** 行）· **基准 commit**：HEAD `49ced41ec93095bafb4320e79e3f4ee81412aa86`。
> **量具**：`build/stale-b5/{recheck,extract_b5,measure_b5,sitecheck,verify_b5,gen_sec15}.py`（`build/` 已 gitignore ⇒ 不进仓）· 批 4 的量具在 `build/task_b4/`（**未改动**，本批只**复制**后加补丁）。
> **D 轴口径**（裁定 247 ②）：本批 10 处对应 §14.2 处置栏判「**改指**」的组 40 / 99 / 100 / 101 / 130 / 131 / 132 / 137 / 139 / 140；目标文档 D 轴 = **3 份「无」（活指针）+ 1 份「弱」（`dense_contract_cases_v1.md` 自述「引用一律以**符号名**为准，行号只作**定位辅助**」⇒ 辅助型）** ⇒ 全部落在「**可改指**」一侧 ⇒ **不涉及** B1 取证快照型（**一律不改正文行号**，其「HEAD 现状说明」补注属**批 6**，本批未做 ⇒ §15.4-①）。

### 15.0 一句话结论

**10 处改指全部落盘，且 10/10 逐处独立复核通过**（落点与批 4 §14.2 实测**逐处一致**，无一处漂移 ⇒ 批 4 的测量在 HEAD `49ced41` 上**仍然成立**）；**引用条数守恒（改指前后均 **282** 条，只改定位器 ⇒ 条数不变）**；**分组数由 188 降为 187**（口径见 §15.2：组 131/132 改指后引用串相同 ⇒ 同一「文档 × 引用串 × 处置」合并为一组，**非引用丢失**）；登记册 **§0–§14 逐字节未改**，§15 只出现一次。

### 15.1 逐处改指表（**10 处 / 7 行** · 文档 / 文档行 / 原引用串 / 新引用串 / 复核证据）

> **复核证据** = HEAD `include/XF/Linalg/Sparse.h` 该落点的**逐字行**（去行首缩进；`⏎` 表示引文续行）⇒ **校验方式**：`断言` = 被引**断言文本**在该落点**逐字命中**（空白归一化后比对）；`基线块` = **写时基线态**被引行的内容与 HEAD 该落点**逐字相同**（块锚不动点的强证据）⇒ **「与批 4 一致」列**：「一致」= 本批独立重测（`recheck.py`，独立实现，不复用批 4 的判定代码）落点与 §14.2 记的落点相同。

| 组 | 文档 | 文档行 | 原引用串 | 原行号 | 新引用串 | 新行号 | 校验 | 复核证据（HEAD `Sparse.h` 逐字） | 与批 4 实测 |
|---:|---|---:|---|---:|---|---:|---|---|---|
| 40 | `dense_contract_cases_v1.md` | 133 | `Sparse.h:312` | 312 | `Sparse.h:440` | 440 | 基线块 | * @note **求解失败绝不清零解向量**：XF 的"绝不返回部分正确结果"纪律要求 | **一致** |
| 99 | `g14_warning_ledger.md` | 164 | `Linalg/Sparse.h:292` | 292 | `Linalg/Sparse.h:413` | 413 | 断言 | *         minor 提升 + 接口评审）；矩阵/场句柄失效返回 `XF_STALE_HANDLE`； | **一致** |
| 100 | `g14_warning_ledger.md` | 301 | `Linalg/Sparse.h:290` | 290 | `Linalg/Sparse.h:412` | 412 | 断言 | *         实现从不返回这两个码；**保留**以备后端接入后的语义，删属改契约，须走 ⏎ *         minor 提升 + 接口评审）；矩阵/场句柄失效返回 `XF_STALE_HANDLE`； | **一致** |
| 101 | `g14_warning_ledger.md` | 301 | `include/XF/Linalg/Sparse.h:289-292` | 289-292 | `include/XF/Linalg/Sparse.h:412` | 412 | 断言 | *         实现从不返回这两个码；**保留**以备后端接入后的语义，删属改契约，须走 ⏎ *         minor 提升 + 接口评审）；矩阵/场句柄失效返回 `XF_STALE_HANDLE`； | **一致** |
| 130 | `ilu_sym_gate_proposal.md` | 37 | `include/XF/Linalg/Sparse.h:173` | 173 | `include/XF/Linalg/Sparse.h:259` | 259 | 断言 | XF_MAT_SYMMETRIC  = 1,  ///< 对称正定（结构刚度）——直解只存下三角，内存/时间近半 | **一致** |
| 131 | `ilu_sym_gate_proposal.md` | 37 | `Sparse.h:152-158` | 152-158 | `Sparse.h:259` | 259 | 断言 | XF_MAT_SYMMETRIC  = 1,  ///< 对称正定（结构刚度）——直解只存下三角，内存/时间近半 | **一致** |
| 132 | `ilu_sym_gate_proposal.md` | 37 | `Sparse.h:155` | 155 | `Sparse.h:259` | 259 | 断言 | XF_MAT_SYMMETRIC  = 1,  ///< 对称正定（结构刚度）——直解只存下三角，内存/时间近半 | **一致** |
| 137 | `ilu_sym_gate_proposal.md` | 427 | `include/XF/Linalg/Sparse.h:152` | 152 | `include/XF/Linalg/Sparse.h:182` | 182 | 断言 | *                        ABI 中性）：原尾注写「矩阵对称性（由**调用方**声明， ⏎ *                        本层只做抽样校验）」——「只做抽样校验」与本头 **rev4** | **一致** |
| 139 | `ilu_symmetry.md` | 132 | `include/XF/Linalg/Sparse.h:155` | 155 | `include/XF/Linalg/Sparse.h:259` | 259 | 基线块 | XF_MAT_SYMMETRIC  = 1,  ///< 对称正定（结构刚度）——直解只存下三角，内存/时间近半 | **一致** |
| 140 | `ilu_symmetry.md` | 319 | `Sparse.h:155` | 155 | `Sparse.h:259` | 259 | 基线块 | XF_MAT_SYMMETRIC  = 1,  ///< 对称正定（结构刚度）——直解只存下三角，内存/时间近半 | **一致** |

### 15.2 守恒自检

| 项 | 改指前（HEAD） | 改指后 · 追加 §15 前 | 追加 §15 后 |
|---|---:|---:|---:|
| **引用条数**（提取器命中数） | **282** | **282** | **282** |
| **分组数**（文档 × 引用串 × 处置 · 批 4 口径） | **188** | **187** | **187** |
| **分组数**（文档 × 引用串 · 本批口径） | **184** | **185** | **185** |

- **只改定位器 ⇒ 条数不变**：10 处改指改的都是**行号数字**（引用串的**条数**不变）⇒ 提取器命中数改指前后**同为 282** ⇒ 守恒成立。
- **分组数 188 → 187（批 4 口径：文档 × 引用串 × 处置）的成因**（**非引用丢失**）：分组键含**引用串** ⇒ 组 131（`Sparse.h:152-158`）与组 132（`Sparse.h:155`）改指后**引用串相同**（同在 `ilu_sym_gate_proposal.md:37`、同为「改指」）⇒ 合并为 **1** 组 ⇒ **−1**；其余 8 处分组关系不变 ⇒ **引用条数 282 不变**。
- **分组数 184 → 185（本批口径：文档 × 引用串）的成因**（**同样非引用丢失**）：台账 `g14_warning_ledger.md:129` 的 `Linalg/Sparse.h:290`（批 4 组 97 = **保留** ⇒ **未动**）与同文档 `:301` 改指后的 `Linalg/Sparse.h:412` **不再是同一个引用串** ⇒ 原先共用的 `Linalg/Sparse.h:290` 这一组**裂成两组** ⇒ **+1**；组 131/132 的合并在两个口径下**同时**发生 ⇒ 净差 = **+1 − 1 = 0**（逐口径差值如上表）⇒ **引用条数恒为 282**。
- **§15 段也被排除在提取范围外**：登记册 `hdr_line_ref_audit.md` 中**以 `## 14.` 开头的段标题起、至文末**（⇒ 含 §15 整段）**整段跳过** ⇒ 否则本节表格里**逐字引用**的引用串会被**重复计入**（批 4 实测：**282 → 470**）⇒ ⇒ **复算必须用带排除的提取器**（§15.3 ①）。
- **批 4 量具未被改动**：`build/task_b4/` 下脚本**只读**；本批的量具是**复制**后加补丁（加「§14/§15 排除」+ 加「分组数」打印）⇒ 批 4 的原始产物（`measure.json` / `refs.tsv` …）**未被覆盖**。

### 15.3 复算命令（本批 · 可逐字重放）

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b5/extract_b5.py'   # ① 引用全集（命中数 = 282）；★ 提取器**已排除登记册自身 §14 / §15 段**（否则 282 → 470）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b5/verify_b5.py'    # ② 逐处复核 + 守恒 + 登记册前缀字节校验
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b5/recheck.py'      # ③ 逐处独立重测落点（独立实现，不复用批 4 判定代码）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b5/measure_b5.py'   # ④ 逐处测量（分组数）：**当前树**跑得**改指后**的 187 / 185；**改指前**的 188 / 184 需回到 HEAD 态（`git stash` / 另取一棵 HEAD worktree）⇒ 复算命令见本节
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && sed -n '413p' include/XF/Linalg/Sparse.h"   # ⑤ 逐处复核（HEAD 逐字）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/lint.py --root .'            # ⑥ 门禁（常规档；⚠ 禁 --strict —— 那是诊断档）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/enccheck.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/plancheck.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/dispatch.py --check'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/prose_matrix_check.py --root .'
```

> ⚠ **① 的前置条件**：提取器**必须**跳过登记册 `hdr_line_ref_audit.md` 中**以 `## 14.` 开头的段标题起、至文末**（⇒ 含 §15 整段）⇒ 否则本表与 §14.2 里**逐字引用**的引用串会被重复计入（**282 → 470**）⇒ **照抄复算的人必须先确认这一点**，否则会得到 470 并误判为「引用爆炸」。

### 15.4 未决问题与反向风险（如实登记）

1. ⚠ **B1 取证快照型的「HEAD 现状说明」补注属**批 6**，本批**未做** ⇒ 强 D 轴文档的行号**仍会扑空**（这是**设计意图**：保住「当时核过、后来漂了」的考古线索）⇒ **反向风险**：读者按那批行号去查**看不到东西** ⇒ 正确处置是**补一句 HEAD 现状说明**，**不是改行号**。
2. ⚠ **「不动点」的量具局限（如实登记）**：批 4 的 `measure.py` 对**块锚**引用（无断言文本、靠「写时基线态被引行」定位的引用）**无法确认改指后的不动点** —— 它把被引区间**按新行号**回查**写时基线** ⇒ 改指后必然取到「另一段内容」⇒ 本批 3 处块锚（组 40 / 139 / 140）在改指后被它判为 `GONE` / `MOVED_UNIQUE`（落点 `:380`）⇒ **那是量具口径的副作用，不是改指错** ⇒ 本批对这 3 处改用**更强的判据**：**写时基线态被引行的内容与 HEAD 新落点逐字相同**（`verify_b5.py` 的 `基线块` 模式 ⇒ 3/3 通过）⇒ ⇒ 其余 7 处（断言锚）在改指后由该量具判为 **`AT_SAME_LINE`**（内容状态分桶 `AT_SAME_LINE` **119 → 126**，**+7** 恰为被改的 7 行）⇒ ⇒ **登记待裁**：是否给量具补一条「改指后按新落点验内容」的判据（判据**只许变严**）。
3. ⚠ **组 130 / 131 的「锚口径」未决**（**落点不是漂移，是锚的选择**）：批 4 与本批均取**断言文本锚**（行内被引的 `XF_MAT_SYMMETRIC = 1` ⇒ HEAD **唯一**命中 `:259`）⇒ 组 130 / 131 / 132 三处**同落 `:259`**（枚举成员行）。若改按「**位置列锚**」口径：组 130（位置列断言的是 `XfMatDesc.symmetry` **字段**）应指向 HEAD **`:277`**（`XfMatSymmetry symmetry;     ///< 对称性声明`）、组 131（断言的是枚举**块**）应指向 **`:257-262`**（`typedef enum XfMatSymmetry : int {` … `} XfMatSymmetry;`）⇒ ⇒ **本批按派工单取批 4 的实测落点 `:259`**；**锚口径**变更属**裁定**事项（锚一换，落点即变）⇒ 本批**不自行改锚**，登记待裁。
4. ⚠ **组 137 的结论已过时**（属「**结论文字**」⇒ 本批**不得改**）：`ilu_sym_gate_proposal.md:427` 断言「`Sparse.h` 的行内注释写「…**本层只做抽样校验**」」并据此登记「同一头内两处口径矛盾」；但 HEAD 的 **rev9** 已把该尾注改写为「本层**不推断、不抽查**」⇒ 被引**旧文本**如今只存活于 rev9 **变更记录** `:182-183` ⇒ 本批只把定位器改到 `:182`（旧文本现存处）⇒ **该「矛盾」是否仍成立，属结论文字 ⇒ 本批不动**，登记待裁。
5. ⚠ **组 100 / 101 / 137 的被引散文跨两行**：落点取**引文起始行**（`:412` / `:182`），引文**续行**分别在 `:413` / `:183` ⇒ 本批按「落点 = 引文起始行」口径写**单行**（与批 4 一致）⇒ ⇒ 读者落在起始行即可看到引文开头。
6. ⚠ **同文档内被判定「保留 / 无须动」的同类引用一律未动**（不属本批 10 处 ⇒ 只登记、不动）：`g14_warning_ledger.md:129` 的 `Linalg/Sparse.h:290`（批 4 组 97 = **保留** · 19 处候选不唯一）、`g14_warning_ledger.md:302` 的 `include/XF/Linalg/Sparse.h:287,292`、`ilu_sym_gate_proposal.md:86` 的 `Sparse.h:155`（批 4 组 134 = **无须动**）、`ilu_sym_gate_proposal.md:423` 的 `:152-158`/`:173` ⇒ ⇒ **另需登记**：`ilu_sym_gate_proposal.md:37` 的三处引用改指后**同指 `:259`** ⇒ 该行的「位置」列与「事实」列**指向同一行** ⇒ 若负责人裁定改用「位置列锚」，此行需**再改一次**（见 §15.4-③）。
7. ⚠ **量具口径差异（如实登记）**：本批复刻的 `measure_b5.py` 在**未改动的**主树上复算得 **命中 282 / 分组 188**，且 8 个内容状态分桶与批 4 §14.3 **逐桶相同** ⇒ **本批的复刻与批 4 的测量同源**；但**处置**分桶有差异（本批复刻 改指 **99** / 保留 **64** vs 批 4 §14.3 改指 **87** / 保留 **76** ⇒ 差 **12** 处）⇒ 差异来自批 4 目录内的**脚本版本并存**（`measure.py` 与 `final_measure.py` 等）⇒ **不影响**本批 10 处结论（逐处落点与批 4 §14.2 **逐处一致**）⇒ 但**批 4 §14.3 的处置分桶若要复用，须先定「用哪个脚本」** ⇒ 登记待裁。
8. ⚠ **并发态**：交付时主树另有**他人**在途产物（未跟踪：`docs/BENCH/flops-model.txt` · `docs/DEFECTS/evidence/cov_anchor_remap.md` · `docs/DEFECTS/evidence/flops_model_note.md` · `src/Mesh/Quality/QualityDefaults.cpp` · `src/Mesh/Renumber/RenumberDefaults.cpp` · `src/Mesh/Repair/RepairDefaults.cpp` · `tests/Unit/Mesh/Test{Quality,Renumber,Repair}Defaults.cpp`；已改：`docs/BACKLOG/queue.json` · `docs/BACKLOG/inflight_allowlist.txt` · `docs/DEFECTS/D-10-dense-rulings.md` · `src/CMakeLists.txt` · `src/Mesh/{Quality,Renumber,Repair}/Stub.cpp` · `tests/CMakeLists.txt`）⇒ **均非本批所写**，本批**未触碰** ⇒ 本批**只改 4 份目标文档 + 本文件追加 §15**，**未** `git add` / `commit` / `push`。★ **写面归属佐证**：队列项 `DOC-LINE-REF-STALE` 的 `owns` = **本批这 5 个文件**（`queue.json` 实测）⇒ 期间无他人写这 5 个文件 ⇒ 落盘**未覆盖**他人改动。
9. ⚠ **量具与中间产物在 `build/stale-b5/`**（**已 gitignore ⇒ 不进仓**）：`recheck.py`（逐处独立复核）· `extract_b5.py`（带 §14/§15 排除的提取器）· `measure_b5.py`（批 4 `measure.py` 的**复制 + 补丁**：加排除规则 + 加分组数打印 ⇒ **批 4 目录 `build/task_b4/` 只读、未改**）· `sitecheck.py` / `fixpoint.py` · `verify_b5.py`（逐处 + 守恒 + 字节级校验）· `gen_sec15.py`（§15 生成 + 追加）· `run_gates.sh` · 隔离副本 `build/stale-b5/wt`（`git worktree` ⇒ 交付后**已清理**）。


## 16. 批 6 第二阶段·第一轮执行记录（2026-10-24）

### 16.1 范围与处置口径

- 第一轮 = **2 份 B1 文档 / 7 处**（`convergence_rule_gaps.md` 6 处 + `convergence_pure_impl.md` 1 处）。
  ★ **比派工单口径多 1 处**：组 19 占 **2** 处且为**同一引用、同一处置** ⇒ 补两处不增加维护成本
  ⇒ **裁定 253 ②① 接受 7 处**（若后续要撤，**最小单位 = `rule_gaps` §5.3 `ARCLEN` 行那句**）。
- 处置 = **B1 档：只补「HEAD 现状说明」句** ⇒ **不改行号** · **不改结论** · **不动 §14.2 清单**
  ⇒ ★ **登记 ≠ 豁免**：§14.2 的其余候选（21 组 / 30 处里的未做部分）仍待后续批次。
- 交付件 = 2 份目标文档 + `docs/DEFECTS/evidence/b6_round2_report.md`（新建 · 组员的逐处对照表 + 前后读数 + 自查 + 存疑项 + 复算命令）。

### 16.2 落盘结果（负责人**独立复核** · 自写量具 v3 · **不复用组员脚本**）

| 判据 | 期望 | 实测 |
|---|---|---|
| 变更**纯插入**（不删任何字符） | 7/7 | **7/7**（`difflib` 编辑序列：只允许 `equal` + `insert`） |
| 新增文本内**含行号引用** | 0 | **0**（7/7 逐点） |
| 原引用**逐字仍在** | 丢失 0 | **0**（HEAD 侧 4 + 31 个行号串 · 丢失 0） |
| CRLF / BOM / U+FFFD | 全 0 | **全 0**（3 文件） |
| 表格列数**失配块数** | 不增加 | `rule_gaps` **6 → 6** · `pure_impl` **0 → 0** |
| 两份文档**行数** | 不变 | **505 / 323**（不变 ⇒ **不移动任何行号**、不制造新陈旧引用） |
| 写面 | 仅 3 个 own 文件 | **3** |

★ **负责人量具的修正记录**：复核**首版**把「纯插入」判据写成「新行以旧行为**前缀**」⇒
把**插在表格单元格中间**的**行内插入**误判为非插入（5 处假阳性）⇒ 且连带把「新增文本」
算成 `new[len(old):]` ⇒ 把**原引用**误算成新增行号（6 处假阳性）⇒ ⇒ **两处都是量具缺陷**，
不是被测物缺陷 ⇒ ⇒ **修法 = 用编辑序列（`difflib`）判定「是否只增不删」** ⇒ 修正版全绿
⇒ ⇒ **★ 规律**：凡要判定「是否纯插入 / 是否只增不删」，**不许用前缀比较**，一律用编辑序列。

### 16.3 前后读数（同一量具 · 同一命令 ⇒ 读数不变是**设计使然**）

| 口径 | 改动前 | 改动后 |
|---|---|---|
| `.md` + `.tsv`（含测量时刻未跟踪） | 307 | **307** |
| `.md` 仅已跟踪 | 281 | **281** |
| `.md` + 仅已跟踪（复现 §14 范围件基线） | 255 | **255** |
| `GONE` | 39 | **39** |
| `DEFORMED_EXISTS` | 29 | **29** |
| `GONE` + `DEFORMED` | 68 | **68** |

★ **零差异不是「没生效」的证据，是判据口径决定的**：本批只补说明、**不改指** ⇒
命中集合与处置分桶**本就不应变化** ⇒ ⇒ **★ 这正是「预期有变化的实验出现零差异 ⇒ 先怀疑量具」那条规则的
反向用法**：本例的零差异是**可解释且被预期**的 ⇒ 但**仍须逐项列出前后读数**（不能只说「没变」）。

### 16.4 复算命令

```bash
# 改动前（用 HEAD 副本）
python3 build/b6r2/survey.py --use-head-copies --exclude b6_round2_report.md > build/b6r2/before.txt 2>&1
# 改动后（工作树）
python3 build/b6r2/survey.py --exclude b6_round2_report.md > build/b6r2/after.txt 2>&1
```

★ **量具指纹**（可核对是否被替换）：`build/b6r2/survey.py` md5 = `a6ac3c99c6381d6aafac3e155d30ec0c`
（负责人**已独立复算并与组员自报逐位一致**）· `before.txt` md5 = `1f5a5d4f5918b714f5ab13600a30aa41` ·
`after.txt` md5 = `2cd20b6ce4b47eb3228884748d6158ce`。
★ **量具落位**：`build/b6r2/`（**gitignored** ⇒ 随工作树存在、不随提交走**）⇒ 复算前须确认该脚本仍在盘上。

### 16.5 未决与反向风险

1. **2 处落在 `GONE` ↔ `DEFORMED` 边界**（组员量具与登记册 §14.3 桶级不一致）⇒ **以 §14.3 为准**
   （口径正本）⇒ 差异属「**口径分界**」、**不是事实差异**（裁定 253 ②②）。
2. ★ **两份文档的基线含未提交工作树态**（`rule_gaps` §10.3 的测量时刻 · `pure_impl` 成稿时刻无 commit 号）
   ⇒ ⇒ **基线不可由提交复现**（已知限制）⇒ **不阻塞本批**（本批不改指 ⇒ 基线漂移不影响已补句的时效性）。
3. **含本报告文件时命中 +7**（报告内原引用串的镜像 · 归入 `AT_SAME_LINE` ⇒ `GONE`/`DEFORMED` **不变**）
   ⇒ ⇒ **未跟踪文件集合是活集合**（承裁定 250 ⑩）⇒ 含未跟踪分量的读数必须标注「测量时刻」。
4. **其余候选未做** ⇒ **登记 ≠ 豁免** ⇒ 后续批次继续按「先范围实测、再落盘补注」推进。

## 17. 订正执行记录 —— `DOC-LINE-REF-STALE` **批 4**（目标头 `include/XF/Linalg/Sparse.h` · 被引文档 `dense_contract_research.md`）

> **性质**：**订正落地件**（B1 档：**只补「HEAD 现状说明」句** ⇒ **不改行号 / 不改结论 / 不改写历史记录**）⇒ 改了 **1 份**目标文档的 **4 行**（**纯插入** · 行数 **646 → 646** 不变 ⇒ **不移动任何行号** ⇒ **不制造新陈旧引用**）。
> **写面**：**1 份**目标文档（`docs/DEFECTS/evidence/dense_contract_research.md`）+ **本文件追加 §17**（**§0–§16 逐字节未改**）⇒ **未改**任何公共头 / 源文件 / 测试 / 门禁工具 / 队列 / 台账。
> **目标头**：`include/XF/Linalg/Sparse.h`（HEAD **553** 行 · blob `5d38e2d`）· **写时基线 = rev4** = `80a43ee`（**291** 行 · blob `1e12fc2`）· **复核 HEAD** = `d613a05`。
> **量具**：`build/b4/{extract,analyze,dump_sites,axes,probe,apply,verify,survey_table,census184}.py`（`build/` 已 gitignore ⇒ 不进仓）⇒ **独立实现**，不复用批 4/5/6 的判定代码。

### 17.0 一句话结论

**目标头 `Sparse.h` × 被引文档 `dense_contract_research.md` = 37 处命中（24 份被引文档中**最多**）⇒ 全部落在该文档的「**强 D 轴**」（自述 rev4 基线）⇒ 一律不改指** ⇒ 本批只补 **4 处**尚缺的「HEAD 现状说明」句（**纯插入**），**32 处**原样保留（**21 处**已补注 · **11 处**指针未漂）⇒ **1 处**因候选**不唯一**标「**待人工择一**」⇒ **独立推导复核逐处吻合** + **重跑推导得 `NOCHANGE`**（不动点）。

### 17.1 聚合普查表（目标头 × 被引文档 × 命中处数）

> **口径**（沿用登记册既有抽取口径 · `build/task_b4/extract_refs.py` 同款）：扫描范围 = `docs/DEFECTS/evidence/`（递归）· 模式 = `[A-Za-z0-9_./\-]*Sparse\.h:<数字>[ - <数字>]` · **登记册自身自 `## 14.` 段起整段跳过**（否则 §14/§15/§16 里逐字引用的引用串会被重复计入）。**复算命令见 §17.6 ①**。
> ★ **全仓口径旁证**（同一提取器去掉目录限制）：`Sparse.h` 全仓 **190** 处 / **37** 文件 ⇒ 其中 **37** 处落在 `docs/DEFECTS/D-10-dense-rulings.md`（**台账 · 决策链不可篡改 ⇒ 只登记**）、**5** 处落在 `txt/XF/22 篇`（**正本 · 不在本批写面**）、**4** 处落在 `docs/BACKLOG/queue.json`（**队列 · 负责人路权**）⇒ ⇒ **写面之外的命中项一律只登记、不动**。

| # | 被引文档（`docs/DEFECTS/evidence/`） | 命中 `Sparse.h` 行号引用处数 | 本批处置 |
|---:|---|---:|---|
| 1 | `dense_contract_research.md` | 37 | **★ 本批目标文档** |
| 2 | `hdr_line_ref_audit.md` | 21 | 登记册自身（§11.1 边界③：只登记、不改） |
| 3 | `ilu_sym_gate_proposal.md` | 16 |  |
| 4 | `ruling_renumber_occurrences.tsv` | 12 |  |
| 5 | `g14_b_class_plan.md` | 10 |  |
| 6 | `doc_line_ref_b6_scope.md` | 9 |  |
| 7 | `eigen_general_design.md` | 9 |  |
| 8 | `g14_warning_ledger.md` | 7 |  |
| 9 | `eigen_general_precheck.md` | 4 |  |
| 10 | `g15_pm001_ledger.md` | 4 |  |
| 11 | `dense_contract_cases_v1.md` | 3 |  |
| 12 | `doc_fake_field_name.md` | 3 |  |
| 13 | `eigen_general_seam.md` | 3 |  |
| 14 | `result_structsize_audit.md` | 3 |  |
| 15 | `ilu_negpivot.md` | 2 |  |
| 16 | `ilu_symmetry.md` | 2 |  |
| 17 | `bench_gate_baseline.md` | 1 |  |
| 18 | `codename_family_policy.md` | 1 |  |
| 19 | `flops_model_note.md` | 1 |  |
| 20 | `l8_ctx_source_design.md` | 1 |  |
| 21 | `order_bw_independent.md` | 1 |  |
| 22 | `result_structsize_batch_scope.md` | 1 |  |
| 23 | `s2_scope_ruling.md` | 1 |  |
| 24 | `solver_fault_outlet.md` | 1 |  |

- **合计**：`Sparse.h` 行号引用 **153** 处 / **24** 份被引文档。
- ★ **目标文档 = `dense_contract_research.md`（37 处 · 第 1 名）** ⇒ 依派工纪律「命中最多的 1 个文档，本批只做这一个」⇒ **本批只做它**（37 ≤ 80 ⇒ **不触发**「取引用数第二多」的规模条款）。
- ⚠ **派工单前提订正（先证伪）**：派工单写的两个候选路径是 `include/XF/Linalg/Sparse.h` 与 **`include/XF/Linalg/Convergence.h`** —— ★ **后者在本仓**不存在**（`include/XF/Linalg/` 实测只有 `Backend/Dense/Eigen/EigenGeneral/Iter/Oper/Ordering/Precond/PrecondRaw/Sparse.h`）；而 `Convergence.h` 的**真实路径**是 `include/XF/Solver/core/Convergence.h`（由 `ffde5e2`「`include/XF/Solver` 17 头搬入 6 簇」从 `include/XF/Solver/Convergence.h` 搬走）⇒ ⇒ **本批二选一实际只剩 `Sparse.h` 一个可选**（`Convergence.h` 实测命中 **161** 处 / **16** 份文档 ⇒ **命中文档数 16 < `Sparse.h` 的 24** ⇒ 即便按原口径也是 `Sparse.h` 胜出）。
- ⚠ **「各约 66 处」的口径澄清**：**66 / 66** 出自**裁定 184 的原始普查**（队列项 `DOC-LINE-REF-STALE` 的 notes「集中处：… · `Sparse.h` 66 · `Convergence.h` 66」）⇒ 那是 **2026-10-22 pin `4b90171` 上的「陈旧族」计数**，**不是今天的引用总数**（今天实测 `Sparse.h` **153** / `Convergence.h` **161**，口径见上）⇒ ⇒ **不影响本批选文档的结论**：两个口径下 `dense_contract_research.md` 都是 `Sparse.h` 的**第 1 名**（按引用总数 37；按陈旧族 26，其余文档引用总数最大仅 16 ⇒ 不可能反超）。

### 17.2 逐处三轴分类（**37 处**）+ 守恒自检

> **判据**（沿用 §11.1 三轴 · **未放宽**）：**先判 D**（文档是否自述行号基线）⇒ 自述 ⇒ 行号属**基线态** ⇒ **不改指**；不自述 ⇒ 才按 W / M 处理。**W 测试** = 写时基线（rev4）处被引行**是否含断言** ⇒ 不含 ⇒ **自始误引**；含但 HEAD 已不含 ⇒ **活指针漂移**。**M 的子处置** = 强 D 轴 ⇒ **只补「HEAD 现状说明」句**，不改行号（§14.1 + §15.4-① + §16.1）。
> ★ **D 轴判定依据（本批独立复核，未只看「行号与 commit 同行」）**：该文档**自述**在 **L36**「⇒ 本报告的**全部行号**与语义**以 rev4 为准**」⇒ **强 D 轴**（自述覆盖**全部行号**，不是局部措辞）⇒ 另在 L5 / L19 / L35 / L44 等处重复同一措辞（「本文行号以 rev4 为准」）⇒ ⇒ **37 处全部按基线态处理 · 一处不改指**。
> **落点口径**（承 §15.4-⑤）：被引散文**跨两行**时，落点取**引文起始行**。

| # | 文档行 | 引用串 | 断言（逐字锚 · 实测） | 轴 | 处置 | 依据（HEAD 实测） |
|---:|---:|---|---|---|---|---|
| 1 | 35 | `Sparse.h:24-32` | `随机抽样违反确定性纪律` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 2 | 35 | `Sparse.h:239-245` | `因子非零元数超` | D | 无须动 | 该断言在 HEAD 命中 **[409, 466, 545]** ⇒ 命中 3 处（**非唯一**）；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 3 | 35 | `Sparse.h:270-273` | `本入口不降级` | D | 无须动 | 该断言在 HEAD 命中 **484** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 4 | 36 | `Sparse.h:106` | `矩阵对称性（由**调用方**声明，本层只做抽样校验）` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 5 | 42 | `Sparse.h:251-253` | `求解失败绝不清零解向量` | D | **本批补注** | 该断言在 HEAD 命中 **440** ⇒ **唯一命中**；本批补「HEAD 现状说明」句（**纯插入**） |
| 6 | 44 | `Sparse.h:126` | `structSize;   ///< **首字段，必须 == sizeof(XfMatDesc)**` | D | 无须动 | 该断言在 HEAD 命中 **276** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 7 | 48 | `Sparse.h:64-66` | `为何是"追加"而不是"改造"` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 8 | 48 | `Sparse.h:57-70` | `末尾追加一个字段` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 9 | 144 | `Sparse.h:109` | `XF_MAT_SYMMETRIC  = 1,` | D | 无须动 | 该断言在 HEAD 命中 **259** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 10 | 184 | `Sparse.h:266` | `内存超限返回 XF_OOM（**不静默降级**` | D | 无须动 | 该断言在 HEAD 命中 **465** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 11 | 185 | `Sparse.h:251-253` | `求解失败绝不清零解向量` | D | 无须动 | 该断言在 HEAD 命中 **440** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 12 | 196 | `Sparse.h:245` | `对称性声明与矩阵结构矛盾返回` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 13 | 197 | `Sparse.h:24-32` | `随机抽样违反确定性纪律` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 14 | 222 | `Sparse.h:258` | `XfSolveReport* report` | **W** | 待人工择一 | 写时基线（rev4 `80a43ee`）被引行**不含**该断言 ⇒ 机械 W 测试命中；但按 §15.4-⑤「落点 = 引文起始行」口径，该引用指向的是**跨两行声明的起始行**⇒ 且候选**不唯一** ⇒ **不替人拍板** |
| 15 | 240 | `Sparse.h:24-32` | `随机抽样违反确定性纪律` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 16 | 270 | `Sparse.h:251-253` | `求解失败绝不清零解向量` | D | **本批补注** | 该断言在 HEAD 命中 **440** ⇒ **唯一命中**；本批补「HEAD 现状说明」句（**纯插入**） |
| 17 | 316 | `Sparse.h:274-276` | `单增量成本降至` | D | **本批补注** | 该断言在 HEAD 命中 **489** ⇒ **唯一命中**；本批补「HEAD 现状说明」句（**纯插入**） |
| 18 | 318 | `Sparse.h:17-22` | `两遍装配是唯一合法的矩阵构造路径` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 19 | 327 | `Sparse.h:17-22` | `两遍装配是唯一合法的矩阵构造路径` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 20 | 327 | `Sparse.h:274-276` | `单增量成本降至` | D | **本批补注** | 该断言在 HEAD 命中 **489** ⇒ **唯一命中**；本批补「HEAD 现状说明」句（**纯插入**） |
| 21 | 335 | `Sparse.h:285` | `void XfMat_Destroy(XfMat mat);` | D | 无须动 | 该断言在 HEAD 命中 **499** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 22 | 557 | `Sparse.h:285` | `void XfMat_Destroy(XfMat mat);` | D | 无须动 | 该断言在 HEAD 命中 **499** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 23 | 558 | `Sparse.h:245` | `对称性声明与矩阵结构矛盾返回` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 24 | 558 | `Sparse.h:239-245` | `因子非零元数超` | D | 无须动 | 该断言在 HEAD 命中 **[409, 466, 545]** ⇒ 命中 3 处（**非唯一**）；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 25 | 566 | `Sparse.h:24-32` | `随机抽样违反确定性纪律` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 26 | 566 | `Sparse.h:106` | `矩阵对称性（由**调用方**声明，本层只做抽样校验）` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 27 | 566 | `Sparse.h:24-32` | `随机抽样违反确定性纪律` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 28 | 566 | `Sparse.h:106` | `矩阵对称性（由**调用方**声明，本层只做抽样校验）` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 29 | 566 | `Sparse.h:106` | `矩阵对称性（由**调用方**声明，本层只做抽样校验）` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 30 | 568 | `Sparse.h:106` | `矩阵对称性（由**调用方**声明，本层只做抽样校验）` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 31 | 597 | `Sparse.h:107-112` | `typedef enum XfMatSymmetry` | D | 无须动 | 该断言在 HEAD 命中 **257** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 32 | 598 | `Sparse.h:64-66` | `为何是"追加"而不是"改造"` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |
| 33 | 598 | `Sparse.h:126` | `structSize;   ///< **首字段，必须 == sizeof(XfMatDesc)**` | D | 无须动 | 该断言在 HEAD 命中 **276** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 34 | 601 | `Sparse.h:246-250` | ``XF_ITER_PCG` 不由本入口承担` | D | 无须动 | 该断言在 HEAD 命中 **435** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 35 | 601 | `Sparse.h:246-250` | ``XF_ITER_PCG` 不由本入口承担` | D | 无须动 | 该断言在 HEAD 命中 **435** ⇒ **唯一命中**；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 36 | 613 | `Sparse.h:245` | `对称性声明与矩阵结构矛盾返回` | D | 无须动 | 该断言在 HEAD **已无逐字命中**（被引行已被后续 rev 改写）⇒ 定位器失效；该行**已带**「HEAD 现状」说明（`cf7b057` / `db37c5a`）⇒ 本批**不动** |
| 37 | 624 | `include/XF/Linalg/Sparse.h:17-22` | `两遍装配是唯一合法的矩阵构造路径` | D | 无须动 | 该断言在 HEAD **同号逐字命中** ⇒ 指针未漂 |

**守恒自检**（W + D + M + 待人工择一 = 命中总数）：

| 桶 | 处数 | 说明 |
|---|---:|---|
| **W**（自始误引） | **0** | 机械 W 测试命中 **1** 处（文档行 222）⇒ 依 §15.4-⑤「落点 = 引文起始行」口径**不构成自始误引** ⇒ 改列「待人工择一」（候选不唯一 ⇒ **不替人拍板**）⇒ ⇒ **可订正的自始误引 = 0** |
| **D**（文档自述行号基线 · **强**） | **36** | 自述 rev4 基线 ⇒ **一律不改指**；**本批分类时**的子桶：**指针未漂** **11** + **漂移且已补注** **21** + **漂移待补注** **4** = **36**；本批落盘后 ⇒ **已补注 21 → 25** · **待补注 4 → 0** |
| **M**（活指针漂移 · 独立成轴） | **0** | M 在本文档**被 D 轴吸收**（D 先判 ⇒ 不自述才按 W/M 处理）⇒ 活指针漂移实际发生 **26** 处，**全部**按 D 轴「只补说明句」处置 |
| **待人工择一** | **1** | 文档行 222 · `Sparse.h:258`（候选集见 §17.5） |
| **合计** | **37** | = 本批命中总数 **37** ✔（**守恒成立**） |

### 17.3 本批落盘（**4 处** · B1 档「HEAD 现状说明」纯插入）

> **纪律**：**只补说明句** · **不改行号** · **不改结论 / 不改断言 / 不改写历史记录** · **纯插入**（difflib 编辑序列只允许 `equal` + `insert`）· 新增文本内**含 0 处 `path:line` 引用**（⇒ 不新增陈旧引用面）· 表格行插在**最后一个 `|` 之前**（沿用 `cf7b057` 既有落位）⇒ **列数不变**。

| # | 文档行 | 引用串 | 写时基线（rev4）该处内容 | HEAD 同号该处内容 | 该断言在 HEAD 的落点 | 复核 |
|---:|---:|---|---|---|---|---|
| 1 | 42 | `Sparse.h:251-253` | `* @note **求解失败绝不清零解向量**：XF 的"绝不返回部分正确结果"纪律要求`（起于 rev4 :251） | `#endif` | **440**（**唯一命中**） | 独立推导吻合 |
| 2 | 270 | `Sparse.h:251-253` | 同上 | `#endif` | **440**（**唯一命中**） | 独立推导吻合 |
| 3 | 316 | `Sparse.h:274-276` | `* @note 非线性迭代的标准用法：①首增量 Factorize；②后续每增量 Assemble 后`（起于 rev4 :274） | `/// 稀疏矩阵描述（建模式契约）[STABLE]` | **489**（**唯一命中**） | 独立推导吻合 |
| 4 | 327 | `Sparse.h:274-276` | 同上 | 同上 | **489**（**唯一命中**） | 独立推导吻合 |

- ⚠ **文档行 327 另有一处 `Sparse.h:17-22`** ⇒ 该处**指针未漂**（HEAD :17-22 与 rev4 **逐字相同**）⇒ 本批在该行补注里**显式写明「仍在原行（指针未漂）」**，避免读者误以为全行都漂了。
- ⚠ **落盘量**：4 行共 **+785** 字符（+164 / +164 / +186 / +271）· **删除 0 字符** · 行数 **646 → 646**（`wc -l` LF 口径）· 表格块 **18 → 18**（列数失配块 **0 → 0**）· CR **0** · BOM **无** · U+FFFD **0**。

### 17.4 保留未改的清单（**32 处**）

| 桶 | 处数 | 逐处理由 |
|---|---:|---|
| **已带「HEAD 现状」说明** | **21** | 该行的说明句已由 `cf7b057`（B1 档批 · 43 处 / 32 触发行）与 `db37c5a`（批 6 轮 2）在位 ⇒ **本批不动**（重复补注 = 噪音）。⚠ **其 HEAD 读数仍然有效**：`Sparse.h` 的 blob 在 `b568edd`(2026-10-22) → `ef6a7e1` → `7b7307f` → `d613a05`(本批复核 HEAD) **逐次实测同为 `5d38e2d`** ⇒ 既有说明句引用的 HEAD 行号**未漂** ⇒ **无需重补** |
| **指针未漂**（HEAD 同号仍逐字命中） | **11** | 该断言在 HEAD **仍在被引的同一行** ⇒ **定位器仍有效** ⇒ **无须动**（文档行 35 / 48×2 / 197 / 240 / 318 / 327 / 566×2 / 598 / 624） |
| **合计保留** | **32** | |

### 17.5 待人工择一（**1 处** · 候选集实测）

| # | 文档行 | 引用串 | 断言（逐字） | 候选集（实测） | 判定依据 | 本批处置 |
|---:|---:|---|---|---|---|---|
| 1 | 222 | `Sparse.h:258` | `XfSolveReport* report` | **写时基线 rev4 `80a43ee`**：**259**, **279**（2 处）· **HEAD**：**451**, **493**（2 处） | 机械 W 测试命中（rev4 :258 是 `XfStatus XfMat_Solve(XfMat mat, XfField rhs, XfField x,`，断言落在**续行** :259）⇒ 但按 §15.4-⑤「落点 = 引文起始行」，引用指向的是**跨两行声明的起始行** ⇒ **不构成自始误引**；且候选**不唯一**（rev4 与 HEAD 各 2 处）⇒ ⇒ **候选集给出，不替人拍板** | **不改**（强 D 轴 ⇒ 不改指）· 登记待裁 |

- **反向风险（如实登记）**：该行说「同 `Sparse.h:258` 的 `XfSolveReport* report` 可空风格」⇒ 读者按 :258 只会看到 `XfMat_Solve` 声明的**首行**，**看不到** `report` 参数（它在 :259）⇒ **指针可读但不够直观** ⇒ 若负责人裁定改指，**须同时裁定「落点 = 引文起始行」还是「落点 = 引文所在行」**（锚一换，全部同类引用的落点口径即变 ⇒ 属**裁定事项**，本批**不自行改锚**）。

### 17.6 复算命令（本批 · 可逐字重放）

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/b4/extract.py Sparse'      # ① 引用全集（`Sparse.h` 153 处 / 24 文件）+ 全仓覆盖自证
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/b4/survey_table.py'      # ② 聚合普查表（§17.1）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/b4/axes.py'             # ③ 逐处三轴分类（§17.2）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/b4/probe.py'             # ④ 待择一处的候选集实测（§17.5）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/b4/verify.py'            # ⑤ 交付终检（纯插入 / 无新 path:line / 引用零丢失 / 编码 / 表列数 / **NOCHANGE 不动点**）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git show 80a43ee:include/XF/Linalg/Sparse.h | wc -l'   # ⑥ 写时基线（rev4）行数 = 291
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git rev-parse HEAD:include/XF/Linalg/Sparse.h'        # ⑦ 目标头 blob = 5d38e2d…
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/lint.py --root .'        # ⑧ 门禁（常规档；⚠ 禁 --strict —— 那是诊断档）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/plancheck.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/enccheck.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/dispatch.py --check'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/ruling_ref_check.py --root .'
```

> ⚠ **① 的前置条件**：提取器**必须**跳过登记册 `hdr_line_ref_audit.md` 中**以 `## 14.` 开头的段标题起、至文末**（⇒ 含 §15 / §16 / **§17** 整段）⇒ 否则本节与 §14.2 里**逐字引用**的引用串会被重复计入 ⇒ ⇒ **照抄复算的人必须先确认这一点**。

### 17.7 门禁读数（本批实测 · **常规档** · 禁 `--strict`）

| 门禁 | 命令 | rc | 备注 |
|---|---|---:|---|
| G3 lint | `python3 tools/lint.py --root .` | **0** | ⚠ **读数随并发态变化，故两次都登记**：**首次**读数 **rc=1**，唯一命中项在 **`tools/enccheck.py`**（**不是本批文件**）⇒ 实测归因：`git show HEAD:tools/enccheck.py` 的**超长行数 = 0**，工作树版本 **= 1**（`awk 'length>120'`）⇒ 该行来自**并发 lane 对 `tools/enccheck.py` 的在途改动**（两次运行的行号还从 :227 移到 :224 ⇒ 该 lane **正在写**）⇒ ⇒ **本批 2 个文件零违规**（本批新增行 >120 字符数 = **0**）；**交付时复跑读数 = rc=0**（扫描 269 文件 · **0** 处）⇒ ⇒ 该 lane 已自行收口 |
| G? plancheck | `python3 tools/plancheck.py --root .` | **0** | 扫描 227 文件，0 处 |
| G? enccheck | `python3 tools/enccheck.py --root .` | **0** | 扫描 491 文本文件，0 处（替换字符 0 · 非 UTF-8 0 · C0 控制字符 0） |
| G13 dispatch | `python3 tools/dispatch.py --check` | **0** | 队列 313 项 · 校验通过 |
| ruling_ref | `python3 tools/ruling_ref_check.py --root .` | **0** | 一致（撞号 0 · 悬空 0） |

### 17.8 未决问题与反向风险（如实登记）

1. ⚠ **派工单的三条前提与盘上事实不符（已先证伪，未据此扩大范围 / 未改判据）**：① 目标头候选 `include/XF/Linalg/Convergence.h` **不存在**（真实路径 `include/XF/Solver/core/Convergence.h`，由 `ffde5e2` 搬走）⇒ **二选一实际只剩 `Sparse.h`**；② 派工单要求「追加 `## 13`」⇒ ★ **本文件 `## 13` 已被**（批 3 段）**占用**，且文件已有 `## 14` / `## 15` / `## 16` ⇒ ⇒ **追加 `## 13` 会造出重号并打断本文档内部的「沿用 §11.1 三轴」类交叉引用** ⇒ ⇒ **本批改追加 `## 17`**（下一个空号）⇒ ⇒ **既有内容逐字节未改**（`git diff` 只在文末新增，见 §17.9）；③ 派工单的「各约 66 处」是 **裁定 184 原始普查的「陈旧族」计数**（pin `4b90171`），不是今天的引用总数（今天实测 `Sparse.h` **153** / `Convergence.h` **161**）⇒ **不影响选文档结论**（两口径下目标文档都是第 1 名）。
2. ⚠ **本批的处置档位是 B1（补说明句）而不是改指**：该文档**自述 rev4 基线**（**强 D 轴**）⇒ 依裁定 240 + §14.1 + §15.4-① **改指即篡改取证记录** ⇒ ⇒ 本批**一处行号都没改** ⇒ ⇒ 读者按那批行号去查**仍会扑空** ⇒ **这是设计意图**（保住「当时核过、后来漂了」的考古线索），正确读法是**按说明句里给的符号名 / 断言文本**去 HEAD 核对。
3. ⚠ **并发态（交付时主树另有他人在途产物）**：`src/Linalg/Ordering/Ordering.cpp` · `tests/CMakeLists.txt` · `tests/Numeric/Framework/Analytic.h` · `tests/Numeric/TestNumericAnalytic.cpp` · `tools/benchgate.py` · `tools/enccheck.py` 均**有未提交改动**（**非本批所写**）⇒ ⇒ **本批只改 1 份目标文档 + 本文件追加 §17** ⇒ **未** `git add` / `commit` / `push`。★ **写面归属佐证**：队列项 `DOC-LINE-REF-STALE` 的 `owns` **含** `docs/DEFECTS/evidence/dense_contract_research.md` 与 `docs/DEFECTS/evidence/hdr_line_ref_audit.md`（`queue.json` 实测）⇒ ⇒ 落盘**未覆盖**他人改动。
4. ⚠ **「落点 = 引文起始行」口径未决**（承 §15.4-③）：文档行 222 是唯一一处机械 W 测试命中的引用 ⇒ 它暴露了一个**口径问题**（跨行声明该指首行还是所指行）⇒ ⇒ 本批**只登记**（§17.5）⇒ ⇒ 若负责人裁定改口径，**同族引用需再改一次**。
5. ⚠ **量具口径的已知局限（如实登记）**：本批的「指针是否仍有效」量具用**逐字锚串**判定（锚串取自文档的断言文本）⇒ 对**散文改写**型漂移不敏感（例：rev4 :29 的 `报 ILL_COND` 在 HEAD 已全名化为 `报 XF_LINALG_ILL_COND` ⇒ 该处**算漂移**，但读者按原行号仍能读到**同一段**）⇒ ⇒ 本批把这类**段仍在原号**的情形计入「指针未漂」⇒ ⇒ 该口径与 §16.3「前后读数不变是设计使然」同源 ⇒ **不构成漏改**（段仍在原号 ⇒ 定位器未失效）。
6. ⚠ **其余候选未做** ⇒ **登记 ≠ 豁免** ⇒ 后续批次继续按「先范围实测、再落盘补注」推进。
7. ⚠ **本文件既存表格列数失配（**既存** · 非本批引入 · 如实登记 · **未改**）**：用「转义竖线感知」的列数量具实测 ⇒ **HEAD** 与**工作树**的失配块**完全相同**（**1** 块 · 起于 **L1143** 的 §10.2 表 · 该块 **28** 行里 **1** 行为 **8** 列而其余 **27** 行为 **6** 列）⇒ ⇒ **本批的 §17 未新增任何失配块**（失配块数 **1 → 1**）⇒ ⇒ 该块**在本批写面之外**（§0–§16 逐字节不动）⇒ ⇒ **只登记，交负责人裁**。⚠ **判读提醒（承 AGENTS.md §7.12）**：该行的「列数差」来自单元格代码段里的**字面竖线**（` 181|` → ` 225|`）⇒ ⇒ **先确认量具是否认识该语法**，再判「文档有缺陷」。

### 17.9 追加证据（**既有内容逐字未变**）

- `git diff --numstat -- docs/DEFECTS/evidence/hdr_line_ref_audit.md` ⇒ **新增行数 = 本节行数，删除行数 = 0** ⇒ ⇒ **纯追加**（既有 §0–§16 **逐字节未变**）。
- `git diff --unified=0 -- docs/DEFECTS/evidence/hdr_line_ref_audit.md` 的 **hunk 头全部落在文末**（`@@ -<旧末行>,0 +<新>,<新增> @@`）⇒ ⇒ 改动**只在文末追加**。
- 目标文档侧：`git diff --numstat -- docs/DEFECTS/evidence/dense_contract_research.md` ⇒ **+4 / −4 行**（4 行**行内**被替换为「原行 + 纯插入」⇒ 按 `git diff --numstat` 记为 4 增 4 删，但**删除的 4 行逐字都在新行里** ⇒ 实测**删除字符数 = 0**，见 §17.3 与 `build/b4/verify.py` 的 difflib 编辑序列判定）。
