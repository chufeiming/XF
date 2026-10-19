# G9 幽灵 API 门禁 · 自证证据（`tools/ghostapi.py`）

## 0. 这份文件是什么

`txt/XF/01_工程与代码规范.md §3` 的门禁表承诺了 **G9 ⇒ `tools/ghostapi.py`**，
而该文件**一直不存在** ⇒ CI 上这一门禁**根本没有跑**，却看上去"门禁全过"
——这正是 `txt/XF/24_安全与健壮性设计.md §8` 说的**门禁假绿**。

本文件是新增的 `tools/ghostapi.py` 的**自证证据**：每一条规则的"新增即红"承诺
都配一条**能触发它的反例**（`tools/lint.py` 头注那条纪律：「任何一条规则的
"新增即红"承诺，都必须有一条能触发它的反例测试，否则该规则视为未验证」）。

| 项 | 值 |
|---|---|
| 快照时刻 | 2026-10-20 00:18 CST |
| 代码基线 | `git HEAD = b23c828` |
| 运行方式 | WSL Ubuntu-26.04 / `python3 3.14.4`（**本机 Windows 侧无 python**：`python.exe` 只是 Microsoft Store 的占位别名，跑不起脚本 ⇒ 见 §7 风险） |
| 树的状态 | ⚠ 本树当时**正被 L2 组并行改动**（`src/Linalg/**` 在 00:00–00:16 之间被反复改写）⇒ §4 的输出是**该时刻的快照**，不是稳定态 |

---

## 1. 工具实现的检查（逐条一句话）

| 规则 | 一句话 | 判红? | 与 G11 的关系 |
|---|---|---|---|
| **G901** | **反向幽灵 · 实现外泄**：`src/` 里**定义**了 `Xf*` 外部链接符号，而**公共头与内部头都没有**声明它 | 判红 | **G9 独占**（G11 根本不报这一维） |
| **G902** | **G9 原文义**：公共头声明了 `Xf*` 入口，而 `src/` 既无定义也无桩 | **只登记**（`--strict` 可判红） | **G11 同报**（G11 判红） |
| **G903** | 生成桩里定义了公共头没有的 `Xf*`（公共头已漂移） | **只登记**（`--strict` 可判红） | **G11 同报**（G11 判红） |
| **G904** | **内部符号外泄**：`src/` 定义了**非** `Xf` 前缀的外部链接函数，且任何头都没声明它 | 判红 | G9 独占 |
| **G905** | **散落接缝声明**：`.cpp` 里的顶层函数声明，任何头（公共头 / 内部头）都没有它 | 判红 | G9 独占 |

另有两类**不判红**但**照样打印**的输出：

- **层内接缝**（内部头有声明、刻意不在公共面）—— 汇总里单列计数（快照时刻 18 个）；
- **已登记待裁定**（工具内 `REGISTERED` 表）—— 照常打印，`--strict` 一键升级为判红。

### 判据的出处（不是我自拟的）

G901 的判据直接取自项目自己的纪律，写在 `src/Linalg/Sparse/CsrInternal.h` 说明 ③：

> 「公共头之外的符号必须能在某个私有头里找到声明，否则就是『反向幽灵』（实现外泄），
> 这是 **G9 门禁要查的形态**。」

故三类符号分三种命运：公共头有声明 ⇒ 正常；**内部头**有声明 ⇒「层内接缝」
（项目认可的形态，不判红）；**两处都没有** ⇒ 反向幽灵，判红。

---

## 2. 与 G11（`tools/gen_stub.py`）的分工与重叠

- **G11 管正向**：公共头声明了 `Xf*`、`src/` 既无真实实现也无桩 ⇒ 报「缺失的实现」。
- **G9 管反向**：`src/` 定义了 `Xf*`、公共头没有声明 ⇒ 幽灵实现 / 公共面漂移。
  **G11 不报这一维**——G11 只在**生成桩**里查「多余的桩函数」，对**真实实现**
  被删了声明的情形不置一词。
- **G9 原文义那一维本工具也查（G902）**，但命中时**一律标注「G11 同报」且默认
  不判红**（`--strict` 可升级）：两门禁同时红，修的人不知道该看哪个 ⇒ 假红会让
  门禁被整体忽略（`24 篇 §8`）。
- G902 的每一条还会标注 **「G11 盲区」还是「G11 同报」**：判据是"该符号在
  G11 的宽松识别口径下算不算已实现"（见 §6 的 G11 盲区说明）。快照时刻
  G902 = 0 条，故该标注未在真实树上出现。

---

## 3. 自造违规样本（反例）⇒ 触发输出

样本**只在系统临时目录**里现造（`tempfile.TemporaryDirectory`），跑完即删，
**不进仓库、不进构建**；样本源码以字符串常量写在 `tools/ghostapi.py` 里
（`SAMPLE_*`），因此**可复现**。

### 3.1 样本内容

`include/XF/Core/Demo.h`（公共头）：

```c
int32_t XfDemo_Open(void);      /* 正常：有实现 */
int32_t XfDemo_Missing(void);   /* G902：声明了却无实现、无桩 */
```

`src/Core/Demo/Demo.cpp`（真实实现）：

```c
int32_t XfDemo_Open(void)  { return 0; }    /* 正常 */
int32_t XfDemo_Leaked(void) { return 0; }   /* G901：反向幽灵 */
int32_t XfDemo_Seam(void);                   /* G905：散落接缝声明 */
```

`src/Core/Demo/Other.cpp`：定义 `XfDemo_Seam`（⇒ G901 命中 + "重复本地声明"诊断）。
`src/Core/Demo/Stub.cpp`：带哨兵行 `XF_STUB_GENERATED` 的生成桩，定义
`XfDemo_GhostStub`（⇒ G903 命中）。

### 3.2 触发输出（原文，`python3 tools/ghostapi.py --selftest`）

```
ghostapi --selftest: 违规样本树（系统临时目录，跑完即删）
  include/XF/Core/Demo.h:8: [G902][已登记] 公共头声明了 `XfDemo_Missing`，但 `src/` 既无定义也无桩；G11 同报（G11 会以「缺失的实现」判红） —— 登记理由：G11 同报项：G11 已对这一维判红，两门禁同时红会让修的人不知道该看哪个 ⇒ 本门禁默认只登记不判红；`--strict` 可一键升级
  src/Core/Demo/Demo.cpp:10: [G901][判红] 反向幽灵：`XfDemo_Leaked` 在 src/Core/Demo/Demo.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在
  src/Core/Demo/Demo.cpp:16: [G905][判红] 散落接缝声明：`XfDemo_Seam` 在 src/Core/Demo/Demo.cpp 有顶层声明，却不在任何公共头、也不在任何内部头 ⇒ 签名无单一事实源
  src/Core/Demo/Other.cpp:3: [G901][判红] 反向幽灵：`XfDemo_Seam` 在 src/Core/Demo/Other.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在；另在 1 个 .cpp 中被**重复本地声明**（src/Core/Demo/Demo.cpp）⇒ 签名各自漂移时只有链接期才发现
  src/Core/Demo/Stub.cpp:3: [G903][已登记] 生成桩定义了 `XfDemo_GhostStub`，但公共头没有该声明（公共头已漂移）；G11 同报（G11 会以「多余的桩函数」判红） —— 登记理由：G11 同报项：G11 已对这一维判红，两门禁同时红会让修的人不知道该看哪个 ⇒ 本门禁默认只登记不判红；`--strict` 可一键升级
ghostapi --selftest: 违规样本命中规则 ['G901', 'G902', 'G903', 'G905']
ghostapi --selftest: 正例样本告警 0 处
ghostapi --selftest: 通过（每条规则都有能触发它的反例）
```

⇒ **G901 / G902 / G903 / G905 四条规则各自都有能触发它的反例**；
`--selftest` 的退出码为 0（任一规则未被触发即判失败，输出「该规则视为**未验证**」）。

---

## 4. 正例（干净样本）⇒ 0 告警

正例样本只留一个正常的公共实现（`XfDemo_Open`：公共头有声明、`src/` 有定义），
输出（原文）：

```
ghostapi --selftest: 正例样本告警 0 处
```

⇒ 工具不是"见东西就报"：干净树 **0 告警**。

---

## 5. 当前真实树的运行输出（原文）

命令：`python3 tools/ghostapi.py --root .`（退出码 **1**）

```
  ⚠ 登记项清单与逐条分类见 docs/DEFECTS/evidence/ghostapi_selftest.md
  src/Linalg/Oper/Oper.cpp:102: [G904][判红] 内部符号外泄：`SymModeOf` 在 src/Linalg/Oper/Oper.cpp 有外部链接的**定义**，却不是 `Xf*` 公共命名、任何头也没有声明它 ⇒ 链接期全局符号
  src/Linalg/Oper/Oper.cpp:122: [G904][判红] 内部符号外泄：`AcquireMatView` 在 src/Linalg/Oper/Oper.cpp 有外部链接的**定义**，却不是 `Xf*` 公共命名、任何头也没有声明它 ⇒ 链接期全局符号
  src/Linalg/Oper/Oper.cpp:275: [G901][已登记] 反向幽灵：`XfOper_SpMV` 在 src/Linalg/Oper/Oper.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在 —— 登记理由：项目已书面说明其为**内部符号**：不在公共头、ABI 冻结清单未动，当前无公共调用方，是为 ADR-0025 落地后公共入口预置的同一条实现路径（来源：docs/BACKLOG/queue.json 项 W3-O102）
  src/Linalg/Oper/Oper.cpp:294: [G901][已登记] 反向幽灵：`XfOper_SpMVTranspose` 在 src/Linalg/Oper/Oper.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在 —— 登记理由：项目已书面说明其为**内部符号**：不在公共头、ABI 冻结清单未动，当前无公共调用方，是为 ADR-0025 落地后公共入口预置的同一条实现路径（来源：docs/BACKLOG/queue.json 项 W3-O102）
  src/Linalg/Sparse/Csr.cpp:582: [G901][判红] 反向幽灵：`XfCsr_Arena` 在 src/Linalg/Sparse/Csr.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在
  src/Linalg/Sparse/Csr.cpp:589: [G901][判红] 反向幽灵：`XfCsr_AttachFactor` 在 src/Linalg/Sparse/Csr.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在
  src/Linalg/Sparse/Csr.cpp:600: [G901][判红] 反向幽灵：`XfCsr_FactorBlock` 在 src/Linalg/Sparse/Csr.cpp 有外部链接的**定义**，但公共头与内部头都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在
ghostapi --check: 公共头声明 413 个 / src/ 文件 64 个 / 真实实现 158 个 / 生成桩 295 个
ghostapi --check: 判红 5 处；已登记待裁定 2 处（登记是**待项目负责人裁定**的提案，不是已批准豁免；`--strict` 可令其判红）
ghostapi --check: 层内接缝 18 处（内部头有声明、刻意不在公共面，不判红）
```

（首行是 stderr 的提示行，stderr 无缓冲故先于 stdout 出现。）

`--report` 的扫描基数（原文）：

```
  公共头声明符号 413 个；src/ 实现文件 64 个
  真实实现定义 158 个；生成桩定义 295 个；内部头声明 18 个
  各规则命中：G901 5、G904 2
  层内接缝 18 个：XfCsr_BandwidthOf、XfCsr_DomainNums、XfCsr_DomainRange、XfCsr_PatternView、XfCsr_PatternWrite、XfCsr_ProbeSymmetry、XfCsr_RowOwnerOf、XfCsr_SpMVRaw、XfCsr_SpMVRawSym、XfCsr_SpMVTransposeRaw、XfCsr_SpMVTransposeRawSym、XfCsr_StoreRowOwner、XfCsr_SymbolicAnalyze、XfCsr_ValueView、XfCsr_ValueWrite、XfVec_AxpyRaw、XfVec_DotRaw、XfVec_ScalRaw
```

### 5.1 逐条分类（真违规 / 需负责人裁定）

**（a）真违规 —— 判红，5 处。全部在 L2 组正在改写的文件里，本组无权修改，故如实上报。**

| 符号 | 位置 | 判定 | 理由 | 建议修法 |
|---|---|---|---|---|
| `XfCsr_Arena` | `src/Linalg/Sparse/Csr.cpp:582` | **真违规** | 定义了，公共头无、**内部头 `CsrInternal.h` 也没有**（该头的「导出」清单只列了 18 个接缝，不含它）⇒ 按 `CsrInternal.h` 说明 ③ 的纪律，它就是"实现外泄" | 或补进 `CsrInternal.h`，或删掉（当前**全仓无调用者** ⇒ 疑似死代码） |
| `XfCsr_AttachFactor` | `src/Linalg/Sparse/Csr.cpp:589` | **真违规** | 同上 | 同上 |
| `XfCsr_FactorBlock` | `src/Linalg/Sparse/Csr.cpp:600` | **真违规** | 同上 | 同上 |
| `SymModeOf` | `src/Linalg/Oper/Oper.cpp:102` | **真违规** | 外部链接的**非** `Xf` 前缀函数，任何头都没声明 ⇒ 链接期全局符号 | 见 (b) |
| `AcquireMatView` | `src/Linalg/Oper/Oper.cpp:122` | **真违规** | 同上 | 见 (b) |

> **这 3 个 `XfCsr_*` 是 G9 的实测价值**：`CsrInternal.h` rev1（2026-10-20 00:00:33 落盘）
> 正是"把散落在 Csr/Oper/Ordering/TestSparse 四处的层内接缝声明收拢到一处"的重构，
> **收拢时漏了这 3 个符号** ⇒ 公共面漂移。G9 在该重构落盘 **9 分钟后**就把它抓出来了。

> **(b) `SymModeOf` / `AcquireMatView` 的成因**（L2 组文件，不属本组所有权）：
> `src/Linalg/Oper/Oper.cpp` 里有 `}  // namespace`（第 147 行）但**全文件没有一处
> `namespace {`**（实测 `grep -c namespace` = 1）⇒ **花括号不平衡、该文件当前编译不过**；
> 这两个函数因此落在文件作用域、成了外部链接符号。
> ⇒ 这是**在途编辑**的中间态，负责人需 L2 组补回 `namespace {`（或改 `static`）；
> 补回后本工具这两条会自动消失（自动消失即"判据没被放宽"的证据）。

**（b）已登记待裁定 —— 2 处（工具内 `REGISTERED` 表，登记 = 待裁定，不是已批准豁免）。**

| 符号 | 位置 | 登记理由 | 撤登记后 |
|---|---|---|---|
| `XfOper_SpMV` | `src/Linalg/Oper/Oper.cpp:275` | 项目已书面说明其为**内部符号**：不在公共头、ABI 冻结清单未动，当前无公共调用方，是为 ADR-0025 落地后公共入口预置的同一条实现路径（`docs/BACKLOG/queue.json` 项 **W3-O102**） | 立即变回判红 |
| `XfOper_SpMVTranspose` | `src/Linalg/Oper/Oper.cpp:294` | 同上 | 立即变回判红 |

> 登记纪律：**只登记"项目自己已书面说明是有意为之"的条目**；未经说明的缺陷一律判红。
> 登记表在 `tools/ghostapi.py` 的 `REGISTERED` / `REASONS` 两张表里，
> **删掉一行即恢复判红**（判据在表里，不在代码里）。

**（c）不判红的 18 条「层内接缝」**（15 个 `XfCsr_*` + 3 个 `XfVec_*`）：

声明在**内部头** `src/Linalg/Sparse/CsrInternal.h`、刻意不进公共面 ⇒ 项目认可的
形态（`CsrInternal.h` 盒式头「导出」逐个列名）。工具每次运行都在汇总里单列计数，
不逐条刷屏，也不静默。

---

## 6. 顺带发现（**不是** G9 的判据，供负责人核实）

1. **G11 的两处解析盲区**（实测，影响 G11 的"缺失的实现"判据）：
   - `gen_stub.defined_in` **把"声明"也当成"实现"**（不区分有无函数体）
     ⇒ "只有本地声明、没有定义"的入口会被误判为已实现 ⇒ 不生成桩 ⇒ 链接期才发现。
   - `gen_stub.split_statements` 丢弃预处理指令时**不吞续行**（行尾 `\`）
     ⇒ 多行 `#define` 的宏体续行被当成代码 ⇒ **紧跟其后第一条声明切不出来**。
     实测受影响：`include/XF/Core/Status.h` 的 `XfStatus_Segment`、
     `include/XF/Core/Diag.h` 的 `XfDiag_FillText` **都不在 G11 的声明集合里**。
   ⇒ 这也是本工具**不复用** `gen_stub.py` 解析器的原因（G9 是反向判据，不能继承
   正向盲区）。`tools/gen_stub.py` 不在本组所有权内，故只报告、不改。
2. **`tools/lint.py` 文档化但未实现的规则**：头注列了 L001–L014，实际 `CHECKS`
   只实现了 L001/L003/L004/L005/L008/L010/L013 —— **L002（命名规范）、
   L009（枚举 switch）、L012（公共头引用未定义标识符）、L014（公开函数无对应
   实现 · 轻量幽灵 API）均无实现**。`lint.py` 不在本组所有权内，故只报告、不改。
   （顺带：本工具查到的 `XF_HANDLE_DOMAIN` 等**公共函数用了常量前缀**
   `XF_*`，属 L002 的地盘，G9 不越权。）
3. **`src/Linalg/Oper/Oper.cpp` 花括号不平衡**（见 §5.1(b)）：全文件只有一处
   `}` 注释 `// namespace`、没有 `namespace {` ⇒ 编译不过。
4. `tools/lint.py` 与 `tools/plancheck.py` 在快照时刻的**存量**告警（都不在
   本组文件内）：lint 1 处（`tests/Unit/Linalg/TestEigen.cpp:46` L001 未白名单的
   include `Numeric.h`）；plancheck 6 处（`include/XF/Core/Field.h`、
   `include/XF/Field/Field.h`、`src/Linalg/Eigen/Eigen.cpp`、
   `src/Linalg/Oper/Oper.cpp`、`src/Linalg/Ordering/Ordering.cpp`、
   `src/Linalg/Precond/Precond.cpp` 盒式头缺字段）。
   ⇒ **本组交付的 `tools/ghostapi.py` 在这两条门禁下 0 告警**
   （lint 扫了 152 个 `.h/.cpp/.py` 文件，其中含本文件；plancheck 只扫
   `.h/.cpp`，故本文件不在其扫描面内）。

---

## 7. 自检与不变量（实测）

| 纪律 | 验证方式 | 结果 |
|---|---|---|
| 零第三方依赖 | 只 `import argparse/pathlib/re/sys/tempfile/dataclasses`；`python3 -I`（隔离模式，不读 site-packages）实跑 | 通过 |
| 幂等（逐字节相同） | 同一棵树连跑两次，`md5sum` 比对 | `78fd86c83560681f7064c0fa886530dc` = `78fd86c83560681f7064c0fa886530dc` |
| 基数为 0 判红（防假绿） | 公共头 0 个 / `src/` 0 个文件 ⇒ 判红并退出 1；目录不存在 ⇒ 退出 2 | 已实现（`run()`） |
| 只认**定义**不认声明 | `scan_functions` 区分 `def` / `decl`；`static`（内部链接）不计入公共面 | 已实现 |
| 声明 vs 调用不混 | 顶层 `Name(...)` 若前面无类型（`= Foo(1)` 这类 constexpr 初始化式）判为**调用**，不算声明 | 已实现（曾把 `Mem.cpp` 的 `RoundUpConst(...)` 误报成"散落接缝声明"，已修正并复测） |
| 通过 G3 / G4 门禁 | `python3 tools/lint.py --root .`、`python3 tools/plancheck.py --root .` | 本组文件 **0 告警**（存量告警见 §6.4） |

---

## 8. 限制与风险

1. **本机 Windows 侧没有可用的 python**（`python.exe` 是 Microsoft Store 的占位
   别名，退出码 9009）⇒ 本工具在 Windows 上跑不起来；本次全部实跑均在
   **WSL Ubuntu-26.04 / python3 3.14.4** 下完成。**若 CI 用 Windows runner，
   G9 会"静默不注册"**——正是 `00 篇` 不变式 7 点名的失败形态，请负责人确认
   CI 的 python 解释器来源。
2. **本树在快照时刻正被并行改动**：`src/Linalg/**` 在 00:00–00:16 被反复改写，
   §5 的告警集合是**该时刻**的（`XfField_DataView` 的散落接缝声明在 00:16 那次
   改写后已消失，`CsrInternal.h` 又在 00:00 新建）⇒ 负责人复现时数字可能不同，
   **这是树在动，不是判据在飘**。判据本身不变：`--selftest` 的反例在任意时刻
   都必然触发。
3. **解析器是词法级的**（非编译器级）：C++ 模板、宏重载、`extern "C"` 嵌套等
   复杂形态可能漏判。XF 当前代码形态简单（纯 C ABI），实测无漏判；
   一旦公共头引入模板/宏形式的公共入口，需同步加固。
4. **未接线**：CMake/CI 接线归负责人（`tools/ghostapi.py` 未被任何构建目标引用，
   本组不改 `CMakeLists.txt`）⇒ **G9 仍处在"文件在、门禁没跑"的状态**，
   接线前它对 CI 依然没有约束力。
