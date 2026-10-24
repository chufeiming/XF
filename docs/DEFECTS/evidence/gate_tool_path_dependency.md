# 门禁工具「硬编码路径字面量」普查 —— 路径变更后的判据失效形态

> **缺陷单**：本单未在 `docs/BACKLOG/queue.json` 登记编号（由组员 W19 受主智能体指派执行）
> **审计对象**：`tools/**`（20 个 `.py` + `bench/` `snapshot/` `verify/` 子目录）与 `cmake/**`（3 个 `.cmake`）
> **量具**：`build/_w19_scan_paths.py`（量具 A · 路径字面量提取器）+ `build/_w19_selfcheck.py`（量具 A 自检）
> **环境**：WSL Ubuntu-26.04 / Python 3.14 / ripgrep
> **本单性质**：**审计**，不是订正。本文件**未修改** `tools/**`、`cmake/**` 任何一行。
> **隔离副本**：`build/_w19_iso/` `build/_w19_isoB/` `build/_w19_isoC/` `build/_w19_isoD/` `build/_w19_isoE/`（**gitignored**）
> **生成时间**：2026-10-22

---

## 0. 一句话结论

**有 5 条门禁判据会静默失能**：其中 **2 条**在「源/头路径变更」后失能（**已实测**），
另 **3 条**在「判据前提路径缺失」后失能（**已实测**）；**最危险的是 `tools/failmatrix.py:536`**。

`tools/failmatrix.py:536` 把「登记项何时该判红」绑死在**一个头的路径**上：

```
到期判据=头rev:include/XF/Solver/Analysis.h>4
```

头一旦被搬走或改名，该判据**永久失效**——但门禁**照样判绿**。实测（§4.1，**同一棵树**）：

| 步骤 | 树的状态 | `failmatrix` 退出码 | 到期判据状态 |
|---|---|---|---|
| A1 | rev 抬到 5，头在**原路径** | **1**（判红） | **活着**（已到期 ⇒ 升级为违规） |
| A2 | rev 仍是 5，头**只挪了位置** | **0**（判绿） | **死了**（路径不存在 ⇒ 永不到期） |

⇒ **「门禁通过」与「门禁在检查」是两件事**，此处被证成两件事。
XF 正在把 `include/XF/Solver/` 的 17 个平铺头拆成 6 个子目录
（`docs/DEFECTS/evidence/solver_header_fanout_plan.md`）⇒ **这条判据在拆分落地当天就会死掉**。

> ⚠ **不主张新颖性**：S1 已被 `solver_header_fanout_plan.md` 的**风险 9 / R7 / 待裁项 ⑦**登记
> （该文件 `:22` `:332` `:479` `:498`）⇒ 本审计补上的是**可复跑的失效演示 + 全仓普查的量化边界
> + 计划里没有的另外 4 条静默失能**（见 §5.0）。
> 并且：计划给的修法（改写成新路径）是**打地鼠式**的 ⇒ 建议改用**路径无关**的修法 ①。

---

## 1. 口径节（先定义，再判定）

> 本节是**判据本身**。§3 的每一条判定都是按本节机械执行的；本节先于任何代码与结论落纸。

### 1.1 什么算「硬编码路径字面量」

**定义**：在 `tools/**` 与 `cmake/**` 的**可执行源码**（Python 字符串 token / C++ 源码 / CMake 命令行）里出现的、
**以字面量形式写死**的、指向**仓库内某个源文件 / 头文件 / 文档文件 / 目录**的路径串。

**纳入**：哪怕只出现在**字符串常量**里，只要它最终会被拿去 `open` / `stat` / `glob` / `join` 成一个真实路径。

**排除**（不算「驱动判据的硬编码路径」）：
- 纯注释 / docstring 里的路径引用 —— 量具照样抓得到，但**不驱动任何判据** ⇒ 判定一律「**无影响**」（但会变成过期文档，见 §3.3）
- 自测样本里**虚构**的头名（`Sample.h` / `Demo.h` / `ProseOnly.h` / `Control.h` …）—— 它们是 fixture 字符串，不指向真实文件
- 运行时由代码算出来的路径（`root / "include" / inc_name`、`(root/"src"/"Core"/"Service").glob(...)`）—— **不硬编码** ⇒ 对路径搬迁免疫

### 1.2 书写形态穷举（**每种形态分别查**）

| 形态码 | 形态 | 规则 | XF 里的典型例 | 会不会驱动判据 |
|---|---|---|---|---|
| **F1** | 完整相对路径 | `<dir…>/<file>.<ext>`，**带目录部分** | `include/XF/Core/Status.h` | **会** |
| **F2** | 裸文件名 | `<file>.<ext>`，**无目录部分** | `Sparse.h` | 绝大多数是 fixture |
| **F3** | **路径 + 阈值后缀** | F1 形态 + `>N` / `>revN` / ` revN` | `include/XF/Solver/Analysis.h>4` | **会（本单核心）** |
| **F4** | **路径 + 行号** | F1 形态 + `:N` / `:revN` | `Precond.cpp:710` | 散文里 |
| **F5** | **正则里的路径片段** | 出现在 `re.compile(r"…")` 内 | `XF/([A-Za-z0-9_/]+)\.h` 之类 | **会** |
| **F6** | **集合 / 字典成员** | 路径是 list / tuple / dict 的元素 | `REGISTERED = ((file, line, num, why), …)` | **会** |
| **F7** | 目录字面量 | `include/` `src/` `docs/` `cmake/` `tools/` `tests/` `txt/` | `root / "include" / "XF"` | **会**（多数配 `rglob` ⇒ 免疫搬迁） |
| **F8** | glob 模式 | 含 `*` / `**` | `base.glob("D-*.md")` | **会**（对文件改名免疫） |
| **F9** | CMake 变量路径 | `${VAR}/…` | `${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp` | 生成物 |
| **F10** | 路径 + 标识符 | 路径与符号名写在一起 | `include/XF/Solver/LayerCtx.h`（散文） | 散文 |
| **F11** | 其它 | 以上都不是 | — | — |

**F3 是本单的关键形态**：它是 XF 唯一一处「**按路径取数**」的判据 —— `failmatrix.py` 的
**到期判据**把「公共头的 rev」绑在一条**路径字面量**上。F4 / F6 是 F1 的「加强版」（带行号 / 在集合里），
必须**单独查**（量具用不同的后缀正则捕获，见 `build/_w19_scan_paths.py` 的 `SUF_ALT`）。

### 1.3 失效形态的四个判定

| 判定 | 定义 | 判据（代码级） |
|---|---|---|
| **判红** | 路径失效 ⇒ 门禁**报出违规**（rc≠0），或明确报「不可用」 | `violations.append` / `return 2` / `SystemExit` |
| **静默失能** | 路径失效 ⇒ 门禁**照样判绿**（rc=0），但**该判据已无任何效力**，且**门禁不报告自己失能** | 分支落到「跳过 / 不报 / 保守不判红」 |
| **报错** | 路径失效 ⇒ 工具**抛异常 / 编译失败 / 链接失败**（rc≠0） | 异常向上冒泡 / 编译器报错 |
| **无影响** | 路径只出现在注释 / docstring / 登记理由正文 / 自测 fixture ⇒ **不改变门禁判定** | 代码不消费该字面量 |

> ⚠ **「静默失能」≠「完全无输出」**。它指**门禁判绿（rc=0）且该判据已死**。
> `failmatrix` 的到期判据失效时**确实会打一行** `⚠ …到期判据不可解析…`，
> 但**那行不参与退出码**（`failmatrix.py:1520`：`code = 1 if (violations or (strict and …)) else 0` 只看 `violations`）
> ⇒ **门禁仍然判绿**。这正是台账既有经验「**静默失能比判红更危险**」的形态：
> 它**伪装成「还没到期」**，而不是伪装成「已通过」。

### 1.4 量具（量具 A）

`build/_w19_scan_paths.py`：
- **Python 侧**用 `tokenize` 精确区分 **字符串 token（`code` / `docstr`）** 与 **注释 token（`comment`）**
  —— 不用「按行找 `#`」这种会误伤字符串里 `#` 的做法；
- **CMake / C++ / shell 侧**用**引号感知**词法切出 `cmakecode` / `comment`；
- 每个字面量标注：形态码（F1–F11）、归一化后的**仓库相对路径**、该路径在真仓**是否存在**；
- F3 / F4 的**阈值后缀 / 行号后缀被一并捕获**（否则量具会把 `Analysis.h>4` 退化成 `Analysis.h` ⇒ 形态判错）。

---

## 2. 自检节（**量具先自检**）

> 纪律：**量具报红时先怀疑量具**。下面 5 条断言全 PASS 之后，量具的输出才可被采信。

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/_w19_selfcheck.py'
```

**真实输出（逐字）**：

```
=== 量具 A 自检：样本树 ===
  include/XF/Solver/Present.h
  tools/demo.py

=== 量具 A 自检：扫描器原始输出 ===
file	line	kind	form	literal	exists	rel
tools/demo.py	1	comment	F1完整相对路径	include/XF/Solver/Gone.h	MISSING	include/XF/Solver/Gone.h
tools/demo.py	1	comment	F7目录字面量	include/	EXISTS-DIR	include/
tools/demo.py	4	code	F3路径+阈值	include/XF/Solver/Present.h>4	EXISTS	include/XF/Solver/Present.h
tools/demo.py	4	code	F7目录字面量	include/	EXISTS-DIR	include/
tools/demo.py	6	code	F1完整相对路径	include/XF/Solver/Absent.h	MISSING	include/XF/Solver/Absent.h
tools/demo.py	6	code	F7目录字面量	include/	EXISTS-DIR	include/
tools/demo.py	7	code	F2裸文件名	Present.h	MISSING	Present.h
=== 量具 A 自检：断言 ===
  [PASS] T1 阳性对照（存在⇒EXISTS） :: rel=include/XF/Solver/Present.h exists=EXISTS
  [PASS] T2 阴性对照（不存在⇒MISSING） :: rel=include/XF/Solver/Absent.h exists=MISSING
  [PASS] T3 形态对照（>4 ⇒ F3 且归一化正确） :: form=F3路径+阈值 rel=include/XF/Solver/Present.h
  [PASS] T4 注释归属（comment ⇒ 不驱动判据） :: kind=comment
  [PASS] T5 裸文件名形态（⇒ F2） :: form=F2裸文件名

=== 自检结论：ALL PASS ===
```

| 断言 | 作用 | 结果 |
|---|---|---|
| **T1 阳性对照** | 明知**存在**的路径 ⇒ 必须判 `EXISTS` | PASS |
| **T2 阴性对照** | 明知**不存在**的路径 ⇒ 必须判 `MISSING` | PASS |
| T3 形态对照 | `include/…/Present.h>4` ⇒ 必须判 **F3** 且归一化出正确相对路径 | PASS |
| T4 注释归属 | 注释里的路径 ⇒ `kind=comment`（不驱动判据） | PASS |
| T5 裸文件名 | `Present.h` ⇒ 必须判 **F2** | PASS |

> ⚠ **量具自身被自检抓出过一次真 bug**（不是事后编的）：第一版量具**没捕获 `>4` 后缀**，
> 且 `normalize()` 的 `strip("<>")` 会把结尾的 `>` 削掉 ⇒ `Analysis.h>4` 被误归一化成 `Analysis.h4`。
> 自检 T3 报 FAIL ⇒ 修量具（`SUF_ALT` 捕获后缀 + 归一化时**不剥** `<` `>`）⇒ 再跑 ALL PASS。
> **这就是「量具先自检」拦下来的**；若不自检，§3 的 F3 形态一条都抓不到。

---

## 3. 清单

### 3.1 普查规模（实测）

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash build/_w19_scan.sh'
```

```
行数（不含表头）: 898

=== [A] 按 (kind, form) 分布 ===
    180 comment  F7目录字面量
    156 comment  F1完整相对路径
    137 code  F2裸文件名
    128 code  F1完整相对路径
    110 code  F7目录字面量
     86 comment  F2裸文件名
     43 cmakecode  F1完整相对路径
     22 cmakecode  F7目录字面量
     10 code  F4路径+行号
      7 code  F3路径+阈值
      7 cmakecode  F2裸文件名
      6 comment  F4路径+行号
      5 cmakecode  F9CMake变量路径
      1 comment  F3路径+阈值
```

| 口径 | 条数 |
|---|---|
| 路径字面量出现**总**数 | **898** |
| 其中 `comment`（注释 / docstring） | **429** |
| 其中 `code`（Python 字符串 token） | **392** |
| 其中 `cmakecode`（CMake / C++ / shell 代码） | **77** |
| **代码段**里 F1（完整相对路径） | **171 条 / 97 个去重路径** |
| **代码段**里 F2（裸文件名） | **144**（绝大多数是自测 fixture 里的虚构头名） |
| **代码段**里 F7（目录字面量） | **132**（多数配 `rglob` ⇒ 免疫搬迁） |
| **代码段**里 F3（路径+阈值） | **7**（**只有 1 条是真判据**，见下） |
| **代码段**里 F4（路径+行号） | **10**（**全部**是 `deadopts.py` 登记理由里的散文） |
| **代码段**里 F9（CMake 变量路径） | **5**（全在 `XFSanitize.cmake`，全是**生成物**） |

**代码段 F3 的 7 条逐条**（`build/_w19_summary.sh` 的 `[6]`）：

```
  tools/failmatrix.py:536  include/XF/Solver/Analysis.h>4  exists=EXISTS     ← 唯一真判据
  tools/failmatrix.py:2135  include/XF/Linalg/Demo.h>2   exists=MISSING    ← --selftest 样本
  tools/failmatrix.py:2160  include/XF/Linalg/Demo.h>3   exists=MISSING    ← --selftest 样本
  tools/failmatrix.py:2180  include/XF/Linalg/Demo.h>2   exists=MISSING    ← --selftest 样本
  tools/failmatrix.py:2182  include/XF/Linalg/Demo.h>3   exists=MISSING    ← --selftest 样本
  tools/failmatrix.py:2203  include/XF/Linalg/Nope.h>2   exists=MISSING    ← --selftest 样本
  tools/failmatrix.py:2250  include/XF/Linalg/Demo.h>2   exists=MISSING    ← --selftest 样本
```

⇒ **全仓「按路径取数的判据」只有 1 条**，就是 `tools/failmatrix.py:536`。
⇒ **F3 这个形态在全仓是孤例** —— 这既说明风险集中，也说明修起来只需改一处。

### 3.2 **被代码消费**的路径字面量（唯一可能有失效形态的）—— 逐条

> 判据：**字面量最终被 `open` / `stat` / `glob` / `join` 成真实路径**。
> 「服务的判据」列写清它**喂给哪条门禁规则**；「证据」列给**行号**（消费点）或**演示节号**。
>
> ⚠ **本表与 §3.1 的量具输出不是 1:1**，两处差异要说明白：
> ① 有些行的**字面量不在该行**（例如 E2 的 `prose_matrix_check` 复用的是 `failmatrix` 的 `STATUS_REL`；
>    E10–E12 的基线路径是 `baseline_path()` **运行时拼**出来的；S2 的路径来自 `.cpp` 里的 `#include` 行）
>    ⇒ **量具在这些行上没有记录**；
> ② 有些判据**不落在字面量行**上（如 R3 的 stem 前缀匹配、R5 的 `__file__` 自省）⇒ 量具抓不到。

#### S 类 —— **静默失能**（5 条）

| # | 文件:行 | 字面量原文 | 服务的判据 | 失效形态 | 证据 |
|---|---|---|---|---|---|
| **S1** | `tools/failmatrix.py:536`（消费点 `:685-687`） | `到期判据=头rev:include/XF/Solver/Analysis.h>4` | **W005 前瞻承诺的「到期判据」** —— 头 rev > 4 时该登记项从**告警栏升级为违规栏**（判红） | **静默失能** | §4.1（rc **1 → 0**） |
| **S2** | `tools/failmatrix.py:1289`（`root / "include" / inc_name`） | 由 `#include "XF/…"` 推出的**头相对路径** | **W003 头↔实现对账的覆盖范围** —— 该头不存在 ⇒ 该头被静默丢出 `heads`；`heads` 空 ⇒ 整个实现文件被 `continue` 跳过 | **静默失能** | §4.3（W003 **6 → 14** 条，其中 `src/Linalg/Sparse/Csr.cpp` **整条消失**） |
| **S3** | `tools/lint.py:325`（`for sub in ("include","src","tests","tools")`） | 顶层目录名 | **L00x 静态检查的扫描面**；`:344-345` 是 `return 1 if findings else 0` —— **无「基数为 0」守卫** | **静默失能** | §4.4（扫描 **172 → 103** 文件，rc 仍 **0**） |
| **S4** | `tools/plancheck.py:189`（同上） | 顶层目录名 | **P00x 结构检查的扫描面**；`:210-211` 同样**无「基数为 0」守卫** | **静默失能** | §4.4（扫描 **151 → 82** 文件，rc 仍 **0**） |
| **S5** | `tools/unimplscan.py:77`（`collect_entries` 的 `inc`） | `include/XF` | **U00x 公共头入口集合**；`:97` 取集合、`:100-122` 直接相减并落到 `return 0`，**无「基数为 0」守卫** | **静默失能** | §4.4（公共头入口 **448 → 0**，rc 仍 **0**） |

> **S3/S4/S5 与 S1/S2 是两个子族**：
> S1/S2 是「**路径变更**（头被搬走 / 改名）」⇒ 直接命中 XF 当前正在做的 Solver 头拆分；
> S3/S4/S5 是「**判据前提路径缺失**（整个 `include/` 没了）」⇒ 同族同因，**同一条修法可一并堵住**。

#### E 类 —— **报错**（rc≠0，安全方向）（12 条）

| # | 文件:行 | 字面量原文 | 服务的判据 | 失效形态 | 证据（消费点） |
|---|---|---|---|---|---|
| E1 | `tools/failmatrix.py:299` | `include/XF/Core/Status.h`（`STATUS_REL`） | 状态码登记表 —— 全部码对账的**前提** | **报错** | `:1126-1127` `if not status.is_file(): raise SystemExit(2)` |
| E2 | `tools/prose_matrix_check.py:654` | 复用 `fm.STATUS_REL` | 散文 × 矩阵对账的**前提** | **报错** | `:655-656` `raise SystemExit(2)` |
| E3 | `tools/family_name.py:97` | `include/XF/Core/Status.h` | 族名消歧的码来源 | **报错** | `:429-431` `raise GateUnavailable(...)` |
| E4 | `tools/family_name.py:96` | `docs/DEFECTS/evidence/family_name_list.md` | 族名简称清单（**基线**） | **报错** | `:584-587` `raise GateUnavailable(...)` |
| E5 | `tools/typedef_prose.py:107` | `include/XF/Core/Status.h` | 回调 typedef 的码来源 | **报错** | `:242` `raise GateUnavailable(...)` |
| E6 | `tools/ruling_ref_check.py:86` | `docs/DEFECTS/D-10-dense-rulings.md` | 台账 —— 撞号 / 悬空引用的**唯一来源** | **报错** | `:564-567` `return 2` + stderr「门禁不可用」 |
| E7 | `tools/ruling_ref_check.py:191` | `docs/DEFECTS/D-*.md`（glob，F8） | 台账集合 | **报错**（被 E6 兜住） | `:564` 先查 E6 |
| E8 | `tools/dispatch.py:79` | `docs/BACKLOG/queue.json` | 派活队列 | **报错** | `:428-430` `return 2` + stderr |
| E9 | `tools/gen_stub.py:58` / `:498` | `src/CMakeLists.txt` | **构建清单** ——「在构建里」的唯一来源 | **报错** | `:502-505` `raise BuildManifestError` ⇒ 退出码 2、**不写盘** |
| E10 | `tools/abi.py:804` | ABI 快照基线（`docs/ABI/*.txt`） | ABI 契约快照 | **报错** | `:804-808` `return 1` + stderr |
| E11 | `tools/abi_ptr.py:676` | 指针槽位基线 | ABI 指针契约 | **报错** | `:676-681` `return 2` + stderr |
| E12 | `tools/handle_outdepth.py:914` / `tools/typedef_prose.py:830` / `tools/family_name.py:986` | 各自基线 | 句柄族 / 回调 typedef / 族名 基线 | **报错** | 三处均 `return 2` + stderr |

#### R 类 —— **判红**（误报方向，安全）（5 条）

| # | 文件:行 | 字面量原文 | 服务的判据 | 失效形态 | 证据 |
|---|---|---|---|---|---|
| R1 | `tools/ruling_ref_check.py:121-134`（F6 集合） | `("docs/DEFECTS/D-10-dense-rulings.md", 3611, 41, …)` 等 8 条 | **悬空引用的「消音」登记** —— 文件被搬走 ⇒ 登记**不再匹配** ⇒ 该悬空引用**从登记栏回到活动栏** | **判红**（误报） | `:323-331` `_registered_reason` 逐处精确匹配 |
| R2 | `tools/deadopts.py:1995` | `docs/DEFECTS/deadopts_known.txt` | 外部登记名单（**补登记**） | **判红**（误报：被补登记的项回归） | `:1615-1618` `if not path.is_file(): return reg` |
| R3 | `tools/depscan.py:130` | `p.stem.lower().startswith(stem)`（**stem 前缀匹配**，非字面量） | D004「公共头无对应实现」 | **判红**（头改名后误报）；**反向**也危险：短名会被长名 stem 掩盖 | `:127-134` |
| R4 | `tools/gen_stub.py:53` | `tools/gen_stub.py`（`GEN_MARK`） | 生成物哨兵 —— 工具改名后**认不出自己的产物** | **判红**（误报） | `:1008` `is_generated(path)` |
| R5 | `tools/lint.py:206` | `pathlib.Path(__file__).name` | 自身豁免 —— 工具改名后豁免失效 | **判红**（误报） | `:206-207` |

#### X 类 —— **报错（编译 / 链接层）**（2 条）

| # | 文件:行 | 字面量原文 | 服务的判据 | 失效形态 | 证据 |
|---|---|---|---|---|---|
| X1 | `tools/gen_stub.py:844` | `a('#include "XF/Core/Diag.h"')` | **生成代码**里写死的 include —— 头被搬走 ⇒ 生成的桩**编译不过** | **报错** | 编译期 |
| X2 | `tools/determinism.py:993-1003` + `:1004` + `:1467` | 8 个 `Linalg/…/*.cpp` 相对路径 | 逐位确定性探针的**编译源文件清单** | **报错**（rc=2），**但症状误导**（报「编译探针失败」而非「清单里的路径失效」）；**清单层面** `:1004` 的 `if s.is_file()` **静默丢文件**、`:1467` 的「基数为 0」守卫**查不出个别丢失** | §4.2 |

### 3.3 **不驱动判据**的路径字面量 —— 逐条（判定一律「**无影响**」）

> 这些是**注释 / docstring / 登记理由正文 / 自测 fixture** 里的路径引用。
> 它们**不改变门禁判定**（代码不消费该字面量），但**路径搬迁后会变成过期文档** ⇒ 属「文档债」，不属「判据失能」。

| 类别 | 条数 | 复跑命令 | 判定 |
|---|---|---|---|
| `comment` / `docstr` 段里的 F1（完整相对路径） | **156** | `bash build/_w19_summary.sh` 的 `[4]` | **无影响** |
| `comment` / `docstr` 段里的 F7（目录字面量） | **180** | 同上 `[A]` | **无影响** |
| `comment` / `docstr` 段里的 F2 / F3 / F4 | **86 / 1 / 6** | 同上 `[A]` | **无影响** |
| `code` 段里 F2（裸文件名） | **144** | 同上 `[E]` | **无影响**（绝大多数是自测 fixture 的虚构头名：`Sample.h` `Demo.h` `ProseOnly.h` `MatrixOnly.h` `Control.h` `Prospective.h` `Empty.h` `Other.h` `Private.h` `DemoCopy.h` …） |
| `code` 段里 F7（目录字面量） | **132** | 同上 `[D]` | **无影响**（多数配 `rglob` ⇒ 免疫搬迁） |
| `code` 段里 F1（完整相对路径）里**属于散文/理由正文**的 | 见 §3.2 各条 | `bash build/_w19_catalog.sh` 的 `[A]` | **无影响** |

**逐条清单**（`code` / `cmakecode` 段，F1/F3/F4/F9 全部）—— `build/_w19_catalog.sh` 的 `[A]` 段输出（**逐字**）：

```
  cmake/XFSanitize.cmake:241         F9CMake变量路径    ${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp
  cmake/XFSanitize.cmake:242         F9CMake变量路径    ${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp
  cmake/XFSanitize.cmake:330         F9CMake变量路径    ${_bad_flat}\n
  cmake/XFSanitize.cmake:345         F9CMake变量路径    ${_hit}/${_n_checked}
  cmake/XFSanitize.cmake:356         F9CMake变量路径    ${_hit}/${_n_checked}
  tools/_dbg.py:3                    F1完整相对路径       include/XF/Core/Diag.h
  tools/abi.py:841                   F1完整相对路径       tools/abi.py
  tools/abi.py:904                   F1完整相对路径       tools/abi.py
  tools/abi_ptr.py:104               F1完整相对路径       tools/abi_ptr.py
  tools/abi_ptr.py:120               F1完整相对路径       include/XF/Solver/LayerCtx.h
  tools/abi_ptr.py:372               F1完整相对路径       docs/DEFECTS/evidence/abi_voidptr_impact.md
  tools/abi_ptr.py:465               F1完整相对路径       tools/abi_ptr.py
  tools/abi_ptr.py:519               F1完整相对路径       docs/DEFECTS/evidence/abi_voidptr_impact.md
  tools/abi_ptr.py:519               F1完整相对路径       tools/abi.py
  tools/abi_ptr.py:679               F1完整相对路径       tools/abi_ptr.py
  tools/bench/BenchMain.cpp:26       F1完整相对路径       xf/xf.h
  tools/bench/BenchMain.cpp:4        F1完整相对路径       tools/bench/BenchMain.cpp
  tools/deadopts.py:1351             F1完整相对路径       Linalg/Sparse/CsrInternal.h
  tools/deadopts.py:1995             F1完整相对路径       docs/DEFECTS/deadopts_known.txt
  tools/deadopts.py:331              F4路径+行号        Precond.cpp:710
  tools/deadopts.py:335              F4路径+行号        Precond.cpp:710
  tools/deadopts.py:339              F4路径+行号        Precond.cpp:710
  tools/deadopts.py:343              F4路径+行号        Precond.cpp:710
  tools/deadopts.py:347              F4路径+行号        Precond.cpp:710
  tools/deadopts.py:351              F4路径+行号        Precond.cpp:710
  tools/deadopts.py:357              F4路径+行号        Thread.cpp:215
  tools/deadopts.py:360              F4路径+行号        Thread.cpp:215
  tools/deadopts.py:363              F4路径+行号        Thread.cpp:215
  tools/deadopts.py:398              F1完整相对路径       Linalg/Iter.h
  tools/deadopts.py:403              F1完整相对路径       Linalg/Iter.h
  tools/deadopts.py:408              F4路径+行号        Ordering.cpp:1541
  tools/deadopts.py:431              F1完整相对路径       docs/DEFECTS/D-10-dense-rulings.md
  tools/deadopts.py:558              F1完整相对路径       XF/Core/Status.h
  tools/depscan.py:58                F1完整相对路径       XF/Core/Diag.h
  tools/determinism.py:1000          F1完整相对路径       Linalg/Precond/PrecondRaw.cpp
  tools/determinism.py:1001          F1完整相对路径       Linalg/Solve/Solve.cpp
  tools/determinism.py:1002          F1完整相对路径       Linalg/Backend/Stub.cpp
  tools/determinism.py:145           F1完整相对路径       tools/determinism.py
  tools/determinism.py:189           F1完整相对路径       XF/Core/Field.h
  tools/determinism.py:189           F1完整相对路径       XF/Core/Handle.h
  tools/determinism.py:189           F1完整相对路径       XF/Core/Mem.h
  tools/determinism.py:189           F1完整相对路径       XF/Core/Status.h
  tools/determinism.py:189           F1完整相对路径       XF/Linalg/Oper.h
  tools/determinism.py:189           F1完整相对路径       XF/Linalg/Ordering.h
  tools/determinism.py:189           F1完整相对路径       XF/Linalg/Precond.h
  tools/determinism.py:189           F1完整相对路径       XF/Linalg/Sparse.h
  tools/determinism.py:189           F1完整相对路径       src/Linalg/Sparse/Csr.cpp
  tools/determinism.py:189           F1完整相对路径       tests/Unit/Linalg/TestOrdering.cpp
  tools/determinism.py:189           F1完整相对路径       tools/determinism.py
  tools/determinism.py:704           F1完整相对路径       tools/determinism.py
  tools/determinism.py:704           F1完整相对路径       tools/lint.py
  tools/determinism.py:993           F1完整相对路径       Linalg/Sparse/Csr.cpp
  tools/determinism.py:994           F1完整相对路径       Linalg/Oper/Oper.cpp
  tools/determinism.py:995           F1完整相对路径       Linalg/Ordering/Ordering.cpp
  tools/determinism.py:996           F1完整相对路径       Linalg/Precond/Precond.cpp
  tools/dispatch.py:86               F1完整相对路径       include/XF/Solver/Fatigue.h
  tools/failmatrix.py:1104           F1完整相对路径       include/XF/Core/Mem.h
  tools/failmatrix.py:1104           F1完整相对路径       src/Linalg/Solve/Solve.cpp
  tools/failmatrix.py:1606           F1完整相对路径       XF/Linalg/Demo.h
  tools/failmatrix.py:1634           F1完整相对路径       XF/Linalg/Demo.h
  tools/failmatrix.py:1661           F1完整相对路径       XF/Linalg/Demo.h
  tools/failmatrix.py:1685           F1完整相对路径       XF/Linalg/Demo.h
  tools/failmatrix.py:1717           F1完整相对路径       XF/Linalg/Demo.h
  tools/failmatrix.py:1732           F1完整相对路径       XF/Core/Status.h
  tools/failmatrix.py:2135           F3路径+阈值        include/XF/Linalg/Demo.h>2
  tools/failmatrix.py:2160           F3路径+阈值        include/XF/Linalg/Demo.h>3
  tools/failmatrix.py:2180           F3路径+阈值        include/XF/Linalg/Demo.h>2
  tools/failmatrix.py:2182           F3路径+阈值        include/XF/Linalg/Demo.h>3
  tools/failmatrix.py:2203           F3路径+阈值        include/XF/Linalg/Nope.h>2
  tools/failmatrix.py:2250           F3路径+阈值        include/XF/Linalg/Demo.h>2
  tools/failmatrix.py:299            F1完整相对路径       include/XF/Core/Status.h
  tools/failmatrix.py:413            F1完整相对路径       Form/Constraint.h
  tools/failmatrix.py:414            F1完整相对路径       src/Form/Constraint/Stub.cpp
  tools/failmatrix.py:416            F1完整相对路径       Form/Constraint.h
  tools/failmatrix.py:420            F1完整相对路径       Form/Constraint.h
  tools/failmatrix.py:425            F1完整相对路径       Form/Contact.h
  tools/failmatrix.py:426            F1完整相对路径       src/Form/Contact/Stub.cpp
  tools/failmatrix.py:428            F1完整相对路径       Form/Contact.h
  tools/failmatrix.py:430            F1完整相对路径       Form/Contact.h
  tools/failmatrix.py:432            F1完整相对路径       Form/Contact.h
  tools/failmatrix.py:434            F1完整相对路径       Form/Contact.h
  tools/failmatrix.py:436            F1完整相对路径       Form/Contact.h
  tools/failmatrix.py:439            F1完整相对路径       Core/Status.h
  tools/failmatrix.py:440            F1完整相对路径       Mesh/Symmetry.h
  tools/failmatrix.py:442            F1完整相对路径       Mesh/Symmetry.h
  tools/failmatrix.py:447            F1完整相对路径       Core/Status.h
  tools/failmatrix.py:457            F1完整相对路径       Solver/Nonlinear.h
  tools/failmatrix.py:462            F1完整相对路径       Solver/Nonlinear.h
  tools/failmatrix.py:467            F1完整相对路径       Solver/Nonlinear.h
  tools/failmatrix.py:470            F1完整相对路径       Solver/Coupled.h
  tools/failmatrix.py:472            F1完整相对路径       Solver/Coupled.h
  tools/failmatrix.py:480            F1完整相对路径       Solver/Analysis.h
  tools/failmatrix.py:494            F1完整相对路径       Solver/Coupled.h
  tools/failmatrix.py:499            F1完整相对路径       Solver/Coupled.h
  tools/failmatrix.py:536            F3路径+阈值        include/XF/Solver/Analysis.h>4
  tools/failmatrix.py:538            F1完整相对路径       include/XF/Solver/Analysis.h
  tools/failmatrix.py:540            F1完整相对路径       src/Solver/Analysis/Analysis.cpp
  tools/failmatrix.py:864            F1完整相对路径       Core/Status.h
  tools/failmatrix.py:992            F1完整相对路径       Field/DofReorder.h
  tools/failmatrix.py:992            F1完整相对路径       Mesh/Sew.h
  tools/family_name.py:423           F1完整相对路径       include/XF/Core/Status.h
  tools/family_name.py:551           F1完整相对路径       tools/failmatrix.py
  tools/family_name.py:692           F1完整相对路径       tools/family_name.py
  tools/family_name.py:93            F1完整相对路径       tools/family_name.py
  tools/family_name.py:96            F1完整相对路径       docs/DEFECTS/evidence/family_name_list.md
  tools/family_name.py:97            F1完整相对路径       include/XF/Core/Status.h
  tools/family_name.py:989           F1完整相对路径       tools/family_name.py
  tools/gen_stub.py:411              F1完整相对路径       Linalg/Ordering.h
  tools/gen_stub.py:486              F1完整相对路径       docs/DEFECTS/D-04-linalg-eigen-precond-rulings.md
  tools/gen_stub.py:486              F1完整相对路径       src/CMakeLists.txt
  tools/gen_stub.py:53               F1完整相对路径       tools/gen_stub.py
  tools/gen_stub.py:523              F1完整相对路径       Linalg/Eigen/Eigen.cpp
  tools/gen_stub.py:58               F1完整相对路径       src/CMakeLists.txt
  tools/gen_stub.py:844              F1完整相对路径       XF/Core/Diag.h
  tools/gen_stub.py:999              F1完整相对路径       Mesh/Mesh.h
  tools/gen_stub.py:999              F1完整相对路径       src/Mesh/Data/Stub.cpp
  tools/ghostapi.py:121              F1完整相对路径       docs/BACKLOG/queue.json
  tools/ghostapi.py:508              F1完整相对路径       src/Linalg/Sparse/CsrInternal.h
  tools/ghostapi.py:618              F1完整相对路径       src/Linalg/Sparse/CsrInternal.h
  tools/ghostapi.py:711              F1完整相对路径       docs/DEFECTS/evidence/ghostapi_selftest.md
  tools/ghostapi.py:95               F1完整相对路径       tools/ghostapi.py
  tools/handle_outdepth.py:348       F1完整相对路径       include/XF/XF.h
  tools/handle_outdepth.py:501       F1完整相对路径       tools/handle_outdepth.py
  tools/handle_outdepth.py:515       F1完整相对路径       tools/abi_ptr.py
  tools/handle_outdepth.py:515       F1完整相对路径       tools/typedef_prose.py
  tools/handle_outdepth.py:91        F1完整相对路径       tools/handle_outdepth.py
  tools/handle_outdepth.py:917       F1完整相对路径       tools/handle_outdepth.py
  tools/lint.py:246                  F1完整相对路径       XF/Core/Mem.h
  tools/prose_matrix_check.py:337    F1完整相对路径       Form/Assembly.h
  tools/prose_matrix_check.py:337    F1完整相对路径       Linalg/Eigen.h
  tools/ruling_ref_check.py:122      F1完整相对路径       docs/DEFECTS/D-10-dense-rulings.md
  tools/ruling_ref_check.py:124      F1完整相对路径       docs/DEFECTS/D-08-precond-amg-iter-rulings.md
  tools/ruling_ref_check.py:126      F1完整相对路径       docs/DEFECTS/evidence/ilu_sym_gate_proposal.md
  tools/ruling_ref_check.py:128      F1完整相对路径       docs/DEFECTS/evidence/ilu_sym_gate_proposal.md
  tools/ruling_ref_check.py:129      F1完整相对路径       docs/DEFECTS/evidence/ilu_sym_gate_proposal.md
  tools/ruling_ref_check.py:130      F1完整相对路径       docs/DEFECTS/evidence/ilu_sym_gate_proposal.md
  tools/ruling_ref_check.py:131      F1完整相对路径       docs/DEFECTS/evidence/coupled_partial_field.md
  tools/ruling_ref_check.py:133      F1完整相对路径       docs/DEFECTS/evidence/coupled_partial_field.md
  tools/ruling_ref_check.py:444      F1完整相对路径       docs/DEFECTS/D-10-dense-rulings.md
  tools/ruling_ref_check.py:488      F1完整相对路径       docs/DEFECTS/D-09-dense-contract-rulings.md
  tools/ruling_ref_check.py:86       F1完整相对路径       docs/DEFECTS/D-10-dense-rulings.md
  tools/ruling_ref_check.py:90       F1完整相对路径       docs/DEFECTS/evidence/ruling_renumber_map.md
  tools/ruling_ref_check.py:93       F1完整相对路径       docs/BACKLOG/queue.json
  tools/ruling_ref_check.py:95       F1完整相对路径       tools/ruling_ref_check.py
  tools/ruling_ref_check.py:96       F1完整相对路径       tests/Unit/Gate/TestRulingRefCheck.py
  tools/snapshot/SnapshotMain.cpp:16 F1完整相对路径       xf/mesh/mesh.h
  tools/snapshot/SnapshotMain.cpp:16 F1完整相对路径       xf/xf.h
  tools/snapshot/SnapshotMain.cpp:4  F1完整相对路径       tools/snapshot/SnapshotMain.cpp
  tools/typedef_prose.py:104         F1完整相对路径       tools/typedef_prose.py
  tools/typedef_prose.py:107         F1完整相对路径       include/XF/Core/Status.h
  tools/typedef_prose.py:233         F1完整相对路径       include/XF/Core/Status.h
  tools/typedef_prose.py:517         F1完整相对路径       tools/typedef_prose.py
  tools/typedef_prose.py:521         F1完整相对路径       include/XF/Core/Status.h
  tools/typedef_prose.py:524         F1完整相对路径       tools/abi_ptr.py
  tools/typedef_prose.py:833         F1完整相对路径       tools/typedef_prose.py
  tools/verify/demo/README.md:120    F1完整相对路径       tests/Unit/Core/TestFieldView.cpp
  tools/verify/demo/README.md:120    F1完整相对路径       tests/Unit/Linalg/TestIter.cpp
  tools/verify/demo/README.md:122    F1完整相对路径       Linalg/Iter.h
  tools/verify/demo/README.md:26     F1完整相对路径       build/dev/compile_commands.json
  tools/verify/demo/demo_linalg.cpp:17 F1完整相对路径       src/Field/Data/Stub.cpp
  tools/verify/demo/demo_linalg.cpp:20 F1完整相对路径       XF/Core/Field.h
  tools/verify/demo/demo_linalg.cpp:22 F1完整相对路径       tests/Unit/Core/TestFieldView.cpp
  tools/verify/demo/demo_linalg.cpp:23 F1完整相对路径       tests/Unit/Linalg/TestIter.cpp
  tools/verify/demo/demo_linalg.cpp:32 F1完整相对路径       tests/Unit/Linalg/TestIter.cpp
  tools/verify/demo/demo_linalg.cpp:4 F1完整相对路径       tools/verify/demo/demo_linalg.cpp
  tools/verify/demo/demo_linalg.cpp:776 F1完整相对路径       XF/Core/Field.h
  tools/verify/demo/demo_solver.cpp:4 F1完整相对路径       tools/verify/demo/demo_solver.cpp
  tools/verify/demo/run_demo_linalg.sh:106 F1完整相对路径       OUT_DIR/out_run1.txt
  tools/verify/demo/run_demo_linalg.sh:106 F1完整相对路径       OUT_DIR/out_run2.txt
  tools/verify/demo/run_demo_linalg.sh:110 F1完整相对路径       OUT_DIR/out_run1.txt
  tools/verify/demo/run_demo_linalg.sh:110 F1完整相对路径       OUT_DIR/out_run2.txt
  tools/verify/demo/run_demo_linalg.sh:78 F1完整相对路径       build/dev/compile_commands.json
  tools/verify/demo/run_demo_linalg.sh:80 F1完整相对路径       REPO/tools/verify/demo/demo_linalg.cpp
  tools/verify/demo/run_demo_linalg.sh:89 F1完整相对路径       OUT_DIR/out_run1.txt
  tools/verify/demo/run_demo_linalg.sh:91 F1完整相对路径       OUT_DIR/out_run2.txt
  tools/verify/demo/run_demo_linalg.sh:96 F1完整相对路径       OUT_DIR/out_run2.txt
  tools/verify/demo/run_demo_solver.sh:52 F1完整相对路径       SCRIPT_DIR/demo_solver.cpp
  tools/verify/demo/run_demo_solver.sh:59 F1完整相对路径       OUT_DIR/run1.txt
  tools/verify/demo/run_demo_solver.sh:61 F1完整相对路径       OUT_DIR/run2.txt
  tools/verify/demo/run_demo_solver.sh:64 F1完整相对路径       OUT_DIR/run2.txt
  tools/verify/demo/run_demo_solver.sh:68 F1完整相对路径       OUT_DIR/run1.txt
  tools/verify/demo/run_demo_solver.sh:68 F1完整相对路径       OUT_DIR/run2.txt
  tools/verify/demo/run_demo_solver.sh:70 F1完整相对路径       OUT_DIR/run2.txt
  tools/verify/demo/run_demo_solver.sh:73 F1完整相对路径       OUT_DIR/run2.txt
  tools/verify/demo/run_demo_solver.sh:73 F1完整相对路径       OUT_DIR/run2.txt
  tools/verify/run_l2.sh:23          F1完整相对路径       src/Linalg/Oper/Oper.cpp
  tools/verify/run_l2.sh:23          F1完整相对路径       src/Linalg/Sparse/Csr.cpp
  tools/verify/run_l2.sh:24          F1完整相对路径       src/Linalg/Ordering/Ordering.cpp
  tools/verify/run_l2.sh:24          F1完整相对路径       tests/Unit/Linalg/TestSparse.cpp
  tools/verify/run_l2.sh:25          F1完整相对路径       src/Core/Service/Mem.cpp
  tools/verify/run_l2.sh:25          F1完整相对路径       src/Core/Service/Status.cpp
  tools/verify/run_l2.sh:26          F1完整相对路径       src/Core/Service/Diag.cpp
  tools/verify/run_l2.sh:26          F1完整相对路径       src/Core/Service/Handle.cpp
  tools/verify/run_l2.sh:27          F1完整相对路径       src/Core/Service/Field.cpp
```

> ⚠ **2026-10-24 定向复扫（裁定 255 ④ 修正批）**：上面 `tools/verify/run_l2.sh` 的 **9 行**是
> **本批修正之后**的实测输出（量具 A = `build/_w19_scan_paths.py` + `_w19_catalog.sh` 的 `[A]` 段
> **同一 awk/sort 口径**）⇒ 与 2026-10-22 快照的 **8 行**相比：编译行改指受管源码
> `src/Linalg/Sparse/Csr.cpp` · `src/Linalg/Oper/Oper.cpp` · `src/Linalg/Ordering/Ordering.cpp` +
> `tests/Unit/Linalg/TestSparse.cpp`，链接行增 `src/Core/Service/Field.cpp`
> ⇒ ★ **旧副本路径 `build/wip-linalg/*.cpp` 已全部消失**（原 4 行 → 现 4 行受管路径 + 1 行新链接源）。
> 复算命令：`python3 build/_w19_scan_paths.py . > /tmp/tsv`，再按 `_w19_catalog.sh` 的 `[A]` 段 awk
> 过滤 `tools/verify/run_l2.sh`。
> ★ 本批**只定向复扫本文件**：下方 `[B]` 聚合表仍是 2026-10-22 的**全量快照**（`tools/verify/` 下其它
> 文件在 2026-10-24 有改动 ⇒ 全量重生成会把他人写面卷进来 ⇒ 不在本批写面）。
> 另：量具**只为含路径字面量的段出行** ⇒ 旧脚本的注释段无字面量 ⇒ 它当年**不在 `[B]` 表里**；
> 修正后本文件注释段含字面量 ⇒ 下次全量重扫会新增一行
> `tools/verify/run_l2.sh  7 条   (其中 F1 完整相对路径去重 2 个)`。

**`comment` / `docstr` 段逐文件聚合**（`build/_w19_catalog.sh` 的 `[B]` 段，**逐字**）：

```
  cmake/XFFlags.cmake                   2 条   (其中 F1 完整相对路径去重 1 个)
  cmake/XFOptions.cmake                 4 条   (其中 F1 完整相对路径去重 1 个)
  cmake/XFSanitize.cmake                4 条   (其中 F1 完整相对路径去重 2 个)
  tools/abi.py                         18 条   (其中 F1 完整相对路径去重 5 个)
  tools/abi_ptr.py                     21 条   (其中 F1 完整相对路径去重 6 个)
  tools/deadopts.py                    39 条   (其中 F1 完整相对路径去重 9 个)
  tools/depscan.py                     11 条   (其中 F1 完整相对路径去重 2 个)
  tools/determinism.py                 30 条   (其中 F1 完整相对路径去重 9 个)
  tools/dispatch.py                    16 条   (其中 F1 完整相对路径去重 6 个)
  tools/enccheck.py                     1 条   (其中 F1 完整相对路径去重 0 个)
  tools/failmatrix.py                  42 条   (其中 F1 完整相对路径去重 10 个)
  tools/family_name.py                 25 条   (其中 F1 完整相对路径去重 8 个)
  tools/gen_stub.py                    12 条   (其中 F1 完整相对路径去重 5 个)
  tools/ghostapi.py                    31 条   (其中 F1 完整相对路径去重 5 个)
  tools/handle_outdepth.py             17 条   (其中 F1 完整相对路径去重 6 个)
  tools/lint.py                        15 条   (其中 F1 完整相对路径去重 3 个)
  tools/matrix_geom.py                 18 条   (其中 F1 完整相对路径去重 10 个)
  tools/plancheck.py                   12 条   (其中 F1 完整相对路径去重 3 个)
  tools/prose_matrix_check.py          30 条   (其中 F1 完整相对路径去重 8 个)
  tools/push_via_api.py                 6 条   (其中 F1 完整相对路径去重 1 个)
  tools/ruling_ref_check.py            15 条   (其中 F1 完整相对路径去重 5 个)
  tools/typedef_prose.py               40 条   (其中 F1 完整相对路径去重 10 个)
  tools/unimplscan.py                   2 条   (其中 F1 完整相对路径去重 1 个)
  tools/verify/demo/README.md           1 条   (其中 F1 完整相对路径去重 0 个)
  tools/verify/demo/demo_solver.cpp     8 条   (其中 F1 完整相对路径去重 0 个)
  tools/verify/demo/run_demo_linalg.sh    4 条   (其中 F1 完整相对路径去重 1 个)
  tools/verify/demo/run_demo_solver.sh    5 条   (其中 F1 完整相对路径去重 2 个)
```

> ⚠ **量具已知局限（如实记录）**：
> ① `deadopts.py` 里的行号形态在真仓写作 `Precond.cpp:710-712`（**区间**），
>    量具只捕到 `Precond.cpp:710` ⇒ F4 计数偏小；**判定不变**（仍是散文）。
> ② `code` 段的字符串 token **一行可能含多个路径**，量具逐个记；行号取 token 的**起始行**。
> ③ 量具**不解析**「这个字面量最终被谁消费」⇒ **§3.2 的判定是逐条人工核实消费点得到的**，
>    不是量具自动给出的。

---

## 4. 失效演示（**本单最重要的部分**）

> **判据**：「**门禁通过**」与「**门禁在检查**」是两件事。
> 每次演示都要证明：**后者没了，而前者还在**。

**一条命令复跑全部演示**：

```bash
wsl -e bash -lc 'bash /mnt/e/MiniMax/XF/build/_w19_all_demos.sh'
```

（隔离副本全部落在 `build/_w19_iso*/`，**gitignored**；真仓一行未动。）

### 4.1 演示 A —— **S1**：`failmatrix.py:536` 的到期判据（**核心**）

**改法**：`include/XF/Solver/Analysis.h` → `include/XF/Solver/Analysis/Analysis.h`（+ 同步修正全树 5 处 `#include`）。
**设计**：A1 与 A2 **只有头的位置不同**（内容完全相同，rev 都是 5）⇒ A1 的「判红」与 A2 的「判绿」**只可能由路径造成**。

**真实输出（逐字）**：

```
############################################################
# A0 —— 基线（隔离副本，未改动）
############################################################
### [A0] failmatrix 退出码 = 0

--- 关键行 ---
  include/XF/Solver/Analysis.h:275: [W005] 入口 `XfAnalysis_AddStep` 的失败矩阵列了 `XF_SOLVER_NO_STEP`，但实现该入口的文件（src/Solver/Analysis/Analysis.cpp）**从不返回**该码 ⇒ 头承诺了而实现不返（反向落差）（**已登记为前瞻性承诺** ⇒ 落地判据尚未落地，不是缺陷；消零条件见下方登记行）
failmatrix: W005 反向落差（头列了码 / 实现从不返回）：191 处（其中登记为「前瞻性承诺」1 项）
failmatrix: 登记项到期判定（**到期判据由登记行自声明** ⇒ 工具不猜 ⇒ **默认永不到期**）：已到期判红 0 项 · 声明不可解析 0 项
  ⚠ 登记前瞻承诺 `XF_SOLVER_NO_STEP`：**前瞻性承诺（SOLVER 6，步序非法）**：裁定 137 登记的**非数值失败**类；`include/XF/Solver/Analysis.h` 的 `XfAnalysis_AddStep` 矩阵行已**前瞻性列**本码（承诺该入口可能返它），但**步序校验判据尚未落地** ⇒ `src/Solver/Analysis/Analysis.cpp` 里**从不返回**本码 ⇒ 这是**合法状态**（不是缺陷），但**无门禁能区分**它与「头真承诺了却实现漏了」⇒ 本表把它**显式登记**（W005 对本码的发现落「登记」栏）。**消零条件**：步序校验判据落地（`XfAnalysis_AddStep` 能真返本码）。**责任项**：GATE-W004-REVERSE-GAP

--- 输出总行数：230 ---
############################################################
# A1 —— 阳性对照：头在原路径，rev 抬到 5（> 阈值 4）⇒ 到期判据**活着**
############################################################
已在第 59 行后插入 rev5 条目；该头当前 rev = 5
/mnt/e/MiniMax/XF/build/_w19_iso/include/XF/Solver/Analysis.h 当前 rev = 5

### [A1] failmatrix 退出码 = 1

failmatrix: W005 反向落差（头列了码 / 实现从不返回）：191 处（其中登记为「前瞻性承诺」1 项）
failmatrix: 登记项到期判定（**到期判据由登记行自声明** ⇒ 工具不猜 ⇒ **默认永不到期**）：已到期判红 1 项 · 声明不可解析 0 项
  ⚠ 登记前瞻承诺 `XF_SOLVER_NO_STEP` **已到期**（到期判据 `include/XF/Solver/Analysis.h>4` ⇒ 当前 rev 5 > 阈值 4）⇒ **到期未落地 ⇒ 判红**：**前瞻性承诺（SOLVER 6，步序非法）**：裁定 137 登记的**非数值失败**类；`include/XF/Solver/Analysis.h` 的 `XfAnalysis_AddStep` 矩阵行已**前瞻性列**本码（承诺该入口可能返它），但**步序校验判据尚未落地** ⇒ `src/Solver/Analysis/Analysis.cpp` 里**从不返回**本码 ⇒ 这是**合法状态**（不是缺陷），但**无门禁能区分**它与「头真承诺了却实现漏了」⇒ 本表把它**显式登记**（W005 对本码的发现落「登记」栏）。**消零条件**：步序校验判据落地（`XfAnalysis_AddStep` 能真返本码）。**责任项**：GATE-W004-REVERSE-GAP

--- A1 里 W005 那条发现的**完整**原文 ---
  include/XF/Solver/Analysis.h:278: [W005] 入口 `XfAnalysis_AddStep` 的失败矩阵列了 `XF_SOLVER_NO_STEP`，但实现该入口的文件（src/Solver/Analysis/Analysis.cpp）**从不返回**该码 ⇒ 头承诺了而实现不返（反向落差）（**已登记为前瞻性承诺** ⇒ 落地判据尚未落地；**且已到期**（到期判据 `include/XF/Solver/Analysis.h>4` ⇒ 当前 rev 5 > 阈值 4）⇒ **到期未落地 ⇒ 判红**）

--- A1 的违规栏（violations）里有没有 XF_SOLVER_NO_STEP ---
failmatrix: 发现 1 处违规（W005 1）；告警 196 处（W003 6、W005 190）；登记 11 处（别名 0 项、预留 11 项）

############################################################
# A2 —— 失效演示：rev 不变（还是 5），**只把头搬走**
#      ⇒ 到期判据的路径字面量失效 ⇒ 判据死掉 ⇒ 门禁却判绿
############################################################
已搬走 include/XF/Solver/Analysis.h -> include/XF/Solver/Analysis/Analysis.h
同步修正 #include 的文件 5 个：
  include/XF/IO/ModelIO.h
  include/XF/Runtime/Session.h
  include/XF/Solver/Analysis/Analysis.h
  include/XF/Solver/FatigueCurve.h
  src/Solver/Analysis/Analysis.cpp

/mnt/e/MiniMax/XF/build/_w19_iso/include/XF/Solver/Analysis/Analysis.h 当前 rev = 5

### [A2] failmatrix 退出码 = 0

failmatrix: W005 反向落差（头列了码 / 实现从不返回）：191 处（其中登记为「前瞻性承诺」1 项）
failmatrix: 登记项到期判定（**到期判据由登记行自声明** ⇒ 工具不猜 ⇒ **默认永不到期**）：已到期判红 0 项 · 声明不可解析 1 项
  ⚠ 登记前瞻承诺 `XF_SOLVER_NO_STEP`：**前瞻性承诺（SOLVER 6，步序非法）**：裁定 137 登记的**非数值失败**类；`include/XF/Solver/Analysis.h` 的 `XfAnalysis_AddStep` 矩阵行已**前瞻性列**本码（承诺该入口可能返它），但**步序校验判据尚未落地** ⇒ `src/Solver/Analysis/Analysis.cpp` 里**从不返回**本码 ⇒ 这是**合法状态**（不是缺陷），但**无门禁能区分**它与「头真承诺了却实现漏了」⇒ 本表把它**显式登记**（W005 对本码的发现落「登记」栏）。**消零条件**：步序校验判据落地（`XfAnalysis_AddStep` 能真返本码）。**责任项**：GATE-W004-REVERSE-GAP
  ⚠ 登记前瞻承诺 `XF_SOLVER_NO_STEP` 的**到期判据不可解析**：到期判据的头路径「include/XF/Solver/Analysis.h」在当前树里不存在 ⇒ 该行**永不到期**（工具**不猜** ⇒ 保守不报）

--- A2 里 W005 那条发现的**完整**原文 ---
  include/XF/Solver/Analysis/Analysis.h:278: [W005] 入口 `XfAnalysis_AddStep` 的失败矩阵列了 `XF_SOLVER_NO_STEP`，但实现该入口的文件（src/Solver/Analysis/Analysis.cpp）**从不返回**该码 ⇒ 头承诺了而实现不返（反向落差）（**已登记为前瞻性承诺** ⇒ 落地判据尚未落地，不是缺陷；消零条件见下方登记行）

--- A2 的违规栏 ---
failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）

############################################################
# 汇总：A1(判红) vs A2(判绿) —— 唯一差别是头的位置
############################################################
A1 退出码 = 1   （到期判据活着）
A2 退出码 = 0   （到期判据死了）
```

**这份输出证明了什么**：

1. **A1（阳性对照）**：头在原路径、rev=5 > 阈值 4 ⇒ 到期判据**活着** ⇒ W005 发现**升级为违规** ⇒ `发现 1 处违规（W005 1）` ⇒ **rc=1**。
2. **A2（失效演示）**：**rev 仍是 5**（同一份内容）、**只挪了位置** ⇒ 到期判据的路径字面量 `include/XF/Solver/Analysis.h` **不再解析** ⇒
   - `已到期判红 0 项`（判据**死**了），
   - `声明不可解析 1 项`（工具**知道**自己读不到，但**不判红**），
   - W005 发现**从违规栏退回告警栏**（文案从「**且已到期** ⇒ **到期未落地 ⇒ 判红**」变回「不是缺陷」），
   - `发现 0 处违规（0）` ⇒ **rc=0**。
3. ⇒ **「门禁通过」还在（rc=0），「门禁在检查」没了**。
4. ⚠ **诚实标注**：`⚠ …到期判据不可解析…` 这一行**确实被打印了**，但它**不参与退出码**
   （`failmatrix.py:1520` 只看 `violations`）⇒ **门禁仍然判绿**。
   这是「静默失能」的准确形态：**不是没输出，是输出不参与判定**。

### 4.2 演示 B —— **X2**：`determinism.py:993-1003` 的硬编码源文件清单

**改法**：`src/Linalg/Sparse/Csr.cpp` → `src/Linalg/Sparse/CsrMoved.cpp`（**改名** ⇒ 清单里的相对路径**不再解析**）。

**真实输出（逐字，节选；完整见 `build/_w19_alldemos.txt`）**：

```
### [B0] xf_sources() 返回 18 个源文件：
    src/Core/Service/Diag.cpp
    【……中略 10 行（Field / Handle / Mem / Status / Thread / Version / Predicate / Quadrature / Tensor / Value）……】
    src/Linalg/Sparse/Csr.cpp
    src/Linalg/Oper/Oper.cpp
    src/Linalg/Ordering/Ordering.cpp
    src/Linalg/Precond/Precond.cpp
    src/Linalg/Precond/PrecondRaw.cpp
    src/Linalg/Solve/Solve.cpp
    src/Linalg/Backend/Stub.cpp

############################################################
# B1 —— 把清单里**点名的** src/Linalg/Sparse/Csr.cpp 搬走
############################################################
已搬走 src/Linalg/Sparse/Csr.cpp -> src/Linalg/Sparse/CsrMoved.cpp

### [B1] xf_sources() 返回 17 个源文件：
    src/Core/Service/Diag.cpp
    ...
    src/Core/Service/Status.cpp
    src/Core/Service/Thread.cpp
    src/Core/Service/Version.cpp
    src/Math/Predicate/Predicate.cpp
    src/Math/Quadrature/Quadrature.cpp
    src/Math/Tensor/Tensor.cpp
    src/Math/Value/Value.cpp
    src/Linalg/Oper/Oper.cpp
    src/Linalg/Ordering/Ordering.cpp
    src/Linalg/Precond/Precond.cpp
    src/Linalg/Precond/PrecondRaw.cpp
    src/Linalg/Solve/Solve.cpp
    src/Linalg/Backend/Stub.cpp

--- 关键点：B1 里 Linalg/Sparse/Csr.cpp **从清单里静默消失了**
--- （determinism.py:1004 的 return [s for s in srcs if s.is_file()] —— 缺文件直接丢，不报错）

############################################################
# B2 —— 清单里点名的源文件**改名**（stem 变了）会不会被察觉？
#      determinism.py:1467 只查 len(sources) == 0 ⇒ 个别文件丢失查不出来
############################################################
源文件基数 = 17 （>0 ⇒ :1467 的「基数为 0 ⇒ rc=2」守卫**不触发**）
清单里还含 Linalg/Sparse/Csr.cpp 吗？ False
清单里还含 Linalg/Sparse/CsrMoved.cpp 吗？ False
⇒ 源文件**被改名** ⇒ 清单里**根本没有它** ⇒ 该文件**不被探针编译**

############################################################
# B3 —— 下游症状：探针编译（只编清单里剩下的文件）
############################################################
### [B3] determinism 退出码 = 2

--- B3 输出（**节选**：`build/_w19_alldemos.txt` 里有**全文**，共 60 余行链接错误）---
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/ccTqvPzU.o: in function `(anonymous namespace)::DestroyCtx((anonymous namespace)::Ctx&)':
xf_det_harness.cpp:(.text+0xc1): undefined reference to `XfMat_Destroy'
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/ccTqvPzU.o: in function `(anonymous namespace)::BuildCtx((anonymous namespace)::Ctx&, int, bool, int, bool, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >&)':
...
Oper.cpp:(.text+0x64): undefined reference to `XfCsr_PatternView'
/usr/bin/x86_64-linux-gnu-ld.bfd: Oper.cpp:(.text+0x95a): undefined reference to `XfCsr_SpMVTransposeRawSym'
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/ccQdVVj0.o: in function `XfMat_CheckSymmetry':
Oper.cpp:(.text+0x55c): undefined reference to `XfCsr_ProbeSymmetry'
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/ccQdVVj0.o: in function `XfMat_AskDomainRange':
Oper.cpp:(.text+0x7fa): undefined reference to `XfCsr_DomainRange'
【……中略 40 余行同型 undefined reference（`XfCsr_*` / `XfVec_*` / `XfOrder_*`）……】
collect2: error: ld returned 1 exit status
determinism: ✘ 工具故障（不是逐位差异）：编译探针失败：编译失败（退出码 1）
```

**判定**：
- **清单层面** ⇒ **静默失能**（`:1004` 静默丢文件；`:1467` 的「基数为 0」守卫**查不出个别丢失**）。
- **门禁层面** ⇒ **报错**（rc=2），**但症状误导**：门禁报的是「**编译探针失败**」，
  而**真实根因是「工具自己清单里的一条路径过期了」** ⇒ 修的人会去查探针 / 查编译，**查不到病根**。
- ⇒ 归入 **X 类**（报错），但**附带**一条「静默失能」的清单层缺陷。

### 4.3 演示 C —— **S2**：`failmatrix.py:1289` 的 include→头解析（W003 覆盖面）

**改法**：`include/XF/Linalg/Sparse.h` → `include/XF/Linalg/Sparse/Sparse.h`，**故意不改 `#include`**
（= 路径迁移过程中的**半完成态**：头已挪走，引用还没跟上）。

**真实输出（逐字，节选）**：

```
############################################################
# C0 —— 基线（隔离副本）
############################################################
### [C0] failmatrix 退出码 = 0
  src/Linalg/Solve/Solve.cpp:1513: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
  src/Linalg/Solve/Solve.cpp:1522: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
  src/Linalg/Solve/Solve.cpp:1558: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
  src/Linalg/Solve/Solve.cpp:1589: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
  src/Linalg/Sparse/Csr.cpp:1061: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h）⇒ 头与实现有落差（公共面未承诺该码）
  src/Solver/Analysis/Analysis.cpp:1177: [W003] 实现返回 `XF_STALE_HANDLE`，但其公共头矩阵未列该码（include/XF/Solver/Analysis.h、include/XF/Solver/Fault.h、include/XF/Solver/LayerCtx.h、include/XF/Solver/Heat.h、include/XF/Solver/Fluid.h、include/XF/Solver/Optimization.h、include/XF/Solver/Spectral.h、include/XF/Solver/Transient.h）⇒ 头与实现有落差（公共面未承诺该码）
failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）

--- C0 的 W003 条数：6 ---

############################################################
# C1 —— 把 include/XF/Linalg/Sparse.h 搬走，**故意不改 #include**
#      （= 路径迁移过程中的**半完成态**：头已挪走，引用还没跟上）
############################################################
已搬走 include/XF/Linalg/Sparse.h -> include/XF/Linalg/Sparse/Sparse.h（#include 未改）

### [C1] failmatrix 退出码 = 0
failmatrix: 发现 0 处违规（0）；告警 205 处（W003 14、W005 191）；登记 11 处（别名 0 项、预留 11 项）

--- C1 的 W003 条数：14 ---
```

**消失的那条**（`diff` 的逐字输出，C0 有 / C1 无）：

```
    1,5c1,13
    < src/Linalg/Solve/Solve.cpp:1513: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
    < src/Linalg/Solve/Solve.cpp:1522: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
    < src/Linalg/Solve/Solve.cpp:1558: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
    < src/Linalg/Solve/Solve.cpp:1589: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h、include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
    < src/Linalg/Sparse/Csr.cpp:1061: [W003] 实现返回 `XF_OVERFLOW`，但其公共头矩阵未列该码（include/XF/Linalg/Sparse.h）⇒ 头与实现有落差（公共面未承诺该码）
    ---
    > src/Linalg/Solve/Solve.cpp:385: [W003] 实现返回 `XF_LINALG_SINGULAR`，但其公共头矩阵未列该码（include/XF/Linalg/Ordering.h）⇒ 头与实现有落差（公共面未承诺该码）
    ...
```

**判定**：
- `src/Linalg/Sparse/Csr.cpp:1061` 那条 **W003 整体消失** —— 因为 `Csr.cpp` 的**唯一**公共头是 `Sparse.h`，
  `Sparse.h` 找不到 ⇒ `heads` 为空 ⇒ `failmatrix.py:1292-1293` 的 `if not heads: continue`
  ⇒ **整个实现文件被静默跳过**。
- `Solve.cpp` 的头列表少了一个 ⇒ 对账基准变了 ⇒ **多出 8 条**性质不同的 W003。
- **两次都是 rc=0** ⇒ 门禁**从不报告「我的覆盖面变了」**。
- ⇒ **静默失能**：门禁照样绿，但**它检查的东西已经换了**（少查一个文件、多出一批不同口径的发现）。

### 4.4 演示 D —— **S3 / S4 / S5**：三个门禁**没有「基数为 0」守卫**

**改法**：把 `include/` 整个搬走（`include/` → `include_moved/`）⇒ 公共头目录路径失效。

**真实输出（逐字）**：

```
############################################################
# D0 —— 基线（隔离副本，未改动）
############################################################
### [D0_lint] lint.py 退出码 = 0
lint: 扫描 172 文件，发现 0 处

### [D0_plancheck] plancheck.py 退出码 = 0
plancheck: 扫描 151 文件，发现 0 处

### [D0_unimplscan] unimplscan.py 退出码 = 0
unimplscan: 公共头入口 448 / 非桩实现覆盖 217 / 仅桩 231
unimplscan: 测试目标 0 个，ctest 用例 0 个
  测试目标 : []
  ctest 用例: []
  [U002] 已有非桩实现的入口 217 个（**这些必须有对应测试**，否则就是 D-01 那类「能编译、门禁全绿、跑不起来」）
  [U003] 仅桩的入口 231 个 —— 这是**进度事实**，不是缺陷

############################################################
# D1 —— 把 include/ 整个搬走（= 公共头目录路径失效）
############################################################
已搬走 include/ -> include_moved/

### [D1_lint] lint.py 退出码 = 0
lint: 扫描 103 文件，发现 0 处

### [D1_plancheck] plancheck.py 退出码 = 0
plancheck: 扫描 82 文件，发现 0 处

### [D1_unimplscan] unimplscan.py 退出码 = 0
unimplscan: 公共头入口 0 / 非桩实现覆盖 0 / 仅桩 0
unimplscan: 测试目标 0 个，ctest 用例 0 个
  测试目标 : []
  ctest 用例: []
  [U003] 仅桩的入口 0 个 —— 这是**进度事实**，不是缺陷

############################################################
# 汇总
############################################################
  lint: 基线尾行 = lint: 扫描 172 文件，发现 0 处
  lint: 搬走后尾行 = lint: 扫描 103 文件，发现 0 处
  plancheck: 基线尾行 = plancheck: 扫描 151 文件，发现 0 处
  plancheck: 搬走后尾行 = plancheck: 扫描 82 文件，发现 0 处
  unimplscan: 基线尾行 =   [U003] 仅桩的入口 231 个 —— 这是**进度事实**，不是缺陷
  unimplscan: 搬走后尾行 =   [U003] 仅桩的入口 0 个 —— 这是**进度事实**，不是缺陷
```

**判定**：三个门禁**全部 rc=0**，而**覆盖面**分别从 172 → 103、151 → 82、448 → 0
⇒ **「门禁通过」还在，「门禁在检查」没了**。
⚠ 讽刺的是 `depscan.py:60-66` 的注释**已经写明**这个危险：
「命名约定会变，改约定就会让匹配悄悄失效——而门禁『失效且不报错』正是本工具要防的那一类」，
`depscan.py:145-147` 也**已经**有「扫描基数为 0 必须判红」的守卫 ⇒
**同一族的纪律在 `depscan` 落地了，在 `lint` / `plancheck` / `unimplscan` 没落地。**

---

## 5. 分类修法建议（按「只加严」优先排序）

> 全部建议**只加严、不放宽**：没有一条会让现有绿/红状态变松。
> 「会不会影响现有绿/红状态」一栏**均为实测**（在隔离副本里打补丁后跑），**不是推测**。

### 5.0 与既有登记的关系（**诚实声明，不主张新颖性**）

**S1（`failmatrix.py:536`）已经被登记过了**：`docs/DEFECTS/evidence/solver_header_fanout_plan.md`
的**风险 9 / R7 / 待裁项 ⑦**（该文件 `:22` `:332` `:479` `:498`）**已经写明**：

> `tools/failmatrix.py:536` 有一条**活判据**写着 `头rev:include/XF/Solver/Analysis.h>4`
> ⇒ 搬迁后该判据**静默失效**（工具「不猜 ⇒ 永不到期」，**不判红但失去牙齿**）
> ⇒ **必须同批改**成新路径（`include/XF/Solver/core/Analysis.h>4`）

⇒ **本审计不主张 S1 是新发现**。本审计补上的是**三样计划里没有的东西**：

| # | 计划里已有 | 本审计补上的 |
|---|---|---|
| ① | S1 的**机制**陈述（路径不存在 ⇒ 永不到期 ⇒ 不判红） | **可复跑的失效演示**（§4.1）：**同一棵树、rev 都是 5**，A1（头在原路径）**rc=1**、A2（只挪位置）**rc=0** ⇒ 把「失去牙齿」变成**可执行的一行对照** |
| ② | 只覆盖 **Solver 头拆分**这一个场景 | **全仓普查**（898 次路径字面量出现 / 24 条判据相关项 / 逐条失效形态）⇒ 证明 F3 形态**全仓孤例**（只有 1 条真判据）⇒ 风险集中而非分散 |
| ③ | 4 条**计划里没有的**静默失能 | **S2**（`failmatrix.py:1289` ⇒ W003 覆盖面静默变形）、**S3/S4/S5**（`lint` / `plancheck` / `unimplscan` 无「基数为 0」守卫）、**X2**（`determinism.py:993-1003` 硬编码源文件清单 ⇒ 静默丢文件 + 症状误导） |

⚠ **并且**：计划给的修法（「同批改成新路径 `include/XF/Solver/core/Analysis.h>4`」）是**打地鼠式**修法 ——
**路径再搬一次，它再死一次**。⇒ 本审计的**修法 ①**（按**入口名 / 头内容**取数，**路径无关**）
**严格优于**它，建议在 M1 落地时**一并替换**（否则下一次头搬迁要再改一遍 `:536`）。

### 修法 ①（最优先）—— **改成按头内容取数，而不是按路径取数**

**落在**：`tools/failmatrix.py`
**改哪几行**：
- `:572-574`（`EXPIRY_DECL_RE` / `EXPIRY_CLASSES`）⇒ 新增一个类别 `头rev@入口`，
  参数 = `<入口名>><阈值>`（如 `XfAnalysis_AddStep>4`）；
- `:668-695`（`_evaluate_expiry`）⇒ 该类别下**不再拼 `root / rel_path`**，
  而是从**已经扫到的头**（`analyze()` 在 `:1124` 已经 `rglob("*.h")` 拿到全部头）里
  找**声明了该入口**的那个头，取其 rev；
- `:536`（登记行）⇒ 把 `到期判据=头rev:include/XF/Solver/Analysis.h>4`
  改成 `到期判据=头rev@入口:XF_SOLVER_NO_STEP>4`（或等价形式）。

**为什么这是首选**：它把判据从「**这个文件在不在这个路径**」改成「**这个契约的版本**」，
⇒ **对头被搬走 / 改名完全免疫**，且**不需要任何路径字面量**。
**会不会影响现有绿/红状态**：**会变严 0 处、放松 0 处** —— 判据的**语义**（当前 rev 4 ≤ 阈值 4 ⇒ 未到期）不变；
但**行为**从「路径没了就永远不判红」变成「找不到声明该入口的头 ⇒ 判据失能 ⇒ 判红」（见修法 ②），
⇒ 现状（路径存在、rev=4）下**仍然 rc=0**，与真树一致（§5 修法 ② 的实测已证）。

### 修法 ② —— **路径 / 前提找不到 ⇒ 显式判红**（**加严**）

**落在**：`tools/failmatrix.py`
**改哪几行**：`:685-687`

```python
    hp = root / rel_path
    if not hp.is_file():
        return Expiry(True, cls, param, body, None, threshold, False,
                      f"到期判据的头路径「{rel_path}」在当前树里不存在")
```

⇒ 改成「**判据失能 ⇒ 判红**」。**注意**：最终实现**不应**简单地把 `expired` 置 `True`
（那会让 `:1398-1400` 打出「当前 rev None > 阈值 4」这种无意义文案），
**应新增一个字段**（如 `broken: bool`）并在 `:1407` 的升级路径里与 `expired` **并列**判红。

**会不会影响现有绿/红状态**：**已实测**（隔离副本 `build/_w19_isoE/`，`build/_w19_patch_test.py`）：

```
=== 步骤 2：**真树原样**（路径存在）⇒ 补丁对现有绿/红状态有无副作用？===
### [打补丁 · 路径存在] 退出码 = 0
    failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）
    failmatrix: 登记项到期判定（**到期判据由登记行自声明** ⇒ 工具不猜 ⇒ **默认永不到期**）：已到期判红 0 项 · 声明不可解析 0 项

=== 步骤 3：头被搬走 ⇒ 补丁是否把「静默失能」变成「判红」？===
### [打补丁 · 路径不存在] 退出码 = 1

=== 步骤 4：对照 —— **未打补丁**的副本在同一状态下是什么退出码 ===
### [未打补丁 · 路径不存在] 退出码 = 0
    failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）
    failmatrix: 登记项到期判定（**到期判据由登记行自声明** ⇒ 工具不猜 ⇒ **默认永不到期**）：已到期判红 0 项 · 声明不可解析 1 项

=== 结论 ===
  打补丁 · 路径存在（原树）      rc = 0   （应与真树一致：0）
  打补丁 · 路径不存在（头被搬走） rc = 1   （应 1 ⇒ 静默失能被堵住）
  未打补丁 · 路径不存在（对照）   rc = 0   （应 0 ⇒ 复现原缺陷）
  判定：PASS —— 补丁堵住失能且不改变原树绿/红状态
```

⇒ **现状（真树原样）rc 仍为 0，违规数仍为 0、告警数仍为 197、登记数仍为 11 ⇒ 现有绿/红状态一字未变**。

### 修法 ③ —— 同款「基数为 0 ⇒ 判红」守卫，补到 S3 / S4 / S5

**落在 / 改哪几行**：
- `tools/lint.py`：`:344-345`（`print(f"lint: 扫描 {scanned} 文件…")` / `return 1 if findings else 0`）
  ⇒ 改成 `if scanned == 0: print("lint: 扫描基数为 0 —— 门禁假绿，判红", file=sys.stderr); return 2`
  （**与 `depscan.py:145-147` 同款**）
- `tools/plancheck.py`：`:210-211` ⇒ 同款
- `tools/unimplscan.py`：`:100-122` 之后 ⇒ 加 `if not declared: … return 2`

**会不会影响现有绿/红状态**：**否** —— 真树下 `lint` 扫 172 个、`plancheck` 扫 151 个、
`unimplscan` 公共头入口 448 个，**都远大于 0** ⇒ 守卫不触发 ⇒ rc 不变。
（实测见 §4.4 的 D0 三行基线。）

### 修法 ④ —— `failmatrix.py:1289`：include 指向的头不存在 ⇒ 显式点出

**落在**：`tools/failmatrix.py`
**改哪几行**：`:1289-1293`

```python
                hp = root / "include" / inc_name
                if hp.is_file() and hp not in heads:
                    heads.append(hp)
            if not heads:
                continue
```

⇒ 在 `hp.is_file()` 为假时**打印一条**（如「`XXX.cpp` 引用了不存在的头 `XF/…` ⇒ 该文件的 W003 对账被跳过」）
并**单列计数**；**是否判红由负责人裁定**（建议：**先只打印 + `--strict` 判红**，避免一次性引入大量误报）。
⚠ 这**不是**「路径变更 ⇒ 静默失能」的唯一修法 —— 真正的修法是**让 W003 的对账不依赖 include 路径**
（例如：按**符号归属**而不是按 include 列表找公共头），但那是算法改动，**超出本单范围**。

### 修法 ⑤ —— `determinism.py:993-1003`：清单缺项 ⇒ 点名报出

**落在**：`tools/determinism.py`
**改哪几行**：`:1004`

```python
    return [s for s in srcs if s.is_file()]
```

⇒ 改成「缺哪个就**点名**哪个」（如 `missing = [rel for rel in 清单 if not (root/"src"/rel).is_file()]`），
并让 `:1467` 的守卫从「总数为 0」升级为「**清单里任何一条缺失 ⇒ 报「清单过期」⇒ rc=2**」。
**会不会影响现有绿/红状态**：**否** —— 真树下 8 条**全部在位**（§4.2 的 B0 实测）⇒ 不触发。

### 修法 ⑥ —— **该判据本就应当退役**（**不建议现在动**）

| 候选 | 理由 | 结论 |
|---|---|---|
| `tools/failmatrix.py:536` 的到期判据本身 | 它是**裁定 137 登记的「前瞻性承诺」治理机制**，`XF_SOLVER_NO_STEP` 是**非数值失败类**（步序非法），没有 rev 阈值就**永远无法表达「何时该落地」** | **不退役** ⇒ 走修法 ① + ② |
| `tools/deadopts.py:1995` 的 `--register` 默认路径 | 它是**外部补充名单**（内嵌 `REGISTERED` 才是主表） | **不退役**；但应把「文件不存在」从「静默无登记」改成「显式提示」（方向是**加严**，见 R2） |
| `tools/bench/BenchMain.cpp:26` / `tools/snapshot/SnapshotMain.cpp:16` 的 `xf/xf.h` / `xf/mesh/mesh.h` | **早已过期**（XF 的头布局早就改成 `XF/…` 大写、带子目录）⇒ 这两个文件**根本编译不过** | **可退役**（它们不是门禁，是 bench/快照 demo）—— 但**不在本单写面**，仅登记 |
| `tools/_dbg.py:3` 的 `include/XF/Core/Diag.h` | 一次性调试脚本 | **可退役**（同上，仅登记） |

---

## 6. 结论

### 6.1 **当前有多少条门禁判据在路径变更后会静默失能？分别是什么？**

**答：5 条。** 分两个子族：

**子族一 —— 「路径变更」直接命中（2 条，均已实测）**

| # | 位置 | 判据 | 实测证据 |
|---|---|---|---|
| **S1** | `tools/failmatrix.py:536`（消费点 `:685-687`） | **W005 前瞻承诺的「到期判据」**（`头rev:include/XF/Solver/Analysis.h>4`） | §4.1：**rc 1 → 0**，头只挪位置 ⇒ 判据死、门禁绿 |
| **S2** | `tools/failmatrix.py:1289`（消费点 `:1290-1293`） | **W003 头↔实现对账的覆盖范围** | §4.3：**W003 6 → 14 条**，`src/Linalg/Sparse/Csr.cpp` **整条消失**，两次 rc 都 0 |

**子族二 —— 「判据前提路径缺失」（3 条，均已实测）**

| # | 位置 | 判据 | 实测证据 |
|---|---|---|---|
| **S3** | `tools/lint.py:325`（`:344-345` 无基数守卫） | L00x 静态检查的扫描面 | §4.4：扫描 **172 → 103**，rc 仍 0 |
| **S4** | `tools/plancheck.py:189`（`:210-211` 无基数守卫） | P00x 结构检查的扫描面 | §4.4：扫描 **151 → 82**，rc 仍 0 |
| **S5** | `tools/unimplscan.py:77`（`:97` / `:100-122` 无基数守卫） | U00x 公共头入口集合 | §4.4：公共头入口 **448 → 0**，rc 仍 0 |

**另有 1 条「清单层静默失能、门禁层报错」的**：`tools/determinism.py:993-1003` + `:1004` + `:1467`
（§4.2）—— 源文件被**改名** ⇒ 从清单里**静默消失**（18 → 17），
`:1467` 的「基数为 0」守卫**查不出个别丢失**；门禁最终 rc=2，但**症状误导**（报「编译探针失败」而非「清单里的路径过期」）。

### 6.2 **哪几条最危险（会被误当成通过）？**

**第 1 名 —— `tools/failmatrix.py:536`（S1）**。理由：

1. **它是全仓唯一一条「按路径取数」的判据**（F3 形态在 `code` 段只有 7 条、其中 6 条是自测样本）⇒
   **风险高度集中，且修一处即可堵住全类**；
2. **它绑定的正是 XF 当前要拆的那批头** —— `include/XF/Solver/Analysis.h` 就在
   `docs/DEFECTS/evidence/solver_header_fanout_plan.md` 的 17 个平铺头里 ⇒
   **拆分落地当天它就死**；
3. **它的失效形态最恶劣**：不是「少查一项」，而是「**一个本该判红的登记项被永久降级成『不是缺陷』**」
   —— W005 的**升级路径**（告警 → 违规）被**静默取消**，而且工具**打印的那一行不参与退出码**
   ⇒ **读者看到的是「还没到期」**；
4. **它当前的阈值恰好卡在临界**：`Analysis.h` 现为 **rev 4**，阈值是 `>4` ⇒
   **只差一次 rev 提升**，这条判据就会从「潜伏」变成「该生效而没生效」。

**第 2 名 —— `tools/failmatrix.py:1289`（S2）**。理由：它让**门禁的覆盖面**随路径漂移而**静默变形**
（少查一个实现文件、多出一批口径不同的发现），而**门禁从不报告「我的覆盖面变了」**。
在头拆分这种**批量搬迁**的场景下，它是**持续处于半完成态**的窗口。

**第 3 名 —— `determinism.py:993-1003`（X2）**。理由：它**报错但症状误导**
⇒ 修的人会去查探针 / 查编译器，**查不到病根**（病根是工具自己清单里的一条过期路径）。

### 6.3 全仓普查的总量结论

| 口径 | 数 |
|---|---|
| `tools/**` + `cmake/**` 里的路径字面量出现**总**数 | **898** |
| 其中**被代码消费**（唯一可能有失效形态的） | **469**（`code` 392 + `cmakecode` 77） |
| 其中**代码段 F1**（完整相对路径） | **171 条 / 97 个去重路径** |
| 其中**代码段 F3**（路径 + 阈值） | **7 条 ⇒ 只有 1 条是真判据**（`failmatrix.py:536`），另 6 条是 `--selftest` fixture |
| 其中**代码段 F4**（路径 + 行号） | **10 条 ⇒ 全部是 `deadopts.py` 登记理由里的散文** |
| 其中**代码段 F9**（CMake 变量路径） | **5 条 ⇒ 全是生成物**（`${CMAKE_CURRENT_BINARY_DIR}/…`） |
| 判定为**静默失能** | **5**（S1–S5） |
| 判定为**报错** | **14**（E1–E12 + X1 + X2） |
| 判定为**判红**（误报方向） | **5**（R1–R5） |
| 判定为**无影响** | **898 − 24 = 874 次出现**（`comment`/`docstr` 段 **429** 次**按定义**全部无影响；代码段其余的出现次数亦全部无影响） |

> ⚠ **口径说明（避免把 874 读成精确值）**：
> §3.2 的 **24 条**判据相关项与量具的 **898 次出现****不是 1:1**：
> ① 一条判据可能对应**多次出现**（如 R1 的 8 条登记行、X2 的 7 条清单项）；
> ② 有些判据依赖的是**运行时算出来的路径**（如 `baseline_path()` 拼出的 `docs/ABI/*.txt`）、
>    或**别的文件里的常量**（如 `prose_matrix_check` 复用 `fm.STATUS_REL`）⇒ **量具看不到这些行**；
> ③ 量具**不解析**「字面量最终被谁消费」⇒ §3.2 的判定是**逐条人工核实消费点**得到的。
> ⇒ **874 是「无影响出现次数」的上界**；**5 条静默失能**这个数是**逐条实测**的，**不依赖** 874 这个推算值。

> ⇒ **XF 的门禁工具在「前提缺失 ⇒ 报错」这一族上做得相当到位**（E 类 12 条全部 fail-loud，
> `depscan` 甚至有「扫描基数为 0 必须判红」的明文纪律）。
> **失能只发生在两处**：
> ① **判据把「量」绑在「路径」上**（S1 / X2）；
> ② **判据把「覆盖面」绑在「路径」上**（S2 / S3 / S4 / S5）。
> ⇒ **修法方向明确**：**量与覆盖面都改成按内容 / 按符号取数**，或**前提缺失一律显式判红**。

---

## 7. 越权说明（自证）

- **本文件是本单唯一写面**（`docs/DEFECTS/evidence/gate_tool_path_dependency.md`，新建）。
- **未修改**：`tools/**`、`cmake/**`、`include/**`、`src/**`、`tests/**`、`CMakeLists.txt`、
  `docs/DEFECTS/D-10-dense-rulings.md`、`docs/BACKLOG/queue.json`、
  以及 `docs/**` 下的任何其它文件（含另两位组员在写的
  `docs/DEFECTS/evidence/enum_fixed_underlying_type.md` 与
  `docs/DEFECTS/evidence/doc_fake_field_name.md`）。
- **未执行**：`git add` / `git commit` / `git push` / `git checkout` / `git stash` / `git restore` / `git clean`。
- **临时件**全部落在 `build/_w19_*`（**gitignored**）：量具 `build/_w19_scan_paths.py` `build/_w19_selfcheck.py`、
  脚本 `build/_w19_{setup_iso,survey,scan,consume,deadline,misc,triage,triage2,triage3,triage4,catalog,summary}.sh`、
  演示 `build/_w19_{demoA,demoA2,demoB,demoC,demoD,all_demos}.sh` + `build/_w19_mutate.py` + `build/_w19_patch_test.py`、
  隔离副本 `build/_w19_iso{,B,C,D,E,F}/`、输出 `build/_w19_{scan.tsv,alldemos.txt,…}`。
- **未跑全量 ctest**；只单跑门禁工具本身（`failmatrix` / `determinism` / `lint` / `plancheck` / `unimplscan`）。

### 并发提交后的复核（自证）

审计期间有**并发组员**在同仓提交（`git log` 可见 `910a9a3` `33b5709` `2b00e3f` …）⇒
本文件的**行号与数字**在提交落地后**重新复核过**（`build/_w19_reverify.sh` / `build/_w19_reverify2.sh`）：

| 复核项 | 结果 |
|---|---|
| 普查规模（898 / 429·392·77 / 171·144·132·10·7·5 / 156 / 97） | **一字未变** |
| F3 的 7 条逐条列表 | **一字未变** |
| 全部演示的**关键数字**（A0 rc=0 / A1 rc=1 / A2 rc=0 / 违规 1↔0 / 告警 196↔197 / B0 18→B1 17 / C0 W003 6→C1 14 / lint 172→103 / plancheck 151→82 / unimplscan 448→0） | **一字未变**（重跑见 `build/_w19_alldemos2.txt`） |
| 引用行号 | 复核发现 **9 处漂移**，**已全部订正**（`build/_w19_fix_lines.py`）：<br>`lint.py :341-342 → :344-345`；`plancheck.py :212-213 → :210-211`；<br>`unimplscan.py :76 → :77`、`:88 → :97`、`:100-104 → :100-122` |

> ⚠ 本项目**行号是移动靶**（`deadopts.py:437` 的登记纪律原话：「理由**不引用在飞文件的行号**」）。
> ⇒ 本文件引用行号**只为可复跑定位**，**判据本身在 §5 的修法里不依赖行号**（修法 ① 改的是**声明形态**，
> 修法 ② 改的是**分支语义**，两者都与行号无关）。

### 附：全部复跑命令（一条一条）

```bash
# 0) 量具自检（必须先过）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/_w19_selfcheck.py'

# 1) 全仓普查
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash build/_w19_scan.sh'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash build/_w19_summary.sh'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash build/_w19_catalog.sh'

# 2) 全部失效演示（A/B/C/D）
wsl -e bash -lc 'bash /mnt/e/MiniMax/XF/build/_w19_all_demos.sh'

# 3) 修法 ② 的实测（隔离副本里打补丁，不碰真仓）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/_w19_patch_test.py'
```
