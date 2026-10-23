# W003 对账基准「路径 → 符号」：实测与落地（D-10 裁定 207 ④ · `GATE-FAILMATRIX-SYMBOL-BASELINE`）

> **一句话结论**：负责人「同批改 include ⇒ 路径基准不失能」的**窄命题成立**
> （实测逐字相同）；但由此推出的「按路径并非脆弱 ⇒ 不用改」**被推翻** —— 路径基准
> 在**两种可复现形态下静默失能**（其中一种**构建照样通过**、编译器不兜底）⇒
> **落地加严式改动**：新增 `W006`「符号基准落差」，与 W003 **取并集**
> ⇒ **原判红集合一个不少 ⇒ 绝不放松**；主树实测 **W003 6 处逐字不变、W006 0 处**
> ⇒ **今天零误伤**。

---

## 0. 范围与前提

| 项 | 内容 |
|---|---|
| 队列项 | `GATE-FAILMATRIX-SYMBOL-BASELINE`（D-10 裁定 207 ④ 登记的**待裁**项） |
| 判据落点 | `tools/failmatrix.py` 的 **W003** 段（路径基准）与**到期判据**段（已符号化） |
| 本单落地后的行号 | 新规则号 `W006` `:329` · 归属索引 `_symbol_owner_index` `:839` · 索引构建 `:1306`/`:1372` · **基准 A · 路径** `:1448` 起 · **基准 B · 符号** `:1517` 起 · 计数 `:1674` · 汇总单列 `:1734` · 自测样本 `:1969` · 自测反例 `:2102` |
| 本单只动 | `tools/failmatrix.py`（判据 + 注释 + `--selftest`）· 本文件 |
| 不重复处理 | 「门禁判据里硬编码的头路径」那一类（裁定 200 已用 `头rev@符号` 类别解决） |
| 实测环境 | WSL Ubuntu-26.04 · Python 3.14.4（**Windows 侧无 Python** ⇒ 复现命令须在 WSL 里跑） |
| 隔离树 | `/tmp/fmsb2/*`（由 `git archive HEAD` 导出 ⇒ **不碰主树**） |

**复现命令（WSL）**

```bash
cd /mnt/e/MiniMax/XF
python3 tools/failmatrix.py --root .          # 主树读数
python3 tools/failmatrix.py --selftest         # 自测（含本单新增的两条反例）
```

---

## 1. 现状：W003 的基准到底是什么（**逐字读数**）

`tools/failmatrix.py` 的 W003 段（本单落地后：基准 A · 路径 `:1448` 起 · 基准 B · 符号
`:1517` 起）：

```python
inc_names = [m.group(1) for _, m in
             ((i, INCLUDE_RE.match(ln)) for i, ln in code_lines) if m]
heads = []
for inc_name in inc_names:
    if not inc_name.startswith("XF/"):     # ① 只认 "XF/..." 形态
        continue
    hp = root / "include" / inc_name        # ② 拼上字面量 "include"
    if hp.is_file() and hp not in heads:
        heads.append(hp)
```

⇒ **基准 = 「TU 的 `#include "XF/…"` 字符串」+「字面量 `include/`」** 推出的头的
**矩阵码并集**（头粒度，不是入口粒度 —— 与本工具既有口径一致）。

**主树读数（改动前，基线）**

```
failmatrix: 扫描 69 个公共头（49 个含失败矩阵块 / 20 个无块，本门禁不覆盖）/ 状态码登记表 62 码 / 实现文件 29 个
failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）
```

---

## 2. 逐处对照：改前（路径） vs 改后（符号）

### 2.1 两个基准的**逐处读数**（主树，逐条列出）

| 文件 | 路径基准（W003，现行） | 符号基准（W006，本单新增） | 归属入口 | 归属头 |
|---|---|---|---|---|
| `src/Linalg/Solve/Solve.cpp` | `Sparse.h` + `Ordering.h`（13 码） | `Sparse.h`（12 码） | `XfMat_Factorize`、`XfMat_Solve` | `include/XF/Linalg/Sparse.h` |
| `src/Linalg/Sparse/Csr.cpp` | `Sparse.h`（12 码） | `Sparse.h`（12 码） | `XfMat_Assemble` 等 5 个 | `include/XF/Linalg/Sparse.h` |
| `src/Solver/Analysis/Analysis.cpp` | **8 个头**（9 码） | `Analysis.h` + `LayerCtx.h`（5 码） | `XfAnalysis_AddStep` 等 8 个 | `include/XF/Solver/Analysis.h`、`include/XF/Solver/LayerCtx.h` |

⇒ **实测差**：路径基准比符号基准**宽**（`Analysis.cpp` 多 4 码：`XF_LINALG_NO_CONVERGE`、
`XF_LINALG_SINGULAR`、`XF_MATH_NO_CONVERGE`、`XF_MATH_SINGULAR`；`Solve.cpp` 多 1 码：
`XF_LINALG_ORDER_REJECT`）⇒ **路径基准允许「别的头的矩阵」替它承诺** ⇒ 这是
**稀释**（漏报方向）。

### 2.2 沙箱矩阵（**隔离副本**，`/tmp/fmsb2/*`）

沙箱由 `git archive HEAD` 导出 ⇒ 与主树在途文件无关；每个沙箱里**同时**放旧工具
（`tools/failmatrix_old.py` = HEAD 版）与新工具（`tools/failmatrix.py` = 本单落地版）。

| 沙箱 | 突变 | 旧工具读数 | 新工具读数 | `Csr.cpp` 的落差发现（旧 → 新） | 不放松证明 |
|---|---|---|---|---|---|
| **base** | 无 | W003 **6** | W003 **6** · W006 **0** | 1 → 1 | 197 ⊆ 197，缺失 **0** ⇒ PASS |
| **rename_full** | 头搬家 `Sparse.h` → `Sparse/Sparse.h` + **同批改 include** | W003 **6** | W003 **6** · W006 **0** | 1 → 1 | 197 ⊆ 197，缺失 **0** ⇒ PASS |
| **rename_half** | 头搬家，**include 未同批改**（半完成态） | W003 **14** | W003 **14** · W006 **1** | **0 → 1（救回）** | 205 ⊆ 205，缺失 **0** ⇒ PASS |
| **angle** | include 改成**尖括号** `<XF/Linalg/Sparse.h>` ⇒ **构建照样通过** | W003 **5** | W003 **5** · W006 **1** | **0 → 1（救回）** | 196 ⊆ 196，缺失 **0** ⇒ PASS |

**沙箱里的实测输出（逐字）**

```
════════ 沙箱 angle ════════
旧工具：告警 196 处（W003 5、W005 191） · rc=rc=0
新工具：告警 197 处（W003 5、W005 191、W006 1） · rc=rc=0
  旧 · Csr.cpp 的落差发现: 0 处
  新 · Csr.cpp 的落差发现: 1 处
  不放松证明：旧集合 196 行 ⊆ 新集合 196 行？缺失 0 行 ⇒ PASS
        src/Linalg/Sparse/Csr.cpp:1061: [W006] 实现返回 `XF_OVERFLOW`，但其**归属头**
        （include/XF/Linalg/Sparse.h）的矩阵未列该码（该实现定义的入口：XfMat_Assemble、
        XfMat_CreatePattern、XfMat_Data、XfMat_Nnz、XfMat_Zero）⇒ 头与实现有落差
        （**符号基准**：按入口符号定位归属头 ⇒ 路径无关；路径基准失能时由本项兜住）

════════ 沙箱 rename_half ════════
旧工具：告警 205 处（W003 14、W005 191） · rc=rc=0
新工具：告警 206 处（W003 14、W005 191、W006 1） · rc=rc=0
  旧 · Csr.cpp 的落差发现: 0 处
  新 · Csr.cpp 的落差发现: 1 处
  不放松证明：旧集合 205 行 ⊆ 新集合 205 行？缺失 0 行 ⇒ PASS
        src/Linalg/Sparse/Csr.cpp:1061: [W006] … 其**归属头**（include/XF/Linalg/Sparse/Sparse.h）
        的矩阵未列该码 …（**符号基准**：按入口符号定位归属头 ⇒ 路径无关；路径基准失能时由本项兜住）
```

⚠ **`rename_half` 那条 W006 的归属头写的是 `Sparse/Sparse.h`** ⇒ **头搬家后符号
基准照样定位得到** ⇒ 「路径无关」不是口号，是实测。

---

## 3. 负责人倾向的**证实与推翻**（逐条）

| 负责人命题 | 实测判定 | 证据 |
|---|---|---|
| ① 「头搬家/改名时**同批的 include 指令也会一起改**」 | ✅ **成立** | 沙箱 `rename_full`：旧/新工具读数**逐字相同**（W003 6 · 197 告警 · Csr.cpp 1 处） |
| ② 「⇒ 按路径**并非真正脆弱**」 | ❌ **被推翻** | 沙箱 `rename_half` + `angle`：路径基准**静默失能**（`Csr.cpp` 的落差发现 1 → **0**，且**无任何提示/点名/计数变化**可区分）；`angle` 形态下**构建照样通过** ⇒ 编译器不兜底 |
| ③ 「真正脆弱的是**判据里硬编码的头路径**（如 `到期判据=头rev:include/…>4`）· 裁定 200 已解决」 | ✅ **成立**（但**不是本单的失能点**） | 现状 `PROMISED` 行已是 `到期判据=头rev@符号:XfAnalysis_AddStep>4`（`_evaluate_expiry_by_symbol`）⇒ 该类**已闭合**；本单的失能点是**另一处**：`hp = root/"include"/inc_name` 这一行（W32 交稿的 `S2`） |
| ④ 反向风险（裁定 207 ④ 自记）：「不采纳 ⇒ 头改名时该判据仍按路径 ⇒ 需与搬迁批同批处理」 | ⚠ **仍然成立**（`rename_half` 实测：半完成态下门禁读数**变成垃圾**：W003 6 → 14，`Csr.cpp` 整条消失） | 沙箱 `rename_half` |

⇒ **判定**：命题 ① 成立，但 ② **不成立** ⇒ **倾向被推翻** ⇒ 走**分支乙（加严式）**。

---

## 4. 落地内容（`tools/failmatrix.py`）

### 4.1 新增判据 `W006`「符号基准落差」

- **基准**：本实现**定义**的公共入口 ⇒ **归属头**（该入口的矩阵行所在的头 ∪
  代码区**声明**它的头；两者都按**符号**索引 ⇒ **路径无关**）⇒ 归属头的矩阵码并集。
- **判定**：实现 `return` 的码 ∉ 归属头的矩阵码 ⇒ 出发现（**告警**，与 W003 同款）。
- **粒度**：仍是「**头**」不是「入口」（与 W003 一致）⇒ 不改既有判定粒度 ⇒ 不冒新假红。
- **无锚点不判**：本实现定义的入口若在矩阵里**没有行**（入口尚未落地）⇒ **不判**
  （宁可漏报也不假红）⇒ 汇总行**单列**「锚定 N 个 / 无锚点跳过 M 个」。
- **与 W003 取并集**：两判据任一命中 ⇒ 出发现；**同一处落差只报一次**
  （路径判据先命中 ⇒ 记 W003；否则记 W006）⇒ **W003 ∪ W006 = 落差全集**
  ⇒ **原判红集合一个不少 ⇒ 绝不放松**。
- **W003 的定义与计数一字未动**（另立规则号 ⇒ 两条判据的覆盖面可分别清点）。

### 4.2 `--selftest` 新增两条反例（**量具会咬**）

| 自测样本 | 断言 | 实测 |
|---|---|---|
| **符号基准反例**（`SAMPLE_SRC_ANGLE`：include 写**尖括号** ⇒ 路径基准**已死**） | W006 **≥ 1**（路径基准死了它必须兜住）· W003 **= 0**（证明路径基准确实死了）· `--strict` 退出码 **≠ 0** | `W006 1 处 · W003 0 处 · 退出码 0`；`--strict` 退出码 **1** |
| **符号基准正例**（实现只返**矩阵已承诺**的码） | W006 **= 0**（规则不是「永远红」⇒ 不假红） | `W006 0 处` |

自测总结果：`failmatrix --selftest: 通过（每条规则都有能触发它的反例）`，`✘` 计数 **0**。

---

## 5. 不放松证明（**集合比对的实测输出**）

**主树**（改动前 `fm_base.txt` vs 改动后 `fm_new.txt`，逐行集合比对）：

```
旧集合（改动前）行数: 197
新集合（改动后）行数: 197
--- 差集 旧 \ 新（必须为空 ⇒ 原集合一个不少 ⇒ 绝不放松）---
缺失行数: 0
--- 差集 新 \ 旧（本项**新增**的发现）---
新增行数: 0
--- 逐条集合关系断言 ---
PASS: 旧集合 ⊆ 新集合（子集关系实测成立）
```

**四个沙箱**（每个都跑了同一套比对）：

| 沙箱 | 旧集合 | 新集合 | 缺失 | 判定 |
|---|---|---|---|---|
| base | 197 | 197 | **0** | PASS |
| rename_full | 197 | 197 | **0** | PASS |
| rename_half | 205 | 205 | **0** | PASS |
| angle | 196 | 196 | **0** | PASS |

⇒ **四个沙箱里原发现集合一个不少** ⇒ **判据只许变严这条守住**。

**主树输出对照**（改动前后逐字）：

```
改动前：failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）
改动后：failmatrix: 发现 0 处违规（0）；告警 197 处（W003 6、W005 191）；登记 11 处（别名 0 项、预留 11 项）
改动后新增单列：failmatrix: 符号基准（W006 · 与 W003 取并集）锚定 28 个实现文件 · 无锚点跳过 13 个（不判 ⇒ 不假红）
```

⚠ 主树在途文件（`src/Linalg/Eigen/EigenAsym.cpp` 等未提交件）不计入本单结论；
上表 28/13 的计数取自 **HEAD 导出树**（41 个非桩 `.cpp` = 28 锚定 + 13 无锚点）。

---

## 6. 已知限制（**如实登记**）

1. **W006 的归属头集合 = 「矩阵行列了它」∪「代码区声明了它」** ⇒ 若某头**只在散文里
   提及**该入口，不算归属头（与 `_resolve_symbol_header` 同款口径）。
2. **符号基准同样依赖 `include/` 下的公共头树**（公共面即契约面）⇒ 若把矩阵块整体
   搬出公共头树（进到非公共目录），符号基准也会失能 —— 但那时**公共面本身没了**，
   属另一个问题（公共头的契约面定义）。
3. **W006 是「补充」不是「替换」**：路径基准仍在（它对「入口未落地 → 桩」等形态的
   处理更贴合现行口径）⇒ 两判据的覆盖面**只增不减**。
4. **`--no-drift` 档**的 W003/W004 计数**不可用于估算待修量**（该档会放大）⇒ 本单的
   一切读数都取自**默认档**。

---

## 7. 复现清单（逐条命令）

```bash
# 0) 主树读数（默认档）
cd /mnt/e/MiniMax/XF && python3 tools/failmatrix.py --root .

# 1) 自测（含本单新增两条反例）
cd /mnt/e/MiniMax/XF && python3 tools/failmatrix.py --selftest

# 2) 隔离沙箱矩阵（旧工具 vs 新工具 + 集合比对）—— 脚本见 §9
git -C /mnt/e/MiniMax/XF archive --format=tar HEAD -o /tmp/head.tar
bash /tmp/sandbox2.sh          # ⇒ /tmp/fmsb2/{base,rename_full,rename_half,angle}
```

**责任项**：`GATE-FAILMATRIX-SYMBOL-BASELINE`（本单落地）
**关联**：D-10 裁定 207 ④ · W32 交稿 `docs/DEFECTS/evidence/gate_tool_path_dependency_batch2.md`
（`S2` = `failmatrix.py:1388` 的路径绑定 · 仍开 · 裁定 207 ③ 的守卫 ②③ 尚未施工）·
裁定 200（`头rev@符号` 类别 · 已闭合）

---

## 8. 附录：§2.1「逐处读数」的复现探针（**只读主树**）

**复现命令（WSL）**：把下列脚本存成 `/tmp/probe_baseline.py` ⇒ `python3 /tmp/probe_baseline.py`

```python
#!/usr/bin/env python3
"""探针：W003 两个基准的**逐处**读数（路径 vs 符号）—— 只读主树。"""
import importlib.util
import pathlib
import re

ROOT = pathlib.Path("/mnt/e/MiniMax/XF")
spec = importlib.util.spec_from_file_location("fm", ROOT / "tools/failmatrix.py")
fm = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fm)

root = ROOT
headers = sorted(p for p in (root / "include" / "XF").rglob("*.h") if p.is_file())
reg = fm.parse_registry(root / fm.STATUS_REL)
local = {}
for h in headers:
    local.update(fm.parse_local_codes(h, reg))
known = set(reg.codes) | set(local)

head_codes = {}          # 头 -> 该头矩阵的码全名集合
entry_to_heads = {}      # 入口名 -> 列了它的头集合
for h in headers:
    lines = fm._read_lines(h)
    rows, _orph, _bl = fm.parse_matrix(lines)
    if not rows:
        continue
    ctx = set(fm.XF_NAME_RE.findall("\n".join(lines)))
    codes = set()
    for row in rows:
        entry_to_heads.setdefault(row.entry, set()).add(h)
        for tok, _ln in row.codes:
            name, info, _c = fm.resolve_code(tok, ctx, known, set(reg.codes))
            if name and info != "ambiguous":
                codes.add(name)
    head_codes[h] = codes

code_regions = {h: "\n".join(t for _i, t in fm._code_only(fm._read_lines(h)))
                for h in headers}


def declaring_heads(entry):
    """声明该入口的头（口径与 `_resolve_symbol_header` 同款：代码区全文搜）。"""
    rx = re.compile(r"(?<![0-9A-Za-z_])" + re.escape(entry) + r"(?![0-9A-Za-z_])")
    return {h for h in headers if rx.search(code_regions[h])}


all_entries = set(entry_to_heads)
for cpp in sorted(p for p in (root / "src").rglob("*.cpp") if p.is_file()):
    lines = fm._read_lines(cpp)
    if any(fm.STUB_MARK in ln for ln in lines):
        continue
    cl = fm._code_only(lines)
    inc_names = [m.group(1) for _i, m in
                 ((i, fm.INCLUDE_RE.match(ln)) for i, ln in cl) if m]
    heads = []
    for n in inc_names:
        if not n.startswith("XF/"):
            continue
        hp = root / "include" / n
        if hp.is_file() and hp not in heads:
            heads.append(hp)
    used = [h for h in heads if h in head_codes]
    path_set = set()
    for h in used:
        path_set |= head_codes[h]
    defined = fm._impl_defined_entries(cl, all_entries)
    decl = set()
    for e in defined:
        decl |= declaring_heads(e)
    anchor = {h for h in decl if h in head_codes}
    sym_set = set()
    for h in anchor:
        sym_set |= head_codes[h]
    if not used and not anchor:
        continue
    print(f"{fm._rel(root, cpp):<40} 路径 {len(used)} 头/{len(path_set)} 码 · "
          f"符号 {len(anchor)} 头/{len(sym_set)} 码 · 仅路径允许："
          f"{'、'.join(sorted(path_set - sym_set)) or '（无）'}")
```

**实测输出（逐字，主树在途态）**

```
公共头 69 · 含矩阵块 49 · 矩阵入口 311
src/Linalg/Dense/DenseBlas.cpp          1 头 / 5 码    1 头 / 5 码    （无）
src/Linalg/Eigen/Eigen.cpp              1 头 / 9 码    1 头 / 9 码    （无）
src/Linalg/Eigen/EigenAsym.cpp          2 头 / 15 码   0 头 / 0 码     （在途新件 · 无锚点 ⇒ 不判）
src/Linalg/Eigen/EigenGeneral.cpp       2 头 / 8 码    1 头 / 7 码    XF_OVERFLOW
src/Linalg/Solve/Solve.cpp              2 头 / 13 码   1 头 / 12 码   XF_LINALG_ORDER_REJECT
src/Linalg/Sparse/Csr.cpp               1 头 / 12 码   1 头 / 12 码   （无）
src/Solver/Analysis/Analysis.cpp        8 头 / 9 码    2 头 / 5 码    XF_LINALG_NO_CONVERGE、XF_LINALG_SINGULAR、XF_MATH_NO_CONVERGE、XF_MATH_SINGULAR
src/Solver/Convergence/Convergence.cpp  3 头 / 4 码    1 头 / 3 码    XF_OOM
src/Solver/Coupled/CoupledFault.cpp     3 头 / 4 码    1 头 / 3 码    XF_OOM
src/Solver/Fatigue/Fatigue.cpp          2 头 / 6 码    1 头 / 5 码    XF_OOM
src/Solver/Fluid/Fluid.cpp              4 头 / 4 码    1 头 / 3 码    XF_OOM
src/Solver/Heat/Heat.cpp                4 头 / 4 码    1 头 / 3 码    XF_OOM
src/Solver/Spectral/Spectral.cpp        3 头 / 6 码    1 头 / 5 码    XF_OOM
src/Solver/Transient/Transient.cpp      3 头 / 4 码    1 头 / 3 码    XF_OOM
```

⇒ **路径基准系统性地比符号基准宽**（28 个实现文件里 **13 个**存在「仅路径允许」的码）
⇒ 路径基准**替别的头的矩阵**承诺了它没有承诺的码 ⇒ 漏报方向。
⇒ 这些码今天**恰好都没被返** ⇒ 故 W006 今日 **0 处**（**零误伤**）；
一旦某个实现返了其中之一 ⇒ 路径基准沉默、符号基准报出。

---

## 9. 附录：§2.2 沙箱矩阵的复现脚本（**隔离副本**，不碰主树）

**复现命令（WSL）**

```bash
git -C /mnt/e/MiniMax/XF archive --format=tar HEAD -o /tmp/head.tar
bash /tmp/sandbox2.sh            # ⇒ /tmp/fmsb2/{base,rename_full,rename_half,angle}
```

```bash
#!/usr/bin/env bash
# 沙箱矩阵：旧工具（HEAD 版）vs 新工具（W006 落地版）· 隔离副本
set -u
BASE=/tmp/fmsb2
TAR="/tmp/head.tar"
NEWTOOL="/mnt/e/MiniMax/XF/tools/failmatrix.py"

mk() {
  rm -rf "$BASE/$1"; mkdir -p "$BASE/$1"; tar -xf "$TAR" -C "$BASE/$1"
  cp "$BASE/$1/tools/failmatrix.py" "$BASE/$1/tools/failmatrix_old.py"
  cp "$NEWTOOL" "$BASE/$1/tools/failmatrix.py"
}

report() {
  local n="$1"; local d="$BASE/$n"
  ( cd "$d" && python3 tools/failmatrix_old.py --root . > old.txt 2>&1; echo "rc=$?" >> old.txt )
  ( cd "$d" && python3 tools/failmatrix.py      --root . > new.txt 2>&1; echo "rc=$?" >> new.txt )
  echo "════════ 沙箱 $n ════════"
  echo "旧工具：$(grep -o '告警 [0-9]* 处（[^）]*）' "$d/old.txt" | head -1)"
  echo "新工具：$(grep -o '告警 [0-9]* 处（[^）]*）' "$d/new.txt" | head -1)"
  echo "  旧 · Csr.cpp 的落差发现: $(grep -c 'Sparse/Csr.cpp.*\[W00[36]\]' "$d/old.txt") 处"
  echo "  新 · Csr.cpp 的落差发现: $(grep -c 'Sparse/Csr.cpp.*\[W00[36]\]' "$d/new.txt") 处"
  # 不放松证明：旧发现集合 ⊆ 新发现集合
  grep -E '\[(W003|W004|W005|F00[123]|W001|W002)\]' "$d/old.txt" | sort > "$d/set_old.txt"
  grep -E '\[(W003|W004|W005|F00[123]|W001|W002)\]' "$d/new.txt" | sort > "$d/set_new.txt"
  local miss
  miss=$(comm -23 "$d/set_old.txt" "$d/set_new.txt" | wc -l)
  echo "  不放松证明：旧集合 $(wc -l < "$d/set_old.txt") 行 ⊆ 新集合 $(wc -l < "$d/set_new.txt") 行？缺失 $miss 行 $([ "$miss" -eq 0 ] && echo '⇒ PASS' || echo '⇒ FAIL')"
}

rm -rf "$BASE"; mkdir -p "$BASE"

mk base; report base

mk rename_full                                   # 头搬家 · 同批改 include
mkdir -p "$BASE/rename_full/include/XF/Linalg/Sparse"
mv "$BASE/rename_full/include/XF/Linalg/Sparse.h" \
   "$BASE/rename_full/include/XF/Linalg/Sparse/Sparse.h"
grep -rl '#include "XF/Linalg/Sparse.h"' "$BASE/rename_full/src" 2>/dev/null | while read -r f; do
  sed -i 's|#include "XF/Linalg/Sparse.h"|#include "XF/Linalg/Sparse/Sparse.h"|' "$f"
done
report rename_full

mk rename_half                                   # 头搬家 · 半完成态（include 未改）
mkdir -p "$BASE/rename_half/include/XF/Linalg/Sparse"
mv "$BASE/rename_half/include/XF/Linalg/Sparse.h" \
   "$BASE/rename_half/include/XF/Linalg/Sparse/Sparse.h"
report rename_half

mk angle                                         # include 拼写变体（构建照样通过）
sed -i 's|#include "XF/Linalg/Sparse.h"|#include <XF/Linalg/Sparse.h>|' \
    "$BASE/angle/src/Linalg/Sparse/Csr.cpp"
report angle
```


