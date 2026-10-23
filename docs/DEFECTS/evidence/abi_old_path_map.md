# `docs/ABI/XF_0.1.0-*` 旧路径 → 现行基线 **对照表**（旧路径可解析形态）

> **本件 = 裁定 190 ③「方案甲」在文档层的落地形态**（保留旧路径可解析性 + 给对照表）。
> 队列项 `DOC-ABI-OLD-PATH-READABLE` · 依据 **D-10 裁定 208 ③** + **W33 交稿**（`docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` §10 **Q1 / Q3**）。
>
> ⚠ **冻结面纪律**：`docs/ABI/` 是**冻结面**（裁定 211 ⑦-1）⇒ **本件不在 `docs/ABI/` 落任何文件**
> ⇒ 旧路径**不靠「再放一份文件」解析**，而靠**本表的机械映射**解析。
>
> ⚠ **本表不是第二份 ABI 基线**：表内**零条 ABI 条目正文**（只有路径 + 定位规则 + 核对命令）。

---

## 0. 一页摘要（**实测**，非目标值）

| 项 | 实测值 |
|---|---|
| 测量时点 commit | `658466c97db5ebd6dd0cbe427555a57fc22f4c15`（**钉住**：全表一律以该 commit 的**跟踪文件**为口径）|
| 扫描面 | Git **跟踪文件** @ commit `658466c97db5ebd6dd0cbe427555a57fc22f4c15`（`git grep … 658466c97db5ebd6dd0cbe427555a57fc22f4c15 -- .`）· 仓内 `464` 份跟踪文件 |
| 含 `docs/ABI/XF_0.1.0` 的**行**数 | **316** |
| `docs/ABI/XF_0.1.0*` **path-token** 出现次数 | **326** |
| **宿主文档**数 | **27** |
| 旧路径**基名**种类 | **5**（`abi` / `abi-ptr` / `family-name` / `handle-outdepth` / `typedef-prose`）|
| 现行基线文件数 | **5**（`docs/ABI/XF_0.2.0-*.txt`）⇒ **1:1 全覆盖** |
| **未映射 token** | **0** ⇒ 全部 token 命中 §2 规则 |
| 旧路径在 HEAD 的存在性 | **5 份全 MISSING**（⇒ 读者确会扑空）|
| 带行号锚点的 token | **19**（覆盖 **3** 个不同锚点）|

⚠ **与登记数字的口径差（须读）**：任务登记的「**27 处**」= **宿主文档数**（本表实测同为 **27**），**不是引用处数**；真正的引用处数是 **316 行 / 326 token**。
另：`docs/DEFECTS/evidence/hdr_line_ref_audit.md` §4 的 **A1「目标文件不存在」= 27** 那一列，统计的是**全仓所有**指向不存在文件的引用（含 `include/XF/Core/Demo.h:11`、`run_output.txt:111` 等非 ABI 项），其中 **ABI 旧路径只占 7 行**。
⇒ **三个数各自成立、口径不同，不得混用**（同裁定 189「量具事故两则」的教训）。

---

## 1. 读者读法（**三步 · 自足**）

读者在任意文档里拿到一条 `docs/ABI/XF_0.1.0-*` 旧引用 ⇒ **照下面三步走即可定位现行基线**，**不需要再去翻别的文件**：

1. **查表**：打开本文件 → **§3 映射表主体** → 按旧路径的**尾名**（`abi` / `abi-ptr` / `family-name` / `handle-outdepth` / `typedef-prose`）查行 → 读「**现行路径**」列。
   * 旧引用写的是**路径族通配**（`docs/ABI/XF_0.1.0-*`）⇒ 取 **§3 第 6 行**（族级映射）。
2. **换行号**（仅当旧引用带 `:行号`）⇒ 走 **§4.2 内容锚定法**把旧行号换成现行行号。
   * 已换算好的 3 个锚点直接查 **§4.3** 表即可。
3. **自验**：跑 **§3 / §4 各行的「核对命令」**（或整表跑 **§8 的 V5 逐行自验**）。

> **不读本表会怎样**：5 份旧路径在 HEAD **全部不存在** ⇒ 读者按旧引用去开文件 ⇒ **扑空**（这正是本单要消除的后果）。

---

## 2. 映射规则（**机械可判定** · 不含任何人工裁量）

| 规则 | 适用旧路径形态 | 判定动作 | 现行结果 |
|---|---|---|---|
| **R1** | `docs/ABI/XF_0.1.0-<基名>.txt`（`<基名>` ∈ 5 个已知基名）| **版本号替换**：`0.1.0` → `0.2.0`，**其余字符逐字保留** | `docs/ABI/XF_0.2.0-<基名>.txt` |
| **R2** | 路径**族通配**：`docs/ABI/XF_0.1.0-*` / `docs/ABI/XF_0.1.0-` / `docs/ABI/XF_0.1.0` | 版本号替换后**展开为族**（5 份，1:1） | `docs/ABI/XF_0.2.0-*.txt` |

⇒ **R1 / R2 是纯字符串替换 + 白名单查表** ⇒ 任何人都能**独立复算**，无需判断意图。

---

## 3. 映射表主体（**对照表**）

| # | 旧路径（读者查这一列） | 现行路径（读者去这里） | 规则 | 核对命令 |
|---|---|---|---|---|
| 1 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | R1 | `test -f docs/ABI/XF_0.2.0-abi.txt && echo OK` |
| 2 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | R1 | `test -f docs/ABI/XF_0.2.0-abi-ptr.txt && echo OK` |
| 3 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | R1 | `test -f docs/ABI/XF_0.2.0-family-name.txt && echo OK` |
| 4 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | R1 | `test -f docs/ABI/XF_0.2.0-handle-outdepth.txt && echo OK` |
| 5 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | R1 | `test -f docs/ABI/XF_0.2.0-typedef-prose.txt && echo OK` |
| 6 | `docs/ABI/XF_0.1.0-*`（族通配 · 也覆盖裸 `docs/ABI/XF_0.1.0-` / `docs/ABI/XF_0.1.0`）| `docs/ABI/XF_0.2.0-*.txt`（= 上表 5 份 · 1:1）| R2 | `ls docs/ABI/XF_0.2.0-*.txt | wc -l` ⇒ 应为 **5** |

### 3.1 每份基线的「沿革」核对（**旧名 → 新名 的历史依据**）

| 旧基名 | 首次出现 commit | 改名 commit | 旧文件在 HEAD | 现行文件 | 现行行数 |
|---|---|---|---|---|---:|
| `abi.txt` | `1c32cec` | `2f8020a` | **MISSING** | `docs/ABI/XF_0.2.0-abi.txt` | 2688 |
| `abi-ptr.txt` | `6c58024` | `2f8020a` | **MISSING** | `docs/ABI/XF_0.2.0-abi-ptr.txt` | 189 |
| `family-name.txt` | `2450481` | `2f8020a` | **MISSING** | `docs/ABI/XF_0.2.0-family-name.txt` | 23 |
| `handle-outdepth.txt` | **从未存在** | **不适用** | **MISSING** | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | 110 |
| `typedef-prose.txt` | `628e592` | `2f8020a` | **MISSING** | `docs/ABI/XF_0.2.0-typedef-prose.txt` | 91 |

**核对命令**：

```sh
cd /mnt/e/MiniMax/XF
git show --name-status --format='%h' 2f8020a -- docs/ABI/   # 4 份改名（R099×2 / R098 / R076）
for n in abi abi-ptr family-name handle-outdepth typedef-prose; do \
  git cat-file -e HEAD:"docs/ABI/XF_0.1.0-$n.txt" 2>/dev/null \
    && echo "$n PRESENT" || echo "$n MISSING"; done   # 5 份全 MISSING
```

---

## 4. 条目定位规则（**路径映射之后 · 怎么找到那一条**）

### 4.1 现行基线的内部结构（**定位规则**，不含条目正文）

5 份现行基线**都是工具生成**（`--accept` 覆盖写），但**头部形态分两类**（**实测**）：

- **有生成器说明块**（**4 份**）：首行是 `# … 由 \`python3 tools/<x>.py --accept\` 生成；**请勿手工编辑**`。
- **无说明块**（**1 份**）：`docs/ABI/XF_0.2.0-abi.txt` —— `tools/abi.py --accept` 是 `baseline.write_text(cur)`（**直接写快照，不加头部**）⇒ **首行即 `# <公共头路径>` 分组标记**。

**共同结构**：

```
# <公共头路径>          ← 分组标记行（abi.txt：第 1 行起；其余 4 份：说明块之后）
<条目行> × N            ← 条目行，带**种类前缀**
```

| 现行基线 | 生成器 | 说明块行数 | 分组标记数 | 条目行前缀（**实测计数**）| 定位规则 |
|---|---|---:|---:|---|---|
| `docs/ABI/XF_0.2.0-abi.txt` | `tools/abi.py --accept` | 0 | 69 | `FL` 1262 · `EN` 501 · `FN` 450 | 按 `# <公共头路径>` 分组，组内按条目行**符号名** |
| `docs/ABI/XF_0.2.0-abi-ptr.txt` | `tools/abi_ptr.py --accept` | 6 | 35 | `P` 148 | 同上分组；组内按 `P <结构体>.<字段>` |
| `docs/ABI/XF_0.2.0-family-name.txt` | `tools/family_name.py --accept` | 13 | 0 | `R` 9 · `C` 1 | **无分组标记**；`C` 行 = 单行计数快照，`R` 行 = 消歧登记 |
| `docs/ABI/XF_0.2.0-handle-outdepth.txt` | `tools/handle_outdepth.py --accept` | 23 | 31 | `P` 53 · `R` 3 | 同上分组；组内按 `P <形参符号>` |
| `docs/ABI/XF_0.2.0-typedef-prose.txt` | `tools/typedef_prose.py --accept` | 16 | 19 | `P` 56 | 同上分组；组内按 `P <typedef 符号>` |

⇒ **定位步骤**：① 映射到现行路径（§3）→ ② 定位**公共头分组**（`# <路径>`）→ ③ 组内按**条目行的符号名**定位 ⇒ **不必依赖行号**（行号会漂，见 §4.2）。
⚠ **两处例外**：`abi.txt` **无说明块**（分组标记从第 1 行起）；`family-name.txt` **无分组标记**（只按 `C` / `R` 行定位）。

**核对命令**（可复算上表的每一列）：

```sh
cd /mnt/e/MiniMax/XF
for f in docs/ABI/XF_0.2.0-*.txt; do
  echo "=== $f ==="
  echo -n '  说明块行数 : '; grep '^#' "$f" | grep -vc '^# include/'
  echo -n '  分组标记数 : '; grep -c '^# include/' "$f"
  echo -n '  条目前缀   : '; grep -v '^#' "$f" | grep -oE '^[A-Za-z]+' | sort | uniq -c | tr '\n' ' '; echo
done
```

### 4.2 内容锚定法（**旧行号 → 现行行号** · 机械、不猜）

旧引用带 `:行号` 时，**旧行号不可直接沿用**：基线被改名后**又改过 5 次**（`2f8020a` 之后的 `3c0bd6f` / `4f6da37` / `907b1b1` / `3505de8` / `da881e8`）⇒ 行号必然漂。

**内容锚定法（可复算 · 无需人工判断）**：

1. 从**改名提交的父提交**取出旧文件的**那一行** ⇒ 这是**锚文本**；
2. 在**现行基线**里做**整行精确匹配**（`-F -x`）⇒ 命中行号 = 现行行号；
3. 命中数**必须 = 1**（唯一）⇒ 才算换算成功；命中 0 或 ≥2 ⇒ 记入 §7 模糊项，**不许猜**。

```sh
cd /mnt/e/MiniMax/XF
# 例：旧 docs/ABI/XF_0.1.0-abi.txt:2040  ⇒  取旧行 → 在现行基线整行精确匹配
git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt | sed -n '2040p' \
  | grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt
# 期望输出：2077:<锚文本>   （前缀行号 = 现行行号；命中恰好 1 行）
```

⇒ 该命令**不打印锚文本内容**到本表（本表禁抄条目正文）⇒ 读者自己跑一次即可自证。

### 4.3 已换算的带行号锚点（**全 3 个 · 逐一实测**）

| 旧锚点 | 现行锚点 | 锚文本在现行基线中唯一？ | 核对命令 |
|---|---|---|---|
| `docs/ABI/XF_0.1.0-abi.txt:2040` | `docs/ABI/XF_0.2.0-abi.txt:2077` | **是**（唯一命中 1 行）| `git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt | sed -n '2040p' | grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt` |
| `docs/ABI/XF_0.1.0-abi.txt:1927` | `docs/ABI/XF_0.2.0-abi.txt:1964` | **是**（唯一命中 1 行）| `git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt | sed -n '1927p' | grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt` |
| `docs/ABI/XF_0.1.0-typedef-prose.txt:95` | `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | **是**（唯一命中 1 行）| `git show 2f8020a^:docs/ABI/XF_0.1.0-typedef-prose.txt | sed -n '95p' | grep -n -F -x -f - docs/ABI/XF_0.2.0-typedef-prose.txt` |

---

## 5. 逐处清单（**全量** · 旧路径引用逐条）

下表**穷举**全仓（**跟踪文件** @ commit `658466c97db5ebd6dd0cbe427555a57fc22f4c15`）仍指向 `docs/ABI/XF_0.1.0-*` 的引用：**326 个 path-token / 316 行 / 27 份宿主文档**（按宿主分组，组内按行号升序）。

⚠ **行号口径 = 钉住的 commit** ⇒ 本表的「宿主文件:行」在**该 commit** 上成立；宿主文件后续若被改写，行号可能漂移（**引用文本**列给出上下文，便于重新定位）。

「**引用文本**」列给出 token 所在的**上下文片段**（token 用 `«»` 标出，前后各截 62 字符）；整行原文用 §8 **V0** 的命令复现。

「**定位**」列：旧引用带 `:行号` 时给出换算结果（§4.3）；`—` = 该引用**只指路径、不指行**。

| # | 宿主文件 | 行 | 旧路径（token） | 现行路径 | 定位 | 引用文本（片段） |
|---|---|---|---|---|---|---|
| | **`docs/DEFECTS/evidence/line_ref_0_1_0_batch.md`**（193 处）| | | | | |
| 1 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | # `«docs/ABI/XF_0.1.0-»*` 残留引用 · B 类逐处判定与改写方案 |
| 2 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 23 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | \| **0.1.0 基线的下落** \| **不是被删除，是被改名**（`2f8020a`）⇒ `«docs/ABI/XF_0.1.0-»*` 在 HEAD **5 份全 MISSING** \| |
| 3 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 37 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | 队列项标题「订正：`«docs/ABI/XF_0.1.0-»*` 的 B 类扑空引用 56 处」**有歧义**，本件据上游 §4.3 把它确定为： |
| 4 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 39 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | > **对象 = 全仓范围内「指向 `«docs/ABI/XF_0.1.0-»*` 路径族」的残留引用**（引用出现在**别的文档**里）。 |
| 5 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 41 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | **理由（实测）**：`«docs/ABI/XF_0.1.0-»*` 这 5 份文件在 HEAD **已被改名**，**不在仓内** ⇒ |
| 6 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 42 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | 「`«docs/ABI/XF_0.1.0-»*` **内部**的跨文档行号引用」这个读法**在 HEAD 无对象** |
| 7 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 43 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | （`git cat-file -e HEAD:«docs/ABI/XF_0.1.0-abi.txt»` ⇒ **MISSING**，5 份全 MISSING）。 |
| 8 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 53 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | ⇒ `2f8020a` 的 `R099 / R098 / R076` 三行 = **改名**（`«docs/ABI/XF_0.1.0-»*.txt` → `docs/ABI/XF_0.2.0-*.txt`）， |
| 9 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 56 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | ⚠ **例外（实测）**：`«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过** |
| 10 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 57 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | （`git log --all --oneline -- '«docs/ABI/XF_0.1.0-handle-outdepth.txt»'` ⇒ **空**； |
| 11 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 69 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | \| **口径1** \| 含 `«docs/ABI/XF_0.1.0»` 的**行**数 \| `git grep -n 'docs/ABI/XF_0\.1\.0' HEAD -- . \\| wc… |
| 12 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 70 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | \| **口径2** \| `«docs/ABI/XF_0.1.0»<token>` **path-token 出现次数** \| `git grep -o 'docs/ABI/XF_0\.1\… |
| 13 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 192 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …f_anchor_policy.md` \| **1** \| — \| **A** \| `:523`「其余多为**真悬空**（`«docs/ABI/XF_0.1.0-abi.txt»` —— 裁定 190 裁定 ⑥ 的「**被改名**」旧基线）」⇒ **普查结果表内** ⇒ 逐字引用 ⇒ 不改 \| |
| 14 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 193 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …ver_fanout_compat_header.md` \| **1** \| — \| **B** \| `:91` 句中的 `«docs/ABI/XF_0.1.0-»*` 是**路径族通配**（讨论上游报告的分类对象）⇒ 不是指针 ⇒ 处置 = **N 不改** \| |
| 15 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 207 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …出现次数 · **时点**：commit `61061d0`（`git rev-parse HEAD`）· **范围**：`«docs/ABI/XF_0.1.0»*` 残留引用的全部宿主文档（见 §2 普查）。 |
| 16 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 216 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 17 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 220 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |           "«docs/ABI/XF_0.1.0-abi.txt»" |
| 18 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 237 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 19 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 241 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |           "«docs/ABI/XF_0.1.0-abi.txt»" |
| 20 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 258 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 21 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 262 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |           "«docs/ABI/XF_0.1.0-abi.txt»" |
| 22 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 279 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 23 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 283 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |           "«docs/ABI/XF_0.1.0-abi.txt»", |
| 24 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 300 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 25 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 304 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |           "«docs/ABI/XF_0.1.0-abi.txt»", |
| 26 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 321 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»` |
| 27 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 325 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — |           "«docs/ABI/XF_0.1.0-abi-ptr.txt»", |
| 28 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 342 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»` |
| 29 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 346 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …026-10-20 负责人，D-10 裁定 75）**：新门禁 tools/abi_ptr.py（728 行）+ 首期基线 «docs/ABI/XF_0.1.0-abi-ptr.txt»（**140 条槽位 / 48 结构体 / 63 头**）+ 反例自测 tests/Unit/Gate/TestAbiPtr… |
| 30 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 355 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …026-10-20 负责人，D-10 裁定 75）**：新门禁 tools/abi_ptr.py（728 行）+ 首期基线 «docs/ABI/XF_0.1.0-abi-ptr.txt»（**140 条槽位 / 48 结构体 / 63 头**）+ 反例自测 tests/Unit/Gate/TestAbiPtr… |
| 31 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 363 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 32 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 367 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — |           "«docs/ABI/XF_0.1.0-typedef-prose.txt»" |
| 33 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 384 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 34 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 388 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | … 未知码判为内核失败（不猜）。 ⚠ **裁定 90 追加的强制前置**：回调 typedef 的 `@return` 被 `«docs/ABI/XF_0.1.0-typedef-prose.txt»` 以 **P 行（契约级）**冻结 ⇒ 抽 `XF_MATH_NO_CONVERGE`（裁定 79 D0）会触发 **TP… |
| 35 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 391 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **处置**：**R1 改指（纯路径等长替换）** —— notes 里的**事实前提**（「被 `«docs/ABI/XF_0.1.0-typedef-prose.txt»` 以 P 行（契约级）冻结」）⇒ 该 P 行在 0.2.0 仍在（`:89` 逐字相同）⇒ 事实对 0.2.0 仍成立 ⇒… |
| 36 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 405 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-family-name.txt»` |
| 37 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 409 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — |           "«docs/ABI/XF_0.1.0-family-name.txt»", |
| 38 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 426 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-handle-outdepth.txt»` |
| 39 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 430 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — |           "«docs/ABI/XF_0.1.0-handle-outdepth.txt»" |
| 40 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 447 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-»` |
| 41 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 451 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …优先 · 读者直接扑空**）：全仓 **171 处**头文件行号引用指向**不存在**的位置 —— 旧 ABI 基线路径 `«docs/ABI/XF_0.1.0-»*.txt`（**27** 处 · 已被 0.2.0 取代）+ **行号越界 29** + `Stub.cpp` **同名路… |
| 42 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 460 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …优先 · 读者直接扑空**）：全仓 **171 处**头文件行号引用指向**不存在**的位置 —— 旧 ABI 基线路径 `«docs/ABI/XF_0.1.0-»*.txt`（**27** 处 · 已被 0.2.0 取代）+ **行号越界 29** + `Stub.cpp` **同名路… |
| 43 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 468 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-»` |
| 44 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 472 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — |         "title": "订正：`«docs/ABI/XF_0.1.0-»*` 的 **B 类扑空引用 56 处**（D 轴未命中 ⇒ 读者按它去查必然扑空 ⇒ 该改）⇒ 逐处改指现行基线；⚠ **… |
| 45 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 481 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — |         "title": "订正：`«docs/ABI/XF_0.1.0-»*` 的 **B 类扑空引用 56 处**（D 轴未命中 ⇒ 读者按它去查必然扑空 ⇒ 该改）⇒ 逐处改指现行基线；⚠ **… |
| 46 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 489 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 47 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 493 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   内部符号进公共头会进 ABI 快照（`«docs/ABI/XF_0.1.0-abi.txt»`），等于把 L2 的 |
| 48 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 496 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **处置**：**R1 改指（纯路径等长替换）** —— 「内部符号进公共头会进 ABI 快照（`«docs/ABI/XF_0.1.0-abi.txt»`）」= **关联章节式**路径 ⇒ 改指（等长）；事实（内部符号进快照）对 0.2.0 仍成立 |
| 49 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 510 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 50 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 514 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（2466 条）**已入库打 tag** ⇒ |
| 51 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 517 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **处置**：**N 不改** —— **裁定台账原文**（「ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（2466 条）**已入库打 tag**」）⇒ 裁定 190 ③ 已裁「裁定原文不可改 ⇒ 方案甲（保留旧路径可解析性 +… |
| 52 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 523 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（2466 条）**已入库打 tag** ⇒ |
| 53 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 531 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 54 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 535 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |        `«docs/ABI/XF_0.1.0-abi.txt»`（0.1.0 **尚未发布** ⇒ 同 minor 内重新基线是 |
| 55 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 544 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |        `«docs/ABI/XF_0.1.0-abi.txt»`（0.1.0 **尚未发布** ⇒ 同 minor 内重新基线是 |
| 56 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 552 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 57 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 556 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   `«docs/ABI/XF_0.1.0-abi.txt»`（重基线）；ADR-0016；裁定 163、裁定 164、裁定 166。 |
| 58 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 565 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   `«docs/ABI/XF_0.1.0-abi.txt»`（重基线）；ADR-0016；裁定 163、裁定 164、裁定 166。 |
| 59 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 573 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 60 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 577 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |        只重生成 `«docs/ABI/XF_0.1.0-abi.txt»`；0.1.0 未发布 ⇒ 同 minor 内重基线是 |
| 61 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 586 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |        只重生成 `«docs/ABI/XF_0.1.0-abi.txt»`；0.1.0 未发布 ⇒ 同 minor 内重基线是 |
| 62 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 594 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 63 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 598 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   `«docs/ABI/XF_0.1.0-abi.txt»`（2536 条）；`include/XF/XF.h:40-43`； |
| 64 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 607 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   `«docs/ABI/XF_0.1.0-abi.txt»`（2536 条）；`include/XF/XF.h:40-43`； |
| 65 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 615 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 66 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 619 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `tools/depscan.py:50/109-114` · `tools/abi.py`（`FIELD_RE`）· `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `txt/XF/02_分层架构与数据流.md §6.1`。 |
| 67 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 628 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `tools/depscan.py:50/109-114` · `tools/abi.py`（`FIELD_RE`）· `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `txt/XF/02_分层架构与数据流.md §6.1`。 |
| 68 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 636 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 69 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 640 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   **关联章节**：`tools/abi.py`（`FIELD_RE`）· `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `include/XF/Core/Handle.h` · `docs/DEFECTS/evidence… |
| 70 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 649 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   **关联章节**：`tools/abi.py`（`FIELD_RE`）· `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `include/XF/Core/Handle.h` · `docs/DEFECTS/evidence… |
| 71 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 657 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 72 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 661 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …gence/{Convergence.cpp, Stub.cpp}`（`XfSolver_AskFault` 仍是桩）· `«docs/ABI/XF_0.1.0-abi.txt»`（7 个承载符号）· `include/XF/Solver/{Optimization.h, Spectral.h, He… |
| 73 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 670 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …gence/{Convergence.cpp, Stub.cpp}`（`XfSolver_AskFault` 仍是桩）· `«docs/ABI/XF_0.1.0-abi.txt»`（7 个承载符号）· `include/XF/Solver/{Optimization.h, Spectral.h, He… |
| 74 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 678 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»` |
| 75 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 682 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | … **报出来源**：`GATE-ABI-PTR-FIX` 组员交稿（`tools/abi_ptr.py` 728 行 · `«docs/ABI/XF_0.1.0-abi-ptr.txt»` 179 行 · `tests/Unit/Gate/TestAbiPtr.py` 396 行 · **主快照与 G5 工具… |
| 76 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 691 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | … **报出来源**：`GATE-ABI-PTR-FIX` 组员交稿（`tools/abi_ptr.py` 728 行 · `«docs/ABI/XF_0.1.0-abi-ptr.txt»` 179 行 · `tests/Unit/Gate/TestAbiPtr.py` 396 行 · **主快照与 G5 工具… |
| 77 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 699 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 78 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 703 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |     - **主快照零重基线**（负责人核实 `git diff HEAD -- tools/abi.py «docs/ABI/XF_0.1.0-abi.txt»` 为空）⇒ `abi.py --check` 仍「快照一致（版本 0.1.0，**2541 条**）」⇒ **0.1.0 … |
| 79 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 712 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |     - **主快照零重基线**（负责人核实 `git diff HEAD -- tools/abi.py «docs/ABI/XF_0.1.0-abi.txt»` 为空）⇒ `abi.py --check` 仍「快照一致（版本 0.1.0，**2541 条**）」⇒ **0.1.0 … |
| 80 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 720 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»` |
| 81 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 724 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — |   **关联章节**：`tools/abi_ptr.py` · `«docs/ABI/XF_0.1.0-abi-ptr.txt»`（140 条槽位）· `tests/Unit/Gate/TestAbiPtr.py`（反例自测）· `tools/abi.… |
| 82 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 733 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — |   **关联章节**：`tools/abi_ptr.py` · `«docs/ABI/XF_0.1.0-abi-ptr.txt»`（140 条槽位）· `tests/Unit/Gate/TestAbiPtr.py`（反例自测）· `tools/abi.… |
| 83 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 741 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 84 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 745 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …/typedef_prose.py` + `tests/Unit/Gate/TestTypedefProse.py` + `«docs/ABI/XF_0.1.0-typedef-prose.txt»` · **零改动既有文件**）。 |
| 85 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 754 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …/typedef_prose.py` + `tests/Unit/Gate/TestTypedefProse.py` + `«docs/ABI/XF_0.1.0-typedef-prose.txt»` · **零改动既有文件**）。 |
| 86 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 762 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 87 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 766 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …39 个 / 对账承诺码 72 个**；自测 ⇒ **asserts=45 failed=0**；基线 **95 行**；`«docs/ABI/XF_0.1.0-abi.txt»` 与 `-abi-ptr.txt` 的 md5 **未变**（既有快照零改动）⇒ 与 G5 / G5-ptr **互补**… |
| 88 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 775 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …39 个 / 对账承诺码 72 个**；自测 ⇒ **asserts=45 failed=0**；基线 **95 行**；`«docs/ABI/XF_0.1.0-abi.txt»` 与 `-abi-ptr.txt` 的 md5 **未变**（既有快照零改动）⇒ 与 G5 / G5-ptr **互补**… |
| 89 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 783 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 90 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 787 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …/typedef_prose.py` · `tests/Unit/Gate/TestTypedefProse.py` · `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（95 行）· `tools/prose_matrix_check.py`（G15 · `DECL_RE` / `ENTR… |
| 91 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 796 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …/typedef_prose.py` · `tests/Unit/Gate/TestTypedefProse.py` · `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（95 行）· `tools/prose_matrix_check.py`（G15 · `DECL_RE` / `ENTR… |
| 92 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 804 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 93 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 808 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …的一条（必须写进裁定 —— 它反过来印证了裁定 83 的新门禁）**：回调 typedef 的 `@return` 已被 `«docs/ABI/XF_0.1.0-typedef-prose.txt»` 以 **P 行（契约级）**冻结 ⇒ ⇒ **裁定 79 D0 的「抽掉 `XF_MATH_NO_CONVERGE`」会… |
| 94 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 817 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …的一条（必须写进裁定 —— 它反过来印证了裁定 83 的新门禁）**：回调 typedef 的 `@return` 已被 `«docs/ABI/XF_0.1.0-typedef-prose.txt»` 以 **P 行（契约级）**冻结 ⇒ ⇒ **裁定 79 D0 的「抽掉 `XF_MATH_NO_CONVERGE`」会… |
| 95 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 825 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 96 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 829 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …**强制前置**：`COUPLED-CALLBACK-NEWCTX`（裁定 79 走乙的实现批次）**必须同批重基线** `«docs/ABI/XF_0.1.0-typedef-prose.txt»` ⇒ 记入该项的验收前置。 |
| 97 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 838 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …**强制前置**：`COUPLED-CALLBACK-NEWCTX`（裁定 79 走乙的实现批次）**必须同批重基线** `«docs/ABI/XF_0.1.0-typedef-prose.txt»` ⇒ 记入该项的验收前置。 |
| 98 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 846 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-typedef-prose.txt»` |
| 99 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 850 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …de/XF/Solver/Fault.h`（步级槽）· `include/XF/Solver/LayerCtx.h` · `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（P 行契约级冻结）· `tools/{prose_matrix_check,matrix_geom,failmatrix… |
| 100 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 859 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …de/XF/Solver/Fault.h`（步级槽）· `include/XF/Solver/LayerCtx.h` · `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（P 行契约级冻结）· `tools/{prose_matrix_check,matrix_geom,failmatrix… |
| 101 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 867 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 102 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 871 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `tools/abi.py`（`SIG_RE` / `FIELD_RE`）· `tools/abi_ptr.py` · `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `docs/DEFECTS/D-10-dense-rulings.md` 裁定 68 / 裁定 75。 |
| 103 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 880 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `tools/abi.py`（`SIG_RE` / `FIELD_RE`）· `tools/abi_ptr.py` · `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `docs/DEFECTS/D-10-dense-rulings.md` 裁定 68 / 裁定 75。 |
| 104 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 888 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-family-name.txt»` |
| 105 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 892 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …ools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `«docs/ABI/XF_0.1.0-family-name.txt»`（含 9 条消歧登记）· **零改动既有文件**）。 |
| 106 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 901 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …ools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `«docs/ABI/XF_0.1.0-family-name.txt»`（含 9 条消歧登记）· **零改动既有文件**）。 |
| 107 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 909 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-family-name.txt»` |
| 108 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 913 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …me.py` · `docs/DEFECTS/evidence/family_name_list.md`（836 行）· `«docs/ABI/XF_0.1.0-family-name.txt»`（含 9 条 R 行登记）· `tools/prose_matrix_check.py`（G15 · **不得**并入）·… |
| 109 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 922 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …me.py` · `docs/DEFECTS/evidence/family_name_list.md`（836 行）· `«docs/ABI/XF_0.1.0-family-name.txt»`（含 9 条 R 行登记）· `tools/prose_matrix_check.py`（G15 · **不得**并入）·… |
| 110 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 930 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-»` |
| 111 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 934 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — |   - **✅ 裁定 ②（**四类**扑空，各有正解）**：**A1** 文件不存在（**27** 处 · 旧 `«docs/ABI/XF_0.1.0-»*` 基线已被 `0.2.0` 取代 ⇒ ⇒ 改指 `0.2.0` 的**真行号**）· **A2** 行号越界（该行在自述… |
| 112 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 943 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — |   - **✅ 裁定 ②（**四类**扑空，各有正解）**：**A1** 文件不存在（**27** 处 · 旧 `«docs/ABI/XF_0.1.0-»*` 基线已被 `0.2.0` 取代 ⇒ ⇒ 改指 `0.2.0` 的**真行号**）· **A2** 行号越界（该行在自述… |
| 113 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 951 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0»` |
| 114 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 955 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …实测推翻了后半句** ⇒ ⇒ 口径澄清：我原记的 **92** 是 `XF_0.1.0-` **前缀**口径；复核用的是 `«docs/ABI/XF_0.1.0»` **全路径**口径 ⇒ 实测 **113 行 / 116 个 path-token / 26 份宿主文档** ⇒ ⇒ ⇒… |
| 115 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 964 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …实测推翻了后半句** ⇒ ⇒ 口径澄清：我原记的 **92** 是 `XF_0.1.0-` **前缀**口径；复核用的是 `«docs/ABI/XF_0.1.0»` **全路径**口径 ⇒ 实测 **113 行 / 116 个 path-token / 26 份宿主文档** ⇒ ⇒ ⇒… |
| 116 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 972 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0»` |
| 117 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 976 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …的）**：① **「92 处」口径不准** ⇒ 复核实测是 **113 行 / 116 token / 26 份文档**（`«docs/ABI/XF_0.1.0»` **全路径**口径）⇒ ⇒ 我原记的 **92** 是 `XF_0.1.0-` **前缀**口径 ⇒ ⇒ **两个数各自… |
| 118 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 985 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …的）**：① **「92 处」口径不准** ⇒ 复核实测是 **113 行 / 116 token / 26 份文档**（`«docs/ABI/XF_0.1.0»` **全路径**口径）⇒ ⇒ 我原记的 **92** 是 `XF_0.1.0-` **前缀**口径 ⇒ ⇒ **两个数各自… |
| 119 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 993 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 120 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 997 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |      ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（**2466 条**，已入库打 tag）**已经存在** |
| 121 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1006 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |      ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（**2466 条**，已入库打 tag）**已经存在** |
| 122 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1014 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 123 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1018 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - ABI：`«docs/ABI/XF_0.1.0-abi.txt»` **只增不改**；`Precond.h` 的 vtable 追加末尾槽 |
| 124 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1027 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - ABI：`«docs/ABI/XF_0.1.0-abi.txt»` **只增不改**；`Precond.h` 的 vtable 追加末尾槽 |
| 125 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1035 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»` |
| 126 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1039 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestAnalysis.cpp`、`«docs/ABI/XF_0.1.0-abi-ptr.txt»`、`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`、`tools/a… |
| 127 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1042 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **处置**：**N 不改** —— 「工作树中另有他人在途改动（… `«docs/ABI/XF_0.1.0-abi-ptr.txt»` …）」= **工作树状态的逐字快照**（当时确有该未跟踪文件）⇒ 历史归档 ⇒ 不改 |
| 128 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1048 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestAnalysis.cpp`、`«docs/ABI/XF_0.1.0-abi-ptr.txt»`、`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`、`tools/a… |
| 129 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1056 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 130 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1060 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |     \| 当前基线 \| `«docs/ABI/XF_0.1.0-abi.txt»` = **2541 行** = 63 头注释行 + **FN 435** + **EN 478** + **FL 1178… |
| 131 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1077 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»` |
| 132 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1081 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …G5-ptr** \| `tools/abi_ptr.py` \| 覆盖**结构体指针字段**的存在性/序号/指针类别（基线 `«docs/ABI/XF_0.1.0-abi-ptr.txt»` 179 行） \| 工具头注自述「**不记**标量字段的类型/宽度」「**不记**回调 typedef 的签名」 \| |
| 133 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1098 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi-ptr.txt»`、`docs/ABI/XF_0.1.0-abi.txt` |
| 134 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1098 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`docs/ABI/XF_0.1.0-abi-ptr.txt`、`«docs/ABI/XF_0.1.0-abi.txt»` |
| 135 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1102 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - **门禁基线**：`«docs/ABI/XF_0.1.0-abi.txt»`（2541 行，只读统计）· `docs/ABI/XF_0.1.0-abi-ptr.txt`（179 行）。 |
| 136 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1102 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — |   - **门禁基线**：`docs/ABI/XF_0.1.0-abi.txt`（2541 行，只读统计）· `«docs/ABI/XF_0.1.0-abi-ptr.txt»`（179 行）。 |
| 137 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1119 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-family-name.txt»` |
| 138 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1123 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — |     ` M tests/Unit/Linalg/TestPrecondAmg.cpp` · `?? «docs/ABI/XF_0.1.0-family-name.txt»` · |
| 139 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1126 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | - **处置**：**N 不改** —— `git status` 的**逐字输出**（`?? «docs/ABI/XF_0.1.0-family-name.txt»`）⇒ 逐字内容引用（裁定 199 ③②：只许保留原文 + 旁注，且失配本身是考古线索）⇒ 不改 |
| 140 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1132 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — |     ` M tests/Unit/Linalg/TestPrecondAmg.cpp` · `?? «docs/ABI/XF_0.1.0-family-name.txt»` · |
| 141 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1140 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 142 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1144 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …`2495 → 2521`、纯新增 26、0 删除 \| `04:110`、`19:88`、ADR-0031:1486 \| `«docs/ABI/XF_0.1.0-abi.txt»` 实测 **2521** 行 \| ✅ \| |
| 143 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1153 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …`2495 → 2521`、纯新增 26、0 删除 \| `04:110`、`19:88`、ADR-0031:1486 \| `«docs/ABI/XF_0.1.0-abi.txt»` 实测 **2521** 行 \| ✅ \| |
| 144 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1161 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 145 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1165 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - `XfMat_Solve` 是**已冻结**签名（ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»` 已含该行）⇒ 改它 = **破坏性 ABI 变更** ❌； |
| 146 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1182 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 147 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1186 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - `«docs/ABI/XF_0.1.0-abi.txt»`（`XfMat_Solve`/`XfMat_Factorize` 已在快照内 ⇒ 改签名 = 破坏性变更）； |
| 148 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1203 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 149 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1207 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   > \| R9 \| `«docs/ABI/XF_0.1.0-abi.txt»` \| 核实 ABI 基线的行数与**记法**（`FN`/`EN`/`FL`；`typedef` 记 0 行）—— 否则各方… |
| 150 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1210 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **处置**：**R1 改指（纯路径等长替换）** —— R9 表行「`«docs/ABI/XF_0.1.0-abi.txt»` \| 核实 ABI 基线的行数与**记法**」= **关联章节式** ⇒ 改指（等长） |
| 151 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1224 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 152 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1228 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - **ABI 快照记法**：`«docs/ABI/XF_0.1.0-abi.txt»` 共 **2536** 行（`wc -l`），其中 `FN` 行 **433** 条、`FL` 行 **1176** 条；… |
| 153 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1237 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - **ABI 快照记法**（**0.1.0 快照** · 当时实测）：`«docs/ABI/XF_0.1.0-abi.txt»` 共 **2536** 行（`wc -l`），其中 `FN` 行 **433** 条、`FL` 行 **1176** 条；… |
| 154 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1245 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 155 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1249 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …`0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 167③）⇒ **须重基线** `«docs/ABI/XF_0.1.0-abi.txt»`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为… |
| 156 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1252 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **处置**：**R3 保留原值 + 就地旁注** —— 「**须重基线** `«docs/ABI/XF_0.1.0-abi.txt»`（2536 → 2554，**推断**）」= 历史计划文本（推断值）⇒ 保留原值 + 就地旁注现基线。⚠ 该行被 `rul… |
| 157 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1258 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …`0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 167③）⇒ **须重基线** `«docs/ABI/XF_0.1.0-abi.txt»`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为… |
| 158 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1266 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 159 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1270 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   \| ABI 基线 \| `«docs/ABI/XF_0.1.0-abi.txt»`（2536 行；`FN` 433 / `FL` 1176 / `typedef` 0） \| |
| 160 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1279 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   \| ABI 基线 \| `«docs/ABI/XF_0.1.0-abi.txt»`（2536 行；`FN` 433 / `FL` 1176 / `typedef` 0）· ⚠ **0.1.0 快照** ·… |
| 161 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1287 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 162 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1291 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |      ⇒ 实测：这 6 个符号**全部已在 ABI 基线内**（`«docs/ABI/XF_0.1.0-abi.txt»`：`XfFaultCtx_Init` / `ReportVerdict` / `AskFaultCtx` / `AskVe… |
| 163 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1308 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 164 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1312 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   \| `«docs/ABI/XF_0.1.0-abi.txt»` \| 核实 6 个关键符号**是否已在 ABI 基线内**（零变化结论的依据） \| grep \| |
| 165 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1329 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-»` |
| 166 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1333 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …4.3 A/B 分类与本单口径的重叠**（`abi_enum_comment_stale_refs.md` §4.3 是 `«docs/ABI/XF_0.1.0-»*` 路径族的分类，**不是** Solver 头路径族；**可复用的是它的 D 轴判据，不是它的名单**）： |
| 167 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1336 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | - **处置**：**N 不改** —— 句中的 `«docs/ABI/XF_0.1.0-»*` 是**路径族通配**（讨论上游报告的分类对象）⇒ 不是读者会打开的指针 ⇒ 不改 |
| 168 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1342 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …4.3 A/B 分类与本单口径的重叠**（`abi_enum_comment_stale_refs.md` §4.3 是 `«docs/ABI/XF_0.1.0-»*` 路径族的分类，**不是** Solver 头路径族；**可复用的是它的 D 轴判据，不是它的名单**）： |
| 169 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1350 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 170 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1354 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - 代价：① 触及 L0 公共头 ⇒ **ABI 快照变更**（`«docs/ABI/XF_0.1.0-abi.txt»`）， |
| 171 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1363 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - 代价：① 触及 L0 公共头 ⇒ **ABI 快照变更**（`«docs/ABI/XF_0.1.0-abi.txt»`）， |
| 172 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1371 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 173 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1375 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   \| ABI \| `«docs/ABI/XF_0.1.0-abi.txt»` 2461 → **2466 条**，**只增不改**（既有条目逐字未动） \| |
| 174 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1384 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   \| ABI \| `«docs/ABI/XF_0.1.0-abi.txt»` 2461 → **2466 条**，**只增不改**（既有条目逐字未动） \| |
| 175 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1392 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 176 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1396 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   2. ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（已入库打 tag）**已经存在** |
| 177 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1405 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   2. ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（已入库打 tag）**已经存在** |
| 178 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1413 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **被引（逐字）**：`«docs/ABI/XF_0.1.0-abi.txt»` |
| 179 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1417 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   > ⇒ ⚠ **订正（2026-10-22，实测）**：原句指的 `«docs/ABI/XF_0.1.0-abi.txt»` |
| 180 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1420 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …处置**：**N 不改** —— 该行**已自带订正旁注**（「⚠ **订正（2026-10-22，实测）**：原句指的 `«docs/ABI/XF_0.1.0-abi.txt»`」）⇒ 已指路 ⇒ 不改 |
| 181 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1426 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   > ⇒ ⚠ **订正（2026-10-22，实测）**：原句指的 `«docs/ABI/XF_0.1.0-abi.txt»` |
| 182 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1462 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …ECTS/evidence/family_name_list.md`（5 处） \| 宿主自述基准 `babc3b7` 处，`«docs/ABI/XF_0.1.0-family-name.txt»` **不存在**（该文件由 `2450481` 才创建）⇒ 写下时就错 \| `git cat-file -e babc3b… |
| 183 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1462 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …ECTS/evidence/family_name_list.md`（5 处） \| 宿主自述基准 `babc3b7` 处，`«docs/ABI/XF_0.1.0-family-name.txt»` **不存在**（该文件由 `2450481` 才创建）⇒ 写下时就错 \| `git cat-file -e babc3b… |
| 184 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1463 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `docs/BACKLOG/queue.json:3768` \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过**（`60b4975` 新增的是 0.2.0 版）⇒ 写下时就错 \| `git log --all --… |
| 185 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1463 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `docs/BACKLOG/queue.json:3768` \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过**（`60b4975` 新增的是 0.2.0 版）⇒ 写下时就错 \| `git log --all --… |
| 186 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1469 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | ### 7.1 `«docs/ABI/XF_0.1.0-»*` 本身是否被按行号引用？ |
| 187 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1475 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | \| `docs/DEFECTS/evidence/callback_fault_outlet.md:50` \| `«docs/ABI/XF_0.1.0-abi.txt»:2040` \| A（已由裁定 189 订正 ⇒ HEAD 实为 `XF_0.2.0-abi.txt:2077`） \| |
| 188 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1477 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | \| `docs/DEFECTS/evidence/coupled_partial_field.md:23` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| A（已订正 ⇒ HEAD 实为 `XF_0.2.0-typedef-prose.txt:89`） \| |
| 189 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1479 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:1927` → `docs/ABI/XF_0.2.0-abi.txt:1964` | \| `docs/DEFECTS/evidence/solver_fault_outlet.md:64` \| `«docs/ABI/XF_0.1.0-abi.txt»:1927`（+ 裸 `:2015` / `:2032`） \| A（已订正 ⇒ HEAD 实为 `XF_0.2.0-abi.… |
| 190 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1600 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | > （`        "«docs/ABI/XF_0.1.0-abi.txt»"` 在该文件里出现 **3 次 / 2 次 / 2 次**）⇒ |
| 191 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1708 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | \| **Q3** \| 裁定 190 ③ 的**方案甲**要求「**保留旧路径可解析性**」—— 这在文档层意味着**保留 `«docs/ABI/XF_0.1.0-»*` 的可解析性**（如在 `docs/ABI/` 留一份指路文件 / 软链） \| **本件只出「对照表」，不落「可解析性」… |
| 192 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1779 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | ⚠ `«docs/ABI/XF_0.1.0-abi.txt»` **已不在仓内**（施工脚本实测断言：**存在即中止**）⇒ R3 旁注中「已不在仓内」的前提成立。 |
| 193 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md` | 1788 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | \| 残留 `«docs/ABI/XF_0.1.0»`（行 / 出现次数） \| `D-04` **1→0 / 1→0** · `l2` **2→0 / 2→0** · `l8_… |
| | **`docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md`**（28 处）| | | | | |
| 194 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 278 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | ## 4. 裁定 184 ⑤ 的 D 轴反向复核 + `«docs/ABI/XF_0.1.0-»*` 残留引用分类（登记项 `DOC-LINE-REF-DAXIS-RECHECK`） |
| 195 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 321 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | \| `«docs/ABI/XF_0.1.0-»*.txt` **不是被删除，是被改名**为 `XF_0.2.0-*.txt` \| 改名提交 `2f8020a`（历史序第 … |
| 196 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 322 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …86d4e` 处 `git cat-file -e` ⇒ EXIST \| `git cat-file -e 11e3403:«docs/ABI/XF_0.1.0-abi.txt»` \| |
| 197 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 323 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过** \| `git log --all -- 'docs/ABI/XF_0.1.0-handle-outd… |
| 198 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 323 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过** \| `git log --all -- 'docs/ABI/XF_0.1.0-handle-outd… |
| 199 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 323 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过** \| `git log --all -- 'docs/ABI/XF_0.1.0-handle-outd… |
| 200 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 324 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | \| `«docs/ABI/XF_0.1.0-family-name.txt»` 在 `babc3b7` 处**不存在** \| MISSING（该文件由 `2450481` 才创建） \| `git ca… |
| 201 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 324 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | \| `«docs/ABI/XF_0.1.0-family-name.txt»` 在 `babc3b7` 处**不存在** \| MISSING（该文件由 `2450481` 才创建） \| `git ca… |
| 202 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 436 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | ### 4.3 第 3 段 · `«docs/ABI/XF_0.1.0-»*` 残留引用分类（**只分类，不订正**） |
| 203 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 442 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | \| 含 `«docs/ABI/XF_0.1.0»` 的**行** \| **113** \| `git grep -n 'docs/ABI/XF_0\.1\.0' HEAD -… |
| 204 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 443 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | \| `«docs/ABI/XF_0.1.0»*` **path-token 出现次数** \| **116** \| `git grep -o 'docs/ABI/XF_0… |
| 205 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 448 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | 差异成因**待负责人裁定**（本组员不代裁）；可能的口径有：「只数 `«docs/ABI/XF_0.1.0-abi.txt»` 一个目标」= **80**、 |
| 206 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 455 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| `«docs/ABI/XF_0.1.0-abi.txt»` \| **80** \| |
| 207 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 456 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»` \| **20** \| |
| 208 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 457 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | \| `«docs/ABI/XF_0.1.0-abi-ptr.txt»` \| **8** \| |
| 209 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 458 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | \| `«docs/ABI/XF_0.1.0-family-name.txt»` \| **6** \| |
| 210 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 459 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` \| **1** \| |
| 211 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 460 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | \| 裸 `«docs/ABI/XF_0.1.0-»`（前缀截断，`queue.json:5859`） \| **1** \| |
| 212 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 493 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …/DEFECTS/D-10-dense-rulings.md` \| 19 \| 全在**裁定原文**内（如 `:1351`「`«docs/ABI/XF_0.1.0-abi.txt»`（0.1.0 **尚未发布** ⇒ 同 minor 内重新基线是…」、`:1392`、`:1443`、`:1830`、`:… |
| 213 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 494 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | … 里的历史事实陈述（`:3275` `:3634`）；**1 处**是登记条目本身（`:5859`「旧 ABI 基线路径 `«docs/ABI/XF_0.1.0-»*.txt`（**27** 处 · 已被 0.2.0 取代）」） \| D 轴未命中（队列无文档级基准声明）⇒ 按字面口径落 … |
| 214 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 496 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `docs/DEFECTS/evidence/l8_ctx_source_design.md` \| 4 \| 「须重基线 `«docs/ABI/XF_0.1.0-abi.txt»`（2536 → **2554**）」等 ⇒ 按它去重基线**找不到文件** \| D 轴未命中 \| |
| 215 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 513 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | \| `docs/DEFECTS/evidence/coupled_partial_field.md:23` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| 跳到该行 ⇒ **文件不存在** \| |
| 216 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 517 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | \| `docs/DEFECTS/evidence/callback_fault_outlet.md:50` \| `«docs/ABI/XF_0.1.0-abi.txt»:2040` \| 同上 \| |
| 217 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 519 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:1927` → `docs/ABI/XF_0.2.0-abi.txt:1964` | \| `docs/DEFECTS/evidence/solver_fault_outlet.md:64` \| `«docs/ABI/XF_0.1.0-abi.txt»:1927` \| 同上 \| |
| 218 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 527 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `docs/BACKLOG/queue.json:3768` \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过**（`60b4975` 新增的是 `XF_0.2.0-handle-outdepth.txt`）⇒ 写下… |
| 219 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 527 | `docs/ABI/XF_0.1.0-handle-outdepth.txt` | `docs/ABI/XF_0.2.0-handle-outdepth.txt` | — | \| `docs/BACKLOG/queue.json:3768` \| `«docs/ABI/XF_0.1.0-handle-outdepth.txt»` **从未存在过**（`60b4975` 新增的是 `XF_0.2.0-handle-outdepth.txt`）⇒ 写下… |
| 220 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 528 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …y-name.txt` **不存在**（`2450481` 才创建） \| `git cat-file -e babc3b7:«docs/ABI/XF_0.1.0-family-name.txt»` ⇒ MISSING \| |
| 221 | `docs/DEFECTS/evidence/abi_enum_comment_stale_refs.md` | 529 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …XF_0.1.0-abi.txt` 里核对（**本组员未核** ⇒ 登记为待核） \| `git show 2f8020a^:«docs/ABI/XF_0.1.0-abi.txt» \\| sed -n '2040p'` \| |
| | **`docs/DEFECTS/D-10-dense-rulings.md`**（23 处）| | | | | |
| 222 | `docs/DEFECTS/D-10-dense-rulings.md` | 1351 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |      `«docs/ABI/XF_0.1.0-abi.txt»`（0.1.0 **尚未发布** ⇒ 同 minor 内重新基线是 |
| 223 | `docs/DEFECTS/D-10-dense-rulings.md` | 1392 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | `«docs/ABI/XF_0.1.0-abi.txt»`（重基线）；ADR-0016；裁定 163、裁定 164、裁定 166。 |
| 224 | `docs/DEFECTS/D-10-dense-rulings.md` | 1412 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |      只重生成 `«docs/ABI/XF_0.1.0-abi.txt»`；0.1.0 未发布 ⇒ 同 minor 内重基线是 |
| 225 | `docs/DEFECTS/D-10-dense-rulings.md` | 1443 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | `«docs/ABI/XF_0.1.0-abi.txt»`（2536 条）；`include/XF/XF.h:40-43`； |
| 226 | `docs/DEFECTS/D-10-dense-rulings.md` | 1674 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `tools/depscan.py:50/109-114` · `tools/abi.py`（`FIELD_RE`）· `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `txt/XF/02_分层架构与数据流.md §6.1`。 |
| 227 | `docs/DEFECTS/D-10-dense-rulings.md` | 1830 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | **关联章节**：`tools/abi.py`（`FIELD_RE`）· `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `include/XF/Core/Handle.h` · `docs/DEFECTS/evidence… |
| 228 | `docs/DEFECTS/D-10-dense-rulings.md` | 1900 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …gence/{Convergence.cpp, Stub.cpp}`（`XfSolver_AskFault` 仍是桩）· `«docs/ABI/XF_0.1.0-abi.txt»`（7 个承载符号）· `include/XF/Solver/{Optimization.h, Spectral.h, He… |
| 229 | `docs/DEFECTS/D-10-dense-rulings.md` | 1926 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | … **报出来源**：`GATE-ABI-PTR-FIX` 组员交稿（`tools/abi_ptr.py` 728 行 · `«docs/ABI/XF_0.1.0-abi-ptr.txt»` 179 行 · `tests/Unit/Gate/TestAbiPtr.py` 396 行 · **主快照与 G5 工具… |
| 230 | `docs/DEFECTS/D-10-dense-rulings.md` | 1930 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |   - **主快照零重基线**（负责人核实 `git diff HEAD -- tools/abi.py «docs/ABI/XF_0.1.0-abi.txt»` 为空）⇒ `abi.py --check` 仍「快照一致（版本 0.1.0，**2541 条**）」⇒ **0.1.0 … |
| 231 | `docs/DEFECTS/D-10-dense-rulings.md` | 1941 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | **关联章节**：`tools/abi_ptr.py` · `«docs/ABI/XF_0.1.0-abi-ptr.txt»`（140 条槽位）· `tests/Unit/Gate/TestAbiPtr.py`（反例自测）· `tools/abi.… |
| 232 | `docs/DEFECTS/D-10-dense-rulings.md` | 2134 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …/typedef_prose.py` + `tests/Unit/Gate/TestTypedefProse.py` + `«docs/ABI/XF_0.1.0-typedef-prose.txt»` · **零改动既有文件**）。 |
| 233 | `docs/DEFECTS/D-10-dense-rulings.md` | 2135 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …39 个 / 对账承诺码 72 个**；自测 ⇒ **asserts=45 failed=0**；基线 **95 行**；`«docs/ABI/XF_0.1.0-abi.txt»` 与 `-abi-ptr.txt` 的 md5 **未变**（既有快照零改动）⇒ 与 G5 / G5-ptr **互补**… |
| 234 | `docs/DEFECTS/D-10-dense-rulings.md` | 2149 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …/typedef_prose.py` · `tests/Unit/Gate/TestTypedefProse.py` · `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（95 行）· `tools/prose_matrix_check.py`（G15 · `DECL_RE` / `ENTR… |
| 235 | `docs/DEFECTS/D-10-dense-rulings.md` | 2279 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …的一条（必须写进裁定 —— 它反过来印证了裁定 83 的新门禁）**：回调 typedef 的 `@return` 已被 `«docs/ABI/XF_0.1.0-typedef-prose.txt»` 以 **P 行（契约级）**冻结 ⇒ ⇒ **裁定 79 D0 的「抽掉 `XF_MATH_NO_CONVERGE`」会… |
| 236 | `docs/DEFECTS/D-10-dense-rulings.md` | 2280 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …**强制前置**：`COUPLED-CALLBACK-NEWCTX`（裁定 79 走乙的实现批次）**必须同批重基线** `«docs/ABI/XF_0.1.0-typedef-prose.txt»` ⇒ 记入该项的验收前置。 |
| 237 | `docs/DEFECTS/D-10-dense-rulings.md` | 2283 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …de/XF/Solver/Fault.h`（步级槽）· `include/XF/Solver/LayerCtx.h` · `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（P 行契约级冻结）· `tools/{prose_matrix_check,matrix_geom,failmatrix… |
| 238 | `docs/DEFECTS/D-10-dense-rulings.md` | 2306 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `tools/abi.py`（`SIG_RE` / `FIELD_RE`）· `tools/abi_ptr.py` · `«docs/ABI/XF_0.1.0-abi.txt»`（2541 条）· `docs/DEFECTS/D-10-dense-rulings.md` 裁定 68 / 裁定 75。 |
| 239 | `docs/DEFECTS/D-10-dense-rulings.md` | 2313 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …ools/family_name.py` · `tests/Unit/Gate/TestFamilyName.py` · `«docs/ABI/XF_0.1.0-family-name.txt»`（含 9 条消歧登记）· **零改动既有文件**）。 |
| 240 | `docs/DEFECTS/D-10-dense-rulings.md` | 2326 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | …me.py` · `docs/DEFECTS/evidence/family_name_list.md`（836 行）· `«docs/ABI/XF_0.1.0-family-name.txt»`（含 9 条 R 行登记）· `tools/prose_matrix_check.py`（G15 · **不得**并入）·… |
| 241 | `docs/DEFECTS/D-10-dense-rulings.md` | 3841 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | - **✅ 裁定 ②（**四类**扑空，各有正解）**：**A1** 文件不存在（**27** 处 · 旧 `«docs/ABI/XF_0.1.0-»*` 基线已被 `0.2.0` 取代 ⇒ ⇒ 改指 `0.2.0` 的**真行号**）· **A2** 行号越界（该行在自述… |
| 242 | `docs/DEFECTS/D-10-dense-rulings.md` | 3846 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …实测推翻了后半句** ⇒ ⇒ 口径澄清：我原记的 **92** 是 `XF_0.1.0-` **前缀**口径；复核用的是 `«docs/ABI/XF_0.1.0»` **全路径**口径 ⇒ 实测 **113 行 / 116 个 path-token / 26 份宿主文档** ⇒ ⇒ ⇒… |
| 243 | `docs/DEFECTS/D-10-dense-rulings.md` | 3862 | `docs/ABI/XF_0.1.0` | `docs/ABI/XF_0.2.0-*` | — | …的）**：① **「92 处」口径不准** ⇒ 复核实测是 **113 行 / 116 token / 26 份文档**（`«docs/ABI/XF_0.1.0»` **全路径**口径）⇒ ⇒ 我原记的 **92** 是 `XF_0.1.0-` **前缀**口径 ⇒ ⇒ **两个数各自… |
| 244 | `docs/DEFECTS/D-10-dense-rulings.md` | 4299 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | ## 裁定 208：**`«docs/ABI/XF_0.1.0-»*` 扑空引用普查落地**（队列 `DOC-LINE-REF-0.1.0-BATCH` · W33 交稿）—— 普查 **1… |
| | **`docs/DEFECTS/evidence/hdr_line_ref_audit.md`**（20 处）| | | | | |
| 245 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 221 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | \| **A1 目标文件不存在** \| **27** \| `«docs/ABI/XF_0.1.0-abi.txt»:2040`（旧版 ABI 基线已被 `0.2.0` 取代）、`docs/ABI/XF_0.1.0-typedef-pros… |
| 246 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 221 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | …* \| `docs/ABI/XF_0.1.0-abi.txt:2040`（旧版 ABI 基线已被 `0.2.0` 取代）、`«docs/ABI/XF_0.1.0-typedef-prose.txt»:95`、`include/XF/Core/Demo.h:11`（自测夹具，非仓内文件）、`run_output.txt:1… |
| 247 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 407 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | …A1-8 \| `docs/DEFECTS/evidence/callback_fault_outlet.md:50` \| `«docs/ABI/XF_0.1.0-abi.txt»:2040` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 248 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 408 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | …1-9 \| `docs/DEFECTS/evidence/callback_fault_outlet.md:138` \| `«docs/ABI/XF_0.1.0-abi.txt»:2040` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 249 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 409 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | …1-10 \| `docs/DEFECTS/evidence/coupled_partial_field.md:23` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 250 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 410 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | …-11 \| `docs/DEFECTS/evidence/coupled_partial_field.md:253` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 251 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 411 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | …-12 \| `docs/DEFECTS/evidence/coupled_partial_field.md:367` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 252 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 412 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | …-13 \| `docs/DEFECTS/evidence/coupled_partial_field.md:397` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 253 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 425 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:1927` → `docs/ABI/XF_0.2.0-abi.txt:1964` | … A1-26 \| `docs/DEFECTS/evidence/solver_fault_outlet.md:64` \| `«docs/ABI/XF_0.1.0-abi.txt»:1927` \| **文件不存在** \| 目标路径在仓库中不存在（missing） \| |
| 254 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1145 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | \| 1 \| `callback_fault_outlet.md:50` \| `«docs/ABI/XF_0.1.0-abi.txt»:2040` \| **A1 文件不存在**（0.1.0 基线已被 0.2.0 取代） \| `docs/ABI/XF_0.2.… |
| 255 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1146 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:2040` → `docs/ABI/XF_0.2.0-abi.txt:2077` | \| 2 \| `callback_fault_outlet.md:138` \| `«docs/ABI/XF_0.1.0-abi.txt»:2040` \| 同上 \| 同上（并注明旧基线已被取代） \| 同上 \| |
| 256 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1147 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | `:95` → `docs/ABI/XF_0.2.0-typedef-prose.txt:89` | \| 3 \| `coupled_partial_field.md:23` \| `«docs/ABI/XF_0.1.0-typedef-prose.txt»:95` \| **A1 文件不存在** \| `docs/ABI/XF_0.2.0-typedef-prose.txt:89`… |
| 257 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1153 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | `:1927` → `docs/ABI/XF_0.2.0-abi.txt:1964` | \| 9 \| `solver_fault_outlet.md:64` \| `«docs/ABI/XF_0.1.0-abi.txt»:1927`（+ 裸 `:2015`/`:2032`） \| **A1 文件不存在** \| `docs/ABI/XF_0.2.… |
| 258 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1157 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| 13 \| `abi_voidptr_impact.md:77` \| 「行 2541」（上下文路径 = 已删除的 `«docs/ABI/XF_0.1.0-abi.txt»`） \| **A1 文件不存在**（量具把**上下文**路径解析成目标） \| 见 **表 B #B3**（句首的旧基线路径已… |
| 259 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1180 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| B1 \| `solver_fault_outlet.md:63` \| 「基线 `«docs/ABI/XF_0.1.0-abi.txt»`（…版本 `0.1.0` 见 `include/XF/XF.h:39/44/46`）」 \| **A1 死路径**（且版本宏… |
| 260 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1182 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| B3 \| `abi_voidptr_impact.md:75` \| 「实测快照构成（`«docs/ABI/XF_0.1.0-abi.txt»`，2541 行）」 \| **A1 死路径** \| 「（**0.1.0 快照** · 2541 行；⚠ **该基线文件已不在… |
| 261 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1184 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | … \| `coupled_partial_field.md:45` \| 「`grep -n 'XfBlockSolveFn' «docs/ABI/XF_0.1.0-typedef-prose.txt»` \\| `:95`」 \| **A1 死路径** \| 路径 → `XF_0.2.0-typedef-prose.txt`，行… |
| 262 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1185 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | \| B6 \| `coupled_partial_field.md:371` \| 「`«docs/ABI/XF_0.1.0-typedef-prose.txt»` 用 `tools/typedef_prose.py --accept` 重基线」 \| **A1 死路径** \| `doc… |
| 263 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1186 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | \| B7 \| `coupled_partial_field.md:446` \| 「\\| 15 \\| `«docs/ABI/XF_0.1.0-typedef-prose.txt»` \\|」 \| **A1 死路径** \| `docs/ABI/XF_0.2.0-typedef-prose.txt` \| `… |
| 264 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md` | 1268 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … · `D-10` 多处）· `docs/DEFECTS/adr_draft_d04_d06.md:44/126` 仍写 `«docs/ABI/XF_0.1.0-abi.txt»`（**该文件 2026-10-21 起已不存在**）⇒ 这些是**裁定链的历史陈述**（如「2466 条，已入库打 tag… |
| | **`docs/DEFECTS/evidence/abi_number_consistency_audit.md`**（7 处）| | | | | |
| 265 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 160 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| `:213` \| 「- **公共头** **45 个 / ABI 快照 1759 条**（`«docs/ABI/XF_0.1.0-abi.txt»`）」 \| 45 / 1759 / 文件名 \| **过期且结论会误导** \| 建议改：「- **公共头** **68 个 /… |
| 266 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 160 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| `:213` \| 「- **公共头** **45 个 / ABI 快照 1759 条**（`«docs/ABI/XF_0.1.0-abi.txt»`）」 \| 45 / 1759 / 文件名 \| **过期且结论会误导** \| 建议改：「- **公共头** **68 个 /… |
| 267 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 167 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| `22_接口先行与头文件冻结计划.md:133` \| 「> **ABI 基线**：`«docs/ABI/XF_0.1.0-abi.txt»`（1759 条），」 \| 1759 / 文件名 \| **过期且结论会误导** \| 同上；**引用的基线文件已不存在** \| |
| 268 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 168 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| `21_架构决策记录.md:1096` \| 「\\| ABI \\| `«docs/ABI/XF_0.1.0-abi.txt»` 2461 → **2466 条**，**只增不改**」 \| 2461→2466 \| **指向历史基线 · 需判断** \|… |
| 269 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 311 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …12`、`:213` \| **仓库门脸给错现状**：「版本 0.1.0」「45 个公共头 / ABI 快照 1759 条（`«docs/ABI/XF_0.1.0-abi.txt»`）」⇒ **该基线文件已不存在**；现为 68 公共头 / 2641 行 / 2179 条 \| 改「版本 `0.2.0`」… |
| 270 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 417 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | `:212`–`:214` 写「版本 `0.1.0`」「45 个公共头 / ABI 快照 1759 条（`«docs/ABI/XF_0.1.0-abi.txt»`）」⇒ |
| 271 | `docs/DEFECTS/evidence/abi_number_consistency_audit.md` | 418 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | ① 版本过期；② 公共头数应为 **68**；③ 条目数应为 **2179**（行数 2641）；④ **被引用的 `«docs/ABI/XF_0.1.0-abi.txt»` 文件已不存在**（`docs/ABI/` 实有 5 份 0.2.0 基线：`XF_0.2.0-abi.txt` / `-… |
| | **`docs/DEFECTS/evidence/convergence_rule_gaps.md`**（7 处）| | | | | |
| 272 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 9 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …区有并行写者**：本报告成稿期间 `include/XF/Solver/{Convergence,Fault}.h` 与 `«docs/ABI/XF_0.1.0-abi.txt»` 被**他人并发改动** ⇒ **本报告的行号以 §10.3 自证脚本运行时刻为准**（他人再改稿后会漂移，详见 §10.… |
| 273 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 177 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … 影响** \| FN **+3~4** · FL **+8~12** · EN **+1~2** ⇒ **快照重基线**（`«docs/ABI/XF_0.1.0-abi.txt»`，现基线 2541 行 / FN 435 / FL 1178 / EN 478 / 63 个公共头） \| FN +0 · … |
| 274 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 386 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| R8 \| `tools/abi.py`（读 `:1-60`）+ `«docs/ABI/XF_0.1.0-abi.txt»`（计数） \| ABI 门禁的**记法与判定**（FN/EN/FL 各记什么、注释是否入快照、快照路径如何解析）⇒ 否则"新… |
| 275 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 412 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | ABI 基线 «docs/ABI/XF_0.1.0-abi.txt»: 总行 2541 / FN 435 / FL 1178 / EN 478 / 公共头 63 |
| 276 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 439 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |  M «docs/ABI/XF_0.1.0-abi.txt»          ← 他人（重基线） |
| 277 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 465 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …173 边界制度 ③ · 纯注释 ⇒ ABI 中性）、`include/XF/Solver/Fault.h`（+7 行）、`«docs/ABI/XF_0.1.0-abi.txt»`（重基线 2536→2541 行）、`docs/DEFECTS/D-10-dense-rulings.md`、`docs/… |
| 278 | `docs/DEFECTS/evidence/convergence_rule_gaps.md` | 498 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| ABI 基线 \| `«docs/ABI/XF_0.1.0-abi.txt»`（2541 行 / FN 435 / FL 1178 / EN 478 / 63 个公共头） \| |
| | **`docs/BACKLOG/queue.json`**（5 处）| | | | | |
| 279 | `docs/BACKLOG/queue.json` | 36 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — |       "title": "立项：让 `«docs/ABI/XF_0.1.0-»*` 的旧路径**可解析**（裁定 190 ③ 方案甲的落地形态）", |
| 280 | `docs/BACKLOG/queue.json` | 3299 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …026-10-20 负责人，D-10 裁定 75）**：新门禁 tools/abi_ptr.py（728 行）+ 首期基线 «docs/ABI/XF_0.1.0-abi-ptr.txt»（**140 条槽位 / 48 结构体 / 63 头**）+ 反例自测 tests/Unit/Gate/TestAbiPtr… |
| 281 | `docs/BACKLOG/queue.json` | 3658 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | … 未知码判为内核失败（不猜）。 ⚠ **裁定 90 追加的强制前置**：回调 typedef 的 `@return` 被 `«docs/ABI/XF_0.1.0-typedef-prose.txt»` 以 **P 行（契约级）**冻结 ⇒ 抽 `XF_MATH_NO_CONVERGE`（裁定 79 D0）会触发 **TP… |
| 282 | `docs/BACKLOG/queue.json` | 5879 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …优先 · 读者直接扑空**）：全仓 **171 处**头文件行号引用指向**不存在**的位置 —— 旧 ABI 基线路径 `«docs/ABI/XF_0.1.0-»*.txt`（**27** 处 · 已被 0.2.0 取代）+ **行号越界 29** + `Stub.cpp` **同名路… |
| 283 | `docs/BACKLOG/queue.json` | 6044 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — |       "title": "订正：`«docs/ABI/XF_0.1.0-»*` 的 **B 类扑空引用 56 处**（D 轴未命中 ⇒ 读者按它去查必然扑空 ⇒ 该改）⇒ 逐处改指现行基线；⚠ **… |
| | **`docs/DEFECTS/evidence/family_name_list.md`**（5 处）| | | | | |
| 284 | `docs/DEFECTS/evidence/family_name_list.md` | 11 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | - 门禁基线快照：`«docs/ABI/XF_0.1.0-family-name.txt»`（**消歧登记 + 计数快照**）。 |
| 285 | `docs/DEFECTS/evidence/family_name_list.md` | 821 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — | ### 6.2 基线快照（`«docs/ABI/XF_0.1.0-family-name.txt»`） |
| 286 | `docs/DEFECTS/evidence/family_name_list.md` | 858 | `docs/ABI/XF_0.1.0-typedef-prose.txt` | `docs/ABI/XF_0.2.0-typedef-prose.txt` | — | …参照**（只读） \| `tests/Unit/Gate/TestTypedefProse.py`（反例自测的形态参照）· `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（基线快照的形态参照） \| |
| 287 | `docs/DEFECTS/evidence/family_name_list.md` | 862 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | **未自行统一改写任何散文**、**未触碰** `«docs/ABI/XF_0.1.0-abi.txt»` / |
| 288 | `docs/DEFECTS/evidence/family_name_list.md` | 863 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | `«docs/ABI/XF_0.1.0-abi-ptr.txt»`（**一个字都不动**）、**未 `git add` / `commit` / `push`**。 |
| | **`docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv`**（5 处）| | | | | |
| 289 | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` | 408 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | docs/DEFECTS/D-10-dense-rulings.md	1392	51	SPARSE	0	0	`«docs/ABI/XF_0.1.0-abi.txt»`（重基线）；ADR-0016；裁定 51、裁定 52、裁定 54。 |
| 290 | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` | 409 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | docs/DEFECTS/D-10-dense-rulings.md	1392	52	SPARSE	0	0	`«docs/ABI/XF_0.1.0-abi.txt»`（重基线）；ADR-0016；裁定 51、裁定 52、裁定 54。 |
| 291 | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` | 410 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | docs/DEFECTS/D-10-dense-rulings.md	1392	54	SPARSE	0	0	`«docs/ABI/XF_0.1.0-abi.txt»`（重基线）；ADR-0016；裁定 51、裁定 52、裁定 54。 |
| 292 | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` | 707 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … 61 边界制度 ③ · 纯注释 ⇒ ABI 中性）、`include/XF/Solver/Fault.h`（+7 行）、`«docs/ABI/XF_0.1.0-abi.txt»`（重基线 2536→2541 行）、`docs/DEFECTS/D-10-dense-rulings.md`、`docs/… |
| 293 | `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` | 971 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | … `0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 55③）⇒ **须重基线** `«docs/ABI/XF_0.1.0-abi.txt»`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为… |
| | **`docs/DEFECTS/evidence/abi_voidptr_impact.md`**（4 处）| | | | | |
| 294 | `docs/DEFECTS/evidence/abi_voidptr_impact.md` | 158 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | **可信度锚点**：用**未改动**的正则跑同一段逻辑，生成文本与 `«docs/ABI/XF_0.1.0-abi.txt»` **逐字相同**（实测 `True`）⇒ 投影逻辑与工具等价。 |
| 295 | `docs/DEFECTS/evidence/abi_voidptr_impact.md` | 312 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | $ wc -l «docs/ABI/XF_0.1.0-abi.txt» |
| 296 | `docs/DEFECTS/evidence/abi_voidptr_impact.md` | 313 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | 2541 «docs/ABI/XF_0.1.0-abi.txt» |
| 297 | `docs/DEFECTS/evidence/abi_voidptr_impact.md` | 315 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | $ grep -c '^FL ' «docs/ABI/XF_0.1.0-abi.txt» |
| | **`docs/DEFECTS/evidence/solver_fault_outlet.md`**（4 处）| | | | | |
| 298 | `docs/DEFECTS/evidence/solver_fault_outlet.md` | 10 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | > grep -n "FL \\|FN " «docs/ABI/XF_0.1.0-abi.txt» \| grep -n "AskFault\\|actionHint" |
| 299 | `docs/DEFECTS/evidence/solver_fault_outlet.md` | 13 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …nalg/Sparse.h`（`XfSolverOpts` 定义）、`tools/abi.py`（ABI 门禁判红条件）、`«docs/ABI/XF_0.1.0-abi.txt»` 与 `docs/BACKLOG/queue.json`（本设计项自身台账条目，`queue.json:2492-2517… |
| 300 | `docs/DEFECTS/evidence/solver_fault_outlet.md` | 133 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| **5** \| **门禁与台账**：`abi.py --accept`（基线 `«docs/ABI/XF_0.1.0-abi.txt»`）+ `failmatrix.py` + 单测接入 + D-10 追加裁定 + `queue.json` 的 `SOLVE… |
| 301 | `docs/DEFECTS/evidence/solver_fault_outlet.md` | 158 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | 6. `«docs/ABI/XF_0.1.0-abi.txt»` 是否已收录 `Convergence.h` 的**全部**现有条目（本次仅核到 `FN ...AskFault`（`:1… |
| | **`docs/DEFECTS/evidence/l8_ctx_source_design.md`**（3 处）| | | | | |
| 302 | `docs/DEFECTS/evidence/l8_ctx_source_design.md` | 129 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **ABI 快照记法**（**0.1.0 快照** · 当时实测）：`«docs/ABI/XF_0.1.0-abi.txt»` 共 **2536** 行（`wc -l`），其中 `FN` 行 **433** 条、`FL` 行 **1176** 条；… |
| 303 | `docs/DEFECTS/evidence/l8_ctx_source_design.md` | 169 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …`0.1.0`（纯新增 = minor 内允许，依据 `XF.h:41-43` + 裁定 167③）⇒ **须重基线** `«docs/ABI/XF_0.1.0-abi.txt»`（2536 → **2554**，**推断**：按 §1.5 的记法推算，实测须以 `abi.py --accept` 为… |
| 304 | `docs/DEFECTS/evidence/l8_ctx_source_design.md` | 544 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| ABI 基线 \| `«docs/ABI/XF_0.1.0-abi.txt»`（2536 行；`FN` 433 / `FL` 1176 / `typedef` 0）· ⚠ **0.1.0 快照** ·… |
| | **`docs/DEFECTS/evidence/l8_fam_write_scope.md`**（3 处）| | | | | |
| 305 | `docs/DEFECTS/evidence/l8_fam_write_scope.md` | 30 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| ABI 基线 \| `grep -c <符号> «docs/ABI/XF_0.1.0-abi.txt»` \| `XfSolver_ReportVerdict` / `XfSolver_AskVerdict` / `XfSolv… |
| 306 | `docs/DEFECTS/evidence/l8_fam_write_scope.md` | 113 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | 4. **ABI 无关性**：`grep -c <7 个承载符号> «docs/ABI/XF_0.1.0-abi.txt»` ⇒ 各 1（§1）。 |
| 307 | `docs/DEFECTS/evidence/l8_fam_write_scope.md` | 386 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| 12 \| `«docs/ABI/XF_0.1.0-abi.txt»` \| **仅 grep** \| 7 个承载符号的基线命中数 \| |
| | **`txt/XF/21_架构决策记录.md`**（3 处）| | | | | |
| 308 | `txt/XF/21_架构决策记录.md` | 1079 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - 代价：① 触及 L0 公共头 ⇒ **ABI 快照变更**（`«docs/ABI/XF_0.1.0-abi.txt»`）， |
| 309 | `txt/XF/21_架构决策记录.md` | 1096 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| ABI \| `«docs/ABI/XF_0.1.0-abi.txt»` 2461 → **2466 条**，**只增不改**（既有条目逐字未动） \| |
| 310 | `txt/XF/21_架构决策记录.md` | 1180 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | 2. ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（已入库打 tag）**已经存在** |
| | **`docs/DEFECTS/adr_draft_d04_d06.md`**（2 处）| | | | | |
| 311 | `docs/DEFECTS/adr_draft_d04_d06.md` | 44 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — |    ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（**2466 条**，已入库打 tag）**已经存在** |
| 312 | `docs/DEFECTS/adr_draft_d04_d06.md` | 126 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - ABI：`«docs/ABI/XF_0.1.0-abi.txt»` **只增不改**；`Precond.h` 的 vtable 追加末尾槽 |
| | **`docs/DEFECTS/evidence/eigen_general_design.md`**（2 处）| | | | | |
| 313 | `docs/DEFECTS/evidence/eigen_general_design.md` | 363 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - **新头冻结后**同样进入 `«docs/ABI/XF_0.1.0-abi.txt»` 快照 ⇒ `tools/abi.py --check` 会多出一个块（当前快照 2541 条一致）。 |
| 314 | `docs/DEFECTS/evidence/eigen_general_design.md` | 579 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| `«docs/ABI/XF_0.1.0-abi.txt»` \| 仅核对条目数（2541） \| |
| | **`docs/DEFECTS/evidence/faulttext_status_design.md`**（2 处）| | | | | |
| 315 | `docs/DEFECTS/evidence/faulttext_status_design.md` | 5 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …）**：本项开跑时 `include/XF/XF.h` 为 `XF_VERSION_MINOR 1`、ABI 基线文件为 `«docs/ABI/XF_0.1.0-abi.txt»`；**中途他人在飞项把 minor 提到 2**，`docs/ABI/XF_0.2.0-*.txt` 四份基线随之出现 ⇒… |
| 316 | `docs/DEFECTS/evidence/faulttext_status_design.md` | 473 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | - ★ `«docs/ABI/XF_0.1.0-abi.txt»` · `docs/ABI/XF_0.2.0-abi.txt` · `XF_0.2.0-abi-ptr.txt` · `XF… |
| | **`docs/DEFECTS/D-05-l2-directsolve-contract-rulings.md`**（1 处）| | | | | |
| 317 | `docs/DEFECTS/D-05-l2-directsolve-contract-rulings.md` | 101 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | ABI 快照 `«docs/ABI/XF_0.1.0-abi.txt»`（2466 条）**已入库打 tag** ⇒ |
| | **`docs/DEFECTS/evidence/README.md`**（1 处）| | | | | |
| 318 | `docs/DEFECTS/evidence/README.md` | 43 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | \| `line_ref_0_1_0_batch.md` \| **`«docs/ABI/XF_0.1.0-»*` 扑空引用普查**：142 行 / 149 token / 28 宿主；B 类 58 行 ⇒ **该改 22 处**（R… |
| | **`docs/DEFECTS/evidence/amg_ratio_sweep.md`**（1 处）| | | | | |
| 319 | `docs/DEFECTS/evidence/amg_ratio_sweep.md` | 473 | `docs/ABI/XF_0.1.0-abi-ptr.txt` | `docs/ABI/XF_0.2.0-abi-ptr.txt` | — | …/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestAnalysis.cpp`、`«docs/ABI/XF_0.1.0-abi-ptr.txt»`、`docs/DEFECTS/evidence/l8_fault_writeback_scope.md`、`tools/a… |
| | **`docs/DEFECTS/evidence/analysis_handle_contract.md`**（1 处）| | | | | |
| 320 | `docs/DEFECTS/evidence/analysis_handle_contract.md` | 497 | `docs/ABI/XF_0.1.0-family-name.txt` | `docs/ABI/XF_0.2.0-family-name.txt` | — |   ` M tests/Unit/Linalg/TestPrecondAmg.cpp` · `?? «docs/ABI/XF_0.1.0-family-name.txt»` · |
| | **`docs/DEFECTS/evidence/callback_fault_outlet.md`**（1 处）| | | | | |
| 321 | `docs/DEFECTS/evidence/callback_fault_outlet.md` | 372 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | \| 14 \| `«docs/ABI/XF_0.1.0-abi.txt»` \| **仅 grep** \| 回调 typedef 在 ABI 快照里的形态 \| |
| | **`docs/DEFECTS/evidence/dense_contract_research.md`**（1 处）| | | | | |
| 322 | `docs/DEFECTS/evidence/dense_contract_research.md` | 5 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …:250-273` 的 DENSE-CONTRACT 条目把 `include/XF/Linalg/Dense.h` 与 `«docs/ABI/XF_0.1.0-abi.txt»` 划给负责人，本报告落在 `docs/DEFECTS/evidence/` 下，是该条目的**前置调研附件**）。 |
| | **`docs/DEFECTS/evidence/doc_crosscheck_report.md`**（1 处）| | | | | |
| 323 | `docs/DEFECTS/evidence/doc_crosscheck_report.md` | 235 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | …`2495 → 2521`、纯新增 26、0 删除 \| `04:110`、`19:88`、ADR-0031:1486 \| `«docs/ABI/XF_0.1.0-abi.txt»` 实测 **2521** 行 \| ✅ \| |
| | **`docs/DEFECTS/evidence/solver_fanout_compat_header.md`**（1 处）| | | | | |
| 324 | `docs/DEFECTS/evidence/solver_fanout_compat_header.md` | 91 | `docs/ABI/XF_0.1.0-` | `docs/ABI/XF_0.2.0-*` | — | …4.3 A/B 分类与本单口径的重叠**（`abi_enum_comment_stale_refs.md` §4.3 是 `«docs/ABI/XF_0.1.0-»*` 路径族的分类，**不是** Solver 头路径族；**可复用的是它的 D 轴判据，不是它的名单**）： |
| | **`docs/DEFECTS/evidence/xref_anchor_policy.md`**（1 处）| | | | | |
| 325 | `docs/DEFECTS/evidence/xref_anchor_policy.md` | 523 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | 　其余多为**真悬空**（`«docs/ABI/XF_0.1.0-abi.txt»` —— 裁定 190 裁定 ⑥ 的「**被改名**」旧基线 · `include/XF/Core/Demo.h` —— 非… |
| | **`txt/XF/22_接口先行与头文件冻结计划.md`**（1 处）| | | | | |
| 326 | `txt/XF/22_接口先行与头文件冻结计划.md` | 175 | `docs/ABI/XF_0.1.0-abi.txt` | `docs/ABI/XF_0.2.0-abi.txt` | — | > ⇒ ⚠ **订正（2026-10-22，实测）**：原句指的 `«docs/ABI/XF_0.1.0-abi.txt»` |

**合计：326 条 = 326 个 path-token**（逐 token 一行 ⇒ 可逐行自验，见 §8 **V5**）。

---

## 6. W33 的 5 处 `family_name_list` 引用 · **逐处读法**

裁定 208 ③ 裁定：**Q1 = 不改**（5 处 `family_name_list` 引用按裁定 190 ③ 方案甲**保留**）⇒ 其扑空风险**由本表承担** ⇒ 故此 5 处**逐处**给出读法。

**`docs/DEFECTS/evidence/family_name_list.md:11`**

- 旧路径：`docs/ABI/XF_0.1.0-family-name.txt`
- **现行路径**：`docs/ABI/XF_0.2.0-family-name.txt`
- 读法：把 `docs/ABI/XF_0.1.0-family-name.txt` 读作 **`docs/ABI/XF_0.2.0-family-name.txt`**；定位规则见 §4.1（`C` 行（单行计数快照）· `R` 行（消歧登记）· **无分组标记**）。
- 核对：`test -f docs/ABI/XF_0.2.0-family-name.txt && echo OK`
- 原文片段：- 门禁基线快照：`«docs/ABI/XF_0.1.0-family-name.txt»`（**消歧登记 + 计数快照**）。

**`docs/DEFECTS/evidence/family_name_list.md:821`**

- 旧路径：`docs/ABI/XF_0.1.0-family-name.txt`
- **现行路径**：`docs/ABI/XF_0.2.0-family-name.txt`
- 读法：把 `docs/ABI/XF_0.1.0-family-name.txt` 读作 **`docs/ABI/XF_0.2.0-family-name.txt`**；定位规则见 §4.1（`C` 行（单行计数快照）· `R` 行（消歧登记）· **无分组标记**）。
- 核对：`test -f docs/ABI/XF_0.2.0-family-name.txt && echo OK`
- 原文片段：### 6.2 基线快照（`«docs/ABI/XF_0.1.0-family-name.txt»`）

**`docs/DEFECTS/evidence/family_name_list.md:858`**

- 旧路径：`docs/ABI/XF_0.1.0-typedef-prose.txt`
- **现行路径**：`docs/ABI/XF_0.2.0-typedef-prose.txt`
- 读法：把 `docs/ABI/XF_0.1.0-typedef-prose.txt` 读作 **`docs/ABI/XF_0.2.0-typedef-prose.txt`**；定位规则见 §4.1（`P` 行 · 按 `# <公共头路径>` 分组后按 `P <typedef 符号>`）。
- 核对：`test -f docs/ABI/XF_0.2.0-typedef-prose.txt && echo OK`
- 原文片段：…参照**（只读） \| `tests/Unit/Gate/TestTypedefProse.py`（反例自测的形态参照）· `«docs/ABI/XF_0.1.0-typedef-prose.txt»`（基线快照的形态参照） \|

**`docs/DEFECTS/evidence/family_name_list.md:862`**

- 旧路径：`docs/ABI/XF_0.1.0-abi.txt`
- **现行路径**：`docs/ABI/XF_0.2.0-abi.txt`
- 读法：把 `docs/ABI/XF_0.1.0-abi.txt` 读作 **`docs/ABI/XF_0.2.0-abi.txt`**；定位规则见 §4.1（`FN` / `EN` / `FL` 行 · 按 `# <公共头路径>` 分组后按**符号名**）。
- 核对：`test -f docs/ABI/XF_0.2.0-abi.txt && echo OK`
- 原文片段：**未自行统一改写任何散文**、**未触碰** `«docs/ABI/XF_0.1.0-abi.txt»` /

**`docs/DEFECTS/evidence/family_name_list.md:863`**

- 旧路径：`docs/ABI/XF_0.1.0-abi-ptr.txt`
- **现行路径**：`docs/ABI/XF_0.2.0-abi-ptr.txt`
- 读法：把 `docs/ABI/XF_0.1.0-abi-ptr.txt` 读作 **`docs/ABI/XF_0.2.0-abi-ptr.txt`**；定位规则见 §4.1（`P` 行 · 按 `# <公共头路径>` 分组后按 `P <结构体>.<字段>`）。
- 核对：`test -f docs/ABI/XF_0.2.0-abi-ptr.txt && echo OK`
- 原文片段：`«docs/ABI/XF_0.1.0-abi-ptr.txt»`（**一个字都不动**）、**未 `git add` / `commit` / `push`**。

---

## 7. 模糊项登记（**无法机械判定者 · 单列 · 不许猜**）

### 7.1 旧路径**自身不存在**的两条基名（**映射仍成立，但沿革叙述须区分**）

| 旧基名 | 事实 | 引用处数 | 本表如何处置 |
|---|---|---:|---|
| `handle-outdepth.txt` | **旧名从未在任何提交中存在过**（`git log --all --diff-filter=A -- docs/ABI/XF_0.1.0-handle-outdepth.txt` 为空）；`2f8020a` 只改名了 4 份（不含它）| 12 | **照常映射**到 `docs/ABI/XF_0.2.0-handle-outdepth.txt`（现行文件存在）|
| `family-name.txt` | 旧文件**创建于** `2450481`；而 `family_name_list.md` **自述基准** `babc3b7` 处 该文件**不存在**（`git cat-file -e babc3b7:docs/ABI/XF_0.1.0-family-name.txt` ⇒ MISSING）| 23 | **照常映射**到 `docs/ABI/XF_0.2.0-family-name.txt` |

⇒ **为什么单列**：这两条**不是**「旧文件被改名」的历史引用，而是**写下时就错**（自始误引）⇒ 读者若按 §3.1 的「改名」叙述理解，会误以为旧文件曾经存在。
⇒ **建议的人工裁定方式（不在本单权限内）**：由负责人裁定是否在 §3.1 增加一列「**旧文件是否曾存在**」，以便区分「历史漂移」与「自始误引」两种成因 —— 本单**只登记，不改裁定**。

### 7.2 其余模糊项

**无。** 全量 token 的映射规则均落在 **R1 / R2** 两条机械规则上 ⇒ **未映射 token = 0**（见 §0 表）；带行号的锚点 **3/3** 命中唯一（§4.3）⇒ **未换算锚点 = 0**。

---

## 8. 验证方法（**可执行** · 复算命令）

全部命令在 **WSL / bash** 下、仓库根目录 `cd /mnt/e/MiniMax/XF` 后运行；**Windows 侧 `python`/`python3` 是 Store 占位程序，不可用**。

### V0 · 复算普查（三数）

⚠ **口径 = 钉住的 commit**（下文 `$REV` = §0 表里的「测量时点 commit」）⇒ **不受工作树在途改动影响**（本仓多方并行写面，活工作树会漂）。

```sh
cd /mnt/e/MiniMax/XF
REV=$(git rev-parse HEAD)          # 或直接抄 §0 表里的完整 hash
git grep -n -I -e 'docs/ABI/XF_0\.1\.0' $REV -- . | wc -l                # 行数
git grep -o -h -I -e 'docs/ABI/XF_0\.1\.0[A-Za-z0-9_.-]*' $REV -- . | wc -l   # path-token 数
git grep -l -I -e 'docs/ABI/XF_0\.1\.0' $REV -- . | wc -l                # 宿主文档数
```

### V1 · 旧路径全 MISSING / 现行路径全存在

```sh
cd /mnt/e/MiniMax/XF
for n in abi abi-ptr family-name handle-outdepth typedef-prose; do \
  git cat-file -e HEAD:"docs/ABI/XF_0.1.0-$n.txt" 2>/dev/null \
    && echo "$n OLD-PRESENT(!)" || echo "$n OLD-MISSING"; \
  test -f "docs/ABI/XF_0.2.0-$n.txt" && echo "$n NEW-OK" || echo "$n NEW-MISSING(!)"; \
done
```

### V2 · 映射规则 R1 / R2 的**穷举**验证（每个旧 token 都必须落在规则上）

```sh
cd /mnt/e/MiniMax/XF
git grep -o -h -I -e 'docs/ABI/XF_0\.1\.0[A-Za-z0-9_.-]*' $REV -- . | sort -u \
  | while read -r t; do
    case "$t" in
      docs/ABI/XF_0.1.0-abi.txt)          echo "R1 $t -> docs/ABI/XF_0.2.0-abi.txt" ;;
      docs/ABI/XF_0.1.0-abi-ptr.txt)      echo "R1 $t -> docs/ABI/XF_0.2.0-abi-ptr.txt" ;;
      docs/ABI/XF_0.1.0-family-name.txt)  echo "R1 $t -> docs/ABI/XF_0.2.0-family-name.txt" ;;
      docs/ABI/XF_0.1.0-handle-outdepth.txt) echo "R1 $t -> docs/ABI/XF_0.2.0-handle-outdepth.txt" ;;
      docs/ABI/XF_0.1.0-typedef-prose.txt) echo "R1 $t -> docs/ABI/XF_0.2.0-typedef-prose.txt" ;;
      docs/ABI/XF_0.1.0|docs/ABI/XF_0.1.0-) echo "R2 $t -> docs/ABI/XF_0.2.0-* (5 份)" ;;
      *) echo "UNMAPPED(!) $t" ;;
    esac
  done
```

### V3 · 内容锚定法（行号换算）

```sh
cd /mnt/e/MiniMax/XF
git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt | sed -n '2040p' \
  | grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt      # 期望 2077:
git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt | sed -n '1927p' \
  | grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt      # 期望 1964:
git show 2f8020a^:docs/ABI/XF_0.1.0-typedef-prose.txt | sed -n '95p' \
  | grep -n -F -x -f - docs/ABI/XF_0.2.0-typedef-prose.txt   # 期望 89:
```

### V4 · §7 模糊项复核

```sh
cd /mnt/e/MiniMax/XF
git log --all --oneline --diff-filter=A -- docs/ABI/XF_0.1.0-handle-outdepth.txt   # 期望：空
git cat-file -e babc3b7:docs/ABI/XF_0.1.0-family-name.txt 2>/dev/null && echo PRESENT || echo MISSING
```

### V5 · **§5 逐处清单逐行自验**（本表最大的可执行验证）

下列脚本**独立重算**本表 §5 的每一行，并核对四件事：**① 该行确实含该 token（行是真的）· ② 映射符合 R1/R2 · ③ 现行文件存在 · ④ 带行号的锚点换算值正确**。读者可直接复制运行。

```sh
cd /mnt/e/MiniMax/XF
python3 - <<'PY'
import os
import re
import subprocess
import sys

REPO = "/mnt/e/MiniMax/XF"
MAP = os.path.join(REPO, "docs/DEFECTS/evidence/abi_old_path_map.md")
RENAME = "2f8020a"
NAMES = ["abi", "abi-ptr", "family-name", "handle-outdepth", "typedef-prose"]
TOKEN_RE = re.compile(r"docs/ABI/XF_0\.1\.0[A-Za-z0-9_.-]*")
SUFFIX_RE = re.compile(r"^(:[0-9]+(?:[-+~][0-9]+)?)?")
ROW_RE = re.compile(
    r"^\|\s*(\d+)\s*\|\s*`([^`]+)`\s*\|\s*(\d+)\s*\|\s*`([^`]+)`\s*\|\s*`([^`]+)`\s*\|\s*([^|]*)\|")


def git(*a):
    p = subprocess.run(["git", "-C", REPO] + list(a), capture_output=True, text=True)
    return p.stdout


def doc_rev():
    """The commit the map pins itself to (read from §0 of the map itself)."""
    for line in open(MAP, encoding="utf-8"):
        if "测量时点 commit" in line:
            m = re.search(r"`([0-9a-f]{40})`", line)
            if m:
                return m.group(1)
    return git("rev-parse", "HEAD").strip()


def expected_target(tok):
    tail = tok[len("docs/ABI/XF_0.1.0-"):]
    base = tail[:-4] if tail.endswith(".txt") else tail
    if base in NAMES:
        return "docs/ABI/XF_0.2.0-" + base + ".txt"
    if tok in ("docs/ABI/XF_0.1.0", "docs/ABI/XF_0.1.0-"):
        return "docs/ABI/XF_0.2.0-*"
    return None


def repo_occurrences(rev):
    raw = git("-c", "core.quotePath=false", "grep", "-n", "-I", "-e", "docs/ABI/XF_0.1.0", rev, "--", ".")
    occ = []
    for line in raw.splitlines():
        if not line:
            continue
        parts = line.split(":", 3)
        if parts[0] == rev:
            path, lineno, text = parts[1], parts[2], parts[3]
        else:
            path, lineno, text = parts[0], parts[1], parts[2]
        for m in TOKEN_RE.finditer(text):
            tok = m.group(0)
            suf = SUFFIX_RE.match(text[m.end():]).group(1) or ""
            occ.append((path, int(lineno), tok, suf))
    return occ


def parse_rows():
    rows = []
    for line in open(MAP, encoding="utf-8"):
        m = ROW_RE.match(line.rstrip("\n"))
        if m:
            rows.append({
                "idx": int(m.group(1)), "file": m.group(2), "line": int(m.group(3)),
                "token": m.group(4), "target": m.group(5), "loc": m.group(6).strip(),
            })
    return rows


_EX_CACHE = {}


def _exists(rev, path):
    key = (rev, path)
    if key not in _EX_CACHE:
        p = subprocess.run(["git", "-C", REPO, "cat-file", "-e", "%s:%s" % (rev, path)],
                           capture_output=True, text=True)
        _EX_CACHE[key] = (p.returncode == 0)
    return _EX_CACHE[key]


_FILE_CACHE = {}


def host_line_text(path, lineno, rev):
    """The pinned-commit content of the host file (not the live working tree)."""
    key = (rev, path)
    if key not in _FILE_CACHE:
        _FILE_CACHE[key] = git("show", "%s:%s" % (rev, path)).splitlines()
    lines = _FILE_CACHE[key]
    if lineno < 1 or lineno > len(lines):
        return None
    return lines[lineno - 1]


def anchor_resolve(old_path, old_line, rev):
    """content-anchored resolution: old line text -> current line number."""
    old_txt = git("show", "%s^:%s" % (RENAME, old_path)).splitlines()
    if old_line - 1 >= len(old_txt):
        return None, "old-line-out-of-range"
    anchor = old_txt[old_line - 1].strip()
    cur = git("show", "%s:%s" % (rev, old_path.replace("0.1.0", "0.2.0"))).splitlines()
    hits = [i + 1 for i, ln in enumerate(cur) if ln.strip() == anchor]
    return hits, anchor


def main():
    rev = doc_rev()
    print("== V5 · §5 逐处清单逐行自验 ==")
    print("repo   :", REPO)
    print("map    :", MAP)
    print("pinned :", rev)
    rows = parse_rows()
    occ = repo_occurrences(rev)
    repo_set = {(f, l, t) for (f, l, t, s) in occ}
    row_set = {(r["file"], r["line"], r["token"]) for r in rows}
    print("rows parsed          :", len(rows))
    print("repo occurrences     :", len(occ))
    print("distinct repo lines  :", len({(f, l) for (f, l, t, s) in occ}))
    print("distinct host docs   :", len({f for (f, l, t, s) in occ}))
    print("row set == repo set  :", "YES" if row_set == repo_set else "NO")
    if row_set != repo_set:
        only_repo = repo_set - row_set
        only_rows = row_set - repo_set
        print("  missing from table :", sorted(only_repo)[:10])
        print("  extra in table     :", sorted(only_rows)[:10])

    c_line = c_rule = c_target = c_anchor = 0
    fails = []
    for r in rows:
        txt = host_line_text(r["file"], r["line"], rev)
        if txt is None or r["token"] not in txt:
            c_line += 0
            fails.append(("line-not-real", r["idx"], r["file"], r["line"]))
            continue
        c_line += 1
        exp = expected_target(r["token"])
        if exp is None or exp != r["target"]:
            fails.append(("bad-mapping", r["idx"], r["token"], r["target"], exp))
            continue
        c_rule += 1
        tgt = r["target"]
        if tgt.endswith("*"):
            ok = all(_exists(rev, "docs/ABI/XF_0.2.0-%s.txt" % n) for n in NAMES)
        else:
            ok = _exists(rev, tgt)
        if not ok:
            fails.append(("target-missing", r["idx"], tgt))
            continue
        c_target += 1
        m = re.search(r"`:(\d+)`", r["loc"])
        if m:
            oldl = int(m.group(1))
            hits, _ = anchor_resolve(r["token"], oldl, rev)
            want = re.search(r":(\d+)`\s*$", r["loc"])
            got = hits[0] if hits and len(hits) == 1 else None
            if got is None or want is None or int(want.group(1)) != got:
                fails.append(("anchor-mismatch", r["idx"], r["token"], oldl, hits, r["loc"]))
                continue
            c_anchor += 1

    n_anchor_rows = sum(1 for r in rows if re.search(r"`:(\d+)`", r["loc"]))
    print()
    print("check R1 行是真的          : %d/%d" % (c_line, len(rows)))
    print("check R2 映射符合 R1/R2    : %d/%d" % (c_rule, len(rows)))
    print("check R3 现行文件存在      : %d/%d" % (c_target, len(rows)))
    print("check R4 行号锚点换算正确  : %d/%d" % (c_anchor, n_anchor_rows))
    print("failures                  :", len(fails))
    for f in fails[:20]:
        print("   ", f)
    verdict = "PASS" if (not fails and row_set == repo_set) else "FAIL"
    print("RESULT:", verdict, "(%d rows, %d failures)" % (len(rows), len(fails)))
    sys.exit(0 if verdict == "PASS" else 1)


if __name__ == "__main__":
    main()
PY
```

### V6 · **「本表不是第二份 ABI 基线」的可执行验证**

把现行基线的**每一条条目行**当固定串，去本表里做**整行精确匹配** ⇒ 命中数**必须 = 0**（本表只给路径 + 定位规则 + 核对命令，**零条条目正文**）。

```sh
cd /mnt/e/MiniMax/XF
MAP=docs/DEFECTS/evidence/abi_old_path_map.md
total=0
for f in docs/ABI/XF_0.2.0-*.txt; do
  grep -v '^#' "$f" | grep -v '^[[:space:]]*$' > /tmp/abi_entries.txt
  n=$(grep -c . /tmp/abi_entries.txt)
  hits=$(grep -F -x -f /tmp/abi_entries.txt "$MAP" | wc -l)
  echo "  $f  entry lines=$n  verbatim-in-map=$hits"
  total=$((total + hits))
done
echo "total verbatim ABI entry lines found in the map = $total"
[ "$total" -eq 0 ] && echo 'RESULT: PASS (本表零条 ABI 条目正文)' || echo 'RESULT: FAIL'
```

---

## 9. 回归确认（**不是达成判据**）

本单**不改任何 ABI 条目内容**（只产出路径→路径映射）⇒ ABI 基线应**零漂移**。按队列验收要求附上回归读数：

```sh
cd /mnt/e/MiniMax/XF
python3 tools/abi.py --check ; echo "rc=$?"
python3 tools/plancheck.py ; echo "rc=$?"
```

---

## 10. 关联章节

- `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md`（W33 交稿 · §10 **Q1 / Q3** · 只读）
- `docs/DEFECTS/D-10-dense-rulings.md`（**裁定 190 ③**（方案甲）· **裁定 208 ③**（Q1 裁定）· 只读）
- `docs/BACKLOG/queue.json`（队列项 `DOC-ABI-OLD-PATH-READABLE`）
- `docs/DEFECTS/evidence/hdr_line_ref_audit.md`（§4 **A1 = 27** 的来源 · 只读）
- `docs/ABI/XF_0.2.0-*.txt`（**现行基线** · 只读 · 冻结面）

---

*本件由 `DOC-ABI-OLD-PATH-READABLE` 组员产出 · 实测于 commit `658466c97db5ebd6dd0cbe427555a57fc22f4c15` · 全量 326 个 path-token / 316 行 / 27 份宿主文档 · 零未映射 · 零未换算。*
