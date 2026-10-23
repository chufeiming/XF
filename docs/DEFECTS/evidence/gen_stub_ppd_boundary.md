# 证据件：`tools/gen_stub.py` 的「预处理指令跨行」盲区（G11 覆盖面）

> **性质**：**覆盖面扩大（判据只许变严，不许放松）** —— 修的是 G11「公共头有
> 声明 ⇒ 必须有实现或桩」这条判据**看不见**若干公共入口的盲区；未改任何既有
> 判据的**方向**，未改退出码语义，未放宽任何一条。
> **基准 commit**：`181bc97`（`docs(canon): 裁定 224/225/226/227`）。
> **写面**：`tools/gen_stub.py` + 本件。**未改** `src/**` · `include/**` ·
> `tests/**` · `docs/BACKLOG/queue.json` · `txt/XF/**` · 其它任何 `tools/*.py`
> （`tools/unimplscan.py` **只读**）。
> **隔离**：全部改动在**隔离副本**里做（见 §0.2）；**主树 `tools/gen_stub.py`
> 未动**。

---

## 0. 前提与口径

### 0.1 复算命令（全部在 WSL 内，Windows 侧 `python3` 是 Store 占位程序）

```bash
# 隔离副本（worktree，起点 = HEAD 181bc97）
cd /mnt/e/MiniMax/XF-worktree/genstub-ppd
python3 tools/gen_stub.py --check   --root .     # 覆盖面读数 + rc
python3 tools/gen_stub.py --selftest --root .    # 阳性/阴性对照 + 集合相等
python3 tools/gen_stub.py --report   --root .    # 逐头清单

# 对照组（未修改的旧版）
git -C /mnt/e/MiniMax/XF show HEAD:tools/gen_stub.py > /tmp/gs_old.py
python3 /tmp/gs_old.py --check --root .          # 修前读数

# 集合相等（gen_stub ↔ unimplscan，两个方向都打印差集）
python3 tools/gen_stub.py --selftest --root .    # 第 ⑧ 项即此对照
```

### 0.2 ⚠ **测的是哪个提交态**（数字随树变，务必分清）

| 树 | 状态 | 桩文件 | 入口数随修复变化 |
|---|---|---|---|
| **隔离副本** `/mnt/e/MiniMax/XF-worktree/genstub-ppd` | `git worktree add --detach` @ `181bc97`，**干净**（`src/Mesh/Mesh/Stub.cpp` 仍含 8 个网格桩） | 桩 **245** / 真实实现 **239** | 443 → **449** |
| **主树** `/mnt/e/MiniMax/XF` | `181bc97` + **未提交的网格核心批**（`src/Mesh/Mesh/Mesh*.cpp` 等） | 桩 **238** / 真实实现 **249** | 443 → **449** |

⇒ 本件的所有读数**分两栏**给出。**桩数 / 真实实现数随在飞批不同而不同**，
但**入口数（449）与集合相等结论在两棵树上都成立**。

---

## 1. 根因（实测，非推测）

### 1.1 机制

`tools/gen_stub.py` 的 `split_statements()`（修前 `:169`）在**深度 0 的 `;`**
处断句；预处理指令只被丢弃**首行**（`:248` 的 `if c == "#" and at_stmt_start`）。

⇒ 一条 `#define` 的**宏体跨行**（行尾 `\` 续行）时，**续行不是指令**，它以
「代码」身份留在语句缓冲区里；而宏体**没有 `;`** ⇒ 缓冲区不结束 ⇒ **其后的
真实声明被粘进同一条语句** ⇒ 该语句随后被 `parse_decls()` 的某条守卫
**整条丢弃** ⇒ **该公共入口从 G11 视野里消失**。

⚠ **同一缺陷作用在 `.cpp` 上 ⇒ 更严重**：修前 `defined_in()` /
`definitions_with_body()`（`:463` / `:599`）**先**按行首 `#` 过滤指令
（留下续行），**再**调 `split_statements()` ⇒ 宏体把**其后的函数定义**粘走
⇒ **真实实现被漏认** ⇒ 生成器给**已实现**的入口再出一份桩 ⇒
**链接期 multiple definition**（`tools/gen_stub.py` 头部记述的正是这类事故）。

### 1.2 三个被吞的公共入口（逐条实测，含命中的是哪条守卫）

复现脚本按 `parse_decls()` 的**守卫顺序**逐条判定，输出：

```
[Core/Diag.h] stmt@line76 guard=no-name-in-head
    stmt = '(XfDiag_FillText((rec)->text, sizeof((rec)->text), __VA_ARGS__)) int32_t XfDiag_FillText(char* buf, int32_t cap, const char* fmt, ...)'

[Core/Diag.h] stmt@line197 guard=name-mismatch:while
    stmt = 'while (0) #define XF_STRINGIFY_(x) #x #define XF_STRINGIFY(x) XF_STRINGIFY_(x) void XfDiag_AssertFail(const char* file, int32_t line, const char* expr, XfStatus code)'

[Core/Status.h] stmt@line68 guard=contains-equals
    stmt = '((static_cast<int32_t>(seg) << 16) | static_cast<int32_t>(no)) #define XF_OK (static_cast<XfStatus>(0)) #define XF_BAD_PARAM XF_MAKE_STATUS(XF_SEG_CORE, 1) ... int32_t XfStatus_Segment(XfStatus st)'
```

| 入口 | 声明位置 | 粘连源（`#define` 自身行号） | 命中守卫 | 状态 |
|---|---|---|---|---|
| `XfDiag_FillText` | `include/XF/Core/Diag.h:95` | `XF_DIAG_TEXT` @ `Diag.h:81`（跨 2 行） | `no-name-in-head` | **已有真实实现** |
| `XfDiag_AssertFail` | `include/XF/Core/Diag.h:205` | `XF_STRINGIFY_` @ `Diag.h:199`（单行；粘连自上一条宏的 `} while (0)` 残留） | `name-mismatch:while` | **已有真实实现** |
| `XfStatus_Segment` | `include/XF/Core/Status.h:273` | `XF_MAKE_STATUS` @ `Status.h:96`（跨 2 行） | `contains-equals` | **已有真实实现** |

⚠ **对负责人根因描述的两处订正**（不影响结论）：
① 粘 `XfDiag_FillText` 的宏是 **`XF_DIAG_TEXT`**（`Diag.h:81`），不是
`XF_DIAG_REPORT`；`Diag.h` 内**不存在** `XF_DIAG_REPORT` 宏。
② 描述里的 `Diag.h:76` / `Status.h:68` / `Diag.h:197` 是**被粘语句的起始
行号**（`split_statements` 的 `cur_start`），**不是**宏自身的行号；宏自身
的行号是 `81` / `96` / `199`。**三个入口的声明行号（95 / 205 / 273）完全吻合**。

### 1.3 第二个盲区：伞头

`include/XF/XF.h` 的 `rel.parts[0]` = `XF.h`，**不在 `LAYERS` 层号表内**
⇒ 修前 `collect_headers()`（`:973`）整份跳过它（stderr 打「跳过 XF.h（层目录
不在层号表内）」）⇒ 它的 3 个公共入口对 G11 的「缺失的实现」判据**不可见**：
`XfVersion_Ask` / `XfAbi_Version` / `XfBuild_Ask`（声明于 `XF.h:69` / `:76` / `:86`，
且**全仓无第二处声明**）。

### 1.4 口径差（负责人实测的 443 ≠ 449）

修前两棵树的读数（实测）：

```
旧版 · 隔离副本: gen_stub --check: 公共头 68 个 / 入口 443 个；真实实现 239 个 / 桩 245 个
旧版 · 主树    : gen_stub --check: 公共头 68 个 / 入口 443 个；真实实现 249 个 / 桩 238 个
```

与 `tools/unimplscan.py --root .` 的「公共头入口 **449**」相比，**两个方向的
名字集合差**实测为：

```
--- gen_stub 有 / unimplscan 无: 0 个
--- unimplscan 有 / gen_stub 无: 6 个
    XfAbi_Version
    XfBuild_Ask
    XfDiag_AssertFail
    XfDiag_FillText
    XfStatus_Segment
    XfVersion_Ask
```

⇒ **差 6 个 = 3 个宏粘连丢失 + 伞头 3 个**。与负责人给出的口径一致。

---

## 2. 修复（**一处**覆盖头路径与源路径两条路）

### 2.1 改动清单（`tools/gen_stub.py`，修后行号）

| # | 位置 | 改动 | 消除了哪一类盲区 |
|---|---|---|---|
| ① | `:192` `strip_directives()`（**新**） | 按**逻辑行**整条丢弃预处理指令（含反斜杠续行），用**等长空格**替换 ⇒ 行号/列位置不变 | 宏体不再以「代码」身份残留 ⇒ **头路径**不再粘连声明、**源路径**不再粘连定义 |
| ② | `:268` `split_statements(code, pp_mode)` | 内部统一调 `strip_directives()`（口径 `"logical"`） | 头路径（`parse_decls`）与源路径（`defined_in` / `definitions_with_body`）**共用同一处** ⇒ 不可能再有一处修好另一处漏 |
| ③ | `:576` `defined_in()` / `:715` `definitions_with_body()` | **删掉**「按行首 `#` 过滤指令」那两行 | 旧过滤会**留下续行**（正是粘连源）⇒ 删掉后由 ② 统一处置 |
| ④ | `:101` `UMBRELLA_REL` + `:1090` `collect_headers()` | 伞头**单独收纳**、不进层号表过滤 | 伞头的公共入口**进入覆盖面** |
| ⑤ | `:1134` `render_all()` | 伞头**不产出桩文件** | 避免生成 `src/XF/XF/Stub.cpp`（**不在层号表内的新目录**，违反头目录镜像纪律） |
| ⑥ | `:1205` `run()` | 伞头**显式披露**行；「缺失的实现」对伞头声明的入口**追加点名** | 伞头未实现入口**不静默忽略** ⇒ 判红 |
| ⑦ | `:1446` `selftest()`（**新**）+ `--selftest` / `--legacy-pp` | 量具自检：阳性对照 + 阴性对照 + 伞头处置 + 集合相等 | 每条判据都有**能触发它的反例** |

⚠ **`GEN_VERSION` 仍为 `rev1`**（`:59`）：本次修复**不改动任何既有桩文件
的正文** ⇒ 改 `GEN_VERSION` 会让全部桩文件变旧 ⇒ `--check` 报「桩与头不同
步」而假红（该文件 `:39-41` 已有记述）。

### 2.2 伞头处置（**明确**）

> **伞头 `include/XF/XF.h` 进入 G11 覆盖面；但不产出桩文件。**

* **进覆盖面** ⇒ 它的 3 个入口与其它公共头**同等**受「缺失的实现」判据约束。
* **不产出桩文件** ⇒ 伞头**无层** ⇒ 无「头目录镜像」位置 ⇒ 生成
  `src/XF/XF/Stub.cpp` 会造出一个**不在层号表内的新目录**
  （`tools/gen_stub.py:80-86` 注释记述的正是这类事故：`Mesh/Mesh.h` 曾被
  映射到 `src/Mesh/Data/Stub.cpp`，覆盖掉手写真实实现）。
* **未实现的入口必须显式报出** ⇒ 两处：
  ① `--check` 打印伞头披露行（`进入覆盖面 / 已实现 N 个 / 待实现 M 个`）；
  ② 伞头声明的入口若既无真实实现、也无任何桩 ⇒ 落入
  `declared - have - gap_names` ⇒ 报「**缺失的实现** …；**伞头声明**（伞头不
  产出桩文件 ⇒ 该入口须在层内公共头声明并随该层实现，或补上真实实现）」
  ⇒ **判红**（`--check` rc=1）。
* **当前实测**：伞头 3 个入口**全部已有真实实现** ⇒ 「待实现 0 个」⇒ **不判红**。

---

## 3. 验收判据逐条实测

### 3.1 ✅ 判据 1：**集合相等**（不是计数相等；两个方向的差集都打印）

`--selftest` 第 ⑧ 项（**走真实 CLI 路径**；`unimplscan.collect_entries` 即
`unimplscan --root .` 打印的那个「公共头入口 N」的同源集合）：

**隔离副本（HEAD 181bc97）**：

```
[selftest]   gen_stub 入口 449 个 / unimplscan 入口 449 个
[selftest]   差集 gen_stub - unimplscan = []（0 个）
[selftest]   差集 unimplscan - gen_stub = []（0 个）
[selftest] ✔  ⑧ 集合相等（gen_stub ↔ unimplscan）：两向差集均为空（gen_stub 449 / unimplscan 449）
```

**主树（含未提交网格批）**（同一脚本、只换 `--root`）：

```
gen_stub: 公共头 69 个 / 入口合计 449 / 去重后 449
gen_stub: 真实实现 249 个 / 桩 238 个
unimplscan: 公共头入口 449
real ∩ declared(gen_stub) = 211
real - declared(gen_stub) = 38
--- gen_stub 有 / unimplscan 无: 0 个
--- unimplscan 有 / gen_stub 无: 0 个
```

⇒ **两个方向的差集都是空集（已逐个打印，不是只报布尔值）**；
**未用「计数相等」代替集合相等**，**未用两个计数相减断言差为零**。

### 3.2 ✅ 判据 2：**桩数不变** + 工具输出首次自洽

| 树 | 修前 | 修后 | 桩数变化 | 自洽式 |
|---|---|---|---|---|
| 隔离副本 | 入口 443 / 真实实现 239 / **桩 245** | 入口 **449** / 真实实现 **239** / **桩 245** | **0（不变）** | 204 + 245 = **449** ✅ |
| 主树 | 入口 443 / 真实实现 249 / **桩 238** | 入口 **449** / 真实实现 **249** / **桩 238** | **0（不变）** | **211 + 238 = 449** ✅ |

⇒ 修前 443 与 449 **不自洽**（443 ≠ 449）；修后**首次自洽**：
「入口 = (真实实现 ∩ 已声明) + 桩」在两棵树上都成立。

⚠ 口径说明：「真实实现 N」是**构建成员内非生成文件所定义的入口数**（含 38/35
个**未在公共头声明**的入口）⇒ 它**大于**「真实实现 ∩ 已声明」。

### 3.3 ✅ 判据 3：**阳性对照（头路径）** —— 先旧版判红、再新版判绿

**夹具（最小样本 · 形态照抄真树的 `Diag.h`）**：

```c
#define XF_FIXTURE_TEXT(rec, ...)                                            \
    (XfFixture_FillText((rec)->text, sizeof((rec)->text, __VA_ARGS__))
int32_t XfFixture_FillText(char* buf, int32_t cap, const char* fmt, ...);
int32_t XfFixture_Plain(int32_t v);
int32_t XfFixture_Src(int32_t v);
```

**① 未修改的旧版**（`git show HEAD:tools/gen_stub.py`，逐字未改）：

```
rc=1
  缺失的桩文件 src/Core/Fixture/Stub.cpp（本应含 1 个入口的桩：XfFixture_Plain）
  缺失的实现 XfFixture_Plain（公共头有声明、无真实实现、也无桩）
gen_stub --check: 公共头 1 个 / 入口 2 个；真实实现 1 个 / 桩 1 个
```

⇒ **旧版判红**：`XfFixture_FillText` **完全不可见**（入口只数到 **2** 个）；
`XfFixture_Plain` 被误判成「缺失的实现」（尽管源里有它的定义）。

**② 修复后的新版**：

```
rc=1
  缺失的桩文件 src/Core/Fixture/Stub.cpp（本应含 1 个入口的桩：XfFixture_FillText）
  缺失的实现 XfFixture_FillText（公共头有声明、无真实实现、也无桩）
gen_stub --check: 公共头 1 个 / 入口 3 个；真实实现 2 个 / 桩 1 个
```

⇒ **新版判绿**：`XfFixture_FillText` 被认出（入口 **3** 个）；真实实现 **2** 个。

**③ `--legacy-pp` 对照档**（修复前口径的逐字保留，走**同一条 CLI 路径**）：

```
rc=1
  缺失的桩文件 src/Core/Fixture/Stub.cpp（本应含 1 个入口的桩：XfFixture_Plain）
  缺失的实现 XfFixture_Plain（公共头有声明、无真实实现、也无桩）
gen_stub --check: 公共头 1 个 / 入口 2 个；真实实现 1 个 / 桩 1 个
gen_stub: ⚠ **旧口径**（预处理指令只丢首行）——覆盖面比修复前小，**不得**用于门禁；仅供自检对照。
```

⇒ **与 ① 逐字一致** ⇒ 阳性对照的判别力**确实来自修复本身**，不是夹具写错。

### 3.4 ✅ 判据 4：**阳性对照（源路径）**

同一夹具里，`src/Core/Fixture.cpp` 的 `XfFixture_Plain` 的**定义**被宏体粘住：

```c
#define XF_FIXTURE_SHIFT(x)                                                  \
    ((x) + 1)

int32_t XfFixture_Plain(int32_t v)
{
    return XF_FIXTURE_SHIFT(v);
}
```

| 口径 | 待桩名单（`--check` 的「缺失的桩文件 … 本应含 N 个入口的桩：…」） | 真实实现 | 含义 |
|---|---|---|---|
| 旧版 / `--legacy-pp` | `['XfFixture_Plain']` | **1** 个 | **已实现**的入口被判成待桩 ⇒ 会再出一份桩 ⇒ **链接期 multiple definition** |
| 修复后 | `['XfFixture_FillText']` | **2** 个 | 真实实现被认出 ⇒ **不再多出桩** |

⇒ `--selftest` 第 ③④ 项即此对照（断言对象是**待桩名单**，不是「缺失的实现」
名单 —— 后者只对**已声明**的入口成立）。

### 3.5 ✅ 判据 5：**伞头处置**

`--selftest` 第 ⑥⑦ 项（真实 CLI + 真实沙箱）：

```
[selftest] ✔  ⑥ 伞头进入覆盖面并显式报出未实现入口：伞头入口 XfFixture_Version 被显式点名（rc=1）
[selftest] ✔  ⑦ 伞头不产出桩文件（层内头照常产出）：无 src/XF*/ 桩文件（stray=[]）；层内头仍产出 src/Core/Layer/Stub.cpp（rc=0）
```

⇒ 伞头**未实现的**入口被**显式点名**（不静默忽略）；**生成档跑完后 `src/` 下
没有任何 `XF*` 目录**；层内头的桩**照常产出**。

真树上的伞头披露行（隔离副本）：

```
gen_stub --check: 伞头 XF.h：3 个入口**进入覆盖面**；已实现 3 个 / 待实现 0 个；**伞头不产出桩文件**（伞头无层 ⇒ 无「头目录镜像」位置）
```

### 3.6 ✅ 判据 6：**既有桩文件逐字不变**

* 隔离副本 `git status --short` ⇒ **仅** `M tools/gen_stub.py` + 本件（新文件）
  ⇒ **没有任何 `src/**` 变更** ⇒ **36** 个生成桩文件（实测
  `grep -rl 'XF_STUB_GENERATED' src --include=Stub.cpp | wc -l` = **36**）
  **逐字未变**。
* 新版 `--check`：**桩同步问题 0 处**（隔离副本与主树**都是 0**）。
* ⇒ **既有桩文件无需重生成**；**未**出现「桩与头不同步」。

### 3.7 ✅ 判据 7：**rc 语义不变**

| 场景 | 修前 rc | 修后 rc |
|---|---|---|
| 无缺失实现（隔离副本 / 主树，`--check`） | **0** | **0** |
| 有缺失实现（自检夹具沙箱，`--check`） | 1 | 1 |
| `--report` | 0 | 0 |
| `--selftest` | （修前无此档） | 0（8/8 通过） |

⇒ 退出码语义**一条未改**；新增的 `--selftest` / `--legacy-pp` 是**独立档位**，
不改既有档位行为（`--legacy-pp` 会打印「**不得**用于门禁」的告警）。

### 3.8 ✅ 判据 8：**未改其它 `tools/*.py`**

隔离副本 `git status --short` ⇒ **仅** `M tools/gen_stub.py` + 本件（新文件）；
**无任何其它 `tools/*.py` 变更**。`tools/unimplscan.py` **只读**（被
`--selftest` 第 ⑧ 项 `import` 调用，未修改）。

### 3.9 附带门禁实测（隔离副本，HEAD 181bc97）

| 门禁 | 命令 | rc | 读数 |
|---|---|---|---|
| G3 静态检查 | `python3 tools/lint.py --root .` | **0** | 扫描 247 文件，发现 **0** 处 |
| 头盒式检查 | `python3 tools/plancheck.py --root .` | **0** | 扫描 208 文件，发现 **0** 处 |
| G5 ABI 冻结 | `python3 tools/abi.py --check --root .` | **0** | 快照一致（版本 0.2.0，2688 行 / 2213 条条目） |
| G12 未达标实现 | `python3 tools/unimplscan.py --root .` | **0** | 公共头入口 449 / 非桩实现覆盖 204 / 仅桩 245 |
| G11 桩同步 | `python3 tools/gen_stub.py --check --root .` | **0** | 公共头 69 / 入口 449；桩同步问题 **0** 处 |
| G11 自检 | `python3 tools/gen_stub.py --selftest --root .` | **0** | 合计 **8** 项，失败 **0** |

---

## 4. `--selftest` 逐项（真实 CLI 路径 · 阳性 + 阴性对照）

```
[selftest] ✔  ① 旧口径判红（头路径 · 阳性对照的判别力）：旧口径**漏认** XfFixture_FillText（宏体粘连）；同一夹具里的普通声明 XfFixture_Plain 仍认得出 ⇒ 对照不是恒真（rc=1）
[selftest] ✔  ② 新口径判绿（头路径）：新口径**认出** XfFixture_FillText（宏体不再粘连）；待桩名单 = ['XfFixture_FillText']（rc=1）
[selftest] ✔  ③ 旧口径漏认真实实现（源路径）：旧口径把**已实现**的 XfFixture_Plain 判成待桩（待桩名单 = ['XfFixture_Plain']）⇒ 会再出一份桩 ⇒ 链接期 multiple definition
[selftest] ✔  ④ 新口径认出真实实现（源路径）：新口径认出 XfFixture_Plain 的真实实现（待桩名单 = ['XfFixture_FillText']，真实实现 2 个）⇒ 不再多出桩（rc=1）
[selftest] ✔  ⑤ 阴性对照（正常声明/定义不受影响）：正常实现 XfFixture_Src 在两种口径下都不被判成待桩（旧 ['XfFixture_Plain'] / 新 ['XfFixture_FillText']）
[selftest] ✔  ⑥ 伞头进入覆盖面并显式报出未实现入口：伞头入口 XfFixture_Version 被显式点名（rc=1）
[selftest] ✔  ⑦ 伞头不产出桩文件（层内头照常产出）：无 src/XF*/ 桩文件（stray=[]）；层内头仍产出 src/Core/Layer/Stub.cpp（rc=0）
[selftest]   gen_stub 入口 449 个 / unimplscan 入口 449 个
[selftest]   差集 gen_stub - unimplscan = []（0 个）
[selftest]   差集 unimplscan - gen_stub = []（0 个）
[selftest] ✔  ⑧ 集合相等（gen_stub ↔ unimplscan）：两向差集均为空（gen_stub 449 / unimplscan 449）
[selftest] 合计 8 项，失败 0
```

⚠ 沙箱只落**系统临时目录**（`tempfile.mkdtemp`），跑完 `shutil.rmtree`；
**不写仓内任何受管基线**（`docs/ABI/`、`docs/BENCH/` 一律不碰）。

---

## 5. 局限与风险

1. **未注册进 ctest**：`--selftest` 是**新增档位**，但 `tests/CMakeLists.txt`
   **不在本项写面内** ⇒ 尚未注册为 ctest 用例 ⇒ 需负责人另行接线
   （建议 `add_test(NAME gate_gen_stub_selftest …)`）。
2. **`#if 0` 块内的声明仍会被算成入口**（本次未处理）：XF 现有公共头**实测
   无 `#if 0` 块**（`grep -rn '#if 0' include/` = **0** 处；全 `include/` 的
   条件编译指令共 **426** 行 / **69** 头，均为 include 护栏与 `extern "C"`
   包裹），故**当前无影响**；若将来引入，需另立一项。
3. **`strip_directives` 的续行判定**按「行末非空白字符是**奇数**个反斜杠」
   （C 的规则）；未覆盖「反斜杠后跟行尾空白」的畸形写法（GCC 会告警）。
4. **伞头的 3 个入口目前全在 `XF.h` 单独声明**（全仓无第二处声明）⇒ 它们
   **没有镜像头** ⇒ 若将来其中任一被抽到层内公共头，伞头与层内头将**重名
   声明**（现有去重逻辑会按头序只生成一次桩，并在 `--check` 打印「被多个公共
   头声明」提示）。
5. **数字随树变**：本件的「桩 245 / 真实实现 239」属**隔离副本 @ HEAD**；
   主树（含未提交网格批）为「桩 238 / 真实实现 249」。**入口 449 与集合相等
   结论在两棵树上都成立**。
6. **本项未提交**（按派工要求由负责人统一提交）；**主树 `tools/gen_stub.py`
   未动** ⇒ 主树此刻的门禁读数仍是**修前**的 443。

---

## 6. 复算脚本（临时，落系统临时目录，**不进仓**）

本件 §1.2 的守卫定位、§3.1 的集合差、§3.3 的旧/新对照，均由三个**临时**脚本
产出（`%TEMP%\xf_gs\`：`measure.py` / `diag.py` / `evidence_run.py`），
**不进仓**（进仓会变成第二份事实源 ⇒ 漂移风险）。
其逻辑已分别由 `--selftest` 第 ⑧ 项（集合相等）与第 ①–⑤ 项（对照）**固化进
工具本体** ⇒ 复算时**优先用 `--selftest`**。
