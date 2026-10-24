# 证据件 · `tools/cov_anchor.py`（覆盖矩阵表 B「断言锚」列 · 标识符存在性门禁）

> **件号**：COV-ANCHOR-GATE（组员派工件 · 队列项 `GATE-COVERAGE-ANCHOR-EXISTS` 对应件）
> **作者**：组员（worker） · **日期**：2026-10-24 · **时点**：commit `d5a07d9` + 工作树
> **写面**：`tools/cov_anchor.py`（新建） · 本件（新建）——**未触碰** `tools/xref_anchor.py`、
> `txt/XF/**`、`tests/**`、`include/**`、`src/**`、`docs/BACKLOG/queue.json`、他人证据件。

---

## 1. 一句话结论

新门禁 `tools/cov_anchor.py` 可用：它把「18 篇表 B 的锚列标识符是否在 `tests/` 里真实存在」
变成**可复算的读数**——实测 **表 B 14 张表 / 193 数据行 / 184 锚行 / 183 互异锚 / 命中 0 /
未命中 183**；**常规档 rc=0（只报告不判红）**，**诊断档 `--strict` rc=1**（有牙齿），
阳性/阴性对照**走真实 CLI 路径**且**真仓与夹具双侧都通过**。

---

## 2. 工具档位（常规档 ≠ 诊断档）

| 档位 | 命令 | 语义 | 真仓 rc |
|---|---|---|---|
| **常规档（门禁档）** | `python3 tools/cov_anchor.py --root .` | **只报告不判红** ⇒ rc=0；仅**量具失明**判红 | **0** |
| **诊断档** | `python3 tools/cov_anchor.py --root . --strict` | **未命中锚**按判红处理 | **1**（预期红：锚列尚未重指） |
| 机器可读 | `--json` | 同一 payload 的 JSON 形态（CI / 派工器读） | 0 |

**为什么常规档不能判红**：锚列**尚未重指**（正本 §19 `A-302` / `A-303` 已把它登记为已知
未修项）⇒ 未命中 183 个是**已登记的现状**，不是新违规 ⇒ 常规档判红即**假红**。
⇒ 判红集合**默认为空**；`--strict` 是**另一个显式档位**，**不得**用作 CI 阻断门禁。

**失明守卫（常规档唯一判红项）**：正本/测试面缺失（rc=2）· 锚列找不到 / 表 B 解析 0 行 /
扫描面 0 源文件（rc=1）⇒ **假绿即红**（沿用 `xref_anchor.py` 的 X005 思路）。

---

## 3. 口径声明

| 项 | 口径 |
|---|---|
| **正本** | `txt/XF/18_功能覆盖矩阵.md`（默认；`--matrix` 可覆盖） |
| **表 B 范围** | 表头含「断言锚」**列**（单元格**整格等于**「断言锚」）**且**首列**整格等于**「编号」的表 ⇒ 实测 14 张（表头行 133/183/229/271/314/361/409/451/491/529/563/616/654/675） |
| **锚列定位** | **按表头内容定位**（实测「断言锚」列索引 = 5，由内容判定得出）⇒ **不写死列号** |
| **锚行** | 锚列单元格去反引号/星号/空白后**整格匹配单个标识符** `[A-Za-z_][A-Za-z0-9_]*` |
| **非锚行** | 锚列非单个标识符（实测 9 行，**全为占位 `—`**）⇒ **不入分母**，但**列出**（行号可回查） |
| **排除规则** | 单元格内**出现**「断言锚」字样但**不整格等于**它 ⇒ **不**当锚列表（如 §19「已知未修项」表里的 `A-302` / `A-303` 两行，其单元格内是「断言锚列全部为占位名…」等**整句**）⇒ 工具**按表头行清单**报出所采用的 14 张表（可逐张核对） |
| **扫描面** | `tests/` 下源文件（`.c/.cc/.cpp/.cxx/.h/.hpp/.hxx/.inl/.ipp/.py`）· 排除 `build/` `.git/` `__pycache__/` 等 |
| **命中判据** | 锚标识符在扫描面内**以标识符边界出现**（前后非 `[A-Za-z0-9_]`）；出现处再分「**调用/定义形**」（紧跟 `(`）与「**提及形**」 |
| **两个口径并列** | **互异口径**（去重后的锚数）与**行口径**（锚行数）**同时报出** ⇒ 两者不等时，差 = **锚被复用**（实测差 1：`TestL8_Mode_RigidBox` 出现在 L140 与 L367） |
| **时点** | 读数取自**工作树**（未钉 commit）⇒ 正本 / `tests/` 变动后须重跑（复算命令见 §4） |

---

## 4. 读数（三件套：来源 · 范围口径 · 复算命令）

**复算命令（整段可逐字重放）**

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --root . --json'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --selftest'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --root . --strict'   # 预期 rc=1
```

| 数字 | 值 | 来源 | 范围口径 | 复算命令 |
|---|---|---|---|---|
| 表 B 表数 | 14 | `tools/cov_anchor.py` rev1（工作树） | 正本 18 篇 · 表头整格含「断言锚」且首列整格为「编号」 | §4 第 1 条（输出行「表 B 表 = 14 张」） |
| 表 B 数据行 | 193 | 同上 | 14 张表的**数据行**（不含表头/分隔行） | 同上（「表 B 数据行 = 193」） |
| 锚行 / 非锚行 | 184 / 9 | 同上 | 锚行 = 末列整格单个标识符；非锚行 = 占位 `—` | 同上 |
| 互异锚 | 183 | 同上 | 184 锚行去重（差 1 = `TestL8_Mode_RigidBox` 复用） | 同上 |
| 命中 / 未命中（互异） | **0 / 183** | 同上 | 扫描面 = `tests/` 全部源文件 | 同上 |
| 命中行 / 未命中行（行口径） | 0 / 184 | 同上 | 同上 | 同上 |
| 扫描面文件数 | 74 | 同上 | `tests/` 下扩展名白名单命中的源文件 | 同上（「扫描面 = 74 个 tests/ 源文件」） |
| 工具行数 | 300 | `wc -l tools/cov_anchor.py` | — | `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && wc -l tools/cov_anchor.py'` |

> ⚠ **规模型数字以实测为准**：锚列随表 B 增行而变 ⇒ 上表数字**只代表本时点**（commit
> `d5a07d9` + 工作树未改）⇒ 复算命令见 §4，**不把数字当常量引用**。

### 4.1 ★ 量具自证：**与正本自述交叉校验一致**

正本 §1.4 自述（**独立作者、另一套量具**）：「表 B 的『断言锚』列覆盖 **193 行**（末列为
单个锚标识符者 **184** 行 · 互异锚 **183** 个）—— 全部 183 个在 `tests/` 内 0 命中」。

本工具（**本轮独立实现**）实测：**193 / 184 / 183 / 命中 0** ⇒ **四个数字逐个吻合**
⇒ 解析口径（表 B 范围、锚列定位、非锚行处理）与正本口径**一致**，且「0 命中」被**独立复现**。

---

## 5. 阳性 / 阴性对照（走**真实 CLI 路径**）

### 5.1 夹具对照（`--selftest`，子进程 + argv ⇒ 真 CLI）

夹具落**系统临时目录**（不落仓内）；夹具正本 = 3 行表 B（1 个真实 `Case*` 锚 · 1 个
不存在锚 · 1 个占位 `—`）；夹具测试面 = 1 个 `void CaseSelftestReal() { }`。

```
cov_anchor --selftest: 互异锚 = 2 · 命中 = 1 · 未命中 = 1 · 非锚行 = 1
cov_anchor --selftest: 常规档 rc=0（应 0：报告档不判红）
cov_anchor --selftest: 阳性对照 ✓ TestSelftestBogus_XYZ 被报出（未命中清单）
cov_anchor --selftest: 阴性对照 ✓ CaseSelftestReal 被认作命中
cov_anchor --selftest: 表 B 行数口径 ✓ total=3 锚行=2
cov_anchor --selftest: 正本行号 ✓ 未命中项带 L5
cov_anchor --selftest: 文本输出 ✓ 未命中锚已列出
cov_anchor --selftest: 诊断档 --strict rc=1（应 1：未命中判红）
cov_anchor --selftest: 幂等性 ✓ 两次运行输出逐字节相同
cov_anchor --selftest: 测试面缺失 rc=2（应非 0：失明须判红）
cov_anchor --selftest: 通过（每条判据都有能触发它的对照）
```
（`--selftest` 的 rc = **0**；复算：`python3 tools/cov_anchor.py --selftest`）

### 5.2 ★ 真仓对照（不动 `tests/`，改 `build/` 下的**正本副本**）

生成脚本 `build/covanchor/mk_control.py`（只写 `build/`）把副本的 L135 / L136 两格锚
分别换成 **真实存在的 `CaseNV01Cantilever`** 与 **不存在的 `TestPosControl_Bogus_9f3a`**：

```
[CTRL] 正本副本 L135 锚 ⇒ CaseNV01Cantilever
[CTRL] 正本副本 L136 锚 ⇒ TestPosControl_Bogus_9f3a
rc = 0 | 互异锚 = 183 | 命中 = 1 | 未命中 = 182 | 锚行 = 184 | 非锚行 = 9
命中锚 = ['CaseNV01Cantilever']
  命中位置 = [('tests/Numeric/TestNumericAnalytic.cpp', 94, 'call'),
              ('tests/Numeric/TestNumericAnalytic.cpp', 643, 'call')] · 正本行号 = [135]
阳性对照（不存在标识符）在未命中清单 = True
阳性对照正本行号 = [[136]]
阴性对照（真实 Case*）在命中清单 = True
```

⇒ **阴性对照**：真实 `CaseNV01Cantilever`（定义于 `tests/Numeric/TestNumericAnalytic.cpp:94`，
调用于同文件 `:643`）被认作**命中**，并报出**命中位置**；**阳性对照**：不存在的
`TestPosControl_Bogus_9f3a` 被**报出在未命中清单**并带**正本行号 L136**。
（互异锚 183 不变、命中 1 / 未命中 182 ⇒ 逻辑自洽：替换掉的那个锚从 183 个未命中里移出。）

复算：

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/covanchor/mk_control.py'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --root . --matrix build/covanchor/control_matrix.md --tests tests --json'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/covanchor/check_control.py'
```

---

## 6. 复现性（同命令两次读数**逐字相同**）

```
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --root . > build/covanchor/f1.txt 2>&1'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/cov_anchor.py --root . > build/covanchor/f2.txt 2>&1'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmp build/covanchor/f1.txt build/covanchor/f2.txt && echo IDEMPOTENT=YES'
```
⇒ 实测 **IDEMPOTENT=YES**（两次输出逐字节相同）。**成因**：输出**不含时间戳、不含绝对
路径**（相对 `--root` 的路径），排序全部显式（锚按字典序、行号按正本顺序）。

---

## 7. 常规档门禁读数（**禁 `--strict`**）

| 门禁 | 命令 | 读数 | rc |
|---|---|---|---|
| G3 静态检查 | `python3 tools/lint.py --root .` | 扫描 265 文件，发现 **0** 处 | **0** |
| 编码 | `python3 tools/enccheck.py --root .` | 扫描 473 个文本文件，发现 **0** 处 | **0** |
| 盒式头/头目录镜像 | `python3 tools/plancheck.py --root .` | 扫描 223 文件，发现 **0** 处 | **0** |
| 队列自检 | `python3 tools/dispatch.py --check` | **队列校验通过** | **0** |
| 散文↔矩阵 | `python3 tools/prose_matrix_check.py --root .` | 扫描 69 个公共头 / 对账 311 个入口；**发现 313 处差异（PM001 0 · PM002 11 · PM003 0 · PM004 302）** ⇒ 默认档**只报不判红**（仅 PM001 在 `--strict` 下判红） | **0** |

> ⚠ **「扫描 N 文件」是移动数**（并行组员在途新增文件会改变它）⇒ **以实测为准**，复算命令
> 见各行命令。**判据**是 **rc 与「发现 0 处」**，不是文件计数。
> `prose_matrix_check` 的 313 处差异是**该门禁自己的口径**（PM002/PM004 = 已登记的
> 散文↔矩阵差异，默认档不判红）⇒ **不是本派工件引入的**，也不是本工具引入的。

---

## 8. 未决问题与反向风险（逐条）

1. **未接入 ctest / 未登记队列**：`tools/cov_anchor.py` 尚未注册为 ctest 目标，也未在
   `docs/BACKLOG/queue.json` 登记 ⇒ **CI 不会自动跑它**。**写面归属**：`tests/**` 与
   `queue.json` 不在本派工件的写面内 ⇒ 需**负责人**在集成批接线。
   **反向风险**：工具存在但不跑 ⇒ **又一道「装饰」**（与本任务要解决的问题同类）。
2. **正本 §1.4 的「484 行 / 404 名」与本工具扫描面**不是同一口径（前者 = 全树零参
   `void Case*()` 定义行、时点 commit `181bc97`；后者 = `tests/**/*.cpp`、时点本轮）。
   ⇒ **不构成矛盾**，但读者易误比。**建议**（负责人裁定）：正本若要更新该数字，请注明
   口径与时点。
3. **命中判据只做词边界，不做语法级判定**：`提及形`（仅出现在注释/字符串里）也计命中。
   ⇒ 现读数 0 命中，**该风险当前不影响结论**；但锚列重指后，可能出现「只被注释提到」的
   伪命中。**建议**：下一版加「调用/定义形」单独计数（现已在命中清单里标 `call`/`mention`
   形态，可直接分流）。
4. **表 B 范围依赖正本表头形态**：若正本改表头（不再整格写「断言锚」/首列不再写
   「编号」），工具会**判失明**（rc=1）⇒ 不会静默漏读，但会**假红**。**建议**：正本改表头
   时同步通知（工具的失明判据即是该预警器）。
5. **`--strict` 永不用于 CI**：锚列重指完成前，诊断档必然红 ⇒ 若有人把它接进 CI，会造成
   **持续假红** ⇒ 判红集合默认为空是刻意的，**不是**漏配。
6. **未做「锚 ↔ 能力」语义校验**：本工具只判**存在性**，不判「这个锚是否真的测了这条
   能力」⇒ 存在性达标 ≠ 覆盖达标（后者仍属 §1.3 判据①的人工部分）。

---

## 9. 交付物与写面核对

| 文件 | 动作 | 行数/规模 |
|---|---|---|
| `tools/cov_anchor.py` | **新建** | 300 行（≤ 300 行上限；经四轮压缩，**每轮都验证输出逐字不变**） |
| `docs/DEFECTS/evidence/cov_anchor_gate.md` | **新建** | 本件 |

**未触碰**（按派工单禁令）：`tools/xref_anchor.py`（**只读参考**）·
`docs/BACKLOG/queue.json` · `docs/DEFECTS/D-10-dense-rulings.md` · `include/XF/**` ·
`src/**` · `tests/**` · `txt/XF/**`（**18 篇一字未改**）·
`docs/DEFECTS/evidence/hdr_line_ref_audit.md` · `docs/DEFECTS/evidence/cov_anchor_remap.md`。
**未执行** `git add` / `commit` / `push`（提交由负责人统一做）。
**仓外临时产物**：`build/covanchor/`（计划 `00_plan.md` · 勘察 `explore.py`/`explore2.py` ·
真仓对照 `mk_control.py`/`check_control.py` · 输出快照 `*.txt`/`*.json`）——`build/` 已被
`.gitignore` 排除，**不入库**。
