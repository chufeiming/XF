# 网格核心批证据件（`S2-MESH-CORE-IMPL` / `S2-MESH-CORE-TEST`）

> **归属**：`docs/DEFECTS/D-10-dense-rulings.md` **裁定 228**（负责人 2026-10-23 验收）。
> **性质**：本件是**负责人独立复核**的读数快照 + **G11 盲区**的根因证据。
> **纪律**：所有数字均为**实测**；凡未实测的项**逐条标「未实测」**（`docs/DEFECTS/README.md` 经验 3/4/5）。
> **复算命令**：本件 §4 末给出；§2/§3 的复算须用**逐名集合运算**，**禁止用计数相减**。

---

## 1. 本批范围与实测读数

### 1.1 落地内容

| 项 | 内容 |
|---|---|
| 实现（新建） | `src/Mesh/Mesh/MeshCore.cpp` · `src/Mesh/Mesh/MeshQuery.cpp` · `src/Mesh/Mesh/MeshDof.cpp` · `src/Mesh/Mesh/MeshInternal.h` |
| 桩（生成器重生成） | `src/Mesh/Mesh/Stub.cpp` —— 8 个待桩入口 → **1** 个（`XfMesh_AskFaceAdjacency`） |
| 测试（新建） | `tests/Unit/Mesh/TestMesh.cpp` |
| 测试（修订） | `tests/Unit/TestCore.cpp` —— `CaseStubContract` 修订 rev4（裁定 228 ①） |
| CMake（负责人接线） | `src/CMakeLists.txt`（`xf_mesh` 加 3 个 `.cpp`）· `tests/CMakeLists.txt`（`xf_tests_mesh` / `unit_mesh`） |
| 正本 | `txt/XF/05_网格与离散化设计.md`（+G-05-12）· `txt/XF/18_功能覆盖矩阵.md`（§1.4 / §16.1 / §19 刷新） |

### 1.2 实测读数（独占构建目录 `build/w-meshinteg`）

| 读数 | 值 |
|---|---|
| 桩重生成 | rc=0（`写入 1 个、删除 0 个、覆盖冲突 0 个`） |
| `gen_stub --check` | rc=0 |
| 构建 | rc=0 · **告警 0** · **错误 0** |
| 符号唯一性（`nm`） | 7 个入口定义数**各 = 1** ⇒ 零重复符号 |
| `unit_mesh` | **asserts=135 / failed=0** · pending-items=4 |
| `unit_core` | **asserts=266 / failed=0**（修订前 261 / **failed=1**） |
| 全量 `ctest` | **85 / 85 通过**（564.46 s） |
| `lint` / `plancheck` | rc=0（各 0 处） |
| `abi --check` | rc=0（版本 0.2.0 · **2688 行 / 2213 条**） |
| `dispatch --check` | 通过（队列 291 项） |

---

## 2. ★ G11 盲区：根因与逐名证据（裁定 228 ④）

### 2.1 现象

`tools/gen_stub.py --check` 自报「公共头 68 个 / **入口 443** 个」；
`tools/unimplscan.py --root .` 自报「公共头入口 **449** 个」。
**两者口径不同源 ⇒ 禁止相减 ⇒ 必须落到名字级别逐条核实。**

### 2.2 根因（实测定位，非推测）

`tools/gen_stub.py` 的 `split_statements()` **只在深度 0 的 `;` 处断句**。
公共头里**没有 `;` 的多行预处理指令**（`#define` 宏体）会把**其后的真实声明粘进同一条语句**；
该语句随后被 `parse_decls()` 的某条守卫分支**整条丢弃** ⇒ **公共入口从 G11 的视野里消失**。

### 2.3 逐名证据（被丢弃的 3 个入口）

复算：`split_statements()` 的输出里搜名字 ⇒ 再逐条复刻 `parse_decls()` 的守卫链，看命中哪一条。

| 入口 | 声明处 | 被谁粘连 | 命中的守卫分支 |
|---|---|---|---|
| `XfDiag_FillText` | `include/XF/Core/Diag.h:95` | `Diag.h:76` 起的 `#define XF_DIAG_REPORT(...)` | 「头尾无名字」 |
| `XfDiag_AssertFail` | `include/XF/Core/Diag.h:205` | `Diag.h:197` 起的 `#define XF_STRINGIFY_` | 「名字 `while` 不匹配 `FUNC_NAME_RE`」 |
| `XfStatus_Segment` | `include/XF/Core/Status.h:273` | `Status.h:68` 起的 `#define XF_MAKE_STATUS(...)` | 「含 `=`」 |

**实测判定链的复刻输出**（负责人探针，落 `%TEMP%`，不进仓）：

```
--- line 76  命中 ['XfDiag_FillText']
    stmt = '(XfDiag_FillText((rec)->text, sizeof((rec)->text), __VA_ARGS__)) int32_t XfDiag_FillText(char* buf, int32_t cap, const char* fmt, ...)'
    ⇒ 丢弃于：头尾无名字
--- line 197  命中 ['XfDiag_AssertFail']
    stmt = 'while (0) #define XF_STRINGIFY_(x) #x #define XF_STRINGIFY(x) XF_STRINGIFY_(x) void XfDiag_AssertFail(const char* file, int32_t line, const char* expr, XfStatus code)'
    ⇒ 丢弃于：名字 while 不匹配 FUNC_NAME_RE
--- line 68  命中 ['XfStatus_Segment']
    stmt = '((static_cast<int32_t>(seg) << 16) | static_cast<int32_t>(no)) #define XF_OK (static_cast<XfStatus>(0)) #define XF_BAD_PARAM XF_MAKE_STATUS(XF_SEG_CORE, 1) ...'
    ⇒ 丢弃于：含 '='  （位置 [3828, 3829]）
```

### 2.4 第二个盲区：伞头

`include/XF/XF.h` **不在 `LAYERS` 层号表内**（`tools/gen_stub.py:65`，表内只有
Core/Math/Linalg/Mesh/Field/Elem/Material/Form/Solver/Post/Comp/Runtime/IO）
⇒ `collect_headers()` **整份跳过**它（stderr 打印「跳过 XF.h（层目录不在层号表内）」）
⇒ 它的 3 个公共入口对 G11 同样不可见：

- `XfVersion_Ask`（`XF.h:69`）
- `XfAbi_Version`（`XF.h:76`）
- `XfBuild_Ask`（`XF.h:86`）

### 2.5 危害（为什么这是「静默缺口」）

1. G11 的「缺失的实现」判据用 `declared = {d.name for h in headers for d in h.decls}`
   ⇒ **gaps 与伞头都不在 `declared` 里** ⇒ 这 6 个入口若丢失实现，G11 **不会判红**。
2. ★ **潜伏的链接期风险（更重）**：`defined_in()` / `real_implementations()` /
   `generated_definitions()` **共用 `split_statements`** ⇒ 同一缺陷作用在 `.cpp` 上时，
   **真实实现会被漏认** ⇒ 生成器会给**已实现**的入口再出一份桩 ⇒
   **链接期 multiple definition**（`tools/gen_stub.py` 头部记述的正是这类事故）。
3. **当前无现存故障**：这 6 个入口的实现**都在**（`src/Core/Service/{Diag,Status,Version}.cpp`）
   ⇒ ⇒ 本条属**潜伏**风险，不是现存缺陷。

### 2.6 处置

队列项 **`GATE-GENSTUB-PPD-BOUNDARY`**（已派工，隔离副本）。
验收判据（**集合相等，不许相减**）：修正后两工具的公共入口**名字集合逐个相等** = **449**，
且「桩」仍 = **238**、「真实实现」仍 = **249** ⇒ ⇒ **211 + 238 = 449**
⇒ 工具输出**首次自洽**。

---

## 3. ★ 四口径对齐（449）（裁定 228 ⑦）

| 口径 | 计数 | 口径说明 | 与 449 的关系 |
|---|---|---|---|
| ABI `FN` 条目 | **450** | `docs/ABI/XF_0.2.0-abi.txt` 里以 `FN ` 开头的行 | **含 1 条函数指针 typedef**（`Fn typedef XfStatus (*XfCoupledBlockFn)(…)`）⇒ **不是「入口」** ⇒ **普通函数声明 = 449** |
| `unimplscan` 公共头入口 | **449** | `ENTRY_RE` 扫 `include/XF/**` 的互异名 | = **449** ✓ |
| `gen_stub` 公共头入口（**当前**） | **443** | `sum(len(h.decls))` · 跨头无重复 | **差 6** = 3 个粘连丢失 + 3 个伞头（**逐名核实所得**，非计数相减） |
| `gen_stub` 公共头入口（**修正后目标**） | **449** | 见 §2.6 | = **449** ✓ |

**「450 vs 449」的正解**：**不是矛盾** ⇒ ABI 的 450 条里那 1 条是**函数指针 typedef**
⇒ ⇒ 任何地方引用「公共入口数」时，**必须写明用的是哪一个口径**
⇒ ⇒ 本仓既有的「公共入口 450 个（ABI `FN` 条目）」表述**口径含糊** ⇒ 已订正（18 篇 §1.4）。

---

## 4. 规模数字（刷新 18 篇 §1.4 用）

**同一口径、三个提交态各测一次**（`.cpp` 统计范围 = `src/` 递归全部 `.cpp`，含生成桩；
**不含** `tests/`、`bench/`、`include/`）：

| 提交态 | `.cpp` 总数 | 生成桩 | 真实实现 | 全部行数 | 桩行数 | 真实实现行数 |
|---|---|---|---|---|---|---|
| `a66900f` | 78 | 36 | 42 | 35 005 | 2 954 | 32 051 |
| `181bc97`（本批前） | 78 | 36 | 42 | 35 130 | 2 954 | 32 176 |
| **本批提交态** | **81** | **36** | **45** | **35 596** | **2 910** | **32 686** |

⇒ ⇒ **18 篇 §1.4 的旧值「78 个 `.cpp`（37 个生成桩 + 41 个真实实现文件 · 25 261 行）」三个数全错**
（拆分口径错、行数来自更早的提交）⇒ ⇒ 已按实测改写。

**复算命令**（数字以实测为准；每项都用**同一条**命令，别改口径）：

```bash
# .cpp 总数 = 81
python3 -c "import pathlib;print(len(list(pathlib.Path('src').rglob('*.cpp'))))"
# 生成桩数 = 36
python3 -c "import pathlib;print(sum('XF_STUB_GENERATED' in f.read_text(encoding='utf-8',errors='replace') for f in pathlib.Path('src').rglob('*.cpp')))"
# 真实实现数 = 81 − 36 = 45 ; 行数 = 全部 .cpp 行数之和 = 35 596
# 公共头普通函数入口 = 449
python3 tools/unimplscan.py --root .
```

---

## 5. ★ 版本三元组两处不一致（裁定 228 ⑧）

| 位置 | 读数 | 推出的版本 |
|---|---|---|
| `CMakeLists.txt:40-42` | `set(XF_VERSION_MAJOR 0)` / `set(XF_VERSION_MINOR 1)` / `set(XF_VERSION_PATCH 0)` | **0.1.0** |
| `include/XF/XF.h:39/51/53` | `#define XF_VERSION_MAJOR 0` / `#define XF_VERSION_MINOR 2` / `#define XF_VERSION_PATCH 0` | **0.2.0** |
| `docs/ABI/` 基线文件名 | `XF_0.2.0-abi.txt`（及 `-abi-ptr` / `-handle-outdepth` / `-typedef-prose`） | **0.2.0** |

**实测消费面**（全仓 `git grep`，排除 `build/`）：`PROJECT_VERSION` **仅**被
`CMakeLists.txt:180` 的 `message(STATUS "XF ${PROJECT_VERSION} 构型=…")` 消费
⇒ ⇒ **构型横幅会打印「XF 0.1.0」**，与头宏（0.2.0）和 ABI 基线名（0.2.0）**不一致**。

**为什么没有门禁发现**：`tests/Unit/TestCore.cpp:362-365` 只断言
「**运行时返回值** == **头宏**」⇒ ⇒ **不覆盖 CMake 的 `project(VERSION)`** ⇒ 缺口在**门禁**侧。

**危害定级**：**显示层**（运行时行为用头宏，不受影响）⇒ 但
① 横幅与 ABI 基线名不一致 ⇒ 人工对账易误判；
② 「版本三元组三处一致」这条**要求**（22 篇 / 梁单元合批判据 ⑨）当前**不成立**。

**处置**：队列项 **`DOC-VERSION-TRIPLE-DIVERGE`**；**随 W2 公共面窗口（梁单元 minor 2→3）一并消零**
（届时两处同时 = 3）⇒ 并**补一条版本对账门禁**（覆盖 CMake ↔ 头宏）。

---

## 6. 局限与未实测项（诚实登记）

1. **本批未做消毒器验证**（asan / ubsan / tsan 仅 Linux 可用；本机为共享 WSL2）⇒ **未实测**。
2. **`XfMesh_Create` 的四项校验（长度不符 / 索引越界 / 退化单元 / 非流形）本批不可判定**
   ⇒ 原因：冻结签名**无单元族参数、也无数组长度参数** ⇒ 族不可推断、连接表长度不可知
   ⇒ ⇒ 已登记 `txt/XF/05_网格与离散化设计.md` 的 **G-05-12**（**不静默**）。
3. **网格仍无面/边**（`Stats.faceNums` / `edgeNums` 恒 0）⇒ `18 篇 F1-10` 的判定标准**仍不可满足**
   ⇒ ⇒ 18 篇的**符号本批不升**（等 `S2-MESH-SEW` 批）。
4. **「重合节点」采「坐标逐位相同」读法**（连接表内节点号重复因缺族不可判定）⇒ 两种读法的差别
   随族参数到位而消解。
5. **`gen_stub` 的 6 个盲区入口**：**实现都在**，但**本批未改 `tools/gen_stub.py`**
   （避免与本批门禁读数形成**混合态**）⇒ 修复在队列项 `GATE-GENSTUB-PPD-BOUNDARY`。
6. **FLOPs 计数模型**（`docs/BENCH/flops-model.txt`）**21 项公式全部由源码循环推导、
   未插桩对账** ⇒ 该模型自述 `model.verification = derived-from-source` ⇒
   ⇒ **不得**据此宣称「FLOPs 与实际执行次数一致」。
