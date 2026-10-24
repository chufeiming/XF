# `XfMesh_Create` 全仓调用点普查（族参数破面方案 甲/乙 的决策输入）

> 任务：队列项「`XfMesh_Create` 调用点普查」（`docs/BACKLOG/queue.json:7822`，来源：裁定 246 ④）
> 性质：**纯取证**。本件不改任何代码/正本/台账；只提供**可复算读数**。
> 口径声明见 §1；数字三件套与复算命令见 §8；反向风险见 §9；未决问题见 §10。
> ⚠ **本件不替负责人拍板**（甲/乙 的取舍、族参数取值域取舍）⇒ 只给**实测基数 + 各选项代价**。


## 0. 一句话结论

> **全仓 `XfMesh_Create` 词边界出现 117 处（29 个文件）**：**真实调用点 18 处**（**100% 集中在 `tests/**`，`src/**` 与 `tools/**` 各 0 处**）· 定义 1 · 声明 1 · 散文提及 95 · ABI 基线条目 2。
> ⇒ **破面代价的基数 = 18 个真实调用点**（散文提及 95 处**不计入**改签名的工作量，但其中**公共头内 4 处**属 ABI/散文契约面，须同批同步）。
> ⚠ **口径**：**原始子串**口径为 **140 处 / 30 个文件** ⇒ 差出的 **23 处**全是**更长标识符**（§3.3）⇒ 不计入本名登记。
> ⚠ **自指排除**：本文件自身会引用本名 ⇒ 复算**必须**排除本文件（否则读数随本文件改动漂移）⇒ 排除项写死在扫描脚本 `SELF_EXCLUDE`。

**实测读数（来源：§8 复算命令；范围：工作树 HEAD，排除 `build/`、`.git/`、本文件自身）**

| 分档 | 计数 | 是否计入破面基数 |
|---|---|---|
| **真实调用点**（表达式位置调用） | **18** | ✅ 唯一基数 |
| 定义（`src/**`） | 1 | ❌（实现侧，改签名要动，但非调用点） |
| 声明（`include/XF/Mesh/Mesh.h:210`） | 1 | ❌ |
| 散文提及（注释/文档/队列/正本） | 95 | ❌（改起来无害，但 §4 列了须同批同步者） |
| ABI 基线条目（`docs/ABI/*.txt`） | 2 | ❌（是**判据**，不是调用点） |
| **合计** | **117** | — |

⚠ **另有 23 处非词边界出现**（更长标识符内含本名）：`CaseXfMesh_Create_*`（16 处，测试例函数名）·
`XfMesh_CreateEx`（**4 处，全是散文**，见 §3.3）· `CaseXfMesh_Create_Rejects*`（3 处，`cov_anchor_remap.md` 的引用）。
⇒ **`XfMesh_CreateEx` 目前在代码里 0 出现** ⇒ 方案乙是**纯新增符号**，不是「沿用既有变体名」。


## 1. 口径声明（范围 / 形态 / 分类判据 / 排除规则）

| 项 | 口径 |
|---|---|
| **仓库** | `E:\MiniMax\XF`（WSL 侧 `/mnt/e/MiniMax/XF`）工作树，**排除** `build/`、`.git/` |
| **扫描分区** | `src/**` · `tests/**` · `tools/**` · `include/XF/**` · `txt/XF/**` · `docs/**`（**六区独立统计**，不合并） |
| **出现定义** | 原文中的**词边界**出现：`(?<![A-Za-z0-9_])XfMesh_Create(?![A-Za-z0-9_])` ⇒ `XfMesh_CreateEx` / `CaseXfMesh_Create_*` **不算**本名的出现 |
| **代码区 vs 散文区** | 逐字符掩码：块注释 `/* */`、行注释 `//`、字符串/字符字面量内的出现 ⇒ **散文提及**；其余 ⇒ 代码区 |
| **分类判据（代码区）** | ① 取标识符**前文**最近顶层分隔符（`;` `{` `}`）之间的「声明引导文本」，去空白后须匹配 `单个类型记号[空格*&]` 且**不是 C++ 关键字**；② 再看配对 `)` 之后紧跟的字符：`{` ⇒ **定义**，`;` ⇒ **声明**，**其余 ⇒ 真实调用**（含语句首裸调用、赋值右值、实参位置） |
| **排除规则** | ① `.md` / `.json` / `.txt` 内的一切出现 ⇒ **散文提及**（`docs/ABI/*.txt` 另单列为「ABI 基线条目」）；② 非词边界出现 ⇒ 不入本名登记表（单列 §3.3）；③ ★ **自指排除**：排除本文件自身（`docs/DEFECTS/evidence/mesh_create_callers.md`，写死在脚本 `SELF_EXCLUDE`）⇒ 否则每次改本文件都会让读数漂移 ⇒ **复算必须带同一条排除**；④ **禁** `git add/commit`（本件只落盘证据） |
| **行号口径** | **LF 口径**、1 起始；UTF-8 解码（WSL 侧 Python） |


## 2. ① 全仓出现点全集（逐文件 × 分类矩阵）

来源：`build/callers/01_scan.py` ⇒ `build/callers/01_scan.tsv`（117 行）。

| 文件 | 真实调用 | 定义 | 声明 | 散文提及 | ABI基线 | 合计 |
|---|---|---|---|---|---|---|
| `tests/Unit/Mesh/TestMesh.cpp` | **17** | 0 | 0 | 3 | 0 | 20 |
| `tests/Unit/Mesh/TestSymmetry.cpp` | **1** | 0 | 0 | 0 | 0 | 1 |
| `src/Mesh/Mesh/MeshCore.cpp` | 0 | **1** | 0 | 4 | 0 | 5 |
| `include/XF/Mesh/Mesh.h` | 0 | 0 | **1** | 3 | 0 | 4 |
| `include/XF/IO/MeshIO.h` | 0 | 0 | 0 | 1 | 0 | 1 |
| `tests/CMakeLists.txt` | 0 | 0 | 0 | 1 | 0 | 1 |
| `docs/BACKLOG/queue.json` | 0 | 0 | 0 | 21 | 0 | 21 |
| `docs/DEFECTS/D-10-dense-rulings.md` | 0 | 0 | 0 | 22 | 0 | 22 |
| `docs/DEFECTS/evidence/public_face_batches.md` | 0 | 0 | 0 | 10 | 0 | 10 |
| `docs/DEFECTS/evidence/` 其余 8 个文件（README · analysis_handle_contract · elem_beam_contract_proposal · l8_analysis_impl · l8_ctx_source_design · mesh_core_stat · result_structsize_audit · symmetry_mesh_note） | 0 | 0 | 0 | 12 | 0 | 12 |
| `txt/XF/05_网格与离散化设计.md` | 0 | 0 | 0 | 6 | 0 | 6 |
| `txt/XF/{08,11,12}_*.md` | 0 | 0 | 0 | 2×3 | 0 | 6 |
| `txt/XF/{03,04,06,07,09,22}_*.md` | 0 | 0 | 0 | 1×6 | 0 | 6 |
| **合计** | **18** | **1** | **1** | **95** | **2** | **117** |

**分区读数（六区独立）**

| 分区 | 真实调用 | 定义 | 声明 | 散文提及 | ABI基线 | 合计 |
|---|---|---|---|---|---|---|
| `src/**` | **0** | 1 | 0 | 4 | 0 | 5 |
| `tests/**` | **18** | 0 | 0 | 4 | 0 | 22 |
| `tools/**` | **0** | 0 | 0 | 0 | 0 | **0** |
| `include/XF/**` | 0 | 0 | 1 | 4 | 0 | 5 |
| `txt/XF/**` | 0 | 0 | 0 | 18 | 0 | 18 |
| `docs/**` | 0 | 0 | 0 | 65 | 2 | 67 |
| **合计** | **18** | 1 | 1 | 95 | 2 | **117** |

⇒ ★ **`src/**` 零调用点** ⇒ **生产代码侧改签名的「调用点」工作量 = 0**；实现侧只需改定义 1 处（`src/Mesh/Mesh/MeshCore.cpp:159-160`）。
⇒ ★ **`tools/**` 零出现** ⇒ 没有任何工具/门禁脚本按名字调用它（ABI 基线是**文本采集**，不是调用）。


## 3. ② 分档计数（真实调用 vs 声明/定义/散文提及）

**真实调用点 = 18**，全部在 `tests/`（`TestMesh.cpp` 17 + `TestSymmetry.cpp` 1），
**全部为 6 参直调**（`args=6`，按顶层逗号切分）⇒ 无变参调用、无函数指针调用、无宏体内展开的调用。

### 3.1 真实调用点逐条（18 处，按归属函数分组；行号逐条列全）

| 归属函数（定义行） | 调用点行 | 处数 | 形态 |
|---|---|---|---|
| `BuildTet`（`TestMesh.cpp:146`） | 148 | 1 | 辅助封装体内 · 裸 `return XfMesh_Create(...)` |
| `CaseXfMesh_Create_RejectsNullArgs`（`:154`） | 160, 162, 164, 166 | 4 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_RejectsInvalidCounts`（`:176`） | 182, 184, 186, 188 | 4 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_RejectsNodeIndexOutOfRange`（`:201`） | 214, 216, 218 | 3 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_RejectsCoincidentNodes`（`:225`） | 235 | 1 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_RejectsDegenerateElement`（`:246`） | 259 | 1 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_RejectsNonManifoldEdge`（`:270`） | 286 | 1 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_FailureLeavesOutParamUntouched`（`:293`） | 299, 306 | 2 | 宏 `XF_ASSERT_ST` 实参内 |
| `CaseXfMesh_Create_SucceedsOnValidMesh`（`:315`） | — | 0 | **无直接调用**（该例经 `BuildTet` 建网格） |
| `BuildCube`（`TestSymmetry.cpp:72`） | 74 | 1 | 辅助封装体内 · 裸 `return XfMesh_Create(...)` |

### 3.2 声明 / 定义 / ABI 基线条目（逐条）

| 类别 | 位置 | 内容 |
|---|---|---|
| 定义 | `src/Mesh/Mesh/MeshCore.cpp:159-160` | `XfStatus XfMesh_Create(XfArena*, int64_t, const double*, int64_t, const int32_t*, XfMesh*)` |
| 声明 | `include/XF/Mesh/Mesh.h:210-211` | 同上（公共面 · **冻结签名**） |
| ABI 基线 | `docs/ABI/XF_0.2.0-abi.txt:1340` | `FN XfStatus XfMesh_Create(XfArena* arena, int64_t nodeNums, const double* coords, int64_t elemNums, const int32_t* elems, XfMesh* mesh);` |
| ABI 基线 | `docs/ABI/XF_0.2.0-handle-outdepth.txt:84` | `P include/XF/Mesh/Mesh.h XfMesh_Create mesh handle 1 XfMesh*` |

### 3.3 散文提及 95 处（**不计入破面基数**）

按文件与行号（完整表见 `build/callers/01_scan.tsv`）：

| 区域 | 文件 | 行号 | 处数 |
|---|---|---|---|
| **公共头** | `include/XF/Mesh/Mesh.h` | 40（导出清单）、59（rev2 变更记录）、80（include 说明） | 3 |
| **公共头** | `include/XF/IO/MeshIO.h` | 23 | 1 |
| **实现** | `src/Mesh/Mesh/MeshCore.cpp` | 6（职责）、15/18-19（连接表处理注）、30（失败不写出参）、40（导出清单） | 4 |
| **测试** | `tests/CMakeLists.txt` | 101（四项链族校验不可判定） | 1 |
| **测试** | `tests/Unit/Mesh/TestMesh.cpp` | 22（文件头注）、151（分节标题）、726（用例注册注释） | 3 |
| **正本** | `txt/XF/**`（10 个文件） | 03:1148 · 04:1517 · 05:1074/1079/1180/1187/1191/1192 · 06:1161 · 07:1155 · 08:1431/1487 · 09:1587 · 11:1405/1477 · 12:1211/1303 · 22:252 | 18 |
| **台账/证据** | `docs/BACKLOG/queue.json`（21）· `D-10-dense-rulings.md`（22）· `public_face_batches.md`（10）· 其余 8 个证据文件（12） | 见 TSV | 65 |

**非词边界出现（不入本名登记表）**：`XfMesh_CreateEx` **4 处，全是散文** ——
`docs/BACKLOG/queue.json:7826`（本任务的 `source` 字段）· `:7845`（`notes`）· `docs/DEFECTS/D-10-dense-rulings.md:5264`（裁定 246 ④）· `queue.json:7844`（`acceptCriteria` 内）。
另有 `CaseXfMesh_Create_*` 测试例函数名 16 处 + `cov_anchor_remap.md` 引用 3 处（合计 19）⇒ **23 处**。

---

## 4. ③ 真实调用点的形态分类 + 两方案受影响面

### 4.1 形态分档（实测）

| 形态 | 处数 | 判据 | 位置 |
|---|---|---|---|
| **M1 直接 6 参调用** | **18** | 调用语句实参按顶层逗号切分 = **6** | 全部 18 处（`args=6`） |
| ├ M1a 裸语句（`return` 右侧） | 2 | 不在宏实参内 | `TestMesh.cpp:148` · `TestSymmetry.cpp:74` |
| └ M1b 宏实参内 | 16 | 所在行以大写宏名开头 | `TestMesh.cpp:160…306`（宏 = `XF_ASSERT_ST`，定义于 `tests/Framework/Assert.h:173`） |
| **M2 变参封装**（调用在 helper 体内） | 2 | 归属函数 = `BuildTet` / `BuildCube` | `TestMesh.cpp:146`（`BuildTet`）· `TestSymmetry.cpp:72`（`BuildCube`） |
| **M3 宏包装**（`#define` 宏体展开调用） | **0** | 无 `#define` 宏体内含本名 | —（`XF_ASSERT_ST` 是**调用方**包装，不是定义包装） |
| **M4 测试夹具封装**（调用在测试例函数体内） | 16 | 归属函数名以 `CaseXfMesh_Create_` 开头 | 8 个测试例函数 |

**辅助封装的间接扇入**（改 helper 签名的连锁面）：`BuildTet` 被调用 **19** 次（`TestMesh.cpp:321…708`）· `BuildCube` 被调用 **6** 次（`TestSymmetry.cpp:120…313`）⇒ **合计 25 处间接依赖**（不计入 18，因它们不直接调用本名）。

### 4.2 两方案受影响面对照（★ 实测基数）

| 维度 | **甲：改 `XfMesh_Create` 签名** | **乙：新增 `XfMesh_CreateEx`** |
|---|---|---|
| **现有真实调用点需改** | **18 处（全部）** | **0 处**（旧 6 参入口保留为壳时） |
| 其中裸语句 | 2（`TestMesh.cpp:148` / `TestSymmetry.cpp:74`） | 0 |
| 其中宏实参内 | 16 | 0 |
| **公共头声明** | 改 1 处（`Mesh.h:210-211`） | **新增 1 处**声明（Ex）+ 旧声明不动 ⇒ `Mesh.h:40`「导出」清单**必须加一行** |
| **实现** | 改 1 处（`MeshCore.cpp:159-160`） | 新增 1 处实现 + 旧实现**降为转发** |
| **需新增的转发层数** | **0** | **1 层**（`XfMesh_Create` → `XfMesh_CreateEx`；若旧入口**不**转发而独立保留，则为 2 处实现、共用内部核） |
| **ABI 基线** | `abi.txt:1340` 的 `FN` 行**文本变** ⇒ 漂移 ⇒ 重基线；`handle-outdepth.txt:84` 的 `P` 行**不变** | `abi.txt` **+1** `FN` 行、`handle-outdepth.txt` **+1** `P` 行 ⇒ 仍漂移 ⇒ 重基线（**追加式**） |
| **`docs/ABI/` 文件名** | `docs/ABI/` 下 **5 份**全为 `XF_0.2.0-*`（实测 glob）⇒ 提 minor ⇒ **5 份全部改名 + 重生成**（派生路径依据：`public_face_batches.md:256-258` 引 `tools/abi.py:1179-1180`） | 若**不提** minor ⇒ **5 份文件名不动**，只追加条目 |
| **`docs/BREAKING-CHANGES.md`** | **需要**（现有体例 `## B-N｜…`，`B-0`…`B-7`） | **不需要**（纯追加 ⇒ 非破坏）——⚠ 前提：旧入口语义**不变** |
| **版本提升** | **需要**：`include/XF/XF.h:51` `XF_VERSION_MINOR` 2 → 3 ⚠ **`CMakeLists.txt:41` 现为 1（已是既存漂移，见 §8 风险 4）** | 不需要（`XF.h:41-43` 允许同 minor 纯新增） |
| **测试改动量** | 18 处改调用 + **须新增**「族/长度」相关用例（当前 0 条） | 现有 18 处可不动 + **须新增** Ex 的四项校验用例（当前 0 条） |
| **散文须同批同步** | 公共头 4 处（`Mesh.h:40/59/80` + `MeshIO.h:23`）+ 实现 4 处 + 测试 4 处 + 正本 18 处 + 台账 69 处 | 公共头同样要改（`Mesh.h:40` 导出清单 + Ex 的新散文）⇒ **散文面不小于甲** |

---

## 5. ④ ABI 影响面（`include/XF/**` 内的声明与散文，逐条）

| # | 位置 | 类别 | 内容 / 契约性 | 改签名时是否连带 |
|---|---|---|---|---|
| 1 | `include/XF/Mesh/Mesh.h:210-211` | **声明（冻结签名）** | `XfStatus XfMesh_Create(XfArena* arena, int64_t nodeNums, const double* coords, int64_t elemNums, const int32_t* elems, XfMesh* mesh);` | ✅ **必然变** ⇒ ABI `FN` 行变 ⇒ 基线漂移 |
| 2 | `include/XF/Mesh/Mesh.h:40` | 散文（盒式头「导出」清单） | `XfMeshStat、XF_ELEM_MAX_NODE、XfElem_AskInfo、XfMesh_Create、` | ✅ 方案乙**必改**（加 `XfMesh_CreateEx`）；方案甲不需改此行 |
| 3 | `include/XF/Mesh/Mesh.h:59` | 散文（rev2 变更记录） | 「② 补 `XfMesh_Create` 声明——盒式头「导出」列出它但头内无声明」 | ➖ 历史记录，**不追加**（按「变更记录只追加」纪律，新版本另起条目） |
| 4 | `include/XF/Mesh/Mesh.h:80` · `include/XF/IO/MeshIO.h:23` | 散文（`#include` 说明 / IO 头说明） | 「否则 `XfMesh_Create` 的声明处报 `XfArena was not declared`」；「`XfMesh_Create` 入口被拒，不允许"先读进来再说"」 | ➖ 与签名无关 |
| 5 | `include/XF/Mesh/Mesh.h:192-193` | **散文（`@param`）** | `@param[in] elems 单元连接数组（`nodeNumsPerElem * elemNums` 个 int32，按 `XfElem_AskInfo` 给出的 `nodeNums` 排列）` | ★ **`nodeNumsPerElem` 在签名里根本不存在** ⇒ **改签名时此行必改**（这正是长度缺口的散文证据） |
| 6 | `include/XF/Mesh/Mesh.h:195-196` | **散文（`@return`）** | 「参数非法（含长度不符、索引越界、重合节点）返回 `XF_BAD_PARAM`；退化单元返回 `XF_MESH_DEGENERATE`；非流形返回 `XF_MESH_NON_MANIFOLD`」 | ★ **四项校验承诺的出处**（长度不符 / 索引越界 / 退化单元 / 非流形） |
| 7 | `include/XF/Mesh/Mesh.h:43` | 散文（盒式头「不变量」） | 「单元节点索引全部 < nodeNums；退化单元在建模期即被拒（`XF_MESH_DEGENERATE`）」 | ➖ 与签名无关 |
| 8 | `docs/ABI/XF_0.2.0-abi.txt:1340` | **ABI 基线条目** | `FN XfStatus XfMesh_Create(...);` | ✅ **必然变**（方案甲）· ✅ **+1 行**（方案乙） |
| 9 | `docs/ABI/XF_0.2.0-handle-outdepth.txt:84` | **ABI 基线条目** | `P include/XF/Mesh/Mesh.h XfMesh_Create mesh handle 1 XfMesh*` | ➖ 内容**不变**（函数名 + 句柄深度不变）· 方案乙则 **+1 行** |
**判定（回答「改签名是否连带触发 ABI 重基线 + `docs/BREAKING-CHANGES.md` + 版本提升」）**

- **ABI 快照重基线：✅ 触发（甲）** —— `abi.txt:1340` 的 `FN` 行逐字节变 ⇒ `tools/abi.py --check` 判红 ⇒ 必须重生成；且基线**文件名由版本派生** ⇒ 提 minor ⇒ `docs/ABI/` 下 **5 份**全部改名 + 重生成。**`docs/BREAKING-CHANGES.md`：✅ 需要（甲）** —— 签名变 = 破坏性变更，现有体例为 `## B-N｜…`（已用到 `B-7`）⇒ 需新增一条。
- **版本提升（0.2.0 → 0.3.0）：✅ 需要（甲）** —— 依据 `include/XF/XF.h:49-51`：「本 minor 起恢复『只增不改』：0.2.0 之后的签名变更仍须走『**提升 minor + 接口评审**』；**不得**就地改签名。」⇒ 落点 = `XF.h:51`（2→3）**与** `CMakeLists.txt:41`（现为 1 ⇒ 既存漂移，见 §8 风险 4）。
- **方案乙**：ABI 基线**仍会漂移**（新增 `FN`/`P` 条目）⇒ 仍需重基线，但为**追加式**、**文件名可不动** ⇒ **不需** `BREAKING-CHANGES.md`、**不需**提 minor（前提：旧入口语义不变）。

---

## 6. ⑤ 族参数取值域（`XF_ELEM_*` 全集与语义）

⚠ **实测更正派工描述**：族枚举**不在** `include/XF/Elem/*.h`（那两头的枚举是 `XfEvalItem`，`Eval.h:108-110`，语义为「求值项」），而在 **`include/XF/Mesh/Mesh.h:99-123`**。

**`XfElemType` 全集（`Mesh.h:99-123`，23 个成员，`[STABLE]`；注释原文即语义）**

| 值 | 成员 | 语义（头注释原文摘要） | 值 | 成员 | 语义 | 值 | 成员 | 语义 |
|---|---|---|---|---|---|---|---|---|
| 0 | `XF_ELEM_POINT` | 点（质量点/热容节点） | 8 | `XF_ELEM_HEX8` | 八节点六面体 | 16 | `XF_ELEM_SHELL4` | 四节点壳/膜 |
| 1 | `XF_ELEM_LINE` | 杆/梁/桁架（二节点，1D） | 9 | `XF_ELEM_HEX20` | 二十节点二次六面体 | 17 | `XF_ELEM_SHELL6` | 六节点二次壳 |
| 2 | `XF_ELEM_TRI2` | 二节点三角形（接触面/流体面） | 10 | `XF_ELEM_PENTA6` | 六节点五面体 | 18 | `XF_ELEM_SHELL8` | 八节点二次壳 |
| 3 | `XF_ELEM_TRI3` | 三节点三角形 | 11 | `XF_ELEM_PENTA15` | 十五节点二次五面体 | 19 | `XF_ELEM_VOICE8` | 八节点六面体声单元（声固耦合） |
| 4 | `XF_ELEM_QUAD4` | 四节点四边形 | 12 | `XF_ELEM_PYRAM5` | 五节点金字塔 | 20 | `XF_ELEM_LAYER4` | 四节点叠层单元（复合壳/超单元） |
| 5 | `XF_ELEM_QUAD8` | 八节点二次四边形 | 13 | `XF_ELEM_WEDGE6` | 六节点楔形 | 21 | `XF_ELEM_PENTA6L` | 六节点楔形，**层状**（层间可分裂） |
| 6 | `XF_ELEM_TET4` | 四节点四面体 | 14 | `XF_ELEM_WEDGE15` | 十五节点二次楔形 | 22 | `XF_ELEM_HEX8L` | 八节点六面体，**层状**（层间可分裂） |
| 7 | `XF_ELEM_TET10` | 十节点二次四面体 | 15 | `XF_ELEM_SHELL3` | 三节点壳/膜（1D 厚度离散） | — | — | — |

**已有配套件**：`XfElem_AskInfo(XfElemType type, XfElemInfo* info)`（`Mesh.h:151`）⇒ 出参 `XfElemInfo`（`Mesh.h:130-138+`）含
`elemType` / **`nodeNums`（每单元节点数）** / `dim` / `isSolid` / `isLayered` / `isShell` / `order` / `gpNums`
⇒ ★ **族 ⇒ 每单元节点数 的映射已经是公共可查的**（`XfElem_AskInfo`）；另 `XF_ELEM_MAX_NODE = 24`（`Mesh.h:159`，**属 ABI**：绑定 `XfElemPoint` 定长数组维度）。

**候选集（★ 不替负责人拍板；每个候选写代价）**

| 候选 | 族参数类型 | 取值域 | 优点 | 代价 |
|---|---|---|---|---|
| **候选 I：复用 `XfElemType`** | `XfElemType`（已冻结公共枚举） | 23 个形状级成员（+ 计划中的 `XF_ELEM_BEAM2 = 23`，`queue.json:7388`） | ① **零新增公共枚举**；② 与 `XfElem_AskInfo(XfElemType,…)`（`Mesh.h:151`）**同类型** ⇒ 无转换层；③ `nodeNums` 由 `XfElem_AskInfo` **唯一确定** ⇒ 连接表长度**可派生** | ① 形状级 ≠ 拓扑族：TET4/TET10、TRI2/TRI3、SHELL4/LAYER4 **拓扑同族但形状不同** ⇒ 框架仍需「形状→拓扑族」映射表（落位：新决策）；② 枚举成员会随元素族扩张（`XF_ELEM_BEAM2` 已排期）⇒ 任何按值分派处**必须**有 `default` 兜底；③ **仍不可表达多族网格**（一网格一族，`elem_beam_contract_proposal.md:102` 已记） |
| **候选 II：新增拓扑族枚举** | 新公共枚举（如 `XfElemFamily`） | 约 11–13 个拓扑族（POINT/LINE/TRI/QUAD/TET/HEX/PENTA/PYRAMID/WEDGE/SHELL/VOICE/LAYER） | ① 语义**就是**族模板所需（面模板/退化判定/分派）；② 与形状枚举**解耦** ⇒ 形状枚举扩张不影响族枚举；③ 混合族网格在语法上可表达（数组化） | ① **新增公共面** ⇒ 走接口先行（`txt/XF/22` 批次台账）+ **新头落位决策**；② **节点数不唯一**（TET 族含 TET4=4 / TET10=10）⇒ ★ **必须另加长度参数**（见 §7）；③ 追加枚举成员进 ABI（`BREAKING-CHANGES.md` `B-7` 记录「公共枚举进 ABI」）⇒ 基线追加条目；④ 调用方要自己负责「形状→族」映射 |
| **候选 III（形状+长度解耦，长度侧的解法）** | 族参数取 `XfElemType`，**长度另给** | — | 把「族」与「长度」彻底解耦 ⇒ 长度**不依赖**族的粒度 ⇒ 不必等族口径定案即可先给长度 | ① 两参数冗余（长度可由候选 I 派生）⇒ 自洽性要另设校验；② 调用方传错「族↔长度」组合时 ⇒ 需要明确错误码口径 |

---

## 7. ⑥ 两个独立缺口的区分（★ 结论句）

**实测事实**

- **缺口 1（族不可知）**：`src/Mesh/Mesh/MeshCore.cpp:200` ⇒ `mi.nodeNumsPerElem = 0;  // **未知**（冻结签名未给族参数 ⇒ 不推断）`；文件头 `:15-19` ⇒ 「**既无单元族参数、也无数组长度参数** ⇒ **族不可推断**（TET4/QUAD4 同 4 节点、PENTA6/WEDGE6 同 6 ⇒ 按节点数反推必然歧义）⇒ **连接表长度不可知** ⇒ 本批**既不读也不拷**它（读它 = 越界读 = UB）⇒ 只**借用**调用方指针」。
- **缺口 2（连接表长度不可知）**：`src/Mesh/Mesh/MeshCore.cpp:197` ⇒ `mi.elems = elems;  // **借用**（本批不解引用 · 见文件头注「连接表的处理」）`。
- **公共头的对应承诺**：`include/XF/Mesh/Mesh.h:192-193` 的 `@param[in] elems` 直接引用了**签名里不存在的** `nodeNumsPerElem`；`:195-196` 的 `@return` 承诺**四项校验**：`XF_BAD_PARAM`（长度不符 / 索引越界 / 重合节点）· `XF_MESH_DEGENERATE`（退化单元）· `XF_MESH_NON_MANIFOLD`（非流形）。
- **同批佐证**：`tests/CMakeLists.txt:101-102` ⇒「`XfMesh_Create` 的**四项链族相关校验**（索引越界 / 长度不符 / 退化单元 / 非流形）在本批**不可判定** —— 冻结签名无单元族参数 ⇒ 连接表长度不可知」。

**两者的逻辑关系（为什么「加族参数」不能单独关掉两个缺口）**

1. **族 ⇒ 长度，只有在「节点数唯一的取值粒度」下才成立**：若族参数取**形状级**（候选 I，`XfElemType`），则 `nodeNums` 由 `XfElem_AskInfo` **唯一确定** ⇒ 长度 = `nodeNums × elemNums` **可派生** ⇒ 缺口 2「可派生地」关闭，但**「长度不符」只能作内部一致性检查**（API 只收到指针，**无法校验调用方缓冲区大小** ⇒ 该项承诺在语义上被掏空为「按派生长度遍历，不越界」）。
2. **若族参数取拓扑族级（候选 II）**，`nodeNums` **不唯一**（TET4=4 / TET10=10 同族）⇒ 长度**不可派生** ⇒ ★ **必须另加显式长度参数** ⇒ 缺口 2 仍是独立缺口。
3. **反方向亦不成立**：只给长度不给族 ⇒ 长度可知但**族模板（面模板 / 退化判定 / 按族分派）仍不可判定** ⇒ 退化单元（`XF_MESH_DEGENERATE`）与非流形（`XF_MESH_NON_MANIFOLD`）两项承诺**仍不可兑现**。

> ★★ **结论句**：**「加族参数」与「拿到连接表长度」是两个独立缺口** —— 在拓扑族级取值下二者必须**同时**解决；而在形状级取值下，长度虽可派生，**「长度不符 ⇒ `XF_BAD_PARAM`」仍无法对调用方缓冲区成立** ⇒ ⇒ **方案甲与方案乙都必须同时解决「族」与「长度」两项，才算兑现 `Mesh.h:195-196` 承诺的四项校验（长度不符 / 索引越界 / 退化单元 / 非流形）；只加族参数、不带长度（或以「长度由族派生」含糊带过）⇒ 不完整。**
>
> （与既有登记一致：`docs/DEFECTS/evidence/public_face_batches.md:399` 「§2.5 的 `XfMesh_Create` 多族模型**必须同时带上「单元族参数」与「连接表长度」**」、`:438`「须**同时**带单元族参数与连接表长度 ⇒ 四项校验兑现 ⇒ G-05-12 消零」；`docs/DEFECTS/D-10-dense-rulings.md:5248`（裁定 245 之**裁定 ⑥⑤**）「族参数若最终走『每网格一族 + 连接表长度』⇒ `XfMesh_Create` 的**冻结签名会变** ⇒ ⇒ **ABI 破坏性变更** ⇒ ⇒ 须走 `ELEM-BEAM-CONTRACT-BATCH` 的**安静窗口 + 重基线**」。）

---

## 8. ⑦ 数字三件套（来源 · 范围口径 · 复算命令）

| 数字 | 值 | （a）来源 | （b）范围口径 | （c）复算命令 |
|---|---|---|---|---|
| 词边界出现总数 | **117** | `build/callers/01_scan.py`（本次实测） | 工作树 HEAD；`src/ tests/ tools/ include/XF/ txt/XF/ docs/` 六区；排除 `build/`、`.git/`、**本文件自身**；**每出现一条计一次**（同行多次分别计）⇒ 分布于 **112 个不同行**、**29 个文件**（原始子串口径：140 处 / 30 文件；`cov_anchor_remap.md` 的 3 处全为非词边界变体 ⇒ 只进 §3.3） | `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/callers/01_scan.py'` → `TOTAL_OCCURRENCES=117` / `FILES_TOUCHED=30` |
| 独立复核（GNU grep） | **117 处 / 112 行** | GNU grep（**与本扫描不同的实现**） | 同上口径（`-w` 词边界、`-o` 计出现；行数用 `grep -c`；**排除项只按文件名过滤**） | `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && grep -rn -w -o --include=* "XfMesh_Create" src tests tools include txt docs \| grep -v "^[^:]*mesh_create_callers\.md:" \| wc -l'` → `117`；去掉 `-o` ⇒ `112` 行 |
| 涉及文件数 | **29**（词边界）/ **30**（原始子串） | 同上 | 词边界口径 29 个；差出的 1 个 = `docs/DEFECTS/evidence/cov_anchor_remap.md`（3 处**全是**非词边界变体） | 同上 → `FILES_TOUCHED=30`（原始子串口径） |
| 真实调用点 | **18** | 同上（分类判据见 §1） | 同上；**仅**代码区、表达式位置的调用 | 同上 → `BY_KIND=…C:18…`；明细见 `build/callers/01_scan.tsv`（kind=`C`） |
| 定义 / 声明 / ABI 基线条目 | **1 / 1 / 2** | 同上 | 定义 = `src/**`；声明 = 公共头；ABI 基线条目 = `docs/ABI/*.txt` | 同上 → `BY_KIND=…D:1…S:1…A:2…` |
| 散文提及 | **95** | 同上 | 同上；含注释/文档/队列/正本 | 同上 → `BY_KIND=…P:95…` |
| 非词边界出现 | **23** | `build/callers/04_variant.py` | 同上；更长标识符内含本名 | `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/callers/04_variant.py'` → `VARIANT_HITS=23` |
| `XfMesh_CreateEx` 代码出现 | **0** | 同上 | `src/ tests/ tools/ include/XF/` 四区 | 同上（`XfMesh_CreateEx` 仅出现在 `queue.json:7826/7844/7845` 与 `D-10:5264`，皆散文） |
| 辅助封装扇入 | `BuildTet` **19** + `BuildCube` **6** = **25** | `grep` 直读 `tests/` | `tests/**` 内 `BuildTet(`/`BuildCube(` 的**调用**行 | `grep -rn -e 'BuildTet(' -e 'BuildCube(' tests/`（含 2 处定义 ⇒ 调用处 25） |
| `XF_ELEM_*` 成员数 | **23** | `include/XF/Mesh/Mesh.h:99-123` 直读 | `XfElemType` 枚举体 | `grep -n 'XF_ELEM_[A-Z0-9]* *=' include/XF/Mesh/Mesh.h` |
| `XF_ELEM_MAX_NODE` | **24** | `include/XF/Mesh/Mesh.h:159` | 宏定义 | `grep -n 'XF_ELEM_MAX_NODE' include/XF/Mesh/Mesh.h` |
| `docs/ABI/` 基线份数 | **5** | glob 实测 | `docs/ABI/*` ⇒ `XF_0.2.0-{abi,abi-ptr,family-name,handle-outdepth,typedef-prose}.txt` | `ls docs/ABI/` |
| ★ **交付物守恒自检** | **ok** | `build/callers/09_selfcheck.py` | 把本文件的**每个矩阵计数**、**分组行的算术**、**分区表**、**§3.1 调用点行号集合**逐项 ↔ `01_scan.tsv` 比对 | `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/callers/09_selfcheck.py'` → `SELFCHECK_RC=0`（`MATRIX_ROWS=ok ZONE_ROWS=ok CALLS_LINESET=ok`） |

⚠ **量具自检记录**：① 本仓 Windows 侧 `python`/`python3` 为 Store 占位程序 ⇒ 全部走 WSL；② `wsl -e bash -lc` 会吞空格/花括号 ⇒ **全部复杂逻辑落成 `build/callers/*.py` 文件再执行**，禁内联 `python3 -c`；
③ **分类器迭代 3 版（每版都有独立缺陷，已逐版修正）**：v1 按「单行」做括号配对 ⇒ 参数表跨行时判 `unbalanced`，把**定义/声明误判为 B**；v2 改为整文件代码流配对，但**只在掩码上找出现** ⇒ 掩码把注释抹成空格 ⇒ **漏掉代码文件里的散文提及**；v3 改为「**在原文找出现、在掩码上判代码区**」⇒ 正确。
④ ★ **独立复核（两套不同实现互相印证）**：Python 扫描（`01_scan.py`）读数 **117 处 / 112 行 / 29 文件**；GNU `grep -w -o` 读数 **117 处**（`grep -c` 口径 = **112 行**）⇒ **完全一致** ⇒ 分类前的「出现计数」有两个独立实现背书。
⑤ ★ **两处量具陷阱（已实测并修正，记录在此以免下次重踩）**：
  - ⛔ **自指污染**：本文件自身含本名 ⇒ 首轮 GNU `grep` 读数为 **138 处 / 31 文件**，比基线多 21 处 / 1 文件 ⇒ **差额恰为本文件自身** ⇒ ⇒ **复算必须排除本文件**（已写死 `SELF_EXCLUDE`）。
  - ⛔ **`grep -v` 过滤过宽**：`grep -v "mesh_create_callers.md"` 过滤的是**整行内容** ⇒ 把 `queue.json:7844`（`acceptCriteria`）与 `:7845`（`notes`）两行**内容里引用本文件路径**的命中行也一并滤掉 ⇒ 行数读数被少算 2（**112 → 110**）⇒ ⇒ **过滤应只作用于文件名**（`grep -v "^[^:]*mesh_create_callers\.md:"`）⇒ 该写法读数 = **112 行** ✓ 与 `grep -c` 与本扫描一致。
  - ⚠ **工具侧漏报**：桌面 `grep` 工具首次读数**漏了 `docs/DEFECTS/D-10-dense-rulings.md`（23 处）** ⇒ 其「117 处 / 29 文件」是**子串口径且少一个文件** ⇒ 与本扫描的 117 **巧合相等、并非独立印证** ⇒ ⇒ **独立复核以 §8 表中的 GNU grep 命令为准**（含 D-10）。
⑥ **分类器曾把 `return XfMesh_Create(...)` 误判为「声明」**（`return` 形似类型记号）⇒ 已加 C++ 关键字排除 ⇒ 真实调用点由 16 修正为 **18**（修正前后 GNU grep 的「出现计数」不变 ⇒ 不影响 §8 的交叉印证）。

---

## 9. ⑧ 反向风险（逐条）

1. ★ **调用点 100% 集中在测试夹具 ⇒ 「改签名的工作量」几乎全在测试侧**：`src/**` 调用点 = **0** ⇒ 生产代码改动面只有定义 1 处 ⇒ **代价基数 18 看起来小，但它全是测试** ⇒ 实际工作量落在「改 18 处调用 + 让它们仍能表达四项校验」上，**不能按「源码改动小」理解**。
2. ★ **16/18 调用点嵌在 `XF_ASSERT_ST(...)` 宏实参内** ⇒ 宏**本身不用改**（`tests/Framework/Assert.h:173` 取 2 参），但每处都要在宏实参内插第 7 参 ⇒ **逐处编辑、行变长** ⇒ 与「一次性加个夹具默认值」的收益相反 ⇒ 误以为「宏包装 ⇒ 只改 1 处」会严重低估。
3. ★ **辅助封装扇入 25 处**：若为减少改动而把 16 处改成走 `BuildTet`/`BuildCube`，则 `BuildTet`/`BuildCube` 的**间接扇入 25 处**全部要跟着重新确认族 ⇒ **改动面从 18 涨到 18+25** ⇒ 反向优化会放大代价。
4. ★ **版本三元组当前已漂移**：`include/XF/XF.h:51` = `XF_VERSION_MINOR 2`（⇒ 0.2.0）而 `CMakeLists.txt:41` = `set(XF_VERSION_MINOR 1)`（⇒ 0.1.0）⇒ **「0.2.0 → 0.3.0」这个提升要在两处落、且两处当前不一致** ⇒ 提 minor 这一步本身**不是一行改动**。（该漂移**已被登记**：`docs/DEFECTS/evidence/public_face_batches.md:61`「⑨（未提及）版本三元组『三处一致』——**当前不成立**」+ `:437`；`docs/DEFECTS/evidence/mesh_core_stat.md:156-157` 记两处读数。）
5. **散文提及 95 处改起来无害，但会触发锚点/漂移类门禁** ⇒ 改签名批若只改代码不同步散文 ⇒ `xref_anchor` / `prose_matrix_check` 类门禁可能判红 ⇒ 散文面**不是**「可忽略的 95」，而是**同批工作量**（其中公共头 4 处 + 实现 4 处 + 测试 4 处最关键）。
6. **方案乙的「非破坏」判定有前提**：若 `XfMesh_Create`（6 参）**保留且语义不变** ⇒ 非破坏；若要求旧入口也兑现四项校验 ⇒ 旧入口必须拿到族 ⇒ **只能靠「按节点数猜族」⇒ 必然歧义（TET4/QUAD4 同 4、PENTA6/WEDGE6 同 6）⇒ 不可行** ⇒ 乙**无法**在旧签名上兑现承诺 ⇒ 旧入口的 `Mesh.h:195-196` 散文必须**收窄**（或另立散文说明）⇒ **乙同样要动公共面散文** ⇒ 破坏性判定需负责人明确定口径。
7. **方案乙的「0 处调用点改动」有前提**：现有 18 处若要**验证新能力**（族/长度 ⇒ 四项校验）⇒ 必须**新增**用例（当前 0 条）⇒ 乙的工作量从「改 18」变成「**新增 N 条用例**」，N 未实测（取决于用例粒度）⇒ 不要把「0 处改动」读成「零工作量」。
8. **ABI 基线 5 份**：提 minor ⇒ **5 份改名 + 重生成**（文件名由版本派生）⇒ 改名/重生成**必须同批**（`public_face_batches.md:256-258`）；其中 `handle-outdepth.txt:84` 的 `P` 行**内容不变**，但方案乙会**新增一行** ⇒ 3 份未含本名的基线（`abi-ptr`/`family-name`/`typedef-prose`）是否漂移**取决于各自采集范围，本次未测** ⇒ 不下结论。
9. **族枚举取值域会漂**：`XF_ELEM_BEAM2 = 23` 已在 `queue.json:7388` 排期 ⇒ 族参数若取 `XfElemType` ⇒ 取值域随元素族扩张 ⇒ **按族分派处必须有 `default` 兜底**，否则新增族 ⇒ 静默走错分支。
10. **本件自身的时效**：所有计数绑定**当前工作树 HEAD** ⇒ 若同期有他人改动 `src/`、`tests/`、`include/` ⇒ 复算命令的读数会变 ⇒ 收口前须**重跑 §8 的复算命令**核对（本文档的复算脚本在 `build/callers/`，属**未入库的临时产物** ⇒ 复算需先从本件 §1/§8 的口径重建，或由负责人决定是否入库）。

---

## 10. 未决问题（交负责人裁定，本件不代裁）

1. **族参数的取值粒度**：形状级（候选 I，`XfElemType`，23 成员，零新增公共面）vs 拓扑族级（候选 II，新公共枚举 + 新头落位）？⇒ ★ **此问直接决定「长度是否必须另加显式参数」**（§7 第 1/2 点）。
2. **方案乙的破坏性口径**：`XfMesh_Create`（6 参）保留原语义（⇒ 非破坏、不提 minor）还是收窄散文（⇒ 公共面散文变）？⇒ 决定乙是否真的「零破坏」。
3. **版本漂移的顺带处置**：`CMakeLists.txt:41`（1）是否在本批一并对齐到 3？（`public_face_batches.md:437` 已把它列为「既存缺陷，须新登记」）？　**④** **ABI 基线改名范围**：提 minor ⇒ 5 份全改名（含 3 份不含本名的）？还是只改内容漂移的 2 份？　**⑤** **是否把本件的复算脚本入库**（`build/callers/*.py` 目前是临时产物 ⇒ 下次复算需按 §1/§8 口径重建，或由负责人决定是否入库）。

---

## 11. 交付自检（常规档门禁，禁 `--strict`）

**实测读数（2026-10-24，WSL 侧；命令均以 `cd /mnt/e/MiniMax/XF && python3 tools/…` 执行）**
★ 五道门禁的 rc 由 `wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && bash build/callers/10_gates.sh'` 一并打印（脚本逐门 `run` 并回显 `GATE <名> RC=<rc>`）⇒ **可逐字重放**。

| 门禁 | 命令（WSL） | 实测读数 |
|---|---|---|
| G3 静态检查 | `python3 tools/lint.py --root .` | `lint: 扫描 265 文件，发现 0 处` ⇒ **rc=0** |
| 编码检查 | `python3 tools/enccheck.py --root .` | `enccheck: 扫描 473 个文本文件，发现 0 处（替换字符 0 · 非 UTF-8 0）` ⇒ **rc=0** |
| 盒式头检查 | `python3 tools/plancheck.py --root .` | `plancheck: 扫描 223 文件，发现 0 处` ⇒ **rc=0** |
| 队列完整性 | `python3 tools/dispatch.py --check` | `dispatch: 队列 295 项 … 队列校验通过` ⇒ **rc=0** |
| 散文矩阵 | `python3 tools/prose_matrix_check.py --root .` | `prose_matrix_check: 发现 313 处差异（PM001 0、PM002 11、PM003 0、PM004 302）` ⇒ **rc=0**（常规档不判红） |

⚠ **自证（防「全绿无信息量」）**：散文矩阵那 313 处差异**与本件无关** ⇒ 把本文件临时移出 `docs/` 后复跑，读数**逐字相同**（313）⇒ ⇒ 本件**新增 0 处**散文矩阵差异。
⚠ **数字时效**：以上读数绑定**本次工作树**；门禁口径以工具自身输出为准（**以实测为准**）。
