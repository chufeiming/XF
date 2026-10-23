# `docs/ABI/XF_0.1.0-*` 残留引用 · B 类逐处判定与改写方案

> **本件**：队列项 `DOC-LINE-REF-0.1.0-BATCH` 的**第一步**（只读调研 + 逐处判定 + 改写方案）。
> **本件不改任何源码 / 文档**（`docs/ABI/**` · `include/**` · `src/**` · `docs/DEFECTS/**` 一字未动）；
> **未 `git add` / `commit` / `push`**。唯一写面 = 本文件 + `build/w33_*` 临时件（`build/` 已 gitignore）。
> **观测基准**：commit `61061d014d12105226f361d66396c38a20e6198c`（`git rev-parse HEAD`，时点 2026-10-22）。
> **判据纪律**：**D 轴覆盖「行号 + 结论数字 + 逐字引用的工具输出」**（裁定 190 纪律升级）⇒
> 本件对「数字」的处置与对「行号」同档，不放松。
> **施工方**：负责人或后续组员（按 §8 分批执行）。

---

## 0. 一页摘要

| 项 | 结论 |
|---|---|
| **普查总数（HEAD `61061d0`）** | **142 行 / 149 path-token / 28 份宿主文档**（口径见 §2） |
| **我的分类（A : B）** | **A = 84 处 / 14 份文档**　**B = 58 处 / 14 份文档**（合计 142 ✓） |
| **与上游 57 / 56 的关系** | 上游数在 **`cc24ef3`** 上测得；本件**逐项复现**了该提交上的 **113 / 116 / 26** 三个口径 ✅；**在 HEAD 上两者不等**，差异 **逐条列在 §4.3**（共 **9 条**，含 **B→A 1 份 / 已订正 4 份 / 新增宿主 3 份**） |
| **B 类的实际可动面** | 58 处中：**R1 改指 16 处** · **R2 改指+改数字 3 处** · **R3 保留+旁注 3 处** · **N 不改 36 处**（理由逐处随行） |
| **「等长」保证** | 全部处置**不改宿主文件的行数** ⇒ 宿主自身行号**零漂移**；`R1`/`R2` 额外**字符级等长** |
| **现行基线** | `docs/ABI/XF_0.2.0-abi.txt`（**2688 行 / 2213 条条目** · `abi.py --check` 实测）—— **冻结面，不改** |
| **0.1.0 基线的下落** | **不是被删除，是被改名**（`2f8020a`）⇒ `docs/ABI/XF_0.1.0-*` 在 HEAD **5 份全 MISSING** |
| **施工分批** | **4 批**（见 §8）：批1 `queue.json` **10 处** · 批2 关联章节式纯路径 **6 处** · 批3 含数字行 **6 处** · 批4 不动（**36 处**） |
| **每批验收** | `python3 tools/abi.py --check --root .` ⇒ **rc=0** 且 0.2.0 基线 **sha256 不变**（§8.3） |

**一句话结论**：**B 类 58 处里只有 22 处该改**（R1 16 + R2 3 + R3 3），
其余 **36 处**受**裁定 190 ③ 方案甲**、**裁定 199 ③**（引用面三类）或**D 轴**保护 ⇒ **一律不改**。
⚠ **不要按上游的「56 处逐处改指」直接施工** —— 那是 `cc24ef3` 的快照，HEAD 上其中 **12 处已被裁定 189 订正**。

---

## 1. 范围、对象与一条必须先讲清的事实

### 1.1 本单的对象

队列项标题「订正：`docs/ABI/XF_0.1.0-*` 的 B 类扑空引用 56 处」**有歧义**，本件据上游 §4.3 把它确定为：

> **对象 = 全仓范围内「指向 `docs/ABI/XF_0.1.0-*` 路径族」的残留引用**（引用出现在**别的文档**里）。

**理由（实测）**：`docs/ABI/XF_0.1.0-*` 这 5 份文件在 HEAD **已被改名**，**不在仓内** ⇒
「`docs/ABI/XF_0.1.0-*` **内部**的跨文档行号引用」这个读法**在 HEAD 无对象**
（`git cat-file -e HEAD:docs/ABI/XF_0.1.0-abi.txt` ⇒ **MISSING**，5 份全 MISSING）。
而上游 §4.3 的分类清单（57 / 56）**正是按「指向 0.1.0 路径族的残留引用」做的** ⇒ 本件沿用上游口径。
⚠ 上游 §4.3 的 113 行 / 116 token / 26 宿主 **也在 `cc24ef3` 上测得** ⇒ 本件在 §4.3 给出 **HEAD 上的差量**。

### 1.2 0.1.0 基线的下落（实测三证）

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  git log --oneline --name-status -- docs/ABI/ | head -12"
```
⇒ `2f8020a` 的 `R099 / R098 / R076` 三行 = **改名**（`docs/ABI/XF_0.1.0-*.txt` → `docs/ABI/XF_0.2.0-*.txt`），
**不是删除**。⇒ **读者按 0.1.0 路径去查 ⇒ 扑空**（文件不在仓内）⇒ 这正是 B 类要处理的问题。

⚠ **例外（实测）**：`docs/ABI/XF_0.1.0-handle-outdepth.txt` **从未存在过**
（`git log --all --oneline -- 'docs/ABI/XF_0.1.0-handle-outdepth.txt'` ⇒ **空**；
`60b4975` 新增的是 `XF_0.2.0-handle-outdepth.txt`）⇒ 凡引用它的**写下时就错**（W=False）⇒
**必订正**（本件落在 `docs/BACKLOG/queue.json:3768`，处置 = R1）。

---

## 2. 普查口径（三个口径 · 全部可复跑）

**口径定义**（三个口径各自独立成立，**不得混用** —— 裁定 189 已订正过「92 处」的混用事故）：

| 口径 | 定义 | 复现命令 |
|---|---|---|
| **口径1** | 含 `docs/ABI/XF_0.1.0` 的**行**数 | `git grep -n 'docs/ABI/XF_0\.1\.0' HEAD -- . \| wc -l` |
| **口径2** | `docs/ABI/XF_0.1.0<token>` **path-token 出现次数** | `git grep -o 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*' HEAD -- . \| wc -l` |
| **口径3** | **宿主文档**数 | `git grep -l 'docs/ABI/XF_0\.1\.0' HEAD -- . \| wc -l` |
| **口径4** | 带**行号**形态 `path:NNN` | `git grep -n 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*:[0-9]' HEAD -- . \| wc -l` |

⚠ **口径 4 的三形态陷阱**（本件踩过并修好）：引用「某文件某行」在本仓有 **3 种写法** ——
`文件.md:1392`（冒号）· `文件.md<TAB>1392`（**TSV 制表符**，`ruling_renumber_occurrences.tsv` 用的是这个）
· `文件.md 1392`（空格）。**只查冒号形态 ⇒ 引用面被严重低估**（本件实测：漏 5 处，见 §7.2）。

### 2.1 实测读数（两个时点）

| 时点 | 口径1 行 | 口径2 token | 口径3 宿主 | 口径4 path:NNN | 被引目标分布（token） |
|---|---:|---:|---:|---:|---|
| **`cc24ef3`**（上游 §4.3 的观测点） | **113** | **116** | **26** | 16 处 / 15 行 | `abi.txt` **80** · `typedef-prose.txt` **20** · `abi-ptr.txt` **8** · `family-name.txt` **6** · `handle-outdepth.txt` **1** · 裸 `XF_0.1.0-` **1** |
| **`61061d0`**（HEAD · 本件的施工依据） | **142** | **149** | **28** | 16 处 / 15 行 | `abi.txt` **91** · `typedef-prose.txt` **19** · `family-name.txt` **10** · `abi-ptr.txt` **9** · 裸 `XF_0.1.0-` **9** · `handle-outdepth.txt` **7** · 裸 `XF_0.1.0` **4** |

⇒ **三个口径在 `cc24ef3` 上与上游逐项吻合**（113 / 116 / 26 / 16 处·15 行 / 80·20·8·6·1·1）
⇒ **量具已通过上游 oracle 校验**（§3.2）。

> ⚠ **上游 §4.3 的「目标分布」复现命令有一处缺陷（本件已修正并留痕）**：
> 上游写的是 `git grep -o 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*' HEAD -- . | sed 's/^[^:]*://' | sort | uniq -c`
> ⇒ 但 `git grep -o` 的输出格式是 **`HEAD:<宿主路径>:<命中>`** ⇒ `sed 's/^[^:]*://'` **只去掉 `HEAD:`**，
> 剩下的是 **`<宿主路径>:<token>`** ⇒ 该命令产出的是**「宿主 × 目标」配对分布**，**不是**「目标文件分布」。
> ⇒ **本件用的正确命令**是 `sed 's/^.*://'`（去到**最后一个**冒号 ⇒ 只剩 token）
> ⇒ 实测在 `cc24ef3` 上给出 **80/20/8/6/1/1**，与上游 §4.3 表格**逐项吻合** ✅。
> ⇒ ⚠ **同一坑对中文名路径更狠**：默认 `core.quotePath=true` 会把 `txt/XF/21_架构决策记录.md` 转义成
> `txt/XF/21_\346\236...` ⇒ **必须加 `-c core.quotePath=false`**（裁定 190 登记过同类事故）。

---

## 3. 量具与判据

### 3.1 量具（`build/w33_*.py` · 只读 · 全部在 `build/`，gitignored）

| 脚本 | 作用 |
|---|---|
| `build/w33_linerref.py` | 三个口径普查 + 逐行 dump |
| `build/w33_classify3.py` | D 轴 / W 轴机械分类 |
| `build/w33_btable.py` | B 类逐处处置表（58 行） |
| `build/w33_citesurf2.py` | 引用面（**三形态**）扫描 |
| `build/w33_stats.sh` / `w33_verify_map.sh` / `w33_quotes.sh` | 基线统计 / 行号映射核验 / 逐字引文采集 |
| `build/w33_gen_evidence.py` | 本件的**排版器**（表格数据全部来自实测产物，不手写） |

### 3.2 量具自检（**阳性 + 阴性对照** —— 先自检再判定）

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 build/w33_citesurf2.py --commit HEAD --selfcheck"
```

| 对照 | 目标 | 期望 | 实测 | 结论 |
|---|---|---|---|---|
| 阳性 | `D-10-dense-rulings.md:1392` | HIT | **HIT 3 处**（`ruling_renumber_occurrences.tsv:408/409/410`，**TSV 制表符形态**） | ✅ |
| 阳性 | `l8_ctx_source_design.md:169` | HIT | **HIT 1 处**（`ruling_renumber_occurrences.tsv:971`，TSV 形态） | ✅ |
| 阳性 | `coupled_partial_field.md:23` | HIT | **HIT**（`hdr_line_ref_audit.md:409`，冒号形态） | ✅ |
| 阴性 | `analysis_handle_contract.md:317` | MISS | **MISS** | ✅（**反向确认**：该行确实未被引用） |
| 阴性 | `analysis_handle_contract.md:9999` | MISS | **MISS** | ✅ |
| 阴性 | `D-10-dense-rulings.md:99999` | MISS | **MISS** | ✅ |

⚠ **自检抓到我自己的一个错**：第一版阳性对照里我写了 `analysis_handle_contract.md:317`「期望 HIT」，
**实测 MISS** ⇒ 报红先怀疑量具 ⇒ 回查 ⇒ **是期望错了**（该行确实无人引用），**不是量具漏检**
（同一版量具对另 3 个阳性全部 HIT）⇒ 改期望值后自检通过。
⚠ **第二版量具**（只查冒号形态）会把上表前 2 个阳性**判成 MISS** ⇒ **量具漏检** ⇒ 已改为三形态（§2 陷阱）。

### 3.3 我的分类判据（三轴 · 机械可跑）

| 轴 | 定义（机械判据） | 复现 |
|---|---|---|
| **D 轴**（是否自述时点） | 宿主文档命中**「自述基准句型」** ⇒ `D=是`。**两级**：<br>**D-head** = 句型命中于**文首 40 行**内（文档级基线声明）<br>**D-body** = 命中于文首 40 行外，**但经人工复核确认该句绑定「本文的行号/数字/快照」**<br>句型表（12 条）见 `build/w33_classify3.py` 的 `D_PAT` | `python3 build/w33_classify3.py --commit HEAD` |
| **W 轴**（写下时是否正确） | 被引目标在该引用**首次引入的提交**处是否存在。**W=False ⇒ 自始误引 ⇒ 必订正**（与 D 轴无关） | `git log -S '<token>' --reverse -- <host>` + `git cat-file -e <c>:<target>` |
| **M 轴**（引用性质） | 人工判定四类：**① 定位指针**（读者会照着去查）· **② 历史事实陈述** · **③ 登记 / 建议订正表条目** · **④ 裁定原文 / ADR 决策链** | 逐处人读 |

**分类规则**：

| 类 | 条件 | 处置 | 理由 |
|---|---|---|---|
| **A** | `D=是 ∧ W=True` | **一处都不改** | 对过去的忠实记录（裁定 184 ②） |
| **A′** | `D=是 ∧ W=False` | **必订正** | 自始误引 ⇒ 从来不是忠实记录 |
| **B** | `D=否`（且 M 轴为①定位指针） | **该改指现行基线** | 读者按它去查必然扑空 |
| **B-N** | `D=否` 且 M 轴为②③④ | **不改** | 方案甲（裁定 190 ③）/ 引用面三类（裁定 199 ③） |

⚠ **D-body 的 6 处人工复核**（机器判出但须人读，**逐条记录**）：

| 宿主:行 | 句型命中 | 人工判定 | 依据 |
|---|---|---|---|
| `abi_voidptr_impact.md:91` | 当前工作树行号 | **D=是** | 「行号 = 2026-10-20 当前工作树行号，仅供定位」⇒ 覆盖全表 |
| `eigen_general_design.md:85` | 当时的实测快照 | **D=是** | 「**本文件其余内容**仍是当时的实测快照」⇒ 显式文档级 |
| `abi_number_consistency_audit.md:440` | 本报告的行号 | **D=是** | 「⇒ **本报告的行号**以 HEAD `3505de8` 为准」⇒ 文档级 |
| `convergence_rule_gaps.md:465` | 本报告的行号 | **D=是** | 「⇒ 本报告的行号**以 §10.3 自证脚本运行时刻为准**」⇒ 文档级 |
| `faulttext_status_design.md:444` | 各次实测当时的树 | **D=是** | 「§1 各行的基线版本以各次实测当时的树为准」⇒ 文档级 |
| **`D-10-dense-rulings.md:1448` / `:3309`** | 行号口径 / 当时的实测快照 | **D=否** ❌ | `:1448` 是**裁定 57 的标题措辞**（「变更记录行号口径」）；`:3309` 是**裁定 132/133 正文**里的局部措辞 ⇒ **都不是文档级自述** ⇒ 与上游一致（D-10 落 B） |

---

## 4. 分类结果与上游交叉校验

### 4.1 我的结果（HEAD `61061d0`）

| 类 | 处数 | 宿主文档 |
|---|---:|---:|
| **A**（D=是 ∧ W=True ⇒ 不许改） | **84** | **14** |
| **B**（D=否 ⇒ 该改） | **58** | **14** |
| 合计 | **142** | **28** |
| （另：`coupled_partial_field.md` D=是 但 HEAD 命中 **0** 处 ⇒ 已被裁定 189 全数订正） | | |

### 4.2 上游结果（`cc24ef3`）

| 类 | 处数 | 宿主文档 |
|---|---:|---:|
| A | 57 | 12 |
| B | 56 | 14 |
| 合计 | 113 | 26 |

### 4.3 差异逐条（**不硬凑 57/56**）

| # | 差异 | 处数 | 上游 | 本件 | 依据 |
|---:|---|---:|---|---|---|
| ① | **`l8_fam_write_scope.md`** 整份从 B 移入 A | **3** | B | **A** | 宿主 **`:4`**「**取证基线**：仓库 `/mnt/e/MiniMax/XF`，提交 `a3ae705`（工作树干净）」⇒ **命中上游 §4.1 句型表 ④** ⇒ D=是；且 W=True（`XF_0.1.0-abi.txt` 在 `a3ae705` 存在）⇒ **A**。⚠ **上游把它落 B 的依据是「`:126` 只说『行号不可作主键』，未给基准 commit」—— 漏看了 `:4` 的文档级自述** ⇒ **本件判上游此处为疏漏**（反向风险：若负责人认定「取证基线」不足以覆盖本文行号，则这 3 处应回落 B，处置仍是 R1 等长改指 ⇒ **两种口径下施工动作相同**，风险可控） |
| ② | `coupled_partial_field.md` | **7** | A | **消失（0）** | 裁定 189（提交 `2b00e3f`，**晚于** `cc24ef3`）已把它全部 7 处改为 `docs/ABI/XF_0.2.0-typedef-prose.txt:89` ⇒ **HEAD 已无残留** |
| ③ | `callback_fault_outlet.md` | **2** | A | **A（−2）** | 同上批次已订正（`:50` / `:138` → `docs/ABI/XF_0.2.0-abi.txt:2077`） |
| ④ | `solver_fault_outlet.md` | **2** | A | **A（−2）** | 同上批次已订正（`:63` / `:64` → `docs/ABI/XF_0.2.0-abi.txt:1964` / `:2052`） |
| ⑤ | `abi_voidptr_impact.md` | **1** | A | **A（−1）** | 同上批次已按「保留原文 + 旁注指路」范式订正（`:75`）⇒ 该行已自带「该基线文件已不在仓内，现行为 `docs/ABI/XF_0.2.0-abi.txt`」 |
| ⑥ | **新 A 宿主** `abi_enum_comment_stale_refs.md` | **24** | — | **A** | 上游 §4.3 的**普查报告自身**（提交在 `cc24ef3` 之后）⇒ 24 处全在**登记 / 建议订正表**里 ⇒ 逐字引用 ⇒ 不改 |
| ⑦ | **新 A 宿主** `xref_anchor_policy.md` | **1** | — | **A** | `:523`「其余多为**真悬空**（`docs/ABI/XF_0.1.0-abi.txt` —— 裁定 190 裁定 ⑥ 的「**被改名**」旧基线）」⇒ **普查结果表内** ⇒ 逐字引用 ⇒ 不改 |
| ⑧ | **新 B 宿主** `solver_fanout_compat_header.md` | **1** | — | **B** | `:91` 句中的 `docs/ABI/XF_0.1.0-*` 是**路径族通配**（讨论上游报告的分类对象）⇒ 不是指针 ⇒ 处置 = **N 不改** |
| ⑨ | `D-10-dense-rulings.md` | **+3** | 19 | **22** | 裁定 189 / 190 的**裁定原文**（`:3841` / `:3846` / `:3862`）引用了 0.1.0 路径 ⇒ 属 **④裁定原文** ⇒ N 不改 |

⇒ **口径差别的根因一句话**：**上游数在 `cc24ef3`、本件数在 `61061d0`**；
`cc24ef3 → HEAD` 之间发生了 **①裁定 189 订正 12 处** ②**两份新报告各带 25 处引用** ③**台账追加 3 处**。
⇒ **「56 处逐处改指」这个施工指令照搬到 HEAD 会改坏已订正的内容** ⇒ **必须按本件的 HEAD 口径施工**。

---


---

## 5. B 类逐处判定表（**58 处 / 14 份宿主文档** · HEAD = `61061d0`）

> **口径**：出现次数 · **时点**：commit `61061d0`（`git rev-parse HEAD`）· **范围**：`docs/ABI/XF_0.1.0*` 残留引用的全部宿主文档（见 §2 普查）。

> **处置码**：`R1` 改指（纯路径等长替换）· `R2` 改指 + 更新统计数字 · `R3` 保留原值 + 就地旁注 · `N` 不改（理由随行）。

> **等长口径**：「等长」= **等行数**（不改宿主文件的行数 ⇒ 宿主自身行号零漂移）。`R1`/`R2` 额外满足**字符级等长**；`R3` 因需追加旁注而字符变长，但**仍不增行**。


### B-01 · `docs/BACKLOG/queue.json:259`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-abi.txt"
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-abi.txt"
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-02 · `docs/BACKLOG/queue.json:286`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-abi.txt"
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-abi.txt"
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-03 · `docs/BACKLOG/queue.json:596`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-abi.txt"
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-abi.txt"
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-04 · `docs/BACKLOG/queue.json:1192`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-abi.txt",
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-abi.txt",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-05 · `docs/BACKLOG/queue.json:3040`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-abi.txt",
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-abi.txt",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-06 · `docs/BACKLOG/queue.json:3261`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-abi-ptr.txt",
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-abi-ptr.txt",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-07 · `docs/BACKLOG/queue.json:3275`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`

- **原文（逐字）**：
  ```
        "notes": "裁定 70 的落地项。⚠ **不收绝对宽度**（structSize 已由宿主按 sizeof 校验 ⇒ 入快照会造成 32/64 位假红）。⚠ **主快照不得动**（0.1.0 基线与其名字级契约语义须完整保留、历史可比）。⚠ **登记 ≠ 豁免**：本门禁须有自己的判据与失败模式，照常打印、单列计数、--strict 可判红、删行即恢复判红。⚠ 不得把内核私有挂载点（如 XfSolverCtx.familyState）升格为公共契约。\n\n**已验收（2026-10-20 负责人，D-10 裁定 75）**：新门禁 tools/abi_ptr.py（728 行）+ 首期基线 docs/ABI/XF_0.1.0-abi-ptr.txt（**140 条槽位 / 48 结构体 / 63 头**）+ 反例自测 tests/Unit/Gate/TestAbiPtr.py（39 断言）。**主快照零重基线**（2541 条不变）⇒ 0.1.0 基线与名字级契约语义完整保留。**失明清单 22/22 全覆盖**（序号级核对一致 26/不一致 0）。**14 组变异**：M1/M2/M3/M4（盲区 void* 增/删/重排/改名）**G5 全绿、本门禁全红** ⇒ 四类盲点封住；M5 类别变化 ⇒ 本门禁红；M11 删登记行 ⇒ 恢复判红（登记≠豁免，已锁成断言）；M14 版本提升 ⇒ **退出码 2**（门禁不可用，不静默变绿）。**解析器与 G10 对拍**：结构体 153/153、指针字段 84/84、类别 0 差异。**两级判据采信组员设计**（契约级判红；挂载点级：存在性+序号冻结判红但单列不要求提升 minor，类别变化只提示 + --strict 可判红 + 删行即恢复判红）⇒ 私有挂载点不升格为公共契约。**接线由负责人完成**（tests/CMakeLists.txt 注册 gate_abi_ptr + gate_abi_ptr_selftest）⇒ ctest 41→43。已知缺口登记：标量字段类型/宽度（M6 本门禁绿）、回调 typedef 签名、跨平台 pack 口径、历史指针面无比可比基线（方案 C 固有代价）。"
  ```

- **处置**：**N 不改** —— notes 里的**历史事实陈述**（「0.1.0 基线与其名字级契约语义须完整保留、历史可比」= 裁定 70 的核心目的）⇒ 改它=改写历史陈述 ⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）

- **等长替换文本（完整新行）**：
  ```
        "notes": "裁定 70 的落地项。⚠ **不收绝对宽度**（structSize 已由宿主按 sizeof 校验 ⇒ 入快照会造成 32/64 位假红）。⚠ **主快照不得动**（0.1.0 基线与其名字级契约语义须完整保留、历史可比）。⚠ **登记 ≠ 豁免**：本门禁须有自己的判据与失败模式，照常打印、单列计数、--strict 可判红、删行即恢复判红。⚠ 不得把内核私有挂载点（如 XfSolverCtx.familyState）升格为公共契约。\n\n**已验收（2026-10-20 负责人，D-10 裁定 75）**：新门禁 tools/abi_ptr.py（728 行）+ 首期基线 docs/ABI/XF_0.1.0-abi-ptr.txt（**140 条槽位 / 48 结构体 / 63 头**）+ 反例自测 tests/Unit/Gate/TestAbiPtr.py（39 断言）。**主快照零重基线**（2541 条不变）⇒ 0.1.0 基线与名字级契约语义完整保留。**失明清单 22/22 全覆盖**（序号级核对一致 26/不一致 0）。**14 组变异**：M1/M2/M3/M4（盲区 void* 增/删/重排/改名）**G5 全绿、本门禁全红** ⇒ 四类盲点封住；M5 类别变化 ⇒ 本门禁红；M11 删登记行 ⇒ 恢复判红（登记≠豁免，已锁成断言）；M14 版本提升 ⇒ **退出码 2**（门禁不可用，不静默变绿）。**解析器与 G10 对拍**：结构体 153/153、指针字段 84/84、类别 0 差异。**两级判据采信组员设计**（契约级判红；挂载点级：存在性+序号冻结判红但单列不要求提升 minor，类别变化只提示 + --strict 可判红 + 删行即恢复判红）⇒ 私有挂载点不升格为公共契约。**接线由负责人完成**（tests/CMakeLists.txt 注册 gate_abi_ptr + gate_abi_ptr_selftest）⇒ ctest 41→43。已知缺口登记：标量字段类型/宽度（M6 本门禁绿）、回调 typedef 签名、跨平台 pack 口径、历史指针面无比可比基线（方案 C 固有代价）。"
  ```

- **该行是否被行号引用**：**是** · `docs/DEFECTS/evidence/abi_fl_capture_width.md:306`；`docs/DEFECTS/evidence/hdr_line_ref_audit.md:929`


### B-08 · `docs/BACKLOG/queue.json:3525`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-typedef-prose.txt"
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-typedef-prose.txt"
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-09 · `docs/BACKLOG/queue.json:3634`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
        "notes": "裁定 79 的实施批次。⚠ D0 推论：回调侧最终**既无码也无 verdict 出参位** ⇒ 新契约必须给回调一个**失败表达位**；且 D7 ⇒ 未知码判为内核失败（不猜）。 ⚠ **裁定 90 追加的强制前置**：回调 typedef 的 `@return` 被 `docs/ABI/XF_0.1.0-typedef-prose.txt` 以 **P 行（契约级）**冻结 ⇒ 抽 `XF_MATH_NO_CONVERGE`（裁定 79 D0）会触发 **TP002 判红** ⇒ **必须同批 `--accept` 重基线该基线**（而 `prose_matrix_check` 对回调 typedef 完全失明 ⇒ 「PM001 仍 0」不是契约未漂移的证据）。 ⚠ 另：失败矩阵块 + 段内码 + 散文 **必须同批**（裁定 90 四态实测）。\n【裁定 127 解锁】公共头已冻结（ABI 2582 条）⇒ **可开工**。⚠ 判据来源：裁定 120 裁定③（`cond₁` 闸门 = **下界闸门**，估计值 > 1e6 ⇒ `XF_LINALG_ILL_COND`；精度保证归**逐对广义残差**）· 裁定 120 裁定②（失败码表）· 裁定 126（层内接缝已就位：`XfCsr_LdltApplyRaw` / `XfCsr_LdltCheckPositive`）。⚠ **桩与实现必须同批切换**：`src/Linalg/EigenGeneral/Stub.cpp`（5 个入口）在实现落地时**同批摘除**。\n⚠ **路权提醒（裁定 128 登记的过程缺陷）**：在飞组员**动了路权外的文件** `src/Solver/SolverInternal.h`（族私有状态槽落位）—— 该文件**不在任何在途项的 `owns` 里** ⇒ 既是路权外写入、又是**两名组员同写一文件**（改动交错的风险）⇒ ⇒ **只许写你独占的那两个文件**，其余一律**先报我** ⇒ 交付时请**列出**你改过的每一个文件（含路权外的）并说明改了什么。⚠ 该文件的盒式头目前**缺「线程」字段** ⇒ `plancheck` P004 判红 ⇒ 集成时由我修（不抢写）。\n【裁定 129：实现交稿 · **暂不接线**】组员交 274 行实现 + asserts=119 failed=0 ⇒ **组员列的 8 处出入/冲突由我逐条裁定**（C1 冻结头 ctx 语义订正 ⇒ `CoupledFault.h` **rev2**；C2/L1/L2 判为集成项；C3 因族槽迁移而消解 ⇒ 矩阵块不动；C4 类别缺失改判 `XF_INVALID_DATA`；C5/C6 采信；C7 上限 64 写入契约；C8 目录保留 `src/Solver/Coupled/`）⇒ **两条真缺陷**（挂载点被族状态表占用 ⇒ **整族不可用**；状态块不释放 ⇒ **泄漏**）⇒ ⇒ **暂不接线**（`src/Solver/SolverInternal.h` 正被在飞组员改 ⇒ 串行）⇒ 等 `SOLVER-FAMILY-SLOT-MIGRATION`（负责人执行）。\n【裁定 131 接线完成】实现经**族槽迁移**后已接线（`Solver/Coupled/CoupledFault.cpp`）⇒ 单测 **asserts=133 failed=0** ⇒ 失败矩阵块的码集合不变 ⇒ ⚠ 「白名单外码原样透传」「别名禁令结构上成立（父层栈上另备 scratch）」「半更新不回滚」三条语义**保持**。",
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— notes 里的**事实前提**（「被 `docs/ABI/XF_0.1.0-typedef-prose.txt` 以 P 行（契约级）冻结」）⇒ 该 P 行在 0.2.0 仍在（`:89` 逐字相同）⇒ 事实对 0.2.0 仍成立 ⇒ 改指（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
        "notes": "裁定 79 的实施批次。⚠ D0 推论：回调侧最终**既无码也无 verdict 出参位** ⇒ 新契约必须给回调一个**失败表达位**；且 D7 ⇒ 未知码判为内核失败（不猜）。 ⚠ **裁定 90 追加的强制前置**：回调 typedef 的 `@return` 被 `docs/ABI/XF_0.2.0-typedef-prose.txt` 以 **P 行（契约级）**冻结 ⇒ 抽 `XF_MATH_NO_CONVERGE`（裁定 79 D0）会触发 **TP002 判红** ⇒ **必须同批 `--accept` 重基线该基线**（而 `prose_matrix_check` 对回调 typedef 完全失明 ⇒ 「PM001 仍 0」不是契约未漂移的证据）。 ⚠ 另：失败矩阵块 + 段内码 + 散文 **必须同批**（裁定 90 四态实测）。\n【裁定 127 解锁】公共头已冻结（ABI 2582 条）⇒ **可开工**。⚠ 判据来源：裁定 120 裁定③（`cond₁` 闸门 = **下界闸门**，估计值 > 1e6 ⇒ `XF_LINALG_ILL_COND`；精度保证归**逐对广义残差**）· 裁定 120 裁定②（失败码表）· 裁定 126（层内接缝已就位：`XfCsr_LdltApplyRaw` / `XfCsr_LdltCheckPositive`）。⚠ **桩与实现必须同批切换**：`src/Linalg/EigenGeneral/Stub.cpp`（5 个入口）在实现落地时**同批摘除**。\n⚠ **路权提醒（裁定 128 登记的过程缺陷）**：在飞组员**动了路权外的文件** `src/Solver/SolverInternal.h`（族私有状态槽落位）—— 该文件**不在任何在途项的 `owns` 里** ⇒ 既是路权外写入、又是**两名组员同写一文件**（改动交错的风险）⇒ ⇒ **只许写你独占的那两个文件**，其余一律**先报我** ⇒ 交付时请**列出**你改过的每一个文件（含路权外的）并说明改了什么。⚠ 该文件的盒式头目前**缺「线程」字段** ⇒ `plancheck` P004 判红 ⇒ 集成时由我修（不抢写）。\n【裁定 129：实现交稿 · **暂不接线**】组员交 274 行实现 + asserts=119 failed=0 ⇒ **组员列的 8 处出入/冲突由我逐条裁定**（C1 冻结头 ctx 语义订正 ⇒ `CoupledFault.h` **rev2**；C2/L1/L2 判为集成项；C3 因族槽迁移而消解 ⇒ 矩阵块不动；C4 类别缺失改判 `XF_INVALID_DATA`；C5/C6 采信；C7 上限 64 写入契约；C8 目录保留 `src/Solver/Coupled/`）⇒ **两条真缺陷**（挂载点被族状态表占用 ⇒ **整族不可用**；状态块不释放 ⇒ **泄漏**）⇒ ⇒ **暂不接线**（`src/Solver/SolverInternal.h` 正被在飞组员改 ⇒ 串行）⇒ 等 `SOLVER-FAMILY-SLOT-MIGRATION`（负责人执行）。\n【裁定 131 接线完成】实现经**族槽迁移**后已接线（`Solver/Coupled/CoupledFault.cpp`）⇒ 单测 **asserts=133 failed=0** ⇒ 失败矩阵块的码集合不变 ⇒ ⚠ 「白名单外码原样透传」「别名禁令结构上成立（父层栈上另备 scratch）」「半更新不回滚」三条语义**保持**。",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-10 · `docs/BACKLOG/queue.json:3712`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-family-name.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-family-name.txt",
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— readScope/owns 的**待读文件路径** ⇒ 执行者按它去读必然读不到 ⇒ 改指现行基线（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-family-name.txt:1` = `# XF 族名引用口径门禁基线（G-FAMILY-NAME）· 版本 0.2.0`（23 行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-family-name.txt",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-11 · `docs/BACKLOG/queue.json:3768`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-handle-outdepth.txt`

- **原文（逐字）**：
  ```
          "docs/ABI/XF_0.1.0-handle-outdepth.txt"
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— `owns` 里的**待写文件路径**（`GATE-HANDLE-OUTDEPTH` 条目）⇒ 执行者按它去写/读必然落空 ⇒ 改指现行基线（等长）。⚠ **负责人已裁「必改」**：裁定 190 ⑥（`D-10-dense-rulings.md:3859`）「`queue.json:3768` 是**自始误引**（W=False ⇒ 必改）」。⚠ **该行被 2 处逐字引用**（`D-10:3859` · `abi_enum_comment_stale_refs.md:527`）⇒ 改后产生 2 处失配 ⇒ 属裁定 190 ⑦ 的「订正留下的考古线索」⇒ **已在 §9.4 登记**；引用块本身不改（裁定 199 ③②）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-handle-outdepth.txt:1` = `# XF 整数句柄族出参深度门禁基线（GATE-HANDLE-OUTDEPTH）· 版本 0.2.0`（110 行）

- **等长替换文本（完整新行）**：
  ```
          "docs/ABI/XF_0.2.0-handle-outdepth.txt"
  ```

- **该行是否被行号引用**：**是** · `docs/DEFECTS/D-10-dense-rulings.md:3859`；`docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:527`


### B-12 · `docs/BACKLOG/queue.json:5860`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-`

- **原文（逐字）**：
  ```
        "title": "订正（**最高优先 · 读者直接扑空**）：全仓 **171 处**头文件行号引用指向**不存在**的位置 —— 旧 ABI 基线路径 `docs/ABI/XF_0.1.0-*.txt`（**27** 处 · 已被 0.2.0 取代）+ **行号越界 29** + `Stub.cpp` **同名路径歧义 33** + **裸形不可解析 82** ⇒ ⇒ 读者按引用去查 ⇒ **什么也找不到** ⇒ ⇒ **零信息**",
  ```

- **处置**：**N 不改** —— **登记条目**（`DOC-LINE-REF-OOB` 的 title）本身即历史陈述，且已自带「已被 0.2.0 取代」⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：（无同族现行基线）

- **等长替换文本（完整新行）**：
  ```
        "title": "订正（**最高优先 · 读者直接扑空**）：全仓 **171 处**头文件行号引用指向**不存在**的位置 —— 旧 ABI 基线路径 `docs/ABI/XF_0.1.0-*.txt`（**27** 处 · 已被 0.2.0 取代）+ **行号越界 29** + `Stub.cpp` **同名路径歧义 33** + **裸形不可解析 82** ⇒ ⇒ 读者按引用去查 ⇒ **什么也找不到** ⇒ ⇒ **零信息**",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-13 · `docs/BACKLOG/queue.json:6025`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-`

- **原文（逐字）**：
  ```
        "title": "订正：`docs/ABI/XF_0.1.0-*` 的 **B 类扑空引用 56 处**（D 轴未命中 ⇒ 读者按它去查必然扑空 ⇒ 该改）⇒ 逐处改指现行基线；⚠ **A 类 57 处不许改**（D 轴命中 = 对过去的忠实记录）",
  ```

- **处置**：**N 不改** —— **本单自身的队列条目 title**（任务定义）⇒ 改它=改任务定义 ⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：（无同族现行基线）

- **等长替换文本（完整新行）**：
  ```
        "title": "订正：`docs/ABI/XF_0.1.0-*` 的 **B 类扑空引用 56 处**（D 轴未命中 ⇒ 读者按它去查必然扑空 ⇒ 该改）⇒ 逐处改指现行基线；⚠ **A 类 57 处不许改**（D 轴命中 = 对过去的忠实记录）",
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-14 · `docs/DEFECTS/D-04-linalg-eigen-precond-rulings.md:143`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  内部符号进公共头会进 ABI 快照（`docs/ABI/XF_0.1.0-abi.txt`），等于把 L2 的
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— 「内部符号进公共头会进 ABI 快照（`docs/ABI/XF_0.1.0-abi.txt`）」= **关联章节式**路径 ⇒ 改指（等长）；事实（内部符号进快照）对 0.2.0 仍成立

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  内部符号进公共头会进 ABI 快照（`docs/ABI/XF_0.2.0-abi.txt`），等于把 L2 的
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-15 · `docs/DEFECTS/D-05-l2-directsolve-contract-rulings.md:101`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（2466 条）**已入库打 tag** ⇒
  ```

- **处置**：**N 不改** —— **裁定台账原文**（「ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（2466 条）**已入库打 tag**」）⇒ 裁定 190 ③ 已裁「裁定原文不可改 ⇒ 方案甲（保留旧路径可解析性 + 给对照表）」⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（2466 条）**已入库打 tag** ⇒
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-16 · `docs/DEFECTS/D-10-dense-rulings.md:1351`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
       `docs/ABI/XF_0.1.0-abi.txt`（0.1.0 **尚未发布** ⇒ 同 minor 内重新基线是
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
       `docs/ABI/XF_0.1.0-abi.txt`（0.1.0 **尚未发布** ⇒ 同 minor 内重新基线是
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-17 · `docs/DEFECTS/D-10-dense-rulings.md:1392`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  `docs/ABI/XF_0.1.0-abi.txt`（重基线）；ADR-0016；裁定 163、裁定 164、裁定 166。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  `docs/ABI/XF_0.1.0-abi.txt`（重基线）；ADR-0016；裁定 163、裁定 164、裁定 166。
  ```

- **该行是否被行号引用**：**是** · `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv:408`；`docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv:409`；`docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv:410`


### B-18 · `docs/DEFECTS/D-10-dense-rulings.md:1412`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
       只重生成 `docs/ABI/XF_0.1.0-abi.txt`；0.1.0 未发布 ⇒ 同 minor 内重基线是
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
       只重生成 `docs/ABI/XF_0.1.0-abi.txt`；0.1.0 未发布 ⇒ 同 minor 内重基线是
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-19 · `docs/DEFECTS/D-10-dense-rulings.md:1443`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  `docs/ABI/XF_0.1.0-abi.txt`（2536 条）；`include/XF/XF.h:40-43`；
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  `docs/ABI/XF_0.1.0-abi.txt`（2536 条）；`include/XF/XF.h:40-43`；
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-20 · `docs/DEFECTS/D-10-dense-rulings.md:1674`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`include/XF/Solver/LayerCtx.h`（rev1）· `src/Solver/LayerCtx/LayerCtx.cpp` · `tests/Unit/Solver/TestLayerCtx.cpp` · `docs/DEFECTS/evidence/l8_ctx_impl.md` · `include/XF/Solver/Fault.h:56/58/85/99/112` · `src/Solver/Fault/Fault.cpp` · `include/XF/Core/Entity.h:110-114` · `tools/depscan.py:50/109-114` · `tools/abi.py`（`FIELD_RE`）· `docs/ABI/XF_0.1.0-abi.txt`（2541 条）· `txt/XF/02_分层架构与数据流.md §6.1`。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`include/XF/Solver/LayerCtx.h`（rev1）· `src/Solver/LayerCtx/LayerCtx.cpp` · `tests/Unit/Solver/TestLayerCtx.cpp` · `docs/DEFECTS/evidence/l8_ctx_impl.md` · `include/XF/Solver/Fault.h:56/58/85/99/112` · `src/Solver/Fault/Fault.cpp` · `include/XF/Core/Entity.h:110-114` · `tools/depscan.py:50/109-114` · `tools/abi.py`（`FIELD_RE`）· `docs/ABI/XF_0.1.0-abi.txt`（2541 条）· `txt/XF/02_分层架构与数据流.md §6.1`。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-21 · `docs/DEFECTS/D-10-dense-rulings.md:1830`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`tools/abi.py`（`FIELD_RE`）· `docs/ABI/XF_0.1.0-abi.txt`（2541 条）· `include/XF/Core/Handle.h` · `docs/DEFECTS/evidence/abi_voidptr_impact.md` · `tools/deadopts.py`（G10 的解析器**看得见**这些字段 ⇒ 两门禁盲点**不重叠**）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`tools/abi.py`（`FIELD_RE`）· `docs/ABI/XF_0.1.0-abi.txt`（2541 条）· `include/XF/Core/Handle.h` · `docs/DEFECTS/evidence/abi_voidptr_impact.md` · `tools/deadopts.py`（G10 的解析器**看得见**这些字段 ⇒ 两门禁盲点**不重叠**）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-22 · `docs/DEFECTS/D-10-dense-rulings.md:1900`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`（636 行）· `include/XF/Solver/{Fault.h, LayerCtx.h, Convergence.h, Analysis.h}` · 九族族头与 `Stub.cpp` · `src/Solver/Analysis/Analysis.cpp`（`RunStep` 接入点 · `ReportVerdict` 生产者 2 处）· `src/Solver/Fault/Fault.cpp` · `src/Solver/Convergence/{Convergence.cpp, Stub.cpp}`（`XfSolver_AskFault` 仍是桩）· `docs/ABI/XF_0.1.0-abi.txt`（7 个承载符号）· `include/XF/Solver/{Optimization.h, Spectral.h, Heat.h}`（分类依据）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`（636 行）· `include/XF/Solver/{Fault.h, LayerCtx.h, Convergence.h, Analysis.h}` · 九族族头与 `Stub.cpp` · `src/Solver/Analysis/Analysis.cpp`（`RunStep` 接入点 · `ReportVerdict` 生产者 2 处）· `src/Solver/Fault/Fault.cpp` · `src/Solver/Convergence/{Convergence.cpp, Stub.cpp}`（`XfSolver_AskFault` 仍是桩）· `docs/ABI/XF_0.1.0-abi.txt`（7 个承载符号）· `include/XF/Solver/{Optimization.h, Spectral.h, Heat.h}`（分类依据）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-23 · `docs/DEFECTS/D-10-dense-rulings.md:1926`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`

- **原文（逐字）**：
  ```
  - **报出来源**：`GATE-ABI-PTR-FIX` 组员交稿（`tools/abi_ptr.py` 728 行 · `docs/ABI/XF_0.1.0-abi-ptr.txt` 179 行 · `tests/Unit/Gate/TestAbiPtr.py` 396 行 · **主快照与 G5 工具零改动**）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）

- **等长替换文本（完整新行）**：
  ```
  - **报出来源**：`GATE-ABI-PTR-FIX` 组员交稿（`tools/abi_ptr.py` 728 行 · `docs/ABI/XF_0.1.0-abi-ptr.txt` 179 行 · `tests/Unit/Gate/TestAbiPtr.py` 396 行 · **主快照与 G5 工具零改动**）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-24 · `docs/DEFECTS/D-10-dense-rulings.md:1930`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
    - **主快照零重基线**（负责人核实 `git diff HEAD -- tools/abi.py docs/ABI/XF_0.1.0-abi.txt` 为空）⇒ `abi.py --check` 仍「快照一致（版本 0.1.0，**2541 条**）」⇒ **0.1.0 基线与其名字级契约语义完整保留、历史可比**（裁定 70 的核心目的达成）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
    - **主快照零重基线**（负责人核实 `git diff HEAD -- tools/abi.py docs/ABI/XF_0.1.0-abi.txt` 为空）⇒ `abi.py --check` 仍「快照一致（版本 0.1.0，**2541 条**）」⇒ **0.1.0 基线与其名字级契约语义完整保留、历史可比**（裁定 70 的核心目的达成）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-25 · `docs/DEFECTS/D-10-dense-rulings.md:1941`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`tools/abi_ptr.py` · `docs/ABI/XF_0.1.0-abi-ptr.txt`（140 条槽位）· `tests/Unit/Gate/TestAbiPtr.py`（反例自测）· `tools/abi.py`（G5，**零改动**）· `tools/deadopts.py`（G10 解析器对照）· `include/XF/Core/Handle.h` · `include/XF/Solver/LayerCtx.h`（挂载点声明原文）· `docs/DEFECTS/evidence/abi_voidptr_impact.md` · `tests/CMakeLists.txt`。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`tools/abi_ptr.py` · `docs/ABI/XF_0.1.0-abi-ptr.txt`（140 条槽位）· `tests/Unit/Gate/TestAbiPtr.py`（反例自测）· `tools/abi.py`（G5，**零改动**）· `tools/deadopts.py`（G10 解析器对照）· `include/XF/Core/Handle.h` · `include/XF/Solver/LayerCtx.h`（挂载点声明原文）· `docs/DEFECTS/evidence/abi_voidptr_impact.md` · `tests/CMakeLists.txt`。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-26 · `docs/DEFECTS/D-10-dense-rulings.md:2134`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
  - **报出来源**：`GATE-TYPEDEF-PROSE` 组员交稿（`tools/typedef_prose.py` + `tests/Unit/Gate/TestTypedefProse.py` + `docs/ABI/XF_0.1.0-typedef-prose.txt` · **零改动既有文件**）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
  - **报出来源**：`GATE-TYPEDEF-PROSE` 组员交稿（`tools/typedef_prose.py` + `tests/Unit/Gate/TestTypedefProse.py` + `docs/ABI/XF_0.1.0-typedef-prose.txt` · **零改动既有文件**）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-27 · `docs/DEFECTS/D-10-dense-rulings.md:2135`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - **验收（负责人独立复跑）**：`--check` ⇒ **exit 0**（零假红）；`--strict` ⇒ **exit 0**；`--report` ⇒ **函数指针 typedef 55 个 / 有 `@return`·`@retval` 承诺 39 个 / 对账承诺码 72 个**；自测 ⇒ **asserts=45 failed=0**；基线 **95 行**；`docs/ABI/XF_0.1.0-abi.txt` 与 `-abi-ptr.txt` 的 md5 **未变**（既有快照零改动）⇒ 与 G5 / G5-ptr **互补**，零回归。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - **验收（负责人独立复跑）**：`--check` ⇒ **exit 0**（零假红）；`--strict` ⇒ **exit 0**；`--report` ⇒ **函数指针 typedef 55 个 / 有 `@return`·`@retval` 承诺 39 个 / 对账承诺码 72 个**；自测 ⇒ **asserts=45 failed=0**；基线 **95 行**；`docs/ABI/XF_0.1.0-abi.txt` 与 `-abi-ptr.txt` 的 md5 **未变**（既有快照零改动）⇒ 与 G5 / G5-ptr **互补**，零回归。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-28 · `docs/DEFECTS/D-10-dense-rulings.md:2149`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`tools/typedef_prose.py` · `tests/Unit/Gate/TestTypedefProse.py` · `docs/ABI/XF_0.1.0-typedef-prose.txt`（95 行）· `tools/prose_matrix_check.py`（G15 · `DECL_RE` / `ENTRY_RE`）· `tools/abi.py`（G5）· `tools/abi_ptr.py`（两级档位范式先例）· `include/XF/Core/Status.h`（登记表 **60 码**）· `include/XF/Solver/Coupled.h`（`XfBlockSolveFn`）· `docs/DEFECTS/evidence/callback_fault_outlet.md` · `tests/CMakeLists.txt`。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`tools/typedef_prose.py` · `tests/Unit/Gate/TestTypedefProse.py` · `docs/ABI/XF_0.1.0-typedef-prose.txt`（95 行）· `tools/prose_matrix_check.py`（G15 · `DECL_RE` / `ENTRY_RE`）· `tools/abi.py`（G5）· `tools/abi_ptr.py`（两级档位范式先例）· `include/XF/Core/Status.h`（登记表 **60 码**）· `include/XF/Solver/Coupled.h`（`XfBlockSolveFn`）· `docs/DEFECTS/evidence/callback_fault_outlet.md` · `tests/CMakeLists.txt`。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-29 · `docs/DEFECTS/D-10-dense-rulings.md:2279`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
  - **⚠⚠ 组员最锋利的一条（必须写进裁定 —— 它反过来印证了裁定 83 的新门禁）**：回调 typedef 的 `@return` 已被 `docs/ABI/XF_0.1.0-typedef-prose.txt` 以 **P 行（契约级）**冻结 ⇒ ⇒ **裁定 79 D0 的「抽掉 `XF_MATH_NO_CONVERGE`」会触发 `typedef_prose` 的 TP002 判红** ⇒ 须**同批 `--accept` 重基线**；而 `prose_matrix_check` 对回调 typedef **完全失明** ⇒ ⇒ **「PM001 仍 0」不能当作「回调契约没漂移」的证据** ⇒ **只有新门禁看得见** ⇒ **这是裁定 83 新立 `GATE-TYPEDEF-PROSE` 的必要性的正面实证**（盲区是真实的、且恰好落在「撤 6 处承诺」这条关键路径上）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
  - **⚠⚠ 组员最锋利的一条（必须写进裁定 —— 它反过来印证了裁定 83 的新门禁）**：回调 typedef 的 `@return` 已被 `docs/ABI/XF_0.1.0-typedef-prose.txt` 以 **P 行（契约级）**冻结 ⇒ ⇒ **裁定 79 D0 的「抽掉 `XF_MATH_NO_CONVERGE`」会触发 `typedef_prose` 的 TP002 判红** ⇒ 须**同批 `--accept` 重基线**；而 `prose_matrix_check` 对回调 typedef **完全失明** ⇒ ⇒ **「PM001 仍 0」不能当作「回调契约没漂移」的证据** ⇒ **只有新门禁看得见** ⇒ **这是裁定 83 新立 `GATE-TYPEDEF-PROSE` 的必要性的正面实证**（盲区是真实的、且恰好落在「撤 6 处承诺」这条关键路径上）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-30 · `docs/DEFECTS/D-10-dense-rulings.md:2280`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
    ⇒ ⇒ **强制前置**：`COUPLED-CALLBACK-NEWCTX`（裁定 79 走乙的实现批次）**必须同批重基线** `docs/ABI/XF_0.1.0-typedef-prose.txt` ⇒ 记入该项的验收前置。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
    ⇒ ⇒ **强制前置**：`COUPLED-CALLBACK-NEWCTX`（裁定 79 走乙的实现批次）**必须同批重基线** `docs/ABI/XF_0.1.0-typedef-prose.txt` ⇒ 记入该项的验收前置。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-31 · `docs/DEFECTS/D-10-dense-rulings.md:2283`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-typedef-prose.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`docs/DEFECTS/evidence/coupled_partial_field.md`（461 行）· `include/XF/Solver/Coupled.h`（`XfBlockSolveFn`）· `include/XF/Material/MaterialModel.h`（`XfMatlRollbackFn` 的回滚先例）· `include/XF/Solver/Fault.h`（步级槽）· `include/XF/Solver/LayerCtx.h` · `docs/ABI/XF_0.1.0-typedef-prose.txt`（P 行契约级冻结）· `tools/{prose_matrix_check,matrix_geom,failmatrix,typedef_prose}.py` · `docs/DEFECTS/D-10-dense-rulings.md` 裁定 78（D5/D8）· 裁定 79（D3）· 裁定 83 · 裁定 86（D5）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-typedef-prose.txt:89` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK`（91 行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`docs/DEFECTS/evidence/coupled_partial_field.md`（461 行）· `include/XF/Solver/Coupled.h`（`XfBlockSolveFn`）· `include/XF/Material/MaterialModel.h`（`XfMatlRollbackFn` 的回滚先例）· `include/XF/Solver/Fault.h`（步级槽）· `include/XF/Solver/LayerCtx.h` · `docs/ABI/XF_0.1.0-typedef-prose.txt`（P 行契约级冻结）· `tools/{prose_matrix_check,matrix_geom,failmatrix,typedef_prose}.py` · `docs/DEFECTS/D-10-dense-rulings.md` 裁定 78（D5/D8）· 裁定 79（D3）· 裁定 83 · 裁定 86（D5）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-32 · `docs/DEFECTS/D-10-dense-rulings.md:2306`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`docs/DEFECTS/evidence/analysis_handle_contract.md`（523 行）· `include/XF/Solver/Analysis.h`（冻结头）· `include/XF/Core/Handle.h`（`XfHandle` = 22 个族的基类）· `include/XF/Core/{Mem,Thread}.h`（真指针族）· `src/Linalg/Solve/Solve.cpp`（槽位地址惯例的「实测崩」记注）· `tools/abi.py`（`SIG_RE` / `FIELD_RE`）· `tools/abi_ptr.py` · `docs/ABI/XF_0.1.0-abi.txt`（2541 条）· `docs/DEFECTS/D-10-dense-rulings.md` 裁定 68 / 裁定 75。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`docs/DEFECTS/evidence/analysis_handle_contract.md`（523 行）· `include/XF/Solver/Analysis.h`（冻结头）· `include/XF/Core/Handle.h`（`XfHandle` = 22 个族的基类）· `include/XF/Core/{Mem,Thread}.h`（真指针族）· `src/Linalg/Solve/Solve.cpp`（槽位地址惯例的「实测崩」记注）· `tools/abi.py`（`SIG_RE` / `FIELD_RE`）· `tools/abi_ptr.py` · `docs/ABI/XF_0.1.0-abi.txt`（2541 条）· `docs/DEFECTS/D-10-dense-rulings.md` 裁定 68 / 裁定 75。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-33 · `docs/DEFECTS/D-10-dense-rulings.md:2313`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-family-name.txt`

- **原文（逐字）**：
  ```
  - **报出来源**：`GATE-FAMILY-NAME` 组员交稿（`docs/DEFECTS/evidence/family_name_list.md` 836 行 · `tools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `docs/ABI/XF_0.1.0-family-name.txt`（含 9 条消歧登记）· **零改动既有文件**）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-family-name.txt:1` = `# XF 族名引用口径门禁基线（G-FAMILY-NAME）· 版本 0.2.0`（23 行）

- **等长替换文本（完整新行）**：
  ```
  - **报出来源**：`GATE-FAMILY-NAME` 组员交稿（`docs/DEFECTS/evidence/family_name_list.md` 836 行 · `tools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `docs/ABI/XF_0.1.0-family-name.txt`（含 9 条消歧登记）· **零改动既有文件**）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-34 · `docs/DEFECTS/D-10-dense-rulings.md:2326`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-family-name.txt`

- **原文（逐字）**：
  ```
  **关联章节**：`tools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `docs/DEFECTS/evidence/family_name_list.md`（836 行）· `docs/ABI/XF_0.1.0-family-name.txt`（含 9 条 R 行登记）· `tools/prose_matrix_check.py`（G15 · **不得**并入）· `tools/failmatrix.py`（`ALIASES` 范式 · `resolve_code` 的后缀匹配）· `include/XF/**`（63 头）· `tests/CMakeLists.txt` · `docs/DEFECTS/D-10-dense-rulings.md` 裁定 87。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-family-name.txt:1` = `# XF 族名引用口径门禁基线（G-FAMILY-NAME）· 版本 0.2.0`（23 行）

- **等长替换文本（完整新行）**：
  ```
  **关联章节**：`tools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `docs/DEFECTS/evidence/family_name_list.md`（836 行）· `docs/ABI/XF_0.1.0-family-name.txt`（含 9 条 R 行登记）· `tools/prose_matrix_check.py`（G15 · **不得**并入）· `tools/failmatrix.py`（`ALIASES` 范式 · `resolve_code` 的后缀匹配）· `include/XF/**`（63 头）· `tests/CMakeLists.txt` · `docs/DEFECTS/D-10-dense-rulings.md` 裁定 87。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-35 · `docs/DEFECTS/D-10-dense-rulings.md:3841`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-`

- **原文（逐字）**：
  ```
  - **✅ 裁定 ②（**四类**扑空，各有正解）**：**A1** 文件不存在（**27** 处 · 旧 `docs/ABI/XF_0.1.0-*` 基线已被 `0.2.0` 取代 ⇒ ⇒ 改指 `0.2.0` 的**真行号**）· **A2** 行号越界（该行在自述基准 commit 处就**越界** ⇒ **W=False** ⇒ 必改）· **A3** 同名路径歧义（`Stub.cpp` 候选 **37** 个 ⇒ ⇒ 补全为**完整路径**）· **A4** 裸形不可解析（量具把**上下文**解析成目标 ⇒ ⇒ 补全为**可解析路径**）⇒ ⇒ 订正目标一律指向 **rev3 起已是真实现**的入口（`Convergence.cpp` / `Fatigue.cpp` / `Fluid.cpp` / `Analysis.cpp` / `Spectral.cpp`）或**载体下沉**后的新头（`Solver/CycleSpectrum.h`），并保留「**rev3 起真实现**」的时点注记（**不篡改决策链**）⇒ ⇒ ⇒ 运行产物路径（`run_output.txt`）**不入仓** ⇒ ⇒ **删除该路径**并保留「事实为不入仓」的断言（**不是**编一个路径填上去）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：（无同族现行基线）

- **等长替换文本（完整新行）**：
  ```
  - **✅ 裁定 ②（**四类**扑空，各有正解）**：**A1** 文件不存在（**27** 处 · 旧 `docs/ABI/XF_0.1.0-*` 基线已被 `0.2.0` 取代 ⇒ ⇒ 改指 `0.2.0` 的**真行号**）· **A2** 行号越界（该行在自述基准 commit 处就**越界** ⇒ **W=False** ⇒ 必改）· **A3** 同名路径歧义（`Stub.cpp` 候选 **37** 个 ⇒ ⇒ 补全为**完整路径**）· **A4** 裸形不可解析（量具把**上下文**解析成目标 ⇒ ⇒ 补全为**可解析路径**）⇒ ⇒ 订正目标一律指向 **rev3 起已是真实现**的入口（`Convergence.cpp` / `Fatigue.cpp` / `Fluid.cpp` / `Analysis.cpp` / `Spectral.cpp`）或**载体下沉**后的新头（`Solver/CycleSpectrum.h`），并保留「**rev3 起真实现**」的时点注记（**不篡改决策链**）⇒ ⇒ ⇒ 运行产物路径（`run_output.txt`）**不入仓** ⇒ ⇒ **删除该路径**并保留「事实为不入仓」的断言（**不是**编一个路径填上去）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-36 · `docs/DEFECTS/D-10-dense-rulings.md:3846`

- **被引（逐字）**：`docs/ABI/XF_0.1.0`

- **原文（逐字）**：
  ```
  - **⚠ 登记（残留旧基线路径引用 —— ⚠ **我原记的「92 处·多数历史」已被复核推翻，已订正**）**：我原写「残留 **92 处**、**多数**属历史引用」⇒ ⇒ **复核实测推翻了后半句** ⇒ ⇒ 口径澄清：我原记的 **92** 是 `XF_0.1.0-` **前缀**口径；复核用的是 `docs/ABI/XF_0.1.0` **全路径**口径 ⇒ 实测 **113 行 / 116 个 path-token / 26 份宿主文档** ⇒ ⇒ ⇒ ⇒ **两个数各自成立、口径不同 ⇒ 不得混用、也不硬凑成一个数** ⇒ ⇒ ⇒ ⇒ 逐处分类（钉 commit `cc24ef3`）⇒ **A 历史引用（D 轴命中 ⇒ 不许改）= 57 处 / 12 份文档** · **B 扑空引用（D 轴未命中 ⇒ 该改）= 56 处 / 14 份文档** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **不是「多数历史」而是「约各半」** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **两类都要处理**：A 类**不许改**（改了就是篡改决策链）· B 类**该改**（读者按它去查必然扑空）⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **登记 `DOC-LINE-REF-DAXIS-RECHECK`**（**已交稿** ⇒ 结论见**裁定 190**）⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **并登记 `DOC-LINE-REF-0.1.0-BATCH`**（B 类 **56 处** 的订正批次 · **未派**）。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：（无同族现行基线）

- **等长替换文本（完整新行）**：
  ```
  - **⚠ 登记（残留旧基线路径引用 —— ⚠ **我原记的「92 处·多数历史」已被复核推翻，已订正**）**：我原写「残留 **92 处**、**多数**属历史引用」⇒ ⇒ **复核实测推翻了后半句** ⇒ ⇒ 口径澄清：我原记的 **92** 是 `XF_0.1.0-` **前缀**口径；复核用的是 `docs/ABI/XF_0.1.0` **全路径**口径 ⇒ 实测 **113 行 / 116 个 path-token / 26 份宿主文档** ⇒ ⇒ ⇒ ⇒ **两个数各自成立、口径不同 ⇒ 不得混用、也不硬凑成一个数** ⇒ ⇒ ⇒ ⇒ 逐处分类（钉 commit `cc24ef3`）⇒ **A 历史引用（D 轴命中 ⇒ 不许改）= 57 处 / 12 份文档** · **B 扑空引用（D 轴未命中 ⇒ 该改）= 56 处 / 14 份文档** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **不是「多数历史」而是「约各半」** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **两类都要处理**：A 类**不许改**（改了就是篡改决策链）· B 类**该改**（读者按它去查必然扑空）⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **登记 `DOC-LINE-REF-DAXIS-RECHECK`**（**已交稿** ⇒ 结论见**裁定 190**）⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **并登记 `DOC-LINE-REF-0.1.0-BATCH`**（B 类 **56 处** 的订正批次 · **未派**）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-37 · `docs/DEFECTS/D-10-dense-rulings.md:3862`

- **被引（逐字）**：`docs/ABI/XF_0.1.0`

- **原文（逐字）**：
  ```
  - **⚠ 登记（**量具事故两则** —— 我自己的）**：① **「92 处」口径不准** ⇒ 复核实测是 **113 行 / 116 token / 26 份文档**（`docs/ABI/XF_0.1.0` **全路径**口径）⇒ ⇒ 我原记的 **92** 是 `XF_0.1.0-` **前缀**口径 ⇒ ⇒ **两个数各自成立、口径不同 ⇒ 不得混用、也不硬凑成一个数** ⇒ ⇒ ⇒ **裁定 189 的该段已按实测改写**；② 回退脚本首版有 **2 处**替换**未命中**（我从组员报告里抄文本时把**反引号**抄成「」、把**全角括号**抄成半角）⇒ ⇒ 脚本的保护机制（**命中且唯一才动手，未命中即整体中止**）拦住了「末尾追加」⇒ ⇒ ⇒ **避免了半途状态** ⇒ ⇒ ⇒ 修正后 **7/7 命中** ✓ ⇒ ⇒ ⇒ **「量具报错先怀疑量具」「从别人报告里复制的文本必须逐字验证」** 双双兑现。
  ```

- **处置**：**N 不改** —— **裁定原文**（决策链本体）⇒ 裁定 190 ③「D-10 台账的裁定原文不可改 ⇒ 改了就是改写决策链」⇒ 方案甲：不逐处改指，改由**对照表**承载

- **现行基线对应位置（0.2.0 侧）**：（无同族现行基线）

- **等长替换文本（完整新行）**：
  ```
  - **⚠ 登记（**量具事故两则** —— 我自己的）**：① **「92 处」口径不准** ⇒ 复核实测是 **113 行 / 116 token / 26 份文档**（`docs/ABI/XF_0.1.0` **全路径**口径）⇒ ⇒ 我原记的 **92** 是 `XF_0.1.0-` **前缀**口径 ⇒ ⇒ **两个数各自成立、口径不同 ⇒ 不得混用、也不硬凑成一个数** ⇒ ⇒ ⇒ **裁定 189 的该段已按实测改写**；② 回退脚本首版有 **2 处**替换**未命中**（我从组员报告里抄文本时把**反引号**抄成「」、把**全角括号**抄成半角）⇒ ⇒ 脚本的保护机制（**命中且唯一才动手，未命中即整体中止**）拦住了「末尾追加」⇒ ⇒ ⇒ **避免了半途状态** ⇒ ⇒ ⇒ 修正后 **7/7 命中** ✓ ⇒ ⇒ ⇒ **「量具报错先怀疑量具」「从别人报告里复制的文本必须逐字验证」** 双双兑现。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-38 · `docs/DEFECTS/adr_draft_d04_d06.md:44`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
     ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（**2466 条**，已入库打 tag）**已经存在**
  ```

- **处置**：**N 不改** —— **ADR 草案 = 决策链**（裁定 181 ⑤「ADR 是决策链 ⇒ 改它 = 改写决策链」· 裁定 190 ③ 同源）⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
     ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（**2466 条**，已入库打 tag）**已经存在**
  ```

- **该行是否被行号引用**：**是** · `docs/DEFECTS/evidence/hdr_line_ref_audit.md:1268`


### B-39 · `docs/DEFECTS/adr_draft_d04_d06.md:126`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - ABI：`docs/ABI/XF_0.1.0-abi.txt` **只增不改**；`Precond.h` 的 vtable 追加末尾槽
  ```

- **处置**：**N 不改** —— **ADR 草案 = 决策链**（裁定 181 ⑤「ADR 是决策链 ⇒ 改它 = 改写决策链」· 裁定 190 ③ 同源）⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - ABI：`docs/ABI/XF_0.1.0-abi.txt` **只增不改**；`Precond.h` 的 vtable 追加末尾槽
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-40 · `docs/DEFECTS/evidence/amg_ratio_sweep.md:473`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`

- **原文（逐字）**：
  ```
  **工作树中另有他人在途改动**（`src/Solver/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestAnalysis.cpp`、`docs/ABI/XF_0.1.0-abi-ptr.txt`、`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`、`tools/abi_ptr.py`）—— **不属本轮**，本轮未触碰。
  ```

- **处置**：**N 不改** —— 「工作树中另有他人在途改动（… `docs/ABI/XF_0.1.0-abi-ptr.txt` …）」= **工作树状态的逐字快照**（当时确有该未跟踪文件）⇒ 历史归档 ⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）

- **等长替换文本（完整新行）**：
  ```
  **工作树中另有他人在途改动**（`src/Solver/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestAnalysis.cpp`、`docs/ABI/XF_0.1.0-abi-ptr.txt`、`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`、`tools/abi_ptr.py`）—— **不属本轮**，本轮未触碰。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-41 · `docs/DEFECTS/evidence/analysis_handle_contract.md:317`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
    | 当前基线 | `docs/ABI/XF_0.1.0-abi.txt` = **2541 行** = 63 头注释行 + **FN 435** + **EN 478** + **FL 1178** |
  ```

- **处置**：**R2 改指 + 更新统计数字** —— 该行自称「**当前基线**」且是纯统计行 ⇒ 数字必须随基线更新（0.2.0：2688 行 / 69 头注释行 / FN 450 / EN 501 / FL 1262）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
    | 当前基线 | `docs/ABI/XF_0.2.0-abi.txt` = **2688 行** = 69 头注释行 + **FN 450** + **EN 501** + **FL 1262** |
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-42 · `docs/DEFECTS/evidence/analysis_handle_contract.md:410`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`

- **原文（逐字）**：
  ```
  | **G5-ptr** | `tools/abi_ptr.py` | 覆盖**结构体指针字段**的存在性/序号/指针类别（基线 `docs/ABI/XF_0.1.0-abi-ptr.txt` 179 行） | 工具头注自述「**不记**标量字段的类型/宽度」「**不记**回调 typedef 的签名」 |
  ```

- **处置**：**R2 改指 + 更新统计数字** —— 该行是「门禁基线」纯统计（abi-ptr 179 行）⇒ 改指 + 行数更新为 189

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）

- **等长替换文本（完整新行）**：
  ```
  | **G5-ptr** | `tools/abi_ptr.py` | 覆盖**结构体指针字段**的存在性/序号/指针类别（基线 `docs/ABI/XF_0.2.0-abi-ptr.txt` 189 行） | 工具头注自述「**不记**标量字段的类型/宽度」「**不记**回调 typedef 的签名」 |
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-43 · `docs/DEFECTS/evidence/analysis_handle_contract.md:478`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`、`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - **门禁基线**：`docs/ABI/XF_0.1.0-abi.txt`（2541 行，只读统计）· `docs/ABI/XF_0.1.0-abi-ptr.txt`（179 行）。
  ```

- **处置**：**R2 改指 + 更新统计数字** —— 该行是「**门禁基线**」纯统计行（2541 行 / 179 行）⇒ 改指 + 行数更新（2688 / 189）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi-ptr.txt:1` = `# XF 指针字段门禁基禁（G-ABI-PTR）· 版本 0.2.0`（189 行）；`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - **门禁基线**：`docs/ABI/XF_0.2.0-abi.txt`（2688 行，只读统计）· `docs/ABI/XF_0.2.0-abi-ptr.txt`（189 行）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-44 · `docs/DEFECTS/evidence/analysis_handle_contract.md:497`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-family-name.txt`

- **原文（逐字）**：
  ```
    ` M tests/Unit/Linalg/TestPrecondAmg.cpp` · `?? docs/ABI/XF_0.1.0-family-name.txt` ·
  ```

- **处置**：**N 不改** —— `git status` 的**逐字输出**（`?? docs/ABI/XF_0.1.0-family-name.txt`）⇒ 逐字内容引用（裁定 199 ③②：只许保留原文 + 旁注，且失配本身是考古线索）⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-family-name.txt:1` = `# XF 族名引用口径门禁基线（G-FAMILY-NAME）· 版本 0.2.0`（23 行）

- **等长替换文本（完整新行）**：
  ```
    ` M tests/Unit/Linalg/TestPrecondAmg.cpp` · `?? docs/ABI/XF_0.1.0-family-name.txt` ·
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-45 · `docs/DEFECTS/evidence/doc_crosscheck_report.md:235`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  | C-14 | ABI `2495 → 2521`、纯新增 26、0 删除 | `04:110`、`19:88`、ADR-0031:1486 | `docs/ABI/XF_0.1.0-abi.txt` 实测 **2521** 行 | ✅ |
  ```

- **处置**：**N 不改** —— **核对表的逐字实测读数**（`ABI 2495 → 2521` / 「实测 2521 行」）⇒ 对过去的一次实测记录 ⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  | C-14 | ABI `2495 → 2521`、纯新增 26、0 删除 | `04:110`、`19:88`、ADR-0031:1486 | `docs/ABI/XF_0.1.0-abi.txt` 实测 **2521** 行 | ✅ |
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-46 · `docs/DEFECTS/evidence/l2_directsolve_spec.md:262`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - `XfMat_Solve` 是**已冻结**签名（ABI 快照 `docs/ABI/XF_0.1.0-abi.txt` 已含该行）⇒ 改它 = **破坏性 ABI 变更** ❌；
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— **关联章节式**路径；该行断言「ABI 快照已含 `XfMat_Solve`/`XfMat_Factorize`」⇒ 对 0.2.0 仍成立 ⇒ 改指（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - `XfMat_Solve` 是**已冻结**签名（ABI 快照 `docs/ABI/XF_0.2.0-abi.txt` 已含该行）⇒ 改它 = **破坏性 ABI 变更** ❌；
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-47 · `docs/DEFECTS/evidence/l2_directsolve_spec.md:427`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - `docs/ABI/XF_0.1.0-abi.txt`（`XfMat_Solve`/`XfMat_Factorize` 已在快照内 ⇒ 改签名 = 破坏性变更）；
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— **关联章节式**路径；该行断言「ABI 快照已含 `XfMat_Solve`/`XfMat_Factorize`」⇒ 对 0.2.0 仍成立 ⇒ 改指（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - `docs/ABI/XF_0.2.0-abi.txt`（`XfMat_Solve`/`XfMat_Factorize` 已在快照内 ⇒ 改签名 = 破坏性变更）；
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-48 · `docs/DEFECTS/evidence/l8_ctx_source_design.md:23`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  > | R9 | `docs/ABI/XF_0.1.0-abi.txt` | 核实 ABI 基线的行数与**记法**（`FN`/`EN`/`FL`；`typedef` 记 0 行）—— 否则各方案的「新增 N 条」无法给准 | §1.5、§2 |
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— R9 表行「`docs/ABI/XF_0.1.0-abi.txt` | 核实 ABI 基线的行数与**记法**」= **关联章节式** ⇒ 改指（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  > | R9 | `docs/ABI/XF_0.2.0-abi.txt` | 核实 ABI 基线的行数与**记法**（`FN`/`EN`/`FL`；`typedef` 记 0 行）—— 否则各方案的「新增 N 条」无法给准 | §1.5、§2 |
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-49 · `docs/DEFECTS/evidence/l8_ctx_source_design.md:129`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - **ABI 快照记法**：`docs/ABI/XF_0.1.0-abi.txt` 共 **2536** 行（`wc -l`），其中 `FN` 行 **433** 条、`FL` 行 **1176** 条；**`typedef` 记 0 行**（实测 `grep -c typedef` = 0）⇒ **新增不透明句柄 typedef = ABI 中性**；新增公开结构体 = 每个字段 1 条 `FL`。
  ```

- **处置**：**R3 保留原值 + 就地旁注** —— 该行含**实测读数 + 结论**（「typedef 记 0 行 ⇒ 新增不透明句柄 typedef = ABI 中性」）⇒ 0.2.0 基线已含 1 条 typedef（`:2125` `FN typedef XfStatus (*XfCoupledBlockFn)(...)`）⇒ **改数字=改结论** ⇒ 保留原值 + 就地旁注现基线

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - **ABI 快照记法**（**0.1.0 快照** · 当时实测）：`docs/ABI/XF_0.1.0-abi.txt` 共 **2536** 行（`wc -l`），其中 `FN` 行 **433** 条、`FL` 行 **1176** 条；**`typedef` 记 0 行**（实测 `grep -c typedef` = 0）⇒ **新增不透明句柄 typedef = ABI 中性**；新增公开结构体 = 每个字段 1 条 `FL`。⚠ **该基线文件已不在仓内**（2026-10-20 起改名）⇒ 现行为 `docs/ABI/XF_0.2.0-abi.txt`（2688 行 / `FN` 450 / `FL` 1262 / `typedef` **1** 行· `:2125`）⇒ 「typedef 记 0 行」这条**已不适用于现行基线**（裁定 190 纪律：D 轴覆盖「结论数字」⇒ 此处保留原值 + 就地旁注，不改结论）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-50 · `docs/DEFECTS/evidence/l8_ctx_source_design.md:169`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
    - 版本号：**不提升**，保持 `0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 167③）⇒ **须重基线** `docs/ABI/XF_0.1.0-abi.txt`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为准）。
  ```

- **处置**：**R3 保留原值 + 就地旁注** —— 「**须重基线** `docs/ABI/XF_0.1.0-abi.txt`（2536 → 2554，**推断**）」= 历史计划文本（推断值）⇒ 保留原值 + 就地旁注现基线。⚠ 该行被 `ruling_renumber_occurrences.tsv:971` **逐字抄录** ⇒ 本处置是**行尾追加**（原文逐字保留在行首）⇒ 引用块仍指同一件事（前缀不变）⇒ 无语义断裂 ⇒ 已在 §9.4 登记

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
    - 版本号：**不提升**，保持 `0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 167③）⇒ **须重基线** `docs/ABI/XF_0.1.0-abi.txt`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为准）。⚠ **历史计划文本**：该基线已于 2026-10-20 改名为 `docs/ABI/XF_0.2.0-abi.txt`（现 2688 行）⇒ 原推断值保留不改（改它 = 改写当时的决策推理）。
  ```

- **该行是否被行号引用**：**是** · `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv:971`


### B-51 · `docs/DEFECTS/evidence/l8_ctx_source_design.md:544`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  | ABI 基线 | `docs/ABI/XF_0.1.0-abi.txt`（2536 行；`FN` 433 / `FL` 1176 / `typedef` 0） |
  ```

- **处置**：**R3 保留原值 + 就地旁注** —— 表行「ABI 基线」（2536 行 / FN 433 / FL 1176 / typedef 0）⇒ 含**结论前提**（typedef 记 0 行）⇒ 保留原值 + 就地旁注现基线

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  | ABI 基线 | `docs/ABI/XF_0.1.0-abi.txt`（2536 行；`FN` 433 / `FL` 1176 / `typedef` 0）· ⚠ **0.1.0 快照** · 该文件已不在仓内 ⇒ 现行为 `docs/ABI/XF_0.2.0-abi.txt`（2688 行；`FN` 450 / `FL` 1262 / `typedef` 1） |
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-52 · `docs/DEFECTS/evidence/l8_fault_writeback_scope.md:242`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
     ⇒ 实测：这 6 个符号**全部已在 ABI 基线内**（`docs/ABI/XF_0.1.0-abi.txt`：`XfFaultCtx_Init` / `ReportVerdict` / `AskFaultCtx` / `AskVerdict` 四行连续；`XfSolverCtx_Init` / `XfSolver_AskCtx` 两行连续）。
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— **关联章节式**路径；该行断言「6 个符号全部已在 ABI 基线内」⇒ 实测 0.2.0-abi.txt 命中数均 ≥1 ⇒ 事实对 0.2.0 仍成立 ⇒ 改指（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
     ⇒ 实测：这 6 个符号**全部已在 ABI 基线内**（`docs/ABI/XF_0.2.0-abi.txt`：`XfFaultCtx_Init` / `ReportVerdict` / `AskFaultCtx` / `AskVerdict` 四行连续；`XfSolverCtx_Init` / `XfSolver_AskCtx` 两行连续）。
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-53 · `docs/DEFECTS/evidence/l8_fault_writeback_scope.md:610`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  | `docs/ABI/XF_0.1.0-abi.txt` | 核实 6 个关键符号**是否已在 ABI 基线内**（零变化结论的依据） | grep |
  ```

- **处置**：**R1 改指（纯路径等长替换）** —— **关联章节式**路径；该行断言「6 个符号全部已在 ABI 基线内」⇒ 实测 0.2.0-abi.txt 命中数均 ≥1 ⇒ 事实对 0.2.0 仍成立 ⇒ 改指（等长）

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  | `docs/ABI/XF_0.2.0-abi.txt` | 核实 6 个关键符号**是否已在 ABI 基线内**（零变化结论的依据） | grep |
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-54 · `docs/DEFECTS/evidence/solver_fanout_compat_header.md:91`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-`

- **原文（逐字）**：
  ```
  **§4.3 A/B 分类与本单口径的重叠**（`abi_enum_comment_stale_refs.md` §4.3 是 `docs/ABI/XF_0.1.0-*` 路径族的分类，**不是** Solver 头路径族；**可复用的是它的 D 轴判据，不是它的名单**）：
  ```

- **处置**：**N 不改** —— 句中的 `docs/ABI/XF_0.1.0-*` 是**路径族通配**（讨论上游报告的分类对象）⇒ 不是读者会打开的指针 ⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：（无同族现行基线）

- **等长替换文本（完整新行）**：
  ```
  **§4.3 A/B 分类与本单口径的重叠**（`abi_enum_comment_stale_refs.md` §4.3 是 `docs/ABI/XF_0.1.0-*` 路径族的分类，**不是** Solver 头路径族；**可复用的是它的 D 轴判据，不是它的名单**）：
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-55 · `txt/XF/21_架构决策记录.md:1079`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  - 代价：① 触及 L0 公共头 ⇒ **ABI 快照变更**（`docs/ABI/XF_0.1.0-abi.txt`），
  ```

- **处置**：**N 不改** —— **ADR = 决策链**（裁定 181 ⑤ + 裁定 190 ③ 同源）⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  - 代价：① 触及 L0 公共头 ⇒ **ABI 快照变更**（`docs/ABI/XF_0.1.0-abi.txt`），
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-56 · `txt/XF/21_架构决策记录.md:1096`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  | ABI | `docs/ABI/XF_0.1.0-abi.txt` 2461 → **2466 条**，**只增不改**（既有条目逐字未动） |
  ```

- **处置**：**N 不改** —— **ADR = 决策链**（裁定 181 ⑤ + 裁定 190 ③ 同源）⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  | ABI | `docs/ABI/XF_0.1.0-abi.txt` 2461 → **2466 条**，**只增不改**（既有条目逐字未动） |
  ```

- **该行是否被行号引用**：**是** · `docs/DEFECTS/evidence/abi_number_consistency_audit.md:168`；`docs/DEFECTS/evidence/abi_number_consistency_audit.md:347`


### B-57 · `txt/XF/21_架构决策记录.md:1180`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  2. ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（已入库打 tag）**已经存在**
  ```

- **处置**：**N 不改** —— **ADR = 决策链**（裁定 181 ⑤ + 裁定 190 ③ 同源）⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  2. ABI 快照 `docs/ABI/XF_0.1.0-abi.txt`（已入库打 tag）**已经存在**
  ```

- **该行是否被行号引用**：否 · 无引用处


### B-58 · `txt/XF/22_接口先行与头文件冻结计划.md:175`

- **被引（逐字）**：`docs/ABI/XF_0.1.0-abi.txt`

- **原文（逐字）**：
  ```
  > ⇒ ⚠ **订正（2026-10-22，实测）**：原句指的 `docs/ABI/XF_0.1.0-abi.txt`
  ```

- **处置**：**N 不改** —— 该行**已自带订正旁注**（「⚠ **订正（2026-10-22，实测）**：原句指的 `docs/ABI/XF_0.1.0-abi.txt`」）⇒ 已指路 ⇒ 不改

- **现行基线对应位置（0.2.0 侧）**：`docs/ABI/XF_0.2.0-abi.txt:1` = `# include/XF/Comp/Registry.h`（2688 行 / FN 450 / EN 501 / FL 1262 / 69 头注释行）

- **等长替换文本（完整新行）**：
  ```
  > ⇒ ⚠ **订正（2026-10-22，实测）**：原句指的 `docs/ABI/XF_0.1.0-abi.txt`
  ```

- **该行是否被行号引用**：否 · 无引用处

## 6. A 类不动清单（**84 处 / 14 份宿主文档** ⇒ **这一批一处都不改**）

> **声明**：以下 **84 处**全部判为 **A 类（D=是 ∧ W=True）** ⇒ **对过去的忠实记录**（裁定 184 ②）
> ⇒ **本批一处都不改**。⚠ 唯一例外是 **A′ 类**（D=是 ∧ **W=False** ⇒ 自始误引），
> 见 §6.1 —— 它**不在本清单的「一处都不改」范围内**，已单独标注。

| # | 宿主文档 | 处数 | D 轴自述基准（逐字 · 文件:行 + 原句） | 该批**一处都不改**的理由 |
|---|---|---:|---|---|
| A-01 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 24 | `:6-7`「**基准 commit**：`cd0a2868…` ⇒ 本报告**全部行号均以该 commit 的工作树内容为准**」 | 24 处**全在「登记 / 建议订正」表里**（上游 §4.3 的分类清单本体）⇒ 逐字引用 + 登记条目 ⇒ 改它=改写普查结论 |
| A-02 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 19 | `:5`「**基准 commit**：`4b90171…` ⇒ **全仓行号读数一律取自该 commit 的 blob**」 | 同上（上游普查报告本体）；另 `:221` / `:407-412` / `:425` 是 **A1 类「目标文件不存在」的登记表** |
| A-03 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 7 | `:9`「⇒ **本报告的行号以 §10.3 自证脚本运行时刻为准**（他人再改稿后会漂移，详见 §10.5）」 | D=是 ∧ W=True（自述基准 `b88f1da` 早于改名点 ⇒ 0.1.0 基线当时**存在**） |
| A-04 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 6 | `:5`「**普查基准提交**：`HEAD = 3505de8`」 | 普查结果表 + 建议订正表 ⇒ 逐字/登记 ⇒ 不改 |
| A-05 | `docs/DEFECTS/evidence/family_name_list.md` | 5 | `:9`「**取证基线**：…（**本清单的数字绑定该状态**）」 | ⚠ **例外见 §6.1**（其中 5 处 W=False） |
| A-06 | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` | 5 | `:1`「# D-10 裁定重编号 · 逐处清单（1440 处）· **基准 commit 80a9d34**」 | TSV 的「原文」列**逐字抄录** D-10 / `convergence_rule_gaps.md` / `l8_ctx_source_design.md` 的原文 ⇒ 逐字引用（裁定 199 ③②）⇒ 不改 |
| A-07 | `docs/DEFECTS/evidence/abi_voidptr_impact.md` | 4 | `:91`「行号 = 2026-10-20 **当前工作树行号**，仅供定位；事实以符号名为准」 | `:74` / `:158` / `:312` / `:313` / `:315` 中 4 处是**工具输出转录**（`wc -l` 会话）⇒ 逐字引用 ⇒ 不改 |
| A-08 | `docs/DEFECTS/evidence/solver_fault_outlet.md` | 4 | `:4`「⇒ **本报告行号以成稿时刻为准**，他人改稿后会漂移」 | 4 处 = 逐字工具输出 + 方案对照表 ⇒ 不改 |
| A-09 | `docs/DEFECTS/evidence/eigen_general_design.md` | 2 | `:85`「引用本文件时以裁定 132/133 为准；**本文件其余内容仍是当时的实测快照**」 | D=是 ∧ W=True ⇒ 不改 |
| A-10 | `docs/DEFECTS/evidence/faulttext_status_design.md` | 2 | `:4-5`「**取证基线**：…；§1 各行的基线版本以**各次实测当时的树**为准」 | D=是 ∧ W=True ⇒ 不改 |
| A-11 | `docs/DEFECTS/evidence/dense_contract_research.md` | 1 | `:36`「⇒ 本报告的**全部行号与语义以 rev4 为准**」 | D=是 ∧ W=True ⇒ 不改 |
| A-12 | `docs/DEFECTS/evidence/callback_fault_outlet.md` | 1 | `:3`「**取证基线**：仓库 `/mnt/e/MiniMax/XF`，提交 `a086d4e`」 | D=是 ∧ W=True（`a086d4e` 早于改名点）⇒ 不改 |
| A-13 | `docs/DEFECTS/evidence/l8_fam_write_scope.md` | 3 | `:4`「**取证基线**：仓库 `/mnt/e/MiniMax/XF`，提交 `a3ae705`（工作树干净）」 | ⚠ **本件判上游此处为疏漏**（上游落 B）⇒ 见 §4.3 ①。**两种口径下施工动作相同（等长改指）⇒ 风险可控** |
| A-14 | `docs/DEFECTS/evidence/xref_anchor_policy.md` | 1 | `:1` 起的普查基准声明（`910a9a3`） | `:523` 在**普查结果表**内 ⇒ 逐字/登记 ⇒ 不改 |
| | **合计** | **84** | | **一处都不改** |

⚠ **另：`docs/DEFECTS/evidence/coupled_partial_field.md`** —— D=是 ∧ W=True（自述基准 `12ef442`）⇒ 本属 A 类，
但 **裁定 189（`2b00e3f`）已把它 7 处全数订正** ⇒ **HEAD 命中 0 处** ⇒ 不在本清单内。

### 6.1 A′ 类（D=是 ∧ **W=False** ⇒ 自始误引 ⇒ **必订正**，与 D 轴无关）

| 位置 | 事实 | 复现命令 | 处置 |
|---|---|---|---|
| `docs/DEFECTS/evidence/family_name_list.md`（5 处） | 宿主自述基准 `babc3b7` 处，`docs/ABI/XF_0.1.0-family-name.txt` **不存在**（该文件由 `2450481` 才创建）⇒ 写下时就错 | `git cat-file -e babc3b7:docs/ABI/XF_0.1.0-family-name.txt` ⇒ **MISSING** | **N 不改**（本件）—— ⚠ **见 §10 遗留疑点 Q1**：上游主张「必订正」，本件按 **裁定 190 ③ 方案甲**（保留旧路径可解析性 + 给对照表）**不改**，**待负责人裁定** |
| `docs/BACKLOG/queue.json:3768` | `docs/ABI/XF_0.1.0-handle-outdepth.txt` **从未存在过**（`60b4975` 新增的是 0.2.0 版）⇒ 写下时就错 | `git log --all --oneline -- 'docs/ABI/XF_0.1.0-handle-outdepth.txt'` ⇒ **空** | **R1 改指**（负责人已裁「必改」：裁定 190 ⑥ · `D-10-dense-rulings.md:3859`） |

---

## 7. 引用面分析

### 7.1 `docs/ABI/XF_0.1.0-*` 本身是否被按行号引用？

**是 —— 口径4：16 处 / 15 行**（HEAD 与 `cc24ef3` 同数）。逐处（`git grep -n 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*:[0-9]' HEAD -- .`）：

| 引用者:行 | 被引 | 归属类 |
|---|---|---|
| `docs/DEFECTS/evidence/callback_fault_outlet.md:50` | `docs/ABI/XF_0.1.0-abi.txt:2040` | A（已由裁定 189 订正 ⇒ HEAD 实为 `XF_0.2.0-abi.txt:2077`） |
| `docs/DEFECTS/evidence/callback_fault_outlet.md:138` | 同上 | A（同上） |
| `docs/DEFECTS/evidence/coupled_partial_field.md:23` | `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | A（已订正 ⇒ HEAD 实为 `XF_0.2.0-typedef-prose.txt:89`） |
| `docs/DEFECTS/evidence/coupled_partial_field.md:253` / `:367` / `:397` | 同上 | A（同上） |
| `docs/DEFECTS/evidence/solver_fault_outlet.md:64` | `docs/ABI/XF_0.1.0-abi.txt:1927`（+ 裸 `:2015` / `:2032`） | A（已订正 ⇒ HEAD 实为 `XF_0.2.0-abi.txt:1964` + `:2052` 起） |
| `docs/DEFECTS/evidence/hdr_line_ref_audit.md:221` / `:407-412` / `:425` | 多处 | A（登记表本体） |
| `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:513-519` | 多处 | A（登记/建议订正表） |
| `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 多处 | A（普查表） |
| `docs/BACKLOG/queue.json:5859`（裸 `XF_0.1.0-` 前缀） | 路径族 | A（登记条目） |

⇒ **口径4 的 16 处全部落在 A 类** ⇒ **本批 B 类的 58 处里，没有一处是「按行号指向 0.1.0 基线」的**
⇒ ⇒ **0.1.0 基线文件本身无需因本批而改动任何内容**（它已不在仓内；改名已由 `2f8020a` 完成）。

### 7.2 B 类 58 处**宿主行**的引用面（**这才是裁定 199 ① 要查的那一面**）

**口径**：HEAD `61061d0` · 出现次数 · 范围 = B 类 58 个宿主行 · 形态 = **三形态**
（`路径:行号` · `路径<TAB>行号` · `路径 行号`）。

> ⚠ **量具坑（已修）**：第一版只查冒号形态 ⇒ 读数 **0 / 58**（假阴性）。
> 加入 TSV 制表符形态后 ⇒ **6 / 58**。⇒ **量具漏检 ⇒ 报红先怀疑量具** 的又一次兑现。

| 被引的宿主行 | 引用处 | 引用形态 | 该宿主行的处置 | 影响 |
|---|---|---|---|---|
| `docs/BACKLOG/queue.json:3275` | `docs/DEFECTS/evidence/abi_fl_capture_width.md:306` · `docs/DEFECTS/evidence/hdr_line_ref_audit.md:929` | 冒号 + **逐字引文** | **N 不改** | 无失配（不改） |
| `docs/BACKLOG/queue.json:3768` | `docs/DEFECTS/D-10-dense-rulings.md:3859` · `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md:527` | 冒号 + **逐字引文** | **R1 改指** | ⚠ **产生 2 处失配**（引用块引的是旧路径）⇒ 按裁定 190 ⑦ **失配是订正留下的考古线索，不许掩盖 ⇒ 已在 §9.4 登记** |
| `docs/DEFECTS/D-10-dense-rulings.md:1392` | `ruling_renumber_occurrences.tsv:408/409/410` | **TSV 制表符** + 逐字 | **N 不改**（裁定原文） | 无失配 |
| `docs/DEFECTS/adr_draft_d04_d06.md:44` | `docs/DEFECTS/evidence/hdr_line_ref_audit.md:1268` | 冒号 | **N 不改**（ADR 决策链） | 无失配 |
| `docs/DEFECTS/evidence/l8_ctx_source_design.md:169` | `ruling_renumber_occurrences.tsv:971` | **TSV 制表符** + 逐字 | **R3 保留原值 + 就地旁注** | ⚠ **原文逐字保留在行首** ⇒ 引用块仍指同一件事（前缀不变）⇒ **无语义断裂**；TSV 的「原文」列成为**前缀**而非逐字全等 ⇒ 已在 §9.4 登记 |
| `txt/XF/21_架构决策记录.md:1096` | `docs/DEFECTS/evidence/abi_number_consistency_audit.md:168` · `:347` | 冒号 | **N 不改**（ADR 决策链） | 无失配 |
| **其余 52 行** | — | — | 各自处置 | 无失配 |

⇒ **结论**：B 类 58 行里 **52 行未被任何文档按行号引用** ⇒ 按裁定 190 ⑤，
那 52 行**本可「追加在文末」**；但 ⚠ **本件统一采用「就地改写该行（不增行）」**——
**理由**：① 批量追加到 9 份不同文档的文末 = **9 处新增行** ⇒ 反而制造新的行号漂移面；
② 裁定 199 ①「**优先等长 / 等行数替换**」是全局纪律；③ 统一手法可复核、可脚本化。

### 7.3 引用面三类（裁定 199 ③）在本批的落位

| 类 | 定义 | 本批落位 | 处置建议 |
|---|---|---|---|
| **① 关联章节式** | 「**关联章节**：`X`（revN）· `Y`…」式的指路 ⇒ 只要求该行**仍讲同一对象** | **B 类里 13 处 R1** 全部属此类（`D-04:143` · `analysis_handle_contract:410/478` · `l2_directsolve:262/427` · `l8_ctx:23` · `l8_fault:242/610` · `queue.json` 9 处路径 + `:3634` · `D-10` 的「关联章节」行） | **可就地改写该行并保留指路**（本件全部采用） |
| **② 逐字内容引用** | 引用块**逐字抄录**了原文 ⇒ 改了就失配 | **A 类 30 处**（`abi_enum` 24 · `hdr_audit` 6）· `ruling_renumber_occurrences.tsv` 5 · `queue.json:3275` · `analysis_handle_contract:497`（`git status` 逐字输出）· `abi_voidptr_impact` 4（工具输出转录） | **只许保留原文 + 旁注指路**；**失配本身是订正留下的考古线索，不许掩盖** ⇒ 本批**零改动**（唯一例外 `queue.json:3768` 的 2 处失配已登记） |
| **③ 历史归档** | 历史事件的证据，不是当前状态的描述 | **D-10 22 处**（裁定原文）· `adr_draft` 2 · `txt/XF/21` 3 · `D-05:101` · `txt/XF/22:175`（已自带订正旁注）· `amg_ratio_sweep:473`（工作树在途改动的逐字快照） | **永不修改** ⇒ 全部 **N 不改**；按 **裁定 190 ③ 方案甲**（保留旧路径可解析性 + 给对照表）承载 |

---

## 8. 施工批建议

### 8.1 分批（**4 批** · 依据 = 「改指对象 + 风险等级」）

| 批 | 范围 | 处数 | 分批依据 | 风险 |
|---|---|---:|---|---|
| **批 1** | `docs/BACKLOG/queue.json` 的 **10 处**（`:259 :286 :596 :1192 :3040 :3261 :3525 :3712 :3768` 路径 + `:3634` notes） | **10** | **待读路径 / owns 路径** ⇒ **执行者真会照着去读** ⇒ 扑空代价最高（队列卡住）⇒ **最优先** | ⚠ `queue.json` 被按行号引用 **176 处**（裁定 199 L-b）⇒ 必须**等行数**；⚠ `:3768` 产生 2 处失配（已登记） |
| **批 2** | `D-04:143` · `l2_directsolve_spec:262/427` · `l8_ctx_source_design:23` · `l8_fault_writeback_scope:242/610` | **6** | **关联章节式纯路径**（R1 等长）⇒ 事实对 0.2.0 仍成立（已逐处用 `grep -n <符号> docs/ABI/XF_0.2.0-abi.txt` 复核） | 低（等长、零漂移） |
| **批 3** | `analysis_handle_contract:317/410/478`（R2）· `l8_ctx_source_design:129/169/544`（R3） | **6** | **含基线数字的行** ⇒ 必须同时处理「路径」与「数字」⇒ 风险最高（R3 不改数字、只加旁注） | 中（数字口径需负责人复核） |
| **批 4（不动批）** | 其余 **36 处** | **36** | 裁定 190 ③ 方案甲 / 裁定 199 ③ / D 轴 | **零改动** |
| | **合计** | **58** | | |

⚠ **批 2/批 3 的一处口径分歧**：本件判 `l8_fam_write_scope.md` 的 3 处为 **A（不改）**，
而上游落 B（改）⇒ **若负责人采纳上游口径，这 3 处应并入批 2**（处置同为 R1 等长改指，**动作相同**）。

### 8.2 施工纪律（**逐条照做**）

1. **只做「就地改写该行」** ⇒ **不增行** ⇒ 宿主文件行号**零漂移**（裁定 199 ① + 裁定 190 ⑤）。
2. **必须用精确字符串替换**（锚点唯一命中才动手；未命中即整体中止）⇒ 照抄本件 §5 的
   **OLD / NEW 两行**，**逐字复制**（⚠ 反引号 / 全角括号 / 空格都要一致 —— 裁定 190 登记过「回退脚本首版 2 处替换未命中」的事故）。
   ⚠ **但 `queue.json` 的 5 处必须按「行号」锚定**（行文本不唯一 ⇒ 见 §8.4 的预演坑）。
3. **改完跑行数核验**：`git diff --numstat` ⇒ **每份宿主文件的「增行数 == 删除行数」且净增 0**。
4. **0.2.0 基线一个字节都不许动**（冻结面）⇒ 改完 `sha256sum docs/ABI/XF_0.2.0-*.txt` 必须与改前一致。
5. **⚠ 不得用 `git add -A`**；只按显式路径添加。

### 8.3 每批的验收命令（**可复跑**）

```bash
# V1 ABI 基线门禁：必须 rc=0，且读数里的行数/条目数与基线一致
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/abi.py --check --root . ; echo rc=\$?"
#   期望：abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）  ⇒ rc=0

# V2 0.2.0 基线 sha256 不变（改前改后各跑一次，逐字比对）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  sha256sum docs/ABI/XF_0.2.0-*.txt"

# V3 行数零漂移：每份宿主文件净增 0 行
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  git diff --numstat -- docs/BACKLOG/queue.json docs/DEFECTS/D-04-linalg-eigen-precond-rulings.md \
  docs/DEFECTS/evidence/analysis_handle_contract.md docs/DEFECTS/evidence/l2_directsolve_spec.md \
  docs/DEFECTS/evidence/l8_ctx_source_design.md docs/DEFECTS/evidence/l8_fault_writeback_scope.md"
#   期望：每行「增 == 删」（等行数）且没有只增不删的行

# V4 残留引用归零（只对本批改过的宿主文档）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  git grep -c 'docs/ABI/XF_0\.1\.0' HEAD -- docs/BACKLOG/queue.json docs/DEFECTS/D-04-linalg-eigen-precond-rulings.md \
  docs/DEFECTS/evidence/analysis_handle_contract.md docs/DEFECTS/evidence/l2_directsolve_spec.md \
  docs/DEFECTS/evidence/l8_ctx_source_design.md docs/DEFECTS/evidence/l8_fault_writeback_scope.md"
#   期望：queue.json 由 13 → 3（余 3 处 = N 不改的登记/任务定义条目）；
#         D-04 由 1 → 0；l2_directsolve_spec 由 2 → 0；l8_fault_writeback_scope 由 2 → 0；
#         analysis_handle_contract 由 4 → 1（余 :497 = N 不改的 git status 逐字输出）；
#         l8_ctx_source_design 由 4 → 3（R3 保留原 0.1.0 快照路径 + 旁注 ⇒ 仍命中，故为 3 不是 0）

# V5 派工器自检（本单 owns 仍只含本证据件）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/dispatch.py --check ; echo rc=\$?"
```

⚠ **V1 的读数会随 0.2.0 基线变化**（裁定 185 批 C 刚把它从 2641 行推到 2688 行）⇒
**验收时以当次实测为准，但必须与 `abi.py --check` 的「快照一致」同向**（不得出现「快照不一致」）。

### 8.4 **施工预演已跑通**（隔离副本 · 本件实测）

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 build/w33_dryrun.py --batch all"
```

该脚本把 `git archive HEAD` 展开到临时目录，在**副本**上按行号锚定替换 **22 处（R1+R2+R3）**，然后校验：

| 校验项 | 实测 | 结论 |
|---|---|---|
| 替换命中 | **22 / 22 全部 [OK]**（锚点逐字比对：行 N 的内容 == 本件 §5 的 OLD） | ✅ |
| **行数零漂移** | `queue.json` 6316→6316 · `D-04` 243→243 · `l2_directsolve_spec` 440→440 · `l8_ctx_source_design` 545→545 · `l8_fault_writeback_scope` 636→636 · `analysis_handle_contract` 523→523 | ✅ **每份净增 0 行** |
| `python3 tools/abi.py --check --root .` | **rc=0** · `abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）` | ✅ |
| **0.2.0 基线 sha256 不变** | 5 份**逐份比对全同**（`abi.txt` `239c94f8…` / `abi-ptr.txt` `f25604a1…` / `family-name.txt` `7730c891…` / `handle-outdepth.txt` `04420fc6…` / `typedef-prose.txt` `e6a01618…`） | ✅ |
| 改后 0.1.0 残留命中数 | `queue.json` 13→**3** · `D-04` 1→**0** · `l2_directsolve_spec` 2→**0** · `l8_ctx_source_design` 4→**3**（R3 保留原快照路径）· `l8_fault_writeback_scope` 2→**0** · `analysis_handle_contract` 4→**1**（`:497` N 不改） | ✅ 与 §8.3 V4 预期**逐项一致** |

> ⚠⚠ **预演抓到的施工坑（必须写进施工脚本）**：`docs/BACKLOG/queue.json` 里
> `:259` / `:286` / `:596` / `:1192` / `:3040` 这 5 处的**行文本并不唯一**
> （`        "docs/ABI/XF_0.1.0-abi.txt"` 在该文件里出现 **3 次 / 2 次 / 2 次**）⇒
> ⇒ **文本锚点替换会改错行** ⇒ ⇒ **必须按行号锚定**（或用「上下 N 行上下文」作锚）。
> 预演脚本已改用行号锚定 ⇒ 22/22 全过。
> ⇒ 这也再次印证裁定 190 登记过的事故：「从别人报告里复制的文本必须逐字验证」。

> ✅ **另**：预演脚本自带**「命中且唯一才动手，否则整体中止」**的保护 ⇒ 施工脚本应照此实现。

---

## 9. 数字自测（全部附复现命令）

### 9.1 三个口径 × 两个时点

**① 纯 `git` 复现（不依赖 `build/` 下任何脚本 —— 施工方只 clone 仓库也能复现）**：

```bash
# 在 cc24ef3（上游的观测点）—— 期望 113 / 116 / 26 / 16
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  echo -n '口径1 行='; git grep -n 'docs/ABI/XF_0\.1\.0' cc24ef3 -- . | wc -l; \
  echo -n '口径2 token='; git grep -o 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*' cc24ef3 -- . | wc -l; \
  echo -n '口径3 宿主='; git grep -l 'docs/ABI/XF_0\.1\.0' cc24ef3 -- . | wc -l; \
  echo -n '口径4 path:NNN 行='; git grep -n 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*:[0-9]' cc24ef3 -- . | wc -l"

# 在 HEAD（本件的施工依据）—— 期望 142 / 149 / 28 / 15
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  echo -n '口径1 行='; git grep -n 'docs/ABI/XF_0\.1\.0' HEAD -- . | wc -l; \
  echo -n '口径2 token='; git grep -o 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*' HEAD -- . | wc -l; \
  echo -n '口径3 宿主='; git grep -l 'docs/ABI/XF_0\.1\.0' HEAD -- . | wc -l; \
  echo -n '口径4 path:NNN 行='; git grep -n 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*:[0-9]' HEAD -- . | wc -l"

# 被引目标分布（token 口径）—— 期望 cc24ef3: 80/20/8/6/1/1 ；HEAD: 91/19/10/9/9/7/4
#   ⚠ 必须是 sed 's/^.*://'（去到最后一个冒号）+ -c core.quotePath=false（中文名不转义）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  git -c core.quotePath=false grep -o 'docs/ABI/XF_0\.1\.0[A-Za-z0-9._-]*' HEAD -- . \
  | sed 's/^.*://' | sort | uniq -c | sort -rn"
```

**② 等价的脚本化读数**（`build/` 下 · 可另存为只读工具）：

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 build/w33_linerref.py --commit cc24ef3 && \
  python3 build/w33_linerref.py --commit HEAD"
```

| 读数 | `cc24ef3` | `HEAD` | 口径 |
|---|---:|---:|---|
| 口径1 行 | **113**（=上游 113 ✅） | **142** | 出现次数 · commit · 全仓跟踪文件 |
| 口径2 token | **116**（=上游 116 ✅） | **149** | 同上 |
| 口径3 宿主 | **26**（=上游 26 ✅） | **28** | 同上 |
| 口径4 path:NNN | **16 处 / 15 行**（=上游 ✅） | **16 处 / 15 行** | 同上 |
| 被引目标分布 | 80·20·8·6·1·1（=上游 ✅） | 91·19·10·9·9·7·4 | token 口径 |

### 9.2 A / B 分布

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 build/w33_classify3.py --commit HEAD | tail -6"
```
| 读数 | 值 | 口径 |
|---|---:|---|
| A（D=是 ∧ W=True） | **84 处 / 14 份文档** | 出现次数 · HEAD · 全仓 |
| B（D=否） | **58 处 / 14 份文档** | 同上 |
| 合计 | **142** | 同上 |
| 上游（`cc24ef3`）A / B | 57 / 56 | 同上 |

### 9.3 B 类的处置分布

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 build/w33_btable.py | grep -c '@@ '"
```
| 处置 | 处数 | 可否施工 |
|---|---:|---|
| **R1** 改指（纯路径等长） | **16** | 可 |
| **R2** 改指 + 更新统计数字 | **3** | 可（数字需负责人复核） |
| **R3** 保留原值 + 就地旁注 | **3** | 可（字符变长，仍不增行） |
| **N** 不改 | **36** | **不可**（裁定 190 ③ / 裁定 199 ③ / D 轴） |
| 合计 | **58** | |

### 9.4 已登记的**失配 / 语义变更**（裁定 190 ⑦ 要求「必须登记」）

| # | 位置 | 性质 | 登记 |
|---|---|---|---|
| M-1 | `docs/BACKLOG/queue.json:3768` | 改指后，`D-10-dense-rulings.md:3859` 与 `abi_enum_comment_stale_refs.md:527` 两处**逐字引用块**引的旧路径将与新行**失配** | 失配是订正留下的**考古线索**，**不许掩盖** ⇒ 本件登记于此；**两处引用块本身不改**（裁定 199 ③②） |
| M-2 | `docs/DEFECTS/evidence/l8_ctx_source_design.md:169` | R3 在行尾追加旁注 ⇒ `ruling_renumber_occurrences.tsv:971` 的「原文」列成为**前缀**而非逐字全等 | 该 TSV 的用途是**定位裁定号** ⇒ 前缀保留 ⇒ 仍指同一件事 ⇒ 不构成语义断裂；登记于此 |

### 9.5 0.1.0 → 0.2.0 行号映射的**独立核验**（本件是上游的独立 oracle）

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && bash build/w33_verify_map.sh"
```
| 0.1.0（`2f8020a^`） | 0.2.0（HEAD） | 核验 |
|---|---|---|
| `typedef-prose.txt:95` = `P XfBlockSolveFn XF_MATH_NO_CONVERGE XF_OK` | `typedef-prose.txt:89` = **逐字相同** | ✅ |
| `abi.txt:2040` = `FN XfStatus XfCoupled_Solve(… XfBlockSolveFn solve …)` | `abi.txt:2077` = **逐字相同** | ✅ |
| `abi.txt:1927` = `FN XfStatus XfSolver_AskFault(…)` | `abi.txt:1964` = **逐字相同** | ✅ |
| `abi.txt:2015` = `FL structSize` | `abi.txt:2052` = `FL structSize int32_t ///< …` | ✅ |
| `abi.txt:2032` = `FL actionHint` | `abi.txt:2055` = `FL action XfConvergeAction`（⚠ **字段改名**） | ✅（改名已登记） |

---

## 10. 遗留疑点（**决定 + 依据 + 反向风险**）

| # | 疑点 | **本件的决定** | **依据** | **反向风险** |
|---|---|---|---|---|
| **Q1** | `family_name_list.md` 的 5 处（自述基准 `babc3b7` 处 `XF_0.1.0-family-name.txt` **不存在** ⇒ W=False）—— 上游主张「**必订正**」，本件判 **N 不改** | **N 不改**（按裁定 190 ③ 方案甲） | 裁定 190 ③「逐条改写不可行 ⇒ 裁：方案甲（保留旧路径可解析性 + 给对照表）」；且该文件已在 `2450481` 才创建 ⇒ 改路径并不能让当时的基线「存在」 | 若负责人采纳上游口径 ⇒ **5 处需并入批 2**（处置同为 R1 等长改指）⇒ **动作相同、风险可控**；但若改，**须同时登记 `family_name_list.md` 的 2 处逐字引用失配** |
| **Q2** | `l8_fam_write_scope.md` 3 处：上游落 **B**、本件落 **A** | **A（不改）** | 宿主 `:4`「**取证基线**：…提交 `a3ae705`」⇒ 命中上游 §4.1 句型表 ④ ⇒ D=是；W=True | 上游口径 ⇒ 该 3 处应改（等长）⇒ **施工动作相同** ⇒ 风险可控；差别只在「要不要动」 |
| **Q3** | 裁定 190 ③ 的**方案甲**要求「**保留旧路径可解析性**」—— 这在文档层意味着**保留 `docs/ABI/XF_0.1.0-*` 的可解析性**（如在 `docs/ABI/` 留一份指路文件 / 软链） | **本件只出「对照表」，不落「可解析性」** | 本单写面**只有本证据件**（`owns`），**无权**在 `docs/ABI/` 新增文件（该目录是**冻结面**） | 若负责人要真做「可解析性」⇒ 须**另立一项**并给 `docs/ABI/**` 写权 ⇒ 本单不越权 |
| **Q4** | 0.2.0 基线仍在变（裁定 185 批 C 刚把它从 **2641 行 → 2688 行**）⇒ **本件给出的 0.2.0 行号会再次漂移** | **行号只作辅助 + 同时给逐字引文 + 注明时点**（裁定 203 的「稳定锚 + 辅助行号 + 时点」三件套） | `xref_anchor_policy.md`（DOC-XREF-ANCHOR）的规范草案；裁定 203 已把「只登记不判红」档落地 | 施工时若基线又变 ⇒ 行号失配 ⇒ **必须用本件的逐字引文复核**，不能只看行号 |
| **Q5** | `queue.json` 被按行号引用 **176 处**（裁定 199 L-b）⇒ 本批要改它 10 行 | **只做就地等长替换；改后必跑 `git diff --numstat` 核验「增 == 删」** | 裁定 199 ① + L-b（负责人自己的踩坑记录：「运气不是设计」） | 若误用「解析 → 序列化整体重写」⇒ 行数漂移 ⇒ 176 处引用全飘 ⇒ **必须用文本级最小替换** |
| **Q6** | `analysis_handle_contract.md:317` / `:478` 的「当前基线 / 门禁基线」行若**只改路径不改数字**，读者查 0.2.0 会发现 **2541 ≠ 2688** ⇒ 语义断裂 | **R2：路径与数字同改**（数字取实测 2688 / 69 / 450 / 501 / 1262、abi-ptr 189） | 裁定 199 ②「等长不够 ⇒ **被引的那一行仍然讲同一件事**」 | 若负责人要求保留 0.1.0 期数字 ⇒ 改用 **R3**（保留 + 旁注）⇒ 代价是「当前基线」这行会变成双值 ⇒ 需负责人裁 |

---

## 11. 取证纪律自检

| 检查项 | 结果 |
|---|---|
| 是否改动了任何源码 / 文档（除本证据件） | ❌ **未改** —— `docs/ABI/**` · `include/**` · `src/**` · `docs/DEFECTS/**` · `docs/BACKLOG/**` 一字未动 |
| 是否 `git add` / `commit` / `push` | ❌ **未做** |
| 是否订正了任何行号 / 数字 | ❌ **未订** —— 本件只出**判定 + 替换文本**，施工归下一步 |
| 量具是否先自检（阳性 + 阴性对照） | ✅ `w33_citesurf2.py --selfcheck`：3 阳性 HIT / 3 阴性 MISS；**并抓到我自己的一个错期望**（§3.2） |
| 量具是否用上游 oracle 校验 | ✅ 在 `cc24ef3` 上**逐项复现**上游 113 / 116 / 26 / 16·15 / 80·20·8·6·1·1 |
| 数字是否全部可复现 | ✅ §9 每个数字附命令 |
| 口径与上游不一致时 | ✅ **逐条列清**（§4.3，9 条差异）⇒ **未硬凑 57/56** |
| 是否有「全错」式表述 | ✅ B 类 58 处**逐处**给出处置；处置分布 13/3/3/39 合计 58 ✓ |
| 是否放宽判据求绿 | ❌ **未放宽**：A 类 84 处**一处都不改**；R3 对含结论数字的行**只旁注不改数字** |
| **施工预演是否跑通** | ✅ `build/w33_dryrun.py --batch all`：22/22 替换命中 · **6 份宿主文件行数净增 0** · `abi.py --check` **rc=0** · **0.2.0 基线 5 份 sha256 全同** · 残留命中数与预期**逐项一致**（§8.4） |
| 施工预演的隔离性 | ✅ 全部改动落在 `git archive HEAD` 展开的 `/tmp` 副本 ⇒ **本仓零改动** |

---

## 12. 施工记录（**批 2 + 批 3 = 12 处** · 裁定依据 = 裁定 208 ④ · 执行 = 组员 · 时点 2026-10-23）

> ⚠ **本节是「施工后」的事实记录，按裁定 190 ⑤ 追加在文件末尾** ⇒ **§11 的自检表是「交稿时点」状态，不回改**（回改 = 篡改交稿事实）⇒ **施工后状态以本节为准**。
> ⚠ 本节全部数字 = **当次实测**（各附复算命令）⇒ **0.2.0 基线再变则本节数字失效 ⇒ 以实测为准**（裁定 203 的「稳定锚 + 辅助行号 + 时点」三件套）。

### 12.1 施工依据（口径与时点）

| 项 | 实测 | 复算命令 |
|---|---|---|
| 施工时点 commit | **`0ca5fa9`**；施工前 `git status --porcelain -- docs/` **空** ⇒ 工作树 `docs/` 与 HEAD 一致 | `git rev-parse --short HEAD` |
| 本件 §5 的施工依据 vs 施工时点 | **12 处宿主行在 `61061d0` → `0ca5fa9` 之间逐字相同（SAME=12 / DIFF=0）** ⇒ §5 的 OLD/NEW 可直接用于施工 | `git show 61061d0:<文件> \| sed -n '<行号>p'` 与 `git show HEAD:<文件>` 逐行对撞 |
| 改前残留（`61061d0` 与 HEAD 相同） | 行口径 **1 / 4 / 2 / 4 / 2**（D-04 / analysis / l2 / l8_ctx / l8_fault）· 出现次数口径 **1 / 5 / 2 / 4 / 2** ⇒ 与 §8.3 V4 的「由 X 改为 Y」**逐项一致** | `git grep -c 'docs/ABI/XF_0\.1\.0' 61061d0 -- <5 份宿主>` |

### 12.2 逐处施工清单（**12 处 = R1 6 + R2 3 + R3 3**）

| 批 | 条目 | 宿主（`文件:行`） | 处置 | 行长变化 | 数字处理 |
|---|---|---|---|---|---|
| 2 | B-14 | `D-04-linalg-eigen-precond-rulings.md:143` | **R1** 纯路径 | 55 → **55**（等长） | 无 |
| 2 | B-46 | `l2_directsolve_spec.md:262` | **R1** | 91 → **91** | 无 |
| 2 | B-47 | `l2_directsolve_spec.md:427` | **R1** | 83 → **83** | 无 |
| 2 | B-48 | `l8_ctx_source_design.md:23` | **R1** | 123 → **123** | 无 |
| 2 | B-52 | `l8_fault_writeback_scope.md:242` | **R1** | 177 → **177** | 无 |
| 2 | B-53 | `l8_fault_writeback_scope.md:610` | **R1** | 77 → **77** | 无 |
| 3 | B-41 | `analysis_handle_contract.md:317` | **R2** 改指 + 改数字 | 103 → **103**（等长） | 2541→**2688** · 63→**69** · FN 435→**450** · EN 478→**501** · FL 1178→**1262** |
| 3 | B-42 | `analysis_handle_contract.md:410` | **R2** | 154 → **154** | 179→**189** |
| 3 | B-43 | `analysis_handle_contract.md:478` | **R2** | 92 → **92** | 2541→**2688** · 179→**189** |
| 3 | B-49 | `l8_ctx_source_design.md:129` | **R3** 保留 + 旁注 | 203 → 425（变长，**不增行**） | 原值 **2536 / 433 / 1176 / typedef 0** **一字未改**；旁注引 2688 / FN 450 / FL 1262 / typedef **1**（`:2125`） |
| 3 | B-50 | `l8_ctx_source_design.md:169` | **R3** | 171 → 269（**不增行**） | 原推断值 **2536 → 2554** **未改**；旁注标时点 |
| 3 | B-51 | `l8_ctx_source_design.md:544` | **R3** | 83 → 187（**不增行**） | 原值 **2536 / 433 / 1176 / typedef 0** **未改**；旁注引 2688 / FN 450 / FL 1262 / typedef 1 |

⚠ **R1/R2 的 9 处行长逐一不变**（等长 ⇒ 不产生行号漂移）· **R3 的 3 处变长但零增行** ⇒ 宿主行号零漂移。
⚠ 本表中的**基线数字随 0.2.0 基线漂移** ⇒ **以实测为准**（复算见 §12.3）。

### 12.3 现行基线实测（0.2.0 · 施工时点）

| 量 | 实测 | 复算命令 |
|---|---|---|
| `docs/ABI/XF_0.2.0-abi.txt` 行数 | **2688** | `wc -l docs/ABI/XF_0.2.0-abi.txt` |
| `FN` / `EN` / `FL` | **450 / 501 / 1262** | `grep -c '^FN ' / '^EN ' / '^FL ' docs/ABI/XF_0.2.0-abi.txt` |
| 头注释行 | **69** | `grep -c '^# ' docs/ABI/XF_0.2.0-abi.txt` |
| `typedef` 行数 / 行号 | **1** / **`:2125`** | `grep -n typedef docs/ABI/XF_0.2.0-abi.txt` |
| `docs/ABI/XF_0.2.0-abi-ptr.txt` 行数 | **189** | `wc -l docs/ABI/XF_0.2.0-abi-ptr.txt` |
| 锚点 `# include/XF/Comp/Registry.h` | **命中且唯一（1 处）** | `grep -c '^# include/XF/Comp/Registry.h$' docs/ABI/XF_0.2.0-abi.txt` |
| R1 行所断言的 8 个符号 | **全部命中**：`XfMat_Solve:986` · `XfMat_Factorize:987` · `XfFaultCtx_Init:2338` · `XfSolver_ReportVerdict:2339` · `XfSolver_AskFaultCtx:2340` · `XfSolver_AskVerdict:2341` · `XfSolverCtx_Init:2464` · `XfSolver_AskCtx:2465` ⇒ **R1 的事实前提对 0.2.0 仍成立** | `grep -n '<符号>' docs/ABI/XF_0.2.0-abi.txt` |

⚠ 上表的**行号会随 0.2.0 基线漂移** ⇒ 以**逐字引文**为准（裁定 203 三件套）。
⚠ `docs/ABI/XF_0.1.0-abi.txt` **已不在仓内**（施工脚本实测断言：**存在即中止**）⇒ R3 旁注中「已不在仓内」的前提成立。

### 12.4 门禁与残留（**当次实测**）

| 校验项 | 实测 | 复算命令 |
|---|---|---|
| `python3 tools/abi.py --check --root .` | **rc=0** · `abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）` | `wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/abi.py --check --root . ; echo rc=\$?"` |
| 0.2.0 基线 sha256（**改前 = 改后，逐份比对**） | **5 份全同**：`abi.txt` `239c94f8…` · `abi-ptr.txt` `f25604a1…` · `family-name.txt` `7730c891…` · `handle-outdepth.txt` `04420fc6…` · `typedef-prose.txt` `e6a01618…`（前缀与 §8.4 预演表一致） | `sha256sum docs/ABI/XF_0.2.0-*.txt` |
| 行数零漂移 | `D-04` **1/1** · `analysis` **3/3** · `l2` **2/2** · `l8_ctx` **4/4** · `l8_fault` **2/2** ⇒ **合计 +12 / −12**，**5 份宿主行数净增 0** | `git diff --numstat -- <5 份宿主>` |
| 残留 `docs/ABI/XF_0.1.0`（行 / 出现次数） | `D-04` **1→0 / 1→0** · `l2` **2→0 / 2→0** · `l8_fault` **2→0 / 2→0** · `analysis` **4→1 / 5→1**（余 `:497` = N 不改的 `git status` 逐字输出）· `l8_ctx` **4→3 / 4→3**（R3 保留原 0.1.0 路径 + 旁注 ⇒ 仍命中，故为 3 不是 0）⇒ **与 §8.3 V4 逐项一致** | `git grep -c 'docs/ABI/XF_0\.1\.0' -- <5 份宿主>` |
| 改动面 | **5 份宿主文件 + 本证据件**（`git status --porcelain` 中 `docs/` 下 = 5 份宿主 `M` + **本件 `M`**（§12 末尾追加））⇒ `docs/BACKLOG/queue.json` / `docs/ABI/**` / `docs/DEFECTS/D-10-dense-rulings.md` **一字未动** | `git status --porcelain` |

### 12.5 施工坑三则（W33 预演未覆盖的）

1. **护栏拦下 2 次**（每次都是**零写入**中止 ⇒ 无半途状态）：① 宿主行数口径差（脚本数组把末尾空行算作一行 ⇒ 改为「真实行数」口径）；② 「R3 的 OLD 是 NEW 的前缀」这一假设**不成立** —— §5 的 B-51 替换文本把表格行尾的 ` |` **移到了行末**（`…0） |` ⇒ `…0）· ⚠ … 1） |`）⇒ 改为「**自动推导保留核心**」（自 0.1.0 路径起到行尾、去掉行尾分隔符）+「行尾分隔符仍须存在」两条断言。
2. **NEW 文本一律不手抄**：施工脚本从**本件 §5 的代码块机械抽取** OLD/NEW，与宿主行逐字对撞 ⇒ 落实裁定 190 登记的「**从别人报告里复制的文本必须逐字验证**」（B-51 若手抄必错 1 个分隔符）。
3. **「命中且唯一才动手」落成脚本结构**：**先全量校验**（12/12 锚点命中且唯一 + 宿主行 == §5 原文 + 派生新行 == §5 替换文本 + 实测数字 == 交稿数字 + R1/R2 等长）⇒ **全部通过后才写盘** ⇒ 任一处不满足即**零写入中止**。

### 12.6 登记（裁定 190 ⑦ / 裁定 199 ③② —— 失配是考古线索，不许掩盖）

| # | 位置 | 性质 | 登记 |
|---|---|---|---|
| **M-3** | 本件 §5 的 **12 个「原文（逐字）」代码块** | 施工后，这些块 = **施工前快照** ⇒ 与宿主现行行**不再逐字相同**（属预期：§5 是「施工前原文 + 施工后替换文本」的双份裁定记录） | **不回改 §5**（回改 = 抹掉「改了什么」的证据）⇒ 读者以「等长替换文本」块为**施工后现行值** |
| **M-4** | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv:971` vs `l8_ctx_source_design.md:169` | ⚠ **订正 §9.4 M-2 的表述**：实测该 TSV 的「原文」列（**168** 字符）**不是**宿主行的前缀 —— 它是**改号前**的渲染（`裁定 55③` vs 宿主 `裁定 167③`，分歧在第 **62** 字符）⇒ **施工前即如此**（与本批施工无关；`git show HEAD:docs/DEFECTS/evidence/l8_ctx_source_design.md` 可复现） | 本批 R3 **只在行尾追加** ⇒ 宿主现行行**仍逐字包含**施工前原文（171 字符，实测 True）⇒ **未新增失配**；§9.4 M-2 的「成为前缀」表述**不成立** ⇒ 按裁定 196 的口径「**用新增登记澄清，不就地改写旧裁定**」在此登记 |
| **M-5** | `l8_ctx_source_design.md:544` 的表格行 | R3 旁注把行尾 ` |` 移到行末 ⇒ 该行由 `…0） |` 变为 `…0）· ⚠ … 1） |` ⇒ **原文字逐字保留、数字未改**、表格行仍合法（行首 `|`、行尾 ` |`） | 登记；**可推翻项**：若要求保留原分隔符位置 ⇒ 该行须改为 `…0） |· ⚠ … 1） |`（改 1 个字符，**不增行**） |

### 12.7 边界（未施工项）

- **批 1**（`docs/BACKLOG/queue.json` 的 10 处）**未动** ⇒ 属负责人写面（单一写入者）。
- **批 4**（其余 **36** 处）**一字未动**；**A 类**（§9.2 实测口径 **84 处 / 14 份文档**）**一处未动**（本批 12 处全为 B 类）。
- 本节为**末尾追加** ⇒ 本件 §1–§11 的行号**零漂移**；本件行数 **1730 → 1810**（复算：`git diff --numstat -- docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` ⇒ **+80 / −0** ⇒ 纯末尾追加 ⇒ §1–§11 行号零漂移）。

