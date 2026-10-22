# G5 ABI 门禁的 `void*` 字段盲点 —— 影响面分析（只读调研 · 不代裁）

> **报出来源**：`docs/BACKLOG/queue.json` 的 `GATE-ABI-VOIDPTR` 条目（status=ready，owner=worker-abivoid）
> **盲点登记原文**：`docs/DEFECTS/D-10-dense-rulings.md` 裁定 175 段（"⚠ `tools/abi.py` 的 `void*` 字段盲点 —— 登记（工具缺陷，本轮不修）"）
> **本轮性质**：**纯分析**。`tools/**`、`docs/ABI/**`、`include/**`、`src/**`、`tests/**`、`txt/**`、
> `docs/BACKLOG/queue.json`、`docs/DEFECTS/D-10-dense-rulings.md` **一律零改动**；
> `FIELD_RE` 未改、快照未重基线、未 `git add` / `commit` / `push` / `stash`。
> **裁定权归负责人，本报告不代裁。**

---

## 0. 摘要（一页读完）

| 项 | 结论 |
|---|---|
| **盲点一句话机理** | `FIELD_RE` 的**类型候选表里没有 `void`**，且它的星号只接受「类型 + 空白 + `*`」形态 ⇒ **非 const 的 `void*` 字段整行不匹配** ⇒ 不进 ABI 快照。⚠ **重要修正**：`const void*` 反而**是被捕获的**（命中 `const \w+\*?` 候选）⇒ 盲点只覆盖**非 const** `void*`。 |
| **影响面** | 全仓公共头 **12 个** / 公共结构体 **12 个** / `void` 指针字段 **16 个**（其中**盲区 12 个**、已被 `FIELD_RE` 覆盖 **4 个**）。 |
| **量化** | 最小扩 `FIELD_RE`（把 `void` 加进类型表）⇒ 快照 **2541 → 2553 条（+12、删除 0）**；全指针覆盖 ⇒ **2541 → 2563 条（+22、删除 0）**。 |
| **更值得注意的发现** | 快照的 `FL` 行**只记字段名、不记类型、不记所属结构体** ⇒ **任何**字段的类型/宽度变更**本来就不被 G5 捕获**（实测 M6/M11 绿）。`void*` 盲点只是这个更大设计的一个**子集**。 |
| **建议（不代裁）** | 主线走 **方案 C**（`FIELD_RE` 不动，另立独立门禁/独立快照，只管「指针字段的存在性 + 顺序 + 指针类别」）；长期目标走 **方案 D**（结构体级布局指纹）；**方案 A** 可作为廉价并行补丁，但**必须**同时写明它不覆盖类型/宽度。 |

---

## 1. 盲点的精确机理

### 1.1 工具里的真实正则（`tools/abi.py`，逐字）

```python
# tools/abi.py:34-35
FIELD_RE = re.compile(r"^\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|float|char|"
                      r"size_t|Xf\w+|const \w+\*?)\s+\**(\w+)\s*(?:\[|;)", re.M)
```

实测打印出的 `FIELD_RE.pattern`（探针 `build/abi_voidptr_probe.py` 的真实输出，非转述）：

```
'^\\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|float|char|size_t|Xf\\w+|const \\w+\\*?)\\s+\\**(\\w+)\\s*(?:\\[|;)'
```

快照里字段行的生成方式（`tools/abi.py:68-69`）：`FL {m.group(1)}` ⇒ **只记字段名**。

### 1.2 为什么 `void*` 匹配不上（逐字符）

以真实行 `    void*       familyState; ///< …` 为例：

1. `^\s{4}` 吃掉 4 个空格 ✔
2. 接下来**类型候选组**必须在同一位置起匹配：
   - `int32_t|int64_t|uint32_t|uint64_t|double|float|char|size_t` —— 全都不是 `void*` 的前缀 ✘
   - `Xf\w+` —— 要求字面量 `Xf` 开头，`void*` 不以 `Xf` 开头 ✘
   - `const \w+\*?` —— 要求字面量 `const ` 开头，本行不是 ✘
   ⇒ **候选组整体失配** ⇒ 该行不产生匹配。
3. `re.M` 下 `^` 只锚在行首，而 `\s{4}` 是**恰好 4 个**空白 ⇒ 没有任何其它起始位置可试 ⇒ 该行对 G5 **完全不存在**。

⇒ **主因只有一个：类型候选表里没有 `void`。**

### 1.3 三条**互相独立**的机理（必须分开看，否则会误判修法）

| # | 机理 | 证据（探针实测） | 后果 |
|---|---|---|---|
| A | **类型表无 `void`** | `'    void*       familyState; …'` → `FIELD_RE=False` | 非 const `void*` 字段不入快照 |
| B | **星号必须在「类型 + 空白 + `*`」形态**（`\s+\**`） | `'    int32_t* p;'` → `FIELD_RE=False`（`int32_t` 在表里，但 `*` 紧贴类型 ⇒ `\s+` 无空白可吃） | **任何非 const 指针**（`int32_t*` / `XfArena*` / `double*` / `XfMatlStore*`）都不入快照 |
| C | **缩进必须恰好 4 个空白字符**（`\s{4}` 是定长，不是「≥4」） | 4 空格→`True`；5 空格→`False`；6 空格→`False`；1 制表→`False`；2 制表→`False`；4 空格+2 制表→`False` | 缩进退化（8 空格嵌套化 / 改用制表符）会让**已覆盖字段集体消失** ⇒ 表现为**判红**（假红），而非静默失明 |

⚠ 机理 B 说明：把 `void` 单独加进类型表（写成 `void`）**不足以**让 `void* p;` 入快照 —— 必须把星号一并放进类型组（如 `void\*?`），否则 `\s+` 仍然无空白可吃。实测见 §3.1 的 E1/E2 两种写法。

### 1.4 一条必须纠正的既有说法

> D-10 裁定 175 原文：「`abi.py` 的 `FIELD_RE` **不含 `void*`** ⇒ `XfSolverCtx.familyState` **不进 ABI 快照**（快照内只有 `FL fault` / `FL structSize`）」

这句对 `XfSolverCtx.familyState` **成立**；但「`FIELD_RE` 不含 `void*`」的**泛化表述不准确** —— `const void*` 命中候选 `const \w+\*?`，**是进快照的**。实测：全仓 16 个 `void` 指针字段里，**4 个 `const void*` 被捕获、12 个非 const `void*` 在盲区**。

### 1.5 快照的记录粒度（决定「修法能不能治本」的关键事实）

实测快照构成（**0.1.0 快照** · 2541 行；⚠ **该基线文件已不在仓内**，现行为 `docs/ABI/XF_0.2.0-abi.txt`）：

```
总行 2541 = 头注释 63 + FN 435 + EN 478 + FL 1178
含类型信息的 FL 行: 0
```

- `FL` 行形态只有 `FL <字段名>` ⇒ **不记类型** ⇒ 类型/宽度变更**任何字段都抓不到**。
- `FL` 行**不带结构体前缀** ⇒ **「字段 ↔ 结构体」的归属关系在快照中不存在**（实测：`XfSolverCtx` / `XfMemHost` / `XfEvalOut` 等在 `FL` 行里一次都没出现；它们只是在 `FN` 行的函数签名里作为参数类型出现）。
- 快照比较是**全文字符串相等**（`tools/abi.py:105` `if old == cur:`），诊断打印用的是**集合差** ⇒ 纯重排时「增删行都为空」但仍判红（实测 M8：诊断输出为空，退出码 1）。这是**门禁可诊断性**上的一个小缺陷，不是覆盖缺陷。

---

## 2. 影响面清单

### 2.1 全部 `void` 指针字段（12 头 / 12 结构体 / 16 字段）

> 行号 = 2026-10-20 当前工作树行号，**仅供定位；事实以符号名为准**（仓库纪律：引用公共头以符号名为主、行号为辅）。

| # | 所在头 | 结构体 | 字段 | 字段序号（/成员数） | `FL` 是否进快照 | `structSize` 尺寸防线 |
|---|---|---|---|---|---|---|
| 1 | `Comp/Registry.h` | `XfRegEntry` | `const void* handle` | 7 / 7 | **进**（`FL handle`） | 无 |
| 2 | `Core/Mem.h` | `XfMemHost` | `void* ctx` | 3 / 3 | **盲区** | 无 |
| 3 | `Elem/ElemKernel.h` | `XfElemVtable` | `void* ctx` | 7 / 20 | **盲区** | 第 1 位（首） |
| 4 | `Elem/Eval.h` | `XfEvalOut` | `const void* matCtx` | 8 / 17 | **进** | 第 1 位（首） |
| 5 | `Elem/Eval.h` | `XfEvalOut` | `const void* state` | 9 / 17 | **进** | 第 1 位（首） |
| 6 | `Elem/Eval.h` | `XfEvalOut` | `const void* field` | 10 / 17 | **进** | 第 1 位（首） |
| 7 | `Elem/Eval.h` | `XfEvalOut` | `void* gpOut` | 16 / 17 | **盲区** | 第 1 位（首） |
| 8 | `Elem/Eval.h` | `XfEvalOut` | `void* nodal` | 17 / 17 | **盲区** | 第 1 位（首） |
| 9 | `IO/Stream.h` | `XfStreamVtable` | `void* ctx` | 2 / 6 | **盲区** | 第 1 位（首） |
| 10 | `Linalg/Backend.h` | `XfBackendDesc` | `void* ctx` | 8 / 12 | **盲区** | 第 1 位（首） |
| 11 | `Linalg/Precond.h` | `XfPrecondVtable` | `void* ctx` | 5 / 10 | **盲区** | 第 1 位（首） |
| 12 | `Material/MaterialModel.h` | `XfMatlVtable` | `void* userData` | 14 / 14 | **盲区** | 第 1 位（首） |
| 13 | `Mesh/Symmetry.h` | `XfSymmVtable` | `void* ctx` | 2 / 7 | **盲区** | 第 1 位（首） |
| 14 | `Runtime/Domain.h` | `XfHaloCommVtable` | `void* ctx` | 5 / 8 | **盲区** | 第 1 位（首） |
| 15 | `Solver/Fluid.h` | `XfTurbulenceVtable` | `void* ctx` | 6 / 6 | **盲区** | 第 1 位（首） |
| 16 | `Solver/LayerCtx.h` | `XfSolverCtx` | `void* familyState` | 3 / 3 | **盲区** | 第 2 位（**非首**，裁定 175 ① 的显式例外） |

**计数**：含 `void` 指针字段的公共头 **12** 个 / 结构体 **12** 个 / 字段 **16** 个；
其中 **`FIELD_RE` 已捕获 4 个**（全是 `const void*`）、**盲区 12 个**（全是非 const `void*`）。

**尺寸防线分布**：9 个结构体带 `structSize` 且在首位（宿主可按 `sizeof` 校验）；1 个带 `structSize` 但在第 2 位（`XfSolverCtx`，故障槽占偏移 0 的显式例外）；**2 个完全没有**（`XfRegEntry`、`XfMemHost`）。

### 2.2 每个盲区字段被改动时，绕过的是哪一道门禁

XF 产出**静态库**（`CMakeLists.txt`：`add_library(${target} STATIC …)`，零第三方依赖）⇒ 真实风险形态是
**「宿主按旧公共头编译出的目标文件 + 链接新版内核静态库」**（增量构建 / 预编译宿主二进制分发 / 宿主未重编）。

| 改动类型 | G5 能否捕获 | 后果 |
|---|---|---|
| **增删**盲区 `void*` 字段 | ❌ **不捕获**（实测 M1 绿、M2 绿） | 结构体 `sizeof` 变 ⇒ 宿主用 `structSize` 校验时**能**当场发现（限于 9+1 个带 `structSize` 的结构体）；`XfRegEntry` / `XfMemHost` **无任何防线** ⇒ 旧宿主按旧布局读写新内核写入的结构体 ⇒ **内存布局错位**（读写越界 / 读到相邻字段）。 |
| **重排**盲区 `void*` 字段 | ❌ **不捕获**（M3 绿） | 偏移变而 `sizeof` **可能不变**（等宽字段互换）⇒ 连 `structSize` 都发现不了 ⇒ 静默错位。 |
| **改名**盲区 `void*` 字段 | ❌ **不捕获**（M13 绿） | 布局不变 ⇒ 风险低；但**公共契约改名未被门禁记录**⇒ 可审计性缺口。 |
| 把盲区 `void*` **换成已覆盖类型**（如 `int64_t`） | ✅ 捕获（M4 红、M12 红） | ⚠ **盲区只在字段保持 `void*` 期间存在** ⇒ 一次「顺手改类型」的提交会被当成**新增字段**判红（诊断显示 `+ 新增：FL familyState`）⇒ 属**正确但难解释**的判定。 |
| 改**已覆盖**字段的**类型**（`int32_t`→`int64_t`） | ❌ **不捕获**（M6 绿） | ⚠ **比 `void*` 盲点更宽**：快照只记字段名 ⇒ 标量字段的宽度变更**一律不可见** ⇒ 这是与 `void*` **同源**的更大盲区。 |
| 把 `const void*` 改成 `void*` | ✅ 捕获（M5 红） | 诊断显示 `- 删除：FL handle`（**措辞误导**：实际是类型变窄，不是字段删除）。 |
| 把 `const void*` 改成 `const char*` | ❌ **不捕获**（M11 绿） | 指针类别变了（宿主对它的解读变了）⇒ 仍不可见。 |

### 2.3 同机理（不是 `void*`，但一并失明）的 10 个指针字段

| 所在头 | 结构体 | 字段 | 序号 |
|---|---|---|---|
| `Elem/Eval.h` | `XfEvalOut` | `double* shape` / `double* grad` / `double* mat` / `double* thickOut` | 12 / 13 / 14 / 15 |
| `Material/MaterialModel.h` | `XfMatlStore` | `XfArena* arena` / `double* plane` | 1 / 3 |
| `Material/MaterialModel.h` | `XfMatlCtx` | `XfArena* arena` / `XfMatlStore* state` | 1 / 2 |
| `Mesh/Renumber.h` | `XfRenumberOpts` | `XfArena* arena` | 2 |
| `Mesh/Repair.h` | `XfRepairOpts` | `XfArena* arena` | 2 |

⇒ 全仓指针类成员的失明总数 = **12（非 const `void*`）+ 10（其它非 const 指针）= 22**，
与「1200 条成员声明行中 `FIELD_RE` 命中 1178 / 未命中 22」**完全对上**（探针实测）。

### 2.4 相邻盲点（同源，一并登记，不展开）

- **回调 typedef 的签名不在快照内**：公共头共有 **55** 个 `typedef … (*Xf…Fn)(…)` 回调类型；其中只有 16 个的**名字**因出现在 `FN` 行里而可见，**其参数表没有任何一条被冻结**（例：`XfAllocFn` 的 `void* ctx` 参数签名不冻结）。
- **函数签名里的 `void*` 是被冻结的**：`FN` 行保留整条签名文本，实测含 `void*` 的 `FN` 行共 **56** 条 ⇒ **盲点严格限于「结构体字段」，不涉及函数形参**。这是本盲点的一个**收窄事实**，应当如实记录。
- **枚举侧无覆盖缺口**：公共头 `typedef enum` 块共 **88** 个，匿名 enum **0** 个，`ENUM_RE` 实测**匹配 88 个** ⇒ 枚举侧没有同类盲点（`EN` 行的注释续行是**体例**问题，不是覆盖问题）。

---

## 3. 量化影响

### 3.1 快照条目数投影（方法可复现）

**方法**：`tools/abi.py` 的 `snapshot()` 生成逻辑**原样复刻**（只把 `FIELD_RE` 换成候选正则），在**不落盘、不覆盖基线**的前提下重算。
**可信度锚点**：用**未改动**的正则跑同一段逻辑，生成文本与 `docs/ABI/XF_0.1.0-abi.txt` **逐字相同**（实测 `True`）⇒ 投影逻辑与工具等价。

| 候选 | 做法 | 新快照行数 | Δ | 新增 / 消失 |
|---|---|---|---|---|
| 现状 | `FIELD_RE` 原样 | **2541** | — | — |
| **E1** | 类型表加 `void\*?`（星号并入类型组） | **2553** | **+12** | 新增 12 / 消失 0 |
| **E2** | 类型表加 `void\s*\*`（允许 `void` 与 `*` 间空白） | **2553** | **+12** | 新增 12 / 消失 0 |
| **E3** | 类型表换成通用标识符 `\w+`（覆盖**全部**非 const 指针） | **2563** | **+22** | 新增 22 / 消失 0（去重后 19 种不同行名） |

**读法**：
- E1/E2 是「只补 `void*`」的最小补丁 ⇒ 快照 **2541 → 2553**；
- E3 才是「指针字段全覆盖」⇒ 快照 **2541 → 2563**；
- **三者都是 0 删除** ⇒ 是一次**纯追加**的重基线（与 D-10 历史上「纯新增 N 条、0 删除」的重基线同款形态，见 `docs/BACKLOG/queue.json` 里 `L8-CTX-SOURCE` 的 `2536 → 2541` 记录）。

### 3.2 变异对照实测（15 组，真实输出摘要）

**方法**：`build/` 内做**镜像树**（`cp -r` 出去），在镜像里改公共头、跑镜像里的 `tools/abi.py --check`，**仓库本体零改动**。
脚本：`build/abi_voidptr_mutation.sh` + `build/abi_voidptr_mutate.py`；原始输出：`build/abi_voidptr_mutation.out`。

| 编号 | 变异 | 判定 | 门禁输出（真实） |
|---|---|---|---|
| M0 | 对照：零变异 | 🟢 GREEN | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M1 | `XfSolverCtx` **新增**一个 `void*` 字段 | 🟢 **GREEN** | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M2 | `XfSolverCtx` **删除** `void* familyState` | 🟢 **GREEN** | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M3 | `XfSolverCtx` **重排** `void* familyState` | 🟢 **GREEN** | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M4 | `void* familyState` → `int64_t` | 🔴 RED | `+ 新增：FL familyState` |
| M5 | `const void* handle` → `void*` | 🔴 RED | `- 删除：FL handle` |
| M6 | `int32_t structSize` → `int64_t`（**已覆盖**字段改类型） | 🟢 **GREEN** | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M7 | `XfSolverCtx` **新增**一个 `int32_t` 普通字段（阳性对照） | 🔴 RED | `+ 新增：FL extraField` |
| M8 | `XfSolverCtx` **重排**已覆盖字段 `structSize` | 🔴 RED | （诊断增删行**为空**，仍判红） |
| M9 | 已覆盖字段 `structSize` **改名** `sz` | 🔴 RED | `+ 新增：FL sz` |
| M10 | `XfEvalOut` 的 `double* shape` → `int64_t` | 🔴 RED | `abi: 公共头契约漂移…` |
| M11 | `const void* handle` → `const char*` | 🟢 **GREEN** | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M12 | `XfMemHost` 的 `void* ctx` → `int32_t` | 🔴 RED | `+ 新增：FL ctx` |
| M13 | 盲区字段 `familyState` **改名** `familySt` | 🟢 **GREEN** | `abi: 快照一致（版本 0.1.0，2541 条）` |
| M14 | `XfRegEntry` **删除** `const void* handle` | 🔴 RED | `- 删除：FL handle` |

**结论（可核）**：G5 对**盲区 `void*` 字段的存在性 / 顺序 / 改名**三类变更**一律放行**（M1/M2/M3/M13 绿）；
对**任何**字段的**类型变更**放行（M6/M11 绿）；对已覆盖字段的存在性/顺序/改名判红（M7/M8/M9 红）。

---

## 4. 修法候选对比（4 条；**ABI 影响 / 实现成本 / 误报风险 / 反向风险**）

### 方案 A —— 最小扩 `FIELD_RE`（把 `void` 加进类型表，星号并入类型组）

- **做法**：`FIELD_RE` 的候选表加 `void\*?`；随后 `abi.py --accept` 重基线。
- **ABI 影响**：快照 **2541 → 2553（+12、删除 0）** ⇒ **一次重基线**。⚠ **重基线的路径问题**：`tools/abi.py` 的基线路径是**版本派生**的（`docs / f"XF_{ver}-abi.txt"`，`ver` 由公共头里的 `XF_VERSION_*` 宏解析）⇒ 若版本号仍是 `0.1.0`，`--accept` 会**直接覆盖**已发布的 `XF_0.1.0-abi.txt` ⇒ **历史 0.1.0 基线不可保留在同一路径**；要保留历史，只能（i）把旧文件改名归档（需改工具或改路径逻辑），或（ii）提升 minor 到 `0.2.0`（要动公共头版本宏 ⇒ 属**流程性动作**，由负责人做）。**「历史已发布的 0.1.0 快照要不要保留旧条目」= 须由负责人裁定**：我的判断是**旧文件应保留为历史证据**（它记录的是"0.1.0 当时的名字级契约"），而**不是**被就地覆盖。
- **实现成本**：**低**。改 1 行正则 + 1 次重基线 + 复核 12 条新条目（12 条可逐条人工核对，见 §2.1）。
- **误报风险**：**低**。新增的 12 条 `FL` 行只在该字段增删/改名/重排时变红。
- **反向风险**（这条最要紧）：
  1. **只治存在性/顺序/改名，不治类型/宽度**（M6/M11 仍绿）⇒ 若不做说明，很容易被读成「`void*` 盲点已修」而**掩盖更大的类型盲区**；
  2. **把内部实现细节升格为公共契约**：`XfSolverCtx.familyState` 的头注明写「**宿主不得解引用**」「布局由 `src/Solver/` 下的层内私有头定义」⇒ 把它冻进公共快照 ⇒ 未来内核若想把挂载点从「单指针」改成「表指针」，就必须走 minor 提升 + 接口评审 ⇒ **用一条本来无关于公共契约的字段换来了流程成本**；
  3. **版本不变 ⇒ 旧基线被覆盖** ⇒ 若历史上真发生过 ABI 破坏，**再也回溯不到"0.1.0 曾经长什么样"**。

### 方案 B —— 升级 G5 的记录粒度：`FL` 行带上「结构体名 + 字段名 + 类型」（治本）

- **做法**：`FL <Struct>.<field> : <type>`（或 `FL` + 独立 `TY` 两类行）。
- **ABI 影响**：**全量重基线且逐行全变**（2541 行全部改写形态）⇒ 旧基线与新基线**不可逐行对比**（只剩"整体替换"这一事实）⇒ 一次重基线的**审查负担全部压在负责人身上**。
- **实现成本**：**高**。正则要吃 `const` / `*` / 数组 / 函数指针 / 嵌套结构体；`_pad*` 填充字段与函数指针成员要特判；还要**重新验证 1178 条既有字段一条不少**。
- **误报风险**：**高**。类型文本的规范化（`const` 位置、`unsigned`、对齐填充、`const char*` vs `char const*`）极易造成同义不同形 ⇒ 假红；假红会让门禁被整体忽略（这正是 XF 最怕的那类）。
- **反向风险**：① **信噪比崩塌**（重基线 diff ≈ 全文件）；② 若类型记录不完整（只记基类名不记 `const`），仍会漏 ⇒ **半修**；③ 与 G10（`tools/deadopts.py`，用 `parse_header_structs` / `parse_field_decls` 自己解析字段）**形成第三套口径** ⇒ 三套解析器漂移风险。

### 方案 C —— **不动 `FIELD_RE`**，另立一条独立门禁 / 独立快照（只管指针字段）

- **做法**：新增工具（如 `tools/abi_ptr.py`）与**独立基线**（如 `docs/ABI/XF_<ver>-ptr-abi.txt`），只记**含指针字段的结构体**的「结构体名 + 字段名 + 字段序号 + 指针类别（`void*` / `const void*` / 类型化指针）」；与 G5 的名字级快照**正交**。
- **ABI 影响**：**主快照 2541 条零改动、零重基线** ⇒ **已发布的 0.1.0 基线与其语义完全保留**（"0.1.0 = 名字级契约" 仍可回溯）；新增一份并行基线。⚠ 实现约束（给落地者）：新基线的**路径也必须由版本宏派生**（`tools/abi.py` 的文件头明确记录了"手写基线路径曾导致改了版本号而基线仍指向旧文件"这条教训）⇒ **不得手写死路径**。
- **实现成本**：**中**。新工具 ~100~200 行 + 一份基线 + 接入验收命令清单 + **一条反例自测**（XF 已有范式：G8 `determinism.py`、G9 `ghostapi.py`、G10 `deadopts.py` 都有 `--selftest`，新门禁若落地应配同款反例自测）。
- **误报风险**：**中**。自己写解析器 ⇒ 与 G5 的口径可能不同；首期基线 = 当前状态（历史不可比）⇒ 只能对"此后"生效。
- **反向风险**：
  1. **双轨漂移**：两套解析器对"什么算指针字段"的口径可能不同 ⇒ 同一改动"一处红两处绿"；
  2. **新的红面**：一旦上线即产生存量问题（历史无基线可比）⇒ 需要"首期基线 = 现状"的宽限期，**宽限期必须写明消零条件**（对齐 `tools/deadopts.py` 的 `REGISTERED` 纪律：登记须写消零条件与责任项）；
  3. **"局部修好"的观感**：只覆盖指针字段 ⇒ 标量字段的类型/宽度盲点（M6/M11）原样留存 ⇒ 反而可能**掩盖更大的问题**。

### 方案 D ——（我方补充）结构体级**布局指纹**快照：`sizeof` + 各字段 `offsetof`

- **做法**：对**公开布局**的结构体生成 `struct XfSolverCtx : size=24 ; off(fault)=0 ; off(structSize)=8 ; off(familyState)=16 ; …`。
- **好处**：直接命中 ABI 真正关心的量（**布局**），而不是名字；宽度/存在性/顺序**一次性全覆盖**，且对 `void*` 与标量**一视同仁** ⇒ **一次性消灭"void* 盲点"这个提法的临时性**（它本来就不是"指针的问题"，是"记录粒度"的问题）。
- **ABI 影响**：新基线（与 G5 正交）⇒ G5 零重基线。
- **实现成本**：**中高**，且**引入编译期依赖**：需要生成一个探针 `.cpp`，对每个结构体取 `sizeof` / `offsetof` ⇒ G5 现在是**纯文本门禁（零编译、快、无依赖）**，D 会把它变成**需编译的门禁** ⇒ CI 成本与失败模式都变了（编译失败也会变成门禁红 ⇒ 需与 G1/G2 的失败区分开）。
- **误报风险**：**中**。布局是确定的，但**平台口径**会变（32/64 位指针宽度、MSVC vs GCC 的对齐差异）⇒ 必须锁定口径（`-m64` + 某一编译器）并在基线里写明，否则跨平台假红。
- **反向风险**：① **引入编译期依赖**（如上）；② `offsetof` 对非标准布局（`#pragma pack`、非 POD）不可靠 ⇒ 这类结构体要么排除、要么显式登记；③ 只覆盖**公开布局**结构体 ⇒ 不透明句柄型结构体不在覆盖内（这是**有意**的：它们的布局不是契约）⇒ 需要一份"哪些结构体是公开布局"的清单 —— ⚠ 但 XF **已有现成判据**可复用：`structSize` 首字段约定（9+1 个）+ 显式例外（`XfSolverCtx`）⇒ **不必新造一份人工清单**，这是 D 相对 B 的关键优势。

### 横向对比

| | A 最小扩 `FIELD_RE` | B `FL` 带类型 | C 独立门禁/快照 | D 布局指纹 |
|---|---|---|---|---|
| 主快照是否重基线 | **是**（+12） | **是**（全量改写） | **否** | **否** |
| 覆盖存在性/顺序 | ✔ | ✔ | ✔ | ✔ |
| 覆盖类型/宽度 | ✘ | ✔（部分） | ✔（指针类别） | ✔ |
| 对标量字段同样有效 | ✘ | ✔ | ✘ | ✔ |
| 实现成本 | 低 | 高 | 中 | 中高 |
| 误报风险 | 低 | 高 | 中 | 中 |
| 引入新失败面 | 低 | 中（假红） | 中（新红面 + 宽限期） | 中（编译依赖 + 平台口径） |
| 主要反向风险 | 掩盖更大的类型盲区；把内部细节升格为契约 | 全量重基线审查负担；三套口径 | 双轨漂移 | G5 不再是纯文本门禁 |

---

## 5. 明确回答：「XF 的指针字段」到底该不该进 ABI 冻结

**答：应该进 —— 但判据不是「是不是指针」，而是「该结构体是不是公开布局」。**

理由（均引自仓内既有约定，非本报告新立）：

1. **XF 已经承认「公开布局结构体」的字段就是公共契约**：`Solver/LayerCtx.h` 的头注明写本结构体是「实体句柄一律不透明」纪律的**唯一例外**，理由是「首字段 = `XfFaultCtx`」必须**公共面可验证** ⇒ 既然 `fault` 的**存在性与偏移**是公共契约，同结构体的 `familyState` 的**存在性与偏移**就不该是私事。
2. **`structSize` 约定已把「尺寸」变成契约**：`structSize == sizeof(...)` 由宿主在运行时校验 ⇒ 布局本就是契约的一部分。
3. ⇒ **推论**：`void*` 字段与 `int32_t` 字段在 ABI 意义上**平权**；`FIELD_RE` 按**类型**取舍候选（收 `int32_t`、不收 `void`）恰恰是**错配**。

**关于 `structSize` 语义带来的一个重要收敛**：既然宿主已用 `structSize` 校验**绝对尺寸**，
**宽度本身不必再进快照**（否则 32 位构建会与 64 位基线冲突 ⇒ 假红）⇒
快照需要补的是三件事：**字段是否存在 · 它在第几位 · 它是不是指针** —— 这恰好是**方案 C 的最小内容**。

**关于「调用方拷走」的约定**：`XfConvergeFault` 与各 `*Desc` / `*Cfg` 这类**宿主拷走**的结构体，其**存在性与顺序**直接决定拷贝的字节布局 ⇒ 属破坏性变更 ⇒ **必须冻结**；
而 `void*` 字段**承载的宿主私有数据**（`XfMemHost.ctx`、各 vtable 的 `ctx`）的**内容**不是契约（XF 明写"宿主不得解引用"），但**槽位是否存在**是。

**⇒ 建议分级（供裁定）**：
- **公开布局结构体**（宿主拷贝 / 按 `sizeof` 校验）⇒ 字段存在性、顺序、指针类别**全冻结**；
- **宿主填空表**（各 `*Vtable`）与**宿主私有 ctx**（`XfMemHost.ctx`）⇒ 只冻结**槽位存在性与序号**（宿主要按偏移填表），**不冻结"指针-ness"**（宿主自选语义）⇒ 这样才**不会**把 `XfSolverCtx.familyState` 这类内核私有挂载点贸然升格为公共契约。

**明确写明**：以上是**分析与建议**，**裁定权归负责人，本报告不代裁**。

---

## 6. 过渡期建议（在修法落地前，最小代价降风险）

> 纪律提醒：**登记 ≠ 豁免**。登记只让盲点**可检索、可追责**，**门禁强度零增益**；真正的修复必须是**门禁看得见**。
> 以下**不含**任何"打印告警但不算失败"的糊法，也不建议用"整体跳过含 `void*` 的结构体"来消音（那是**结构体级豁免**，比字段级盲点更粗）。

1. **台账登记（零代码，立即可做）**：把 §2.1 的 **16 个字段**逐条登记进已有台账（`docs/BACKLOG/queue.json` 的 `GATE-ABI-VOIDPTR` 条目 `notes`，或负责人指定处），每条写：**结构体名 + 字段名 + 所在头 + 「G5 不捕获哪三类变更」（增删/重排/改名）+ 消零条件 + 责任项**。
   ⚠ 本轮**未修改** `queue.json`（不在本报告路权内）——**请负责人或该条目 owner 代落**。
2. **公共头注释登记（纯注释、ABI 中性，但**不在本报告路权**）**：在 12 个盲区字段旁加一行，例如
   `///< **ABI 盲点登记（GATE-ABI-VOIDPTR）**：本字段不在 G5 快照内 ⇒ 增删/改名/重排不被 G5 捕获`
   ⚠ **诚实边界**：注释**不能**让门禁看见 ⇒ 这是**给下一个改它的人**的告示，**不是修复**，**不得**用来替代门禁修法。
3. **流程性补偿（零代码，立即可做）**：把「公共结构体含 `void*` 字段」列入**接口评审清单的必答项** —— 改动这类结构的提交**强制走「提升 minor + 接口评审」**（D-10 既有流程）⇒ **用流程换门禁缺失**。
4. **可复现的自证件（本轮已落 `build/`，gitignored、不进仓库）**：
   - `build/abi_voidptr_probe.py`（机理 + 覆盖统计 + 快照体积投影）
   - `build/abi_voidptr_probe2.py`（G10 可见性 + 缩进敏感性 + 快照构成）
   - `build/abi_voidptr_probe3.py`（记录粒度：结构体身份 / 类型 / 回调 typedef）
   - `build/abi_voidptr_probe4.py`（`structSize` 尺寸防线分布）
   - `build/abi_voidptr_mutation.sh` + `build/abi_voidptr_mutate.py`（15 组变异对照）
   负责人可随时重跑复核；若要长期监视，建议把探针**收进 `docs/DEFECTS/evidence/`**（作为快照件）或并入某个门禁的 `--selftest`（G8/G9/G10 同款范式）。
5. **与 G10 的同源性（裁定 175 ① 点名要求，一并指出）**：G10（`tools/deadopts.py`）的盲点是「整结构体拷贝未被计为读取 ⇒ 字段往返可读 ⇒ 不是死选项」（裁定 168① 判为**工具盲点**）；G5 的盲点是「字段记录粒度只到名字且按类型取舍候选」。两者**不同源但同族**（都源于"字段级信息在工具链里没有统一载体"）⇒ **合并修法的落点**：把「结构体字段清单（含类型、序号、所属结构体）」抽成**一个共享解析器**，供 G5 与 G10 共用 ⇒ 一处解析、两处消费 ⇒ 顺带消掉方案 B 提到的"第三套口径"风险。
   ⚠ 实测事实：**G10 看得见全部 `void*` 字段**（实测 14/14 目标字段被 `parse_header_structs` 收录，含 `XfSolverCtx.familyState`）⇒ **两门禁的盲点不重叠** ⇒ G5 修好前，G10 **不能**替代它（G10 查的是"写了从不读"，不是布局/存在性）。

---

## 7. 实测证据（真实命令与真实输出）

环境：WSL Ubuntu-26.04 · Python 3.14.4 · 仓库根 `/mnt/e/MiniMax/XF`。

```console
$ python3 tools/abi.py --check --root .
abi: 快照一致（版本 0.1.0，2541 条）          # 退出码 0

$ wc -l docs/ABI/XF_0.1.0-abi.txt
2541 docs/ABI/XF_0.1.0-abi.txt

$ grep -c '^FL ' docs/ABI/XF_0.1.0-abi.txt
1178
```

```console
$ python3 build/abi_voidptr_probe.py
== 真实 FIELD_RE.pattern ==
'^\\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|float|char|size_t|Xf\\w+|const \\w+\\*?)\\s+\\**(\\w+)\\s*(?:\\[|;)'
== 扫描 63 个公共头 ==
结构体/联合体: 153   成员声明行: 1200
FIELD_RE 命中: 1178   未命中: 22
...
含 void 指针字段的: 头 12 个 / 结构体 12 个 / 字段 16 个
  其中 FIELD_RE 已捕获: 4   未捕获(盲区): 12
== 快照体积 ==
当前工具输出行数: 2541   基线文件行数: 2541
与基线逐字一致: True
-- E1 void\*? (加 void 到类型表, 允许星号紧贴)
   新快照行数: 2553  (Δ = +12)
   新增行 12 条 / 消失行 0 条
-- E3 全类型标识符 (\w+ 通用类型 + 指针)
   新快照行数: 2563  (Δ = +22)
   新增行 22 条 / 消失行 0 条
== 机理验证：真实行 × 各正则 ==
  '    void*       familyState; ///< …'     FIELD_RE=False E1=True  E2=True  E3=True
  '    const void*  matCtx;       ///< …'    FIELD_RE=True  E1=True  E2=True  E3=True
  '    void *ctx;'                          FIELD_RE=False E1=True  E2=False E3=True
  '    int32_t* p;'                         FIELD_RE=False E1=False E2=False E3=True
  '    XfFoo* p;'                           FIELD_RE=False E1=False E2=False E3=True
```

```console
$ python3 build/abi_voidptr_probe2.py
== G10(deadopts.py) 对 void* 字段的可见性 ==
  看得见  include/XF/Solver/LayerCtx.h  XfSolverCtx.familyState  decl='void*       familyState;'
  => 14/14 个 void* 字段被 G10 的结构体解析器收录
== FIELD_RE 缩进敏感性（类型用已覆盖的 int32_t）==
  indent=4 空格  '    int32_t p;'  FIELD_RE.match=True
  indent=5 空格  '     int32_t p;'  FIELD_RE.match=False
  indent=6 空格  '      int32_t p;'  FIELD_RE.match=False
  indent=1 制表  '\tint32_t p;'      FIELD_RE.match=False
== 快照条目构成 ==
  总行数 2541 = 头注释 63 + FN 435 + EN 478 + FL 1178
  含类型信息的 FL 行: False
```

```console
$ python3 build/abi_voidptr_probe3.py
== 快照是否记录结构体身份 ==
  XfSolverCtx    出现在 FL 行(字段记录)里: False   出现在 FN 行(函数签名)里: True
  ⇒ FL 行不带结构体前缀 ⇒ 「字段↔结构体」的归属关系在快照中不存在
== 函数签名里的 void* 是否被冻结 ==
  FN 行含 'void*' 的条数: 56
== 回调 typedef（函数指针类型）是否在快照内 ==
  公共头里的回调 typedef 总数: 55
  其中名字出现在快照里的: 16  （出现≠其签名被冻结）
== 枚举：ENUM_RE 的覆盖 ==
  公共头 typedef enum 块: 88   其中匿名 enum: 0
  ENUM_RE 实际匹配到: 88   ⇒ 未匹配: 0
```

```console
$ python3 build/abi_voidptr_probe4.py
== 含 void 指针字段的结构体：尺寸校验防线 ==
  带 structSize 且在首位（宿主按 sizeof 校验）: 9 个结构体
  带 structSize 但不在首位: 1 个结构体
  完全没有 structSize（无尺寸校验防线）: 2 个结构体
```

```console
$ bash build/abi_voidptr_mutation.sh
== 变异对照（镜像树，非仓库本体）==
---- M0  verdict=GREEN  exit=0
     | abi: 快照一致（版本 0.1.0，2541 条）
---- M1  verdict=GREEN  exit=0      # 新增 void* 字段（盲区放行）
     | abi: 快照一致（版本 0.1.0，2541 条）
---- M2  verdict=GREEN  exit=0      # 删除 void* 字段（盲区放行）
---- M3  verdict=GREEN  exit=0      # 重排 void* 字段（盲区放行）
---- M4  verdict=RED    exit=1      # void* → int64_t
     |   + 新增：FL familyState
---- M5  verdict=RED    exit=1      # const void* → void*
     |   - 删除：FL handle
---- M6  verdict=GREEN  exit=0      # int32_t → int64_t（已覆盖字段改类型也放行！）
     | abi: 快照一致（版本 0.1.0，2541 条）
---- M7  verdict=RED    exit=1      # 新增 int32_t 字段（阳性对照）
     |   + 新增：FL extraField
---- M8  verdict=RED    exit=1      # 已覆盖字段重排（诊断为空仍判红）
---- M9  verdict=RED    exit=1      # 已覆盖字段改名
     |   + 新增：FL sz
---- M10 verdict=RED    exit=1      # double* → int64_t
---- M11 verdict=GREEN  exit=0      # const void* → const char*（放行！）
---- M12 verdict=RED    exit=1      # void* ctx → int32_t ctx
     |   + 新增：FL ctx
---- M13 verdict=GREEN  exit=0      # 盲区字段改名（放行！）
---- M14 verdict=RED    exit=1      # 删除 const void* handle
     |   - 删除：FL handle
== 变异对照结束 ==
```

**验收命令（本报告落盘后实跑，`build/abi_voidptr_validate.sh`）**：

```console
$ python3 tools/abi.py --check --root .
abi: 快照一致（版本 0.1.0，2541 条）
     exit=0

$ python3 tools/lint.py --root .
lint: 扫描 186 文件，发现 0 处
     exit=0

$ python3 tools/plancheck.py --root .
plancheck: 扫描 171 文件，发现 0 处
     exit=0

$ 编码自检（新证据件不得含 U+FFFD）
     U+FFFD 出现次数 = 0
     CRLF 行数 = 0
     末尾是否以换行收尾 = True
```

⇒ **交付时三道验收命令全绿**（`abi.py` exit=0 · `lint.py` exit=0 · `plancheck.py` exit=0）。

⚠ **分析期间 `plancheck` 曾判红，已查明与本报告无关**（`build/abi_voidptr_headcheck.sh`：
`git archive HEAD | tar -x` 导出到 `build/`，在**不含本报告、不含任何在飞改动**的树上复跑）：

```console
$ （HEAD 纯净副本）python3 tools/abi.py --check --root .
abi: 快照一致（版本 0.1.0，2541 条）          exit=0
$ （HEAD 纯净副本）python3 tools/lint.py --root .
lint: 扫描 186 文件，发现 0 处                exit=0
$ （HEAD 纯净副本）python3 tools/plancheck.py --root .
  P001 .../include/XF/Solver/Analysis.h:136: …
plancheck: 扫描 171 文件，发现 1 处            exit=1

$ ls docs/DEFECTS/evidence/abi_voidptr_impact.md
ls: cannot access '...': No such file or directory      ← 纯净副本里没有本报告
```

⇒ 当时的 P001（`include/XF/Solver/Analysis.h`）在 **HEAD 即存在**（属**历史存量**，非本报告引入）；
另一处 P004 来自他人在飞文件 `src/Solver/Convergence/Convergence.cpp`。
两者均**与本报告无关**：本报告只**新增一个 `.md`** 文件，而 `plancheck.py` 只扫 `.h` / `.cpp`（`tools/plancheck.py:180`）；
两处均已由其 owner 在分析期间修复 ⇒ 交付时复跑为 **0 处**。
⚠ 本报告**未**修改任何 `.h` / `.cpp` / 工具 / 快照来"凑绿"。

---

## 8. 越界读取披露（读了路权/读范围之外的文件）

| 文件 | 为什么读 | 性质 |
|---|---|---|
| `tools/deadopts.py` | 判定「别的门禁是否看得见这些字段」（G10 用 `parse_header_structs` / `parse_field_decls` 自己解析字段）⇒ 直接回答"绕过哪道门禁" | 只读 |
| `tools/lint.py`、`tools/plancheck.py` | 确认二者只扫 `include/` `src/` `tests/` `tools/` 下的 `.h/.cpp/.py`，**不扫 `.md`** ⇒ 本报告不会被这两道门禁误伤 | 只读 |
| `CMakeLists.txt` | 判定链接形态（`add_library(... STATIC ...)` ⇒ 风险形态是"旧头编译的宿主 + 新内核静态库"） | 只读 |
| `docs/BACKLOG/queue.json` | 取 `GATE-ABI-VOIDPTR` 条目的 `acceptCriteria` 原文（= 本任务验收标准） | 只读（**未修改**） |
| `docs/DEFECTS/evidence/README.md` | 取证据件索引体例与 §5「新增证据件必须登记」纪律 | 只读 |
| `include/XF/**` 中 12 个带 `void*` 字段的头 + `Elem/ElemKernel.h`、`Core/Mem.h` 的相关段 | 逐字段核实结构体名 / 序号 / 语义 | 只读 |
| `docs/DEFECTS/D-10-dense-rulings.md` | 定位裁定 175 的盲点登记原文（并顺读裁定 173/62 段以确认编号归属） | 只读（**未修改**） |

⚠ **未读**：`src/**`、`tests/**`、`txt/**`（**故本报告对这些 `void*` 字段的「谁写、谁读、生命周期」不作断言**）⇒ §2.2 的后果分析**基于布局层面**的推理，不基于实现语义。
⚠ **未做**：真正修改 `FIELD_RE` 并 `--accept` 重基线（**明令不许改工具/不许重基线**）⇒ §3.1 的数字是**投影**（同一生成逻辑、只换正则、不落盘），并用"未改动正则跑出的文本与基线逐字相同（`True`）"锚定其可信度。

---

## 9. 遗留风险与未核实项（诚实边界）

1. **计数以 2026-10-20 交付时的工作树为准，且在分析期间被复跑确认**。⚠ 本次分析跨越了其他组员的**并行提交**（分析开始时在飞的有 `include/XF/{Field/DofReorder.h, Linalg/Precond.h, Linalg/Sparse.h, Mesh/Sew.h, Mesh/Topology.h, Solver/Convergence.h, Solver/Fatigue.h, Solver/Fault.h}`，其间被提交）⇒ 交付前已**全量复跑**探针与 15 组变异对照：**§2 的清单、§3 的体积投影、§3.2 的全部判定与首次运行逐项一致**（其中 `include/XF/Linalg/Precond.h` 曾含盲区字段 `XfPrecondVtable.ctx`，其提交**未改变**该字段的序号与判定）。
   ⚠ 交付时仍在飞的改动：`include/XF/Solver/Analysis.h` · `include/XF/Solver/Convergence.h` · `src/Solver/Convergence/Convergence.cpp` · `src/Solver/LayerCtx/LayerCtx.cpp` · `tests/Unit/Solver/TestConvergence.cpp` · `tests/Unit/Solver/TestLayerCtx.cpp` —— **均不含 `void` 指针字段** ⇒ 不影响本清单；但若它们后续改动到 §2.1 的任何一个头，**请以重跑 `build/abi_voidptr_probe.py` 的输出为准**。
2. **`const void*` 被捕获这一点是"侥幸"**（靠 `const \w+\*?` 这一候选），不是设计意图 ⇒ 若有人清理正则候选表，它可能**一起被清掉** ⇒ 盲区面会从 12 个扩大到 16 个。
3. **"结构体级布局指纹"（方案 D）需要编译期探针**，其跨平台口径（32/64 位、MSVC vs GCC 对齐）**未在本轮验证** ⇒ 未核实。
4. **`void*` 字段的真实语义未逐个核实**（`src/**` 不在读范围）⇒ §2.2 的"后果"是**布局层**推理，不排除某些字段有额外的运行时防线（如 `structSize` 校验、`NULL` 检查）—— 那些防线**不在 G5 内**，且**不可依赖**（它们只在宿主主动校验时生效）。
5. **本报告的过渡期建议第 1 项（台账登记）需要他人代落**（`queue.json` 不在本报告路权）⇒ 请负责人或 `GATE-ABI-VOIDPTR` 条目 owner 处理。
6. **证据件索引未更新**：`docs/DEFECTS/evidence/README.md` §5 要求"新增证据件必须在本索引登记一行"⇒ 该文件**不在本报告路权** ⇒ **未登记**，请负责人代落（或授权后由我补）。

---

*（本报告由组员产出，**纯只读调研**；`tools/`、公共头、ABI 快照、台账、裁定文件**零改动**；
临时探针与变异脚本全部落在 `build/`（已 gitignored），**未进仓库**；未执行任何 `git add` / `commit` / `push` / `stash`。
**裁定权归负责人，本报告不代裁**。）*
