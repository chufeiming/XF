# 门禁工具「路径依赖」判据 —— 第二批只读普查（batch 2）

> **缺陷单**：`docs/BACKLOG/queue.json` 的 `GATE-TOOL-PATH-DEPENDENCY`（**第二批 · 只读普查**）
> **审计对象**：W19 报出的 **5 条**「路径变更后失能」的门禁判据（`S1`–`S5`）
> **主输入**：`docs/DEFECTS/evidence/gate_tool_path_dependency.md`（1082 行 · W19 交稿）
> **量具**：`build/w32_b2_extract.py`（stdout 计数器提取器 + 自检）· `build/w32_b2_demos.py`（失效演示驱动）
> **环境**：WSL Ubuntu-26.04 / Python 3.14.4 / `/tmp` = tmpfs
> **审计时点**：主树 `HEAD = 61061d0`（2026-10-22 18:25:43 +0800）
> **本单性质**：**只读普查**。本文件**未修改** `tools/**` / `tests/**` / `include/**` / `src/**` /
> `docs/DEFECTS/D-10-dense-rulings.md` / `docs/BACKLOG/queue.json` / W19 的证据件 / 搬迁计划文件。
> **隔离副本**：`/tmp/xf_b2_iso`（`git clone --shared` ⇒ **主仓对象库零污染**，实测见 §3.4）
> **生成时间**：2026-10-22

---

## 0. 一句话结论（**含与派工前提的偏差声明**）

> ⚠ **派工单的前提已过期**：派工单写「W23 已根治其中 **1** 条 ⇒ **剩 4 条**仍在」。
> **实测（HEAD `61061d0`）：W19 的 5 条里只剩 **1 条**（`S2`）仍在失能**；
> 另 3 条（`S3`/`S4`/`S5`）已由**裁定 202**（commit `d8655fd`，2026-10-22 15:29:07）堵住 —— 落地时间比
> W19 交稿（commit `b568edd`，2026-10-22 15:00:01）**晚 29 分钟** ⇒ **派工单写在守卫落地之前**。
> ⇒ 本单按**实测**报，不按派工前提报。

| # | W19 判据（逐字引文见 §2） | 绑定的路径 / 符号 | 现状 | 失效形态（实测） |
|---|---|---|---|---|
| **S1** | `tools/failmatrix.py:536` · `到期判据=头rev@符号:XfAnalysis_AddStep>4 \| ` | **符号**（`XfAnalysis_AddStep`）⇒ 路径无关 | ✅ **已修**（裁定 200 · W23） | 旧形态已消失：头搬家后**仍按「已到期」判红**（§3.1 场景 1c） |
| **S2** | `tools/failmatrix.py:1388` · `hp = root / "include" / inc_name` | **路径**（`.cpp` 的 `#include "XF/…"` → `include/` 下的头） | ❌ **仍在** | **静默失能**：零提示 · 零点名 · **现有计数器零判别力**（§3.2） |
| **S3** | `tools/lint.py:325` · `for sub in ("include", "src", "tests", "tools"):` | **路径**（四个顶层扫描根） | ✅ **已修**（裁定 202 · W26） | 旧形态已消失：`前提缺失 1 处` ⇒ **rc=1**（§3.3 场景 3b） |
| **S4** | `tools/plancheck.py:189` · `for sub in ("include", "src", "tests", "tools"):` | **路径**（同上） | ✅ **已修**（裁定 202 · W26） | 同上（§3.3 场景 3b） |
| **S5** | `tools/unimplscan.py:77` / `:97` · `root / "include" / "XF"` | **路径**（公共头层 `include/XF`） | ✅ **已修**（裁定 202 · W26） | 同上（§3.3 场景 3b） |

**本单的新增贡献（计划外、实测）**：

1. **`S2` 的失效形态比 W19 记的更恶劣**：W19 记的是「W003 条数 6→14 · `Csr.cpp` 整条消失」；
   **实测补上两点**：① stdout 里**点名**被跳过的文件吗？⇒ **0 次**（连 S1 旧形态都有的那行提示都没有）
   ⇒ **是「静默失能」的最坏形态**；② 存在一个**构建照样通过**的变体（尖括号 include）⇒
   **编译器不兜底** ⇒ 门禁是唯一防线，而它此刻是瞎的。
2. **`S2` 的现有计数器无判别力**：把 `Csr.cpp` 的公共头 include 改成**尖括号**（门禁看不见）与
   **把 `Csr.cpp` 整个删掉**，两场景的**全部 stdout 计数器逐项相同**（`实现文件 27` · `W003 5`）
   ⇒ ⇒ **没有任何计数器能区分「绑定丢了」与「文件没了」** ⇒ 必须**新增**计数器。
3. **裁定的 202 守卫有一处口径不一致（本单新发现）**：`lint`/`plancheck` 的守卫前提是
   「扫描根**存在**」，而 `unimplscan` 的是「公共头层**缺失或为空**」
   ⇒ ⇒ **扫描根存在但内容为空** ⇒ `lint`/`plancheck` **静默缩面、rc 仍 0**（§3.3 场景 3d）
   ⇒ ⇒ 这是一条**不在 W19 的 5 条里**的新残留孔。

---

## 1. 口径节（先定义，再判定）

> 本节是**判据本身**。§2/§3 的每一条判定都按本节机械执行。

### 1.1 「判据失能」的四个判定（沿用 W19 §1.3，不改）

| 判定 | 定义 |
|---|---|
| **判红** | 路径失效 ⇒ 门禁**报出违规**（rc≠0）或明确报「不可用」 |
| **静默失能** | 路径失效 ⇒ 门禁**照样判绿**，且该判据**已无效力**，且门禁**不报告自己失能** |
| **报错** | 路径失效 ⇒ 工具抛异常 / 编译失败（rc≠0） |
| **无影响** | 路径只出现在注释 / fixture ⇒ **不改变门禁判定** |

### 1.2 「已修 / 仍在」的判定口径（本单新增）

- **已修** = 在**同一棵树**上做 W19 那个突变（把绑定路径搬走 / 删掉）⇒ 门禁**不再判绿**，
  **或**门禁**明确报告**自己失能（提示行 + 可机读计数）⇒ **两个条件满足其一**。
- **仍在** = 突变后门禁**判绿**且**无任何提示**。
- ⚠ **不是**「代码里有没有守卫」这种**读码判定** ⇒ 一切判定以 §3 的**实测读数**为准；
  读码只用来**定位候选**与**解释机制**。

### 1.3 量具（量具先自检）

`build/w32_b2_extract.py`（stdout 计数器提取器）。

- **判别量 = stdout 计数器**，**不是进程退出码** —— 沿用裁定 200 的量具坑记录
  （`--strict` 下既有告警一并判红 ⇒ rc 恒 1 ⇒ **rc 无判别力**）。
- 提取器「**命中才更新状态 + 命中即 continue**」⇒ 提取不到报 **`MISSING`**（**绝不报 0**）
  ⇒ 「0」与「没读到」必须可区分 ⇒ 避免「**阳性断言全红 + 阴性断言全绿** = 提取器恒空」。

**自检（`python3 build/w32_b2_extract.py --selftest`，真实输出逐字）**：

```
=== T1 阳性对照：failmatrix 已知文本 ⇒ 必须命中已知数字 ===
  [PASS] T1.1 expired_red=1  -- 1
  [PASS] T1.2 unparsable=0  -- 0
  [PASS] T1.3 broken_red=2  -- 2
  [PASS] T1.4 violations=1  -- 1
  [PASS] T1.5 warnings=197  -- 197
  [PASS] T1.6 w003_warn=6  -- 6
  [PASS] T1.7 w005_warn=191  -- 191
  [PASS] T1.7b w005_viol=1（**分节**提取，不被 191 覆盖）  -- 1
  [PASS] T1.8 impl_scanned=6  -- 6
  [PASS] T1.9 headers=47  -- 47
=== T2 阴性对照：空/无关文本 ⇒ 必须 MISSING（**不得**报 0）===
  [PASS] T2.1 failmatrix 全部键 = MISSING  -- {}
  [PASS] T2.2 lint 全部键 = MISSING  -- {}
=== T3 已知答案对照：lint / plancheck / unimplscan ===
  [PASS] T3.1 lint scanned=172  -- 172
  [PASS] T3.2 lint findings=0  -- 0
  [PASS] T3.3 lint missing_premise=1  -- 1
  [PASS] T3.4 unimplscan declared=448  -- 448
  [PASS] T3.5 unimplscan implemented=217  -- 217
  [PASS] T3.6 unimplscan stub_only=231  -- 231
  [PASS] T3.7 unimplscan missing_premise=3  -- 3
=== T4 **恒空检测**：若提取器对任何正例都返回 MISSING ⇒ 判 FAIL ===
  [PASS] T4.1 正例命中数 >= 15  -- hits=19

=== 自检结论：ALL PASS ===
```

> ⚠ **量具自身被自检抓出过一次真 bug**（不是事后编的）：第一版用 `W005\s*(\d+)` **全局**搜规则号
> ⇒ 命中的是**违规栏**的 `W005 1`（把告警栏的 `W005 191` 读成 **1**）⇒ 自检 T1.7 报 FAIL
> ⇒ 改成「**分节**提取」（`发现…违规（…）` / `告警…（…）` 各自括号内分别搜）⇒ 再跑 ALL PASS。
> ⇒ **这就是「量具先自检」拦下来的**；不自检则 §3 的规则号读数全是错的。

### 1.4 测量纪律（沿用裁定 202 自订正 M-a）

- **隔离副本只提供内容，工具一律用主树那份** ⇒ 一律
  `python3 /mnt/e/MiniMax/XF/tools/<tool>.py --root /tmp/xf_b2_iso`。
- 改动**必须 commit 进隔离树**（`git clone --shared` ⇒ 新对象只落副本自己的 `objects/`）
  ⇒ **主仓对象库零污染**（§3.4 实测）。
- ⚠ **本机 `/tmp` 是 tmpfs（非派工单所说的 ext4）** ⇒ 断电即失；本单不依赖持久性，
  隔离性质由「独立目录 + `--shared`」保证（已实测）。

---

## 2. 5 条判据的现状（逐字引文 + 现状）

> 引文分两栏：**「W19 当时的引文」**（引自 W19 证据件，**其行号已漂移**）与
> **「现在的代码」**（主树 `61061d0` 的逐字，用 `build/w32_dump_lines.py` 按行号打印原始字节）。
> ⚠ `read` 工具会重排缩进 ⇒ 本单所有源码引文都用按行号打印的脚本取原始字节。

### 2.1 `S1` —— `tools/failmatrix.py:536`（**已修**）

**W19 当时的判据**（W19 证据件 §3.2 `S1` 行 · 逐字）：

> | **S1** | `tools/failmatrix.py:536`（消费点 `:685-687`） | `到期判据=头rev:include/XF/Solver/Analysis.h>4` | … | **静默失能** | §4.1（rc **1 → 0**） |

**现在的代码**（`tools/failmatrix.py:534-537` 逐字）：

```
 534| PROMISED: dict = {
 535|     "XF_SOLVER_NO_STEP":
 536|         "到期判据=头rev@符号:XfAnalysis_AddStep>4 | "
 537|         "**前瞻性承诺（SOLVER 6，步序非法）**：裁定 137 登记的**非数值失败**类；"
```

⇒ **绑定对象已从「路径」换成「符号」**：`头rev@符号:XfAnalysis_AddStep>4`
（类别常量 `EXPIRY_CLASS_HEAD_REV_SYMBOL = "头rev@符号"`，`tools/failmatrix.py:582`）。

**定位实现**（`tools/failmatrix.py:730-762` 逐字要点）：

```
 730| def _resolve_symbol_header(root: pathlib.Path, symbol: str) -> tuple:
 731|     """按**符号**定位公共头 ⇒ 返回 `(相对路径, 当前 rev, 失败原因)`。
 733|     ⚠ **路径无关**：不按路径找头 ⇒ 头搬家 / 改名 / 分层 ⇒ 仍能定位 ⇒ 判据活着。
 741|     inc = root / "include"
 745|     for p in sorted(inc.rglob("*.h")):
```

⇒ **候选集 = `include/**/*.h` 全树扫描** ⇒ 头搬到哪个子目录都找得到。

**前提缺失 ⇒ 判红**（`tools/failmatrix.py:787-794` 逐字要点）：

```
 787|     _rel, current, problem = _resolve_symbol_header(root, symbol)
 788|     if current is None:
 789|         # ⚠ **前提缺失** ⇒ 判据失能 ⇒ **判红**（而不是「永不到期」）。
 790|         return Expiry(True, cls, param, body, None, threshold, False,
 791|                       problem, True)
```

**兑现路径**（`tools/failmatrix.py:1522-1529`）：`broken=True` ⇒ 该发现从**告警栏**升到**违规栏**。

### 2.2 `S2` —— `tools/failmatrix.py:1388`（**仍在**）

**W19 当时的判据**（W19 证据件 §3.2 `S2` 行 · 逐字）：

> | **S2** | `tools/failmatrix.py:1289`（`root / "include" / inc_name`） | 由 `#include "XF/…"` 推出的**头相对路径** | **W003 头↔实现对账的覆盖范围** … | **静默失能** | §4.3（W003 **6 → 14** 条，其中 `src/Linalg/Sparse/Csr.cpp` **整条消失**） |

**现在的代码**（`tools/failmatrix.py:1384-1392` + `:1409-1411` 逐字）：

```
 1384|             heads = []
 1385|             for inc_name in inc_names:
 1386|                 if not inc_name.startswith("XF/"):
 1387|                     continue
 1388|                 hp = root / "include" / inc_name
 1389|                 if hp.is_file() and hp not in heads:
 1390|                     heads.append(hp)
 1391|             if not heads:
 1392|                 continue
…
 1409|             if not used_heads:
 1410|                 continue
 1411|             impl_scanned += 1
```

**绑定路径** = ① `.cpp` 里 `#include "XF/…"` 的**字符串**（正则 `tools/failmatrix.py:314` 逐字：
`INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"')`）⇒ ② 拼上**字面量** `"include"`。

⇒ ⚠ **两个跳过分支**：`heads 空`（`:1391`）与 `used_heads 空`（`:1409`）⇒ **整个实现文件被静默跳过**，
且 **`impl_scanned` 不增** ⇒ 覆盖面缩小**无任何输出**。

⇒ **至今没有任何守卫**：全仓 `grep '前提缺失' tools/failmatrix.py` 的命中**全部**属于
`S1` 的到期判据（`:605` `:676` `:771` `:789` `:1472` `:1503` `:1523` `:1597` `:1599` `:1631`），
**没有一处覆盖 `:1388` 这条路径**。

**对照：同一个文件里 W005 已经是「按符号归属」的**（`tools/failmatrix.py:1440-1442` 逐字）：

```
 1440|   ① **范围**：矩阵行里的**入口**必须有**非桩**实现文件**真正定义**它
 1441|     （靠「定义式」识别，不是靠 include —— include 关系会把
 1442|     「只是引用了别人的头」的文件算成实现方 ⇒ 假绿）。
```

⇒ ⇒ **`S2` 与 W005 在同一文件里用了两套归属口径**（W003 按 include 路径 · W005 按符号定义）
⇒ ⇒ 这是修法方向 ①（符号定位）**在本仓已有先例**的直接依据。

### 2.3 `S3` —— `tools/lint.py:325`（**已修**）

**W19 当时的判据**（W19 证据件 §3.2 `S3` 行 · 逐字）：

> | **S3** | `tools/lint.py:325`（`for sub in ("include","src","tests","tools")`） | 顶层目录名 | **L00x 静态检查的扫描面**；`:344-345` 是 `return 1 if findings else 0` —— **无「基数为 0」守卫** | **静默失能** | §4.4（扫描 **172 → 103** 文件，rc 仍 **0**） |

**现在的代码**（`tools/lint.py:325-328` 逐字 · 扫描面一字未动）：

```
 325|     for sub in ("include", "src", "tests", "tools"):
 326|         base = root / sub
 327|         if not base.is_dir():
 328|             missing.append(sub)
```

**新增的守卫**（`tools/lint.py:361-388` 逐字要点）：

```
 361| def _verdict(findings: list[Finding], missing: list[str], scanned: int) -> int:
 373|     reasons = []
 374|     if missing:
 375|         reasons.append("缺失扫描根：" + "、".join(missing))
 376|     if scanned == 0:
 377|         reasons.append("扫描基数为 0")
 378|     if reasons:
 384|         print(f"lint: 前提缺失 {len(reasons)} 处（" + "；".join(reasons) + "）"
 385|               "—— 门禁未覆盖完整扫描面 ⇒ " + tail)
 386|         if not _ALLOW_MISSING_PREMISE:
 387|             return 1
 388|     return 1 if findings else 0
```

⇒ **守卫口径 = 「扫描根缺失」或「总基数 = 0」**；`--allow-missing-premise` 是**显式**豁免开关
（`tools/lint.py:358` `_ALLOW_MISSING_PREMISE = False`）。

### 2.4 `S4` —— `tools/plancheck.py:189`（**已修**）

**W19 当时的判据**（W19 证据件 §3.2 `S4` 行 · 逐字）：

> | **S4** | `tools/plancheck.py:189`（同上） | 顶层目录名 | **P00x 结构检查的扫描面**；`:210-211` 同样**无「基数为 0」守卫** | **静默失能** | §4.4（扫描 **151 → 82** 文件，rc 仍 **0**） |

**现在的代码**：`tools/plancheck.py:189-192` 与 `tools/lint.py:325-328` **逐字相同**；
守卫在 `tools/plancheck.py:227-255`（`_verdict`），结构与 `lint.py` 同款。

### 2.5 `S5` —— `tools/unimplscan.py:77` / `:97`（**已修**）

**W19 当时的判据**（W19 证据件 §3.2 `S5` 行 · 逐字）：

> | **S5** | `tools/unimplscan.py:77`（`collect_entries` 的 `inc`） | `include/XF` | **U00x 公共头入口集合**；`:97` 取集合、`:100-122` 直接相减并落到 `return 0`，**无「基数为 0」守卫** | **静默失能** | §4.4（公共头入口 **448 → 0**，rc 仍 **0**） |

**现在的代码**（逐字）：

```
  75| def collect_entries(inc: pathlib.Path) -> set[str]:
  76|     names: set[str] = set()
  77|     if not inc.is_dir():
  78|         return names
…
  97|     declared = collect_entries(root / "include" / "XF")
```

**新增的守卫**（`tools/unimplscan.py:154-171` 逐字要点）：

```
 154|     reasons = []
 155|     if not (root / "include" / "XF").is_dir() or not declared:
 156|         reasons.append("公共头层缺失或为空（include/XF）")
 157|     if not (root / "src").is_dir() or not real:
 158|         reasons.append("实现层缺失或为空（src/）")
 159|     if not (root / "tests").is_dir() or not exes or not tests:
 160|         reasons.append("测试层缺失或为空（tests/CMakeLists.txt）")
 161|     if reasons:
 167|         print(f"unimplscan: 前提缺失 {len(reasons)} 处（" + "；".join(reasons) + "）"
 168|               "—— 门禁未覆盖完整判据面 ⇒ " + tail)
 169|         if not _ALLOW_MISSING_PREMISE:
 170|             return 1
 171|     return 0
```

⇒ ⚠ **口径比 `lint`/`plancheck` 严一档**：它检查「**缺失或为空**」，另两个只检查「**缺失**」
⇒ ⇒ 这就是 §3.3 场景 3d 里 `lint`/`plancheck` 静默缩面而 `unimplscan` 判红的**机制根因**。

---

## 3. 失效形态实测（**判别量 = stdout 计数器**）

> 一条命令复跑全部演示：
>
> ```bash
> wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_b2_demos.py'
> ```
>
> 完整逐字输出：`build/_w32_b2_out/report.txt`；每个场景的原始 stdout：`build/_w32_b2_out/<场景>.<工具>.txt`。
>
> **口径**：隔离副本 = 主树 `61061d0` 的 `git clone --shared`；**工具 = 主树那份**；
> **判别量 = stdout 计数器**；退出码只作参考。

### 3.0 基线（未改动）—— 一切读数的参照

| 工具 | 关键计数器（stdout 逐字） | rc |
|---|---|---|
| `failmatrix` | `扫描 69 个公共头（49 个含失败矩阵块 / 20 个无块…）/ 状态码登记表 62 码 / 实现文件 28 个`；`发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处`；`已到期判红 0 项 · 声明不可解析 0 项` | 0 |
| `lint` | `lint: 扫描 234 文件，发现 0 处` | 0 |
| `plancheck` | `plancheck: 扫描 199 文件，发现 0 处` | 0 |
| `unimplscan` | `unimplscan: 公共头入口 448 / 非桩实现覆盖 217 / 仅桩 231`；`测试目标 43 个，ctest 用例 43 个` | 0 |

> ⚠ **与 W19 的数字不同**（W19：lint 172 / plancheck 151）：**时点不同**（W19 在 `b568edd` 当天早些时候，
> 本单在 `61061d0`）⇒ **不可混用**；口径（扫描文件数 / 公共头入口数）一致，时点差 1 天。
> 三个门禁在真树上**均无「前提缺失」噪声** ⇒ 守卫**不误伤**（`前提缺失` 计数器 = `MISSING`）。

### 3.1 `S1`（已修）—— 五个场景，含阳性 / 阴性对照

| 场景 | 突变 | `已到期判红` | `声明不可解析` | `前提缺失判红` | `发现违规` | rc | 判定 |
|---|---|---|---|---|---|---|---|
| **1a 基线** | 无（rev=4 · 头在原路径） | **0** | 0 | — | 0 | 0 | 阴性对照 ✔ |
| **1b 阳性对照** | 只把 `rev4`→`rev5` | **1** | 0 | — | 1（`W005 1`） | **1** | 已到期 ⇒ 判红 ✔ |
| **1c 路径无关对照** | `rev5` **+** 头搬到 `include/XF/Solver/core/Analysis.h`（`#include` 同步回写） | **1** | 0 | — | 1 | **1** | ✅ **搬家后仍判红 ⇒ 判据活着** |
| **1d 阴性对照** | 头搬到新路径（rev 仍 4） | **0** | 0 | — | 0 | 0 | 未到期 ⇒ 不判红 ✔ |
| **1e 前提缺失** | 公共头不再声明 `XfAnalysis_AddStep` | 0 | 0 | **1** | 1 | **1** | 判据失能 ⇒ 判红 ✔ |

**1c 的关键两行（stdout 逐字）**：

```
  include/XF/Solver/core/Analysis.h:275: [W005] 入口 `XfAnalysis_AddStep` 的失败矩阵列了 `XF_SOLVER_NO_STEP`，但实现该入口的文件（src/Solver/Analysis/Analysis.cpp）**从不返回**该码 …
  ⚠ 登记前瞻承诺 `XF_SOLVER_NO_STEP` **已到期**（到期判据 `XfAnalysis_AddStep>4` ⇒ 当前 rev 5 > 阈值 4）⇒ **到期未落地 ⇒ 判红**
```

⇒ ⇒ **W19 的失效形态（A2：rc 1 → 0）已被彻底消除**：同一棵树、**只挪头的位置** ⇒ 判据**仍按「已到期」判红**。
（与裁定 200 的验收读数一致：`| **A2 头搬家(rev5)** | **0/0/1/0** | **1/1/0/0** ✅ |`）

**1e 的关键两行（stdout 逐字）**：

```
  failmatrix: 到期判据**前提缺失判红** 1 项（判据所指之物在当前树里不存在 ⇒ 判据失能 ⇒ **永远不会**到期 ⇒ 伪装成「还没到期」⇒ **判红**）
  ✘ 登记前瞻承诺 `XF_SOLVER_NO_STEP` 的**到期判据前提缺失**：当前树的公共头（`include/**/*.h`）里**没有声明**符号「XfAnalysis_AddStep」（按**代码区**全文搜） ⇒ **判据已失能** …
```

### 3.2 `S2`（**仍在**）—— 四个场景

| 场景 | 突变 | `实现文件` | `W003`（告警栏） | rc | stdout 点名被跳过的文件？ | 判定 |
|---|---|---|---|---|---|---|
| **2a 基线** | 无 | **28** | **6** | 0 | — | 参照 |
| **2b 半完成态** | `include/XF/Linalg/Sparse.h` → `include/XF/Linalg/Sparse/Sparse.h`，**故意不改 `#include`** | **27** | **14** | **0** | **否（`Csr.cpp` 出现 0 次）** | ❌ 静默 |
| **2c 构建仍通过的变体** | `Csr.cpp` 的 `#include "XF/Linalg/Sparse.h"` → **尖括号** `<XF/Linalg/Sparse.h>` | **27** | **5** | **0** | **否（0 次）** | ❌ 静默，**且编译器不兜底** |
| **2d 对照** | 把 `src/Linalg/Sparse/Csr.cpp` **整个删掉** | **27** | **5** | 0 | 否 | ⇒ **与 2c 计数器逐项相同** |

**⇒ 失效形态判定：`S2` =「**静默失能（最坏形态）**」**

1. **零提示**：stdout 里**没有一行**说「有实现文件因公共头解析不到而被跳过」；
   `Csr.cpp` 在 2b / 2c 的 stdout 里出现 **0 次**。
   （对比 `S1` 的旧形态**至少有**一行「到期判据不可解析」提示 + `声明不可解析 1 项` 计数 ⇒
   ⇒ **`S2` 比 `S1` 旧形态更恶劣：连提示都没有。**）
2. **零点名**：既不点名被跳过的文件，也不点名**解析不到**的头路径。
3. **零判别力**：2c（绑定丢了）与 2d（文件没了）的**全部 stdout 计数器逐项相同**
   （`实现文件 27` · `W003 5` · `违规 0` · `告警 196`）⇒ ⇒ **没有任何既有计数器能区分二者**
   ⇒ ⇒ 必须**新增**计数器，否则连「失能了」都无法被机器读到。
4. **编译器不兜底**（2c）：`include/` 是 **PUBLIC** include 目录
   （`CMakeLists.txt:120-125`：`$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>`）⇒
   `#include <XF/Linalg/Sparse.h>` **编译照样过** ⇒ ⇒ 门禁是唯一防线，而它此刻是瞎的。

**⚠ 修法设计的硬约束（实测得出）**：两个跳过分支的**基线成员数**不同
（`build/w32_b2_scope.py`，口径：主树 `61061d0` · 范围 `<root>/src` 全部 `*.cpp` · 排除生成桩）：

```
src 下 .cpp 总数            = 76
其中生成桩（跳过）           = 35
非桩、参与 W003 对账（impl_scanned 口径）= 28
★ 被「跳过」的实现文件        = 13（heads 空 0 / used_heads 空 13）
```

⇒ ⇒ **守卫不能守在 `used_heads 空` 分支上**（基线 **13** 个成员全是合法的「公共头无失败矩阵块」
⇒ 守它 = 13 处误伤）；**也守不到 2b/2c**（两个失败场景都落在 `used_heads 空` 分支）。
⇒ ⇒ 守卫必须守在**「路径解析」这一层**，不是「集合为空」这一层（详见 §4.1）。

### 3.3 `S3` / `S4` / `S5`（已修）—— 基线 + 搬走 `include/` + 两个残留孔探测

| 场景 | `lint` | `plancheck` | `unimplscan` |
|---|---|---|---|
| **3a 基线** | rc=0 · `扫描 234` · 无前提噪声 | rc=0 · `扫描 199` · 无前提噪声 | rc=0 · `公共头入口 448` · 无前提噪声 |
| **3b 搬走 `include/`** | rc=**1** · `扫描 165` · **`前提缺失 1 处`**（缺失扫描根：include） | rc=**1** · `扫描 130` · **`前提缺失 1 处`** | rc=**1** · `公共头入口 0` · **`前提缺失 1 处`**（公共头层缺失或为空） |
| **3c 搬走 `include/XF/`**（顶层根仍在） | rc=**0** · `扫描 234`（**不减**）· 无前提噪声 | rc=**1** · `扫描 199` · `发现 69 处`（P003 守卫按路径派生 ⇒ 另一条内容判据判红） | rc=**1** · `公共头入口 0` · **`前提缺失 1 处`** |
| **3d `include/` 内容搬走、**留空目录**（★ 新发现） | rc=**0** · `扫描 165`（**234→165**）· **无前提噪声** ⇒ ⚠ **静默缩面** | rc=**0** · `扫描 130`（**199→130**）· **无前提噪声** ⇒ ⚠ **静默缩面** | rc=**1** · `公共头入口 0` · **`前提缺失 1 处`** ⇒ ✅ 已堵 |

**判定**：

- **3b = W19 §4.4 的原始失效演示（`D1`）⇒ 三个门禁现在全部判红** ⇒ **`S3`/`S4`/`S5` 的失效形态已消失**。
- **3c**：`include/XF/` 改名但**仍在 `include/` 根下** ⇒ `lint`/`plancheck` 的**覆盖面不减**
  （`扫描 234` 一字未变）⇒ **不是残留孔**；`plancheck` 反而因「守卫按路径派生」判红 69 处（另一条内容判据）。
- **3d = 本单新发现的残留孔**：`lint`/`plancheck` 的守卫前提是「**扫描根存在**」，
  而 `unimplscan` 的前提是「**缺失或为空**」⇒ ⇒ **口径不一致** ⇒
  **根在、内容空** ⇒ `lint`/`plancheck` **静默缩面、rc 仍 0**（覆盖率掉 29% / 35% 而门禁不知道）。

### 3.4 主仓对象库零污染（实测）

```
  改动前：{'blob': 1553, 'tree': 1855, 'commit': 240}
  改动后：{'blob': 1553, 'tree': 1855, 'commit': 240}
  差集：{}
  ⇒ 判定：**零污染**（差集为空）
```

（口径：`git -C <主仓> cat-file --batch-all-objects --batch-check=%(objecttype)` 的计数，
时点：全部 17 个场景跑完前后，范围：主仓 `.git/objects` 全部对象。）

---

## 4. 修法方向（**只写方向，不写实现**）

> 三件套口径（承 W19 §5 / 裁定 200 / 裁定 202）：
> **① 符号定位（路径无关）** · **② 前提缺失 ⇒ 判红** · **③ 清单缺项点名**。
> **铁律：只许加严、不许放松。** 下表逐条判定「会不会放松既有判据」。

### 4.1 `S2`（**唯一仍存**）—— 建议**先做 ②③，把 ① 另立待裁项**

| 件 | 方向 | 会不会放松既有判据 |
|---|---|---|
| **② 前提缺失 ⇒ 判红** | 在 `tools/failmatrix.py:1385-1392` 的 include→头解析处**新增两个纯计数守卫**：<br>**守卫 A**：「`#include "XF/…"` 指向的头**解析不到**」⇒ 计数 + 点名；<br>**守卫 B**：「XF 路径出现在**不可识别形态**（尖括号 / 带斜杠的 `#include <…>`）」⇒ 计数 + 点名。 | **否**（**纯增量**）。实测误伤面（口径：主树 `61061d0` · 范围 `<root>/src` 全部非桩 `*.cpp`）：<br>`非桩 .cpp 数 = 41` · `#include "XF/…"` 引用数 = **112** · **守卫 A 命中 0 个文件** · **守卫 B 命中 0 个文件**（含斜杠的尖括号 include 出现 **0** 次）⇒ ⇒ **今天落地 = 0 误伤**，现有绿/红状态**一字不变**。 |
| **③ 清单缺项点名** | stdout 打印被点名的实现文件 + **单列计数**（口径参照 `tools/failmatrix.py:1599-1602` 的「到期判据**前提缺失判红** N 项」**单列**法 ⇒ **不混进**既有「发现/告警/登记」三栏计数）⇒ **既有两项计数的口径一字不动**。 | **否**（**只增不改**）。⚠ 建议口径：**默认模式只打印 + 计数**，`--strict` 才判红（W19 §5 修法④ 的同款建议）⇒ **不引入误报**；**是否默认判红由负责人裁定**（待裁项 ②）。 |
| **① 符号定位（根治）** | 把 W003 的对账基准从「按 include 路径找公共头」改成「**按符号归属**找公共头」⇒ **本仓已有先例**：同一文件里 W005 已是这么做的（`tools/failmatrix.py:1440-1442` + `:1461` 的 `_impl_defined_entries`）。 | ⚠ **可能放松** ⇒ **必须由负责人裁定**。理由：找公共头的方式变了 ⇒ **W003 的发现集合可能变** ⇒ 可能变少（放松）也可能变多（加严）⇒ 违反「只许加严」时**不可自决**。⇒ W19 §5 修法④ 已把这条记为「算法改动 · 超出本单范围」⇒ **本单沿用该定位，登记为待裁项 ①**。 |

### 4.2 `S3` / `S4` 的残留孔（§3.3 场景 3d）—— 加严加固（低优先）

| 方向 | 会不会放松既有判据 |
|---|---|
| 把 `tools/lint.py:374-377` 与 `tools/plancheck.py:241-244` 的前提从「扫描根**存在**」加严为「扫描根**存在且该根至少贡献 1 个被扫文件**」（口径对齐 `tools/unimplscan.py:155` 的「缺失**或为空**」）⇒ 覆盖面缩水必被点名。 | **否**（**只加严**）。实测：真树下四个根每个都**非空**（§3.0 基线 `扫描 234` / `199` 与 3b 的 `165` / `130` 之差即 `include/` 的贡献）⇒ 守卫**不触发** ⇒ 现有绿/红状态不变。 |

### 4.3 已修的三条 —— **不需要动作**（但保留既有验收项）

- **`S1`**：裁定 200 ⑧ 的**搬迁批核对项继续有效**：搬迁若把
  `include/XF/Solver/Analysis.h` 的 rev 提到 **5** ⇒ 该登记项**到期** ⇒ **判红**
  ⇒ 这是**正确行为**（到期判据的本意）⇒ `SOLVER-HEADER-FANOUT` 批次须显式核对这一条。
  ⚠ 本单实测（场景 1c）证明该批次**搬完头之后**这条判据**仍然活着** ⇒ 不会被「莫名其妙的红」绊住。
- **`S3`/`S4`/`S5`**：裁定 202 的守卫已在位；只需按 §4.2 补口径一致的那一档。

---

## 5. 排序建议（按「风险 × 修法代价」）

| 顺位 | 项 | 风险 | 修法代价 | 理由 |
|---|---|---|---|---|
| **1** | **`S2` 的 ②③**（守卫 A/B + 点名） | **高**：零提示 · 零点名 · 零判别力；且存在**构建照样通过**的形态 ⇒ 门禁是唯一防线而它瞎着 | **低**：纯增量计数器 + 输出行；**实测今天 0 误伤**（41 个非桩 .cpp / 112 处 `XF/` 引用 / 0 命中） | 唯一仍存的失能判据；且**不需要改任何既有判据口径** ⇒ 满足「只许加严」 |
| **2** | **`S2` 的 ①**（符号定位，根治） | 高（同上） | **高**：改 W003 的对账基准 ⇒ **可能放松** ⇒ 需负责人裁定 | 与 W005 的归属口径统一是**正确方向**，但**必须先有 ②③ 兜底**（否则过渡期不可观测）⇒ 故排在 ②③ 之后 |
| **3** | **`S3`/`S4` 残留孔**（3d） | 中低：需「目录在但内容空」这种手滑（批量 `mv` 漏一层） | **极低**：前提从「存在」加严为「存在且非空」 | 口径与 `unimplscan` 对齐；真树不触发 ⇒ 零风险 |
| **—** | `S1` | — | — | **已修**（裁定 200）⇒ 只保留搬迁批核对项 |
| **—** | `S3`/`S4`/`S5` 主项 | — | — | **已修**（裁定 202）⇒ 只按顺位 3 补口径 |

---

## 6. 遗留疑点 / 待裁项（**决定 + 依据 + 反向风险**）

| # | 事项 | 决定 | 依据 | 反向风险 |
|---|---|---|---|---|
| **待裁 ①** | `S2` 的**符号定位**（改 W003 对账基准）是否本批做 | **本批不做** ⇒ 登记为待裁项 | 会改 W003 的发现集合 ⇒ 可能放松 ⇒ 违反「只许加严」⇒ 组员无权自决；W19 §5 修法④ 已记为「算法改动」 | 拖延 ⇒ `S2` 的根因（按路径取数）继续存在 ⇒ 下一个搬迁批仍可能踩 |
| **待裁 ②** | `S2` 的新守卫**默认模式是否判红** | **建议默认只打印 + 计数，`--strict` 才判红** | 守卫 B 的命中面含「不可识别形态」，属**风格漂移**而非契约破缺 ⇒ 默认判红会引入噪声 | 若主人要求默认判红 ⇒ 需先确认守卫 A 的命中面在真树恒为 0（实测如此） |
| **待裁 ③** | 派工前提与实测不一致（派工写「剩 4 条」，实测「剩 1 条」） | **按实测报**（§0 的偏差声明） | `git log` 时序：`b568edd`(15:00:01, W19 交稿) → `d8655fd`(15:29:07, 裁定 202 守卫) ⇒ 派工单写在守卫落地**前** | 若派工单的「4 条」另有所指（如指「四个门禁」而非「四条判据」）⇒ 请负责人明确 |
| **待裁 ④** | 队列项 `GATE-TOOL-PATH-DEPENDENCY` 的 `owns` 仍只列 `docs/DEFECTS/evidence/gate_tool_path_dependency.md`，**未列本单新增的 `..._batch2.md`** | **本单不改 `queue.json`**（不在写面内）⇒ 提请负责人把 `owns` 扩到两个文件 | `docs/BACKLOG/queue.json` 的 `owns` 是派工器的冲突判定依据（裁定 180） | 下一批派工若不认本文件 ⇒ 证据件可能被下一任覆盖 |
| **待裁 ⑤** | §3.3 场景 3d 的残留孔（`lint`/`plancheck` 的「根在但内容空」）**未登记进队列项** | 本单只写进证据件；建议负责人另立一项 | 它**不在 W19 的 5 条里** ⇒ 属新发现 ⇒ 不宜塞进已结案的队列项 | 登记为独立项 ⇒ 多一次排期成本 |
| **说明 ⑥** | 本机 `/tmp` 是 **tmpfs**（派工单写 ext4） | 照用 `/tmp` | 隔离性质由「独立目录 + `git clone --shared`」保证（§3.4 实测主仓对象库零污染） | 断电即失 ⇒ 本单结论不可跨重启复现（但可按 §7 的命令重跑） |

---

## 7. 越权说明（自证）

- **本文件是本单唯一写面**（`docs/DEFECTS/evidence/gate_tool_path_dependency_batch2.md`，新建）。
- **未修改**：`tools/**` · `tests/**` · `include/**` · `src/**` · `cmake/**` ·
  `CMakeLists.txt` · `docs/DEFECTS/D-10-dense-rulings.md` · `docs/BACKLOG/queue.json` ·
  `docs/DEFECTS/evidence/gate_tool_path_dependency.md` · `docs/DEFECTS/evidence/solver_header_fanout_plan.md`
  · 以及 `docs/**` 下的任何其它文件（含另几位组员在写的
  `docs/DEFECTS/evidence/fatigue_adr_default_conflict.md` / `joint_sanitizer_gate.md` / `solver_dir_asymmetry.md`）。
- **未执行**（在**主仓**）：`git add` / `git commit` / `git push` / `git checkout` / `git stash` /
  `git restore` / `git clean`。
  （**隔离副本** `/tmp/xf_b2_iso` 内执行了 `git clone --shared` / `add` / `commit` / `reset --hard` /
  `clean -fd` —— 派工单明令「改动要 commit 进隔离树」，且已实测主仓对象库零污染。）
- **临时件**全部落在 `build/`（**gitignored**）：量具 `build/w32_b2_extract.py`（+ `--selftest`）、
  驱动 `build/w32_b2_demos.py`、作用域量具 `build/w32_b2_scope.py` / `build/w32_b2_guard.py`、
  取原始字节的 `build/w32_dump_lines.py`、脚本 `build/w32_*.sh`、
  输出 `build/_w32_b2_out/`（逐字 stdout + `report.txt`）。
- **未跑全量 ctest**；只单跑门禁工具本身（`failmatrix` / `lint` / `plancheck` / `unimplscan`）。

### 全部复跑命令（一条一条）

```bash
# 0) 量具自检（必须先过）
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_b2_extract.py --selftest'

# 1) 全部失效演示（S1 五场景 · S2 四场景 · S3/S4/S5 四场景 + 主仓零污染核对）
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_b2_demos.py'
#    逐字输出：build/_w32_b2_out/report.txt；每个场景的原始 stdout：build/_w32_b2_out/<场景>.<工具>.txt

# 2) S2 修法的「零误伤」量化（守卫 A / 守卫 B 的命中面）
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_b2_guard.py /mnt/e/MiniMax/XF'

# 3) S2 两个跳过分支的基线成员数（heads 空 / used_heads 空）
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_b2_scope.py /mnt/e/MiniMax/XF'

# 4) 源码逐字引文（`read` 工具会重排缩进 ⇒ 用这个取原始字节）
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_dump_lines.py tools/failmatrix.py:1384:1392'
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/w32_dump_lines.py tools/lint.py:373:388'

# 5) 时序证据（为什么派工前提已过期）
wsl -d Ubuntu-26.04 -- bash -lc 'cd /mnt/e/MiniMax/XF && git log --date=iso --pretty="%h %ad %s" -6'
```

---

**关联章节**：`docs/DEFECTS/evidence/gate_tool_path_dependency.md`（W19 普查 · 1082 行）·
`docs/DEFECTS/D-10-dense-rulings.md:4090-4123`（**裁定 200** · 路径依赖 + W23 根治验收）·
`docs/DEFECTS/D-10-dense-rulings.md:4159-4178`（**裁定 202** · 四门禁「前提缺失 ⇒ 判红」守卫验收）·
`docs/DEFECTS/D-10-dense-rulings.md:4180-4183`（**自订正 M** · 隔离副本的工具来源）·
`docs/DEFECTS/evidence/solver_header_fanout_plan.md`（搬迁计划 · 508 行）·
`tools/failmatrix.py`（`PROMISED` 表 · `_evaluate_expiry` · W003 段）· `tools/lint.py` ·
`tools/plancheck.py` · `tools/unimplscan.py` · `tools/deadopts.py`（裁定 202 的第四道门禁）·
`build/w32_b2_extract.py`（量具）· `build/w32_b2_demos.py`（演示驱动）· `build/_w32_b2_out/`（逐字输出）。
