# 公共面待落变更 · 批次编排盘点（只读盘点件）

> **身份**：XF 仓库的**只读盘点件**（组员交稿）⇒ **本文件不落地任何公共面变更**，
> 只回答「**下一批落什么、落多大、谁先谁后**」。
> **日期**：2026-10-23　**基线 commit**：`181bc97`（`master`）＋ **工作树在途改动**
> （负责人已落**裁定 228**：`docs/DEFECTS/D-10-dense-rulings.md` / `txt/XF/05_...md`（G-05-12）/
> `src/Mesh/Mesh/**` / `tests/Unit/Mesh/**` · **未提交** ⇒ 本件的行号引用对应**在途状态**）
> **产出者**：组员 `worker`（受派工 brief 约束：只读；唯一写面 = 本文件）
> **权威条目清单**：由负责人在派工 brief 中给定（**10 条**）⇒ 本件**不增删条目**；
> 盘点过程中发现的**额外事实**一律写在 §1.3「与派工描述不符」与各条目的「⚠ 实测补充」里，
> **不自行扩条目**。
> **落位**：`docs/DEFECTS/evidence/public_face_batches.md` ⇒ ⚠ **尚未登记进
> `docs/DEFECTS/evidence/README.md`**（该登记需另一写面，本单无权写 ⇒ 留给负责人）。

---

## 0. 为什么这份盘点存在

公共头（`include/XF/**`）是**冻结契约**：改动 = ABI 破坏性变更，必须与
**ABI 快照重基线**、`docs/BREAKING-CHANGES.md` 公告、**版本号提升**同批原子落地。
落地要求「**无人构建的安静窗口**」——本机是共享 WSL2（load 常在 30~78）⇒
**安静窗口稀缺** ⇒ 必须把所有待落的公共面变更**聚成尽可能少的批次**，一次窗口全部落完。

⇒ 本件的唯一用途：**决定批次分组与批间依赖**。它**不是**实施单。

---

## 1. 实测基线

### 1.1 公共面与基线的当前状态（实测）

| 项 | 实测值 | 复算命令 |
|---|---|---|
| 公共头总数（`include/XF/**/*.h`） | **69** | `find include/XF -name '*.h' \| wc -l` |
| `include/XF/Solver/` 头数 | **17** | `ls include/XF/Solver/*.h \| wc -l` |
| `docs/ABI/` 基线份数 | **5**（`abi` / `abi-ptr` / `family-name` / `handle-outdepth` / `typedef-prose`） | `ls docs/ABI/` |
| `docs/ABI/XF_0.2.0-abi.txt` | **2688 行 / 450 `FN` / 501 `EN` / 1262 `FL` / 67 个头段** | 见 §6 复算命令 ③ |
| 含「失败矩阵」块的头 | **49**（无块 **20**） | 见 §6 复算命令 ④ |
| 版本三元组 | `include/XF/XF.h:39-53` = **0.2.0**；`CMakeLists.txt:40-42` = **0.1.0** ⇒ **两处不一致** | 见 §6 复算命令 ⑤ |

### 1.2 与「四份基线」口径的修正

派工 brief 与队列 `DOC-MEM-RESETPEAK-PROSE` 判据 ④ 均称「4 份基线」/「5 个快照」。
**实测 `docs/ABI/` 下是 5 份**（`XF_0.2.0-abi.txt` / `-abi-ptr.txt` / `-family-name.txt` /
`-handle-outdepth.txt` / `-typedef-prose.txt`）。
⇒ 本件对 **5 份**逐份回答；`family-name` 是**第 5 份**（派工 brief 未列）。
⚠ **第 5 份在版本号提升时同样必须改名**（路径由版本宏派生，见 §1.3 ⑨）。

### 1.3 ⚠ 与派工描述不符之处（**实测优先**）

| # | 派工/队列说法 | **实测事实** | 复算 |
|---|---|---|---|
| ① | 「按**裁定 179** 六簇结构」 | **裁定 179 是「ABI 采集口径 rev2 落地后的剩余缺口复审」**（`docs/DEFECTS/D-10-dense-rulings.md:3620`）⇒ **六簇结构出自裁定 180 ④**（同文件 `:3667-3674`） | grep 裁定 179 / 180 |
| ② | 「扇出实测 17（登记写 16）」 | **17 属实**；但**裁定 180 ④ 的簇表只列 16 头** ⇒ 漏的是 **`CycleSpectrum.h`** ⇒ 六簇方案**须补一个归属** | `ls include/XF/Solver/` |
| ③ | 「127 条 include 语句」 | **实测 138 条**（引号形态 138 / 尖括号形态 0）＝ `include/` 16 + `src/` 51 + `tests/` 48 + `tools/` 7 + `docs/` 16 | 见 §6 命令 ⑥-A |
| ④ | 「276 处文档 `path:line` 锚点」 | **实测 295 处**（`docs/` 293 + `txt/` 2） | 见 §6 命令 ⑥-B |
| ⑤ | 「1458 处路径提及」 | **实测 1922 处**（`docs/` 1735 + `txt/` 13 + `include/` 22 + `src/` 68 + `tests/` 66 + `tools/` 18）⇒ 队列口径（1448+10）与实测口径不同，**本件采用实测** | 见 §6 命令 ⑥-C |
| ⑥ | 「4 份 ABI 基线共 46 行」 | 行数 **46 属实**（`abi` 17 + `abi-ptr` 12 + `handle-outdepth` 15 + `typedef-prose` 2 + `family-name` 0），但分布是 **5 份** | 见 §6 命令 ⑥-D |
| ⑦ | `Quality.h:198/217/237`「**只承诺** `XF_MESH_DEGENERATE`」 | **三处都同时承诺 `XF_BAD_PARAM` + `XF_MESH_DEGENERATE`**（两个码）⇒ 真正**缺**的是 **`XF_MESH_NON_MANIFOLD`**（`include/XF/Core/Status.h:136`，MESH 段 4 号码）⇒ 另：`Quality.h:178`（`XfMesh_ElemQuality`）与 `:256`（`XfMesh_AskNegativeJacobian`）**连 `DEGENERATE` 都不承诺** ⇒ **族内三档不一致** | 见 §6 命令 ⑦ |
| ⑧ | （未提及）`failmatrix.py:133-134` 头注「61 个公共头里 28 个」无矩阵块 | **已过期**：实测 **69** 个公共头、**49** 个有块、**20** 个无块 | 见 §6 命令 ④ |
| ⑨ | （未提及）版本三元组「三处一致」 | **当前不成立**：`CMakeLists.txt:41` = `set(XF_VERSION_MINOR 1)`，而 `include/XF/XF.h:51` = `#define XF_VERSION_MINOR 2` ⇒ CMake 工程版本 **0.1.0**、库报告 **0.2.0**。`CMakeLists.txt:39` 注释称「由 tests 断言对账」，但**该断言不存在**（`tests/Unit/TestCore.cpp:361-365` 只把运行时 `XfVersion_Ask` 对 `XF.h` 宏自证 ⇒ 恒过） | 见 §6 命令 ⑤ |
| ⑩ | 「`XF.h` 的 3 个入口 G11 看不见」 | **属实且需补一句**：`include/XF/XF.h` 不在 `tools/gen_stub.py:65-68` 的 `LAYERS`（13 层目录）内 ⇒ `gen_stub.py:977-980` 跳过它 ⇒ G11 看不见；但**这 3 个入口在 ABI 基线里**（`docs/ABI/XF_0.2.0-abi.txt:2685-2688`：`FN void XfVersion_Ask(...)` / `FN int32_t XfAbi_Version(void)` / `FN const char* XfBuild_Ask(void);`）⇒ 缺口是「**G11 覆盖缺口**」，**不是**「ABI 覆盖缺口」 | grep 基线 § ⑥ |
| ⑪ | item 1「三处散文」/ 队列标题「三处」、裁定 223 ④「五处」 | **实测 6 处散文位点 + 1 条待增变更记录**（逐条见 §2.1）⇒ 「三」「五」两个数**都不是 6** | 见 §2.1 |
| ⑫ | item 10「`05 篇 G-05-12` 要**新增一行**」 | **已落**（**工作树在途 · 未提交**）：`txt/XF/05_网格与离散化设计.md:1191` 已有 **G-05-12** 行（新增行）⇒ 对应 `docs/DEFECTS/D-10-dense-rulings.md` 的新增**裁定 228 ②** ⇒ ⇒ **本条不再是「待落项」**，而是**已就位的前置条件**（它反过来约束 §2.5） | `git diff -- txt/XF/05_*.md` |
| ⑬ | item 9「G11 看不见它的 **3 个入口**」 | **低估**：裁定 228 ④ 实测 G11 盲区 = **6 个公共入口**，**两个不同根因**：① **伞头盲区 3 个**（`include/XF/XF.h`：`XfVersion_Ask` / `XfAbi_Version` / `XfBuild_Ask`）＋ ② **`split_statements()` 预处理指令边界盲区 3 个**（`include/XF/Core/Diag.h:95` `XfDiag_FillText` · `include/XF/Core/Diag.h:205` `XfDiag_AssertFail` · `include/XF/Core/Status.h:273` `XfStatus_Segment`）⇒ ② 已由**新队列项 `GATE-GENSTUB-PPD-BOUNDARY`** 承接（已派工） | grep「裁定 228 ④」 |
| ⑭ | item 4 的前置「`S2-MESH-CORE` 落地」 | **已落**（工作树在途 · 未提交）：`src/Mesh/Mesh/{MeshCore,MeshQuery,MeshDof}.cpp` + `MeshInternal.h`（新建）+ `tests/Unit/Mesh/TestMesh.cpp`（135 断言 / 4 项 PENDING）⇒ ⇒ **§2.2 的实现回填点现已确指** `src/Mesh/Mesh/MeshInternal.h:51-52` | `git status --porcelain` |

---

## 2. 逐条目卡片

> 每张卡片给出：**确切文件路径** / **变更类型** / **ABI 影响（5 份基线逐份）** /
> **破坏性等级** / **写面归属** / **依赖** / **可否同批**。
> 变更类型：① 公共头散文（不改 ABI）② 公共头签名/枚举/结构体（改 ABI）③ 正本登记 ④ 工具/测试接线。

### 2.1 `DOC-MEM-RESETPEAK-PROSE` — 堆计量散文订正

- **涉及文件（实测）**：
  - `include/XF/Core/Mem.h` — 唯一写面（队列 `owns` 与实测一致）
  - 只读参照（不写）：`src/Core/Service/Mem.cpp`（rev4 · 尺寸前缀 + 对称递减）、
    `docs/DEFECTS/evidence/mem_live_bytes_proposal.md`、`docs/DEFECTS/D-10-dense-rulings.md`（裁定 212 / 214 / 216 / 220 / 223 段）
- **实测：散文已漂移的位点 = 6 处 + 1 条待增变更记录**

  | # | 位置 | 现状措辞 | 实现事实（`src/Core/Service/Mem.cpp` rev4） | 动作 |
  |---|---|---|---|---|
  | 1 | `Mem.h:113` `@param[out] liveBytes` | 「**累计分配字节**——⚠ **不是**「当前存活字节」」 | `NoteFree` 对称递减（`Mem.cpp:308-324`）+ 尺寸前缀（`:404-447`）⇒ **真·存活字节** | 改写 |
  | 2 | `Mem.h:114-116` `@param[out] peakBytes` | 「累计分配字节的峰值…**通常恒等于** `liveBytes`；`XfMem_ResetPeak` 复位后**从 0 重新爬升**」 | `g_peakBytes` 是**存活字节的高水位**（只在 `NoteAlloc` 前进，`:289-299`）；复位后**下一次分配即弹回当前存活值**，非「从 0 爬升」 | 改写 |
  | 3 | `Mem.h:117` `@param[out] allocNums` | 「**累计分配次数**」 | 口径 = **向宿主要内存的次数**（arena 载荷分配不经此路；尺寸前缀**不**另计） | 改写 |
  | 4 | `Mem.h:118` `@note` | 「峰值只增不减，`XF_Mem_ResetPeak` 可复位」 | 方向正确，但须补「复位后 `peak < live` 是**合法**读数」 | 补写 |
  | 5 | `Mem.h:119-125` `@warning` | 「`liveBytes` 的实际语义 = 进程启动以来**累计**分配的字节数…它**从不被复位**」＋「存活字节口径是**已知能力缺口**（须给释放接口带上尺寸 ⇒ 破坏性变更）」 | 前半**已错**；后半**已关闭**（尺寸前缀方案落地 ⇒ 裁定 223）⇒ 须**删去**已关闭的缺口段，保留并加强「**不得**当「峰值内存」引用（须用进程 RSS）」「**RSS ≥ liveBytes**（下界）」 | 改写 + 删段 |
  | 6 | `Mem.h:126-127` `@note 判据口径` | 「**不适合**回答「现在占了多少」（须用 RSS）」 | 现在**就是**「现在占多少」⇒ 该口径**已反** | 改写 |
  | + | `Mem.h:42-53` 变更记录 rev2 | rev2 记录的是**已失效**的旧语义 | 仓库纪律：**历史变更记录行不改写** ⇒ **新增 rev3** 条目（不改 rev2） | 增写 |

- **变更类型**：**①** 公共头散文（6 处 + 1 条变更记录）⇒ **零 ABI 贡献**
- **ABI 影响（5 份逐份）**：

  | 基线 | 是否需重基线 | 依据 |
  |---|---|---|
  | `XF_0.2.0-abi.txt` | **否** | `Mem.h` 段只有 12 `FN` + 7 `FL`（实测），改的都是 `@param`/`@note`/`@warning` 块注释 ⇒ 不进 `FN`/`FL`/`EN` 条目 |
  | `XF_0.2.0-abi-ptr.txt` | **否** | 记签名与指针深度 ⇒ 散文无关 |
  | `XF_0.2.0-handle-outdepth.txt` | **否** | 记句柄出参深度 ⇒ 散文无关 |
  | `XF_0.2.0-typedef-prose.txt` | **否** | 记**函数指针 typedef** 的 `@return` 码集合（`Mem.h` 段只有 `XfAllocFn` / `XfFreeFn`，实测 `:22-23`）⇒ 本单改的是 `XfMem_Stats` 的 `@param` ⇒ **不触碰** |
  | `XF_0.2.0-family-name.txt` | **否** | 记族名 ⇒ 散文无关 |
  ⇒ **5 份须逐字节不变 ⇒ 以 sha256 前后对比自证**（判据 ④ 要求）
- **破坏性等级**：**不破坏** ⇒ ❌ 不需 `docs/BREAKING-CHANGES.md` 公告；❌ 不需 `XF_VERSION_MINOR` 提升
- **写面归属**：`include/XF/Core/Mem.h`（独占）⇒ 与任何其他条目**无争用**
- **依赖**：**无前置**（实现 rev4 已在 `4f77946` 落地）⇒ 随时可落
- **可否同批**：**可与 §2.7 / §2.8 / §2.4 同窗**（写面不相交或同头同窗，见 §3）

### 2.2 `PUBLIC-FIELDSET-ENUM` — 冻结 `XfFieldSet` 枚举

- **涉及文件（实测）**：
  - `include/XF/Mesh/Mesh.h` — `XfMesh_DofMap(XfMesh mesh, int32_t fieldSet, XfDofMap* dofMap)`（`:258`）**签名改 `int32_t` → 枚举**
  - `include/XF/Field/Field.h` — `XfFieldLoc`（`:80-84`）/ `XfFieldSpec`（`:87-97`，实测 `FL`=9）**无场族字段**
  - 枚举的**落位头**待定：`include/XF/Field/Field.h` 内，或新建 `include/XF/Field/FieldSet.h`（**新头 ⇒ 新增 include 守卫 + 桩**）
  - 只读参照（不写）：`src/Mesh/Mesh/MeshInternal.h:51-52`（临时约定唯一处：`kFieldSetStructural = 1` / `kFieldSetThermal = 2`）、
    `src/Mesh/Mesh/MeshDof.cpp:58-66`（唯一消费者 `DofPerNode`）、`txt/XF/05_网格与离散化设计.md:380` 与 `:1181`（G-05-2）
  ⇒ ⚠ **这两个文件当前是负责人在途（未跟踪）文件** ⇒ ⇒ **回填那一处常量块应当搭网格批自己的提交**
  ⇒ ⇒ **不与公共面窗口叠加**（回填是 `src/` 改动 ⇒ 与公共头改同窗 ⇒ 构建窗口横跨两面 ⇒ 混合态）
- **变更类型**：**②** 公共头枚举新增（**只追加**）+ 可能的 **①**（`XfFieldSpec` 加场族字段 ⇒ 见下）＋ **④**（实现回填，**建议不在本批**）
- **⚠ 实测补充 ①（枚举值可零成本对齐）**：实现侧临时常量 **1 / 2** 与队列要求的「结构=1 / 温度=2」**逐值一致**
  ⇒ 冻结枚举取 `XF_FIELDSET_STRUCTURAL = 1` / `XF_FIELDSET_THERMAL = 2` ⇒ **实现零改动即可语义正确**
  ⇒ ⇒ **回填那一处常量块**（`src/Mesh/Mesh/MeshInternal.h:51-52`）是**纯改名**（`constexpr` → 枚举引用），
  **可挂到负责人的网格批**，⇒ **本条与负责人正在合的网格批解耦**。
- **⚠ 实测补充 ②（`XfFieldSpec` 的 `structSize` 是硬约束）**：`XfFieldSpec.structSize` 的契约是
  「**必须 == sizeof(XfFieldSpec)**」（`include/XF/Field/Field.h:88` + `:102`）
  ⇒ **给 `XfFieldSpec` 追加场族字段会让旧宿主（短 `structSize`）被 `XF_BAD_PARAM` 拒收**
  ⇒ ⚠ 而 §2.5（梁单元批）引入的是「**`structSize` 向前兼容**」判据（`structSize < sizeof` ⇒ 按自带长度截断）
  ⇒ ⇒ **若要在 `XfFieldSpec` 加场族字段，`XfFieldSpec` 的 `structSize` 规则必须与 §2.5 同批改成向前兼容**；
  **否则本条只冻结枚举、不动 `XfFieldSpec`**（推荐后者：面更小、风险更低）。
- **ABI 影响（5 份逐份）**：

  | 基线 | 是否需重基线 | 依据 |
  |---|---|---|
  | `XF_0.2.0-abi.txt` | **是** | ① `EN` 新增枚举成员 ⇒ ⚠ **实测规律**：`tools/abi.py` 的 `ENUM_RE` 按 `,` 切分枚举体 ⇒ **追加成员必然改写末位成员的 `EN` 条目文本**（非「只增不改」）② 若改 `XfMesh_DofMap` 签名 ⇒ `FN` 改写 |
  | `XF_0.2.0-abi-ptr.txt` | **是** | 签名改 `int32_t` → 枚举 ⇒ 指针深度登记可能变（按 §2.5 同批一并重基线） |
  | `XF_0.2.0-handle-outdepth.txt` | **是（随批）** | 同批任何公共头改动都应重基线（口径一致性） |
  | `XF_0.2.0-typedef-prose.txt` | **是（随批）** | 同上；本条**自身**不触发（无函数指针 typedef 改动） |
  | `XF_0.2.0-family-name.txt` | **是（随批）** | 同上；本条**自身**不触发 |
- **破坏性等级**：**新增枚举 + 改签名 ⇒ 破坏性** ⇒ ✅ 需 `docs/BREAKING-CHANGES.md` 公告；✅ 需 `XF_VERSION_MINOR` 提升
  （**与 §2.5 同批 ⇒ 合并为一次 0.2.0 → 0.3.0**）
- **写面归属**：`include/XF/Mesh/Mesh.h`、`include/XF/Field/`（含枚举落位头）、
  `docs/ABI/`（5 份）、`docs/BREAKING-CHANGES.md`
  ⚠ **队列 `owns` 只列了 `docs/ABI/XF_0.2.0-abi.txt` 一份 ⇒ 漏列 4 份基线 + `include/XF/Field/`**
- **依赖**：队列 `blockedBy = [ELEM-BEAM-CONTRACT-BATCH]`；实测**成立**（同窗内须**先于** §2.5 的
  「结构位移 + 转角」DOF 场族落地，因为场族枚举是后者的词汇表）
- **可否同批**：**必须与 §2.5 同批**（同写面 `Mesh.h` + 同一次 ABI 重基线 ⇒ 两次重基线会互相覆盖基线）

### 2.3 `SOLVER-HEADER-FANOUT` — `include/XF/Solver/` 分子目录

- **涉及文件（实测）**：
  - `include/XF/Solver/` 下 **17** 个头（逐个）：
    `Analysis.h`、`Convergence.h`、`Coupled.h`、`CoupledFault.h`、`CycleSpectrum.h`、`Explicit.h`、
    `Fatigue.h`、`FatigueCurve.h`、`Fault.h`、`FaultText.h`、`Fluid.h`、`Heat.h`、`LayerCtx.h`、
    `Nonlinear.h`、`Optimization.h`、`Spectral.h`、`Transient.h`
  - 目标结构（裁定 180 ④，`docs/DEFECTS/D-10-dense-rulings.md:3667-3674`）＝ 6 子目录 × ≤4 头：
    `core/`（`Analysis.h` `Convergence.h` `LayerCtx.h`）· `fault/`（`Fault.h` `FaultText.h`）·
    `algo/`（`Explicit.h` `Nonlinear.h` `Optimization.h` `Transient.h`）·
    `coupled/`（`Coupled.h` `CoupledFault.h`）· `physics/`（`Fluid.h` `Heat.h` `Spectral.h`）·
    `fatigue/`（`Fatigue.h` `FatigueCurve.h`）
    ⇒ ⚠ **该表只覆盖 16 头 ⇒ 漏 `CycleSpectrum.h`** ⇒ 建议归入 **`fatigue/`**（3 头，仍 ≤4 ⇒ 六簇结构不变）
  - `src/Solver/`（实现 + 5 个生成桩需重生成）、`src/CMakeLists.txt`（接线）
  - `docs/ABI/` **5 份**基线（含 `XF/Solver/` 的行：17 / 12 / 15 / 2 / 0 ＝ 46 行）
  - `docs/DEFECTS/evidence/family_name_list.md`（**生成物** ⇒ 须重生成）
  - `tests/**`（实测 `tests/` 下 `#include "XF/Solver/*.h"` **48** 处）
  - `docs/**`（实测 1735 处路径提及 + 293 处 `path:line` 锚点）、`txt/XF/**`（13 + 2）
  - `include/XF/{Runtime,IO,Post}/**`（跨层 include，计入上表 `include/` 16 处）
- **变更类型**：**②** 公共头**路径**变更（`XF/Solver/X.h` → `XF/Solver/<簇>/X.h`）＋ **④** 工具/测试接线
  ⇒ ⚠ **路径变更 = 破坏性**（下游 include 全要改）
- **ABI 影响（5 份逐份）**：

  | 基线 | 是否需重基线 | 依据 |
  |---|---|---|
  | `XF_0.2.0-abi.txt` | **是** | 基线**按头分组** ⇒ 头路径变 ⇒ 17 个 `# include/XF/Solver/...` 段头行全变（实测 17 行） |
  | `XF_0.2.0-abi-ptr.txt` | **是** | 段头路径行变（实测 12 行含 `XF/Solver/`） |
  | `XF_0.2.0-handle-outdepth.txt` | **是** | 同上（实测 15 行） |
  | `XF_0.2.0-typedef-prose.txt` | **是** | 同上（实测 2 行：`Solver/Coupled.h` / `Solver/CoupledFault.h` 的 `P` 行） |
  | `XF_0.2.0-family-name.txt` | **是** | 段头路径行变（实测 0 行含 `XF/Solver/` ⇒ 本份**内容**可能不变，仅文件名随版本改） |
- **破坏性等级**：**破坏性** ⇒ ✅ 需 `docs/BREAKING-CHANGES.md` 公告；
  ❌ **不需再提 `XF_VERSION_MINOR`**（**前提**：与 §2.5 同 minor 0.3.0 内落地 ⇒ 0.3.0 未对宿主发布 ⇒
  此刻破坏成本为零，裁定 180 ③/④）⇒ ⚠ **若 §2.5 未先落地，本条就变成 0.3.0→0.4.0 ⇒ 须再提一次版本号**
- **写面归属**：`include/XF/Solver/`、`src/Solver/`、`docs/ABI/`（5 份）、`docs/BREAKING-CHANGES.md`、
  `docs/DEFECTS/evidence/family_name_list.md`、`tests/**`、`docs/**`、`txt/XF/**`
- **依赖**：
  - 队列 `blockedBy = [DOC-ABI-OLD-PATH-READABLE, S2-FAILMATRIX-BATCH]` ⇒ 实测成立
  - 裁定 180 ③「**公共面变更一次到位**」⇒ 必须排在 §2.5 之后（否则头路径要搬第二次 ⇒ ABI 白重基线一次）
- **可否同批**：**不可与 §2.2/§2.5 同批**（头路径只搬一次；且「半完成态比不做更危险」——
  `tools/failmatrix.py:165-170` 已实测记录 W003 的路径基准在「include 未同批改」时会**整条静默失能**）
  ⇒ **独占一波**（但**不独占 minor**）

### 2.4 `S2-FAILMATRIX-BATCH` — 6 个公共头补「入口失败矩阵」块

- **涉及文件（实测）**：**6** 个（队列 `owns` 与实测一致）
  - `include/XF/Mesh/Mesh.h`（`FN`=9 / `EN`=27 / `FL`=21）
  - `include/XF/Mesh/Quality.h`（`FN`=6 / `EN`=14 / `FL`=49）
  - `include/XF/Mesh/Renumber.h`（`FN`=8 / `EN`=10 / `FL`=19）
  - `include/XF/Mesh/Repair.h`（`FN`=8 / `EN`=11 / `FL`=33）
  - `include/XF/Mesh/Symmetry.h`（`FN`=4 / `EN`=15 / `FL`=39）
  - `include/XF/Field/Field.h`（`FN`=8 / `EN`=3 / `FL`=9）
  - **格式蓝本（只读）**：`include/XF/Mesh/Topology.h`（实测含 3 处「失败矩阵」）、`include/XF/Mesh/Sew.h`（4 处）
  - **码来源（只读）**：`include/XF/Core/Status.h`（MESH 段实测 **10** 个码：`:133-136` + `:176-180`）
- **⚠ 实测补充**：全仓 **20** 个公共头**无**矩阵块（实测），其中本批覆盖 **6** 个；
  剩下 14 个含 `Form/Load.h`、`Material/MaterialModel.h`（队列 notes 指出二者**需新增状态码** ⇒ 另立单批）
  与 `Solver/CycleSpectrum.h`、`XF.h` 等 ⇒ **本批不得扩到 6 个之外**。
- **变更类型**：**①** 公共头散文（独立 `/* */` 块 ⇒ 不进 ABI 快照）
- **ABI 影响（5 份逐份）**：**5 份全部「否」** —— 矩阵块是独立块注释，**不进** `FN`/`FL`/`EN` 条目
  ⇒ **无需重基线**，但判据 ⑤ 要求 **sha256 前后逐字节不变**自证
  ⚠ **但**：`tools/failmatrix.py` 的 W003/W005 判据**直接读头里的矩阵块** ⇒ 矩阵块内容变 ⇒ 门禁读数变
  ⇒ **不是 ABI 漂移，但**是**门禁行为漂移** ⇒ 必须同批跑 `python3 tools/failmatrix.py --root .`（rc=0）
- **破坏性等级**：**不破坏** ⇒ ❌ 不需公告；❌ 不需版本号提升
- **写面归属**：上列 6 个头（**独占**）
- **依赖**：**必须晚于 §2.7（`Mesh.h:243` 散文互斥修正）与 §2.8（若走「补承诺」变体）**
  —— 理由：判据 ⑦「矩阵里的码**必须与各入口的 `@return` 散文承诺一致**」
  ⇒ 若 §2.7 先把 `XfMesh_Bounds` 的 `XF_MESH_DEGENERATE` 承诺删掉，矩阵**必须不含该码** ⇒ 顺序反了就自相矛盾。
- **可否同批**：**可与 §2.1、§2.7、§2.8 同窗**（写面互斥核对见 §4），
  但 **§2.7 / §2.8 必须在 §2.4 之前落地**（同窗内有序）

### 2.5 `ELEM-BEAM-CONTRACT-BATCH` — 梁单元 13 项合批

- **涉及文件（实测 + 队列）**：
  - `include/XF/Elem/ElemKernel.h` — `XF_ELEM_BEAM2 = 23`（枚举**只追加**）、
    `XfElemGeom`（`:87-96`，**无 `structSize`**）末尾追加 `section`、
    `XfElem_Register` 的 `structSize` 判据（`:309` 首字段 / `:333` `@param`）
  - `include/XF/Elem/Beam.h` — **新头**（`XfBeamSection`：承载 `A / I / J`）⇒ 需 include 守卫 `XF_ELEM_BEAM_H`
    + 生成桩（`src/Elem/Beam/Stub.cpp`）⇒ **接线由负责人在集成批做**
  - `include/XF/Mesh/Mesh.h` — `XfMesh_Create`（`:210-211`）改**多族模型**（加单元族参数）
  - `include/XF/Field/` — 「结构位移 + 转角」DOF 场族落地
  - `include/XF/XF.h` — `XF_VERSION_MINOR`（`:51`）2 → 3
  - `CMakeLists.txt:40-42` — 版本三元组（⚠ 当前是 **1**，见 §1.3 ⑨）
  - `docs/ABI/` — **5 份**基线（⚠ 路径由版本宏派生 ⇒ 须**改名**为 `XF_0.3.0-*` 并重生成）
  - `docs/BREAKING-CHANGES.md` — 新增 `0.2.0 → 0.3.0` 公告段
- **变更类型**：**②** 公共头签名/枚举/结构体 ＋ **③** 正本登记 ＋ **④** 工具/测试接线
- **⚠ 实测补充 ③（`XfElemGeom` 无 `structSize` ⇒ 追加字段的越界风险须先定性）**：
  `include/XF/Elem/ElemKernel.h:87-96` 的 `XfElemGeom` **没有 `structSize` 首字段**
  ⇒ 尾部追加 `section` 后，**读取方若持有旧尺寸的对象** ⇒ **静默越界读**（裁定 182 同族形态）。
  ⇒ **落地前必须先定性**：`XfElemGeom` 是 **XF 内部分配**（`:84-85` 头注称其为装配层的「出参」结构）
  还是**宿主可分配** ⇒ 前者安全（仍需 ABI 重基线），后者**必须先补 `structSize`**。
  定性依据在 `docs/DEFECTS/evidence/result_structsize_audit.md`（39 违例普查）⇒ **本单不重复普查，只标为落地前置**。
- **⚠ 实测补充 ④（版本漂移必须同批订正）**：§1.3 ⑨ ⇒ 判据 ⑨「**三处一致**」当前**不成立**
  ⇒ 本批必须**同时**把 `CMakeLists.txt:41` 由 `1` 改为 `3`，并**新登记一条缺陷**（漂移是既存事实，
  不是本批造成的）⇒ ⇒ **本批的实际版本写面是 2 处 + 5 份基线改名**，比队列 `owns` 列的多。
- **⚠ 实测补充 ⑤（前置已就位 + 新增验收清单）**：
  - **前置**：`S2-MESH-CORE` 已落（工作树在途：`src/Mesh/Mesh/{MeshCore,MeshQuery,MeshDof}.cpp` +
    `MeshInternal.h` + `tests/Unit/Mesh/TestMesh.cpp` · 裁定 228）⇒ 队列 `blockedBy` 的这一项**已解除**
  - **新增验收清单**：§2.10 的 **G-05-12 已登记**（裁定 228 ②）⇒ ⇒ **§2.5 的网格多族模型必须同时带
    「单元族参数」**与**「连接表长度」** ⇒ 兑现 `Mesh.h:195-196` 的四项承诺
    （长度不符 / 索引越界 / 退化单元 / 非流形）⇒ ⇒ **G-05-12 随之消零**
    ⇒ ⚠ **只带族参数、漏连接长度 ⇒ G-05-12 消不了 ⇒ 本批不算完成**
  - ⚠ **对称性风险**：裁定 228 ⑤③ 已指出 `XfMeshStats.dofNums` 取「结构场 3/节点」（临时约定）
    ⇒ ⇒ §2.2 的枚举值**必须**取 1 / 2（与 `src/Mesh/Mesh/MeshInternal.h:51-52` 的
    `kFieldSetStructural = 1` / `kFieldSetThermal = 2` **逐值一致**）⇒ 否则**同一批内两处口径打架**
- **ABI 影响（5 份逐份）**：

  | 基线 | 是否需重基线 | 依据 |
  |---|---|---|
  | `XF_0.2.0-abi.txt` → **`XF_0.3.0-abi.txt`** | **是（改名 + 重生成）** | `EN` 新增 `XF_ELEM_BEAM2` ⇒ 末位成员条目改写；`FL` 增 `section`；`FN` 改签名（`XfElem_Register` / `XfMesh_Create` / `XfMesh_DofMap`）；**基线路径由版本宏派生**（`tools/abi.py:1179-1180` `docs/ABI/XF_{ver}-abi.txt`）⇒ 改版本 ⇒ **文件名必须跟着改**，否则门禁找不到基线 |
  | `XF_0.2.0-abi-ptr.txt` → `XF_0.3.0-abi-ptr.txt` | **是（改名 + 重生成）** | `tools/abi_ptr.py:603-605` 同款派生路径 ⇒ 签名改 ⇒ 条目变 |
  | `XF_0.2.0-handle-outdepth.txt` → `XF_0.3.0-handle-outdepth.txt` | **是（改名 + 重生成）** | `tools/handle_outdepth.py:717-719` 同款派生路径 |
  | `XF_0.2.0-typedef-prose.txt` → `XF_0.3.0-typedef-prose.txt` | **是（改名 + 重生成）** | `tools/typedef_prose.py:673-675` 同款派生路径；本条**自身**不改函数指针 typedef，但改名是版本提升的**连带项** |
  | `XF_0.2.0-family-name.txt` → `XF_0.3.0-family-name.txt` | **是（改名 + 重生成）** | `tools/family_name.py:654-656` 同款派生路径 ⇒ **第 5 份**（派工 brief 未列 ⇒ 见 §1.2） |
- **破坏性等级**：**破坏性** ⇒ ✅ 需 `docs/BREAKING-CHANGES.md` 公告；✅ 需 `XF_VERSION_MINOR` 2 → 3
- **写面归属**：`include/XF/Elem/ElemKernel.h`、`include/XF/Elem/Beam.h`（新）、
  `include/XF/Mesh/Mesh.h`、`include/XF/Field/`、`include/XF/XF.h`、`CMakeLists.txt`、
  `docs/ABI/`（5 份，改名）、`docs/BREAKING-CHANGES.md`
- **依赖**：队列 `blockedBy = [S2-MESH-CORE, SOLVER-HEADER-FANOUT, S2-FAILMATRIX-BATCH]`
  ⇒ ⚠ **实测修正**：队列把 `SOLVER-HEADER-FANOUT`（目录搬迁）列为前置，但裁定 180 ③ 的排序原则是
  「**公共面变更全部先做完，再做目录搬迁**」⇒ ⇒ **搬迁批应当排在梁单元批「之后」而非「之前」**
  ⇒ **建议改正 `blockedBy` 方向**（否则队列会逼着先搬目录再改公共面 ⇒ 头路径搬两次）。
- **可否同批**：**必须与 §2.2 同批**（同写面 `Mesh.h` + 同一次 ABI 重基线）；
  ❌ **不可与 §2.3 同批**（头路径只搬一次 ⇒ 顺序反了 ⇒ ABI 白重基线一次）

### 2.6 `GATE-ORPHAN-CPP-RED` — 孤儿 `.cpp` 门禁判红档

- **涉及文件（实测 + 队列）**：
  - `tools/orphan_src.py` — 被改对象（rev1 · 首档**只报告**、`[O000]` 只标注不判红）
  - `docs/BACKLOG/inflight_allowlist.txt` — **新建**（在飞实现白名单；每行带 `expires` + 登记裁定号）
  - `docs/DEFECTS/evidence/orphan_src_red.md` — **新建**（判红档证据件）
  - `docs/DEFECTS/evidence/orphan_src_report.md` — 只读（首档证据件，§6.1 判红档位建议）
- **变更类型**：**④** 工具/测试接线（**改判据** ⇒ 判红档必须带阳性对照）
  ⇒ **不改任何公共头** ⇒ **不占安静窗口**
- **ABI 影响（5 份逐份）**：**5 份全部「否」**（不碰 `include/`）
- **破坏性等级**：❌ 不需公告；❌ 不需版本号提升（**门禁行为变更，不是契约变更**）
- **写面归属**：`tools/orphan_src.py`、`docs/BACKLOG/inflight_allowlist.txt`、
  `docs/DEFECTS/evidence/orphan_src_red.md`
- **依赖**：队列 `blockedBy = [GATE-ORPHAN-CPP-REPORT]`（首档已落地 ⇒ 成立）
  ⚠ **反向风险**：判红第一天就会有人要求放宽 ⇒ **必须同批落地白名单机制**（否则第一天必假红）
- **可否同批**：**不可与任何公共面批次同窗** —— 判红一旦与公共头变更同窗，
  **红因不可归因**（是孤儿 `.cpp`？还是新头改了判据？）⇒ **独占一次非公共面窗口**，
  且**安排在 W1/W2/W3 之间**（不在其内）

### 2.7 `Mesh.h:243` 散文互斥修正

- **涉及文件**：`include/XF/Mesh/Mesh.h`（**唯一写面**）
  - 目标位点 `:243`：`@note 退化网格（无单元）返回 XF_MESH_DEGENERATE 且**不写**出参。`
  - 互斥来源 `:188-192`：`@param[in] nodeNums 节点数（≥1）` / `@param[in] elemNums 单元数（≥1）`
  - 结论行 `:195-196`：`@return XF_OK；参数非法（含长度不符、索引越界、重合节点）返回 XF_BAD_PARAM；退化单元返回 XF_MESH_DEGENERATE；非流形返回 XF_MESH_NON_MANIFOLD。`
- **实测事实**：`XfMesh_Create`（`:210-211`）签名**无单元族参数**、`elemNums ≥ 1` 是**前置条件**
  ⇒ **「无单元」的网格无法经公共入口产生** ⇒ `:243` 承诺的 `XF_MESH_DEGENERATE` 分支
  **在 `XfMesh_Bounds` 入口不可达** ⇒ 散文与同文件 `:188-192` **互斥** ⇒ **实测确认派工描述成立**。
  ⇒ **处置方向（按派工指定）**：按前置条件处理 ⇒ 违者（`elemNums < 1`）走 **`XF_BAD_PARAM`**
  ⇒ ⇒ `:243` 的 `@note` 须改写为「**空网格不可达**（`XfMesh_Create` 要求 `elemNums ≥ 1`）⇒ 本入口不承诺 `XF_MESH_DEGENERATE`；
  参数非法（含非法句柄）返回 `XF_BAD_PARAM`」。
  ⇒ ⚠ **连带**：`XfMesh_Bounds` 的 `@return`（`:242`）当前只写「mesh 为 NULL 句柄返回 XF_BAD_PARAM」
  ⇒ 与 `:243` 的 `DEGENERATE` 并列 ⇒ 改写后**两者自洽**（只剩 `XF_OK` / `XF_BAD_PARAM`）。
- **变更类型**：**①** 公共头散文
- **ABI 影响（5 份逐份）**：**5 份全部「否」**（`Mesh.h` 段 9 `FN` / 27 `EN` / 21 `FL` 均不变；改的是块注释）
- **破坏性等级**：**⚠ 需定性**：删除一条**已承诺的状态码** = **契约收窄**
  ⇒ 按仓库纪律「状态码即契约，编号永不复用，只能追加」⇒ **删承诺属契约变更**
  ⇒ ✅ 建议在 `docs/BREAKING-CHANGES.md` 记一笔（**只增不改的例外**须显式留痕）
  ⇒ ❌ **不需版本号提升**（该码并未从 `Status.h` 撤销，只是该入口不再承诺它 ⇒ 建议**同 §2.5 一起公告**，避免两次改同一文件）
- **写面归属**：`include/XF/Mesh/Mesh.h`（**与 §2.2 / §2.4 / §2.5 争用同一文件**）
- **依赖**：**必须早于 §2.4**（矩阵必须按修正后的 `@return` 写）
- **可否同批**：**可与 §2.4 同窗**（同头 ⇒ 同窗原子落地）；**不可与 §2.2/§2.5 同批**（不同性质：散文 vs ABI 破坏）

### 2.8 `Quality.h` 守卫码承诺缺口

- **涉及文件**：`include/XF/Mesh/Quality.h`（承诺面）；登记落点待定：
  `txt/XF/05_网格与离散化设计.md:1178-1190`（§15 缺口与冲突登记表，**末行现为 G-05-11** ⇒ 新行 = **G-05-12**）
  或 `docs/DEFECTS/D-10-dense-rulings.md`（新增裁定）
- **实测事实（与派工描述有出入，见 §1.3 ⑦）**：
  - `Quality.h:198`（`XfMesh_QualityStats`）、`:216-217`（`XfMesh_QualityHistogram`）、`:236-237`（`XfMesh_QualityMask`）
    **各承诺两个码**：`XF_BAD_PARAM` + `XF_MESH_DEGENERATE` ⇒ **不是「只承诺 DEGENERATE」**
  - **真正缺**的是 **`XF_MESH_NON_MANIFOLD`**（`include/XF/Core/Status.h:136`）——
    而 `Mesh.h:195-196` 的 `XfMesh_Create` 承诺了它 ⇒ ⇒ **Quality 族未承诺该守卫码**
  - 另有 **族内三档不一致**：`Quality.h:178`（`XfMesh_ElemQuality`）与 `:256`（`XfMesh_AskNegativeJacobian`）
    **连 `XF_MESH_DEGENERATE` 都不承诺** ⇒ 与同文件另三个入口**不一致**
  - ⇒ **两层防御**判定成立：`Quality` 族跑在**已创建**的网格上，网格的退化/非流形判定在 `Create` 时已完成
    ⇒ **不构成直接冲突**
- **变更类型**：**③** 正本登记（**推荐**：登记缺口，不改承诺）
  ⇒ 变体 **①**（给 Quality 族补 `XF_MESH_NON_MANIFOLD` 承诺 + 统一另两入口的 `DEGENERATE`）
  ⇒ ⚠ **变体 ① 是「新增承诺」= 契约变更** ⇒ 须走公共面评审；**推荐先只做 ③**
- **ABI 影响（5 份逐份）**：变体 ③ ⇒ **5 份全部「否」**；
  变体 ① ⇒ 仅改块注释 ⇒ 仍**全部「否」**（`Quality.h` 段 6 `FN` / 14 `EN` / 49 `FL` 不变）
- **破坏性等级**：变体 ③ ⇒ ❌ 无；变体 ① ⇒ ⚠ **新增承诺 ⇒ 建议公告一行**（但**不需版本号提升**）
- **写面归属**：变体 ③ ⇒ `txt/XF/05_网格与离散化设计.md`（**与 §2.10 同一文件 ⇒ 同一单落**）；
  变体 ① ⇒ `include/XF/Mesh/Quality.h`
- **依赖**：变体 ① ⇒ **必须早于 §2.4**（矩阵按承诺写）
- **可否同批**：变体 ③ ⇒ **与 §2.10 同批**（同一正本文件 ⇒ 一次改）；
  变体 ① ⇒ **与 §2.4 同窗**（同头）

### 2.9 `XF.h` 伞头归属 —— ⚠ **实际范围比派工描述大（见 §1.3 ⑬）**

- **涉及文件**：`include/XF/XF.h`（`XfVersion_Ask` `:69` / `XfAbi_Version` `:76` / `XfBuild_Ask` `:86`）；
  工具侧（**他人写面 · 本单不碰**）：`tools/gen_stub.py:65-68`（`LAYERS`）、
  `tools/gen_stub.py:977-980`（跳过逻辑）、`tools/gen_stub.py:169`（`split_statements()`）
- **实测事实（两条独立根因 ⇒ 两个独立缺陷）**：
  ① **伞头盲区**：`tools/gen_stub.py:66-68` 的 `LAYERS` = 13 个层目录（`Core`…`IO`），
     **不含 `XF.h` 所在的根** ⇒ `:977-980` 打印「跳过 …（层目录不在层号表内）」⇒ **G11 看不见这 3 个入口**
     ⇒ ⚠ **但这 3 个入口在 ABI 基线里**（`docs/ABI/XF_0.2.0-abi.txt:2685-2688`）⇒ 缺口 = **G11 覆盖缺口**，**不是** ABI 覆盖缺口
  ② **预处理指令边界盲区（派工描述未提）**：裁定 228 ④ 实测 —— `gen_stub.split_statements()`
     **只在深度 0 的 `;` 处断句** ⇒ 公共头里**没有 `;` 的多行 `#define` 宏体**会把其后的真实声明粘进同一条语句
     ⇒ 该语句被 `parse_decls()` 守卫分支**整条丢弃** ⇒ 受影响 **3 个**：
     `XfDiag_FillText`（`include/XF/Core/Diag.h:95`）· `XfDiag_AssertFail`（`include/XF/Core/Diag.h:205`）·
     `XfStatus_Segment`（`include/XF/Core/Status.h:273`）
     ⇒ ⚠ 危害不止「入口看不见」：同一缺陷作用在 `.cpp` 上 ⇒ **真实实现被漏认** ⇒ 生成器会给**已实现**的入口再出一份桩
     ⇒ ⇒ **链接期 multiple definition**（`tools/gen_stub.py` 头部记述的正是这类事故）
  ⇒ **合计 G11 盲区 = 6 个公共入口**
- **变更类型**：**④** 工具（`tools/gen_stub.py`，**他人写面**）＋ **可选 ①**（`XF.h` 头注补一句）
- **ABI 影响（5 份逐份）**：**5 份全部「否」**（`XF.h` 段 3 `FN`，加头注散文不进条目；
  `tools/gen_stub.py` 是工具不是公共头）
- **破坏性等级**：❌ 不需公告；❌ 不需版本号提升
- **写面归属**：**工具侧 = 他人写面（`tools/gen_stub.py`）⇒ 本单不碰**
  （裁定 228 ④ 已明写「本批不改 `tools/gen_stub.py`（避免与负责人的门禁读数形成**混合态**）」；
  ② 已另立队列项 `GATE-GENSTUB-PPD-BOUNDARY` 承接）
  ⇒ `include/XF/XF.h` 的可选头注 ⇒ ⚠ **`XF.h` 在 §2.5 的 `owns` 内** ⇒ 该头注**只能搭 §2.5 的车**，不得单独落
- **依赖**：工具侧 = 他人写面（`GATE-GENSTUB-PPD-BOUNDARY` 已在飞）；头注侧 ⇒ 随 §2.5
- **可否同批**：**工具侧独立**（不占公共面窗口，且**不应**与任何公共面窗口重叠 ——
  工具判据变更会与头变更混合成**不可归因**的红）；**头注侧搭 §2.5**

### 2.10 `05 篇 G-05-12` — 正本登记新增一行 —— ⚠ **已落（工作树在途 · 未提交）**

- **状态（实测）**：**已落** ⇒ `txt/XF/05_网格与离散化设计.md:1191` 已有 **G-05-12** 行
  （`git diff -- txt/XF/05_*.md` 可复核）⇒ 对应 `docs/DEFECTS/D-10-dense-rulings.md` 的新增**裁定 228 ②**
  ⇒ ⇒ **本条不再是「待落项」**，**不占任何批次**；它的作用转为 **§2.5 的硬前置**（见下）
- **涉及文件**：`txt/XF/05_网格与离散化设计.md`
  - 缺口与冲突登记表：`§15`（`:1178-1191`）⇒ 末行**已由** G-05-11（`:1190`）**扩为** **G-05-12**（`:1191`）
  - 相关正文：`:380`（`XfMesh_DofMap` 的 fieldSet 尚无冻结枚举 · G-05-2）、
    `:1071-1079`（`XfMesh_Create` 草案签名 —— ⚠ **该草案带 `XfMeshSpec`**，与现行冻结签名
    `XfMesh_Create(arena, nodeNums, coords, elemNums, elems, mesh)`（`Mesh.h:210-211`）**不同** ⇒ 登记须以冻结头为准）
- **已登记的事实（裁定 228 ② 实测）**：`XfMesh_Create` 冻结签名**既无单元族参数、也无数组长度参数**
  ⇒ ① **族不可推断**（23 族里存在**同节点数**族：QUAD4/TET4/SHELL4/LAYER4 同 4 · TRI2/TRI3/SHELL3 同 3 ·
  PENTA6/WEDGE6/SHELL6/PENTA6L 同 6 · QUAD8/HEX8/SHELL8/VOICE8/HEX8L 同 8 · PENTA15/WEDGE15 同 15
  ⇒ 按节点数反推**必然歧义**）② **连接表长度不可知** ⇒ **读它即越界读**
  ⇒ ⇒ 公共头 `Mesh.h:195-196` 承诺的**「长度不符」「索引越界」「退化单元」「非流形」四项本批不可判定**
  （要**族**或**面拓扑**）⇒ ⇒ 另：**「重合节点」有两种读法**（坐标逐位相同 / 连接表内节点号重复），
  后者同样不可判定
- **⚠ 本件的一处自我订正**：本件初稿曾写「『非流形』判定（边被超过两个单元共享）**不依赖族** ⇒ 可判定」
  ⇒ ⇒ **该判断有误**（裁定 228 ⑤②：网格**仍无面/边**，`faceNums`/`edgeNums` 恒 0 ⇒ 非流形判定需**面拓扑** ⇒ 同样不可判定）
  ⇒ ⇒ **以裁定 228 ② 的四项「本批不可判定」为准**
- **处置（已裁 · 裁定 228 ②）**：本批（`S2-MESH-CORE-IMPL`）**只做可判定的校验**
  （空指针 / `nodeNums<1` / `elemNums<1` ⇒ `XF_BAD_PARAM`；坐标非有限 ⇒ `XF_OVERFLOW`；
  **重合节点按「坐标逐位相同」** ⇒ `XF_BAD_PARAM`）⇒ **连接表只借用不解引用** ⇒ 四项缺口**如实登记**
  ⇒ ⇒ **族参数 + 连接长度纳入公共面合批**（与梁单元 `ELEM-BEAM-CONTRACT-BATCH` 同窗）⇒ 届时四项兑现 ⇒ G-05-12 随之消零
- **变更类型**：**③** 正本登记（**不是**公共面变更）—— **已完成**
- **ABI 影响（5 份逐份）**：**5 份全部「否」**
- **破坏性等级**：❌ 不需公告；❌ 不需版本号提升
- **写面归属**：`txt/XF/05_网格与离散化设计.md`（**已由负责人落地** ⇒ 本单不碰）
- **依赖（对 §2.5 的约束，**本条的唯一残余作用**）**：§2.5 的 `XfMesh_Create` 多族模型
  **必须同时带上「单元族参数」与「连接表长度」** ⇒ ⇒ **§2.5 不得只做族参数而漏长度**
  ⇒ ⇒ ⚠ **开 W2 窗口前须逐条核对 G-05-12 登记行要求兑现**（这是 §2.5 的验收清单，不是可选项）
- **可否同批**：**不适用（已落）**；仅在 §2.8 变体 ③ 的登记行与 G-05-12 同处一表时**可搭同一文件的一次改动**

---

## 3. 批次编排建议（**3 个公共面窗口 + 3 组非窗口项**）

> 目标：**窗口数最少**、每窗内部自洽、每窗内部**无中间提交**。
> 依据：① 公共面变更必须落在**无人构建**的窗口（否则在途构建变混合态 ⇒ 假红）
> ② 写面互斥（`docs/BACKLOG/queue.json` 的 `owns` 判定）⇒ 同窗 ≠ 可并行
> ③ 裁定 180 ③「公共面变更**一次到位**」⇒ 同族多批公共面变更**先做完再搬目录**
> ④ 一次 ABI 重基线 ⇒ 同窗的公共面变更**必须合并**（两次重基线会互相覆盖基线）

### W1 — **散文批**（ABI 中性 · 5 份基线逐字节不变）

| 条目 | 写面 | 窗内顺序 |
|---|---|---|
| §2.1 `DOC-MEM-RESETPEAK-PROSE` | `include/XF/Core/Mem.h` | 任意（写面独占） |
| §2.7 `Mesh.h:243` 散文互斥 | `include/XF/Mesh/Mesh.h` | **先于 §2.4** |
| §2.8 变体 ①（若选「补承诺」） | `include/XF/Mesh/Quality.h` | **先于 §2.4** |
| §2.4 `S2-FAILMATRIX-BATCH` | 6 个头（含 `Mesh.h` / `Quality.h`） | **最后**（矩阵按定稿后的 `@return` 写） |

- **ABI 重基线**：**不需要**（纯散文 ⇒ 5 份 sha256 逐字节不变自证）
- **版本号**：**不动**
- **公告**：§2.7 若判「删承诺 = 契约变更」⇒ 记一行（可与 §2.5 合并进同一份公告）
- **窗内不可拆的理由**：§2.7 / §2.8 改的是 `@return` 承诺，§2.4 的矩阵**必须与之逐字一致**
  ⇒ 中间态 = 矩阵与散文互相矛盾 ⇒ `tools/failmatrix.py` 的 W003/W005 对账立刻有落差
  ⇒ ⇒ **同窗、同头、一次落**（不是「拆成两窗」，也不能「拆成两窗」——中间态同样矛盾）
- ⚠ **窗内顺序仍需注意**：`Mesh.h` / `Quality.h` 被两个条目同时改 ⇒ **同一提交内**一次改完（不留中间提交）

### W2 — **ABI 破坏批**（`XF_VERSION_MINOR` 2 → 3）

| 条目 | 写面 |
|---|---|
| §2.2 `PUBLIC-FIELDSET-ENUM`（枚举**只追加**，值 1/2 与实现一致） | `include/XF/Mesh/Mesh.h`、`include/XF/Field/` |
| §2.5 `ELEM-BEAM-CONTRACT-BATCH`（13 项） | `include/XF/Elem/ElemKernel.h`、`include/XF/Elem/Beam.h`（新）、`include/XF/Mesh/Mesh.h`、`include/XF/Field/`、`include/XF/XF.h`、`CMakeLists.txt`、`docs/ABI/`（**5 份改名 + 重生成**）、`docs/BREAKING-CHANGES.md` |
| §2.9 的 `XF.h` 头注（可选一句） | `include/XF/XF.h`（搭 §2.5 的车） |
| §1.3 ⑨ 版本漂移订正（**既存缺陷**，须新登记） | `CMakeLists.txt:41`（1 → 3） |
| ⚠ **G-05-12 的兑现**（§2.10 已登记 ⇒ **转为 §2.5 的验收清单**） | `include/XF/Mesh/Mesh.h`：`XfMesh_Create` 须**同时**带**单元族参数**与**连接表长度** ⇒ 四项校验（长度不符 / 索引越界 / 退化单元 / 非流形）兑现 ⇒ G-05-12 消零 |

- **ABI 重基线**：**需要**，**一次**（5 份同时改名 + 重生成）
  ⇒ ⚠ **基线文件名由版本宏派生**（`tools/abi.py:1179-1180`、`abi_ptr.py:603-605`、
  `handle_outdepth.py:717-719`、`typedef_prose.py:673-675`、`family_name.py:654-656`）
  ⇒ **不改文件名 ⇒ 门禁找不到基线**
- **版本号**：`include/XF/XF.h:51` 2 → 3 ＋ `CMakeLists.txt:41` **1 → 3**（两处，⚠ 当前不一致）
- **公告**：`docs/BREAKING-CHANGES.md` 新增 `0.2.0 → 0.3.0` 段
- **不可拆的理由**：
  ① §2.2 与 §2.5 **同写面**（`Mesh.h`）+ **同一次 ABI 重基线** ⇒ 拆成两窗 ⇒ 两次重基线互相覆盖基线
  ② 枚举是「结构位移 + 转角」DOF 场族的**词汇表** ⇒ 枚举不在 ⇒ 场族无定义
  ③ **ABI 重基线必须与头改同批**（拆开 ⇒ G5 在中间态判红 ⇒ 半完成态比不做更危险）
  ④ **版本号必须与重基线同批**（基线文件名派生自版本 ⇒ 顺序反了 ⇒ 基线名与内容对不上）
  ⑤ ⚠ **§2.2 的 `XfFieldSpec` 去留必须在开窗前定**（见 §2.2 ⚠ 补充 ②）⇒ 否则窗内临时决策 = 契约决策

### W3 — **目录搬迁批**（**同 minor 0.3.0** · 再一次 ABI 重基线 · 不再提版本号）

| 条目 | 写面 |
|---|---|
| §2.3 `SOLVER-HEADER-FANOUT`（17 头 → 6 子目录 × ≤4 头，`CycleSpectrum.h` 补入 `fatigue/`） | `include/XF/Solver/`（17 头）、`src/Solver/`、`docs/ABI/`（5 份重生成）、`docs/BREAKING-CHANGES.md`、`docs/DEFECTS/evidence/family_name_list.md`、`tests/**`、`docs/**`、`txt/XF/**` |

- **ABI 重基线**：**需要**（头路径变 ⇒ 46 行含 `XF/Solver/` 的基线行全变）
- **版本号**：**不再提升**（前提：§2.5 已落 ⇒ 0.3.0 未对宿主发布 ⇒ 此刻破坏成本为零，裁定 180 ③/④）
- **不可拆的理由**：① **半完成态比不做更危险** —— `tools/failmatrix.py:165-170` 已实测记录：
  W003 的**路径基准**在「include 未同批改」的半完成态下**整条静默失能** ⇒ 搬迁**必须单批原子**、中途不得提交
  ② 头路径**只搬一次**（裁定 180 ③）⇒ 必须在 §2.5 之后（否则 §2.5 的公共面改动要再搬一次 ⇒ ABI 白重基线一次）
  ③ ⚠ **队列 `blockedBy` 方向需修正**（§2.5 依赖条目已指出）

### 非窗口项（**不占安静窗口**，但有顺序）

| 组 | 条目 | 约束 |
|---|---|---|
| **N1（可立即）** | §2.8 变体 ③（Quality 族守卫码缺口的登记 · 落 `txt/XF/05_...md` §15 或缺陷台账） | ⚠ **§2.10 `G-05-12` 已落**（裁定 228 ②）⇒ **不再属本组**；若 §2.8 变体 ③ 也落 `05 篇` §15 ⇒ 与 G-05-12 同表 ⇒ **同文件一次改** |
| **N2（独立窗口）** | §2.6 `GATE-ORPHAN-CPP-RED`（工具 + 白名单 + 证据件） | **不可与 W1/W2/W3 任一窗口重叠**（判红因不可归因）⇒ 安排在 W1 之后、W2 之前 |
| **N3（他人写面 · 已在飞）** | §2.9 的工具侧：`GATE-GENSTUB-PPD-BOUNDARY`（裁定 228 ④ 新立 · 已派工）＋ 伞头 `LAYERS` 修正 | 由另一名组员落；本单不碰；**其落地不应触发公共面窗口**；⚠ 与公共面窗口重叠 ⇒ 工具读数与头变更**混合成不可归因的红** |

### 批次数小结

**10 个条目 ⇒ 3 个公共面窗口（W1/W2/W3）+ 3 组非窗口项（N1/N2/N3）**
（vs. 若按条目逐个落 ⇒ **最多 7 个公共面窗口** ⇒ **省 4 个安静窗口**）
⚠ **盘点期间的状态变化（裁定 228，工作树在途 · 未提交）**：**§2.10 已落** ⇒ 实际待落公共面项 = **8**，
其中 **7 项**落在 **3 个窗口**；§2.9 的工具侧已由新队列项承接 ⇒ 本件的**净待办窗口数不变（3）**。

---

## 4. 写面冲突矩阵（互斥路权核对）

| 写面 | §2.1 | §2.2 | §2.3 | §2.4 | §2.5 | §2.6 | §2.7 | §2.8③ | §2.9 | §2.10 |
|---|---|---|---|---|---|---|---|---|---|---|
| `include/XF/Core/Mem.h` | ● | | | | | | | | | |
| `include/XF/Mesh/Mesh.h` | | ● | | ● | ● | | ● | | |
| `include/XF/Mesh/Quality.h` | | | | ● | | | | ● | | |
| `include/XF/Mesh/{Renumber,Repair,Symmetry}.h` | | | | ● | | | | | |
| `include/XF/Field/` | | ● | | ● | ● | | | | |
| `include/XF/Elem/{ElemKernel.h,Beam.h}` | | | | | ● | | | | |
| `include/XF/XF.h` | | | | | ● | | | | ● |
| `CMakeLists.txt` | | | | | ● | | | | |
| `docs/ABI/`（5 份） | | ● | ● | | ● | | | | |
| `docs/BREAKING-CHANGES.md` | | ● | ● | | ● | | | |
| `tools/orphan_src.py` | | | | | | ● | | | |
| `tools/gen_stub.py` | | | | | | | | | ● |
| `txt/XF/05_网格与离散化设计.md` | | | | | | | | ● | | ● |

- **同窗内同头 ⇒ 必须同一提交一次改完**（不留中间提交）：`Mesh.h`（W1：§2.7+§2.4；W2：§2.2+§2.5）、
  `Quality.h`（W1）、`docs/ABI/`（W2 / W3）、`docs/BREAKING-CHANGES.md`（W2 / W3）
- ⚠ **队列 `owns` 的两处漏项**（影响冲突判定，建议一并订正）：
  ① §2.2 未列 `include/XF/Field/` 与 4 份 ABI 基线；
  ② §2.5 未列 `CMakeLists.txt` 与 4 份 ABI 基线（**改名**）
  ⇒ ⇒ 漏项会让派工器**看不出真实争用** ⇒ 两人被同时派到同一头 ⇒ 并行踩踏（裁定 180 ① 的原始漏洞形态）

---

## 5. 最不确定的判断点（**负责人需裁**）

| # | 判断点 | 我的倾向 | 为什么不确定（反向风险） |
|---|---|---|---|
| ① | **§2.5 的「13 项不可拆」是否真不可拆** | **不可拆，但 §2.2 与 §2.9 可搭车** | 队列说「落地阶段一批，准备阶段可分多批」⇒ 拆的是**准备**不是**落地**；但「不可拆」的清单是登记的，**未见逐项论证** ⇒ 可能过严（少一次窗口）也可能过松（漏掉某项连带，如 §1.3 ⑨ 的版本漂移） |
| ② | **§2.2 的枚举落位头**（`Field/Field.h` 内 vs 新建 `Field/FieldSet.h`） | **新建 `include/XF/Field/FieldSet.h`** | 落在 `Field.h` 会让 L4 的建场契约头同时承载「场族」与「场描述」两件事（职责变宽）；新建则多一个公共头 ⇒ 多一个桩 + 多一个 ABI 段 + 多一处 `gen_stub` 接线 ⇒ **面更大**。⚠ 两案都影响 §2.5 的写面清单 ⇒ **开窗前必须定** |
| ③ | **`XfFieldSpec` 要不要加场族字段** | **不加**（只冻结枚举） | 加了就得把 `XfFieldSpec` 的 `structSize` 规则改成向前兼容（§2.5 引入的规则）⇒ 把「结构体布局变更」的连带面扩大一倍 ⇒ 而 `XfFieldSpec` 加场族字段**并非 §2.2 的必需**（§2.2 的必要项只是「`fieldSet` 不再是裸 `int32_t`」）⇒ 不加即可满足 ⇒ **减面优先** |
| ④ | **§2.7 删掉 `XF_MESH_DEGENERATE` 承诺算不算破坏性** | **算（须公告一行），但不需提版本号** | 该码**不从 `Status.h` 撤销**（只是该入口不再承诺）⇒ 严格说是**契约收窄** ⇒ 仓库纪律「状态码即契约，只能追加」指向「须留痕」；但判据「破坏性」的定义未在 `docs/BREAKING-CHANGES.md` 里给出可执行判据 ⇒ 两种判法都站得住 |
| ⑤ | **`XfElemGeom` 追加 `section` 的越界风险**（§2.5 ⚠ 补充 ③） | **落地前必须定性** | 我**没有**做 `result_structsize_audit.md` 的全量复核（超出本单读范围）⇒ 「XF 内部分配 vs 宿主可分配」这一条**未实测** ⇒ 结论可能是安全的，也可能是裁定 182 同族的真缺陷 ⇒ **反向风险：窗内才发现 ⇒ 批次破裂** |
| ⑥ | **§2.3 的 `CycleSpectrum.h` 归属** | **归 `fatigue/`**（3 头 ≤ 4） | `CycleSpectrum.h` 的语义是「周期谱」⇒ 既像 `fatigue/`（谱形因子批）也像 `algo/`；若归 `algo/` 则 `algo/` 变 **5 头 ⇒ 违反「每目录 ≤4 头」** ⇒ ⇒ 在「六簇 × ≤4」约束下 **`fatigue/` 是唯一合规解**（除非另立第 7 簇） |
| ⑦ | **§2.6 与公共面窗口的隔离** | **必须隔离** | 判红与公共头变更同窗 ⇒ 红因不可归因 ⇒ 违反「诚实优先」与「证据可复现」⇒ 但共享机窗口稀缺 ⇒ 可能被迫合并 ⇒ 此时**须先跑一次基线读数并留证** |
| ⑧ | **§2.2 的枚举落位头**（`Field/Field.h` 内 vs 新建 `Field/FieldSet.h`）**（裁定 228 落地后仍未定）** | **新建 `include/XF/Field/FieldSet.h`** | 裁定 228 ⑤③/⑤④ 明确「临时场族约定**只写在实现文件头注，不进公共头**」⇒ 公共面零变化 ⇒ ⇒ **枚举落位仍是开放决策**；落在 `Field.h` 会让 L4 建场契约头同时承载「场族」与「场描述」（职责变宽）⇒ 新建则多一个公共头 + 多一个桩 + 多一个 ABI 段 ⇒ **面更大** ⇒ 两案都影响 §2.5 写面清单 ⇒ **开 W2 前必须定** |
| ⑨ | **§2.5 的「13 项不可拆」是否真不可拆** | **不可拆**，但 §2.2 / §2.9 头注可搭车、**G-05-12 的兑现是新验收项** | 裁定 228 ② 已把「族参数 + 连接长度」**指派给 §2.5** ⇒ §2.5 的实际内容比队列登记的「13 项」**更多**（至少 +2 项：族参数、连接长度）⇒ ⇒ **「13 项」的清单本身已过期** ⇒ 开窗前须按 G-05-12 重列验收清单 |
| ⑩ | **本件的工作树基线** | **以 `181bc97` + 在途改动为准** | ⚠ 盘点期间负责人落地了**裁定 228**（工作树**未提交**）⇒ 本件的行号引用（`05 篇:1191` 等）对应**在途状态** ⇒ 若该批被回退 ⇒ 本件的行号须重算 ⇒ ⇒ **本件的所有数字都给了复算命令**（§6）⇒ 不依赖行号即可复核 |

---

## 6. 复算命令（**口径 → 命令**，供下一任复算）

> 全部在 WSL 内执行（Windows 侧 `python`/`python3` 是 Store 占位程序）：
> `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && <命令>"`

**① Solver 头清单（17）**
```
ls include/XF/Solver/*.h | wc -l
```

**② 公共头总数（69）/ 含矩阵块（49）/ 无块（20）**
```
find include/XF -name '*.h' | wc -l
grep -rl '失败矩阵' include/XF --include='*.h' | wc -l
```

**③ ABI 基线条目数（450 FN / 501 EN / 1262 FL / 2688 行 / 67 头段）**
```
awk '/^# /{h=substr($0,3)} /^FN /{f[h]++} /^EN /{e[h]++} /^FL /{l[h]++} END{for(k in f) t+=f[k]; for(k in e) u+=e[k]; for(k in l) v+=l[k]; print "FN="t,"EN="u,"FL="v}' docs/ABI/XF_0.2.0-abi.txt
wc -l docs/ABI/XF_0.2.0-abi.txt
```

**④ 5 份基线各自含 `XF/Solver/` 的行数**
```
for f in docs/ABI/*.txt; do printf '%s %s\n' "$f" "$(grep -c 'XF/Solver/' "$f")"; done
```

**⑤ 版本三元组两处不一致**
```
grep -n 'XF_VERSION_MINOR' include/XF/XF.h CMakeLists.txt
grep -rn 'XF_VERSION_MINOR' tests/ | head
```

**⑥ 搬迁影响面**
```
# A. include 语句（尖括号 / 引号）
grep -rn '#include "XF/Solver/' include src tests tools docs | wc -l
grep -rn '#include <XF/Solver/' include src tests tools docs | wc -l
# B. 文档 path:line 锚点
grep -rno 'XF/Solver/[A-Za-z0-9_]*\.h:[0-9]\+' docs txt | wc -l
# C. 路径提及
grep -ro 'XF/Solver/' docs txt include src tests tools | wc -l
```

**⑦ `Quality.h` 各入口的 `@return` 承诺码**
```
grep -n '@return\|@brief\|XF_MESH_' include/XF/Mesh/Quality.h
grep -n 'XF_MESH_NON_MANIFOLD\|XF_MESH_DEGENERATE' include/XF/Core/Status.h include/XF/Mesh/Mesh.h
```

**⑧ `Mesh.h` 互斥两处**
```
sed -n '185,196p;237,245p' include/XF/Mesh/Mesh.h
```

**⑨ 临时 fieldSet 约定唯一处**
```
grep -n 'kFieldSet\|fieldSet' src/Mesh/Mesh/MeshInternal.h src/Mesh/Mesh/MeshDof.cpp
```

**⑩ 伞头被 G11 跳过的路径**
```
sed -n '64,69p;975,981p' tools/gen_stub.py
grep -n 'XfVersion_Ask\|XfAbi_Version\|XfBuild_Ask' docs/ABI/XF_0.2.0-abi.txt
```

---

## 7. 交付自述

- **本次写面**：**仅** `docs/DEFECTS/evidence/public_face_batches.md`（新建）
  ⇒ 未改任何公共头、未改 `docs/BACKLOG/queue.json`、未碰 `tools/gen_stub.py` /
  `src/Mesh/Mesh/**` / `tests/**` / `txt/XF/18_功能覆盖矩阵.md`、**未提交**
  ⇒ ⚠ **工作树里另有他人的在途改动**（`git status --porcelain`：`docs/BACKLOG/queue.json`、
  `docs/DEFECTS/D-10-dense-rulings.md`（+裁定 228）、`src/CMakeLists.txt`、`src/Mesh/Mesh/Stub.cpp`、
  `tests/CMakeLists.txt`、`tests/Unit/TestCore.cpp`、`txt/XF/05_...md`（G-05-12）、
  未跟踪的 `src/Mesh/Mesh/{MeshCore,MeshQuery,MeshDof}.cpp` + `MeshInternal.h` +
  `tests/Unit/Mesh/TestMesh.cpp` + `docs/DEFECTS/evidence/{cov_anchor_remap,flops_model_note}.md` +
  `docs/BENCH/flops-model.txt`）⇒ **这些都不是本单的改动** ⇒ 本单只新增了上面那**一个**文件
- **未做的事（明确声明）**：未普查 `result_structsize_audit.md`（`XfElemGeom` 的分配方定性）、
  未逐处核对 295 处文档锚点、**未执行任何搬迁 / 头改 / 基线重生成**、**未跑任何门禁**
  （本单为只读盘点；门禁读数由实施单在各自窗口内取证）
- **本件的已知不完整（3 处）**：① §5 ⑤ 的 `XfElemGeom` 定性**未实测**；
  ② §5 ⑧ 的枚举落位头**未定**；③ §5 ⑨ 的 §2.5「13 项」清单**已被 G-05-12 追加**（至少 +2 项）⇒
  三项都须在**开窗前**定，否则批次会破裂
- **本件的一处自我订正（已写入 §2.10）**：初稿把「非流形」判为「不依赖族 ⇒ 可判定」⇒ **有误**
  ⇒ 裁定 228 ⑤②：网格仍无面/边 ⇒ 非流形判定需**面拓扑** ⇒ **同样不可判定** ⇒ 以裁定 228 为准
- **⚠ 登记缺口**：本件**尚未**登记进 `docs/DEFECTS/evidence/README.md`
  （该文件不在本单写面内 ⇒ 留给负责人）
