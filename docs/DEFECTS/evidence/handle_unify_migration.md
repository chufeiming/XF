#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   handle_unify_migration.md
#  模块:   docs / DEFECTS / evidence（整数句柄族出参归一 · 迁移清单与实测证据）
#  职责:   记录「整数句柄族创建型出参由 `T**` 归一为 `T*`」的逐头逐入口迁移
#          清单、调用点实测、调用范式改写前后对照、门禁实测数字与**预期中间态**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本文件只记录已实测的事实**：迁移清单、调用点数、门禁数字全部来自
#      本次实施的实际运行输出（实施期临时脚本落于 `build/`，该目录被
#      `.gitignore` 覆盖 ⇒ **不入版本库**；§7 所列命令可逐条复现这些数字）。
#      凡未实测的（如 D 类三入口的真实调用点数）一律标注「**未实测**」，
#      不得引用交稿报告里的快照数字冒充本次实测。
#
#      **⚠ 本批次的交付形态是「预期中间态」**：`tools/abi.py --check` **必然判红**
#      （形参类型变更 ⇒ `SIG_RE` 抓到的整条原型文本变化 ⇒ 8 删 8 增）⇒
#      ⇒ 版本提升（0.1.0 → 0.2.0）+ `tools/abi.py --accept` 重基线**由负责人办理**
#      （裁定 91 的例外口径 ①②）⇒ ⇒ **本批不得**自行 `--accept`，
#      **不得**改 `include/XF/XF.h` 的版本宏，**不得**改 `docs/ABI/*`。
#
#      **形态契约（三种惯例并存，本批只动其中一种）**：
#        ① **整数句柄族**（`typedef XfHandle` = `uint64_t`）：出参**统一为 `T*`**
#           ⇒ 形参是「指向整数句柄的指针」⇒ 调用方声明**句柄变量**并传其**地址**；
#        ② **真指针族**（`XfArena` / `XfPool` / `XfThread` / `XfDenseLu` /
#           `XfDenseLdlt` / `XfDenseQr` = 不透明结构体）：`T**` 是**既有正确惯例**
#           ⇒ **本批一个字未改**；
#        ③ **槽位地址惯例**（`XfEigen_Create` / `XfOrder_Create` /
#           `XfPrecond_Create`）：**本批一个字未改**（裁定 91 单列登记）。
#------------------------------------------------------------------------------
#  依赖:   include/XF/{Form/Assembly,Form/Constraint,Form/Contact,Form/Load,
#          Material/MaterialModel,Solver/Analysis}.h、src/Solver/Analysis/Analysis.cpp、
#          tools/{abi,abi_ptr,lint,plancheck,prose_matrix_check,failmatrix,
#          matrix_geom,typedef_prose,family_name,gen_stub}.py
#  导出:   （无；本文件是证据文档）
#  不变量: 迁移面 = 6 个公共头 / 8 处形参 / 46 处测试调用点；
#          **接口、字段、枚举成员、宏零变化**；断言的期望值零改动
#  线程:   n/a（文档）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（裁定 91 · 丙路径的落地记录：迁移清单 + 实测证据）
#==============================================================================

## 1. 范围与依据

- **裁定**：`docs/DEFECTS/D-10-dense-rulings.md` 裁定 91（`GATE-ANALYSIS-CONTRACT`
  验收 · 走**丙**路径 = 整数句柄族**全部改单指针** + 真指针族不动 + 槽位地址单列）。
- **交稿报告**：`docs/DEFECTS/evidence/analysis_handle_contract.md`（523 行 · 只出方案不代裁）。
- **本批交付**：公共面 **6 个头 / 8 处形参** + 全部受影响调用点 + 散文同步。
- **本批不做**（裁定 91 单列登记项）：① 入参口径（63 处指针载整数句柄）；
  ② 槽位地址惯例 3 入口；③ 新门禁 `GATE-HANDLE-OUTDEPTH`（**必须晚于本批落地**，
  否则一落地即红 ⇒ 顺序不得颠倒）。

## 2. 逐头逐入口迁移清单（8 处 / 6 个头）

| # | 头 | 入口 | 改前形参 | 改后形参 | 破坏性 | 真实调用点（本次实测） | 调用点所在 |
|---|---|---|---|---|---|---|---|
| 1 | `include/XF/Form/Assembly.h` | `XfAssembly_Create` | `XfAssembly** asmb` | `XfAssembly* asmb` | 是 | **0** | —（`src/Form/Assembly/Stub.cpp` 桩） |
| 2 | `include/XF/Form/Constraint.h` | `XfConstraint_Create` | `XfConstraint** con` | `XfConstraint* con` | 是 | **0** | —（`src/Form/Constraint/Stub.cpp` 桩） |
| 3 | `include/XF/Form/Contact.h` | `XfContact_Create` | `XfContact** con` | `XfContact* con` | 是 | **0** | —（`src/Form/Contact/Stub.cpp` 桩） |
| 4 | `include/XF/Form/Load.h` | `XfLoad_Create` | `XfLoad** load` | `XfLoad* load` | 是 | **0** | —（`src/Form/Load/Stub.cpp` 桩） |
| 5 | `include/XF/Material/MaterialModel.h` | `XfMatl_Create` | `XfMatl** mat` | `XfMatl* mat` | 是 | **0** | —（`src/Material/MaterialModel/Stub.cpp` 桩） |
| 6 | `include/XF/Solver/Analysis.h` | `XfAnalysis_Create` | `XfAnalysis** ana` | `XfAnalysis* ana` | 是 | **15** | `TestAnalysis.cpp`(7) · `TestLayerCtx.cpp`(1) · `TestSpectral.cpp`(3) · `TestTransient.cpp`(4) |
| 7 | `include/XF/Solver/Analysis.h` | `XfAnalysis_AddStep` | `XfStep** step` | `XfStep* step` | 是 | **25** | `TestAnalysis.cpp`(23) · `TestSpectral.cpp`(1) · `TestTransient.cpp`(1) |
| 8 | `include/XF/Solver/Analysis.h` | `XfAnalysis_AskStep` | `XfStep** step` | `XfStep* step` | 是 | **6** | `TestAnalysis.cpp`(6) |
| | | | | | | **46** | **`src/` = 0** · `tests/` = 46（4 个文件） |

> ⚠ **同头同批**（裁定 91 ③）：`Solver/Analysis.h` 的 3 处（#6–#8）**同批改完**，
> 头内形态一致；#6–#8 与 #1–#5 **同属一批**落地。
> ⚠ **#8 的语义未变**：`XfAnalysis_AskStep` 的出参**仍是「只读视图，随分析销毁而失效」**
> ⇒ 只改**形态**（`XfStep**` → `XfStep*`），散文里的只读视图语义**原样保留**。

## 3. 调用点实测（本次实测）

- **合计 46**，全部在 `tests/`；**`src/` 的真实调用点 = 0**。
- `src/` 侧与这 8 个符号相关的命中 **8 处，全部是「定义行」**（`src/Form/*/Stub.cpp`
  5 处 + `src/Solver/Analysis/Analysis.cpp` 3 处）⇒ **无调用方**，故 `src/` 无调用点可改。
- **但定义必须同步**（否则与公共头声明冲突 ⇒ 编译不过）：`Analysis.cpp` 三处由
  `**x = ...` 改为 `*x = ...`；5 个桩由 `tools/gen_stub.py` **重生成**（各 1 行签名）。

## 4. 调用范式（改前 / 改后对照）

**改前**（形参 `T**` ⇒ 调用方须声明**指针变量**并再取一次地址）：

```c
XfAnalysis* out = &ana;                 /* 指针变量 */
XfAnalysis_Create(&spec, &out);          /* 传 &out（T**） */
XfStep* stOut = &st;
XfAnalysis_AddStep(&ana, &s, &stOut);    /* 传 &stOut（XfStep**） */
```

**改后**（形参 `T*` ⇒ 调用方声明**句柄变量**并传其**地址**）：

```c
XfAnalysis ana = XF_HANDLE_NULL;         /* 句柄变量 */
XfAnalysis_Create(&spec, &ana);          /* 传 &ana（T*） */
XfStep st = XF_HANDLE_NULL;
XfAnalysis_AddStep(&ana, &s, &st);       /* 传 &st（XfStep*） */
```

> ⚠ **形态判据（为什么是这一种而不是别的）**：`T` = `typedef XfHandle` = `uint64_t` ⇒
> 形参 `T*` = 「指向整数句柄的指针」⇒ **内核只能写句柄值**（`*out = handle`）⇒
> 调用方**必须**提供一个 `uint64_t` 存储的地址 ⇒ **唯一类型正确的形态**就是
> 「声明句柄变量 + 传其地址」。
> ⇒ 旧形态的 `XfAnalysis* out = &ana; …(&out)` **在改后编译不过**（`&out` 是 `XfAnalysis**`），
> 且即便强转也**无法回写**调用方的句柄变量（传进去的是**指针的副本**）⇒
> 该形态在 `T*` 形参下**语义不成立**，不可作为目标范式。
> ⇒ 本批的公共头散文即按此口径写（`@param[out]` + `@note`），并**显式对比旧形态的差别**。

## 5. 实现侧同步（公共面之外）

| 文件 | 改动 | 说明 |
|---|---|---|
| `src/Solver/Analysis/Analysis.cpp` | 3 处签名 + 3 处写句柄 + 随之失效的旧注释 | `**ana`/`**step` → `*ana`/`*step`；旧的「出参是双指针」注释改写为单指针口径 |
| `src/Form/Assembly/Stub.cpp` | 1 行签名 | `tools/gen_stub.py` 重生成 |
| `src/Form/Constraint/Stub.cpp` | 1 行签名 | 同上 |
| `src/Form/Contact/Stub.cpp` | 1 行签名 | 同上 |
| `src/Form/Load/Stub.cpp` | 1 行签名 | 同上 |
| `src/Material/MaterialModel/Stub.cpp` | 1 行签名 | 同上 |

> ⚠ 桩是**生成物**（文件内有 `XF_STUB_GENERATED 1` 哨兵）⇒ **必须**走生成器，
> 不得手改；生成后 `gen_stub.py --check` 报「桩同步问题 0 处」。

## 6. 散文同步（公共头 + 测试 + 实现）

- 6 个公共头的 8 个入口：`@param[out]` 与 `@note` **均**写清
  ① `T*` = 指向整数句柄的指针；② 调用方须声明句柄变量并传其地址；
  ③ **与旧 `T**` 形态的差别**（旧形态须声明指针变量再取地址）。
- `include/XF/Solver/Analysis.h` 的 #6 原有的「⚠ 调用范式」整段**逐字改写**
  （原文写的是 `XfAnalysis**` 口径）；#8 的**只读视图语义原样保留**。
- 测试侧：`tests/Unit/Solver/TestAnalysis.cpp` 文件头的「出参是双指针」段落、
  4 个测试文件的 helper 注释**同步改写**（旧范式若留在仓内即自相矛盾）。
- **散文纪律**：`tools/plancheck.py` 的 P001 规则禁止**注释块内**出现以 `typedef`
  开头的行 ⇒ 散文里**不写字面量 `typedef XfHandle`**，改写为
  「`Core/Handle.h` 的 `XfHandle`（64 位无符号整数句柄）」。

## 7. 门禁实测数字

| 门禁 | 命令 | 实测 | 期望 | 结论 |
|---|---|---|---|---|
| **G5 ABI** | `python3 tools/abi.py --check --root .` | **判红（exit 1）**：8 删 / 8 增 | **判红**（预期中间态） | ✅ 符合预期（详见 §8） |
| lint | `python3 tools/lint.py --root .` | 扫描 195 文件，**0 处** | 0 | ✅ |
| plancheck | `python3 tools/plancheck.py --root .` | 扫描 172 文件，**0 处** | 0 | ✅ |
| 散文↔矩阵 | `python3 tools/prose_matrix_check.py --root .` | **PM001 0**（PM002 12 / PM003 1 / PM004 317 为**不判红**的既有计数） | PM001 0 | ✅ |
| 失败矩阵 | `python3 tools/failmatrix.py --root .` | **0 处违规**（告警 1 / 登记 11，均为既有登记项） | 0 | ✅ |
| 矩阵几何 | `python3 tools/matrix_geom.py --check --root .` | 判定 345 个码行，**0 处违规** | 0 | ✅ |
| ABI 指针槽 | `python3 tools/abi_ptr.py --check --root .` | **140 条槽位 / 48 个结构体一致** | 140 一致 | ✅ |
| typedef 散文 | `python3 tools/typedef_prose.py --check --root .` | 55 个 typedef / 39 个有承诺 / 72 个对账码，**0 判红** | 0 | ✅ |
| 族名口径 | `python3 tools/family_name.py --check --root .` | FN001 0 · FN002 0 · FN003 0 · FN004 0 · **判红 0** | 0 | ✅ |
| 桩同步 | `python3 tools/gen_stub.py --check --root .` | 公共头 62 / 入口 429 / 桩 247，**桩同步问题 0 处** | 0 | ✅ |

> ⚠ **并发态如实记录（末次复跑）**：本批改动落盘后（18:25），`plancheck` 实测 **0 处**；
> 其后（18:33）**另一组员并发改动** `src/Solver/SolverInternal.h`（内核私有头，
> **本批一行未碰**）⇒ 末次复跑出现 **2 处**（P004 盒式头缺字段「线程」· P005
> 「导出」清单列 `XfHeatState` 而解析器未匹配其定义形态）⇒ **不属本批回归**，
> 归该文件 owner 处理。

## 7.1 回归实测（`ctest --preset dev`）

- **用例数 51**（30 个 `unit_*` / 3 个 `numeric_*` / 18 个 `gate_*`）
  ⇒ **50 通过 / 1 失败**，唯一失败 = **`gate_abi`**（= §8 的**预期中间态**，非回归）。
- **断言数 20,026,186**（32 个 C++ 测试二进制逐个实跑汇总，`failed` 合计 **0**）。
- 与本批直接相关的 4 个套件：**solver_analysis 309 · solver_transient 174 ·
  solver_spectral 177 · solver_layerctx 974**（`failed` 均 0）⇒
  **断言的期望值零改动**，改的只是调用范式。
- 耗时：Total Test time (real) = **109.80 sec**（含 18 道门禁）。

## 8. ⚠ 预期中间态：G5 判红（**由负责人收口**）

`tools/abi.py` 的 `SIG_RE` 抓的是**整条原型文本** ⇒ 形参类型变更 ⇒ 快照行变化：

- 基线条目数 = **2541**；当前条目数 = **2541** ⇒ **条目总数不变**（脚本 `build/w20_abicheck.py`）。
- 差异 = **8 删 / 8 增**，逐条对应 §2 的 8 个目标入口（脚本断言 `恰为 8 处目标 = True`）。
- ⇒ **无其它漂移**（枚举成员、字段、其余 2533 条原型逐字未变）。

**收口动作（负责人，本批不做）**：① 提升 minor（0.1.0 → 0.2.0，改
`include/XF/XF.h` 的版本宏）；② `python3 tools/abi.py --accept --root .` 重基线；
③ 之后 `GATE-HANDLE-OUTDEPTH`（整数句柄族出参深度 = 1，零白名单）方可落地。

## 9. 边界与登记（不假装覆盖）

- **真指针族 6 个入口一字未改**：`XfArena**` / `XfPool**` / `XfThread**` /
  `XfDenseLu**` / `XfDenseLdlt**` / `XfDenseQr**`（不透明结构体的既有正确惯例）。
- **槽位地址惯例 3 个入口一字未改**：`XfEigen_Create` / `XfOrder_Create` /
  `XfPrecond_Create`（裁定 91 单列登记；其真实调用点数**未实测**，本文件不引用）。
- **入参口径 63 处未动**（裁定 91 单列登记 ⇒ 与出参**不同一问题**）。
- **`Core/Handle.h` / `Core/Entity.h` 的「整数句柄族出参统一为 `T*`」总口径散文：
  本批未加**（交稿报告列为「可加」的可选项）⇒ 登记为**后续项**，避免越界改动
  L0 公共面（那 2 个头的路权不在本批内）。
- **`void*` 洞（`XfSolver_AskFault(void* analysis, …)`）未处理**（裁定 91 ⑧ 读法 A）。
- **确定性**：本批**不引入**任何随机数、哈希序遍历或浮点归约改动 ⇒
  同一输入逐位可复现的既有性质不受影响。
